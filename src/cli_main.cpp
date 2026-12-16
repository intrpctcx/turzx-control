// turzx-cli.exe: drive the TURZX screen from the command line.
#include <atomic>
#include <chrono>
#include <cstdio>

#include "catalog.h"
#include "renderer.h"
#include "settings.h"
#include "sysinfo.h"
#include "turzx_device.h"

namespace {

std::atomic<bool> g_stop{false};

BOOL WINAPI CtrlHandler(DWORD) {
  g_stop = true;
  return TRUE;
}

void WriteTo(DWORD which, const std::wstring& s) {
  HANDLE h = GetStdHandle(which);
  DWORD mode = 0, w = 0;
  if (GetConsoleMode(h, &mode)) {
    WriteConsoleW(h, s.c_str(), (DWORD)s.size(), &w, nullptr);
  } else {
    std::string u = WideToUtf8(s);
    WriteFile(h, u.data(), (DWORD)u.size(), &w, nullptr);
  }
}
void Out(const std::wstring& s) { WriteTo(STD_OUTPUT_HANDLE, s); }
void Err(const std::wstring& s) { WriteTo(STD_ERROR_HANDLE, s); }

void Usage() {
  Out(L"turzx-cli - control a TURZX USB screen without the vendor software\n\n"
      L"  turzx-cli list                         list detected screens\n"
      L"  turzx-cli info                         model + firmware\n"
      L"  turzx-cli image <file> [--fit cover|contain|stretch]\n"
      L"  turzx-cli text \"<text>\" [--size N] [--color #RRGGBB] [--bg #RRGGBB] [--font Name]\n"
      L"  turzx-cli dashboard                    system dashboard (Ctrl+C to stop)\n"
      L"  turzx-cli layout <file.ini|template:ID> custom Designer layout\n"
      L"  turzx-cli brightness <0-100>           backlight level\n"
      L"  turzx-cli release                      hand the screen back to its built-in display\n"
      L"  turzx-cli render <dashboard|image|text|layout> <out.png> [file|text|template:ID]\n"
      L"                                         PNG preview, no screen needed\n"
      L"  turzx-cli templates                    list the built-in layout templates\n"
      L"  turzx-cli search \"<query>\"             try the Designer search (e.g. \"red cpu gauge\")\n"
      L"  turzx-cli raw <cmd> [hex bytes...]     raw command (debug)\n\n"
      L"Options: --rotation 0|90|180|270  --quality N  --fps N  --seconds S  --hold S  -v\n"
      L"Defaults come from TurzxControl.ini (next to the exe).\n\n"
      L"Variables usable in texts and layouts:\n");
  Out(Renderer::VariablesHelp() + L"\n");
}

struct Opts {
  Settings s;
  double seconds = -1;  // loop duration (-1 = forever)
  double hold = 0;      // keep the session after a single send
  bool verbose = false;
  bool noEnd = false;
  std::vector<std::wstring> pos;
};

bool ParseArgs(int argc, wchar_t** argv, Opts* o) {
  for (int i = 1; i < argc; ++i) {
    std::wstring a = argv[i];
    auto next = [&](std::wstring* v) {
      if (i + 1 >= argc) {
        Err(L"Missing value after " + a + L"\n");
        return false;
      }
      *v = argv[++i];
      return true;
    };
    std::wstring v;
    if (a == L"-v" || a == L"--verbose") o->verbose = true;
    else if (a == L"--no-end") o->noEnd = true;
    else if (a == L"--rotation") {
      if (!next(&v)) return false;
      o->s.rotation = _wtoi(v.c_str());
    } else if (a == L"--quality") {
      if (!next(&v)) return false;
      o->s.jpegQuality = std::clamp(_wtoi(v.c_str()), 10, 100);
    } else if (a == L"--fps") {
      if (!next(&v)) return false;
      o->s.fps = std::clamp(_wtoi(v.c_str()), 1, 30);
    } else if (a == L"--fit") {
      if (!next(&v)) return false;
      std::wstring l = ToLower(v);
      o->s.imageFit = l == L"contain" ? 1 : l == L"stretch" ? 2 : 0;
    } else if (a == L"--size") {
      if (!next(&v)) return false;
      o->s.textSize = _wtoi(v.c_str());
    } else if (a == L"--color") {
      if (!next(&v)) return false;
      ParseColor(v, &o->s.textColor);
    } else if (a == L"--bg") {
      if (!next(&v)) return false;
      ParseColor(v, &o->s.textBg);
      ParseColor(v, &o->s.imageBg);
    } else if (a == L"--font") {
      if (!next(&v)) return false;
      o->s.textFont = v;
    } else if (a == L"--seconds") {
      if (!next(&v)) return false;
      ParseDouble(v, &o->seconds);
    } else if (a == L"--hold") {
      if (!next(&v)) return false;
      ParseDouble(v, &o->hold);
    } else if (a == L"-h" || a == L"--help" || a == L"/?") {
      return false;
    } else {
      o->pos.push_back(a);
    }
  }
  return true;
}

bool Connect(TurzxDevice& dev, bool verbose, bool session) {
  dev.verbose = verbose;
  if (!dev.OpenFirst()) {
    Err(dev.LastError() + L"\n");
    return false;
  }
  std::string fw;
  if (!dev.Query(&fw)) {
    Err(L"The screen does not respond: " + dev.LastError() + L"\n");
    return false;
  }
  Out(FormatW(L"Screen: %s %dx%d, firmware %s\n", dev.ModelName().c_str(), dev.Width(), dev.Height(),
              Utf8ToWide(fw).c_str()));
  if (session) {
    Sleep(100);
    if (!dev.StartSession()) {
      Err(L"Could not start a session: " + dev.LastError() + L"\n");
      return false;
    }
  }
  return true;
}

void LogicalSize(const Settings& s, int w, int h, int* lw, int* lh) {
  bool swap = s.rotation == 90 || s.rotation == 270;
  *lw = swap ? h : w;
  *lh = swap ? w : h;
}

// "template:system" -> in-memory layout
bool ApplyLayoutArg(Settings& s, const std::wstring& arg) {
  if (ToLower(arg).rfind(L"template:", 0) == 0) {
    std::wstring id = arg.substr(9);
    if (!FindTemplate(id)) {
      Err(L"Unknown template: " + id + L" (see: turzx-cli templates)\n");
      return false;
    }
    s.layoutModel = std::make_shared<Layout>(LayoutFromTemplate(id));
    s.layoutBase = ExeDir();
    return true;
  }
  s.layoutPath = arg;
  return true;
}

// Send loop. seconds < 0: until Ctrl+C. once: a single send if the content is static.
int RunLoop(TurzxDevice& dev, Settings& s, double seconds, bool once) {
  SysMonitor mon;
  Renderer r;
  using clk = std::chrono::steady_clock;
  auto t0 = clk::now();
  auto lastStats = t0;
  int frames = 0;
  size_t lastSize = 0;
  double sendMsTotal = 0;
  while (!g_stop) {
    auto now = clk::now();
    if (now - lastStats >= std::chrono::milliseconds(1000)) {
      mon.Update();
      lastStats = now;
    }
    int lw, lh;
    LogicalSize(s, dev.Width(), dev.Height(), &lw, &lh);
    FrameResult fr = r.Render(s, mon.Stats(), lw, lh, dev.Round());
    if (!fr.warning.empty() && frames == 0) Err(L"Warning: " + fr.warning + L"\n");
    std::vector<uint8_t> jpg;
    if (!Renderer::EncodeJpeg(fr.bmp.get(), s.rotation, s.jpegQuality, &jpg)) {
      Err(L"JPEG encoding failed\n");
      return 1;
    }
    auto ts = clk::now();
    if (!dev.SendJpeg(jpg)) {
      Err(L"Send failed: " + dev.LastError() + L"\n");
      return 1;
    }
    sendMsTotal += std::chrono::duration<double, std::milli>(clk::now() - ts).count();
    if (frames == 0 && !dev.LastResponseOk()) Err(L"Warning: the screen did not acknowledge the frame\n");
    ++frames;
    lastSize = jpg.size();
    double el = std::chrono::duration<double>(clk::now() - t0).count();
    if (seconds >= 0 && el >= seconds) break;
    if (once && !fr.dynamic && seconds < 0) break;
    int delay = fr.nextDelayMs > 0 ? fr.nextDelayMs : fr.dynamic ? 1000 / std::max(1, s.fps) : 2000;
    auto until = ts + std::chrono::milliseconds(delay);
    while (!g_stop && clk::now() < until) Sleep(10);
  }
  double el = std::chrono::duration<double>(clk::now() - t0).count();
  Out(FormatW(L"%d frame(s) sent in %.1f s, last: %zu bytes, average send %.0f ms\n", frames, el, lastSize,
              frames ? sendMsTotal / frames : 0.0));
  return 0;
}

std::vector<uint8_t> ParseHexBytes(const std::vector<std::wstring>& v, size_t from) {
  std::vector<uint8_t> out;
  for (size_t i = from; i < v.size(); ++i) out.push_back((uint8_t)wcstoul(v[i].c_str(), nullptr, 0));
  return out;
}

const wchar_t* KindName(ResultKind k) {
  switch (k) {
    case ResultKind::Combo: return L"suggested";
    case ResultKind::Widget: return L"widget";
    case ResultKind::Preset: return L"preset";
    case ResultKind::Data: return L"data";
    case ResultKind::Icon: return L"icon";
    case ResultKind::Action: return L"command";
    default: return L"template";
  }
}

int Main(int argc, wchar_t** argv) {
  Opts o;
  o.s.Load(SettingsPath());
  if (!ParseArgs(argc, argv, &o) || o.pos.empty()) {
    Usage();
    return o.pos.empty() ? 0 : 1;
  }
  if (o.s.rotation != 0 && o.s.rotation != 90 && o.s.rotation != 180 && o.s.rotation != 270) o.s.rotation = 0;
  std::wstring cmd = ToLower(o.pos[0]);

  if (cmd == L"list") {
    auto list = TurzxDevice::Enumerate();
    if (list.empty()) Out(L"No TURZX screen detected.\n");
    for (auto& d : list) {
      const TurzxModel* m = TurzxDevice::ModelForPid(d.pid);
      Out(FormatW(L"%s  [USB %04X:%04X]  %s %dx%d\n  %s\n", d.friendlyName.c_str(), d.vid, d.pid, m ? m->name : L"?",
                  m ? m->width : 0, m ? m->height : 0, d.instanceId.c_str()));
    }
    return list.empty() ? 1 : 0;
  }

  if (cmd == L"templates") {
    for (auto& t : Templates()) Out(FormatW(L"  %-10s %s - %s\n", t.id, t.name, t.desc));
    return 0;
  }

  if (cmd == L"search") {
    std::wstring q;
    for (size_t i = 1; i < o.pos.size(); ++i) q += (i > 1 ? L" " : L"") + o.pos[i];
    SearchContext ctx;
    ctx.selection = 1;
    auto res = Search(q, ctx);
    std::wstring ghost = GhostCompletion(q, res);
    Out(L"Query: \"" + q + L"\"" + (ghost.empty() ? L"" : L"  (completion: \"" + q + ghost + L"\")") + L"\n");
    auto chips = AssistChips(q, ctx);
    if (!chips.empty()) {
      std::wstring c;
      for (auto& x : chips) c += L" [" + x + L"]";
      Out(L"Assist:" + c + L"\n");
    }
    for (size_t i = 0; i < res.size() && i < 12; ++i)
      Out(FormatW(L"  %5.0f  %-9s %s\n         %s\n", res[i].score, KindName(res[i].kind), res[i].title.c_str(),
                  res[i].subtitle.c_str()));
    return 0;
  }

  if (cmd == L"render") {
    if (o.pos.size() < 3) {
      Usage();
      return 1;
    }
    Mode m;
    if (!ParseMode(o.pos[1], &m)) {
      Err(L"Unknown mode: " + o.pos[1] + L"\n");
      return 1;
    }
    o.s.mode = m;
    if (o.pos.size() >= 4) {
      if (m == Mode::Image) o.s.imagePath = o.pos[3];
      if (m == Mode::Layout && !ApplyLayoutArg(o.s, o.pos[3])) return 1;
      if (m == Mode::Text) o.s.text = o.pos[3];
    }
    for (size_t i = 0; (i = o.s.text.find(L"\\n", i)) != std::wstring::npos;) o.s.text.replace(i, 2, L"\r\n");
    SysMonitor mon;
    Sleep(1000);
    mon.Update();
    Renderer r;
    int lw, lh;
    LogicalSize(o.s, 480, 480, &lw, &lh);
    FrameResult fr = r.Render(o.s, mon.Stats(), lw, lh, true);
    if (m == Mode::Layout) {  // second pass so graphs have two points
      Sleep(1000);
      mon.Update();
      fr = r.Render(o.s, mon.Stats(), lw, lh, true);
    }
    if (!fr.warning.empty()) Err(L"Warning: " + fr.warning + L"\n");
    if (!Renderer::SavePng(fr.bmp.get(), o.pos[2])) {
      Err(L"Could not write the PNG\n");
      return 1;
    }
    std::vector<uint8_t> jpg;
    Renderer::EncodeJpeg(fr.bmp.get(), o.s.rotation, o.s.jpegQuality, &jpg);
    Out(FormatW(L"Preview written: %s (the JPEG sent would be %zu bytes)\n", o.pos[2].c_str(), jpg.size()));
    return 0;
  }

  TurzxDevice dev;

  if (cmd == L"info") {
    if (!Connect(dev, o.verbose, false)) return 1;
    return 0;
  }

  if (cmd == L"raw") {
    if (o.pos.size() < 2) {
      Usage();
      return 1;
    }
    dev.verbose = true;
    if (!dev.OpenFirst()) {
      Err(dev.LastError() + L"\n");
      return 1;
    }
    TurzxResponse resp;
    uint8_t c = (uint8_t)wcstoul(o.pos[1].c_str(), nullptr, 0);
    if (!dev.SendRaw(c, ParseHexBytes(o.pos, 2), &resp)) {
      Err(dev.LastError() + L"\n");
      return 1;
    }
    std::wstring hex;
    for (size_t i = 0; i < resp.data.size() && i < 64; ++i) hex += FormatW(L"%02X ", resp.data[i]);
    Out(FormatW(L"Reply (%zu bytes): %s\n", resp.data.size(), hex.c_str()));
    return 0;
  }

  if (cmd == L"brightness") {
    if (o.pos.size() < 2) {
      Usage();
      return 1;
    }
    int pct = std::clamp(_wtoi(o.pos[1].c_str()), 0, 100);
    if (!Connect(dev, o.verbose, false)) return 1;
    int val = pct * o.s.brightnessScale / 100;
    if (!dev.SetBrightness(val)) {
      Err(dev.LastError() + L"\n");
      return 1;
    }
    Out(FormatW(L"Brightness %d %% (value %d): %s\n", pct, val, dev.LastResponseOk() ? L"OK" : L"not acknowledged"));
    return 0;
  }

  if (cmd == L"release") {
    if (!Connect(dev, o.verbose, false)) return 1;
    bool ok = dev.EndSession();
    Out(ok ? L"Session ended: the screen is back on its built-in display.\n" : (dev.LastError() + L"\n"));
    return ok ? 0 : 1;
  }

  SetConsoleCtrlHandler(CtrlHandler, TRUE);
  int rc = 0;
  if (cmd == L"image") {
    if (o.pos.size() < 2) {
      Usage();
      return 1;
    }
    o.s.mode = Mode::Image;
    o.s.imagePath = o.pos[1];
    if (!Connect(dev, o.verbose, true)) return 1;
    rc = RunLoop(dev, o.s, o.hold > 0 ? o.hold : o.seconds, true);
  } else if (cmd == L"text") {
    if (o.pos.size() < 2) {
      Usage();
      return 1;
    }
    o.s.mode = Mode::Text;
    o.s.text = o.pos[1];
    for (size_t i = 0; (i = o.s.text.find(L"\\n", i)) != std::wstring::npos;) o.s.text.replace(i, 2, L"\r\n");
    if (!Connect(dev, o.verbose, true)) return 1;
    rc = RunLoop(dev, o.s, o.hold > 0 ? o.hold : o.seconds, true);
  } else if (cmd == L"dashboard") {
    o.s.mode = Mode::Dashboard;
    if (!Connect(dev, o.verbose, true)) return 1;
    Out(L"Dashboard running... (Ctrl+C to stop)\n");
    rc = RunLoop(dev, o.s, o.seconds, false);
    if (!o.noEnd) dev.EndSession();
  } else if (cmd == L"layout") {
    if (o.pos.size() < 2) {
      Usage();
      return 1;
    }
    o.s.mode = Mode::Layout;
    if (!ApplyLayoutArg(o.s, o.pos[1])) return 1;
    if (!Connect(dev, o.verbose, true)) return 1;
    Out(L"Layout running... (Ctrl+C to stop)\n");
    rc = RunLoop(dev, o.s, o.seconds, false);
    if (!o.noEnd) dev.EndSession();
  } else {
    Err(L"Unknown command: " + cmd + L"\n\n");
    Usage();
    return 1;
  }
  return rc;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  Gdiplus::GdiplusStartupInput gsi;
  ULONG_PTR token = 0;
  Gdiplus::GdiplusStartup(&token, &gsi, nullptr);
  int rc = Main(argc, argv);
  Gdiplus::GdiplusShutdown(token);
  CoUninitialize();
  return rc;
}
