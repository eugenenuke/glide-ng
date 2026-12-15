#include "OpenGLESBackend.h"
#include "OpenGLESInternal.h"

#if !defined(_WIN32)
#include <SDL2/SDL.h>
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
#if defined(HAVE_WAYLAND_EGL)
#include <wayland-egl.h>
#endif
#include <EGL/egl.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

#include "core/CrtPresets.h"
#include "core/Logger.h"
#include "core/Telemetry.h"

namespace GlideWrapper {

void OpenGLESBackend::UploadGammaLutIfDirty_Locked() {
  if (!m_gammaLutDirty || m_glGammaLutTex == 0) return;
  uint8_t lutData[256 * 3];
  for (int i = 0; i < 256; ++i) {
    lutData[i * 3 + 0] = m_lutR[i];
    lutData[i * 3 + 1] = m_lutG[i];
    lutData[i * 3 + 2] = m_lutB[i];
  }
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_glGammaLutTex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGB, GL_UNSIGNED_BYTE,
                  lutData);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glBindTexture(GL_TEXTURE_2D, 0);
  m_cachedActiveTexUnit = 0;
  m_cachedBoundTex[0] = 0;
  m_gammaLutDirty = false;
  checkGLError("UploadGammaLutIfDirty glTexSubImage2D");
}


