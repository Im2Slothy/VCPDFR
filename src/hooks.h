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
