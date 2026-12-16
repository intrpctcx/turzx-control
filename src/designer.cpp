// Designer page: drag-and-drop layout editor with properties, layers, undo and live push to the screen.
#include <cmath>

#include "ui.h"

namespace {

struct PropRow {
  const PropDef* def = nullptr;
  std::wstring key;
  RectF box;  // client pixels, from the last paint
};

enum class Drag { None, Move, Resize, Marquee, Scrub, Layer, Tile };

constexpr float CX = 292, CY = 152, CS = 480;                // canvas (logical px)
constexpr float PX = 816, PW = 396, PY = 138, PH = kBottom - PY;  // right panel
constexpr float LX = PX + 16, EX = PX + 132, EW = PW - 148;  // label / editor columns
constexpr UINT_PTR TIMER_BEGIN = 50;

const ARGB kDarkPalette[9] = {0xFF000000, 0xFF0B1220, 0xFF111827, 0xFF1C2431, 0xFF1F2937,
                              0xFF374151, 0xFF1A1033, 0xCC151B26, 0x26FFFFFF};
const ARGB kBg2Palette[8] = {0xFF18212E, 0xFF0E1A2B, 0xFF312E81, 0xFF1E1338,
                             0xFF13202C, 0xFF3B0764, 0xFF064E3B, 0xFF7F1D1D};
const wchar_t kLayoutFilter[] = L"Layouts (*.ini)\0*.ini\0All files\0*.*\0";
const wchar_t* kFonts[] = {L"Segoe UI",     L"Segoe UI Light", L"Segoe UI Semibold", L"Bahnschrift",
                           L"Bahnschrift Light", L"Consolas", L"Cascadia Mono", L"Arial",
                           L"Georgia",      L"Impact",         L"Trebuchet MS",      L"Verdana",
                           L"Segoe Print",  L"Segoe Script",   L"Comic Sans MS",     L"Times New Roman"};

struct State {
  Layout layout;
  std::wstring path;  // absolute
  std::vector<std::wstring> sel;
  std::vector<std::wstring> undo, redo;
  std::wstring pending;
  bool hasPending = false;
  bool pushPending = false, fileDirty = false;

  int tab = 0;  // 0 Add, 1 Properties, 2 Layers, 3 Screen
  float scroll[4] = {};
  float contentH[4] = {};
  bool grid = false, snap = true, mask = true;

  Drag drag = Drag::None;
  PointF downPt, downL;
  bool moved = false;
  std::vector<std::pair<std::wstring, RectF>> orig;
  int handle = -1;
  RectF marquee;
  std::vector<std::wstring> selBefore;
  std::vector<float> guideX, guideY;
  std::wstring hoverId;

  int scrubRow = -1;
  double scrubStart = 0;
  int layerFrom = -1, layerTo = -1;
  std::vector<RectF> layerRows;
  int tileType = -1;
  PointF tilePt;

  Renderer renderer;
  std::unique_ptr<Bitmap> canvas;
  bool canvasDirty = true;
  std::vector<PropRow> rows;

  HWND edit = nullptr;
  int editRow = -1;
  std::wstring editKey, editWidget, editOld;
  bool editMulti = false, editNumeric = false;
  std::wstring wantEditKey;

  bool hasAddAt = false;
  PointF addAt;
  std::wstring clip;
  std::wstring toast;
} d;

// ---------------------------------------------------------------- basics

RectF CanvasRect() { return R(CX, CY, CS, CS); }
float K() { return S(CS) / (float)std::max(1, std::max(d.layout.width, d.layout.height)); }
PointF ToLayout(float x, float y) {
  RectF c = CanvasRect();
  return PointF((x - c.X) / K(), (y - c.Y) / K());
}
RectF ToScreen(const RectF& b) {
  RectF c = CanvasRect();
  float k = K();
  return RectF(c.X + b.X * k, c.Y + b.Y * k, b.Width * k, b.Height * k);
}

Widget* FindW(const std::wstring& id) {
  int i = d.layout.IndexOf(id);
  return i >= 0 ? &d.layout.widgets[i] : nullptr;
}
bool IsSel(const std::wstring& id) { return std::find(d.sel.begin(), d.sel.end(), id) != d.sel.end(); }
Widget* Primary() { return d.sel.size() == 1 ? FindW(d.sel[0]) : nullptr; }
void Prune() {
  d.sel.erase(std::remove_if(d.sel.begin(), d.sel.end(), [](const std::wstring& id) { return !FindW(id); }),
              d.sel.end());
}
std::wstring DisplayName(const Widget& w) {
  std::wstring n = Trim(w.Get(L"name"));
  if (!n.empty()) return n;
  const TypeDef* t = FindType(w.type);
  return t ? t->name : w.type;
}

void Save() {
  KillTimer(g.hwnd, TIMER_SAVE);
  if (!d.fileDirty) return;
  d.fileDirty = false;
  if (!d.layout.SaveFile(d.path)) ShowToast(L"Could not save " + FileNameOf(d.path));
}

void PushToEngine() {
  g.s.layoutModel = std::make_shared<Layout>(d.layout);
  g.s.layoutBase = DirOf(d.path);
  g.engine.UpdateSettings(g.s);
}

void Touched() {
  d.canvasDirty = true;
  d.fileDirty = true;
  if (!d.pushPending) {
    d.pushPending = true;
    SetTimer(g.hwnd, TIMER_PUSH, 70, nullptr);
  }
  SetTimer(g.hwnd, TIMER_SAVE, 800, nullptr);
  InvalidateAll();
}

void BeginChange() {
  if (d.hasPending) return;
  d.pending = d.layout.ToString();
  d.hasPending = true;
}

void Commit() {
  if (!d.hasPending) return;
  d.hasPending = false;
  if (d.pending == d.layout.ToString()) return;
  d.undo.push_back(std::move(d.pending));
  if (d.undo.size() > 150) d.undo.erase(d.undo.begin());
  d.redo.clear();
  Touched();
}

void Restore(const std::wstring& text) {
  Layout l;
  l.Parse(text);
  for (auto& w : l.widgets) FillDefaults(w);
  d.layout = std::move(l);
  Prune();
  Touched();
}

void EndEdit(bool commit);

void Undo() {
  EndEdit(true);
  if (d.undo.empty()) return;
  d.redo.push_back(d.layout.ToString());
  std::wstring s = d.undo.back();
  d.undo.pop_back();
  Restore(s);
  ShowToast(L"Undo");
}

void Redo() {
  EndEdit(true);
  if (d.redo.empty()) return;
  d.undo.push_back(d.layout.ToString());
  std::wstring s = d.redo.back();
  d.redo.pop_back();
  Restore(s);
  ShowToast(L"Redo");
}

PointF FreeSpot() {
  PointF p(d.layout.width / 2.f, d.layout.height / 2.f);
  for (int tries = 0; tries < 12; ++tries) {
    bool clash = false;
    for (auto& w : d.layout.widgets) {
      RectF b = w.Box();
      if (std::fabs(b.X + b.Width / 2 - p.X) < 6 && std::fabs(b.Y + b.Height / 2 - p.Y) < 6) clash = true;
    }
    if (!clash) break;
    p.X += 24;
    p.Y += 24;
  }
  return p;
}

void InsertWidgets(std::vector<Widget> ws, const std::wstring& what) {
  if (ws.empty()) return;
  EndEdit(true);
  BeginChange();
  d.sel.clear();
  for (auto& w : ws) {
    d.sel.push_back(w.id);
    d.layout.widgets.push_back(std::move(w));
  }
  Commit();
  d.tab = 1;
  d.scroll[1] = 0;
  ShowToast(L"Added " + what);
  if (g.page != PG_DESIGNER) GoToPage(PG_DESIGNER);
}

void ApplyTemplate(const std::wstring& id) {
  const TemplateDef* t = FindTemplate(id);
  if (!t) return;
  EndEdit(true);
  BeginChange();
  d.layout = LayoutFromTemplate(id);
  d.sel.clear();
  Commit();
  ShowToast(std::wstring(L"Template \"") + t->name + L"\" loaded · Ctrl+Z to undo");
  if (g.page != PG_DESIGNER) GoToPage(PG_DESIGNER);
}

// ---------------------------------------------------------------- clipboard

void SetClipText(const std::wstring& t) {
  if (!OpenClipboard(g.hwnd)) return;
  EmptyClipboard();
  size_t bytes = (t.size() + 1) * sizeof(wchar_t);
  if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
    memcpy(GlobalLock(h), t.c_str(), bytes);
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
  }
  CloseClipboard();
}

std::wstring GetClipText() {
  std::wstring out;
  if (!OpenClipboard(g.hwnd)) return out;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (auto* p = (const wchar_t*)GlobalLock(h)) {
      out = p;
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return out;
}

// ---------------------------------------------------------------- selection operations

std::vector<Widget*> SelWidgets() {
  std::vector<Widget*> v;
  for (auto& w : d.layout.widgets)
    if (IsSel(w.id)) v.push_back(&w);
  return v;
}

RectF BoundsOf(const std::vector<Widget*>& ws) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (auto* w : ws) {
    RectF b = w->Box();
    x0 = std::min(x0, b.X);
    y0 = std::min(y0, b.Y);
    x1 = std::max(x1, b.X + b.Width);
    y1 = std::max(y1, b.Y + b.Height);
  }
  return ws.empty() ? RectF() : RectF(x0, y0, x1 - x0, y1 - y0);
}

void DeleteSel() {
  if (d.sel.empty()) return;
  BeginChange();
  auto& v = d.layout.widgets;
  size_t n = v.size();
  v.erase(std::remove_if(v.begin(), v.end(), [](const Widget& w) { return IsSel(w.id); }), v.end());
  size_t removed = n - v.size();
  d.sel.clear();
  Commit();
  ShowToast(FormatW(L"Deleted %zu widget%s", removed, removed > 1 ? L"s" : L""));
}

void PasteText(const std::wstring& text, float offset) {
  Layout tmp;
  tmp.Parse(text);
  if (tmp.widgets.empty()) return;
  std::vector<Widget> added;
  for (auto& w : tmp.widgets) {
    if (!FindType(w.type)) continue;
    FillDefaults(w);
    RectF b = w.Box();
    b.X += offset;
    b.Y += offset;
    w.SetBox(b);
    w.id = d.layout.NewId(w.type, &added);
    added.push_back(w);
  }
  InsertWidgets(added, added.size() == 1 ? DisplayName(added[0]) : FormatW(L"%zu widgets", added.size()));
}

std::wstring SelectionText() {
  Layout tmp;
  for (auto* w : SelWidgets()) tmp.widgets.push_back(*w);
  return tmp.ToString();
}

void DuplicateSel() {
  if (d.sel.empty()) return;
  PasteText(SelectionText(), 16);
}

void CopySel() {
  if (d.sel.empty()) return;
  d.clip = SelectionText();
  SetClipText(d.clip);
  ShowToast(L"Copied");
}

void Paste() {
  std::wstring t = GetClipText();
  if (t.find(L"type=") == std::wstring::npos) t = d.clip;
  PasteText(t, 16);
}

void ZOrder(bool front) {
  if (d.sel.empty()) return;
  BeginChange();
  auto& v = d.layout.widgets;
  if (front) std::stable_partition(v.begin(), v.end(), [](const Widget& w) { return !IsSel(w.id); });
  else std::stable_partition(v.begin(), v.end(), [](const Widget& w) { return IsSel(w.id); });
  Commit();
}

