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
#include <mutex>
#if defined(_WIN32)
#include <unordered_map>
#endif

#include "core/Logger.h"

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
// Scrub infamous Xlib macros so they never collide with C++ identifiers.
#ifdef None
#undef None
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef Status
#undef Status
#endif
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
#include <wayland-client.h>
#endif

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
#else
HINSTANCE GetWin32ModuleInstance() {
  static int s_anchor = 0;
  HMODULE mod = nullptr;
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCSTR>(&s_anchor), &mod) &&
      mod != nullptr) {
    return static_cast<HINSTANCE>(mod);
  }
  return GetModuleHandleA(nullptr);
}

void PinWin32ModuleForChainedSubclass(HWND hwnd, uintptr_t foreignProc,
                                      const char* context) {
  static std::atomic<bool> s_pinned{false};
  if (s_pinned.load(std::memory_order_acquire)) {
    return;
  }
  static int s_pinAnchor = 0;
  HMODULE mod = nullptr;
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_PIN,
                         reinterpret_cast<LPCSTR>(&s_pinAnchor), &mod) &&
      mod != nullptr) {
    if (!s_pinned.exchange(true, std::memory_order_acq_rel)) {
      GLIDE_LOG(DEBUG, "WSI",
                context << ": pinned wrapper module " << static_cast<void*>(mod)
                        << " while foreign WndProc 0x" << std::hex << foreignProc
                        << std::dec << " remains chained above ours on HWND "
                        << static_cast<void*>(hwnd) << ".");
    }
  } else {
    GLIDE_LOG(WARN, "WSI",
              context << ": failed to pin wrapper module (err=" << GetLastError()
                      << ") while foreign WndProc 0x" << std::hex << foreignProc
                      << std::dec << " remains chained above ours on HWND "
                      << static_cast<void*>(hwnd) << ".");
  }
}

constexpr UINT kWmDestroyOverlay = WM_APP + 1;

LRESULT CALLBACK GlideWin32StandaloneWndProc(HWND hwnd, UINT msg,
                                             WPARAM wParam, LPARAM lParam) {
  auto* quitFlag =
      reinterpret_cast<bool*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_CLOSE:
      if (quitFlag) *quitFlag = true;
      return 0;
    case WM_DESTROY:
      if (quitFlag) *quitFlag = true;
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case kWmDestroyOverlay:
      DestroyWindow(hwnd);
      return 0;
    default:
      return DefWindowProcA(hwnd, msg, wParam, lParam);
  }
}

bool RedirectWin32OverlayFocusToOwner(HWND overlay) {
  static thread_local bool s_overlayFocusRedirecting = false;
  if (s_overlayFocusRedirecting || !overlay || !IsWindow(overlay)) {
    return false;
  }
  HWND owner = GetWindow(overlay, GW_OWNER);
  const bool ownerUsable =
      (owner != nullptr && IsWindow(owner) && IsWindowVisible(owner) &&
       !IsIconic(owner) && IsWindowEnabled(owner));
  const bool overlayActive =
      (GetForegroundWindow() == overlay || GetActiveWindow() == overlay);
  const bool overlayFocused = (GetFocus() == overlay);
  if (!ownerUsable || (!overlayActive && !overlayFocused)) {
    return false;
  }

  struct RedirectGuard {
    bool& flag;
    explicit RedirectGuard(bool& f) : flag(f) { flag = true; }
    ~RedirectGuard() { flag = false; }
  } guard(s_overlayFocusRedirecting);

  if (overlayActive) {
    SetForegroundWindow(owner);
  }
  if (GetFocus() == overlay || (overlayActive && GetFocus() != owner)) {
    SetFocus(owner);
  }
  return true;
}

LRESULT CALLBACK GlideWin32OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                          LPARAM lParam) {
  switch (msg) {
    case WM_NCHITTEST:
      return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATEANDEAT;
    case WM_ERASEBKGND:
      return 1;
    case WM_ACTIVATE:
      if (LOWORD(wParam) != WA_INACTIVE) {
        RedirectWin32OverlayFocusToOwner(hwnd);
      }
      return 0;
    case WM_SETFOCUS:
      RedirectWin32OverlayFocusToOwner(hwnd);
      return 0;
    case WM_SETCURSOR: {
      const bool fullscreen = (GetWindowLongPtrA(hwnd, GWLP_USERDATA) != 0);
      if (NativeSurfaceHost::ShouldSuppressWin32ClientCursor(
              fullscreen, /*passthruSuspended=*/false,
              static_cast<uint32_t>(LOWORD(lParam)))) {
        SetCursor(nullptr);
        return TRUE;
      }
      return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    case WM_CLOSE:
      return 0;
    case kWmDestroyOverlay:
      DestroyWindow(hwnd);
      return 0;
    default:
      if (NativeSurfaceHost::IsWin32OverlayForwardedInputMessage(
              static_cast<uint32_t>(msg))) {
        HWND owner = GetWindow(hwnd, GW_OWNER);
        if (owner != nullptr && IsWindow(owner)) {
          PostMessageA(owner, msg, wParam, lParam);
          return 0;
        }
      }
      return DefWindowProcA(hwnd, msg, wParam, lParam);
  }
}

const char* kWin32StandaloneClass = "GlideNGStandaloneWnd";
const char* kWin32OverlayClass = "GlideNGPresentOverlay";

void EnsureWin32WindowClassesRegistered(HINSTANCE hInst) {
  static std::mutex s_regMutex;
  static bool s_registered = false;
  std::lock_guard<std::mutex> lock(s_regMutex);
  if (s_registered) return;

  WNDCLASSA wc{};
  wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = GlideWin32StandaloneWndProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
  wc.lpszClassName = kWin32StandaloneClass;
  RegisterClassA(&wc);

  WNDCLASSA ov{};
  ov.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
  ov.lpfnWndProc = GlideWin32OverlayWndProc;
  ov.hInstance = hInst;
  ov.hCursor = nullptr;
  ov.hbrBackground = nullptr;
  ov.lpszClassName = kWin32OverlayClass;
  RegisterClassA(&ov);

  s_registered = true;
}

bool IsUsableWin32HostWindow(HWND hwnd, bool requireVisible = true) {
  if (!hwnd || !IsWindow(hwnd) || IsIconic(hwnd)) {
    return false;
  }
  if (requireVisible && !IsWindowVisible(hwnd)) {
    return false;
  }
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid != GetCurrentProcessId()) {
    return false;
  }
  const LONG style = GetWindowLongA(hwnd, GWL_STYLE);
  if ((style & WS_CHILD) != 0) {
    return false;
  }
  char cls[128] = {};
  if (GetClassNameA(hwnd, cls, static_cast<int>(sizeof(cls))) > 0) {
    if (std::strcmp(cls, kWin32StandaloneClass) == 0 ||
        std::strcmp(cls, kWin32OverlayClass) == 0 ||
        std::strcmp(cls, "ConsoleWindowClass") == 0 ||
        std::strcmp(cls, "PseudoConsoleWindow") == 0 ||
        std::strcmp(cls, "IME") == 0 ||
        std::strcmp(cls, "Default IME") == 0 ||
        std::strcmp(cls, "MSCTFIME UI") == 0 ||
        std::strcmp(cls, "tooltips_class32") == 0 ||
        std::strcmp(cls, "OleMainThreadWndClass") == 0 ||
        std::strcmp(cls, "DDRAW_WIN") == 0) {
      return false;
    }
  }
  RECT rc{};
  if (GetClientRect(hwnd, &rc) && (rc.right - rc.left) >= 64 &&
      (rc.bottom - rc.top) >= 64) {
    return true;
  }
  // Pre-ShowWindow top-level windows (e.g. Glide 2.11 titles calling grSstOpen
  // before ShowWindow) may have a non-empty window rect before client layout.
  if (!requireVisible && GetWindowRect(hwnd, &rc) &&
      (rc.right - rc.left) >= 64 && (rc.bottom - rc.top) >= 64) {
    return true;
  }
  return false;
}

struct Win32HostSearchCtx {
  HWND found = nullptr;
  bool requireVisible = true;
};

BOOL CALLBACK EnumProcessGlideHostProc(HWND hwnd, LPARAM lParam) {
  auto* ctx = reinterpret_cast<Win32HostSearchCtx*>(lParam);
  if (IsUsableWin32HostWindow(hwnd, ctx->requireVisible)) {
    ctx->found = hwnd;
    return FALSE;
  }
  return TRUE;
}

// Authentic 3dfx Win32 behavior: fullscreen Glide games (e.g. Donut, Unreal,
// Tomb Raider, NFS, CyberGladiators) create a top-level window and pass hWnd=0
// (or call grSstOpen() with no hWnd parameter), expecting Glide to attach to
// the app's main window instead of spawning a second overlapping window.
HWND FindWin32ProcessHostHwnd() {
  HWND active = GetActiveWindow();
  if (IsUsableWin32HostWindow(active, true)) {
    return active;
  }
  HWND fg = GetForegroundWindow();
  if (IsUsableWin32HostWindow(fg, true)) {
    return fg;
  }
  // Pass 1: prefer already-visible top-level windows of this process.
  Win32HostSearchCtx visCtx{nullptr, true};
  EnumThreadWindows(GetCurrentThreadId(), EnumProcessGlideHostProc,
                    reinterpret_cast<LPARAM>(&visCtx));
  if (visCtx.found) {
    return visCtx.found;
  }
  EnumWindows(EnumProcessGlideHostProc, reinterpret_cast<LPARAM>(&visCtx));
  if (visCtx.found) {
    return visCtx.found;
  }
  // Pass 2: accept pre-ShowWindow top-level windows (e.g. Glide 2.11 titles
  // that call grSstOpen() immediately before ShowWindow(hWndMain, nCmdShow)).
  Win32HostSearchCtx hiddenCtx{nullptr, false};
  EnumThreadWindows(GetCurrentThreadId(), EnumProcessGlideHostProc,
                    reinterpret_cast<LPARAM>(&hiddenCtx));
  if (hiddenCtx.found) {
    return hiddenCtx.found;
  }
  EnumWindows(EnumProcessGlideHostProc, reinterpret_cast<LPARAM>(&hiddenCtx));
  return hiddenCtx.found;
}

bool GetWin32MonitorRectAndDevice(HWND hwnd, RECT& outRc,
                                  std::string& outDevice) {
  outDevice.clear();
  HMONITOR mon =
      hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
           : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFOEXA mi{};
  mi.cbSize = sizeof(mi);
  if (mon && GetMonitorInfoA(mon, reinterpret_cast<LPMONITORINFO>(&mi)) &&
      mi.rcMonitor.right > mi.rcMonitor.left &&
      mi.rcMonitor.bottom > mi.rcMonitor.top) {
    outRc = mi.rcMonitor;
    if (mi.szDevice[0] != '\0') {
      outDevice = mi.szDevice;
    }
    return true;
  }
  const int sw = GetSystemMetrics(SM_CXSCREEN);
  const int sh = GetSystemMetrics(SM_CYSCREEN);
  if (sw > 0 && sh > 0) {
    outRc = RECT{0, 0, sw, sh};
    return true;
  }
  return false;
}

bool GetWin32MonitorRect(HWND hwnd, RECT& outRc) {
  std::string unusedDevice;
  return GetWin32MonitorRectAndDevice(hwnd, outRc, unusedDevice);
}

struct Win32DisplayBaseline {
  uint32_t width = 0;
  uint32_t height = 0;
  bool hasDevMode = false;
  DEVMODEA devMode{};
};

std::mutex g_win32DisplayBaselineMutex;
std::unordered_map<std::string, Win32DisplayBaseline> g_win32DisplayBaselines;

// Per-HWND subclass metadata so Win32Embedded borderless fullscreen stays
// re-entrancy-safe across diverse legacy game WndProcs without pulling in
// comctl32.dll (SetWindowSubclass):
// - Bypasses WM_GETMINMAXINFO size clamps (e.g. CyberGladiators capping window
//   max size to 640x480 and max position to (-200,-200)).
// - Suppresses WM_WINDOWPOSCHANGED / WM_DISPLAYCHANGE / synthetic fullscreen
//   WM_SIZE so resizing a 640x480/800x600 window to 1920x1080 or 2560x1600
//   does not trigger re-entrant paint/resize crashes (e.g. Unreal FMemCache)
//   or unexpected mode resets inside the game's WndProc.
// - During our synchronous SetWindowLong/SetWindowPos mutation window only
//   (`inAdjust == true`), suppresses transient style/focus/activation fallout
//   so Wine/X11/Wayland does not fire spurious WM_ACTIVATEAPP(FALSE) (which
//   would mute DirectSound or close the Glide context in Hitman 47 /
//   CyberGladiators). Real user Alt+Tab events outside `inAdjust` always flow
//   straight through to the game's original WndProc.
// Brief settle window after applying borderless fullscreen via
// SetWindowLong/SetWindowPos(SWP_FRAMECHANGED). On Wine/X11/XWayland, toggling
// window chrome and geometry to monitor dimensions triggers a delayed
// transient deactivation burst (WM_ACTIVATEAPP(FALSE), WM_KILLFOCUS,
// WM_ACTIVATE(WA_INACTIVE)) ~1 ms *after* grSstWinOpen() returns. Titles that
// react to WM_ACTIVATEAPP/WM_KILLFOCUS with grSstWinClose() (e.g. Hitman:
// Codename 47) otherwise immediately close the just-opened context and ping-
// pong back to a small unscaled top-left window on every Alt+Tab return.
constexpr auto kWin32FullscreenDeactivateGrace =
    std::chrono::milliseconds(400);

struct Win32FullscreenSubclassEntry {
  WNDPROC origProc = nullptr;
  HWND overlayHwnd = nullptr;
  bool isUnicode = false;
  bool active = false;
  bool passthruSuspended = false;
  bool inAdjust = false;
  bool hasDeactivateGrace = false;
  bool loggedDeactivateGrace = false;
  bool relativeMouseDetected = false;
  bool pendingOverlayRestack = false;
  uint32_t deactivateDepth = 0;
  std::chrono::steady_clock::time_point deactivateGraceUntil{};
  uint32_t guestW = 0;
  uint32_t guestH = 0;
  int32_t appliedW = 0;
  int32_t appliedH = 0;
};

inline bool IsWin32ClientMouseMessage(UINT msg) {
  switch (msg) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MBUTTONDBLCLK:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
    case WM_XBUTTONDBLCLK:
      return true;
    default:
      return false;
  }
}

const char* Win32TraceMsgName(UINT msg) {
  switch (msg) {
    case WM_DESTROY:
      return "WM_DESTROY";
    case WM_MOVE:
      return "WM_MOVE";
    case WM_SIZE:
      return "WM_SIZE";
    case WM_ACTIVATE:
      return "WM_ACTIVATE";
    case WM_SETFOCUS:
      return "WM_SETFOCUS";
    case WM_KILLFOCUS:
      return "WM_KILLFOCUS";
    case WM_CLOSE:
      return "WM_CLOSE";
    case WM_SHOWWINDOW:
      return "WM_SHOWWINDOW";
    case WM_ACTIVATEAPP:
      return "WM_ACTIVATEAPP";
    case WM_CANCELMODE:
      return "WM_CANCELMODE";
    case WM_WINDOWPOSCHANGING:
      return "WM_WINDOWPOSCHANGING";
    case WM_WINDOWPOSCHANGED:
      return "WM_WINDOWPOSCHANGED";
    case WM_STYLECHANGING:
      return "WM_STYLECHANGING";
    case WM_STYLECHANGED:
      return "WM_STYLECHANGED";
    case WM_DISPLAYCHANGE:
      return "WM_DISPLAYCHANGE";
    case WM_NCDESTROY:
      return "WM_NCDESTROY";
    case WM_NCACTIVATE:
      return "WM_NCACTIVATE";
    case WM_SYSCOMMAND:
      return "WM_SYSCOMMAND";
    case WM_CAPTURECHANGED:
      return "WM_CAPTURECHANGED";
    default:
      return nullptr;
  }
}

struct Win32DebugDumpCtx {
  DWORD selfPid;
  HWND attached;
};

BOOL CALLBACK LogWin32ProcessWindowProc(HWND w, LPARAM lp) {
  auto* c = reinterpret_cast<Win32DebugDumpCtx*>(lp);
  DWORD pid = 0;
  const DWORD tid = GetWindowThreadProcessId(w, &pid);
  if (pid != c->selfPid) {
    return TRUE;
  }
  char cls[64] = {};
  GetClassNameA(w, cls, static_cast<int>(sizeof(cls)));
  RECT rc{};
  GetWindowRect(w, &rc);
  const DWORD style = static_cast<DWORD>(GetWindowLongA(w, GWL_STYLE));
  const DWORD exStyle = static_cast<DWORD>(GetWindowLongA(w, GWL_EXSTYLE));
  const LONG_PTR proc = IsWindowUnicode(w) ? GetWindowLongPtrW(w, GWLP_WNDPROC)
                                           : GetWindowLongPtrA(w, GWLP_WNDPROC);
  GLIDE_LOG(DEBUG, "WSI",
            "  proc-hwnd=" << static_cast<void*>(w)
                << (w == c->attached ? " [ATTACHED]" : "") << " tid=" << tid
                << " cls='" << cls << "' vis=" << (IsWindowVisible(w) ? 1 : 0)
                << " iconic=" << (IsIconic(w) ? 1 : 0) << " style=0x"
                << std::hex << style << " exStyle=0x" << exStyle
                << " wndProc=0x" << static_cast<uintptr_t>(proc) << std::dec
                << " rect=(" << rc.left << "," << rc.top << ")-(" << rc.right
                << "," << rc.bottom << ")");
  return TRUE;
}

