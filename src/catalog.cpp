#include "catalog.h"

#include <cmath>
#include <map>
#include <set>

namespace {

// ---------------------------------------------------------------- property helpers

PropDef P(const wchar_t* key, const wchar_t* label, PropKind kind, const wchar_t* def, const wchar_t* group) {
  PropDef p;
  p.key = key;
  p.label = label;
  p.kind = kind;
  p.def = def;
  p.group = group;
  return p;
}
PropDef Num(const wchar_t* key, const wchar_t* label, const wchar_t* def, double mn, double mx, double step,
            const wchar_t* unit, const wchar_t* group) {
  PropDef p = P(key, label, PropKind::Number, def, group);
  p.min = mn;
  p.max = mx;
  p.step = step;
  p.unit = unit;
  return p;
}
PropDef Ch(const wchar_t* key, const wchar_t* label, const wchar_t* def, const wchar_t* opts, const wchar_t* labels,
           const wchar_t* group) {
  PropDef p = P(key, label, PropKind::Choice, def, group);
  p.options = opts;
  p.optionLabels = labels;
  return p;
}
PropDef Col(const wchar_t* key, const wchar_t* label, const wchar_t* def, const wchar_t* group) {
  return P(key, label, PropKind::Color, def, group);
}
PropDef Bo(const wchar_t* key, const wchar_t* label, const wchar_t* def, const wchar_t* group) {
  return P(key, label, PropKind::Bool, def, group);
}

// Shared groups of properties
std::vector<PropDef> ValueProps(const wchar_t* value, const wchar_t* mn, const wchar_t* mx) {
  return {P(L"value", L"Data", PropKind::Data, value, L"Data"),
          Num(L"min", L"Minimum", mn, -100000, 100000, 1, L"", L"Data"),
          Num(L"max", L"Maximum", mx, -100000, 100000, 1, L"", L"Data")};
}
std::vector<PropDef> LabelProps(const wchar_t* text, const wchar_t* caption) {
  return {P(L"text", L"Value text", PropKind::Text, text, L"Labels"),
          P(L"caption", L"Caption", PropKind::Text, caption, L"Labels"),
          P(L"font", L"Font", PropKind::Font, L"Bahnschrift", L"Labels"),
          Col(L"text_color", L"Value color", L"#FFFFFF", L"Labels"),
          Col(L"caption_color", L"Caption color", L"#8B95A5", L"Labels")};
}
void Append(std::vector<PropDef>& a, const std::vector<PropDef>& b) { a.insert(a.end(), b.begin(), b.end()); }

TypeDef T(const wchar_t* type, const wchar_t* name, const wchar_t* desc, const wchar_t* icon, const wchar_t* kw,
          float w, float h, bool bindable) {
  TypeDef t;
  t.type = type;
  t.name = name;
  t.desc = desc;
  t.icon = icon;
  t.keywords = kw;
  t.w = w;
  t.h = h;
  t.bindable = bindable;
  return t;
}

std::vector<TypeDef> BuildTypes() {
  std::vector<TypeDef> v;
  {
    TypeDef t = T(L"text", L"Text", L"Any text, with live data like {cpu} or {time}", L"\xE8D2",
                  L"text label title words message caption string writing type value number heading", 240, 60, true);
    t.props = {P(L"text", L"Text", PropKind::LongText, L"Hello", L"Text"),
               P(L"font", L"Font", PropKind::Font, L"Segoe UI", L"Text"),
               Num(L"size", L"Size (0 = fit box)", L"0", 0, 400, 1, L"px", L"Text"),
               Bo(L"bold", L"Bold", L"1", L"Text"),
               Bo(L"italic", L"Italic", L"0", L"Text"),
               Bo(L"uppercase", L"Uppercase", L"0", L"Text"),
               Col(L"color", L"Color", L"#FFFFFF", L"Text"),
               Ch(L"align", L"Align", L"center", L"left|center|right", L"Left|Center|Right", L"Text"),
               Ch(L"valign", L"Vertical", L"middle", L"top|middle|bottom", L"Top|Middle|Bottom", L"Text"),
               Bo(L"wrap", L"Wrap lines", L"1", L"Text"),
               Bo(L"shadow", L"Shadow", L"0", L"Effects"),
               Col(L"shadow_color", L"Shadow color", L"#B0000000", L"Effects")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"gauge", L"Ring gauge", L"Circular progress ring for a value", L"\xEC4A",
                  L"gauge ring arc radial donut progress circle meter round percent", 200, 200, true);
    t.props = ValueProps(L"{cpu}", L"0", L"100");
    Append(t.props, {Num(L"start", L"Start angle", L"135", -360, 360, 5, L"°", L"Ring"),
                     Num(L"sweep", L"Sweep", L"270", 10, 360, 5, L"°", L"Ring"),
                     Num(L"thickness", L"Thickness", L"14", 1, 120, 1, L"px", L"Ring"),
                     Col(L"color", L"Color", L"#22D3EE", L"Ring"),
                     Col(L"color2", L"Gradient to", L"#00000000", L"Ring"),
                     Col(L"track", L"Track", L"#1C2431", L"Ring"),
                     Ch(L"cap", L"Ends", L"round", L"round|flat", L"Round|Flat", L"Ring")});
    Append(t.props, LabelProps(L"{cpu}%", L"CPU"));
    v.push_back(t);
  }
  {
    TypeDef t = T(L"dial", L"Needle dial", L"Speedometer with ticks and a needle", L"\xE9D9",
                  L"dial needle speedometer meter analog tachometer gauge ticks", 220, 220, true);
    t.props = ValueProps(L"{gpu_temp}", L"20", L"100");
    Append(t.props, {Num(L"start", L"Start angle", L"135", -360, 360, 5, L"°", L"Dial"),
                     Num(L"sweep", L"Sweep", L"270", 10, 360, 5, L"°", L"Dial"),
                     Num(L"thickness", L"Arc thickness", L"8", 1, 60, 1, L"px", L"Dial"),
                     Col(L"color", L"Arc color", L"#A78BFA", L"Dial"),
                     Col(L"track", L"Track", L"#1C2431", L"Dial"),
                     Col(L"needle", L"Needle", L"#F97316", L"Dial"),
                     Num(L"ticks", L"Major ticks", L"8", 0, 40, 1, L"", L"Dial"),
                     Bo(L"labels", L"Tick numbers", L"1", L"Dial")});
    Append(t.props, LabelProps(L"{gpu_temp}°C", L"GPU TEMP"));
    v.push_back(t);
  }
  {
    TypeDef t = T(L"bar", L"Progress bar", L"Horizontal or vertical bar, smooth or segmented", L"\xE9E9",
                  L"bar progress level meter horizontal vertical segments led fill", 220, 18, true);
    t.props = ValueProps(L"{ram}", L"0", L"100");
    Append(t.props, {Ch(L"orientation", L"Direction", L"horizontal", L"horizontal|vertical", L"Horizontal|Vertical", L"Bar"),
                     Col(L"color", L"Color", L"#34D399", L"Bar"),
                     Col(L"color2", L"Gradient to", L"#00000000", L"Bar"),
                     Col(L"track", L"Track", L"#1C2431", L"Bar"),
                     Num(L"radius", L"Corner radius", L"9", 0, 200, 1, L"px", L"Bar"),
                     Num(L"segments", L"Segments (0 = smooth)", L"0", 0, 60, 1, L"", L"Bar"),
                     Num(L"gap", L"Segment gap", L"3", 0, 30, 1, L"px", L"Bar")});
    v.push_back(t);
  }
  {
    TypeDef t = T(L"graph", L"Graph", L"Live history of a value: line, area or bars", L"\xE9D2",
                  L"graph chart history plot line area sparkline trend timeline curve bars", 240, 80, true);
    t.props = ValueProps(L"{cpu}", L"0", L"100");
    Append(t.props, {Bo(L"autoscale", L"Auto scale", L"0", L"Data"),
                     Num(L"points", L"History (samples)", L"60", 5, 600, 5, L"", L"Data"),
                     Ch(L"style", L"Style", L"area", L"area|line|bars", L"Area|Line|Bars", L"Graph"),
                     Col(L"color", L"Color", L"#22D3EE", L"Graph"),
                     Num(L"thickness", L"Line width", L"2", 0.5, 20, 0.5, L"px", L"Graph"),
                     Bo(L"smooth", L"Smooth curve", L"1", L"Graph"),
                     Bo(L"grid", L"Grid lines", L"0", L"Graph"),
                     Col(L"grid_color", L"Grid color", L"#26FFFFFF", L"Graph")});
    v.push_back(t);
  }
  {
    TypeDef t = T(L"stat", L"Stat tile", L"Card with an icon, a caption, a value and a mini bar", L"\xE9F9",
                  L"stat tile card kpi metric info panel box value badge", 200, 96, true);
    t.props = ValueProps(L"{cpu}", L"0", L"100");
    Append(t.props, {P(L"icon", L"Icon", PropKind::Icon, L"cpu", L"Tile"),
                     P(L"caption", L"Caption", PropKind::Text, L"CPU", L"Tile"),
                     P(L"text", L"Value text", PropKind::Text, L"{cpu}%", L"Tile"),
                     P(L"font", L"Font", PropKind::Font, L"Bahnschrift", L"Tile"),
                     Col(L"color", L"Accent", L"#22D3EE", L"Tile"),
                     Col(L"background", L"Background", L"#CC151B26", L"Tile"),
                     Col(L"text_color", L"Value color", L"#FFFFFF", L"Tile"),
                     Col(L"caption_color", L"Caption color", L"#8B95A5", L"Tile"),
                     Num(L"radius", L"Corner radius", L"18", 0, 100, 1, L"px", L"Tile"),
                     Bo(L"show_bar", L"Mini bar", L"1", L"Tile")});
    v.push_back(t);
  }
  {
    TypeDef t = T(L"clock", L"Analog clock", L"Clock with hands, ticks and numbers", L"\xE823",
                  L"clock analog watch hands time hour minute second face", 300, 300, false);
    t.props = {Col(L"color", L"Hands & ticks", L"#F3F4F6", L"Clock"),
               Col(L"accent", L"Second hand", L"#F97316", L"Clock"),
               Col(L"face", L"Face", L"#00000000", L"Clock"),
               Bo(L"ticks", L"Ticks", L"1", L"Clock"),
               Bo(L"numbers", L"Numbers", L"0", L"Clock"),
               Bo(L"seconds", L"Second hand", L"1", L"Clock")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"image", L"Image / GIF", L"Picture, logo or animated GIF", L"\xE91B",
                  L"image picture photo gif animation logo wallpaper png jpg bitmap", 200, 200, false);
    t.props = {P(L"path", L"File", PropKind::File, L"", L"Image"),
               Ch(L"fit", L"Fit", L"cover", L"cover|contain|stretch", L"Fill|Fit|Stretch", L"Image"),
               Num(L"radius", L"Corner radius", L"0", 0, 400, 1, L"px", L"Image"),
               Bo(L"circle", L"Circle crop", L"0", L"Image"),
               Bo(L"grayscale", L"Black & white", L"0", L"Image")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"icon", L"Icon", L"One of 100+ symbols (heart, cpu, wifi...)", L"\xEB51",
                  L"icon symbol glyph emoji pictogram sign", 64, 64, false);
    t.props = {P(L"icon", L"Icon", PropKind::Icon, L"heart", L"Icon"),
               Col(L"color", L"Color", L"#FFFFFF", L"Icon"),
               Col(L"background", L"Circle behind", L"#00000000", L"Icon")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"rect", L"Rectangle", L"Box or card with rounded corners and gradient", L"\xEA3A",
                  L"rectangle rect box square card panel background frame shape", 200, 120, false);
    t.props = {Col(L"color", L"Fill", L"#1F2937", L"Fill"),
               Col(L"color2", L"Gradient to", L"#00000000", L"Fill"),
               Num(L"gradient_angle", L"Gradient angle", L"90", 0, 360, 15, L"°", L"Fill"),
               Num(L"radius", L"Corner radius", L"16", 0, 400, 1, L"px", L"Shape"),
               Col(L"border", L"Border", L"#33FFFFFF", L"Shape"),
               Num(L"border_width", L"Border width", L"0", 0, 60, 1, L"px", L"Shape")};
    t.icon = L"\xE922";
    v.push_back(t);
  }
  {
    TypeDef t = T(L"ellipse", L"Circle / ellipse", L"Circle, ring or dot", L"\xEA3A",
                  L"circle ellipse dot round oval ring disc shape", 120, 120, false);
    t.props = {Col(L"color", L"Fill", L"#22D3EE", L"Fill"),
               Col(L"color2", L"Gradient to", L"#00000000", L"Fill"),
               Num(L"gradient_angle", L"Gradient angle", L"90", 0, 360, 15, L"°", L"Fill"),
               Col(L"border", L"Border", L"#FFFFFF", L"Shape"),
               Num(L"border_width", L"Border width", L"0", 0, 60, 1, L"px", L"Shape")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"shape", L"Polygon / star", L"Triangle, hexagon, star...", L"\xE734",
                  L"shape polygon triangle star hexagon pentagon diamond octagon", 120, 120, false);
    t.props = {Num(L"sides", L"Points", L"5", 3, 16, 1, L"", L"Shape"),
               Bo(L"star", L"Star", L"1", L"Shape"),
               Num(L"inner", L"Inner radius", L"50", 10, 95, 1, L"%", L"Shape"),
               Col(L"color", L"Fill", L"#FBBF24", L"Fill"),
               Col(L"color2", L"Gradient to", L"#00000000", L"Fill"),
               Col(L"border", L"Border", L"#FFFFFF", L"Fill"),
               Num(L"border_width", L"Border width", L"0", 0, 40, 1, L"px", L"Fill")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"line", L"Line", L"Divider, horizontal, vertical or diagonal", L"\xE738",
                  L"line divider separator rule stroke underline", 200, 20, false);
    t.props = {Ch(L"dir", L"Direction", L"h", L"h|v|d1|d2", L"—|\x2502|\x2572|\x2571", L"Line"),
               Col(L"color", L"Color", L"#FFFFFF", L"Line"),
               Num(L"thickness", L"Thickness", L"3", 0.5, 60, 0.5, L"px", L"Line"),
               Ch(L"dash", L"Style", L"solid", L"solid|dash|dot", L"Solid|Dash|Dot", L"Line"),
               Ch(L"cap", L"Ends", L"round", L"round|flat", L"Round|Flat", L"Line")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"calendar", L"Calendar", L"This month, today highlighted", L"\xE787",
                  L"calendar month date days agenda week schedule", 260, 220, false);
    t.props = {Col(L"color", L"Days", L"#E5E7EB", L"Calendar"),
               Col(L"accent", L"Today", L"#22D3EE", L"Calendar"),
               Col(L"muted", L"Weekdays", L"#6B7280", L"Calendar"),
               Bo(L"header", L"Month title", L"1", L"Calendar"),
               Bo(L"monday_first", L"Week starts Monday", L"1", L"Calendar")};
    v.push_back(t);
  }
  {
    TypeDef t = T(L"cores", L"CPU cores", L"One bar per CPU thread, live", L"\xE950",
                  L"cores threads per-core processor bars cpu load multi", 240, 90, false);
    t.props = {Col(L"color", L"Color", L"#22D3EE", L"Bars"),
               Col(L"color2", L"Gradient to", L"#A78BFA", L"Bars"),
               Col(L"track", L"Track", L"#1C2431", L"Bars"),
               Num(L"gap", L"Gap", L"3", 0, 20, 1, L"px", L"Bars"),
               Num(L"radius", L"Corner radius", L"3", 0, 20, 1, L"px", L"Bars")};
    v.push_back(t);
  }
  return v;
}

// ---------------------------------------------------------------- data sources

std::vector<DataDef> BuildData() {
  std::vector<DataDef> v;
  auto add = [&](const wchar_t* key, const wchar_t* textKey, const wchar_t* name, const wchar_t* shortName,
                 const wchar_t* unit, const wchar_t* kw, DataKind kind, double mn, double mx, const wchar_t* icon,
                 Gdiplus::ARGB color) {
    DataDef d;
    d.key = key;
    d.textKey = textKey ? textKey : key;
    d.name = name;
    d.shortName = shortName;
    d.unit = unit;
    d.keywords = kw;
    d.kind = kind;
    d.min = mn;
    d.max = mx;
    d.icon = icon;
    d.color = color;
    v.push_back(d);
  };
  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof(ms);
  double ramGB = GlobalMemoryStatusEx(&ms) ? std::ceil(ms.ullTotalPhys / 1073741824.0) : 32;

  using K = DataKind;
  add(L"cpu", nullptr, L"CPU usage", L"CPU", L"%", L"cpu processor load usage utilization percent", K::Percent, 0, 100,
      L"cpu", 0xFF22D3EE);
  add(L"gpu", nullptr, L"GPU usage", L"GPU", L"%", L"gpu graphics card video load usage utilization nvidia radeon",
      K::Percent, 0, 100, L"gamepad", 0xFFA78BFA);
  add(L"ram", nullptr, L"RAM usage", L"RAM", L"%", L"ram memory mem usage percent", K::Percent, 0, 100, L"memory",
      0xFF34D399);
  add(L"gpu_temp", nullptr, L"GPU temperature", L"GPU temp", L"°C",
      L"gpu graphics card temperature temp heat hot thermal celsius degrees", K::Temp, 20, 100, L"thermometer",
      0xFFF97316);
  add(L"net_down_mbit", L"net_down", L"Download speed", L"Download", L"Mbit/s",
      L"network net internet download downstream receive rx bandwidth speed ethernet wifi", K::Rate, 0, 100,
      L"download", 0xFFFBBF24);
  add(L"net_up_mbit", L"net_up", L"Upload speed", L"Upload", L"Mbit/s",
      L"network net internet upload upstream send tx bandwidth speed ethernet wifi", K::Rate, 0, 50, L"upload",
      0xFFF472B6);
  add(L"cpu_ghz", nullptr, L"CPU clock speed", L"CPU clock", L"GHz", L"cpu processor clock frequency speed ghz mhz",
      K::Number, 0, 6, L"speed", 0xFF22D3EE);
  add(L"acpi_temp", nullptr, L"System temperature (ACPI)", L"System temp", L"°C",
      L"system motherboard acpi temperature temp heat thermal", K::Temp, 20, 100, L"thermometer", 0xFFF97316);
  add(L"ram_used", nullptr, L"RAM used", L"RAM used", L"GB", L"ram memory used gigabytes gb", K::Number, 0, ramGB,
      L"memory", 0xFF34D399);
  add(L"ram_free", nullptr, L"RAM free", L"RAM free", L"GB", L"ram memory free available gigabytes gb", K::Number, 0,
      ramGB, L"memory", 0xFF34D399);
  add(L"gpu_mem", nullptr, L"GPU memory usage", L"VRAM", L"%", L"gpu vram video graphics memory usage", K::Percent, 0,
      100, L"memory", 0xFFA78BFA);
  add(L"gpu_mem_used", nullptr, L"GPU memory used", L"VRAM used", L"GB", L"gpu vram video graphics memory used gb",
      K::Number, 0, 24, L"memory", 0xFFA78BFA);
  add(L"gpu_power", nullptr, L"GPU power draw", L"GPU power", L"W", L"gpu power watts consumption energy draw",
      K::Number, 0, 350, L"lightning", 0xFFFBBF24);
  add(L"gpu_fan", nullptr, L"GPU fan speed", L"GPU fan", L"%", L"gpu fan cooling speed", K::Percent, 0, 100,
      L"refresh", 0xFF60A5FA);
  add(L"gpu_clock", nullptr, L"GPU clock speed", L"GPU clock", L"MHz", L"gpu clock frequency core speed mhz",
      K::Number, 0, 3200, L"speed", 0xFFA78BFA);
  add(L"disk_read_mb", L"disk_read", L"Disk read speed", L"Disk read", L"MB/s",
      L"disk drive storage read io ssd hdd activity", K::Rate, 0, 500, L"disk", 0xFF60A5FA);
  add(L"disk_write_mb", L"disk_write", L"Disk write speed", L"Disk write", L"MB/s",
      L"disk drive storage write io ssd hdd activity", K::Rate, 0, 500, L"disk", 0xFF60A5FA);
  DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if (!(mask & (1u << i))) continue;
    wchar_t root[4] = {(wchar_t)(L'A' + i), L':', L'\\', 0};
    if (GetDriveTypeW(root) != DRIVE_FIXED) continue;
    ULARGE_INTEGER fu, tot, fa;
    double totalGB = GetDiskFreeSpaceExW(root, &fu, &tot, &fa) ? tot.QuadPart / 1073741824.0 : 1000;
    wchar_t lo = (wchar_t)(L'a' + i), up = (wchar_t)(L'A' + i);
    std::wstring k = std::wstring(L"disk_") + lo;
    std::wstring kw = L"disk drive storage space ssd hdd usage used full ";
    kw += lo;
    add(k.c_str(), nullptr, FormatW(L"Disk %c: usage", up).c_str(), FormatW(L"Disk %c:", up).c_str(), L"%", kw.c_str(),
        K::Percent, 0, 100, L"disk", 0xFF60A5FA);
    std::wstring kf = k + L"_free";
    std::wstring kwf = L"disk drive storage free space available left ";
    kwf += lo;
    add(kf.c_str(), nullptr, FormatW(L"Disk %c: free space", up).c_str(), FormatW(L"%c: free", up).c_str(), L"GB",
        kwf.c_str(), K::Number, 0, std::ceil(totalGB), L"disk", 0xFF60A5FA);
  }
  add(L"battery", nullptr, L"Battery level", L"Battery", L"%", L"battery charge power laptop level", K::Percent, 0, 100,
      L"battery_full", 0xFF34D399);
  add(L"processes", nullptr, L"Running processes", L"Processes", L"", L"processes tasks programs running count apps",
      K::Number, 0, 500, L"list", 0xFF9CA3AF);
  add(L"uptime_h", L"uptime", L"Uptime", L"Uptime", L"h", L"uptime running since boot hours on", K::Number, 0, 240,
      L"stopwatch", 0xFF9CA3AF);
  add(L"second", nullptr, L"Seconds", L"Seconds", L"", L"seconds second tick", K::Number, 0, 60, L"stopwatch",
      0xFF22D3EE);
  add(L"time", nullptr, L"Time", L"Time", L"", L"time clock hour now current digital", K::Time, 0, 0, L"clock",
      0xFFFFFFFF);
  add(L"time_s", nullptr, L"Time with seconds", L"Time", L"", L"time seconds clock digital precise", K::Time, 0, 0,
      L"clock", 0xFFFFFFFF);
  add(L"time12", nullptr, L"Time (12-hour, AM/PM)", L"Time", L"", L"time 12h am pm clock us", K::Time, 0, 0, L"clock",
      0xFFFFFFFF);
  add(L"date_long", nullptr, L"Date (long)", L"Date", L"", L"date long today weekday month day", K::Time, 0, 0,
      L"calendar", 0xFFFFFFFF);
  add(L"date", nullptr, L"Date (short)", L"Date", L"", L"date short today numeric", K::Time, 0, 0, L"calendar",
      0xFFFFFFFF);
  add(L"weekday", nullptr, L"Day of the week", L"Day", L"", L"day weekday monday name today", K::Time, 0, 0,
      L"calendar", 0xFFFFFFFF);
  add(L"month_name", nullptr, L"Month name", L"Month", L"", L"month name", K::Time, 0, 0, L"calendar", 0xFFFFFFFF);
  add(L"year", nullptr, L"Year", L"Year", L"", L"year", K::Time, 0, 0, L"calendar", 0xFFFFFFFF);
  add(L"hostname", nullptr, L"Computer name", L"PC", L"", L"hostname computer pc machine name host", K::Text, 0, 0,
      L"monitor", 0xFFFFFFFF);
  add(L"user", nullptr, L"User name", L"User", L"", L"user account login name person", K::Text, 0, 0, L"person",
      0xFFFFFFFF);
  add(L"cpu_name", nullptr, L"CPU model", L"CPU", L"", L"cpu processor model name intel amd ryzen core", K::Text, 0,
      0, L"cpu", 0xFFFFFFFF);
  add(L"gpu_name", nullptr, L"GPU model", L"GPU", L"", L"gpu graphics card model name nvidia geforce radeon", K::Text,
      0, 0, L"gamepad", 0xFFFFFFFF);
  return v;
}