void OpenGLESBackend::PresentToWindowSurface(uint32_t hostW, uint32_t hostH) {
  if (hostW == 0 || hostH == 0) return;

  GLIDE_PROFILE_SCOPE("GLES::SwapBuffers_PresentQuad");

  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  // Neutralize guest rasterizer state for clean presentation blit.
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  if (m_supportsSampleMask) {
    glDisable(GL_SAMPLE_MASK);
  }
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_FALSE);

  // Clear full host surface to opaque black for letterbox/pillarbox bars.
  glViewport(0, 0, static_cast<GLsizei>(hostW), static_cast<GLsizei>(hostH));
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  // Compute aspect-ratio-preserving destination rect inside host surface.
  const PresentRect dst = NativeSurfaceHost::ComputePresentRect(
      m_headlessWidth, m_headlessHeight, hostW, hostH,
      /*preserveAspect=*/true);
  const int32_t glY =
      static_cast<int32_t>(hostH) - dst.y - static_cast<int32_t>(dst.height);
  glViewport(dst.x, glY, static_cast<GLsizei>(dst.width),
             static_cast<GLsizei>(dst.height));

  // Unbind guest TMU sampler objects so the presentation & Gamma LUT textures
  // use their own texture parameters.
  glBindSampler(0, 0);
  glBindSampler(1, 0);

  UploadGammaLutIfDirty_Locked();

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, m_fboTextures[0]);

  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, m_glGammaLutTex);

  glBindVertexArray(m_glVAO);

  CrtShaderParams crtParams{};
  const bool useCrt =
      ResolveCrtUniforms(m_config.crtShader, m_headlessWidth, m_headlessHeight,
                         dst.width, dst.height, crtParams) &&
      EnsureCrtProgram_Locked();

  if (useCrt) {
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, m_glCrtSampler);
    glUseProgram(m_glCrtProgram);
    if (m_uCrtFlipYLoc != -1) {
      glUniform1i(m_uCrtFlipYLoc, 1);
    }
    if (m_uCrtDimsLoc != -1) {
      glUniform4f(m_uCrtDimsLoc, static_cast<float>(m_headlessWidth),
                  static_cast<float>(m_headlessHeight),
                  static_cast<float>(dst.x), static_cast<float>(glY));
    }
    if (m_uCrtBeamLoc != -1) {
      glUniform4f(m_uCrtBeamLoc, crtParams.scanlinesStrength,
                  crtParams.beamMinWidth, crtParams.beamMaxWidth,
                  crtParams.colorBoost);
    }
    if (m_uCrtMaskGammaLoc != -1) {
      glUniform4f(m_uCrtMaskGammaLoc, crtParams.phosphorLayout,
                  crtParams.maskIntensity, crtParams.inputGamma,
                  crtParams.outputGamma);
    }
    if (m_uCrtFlagsLoc != -1) {
      glUniform4f(m_uCrtFlagsLoc, m_useGammaLut ? 1.0f : 0.0f,
                  crtParams.antiRinging, crtParams.sharpnessHack,
                  crtParams.hfilterProfile);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindSampler(0, 0);
    glUseProgram(m_glProgram);
  } else {
    glUseProgram(m_glProgram);
    if (m_uUseGammaLutLoc != -1) {
      glUniform1i(m_uUseGammaLutLoc, m_useGammaLut ? 1 : 0);
    }
    if (m_uPreserveAlphaLoc != -1) {
      glUniform1i(m_uPreserveAlphaLoc, 0);
    }
    if (m_uDiscardZeroAlphaLoc != -1) {
      glUniform1i(m_uDiscardZeroAlphaLoc, 0);
    }
    if (m_uFlipYLoc != -1) {
      // Offscreen FBOs are stored top-down (row 0 = top); flip Y when
      // presenting onto the bottom-up OpenGL ES default window surface.
      glUniform1i(m_uFlipYLoc, 1);
    }
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }

  if (m_hudOverlay.IsEnabled()) {
    m_hudOverlay.Update(TelemetryManager::GetInstance().GetLastFrameMetrics());
    const uint8_t* hudPixels = m_hudOverlay.GetRgbaBottomUp();
    const uint32_t hudW = m_hudOverlay.GetWidth();
    const uint32_t hudH = m_hudOverlay.GetHeight();
    if (hudPixels && hudW > 0 && hudH > 0) {
      if (m_glHudTex == 0) {
        glGenTextures(1, &m_glHudTex);
      }
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, m_glHudTex);
      if (m_hudOverlay.GetRevision() != m_hudUploadedRev) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(hudW),
                     static_cast<GLsizei>(hudH), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     hudPixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_hudUploadedRev = m_hudOverlay.GetRevision();
      }
      int32_t hx = 0;
      int32_t hy = 0;
      uint32_t hw = 0;
      uint32_t hh = 0;
      m_hudOverlay.ComputePlacement(dst.x, dst.y, dst.width, dst.height,
                                    hx, hy, hw, hh);
      if (hw > 0 && hh > 0) {
        const int32_t glHudY =
            static_cast<int32_t>(hostH) - hy - static_cast<int32_t>(hh);
        glViewport(hx, glHudY, static_cast<GLsizei>(hw),
                   static_cast<GLsizei>(hh));
        if (m_uUseGammaLutLoc != -1) {
          glUniform1i(m_uUseGammaLutLoc, 0);
        }
        if (m_uPreserveAlphaLoc != -1) {
          glUniform1i(m_uPreserveAlphaLoc, 1);
        }
        if (m_uDiscardZeroAlphaLoc != -1) {
          glUniform1i(m_uDiscardZeroAlphaLoc, 0);
        }
        if (m_uFlipYLoc != -1) {
          glUniform1i(m_uFlipYLoc, 0);
        }
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO,
                            GL_ONE);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisable(GL_BLEND);
      }
    }
  }

  // Unbind internal presentation/Gamma-LUT/HUD textures so a subsequent draw
  // on an unbound or missing TMU can never sample m_glHudTex or m_fboTextures.
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0);
  glUseProgram(0);
  InvalidateGlBindingCache();

  checkGLError("PresentToWindowSurface");
}

