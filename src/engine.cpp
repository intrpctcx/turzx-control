#include "engine.h"

#include <chrono>

#include "renderer.h"
#include "sysinfo.h"
#include "turzx_device.h"

using clk = std::chrono::steady_clock;
using namespace std::chrono_literals;

Engine::~Engine() { Stop(); }

void Engine::Start(HWND notifyWnd, UINT notifyMsg, const Settings& s) {
  notify_ = notifyWnd;
  msg_ = notifyMsg;
  settings_ = s;
  stop_ = false;
  th_ = std::thread(&Engine::Run, this);
}

void Engine::Stop() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    stop_ = true;
  }
  cv_.notify_all();
  if (th_.joinable()) th_.join();
}

void Engine::UpdateSettings(const Settings& s) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    settings_ = s;
    dirty_ = true;
  }
  cv_.notify_all();
}

void Engine::SetBrightness(int pct) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    pendingBrightness_ = std::clamp(pct, 0, 100);
    settings_.brightness = pendingBrightness_;
  }
  cv_.notify_all();
}

void Engine::Reconnect() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    reconnect_ = true;
  }
  cv_.notify_all();
}

Engine::Status Engine::GetStatus() {
  std::lock_guard<std::mutex> lk(mu_);
  return status_;
}

SysStats Engine::GetStats() {
  std::lock_guard<std::mutex> lk(mu_);
  return stats_;
}

std::shared_ptr<Gdiplus::Bitmap> Engine::GetPreview() {
  std::lock_guard<std::mutex> lk(mu_);
  return preview_;
}

void Engine::Run() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  {
    TurzxDevice dev;
    SysMonitor mon;
    Renderer rnd;
    auto nextConnect = clk::now();
    auto lastStats = clk::now();
    auto lastSend = clk::time_point{};
    auto fpsWindowStart = clk::now();
    int fpsFrames = 0;
    bool forceSend = true;
    int failures = 0;

    for (;;) {
      Settings s;
      bool dirty, reconnect;
      int bright;
      {
        std::lock_guard<std::mutex> lk(mu_);
        if (stop_) break;
        s = settings_;
        dirty = dirty_;
        dirty_ = false;
        reconnect = reconnect_;
        reconnect_ = false;
        bright = pendingBrightness_;
        pendingBrightness_ = -1;
      }
      auto frameStart = clk::now();
      std::wstring message;

      // --- connection ---
      if (reconnect && dev.IsOpen()) {
        dev.Close();
        nextConnect = frameStart;
      }
      if (reconnect) nextConnect = frameStart;
      if (!dev.IsOpen() && frameStart >= nextConnect) {
        bool ok = dev.OpenFirst();
        std::string fw;
        if (ok) ok = dev.Query(&fw) && dev.LastResponseOk();
        if (ok) {
          std::this_thread::sleep_for(100ms);
          ok = dev.StartSession();
        }
        if (ok && s.brightness >= 0) {
          std::this_thread::sleep_for(50ms);
          dev.SetBrightness(s.brightness * s.brightnessScale / 100);
        }
        if (ok) {
          forceSend = true;
          failures = 0;
          std::lock_guard<std::mutex> lk(mu_);
          status_.connected = true;
          status_.model = dev.ModelName();
          status_.firmware = dev.Firmware();
          status_.width = dev.Width();
          status_.height = dev.Height();
          status_.round = dev.Round();
          status_.message.clear();
        } else {
          std::wstring err = dev.LastError().empty() ? L"The screen does not respond" : dev.LastError();
          dev.Close();
          nextConnect = frameStart + 2s;
          std::lock_guard<std::mutex> lk(mu_);
          status_.connected = false;
          status_.message = err;
          status_.fps = 0;
        }
      }

      if (bright >= 0 && dev.IsOpen()) dev.SetBrightness(bright * s.brightnessScale / 100);

      // --- system stats ---
      if (frameStart - lastStats >= 1000ms) {
        mon.Update();
        lastStats = frameStart;
        std::lock_guard<std::mutex> lk(mu_);
        stats_ = mon.Stats();
      }

      // --- render ---
      int W = dev.IsOpen() ? dev.Width() : status_.width;
      int H = dev.IsOpen() ? dev.Height() : status_.height;
      bool round = dev.IsOpen() ? dev.Round() : status_.round;
      bool swap = s.rotation == 90 || s.rotation == 270;
      int lw = swap ? H : W, lh = swap ? W : H;
      FrameResult fr = rnd.Render(s, mon.Stats(), lw, lh, round);
      if (!fr.warning.empty()) message = fr.warning;

      // --- send ---
      bool needSend = dev.IsOpen() && (fr.dynamic || dirty || forceSend || clk::now() - lastSend >= 3s);
      if (needSend) {
        std::vector<uint8_t> jpg;
        if (Renderer::EncodeJpeg(fr.bmp.get(), s.rotation, s.jpegQuality, &jpg)) {
          if (dev.SendJpeg(jpg)) {
            failures = 0;
            forceSend = false;
            lastSend = clk::now();
            ++fpsFrames;
            std::lock_guard<std::mutex> lk(mu_);
            status_.frames++;
            status_.lastJpegBytes = jpg.size();
            status_.lastAckOk = dev.LastResponseOk();
          } else {
            ++failures;
            std::wstring err = dev.LastError();
            if (failures >= 2) {
              dev.Close();
              nextConnect = clk::now() + 2s;
              std::lock_guard<std::mutex> lk(mu_);
              status_.connected = false;
              status_.fps = 0;
              status_.message = L"Connection lost: " + err;
            }
          }
        }
      }

      auto fpsEl = clk::now() - fpsWindowStart;
      if (fpsEl >= 2s) {
        double sec = std::chrono::duration<double>(fpsEl).count();
        std::lock_guard<std::mutex> lk(mu_);
        status_.fps = fpsFrames / sec;
        fpsFrames = 0;
        fpsWindowStart = clk::now();
      }

      {
        std::lock_guard<std::mutex> lk(mu_);
        preview_ = std::shared_ptr<Gdiplus::Bitmap>(fr.bmp.release());
        if (dev.IsOpen()) status_.message = message;
      }
      if (notify_ && InterlockedExchange(&notifyPending_, 1) == 0) PostMessageW(notify_, msg_, 0, 0);

      // --- wait ---
      int delay = fr.nextDelayMs > 0 ? fr.nextDelayMs : fr.dynamic ? 1000 / std::max(1, s.fps) : 500;
      auto until = frameStart + std::chrono::milliseconds(delay);
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait_until(lk, until, [&] { return stop_ || dirty_ || reconnect_ || pendingBrightness_ >= 0; });
    }

    if (dev.IsOpen()) {
      dev.EndSession();
      dev.Close();
    }
    std::lock_guard<std::mutex> lk(mu_);
    preview_.reset();
  }
  CoUninitialize();
}