// ---------------------------------------------------------------- icons

const std::vector<IconDef> kIcons = {
    {L"heart", L"\xEB51", L"love like favorite"},
    {L"heart_filled", L"\xEB52", L"love like favorite solid"},
    {L"star", L"\xE734", L"favorite rating"},
    {L"star_filled", L"\xE735", L"favorite rating solid"},
    {L"cpu", L"\xE950", L"processor chip"},
    {L"memory", L"\xE964", L"ram stick"},
    {L"gamepad", L"\xE7FC", L"game controller gpu gaming play"},
    {L"thermometer", L"\xE9CA", L"temperature heat temp"},
    {L"fire", L"\xECAD", L"flame hot heat burn"},
    {L"lightning", L"\xE945", L"power bolt energy electric watt"},
    {L"disk", L"\xEDA2", L"drive storage hdd ssd"},
    {L"monitor", L"\xE7F4", L"screen display pc desktop"},
    {L"laptop", L"\xE7F8", L"notebook computer"},
    {L"network", L"\xE968", L"ethernet lan wired pc"},
    {L"globe", L"\xE774", L"internet web world earth"},
    {L"earth", L"\xE909", L"world planet globe"},
    {L"wifi", L"\xE701", L"wireless network signal"},
    {L"bluetooth", L"\xE702", L"wireless"},
    {L"antenna", L"\xEC05", L"tower signal radio cellular"},
    {L"download", L"\xE896", L"arrow down receive"},
    {L"upload", L"\xE898", L"arrow up send"},
    {L"swap", L"\xE8AB", L"arrows exchange transfer"},
    {L"sort", L"\xE8CB", L"arrows up down traffic"},
    {L"speed", L"\xEC4A", L"speedometer gauge fast performance"},
    {L"pulse", L"\xE9D9", L"activity heartbeat monitor diagnostic"},
    {L"heartbeat", L"\xE95E", L"health pulse heart rate"},
    {L"chart", L"\xE9D2", L"graph area statistics"},
    {L"pie", L"\xEB05", L"chart pie statistics"},
    {L"report", L"\xE9F9", L"chart document statistics"},
    {L"clock", L"\xE823", L"time watch hour"},
    {L"stopwatch", L"\xE916", L"timer time chrono"},
    {L"history", L"\xE81C", L"time recent past"},
    {L"calendar", L"\xE787", L"date month day"},
    {L"sun", L"\xE706", L"brightness day weather sunny light"},
    {L"moon", L"\xE708", L"night sleep dark"},
    {L"cloud", L"\xE753", L"weather sky"},
    {L"leaf", L"\xE8BE", L"nature eco plant"},
    {L"bulb", L"\xEA80", L"idea light lamp"},
    {L"music", L"\xE8D6", L"song audio notes"},
    {L"note", L"\xEC4F", L"music single"},
    {L"play", L"\xE768", L"start media"},
    {L"pause", L"\xE769", L"media"},
    {L"stop", L"\xE71A", L"media square"},
    {L"volume", L"\xE767", L"sound speaker audio"},
    {L"mute", L"\xE74F", L"sound off silent"},
    {L"microphone", L"\xE720", L"mic voice record"},
    {L"camera", L"\xE722", L"photo picture"},
    {L"video", L"\xE714", L"camera film movie"},
    {L"image", L"\xE91B", L"picture photo"},
    {L"home", L"\xE80F", L"house"},
    {L"home_filled", L"\xEA8A", L"house solid"},
    {L"settings", L"\xE713", L"gear cog options"},
    {L"gears", L"\xE9F5", L"cogs settings processing"},
    {L"wrench", L"\xE90F", L"tool repair fix"},
    {L"sliders", L"\xE9E9", L"equalizer controls settings"},
    {L"power", L"\xE7E8", L"on off shutdown"},
    {L"refresh", L"\xE72C", L"reload update sync fan"},
    {L"battery", L"\xE83F", L"power charge low"},
    {L"battery_full", L"\xEBAA", L"power charge full"},
    {L"lock", L"\xE72E", L"secure private locked"},
    {L"unlock", L"\xE785", L"open unlocked"},
    {L"key", L"\xE8D7", L"password access"},
    {L"fingerprint", L"\xE928", L"security biometric"},
    {L"eye", L"\xE890", L"view visible see watch"},
    {L"person", L"\xE77B", L"user contact profile account"},
    {L"mail", L"\xE715", L"email envelope message"},
    {L"chat", L"\xE90A", L"message bubble talk"},
    {L"phone", L"\xE717", L"call telephone"},
    {L"location", L"\xE707", L"map pin place gps"},
    {L"airplane", L"\xEB4C", L"flight plane travel"},
    {L"flag", L"\xE7C1", L"mark report"},
    {L"pin", L"\xE718", L"pushpin attach"},
    {L"tag", L"\xE8EC", L"label price"},
    {L"smile", L"\xE76E", L"emoji happy face"},
    {L"laugh", L"\xE899", L"emoji funny face"},
    {L"robot", L"\xE99A", L"bot ai machine"},
    {L"bug", L"\xEBE8", L"debug insect error"},
    {L"cube", L"\xF158", L"box 3d package"},
    {L"box", L"\xE7B8", L"archive package storage"},
    {L"puzzle", L"\xEA86", L"plugin extension piece"},
    {L"sparkle", L"\xF4A5", L"magic shine new"},
    {L"sparkles", L"\xE794", L"magic shine stars"},
    {L"library", L"\xE8F1", L"books"},
    {L"layers", L"\xE81E", L"stack"},
    {L"grid", L"\xF0E2", L"apps tiles"},
    {L"list", L"\xE8FD", L"bullets items menu"},
    {L"checklist", L"\xE9D5", L"todo tasks list"},
    {L"check", L"\xE73E", L"ok done tick"},
    {L"check_circle", L"\xE930", L"ok done success"},
    {L"close", L"\xE711", L"x cancel cross"},
    {L"plus", L"\xE710", L"add new"},
    {L"minus", L"\xE738", L"remove subtract"},
    {L"info", L"\xE946", L"information about"},
    {L"help", L"\xE9CE", L"question support"},
    {L"warning", L"\xE7BA", L"alert caution danger"},
    {L"radar", L"\xEB44", L"scan signal"},
    {L"record", L"\xE81D", L"dot target"},
    {L"circle", L"\xEA3A", L"ring round"},
    {L"dot", L"\xEA3B", L"circle filled round"},
    {L"nodes", L"\xF22C", L"network graph connections"},
    {L"copy", L"\xE8C8", L"duplicate"},
    {L"news", L"\xE8A1", L"article feed"},
};

