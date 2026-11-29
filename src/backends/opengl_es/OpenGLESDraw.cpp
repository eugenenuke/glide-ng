#include "OpenGLESBackend.h"
#include "OpenGLESInternal.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "core/Logger.h"
#include "core/Telemetry.h"

namespace GlideWrapper {

#ifndef GL_MAP_PERSISTENT_BIT
#define GL_MAP_PERSISTENT_BIT 0x0040
#endif
#ifndef GL_MAP_COHERENT_BIT
#define GL_MAP_COHERENT_BIT 0x0080
#endif

namespace {
#if defined(_WIN32)
using PfnGlBufferStorageProc = PFNGLBUFFERSTORAGEPROC;
#else
#ifdef GL_APIENTRY
using PfnGlBufferStorageProc = void(GL_APIENTRY*)(GLenum, GLsizeiptr,
                                                  const void*, GLbitfield);
#else
using PfnGlBufferStorageProc = void (*)(GLenum, GLsizeiptr, const void*,
                                        GLbitfield);
#endif
#endif
}  // namespace

void OpenGLESBackend::RecordAuxShadowTriangle_Locked(const ModernVertex& a,
                                                     const ModernVertex& b,
                                                     const ModernVertex& c) {
  if (!m_cpuAuxShadow.IsLive() || m_depthMode == 0u || !m_depthMask ||
      m_depthCompareOp == 0u || m_depthCompareOp == 2u) {
    return;
  }
  if (m_depthMode == 3u || m_depthMode == 4u || m_stencilEnabled ||
      (m_tbufferWriteMask & 0x0Fu) != 0x0Fu) {
    m_cpuAuxShadow.AbortFrame();
    return;
  }
  if (m_alphaTestOp != 7u || m_chromakeyMode != 0u || m_stippleMode != 0u) {
    return;
  }
  uint32_t x0 = 0u, y0 = 0u, x1 = 0u, y1 = 0u;
  if (!ComputeClipRectTopDown_Locked(x0, y0, x1, y1)) {
    return;
  }
  m_cpuAuxShadow.EnqueueTriangle(a, b, c, m_cullMode, m_sstOrigin, m_depthMode,
                                 m_depthCompareOp, m_depthBiasLevel,
                                 m_depthNear, m_depthFar, x0, y0, x1, y1);
}

void OpenGLESBackend::ClearBuffer(uint32_t color, uint32_t alpha, float z,
                                  uint32_t clearMask) {
  ClearBufferExt(color, alpha, z, 0u, clearMask & ~0x4u);
}

void OpenGLESBackend::ClearBufferExt(uint32_t color, uint32_t alpha, float z,
                                     uint8_t stencil, uint32_t clearMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ScopedFrontContextRelease releaseGuard{*this};
  if (!m_initialized || !m_windowAttached || !EnsureContextCurrent()) return;
  uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (!ComputeClipRectTopDown_Locked(x0, y0, x1, y1)) {
    return;
  }
  const bool fullClip =
      (x0 == 0 && y0 == 0 && x1 == m_headlessWidth && y1 == m_headlessHeight);

  const uint32_t fullSampleMask =
      (m_msaaSamples >= 32) ? 0xFFFFFFFFu : ((1u << m_msaaSamples) - 1u);
  const uint32_t effSampleMask = GetEffectiveSampleMask_Locked();
  const bool isMaskedClear =
      (m_msaaSamples > 1 && m_msaaFBOs[0] != 0 && effSampleMask != fullSampleMask);

  // Flush any pending geometry before clearing (or reading snapshot) of buffers!
  FlushBatch();

  if ((clearMask & 2u) && m_depthMask && !(isMaskedClear && effSampleMask == 0u) &&
      !isMaskedClear && m_cpuAuxShadow.IsArmed() && !m_cpuAuxShadow.IsLive() &&
      !fullClip) {
    const size_t totalPx =
        static_cast<size_t>(m_headlessWidth) * m_headlessHeight;
    if (!m_auxDepthShadowValid || m_auxDepthShadow16.size() != totalPx) {
      (void)ReadbackAuxDepthToShadow_Locked();
    }
    if (m_auxDepthShadowValid && m_auxDepthShadow16.size() == totalPx) {
      m_cpuAuxShadow.ActivateFromSnapshot(
          m_headlessWidth, m_headlessHeight,
          m_headlessWidth * static_cast<uint32_t>(sizeof(uint16_t)),
          m_auxDepthShadow16.data());
    }
  }

  if (clearMask & 1u) {
    m_lfbReadCacheValid[(m_activeRenderBuffer == 0u) ? 0u : 1u] = false;
    BumpLfbReadGen_Locked(m_activeRenderBuffer);
  }
  if (clearMask & 2u) {
    m_auxDepthShadowValid = false;
    BumpLfbReadGen_Locked(kLfbBufferAux);
  }

  GLbitfield mask = 0;
  GLboolean oldDepthMask = m_depthMask ? GL_TRUE : GL_FALSE;
  float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
  bool doColorClear = false;
  bool doDepthClear = false;
  bool doStencilClear = false;

  if ((clearMask & 0x1) && (GetColorWriteMask4() != 0)) {  // Color Clear
    float dummyA = 1.0f;
    UnpackGrColorNorm(color, m_pixelFormatOverride, r, g, b, dummyA);
    a = ((alpha > 0) ? alpha : 255) / 255.0f;

    mask |= GL_COLOR_BUFFER_BIT;
    doColorClear = true;
  }

  if ((clearMask & 0x2) && m_depthMask) {  // Depth Clear (obeys grDepthMask)
    mask |= GL_DEPTH_BUFFER_BIT;
    doDepthClear = true;
  }

  if ((clearMask & 0x4) && m_stencilEnabled && m_stencilWriteMask != 0u) {
    mask |= GL_STENCIL_BUFFER_BIT;
    doStencilClear = true;
  }

  if (mask == 0) return;

  // Check if VSA-100 grTBufferWriteMaskExt restricts this clear to a subset of
  // MSAA samples. glClear ignores GL_SAMPLE_MASK, so partial sample-mask clears
  // must execute as a sample-masked fullscreen quad (matching VSA-100 H5).
  if (isMaskedClear) {
    if (effSampleMask == 0u) return;
  }
  if (doDepthClear) {
    if (isMaskedClear || (m_tbufferWriteMask & 0x0Fu) != 0x0Fu) {
      m_cpuAuxShadow.AbortFrame();
    } else {
      const uint16_t clearVal16 =
          EncodeNormDepthToAux16(z, m_depthMode, m_depthNear, m_depthFar);
      m_cpuAuxShadow.OnDepthClear(clearVal16, m_headlessWidth, m_headlessHeight,
                                  x0, y0, x1, y1, fullClip);
    }
  }

  if (isMaskedClear) {
    if (doColorClear && m_lfbStaging.IsOverlayDirty(m_activeRenderBuffer)) {
      FlushLFBToGPU_Locked();
    }
    DrawMaskedClearQuadGLES_Locked(r, g, b, a, z, stencil, doColorClear,
                                   doDepthClear, doStencilClear, effSampleMask);
    if (doDepthClear) {
      m_msaaDepthDirty = true;
    }
    if (doColorClear && m_activeRenderBuffer == 0u) {
      NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
    }
    return;
  }

  // 1. Handle any pending sparse LFB overlay before clearing, and defer
  // CPU-side full framebuffer clear lazily so pure 3D frames allocate 0 bytes.
  if (doColorClear) {
    if (fullClip && IsFullColorMask()) {
      // Full unmasked color clear overwrites every pixel, so any pending
      // overlay is superseded.
      m_lfbStaging.ClearOverlay(m_activeRenderBuffer);
    } else if (m_lfbStaging.IsOverlayDirty(m_activeRenderBuffer)) {
      // Partial clip window or partial color mask leaves outside pixels or
      // unmasked channels intact; flush pending overlay first.
      FlushLFBToGPU_Locked();
    }
    if (fullClip) {
      m_lfbStaging.ScheduleLazyClearMask(m_activeRenderBuffer, color, alpha,
                                         m_pixelFormatOverride,
                                         GetColorWriteMask4());
    }
  }

  const uint32_t slot = GetActiveGpuSlot();
  const bool useSingle = ShouldUseSingleSampleFbo_Locked();

  // If this clear does NOT overwrite every color pixel + channel, synchronize
  // MSAA <-> 1x color first so untouched regions/channels remain intact.
  if (m_msaaSamples > 1 && (!fullClip || !doColorClear || !IsFullColorMask())) {
    if (useSingle && m_msaaColorDirty[slot]) {
      ResolveMsaaToSingle_Locked(slot);
    } else if (!useSingle && m_singleSampleColorDirty[slot]) {
      CopySingleToMsaa_Locked(slot);
    }
  }

  if (m_supportsSampleMask) {
    glDisable(GL_SAMPLE_MASK);
  }

  // Bind active offscreen FBO
  glBindFramebuffer(GL_FRAMEBUFFER, GetActiveGpuFbo());

  if (doColorClear) {
    // Clear with native RGB color (driver BGRA format handles layout mapping)
    glClearColor(r, g, b, a);
    ApplyColorMaskGLES();
  }

  if (doDepthClear) {
    glDepthMask(GL_TRUE);
    glClearDepthf(z);
  }

  if (doStencilClear) {
    glStencilMask(static_cast<GLuint>(m_stencilWriteMask));
    glClearStencil(static_cast<GLint>(stencil));
  }

  // Authentic 3dfx Glide grBufferClear clears ONLY within the active
  // grClipWindow rectangle (e.g., split-screen panes and divider stripes).
  ApplyScissorGLES_Locked();
  m_glesDirtyMask &= ~kGlesDirtyScissor;

  glClear(mask);

  // Keep both 1x and MSAA depth/stencil buffers synchronized on unmasked clears
  // so mid-frame GR_AA_MULTI_SAMPLE transitions see authentic cleared state.
  if (m_msaaSamples > 1 && (doDepthClear || doStencilClear) &&
      m_msaaFBOs[slot] != 0) {
    const GLuint otherFbo = useSingle ? m_msaaFBOs[slot] : m_headlessFBOs[slot];
    glBindFramebuffer(GL_FRAMEBUFFER, otherFbo);
    GLbitfield dsMask = 0;
    if (doDepthClear) dsMask |= GL_DEPTH_BUFFER_BIT;
    if (doStencilClear) dsMask |= GL_STENCIL_BUFFER_BIT;
    glClear(dsMask);
    if (doDepthClear && fullClip) {
      m_msaaDepthDirty = false;
    }
  }

  if (m_msaaSamples > 1 && doColorClear) {
    if (useSingle) {
      m_singleSampleColorDirty[slot] = true;
      m_msaaColorDirty[slot] = false;
    } else {
      m_msaaColorDirty[slot] = true;
      m_singleSampleColorDirty[slot] = false;
    }
  }

  if (clearMask & 0x2) {
    glDepthMask(oldDepthMask);  // Restore original depth write mask
  }

  // Restore default framebuffer binding
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  m_glesDirtyMask |= kGlesDirtySampleMask;
  InvalidateGlBindingCache();
  if (doColorClear && m_activeRenderBuffer == 0u) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  }
}

