#include "OpenGLESBackend.h"
#include "OpenGLESInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "core/Logger.h"
#include "core/SimdKernels.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"

namespace GlideWrapper {

bool OpenGLESBackend::Initialize(const WrapperConfig& config) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_initialized) return true;

  GLIDE_LOG(INFO, "GLES", "Initializing OpenGL ES 3.2 staging context...");
  m_config = config;
  m_msaaSamples = config.msaaSamples;

  uint32_t vboSizeMb = (m_config.glesVboSizeMb > 0) ? m_config.glesVboSizeMb : 8;
  m_geomVBOSizeConfigured = static_cast<size_t>(vboSizeMb) * 1024 * 1024;
  GLIDE_LOG(INFO, "GLES",
            "Configured GLES Geometry VBO size to "
                << vboSizeMb << " MB (" << m_geomVBOSizeConfigured
                << " bytes)");

  m_initialized = true;
  return true;
}

void OpenGLESBackend::Shutdown() {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized) return;

  GLIDE_LOG(INFO, "GLES", "Shutting down OpenGL ES 3.2 staging context.");
  DetachWindow_Locked(lock);
  m_initialized = false;
}

void OpenGLESBackend::ResetState() {
  std::unique_lock<std::mutex> lock(m_mutex);
  ResetState_Locked();
  lock.unlock();
  TextureManager::GetInstance().InvalidateBackendUploads();
}

void OpenGLESBackend::InvalidateGlBindingCache() {
  m_cachedBoundFbo = kInvalidGlHandle;
  m_cachedBoundProgram = kInvalidGlHandle;
  m_cachedBoundVao = kInvalidGlHandle;
  m_cachedBoundVbo = kInvalidGlHandle;
  m_cachedBoundTex[0] = kInvalidGlHandle;
  m_cachedBoundTex[1] = kInvalidGlHandle;
  m_cachedBoundSampler[0] = kInvalidGlHandle;
  m_cachedBoundSampler[1] = kInvalidGlHandle;
  m_cachedActiveTexUnit = kInvalidGlHandle;
  m_cachedViewportValid = false;
  m_cachedDepthTestEnabled = -1;
  m_cachedDepthFunc = kInvalidGlHandle;
  m_cachedDepthMask = -1;
  m_cachedBlendEnabled = -1;
  m_cachedBlendEqRgb = kInvalidGlHandle;
  m_cachedBlendEqAlpha = kInvalidGlHandle;
  m_cachedBlendSrcRgb = kInvalidGlHandle;
  m_cachedBlendDstRgb = kInvalidGlHandle;
  m_cachedBlendSrcAlpha = kInvalidGlHandle;
  m_cachedBlendDstAlpha = kInvalidGlHandle;
}

void OpenGLESBackend::ResetState_Locked() {
  GlideStateTracker::ResetState_Locked();
  m_lfbStaging.ResetPendingAndDirty();
  m_lfbReadCacheValid[0] = false;
  m_lfbReadCacheValid[1] = false;
  m_auxDepthShadowValid = false;
  m_cpuAuxShadow.Reset();
  m_msaaDepthDirty = false;
  m_frontPacer.Reset();
  m_frontFlushTimer.Clear();
  m_contextBoundValid = false;
  if (m_geomVBOMappedPtr == nullptr) {
    m_geomVBOOffset = 0;
  }
  m_geomVboNeedsOrphan = true;
  m_gammaCorrectionValue = 1.0f;
  m_useGammaLut = false;
  const bool hasGlesTextures =
      !m_glesTextures[0].empty() || !m_glesTextures[1].empty() ||
      !m_glesIdleNodes.empty() || !m_pendingDeleteGlesTexIds.empty();
  if (hasGlesTextures && m_windowAttached) {
    ScopedFrontContextRelease releaseGuard{*this};
    const bool deleteGlObjects = EnsureContextCurrent();
    ClearAllGlesTextures_Locked(deleteGlObjects);
  } else {
    ClearAllGlesTextures_Locked(false);
  }
  m_batchVertices.clear();
  m_batchPrimitiveMode = BatchPrimitiveMode::None;
  m_glesDirtyMask = kGlesDirtyAll;
  for (uint32_t i = 0; i < kGeomProgCount; ++i) {
    m_glesProgDirtyMask[i] = kGlesDirtyAll;
    m_cachedUniforms[i].Reset();
  }
  InvalidateGlBindingCache();
}


void OpenGLESBackend::PollEvents() {
  std::lock_guard<std::mutex> lock(m_mutex);
  // Safe no-op in Headless, X11Child, and WaylandSubsurface modes; throttled
  // SDL event pumping in StandaloneSDL2 mode.
  m_surfaceHost.PollEvents(/*force=*/false);
}

void OpenGLESBackend::SstIdle() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_initialized && m_windowAttached && EnsureContextCurrent()) {
    FlushBatch();
    // Blocks the host CPU until all GLES commands and drawing dispatches
    // have been fully processed by the hardware GPU!
    glFinish();
    if (m_frontPacer.NeedsPresent()) {
      ReleaseFrontPresentContext_Locked();
    }
  }
}

void* OpenGLESBackend::GetLfbWritePtr() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached) return nullptr;
  m_lfbReadCacheValid[0] = false;
  m_lfbReadCacheValid[1] = false;
  BumpLfbReadGen_Locked(0u);
  BumpLfbReadGen_Locked(1u);
  return m_lfbStaging.GetWritePtr(m_activeRenderBuffer);
}

uint64_t OpenGLESBackend::GetLfbReadGeneration(uint32_t buffer) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached) return 0u;
  const uint32_t slot = LfbGenSlot(buffer);
  if (!m_batchVertices.empty()) {
    const bool touchesBuffer =
        (slot == 2u) ? (m_depthMode != 0u && m_depthMask)
                     : (slot == ((m_activeRenderBuffer == 0u) ? 0u : 1u));
    if (touchesBuffer) return 0u;
  }
  return m_lfbReadGen[slot];
}

const void* OpenGLESBackend::AcquireDirectLfbReadPtr(
    uint32_t buffer, uint32_t origin, uint32_t pixelSize,
    uint32_t minStridePixels, uint32_t& outStrideBytes) {
  outStrideBytes = 0u;
  if (buffer != kLfbBufferAux || origin != 0u || pixelSize != 2u) {
    return nullptr;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached || !m_cpuAuxShadow.IsLive()) {
    return nullptr;
  }
  if (m_cpuAuxShadow.GetStridePixels() < minStridePixels ||
      m_cpuAuxShadow.GetBufferPtr() == nullptr) {
    return nullptr;
  }
  m_cpuAuxShadow.NoteAuxReadAccess();
  m_cpuAuxShadow.FlushPending();
  outStrideBytes = m_cpuAuxShadow.GetStrideBytes();
  return m_cpuAuxShadow.GetBufferPtr();
}


