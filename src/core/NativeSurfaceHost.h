#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;

namespace GlideWrapper {

/**
 * @brief Pixel-space presentation rectangle inside the host drawable surface.
 *
 * Used by all rendering backends (Vulkan, OpenGL ES, Software) to present the
 * guest Glide framebuffer centered with black letterbox/pillarbox bars while
 * preserving the guest aspect ratio.
 */
struct PresentRect {
  int32_t x = 0;
  int32_t y = 0;
  uint32_t width = 0;
  uint32_t height = 0;

  bool operator==(const PresentRect& other) const {
    return x == other.x && y == other.y && width == other.width &&
           height == other.height;
  }
  bool operator!=(const PresentRect& other) const { return !(*this == other); }
};

/**
 * @brief Unified OS surface & window host for Option A (Unpatched Native Child
 * Surface) across Vulkan, OpenGL ES, and Software backends.
 *
 * Design invariants:
 * - Never includes X11 or Wayland headers in this public header to avoid
 *   macro pollution (e.g. Xlib's `#define None 0L`).
 * - `Headless`: zero OS/SDL/WSI calls (safe for automated tests & CI).
 * - `StandaloneSDL2`: used ONLY when `hostHandle == nullptr` (demos/tools).
 *   Sets `SDL_HINT_NO_SIGNAL_HANDLERS=1` so Ctrl+C/SIGTERM exit cleanly and
 *   tracks `SDL_QUIT` / window close in `PollEvents()`.
 * - `X11Child` (T2.2) & `WaylandSubsurface` (T2.3): embed a click-through
 *   native child surface inside unpatched DOSBox-X / SVN DOSBox without
 *   touching the host's SDL event loop or GLX/EGL context.
 */
class NativeSurfaceHost {
 public:
  enum class Mode {
    Detached,
    Headless,
    StandaloneSDL2,
    X11Child,
    WaylandSubsurface,
    Win32Window,
    Win32Embedded,
  };

  NativeSurfaceHost() = default;
  ~NativeSurfaceHost();

  NativeSurfaceHost(const NativeSurfaceHost&) = delete;
  NativeSurfaceHost& operator=(const NativeSurfaceHost&) = delete;

  /**
   * @brief Computes the aspect-ratio-preserving presentation rectangle inside a
   * host surface using exact 64-bit integer cross-multiplication.
   */
  static PresentRect ComputePresentRect(uint32_t guestW, uint32_t guestH,
                                        uint32_t hostW, uint32_t hostH,
                                        bool preserveAspect = true);

  /**
   * @brief Inverse-maps a client-space host pointer coordinate inside a scaled
   *        aspect-preserving surface back into guest Glide pixel space
   *        `[0, guestW - 1] x [0, guestH - 1]`, clamping coordinates falling
   *        inside letterbox/pillarbox bars to the nearest guest edge.
   */
  static void MapHostPointToGuest(int32_t hostX, int32_t hostY,
                                  uint32_t guestW, uint32_t guestH,
                                  uint32_t hostW, uint32_t hostH,
                                  int32_t& outGuestX, int32_t& outGuestY,
                                  bool preserveAspect = true);

  /**
   * @brief Returns true if a Win32 message is a transient deactivation /
   *        focus-loss notification (`WM_ACTIVATEAPP(FALSE)`, `WM_KILLFOCUS`,
   *        `WM_ACTIVATE(WA_INACTIVE)`, or `WM_NCACTIVATE(FALSE)`) that should
   *        be swallowed during the brief borderless-fullscreen settle window
   *        following `SetWindowPos(SWP_FRAMECHANGED)`.
   *
   * On true return, `outResult` holds the Win32 `LRESULT` to return (`0`, or
   * `1` for `WM_NCACTIVATE`). Activation notifications always pass through.
   */
  static bool ShouldSuppressWin32DeactivateBounce(uint32_t msg,
                                                  uintptr_t wParam,
                                                  intptr_t& outResult);

