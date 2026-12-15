#include "core/NativeSurfaceHost.h"

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
#include <SDL2/SDL.h>
#include <SDL2/SDL_version.h>
#include <wayland-client.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "core/Logger.h"
#endif

namespace GlideWrapper {

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
namespace {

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

}  // namespace

void NativeSurfaceHost::DetachWayland() {
  if (m_wlState) {
    DestroyWaylandSubsurfaceState(
        static_cast<WaylandSubsurfaceState*>(m_wlState),
        /*commitParentIfAlive=*/true);
  }
}

bool NativeSurfaceHost::SyncBoundsWayland(uint32_t& outPixelW,
                                          uint32_t& outPixelH) {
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
  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}
#else
void NativeSurfaceHost::DetachWayland() {}

bool NativeSurfaceHost::SyncBoundsWayland(uint32_t& outPixelW,
                                          uint32_t& outPixelH) {
  outPixelW = m_pixelWidth;
  outPixelH = m_pixelHeight;
  return false;
}
#endif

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

void* NativeSurfaceHost::GetWaylandEventQueue() const {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
  if (m_mode == Mode::WaylandSubsurface && m_wlState) {
    return static_cast<const WaylandSubsurfaceState*>(m_wlState)->queue;
  }
#endif
  return nullptr;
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