void OpenGLESBackend::DrawMaskedClearQuadGLES_Locked(
    float r, float g, float b, float a, float z, uint8_t stencil,
    bool doColorClear, bool doDepthClear, bool doStencilClear,
    uint32_t sampleMask) {
  const uint32_t slot = GetActiveGpuSlot();
  if (m_msaaFBOs[slot] == 0 || m_geomPrograms[kGeomProgEarlyZ] == 0) return;

  if (m_singleSampleColorDirty[slot]) {
    CopySingleToMsaa_Locked(slot);
  }

  const float w = static_cast<float>(m_headlessWidth);
  const float h = static_cast<float>(m_headlessHeight);
  const float clampedZ = std::clamp(z, 0.0f, 1.0f);

  auto makeVert = [&](float x, float y) -> ModernVertex {
    ModernVertex v{};
    v.pos[0] = x;
    v.pos[1] = y;
    v.pos[2] = clampedZ;
    v.pos[3] = 1.0f;
    v.color[0] = r;
    v.color[1] = g;
    v.color[2] = b;
    v.color[3] = a;
    return v;
  };

  const ModernVertex quad[6] = {
      makeVert(0.0f, 0.0f), makeVert(w, 0.0f), makeVert(w, h),
      makeVert(0.0f, 0.0f), makeVert(w, h),    makeVert(0.0f, h),
  };

  const uint32_t firstVertex = UploadGeomVertices_Locked(quad, 6u);

  glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFBOs[slot]);
  glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
             static_cast<GLsizei>(m_headlessHeight));
  ApplyScissorGLES_Locked();
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);

  glColorMask((doColorClear && m_colorMaskR) ? GL_TRUE : GL_FALSE,
              (doColorClear && m_colorMaskG) ? GL_TRUE : GL_FALSE,
              (doColorClear && m_colorMaskB) ? GL_TRUE : GL_FALSE,
              (doColorClear && m_colorMaskAlpha) ? GL_TRUE : GL_FALSE);

  if (doDepthClear) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
  } else {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
  }

  if (doStencilClear) {
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, static_cast<GLint>(stencil), 0xFFu);
    glStencilOp(GL_REPLACE, GL_REPLACE, GL_REPLACE);
    glStencilMask(static_cast<GLuint>(m_stencilWriteMask));
  } else {
    glDisable(GL_STENCIL_TEST);
  }

  if (m_supportsSampleMask) {
    glEnable(GL_SAMPLE_MASK);
    glSampleMaski(0, static_cast<GLbitfield>(sampleMask));
  }

  const auto& u = m_geomUniforms[kGeomProgEarlyZ];
  glUseProgram(m_geomPrograms[kGeomProgEarlyZ]);
  glUniform1i(u.uSstOrigin, 0);
  glUniform2f(u.uViewportSize, w, h);
  glUniform1i(u.uDepthClipOverride, doDepthClear ? 0 : 1);
  if (u.uDepthBufferMode != -1) glUniform1i(u.uDepthBufferMode, doDepthClear ? 1 : 0);
  if (u.uDepthBias != -1) glUniform1f(u.uDepthBias, 0.0f);
  glUniform1i(u.uColorFunc, 1);
  glUniform1i(u.uColorLocal, 0);
  glUniform1i(u.uColorInvert, 0);
  glUniform1i(u.uAlphaFunc, 1);
  glUniform1i(u.uAlphaLocal, 0);
  glUniform1i(u.uAlphaInvert, 0);
  if (u.uExtCombine != -1) {
    const GLuint zeroExt[6] = {0u, 0u, 0u, 0u, 0u, 0u};
    glUniform1uiv(u.uExtCombine, 6, zeroExt);
  }
  const int zeroTex[2] = {0, 0};
  glUniform1iv(u.uTextureEnabled, 2, zeroTex);
  glUniform1i(u.uChromakeyEnabled, 0);
  glUniform1i(u.uAlphaTestOp, 7);
  glUniform1i(u.uFogMode, 0);
  if (u.uDepthNear != -1) glUniform1f(u.uDepthNear, 0.0f);
  if (u.uDepthFar != -1) glUniform1f(u.uDepthFar, 1.0f);
  glUniform1ui(u.uDitherMode, 0u);
  glUniform1ui(u.uStippleMode, 0u);

  glBindVertexArray(m_geomVAO);
  glDrawArrays(GL_TRIANGLES, static_cast<GLint>(firstVertex), 6);

  if (m_supportsSampleMask) {
    glDisable(GL_SAMPLE_MASK);
  }
  glBindVertexArray(0);
  glUseProgram(0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  if (doColorClear) {
    m_msaaColorDirty[slot] = true;
    m_singleSampleColorDirty[slot] = false;
  }

  m_glesDirtyMask = kGlesDirtyAll;
  for (uint32_t i = 0; i < kGeomProgCount; ++i) {
    m_glesProgDirtyMask[i] = kGlesDirtyAll;
    m_cachedUniforms[i].Reset();
  }
  InvalidateGlBindingCache();
}