  /**
   * @brief Returns true if a `WM_WINDOWPOSCHANGING` message on an attached
   *        Win32Embedded host window should have `SWP_NOACTIVATE` forced onto
   *        `WINDOWPOS::flags`.
   *
   * Legacy Win32 fullscreen games (e.g. Hitman: Codename 47) commonly call
   * `SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)`
   * inside `WM_ACTIVATEAPP(FALSE)` without `SWP_NOACTIVATE`. Under Wine, that
   * synchronously re-activates the window, firing a nested
   * `WM_ACTIVATEAPP(TRUE)` (re-applying `HWND_TOPMOST` and stealing focus back
   * from the desktop) right before the outer `WM_ACTIVATEAPP(FALSE)` calls
   * `grSstWinClose()`.
   */
  static bool ShouldForceWin32SwpNoActivate(bool inDeactivating,
                                            uintptr_t hwndInsertAfter,
                                            uint32_t swpFlags);

  /**
   * @brief Computes the `GWL_STYLE` / `GWL_EXSTYLE` values to restore when
   *        detaching a borderless-fullscreen Win32Embedded host window.
   *
   * Preserves live runtime state bits (`WS_VISIBLE`, `WS_MINIMIZE`,
   * `WS_DISABLED`, and live `WS_EX_TOPMOST`) instead of blindly re-applying
   * stale startup flags (such as `WS_EX_TOPMOST` after the app moved its own
   * window to `HWND_BOTTOM` on Alt+Tab). When `forceDropTopmost` is true,
   * `WS_EX_TOPMOST` is explicitly cleared.
   */
  static void ComputeRestoredWin32Styles(uint32_t savedStyle,
                                         uint32_t savedExStyle,
                                         uint32_t curStyle,
                                         uint32_t curExStyle,
                                         bool forceDropTopmost,
                                         uint32_t& outStyle,
                                         uint32_t& outExStyle);

  /**
   * @brief Returns true if `WM_SETCURSOR` on an attached `Win32Embedded`
   *        host window should hide the OS client cursor
   *        (`SetCursor(nullptr); return TRUE;`).
   *
   * Authentic 3dfx Voodoo pass-through hardware never composites the Windows
   * GDI cursor over active 3dfx output, so fullscreen Win32 Glide titles
   * (e.g. Myth: The Fallen Lords) draw their own Glide cursor without
   * calling `ShowCursor(FALSE)`. Suppressing only `HTCLIENT` while
   * borderless-fullscreen `Win32Embedded` is active and not suspended in VGA
   * pass-through keeps the standard OS cursor visible in 2D DirectDraw
   * menus, windowed mode, and non-client window chrome.
   */
  static bool ShouldSuppressWin32ClientCursor(bool fullscreenActive,
                                              bool passthruSuspended,
                                              uint32_t hitTest);

  /**
   * @brief Returns true if `Win32Embedded` should create an owned top-level
   *        `WS_POPUP` presentation overlay instead of binding Vulkan/WGL
   *        directly onto the host application `HWND`.
   *
   * Isolating GPU surfaces onto a transient owned popup prevents irreversible
   * Win32 `SetPixelFormat()` and Wine/Gamescope Vulkan `client_window`
   * mutations from breaking applications that reuse the same host `HWND` for
   * `IDirectDraw` menus after `grSstWinClose()` (e.g. Myth: The Fallen Lords),
   * while avoiding Wine's `WS_CHILD` offscreen blit fallback. Falls back to
   * direct host attachment for CPU Software rendering, cross-thread worker
   * `grSstWinOpen()` calls (no UI message loop), child host windows, and
   * pre-`ShowWindow` hidden host windows.
   */
  static bool ShouldUseWin32OverlayWindow(bool isolateGpuSurface,
                                          bool parentOnCurrentThread,
                                          bool parentIsTopLevel,
                                          bool parentVisible);

  /**
   * @brief Returns the Win32 extended style (`GWL_EXSTYLE`) bitmask for the
   *        owned `GlideNGPresentOverlay` popup window.
   *
   * Includes `WS_EX_TOOLWINDOW` so desktop window managers (native Windows and
   * Wine/X11/XWayland compositors such as GNOME Mutter) omit the internal
   * presentation overlay from Alt+Tab switchers and taskbars, alongside
   * `WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY` and optional
   * `WS_EX_TOPMOST` mirroring the owner host `HWND`.
   */
  static uint32_t ComputeWin32OverlayExStyle(bool parentTopmost);