// ---------------------------------------------------------------- presets

const std::vector<PresetDef> kPresets = {
    {L"digital_clock", L"Digital clock", L"Big HH:MM time", L"\xE823", L"clock time digital hour big", false,
     L"[t]\ntype=text\nx=90\ny=185\nw=300\nh=110\ntext={time}\nfont=Bahnschrift\nsize=96\nbold=0\n"},
    {L"clock_seconds", L"Clock with seconds", L"HH:MM:SS", L"\xE916", L"clock time seconds digital", false,
     L"[t]\ntype=text\nx=80\ny=200\nw=320\nh=80\ntext={time_s}\nfont=Bahnschrift\nsize=64\nbold=0\n"},
    {L"date_block", L"Day and date", L"Weekday in color, full date below", L"\xE787", L"date day weekday today", false,
     L"[d1]\ntype=text\nx=110\ny=0\nw=260\nh=36\ntext={weekday}\nsize=26\nbold=1\nuppercase=1\ncolor=#22D3EE\n"
     L"[d2]\ntype=text\nx=110\ny=36\nw=260\nh=30\ntext={month_name} {day_num}, {year}\nsize=20\nbold=0\ncolor=#9CA3AF\n"},
    {L"triple_rings", L"CPU / GPU / RAM rings", L"Three rings around the edge of the screen", L"\xEC4A",
     L"rings gauges cpu gpu ram dashboard edge border", true,
     L"[r1]\ntype=gauge\nx=12\ny=12\nw=456\nh=456\nvalue={cpu}\nthickness=12\ncolor=#22D3EE\ntrack=#142029\ntext=\ncaption=\n"
     L"[r2]\ntype=gauge\nx=34\ny=34\nw=412\nh=412\nvalue={gpu}\nthickness=12\ncolor=#A78BFA\ntrack=#1A1730\ntext=\ncaption=\n"
     L"[r3]\ntype=gauge\nx=56\ny=56\nw=368\nh=368\nvalue={ram}\nthickness=12\ncolor=#34D399\ntrack=#11251E\ntext=\ncaption=\n"},
    {L"seconds_ring", L"Seconds ring", L"A ring that fills every minute", L"\xE916", L"seconds ring minute progress edge",
     true,
     L"[s]\ntype=gauge\nx=10\ny=10\nw=460\nh=460\nvalue={second}\nmin=0\nmax=60\nstart=-90\nsweep=360\nthickness=6\n"
     L"color=#22D3EE\ntrack=#111827\ntext=\ncaption=\n"},
    {L"stats_row", L"CPU / GPU / RAM tiles", L"Three stat tiles in a row", L"\xE9F9", L"stats tiles cards cpu gpu ram row",
     false,
     L"[a]\ntype=stat\nx=0\ny=0\nw=128\nh=84\nicon=cpu\ncaption=CPU\ntext={cpu}%\nvalue={cpu}\ncolor=#22D3EE\nradius=14\n"
     L"[b]\ntype=stat\nx=136\ny=0\nw=128\nh=84\nicon=gamepad\ncaption=GPU\ntext={gpu_temp}°C\nvalue={gpu}\ncolor=#A78BFA\nradius=14\n"
     L"[c]\ntype=stat\nx=272\ny=0\nw=128\nh=84\nicon=memory\ncaption=RAM\ntext={ram}%\nvalue={ram}\ncolor=#34D399\nradius=14\n"},
    {L"net_pair", L"Network down / up", L"Arrows with live download and upload speed", L"\xE8AB",
     L"network internet download upload speed arrows", false,
     L"[i1]\ntype=icon\nx=0\ny=4\nw=28\nh=28\nicon=download\ncolor=#FBBF24\n"
     L"[t1]\ntype=text\nx=34\ny=0\nw=120\nh=36\ntext={net_down}\nsize=20\nbold=0\nalign=left\n"
     L"[i2]\ntype=icon\nx=164\ny=4\nw=28\nh=28\nicon=upload\ncolor=#F472B6\n"
     L"[t2]\ntype=text\nx=198\ny=0\nw=120\nh=36\ntext={net_up}\nsize=20\nbold=0\nalign=left\n"},
    {L"cpu_graph", L"CPU history", L"Caption, value and an area graph", L"\xE9D2", L"cpu graph history chart", false,
     L"[c]\ntype=text\nx=0\ny=0\nw=120\nh=26\ntext=CPU\nsize=16\ncolor=#8B95A5\nalign=left\n"
     L"[v]\ntype=text\nx=140\ny=0\nw=120\nh=26\ntext={cpu}%\nfont=Bahnschrift\nsize=20\nalign=right\ncolor=#22D3EE\n"
     L"[g]\ntype=graph\nx=0\ny=30\nw=260\nh=70\nvalue={cpu}\ncolor=#22D3EE\n"},
    {L"core_bars", L"Per-core CPU", L"Caption and one bar per thread", L"\xE950", L"cores threads cpu bars per-core",
     false,
     L"[c]\ntype=text\nx=0\ny=0\nw=240\nh=24\ntext=CPU {cpu}%  ·  {cpu_ghz} GHz\nsize=15\nbold=0\ncolor=#8B95A5\n"
     L"[b]\ntype=cores\nx=0\ny=28\nw=240\nh=80\n"},
    {L"disk_bar", L"Disk usage bar", L"Drive letter, bar and free space", L"\xEDA2", L"disk drive storage space bar ssd",
     false,
     L"[c]\ntype=text\nx=0\ny=0\nw=120\nh=24\ntext=Disk C:\nsize=15\ncolor=#8B95A5\nalign=left\n"
     L"[f]\ntype=text\nx=120\ny=0\nw=120\nh=24\ntext={disk_c_free:0} GB free\nsize=15\nbold=0\ncolor=#8B95A5\nalign=right\n"
     L"[b]\ntype=bar\nx=0\ny=28\nw=240\nh=14\nvalue={disk_c}\ncolor=#60A5FA\nradius=7\n"},
    {L"host_uptime", L"PC name and uptime", L"Hostname with uptime below", L"\xE7F4", L"hostname computer name uptime pc",
     false,
     L"[h]\ntype=text\nx=0\ny=0\nw=260\nh=32\ntext={hostname}\nsize=22\nbold=1\n"
     L"[u]\ntype=text\nx=0\ny=32\nw=260\nh=26\ntext=up {uptime}\nsize=16\nbold=0\ncolor=#8B95A5\n"},
    {L"gpu_dial", L"GPU temperature dial", L"Needle dial with GPU temperature", L"\xE9D9", L"gpu temperature dial needle",
     false, L"[d]\ntype=dial\nx=0\ny=0\nw=240\nh=240\nvalue={gpu_temp}\n"},
    {L"bg_gradient", L"Background gradient", L"Full-screen gradient, locked at the bottom", L"\xE790",
     L"background gradient fill color wallpaper", true,
     L"[bg]\ntype=rect\nname=Background\nx=0\ny=0\nw=480\nh=480\nradius=0\ncolor=#0F172A\ncolor2=#312E81\n"
     L"gradient_angle=135\nlocked=1\n"},
    {L"border_ring", L"Screen border ring", L"Thin colored ring along the round edge", L"\xEA3A",
     L"border ring edge frame outline circle", true,
     L"[ring]\ntype=ellipse\nx=6\ny=6\nw=468\nh=468\ncolor=#00000000\nborder=#22D3EE\nborder_width=4\n"},
    {L"weekday_big", L"Big weekday", L"Weekday name in large letters", L"\xE787", L"weekday day name big", false,
     L"[w]\ntype=text\nx=60\ny=200\nw=360\nh=80\ntext={weekday}\nsize=64\nbold=1\nuppercase=1\n"},
};