bool OpenGLESBackend::InitLfbDepthProgram_Locked() {
  if (m_glLfbDepthProgram != 0) return true;
  const char* depthFs = R"(#version 300 es
precision highp float;
in vec2 fragTex;
uniform sampler2D uTex;
void main() {
    vec4 t = texture(uTex, fragTex);
    if (t.a < 0.5) discard;
    float r = floor(t.r * 255.0 + 0.5);
    float g = floor(t.g * 255.0 + 0.5);
    float b = floor(t.b * 255.0 + 0.5);
    gl_FragDepth = clamp((r * 65536.0 + g * 256.0 + b) / 16777215.0, 0.0, 1.0);
}
)";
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
      glGetShaderInfoLog(s, 512, nullptr, log);
      GLIDE_LOG(WARN, "GLES", "LFB depth shader compile failed: " << log);
      glDeleteShader(s);
      return 0;
    }
    return s;
  };
  GLuint vs = compile(GL_VERTEX_SHADER, vsSource);
  GLuint fs = compile(GL_FRAGMENT_SHADER, depthFs);
  if (!vs || !fs) {
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return false;
  }
  m_glLfbDepthProgram = glCreateProgram();
  glAttachShader(m_glLfbDepthProgram, vs);
  glAttachShader(m_glLfbDepthProgram, fs);
  glLinkProgram(m_glLfbDepthProgram);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint linked = 0;
  glGetProgramiv(m_glLfbDepthProgram, GL_LINK_STATUS, &linked);
  if (!linked) {
    glDeleteProgram(m_glLfbDepthProgram);
    m_glLfbDepthProgram = 0;
    return false;
  }
  m_uDepthQuadTexLoc = glGetUniformLocation(m_glLfbDepthProgram, "uTex");
  m_uDepthQuadFlipYLoc = glGetUniformLocation(m_glLfbDepthProgram, "uFlipY");
  glUseProgram(m_glLfbDepthProgram);
  if (m_uDepthQuadTexLoc != -1) glUniform1i(m_uDepthQuadTexLoc, 0);
  glUseProgram(0);
  return true;
}

bool OpenGLESBackend::WriteAuxDepthLFB_Locked(
    uint32_t dstX, uint32_t dstY, uint32_t srcWidth, uint32_t srcHeight,
    int32_t srcStride, const void* srcData, const void* refData) {
  if (!srcData || m_headlessWidth == 0 || m_headlessHeight == 0) return false;
  if (dstX >= m_headlessWidth || dstY >= m_headlessHeight || srcWidth == 0 ||
      srcHeight == 0) {
    return true;
  }
  if (!EnsureContextCurrent()) return false;
  FlushBatch();

  const uint32_t copyW = std::min(srcWidth, m_headlessWidth - dstX);
  const uint32_t copyH = std::min(srcHeight, m_headlessHeight - dstY);
  const size_t totalPx =
      static_cast<size_t>(m_headlessWidth) * m_headlessHeight;
  if (m_auxDepthShadow16.size() != totalPx) {
    m_auxDepthShadow16.assign(totalPx, 0xFFFFu);
  }
  const size_t bandPixels = static_cast<size_t>(m_headlessWidth) * copyH;
  if (m_auxDepthScratch.size() < bandPixels) {
    m_auxDepthScratch.resize(bandPixels);
  }
  std::memset(m_auxDepthScratch.data(), 0, bandPixels * sizeof(uint32_t));

  const auto* inBase = reinterpret_cast<const uint8_t*>(srcData);
  const auto* refBase = reinterpret_cast<const uint8_t*>(refData);
  uint32_t modified = 0;
  for (uint32_t y = 0; y < copyH; ++y) {
    const auto* rowIn = reinterpret_cast<const uint16_t*>(
        inBase + static_cast<std::ptrdiff_t>(y) * srcStride);
    const auto* rowRef =
        refBase ? reinterpret_cast<const uint16_t*>(
                      refBase + static_cast<std::ptrdiff_t>(y) * srcStride)
                : nullptr;
    uint32_t* dstRow =
        m_auxDepthScratch.data() + static_cast<size_t>(y) * m_headlessWidth;
    uint16_t* shadowRow =
        m_auxDepthShadow16.data() + static_cast<size_t>(dstY + y) * m_headlessWidth;
    for (uint32_t x = 0; x < copyW; ++x) {
      const uint16_t d16 = rowIn[x];
      if (rowRef && d16 == rowRef[x]) continue;
      shadowRow[dstX + x] = d16;
      const float dNorm = DecodeAuxDepth16ToNorm(
          d16, m_depthMode, GetEffectiveWDepthNear(), GetEffectiveWDepthFar());
      const uint32_t u24 = std::min(
          kDepth24MaxU32, static_cast<uint32_t>(dNorm * kDepth24MaxF + 0.5f));
      // GL_RGBA/GL_UNSIGNED_BYTE little-endian bytes: [0]=R, [1]=G, [2]=B, [3]=A
      const uint32_t r = (u24 >> 16u) & 0xFFu;
      const uint32_t g = (u24 >> 8u) & 0xFFu;
      const uint32_t b = u24 & 0xFFu;
      dstRow[dstX + x] = (0xFFu << 24u) | (b << 16u) | (g << 8u) | r;
      ++modified;
    }
  }
  if (modified == 0) return true;
  if (m_cpuAuxShadow.IsLive()) {
    m_cpuAuxShadow.WriteMaskedRegion(
        dstX, dstY, copyW, copyH, srcStride,
        reinterpret_cast<const uint16_t*>(srcData),
        reinterpret_cast<const uint16_t*>(refData));
  }
  const bool coversFullUnmasked =
      (dstX == 0u && dstY == 0u && copyW == m_headlessWidth &&
       copyH == m_headlessHeight && refData == nullptr);
  if (coversFullUnmasked) {
    m_auxDepthShadowValid = true;
    m_msaaDepthDirty = false;
  }

  if (!InitLfbDepthProgram_Locked()) return false;

  if (m_glLfbOverlayTex == 0 || m_glLfbOverlayWidth != m_headlessWidth ||
      m_glLfbOverlayHeight != m_headlessHeight) {
    if (m_glLfbOverlayTex == 0) glGenTextures(1, &m_glLfbOverlayTex);
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, 0);
    glBindTexture(GL_TEXTURE_2D, m_glLfbOverlayTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
                 static_cast<GLsizei>(m_headlessWidth),
                 static_cast<GLsizei>(m_headlessHeight), 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    m_glLfbOverlayWidth = m_headlessWidth;
    m_glLfbOverlayHeight = m_headlessHeight;
  }

  GLint prevFBO = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
  glActiveTexture(GL_TEXTURE0);
  glBindSampler(0, 0);
  glBindTexture(GL_TEXTURE_2D, m_glLfbOverlayTex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, static_cast<GLint>(dstY),
                  static_cast<GLsizei>(m_headlessWidth),
                  static_cast<GLsizei>(copyH), GL_RGBA, GL_UNSIGNED_BYTE,
                  m_auxDepthScratch.data());

  auto emitPass = [&](GLuint fbo) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
               static_cast<GLsizei>(m_headlessHeight));
    glEnable(GL_SCISSOR_TEST);
    glScissor(static_cast<GLint>(dstX), static_cast<GLint>(dstY),
              static_cast<GLsizei>(copyW), static_cast<GLsizei>(copyH));
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_ALWAYS);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    if (m_supportsSampleMask) glDisable(GL_SAMPLE_MASK);
    glUseProgram(m_glLfbDepthProgram);
    if (m_uDepthQuadFlipYLoc != -1) glUniform1i(m_uDepthQuadFlipYLoc, 0);
    glBindVertexArray(m_glVAO);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  };

  emitPass(m_headlessFBOs[0]);
  if (m_msaaSamples > 1 && m_msaaFBOs[0] != 0) {
    emitPass(m_msaaFBOs[0]);
  }
  BumpLfbReadGen_Locked(kLfbBufferAux);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
  InvalidateGlBindingCache();
  m_glesDirtyMask |= kGlesDirtyScissor | kGlesDirtyColorMask | kGlesDirtyDepth |
                     kGlesDirtyStencil | kGlesDirtyCull | kGlesDirtyBlend |
                     kGlesDirtySampleMask;
  return true;
}


