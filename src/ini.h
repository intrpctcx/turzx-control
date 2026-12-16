// Small UTF-8 INI reader/writer. Sections keep their file order.
#pragma once
#include <string>
#include <utility>
#include <vector>

class IniFile {
 public:
  struct Section {
    std::wstring name;
    std::vector<std::pair<std::wstring, std::wstring>> items;
    const std::wstring* Find(const std::wstring& key) const;
  };

  bool Load(const std::wstring& path);
  void Parse(const std::wstring& text);
  bool Save(const std::wstring& path) const;
  std::wstring ToString() const;

  const Section* FindSection(const std::wstring& name) const;
  std::wstring Get(const std::wstring& sec, const std::wstring& key, const std::wstring& def = L"") const;
  int GetInt(const std::wstring& sec, const std::wstring& key, int def) const;
  void Set(const std::wstring& sec, const std::wstring& key, const std::wstring& val);

  std::vector<Section> sections;
};
