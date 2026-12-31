#include "audio.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>

namespace audio
{
namespace
{
constexpr int kFrames = 480;  // 10 ms a buffer
constexpr int kBuffers = 5;
constexpr DWORD kQuietAfter = 400; // ms without a frame of the game

SRWLOCK g_lock = SRWLOCK_INIT; // over g_mixer
mix::Mixer g_mixer;
volatile LONG g_stop = 0, g_running = 0, g_error = 0;
volatile LONG g_alive = 0;

struct Lock
{
  Lock() { AcquireSRWLockExclusive(&g_lock); }
  ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
};

struct Output
{
  HWAVEOUT device = nullptr;
  HANDLE ready = nullptr;
  WAVEHDR head[kBuffers] = {};
  int16_t data[kBuffers][kFrames * 2] = {};
  float mixed[kFrames * 2] = {};

  bool open()
  {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 2;
    f.nSamplesPerSec = DWORD(synth::kRate);
    f.wBitsPerSample = 16;
    f.nBlockAlign = 4;
    f.nAvgBytesPerSec = f.nSamplesPerSec * 4;
    const MMRESULT r =
        waveOutOpen(&device, WAVE_MAPPER, &f, reinterpret_cast<DWORD_PTR>(ready), 0, CALLBACK_EVENT);
    InterlockedExchange(&g_error, LONG(r));
    if (r != MMSYSERR_NOERROR)
    {
      device = nullptr;
      return false;
    }
    for (int i = 0; i < kBuffers; ++i)
    {
      head[i] = WAVEHDR{};
      head[i].lpData = reinterpret_cast<LPSTR>(data[i]);
      head[i].dwBufferLength = sizeof(data[i]);
      waveOutPrepareHeader(device, &head[i], sizeof(WAVEHDR));
      head[i].dwFlags |= WHDR_DONE;
    }
    return true;
  }

  void close()
  {
    if (!device)
      return;
    waveOutReset(device);
    for (WAVEHDR& h : head)
      waveOutUnprepareHeader(device, &h, sizeof(WAVEHDR));
    waveOutClose(device);
    device = nullptr;
  }

  // Fills every buffer that has been played. FALSE when the device is gone.
  bool feed()
  {
    for (int i = 0; i < kBuffers; ++i)
    {
      if (!(head[i].dwFlags & WHDR_DONE))
        continue;
      {
        Lock l;
        g_mixer.setActive(GetTickCount() - DWORD(g_alive) < kQuietAfter);
        g_mixer.render(mixed, kFrames);
      }
      for (int k = 0; k < kFrames * 2; ++k)
        data[i][k] = int16_t(std::max(-1.f, std::min(1.f, mixed[k])) * 32000.f);
      head[i].dwFlags &= ~DWORD(WHDR_DONE);
      const MMRESULT r = waveOutWrite(device, &head[i], sizeof(WAVEHDR));
      if (r != MMSYSERR_NOERROR)
      {
        InterlockedExchange(&g_error, LONG(r));
        return false;
      }
    }
    return true;
  }
};

// The thread keeps this module loaded and lets go of it as its very last step, so a reload never takes the code away
// under it.
DWORD WINAPI run(LPVOID self)
{
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  Output* out = new Output;
  out->ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  while (!g_stop && out->ready)
  {
    if (!out->device && !out->open())
    {
      // No sound device: looked for again every two seconds.
      for (int i = 0; i < 100 && !g_stop; ++i)
        Sleep(20);
      continue;
    }
    if (!out->feed())
      out->close();
    else
      WaitForSingleObject(out->ready, 20);
  }
  out->close();
  if (out->ready)
    CloseHandle(out->ready);
  delete out;
  InterlockedExchange(&g_running, 0);
  FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
  return 0;
}
}

void start()
{
#ifdef VCLS_TEST
  return; // the tests run without sound
#endif
  if (InterlockedCompareExchange(&g_running, 1, 0) != 0)
    return;
  alive();
  HMODULE self = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&run), &self))
  {
    InterlockedExchange(&g_running, 0);
    return;
  }
  HANDLE t = CreateThread(nullptr, 0, run, self, 0, nullptr);
  if (t)
    CloseHandle(t);
  else
  {
    FreeLibrary(self);
    InterlockedExchange(&g_running, 0);
  }
}

void stop()
{
  InterlockedExchange(&g_stop, 1);
}

void alive()
{
  InterlockedExchange(&g_alive, LONG(GetTickCount()));
}

void tone(int car, mix::Slot slot, const synth::ToneRef& t)
{
  Lock l;
  g_mixer.setTone(car, slot, t);
}

void place(int car, const mix::Place& p, bool atOnce)
{
  Lock l;
  g_mixer.setPlace(car, p, atOnce);
}

void click(synth::Click c, int style, float volume)
{
  Lock l;
  g_mixer.play(c, style, volume);
}

void volume(float sirens)
{
  Lock l;
  g_mixer.setVolume(sirens);
}

std::string problem()
{
  const LONG e = g_error;
  return e ? "Windows gives no sound device (error " + std::to_string(e) + ")" : std::string();
}
}
