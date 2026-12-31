// How dispatch says a call's title: "report of an armed robbery", "report of people in a closed building".
#pragma once
#include <cctype>
#include <cstring>
#include <string>

namespace calltitle
{
// The title in the middle of a sentence, with "a" or "an" where English wants one.
inline std::string spoken(std::string t)
{
  if (t.empty())
    return t;
  if (!(t.size() > 1 && std::isupper(static_cast<unsigned char>(t[1])))) // (not "aTM tampering")
    t[0] = char(std::tolower(static_cast<unsigned char>(t[0])));
  // More than one of them, something you can't count, or somebody: none. The words before the first "in", "with"... say what it is.
  static const char* const kStop[] = {"in", "at", "on", "by", "with", "of", "from", "outside", "looking", "being", "against", "who", "for", "to"};
  static const char* const kBare[] = {"people", "thieves", "suspects", "fireworks", "graffiti", "vandalism", "harassment", "mischief", "dumping", "racing", "tampering",
                                      "theft", "rage", "beachgoers", "debris", "disorderly", "activity", "someone", "somebody", "nobody", "kids", "men", "women", "geese", "sheep",
                                      "smoke", "gunfire", "trespassing", "loitering", "shoplifting"};
  static const char* const kCounted[] = {"the", "a", "an", "no", "two", "three", "four", "too"}; // (as the first word)
  auto in = [](const std::string& w, const auto& list) {
    for (const char* x : list)
      if (w == x)
        return true;
    return false;
  };
  std::string word;
  bool first = true, bare = false;
  for (size_t i = 0; i <= t.size() && !bare; ++i)
  {
    const char c = i < t.size() ? t[i] : ' ';
    if (c != ' ' && c != ',')
    {
      word += char(std::tolower(static_cast<unsigned char>(c)));
      continue;
    }
    if (!first && in(word, kStop))
      break;
    const size_t n = word.size();
    const bool many = first && n > 3 && word[n - 1] == 's' && word[n - 2] != 's' && word[n - 2] != 'u' && word[n - 2] != '\''; // cars, shots; not "suspicious", "gas"
    bare = (many && word.find('-') == std::string::npos) || in(word, kBare) || (first && in(word, kCounted));
    word.clear(), first = false;
    if (c == ',')
      break;
  }
  if (bare)
    return t;
  return (std::strchr("aeiouAEIOU", t[0]) ? "an " : "a ") + t;
}
} // namespace calltitle
