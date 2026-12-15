#pragma once

#include <atomic>
#include <chrono>
#include <list>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>

#include "backends/CpuLfbStaging.h"
#include "backends/FrontBufferFlushTimer.h"
#include "backends/GlideStateTracker.h"
#include "core/CpuAuxDepthShadow.h"
#include "core/HashUtils.h"
#include "core/HudOverlay.h"
#include "core/NativeSurfaceHost.h"

namespace GlideWrapper {

/**
 * @brief Concrete OpenGL ES 3.2 translation engine.
 * Employs NativeSurfaceHost + Direct EGL 1.5 (X11 child window, Wayland
 * subsurface, surfaceless headless) with Standalone SDL2 fallback for demos.
 */
class OpenGLESBackend : public GlideStateTracker {
 public:
  OpenGLESBackend() = default;
  ~OpenGLESBackend() override { Shutdown(); }

  // Overridden Context & Presentation Lifecycle
  bool Initialize(const WrapperConfig& config) override;
  void Shutdown() override;
  void ResetState() override;

  bool AttachWindow(void* nativeWindowHandle, uint32_t width, uint32_t height,
                    bool windowed) override;
  void DetachWindow() override;
  void SetPassthruMode(bool show3dfx) override;
  void ReleaseThreadContext() override;
  uint32_t GetMsaaSamples() const override { return m_msaaSamples; }
  bool HasAllocatedCpuLfbStaging() const { return m_lfbStaging.IsAllocated(); }
  bool HasAllocatedFullCpuLfbStaging() const {
    return m_lfbStaging.IsFullStagingAllocated();
  }