void LogWin32ProcessWindowsDebug(HWND attachedHwnd, const char* context) {
  if (!Logger::GetInstance().ShouldLog(LogLevel::DEBUG, LOG_CAT_WSI)) {
    return;
  }
  Win32DebugDumpCtx ctx{GetCurrentProcessId(), attachedHwnd};
  GLIDE_LOG(DEBUG, "WSI",
            "Win32 focus snapshot (" << context << "): attached="
                << static_cast<void*>(attachedHwnd)
                << " fg=" << static_cast<void*>(GetForegroundWindow())
                << " active=" << static_cast<void*>(GetActiveWindow())
                << " focus=" << static_cast<void*>(GetFocus()));
  EnumWindows(LogWin32ProcessWindowProc, reinterpret_cast<LPARAM>(&ctx));
}

std::mutex g_win32SubclassMutex;
std::unordered_map<HWND, Win32FullscreenSubclassEntry> g_win32Subclasses;

void ArmWin32DeactivateGrace(HWND hwnd) {
  std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
  auto it = g_win32Subclasses.find(hwnd);
  if (it != g_win32Subclasses.end()) {
    it->second.hasDeactivateGrace = true;
    it->second.loggedDeactivateGrace = false;
    it->second.deactivateGraceUntil =
        std::chrono::steady_clock::now() + kWin32FullscreenDeactivateGrace;
  }
}

// Immediately hides or asynchronously asks Win32 to re-evaluate the
// client-area cursor when entering/leaving fullscreen Glide or toggling
// VGA pass-through (avoids stale cursor shapes before the next mouse move
// and avoids synchronous WndProc re-entrancy on restore).
void RefreshWin32ClientCursor(HWND hwnd, bool suppress) {
  if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd)) {
    return;
  }
  POINT pt{};
  if (!GetCursorPos(&pt)) {
    return;
  }
  RECT clientRc{};
  if (!GetClientRect(hwnd, &clientRc) || clientRc.right <= clientRc.left ||
      clientRc.bottom <= clientRc.top) {
    return;
  }
  POINT clientPt = pt;
  if (!ScreenToClient(hwnd, &clientPt) ||
      !PtInRect(&clientRc, clientPt)) {
    return;
  }
  if (suppress) {
    if (GetWindowThreadProcessId(hwnd, nullptr) == GetCurrentThreadId()) {
      SetCursor(nullptr);
    }
  } else {
    PostMessageA(hwnd, WM_SETCURSOR, reinterpret_cast<WPARAM>(hwnd),
                 MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
  }
}

LRESULT CALLBACK GlideWin32EmbeddedSubclassProc(HWND hwnd, UINT msg,
                                                WPARAM wParam, LPARAM lParam) {
  Win32FullscreenSubclassEntry entry{};
  bool found = false;
  {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    auto it = g_win32Subclasses.find(hwnd);
    if (it != g_win32Subclasses.end()) {
      entry = it->second;
      found = true;
      if (msg == WM_NCDESTROY) {
        g_win32Subclasses.erase(it);
      }
    }
  }

  auto callDef = [hwnd, msg, wParam, lParam, &entry]() -> LRESULT {
    return entry.isUnicode ? DefWindowProcW(hwnd, msg, wParam, lParam)
                           : DefWindowProcA(hwnd, msg, wParam, lParam);
  };
  auto callOrig = [hwnd, msg, wParam, lParam, &entry]() -> LRESULT {
    if (!entry.origProc) {
      return entry.isUnicode ? DefWindowProcW(hwnd, msg, wParam, lParam)
                             : DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    return entry.isUnicode
               ? CallWindowProcW(entry.origProc, hwnd, msg, wParam, lParam)
               : CallWindowProcA(entry.origProc, hwnd, msg, wParam, lParam);
  };

  const char* traceMsgName = Win32TraceMsgName(msg);
  auto traceMsg = [&](const char* action) {
    if (traceMsgName != nullptr &&
        Logger::GetInstance().ShouldLog(LogLevel::TRACE, LOG_CAT_WSI)) {
      long long graceRemMs = -1;
      if (entry.hasDeactivateGrace) {
        graceRemMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                         entry.deactivateGraceUntil -
                         std::chrono::steady_clock::now())
                         .count();
      }
      GLIDE_LOG(TRACE, "WSI",
                "WndProc[" << action << "] hwnd=" << static_cast<void*>(hwnd)
                    << " msg=" << traceMsgName << "(0x" << std::hex << msg
                    << ") wParam=0x" << static_cast<uintptr_t>(wParam)
                    << " lParam=0x" << static_cast<uintptr_t>(lParam) << std::dec
                    << " active=" << (entry.active ? 1 : 0)
                    << " passthru=" << (entry.passthruSuspended ? 1 : 0)
                    << " inAdjust=" << (entry.inAdjust ? 1 : 0)
                    << " grace=" << (entry.hasDeactivateGrace ? 1 : 0)
                    << "(" << graceRemMs << "ms)"
                    << " fg=" << static_cast<void*>(GetForegroundWindow())
                    << " focus=" << static_cast<void*>(GetFocus()));
    }
  };

  if (!found || !entry.origProc) {
    traceMsg("untracked-def");
    return IsWindowUnicode(hwnd) ? DefWindowProcW(hwnd, msg, wParam, lParam)
                                 : DefWindowProcA(hwnd, msg, wParam, lParam);
  }

  if (msg == WM_NCDESTROY || !entry.active || entry.passthruSuspended) {
    if (msg != WM_NCDESTROY && !entry.active) {
      const LONG_PTR curProc = entry.isUnicode
                                   ? GetWindowLongPtrW(hwnd, GWLP_WNDPROC)
                                   : GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
      const LONG_PTR ourProc =
          reinterpret_cast<LONG_PTR>(&GlideWin32EmbeddedSubclassProc);
      if (curProc == ourProc) {
        bool stillInactive = false;
        {
          std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
          auto it = g_win32Subclasses.find(hwnd);
          if (it != g_win32Subclasses.end() && !it->second.active) {
            entry = it->second;
            g_win32Subclasses.erase(it);
            stillInactive = true;
          }
        }
        if (stillInactive && entry.origProc) {
          if (entry.isUnicode) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(entry.origProc));
          } else {
            SetWindowLongPtrA(hwnd, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(entry.origProc));
          }
          traceMsg("passthrough-lazy-unhook");
          return callOrig();
        }
      }
    }
    traceMsg("passthrough");
    return callOrig();
  }

  if (entry.inAdjust) {
    switch (msg) {
      case WM_GETMINMAXINFO:
      case WM_WINDOWPOSCHANGING:
        traceMsg("inAdjust-def");
        return callDef();
      case WM_WINDOWPOSCHANGED:
      case WM_SIZE:
      case WM_MOVE:
      case WM_STYLECHANGING:
      case WM_STYLECHANGED:
      case WM_DISPLAYCHANGE:
      case WM_ACTIVATE:
      case WM_ACTIVATEAPP:
      case WM_CANCELMODE:
      case WM_SETFOCUS:
      case WM_KILLFOCUS:
        traceMsg("inAdjust-swallow");
        return 0;
      case WM_NCACTIVATE:
        traceMsg("inAdjust-ncactivate");
        return TRUE;
      case WM_ERASEBKGND:
        return 1;
      case WM_SETCURSOR:
        if (NativeSurfaceHost::ShouldSuppressWin32ClientCursor(
                entry.active, entry.passthruSuspended,
                static_cast<uint32_t>(LOWORD(lParam)))) {
          SetCursor(nullptr);
          return TRUE;
        }
        break;
      default:
        break;
    }
    traceMsg("inAdjust-orig");
    return callOrig();
  }

  if (entry.overlayHwnd != nullptr) {
    intptr_t overlayDeactivateResult = 0;
    if (NativeSurfaceHost::ShouldSuppressWin32OverlayDeactivation(
            static_cast<uint32_t>(msg), static_cast<uintptr_t>(wParam),
            static_cast<uintptr_t>(lParam),
            reinterpret_cast<uintptr_t>(entry.overlayHwnd),
            overlayDeactivateResult)) {
      traceMsg("overlay-deactivate-swallow");
      return static_cast<LRESULT>(overlayDeactivateResult);
    }
    if ((msg == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE) ||
        (msg == WM_ACTIVATEAPP && wParam != FALSE)) {
      std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
      auto it = g_win32Subclasses.find(hwnd);
      if (it != g_win32Subclasses.end()) {
        it->second.pendingOverlayRestack = true;
      }
    }
  }

  if (entry.hasDeactivateGrace) {
    const auto now = std::chrono::steady_clock::now();
    if (now < entry.deactivateGraceUntil) {
      intptr_t suppressedResult = 0;
      if (NativeSurfaceHost::ShouldSuppressWin32DeactivateBounce(
              static_cast<uint32_t>(msg), static_cast<uintptr_t>(wParam),
              suppressedResult)) {
        traceMsg("grace-swallow");
        bool shouldLog = false;
        if (!entry.loggedDeactivateGrace) {
          std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
          auto it = g_win32Subclasses.find(hwnd);
          if (it != g_win32Subclasses.end() &&
              !it->second.loggedDeactivateGrace) {
            it->second.loggedDeactivateGrace = true;
            shouldLog = true;
          }
        }
        if (shouldLog) {
          GLIDE_LOG(INFO, "WSI",
                    "NativeSurfaceHost: suppressed transient deactivation "
                    "message 0x"
                        << std::hex << msg << std::dec << " on HWND "
                        << static_cast<void*>(hwnd)
                        << " during post-fullscreen settle window.");
        }
        return static_cast<LRESULT>(suppressedResult);
      }
    } else {
      std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
      auto it = g_win32Subclasses.find(hwnd);
      if (it != g_win32Subclasses.end() && it->second.hasDeactivateGrace &&
          now >= it->second.deactivateGraceUntil) {
        it->second.hasDeactivateGrace = false;
      }
    }
  }

  switch (msg) {
    case WM_GETMINMAXINFO:
      // Bypass legacy game min/max clamps (e.g. 640x480 fixed border clamp)
      // so the window can expand cleanly to the full monitor rectangle.
      return callDef();
    case WM_DISPLAYCHANGE:
      traceMsg("swallow-displaychange");
      return 0;
    case WM_WINDOWPOSCHANGING:
      if (lParam != 0) {
        auto* wp = reinterpret_cast<WINDOWPOS*>(lParam);
        if (NativeSurfaceHost::ShouldForceWin32SwpNoActivate(
                entry.deactivateDepth > 0,
                reinterpret_cast<uintptr_t>(wp->hwndInsertAfter),
                static_cast<uint32_t>(wp->flags))) {
          wp->flags |= SWP_NOACTIVATE;
          GLIDE_LOG(DEBUG, "WSI",
                    "NativeSurfaceHost: added SWP_NOACTIVATE to "
                    "WM_WINDOWPOSCHANGING on HWND "
                        << static_cast<void*>(hwnd) << " (insertAfter=0x"
                        << std::hex
                        << reinterpret_cast<uintptr_t>(wp->hwndInsertAfter)
                        << ", flags=0x" << wp->flags << std::dec
                        << ", deactivateDepth=" << entry.deactivateDepth
                        << ").");
          traceMsg("windowposchanging-noactivate");
          const LRESULT res = callOrig();
          wp->flags |= SWP_NOACTIVATE;
          return res;
        }
      }
      break;
    case WM_WINDOWPOSCHANGED:
      // Swallowing WM_WINDOWPOSCHANGED stops DefWindowProc from synthesizing
      // fake WM_SIZE/WM_MOVE events at the desktop resolution when a 3dfx app
      // opened a 640x480/800x600 Glide context.
      traceMsg("swallow-windowposchanged");
      return 0;
    case WM_SIZE:
      if (wParam != SIZE_MINIMIZED && entry.appliedW > 0 &&
          entry.appliedH > 0) {
        const int32_t szW = static_cast<int32_t>(LOWORD(lParam));
        const int32_t szH = static_cast<int32_t>(HIWORD(lParam));
        if ((static_cast<uint32_t>(entry.appliedW) != entry.guestW ||
             static_cast<uint32_t>(entry.appliedH) != entry.guestH) &&
            szW == entry.appliedW && szH == entry.appliedH) {
          traceMsg("swallow-fullscreen-size");
          return 0;
        }
      }
      break;
    case WM_ERASEBKGND:
      return 1;
    case WM_SETCURSOR:
      if (NativeSurfaceHost::ShouldSuppressWin32ClientCursor(
              entry.active, entry.passthruSuspended,
              static_cast<uint32_t>(LOWORD(lParam)))) {
        SetCursor(nullptr);
        return TRUE;
      }
      break;
    default:
      break;
  }

  // Inverse-scale client-space mouse messages from the centered borderless
  // fullscreen viewport back into guest Glide coordinates (e.g. Diablo II
  // reading WM_MOUSEMOVE/WM_LBUTTONDOWN expecting 800x600 inside a 2560x1600
  // monitor). Automatically falls back to raw 1:1 pass-through if the game
  // calls SetCursorPos() inside WM_MOUSEMOVE (relative mouselook warp, e.g.
  // Hitman: Codename 47 / Unreal).
  if (IsWin32ClientMouseMessage(msg) && !entry.relativeMouseDetected &&
      entry.guestW > 0 && entry.guestH > 0) {
    RECT clientRc{};
    if (GetClientRect(hwnd, &clientRc) && clientRc.right > clientRc.left &&
        clientRc.bottom > clientRc.top) {
      const uint32_t hostW =
          static_cast<uint32_t>(clientRc.right - clientRc.left);
      const uint32_t hostH =
          static_cast<uint32_t>(clientRc.bottom - clientRc.top);
      if (hostW != entry.guestW || hostH != entry.guestH) {
        const int32_t hx = static_cast<int16_t>(LOWORD(lParam));
        const int32_t hy = static_cast<int16_t>(HIWORD(lParam));
        int32_t gx = hx;
        int32_t gy = hy;
        NativeSurfaceHost::MapHostPointToGuest(
            hx, hy, entry.guestW, entry.guestH, hostW, hostH, gx, gy,
            /*preserveAspect=*/true);
        const LPARAM mappedLp = MAKELPARAM(gx, gy);

        POINT prePt{};
        const bool checkWarp =
            (msg == WM_MOUSEMOVE) && (GetCursorPos(&prePt) != FALSE);
        const LRESULT res =
            entry.isUnicode
                ? CallWindowProcW(entry.origProc, hwnd, msg, wParam, mappedLp)
                : CallWindowProcA(entry.origProc, hwnd, msg, wParam, mappedLp);
        if (checkWarp) {
          POINT postPt{};
          if (GetCursorPos(&postPt) &&
              (postPt.x != prePt.x || postPt.y != prePt.y)) {
            std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
            auto it = g_win32Subclasses.find(hwnd);
            if (it != g_win32Subclasses.end() &&
                !it->second.relativeMouseDetected) {
              it->second.relativeMouseDetected = true;
              GLIDE_LOG(INFO, "WSI",
                        "NativeSurfaceHost: detected relative cursor warp on "
                        "HWND "
                            << hwnd
                            << "; switching mouse coordinates to 1:1 "
                               "pass-through.");
            }
          }
        }
        return res;
      }
    }
  }

  const bool isDeactivateMsg =
      (msg == WM_ACTIVATEAPP && wParam == 0) ||
      (msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) ||
      (msg == WM_KILLFOCUS);
  if (isDeactivateMsg) {
    struct DeactivateDepthGuard {
      HWND target;
      explicit DeactivateDepthGuard(HWND w) : target(w) {
        std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
        auto it = g_win32Subclasses.find(target);
        if (it != g_win32Subclasses.end()) {
          ++it->second.deactivateDepth;
        }
      }
      ~DeactivateDepthGuard() {
        std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
        auto it = g_win32Subclasses.find(target);
        if (it != g_win32Subclasses.end() && it->second.deactivateDepth > 0) {
          --it->second.deactivateDepth;
        }
      }
    } deactivateGuard(hwnd);
    traceMsg("forward-deactivate");
    return callOrig();
  }

  traceMsg("forward-orig");
  return callOrig();
}
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
std::mutex g_x11ErrorTrapMutex;
bool g_x11ErrorOccurred = false;
int g_x11LastErrorCode = 0;

int HandleTrappedX11Error(Display* /*dpy*/, XErrorEvent* ev) {
  g_x11ErrorOccurred = true;
  g_x11LastErrorCode = ev ? static_cast<int>(ev->error_code) : -1;
  return 0;
}

class ScopedX11ErrorTrap {
 public:
  ScopedX11ErrorTrap() : m_lock(g_x11ErrorTrapMutex) {
    g_x11ErrorOccurred = false;
    g_x11LastErrorCode = 0;
    m_prevHandler = XSetErrorHandler(&HandleTrappedX11Error);
  }

  ~ScopedX11ErrorTrap() { XSetErrorHandler(m_prevHandler); }

  bool ErrorOccurred() const { return g_x11ErrorOccurred; }
  int LastErrorCode() const { return g_x11LastErrorCode; }

 private:
  std::unique_lock<std::mutex> m_lock;
  XErrorHandler m_prevHandler = nullptr;
};
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
// Minimal self-contained client bindings for the stable Wayland `viewporter`
// protocol (wp_viewporter v1 / wp_viewport v1, Collabora MIT license) so we
// handle arbitrary HiDPI integer & fractional scaling (125%, 150%, 175%, 200%)
// without requiring `wayland-protocols` at build time.
struct wp_viewporter;
struct wp_viewport;

