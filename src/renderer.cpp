#include "renderer.h"

#include <shlwapi.h>

#include <climits>
#include <cmath>
#include <deque>
#include <limits>
#include <map>

#include "catalog.h"

using namespace Gdiplus;

namespace {

const double kPi = 3.14159265358979323846;
const double kNaN = std::numeric_limits<double>::quiet_NaN();

std::wstring PickFamily(std::initializer_list<const wchar_t*> names) {
  for (const wchar_t* n : names) {
    FontFamily ff(n);
    if (ff.GetLastStatus() == Ok && ff.IsAvailable()) return n;
  }
  return L"Arial";
}
const std::wstring& NumFamily() {
  static const std::wstring f = PickFamily({L"Bahnschrift", L"Segoe UI Semibold", L"Segoe UI"});
  return f;
}
const std::wstring& UiFamily() {
  static const std::wstring f = PickFamily({L"Segoe UI", L"Arial"});
  return f;
}
const std::wstring& IconFamily() {
  static const std::wstring f = PickFamily({L"Segoe Fluent Icons", L"Segoe MDL2 Assets", L"Segoe UI Symbol"});
  return f;
}

std::unique_ptr<Font> MakeFont(const std::wstring& family, float px, bool bold = false, bool italic = false) {
  INT style = (bold ? FontStyleBold : FontStyleRegular) | (italic ? FontStyleItalic : 0);
  std::wstring fam = Trim(family).empty() ? UiFamily() : Trim(family);
  px = std::max(1.0f, px);
  auto f = std::make_unique<Font>(fam.c_str(), px, style, UnitPixel);
  if (f->GetLastStatus() != Ok) f = std::make_unique<Font>(UiFamily().c_str(), px, style, UnitPixel);
  return f;
}

Color C(ARGB c) { return Color(c); }
Color WithAlpha(ARGB c, BYTE a) { return Color(a, (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c); }
bool Visible(ARGB c) { return (c >> 24) != 0; }
ARGB Lerp(ARGB a, ARGB b, double t) {
  t = std::clamp(t, 0.0, 1.0);
  auto ch = [&](int s) { return (ARGB)std::lround(((a >> s) & 0xFF) * (1 - t) + ((b >> s) & 0xFF) * t) << s; };
  return ch(24) | ch(16) | ch(8) | ch(0);
}

// halign: 0 left, 1 center, 2 right - valign: 0 top, 1 middle, 2 bottom
void DrawTextAt(Graphics& g, const std::wstring& s, const Font& f, const Brush& b, float x, float y, int halign,
                int valign, float wrapW = 0) {
  if (s.empty()) return;
  StringFormat fmt(StringFormat::GenericTypographic());
  fmt.SetAlignment(halign == 0 ? StringAlignmentNear : halign == 1 ? StringAlignmentCenter : StringAlignmentFar);
  fmt.SetLineAlignment(valign == 0 ? StringAlignmentNear : valign == 1 ? StringAlignmentCenter : StringAlignmentFar);
  INT flags = fmt.GetFormatFlags() | StringFormatFlagsNoClip;
  flags &= ~StringFormatFlagsLineLimit;
  if (wrapW <= 0) flags |= StringFormatFlagsNoWrap;
  fmt.SetFormatFlags(flags);
  fmt.SetTrimming(StringTrimmingNone);
  const float W = wrapW > 0 ? wrapW : 8000.f, H = 8000.f;
  float left = halign == 0 ? x : halign == 1 ? x - W / 2 : x - W;
  float top = valign == 0 ? y : valign == 1 ? y - H / 2 : y - H;
  g.DrawString(s.c_str(), (INT)s.size(), &f, RectF(left, top, W, H), &fmt, &b);
}

SizeF Measure(Graphics& g, const std::wstring& s, const Font& f, float wrapW) {
  StringFormat fmt(StringFormat::GenericTypographic());
  INT flags = fmt.GetFormatFlags();
  if (wrapW <= 0) flags |= StringFormatFlagsNoWrap;
  fmt.SetFormatFlags(flags);
  RectF out;
  g.MeasureString(s.c_str(), (INT)s.size(), &f, RectF(0, 0, wrapW > 0 ? wrapW : 8000.f, 8000.f), &fmt, &out);
  return SizeF(out.Width, out.Height);
}

// Largest font size (<= maxPx) for which the text fits the box.
float FitFontSize(Graphics& g, const std::wstring& t, const std::wstring& family, bool bold, bool italic, float boxW,
                  float boxH, bool wrap, float maxPx = 400) {
  if (t.empty() || boxW < 2 || boxH < 2) return 8;
  std::vector<std::wstring> words;
  std::wstring cur;
  for (wchar_t c : t) {
    if (c == L' ' || c == L'\n' || c == L'\r' || c == L'\t') {
      if (!cur.empty()) words.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) words.push_back(cur);
  float lo = 4, hi = std::min(maxPx, boxH * 1.2f);
  for (int it = 0; it < 16; ++it) {
    float mid = (lo + hi) / 2;
    auto f = MakeFont(family, mid, bold, italic);
    SizeF sz = Measure(g, t, *f, wrap ? boxW : 0);
    bool ok = sz.Width <= boxW + 0.5f && sz.Height <= boxH + 0.5f;
    if (wrap)
      for (size_t i = 0; ok && i < words.size(); ++i)
        if (Measure(g, words[i], *f, 0).Width > boxW) ok = false;
    if (ok) lo = mid;
    else hi = mid;
  }
  return lo;
}

void RoundRectPath(GraphicsPath& p, const RectF& r, float rad) {
  rad = std::min(rad, std::min(r.Width, r.Height) / 2);
  if (rad <= 0.5f) {
    p.AddRectangle(r);
    return;
  }
  float d = rad * 2;
  p.AddArc(r.X, r.Y, d, d, 180, 90);
  p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
  p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
  p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
  p.CloseFigure();
}

// Solid color, or a linear gradient when c2 is visible.
std::unique_ptr<Brush> FillBrush(const RectF& r, ARGB c1, ARGB c2, float angle) {
  if (Visible(c2) && r.Width > 0 && r.Height > 0)
    return std::make_unique<LinearGradientBrush>(RectF(r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2), C(c1), C(c2),
                                                 angle, TRUE);
  return std::make_unique<SolidBrush>(C(c1));
}

void DrawArcValue(Graphics& g, const RectF& rc, float width, float start, float sweep, double frac, ARGB track,
                  ARGB col, ARGB col2, bool roundCap) {
  if (Visible(track)) {
    Pen tp(C(track), width);
    if (roundCap) {
      tp.SetStartCap(LineCapRound);
      tp.SetEndCap(LineCapRound);
    }
    g.DrawArc(&tp, rc, start, sweep);
  }
  if (std::isnan(frac)) frac = 0;
  frac = std::clamp(frac, 0.0, 1.0);
  if (frac < 0.002) return;
  float valSweep = (float)(sweep * frac);
  if (!Visible(col2)) {
    Pen vp(C(col), width);
    if (roundCap) {
      vp.SetStartCap(LineCapRound);
      vp.SetEndCap(LineCapRound);
    }
    g.DrawArc(&vp, rc, start, valSweep);
    return;
  }
  // gradient along the arc: many short segments
  int n = std::max(2, (int)(std::fabs(valSweep) / 3));
  float step = valSweep / n;
  for (int i = 0; i < n; ++i) {
    double t = sweep != 0 ? (step * (i + 0.5)) / sweep : 0;
    Pen p(C(Lerp(col, col2, t)), width);
    g.DrawArc(&p, rc, start + step * i, step * 1.15f);
  }
  if (roundCap) {
    float cx = rc.X + rc.Width / 2, cy = rc.Y + rc.Height / 2, r = rc.Width / 2;
    auto dot = [&](float ang, ARGB c) {
      double a = ang * kPi / 180.0;
      SolidBrush b(C(c));
      float x = cx + (float)(r * std::cos(a)), y = cy + (float)(r * std::sin(a));
      g.FillEllipse(&b, x - width / 2, y - width / 2, width, width);
    };
    dot(start, col);
    dot(start + valSweep, Lerp(col, col2, valSweep / sweep));
  }
}

void DrawClockFace(Graphics& g, float cx, float cy, float r, ARGB col, ARGB accent, ARGB face, bool seconds, bool ticks,
                   bool numbers) {
  SYSTEMTIME t;
  GetLocalTime(&t);
  if (Visible(face)) {
    SolidBrush fb(C(face));
    g.FillEllipse(&fb, cx - r, cy - r, 2 * r, 2 * r);
  }
  if (ticks) {
    for (int i = 0; i < 60; ++i) {
      bool major = i % 5 == 0;
      double a = i * kPi / 30.0;
      float len = major ? r * 0.11f : r * 0.045f;
      float wdt = major ? std::max(2.f, r * 0.022f) : std::max(1.f, r * 0.008f);
      Pen p(major ? C(col) : WithAlpha(col, 110), wdt);
      float s = (float)std::sin(a), c = (float)std::cos(a);
      g.DrawLine(&p, cx + s * (r - len), cy - c * (r - len), cx + s * r, cy - c * r);
    }
  }
  if (numbers) {
    auto f = MakeFont(NumFamily(), r * 0.15f);
    SolidBrush b(C(col));
    for (int i = 1; i <= 12; ++i) {
      double a = i * kPi / 6.0;
      float rr = r * (ticks ? 0.74f : 0.84f);
      DrawTextAt(g, std::to_wstring(i), *f, b, cx + (float)std::sin(a) * rr, cy - (float)std::cos(a) * rr, 1, 1);
    }
  }
  double sec = t.wSecond;
  double mn = t.wMinute + sec / 60.0;
  double hr = (t.wHour % 12) + mn / 60.0;
  auto hand = [&](double deg, float len, float tail, float wdt, ARGB c) {
    double a = deg * kPi / 180.0;
    float s = (float)std::sin(a), co = (float)std::cos(a);
    Pen p(C(c), wdt);
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    g.DrawLine(&p, cx - s * tail, cy + co * tail, cx + s * len, cy - co * len);
  };
  hand(hr * 30.0, r * 0.52f, r * 0.08f, std::max(3.f, r * 0.042f), col);
  hand(mn * 6.0, r * 0.80f, r * 0.08f, std::max(2.f, r * 0.026f), col);
  if (seconds) hand(sec * 6.0, r * 0.88f, r * 0.16f, std::max(1.f, r * 0.011f), accent);
  SolidBrush cb(C(accent));
  float cr = std::max(3.f, r * 0.038f);
  g.FillEllipse(&cb, cx - cr, cy - cr, 2 * cr, 2 * cr);
}

std::wstring Capitalize(std::wstring s) {
  if (!s.empty()) CharUpperBuffW(&s[0], 1);
  return s;
}

std::wstring DateFmt(const SYSTEMTIME& t, const wchar_t* fmt) {
  wchar_t buf[128];
  if (GetDateFormatEx(L"en-US", 0, &t, fmt, buf, 128, nullptr) > 0) return buf;
  return L"";
}

int DaysInMonth(int y, int m) {
  static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return d[(m - 1) % 12];
}

struct Vars {
  std::map<std::wstring, double> num;
  std::map<std::wstring, std::wstring> str;
};

void BuildVars(const SysStats& st, Vars& v) {
  auto opt = [](double x) { return x < 0 ? kNaN : x; };
  auto& n = v.num;
  auto& s = v.str;
  n[L"cpu"] = st.cpu;
  n[L"cpu_mhz"] = opt(st.cpuMhz);
  n[L"cpu_ghz"] = st.cpuMhz > 0 ? st.cpuMhz / 1000.0 : kNaN;
  n[L"acpi_temp"] = opt(st.acpiTemp);
  n[L"cores"] = (double)st.cores.size();
  for (size_t i = 0; i < st.cores.size(); ++i) n[L"core" + std::to_wstring(i)] = st.cores[i];
  n[L"ram"] = st.ramPct;
  n[L"ram_used"] = st.ramUsedGB;
  n[L"ram_total"] = st.ramTotalGB;
  n[L"ram_free"] = st.ramTotalGB - st.ramUsedGB;
  n[L"gpu"] = opt(st.gpu);
  n[L"gpu_temp"] = opt(st.gpuTemp);
  n[L"gpu_mem"] = opt(st.gpuMemPct);
  n[L"gpu_mem_used"] = opt(st.gpuMemUsedGB);
  n[L"gpu_mem_total"] = opt(st.gpuMemTotalGB);
  n[L"gpu_power"] = opt(st.gpuPowerW);
  n[L"gpu_fan"] = opt(st.gpuFan);
  n[L"gpu_clock"] = opt(st.gpuClock);
  n[L"net_down_kb"] = st.netDownBps / 1024.0;
  n[L"net_up_kb"] = st.netUpBps / 1024.0;
  n[L"net_down_mbit"] = st.netDownBps * 8.0 / 1e6;
  n[L"net_up_mbit"] = st.netUpBps * 8.0 / 1e6;
  n[L"disk_read_mb"] = st.diskReadBps / 1048576.0;
  n[L"disk_write_mb"] = st.diskWriteBps / 1048576.0;
  n[L"battery"] = opt(st.battery);
  n[L"processes"] = st.processes;
  for (auto& d : st.disks) {
    std::wstring k = L"disk_";
    k += (wchar_t)towlower(d.letter);
    n[k] = d.usedPct;
    n[k + L"_free"] = d.freeGB;
    n[k + L"_total"] = d.totalGB;
  }
  SYSTEMTIME t;
  GetLocalTime(&t);
  n[L"hour"] = t.wHour;
  n[L"minute"] = t.wMinute;
  n[L"second"] = t.wSecond;
  n[L"day_num"] = t.wDay;
  n[L"month_num"] = t.wMonth;
  n[L"year"] = t.wYear;
  n[L"uptime_h"] = st.uptimeSec / 3600.0;
  s[L"time"] = FormatW(L"%02d:%02d", t.wHour, t.wMinute);
  s[L"time_s"] = FormatW(L"%02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond);
  int h12 = t.wHour % 12 == 0 ? 12 : t.wHour % 12;
  s[L"time12"] = FormatW(L"%d:%02d %s", h12, t.wMinute, t.wHour < 12 ? L"AM" : L"PM");
  s[L"ampm"] = t.wHour < 12 ? L"AM" : L"PM";
  s[L"hh"] = FormatW(L"%02d", t.wHour);
  s[L"mm"] = FormatW(L"%02d", t.wMinute);
  s[L"ss"] = FormatW(L"%02d", t.wSecond);
  wchar_t sd[64];
  s[L"date"] = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &t, nullptr, sd, 64, nullptr) > 0
                   ? std::wstring(sd)
                   : FormatW(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
  s[L"date_iso"] = FormatW(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
  s[L"date_long"] = DateFmt(t, L"dddd, MMMM d");
  s[L"date_full"] = DateFmt(t, L"dddd, MMMM d, yyyy");
  s[L"weekday"] = DateFmt(t, L"dddd");
  s[L"weekday_short"] = DateFmt(t, L"ddd");
  s[L"month_name"] = DateFmt(t, L"MMMM");
  s[L"month_short"] = DateFmt(t, L"MMM");
  s[L"net_down"] = FormatRate(st.netDownBps);
  s[L"net_up"] = FormatRate(st.netUpBps);
  s[L"disk_read"] = FormatRate(st.diskReadBps);
  s[L"disk_write"] = FormatRate(st.diskWriteBps);
  uint64_t u = st.uptimeSec;
  unsigned days = (unsigned)(u / 86400), hrs = (unsigned)((u / 3600) % 24), mins = (unsigned)((u / 60) % 60);
  s[L"uptime"] = days ? FormatW(L"%ud %02uh %02um", days, hrs, mins) : FormatW(L"%uh %02um", hrs, mins);
  s[L"hostname"] = st.hostname;
  s[L"user"] = st.userName;
  s[L"cpu_name"] = st.cpuName;
  s[L"gpu_name"] = st.gpuName;
  s[L"br"] = L"\r\n";
}

int DefaultDecimals(const std::wstring& name) {
  auto ends = [&](const wchar_t* suf) {
    size_t n = wcslen(suf);
    return name.size() >= n && name.compare(name.size() - n, n, suf) == 0;
  };
  if (ends(L"_used") || ends(L"_total") || ends(L"_free") || ends(L"_ghz") || ends(L"_mbit") || ends(L"_mb") ||
      name == L"uptime_h")
    return 1;
  return 0;
}

bool GetEncoderClsid(const wchar_t* mime, CLSID* clsid) {
  UINT num = 0, size = 0;
  if (GetImageEncodersSize(&num, &size) != Ok || size == 0) return false;
  std::vector<BYTE> buf(size);
  auto* info = reinterpret_cast<ImageCodecInfo*>(buf.data());
  if (GetImageEncoders(num, size, info) != Ok) return false;
  for (UINT i = 0; i < num; ++i)
    if (wcscmp(info[i].MimeType, mime) == 0) {
      *clsid = info[i].Clsid;
      return true;
    }
  return false;
}

int FitOf(const std::wstring& s, int def) {
  std::wstring l = ToLower(Trim(s));
  if (l == L"cover" || l == L"fill") return 0;
  if (l == L"contain" || l == L"fit") return 1;
  if (l == L"stretch") return 2;
  return def;
}

}  // namespace

// ---------------------------------------------------------------------------

struct CachedImage {
  std::unique_ptr<Image> img;
  IStream* stream = nullptr;
  uint64_t stamp = 0;
  ULONGLONG lastCheck = 0;
  UINT frames = 1;
  std::vector<UINT> delays;  // ms
  UINT total = 0;
  UINT cur = 0;
  ULONGLONG t0 = 0;
  CachedImage() = default;
  CachedImage(const CachedImage&) = delete;
  CachedImage& operator=(const CachedImage&) = delete;
  ~CachedImage() {
    img.reset();
    if (stream) stream->Release();
  }
};

struct CachedText {
  uint64_t stamp = 0;
  ULONGLONG lastCheck = 0;
  std::wstring text;
};

struct Renderer::Impl {
  std::map<std::wstring, std::unique_ptr<CachedImage>> images;
  std::map<std::wstring, CachedText> files;
  std::map<std::wstring, std::deque<double>> histories;
  std::map<std::wstring, uint64_t> historyVersion;
  std::map<std::wstring, float> fitCache;

  std::wstring layoutPath;
  uint64_t layoutStamp = 0;
  ULONGLONG layoutCheck = 0;
  bool layoutOk = false;
  Layout fileLayout;

  Vars vars;

  // --- images ---
  static std::unique_ptr<CachedImage> LoadImageFile(const std::wstring& path) {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(path, &bytes) || bytes.empty()) return nullptr;
    auto ci = std::make_unique<CachedImage>();
    ci->stream = SHCreateMemStream(bytes.data(), (UINT)bytes.size());
    if (!ci->stream) return nullptr;
    ci->img.reset(Image::FromStream(ci->stream, FALSE));
    if (!ci->img || ci->img->GetLastStatus() != Ok || ci->img->GetWidth() == 0) return nullptr;
    UINT dims = ci->img->GetFrameDimensionsCount();
    if (dims > 0) {
      std::vector<GUID> ids(dims);
      ci->img->GetFrameDimensionsList(ids.data(), dims);
      if (ids[0] == FrameDimensionTime) ci->frames = ci->img->GetFrameCount(&FrameDimensionTime);
    }
    if (ci->frames > 1) {
      ci->delays.assign(ci->frames, 100);
      UINT size = ci->img->GetPropertyItemSize(PropertyTagFrameDelay);
      if (size > 0) {
        std::vector<BYTE> buf(size);
        auto* item = reinterpret_cast<PropertyItem*>(buf.data());
        if (ci->img->GetPropertyItem(PropertyTagFrameDelay, size, item) == Ok) {
          const LONG* d = reinterpret_cast<const LONG*>(item->value);
          UINT n = item->length / sizeof(LONG);
          for (UINT i = 0; i < ci->frames && i < n; ++i) ci->delays[i] = d[i] <= 1 ? 100 : (UINT)d[i] * 10;
        }
      }
      ci->total = 0;
      for (UINT d : ci->delays) ci->total += d;
      ci->t0 = GetTickCount64();
    } else {
      // EXIF orientation (phone photos)
      UINT size = ci->img->GetPropertyItemSize(PropertyTagOrientation);
      if (size > 0) {
        std::vector<BYTE> buf(size);
        auto* item = reinterpret_cast<PropertyItem*>(buf.data());
        if (ci->img->GetPropertyItem(PropertyTagOrientation, size, item) == Ok && item->value) {
          USHORT o = *reinterpret_cast<USHORT*>(item->value);
          RotateFlipType rt = RotateNoneFlipNone;
          switch (o) {
            case 2: rt = RotateNoneFlipX; break;
            case 3: rt = Rotate180FlipNone; break;
            case 4: rt = RotateNoneFlipY; break;
            case 5: rt = Rotate90FlipX; break;
            case 6: rt = Rotate90FlipNone; break;
            case 7: rt = Rotate270FlipX; break;
            case 8: rt = Rotate270FlipNone; break;
          }
          if (rt != RotateNoneFlipNone) ci->img->RotateFlip(rt);
        }
      }
    }
    return ci;
  }

  CachedImage* GetImage(const std::wstring& path, FrameResult& fr) {
    if (path.empty()) return nullptr;
    std::wstring key = ToLower(path);
    ULONGLONG now = GetTickCount64();
    auto it = images.find(key);
    if (it == images.end() || now - it->second->lastCheck >= 1000) {
      uint64_t stamp = FileStamp(path);
      if (it == images.end() || stamp != it->second->stamp) {
        auto ci = stamp ? LoadImageFile(path) : nullptr;
        if (!ci) {
          if (it != images.end()) images.erase(it);
          return nullptr;
        }
        ci->stamp = stamp;
        ci->lastCheck = now;
        if (images.size() > 32) images.clear();
        it = images.insert_or_assign(key, std::move(ci)).first;
      } else {
        it->second->lastCheck = now;
      }
    }
    CachedImage* ci = it->second.get();
    if (ci->frames > 1 && ci->total > 0) {
      UINT t = (UINT)((now - ci->t0) % ci->total);
      UINT acc = 0, idx = 0;
      for (idx = 0; idx < ci->frames; ++idx) {
        if (t < acc + ci->delays[idx]) break;
        acc += ci->delays[idx];
      }
      if (idx >= ci->frames) idx = ci->frames - 1;
      if (idx != ci->cur) {
        ci->img->SelectActiveFrame(&FrameDimensionTime, idx);
        ci->cur = idx;
      }
      int remain = (int)(acc + ci->delays[idx] - t);
      remain = std::max(remain, 15);
      fr.nextDelayMs = fr.nextDelayMs > 0 ? std::min(fr.nextDelayMs, remain) : remain;
      fr.dynamic = true;
    }
    return ci;
  }

  static void DrawImageFit(Graphics& g, Image* img, const RectF& dst, int fit, ImageAttributes* attrs = nullptr) {
    float iw = (float)img->GetWidth(), ih = (float)img->GetHeight();
    if (iw < 1 || ih < 1) return;
    RectF r = dst;
    if (fit != 2) {
      float sc = fit == 0 ? std::max(dst.Width / iw, dst.Height / ih) : std::min(dst.Width / iw, dst.Height / ih);
      float w = iw * sc, h = ih * sc;
      r = RectF(dst.X + (dst.Width - w) / 2, dst.Y + (dst.Height - h) / 2, w, h);
    }
    ImageAttributes local;
    ImageAttributes* ia = attrs ? attrs : &local;
    ia->SetWrapMode(WrapModeTileFlipXY);
    GraphicsState gs = g.Save();
    g.IntersectClip(dst);
    g.DrawImage(img, r, 0, 0, iw, ih, UnitPixel, ia);
    g.Restore(gs);
  }

  // --- text files ({file:...}) ---
  std::wstring ReadCachedFile(const std::wstring& path) {
    ULONGLONG now = GetTickCount64();
    std::wstring key = ToLower(path);
    CachedText& c = files[key];
    if (c.lastCheck == 0 || now - c.lastCheck >= 500) {
      c.lastCheck = now;
      uint64_t stamp = FileStamp(path);
      if (stamp != c.stamp) {
        c.stamp = stamp;
        std::wstring t;
        if (stamp && ReadTextFile(path, &t)) {
          while (!t.empty() && (t.back() == L'\n' || t.back() == L'\r')) t.pop_back();
          c.text = t;
        } else {
          c.text = L"(file not found)";
        }
      }
    }
    if (files.size() > 64) {
      std::wstring keep = c.text;
      files.clear();
      return keep;
    }
    return c.text;
  }

  bool Resolve(const std::wstring& keyIn, const std::wstring& baseDir, std::wstring* out) {
    std::wstring key = Trim(keyIn);
    if (key.size() > 5 && ToLower(key.substr(0, 5)) == L"file:") {
      *out = ReadCachedFile(ResolvePath(key.substr(5), baseDir));
      return true;
    }
    int dec = -1;
    std::wstring name = key;
    size_t c = key.rfind(L':');
    if (c != std::wstring::npos && c + 1 < key.size()) {
      std::wstring d = key.substr(c + 1);
      if (std::all_of(d.begin(), d.end(), [](wchar_t ch) { return iswdigit(ch) != 0; })) {
        dec = _wtoi(d.c_str());
        name = key.substr(0, c);
      }
    }
    name = ToLower(Trim(name));
    auto in = vars.num.find(name);
    if (in != vars.num.end()) {
      *out = FormatNumber(in->second, dec < 0 ? DefaultDecimals(name) : dec);
      return true;
    }
    auto is = vars.str.find(name);
    if (is != vars.str.end()) {
      *out = is->second;
      return true;
    }
    return false;
  }

  std::wstring Expand(const std::wstring& t, const std::wstring& baseDir) {
    if (t.find(L'{') == std::wstring::npos) return t;
    std::wstring out;
    size_t i = 0;
    while (i < t.size()) {
      if (t[i] == L'{') {
        size_t j = t.find(L'}', i + 1);
        if (j == std::wstring::npos) {
          out += t.substr(i);
          break;
        }
        std::wstring rep;
        if (Resolve(t.substr(i + 1, j - i - 1), baseDir, &rep)) out += rep;
        else out += t.substr(i, j - i + 1);
        i = j + 1;
      } else {
        out += t[i++];
      }
    }
    return out;
  }

  // "{cpu}" -> exact value (no rounding); otherwise expand then parse.
  double NumberOf(const std::wstring& expr, const std::wstring& base, double def) {
    std::wstring e = Trim(expr);
    if (e.size() > 2 && e.front() == L'{' && e.back() == L'}' && e.find(L'{', 1) == std::wstring::npos) {
      std::wstring name = ToLower(e.substr(1, e.size() - 2));
      size_t c = name.rfind(L':');
      if (c != std::wstring::npos && name.compare(0, 5, L"file:") != 0) name = name.substr(0, c);
      auto it = vars.num.find(name);
      if (it != vars.num.end()) return std::isnan(it->second) ? def : it->second;
    }
    double d;
    if (ParseDouble(Expand(e, base), &d) && !std::isnan(d)) return d;
    return def;
  }

  // --- messages ---
  static void DrawMessage(Graphics& g, int w, int h, const std::wstring& title, const std::wstring& detail) {
    float R = std::min(w, h) / 2.f;
    float cx = w / 2.f, cy = h / 2.f;
    auto f1 = MakeFont(UiFamily(), R * 0.10f, true);
    auto f2 = MakeFont(UiFamily(), R * 0.065f);
    SolidBrush b1(Color(255, 230, 232, 236)), b2(Color(255, 150, 158, 170));
    DrawTextAt(g, title, *f1, b1, cx, cy - R * 0.08f, 1, 2, R * 1.4f);
    DrawTextAt(g, detail, *f2, b2, cx, cy + R * 0.02f, 1, 0, R * 1.4f);
  }

  // --- built-in dashboard ---
  void DrawDashboard(Graphics& g, int w, int h, const Settings& s, const SysStats& st, FrameResult& fr) {
    float cx = w / 2.f, cy = h / 2.f, R = std::min(w, h) / 2.f, k = R / 240.f;
    g.Clear(Color(255, 0, 0, 0));
    bool bgDone = false;
    if (!Trim(s.dashBgImage).empty()) {
      if (CachedImage* ci = GetImage(ResolvePath(s.dashBgImage, ExeDir()), fr)) {
        DrawImageFit(g, ci->img.get(), RectF(0, 0, (REAL)w, (REAL)h), 0);
        SolidBrush dim(Color(150, 0, 0, 0));
        g.FillRectangle(&dim, 0, 0, w, h);
        bgDone = true;
      } else {
        fr.warning = L"Background picture not found";
      }
    }
    if (!bgDone) {
      GraphicsPath p;
      p.AddEllipse(RectF(cx - R, cy - R, 2 * R, 2 * R));
      PathGradientBrush pg(&p);
      pg.SetCenterColor(Color(255, 24, 31, 44));
      Color sc(255, 3, 5, 8);
      INT n = 1;
      pg.SetSurroundColors(&sc, &n);
      pg.SetCenterPoint(PointF(cx, cy - 50 * k));
      g.FillPath(&pg, &p);
    }

    struct Ring {
      double frac;
      ARGB col;
    };
    std::vector<Ring> rings;
    rings.push_back({st.cpu / 100.0, s.colCpu});
    if (st.gpu >= 0) rings.push_back({st.gpu / 100.0, s.colGpu});
    rings.push_back({st.ramPct / 100.0, s.colRam});
    const float rw = 12 * k, r0 = 223 * k, step = 19 * k;
    for (size_t i = 0; i < rings.size(); ++i) {
      float r = r0 - i * step;
      DrawArcValue(g, RectF(cx - r, cy - r, 2 * r, 2 * r), rw, 135, 270, rings[i].frac, 0xFF1C2431, rings[i].col, 0,
                   true);
    }

    SolidBrush textB(C(s.colText));
    SolidBrush grayB(Color(255, 139, 149, 165));
    SolidBrush softB(Color(255, 199, 206, 217));

    auto fTime = MakeFont(NumFamily(), 96 * k);
    DrawTextAt(g, vars.str[L"time"], *fTime, textB, cx, cy - 52 * k, 1, 1);
    auto fDate = MakeFont(UiFamily(), 22 * k);
    DrawTextAt(g, vars.str[L"date_long"], *fDate, grayB, cx, cy + 10 * k, 1, 1);

    struct Col {
      std::wstring label;
      double val;
      ARGB col;
    };
    std::vector<Col> cols;
    cols.push_back({L"CPU", st.cpu, s.colCpu});
    if (st.gpu >= 0) {
      std::wstring lab = L"GPU";
      if (st.gpuTemp >= 0) lab += L" · " + FormatNumber(st.gpuTemp, 0) + L"°C";
      cols.push_back({lab, st.gpu, s.colGpu});
    }
    cols.push_back({L"RAM · " + FormatNumber(st.ramUsedGB, 1) + L" GB", st.ramPct, s.colRam});
    float colW = 104 * k;
    float x0 = cx - colW * (cols.size() - 1) / 2.f;
    auto fVal = MakeFont(NumFamily(), 36 * k);
    auto fLab = MakeFont(UiFamily(), 14 * k);
    for (size_t i = 0; i < cols.size(); ++i) {
      float x = x0 + colW * i;
      SolidBrush cb(C(cols[i].col));
      DrawTextAt(g, FormatNumber(cols[i].val, 0) + L"%", *fVal, cb, x, cy + 66 * k, 1, 1);
      DrawTextAt(g, cols[i].label, *fLab, grayB, x, cy + 96 * k, 1, 1);
    }

    auto fNet = MakeFont(UiFamily(), 18 * k);
    std::wstring net = L"↓ " + vars.str[L"net_down"] + L"     ↑ " + vars.str[L"net_up"];
    DrawTextAt(g, net, *fNet, softB, cx, cy + 140 * k, 1, 1);

    for (auto& d : st.disks) {
      if (towupper(d.letter) != towupper(s.dashDisk)) continue;
      auto fDisk = MakeFont(UiFamily(), 14 * k);
      std::wstring txt = FormatW(L"%c:  %s %% used · %s GB free", d.letter, FormatNumber(d.usedPct, 0).c_str(),
                                 FormatNumber(d.freeGB, 0).c_str());
      DrawTextAt(g, txt, *fDisk, grayB, cx, cy + 168 * k, 1, 1);
    }
    fr.dynamic = true;
  }

  // --- text mode ---
  void DrawTextMode(Graphics& g, int w, int h, const Settings& s, bool round, FrameResult& fr) {
    g.Clear(C(s.textBg));
    std::wstring t = Expand(s.text, ExeDir());
    fr.dynamic = s.text.find(L'{') != std::wstring::npos;
    if (Trim(t).empty()) return;
    float R = std::min(w, h) / 2.f;
    float boxW = round ? 2 * R * 0.72f : w - 32.f;
    float boxH = round ? 2 * R * 0.72f : h - 32.f;
    float size = (float)s.textSize;
    if (size <= 0) size = FitFontSize(g, t, s.textFont, s.textBold, false, boxW, boxH, true, 420);
    auto f = MakeFont(s.textFont, size, s.textBold);
    SolidBrush b(C(s.textColor));
    DrawTextAt(g, t, *f, b, w / 2.f, h / 2.f, 1, 1, boxW);
  }

  // --- image mode ---
  void DrawImageMode(Graphics& g, int w, int h, const Settings& s, FrameResult& fr) {
    g.Clear(C(s.imageBg));
    std::wstring path = ResolvePath(s.imagePath, ExeDir());
    if (path.empty()) {
      DrawMessage(g, w, h, L"No image", L"Pick an image in TURZX Control");
      return;
    }
    CachedImage* ci = GetImage(path, fr);
    if (!ci) {
      DrawMessage(g, w, h, L"Can't read image", path.substr(path.find_last_of(L"\\/") + 1));
      fr.warning = L"Image not found or unreadable: " + path;
      return;
    }
    DrawImageFit(g, ci->img.get(), RectF(0, 0, (REAL)w, (REAL)h), s.imageFit);
  }

  // ======================================================= layout widgets

  struct WP {
    Impl* im;
    const Widget& w;
    const std::wstring& base;
    std::wstring Raw(const wchar_t* k, const wchar_t* def = L"") const { return w.Get(k, def); }
    std::wstring Text(const wchar_t* k, const wchar_t* def = L"") const { return im->Expand(w.Get(k, def), base); }
    double Num(const wchar_t* k, double def) const {
      const std::wstring* v = w.Find(k);
      if (!v || Trim(*v).empty()) return def;
      return im->NumberOf(*v, base, def);
    }
    float F(const wchar_t* k, double def) const { return (float)Num(k, def); }
    ARGB Col(const wchar_t* k, ARGB def) const {
      const std::wstring* v = w.Find(k);
      ARGB c = def;
      if (v && ParseColor(im->Expand(*v, base), &c)) return c;
      if (v && Trim(*v).empty()) return 0;
      return def;
    }
    bool Bool(const wchar_t* k, bool def) const { return w.Bool(k, def); }
    double Frac() const {
      double mn = Num(L"min", 0), mx = Num(L"max", 100);
      if (mx <= mn) return 0;
      return std::clamp((Num(L"value", 0) - mn) / (mx - mn), 0.0, 1.0);
    }
  };

  void WText(Graphics& g, const WP& p, const RectF& b) {
    std::wstring t = p.Text(L"text");
    if (p.Bool(L"uppercase", false) && !t.empty()) CharUpperBuffW(t.data(), (DWORD)t.size());
    if (t.empty()) return;
    std::wstring fam = p.Raw(L"font", L"Segoe UI");
    bool bold = p.Bool(L"bold", true), italic = p.Bool(L"italic", false), wrap = p.Bool(L"wrap", true);
    float size = p.F(L"size", 0);
    if (size <= 0) {
      std::wstring key = p.w.id + L"|" + t + L"|" + fam + (bold ? L"b" : L"") + (italic ? L"i" : L"") +
                         (wrap ? L"w" : L"") + FormatW(L"%.0fx%.0f", b.Width, b.Height);
      auto it = fitCache.find(key);
      if (it != fitCache.end()) {
        size = it->second;
      } else {
        size = FitFontSize(g, t, fam, bold, italic, b.Width, b.Height, wrap);
        if (fitCache.size() > 512) fitCache.clear();
        fitCache[key] = size;
      }
    }
    auto f = MakeFont(fam, size, bold, italic);
    std::wstring al = ToLower(p.Raw(L"align", L"center")), va = ToLower(p.Raw(L"valign", L"middle"));
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetAlignment(al == L"left" ? StringAlignmentNear : al == L"right" ? StringAlignmentFar : StringAlignmentCenter);
    fmt.SetLineAlignment(va == L"top" ? StringAlignmentNear : va == L"bottom" ? StringAlignmentFar : StringAlignmentCenter);
    INT flags = (fmt.GetFormatFlags() | StringFormatFlagsNoClip) & ~StringFormatFlagsLineLimit;
    if (!wrap) flags |= StringFormatFlagsNoWrap;
    fmt.SetFormatFlags(flags);
    fmt.SetTrimming(StringTrimmingNone);
    if (p.Bool(L"shadow", false)) {
      ARGB sc = p.Col(L"shadow_color", 0xB0000000);
      for (int i = 3; i >= 1; --i) {
        SolidBrush sb(WithAlpha(sc, (BYTE)(((sc >> 24) & 0xFF) / (i + 1))));
        RectF r = b;
        r.X += size * 0.04f * i;
        r.Y += size * 0.05f * i;
        g.DrawString(t.c_str(), (INT)t.size(), f.get(), r, &fmt, &sb);
      }
    }
    SolidBrush br(C(p.Col(L"color", 0xFFFFFFFF)));
    g.DrawString(t.c_str(), (INT)t.size(), f.get(), b, &fmt, &br);
  }

  void Labels(Graphics& g, const WP& p, float cx, float valueY, float captionY, float valuePx, float captionPx,
              float maxW) {
    std::wstring fam = p.Raw(L"font", L"Bahnschrift");
    std::wstring v = p.Text(L"text"), c = p.Text(L"caption");
    if (!v.empty()) {
      auto f = MakeFont(fam, valuePx);
      float wv = Measure(g, v, *f, 0).Width;
      if (wv > maxW && wv > 0) f = MakeFont(fam, valuePx * maxW / wv);
      SolidBrush b(C(p.Col(L"text_color", 0xFFFFFFFF)));
      DrawTextAt(g, v, *f, b, cx, c.empty() ? (valueY + captionY) / 2 : valueY, 1, 1);
    }
    if (!c.empty()) {
      auto f = MakeFont(UiFamily(), captionPx);
      SolidBrush b(C(p.Col(L"caption_color", 0xFF8B95A5)));
      DrawTextAt(g, c, *f, b, cx, v.empty() ? (valueY + captionY) / 2 : captionY, 1, 1);
    }
  }

  void WGauge(Graphics& g, const WP& p, const RectF& b) {
    float d = std::min(b.Width, b.Height), cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    float th = std::clamp(p.F(L"thickness", 14), 1.f, d / 2);
    float r = d / 2 - th / 2;
    if (r <= 1) return;
    DrawArcValue(g, RectF(cx - r, cy - r, 2 * r, 2 * r), th, p.F(L"start", 135), p.F(L"sweep", 270), p.Frac(),
                 p.Col(L"track", 0xFF1C2431), p.Col(L"color", 0xFF22D3EE), p.Col(L"color2", 0),
                 ToLower(p.Raw(L"cap", L"round")) != L"flat");
    float inner = r - th / 2;
    Labels(g, p, cx, cy - d * 0.04f, cy + d * 0.15f, d * 0.2f, d * 0.075f, inner * 1.5f);
  }

  void WDial(Graphics& g, const WP& p, const RectF& b) {
    float d = std::min(b.Width, b.Height), cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    float start = p.F(L"start", 135), sweep = p.F(L"sweep", 270);
    float th = std::clamp(p.F(L"thickness", 8), 1.f, d / 4);
    float r = d / 2 - th / 2;
    if (r <= 4) return;
    double frac = p.Frac();
    ARGB col = p.Col(L"color", 0xFFA78BFA);
    DrawArcValue(g, RectF(cx - r, cy - r, 2 * r, 2 * r), th, start, sweep, frac, p.Col(L"track", 0xFF1C2431), col, 0,
                 false);
    int ticks = (int)std::clamp(p.Num(L"ticks", 8), 0.0, 40.0);
    float tr = r - th / 2 - d * 0.02f;
    if (ticks > 0) {
      double mn = p.Num(L"min", 0), mx = p.Num(L"max", 100);
      auto fl = MakeFont(NumFamily(), d * 0.052f);
      SolidBrush lb(Color(255, 156, 163, 175));
      for (int i = 0; i <= ticks * 5; ++i) {
        bool major = i % 5 == 0;
        double a = (start + sweep * i / (ticks * 5.0)) * kPi / 180.0;
        float len = major ? d * 0.06f : d * 0.025f;
        Pen tp(major ? Color(255, 229, 231, 235) : Color(120, 229, 231, 235), major ? std::max(1.5f, d * 0.01f) : 1.f);
        float c = (float)std::cos(a), s = (float)std::sin(a);
        g.DrawLine(&tp, cx + c * tr, cy + s * tr, cx + c * (tr - len), cy + s * (tr - len));
        if (major && p.Bool(L"labels", true)) {
          double v = mn + (mx - mn) * i / (ticks * 5.0);
          float lr = tr - len - d * 0.05f;
          DrawTextAt(g, NumToString(std::round(v)), *fl, lb, cx + c * lr, cy + s * lr, 1, 1);
        }
      }
    }
    double na = (start + sweep * frac) * kPi / 180.0;
    float nl = tr - d * 0.04f;
    ARGB nc = p.Col(L"needle", 0xFFF97316);
    PointF tip(cx + (float)std::cos(na) * nl, cy + (float)std::sin(na) * nl);
    PointF n1(cx + (float)std::cos(na + kPi / 2) * d * 0.022f, cy + (float)std::sin(na + kPi / 2) * d * 0.022f);
    PointF n2(cx - (float)std::cos(na + kPi / 2) * d * 0.022f, cy - (float)std::sin(na + kPi / 2) * d * 0.022f);
    PointF tail(cx - (float)std::cos(na) * d * 0.06f, cy - (float)std::sin(na) * d * 0.06f);
    PointF poly[4] = {tip, n1, tail, n2};
    SolidBrush nb(C(nc));
    g.FillPolygon(&nb, poly, 4);
    SolidBrush hub(Color(255, 17, 24, 39));
    float hr = d * 0.045f;
    g.FillEllipse(&nb, cx - hr, cy - hr, 2 * hr, 2 * hr);
    g.FillEllipse(&hub, cx - hr * 0.5f, cy - hr * 0.5f, hr, hr);
    Labels(g, p, cx, cy + d * 0.25f, cy + d * 0.35f, d * 0.13f, d * 0.055f, d * 0.5f);
  }

  void WBar(Graphics& g, const WP& p, const RectF& b) {
    double frac = p.Frac();
    bool vertical = ToLower(p.Raw(L"orientation", L"horizontal")) == L"vertical";
    float rad = std::min(p.F(L"radius", 9), std::min(b.Width, b.Height) / 2);
    ARGB c1 = p.Col(L"color", 0xFF34D399), c2 = p.Col(L"color2", 0), track = p.Col(L"track", 0xFF1C2431);
    int segs = (int)std::clamp(p.Num(L"segments", 0), 0.0, 200.0);
    if (segs > 0) {
      float gap = std::max(0.f, p.F(L"gap", 3));
      float len = vertical ? b.Height : b.Width;
      float sl = (len - gap * (segs - 1)) / segs;
      if (sl < 1) return;
      for (int i = 0; i < segs; ++i) {
        RectF r = vertical ? RectF(b.X, b.Y + b.Height - (i + 1) * sl - i * gap, b.Width, sl)
                           : RectF(b.X + i * (sl + gap), b.Y, sl, b.Height);
        bool lit = (i + 0.5) / segs <= frac;
        ARGB c = lit ? (Visible(c2) ? Lerp(c1, c2, segs > 1 ? i / (double)(segs - 1) : 0) : c1) : track;
        if (!Visible(c)) continue;
        GraphicsPath sp;
        RoundRectPath(sp, r, std::min(rad, std::min(r.Width, r.Height) / 2));
        SolidBrush sb(C(c));
        g.FillPath(&sb, &sp);
      }
      return;
    }
    GraphicsPath tp;
    RoundRectPath(tp, b, rad);
    if (Visible(track)) {
      SolidBrush tb(C(track));
      g.FillPath(&tb, &tp);
    }
    if (frac <= 0.001) return;
    RectF v = b;
    if (vertical) {
      v.Height = (REAL)(b.Height * frac);
      v.Y = b.Y + b.Height - v.Height;
    } else {
      v.Width = (REAL)(b.Width * frac);
    }
    GraphicsState gs = g.Save();
    g.SetClip(&tp, CombineModeIntersect);
    auto br = FillBrush(b, c1, c2, vertical ? 270.f : 0.f);
    GraphicsPath vp;
    RoundRectPath(vp, v, rad);
    g.FillPath(br.get(), &vp);
    g.Restore(gs);
  }

  void WGraph(Graphics& g, const WP& p, const RectF& b, const SysStats& st) {
    size_t points = (size_t)std::clamp((int)p.Num(L"points", 60), 2, 2000);
    auto& hist = histories[p.w.id];
    uint64_t& ver = historyVersion[p.w.id];
    if (ver != st.version) {
      ver = st.version;
      hist.push_back(p.Num(L"value", 0));
      while (hist.size() > points) hist.pop_front();
    }
    while (hist.size() > points) hist.pop_front();
    double mn = p.Num(L"min", 0), mx = p.Num(L"max", 100);
    if (p.Bool(L"autoscale", false)) {
      double m = 0;
      for (double v : hist) m = std::max(m, v);
      mx = std::max(mn + 1e-6, m * 1.15);
    }
    if (mx <= mn) mx = mn + 1;
    ARGB col = p.Col(L"color", 0xFF22D3EE);
    if (p.Bool(L"grid", false)) {
      Pen gp(C(p.Col(L"grid_color", 0x26FFFFFF)), 1);
      for (int i = 1; i <= 3; ++i) g.DrawLine(&gp, b.X, b.Y + b.Height * i / 4, b.X + b.Width, b.Y + b.Height * i / 4);
    }
    if (hist.empty()) return;
    std::wstring style = ToLower(p.Raw(L"style", L"area"));
    float stepX = b.Width / (float)(points - 1);
    auto yOf = [&](double v) { return b.Y + b.Height - (float)std::clamp((v - mn) / (mx - mn), 0.0, 1.0) * b.Height; };
    if (style == L"bars") {
      float bw = std::max(1.f, b.Width / points * 0.7f);
      SolidBrush bb(C(col));
      for (size_t i = 0; i < hist.size(); ++i) {
        float x = b.X + b.Width - (hist.size() - i) * (b.Width / points) + (b.Width / points - bw) / 2;
        float y = yOf(hist[i]);
        g.FillRectangle(&bb, x, y, bw, b.Y + b.Height - y);
      }
      return;
    }
    if (hist.size() < 2) return;
    float startX = b.X + b.Width - stepX * (float)(hist.size() - 1);
    std::vector<PointF> pts;
    for (size_t i = 0; i < hist.size(); ++i) pts.push_back(PointF(startX + stepX * i, yOf(hist[i])));
    bool smooth = p.Bool(L"smooth", true);
    if (style == L"area") {
      GraphicsPath ap;
      if (smooth) ap.AddCurve(pts.data(), (INT)pts.size(), 0.4f);
      else ap.AddLines(pts.data(), (INT)pts.size());
      ap.AddLine(pts.back(), PointF(pts.back().X, b.Y + b.Height));
      ap.AddLine(PointF(pts.back().X, b.Y + b.Height), PointF(pts.front().X, b.Y + b.Height));
      ap.CloseFigure();
      LinearGradientBrush fb(RectF(b.X, b.Y - 1, b.Width, b.Height + 2), WithAlpha(col, 110), WithAlpha(col, 8),
                             LinearGradientModeVertical);
      g.FillPath(&fb, &ap);
    }
    Pen pen(C(col), p.F(L"thickness", 2));
    pen.SetLineJoin(LineJoinRound);
    if (smooth) g.DrawCurve(&pen, pts.data(), (INT)pts.size(), 0.4f);
    else g.DrawLines(&pen, pts.data(), (INT)pts.size());
  }

  void WStat(Graphics& g, const WP& p, const RectF& b) {
    float h = b.Height, pad = std::max(6.f, h * 0.15f);
    GraphicsPath bp;
    RoundRectPath(bp, b, p.F(L"radius", 18));
    ARGB bg = p.Col(L"background", 0xCC151B26);
    if (Visible(bg)) {
      SolidBrush bb(C(bg));
      g.FillPath(&bb, &bp);
    }
    ARGB acc = p.Col(L"color", 0xFF22D3EE);
    float iconPx = h * 0.24f;
    std::wstring glyph = IconGlyph(p.Raw(L"icon", L"cpu"));
    auto fi = MakeFont(IconFamily(), iconPx);
    SolidBrush ab(C(acc));
    DrawTextAt(g, glyph, *fi, ab, b.X + pad, b.Y + pad + iconPx / 2, 0, 1);
    std::wstring cap = p.Text(L"caption");
    if (!cap.empty()) {
      auto fc = MakeFont(UiFamily(), h * 0.15f, true);
      SolidBrush cb(C(p.Col(L"caption_color", 0xFF8B95A5)));
      DrawTextAt(g, cap, *fc, cb, b.X + pad + iconPx * 1.35f, b.Y + pad + iconPx / 2, 0, 1);
    }
    bool bar = p.Bool(L"show_bar", true) && !Trim(p.Raw(L"value")).empty();
    std::wstring val = p.Text(L"text");
    if (!val.empty()) {
      float vy = bar ? b.Y + h * 0.6f : b.Y + h * 0.66f;
      float px = h * 0.34f;
      auto fv = MakeFont(p.Raw(L"font", L"Bahnschrift"), px);
      float wv = Measure(g, val, *fv, 0).Width, maxW = b.Width - 2 * pad;
      if (wv > maxW && wv > 0) fv = MakeFont(p.Raw(L"font", L"Bahnschrift"), px * maxW / wv);
      SolidBrush vb(C(p.Col(L"text_color", 0xFFFFFFFF)));
      DrawTextAt(g, val, *fv, vb, b.X + pad, vy, 0, 1);
    }
    if (bar) {
      float bh = std::max(3.f, h * 0.05f);
      RectF tr(b.X + pad, b.Y + h - pad * 0.8f - bh, b.Width - 2 * pad, bh);
      GraphicsPath tp;
      RoundRectPath(tp, tr, bh / 2);
      SolidBrush tb(WithAlpha(acc, 45));
      g.FillPath(&tb, &tp);
      double f = p.Frac();
      if (f > 0.001) {
        RectF vr = tr;
        vr.Width = (REAL)(tr.Width * f);
        GraphicsPath vp;
        RoundRectPath(vp, vr, bh / 2);
        g.FillPath(&ab, &vp);
      }
    }
  }

  void WImage(Graphics& g, const WP& p, const RectF& b, FrameResult& fr) {
    std::wstring path = ResolvePath(p.Text(L"path"), base_);
    if (path.empty()) {
      Pen dash(Color(90, 255, 255, 255), 1.5f);
      dash.SetDashStyle(DashStyleDash);
      g.DrawRectangle(&dash, b);
      auto f = MakeFont(IconFamily(), std::min(b.Width, b.Height) * 0.3f);
      SolidBrush ib(Color(110, 255, 255, 255));
      DrawTextAt(g, L"\xE91B", *f, ib, b.X + b.Width / 2, b.Y + b.Height / 2, 1, 1);
      return;
    }
    CachedImage* ci = GetImage(path, fr);
    if (!ci) {
      fr.warning = L"Image not found: " + path;
      return;
    }
    GraphicsState gs = g.Save();
    GraphicsPath clip;
    if (p.Bool(L"circle", false)) clip.AddEllipse(b);
    else RoundRectPath(clip, b, p.F(L"radius", 0));
    g.SetClip(&clip, CombineModeIntersect);
    ImageAttributes ia;
    if (p.Bool(L"grayscale", false)) {
      ColorMatrix cm = {{{0.3f, 0.3f, 0.3f, 0, 0},
                         {0.59f, 0.59f, 0.59f, 0, 0},
                         {0.11f, 0.11f, 0.11f, 0, 0},
                         {0, 0, 0, 1, 0},
                         {0, 0, 0, 0, 1}}};
      ia.SetColorMatrix(&cm);
    }
    DrawImageFit(g, ci->img.get(), b, FitOf(p.Raw(L"fit", L"cover"), 0), &ia);
    g.Restore(gs);
  }

  void WIcon(Graphics& g, const WP& p, const RectF& b) {
    float d = std::min(b.Width, b.Height), cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    ARGB bg = p.Col(L"background", 0);
    float px = d * 0.82f;
    if (Visible(bg)) {
      SolidBrush bb(C(bg));
      g.FillEllipse(&bb, cx - d / 2, cy - d / 2, d, d);
      px = d * 0.5f;
    }
    auto f = MakeFont(IconFamily(), px);
    SolidBrush ib(C(p.Col(L"color", 0xFFFFFFFF)));
    DrawTextAt(g, IconGlyph(p.Raw(L"icon", L"heart")), *f, ib, cx, cy, 1, 1);
  }

  void FillAndStroke(Graphics& g, const WP& p, GraphicsPath& path, const RectF& b, ARGB defFill) {
    ARGB c1 = p.Col(L"color", defFill), c2 = p.Col(L"color2", 0);
    if (Visible(c1) || Visible(c2)) {
      auto br = FillBrush(b, c1, c2, p.F(L"gradient_angle", 90));
      g.FillPath(br.get(), &path);
    }
    float bw = p.F(L"border_width", 0);
    ARGB bc = p.Col(L"border", 0xFFFFFFFF);
    if (bw > 0 && Visible(bc)) {
      Pen pen(C(bc), bw);
      pen.SetLineJoin(LineJoinRound);
      g.DrawPath(&pen, &path);
    }
  }

  void WRect(Graphics& g, const WP& p, const RectF& b) {
    GraphicsPath path;
    float bw = p.F(L"border_width", 0);
    RectF r(b.X + bw / 2, b.Y + bw / 2, std::max(1.f, b.Width - bw), std::max(1.f, b.Height - bw));
    RoundRectPath(path, r, p.F(L"radius", 16));
    FillAndStroke(g, p, path, b, 0xFF1F2937);
  }

  void WEllipse(Graphics& g, const WP& p, const RectF& b) {
    GraphicsPath path;
    float bw = p.F(L"border_width", 0);
    path.AddEllipse(RectF(b.X + bw / 2, b.Y + bw / 2, std::max(1.f, b.Width - bw), std::max(1.f, b.Height - bw)));
    FillAndStroke(g, p, path, b, 0xFF22D3EE);
  }

  void WShape(Graphics& g, const WP& p, const RectF& b) {
    int n = (int)std::clamp(p.Num(L"sides", 5), 3.0, 32.0);
    bool star = p.Bool(L"star", true);
    float inner = std::clamp(p.F(L"inner", 50), 5.f, 100.f) / 100.f;
    float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2, rx = b.Width / 2, ry = b.Height / 2;
    std::vector<PointF> pts;
    int count = star ? n * 2 : n;
    for (int i = 0; i < count; ++i) {
      double a = -kPi / 2 + i * 2 * kPi / count;
      float k = (star && (i % 2)) ? inner : 1.f;
      pts.push_back(PointF(cx + (float)std::cos(a) * rx * k, cy + (float)std::sin(a) * ry * k));
    }
    GraphicsPath path;
    path.AddPolygon(pts.data(), (INT)pts.size());
    FillAndStroke(g, p, path, b, 0xFFFBBF24);
  }

  void WLine(Graphics& g, const WP& p, const RectF& b) {
    Pen pen(C(p.Col(L"color", 0xFFFFFFFF)), p.F(L"thickness", 3));
    bool round = ToLower(p.Raw(L"cap", L"round")) != L"flat";
    pen.SetStartCap(round ? LineCapRound : LineCapFlat);
    pen.SetEndCap(round ? LineCapRound : LineCapFlat);
    std::wstring dash = ToLower(p.Raw(L"dash", L"solid"));
    if (dash == L"dash") pen.SetDashStyle(DashStyleDash);
    if (dash == L"dot") pen.SetDashStyle(DashStyleDot);
    if (dash != L"solid") pen.SetDashCap(round ? DashCapRound : DashCapFlat);
    std::wstring dir = ToLower(p.Raw(L"dir", L"h"));
    float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    if (dir == L"v") g.DrawLine(&pen, cx, b.Y, cx, b.Y + b.Height);
    else if (dir == L"d1") g.DrawLine(&pen, b.X, b.Y, b.X + b.Width, b.Y + b.Height);
    else if (dir == L"d2") g.DrawLine(&pen, b.X, b.Y + b.Height, b.X + b.Width, b.Y);
    else g.DrawLine(&pen, b.X, cy, b.X + b.Width, cy);
  }

  void WCalendar(Graphics& g, const WP& p, const RectF& b) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    bool mondayFirst = p.Bool(L"monday_first", true), header = p.Bool(L"header", true);
    ARGB col = p.Col(L"color", 0xFFE5E7EB), acc = p.Col(L"accent", 0xFF22D3EE), muted = p.Col(L"muted", 0xFF6B7280);
    float y = b.Y;
    float rows = header ? 8.f : 7.f;
    float rowH = b.Height / rows;
    float colW = b.Width / 7;
    if (header) {
      auto fh = MakeFont(UiFamily(), rowH * 0.62f, true);
      SolidBrush hb(C(col));
      DrawTextAt(g, DateFmt(t, L"MMMM yyyy"), *fh, hb, b.X + b.Width / 2, y + rowH / 2, 1, 1);
      y += rowH;
    }
    static const wchar_t* names[] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"};
    auto fw = MakeFont(UiFamily(), rowH * 0.42f, true);
    SolidBrush mb(C(muted));
    for (int i = 0; i < 7; ++i)
      DrawTextAt(g, names[(i + (mondayFirst ? 1 : 0)) % 7], *fw, mb, b.X + colW * (i + 0.5f), y + rowH / 2, 1, 1);
    y += rowH;
    int firstDow = ((t.wDayOfWeek - (t.wDay - 1) % 7) + 7) % 7;  // 0 = Sunday
    int offset = mondayFirst ? (firstDow + 6) % 7 : firstDow;
    int days = DaysInMonth(t.wYear, t.wMonth);
    auto fd = MakeFont(NumFamily(), rowH * 0.5f);
    SolidBrush db(C(col)), ab(C(acc)), tb(Color(255, 8, 12, 18));
    for (int d = 1; d <= days; ++d) {
      int cell = offset + d - 1;
      float cx = b.X + colW * (cell % 7 + 0.5f), cy = y + rowH * (cell / 7 + 0.5f);
      if (d == t.wDay) {
        float r = std::min(colW, rowH) * 0.46f;
        g.FillEllipse(&ab, cx - r, cy - r, 2 * r, 2 * r);
        DrawTextAt(g, std::to_wstring(d), *fd, tb, cx, cy, 1, 1);
      } else {
        DrawTextAt(g, std::to_wstring(d), *fd, db, cx, cy, 1, 1);
      }
    }
  }

  void WCores(Graphics& g, const WP& p, const RectF& b, const SysStats& st) {
    std::vector<double> loads = st.cores;
    if (loads.empty()) loads.push_back(st.cpu);
    size_t n = loads.size();
    float gap = std::max(0.f, p.F(L"gap", 3));
    float bw = (b.Width - gap * (n - 1)) / n;
    if (bw < 1) {
      gap = 0;
      bw = b.Width / n;
    }
    float rad = std::min(p.F(L"radius", 3), bw / 2);
    ARGB track = p.Col(L"track", 0xFF1C2431), c1 = p.Col(L"color", 0xFF22D3EE), c2 = p.Col(L"color2", 0xFFA78BFA);
    LinearGradientBrush grad(RectF(b.X, b.Y - 1, b.Width, b.Height + 2), C(Visible(c2) ? c2 : c1), C(c1),
                             LinearGradientModeVertical);
    SolidBrush tb(C(track));
    for (size_t i = 0; i < n; ++i) {
      RectF r(b.X + i * (bw + gap), b.Y, bw, b.Height);
      GraphicsPath tp;
      RoundRectPath(tp, r, rad);
      if (Visible(track)) g.FillPath(&tb, &tp);
      double f = std::clamp(loads[i] / 100.0, 0.0, 1.0);
      if (f < 0.005) continue;
      RectF v(r.X, r.Y + r.Height * (float)(1 - f), r.Width, r.Height * (float)f);
      GraphicsPath vp;
      RoundRectPath(vp, v, rad);
      g.FillPath(&grad, &vp);
    }
  }

  std::wstring base_;

  void DrawWidget(Graphics& g, const Widget& w, const SysStats& st, FrameResult& fr) {
    WP p{this, w, base_};
    RectF b = w.Box();
    if (b.Width < 1 || b.Height < 1) return;
    const std::wstring& t = w.type;
    if (t == L"text") WText(g, p, b);
    else if (t == L"gauge") WGauge(g, p, b);
    else if (t == L"dial") WDial(g, p, b);
    else if (t == L"bar") WBar(g, p, b);
    else if (t == L"graph") WGraph(g, p, b, st);
    else if (t == L"stat") WStat(g, p, b);
    else if (t == L"clock")
      DrawClockFace(g, b.X + b.Width / 2, b.Y + b.Height / 2, std::min(b.Width, b.Height) / 2,
                    p.Col(L"color", 0xFFF3F4F6), p.Col(L"accent", 0xFFF97316), p.Col(L"face", 0),
                    p.Bool(L"seconds", true), p.Bool(L"ticks", true), p.Bool(L"numbers", false));
    else if (t == L"image") WImage(g, p, b, fr);
    else if (t == L"icon") WIcon(g, p, b);
    else if (t == L"rect") WRect(g, p, b);
    else if (t == L"ellipse") WEllipse(g, p, b);
    else if (t == L"shape") WShape(g, p, b);
    else if (t == L"line") WLine(g, p, b);
    else if (t == L"calendar") WCalendar(g, p, b);
    else if (t == L"cores") WCores(g, p, b, st);
  }

  void DrawWidgetFx(Graphics& g, const Widget& w, const SysStats& st, FrameResult& fr, int W, int H) {
    float opacity = (float)std::clamp(w.Num(L"opacity", 100), 0.0, 100.0);
    if (opacity <= 0) return;
    float angle = (float)w.Num(L"angle", 0);
    RectF b = w.Box();
    auto applyRotation = [&](Graphics& gg) {
      if (std::fabs(angle) > 0.01f) {
        gg.TranslateTransform(b.X + b.Width / 2, b.Y + b.Height / 2);
        gg.RotateTransform(angle);
        gg.TranslateTransform(-(b.X + b.Width / 2), -(b.Y + b.Height / 2));
      }
    };
    if (opacity >= 99.9f) {
      GraphicsState gs = g.Save();
      applyRotation(g);
      DrawWidget(g, w, st, fr);
      g.Restore(gs);
      return;
    }
    Bitmap layer(W, H, PixelFormat32bppPARGB);
    {
      Graphics lg(&layer);
      lg.SetSmoothingMode(SmoothingModeAntiAlias);
      lg.SetTextRenderingHint(TextRenderingHintAntiAlias);
      lg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
      lg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
      Matrix m;
      g.GetTransform(&m);
      lg.SetTransform(&m);
      applyRotation(lg);
      DrawWidget(lg, w, st, fr);
    }
    ColorMatrix cm = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, opacity / 100.f, 0}, {0, 0, 0, 0, 1}}};
    ImageAttributes ia;
    ia.SetColorMatrix(&cm);
    GraphicsState gs = g.Save();
    g.ResetTransform();
    g.DrawImage(&layer, RectF(0, 0, (REAL)W, (REAL)H), 0, 0, (REAL)W, (REAL)H, UnitPixel, &ia);
    g.Restore(gs);
  }

  void DrawLayoutModel(Graphics& g, const Layout& L, const std::wstring& base, const SysStats& st, int w, int h,
                       FrameResult& fr) {
    base_ = base;
    fr.dynamic = true;
    // background
    float lw = (float)L.width, lh = (float)L.height;
    g.Clear(C(L.background));
    GraphicsState gs0 = g.Save();
    g.ScaleTransform(w / lw, h / lh);
    RectF full(0, 0, lw, lh);
    if (Visible(L.background2) && L.backgroundStyle == L"radial") {
      GraphicsPath p;
      p.AddEllipse(RectF(-lw * 0.2f, -lh * 0.2f, lw * 1.4f, lh * 1.4f));
      PathGradientBrush pg(&p);
      pg.SetCenterColor(C(L.background2));
      Color sc = C(L.background);
      INT n = 1;
      pg.SetSurroundColors(&sc, &n);
      pg.SetCenterPoint(PointF(lw / 2, lh * 0.42f));
      g.FillRectangle(&pg, full);
    } else if (Visible(L.background2) && L.backgroundStyle == L"linear") {
      LinearGradientBrush lb(RectF(0, -1, lw, lh + 2), C(L.background), C(L.background2), LinearGradientModeVertical);
      g.FillRectangle(&lb, full);
    }
    if (!L.backgroundImage.empty()) {
      if (CachedImage* ci = GetImage(ResolvePath(L.backgroundImage, base), fr)) {
        DrawImageFit(g, ci->img.get(), full, L.backgroundFit);
        if (L.backgroundDim > 0) {
          SolidBrush dim(Color((BYTE)(L.backgroundDim * 255 / 100), 0, 0, 0));
          g.FillRectangle(&dim, full);
        }
      } else {
        fr.warning = L"Background picture not found: " + L.backgroundImage;
      }
    }
    for (auto& wd : L.widgets) {
      if (wd.Hidden()) continue;
      DrawWidgetFx(g, wd, st, fr, w, h);
    }
    g.Restore(gs0);
  }

  void DrawLayoutFromSettings(Graphics& g, int w, int h, const Settings& s, const SysStats& st, FrameResult& fr) {
    if (s.layoutModel) {
      DrawLayoutModel(g, *s.layoutModel, s.layoutBase.empty() ? ExeDir() : s.layoutBase, st, w, h, fr);
      return;
    }
    fr.dynamic = true;
    std::wstring path = ResolvePath(s.layoutPath, ExeDir());
    ULONGLONG now = GetTickCount64();
    if (path != layoutPath || now - layoutCheck >= 500) {
      layoutCheck = now;
      uint64_t stamp = FileStamp(path);
      if (path != layoutPath || stamp != layoutStamp) {
        layoutPath = path;
        layoutStamp = stamp;
        fileLayout = Layout();
        layoutOk = stamp != 0 && fileLayout.LoadFile(path);
        if (layoutOk)
          for (auto& wd : fileLayout.widgets) FillDefaults(wd);
      }
    }
    if (!layoutOk) {
      g.Clear(Color(255, 0, 0, 0));
      DrawMessage(g, w, h, L"Layout not found", path.empty() ? L"(no file selected)" : path);
      fr.warning = L"Layout file not found: " + path;
      return;
    }
    DrawLayoutModel(g, fileLayout, DirOf(path), st, w, h, fr);
  }
};