// ---------------------------------------------------------------- templates

const std::vector<TemplateDef> kTemplates = {
    {L"system", L"System monitor", L"Rings for CPU, GPU and RAM, time, date and network",
     L"system monitor dashboard default stats",
     L"[layout]\nbackground=#05070A\nbackground2=#18212E\nbackground_style=radial\n"
     L"[ring_cpu]\ntype=gauge\nx=12\ny=12\nw=456\nh=456\nvalue={cpu}\nthickness=12\ncolor=#22D3EE\ntrack=#142029\ntext=\ncaption=\n"
     L"[ring_gpu]\ntype=gauge\nx=34\ny=34\nw=412\nh=412\nvalue={gpu}\nthickness=12\ncolor=#A78BFA\ntrack=#1A1730\ntext=\ncaption=\n"
     L"[ring_ram]\ntype=gauge\nx=56\ny=56\nw=368\nh=368\nvalue={ram}\nthickness=12\ncolor=#34D399\ntrack=#11251E\ntext=\ncaption=\n"
     L"[time]\ntype=text\nx=90\ny=112\nw=300\nh=110\ntext={time}\nfont=Bahnschrift\nsize=96\nbold=0\n"
     L"[date]\ntype=text\nx=90\ny=218\nw=300\nh=34\ntext={date_long}\nsize=21\nbold=0\ncolor=#8B95A5\n"
     L"[cpu_val]\ntype=text\nx=100\ny=262\nw=92\nh=46\ntext={cpu}%\nfont=Bahnschrift\nsize=34\nbold=0\ncolor=#22D3EE\n"
     L"[cpu_lbl]\ntype=text\nx=100\ny=306\nw=92\nh=20\ntext=CPU\nsize=13\nbold=0\ncolor=#8B95A5\n"
     L"[gpu_val]\ntype=text\nx=194\ny=262\nw=92\nh=46\ntext={gpu}%\nfont=Bahnschrift\nsize=34\nbold=0\ncolor=#A78BFA\n"
     L"[gpu_lbl]\ntype=text\nx=184\ny=306\nw=112\nh=20\ntext=GPU · {gpu_temp}°C\nsize=13\nbold=0\ncolor=#8B95A5\n"
     L"[ram_val]\ntype=text\nx=288\ny=262\nw=92\nh=46\ntext={ram}%\nfont=Bahnschrift\nsize=34\nbold=0\ncolor=#34D399\n"
     L"[ram_lbl]\ntype=text\nx=278\ny=306\nw=112\nh=20\ntext=RAM · {ram_used} GB\nsize=13\nbold=0\ncolor=#8B95A5\n"
     L"[net]\ntype=text\nx=110\ny=340\nw=260\nh=28\ntext=↓ {net_down}    ↑ {net_up}\nsize=17\nbold=0\ncolor=#C7CED9\n"},
    {L"bigclock", L"Big clock", L"Huge time with a seconds ring", L"clock time big minimal seconds",
     L"[layout]\nbackground=#000000\nbackground2=#0E1A2B\nbackground_style=radial\n"
     L"[seconds]\ntype=gauge\nx=14\ny=14\nw=452\nh=452\nvalue={second}\nmin=0\nmax=60\nstart=-90\nsweep=360\nthickness=6\n"
     L"color=#22D3EE\ntrack=#101826\ntext=\ncaption=\n"
     L"[weekday]\ntype=text\nx=90\ny=126\nw=300\nh=40\ntext={weekday}\nsize=24\nbold=1\nuppercase=1\ncolor=#22D3EE\n"
     L"[time]\ntype=text\nx=30\ny=165\nw=420\nh=150\ntext={time}\nfont=Bahnschrift\nsize=132\nbold=0\n"
     L"[date]\ntype=text\nx=90\ny=314\nw=300\nh=36\ntext={month_name} {day_num}, {year}\nsize=22\nbold=0\ncolor=#9CA3AF\n"},
    {L"tiles", L"Stat tiles", L"Time plus four live tiles: CPU, GPU, RAM, network", L"tiles cards stats grid kpi",
     L"[layout]\nbackground=#06080C\nbackground2=#172033\nbackground_style=linear\n"
     L"[time]\ntype=text\nx=130\ny=52\nw=220\nh=66\ntext={time}\nfont=Bahnschrift\nsize=54\nbold=0\n"
     L"[t_cpu]\ntype=stat\nx=58\ny=128\nw=176\nh=100\nicon=cpu\ncaption=CPU\ntext={cpu}%\nvalue={cpu}\ncolor=#22D3EE\n"
     L"[t_gpu]\ntype=stat\nx=246\ny=128\nw=176\nh=100\nicon=gamepad\ncaption=GPU\ntext={gpu_temp}°C\nvalue={gpu}\ncolor=#A78BFA\n"
     L"[t_ram]\ntype=stat\nx=58\ny=240\nw=176\nh=100\nicon=memory\ncaption=RAM\ntext={ram}%\nvalue={ram}\ncolor=#34D399\n"
     L"[t_net]\ntype=stat\nx=246\ny=240\nw=176\nh=100\nicon=download\ncaption=DOWNLOAD\ntext={net_down}\n"
     L"value={net_down_mbit}\nmax=100\ncolor=#FBBF24\n"
     L"[date]\ntype=text\nx=110\ny=352\nw=260\nh=30\ntext={date_long}\nsize=18\nbold=0\ncolor=#8B95A5\n"},
    {L"gpu", L"GPU focus", L"Needle dial for GPU temperature, load bar, power and fan",
     L"gpu graphics gaming temperature dial nvidia",
     L"[layout]\nbackground=#07060D\nbackground2=#1E1338\nbackground_style=radial\n"
     L"[dial]\ntype=dial\nx=60\ny=48\nw=360\nh=360\nvalue={gpu_temp}\nmin=20\nmax=100\ncolor=#A78BFA\nneedle=#F97316\n"
     L"text={gpu_temp}°C\ncaption=GPU TEMP\n"
     L"[load]\ntype=bar\nx=130\ny=372\nw=220\nh=10\nvalue={gpu}\ncolor=#A78BFA\ncolor2=#F472B6\nradius=5\n"
     L"[load_lbl]\ntype=text\nx=110\ny=388\nw=260\nh=24\ntext=Load {gpu}%  ·  {gpu_power:0} W  ·  Fan {gpu_fan}%\nsize=14\n"
     L"bold=0\ncolor=#9CA3AF\n"},
    {L"analog", L"Analog clock", L"Classic watch face with numbers and date", L"analog clock watch face classic",
     L"[layout]\nbackground=#0B0F14\nbackground2=#1F2937\nbackground_style=radial\n"
     L"[rim]\ntype=ellipse\nx=16\ny=16\nw=448\nh=448\ncolor=#00000000\nborder=#334155\nborder_width=3\n"
     L"[date]\ntype=text\nx=262\ny=226\nw=84\nh=28\ntext={weekday_short} {day_num}\nsize=15\nbold=1\nuppercase=1\n"
     L"color=#F97316\n"
     L"[clock]\ntype=clock\nx=36\ny=36\nw=408\nh=408\ncolor=#E5E7EB\naccent=#F97316\nnumbers=1\n"},
    {L"minimal", L"Minimal", L"Just the time, a line and the day", L"minimal simple clean time",
     L"[layout]\nbackground=#000000\n"
     L"[time]\ntype=text\nx=40\ny=160\nw=400\nh=124\ntext={time}\nfont=Segoe UI Light\nsize=112\nbold=0\n"
     L"[line]\ntype=line\nx=200\ny=284\nw=80\nh=12\ncolor=#22D3EE\nthickness=3\n"
     L"[day]\ntype=text\nx=90\ny=300\nw=300\nh=36\ntext={weekday}\nsize=20\nbold=0\ncolor=#9CA3AF\n"},
    {L"calendar", L"Calendar", L"Month calendar with the time on top", L"calendar month date agenda",
     L"[layout]\nbackground=#05070A\nbackground2=#13202C\nbackground_style=radial\n"
     L"[time]\ntype=text\nx=130\ny=56\nw=220\nh=64\ntext={time}\nfont=Bahnschrift\nsize=52\nbold=0\n"
     L"[cal]\ntype=calendar\nx=90\ny=128\nw=300\nh=250\n"},
    {L"blank", L"Blank", L"Empty black screen", L"blank empty new clear nothing", L"[layout]\nbackground=#000000\n"},
};

