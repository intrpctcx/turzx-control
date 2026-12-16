// Everything the Designer can add: widget types and their properties, data sources,
// icons, presets, templates and commands, plus the search / assist engine.
#pragma once
#include "layout.h"

// ---------------------------------------------------------------- widget types

enum class PropKind { Text, LongText, Number, Color, Bool, Choice, Data, Font, File, Icon };

struct PropDef {
  std::wstring key, label;
  PropKind kind = PropKind::Text;
  std::wstring def;
  double min = 0, max = 0, step = 1;
  std::wstring options;       // "a|b|c"
  std::wstring optionLabels;  // "A|B|C"
  std::wstring unit;
  std::wstring group;  // section title in the properties panel
};

struct TypeDef {
  std::wstring type, name, desc, icon /* glyph */, keywords;
  float w = 100, h = 100;  // default size
  bool bindable = false;   // shows a data value
  std::vector<PropDef> props;
};

const std::vector<TypeDef>& WidgetTypes();
const TypeDef* FindType(const std::wstring& type);
const std::vector<PropDef>& CommonProps();  // name, x, y, w, h, angle, opacity
Widget MakeWidget(const std::wstring& type, float cx = 240, float cy = 240);
void FillDefaults(Widget& w);         // adds every missing property with its default value
Layout LayoutFromTemplate(const std::wstring& id);  // empty layout if unknown

// ---------------------------------------------------------------- data sources

enum class DataKind { Percent, Temp, Number, Rate, Text, Time };

struct DataDef {
  std::wstring key;      // variable bound to gauges/graphs (numeric)
  std::wstring textKey;  // variable shown in texts
  std::wstring name, shortName, unit, keywords;
  DataKind kind = DataKind::Number;
  double min = 0, max = 100;
  std::wstring icon;  // icon name
  Gdiplus::ARGB color = 0xFF22D3EE;
};

const std::vector<DataDef>& DataSources();  // includes one entry per fixed disk
const DataDef* FindData(const std::wstring& key);
std::wstring DataText(const DataDef& d);  // "{gpu_temp}°C"
std::wstring DataLabelForValue(const std::wstring& value);  // "{gpu_temp}" -> "GPU temperature"

// ---------------------------------------------------------------- icons

struct IconDef {
  const wchar_t* name;
  const wchar_t* glyph;
  const wchar_t* keywords;
};
const std::vector<IconDef>& Icons();
std::wstring IconGlyph(const std::wstring& nameOrChar);

// ---------------------------------------------------------------- presets, templates, commands

struct PresetDef {
  const wchar_t *id, *name, *desc, *icon, *keywords;
  bool absolute;  // keep the coordinates as written (full-screen elements)
  const wchar_t* ini;
};
const std::vector<PresetDef>& Presets();

struct TemplateDef {
  const wchar_t *id, *name, *desc, *keywords, *ini;
};
const std::vector<TemplateDef>& Templates();
const TemplateDef* FindTemplate(const std::wstring& id);

struct ActionDef {
  const wchar_t *id, *name, *desc, *icon, *keywords, *shortcut;
  bool needsSelection, takesNumber;
};
const std::vector<ActionDef>& Actions();

// ---------------------------------------------------------------- search / assist

enum class ResultKind { Combo, Widget, Preset, Data, Icon, Action, Template };
enum class SearchScope { All, Data, Icons };

struct SearchResult {
  ResultKind kind = ResultKind::Widget;
  std::wstring title, subtitle, tag, shortcut;
  std::wstring icon;  // glyph
  double score = 0;
  std::vector<int> highlight;  // character positions of title to emphasize
  // payload
  std::wstring type, dataKey, iconName, id;
  bool hasColor = false;
  Gdiplus::ARGB color = 0;
  float size = 1.f;  // size multiplier ("big", "small"...)
  bool full = false;  // "full screen"
  int place = 0;      // PLACE_* flags
  bool hasNumber = false;
  double number = 0;
};

enum { PLACE_TOP = 1, PLACE_BOTTOM = 2, PLACE_LEFT = 4, PLACE_RIGHT = 8, PLACE_CENTER = 16 };

struct SearchContext {
  SearchScope scope = SearchScope::All;
  int selection = 0;  // number of selected widgets
};

std::vector<SearchResult> Search(const std::wstring& query, const SearchContext& ctx);
std::wstring GhostCompletion(const std::wstring& query, const std::vector<SearchResult>& results);
std::vector<std::wstring> AssistChips(const std::wstring& query, const SearchContext& ctx);

// Widgets to insert for a result (combo, widget, preset, icon). New ids are unique in `into`.
// `at` is the default center point (canvas coordinates).
std::vector<Widget> BuildWidgets(const SearchResult& r, const Layout& into, Gdiplus::PointF at);