  bool SwapBuffers() override;
  void PollEvents() override;
  void FlushBins() override {}
  void SstIdle() override;
  void ClearBuffer(uint32_t color, uint32_t alpha, float z,
                   uint32_t clearMask) override;
  void ClearBufferExt(uint32_t color, uint32_t alpha, float z, uint8_t stencil,
                      uint32_t clearMask) override;
  void* GetLfbWritePtr() override;
  bool ReadLFB(uint32_t buffer, uint32_t srcX, uint32_t srcY, uint32_t srcWidth,
               uint32_t srcHeight, uint32_t dstStride, void* dstData,
               LfbReadFormat readFmt = LfbReadFormat::Auto) override;
  bool WriteLFB(uint32_t buffer, uint32_t dstX, uint32_t dstY,
                uint32_t srcWidth, uint32_t srcHeight, int32_t srcStride,
                uint32_t srcFmt, const void* srcData,
                const void* refData = nullptr,
                const LfbPipelineConfig& config = {}) override;
  uint64_t GetLfbReadGeneration(uint32_t buffer) override;
  const void* AcquireDirectLfbReadPtr(uint32_t buffer, uint32_t origin,
                                      uint32_t pixelSize,
                                      uint32_t minStridePixels,
                                      uint32_t& outStrideBytes) override;
  void DrawPoint(const ModernVertex& pt) override;
  void DrawLine(const ModernVertex& v0, const ModernVertex& v1) override;
  void DrawTriangle(const ModernVertex& a, const ModernVertex& b,
                    const ModernVertex& c) override;
  void DrawTriangleFan(const ModernVertex* verts, uint32_t count) override;
  void DrawTriangleList(const ModernVertex* verts, uint32_t count) override;
  void UploadTexture(uint32_t tmu, uint32_t startAddress,
                     const struct VirtualTexture& tex) override;
  bool TryBindCachedTexture(uint32_t tmu, uint32_t startAddress,
                            const struct VirtualTexture& tex) override;
  uint64_t GetTextureContentCacheHitCount() const {
    return m_glesTexContentCacheHits;
  }
  bool SupportsCompressedBcnTextures() const override { return m_supportsS3tc; }
  bool BeginGpuTextureBufferMode() override;
  bool CommitGpuTextureBuffer(uint32_t tmu, uint32_t startAddress,
                              uint32_t baseWidth, uint32_t baseHeight,
                              uint32_t mipLevel, uint32_t totalMipLevels,
                              uint32_t copyWidth, uint32_t copyHeight,
                              uint32_t origin) override;
  void EndGpuTextureBufferMode() override;
  void UploadTexturePartial(uint32_t tmu, uint32_t startAddress,
                            const struct VirtualTexture& tex, uint32_t lodLevel,
                            uint32_t startRow, uint32_t endRow) override;
  void PurgeTextures() override;
  void SetBlendState(uint32_t rgbSrcFactor, uint32_t rgbDstFactor,
                     uint32_t alphaSrcFactor, uint32_t alphaDstFactor) override;
  void SetBlendStateExt(uint32_t rgbSrcFactor, uint32_t rgbDstFactor,
                        uint32_t rgbOp, uint32_t alphaSrcFactor,
                        uint32_t alphaDstFactor, uint32_t alphaOp) override;
  void SetColorCombineExt(uint32_t packed) override;
  void SetAlphaCombineExt(uint32_t packed) override;
  void SetTexColorCombineExt(uint32_t tmu, uint32_t packed) override;
  void SetTexAlphaCombineExt(uint32_t tmu, uint32_t packed) override;
  void SetTmuConstantColor(uint32_t tmu, uint32_t color) override;
  void SetColorMask(bool rgb, bool alpha) override;
  void SetColorMaskExt(bool r, bool g, bool b, bool a) override;
  void SetAAMultiSample(bool enabled) override;
  void SetTBufferWriteMask(uint32_t mask) override;
  void SetStencilMode(bool enabled) override;
  void SetStencilFunc(uint32_t compareOp, uint8_t refVal,
                      uint8_t readMask) override;
  void SetStencilMask(uint8_t writeMask) override;
  void SetStencilOp(uint32_t failOp, uint32_t zFailOp,
                    uint32_t zPassOp) override;
  void SetGamma(float gamma) override;
  void SetRenderBuffer(uint32_t target) override;
  void SetDepthRange(float nearVal, float farVal) override;
  void SetDitherMode(uint32_t mode) override;
  void SetStippleState(uint32_t mode, uint32_t pattern) override;
  void LoadGammaTable(uint32_t nentries, const uint32_t* rTable,
                      const uint32_t* gTable, const uint32_t* bTable) override;
  void SetDepthState(uint32_t depthMode, uint32_t compareOp, bool depthMask,
                     int32_t biasLevel) override;
  void SetCullState(uint32_t cullMode) override;
  void SetAlphaTestState(uint32_t compareOp, uint32_t refVal) override;
  void SetSstOrigin(uint32_t origin) override;
  void SetClipWindow(uint32_t minX, uint32_t minY, uint32_t maxX,
                     uint32_t maxY) override;
  void SetConstantColor(uint32_t color) override;
  void SetPixelFormat(uint32_t format) override;
  void BindTexture(uint32_t tmu, uint32_t startAddress, uint32_t clampS,
                   uint32_t clampT, uint32_t minFilter,
                   uint32_t magFilter) override;
  void SetTexLodBias(uint32_t tmu, float bias) override;
  void SetTexDetailControl(uint32_t tmu, int32_t lodBias, uint8_t detailScale,
                           float detailMax) override;
  void SetTexMipMapMode(uint32_t tmu, uint32_t mode, bool lodBlend) override;
  void SetCombinerMode(uint32_t colorFunc, uint32_t colorFactor,
                       uint32_t colorLocal, uint32_t colorOther,
                       bool colorInvert, uint32_t alphaFunc,
                       uint32_t alphaFactor, uint32_t alphaLocal,
                       uint32_t alphaOther, bool alphaInvert) override;
  void SetTexCombinerMode(uint32_t tmu, uint32_t rgbFunc, uint32_t rgbFactor,
                          uint32_t alphaFunc, uint32_t alphaFactor,
                          bool rgbInvert, bool alphaInvert) override;
  void SetSTWHintState(uint32_t hintMask) override;
  void SetChromakeyMode(uint32_t mode) override;
  void SetChromakeyValue(uint32_t value) override;
  void SetChromakeyRange(uint32_t minColor, uint32_t maxColor,
                         uint32_t mode) override;
  void SetTexChromakeyMode(uint32_t tmu, uint32_t mode) override;
  void SetTexChromakeyRange(uint32_t tmu, uint32_t minColor, uint32_t maxColor,
                            uint32_t mode) override;
  void SetFogMode(uint32_t mode) override;
  void SetFogColor(uint32_t color) override;
  void SetFogTable(const uint8_t* table) override;

