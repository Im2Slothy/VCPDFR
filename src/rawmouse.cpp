#include "rawmouse.h"

#include "core.h"

#include <atomic>
#include <cstring>

namespace rawmouse
{
namespace
{
using Read = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);

constexpr ULONGLONG kLast = 300; // ms after the last hold(): a stalled script never keeps the camera

std::atomic<ULONGLONG> g_until{0};
std::atomic<unsigned> g_kept{0};
std::atomic<int> g_inside{0};
std::atomic<int> g_dx{0}, g_dy{0};
std::atomic<Read> g_real{nullptr};
ULONG_PTR* g_slot = nullptr; // where the host keeps the function's address
int g_state = 0;             // 0 not tried, 1 in, -1 can't
LONG g_x = 0, g_y = 0;       // a tablet's or a remote desktop's place (they send where, not how far)

UINT WINAPI read(HRAWINPUT h, UINT what, LPVOID data, PUINT size, UINT header)
{
  ++g_inside;
  const UINT got = g_real.load()(h, what, data, size, header);
  if (got != UINT(-1) && data && what == RID_INPUT && got >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE))
  {
    RAWINPUT* in = static_cast<RAWINPUT*>(data);
    if (in->header.dwType == RIM_TYPEMOUSE)
    {
      RAWMOUSE& m = in->data.mouse;
      const bool place = (m.usFlags & MOUSE_MOVE_ABSOLUTE) != 0;
      if (GetTickCount64() < g_until.load())
      {
        if (m.lLastX || m.lLastY)
          ++g_kept;
        if (!place)
          g_dx += int(m.lLastX), g_dy += int(m.lLastY);
        m.lLastX = place ? g_x : 0, m.lLastY = place ? g_y : 0; // (the buttons and the wheel stay as they are)
      }
      else if (place)
        g_x = m.lLastX, g_y = m.lLastY;
    }
  }
  --g_inside;
  return got;
}

// The place in the host's import table that holds user32's GetRawInputData.
ULONG_PTR* find(HMODULE host)
{
  const auto base = reinterpret_cast<BYTE*>(host);
  const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE)
    return nullptr;
  const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (nt->Signature != IMAGE_NT_SIGNATURE || !dir.VirtualAddress)
    return nullptr;
  for (auto d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d)
  {
    if (!d->OriginalFirstThunk || _stricmp(reinterpret_cast<const char*>(base + d->Name), "user32.dll") != 0)
      continue;
    auto name = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk);
    auto slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
    for (; name->u1.AddressOfData; ++name, ++slot)
      if (!IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal) &&
          !std::strcmp(reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData)->Name, "GetRawInputData"))
        return reinterpret_cast<ULONG_PTR*>(&slot->u1.Function);
  }
  return nullptr;
}

bool put(ULONG_PTR to)
{
  DWORD was = 0;
  if (!VirtualProtect(g_slot, sizeof(*g_slot), PAGE_READWRITE, &was))
    return false;
  InterlockedExchange64(reinterpret_cast<volatile LONG64*>(g_slot), LONG64(to));
  VirtualProtect(g_slot, sizeof(*g_slot), was, &was);
  return true;
}
} // namespace

bool hold()
{
  if (g_state == 0)
  {
    g_slot = find(GetModuleHandleW(nullptr));
    if (g_slot && *g_slot)
      g_real = reinterpret_cast<Read>(*g_slot);
    g_state = g_real.load() && put(reinterpret_cast<ULONG_PTR>(&read)) ? 1 : -1;
    core::log(g_state == 1 ? "raw mouse: the camera can be held still" : "raw mouse: not read by the host: the camera may turn with the pointer");
  }
  if (g_state != 1)
    return false;
  g_until = GetTickCount64() + kLast;
  return true;
}

void release()
{
  g_until = 0;
}

void moved(int* dx, int* dy)
{
  *dx = g_dx.exchange(0), *dy = g_dy.exchange(0);
}

unsigned kept()
{
  return g_kept;
}

void shutdown()
{
  g_until = 0;
  if (g_state != 1)
    return;
  g_state = -1;
  HMODULE self = nullptr;
  if (*g_slot == reinterpret_cast<ULONG_PTR>(&read) && put(reinterpret_cast<ULONG_PTR>(g_real.load())))
  {
    for (int i = 0; i < 50 && g_inside.load() > 0; ++i) // whoever is in it now gets out first
      Sleep(1);
    Sleep(1);
  }
  else // someone else is in line behind it: it has to stay in memory
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&read), &self);
}
} // namespace rawmouse