static void SetupGraphics(Graphics& g) {
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  g.SetTextRenderingHint(TextRenderingHintAntiAlias);
  g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
  g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
  g.SetCompositingQuality(CompositingQualityHighQuality);
}

Renderer::Renderer() : p_(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;

std::wstring Renderer::Expand(const std::wstring& tmpl, const SysStats& st, const std::wstring& baseDir) {
  p_->vars = Vars();
  BuildVars(st, p_->vars);
  return p_->Expand(tmpl, baseDir);
}

FrameResult Renderer::Render(const Settings& s, const SysStats& st, int w, int h, bool round) {
  FrameResult fr;
  fr.bmp = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
  {
    Graphics g(fr.bmp.get());
    SetupGraphics(g);
    p_->vars = Vars();
    BuildVars(st, p_->vars);
    switch (s.mode) {
      case Mode::Image: p_->DrawImageMode(g, w, h, s, fr); break;
      case Mode::Text: p_->DrawTextMode(g, w, h, s, round, fr); break;
      case Mode::Layout: p_->DrawLayoutFromSettings(g, w, h, s, st, fr); break;
      default: p_->DrawDashboard(g, w, h, s, st, fr); break;
    }
  }
  return fr;
}

FrameResult Renderer::RenderLayout(const Layout& layout, const std::wstring& baseDir, const SysStats& st, int w, int h) {
  FrameResult fr;
  fr.bmp = std::make_unique<Bitmap>(w, h, PixelFormat32bppARGB);
  {
    Graphics g(fr.bmp.get());
    SetupGraphics(g);
    p_->vars = Vars();
    BuildVars(st, p_->vars);
    p_->DrawLayoutModel(g, layout, baseDir, st, w, h, fr);
  }
  return fr;
}

bool Renderer::EncodeJpeg(Bitmap* src, int rotation, int quality, std::vector<uint8_t>* out) {
  out->clear();
  std::unique_ptr<Bitmap> b(src->Clone(0, 0, (INT)src->GetWidth(), (INT)src->GetHeight(), PixelFormat24bppRGB));
  if (!b || b->GetLastStatus() != Ok) return false;
  RotateFlipType rt = rotation == 90    ? Rotate90FlipNone
                      : rotation == 180 ? Rotate180FlipNone
                      : rotation == 270 ? Rotate270FlipNone
                                        : RotateNoneFlipNone;
  if (rt != RotateNoneFlipNone) b->RotateFlip(rt);
  CLSID clsid;
  if (!GetEncoderClsid(L"image/jpeg", &clsid)) return false;
  EncoderParameters ep;
  ULONG q = (ULONG)std::clamp(quality, 1, 100);
  ep.Count = 1;
  ep.Parameter[0].Guid = EncoderQuality;
  ep.Parameter[0].Type = EncoderParameterValueTypeLong;
  ep.Parameter[0].NumberOfValues = 1;
  ep.Parameter[0].Value = &q;
  IStream* stm = nullptr;
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stm))) return false;
  bool ok = false;
  if (b->Save(stm, &clsid, &ep) == Ok) {
    STATSTG stat{};
    if (SUCCEEDED(stm->Stat(&stat, STATFLAG_NONAME))) {
      out->resize((size_t)stat.cbSize.QuadPart);
      LARGE_INTEGER zero{};
      stm->Seek(zero, STREAM_SEEK_SET, nullptr);
      ULONG got = 0;
      ok = SUCCEEDED(stm->Read(out->data(), (ULONG)out->size(), &got)) && got == out->size();
    }
  }
  stm->Release();
  return ok;
}

