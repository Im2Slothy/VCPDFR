#include "pointer.h"

#include "core.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace pointer
{
namespace
{
std::atomic<ULONGLONG> g_until{0};  // shows until then
std::atomic<int> g_state{0};        // 0 not started, 1 starting, 2 up, -1 can't
std::atomic<bool> g_quit{false};
constexpr ULONGLONG kLast = 250;    // ms after the last show()

std::atomic<bool> g_lit{false};     // there's something under it

// ox_target's eye (Google's "visibility" icon) in its box of 24: a lens with a round hole and the pupil in it. 2: on the
// eye, 1: on the rim around it, 0: beside it.
constexpr float kMidY = 11.5f, kRim = 1.1f, kBox = 26.f; // (the box with room for the rim)

int at(float x, float y)
{
  static float lens[28][2];
  static bool made = false;
  if (!made)
  {
    static const float b[4][8] = {{12, 4, 7, 4, 2.73f, 7.11f, 1, 11.5f},
                                  {1, 11.5f, 2.73f, 15.89f, 7, 19, 12, 19},
                                  {12, 19, 17, 19, 21.27f, 15.89f, 23, 11.5f},
                                  {23, 11.5f, 21.27f, 7.11f, 17, 4, 12, 4}};
    for (int i = 0; i < 28; ++i)
    {
      const float* s = b[i / 7];
      const float t = float(i % 7) / 7.f, u = 1.f - t, w[4] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t};
      lens[i][0] = w[0] * s[0] + w[1] * s[2] + w[2] * s[4] + w[3] * s[6];
      lens[i][1] = w[0] * s[1] + w[1] * s[3] + w[2] * s[5] + w[3] * s[7];
    }
    made = true;
  }
  bool in = false;
  float near2 = 1e9f;
  for (int i = 0, j = 27; i < 28; j = i++)
  {
    const float xi = lens[i][0], yi = lens[i][1], xj = lens[j][0], yj = lens[j][1];
    if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi)
      in = !in;
    const float ex = xj - xi, ey = yj - yi, t = std::max(0.f, std::min(1.f, ((x - xi) * ex + (y - yi) * ey) / (ex * ex + ey * ey)));
    const float dx = x - xi - t * ex, dy = y - yi - t * ey;
    near2 = std::min(near2, dx * dx + dy * dy);
  }
  const float r = std::sqrt((x - 12.f) * (x - 12.f) + (y - kMidY) * (y - kMidY));
  if (!in)
    return near2 < kRim * kRim ? 1 : 0;
  return r < 3.f || r > 5.f ? 2 : r < 3.f + kRim * 0.6f || r > 5.f - kRim * 0.6f ? 1 : 0;
}

bool paint(HWND w, int size, bool lit)
{
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
  bi.bmiHeader.biWidth = size, bi.bmiHeader.biHeight = -size;
  bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32;
  uint32_t* px = nullptr;
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&px), nullptr, 0) : nullptr;
  bool ok = false;
  if (bmp && px)
  {
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x)
      {
        int rim = 0, eye = 0;
        for (int i = 0; i < 16; ++i) // 4 x 4 points a pixel: smooth sides
        {
          const int on = at((float(x) + (float(i % 4) + 0.5f) / 4.f) / float(size) * kBox - (kBox * 0.5f - 12.f),
                            (float(y) + (float(i / 4) + 0.5f) / 4.f) / float(size) * kBox - (kBox * 0.5f - kMidY));
          eye += on == 2, rim += on == 1;
        }
        // Black with a pale rim, so it shows on anything; the other way round over something you can pick.
        const float a = (float(eye) * (lit ? 1.f : 0.92f) + float(rim) * 0.75f) / 16.f;
        const float c = (lit ? float(eye) : float(rim) * 0.75f) / 16.f; // (colour times alpha)
        const uint32_t v = uint32_t(c * 255.f + 0.5f);
        px[y * size + x] = uint32_t(a * 255.f + 0.5f) << 24 | v << 16 | v << 8 | v;
      }
    HGDIOBJ was = SelectObject(dc, bmp);
    POINT from{0, 0};
    SIZE whole{size, size};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    ok = UpdateLayeredWindow(w, nullptr, nullptr, &whole, dc, &from, 0, &blend, ULW_ALPHA) != FALSE;
    SelectObject(dc, was);
  }
  if (bmp)
    DeleteObject(bmp);
  if (dc)
    DeleteDC(dc);
  return ok;
}

