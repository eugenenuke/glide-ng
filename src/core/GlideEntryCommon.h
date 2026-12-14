#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>

#include "core/BackendManager.h"
#include "core/IGraphicsBackend.h"
#include "core/LfbManager.h"
#include "core/Win32DllLifecycle.h"

namespace GlideWrapper {
namespace EntryCommon {

// Shared pipeline state cached by both the Glide 2.x and Glide 3.x frontends.
// API-specific fields (Glide 2 guTex* / STW hints, Glide 3 viewport / stipple /
// coordinate space) stay in their respective entry translation units.
struct SharedFrontendState {
  uint32_t depthMode{0};
  uint32_t depthCompare{1};
  bool depthMask{true};
  int32_t depthBias{0};

  uint32_t alphaTestOp{7};
  uint32_t alphaTestRef{0};

  uint32_t clampS[2]{0, 0};      // 0=WRAP, 1=CLAMP
  uint32_t clampT[2]{0, 0};
  uint32_t minFilter[2]{0, 0};   // 0=POINT, 1=BILINEAR
  uint32_t magFilter[2]{0, 0};

  uint32_t colorFunc{0x3};       // GR_COMBINE_FUNCTION_SCALE_OTHER
  uint32_t colorFactor{0x8};     // GR_COMBINE_FACTOR_ONE
  uint32_t colorLocal{0x0};      // GR_COMBINE_LOCAL_ITERATED
  uint32_t colorOther{0x0};      // GR_COMBINE_OTHER_ITERATED
  bool colorInvert{false};

  uint32_t alphaFunc{0x3};       // GR_COMBINE_FUNCTION_SCALE_OTHER
  uint32_t alphaFactor{0x8};     // GR_COMBINE_FACTOR_ONE
  uint32_t alphaLocal{0x1};      // GR_COMBINE_LOCAL_NONE (constant)
  uint32_t alphaOther{0x2};      // GR_COMBINE_OTHER_CONSTANT
  bool alphaInvert{false};

  uint32_t texRgbFunc[2]{1, 1};
  uint32_t texRgbFactor[2]{0, 0};
  uint32_t texAlphaFunc[2]{1, 1};
  uint32_t texAlphaFactor[2]{0, 0};
  bool texRgbInvert[2]{false, false};
  bool texAlphaInvert[2]{false, false};
  uint32_t boundTex[2]{kUnboundTexAddress, kUnboundTexAddress};

  struct TexChromaState {
    uint32_t mode{0};
    uint32_t minColor{0};
    uint32_t maxColor{0};
    uint32_t rangeMode{0};
  };
  TexChromaState texChromaState[2]{};

  float texLodBias[2]{0.0f, 0.0f};
  int32_t texDetailBias[2]{0, 0};
  uint8_t texDetailScale[2]{0, 0};
  float texDetailMax[2]{0.0f, 0.0f};
  uint32_t mipmapMode[2]{0, 0};
  bool lodBlend[2]{false, false};

  uint32_t constantColor{0xFFFFFFFFu};
  uint32_t rgbSrcBlend{4};       // GR_BLEND_ONE
  uint32_t rgbDstBlend{0};       // GR_BLEND_ZERO
  uint32_t rgbBlendOp{0};        // GR_BLEND_OP_ADD
  uint32_t alphaSrcBlend{4};     // GR_BLEND_ONE
  uint32_t alphaDstBlend{0};     // GR_BLEND_ZERO
  uint32_t alphaBlendOp{0};      // GR_BLEND_OP_ADD

  // VSA-100 COMBINE extension state (0 = legacy gr*Combine active)
  uint32_t extColorCombine{0};
  uint32_t extAlphaCombine{0};
  uint32_t extTexColorCombine[2]{0, 0};
  uint32_t extTexAlphaCombine[2]{0, 0};
  uint32_t tmuConstantColor[2]{0xFFFFFFFFu, 0xFFFFFFFFu};

  uint32_t cullMode{0};          // GR_CULL_DISABLE
  uint32_t clipMinX{0};
  uint32_t clipMinY{0};
  uint32_t clipMaxX{640};
  uint32_t clipMaxY{480};

