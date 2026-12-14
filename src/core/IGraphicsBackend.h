#pragma once

#include <cstdint>

#include "core/GlideConstants.h"
#include "core/VertexLayout.h"
#include "core/WrapperConfig.h"

namespace GlideWrapper {

struct LfbPipelineConfig {
  bool pixelPipeline{false};
  bool chromakeyEnabled{false};
  uint32_t chromakeyValue{0};
  uint8_t constantAlpha{255};
  uint32_t rgbSrcBlend{1};  // Default: GR_BLEND_ONE (1)
  uint32_t rgbDstBlend{0};  // Default: GR_BLEND_ZERO (0)
  bool clipEnabled{false};
  uint32_t clipMinX{0};
  uint32_t clipMinY{0};
  uint32_t clipMaxX{0};
  uint32_t clipMaxY{0};
  uint32_t writeColorFormat{0};   // GrColorFormat_t (0=ARGB, 1=ABGR, 2=RGBA, 3=BGRA)
  bool swizzleBytes{false};       // grLfbWriteColorSwizzle(swizzleBytes, ...)
  bool swapWords{false};          // grLfbWriteColorSwizzle(..., swapWords)
  uint16_t constantDepth{0};      // grLfbConstantDepth(depth)
  bool depthTestEnabled{false};   // pixelPipeline && depthMode != 0
  uint32_t depthCompareOp{7};     // GrCmpFnc_t (0..7)
  bool depthMask{false};          // grDepthMask
};

/**
 * @brief Authoritative Pure Virtual Abstraction representing our multi-target
 * graphics execution engine. Completely decouples legacy Glide frontend
 * dispatches from low-level Vulkan, EGL, or OpenGL APIs.
 */
class IGraphicsBackend {
 public:
  virtual ~IGraphicsBackend() = default;

  // Foundational Core Lifecycle
  virtual bool Initialize(const WrapperConfig& config) = 0;
  virtual void Shutdown() = 0;
  virtual void ResetState() = 0;

  // Phase 2: Window Surface & Headless Swapchain Attachment
  virtual bool AttachWindow(void* nativeWindowHandle, uint32_t width,
                            uint32_t height, bool windowed) = 0;
  virtual void DetachWindow() = 0;
  // Glide 2.11 VGA pass-through toggle (SHOW_VGA = false, SHOW_SST1 = true).
  // Allows WSI backends sharing a host HWND with 2D/DirectDraw intro videos
  // to yield the presentation surface cleanly during SHOW_VGA and reclaim it
  // when 3dfx rendering resumes.
  virtual void SetPassthruMode(bool /*show3dfx*/) {}
  // Releases any thread-affine graphics context (e.g. Win32 WGL HGLRC) held on
  // the calling thread after a one-shot initialization phase (such as the
  // automatic startup splash inside grSstWinOpen) so applications that open the
  // Glide window on a worker thread and render on another thread can cleanly
  // bind the context without ERROR_BUSY (170).
  virtual void ReleaseThreadContext() {}
  virtual uint32_t GetWidth() const = 0;
  virtual uint32_t GetHeight() const = 0;
  virtual uint32_t GetGuestWidth() const { return GetWidth(); }
  virtual uint32_t GetGuestHeight() const { return GetHeight(); }
  virtual uint32_t GetMsaaSamples() const = 0;
  virtual void SetRequestedMsaaSamples(uint32_t /*samples*/) {}

  // Phase 2: Execution Buffer Clearing & Swapchain Presentation
  virtual void ClearBuffer(uint32_t color, uint32_t alpha, float z,
                           uint32_t clearMask) = 0;
  virtual void ClearBufferExt(uint32_t color, uint32_t alpha, float z,
                              uint8_t stencil, uint32_t clearMask) {
    (void)stencil;
    ClearBuffer(color, alpha, z, clearMask & ~0x4u);
  }
  virtual bool SwapBuffers() = 0;
  virtual void FlushBins() = 0;
  virtual void SetConstantColor(uint32_t color) = 0;
  virtual void SetPixelFormat(uint32_t format) = 0;
  virtual void SetRenderBuffer(uint32_t target) = 0;
  virtual void PollEvents() = 0;
  virtual void SstIdle() = 0;

