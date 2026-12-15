#include "OpenGLESBackend.h"
#include "OpenGLESInternal.h"

#if !defined(_WIN32)
#include <SDL2/SDL.h>
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
#include <dlfcn.h>
#if defined(HAVE_WAYLAND_EGL)
#include <wayland-egl.h>
#endif
#include <EGL/egl.h>
#include <EGL/eglext.h>
#if defined(HAVE_X11)
#include <X11/Xlib.h>
#ifdef None
#undef None
#endif
#ifdef Success
#undef Success
#endif
#ifdef Always
#undef Always
#endif
#ifdef Status
#undef Status
#endif
#ifdef Bool
#undef Bool
#endif
#endif
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "core/GpuSelection.h"
#include "core/Logger.h"

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
#ifndef EGL_PLATFORM_X11_EXT
#define EGL_PLATFORM_X11_EXT 0x31D5
#endif
#ifndef EGL_PLATFORM_WAYLAND_KHR
#define EGL_PLATFORM_WAYLAND_KHR 0x31D8
#endif
#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif
#ifndef EGL_PLATFORM_DEVICE_EXT
#define EGL_PLATFORM_DEVICE_EXT 0x313F
#endif
#ifndef EGL_DRM_DEVICE_FILE_EXT
#define EGL_DRM_DEVICE_FILE_EXT 0x3233
#endif
#ifndef EGL_RENDERER_EXT
#define EGL_RENDERER_EXT 0x335F
#endif
#endif

namespace GlideWrapper {

#if defined(_WIN32)
namespace Win32Gl {

#define GLIDE_W32_BASE_DEF_(pfnType, name) Pfn_##name pfn_##name = nullptr;
GLIDE_WIN32_WGL_BASE_FUNCS_X(GLIDE_W32_BASE_DEF_)
GLIDE_WIN32_GL11_BASE_FUNCS_X(GLIDE_W32_BASE_DEF_)
#undef GLIDE_W32_BASE_DEF_
#define GLIDE_W32_DEF_(pfnType, name) pfnType pfn_##name = nullptr;
GLIDE_WIN32_GL_FUNCS_X(GLIDE_W32_DEF_)
#undef GLIDE_W32_DEF_

namespace {
HMODULE g_opengl32Mod = nullptr;

bool IsSamePathInsensitive(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
    char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
    if (ca == '/') ca = '\\';
    if (cb == '/') cb = '\\';
    if (ca != cb) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

HMODULE EnsureSystemOpenGL32() {
  if (g_opengl32Mod) return g_opengl32Mod;
  char sysDir[MAX_PATH] = {};
  UINT len = GetSystemDirectoryA(sysDir, MAX_PATH);
  std::string sysPath;
  if (len > 0 && len < MAX_PATH - 16) {
    sysPath = std::string(sysDir) + "\\opengl32.dll";
    g_opengl32Mod = LoadLibraryA(sysPath.c_str());
  }
  if (!g_opengl32Mod) {
    g_opengl32Mod = LoadLibraryA("opengl32.dll");
  }
  if (g_opengl32Mod && !sysPath.empty()) {
    char loadedPath[MAX_PATH] = {};
    if (GetModuleFileNameA(g_opengl32Mod, loadedPath, MAX_PATH) > 0 &&
        !IsSamePathInsensitive(loadedPath, sysPath.c_str())) {
      // Detect when Windows/Wine redirected LoadLibraryA to an app-local
      // 3dfx MiniGL / ICD shim (e.g. GLQuake's opengl32.dll -> glide2x.dll),
      // which would cause recursive WGL failures if called as the host driver.
      GLIDE_LOG(WARN, "GLES",
                "System opengl32.dll load resolved to non-system module '"
                    << loadedPath << "' instead of '" << sysPath
                    << "'. If this is a 3dfx MiniGL shim, use backend=vulkan "
                       "or backend=software instead of backend=opengl_es.");
    }
  }
  return g_opengl32Mod;
}

void* ResolveWin32GlSymbol(HMODULE opengl32Mod, const char* name) {
  PROC proc = pfn_wglGetProcAddress ? pfn_wglGetProcAddress(name) : nullptr;
  const uintptr_t addr = reinterpret_cast<uintptr_t>(proc);
  if (addr == 0 || addr == 1 || addr == 2 || addr == 3 ||
      addr == static_cast<uintptr_t>(-1)) {
    if (opengl32Mod) {
      proc = GetProcAddress(opengl32Mod, name);
    } else {
      proc = nullptr;
    }
  }
  return reinterpret_cast<void*>(proc);
}
}  // namespace

bool LoadBaseFunctions() {
  HMODULE opengl32Mod = EnsureSystemOpenGL32();
  if (!opengl32Mod) {
    GLIDE_LOG(CRITICAL, "GLES",
              "Failed to load system opengl32.dll (err=" << GetLastError()
                                                         << ").");
    return false;
  }
  bool allOk = true;
#define GLIDE_W32_BASE_(pfnType, name)                                        \
  do {                                                                        \
    FARPROC sym = GetProcAddress(opengl32Mod, #name);                         \
    if (!sym) {                                                               \
      GLIDE_LOG(CRITICAL, "GLES",                                             \
                "opengl32.dll missing required base symbol: " << #name);      \
      allOk = false;                                                          \
    } else {                                                                  \
      std::memcpy(&pfn_##name, &sym, sizeof(pfn_##name));                     \
    }                                                                         \
  } while (0);
  GLIDE_WIN32_WGL_BASE_FUNCS_X(GLIDE_W32_BASE_)
  GLIDE_WIN32_GL11_BASE_FUNCS_X(GLIDE_W32_BASE_)
#undef GLIDE_W32_BASE_
  return allOk;
}

bool LoadCoreFunctions() {
  HMODULE opengl32Mod = EnsureSystemOpenGL32();
  bool allOk = true;
#define GLIDE_W32_LOAD_(pfnType, name)                                     \
  do {                                                                     \
    void* sym = ResolveWin32GlSymbol(opengl32Mod, #name);                  \
    std::memcpy(&pfn_##name, &sym, sizeof(pfn_##name));                    \
    if (!pfn_##name) {                                                     \
      GLIDE_LOG(CRITICAL, "GLES",                                          \
                "WGL missing required OpenGL function: " << #name);        \
      allOk = false;                                                       \
    }                                                                      \
  } while (0);
  GLIDE_WIN32_GL_FUNCS_X(GLIDE_W32_LOAD_)
#undef GLIDE_W32_LOAD_
  return allOk;
}

}  // namespace Win32Gl
#endif

bool OpenGLESBackend::AttachWindow(void* nativeWindowHandle, uint32_t width,
                                   uint32_t height, bool windowed) {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized) {
    GLIDE_LOG(CRITICAL, "GLES", "AttachWindow failed: !m_initialized");
    return false;
  }
  if (m_windowAttached) DetachWindow_Locked(lock);

  GLIDE_LOG(INFO, "GLES",
            "Attaching OpenGL ES window surface ("
                << width << "x" << height
                << "), Windowed=" << (windowed ? "Yes" : "No"));

  m_headlessWidth = width;
  m_headlessHeight = height;
  m_guestWidth = width;
  m_guestHeight = height;
  ResetState_Locked();
  lock.unlock();
  TextureManager::GetInstance().InvalidateBackendUploads();
  lock.lock();
  if (!m_initialized) return false;
  m_headlessMode = true;  // Force offscreen rendering unconditionally for
                          // hybrid presentation
  m_msaaSamples = ResolveDesiredMsaaSamples_Locked();

  if (!CreateGLContext(nativeWindowHandle, width, height, windowed)) {
    GLIDE_LOG(CRITICAL, "GLES", "Failed to create OpenGL ES 3.2 context!");
    return false;
  }

  // Detect glSampleMaski support (core in Desktop GL 3.2+ and GLES 3.1+).
#if defined(_WIN32)
  m_supportsSampleMask = (Win32Gl::pfn_glSampleMaski != nullptr);
  glEnable(GL_MULTISAMPLE);
#else
  GLint glMajor = 3, glMinor = 0;
  glGetIntegerv(GL_MAJOR_VERSION, &glMajor);
  glGetIntegerv(GL_MINOR_VERSION, &glMinor);
  m_supportsSampleMask = (glMajor > 3) || (glMajor == 3 && glMinor >= 1);
#endif

  // Probe GL_EXT_texture_compression_s3tc for native BC1/BC2/BC3 (DXT1/3/5)
  // hardware texture upload and buffer_storage for persistent-mapped VBOs.
  m_supportsS3tc = false;
  m_pfnBufferStorage = nullptr;
  {
    bool hasBufferStorageExt = false;
#if defined(_WIN32)
    GLint glMajor = 3, glMinor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &glMajor);
    glGetIntegerv(GL_MINOR_VERSION, &glMinor);
    hasBufferStorageExt = (glMajor > 4) || (glMajor == 4 && glMinor >= 4);
#endif
    GLint numExts = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExts);
    for (GLint i = 0; i < numExts; ++i) {
      const char* ext =
          reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, i));
      if (!ext) continue;
      if (std::strcmp(ext, "GL_EXT_texture_compression_s3tc") == 0) {
        m_supportsS3tc = true;
      }
#if defined(_WIN32)
      else if (std::strcmp(ext, "GL_ARB_buffer_storage") == 0) {
        hasBufferStorageExt = true;
      }
#else
      else if (std::strcmp(ext, "GL_EXT_buffer_storage") == 0) {
        hasBufferStorageExt = true;
      }
#endif
    }
    if (m_supportsS3tc) {
      GLIDE_LOG(INFO, "GLES",
                "GL_EXT_texture_compression_s3tc detected; enabling native "
                "BC1/BC2/BC3 (DXT1/DXT3/DXT5) hardware texture upload.");
    }
    if (hasBufferStorageExt) {
#if defined(_WIN32)
      PROC proc = wglGetProcAddress("glBufferStorage");
      const uintptr_t addr = reinterpret_cast<uintptr_t>(proc);
      if (addr != 0 && addr != 1 && addr != 2 && addr != 3 &&
          addr != static_cast<uintptr_t>(-1)) {
        std::memcpy(&m_pfnBufferStorage, &proc, sizeof(m_pfnBufferStorage));
      }
#elif defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
      if (m_useDirectEgl) {
        auto proc = eglGetProcAddress("glBufferStorageEXT");
        if (proc) {
          std::memcpy(&m_pfnBufferStorage, &proc, sizeof(m_pfnBufferStorage));
        }
      } else {
        void* proc = SDL_GL_GetProcAddress("glBufferStorageEXT");
        if (proc) {
          m_pfnBufferStorage = proc;
        }
      }
#else
      void* proc = SDL_GL_GetProcAddress("glBufferStorageEXT");
      if (proc) {
        m_pfnBufferStorage = proc;
      }
#endif
    }
  }

  // Presentation is now handled GPU-natively via presentation quad and
  // SwapBuffers. No SDL_Renderer or SDL_Texture is required on the window.

  // Dynamic queries of the real hardware renderer!
  const char* renderer =
      reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
  const char* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));