bool OpenGLESBackend::SwapBuffers() {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached) return false;

  // Pump events ONLY in standalone mode (guaranteed no-op for embedded hosts).
  m_surfaceHost.PollEvents(/*force=*/false);
  if (m_surfaceHost.IsStandaloneMode() && m_surfaceHost.WasQuitRequested()) {
    GLIDE_LOG(INFO, "GLES",
              "Standalone window close requested; exiting cleanly.");
    DetachWindow_Locked(lock);
    lock.unlock();
    std::exit(0);
  }

  m_frontPacer.ClearPending();
  m_frontFlushTimer.Clear();

  if (!EnsureContextCurrent()) {
    return false;
  }
  m_renderThreadEstablished = true;

  // Flush any pending geometry batches first!
  FlushBatch();

  // Proactively flush any pending CPU LFB writes to the GPU FBO before
  // presenting/swapping!
  FlushLFBToGPU_Locked();

  // Resolve any pending MSAA draws into the 1x presentation/readback textures.
  ResolveMsaaToSingle_Locked(0u);
  if (m_msaaColorDirty[1]) {
    ResolveMsaaToSingle_Locked(1u);
  }

  GLIDE_PROFILE_SCOPE("GLES::SwapBuffers");

  const auto presentStart = std::chrono::steady_clock::now();
  bool hostSurfaceDead = false;
  FrontBufferPacer::SwapDecision swapDecision{};
  if (m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Headless) {
    uint32_t hostW = 0;
    uint32_t hostH = 0;
    bool resized = false;
    {
      m_contextBoundValid = false;
      lock.unlock();
      resized = m_surfaceHost.SyncBounds(hostW, hostH);
      lock.lock();
    }
    if (!m_initialized || !m_windowAttached) return false;
    const bool surfaceInvalidated = m_surfaceHost.ConsumeSurfaceInvalidated();
    hostSurfaceDead = m_surfaceHost.IsX11ParentDestroyed() ||
                      !m_surfaceHost.IsHostWaylandDisplayAlive();
    const bool canPresentWindow =
        (!hostSurfaceDead && !m_config.forceNoWindow && !m_passthruSuspended);
    const bool canUseAsyncThread = (m_useWgl || m_useDirectEgl);
    swapDecision = m_frontPacer.OnSwapBuffersDeferrable(
        presentStart, /*allowDefer=*/canPresentWindow && canUseAsyncThread);
    if (!hostSurfaceDead) {
      if (hostW == 0 || hostH == 0) {
        m_surfaceHost.GetDrawableSize(hostW, hostH);
      }

      if (surfaceInvalidated) {
        RebindWglHdc_Locked(/*rebindCurrent=*/true);
      }
      if (!EnsureContextCurrent()) {
        return false;
      }

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND_EGL)
      if (resized && m_wlEglWindow && hostW > 0 && hostH > 0) {
        wl_egl_window_resize(static_cast<wl_egl_window*>(m_wlEglWindow),
                             static_cast<int>(hostW), static_cast<int>(hostH),
                             0, 0);
      }
#else
      (void)resized;
#endif

      if (!swapDecision.deferPresent) {
        PresentToWindowSurface(hostW, hostH);

        // Swap the presentation surface.
        if (m_useWgl) {
#if defined(_WIN32)
          if (m_wglHdc) {
            if (!::SwapBuffers(static_cast<HDC>(m_wglHdc))) {
              GLIDE_LOG(WARN, "GLES",
                        "Win32 SwapBuffers failed: err=" << GetLastError());
            }
          }
#endif
        } else if (m_useDirectEgl) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
          if (m_eglDisplay && m_eglSurface) {
            if (!eglSwapBuffers(static_cast<EGLDisplay>(m_eglDisplay),
                                static_cast<EGLSurface>(m_eglSurface))) {
              GLIDE_LOG(WARN, "GLES",
                        "eglSwapBuffers failed: 0x" << std::hex << eglGetError()
                                                    << std::dec);
            }
          }
#endif
        }
#if !defined(_WIN32)
        else if (m_surfaceHost.GetSDLWindow()) {
          SDL_GL_SwapWindow(m_surfaceHost.GetSDLWindow());
        }
#endif
      }
    }
  } else {
    swapDecision = m_frontPacer.OnSwapBuffersDeferrable(presentStart,
                                                        /*allowDefer=*/false);
    // Headless mode: pipeline 2 frames in flight using a GLsync fence ring
    // (matching Vulkan's double-buffered frame fences) instead of a synchronous
    // glFinish() stall on every SwapBuffers().
    if (m_headlessFrameFences[m_headlessFenceSlot] != nullptr) {
      glDeleteSync(
          static_cast<GLsync>(m_headlessFrameFences[m_headlessFenceSlot]));
      m_headlessFrameFences[m_headlessFenceSlot] = nullptr;
    }
    GLsync curSync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
    m_headlessFrameFences[m_headlessFenceSlot] = static_cast<void*>(curSync);
    glFlush();

    const uint32_t nextSlot = (m_headlessFenceSlot + 1u) & 1u;
    if (m_headlessFrameFences[nextSlot] != nullptr) {
      constexpr GLuint64 kFenceTimeoutNs = 1000000000ULL;
      GLsync prevSync = static_cast<GLsync>(m_headlessFrameFences[nextSlot]);
      GLenum waitRes =
          glClientWaitSync(prevSync, GL_SYNC_FLUSH_COMMANDS_BIT,
                           kFenceTimeoutNs);
      while (waitRes == GL_TIMEOUT_EXPIRED) {
        waitRes = glClientWaitSync(prevSync, 0u, kFenceTimeoutNs);
      }
      glDeleteSync(prevSync);
      m_headlessFrameFences[nextSlot] = nullptr;
    }
    m_headlessFenceSlot = nextSlot;
  }

  // Swap CPU LFB staging indices for double-buffering (zero-cost when unused)
  m_lfbStaging.SwapBuffers();
  m_cpuAuxShadow.OnSwapBuffers();
  std::swap(m_lfbReadCacheValid[0], m_lfbReadCacheValid[1]);
  BumpLfbReadGen_Locked(0u);
  BumpLfbReadGen_Locked(1u);

  // Swap the GPU color targets for physical double-buffering!
  std::swap(m_headlessFBOs[0], m_headlessFBOs[1]);
  std::swap(m_fboTextures[0], m_fboTextures[1]);
  std::swap(m_msaaFBOs[0], m_msaaFBOs[1]);
  std::swap(m_msaaColorRBOs[0], m_msaaColorRBOs[1]);
  std::swap(m_msaaColorDirty[0], m_msaaColorDirty[1]);
  std::swap(m_singleSampleColorDirty[0], m_singleSampleColorDirty[1]);

  // Invalidate cached GL state BEFORE restoring frame N+1 state so
  // SyncDepthState / ApplyBlendingGLES re-apply unconditionally and warm the
  // cache for the next frame's first draw.
  InvalidateGlBindingCache();

  // Bind the new active drawing FBO and restore guest rasterizer state
  const uint32_t nextFbo = GetActiveGpuFbo();
  glBindFramebuffer(GL_FRAMEBUFFER, nextFbo);
  glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
             static_cast<GLsizei>(m_headlessHeight));
  m_cachedBoundFbo = nextFbo;
  m_cachedViewportValid = true;
  glEnable(GL_SCISSOR_TEST);
  ApplyScissorGLES_Locked();
  ApplyColorMaskGLES();
  SyncDepthState();
  SyncStencilStateGLES_Locked();
  SyncCullStateGLES_Locked();
  ApplyBlendingGLES();
  ApplySampleMaskGLES_Locked();

  // Re-verify real EGL/WGL/SDL context state once on the next frame in case a
  // host emulator (e.g. DOSBox-X output=opengl) switches contexts between frames.
  m_contextBoundValid = false;

  // Restore any foreign host EGL context so host OpenGL rendering (e.g.
  // DOSBox-X output=opengl on Wayland) runs cleanly between Glide frames.
  RestoreHostContextIfSaved(/*hostParentAlive=*/!hostSurfaceDead);
  // Release Win32 WGL context between frames so multi-threaded games that draw
  // initial loading frames on the UI thread and render gameplay frames on a
  // separate thread (e.g. Turok 2) do not hit ERROR_BUSY (170).
  ReleaseWglContextOnCurrentThread_Locked();
  if (swapDecision.deferPresent) {
    ReleaseFrontPresentContext_Locked();
    m_frontFlushTimer.ArmEarlier(swapDecision.deadline);
  }

  const auto presentUs = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - presentStart)
                             .count();
  const float maxFps = m_config.maxFps;
  if (m_surfaceHost.IsStandaloneMode()) {
    m_surfaceHost.PollEvents(/*force=*/false);
  }
  lock.unlock();

  auto& telemetry = TelemetryManager::GetInstance();
  telemetry.RecordPresentTimeUs(presentUs);
  auto& tracker = telemetry.GetFrameTracker();
  tracker.MarkFrameEnd(maxFps);
  tracker.MarkFrameStart();

  return true;
}


