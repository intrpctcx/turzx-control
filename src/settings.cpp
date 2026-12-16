#include "settings.h"

#include "ini.h"

std::wstring SettingsPath() { return JoinPath(ExeDir(), L"TurzxControl.ini"); }

const wchar_t* ModeName(Mode m) {
  switch (m) {
    case Mode::Image: return L"image";
    case Mode::Text: return L"text";
    case Mode::Layout: return L"layout";
    default: return L"dashboard";
  }
}

bool ParseMode(const std::wstring& s, Mode* m) {
  std::wstring l = ToLower(Trim(s));
  if (l == L"dashboard" || l == L"tableau") *m = Mode::Dashboard;
  else if (l == L"image" || l == L"gif") *m = Mode::Image;
  else if (l == L"text" || l == L"texte") *m = Mode::Text;
  else if (l == L"layout" || l == L"designer" || l == L"mise_en_page") *m = Mode::Layout;
  else return false;
  return true;
}

static void GetColor(const IniFile& ini, const wchar_t* sec, const wchar_t* key, Gdiplus::ARGB* c) {
  Gdiplus::ARGB v;
  if (ParseColor(ini.Get(sec, key), &v)) *c = v;
}

static std::wstring EscapeText(const std::wstring& t) {
  std::wstring o;
  for (wchar_t c : t) {
    if (c == L'\\') o += L"\\\\";
    else if (c == L'\n') o += L"\\n";
    else if (c == L'\r') continue;
    else o += c;
  }
  return o;
}

static std::wstring UnescapeText(const std::wstring& t) {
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

bool Settings::Load(const std::wstring& path) {
  IniFile ini;
  if (!ini.Load(path)) return false;
  Mode m;
  if (ParseMode(ini.Get(L"general", L"mode"), &m)) mode = m;
  int r = ini.GetInt(L"general", L"rotation", rotation);
  if (r == 0 || r == 90 || r == 180 || r == 270) rotation = r;
  brightness = std::clamp(ini.GetInt(L"general", L"brightness", brightness), -1, 100);
  brightnessScale = std::clamp(ini.GetInt(L"general", L"brightness_scale", brightnessScale), 1, 255);
  fps = std::clamp(ini.GetInt(L"general", L"fps", fps), 1, 30);
  jpegQuality = std::clamp(ini.GetInt(L"general", L"jpeg_quality", jpegQuality), 30, 100);
  startMinimized = ini.GetInt(L"general", L"start_minimized", 0) != 0;

  imagePath = ini.Get(L"image", L"path", imagePath);
  std::wstring fit = ToLower(ini.Get(L"image", L"fit", L"cover"));
  imageFit = fit == L"contain" ? 1 : fit == L"stretch" ? 2 : 0;
  GetColor(ini, L"image", L"background", &imageBg);

  if (auto* s = ini.FindSection(L"text"))
    if (auto* v = s->Find(L"text")) text = UnescapeText(*v);
  GetColor(ini, L"text", L"color", &textColor);
  GetColor(ini, L"text", L"background", &textBg);
  textFont = ini.Get(L"text", L"font", textFont);
  textSize = std::clamp(ini.GetInt(L"text", L"size", textSize), 0, 480);
  textBold = ini.GetInt(L"text", L"bold", textBold ? 1 : 0) != 0;

  dashBgImage = ini.Get(L"dashboard", L"background_image", dashBgImage);
  GetColor(ini, L"dashboard", L"color_cpu", &colCpu);
  GetColor(ini, L"dashboard", L"color_gpu", &colGpu);
  GetColor(ini, L"dashboard", L"color_ram", &colRam);
  GetColor(ini, L"dashboard", L"color_text", &colText);
  std::wstring d = Trim(ini.Get(L"dashboard", L"disk", L"C"));
  if (!d.empty() && iswalpha(d[0])) dashDisk = (wchar_t)towupper(d[0]);

  std::wstring lp = ini.Get(L"layout", L"path");
  // the old French sample layout was renamed
  if (ToLower(Trim(lp)) == L"layouts\\exemple.ini") lp = L"layouts\\default.ini";
  if (!lp.empty()) layoutPath = lp;
  return true;
}

bool Settings::Save(const std::wstring& path) const {
  IniFile ini;
  ini.Set(L"general", L"mode", ModeName(mode));
  ini.Set(L"general", L"rotation", std::to_wstring(rotation));
  ini.Set(L"general", L"brightness", std::to_wstring(brightness));
  ini.Set(L"general", L"brightness_scale", std::to_wstring(brightnessScale));
  ini.Set(L"general", L"fps", std::to_wstring(fps));
  ini.Set(L"general", L"jpeg_quality", std::to_wstring(jpegQuality));
  ini.Set(L"general", L"start_minimized", startMinimized ? L"1" : L"0");

  ini.Set(L"image", L"path", imagePath);
  ini.Set(L"image", L"fit", imageFit == 1 ? L"contain" : imageFit == 2 ? L"stretch" : L"cover");
  ini.Set(L"image", L"background", ColorToString(imageBg));

  ini.Set(L"text", L"text", EscapeText(text));
  ini.Set(L"text", L"color", ColorToString(textColor));
  ini.Set(L"text", L"background", ColorToString(textBg));
  ini.Set(L"text", L"font", textFont);
  ini.Set(L"text", L"size", std::to_wstring(textSize));
  ini.Set(L"text", L"bold", textBold ? L"1" : L"0");

  ini.Set(L"dashboard", L"background_image", dashBgImage);
  ini.Set(L"dashboard", L"color_cpu", ColorToString(colCpu));
  ini.Set(L"dashboard", L"color_gpu", ColorToString(colGpu));
  ini.Set(L"dashboard", L"color_ram", ColorToString(colRam));
  ini.Set(L"dashboard", L"color_text", ColorToString(colText));
  ini.Set(L"dashboard", L"disk", std::wstring(1, dashDisk));

  ini.Set(L"layout", L"path", layoutPath);
  return ini.Save(path);
}