 protected:
  void ResetState_Locked() override;

 private:
  void DetachWindow_Locked(std::unique_lock<std::mutex>& lock);
  void DrawTriangle_Locked(const ModernVertex& a, const ModernVertex& b,
                           const ModernVertex& c);
  void UploadTexture_Locked(uint32_t tmu, uint32_t startAddress,
                            const struct VirtualTexture& tex);
  void LoadGammaTable_Locked(uint32_t nentries, const uint32_t* rTable,
                             const uint32_t* gTable, const uint32_t* bTable);
  bool CreateGLContext(void* nativeWindowHandle, uint32_t width,
                       uint32_t height, bool windowed);
  void DestroyGLContext();
  bool CreateDirectEglContext();
  bool CreateStandaloneSdlGlContext();
  bool CreateWin32WglContext();
  void ReleaseWglContextOnCurrentThread_Locked();
  void RebindWglHdc_Locked(bool rebindCurrent);
  void UploadGammaLutIfDirty_Locked();
  bool EnsureContextCurrent();
  void SaveCurrentHostEglContext();
  void RestoreHostContextIfSaved(bool hostParentAlive = true,
                                 bool syncGlxErrors = false);
  void PresentToWindowSurface(uint32_t hostW, uint32_t hostH);
  void SyncDepthState();
  void SyncStencilStateGLES_Locked();
  void ApplyBlendingGLES();
  void ApplyColorMaskGLES();
  void ApplyScissorGLES_Locked();
  void SyncCullStateGLES_Locked();
  void ApplySampleMaskGLES_Locked();
  void PopulateUniforms(uint32_t progIdx, uint32_t dirtyMask);
  void InvalidateGlBindingCache();
  uint32_t GetActiveGpuSlot() const {
    return (m_activeRenderBuffer == 0) ? 1u : 0u;
  }
  uint32_t GetActiveGpuFbo() const;
  uint32_t ResolveDesiredMsaaSamples_Locked() const;
  uint32_t GetEffectiveSampleMask_Locked() const;
  bool ShouldUseSingleSampleFbo_Locked() const;
  void ResolveMsaaToSingle_Locked(uint32_t slot);
  void CopySingleToMsaa_Locked(uint32_t slot);
  void DrawMaskedClearQuadGLES_Locked(float r, float g, float b, float a,
                                      float z, uint8_t stencil,
                                      bool doColorClear, bool doDepthClear,
                                      bool doStencilClear,
                                      uint32_t sampleMask);

  enum GlesDirtyBits : uint32_t {
    kGlesDirtyViewportAndOrigin = 1u << 0,
    kGlesDirtyDepth             = 1u << 1,
    kGlesDirtyBlend             = 1u << 2,
    kGlesDirtyColorMask         = 1u << 3,
    kGlesDirtyScissor           = 1u << 4,
    kGlesDirtyCull              = 1u << 5,
    kGlesDirtyConstantColor     = 1u << 6,
    kGlesDirtyChromakey         = 1u << 7,
    kGlesDirtyColorCombiner     = 1u << 8,
    kGlesDirtyTexBinding        = 1u << 9,
    kGlesDirtyTexSampler0       = 1u << 10,
    kGlesDirtyTexSampler1       = 1u << 11,
    kGlesDirtyTexCombiner       = 1u << 12,
    kGlesDirtyStwHint           = 1u << 13,
    kGlesDirtyAlphaTest         = 1u << 14,
    kGlesDirtyFogModeAndColor   = 1u << 15,
    kGlesDirtyFogTable          = 1u << 16,
    kGlesDirtyTexChromakey      = 1u << 17,
    kGlesDirtyDepthRange        = 1u << 18,
    kGlesDirtyDitherStipple     = 1u << 19,
    kGlesDirtySamplerUnits      = 1u << 20,
    kGlesDirtySampleMask        = 1u << 21,
    kGlesDirtyTexDetail         = 1u << 22,
    kGlesDirtyStencil           = 1u << 23,
    kGlesDirtyExtCombine        = 1u << 24,
    kGlesDirtyTexLodBias        = 1u << 25,
    kGlesDirtyChromakeyMode     = 1u << 26,
    kGlesDirtyTexMipMap         = 1u << 27,
    kGlesDirtyAll               = 0xFFFFFFFFu,
  };
  enum GeomProgramVariant : uint32_t {
    kGeomProgEarlyZ = 0,  // No gl_FragDepth writes (depthMode 0=Disable, 1=ZBuffer)
    kGeomProgWBuf   = 1,  // USE_WBUFFER_DEPTH (depthMode 2=WBuffer, 3/4=COMPARE_TO_BIAS)
    kGeomProgCount  = 2,
  };
  static constexpr uint32_t SelectGeomProgramVariant(uint32_t depthMode) noexcept {
    return (depthMode == 2u || depthMode == 3u || depthMode == 4u)
               ? kGeomProgWBuf
               : kGeomProgEarlyZ;
  }