// ---------------------------------------------------------------- commands

const std::vector<ActionDef> kActions = {
    {L"undo", L"Undo", L"Revert the last change", L"\xE7A7", L"undo back revert", L"Ctrl+Z", false, false},
    {L"redo", L"Redo", L"Apply the change again", L"\xE7A6", L"redo again", L"Ctrl+Y", false, false},
    {L"delete", L"Delete selection", L"Remove the selected widgets", L"\xE74D", L"delete remove erase trash", L"Del",
     true, false},
    {L"duplicate", L"Duplicate selection", L"Copy the selected widgets", L"\xE8C8", L"duplicate copy clone",
     L"Ctrl+D", true, false},
    {L"front", L"Bring to front", L"Draw the selection above everything", L"\xE8CB",
     L"front top raise forward order z layer", L"]", true, false},
    {L"back", L"Send to back", L"Draw the selection below everything", L"\xE8CB",
     L"back bottom lower backward order z layer", L"[", true, false},
    {L"center", L"Center on screen", L"Move the selection to the middle", L"\xE8E3", L"center middle align screen", L"",
     true, false},
    {L"center_h", L"Center horizontally", L"Align the selection on the vertical axis", L"\xE8E3",
     L"center horizontal align middle", L"", true, false},
    {L"center_v", L"Center vertically", L"Align the selection on the horizontal axis", L"\xE8E3",
     L"center vertical align middle", L"", true, false},
    {L"lock", L"Lock / unlock", L"Locked widgets can't be moved by mistake", L"\xE72E", L"lock unlock freeze pin",
     L"Ctrl+L", true, false},
    {L"hide", L"Hide / show", L"Hidden widgets are not drawn", L"\xE890", L"hide show visible invisible", L"Ctrl+H",
     true, false},
    {L"select_all", L"Select all", L"Select every widget", L"\xE8B3", L"select all everything", L"Ctrl+A", false,
     false},
    {L"grid", L"Toggle grid", L"Show a dot grid on the canvas", L"\xF0E2", L"grid dots guides", L"G", false, false},
    {L"snap", L"Toggle snapping", L"Snap to grid, center and other widgets", L"\xE7C2", L"snap magnet align guides",
     L"S", false, false},
    {L"clear", L"Clear layout", L"Remove every widget (undo is available)", L"\xE74D", L"clear empty reset new blank",
     L"", false, false},
    {L"open", L"Open layout file…", L"Load a .ini layout", L"\xE8E5", L"open load import file", L"Ctrl+O", false,
     false},
    {L"save_as", L"Save layout as…", L"Write the layout to a new file", L"\xE74E", L"save export file copy",
     L"Ctrl+S", false, false},
    {L"folder", L"Open layouts folder", L"Show the layout files in Explorer", L"\xE838", L"folder explorer files", L"",
     false, false},
    {L"bg_color", L"Background settings", L"Color, gradient or picture behind everything", L"\xE790",
     L"background color gradient wallpaper fill", L"", false, false},
    {L"bg_image", L"Set background picture…", L"Use a photo as the background", L"\xE91B",
     L"background image picture photo wallpaper", L"", false, false},
    {L"mode_dash", L"Show the dashboard", L"Switch the screen to the built-in dashboard", L"\xEC4A",
     L"mode switch dashboard show screen", L"", false, false},
    {L"mode_image", L"Show an image", L"Switch the screen to Image mode", L"\xE91B", L"mode switch image show screen",
     L"", false, false},
    {L"mode_text", L"Show a text", L"Switch the screen to Text mode", L"\xE8D2", L"mode switch text show screen", L"",
     false, false},
    {L"brightness", L"Set brightness", L"Screen backlight level", L"\xE706",
     L"brightness bright dim light backlight luminosity", L"", false, true},
    {L"rotate", L"Rotate screen", L"0, 90, 180 or 270 degrees", L"\xE7AD",
     L"rotate rotation orientation upside down flip turn", L"", false, true},
    {L"fps", L"Set refresh rate", L"Frames per second for live content", L"\xE9D9",
     L"fps refresh rate frames speed smooth update", L"", false, true},
    {L"screen_off", L"Turn screen off / on", L"Backlight off or back on", L"\xE7E8", L"off on sleep dark black screen",
     L"", false, false},
    {L"reconnect", L"Reconnect the screen", L"Retry the USB connection", L"\xE72C", L"reconnect usb connect retry",
     L"", false, false},
    {L"shortcuts", L"Keyboard shortcuts", L"Everything you can do from the keyboard", L"\xE765",
     L"help shortcuts keys keyboard hotkeys", L"?", false, false},
};

// ---------------------------------------------------------------- matching

const std::set<std::wstring>& StopWords() {
  static const std::set<std::wstring> s = {L"a",    L"an",   L"the",  L"add",  L"with",   L"of",    L"for",
                                           L"show", L"new",  L"insert", L"put", L"me",   L"my",    L"and",
                                           L"to",   L"in",   L"on",   L"at",   L"create", L"make",  L"some",
                                           L"please", L"display", L"place", L"i",  L"want", L"need",  L"widget"};
  return s;
}

const std::map<std::wstring, Gdiplus::ARGB>& ColorWords() {
  static const std::map<std::wstring, Gdiplus::ARGB> m = {
      {L"red", 0xFFEF4444},    {L"orange", 0xFFF97316}, {L"amber", 0xFFFBBF24}, {L"yellow", 0xFFFACC15},
      {L"gold", 0xFFEAB308},   {L"lime", 0xFFA3E635},   {L"green", 0xFF34D399}, {L"teal", 0xFF14B8A6},
      {L"cyan", 0xFF22D3EE},   {L"aqua", 0xFF22D3EE},   {L"blue", 0xFF3B82F6},  {L"indigo", 0xFF6366F1},
      {L"purple", 0xFFA78BFA}, {L"violet", 0xFF8B5CF6}, {L"pink", 0xFFF472B6},  {L"magenta", 0xFFE879F9},
      {L"white", 0xFFFFFFFF},  {L"gray", 0xFF9CA3AF},   {L"grey", 0xFF9CA3AF},  {L"black", 0xFF000000}};
  return m;
}

const std::map<std::wstring, float>& SizeWords() {
  static const std::map<std::wstring, float> m = {
      {L"tiny", 0.5f},  {L"small", 0.7f}, {L"smaller", 0.8f}, {L"medium", 1.f},  {L"normal", 1.f},
      {L"big", 1.35f},  {L"bigger", 1.35f}, {L"large", 1.35f}, {L"larger", 1.35f}, {L"huge", 1.7f},
      {L"giant", 1.7f}, {L"enormous", 1.7f}};
  return m;
}

const std::map<std::wstring, int>& PlaceWords() {
  static const std::map<std::wstring, int> m = {{L"top", PLACE_TOP},       {L"upper", PLACE_TOP},
                                                {L"bottom", PLACE_BOTTOM}, {L"lower", PLACE_BOTTOM},
                                                {L"left", PLACE_LEFT},     {L"right", PLACE_RIGHT},
                                                {L"center", PLACE_CENTER}, {L"centre", PLACE_CENTER},
                                                {L"middle", PLACE_CENTER}};
  return m;
}