extern const wl_interface g_wpViewportInterface;

const wl_interface* g_wpViewporterGetViewportTypes[] = {
    &g_wpViewportInterface,
    &wl_surface_interface,
};

const wl_interface* g_wpViewportNullTypes[] = {
    nullptr,
    nullptr,
    nullptr,
    nullptr,
};

const wl_message g_wpViewporterRequests[] = {
    {"destroy", "", g_wpViewportNullTypes},
    {"get_viewport", "no", g_wpViewporterGetViewportTypes},
};

const wl_interface g_wpViewporterInterface = {
    "wp_viewporter", 1, 2, g_wpViewporterRequests, 0, nullptr,
};

const wl_message g_wpViewportRequests[] = {
    {"destroy", "", g_wpViewportNullTypes},
    {"set_source", "ffff", g_wpViewportNullTypes},
    {"set_destination", "ii", g_wpViewportNullTypes},
};

const wl_interface g_wpViewportInterface = {
    "wp_viewport", 1, 3, g_wpViewportRequests, 0, nullptr,
};

constexpr uint32_t kWpViewporterDestroy = 0;
constexpr uint32_t kWpViewporterGetViewport = 1;
constexpr uint32_t kWpViewportDestroy = 0;
constexpr uint32_t kWpViewportSetDestination = 2;

void WpViewporterDestroy(wp_viewporter* viewporter) {
  auto* proxy = reinterpret_cast<wl_proxy*>(viewporter);
  wl_proxy_marshal_flags(proxy, kWpViewporterDestroy, nullptr,
                         wl_proxy_get_version(proxy), WL_MARSHAL_FLAG_DESTROY);
}

wp_viewport* WpViewporterGetViewport(wp_viewporter* viewporter,
                                     wl_surface* surface) {
  auto* proxy = reinterpret_cast<wl_proxy*>(viewporter);
  wl_proxy* id = wl_proxy_marshal_flags(
      proxy, kWpViewporterGetViewport, &g_wpViewportInterface,
      wl_proxy_get_version(proxy), 0, nullptr, surface);
  return reinterpret_cast<wp_viewport*>(id);
}

void WpViewportDestroy(wp_viewport* viewport) {
  auto* proxy = reinterpret_cast<wl_proxy*>(viewport);
  wl_proxy_marshal_flags(proxy, kWpViewportDestroy, nullptr,
                         wl_proxy_get_version(proxy), WL_MARSHAL_FLAG_DESTROY);
}

void WpViewportSetDestination(wp_viewport* viewport, int32_t width,
                              int32_t height) {
  auto* proxy = reinterpret_cast<wl_proxy*>(viewport);
  wl_proxy_marshal_flags(proxy, kWpViewportSetDestination, nullptr,
                         wl_proxy_get_version(proxy), 0, width, height);
}

// Minimal self-contained client bindings for the Wayland `fractional-scale-v1`
// protocol (wp_fractional_scale_manager_v1 / wp_fractional_scale_v1, MIT) so
// we query the exact compositor preferred_scale (numerator / 120) directly on
// our child subsurface without requiring `wayland-protocols` at build time.
struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;

extern const wl_interface g_wpFractionalScaleV1Interface;

const wl_interface* g_wpFractionalScaleGetTypes[] = {
    &g_wpFractionalScaleV1Interface,
    &wl_surface_interface,
};

const wl_message g_wpFractionalScaleManagerRequests[] = {
    {"destroy", "", g_wpViewportNullTypes},
    {"get_fractional_scale", "no", g_wpFractionalScaleGetTypes},
};

const wl_interface g_wpFractionalScaleManagerV1Interface = {
    "wp_fractional_scale_manager_v1", 1, 2, g_wpFractionalScaleManagerRequests,
    0, nullptr,
};

const wl_message g_wpFractionalScaleRequests[] = {
    {"destroy", "", g_wpViewportNullTypes},
};

const wl_message g_wpFractionalScaleEvents[] = {
    {"preferred_scale", "u", g_wpViewportNullTypes},
};

const wl_interface g_wpFractionalScaleV1Interface = {
    "wp_fractional_scale_v1", 1, 1, g_wpFractionalScaleRequests,
    1, g_wpFractionalScaleEvents,
};

struct WpFractionalScaleV1Listener {
  void (*preferred_scale)(void* data, wp_fractional_scale_v1* obj,
                          uint32_t scale);
};

constexpr uint32_t kWpFractionalScaleManagerDestroy = 0;
constexpr uint32_t kWpFractionalScaleManagerGetFractionalScale = 1;
constexpr uint32_t kWpFractionalScaleDestroy = 0;

void WpFractionalScaleManagerDestroy(wp_fractional_scale_manager_v1* mgr) {
  auto* proxy = reinterpret_cast<wl_proxy*>(mgr);
  wl_proxy_marshal_flags(proxy, kWpFractionalScaleManagerDestroy, nullptr,
                         wl_proxy_get_version(proxy), WL_MARSHAL_FLAG_DESTROY);
}

wp_fractional_scale_v1* WpFractionalScaleManagerGetFractionalScale(
    wp_fractional_scale_manager_v1* mgr, wl_surface* surface) {
  auto* proxy = reinterpret_cast<wl_proxy*>(mgr);
  wl_proxy* id = wl_proxy_marshal_flags(
      proxy, kWpFractionalScaleManagerGetFractionalScale,
      &g_wpFractionalScaleV1Interface, wl_proxy_get_version(proxy), 0, nullptr,
      surface);
  return reinterpret_cast<wp_fractional_scale_v1*>(id);
}

void WpFractionalScaleDestroy(wp_fractional_scale_v1* fs) {
  auto* proxy = reinterpret_cast<wl_proxy*>(fs);
  wl_proxy_marshal_flags(proxy, kWpFractionalScaleDestroy, nullptr,
                         wl_proxy_get_version(proxy), WL_MARSHAL_FLAG_DESTROY);
}

struct WaylandSubsurfaceState {
  wl_display* hostDisplay = nullptr;  // Borrowed from host; NEVER disconnect!
  wl_surface* hostSurface = nullptr;  // Borrowed from host; NEVER destroy!
  SDL_Window* hostSdlWindow = nullptr;
  Uint32 hostSdlWindowId = 0;

  wl_event_queue* queue = nullptr;
  wl_display* displayWrapper = nullptr;
  wl_registry* registry = nullptr;
  wl_compositor* compositor = nullptr;
  uint32_t compositorVersion = 0;
  wl_subcompositor* subcompositor = nullptr;
  wl_shm* shm = nullptr;
  wp_viewporter* viewporter = nullptr;
  wp_viewport* viewport = nullptr;
  wp_fractional_scale_manager_v1* fractionalScaleManager = nullptr;
  wp_fractional_scale_v1* fractionalScale = nullptr;
  wl_surface* childSurface = nullptr;
  wl_subsurface* subsurface = nullptr;
  uint32_t preferredScale120 = 120;  // Wayland 120ths (120 = 1.0x, 160 = 4/3x)
  uint32_t logicalWidth = 0;
  uint32_t logicalHeight = 0;
};

void WaylandPreferredScale(void* data, wp_fractional_scale_v1* /*obj*/,
                           uint32_t scale) {
  auto* state = static_cast<WaylandSubsurfaceState*>(data);
  if (state && scale > 0) {
    state->preferredScale120 = scale;
  }
}

const WpFractionalScaleV1Listener g_wpFractionalScaleListener = {
    WaylandPreferredScale,
};

void WaylandRegistryGlobal(void* data, wl_registry* registry, uint32_t name,
                           const char* interface, uint32_t version) {
  auto* state = static_cast<WaylandSubsurfaceState*>(data);
  if (!state || !interface) {
    return;
  }

  if (std::strcmp(interface, wl_compositor_interface.name) == 0 &&
      !state->compositor) {
    const uint32_t bindVer = std::min<uint32_t>(version, 4);
    state->compositor = static_cast<wl_compositor*>(
        wl_registry_bind(registry, name, &wl_compositor_interface, bindVer));
    state->compositorVersion = bindVer;
  } else if (std::strcmp(interface, wl_subcompositor_interface.name) == 0 &&
             !state->subcompositor) {
    state->subcompositor = static_cast<wl_subcompositor*>(
        wl_registry_bind(registry, name, &wl_subcompositor_interface, 1));
  } else if (std::strcmp(interface, wl_shm_interface.name) == 0 &&
             !state->shm) {
    state->shm = static_cast<wl_shm*>(
        wl_registry_bind(registry, name, &wl_shm_interface, 1));
  } else if (std::strcmp(interface, g_wpViewporterInterface.name) == 0 &&
             !state->viewporter) {
    state->viewporter = static_cast<wp_viewporter*>(
        wl_registry_bind(registry, name, &g_wpViewporterInterface, 1));
  } else if (std::strcmp(interface,
                         g_wpFractionalScaleManagerV1Interface.name) == 0 &&
             !state->fractionalScaleManager) {
    state->fractionalScaleManager =
        static_cast<wp_fractional_scale_manager_v1*>(wl_registry_bind(
            registry, name, &g_wpFractionalScaleManagerV1Interface, 1));
  }
}

void WaylandRegistryGlobalRemove(void* /*data*/, wl_registry* /*registry*/,
                                 uint32_t /*name*/) {}

const wl_registry_listener g_waylandRegistryListener = {
    WaylandRegistryGlobal,
    WaylandRegistryGlobalRemove,
};

void DestroyWaylandSubsurfaceState(WaylandSubsurfaceState* state,
                                   bool commitParentIfAlive) {
  if (!state) {
    return;
  }

  // If the borrowed wl_display* belonged to an SDL host window and SDL's video
  // subsystem has already shut down (e.g. host called SDL_Quit() before
  // grGlideShutdown() or static ~BackendManager()), wl_display_disconnect() has
  // already freed hostDisplay. Marshaling Wayland proxy destroys into a freed
  // wl_display* triggers a SIGSEGV inside libwayland-client.
  if (state->hostSdlWindow != nullptr && SDL_WasInit(SDL_INIT_VIDEO) == 0) {
    delete state;
    return;
  }

  // Destroy surface-attached extensions BEFORE childSurface.
  if (state->fractionalScale) {
    WpFractionalScaleDestroy(state->fractionalScale);
    state->fractionalScale = nullptr;
  }
  if (state->viewport) {
    WpViewportDestroy(state->viewport);
    state->viewport = nullptr;
  }
  if (state->subsurface) {
    wl_subsurface_destroy(state->subsurface);
    state->subsurface = nullptr;
  }
  if (state->childSurface) {
    wl_surface_destroy(state->childSurface);
    state->childSurface = nullptr;
  }

  if (commitParentIfAlive && state->hostDisplay && state->hostSurface) {
    const bool parentStillAlive =
        (state->hostSdlWindow == nullptr) ||
        (SDL_WasInit(SDL_INIT_VIDEO) != 0 &&
         SDL_GetWindowFromID(state->hostSdlWindowId) == state->hostSdlWindow);
    if (parentStillAlive) {
      wl_surface_commit(state->hostSurface);
      wl_display_flush(state->hostDisplay);
    }
  }

  if (state->fractionalScaleManager) {
    WpFractionalScaleManagerDestroy(state->fractionalScaleManager);
    state->fractionalScaleManager = nullptr;
  }
  if (state->viewporter) {
    WpViewporterDestroy(state->viewporter);
    state->viewporter = nullptr;
  }
  if (state->shm) {
    wl_shm_destroy(state->shm);
    state->shm = nullptr;
  }
  if (state->subcompositor) {
    wl_subcompositor_destroy(state->subcompositor);
    state->subcompositor = nullptr;
  }
  if (state->compositor) {
    wl_compositor_destroy(state->compositor);
    state->compositor = nullptr;
  }
  if (state->registry) {
    wl_registry_destroy(state->registry);
    state->registry = nullptr;
  }
  if (state->displayWrapper) {
    wl_proxy_wrapper_destroy(state->displayWrapper);
    state->displayWrapper = nullptr;
  }
  if (state->queue) {
    wl_event_queue_destroy(state->queue);
    state->queue = nullptr;
  }

  delete state;
}

bool IsWaylandHostScaleToDisplay(SDL_Window* hostWin, uint32_t winW,
                                 uint32_t winH, uint32_t pixW, uint32_t pixH,
                                 uint32_t preferredScale120) {
  // No display scaling active -> logical == physical.
  if (!hostWin || preferredScale120 <= 120) {
    return false;
  }
  // If SDL already separated logical (win) and physical (pix) sizes, winW x
  // winH is already in Wayland logical surface coordinates.
  if (pixW != winW || pixH != winH) {
    return false;
  }

  // Respect explicit SDL hint / environment override if present.
  const char* hint = SDL_GetHint("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY");
  if (!hint || hint[0] == '\0') {
    hint = std::getenv("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY");
  }
  if (hint && hint[0] != '\0') {
    return (std::strcmp(hint, "1") == 0 || std::strcmp(hint, "true") == 0 ||
            std::strcmp(hint, "TRUE") == 0);
  }

  // If ALLOW_HIGHDPI is set on a scaled display yet SDL reports win == pix,
  // SDL is operating in 1:1 physical-pixel scale-to-display mode (where SDL
  // sets wp_viewport.set_destination(pix * 120 / preferred_scale)).
  if (hostWin &&
      (SDL_GetWindowFlags(hostWin) & SDL_WINDOW_ALLOW_HIGHDPI) != 0) {
    return true;
  }

  // sdl2-compat (SDL 2.32.50+ backed by SDL3, default on Arch/CachyOS/Fedora)
  // enables scale-to-display by default on Wayland even for non-ALLOW_HIGHDPI
  // apps (including DOSBox-X and patched SVN DOSBox).
  SDL_version ver{};
  SDL_GetVersion(&ver);
  const char* rev = SDL_GetRevision();
  const bool isSdl2Compat =
      (ver.major == 2 &&
       (ver.minor > 32 || (ver.minor == 32 && ver.patch >= 50))) ||
      (rev != nullptr && (std::strstr(rev, "sdl2-compat") != nullptr ||
                          std::strstr(rev, "release-3.") != nullptr ||
                          std::strstr(rev, "SDL3") != nullptr));
  return isSdl2Compat;
}

void QueryWaylandHostSizes(SDL_Window* hostWin, uint32_t fallbackW,
                           uint32_t fallbackH, uint32_t preferredScale120,
                           uint32_t& outLogicalW, uint32_t& outLogicalH,
                           uint32_t& outPixelW, uint32_t& outPixelH,
                           int32_t& outScale, bool& outScaleToDisplay) {
  int winW = 0;
  int winH = 0;
  int pixW = 0;
  int pixH = 0;

  if (hostWin) {
    SDL_GetWindowSize(hostWin, &winW, &winH);
#if SDL_VERSION_ATLEAST(2, 26, 0)
    SDL_GetWindowSizeInPixels(hostWin, &pixW, &pixH);
#else
    pixW = winW;
    pixH = winH;
#endif
  }

  if (winW <= 0 || winH <= 0) {
    winW = (pixW > 0) ? pixW : static_cast<int>(fallbackW);
    winH = (pixH > 0) ? pixH : static_cast<int>(fallbackH);
  }
  if (pixW <= 0 || pixH <= 0) {
    pixW = winW;
    pixH = winH;
  }

  const uint32_t clampedWinW = static_cast<uint32_t>(std::max(1, winW));
  const uint32_t clampedWinH = static_cast<uint32_t>(std::max(1, winH));
  outPixelW = static_cast<uint32_t>(std::max(1, pixW));
  outPixelH = static_cast<uint32_t>(std::max(1, pixH));

  outScaleToDisplay = IsWaylandHostScaleToDisplay(
      hostWin, clampedWinW, clampedWinH, outPixelW, outPixelH,
      preferredScale120);

  if (outScaleToDisplay && preferredScale120 > 0) {
    // Match SDL3's scale-to-display wp_viewport destination size:
    // logical = round(pixels * 120 / preferred_scale).
    outLogicalW = std::max<uint32_t>(
        1, static_cast<uint32_t>(
               (static_cast<uint64_t>(outPixelW) * 120ULL +
                preferredScale120 / 2ULL) /
               preferredScale120));
    outLogicalH = std::max<uint32_t>(
        1, static_cast<uint32_t>(
               (static_cast<uint64_t>(outPixelH) * 120ULL +
                preferredScale120 / 2ULL) /
               preferredScale120));
  } else {
    outLogicalW = clampedWinW;
    outLogicalH = clampedWinH;
  }

  if (outLogicalW > 0 && outPixelW >= outLogicalW) {
    outScale = std::max<int32_t>(
        1, static_cast<int32_t>((outPixelW + outLogicalW / 2) / outLogicalW));
  } else {
    outScale = 1;
  }
}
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
    if (HWND appHwnd = FindWin32ProcessHostHwnd()) {
      GLIDE_LOG(INFO, "WSI",
                "NativeSurfaceHost: hWnd=0 resolved to active process HWND "
                    << static_cast<void*>(appHwnd)
                    << " (authentic 3dfx Win32 attachment).");
      if (AttachWin32Embedded(static_cast<void*>(appHwnd),
                              isolateWin32GpuSurface)) {
        return true;
      }
    }
    return AttachWin32Standalone(m_guestWidth, m_guestHeight, title,
                                 windowScale);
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