bool OpenGLESBackend::EnsureCrtProgram_Locked() {
  if (m_glCrtProgram != 0 && m_glCrtSampler != 0) return true;
  if (m_glCrtCompileFailed) return false;

  auto compile = [](GLenum type, const char* src) -> GLuint {
    const std::string adapted = AdaptGlslSourceForPlatform(src);
    const char* ptr = adapted.c_str();
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &ptr, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[512];
      glGetShaderInfoLog(s, sizeof(log), nullptr, log);
      GLIDE_LOG(WARN, "GLES", "CRT shader compile failed: " << log);
      glDeleteShader(s);
      return 0;
    }
    return s;
  };

  if (m_glCrtProgram == 0) {
    GLuint vs = compile(GL_VERTEX_SHADER, vsSource);
    GLuint fs = compile(GL_FRAGMENT_SHADER, crtFsSource);
    if (!vs || !fs) {
      if (vs) glDeleteShader(vs);
      if (fs) glDeleteShader(fs);
      m_glCrtCompileFailed = true;
      return false;
    }

    m_glCrtProgram = glCreateProgram();
    glAttachShader(m_glCrtProgram, vs);
    glAttachShader(m_glCrtProgram, fs);
    glLinkProgram(m_glCrtProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(m_glCrtProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
      char log[512];
      glGetProgramInfoLog(m_glCrtProgram, sizeof(log), nullptr, log);
      GLIDE_LOG(WARN, "GLES", "CRT shader program link failed: " << log);
      glDeleteProgram(m_glCrtProgram);
      m_glCrtProgram = 0;
      m_glCrtCompileFailed = true;
      return false;
    }

    glUseProgram(m_glCrtProgram);
    const GLint uTexLoc = glGetUniformLocation(m_glCrtProgram, "uTex");
    if (uTexLoc != -1) glUniform1i(uTexLoc, 0);
    const GLint uLutLoc = glGetUniformLocation(m_glCrtProgram, "uGammaLut");
    if (uLutLoc != -1) glUniform1i(uLutLoc, 1);
    glUseProgram(0);

    m_uCrtFlipYLoc = glGetUniformLocation(m_glCrtProgram, "uFlipY");
    m_uCrtDimsLoc = glGetUniformLocation(m_glCrtProgram, "uDims");
    m_uCrtBeamLoc = glGetUniformLocation(m_glCrtProgram, "uBeam");
    m_uCrtMaskGammaLoc = glGetUniformLocation(m_glCrtProgram, "uMaskGamma");
    m_uCrtFlagsLoc = glGetUniformLocation(m_glCrtProgram, "uFlags");
  }

  if (m_glCrtSampler == 0) {
    glGenSamplers(1, &m_glCrtSampler);
    glSamplerParameteri(m_glCrtSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(m_glCrtSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(m_glCrtSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_glCrtSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  return m_glCrtProgram != 0 && m_glCrtSampler != 0;
}


void OpenGLESBackend::PresentFrontBufferGLES_Locked(bool fromTimer) {
  if (m_surfaceHost.GetMode() == NativeSurfaceHost::Mode::Headless ||
      m_config.forceNoWindow || m_passthruSuspended) {
    return;
  }
  // Clear dirty state up front so internal FlushBatch() does not release the
  // GL context mid-present.
  m_frontPacer.ClearPending();
  m_frontFlushTimer.Clear();
  if (!EnsureContextCurrent()) return;
  FlushBatch();
  FlushLFBToGPU_Locked();
  ResolveMsaaToSingle_Locked(1u);
  uint32_t hostW = m_headlessWidth;
  uint32_t hostH = m_headlessHeight;
  m_surfaceHost.SyncBounds(hostW, hostH);
  if (hostW == 0 || hostH == 0) {
    ReleaseFrontPresentContext_Locked();
    return;
  }
  std::swap(m_fboTextures[0], m_fboTextures[1]);
  PresentToWindowSurface(hostW, hostH);
  std::swap(m_fboTextures[0], m_fboTextures[1]);
  if (m_useWgl) {
#if defined(_WIN32)
    if (m_wglHdc) ::SwapBuffers(static_cast<HDC>(m_wglHdc));
#endif
  } else if (m_useDirectEgl) {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_EGL)
    if (m_eglDisplay && m_eglSurface) {
      eglSwapBuffers(static_cast<EGLDisplay>(m_eglDisplay),
                     static_cast<EGLSurface>(m_eglSurface));
    }
#endif
  }
#if !defined(_WIN32)
  else if (m_surfaceHost.GetSDLWindow()) {
    SDL_GL_SwapWindow(m_surfaceHost.GetSDLWindow());
  }
#endif
  glBindFramebuffer(GL_FRAMEBUFFER, GetActiveGpuFbo());
  glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
             static_cast<GLsizei>(m_headlessHeight));
  InvalidateGlBindingCache();
  m_glesDirtyMask |= kGlesDirtyScissor | kGlesDirtyColorMask | kGlesDirtyDepth |
                     kGlesDirtyStencil | kGlesDirtyCull | kGlesDirtyBlend |
                     kGlesDirtySampleMask;
  m_frontPacer.OnPresented(std::chrono::steady_clock::now(), fromTimer);
  ReleaseFrontPresentContext_Locked();
}

void OpenGLESBackend::NoteFrontBufferMutation_Locked(bool forceImmediate,
                                                     bool fromFrontPassDraw) {
  if (m_surfaceHost.GetMode() == NativeSurfaceHost::Mode::Headless ||
      m_config.forceNoWindow || m_passthruSuspended || !m_windowAttached) {
    return;
  }
  const bool canUseAsyncThread = (m_useWgl || m_useDirectEgl);
  const auto d = m_frontPacer.OnMutation(std::chrono::steady_clock::now(),
                                         forceImmediate, canUseAsyncThread,
                                         fromFrontPassDraw);
  if (d.presentNow) {
    PresentFrontBufferGLES_Locked(/*fromTimer=*/false);
    return;
  }
  if (canUseAsyncThread && d.armTimer) {
    // Release the context on the caller thread so the timer thread can claim
    // it without EGL_BAD_ACCESS / WGL ERROR_BUSY if the guest stops calling
    // Glide while idle in a menu or briefing prompt.
    ReleaseFrontPresentContext_Locked();
    m_frontFlushTimer.ArmEarlier(d.deadline);
  }
}

void OpenGLESBackend::OnFrontBufferFlushTimer() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached || m_passthruSuspended ||
      !m_frontPacer.NeedsPresent()) {
    return;
  }
  if (m_surfaceHost.GetMode() == NativeSurfaceHost::Mode::Headless ||
      m_config.forceNoWindow) {
    m_frontPacer.ClearPending();
    return;
  }
  PresentFrontBufferGLES_Locked(/*fromTimer=*/true);
}