bool Renderer::SavePng(Bitmap* src, const std::wstring& path) {
  CLSID clsid;
  if (!GetEncoderClsid(L"image/png", &clsid)) return false;
  return src->Save(path.c_str(), &clsid, nullptr) == Ok;
}

std::wstring Renderer::VariablesHelp() {
  return L"{time} {time_s} {time12} {hh} {mm} {ss} {date} {date_iso} {date_long} {date_full}\n"
         L"{weekday} {weekday_short} {month_name} {month_short} {day_num} {month_num} {year}\n"
         L"{cpu} {cpu_mhz} {cpu_ghz} {cores} {core0}..{coreN} {acpi_temp}\n"
         L"{ram} {ram_used} {ram_total} {ram_free}\n"
         L"{gpu} {gpu_temp} {gpu_mem} {gpu_mem_used} {gpu_mem_total} {gpu_power} {gpu_fan} {gpu_clock}\n"
         L"{net_down} {net_up} {net_down_kb} {net_up_kb} {net_down_mbit} {net_up_mbit}\n"
         L"{disk_c} {disk_c_free} {disk_c_total} (one set per drive letter) {disk_read} {disk_write}\n"
         L"{battery} {uptime} {uptime_h} {processes} {hostname} {user} {cpu_name} {gpu_name}\n"
         L"{file:path\\file.txt}   {cpu:1} = one decimal";
}
