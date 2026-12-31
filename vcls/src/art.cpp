#include "art.h"
#include "config.h"
#include "decode.h"
#include "game.h"
#include "synth.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace art
{
namespace
{
int g_background = -1;
int g_pictures[2][kParts][2];
bool g_ready = false;
int g_head[2][head::kPictures];
bool g_headReady = false;

struct Bytes
{
  const uint8_t* data = nullptr;
  DWORD size = 0;
};

Bytes carried(const std::string& name)
{
  const HRSRC r = FindResourceA(g_module, name.c_str(), MAKEINTRESOURCEA(10)); // RT_RCDATA
  const HGLOBAL h = r ? LoadResource(g_module, r) : nullptr;
  Bytes b;
  if (h)
    b.data = static_cast<const uint8_t*>(LockResource(h)), b.size = SizeofResource(g_module, r);
  return b;
}

bool there(const std::wstring& path)
{
  return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool same(const std::wstring& path, const Bytes& b)
{
  std::vector<uint8_t> was(size_t(b.size) + 1);
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f)
    return false;
  const size_t n = std::fread(was.data(), 1, was.size(), f);
  std::fclose(f);
  return b.data && n == b.size && std::memcmp(was.data(), b.data, n) == 0;
}

// OURS: not one to be changed by hand, so an older VCLS's is replaced.
int texture(const std::string& name, const std::wstring& path, bool ours = false)
{
  const Bytes b = carried(name);
  if (!there(path) || (ours && !same(path, b)))
  {
    FILE* f = b.data ? _wfopen(path.c_str(), L"wb") : nullptr;
    if (!f)
      return -1;
    const bool ok = std::fwrite(b.data, 1, b.size, f) == b.size;
    if (std::fclose(f) != 0 || !ok)
    {
      DeleteFileW(path.c_str()); // half a picture, just made here
      return -1;
    }
  }
  std::string u(size_t(WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, &u[0], int(u.size()), nullptr, nullptr);
  return createTexture(u.c_str());
}

void loadHead(const std::wstring& folder)
{
  CreateDirectoryW(folder.c_str(), nullptr);
  g_headReady = true;
  for (int big = 0; big < 2; ++big)
  {
    const std::wstring in = folder + (big ? L"big\\" : L"small\\");
    CreateDirectoryW(in.c_str(), nullptr);
    for (int i = 0; i < head::kPictures; ++i)
    {
      const std::string name = head::kPicture[i].name;
      std::string id = std::string(big ? "HEAD_BIG_" : "HEAD_SMALL_") + name;
      for (char& c : id)
        if (c >= 'a' && c <= 'z')
          c = char(c - 32);
      const std::wstring yours = folder + L"logo.png";
      const bool mine = i != head::Logo || !there(yours);
      g_head[big][i] = mine ? texture(id, in + std::wstring(name.begin(), name.end()) + L".png", true) : texture(id, yours);
      g_headReady = g_headReady && g_head[big][i] >= 0;
    }
  }
  if (!g_headReady)
    game::log("the control head's pictures can't be used: Luxart's panel is shown");
}

void loadSounds()
{
  using synth::Click;
  // Luxart's own volume for each, next to the 0.5 of its louder ones; its reminders are heard at VCLS's lower volume
  // for those.
  struct Sound
  {
    Click click;
    const char* name;
    float gain;
    bool everyStyle; // the same in all of them
  };
  static const Sound kSounds[] = {{Click::LightsOn, "ON", 1.f, false},
                                  {Click::LightsOff, "OFF", 1.4f, false},
                                  {Click::Up, "UPGRADE", 1.f, false},
                                  {Click::Down, "DOWNGRADE", 1.4f, false},
                                  {Click::Press, "PRESS", 1.f, false},
                                  {Click::Release, "RELEASE", 1.f, false},
                                  {Click::Reminder, "REMINDER", 0.35f, false},
                                  {Click::Lock, "KEY_LOCK", 0.5f, true},
                                  {Click::LockedPress, "LOCKED_PRESS", 0.6f, true},
                                  {Click::HazardOn, "HAZARDS_ON", 0.25f, true},
                                  {Click::HazardOff, "HAZARDS_OFF", 0.25f, true}};
  static const char* const kStyles[synth::kRecorded] = {"SSP2000", "SSP3000", "CENCOM", "ST300"};
  int missing = 0;
  for (int style = 0; style < synth::kRecorded; ++style)
    for (const Sound& s : kSounds)
    {
      const Bytes b = carried(s.everyStyle ? std::string(s.name) : std::string(kStyles[style]) + "_" + s.name);
      std::string why;
      auto got = b.data ? decode::read("click", std::vector<uint8_t>(b.data, b.data + b.size), &why)
                        : std::vector<decode::Sound>{};
      if (got.empty() && b.data && s.click == Click::Release)
      {
        // Two of the four have 2 ms of nothing here: letting go makes no sound.
        synth::setClick(style, s.click, std::vector<float>(64, 0.f));
        continue;
      }
      if (got.empty())
      {
        ++missing;
        continue;
      }
      for (float& x : got[0].samples)
        x *= s.gain;
      synth::setClick(style, s.click, std::move(got[0].samples));
    }
  if (missing)
    game::log("%d button sound(s) can't be read: VCLS makes its own there", missing);
}
}

void loadSirens()
{
  for (const char* id : {"wail", "yelp", "pierce", "airhorn"})
  {
    const Bytes b = carried(std::string("SIREN_") + id);
    std::string why = "not in the plugin";
    auto got = b.data ? decode::read("siren", std::vector<uint8_t>(b.data, b.data + b.size), &why) : std::vector<decode::Sound>{};
    if (got.empty())
      game::log("the recording of the %s can't be used, VCLS makes its own: %s", id, why.c_str());
    else
      config::setRecording(id, std::move(got[0].samples));
  }
}

void load(const std::wstring& folder)
{
  CreateDirectoryW(folder.c_str(), nullptr);
  loadHead(folder + L"head\\");
  static const char* const kNames[kParts] = {"siren", "horn", "tkd", "lock", "slide", "ta"};
  auto upper = [](std::string s) {
    for (char& c : s)
      if (c >= 'a' && c <= 'z')
        c = char(c - 32);
    return s;
  };
  g_background = texture("BACKGROUND", folder + L"background.png");
  g_ready = g_background >= 0;
  for (int night = 0; night < 2; ++night)
  {
    const std::string when = night ? "night" : "day";
    CreateDirectoryW((folder + std::wstring(when.begin(), when.end())).c_str(), nullptr);
    for (int p = 0; p < kParts; ++p)
      for (int on = 0; on < 2; ++on)
      {
        if (p == Strip && on)
        {
          g_pictures[night][p][1] = g_pictures[night][p][0];
          continue;
        }
        const std::string name = std::string(kNames[p]) + (on ? "_on" : "_off");
        const std::string file = when + "\\" + name + (p == Strip ? ".gif" : ".png");
        const int id = texture(upper(when + "_" + name), folder + std::wstring(file.begin(), file.end()));
        g_pictures[night][p][on] = id;
        g_ready = g_ready && id >= 0;
      }
  }
  if (!g_ready)
    game::log("Luxart's panel pictures can't be used: the panel with the readout is shown");
  loadSounds();
}

bool headReady()
{
  return g_headReady;
}

int head(head::Id id, bool big)
{
  return g_head[big][id];
}

bool ready()
{
  return g_ready;
}

int background()
{
  return g_background;
}

int picture(Part p, bool night, bool on)
{
  return g_pictures[night][p][on];
}
}