bool OpenGLESBackend::CreateGeomBuffers() {
  glGenVertexArrays(1, &m_geomVAO);
  glGenBuffers(1, &m_geomVBO);

  glBindVertexArray(m_geomVAO);
  glBindBuffer(GL_ARRAY_BUFFER, m_geomVBO);

  m_geomVBOMappedPtr = nullptr;
  m_geomVBORegion = 0u;
  m_geomVBOOffset = 0u;

  if (m_pfnBufferStorage != nullptr) {
    constexpr uint32_t kStride = static_cast<uint32_t>(sizeof(ModernVertex));
    const uint32_t regionBytes =
        ((m_geomVBOSizeConfigured / kGeomVboRegions) / kStride) * kStride;
    const uint32_t totalBytes = regionBytes * kGeomVboRegions;
    if (regionBytes >= kStride * 64u) {
      PfnGlBufferStorageProc pfnStorage = nullptr;
      std::memcpy(&pfnStorage, &m_pfnBufferStorage, sizeof(pfnStorage));
      constexpr GLbitfield kPersistFlags =
          GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
      pfnStorage(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(totalBytes), nullptr,
                 kPersistFlags);
      void* mapped = glMapBufferRange(GL_ARRAY_BUFFER, 0,
                                      static_cast<GLsizeiptr>(totalBytes),
                                      kPersistFlags);
      if (mapped != nullptr) {
        m_geomVBOMappedPtr = static_cast<uint8_t*>(mapped);
        m_geomVBORegionSize = regionBytes;
        m_geomVBORegionEnd = regionBytes;
        m_geomVboNeedsOrphan = false;
        GLIDE_LOG(INFO, "GLES",
                  "Using persistent-mapped coherent Geometry VBO ("
                      << kGeomVboRegions << " x " << (regionBytes / 1024u)
                      << " KB regions).");
      } else {
        // Immutable buffer storage failed to map; recreate mutable VBO.
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDeleteBuffers(1, &m_geomVBO);
        glGenBuffers(1, &m_geomVBO);
        glBindBuffer(GL_ARRAY_BUFFER, m_geomVBO);
      }
    }
  }

  if (m_geomVBOMappedPtr == nullptr) {
    // Fallback dynamic ring buffer when persistent mapping is unavailable.
    m_geomVBORegionSize = m_geomVBOSizeConfigured;
    m_geomVBORegionEnd = m_geomVBOSizeConfigured;
    glBufferData(GL_ARRAY_BUFFER, m_geomVBOSizeConfigured, nullptr,
                 GL_DYNAMIC_DRAW);
    m_geomVboNeedsOrphan = false;
  }

  // Map ModernVertex attributes:
  // Location 0: inPos (pos) -> vec4 (16 bytes)
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ModernVertex),
                        (void*)offsetof(ModernVertex, pos));

  // Location 1: inColor (color) -> vec4 (16 bytes)
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ModernVertex),
                        (void*)offsetof(ModernVertex, color));

  // Location 2: inTex (tex) -> vec4 (16 bytes)
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(ModernVertex),
                        (void*)offsetof(ModernVertex, tex));

  // Location 3: inTmuOow (tmu_oow) -> vec2 (8 bytes)
  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(ModernVertex),
                        (void*)offsetof(ModernVertex, tmu_oow));

  // Location 4: inFogCoord (fog) -> float (4 bytes)
  glEnableVertexAttribArray(4);
  glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(ModernVertex),
                        (void*)offsetof(ModernVertex, fog));

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  InvalidateGlBindingCache();

  m_batchVertices.reserve(16384);

  checkGLError("CreateGeomBuffers");
  return true;
}

uint32_t OpenGLESBackend::GetOrCreateGlesSampler_Locked(uint32_t tmu) {
  if (tmu >= 2u) return 0u;

  static constexpr GLint kWrapModes[kGlesSamplerWrapCount] = {
      GL_REPEAT, GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT};
  static constexpr GLint kMinFilters[kGlesSamplerMinFilterCount] = {
      GL_NEAREST,
      GL_LINEAR,
      GL_NEAREST_MIPMAP_NEAREST,
      GL_NEAREST_MIPMAP_LINEAR,
      GL_LINEAR_MIPMAP_NEAREST,
      GL_LINEAR_MIPMAP_LINEAR};
  static constexpr GLint kMagFilters[kGlesSamplerMagFilterCount] = {GL_NEAREST,
                                                                   GL_LINEAR};

  const uint32_t wrapSIdx =
      (m_texClampS[tmu] < kGlesSamplerWrapCount) ? m_texClampS[tmu] : 0u;
  const uint32_t wrapTIdx =
      (m_texClampT[tmu] < kGlesSamplerWrapCount) ? m_texClampT[tmu] : 0u;
  const bool linearMin = (m_texMinFilter[tmu] == 1u);
  uint32_t minIdx = 0u;
  if (m_texMipMapMode[tmu] == 0u) {
    minIdx = linearMin ? 1u : 0u;
  } else {
    minIdx = 2u + (linearMin ? 2u : 0u) + (m_texLodBlend[tmu] ? 1u : 0u);
  }
  const uint32_t magIdx = (m_texMagFilter[tmu] == 1u) ? 1u : 0u;

  const uint32_t key =
      (((wrapSIdx * kGlesSamplerWrapCount + wrapTIdx) *
            kGlesSamplerMinFilterCount +
        minIdx) *
       kGlesSamplerMagFilterCount) +
      magIdx;

  uint32_t& cached = m_glesSamplerCache[key];
  if (cached != 0u) {
    return cached;
  }

  // Mutating a live bound GL sampler object triggers GPU TSC/pipeline stalls on
  // some drivers (e.g. NVIDIA EGL/GLES); keep cached samplers immutable.
  GLuint sampler = 0u;
  glGenSamplers(1, &sampler);
  if (sampler == 0u) {
    return 0u;
  }
  glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, kWrapModes[wrapSIdx]);
  glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, kWrapModes[wrapTIdx]);
  glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, kMinFilters[minIdx]);
  glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, kMagFilters[magIdx]);
  cached = static_cast<uint32_t>(sampler);
  return cached;
}