void CenterSel(bool h, bool v) {
  auto ws = SelWidgets();
  if (ws.empty()) return;
  RectF bb = BoundsOf(ws);
  float dx = h ? d.layout.width / 2.f - (bb.X + bb.Width / 2) : 0;
  float dy = v ? d.layout.height / 2.f - (bb.Y + bb.Height / 2) : 0;
  BeginChange();
  for (auto* w : ws) {
    RectF b = w->Box();
    b.X += dx;
    b.Y += dy;
    w->SetBox(b);
  }
  Commit();
}

void ToggleFlag(const wchar_t* key) {
  auto ws = SelWidgets();
  if (ws.empty()) return;
  bool all = std::all_of(ws.begin(), ws.end(), [&](Widget* w) { return w->Bool(key, false); });
  BeginChange();
  for (auto* w : ws) w->SetBool(key, !all);
  Commit();
  ShowToast(std::wstring(!all ? (wcscmp(key, L"locked") == 0 ? L"Locked" : L"Hidden")
                              : (wcscmp(key, L"locked") == 0 ? L"Unlocked" : L"Visible")));
}

void Align(int mode) {
  auto ws = SelWidgets();
  if (ws.size() < 2) return;
  RectF bb = BoundsOf(ws);
  BeginChange();
  if (mode <= 5) {
    for (auto* w : ws) {
      RectF b = w->Box();
      switch (mode) {
        case 0: b.X = bb.X; break;
        case 1: b.X = bb.X + (bb.Width - b.Width) / 2; break;
        case 2: b.X = bb.X + bb.Width - b.Width; break;
        case 3: b.Y = bb.Y; break;
        case 4: b.Y = bb.Y + (bb.Height - b.Height) / 2; break;
        case 5: b.Y = bb.Y + bb.Height - b.Height; break;
      }
      w->SetBox(b);
    }
  } else if (ws.size() >= 3) {
    bool horiz = mode == 6;
    std::sort(ws.begin(), ws.end(), [&](Widget* a, Widget* b) {
      RectF ra = a->Box(), rb = b->Box();
      return horiz ? ra.X + ra.Width / 2 < rb.X + rb.Width / 2 : ra.Y + ra.Height / 2 < rb.Y + rb.Height / 2;
    });
    RectF f = ws.front()->Box(), l = ws.back()->Box();
    float c0 = horiz ? f.X + f.Width / 2 : f.Y + f.Height / 2;
    float c1 = horiz ? l.X + l.Width / 2 : l.Y + l.Height / 2;
    for (size_t i = 1; i + 1 < ws.size(); ++i) {
      RectF b = ws[i]->Box();
      float c = c0 + (c1 - c0) * i / (float)(ws.size() - 1);
      if (horiz) b.X = c - b.Width / 2;
      else b.Y = c - b.Height / 2;
      ws[i]->SetBox(b);
    }
  }
  Commit();
}

void Nudge(float dx, float dy) {
  auto ws = SelWidgets();
  BeginChange();
  for (auto* w : ws) {
    if (w->Locked()) continue;
    RectF b = w->Box();
    b.X += dx;
    b.Y += dy;
    w->SetBox(b);
  }
  Commit();
}

// ---------------------------------------------------------------- hit testing on the canvas

Widget* WidgetAt(PointF L) {
  for (auto it = d.layout.widgets.rbegin(); it != d.layout.widgets.rend(); ++it) {
    if (it->Hidden() || it->Locked()) continue;
    RectF b = Inflate(it->Box(), 3, 3);
    if (b.Contains(L)) return &*it;
  }
  return nullptr;
}

PointF HandlePt(const RectF& r, int i) {
  static const int hx[8] = {0, 1, 2, 2, 2, 1, 0, 0}, hy[8] = {0, 0, 0, 1, 2, 2, 2, 1};
  float xs[3] = {r.X, r.X + r.Width / 2, r.X + r.Width}, ys[3] = {r.Y, r.Y + r.Height / 2, r.Y + r.Height};
  return PointF(xs[hx[i]], ys[hy[i]]);
}

int HandleAt(float x, float y) {
  Widget* w = Primary();
  if (!w || w->Locked() || w->Hidden()) return -1;
  RectF r = ToScreen(w->Box());
  for (int i = 0; i < 8; ++i) {
    PointF p = HandlePt(r, i);
    if (std::fabs(x - p.X) <= S(6) && std::fabs(y - p.Y) <= S(6)) return i;
  }
  return -1;
}

void Targets(std::vector<float>& tx, std::vector<float>& ty) {
  float W = (float)d.layout.width, H = (float)d.layout.height;
  tx = {0, W / 2, W};
  ty = {0, H / 2, H};
  for (auto& w : d.layout.widgets) {
    if (w.Hidden() || IsSel(w.id)) continue;
    RectF b = w.Box();
    tx.insert(tx.end(), {b.X, b.X + b.Width / 2, b.X + b.Width});
    ty.insert(ty.end(), {b.Y, b.Y + b.Height / 2, b.Y + b.Height});
  }
}

bool SnapAxis(const float* cands, int n, const std::vector<float>& targets, float* adj, float* guide) {
  float thr = S(6) / K();
  float best = thr + 1;
  for (int i = 0; i < n; ++i)
    for (float t : targets)
      if (std::fabs(t - cands[i]) < std::fabs(best)) {
        best = t - cands[i];
        *guide = t;
      }
  if (std::fabs(best) > thr) return false;
  *adj = best;
  return true;
}

void RecordOrig() {
  d.orig.clear();
  for (auto* w : SelWidgets())
    if (!w->Locked()) d.orig.push_back({w->id, w->Box()});
}

void MoveTo(float dx, float dy) {
  if (d.orig.empty()) return;
  bool alt = GetKeyState(VK_MENU) < 0;
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (auto& o : d.orig) {
    x0 = std::min(x0, o.second.X);
    y0 = std::min(y0, o.second.Y);
    x1 = std::max(x1, o.second.X + o.second.Width);
    y1 = std::max(y1, o.second.Y + o.second.Height);
  }
  d.guideX.clear();
  d.guideY.clear();
  if (GetKeyState(VK_SHIFT) < 0) {  // constrain to one axis
    if (std::fabs(dx) > std::fabs(dy)) dy = 0;
    else dx = 0;
  }
  if (d.snap && !alt) {
    std::vector<float> tx, ty;
    Targets(tx, ty);
    float nx = x0 + dx, ny = y0 + dy, w = x1 - x0, h = y1 - y0;
    float cx[3] = {nx, nx + w / 2, nx + w}, cy[3] = {ny, ny + h / 2, ny + h};
    float adj = 0, gd = 0;
    if (SnapAxis(cx, 3, tx, &adj, &gd)) {
      dx += adj;
      d.guideX.push_back(gd);
    } else if (d.grid) {
      dx += std::round(nx / 10) * 10 - nx;
    }
    if (SnapAxis(cy, 3, ty, &adj, &gd)) {
      dy += adj;
      d.guideY.push_back(gd);
    } else if (d.grid) {
      dy += std::round(ny / 10) * 10 - ny;
    }
  }
  for (auto& o : d.orig)
    if (Widget* w = FindW(o.first))
      w->SetBox(RectF(o.second.X + dx, o.second.Y + dy, o.second.Width, o.second.Height));
}

void ResizeTo(PointF L) {
  if (d.orig.empty()) return;
  Widget* w = FindW(d.orig[0].first);
  if (!w) return;
  RectF o = d.orig[0].second;
  int h = d.handle;
  bool left = h == 0 || h == 6 || h == 7, right = h == 2 || h == 3 || h == 4;
  bool top = h <= 2, bottom = h >= 4 && h <= 6;
  float dx = L.X - d.downL.X, dy = L.Y - d.downL.Y;
  float x0 = o.X, y0 = o.Y, x1 = o.X + o.Width, y1 = o.Y + o.Height;
  if (left) x0 += dx;
  if (right) x1 += dx;
  if (top) y0 += dy;
  if (bottom) y1 += dy;
  d.guideX.clear();
  d.guideY.clear();
  if (d.snap && GetKeyState(VK_MENU) >= 0) {
    std::vector<float> tx, ty;
    Targets(tx, ty);
    float adj = 0, gd = 0;
    auto snapEdge = [&](float& v, const std::vector<float>& t, std::vector<float>& guides) {
      if (SnapAxis(&v, 1, t, &adj, &gd)) {
        v += adj;
        guides.push_back(gd);
      } else if (d.grid) {
        v = std::round(v / 10) * 10;
      }
    };
    if (left) snapEdge(x0, tx, d.guideX);
    if (right) snapEdge(x1, tx, d.guideX);
    if (top) snapEdge(y0, ty, d.guideY);
    if (bottom) snapEdge(y1, ty, d.guideY);
  }
  if (x1 - x0 < 4) {
    if (left) x0 = x1 - 4;
    else x1 = x0 + 4;
  }
  if (y1 - y0 < 4) {
    if (top) y0 = y1 - 4;
    else y1 = y0 + 4;
  }
  if (GetKeyState(VK_SHIFT) < 0 && (h % 2) == 0 && o.Width > 0 && o.Height > 0) {
    float ratio = o.Width / o.Height, nw = x1 - x0, nh = y1 - y0;
    if (nw / o.Width > nh / o.Height) nh = nw / ratio;
    else nw = nh * ratio;
    if (left) x0 = x1 - nw;
    else x1 = x0 + nw;
    if (top) y0 = y1 - nh;
    else y1 = y0 + nh;
    d.guideX.clear();
    d.guideY.clear();
  }
  w->SetBox(RectF(x0, y0, x1 - x0, y1 - y0));
}

// ---------------------------------------------------------------- in-place editor

LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  switch (m) {
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        PostMessageW(g.hwnd, WM_APP_ENDEDIT, 0, (LPARAM)h);
        return 0;
      }
      if ((wp == VK_RETURN && (!d.editMulti || GetKeyState(VK_CONTROL) < 0)) || wp == VK_TAB) {
        PostMessageW(g.hwnd, WM_APP_ENDEDIT, 1, (LPARAM)h);
        return 0;
      }
      break;
    case WM_CHAR:
      if (wp == VK_ESCAPE || wp == VK_TAB || (wp == VK_RETURN && !d.editMulti) || wp == 10) return 0;
      break;
    case WM_KILLFOCUS: PostMessageW(g.hwnd, WM_APP_ENDEDIT, 1, (LPARAM)h); break;
  }
  return DefSubclassProc(h, m, wp, lp);
}

std::wstring ToCrLf(const std::wstring& s) {
  std::wstring o;
  for (wchar_t c : s) {
    if (c == L'\n') o += L"\r\n";
    else if (c != L'\r') o += c;
  }
  return o;
}
std::wstring FromCrLf(const std::wstring& s) {
  std::wstring o;
  for (wchar_t c : s)
    if (c != L'\r') o += c;
  return o;
}
std::wstring EditText() {
  int n = GetWindowTextLengthW(d.edit);
  std::wstring s(n + 1, L'\0');
  GetWindowTextW(d.edit, s.data(), n + 1);
  s.resize(n);
  return FromCrLf(s);
}

