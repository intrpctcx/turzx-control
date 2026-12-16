#include "layout.h"

#include <cmath>

#include "ini.h"

namespace {

bool IEq(const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }

// Only free-text keys can hold several lines: they are stored with \n escapes.
bool IsTextKey(const std::wstring& k) { return IEq(k, L"text") || IEq(k, L"caption"); }

std::wstring Escape(const std::wstring& t) {
  std::wstring o;
  for (wchar_t c : t) {
    if (c == L'\\') o += L"\\\\";
    else if (c == L'\n') o += L"\\n";
    else if (c == L'\r') continue;
    else o += c;
  }
  return o;
}

std::wstring Unescape(const std::wstring& t) {
  std::wstring o;
  for (size_t i = 0; i < t.size(); ++i) {
    if (t[i] == L'\\' && i + 1 < t.size()) {
      if (t[i + 1] == L'n') {
        o += L"\r\n";
        ++i;
        continue;
      }
      if (t[i + 1] == L'\\') {
        o += L'\\';
        ++i;
        continue;
      }
    }
    o += t[i];
  }
  return o;
}

const wchar_t* FitName(int f) { return f == 1 ? L"contain" : f == 2 ? L"stretch" : L"cover"; }
int FitOf(const std::wstring& s) {
  std::wstring l = ToLower(Trim(s));
  return l == L"contain" ? 1 : l == L"stretch" ? 2 : 0;
}

// Converts files written by older versions (center/radius geometry, French names).
void Normalize(Widget& w) {
  static const std::pair<const wchar_t*, const wchar_t*> kAliases[] = {
      {L"texte", L"text"},  {L"circle", L"ellipse"}, {L"cercle", L"ellipse"}, {L"ligne", L"line"},
      {L"arc", L"gauge"},   {L"jauge", L"gauge"},    {L"barre", L"bar"},      {L"horloge", L"clock"},
      {L"graphe", L"graph"}, {L"rectangle", L"rect"}};
  std::wstring t = ToLower(Trim(w.type));
  for (auto& a : kAliases)
    if (t == a.first) t = a.second;
  w.type = t.empty() ? L"text" : t;
  if (w.Find(L"w")) return;

  if ((w.type == L"gauge" || w.type == L"ellipse" || w.type == L"clock") && w.Find(L"r")) {
    double cx = w.Num(L"cx", 240), cy = w.Num(L"cy", 240), r = w.Num(L"r", 100);
    w.SetBox(Gdiplus::RectF((float)(cx - r), (float)(cy - r), (float)(2 * r), (float)(2 * r)));
    w.Erase(L"cx");
    w.Erase(L"cy");
    w.Erase(L"r");
    if (w.type == L"gauge" && w.Find(L"width")) {
      w.Set(L"thickness", w.Get(L"width"));
      w.Erase(L"width");
    }
    return;
  }
  if (w.type == L"line" && w.Find(L"x1")) {
    double x1 = w.Num(L"x1", 0), y1 = w.Num(L"y1", 0), x2 = w.Num(L"x2", 100), y2 = w.Num(L"y2", 100);
    double dx = x2 - x1, dy = y2 - y1;
    std::wstring dir = std::fabs(dy) < 0.5 ? L"h" : std::fabs(dx) < 0.5 ? L"v" : (dx * dy > 0 ? L"d1" : L"d2");
    Gdiplus::RectF r((float)std::min(x1, x2), (float)std::min(y1, y2), (float)std::fabs(dx), (float)std::fabs(dy));
    if (dir == L"h") {
      r.Y -= 10;
      r.Height = 20;
    } else if (dir == L"v") {
      r.X -= 10;
      r.Width = 20;
    }
    w.SetBox(r);
    w.Set(L"dir", dir);
    for (auto k : {L"x1", L"y1", L"x2", L"y2"}) w.Erase(k);
    if (w.Find(L"width")) {
      w.Set(L"thickness", w.Get(L"width"));
      w.Erase(L"width");
    }
    return;
  }
  if (w.type == L"text" && w.Find(L"x")) {
    double size = w.Num(L"size", 24), x = w.Num(L"x", 240), y = w.Num(L"y", 240);
    double bw = 420, bh = size * 1.6;
    std::wstring al = ToLower(w.Get(L"align", L"center")), va = ToLower(w.Get(L"valign", L"middle"));
    double left = al == L"left" ? x : al == L"right" ? x - bw : x - bw / 2;
    double top = va == L"top" ? y : va == L"bottom" ? y - bh : y - bh / 2;
    w.SetBox(Gdiplus::RectF((float)left, (float)top, (float)bw, (float)bh));
    return;
  }
  if (w.type == L"graph") {
    if (w.Find(L"fill")) w.Set(L"style", w.Bool(L"fill", true) ? L"area" : L"line");
    if (w.Find(L"width")) {
      w.Set(L"thickness", w.Get(L"width"));
      w.Erase(L"width");
    }
  }
}

}  // namespace