  std::ostringstream logStream;
  logStream << "\n--- Active OpenGL ES Execution Adapter ---\n"
            << "  Adapter     : "
            << (renderer ? renderer : "Generic GLES Device") << " ("
            << (vendor ? vendor : "Unknown") << ")\n"
            << "    Driver    : " << (version ? version : "OpenGL ES 3.2")
            << "\n"
            << "    Pixel Fmt : RGBA8888 D24S8 nAux 1\n"
            << "------------------------------------------";
  GLIDE_LOG(DEBUG, "GLES", logStream.str());

  // Milestone 1: Setup Offscreen Framebuffer Objects (FBOs) for GPU-native
  // rendering (Double-Buffered 1x resolved/aliased targets)
  glGenFramebuffers(2, m_headlessFBOs);
#if defined(_WIN32)
  // Desktop OpenGL 3.3 Core supports glReadPixels(GL_DEPTH_COMPONENT, GL_FLOAT)
  // directly on a GL_DEPTH24_STENCIL8 renderbuffer attachment.
  glGenRenderbuffers(1, &m_sharedDepthRenderbuffer);
  glBindRenderbuffer(GL_RENDERBUFFER, m_sharedDepthRenderbuffer);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
#else
  // OpenGL ES 3.2 forbids glReadPixels(GL_DEPTH_COMPONENT), so attach a shared
  // GL_DEPTH24_STENCIL8 texture that can also be sampled during AUXBUFFER LFB
  // readback via a tiny RGBA8 depth-pack pass.
  glGenTextures(1, &m_sharedDepthTexture);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_sharedDepthTexture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
#ifdef GL_DEPTH_STENCIL_TEXTURE_MODE
  glTexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE,
                  GL_DEPTH_COMPONENT);
#endif
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8,
               static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0,
               GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
  glBindTexture(GL_TEXTURE_2D, 0);
#endif

  for (int i = 0; i < 2; ++i) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_headlessFBOs[i]);

    // Attach our color offscreen GPU rendering texture as GL_COLOR_ATTACHMENT0
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           m_fboTextures[i], 0);

    // Attach the single shared depth+stencil attachment to both FBOs
#if defined(_WIN32)
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_RENDERBUFFER, m_sharedDepthRenderbuffer);
#else
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                           GL_TEXTURE_2D, m_sharedDepthTexture, 0);
#endif

    // Verify FBO completeness
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      GLIDE_LOG(CRITICAL, "GLES", "Headless FBO " << i << " is incomplete!");
      DestroyGLContext();
      return false;
    }

    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFFu);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepthf(1.0f);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  }

  // Allocate offscreen MSAA FBOs when MSAA > 1 (supports grSstWinOpenExt
  // VSA-100 Spatial AA, live GR_AA_MULTI_SAMPLE toggling, and T-Buffer masks).
  const uint32_t desiredMsaa = m_msaaSamples;
  m_msaaSamples = 1;
  m_msaaColorDirty[0] = m_msaaColorDirty[1] = false;
  m_singleSampleColorDirty[0] = m_singleSampleColorDirty[1] = false;

  if (desiredMsaa > 1) {
    GLint maxSamples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    uint32_t targetSamples = 1;
    if (maxSamples >= 2) {
      targetSamples =
          std::min<uint32_t>(desiredMsaa, static_cast<uint32_t>(maxSamples));
      if (targetSamples >= 8) {
        targetSamples = 8;
      } else if (targetSamples >= 4) {
        targetSamples = 4;
      } else if (targetSamples >= 2) {
        targetSamples = 2;
      } else {
        targetSamples = 1;
      }
    }

    if (targetSamples > 1) {
      glGenFramebuffers(2, m_msaaFBOs);
      glGenRenderbuffers(2, m_msaaColorRBOs);
      glGenRenderbuffers(1, &m_msaaDepthRBO);

      glBindRenderbuffer(GL_RENDERBUFFER, m_msaaDepthRBO);
      glRenderbufferStorageMultisample(
          GL_RENDERBUFFER, static_cast<GLsizei>(targetSamples),
          GL_DEPTH24_STENCIL8, static_cast<GLsizei>(width),
          static_cast<GLsizei>(height));

      bool msaaComplete = true;
      for (int i = 0; i < 2; ++i) {
        glBindRenderbuffer(GL_RENDERBUFFER, m_msaaColorRBOs[i]);
        glRenderbufferStorageMultisample(
            GL_RENDERBUFFER, static_cast<GLsizei>(targetSamples), GL_RGBA8,
            static_cast<GLsizei>(width), static_cast<GLsizei>(height));

        glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFBOs[i]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_RENDERBUFFER, m_msaaColorRBOs[i]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                  GL_RENDERBUFFER, m_msaaDepthRBO);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) !=
            GL_FRAMEBUFFER_COMPLETE) {
          msaaComplete = false;
          break;
        }

        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFFu);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClearDepthf(1.0f);
        glClearStencil(0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                GL_STENCIL_BUFFER_BIT);
      }

      if (msaaComplete) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFBOs[0]);
        GLint actualSamples = 0;
        glGetIntegerv(GL_SAMPLES, &actualSamples);
        m_msaaSamples = (actualSamples > 1)
                            ? static_cast<uint32_t>(actualSamples)
                            : targetSamples;
        GLIDE_LOG(INFO, "GLES",
                  "Offscreen MSAA FBOs initialized: "
                      << m_msaaSamples << "x MSAA (requested=" << desiredMsaa
                      << ", max=" << maxSamples << ", sampleMask="
                      << (m_supportsSampleMask ? "yes" : "no") << ").");
      } else {
        GLIDE_LOG(WARN, "GLES",
                  "Offscreen MSAA FBO incomplete for "
                      << targetSamples << "x; falling back to 1x.");
        glDeleteRenderbuffers(1, &m_msaaDepthRBO);
        glDeleteRenderbuffers(2, m_msaaColorRBOs);
        glDeleteFramebuffers(2, m_msaaFBOs);
        m_msaaDepthRBO = 0;
        m_msaaColorRBOs[0] = m_msaaColorRBOs[1] = 0;
        m_msaaFBOs[0] = m_msaaFBOs[1] = 0;
        m_msaaSamples = 1;
      }
    }
  }

  glBindRenderbuffer(GL_RENDERBUFFER, 0);
  // Restore default framebuffer binding
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  // Print dynamic startup telemetry info with the actual offscreen FBO samples
  {
    const uint32_t samplesVal = (m_msaaSamples > 1) ? m_msaaSamples : 0;
    std::cout << "Info: Pixel Format RGBA8888 D24S8 nAux 0 nSamples "
              << samplesVal << " " << samplesVal << "\r\n";
    std::cout << "Info: Drawable Size: " << width << "x" << height << "\r\n"
              << std::flush;
  }

  GLIDE_LOG(INFO, "GLES",
            "Double-buffered offscreen FBOs & Depth Renderbuffers initialized "
            "successfully.");

  // Disable dithering to ensure 100% flat and mathematically consistent color
  // outputs, preventing 1-LSB noise from failing precision regression tests.
  glDisable(GL_DITHER);

  // Milestone 3: Compile shaders and allocate dynamic VBO/VAO
  if (!CreateGeomShaders()) {
    GLIDE_LOG(CRITICAL, "GLES", "Failed to compile GLES geometry shaders!");
    DestroyGLContext();
    return false;
  }
  if (!CreateGeomBuffers()) {
    GLIDE_LOG(CRITICAL, "GLES", "Failed to allocate GLES geometry buffers!");
    DestroyGLContext();
    return false;
  }

  // Configure lazily-allocated CPU LFB staging (0 bytes until LFB is touched)
  m_lfbStaging.Configure(width, height, /*allocateEagerly=*/false);
  m_activeRenderBuffer = 1;  // GR_BUFFER_BACKBUFFER
  m_swizzleBuffer.clear();
  m_swizzleBuffer.shrink_to_fit();

  SetClipWindow_Locked(0, 0, width, height);

  m_hudOverlay.Configure(m_config, {"GLES", width, height});
  m_hudUploadedRev = 0;

  m_frontFlushTimer.ResetForAttach();
  m_frontPacer.Reset();
  m_windowAttached = true;
  m_renderThreadEstablished = false;
  m_passthruSuspended.store(false, std::memory_order_relaxed);

  // Preserve any foreign host EGL context (e.g. DOSBox-X output=opengl on
  // Wayland) when returning from grSstWinOpen, and release our WGL/Direct-EGL
  // context bound during initialization so titles that call grSstWinOpen on a
  // setup thread and render on a different thread (e.g. EA Thrash games,
  // BugRiders) can acquire the context without ERROR_BUSY (170) /
  // EGL_BAD_ACCESS.
  RestoreHostContextIfSaved();
  ReleaseFrontPresentContext_Locked();
  return true;
}

void OpenGLESBackend::SetPassthruMode(bool show3dfx) {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!show3dfx) {
    m_contextBoundValid = false;
    const bool wasSuspended =
        m_passthruSuspended.exchange(true, std::memory_order_relaxed);
    // Unbind the WGL context before yielding to Win32 GDI menus / modal dialogs
    // so GDI owns the HWND cleanly and another thread (e.g. exit cleanup) will
    // not encounter ERROR_BUSY (170).
    ReleaseWglContextOnCurrentThread_Locked();
    if (!wasSuspended && m_windowAttached &&
        m_surfaceHost.GetMode() == NativeSurfaceHost::Mode::Win32Embedded) {
      lock.unlock();
      m_surfaceHost.SetWin32PassthruSuspended(true);
      lock.lock();
      GLIDE_LOG(INFO, "GLES",
                "Yielded Win32Embedded presentation surface for VGA "
                "pass-through (SHOW_VGA).");
    }
    return;
  }

  if (!m_passthruSuspended.exchange(false, std::memory_order_relaxed)) {
    return;
  }
  if (!m_initialized || !m_windowAttached ||
      m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Win32Embedded) {
    return;
  }

  // Synchronously restore borderless fullscreen and reclaim foreground focus
  // inside grSstPassthruMode(SHOW_SST1) — outside m_mutex so Win32 WndProc
  // callbacks cannot self-deadlock — so titles whose pause loop waits for
  // WM_ACTIVATEAPP(TRUE) (e.g. Pandemonium!) wake before reaching SwapBuffers.
  uint32_t hostW = 0;
  uint32_t hostH = 0;
  m_contextBoundValid = false;
  lock.unlock();
  m_surfaceHost.NotifyWin32PassthruReclaimed();
  m_surfaceHost.SyncBounds(hostW, hostH);
  lock.lock();
  if (!m_initialized || !m_windowAttached ||
      m_passthruSuspended.load(std::memory_order_relaxed)) {
    return;
  }
  (void)m_surfaceHost.ConsumeSurfaceInvalidated();
  // Refresh the Win32 WGL HDC immediately after a SHOW_VGA menu/dialog cycle
  // (e.g. SetMenu / WS_SYSMENU changes), leaving the HGLRC unbound until the
  // next Glide draw call acquires it via EnsureContextCurrent().
  RebindWglHdc_Locked(/*rebindCurrent=*/false);
  GLIDE_LOG(INFO, "GLES",
            "Reclaimed Win32Embedded presentation surface for 3dfx "
            "output (SHOW_SST1).");
}

