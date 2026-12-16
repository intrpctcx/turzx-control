// Draws the frames sent to the screen (GDI+).
#pragma once
#include <memory>

#include "common.h"
#include "layout.h"
#include "settings.h"
#include "sysinfo.h"

struct FrameResult {
  std::unique_ptr<Gdiplus::Bitmap> bmp;
  int nextDelayMs = 0;   // > 0: time until the next frame is due (animated GIF)
  bool dynamic = false;  // content changes over time (clock, stats...)
  std::wstring warning;  // problem worth showing (missing file...)
};

class Renderer {
 public:
  Renderer();
  ~Renderer();
  // Logical frame (before rotation), w x h pixels.
  FrameResult Render(const Settings& s, const SysStats& st, int w, int h, bool round);
  // Renders a layout model directly (used by the Designer canvas).
  FrameResult RenderLayout(const Layout& layout, const std::wstring& baseDir, const SysStats& st, int w, int h);
  // Replaces {cpu}, {time}, {file:...}...
  std::wstring Expand(const std::wstring& tmpl, const SysStats& st, const std::wstring& baseDir);

  static bool EncodeJpeg(Gdiplus::Bitmap* src, int rotation, int quality, std::vector<uint8_t>* out);
  static bool SavePng(Gdiplus::Bitmap* src, const std::wstring& path);
  static std::wstring VariablesHelp();

 private:
  struct Impl;
  std::unique_ptr<Impl> p_;
};
