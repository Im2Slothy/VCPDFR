#include "piper.h"

#include "pipervoices.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace piper
{
namespace
{
constexpr ULONGLONG kSlowMs = 9000; // no line takes this long: it hangs
constexpr const char* kLine = "Okay. How can I help you?";

std::atomic<bool> g_on{true};
std::atomic<int> g_fails{0};
SRWLOCK g_lock = SRWLOCK_INIT; // one line at a time (everything below but g_job)
HANDLE g_process = nullptr, g_in = nullptr, g_out = nullptr;
std::atomic<HANDLE> g_job{nullptr}; // the program ends with this handle: also when the game crashes

std::wstring home()
{
  return core::dataDir() + L"\\piper";
}

bool there(const std::wstring& path)
{
  return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void shut(HANDLE& h)
{
  if (h)
    CloseHandle(h);
  h = nullptr;
}

void end()
{
  quit();
  shut(g_in);
  shut(g_out);
  shut(g_process);
}

bool start()
{
  if (g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT)
    return true;
  end();
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE childIn = nullptr, childOut = nullptr;
  if (!CreatePipe(&childIn, &g_in, &sa, 0) || !CreatePipe(&g_out, &childOut, &sa, 0))
  {
    shut(childIn);
    end();
    return false;
  }
  SetHandleInformation(g_in, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(g_out, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  // It gets these three handles and none of the game's.
  HANDLE give[] = {childIn, childOut, nul};
  STARTUPINFOEXW si{};
  si.StartupInfo.cb = sizeof(si);
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdInput = childIn;
  si.StartupInfo.hStdOutput = childOut;
  si.StartupInfo.hStdError = nul;
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> room(size);
  si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
  bool ok = nul != INVALID_HANDLE_VALUE && InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
  const bool list = ok;
  ok = ok && UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof(give), nullptr, nullptr);
  const HANDLE job = ok ? CreateJobObjectW(nullptr, nullptr) : nullptr;
  if (job)
  {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
  }
  PROCESS_INFORMATION pi{};
  const std::wstring dir = home(), exe = dir + L"\\piper.exe";
  // (Paths from its own folder: it can't read a user name with an accent in it.)
  std::wstring line = L"piper.exe -m voice.onnx --espeak_data espeak-ng-data --json-input -q";
  // A little above the game: one thread for half a second, and the answer comes in time even when the game wants it all.
  ok = ok && job &&
       CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, TRUE,
                      CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT | ABOVE_NORMAL_PRIORITY_CLASS,
                      nullptr, dir.c_str(), &si.StartupInfo, &pi);
  const DWORD why = ok ? 0 : GetLastError();
  if (list)
    DeleteProcThreadAttributeList(si.lpAttributeList);
  shut(childIn);
  shut(childOut);
  if (nul != INVALID_HANDLE_VALUE)
    CloseHandle(nul);
  if (ok && !AssignProcessToJobObject(job, pi.hProcess))
  {
    TerminateProcess(pi.hProcess, 1);
    ok = false;
  }
  if (pi.hThread)
  {
    if (ok)
      ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
  }
  g_process = pi.hProcess;
  g_job = job;
  if (!ok)
  {
    core::log("natural voices: the program didn't start (%lu)", why);
    end();
  }
  return ok;
}

std::string quoted(const std::string& s)
{
  std::string out;
  for (unsigned char c : s)
    if (c == '"' || c == '\\')
      out += '\\', out += char(c);
    else
      out += c < 0x20 ? ' ' : char(c);
  return out;
}

// The samples of a WAV file (16 bit, mono), a little quieter than full.
std::vector<float> samples(const std::wstring& path)
{
  std::vector<float> out;
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f)
    return out;
  std::string all;
  char buf[16384];
  for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;)
    all.append(buf, n);
  fclose(f);
  const size_t at = all.find("data");
  if (all.compare(0, 4, "RIFF") != 0 || at == std::string::npos || at + 8 >= all.size())
    return out;
  out.resize((all.size() - at - 8) / 2);
  for (size_t i = 0; i < out.size(); ++i)
  {
    int16_t v;
    std::memcpy(&v, all.data() + at + 8 + i * 2, 2);
    out[i] = float(v) / 32768.f * 0.8f;
  }
  return out;
}

// One line said into FILE (from its own folder). It writes the name back when it's done.
bool make(const std::string& text, int speaker, const std::string& file, const volatile long& stop)
{
  if (!start())
    return false;
  const std::string ask = "{\"text\":\"" + quoted(text) + "\",\"speaker_id\":" + std::to_string(speaker) +
                          ",\"output_file\":\"" + file + "\"}\n";
  DWORD n = 0;
  if (!WriteFile(g_in, ask.data(), DWORD(ask.size()), &n, nullptr) || n != ask.size())
    return false;
  const ULONGLONG till = GetTickCount64() + kSlowMs;
  while (!stop && GetTickCount64() < till)
  {
    DWORD waits = 0;
    if (!PeekNamedPipe(g_out, nullptr, 0, nullptr, &waits, nullptr))
      return false;
    if (!waits)
    {
      Sleep(5);
      continue;
    }
    char buf[256];
    if (!ReadFile(g_out, buf, sizeof(buf), &n, nullptr))
      return false;
    if (std::memchr(buf, '\n', n))
      return true;
  }
  return false;
}
} // namespace