  uint32_t fogMode{0};
  uint32_t fogColor{0xFF000000u};
  uint8_t fogTable[64]{};

  bool colorMaskRgb{true};
  bool colorMaskR{true};
  bool colorMaskG{true};
  bool colorMaskB{true};
  bool colorMaskAlpha{true};
  uint32_t ditherMode{0};

  uint8_t lfbConstantAlpha{255};
  uint8_t lfbConstantStencil{0};
  uint32_t lfbWriteColorFormat{0};  // GR_COLORFORMAT_ARGB
  uint16_t lfbConstantDepth{0};
  bool lfbWriteColorSwizzle{false};
  bool lfbWriteColorSwizzleSwap{false};

  // VSA-100 PIXEXT hardware stencil state
  bool stencilEnabled{false};
  uint32_t stencilCompareOp{7u};
  uint8_t stencilRef{0u};
  uint8_t stencilReadMask{0xFFu};
  uint8_t stencilWriteMask{0xFFu};
  uint32_t stencilFailOp{0u};
  uint32_t stencilZFailOp{0u};
  uint32_t stencilZPassOp{0u};

  uint32_t chromakeyMode{0};
  uint32_t chromakeyValue{0};
  uint32_t chromakeyRangeMin{0};
  uint32_t chromakeyRangeMax{0};
  uint32_t chromakeyRangeMode{0};

  uint32_t screenWidth{640};
  uint32_t screenHeight{480};
  uint32_t colorFormat{0};
  int effectiveColorBuffers{2};
  int effectiveAuxBuffers{1};