bool OpenGLESBackend::WriteLFB(uint32_t buffer, uint32_t dstX, uint32_t dstY,
                               uint32_t srcWidth, uint32_t srcHeight,
                               int32_t srcStride, uint32_t srcFmt,
                               const void* srcData, const void* refData,
                               const LfbPipelineConfig& config) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ScopedFrontContextRelease releaseGuard{*this};
  if (!m_initialized || !m_windowAttached) return false;

  if (buffer == kLfbBufferAux || srcFmt == kLfbSrcFmtZa16) {
    const bool depthOk = WriteAuxDepthLFB_Locked(
        dstX, dstY, srcWidth, srcHeight, srcStride, srcData, refData);
    if (m_frontPacer.NeedsPresent()) {
      ReleaseFrontPresentContext_Locked();
    }
    return depthOk;
  }

  const uint32_t logicalSlot = (buffer == 0u) ? 0u : 1u;
  bool ok = false;

  // Fast path: opaque LFB writes and GPU-representable blended overlays
  // composite directly onto the GPU FBO via a single blended quad with ZERO
  // GPU readback stalls, preserving any 3D geometry underneath!
  // Internal lossless RGBA8888 restore (srcFmt == 0x100u) uses full-buffer upload
  // to preserve all 4 channels (including alpha) verbatim.
  CpuLfbStaging::OverlayBlendMode overlayMode =
      CpuLfbStaging::OverlayBlendMode::AlphaOver;
  if (srcFmt != 0x100u &&
      CpuLfbStaging::ResolveOverlayBlendMode(config, overlayMode)) {
    if (m_lfbStaging.IsFullBufferDirty(buffer) ||
        (m_lfbStaging.IsOverlayDirty(buffer) &&
         m_lfbStaging.GetOverlayBlendMode(buffer) != overlayMode)) {
      FlushLFBToGPU_Locked();
    }
    {
      GLIDE_LFB_STAGE_SCOPE(LfbSubStage::WriteStage);
      ok = m_lfbStaging.WriteOverlayLFB(buffer, dstX, dstY, srcWidth, srcHeight,
                                        srcStride, srcFmt, srcData, refData,
                                        config, m_pixelFormatOverride);
    }
  } else {
    // Fallback for exotic LFB blend modes: snapshot the current GPU FBO into
    // CpuLfbStaging once so CPU blending sees the 3D scene.
    if (!m_batchVertices.empty() && EnsureContextCurrent()) {
      FlushBatch();
    }
    if (m_lfbStaging.IsOverlayDirty(buffer)) {
      FlushLFBToGPU_Locked();
    }
    if (!m_lfbReadCacheValid[logicalSlot] &&
        !m_lfbStaging.IsFullBufferDirty(buffer) && EnsureContextCurrent()) {
      FlushBatch();
      FlushLFBToGPU_Locked();
      const uint32_t readSlot = (buffer == 0) ? 1u : 0u;
      ResolveMsaaToSingle_Locked(readSlot);
      if (void* readDst = m_lfbStaging.PrepareBufferForGpuReadback(buffer)) {
        GLint prevFBO = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
        const GLuint fboToRead = m_headlessFBOs[readSlot];
        glBindFramebuffer(GL_FRAMEBUFFER, fboToRead);
        glReadPixels(0, 0, m_headlessWidth, m_headlessHeight, GL_RGBA,
                     GL_UNSIGNED_BYTE, readDst);
        auto* dest = reinterpret_cast<uint32_t*>(readDst);
        GetSimdKernels().SwapRB32(
            dest, dest, static_cast<size_t>(m_headlessWidth) * m_headlessHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
        InvalidateGlBindingCache();
        m_lfbReadCacheValid[logicalSlot] = true;
      }
    }
    {
      GLIDE_LFB_STAGE_SCOPE(LfbSubStage::WriteStage);
      ok = m_lfbStaging.WriteLFB(buffer, dstX, dstY, srcWidth, srcHeight,
                                 srcStride, srcFmt, srcData, refData, config,
                                 m_pixelFormatOverride);
    }
  }

  if (ok) {
    BumpLfbReadGen_Locked(logicalSlot);
  }

  if (ok && buffer == 0u &&
      m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Headless &&
      !m_config.forceNoWindow && !m_passthruSuspended) {
    const bool isFullFrame =
        (dstX == 0u && dstY == 0u && srcWidth >= m_headlessWidth &&
         srcHeight >= m_headlessHeight);
    NoteFrontBufferMutation_Locked(/*forceImmediate=*/isFullFrame);
  } else if (m_frontPacer.NeedsPresent()) {
    ReleaseFrontPresentContext_Locked();
  }
  return ok;
}