void BeginEdit(int row) {
  EndEdit(true);
  if (row < 0 || row >= (int)d.rows.size()) return;
  Widget* w = Primary();
  if (!w) return;
  const PropRow& pr = d.rows[row];
  PropKind kind = pr.def ? pr.def->kind : PropKind::Text;
  bool multi = kind == PropKind::LongText;
  RectF b = pr.box;
  RectF view = R(PX, PY + 4, PW, PH - 8);
  if (b.Y < view.Y || b.Y + b.Height > view.Y + view.Height) return;
  DWORD style = WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | (multi ? ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL : 0);
  int pad = (int)S(10);
  int eh = multi ? (int)(b.Height - S(12)) : (int)S(20);
  int ey = multi ? (int)(b.Y + S(6)) : (int)(b.Y + (b.Height - S(20)) / 2);
  d.edit = CreateWindowExW(0, L"EDIT", L"", style, (int)b.X + pad, ey, (int)b.Width - 2 * pad, eh, g.hwnd,
                           (HMENU)(INT_PTR)600, g.inst, nullptr);
  if (!d.edit) return;
  SendMessageW(d.edit, WM_SETFONT, (WPARAM)g.editFont, TRUE);
  d.editRow = row;
  d.editKey = pr.key;
  d.editWidget = w->id;
  d.editOld = w->Get(pr.key);
  d.editMulti = multi;
  d.editNumeric = kind == PropKind::Number;
  SetWindowTextW(d.edit, ToCrLf(d.editOld).c_str());
  SetWindowSubclass(d.edit, EditProc, 1, 0);
  BeginChange();
  SetFocus(d.edit);
  SendMessageW(d.edit, EM_SETSEL, 0, -1);
  InvalidateAll();
}

void EndEdit(bool commit) {
  if (!d.edit) return;
  HWND e = d.edit;
  std::wstring text = EditText();
  d.edit = nullptr;
  d.editRow = -1;
  if (Widget* w = FindW(d.editWidget)) {
    if (!commit) {
      w->Set(d.editKey, d.editOld);
    } else if (d.editNumeric) {
      double v;
      if (ParseDouble(text, &v)) w->SetNum(d.editKey, v);
      else if (text.find(L'{') != std::wstring::npos) w->Set(d.editKey, text);
      else w->Set(d.editKey, d.editOld);
    } else {
      w->Set(d.editKey, text);
    }
  }
  RemoveWindowSubclass(e, EditProc, 1);
  DestroyWindow(e);
  if (!GetFocus()) SetFocus(g.hwnd);
  Commit();
  Touched();
}

// ---------------------------------------------------------------- property helpers

const ARGB* PaletteFor(const std::wstring& key, int* n) {
  static const std::wstring dark[] = {L"track", L"background", L"face", L"grid_color", L"shadow_color"};
  for (auto& k : dark)
    if (key == k) {
      *n = 9;
      return kDarkPalette;
    }
  *n = 9;
  return kAccentPalette;
}

std::vector<std::wstring> Split(const std::wstring& s) {
  std::vector<std::wstring> v;
  size_t a = 0;
  while (true) {
    size_t b = s.find(L'|', a);
    v.push_back(s.substr(a, b == std::wstring::npos ? std::wstring::npos : b - a));
    if (b == std::wstring::npos) break;
    a = b + 1;
  }
  return v;
}

const PropDef* CommonDef(const wchar_t* key) {
  for (auto& p : CommonProps())
    if (p.key == key) return &p;
  return nullptr;
}

void SetProp(const std::wstring& key, const std::wstring& value) {
  Widget* w = Primary();
  if (!w) return;
  BeginChange();
  w->Set(key, value);
  Commit();
}

void BindDataTo(Widget& w, const std::wstring& key, const DataDef& dd, int mode) {
  if (mode == PAL_INSERT) {
    w.Set(key, w.Get(key) + DataText(dd));
    return;
  }
  bool numeric = dd.kind != DataKind::Text && dd.kind != DataKind::Time;
  if (key != L"value") {
    w.Set(key, L"{" + dd.key + L"}");
    return;
  }
  w.Set(L"value", L"{" + dd.key + L"}");
  if (numeric) {
    w.SetNum(L"min", dd.min);
    w.SetNum(L"max", dd.max);
  }
  if (w.type == L"gauge" || w.type == L"dial") {
    w.Set(L"text", DataText(dd));
    w.Set(L"caption", dd.shortName);
  }
  if (w.type == L"stat") {
    std::wstring cap = dd.shortName;
    CharUpperBuffW(cap.data(), (DWORD)cap.size());
    w.Set(L"text", DataText(dd));
    w.Set(L"caption", cap);
    w.Set(L"icon", dd.icon);
    w.SetBool(L"show_bar", numeric);
  }
  if (w.type == L"graph") w.SetBool(L"autoscale", dd.kind == DataKind::Rate);
}

// ---------------------------------------------------------------- painting: canvas card

void PaintCanvas(Graphics& gr) {
  RectF card = R(268, 92, 528, kBottom - 92);
  FillRound(gr, card, S(14), col::card);
  StrokeRound(gr, card, S(14), col::cardBorder);

  // search bar
  RectF sb = R(CX, 104, CS, 36);
  bool hot = Hot(ID_D_SEARCH, 0);
  FillRound(gr, sb, S(10), hot ? 0xFF141820 : col::input);
  StrokeRound(gr, sb, S(10), hot ? col::accent : col::inputBorder);
  Icon(gr, ico::search, g.f.iconSm.get(), col::accent, sb.X + S(20), sb.Y + sb.Height / 2);
  Str(gr, L"Add anything: try \x201Cred cpu gauge\x201D, \x201C" L"clock\x201D, \x201Cwifi icon\x201D...", g.f.body.get(),
      col::faint, RectF(sb.X + S(38), sb.Y, sb.Width - S(110), sb.Height), 0, 1);
  RectF kb(sb.X + sb.Width - S(66), sb.Y + S(8), S(56), S(20));
  FillRound(gr, kb, S(5), col::btn);
  Str(gr, L"Ctrl+K", g.f.captionSemi.get(), col::dim, kb, 1, 1);
  AddHit(ID_D_SEARCH, 0, sb);

  // rendered layout
  RectF c = CanvasRect();
  SolidBrush cbg(C(0xFF07080B));
  gr.FillRectangle(&cbg, c);
  int pw = (int)std::lround(d.layout.width * K()), ph = (int)std::lround(d.layout.height * K());
  if (d.canvasDirty || !d.canvas) {
    FrameResult fr = d.renderer.RenderLayout(d.layout, DirOf(d.path), g.engine.GetStats(), std::max(pw, 1),
                                             std::max(ph, 1));
    d.canvas = std::move(fr.bmp);
    d.canvasDirty = false;
  }
  if (d.canvas) {
    GraphicsState gs = gr.Save();
    gr.SetInterpolationMode(InterpolationModeNearestNeighbor);
    gr.SetPixelOffsetMode(PixelOffsetModeHalf);
    gr.DrawImage(d.canvas.get(), c.X, c.Y, (REAL)pw, (REAL)ph);
    gr.Restore(gs);
  }
  GraphicsState gsClip = gr.Save();
  gr.SetClip(c);
  float k = K();
  if (d.grid) {
    SolidBrush dot(C(0x38FFFFFF));
    for (int gx = 20; gx < d.layout.width; gx += 20)
      for (int gy = 20; gy < d.layout.height; gy += 20) gr.FillRectangle(&dot, c.X + gx * k - 0.75f, c.Y + gy * k - 0.75f, 1.5f, 1.5f);
  }
  if (d.mask && g.engine.GetStatus().round) {
    GraphicsPath p;
    p.AddRectangle(c);
    p.AddEllipse(RectF(c.X, c.Y, d.layout.width * k, d.layout.height * k));
    SolidBrush shade(Color(175, 7, 8, 11));
    gr.FillPath(&shade, &p);
    Pen rim(C(0x40FFFFFF), 1.f);
    gr.DrawEllipse(&rim, RectF(c.X, c.Y, d.layout.width * k, d.layout.height * k));
  }
  // hover
  if (d.drag == Drag::None && !d.hoverId.empty() && !IsSel(d.hoverId))
    if (Widget* w = FindW(d.hoverId)) {
      Pen p(CA(col::accent, 120), 1.f);
      p.SetDashStyle(DashStyleDash);
      gr.DrawRectangle(&p, ToScreen(w->Box()));
    }
  // selection
  for (auto* w : SelWidgets()) {
    RectF r = ToScreen(w->Box());
    Pen p(C(w->Locked() ? col::amber : col::accent), S(1.5f));
    if (w->Hidden()) p.SetDashStyle(DashStyleDot);
    gr.DrawRectangle(&p, r);
    if (w->Locked()) Icon(gr, ico::lock, g.f.iconXs.get(), col::amber, r.X + r.Width - S(8), r.Y + S(8));
  }
  if (Widget* w = Primary())
    if (!w->Locked() && !w->Hidden()) {
      RectF r = ToScreen(w->Box());
      SolidBrush hb(C(0xFFFFFFFF));
      Pen hp(C(col::accent), S(1.5f));
      for (int i = 0; i < 8; ++i) {
        PointF pt = HandlePt(r, i);
        RectF hr(pt.X - S(4), pt.Y - S(4), S(8), S(8));
        gr.FillRectangle(&hb, hr);
        gr.DrawRectangle(&hp, hr);
      }
    }
  if (d.sel.size() > 1) {
    RectF bb = ToScreen(BoundsOf(SelWidgets()));
    Pen p(CA(col::accent, 140), 1.f);
    p.SetDashStyle(DashStyleDash);
    gr.DrawRectangle(&p, Inflate(bb, S(4), S(4)));
  }
  // smart guides
  Pen gp(C(col::pink), 1.f);
  for (float gx : d.guideX) gr.DrawLine(&gp, c.X + gx * k, c.Y, c.X + gx * k, c.Y + c.Height);
  for (float gy : d.guideY) gr.DrawLine(&gp, c.X, c.Y + gy * k, c.X + c.Width, c.Y + gy * k);
  if (d.drag == Drag::Marquee) {
    RectF m = ToScreen(d.marquee);
    SolidBrush mb(CA(col::accent, 30));
    gr.FillRectangle(&mb, m);
    Pen mp(C(col::accent), 1.f);
    gr.DrawRectangle(&mp, m);
  }
  if (d.drag == Drag::Tile && c.Contains(d.tilePt) && d.tileType >= 0) {
    const TypeDef& t = WidgetTypes()[d.tileType];
    RectF r(d.tilePt.X - t.w * k / 2, d.tilePt.Y - t.h * k / 2, t.w * k, t.h * k);
    SolidBrush fb(CA(col::accent, 30));
    gr.FillRectangle(&fb, r);
    Pen p(C(col::accent), S(1.5f));
    p.SetDashStyle(DashStyleDash);
    gr.DrawRectangle(&p, r);
  }
  gr.Restore(gsClip);
  if (d.drag == Drag::Tile && d.moved && d.tileType >= 0) {
    const TypeDef& t = WidgetTypes()[d.tileType];
    float tw = TextW(gr, t.name, g.f.captionSemi.get()) + S(34);
    RectF chip(d.tilePt.X + S(12), d.tilePt.Y + S(10), tw, S(24));
    FillRound(gr, chip, S(12), col::accent);
    Icon(gr, t.icon.c_str(), g.f.iconXs.get(), col::accentText, chip.X + S(13), chip.Y + chip.Height / 2);
    Str(gr, t.name, g.f.captionSemi.get(), col::accentText, RectF(chip.X + S(24), chip.Y, tw, chip.Height), 0, 1);
  }

  // toolbar
  struct Tool {
    const wchar_t* glyph;
    bool on, enabled;
  } tools[] = {{ico::undo, false, !d.undo.empty()},  {ico::redo, false, !d.redo.empty()},
               {ico::copy, false, !d.sel.empty()},  {ico::del, false, !d.sel.empty()},
               {L"\xE74A", false, !d.sel.empty()},  {L"\xE74B", false, !d.sel.empty()},
               {ico::grid, d.grid, true},           {ico::move, d.snap, true},
               {ico::circle, d.mask, true}};
  float tx = CX;
  for (int i = 0; i < 9; ++i) {
    if (i == 2 || i == 4 || i == 6) tx += 10;
    IconButton(gr, ID_D_TOOL, i, R(tx, 642, 32, 32), tools[i].glyph, tools[i].on, tools[i].enabled);
    tx += 36;
  }
  std::wstring info;
  if (Widget* w = Primary()) {
    RectF b = w->Box();
    info = FormatW(L"X %s  Y %s   %s \x00D7 %s", NumToString(b.X).c_str(), NumToString(b.Y).c_str(),
                   NumToString(b.Width).c_str(), NumToString(b.Height).c_str());
  } else if (!d.sel.empty()) {
    info = FormatW(L"%zu selected", d.sel.size());
  } else {
    info = FormatW(L"%zu widget%s", d.layout.widgets.size(), d.layout.widgets.size() == 1 ? L"" : L"s");
  }
  Str(gr, info, g.f.caption.get(), col::dim, R(tx + 8, 642, CX + CS - tx - 8, 32), 2, 1);
  Str(gr,
      L"Drag to move \x00B7 handles resize (Shift keeps the ratio, Alt skips snapping) \x00B7 arrows nudge \x00B7 "
      L"double-click a text to edit it \x00B7 right-click for more",
      g.f.caption.get(), col::faint, R(CX, 684, CS, 60), 0, 0, true);

  if (!d.toast.empty()) {
    float tw = TextW(gr, d.toast, g.f.bodySemi.get()) + S(36);
    RectF t(c.X + (c.Width - tw) / 2, c.Y + c.Height - S(48), tw, S(32));
    FillRound(gr, t, S(16), 0xF01B1F27);
    StrokeRound(gr, t, S(16), CA(col::accent, 90).GetValue());
    Str(gr, d.toast, g.f.bodySemi.get(), col::text, t, 1, 1);
  }
}

