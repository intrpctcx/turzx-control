#include "ini.h"

#include "common.h"

static bool IEq(const std::wstring& a, const std::wstring& b) {
  return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), TRUE) == CSTR_EQUAL;
}

const std::wstring* IniFile::Section::Find(const std::wstring& key) const {
  for (auto& kv : items)
    if (IEq(kv.first, key)) return &kv.second;
  return nullptr;
}

bool IniFile::Load(const std::wstring& path) {
  std::wstring text;
  if (!ReadTextFile(path, &text)) return false;
  Parse(text);
  return true;
}

void IniFile::Parse(const std::wstring& text) {
  sections.clear();
  sections.push_back({L"", {}});
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find(L'\n', pos);
    std::wstring line = Trim(text.substr(pos, nl == std::wstring::npos ? std::wstring::npos : nl - pos));
    pos = (nl == std::wstring::npos) ? text.size() + 1 : nl + 1;
    if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
    if (line[0] == L'[') {
      size_t e = line.find(L']');
      std::wstring name = Trim(line.substr(1, e == std::wstring::npos ? std::wstring::npos : e - 1));
      sections.push_back({name, {}});
      continue;
    }
    size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) continue;
    sections.back().items.push_back({Trim(line.substr(0, eq)), Trim(line.substr(eq + 1))});
  }
}

std::wstring IniFile::ToString() const {
  std::wstring out;
  for (auto& s : sections) {
    if (s.name.empty() && s.items.empty()) continue;
    if (!s.name.empty()) out += L"[" + s.name + L"]\r\n";
    for (auto& kv : s.items) out += kv.first + L"=" + kv.second + L"\r\n";
    out += L"\r\n";
  }
  return out;
}

bool IniFile::Save(const std::wstring& path) const { return WriteTextFileUtf8(path, ToString()); }

const IniFile::Section* IniFile::FindSection(const std::wstring& name) const {
  for (auto& s : sections)
    if (IEq(s.name, name)) return &s;
  return nullptr;
}

std::wstring IniFile::Get(const std::wstring& sec, const std::wstring& key, const std::wstring& def) const {
  const Section* s = FindSection(sec);
  if (!s) return def;
  const std::wstring* v = s->Find(key);
  return v ? *v : def;
}

int IniFile::GetInt(const std::wstring& sec, const std::wstring& key, int def) const {
  std::wstring v = Get(sec, key);
  if (v.empty()) return def;
  return _wtoi(v.c_str());
}

void IniFile::Set(const std::wstring& sec, const std::wstring& key, const std::wstring& val) {
  for (auto& s : sections) {
    if (!IEq(s.name, sec)) continue;
    for (auto& kv : s.items)
      if (IEq(kv.first, key)) {
        kv.second = val;
        return;
      }
    s.items.push_back({key, val});
    return;
  }
  sections.push_back({sec, {{key, val}}});
}