  uint32_t m_glesDirtyMask{kGlesDirtyAll};
  uint32_t m_glesProgDirtyMask[kGeomProgCount]{kGlesDirtyAll, kGlesDirtyAll};

  // Sentinel for uninitialized / invalidated cached GL object bindings.
  static constexpr uint32_t kInvalidGlHandle = 0xFFFFFFFFu;

  // Per-program shadowed uniform values to avoid redundant glUniform* uploads
  // across rapid Glide state changes.
  struct CachedGeomUniforms {
    int texEnabled[2]{-1, -1};
    int depthClipOverride{-1};
    uint32_t depthBufferMode{0xFFFFFFFFu};
    int32_t depthBiasLevel{0x7FFFFFFF};
    bool depthBiasValid{false};
    uint32_t chromakeyMode{0xFFFFFFFFu};
    uint32_t colorFunc{0xFFFFFFFFu};
    uint32_t colorFactor{0xFFFFFFFFu};
    uint32_t colorLocal{0xFFFFFFFFu};
    uint32_t colorOther{0xFFFFFFFFu};
    int colorInvert{-1};
    uint32_t alphaFunc{0xFFFFFFFFu};
    uint32_t alphaFactor{0xFFFFFFFFu};
    uint32_t alphaLocal{0xFFFFFFFFu};
    uint32_t alphaOther{0xFFFFFFFFu};
    int alphaInvert{-1};
    bool sampleLodBiasValid{false};
    float sampleLodBias[2]{0.0f, 0.0f};

    void Reset() noexcept { *this = CachedGeomUniforms{}; }
  };

  // Cached GL object bindings and fixed-function depth/blend state to avoid
  // redundant GL calls across consecutive FlushBatch calls within a frame.
  uint32_t m_cachedBoundFbo{kInvalidGlHandle};
  uint32_t m_cachedBoundProgram{kInvalidGlHandle};
  uint32_t m_cachedBoundVao{kInvalidGlHandle};
  uint32_t m_cachedBoundVbo{kInvalidGlHandle};
  uint32_t m_cachedBoundTex[2]{kInvalidGlHandle, kInvalidGlHandle};
  uint32_t m_cachedBoundSampler[2]{kInvalidGlHandle, kInvalidGlHandle};
  uint32_t m_cachedActiveTexUnit{kInvalidGlHandle};
  bool m_cachedViewportValid{false};
  int8_t m_cachedDepthTestEnabled{-1};
  uint32_t m_cachedDepthFunc{kInvalidGlHandle};
  int8_t m_cachedDepthMask{-1};
  int8_t m_cachedBlendEnabled{-1};
  uint32_t m_cachedBlendEqRgb{kInvalidGlHandle};
  uint32_t m_cachedBlendEqAlpha{kInvalidGlHandle};
  uint32_t m_cachedBlendSrcRgb{kInvalidGlHandle};
  uint32_t m_cachedBlendDstRgb{kInvalidGlHandle};
  uint32_t m_cachedBlendSrcAlpha{kInvalidGlHandle};
  uint32_t m_cachedBlendDstAlpha{kInvalidGlHandle};
  CachedGeomUniforms m_cachedUniforms[kGeomProgCount]{};
  void* m_headlessFrameFences[2]{nullptr, nullptr};  // GLsync
  uint32_t m_headlessFenceSlot{0u};
  bool m_geomVboNeedsOrphan{false};

  // Unified native OS surface host (Option A: Headless / StandaloneSDL2 /
  // X11Child / WaylandSubsurface).
  NativeSurfaceHost m_surfaceHost;