  /**
   * @brief Returns true if `SyncWin32OverlayWindow()` must update the overlay's
   *        Z-order (omit `SWP_NOZORDER`) so `GlideNGPresentOverlay` stays
   *        stacked above its owner host `HWND` after initial show, topmost
   *        mirror changes, or owner foreground/focus raises.
   */
  static bool ShouldRestackWin32OverlayAboveOwner(bool wasVisible,
                                                  bool sameTopmost,
                                                  bool forceRestack);

  /**
   * @brief Returns true if Win32 keyboard/activation focus currently held by
   *        our owned `GlideNGPresentOverlay` should be redirected back to its
   *        owner host `HWND` (strictly scoped to overlay focus steals; never
   *        steals focus from unrelated desktop applications during Alt+Tab).
   */
  static bool ShouldRedirectWin32OverlayFocus(bool overlayHasFocusOrActivation,
                                              bool parentUsableForFocus,
                                              bool passthruSuspended);

  /**
   * @brief Returns true if a Win32 message is a keyboard input message
   *        (`WM_KEYDOWN`..`WM_SYSDEADCHAR`) that should be forwarded from
   *        `GlideNGPresentOverlay` to its owner host `HWND` via `PostMessage`.
   */
  static bool IsWin32OverlayForwardedInputMessage(uint32_t msg);

  /**
   * @brief Returns true if a deactivation/focus-loss message arriving on the
   *        attached host `HWND` was caused by our own `GlideNGPresentOverlay`
   *        (`lParam == overlayHwnd` for `WM_NCACTIVATE(FALSE)` /
   *        `WM_ACTIVATE(WA_INACTIVE)`, or `wParam == overlayHwnd` for
   *        `WM_KILLFOCUS`) and should be swallowed so the host application
   *        does not treat a Gamescope/X11 overlay bounce as an Alt+Tab.
   */
  static bool ShouldSuppressWin32OverlayDeactivation(uint32_t msg,
                                                     uintptr_t wParam,
                                                     uintptr_t lParam,
                                                     uintptr_t overlayHwnd,
                                                     intptr_t& outResult);

  /**
   * @brief Returns true if the wrapper DLL must be pinned in memory
   *        (`GET_MODULE_HANDLE_EX_FLAG_PIN`) because a foreign DLL (e.g.
   *        DirectDraw / `wined3d`) chained another `WndProc` above
   *        `GlideWin32EmbeddedSubclassProc` and still holds our code pointer
   *        while the host `HWND` remains alive.
   *
   * Without pinning, a subsequent `FreeLibrary("glide2x.dll")` unmaps our
   * `WndProc` while the foreign chain (or its restored `GWLP_WNDPROC`) still
   * references it, causing an unhandled page fault on exit or the next message.
   */
  static bool ShouldPinWin32ModuleOnSubclassDetach(bool entryFound,
                                                   bool hwndAlive,
                                                   bool origProcValid,
                                                   uintptr_t curProc,
                                                   uintptr_t ourProc);

  /**
   * @brief Returns true if fullscreen Win32 attachment should restore a stuck
   *        lower-resolution display mode (e.g., after a DirectDraw cutscene
   *        called SetDisplayMode(640, 480) without RestoreDisplayMode()).
   *
   * Strictly opt-in (`restoreEnabled == true`) and fullscreen-only. Triggers
   * when the current monitor dimensions are smaller than the requested Glide
   * framebuffer, the largest desktop mode previously observed on that display
   * in this process, or the monitor's registry default mode.
   */
  static bool ShouldRestoreWin32DisplayMode(bool restoreEnabled,
                                            bool fullscreen,
                                            uint32_t currentMonW,
                                            uint32_t currentMonH,
                                            uint32_t guestW,
                                            uint32_t guestH,
                                            uint32_t initialMonW,
                                            uint32_t initialMonH,
                                            uint32_t registryMonW,
                                            uint32_t registryMonH);

  /**
   * @brief Marks whether a blocking automatic startup splash is currently
   *        running synchronously inside `grSstWinOpen()`.
   *
   * On `Win32Embedded` under Wine/Wayland/XWayland, `PollEvents()` uses this
   * flag to call non-destructive `PeekMessage(PM_NOREMOVE)` under our WndProc
   * adjust guard so the compositor commits the borderless-fullscreen resize
   * during the splash instead of deferring it until `grSstWinOpen()` returns.
   */
  static void SetAutoSplashActive(bool active);
  static bool IsAutoSplashActive();