// ---------------------------------------------------------------- painting: panel tabs

void Label(Graphics& gr, float y, float h, const std::wstring& label) {
  Str(gr, label, g.f.body.get(), col::dim, R(LX, y, 112, h), 0, 1);
}

int AddRow(const PropDef* def, const std::wstring& key, const RectF& box) {
  d.rows.push_back({def, key, box});
  return (int)d.rows.size() - 1;
}

void NumBox(Graphics& gr, const PropDef* def, const std::wstring& key, const RectF& box, const std::wstring& prefix) {
  Widget* w = Primary();
  int row = AddRow(def, key, box);
  bool editing = d.edit && d.editRow == row;
  InputBox(gr, box, editing || Hot(ID_D_NUM, row) || (d.drag == Drag::Scrub && d.scrubRow == row));
  float tx = box.X + S(10);
  if (!prefix.empty()) {
    Str(gr, prefix, g.f.captionSemi.get(), col::faint, RectF(tx, box.Y, S(20), box.Height), 0, 1);
    tx += S(16);
  }
  if (!editing) {
    std::wstring v = w->Get(key);
    double dv;
    if (ParseDouble(v, &dv)) v = NumToString(std::round(dv * 100) / 100);
    Str(gr, v, g.f.bodySemi.get(), col::text, RectF(tx, box.Y, box.X + box.Width - tx - S(30), box.Height), 0, 1);
  }
  if (def && !def->unit.empty())
    Str(gr, def->unit, g.f.caption.get(), col::faint, RectF(box.X, box.Y, box.Width - S(10), box.Height), 2, 1);
  AddHit(ID_D_NUM, row, box);
}

void ValueBox(Graphics& gr, int id, int row, const RectF& box, const std::wstring& text, ARGB colr,
              const wchar_t* glyph = nullptr, const wchar_t* trail = nullptr) {
  bool editing = d.edit && d.editRow == row;
  InputBox(gr, box, editing || Hot(id, row));
  float tx = box.X + S(10);
  if (glyph) {
    Icon(gr, glyph, g.f.iconSm.get(), col::accent, tx + S(8), box.Y + box.Height / 2);
    tx += S(24);
  }
  if (!editing)
    Str(gr, text, g.f.body.get(), colr, RectF(tx, box.Y, box.X + box.Width - tx - S(trail ? 28.f : 8.f), box.Height),
        0, 1);
  if (trail) Icon(gr, trail, g.f.iconXs.get(), col::faint, box.X + box.Width - S(14), box.Y + box.Height / 2);
  AddHit(id, row, box);
}

float PaintAddTab(Graphics& gr, float y) {
  float x = LX, w = PW - 32;
  RectF sb = R(x, y, w, 40);
  bool hot = Hot(ID_D_SEARCH, 1);
  FillRound(gr, sb, S(10), hot ? 0xFF141820 : col::input);
  StrokeRound(gr, sb, S(10), hot ? col::accent : col::inputBorder);
  Icon(gr, ico::search, g.f.iconSm.get(), col::accent, sb.X + S(20), sb.Y + sb.Height / 2);
  Str(gr, L"Search widgets, data, icons, commands...", g.f.body.get(), col::faint,
      RectF(sb.X + S(38), sb.Y, sb.Width - S(48), sb.Height), 0, 1);
  AddHit(ID_D_SEARCH, 1, sb);
  y += 54;
  Section(gr, L"WIDGETS \x00B7 DRAG ONTO THE SCREEN OR CLICK", x, y);
  y += 22;
  const auto& types = WidgetTypes();
  float tw = (w - 16) / 3, th = 66;
  for (size_t i = 0; i < types.size(); ++i) {
    RectF r = R(x + (i % 3) * (tw + 8), y + (i / 3) * (th + 8), tw, th);
    bool h = Hot(ID_D_ADD_TILE, (int)i);
    FillRound(gr, r, S(10), h ? col::btnHover : 0xFF1D2129);
    if (h) StrokeRound(gr, r, S(10), CA(col::accent, 120).GetValue());
    Icon(gr, types[i].icon.c_str(), g.f.iconLg.get(), h ? col::accent : col::dim, r.X + r.Width / 2, r.Y + S(25));
    Str(gr, types[i].name, g.f.caption.get(), h ? col::text : col::dim,
        RectF(r.X + S(4), r.Y + S(42), r.Width - S(8), S(18)), 1, 1);
    AddHit(ID_D_ADD_TILE, (int)i, r);
  }
  y += ((types.size() + 2) / 3) * (th + 8) + 14;
  Section(gr, L"QUICK ADD", x, y);
  y += 22;
  const auto& presets = Presets();
  for (size_t i = 0; i < presets.size(); ++i) {
    RectF r = R(x, y, w, 44);
    bool h = Hot(ID_D_PRESET, (int)i);
    if (h) FillRound(gr, r, S(8), col::btnHover);
    Icon(gr, presets[i].icon, g.f.iconSm.get(), col::accent, r.X + S(20), r.Y + r.Height / 2);
    Str(gr, presets[i].name, g.f.bodySemi.get(), col::text, RectF(r.X + S(40), r.Y + S(4), r.Width - S(48), S(20)), 0, 1);
    Str(gr, presets[i].desc, g.f.caption.get(), col::faint, RectF(r.X + S(40), r.Y + S(22), r.Width - S(48), S(18)),
        0, 1);
    AddHit(ID_D_PRESET, (int)i, r);
    y += 46;
  }
  return y;
}

