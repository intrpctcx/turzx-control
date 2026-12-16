// Layout model: a background plus an ordered list of widgets (first = bottom).
// Stored as INI: a [layout] section, then one [id] section per widget.
#pragma once
#include <memory>

#include "common.h"

struct Widget {
  std::wstring id;    // unique name, also the INI section name
  std::wstring type;  // catalog type: text, gauge, graph...
  std::vector<std::pair<std::wstring, std::wstring>> props;

  const std::wstring* Find(const std::wstring& key) const;
  std::wstring Get(const std::wstring& key, const std::wstring& def = L"") const;
  void Set(const std::wstring& key, const std::wstring& value);
  void Erase(const std::wstring& key);
  double Num(const std::wstring& key, double def) const;  // literal numbers only (no {variables})
  void SetNum(const std::wstring& key, double v);
  bool Bool(const std::wstring& key, bool def) const;
  void SetBool(const std::wstring& key, bool v);

  Gdiplus::RectF Box() const;
  void SetBox(const Gdiplus::RectF& r);
  bool Hidden() const { return Bool(L"hidden", false); }
  bool Locked() const { return Bool(L"locked", false); }
};

struct Layout {
  int width = 480, height = 480;  // design size
  Gdiplus::ARGB background = 0xFF000000;
  Gdiplus::ARGB background2 = 0;            // second gradient color (alpha 0 = none)
  std::wstring backgroundStyle = L"solid";  // solid | radial | linear
  std::wstring backgroundImage;
  int backgroundFit = 0;  // 0 cover, 1 contain, 2 stretch
  int backgroundDim = 0;  // 0..100: darkens the background image
  std::vector<Widget> widgets;

  void Parse(const std::wstring& text);
  std::wstring ToString() const;
  bool LoadFile(const std::wstring& path);
  bool SaveFile(const std::wstring& path) const;

  std::wstring NewId(const std::wstring& type, const std::vector<Widget>* extra = nullptr) const;
  int IndexOf(const std::wstring& id) const;
};

std::wstring NumToString(double v);  // compact: "12", "12.5"