  // Direct EGL 1.5 handles (opaque to keep EGL/X11/Wayland headers out of .h)
  void* m_eglDisplay{nullptr};   // EGLDisplay
  void* m_eglContext{nullptr};   // EGLContext
  void* m_eglSurface{nullptr};   // EGLSurface
  void* m_wlEglWindow{nullptr};  // wl_egl_window* (WaylandSubsurface only)
  bool m_useDirectEgl{false};

  // Win32 WGL OpenGL 3.3 Core handles (opaque to keep <windows.h> out of .h)
  void* m_wglHdc{nullptr};        // HDC
  void* m_wglContext{nullptr};    // HGLRC
  void* m_wglDummyHwnd{nullptr};  // Hidden HWND for headless WGL
  void* m_wglTargetHwnd{nullptr}; // HWND associated with m_wglHdc
  bool m_useWgl{false};
  bool m_eglDisplayOwned{false};  // Never eglTerminate borrowed wl_display*

  // StandaloneSDL2 fallback context (hWnd == 0 demos only)
  void* m_sdlGlContext{nullptr};  // SDL_GLContext

  // Saved foreign host EGL or GLX context (preserves DOSBox-X output=opengl on
  // both Wayland EGL and X11 GLX when host and wrapper share the same thread).
  bool m_hasSavedHostEgl{false};
  bool m_savedHostEglFromSdl{false};
  uint32_t m_savedHostEglApi{0};
  void* m_savedHostEglDisplay{nullptr};
  void* m_savedHostEglDraw{nullptr};
  void* m_savedHostEglRead{nullptr};
  void* m_savedHostEglContext{nullptr};

  bool m_hasSavedHostGlx{false};
  bool m_savedHostGlxFromSdl{false};
  void* m_savedHostGlxDisplay{nullptr};
  unsigned long m_savedHostGlxDraw{0};
  unsigned long m_savedHostGlxRead{0};
  void* m_savedHostGlxContext{nullptr};

  // GLES 3.2 presentation quad & Gamma LUT shader resources
  uint32_t m_glVAO{0};      // GLuint
  uint32_t m_glVBO{0};      // GLuint
  uint32_t m_glProgram{0};  // GLuint

  // Double-buffered offscreen GPU rendering targets (1x resolved/aliased)
  uint32_t m_headlessFBOs[2]{0, 0};       // GLuint
  uint32_t m_fboTextures[2]{0, 0};        // GLuint
  uint32_t m_sharedDepthRenderbuffer{0};  // GLuint (Win32 desktop GL RBO)
  uint32_t m_sharedDepthTexture{0};       // GLuint (GLES 3.2 sampleable D24S8)
  uint32_t m_depthReadFbo{0};             // GLuint (lazy RGBA8 depth pack FBO)
  uint32_t m_depthReadTex{0};             // GLuint (lazy RGBA8 depth pack tex)
  uint32_t m_depthReadWidth{0};
  uint32_t m_depthReadHeight{0};
  uint32_t m_glDepthReadProgram{0};       // GLuint
  int m_uDepthReadTexLoc{-1};
  int m_uDepthReadFlipYLoc{-1};

  // Double-buffered offscreen MSAA rendering targets (allocated when
  // m_msaaSamples > 1; supports live GR_AA_MULTI_SAMPLE + T-Buffer masks)
  uint32_t m_msaaFBOs[2]{0, 0};       // GLuint
  uint32_t m_msaaColorRBOs[2]{0, 0};  // GLuint
  uint32_t m_msaaDepthRBO{0};         // GLuint
  bool m_msaaColorDirty[2]{false, false};
  bool m_singleSampleColorDirty[2]{false, false};
  bool m_supportsSampleMask{false};
  bool m_supportsS3tc{false};

  // VSA-100 TEXTUREBUFFER zero-readback GPU RTT resources (lazily allocated)
  uint32_t m_rttSaveFbo{0};
  uint32_t m_rttSaveTexture{0};
  uint32_t m_rttCommitFbo{0};
  uint32_t m_rttSaveWidth{0};
  uint32_t m_rttSaveHeight{0};