uint32_t OpenGLESBackend::ResolveDesiredMsaaSamples_Locked() const {
  const bool userOverride = (m_config.settingSources.count("msaaSamples") > 0);
  uint32_t desired = m_config.msaaSamples;
  if (!userOverride && m_requestedMsaaSamples > 0u) {
    desired = m_requestedMsaaSamples;
  }
  return (desired > 1u) ? desired : 1u;
}

uint32_t OpenGLESBackend::GetEffectiveSampleMask_Locked() const {
  if (m_msaaSamples <= 1) return 1u;
  const uint32_t fullMask =
      (m_msaaSamples >= 32) ? 0xFFFFFFFFu : ((1u << m_msaaSamples) - 1u);
  return m_tbufferWriteMask & fullMask;
}

bool OpenGLESBackend::ShouldUseSingleSampleFbo_Locked() const {
  if (m_msaaSamples <= 1 || m_msaaFBOs[0] == 0) return true;
  const uint32_t fullMask =
      (m_msaaSamples >= 32) ? 0xFFFFFFFFu : ((1u << m_msaaSamples) - 1u);
  return !m_aaMultiSample && ((m_tbufferWriteMask & fullMask) == fullMask);
}

uint32_t OpenGLESBackend::GetActiveGpuFbo() const {
  const uint32_t slot = GetActiveGpuSlot();
  if (m_msaaSamples > 1 && m_msaaFBOs[slot] != 0 &&
      !ShouldUseSingleSampleFbo_Locked()) {
    return m_msaaFBOs[slot];
  }
  return m_headlessFBOs[slot];
}