bool gameInFront(RECT* client)
{
  const HWND fg = GetForegroundWindow();
  DWORD pid = 0;
  if (fg)
    GetWindowThreadProcessId(fg, &pid);
  return fg && pid == GetCurrentProcessId() && GetClientRect(fg, client) && client->bottom > 0;
}

// Some launchers leave Windows' own arrow on over the game (Tequila does in places). While the eye is up it's taken off
// right after the game's window has set it, on the window's own thread: nobody else may change its cursor.
std::atomic<bool> g_bare{false};
HHOOK g_hook = nullptr;
HWND g_hooked = nullptr;

LRESULT CALLBACK afterCall(int code, WPARAM wp, LPARAM lp)
{
  if (code == HC_ACTION && g_bare && reinterpret_cast<const CWPRETSTRUCT*>(lp)->message == WM_SETCURSOR)
    SetCursor(nullptr);
  return CallNextHookEx(nullptr, code, wp, lp);
}

void again(HWND w) // have the window set its cursor now, not at the next move
{
  DWORD_PTR result = 0;
  SendMessageTimeoutW(w, WM_SETCURSOR, WPARAM(w), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE), SMTO_ABORTIFHUNG, 100, &result);
}

void bringBack()
{
  if (!g_hook)
    return;
  g_bare = false;
  if (IsWindow(g_hooked))
    again(g_hooked);
  UnhookWindowsHookEx(g_hook);
  g_hook = nullptr, g_hooked = nullptr;
}

void takeOff(HWND w, HMODULE self)
{
  if (g_hook && g_hooked == w)
    return;
  bringBack();
  g_hook = SetWindowsHookExW(WH_CALLWNDPROCRET, afterCall, self, GetWindowThreadProcessId(w, nullptr));
  if (!g_hook)
    return;
  g_hooked = w, g_bare = true;
  again(w);
}

void run(HMODULE self)
{
  // In real pixels, as the cursor's place is.
  using Dpi = HANDLE(WINAPI*)(HANDLE);
  if (auto fn = reinterpret_cast<Dpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext")))
    fn(reinterpret_cast<HANDLE>(LONG_PTR(-4))); // per monitor, version 2
  WNDCLASSW c{};
  c.lpfnWndProc = DefWindowProcW, c.hInstance = self, c.lpszClassName = L"VCPDFRPointer";
  UnregisterClassW(c.lpszClassName, self);
  RegisterClassW(&c);
  // Seen, never touched: clicks go through it and it never takes the focus from the game.
  HWND w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                           c.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, self, nullptr);
  g_state = w ? 2 : -1;
  int size = 0;
  bool shown = false, lit = false;
  while (w && !g_quit)
  {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
      DispatchMessageW(&m);
    RECT r{};
    POINT spot{};
    if (GetTickCount64() < g_until.load() && gameInFront(&r) && GetCursorPos(&spot))
    {
      const int want = std::max(26, int(float(r.bottom) * 0.030f));
      const bool light = g_lit;
      if ((want != size || light != lit) && paint(w, want, light))
        size = want, lit = light;
      CURSORINFO ci{sizeof(ci)};
      if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING))
        takeOff(GetForegroundWindow(), self);
      SetWindowPos(w, HWND_TOPMOST, spot.x - size / 2, spot.y - size / 2, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
      shown = true;
      Sleep(4);
    }
    else
    {
      if (shown)
        ShowWindow(w, SW_HIDE), bringBack(), shown = false;
      Sleep(15);
    }
  }
  bringBack();
  if (w)
    DestroyWindow(w);
  UnregisterClassW(c.lpszClassName, self);
}
} // namespace

bool show(bool lit)
{
  g_lit = lit;
  g_until = GetTickCount64() + kLast;
  if (g_state == 0 && !g_quit)
  {
    g_state = 1;
    // The thread holds this module until its last step, so a reload never unmaps code it's running (as voice.cpp's).
    HMODULE self = nullptr;
    HANDLE t = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&pointer::show), &self))
      t = CreateThread(
          nullptr, 0,
          [](LPVOID m) -> DWORD {
            run(static_cast<HMODULE>(m));
            FreeLibraryAndExitThread(static_cast<HMODULE>(m), 0);
            return 0;
          },
          self, 0, nullptr);
    if (t)
      CloseHandle(t);
    else
    {
      if (self)
        FreeLibrary(self);
      g_state = -1;
      core::log("pointer: no window for it, drawn on the overlay");
    }
  }
  return g_state == 2;
}

void hide()
{
  g_until = 0;
}

void shutdown()
{
  g_quit = true;
}
} // namespace pointer
