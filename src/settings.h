// Application settings (TurzxControl.ini next to the exe)
#pragma once
#include <memory>

#include "common.h"

struct Layout;

enum class Mode { Dashboard = 0, Image = 1, Text = 2, Layout = 3 };

struct Settings {
  Mode mode = Mode::Dashboard;
  int rotation = 0;           // clockwise rotation (degrees) applied before sending
  int brightness = -1;        // 0..100, -1 = leave the screen brightness alone
  int brightnessScale = 100;  // value sent = brightness * scale / 100
  int fps = 2;                // refresh rate of live modes
  int jpegQuality = 90;
  bool startMinimized = false;

  // Image
  std::wstring imagePath;
  int imageFit = 0;  // 0 = fill (crop), 1 = fit, 2 = stretch
  Gdiplus::ARGB imageBg = 0xFF000000;

  // Text
  std::wstring text = L"Hello!";
  Gdiplus::ARGB textColor = 0xFFFFFFFF;
  Gdiplus::ARGB textBg = 0xFF000000;
  std::wstring textFont = L"Segoe UI";
  int textSize = 0;  // 0 = automatic size
  bool textBold = true;

  // Dashboard
  std::wstring dashBgImage;
  Gdiplus::ARGB colCpu = 0xFF22D3EE;
  Gdiplus::ARGB colGpu = 0xFFA78BFA;
  Gdiplus::ARGB colRam = 0xFF34D399;
  Gdiplus::ARGB colText = 0xFFFFFFFF;
  wchar_t dashDisk = L'C';

  // Designer layout (file on disk)
  std::wstring layoutPath = L"layouts\\default.ini";

  // Not saved: in-memory layout pushed by the Designer (takes priority over layoutPath).
  std::shared_ptr<const Layout> layoutModel;
  std::wstring layoutBase;  // folder used to resolve relative paths of layoutModel

  bool Load(const std::wstring& path);
  bool Save(const std::wstring& path) const;
};

std::wstring SettingsPath();
const wchar_t* ModeName(Mode m);
bool ParseMode(const std::wstring& s, Mode* m);