void OpenGLESBackend::ResolveMsaaToSingle_Locked(uint32_t slot) {
  if (m_msaaSamples <= 1 || slot >= 2 || !m_msaaColorDirty[slot] ||
      m_msaaFBOs[slot] == 0 || m_headlessFBOs[slot] == 0) {
    return;
  }
  glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  if (m_supportsSampleMask) {
    glDisable(GL_SAMPLE_MASK);
  }
  glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msaaFBOs[slot]);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_headlessFBOs[slot]);
  glBlitFramebuffer(0, 0, static_cast<GLint>(m_headlessWidth),
                    static_cast<GLint>(m_headlessHeight), 0, 0,
                    static_cast<GLint>(m_headlessWidth),
                    static_cast<GLint>(m_headlessHeight),
                    GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  m_msaaColorDirty[slot] = false;
  m_singleSampleColorDirty[slot] = false;
  m_glesDirtyMask |=
      (kGlesDirtyScissor | kGlesDirtyColorMask | kGlesDirtySampleMask);
  InvalidateGlBindingCache();
}

void OpenGLESBackend::CopySingleToMsaa_Locked(uint32_t slot) {
  if (m_msaaSamples <= 1 || slot >= 2 || !m_singleSampleColorDirty[slot] ||
      m_msaaFBOs[slot] == 0 || m_fboTextures[slot] == 0 || m_glProgram == 0) {
    return;
  }
  glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFBOs[slot]);
  glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
             static_cast<GLsizei>(m_headlessHeight));
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_STENCIL_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  if (m_supportsSampleMask) {
    glDisable(GL_SAMPLE_MASK);
  }

  glActiveTexture(GL_TEXTURE0);
  glBindSampler(0, 0);
  glBindTexture(GL_TEXTURE_2D, m_fboTextures[slot]);

  glUseProgram(m_glProgram);
  if (m_uUseGammaLutLoc != -1) {
    glUniform1i(m_uUseGammaLutLoc, 0);
  }
  if (m_uPreserveAlphaLoc != -1) {
    glUniform1i(m_uPreserveAlphaLoc, 1);
  }
  if (m_uDiscardZeroAlphaLoc != -1) {
    glUniform1i(m_uDiscardZeroAlphaLoc, 0);
  }
  if (m_uFlipYLoc != -1) {
    glUniform1i(m_uFlipYLoc, 0);
  }
  glBindVertexArray(m_glVAO);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  glBindVertexArray(0);
  glUseProgram(0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  m_singleSampleColorDirty[slot] = false;
  m_msaaColorDirty[slot] = false;
  m_glesDirtyMask |= (kGlesDirtyScissor | kGlesDirtyDepth | kGlesDirtyStencil |
                      kGlesDirtyBlend | kGlesDirtyCull | kGlesDirtyColorMask |
                      kGlesDirtySampleMask);
  InvalidateGlBindingCache();
}