  static const char* ModeToString(Mode mode);

  /**
   * @brief Attaches or creates the presentation surface.
   *
   * @param hostHandle Raw host handle from `grSstWinOpen` (`nullptr` for
   *     standalone, X11 Window ID or `SDL_Window*` / `wl_surface*` for DOSBox).
   * @param guestW Guest Glide framebuffer width in pixels.
   * @param guestH Guest Glide framebuffer height in pixels.
   * @param windowed Hint from Glide frontend (`hWnd != 0` in Glide 2/3 entry).
   *     In `StandaloneSDL2` mode, windows always open as desktop windows scaled
   *     by `windowScale`.
   * @param forceNoWindow If true, forces `Mode::Headless` with zero OS calls.
   * @param title Window title used in `StandaloneSDL2` mode.
   * @param extraSdlWindowFlags Additional `SDL_WindowFlags` (e.g.,
   *     `SDL_WINDOW_VULKAN`, `SDL_WINDOW_OPENGL`) used ONLY in
   *     `StandaloneSDL2` mode.
   * @param windowScale Integer scale factor (1..8) for initial `StandaloneSDL2`
   *     window dimensions.
   * @param fullscreen If true, requests borderless desktop fullscreen in
   *     `StandaloneSDL2` / `Win32Window` modes, or strips window chrome and
   *     expands the attached host `HWND` to cover its monitor in
   *     `Win32Embedded` mode (aspect-preserving 4:3 pillarbox/letterbox).
   */
  bool Attach(void* hostHandle, uint32_t guestW, uint32_t guestH, bool windowed,
              bool forceNoWindow, const std::string& title,
              uint32_t extraSdlWindowFlags = 0, uint32_t windowScale = 1,
              bool fullscreen = false,
              bool isolateWin32GpuSurface = false,
              bool restoreWin32DisplayMode = false);

  /**
   * @brief Destroys our owned surface/child window and resets state.
   *
   * Callers MUST destroy GPU presentation objects (Vulkan swapchain/surface,
   * EGL context/surface, etc.) BEFORE calling `Detach()`. Idempotent.
   */
  void Detach();

  /**
   * @brief Synchronizes child surface dimensions with the host window.
   *
   * @param outPixelW Receives current drawable width in physical pixels.
   * @param outPixelH Receives current drawable height in physical pixels.
   * @return true if physical drawable dimensions changed since the last check.
   */
  bool SyncBounds(uint32_t& outPixelW, uint32_t& outPixelH);

  /**
   * @brief Notifies NativeSurfaceHost that a Win32Embedded host window is
   *        reclaiming 3dfx presentation after VGA pass-through
   *        (grSstPassthruMode SHOW_VGA -> SHOW_SST1).
   *
   * Schedules a one-shot post-transition restore/foreground check in
   * SyncBounds() so window managers do not leave the game minimized or behind
   * the launching terminal after a DirectDraw fullscreen intro exits.
   * Thread-safe / lock-free so backends may call it without risking WndProc
   * re-entrancy deadlocks.
   */
  void NotifyWin32PassthruReclaimed();

  /**
   * @brief Marks whether a Win32Embedded host window is currently yielded to
   *        VGA pass-through (grSstPassthruMode SHOW_VGA).
   *
   * While suspended, our borderless-fullscreen WndProc guard acts as a pure
   * pass-through and SyncBounds() refrains from resizing the host window so
   * DirectDraw/AVI intro playback is undisturbed.
   */
  void SetWin32PassthruSuspended(bool suspended);

  /**
   * @brief Returns and clears whether the embedded Win32 host window underwent
   *        a structural mutation (e.g. WS_POPUP <-> WS_CAPTION, WS_VISIBLE
   *        toggle, GWLP_WNDPROC subclassing, or pixel format change installed
   *        by DirectDraw/wined3d SetCooperativeLevel) that requires WSI
   *        surface recreation.
   */
  bool ConsumeSurfaceInvalidated();

