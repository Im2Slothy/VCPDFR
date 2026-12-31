#pragma once

// ViceHook's calls that are newer than the header VCPDFR is built with: looked up by name, nullptr when this ViceHook hasn't
// got it.

#include "core.h"

template <class Fn>
Fn vicehook(const char* name)
{
  const HMODULE h = GetModuleHandleA("ViceHook.dll");
  return h ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(h, name))) : nullptr;
}

// The game window's width over its height.
inline float aspect()
{
  RECT r{};
  const HWND w = GetForegroundWindow();
  return w && GetClientRect(w, &r) && r.bottom > 0 ? float(r.right) / float(r.bottom) : 16.f / 9.f;
}