void OpenGLESBackend::DestroyGlesSamplerCache_Locked(bool deleteGlObjects) {
  if (deleteGlObjects) {
    GLuint toDelete[kGlesSamplerCacheSize]{};
    GLsizei count = 0;
    for (uint32_t id : m_glesSamplerCache) {
      if (id != 0u) {
        toDelete[count++] = static_cast<GLuint>(id);
      }
    }
    if (count > 0) {
      glDeleteSamplers(count, toDelete);
    }
  }
  for (uint32_t& id : m_glesSamplerCache) {
    id = 0u;
  }
  m_cachedBoundSampler[0] = kInvalidGlHandle;
  m_cachedBoundSampler[1] = kInvalidGlHandle;
}

uint32_t OpenGLESBackend::UploadGeomVertices_Locked(const ModernVertex* verts,
                                                    uint32_t vertCount) {
  constexpr uint32_t kStride = static_cast<uint32_t>(sizeof(ModernVertex));
  const uint32_t uploadSize = vertCount * kStride;

  if (m_geomVBOMappedPtr != nullptr) {
    if (m_geomVboNeedsOrphan || m_geomVBOOffset + uploadSize > GetGeomVboActiveEnd()) {
      if (m_geomVboRegionFences[m_geomVBORegion] != nullptr) {
        glDeleteSync(static_cast<GLsync>(m_geomVboRegionFences[m_geomVBORegion]));
      }
      m_geomVboRegionFences[m_geomVBORegion] =
          static_cast<void*>(glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u));

      m_geomVBORegion = (m_geomVBORegion + 1u) % kGeomVboRegions;
      if (m_geomVboRegionFences[m_geomVBORegion] != nullptr) {
        constexpr GLuint64 kTimeoutNs = 1000000000ULL;
        GLsync sync = static_cast<GLsync>(m_geomVboRegionFences[m_geomVBORegion]);
        GLenum waitRes =
            glClientWaitSync(sync, GL_SYNC_FLUSH_COMMANDS_BIT, kTimeoutNs);
        while (waitRes == GL_TIMEOUT_EXPIRED) {
          waitRes = glClientWaitSync(sync, 0u, kTimeoutNs);
        }
        glDeleteSync(sync);
        m_geomVboRegionFences[m_geomVBORegion] = nullptr;
      }

      m_geomVBOOffset = m_geomVBORegion * GetGeomVboRegionSize();
      m_geomVBORegionEnd = m_geomVBOOffset + GetGeomVboRegionSize();
      m_geomVboNeedsOrphan = false;
    }

    std::memcpy(m_geomVBOMappedPtr + m_geomVBOOffset, verts, uploadSize);
    const uint32_t firstVertex = m_geomVBOOffset / kStride;
    m_geomVBOOffset += uploadSize;
    return firstVertex;
  }

  if (m_cachedBoundVbo != m_geomVBO) {
    glBindBuffer(GL_ARRAY_BUFFER, m_geomVBO);
    m_cachedBoundVbo = m_geomVBO;
  }

  if (m_geomVboNeedsOrphan ||
      m_geomVBOOffset + uploadSize > m_geomVBOSizeConfigured) {
    GLIDE_LOG(DEBUG, "GLES",
              "Dynamic Geometry VBO ring buffer wrap-around & orphaning! "
              "Offset reset to 0.");
    m_geomVBOOffset = 0u;
    m_geomVboNeedsOrphan = false;
    glBufferData(GL_ARRAY_BUFFER, m_geomVBOSizeConfigured, nullptr,
                 GL_DYNAMIC_DRAW);
  }

  glBufferSubData(GL_ARRAY_BUFFER, m_geomVBOOffset, uploadSize, verts);
  const uint32_t firstVertex = m_geomVBOOffset / kStride;
  m_geomVBOOffset += uploadSize;
  return firstVertex;
}