  /**
   * @brief Re-baselines the cached Win32 host HWND fingerprint (style, extended
   *        style, WndProc, and pixel format) after the wrapper itself mutates
   *        the surface (e.g. SetPixelFormat or vkCreateWin32SurfaceKHR) so the
   *        next SyncBounds() check does not treat its own attachment as a
   *        foreign window takeover.
   */
  void RefreshWin32SurfaceFingerprint();

  /**
   * @brief Pumps window events ONLY in `StandaloneSDL2` mode.
   *
   * Guaranteed no-op in `Headless`, `X11Child`, and `WaylandSubsurface` modes
   * so foreign host event loops (DOSBox-X / SVN DOSBox) are never disturbed.
   *
   * @param force When true (default), pumps immediately (used at frame
   *     boundaries, window creation, and direct calls). Pass false from
   *     high-frequency Glide API hooks to throttle polling to at most once
   *     every 4 ms.
   */
  void PollEvents(bool force = true);

  bool IsAttached() const { return m_mode != Mode::Detached; }
  bool WasQuitRequested() const { return m_quitRequested; }
  Mode GetMode() const { return m_mode; }
  bool IsStandaloneMode() const {
    return m_mode == Mode::StandaloneSDL2 || m_mode == Mode::Win32Window;
  }
  bool IsWin32Surface() const {
    return m_mode == Mode::Win32Window || m_mode == Mode::Win32Embedded;
  }

  bool IsWaylandSurface() const;
  bool IsX11Surface() const;

  void GetDrawableSize(uint32_t& outPixelW, uint32_t& outPixelH) const {
    outPixelW = m_pixelWidth;
    outPixelH = m_pixelHeight;
  }

  void GetGuestSize(uint32_t& outGuestW, uint32_t& outGuestH) const {
    outGuestW = m_guestWidth;
    outGuestH = m_guestHeight;
  }

  // Native handles (opaque to keep X11/Wayland headers out of this header).
  void* GetX11Display() const { return m_x11Display; }
  unsigned long GetX11Window() const { return m_x11ChildWindow; }
  /**
   * @brief Returns true if attached in `X11Child` mode and `DestroyNotify` was
   *        observed on the host's parent X11 window.
   */
  bool IsX11ParentDestroyed() const {
    return m_mode == Mode::X11Child && m_x11ParentDestroyed;
  }
  /**
   * @brief Performs a synchronous, error-trapped geometry check on the host
   *        X11 parent window when attached in `X11Child` mode.
   *
   * Used during teardown before touching borrowed host X11/GLX drawables so a
   * parent window destroyed right before `grGlideShutdown()` is detected
   * without waiting for an unread `DestroyNotify` event.
   */
  bool ProbeX11ParentAlive();
  /**
   * @brief Returns false if attached in `WaylandSubsurface` mode and the host
   *        SDL video subsystem that owns the borrowed `wl_display*` has
   *        already shut down (`SDL_Quit()` / `SDL_QuitSubSystem()`).
   */
  bool IsHostWaylandDisplayAlive() const;
  /**
   * @brief Recreates the owned X11 child window using a specific X11 VisualID
   *        and matching depth/colormap (preserving click-through ShapeInput).
   *
   * Needed by Vulkan, Direct EGL, and Software presentation on X11 when the
   * parent host window uses a visual (e.g., DirectColor or GLX-chosen visual)
   * that is non-TrueColor or lacks a compatible driver visual/config.
   */
  bool RecreateX11ChildForVisual(unsigned long visualId);
  void* GetWaylandDisplay() const { return m_wlDisplay; }
  void* GetWaylandSurface() const { return m_wlChildSurface; }
  void* GetWaylandShm() const { return m_wlShm; }
  void* GetWaylandEventQueue() const;
  int32_t GetWaylandScale() const { return m_wlBufferScale; }
  SDL_Window* GetSDLWindow() const { return m_sdlWindow; }
  void* GetWin32Hwnd() const { return m_win32Hwnd; }
  void* GetWin32Hinstance() const { return m_win32Hinstance; }

