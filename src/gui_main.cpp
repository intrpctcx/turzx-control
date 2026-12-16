// TurzxControl.exe: desktop app (dark theme, custom-drawn with GDI+).
#include "ui.h"  // first: sets up windows.h / winsock2.h in the right order

#include <dwmapi.h>
#include <shellapi.h>
#include <uxtheme.h>

#include <cmath>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

constexpr wchar_t kClassName[] = L"TurzxControlWnd";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"TurzxControl";
constexpr wchar_t kVersion[] = L"2.0";
constexpr float OX = 700, OW = kWinW - 28 - OX;

const wchar_t* kTextVars[] = {L"{time}",     L"{date_long}", L"{cpu}%",    L"{gpu_temp}\x00B0" L"C",
                              L"{ram}%",     L"{net_down}",  L"{weekday}", L"{time12}"};

RectF PreviewCardRect() { return R(268, 100, 408, kBottom - 100); }
RectF TextEditBox() { return R(OX + 18, 152, OW - 36, 104); }

// ---------------------------------------------------------------- system helpers
std::wstring ExePath() {
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
  buf.resize(n);
  return buf;
}

bool IsAutostart() {
  wchar_t buf[2048];
  DWORD cb = sizeof(buf);
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &cb) == ERROR_SUCCESS;
}

void SetAutostart(bool on) {
  if (on) {
    std::wstring cmd = L"\"" + ExePath() + L"\" --minimized";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
  } else {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
  }
}

void InvalidatePreview() {
  RectF r = PreviewCardRect();
  RECT rc{(LONG)r.X - 2, (LONG)r.Y - 2, (LONG)(r.X + r.Width) + 2, (LONG)(r.Y + r.Height) + 2};
  InvalidateRect(g.hwnd, &rc, FALSE);
}

void UpdateEditVisibility() {
  if (g.edit) ShowWindow(g.edit, g.page == PG_TEXT ? SW_SHOW : SW_HIDE);
}

std::wstring GetEditText() {
  int n = GetWindowTextLengthW(g.edit);
  std::wstring s(n + 1, L'\0');
  GetWindowTextW(g.edit, s.data(), n + 1);
  s.resize(n);
  return s;
}