  // Milestone 3: GPU-Native Geometry Resources
  bool CreateGeomShaders();
  bool CreateGeomBuffers();
  uint32_t UploadGeomVertices_Locked(const ModernVertex* verts,
                                     uint32_t vertCount);
  uint32_t GetGeomVboActiveEnd() const noexcept {
    return (m_geomVBORegionEnd > 0u) ? m_geomVBORegionEnd
                                     : m_geomVBOSizeConfigured;
  }
  uint32_t GetGeomVboRegionSize() const noexcept {
    return (m_geomVBORegionSize > 0u) ? m_geomVBORegionSize
                                      : m_geomVBOSizeConfigured;
  }

  static constexpr uint32_t kGeomVboRegions = 3u;

  uint32_t m_geomPrograms[kGeomProgCount]{0, 0};  // GLuint (EarlyZ, WBuf)
  uint32_t m_geomVAO{0};      // GLuint
  uint32_t m_geomVBO{0};      // GLuint
  uint32_t m_geomVBOOffset{0};
  uint32_t m_geomVBOSizeConfigured{
      8 * 1024 * 1024};  // Configurable dynamic ring buffer size in bytes
  std::thread::id m_contextBoundThread{};
  bool m_contextBoundValid{false};
  void* m_pfnBufferStorage{nullptr};
  uint8_t* m_geomVBOMappedPtr{nullptr};
  uint32_t m_geomVBORegion{0u};
  uint32_t m_geomVBORegionSize{0u};
  uint32_t m_geomVBORegionEnd{0u};
  void* m_geomVboRegionFences[kGeomVboRegions]{nullptr, nullptr, nullptr};
  struct GlesTexture {
    uint32_t id{0};
    uint32_t width{0};
    uint32_t height{0};
    uint32_t mipLevels{0};
    uint32_t internalFormat{0};
    uint64_t dataHash{0};
    size_t gpuByteSize{0};
    bool swizzledBgra{false};
  };
  struct GlesTexContentKey {
    uint64_t dataHash{0};
    uint32_t internalFormat{0};
    uint32_t width{0};
    uint32_t height{0};
    uint32_t mipLevels{0};
    bool operator==(const GlesTexContentKey&) const = default;
  };
  struct GlesTexContentKeyHash {
    size_t operator()(const GlesTexContentKey& k) const noexcept {
      size_t h = std::hash<uint64_t>{}(k.dataHash);
      Hash::HashCombine(h, std::hash<uint32_t>{}(k.internalFormat));
      Hash::HashCombine(h, std::hash<uint32_t>{}(k.width));
      Hash::HashCombine(h, std::hash<uint32_t>{}(k.height));
      Hash::HashCombine(h, std::hash<uint32_t>{}(k.mipLevels));
      return h;
    }
  };
  struct GlesIdleNode {
    std::shared_ptr<GlesTexture> tex;
    GlesTexContentKey contentKey{};
    bool hasContentKey{false};
    std::list<uint64_t>::iterator lruIt;
  };

  static constexpr size_t kMaxCachedGlesTextures = 1024;
  static constexpr size_t kMaxCachedGlesTextureBytes =
      (sizeof(void*) <= 4) ? (64ull * 1024ull * 1024ull)
                           : (128ull * 1024ull * 1024ull);

  void EraseFromGlesLiveContentMap_Locked(const GlesTexture& tex);
  std::shared_ptr<GlesTexture> TakeGlesFromIdleById_Locked(uint64_t id);
  void InsertGlesIntoIdleCache_Locked(std::shared_ptr<GlesTexture> tex);
  void RetireGlesTextureAtAddress_Locked(uint32_t tmu, uint32_t startAddress);
  std::shared_ptr<GlesTexture> TryAcquireGlesContentCached_Locked(
      const GlesTexContentKey& key);
  std::shared_ptr<GlesTexture> TryAcquireGlesIdleForReuse_Locked(
      size_t estimatedBytes);
  bool TryBindContentCachedTexture_Locked(uint32_t tmu, uint32_t startAddress,
                                          uint32_t targetInternalFmt,
                                          uint32_t mipCount, uint32_t width,
                                          uint32_t height,
                                          uint64_t incomingHash);
  void FlushPendingGlesTexDeletes_Locked();
  void ClearAllGlesTextures_Locked(bool deleteGlObjects);