  void Reset(uint8_t defaultLfbConstantAlpha, uint32_t defaultTexCombineFunc = 1,
             uint32_t clipWidth = 640, uint32_t clipHeight = 480);
};

struct ResolutionDims {
  uint32_t width;
  uint32_t height;
};

// Resolution lookup shared by Glide 2.x (0x0..0xF) and Glide 3.x (0x0..0x17).
ResolutionDims ResolveResolution(uint32_t resolutionEnum);

// Lifecycle & initialization helpers.
void ConfigureTmuMemoryLimits();
void InitGlide(const char* apiTag, void (*resetFrontendState)(),
               CardModel defaultModel = CardModel::Voodoo2,
               ApiVersion defaultGlide2Api = ApiVersion::GLIDE_2_56,
               bool hasCustomDefaultGlide2Api = false);
void EnsureEngineInitializedSlow(
    void (*resetFrontendState)(),
    CardModel defaultModel = CardModel::Voodoo2,
    ApiVersion defaultGlide2Api = ApiVersion::GLIDE_2_56,
    bool hasCustomDefaultGlide2Api = false);
inline void EnsureEngineInitialized(
    void (*resetFrontendState)(),
    CardModel defaultModel = CardModel::Voodoo2,
    ApiVersion defaultGlide2Api = ApiVersion::GLIDE_2_56,
    bool hasCustomDefaultGlide2Api = false) {
  if (__builtin_expect(
          BackendManager::GetInstance().GetBackend() != nullptr, 1)) {
    return;
  }
  EnsureEngineInitializedSlow(resetFrontendState, defaultModel,
                              defaultGlide2Api, hasCustomDefaultGlide2Api);
}
void ShutdownGlide(const char* apiTag);
void CloseWindow(const char* logMessage);

// Window clear/swap/buffer helpers.
void ClearBuffer(uint32_t color, uint8_t alpha, uint32_t depth);
void ClearBufferExt(uint32_t color, uint8_t alpha, uint32_t depth,
                    uint8_t stencil);
void SwapBuffers();
void SetRenderBuffer(uint32_t buffer);
void SstIdle();

// Shared state synchronization & backend dispatchers.
void ApplySharedStateToBackend(const SharedFrontendState& st,
                               uint32_t sstOrigin, bool includeTexInvert);
void ApplyPostWinOpenOverrides(SharedFrontendState& st, uint32_t colorFormat,
                               int reqColBuffers, int reqAuxBuffers);
void SetGammaCorrection(float value);
void SetGammaCorrectionRGB(float red, float green, float blue);
uint64_t GetBoundsCheckViolationCount();
void SetClipWindow(SharedFrontendState& st, uint32_t minx, uint32_t miny,
                   uint32_t maxx, uint32_t maxy);
void SetColorCombine(SharedFrontendState& st, uint32_t fnc, uint32_t factor,
                     uint32_t local, uint32_t other, bool invert);
void SetAlphaCombine(SharedFrontendState& st, uint32_t fnc, uint32_t factor,
                     uint32_t local, uint32_t other, bool invert);
void SetTexCombine(SharedFrontendState& st, uint32_t tmu, uint32_t rgbFnc,
                   uint32_t rgbFactor, uint32_t alphaFnc, uint32_t alphaFactor,
                   bool rgbInvert, bool alphaInvert, bool forwardInverts);
void SetAlphaBlendFunction(SharedFrontendState& st, uint32_t rgbSf,
                           uint32_t rgbDf, uint32_t alphaSf, uint32_t alphaDf);
void SetAlphaBlendFunctionExt(SharedFrontendState& st, uint32_t rgbSf,
                              uint32_t rgbDf, uint32_t rgbOp, uint32_t alphaSf,
                              uint32_t alphaDf, uint32_t alphaOp);
void SetColorCombineExt(SharedFrontendState& st, uint32_t a, uint32_t aMode,
                        uint32_t b, uint32_t bMode, uint32_t c, bool cInvert,
                        uint32_t d, bool dInvert, uint32_t shift, bool invert);
void SetAlphaCombineExt(SharedFrontendState& st, uint32_t a, uint32_t aMode,
                        uint32_t b, uint32_t bMode, uint32_t c, bool cInvert,
                        uint32_t d, bool dInvert, uint32_t shift, bool invert);
void SetTexColorCombineExt(SharedFrontendState& st, uint32_t tmu, uint32_t a,
                           uint32_t aMode, uint32_t b, uint32_t bMode,
                           uint32_t c, bool cInvert, uint32_t d, bool dInvert,
                           uint32_t shift, bool invert);
void SetTexAlphaCombineExt(SharedFrontendState& st, uint32_t tmu, uint32_t a,
                           uint32_t aMode, uint32_t b, uint32_t bMode,
                           uint32_t c, bool cInvert, uint32_t d, bool dInvert,
                           uint32_t shift, bool invert);
void SetTmuConstantColor(SharedFrontendState& st, uint32_t tmu, uint32_t value);
void SetAlphaTestFunction(SharedFrontendState& st, uint32_t fnc);
void SetAlphaTestReferenceValue(SharedFrontendState& st, uint32_t refVal);
void SetTexFilterMode(SharedFrontendState& st, uint32_t tmu, uint32_t minFilter,
                      uint32_t magFilter);
void SetTexClampMode(SharedFrontendState& st, uint32_t tmu, uint32_t sClamp,
                     uint32_t tClamp);
void SetTexMipMapMode(SharedFrontendState& st, uint32_t tmu, uint32_t mode,
                      bool lodBlend);
void SetTexLodBias(SharedFrontendState& st, uint32_t tmu, float bias);
void SetTexDetailControl(SharedFrontendState& st, uint32_t tmu, int32_t lodBias,
                         uint8_t detailScale, float detailMax);
void BindTexSource(SharedFrontendState& st, uint32_t tmu,
                   uint32_t startAddress);
void SetDepthMode(SharedFrontendState& st, uint32_t mode);
void SetDepthFunction(SharedFrontendState& st, uint32_t fnc);
void SetDepthMask(SharedFrontendState& st, bool mask);
void SetDepthBias(SharedFrontendState& st, int32_t level);
void SetSstOrigin(uint32_t& sstOrigin, uint32_t origin);
void SetCullMode(SharedFrontendState& st, uint32_t mode);
void SetConstantColor(SharedFrontendState& st, uint32_t value);
void SetColorMask(SharedFrontendState& st, bool rgb, bool alpha);
void SetColorMaskExt(SharedFrontendState& st, bool r, bool g, bool b, bool a);
void SetStencilMode(SharedFrontendState& st, bool enabled);
void SetStencilFunc(SharedFrontendState& st, uint32_t compareOp, uint8_t refVal,
                    uint8_t readMask);
void SetStencilMask(SharedFrontendState& st, uint8_t writeMask);
void SetStencilOp(SharedFrontendState& st, uint32_t failOp, uint32_t zFailOp,
                  uint32_t zPassOp);
void SetDitherMode(SharedFrontendState& st, uint32_t mode);
void SetChromakeyMode(SharedFrontendState& st, uint32_t mode);
void SetChromakeyValue(SharedFrontendState& st, uint32_t value);
void SetChromakeyRange(SharedFrontendState& st, uint32_t minColor,
                       uint32_t maxColor, uint32_t mode);
void SetTexChromakeyMode(SharedFrontendState& st, uint32_t tmu, uint32_t mode);
void SetTexChromakeyRange(SharedFrontendState& st, uint32_t tmu,
                          uint32_t minColor, uint32_t maxColor, uint32_t mode);
void SetFogMode(SharedFrontendState& st, uint32_t unifiedMode);
void SetFogColor(SharedFrontendState& st, uint32_t fogColor);
void SetFogTable(SharedFrontendState& st, const uint8_t* ft);
void DisableAllEffects(SharedFrontendState& st, bool clearCachedFogMode);
void LoadGammaTable(uint32_t nentries, uint32_t* red, uint32_t* green,
                    uint32_t* blue);
void GetGammaTable(uint32_t nentries, uint32_t* red, uint32_t* green,
                   uint32_t* blue);
int EncodeRLE16(void* dst, const void* src, uint32_t width, uint32_t height);

// Vertex sanitization, primitive batch dispatch, and telemetry helpers.
inline std::atomic<bool> g_anyTmuTableDirty{false};
inline std::atomic<bool> g_boundsCheckEnabled{false};
void CheckVertexBoundsSlow(const SharedFrontendState& st,
                           const ModernVertex& mv);
void SyncTexturesBeforeDrawSlow(SharedFrontendState& st);
inline void SyncTexturesBeforeDraw(SharedFrontendState& st) {
  if (__builtin_expect(
          g_anyTmuTableDirty.load(std::memory_order_acquire) ||
              LfbManager::HasDeferredWrites(),
          0)) {
    SyncTexturesBeforeDrawSlow(st);
  }
}

inline void SanitizeVertex(const SharedFrontendState& st, ModernVertex& mv) {
  if (__builtin_expect(g_boundsCheckEnabled.load(std::memory_order_relaxed), 0)) {
    CheckVertexBoundsSlow(st, mv);
  }
  if (st.depthMode == 0 && (st.fogMode & 0x0Fu) != 3u && st.alphaLocal != 2u) {
    mv.pos[2] = 0.0f;
  }
  if (st.boundTex[0] == kUnboundTexAddress &&
      st.boundTex[1] == kUnboundTexAddress &&
      st.fogMode == 0 && st.depthMode != 2 && st.depthMode != 4) {
    mv.pos[3] = 1.0f;
  }
}

inline void UnwrapCoherent12x4Axis(float& a, float& b, float& c) noexcept {
  // Authentic 3dfx SST-1 (Voodoo Graphics) / CVG (Voodoo2) hardware writes
  // screen-space vertex coordinates into 16-bit signed 12.4 fixed-point
  // registers (range [-2048.0, +2047.9375], wrap period 4096.0 px). Only
  // unwrap an axis when all three vertices fit inside a single 2048 px span
  // shifted by a non-zero integer multiple of 4096 px (leaving large unclipped
  // frustum triangles intact while faithfully recovering wrapped HUD/menu
  // quads such as Formula 1's +/-20480 px font glyphs).
  constexpr float kPeriod = 4096.0f;
  constexpr float kHalf = 2048.0f;
  const float lo = (a < b) ? ((a < c) ? a : c) : ((b < c) ? b : c);
  const float hi = (a > b) ? ((a > c) ? a : c) : ((b > c) ? b : c);
  if (__builtin_expect(lo >= -kHalf && hi < kHalf, 1)) return;
  if ((hi - lo) >= kHalf) return;
  const float mid = 0.5f * (lo + hi);
  const float period = std::floor((mid + kHalf) / kPeriod);
  if (period != 0.0f && std::fabs(period) <= 128.0f) {
    const float shift = period * kPeriod;
    a -= shift;
    b -= shift;
    c -= shift;
  }
}

inline void SanitizeTriangle(const SharedFrontendState& st, ModernVertex& va,
                             ModernVertex& vb, ModernVertex& vc) {
  if (__builtin_expect(g_boundsCheckEnabled.load(std::memory_order_relaxed), 0)) {
    CheckVertexBoundsSlow(st, va);
    CheckVertexBoundsSlow(st, vb);
    CheckVertexBoundsSlow(st, vc);
  }
  UnwrapCoherent12x4Axis(va.pos[0], vb.pos[0], vc.pos[0]);
  UnwrapCoherent12x4Axis(va.pos[1], vb.pos[1], vc.pos[1]);
  if (st.depthMode == 0 && (st.fogMode & 0x0Fu) != 3u && st.alphaLocal != 2u) {
    va.pos[2] = 0.0f;
    vb.pos[2] = 0.0f;
    vc.pos[2] = 0.0f;
  }
  if (st.boundTex[0] == kUnboundTexAddress &&
      st.boundTex[1] == kUnboundTexAddress &&
      st.fogMode == 0 && st.depthMode != 2 && st.depthMode != 4) {
    va.pos[3] = 1.0f;
    vb.pos[3] = 1.0f;
    vc.pos[3] = 1.0f;
  }
}

void DrawVertexList(SharedFrontendState& st, uint32_t mode, uint32_t count,
                    const ModernVertex* vertices, bool allowPointsAndLines);
void GetTriStats(uint32_t* processed, uint32_t* drawn);
void ResetTriStats();
void GetPerfStats(uint32_t& outPixelsIn, uint32_t& outChromaFail);
void ResetPerfStats();

// LFB helpers.
bool LfbReadRegion(uint32_t srcBuf, uint32_t srcX, uint32_t srcY,
                   uint32_t srcWidth, uint32_t srcHeight, uint32_t dstStride,
                   void* dstData);
bool LfbWriteRegion(uint32_t dstBuf, uint32_t dstX, uint32_t dstY,
                    uint32_t srcFmt, uint32_t srcWidth, uint32_t srcHeight,
                    int32_t srcStride, const void* srcData,
                    const SharedFrontendState* pipeState = nullptr);
inline bool IsLfbPixelPipelineOpaque(const SharedFrontendState& st) noexcept {
  return st.chromakeyMode == 0u &&
         st.chromakeyRangeMode == 0u &&
         st.rgbSrcBlend == LfbManager::kBlendOne &&
         st.rgbDstBlend == LfbManager::kBlendZero &&
         st.rgbBlendOp == 0u;
}
bool LfbUnlockWithState(const SharedFrontendState& st, uint32_t type,
                        uint32_t buffer);
void FlushActiveLfbWriteLock(const SharedFrontendState& st);

// String & 3df texture file helpers.
const char* GetRendererString();
int32_t Map3dfAspectToGlide2(int aspectW, int aspectH);
int32_t Map3dfLodToGlide2(int dim);
int32_t Map3dfAspectToGlide3(int aspectW, int aspectH);
int32_t Map3dfLodToGlide3(int dim);
bool Load3dfPixelsAndPalette(const char* filename, uint32_t format,
                             uint32_t* paletteOut256, void* pixelDataOut);

// Splash / ShamelessPlug / DOSBox handshake helpers.
bool ShouldRenderShamelessPlug(bool appEnabled);
void RenderShamelessPlug();
void RenderSplash(float x, float y, float w, float h, uint32_t frame,
                  void (*callback)(int frame));
void ResetAutoSplashState();
bool MaybeRunAutoStartupSplash(uint32_t width, uint32_t height,
                               void (*invokeSplash)(uint32_t, uint32_t));
void HandleDosboxSetConfig(const char* apiTag, uint32_t flags, void* magic);
void HandleDosboxSetConfigRes(const char* apiTag, int res, void (*swap12)());

}  // namespace EntryCommon
}  // namespace GlideWrapper