void OpenGLESBackend::ReleaseThreadContext() {
  std::lock_guard<std::mutex> lock(m_mutex);
  ReleaseWglContextOnCurrentThread_Locked();
}

void OpenGLESBackend::ReleaseWglContextOnCurrentThread_Locked() {
  m_contextBoundValid = false;
#if defined(_WIN32)
  if (m_useWgl && m_wglContext) {
    HGLRC ctx = static_cast<HGLRC>(m_wglContext);
    if (wglGetCurrentContext() == ctx) {
      wglMakeCurrent(nullptr, nullptr);
    }
  }
#endif
}

void OpenGLESBackend::RebindWglHdc_Locked(bool rebindCurrent) {
  m_contextBoundValid = false;
#if defined(_WIN32)
  if (!m_useWgl || !m_wglTargetHwnd || !m_wglContext || m_wglDummyHwnd) {
    return;
  }
  HWND hwnd = static_cast<HWND>(m_wglTargetHwnd);
  if (!IsWindow(hwnd)) {
    return;
  }
  ReleaseWglContextOnCurrentThread_Locked();
  if (m_wglHdc) {
    ReleaseDC(hwnd, static_cast<HDC>(m_wglHdc));
    m_wglHdc = nullptr;
  }
  HDC newHdc = GetDC(hwnd);
  if (newHdc) {
    m_wglHdc = static_cast<void*>(newHdc);
    if (rebindCurrent) {
      if (!wglMakeCurrent(newHdc, static_cast<HGLRC>(m_wglContext))) {
        GLIDE_LOG(WARN, "GLES",
                  "WGL re-bind after host HWND mutation failed: err="
                      << GetLastError());
      } else {
        m_contextBoundThread = std::this_thread::get_id();
        m_contextBoundValid = true;
        GLIDE_LOG(INFO, "GLES",
                  "Re-bound Win32 WGL HDC after host HWND surface "
                  "mutation.");
      }
    }
  }
  m_surfaceHost.RefreshWin32SurfaceFingerprint();
#else
  (void)rebindCurrent;
#endif
}


void OpenGLESBackend::DetachWindow() {
  std::unique_lock<std::mutex> lock(m_mutex);
  DetachWindow_Locked(lock);
}

void OpenGLESBackend::DetachWindow_Locked(std::unique_lock<std::mutex>& lock) {
  if (!m_windowAttached) return;
  m_windowAttached = false;
  m_renderThreadEstablished = false;
  m_frontPacer.Reset();
  m_frontFlushTimer.Clear();
  if (m_frontFlushTimer.HasWorker()) {
    lock.unlock();
    m_frontFlushTimer.Stop();
    lock.lock();
  }
  GLIDE_LOG(INFO, "GLES",
            "Detaching OpenGL ES window surface and freeing buffers.");

  DestroyGLContext();

  m_auxDepthShadowValid = false;
  m_cpuAuxShadow.Reset();
  m_lfbStaging.Release();
  m_swizzleBuffer.clear();
  m_swizzleBuffer.shrink_to_fit();

  m_windowAttached = false;
  m_passthruSuspended.store(false, std::memory_order_relaxed);
  BumpAllLfbReadGens_Locked();

  // DestroyGLContext() deleted all GL texture objects; invalidate
  // TextureManager's per-TMU upload flags outside m_mutex (preserving strict
  // TextureManager -> Backend lock ordering) so a subsequent AttachWindow()
  // + grTexSource() re-uploads still-resident CPU textures cleanly.
  lock.unlock();
  TextureManager::GetInstance().InvalidateBackendUploads();
  lock.lock();
}