bool NativeSurfaceHost::AttachWin32Standalone(uint32_t guestW, uint32_t guestH,
                                              const std::string& title,
                                              uint32_t windowScale) {
#if defined(_WIN32)
  HINSTANCE hInst = GetWin32ModuleInstance();
  EnsureWin32WindowClassesRegistered(hInst);

  const uint32_t clampedScale = std::clamp<uint32_t>(windowScale, 1u, 8u);
  const int clientW = static_cast<int>(guestW * clampedScale);
  const int clientH = static_cast<int>(guestH * clampedScale);

  DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
  int winW = clientW;
  int winH = clientH;
  int posX = CW_USEDEFAULT;
  int posY = CW_USEDEFAULT;

  RECT monRc{};
  if (m_fullscreen && m_win32RestoreDisplayMode) {
    RestoreWin32DisplayModeIfNeeded(nullptr);
  }
  if (m_fullscreen && GetWin32MonitorRect(nullptr, monRc)) {
    style = WS_POPUP | WS_VISIBLE;
    posX = monRc.left;
    posY = monRc.top;
    winW = monRc.right - monRc.left;
    winH = monRc.bottom - monRc.top;
  } else {
    RECT rc{0, 0, clientW, clientH};
    AdjustWindowRect(&rc, style, FALSE);
    winW = rc.right - rc.left;
    winH = rc.bottom - rc.top;

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    posX = (screenW > winW) ? (screenW - winW) / 2 : CW_USEDEFAULT;
    posY = (screenH > winH) ? (screenH - winH) / 2 : CW_USEDEFAULT;
  }

  const char* windowTitle =
      title.empty() ? "3dfx glide-ng Presentation Console" : title.c_str();
  HWND hwnd = CreateWindowExA(0, kWin32StandaloneClass, windowTitle, style,
                              posX, posY, winW, winH, nullptr, nullptr, hInst,
                              nullptr);
  if (!hwnd) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: CreateWindowExA failed (err="
                  << GetLastError() << ").");
    return false;
  }

  SetWindowLongPtrA(hwnd, GWLP_USERDATA,
                    reinterpret_cast<LONG_PTR>(&m_quitRequested));
  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);

  RECT actualRc{};
  GetClientRect(hwnd, &actualRc);
  m_win32Hinstance = static_cast<void*>(hInst);
  m_win32ParentHwnd = nullptr;
  m_win32Hwnd = static_cast<void*>(hwnd);
  m_win32OwnsHwnd = true;
  m_mode = Mode::Win32Window;
  m_pixelWidth = (actualRc.right > actualRc.left)
                     ? static_cast<uint32_t>(actualRc.right - actualRc.left)
                     : static_cast<uint32_t>(clientW);
  m_pixelHeight = (actualRc.bottom > actualRc.top)
                      ? static_cast<uint32_t>(actualRc.bottom - actualRc.top)
                      : static_cast<uint32_t>(clientH);
  m_lastPollTime = {};
  m_postAttachForcePolls = 4;

  PollEvents(/*force=*/true);

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in Win32Window mode (hwnd="
                << m_win32Hwnd << ", guest=" << m_guestWidth << "x"
                << m_guestHeight << ", drawable=" << m_pixelWidth << "x"
                << m_pixelHeight << ").");
  return true;
#else
  (void)guestW;
  (void)guestH;
  (void)title;
  (void)windowScale;
  return false;
#endif
}

