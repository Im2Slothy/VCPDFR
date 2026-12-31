#pragma once

// An ini file edited in place: comments, order and sections VCLS doesn't know stay as they are.

#include <cstdlib>
#include <string>
#include <vector>

class Ini
{
public:
  void parse(const std::string& text)
  {
    m_lines.clear();
    size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    std::string section;
    while (at < text.size())
    {
      size_t end = text.find('\n', at);
      if (end == std::string::npos)
        end = text.size();
      Line l;
      l.raw = text.substr(at, end - at);
      if (!l.raw.empty() && l.raw.back() == '\r')
        l.raw.pop_back();
      const std::string s = trim(l.raw);
      if (s.size() > 1 && s.front() == '[' && s.back() == ']')
      {
        section = lower(trim(s.substr(1, s.size() - 2)));
        l.header = true;
      }
      else if (!s.empty() && s[0] != ';' && s[0] != '#')
      {
        const size_t eq = s.find('=');
        if (eq != std::string::npos)
        {
          l.key = lower(trim(s.substr(0, eq)));
          l.value = trim(s.substr(eq + 1));
        }
      }
      l.section = section;
      m_lines.push_back(l);
      at = end + 1;
    }
  }

  std::string text() const
  {
    std::string out;
    for (const Line& l : m_lines)
      out += l.raw + "\r\n";
    return out;
  }

  bool has(const std::string& section, const std::string& key) const { return find(section, key) != nullptr; }
  std::string get(const std::string& section, const std::string& key, const std::string& def = "") const
  {
    const Line* l = find(section, key);
    return l ? l->value : def;
  }
  // A number between LO and HI; DEF when it's missing or not a number.
  double number(const std::string& section, const std::string& key, double def, double lo, double hi) const
  {
    const std::string v = get(section, key);
    char* end = nullptr;
    const double d = std::strtod(v.c_str(), &end);
    if (v.empty() || end == v.c_str() || !(d == d))
      return def;
    return d < lo ? lo : d > hi ? hi : d;
  }
  bool flag(const std::string& section, const std::string& key, bool def) const
  {
    const std::string v = lower(get(section, key));
    if (v == "1" || v == "yes" || v == "on" || v == "true")
      return true;
    if (v == "0" || v == "no" || v == "off" || v == "false")
      return false;
    return def;
  }

  void set(const std::string& section, const std::string& key, const std::string& value)
  {
    const std::string s = lower(section), k = lower(key);
    size_t last = m_lines.size();
    bool known = false;
    for (size_t i = 0; i < m_lines.size(); ++i)
    {
      Line& l = m_lines[i];
      if (l.section != s)
        continue;
      if (l.key == k)
      {
        l.value = value;
        l.raw = key + "=" + value;
        return;
      }
      if (l.header || !l.key.empty())
        last = i + 1, known = true;
    }
    if (!known)
    {
      if (!m_lines.empty())
        m_lines.push_back({"", m_lines.back().section, "", "", false});
      m_lines.push_back({"[" + section + "]", s, "", "", true});
      last = m_lines.size();
    }
    m_lines.insert(m_lines.begin() + std::ptrdiff_t(last), {key + "=" + value, s, k, value, false});
  }

  void removeSection(const std::string& section)
  {
    const std::string s = lower(section);
    for (size_t i = m_lines.size(); i-- > 0;)
      if (m_lines[i].section == s)
        m_lines.erase(m_lines.begin() + std::ptrdiff_t(i));
  }

  // The names of all sections that start with PREFIX, without it.
  std::vector<std::string> sections(const std::string& prefix) const
  {
    std::vector<std::string> out;
    for (const Line& l : m_lines)
      if (l.header && l.section.size() > prefix.size() && l.section.compare(0, prefix.size(), prefix) == 0)
        out.push_back(l.section.substr(prefix.size()));
    return out;
  }

  static std::string trim(const std::string& s)
  {
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
  }
  static std::string lower(std::string s)
  {
    for (char& c : s)
      if (c >= 'A' && c <= 'Z')
        c = char(c + 32);
    return s;
  }
  static std::vector<std::string> list(const std::string& s)
  {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= s.size())
    {
      size_t end = s.find(',', at);
      if (end == std::string::npos)
        end = s.size();
      const std::string one = lower(trim(s.substr(at, end - at)));
      if (!one.empty())
        out.push_back(one);
      at = end + 1;
    }
    return out;
  }

private:
  struct Line
  {
    std::string raw, section, key, value;
    bool header = false;
  };
  const Line* find(const std::string& section, const std::string& key) const
  {
    const std::string s = lower(section), k = lower(key);
    for (const Line& l : m_lines)
      if (l.section == s && l.key == k)
        return &l;
    return nullptr;
  }
  std::vector<Line> m_lines;
};