void RefreshImageInfo() {
  std::wstring p = ResolvePath(g.s.imagePath, ExeDir());
  if (p == g.imgInfoPath) return;
  g.imgInfoPath = p;
  g.imgInfoLine.clear();
  g.imgInfoOk = false;
  if (p.empty()) return;
  WIN32_FILE_ATTRIBUTE_DATA fa{};
  if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fa)) {
    g.imgInfoLine = L"File not found";
    return;
  }
  double kb = (((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) / 1024.0;
  Image img(p.c_str());
  if (img.GetLastStatus() != Ok || img.GetWidth() == 0) {
    g.imgInfoLine = L"Unknown format";
    return;
  }
  UINT frames = 1;
  UINT dims = img.GetFrameDimensionsCount();
  if (dims > 0) {
    std::vector<GUID> ids(dims);
    img.GetFrameDimensionsList(ids.data(), dims);
    if (ids[0] == FrameDimensionTime) frames = img.GetFrameCount(&FrameDimensionTime);
  }
  std::wstring ext = ToLower(p.substr(p.find_last_of(L'.') + 1));
  CharUpperBuffW(ext.data(), (DWORD)ext.size());
  std::wstring size = kb < 1024 ? FormatNumber(kb, 0) + L" KB" : FormatNumber(kb / 1024.0, 1) + L" MB";
  g.imgInfoLine = FormatW(L"%u \x00D7 %u \x00B7 %s \x00B7 %s", img.GetWidth(), img.GetHeight(), ext.c_str(), size.c_str());
  if (frames > 1) g.imgInfoLine += FormatW(L" \x00B7 animated, %u frames", frames);
  g.imgInfoOk = true;
}

// Logo: dark disc + rings, like the app icon
void DrawLogo(Graphics& gr, float cx, float cy, float dd) {
  float r = dd / 2;
  SolidBrush b(C(0xFF161C28));
  gr.FillEllipse(&b, cx - r, cy - r, dd, dd);
  float w = dd * 0.11f;
  float r1 = r - w / 2 - dd * 0.05f;
  Pen p1(C(col::accent), w);
  p1.SetStartCap(LineCapRound);
  p1.SetEndCap(LineCapRound);
  gr.DrawArc(&p1, cx - r1, cy - r1, 2 * r1, 2 * r1, 135, 200);
  float r2 = r1 - w * 1.5f;
  Pen p2(C(0xFFA78BFA), w);
  p2.SetStartCap(LineCapRound);
  p2.SetEndCap(LineCapRound);
  gr.DrawArc(&p2, cx - r2, cy - r2, 2 * r2, 2 * r2, 135, 130);
  float dot = dd * 0.14f;
  SolidBrush wb(C(0xFFFFFFFF));
  gr.FillEllipse(&wb, cx - dot / 2, cy - dot / 2, dot, dot);
}

// ---------------------------------------------------------------- sidebar
void NavItem(Graphics& gr, int idx, float y, const wchar_t* icon, const std::wstring& label, bool live) {
  RectF r = R(12, y, 216, 40);
  bool sel = g.page == idx;
  if (sel) FillRound(gr, r, S(8), col::navSel);
  else if (Hot(ID_NAV, idx)) FillRound(gr, r, S(8), col::navHover);
  if (sel) FillRound(gr, RectF(r.X, r.Y + S(10), S(3), S(20)), S(1.5f), col::accent);
  Icon(gr, icon, g.f.icon.get(), sel ? col::accent : col::dim, r.X + S(26), r.Y + r.Height / 2);
  Str(gr, label, sel ? g.f.navSel.get() : g.f.nav.get(), sel ? col::text : col::dim,
      RectF(r.X + S(48), r.Y, r.Width - S(48) - S(26), r.Height), 0, 1);
  if (live) {  // mode currently shown on the screen
    float dx = r.X + r.Width - S(16), dy = r.Y + r.Height / 2;
    SolidBrush glow(CA(col::accent, 50));
    gr.FillEllipse(&glow, dx - S(7), dy - S(7), S(14), S(14));
    SolidBrush dot(C(col::accent));
    gr.FillEllipse(&dot, dx - S(3.5f), dy - S(3.5f), S(7), S(7));
  }
  AddHit(ID_NAV, idx, r);
}

void DrawSidebar(Graphics& gr) {
  SolidBrush sb(C(col::sidebar));
  gr.FillRectangle(&sb, R(0, 0, 240, kWinH));
  Pen edge(C(col::cardBorder), 1.f);
  gr.DrawLine(&edge, S(240) - 0.5f, 0.f, S(240) - 0.5f, S(kWinH));

  DrawLogo(gr, S(38), S(40), S(32));
  Str(gr, L"TURZX Control", g.f.brand.get(), col::text, R(64, 22, 170, 22), 0, 1);
  Str(gr, std::wstring(L"Open-source driver \x00B7 v") + kVersion, g.f.brandSub.get(), col::faint, R(64, 44, 170, 18), 0, 1);

  Section(gr, L"WHAT THE SCREEN SHOWS", 24, 90);
  int live = (int)g.s.mode;
  NavItem(gr, PG_DASH, 112, ico::dash, L"Dashboard", live == PG_DASH);
  NavItem(gr, PG_IMAGE, 156, ico::image, L"Image / GIF", live == PG_IMAGE);
  NavItem(gr, PG_TEXT, 200, ico::text, L"Text", live == PG_TEXT);
  NavItem(gr, PG_DESIGNER, 244, ico::layout, L"Designer", live == PG_DESIGNER);
  Section(gr, L"DEVICE", 24, 302);
  NavItem(gr, PG_SETTINGS, 324, ico::settings, L"Screen & settings", false);

  // search shortcut
  RectF sr = R(12, 384, 216, 36);
  bool hot = Hot(ID_D_SEARCH, 2);
  FillRound(gr, sr, S(8), hot ? col::btnHover : col::navHover);
  Icon(gr, ico::search, g.f.iconSm.get(), col::dim, sr.X + S(22), sr.Y + sr.Height / 2);
  Str(gr, L"Search", g.f.body.get(), col::dim, RectF(sr.X + S(40), sr.Y, S(100), sr.Height), 0, 1);
  RectF kb(sr.X + sr.Width - S(60), sr.Y + S(8), S(50), S(20));
  FillRound(gr, kb, S(5), col::btn);
  Str(gr, L"Ctrl+K", g.f.pill.get(), col::dim, kb, 1, 1);
  AddHit(ID_D_SEARCH, 2, sr);

  // device card
  Engine::Status st = g.engine.GetStatus();
  float cy = kBottom - 170;
  RectF card = R(12, cy, 216, 170);
  FillRound(gr, card, S(12), col::card);
  StrokeRound(gr, card, S(12), col::cardBorder);
  Icon(gr, ico::monitor, g.f.iconLg.get(), col::dim, S(36), S(cy + 26));
  Str(gr, st.connected ? st.model : std::wstring(L"TURZX screen"), g.f.bodySemi.get(), col::text, R(58, cy + 14, 160, 20), 0, 1);
  ARGB dotc = st.connected ? col::green : col::red;
  SolidBrush dot(C(dotc));
  gr.FillEllipse(&dot, S(59), S(cy + 40), S(7), S(7));
  Str(gr, st.connected ? L"Connected" : L"Not connected", g.f.caption.get(), dotc, R(72, cy + 34, 150, 18), 0, 1);
  std::wstring detail;
  if (st.connected) detail = L"Firmware " + Utf8ToWide(st.firmware) + FormatW(L"\n%d \x00D7 %d px", st.width, st.height);
  else detail = st.message.empty() ? L"Looking for the screen..." : st.message;
  Str(gr, detail, g.f.caption.get(), col::faint, R(26, cy + 60, 194, 48), 0, 0, true);
  Button(gr, ID_RECONNECT, R(24, cy + 122, 116, 34), L"Reconnect", ico::refresh);
  Button(gr, ID_QUIT, R(148, cy + 122, 68, 34), L"Quit");
}

// ---------------------------------------------------------------- header
void DrawHeader(Graphics& gr) {
  static const wchar_t* titles[] = {L"System dashboard", L"Image or animated GIF", L"Text", L"Designer",
                                    L"Screen & settings"};
  static const wchar_t* subs[] = {
      L"Time, CPU / GPU / RAM load, GPU temperature, network and disk, live.",
      L"A photo, a logo or an animation. Tip: drop a file on the window.",
      L"Any message, sized automatically, with live data.",
      L"Drag widgets around and add anything with search (Ctrl+K). The screen updates live.",
      L"Brightness, orientation, smoothness and startup."};
  Str(gr, titles[g.page], g.f.title.get(), col::text, R(268, 22, 620, 36), 0, 1);
  Str(gr, subs[g.page], g.f.sub.get(), col::dim, R(268, 58, 720, 22), 0, 1);

  Engine::Status st = g.engine.GetStatus();
  std::wstring label = st.connected ? L"Screen connected" : L"Screen not connected";
  ARGB c = st.connected ? col::green : col::red;
  float tw = TextW(gr, label, g.f.captionSemi.get());
  RectF pill(S(kWinW - 28) - tw - S(36), S(30), tw + S(36), S(28));
  FillRound(gr, pill, S(14), CA(c, 30).GetValue());
  StrokeRound(gr, pill, S(14), CA(c, 70).GetValue());
  SolidBrush dot(C(c));
  gr.FillEllipse(&dot, pill.X + S(13), pill.Y + S(10.5f), S(7), S(7));
  Str(gr, label, g.f.captionSemi.get(), c, RectF(pill.X + S(26), pill.Y, tw + S(8), pill.Height), 0, 1);
}

// ---------------------------------------------------------------- live preview card
void DrawPreviewCard(Graphics& gr) {
  RectF card = PreviewCardRect();
  SolidBrush bgb(C(col::bg));
  gr.FillRectangle(&bgb, Inflate(card, S(2), S(2)));
  FillRound(gr, card, S(14), col::card);
  StrokeRound(gr, card, S(14), col::cardBorder);

  Engine::Status st = g.engine.GetStatus();
  auto bmp = g.engine.GetPreview();
  float cx = card.X + card.Width / 2, cy = card.Y + S(226);
  float rB = S(178), rS = S(164);

  if (st.round) {
    for (int i = 14; i >= 1; --i) {
      SolidBrush sh(Color(7, 0, 0, 0));
      float rr = rB + S(1.6f) * i;
      gr.FillEllipse(&sh, cx - rr, cy - rr + S(10), 2 * rr, 2 * rr);
    }
    RectF bez(cx - rB, cy - rB, 2 * rB, 2 * rB);
    LinearGradientBrush bezel(bez, Color(255, 62, 67, 78), Color(255, 16, 18, 23), LinearGradientModeVertical);
    gr.FillEllipse(&bezel, bez);
    Pen rim(Color(60, 255, 255, 255), S(1));
    gr.DrawEllipse(&rim, Inflate(bez, -S(1), -S(1)));
    SolidBrush inner(Color(255, 5, 6, 8));
    gr.FillEllipse(&inner, cx - rS - S(5), cy - rS - S(5), 2 * (rS + S(5)), 2 * (rS + S(5)));
    RectF scr(cx - rS, cy - rS, 2 * rS, 2 * rS);
    GraphicsPath clip;
    clip.AddEllipse(scr);
    GraphicsState gs = gr.Save();
    gr.SetClip(&clip);
    if (bmp) {
      gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
      gr.DrawImage(bmp.get(), scr);
    } else {
      SolidBrush blk(Color(255, 0, 0, 0));
      gr.FillEllipse(&blk, scr);
    }
    gr.Restore(gs);
    Pen glare(Color(34, 255, 255, 255), S(2));
    glare.SetStartCap(LineCapRound);
    glare.SetEndCap(LineCapRound);
    gr.DrawArc(&glare, Inflate(scr, -S(6), -S(6)), 200, 60);
  } else {
    float bw = bmp ? (float)bmp->GetWidth() : 480.f, bh = bmp ? (float)bmp->GetHeight() : 480.f;
    float sc = std::min(S(330) / bw, S(330) / bh);
    RectF scr(cx - bw * sc / 2, cy - bh * sc / 2, bw * sc, bh * sc);
    RectF bez = Inflate(scr, S(12), S(12));
    LinearGradientBrush bezel(bez, Color(255, 62, 67, 78), Color(255, 16, 18, 23), LinearGradientModeVertical);
    GraphicsPath bp;
    RoundPath(bp, bez, S(16));
    gr.FillPath(&bezel, &bp);
    if (bmp) gr.DrawImage(bmp.get(), scr);
  }

  Str(gr, L"LIVE PREVIEW", g.f.section.get(), col::faint, RectF(card.X, card.Y + S(428), card.Width, S(18)), 1, 1);

  struct Tile {
    const wchar_t* label;
    std::wstring value;
  };
  Tile tiles[3] = {
      {L"FRAMES / S", st.connected ? FormatNumber(st.fps, 1) : L"--"},
      {L"LAST FRAME", st.connected && st.lastJpegBytes ? FormatNumber(st.lastJpegBytes / 1024.0, 0) + L" KB" : L"--"},
      {L"SENT", st.connected ? FormatW(L"%llu", (unsigned long long)st.frames) : L"--"},
  };
  float tw = (card.Width - S(32) - S(16)) / 3;
  for (int i = 0; i < 3; ++i) {
    RectF t(card.X + S(16) + (tw + S(8)) * i, card.Y + S(456), tw, S(62));
    FillRound(gr, t, S(10), col::input);
    Str(gr, tiles[i].label, g.f.section.get(), col::faint, RectF(t.X + S(12), t.Y + S(10), t.Width - S(16), S(16)), 0, 1);
    Str(gr, tiles[i].value, g.f.value.get(), col::text, RectF(t.X + S(12), t.Y + S(28), t.Width - S(16), S(26)), 0, 1);
  }

  std::wstring msg = st.message;
  if (!st.connected && msg.empty()) msg = L"Looking for the screen... retrying every 2 seconds.";
  if (st.connected && !st.lastAckOk) msg = L"The screen does not acknowledge the frames it receives.";
  if (!msg.empty()) {
    Icon(gr, ico::warn, g.f.iconSm.get(), col::amber, card.X + S(26), card.Y + S(544));
    Str(gr, msg, g.f.caption.get(), col::amber, RectF(card.X + S(40), card.Y + S(534), card.Width - S(56), S(64)), 0, 0, true);
  } else {
    Icon(gr, ico::info, g.f.iconSm.get(), col::faint, card.X + S(26), card.Y + S(544));
    Str(gr, L"The preview shows exactly the frame sent to the screen (before rotation).", g.f.caption.get(),
        col::faint, RectF(card.X + S(40), card.Y + S(534), card.Width - S(56), S(64)), 0, 0, true);
  }
}

// ---------------------------------------------------------------- pages
void FileBox(Graphics& gr, const RectF& r, const std::wstring& path, const std::wstring& emptyText) {
  InputBox(gr, r);
  if (Trim(path).empty()) {
    Str(gr, emptyText, g.f.body.get(), col::faint, RectF(r.X + S(12), r.Y, r.Width - S(24), r.Height), 0, 1);
    return;
  }
  std::wstring full = ResolvePath(path, ExeDir());
  bool ok = FileExists(full);
  Str(gr, FileNameOf(full), g.f.bodySemi.get(), ok ? col::text : col::red,
      RectF(r.X + S(12), r.Y + S(6), r.Width - S(24), r.Height / 2 - S(4)), 0, 1);
  Str(gr, ok ? DirOf(full) : L"File not found: " + DirOf(full), g.f.caption.get(), col::faint,
      RectF(r.X + S(12), r.Y + r.Height / 2, r.Width - S(24), r.Height / 2 - S(6)), 0, 1);
}

void PageDash(Graphics& gr) {
  float y = 100;
  Card(gr, R(OX, y, OW, 128), ico::image, L"Background picture");
  bool hasBg = !Trim(g.s.dashBgImage).empty();
  Button(gr, ID_DASH_BG_BROWSE, R(OX + OW - 18 - 104, y + 13, 104, 30), L"Browse...");
  if (hasBg) Button(gr, ID_DASH_BG_CLEAR, R(OX + OW - 18 - 104 - 8 - 80, y + 13, 80, 30), L"Remove");
  FileBox(gr, R(OX + 18, y + 58, OW - 36, 52), g.s.dashBgImage, L"None: default dark gradient");
  y += 128 + 14;

  Card(gr, R(OX, y, OW, 170), ico::color, L"Ring colors");
  struct Row {
    const wchar_t* label;
    int id;
    ARGB cur;
  } rows[] = {{L"CPU", ID_SW_CPU, g.s.colCpu}, {L"GPU", ID_SW_GPU, g.s.colGpu}, {L"RAM", ID_SW_RAM, g.s.colRam}};
  for (int i = 0; i < 3; ++i) {
    float ry = y + 58 + i * 36;
    SolidBrush b(C(rows[i].cur));
    gr.FillEllipse(&b, S(OX + 20), S(ry + 6), S(8), S(8));
    Str(gr, rows[i].label, g.f.bodySemi.get(), col::dim, R(OX + 36, ry, 50, 20), 0, 1);
    Swatches(gr, rows[i].id, S(OX + 92), S(ry), kAccentPalette, 9, rows[i].cur);
  }
  y += 170 + 14;

  Card(gr, R(OX, y, OW, 100), ico::disk, L"Disk shown");
  std::vector<std::wstring> opts;
  int sel = 0;
  for (size_t i = 0; i < g.disks.size(); ++i) {
    opts.push_back(std::wstring(1, g.disks[i]) + L":");
    if (g.disks[i] == g.s.dashDisk) sel = (int)i;
  }
  if (!opts.empty()) Segmented(gr, ID_DISK, R(OX + 18, y + 54, std::min(OW - 36, 72.f * opts.size()), 32), opts, sel);
  y += 100 + 14;

  Card(gr, R(OX, y, OW, kBottom - y), ico::info, L"What it shows");
  struct Line {
    const wchar_t* icon;
    const wchar_t* text;
  } lines[] = {{ico::clock, L"Time and date"},
               {ico::chip, L"CPU, GPU and RAM load (rings)"},
               {ico::temp, L"GPU temperature (NVIDIA cards)"},
               {ico::net, L"Network speed and disk space"}};
  for (int i = 0; i < 4; ++i) {
    float ly = y + 46 + i * 22;
    Icon(gr, lines[i].icon, g.f.iconSm.get(), col::faint, S(OX + 28), S(ly + 10));
    Str(gr, lines[i].text, g.f.body.get(), col::dim, R(OX + 46, ly, OW - 64, 20), 0, 1);
  }
  Button(gr, ID_OPEN_DESIGNER, R(OX + 18, y + 146, OW - 36, 36), L"Build your own screen in the Designer", ico::layout,
         true);
}

void PageImage(Graphics& gr) {
  RefreshImageInfo();
  float y = 100;
  Card(gr, R(OX, y, OW, 200), ico::image, L"File");
  RectF dz = R(OX + 18, y + 54, OW - 36, 128);
  bool hot = Hot(ID_IMG_DROP);
  FillRound(gr, dz, S(10), hot ? 0xFF141820 : col::input);
  {
    GraphicsPath p;
    RoundPath(p, Inflate(dz, -S(1), -S(1)), S(10));
    Pen pen(C(hot ? col::accent : 0xFF3A404C), S(1.5f));
    pen.SetDashStyle(DashStyleDash);
    gr.DrawPath(&pen, &p);
  }
  bool has = !Trim(g.s.imagePath).empty();
  Icon(gr, ico::image, g.f.iconXl.get(), hot ? col::accent : col::dim, dz.X + dz.Width / 2, dz.Y + S(36));
  if (has) {
    Str(gr, FileNameOf(g.imgInfoPath), g.f.bodySemi.get(), g.imgInfoOk ? col::text : col::red,
        RectF(dz.X + S(12), dz.Y + S(62), dz.Width - S(24), S(20)), 1, 1);
    Str(gr, g.imgInfoLine, g.f.caption.get(), col::dim, RectF(dz.X + S(12), dz.Y + S(82), dz.Width - S(24), S(18)), 1, 1);
    Str(gr, L"Click or drop another file to change it", g.f.caption.get(), col::faint,
        RectF(dz.X + S(12), dz.Y + S(102), dz.Width - S(24), S(18)), 1, 1);
  } else {
    Str(gr, L"Drop a picture here", g.f.bodySemi.get(), col::text, RectF(dz.X, dz.Y + S(66), dz.Width, S(20)), 1, 1);
    Str(gr, L"or click to browse \x00B7 PNG, JPG, BMP, animated GIF", g.f.caption.get(), col::faint,
        RectF(dz.X, dz.Y + S(88), dz.Width, S(18)), 1, 1);
  }
  AddHit(ID_IMG_DROP, -1, dz);
  y += 200 + 14;

  Card(gr, R(OX, y, OW, 100), ico::sliders, L"Framing");
  Segmented(gr, ID_IMG_FIT, R(OX + 18, y + 54, OW - 36, 32), {L"Fill the screen", L"Whole picture", L"Stretch"}, g.s.imageFit);
  y += 100 + 14;

  Card(gr, R(OX, y, OW, 96), ico::color, L"Background color");
  Swatches(gr, ID_SW_IMGBG, S(OX + 20), S(y + 56), kBgPalette, 8, g.s.imageBg);
  y += 96 + 14;

  Card(gr, R(OX, y, OW, kBottom - y), ico::info, L"Good to know");
  Str(gr, L"The screen is round: with \x201C" L"Fill the screen\x201D, keep the subject in the middle of the picture. "
          L"Animated GIFs play at their original speed. In the Designer you can also place several pictures and mix "
          L"them with live data.",
      g.f.body.get(), col::dim, R(OX + 18, y + 50, OW - 36, 100), 0, 0, true);
}

void PageText(Graphics& gr) {
  float y = 100;
  Card(gr, R(OX, y, OW, 244), ico::text, L"Text shown");
  InputBox(gr, TextEditBox(), g.editFocus);
  Str(gr, L"Insert:", g.f.caption.get(), col::faint, R(OX + 18, y + 168, 60, 24), 0, 1);
  float cx = S(OX + 80), cy = S(y + 168);
  for (int i = 0; i < (int)std::size(kTextVars); ++i) {
    float w = TextW(gr, kTextVars[i], g.f.caption.get()) + S(20);
    if (cx + w > S(OX + OW - 18)) {
      cx = S(OX + 80);
      cy += S(30);
    }
    Chip(gr, ID_TXT_VAR, i, RectF(cx, cy, w, S(24)), kTextVars[i]);
    cx += w + S(6);
  }
  y += 244 + 14;

  Card(gr, R(OX, y, OW, 290), ico::sliders, L"Style");
  Slider(gr, ID_TXT_SIZE, R(OX + 18, y + 50, OW - 36, 46), L"Text size", (float)g.s.textSize, 0, 200,
         g.s.textSize == 0 ? std::wstring(L"Automatic") : FormatW(L"%d px", g.s.textSize));
  Toggle(gr, ID_TXT_BOLD, R(OX + 18, y + 104, OW - 36, 32), L"Bold text", L"", g.s.textBold);
  Str(gr, L"Text color", g.f.body.get(), col::dim, R(OX + 18, y + 146, 200, 20), 0, 1);
  Swatches(gr, ID_SW_TXT, S(OX + 20), S(y + 172), kAccentPalette, 9, g.s.textColor);
  Str(gr, L"Background color", g.f.body.get(), col::dim, R(OX + 18, y + 206, 200, 20), 0, 1);
  Swatches(gr, ID_SW_TXTBG, S(OX + 20), S(y + 232), kBgPalette, 8, g.s.textBg);
}

void PageSettings(Graphics& gr) {
  float y = 100;
  Card(gr, R(OX, y, OW, 114), ico::bright, L"Brightness");
  Button(gr, ID_SCREEN_OFF, R(OX + OW - 18 - 170, y + 13, 170, 30), g.screenOff ? L"Turn the screen on" : L"Turn the screen off",
         ico::power);
  bool untouched = g.s.brightness < 0;
  Slider(gr, ID_BRIGHT, R(OX + 18, y + 54, OW - 36, 46), L"Level", untouched ? 100.f : (float)g.s.brightness, 0, 100,
         untouched ? std::wstring(L"Unchanged") : FormatW(L"%d %%", g.s.brightness), untouched);
  y += 114 + 14;

  Card(gr, R(OX, y, OW, 100), ico::rotate, L"Orientation");
  Segmented(gr, ID_ROT, R(OX + 18, y + 54, OW - 36, 32), {L"0\x00B0", L"90\x00B0", L"180\x00B0", L"270\x00B0"},
            std::clamp(g.s.rotation / 90, 0, 3));
  y += 100 + 14;

  Card(gr, R(OX, y, OW, 164), ico::pulse, L"Smoothness and quality");
  Slider(gr, ID_FPS, R(OX + 18, y + 50, OW - 36, 46), L"Frames per second", (float)g.s.fps, 1, 30, FormatW(L"%d", g.s.fps));
  Slider(gr, ID_QUALITY, R(OX + 18, y + 104, OW - 36, 46), L"JPEG quality", (float)g.s.jpegQuality, 50, 100,
         FormatW(L"%d", g.s.jpegQuality));
  y += 164 + 14;

  Card(gr, R(OX, y, OW, kBottom - y), ico::power, L"Startup");
  Toggle(gr, ID_AUTOSTART, R(OX + 18, y + 48, OW - 36, 40), L"Start with Windows", L"When you sign in", IsAutostart());
  Toggle(gr, ID_STARTMIN, R(OX + 18, y + 94, OW - 36, 40), L"Start minimized", L"Straight to the notification area",
         g.s.startMinimized);
  Str(gr, L"Keyboard: Ctrl+K opens the search from any page. Press ? in the search for all shortcuts.",
      g.f.caption.get(), col::faint, R(OX + 18, y + 146, OW - 36, 40), 0, 0, true);
}

void PaintAll(Graphics& gr) {
  g.hits.clear();
  gr.Clear(C(col::bg));
  DrawSidebar(gr);
  DrawHeader(gr);
  switch (g.page) {
    case PG_DESIGNER: DesignerPaint(gr); break;
    case PG_IMAGE:
      DrawPreviewCard(gr);
      PageImage(gr);
      break;
    case PG_TEXT:
      DrawPreviewCard(gr);
      PageText(gr);
      break;
    case PG_SETTINGS:
      DrawPreviewCard(gr);
      PageSettings(gr);
      break;
    default:
      DrawPreviewCard(gr);
      PageDash(gr);
      break;
  }
  if (PaletteIsOpen()) {
    g.hits.clear();  // the palette is modal
    PalettePaint(gr);
  }
}

void SetupGraphics(Graphics& gr) {
  gr.SetSmoothingMode(SmoothingModeAntiAlias);
  gr.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
  gr.SetPixelOffsetMode(PixelOffsetModeHalf);
  gr.SetInterpolationMode(InterpolationModeHighQualityBicubic);
}

void EnsureBackBuffer(HDC hdc) {
  RECT rc;
  GetClientRect(g.hwnd, &rc);
  int w = std::max(1L, rc.right), h = std::max(1L, rc.bottom);
  if (g.memDC && w == g.bufW && h == g.bufH) return;
  if (g.memDC) {
    SelectObject(g.memDC, g.memOld);
    DeleteObject(g.memBmp);
    DeleteDC(g.memDC);
  }
  g.memDC = CreateCompatibleDC(hdc);
  g.memBmp = CreateCompatibleBitmap(hdc, w, h);
  g.memOld = SelectObject(g.memDC, g.memBmp);
  g.bufW = w;
  g.bufH = h;
  g.fullDirty = true;
}

void FreeBackBuffer() {
  if (!g.memDC) return;
  SelectObject(g.memDC, g.memOld);
  DeleteObject(g.memBmp);
  DeleteDC(g.memDC);
  g.memDC = nullptr;
}

// ---------------------------------------------------------------- interactions
void SetSwatch(ARGB* target, const ARGB* pal, int n, int idx) {
  if (idx < n) *target = pal[idx];
  else if (!PickColor(target)) return;
  Apply();
}

void OnClick(int id, int idx) {
  if (id >= ID_D_FIRST) {
    if (id == ID_D_SEARCH) OpenPalette(SearchScope::All);
    else DesignerClick(id, idx);
    InvalidateAll();
    return;
  }
  switch (id) {
    case ID_NAV: GoToPage(idx); return;
    case ID_OPEN_DESIGNER: GoToPage(PG_DESIGNER); return;
    case ID_RECONNECT: g.engine.Reconnect(); break;
    case ID_QUIT: DestroyWindow(g.hwnd); return;
    case ID_DASH_BG_BROWSE: {
      std::wstring p;
      if (PickFile(kImageFilter, g.s.dashBgImage, &p)) {
        g.s.dashBgImage = p;
        Apply();
      }
      break;
    }
    case ID_DASH_BG_CLEAR:
      g.s.dashBgImage.clear();
      Apply();
      break;
    case ID_SW_CPU: SetSwatch(&g.s.colCpu, kAccentPalette, 9, idx); break;
    case ID_SW_GPU: SetSwatch(&g.s.colGpu, kAccentPalette, 9, idx); break;
    case ID_SW_RAM: SetSwatch(&g.s.colRam, kAccentPalette, 9, idx); break;
    case ID_DISK:
      if (idx >= 0 && idx < (int)g.disks.size()) {
        g.s.dashDisk = g.disks[idx];
        Apply();
      }
      break;
    case ID_IMG_DROP: {
      std::wstring p;
      if (PickFile(kImageFilter, g.s.imagePath, &p)) {
        g.s.imagePath = p;
        Apply();
      }
      break;
    }
    case ID_IMG_FIT:
      g.s.imageFit = std::clamp(idx, 0, 2);
      Apply();
      break;
    case ID_SW_IMGBG: SetSwatch(&g.s.imageBg, kBgPalette, 8, idx); break;
    case ID_TXT_VAR:
      if (idx >= 0 && idx < (int)std::size(kTextVars) && g.edit) {
        SetFocus(g.edit);
        SendMessageW(g.edit, EM_REPLACESEL, TRUE, (LPARAM)kTextVars[idx]);
      }
      break;
    case ID_TXT_BOLD:
      g.s.textBold = !g.s.textBold;
      Apply();
      break;
    case ID_SW_TXT: SetSwatch(&g.s.textColor, kAccentPalette, 9, idx); break;
    case ID_SW_TXTBG: SetSwatch(&g.s.textBg, kBgPalette, 8, idx); break;
    case ID_SCREEN_OFF: SetScreenOff(!g.screenOff); break;
    case ID_ROT:
      g.s.rotation = std::clamp(idx, 0, 3) * 90;
      Apply();
      break;
    case ID_AUTOSTART: SetAutostart(!IsAutostart()); break;
    case ID_STARTMIN:
      g.s.startMinimized = !g.s.startMinimized;
      Apply();
      break;
  }
  InvalidateAll();
}

void OnSlider(int id, float v, bool final) {
  int iv = (int)std::lround(v);
  switch (id) {
    case ID_BRIGHT:
      if (iv != g.s.brightness || g.screenOff) {
        g.s.brightness = iv;
        g.screenOff = false;
        g.engine.SetBrightness(iv);
      }
      if (final) g.s.Save(g.settingsPath);
      break;
    case ID_FPS:
      if (iv != g.s.fps) {
        g.s.fps = std::clamp(iv, 1, 30);
        Apply(false);
      }
      if (final) g.s.Save(g.settingsPath);
      break;
    case ID_QUALITY:
      if (iv != g.s.jpegQuality) {
        g.s.jpegQuality = std::clamp(iv, 50, 100);
        Apply(false);
      }
      if (final) g.s.Save(g.settingsPath);
      break;
    case ID_TXT_SIZE: {
      int sz = iv < 8 ? 0 : iv;
      if (sz != g.s.textSize) {
        g.s.textSize = sz;
        Apply(false);
      }
      if (final) g.s.Save(g.settingsPath);
      break;
    }
    default: DesignerSlider(id, v, final); break;
  }
  InvalidateAll();
}

void SliderFromX(const Hit& h, float x, bool final) {
  float t = h.x1 > h.x0 ? std::clamp((x - h.x0) / (h.x1 - h.x0), 0.f, 1.f) : 0.f;
  OnSlider(h.id, h.vmin + t * (h.vmax - h.vmin), final);
}

void HandleDrop(const std::wstring& path, float x, float y) {
  std::wstring ext = ToLower(path.substr(path.find_last_of(L'.') + 1));
  if (g.page == PG_DESIGNER) {
    DesignerDrop(path, x, y);
  } else if (ext == L"ini") {
    DesignerOpenFile(path);
  } else {
    g.s.imagePath = path;
    GoToPage(PG_IMAGE);
    Apply();
  }
  InvalidateAll();
}

// ---------------------------------------------------------------- notification area
void AddTray() {
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = g.hwnd;
  nid.uID = 1;
  nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  nid.uCallbackMessage = WM_APP_TRAY;
  nid.hIcon = g.iconSmall;
  wcscpy_s(nid.szTip, L"TURZX Control");
  g.trayAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
}

void RemoveTray() {
  if (!g.trayAdded) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = g.hwnd;
  nid.uID = 1;
  Shell_NotifyIconW(NIM_DELETE, &nid);
  g.trayAdded = false;
}

void UpdateTrayTip(bool connected) {
  if (!g.trayAdded) return;
  NOTIFYICONDATAW nid{};
  nid.cbSize = sizeof(nid);
  nid.hWnd = g.hwnd;
  nid.uID = 1;
  nid.uFlags = NIF_TIP;
  wcscpy_s(nid.szTip, connected ? L"TURZX Control: screen connected" : L"TURZX Control: screen not connected");
  Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void HideToTray() {
  DesignerFlush();
  ShowWindow(g.hwnd, SW_HIDE);
  if (g.trayAdded && !g.trayHintShown) {
    g.trayHintShown = true;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    wcscpy_s(nid.szInfoTitle, L"TURZX Control keeps running");
    wcscpy_s(nid.szInfo, L"The screen stays driven. Click the icon to reopen, right-click to quit.");
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
  }
}

void ShowFromTray() {
  ShowWindow(g.hwnd, SW_SHOW);
  ShowWindow(g.hwnd, SW_RESTORE);
  SetForegroundWindow(g.hwnd);
  InvalidateAll();
}

// ---------------------------------------------------------------- window
void CreateEditControl() {
  RectF r = TextEditBox();
  g.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL,
                           (int)(r.X + S(10)), (int)(r.Y + S(8)), (int)(r.Width - S(14)), (int)(r.Height - S(14)),
                           g.hwnd, (HMENU)(INT_PTR)500, g.inst, nullptr);
  SetWindowTheme(g.edit, L"DarkMode_Explorer", nullptr);
  SendMessageW(g.edit, WM_SETFONT, (WPARAM)g.editFont, TRUE);
  SendMessageW(g.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM((int)S(2), (int)S(2)));
  SetWindowTextW(g.edit, g.s.text.c_str());
}

float MX(LPARAM lp) { return (float)(short)LOWORD(lp); }
float MY(LPARAM lp) { return (float)(short)HIWORD(lp); }

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (g.taskbarCreatedMsg && msg == g.taskbarCreatedMsg) {
    g.trayAdded = false;
    AddTray();
    return 0;
  }
  switch (msg) {
    case WM_CREATE: {
      g.hwnd = hwnd;
      BOOL dark = TRUE;
      DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
      COLORREF cap = RGB(11, 13, 17), txt = RGB(232, 234, 237);
      DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof(cap));
      DwmSetWindowAttribute(hwnd, 36 /*DWMWA_TEXT_COLOR*/, &txt, sizeof(txt));
      CreateEditControl();
      UpdateEditVisibility();
      DragAcceptFiles(hwnd, TRUE);
      ChangeWindowMessageFilterEx(hwnd, WM_DROPFILES, MSGFLT_ALLOW, nullptr);
      ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
      ChangeWindowMessageFilterEx(hwnd, 0x0049 /*WM_COPYGLOBALDATA*/, MSGFLT_ALLOW, nullptr);
      AddTray();
      return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC hdc = BeginPaint(hwnd, &ps);
      EnsureBackBuffer(hdc);
      {
        Graphics gr(g.memDC);
        SetupGraphics(gr);
        if (g.fullDirty || g.page == PG_DESIGNER || PaletteIsOpen()) {
          PaintAll(gr);
          g.fullDirty = false;
        } else {
          DrawPreviewCard(gr);
        }
      }
      BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
             g.memDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_APP_FRAME: {
      g.engine.AckNotify();
      Engine::Status st = g.engine.GetStatus();
      bool changed = !g.haveStatus || st.connected != g.lastStatus.connected || st.model != g.lastStatus.model ||
                     st.firmware != g.lastStatus.firmware || (!st.connected && st.message != g.lastStatus.message);
      if (!g.haveStatus || st.connected != g.lastStatus.connected) UpdateTrayTip(st.connected);
      g.lastStatus = st;
      g.haveStatus = true;
      if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
        if (changed) InvalidateAll();
        else if (g.page == PG_DESIGNER) DesignerFrame();
        else if (!PaletteIsOpen()) InvalidatePreview();
      }
      return 0;
    }
    case WM_APP_ENDEDIT:
      if (DesignerOwnsEdit((HWND)lp)) DesignerEndEdit(wp != 0);
      return 0;
    case WM_CTLCOLOREDIT: {
      HDC hdc = (HDC)wp;
      SetTextColor(hdc, RGB(232, 234, 237));
      SetBkColor(hdc, RGB(14, 16, 21));
      return (LRESULT)g.editBrush;
    }
    case WM_SETCURSOR:
      if ((HWND)wp == hwnd && LOWORD(lp) == HTCLIENT) {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        LPCWSTR cur = nullptr;
        if (!PaletteIsOpen() && g.page == PG_DESIGNER) cur = DesignerCursor((float)pt.x, (float)pt.y);
        if (!cur) cur = g.hotId ? IDC_HAND : IDC_ARROW;
        SetCursor(LoadCursor(nullptr, cur));
        return TRUE;
      }
      break;
    case WM_MOUSEMOVE: {
      float x = MX(lp), y = MY(lp);
      if (!g.tracking) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        g.tracking = true;
      }
      if (PaletteIsOpen()) {
        PaletteMouseMove(x, y);
        return 0;
      }
      bool buttonDown = (wp & MK_LBUTTON) != 0;
      if (g.page == PG_DESIGNER && DesignerDragging()) {
        if (buttonDown) DesignerMouseMove(x, y);
        else DesignerMouseUp(x, y);  // button released while the capture was lost
        return 0;
      }
      if (g.activeId) {
        if (const Hit* h = FindHit(g.activeId, g.activeIdx); h && h->slider) {
          SliderFromX(*h, x, !buttonDown);
          if (!buttonDown) {
            g.activeId = 0;
            g.activeIdx = -1;
          }
          return 0;
        }
      }
      const Hit* h = HitAt(x, y);
      int id = h ? h->id : 0, idx = h ? h->idx : -1;
      if (id != g.hotId || idx != g.hotIdx) {
        g.hotId = id;
        g.hotIdx = idx;
        InvalidateAll();
      }
      if (g.page == PG_DESIGNER) DesignerHover(x, y);
      return 0;
    }
    case WM_MOUSELEAVE:
      g.tracking = false;
      if (g.hotId && !g.activeId) {
        g.hotId = 0;
        g.hotIdx = -1;
        InvalidateAll();
      }
      return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      float x = MX(lp), y = MY(lp);
      SetFocus(hwnd);
      if (PaletteIsOpen()) {
        PaletteMouseDown(x, y);
        return 0;
      }
      if (g.page == PG_DESIGNER && DesignerMouseDown(x, y, msg == WM_LBUTTONDBLCLK)) {
        SetCapture(hwnd);
        return 0;
      }
      const Hit* h = HitAt(x, y);
      if (h) {
        g.activeId = h->id;
        g.activeIdx = h->idx;
        g.hotId = h->id;
        g.hotIdx = h->idx;
        SetCapture(hwnd);
        if (h->slider) SliderFromX(*h, x, false);
        InvalidateAll();
      }
      return 0;
    }
    case WM_LBUTTONUP: {
      float x = MX(lp), y = MY(lp);
      if (g.page == PG_DESIGNER && DesignerDragging()) {
        if (GetCapture() == hwnd) ReleaseCapture();
        DesignerMouseUp(x, y);
        return 0;
      }
      int id = g.activeId, idx = g.activeIdx;
      g.activeId = 0;
      g.activeIdx = -1;
      if (GetCapture() == hwnd) ReleaseCapture();
      if (!id) return 0;
      const Hit* hs = FindHit(id, idx);
      if (hs && hs->slider) {
        SliderFromX(*hs, x, true);
        return 0;
      }
      const Hit* h = HitAt(x, y);
      if (h && h->id == id && h->idx == idx) OnClick(id, idx);
      else InvalidateAll();
      return 0;
    }
    case WM_RBUTTONUP:
      if (!PaletteIsOpen() && g.page == PG_DESIGNER) DesignerContextMenu(MX(lp), MY(lp));
      return 0;
    case WM_MOUSEWHEEL: {
      POINT pt{(short)LOWORD(lp), (short)HIWORD(lp)};
      ScreenToClient(hwnd, &pt);
      int delta = GET_WHEEL_DELTA_WPARAM(wp);
      if (PaletteIsOpen()) {
        PaletteWheel(delta);
        return 0;
      }
      if (g.page == PG_DESIGNER && DesignerWheel((float)pt.x, (float)pt.y, delta)) return 0;
      const Hit* h = HitAt((float)pt.x, (float)pt.y);
      if (h && h->slider) {
        int step = delta > 0 ? 1 : -1;
        float cur = 0;
        if (h->id == ID_BRIGHT) cur = g.s.brightness < 0 ? 100.f : (float)g.s.brightness;
        else if (h->id == ID_FPS) cur = (float)g.s.fps;
        else if (h->id == ID_QUALITY) cur = (float)g.s.jpegQuality;
        else if (h->id == ID_TXT_SIZE) cur = (float)std::max(g.s.textSize, 7);
        else return 0;
        OnSlider(h->id, std::clamp(cur + step * (h->id == ID_TXT_SIZE || h->id == ID_BRIGHT ? 2.f : 1.f), h->vmin, h->vmax), true);
      }
      return 0;
    }
    case WM_KEYDOWN:
      if (PaletteIsOpen()) {
        PaletteKey(wp);
        return 0;
      }
      if (wp == 'K' && GetKeyState(VK_CONTROL) < 0) {
        OpenPalette(SearchScope::All);
        return 0;
      }
      if (g.page == PG_DESIGNER && DesignerKey(wp)) return 0;
      break;
    case WM_CHAR:
      if (PaletteIsOpen()) {
        PaletteChar((wchar_t)wp);
        return 0;
      }
      if (wp == L'/' || wp == L'?') {
        OpenPalette(SearchScope::All);
        if (wp == L'?') PaletteChar(L'?');
        return 0;
      }
      return 0;
    case WM_CAPTURECHANGED:  // presses and drags end on button-up (or on a move without the button)
      return 0;
    case WM_DROPFILES: {
      HDROP drop = (HDROP)wp;
      wchar_t path[MAX_PATH * 4];
      POINT pt{};
      DragQueryPoint(drop, &pt);
      if (DragQueryFileW(drop, 0, path, (UINT)std::size(path))) HandleDrop(path, (float)pt.x, (float)pt.y);
      DragFinish(drop);
      SetForegroundWindow(hwnd);
      return 0;
    }
    case WM_COMMAND:
      if ((HWND)lp == g.edit && g.edit) {
        WORD code = HIWORD(wp);
        if (code == EN_CHANGE) SetTimer(hwnd, TIMER_EDIT, 400, nullptr);
        if (code == EN_SETFOCUS || code == EN_KILLFOCUS) {
          g.editFocus = code == EN_SETFOCUS;
          InvalidateAll();
        }
        return 0;
      }
      if (lp && DesignerOwnsEdit((HWND)lp)) {
        if (HIWORD(wp) == EN_CHANGE) DesignerEditChanged();
        return 0;
      }
      if (LOWORD(wp) == 301) DestroyWindow(hwnd);  // tray menu: Quit
      if (LOWORD(wp) == 300) ShowFromTray();       // tray menu: Open
      return 0;
    case WM_TIMER:
      if (wp == TIMER_EDIT) {
        KillTimer(hwnd, TIMER_EDIT);
        g.s.text = GetEditText();
        Apply();
      } else {
        DesignerTimer(wp);
      }
      return 0;
    case WM_APP_TRAY:
      switch (LOWORD(lp)) {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK: ShowFromTray(); break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU: {
          HMENU m = CreatePopupMenu();
          AppendMenuW(m, MF_STRING, 300, L"Open TURZX Control");
          AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
          AppendMenuW(m, MF_STRING, 301, L"Quit");
          SetMenuDefaultItem(m, 300, FALSE);
          POINT pt;
          GetCursorPos(&pt);
          SetForegroundWindow(hwnd);
          TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
          PostMessageW(hwnd, WM_NULL, 0, 0);
          DestroyMenu(m);
          break;
        }
      }
      return 0;
    case WM_SYSCOMMAND:
      if ((wp & 0xFFF0) == SC_MINIMIZE) {
        HideToTray();
        return 0;
      }
      break;
    case WM_CLOSE: HideToTray(); return 0;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION:
      if (wp) {
        DesignerFlush();
        g.s.Save(g.settingsPath);
        g.engine.Stop();
      }
      return 0;
    case WM_DESTROY:
      KillTimer(hwnd, TIMER_EDIT);
      DesignerFlush();
      if (g.edit) g.s.text = GetEditText();
      g.s.Save(g.settingsPath);
      RemoveTray();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