std::vector<std::wstring> SplitWords(const std::wstring& s) {
  std::vector<std::wstring> out;
  std::wstring cur;
  std::wstring l = ToLower(s);
  for (wchar_t c : l) {
    if (iswalnum(c) || c == L'°' || c == L'%' || c == L'.') {
      cur += c;
    } else {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  // trailing dots ("3." ...) are noise
  for (auto& w : out)
    while (!w.empty() && w.back() == L'.') w.pop_back();
  out.erase(std::remove_if(out.begin(), out.end(), [](const std::wstring& w) { return w.empty(); }), out.end());
  return out;
}

// true if a and b differ by at most one edit (insert, delete, substitute or swap of neighbours)
bool Near(const std::wstring& a, const std::wstring& b) {
  if (a == b) return true;
  size_t la = a.size(), lb = b.size();
  if (la > lb + 1 || lb > la + 1) return false;
  if (la == lb) {
    size_t i = 0;
    while (i < la && a[i] == b[i]) ++i;
    if (i == la) return true;
    if (a.compare(i + 1, std::wstring::npos, b, i + 1, std::wstring::npos) == 0) return true;  // substitution
    if (i + 1 < la && a[i] == b[i + 1] && a[i + 1] == b[i] &&
        a.compare(i + 2, std::wstring::npos, b, i + 2, std::wstring::npos) == 0)
      return true;  // swap
    return false;
  }
  const std::wstring& s = la < lb ? a : b;
  const std::wstring& l = la < lb ? b : a;
  size_t i = 0;
  while (i < s.size() && s[i] == l[i]) ++i;
  return s.compare(i, std::wstring::npos, l, i + 1, std::wstring::npos) == 0;
}

double WordScore(const std::wstring& tok, const std::wstring& w) {
  if (tok.empty() || w.empty()) return 0;
  if (w == tok) return 100;
  if (w.size() > tok.size() && w.compare(0, tok.size(), tok) == 0)
    return tok.size() >= 2 ? 70 + 22.0 * tok.size() / w.size() : 38;
  if (tok.size() >= 3 && w.find(tok) != std::wstring::npos) return 50;
  if (tok.size() >= 4 && w.size() >= 3 && Near(tok, w)) return 62;
  if (tok.size() >= 4 && w.size() > tok.size() && Near(tok, w.substr(0, tok.size()))) return 48;
  return 0;
}

struct Words {
  std::vector<std::wstring> name, kw;
};

double TokenScore(const std::wstring& tok, const Words& w) {
  double best = 0;
  for (auto& x : w.name) best = std::max(best, WordScore(tok, x));
  for (auto& x : w.kw) best = std::max(best, 0.85 * WordScore(tok, x));
  return best;
}

// Score of an item for all tokens; uncovered tokens cost points.
double ItemScore(const std::vector<std::wstring>& toks, const Words& w, int* covered = nullptr,
                 std::vector<double>* per = nullptr) {
  double total = 0;
  int cov = 0;
  for (auto& t : toks) {
    double s = TokenScore(t, w);
    if (per) per->push_back(s);
    if (s > 0) {
      total += s;
      ++cov;
    } else {
      total -= 35;
    }
  }
  if (covered) *covered = cov;
  return total;
}

std::vector<int> Highlight(const std::wstring& title, const std::vector<std::wstring>& toks) {
  std::vector<int> out;
  std::wstring l = ToLower(title);
  // word starts
  for (auto& t : toks) {
    if (t.size() < 1) continue;
    size_t pos = 0;
    bool found = false;
    while (!found && (pos = l.find(t.substr(0, std::min<size_t>(t.size(), l.size())), pos)) != std::wstring::npos) {
      bool start = pos == 0 || !iswalnum(l[pos - 1]);
      if (start || t.size() >= 3) {
        for (size_t i = 0; i < t.size() && pos + i < l.size(); ++i) out.push_back((int)(pos + i));
        found = true;
      }
      ++pos;
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

struct Query {
  std::vector<std::wstring> all;      // every meaningful token
  std::vector<std::wstring> content;  // minus colors, sizes, positions, numbers
  bool hasColor = false;
  Gdiplus::ARGB color = 0;
  std::wstring colorWord, sizeWord, placeWords;
  float size = 1.f;
  bool full = false;
  int place = 0;
  bool hasNumber = false;
  double number = 0;
  bool wantsIcon = false, wantsTemplate = false;
};

Query ParseQuery(const std::wstring& q) {
  Query r;
  for (auto& t : SplitWords(q)) {
    if (StopWords().count(t)) continue;
    if (iswdigit(t[0]) || (t[0] == L'-' && t.size() > 1)) {
      double v;
      if (ParseDouble(t, &v)) {
        r.hasNumber = true;
        r.number = v;
        continue;
      }
    }
    r.all.push_back(t);
    if (auto c = ColorWords().find(t); c != ColorWords().end()) {
      r.hasColor = true;
      r.color = c->second;
      r.colorWord = t;
      continue;
    }
    if (auto s = SizeWords().find(t); s != SizeWords().end()) {
      r.size = s->second;
      r.sizeWord = t;
      continue;
    }
    if (t == L"full" || t == L"fullscreen" || t == L"whole") {
      r.full = true;
      continue;
    }
    if (auto p = PlaceWords().find(t); p != PlaceWords().end()) {
      r.place |= p->second;
      r.placeWords += (r.placeWords.empty() ? L"" : L" ") + t;
      continue;
    }
    if (t == L"icon" || t == L"icons" || t == L"symbol" || t == L"glyph" || t == L"emoji") r.wantsIcon = true;
    if (t == L"template" || t == L"templates" || t == L"theme" || t == L"themes") r.wantsTemplate = true;
    r.content.push_back(t);
  }
  return r;
}

const std::vector<std::pair<const TypeDef*, Words>>& TypeWords() {
  static std::vector<std::pair<const TypeDef*, Words>> v;
  if (v.empty())
    for (auto& t : WidgetTypes()) v.push_back({&t, {SplitWords(t.name), SplitWords(t.keywords + L" " + t.type)}});
  return v;
}

const std::vector<std::pair<const DataDef*, Words>>& DataWords() {
  static std::vector<std::pair<const DataDef*, Words>> v;
  if (v.empty())
    for (auto& d : DataSources()) v.push_back({&d, {SplitWords(d.name), SplitWords(d.keywords + L" " + d.key)}});
  return v;
}

double DataPrior(const std::wstring& key) {
  static const std::map<std::wstring, double> m = {{L"cpu", 8},           {L"gpu", 6},  {L"ram", 6},
                                                   {L"gpu_temp", 6},      {L"time", 6}, {L"net_down_mbit", 4},
                                                   {L"date_long", 4},     {L"disk_c", 3}};
  auto it = m.find(key);
  return it == m.end() ? 0 : it->second;
}

std::vector<std::wstring> RecommendedTypes(DataKind k) {
  switch (k) {
    case DataKind::Percent: return {L"gauge", L"stat", L"bar", L"graph", L"dial", L"text"};
    case DataKind::Temp: return {L"stat", L"dial", L"gauge", L"text", L"graph"};
    case DataKind::Rate: return {L"text", L"graph", L"stat", L"gauge"};
    case DataKind::Number: return {L"text", L"gauge", L"stat", L"graph", L"bar"};
    default: return {L"text", L"stat"};
  }
}

bool TypeAccepts(const TypeDef& t, const DataDef& d) {
  if (!t.bindable) return false;
  if (d.kind == DataKind::Text || d.kind == DataKind::Time) return t.type == L"text" || t.type == L"stat";
  return true;
}

std::wstring ModifiersText(const Query& q) {
  std::vector<std::wstring> parts;
  if (q.hasColor) parts.push_back(q.colorWord);
  if (!q.sizeWord.empty()) parts.push_back(q.sizeWord);
  if (q.full) parts.push_back(L"full screen");
  if (!q.placeWords.empty()) parts.push_back(q.placeWords);
  std::wstring s;
  for (auto& p : parts) s += (s.empty() ? L"" : L", ") + p;
  return s;
}

void ApplyModifiers(SearchResult& r, const Query& q) {
  r.hasColor = q.hasColor;
  r.color = q.color;
  r.size = q.size;
  r.full = q.full;
  r.place = q.place;
  r.hasNumber = q.hasNumber;
  r.number = q.number;
}

SearchResult ComboResult(const TypeDef& t, const DataDef& d, const Query& q, double score) {
  SearchResult r;
  r.kind = ResultKind::Combo;
  r.title = t.name + L" · " + d.name;
  std::wstring range =
      (d.kind == DataKind::Text || d.kind == DataKind::Time) ? L"" : L" · " + NumToString(d.min) + L"–" + NumToString(d.max) + L" " + d.unit;
  r.subtitle = L"Shows " + DataText(d) + range;
  std::wstring mods = ModifiersText(q);
  if (!mods.empty()) r.subtitle += L" · " + mods;
  r.tag = L"Suggested";
  r.icon = t.icon;
  r.type = t.type;
  r.dataKey = d.key;
  r.score = score;
  r.highlight = Highlight(r.title, q.content);
  ApplyModifiers(r, q);
  return r;
}

}  // namespace

// ---------------------------------------------------------------- public catalog API

const std::vector<TypeDef>& WidgetTypes() {
  static const std::vector<TypeDef> v = BuildTypes();
  return v;
}

const TypeDef* FindType(const std::wstring& type) {
  for (auto& t : WidgetTypes())
    if (_wcsicmp(t.type.c_str(), type.c_str()) == 0) return &t;
  return nullptr;
}

const std::vector<PropDef>& CommonProps() {
  static const std::vector<PropDef> v = {
      P(L"name", L"Layer name", PropKind::Text, L"", L"Layout"),
      Num(L"x", L"X", L"0", -2000, 2000, 1, L"px", L"Layout"),
      Num(L"y", L"Y", L"0", -2000, 2000, 1, L"px", L"Layout"),
      Num(L"w", L"Width", L"100", 1, 4000, 1, L"px", L"Layout"),
      Num(L"h", L"Height", L"100", 1, 4000, 1, L"px", L"Layout"),
      Num(L"angle", L"Rotation", L"0", -360, 360, 1, L"°", L"Layout"),
      Num(L"opacity", L"Opacity", L"100", 0, 100, 1, L"%", L"Layout"),
  };
  return v;
}

void FillDefaults(Widget& w) {
  const TypeDef* t = FindType(w.type);
  if (!t) return;
  for (auto& p : t->props)
    if (!w.Find(p.key)) w.Set(p.key, p.def);
  if (!w.Find(L"w")) w.SetNum(L"w", t->w);
  if (!w.Find(L"h")) w.SetNum(L"h", t->h);
  if (!w.Find(L"x")) w.SetNum(L"x", 240 - t->w / 2);
  if (!w.Find(L"y")) w.SetNum(L"y", 240 - t->h / 2);
}

Widget MakeWidget(const std::wstring& type, float cx, float cy) {
  Widget w;
  w.type = type;
  const TypeDef* t = FindType(type);
  float bw = t ? t->w : 100, bh = t ? t->h : 100;
  w.SetBox(Gdiplus::RectF(cx - bw / 2, cy - bh / 2, bw, bh));
  if (t)
    for (auto& p : t->props) w.Set(p.key, p.def);
  return w;
}

Layout LayoutFromTemplate(const std::wstring& id) {
  Layout l;
  if (const TemplateDef* t = FindTemplate(id)) {
    l.Parse(t->ini);
    for (auto& w : l.widgets) FillDefaults(w);
  }
  return l;
}

const std::vector<DataDef>& DataSources() {
  static const std::vector<DataDef> v = BuildData();
  return v;
}

const DataDef* FindData(const std::wstring& key) {
  for (auto& d : DataSources())
    if (d.key == key || d.textKey == key) return &d;
  return nullptr;
}

std::wstring DataText(const DataDef& d) {
  if (d.textKey != d.key) return L"{" + d.textKey + L"}";
  switch (d.kind) {
    case DataKind::Percent: return L"{" + d.key + L"}%";
    case DataKind::Temp: return L"{" + d.key + L"}°C";
    case DataKind::Number: return d.unit.empty() ? L"{" + d.key + L"}" : L"{" + d.key + L"} " + d.unit;
    default: return L"{" + d.key + L"}";
  }
}

std::wstring DataLabelForValue(const std::wstring& value) {
  std::wstring v = Trim(value);
  if (v.size() > 2 && v.front() == L'{' && v.back() == L'}') {
    std::wstring key = v.substr(1, v.size() - 2);
    size_t c = key.find(L':');
    if (c != std::wstring::npos && key.compare(0, 5, L"file:") != 0) key = key.substr(0, c);
    if (const DataDef* d = FindData(ToLower(key))) return d->name;
  }
  return v.empty() ? L"(none)" : v;
}

const std::vector<IconDef>& Icons() { return kIcons; }

std::wstring IconGlyph(const std::wstring& nameOrChar) {
  std::wstring n = ToLower(Trim(nameOrChar));
  for (auto& i : kIcons)
    if (n == i.name) return i.glyph;
  if (nameOrChar.size() >= 1 && nameOrChar.size() <= 2 && !iswalnum(nameOrChar[0])) return nameOrChar;
  return L"\xEB51";
}

const std::vector<PresetDef>& Presets() { return kPresets; }
const std::vector<TemplateDef>& Templates() { return kTemplates; }
const TemplateDef* FindTemplate(const std::wstring& id) {
  for (auto& t : kTemplates)
    if (id == t.id) return &t;
  return nullptr;
}
const std::vector<ActionDef>& Actions() { return kActions; }

// ---------------------------------------------------------------- search

std::vector<SearchResult> Search(const std::wstring& query, const SearchContext& ctx) {
  std::vector<SearchResult> out;
  Query q = ParseQuery(query);

  // --- data picker ---
  if (ctx.scope == SearchScope::Data) {
    for (auto& [d, w] : DataWords()) {
      int cov = 0;
      double s = q.all.empty() ? 50 - (double)out.size() * 0.01 : ItemScore(q.all, w, &cov);
      if (!q.all.empty() && cov == 0) continue;
      SearchResult r;
      r.kind = ResultKind::Data;
      r.title = d->name;
      r.subtitle = L"{" + d->key + L"}" + (d->textKey != d->key ? L"  ·  text: {" + d->textKey + L"}" : L"") +
                   (d->unit.empty() ? L"" : L"  ·  " + d->unit);
      r.tag = d->kind == DataKind::Percent ? L"%" : d->kind == DataKind::Temp ? L"°C" : d->kind == DataKind::Rate ? L"Speed" : d->kind == DataKind::Number ? L"Number" : L"Text";
      r.icon = IconGlyph(d->icon);
      r.dataKey = d->key;
      r.score = s + DataPrior(d->key) * 0.5;
      r.highlight = Highlight(r.title, q.all);
      out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score > b.score; });
    return out;
  }

  // --- icon picker ---
  if (ctx.scope == SearchScope::Icons) {
    std::vector<std::wstring> toks = q.content;
    toks.erase(std::remove_if(toks.begin(), toks.end(),
                              [](auto& t) { return t == L"icon" || t == L"icons" || t == L"symbol" || t == L"glyph"; }),
               toks.end());
    for (size_t i = 0; i < kIcons.size(); ++i) {
      Words w{SplitWords(kIcons[i].name), SplitWords(kIcons[i].keywords)};
      int cov = 0;
      double s = toks.empty() ? 100 - (double)i * 0.01 : ItemScore(toks, w, &cov);
      if (!toks.empty() && cov == 0) continue;
      SearchResult r;
      r.kind = ResultKind::Icon;
      r.title = kIcons[i].name;
      r.subtitle = kIcons[i].keywords;
      r.tag = L"Icon";
      r.icon = kIcons[i].glyph;
      r.iconName = kIcons[i].name;
      r.score = s;
      r.highlight = Highlight(r.title, toks);
      out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score > b.score; });
    return out;
  }

  // --- empty query: a curated starting point ---
  if (q.all.empty() && !q.hasNumber) {
    auto combo = [&](const wchar_t* type, const wchar_t* data, double score) {
      const TypeDef* t = FindType(type);
      const DataDef* d = FindData(data);
      if (t && d) out.push_back(ComboResult(*t, *d, q, score));
    };
    for (auto& p : kPresets)
      if (std::wstring(p.id) == L"digital_clock") {
        SearchResult r;
        r.kind = ResultKind::Preset;
        r.title = p.name;
        r.subtitle = p.desc;
        r.tag = L"Preset";
        r.icon = p.icon;
        r.id = p.id;
        r.score = 100;
        out.push_back(r);
      }
    combo(L"gauge", L"cpu", 99);
    combo(L"stat", L"gpu_temp", 98);
    combo(L"graph", L"net_down_mbit", 97);
    combo(L"text", L"date_long", 96);
    double s = 90;
    for (auto t : {L"clock", L"text", L"image", L"icon", L"calendar", L"cores"}) {
      const TypeDef* td = FindType(t);
      SearchResult r;
      r.kind = ResultKind::Widget;
      r.title = td->name;
      r.subtitle = td->desc;
      r.tag = L"Widget";
      r.icon = td->icon;
      r.type = td->type;
      r.score = s--;
      out.push_back(r);
    }
    return out;
  }

  const auto& toks = q.content;

  // --- per-token scores for types and data ---
  std::vector<std::vector<double>> ts, ds;
  for (auto& tw : TypeWords()) {
    std::vector<double> per;
    for (auto& t : toks) per.push_back(TokenScore(t, tw.second));
    ts.push_back(per);
  }
  for (auto& dw : DataWords()) {
    std::vector<double> per;
    for (auto& t : toks) per.push_back(TokenScore(t, dw.second));
    ds.push_back(per);
  }
  auto maxOf = [](const std::vector<double>& v) {
    double m = 0;
    for (double x : v) m = std::max(m, x);
    return m;
  };
  double bestTypeTok = 0;
  for (auto& v : ts) bestTypeTok = std::max(bestTypeTok, maxOf(v));

  // --- combos: widget type + data ---
  if (!toks.empty()) {
    for (size_t ti = 0; ti < TypeWords().size(); ++ti) {
      const TypeDef& t = *TypeWords()[ti].first;
      double tmax = maxOf(ts[ti]);
      for (size_t di = 0; di < DataWords().size(); ++di) {
        const DataDef& d = *DataWords()[di].first;
        double dmax = maxOf(ds[di]);
        if (dmax < 48 || !TypeAccepts(t, d)) continue;
        bool explicitType = tmax >= 55;
        double score = 0;
        int uncovered = 0;
        bool typeOwns = false, dataOwns = false;
        for (size_t k = 0; k < toks.size(); ++k) {
          double a = ts[ti][k], b = ds[di][k];
          if (a <= 0 && b <= 0) ++uncovered;
          score += std::max(a, b);
          if (a > b && a >= 55) typeOwns = true;
          if (b >= a && b >= 48) dataOwns = true;
        }
        if (!dataOwns) continue;
        if (explicitType && !typeOwns) explicitType = false;
        if (explicitType) {
          score += 30 - uncovered * 40 + DataPrior(d.key);
        } else {
          // no type typed: offer the best-suited widgets for this data
          if (bestTypeTok >= 55 && uncovered == 0) continue;  // another type was asked for
          auto rec = RecommendedTypes(d.kind);
          auto it = std::find(rec.begin(), rec.end(), t.type);
          if (it == rec.end()) continue;
          int rank = (int)(it - rec.begin());
          score = score - uncovered * 40 + DataPrior(d.key) - rank * 4 - 6;
        }
        if (score <= 20) continue;
        out.push_back(ComboResult(t, d, q, score));
      }
    }
  }

  // --- plain widgets ---
  for (size_t ti = 0; ti < TypeWords().size(); ++ti) {
    const TypeDef& t = *TypeWords()[ti].first;
    if (toks.empty() && !(q.full || q.hasColor)) continue;
    int cov = 0;
    double s = ItemScore(toks, TypeWords()[ti].second, &cov);
    if (cov == 0) continue;
    SearchResult r;
    r.kind = ResultKind::Widget;
    r.title = t.name;
    r.subtitle = t.desc;
    std::wstring mods = ModifiersText(q);
    if (!mods.empty()) r.subtitle += L" · " + mods;
    r.tag = L"Widget";
    r.icon = t.icon;
    r.type = t.type;
    r.score = s - 4;
    r.highlight = Highlight(r.title, toks);
    ApplyModifiers(r, q);
    out.push_back(r);
  }

  // --- presets ---
  for (auto& p : kPresets) {
    Words w{SplitWords(p.name), SplitWords(p.keywords)};
    int cov = 0;
    double s = ItemScore(toks, w, &cov);
    if (cov == 0) continue;
    SearchResult r;
    r.kind = ResultKind::Preset;
    r.title = p.name;
    r.subtitle = p.desc;
    r.tag = L"Preset";
    r.icon = p.icon;
    r.id = p.id;
    r.score = s - 2;
    r.highlight = Highlight(r.title, toks);
    out.push_back(r);
  }

  // --- icons ---
  {
    std::vector<std::wstring> itoks;
    for (auto& t : toks)
      if (t != L"icon" && t != L"icons" && t != L"symbol" && t != L"glyph" && t != L"emoji") itoks.push_back(t);
    for (auto& ic : kIcons) {
      Words w{SplitWords(ic.name), SplitWords(ic.keywords)};
      int cov = 0;
      double s = itoks.empty() ? 0 : ItemScore(itoks, w, &cov);
      if (itoks.empty() && q.wantsIcon) s = 20;
      else if (cov == 0) continue;
      if (!q.wantsIcon) {
        if (s < 90) continue;  // only exact icon names surface without the word "icon"
        s -= 45;
      } else {
        s += 20;
      }
      SearchResult r;
      r.kind = ResultKind::Icon;
      r.title = L"Icon · " + std::wstring(ic.name);
      r.subtitle = ic.keywords;
      r.tag = L"Icon";
      r.icon = ic.glyph;
      r.iconName = ic.name;
      r.score = s;
      r.highlight = Highlight(r.title, itoks);
      ApplyModifiers(r, q);
      out.push_back(r);
    }
  }

  // --- commands (match every token, including "center", "top"...) ---
  for (auto& a : kActions) {
    if (a.needsSelection && ctx.selection == 0) continue;
    Words w{SplitWords(a.name), SplitWords(a.keywords)};
    int cov = 0;
    double s = ItemScore(q.all, w, &cov);
    if (cov == 0) continue;
    SearchResult r;
    r.kind = ResultKind::Action;
    r.title = a.name;
    r.subtitle = a.desc;
    r.shortcut = a.shortcut;
    r.tag = L"Command";
    r.icon = a.icon;
    r.id = a.id;
    r.score = s - 8;
    if (a.takesNumber && q.hasNumber) {
      std::wstring id = a.id;
      if (id == L"brightness") r.title = FormatW(L"Set brightness to %d %%", (int)std::clamp(q.number, 0.0, 100.0));
      if (id == L"rotate") r.title = FormatW(L"Rotate screen to %d°", ((int)std::round(q.number / 90.0) * 90 % 360 + 360) % 360);
      if (id == L"fps") r.title = FormatW(L"Set refresh rate to %d fps", (int)std::clamp(q.number, 1.0, 30.0));
      r.score += 25;
    }
    r.highlight = Highlight(r.title, q.all);
    r.hasNumber = q.hasNumber;
    r.number = q.number;
    out.push_back(r);
  }

  // --- templates ---
  for (auto& t : kTemplates) {
    Words w{SplitWords(t.name), SplitWords(std::wstring(t.keywords) + L" template layout theme")};
    std::vector<std::wstring> tt;
    for (auto& x : toks)
      if (x != L"template" && x != L"templates" && x != L"theme" && x != L"themes") tt.push_back(x);
    int cov = 0;
    double s = tt.empty() ? (q.wantsTemplate ? 60 : 0) : ItemScore(tt, w, &cov);
    if (!tt.empty() && cov == 0) continue;
    if (s <= 0) continue;
    if (q.wantsTemplate) s += 30;
    SearchResult r;
    r.kind = ResultKind::Template;
    r.title = L"Template · " + std::wstring(t.name);
    r.subtitle = std::wstring(t.desc) + L" (replaces the current layout)";
    r.tag = L"Template";
    r.icon = L"\xF0E2";
    r.id = t.id;
    r.score = s - 12;
    r.highlight = Highlight(r.title, tt);
    out.push_back(r);
  }

  std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score > b.score; });
  // drop duplicates (same kind + title)
  std::vector<SearchResult> uniq;
  std::set<std::wstring> seen;
  for (auto& r : out) {
    std::wstring k = std::to_wstring((int)r.kind) + L"|" + r.title;
    if (seen.insert(k).second) uniq.push_back(r);
    if (uniq.size() >= 60) break;
  }
  return uniq;
}