void OpenGLESBackend::DrawPoint(const ModernVertex& pt) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (__builtin_expect(!m_initialized || !m_windowAttached, 0)) return;

  if (__builtin_expect(m_lfbStaging.IsDirty(), 0)) {
    FlushLFBToGPU_Locked();
  }
  if (__builtin_expect(m_cpuAuxShadow.IsLive() && m_depthMode != 0u && m_depthMask,
                       0)) {
    m_cpuAuxShadow.AbortFrame();
  }

  bool incomingIs2D = (pt.pos[3] == 1.0f);

  bool primitiveMismatch = (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
                            m_batchPrimitiveMode != BatchPrimitiveMode::Points);
  bool projectionChanged = (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
                            m_batchIs2DGeometry != incomingIs2D);
  bool capacityReached =
      (m_geomVBOOffset + (m_batchVertices.size() + 1) * sizeof(ModernVertex) >
       GetGeomVboActiveEnd());

  if (primitiveMismatch || projectionChanged || capacityReached) {
    FlushBatch(primitiveMismatch || projectionChanged);
  }

  if (m_batchPrimitiveMode == BatchPrimitiveMode::None) {
    m_batchPrimitiveMode = BatchPrimitiveMode::Points;
    m_batchIs2DGeometry = incomingIs2D;
  }

  m_batchVertices.push_back(pt);
  if (__builtin_expect(m_activeRenderBuffer == 0u, 0)) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  } else if (__builtin_expect(m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

void OpenGLESBackend::DrawLine(const ModernVertex& v0, const ModernVertex& v1) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (__builtin_expect(!m_initialized || !m_windowAttached, 0)) return;

  if (__builtin_expect(m_lfbStaging.IsDirty(), 0)) {
    FlushLFBToGPU_Locked();
  }
  if (__builtin_expect(m_cpuAuxShadow.IsLive() && m_depthMode != 0u && m_depthMask,
                       0)) {
    m_cpuAuxShadow.AbortFrame();
  }

  bool incomingIs2D = (v0.pos[3] == 1.0f && v1.pos[3] == 1.0f);

  bool primitiveMismatch = (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
                            m_batchPrimitiveMode != BatchPrimitiveMode::Lines);
  bool projectionChanged = (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
                            m_batchIs2DGeometry != incomingIs2D);
  bool capacityReached =
      (m_geomVBOOffset + (m_batchVertices.size() + 2) * sizeof(ModernVertex) >
       GetGeomVboActiveEnd());

  if (primitiveMismatch || projectionChanged || capacityReached) {
    FlushBatch(primitiveMismatch || projectionChanged);
  }

  if (m_batchPrimitiveMode == BatchPrimitiveMode::None) {
    m_batchPrimitiveMode = BatchPrimitiveMode::Lines;
    m_batchIs2DGeometry = incomingIs2D;
  }

  m_batchVertices.push_back(v0);
  m_batchVertices.push_back(v1);
  if (__builtin_expect(m_activeRenderBuffer == 0u, 0)) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  } else if (__builtin_expect(m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

void OpenGLESBackend::DrawTriangle_Locked(const ModernVertex& a,
                                          const ModernVertex& b,
                                          const ModernVertex& c) {
  const bool incomingIs2D =
      (a.pos[3] == 1.0f && b.pos[3] == 1.0f && c.pos[3] == 1.0f);
  const size_t curVerts = m_batchVertices.size();

  if (__builtin_expect(
          m_batchPrimitiveMode == BatchPrimitiveMode::Triangles &&
              m_batchIs2DGeometry == incomingIs2D &&
              m_geomVBOOffset + (curVerts + 3) * sizeof(ModernVertex) <=
                  GetGeomVboActiveEnd(),
          1)) {
    m_batchVertices.push_back(a);
    m_batchVertices.push_back(b);
    m_batchVertices.push_back(c);
    return;
  }

  bool primitiveMismatch =
      (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
       m_batchPrimitiveMode != BatchPrimitiveMode::Triangles);
  bool projectionChanged = (m_batchPrimitiveMode != BatchPrimitiveMode::None &&
                            m_batchIs2DGeometry != incomingIs2D);
  bool capacityReached =
      (m_geomVBOOffset + (curVerts + 3) * sizeof(ModernVertex) >
       GetGeomVboActiveEnd());

  if (primitiveMismatch || projectionChanged || capacityReached) {
    FlushBatch(primitiveMismatch || projectionChanged);
  }

  if (m_batchPrimitiveMode == BatchPrimitiveMode::None) {
    m_batchPrimitiveMode = BatchPrimitiveMode::Triangles;
    m_batchIs2DGeometry = incomingIs2D;
  }

  m_batchVertices.push_back(a);
  m_batchVertices.push_back(b);
  m_batchVertices.push_back(c);
}

void OpenGLESBackend::DrawTriangle(const ModernVertex& a, const ModernVertex& b,
                                   const ModernVertex& c) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (__builtin_expect(!m_initialized || !m_windowAttached, 0)) return;

  if (__builtin_expect(m_lfbStaging.IsDirty(), 0)) {
    FlushLFBToGPU_Locked();
  }
  if (__builtin_expect(m_cpuAuxShadow.IsLive(), 0)) {
    RecordAuxShadowTriangle_Locked(a, b, c);
  }

  DrawTriangle_Locked(a, b, c);
  if (__builtin_expect(m_activeRenderBuffer == 0u, 0)) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  } else if (__builtin_expect(m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

void OpenGLESBackend::DrawTriangleFan(const ModernVertex* verts,
                                      uint32_t count) {
  if (!verts || count < 3u) return;
  std::lock_guard<std::mutex> lock(m_mutex);
  if (__builtin_expect(!m_initialized || !m_windowAttached, 0)) return;

  if (__builtin_expect(m_lfbStaging.IsDirty(), 0)) {
    FlushLFBToGPU_Locked();
  }
  if (__builtin_expect(m_cpuAuxShadow.IsLive(), 0)) {
    for (uint32_t i = 1u; i + 1u < count; ++i) {
      RecordAuxShadowTriangle_Locked(verts[0], verts[i], verts[i + 1u]);
    }
  }

  const uint32_t numTris = count - 2u;
  bool uniform = true;
  bool uniformIs2D = (verts[0].pos[3] == 1.0f);
  if (uniformIs2D) {
    for (uint32_t k = 1u; k < count; ++k) {
      if (verts[k].pos[3] != 1.0f) {
        uniform = false;
        break;
      }
    }
  }

  if (__builtin_expect(!uniform, 0)) {
    for (uint32_t i = 1u; i + 1u < count; ++i) {
      DrawTriangle_Locked(verts[0], verts[i], verts[i + 1u]);
    }
  } else {
    uint32_t triIdx = 0u;
    while (triIdx < numTris) {
      if (m_batchPrimitiveMode != BatchPrimitiveMode::Triangles ||
          m_batchIs2DGeometry != uniformIs2D) {
        if (m_batchPrimitiveMode != BatchPrimitiveMode::None) {
          FlushBatch(/*fromStateFlush=*/true);
        }
        m_batchPrimitiveMode = BatchPrimitiveMode::Triangles;
        m_batchIs2DGeometry = uniformIs2D;
      }

      const size_t activeEnd = GetGeomVboActiveEnd();
      const size_t curBytes =
          m_geomVBOOffset + m_batchVertices.size() * sizeof(ModernVertex);
      size_t roomVerts = 0u;
      if (curBytes + 3u * sizeof(ModernVertex) <= activeEnd) {
        roomVerts = (activeEnd - curBytes) / sizeof(ModernVertex);
      } else if (m_batchVertices.empty()) {
        // FlushBatch rotates region / orphans when upload exceeds active end.
        roomVerts = GetGeomVboRegionSize() / sizeof(ModernVertex);
      } else {
        FlushBatch(false);
        continue;
      }

      const uint32_t chunkTris = std::min<uint32_t>(
          numTris - triIdx,
          static_cast<uint32_t>(std::max<size_t>(1u, roomVerts / 3u)));
      const size_t oldSize = m_batchVertices.size();
      m_batchVertices.resize(oldSize + static_cast<size_t>(chunkTris) * 3u);
      ModernVertex* dst = m_batchVertices.data() + oldSize;
      const ModernVertex v0 = verts[0];
      uint32_t vIdx = triIdx + 1u;
      for (uint32_t k = 0; k < chunkTris; ++k, ++vIdx) {
        dst[0] = v0;
        dst[1] = verts[vIdx];
        dst[2] = verts[vIdx + 1u];
        dst += 3;
      }
      triIdx += chunkTris;
    }
  }

  if (__builtin_expect(m_activeRenderBuffer == 0u, 0)) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  } else if (__builtin_expect(m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

void OpenGLESBackend::DrawTriangleList(const ModernVertex* verts,
                                       uint32_t count) {
  if (!verts || count < 3u) return;
  const uint32_t numTris = count / 3u;
  if (numTris == 0u) return;

  std::lock_guard<std::mutex> lock(m_mutex);
  if (__builtin_expect(!m_initialized || !m_windowAttached, 0)) return;

  if (__builtin_expect(m_lfbStaging.IsDirty(), 0)) {
    FlushLFBToGPU_Locked();
  }
  if (__builtin_expect(m_cpuAuxShadow.IsLive(), 0)) {
    for (uint32_t t = 0u; t < numTris; ++t) {
      const uint32_t baseIdx = t * 3u;
      RecordAuxShadowTriangle_Locked(verts[baseIdx], verts[baseIdx + 1u],
                                     verts[baseIdx + 2u]);
    }
  }

  auto triIs2D = [](const ModernVertex& a, const ModernVertex& b,
                    const ModernVertex& c) {
    return (a.pos[3] == 1.0f && b.pos[3] == 1.0f && c.pos[3] == 1.0f);
  };
  const bool uniformIs2D = triIs2D(verts[0], verts[1], verts[2]);
  bool uniform = true;
  for (uint32_t t = 1u; t < numTris; ++t) {
    const ModernVertex* tri = verts + t * 3u;
    if (triIs2D(tri[0], tri[1], tri[2]) != uniformIs2D) {
      uniform = false;
      break;
    }
  }

  if (__builtin_expect(!uniform, 0)) {
    for (uint32_t t = 0u; t < numTris; ++t) {
      const ModernVertex* tri = verts + t * 3u;
      DrawTriangle_Locked(tri[0], tri[1], tri[2]);
    }
  } else {
    uint32_t triIdx = 0u;
    while (triIdx < numTris) {
      if (m_batchPrimitiveMode != BatchPrimitiveMode::Triangles ||
          m_batchIs2DGeometry != uniformIs2D) {
        if (m_batchPrimitiveMode != BatchPrimitiveMode::None) {
          FlushBatch(/*fromStateFlush=*/true);
        }
        m_batchPrimitiveMode = BatchPrimitiveMode::Triangles;
        m_batchIs2DGeometry = uniformIs2D;
      }

      const size_t activeEnd = GetGeomVboActiveEnd();
      const size_t curBytes =
          m_geomVBOOffset + m_batchVertices.size() * sizeof(ModernVertex);
      size_t roomVerts = 0u;
      if (curBytes + 3u * sizeof(ModernVertex) <= activeEnd) {
        roomVerts = (activeEnd - curBytes) / sizeof(ModernVertex);
      } else if (m_batchVertices.empty()) {
        roomVerts = GetGeomVboRegionSize() / sizeof(ModernVertex);
      } else {
        FlushBatch(false);
        continue;
      }

      const uint32_t chunkTris = std::min<uint32_t>(
          numTris - triIdx,
          static_cast<uint32_t>(std::max<size_t>(1u, roomVerts / 3u)));
      const size_t chunkVerts = static_cast<size_t>(chunkTris) * 3u;
      const size_t oldSize = m_batchVertices.size();
      m_batchVertices.resize(oldSize + chunkVerts);
      std::memcpy(m_batchVertices.data() + oldSize, verts + triIdx * 3u,
                  chunkVerts * sizeof(ModernVertex));
      triIdx += chunkTris;
    }
  }

  if (__builtin_expect(m_activeRenderBuffer == 0u, 0)) {
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/false,
                                   /*fromFrontPassDraw=*/true);
  } else if (__builtin_expect(m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

void OpenGLESBackend::SyncDepthState() {
  if (m_depthMode != 0) {  // GR_DEPTHBUFFER_DISABLE is 0
    if (m_cachedDepthTestEnabled != 1) {
      glEnable(GL_DEPTH_TEST);
      m_cachedDepthTestEnabled = 1;
    }

    static constexpr GLenum kDepthFuncs[8] = {
        GL_NEVER,   GL_LESS,     GL_EQUAL,  GL_LEQUAL,
        GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    const GLenum glDepthFuncVal =
        (m_depthCompareOp < 8u) ? kDepthFuncs[m_depthCompareOp] : GL_LESS;
    if (m_cachedDepthFunc != static_cast<uint32_t>(glDepthFuncVal)) {
      glDepthFunc(glDepthFuncVal);
      m_cachedDepthFunc = static_cast<uint32_t>(glDepthFuncVal);
    }
    const int8_t maskVal = m_depthMask ? 1 : 0;
    if (m_cachedDepthMask != maskVal) {
      glDepthMask(m_depthMask ? GL_TRUE : GL_FALSE);
      m_cachedDepthMask = maskVal;
    }
  } else {
    if (m_cachedDepthTestEnabled != 0) {
      glDisable(GL_DEPTH_TEST);
      m_cachedDepthTestEnabled = 0;
    }
    if (m_cachedDepthMask != 0) {
      glDepthMask(GL_FALSE);  // Explicitly disable depth writes when depth test
                              // is disabled!
      m_cachedDepthMask = 0;
    }
  }
}

static GLenum MapCompareOpGLES(uint32_t op) {
  switch (op) {
    case 0: return GL_NEVER;
    case 1: return GL_LESS;
    case 2: return GL_EQUAL;
    case 3: return GL_LEQUAL;
    case 4: return GL_GREATER;
    case 5: return GL_NOTEQUAL;
    case 6: return GL_GEQUAL;
    case 7: return GL_ALWAYS;
    default: return GL_ALWAYS;
  }
}

static GLenum MapStencilOpGLES(uint32_t op) {
  switch (op) {
    case 0: return GL_KEEP;
    case 1: return GL_ZERO;
    case 2: return GL_REPLACE;
    case 3: return GL_INCR;
    case 4: return GL_DECR;
    case 5: return GL_INVERT;
    case 6: return GL_INCR_WRAP;
    case 7: return GL_DECR_WRAP;
    default: return GL_KEEP;
  }
}

void OpenGLESBackend::SyncStencilStateGLES_Locked() {
  if (m_stencilEnabled) {
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(MapCompareOpGLES(m_stencilCompareOp),
                  static_cast<GLint>(m_stencilRef),
                  static_cast<GLuint>(m_stencilReadMask));
    glStencilMask(static_cast<GLuint>(m_stencilWriteMask));
    glStencilOp(MapStencilOpGLES(m_stencilFailOp),
                MapStencilOpGLES(m_stencilZFailOp),
                MapStencilOpGLES(m_stencilZPassOp));
  } else {
    glDisable(GL_STENCIL_TEST);
  }
}

#ifndef GL_SRC1_COLOR_EXT
#define GL_SRC1_COLOR_EXT 0x88F9
#endif
#ifndef GL_SRC1_ALPHA_EXT
#define GL_SRC1_ALPHA_EXT 0x8589
#endif
#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif
#ifndef GL_FUNC_SUBTRACT
#define GL_FUNC_SUBTRACT 0x800A
#endif
#ifndef GL_FUNC_REVERSE_SUBTRACT
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#endif

static GLenum MapBlendFactorGLES(uint32_t factor, bool isDest, bool isAlpha) {
  switch (factor) {
    case 0:
      return GL_ZERO;  // GR_BLEND_ZERO
    case 1:
      return GL_SRC_ALPHA;  // GR_BLEND_SRC_ALPHA
    case 2:
      return isDest ? GL_SRC_COLOR
                    : GL_DST_COLOR;  // 2 = GR_BLEND_SRC_COLOR (dest) /
                                     // GR_BLEND_DST_COLOR (src)
    case 3:
      return GL_DST_ALPHA;  // GR_BLEND_DST_ALPHA
    case 4:
      return GL_ONE;  // GR_BLEND_ONE
    case 5:
      return GL_ONE_MINUS_SRC_ALPHA;  // GR_BLEND_ONE_MINUS_SRC_ALPHA
    case 6:
      return isDest ? GL_ONE_MINUS_SRC_COLOR
                    : GL_ONE_MINUS_DST_COLOR;  // 6 = ONE_MINUS_SRC_COLOR (dest)
                                               // / ONE_MINUS_DST_COLOR (src)
    case 7:
      return GL_ONE_MINUS_DST_ALPHA;  // GR_BLEND_ONE_MINUS_DST_ALPHA
    case 8:
      return isDest ? GL_DST_COLOR : GL_SRC_COLOR;  // GR_BLEND_SAME_COLOR_EXT
    case 9:
      return isDest
                 ? GL_ONE_MINUS_DST_COLOR
                 : GL_ONE_MINUS_SRC_COLOR;  // GR_BLEND_ONE_MINUS_SAME_COLOR_EXT
    case 15:
      return isDest
                 ? (isAlpha ? GL_SRC1_ALPHA_EXT : GL_SRC1_COLOR_EXT)
                 : GL_SRC_ALPHA_SATURATE;  // 15 = GR_BLEND_PREFOG_COLOR (dest)
                                           // / GR_BLEND_ALPHA_SATURATE (src)
    default:
      return GL_ONE;
  }
}

static GLenum MapBlendOpGLES(uint32_t op) {
  switch (op) {
    case 1:
      return GL_FUNC_SUBTRACT;  // GR_BLEND_OP_SUB
    case 2:
      return GL_FUNC_REVERSE_SUBTRACT;  // GR_BLEND_OP_REVSUB
    case 0:
    default:
      return GL_FUNC_ADD;  // GR_BLEND_OP_ADD
  }
}

void OpenGLESBackend::ApplyBlendingGLES() {
  if (m_rgbSrcBlend == 4 && m_rgbDstBlend == 0 && m_rgbBlendOp == 0 &&
      m_alphaSrcBlend == 4 && m_alphaDstBlend == 0 &&
      m_alphaBlendOp == 0) {  // GR_BLEND_ONE & GR_BLEND_ZERO & ADD (disabled)
    if (m_cachedBlendEnabled != 0) {
      glDisable(GL_BLEND);
      m_cachedBlendEnabled = 0;
    }
  } else {
    if (m_cachedBlendEnabled != 1) {
      glEnable(GL_BLEND);
      m_cachedBlendEnabled = 1;
    }
    const uint32_t eqRgb =
        static_cast<uint32_t>(MapBlendOpGLES(m_rgbBlendOp));
    const uint32_t eqAlpha =
        static_cast<uint32_t>(MapBlendOpGLES(m_alphaBlendOp));
    if (m_cachedBlendEqRgb != eqRgb || m_cachedBlendEqAlpha != eqAlpha) {
      glBlendEquationSeparate(static_cast<GLenum>(eqRgb),
                              static_cast<GLenum>(eqAlpha));
      m_cachedBlendEqRgb = eqRgb;
      m_cachedBlendEqAlpha = eqAlpha;
    }
    const uint32_t srcRgb =
        static_cast<uint32_t>(MapBlendFactorGLES(m_rgbSrcBlend, false, false));
    const uint32_t dstRgb =
        static_cast<uint32_t>(MapBlendFactorGLES(m_rgbDstBlend, true, false));
    const uint32_t srcAlpha =
        static_cast<uint32_t>(MapBlendFactorGLES(m_alphaSrcBlend, false, true));
    const uint32_t dstAlpha =
        static_cast<uint32_t>(MapBlendFactorGLES(m_alphaDstBlend, true, true));
    if (m_cachedBlendSrcRgb != srcRgb || m_cachedBlendDstRgb != dstRgb ||
        m_cachedBlendSrcAlpha != srcAlpha ||
        m_cachedBlendDstAlpha != dstAlpha) {
      glBlendFuncSeparate(static_cast<GLenum>(srcRgb),
                          static_cast<GLenum>(dstRgb),
                          static_cast<GLenum>(srcAlpha),
                          static_cast<GLenum>(dstAlpha));
      m_cachedBlendSrcRgb = srcRgb;
      m_cachedBlendDstRgb = dstRgb;
      m_cachedBlendSrcAlpha = srcAlpha;
      m_cachedBlendDstAlpha = dstAlpha;
    }
  }
}

void OpenGLESBackend::ApplyColorMaskGLES() {
  glColorMask(m_colorMaskR ? GL_TRUE : GL_FALSE,
              m_colorMaskG ? GL_TRUE : GL_FALSE,
              m_colorMaskB ? GL_TRUE : GL_FALSE,
              m_colorMaskAlpha ? GL_TRUE : GL_FALSE);
}

void OpenGLESBackend::ApplyScissorGLES_Locked() {
  glEnable(GL_SCISSOR_TEST);

  // Offscreen FBOs are stored top-down (row 0 = Glide top row), so top-down
  // clip bounds [x0, x1) x [y0, y1) map directly to GL scissor coordinates.
  uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (!ComputeClipRectTopDown_Locked(x0, y0, x1, y1)) {
    glScissor(0, 0, 0, 0);
    return;
  }
  glScissor(static_cast<GLint>(x0), static_cast<GLint>(y0),
            static_cast<GLsizei>(x1 - x0), static_cast<GLsizei>(y1 - y0));
}

void OpenGLESBackend::SyncCullStateGLES_Locked() {
  GLIDE_LOG(DEBUG, "GLES",
            "SyncCullStateGLES: m_cullMode=" << m_cullMode << ", m_sstOrigin="
                                             << m_sstOrigin);
  if (m_cullMode == 0) {  // GR_CULL_DISABLE
    glDisable(GL_CULL_FACE);
    GLIDE_LOG(DEBUG, "GLES", "  glDisable(GL_CULL_FACE)");
  } else {
    glEnable(GL_CULL_FACE);
    GLint frontFace;
    if (m_sstOrigin == 0) {
      // Offscreen FBOs are stored top-down (ndcY = y/(H/2) - 1), which is
      // orientation-preserving with GL's +X right / +Y up NDC frame, so
      // positive Glide signed area maps directly to GL_CCW.
      frontFace = GL_CCW;
    } else {
      // GR_ORIGIN_LOWER_LEFT reflects Y (ndcY = 1 - y/(H/2)), flipping
      // positive Glide signed area to GL_CW.
      frontFace = GL_CW;
    }
    glFrontFace(frontFace);

    GLint cullFace;
    if (m_cullMode ==
        1) {  // GR_CULL_NEGATIVE (cull negative winding / CCW in Glide)
      cullFace = GL_BACK;  // Culls CCW under GL_CW, or CW under GL_CCW. Maps
                           // perfectly!
    } else {  // m_cullMode == 2: GR_CULL_POSITIVE (cull positive winding / CW
              // in Glide)
      cullFace = GL_FRONT;  // Culls CW under GL_CW, or CCW under GL_CCW. Maps
                            // perfectly!
    }
    glCullFace(cullFace);
    GLIDE_LOG(DEBUG, "GLES",
              "  glEnable(GL_CULL_FACE) | glFrontFace("
                  << (frontFace == GL_CCW ? "GL_CCW" : "GL_CW")
                  << ") | glCullFace("
                  << (cullFace == GL_BACK ? "GL_BACK" : "GL_FRONT") << ")");
  }
}

void OpenGLESBackend::ApplySampleMaskGLES_Locked() {
  if (!m_supportsSampleMask) return;
  const uint32_t fullMask =
      (m_msaaSamples >= 32) ? 0xFFFFFFFFu : ((1u << m_msaaSamples) - 1u);
  const uint32_t effMask = GetEffectiveSampleMask_Locked();
  if (m_msaaSamples > 1 && !ShouldUseSingleSampleFbo_Locked() &&
      effMask != fullMask) {
    glEnable(GL_SAMPLE_MASK);
    glSampleMaski(0, static_cast<GLbitfield>(effMask));
  } else {
    glDisable(GL_SAMPLE_MASK);
  }
}

void OpenGLESBackend::FlushBatch(bool fromStateFlush) {
  if (m_batchVertices.empty()) return;
  GLIDE_CPU_SCOPE(CpuBucket::Draw);
  if (!EnsureContextCurrent()) {
    m_batchVertices.clear();
    m_batchPrimitiveMode = BatchPrimitiveMode::None;
    return;
  }
  FlushPendingGlesTexDeletes_Locked();

  TelemetryManager::GetInstance().RecordDrawCall(fromStateFlush);

  // Synchronize MSAA <-> 1x color targets BEFORE binding the active draw FBO
  // (e.g., mid-frame GR_AA_MULTI_SAMPLE split-screen transition or LFB overlay).
  const uint32_t slot = GetActiveGpuSlot();
  const bool useSingle = ShouldUseSingleSampleFbo_Locked();
  if (m_msaaSamples > 1) {
    if (useSingle && m_msaaColorDirty[slot]) {
      ResolveMsaaToSingle_Locked(slot);
    } else if (!useSingle && m_singleSampleColorDirty[slot]) {
      CopySingleToMsaa_Locked(slot);
    }
  }

  const uint32_t vertexCount = static_cast<uint32_t>(m_batchVertices.size());
  const uint32_t firstVertex =
      UploadGeomVertices_Locked(m_batchVertices.data(), vertexCount);

  // Bind active offscreen headless FBO and configure viewport only when changed
  const uint32_t activeFbo = GetActiveGpuFbo();
  if (m_cachedBoundFbo != activeFbo) {
    glBindFramebuffer(GL_FRAMEBUFFER, activeFbo);
    m_cachedBoundFbo = activeFbo;
  }
  if (!m_cachedViewportValid) {
    glViewport(0, 0, m_headlessWidth, m_headlessHeight);
    m_cachedViewportValid = true;
  }

  // Select Early-Z (depthMode 0/1) or W-buffer/COMPARE_TO_BIAS (2/3/4) program
  // and bind only when changed.
  const uint32_t progIdx = SelectGeomProgramVariant(m_depthMode);
  const uint32_t activeProg = m_geomPrograms[progIdx];
  if (m_cachedBoundProgram != activeProg) {
    glUseProgram(activeProg);
    m_cachedBoundProgram = activeProg;
  }

  // Bind active textures and samplers to their texture units only when changed
  for (uint32_t tmu = 0; tmu < 2; ++tmu) {
    uint32_t addr = m_boundTexAddress[tmu];
    if (addr != 0xFFFFFFFF) {
      auto it = m_glesTextures[tmu].find(addr);
      if (it != m_glesTextures[tmu].end() && it->second && it->second->id != 0) {
        const uint32_t texId = it->second->id;
        if (m_cachedBoundTex[tmu] != texId) {
          if (m_cachedActiveTexUnit != tmu) {
            glActiveTexture(GL_TEXTURE0 + tmu);
            m_cachedActiveTexUnit = tmu;
          }
          glBindTexture(GL_TEXTURE_2D, texId);
          m_cachedBoundTex[tmu] = texId;
        }
        const uint32_t sampler = GetOrCreateGlesSampler_Locked(tmu);
        if (sampler != 0u && m_cachedBoundSampler[tmu] != sampler) {
          glBindSampler(tmu, sampler);
          m_cachedBoundSampler[tmu] = sampler;
        }
      }
    }
  }

  // Fine-grained lazy state synchronization (only touch dirty GL state &
  // uniforms; program-scoped dirty mask ensures inactive shader variants stay
  // synchronized across Early-Z <-> W-buffer transitions).
  if (m_is2DGeometry != m_batchIs2DGeometry) {
    m_is2DGeometry = m_batchIs2DGeometry;
    m_glesDirtyMask |= kGlesDirtyDepth;
  }
  if (m_glesDirtyMask != 0) {
    const uint32_t dirty = m_glesDirtyMask;
    m_glesProgDirtyMask[0] |= dirty;
    m_glesProgDirtyMask[1] |= dirty;

    if (dirty & kGlesDirtyDepth) SyncDepthState();
    if (dirty & kGlesDirtyStencil) SyncStencilStateGLES_Locked();
    if (dirty & kGlesDirtyBlend) ApplyBlendingGLES();
    if (dirty & kGlesDirtyScissor) ApplyScissorGLES_Locked();
    if (dirty & kGlesDirtyCull) SyncCullStateGLES_Locked();
    if (dirty & kGlesDirtyColorMask) ApplyColorMaskGLES();
    if (dirty & kGlesDirtySampleMask) ApplySampleMaskGLES_Locked();
    m_glesDirtyMask = 0;
    m_stateCacheDirty = false;
  }
  if (m_glesProgDirtyMask[progIdx] != 0) {
    PopulateUniforms(progIdx, m_glesProgDirtyMask[progIdx]);
    m_glesProgDirtyMask[progIdx] = 0;
  }

  // Bind geometry VAO only when changed
  if (m_cachedBoundVao != m_geomVAO) {
    glBindVertexArray(m_geomVAO);
    m_cachedBoundVao = m_geomVAO;
  }

  // Dispatch a single glDrawArrays call for the batch
  GLenum mode = GL_TRIANGLES;
  if (m_batchPrimitiveMode == BatchPrimitiveMode::Points) {
    mode = GL_POINTS;
  } else if (m_batchPrimitiveMode == BatchPrimitiveMode::Lines) {
    mode = GL_LINES;
  }

  // Invalidate cached CPU LFB readback for the target buffer on 3D draw.
  m_lfbReadCacheValid[(m_activeRenderBuffer == 0u) ? 0u : 1u] = false;
  BumpLfbReadGen_Locked(m_activeRenderBuffer);
  if (m_depthMode != 0 && m_depthMask) {
    m_auxDepthShadowValid = false;
    BumpLfbReadGen_Locked(kLfbBufferAux);
    if (m_msaaSamples > 1 && m_msaaFBOs[0] != 0) {
      m_msaaDepthDirty = !useSingle;
    }
  }

  if (m_depthMode == 3u || m_depthMode == 4u) {
    // Two-pass GR_DEPTHBUFFER_{Z,W}BUFFER_COMPARE_TO_BIAS via depth/stencil
    // bit 0x80 (works identically on 1x and MSAA GL_DEPTH24_STENCIL8!).
    if (!m_stencilEnabled) {
      glStencilMask(0x80u);
      glClearStencil(0);
      glClear(GL_STENCIL_BUFFER_BIT);
    }
    const float biasNorm = DecodeAuxDepth16ToNorm(
        static_cast<uint16_t>(m_depthBiasLevel), m_depthMode, m_depthNear,
        m_depthFar);
    // Pass 1: probe biasNorm against existing depth buffer -> stamp bit 0x80
    const auto& u = m_geomUniforms[progIdx];
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(MapCompareOpGLES(m_depthCompareOp));
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x80u);
    glStencilFunc(GL_ALWAYS, 0x80, 0x80u);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    if (u.uDepthBufferMode != -1) glUniform1i(u.uDepthBufferMode, 5);
    if (u.uDepthBias != -1) glUniform1f(u.uDepthBias, biasNorm);
    glDrawArrays(mode, firstVertex, vertexCount);

    // Pass 2: draw color + true Z/W depth where bit 0x80 is set, clearing it
    ApplyColorMaskGLES();
    glDepthFunc(GL_ALWAYS);
    glDepthMask(m_depthMask ? GL_TRUE : GL_FALSE);
    glStencilFunc(GL_EQUAL, 0x80, 0x80u);
    glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
    if (u.uDepthBufferMode != -1) {
      glUniform1i(u.uDepthBufferMode, static_cast<GLint>(m_depthMode));
    }
    if (u.uDepthBias != -1) {
      glUniform1f(u.uDepthBias,
                  static_cast<float>(m_depthBiasLevel) / 65535.0f);
    }
    glDrawArrays(mode, firstVertex, vertexCount);

    // Pass 1/2 bypassed the GL depth and uniform caches; invalidate before
    // restoring normal depth state so cached shadows stay coherent.
    m_cachedDepthTestEnabled = -1;
    m_cachedDepthFunc = kInvalidGlHandle;
    m_cachedDepthMask = -1;
    m_cachedUniforms[progIdx].depthBufferMode = 0xFFFFFFFFu;
    m_cachedUniforms[progIdx].depthBiasValid = false;
    SyncDepthState();
    SyncStencilStateGLES_Locked();
    m_glesDirtyMask |= kGlesDirtyDepth | kGlesDirtyStencil | kGlesDirtyColorMask;
  } else {
    glDrawArrays(mode, firstVertex, vertexCount);
  }

  if (m_msaaSamples > 1 && GetColorWriteMask4() != 0) {
    if (useSingle) {
      m_singleSampleColorDirty[slot] = true;
      m_msaaColorDirty[slot] = false;
    } else {
      m_msaaColorDirty[slot] = true;
      m_singleSampleColorDirty[slot] = false;
    }
  }

  // Statistics tracking
  if (m_batchPrimitiveMode == BatchPrimitiveMode::Triangles) {
    GLIDE_INCREMENT_TRIANGLES_DRAWN(vertexCount / 3);
  }

  // Clear CPU-side accumulated vertices and reset batch mode
  m_batchVertices.clear();
  m_batchPrimitiveMode = BatchPrimitiveMode::None;

  checkGLError("FlushBatch");
  if (__builtin_expect(fromStateFlush && m_frontPacer.NeedsPresent(), 0)) {
    ReleaseFrontPresentContext_Locked();
  }
}

}  // namespace GlideWrapper