  // Phase 3: Immediate Primitive Rasterization
  virtual void DrawTriangle(const ModernVertex& a, const ModernVertex& b,
                            const ModernVertex& c) = 0;
  virtual void DrawTriangleFan(const ModernVertex* verts, uint32_t count) {
    if (!verts || count < 3u) return;
    for (uint32_t i = 1u; i + 1u < count; ++i) {
      DrawTriangle(verts[0], verts[i], verts[i + 1u]);
    }
  }
  virtual void DrawTriangleList(const ModernVertex* verts, uint32_t count) {
    if (!verts || count < 3u) return;
    for (uint32_t i = 0u; i + 2u < count; i += 3u) {
      DrawTriangle(verts[i], verts[i + 1u], verts[i + 2u]);
    }
  }
  virtual void DrawLine(const ModernVertex& v1, const ModernVertex& v2) = 0;
  virtual void DrawPoint(const ModernVertex& pt) = 0;

  // Phase 4: Depth Comparison, Transparency Blending & Culling States
  virtual void SetDepthState(uint32_t depthMode, uint32_t compareOp,
                             bool depthMask, int32_t biasLevel) = 0;
  virtual void SetDepthRange(float nearVal, float farVal) = 0;
  virtual void SetDitherMode(uint32_t mode) = 0;
  virtual void SetStippleState(uint32_t mode, uint32_t pattern) = 0;
  virtual void SetBlendState(uint32_t rgbSrcFactor, uint32_t rgbDstFactor,
                             uint32_t alphaSrcFactor,
                             uint32_t alphaDstFactor) = 0;
  virtual void SetAlphaTestState(uint32_t compareOp, uint32_t refVal) = 0;
  virtual void SetCullState(uint32_t cullMode) = 0;
  virtual void SetClipWindow(uint32_t minX, uint32_t minY, uint32_t maxX,
                             uint32_t maxY) = 0;
  virtual void SetSstOrigin(uint32_t origin) = 0;
  virtual void SetColorMask(bool rgb, bool alpha) = 0;
  virtual void SetColorMaskExt(bool r, bool g, bool b, bool a) {
    SetColorMask(r || g || b, a);
  }
  virtual void SetAAState(bool enabled) {}
  virtual void SetAAMultiSample(bool /*enabled*/) {}
  virtual void SetTBufferWriteMask(uint32_t /*mask*/) {}

  // VSA-100 PIXEXT Hardware Stencil State
  virtual void SetStencilMode(bool /*enabled*/) {}
  virtual void SetStencilFunc(uint32_t /*compareOp*/, uint8_t /*refVal*/,
                              uint8_t /*readMask*/) {}
  virtual void SetStencilMask(uint8_t /*writeMask*/) {}
  virtual void SetStencilOp(uint32_t /*failOp*/, uint32_t /*zFailOp*/,
                            uint32_t /*zPassOp*/) {}

  // VSA-100 COMBINE & Extended Alpha Blending
  static constexpr uint32_t PackCombineExt(uint32_t a, uint32_t aMode,
                                           uint32_t b, uint32_t bMode,
                                           uint32_t c, bool cInv, uint32_t d,
                                           bool dInv, uint32_t shift,
                                           bool invert) {
    return (a & 0x1Fu) | ((aMode & 0x7u) << 5) | ((b & 0x1Fu) << 8) |
           ((bMode & 0x7u) << 13) | ((c & 0x1Fu) << 16) |
           ((cInv ? 1u : 0u) << 21) | ((d & 0x1Fu) << 22) |
           ((dInv ? 1u : 0u) << 27) | ((shift & 0x3u) << 28) |
           ((invert ? 1u : 0u) << 30) | (1u << 31);
  }
  virtual void SetBlendStateExt(uint32_t rgbSrcFactor, uint32_t rgbDstFactor,
                                uint32_t /*rgbOp*/, uint32_t alphaSrcFactor,
                                uint32_t alphaDstFactor,
                                uint32_t /*alphaOp*/) {
    SetBlendState(rgbSrcFactor, rgbDstFactor, alphaSrcFactor, alphaDstFactor);
  }
  virtual void SetColorCombineExt(uint32_t /*packed*/) {}
  virtual void SetAlphaCombineExt(uint32_t /*packed*/) {}
  virtual void SetTexColorCombineExt(uint32_t /*tmu*/, uint32_t /*packed*/) {}
  virtual void SetTexAlphaCombineExt(uint32_t /*tmu*/, uint32_t /*packed*/) {}
  virtual void SetTmuConstantColor(uint32_t /*tmu*/, uint32_t /*color*/) {}