  std::unordered_map<uint32_t, std::shared_ptr<GlesTexture>> m_glesTextures[2];
  std::unordered_map<GlesTexContentKey, std::weak_ptr<GlesTexture>,
                     GlesTexContentKeyHash>
      m_glesLiveContentMap;
  std::unordered_map<uint64_t, GlesIdleNode> m_glesIdleNodes;
  std::list<uint64_t> m_glesIdleLru;
  std::unordered_map<GlesTexContentKey, uint64_t, GlesTexContentKeyHash>
      m_glesIdleContentMap;
  uint64_t m_nextGlesIdleId{1};
  size_t m_glesIdleBytes{0};
  std::vector<uint32_t> m_pendingDeleteGlesTexIds;
  uint64_t m_glesTexContentCacheHits{0};
  std::vector<uint32_t> m_texUploadScratch;

  // Geometry Batching State
  enum class BatchPrimitiveMode { None, Points, Lines, Triangles };
  BatchPrimitiveMode m_batchPrimitiveMode{BatchPrimitiveMode::None};
  std::vector<ModernVertex> m_batchVertices;
  void FlushBatch(bool fromStateFlush = false);

  // Unified GPU Framebuffer LFB Flushing (lazily allocated; caller holds m_mutex)
  void FlushLFBToGPU_Locked();
  CpuLfbStaging m_lfbStaging;
  std::vector<uint32_t> m_swizzleBuffer;
  uint32_t m_msaaSamples{1};
  float m_gammaCorrectionValue{1.0f};

  // GLES Gamma LUT Texture Resources (m_useGammaLut and m_lutR/G/B inherited
  // from GlideStateTracker).
  uint32_t m_glGammaLutTex{0};
  bool m_gammaLutDirty{false};
  uint64_t m_makeCurrentFailCount{0};
  int m_uUseGammaLutLoc{-1};
  int m_uPreserveAlphaLoc{-1};
  int m_uDiscardZeroAlphaLoc{-1};
  int m_uFlipYLoc{-1};

  // Optional Hyllian CRT Presentation Shader Resources
  bool EnsureCrtProgram_Locked();
  uint32_t m_glCrtProgram{0};
  uint32_t m_glCrtSampler{0};
  bool m_glCrtCompileFailed{false};
  int m_uCrtFlipYLoc{-1};
  int m_uCrtDimsLoc{-1};
  int m_uCrtBeamLoc{-1};
  int m_uCrtMaskGammaLoc{-1};
  int m_uCrtFlagsLoc{-1};

  // On-screen HUD Overlay Resources
  HudOverlay m_hudOverlay;
  uint32_t m_glHudTex{0};
  uint64_t m_hudUploadedRev{0};

  // Sparse LFB Overlay Composite Texture (lazily allocated on first LFB write)
  uint32_t m_glLfbOverlayTex{0};
  uint32_t m_glLfbOverlayWidth{0};
  uint32_t m_glLfbOverlayHeight{0};
  uint32_t m_glLfbDepthProgram{0};
  int m_uDepthQuadTexLoc{-1};
  int m_uDepthQuadFlipYLoc{-1};
  bool m_lfbReadCacheValid[2]{false, false};
  std::vector<uint16_t> m_auxDepthShadow16;
  std::vector<uint32_t> m_auxDepthScratch;
  std::vector<float> m_auxDepthFloatScratch;
  bool m_auxDepthShadowValid{false};
  bool m_msaaDepthDirty{false};
  CpuAuxDepthShadow m_cpuAuxShadow;
  FrontBufferPacer m_frontPacer{};
  void RecordAuxShadowTriangle_Locked(const ModernVertex& a,
                                      const ModernVertex& b,
                                      const ModernVertex& c);
  bool InitLfbDepthProgram_Locked();
  bool InitDepthReadProgram_Locked();
  bool ReadbackAuxDepthToShadow_Locked();
  bool WriteAuxDepthLFB_Locked(uint32_t dstX, uint32_t dstY, uint32_t srcWidth,
                               uint32_t srcHeight, int32_t srcStride,
                               const void* srcData, const void* refData);
  void PresentFrontBufferGLES_Locked(bool fromTimer = false);
  void NoteFrontBufferMutation_Locked(bool forceImmediate = false,
                                      bool fromFrontPassDraw = false);
  bool m_renderThreadEstablished{false};
  void ReleaseFrontPresentContext_Locked();
  struct ScopedFrontContextRelease {
    OpenGLESBackend& self;
    ~ScopedFrontContextRelease() {
      // Release the thread-affine WGL/EGL context when:
      //  1. A front-buffer async flush timer needs to acquire it on its worker
      //     thread, OR
      //  2. No SwapBuffers() has run yet (init phase), so games that call
      //     grSstWinOpen + grBufferClear / grTexDownloadMipMap / grLfbWrite on
      //     a setup thread and render on a separate worker thread (e.g.
      //     BugRiders: The Race of Kings) do not stall with WGL ERROR_BUSY
      //     (170) or EGL_BAD_ACCESS.
      if (self.m_frontPacer.NeedsPresent() ||
          (!self.m_renderThreadEstablished &&
           (self.m_useWgl || self.m_useDirectEgl))) {
        self.ReleaseFrontPresentContext_Locked();
      }
    }
  };
  void OnFrontBufferFlushTimer();