float PaintPropsTab(Graphics& gr, float y) {
  float x = LX, w = PW - 32;
  if (d.sel.empty()) {
    Icon(gr, ico::move, g.f.iconXl.get(), col::faint, S(PX + PW / 2), S(y + 40));
    Str(gr, L"Nothing selected", g.f.cardTitle.get(), col::text, R(x, y + 74, w, 22), 1, 1);
    Str(gr,
        L"Click a widget on the screen to edit it, drag it to move it, or add something new. Double-click a text to "
        L"change it.",
        g.f.body.get(), col::dim, R(x + 10, y + 100, w - 20, 60), 1, 0, true);
    Button(gr, ID_D_ADD_HINT, R(x + 60, y + 168, w - 120, 36), L"Add a widget  (Ctrl+K)", ico::plus, true);
    return y + 220;
  }
  if (d.sel.size() > 1) {
    Str(gr, FormatW(L"%zu widgets selected", d.sel.size()), g.f.cardTitle.get(), col::text, R(x, y, w, 24), 0, 1);
    y += 34;
    Section(gr, L"ALIGN AND DISTRIBUTE", x, y);
    y += 22;
    const wchar_t* glyphs[] = {ico::alignL, ico::alignC, ico::alignR, L"\xE70E", L"\xE76F", L"\xE70D",
                               L"\xE76F", L"\xE8CB"};
    for (int i = 0; i < 8; ++i) IconButton(gr, ID_D_SEL_ACTION, i, R(x + i * 40, y, 36, 36), glyphs[i], false, i < 6 || d.sel.size() >= 3);
    y += 44;
    Str(gr, L"Left \x00B7 center \x00B7 right \x00B7 top \x00B7 middle \x00B7 bottom \x00B7 spread across \x00B7 spread down",
        g.f.caption.get(), col::faint, R(x, y, w, 34), 0, 0, true);
    y += 44;
    Button(gr, ID_D_SEL_ACTION, R(x, y, (w - 8) / 2, 34), L"Duplicate", ico::copy, false, 8);
    Button(gr, ID_D_SEL_ACTION, R(x + (w + 8) / 2, y, (w - 8) / 2, 34), L"Delete", ico::del, false, 9);
    y += 42;
    Button(gr, ID_D_SEL_ACTION, R(x, y, (w - 8) / 2, 34), L"Lock / unlock", ico::lock, false, 10);
    Button(gr, ID_D_SEL_ACTION, R(x + (w + 8) / 2, y, (w - 8) / 2, 34), L"Hide / show", ico::eye, false, 11);
    return y + 44;
  }
  Widget* wd = Primary();
  if (!wd) return y;
  const TypeDef* td = FindType(wd->type);
  // header
  RectF ib = R(x, y, 40, 40);
  FillRound(gr, ib, S(10), CA(col::accent, 30).GetValue());
  if (td) Icon(gr, td->icon.c_str(), g.f.iconLg.get(), col::accent, ib.X + ib.Width / 2, ib.Y + ib.Height / 2);
  Str(gr, DisplayName(*wd), g.f.cardTitle.get(), col::text, R(x + 52, y, w - 52 - 150, 22), 0, 1);
  Str(gr, (td ? td->name : wd->type) + L" \x00B7 " + wd->id, g.f.caption.get(), col::faint, R(x + 52, y + 20, w - 52 - 150, 18), 0, 1);
  float bx = x + w - 148;
  IconButton(gr, ID_D_SEL_ACTION, 8, R(bx, y + 4, 34, 32), ico::copy);
  IconButton(gr, ID_D_SEL_ACTION, 9, R(bx + 38, y + 4, 34, 32), ico::del);
  IconButton(gr, ID_D_SEL_ACTION, 10, R(bx + 76, y + 4, 34, 32), wd->Locked() ? ico::lock : ico::unlock, wd->Locked());
  IconButton(gr, ID_D_SEL_ACTION, 11, R(bx + 114, y + 4, 34, 32), wd->Hidden() ? ico::eyeOff : ico::eye, wd->Hidden());
  y += 54;

  // common layout properties
  Section(gr, L"LAYOUT", x, y);
  y += 22;
  Label(gr, y, 36, L"Name");
  {
    int row = AddRow(CommonDef(L"name"), L"name", R(EX, y + 3, EW, 30));
    std::wstring n = wd->Get(L"name");
    ValueBox(gr, ID_D_TEXT, row, d.rows[row].box, n.empty() ? (td ? td->name : wd->type) : n, n.empty() ? col::faint : col::text);
  }
  y += 38;
  float hw = (EW - 8) / 2;
  Label(gr, y, 36, L"Position");
  NumBox(gr, CommonDef(L"x"), L"x", R(EX, y + 3, hw, 30), L"X");
  NumBox(gr, CommonDef(L"y"), L"y", R(EX + hw + 8, y + 3, hw, 30), L"Y");
  y += 38;
  Label(gr, y, 36, L"Size");
  NumBox(gr, CommonDef(L"w"), L"w", R(EX, y + 3, hw, 30), L"W");
  NumBox(gr, CommonDef(L"h"), L"h", R(EX + hw + 8, y + 3, hw, 30), L"H");
  y += 38;
  Label(gr, y, 36, L"Turn \x00B7 opacity");
  NumBox(gr, CommonDef(L"angle"), L"angle", R(EX, y + 3, hw, 30), L"");
  NumBox(gr, CommonDef(L"opacity"), L"opacity", R(EX + hw + 8, y + 3, hw, 30), L"");
  y += 44;
  if (!td) return y;

  std::wstring group;
  for (auto& p : td->props) {
    if (p.group != group) {
      group = p.group;
      std::wstring up = group;
      CharUpperBuffW(up.data(), (DWORD)up.size());
      y += 6;
      Section(gr, up, x, y);
      y += 22;
    }
    std::wstring v = wd->Get(p.key, p.def);
    switch (p.kind) {
      case PropKind::Number:
        Label(gr, y, 36, p.label);
        NumBox(gr, &p, p.key, R(EX, y + 3, EW, 30), L"");
        y += 38;
        break;
      case PropKind::Text: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, EW, 30));
        ValueBox(gr, ID_D_TEXT, row, d.rows[row].box, v.empty() ? L"(empty)" : v, v.empty() ? col::faint : col::text);
        y += 38;
        break;
      }
      case PropKind::LongText: {
        Label(gr, y, 26, p.label);
        int row = AddRow(&p, p.key, R(x, y + 28, w, 66));
        Chip(gr, ID_D_INSERT_DATA, row, R(x + w - 96, y + 2, 96, 22), L"+ live data");
        bool editing = d.edit && d.editRow == row;
        RectF box = d.rows[row].box;
        InputBox(gr, box, editing || Hot(ID_D_TEXT, row));
        if (!editing)
          Str(gr, v.empty() ? L"(empty)" : v, g.f.body.get(), v.empty() ? col::faint : col::text,
              RectF(box.X + S(10), box.Y + S(6), box.Width - S(20), box.Height - S(12)), 0, 0, true);
        AddHit(ID_D_TEXT, row, box);
        y += 102;
        break;
      }
      case PropKind::Color: {
        Label(gr, y, 32, p.label);
        int row = AddRow(&p, p.key, R(EX, y, EW, 32));
        int n = 0;
        const ARGB* pal = PaletteFor(p.key, &n);
        ARGB c = 0;
        ParseColor(v, &c);
        Swatches(gr, ID_D_COLOR, S(EX + 2), S(y + 8), pal, n, c, row * 16, 16, true);
        y += 34;
        break;
      }
      case PropKind::Bool: {
        int row = AddRow(&p, p.key, R(x, y, w, 32));
        Toggle(gr, ID_D_BOOL, d.rows[row].box, p.label, L"", wd->Bool(p.key, v == L"1"), row);
        y += 36;
        break;
      }
      case PropKind::Choice: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, EW, 30));
        auto opts = Split(p.options), labels = Split(p.optionLabels);
        int sel = -1;
        for (size_t i = 0; i < opts.size(); ++i)
          if (ToLower(v) == opts[i]) sel = (int)i;
        Segmented(gr, ID_D_CHOICE, d.rows[row].box, labels.size() == opts.size() ? labels : opts, sel, row * 16);
        y += 38;
        break;
      }
      case PropKind::Data: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, EW - 36, 30));
        ValueBox(gr, ID_D_DATA, row, d.rows[row].box, DataLabelForValue(v), col::text, ico::pulse, L"\xE70D");
        IconButton(gr, ID_D_DATA_EDIT, row, R(EX + EW - 32, y + 3, 32, 30), ico::edit);
        y += 38;
        break;
      }
      case PropKind::Font: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, EW, 30));
        ValueBox(gr, ID_D_FONT, row, d.rows[row].box, v, col::text, nullptr, L"\xE70D");
        y += 38;
        break;
      }
      case PropKind::File: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, v.empty() ? EW : EW - 36, 30));
        ValueBox(gr, ID_D_FILE, row, d.rows[row].box, v.empty() ? L"Choose a picture..." : FileNameOf(v),
                 v.empty() ? col::faint : col::text, ico::folder);
        if (!v.empty()) IconButton(gr, ID_D_FILE_CLEAR, row, R(EX + EW - 32, y + 3, 32, 30), ico::close);
        y += 38;
        break;
      }
      case PropKind::Icon: {
        Label(gr, y, 36, p.label);
        int row = AddRow(&p, p.key, R(EX, y + 3, EW, 30));
        std::wstring glyph = IconGlyph(v);
        ValueBox(gr, ID_D_ICON, row, d.rows[row].box, v, col::text, glyph.c_str(), L"\xE70D");
        y += 38;
        break;
      }
    }
  }
  return y + 8;
}

float PaintLayersTab(Graphics& gr, float y) {
  float x = PX + 12, w = PW - 24;
  d.layerRows.clear();
  size_t n = d.layout.widgets.size();
  Str(gr, n ? L"Top of the list is drawn on top. Drag rows to reorder." : L"No widgets yet: add one from the Add tab.",
      g.f.caption.get(), col::faint, R(LX, y, PW - 32, 20), 0, 1);
  y += 28;
  for (size_t i = 0; i < n; ++i) {
    int wi = (int)(n - 1 - i);
    Widget& wd = d.layout.widgets[wi];
    RectF r = R(x, y, w, 38);
    bool sel = IsSel(wd.id);
    if (sel) FillRound(gr, r, S(8), col::navSel);
    else if (Hot(ID_D_LAYER, wi)) FillRound(gr, r, S(8), col::navHover);
    if (sel) FillRound(gr, RectF(r.X, r.Y + S(9), S(3), S(20)), S(1.5f), col::accent);
    AddHit(ID_D_LAYER, wi, r);
    const TypeDef* td = FindType(wd.type);
    ARGB fg = wd.Hidden() ? col::faint : col::text;
    if (td) Icon(gr, td->icon.c_str(), g.f.iconSm.get(), sel ? col::accent : col::dim, r.X + S(20), r.Y + r.Height / 2);
    Str(gr, DisplayName(wd), g.f.bodySemi.get(), fg, RectF(r.X + S(40), r.Y + S(2), r.Width - S(120), S(20)), 0, 1);
    Str(gr, wd.id, g.f.caption.get(), col::faint, RectF(r.X + S(40), r.Y + S(19), r.Width - S(120), S(16)), 0, 1);
    IconButton(gr, ID_D_LAYER_EYE, wi, RectF(r.X + r.Width - S(70), r.Y + S(4), S(30), S(30)),
               wd.Hidden() ? ico::eyeOff : ico::eye, wd.Hidden());
    IconButton(gr, ID_D_LAYER_LOCK, wi, RectF(r.X + r.Width - S(36), r.Y + S(4), S(30), S(30)),
               wd.Locked() ? ico::lock : ico::unlock, wd.Locked());
    d.layerRows.push_back(r);
    y += 42;
  }
  if (d.drag == Drag::Layer && d.moved && d.layerTo >= 0 && !d.layerRows.empty()) {
    float ly = d.layerTo < (int)d.layerRows.size() ? d.layerRows[d.layerTo].Y - S(2)
                                                    : d.layerRows.back().Y + d.layerRows.back().Height + S(2);
    FillRound(gr, RectF(S(x), ly - S(1.5f), S(w), S(3)), S(1.5f), col::accent);
  }
  return y;
}

float PaintScreenTab(Graphics& gr, float y) {
  float x = LX, w = PW - 32;
  Layout& L = d.layout;
  Section(gr, L"BACKGROUND", x, y);
  y += 22;
  Label(gr, y, 32, L"Color");
  Swatches(gr, ID_D_BG_COLOR, S(EX + 2), S(y + 8), kBgPalette, 8, L.background, 0, 16);
  y += 34;
  Label(gr, y, 32, L"Gradient to");
  Swatches(gr, ID_D_BG2, S(EX + 2), S(y + 8), kBg2Palette, 8, L.background2, 0, 16, true);
  y += 36;
  Label(gr, y, 36, L"Style");
  int st = L.backgroundStyle == L"radial" ? 1 : L.backgroundStyle == L"linear" ? 2 : 0;
  Segmented(gr, ID_D_BG_STYLE, R(EX, y + 3, EW, 30), {L"Solid", L"Radial", L"Linear"}, st);
  y += 40;
  Label(gr, y, 36, L"Picture");
  {
    bool has = !L.backgroundImage.empty();
    RectF box = R(EX, y + 3, has ? EW - 36 : EW, 30);
    InputBox(gr, box, Hot(ID_D_BG_IMG));
    Icon(gr, ico::folder, g.f.iconSm.get(), col::accent, box.X + S(18), box.Y + box.Height / 2);
    Str(gr, has ? FileNameOf(L.backgroundImage) : L"None (click to choose)", g.f.body.get(), has ? col::text : col::faint,
        RectF(box.X + S(34), box.Y, box.Width - S(40), box.Height), 0, 1);
    AddHit(ID_D_BG_IMG, -1, box);
    if (has) IconButton(gr, ID_D_BG_IMG_CLEAR, -1, R(EX + EW - 32, y + 3, 32, 30), ico::close);
    y += 40;
    if (has) {
      Label(gr, y, 36, L"Fit");
      Segmented(gr, ID_D_BG_FIT, R(EX, y + 3, EW, 30), {L"Fill", L"Fit", L"Stretch"}, L.backgroundFit);
      y += 40;
      Slider(gr, ID_D_BG_DIM, R(x, y, w, 46), L"Darken the picture", (float)L.backgroundDim, 0, 90,
             FormatW(L"%d %%", L.backgroundDim));
      y += 56;
    }
  }
  y += 8;
  Section(gr, L"START FROM A TEMPLATE (UNDO WITH CTRL+Z)", x, y);
  y += 22;
  const auto& tpl = Templates();
  float tw = (w - 8) / 2;
  for (size_t i = 0; i < tpl.size(); ++i) {
    RectF r = R(x + (i % 2) * (tw + 8), y + (i / 2) * 66, tw, 58);
    bool h = Hot(ID_D_TEMPLATE, (int)i);
    FillRound(gr, r, S(10), h ? col::btnHover : 0xFF1D2129);
    if (h) StrokeRound(gr, r, S(10), CA(col::accent, 120).GetValue());
    Str(gr, tpl[i].name, g.f.bodySemi.get(), col::text, RectF(r.X + S(12), r.Y + S(6), r.Width - S(20), S(20)), 0, 1);
    Str(gr, tpl[i].desc, g.f.caption.get(), col::faint, RectF(r.X + S(12), r.Y + S(25), r.Width - S(20), S(30)), 0, 0,
        true);
    AddHit(ID_D_TEMPLATE, (int)i, r);
  }
  y += ((tpl.size() + 1) / 2) * 66 + 10;
  Section(gr, L"LAYOUT FILE (SAVED AUTOMATICALLY)", x, y);
  y += 22;
  RectF fb = R(x, y, w, 46);
  InputBox(gr, fb);
  Str(gr, FileNameOf(d.path), g.f.bodySemi.get(), col::text, RectF(fb.X + S(12), fb.Y + S(4), fb.Width - S(24), S(20)), 0, 1);
  Str(gr, DirOf(d.path), g.f.caption.get(), col::faint, RectF(fb.X + S(12), fb.Y + S(23), fb.Width - S(24), S(18)), 0, 1);
  y += 56;
  float bw = (w - 16) / 3;
  Button(gr, ID_D_FILE_OPEN, R(x, y, bw, 34), L"Open...", ico::open);
  Button(gr, ID_D_FILE_SAVEAS, R(x + bw + 8, y, bw, 34), L"Save as...", ico::save);
  Button(gr, ID_D_FILE_FOLDER, R(x + 2 * (bw + 8), y, bw, 34), L"Folder", ico::folder);
  return y + 44;
}