void OpenGLESBackend::FlushLFBToGPU_Locked() {
  if (!m_lfbStaging.IsDirty()) return;
  GLIDE_CPU_SCOPE(CpuBucket::Lfb);
  if (!EnsureContextCurrent()) return;

  // Flush any earlier batched 3D primitives BEFORE compositing pending CPU LFB
  // writes so interleaved DrawTriangle() -> WriteLFB() -> DrawLine() preserves
  // authentic submission order (matching VulkanBackend::FlushLFBToGPU_Locked).
  if (!m_batchVertices.empty()) {
    FlushBatch();
  }

  GLIDE_LFB_STAGE_SCOPE(LfbSubStage::FlushGpu);
  glActiveTexture(GL_TEXTURE0);

  // Mapping invariant (matching GetActiveGpuFbo() & ReadLFB()):
  //   logical 0 (GR_BUFFER_FRONTBUFFER) -> m_headlessFBOs[1] / m_fboTextures[1]
  //   logical 1 (GR_BUFFER_BACKBUFFER)  -> m_headlessFBOs[0] / m_fboTextures[0]
  const uint32_t gpuTextures[2] = {m_fboTextures[1], m_fboTextures[0]};
  const uint32_t gpuFbos[2] = {m_headlessFBOs[1], m_headlessFBOs[0]};

  // 1. Full-buffer upload path (GetLfbWritePtr or exotic blend fallback).
  if (m_lfbStaging.IsFullBufferDirty(0) || m_lfbStaging.IsFullBufferDirty(1)) {
    const size_t requiredPixels =
        static_cast<size_t>(m_headlessWidth) * m_headlessHeight;
    if (m_swizzleBuffer.size() < requiredPixels) {
      m_swizzleBuffer.resize(requiredPixels);
    }
    auto flushFullBuffer = [this](const uint8_t* cpuBufferData,
                                  uint32_t gpuTexture) {
      const auto* src = reinterpret_cast<const uint32_t*>(cpuBufferData);
      if (!src || m_swizzleBuffer.empty()) return;
      const size_t pixelCount =
          static_cast<size_t>(m_headlessWidth) * m_headlessHeight;
      // Offscreen FBOs are stored top-down (row 0 = top), so swizzle directly
      // without flipping rows.
      GetSimdKernels().SwapRB32(src, m_swizzleBuffer.data(), pixelCount);
      glBindTexture(GL_TEXTURE_2D, gpuTexture);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_headlessWidth, m_headlessHeight,
                      GL_RGBA, GL_UNSIGNED_BYTE, m_swizzleBuffer.data());
    };

    for (uint32_t buf = 0; buf < 2; ++buf) {
      if (m_lfbStaging.IsFullBufferDirty(buf)) {
        if (const uint8_t* data = m_lfbStaging.PrepareBufferForGpuUpload(buf)) {
          flushFullBuffer(data, gpuTextures[buf]);
          checkGLError("FlushLFBToGPU FullBuffer glTexSubImage2D");
          if (m_msaaSamples > 1) {
            const uint32_t slot = (buf == 0) ? 1u : 0u;
            m_singleSampleColorDirty[slot] = true;
            m_msaaColorDirty[slot] = false;
          }
        }
        m_lfbStaging.ClearBufferDirty(buf);
        m_lfbReadCacheValid[buf] = false;
        BumpLfbReadGen_Locked(buf);
      }
    }
  }

  // 2. Sparse alpha-masked overlay composite path (zero readback, preserves 3D!).
  if (m_lfbStaging.IsOverlayDirty(0) || m_lfbStaging.IsOverlayDirty(1)) {
    // Resolve any pending MSAA 3D content into the 1x target BEFORE compositing
    // the 2D LFB overlay on top of it.
    for (uint32_t buf = 0; buf < 2; ++buf) {
      if (m_lfbStaging.IsOverlayDirty(buf)) {
        const uint32_t slot = (buf == 0) ? 1u : 0u;
        ResolveMsaaToSingle_Locked(slot);
      }
    }
    if (m_glLfbOverlayTex == 0 || m_glLfbOverlayWidth != m_headlessWidth ||
        m_glLfbOverlayHeight != m_headlessHeight) {
      if (m_glLfbOverlayTex == 0) {
        glGenTextures(1, &m_glLfbOverlayTex);
      }
      glBindTexture(GL_TEXTURE_2D, m_glLfbOverlayTex);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
                   static_cast<GLsizei>(m_headlessWidth),
                   static_cast<GLsizei>(m_headlessHeight), 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, nullptr);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      m_glLfbOverlayWidth = m_headlessWidth;
      m_glLfbOverlayHeight = m_headlessHeight;
    }

    bool overlayStateBound = false;
    for (uint32_t buf = 0; buf < 2; ++buf) {
      const CpuLfbStaging::DirtyBand* bands = nullptr;
      size_t bandCount = 0;
      const uint32_t* overlay =
          m_lfbStaging.GetOverlayBandsForGpuUpload(buf, bands, bandCount);
      if (!overlay || !bands || bandCount == 0) continue;

      glActiveTexture(GL_TEXTURE0);
      glBindSampler(0, 0);
      glBindTexture(GL_TEXTURE_2D, m_glLfbOverlayTex);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

      // Upload ONLY the disjoint dirty row bands (skipping untouched rows).
      for (size_t bi = 0; bi < bandCount; ++bi) {
        const uint32_t minY = bands[bi].minY;
        const uint32_t maxY = bands[bi].maxY;
        if (minY > maxY || maxY >= m_headlessHeight) continue;

        const uint32_t numRows = maxY - minY + 1;
        const size_t bandPixels = static_cast<size_t>(numRows) * m_headlessWidth;
        if (m_swizzleBuffer.size() < bandPixels) {
          m_swizzleBuffer.resize(bandPixels);
        }

        // Offscreen FBOs are stored top-down (row 0 = top), so swizzle dirty
        // band [minY..maxY] directly without flipping rows.
        GetSimdKernels().SwapRB32(
            overlay + static_cast<size_t>(minY) * m_headlessWidth,
            m_swizzleBuffer.data(), bandPixels);

        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, static_cast<GLint>(minY),
                        static_cast<GLsizei>(m_headlessWidth),
                        static_cast<GLsizei>(numRows), GL_RGBA, GL_UNSIGNED_BYTE,
                        m_swizzleBuffer.data());
      }

      const auto overlayMode = m_lfbStaging.GetOverlayBlendMode(buf);
      glBindFramebuffer(GL_FRAMEBUFFER, gpuFbos[buf]);
      if (!overlayStateBound) {
        glViewport(0, 0, static_cast<GLsizei>(m_headlessWidth),
                   static_cast<GLsizei>(m_headlessHeight));
        glEnable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        if (m_supportsSampleMask) {
          glDisable(GL_SAMPLE_MASK);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
        glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
        glUseProgram(m_glProgram);
        if (m_uUseGammaLutLoc != -1) {
          glUniform1i(m_uUseGammaLutLoc, 0);
        }
        if (m_uPreserveAlphaLoc != -1) {
          glUniform1i(m_uPreserveAlphaLoc, 1);
        }
        if (m_uDiscardZeroAlphaLoc != -1) {
          glUniform1i(m_uDiscardZeroAlphaLoc, 1);
        }
        if (m_uFlipYLoc != -1) {
          glUniform1i(m_uFlipYLoc, 0);
        }
        glBindVertexArray(m_glVAO);
        overlayStateBound = true;
      }

      switch (overlayMode) {
        case CpuLfbStaging::OverlayBlendMode::Additive:
          glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
          break;
        case CpuLfbStaging::OverlayBlendMode::Multiply:
          glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ONE, GL_ZERO);
          break;
        case CpuLfbStaging::OverlayBlendMode::Screen:
          glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ZERO);
          break;
        case CpuLfbStaging::OverlayBlendMode::AlphaOver:
        default:
          glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                              GL_ONE_MINUS_SRC_ALPHA);
          break;
      }

      // Composite each dirty band tightly with scissor so untouched rows in
      // m_glLfbOverlayTex are never sampled.
      for (size_t bi = 0; bi < bandCount; ++bi) {
        const uint32_t minY = bands[bi].minY;
        const uint32_t maxY = bands[bi].maxY;
        if (minY > maxY || maxY >= m_headlessHeight) continue;
        const uint32_t numRows = maxY - minY + 1;
        glScissor(0, static_cast<GLint>(minY),
                  static_cast<GLsizei>(m_headlessWidth),
                  static_cast<GLsizei>(numRows));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      }

      m_lfbStaging.ClearOverlay(buf);
      m_lfbReadCacheValid[buf] = false;
      BumpLfbReadGen_Locked(buf);
      if (m_msaaSamples > 1) {
        const uint32_t slot = (buf == 0) ? 1u : 0u;
        m_singleSampleColorDirty[slot] = true;
        m_msaaColorDirty[slot] = false;
      }
      checkGLError("FlushLFBToGPU OverlayQuad");
    }

    // Mark modified fixed-function state dirty so the next 3D FlushBatch lazily
    // restores it without redundant GL calls at SwapBuffers time.
    m_glesDirtyMask |= kGlesDirtyScissor | kGlesDirtyColorMask |
                       kGlesDirtyDepth | kGlesDirtyStencil | kGlesDirtyCull |
                       kGlesDirtyBlend | kGlesDirtySampleMask;
  }

  InvalidateGlBindingCache();
}