std::wstring GhostCompletion(const std::wstring& query, const std::vector<SearchResult>& results) {
  if (query.empty() || results.empty() || iswspace(query.back())) return L"";
  std::wstring ql = ToLower(query);
  const SearchResult& top = results[0];
  std::wstring tl = ToLower(top.title);
  if (tl.size() > ql.size() && tl.compare(0, ql.size(), ql) == 0) return top.title.substr(ql.size());
  // complete the last word from the top result's vocabulary
  size_t sp = ql.find_last_of(L' ');
  std::wstring last = sp == std::wstring::npos ? ql : ql.substr(sp + 1);
  if (last.size() < 2) return L"";
  std::vector<std::wstring> vocab = SplitWords(top.title + L" " + top.subtitle);
  if (const TypeDef* t = FindType(top.type)) {
    auto k = SplitWords(t->keywords);
    vocab.insert(vocab.end(), k.begin(), k.end());
  }
  if (const DataDef* d = FindData(top.dataKey)) {
    auto k = SplitWords(d->keywords);
    vocab.insert(vocab.end(), k.begin(), k.end());
  }
  for (auto& w : vocab)
    if (w.size() > last.size() && w.compare(0, last.size(), last) == 0 && iswalpha(w[0])) return w.substr(last.size());
  return L"";
}