void OpenGLESBackend::ReleaseFrontPresentContext_Locked() {
  m_contextBoundValid = false;
  if (m_useWgl) {
    ReleaseWglContextOnCurrentThread_Locked();
    return;
  }
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
  if (m_useDirectEgl && m_eglDisplay && m_eglContext) {
    EGLDisplay dpy = static_cast<EGLDisplay>(m_eglDisplay);
    const EGLenum prevApi = eglQueryAPI();
    if (prevApi != EGL_OPENGL_ES_API) {
      eglBindAPI(EGL_OPENGL_ES_API);
    }
    if (eglGetCurrentContext() == static_cast<EGLContext>(m_eglContext)) {
      eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (prevApi == EGL_OPENGL_API || prevApi == EGL_OPENVG_API) {
      eglBindAPI(prevApi);
    }
  }
#endif
}


#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL) && \
    defined(HAVE_X11)
namespace {
struct GlxInterop {
  using PfnGetCurrentContext = void* (*)();
  using PfnGetCurrentDisplay = void* (*)();
  using PfnGetCurrentDrawable = unsigned long (*)();
  using PfnGetCurrentReadDrawable = unsigned long (*)();
  using PfnMakeContextCurrent = int (*)(void*, unsigned long, unsigned long,
                                        void*);
  using PfnMakeCurrent = int (*)(void*, unsigned long, void*);

  PfnGetCurrentContext getCurrentContext = nullptr;
  PfnGetCurrentDisplay getCurrentDisplay = nullptr;
  PfnGetCurrentDrawable getCurrentDrawable = nullptr;
  PfnGetCurrentReadDrawable getCurrentReadDrawable = nullptr;
  PfnMakeContextCurrent makeContextCurrent = nullptr;
  PfnMakeCurrent makeCurrent = nullptr;
  void* dlHandle = nullptr;

  bool TryLoadFrom(void* handle) {
    auto sym = [handle](const char* name) -> void* {
      return ::dlsym(handle, name);
    };
    auto ctxFn =
        reinterpret_cast<PfnGetCurrentContext>(sym("glXGetCurrentContext"));
    auto dpyFn =
        reinterpret_cast<PfnGetCurrentDisplay>(sym("glXGetCurrentDisplay"));
    auto drawFn =
        reinterpret_cast<PfnGetCurrentDrawable>(sym("glXGetCurrentDrawable"));
    auto makeCtxCurFn =
        reinterpret_cast<PfnMakeContextCurrent>(sym("glXMakeContextCurrent"));
    auto makeCurFn = reinterpret_cast<PfnMakeCurrent>(sym("glXMakeCurrent"));
    if (!ctxFn || !dpyFn || !drawFn || (!makeCtxCurFn && !makeCurFn)) {
      return false;
    }
    getCurrentContext = ctxFn;
    getCurrentDisplay = dpyFn;
    getCurrentDrawable = drawFn;
    getCurrentReadDrawable = reinterpret_cast<PfnGetCurrentReadDrawable>(
        sym("glXGetCurrentReadDrawable"));
    makeContextCurrent = makeCtxCurFn;
    makeCurrent = makeCurFn;
    return true;
  }

  void Resolve() {
    if (getCurrentContext) return;
    if (TryLoadFrom(RTLD_DEFAULT)) return;

    // SDL2 / SDL3 (sdl2-compat) typically dlopen()s libGLX.so.0 or libGL.so.1
    // with RTLD_LOCAL, so RTLD_DEFAULT cannot see their symbols. Probe only
    // already-loaded libraries via RTLD_NOLOAD (never force-load GLX).
    static constexpr const char* kGlxLibs[] = {"libGLX.so.0", "libGL.so.1"};
    for (const char* lib : kGlxLibs) {
      void* h = ::dlopen(lib, RTLD_NOW | RTLD_NOLOAD);
      if (!h) continue;
      if (TryLoadFrom(h)) {
        dlHandle = h;
        return;
      }
      ::dlclose(h);
    }
  }

  bool Available() {
    Resolve();
    return getCurrentContext && getCurrentDisplay && getCurrentDrawable &&
           (makeContextCurrent || makeCurrent);
  }
};

GlxInterop& GetGlxInterop() {
  static GlxInterop s_glx;
  return s_glx;
}
}  // namespace
#endif

void OpenGLESBackend::SaveCurrentHostEglContext() {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
  if (!m_hasSavedHostEgl) {
    const EGLenum curApi = eglQueryAPI();
    const EGLContext curCtx = eglGetCurrentContext();
    if (curCtx != EGL_NO_CONTEXT && curCtx != m_eglContext) {
      m_savedHostEglApi = static_cast<uint32_t>(curApi);
      m_savedHostEglDisplay = eglGetCurrentDisplay();
      m_savedHostEglDraw = eglGetCurrentSurface(EGL_DRAW);
      m_savedHostEglRead = eglGetCurrentSurface(EGL_READ);
      m_savedHostEglContext = curCtx;
      m_hasSavedHostEgl = true;
      m_savedHostEglFromSdl = (SDL_WasInit(SDL_INIT_VIDEO) != 0);
    }
  }
#if defined(HAVE_X11)
  // On Linux libglvnd, a thread cannot have both a GLX context (used by
  // DOSBox-X output=opengl or SDL_Renderer on X11/XWayland) and an EGL context
  // current simultaneously (eglMakeCurrent returns EGL_BAD_ACCESS = 0x3002).
  // Dynamically save & suspend any active GLX context, then restore it cleanly
  // in RestoreHostContextIfSaved().
  if (!m_hasSavedHostGlx) {
    auto& glx = GetGlxInterop();
    if (glx.Available()) {
      void* glxCtx = glx.getCurrentContext();
      if (glxCtx != nullptr) {
        void* glxDpy = glx.getCurrentDisplay();
        unsigned long glxDraw = glx.getCurrentDrawable();
        unsigned long glxRead = glx.getCurrentReadDrawable
                                    ? glx.getCurrentReadDrawable()
                                    : glxDraw;
        m_savedHostGlxDisplay = glxDpy;
        m_savedHostGlxDraw = glxDraw;
        m_savedHostGlxRead = glxRead;
        m_savedHostGlxContext = glxCtx;
        m_hasSavedHostGlx = true;
        m_savedHostGlxFromSdl = (SDL_WasInit(SDL_INIT_VIDEO) != 0);
        if (glxDpy) {
          if (glx.makeContextCurrent) {
            glx.makeContextCurrent(glxDpy, 0, 0, nullptr);
          } else if (glx.makeCurrent) {
            glx.makeCurrent(glxDpy, 0, nullptr);
          }
        }
      }
    }
  }
#endif
#endif
}

void OpenGLESBackend::RestoreHostContextIfSaved(bool hostParentAlive,
                                                bool syncGlxErrors) {
  m_contextBoundValid = false;
  InvalidateGlBindingCache();
  (void)hostParentAlive;
  (void)syncGlxErrors;
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
  if (m_hasSavedHostEgl) {
    const EGLenum api = static_cast<EGLenum>(m_savedHostEglApi);
    const EGLDisplay dpy = static_cast<EGLDisplay>(m_savedHostEglDisplay);
    const EGLSurface draw = static_cast<EGLSurface>(m_savedHostEglDraw);
    const EGLSurface read = static_cast<EGLSurface>(m_savedHostEglRead);
    const EGLContext ctx = static_cast<EGLContext>(m_savedHostEglContext);
    const bool fromSdl = m_savedHostEglFromSdl;
    m_hasSavedHostEgl = false;
    m_savedHostEglFromSdl = false;
    m_savedHostEglApi = 0;
    m_savedHostEglDisplay = nullptr;
    m_savedHostEglDraw = nullptr;
    m_savedHostEglRead = nullptr;
    m_savedHostEglContext = nullptr;
    const bool sdlShutDown = fromSdl && (SDL_WasInit(SDL_INIT_VIDEO) == 0);
    if (hostParentAlive && !sdlShutDown && dpy != EGL_NO_DISPLAY &&
        ctx != EGL_NO_CONTEXT) {
      if (api == EGL_OPENGL_API || api == EGL_OPENGL_ES_API ||
          api == EGL_OPENVG_API) {
        eglBindAPI(api);
      }
      eglMakeCurrent(dpy, draw, read, ctx);
    }
  }
#if defined(HAVE_X11)
  if (m_hasSavedHostGlx) {
    void* glxDpy = m_savedHostGlxDisplay;
    const unsigned long glxDraw = m_savedHostGlxDraw;
    const unsigned long glxRead = m_savedHostGlxRead;
    void* glxCtx = m_savedHostGlxContext;
    const bool fromSdl = m_savedHostGlxFromSdl;
    m_hasSavedHostGlx = false;
    m_savedHostGlxFromSdl = false;
    m_savedHostGlxDisplay = nullptr;
    m_savedHostGlxDraw = 0;
    m_savedHostGlxRead = 0;
    m_savedHostGlxContext = nullptr;

    // Release our EGL context on this thread before re-binding GLX so libglvnd
    // never rejects glXMakeContextCurrent with BadAccess.
    if (m_useDirectEgl && m_eglDisplay) {
      eglBindAPI(EGL_OPENGL_ES_API);
      eglMakeCurrent(static_cast<EGLDisplay>(m_eglDisplay), EGL_NO_SURFACE,
                     EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    // If the host SDL video subsystem has already shut down (SDL_Quit()),
    // XCloseDisplay() freed glxDpy and glXDestroyContext() destroyed glxCtx.
    // Never dereference freed GLX/Xlib pointers during late teardown.
    const bool sdlShutDown = fromSdl && (SDL_WasInit(SDL_INIT_VIDEO) == 0);
    if (!hostParentAlive || sdlShutDown) {
      return;
    }
    auto& glx = GetGlxInterop();
    if (glx.Available() && glxDpy && glxCtx) {
      if (syncGlxErrors) {
        static std::mutex s_glxTrapMutex;
        std::lock_guard<std::mutex> trapLock(s_glxTrapMutex);
        auto prevHandler = XSetErrorHandler(
            [](Display*, XErrorEvent*) -> int { return 0; });
        if (glx.makeContextCurrent) {
          glx.makeContextCurrent(glxDpy, glxDraw, glxRead, glxCtx);
        } else if (glx.makeCurrent) {
          glx.makeCurrent(glxDpy, glxDraw, glxCtx);
        }
        XSync(static_cast<Display*>(glxDpy), False);
        XSetErrorHandler(prevHandler);
      } else {
        if (glx.makeContextCurrent) {
          glx.makeContextCurrent(glxDpy, glxDraw, glxRead, glxCtx);
        } else if (glx.makeCurrent) {
          glx.makeCurrent(glxDpy, glxDraw, glxCtx);
        }
      }
    }
  }
#endif
#endif
}

bool OpenGLESBackend::EnsureContextCurrent() {
  const std::thread::id curTid = std::this_thread::get_id();
  if (__builtin_expect(m_contextBoundValid && m_contextBoundThread == curTid,
                       1)) {
    return true;
  }

  if (m_useWgl) {
#if defined(_WIN32)
    if (!m_wglHdc || !m_wglContext) return false;
    HDC hdc = static_cast<HDC>(m_wglHdc);
    HGLRC ctx = static_cast<HGLRC>(m_wglContext);
    if (wglGetCurrentContext() == ctx && wglGetCurrentDC() == hdc) {
      m_contextBoundThread = curTid;
      m_contextBoundValid = true;
      return true;
    }
    if (!wglMakeCurrent(hdc, ctx)) {
      ++m_makeCurrentFailCount;
      if (m_makeCurrentFailCount <= 5 ||
          (m_makeCurrentFailCount % 10000) == 0) {
        GLIDE_LOG(CRITICAL, "GLES",
                  "wglMakeCurrent failed: err=" << GetLastError()
                      << " (count=" << m_makeCurrentFailCount << ")");
      }
      return false;
    }
    m_makeCurrentFailCount = 0;
    m_contextBoundThread = curTid;
    m_contextBoundValid = true;
    return true;
#else
    return false;
#endif
  }

  if (m_useDirectEgl) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
    if (!m_eglDisplay || !m_eglContext) return false;
    EGLDisplay dpy = static_cast<EGLDisplay>(m_eglDisplay);
    EGLContext ctx = static_cast<EGLContext>(m_eglContext);
    EGLSurface surf =
        m_eglSurface ? static_cast<EGLSurface>(m_eglSurface) : EGL_NO_SURFACE;
    const EGLenum curApi = eglQueryAPI();
    const EGLContext curCtx = eglGetCurrentContext();
    if (curApi == EGL_OPENGL_ES_API && curCtx == ctx &&
        eglGetCurrentDisplay() == dpy &&
        eglGetCurrentSurface(EGL_DRAW) == surf) {
      m_contextBoundThread = curTid;
      m_contextBoundValid = true;
      return true;
    }
    SaveCurrentHostEglContext();
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglMakeCurrent(dpy, surf, surf, ctx)) {
      GLIDE_LOG(CRITICAL, "GLES",
                "eglMakeCurrent failed: 0x" << std::hex << eglGetError()
                                            << std::dec);
      return false;
    }
    m_contextBoundThread = curTid;
    m_contextBoundValid = true;
    return true;
#else
    return false;
#endif
  }

#if !defined(_WIN32)
  if (m_sdlGlContext && m_surfaceHost.GetSDLWindow()) {
    if (SDL_GL_GetCurrentContext() == m_sdlGlContext) {
      m_contextBoundThread = curTid;
      m_contextBoundValid = true;
      return true;
    }
    if (SDL_GL_MakeCurrent(m_surfaceHost.GetSDLWindow(), m_sdlGlContext) < 0) {
      GLIDE_LOG(CRITICAL, "GLES",
                "SDL_GL_MakeCurrent failed: " << SDL_GetError());
      return false;
    }
    m_contextBoundThread = curTid;
    m_contextBoundValid = true;
    return true;
  }
#endif
  return false;
}

bool OpenGLESBackend::CreateDirectEglContext() {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
  const auto mode = m_surfaceHost.GetMode();
  EGLDisplay eglDpy = EGL_NO_DISPLAY;
  bool ownedDisplay = false;
  EGLint nativeVisualId = 0;

  auto getPlatformDisplay = [&](EGLenum platform, void* nativeDpy) -> EGLDisplay {
    // Prefer EGL 1.5 core eglGetPlatformDisplay when linked, falling back to
    // EGL_EXT_platform_base if needed.
    EGLDisplay d = eglGetPlatformDisplay(platform, nativeDpy, nullptr);
    if (d == EGL_NO_DISPLAY) {
      using PfnGetPlatformDisplayExt =
          EGLDisplay (*)(EGLenum, void*, const EGLint*);
      auto fn = reinterpret_cast<PfnGetPlatformDisplayExt>(
          eglGetProcAddress("eglGetPlatformDisplayEXT"));
      if (fn) {
        d = fn(platform, nativeDpy, nullptr);
      }
    }
    return d;
  };

  if (mode == NativeSurfaceHost::Mode::Headless) {
    if (m_config.gpuPreference != GpuPreference::Default) {
      using GlideEglDeviceExt = void*;
      using PfnEglQueryDevicesExt =
          EGLBoolean (*)(EGLint, GlideEglDeviceExt*, EGLint*);
      using PfnEglQueryDeviceStringExt =
          const char* (*)(GlideEglDeviceExt, EGLint);
      auto queryDevices = reinterpret_cast<PfnEglQueryDevicesExt>(
          eglGetProcAddress("eglQueryDevicesEXT"));
      auto queryDeviceString = reinterpret_cast<PfnEglQueryDeviceStringExt>(
          eglGetProcAddress("eglQueryDeviceStringEXT"));
      if (queryDevices && queryDeviceString) {
        EGLint numDevices = 0;
        if (queryDevices(0, nullptr, &numDevices) && numDevices > 0) {
          std::vector<GlideEglDeviceExt> devices(
              static_cast<size_t>(numDevices), nullptr);
          if (queryDevices(numDevices, devices.data(), &numDevices) &&
              numDevices > 0) {
            devices.resize(static_cast<size_t>(numDevices));
            std::vector<EglDeviceCandidate> candidates;
            candidates.reserve(devices.size());
            for (GlideEglDeviceExt dev : devices) {
              EglDeviceCandidate cand;
              const char* extRaw = queryDeviceString(dev, EGL_EXTENSIONS);
              (void)eglGetError();
              const char* drmRaw =
                  queryDeviceString(dev, EGL_DRM_DEVICE_FILE_EXT);
              (void)eglGetError();
              const char* rendRaw = queryDeviceString(dev, EGL_RENDERER_EXT);
              (void)eglGetError();
              cand.extensions = extRaw ? extRaw : "";
              cand.drmNode = drmRaw ? drmRaw : "";
              cand.renderer = rendRaw ? rendRaw : "";
              cand.isSoftware =
                  ContainsAsciiCaseInsensitive(cand.extensions,
                                               "EGL_MESA_device_software") ||
                  IsSoftwareGlRenderer(cand.renderer.c_str());
              cand.usable = cand.isSoftware || !cand.renderer.empty();
              candidates.push_back(std::move(cand));
            }
            const int chosenIdx = SelectEglDeviceCandidate(
                candidates, m_config.gpuPreference, m_config.gpuNameMatch);
            if (chosenIdx >= 0) {
              const auto& chosen = candidates[static_cast<size_t>(chosenIdx)];
              eglDpy = getPlatformDisplay(
                  EGL_PLATFORM_DEVICE_EXT,
                  devices[static_cast<size_t>(chosenIdx)]);
              if (eglDpy != EGL_NO_DISPLAY) {
                GLIDE_LOG(
                    INFO, "GLES",
                    "Headless EGL selected device["
                        << chosenIdx << "] renderer='"
                        << (chosen.renderer.empty() ? "(software)"
                                                    : chosen.renderer)
                        << "' drm='" << chosen.drmNode << "'.");
              }
            }
          }
        }
      }
    }
    if (eglDpy == EGL_NO_DISPLAY) {
      eglDpy = getPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,
                                  EGL_DEFAULT_DISPLAY);
    }
    if (eglDpy == EGL_NO_DISPLAY) {
      eglDpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    }
    ownedDisplay = true;
  }
#if defined(HAVE_X11)
  else if (mode == NativeSurfaceHost::Mode::X11Child) {
    Display* x11Dpy = static_cast<Display*>(m_surfaceHost.GetX11Display());
    Window x11Win = static_cast<Window>(m_surfaceHost.GetX11Window());
    if (!x11Dpy || x11Win == 0) {
      GLIDE_LOG(CRITICAL, "GLES", "Missing X11Display or X11 child window.");
      return false;
    }
    eglDpy = getPlatformDisplay(EGL_PLATFORM_X11_EXT, x11Dpy);
    if (eglDpy == EGL_NO_DISPLAY) {
      eglDpy = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(x11Dpy));
    }
    // NativeSurfaceHost opens its own private XOpenDisplay(nullptr), so this
    // EGLDisplay is exclusively ours.
    ownedDisplay = true;

    XWindowAttributes wa{};
    if (XGetWindowAttributes(x11Dpy, x11Win, &wa) && wa.visual) {
      nativeVisualId = static_cast<EGLint>(XVisualIDFromVisual(wa.visual));
    }
  }
