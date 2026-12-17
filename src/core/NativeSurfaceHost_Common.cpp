#include "core/NativeSurfaceHost.h"

#if !defined(_WIN32)
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <SDL2/SDL_version.h>
#else
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "core/Logger.h"

namespace GlideWrapper {

namespace {

#if !defined(_WIN32)
// Keep SDL_INIT_VIDEO alive across StandaloneSDL2 open/close cycles (e.g.,
// test27.exe) so Wayland/libdecor-gtk does not repeatedly tear down and
// re-initialize GTK on every grSstWinClose()/grSstWinOpen(), while still
// shutting down cleanly on process exit or library unload.
struct SdlVideoLifetimeGuard {
  bool ownedByUs = false;
  ~SdlVideoLifetimeGuard() {
    if (ownedByUs && SDL_WasInit(SDL_INIT_VIDEO) != 0) {
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
  }
};
SdlVideoLifetimeGuard g_sdlVideoGuard;
#endif

std::atomic<bool> g_autoSplashActive{false};

}  // namespace

NativeSurfaceHost::~NativeSurfaceHost() { Detach(); }

void NativeSurfaceHost::SetAutoSplashActive(bool active) {
  g_autoSplashActive.store(active, std::memory_order_release);
}

bool NativeSurfaceHost::IsAutoSplashActive() {
  return g_autoSplashActive.load(std::memory_order_acquire);
}

const char* NativeSurfaceHost::ModeToString(Mode mode) {
  switch (mode) {
    case Mode::Detached:
      return "Detached";
    case Mode::Headless:
      return "Headless";
    case Mode::StandaloneSDL2:
      return "StandaloneSDL2";
    case Mode::X11Child:
      return "X11Child";
    case Mode::WaylandSubsurface:
      return "WaylandSubsurface";
    case Mode::Win32Window:
      return "Win32Window";
    case Mode::Win32Embedded:
      return "Win32Embedded";
  }
  return "Unknown";
}

PresentRect NativeSurfaceHost::ComputePresentRect(uint32_t guestW,
                                                  uint32_t guestH,
                                                  uint32_t hostW,
                                                  uint32_t hostH,
                                                  bool preserveAspect) {
  if (hostW == 0 || hostH == 0) {
    return PresentRect{0, 0, 0, 0};
  }
  if (!preserveAspect || guestW == 0 || guestH == 0) {
    return PresentRect{0, 0, hostW, hostH};
  }

  const uint64_t hostAspectTimesGuestH =
      static_cast<uint64_t>(hostW) * static_cast<uint64_t>(guestH);
  const uint64_t guestAspectTimesHostH =
      static_cast<uint64_t>(guestW) * static_cast<uint64_t>(hostH);

  if (hostAspectTimesGuestH > guestAspectTimesHostH) {
    // Host is wider than guest -> pillarbox (black bars left & right).
    uint64_t scaledW =
        (static_cast<uint64_t>(hostH) * static_cast<uint64_t>(guestW) +
         guestH / 2) /
        guestH;
    scaledW = std::clamp<uint64_t>(scaledW, 1, hostW);
    const uint32_t rectW = static_cast<uint32_t>(scaledW);
    const int32_t offsetX = static_cast<int32_t>((hostW - rectW) / 2);
    return PresentRect{offsetX, 0, rectW, hostH};
  }

  if (hostAspectTimesGuestH < guestAspectTimesHostH) {
    // Host is taller than guest -> letterbox (black bars top & bottom).
    uint64_t scaledH =
        (static_cast<uint64_t>(hostW) * static_cast<uint64_t>(guestH) +
         guestW / 2) /
        guestW;
    scaledH = std::clamp<uint64_t>(scaledH, 1, hostH);
    const uint32_t rectH = static_cast<uint32_t>(scaledH);
    const int32_t offsetY = static_cast<int32_t>((hostH - rectH) / 2);
    return PresentRect{0, offsetY, hostW, rectH};
  }

  // Exact aspect-ratio match.
  return PresentRect{0, 0, hostW, hostH};
}

void NativeSurfaceHost::MapHostPointToGuest(int32_t hostX, int32_t hostY,
                                            uint32_t guestW, uint32_t guestH,
                                            uint32_t hostW, uint32_t hostH,
                                            int32_t& outGuestX,
                                            int32_t& outGuestY,
                                            bool preserveAspect) {
  if (guestW == 0 || guestH == 0 || hostW == 0 || hostH == 0) {
    outGuestX = hostX;
    outGuestY = hostY;
    return;
  }
  const PresentRect dst =
      ComputePresentRect(guestW, guestH, hostW, hostH, preserveAspect);
  if (dst.width == 0 || dst.height == 0) {
    outGuestX = hostX;
    outGuestY = hostY;
    return;
  }
  if (dst.x == 0 && dst.y == 0 && dst.width == guestW &&
      dst.height == guestH) {
    outGuestX = hostX;
    outGuestY = hostY;
    return;
  }
  const int64_t relX = static_cast<int64_t>(hostX) - dst.x;
  const int64_t relY = static_cast<int64_t>(hostY) - dst.y;
  const int64_t maxX = static_cast<int64_t>(guestW) - 1;
  const int64_t maxY = static_cast<int64_t>(guestH) - 1;
  const int64_t gx =
      (relX <= 0)
          ? 0
          : (relX >= static_cast<int64_t>(dst.width)
                 ? maxX
                 : (relX * static_cast<int64_t>(guestW)) /
                       static_cast<int64_t>(dst.width));
  const int64_t gy =
      (relY <= 0)
          ? 0
          : (relY >= static_cast<int64_t>(dst.height)
                 ? maxY
                 : (relY * static_cast<int64_t>(guestH)) /
                       static_cast<int64_t>(dst.height));
  outGuestX = static_cast<int32_t>(std::clamp<int64_t>(gx, 0, maxX));
  outGuestY = static_cast<int32_t>(std::clamp<int64_t>(gy, 0, maxY));
}

bool NativeSurfaceHost::ShouldSuppressWin32DeactivateBounce(
    uint32_t msg, uintptr_t wParam, intptr_t& outResult) {
  constexpr uint32_t kWmActivate = 0x0006u;
  constexpr uint32_t kWmKillFocus = 0x0008u;
  constexpr uint32_t kWmActivateApp = 0x001Cu;
  constexpr uint32_t kWmNcActivate = 0x0086u;
  constexpr uintptr_t kWaInactive = 0u;
#if defined(_WIN32)
  static_assert(kWmActivate == WM_ACTIVATE, "WM_ACTIVATE mismatch");
  static_assert(kWmKillFocus == WM_KILLFOCUS, "WM_KILLFOCUS mismatch");
  static_assert(kWmActivateApp == WM_ACTIVATEAPP, "WM_ACTIVATEAPP mismatch");
  static_assert(kWmNcActivate == WM_NCACTIVATE, "WM_NCACTIVATE mismatch");
  static_assert(kWaInactive == WA_INACTIVE, "WA_INACTIVE mismatch");
#endif
  switch (msg) {
    case kWmActivateApp:
      if (wParam == 0u) {
        outResult = 0;
        return true;
      }
      return false;
    case kWmKillFocus:
      outResult = 0;
      return true;
    case kWmActivate:
      if ((wParam & 0xFFFFu) == kWaInactive) {
        outResult = 0;
        return true;
      }
      return false;
    case kWmNcActivate:
      if (wParam == 0u) {
        outResult = 1;
        return true;
      }
      return false;
    default:
      return false;
  }
}

bool NativeSurfaceHost::ShouldForceWin32SwpNoActivate(bool inDeactivating,
                                                      uintptr_t hwndInsertAfter,
                                                      uint32_t swpFlags) {
  constexpr uint32_t kSwpNoZOrder = 0x0004u;
  constexpr uint32_t kSwpNoActivate = 0x0010u;
  constexpr uintptr_t kHwndBottom = 1u;
#if defined(_WIN32)
  static_assert(kSwpNoZOrder == SWP_NOZORDER, "SWP_NOZORDER mismatch");
  static_assert(kSwpNoActivate == SWP_NOACTIVATE, "SWP_NOACTIVATE mismatch");
#endif
  if ((swpFlags & kSwpNoActivate) != 0u) {
    return false;
  }
  if (inDeactivating) {
    return true;
  }
  return (swpFlags & kSwpNoZOrder) == 0u && hwndInsertAfter == kHwndBottom;
}

void NativeSurfaceHost::ComputeRestoredWin32Styles(
    uint32_t savedStyle, uint32_t savedExStyle, uint32_t curStyle,
    uint32_t curExStyle, bool forceDropTopmost, uint32_t& outStyle,
    uint32_t& outExStyle) {
  constexpr uint32_t kLiveStyleMask =
      0x10000000u /* WS_VISIBLE */ | 0x20000000u /* WS_MINIMIZE */ |
      0x08000000u /* WS_DISABLED */;
  constexpr uint32_t kWsExTopmost = 0x00000008u;
#if defined(_WIN32)
  static_assert(kLiveStyleMask == (WS_VISIBLE | WS_MINIMIZE | WS_DISABLED),
                "Live style mask mismatch");
  static_assert(kWsExTopmost == WS_EX_TOPMOST, "WS_EX_TOPMOST mismatch");
#endif
  outStyle = (savedStyle & ~kLiveStyleMask) | (curStyle & kLiveStyleMask);
  const uint32_t liveTopmost =
      forceDropTopmost ? 0u : (curExStyle & kWsExTopmost);
  outExStyle = (savedExStyle & ~kWsExTopmost) | liveTopmost;
}

bool NativeSurfaceHost::ShouldSuppressWin32ClientCursor(
    bool fullscreenActive, bool passthruSuspended, uint32_t hitTest) {
  constexpr uint32_t kWin32HtClient = 1u;
#if defined(_WIN32)
  static_assert(kWin32HtClient == HTCLIENT, "HTCLIENT mismatch");
#endif
  return fullscreenActive && !passthruSuspended && hitTest == kWin32HtClient;
}

bool NativeSurfaceHost::ShouldUseWin32OverlayWindow(
    bool isolateGpuSurface, bool parentOnCurrentThread,
    bool parentIsTopLevel, bool parentVisible) {
  return isolateGpuSurface && parentOnCurrentThread && parentIsTopLevel &&
         parentVisible;
}

uint32_t NativeSurfaceHost::ComputeWin32OverlayExStyle(bool parentTopmost) {
  constexpr uint32_t kWin32WsExNoParentNotify = 0x00000004u;
  constexpr uint32_t kWin32WsExTopmost = 0x00000008u;
  constexpr uint32_t kWin32WsExTransparent = 0x00000020u;
  constexpr uint32_t kWin32WsExToolWindow = 0x00000080u;
  constexpr uint32_t kWin32WsExNoActivate = 0x08000000u;
#if defined(_WIN32)
  static_assert(kWin32WsExNoParentNotify == WS_EX_NOPARENTNOTIFY,
                "WS_EX_NOPARENTNOTIFY mismatch");
  static_assert(kWin32WsExTopmost == WS_EX_TOPMOST, "WS_EX_TOPMOST mismatch");
  static_assert(kWin32WsExTransparent == WS_EX_TRANSPARENT,
                "WS_EX_TRANSPARENT mismatch");
  static_assert(kWin32WsExToolWindow == WS_EX_TOOLWINDOW,
                "WS_EX_TOOLWINDOW mismatch");
  static_assert(kWin32WsExNoActivate == WS_EX_NOACTIVATE,
                "WS_EX_NOACTIVATE mismatch");
#endif
  return kWin32WsExToolWindow | kWin32WsExNoActivate | kWin32WsExTransparent |
         kWin32WsExNoParentNotify |
         (parentTopmost ? kWin32WsExTopmost : 0u);
}

bool NativeSurfaceHost::ShouldRestackWin32OverlayAboveOwner(bool wasVisible,
                                                            bool sameTopmost,
                                                            bool forceRestack) {
  return !wasVisible || !sameTopmost || forceRestack;
}

bool NativeSurfaceHost::ShouldRedirectWin32OverlayFocus(
    bool overlayHasFocusOrActivation, bool parentUsableForFocus,
    bool passthruSuspended) {
  return overlayHasFocusOrActivation && parentUsableForFocus &&
         !passthruSuspended;
}

bool NativeSurfaceHost::IsWin32OverlayForwardedInputMessage(uint32_t msg) {
  constexpr uint32_t kWin32WmKeyDown = 0x0100u;
  constexpr uint32_t kWin32WmKeyUp = 0x0101u;
  constexpr uint32_t kWin32WmChar = 0x0102u;
  constexpr uint32_t kWin32WmDeadChar = 0x0103u;
  constexpr uint32_t kWin32WmSysKeyDown = 0x0104u;
  constexpr uint32_t kWin32WmSysKeyUp = 0x0105u;
  constexpr uint32_t kWin32WmSysChar = 0x0106u;
  constexpr uint32_t kWin32WmSysDeadChar = 0x0107u;
#if defined(_WIN32)
  static_assert(kWin32WmKeyDown == WM_KEYDOWN, "WM_KEYDOWN mismatch");
  static_assert(kWin32WmKeyUp == WM_KEYUP, "WM_KEYUP mismatch");
  static_assert(kWin32WmChar == WM_CHAR, "WM_CHAR mismatch");
  static_assert(kWin32WmDeadChar == WM_DEADCHAR, "WM_DEADCHAR mismatch");
  static_assert(kWin32WmSysKeyDown == WM_SYSKEYDOWN, "WM_SYSKEYDOWN mismatch");
  static_assert(kWin32WmSysKeyUp == WM_SYSKEYUP, "WM_SYSKEYUP mismatch");
  static_assert(kWin32WmSysChar == WM_SYSCHAR, "WM_SYSCHAR mismatch");
  static_assert(kWin32WmSysDeadChar == WM_SYSDEADCHAR,
                "WM_SYSDEADCHAR mismatch");
#endif
  switch (msg) {
    case kWin32WmKeyDown:
    case kWin32WmKeyUp:
    case kWin32WmChar:
    case kWin32WmDeadChar:
    case kWin32WmSysKeyDown:
    case kWin32WmSysKeyUp:
    case kWin32WmSysChar:
    case kWin32WmSysDeadChar:
      return true;
    default:
      return false;
  }
}

bool NativeSurfaceHost::ShouldSuppressWin32OverlayDeactivation(
    uint32_t msg, uintptr_t wParam, uintptr_t lParam, uintptr_t overlayHwnd,
    intptr_t& outResult) {
  if (overlayHwnd == 0u) {
    return false;
  }
  constexpr uint32_t kWin32WmNcActivate = 0x0086u;
  constexpr uint32_t kWin32WmActivate = 0x0006u;
  constexpr uint32_t kWin32WmKillFocus = 0x0008u;
  constexpr uintptr_t kWin32WaInactive = 0u;
#if defined(_WIN32)
  static_assert(kWin32WmNcActivate == WM_NCACTIVATE, "WM_NCACTIVATE mismatch");
  static_assert(kWin32WmActivate == WM_ACTIVATE, "WM_ACTIVATE mismatch");
  static_assert(kWin32WmKillFocus == WM_KILLFOCUS, "WM_KILLFOCUS mismatch");
  static_assert(kWin32WaInactive == WA_INACTIVE, "WA_INACTIVE mismatch");
#endif
  if (msg == kWin32WmNcActivate && wParam == 0u && lParam == overlayHwnd) {
    outResult = 1;
    return true;
  }
  if (msg == kWin32WmActivate && (wParam & 0xFFFFu) == kWin32WaInactive &&
      lParam == overlayHwnd) {
    outResult = 0;
    return true;
  }
  if (msg == kWin32WmKillFocus && wParam == overlayHwnd) {
    outResult = 0;
    return true;
  }
  return false;
}

bool NativeSurfaceHost::ShouldPinWin32ModuleOnSubclassDetach(
    bool entryFound, bool hwndAlive, bool origProcValid, uintptr_t curProc,
    uintptr_t ourProc) {
  return entryFound && hwndAlive && origProcValid && curProc != 0u &&
         ourProc != 0u && curProc != ourProc;
}

bool NativeSurfaceHost::ShouldRestoreWin32DisplayMode(
    bool restoreEnabled, bool fullscreen, uint32_t currentMonW,
    uint32_t currentMonH, uint32_t guestW, uint32_t guestH,
    uint32_t initialMonW, uint32_t initialMonH, uint32_t registryMonW,
    uint32_t registryMonH) {
  if (!restoreEnabled || !fullscreen || currentMonW == 0u ||
      currentMonH == 0u) {
    return false;
  }
  if (guestW > currentMonW || guestH > currentMonH) {
    return true;
  }
  if (initialMonW > 0u && initialMonH > 0u &&
      (currentMonW < initialMonW || currentMonH < initialMonH)) {
    return true;
  }
  if (registryMonW > 0u && registryMonH > 0u &&
      (currentMonW < registryMonW || currentMonH < registryMonH)) {
    return true;
  }
  return false;
}

bool NativeSurfaceHost::Attach(void* hostHandle, uint32_t guestW,
                               uint32_t guestH, bool /*windowed*/,
                               bool forceNoWindow, const std::string& title,
                               uint32_t extraSdlWindowFlags,
                               uint32_t windowScale, bool fullscreen,
                               bool isolateWin32GpuSurface,
                               bool restoreWin32DisplayMode) {
  if (IsAttached()) {
    Detach();
  }

  m_guestWidth = (guestW > 0) ? guestW : 640;
  m_guestHeight = (guestH > 0) ? guestH : 480;
  m_quitRequested = false;
  m_fullscreen = fullscreen;
  m_win32RestoreDisplayMode = restoreWin32DisplayMode;

  if (forceNoWindow) {
    m_mode = Mode::Headless;
    m_pixelWidth = m_guestWidth;
    m_pixelHeight = m_guestHeight;
    GLIDE_LOG(INFO, "WSI",
              "NativeSurfaceHost attached in Headless mode ("
                  << m_guestWidth << "x" << m_guestHeight << ").");
    return true;
  }

  if (hostHandle == nullptr) {
#if defined(_WIN32)
    (void)extraSdlWindowFlags;
    return AttachWin32Auto(title, windowScale, isolateWin32GpuSurface);
#else
    (void)isolateWin32GpuSurface;
    return AttachStandaloneSDL2(m_guestWidth, m_guestHeight, title,
                                extraSdlWindowFlags, windowScale);
#endif
  }

#if defined(_WIN32)
  (void)extraSdlWindowFlags;
  if (AttachWin32Embedded(hostHandle, isolateWin32GpuSurface)) {
    return true;
  }
  GLIDE_LOG(WARN, "WSI",
            "NativeSurfaceHost: foreign Win32 handle "
                << hostHandle
                << " is not a valid HWND; falling back to standalone Win32 window.");
  return AttachWin32Standalone(m_guestWidth, m_guestHeight, title, windowScale);
#endif

#if defined(__unix__) && !defined(__APPLE__)
  // Safely probe live SDL2 windows without blindly dereferencing hostHandle
  // (which may be a numeric X11 Window XID).
  if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
    const char* videoDriver = SDL_GetCurrentVideoDriver();
    const bool isWaylandDriver =
        (videoDriver != nullptr && std::strcmp(videoDriver, "wayland") == 0);

    for (Uint32 id = 1; id <= 64; ++id) {
      SDL_Window* candidate = SDL_GetWindowFromID(id);
      if (!candidate) {
        continue;
      }

      SDL_SysWMinfo wmi{};
      SDL_VERSION(&wmi.version);
      if (!SDL_GetWindowWMInfo(candidate, &wmi)) {
        continue;
      }

      if (static_cast<void*>(candidate) == hostHandle) {
        if (wmi.subsystem == SDL_SYSWM_X11) {
          GLIDE_LOG(INFO, "WSI",
                    "Resolved host SDL_Window* "
                        << hostHandle << " -> X11 Window 0x" << std::hex
                        << static_cast<unsigned long>(wmi.info.x11.window)
                        << std::dec);
          return AttachX11Child(
              static_cast<unsigned long>(wmi.info.x11.window));
        }
        if (wmi.subsystem == SDL_SYSWM_WAYLAND) {
          GLIDE_LOG(INFO, "WSI",
                    "Resolved host SDL_Window* "
                        << hostHandle << " -> Wayland surface "
                        << wmi.info.wl.surface);
          return AttachWaylandSubsurface(wmi.info.wl.display,
                                         wmi.info.wl.surface, candidate);
        }
      } else if (isWaylandDriver && wmi.subsystem == SDL_SYSWM_WAYLAND &&
                 static_cast<void*>(wmi.info.wl.surface) == hostHandle) {
        // DOSBox-X statWMInfo() union alias on native Wayland:
        // wmi.info.x11.window aliases wmi.info.wl.surface!
        GLIDE_LOG(INFO, "WSI",
                  "Resolved DOSBox-X Wayland wl_surface* alias "
                      << hostHandle << " -> SDL_Window* " << candidate);
        return AttachWaylandSubsurface(wmi.info.wl.display,
                                       wmi.info.wl.surface, candidate);
      }
    }
  }