  // Milestone 8: Fogging State
  virtual void SetFogMode(uint32_t mode) = 0;
  virtual void SetFogColor(uint32_t color) = 0;
  virtual void SetFogTable(const uint8_t* table) = 0;

  // Output pixel format for IGraphicsBackend::ReadLFB():
  // - Auto:   legacy heuristic (dstStride >= srcWidth * 4 ? Bgra32 : Rgb565)
  //           for internal callers/unit tests.
  // - Rgb565: strictly 16-bit RGB565 (mandatory for public grLfbReadRegion).
  // - Bgra32: strictly 32-bit canonical BGRA8888 (snapshots, RTT, 32-bit lock).
  enum class LfbReadFormat : uint8_t { Auto = 0, Rgb565 = 1, Bgra32 = 2 };
  static constexpr bool ResolveLfbReadIs32Bit(LfbReadFormat fmt,
                                              uint32_t srcWidth,
                                              uint32_t dstStride) {
    if (fmt == LfbReadFormat::Rgb565) return false;
    if (fmt == LfbReadFormat::Bgra32) return true;
    return dstStride >= srcWidth * 4u;
  }

  // Linear Framebuffer (LFB) cpu CPU inspection and modification
  virtual void* GetLfbWritePtr() = 0;
  virtual bool ReadLFB(uint32_t buffer, uint32_t srcX, uint32_t srcY,
                       uint32_t srcWidth, uint32_t srcHeight,
                       uint32_t dstStride, void* dstData,
                       LfbReadFormat readFmt = LfbReadFormat::Auto) = 0;
  virtual bool WriteLFB(uint32_t buffer, uint32_t dstX, uint32_t dstY,
                        uint32_t srcWidth, uint32_t srcHeight,
                        int32_t srcStride, uint32_t srcFmt, const void* srcData,
                        const void* refData = nullptr,
                        const LfbPipelineConfig& config = {}) = 0;
  // Monotonically increasing content revision for LFB read-lock caching
  // (0 = FRONT, 1 = BACK, 2 = AUX). Returns 0 when uncacheable or when
  // un-flushed batched geometry could mutate `buffer`.
  virtual uint64_t GetLfbReadGeneration(uint32_t buffer) {
    (void)buffer;
    return 0u;
  }
  // Optional zero-copy read-only LFB view for synchronized CPU shadow buffers
  // (e.g., AUXBUFFER). Returns nullptr when a copy into LfbManager staging is required.
  virtual const void* AcquireDirectLfbReadPtr(uint32_t buffer, uint32_t origin,
                                              uint32_t pixelSize,
                                              uint32_t minStridePixels,
                                              uint32_t& outStrideBytes) {
    (void)buffer;
    (void)origin;
    (void)pixelSize;
    (void)minStridePixels;
    outStrideBytes = 0u;
    return nullptr;
  }