  // Cached Uniform Locations per geometry shader variant (Early-Z vs W-buffer)
  struct GeomProgramUniforms {
    int uSstOrigin{-1};
    int uDepthNear{-1};
    int uDepthFar{-1};
    int uDitherMode{-1};
    int uStippleMode{-1};
    int uStipplePattern{-1};
    int uViewportSize{-1};
    int uDepthClipOverride{-1};
    int uDepthBufferMode{-1};
    int uConstantColor{-1};
    int uChromakeyEnabled{-1};
    int uChromakeyValue{-1};
    int uChromakeyRangeEnabled{-1};
    int uChromakeyRangeMin{-1};
    int uChromakeyRangeMax{-1};
    int uChromakeyRangeExclusive{-1};
    int uChromakeyRangeUnion{-1};
    int uColorFunc{-1};
    int uColorFactor{-1};
    int uColorLocal{-1};
    int uColorOther{-1};
    int uColorInvert{-1};
    int uAlphaFunc{-1};
    int uAlphaFactor{-1};
    int uAlphaLocal{-1};
    int uAlphaOther{-1};
    int uAlphaInvert{-1};
    int uTextureEnabled{-1};
    int uTexture0{-1};
    int uTexture1{-1};
    int uUseTmuOow{-1};
    int uAlphaTestOp{-1};
    int uAlphaTestRef{-1};
    int uDepthBias{-1};
    int uFogMode{-1};
    int uFogColor{-1};
    int uFogTable{-1};
    int uTexChromaEnabled{-1};
    int uTexChromaRangeMode{-1};
    int uTexChromaMin{-1};
    int uTexChromaMax{-1};
    int uTexLodBias{-1};
    int uTexLodRange{-1};
    int uTexLodBlend{-1};
    int uTexSampleLodBias{-1};
    int uTexDetailBias{-1};
    int uTexDetailScale{-1};
    int uTexDetailMax{-1};
    int uTexRgbFunc{-1};
    int uTexRgbFactor{-1};
    int uTexAlphaFunc{-1};
    int uTexAlphaFactor{-1};
    int uTexRgbInvert{-1};
    int uTexAlphaInvert{-1};
    int uExtCombine{-1};
    int uTmuConstantColor{-1};
  };
  GeomProgramUniforms m_geomUniforms[kGeomProgCount]{};
  static constexpr uint32_t kGlesSamplerWrapCount = 3u;
  static constexpr uint32_t kGlesSamplerMinFilterCount = 6u;
  static constexpr uint32_t kGlesSamplerMagFilterCount = 2u;
  static constexpr uint32_t kGlesSamplerCacheSize =
      kGlesSamplerWrapCount * kGlesSamplerWrapCount *
      kGlesSamplerMinFilterCount * kGlesSamplerMagFilterCount;  // 108
  uint32_t m_glesSamplerCache[kGlesSamplerCacheSize]{};

  /// Return an immutable GL sampler object matching TMU's current wrap/filter
  /// state, creating it on first use so live bound samplers are never mutated.
  uint32_t GetOrCreateGlesSampler_Locked(uint32_t tmu);
  void DestroyGlesSamplerCache_Locked(bool deleteGlObjects);
  std::atomic<bool> m_passthruSuspended{false};

  FrontBufferFlushTimer m_frontFlushTimer{
      [this]() { OnFrontBufferFlushTimer(); }};
};

}  // namespace GlideWrapper