#endif
#if defined(HAVE_WAYLAND) && defined(HAVE_WAYLAND_EGL)
  else if (mode == NativeSurfaceHost::Mode::WaylandSubsurface) {
    void* wlDpy = m_surfaceHost.GetWaylandDisplay();
    if (!wlDpy || !m_surfaceHost.GetWaylandSurface()) {
      GLIDE_LOG(CRITICAL, "GLES",
                "Missing Wayland display or child subsurface.");
      return false;
    }
    eglDpy = getPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, wlDpy);
    // CRITICAL: wl_display* is borrowed from the host (DOSBox-X / SDL).
    // eglTerminate() is NOT reference-counted, so NEVER terminate a borrowed
    // Wayland EGLDisplay or we will destroy the host's OpenGL context!
    ownedDisplay = false;
  }
#endif
  else {
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateDirectEglContext unsupported for mode="
                  << NativeSurfaceHost::ModeToString(mode));
    return false;
  }

  if (eglDpy == EGL_NO_DISPLAY) {
    GLIDE_LOG(CRITICAL, "GLES",
              "Failed to acquire EGLDisplay for mode="
                  << NativeSurfaceHost::ModeToString(mode) << " (err=0x"
                  << std::hex << eglGetError() << std::dec << ").");
    return false;
  }

  EGLint major = 0;
  EGLint minor = 0;
  if (!eglInitialize(eglDpy, &major, &minor)) {
    GLIDE_LOG(CRITICAL, "GLES",
              "eglInitialize failed (err=0x" << std::hex << eglGetError()
                                             << std::dec << ").");
    return false;
  }

  m_eglDisplay = eglDpy;
  m_eglDisplayOwned = ownedDisplay;
  m_useDirectEgl = true;

  if (!eglBindAPI(EGL_OPENGL_ES_API)) {
    GLIDE_LOG(CRITICAL, "GLES",
              "eglBindAPI(EGL_OPENGL_ES_API) failed (err=0x"
                  << std::hex << eglGetError() << std::dec << ").");
    return false;
  }

  // Choose an OpenGL ES 3.x EGLConfig matching the target surface type.
  EGLConfig cfg = nullptr;
  EGLint numConfigs = 0;

  if (mode == NativeSurfaceHost::Mode::Headless) {
    const EGLint pbufferAttribs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_NONE,
    };
    eglChooseConfig(eglDpy, pbufferAttribs, &cfg, 1, &numConfigs);
    if (numConfigs == 0) {
      const EGLint surfacelessAttribs[] = {
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE, 8,
          EGL_GREEN_SIZE, 8,
          EGL_BLUE_SIZE, 8,
          EGL_NONE,
      };
      eglChooseConfig(eglDpy, surfacelessAttribs, &cfg, 1, &numConfigs);
    }
  } else {
    // Per EGL 1.5 spec (Table 3.4), eglChooseConfig IGNORES
    // EGL_NATIVE_VISUAL_ID in the input attribute list. For X11 child windows,
    // we MUST enumerate candidate configs and match EGL_NATIVE_VISUAL_ID via
    // eglGetConfigAttrib(), otherwise real-GPU drivers reject the window
    // surface with EGL_BAD_CONFIG (0x3005).
    auto findConfigForVisual = [&](const EGLint* attribs,
                                   EGLint targetVisualId) -> EGLConfig {
      EGLint total = 0;
      if (!eglChooseConfig(eglDpy, attribs, nullptr, 0, &total) || total <= 0) {
        return nullptr;
      }
      std::vector<EGLConfig> candidates(static_cast<size_t>(total));
      EGLint returned = 0;
      if (!eglChooseConfig(eglDpy, attribs, candidates.data(), total,
                           &returned) ||
          returned <= 0) {
        return nullptr;
      }
      candidates.resize(static_cast<size_t>(returned));

      EGLConfig firstMatch = nullptr;
      for (EGLConfig c : candidates) {
        EGLint visId = 0;
        if (!eglGetConfigAttrib(eglDpy, c, EGL_NATIVE_VISUAL_ID, &visId) ||
            visId != targetVisualId) {
          continue;
        }
        if (!firstMatch) {
          firstMatch = c;
        }
        // Prefer a non-MSAA default framebuffer config because our internal
        // FBO handles Glide rendering and MSAA resolves explicitly.
        EGLint samples = 0;
        if (eglGetConfigAttrib(eglDpy, c, EGL_SAMPLES, &samples) &&
            samples == 0) {
          return c;
        }
      }
      return firstMatch;
    };

    if (nativeVisualId != 0) {
      // Omit EGL_ALPHA_SIZE here so 24-bit TrueColor X11 visuals (alpha=0)
      // match on the first pass.
      const EGLint rgb8WinAttribs[] = {
          EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE, 8,
          EGL_GREEN_SIZE, 8,
          EGL_BLUE_SIZE, 8,
          EGL_NONE,
      };
      cfg = findConfigForVisual(rgb8WinAttribs, nativeVisualId);

      if (!cfg) {
        const EGLint anyEs3WinAttribs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_NONE,
        };
        cfg = findConfigForVisual(anyEs3WinAttribs, nativeVisualId);
      }

      if (!cfg) {
        // Last-resort scan of every EGLConfig on the display for an exact
        // X11 visual match supporting windowed ES3.
        EGLint total = 0;
        if (eglGetConfigs(eglDpy, nullptr, 0, &total) && total > 0) {
          std::vector<EGLConfig> allConfigs(static_cast<size_t>(total));
          EGLint returned = 0;
          if (eglGetConfigs(eglDpy, allConfigs.data(), total, &returned) &&
              returned > 0) {
            allConfigs.resize(static_cast<size_t>(returned));
            for (EGLConfig c : allConfigs) {
              EGLint visId = 0;
              EGLint surfType = 0;
              EGLint rendType = 0;
              if (eglGetConfigAttrib(eglDpy, c, EGL_NATIVE_VISUAL_ID, &visId) &&
                  visId == nativeVisualId &&
                  eglGetConfigAttrib(eglDpy, c, EGL_SURFACE_TYPE, &surfType) &&
                  (surfType & EGL_WINDOW_BIT) != 0 &&
                  eglGetConfigAttrib(eglDpy, c, EGL_RENDERABLE_TYPE,
                                     &rendType) &&
                  (rendType & EGL_OPENGL_ES3_BIT) != 0) {
                cfg = c;
                break;
              }
            }
          }
        }
      }

      if (cfg) {
        numConfigs = 1;
      } else {
        GLIDE_LOG(INFO, "GLES",
                  "No OpenGL ES 3.x window EGLConfig matched parent X11 visual "
                  "0x" << std::hex << nativeVisualId << std::dec
                       << "; selecting preferred EGL visual and recreating "
                          "X11Child.");
      }
    }

    if (numConfigs == 0) {
      const EGLint winAttribs[] = {
          EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE, 8,
          EGL_GREEN_SIZE, 8,
          EGL_BLUE_SIZE, 8,
          EGL_ALPHA_SIZE, 8,
          EGL_NONE,
      };
      eglChooseConfig(eglDpy, winAttribs, &cfg, 1, &numConfigs);
    }
    if (numConfigs == 0) {
      const EGLint fallbackAttribs[] = {
          EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE, 8,
          EGL_GREEN_SIZE, 8,
          EGL_BLUE_SIZE, 8,
          EGL_NONE,
      };
      eglChooseConfig(eglDpy, fallbackAttribs, &cfg, 1, &numConfigs);
    }
  }

  if (numConfigs == 0 || !cfg) {
    GLIDE_LOG(CRITICAL, "GLES",
              "eglChooseConfig found no suitable OpenGL ES 3.x config for mode="
                  << NativeSurfaceHost::ModeToString(mode) << ".");
    return false;
  }

  EGLint chosenConfigId = 0;
  EGLint chosenVisualId = 0;
  EGLint chosenR = 0, chosenG = 0, chosenB = 0, chosenA = 0;
  eglGetConfigAttrib(eglDpy, cfg, EGL_CONFIG_ID, &chosenConfigId);
  eglGetConfigAttrib(eglDpy, cfg, EGL_NATIVE_VISUAL_ID, &chosenVisualId);
  eglGetConfigAttrib(eglDpy, cfg, EGL_RED_SIZE, &chosenR);
  eglGetConfigAttrib(eglDpy, cfg, EGL_GREEN_SIZE, &chosenG);
  eglGetConfigAttrib(eglDpy, cfg, EGL_BLUE_SIZE, &chosenB);
  eglGetConfigAttrib(eglDpy, cfg, EGL_ALPHA_SIZE, &chosenA);

  // Create OpenGL ES 3.2 context (with graceful ES 3.0 fallback).
  const EGLint ctxAttribs32[] = {
      EGL_CONTEXT_MAJOR_VERSION, 3,
      EGL_CONTEXT_MINOR_VERSION, 2,
      EGL_NONE,
  };
  EGLContext eglCtx = eglCreateContext(eglDpy, cfg, EGL_NO_CONTEXT, ctxAttribs32);
  if (eglCtx == EGL_NO_CONTEXT) {
    const EGLint ctxAttribs30[] = {
        EGL_CONTEXT_MAJOR_VERSION, 3,
        EGL_CONTEXT_MINOR_VERSION, 0,
        EGL_NONE,
    };
    eglCtx = eglCreateContext(eglDpy, cfg, EGL_NO_CONTEXT, ctxAttribs30);
  }
  if (eglCtx == EGL_NO_CONTEXT) {
    GLIDE_LOG(CRITICAL, "GLES",
              "eglCreateContext failed (err=0x" << std::hex << eglGetError()
                                                << std::dec << ").");
    return false;
  }
  m_eglContext = eglCtx;

  // Create the EGLSurface for this mode (or surfaceless for Headless).
  EGLSurface eglSurf = EGL_NO_SURFACE;
  if (mode == NativeSurfaceHost::Mode::Headless) {
    if (!eglMakeCurrent(eglDpy, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCtx)) {
      // Driver lacks surfaceless context -> create a minimal 1x1 Pbuffer.
      const EGLint pbufSize[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
      eglSurf = eglCreatePbufferSurface(eglDpy, cfg, pbufSize);
      if (eglSurf == EGL_NO_SURFACE ||
          !eglMakeCurrent(eglDpy, eglSurf, eglSurf, eglCtx)) {
        GLIDE_LOG(CRITICAL, "GLES",
                  "Headless EGL makeCurrent failed (err=0x"
                      << std::hex << eglGetError() << std::dec << ").");
        if (eglSurf != EGL_NO_SURFACE) {
          eglDestroySurface(eglDpy, eglSurf);
        }
        return false;
      }
      m_eglSurface = eglSurf;
    }
  }
#if defined(HAVE_X11)
  else if (mode == NativeSurfaceHost::Mode::X11Child) {
    // If the parent host window uses an X11 visual that has no matching
    // OpenGL ES 3.x EGLConfig (e.g., DirectColor or GLX-chosen visual),
    // recreate our click-through X11Child with the chosen EGLConfig's exact
    // EGL_NATIVE_VISUAL_ID so strict real-GPU drivers never reject it with
    // EGL_BAD_CONFIG (0x3005).
    if (chosenVisualId != 0 && chosenVisualId != nativeVisualId) {
      if (m_surfaceHost.RecreateX11ChildForVisual(
              static_cast<unsigned long>(chosenVisualId))) {
        nativeVisualId = chosenVisualId;
      }
    }
    Window x11Win = static_cast<Window>(m_surfaceHost.GetX11Window());
    eglSurf = eglCreatePlatformWindowSurface(eglDpy, cfg, &x11Win, nullptr);
    const EGLint platformErr = (eglSurf == EGL_NO_SURFACE) ? eglGetError() : EGL_SUCCESS;
    if (eglSurf == EGL_NO_SURFACE) {
      eglSurf = eglCreateWindowSurface(
          eglDpy, cfg,
          reinterpret_cast<EGLNativeWindowType>(
              static_cast<uintptr_t>(x11Win)),
          nullptr);
    }
    if (eglSurf == EGL_NO_SURFACE) {
      GLIDE_LOG(CRITICAL, "GLES",
                "eglCreatePlatformWindowSurface(X11Child) failed (platformErr=0x"
                    << std::hex << platformErr << ", legacyErr=0x"
                    << eglGetError() << ", configId=" << std::dec
                    << chosenConfigId << ", cfgVisual=0x" << std::hex
                    << chosenVisualId << ", targetVisual=0x" << nativeVisualId
                    << std::dec << ", rgba=" << chosenR << "/" << chosenG
                    << "/" << chosenB << "/" << chosenA << ").");
      return false;
    }
    m_eglSurface = eglSurf;
    if (!eglMakeCurrent(eglDpy, eglSurf, eglSurf, eglCtx)) {
      GLIDE_LOG(CRITICAL, "GLES",
                "eglMakeCurrent(X11Child) failed (err=0x"
                    << std::hex << eglGetError() << std::dec << ").");
      return false;
    }
    eglSwapInterval(eglDpy, m_config.vsync ? 1 : 0);
  }
#endif
#if defined(HAVE_WAYLAND) && defined(HAVE_WAYLAND_EGL)
  else if (mode == NativeSurfaceHost::Mode::WaylandSubsurface) {
    uint32_t pixW = m_headlessWidth;
    uint32_t pixH = m_headlessHeight;
    m_surfaceHost.GetDrawableSize(pixW, pixH);
    pixW = std::max<uint32_t>(1, pixW);
    pixH = std::max<uint32_t>(1, pixH);

    auto* wlSurf = static_cast<wl_surface*>(m_surfaceHost.GetWaylandSurface());
    wl_egl_window* wlEglWin =
        wl_egl_window_create(wlSurf, static_cast<int>(pixW),
                             static_cast<int>(pixH));
    if (!wlEglWin) {
      GLIDE_LOG(CRITICAL, "GLES", "wl_egl_window_create failed.");
      return false;
    }
    m_wlEglWindow = wlEglWin;

    eglSurf = eglCreatePlatformWindowSurface(eglDpy, cfg, wlEglWin, nullptr);
    if (eglSurf == EGL_NO_SURFACE) {
      eglSurf = eglCreateWindowSurface(
          eglDpy, cfg, reinterpret_cast<EGLNativeWindowType>(wlEglWin),
          nullptr);
    }
    if (eglSurf == EGL_NO_SURFACE) {
      GLIDE_LOG(CRITICAL, "GLES",
                "eglCreatePlatformWindowSurface(WaylandSubsurface) failed "
                "(err=0x"
                    << std::hex << eglGetError() << std::dec << ").");
      return false;
    }
    m_eglSurface = eglSurf;
    if (!eglMakeCurrent(eglDpy, eglSurf, eglSurf, eglCtx)) {
      GLIDE_LOG(CRITICAL, "GLES",
                "eglMakeCurrent(WaylandSubsurface) failed (err=0x"
                    << std::hex << eglGetError() << std::dec << ").");
      return false;
    }
    // Wayland compositing is always tear-free and FrameTracker paces maxFps;
    // avoid blocking on wl_surface.frame callbacks unless explicitly forced.
    const EGLint swapInterval =
        (m_config.vsync && m_config.vsyncStrictFifo) ? 1 : 0;
    eglSwapInterval(eglDpy, swapInterval);
  }
#endif

  GLIDE_LOG(INFO, "GLES",
            "Created Direct EGL " << major << "." << minor
                                  << " OpenGL ES context (mode="
                                  << NativeSurfaceHost::ModeToString(mode)
                                  << ", configId=" << chosenConfigId
                                  << ", visual=0x" << std::hex << chosenVisualId
                                  << "/0x" << nativeVisualId << std::dec
                                  << ", rgba=" << chosenR << "/" << chosenG
                                  << "/" << chosenB << "/" << chosenA
                                  << ", ownedDisplay="
                                  << (m_eglDisplayOwned ? "yes" : "no")
                                  << ").");
  return true;
#else
  GLIDE_LOG(CRITICAL, "GLES",
            "Direct EGL support not compiled in (HAVE_EGL=OFF).");
  return false;
#endif
}