void PaintPanel(Graphics& gr) {
  Segmented(gr, ID_D_TAB, R(PX, 92, PW, 36), {L"Add", L"Properties", L"Layers", L"Screen"}, d.tab);
  RectF pc = R(PX, PY, PW, PH);
  FillRound(gr, pc, S(14), col::card);
  StrokeRound(gr, pc, S(14), col::cardBorder);
  RectF view = R(PX, PY + 4, PW, PH - 8);
  float maxScroll = std::max(0.f, d.contentH[d.tab] - (PH - 8));
  d.scroll[d.tab] = std::clamp(d.scroll[d.tab], 0.f, maxScroll);
  GraphicsState gs = gr.Save();
  gr.SetClip(view);
  g.clipHits = true;
  g.hitClip = view;
  d.rows.clear();
  float y0 = PY + 16 - d.scroll[d.tab], end = y0;
  switch (d.tab) {
    case 0: end = PaintAddTab(gr, y0); break;
    case 1: end = PaintPropsTab(gr, y0); break;
    case 2: end = PaintLayersTab(gr, y0); break;
    default: end = PaintScreenTab(gr, y0); break;
  }
  g.clipHits = false;
  gr.Restore(gs);
  d.contentH[d.tab] = end - y0 + 16;
  if (d.contentH[d.tab] > PH - 8) {  // scroll indicator
    float vh = PH - 8, total = d.contentH[d.tab];
    float th = std::max(30.f, vh * vh / total);
    float ty = PY + 4 + (vh - th) * (d.scroll[d.tab] / std::max(1.f, total - vh));
    FillRound(gr, R(PX + PW - 7, ty, 3, th), S(1.5f), 0x40FFFFFF);
  }
  // keep the in-place editor glued to its row
  if (d.edit && d.editRow >= 0 && d.editRow < (int)d.rows.size()) {
    RectF b = d.rows[d.editRow].box;
    if (b.Y < view.Y || b.Y + b.Height > view.Y + view.Height) PostMessageW(g.hwnd, WM_APP_ENDEDIT, 1, (LPARAM)d.edit);
  }
}

}  // namespace

// ---------------------------------------------------------------- public API

void DesignerInit() {
  d.path = ResolvePath(g.s.layoutPath, ExeDir());
  if (d.path.empty()) d.path = JoinPath(ExeDir(), L"layouts\\default.ini");
  Layout l;
  if (FileExists(d.path) && l.LoadFile(d.path)) {
    for (auto& w : l.widgets) FillDefaults(w);
    d.layout = std::move(l);
  } else {
    d.layout = LayoutFromTemplate(L"system");
    d.layout.SaveFile(d.path);
  }
  g.s.layoutModel = std::make_shared<Layout>(d.layout);
  g.s.layoutBase = DirOf(d.path);
}

void DesignerPaint(Graphics& gr) {
  PaintCanvas(gr);
  PaintPanel(gr);
}

int DesignerSelectionCount() { return (int)d.sel.size(); }
bool DesignerDragging() { return d.drag != Drag::None; }
bool DesignerOwnsEdit(HWND h) { return h && h == d.edit; }

void DesignerEditChanged() {
  if (!d.edit) return;
  Widget* w = FindW(d.editWidget);
  if (!w) return;
  std::wstring t = EditText();
  if (d.editNumeric) {
    double v;
    if (ParseDouble(t, &v)) w->SetNum(d.editKey, v);
    else return;
  } else {
    w->Set(d.editKey, t);
  }
  Touched();
}

void DesignerEndEdit(bool commit) { EndEdit(commit); }

void ShowToast(const std::wstring& msg) {
  d.toast = msg;
  SetTimer(g.hwnd, TIMER_TOAST, 2400, nullptr);
  InvalidateAll();
}

void DesignerTimer(UINT_PTR id) {
  switch (id) {
    case TIMER_PUSH:
      KillTimer(g.hwnd, TIMER_PUSH);
      d.pushPending = false;
      PushToEngine();
      break;
    case TIMER_SAVE: Save(); break;
    case TIMER_TOAST:
      KillTimer(g.hwnd, TIMER_TOAST);
      d.toast.clear();
      InvalidateAll();
      break;
    case TIMER_BEGIN: {
      KillTimer(g.hwnd, TIMER_BEGIN);
      UpdateWindow(g.hwnd);
      for (size_t i = 0; i < d.rows.size(); ++i)
        if (d.rows[i].key == d.wantEditKey) {
          BeginEdit((int)i);
          break;
        }
      d.wantEditKey.clear();
      break;
    }
  }
}

void DesignerFrame() {
  if (g.page != PG_DESIGNER || d.drag != Drag::None) return;
  d.canvasDirty = true;
  InvalidateAll();
}

void DesignerFlush() {
  EndEdit(true);
  if (d.pushPending) {
    KillTimer(g.hwnd, TIMER_PUSH);
    d.pushPending = false;
  }
  Save();
}

void DesignerOpenFile(const std::wstring& path) {
  Layout l;
  if (!l.LoadFile(path)) {
    MessageBoxW(g.hwnd, (L"Could not read this layout:\n" + path).c_str(), L"TURZX Control", MB_ICONWARNING);
    return;
  }
  EndEdit(true);
  Save();
  for (auto& w : l.widgets) FillDefaults(w);
  d.layout = std::move(l);
  d.path = path;
  d.sel.clear();
  d.undo.clear();
  d.redo.clear();
  d.hasPending = false;
  g.s.layoutPath = path;
  g.s.Save(g.settingsPath);
  Touched();
  d.fileDirty = false;
  ShowToast(L"Opened " + FileNameOf(path));
  if (g.page != PG_DESIGNER) GoToPage(PG_DESIGNER);
}

void DesignerUseResult(const SearchResult& r, SearchScope scope, const std::wstring& key, int mode) {
  if (scope == SearchScope::Data) {
    const DataDef* dd = FindData(r.dataKey);
    if (!dd || d.sel.empty()) return;
    BeginChange();
    for (auto* w : SelWidgets())
      if (w->Find(key) || mode == PAL_INSERT) BindDataTo(*w, key, *dd, mode);
    Commit();
    ShowToast(L"Showing " + dd->name);
    return;
  }
  if (scope == SearchScope::Icons) {
    BeginChange();
    for (auto* w : SelWidgets()) w->Set(key, r.iconName);
    Commit();
    return;
  }
  switch (r.kind) {
    case ResultKind::Action: RunAction(r.id, r.hasNumber, r.number); break;
    case ResultKind::Template: ApplyTemplate(r.id); break;
    default: {
      PointF at = d.hasAddAt ? d.addAt : FreeSpot();
      d.hasAddAt = false;
      InsertWidgets(BuildWidgets(r, d.layout, at), r.title);
      break;
    }
  }
}

void RunAction(const std::wstring& id, bool hasNumber, double number) {
  EndEdit(true);
  if (id == L"undo") Undo();
  else if (id == L"redo") Redo();
  else if (id == L"delete") DeleteSel();
  else if (id == L"duplicate") DuplicateSel();
  else if (id == L"copy") CopySel();
  else if (id == L"paste") Paste();
  else if (id == L"cut") {
    CopySel();
    DeleteSel();
  } else if (id == L"front") ZOrder(true);
  else if (id == L"back") ZOrder(false);
  else if (id == L"center") CenterSel(true, true);
  else if (id == L"center_h") CenterSel(true, false);
  else if (id == L"center_v") CenterSel(false, true);
  else if (id == L"lock") ToggleFlag(L"locked");
  else if (id == L"hide") ToggleFlag(L"hidden");
  else if (id == L"select_all") {
    d.sel.clear();
    for (auto& w : d.layout.widgets)
      if (!w.Locked()) d.sel.push_back(w.id);
  } else if (id == L"grid") {
    d.grid = !d.grid;
    ShowToast(d.grid ? L"Grid on (snaps to 10 px)" : L"Grid off");
  } else if (id == L"snap") {
    d.snap = !d.snap;
    ShowToast(d.snap ? L"Snapping on" : L"Snapping off");
  } else if (id == L"clear") {
    BeginChange();
    d.layout.widgets.clear();
    d.sel.clear();
    Commit();
    ShowToast(L"Layout cleared \x00B7 Ctrl+Z to undo");
  } else if (id == L"open") {
    std::wstring p;
    if (PickFile(kLayoutFilter, d.path, &p)) DesignerOpenFile(p);
  } else if (id == L"save_as") {
    std::wstring p;
    if (PickSaveFile(kLayoutFilter, d.path, L"ini", &p)) {
      d.path = p;
      d.fileDirty = true;
      Save();
      g.s.layoutPath = p;
      g.s.Save(g.settingsPath);
      PushToEngine();
      ShowToast(L"Saved as " + FileNameOf(p));
    }
  } else if (id == L"folder") {
    OpenWithShell(L"explore", DirOf(d.path));
  } else if (id == L"bg_color") {
    if (g.page != PG_DESIGNER) GoToPage(PG_DESIGNER);
    d.tab = 3;
  } else if (id == L"bg_image") {
    std::wstring p;
    if (PickFile(kImageFilter, d.layout.backgroundImage, &p)) {
      BeginChange();
      d.layout.backgroundImage = p;
      if (d.layout.backgroundDim == 0) d.layout.backgroundDim = 30;
      Commit();
    }
  } else if (id == L"mode_dash") GoToPage(PG_DASH);
  else if (id == L"mode_image") GoToPage(PG_IMAGE);
  else if (id == L"mode_text") GoToPage(PG_TEXT);
  else if (id == L"brightness") {
    if (!hasNumber) {
      GoToPage(PG_SETTINGS);
    } else {
      g.s.brightness = (int)std::clamp(number, 0.0, 100.0);
      g.screenOff = false;
      g.engine.SetBrightness(g.s.brightness);
      g.s.Save(g.settingsPath);
      ShowToast(FormatW(L"Brightness %d %%", g.s.brightness));
    }
  } else if (id == L"rotate") {
    int r = hasNumber ? (((int)std::lround(number / 90.0) * 90) % 360 + 360) % 360 : (g.s.rotation + 90) % 360;
    g.s.rotation = r;
    Apply();
    ShowToast(FormatW(L"Screen rotated %d\x00B0", r));
  } else if (id == L"fps") {
    if (!hasNumber) {
      GoToPage(PG_SETTINGS);
    } else {
      g.s.fps = (int)std::clamp(number, 1.0, 30.0);
      Apply();
      ShowToast(FormatW(L"%d frames per second", g.s.fps));
    }
  } else if (id == L"screen_off") SetScreenOff(!g.screenOff);
  else if (id == L"reconnect") {
    g.engine.Reconnect();
    ShowToast(L"Reconnecting...");
  } else if (id == L"shortcuts") {
    MessageBoxW(g.hwnd,
                L"Ctrl+K or /\tsearch and add anything\n"
                L"Ctrl+Z / Ctrl+Y\tundo / redo\n"
                L"Ctrl+C / Ctrl+V / Ctrl+X\tcopy / paste / cut\n"
                L"Ctrl+D\tduplicate\n"
                L"Delete\tdelete the selection\n"
                L"Ctrl+A\tselect all\n"
                L"Arrows\tmove 1 px (Shift: 10 px)\n"
                L"[ and ]\tsend to back / bring to front\n"
                L"Ctrl+L / Ctrl+H\tlock / hide\n"
                L"G\ttoggle the grid\n"
                L"Esc\tdeselect\n\n"
                L"Mouse: drag to move, drag the handles to resize (Shift keeps the ratio, Alt skips snapping), "
                L"drag on empty space to select several, double-click a text to edit it, right-click for more.",
                L"Keyboard shortcuts", MB_ICONINFORMATION);
  }
  InvalidateAll();
}