std::wstring NumToString(double v) {
  if (std::isnan(v) || std::isinf(v)) return L"0";
  double r = std::round(v);
  if (std::fabs(v - r) < 1e-4) return FormatW(L"%lld", (long long)r);
  std::wstring s = FormatW(L"%.2f", v);
  while (!s.empty() && s.back() == L'0') s.pop_back();
  if (!s.empty() && s.back() == L'.') s.pop_back();
  return s;
}

// ---------------------------------------------------------------- Widget

const std::wstring* Widget::Find(const std::wstring& key) const {
  for (auto& kv : props)
    if (IEq(kv.first, key)) return &kv.second;
  return nullptr;
}

std::wstring Widget::Get(const std::wstring& key, const std::wstring& def) const {
  const std::wstring* v = Find(key);
  return v ? *v : def;
}

void Widget::Set(const std::wstring& key, const std::wstring& value) {
  for (auto& kv : props)
    if (IEq(kv.first, key)) {
      kv.second = value;
      return;
    }
  props.push_back({key, value});
}

void Widget::Erase(const std::wstring& key) {
  for (size_t i = 0; i < props.size(); ++i)
    if (IEq(props[i].first, key)) {
      props.erase(props.begin() + i);
      return;
    }
}

double Widget::Num(const std::wstring& key, double def) const {
  const std::wstring* v = Find(key);
  double d;
  if (v && ParseDouble(*v, &d) && !std::isnan(d)) return d;
  return def;
}

void Widget::SetNum(const std::wstring& key, double v) { Set(key, NumToString(v)); }

bool Widget::Bool(const std::wstring& key, bool def) const {
  const std::wstring* v = Find(key);
  if (!v) return def;
  std::wstring l = ToLower(Trim(*v));
  if (l.empty()) return def;
  return l == L"1" || l == L"true" || l == L"yes" || l == L"on";
}

void Widget::SetBool(const std::wstring& key, bool v) { Set(key, v ? L"1" : L"0"); }

Gdiplus::RectF Widget::Box() const {
  return Gdiplus::RectF((float)Num(L"x", 0), (float)Num(L"y", 0), (float)Num(L"w", 100), (float)Num(L"h", 100));
}

void Widget::SetBox(const Gdiplus::RectF& r) {
  SetNum(L"x", std::round(r.X));
  SetNum(L"y", std::round(r.Y));
  SetNum(L"w", std::max(1.0, (double)std::round(r.Width)));
  SetNum(L"h", std::max(1.0, (double)std::round(r.Height)));
}

// ---------------------------------------------------------------- Layout