bool OpenGLESBackend::CreateStandaloneSdlGlContext() {
#if !defined(_WIN32)
  SDL_Window* win = m_surfaceHost.GetSDLWindow();
  if (!win) {
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateStandaloneSdlGlContext: missing SDL_Window.");
    return false;
  }

  SDL_GLContext ctx = SDL_GL_CreateContext(win);
  if (!ctx) {
    GLIDE_LOG(CRITICAL, "GLES",
              "SDL_GL_CreateContext failed: " << SDL_GetError());
    return false;
  }
  m_sdlGlContext = ctx;
  m_useDirectEgl = false;

  if (SDL_GL_MakeCurrent(win, ctx) < 0) {
    GLIDE_LOG(CRITICAL, "GLES",
              "SDL_GL_MakeCurrent failed: " << SDL_GetError());
    return false;
  }

  const bool isWayland = m_surfaceHost.IsWaylandSurface();
  const int swapInterval =
      (m_config.vsync && (!isWayland || m_config.vsyncStrictFifo)) ? 1 : 0;
  SDL_GL_SetSwapInterval(swapInterval);
  return true;
#else
  return false;
#endif
}

bool OpenGLESBackend::CreateWin32WglContext() {
#if defined(_WIN32)
  if (!Win32Gl::LoadBaseFunctions()) {
    return false;
  }
  const auto mode = m_surfaceHost.GetMode();
  HWND targetHwnd = nullptr;
  if (mode == NativeSurfaceHost::Mode::Headless) {
    // WGL requires a valid window DC even for offscreen FBO-only rendering.
    targetHwnd = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 1, 1,
                                 nullptr, nullptr, GetModuleHandleA(nullptr),
                                 nullptr);
    if (!targetHwnd) {
      GLIDE_LOG(CRITICAL, "GLES",
                "CreateWin32WglContext: failed to create hidden dummy HWND "
                "(err=" << GetLastError() << ").");
      return false;
    }
    m_wglDummyHwnd = static_cast<void*>(targetHwnd);
  } else {
    targetHwnd = static_cast<HWND>(m_surfaceHost.GetWin32Hwnd());
    if (!targetHwnd) {
      GLIDE_LOG(CRITICAL, "GLES",
                "CreateWin32WglContext: NativeSurfaceHost missing HWND.");
      return false;
    }
  }

  HDC hdc = GetDC(targetHwnd);
  if (!hdc) {
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateWin32WglContext: GetDC failed (err=" << GetLastError()
                                                          << ").");
    return false;
  }
  m_wglHdc = static_cast<void*>(hdc);
  m_wglTargetHwnd = static_cast<void*>(targetHwnd);

  PIXELFORMATDESCRIPTOR pfd{};
  pfd.nSize = sizeof(pfd);
  pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 32;
  pfd.cAlphaBits = 8;
  pfd.cDepthBits = 24;
  pfd.cStencilBits = 8;
  pfd.iLayerType = PFD_MAIN_PLANE;

  // Win32 allows SetPixelFormat only once per HWND; when re-attaching to the
  // same host HWND (e.g. resolution change), reuse its OpenGL pixel format if
  // already configured.
  int existingFormat = ::GetPixelFormat(hdc);
  bool needSetPixelFormat = true;
  if (existingFormat != 0) {
    PIXELFORMATDESCRIPTOR existingPfd{};
    existingPfd.nSize = sizeof(existingPfd);
    if (::DescribePixelFormat(hdc, existingFormat, sizeof(existingPfd),
                              &existingPfd) != 0 &&
        (existingPfd.dwFlags & (PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL)) ==
            (PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL)) {
      needSetPixelFormat = false;
    }
  }
  if (needSetPixelFormat) {
    int pixelFormat = ::ChoosePixelFormat(hdc, &pfd);
    if (pixelFormat == 0 || !::SetPixelFormat(hdc, pixelFormat, &pfd)) {
      GLIDE_LOG(CRITICAL, "GLES",
                "CreateWin32WglContext: ChoosePixelFormat/SetPixelFormat failed "
                "(err=" << GetLastError() << ").");
      return false;
    }
  }

  HGLRC tempCtx = wglCreateContext(hdc);
  if (!tempCtx) {
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateWin32WglContext: wglCreateContext failed (err="
                  << GetLastError() << ").");
    return false;
  }
  if (!wglMakeCurrent(hdc, tempCtx)) {
    wglDeleteContext(tempCtx);
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateWin32WglContext: wglMakeCurrent(temp) failed (err="
                  << GetLastError() << ").");
    return false;
  }

  // Upgrade to an OpenGL 3.3 Core Profile context when supported.
  HGLRC finalCtx = tempCtx;
  auto createCtxAttribs = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
      reinterpret_cast<void*>(wglGetProcAddress("wglCreateContextAttribsARB")));
  if (createCtxAttribs) {
    const int attribs[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
        WGL_CONTEXT_MINOR_VERSION_ARB, 3,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0};
    HGLRC coreCtx = createCtxAttribs(hdc, nullptr, attribs);
    if (coreCtx) {
      wglMakeCurrent(nullptr, nullptr);
      wglDeleteContext(tempCtx);
      if (!wglMakeCurrent(hdc, coreCtx)) {
        wglDeleteContext(coreCtx);
        GLIDE_LOG(CRITICAL, "GLES",
                  "CreateWin32WglContext: wglMakeCurrent(3.3 Core) failed.");
        return false;
      }
      finalCtx = coreCtx;
    }
  }

  m_wglContext = static_cast<void*>(finalCtx);
  m_useWgl = true;
  m_useDirectEgl = false;

  if (!Win32Gl::LoadCoreFunctions()) {
    GLIDE_LOG(CRITICAL, "GLES",
              "CreateWin32WglContext: required OpenGL 3.3 functions missing.");
    return false;
  }

  // Enable shader-controlled gl_PointSize on Desktop OpenGL.
  glEnable(GL_PROGRAM_POINT_SIZE);

  auto swapIntervalExt = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
      reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
  if (swapIntervalExt) {
    swapIntervalExt(m_config.vsync ? 1 : 0);
  }

  m_surfaceHost.RefreshWin32SurfaceFingerprint();
  GLIDE_LOG(INFO, "GLES",
            "Created Win32 WGL OpenGL 3.3 Core context (mode="
                << NativeSurfaceHost::ModeToString(mode) << ").");
  return true;
