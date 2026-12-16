// Command palette (Ctrl+K): fuzzy search with assist chips, ghost completion and recent picks.
#include "ui.h"

namespace {

struct P {
  bool open = false;
  SearchScope scope = SearchScope::All;
  std::wstring key;
  int mode = PAL_SET;
  std::wstring q;
  size_t caret = 0;
  std::vector<SearchResult> res;
  std::wstring ghost;
  std::vector<std::wstring> chips;
  int sel = 0, top = 0;
  std::vector<RectF> rowRects, chipRects;
  RectF box;
  std::vector<SearchResult> recent;
} p;

constexpr int kRows = 8;
constexpr float kBoxW = 660, kRowH = 52;

void Refresh() {
  SearchContext ctx;
  ctx.scope = p.scope;
  ctx.selection = DesignerSelectionCount();
  p.res = Search(p.q, ctx);
  if (p.q.empty() && p.scope == SearchScope::All && !p.recent.empty()) {
    std::vector<SearchResult> merged;
    for (auto r : p.recent) {
      r.tag = L"Recent";
      merged.push_back(r);
    }
    for (auto& r : p.res) {
      bool dup = false;
      for (auto& m : merged)
        if (m.title == r.title) dup = true;
      if (!dup) merged.push_back(r);
    }
    p.res = std::move(merged);
  }
  p.ghost = p.caret == p.q.size() ? GhostCompletion(p.q, p.res) : L"";
  p.chips = AssistChips(p.q, ctx);
  p.sel = 0;
  p.top = 0;
  InvalidateAll();
}

void EnsureVisible() {
  if (p.sel < p.top) p.top = p.sel;
  if (p.sel >= p.top + kRows) p.top = p.sel - kRows + 1;
}

void Choose(int i) {
  if (i < 0 || i >= (int)p.res.size()) return;
  SearchResult r = p.res[i];
  SearchScope scope = p.scope;
  std::wstring key = p.key;
  int mode = p.mode;
  ClosePalette();
  if (scope == SearchScope::All && !(r.kind == ResultKind::Action && r.hasNumber)) {
    r.tag.clear();
    for (size_t k = 0; k < p.recent.size(); ++k)
      if (p.recent[k].title == r.title) {
        p.recent.erase(p.recent.begin() + k);
        break;
      }
    SearchResult keep = r;
    keep.hasColor = false;
    keep.size = 1.f;
    keep.full = false;
    keep.place = 0;
    if (r.kind == ResultKind::Combo || r.kind == ResultKind::Widget || r.kind == ResultKind::Preset ||
        r.kind == ResultKind::Icon || r.kind == ResultKind::Template || r.kind == ResultKind::Action) {
      if (!(r.hasColor || r.size != 1.f || r.full || r.place)) {
        p.recent.insert(p.recent.begin(), keep);
        if (p.recent.size() > 5) p.recent.pop_back();
      }
    }
  }
  DesignerUseResult(r, scope, key, mode);
}

void Insert(const std::wstring& s) {
  p.q.insert(p.caret, s);
  p.caret += s.size();
  Refresh();
}

// Draws text with some characters emphasized; returns nothing, clips to maxW.
void DrawHighlighted(Graphics& gr, const std::wstring& t, const std::vector<int>& hl, float x, float y, float h,
                     float maxW) {
  StringFormat fmt(StringFormat::GenericTypographic());
  fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
  fmt.SetLineAlignment(StringAlignmentCenter);
  GraphicsState gs = gr.Save();
  gr.IntersectClip(RectF(x, y, maxW, h));
  size_t i = 0;
  float cx = x;
  while (i < t.size()) {
    bool on = std::find(hl.begin(), hl.end(), (int)i) != hl.end();
    size_t j = i + 1;
    while (j < t.size() && (std::find(hl.begin(), hl.end(), (int)j) != hl.end()) == on) ++j;
    std::wstring run = t.substr(i, j - i);
    SolidBrush b(C(on ? col::accent : col::text));
    gr.DrawString(run.c_str(), (INT)run.size(), g.f.bodySemi.get(), RectF(cx, y, S(2000), h), &fmt, &b);
    cx += TextW(gr, run, g.f.bodySemi.get());
    i = j;
  }
  gr.Restore(gs);
}

const wchar_t* Placeholder() {
  switch (p.scope) {
    case SearchScope::Data: return p.mode == PAL_INSERT ? L"Insert live data... (cpu, time, download, disk...)"
                                                        : L"Show which data? (cpu, gpu temp, ram, download...)";
    case SearchScope::Icons: return L"Find an icon... (heart, cpu, wifi, music, sun...)";
    default: return L"Add or do anything... (red cpu gauge, clock, wifi icon, brightness 50...)";
  }
}

}  // namespace

