#include "gemini.h"

#include <mmsystem.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>

// (The tests talk to a stand-in on this computer.)
#ifndef GEMINI_HOST
#define GEMINI_HOST L"generativelanguage.googleapis.com"
#define GEMINI_PORT INTERNET_DEFAULT_HTTPS_PORT
#define GEMINI_FLAGS WINHTTP_FLAG_SECURE
#endif

namespace gemini
{
namespace
{
constexpr uint32_t kRate = 16000;
constexpr size_t kLongest = kRate * 15; // 15 s

struct Model
{
  std::string name;
  ULONGLONG restUntil = 0;
};
std::mutex g_mx;
std::string g_key;
std::vector<Model> g_models;
bool g_on = true, g_refused = false;
std::atomic<bool> g_quit{false};
std::atomic<int> g_workers{0};

// A thread that holds on to this module and lets go of it last (as the radio's).
bool detached(std::function<void()> fn)
{
  HMODULE self = nullptr;
  if (g_quit || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&gemini::tick), &self))
    return false;
  struct Job
  {
    std::function<void()> fn;
    HMODULE self;
  };
  Job* job = new Job{std::move(fn), self};
  ++g_workers;
  HANDLE t = CreateThread(
      nullptr, 0,
      [](LPVOID p) -> DWORD {
        Job* j = static_cast<Job*>(p);
        const HMODULE m = j->self;
        j->fn();
        delete j;
        --g_workers;
        FreeLibraryAndExitThread(m, 0);
        return 0;
      },
      job, 0, nullptr);
  if (!t)
  {
    delete job;
    --g_workers;
    FreeLibrary(self);
    return false;
  }
  CloseHandle(t);
  return true;
}

// ---- The microphone ----
struct Take
{
  std::atomic<bool> stop{false}, drop{false}, done{false};
  std::vector<int16_t> pcm; // read once done
};
std::shared_ptr<Take> g_take;