bool OpenGLESBackend::InitDepthReadProgram_Locked() {
  if (m_glDepthReadProgram != 0) return true;
#if !defined(_WIN32)
  const char* depthReadFs = R"(#version 300 es
precision highp float;
precision highp int;
in vec2 fragTex;
uniform highp sampler2D uTex;
out vec4 outColor;
void main() {
    float d = clamp(texture(uTex, fragTex).r, 0.0, 1.0);
    if (d >= 1.0) {
        outColor = vec4(1.0, 1.0, 1.0, 1.0);
        return;
    }
    highp uint u24 = min(uint(d * 16777215.0 + 0.5), 16777215u);
    outColor = vec4(
        float((u24 >> 16u) & 0xFFu) / 255.0,
        float((u24 >> 8u) & 0xFFu) / 255.0,
        float(u24 & 0xFFu) / 255.0,
        1.0);
}
)";
  auto compile = [](GLenum type, const char* src) -> GLuint {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[512];
      glGetShaderInfoLog(s, 512, nullptr, log);
      GLIDE_LOG(WARN, "GLES", "Depth readback shader compile failed: " << log);
      glDeleteShader(s);
      return 0;
    }
    return s;
  };
  GLuint vs = compile(GL_VERTEX_SHADER, vsSource);
  GLuint fs = compile(GL_FRAGMENT_SHADER, depthReadFs);
  if (!vs || !fs) {
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return false;
  }
  m_glDepthReadProgram = glCreateProgram();
  glAttachShader(m_glDepthReadProgram, vs);
  glAttachShader(m_glDepthReadProgram, fs);
  glLinkProgram(m_glDepthReadProgram);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint linked = 0;
  glGetProgramiv(m_glDepthReadProgram, GL_LINK_STATUS, &linked);
  if (!linked) {
    glDeleteProgram(m_glDepthReadProgram);
    m_glDepthReadProgram = 0;
    return false;
  }
  m_uDepthReadTexLoc = glGetUniformLocation(m_glDepthReadProgram, "uTex");
  m_uDepthReadFlipYLoc = glGetUniformLocation(m_glDepthReadProgram, "uFlipY");
  glUseProgram(m_glDepthReadProgram);
  if (m_uDepthReadTexLoc != -1) glUniform1i(m_uDepthReadTexLoc, 0);
  glUseProgram(0);
  return true;
#else
  return false;
#endif
}

bool OpenGLESBackend::ReadbackAuxDepthToShadow_Locked() {
  if (m_headlessWidth == 0 || m_headlessHeight == 0) return false;
  if (!m_batchVertices.empty()) {
    FlushBatch();
  }

  const uint32_t w = m_headlessWidth;
  const uint32_t h = m_headlessHeight;
  const size_t totalPx = static_cast<size_t>(w) * h;
  if (m_auxDepthShadow16.size() != totalPx) {
    m_auxDepthShadow16.resize(totalPx);
  }

  GLint previousFBO = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);

  // If MSAA rendering wrote into m_msaaDepthRBO, resolve depth (nearest /
  // sample 0) into the single-sampled FBO attachment before readback.
  if (m_msaaSamples > 1 && m_msaaDepthDirty && m_msaaFBOs[0] != 0 &&
      m_headlessFBOs[0] != 0) {
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msaaFBOs[0]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_headlessFBOs[0]);
    glBlitFramebuffer(0, 0, static_cast<GLint>(w), static_cast<GLint>(h), 0, 0,
                      static_cast<GLint>(w), static_cast<GLint>(h),
                      GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    checkGLError("ReadbackAuxDepth glBlitFramebuffer");
    m_msaaDepthDirty = false;
    m_glesDirtyMask |= kGlesDirtyScissor;
  }

  const uint32_t depthMode = m_depthMode;
  const float depthNear = GetEffectiveWDepthNear();
  const float depthFar = GetEffectiveWDepthFar();

#if defined(_WIN32)
  if (m_auxDepthFloatScratch.size() < totalPx) {
    m_auxDepthFloatScratch.resize(totalPx);
  }
  {
    GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadGpuSync);
    glBindFramebuffer(GL_FRAMEBUFFER, m_headlessFBOs[0]);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h),
                 GL_DEPTH_COMPONENT, GL_FLOAT, m_auxDepthFloatScratch.data());
    checkGLError("ReadbackAuxDepth glReadPixels");
  }
  {
    GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadConvert);
    ConvertDepthToAux16_Float32(m_auxDepthFloatScratch.data(),
                                m_auxDepthShadow16.data(), totalPx, depthMode,
                                depthNear, depthFar);
    m_auxDepthShadowValid = true;
  }
#else
  if (m_sharedDepthTexture != 0 && InitDepthReadProgram_Locked()) {
    if (m_auxDepthScratch.size() < totalPx) {
      m_auxDepthScratch.resize(totalPx);
    }
    {
      GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadGpuSync);
      if (m_depthReadFbo == 0 || m_depthReadWidth != w ||
          m_depthReadHeight != h) {
        if (m_depthReadTex == 0) glGenTextures(1, &m_depthReadTex);
        glActiveTexture(GL_TEXTURE0);
        glBindSampler(0, 0);
        glBindTexture(GL_TEXTURE_2D, m_depthReadTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(w),
                     static_cast<GLsizei>(h), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     nullptr);
        if (m_depthReadFbo == 0) glGenFramebuffers(1, &m_depthReadFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_depthReadFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, m_depthReadTex, 0);
        m_depthReadWidth = w;
        m_depthReadHeight = h;
      }

      glBindFramebuffer(GL_FRAMEBUFFER, m_depthReadFbo);
      glViewport(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h));
      glDisable(GL_SCISSOR_TEST);
      glDisable(GL_DEPTH_TEST);
      glDisable(GL_STENCIL_TEST);
      glDepthMask(GL_FALSE);
      glDisable(GL_CULL_FACE);
      glDisable(GL_BLEND);
      if (m_supportsSampleMask) glDisable(GL_SAMPLE_MASK);
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

      glActiveTexture(GL_TEXTURE0);
      glBindSampler(0, 0);
      glBindTexture(GL_TEXTURE_2D, m_sharedDepthTexture);
      glUseProgram(m_glDepthReadProgram);
      if (m_uDepthReadFlipYLoc != -1) glUniform1i(m_uDepthReadFlipYLoc, 0);
      glBindVertexArray(m_glVAO);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      glBindTexture(GL_TEXTURE_2D, 0);

      glPixelStorei(GL_PACK_ALIGNMENT, 4);
      glReadPixels(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h),
                   GL_RGBA, GL_UNSIGNED_BYTE, m_auxDepthScratch.data());
      checkGLError("ReadbackAuxDepth GLES pack");
    }
    {
      GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadConvert);
      ConvertDepthToAux16_Rgba24(
          reinterpret_cast<const uint8_t*>(m_auxDepthScratch.data()),
          m_auxDepthShadow16.data(), totalPx, depthMode, depthNear, depthFar);
      m_auxDepthShadowValid = true;
    }
    m_glesDirtyMask |= kGlesDirtyScissor | kGlesDirtyColorMask |
                       kGlesDirtyDepth | kGlesDirtyStencil | kGlesDirtyCull |
                       kGlesDirtyBlend | kGlesDirtySampleMask;
  }
#endif

  glBindFramebuffer(GL_FRAMEBUFFER, previousFBO);
  InvalidateGlBindingCache();
  return m_auxDepthShadowValid;
}