bool NativeSurfaceHost::AttachWin32Embedded(void* parentHwndPtr,
                                            bool isolateGpuSurface) {
#if defined(_WIN32)
  HWND parent = static_cast<HWND>(parentHwndPtr);
  if (!parent || !IsWindow(parent)) {
    return false;
  }

  HINSTANCE hInst = GetWin32ModuleInstance();
  EnsureWin32WindowClassesRegistered(hInst);

  m_win32Hinstance = static_cast<void*>(hInst);
  m_win32ParentHwnd = parentHwndPtr;
  m_win32Hwnd = parentHwndPtr;
  m_win32OwnsHwnd = false;
  m_win32OwnsOverlay = false;
  m_mode = Mode::Win32Embedded;

  m_win32SurfaceInvalidated = false;
  m_win32PassthruSuspended.store(false, std::memory_order_relaxed);
  m_win32PendingForeground.store(false, std::memory_order_relaxed);
  m_win32PendingInitialFocus.store(false, std::memory_order_relaxed);
  m_win32PendingOverlayRestack.store(false, std::memory_order_relaxed);
  m_win32ResetFullscreenTracking.store(false, std::memory_order_relaxed);

  bool appliedAtAttach = false;
  if (m_fullscreen) {
    if (m_win32RestoreDisplayMode) {
      RestoreWin32DisplayModeIfNeeded(parent);
    }
    appliedAtAttach =
        ApplyWin32EmbeddedFullscreenIfNeeded(/*restoreIfIconic=*/true);
  }

  // Isolate GPU surfaces (Vulkan / WGL) onto a transient owned top-level
  // WS_POPUP overlay when the host HWND is a visible top-level window on the
  // calling thread: unlike WS_CHILD, an owned WS_POPUP gets Wine's native
  // top-level Vulkan/WGL surface (no child blit fallback or GDI flush wipe on
  // pause screens), forwards all input via HTTRANSPARENT / MA_NOACTIVATEANDEAT,
  // and leaves the host HWND's pixel format and client X11/Vulkan state
  // untouched when returning to DirectDraw menus after grSstWinClose().
  const bool parentOnCurrentThread =
      (GetWindowThreadProcessId(parent, nullptr) == GetCurrentThreadId());
  const bool parentIsTopLevel =
      ((GetWindowLongA(parent, GWL_STYLE) & WS_CHILD) == 0);
  const bool parentVisible =
      (IsWindowVisible(parent) != FALSE && !IsIconic(parent));
  if (ShouldUseWin32OverlayWindow(isolateGpuSurface, parentOnCurrentThread,
                                  parentIsTopLevel, parentVisible)) {
    RECT parentRc{};
    POINT topLeft{0, 0};
    if (GetClientRect(parent, &parentRc) &&
        ClientToScreen(parent, &topLeft)) {
      const int ovW = (parentRc.right > parentRc.left)
                          ? (parentRc.right - parentRc.left)
                          : static_cast<int>(m_guestWidth);
      const int ovH = (parentRc.bottom > parentRc.top)
                          ? (parentRc.bottom - parentRc.top)
                          : static_cast<int>(m_guestHeight);
      const bool parentTopmost =
          ((GetWindowLongA(parent, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
      const DWORD ovExStyle =
          static_cast<DWORD>(ComputeWin32OverlayExStyle(parentTopmost));
      const DWORD ovStyle = WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
      // Guard overlay creation/mapping under inAdjust + post-show settle grace
      // so transient X11/XWayland FocusOut bursts (WM_CANCELMODE /
      // WM_ACTIVATEAPP(FALSE) / WM_KILLFOCUS) emitted while Wine maps the
      // owned WS_POPUP cannot trick the host app into thinking it was
      // Alt-Tabbed out (e.g. NFS: Porsche Unleashed pausing on a black screen).
      struct OverlayAdjustGuard {
        NativeSurfaceHost& host;
        bool prevAdjust;
        explicit OverlayAdjustGuard(NativeSurfaceHost& h)
            : host(h), prevAdjust(h.m_inWin32FullscreenAdjust) {
          host.m_inWin32FullscreenAdjust = true;
          host.SyncWin32SubclassState();
        }
        ~OverlayAdjustGuard() {
          host.m_inWin32FullscreenAdjust = prevAdjust;
          host.SyncWin32SubclassState();
        }
      } overlayGuard(*this);
      HWND overlay = CreateWindowExA(ovExStyle, kWin32OverlayClass, "",
                                     ovStyle, topLeft.x, topLeft.y, ovW, ovH,
                                     parent, nullptr, hInst, nullptr);
      if (overlay != nullptr) {
        m_win32Hwnd = static_cast<void*>(overlay);
        m_win32OwnsHwnd = true;
        m_win32OwnsOverlay = true;
        SyncWin32SubclassState();
        SetWindowLongPtrA(overlay, GWLP_USERDATA, m_fullscreen ? 1 : 0);
        ShowWindow(overlay, SW_SHOWNOACTIVATE);
        MSG peekMsg{};
        PeekMessageA(&peekMsg, overlay, 0, 0, PM_NOREMOVE);
        if (RedirectWin32OverlayFocusToOwner(overlay)) {
          m_win32PendingOverlayRestack.store(true, std::memory_order_relaxed);
        }
        if (m_win32SubclassInstalled) {
          ArmWin32DeactivateGrace(parent);
        }
      } else {
        GLIDE_LOG(WARN, "WSI",
                  "NativeSurfaceHost: CreateWindowExA failed for Win32 GPU "
                  "overlay (err="
                      << GetLastError()
                      << "); falling back to direct host HWND attachment.");
      }
    }
  }

  HideWin32EmbeddedChildren();
  RefreshWin32SurfaceFingerprint();
  if (appliedAtAttach) {
    // Schedule a one-shot deferred focus/foreground check outside grSstWinOpen
    // so the host WM delivers keyboard/audio focus to the expanded HWND.
    m_win32PendingInitialFocus.store(true, std::memory_order_relaxed);
  }

  RECT rc{};
  GetClientRect(static_cast<HWND>(m_win32Hwnd), &rc);
  const int w = (rc.right > rc.left) ? (rc.right - rc.left)
                                     : static_cast<int>(m_guestWidth);
  const int h = (rc.bottom > rc.top) ? (rc.bottom - rc.top)
                                     : static_cast<int>(m_guestHeight);

  m_pixelWidth = static_cast<uint32_t>(std::max(1, w));
  m_pixelHeight = static_cast<uint32_t>(std::max(1, h));

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in Win32Embedded mode (parent="
                << m_win32ParentHwnd << ", surface=" << m_win32Hwnd
                << ", ownedOverlay=" << (m_win32OwnsOverlay ? "yes" : "no")
                << ", fullscreen=" << (m_fullscreen ? "yes" : "no")
                << ", drawable=" << m_pixelWidth << "x" << m_pixelHeight
                << ").");
  LogWin32ProcessWindowsDebug(parent, "post-AttachWin32Embedded");
  // Post a benign WM_NULL so games sleeping in WaitMessage() while deactivated
  // (where WM_ACTIVATEAPP/WM_SETFOCUS are dispatched synchronously as sent
  // messages and call grSstWinOpen() without causing WaitMessage() to return)
  // immediately wake up and render their first frame upon Alt+Tab return.
  PostMessageA(parent, WM_NULL, 0, 0);
  return true;
#else
  (void)parentHwndPtr;
  (void)isolateGpuSurface;
  return false;
#endif
}

void NativeSurfaceHost::SyncWin32OverlayWindow(bool* outBecameVisible,
                                               bool forceRestack) {
  if (outBecameVisible) {
    *outBecameVisible = false;
  }
#if defined(_WIN32)
  if (!m_win32OwnsOverlay || !m_win32ParentHwnd || !m_win32Hwnd) {
    return;
  }
  HWND parent = static_cast<HWND>(m_win32ParentHwnd);
  HWND overlay = static_cast<HWND>(m_win32Hwnd);
  if (!IsWindow(overlay)) {
    return;
  }

  MSG msg{};
  while (PeekMessageA(&msg, overlay, 0, 0, PM_REMOVE)) {
    if (msg.message == WM_QUIT) {
      PostQuitMessage(static_cast<int>(msg.wParam));
      break;
    }
    if (NativeSurfaceHost::IsWin32OverlayForwardedInputMessage(
            static_cast<uint32_t>(msg.message))) {
      if (IsWindow(parent)) {
        PostMessageA(parent, msg.message, msg.wParam, msg.lParam);
      }
      continue;
    }
    DispatchMessageA(&msg);
    if (!IsWindow(overlay)) {
      return;
    }
  }

  RECT clientRc{};
  const bool hasClientRect =
      IsWindow(parent) && GetClientRect(parent, &clientRc) &&
      clientRc.right > clientRc.left && clientRc.bottom > clientRc.top;
  const bool shouldShow =
      IsWindow(parent) && IsWindowVisible(parent) && !IsIconic(parent) &&
      !m_win32PassthruSuspended.load(std::memory_order_relaxed) && hasClientRect;

  const bool wasVisible = (IsWindowVisible(overlay) != FALSE);
  if (!shouldShow) {
    if (wasVisible) {
      ShowWindow(overlay, SW_HIDE);
    }
    return;
  }

  bool redirectedFocus = false;
  const bool overlayHasFocusOrActivation =
      (GetForegroundWindow() == overlay || GetActiveWindow() == overlay ||
       GetFocus() == overlay);
  const bool parentUsableForFocus =
      IsWindow(parent) && IsWindowVisible(parent) && !IsIconic(parent) &&
      IsWindowEnabled(parent);
  if (ShouldRedirectWin32OverlayFocus(
          overlayHasFocusOrActivation, parentUsableForFocus,
          m_win32PassthruSuspended.load(std::memory_order_relaxed))) {
    if (RedirectWin32OverlayFocusToOwner(overlay)) {
      redirectedFocus = true;
      GLIDE_LOG(DEBUG, "WSI",
                "SyncWin32OverlayWindow: redirected focus from overlay "
                    << static_cast<void*>(overlay) << " back to parent HWND "
                    << static_cast<void*>(parent));
    }
  }

  POINT topLeft{clientRc.left, clientRc.top};
  if (!ClientToScreen(parent, &topLeft)) {
    return;
  }
  const int targetW = clientRc.right - clientRc.left;
  const int targetH = clientRc.bottom - clientRc.top;
  const bool parentTopmost =
      ((GetWindowLongA(parent, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
  const bool overlayTopmost =
      ((GetWindowLongA(overlay, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);

  RECT ovRc{};
  GetWindowRect(overlay, &ovRc);
  const bool sameRect =
      (ovRc.left == topLeft.x && ovRc.top == topLeft.y &&
       (ovRc.right - ovRc.left) == targetW &&
       (ovRc.bottom - ovRc.top) == targetH);
  const bool sameTopmost = (parentTopmost == overlayTopmost);

  bool subclassPendingRestack = false;
  {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    auto it = g_win32Subclasses.find(parent);
    if (it != g_win32Subclasses.end() && it->second.pendingOverlayRestack) {
      it->second.pendingOverlayRestack = false;
      subclassPendingRestack = true;
    }
  }
  const bool needRestack =
      forceRestack || redirectedFocus || subclassPendingRestack ||
      m_win32PendingOverlayRestack.exchange(false, std::memory_order_relaxed);
  const bool needZOrderUpdate = ShouldRestackWin32OverlayAboveOwner(
      wasVisible, sameTopmost, needRestack);

  SetWindowLongPtrA(overlay, GWLP_USERDATA, m_fullscreen ? 1 : 0);

  if (wasVisible && sameRect && !needZOrderUpdate) {
    return;
  }

  UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW;
  HWND insertAfter = nullptr;
  if (!needZOrderUpdate) {
    flags |= SWP_NOZORDER;
  } else if (!sameTopmost) {
    insertAfter = parentTopmost ? HWND_TOPMOST : HWND_NOTOPMOST;
  } else {
    insertAfter = parentTopmost ? HWND_TOPMOST : HWND_TOP;
  }
  if (sameRect) {
    flags |= SWP_NOMOVE | SWP_NOSIZE;
  }
  if (!wasVisible) {
    const bool prevAdjust = m_inWin32FullscreenAdjust;
    m_inWin32FullscreenAdjust = true;
    SyncWin32SubclassState();
    SetWindowPos(overlay, insertAfter, topLeft.x, topLeft.y, targetW, targetH,
                 flags);
    m_inWin32FullscreenAdjust = prevAdjust;
    SyncWin32SubclassState();
    if (m_win32SubclassInstalled) {
      ArmWin32DeactivateGrace(parent);
    }
    if (outBecameVisible) {
      *outBecameVisible = true;
    }
    GLIDE_LOG(DEBUG, "WSI",
              "SyncWin32OverlayWindow: showed overlay "
                  << static_cast<void*>(overlay) << " (" << topLeft.x << ","
                  << topLeft.y << " " << targetW << "x" << targetH
                  << ") for parent HWND " << static_cast<void*>(parent));
  } else {
    SetWindowPos(overlay, insertAfter, topLeft.x, topLeft.y, targetW, targetH,
                 flags);
    if (needRestack) {
      GLIDE_LOG(DEBUG, "WSI",
                "SyncWin32OverlayWindow: restacked overlay "
                    << static_cast<void*>(overlay) << " above parent HWND "
                    << static_cast<void*>(parent));
    }
  }
#else
  (void)forceRestack;
#endif
}

void NativeSurfaceHost::InstallWin32FullscreenSubclass() {
#if defined(_WIN32)
  if (!m_fullscreen || m_mode != Mode::Win32Embedded || !m_win32ParentHwnd) {
    return;
  }
  HWND hwnd = static_cast<HWND>(m_win32ParentHwnd);
  if (!IsWindow(hwnd)) {
    return;
  }
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid != GetCurrentProcessId()) {
    return;
  }
  const LONG_PTR targetProc =
      reinterpret_cast<LONG_PTR>(&GlideWin32EmbeddedSubclassProc);
  const bool isUnicode = (IsWindowUnicode(hwnd) != FALSE);
  const LONG_PTR curProc = isUnicode ? GetWindowLongPtrW(hwnd, GWLP_WNDPROC)
                                     : GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
  if (curProc == targetProc) {
    m_win32SubclassInstalled = true;
    SyncWin32SubclassState();
    if (!m_win32PassthruSuspended.load(std::memory_order_relaxed)) {
      RefreshWin32ClientCursor(hwnd, /*suppress=*/true);
    }
    return;
  }
  bool alreadyChained = false;
  {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    auto it = g_win32Subclasses.find(hwnd);
    if (it != g_win32Subclasses.end() && it->second.origProc != nullptr) {
      // Our subclass is already underneath a chained foreign hook (e.g.
      // Wine DirectDraw/wined3d). Never double-hook and risk a recursion cycle.
      it->second.active = true;
      it->second.hasDeactivateGrace = false;
      it->second.loggedDeactivateGrace = false;
      it->second.passthruSuspended =
          m_win32PassthruSuspended.load(std::memory_order_relaxed);
      it->second.guestW = m_guestWidth;
      it->second.guestH = m_guestHeight;
      m_win32SubclassInstalled = true;
      alreadyChained = true;
    } else {
      Win32FullscreenSubclassEntry e{};
      e.origProc = reinterpret_cast<WNDPROC>(curProc);
      e.isUnicode = isUnicode;
      e.active = true;
      e.passthruSuspended =
          m_win32PassthruSuspended.load(std::memory_order_relaxed);
      e.inAdjust = m_inWin32FullscreenAdjust;
      e.guestW = m_guestWidth;
      e.guestH = m_guestHeight;
      g_win32Subclasses[hwnd] = e;
    }
  }
  if (alreadyChained) {
    if (!m_win32PassthruSuspended.load(std::memory_order_relaxed)) {
      RefreshWin32ClientCursor(hwnd, /*suppress=*/true);
    }
    return;
  }
  SetLastError(0);
  const LONG_PTR prev =
      isUnicode ? SetWindowLongPtrW(hwnd, GWLP_WNDPROC, targetProc)
                : SetWindowLongPtrA(hwnd, GWLP_WNDPROC, targetProc);
  if (prev == 0 && GetLastError() != 0) {
    GLIDE_LOG(WARN, "WSI",
              "InstallWin32FullscreenSubclass: SetWindowLongPtr failed on HWND "
                  << static_cast<void*>(hwnd) << " err=" << GetLastError());
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    g_win32Subclasses.erase(hwnd);
    return;
  }
  if (prev != targetProc && prev != 0) {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    auto it = g_win32Subclasses.find(hwnd);
    if (it != g_win32Subclasses.end()) {
      it->second.origProc = reinterpret_cast<WNDPROC>(prev);
    }
  }
  m_win32SubclassInstalled = true;
  if (!m_win32PassthruSuspended.load(std::memory_order_relaxed)) {
    RefreshWin32ClientCursor(hwnd, /*suppress=*/true);
  }
  GLIDE_LOG(DEBUG, "WSI",
            "InstallWin32FullscreenSubclass: installed on HWND "
                << static_cast<void*>(hwnd) << " unicode=" << (isUnicode ? 1 : 0)
                << " origProc=0x" << std::hex
                << static_cast<uintptr_t>(prev != 0 ? prev : curProc)
                << " targetProc=0x" << static_cast<uintptr_t>(targetProc)
                << std::dec);
#endif
}

void NativeSurfaceHost::UninstallWin32FullscreenSubclass() {
#if defined(_WIN32)
  if (!m_win32ParentHwnd) {
    m_win32SubclassInstalled = false;
    return;
  }
  HWND hwnd = static_cast<HWND>(m_win32ParentHwnd);
  WNDPROC origProc = nullptr;
  bool isUnicode = false;
  bool found = false;
  {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    auto it = g_win32Subclasses.find(hwnd);
    if (it != g_win32Subclasses.end()) {
      origProc = it->second.origProc;
      isUnicode = it->second.isUnicode;
      it->second.overlayHwnd = nullptr;
      it->second.active = false;
      it->second.passthruSuspended = false;
      it->second.inAdjust = false;
      it->second.hasDeactivateGrace = false;
      it->second.loggedDeactivateGrace = false;
      found = true;
    }
  }
  if (found && IsWindow(hwnd) && origProc != nullptr) {
    const LONG_PTR curProc = isUnicode ? GetWindowLongPtrW(hwnd, GWLP_WNDPROC)
                                       : GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
    const LONG_PTR ourProc =
        reinterpret_cast<LONG_PTR>(&GlideWin32EmbeddedSubclassProc);
    if (curProc == ourProc) {
      if (isUnicode) {
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(origProc));
      } else {
        SetWindowLongPtrA(hwnd, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(origProc));
      }
      std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
      g_win32Subclasses.erase(hwnd);
      GLIDE_LOG(DEBUG, "WSI",
                "UninstallWin32FullscreenSubclass: restored origProc=0x"
                    << std::hex << reinterpret_cast<uintptr_t>(origProc)
                    << std::dec << " on HWND " << static_cast<void*>(hwnd));
    } else {
      if (ShouldPinWin32ModuleOnSubclassDetach(
              found, /*hwndAlive=*/true, origProc != nullptr,
              static_cast<uintptr_t>(curProc),
              static_cast<uintptr_t>(ourProc))) {
        PinWin32ModuleForChainedSubclass(
            hwnd, static_cast<uintptr_t>(curProc),
            "UninstallWin32FullscreenSubclass");
      }
      GLIDE_LOG(DEBUG, "WSI",
                "UninstallWin32FullscreenSubclass: foreign curProc=0x"
                    << std::hex << static_cast<uintptr_t>(curProc)
                    << " != ourProc=0x" << static_cast<uintptr_t>(ourProc)
                    << std::dec << " on HWND " << static_cast<void*>(hwnd)
                    << "; left passive passthrough entry.");
    }
    // If another DLL (e.g. wined3d) chained a WndProc above ours, leave the
    // map entry alive with `active = false` so GlideWin32EmbeddedSubclassProc
    // stays a transparent pass-through until WM_NCDESTROY!
  } else if (found) {
    std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
    g_win32Subclasses.erase(hwnd);
  }
  if (found && IsWindow(hwnd)) {
    RefreshWin32ClientCursor(hwnd, /*suppress=*/false);
  }
  m_win32SubclassInstalled = false;
#endif
}

void NativeSurfaceHost::SyncWin32SubclassState() {
#if defined(_WIN32)
  if (!m_win32ParentHwnd || !m_win32SubclassInstalled) {
    return;
  }
  HWND hwnd = static_cast<HWND>(m_win32ParentHwnd);
  std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
  auto it = g_win32Subclasses.find(hwnd);
  if (it != g_win32Subclasses.end()) {
    it->second.overlayHwnd =
        m_win32OwnsOverlay ? static_cast<HWND>(m_win32Hwnd) : nullptr;
    it->second.active = m_fullscreen;
    it->second.passthruSuspended =
        m_win32PassthruSuspended.load(std::memory_order_relaxed);
    it->second.inAdjust = m_inWin32FullscreenAdjust;
    it->second.guestW = m_guestWidth;
    it->second.guestH = m_guestHeight;
    if (m_win32FullscreenApplied) {
      it->second.appliedW =
          m_win32AppliedMonRect[2] - m_win32AppliedMonRect[0];
      it->second.appliedH =
          m_win32AppliedMonRect[3] - m_win32AppliedMonRect[1];
    }
  }
#endif
}

bool NativeSurfaceHost::RestoreWin32DisplayModeIfNeeded(void* hwndPtr) {
#if defined(_WIN32)
  if (!m_fullscreen || !m_win32RestoreDisplayMode) {
    return false;
  }
  HWND hwnd = static_cast<HWND>(hwndPtr);
  RECT monRc{};
  std::string deviceName;
  if (!GetWin32MonitorRectAndDevice(hwnd, monRc, deviceName)) {
    return false;
  }
  const uint32_t curW = static_cast<uint32_t>(monRc.right - monRc.left);
  const uint32_t curH = static_cast<uint32_t>(monRc.bottom - monRc.top);
  const char* devPtr = deviceName.empty() ? nullptr : deviceName.c_str();

  DEVMODEA curDm{};
  curDm.dmSize = sizeof(curDm);
  const bool hasCurDm =
      (EnumDisplaySettingsA(devPtr, ENUM_CURRENT_SETTINGS, &curDm) != FALSE);

  DEVMODEA regDm{};
  regDm.dmSize = sizeof(regDm);
  uint32_t regW = 0;
  uint32_t regH = 0;
  if (EnumDisplaySettingsA(devPtr, ENUM_REGISTRY_SETTINGS, &regDm) != FALSE) {
    regW = static_cast<uint32_t>(regDm.dmPelsWidth);
    regH = static_cast<uint32_t>(regDm.dmPelsHeight);
  }

  uint32_t baselineW = 0;
  uint32_t baselineH = 0;
  bool baselineHasDm = false;
  DEVMODEA baselineDm{};
  {
    std::lock_guard<std::mutex> lock(g_win32DisplayBaselineMutex);
    Win32DisplayBaseline& entry = g_win32DisplayBaselines[deviceName];
    const uint64_t curArea = static_cast<uint64_t>(curW) * curH;
    const uint64_t entryArea =
        static_cast<uint64_t>(entry.width) * entry.height;
    if (entry.width == 0u || entry.height == 0u || curArea > entryArea) {
      entry.width = curW;
      entry.height = curH;
      if (hasCurDm) {
        entry.devMode = curDm;
        entry.hasDevMode = true;
      }
    }
    baselineW = entry.width;
    baselineH = entry.height;
    baselineHasDm = entry.hasDevMode;
    baselineDm = entry.devMode;
  }

  if (!ShouldRestoreWin32DisplayMode(m_win32RestoreDisplayMode, m_fullscreen,
                                     curW, curH, m_guestWidth, m_guestHeight,
                                     baselineW, baselineH, regW, regH)) {
    return false;
  }

  struct RestoreDisplayAdjustGuard {
    NativeSurfaceHost& host;
    bool prevAdjust = false;
    bool active = false;
    RestoreDisplayAdjustGuard(NativeSurfaceHost& h, HWND targetHwnd)
        : host(h) {
      if (targetHwnd && host.m_mode == Mode::Win32Embedded &&
          IsWindow(targetHwnd)) {
        host.InstallWin32FullscreenSubclass();
        prevAdjust = host.m_inWin32FullscreenAdjust;
        host.m_inWin32FullscreenAdjust = true;
        host.SyncWin32SubclassState();
        active = true;
      }
    }
    ~RestoreDisplayAdjustGuard() {
      if (active) {
        host.m_inWin32FullscreenAdjust = prevAdjust;
        host.SyncWin32SubclassState();
      }
    }
  } adjustGuard(*this, hwnd);

  MSG peekMsg{};
  auto pollAndQuery = [&](uint32_t& outW, uint32_t& outH) {
    PeekMessageA(&peekMsg, nullptr, 0, 0, PM_NOREMOVE);
    RECT rc{};
    std::string dev;
    if (GetWin32MonitorRectAndDevice(hwnd, rc, dev)) {
      outW = static_cast<uint32_t>(rc.right - rc.left);
      outH = static_cast<uint32_t>(rc.bottom - rc.top);
    }
  };

  uint32_t afterW = curW;
  uint32_t afterH = curH;
  LONG cdsRes = ChangeDisplaySettingsExA(devPtr, nullptr, nullptr, 0, nullptr);
  pollAndQuery(afterW, afterH);

  if (baselineHasDm &&
      (afterW < static_cast<uint32_t>(baselineDm.dmPelsWidth) ||
       afterH < static_cast<uint32_t>(baselineDm.dmPelsHeight))) {
    DEVMODEA targetDm = baselineDm;
    targetDm.dmSize = sizeof(targetDm);
    targetDm.dmDriverExtra = 0;
    targetDm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    if (targetDm.dmBitsPerPel > 0u) {
      targetDm.dmFields |= DM_BITSPERPEL;
    }
    if (targetDm.dmDisplayFrequency > 0u) {
      targetDm.dmFields |= DM_DISPLAYFREQUENCY;
    }
    cdsRes = ChangeDisplaySettingsExA(devPtr, &targetDm, nullptr, 0, nullptr);
    if (cdsRes != DISP_CHANGE_SUCCESSFUL &&
        (targetDm.dmFields & DM_DISPLAYFREQUENCY) != 0u) {
      targetDm.dmFields &= ~static_cast<DWORD>(DM_DISPLAYFREQUENCY);
      cdsRes = ChangeDisplaySettingsExA(devPtr, &targetDm, nullptr, 0, nullptr);
    }
    pollAndQuery(afterW, afterH);
  }

  if (afterW != curW || afterH != curH) {
    m_win32FullscreenApplied = false;
    GLIDE_LOG(INFO, "WSI",
              "NativeSurfaceHost: restored stuck Win32 display mode ("
                  << curW << "x" << curH << " -> " << afterW << "x" << afterH
                  << ", guest=" << m_guestWidth << "x" << m_guestHeight
                  << ", cds=" << cdsRes << ").");
    return true;
  }

  GLIDE_LOG(DEBUG, "WSI",
            "NativeSurfaceHost: Win32 display mode restore did not change "
            "dimensions ("
                << curW << "x" << curH << ", guest=" << m_guestWidth << "x"
                << m_guestHeight << ", cds=" << cdsRes << ").");
  return false;
#else
  (void)hwndPtr;
  return false;
#endif
}

bool NativeSurfaceHost::ApplyWin32EmbeddedFullscreenIfNeeded(
    bool restoreIfIconic) {
#if defined(_WIN32)
  if (!m_fullscreen || m_mode != Mode::Win32Embedded || !m_win32ParentHwnd ||
      m_inWin32FullscreenAdjust ||
      m_win32PassthruSuspended.load(std::memory_order_relaxed)) {
    return false;
  }
  HWND hwnd = static_cast<HWND>(m_win32ParentHwnd);
  if (!IsWindow(hwnd) || !IsWindowVisible(hwnd)) {
    // Defer fullscreen resizing until the host application actually shows its
    // window (avoids flashing a premature black canvas).
    return false;
  }
  const bool wasIconic = (IsIconic(hwnd) != FALSE);
  if (wasIconic && !restoreIfIconic) {
    // Never fight a user-minimized window during steady-state SyncBounds().
    return false;
  }

  RECT monRc{};
  if (!GetWin32MonitorRect(hwnd, monRc)) {
    return false;
  }

  LONG curStyle = GetWindowLongA(hwnd, GWL_STYLE);
  LONG curExStyle = GetWindowLongA(hwnd, GWL_EXSTYLE);
  RECT curRc{};
  GetWindowRect(hwnd, &curRc);
  WINDOWPLACEMENT wp{};
  wp.length = sizeof(wp);
  const bool hasWp = wasIconic && (GetWindowPlacement(hwnd, &wp) != FALSE);

  if (!m_win32FullscreenSaved) {
    const DWORD savedStyleBits =
        static_cast<DWORD>(curStyle) & (wasIconic ? ~WS_MINIMIZE : ~0u);
    const RECT savedRc = hasWp ? wp.rcNormalPosition : curRc;
    m_win32SavedStyle = static_cast<intptr_t>(savedStyleBits);
    m_win32SavedExStyle = static_cast<intptr_t>(curExStyle);
    m_win32SavedRect[0] = static_cast<int32_t>(savedRc.left);
    m_win32SavedRect[1] = static_cast<int32_t>(savedRc.top);
    m_win32SavedRect[2] = static_cast<int32_t>(savedRc.right);
    m_win32SavedRect[3] = static_cast<int32_t>(savedRc.bottom);
    m_win32FullscreenSaved = true;
  }

  constexpr DWORD kChromeStyleMask =
      WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME |
      WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_MAXIMIZE;
  constexpr DWORD kChromeExStyleMask =
      WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE |
      WS_EX_WINDOWEDGE;

  DWORD uStyle = static_cast<DWORD>(curStyle);
  DWORD uExStyle = static_cast<DWORD>(curExStyle);
  bool needStyleFix =
      ((uStyle & kChromeStyleMask) != 0u) || ((uStyle & WS_POPUP) == 0u) ||
      ((uExStyle & kChromeExStyleMask) != 0u);
  const bool needRectFix =
      wasIconic ||
      (curRc.left != monRc.left || curRc.top != monRc.top ||
       curRc.right != monRc.right || curRc.bottom != monRc.bottom);

  // Even when the game window already occupies the exact monitor rectangle
  // (e.g. inside a 640x480 or 800x600 virtual desktop / gamescope), ensure the
  // subclass is installed and keep its state fresh.
  if (!needStyleFix && !needRectFix) {
    if (!m_win32SubclassInstalled) {
      InstallWin32FullscreenSubclass();
    } else {
      SyncWin32SubclassState();
    }
    return false;
  }

  // If the host window manager clamped our previous fullscreen SetWindowPos
  // (e.g. a top panel or tiling WM) and neither the monitor rect nor the
  // window's settled rect/style has changed since then, accept the clamped
  // geometry instead of spamming SetWindowPos on every SwapBuffers() frame.
  if (!wasIconic && !needStyleFix && m_win32FullscreenApplied) {
    const bool sameMon =
        (monRc.left == m_win32AppliedMonRect[0] &&
         monRc.top == m_win32AppliedMonRect[1] &&
         monRc.right == m_win32AppliedMonRect[2] &&
         monRc.bottom == m_win32AppliedMonRect[3]);
    const bool sameSettled =
        (curRc.left == m_win32SettledRect[0] &&
         curRc.top == m_win32SettledRect[1] &&
         curRc.right == m_win32SettledRect[2] &&
         curRc.bottom == m_win32SettledRect[3]);
    if (sameMon && sameSettled) {
      return false;
    }
  }

  // Install the re-entrancy-safe WndProc subclass BEFORE un-minimizing,
  // mutating styles, or resizing so WM_GETMINMAXINFO clamps and re-entrant
  // WM_ACTIVATE / WM_SETFOCUS / WM_WINDOWPOSCHANGED / WM_SIZE callbacks (e.g.
  // Unreal FMemCache, CyberGladiators, Hitman 47) are intercepted cleanly on
  // the very first window transition.
  InstallWin32FullscreenSubclass();

  struct ReentrancyGuard {
    NativeSurfaceHost& host;
    bool& flag;
    explicit ReentrancyGuard(NativeSurfaceHost& h, bool& f)
        : host(h), flag(f) {
      flag = true;
      host.SyncWin32SubclassState();
    }
    ~ReentrancyGuard() {
      flag = false;
      host.SyncWin32SubclassState();
    }
  } guard(*this, m_inWin32FullscreenAdjust);

  if (wasIconic) {
    // Restore minimized windows directly to the target fullscreen monitor rect
    // under the inAdjust guard so (1) the window does not visibly flash its
    // small pre-fullscreen rect first and (2) synchronous WM_ACTIVATE /
    // WM_SETFOCUS cannot re-enter grSstWinOpen().
    if (hasWp) {
      wp.flags = 0;
      wp.showCmd = SW_SHOWNORMAL;
      wp.rcNormalPosition = monRc;
      SetWindowPlacement(hwnd, &wp);
    }
    if (IsIconic(hwnd)) {
      ShowWindow(hwnd, SW_RESTORE);
    }
    curStyle = GetWindowLongA(hwnd, GWL_STYLE);
    curExStyle = GetWindowLongA(hwnd, GWL_EXSTYLE);
    uStyle = static_cast<DWORD>(curStyle);
    uExStyle = static_cast<DWORD>(curExStyle);
    needStyleFix =
        ((uStyle & kChromeStyleMask) != 0u) || ((uStyle & WS_POPUP) == 0u) ||
        ((uExStyle & kChromeExStyleMask) != 0u);
  }

  if (needStyleFix) {
    // Preserve existing WS_VISIBLE state so we do not prematurely show or
    // activate a window before the host application calls ShowWindow().
    const DWORD newStyle =
        (uStyle & ~kChromeStyleMask) | WS_POPUP | WS_CLIPSIBLINGS |
        WS_CLIPCHILDREN;
    const DWORD newExStyle = (uExStyle & ~kChromeExStyleMask);
    SetWindowLongA(hwnd, GWL_STYLE, static_cast<LONG>(newStyle));
    SetWindowLongA(hwnd, GWL_EXSTYLE, static_cast<LONG>(newExStyle));
  }

  const int monW = monRc.right - monRc.left;
  const int monH = monRc.bottom - monRc.top;
  const int prevW = curRc.right - curRc.left;
  const int prevH = curRc.bottom - curRc.top;
  // Pass SWP_NOZORDER | SWP_NOACTIVATE (matching nGlide/dgVoodoo2 window setup
  // safety) so existing HWND_TOPMOST flags are preserved and SetWindowPos does
  // not synchronously re-enter WM_ACTIVATE inside grSstWinOpen.
  SetWindowPos(hwnd, HWND_TOP, monRc.left, monRc.top, monW, monH,
               SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOOWNERZORDER |
                   SWP_NOACTIVATE);

  // Release any undersized pre-fullscreen ClipCursor trap installed before
  // grSstWinOpen (e.g. Hitman: Codename 47 confining cursor to (0,0)-(800,600)
  // on a 2560x1600 monitor), matching nGlide's fullscreen cursor behavior.
  if (wasIconic || monW > prevW || monH > prevH) {
    RECT clipRc{};
    if (GetClipCursor(&clipRc)) {
      const int clipW = clipRc.right - clipRc.left;
      const int clipH = clipRc.bottom - clipRc.top;
      if (clipW > 0 && clipH > 0 && (clipW < monW || clipH < monH)) {
        ClipCursor(nullptr);
        GLIDE_LOG(INFO, "WSI",
                  "NativeSurfaceHost: cleared undersized ClipCursor ("
                      << clipRc.left << "," << clipRc.top << ")-("
                      << clipRc.right << "," << clipRc.bottom << ") for "
                      << monW << "x" << monH << " fullscreen.");
      }
    }
  }

  // Non-destructive event pump so Wine's X11/Wayland driver immediately flushes
  // pending ConfigureNotify / xdg_toplevel configure events for the resize.
  MSG peekMsg{};
  PeekMessageA(&peekMsg, nullptr, 0, 0, PM_NOREMOVE);

  RECT settledRc{};
  GetWindowRect(hwnd, &settledRc);
  m_win32AppliedMonRect[0] = static_cast<int32_t>(monRc.left);
  m_win32AppliedMonRect[1] = static_cast<int32_t>(monRc.top);
  m_win32AppliedMonRect[2] = static_cast<int32_t>(monRc.right);
  m_win32AppliedMonRect[3] = static_cast<int32_t>(monRc.bottom);
  m_win32SettledRect[0] = static_cast<int32_t>(settledRc.left);
  m_win32SettledRect[1] = static_cast<int32_t>(settledRc.top);
  m_win32SettledRect[2] = static_cast<int32_t>(settledRc.right);
  m_win32SettledRect[3] = static_cast<int32_t>(settledRc.bottom);
  m_win32FullscreenApplied = true;
  SyncWin32SubclassState();
  if (m_win32SubclassInstalled) {
    ArmWin32DeactivateGrace(hwnd);
  }

  GLIDE_LOG(DEBUG, "WSI",
            "ApplyWin32EmbeddedFullscreen: HWND "
                << m_win32ParentHwnd << " savedStyle=0x" << std::hex
                << static_cast<DWORD>(m_win32SavedStyle) << " savedExStyle=0x"
                << static_cast<DWORD>(m_win32SavedExStyle) << " curStyle=0x"
                << static_cast<DWORD>(GetWindowLongA(hwnd, GWL_STYLE))
                << " curExStyle=0x"
                << static_cast<DWORD>(GetWindowLongA(hwnd, GWL_EXSTYLE))
                << std::dec << " prevRect=(" << curRc.left << "," << curRc.top
                << ")-(" << curRc.right << "," << curRc.bottom
                << ") settledRect=(" << settledRc.left << "," << settledRc.top
                << ")-(" << settledRc.right << "," << settledRc.bottom
                << ") subclass=" << (m_win32SubclassInstalled ? 1 : 0)
                << " fg=" << static_cast<void*>(GetForegroundWindow())
                << " focus=" << static_cast<void*>(GetFocus()));
  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost: enforced borderless fullscreen on Win32 "
            "HWND "
                << m_win32ParentHwnd << " (" << monW << "x" << monH << " at "
                << monRc.left << "," << monRc.top << ").");
  return true;
#else
  (void)restoreIfIconic;
  return false;
#endif
}

void NativeSurfaceHost::RestoreWin32EmbeddedFullscreenIfSaved() {
#if defined(_WIN32)
  if (!m_win32FullscreenSaved || !m_win32FullscreenApplied ||
      m_mode != Mode::Win32Embedded || !m_win32ParentHwnd ||
      m_inWin32FullscreenAdjust) {
    UninstallWin32FullscreenSubclass();
    m_win32FullscreenSaved = false;
    m_win32FullscreenApplied = false;
    return;
  }
  {
    struct ReentrancyGuard {
      NativeSurfaceHost& host;
      bool& flag;
      explicit ReentrancyGuard(NativeSurfaceHost& h, bool& f)
          : host(h), flag(f) {
        flag = true;
        host.SyncWin32SubclassState();
      }
      ~ReentrancyGuard() {
        flag = false;
        host.SyncWin32SubclassState();
      }
    } guard(*this, m_inWin32FullscreenAdjust);

    HWND hwnd = static_cast<HWND>(m_win32ParentHwnd);
    if (IsWindow(hwnd)) {
      bool wasDeactivating = false;
      {
        std::lock_guard<std::mutex> lock(g_win32SubclassMutex);
        auto it = g_win32Subclasses.find(hwnd);
        if (it != g_win32Subclasses.end() && it->second.deactivateDepth > 0) {
          wasDeactivating = true;
        }
      }
      const DWORD preStyle = static_cast<DWORD>(GetWindowLongA(hwnd, GWL_STYLE));
      const DWORD preExStyle =
          static_cast<DWORD>(GetWindowLongA(hwnd, GWL_EXSTYLE));
      const bool dropTopmost =
          wasDeactivating || (GetForegroundWindow() != hwnd);
      uint32_t restoredStyle = 0;
      uint32_t restoredExStyle = 0;
      ComputeRestoredWin32Styles(static_cast<uint32_t>(m_win32SavedStyle),
                                 static_cast<uint32_t>(m_win32SavedExStyle),
                                 static_cast<uint32_t>(preStyle),
                                 static_cast<uint32_t>(preExStyle), dropTopmost,
                                 restoredStyle, restoredExStyle);
      GLIDE_LOG(DEBUG, "WSI",
                "RestoreWin32EmbeddedFullscreen: HWND "
                    << m_win32ParentHwnd << " preStyle=0x" << std::hex
                    << preStyle << " preExStyle=0x" << preExStyle
                    << " -> restoredStyle=0x" << restoredStyle
                    << " restoredExStyle=0x" << restoredExStyle << std::dec
                    << " wasDeactivating=" << (wasDeactivating ? 1 : 0)
                    << " dropTopmost=" << (dropTopmost ? 1 : 0)
                    << " savedRect=(" << m_win32SavedRect[0] << ","
                    << m_win32SavedRect[1] << ")-(" << m_win32SavedRect[2]
                    << "," << m_win32SavedRect[3] << ") fg="
                    << static_cast<void*>(GetForegroundWindow())
                    << " focus=" << static_cast<void*>(GetFocus()));
      if (restoredStyle != static_cast<uint32_t>(preStyle)) {
        SetWindowLongA(hwnd, GWL_STYLE, static_cast<LONG>(restoredStyle));
      }
      if (restoredExStyle != static_cast<uint32_t>(preExStyle)) {
        SetWindowLongA(hwnd, GWL_EXSTYLE, static_cast<LONG>(restoredExStyle));
      }
      const bool clearedTopmost =
          ((preExStyle & WS_EX_TOPMOST) != 0u) &&
          ((restoredExStyle & WS_EX_TOPMOST) == 0u);
      const int w = m_win32SavedRect[2] - m_win32SavedRect[0];
      const int h = m_win32SavedRect[3] - m_win32SavedRect[1];
      const bool shouldMinimizeOnDeactivate =
          wasDeactivating && IsWindowVisible(hwnd) && !IsIconic(hwnd);
      if (shouldMinimizeOnDeactivate) {
        // Drop topmost z-order without resizing, then minimize immediately so
        // the window does not visibly flash its smaller pre-fullscreen rect
        // before leaving the desktop.
        if (clearedTopmost) {
          SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED |
                           SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        }
        ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
        if (IsIconic(hwnd)) {
          if (w > 0 && h > 0) {
            WINDOWPLACEMENT wp{};
            wp.length = sizeof(wp);
            if (GetWindowPlacement(hwnd, &wp)) {
              wp.flags = 0;
              wp.showCmd = SW_SHOWMINNOACTIVE;
              wp.rcNormalPosition =
                  RECT{m_win32SavedRect[0], m_win32SavedRect[1],
                       m_win32SavedRect[2], m_win32SavedRect[3]};
              SetWindowPlacement(hwnd, &wp);
            }
          }
        } else if (w > 0 && h > 0) {
          SetWindowPos(hwnd, HWND_NOTOPMOST, m_win32SavedRect[0],
                       m_win32SavedRect[1], w, h,
                       SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE |
                           (clearedTopmost ? 0u : SWP_NOZORDER));
        }
      } else if (w > 0 && h > 0) {
        UINT swpFlags = SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE;
        if (!clearedTopmost) {
          swpFlags |= SWP_NOZORDER;
        }
        SetWindowPos(hwnd, HWND_NOTOPMOST, m_win32SavedRect[0],
                     m_win32SavedRect[1], w, h, swpFlags);
      } else if (clearedTopmost) {
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED |
                         SWP_NOOWNERZORDER | SWP_NOACTIVATE);
      }
      LogWin32ProcessWindowsDebug(hwnd, "post-RestoreWin32EmbeddedFullscreen");
    }
  }
  UninstallWin32FullscreenSubclass();
  m_win32FullscreenSaved = false;
  m_win32FullscreenApplied = false;
#endif
}

bool NativeSurfaceHost::AttachX11Child(unsigned long parentWindow) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (parentWindow == 0) {
    return false;
  }

  // Open a dedicated private X11 Display connection so we never race with
  // DOSBox's Xlib Display* and never need a late dlopen-time XInitThreads().
  Display* dpy = XOpenDisplay(nullptr);
  if (!dpy) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: XOpenDisplay(nullptr) failed (is DISPLAY "
              "set?).");
    return false;
  }

  Window parent = static_cast<Window>(parentWindow);
  Window root = 0;
  int x = 0;
  int y = 0;
  unsigned int parentW = 0;
  unsigned int parentH = 0;
  unsigned int borderW = 0;
  unsigned int depth = 0;
  Window child = 0;

  {
    ScopedX11ErrorTrap trap;

    // Select StructureNotifyMask on the parent via our private X11 connection
    // BEFORE querying initial geometry so no resize event can be missed.
    // (StructureNotifyMask is non-exclusive and isolated per X11 client.)
    XSelectInput(dpy, parent, StructureNotifyMask);
    int geomOk = XGetGeometry(dpy, parent, &root, &x, &y, &parentW, &parentH,
                              &borderW, &depth);
    XSync(dpy, False);

    if (!geomOk || trap.ErrorOccurred() || parentW == 0 || parentH == 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: XGetGeometry failed for X11 parent 0x"
                    << std::hex << parentWindow << std::dec
                    << " (error_code=" << trap.LastErrorCode() << ").");
      XCloseDisplay(dpy);
      return false;
    }

    XSetWindowAttributes attrs{};
    attrs.background_pixel = BlackPixel(dpy, DefaultScreen(dpy));
    attrs.border_pixel = 0;
    attrs.bit_gravity = NorthWestGravity;
    // Never select ButtonPressMask/KeyPressMask/PointerMotionMask on the child.
    attrs.event_mask = ExposureMask | StructureNotifyMask;

    child = XCreateWindow(
        dpy, parent, 0, 0, parentW, parentH, 0, CopyFromParent, InputOutput,
        CopyFromParent,
        CWBackPixel | CWBorderPixel | CWBitGravity | CWEventMask, &attrs);

    int shapeEventBase = 0;
    int shapeErrorBase = 0;
    if (child != 0 &&
        XShapeQueryExtension(dpy, &shapeEventBase, &shapeErrorBase)) {
      // Empty ShapeInput region -> 100% mouse & keyboard pass-through to host.
      XShapeCombineRectangles(dpy, child, ShapeInput, 0, 0, nullptr, 0,
                              ShapeSet, Unsorted);
    } else if (child != 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: X11 SHAPE extension unavailable; child "
                "window may intercept pointer events.");
    }

    if (child != 0) {
      XMapRaised(dpy, child);
    }
    XSync(dpy, False);

    if (trap.ErrorOccurred() || child == 0) {
      GLIDE_LOG(CRITICAL, "WSI",
                "NativeSurfaceHost: failed to create/map X11 child window "
                "under parent 0x"
                    << std::hex << parentWindow << std::dec
                    << " (error_code=" << trap.LastErrorCode() << ").");
      if (child != 0) {
        XDestroyWindow(dpy, child);
        XSync(dpy, False);
      }
      XCloseDisplay(dpy);
      return false;
    }
  }

  m_x11Display = dpy;
  m_x11ParentWindow = parentWindow;
  m_x11ChildWindow = static_cast<unsigned long>(child);
  m_x11ParentDestroyed = false;
  m_pixelWidth = static_cast<uint32_t>(parentW);
  m_pixelHeight = static_cast<uint32_t>(parentH);
  m_mode = Mode::X11Child;

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in X11Child mode (parent=0x"
                << std::hex << m_x11ParentWindow << ", child=0x"
                << m_x11ChildWindow << std::dec << ", size=" << m_pixelWidth
                << "x" << m_pixelHeight << ", input=click-through).");
  return true;
#else
  (void)parentWindow;
  return false;
#endif
}