UINT deviceId(const std::string& name)
{
  for (UINT i = 0; i < waveInGetNumDevs(); ++i)
  {
    WAVEINCAPSW caps = {};
    if (waveInGetDevCapsW(i, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
      continue;
    char n[MAXPNAMELEN * 3] = {};
    WideCharToMultiByte(CP_UTF8, 0, caps.szPname, -1, n, int(sizeof(n)), nullptr, nullptr);
    if (n[0] && name.compare(0, std::string(n).size(), n) == 0) // (Windows cuts the name off after 31 letters here)
      return i;
  }
  return WAVE_MAPPER;
}

void recordTake(const std::shared_ptr<Take>& take, const std::string& device)
{
  WAVEFORMATEX f = {WAVE_FORMAT_PCM, 1, kRate, kRate * 2, 2, 16, 0};
  const HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  HWAVEIN in = nullptr;
  if (ev && waveInOpen(&in, deviceId(device), &f, DWORD_PTR(ev), 0, CALLBACK_EVENT) == MMSYSERR_NOERROR)
  {
    int16_t data[4][kRate / 20]; // 50 ms each
    WAVEHDR head[4] = {};
    for (int i = 0; i < 4; ++i)
    {
      head[i].lpData = reinterpret_cast<LPSTR>(data[i]);
      head[i].dwBufferLength = sizeof(data[i]);
      waveInPrepareHeader(in, &head[i], sizeof(WAVEHDR));
      waveInAddBuffer(in, &head[i], sizeof(WAVEHDR));
    }
    waveInStart(in);
    for (int next = 0; !take->stop && !g_quit && take->pcm.size() < kLongest;)
    {
      WaitForSingleObject(ev, 60);
      while (head[next].dwFlags & WHDR_DONE)
      {
        take->pcm.insert(take->pcm.end(), data[next], data[next] + head[next].dwBytesRecorded / 2);
        head[next].dwFlags &= ~DWORD(WHDR_DONE);
        head[next].dwBytesRecorded = 0;
        waveInAddBuffer(in, &head[next], sizeof(WAVEHDR));
        next = (next + 1) % 4;
      }
    }
    waveInReset(in);
    for (WAVEHDR& h : head)
      waveInUnprepareHeader(in, &h, sizeof(WAVEHDR));
    waveInClose(in);
  }
  if (ev)
    CloseHandle(ev);
  take->done = true;
}

// ---- Asking ----
std::wstring wide(const std::string& s)
{
  return std::wstring(s.begin(), s.end()); // (keys and model names: plain letters)
}

int post(const std::string& model, const std::string& key, const std::string& body, std::string* out)
{
  int status = 0;
  HINTERNET s = WinHttpOpen(L"VCPDFR", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!s)
    return 0;
  WinHttpSetTimeouts(s, 3000, 3000, 6000, 8000);
  HINTERNET c = WinHttpConnect(s, GEMINI_HOST, GEMINI_PORT, 0);
  const std::wstring path = L"/v1beta/models/" + wide(model) + L":generateContent";
  HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, GEMINI_FLAGS) : nullptr;
  const std::wstring headers = L"x-goog-api-key: " + wide(key) + L"\r\nContent-Type: application/json\r\n";
  if (r && WinHttpSendRequest(r, headers.c_str(), DWORD(-1), const_cast<char*>(body.data()), DWORD(body.size()), DWORD(body.size()), 0) &&
      WinHttpReceiveResponse(r, nullptr))
  {
    DWORD code = 0, len = sizeof(code);
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
    status = int(code);
    for (DWORD avail = 0; WinHttpQueryDataAvailable(r, &avail) && avail && out->size() < 1 << 20;)
    {
      std::string part(avail, '\0');
      DWORD got = 0;
      if (!WinHttpReadData(r, &part[0], avail, &got) || !got)
        break;
      out->append(part, 0, got);
    }
  }
  if (r)
    WinHttpCloseHandle(r);
  if (c)
    WinHttpCloseHandle(c);
  WinHttpCloseHandle(s);
  return status;
}

struct Done
{
  bool ok = false;
  geminirules::Answer answer;
  std::function<void(const geminirules::Answer*)> then;
};
std::vector<Done> g_done;
std::vector<std::string> g_say; // for the log and the corner of the screen, from the script thread
std::atomic<int> g_waiting{0};

void askNow(const std::shared_ptr<Take>& take, geminirules::Ask ask, std::function<void(const geminirules::Answer*)> then)
{
  Done d;
  d.then = std::move(then);
  for (int i = 0; !take->done && i < 100; ++i)
    Sleep(10);
  if (take->done)
    ask.pcm.swap(take->pcm);
  if (geminirules::speech(ask.pcm, kRate))
  {
    const std::string body = geminirules::body(ask);
    for (int tries = 0; tries < 3 && !g_quit; ++tries)
    {
      std::string key, model;
      {
        std::lock_guard<std::mutex> lock(g_mx);
        key = g_key;
        for (const Model& m : g_models)
          if (model.empty() && GetTickCount64() >= m.restUntil)
            model = m.name;
      }
      if (model.empty() || key.empty())
        break;
      std::string reply;
      const ULONGLONG from = GetTickCount64();
      const int status = post(model, key, body, &reply);
      const double rest = geminirules::rest(status, reply);
      d.ok = status == 200 && geminirules::read(reply, &d.answer);
      std::lock_guard<std::mutex> lock(g_mx);
      g_say.push_back(core::fmt("gemini: %s answered %d in %d ms%s", model.c_str(), status, int(GetTickCount64() - from),
                                d.ok || status != 200 ? "" : ", but not in a way that could be read"));
      if (rest < 0)
        g_refused = true;
      for (Model& m : g_models)
        if (m.name == model && rest > 0)
          m.restUntil = GetTickCount64() + ULONGLONG(rest * 1000);
      if (d.ok || rest < 0 || status == 200 || status == 0)
        break;
    }
  }
  std::lock_guard<std::mutex> lock(g_mx);
  g_done.push_back(std::move(d));
}
} // namespace