bool OpenGLESBackend::ReadLFB(uint32_t buffer, uint32_t srcX, uint32_t srcY,
                              uint32_t srcWidth, uint32_t srcHeight,
                              uint32_t dstStride, void* dstData,
                              LfbReadFormat readFmt) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ScopedFrontContextRelease releaseGuard{*this};
  if (!m_initialized || !m_windowAttached || !EnsureContextCurrent()) {
    return false;
  }

  if (buffer == kLfbBufferAux) {
    if (!dstData || srcWidth == 0 || srcHeight == 0) return true;
    m_cpuAuxShadow.NoteAuxReadAccess();
    if (m_cpuAuxShadow.IsLive()) {
      m_cpuAuxShadow.FlushPending();
      m_cpuAuxShadow.CopyRegionTo(srcX, srcY, srcWidth, srcHeight, dstStride,
                                  dstData);
      return true;
    }
    // Flush any buffered 3D vertices BEFORE checking cache validity so newly
    // submitted triangles invalidate m_auxDepthShadowValid first.
    if (!m_batchVertices.empty()) {
      FlushBatch();
    }
    const size_t totalPx =
        static_cast<size_t>(m_headlessWidth) * m_headlessHeight;
    if (!m_auxDepthShadowValid || m_auxDepthShadow16.size() != totalPx) {
      (void)ReadbackAuxDepthToShadow_Locked();
    }
    auto* outBase = reinterpret_cast<uint8_t*>(dstData);
    const uint32_t copyW =
        (srcX < m_headlessWidth) ? std::min(srcWidth, m_headlessWidth - srcX) : 0u;
    const uint32_t copyH =
        (srcY < m_headlessHeight) ? std::min(srcHeight, m_headlessHeight - srcY) : 0u;
    for (uint32_t y = 0; y < copyH; ++y) {
      auto* rowOut = reinterpret_cast<uint16_t*>(
          outBase + static_cast<size_t>(y) * dstStride);
      if (m_auxDepthShadowValid && m_auxDepthShadow16.size() == totalPx) {
        const uint16_t* sRow = m_auxDepthShadow16.data() +
                               static_cast<size_t>(srcY + y) * m_headlessWidth;
        std::memcpy(rowOut, sRow + srcX, static_cast<size_t>(copyW) * sizeof(uint16_t));
      } else {
        std::fill_n(rowOut, copyW, static_cast<uint16_t>(0xFFFFu));
      }
    }
    return true;
  }

  // Flush any buffered 3D vertices BEFORE consulting the CPU readback cache
  // so newly drawn triangles always invalidate m_lfbReadCacheValid first!
  if (!m_batchVertices.empty()) {
    FlushBatch();
  }

  const uint32_t logicalSlot = (buffer == 0u) ? 0u : 1u;
  if (!m_lfbReadCacheValid[logicalSlot]) {
    // Flush any pending geometry batches before CPU readback!
    FlushBatch();

    // Flush any pending CPU LFB writes to the GPU first, ensuring they are
    // not obliterated by the subsequent glReadPixels readback!
    FlushLFBToGPU_Locked();

    // Resolve any pending MSAA draws into the 1x FBO before glReadPixels.
    const uint32_t readSlot = (buffer == 0) ? 1u : 0u;
    ResolveMsaaToSingle_Locked(readSlot);

    // --- STEP 1: GPU Readback Flush ---
    // Query the currently bound FBO to restore it at the end, preventing state
    // leakage!
    GLint previousFBO = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);

    // Bind the correct offscreen FBO based on the requested buffer (0 = FRONT, 1
    // = BACK)
    GLuint fboToRead = m_headlessFBOs[readSlot];
    glBindFramebuffer(GL_FRAMEBUFFER, fboToRead);

    // Resolve the lazily-allocated destination CPU buffer for the requested slot
    void* readDst = m_lfbStaging.PrepareBufferForGpuReadback(buffer);

    if (readDst) {
      // Read pixels as GL_RGBA (which contains our R/B swapped BGRA-ordered
      // pixels) GLES glReadPixels is synchronous and guarantees the GPU finishes
      // all rendering before returning!
      {
        GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadGpuSync);
        glReadPixels(0, 0, m_headlessWidth, m_headlessHeight, GL_RGBA,
                     GL_UNSIGNED_BYTE, readDst);
        checkGLError("ReadLFB glReadPixels");
      }

      // Convert RGBA from GPU glReadPixels to canonical 0xAARRGGBB (BGRA bytes).
      // Offscreen FBOs are stored top-down (row 0 = top), matching CpuLfbStaging.
      {
        GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadCopy);
        auto* dest = reinterpret_cast<uint32_t*>(readDst);
        GetSimdKernels().SwapRB32(
            dest, dest, static_cast<size_t>(m_headlessWidth) * m_headlessHeight);
      }
    }

    // Restore the previously bound framebuffer to prevent state leakage!
    glBindFramebuffer(GL_FRAMEBUFFER, previousFBO);
    InvalidateGlBindingCache();
    m_lfbReadCacheValid[logicalSlot] = true;
  }

  // --- STEP 2: Convert and copy to client ---
  {
    GLIDE_LFB_STAGE_SCOPE(LfbSubStage::ReadConvert);
    const bool dstIs32Bit = ResolveLfbReadIs32Bit(readFmt, srcWidth, dstStride);
    if (!m_lfbStaging.ReadRegionWithOverlay(buffer, srcX, srcY, srcWidth,
                                            srcHeight, dstStride, dstData,
                                            readFmt)) {
      return false;
    }

    // Swizzle 32-bit client output from canonical ARGB -> active GrColorFormat_t
    // (0=ARGB, 1=ABGR, 2=RGBA, 3=BGRA).
    if (m_pixelFormatOverride != 0 && dstData && srcWidth > 0 && dstIs32Bit) {
      auto* outBytes = reinterpret_cast<uint8_t*>(dstData);
      for (uint32_t y = 0; y < srcHeight; ++y) {
        auto* row32 = reinterpret_cast<uint32_t*>(outBytes + y * dstStride);
        for (uint32_t x = 0; x < srcWidth; ++x) {
          row32[x] = CanonicalArgbToGrColor(row32[x], m_pixelFormatOverride);
        }
      }
    }
  }
  return true;
}


void OpenGLESBackend::SetBlendState(uint32_t rgbSrcFactor,
                                    uint32_t rgbDstFactor,
                                    uint32_t alphaSrcFactor,
                                    uint32_t alphaDstFactor) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_rgbSrcBlend == rgbSrcFactor && m_rgbDstBlend == rgbDstFactor &&
      m_rgbBlendOp == 0u && m_alphaSrcBlend == alphaSrcFactor &&
      m_alphaDstBlend == alphaDstFactor && m_alphaBlendOp == 0u) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetBlendState_Locked(rgbSrcFactor, rgbDstFactor,
                                          alphaSrcFactor, alphaDstFactor);
  m_glesDirtyMask |= kGlesDirtyBlend;
}