bool NativeSurfaceHost::RecreateX11ChildForVisual(unsigned long visualId) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (m_mode != Mode::X11Child || !m_x11Display || m_x11ParentWindow == 0 ||
      visualId == 0) {
    return false;
  }

  Display* dpy = static_cast<Display*>(m_x11Display);
  Window parent = static_cast<Window>(m_x11ParentWindow);

  XVisualInfo vtmpl{};
  vtmpl.visualid = static_cast<VisualID>(visualId);
  int numVisuals = 0;
  XVisualInfo* vi = XGetVisualInfo(dpy, VisualIDMask, &vtmpl, &numVisuals);
  if (!vi || numVisuals <= 0) {
    if (vi) XFree(vi);
    GLIDE_LOG(WARN, "WSI",
              "NativeSurfaceHost: XGetVisualInfo found no visual for id 0x"
                  << std::hex << visualId << std::dec << ".");
    return false;
  }

  Window newChild = 0;
  Colormap newCmap = 0;
  const unsigned int w = std::max<uint32_t>(1, m_pixelWidth);
  const unsigned int h = std::max<uint32_t>(1, m_pixelHeight);

  {
    ScopedX11ErrorTrap trap;

    // A dedicated Colormap + explicit CWBorderPixel/CWBackPixel is mandatory
    // in X11 whenever the child's visual or depth differs from its parent
    // (otherwise XCreateWindow fails with BadMatch).
    newCmap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual,
                              AllocNone);
    XSetWindowAttributes attrs{};
    attrs.colormap = newCmap;
    attrs.background_pixel = 0;
    attrs.border_pixel = 0;
    attrs.bit_gravity = NorthWestGravity;
    attrs.event_mask = ExposureMask | StructureNotifyMask;

    newChild = XCreateWindow(
        dpy, parent, 0, 0, w, h, 0, vi->depth, InputOutput, vi->visual,
        CWColormap | CWBackPixel | CWBorderPixel | CWBitGravity | CWEventMask,
        &attrs);

    int shapeEventBase = 0;
    int shapeErrorBase = 0;
    if (newChild != 0 &&
        XShapeQueryExtension(dpy, &shapeEventBase, &shapeErrorBase)) {
      XShapeCombineRectangles(dpy, newChild, ShapeInput, 0, 0, nullptr, 0,
                              ShapeSet, Unsorted);
    }

    if (newChild != 0) {
      XMapRaised(dpy, newChild);
    }
    XSync(dpy, False);

    if (trap.ErrorOccurred() || newChild == 0) {
      GLIDE_LOG(WARN, "WSI",
                "NativeSurfaceHost: failed to recreate X11Child for visual 0x"
                    << std::hex << visualId << std::dec << " (depth="
                    << vi->depth << ", error_code=" << trap.LastErrorCode()
                    << "); keeping existing child.");
      if (newChild != 0) {
        XDestroyWindow(dpy, newChild);
      }
      if (newCmap != 0) {
        XFreeColormap(dpy, newCmap);
      }
      XSync(dpy, False);
      XFree(vi);
      return false;
    }

    // Swap in the new child window and tear down the previous child/colormap.
    if (m_x11ChildWindow != 0 && !m_x11ParentDestroyed) {
      XDestroyWindow(dpy, static_cast<Window>(m_x11ChildWindow));
    }
    if (m_x11Colormap != 0) {
      XFreeColormap(dpy, static_cast<Colormap>(m_x11Colormap));
    }
    XSync(dpy, False);
  }

  const int depth = vi->depth;
  XFree(vi);

  m_x11ChildWindow = static_cast<unsigned long>(newChild);
  m_x11Colormap = static_cast<unsigned long>(newCmap);

  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost recreated X11Child for visual 0x"
                << std::hex << visualId << " (child=0x" << m_x11ChildWindow
                << std::dec << ", depth=" << depth << ", size=" << m_pixelWidth
                << "x" << m_pixelHeight << ", input=click-through).");
  return true;