void Layout::Parse(const std::wstring& text) {
  IniFile ini;
  ini.Parse(text);
  *this = Layout();
  if (const IniFile::Section* s = ini.FindSection(L"layout")) {
    width = std::clamp(ini.GetInt(L"layout", L"width", width), 16, 4096);
    height = std::clamp(ini.GetInt(L"layout", L"height", height), 16, 4096);
    ParseColor(ini.Get(L"layout", L"background"), &background);
    Gdiplus::ARGB c2;
    if (ParseColor(ini.Get(L"layout", L"background2"), &c2)) background2 = c2;
    std::wstring st = ToLower(Trim(ini.Get(L"layout", L"background_style", L"")));
    if (st == L"radial" || st == L"linear") backgroundStyle = st;
    else if ((background2 >> 24) != 0) backgroundStyle = L"radial";
    backgroundImage = Trim(ini.Get(L"layout", L"background_image"));
    backgroundFit = FitOf(ini.Get(L"layout", L"background_fit"));
    backgroundDim = std::clamp(ini.GetInt(L"layout", L"background_dim", 0), 0, 100);
    (void)s;
  }
  for (auto& sec : ini.sections) {
    if (sec.name.empty() || IEq(sec.name, L"layout")) continue;
    Widget w;
    w.id = sec.name;
    for (auto& kv : sec.items) {
      if (IEq(kv.first, L"type")) w.type = kv.second;
      else w.props.push_back({kv.first, IsTextKey(kv.first) ? Unescape(kv.second) : kv.second});
    }
    Normalize(w);
    if (IndexOf(w.id) >= 0) w.id = NewId(w.type);
    widgets.push_back(std::move(w));
  }
}

std::wstring Layout::ToString() const {
  std::wstring o = L"; TURZX Control layout - edit it in the Designer, or by hand.\r\n";
  o += L"; Coordinates are pixels on a " + std::to_wstring(width) + L"x" + std::to_wstring(height) +
       L" canvas; widgets are drawn top to bottom.\r\n\r\n";
  o += L"[layout]\r\n";
  o += L"width=" + std::to_wstring(width) + L"\r\n";
  o += L"height=" + std::to_wstring(height) + L"\r\n";
  o += L"background=" + ColorToString(background) + L"\r\n";
  if ((background2 >> 24) != 0) o += L"background2=" + ColorToString(background2) + L"\r\n";
  o += L"background_style=" + backgroundStyle + L"\r\n";
  if (!backgroundImage.empty()) {
    o += L"background_image=" + backgroundImage + L"\r\n";
    o += L"background_fit=" + std::wstring(FitName(backgroundFit)) + L"\r\n";
    o += L"background_dim=" + std::to_wstring(backgroundDim) + L"\r\n";
  }
  for (auto& w : widgets) {
    o += L"\r\n[" + w.id + L"]\r\n";
    o += L"type=" + w.type + L"\r\n";
    for (auto& kv : w.props) o += kv.first + L"=" + (IsTextKey(kv.first) ? Escape(kv.second) : kv.second) + L"\r\n";
  }
  return o;
}

bool Layout::LoadFile(const std::wstring& path) {
  std::wstring text;
  if (!ReadTextFile(path, &text)) return false;
  Parse(text);
  return true;
}

bool Layout::SaveFile(const std::wstring& path) const {
  CreateDirectoryW(DirOf(path).c_str(), nullptr);
  return WriteTextFileUtf8(path, ToString());
}

std::wstring Layout::NewId(const std::wstring& type, const std::vector<Widget>* extra) const {
  auto used = [&](const std::wstring& id) {
    if (IndexOf(id) >= 0) return true;
    if (extra)
      for (auto& w : *extra)
        if (IEq(w.id, id)) return true;
    return false;
  };
  for (int n = 1;; ++n) {
    std::wstring id = type + std::to_wstring(n);
    if (!used(id)) return id;
  }
}

int Layout::IndexOf(const std::wstring& id) const {
  for (size_t i = 0; i < widgets.size(); ++i)
    if (IEq(widgets[i].id, id)) return (int)i;
  return -1;
}