#else
  return false;
#endif
}

// Context Creation & Shaders Compiler Helpers
bool OpenGLESBackend::CreateGLContext(void* nativeWindowHandle, uint32_t width,
                                      uint32_t height, bool windowed) {
  SaveCurrentHostEglContext();

  const bool isStandaloneRequest =
      (nativeWindowHandle == nullptr && !m_config.forceNoWindow);

#if !defined(_WIN32)
  // Configure SDL OpenGL ES 3.2 attributes ONLY when creating our own
  // StandaloneSDL2 demo window (never touch host SDL GL state for DOSBox).
  if (isStandaloneRequest) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    // Keep the presentation window 1x: MSAA is rendered to offscreen FBOs and
    // resolved to m_fboTextures before presentation.
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
  }
  const uint32_t extraFlags = isStandaloneRequest ? SDL_WINDOW_OPENGL : 0;
#else
  (void)isStandaloneRequest;
  const uint32_t extraFlags = 0u;
#endif
  if (!m_surfaceHost.Attach(
          nativeWindowHandle, width, height, windowed, m_config.forceNoWindow,
          "3dfx glide-ng Presentation Console (OpenGL)", extraFlags,
          m_config.windowScale, m_config.fullscreen,
          /*isolateWin32GpuSurface=*/m_config.win32Overlay,
          /*restoreWin32DisplayMode=*/m_config.win32RestoreDisplayMode)) {
    GLIDE_LOG(CRITICAL, "GLES",
              "NativeSurfaceHost::Attach failed for OpenGLESBackend.");
    RestoreHostContextIfSaved();
    return false;
  }

  const auto mode = m_surfaceHost.GetMode();
  bool ctxOk = false;
#if defined(_WIN32)
  (void)mode;
  ctxOk = CreateWin32WglContext();
#else
  if (mode == NativeSurfaceHost::Mode::StandaloneSDL2) {
    ctxOk = CreateStandaloneSdlGlContext();
  } else {
    ctxOk = CreateDirectEglContext();
  }
#endif

  if (!ctxOk) {
    DestroyGLContext();
    return false;
  }

  // Output dynamic startup adapter info (Pixel Format + nSamples printed in
  // AttachWindow once offscreen MSAA FBOs are finalized).
  const char* glVendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
  const char* glRenderer =
      reinterpret_cast<const char*>(glGetString(GL_RENDERER));
  const char* glVersion =
      reinterpret_cast<const char*>(glGetString(GL_VERSION));

  std::string gpuRejectReason;
  if (!ValidateGlesRendererForGpuPreference(
          glRenderer, glVendor, m_config.gpuPreference, m_config.gpuNameMatch,
          gpuRejectReason)) {
    GLIDE_LOG(WARN, "GLES", gpuRejectReason);
    DestroyGLContext();
    return false;
  }

  std::cout << "Info: InitialiseOpenGLWindow(wnd=" << nativeWindowHandle
            << ", res=" << width << "x" << height << ")\r\n";
  std::cout << "Info: Host OpenGL Adapter: "
            << (glVendor ? glVendor : "Unknown") << " - "
            << (glRenderer ? glRenderer : "Unknown") << " (GL Ver "
            << (glVersion ? glVersion : "Unknown") << ")\r\n"
            << std::flush;

  // Setup full-screen quad presentation shaders
  auto compileShader = [](GLenum type, const char* src) -> GLuint {
    const std::string adapted = AdaptGlslSourceForPlatform(src);
    const char* adaptedPtr = adapted.c_str();
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &adaptedPtr, nullptr);
    glCompileShader(s);
    GLint status = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &status);
    if (!status) {
      char log[512];
      glGetShaderInfoLog(s, 512, nullptr, log);
      GLIDE_LOG(CRITICAL, "GLES", "Shader compilation failure: " << log);
    }
    return s;
  };

  GLuint vs = compileShader(GL_VERTEX_SHADER, vsSource);
  GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSource);

  m_glProgram = glCreateProgram();
  glAttachShader(m_glProgram, vs);
  glAttachShader(m_glProgram, fs);
  glLinkProgram(m_glProgram);

  glDeleteShader(vs);
  glDeleteShader(fs);

  GLint linkStatus = 0;
  glGetProgramiv(m_glProgram, GL_LINK_STATUS, &linkStatus);
  if (!linkStatus) {
    char log[512];
    glGetProgramInfoLog(m_glProgram, 512, nullptr, log);
    GLIDE_LOG(CRITICAL, "GLES", "Program linking failure: " << log);
    DestroyGLContext();
    return false;
  }

  // Explicitly bind the presentation shader's texture uniform to texture unit 0
  GLint uTexLoc = glGetUniformLocation(m_glProgram, "uTex");
  if (uTexLoc != -1) {
    glUseProgram(m_glProgram);
    glUniform1i(uTexLoc, 0);
    glUseProgram(0);
  }

  // Explicitly bind the presentation shader's Gamma LUT sampler to texture unit
  // 1
  GLint uGammaLutLoc = glGetUniformLocation(m_glProgram, "uGammaLut");
  if (uGammaLutLoc != -1) {
    glUseProgram(m_glProgram);
    glUniform1i(uGammaLutLoc, 1);
    glUseProgram(0);
  }

  m_uUseGammaLutLoc = glGetUniformLocation(m_glProgram, "uUseGammaLut");
  m_uPreserveAlphaLoc = glGetUniformLocation(m_glProgram, "uPreserveAlpha");
  m_uDiscardZeroAlphaLoc =
      glGetUniformLocation(m_glProgram, "uDiscardZeroAlpha");
  m_uFlipYLoc = glGetUniformLocation(m_glProgram, "uFlipY");

  // Fullscreen triangle-strip quad sampling the bottom-up offscreen FBO texture
  // (no Y-flip: NDC +1 maps to V=1.0, NDC -1 maps to V=0.0).
  const float quadVertices[] = {
      -1.0f, 1.0f,  0.0f, 1.0f,  // Top-Left
      -1.0f, -1.0f, 0.0f, 0.0f,  // Bottom-Left
      1.0f,  1.0f,  1.0f, 1.0f,  // Top-Right
      1.0f,  -1.0f, 1.0f, 0.0f,  // Bottom-Right
  };

  glGenVertexArrays(1, &m_glVAO);
  glGenBuffers(1, &m_glVBO);

  glBindVertexArray(m_glVAO);
  glBindBuffer(GL_ARRAY_BUFFER, m_glVBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices,
               GL_STATIC_DRAW);

  glEnableVertexAttribArray(0);  // Pos
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                        reinterpret_cast<void*>(0));

  glEnableVertexAttribArray(1);  // Tex
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                        reinterpret_cast<void*>(2 * sizeof(float)));
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  // Create the 256x1 Gamma LUT texture
  glGenTextures(1, &m_glGammaLutTex);
  glBindTexture(GL_TEXTURE_2D, m_glGammaLutTex);
  uint8_t identityLut[256 * 3];
  for (int i = 0; i < 256; ++i) {
    identityLut[i * 3 + 0] = static_cast<uint8_t>(i);
    identityLut[i * 3 + 1] = static_cast<uint8_t>(i);
    identityLut[i * 3 + 2] = static_cast<uint8_t>(i);
  }
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 256, 1, 0, GL_RGB, GL_UNSIGNED_BYTE,
               identityLut);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);
  m_gammaLutDirty = m_useGammaLut;

  // Create the offscreen FBO GPU rendering textures (Double-Buffered)
  const GLint presentFilter =
      (m_config.presentationFilter == 1) ? GL_LINEAR : GL_NEAREST;
  glGenTextures(2, m_fboTextures);
  for (int i = 0; i < 2; ++i) {
    glBindTexture(GL_TEXTURE_2D, m_fboTextures[i]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, presentFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, presentFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }

  glBindTexture(GL_TEXTURE_2D, 0);

  return true;
}