bool DesignerMouseDown(float x, float y, bool dbl) {
  d.downPt = PointF(x, y);
  d.moved = false;
  if (const Hit* h = HitAt(x, y)) {
    switch (h->id) {
      case ID_D_NUM: {
        if (d.edit && d.editRow == h->idx) return false;
        EndEdit(true);
        Widget* w = Primary();
        if (!w || h->idx >= (int)d.rows.size()) return false;
        d.drag = Drag::Scrub;
        d.scrubRow = h->idx;
        double v = 0;
        ParseDouble(w->Get(d.rows[h->idx].key), &v);
        d.scrubStart = v;
        BeginChange();
        return true;
      }
      case ID_D_ADD_TILE:
        d.drag = Drag::Tile;
        d.tileType = h->idx;
        d.tilePt = PointF(x, y);
        return true;
      case ID_D_LAYER: {
        EndEdit(true);
        Widget& w = d.layout.widgets[h->idx];
        if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0) {
          if (IsSel(w.id)) d.sel.erase(std::find(d.sel.begin(), d.sel.end(), w.id));
          else d.sel.push_back(w.id);
        } else if (!IsSel(w.id)) {
          d.sel = {w.id};
          d.scroll[1] = 0;
        }
        d.drag = Drag::Layer;
        d.layerFrom = (int)d.layout.widgets.size() - 1 - h->idx;
        d.layerTo = -1;
        InvalidateAll();
        return true;
      }
      default: return false;
    }
  }
  RectF c = CanvasRect();
  if (!c.Contains(x, y)) return false;
  EndEdit(true);
  PointF L = ToLayout(x, y);
  d.downL = L;
  d.guideX.clear();
  d.guideY.clear();
  bool multi = GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0;
  int hd = HandleAt(x, y);
  if (hd >= 0) {
    d.drag = Drag::Resize;
    d.handle = hd;
    RecordOrig();
    return true;
  }
  Widget* w = WidgetAt(L);
  if (w) {
    if (dbl && w->Find(L"text")) {
      d.sel = {w->id};
      d.tab = 1;
      d.scroll[1] = 0;
      d.wantEditKey = L"text";
      SetTimer(g.hwnd, TIMER_BEGIN, 10, nullptr);
      InvalidateAll();
      return true;
    }
    if (multi) {
      if (IsSel(w->id)) d.sel.erase(std::find(d.sel.begin(), d.sel.end(), w->id));
      else d.sel.push_back(w->id);
      InvalidateAll();
      return true;
    }
    if (!IsSel(w->id)) {
      d.sel = {w->id};
      d.scroll[1] = 0;
    }
    if (d.tab == 0) d.tab = 1;
    d.drag = Drag::Move;
    RecordOrig();
  } else {
    if (!multi) d.sel.clear();
    d.selBefore = d.sel;
    d.drag = Drag::Marquee;
    d.marquee = RectF(L.X, L.Y, 0, 0);
  }
  InvalidateAll();
  return true;
}

void DesignerMouseMove(float x, float y) {
  PointF L = ToLayout(x, y);
  float dxs = x - d.downPt.X, dys = y - d.downPt.Y;
  if (!d.moved && std::fabs(dxs) + std::fabs(dys) > S(3)) d.moved = true;
  switch (d.drag) {
    case Drag::Move:
      if (!d.moved) return;
      BeginChange();
      MoveTo(L.X - d.downL.X, L.Y - d.downL.Y);
      Touched();
      break;
    case Drag::Resize:
      BeginChange();
      ResizeTo(L);
      Touched();
      break;
    case Drag::Marquee: {
      float x0 = std::min(L.X, d.downL.X), y0 = std::min(L.Y, d.downL.Y);
      d.marquee = RectF(x0, y0, std::fabs(L.X - d.downL.X), std::fabs(L.Y - d.downL.Y));
      d.sel = d.selBefore;
      for (auto& w : d.layout.widgets) {
        if (w.Hidden() || w.Locked() || IsSel(w.id)) continue;
        if (d.marquee.IntersectsWith(w.Box())) d.sel.push_back(w.id);
      }
      InvalidateAll();
      break;
    }
    case Drag::Scrub: {
      Widget* w = Primary();
      if (!w || d.scrubRow < 0 || d.scrubRow >= (int)d.rows.size() || !d.moved) return;
      const PropRow& pr = d.rows[d.scrubRow];
      double step = pr.def ? pr.def->step : 1;
      if (GetKeyState(VK_SHIFT) < 0) step *= 10;
      double v = d.scrubStart + std::round(dxs / S(2)) * step;
      if (pr.def && pr.def->max > pr.def->min) v = std::clamp(v, pr.def->min, pr.def->max);
      w->SetNum(pr.key, v);
      Touched();
      break;
    }
    case Drag::Layer: {
      if (!d.moved) return;
      int n = (int)d.layerRows.size(), to = n;
      for (int i = 0; i < n; ++i)
        if (y < d.layerRows[i].Y + d.layerRows[i].Height / 2) {
          to = i;
          break;
        }
      if (to != d.layerTo) {
        d.layerTo = to;
        InvalidateAll();
      }
      break;
    }
    case Drag::Tile:
      d.tilePt = PointF(x, y);
      InvalidateAll();
      break;
    default: break;
  }
}

void DesignerMouseUp(float x, float y) {
  Drag dr = d.drag;
  d.drag = Drag::None;
  d.guideX.clear();
  d.guideY.clear();
  switch (dr) {
    case Drag::Move:
    case Drag::Resize: Commit(); break;
    case Drag::Scrub:
      if (!d.moved) {
        d.hasPending = false;
        BeginEdit(d.scrubRow);
      } else {
        Commit();
      }
      break;
    case Drag::Layer:
      if (d.moved && d.layerTo >= 0 && d.layerFrom >= 0) {
        int n = (int)d.layout.widgets.size();
        std::vector<Widget> disp(d.layout.widgets.rbegin(), d.layout.widgets.rend());
        if (d.layerFrom < n) {
          int to = d.layerTo > d.layerFrom ? d.layerTo - 1 : d.layerTo;
          if (to != d.layerFrom) {
            BeginChange();
            Widget w = disp[d.layerFrom];
            disp.erase(disp.begin() + d.layerFrom);
            disp.insert(disp.begin() + std::clamp(to, 0, (int)disp.size()), w);
            d.layout.widgets.assign(disp.rbegin(), disp.rend());
            Commit();
          }
        }
      }
      d.layerTo = -1;
      break;
    case Drag::Tile:
      if (d.tileType >= 0 && d.tileType < (int)WidgetTypes().size()) {
        const TypeDef& t = WidgetTypes()[d.tileType];
        bool over = CanvasRect().Contains(x, y);
        if (over || !d.moved) {
          SearchResult r;
          r.kind = ResultKind::Widget;
          r.type = t.type;
          InsertWidgets(BuildWidgets(r, d.layout, over ? ToLayout(x, y) : FreeSpot()), t.name);
        }
      }
      d.tileType = -1;
      break;
    default: break;
  }
  InvalidateAll();
}

void DesignerHover(float x, float y) {
  std::wstring id;
  if (CanvasRect().Contains(x, y))
    if (Widget* w = WidgetAt(ToLayout(x, y))) id = w->id;
  if (id != d.hoverId) {
    d.hoverId = id;
    InvalidateAll();
  }
}

bool DesignerWheel(float x, float y, int delta) {
  if (const Hit* h = HitAt(x, y); h && h->id == ID_D_NUM && h->idx < (int)d.rows.size()) {
    Widget* w = Primary();
    if (!w) return true;
    const PropRow& pr = d.rows[h->idx];
    double v = 0, step = pr.def ? pr.def->step : 1;
    ParseDouble(w->Get(pr.key), &v);
    v += (delta > 0 ? 1 : -1) * step * (GetKeyState(VK_SHIFT) < 0 ? 10 : 1);
    if (pr.def && pr.def->max > pr.def->min) v = std::clamp(v, pr.def->min, pr.def->max);
    BeginChange();
    w->SetNum(pr.key, v);
    Commit();
    return true;
  }
  if (R(PX, PY, PW, PH).Contains(x, y)) {
    EndEdit(true);
    d.scroll[d.tab] -= delta / 120.f * 64;
    InvalidateAll();
    return true;
  }
  return false;
}

bool DesignerKey(WPARAM vk) {
  bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
  if (ctrl) {
    switch (vk) {
      case 'Z': RunAction(shift ? L"redo" : L"undo", false, 0); return true;
      case 'Y': RunAction(L"redo", false, 0); return true;
      case 'D': RunAction(L"duplicate", false, 0); return true;
      case 'C': RunAction(L"copy", false, 0); return true;
      case 'V': RunAction(L"paste", false, 0); return true;
      case 'X': RunAction(L"cut", false, 0); return true;
      case 'A': RunAction(L"select_all", false, 0); return true;
      case 'L': RunAction(L"lock", false, 0); return true;
      case 'H': RunAction(L"hide", false, 0); return true;
      case 'O': RunAction(L"open", false, 0); return true;
      case 'S':
        d.fileDirty = true;
        Save();
        ShowToast(L"Saved " + FileNameOf(d.path));
        return true;
    }
    return false;
  }
  float step = shift ? 10.f : 1.f;
  switch (vk) {
    case VK_DELETE:
    case VK_BACK: DeleteSel(); return true;
    case VK_ESCAPE:
      d.sel.clear();
      InvalidateAll();
      return true;
    case VK_LEFT: Nudge(-step, 0); return true;
    case VK_RIGHT: Nudge(step, 0); return true;
    case VK_UP: Nudge(0, -step); return true;
    case VK_DOWN: Nudge(0, step); return true;
    case VK_OEM_4: ZOrder(false); return true;
    case VK_OEM_6: ZOrder(true); return true;
    case 'G': RunAction(L"grid", false, 0); return true;
  }
  return false;
}