void OpenGLESBackend::SetBlendStateExt(uint32_t rgbSrcFactor,
                                       uint32_t rgbDstFactor, uint32_t rgbOp,
                                       uint32_t alphaSrcFactor,
                                       uint32_t alphaDstFactor,
                                       uint32_t alphaOp) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t rOp = (rgbOp <= 2u) ? rgbOp : 0u;
  const uint32_t aOp = (alphaOp <= 2u) ? alphaOp : 0u;
  if (m_rgbSrcBlend == rgbSrcFactor && m_rgbDstBlend == rgbDstFactor &&
      m_rgbBlendOp == rOp && m_alphaSrcBlend == alphaSrcFactor &&
      m_alphaDstBlend == alphaDstFactor && m_alphaBlendOp == aOp) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetBlendStateExt_Locked(rgbSrcFactor, rgbDstFactor, rOp,
                                             alphaSrcFactor, alphaDstFactor,
                                             aOp);
  m_glesDirtyMask |= kGlesDirtyBlend;
}

void OpenGLESBackend::SetColorCombineExt(uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_extColorCombine == packed) return;
  FlushBatch(true);
  GlideStateTracker::SetColorCombineExt_Locked(packed);
  m_glesDirtyMask |= kGlesDirtyExtCombine;
}

void OpenGLESBackend::SetAlphaCombineExt(uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_extAlphaCombine == packed) return;
  FlushBatch(true);
  GlideStateTracker::SetAlphaCombineExt_Locked(packed);
  m_glesDirtyMask |= kGlesDirtyExtCombine;
}

void OpenGLESBackend::SetTexColorCombineExt(uint32_t tmu, uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || m_extTexColorCombine[tmu] == packed) return;
  FlushBatch(true);
  GlideStateTracker::SetTexColorCombineExt_Locked(tmu, packed);
  m_glesDirtyMask |= kGlesDirtyExtCombine;
}

void OpenGLESBackend::SetTexAlphaCombineExt(uint32_t tmu, uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || m_extTexAlphaCombine[tmu] == packed) return;
  FlushBatch(true);
  GlideStateTracker::SetTexAlphaCombineExt_Locked(tmu, packed);
  m_glesDirtyMask |= kGlesDirtyExtCombine;
}

void OpenGLESBackend::SetTmuConstantColor(uint32_t tmu, uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || m_tmuConstantColor[tmu] == color) return;
  FlushBatch(true);
  GlideStateTracker::SetTmuConstantColor_Locked(tmu, color);
  m_glesDirtyMask |= kGlesDirtyExtCombine;
}

void OpenGLESBackend::SetRenderBuffer(uint32_t target) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ScopedFrontContextRelease releaseGuard{*this};
  const uint32_t prevTarget = m_activeRenderBuffer;
  if (m_activeRenderBuffer == target) return;
  FlushBatch(true);
  GlideStateTracker::SetRenderBuffer_Locked(target);
  if (m_initialized && m_windowAttached && EnsureContextCurrent()) {
    const uint32_t activeFbo = GetActiveGpuFbo();
    glBindFramebuffer(GL_FRAMEBUFFER, activeFbo);
    m_cachedBoundFbo = activeFbo;
  } else {
    m_cachedBoundFbo = kInvalidGlHandle;
  }
  if (prevTarget == 0u && target != 0u && m_initialized && m_windowAttached &&
      m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Headless &&
      !m_config.forceNoWindow && !m_passthruSuspended) {
    const bool canUseAsyncThread = (m_useWgl || m_useDirectEgl);
    const auto d = m_frontPacer.OnFrontBufferPassEnd(
        std::chrono::steady_clock::now(), canUseAsyncThread);
    if (d.presentNow) {
      PresentFrontBufferGLES_Locked(/*fromTimer=*/false);
    } else if (canUseAsyncThread && d.armTimer) {
      ReleaseFrontPresentContext_Locked();
      m_frontFlushTimer.ArmEarlier(d.deadline);
    }
  }
}

void OpenGLESBackend::SetDepthRange(float nearVal, float farVal) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_depthNear == nearVal && m_depthFar == farVal) return;
  FlushBatch(true);
  m_auxDepthShadowValid = false;
  GlideStateTracker::SetDepthRange_Locked(nearVal, farVal);
  m_glesDirtyMask |= kGlesDirtyDepthRange;
}

void OpenGLESBackend::SetDitherMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_ditherMode == mode) return;
  FlushBatch(true);
  GlideStateTracker::SetDitherMode_Locked(mode);
  m_glesDirtyMask |= kGlesDirtyDitherStipple;
}

void OpenGLESBackend::SetStippleState(uint32_t mode, uint32_t pattern) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_stippleMode == mode && m_stipplePattern == pattern) return;
  FlushBatch(true);
  GlideStateTracker::SetStippleState_Locked(mode, pattern);
  m_glesDirtyMask |= kGlesDirtyDitherStipple;
}


void OpenGLESBackend::SetColorMask(bool rgb, bool alpha) {
  SetColorMaskExt(rgb, rgb, rgb, alpha);
}

void OpenGLESBackend::SetColorMaskExt(bool r, bool g, bool b, bool a) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_colorMaskR == r && m_colorMaskG == g && m_colorMaskB == b &&
      m_colorMaskAlpha == a) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetColorMaskExt_Locked(r, g, b, a);
  m_glesDirtyMask |= kGlesDirtyColorMask;
}

void OpenGLESBackend::SetAAMultiSample(bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_aaMultiSample == enabled) return;
  FlushBatch(true);
  GlideStateTracker::SetAAMultiSample_Locked(enabled);
  m_glesDirtyMask |= kGlesDirtySampleMask;
}

void OpenGLESBackend::SetTBufferWriteMask(uint32_t mask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_tbufferWriteMask == mask) return;
  FlushBatch(true);
  GlideStateTracker::SetTBufferWriteMask_Locked(mask);
  m_glesDirtyMask |= kGlesDirtySampleMask;
}

void OpenGLESBackend::SetStencilMode(bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_stencilEnabled == enabled) return;
  FlushBatch(true);
  GlideStateTracker::SetStencilMode_Locked(enabled);
  m_glesDirtyMask |= kGlesDirtyStencil;
}

void OpenGLESBackend::SetStencilFunc(uint32_t compareOp, uint8_t refVal,
                                     uint8_t readMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t op = compareOp & 0x7u;
  if (m_stencilCompareOp == op && m_stencilRef == refVal &&
      m_stencilReadMask == readMask) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetStencilFunc_Locked(op, refVal, readMask);
  m_glesDirtyMask |= kGlesDirtyStencil;
}

void OpenGLESBackend::SetStencilMask(uint8_t writeMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_stencilWriteMask == writeMask) return;
  FlushBatch(true);
  GlideStateTracker::SetStencilMask_Locked(writeMask);
  m_glesDirtyMask |= kGlesDirtyStencil;
}

void OpenGLESBackend::SetStencilOp(uint32_t failOp, uint32_t zFailOp,
                                   uint32_t zPassOp) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t f = failOp & 0x7u;
  const uint32_t zf = zFailOp & 0x7u;
  const uint32_t zp = zPassOp & 0x7u;
  if (m_stencilFailOp == f && m_stencilZFailOp == zf &&
      m_stencilZPassOp == zp) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetStencilOp_Locked(f, zf, zp);
  m_glesDirtyMask |= kGlesDirtyStencil;
}


void OpenGLESBackend::SetDepthState(uint32_t depthMode, uint32_t compareOp,
                                    bool depthMask, int32_t biasLevel) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_depthMode == depthMode && m_depthCompareOp == compareOp &&
      m_depthMask == depthMask && m_depthBiasLevel == biasLevel) {
    return;
  }
  FlushBatch(true);
  m_cpuAuxShadow.OnDepthModeChange(m_depthMode, depthMode);
  if (m_depthMode != depthMode) {
    m_auxDepthShadowValid = false;
  }
  GlideStateTracker::SetDepthState_Locked(depthMode, compareOp, depthMask, biasLevel);
  m_glesDirtyMask |= kGlesDirtyDepth;
}