  // Raw X11 Window ID path (DOSBox-X on X11/XWayland, SVN DOSBox without
  // setConfig('SDL2'), or direct Xlib hosts). X11 XIDs are 32-bit integers.
  const uintptr_t rawVal = reinterpret_cast<uintptr_t>(hostHandle);
  if (rawVal != 0 && rawVal <= 0xFFFFFFFFUL) {
    if (AttachX11Child(static_cast<unsigned long>(rawVal))) {
      return true;
    }
  }
#endif

  GLIDE_LOG(WARN, "WSI",
            "NativeSurfaceHost: failed to attach foreign hostHandle="
                << hostHandle);
  m_guestWidth = 0;
  m_guestHeight = 0;
  return false;
}

bool NativeSurfaceHost::AttachStandaloneSDL2(uint32_t guestW, uint32_t guestH,
                                             const std::string& title,
                                             uint32_t extraSdlWindowFlags,
                                             uint32_t windowScale) {
#if !defined(_WIN32)
  // Never let SDL hijack SIGINT/SIGTERM in standalone demos: Ctrl+C and
  // SIGTERM should terminate immediately instead of requiring kill -9.
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

  if (SDL_WasInit(SDL_INIT_VIDEO) == 0) {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) < 0) {
      GLIDE_LOG(CRITICAL, "WSI",
                "NativeSurfaceHost: SDL_InitSubSystem(SDL_INIT_VIDEO) failed: "
                    << SDL_GetError());
      return false;
    }
    g_sdlVideoGuard.ownedByUs = true;
  }

  const uint32_t clampedScale = std::clamp<uint32_t>(windowScale, 1, 8);
  const int winW = static_cast<int>(guestW * clampedScale);
  const int winH = static_cast<int>(guestH * clampedScale);
  uint32_t flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE |
                   SDL_WINDOW_ALLOW_HIGHDPI | extraSdlWindowFlags;
  if (m_fullscreen) {
    flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
  }

  const char* windowTitle =
      title.empty() ? "3dfx Glide Wrapper (Standalone)" : title.c_str();
  m_sdlWindow = SDL_CreateWindow(windowTitle, SDL_WINDOWPOS_CENTERED,
                                 SDL_WINDOWPOS_CENTERED, winW, winH, flags);
  if (!m_sdlWindow) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: SDL_CreateWindow failed: " << SDL_GetError());
    return false;
  }

  m_sdlWindowId = SDL_GetWindowID(m_sdlWindow);
  const char* drv = SDL_GetCurrentVideoDriver();
  m_sdlVideoDriver = drv ? std::string(drv) : std::string();
  m_mode = Mode::StandaloneSDL2;
  m_lastPollTime = {};
  m_postAttachForcePolls = 4;

  // Immediately pump initial Wayland/libdecor/X11 configure events so the
  // window is mapped and responsive even before the first SwapBuffers().
  PollEvents(/*force=*/true);

  QueryStandaloneDrawableSize(m_pixelWidth, m_pixelHeight);

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in StandaloneSDL2 mode (driver="
                << (m_sdlVideoDriver.empty() ? "unknown" : m_sdlVideoDriver)
                << ", guest=" << m_guestWidth << "x" << m_guestHeight
                << ", drawable=" << m_pixelWidth << "x" << m_pixelHeight
                << ").");
  return true;