void OpenPalette(SearchScope scope, const std::wstring& propKey, int mode) {
  DesignerEndEdit(true);
  p.open = true;
  p.scope = scope;
  p.key = propKey;
  p.mode = mode;
  p.q.clear();
  p.caret = 0;
  SetFocus(g.hwnd);
  Refresh();
}

void ClosePalette() {
  p.open = false;
  InvalidateAll();
}

bool PaletteIsOpen() { return p.open; }

void PalettePaint(Graphics& gr) {
  if (!p.open) return;
  RECT rc;
  GetClientRect(g.hwnd, &rc);
  SolidBrush dim(Color(150, 0, 0, 0));
  gr.FillRectangle(&dim, 0, 0, rc.right, rc.bottom);

  float x = (240 + kWinW) / 2 - kBoxW / 2, y = 76;
  int shown = std::min(kRows, (int)p.res.size());
  float chipsH = p.chips.empty() ? 0.f : 40.f;
  float listH = shown ? shown * kRowH + 12 : 70;
  float h = 58 + chipsH + listH + 36;
  p.box = R(x, y, kBoxW, h);
  for (int i = 10; i >= 1; --i) FillRound(gr, Inflate(p.box, S((float)i * 1.6f), S((float)i * 1.6f)), S(18), 0x08000000);
  FillRound(gr, p.box, S(16), 0xFF16191F);
  StrokeRound(gr, p.box, S(16), 0xFF2C323C);

  // input
  Icon(gr, ico::search, g.f.icon.get(), col::accent, S(x + 28), S(y + 29));
  float tx = S(x + 52);
  if (p.q.empty()) {
    Str(gr, Placeholder(), g.f.inputLg.get(), col::faint, RectF(tx, S(y), S(kBoxW - 120), S(58)), 0, 1);
  } else {
    StringFormat fmt(StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    fmt.SetLineAlignment(StringAlignmentCenter);
    SolidBrush tb(C(col::text)), gb(C(0xFF5B6372));
    gr.DrawString(p.q.c_str(), (INT)p.q.size(), g.f.inputLg.get(), RectF(tx, S(y), S(2000), S(58)), &fmt, &tb);
    float qw = TextW(gr, p.q, g.f.inputLg.get());
    if (!p.ghost.empty()) {
      gr.DrawString(p.ghost.c_str(), (INT)p.ghost.size(), g.f.inputLg.get(), RectF(tx + qw, S(y), S(2000), S(58)), &fmt, &gb);
      float gw = TextW(gr, p.ghost, g.f.inputLg.get());
      RectF tab(tx + qw + gw + S(8), S(y + 19), S(34), S(20));
      FillRound(gr, tab, S(5), col::btn);
      Str(gr, L"Tab", g.f.pill.get(), col::dim, tab, 1, 1);
    }
    float cw = TextW(gr, p.q.substr(0, p.caret), g.f.inputLg.get());
    Pen caret(C(col::accent), S(1.5f));
    gr.DrawLine(&caret, tx + cw + S(1), S(y + 17), tx + cw + S(1), S(y + 41));
  }
  RectF esc(S(x + kBoxW - 54), S(y + 19), S(38), S(20));
  FillRound(gr, esc, S(5), col::btn);
  Str(gr, L"Esc", g.f.pill.get(), col::dim, esc, 1, 1);
  Pen sep(C(0xFF262B34), 1.f);
  gr.DrawLine(&sep, S(x), S(y + 58), S(x + kBoxW), S(y + 58));
  float cy = y + 58;

  // assist chips
  p.chipRects.clear();
  if (!p.chips.empty()) {
    Icon(gr, ico::sparkle, g.f.iconXs.get(), col::accent, S(x + 26), S(cy + 20));
    float cx = S(x + 42);
    for (size_t i = 0; i < p.chips.size(); ++i) {
      float w = TextW(gr, p.chips[i], g.f.caption.get()) + S(22);
      if (cx + w > S(x + kBoxW - 16)) break;
      RectF r(cx, S(cy + 8), w, S(24));
      bool hot = r.Contains((REAL)g.hotIdx, 0) && false;
      (void)hot;
      FillRound(gr, r, r.Height / 2, CA(col::accent, 28).GetValue());
      StrokeRound(gr, r, r.Height / 2, CA(col::accent, 70).GetValue());
      Str(gr, p.chips[i], g.f.caption.get(), col::accentHover, r, 1, 1);
      p.chipRects.push_back(r);
      cx += w + S(6);
    }
    cy += chipsH;
  }

  // results
  p.rowRects.assign(p.res.size(), RectF());
  if (p.res.empty()) {
    Str(gr, L"No match. Try simpler words: gauge, clock, cpu, temperature, icon, template...", g.f.body.get(),
        col::dim, R(x + 24, cy + 10, kBoxW - 48, 50), 1, 1, true);
  }
  for (int k = 0; k < shown; ++k) {
    int i = p.top + k;
    if (i >= (int)p.res.size()) break;
    const SearchResult& r = p.res[i];
    RectF row = R(x + 8, cy + 6 + k * kRowH, kBoxW - 16, kRowH - 4);
    p.rowRects[i] = row;
    bool sel = i == p.sel;
    if (sel) {
      FillRound(gr, row, S(10), 0xFF222833);
      FillRound(gr, RectF(row.X, row.Y + S(12), S(3), row.Height - S(24)), S(1.5f), col::accent);
    }
    RectF ib(row.X + S(12), row.Y + S(8), S(32), S(32));
    FillRound(gr, ib, S(8), sel ? CA(col::accent, 40).GetValue() : 0xFF20252E);
    bool bigGlyph = r.kind == ResultKind::Icon;
    Icon(gr, r.icon.c_str(), bigGlyph ? g.f.iconLg.get() : g.f.iconSm.get(), sel ? col::accent : col::dim,
         ib.X + ib.Width / 2, ib.Y + ib.Height / 2);
    float tagW = 0;
    std::wstring tag = r.tag;
    if (!tag.empty()) tagW = TextW(gr, tag, g.f.pill.get()) + S(18);
    float scW = r.shortcut.empty() ? 0 : TextW(gr, r.shortcut, g.f.caption.get()) + S(14);
    float textW = row.Width - S(60) - tagW - scW - S(20);
    DrawHighlighted(gr, r.title, r.highlight, row.X + S(56), row.Y + S(5), S(22), textW);
    Str(gr, r.subtitle, g.f.caption.get(), col::faint, RectF(row.X + S(56), row.Y + S(25), textW, S(18)), 0, 1);
    float rx = row.X + row.Width - S(12);
    if (!r.shortcut.empty()) {
      Str(gr, r.shortcut, g.f.caption.get(), col::faint, RectF(rx - scW, row.Y, scW, row.Height), 2, 1);
      rx -= scW + S(6);
    }
    if (!tag.empty()) {
      ARGB tc = r.kind == ResultKind::Combo ? col::accent
                : r.tag == L"Recent"         ? col::amber
                : r.kind == ResultKind::Action ? col::pink
                                               : col::dim;
      RectF tr(rx - tagW, row.Y + (row.Height - S(20)) / 2, tagW, S(20));
      FillRound(gr, tr, S(10), CA(tc, 30).GetValue());
      Str(gr, tag, g.f.pill.get(), tc, tr, 1, 1);
      if (r.hasColor) {
        SolidBrush cb(C(r.color));
        gr.FillEllipse(&cb, tr.X - S(16), tr.Y + S(5), S(10), S(10));
      }
    }
  }
  if ((int)p.res.size() > kRows) {  // scroll indicator
    float lh = kRows * kRowH;
    float th = std::max(24.f, lh * kRows / p.res.size());
    float ty = cy + 6 + (lh - th) * p.top / std::max(1, (int)p.res.size() - kRows);
    FillRound(gr, R(x + kBoxW - 6, ty, 3, th), S(1.5f), 0x50FFFFFF);
  }

  // footer
  float fy = y + h - 36;
  gr.DrawLine(&sep, S(x), S(fy), S(x + kBoxW), S(fy));
  const wchar_t* verb = p.scope == SearchScope::All ? L"add / run" : L"pick";
  Str(gr, std::wstring(L"\x2191\x2193 move   \x00B7   Enter ") + verb + L"   \x00B7   Tab complete   \x00B7   Esc close",
      g.f.caption.get(), col::faint, R(x + 20, fy, kBoxW - 160, 36), 0, 1);
  Str(gr, FormatW(L"%zu result%s", p.res.size(), p.res.size() == 1 ? L"" : L"s"), g.f.caption.get(), col::faint,
      R(x + kBoxW - 160, fy, 140, 36), 2, 1);
}

void PaletteMouseDown(float x, float y) {
  if (!p.box.Contains(x, y)) {
    ClosePalette();
    return;
  }
  for (size_t i = 0; i < p.chipRects.size(); ++i)
    if (p.chipRects[i].Contains(x, y)) {
      std::wstring q = p.q;
      while (!q.empty() && q.back() == L' ') q.pop_back();
      p.q = q + (q.empty() ? L"" : L" ") + p.chips[i] + L" ";
      p.caret = p.q.size();
      Refresh();
      return;
    }
  for (size_t i = 0; i < p.rowRects.size(); ++i)
    if (p.rowRects[i].Width > 0 && p.rowRects[i].Contains(x, y)) {
      Choose((int)i);
      return;
    }
}

void PaletteMouseMove(float x, float y) {
  for (size_t i = 0; i < p.rowRects.size(); ++i)
    if (p.rowRects[i].Width > 0 && p.rowRects[i].Contains(x, y) && (int)i != p.sel) {
      p.sel = (int)i;
      InvalidateAll();
      return;
    }
}

void PaletteWheel(int delta) {
  int maxTop = std::max(0, (int)p.res.size() - kRows);
  p.top = std::clamp(p.top + (delta > 0 ? -1 : 1), 0, maxTop);
  p.sel = std::clamp(p.sel, p.top, p.top + kRows - 1);
  InvalidateAll();
}

bool PaletteKey(WPARAM vk) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0;
  int n = (int)p.res.size();
  switch (vk) {
    case VK_ESCAPE: ClosePalette(); return true;
    case VK_RETURN: Choose(p.sel); return true;
    case VK_DOWN:
      if (n) p.sel = (p.sel + 1) % n;
      EnsureVisible();
      InvalidateAll();
      return true;
    case VK_UP:
      if (n) p.sel = (p.sel + n - 1) % n;
      EnsureVisible();
      InvalidateAll();
      return true;
    case VK_NEXT:
      p.sel = std::min(n - 1, p.sel + kRows);
      EnsureVisible();
      InvalidateAll();
      return true;
    case VK_PRIOR:
      p.sel = std::max(0, p.sel - kRows);
      EnsureVisible();
      InvalidateAll();
      return true;
    case VK_TAB:
      if (!p.ghost.empty()) {
        p.q += p.ghost + L" ";
        p.caret = p.q.size();
        Refresh();
      } else if (n) {
        p.sel = (p.sel + 1) % n;
        EnsureVisible();
        InvalidateAll();
      }
      return true;
    case VK_LEFT:
      if (p.caret > 0) --p.caret;
      p.ghost.clear();
      InvalidateAll();
      return true;
    case VK_RIGHT:
      if (p.caret < p.q.size()) ++p.caret;
      else if (!p.ghost.empty()) {
        p.q += p.ghost;
        p.caret = p.q.size();
        Refresh();
        return true;
      }
      InvalidateAll();
      return true;
    case VK_HOME:
      p.caret = 0;
      InvalidateAll();
      return true;
    case VK_END:
      p.caret = p.q.size();
      Refresh();
      return true;
    case VK_DELETE:
      if (p.caret < p.q.size()) {
        p.q.erase(p.caret, 1);
        Refresh();
      }
      return true;
    case 'V':
      if (ctrl && OpenClipboard(g.hwnd)) {
        std::wstring t;
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
          if (auto* s = (const wchar_t*)GlobalLock(h)) {
            t = s;
            GlobalUnlock(h);
          }
        CloseClipboard();
        for (auto& c : t)
          if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
        if (!t.empty()) Insert(t);
        return true;
      }
      break;
  }
  return ctrl;  // swallow other shortcuts while the palette is open
}

void PaletteChar(wchar_t c) {
  if (c == 8) {  // Backspace
    if (p.caret > 0) {
      p.q.erase(p.caret - 1, 1);
      --p.caret;
      Refresh();
    }
    return;
  }
  if (c == 0x7F) {  // Ctrl+Backspace: delete the previous word
    size_t i = p.caret;
    while (i > 0 && p.q[i - 1] == L' ') --i;
    while (i > 0 && p.q[i - 1] != L' ') --i;
    p.q.erase(i, p.caret - i);
    p.caret = i;
    Refresh();
    return;
  }
  if (c < 32) return;
  Insert(std::wstring(1, c));
}