#else
  (void)visualId;
  return false;
#endif
}

bool NativeSurfaceHost::AttachWaylandSubsurface(void* hostDisplayPtr,
                                                void* hostSurfacePtr,
                                                SDL_Window* hostSdlWindow) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  if (!hostDisplayPtr || !hostSurfacePtr) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: null Wayland display or host surface.");
    return false;
  }

  auto* state = new WaylandSubsurfaceState();
  state->hostDisplay = static_cast<wl_display*>(hostDisplayPtr);
  state->hostSurface = static_cast<wl_surface*>(hostSurfacePtr);
  state->hostSdlWindow = hostSdlWindow;
  state->hostSdlWindowId = hostSdlWindow ? SDL_GetWindowID(hostSdlWindow) : 0;

  // Create a private Wayland event queue + proxy wrapper so roundtrips and
  // registry events NEVER race with or steal events from SDL/DOSBox's queue.
  state->queue = wl_display_create_queue(state->hostDisplay);
  if (!state->queue) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: wl_display_create_queue failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  state->displayWrapper =
      static_cast<wl_display*>(wl_proxy_create_wrapper(state->hostDisplay));
  if (!state->displayWrapper) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: wl_proxy_create_wrapper failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }
  wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(state->displayWrapper),
                     state->queue);

  state->registry = wl_display_get_registry(state->displayWrapper);
  if (!state->registry) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: wl_display_get_registry failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }
  wl_registry_add_listener(state->registry, &g_waylandRegistryListener, state);

  if (wl_display_roundtrip_queue(state->hostDisplay, state->queue) < 0) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: Wayland registry roundtrip failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  if (!state->compositor || !state->subcompositor) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: Wayland compositor missing required globals "
              "(compositor="
                  << state->compositor
                  << ", subcompositor=" << state->subcompositor << ").");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  // Create a fresh, roleless wl_surface (NEVER use SDL_CreateWindow here, as
  // xdg_toplevel + wl_subsurface is a fatal Wayland role violation).
  state->childSurface = wl_compositor_create_surface(state->compositor);
  if (!state->childSurface) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: wl_compositor_create_surface failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  // Empty input region -> 100% mouse & keyboard pass-through to host DOSBox.
  wl_region* emptyRegion = wl_compositor_create_region(state->compositor);
  if (emptyRegion) {
    wl_surface_set_input_region(state->childSurface, emptyRegion);
    wl_region_destroy(emptyRegion);
  }

  state->subsurface = wl_subcompositor_get_subsurface(
      state->subcompositor, state->childSurface, state->hostSurface);
  if (!state->subsurface) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: wl_subcompositor_get_subsurface failed.");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  wl_subsurface_set_position(state->subsurface, 0, 0);
  wl_subsurface_set_desync(state->subsurface);

  if (state->fractionalScaleManager) {
    state->fractionalScale = WpFractionalScaleManagerGetFractionalScale(
        state->fractionalScaleManager, state->childSurface);
    if (state->fractionalScale) {
      wl_proxy_add_listener(
          reinterpret_cast<wl_proxy*>(state->fractionalScale),
          reinterpret_cast<void (**)(void)>(
              const_cast<WpFractionalScaleV1Listener*>(
                  &g_wpFractionalScaleListener)),
          state);
    }
  }

  if (state->viewporter) {
    state->viewport =
        WpViewporterGetViewport(state->viewporter, state->childSurface);
  }

  // Commit child + parent and roundtrip BEFORE computing the initial viewport
  // destination so compositors that immediately emit preferred_scale for a
  // mapped parent surface deliver it right here.
  wl_surface_commit(state->childSurface);
  wl_surface_commit(state->hostSurface);
  wl_display_flush(state->hostDisplay);

  if (wl_display_roundtrip_queue(state->hostDisplay, state->queue) < 0 ||
      wl_display_get_error(state->hostDisplay) != 0) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: Wayland protocol error during subsurface "
              "attachment (err="
                  << wl_display_get_error(state->hostDisplay) << ").");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  uint32_t logW = m_guestWidth;
  uint32_t logH = m_guestHeight;
  uint32_t pixW = m_guestWidth;
  uint32_t pixH = m_guestHeight;
  int32_t scale = 1;
  bool scaleToDisplay = false;
  QueryWaylandHostSizes(hostSdlWindow, m_guestWidth, m_guestHeight,
                        state->preferredScale120, logW, logH, pixW, pixH, scale,
                        scaleToDisplay);

  if (state->viewport) {
    // Use wp_viewport.set_destination(logicalW, logicalH) with buffer_scale=1
    // so fractional & integer HiDPI scales (125%, 133%, 150%, 175%, 200%, ...)
    // map the full physical pixel swapchain 1:1 into the host's logical window
    // without rounding mismatches or invalid_size protocol errors.
    scale = 1;
    if (state->compositorVersion >= 3) {
      wl_surface_set_buffer_scale(state->childSurface, 1);
    }
    WpViewportSetDestination(state->viewport, static_cast<int32_t>(logW),
                             static_cast<int32_t>(logH));
  } else {
    pixW = logW * static_cast<uint32_t>(scale);
    pixH = logH * static_cast<uint32_t>(scale);
    if (state->compositorVersion >= 3) {
      wl_surface_set_buffer_scale(state->childSurface, scale);
    }
  }
  state->logicalWidth = logW;
  state->logicalHeight = logH;

  wl_surface_commit(state->childSurface);
  wl_display_flush(state->hostDisplay);

  if (wl_display_roundtrip_queue(state->hostDisplay, state->queue) < 0 ||
      wl_display_get_error(state->hostDisplay) != 0) {
    GLIDE_LOG(CRITICAL, "WSI",
              "NativeSurfaceHost: Wayland protocol error configuring viewport "
              "(err="
                  << wl_display_get_error(state->hostDisplay) << ").");
    DestroyWaylandSubsurfaceState(state, false);
    return false;
  }

  m_wlState = state;
  m_wlDisplay = state->hostDisplay;
  m_wlChildSurface = state->childSurface;
  m_wlShm = state->shm;
  m_wlBufferScale = scale;
  m_pixelWidth = pixW;
  m_pixelHeight = pixH;
  m_mode = Mode::WaylandSubsurface;

  SDL_version sdlVer{};
  SDL_GetVersion(&sdlVer);
  GLIDE_LOG(INFO, "WSI",
            "NativeSurfaceHost attached in WaylandSubsurface mode "
            "(hostSurface="
                << state->hostSurface
                << ", childSurface=" << state->childSurface
                << ", logical=" << state->logicalWidth << "x"
                << state->logicalHeight << ", pixels=" << m_pixelWidth << "x"
                << m_pixelHeight
                << ", preferredScale=" << state->preferredScale120 << "/120"
                << ", scaleToDisplay=" << (scaleToDisplay ? "yes" : "no")
                << ", viewporter=" << (state->viewport ? "yes" : "no")
                << ", sdl=" << static_cast<int>(sdlVer.major) << "."
                << static_cast<int>(sdlVer.minor) << "."
                << static_cast<int>(sdlVer.patch)
                << ", shm=" << (m_wlShm ? "yes" : "no")
                << ", input=click-through).");
  return true;
#else
  (void)hostDisplayPtr;
  (void)hostSurfacePtr;
  (void)hostSdlWindow;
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
  if ((m_mode == Mode::Win32Window || m_mode == Mode::Win32Embedded) &&
      m_win32Hwnd) {
    HWND hwnd = static_cast<HWND>(m_win32Hwnd);
    if (m_win32OwnsHwnd && IsWindow(hwnd)) {
      if (GetWindowThreadProcessId(hwnd, nullptr) == GetCurrentThreadId()) {
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
      } else {
        ShowWindowAsync(hwnd, SW_HIDE);
        PostMessageA(hwnd, kWmDestroyOverlay, 0, 0);
      }
    }
    if (m_mode == Mode::Win32Embedded) {
      RestoreWin32EmbeddedChildren();
      RestoreWin32EmbeddedFullscreenIfSaved();
    }
  }
#endif
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  else if (m_mode == Mode::X11Child && m_x11Display) {
    Display* dpy = static_cast<Display*>(m_x11Display);
    {
      ScopedX11ErrorTrap trap;
      if (m_x11ChildWindow != 0 && !m_x11ParentDestroyed) {
        XDestroyWindow(dpy, static_cast<Window>(m_x11ChildWindow));
      }
      if (m_x11Colormap != 0) {
        XFreeColormap(dpy, static_cast<Colormap>(m_x11Colormap));
      }
      XSync(dpy, False);
    }
    XCloseDisplay(dpy);
  }
#endif
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  else if (m_mode == Mode::WaylandSubsurface && m_wlState) {
    DestroyWaylandSubsurfaceState(
        static_cast<WaylandSubsurfaceState*>(m_wlState),
        /*commitParentIfAlive=*/true);
  }
#endif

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

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (m_mode == Mode::X11Child) {
    if (m_x11ParentDestroyed) {
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }
    if (m_x11Display && m_x11ChildWindow != 0) {
      Display* dpy = static_cast<Display*>(m_x11Display);
      uint32_t targetW = m_pixelWidth;
      uint32_t targetH = m_pixelHeight;
      bool sawConfigure = false;

      while (XEventsQueued(dpy, QueuedAfterReading) > 0) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == ConfigureNotify &&
            ev.xconfigure.window == static_cast<Window>(m_x11ParentWindow)) {
          if (ev.xconfigure.width > 0 && ev.xconfigure.height > 0) {
            targetW = static_cast<uint32_t>(ev.xconfigure.width);
            targetH = static_cast<uint32_t>(ev.xconfigure.height);
            sawConfigure = true;
          }
        } else if (ev.type == DestroyNotify &&
                   ev.xdestroywindow.window ==
                       static_cast<Window>(m_x11ParentWindow)) {
          m_x11ParentDestroyed = true;
        }
      }

      if (m_x11ParentDestroyed) {
        outPixelW = 0;
        outPixelH = 0;
        return false;
      }

      if (sawConfigure &&
          (targetW != m_pixelWidth || targetH != m_pixelHeight)) {
        {
          ScopedX11ErrorTrap trap;
          XMoveResizeWindow(dpy, static_cast<Window>(m_x11ChildWindow), 0, 0,
                            targetW, targetH);
          XFlush(dpy);
        }
        m_pixelWidth = targetW;
        m_pixelHeight = targetH;
        outPixelW = m_pixelWidth;
        outPixelH = m_pixelHeight;
        return true;
      }
    }
  }
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  if (m_mode == Mode::WaylandSubsurface && m_wlState) {
    if (!IsHostWaylandDisplayAlive()) {
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }
    auto* state = static_cast<WaylandSubsurfaceState*>(m_wlState);
    if (state->hostDisplay && state->queue) {
      wl_display_dispatch_queue_pending(state->hostDisplay, state->queue);
    }

    const bool parentStillAlive =
        (state->hostSdlWindow != nullptr) &&
        (SDL_WasInit(SDL_INIT_VIDEO) != 0) &&
        (SDL_GetWindowFromID(state->hostSdlWindowId) == state->hostSdlWindow);
    if (parentStillAlive) {
      uint32_t newLogW = state->logicalWidth;
      uint32_t newLogH = state->logicalHeight;
      uint32_t newPixW = m_pixelWidth;
      uint32_t newPixH = m_pixelHeight;
      int32_t newScale = m_wlBufferScale;
      bool scaleToDisplay = false;
      QueryWaylandHostSizes(state->hostSdlWindow, m_guestWidth, m_guestHeight,
                            state->preferredScale120, newLogW, newLogH, newPixW,
                            newPixH, newScale, scaleToDisplay);

      bool changed = false;
      if (state->viewport) {
        if (newLogW != state->logicalWidth || newLogH != state->logicalHeight) {
          state->logicalWidth = newLogW;
          state->logicalHeight = newLogH;
          WpViewportSetDestination(state->viewport,
                                   static_cast<int32_t>(newLogW),
                                   static_cast<int32_t>(newLogH));
          changed = true;
        }
        if (newPixW != m_pixelWidth || newPixH != m_pixelHeight) {
          changed = true;
        }
      } else {
        newPixW = newLogW * static_cast<uint32_t>(newScale);
        newPixH = newLogH * static_cast<uint32_t>(newScale);
        if (newScale != m_wlBufferScale) {
          m_wlBufferScale = newScale;
          if (state->childSurface && state->compositorVersion >= 3) {
            wl_surface_set_buffer_scale(state->childSurface, m_wlBufferScale);
          }
          changed = true;
        }
        if (newPixW != m_pixelWidth || newPixH != m_pixelHeight) {
          changed = true;
        }
        state->logicalWidth = newLogW;
        state->logicalHeight = newLogH;
      }

      if (changed) {
        if (state->hostDisplay) {
          wl_display_flush(state->hostDisplay);
        }
        m_pixelWidth = newPixW;
        m_pixelHeight = newPixH;
        GLIDE_LOG(INFO, "WSI",
                  "WaylandSubsurface resized: logical="
                      << state->logicalWidth << "x" << state->logicalHeight
                      << ", pixels=" << m_pixelWidth << "x" << m_pixelHeight
                      << ", preferredScale=" << state->preferredScale120
                      << "/120, scaleToDisplay="
                      << (scaleToDisplay ? "yes" : "no")
                      << ", viewporter=" << (state->viewport ? "yes" : "no"));
        outPixelW = m_pixelWidth;
        outPixelH = m_pixelHeight;
        return true;
      }
    }
  }
#endif