void OpenGLESBackend::SetGamma(float gamma) {
  std::lock_guard<std::mutex> lock(m_mutex);
  GLIDE_LOG(INFO, "GLES", "SetGamma: value=" << gamma);
  m_gammaCorrectionValue = gamma;
  if (gamma <= 0.0f) gamma = 1.0f;

  uint32_t rTable[256], gTable[256], bTable[256];
  for (int i = 0; i < 256; ++i) {
    rTable[i] = static_cast<uint32_t>(
        std::pow(i / 255.0f, 1.0f / gamma) * 255.0f + 0.5f);
    gTable[i] = rTable[i];
    bTable[i] = rTable[i];
  }
  LoadGammaTable_Locked(256, rTable, gTable, bTable);
  m_useGammaLut = (gamma != 1.0f);
}

void OpenGLESBackend::LoadGammaTable(uint32_t nentries, const uint32_t* rTable,
                                     const uint32_t* gTable,
                                     const uint32_t* bTable) {
  std::lock_guard<std::mutex> lock(m_mutex);
  LoadGammaTable_Locked(nentries, rTable, gTable, bTable);
}

void OpenGLESBackend::LoadGammaTable_Locked(uint32_t nentries,
                                            const uint32_t* rTable,
                                            const uint32_t* gTable,
                                            const uint32_t* bTable) {
  GLIDE_LOG(
      DEBUG, "GLES",
      "LoadGammaTable: nentries=" << nentries << ", tex=" << m_glGammaLutTex);
  if (nentries == 0 || (!rTable && !gTable && !bTable)) return;

  const uint32_t count = std::min(nentries, 256u);
  for (uint32_t i = 0; i < count; ++i) {
    if (rTable) m_lutR[i] = static_cast<uint8_t>(rTable[i] & 0xFFu);
    if (gTable) m_lutG[i] = static_cast<uint8_t>(gTable[i] & 0xFFu);
    if (bTable) m_lutB[i] = static_cast<uint8_t>(bTable[i] & 0xFFu);
  }

  // Defer the actual GL texture upload to the render thread during
  // PresentToWindowSurface() so grLoadGammaTable() called on a setup/worker
  // thread never steals the thread-affine WGL/EGL context from the render
  // thread.
  m_gammaLutDirty = true;
  m_useGammaLut = true;
}


}  // namespace GlideWrapper
