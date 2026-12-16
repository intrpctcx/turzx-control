#include "common.h"

#include <cmath>
#include <cstdarg>
#include <cwchar>

std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string WideToUtf8(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

std::wstring ExeDir() {
  std::wstring buf(32768, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
  buf.resize(n);
  return DirOf(buf);
}

std::wstring DirOf(const std::wstring& path) {
  size_t p = path.find_last_of(L"\\/");
  if (p == std::wstring::npos) return L".";
  return path.substr(0, p);
}

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
  if (dir.empty()) return name;
  if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
  return dir + L"\\" + name;
}

bool IsRelativePath(const std::wstring& p) {
  if (p.size() >= 2 && p[1] == L':') return false;
  if (p.size() >= 2 && (p[0] == L'\\' || p[0] == L'/') && (p[1] == L'\\' || p[1] == L'/')) return false;
  if (!p.empty() && (p[0] == L'\\' || p[0] == L'/')) return false;
  return true;
}

std::wstring ResolvePath(const std::wstring& p, const std::wstring& baseDir) {
  std::wstring t = Trim(p);
  if (t.size() >= 2 && t.front() == L'"' && t.back() == L'"') t = t.substr(1, t.size() - 2);
  if (t.empty()) return t;
  // Environment variables (%USERPROFILE%...)
  if (t.find(L'%') != std::wstring::npos) {
    wchar_t buf[4096];
    DWORD n = ExpandEnvironmentStringsW(t.c_str(), buf, 4096);
    if (n > 0 && n < 4096) t = buf;
  }
  if (IsRelativePath(t)) return JoinPath(baseDir, t);
  return t;
}

bool FileExists(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

uint64_t FileStamp(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA d;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return 0;
  uint64_t t = ((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
  uint64_t sz = ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
  return (t ^ (sz * 0x9E3779B97F4A7C15ull)) | 1;
}

std::wstring Trim(const std::wstring& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n' || s[a] == 0xFEFF)) ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) --b;
  return s.substr(a, b - a);
}

std::wstring ToLower(std::wstring s) {
  if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
  return s;
}

std::wstring FormatW(const wchar_t* fmt, ...) {
  wchar_t buf[2048];
  va_list ap;
  va_start(ap, fmt);
  int n = _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
  va_end(ap);
  if (n < 0) n = (int)wcslen(buf);
  return std::wstring(buf, n);
}

std::wstring FormatNumber(double v, int decimals) {
  if (std::isnan(v) || std::isinf(v)) return L"--";
  if (decimals < 0) decimals = 0;
  if (decimals > 6) decimals = 6;
  double lim = 0.5 * std::pow(10.0, -decimals);
  if (std::fabs(v) < lim) v = 0.0;
  wchar_t buf[64];
  swprintf_s(buf, L"%.*f", decimals, v);
  return buf;
}

bool ParseDouble(const std::wstring& in, double* out) {
  std::wstring s = Trim(in);
  if (s.empty()) return false;
  for (auto& c : s)
    if (c == L',') c = L'.';
  wchar_t* end = nullptr;
  double v = wcstod(s.c_str(), &end);
  if (end == s.c_str()) return false;
  *out = v;
  return true;
}

static bool IsHex(const std::wstring& h) {
  for (wchar_t c : h)
    if (!iswxdigit(c)) return false;
  return !h.empty();
}

bool ParseColor(const std::wstring& in, Gdiplus::ARGB* out) {
  std::wstring s = Trim(in);
  if (s.empty()) return false;
  if (s[0] == L'#') {
    std::wstring h = s.substr(1);
    if (!IsHex(h)) return false;
    if (h.size() == 3) {
      std::wstring e;
      for (wchar_t c : h) {
        e += c;
        e += c;
      }
      h = e;
    }
    unsigned long v = wcstoul(h.c_str(), nullptr, 16);
    if (h.size() == 6) {
      *out = 0xFF000000u | (Gdiplus::ARGB)v;
      return true;
    }
    if (h.size() == 8) {
      *out = (Gdiplus::ARGB)v;
      return true;
    }
    return false;
  }
  // "r,g,b" or "r,g,b,a"
  int c[4] = {0, 0, 0, 255};
  int n = 0;
  size_t pos = 0;
  while (n < 4 && pos <= s.size()) {
    size_t q = s.find(L',', pos);
    std::wstring part = Trim(s.substr(pos, q == std::wstring::npos ? std::wstring::npos : q - pos));
    if (part.empty()) return false;
    c[n++] = std::clamp(_wtoi(part.c_str()), 0, 255);
    if (q == std::wstring::npos) break;
    pos = q + 1;
  }
  if (n < 3) return false;
  *out = ((Gdiplus::ARGB)c[3] << 24) | ((Gdiplus::ARGB)c[0] << 16) | ((Gdiplus::ARGB)c[1] << 8) | (Gdiplus::ARGB)c[2];
  return true;
}

std::wstring ColorToString(Gdiplus::ARGB c) {
  if ((c >> 24) == 0xFF) return FormatW(L"#%06X", c & 0xFFFFFF);
  return FormatW(L"#%08X", c);
}

std::wstring FormatRate(double bps) {
  if (std::isnan(bps) || bps < 0) return L"--";
  if (bps < 1024.0) return FormatW(L"%d B/s", (int)bps);
  double k = bps / 1024.0;
  if (k < 10.0) return FormatNumber(k, 1) + L" KB/s";
  if (k < 1024.0) return FormatNumber(k, 0) + L" KB/s";
  double m = k / 1024.0;
  if (m < 100.0) return FormatNumber(m, 1) + L" MB/s";
  if (m < 1024.0) return FormatNumber(m, 0) + L" MB/s";
  return FormatNumber(m / 1024.0, 2) + L" GB/s";
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* out) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER sz;
  if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 256ll * 1024 * 1024) {
    CloseHandle(h);
    return false;
  }
  out->resize((size_t)sz.QuadPart);
  DWORD got = 0;
  BOOL ok = out->empty() ? TRUE : ReadFile(h, out->data(), (DWORD)out->size(), &got, nullptr);
  CloseHandle(h);
  if (!ok || got != out->size()) return false;
  return true;
}

bool ReadTextFile(const std::wstring& path, std::wstring* out) {
  std::vector<uint8_t> b;
  if (!ReadFileBytes(path, &b)) return false;
  out->clear();
  if (b.size() >= 2 && b[0] == 0xFF && b[1] == 0xFE) {
    out->assign((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
    return true;
  }
  size_t off = 0;
  if (b.size() >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) off = 3;
  const char* p = (const char*)b.data() + off;
  int len = (int)(b.size() - off);
  if (len == 0) return true;
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, len, nullptr, 0);
  UINT cp = CP_UTF8;
  DWORD flags = MB_ERR_INVALID_CHARS;
  if (n <= 0) {
    cp = CP_ACP;
    flags = 0;
    n = MultiByteToWideChar(cp, flags, p, len, nullptr, 0);
  }
  out->resize(n);
  MultiByteToWideChar(cp, flags, p, len, out->data(), n);
  return true;
}

bool WriteTextFileUtf8(const std::wstring& path, const std::wstring& text) {
  std::string u = WideToUtf8(text);
  std::wstring tmp = path + L".tmp";
  HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD w = 0;
  BOOL ok = u.empty() ? TRUE : WriteFile(h, u.data(), (DWORD)u.size(), &w, nullptr);
  CloseHandle(h);
  if (!ok) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