void OpenGLESBackend::DestroyGLContext() {
  const bool hostWaylandAlive = m_surfaceHost.IsHostWaylandDisplayAlive();
  const bool x11ParentAlive = m_surfaceHost.ProbeX11ParentAlive();
  const bool hostDisplayAlive = hostWaylandAlive && x11ParentAlive;

  // 1. Delete all GL objects while our context is still current (skip when
  // the host already disconnected our borrowed Wayland wl_display*).
  if (hostWaylandAlive && EnsureContextCurrent()) {
    ClearAllGlesTextures_Locked(/*deleteGlObjects=*/true);

    for (uint32_t i = 0; i < 2u; ++i) {
      if (m_headlessFrameFences[i] != nullptr) {
        glDeleteSync(static_cast<GLsync>(m_headlessFrameFences[i]));
        m_headlessFrameFences[i] = nullptr;
      }
    }
    m_headlessFenceSlot = 0u;

    DestroyGlesSamplerCache_Locked(/*deleteGlObjects=*/true);
    if (m_glGammaLutTex) {
      glDeleteTextures(1, &m_glGammaLutTex);
      m_glGammaLutTex = 0;
    }
    if (m_glHudTex) {
      glDeleteTextures(1, &m_glHudTex);
      m_glHudTex = 0;
    }
    m_hudUploadedRev = 0;
    if (m_glLfbOverlayTex) {
      glDeleteTextures(1, &m_glLfbOverlayTex);
      m_glLfbOverlayTex = 0;
    }
    m_glLfbOverlayWidth = 0;
    m_glLfbOverlayHeight = 0;
    if (m_fboTextures[0]) {
      glDeleteTextures(2, m_fboTextures);
      m_fboTextures[0] = m_fboTextures[1] = 0;
    }
    if (m_glVBO) {
      glDeleteBuffers(1, &m_glVBO);
      m_glVBO = 0;
    }
    if (m_glVAO) {
      glDeleteVertexArrays(1, &m_glVAO);
      m_glVAO = 0;
    }
    if (m_glProgram) {
      glDeleteProgram(m_glProgram);
      m_glProgram = 0;
    }
    if (m_glCrtSampler) {
      glDeleteSamplers(1, &m_glCrtSampler);
      m_glCrtSampler = 0;
    }
    if (m_glCrtProgram) {
      glDeleteProgram(m_glCrtProgram);
      m_glCrtProgram = 0;
    }
    m_glCrtCompileFailed = false;
    m_uUseGammaLutLoc = -1;
    m_uPreserveAlphaLoc = -1;
    m_uDiscardZeroAlphaLoc = -1;
    m_uFlipYLoc = -1;
    m_uCrtFlipYLoc = -1;
    m_uCrtDimsLoc = -1;
    m_uCrtBeamLoc = -1;
    m_uCrtMaskGammaLoc = -1;
    m_uCrtFlagsLoc = -1;
    if (m_glLfbDepthProgram) {
      glDeleteProgram(m_glLfbDepthProgram);
      m_glLfbDepthProgram = 0;
    }
    if (m_glDepthReadProgram) {
      glDeleteProgram(m_glDepthReadProgram);
      m_glDepthReadProgram = 0;
    }
    if (m_depthReadFbo) {
      glDeleteFramebuffers(1, &m_depthReadFbo);
      m_depthReadFbo = 0;
    }
    if (m_depthReadTex) {
      glDeleteTextures(1, &m_depthReadTex);
      m_depthReadTex = 0;
    }
    m_depthReadWidth = 0;
    m_depthReadHeight = 0;
    m_lfbReadCacheValid[0] = false;
    m_lfbReadCacheValid[1] = false;
    m_auxDepthShadowValid = false;
    m_msaaDepthDirty = false;
    m_auxDepthShadow16.clear();
    m_auxDepthScratch.clear();
    m_auxDepthFloatScratch.clear();
    if (m_sharedDepthRenderbuffer) {
      glDeleteRenderbuffers(1, &m_sharedDepthRenderbuffer);
      m_sharedDepthRenderbuffer = 0;
    }
    if (m_sharedDepthTexture) {
      glDeleteTextures(1, &m_sharedDepthTexture);
      m_sharedDepthTexture = 0;
    }
    if (m_headlessFBOs[0]) {
      glDeleteFramebuffers(2, m_headlessFBOs);
      m_headlessFBOs[0] = m_headlessFBOs[1] = 0;
    }
    if (m_msaaDepthRBO) {
      glDeleteRenderbuffers(1, &m_msaaDepthRBO);
      m_msaaDepthRBO = 0;
    }
    if (m_msaaColorRBOs[0]) {
      glDeleteRenderbuffers(2, m_msaaColorRBOs);
      m_msaaColorRBOs[0] = m_msaaColorRBOs[1] = 0;
    }
    if (m_msaaFBOs[0]) {
      glDeleteFramebuffers(2, m_msaaFBOs);
      m_msaaFBOs[0] = m_msaaFBOs[1] = 0;
    }
    if (m_rttSaveFbo) {
      glDeleteFramebuffers(1, &m_rttSaveFbo);
      m_rttSaveFbo = 0;
    }
    if (m_rttSaveTexture) {
      glDeleteTextures(1, &m_rttSaveTexture);
      m_rttSaveTexture = 0;
    }
    if (m_rttCommitFbo) {
      glDeleteFramebuffers(1, &m_rttCommitFbo);
      m_rttCommitFbo = 0;
    }
    m_rttSaveWidth = 0;
    m_rttSaveHeight = 0;
    for (uint32_t i = 0; i < kGeomVboRegions; ++i) {
      if (m_geomVboRegionFences[i] != nullptr) {
        glDeleteSync(static_cast<GLsync>(m_geomVboRegionFences[i]));
        m_geomVboRegionFences[i] = nullptr;
      }
    }
    if (m_geomVBO) {
      if (m_geomVBOMappedPtr != nullptr) {
        glBindBuffer(GL_ARRAY_BUFFER, m_geomVBO);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        m_geomVBOMappedPtr = nullptr;
      }
      glDeleteBuffers(1, &m_geomVBO);
      m_geomVBO = 0;
    }
    if (m_geomVAO) {
      glDeleteVertexArrays(1, &m_geomVAO);
      m_geomVAO = 0;
    }
    for (uint32_t i = 0; i < kGeomProgCount; ++i) {
      if (m_geomPrograms[i]) {
        glDeleteProgram(m_geomPrograms[i]);
        m_geomPrograms[i] = 0;
      }
      m_geomUniforms[i] = {};
      m_glesProgDirtyMask[i] = kGlesDirtyAll;
      m_cachedUniforms[i].Reset();
    }
  } else {
    ClearAllGlesTextures_Locked(/*deleteGlObjects=*/false);
    m_headlessFrameFences[0] = nullptr;
    m_headlessFrameFences[1] = nullptr;
    m_headlessFenceSlot = 0u;
    DestroyGlesSamplerCache_Locked(/*deleteGlObjects=*/false);
    m_glGammaLutTex = 0;
    m_glHudTex = 0;
    m_hudUploadedRev = 0;
    m_glLfbOverlayTex = 0;
    m_glLfbOverlayWidth = 0;
    m_glLfbOverlayHeight = 0;
    m_fboTextures[0] = m_fboTextures[1] = 0;
    m_glVBO = 0;
    m_glVAO = 0;
    m_glProgram = 0;
    m_glCrtProgram = 0;
    m_glCrtSampler = 0;
    m_glCrtCompileFailed = false;
    m_uUseGammaLutLoc = -1;
    m_uPreserveAlphaLoc = -1;
    m_uDiscardZeroAlphaLoc = -1;
    m_uFlipYLoc = -1;
    m_uCrtFlipYLoc = -1;
    m_uCrtDimsLoc = -1;
    m_uCrtBeamLoc = -1;
    m_uCrtMaskGammaLoc = -1;
    m_uCrtFlagsLoc = -1;
    m_sharedDepthRenderbuffer = 0;
    m_sharedDepthTexture = 0;
    m_depthReadFbo = 0;
    m_depthReadTex = 0;
    m_depthReadWidth = 0;
    m_depthReadHeight = 0;
    m_glDepthReadProgram = 0;
    m_msaaDepthDirty = false;
    m_headlessFBOs[0] = m_headlessFBOs[1] = 0;
    m_msaaDepthRBO = 0;
    m_msaaColorRBOs[0] = m_msaaColorRBOs[1] = 0;
    m_msaaFBOs[0] = m_msaaFBOs[1] = 0;
    m_rttSaveFbo = 0;
    m_rttSaveTexture = 0;
    m_rttCommitFbo = 0;
    m_rttSaveWidth = 0;
    m_rttSaveHeight = 0;
    m_geomVBO = 0;
    m_geomVAO = 0;
    for (uint32_t i = 0; i < kGeomProgCount; ++i) {
      m_geomPrograms[i] = 0;
      m_geomUniforms[i] = {};
      m_glesProgDirtyMask[i] = kGlesDirtyAll;
      m_cachedUniforms[i].Reset();
    }
  }
  m_msaaColorDirty[0] = m_msaaColorDirty[1] = false;
  m_singleSampleColorDirty[0] = m_singleSampleColorDirty[1] = false;
  m_supportsSampleMask = false;
  m_supportsS3tc = false;
  m_pfnBufferStorage = nullptr;
  m_geomVBOMappedPtr = nullptr;
  m_geomVBORegion = 0u;
  m_geomVBOOffset = 0u;
  m_geomVBORegionSize = 0u;
  m_geomVBORegionEnd = 0u;
  for (uint32_t i = 0; i < kGeomVboRegions; ++i) {
    m_geomVboRegionFences[i] = nullptr;
  }
  m_contextBoundValid = false;

  // 2. Strict WGL / EGL / SDL teardown order BEFORE NativeSurfaceHost::Detach()
  if (m_useWgl) {
#if defined(_WIN32)
    if (m_wglContext) {
      wglMakeCurrent(nullptr, nullptr);
      wglDeleteContext(static_cast<HGLRC>(m_wglContext));
    }
    if (m_wglHdc && m_wglTargetHwnd) {
      ReleaseDC(static_cast<HWND>(m_wglTargetHwnd), static_cast<HDC>(m_wglHdc));
    }
    if (m_wglDummyHwnd) {
      DestroyWindow(static_cast<HWND>(m_wglDummyHwnd));
    }
#endif
  } else if (m_useDirectEgl) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
    if (hostWaylandAlive) {
      EGLDisplay dpy = static_cast<EGLDisplay>(m_eglDisplay);
      if (dpy != EGL_NO_DISPLAY) {
        eglBindAPI(EGL_OPENGL_ES_API);
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (m_eglContext) {
          eglDestroyContext(dpy, static_cast<EGLContext>(m_eglContext));
        }
        if (m_eglSurface) {
          eglDestroySurface(dpy, static_cast<EGLSurface>(m_eglSurface));
        }
      }
#if defined(HAVE_WAYLAND_EGL)
      if (m_wlEglWindow) {
        wl_egl_window_destroy(static_cast<wl_egl_window*>(m_wlEglWindow));
      }
#endif
      if (dpy != EGL_NO_DISPLAY && m_eglDisplayOwned) {
        eglTerminate(dpy);
      }
    } else {
      GLIDE_LOG(WARN, "GLES",
                "Host Wayland display disconnected prior to EGL teardown; "
                "skipping borrowed EGLDisplay cleanup to avoid UAF.");
    }
#endif
  }
#if !defined(_WIN32)
  else if (m_sdlGlContext) {
    SDL_GL_MakeCurrent(nullptr, nullptr);
    SDL_GL_DeleteContext(reinterpret_cast<SDL_GLContext>(m_sdlGlContext));
  }
#endif

  m_eglDisplay = nullptr;
  m_eglContext = nullptr;
  m_eglSurface = nullptr;
  m_wlEglWindow = nullptr;
  m_useDirectEgl = false;
  m_eglDisplayOwned = false;
  m_sdlGlContext = nullptr;
  m_wglHdc = nullptr;
  m_wglContext = nullptr;
  m_wglDummyHwnd = nullptr;
  m_wglTargetHwnd = nullptr;
  m_useWgl = false;

  // 3. Detach native child surface / standalone SDL window LAST.
  m_surfaceHost.Detach();

  // 4. Restore any saved foreign host EGL/GLX context only if the host window
  // and display connection are still alive (with X11 error trapping so a
  // racing parent-window teardown never triggers a fatal GLXBadDrawable).
  RestoreHostContextIfSaved(/*hostParentAlive=*/hostDisplayAlive,
                            /*syncGlxErrors=*/true);
}


}  // namespace GlideWrapper