void load()
{
  core::Ini ini;
  ini.load(core::iniPath());
  std::lock_guard<std::mutex> lock(g_mx);
  const std::string key = ini.get("gemini_key");
  g_refused = g_refused && key == g_key;
  g_key = geminirules::looksLikeKey(key) ? key : std::string();
  g_on = ini.geti("gemini", 1) != 0;
  // Each has a free limit of its own: the second takes over when the first one's is used up.
  std::vector<std::string> names = {"gemini-3.5-flash-lite", "gemini-3.1-flash-lite"};
  const std::string own = ini.get("gemini_model");
  if (!own.empty() && own.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") == std::string::npos)
    names.insert(names.begin(), own);
  std::vector<Model> models;
  for (const std::string& n : names)
  {
    const auto had = std::find_if(g_models.begin(), g_models.end(), [&](const Model& m) { return m.name == n; });
    models.push_back({n, had == g_models.end() ? 0 : had->restUntil});
  }
  g_models.swap(models);
}

bool known()
{
  std::lock_guard<std::mutex> lock(g_mx);
  return !g_key.empty();
}

bool enabled()
{
  return g_on;
}

bool on()
{
  std::lock_guard<std::mutex> lock(g_mx);
  const ULONGLONG now = GetTickCount64();
  return g_on && !g_refused && !g_key.empty() && std::any_of(g_models.begin(), g_models.end(), [now](const Model& m) { return now >= m.restUntil; });
}

void enable(bool yes)
{
  g_on = yes;
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("gemini", yes ? 1 : 0);
  ini.save(core::iniPath());
}

std::string state()
{
  if (!known())
    return "No key";
  if (!g_on)
    return "OFF";
  {
    std::lock_guard<std::mutex> lock(g_mx);
    if (g_refused)
      return "Key refused";
  }
  return on() ? "ON" : "Used up for now";
}

bool keyFromClipboard()
{
  std::string key;
  if (OpenClipboard(nullptr))
  {
    if (const HANDLE h = GetClipboardData(CF_UNICODETEXT))
      if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h)))
      {
        for (size_t i = 0; w[i] && key.size() < 300; ++i)
          if (w[i] > L' ')
            key += w[i] < 127 ? char(w[i]) : '?';
        GlobalUnlock(h);
      }
    CloseClipboard();
  }
  if (!geminirules::looksLikeKey(key))
    return false;
  core::Ini ini;
  ini.load(core::iniPath());
  ini.set("gemini_key", key);
  ini.seti("gemini", 1);
  const bool saved = ini.save(core::iniPath());
  load();
  core::log("gemini: a key was set from the clipboard"); // (never what it is)
  return saved;
}

void record(const std::string& device)
{
  cancel();
  auto take = std::make_shared<Take>();
  if (detached([take, device] { recordTake(take, device); }))
    g_take = take;
}

void cancel()
{
  if (g_take)
    g_take->stop = true;
  g_take.reset();
}

bool send(geminirules::Ask ask, std::function<void(const geminirules::Answer*)> then)
{
  const std::shared_ptr<Take> take = g_take;
  cancel();
  if (!take)
    return false;
  ++g_waiting;
  if (detached([take, ask, then] { askNow(take, ask, then); }))
    return true;
  --g_waiting;
  return false;
}

bool waiting()
{
  return g_waiting > 0;
}

void tick()
{
  std::vector<Done> done;
  std::vector<std::string> say;
  bool refused = false;
  {
    std::lock_guard<std::mutex> lock(g_mx);
    done.swap(g_done);
    say.swap(g_say);
    refused = g_refused;
  }
  for (const std::string& s : say)
    core::log("%s", s.c_str());
  static bool s_told = false;
  if (refused && !s_told)
    core::notify("Google didn't accept your Gemini key. Copy it again and set it in Settings.");
  s_told = refused;
  for (Done& d : done)
  {
    --g_waiting;
    d.then(d.ok ? &d.answer : nullptr);
  }
}

void shutdown(bool wait)
{
  g_quit = true;
  cancel();
  for (int waited = 0; wait && g_workers > 0 && waited < 1500; waited += 10)
    Sleep(10);
}
} // namespace gemini