#else
  (void)guestW;
  (void)guestH;
  (void)title;
  (void)extraSdlWindowFlags;
  (void)windowScale;
  return false;
#endif
}


void NativeSurfaceHost::QueryStandaloneDrawableSize(uint32_t& outW,
                                                    uint32_t& outH) const {
#if !defined(_WIN32)
  if (!m_sdlWindow) {
    outW = m_guestWidth;
    outH = m_guestHeight;
    return;
  }

  int w = 0;
  int h = 0;
#if SDL_VERSION_ATLEAST(2, 26, 0)
  SDL_GetWindowSizeInPixels(m_sdlWindow, &w, &h);
#else
  SDL_GetWindowSize(m_sdlWindow, &w, &h);
#endif
  if (w <= 0 || h <= 0) {
    SDL_GetWindowSize(m_sdlWindow, &w, &h);
  }
  outW = (w > 0) ? static_cast<uint32_t>(w) : m_guestWidth;
  outH = (h > 0) ? static_cast<uint32_t>(h) : m_guestHeight;
#else
  outW = m_guestWidth;
  outH = m_guestHeight;
#endif
}


void NativeSurfaceHost::Detach() {
  if (m_mode == Mode::Detached) {
    return;
  }

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost detaching mode=" << ModeToString(m_mode));

#if !defined(_WIN32)
  if (m_mode == Mode::StandaloneSDL2) {
    if (m_sdlWindow) {
      SDL_DestroyWindow(m_sdlWindow);
      m_sdlWindow = nullptr;
    }
    m_sdlWindowId = 0;
    m_lastPollTime = {};
    m_sdlVideoDriver.clear();
  }
#else
  if (m_mode == Mode::Win32Window || m_mode == Mode::Win32Embedded) {
    DetachWin32();
  }
#endif
  else if (m_mode == Mode::X11Child) {
    DetachX11();
  } else if (m_mode == Mode::WaylandSubsurface) {
    DetachWayland();
  }

  m_x11Display = nullptr;
  m_x11ParentWindow = 0;
  m_x11ChildWindow = 0;
  m_x11Colormap = 0;
  m_x11ParentDestroyed = false;
  m_wlDisplay = nullptr;
  m_wlChildSurface = nullptr;
  m_wlShm = nullptr;
  m_wlBufferScale = 1;
  m_wlState = nullptr;
  m_win32Hinstance = nullptr;
  m_win32ParentHwnd = nullptr;
  m_win32Hwnd = nullptr;
  m_win32OwnsHwnd = false;
  m_win32OwnsOverlay = false;
  m_win32RestoreDisplayMode = false;
  m_win32FullscreenSaved = false;
  m_win32FullscreenApplied = false;
  m_inWin32FullscreenAdjust = false;
  m_inWin32ForegroundRaise = false;
  m_win32SurfaceInvalidated = false;
  m_win32SubclassInstalled = false;
  m_win32PassthruSuspended.store(false, std::memory_order_relaxed);
  m_win32PendingForeground.store(false, std::memory_order_relaxed);
  m_win32PendingInitialFocus.store(false, std::memory_order_relaxed);
  m_win32PendingOverlayRestack.store(false, std::memory_order_relaxed);
  m_win32ResetFullscreenTracking.store(false, std::memory_order_relaxed);
  m_win32LastStyle = 0;
  m_win32LastExStyle = 0;
  m_win32LastWndProc = 0;
  m_win32LastPixelFormat = 0;
  m_win32SavedStyle = 0;
  m_win32SavedExStyle = 0;
  m_win32SavedRect[0] = m_win32SavedRect[1] = m_win32SavedRect[2] =
      m_win32SavedRect[3] = 0;
  m_win32AppliedMonRect[0] = m_win32AppliedMonRect[1] =
      m_win32AppliedMonRect[2] = m_win32AppliedMonRect[3] = 0;
  m_win32SettledRect[0] = m_win32SettledRect[1] = m_win32SettledRect[2] =
      m_win32SettledRect[3] = 0;

  m_mode = Mode::Detached;
  m_guestWidth = 0;
  m_guestHeight = 0;
  m_pixelWidth = 0;
  m_pixelHeight = 0;
  m_quitRequested = false;
  m_fullscreen = false;
  m_postAttachForcePolls = 0;
}

