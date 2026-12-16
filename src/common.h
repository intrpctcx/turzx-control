// TURZX Control - shared helpers
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <objidl.h>
#include <gdiplus.h>

#include <cstdint>
#include <string>
#include <vector>

std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& w);

std::wstring ExeDir();
std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);
bool IsRelativePath(const std::wstring& p);
std::wstring DirOf(const std::wstring& path);
std::wstring ResolvePath(const std::wstring& p, const std::wstring& baseDir);
bool FileExists(const std::wstring& path);
uint64_t FileStamp(const std::wstring& path);  // 0 if missing

std::wstring Trim(const std::wstring& s);
std::wstring ToLower(std::wstring s);
std::wstring FormatW(const wchar_t* fmt, ...);
std::wstring FormatNumber(double v, int decimals);  // "--" for NaN
bool ParseDouble(const std::wstring& s, double* out);
bool ParseColor(const std::wstring& s, Gdiplus::ARGB* out);
std::wstring ColorToString(Gdiplus::ARGB c);
std::wstring FormatRate(double bytesPerSec);  // "1.2 MB/s"

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* out);
bool ReadTextFile(const std::wstring& path, std::wstring* out);  // UTF-8 / UTF-16 / ANSI
bool WriteTextFileUtf8(const std::wstring& path, const std::wstring& text);
