// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstring>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace GlideWrapper {

namespace detail {
inline std::atomic<bool>& Win32DllProcessDetachingFlag() {
  static std::atomic<bool> detaching{false};
  return detaching;
}
}  // namespace detail

inline void MarkWin32DllProcessDetaching() {
  detail::Win32DllProcessDetachingFlag().store(true, std::memory_order_release);
}

inline void ResetWin32DllProcessDetachingForTest() {
  detail::Win32DllProcessDetachingFlag().store(false,
                                               std::memory_order_release);
}

inline bool IsWin32DllProcessDetaching() {
  return detail::Win32DllProcessDetachingFlag().load(std::memory_order_acquire);
}

// Returns true when joining a worker thread on Win32 would risk deadlocking
// under the OS loader lock: either during ExitProcess() (reported by
// RtlDllShutdownInProgress) or during FreeLibrary() -> DLL_PROCESS_DETACH
// (where RtlDllShutdownInProgress still returns 0 while loader_section is
// held, e.g. Quake III Arena's 3dfxVGL.dll unloading glide3x.dll without
// calling grGlideShutdown()).
inline bool ShouldDetachThreadOnWin32Teardown() {
  if (IsWin32DllProcessDetaching()) {
    return true;
  }
#if defined(_WIN32)
  using RtlShutdownFn = unsigned char(__stdcall*)();
  if (HMODULE ntdll = GetModuleHandleA("ntdll.dll")) {
    const FARPROC proc = GetProcAddress(ntdll, "RtlDllShutdownInProgress");
    if (proc) {
      RtlShutdownFn fn = nullptr;
      std::memcpy(&fn, &proc, sizeof(fn));
      if (fn() != 0) {
        return true;
      }
    }
  }
#endif
  return false;
}

}  // namespace GlideWrapper