bool NativeSurfaceHost::SyncBounds(uint32_t& outPixelW, uint32_t& outPixelH) {
  if (m_mode == Mode::Detached || m_mode == Mode::Headless) {
    outPixelW = m_pixelWidth;
    outPixelH = m_pixelHeight;
    return false;
  }

  if (m_mode == Mode::StandaloneSDL2) {
    uint32_t newW = 0;
    uint32_t newH = 0;
    QueryStandaloneDrawableSize(newW, newH);
    const bool changed = (newW != m_pixelWidth || newH != m_pixelHeight);
    m_pixelWidth = newW;
    m_pixelHeight = newH;
    outPixelW = m_pixelWidth;
    outPixelH = m_pixelHeight;
    return changed;
  }

  if (m_mode == Mode::X11Child) {
    return SyncBoundsX11(outPixelW, outPixelH);
  }
  if (m_mode == Mode::WaylandSubsurface) {
    return SyncBoundsWayland(outPixelW, outPixelH);
  }
  if (m_mode == Mode::Win32Window || m_mode == Mode::Win32Embedded) {
    return SyncBoundsWin32(outPixelW, outPixelH);
  }

  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}


bool NativeSurfaceHost::ConsumeSurfaceInvalidated() {
  const bool was = m_win32SurfaceInvalidated;
  m_win32SurfaceInvalidated = false;
  return was;
}