 private:
  bool AttachStandaloneSDL2(uint32_t guestW, uint32_t guestH,
                            const std::string& title,
                            uint32_t extraSdlWindowFlags, uint32_t windowScale);
  bool AttachX11Child(unsigned long parentWindow);
  void DetachX11();
  bool SyncBoundsX11(uint32_t& outPixelW, uint32_t& outPixelH);
  bool AttachWaylandSubsurface(void* hostDisplay, void* hostSurface,
                               SDL_Window* hostSdlWindow);
  void DetachWayland();
  bool SyncBoundsWayland(uint32_t& outPixelW, uint32_t& outPixelH);
  bool AttachWin32Auto(const std::string& title, uint32_t windowScale,
                       bool isolateGpuSurface);
  bool AttachWin32Standalone(uint32_t guestW, uint32_t guestH,
                             const std::string& title, uint32_t windowScale);
  bool AttachWin32Embedded(void* parentHwnd, bool isolateGpuSurface);
  void DetachWin32();
  bool SyncBoundsWin32(uint32_t& outPixelW, uint32_t& outPixelH);
  void PollEventsWin32(bool force);
  void SyncWin32OverlayWindow(bool* outBecameVisible = nullptr,
                              bool forceRestack = false);
  bool RestoreWin32DisplayModeIfNeeded(void* hwndPtr);
  bool ApplyWin32EmbeddedFullscreenIfNeeded(bool restoreIfIconic = false);
  void RestoreWin32EmbeddedFullscreenIfSaved();
  void InstallWin32FullscreenSubclass();
  void UninstallWin32FullscreenSubclass();
  void SyncWin32SubclassState();
  void HideWin32EmbeddedChildren();
  void RestoreWin32EmbeddedChildren();
  void QueryStandaloneDrawableSize(uint32_t& outW, uint32_t& outH) const;

  Mode m_mode = Mode::Detached;
  uint32_t m_guestWidth = 0;
  uint32_t m_guestHeight = 0;
  uint32_t m_pixelWidth = 0;
  uint32_t m_pixelHeight = 0;
  bool m_quitRequested = false;
  bool m_fullscreen = false;

  // StandaloneSDL2 state
  SDL_Window* m_sdlWindow = nullptr;
  uint32_t m_sdlWindowId = 0;
  uint32_t m_postAttachForcePolls = 0;
  std::chrono::steady_clock::time_point m_lastPollTime{};
  std::string m_sdlVideoDriver;

  // X11Child state
  void* m_x11Display = nullptr;
  unsigned long m_x11ParentWindow = 0;
  unsigned long m_x11ChildWindow = 0;
  unsigned long m_x11Colormap = 0;
  bool m_x11ParentDestroyed = false;

  // WaylandSubsurface state (internal details live in NativeSurfaceHost.cpp)
  void* m_wlDisplay = nullptr;
  void* m_wlChildSurface = nullptr;
  void* m_wlShm = nullptr;
  int32_t m_wlBufferScale = 1;
  void* m_wlState = nullptr;

  // Win32 native surface state (opaque handles; zero <windows.h> in header)
  void* m_win32Hinstance = nullptr;
  void* m_win32ParentHwnd = nullptr;
  void* m_win32Hwnd = nullptr;
  bool m_win32OwnsHwnd = false;
  bool m_win32OwnsOverlay = false;
  bool m_win32RestoreDisplayMode = false;
  bool m_win32FullscreenSaved = false;
  bool m_win32FullscreenApplied = false;
  bool m_inWin32FullscreenAdjust = false;
  bool m_inWin32ForegroundRaise = false;
  bool m_win32SurfaceInvalidated = false;
  bool m_win32SubclassInstalled = false;
  std::atomic<bool> m_win32PassthruSuspended{false};
  std::atomic<bool> m_win32PendingForeground{false};
  std::atomic<bool> m_win32PendingInitialFocus{false};
  std::atomic<bool> m_win32PendingOverlayRestack{false};
  std::atomic<bool> m_win32ResetFullscreenTracking{false};
  intptr_t m_win32LastStyle = 0;
  intptr_t m_win32LastExStyle = 0;
  intptr_t m_win32LastWndProc = 0;
  int m_win32LastPixelFormat = 0;
  intptr_t m_win32SavedStyle = 0;
  intptr_t m_win32SavedExStyle = 0;
  int32_t m_win32SavedRect[4] = {0, 0, 0, 0};
  int32_t m_win32AppliedMonRect[4] = {0, 0, 0, 0};
  int32_t m_win32SettledRect[4] = {0, 0, 0, 0};
  std::vector<void*> m_hiddenWin32Children;
};

}  // namespace GlideWrapper
