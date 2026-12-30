#pragma once

// Numbers as they're said on the radio. Free speech may write a ten-code as "10-8", "10 8" or "108"; the list of commands
// has the words ("ten eight"). Plain logic with no game calls (voice.cpp).

#include <string>

namespace saycodes
{
// 0 to 99 in words.
inline std::string number(int n)
{
  static const char* const low[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                                    "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                                    "seventeen", "eighteen", "nineteen"};
  static const char* const tens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
  if (n < 20)
    return low[n];
  return n % 10 ? std::string(tens[n / 10]) + " " + low[n % 10] : tens[n / 10];
}

// One word: digits become words ("8" is "eight", "108" is "ten eight", "1033" is "ten thirty three").
inline std::string word(const std::string& w)
{
  if (w.empty() || w.size() > 4 || w.find_first_not_of("0123456789") != std::string::npos)
    return w;
  if (w.size() <= 2)
    return number(std::stoi(w));
  if (w.compare(0, 2, "10") == 0 && w[2] != '0')
    return "ten " + number(std::stoi(w.substr(2)));
  return w;
}

// A whole line, its words set apart by single spaces.
inline std::string line(const std::string& text)
{
  std::string out, w;
  for (size_t i = 0; i <= text.size(); ++i)
    if (i == text.size() || text[i] == ' ')
    {
      if (!w.empty())
        out += (out.empty() ? "" : " ") + word(w);
      w.clear();
    }
    else
      w += text[i];
  return out;
}
} // namespace saycodes
