#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>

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

// Shared state serialization helpers (Glide 2.x 312-byte packed & Glide 3.x
// opaque state buffers share identical logical fields with API-specific widths).
void SanitizeClipWindowToBackend(SharedFrontendState& st, uint32_t clipMinX,
                                 uint32_t clipMinY, uint32_t clipMaxX,
                                 uint32_t clipMaxY);
void SanitizeTexDetail(SharedFrontendState& st, int tmu, int32_t bias,
                       uint8_t scale, float detailMax);
void ApplyRestoredTexChromaRange(SharedFrontendState& st, bool hasRangeState,
                                 uint32_t range0, uint32_t range1);
void ApplyRestoredLfbExtState(SharedFrontendState& st, uint16_t constantDepth,
                              bool writeColorSwizzle,
                              bool writeColorSwizzleSwap);

template <typename SerializedState>
void PackSharedFrontendState(const SharedFrontendState& st, uint32_t sstOrigin,
                             SerializedState& ws) {
  ws.depthMode = static_cast<std::decay_t<decltype(ws.depthMode)>>(st.depthMode);
  ws.depthCompare =
      static_cast<std::decay_t<decltype(ws.depthCompare)>>(st.depthCompare);
  ws.depthMask = static_cast<std::decay_t<decltype(ws.depthMask)>>(
      st.depthMask ? 1 : 0);
  ws.depthBias = st.depthBias;
  ws.alphaTestOp =
      static_cast<std::decay_t<decltype(ws.alphaTestOp)>>(st.alphaTestOp);
  ws.alphaTestRef =
      static_cast<std::decay_t<decltype(ws.alphaTestRef)>>(st.alphaTestRef);
  for (int i = 0; i < 2; ++i) {
    ws.clampS[i] =
        static_cast<std::decay_t<decltype(ws.clampS[i])>>(st.clampS[i]);
    ws.clampT[i] =
        static_cast<std::decay_t<decltype(ws.clampT[i])>>(st.clampT[i]);
    ws.minFilter[i] =
        static_cast<std::decay_t<decltype(ws.minFilter[i])>>(st.minFilter[i]);
    ws.magFilter[i] =
        static_cast<std::decay_t<decltype(ws.magFilter[i])>>(st.magFilter[i]);
  }
  ws.colorFunc = static_cast<std::decay_t<decltype(ws.colorFunc)>>(st.colorFunc);
  ws.colorFactor =
      static_cast<std::decay_t<decltype(ws.colorFactor)>>(st.colorFactor);
  ws.colorLocal =
      static_cast<std::decay_t<decltype(ws.colorLocal)>>(st.colorLocal);
  ws.colorOther =
      static_cast<std::decay_t<decltype(ws.colorOther)>>(st.colorOther);
  ws.colorInvert = static_cast<std::decay_t<decltype(ws.colorInvert)>>(
      st.colorInvert ? 1 : 0);
  ws.alphaFunc = static_cast<std::decay_t<decltype(ws.alphaFunc)>>(st.alphaFunc);
  ws.alphaFactor =
      static_cast<std::decay_t<decltype(ws.alphaFactor)>>(st.alphaFactor);
  ws.alphaLocal =
      static_cast<std::decay_t<decltype(ws.alphaLocal)>>(st.alphaLocal);
  ws.alphaOther =
      static_cast<std::decay_t<decltype(ws.alphaOther)>>(st.alphaOther);
  ws.alphaInvert = static_cast<std::decay_t<decltype(ws.alphaInvert)>>(
      st.alphaInvert ? 1 : 0);
  for (int i = 0; i < 2; ++i) {
    ws.texRgbFunc[i] =
        static_cast<std::decay_t<decltype(ws.texRgbFunc[i])>>(st.texRgbFunc[i]);
    ws.texRgbFactor[i] =
        static_cast<std::decay_t<decltype(ws.texRgbFactor[i])>>(
            st.texRgbFactor[i]);
    ws.texAlphaFunc[i] =
        static_cast<std::decay_t<decltype(ws.texAlphaFunc[i])>>(
            st.texAlphaFunc[i]);
    ws.texAlphaFactor[i] =
        static_cast<std::decay_t<decltype(ws.texAlphaFactor[i])>>(
            st.texAlphaFactor[i]);
  }
  std::memcpy(ws.boundTex, st.boundTex, sizeof(st.boundTex));
  ws.constantColor = st.constantColor;
  ws.rgbSrcBlend =
      static_cast<std::decay_t<decltype(ws.rgbSrcBlend)>>(st.rgbSrcBlend);
  ws.rgbDstBlend =
      static_cast<std::decay_t<decltype(ws.rgbDstBlend)>>(st.rgbDstBlend);
  ws.alphaSrcBlend =
      static_cast<std::decay_t<decltype(ws.alphaSrcBlend)>>(st.alphaSrcBlend);
  ws.alphaDstBlend =
      static_cast<std::decay_t<decltype(ws.alphaDstBlend)>>(st.alphaDstBlend);
  ws.cullMode = static_cast<std::decay_t<decltype(ws.cullMode)>>(st.cullMode);
  ws.sstOrigin = static_cast<std::decay_t<decltype(ws.sstOrigin)>>(sstOrigin);
  ws.clipMinX = st.clipMinX;
  ws.clipMinY = st.clipMinY;
  ws.clipMaxX = st.clipMaxX;
  ws.clipMaxY = st.clipMaxY;
  ws.fogMode = static_cast<std::decay_t<decltype(ws.fogMode)>>(st.fogMode);
  ws.fogColor = st.fogColor;
  std::memcpy(ws.fogTable, st.fogTable, sizeof(st.fogTable));
  ws.colorMaskRgb = static_cast<std::decay_t<decltype(ws.colorMaskRgb)>>(
      st.colorMaskRgb ? 1 : 0);
  ws.colorMaskAlpha = static_cast<std::decay_t<decltype(ws.colorMaskAlpha)>>(
      st.colorMaskAlpha ? 1 : 0);
  ws.chromakeyMode =
      static_cast<std::decay_t<decltype(ws.chromakeyMode)>>(st.chromakeyMode);
  ws.chromakeyValue = st.chromakeyValue;
  ws.chromakeyRangeMin = st.chromakeyRangeMin;
  ws.chromakeyRangeMax = st.chromakeyRangeMax;
  ws.chromakeyRangeMode =
      static_cast<std::decay_t<decltype(ws.chromakeyRangeMode)>>(
          st.chromakeyRangeMode);
  for (int i = 0; i < 2; ++i) {
    ws.texChromaState[i].mode =
        static_cast<std::decay_t<decltype(ws.texChromaState[i].mode)>>(
            st.texChromaState[i].mode);
    ws.texChromaState[i].minColor = st.texChromaState[i].minColor;
    ws.texChromaState[i].maxColor = st.texChromaState[i].maxColor;
    ws.mipmapMode[i] =
        static_cast<std::decay_t<decltype(ws.mipmapMode[i])>>(st.mipmapMode[i]);
    ws.lodBlend[i] = static_cast<std::decay_t<decltype(ws.lodBlend[i])>>(
        st.lodBlend[i] ? 1 : 0);
    ws.texDetailBias[i] =
        static_cast<std::decay_t<decltype(ws.texDetailBias[i])>>(
            st.texDetailBias[i]);
    ws.texDetailScale[i] = st.texDetailScale[i];
    ws.texDetailMax[i] = st.texDetailMax[i];
    ws.texChromaRangeMode[i] =
        static_cast<std::decay_t<decltype(ws.texChromaRangeMode[i])>>(
            st.texChromaState[i].rangeMode);
  }
  std::memcpy(ws.texLodBias, st.texLodBias, sizeof(st.texLodBias));
  ws.ditherMode =
      static_cast<std::decay_t<decltype(ws.ditherMode)>>(st.ditherMode);
  ws.lfbConstantAlpha = st.lfbConstantAlpha;
  ws.lfbWriteColorFormat = st.lfbWriteColorFormat;
  ws.lfbConstantDepth = st.lfbConstantDepth;
  ws.lfbWriteColorSwizzle = st.lfbWriteColorSwizzle ? 1u : 0u;
  ws.lfbWriteColorSwizzleSwap = st.lfbWriteColorSwizzleSwap ? 1u : 0u;
}