void NativeSurfaceHost::PollEvents(bool force) {
#if defined(_WIN32)
  PollEventsWin32(force);
#else
  // Strictly isolated to StandaloneSDL2 so we never steal DOSBox's SDL events.
  if (m_mode != Mode::StandaloneSDL2 || !m_sdlWindow) {
    return;
  }

  bool doForce = force;
  if (!doForce && m_postAttachForcePolls > 0) {
    --m_postAttachForcePolls;
    doForce = true;
  }

  const auto now = std::chrono::steady_clock::now();
  if (!doForce && m_lastPollTime.time_since_epoch().count() != 0 &&
      (now - m_lastPollTime) < std::chrono::milliseconds(4)) {
    return;
  }
  m_lastPollTime = now;

  SDL_PumpEvents();
  SDL_Event ev;
  if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_QUIT, SDL_QUIT) > 0) {
    m_quitRequested = true;
  }
  while (SDL_PeepEvents(&ev, 1, SDL_GETEVENT, SDL_WINDOWEVENT,
                        SDL_WINDOWEVENT) > 0) {
    if (ev.window.windowID == m_sdlWindowId &&
        ev.window.event == SDL_WINDOWEVENT_CLOSE) {
      m_quitRequested = true;
      // Re-publish SDL_QUIT so standalone SDL2-aware apps (e.g. demos)
      // polling SDL_PollEvent() also observe the window-close button click.
      if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_QUIT, SDL_QUIT) == 0) {
        SDL_Event quitEv{};
        quitEv.type = SDL_QUIT;
        SDL_PushEvent(&quitEv);
      }
    }
  }
#endif
}


bool NativeSurfaceHost::IsWaylandSurface() const {
  if (m_mode == Mode::WaylandSubsurface) {
    return true;
  }
  if (m_mode == Mode::StandaloneSDL2) {
    return m_sdlVideoDriver == "wayland";
  }
  return false;
}

bool NativeSurfaceHost::IsX11Surface() const {
  if (m_mode == Mode::X11Child) {
    return true;
  }
  if (m_mode == Mode::StandaloneSDL2) {
    return m_sdlVideoDriver == "x11";
  }
  return false;
}


}  // namespace GlideWrapper