void load(const core::Ini& ini)
{
  g_on = ini.geti("natural_voices", 1) != 0;
  retry();
}

void retry()
{
  g_fails = 0;
}

bool on()
{
  static const bool s_there = there(home() + L"\\piper.exe") && there(home() + L"\\voice.onnx");
  return s_there && g_on && g_fails < 3;
}

void quit()
{
  if (const HANDLE job = g_job.exchange(nullptr))
    CloseHandle(job);
}

std::vector<float> speak(const std::string& line, Who who, uint64_t seed, bool male, const volatile long& stop)
{
  std::string text = line;
  for (size_t at; (at = text.find("*hic*")) != std::string::npos;)
    text.erase(at, 5);
  if (!on() || text.find_first_not_of(" .!?,") == std::string::npos)
    return {};
  const int speaker = who == Who::Dispatcher ? kDispatcher
                      : who == Who::You ? (male ? kOfficerMan : kOfficerWoman)
                      : male ? kMen[size_t(seed % kMen.size())] : kWomen[size_t(seed % kWomen.size())];
  uint64_t h = 1469598103934665603ull;
  for (unsigned char c : core::fmt("piper|%d|", speaker) + text)
    h = (h ^ c) * 1099511628211ull;
  const std::wstring dir = core::dataDir() + L"\\voices";
  CreateDirectoryW(dir.c_str(), nullptr);
  wchar_t name[40];
  swprintf(name, 40, L"\\%016llx.pcm", static_cast<unsigned long long>(h));
  const std::wstring kept = dir + name, fresh = dir + L"\\piper.tmp";
  struct Turn
  {
    Turn() { AcquireSRWLockExclusive(&g_lock); }
    ~Turn() { ReleaseSRWLockExclusive(&g_lock); }
  } turn;
  if (stop)
    return {};
  if (std::vector<float> out = samples(kept); !out.empty())
    return out;
  const ULONGLONG since = GetTickCount64();
  std::vector<float> out;
  if (make(text, speaker, "../voices/piper.tmp", stop))
    out = samples(fresh);
  if (stop)
  {
    end();
    return {};
  }
  if (out.empty())
  {
    end(); // (a new one for the next line)
    ++g_fails;
    core::log("natural voices: a line failed after %llu ms%s", GetTickCount64() - since,
              g_fails >= 3 ? ": the Windows voices from now on" : "");
    return {};
  }
  g_fails = 0;
  MoveFileExW(fresh.c_str(), kept.c_str(), MOVEFILE_REPLACE_EXISTING);
  core::log("natural voices: %.1f s of speech by %d in %llu ms", double(out.size()) / 22050.0, speaker, GetTickCount64() - since);
  return out;
}

void wake(const volatile long& stop)
{
  // (Not from the disk: the point is that the program is up.)
  if (!on())
    return;
  AcquireSRWLockExclusive(&g_lock);
  const ULONGLONG since = GetTickCount64();
  const bool ok = !stop && make(kLine, kDispatcher, "../voices/piper.tmp", stop);
  ReleaseSRWLockExclusive(&g_lock);
  core::log("natural voices: %s, %d men and %d women, ready after %llu ms", ok ? "on" : "no answer yet", int(kMen.size()),
            int(kWomen.size()), GetTickCount64() - since);
}
}