void SetScreenOff(bool off) {
  if (off) {
    g.brightnessBeforeOff = g.s.brightness < 0 ? 100 : g.s.brightness;
    g.engine.SetBrightness(0);
    g.screenOff = true;
  } else {
    g.s.brightness = g.brightnessBeforeOff;
    g.engine.SetBrightness(g.s.brightness);
    g.screenOff = false;
    g.s.Save(g.settingsPath);
  }
  InvalidateAll();
}

void GoToPage(int page) {
  DesignerEndEdit(true);
  g.page = page;
  if (page <= PG_DESIGNER && (int)g.s.mode != page) {
    g.s.mode = (Mode)page;
    Apply();
  }
  UpdateEditVisibility();
  InvalidateAll();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
  HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\TurzxControl.SingleInstance");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    if (HWND other = FindWindowW(kClassName, nullptr)) {
      ShowWindow(other, SW_SHOW);
      ShowWindow(other, SW_RESTORE);
      SetForegroundWindow(other);
    }
    return 0;
  }

  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  GdiplusStartupInput gsi;
  ULONG_PTR gdiToken = 0;
  GdiplusStartup(&gdiToken, &gsi, nullptr);
  INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);

  g.inst = inst;
  float dpiScale = GetDpiForSystem() / 96.f;
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  float fit = std::min((work.right - work.left) * 0.95f / kWinW, (work.bottom - work.top - 48) * 0.95f / kWinH);
  g.scale = std::max(0.7f, std::min(dpiScale, fit));

  g.settingsPath = SettingsPath();
  bool firstRun = !FileExists(g.settingsPath);
  g.s.Load(g.settingsPath);
  if (firstRun) g.s.Save(g.settingsPath);
  g.page = (int)g.s.mode;
  g.taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

  DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if (!(mask & (1u << i))) continue;
    wchar_t root[4] = {(wchar_t)(L'A' + i), L':', L'\\', 0};
    if (GetDriveTypeW(root) == DRIVE_FIXED) g.disks.push_back(root[0]);
  }

  CreateFonts();
  LOGFONTW lf{};
  lf.lfHeight = -(LONG)std::lround(S(14));
  lf.lfQuality = CLEARTYPE_QUALITY;
  wcscpy_s(lf.lfFaceName, L"Segoe UI");
  g.editFont = CreateFontIndirectW(&lf);
  g.editBrush = CreateSolidBrush(RGB(14, 16, 21));
  g.iconBig = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
  g.iconSmall = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

  WNDCLASSEXW wc{sizeof(wc)};
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kClassName;
  wc.hIcon = g.iconBig;
  wc.hIconSm = g.iconSmall;
  RegisterClassExW(&wc);

  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  RECT r{0, 0, (LONG)std::lround(S(kWinW)), (LONG)std::lround(S(kWinH))};
  AdjustWindowRectEx(&r, style, FALSE, 0);
  int ww = r.right - r.left, wh = r.bottom - r.top;
  int x = work.left + ((work.right - work.left) - ww) / 2, y = work.top + ((work.bottom - work.top) - wh) / 2;
  HWND hwnd = CreateWindowExW(0, kClassName, L"TURZX Control", style, x, y, ww, wh, nullptr, nullptr, inst, nullptr);
  if (!hwnd) return 1;

  DesignerInit();  // loads (or creates) the Designer layout before the engine starts
  g.engine.Start(hwnd, WM_APP_FRAME, g.s);

  bool minimized = (cmdLine && wcsstr(cmdLine, L"--minimized")) || g.s.startMinimized;
  if (!minimized) {
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
  } else {
    g.trayHintShown = true;
  }

  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }

  g.engine.Stop();
  FreeBackBuffer();
  g.f = Fonts{};
  GdiplusShutdown(gdiToken);
  if (g.editFont) DeleteObject(g.editFont);
  if (g.editBrush) DeleteObject(g.editBrush);
  CoUninitialize();
  if (mutex) CloseHandle(mutex);
  return 0;
}
