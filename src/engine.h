// Background thread: screen connection, rendering and sending frames.
#pragma once
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include "settings.h"
#include "sysinfo.h"

class Engine {
 public:
  struct Status {
    bool connected = false;
    std::wstring model;
    std::string firmware;
    std::wstring message;  // error / warning
    int width = 480, height = 480;
    bool round = true;
    double fps = 0;
    size_t lastJpegBytes = 0;
    uint64_t frames = 0;
    bool lastAckOk = true;
  };

  Engine() = default;
  ~Engine();

  void Start(HWND notifyWnd, UINT notifyMsg, const Settings& s);
  void Stop();
  void UpdateSettings(const Settings& s);
  void SetBrightness(int pct);  // 0..100 (applied immediately)
  void Reconnect();

  Status GetStatus();
  std::shared_ptr<Gdiplus::Bitmap> GetPreview();
  SysStats GetStats();  // latest system measurements

 private:
  void Run();

  std::thread th_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool stop_ = false;
  bool dirty_ = true;
  bool reconnect_ = false;
  int pendingBrightness_ = -1;
  Settings settings_;
  Status status_;
  SysStats stats_;
  std::shared_ptr<Gdiplus::Bitmap> preview_;
  HWND notify_ = nullptr;
  UINT msg_ = 0;
  volatile LONG notifyPending_ = 0;

 public:
  void AckNotify() { InterlockedExchange(&notifyPending_, 0); }
};