LPCWSTR DesignerCursor(float x, float y) {
  switch (d.drag) {
    case Drag::Move: return IDC_SIZEALL;
    case Drag::Scrub: return IDC_SIZEWE;
    case Drag::Marquee: return IDC_CROSS;
    case Drag::Tile: return IDC_HAND;
    default: break;
  }
  int h = d.drag == Drag::Resize ? d.handle : HandleAt(x, y);
  if (h >= 0) return (h == 0 || h == 4) ? IDC_SIZENWSE : (h == 2 || h == 6) ? IDC_SIZENESW : (h == 1 || h == 5) ? IDC_SIZENS : IDC_SIZEWE;
  if (const Hit* hh = HitAt(x, y)) {
    if (hh->id == ID_D_NUM) return IDC_SIZEWE;
    return IDC_HAND;
  }
  if (CanvasRect().Contains(x, y)) return WidgetAt(ToLayout(x, y)) ? IDC_SIZEALL : IDC_ARROW;
  return nullptr;
}

void DesignerClick(int id, int idx) {
  Widget* w = Primary();
  auto row = [&](int i) -> const PropRow* { return i >= 0 && i < (int)d.rows.size() ? &d.rows[i] : nullptr; };
  switch (id) {
    case ID_D_TAB:
      EndEdit(true);
      d.tab = std::clamp(idx, 0, 3);
      break;
    case ID_D_SEARCH:
    case ID_D_ADD_HINT: OpenPalette(SearchScope::All); break;
    case ID_D_TOOL: {
      static const wchar_t* acts[] = {L"undo", L"redo", L"duplicate", L"delete", L"front",
                                      L"back", L"grid", L"snap", L""};
      if (idx == 8) {
        d.mask = !d.mask;
        ShowToast(d.mask ? L"Round screen mask on" : L"Round screen mask off");
      } else if (idx >= 0 && idx < 8) {
        RunAction(acts[idx], false, 0);
      }
      break;
    }
    case ID_D_PRESET:
      if (idx >= 0 && idx < (int)Presets().size()) {
        SearchResult r;
        r.kind = ResultKind::Preset;
        r.id = Presets()[idx].id;
        InsertWidgets(BuildWidgets(r, d.layout, FreeSpot()), Presets()[idx].name);
      }
      break;
    case ID_D_TEMPLATE:
      if (idx >= 0 && idx < (int)Templates().size()) ApplyTemplate(Templates()[idx].id);
      break;
    case ID_D_LAYER_EYE:
    case ID_D_LAYER_LOCK:
      if (idx >= 0 && idx < (int)d.layout.widgets.size()) {
        Widget& lw = d.layout.widgets[idx];
        const wchar_t* key = id == ID_D_LAYER_EYE ? L"hidden" : L"locked";
        BeginChange();
        lw.SetBool(key, !lw.Bool(key, false));
        Commit();
      }
      break;
    case ID_D_SEL_ACTION:
      if (idx <= 7) Align(idx);
      else if (idx == 8) DuplicateSel();
      else if (idx == 9) DeleteSel();
      else if (idx == 10) ToggleFlag(L"locked");
      else if (idx == 11) ToggleFlag(L"hidden");
      break;
    case ID_D_TEXT:
    case ID_D_DATA_EDIT: BeginEdit(idx); break;
    case ID_D_COLOR:
      if (const PropRow* pr = row(idx / 16); pr && w) {
        int n = 0, i = idx % 16;
        const ARGB* pal = PaletteFor(pr->key, &n);
        ARGB c = 0;
        ParseColor(w->Get(pr->key), &c);
        if (i < n) c = pal[i];
        else if (i == n) {
          if ((c >> 24) == 0) c = 0xFFFFFFFF;
          if (!PickColor(&c)) break;
        } else c = 0;
        SetProp(pr->key, ColorToString(c));
      }
      break;
    case ID_D_BOOL:
      if (const PropRow* pr = row(idx); pr && w) {
        bool cur = w->Bool(pr->key, pr->def && pr->def->def == L"1");
        BeginChange();
        w->SetBool(pr->key, !cur);
        Commit();
      }
      break;
    case ID_D_CHOICE:
      if (const PropRow* pr = row(idx / 16); pr && w && pr->def) {
        auto opts = Split(pr->def->options);
        if (idx % 16 < (int)opts.size()) SetProp(pr->key, opts[idx % 16]);
      }
      break;
    case ID_D_DATA:
      if (const PropRow* pr = row(idx)) OpenPalette(SearchScope::Data, pr->key, PAL_SET);
      break;
    case ID_D_INSERT_DATA:
      if (const PropRow* pr = row(idx)) OpenPalette(SearchScope::Data, pr->key, PAL_INSERT);
      break;
    case ID_D_ICON:
      if (const PropRow* pr = row(idx)) OpenPalette(SearchScope::Icons, pr->key, PAL_SET);
      break;
    case ID_D_FONT:
      if (const PropRow* pr = row(idx); pr && w) {
        HMENU m = CreatePopupMenu();
        std::wstring cur = w->Get(pr->key);
        for (int i = 0; i < (int)std::size(kFonts); ++i)
          AppendMenuW(m, MF_STRING | (cur == kFonts[i] ? MF_CHECKED : 0), 1 + i, kFonts[i]);
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 100, L"Type another font name...");
        POINT pt{(LONG)pr->box.X, (LONG)(pr->box.Y + pr->box.Height)};
        ClientToScreen(g.hwnd, &pt);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, g.hwnd, nullptr);
        DestroyMenu(m);
        if (cmd >= 1 && cmd <= (int)std::size(kFonts)) SetProp(pr->key, kFonts[cmd - 1]);
        else if (cmd == 100) BeginEdit(idx);
      }
      break;
    case ID_D_FILE:
      if (const PropRow* pr = row(idx); pr && w) {
        std::wstring p;
        if (PickFile(kImageFilter, w->Get(pr->key), &p)) SetProp(pr->key, p);
      }
      break;
    case ID_D_FILE_CLEAR:
      if (const PropRow* pr = row(idx)) SetProp(pr->key, L"");
      break;
    case ID_D_BG_COLOR: {
      ARGB c = d.layout.background;
      if (idx < 8) c = kBgPalette[idx];
      else if (!PickColor(&c)) break;
      BeginChange();
      d.layout.background = c;
      Commit();
      break;
    }
    case ID_D_BG2: {
      ARGB c = d.layout.background2;
      if (idx < 8) c = kBg2Palette[idx];
      else if (idx == 8) {
        if ((c >> 24) == 0) c = 0xFF18212E;
        if (!PickColor(&c)) break;
      } else c = 0;
      BeginChange();
      d.layout.background2 = c;
      if ((c >> 24) && d.layout.backgroundStyle == L"solid") d.layout.backgroundStyle = L"radial";
      Commit();
      break;
    }
    case ID_D_BG_STYLE: {
      static const wchar_t* styles[] = {L"solid", L"radial", L"linear"};
      BeginChange();
      d.layout.backgroundStyle = styles[std::clamp(idx, 0, 2)];
      if (idx > 0 && (d.layout.background2 >> 24) == 0) d.layout.background2 = 0xFF18212E;
      Commit();
      break;
    }
    case ID_D_BG_IMG: RunAction(L"bg_image", false, 0); break;
    case ID_D_BG_IMG_CLEAR:
      BeginChange();
      d.layout.backgroundImage.clear();
      Commit();
      break;
    case ID_D_BG_FIT:
      BeginChange();
      d.layout.backgroundFit = std::clamp(idx, 0, 2);
      Commit();
      break;
    case ID_D_FILE_OPEN: RunAction(L"open", false, 0); break;
    case ID_D_FILE_SAVEAS: RunAction(L"save_as", false, 0); break;
    case ID_D_FILE_FOLDER: RunAction(L"folder", false, 0); break;
  }
  InvalidateAll();
}

void DesignerSlider(int id, float v, bool final) {
  if (id != ID_D_BG_DIM) return;
  BeginChange();
  d.layout.backgroundDim = (int)std::lround(v);
  d.canvasDirty = true;
  if (final) Commit();
  else Touched();
}

bool DesignerContextMenu(float x, float y) {
  if (!CanvasRect().Contains(x, y)) return false;
  EndEdit(true);
  PointF L = ToLayout(x, y);
  Widget* w = WidgetAt(L);
  if (w && !IsSel(w->id)) d.sel = {w->id};
  if (!w && !d.sel.empty()) d.sel.clear();
  InvalidateAll();
  bool has = !d.sel.empty();
  UINT dis = has ? 0 : MF_GRAYED;
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, MF_STRING, 1, L"Add something here...\tCtrl+K");
  AppendMenuW(m, MF_STRING | (Primary() && Primary()->Find(L"text") ? 0 : MF_GRAYED), 11, L"Edit text");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | dis, 2, L"Duplicate\tCtrl+D");
  AppendMenuW(m, MF_STRING | dis, 3, L"Copy\tCtrl+C");
  AppendMenuW(m, MF_STRING, 4, L"Paste\tCtrl+V");
  AppendMenuW(m, MF_STRING | dis, 5, L"Delete\tDel");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | dis, 6, L"Bring to front\t]");
  AppendMenuW(m, MF_STRING | dis, 7, L"Send to back\t[");
  AppendMenuW(m, MF_STRING | dis, 10, L"Center on the screen");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | dis, 8, L"Lock\tCtrl+L");
  AppendMenuW(m, MF_STRING | dis, 9, L"Hide\tCtrl+H");
  POINT pt{(LONG)x, (LONG)y};
  ClientToScreen(g.hwnd, &pt);
  int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g.hwnd, nullptr);
  DestroyMenu(m);
  switch (cmd) {
    case 1:
      d.hasAddAt = true;
      d.addAt = L;
      OpenPalette(SearchScope::All);
      break;
    case 2: RunAction(L"duplicate", false, 0); break;
    case 3: RunAction(L"copy", false, 0); break;
    case 4: RunAction(L"paste", false, 0); break;
    case 5: RunAction(L"delete", false, 0); break;
    case 6: RunAction(L"front", false, 0); break;
    case 7: RunAction(L"back", false, 0); break;
    case 8: RunAction(L"lock", false, 0); break;
    case 9: RunAction(L"hide", false, 0); break;
    case 10: RunAction(L"center", false, 0); break;
    case 11:
      d.tab = 1;
      d.wantEditKey = L"text";
      SetTimer(g.hwnd, TIMER_BEGIN, 10, nullptr);
      break;
  }
  InvalidateAll();
  return true;
}

void DesignerDrop(const std::wstring& path, float x, float y) {
  std::wstring ext = ToLower(path.substr(path.find_last_of(L'.') + 1));
  if (ext == L"ini") {
    DesignerOpenFile(path);
    return;
  }
  PointF at = CanvasRect().Contains(x, y) ? ToLayout(x, y) : FreeSpot();
  Widget w = MakeWidget(L"image", at.X, at.Y);
  w.Set(L"path", path);
  w.Set(L"fit", L"contain");
  Image img(path.c_str());
  if (img.GetLastStatus() == Ok && img.GetWidth() > 0 && img.GetHeight() > 0) {
    float iw = (float)img.GetWidth(), ih = (float)img.GetHeight();
    float sc = std::min(240.f / iw, 240.f / ih);
    w.SetBox(RectF(at.X - iw * sc / 2, at.Y - ih * sc / 2, iw * sc, ih * sc));
  }
  w.id = d.layout.NewId(L"image");
  InsertWidgets({w}, FileNameOf(path));
}
