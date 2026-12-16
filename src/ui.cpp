#include "ui.h"

#include <shellapi.h>

App g;

const ARGB kAccentPalette[9] = {0xFF22D3EE, 0xFF3B82F6, 0xFFA78BFA, 0xFFF472B6, 0xFFF87171,
                                0xFFFB923C, 0xFFFBBF24, 0xFF34D399, 0xFFFFFFFF};
const ARGB kBgPalette[8] = {0xFF000000, 0xFF0B1220, 0xFF1A1033, 0xFF0B2018,
                            0xFF2A0E12, 0xFF1F2937, 0xFF64748B, 0xFFFFFFFF};
const wchar_t kImageFilter[] = L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff\0All files\0*.*\0";

float S(float v) { return v * g.scale; }
RectF R(float x, float y, float w, float h) { return RectF(S(x), S(y), S(w), S(h)); }
Color C(ARGB c) { return Color(c); }
Color CA(ARGB c, BYTE a) { return Color(a, (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c); }
RectF Inflate(RectF r, float dx, float dy) { return RectF(r.X - dx, r.Y - dy, r.Width + 2 * dx, r.Height + 2 * dy); }

static std::unique_ptr<Font> MkFont(std::initializer_list<const wchar_t*> fams, float px, INT style = FontStyleRegular) {
  for (const wchar_t* n : fams) {
    FontFamily ff(n);
    if (ff.GetLastStatus() == Ok && ff.IsAvailable()) return std::make_unique<Font>(n, S(px), style, UnitPixel);
  }
  return std::make_unique<Font>(L"Segoe UI", S(px), style, UnitPixel);
}

void CreateFonts() {
  auto text = {L"Segoe UI Variable Text", L"Segoe UI"};
  auto semi = {L"Segoe UI Variable Text Semibold", L"Segoe UI Semibold"};
  auto disp = {L"Segoe UI Variable Display Semib", L"Segoe UI Semibold"};
  auto icons = {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"};
  g.f.brand = MkFont(disp, 17);
  g.f.brandSub = MkFont(text, 11.5f);
  g.f.title = MkFont(disp, 25);
  g.f.sub = MkFont(text, 13.5f);
  g.f.section = MkFont(semi, 10.5f);
  g.f.nav = MkFont(text, 14);
  g.f.navSel = MkFont(semi, 14);
  g.f.cardTitle = MkFont(semi, 14);
  g.f.body = MkFont(text, 13);
  g.f.bodySemi = MkFont(semi, 13);
  g.f.caption = MkFont(text, 11.5f);
  g.f.captionSemi = MkFont(semi, 10.5f);
  g.f.value = MkFont(disp, 19);
  g.f.pill = MkFont(semi, 9.5f);
  g.f.inputLg = MkFont(text, 17);
  g.f.icon = MkFont(icons, 16);
  g.f.iconSm = MkFont(icons, 13);
  g.f.iconXs = MkFont(icons, 11);
  g.f.iconLg = MkFont(icons, 18);
  g.f.iconXl = MkFont(icons, 30);
}

void RoundPath(GraphicsPath& p, const RectF& r, float rad) {
  rad = std::min(rad, std::min(r.Width, r.Height) / 2);
  if (rad < 0.5f) {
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

void FillRound(Graphics& gr, const RectF& r, float rad, ARGB c) {
  GraphicsPath p;
  RoundPath(p, r, rad);
  SolidBrush b(C(c));
  gr.FillPath(&b, &p);
}

void StrokeRound(Graphics& gr, const RectF& r, float rad, ARGB c, float w) {
  GraphicsPath p;
  RoundPath(p, Inflate(r, -w / 2, -w / 2), rad);
  Pen pen(C(c), w);
  gr.DrawPath(&pen, &p);
}

void Str(Graphics& gr, const std::wstring& s, const Font* f, ARGB c, const RectF& r, int ha, int va, bool wrap) {
  StringFormat fmt;
  fmt.SetAlignment(ha == 0 ? StringAlignmentNear : ha == 1 ? StringAlignmentCenter : StringAlignmentFar);
  fmt.SetLineAlignment(va == 0 ? StringAlignmentNear : va == 1 ? StringAlignmentCenter : StringAlignmentFar);
  fmt.SetTrimming(StringTrimmingEllipsisCharacter);
  if (!wrap) fmt.SetFormatFlags(StringFormatFlagsNoWrap);
  SolidBrush b(C(c));
  gr.DrawString(s.c_str(), (INT)s.size(), f, r, &fmt, &b);
}

float TextW(Graphics& gr, const std::wstring& s, const Font* f) {
  StringFormat fmt(StringFormat::GenericTypographic());
  fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
  RectF out;
  gr.MeasureString(s.c_str(), (INT)s.size(), f, PointF(0, 0), &fmt, &out);
  return out.Width;
}

void Icon(Graphics& gr, const wchar_t* glyph, const Font* f, ARGB c, float cx, float cy) {
  Str(gr, glyph, f, c, RectF(cx - S(20), cy - S(20), S(40), S(40)), 1, 1);
}

bool Hot(int id, int idx) { return g.hotId == id && (idx < 0 || g.hotIdx == idx); }
bool Pressed(int id, int idx) { return g.activeId == id && (idx < 0 || g.activeIdx == idx) && Hot(id, idx); }

void AddHitEx(Hit h) {
  if (g.clipHits) {
    RectF out;
    if (!RectF::Intersect(out, h.rc, g.hitClip)) return;
    h.rc = out;
  }
  g.hits.push_back(h);
}

void AddHit(int id, int idx, const RectF& rc) {
  Hit h;
  h.id = id;
  h.idx = idx;
  h.rc = rc;
  AddHitEx(h);
}

const Hit* HitAt(float x, float y) {
  for (auto it = g.hits.rbegin(); it != g.hits.rend(); ++it)
    if (it->rc.Contains(x, y)) return &*it;
  return nullptr;
}

const Hit* FindHit(int id, int idx) {
  for (auto& h : g.hits)
    if (h.id == id && h.idx == idx) return &h;
  return nullptr;
}

std::wstring FileNameOf(const std::wstring& p) {
  size_t k = p.find_last_of(L"\\/");
  return k == std::wstring::npos ? p : p.substr(k + 1);
}

void Card(Graphics& gr, const RectF& r, const wchar_t* icon, const std::wstring& title) {
  FillRound(gr, r, S(12), col::card);
  StrokeRound(gr, r, S(12), col::cardBorder);
  if (icon) Icon(gr, icon, g.f.icon.get(), col::accent, r.X + S(28), r.Y + S(28));
  Str(gr, title, g.f.cardTitle.get(), col::text, RectF(r.X + S(icon ? 46.f : 18.f), r.Y + S(16), r.Width - S(64), S(24)));
}

void Button(Graphics& gr, int id, const RectF& r, const std::wstring& label, const wchar_t* icon, bool primary, int idx) {
  ARGB bgc = primary ? (Pressed(id, idx) ? col::accent : Hot(id, idx) ? col::accentHover : col::accent)
                     : (Pressed(id, idx) ? col::btnPress : Hot(id, idx) ? col::btnHover : col::btn);
  FillRound(gr, r, S(8), bgc);
  if (!primary) StrokeRound(gr, r, S(8), 0x14FFFFFF);
  ARGB fg = primary ? col::accentText : col::text;
  if (icon && label.empty()) {
    Icon(gr, icon, g.f.iconSm.get(), fg, r.X + r.Width / 2, r.Y + r.Height / 2);
  } else if (icon) {
    float tw = TextW(gr, label, g.f.bodySemi.get());
    float total = S(16) + S(8) + tw;
    float x = r.X + (r.Width - total) / 2;
    Icon(gr, icon, g.f.iconSm.get(), fg, x + S(8), r.Y + r.Height / 2);
    Str(gr, label, g.f.bodySemi.get(), fg, RectF(x + S(22), r.Y, tw + S(8), r.Height), 0, 1);
  } else {
    Str(gr, label, g.f.bodySemi.get(), fg, r, 1, 1);
  }
  AddHit(id, idx, r);
}

void IconButton(Graphics& gr, int id, int idx, const RectF& r, const wchar_t* glyph, bool on, bool enabled) {
  ARGB bgc = on ? CA(col::accent, 40).GetValue() : 0;
  if (enabled && Pressed(id, idx)) bgc = col::btnPress;
  else if (enabled && Hot(id, idx)) bgc = on ? CA(col::accent, 70).GetValue() : col::btnHover;
  if (bgc) FillRound(gr, r, S(7), bgc);
  ARGB fg = !enabled ? 0xFF3E4450 : on ? col::accent : Hot(id, idx) ? col::text : col::dim;
  Icon(gr, glyph, g.f.iconSm.get(), fg, r.X + r.Width / 2, r.Y + r.Height / 2);
  if (enabled) AddHit(id, idx, r);
}

void InputBox(Graphics& gr, const RectF& r, bool focus) {
  FillRound(gr, r, S(8), col::input);
  StrokeRound(gr, r, S(8), focus ? col::accent : col::inputBorder, focus ? S(1.5f) : 1.f);
}

void Toggle(Graphics& gr, int id, const RectF& row, const std::wstring& label, const std::wstring& desc, bool on,
            int idx) {
  bool hot = Hot(id, idx);
  if (!desc.empty()) {
    Str(gr, label, g.f.body.get(), col::text, RectF(row.X, row.Y, row.Width - S(60), row.Height / 2), 0, 2);
    Str(gr, desc, g.f.caption.get(), col::faint,
        RectF(row.X, row.Y + row.Height / 2 + S(1), row.Width - S(60), row.Height / 2), 0, 0);
  } else {
    Str(gr, label, g.f.body.get(), col::dim, RectF(row.X, row.Y, row.Width - S(60), row.Height), 0, 1);
  }
  RectF sw(row.X + row.Width - S(42), row.Y + (row.Height - S(22)) / 2, S(42), S(22));
  FillRound(gr, sw, S(11), on ? (hot ? col::accentHover : col::accent) : (hot ? 0xFF353B47 : col::track));
  float kr = S(8);
  float kx = on ? sw.X + sw.Width - S(11) : sw.X + S(11);
  SolidBrush kb(C(on ? col::accentText : 0xFFC9CED6));
  gr.FillEllipse(&kb, kx - kr, sw.Y + sw.Height / 2 - kr, 2 * kr, 2 * kr);
  AddHit(id, idx, row);
}

void Slider(Graphics& gr, int id, const RectF& r, const std::wstring& label, float v, float vmin, float vmax,
            const std::wstring& valueText, bool muted) {
  Str(gr, label, g.f.body.get(), col::dim, RectF(r.X, r.Y, r.Width * 0.6f, S(20)), 0, 1);
  Str(gr, valueText, g.f.bodySemi.get(), muted ? col::faint : col::text,
      RectF(r.X + r.Width * 0.4f, r.Y, r.Width * 0.6f, S(20)), 2, 1);
  float ty = r.Y + S(36);
  float x0 = r.X + S(8), x1 = r.X + r.Width - S(8);
  float t = vmax > vmin ? std::clamp((v - vmin) / (vmax - vmin), 0.f, 1.f) : 0.f;
  float tx = x0 + (x1 - x0) * t;
  FillRound(gr, RectF(x0, ty - S(2), x1 - x0, S(4)), S(2), col::track);
  if (tx > x0) FillRound(gr, RectF(x0, ty - S(2), tx - x0, S(4)), S(2), muted ? 0xFF4B5563 : col::accent);
  bool hot = Hot(id) || g.activeId == id;
  float kr = hot ? S(9) : S(8);
  if (hot) {
    SolidBrush halo(CA(col::accent, 60));
    gr.FillEllipse(&halo, tx - kr - S(5), ty - kr - S(5), 2 * kr + S(10), 2 * kr + S(10));
  }
  SolidBrush kb(C(0xFFF4F6F8));
  gr.FillEllipse(&kb, tx - kr, ty - kr, 2 * kr, 2 * kr);
  Pen kp(C(muted ? 0xFF4B5563 : col::accent), S(2.5f));
  gr.DrawEllipse(&kp, tx - kr + S(1.25f), ty - kr + S(1.25f), 2 * kr - S(2.5f), 2 * kr - S(2.5f));
  Hit h;
  h.id = id;
  h.rc = RectF(r.X, ty - S(14), r.Width, S(28));
  h.slider = true;
  h.vmin = vmin;
  h.vmax = vmax;
  h.x0 = x0;
  h.x1 = x1;
  AddHitEx(h);
}

void Segmented(Graphics& gr, int id, const RectF& r, const std::vector<std::wstring>& opts, int sel, int idxBase) {
  FillRound(gr, r, S(8), col::input);
  StrokeRound(gr, r, S(8), col::inputBorder);
  if (opts.empty()) return;
  float w = (r.Width - S(6)) / (float)opts.size();
  for (size_t i = 0; i < opts.size(); ++i) {
    RectF o(r.X + S(3) + w * i, r.Y + S(3), w, r.Height - S(6));
    bool selected = (int)i == sel;
    if (selected) FillRound(gr, o, S(6), col::accent);
    else if (Hot(id, idxBase + (int)i)) FillRound(gr, o, S(6), col::btnHover);
    Str(gr, opts[i], g.f.bodySemi.get(), selected ? col::accentText : col::dim, o, 1, 1);
    AddHit(id, idxBase + (int)i, o);
  }
}

// Row of color dots + "custom" (+ optional "none"). Index n = custom, n + 1 = none.
void Swatches(Graphics& gr, int id, float x, float y, const ARGB* pal, int n, ARGB current, int idxBase, float size,
              bool allowNone) {
  float sz = S(size), gap = S(size * 0.4f);
  bool transparent = (current >> 24) == 0;
  bool matched = transparent && allowNone;
  for (int k = 0; k < n; ++k)
    if (pal[k] == current) matched = true;
  int total = n + 1 + (allowNone ? 1 : 0);
  for (int i = 0; i < total; ++i) {
    RectF r(x + (sz + gap) * i, y, sz, sz);
    bool hot = Hot(id, idxBase + i);
    if (i < n) {
      bool sel = pal[i] == current;
      SolidBrush b(C(pal[i]));
      gr.FillEllipse(&b, r);
      Pen edge(C(0x30FFFFFF), 1.f);
      gr.DrawEllipse(&edge, r);
      if (sel || hot) {
        Pen ring(C(sel ? col::accent : 0x80FFFFFF), S(2));
        gr.DrawEllipse(&ring, Inflate(r, S(3), S(3)));
      }
    } else if (i == n) {  // custom
      if (!matched) {
        SolidBrush b(C(current));
        gr.FillEllipse(&b, r);
        Pen ring(C(col::accent), S(2));
        gr.DrawEllipse(&ring, Inflate(r, S(3), S(3)));
      } else {
        Pen p(C(hot ? col::text : col::faint), S(1.5f));
        p.SetDashStyle(DashStyleDot);
        gr.DrawEllipse(&p, Inflate(r, -S(1), -S(1)));
        Str(gr, L"+", g.f.bodySemi.get(), hot ? col::text : col::dim, r, 1, 1);
      }
    } else {  // none
      Pen p(C(hot ? col::text : col::faint), S(1.2f));
      gr.DrawEllipse(&p, Inflate(r, -S(1), -S(1)));
      Pen slash(C(col::red), S(1.5f));
      gr.DrawLine(&slash, r.X + sz * 0.22f, r.Y + sz * 0.78f, r.X + sz * 0.78f, r.Y + sz * 0.22f);
      if (transparent) {
        Pen ring(C(col::accent), S(2));
        gr.DrawEllipse(&ring, Inflate(r, S(3), S(3)));
      }
    }
    AddHit(id, idxBase + i, Inflate(r, S(3), S(3)));
  }
}

void Chip(Graphics& gr, int id, int idx, const RectF& r, const std::wstring& label) {
  bool hot = Hot(id, idx);
  FillRound(gr, r, r.Height / 2, hot ? col::btnHover : col::btn);
  Str(gr, label, g.f.caption.get(), hot ? col::text : col::dim, r, 1, 1);
  AddHit(id, idx, r);
}

void Section(Graphics& gr, const std::wstring& label, float x, float y) {
  Str(gr, label, g.f.section.get(), col::faint, R(x, y, 300, 16), 0, 1);
}

bool PickColor(ARGB* c) {
  static COLORREF custom[16] = {};
  CHOOSECOLORW cc{};
  cc.lStructSize = sizeof(cc);
  cc.hwndOwner = g.hwnd;
  cc.lpCustColors = custom;
  cc.rgbResult = RGB((*c >> 16) & 0xFF, (*c >> 8) & 0xFF, *c & 0xFF);
  cc.Flags = CC_FULLOPEN | CC_RGBINIT;
  if (!ChooseColorW(&cc)) return false;
  ARGB a = (*c >> 24) ? (*c & 0xFF000000u) : 0xFF000000u;
  *c = a | ((ARGB)GetRValue(cc.rgbResult) << 16) | ((ARGB)GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
  return true;
}

bool PickFile(const wchar_t* filter, const std::wstring& current, std::wstring* out) {
  wchar_t buf[4096] = {};
  std::wstring cur = ResolvePath(current, ExeDir());
  if (!cur.empty() && cur.size() < 4000) wcscpy_s(buf, cur.c_str());
  std::wstring dir = cur.empty() ? ExeDir() : DirOf(cur);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g.hwnd;
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 4096;
  ofn.lpstrInitialDir = dir.c_str();
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
  if (!GetOpenFileNameW(&ofn)) return false;
  *out = buf;
  return true;
}

bool PickSaveFile(const wchar_t* filter, const std::wstring& current, const wchar_t* defExt, std::wstring* out) {
  wchar_t buf[4096] = {};
  std::wstring cur = ResolvePath(current, ExeDir());
  if (!cur.empty() && cur.size() < 4000) wcscpy_s(buf, cur.c_str());
  std::wstring dir = cur.empty() ? ExeDir() : DirOf(cur);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = g.hwnd;
  ofn.lpstrFilter = filter;
  ofn.lpstrFile = buf;
  ofn.nMaxFile = 4096;
  ofn.lpstrInitialDir = dir.c_str();
  ofn.lpstrDefExt = defExt;
  ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
  if (!GetSaveFileNameW(&ofn)) return false;
  *out = buf;
  return true;
}

void OpenWithShell(const wchar_t* verb, const std::wstring& file, const std::wstring& params) {
  ShellExecuteW(g.hwnd, verb, file.c_str(), params.empty() ? nullptr : params.c_str(), nullptr, SW_SHOWNORMAL);
}

void InvalidateAll() {
  g.fullDirty = true;
  InvalidateRect(g.hwnd, nullptr, FALSE);
}

void Apply(bool save) {
  g.engine.UpdateSettings(g.s);
  if (save) g.s.Save(g.settingsPath);
}