template <typename SerializedState>
void UnpackSharedFrontendState(const SerializedState& ws,
                               SharedFrontendState& st, uint32_t& sstOrigin,
                               uint32_t maxDepthMode,
                               bool sanitizeFilterAndMipmap) {
  st.depthMode = (ws.depthMode > maxDepthMode) ? 0u : ws.depthMode;
  st.depthCompare = (ws.depthCompare > 7u) ? 1u : ws.depthCompare;  // GR_CMP_LESS
  st.depthMask = ws.depthMask != 0;
  st.depthBias = ws.depthBias;
  st.alphaTestOp = (ws.alphaTestOp > 7u) ? 7u : ws.alphaTestOp;  // GR_CMP_ALWAYS
  st.alphaTestRef = ws.alphaTestRef;
  for (int i = 0; i < 2; ++i) {
    st.clampS[i] = (ws.clampS[i] > 2u) ? 0u : ws.clampS[i];
    st.clampT[i] = (ws.clampT[i] > 2u) ? 0u : ws.clampT[i];
    if (sanitizeFilterAndMipmap) {
      st.minFilter[i] = (ws.minFilter[i] > 1u) ? 0u : ws.minFilter[i];
      st.magFilter[i] = (ws.magFilter[i] > 1u) ? 0u : ws.magFilter[i];
      st.mipmapMode[i] = (ws.mipmapMode[i] > 2u) ? 0u : ws.mipmapMode[i];
    } else {
      st.minFilter[i] = ws.minFilter[i];
      st.magFilter[i] = ws.magFilter[i];
      st.mipmapMode[i] = ws.mipmapMode[i];
    }
    st.lodBlend[i] = ws.lodBlend[i] != 0;
  }
  st.colorFunc = ws.colorFunc;
  st.colorFactor = ws.colorFactor;
  st.colorLocal = ws.colorLocal;
  st.colorOther = ws.colorOther;
  st.colorInvert = ws.colorInvert != 0;
  st.alphaFunc = ws.alphaFunc;
  st.alphaFactor = ws.alphaFactor;
  st.alphaLocal = ws.alphaLocal;
  st.alphaOther = ws.alphaOther;
  st.alphaInvert = ws.alphaInvert != 0;
  for (int i = 0; i < 2; ++i) {
    st.texRgbFunc[i] = ws.texRgbFunc[i];
    st.texRgbFactor[i] = ws.texRgbFactor[i];
    st.texAlphaFunc[i] = ws.texAlphaFunc[i];
    st.texAlphaFactor[i] = ws.texAlphaFactor[i];
  }
  std::memcpy(st.boundTex, ws.boundTex, sizeof(st.boundTex));
  st.constantColor = ws.constantColor;
  st.rgbSrcBlend = (ws.rgbSrcBlend > 15u) ? 4u : ws.rgbSrcBlend;  // GR_BLEND_ONE
  st.rgbDstBlend = (ws.rgbDstBlend > 15u) ? 0u : ws.rgbDstBlend;  // GR_BLEND_ZERO
  st.alphaSrcBlend = (ws.alphaSrcBlend > 15u) ? 4u : ws.alphaSrcBlend;
  st.alphaDstBlend = (ws.alphaDstBlend > 15u) ? 0u : ws.alphaDstBlend;
  st.cullMode = (ws.cullMode > 2u) ? 0u : ws.cullMode;  // GR_CULL_DISABLE
  sstOrigin = (ws.sstOrigin > 1u) ? 0u : ws.sstOrigin;
  SanitizeClipWindowToBackend(st, ws.clipMinX, ws.clipMinY, ws.clipMaxX,
                              ws.clipMaxY);
  st.fogMode = ws.fogMode;
  st.fogColor = ws.fogColor;
  std::memcpy(st.fogTable, ws.fogTable, sizeof(st.fogTable));
  st.colorMaskRgb = ws.colorMaskRgb != 0;
  st.colorMaskAlpha = ws.colorMaskAlpha != 0;
  st.chromakeyMode = ws.chromakeyMode;
  st.chromakeyValue = ws.chromakeyValue;
  st.chromakeyRangeMin = ws.chromakeyRangeMin;
  st.chromakeyRangeMax = ws.chromakeyRangeMax;
  st.chromakeyRangeMode = ws.chromakeyRangeMode;
  for (int i = 0; i < 2; ++i) {
    st.texChromaState[i].mode = ws.texChromaState[i].mode;
    st.texChromaState[i].minColor = ws.texChromaState[i].minColor;
    st.texChromaState[i].maxColor = ws.texChromaState[i].maxColor;
  }
  std::memcpy(st.texLodBias, ws.texLodBias, sizeof(st.texLodBias));
  st.ditherMode = (ws.ditherMode > 2u) ? 0u : ws.ditherMode;
  st.lfbConstantAlpha = ws.lfbConstantAlpha;
  st.lfbWriteColorFormat = ws.lfbWriteColorFormat;
}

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