std::vector<std::wstring> AssistChips(const std::wstring& query, const SearchContext& ctx) {
  if (ctx.scope != SearchScope::All) return {};
  Query q = ParseQuery(query);
  if (q.content.empty()) return {L"gauge", L"graph", L"clock", L"text", L"stat", L"icon", L"image", L"template"};
  bool hasType = false, hasData = false;
  bool bindable = false;
  for (auto& t : q.content) {
    for (auto& tw : TypeWords())
      if (TokenScore(t, tw.second) >= 70) {
        hasType = true;
        bindable = bindable || tw.first->bindable;
      }
    for (auto& dw : DataWords())
      if (TokenScore(t, dw.second) >= 70) hasData = true;
  }
  std::vector<std::wstring> chips;
  auto addIfMissing = [&](const wchar_t* w) {
    if (std::find(q.all.begin(), q.all.end(), std::wstring(w)) == q.all.end()) chips.push_back(w);
  };
  if (q.wantsIcon) {
    for (auto w : {L"heart", L"cpu", L"thermometer", L"wifi", L"music", L"sun", L"moon", L"lightning"}) addIfMissing(w);
  } else if (hasType && !hasData && bindable) {
    for (auto w : {L"cpu", L"gpu", L"ram", L"gpu temp", L"download", L"disk"}) addIfMissing(w);
  } else if (hasData && !hasType) {
    for (auto w : {L"gauge", L"stat", L"graph", L"bar", L"dial", L"text"}) addIfMissing(w);
  } else if (hasData || hasType) {
    if (!q.hasColor)
      for (auto w : {L"red", L"blue", L"green", L"purple", L"orange"}) chips.push_back(w);
    if (q.sizeWord.empty())
      for (auto w : {L"small", L"large"}) chips.push_back(w);
    if (q.place == 0)
      for (auto w : {L"top", L"bottom"}) chips.push_back(w);
  }
  return chips;
}

// ---------------------------------------------------------------- building widgets

namespace {

void BindData(Widget& w, const DataDef& d, bool keepColor) {
  std::wstring v = L"{" + d.key + L"}";
  std::wstring txt = DataText(d);
  bool numeric = !(d.kind == DataKind::Text || d.kind == DataKind::Time);
  if (w.type == L"text") {
    w.Set(L"text", txt);
    w.Set(L"font", L"Bahnschrift");
    w.SetBool(L"bold", false);
    w.SetNum(L"size", d.kind == DataKind::Text ? 26 : 40);
    Gdiplus::RectF b = w.Box();
    float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    w.SetBox(Gdiplus::RectF(cx - 130, cy - 32, 260, 64));
    return;
  }
  if (numeric) {
    w.Set(L"value", v);
    w.SetNum(L"min", d.min);
    w.SetNum(L"max", d.max);
  }
  if (w.type == L"gauge" || w.type == L"dial") {
    w.Set(L"text", txt);
    w.Set(L"caption", d.shortName);
  }
  if (w.type == L"graph") w.SetBool(L"autoscale", d.kind == DataKind::Rate);
  if (w.type == L"stat") {
    w.Set(L"icon", d.icon);
    std::wstring cap = d.shortName;
    CharUpperBuffW(cap.data(), (DWORD)cap.size());
    w.Set(L"caption", cap);
    w.Set(L"text", txt);
    w.SetBool(L"show_bar", numeric);
    if (!numeric) w.Set(L"value", L"");
  }
  if (!keepColor && w.type != L"text") w.Set(L"color", ColorToString(d.color));
}

void ApplyColor(Widget& w, Gdiplus::ARGB c) {
  w.Set(L"color", ColorToString(c));
}

void ApplySize(Widget& w, float k) {
  if (std::fabs(k - 1.f) < 0.01f) return;
  Gdiplus::RectF b = w.Box();
  float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
  w.SetBox(Gdiplus::RectF(cx - b.Width * k / 2, cy - b.Height * k / 2, b.Width * k, b.Height * k));
  if (w.type == L"text" && w.Num(L"size", 0) > 0) w.SetNum(L"size", std::round(w.Num(L"size", 0) * k));
  if (w.type == L"gauge" || w.type == L"dial") w.SetNum(L"thickness", std::max(2.0, std::round(w.Num(L"thickness", 12) * k)));
}

void MakeFull(Widget& w) {
  if (w.type == L"text" || w.type == L"bar" || w.type == L"line" || w.type == L"stat") {
    Gdiplus::RectF b = w.Box();
    w.SetBox(Gdiplus::RectF(70, b.Y, 340, b.Height));
    return;
  }
  float inset = (w.type == L"gauge" || w.type == L"dial" || w.type == L"clock" || w.type == L"ellipse") ? 10.f : 0.f;
  w.SetBox(Gdiplus::RectF(inset, inset, 480 - 2 * inset, 480 - 2 * inset));
  if (w.type == L"rect") w.SetNum(L"radius", 0);
}

Gdiplus::PointF PlacePoint(int place, Gdiplus::PointF at) {
  if (place & PLACE_CENTER) at = Gdiplus::PointF(240, 240);
  if (place & PLACE_TOP) at.Y = 112;
  if (place & PLACE_BOTTOM) at.Y = 368;
  if (place & PLACE_LEFT) at.X = 130;
  if (place & PLACE_RIGHT) at.X = 350;
  return at;
}

void Recenter(Widget& w, Gdiplus::PointF c) {
  Gdiplus::RectF b = w.Box();
  w.SetBox(Gdiplus::RectF(c.X - b.Width / 2, c.Y - b.Height / 2, b.Width, b.Height));
}

}  // namespace

std::vector<Widget> BuildWidgets(const SearchResult& r, const Layout& into, Gdiplus::PointF at) {
  std::vector<Widget> out;
  Gdiplus::PointF c = PlacePoint(r.place, at);
  auto finish = [&](Widget w) {
    w.id = into.NewId(w.type, &out);
    out.push_back(std::move(w));
  };
  switch (r.kind) {
    case ResultKind::Widget:
    case ResultKind::Combo: {
      Widget w = MakeWidget(r.type, c.X, c.Y);
      if (r.kind == ResultKind::Combo)
        if (const DataDef* d = FindData(r.dataKey)) BindData(w, *d, r.hasColor);
      Recenter(w, c);
      ApplySize(w, r.size);
      if (r.full) MakeFull(w);
      if (r.hasColor) ApplyColor(w, r.color);
      finish(w);
      break;
    }
    case ResultKind::Icon: {
      Widget w = MakeWidget(L"icon", c.X, c.Y);
      w.Set(L"icon", r.iconName);
      ApplySize(w, r.size);
      if (r.hasColor) ApplyColor(w, r.color);
      finish(w);
      break;
    }
    case ResultKind::Preset: {
      const PresetDef* p = nullptr;
      for (auto& x : kPresets)
        if (r.id == x.id) p = &x;
      if (!p) break;
      Layout tmp;
      tmp.Parse(std::wstring(L"[layout]\n") + p->ini);
      if (tmp.widgets.empty()) break;
      float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
      for (auto& w : tmp.widgets) {
        FillDefaults(w);
        Gdiplus::RectF b = w.Box();
        x0 = std::min(x0, b.X);
        y0 = std::min(y0, b.Y);
        x1 = std::max(x1, b.X + b.Width);
        y1 = std::max(y1, b.Y + b.Height);
      }
      float dx = 0, dy = 0;
      if (!p->absolute) {
        float w = x1 - x0, h = y1 - y0;
        float nx = std::clamp(c.X - w / 2, 0.f, std::max(0.f, 480 - w));
        float ny = std::clamp(c.Y - h / 2, 0.f, std::max(0.f, 480 - h));
        dx = nx - x0;
        dy = ny - y0;
      }
      for (auto& w : tmp.widgets) {
        Gdiplus::RectF b = w.Box();
        b.X += dx;
        b.Y += dy;
        w.SetBox(b);
        finish(w);
      }
      break;
    }
    default: break;
  }
  return out;
}
