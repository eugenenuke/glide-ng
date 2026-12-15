#pragma once

#include <mutex>

namespace GlideWrapper {

// Temporarily releases m_mutex across NativeSurfaceHost calls that may
// synchronously invoke a foreign Win32 WndProc (e.g. SetWindowPos triggering
// WM_ACTIVATE / WM_SIZE -> grSstPassthruMode()) so re-entrant Glide calls
// cannot self-deadlock on m_mutex.
struct ScopedMutexUnlock {
  std::unique_lock<std::mutex>& lock;
  explicit ScopedMutexUnlock(std::unique_lock<std::mutex>& l) : lock(l) {
    lock.unlock();
  }
  ~ScopedMutexUnlock() { lock.lock(); }
};

}  // namespace GlideWrapper
