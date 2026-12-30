#pragma once

// What goes to Gemini and what comes back, as text: no network and no game here (tests in third-eye/tests).

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace geminirules
{
inline std::string quoted(const std::string& s)
{
  std::string out = "\"";
  for (unsigned char c : s)
  {
    if (c == '"' || c == '\\')
      out += '\\', out += char(c);
    else if (c == '\n')
      out += "\\n";
    else if (c < 0x20)
      out += ' ';
    else
      out += char(c);
  }
  return out + "\"";
}

inline std::string base64(const std::string& in)
{
  static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(in.size() * 4 / 3 + 4);
  for (size_t i = 0; i < in.size(); i += 3)
  {
    const size_t n = in.size() - i;
    const uint32_t v = uint32_t(uint8_t(in[i])) << 16 | (n > 1 ? uint32_t(uint8_t(in[i + 1])) << 8 : 0) | (n > 2 ? uint32_t(uint8_t(in[i + 2])) : 0);
    out += k[v >> 18], out += k[v >> 12 & 63], out += n > 1 ? k[v >> 6 & 63] : '=', out += n > 2 ? k[v & 63] : '=';
  }
  return out;
}

// One channel, 16 bits.
inline std::string wav(const std::vector<int16_t>& pcm, uint32_t rate)
{
  std::string out = "RIFF";
  auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out += char(v >> (8 * i)); };
  auto u16 = [&](uint32_t v) { out += char(v), out += char(v >> 8); };
  const uint32_t bytes = uint32_t(pcm.size() * 2);
  u32(36 + bytes), out += "WAVEfmt ", u32(16), u16(1), u16(1), u32(rate), u32(rate * 2), u16(2), u16(16), out += "data", u32(bytes);
  out.append(reinterpret_cast<const char*>(pcm.data()), bytes);
  return out;
}

// Loud enough and long enough to be speech: silence isn't sent anywhere.
inline bool speech(const std::vector<int16_t>& pcm, uint32_t rate)
{
  size_t loud = 0;
  const size_t step = rate / 50; // 20 ms
  for (size_t i = 0; i + step <= pcm.size(); i += step)
  {
    double sum = 0;
    for (size_t j = i; j < i + step; ++j)
      sum += double(pcm[j]) * pcm[j];
    if (sum / double(step) > 260.0 * 260.0)
      ++loud;
  }
  return loud >= 8; // 160 ms of it
}

struct Ask
{
  std::string who;                    // who Gemini is, and how they are
  std::string so_far;                 // what was said before
  std::vector<std::string> orders;    // what the officer can tell them to do now
  std::vector<std::pair<std::string, std::string>> facts; // questions, and what this person answers to them
  std::vector<int16_t> pcm;           // what the officer said, 16000 a second
};
struct Answer
{
  std::string heard, say;
  int order = -1, question = -1;
};

inline std::string body(const Ask& a)
{
  std::string t;
  if (!a.so_far.empty())
    t += "SAID SO FAR:\n" + a.so_far + "\n";
  t += "ORDERS (number: what the officer wants):\n";
  for (size_t i = 0; i < a.orders.size(); ++i)
    t += std::to_string(i) + ": " + a.orders[i] + "\n";
  if (!a.facts.empty())
    t += "QUESTIONS (number: question -> your answer, as facts; say it in your own words):\n";
  for (size_t i = 0; i < a.facts.size(); ++i)
    t += std::to_string(i) + ": " + a.facts[i].first + " -> " + a.facts[i].second + "\n";
  t += "Now the officer speaks to you:";
  return "{\"systemInstruction\":{\"parts\":[{\"text\":" + quoted(a.who) + "}]},\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":" + quoted(t) +
         "},{\"inlineData\":{\"mimeType\":\"audio/wav\",\"data\":\"" + base64(wav(a.pcm, 16000)) +
         "\"}}]}],\"generationConfig\":{\"responseMimeType\":\"application/json\",\"responseJsonSchema\":{\"type\":\"object\",\"properties\":{"
         "\"heard\":{\"type\":\"string\",\"description\":\"The officer's words, as said. Empty when there is no speech.\"},"
         "\"order\":{\"type\":\"integer\",\"description\":\"The number of the order given, -1 for none.\"},"
         "\"question\":{\"type\":\"integer\",\"description\":\"The number of the question asked, -1 when it is none of them.\"},"
         "\"say\":{\"type\":\"string\",\"description\":\"What you say back.\"}},"
         "\"required\":[\"heard\",\"order\",\"question\",\"say\"]},\"maxOutputTokens\":400,\"temperature\":1.0,"
         "\"thinkingConfig\":{\"thinkingLevel\":\"minimal\"}}}";
}