  // Phase 5: Virtual TMU & Programmable Uber-Shader Entry Declarations
  virtual void BindTexture(uint32_t tmu, uint32_t startAddress, uint32_t clampS,
                           uint32_t clampT, uint32_t minFilter,
                           uint32_t magFilter) = 0;
  virtual void UploadTexture(uint32_t tmu, uint32_t startAddress,
                             const struct VirtualTexture& tex) = 0;
  // Fast zero-decode bind path: if the backend already holds an uploaded GPU
  // texture matching the metadata/hash identity in `tex` (without reading
  // `tex.swizzledMipLevels`), bind it to `(tmu, startAddress)` and return true.
  // Backends without a content-addressed GPU texture cache return false.
  virtual bool TryBindCachedTexture(uint32_t tmu, uint32_t startAddress,
                                    const struct VirtualTexture& tex) {
    (void)tmu;
    (void)startAddress;
    (void)tex;
    return false;
  }
  // Returns true when the backend can upload raw BC1/BC2/BC3 (DXT1..DXT5)
  // compressed texture blocks natively without CPU decompression.
  virtual bool SupportsCompressedBcnTextures() const { return false; }

  // VSA-100 TEXTUREBUFFER zero-readback GPU-side render-to-texture hooks.
  // Backends returning true keep backbuffer save/restore and RTT-to-TMU
  // commits 100% on the GPU with zero ReadLFB/WriteLFB CPU stalls.
  virtual bool BeginGpuTextureBufferMode() { return false; }
  virtual bool CommitGpuTextureBuffer(uint32_t /*tmu*/,
                                      uint32_t /*startAddress*/,
                                      uint32_t /*baseWidth*/,
                                      uint32_t /*baseHeight*/,
                                      uint32_t /*mipLevel*/,
                                      uint32_t /*totalMipLevels*/,
                                      uint32_t /*copyWidth*/,
                                      uint32_t /*copyHeight*/,
                                      uint32_t /*origin*/) {
    return false;
  }
  virtual void EndGpuTextureBufferMode() {}
  virtual void SetTexLodBias(uint32_t tmu, float bias) = 0;
  virtual void SetTexDetailControl(uint32_t tmu, int32_t lodBias,
                                   uint8_t detailScale, float detailMax) = 0;
  virtual void SetTexMipMapMode(uint32_t tmu, uint32_t mode, bool lodBlend) = 0;
  virtual void UploadTexturePartial(uint32_t tmu, uint32_t startAddress,
                                    const struct VirtualTexture& tex,
                                    uint32_t lodLevel, uint32_t startRow,
                                    uint32_t endRow) = 0;
  virtual void PurgeTextures() = 0;
  virtual void SetCombinerMode(uint32_t colorFunc, uint32_t colorFactor,
                               uint32_t colorLocal, uint32_t colorOther,
                               bool colorInvert, uint32_t alphaFunc,
                               uint32_t alphaFactor, uint32_t alphaLocal,
                               uint32_t alphaOther, bool alphaInvert) = 0;
  virtual void SetTexCombinerMode(uint32_t tmu, uint32_t rgbFunc,
                                  uint32_t rgbFactor, uint32_t alphaFunc,
                                  uint32_t alphaFactor, bool rgbInvert,
                                  bool alphaInvert) = 0;
  virtual void SetSTWHintState(uint32_t hintMask) = 0;

  // Milestone 10: Chromakey State
  virtual void SetChromakeyMode(uint32_t mode) = 0;
  virtual void SetChromakeyValue(uint32_t value) = 0;
  virtual void SetChromakeyRange(uint32_t minColor, uint32_t maxColor,
                                 uint32_t mode) = 0;
  virtual void SetTexChromakeyMode(uint32_t tmu, uint32_t mode) = 0;
  virtual void SetTexChromakeyRange(uint32_t tmu, uint32_t minColor,
                                    uint32_t maxColor, uint32_t mode) = 0;

  // Gamma Correction
  virtual void SetGamma(float gamma) = 0;
  virtual void LoadGammaTable(uint32_t nentries, const uint32_t* rTable,
                              const uint32_t* gTable,
                              const uint32_t* bTable) = 0;
  virtual void GetGammaTable(uint32_t nentries, uint32_t* rTable,
                             uint32_t* gTable, uint32_t* bTable) const = 0;
};

}  // namespace GlideWrapper