void OpenGLESBackend::SetCullState(uint32_t cullMode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_cullMode == cullMode) return;
  FlushBatch(true);
  GlideStateTracker::SetCullState_Locked(cullMode);
  m_glesDirtyMask |= kGlesDirtyCull;
}

void OpenGLESBackend::SetAlphaTestState(uint32_t compareOp, uint32_t refVal) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_alphaTestOp == compareOp && m_alphaTestRefVal == refVal) return;
  FlushBatch(true);
  GlideStateTracker::SetAlphaTestState_Locked(compareOp, refVal);
  m_glesDirtyMask |= kGlesDirtyAlphaTest;
}

void OpenGLESBackend::SetSstOrigin(uint32_t origin) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_sstOrigin == origin) return;
  FlushBatch(true);
  GlideStateTracker::SetSstOrigin_Locked(origin);
  m_glesDirtyMask |=
      (kGlesDirtyViewportAndOrigin | kGlesDirtyScissor | kGlesDirtyCull);
}

void OpenGLESBackend::SetClipWindow(uint32_t minX, uint32_t minY, uint32_t maxX,
                                    uint32_t maxY) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_clipMinX == minX && m_clipMinY == minY && m_clipMaxX == maxX &&
      m_clipMaxY == maxY) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetClipWindow_Locked(minX, minY, maxX, maxY);
  m_glesDirtyMask |= kGlesDirtyScissor;
}

void OpenGLESBackend::SetConstantColor(uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_constantColor == color) return;
  FlushBatch(true);
  GlideStateTracker::SetConstantColor_Locked(color);
  m_glesDirtyMask |= kGlesDirtyConstantColor;
}

void OpenGLESBackend::SetPixelFormat(uint32_t format) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_pixelFormatOverride == format) return;
  FlushBatch(true);
  GlideStateTracker::SetPixelFormat_Locked(format);
  m_glesDirtyMask |= (kGlesDirtyConstantColor | kGlesDirtyChromakey |
                      kGlesDirtyFogModeAndColor | kGlesDirtyTexChromakey |
                      kGlesDirtyExtCombine);
}

void OpenGLESBackend::SetCombinerMode(uint32_t colorFunc, uint32_t colorFactor,
                                      uint32_t colorLocal, uint32_t colorOther,
                                      bool colorInvert, uint32_t alphaFunc,
                                      uint32_t alphaFactor, uint32_t alphaLocal,
                                      uint32_t alphaOther, bool alphaInvert) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_colorCombinerFunc == colorFunc &&
      m_colorCombinerFactor == colorFactor &&
      m_colorCombinerLocal == colorLocal &&
      m_colorCombinerOther == colorOther &&
      m_colorCombinerInvert == colorInvert &&
      m_alphaCombinerFunc == alphaFunc &&
      m_alphaCombinerFactor == alphaFactor &&
      m_alphaCombinerLocal == alphaLocal &&
      m_alphaCombinerOther == alphaOther &&
      m_alphaCombinerInvert == alphaInvert) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetCombinerMode_Locked(colorFunc, colorFactor, colorLocal,
                                     colorOther, colorInvert, alphaFunc,
                                     alphaFactor, alphaLocal, alphaOther,
                                     alphaInvert);
  m_glesDirtyMask |= kGlesDirtyColorCombiner;
}

void OpenGLESBackend::SetTexCombinerMode(uint32_t tmu, uint32_t rgbFunc,
                                         uint32_t rgbFactor, uint32_t alphaFunc,
                                         uint32_t alphaFactor, bool rgbInvert,
                                         bool alphaInvert) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return;
  if (m_texCombinerRgbFunc[tmu] == rgbFunc &&
      m_texCombinerRgbFactor[tmu] == rgbFactor &&
      m_texCombinerAlphaFunc[tmu] == alphaFunc &&
      m_texCombinerAlphaFactor[tmu] == alphaFactor &&
      m_texCombinerRgbInvert[tmu] == rgbInvert &&
      m_texCombinerAlphaInvert[tmu] == alphaInvert) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetTexCombinerMode_Locked(tmu, rgbFunc, rgbFactor, alphaFunc,
                                        alphaFactor, rgbInvert, alphaInvert);
  m_glesDirtyMask |= kGlesDirtyTexCombiner;
}

void OpenGLESBackend::SetSTWHintState(uint32_t hintMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_stwHintMask == hintMask) return;
  FlushBatch(true);
  GlideStateTracker::SetSTWHintState_Locked(hintMask);
  m_glesDirtyMask |= kGlesDirtyStwHint;
}

void OpenGLESBackend::SetChromakeyMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_chromakeyMode == mode) return;
  FlushBatch(true);
  GlideStateTracker::SetChromakeyMode_Locked(mode);
  m_glesDirtyMask |= kGlesDirtyChromakeyMode;
}

void OpenGLESBackend::SetChromakeyValue(uint32_t value) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_chromakeyValue == value) return;
  FlushBatch(true);
  GlideStateTracker::SetChromakeyValue_Locked(value);
  m_glesDirtyMask |= kGlesDirtyChromakey;
}

void OpenGLESBackend::SetChromakeyRange(uint32_t minColor, uint32_t maxColor,
                                        uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_chromakeyRangeMin == minColor && m_chromakeyRangeMax == maxColor &&
      m_chromakeyRangeMode == mode) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetChromakeyRange_Locked(minColor, maxColor, mode);
  m_glesDirtyMask |= kGlesDirtyChromakey;
}

void OpenGLESBackend::SetTexChromakeyMode(uint32_t tmu, uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || m_texChromaMode[tmu] == mode) return;
  FlushBatch(true);
  GlideStateTracker::SetTexChromakeyMode_Locked(tmu, mode);
  m_glesDirtyMask |= kGlesDirtyTexChromakey;
}

void OpenGLESBackend::SetTexChromakeyRange(uint32_t tmu, uint32_t minColor,
                                           uint32_t maxColor, uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return;
  if (m_texChromaMin[tmu] == minColor && m_texChromaMax[tmu] == maxColor &&
      m_texChromaRangeMode[tmu] == mode) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetTexChromakeyRange_Locked(tmu, minColor, maxColor, mode);
  m_glesDirtyMask |= kGlesDirtyTexChromakey;
}

void OpenGLESBackend::SetFogMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_fogMode == mode) return;
  FlushBatch(true);
  GlideStateTracker::SetFogMode_Locked(mode);
  m_glesDirtyMask |= kGlesDirtyFogModeAndColor;
}

void OpenGLESBackend::SetFogColor(uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_fogColor == color) return;
  FlushBatch(true);
  GlideStateTracker::SetFogColor_Locked(color);
  m_glesDirtyMask |= kGlesDirtyFogModeAndColor;
}

void OpenGLESBackend::SetFogTable(const uint8_t* table) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!table || std::memcmp(m_fogTable, table, sizeof(m_fogTable)) == 0) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetFogTable_Locked(table);
  m_glesDirtyMask |= kGlesDirtyFogTable;
}

}  // namespace GlideWrapper