// ---- Reading JSON: only what's needed ----
inline void utf8(std::string& out, uint32_t c)
{
  if (c < 0x80)
    out += char(c);
  else if (c < 0x800)
    out += char(0xC0 | c >> 6), out += char(0x80 | (c & 63));
  else if (c < 0x10000)
    out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 63)), out += char(0x80 | (c & 63));
  else
    out += char(0xF0 | c >> 18), out += char(0x80 | (c >> 12 & 63)), out += char(0x80 | (c >> 6 & 63)), out += char(0x80 | (c & 63));
}

// The string that starts (with its quote) at AT; *end is past its closing quote. FALSE when it never closes.
inline bool readString(const std::string& s, size_t at, std::string* out, size_t* end)
{
  auto hex = [&](size_t i) { return i + 4 <= s.size() ? uint32_t(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16)) : 0u; };
  out->clear();
  if (at >= s.size() || s[at] != '"')
    return false;
  for (size_t i = at + 1; i < s.size(); ++i)
  {
    if (s[i] == '"')
      return *end = i + 1, true;
    if (s[i] != '\\')
    {
      *out += s[i];
      continue;
    }
    if (++i >= s.size())
      return false;
    if (s[i] == 'u')
    {
      uint32_t c = hex(i + 1);
      i += 4;
      if (c >= 0xD800 && c < 0xDC00 && i + 6 < s.size() && s[i + 1] == '\\' && s[i + 2] == 'u')
        c = 0x10000 + ((c - 0xD800) << 10) + (hex(i + 3) - 0xDC00), i += 6;
      utf8(*out, c);
    }
    else
      *out += s[i] == 'n' || s[i] == 't' || s[i] == 'r' ? ' ' : s[i];
  }
  return false;
}

// Where KEY's value starts, from FROM on (strings skipped over properly). npos: it isn't there.
inline size_t valueOf(const std::string& s, const std::string& key, size_t from = 0)
{
  std::string got;
  for (size_t i = from; i < s.size();)
  {
    if (s[i] != '"')
    {
      ++i;
      continue;
    }
    size_t end = 0;
    if (!readString(s, i, &got, &end))
      return std::string::npos;
    i = s.find_first_not_of(" \r\n\t", end);
    if (i == std::string::npos)
      return i;
    if (s[i] == ':' && got == key)
      return s.find_first_not_of(" \r\n\t", i + 1);
  }
  return std::string::npos;
}

// Gemini's reply (generateContent), down to what the person says. FALSE when it isn't one.
inline bool read(const std::string& reply, Answer* a)
{
  const size_t from = valueOf(reply, "candidates");
  if (from == std::string::npos)
    return false;
  std::string text, part;
  for (size_t at = valueOf(reply, "text", from), end = 0; at != std::string::npos; at = valueOf(reply, "text", end))
  {
    if (!readString(reply, at, &part, &end))
      break;
    text += part;
  }
  size_t end = 0;
  const size_t heard = valueOf(text, "heard"), say = valueOf(text, "say"), order = valueOf(text, "order"), question = valueOf(text, "question");
  if (heard == std::string::npos || say == std::string::npos || !readString(text, heard, &a->heard, &end) || !readString(text, say, &a->say, &end))
    return false;
  a->order = order == std::string::npos ? -1 : std::atoi(text.c_str() + order);
  a->question = question == std::string::npos ? -1 : std::atoi(text.c_str() + question);
  return true;
}

// Seconds to leave a model alone after this answer. 429: over a limit (a day's, or a minute's). -1: the key is refused.
inline double rest(int status, const std::string& reply)
{
  if (status == 401 || status == 403 || (status == 400 && reply.find("API_KEY_INVALID") != std::string::npos))
    return -1;
  if (status == 429)
    return reply.find("PerDay") != std::string::npos ? 3 * 3600.0 : 45.0;
  if (status == 404)
    return 24 * 3600.0; // no such model (any more)
  return status == 200 ? 0.0 : 15.0;
}

inline bool looksLikeKey(const std::string& k)
{
  if (k.size() < 30 || k.size() > 200 || (k.compare(0, 4, "AIza") != 0 && k.compare(0, 3, "AQ.") != 0))
    return false;
  for (char c : k)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
      return false;
  return true;
}
} // namespace geminirules