#if defined(_WIN32)
  if (m_mode == Mode::Win32Window && m_win32Hwnd) {
    HWND hwnd = static_cast<HWND>(m_win32Hwnd);
    if (!IsWindow(hwnd)) {
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }
    RECT rc{};
    if (GetClientRect(hwnd, &rc) && rc.right > rc.left && rc.bottom > rc.top) {
      const uint32_t newW = static_cast<uint32_t>(rc.right - rc.left);
      const uint32_t newH = static_cast<uint32_t>(rc.bottom - rc.top);
      const bool changed = (newW != m_pixelWidth || newH != m_pixelHeight);
      m_pixelWidth = newW;
      m_pixelHeight = newH;
      outPixelW = m_pixelWidth;
      outPixelH = m_pixelHeight;
      return changed;
    }
  } else if (m_mode == Mode::Win32Embedded && m_win32ParentHwnd) {
    HWND parent = static_cast<HWND>(m_win32ParentHwnd);
    if (!IsWindow(parent)) {
      if (m_win32OwnsOverlay) {
        SyncWin32OverlayWindow();
      }
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }

    // Track structural Win32 style mutations (e.g. DirectDraw fullscreen
    // WS_POPUP|WS_MAXIMIZE returning to WS_CAPTION|WS_THICKFRAME, or WS_VISIBLE
    // toggling). On Wine's winex11.drv under managed X11/XWayland WMs, these
    // transitions can unmap/remap or recreate the host X11 window and require
    // WSI surface recreation when directly attached to the host HWND.
    constexpr DWORD kStructuralStyleMask =
        WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_VISIBLE | WS_MINIMIZE |
        WS_MAXIMIZE;
    constexpr DWORD kStructuralExStyleMask =
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_APPWINDOW |
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    const LONG preStyle = GetWindowLongA(parent, GWL_STYLE);
    const LONG preExStyle = GetWindowLongA(parent, GWL_EXSTYLE);
    const intptr_t curWndProc = static_cast<intptr_t>(
        IsWindowUnicode(parent) ? GetWindowLongPtrW(parent, GWLP_WNDPROC)
                                : GetWindowLongPtrA(parent, GWLP_WNDPROC));
    if (m_win32SubclassInstalled) {
      const LONG_PTR ourProc =
          reinterpret_cast<LONG_PTR>(&GlideWin32EmbeddedSubclassProc);
      if (ShouldPinWin32ModuleOnSubclassDetach(
              /*entryFound=*/true, /*hwndAlive=*/true, /*origProcValid=*/true,
              static_cast<uintptr_t>(curWndProc),
              static_cast<uintptr_t>(ourProc))) {
        PinWin32ModuleForChainedSubclass(
            parent, static_cast<uintptr_t>(curWndProc), "SyncBounds");
      }
    }
    int curPixelFormat = m_win32LastPixelFormat;
    if (!m_win32OwnsOverlay) {
      if (HDC hdc = GetDC(parent)) {
        curPixelFormat = GetPixelFormat(hdc);
        ReleaseDC(parent, hdc);
      }
    }
    const bool wndProcChanged = (curWndProc != m_win32LastWndProc);
    const bool pixelFormatChanged = (curPixelFormat != m_win32LastPixelFormat);
    const bool exStyleChanged =
        ((static_cast<DWORD>(preExStyle) & kStructuralExStyleMask) !=
         (static_cast<DWORD>(m_win32LastExStyle) & kStructuralExStyleMask));
    bool styleChanged =
        ((static_cast<DWORD>(preStyle) & kStructuralStyleMask) !=
         (static_cast<DWORD>(m_win32LastStyle) & kStructuralStyleMask));
    bool foreignTakeover =
        !m_win32OwnsOverlay &&
        (wndProcChanged || pixelFormatChanged || exStyleChanged);
    if (foreignTakeover) {
      GLIDE_LOG(INFO, "WSI",
                "NativeSurfaceHost: detected host HWND "
                    << m_win32ParentHwnd << " surface mutation ("
                    << (pixelFormatChanged ? "pixelFormat " : "")
                    << (wndProcChanged ? "wndProc " : "")
                    << (exStyleChanged ? "exStyle " : "")
                    << "pfmt " << m_win32LastPixelFormat << "->"
                    << curPixelFormat << "); marking WSI surface invalidated.");
    }

    if (m_win32ResetFullscreenTracking.exchange(false,
                                                std::memory_order_relaxed)) {
      m_win32FullscreenApplied = false;
      if (m_fullscreen && m_win32RestoreDisplayMode) {
        RestoreWin32DisplayModeIfNeeded(parent);
      }
    }
    const bool hadAppliedFullscreen = m_win32FullscreenApplied;
    bool appliedFullscreen = false;
    if (m_fullscreen) {
      appliedFullscreen = ApplyWin32EmbeddedFullscreenIfNeeded();
    }

    // One-shot restore & foreground raise after returning from VGA pass-through
    // (e.g. DirectDraw fullscreen intro exiting back to Glide) or upon first
    // applying borderless fullscreen, so the host WM does not leave the game
    // iconic or hidden behind the launching terminal. Never runs on steady
    // frames so Alt+Tab works normally during gameplay.
    const bool wantInitialFullscreenRaise =
        (appliedFullscreen && !hadAppliedFullscreen) ||
        (!m_win32PassthruSuspended.load(std::memory_order_relaxed) &&
         m_win32PendingInitialFocus.exchange(false, std::memory_order_relaxed));
    const bool wantPassthruRaise =
        !m_win32PassthruSuspended.load(std::memory_order_relaxed) &&
        m_win32PendingForeground.exchange(false, std::memory_order_relaxed);
    const bool alreadyActiveFocused =
        IsWindowVisible(parent) && !IsIconic(parent) &&
        GetForegroundWindow() == parent && GetFocus() == parent;
    bool parentRaised = false;
    if ((wantPassthruRaise ||
         (wantInitialFullscreenRaise && !alreadyActiveFocused)) &&
        !m_inWin32ForegroundRaise && !m_inWin32FullscreenAdjust &&
        !m_win32PassthruSuspended.load(std::memory_order_relaxed)) {
      struct RaiseGuard {
        NativeSurfaceHost& host;
        bool& raiseFlag;
        bool guardAdjust;
        explicit RaiseGuard(NativeSurfaceHost& h, bool& f, bool guardAdj)
            : host(h), raiseFlag(f), guardAdjust(guardAdj) {
          raiseFlag = true;
          if (guardAdjust) {
            host.m_inWin32FullscreenAdjust = true;
            host.SyncWin32SubclassState();
          }
        }
        ~RaiseGuard() {
          if (guardAdjust) {
            host.m_inWin32FullscreenAdjust = false;
            host.SyncWin32SubclassState();
          }
          raiseFlag = false;
        }
      } guard(*this, m_inWin32ForegroundRaise,
              wantInitialFullscreenRaise && IsAutoSplashActive());

      if (IsIconic(parent)) {
        ShowWindow(parent, SW_RESTORE);
      } else if (!IsWindowVisible(parent)) {
        ShowWindow(parent, SW_SHOW);
      }
      SetWindowPos(parent, HWND_TOP, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW |
                       SWP_NOOWNERZORDER);
      BringWindowToTop(parent);
      SetForegroundWindow(parent);
      SetFocus(parent);
      parentRaised = true;
      GLIDE_LOG(INFO, "WSI",
                "NativeSurfaceHost: restored & focused Win32 HWND "
                    << m_win32ParentHwnd
                    << (wantInitialFullscreenRaise
                            ? " after entering borderless fullscreen."
                            : " after reclaiming 3dfx output."));
    }

    const LONG postStyle = GetWindowLongA(parent, GWL_STYLE);
    const LONG postExStyle = GetWindowLongA(parent, GWL_EXSTYLE);
    const intptr_t postWndProc = static_cast<intptr_t>(
        IsWindowUnicode(parent) ? GetWindowLongPtrW(parent, GWLP_WNDPROC)
                                : GetWindowLongPtrA(parent, GWLP_WNDPROC));
    if (!m_win32OwnsOverlay &&
        (appliedFullscreen ||
         ((static_cast<DWORD>(postStyle) & kStructuralStyleMask) !=
          (static_cast<DWORD>(m_win32LastStyle) & kStructuralStyleMask)) ||
         ((static_cast<DWORD>(postExStyle) & kStructuralExStyleMask) !=
          (static_cast<DWORD>(m_win32LastExStyle) & kStructuralExStyleMask)))) {
      styleChanged = true;
    }
    m_win32LastStyle = static_cast<intptr_t>(postStyle);
    m_win32LastExStyle = static_cast<intptr_t>(postExStyle);
    m_win32LastWndProc = postWndProc;
    m_win32LastPixelFormat = curPixelFormat;
    bool overlayBecameVisible = false;
    if (m_win32OwnsOverlay) {
      SyncWin32OverlayWindow(&overlayBecameVisible, parentRaised);
    }
    if (!IsWindowVisible(parent) || IsIconic(parent)) {
      // Skip WSI surface/swapchain recreation while the host HWND is hidden,
      // minimized, or closing (e.g. a title hiding its window before
      // grGlideShutdown); Wine's winex11 surface-support queries can fail on
      // unmapped windows. When WS_VISIBLE is later restored, the style diff
      // above will trigger a clean surface rebuild.
      m_win32SurfaceInvalidated = false;
      outPixelW = 0;
      outPixelH = 0;
      return false;
    }
    if (m_win32OwnsOverlay) {
      if (overlayBecameVisible) {
        m_win32SurfaceInvalidated = true;
      }
    } else if (styleChanged || foreignTakeover) {
      m_win32SurfaceInvalidated = true;
    }

    HWND surfaceHwnd =
        static_cast<HWND>(m_win32OwnsOverlay ? m_win32Hwnd : m_win32ParentHwnd);
    RECT rc{};
    if (surfaceHwnd && IsWindow(surfaceHwnd) &&
        GetClientRect(surfaceHwnd, &rc) && rc.right > rc.left &&
        rc.bottom > rc.top) {
      const uint32_t newW = static_cast<uint32_t>(rc.right - rc.left);
      const uint32_t newH = static_cast<uint32_t>(rc.bottom - rc.top);
      const bool changed = (newW != m_pixelWidth || newH != m_pixelHeight);
      if (changed) {
        m_pixelWidth = newW;
        m_pixelHeight = newH;
      }
      outPixelW = m_pixelWidth;
      outPixelH = m_pixelHeight;
      return changed;
    }
  }
#endif

  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}

void NativeSurfaceHost::NotifyWin32PassthruReclaimed() {
#if defined(_WIN32)
  if (m_mode == Mode::Win32Embedded && m_win32ParentHwnd) {
    m_win32PassthruSuspended.store(false, std::memory_order_relaxed);
    m_win32PendingForeground.store(true, std::memory_order_relaxed);
    m_win32ResetFullscreenTracking.store(true, std::memory_order_relaxed);
    SyncWin32SubclassState();
    HideWin32EmbeddedChildren();
    SyncWin32OverlayWindow();
    if (m_fullscreen && m_win32SubclassInstalled) {
      RefreshWin32ClientCursor(static_cast<HWND>(m_win32ParentHwnd),
                               /*suppress=*/true);
    }
  }
#endif
}

void NativeSurfaceHost::HideWin32EmbeddedChildren() {
#if defined(_WIN32)
  if (m_mode != Mode::Win32Embedded || m_win32OwnsOverlay ||
      !m_win32ParentHwnd) {
    return;
  }
  HWND parent = static_cast<HWND>(m_win32ParentHwnd);
  if (!IsWindow(parent)) return;
  const DWORD selfPid = GetCurrentProcessId();
  const DWORD curTid = GetCurrentThreadId();
  uint32_t newlyHidden = 0;
  for (HWND child = GetWindow(parent, GW_CHILD); child != nullptr;
       child = GetWindow(child, GW_HWNDNEXT)) {
    if (child == static_cast<HWND>(m_win32Hwnd)) continue;
    DWORD childPid = 0;
    const DWORD childTid = GetWindowThreadProcessId(child, &childPid);
    if (childPid != selfPid || !IsWindowVisible(child)) continue;
    void* raw = static_cast<void*>(child);
    if (std::find(m_hiddenWin32Children.begin(), m_hiddenWin32Children.end(),
                  raw) == m_hiddenWin32Children.end()) {
      m_hiddenWin32Children.push_back(raw);
    }
    if (childTid == curTid) {
      ShowWindow(child, SW_HIDE);
    } else {
      ShowWindowAsync(child, SW_HIDE);
    }
    ++newlyHidden;
  }
  if (newlyHidden > 0) {
    GLIDE_LOG(INFO, "WSI",
              "NativeSurfaceHost: hid " << newlyHidden
                  << " visible Win32 child control(s) inside HWND "
                  << m_win32ParentHwnd << " during active 3dfx presentation.");
  }
#endif
}

void NativeSurfaceHost::RestoreWin32EmbeddedChildren() {
#if defined(_WIN32)
  if (m_hiddenWin32Children.empty()) return;
  const DWORD curTid = GetCurrentThreadId();
  for (void* raw : m_hiddenWin32Children) {
    HWND child = static_cast<HWND>(raw);
    if (!child || !IsWindow(child)) continue;
    const DWORD childTid = GetWindowThreadProcessId(child, nullptr);
    if (childTid == curTid) {
      ShowWindow(child, SW_SHOWNOACTIVATE);
    } else {
      ShowWindowAsync(child, SW_SHOWNOACTIVATE);
    }
  }
  m_hiddenWin32Children.clear();
#endif
}

void NativeSurfaceHost::SetWin32PassthruSuspended(bool suspended) {
#if defined(_WIN32)
  if (m_mode == Mode::Win32Embedded && m_win32ParentHwnd) {
    m_win32PassthruSuspended.store(suspended, std::memory_order_relaxed);
    SyncWin32SubclassState();
    if (suspended) {
      RestoreWin32EmbeddedChildren();
    } else {
      HideWin32EmbeddedChildren();
    }
    SyncWin32OverlayWindow();
    if (m_fullscreen && m_win32SubclassInstalled) {
      RefreshWin32ClientCursor(static_cast<HWND>(m_win32ParentHwnd),
                               /*suppress=*/!suspended);
    }
  }
#else
  (void)suspended;
#endif
}

bool NativeSurfaceHost::ConsumeSurfaceInvalidated() {
  const bool was = m_win32SurfaceInvalidated;
  m_win32SurfaceInvalidated = false;
  return was;
}

void NativeSurfaceHost::RefreshWin32SurfaceFingerprint() {
#if defined(_WIN32)
  if (m_mode == Mode::Win32Embedded && m_win32ParentHwnd) {
    HWND parent = static_cast<HWND>(m_win32ParentHwnd);
    if (IsWindow(parent)) {
      m_win32LastStyle = static_cast<intptr_t>(GetWindowLongA(parent, GWL_STYLE));
      m_win32LastExStyle =
          static_cast<intptr_t>(GetWindowLongA(parent, GWL_EXSTYLE));
      m_win32LastWndProc = static_cast<intptr_t>(
          IsWindowUnicode(parent) ? GetWindowLongPtrW(parent, GWLP_WNDPROC)
                                  : GetWindowLongPtrA(parent, GWLP_WNDPROC));
      if (HDC hdc = GetDC(parent)) {
        m_win32LastPixelFormat = GetPixelFormat(hdc);
        ReleaseDC(parent, hdc);
      }
    }
  }
#endif
}

void NativeSurfaceHost::PollEvents(bool force) {
#if defined(_WIN32)
  // During the blocking automatic startup splash inside grSstWinOpen(), the
  // host application has not yet returned to its own message loop. Call
  // non-destructive PeekMessage(PM_NOREMOVE) under our WndProc adjust guard so
  // Wine's X11/Wayland driver processes pending ConfigureNotify / xdg_toplevel
  // configure events for our borderless-fullscreen resize without stealing any
  // posted input/window messages from the app's queue.
  if (m_mode == Mode::Win32Embedded && m_win32ParentHwnd &&
      IsAutoSplashActive()) {
    if (!m_inWin32FullscreenAdjust) {
      struct SplashPumpGuard {
        NativeSurfaceHost& host;
        bool& flag;
        explicit SplashPumpGuard(NativeSurfaceHost& h, bool& f)
            : host(h), flag(f) {
          flag = true;
          host.SyncWin32SubclassState();
        }
        ~SplashPumpGuard() {
          flag = false;
          host.SyncWin32SubclassState();
        }
      } guard(*this, m_inWin32FullscreenAdjust);
      MSG msg{};
      PeekMessageA(&msg, nullptr, 0, 0, PM_NOREMOVE);
    }
    return;
  }

  // Strictly isolated to Win32Window so foreign game HWND loops are untouched.
  if (m_mode != Mode::Win32Window || !m_win32Hwnd) {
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

  HWND hwnd = static_cast<HWND>(m_win32Hwnd);
  MSG msg{};
  while (PeekMessageA(&msg, hwnd, 0, 0, PM_REMOVE)) {
    if (msg.message == WM_QUIT) {
      m_quitRequested = true;
      break;
    }
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }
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

  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    if (ev.type == SDL_QUIT) {
      m_quitRequested = true;
    } else if (ev.type == SDL_WINDOWEVENT &&
               ev.window.windowID == m_sdlWindowId) {
      if (ev.window.event == SDL_WINDOWEVENT_CLOSE) {
        m_quitRequested = true;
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

void* NativeSurfaceHost::GetWaylandEventQueue() const {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  if (m_mode == Mode::WaylandSubsurface && m_wlState) {
    return static_cast<const WaylandSubsurfaceState*>(m_wlState)->queue;
  }
#endif
  return nullptr;
}

bool NativeSurfaceHost::ProbeX11ParentAlive() {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
  if (m_mode != Mode::X11Child) {
    return true;
  }
  if (m_x11ParentDestroyed || !m_x11Display || m_x11ParentWindow == 0) {
    return false;
  }
  Display* dpy = static_cast<Display*>(m_x11Display);
  Window root = 0;
  int x = 0;
  int y = 0;
  unsigned int w = 0;
  unsigned int h = 0;
  unsigned int bw = 0;
  unsigned int depth = 0;
  ScopedX11ErrorTrap trap;
  const int ok =
      XGetGeometry(dpy, static_cast<Window>(m_x11ParentWindow), &root, &x, &y,
                   &w, &h, &bw, &depth);
  XSync(dpy, False);
  if (!ok || trap.ErrorOccurred()) {
    m_x11ParentDestroyed = true;
    return false;
  }
  return true;
#else
  return true;
#endif
}

bool NativeSurfaceHost::IsHostWaylandDisplayAlive() const {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  if (m_mode == Mode::WaylandSubsurface && m_wlState) {
    const auto* state = static_cast<const WaylandSubsurfaceState*>(m_wlState);
    if (state->hostSdlWindow != nullptr && SDL_WasInit(SDL_INIT_VIDEO) == 0) {
      return false;
    }
  }
#endif
  return true;
}

}  // namespace GlideWrapper
