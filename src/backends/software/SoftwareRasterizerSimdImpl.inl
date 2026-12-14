// Shared ISA-generic SIMD triangle rasterizer implementation.
// Included ONLY from ISA-isolated translation units:
//   - SoftwareRasterizerSimd.cpp    (-mavx2 -mfma, 2x4 = 8 pixels via SimdTraits8)
//   - SoftwareRasterizerAvx512.cpp  (-mavx512f/dq/bw/vl, 4x4 = 16 pixels via SimdTraits16)
// Never include this file from baseline TUs!

namespace GlideWrapper {

namespace {

inline bool IsPow2(uint32_t v) { return v != 0u && (v & (v - 1u)) == 0u; }

inline int Pow2Shift(uint32_t v) {
  int s = 0;
  while (v > 1u) {
    v >>= 1;
    ++s;
  }
  return s;
}

template <typename SimdF>
inline SimdF GetBlendFactorSIMD(uint32_t mode, const SimdF& srcC,
                                 const SimdF& preFogC, const SimdF& dstC,
                                 const SimdF& srcA, const SimdF& dstA,
                                 bool isDest) {
  switch (mode) {
    case 0:
      return SimdF(0.0f);
    case 1:
      return srcA;
    case 2:
      return isDest ? srcC : dstC;
    case 3:
      return dstA;
    case 4:
      return SimdF(1.0f);
    case 5:
      return SimdF(1.0f) - srcA;
    case 6:
      return isDest ? (SimdF(1.0f) - srcC) : (SimdF(1.0f) - dstC);
    case 7:
      return SimdF(1.0f) - dstA;
    case 8:
      return isDest ? dstC : srcC;
    case 9:
      return isDest ? (SimdF(1.0f) - dstC) : (SimdF(1.0f) - srcC);
    case 15:
      return isDest ? preFogC : Min(srcA, SimdF(1.0f) - dstA);
    default:
      return SimdF(1.0f);
  }
}

template <typename SimdI, typename SimdM>
inline SimdI MirrorCoordSIMD(const SimdI& coord, uint32_t size) {
  SimdI doubleSize(static_cast<int>(size * 2));
  SimdI mask = doubleSize - SimdI(1);
  SimdI wrapped = coord & mask;
  SimdI limit(static_cast<int>(size));
  SimdM cond = wrapped < limit;
  return Select(cond, wrapped, mask - wrapped);
}

template <typename SimdI, typename SimdM>
inline SimdI ApplyTexChromaSIMD(const SimdI& color, uint32_t tmu,
                                 const RasterizerState& state) {
  const SimdI maskFF(0xFF);
  SimdI r = (color >> 16) & maskFF;
  SimdI g = (color >> 8) & maskFF;
  SimdI b = color & maskFF;

  const bool rangeEnabled = ((state.texChromaRangeMode[tmu] >> 28) & 1u) == 1u;
  SimdM chromaMask;
  if (rangeEnabled) {
    const uint32_t minArgb =
        GrColorToCanonicalArgb(state.texChromaMin[tmu], state.pixelFormatOverride);
    const uint32_t maxArgb =
        GrColorToCanonicalArgb(state.texChromaMax[tmu], state.pixelFormatOverride);
    SimdI minR(static_cast<int32_t>((minArgb >> 16) & 0xFF));
    SimdI minG(static_cast<int32_t>((minArgb >> 8) & 0xFF));
    SimdI minB(static_cast<int32_t>(minArgb & 0xFF));

    SimdI maxR(static_cast<int32_t>((maxArgb >> 16) & 0xFF));
    SimdI maxG(static_cast<int32_t>((maxArgb >> 8) & 0xFF));
    SimdI maxB(static_cast<int32_t>(maxArgb & 0xFF));

    SimdM rMatch = (r >= minR) & (r <= maxR);
    SimdM gMatch = (g >= minG) & (g <= maxG);
    SimdM bMatch = (b >= minB) & (b <= maxB);

    const bool blueExcl = ((state.texChromaRangeMode[tmu] >> 24) & 1u) == 1u;
    const bool greenExcl = ((state.texChromaRangeMode[tmu] >> 25) & 1u) == 1u;
    const bool redExcl = ((state.texChromaRangeMode[tmu] >> 26) & 1u) == 1u;

    SimdM rRes = redExcl ? !rMatch : rMatch;
    SimdM gRes = greenExcl ? !gMatch : gMatch;
    SimdM bRes = blueExcl ? !bMatch : bMatch;

    const bool unionMode = ((state.texChromaRangeMode[tmu] >> 27) & 1u) == 1u;
    chromaMask = unionMode ? (rRes | gRes | bRes) : (rRes & gRes & bRes);
  } else {
    const uint32_t chArgb =
        GrColorToCanonicalArgb(state.texChromaMin[tmu], state.pixelFormatOverride);
    SimdI chromaR(static_cast<int32_t>((chArgb >> 16) & 0xFF));
    SimdI chromaG(static_cast<int32_t>((chArgb >> 8) & 0xFF));
    SimdI chromaB(static_cast<int32_t>(chArgb & 0xFF));

    chromaMask = (r == chromaR) & (g == chromaG) & (b == chromaB);
  }
  return Select(chromaMask, SimdI(0), color);
}

template <typename SimdF, typename SimdI>
__attribute__((always_inline)) inline SimdF ChannelFloatSIMD(
    const SimdI& color, int shift, const SimdI& maskFF) {
  return SimdF::Convert((color >> shift) & maskFF);
}

template <typename SimdF, typename SimdI, typename SimdM>
__attribute__((always_inline)) inline TmuColorVec<SimdF> SampleTextureLevelSIMD(
    const uint32_t* levelPixels, uint32_t levelW, uint32_t levelH,
    uint32_t levelWMask, uint32_t levelHMask, bool isPow2W, int levelWShift,
    const SimdF& lTexU, const SimdF& lTexV, uint32_t clampS, uint32_t clampT,
    uint32_t minFilter, bool texChromaEnabled, uint32_t tmuIdx,
    const RasterizerState& state) {
  const SimdI maskFF(0xFF);
  const SimdF inv255(1.0f / 255.0f);

  if (minFilter == 1) {  // BILINEAR
    const SimdF half(0.5f);
    SimdF u_sub = lTexU - half;
    SimdF v_sub = lTexV - half;
    SimdF floor_u = Floor(u_sub);
    SimdF floor_v = Floor(v_sub);
    SimdI u0_vec = SimdI::Convert(floor_u);
    SimdI v0_vec = SimdI::Convert(floor_v);

    const SimdI oneI(1);
    SimdI u1_vec = u0_vec + oneI;
    SimdI v1_vec = v0_vec + oneI;

    SimdI x0, x1, y0, y1;
    if (clampS == 0) {
      SimdI mask(static_cast<int>(levelWMask));
      x0 = u0_vec & mask;
      x1 = u1_vec & mask;
    } else if (clampS == 1) {
      SimdI zeroI(0);
      SimdI limit(static_cast<int>(levelW - 1));
      x0 = Max(zeroI, Min(limit, u0_vec));
      x1 = Max(zeroI, Min(limit, u1_vec));
    } else {
      x0 = MirrorCoordSIMD<SimdI, SimdM>(u0_vec, levelW);
      x1 = MirrorCoordSIMD<SimdI, SimdM>(u1_vec, levelW);
    }

    if (clampT == 0) {
      SimdI mask(static_cast<int>(levelHMask));
      y0 = v0_vec & mask;
      y1 = v1_vec & mask;
    } else if (clampT == 1) {
      SimdI zeroI(0);
      SimdI limit(static_cast<int>(levelH - 1));
      y0 = Max(zeroI, Min(limit, v0_vec));
      y1 = Max(zeroI, Min(limit, v1_vec));
    } else {
      y0 = MirrorCoordSIMD<SimdI, SimdM>(v0_vec, levelH);
      y1 = MirrorCoordSIMD<SimdI, SimdM>(v1_vec, levelH);
    }

    SimdI y0Row, y1Row;
    if (isPow2W) {
      y0Row = y0 << levelWShift;
      y1Row = y1 << levelWShift;
    } else {
      SimdI levelW_vec(static_cast<int>(levelW));
      y0Row = y0 * levelW_vec;
      y1Row = y1 * levelW_vec;
    }

    SimdI c00 = SimdI::Gather(levelPixels, y0Row + x0);
    SimdI c10 = SimdI::Gather(levelPixels, y0Row + x1);
    SimdI c01 = SimdI::Gather(levelPixels, y1Row + x0);
    SimdI c11 = SimdI::Gather(levelPixels, y1Row + x1);

    if (texChromaEnabled) {
      c00 = ApplyTexChromaSIMD<SimdI, SimdM>(c00, tmuIdx, state);
      c10 = ApplyTexChromaSIMD<SimdI, SimdM>(c10, tmuIdx, state);
      c01 = ApplyTexChromaSIMD<SimdI, SimdM>(c01, tmuIdx, state);
      c11 = ApplyTexChromaSIMD<SimdI, SimdM>(c11, tmuIdx, state);
    }

    const SimdF one(1.0f);
    SimdF fx = u_sub - floor_u;
    SimdF fy = v_sub - floor_v;
    SimdF om_fx = one - fx;
    SimdF fy_s = fy * inv255;
    SimdF om_fy_s = (one - fy) * inv255;

    SimdF w00_f = om_fx * om_fy_s;
    SimdF w10_f = fx * om_fy_s;
    SimdF w01_f = om_fx * fy_s;
    SimdF w11_f = fx * fy_s;

    SimdF r = Fma(ChannelFloatSIMD<SimdF, SimdI>(c00, 16, maskFF), w00_f,
                   Fma(ChannelFloatSIMD<SimdF, SimdI>(c10, 16, maskFF), w10_f,
                       Fma(ChannelFloatSIMD<SimdF, SimdI>(c01, 16, maskFF), w01_f,
                           ChannelFloatSIMD<SimdF, SimdI>(c11, 16, maskFF) * w11_f)));
    SimdF g = Fma(ChannelFloatSIMD<SimdF, SimdI>(c00, 8, maskFF), w00_f,
                   Fma(ChannelFloatSIMD<SimdF, SimdI>(c10, 8, maskFF), w10_f,
                       Fma(ChannelFloatSIMD<SimdF, SimdI>(c01, 8, maskFF), w01_f,
                           ChannelFloatSIMD<SimdF, SimdI>(c11, 8, maskFF) * w11_f)));
    SimdF b = Fma(SimdF::Convert(c00 & maskFF), w00_f,
                   Fma(SimdF::Convert(c10 & maskFF), w10_f,
                       Fma(SimdF::Convert(c01 & maskFF), w01_f,
                           SimdF::Convert(c11 & maskFF) * w11_f)));
    SimdF a_val = Fma(ChannelFloatSIMD<SimdF, SimdI>(c00, 24, maskFF), w00_f,
                       Fma(ChannelFloatSIMD<SimdF, SimdI>(c10, 24, maskFF), w10_f,
                           Fma(ChannelFloatSIMD<SimdF, SimdI>(c01, 24, maskFF), w01_f,
                               ChannelFloatSIMD<SimdF, SimdI>(c11, 24, maskFF) * w11_f)));

    return {r, g, b, a_val};
  } else {  // POINT
    const SimdF eps(0.0001f);
    SimdI u0_vec = SimdI::Convert(lTexU + eps);
    SimdI v0_vec = SimdI::Convert(lTexV + eps);

    SimdI x0, y0;
    if (clampS == 0) {
      x0 = u0_vec & SimdI(static_cast<int>(levelWMask));
    } else if (clampS == 1) {
      x0 = Max(SimdI(0), Min(SimdI(static_cast<int>(levelW - 1)), u0_vec));
    } else {
      x0 = MirrorCoordSIMD<SimdI, SimdM>(u0_vec, levelW);
    }

    if (clampT == 0) {
      y0 = v0_vec & SimdI(static_cast<int>(levelHMask));
    } else if (clampT == 1) {
      y0 = Max(SimdI(0), Min(SimdI(static_cast<int>(levelH - 1)), v0_vec));
    } else {
      y0 = MirrorCoordSIMD<SimdI, SimdM>(v0_vec, levelH);
    }

    SimdI y0Row = isPow2W ? (y0 << levelWShift)
                           : (y0 * SimdI(static_cast<int>(levelW)));
    SimdI val = SimdI::Gather(levelPixels, y0Row + x0);
    if (texChromaEnabled) {
      val = ApplyTexChromaSIMD<SimdI, SimdM>(val, tmuIdx, state);
    }

    return {ChannelFloatSIMD<SimdF, SimdI>(val, 16, maskFF) * inv255,
            ChannelFloatSIMD<SimdF, SimdI>(val, 8, maskFF) * inv255,
            SimdF::Convert(val & maskFF) * inv255,
            ChannelFloatSIMD<SimdF, SimdI>(val, 24, maskFF) * inv255};
  }
}

template <typename SimdF, typename SimdI, typename SimdM>
__attribute__((always_inline)) inline TmuColorVec<SimdF> SampleMipLevelSIMD(
    const VirtualTexture* tex, int lodIdx, const SimdF& trueS,
    const SimdF& trueT, float scaleU, float scaleV, uint32_t clampS,
    uint32_t clampT, uint32_t minFilter, bool texChromaEnabled, uint32_t tmuIdx,
    const RasterizerState& state) {
  const uint32_t* levelPixels = tex->swizzledMipLevels[lodIdx].data();
  const uint32_t levelW = std::max(1u, tex->baseWidth >> lodIdx);
  const uint32_t levelH = std::max(1u, tex->baseHeight >> lodIdx);
  const bool isPow2W = IsPow2(levelW);
  const int levelWShift = isPow2W ? Pow2Shift(levelW) : 0;
  const float invPow = 1.0f / static_cast<float>(1 << lodIdx);
  const SimdF lTexU = trueS * SimdF(scaleU * invPow);
  const SimdF lTexV = trueT * SimdF(scaleV * invPow);
  return SampleTextureLevelSIMD<SimdF, SimdI, SimdM>(levelPixels, levelW, levelH, levelW - 1u,
                                levelH - 1u, isPow2W, levelWShift, lTexU, lTexV,
                                clampS, clampT, minFilter, texChromaEnabled,
                                tmuIdx, state);
}

}  // namespace

template <typename SimdTraits, bool HasTexture, bool BlendEnabled,
          bool DitherEnabled, bool Clockwise>
void RasterizeTriangleLoopsTraits(
    uint32_t* pixels, float* depthBuffer, uint8_t* stencilBuffer, int width,
    uint32_t ssaaScale, const ModernVertex& a, const ModernVertex& b,
    const ModernVertex& c, int minX, int maxX, int minY, int maxY,
    const RasterizerState& state, float invArea, float a0, float b0, float c0,
    float a1, float b1, float c1, float a2, float b2, float c2) {
  using SimdF = typename SimdTraits::Float;
  using SimdI = typename SimdTraits::Int;
  using SimdM = typename SimdTraits::Mask;
  using TmuColorSIMD = TmuColorVec<SimdF>;

  // Cache state variables
  const uint32_t stippleMode = state.stippleMode;
  const uint32_t stipplePattern = state.stipplePattern;
  const uint32_t depthMode = state.depthMode;
  const uint32_t depthCompareOp = state.depthCompareOp;
  const bool depthMask = state.depthMask;
  const int depthBiasLevel = state.depthBiasLevel;
  const bool stencilEnabled = state.stencilEnabled;
  const uint32_t stencilCompareOp = state.stencilCompareOp;
  const uint8_t stencilRef = state.stencilRef;
  const uint8_t stencilReadMask = state.stencilReadMask;
  const uint8_t stencilWriteMask = state.stencilWriteMask;
  const uint32_t stencilFailOp = state.stencilFailOp;
  const uint32_t stencilZFailOp = state.stencilZFailOp;
  const uint32_t stencilZPassOp = state.stencilZPassOp;
  const uint32_t fogMode = state.fogMode;
  const uint32_t fogColor = state.fogColor;
  const uint32_t chromakeyMode = state.chromakeyMode;
  const uint32_t chromakeyRangeMode = state.chromakeyRangeMode;
  const uint32_t chromakeyRangeMin = state.chromakeyRangeMin;
  const uint32_t chromakeyRangeMax = state.chromakeyRangeMax;
  const uint32_t chromakeyValue = state.chromakeyValue;
  const uint32_t pixelFormatOverride = state.pixelFormatOverride;
  const uint32_t alphaTestOp = state.alphaTestOp;
  const uint32_t alphaTestRefVal = state.alphaTestRefVal;
  const bool colorMaskR = state.colorMaskR;
  const bool colorMaskG = state.colorMaskG;
  const bool colorMaskB = state.colorMaskB;
  const bool colorMaskAlpha = state.colorMaskAlpha;
  const uint32_t rgbSrcBlend = state.rgbSrcBlend;
  const uint32_t rgbDstBlend = state.rgbDstBlend;
  const uint32_t rgbBlendOp = state.rgbBlendOp;
  const uint32_t alphaSrcBlend = state.alphaSrcBlend;
  const uint32_t alphaDstBlend = state.alphaDstBlend;
  const uint32_t alphaBlendOp = state.alphaBlendOp;
  const uint32_t constantColor = state.constantColor;
  const uint32_t stwHintMask = state.stwHintMask;
  const uint32_t alphaCombinerLocal = state.alphaCombinerLocal;
  const uint32_t alphaCombinerOther = state.alphaCombinerOther;
  const uint32_t colorCombinerLocal = state.colorCombinerLocal;
  const uint32_t colorCombinerOther = state.colorCombinerOther;
  const uint32_t colorCombinerFactor = state.colorCombinerFactor;
  const uint32_t colorCombinerFunc = state.colorCombinerFunc;
  const uint32_t alphaCombinerFactor = state.alphaCombinerFactor;
  const uint32_t alphaCombinerFunc = state.alphaCombinerFunc;
  const bool alphaCombinerInvert = state.alphaCombinerInvert;
  const bool colorCombinerInvert = state.colorCombinerInvert;
  const uint32_t extColorCombine = state.extColorCombine;
  const uint32_t extAlphaCombine = state.extAlphaCombine;
  const uint32_t extTexColorCombine0 = state.extTexColorCombine[0];
  const uint32_t extTexAlphaCombine0 = state.extTexAlphaCombine[0];
  const uint32_t extTexColorCombine1 = state.extTexColorCombine[1];
  const uint32_t extTexAlphaCombine1 = state.extTexAlphaCombine[1];
  const bool anyExtCombine =
      ((extColorCombine | extAlphaCombine | extTexColorCombine0 |
        extTexAlphaCombine0 | extTexColorCombine1 | extTexAlphaCombine1) &
       0x80000000u) != 0u;

  const float depthFar = state.depthFar;
  const float depthNear = state.depthNear;
  const float depthRangeInv = (std::abs(depthFar - depthNear) > 1e-6f)
                                  ? (1.0f / (depthFar - depthNear))
                                  : 0.0f;

  float constantR = 0.0f, constantG = 0.0f, constantB = 0.0f,
        constantAlpha = 1.0f;
  UnpackGrColorNorm(constantColor, pixelFormatOverride, constantR, constantG,
                    constantB, constantAlpha);

  auto unpackTmuConstSimd = [&](uint32_t c) -> TmuColorSIMD {
    float r = 0.0f, g = 0.0f, b = 0.0f, aVal = 1.0f;
    UnpackGrColorNorm(c, pixelFormatOverride, r, g, b, aVal);
    return {SimdF(r), SimdF(g), SimdF(b), SimdF(aVal)};
  };
  const TmuColorSIMD tmuConst0_vec =
      unpackTmuConstSimd(state.tmuConstantColor[0]);
  const TmuColorSIMD tmuConst1_vec =
      unpackTmuConstSimd(state.tmuConstantColor[1]);

  const float alphaTestRef = static_cast<float>(alphaTestRefVal) / 255.0f;

  float chromaR = 0.0f, chromaG = 0.0f, chromaB = 0.0f;
  float chromaMinR = 0.0f, chromaMinG = 0.0f, chromaMinB = 0.0f;
  float chromaMaxR = 0.0f, chromaMaxG = 0.0f, chromaMaxB = 0.0f;
  if (chromakeyMode == 1) {
    bool rangeEnabled = ((chromakeyRangeMode >> 28) & 1) == 1;
    float dummyA = 0.0f;
    if (rangeEnabled) {
      UnpackGrColorNorm(chromakeyRangeMin, pixelFormatOverride, chromaMinR,
                        chromaMinG, chromaMinB, dummyA);
      UnpackGrColorNorm(chromakeyRangeMax, pixelFormatOverride, chromaMaxR,
                        chromaMaxG, chromaMaxB, dummyA);
    } else {
      UnpackGrColorNorm(chromakeyValue, pixelFormatOverride, chromaR, chromaG,
                        chromaB, dummyA);
    }
  }

  float fogR = 0.0f, fogG = 0.0f, fogB = 0.0f;
  if (fogMode != 0) {
    float dummyA = 1.0f;
    UnpackGrColorNorm(fogColor, pixelFormatOverride, fogR, fogG, fogB, dummyA);
  }

  // TMU 0 Setup
  uint32_t texW = 0;
  uint32_t texH = 0;
  uint32_t clampS = 0;
  uint32_t clampT = 0;
  uint32_t minFilter = 0;
  uint32_t magFilter = 0;
  float scaleU = 0.0f;
  float scaleV = 0.0f;
  bool mipmappingEnabled = false;
  bool lodBlend = false;
  const VirtualTexture* tex = nullptr;
  const uint32_t* tex0Mip0Pixels = nullptr;
  bool tex0IsPow2W = false;
  int tex0WShift = 0;
  const bool tex0ChromaEnabled = (state.texChromaMode[0] == 1);
  const bool tmu0Passthrough =
      (state.texCombinerRgbFunc[0] == 1 && state.texCombinerAlphaFunc[0] == 1 &&
       !state.texCombinerRgbInvert[0] && !state.texCombinerAlphaInvert[0] &&
       extTexColorCombine0 == 0u && extTexAlphaCombine0 == 0u);

  if constexpr (HasTexture) {
    tex = state.boundTex[0].get();
    if (tex && !tex->swizzledMipLevels.empty()) {
      texW = tex->baseWidth;
      texH = tex->baseHeight;
      tex0Mip0Pixels = tex->swizzledMipLevels[0].data();
      tex0IsPow2W = IsPow2(texW);
      tex0WShift = tex0IsPow2W ? Pow2Shift(texW) : 0;
      clampS = state.texClampS[0];
      clampT = state.texClampT[0];
      minFilter = state.texMinFilter[0];
      magFilter = state.texMagFilter[0];
      float maxDim = static_cast<float>(std::max(texW, texH));
      scaleU = maxDim / 256.0f;
      scaleV = maxDim / 256.0f;
      lodBlend = state.texLodBlend[0];
      mipmappingEnabled = (state.texMipMapMode[0] != 0);
    }
  }

  // TMU 1 Setup
  bool hasTexture1 = (state.boundTexAddress[1] != kUnboundTexAddress);
  uint32_t texW1 = 0;
  uint32_t texH1 = 0;
  uint32_t clampS1 = 0;
  uint32_t clampT1 = 0;
  uint32_t minFilter1 = 0;
  uint32_t magFilter1 = 0;
  float scaleU1 = 0.0f;
  float scaleV1 = 0.0f;
  bool mipmappingEnabled1 = false;
  bool lodBlend1 = false;
  const VirtualTexture* tex1 = nullptr;
  const uint32_t* tex1Mip0Pixels = nullptr;
  bool tex1IsPow2W = false;
  int tex1WShift = 0;
  const bool tex1ChromaEnabled = (state.texChromaMode[1] == 1);
  const bool tmu1Passthrough =
      (state.texCombinerRgbFunc[1] == 1 && state.texCombinerAlphaFunc[1] == 1 &&
       !state.texCombinerRgbInvert[1] && !state.texCombinerAlphaInvert[1] &&
       extTexColorCombine1 == 0u && extTexAlphaCombine1 == 0u);

  if (hasTexture1) {
    tex1 = state.boundTex[1].get();
    if (tex1 && !tex1->swizzledMipLevels.empty()) {
      texW1 = tex1->baseWidth;
      texH1 = tex1->baseHeight;
      tex1Mip0Pixels = tex1->swizzledMipLevels[0].data();
      tex1IsPow2W = IsPow2(texW1);
      tex1WShift = tex1IsPow2W ? Pow2Shift(texW1) : 0;
      clampS1 = state.texClampS[1];
      clampT1 = state.texClampT[1];
      minFilter1 = state.texMinFilter[1];
      magFilter1 = state.texMagFilter[1];
      float maxDim1 = static_cast<float>(std::max(texW1, texH1));
      scaleU1 = maxDim1 / 256.0f;
      scaleV1 = maxDim1 / 256.0f;
      lodBlend1 = state.texLodBlend[1];
      mipmappingEnabled1 = (state.texMipMapMode[1] != 0);
    } else {
      hasTexture1 = false;
    }
  }

  float dw0_dx = 0.0f, dw0_dy = 0.0f;
  float dw1_dx = 0.0f, dw1_dy = 0.0f;
  float dw2_dx = 0.0f, dw2_dy = 0.0f;
  float dSp_dx = 0.0f, dSp_dy = 0.0f;
  float dTp_dx = 0.0f, dTp_dy = 0.0f;
  float dQ_dx = 0.0f, dQ_dy = 0.0f;
  float dSp1_dx = 0.0f, dSp1_dy = 0.0f;
  float dTp1_dx = 0.0f, dTp1_dy = 0.0f;
  float dQ1_dx = 0.0f, dQ1_dy = 0.0f;

  auto usesLodFactor = [](uint32_t f) {
    return f == 4u || f == 5u || f == 12u || f == 13u;
  };
  const bool needLod0 =
      HasTexture && tex != nullptr &&
      (mipmappingEnabled || (minFilter != magFilter) ||
       usesLodFactor(state.texCombinerRgbFactor[0]) ||
       usesLodFactor(state.texCombinerAlphaFactor[0]) ||
       ExtCombineUsesLod(extTexColorCombine0) ||
       ExtCombineUsesLod(extTexAlphaCombine0));
  const bool needLod1 =
      hasTexture1 && tex1 != nullptr &&
      (mipmappingEnabled1 || (minFilter1 != magFilter1) ||
       usesLodFactor(state.texCombinerRgbFactor[1]) ||
       usesLodFactor(state.texCombinerAlphaFactor[1]) ||
       ExtCombineUsesLod(extTexColorCombine1) ||
       ExtCombineUsesLod(extTexAlphaCombine1));

  const float detailScaleMul0 =
      static_cast<float>(1u << std::min<uint8_t>(state.texDetailScale[0], 7u)) /
      255.0f;
  const float detailScaleMul1 =
      static_cast<float>(1u << std::min<uint8_t>(state.texDetailScale[1], 7u)) /
      255.0f;

  bool needBarycentricDerivatives = needLod0 || needLod1;
  if (needBarycentricDerivatives) {
    dw0_dx = a0 * invArea;
    dw0_dy = b0 * invArea;
    dw1_dx = a1 * invArea;
    dw1_dy = b1 * invArea;
    dw2_dx = a2 * invArea;
    dw2_dy = b2 * invArea;
  }

  if (needLod0) {
    dSp_dx = dw0_dx * a.tex[0] + dw1_dx * b.tex[0] + dw2_dx * c.tex[0];
    dSp_dy = dw0_dy * a.tex[0] + dw1_dy * b.tex[0] + dw2_dy * c.tex[0];
    dTp_dx = dw0_dx * a.tex[1] + dw1_dx * b.tex[1] + dw2_dx * c.tex[1];
    dTp_dy = dw0_dy * a.tex[1] + dw1_dy * b.tex[1] + dw2_dy * c.tex[1];

    float qa = a.pos[3];
    float qb = b.pos[3];
    float qc = c.pos[3];
    if (stwHintMask & 0x2) {
      qa = a.tmu_oow[0];
      qb = b.tmu_oow[0];
      qc = c.tmu_oow[0];
    }
    dQ_dx = dw0_dx * qa + dw1_dx * qb + dw2_dx * qc;
    dQ_dy = dw0_dy * qa + dw1_dy * qb + dw2_dy * qc;
  }

  if (needLod1) {
    dSp1_dx = dw0_dx * a.tex[2] + dw1_dx * b.tex[2] + dw2_dx * c.tex[2];
    dSp1_dy = dw0_dy * a.tex[2] + dw1_dy * b.tex[2] + dw2_dy * c.tex[2];
    dTp1_dx = dw0_dx * a.tex[3] + dw1_dx * b.tex[3] + dw2_dx * c.tex[3];
    dTp1_dy = dw0_dy * a.tex[3] + dw1_dy * b.tex[3] + dw2_dy * c.tex[3];

    float qa = a.pos[3];
    float qb = b.pos[3];
    float qc = c.pos[3];
    if (stwHintMask & 0x8) {
      qa = a.tmu_oow[1];
      qb = b.tmu_oow[1];
      qc = c.tmu_oow[1];
    }
    dQ1_dx = dw0_dx * qa + dw1_dx * qb + dw2_dx * qc;
    dQ1_dy = dw0_dy * qa + dw1_dy * qb + dw2_dy * qc;
  }

  // Hoist combiner & attribute flags out of the pixel loops
  const bool needIterRgb =
      anyExtCombine || (colorCombinerLocal == 0) || (colorCombinerOther == 0) ||
      hasTexture1 || (HasTexture && !tmu0Passthrough) ||
      (!HasTexture && !hasTexture1);
  const bool needIterAlpha =
      anyExtCombine || (alphaCombinerLocal == 0) || (alphaCombinerOther == 0) ||
      ((fogMode & 0x0Fu) == 4) || hasTexture1 ||
      (HasTexture && !tmu0Passthrough) || (!HasTexture && !hasTexture1);

  uint8_t ccFastPath = 0;
  if (!colorCombinerInvert && (extColorCombine & 0x80000000u) == 0u) {
    if (colorCombinerFunc == 3 && colorCombinerOther == 1 &&
        colorCombinerFactor == 8) {
      ccFastPath = 1;  // Decal texture: texRGB
    } else if (colorCombinerFunc == 3 && colorCombinerOther == 1 &&
               colorCombinerFactor == 1) {
      ccFastPath = 2;  // Modulated texture: texRGB * cLocalRGB
    } else if (colorCombinerFunc == 1) {
      ccFastPath = 3;  // Local only: cLocalRGB
    }
  }

  uint8_t acFastPath = 0;
  if (!alphaCombinerInvert && (extAlphaCombine & 0x80000000u) == 0u) {
    if (alphaCombinerFunc == 1 || alphaCombinerFunc == 2) {
      acFastPath = 1;  // Local alpha (LOCAL / LOCAL_ALPHA)
    } else if (alphaCombinerFunc == 3 && alphaCombinerOther == 1 &&
               alphaCombinerFactor == 8) {
      acFastPath = 2;  // Texture alpha
    } else if (alphaCombinerFunc == 3 && alphaCombinerOther == 1 &&
               (alphaCombinerFactor == 1 || alphaCombinerFactor == 3)) {
      acFastPath = 3;  // texA * aLocal
    }
  }

  const bool needDepthOp =
      (depthMode != 0 && depthBuffer != nullptr &&
       (depthCompareOp != 7 || depthMask));
  const bool canEarlyDepth =
      needDepthOp && !stencilEnabled && (chromakeyMode != 1) &&
      (alphaTestOp == 7);
  const bool depthCompareToBias = (depthMode == 3 || depthMode == 4);
  const bool depthIsWBuffer = (depthMode == 2 || depthMode == 4);
  const SimdF depthBiasConstCmp_vec(
      depthCompareToBias
          ? DecodeAuxDepth16ToNorm(static_cast<uint16_t>(depthBiasLevel),
                                   depthMode, depthNear, depthFar)
          : 0.0f);
  const SimdF depthBiasDelta_vec(
      (!depthCompareToBias && !depthIsWBuffer && depthBiasLevel != 0)
          ? (static_cast<float>(depthBiasLevel) / 65535.0f)
          : 0.0f);
  const bool applyWBufferBias = (depthMode == 2 && depthBiasLevel != 0);

  // Fast-path classification for BlendEnabled
  uint8_t blendFastPath = 0;
  bool blendNeedsDstA = true;
  if constexpr (BlendEnabled) {
    const bool alphaSimple =
        (alphaSrcBlend == 4 && alphaDstBlend == 0 && alphaBlendOp == 0);
    if (rgbBlendOp == 0 && rgbSrcBlend == 1 && rgbDstBlend == 5 && alphaSimple) {
      blendFastPath = 1;  // SRC_ALPHA, ONE_MINUS_SRC_ALPHA
      blendNeedsDstA = false;
    } else if (rgbBlendOp == 0 && rgbSrcBlend == 2 && rgbDstBlend == 0 &&
               alphaSimple) {
      blendFastPath = 2;  // DST_COLOR, ZERO (lightmap multiply)
      blendNeedsDstA = false;
    } else if (rgbBlendOp == 0 && rgbSrcBlend == 4 && rgbDstBlend == 4 &&
               alphaSimple) {
      blendFastPath = 3;  // ONE, ONE (additive)
      blendNeedsDstA = false;
    }
  }

  const int startX = minX & ~3;
  const int startY = minY & ~(SimdTraits::kBlockH - 1);

  // Pre-broadcast triangle constants outside the pixel loops
  const SimdF invArea_vec(invArea);
  const SimdF a_oow(a.pos[3]), db_oow(b.pos[3] - a.pos[3]),
      dc_oow(c.pos[3] - a.pos[3]);
  const SimdF a_fog(a.fog), db_fog(b.fog - a.fog), dc_fog(c.fog - a.fog);
  const SimdF a_z(a.pos[2]), db_z(b.pos[2] - a.pos[2]),
      dc_z(c.pos[2] - a.pos[2]);
  const SimdF a_r(a.color[0]), b_r(b.color[0]), c_r(c.color[0]);
  const SimdF a_g(a.color[1]), b_g(b.color[1]), c_g(c.color[1]);
  const SimdF a_b(a.color[2]), b_b(b.color[2]), c_b(c.color[2]);
  const SimdF a_a(a.color[3]), b_a(b.color[3]), c_a(c.color[3]);
  const SimdF a_s0(a.tex[0]), b_s0(b.tex[0]), c_s0(c.tex[0]);
  const SimdF a_t0(a.tex[1]), b_t0(b.tex[1]), c_t0(c.tex[1]);
  const SimdF scaleU0_vec(scaleU), scaleV0_vec(scaleV);
  const SimdF one_vec(1.0f);
  const SimdF zero_vec(0.0f);
  const SimdF c255_vec(255.0f);
  const SimdF half_vec(0.5f);
  const SimdF inv255_vec(1.0f / 255.0f);
  const SimdI maskFF_i(0xFF);
  const SimdF constR_vec(constantR), constG_vec(constantG),
      constB_vec(constantB), constA_vec(constantAlpha);
  const SimdF minX_f(static_cast<float>(minX));
  const SimdF maxX_f(static_cast<float>(maxX) + 1.0f);
  const SimdF minY_f(static_cast<float>(minY));
  const SimdF maxY_f(static_cast<float>(maxY) + 1.0f);
  const SimdF edgeThresh0_vec(EdgeTieBreakThreshold<Clockwise>(a0, b0));
  const SimdF edgeThresh1_vec(EdgeTieBreakThreshold<Clockwise>(a1, b1));
  const SimdF edgeThresh2_vec(EdgeTieBreakThreshold<Clockwise>(a2, b2));
  const uint32_t colorMaskVal =
      (colorMaskR ? 0x00FF0000u : 0u) | (colorMaskG ? 0x0000FF00u : 0u) |
      (colorMaskB ? 0x000000FFu : 0u) | (colorMaskAlpha ? 0xFF000000u : 0u);
  const bool fullColorMask = (colorMaskVal == 0xFFFFFFFFu);
  const SimdI colorMask_vec(static_cast<int32_t>(colorMaskVal));
  const SimdI invColorMask_vec(static_cast<int32_t>(~colorMaskVal));

  const uint8_t tbufMask =
      (ssaaScale == 2) ? static_cast<uint8_t>(state.tbufferWriteMask & 0x0Fu)
                         : static_cast<uint8_t>(0x0Fu);
  const bool applyTbufMask = (ssaaScale == 2 && tbufMask != 0x0Fu);
  const bool collapseAa = (ssaaScale == 2 && !state.aaMultiSample);
  if (applyTbufMask && tbufMask == 0u) return;

  const int32_t tm0 = (tbufMask & 1u) ? 1 : 0;
  const int32_t tm1 = (tbufMask & 2u) ? 1 : 0;
  const int32_t tm2 = (tbufMask & 4u) ? 1 : 0;
  const int32_t tm3 = (tbufMask & 8u) ? 1 : 0;
  const SimdM tbufSimdM = SimdTraits::MakeTbufMask(tm0, tm1, tm2, tm3);

  // Pre-broadcast hardware stencil & table-fog constants outside the pixel loop
  const SimdI stencilRef_vec(static_cast<int32_t>(stencilRef));
  const SimdI stencilReadMask_vec(static_cast<int32_t>(stencilReadMask));
  const SimdI stencilMaskedRef_vec(
      static_cast<int32_t>(stencilRef & stencilReadMask));
  const SimdI stencilWriteMask_vec(static_cast<int32_t>(stencilWriteMask));
  const SimdI stencilInvWriteMask_vec(
      static_cast<int32_t>(~stencilWriteMask) & 0xFF);
  alignas(64) float fogTableF[64];
  if (fogMode != 0 && (fogMode & 0x0F) != 4 && (fogMode & 0x0F) != 3) {
    for (int i = 0; i < 64; ++i) {
      fogTableF[i] = static_cast<float>(state.fogTable[i]) / 255.0f;
    }
  }

  // Incremental 2x4 edge equation setup.
  // When 2x2 SSAA has live GR_AA_MULTI_SAMPLE disabled, collapse all 4
  // subpixels of each 2x2 guest pixel onto the guest-pixel center
  // (startX+1.0, startX+3.0, startY+1.0) so edges render cleanly 1x aliased
  // with zero extra instructions inside the pixel loop.
  const SimdF X_init = SimdTraits::MakeInitX(startX, collapseAa);
  const SimdF Y_init = SimdTraits::MakeInitY(startY, collapseAa);

  SimdF E0_row = Fma(SimdF(a0), X_init, Fma(SimdF(b0), Y_init, SimdF(c0)));
  SimdF E1_row = Fma(SimdF(a1), X_init, Fma(SimdF(b1), Y_init, SimdF(c1)));
  SimdF E2_row = Fma(SimdF(a2), X_init, Fma(SimdF(b2), Y_init, SimdF(c2)));
  const SimdF E0_stepX(a0 * 4.0f), E1_stepX(a1 * 4.0f), E2_stepX(a2 * 4.0f);
  const float blockHf = static_cast<float>(SimdTraits::kBlockH);
  const SimdF E0_stepY(b0 * blockHf), E1_stepY(b1 * blockHf),
      E2_stepY(b2 * blockHf);

  const auto evalAndApplyDepth = [&](int bx, int by, const SimdF& w1v,
                                     const SimdF& w2v, const SimdF& wv,
                                     SimdM& mask) -> bool {
    SimdF targetDepth;
    if (depthIsWBuffer) {
      SimdF safeOow = Max(wv, SimdF(1e-7f));
      SimdF w = one_vec / safeOow;
      if (applyWBufferBias) {
        constexpr int kTotalLanes = 4 * SimdTraits::kBlockH;
        alignas(64) float wArr[kTotalLanes];
        SimdTraits::StoreFloatBlock(wArr, 4, w);
        for (int lane = 0; lane < kTotalLanes; ++lane) {
          wArr[lane] = ApplyWBufferBiasToNorm(wArr[lane], depthBiasLevel,
                                              depthNear, depthFar);
        }
        targetDepth = SimdTraits::LoadFloatBlock(wArr, 4);
      } else {
        targetDepth = Max(
            zero_vec, Min(one_vec, (w - SimdF(depthNear)) * SimdF(depthRangeInv)));
      }
    } else {
      targetDepth =
          Max(zero_vec, Min(one_vec, Fma(w2v, dc_z, Fma(w1v, db_z, a_z))));
    }
    SimdF cmpDepth = targetDepth;
    if (depthCompareToBias) {
      cmpDepth = depthBiasConstCmp_vec;
    } else if (!depthIsWBuffer && depthBiasLevel != 0) {
      targetDepth =
          Max(zero_vec, Min(one_vec, targetDepth + depthBiasDelta_vec));
      cmpDepth = targetDepth;
    }

    float* depthPtr = &depthBuffer[by * width + bx];
    SimdF currentDepth = SimdTraits::LoadFloatBlock(depthPtr, width);
    if (depthCompareOp != 7) {
      SimdM depthPass = SimdM::True();
      switch (depthCompareOp) {
        case 0:
          depthPass = SimdM::False();
          break;
        case 1:
          depthPass = cmpDepth < currentDepth;
          break;
        case 2:
          depthPass = cmpDepth == currentDepth;
          break;
        case 3:
          depthPass = cmpDepth <= currentDepth;
          break;
        case 4:
          depthPass = cmpDepth > currentDepth;
          break;
        case 5:
          depthPass = cmpDepth != currentDepth;
          break;
        case 6:
          depthPass = cmpDepth >= currentDepth;
          break;
      }
      mask = mask & depthPass;
      if (!stencilEnabled && mask.AllZero()) return false;
    }

    if (depthMask && !mask.AllZero()) {
      SimdF newDepth = Select(mask, targetDepth, currentDepth);
      SimdTraits::StoreFloatBlock(depthPtr, width, newDepth);
    }
    return true;
  };

  for (int y = startY; y <= maxY; y += SimdTraits::kBlockH, E0_row += E0_stepY,
       E1_row += E1_stepY, E2_row += E2_stepY) {
    const bool rowInsideY =
        (y >= minY) && (y + (SimdTraits::kBlockH - 1) <= maxY);
    SimdI rowDith;
    if constexpr (DitherEnabled) {
      rowDith = SimdTraits::GetDither(y, state.ditherMode);
    }

    SimdF E0 = E0_row;
    SimdF E1 = E1_row;
    SimdF E2 = E2_row;

    for (int x = startX; x <= maxX;
         x += 4, E0 += E0_stepX, E1 += E1_stepX, E2 += E2_stepX) {
      // 1. Edge Coverage Test (top-left tie-breaking fill rule)
      SimdM insideMask;
      if constexpr (Clockwise) {
        insideMask = (E0 >= edgeThresh0_vec) & (E1 >= edgeThresh1_vec) &
                     (E2 >= edgeThresh2_vec);
      } else {
        insideMask = (E0 <= edgeThresh0_vec) & (E1 <= edgeThresh1_vec) &
                     (E2 <= edgeThresh2_vec);
      }

      SimdM coverageMask;
      if (rowInsideY && x >= minX && x + 3 <= maxX) {
        coverageMask = insideMask;
      } else {
        SimdF X_vec = SimdTraits::MakeCoordX(x);
        SimdF Y_vec = SimdTraits::MakeCoordY(y);
        SimdM boundaryMask = (X_vec >= minX_f) & (X_vec <= maxX_f) &
                                (Y_vec >= minY_f) & (Y_vec <= maxY_f);
        coverageMask = insideMask & boundaryMask;
      }
      if (applyTbufMask) {
        coverageMask = coverageMask & tbufSimdM;
      }
      if (coverageMask.AllZero()) continue;

      // 2. Barycentric & Perspective Correction
      SimdF w0_vec = E0 * invArea_vec;
      SimdF w1_vec = E1 * invArea_vec;
      SimdF w2_vec = E2 * invArea_vec;

      // Anchor interpolation at vertex a so constant-oow quads are bit-exact
      // across triangles (prevents coplanar W-buffer Z-fighting).
      SimdF wVal = Fma(w2_vec, dc_oow, Fma(w1_vec, db_oow, a_oow));
      SimdF divW0 =
          (stwHintMask & 0x2)
              ? Fma(w2_vec, SimdF(c.tmu_oow[0] - a.tmu_oow[0]),
                    Fma(w1_vec, SimdF(b.tmu_oow[0] - a.tmu_oow[0]),
                        SimdF(a.tmu_oow[0])))
              : wVal;
      SimdF divW1 =
          (stwHintMask & 0x8)
              ? Fma(w2_vec, SimdF(c.tmu_oow[1] - a.tmu_oow[1]),
                    Fma(w1_vec, SimdF(b.tmu_oow[1] - a.tmu_oow[1]),
                        SimdF(a.tmu_oow[1])))
              : wVal;

      // Guard non-positive W (respect per-TMU oow when GR_STWHINT_W_DIFF_TMU*
      // is active). Authentic 3dfx silicon saturates oow > 1.0 (W < 1.0) to
      // nearest W-depth (0.0) rather than discarding the pixel.
      if (depthMode == 2) {
        coverageMask = coverageMask & (wVal > zero_vec);
        if (coverageMask.AllZero()) continue;
      }
      if constexpr (HasTexture) {
        coverageMask = coverageMask & (divW0 > zero_vec);
        if (coverageMask.AllZero()) continue;
      }
      if (hasTexture1) {
        coverageMask = coverageMask & (divW1 > zero_vec);
        if (coverageMask.AllZero()) continue;
      }

      // 3. Stipple Transparency (fully vectorized via variable shift)
      if (stippleMode != 0) {
        SimdI x_i = SimdTraits::MakeIntX(x);
        SimdI y_i = SimdTraits::MakeIntY(y);
        SimdI stippleX = (stippleMode == 2) ? ((x_i + y_i) & SimdI(7))
                                             : (x_i & SimdI(7));
        SimdI stippleY = y_i & SimdI(3);
        SimdI stippleIndex = (stippleY << 3) | (SimdI(7) - stippleX);
        SimdI bit = SimdI(static_cast<int32_t>(stipplePattern))
                         .Srlv(stippleIndex) &
                     SimdI(1);
        coverageMask = coverageMask & (bit != SimdI(0));
        if (coverageMask.AllZero()) continue;
      }

      // Preserve pre-Early-Z geometric coverage flag for mipmap LOD center-vs-
      // corner selection so partially occluded interior blocks stay bit-exact.
      const bool blockFullyCovered = coverageMask.AllTrue();

      // 3.5. Early-Z Depth Pre-Test & Tile Rejection (Z-buffer & W-buffer)
      if (canEarlyDepth) {
        if (!evalAndApplyDepth(x, y, w1_vec, w2_vec, wVal, coverageMask)) {
          continue;
        }
      }

      // 4. Interpolate Iterated Attributes (only when referenced)
      SimdF iterR = zero_vec;
      SimdF iterG = zero_vec;
      SimdF iterB = zero_vec;
      SimdF iterA = zero_vec;
      if (needIterRgb) {
        iterR = Fma(w0_vec, a_r, Fma(w1_vec, b_r, w2_vec * c_r));
        iterG = Fma(w0_vec, a_g, Fma(w1_vec, b_g, w2_vec * c_g));
        iterB = Fma(w0_vec, a_b, Fma(w1_vec, b_b, w2_vec * c_b));
      }
      if (needIterAlpha) {
        iterA = Fma(w0_vec, a_a, Fma(w1_vec, b_a, w2_vec * c_a));
      }

      // 5. Texture Sampling Stage
      const TmuColorSIMD iterColorVec = {iterR, iterG, iterB, iterA};
      const TmuColorSIMD constColorVec = {constR_vec, constG_vec, constB_vec,
                                          constA_vec};
      TmuColorSIMD tmu0Out = iterColorVec;
      TmuColorSIMD tmu1Out = iterColorVec;

      // --- TMU 1 (Upstream) ---
      TmuColorSIMD tmu1Color = {one_vec, one_vec, one_vec, one_vec};
      float detailFactor1 = 0.0f;
      float lodFrac1 =
          (state.texLodBlend[1] && ((state.texLargeLod[1] & 1) != 0)) ? 1.0f
                                                                      : 0.0f;
      if (hasTexture1) {
        SimdF texS1 =
            Fma(w0_vec, SimdF(a.tex[2]),
                Fma(w1_vec, SimdF(b.tex[2]), w2_vec * SimdF(c.tex[2])));
        SimdF texT1 =
            Fma(w0_vec, SimdF(a.tex[3]),
                Fma(w1_vec, SimdF(b.tex[3]), w2_vec * SimdF(c.tex[3])));

        SimdF invW1 = one_vec / divW1;
        SimdF trueS1 = texS1 * invW1;
        SimdF trueT1 = texT1 * invW1;

        if (tex1) {
          if (!needLod1) {
            tmu1Color = SampleTextureLevelSIMD<SimdF, SimdI, SimdM>(
                tex1Mip0Pixels, texW1, texH1, texW1 - 1u, texH1 - 1u,
                tex1IsPow2W, tex1WShift, trueS1 * SimdF(scaleU1),
                trueT1 * SimdF(scaleV1), clampS1, clampT1, minFilter1,
                tex1ChromaEnabled, 1u, state);
          } else {
            float refInvW1 = 0.0f;
            float refTrueS1 = 0.0f;
            float refTrueT1 = 0.0f;
            bool usedCenter1 = false;
            if (__builtin_expect(blockFullyCovered, 1)) {
              float centerX = static_cast<float>(x) + SimdTraits::kCenterOffsetX;
              float centerY = static_cast<float>(y) + SimdTraits::kCenterOffsetY;
              float centerW0 = (a0 * centerX + b0 * centerY + c0) * invArea;
              float centerW1 = (a1 * centerX + b1 * centerY + c1) * invArea;
              float centerW2 = (a2 * centerX + b2 * centerY + c2) * invArea;
              float centerDivW1 =
                  (stwHintMask & 0x8)
                      ? (centerW0 * a.tmu_oow[1] + centerW1 * b.tmu_oow[1] +
                         centerW2 * c.tmu_oow[1])
                      : (centerW0 * a.pos[3] + centerW1 * b.pos[3] +
                         centerW2 * c.pos[3]);
              if (centerDivW1 > 0.0f) {
                refInvW1 = 1.0f / centerDivW1;
                refTrueS1 = (centerW0 * a.tex[2] + centerW1 * b.tex[2] +
                             centerW2 * c.tex[2]) *
                            refInvW1;
                refTrueT1 = (centerW0 * a.tex[3] + centerW1 * b.tex[3] +
                             centerW2 * c.tex[3]) *
                            refInvW1;
                usedCenter1 = true;
              }
            }
            if (!usedCenter1) {
              // Partial edge block: evaluate LOD derivatives at an active
              // covered pixel strictly inside the triangle so perspective W
              // never extrapolates toward <= 0 and spikes LOD to the 1x1 mip.
              const int lane =
                  __builtin_ctz(static_cast<unsigned>(coverageMask.MoveMask()));
              alignas(64) float invWLanes[16];
              alignas(64) float sLanes[16];
              alignas(64) float tLanes[16];
              SimdF::StoreAligned(invWLanes, invW1);
              SimdF::StoreAligned(sLanes, trueS1);
              SimdF::StoreAligned(tLanes, trueT1);
              refInvW1 = invWLanes[lane];
              refTrueS1 = sLanes[lane];
              refTrueT1 = tLanes[lane];
            }

            float du_dx1 = (dSp1_dx - refTrueS1 * dQ1_dx) * refInvW1 *
                           scaleU1;
            float du_dy1 = (dSp1_dy - refTrueS1 * dQ1_dy) * refInvW1 *
                           scaleU1;
            float dv_dx1 = (dTp1_dx - refTrueT1 * dQ1_dx) * refInvW1 *
                           scaleV1;
            float dv_dy1 = (dTp1_dy - refTrueT1 * dQ1_dy) * refInvW1 *
                           scaleV1;

            float d1 = std::max(du_dx1 * du_dx1 + dv_dx1 * dv_dx1,
                                du_dy1 * du_dy1 + dv_dy1 * dv_dy1);
            float rawLod1 = (d1 > 1e-8f) ? 0.5f * fast_log2(d1) : -10.0f;
            detailFactor1 = std::clamp(
                (static_cast<float>(state.texDetailBias[1]) - rawLod1) *
                    detailScaleMul1,
                0.0f, state.texDetailMax[1]);
            float lod1 = rawLod1 + state.texLodBias[1];

            const uint32_t activeFilter1 =
                (lod1 <= 0.0f) ? magFilter1 : minFilter1;
            const int maxMipIdx1 =
                static_cast<int>(tex1->swizzledMipLevels.size()) - 1;
            float clampedLod1 =
                std::clamp(lod1, 0.0f, static_cast<float>(maxMipIdx1));
            const float mipFrac1 = clampedLod1 - std::floor(clampedLod1);
            const float absLod1 = std::clamp(
                static_cast<float>(state.texLargeLod[1]) + lod1,
                static_cast<float>(state.texLargeLod[1]),
                static_cast<float>(state.texSmallLod[1]));
            const float baseFrac1 = absLod1 - std::floor(absLod1);
            lodFrac1 = (state.texLodBlend[1] &&
                        ((static_cast<int>(std::floor(absLod1)) & 1) != 0))
                           ? (1.0f - baseFrac1)
                           : baseFrac1;

            if (!mipmappingEnabled1) {
              tmu1Color = SampleTextureLevelSIMD<SimdF, SimdI, SimdM>(
                  tex1Mip0Pixels, texW1, texH1, texW1 - 1u, texH1 - 1u,
                  tex1IsPow2W, tex1WShift, trueS1 * SimdF(scaleU1),
                  trueT1 * SimdF(scaleV1), clampS1, clampT1, activeFilter1,
                  tex1ChromaEnabled, 1u, state);
            } else if (lodBlend1) {
              int level0 = static_cast<int>(std::floor(clampedLod1));
              int lodIdx0 = std::clamp(level0, 0, maxMipIdx1);
              int lodIdx1 = std::clamp(level0 + 1, 0, maxMipIdx1);
              float lodFraction = mipFrac1;

              TmuColorSIMD c0_m = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex1, lodIdx0, trueS1, trueT1, scaleU1, scaleV1, clampS1,
                  clampT1, activeFilter1, tex1ChromaEnabled, 1u, state);
              TmuColorSIMD c1_m = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex1, lodIdx1, trueS1, trueT1, scaleU1, scaleV1, clampS1,
                  clampT1, activeFilter1, tex1ChromaEnabled, 1u, state);

              SimdF frac(lodFraction);
              tmu1Color.r = Fma(c1_m.r - c0_m.r, frac, c0_m.r);
              tmu1Color.g = Fma(c1_m.g - c0_m.g, frac, c0_m.g);
              tmu1Color.b = Fma(c1_m.b - c0_m.b, frac, c0_m.b);
              tmu1Color.a = Fma(c1_m.a - c0_m.a, frac, c0_m.a);
            } else {
              // Authentic 3dfx GR_MIPMAP_NEAREST (mode 1) truncates LOD (floor);
              // GR_MIPMAP_NEAREST_DITHER (mode 2) averages near k + 0.5.
              int rawIdx = (state.texMipMapMode[1] == 1)
                               ? static_cast<int>(std::floor(clampedLod1))
                               : static_cast<int>(clampedLod1 + 0.5f);
              int lodIdx = std::clamp(rawIdx, 0, maxMipIdx1);
              tmu1Color = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex1, lodIdx, trueS1, trueT1, scaleU1, scaleV1, clampS1,
                  clampT1, activeFilter1, tex1ChromaEnabled, 1u, state);
            }
          }
        }

        if (tmu1Passthrough) {
          tmu1Out = tmu1Color;
        } else {
          tmu1Out = EvaluateTmuStageVec(
              state.texCombinerRgbFunc[1], state.texCombinerRgbFactor[1],
              state.texCombinerAlphaFunc[1], state.texCombinerAlphaFactor[1],
              state.texCombinerRgbInvert[1], state.texCombinerAlphaInvert[1],
              tmu1Color, iterColorVec, iterColorVec, SimdF(detailFactor1),
              SimdF(lodFrac1));
        }
      }
      if ((extTexColorCombine1 & 0x80000000u) != 0u) {
        EvaluateExtTmuRgbVec(extTexColorCombine1, tmu1Color, iterColorVec,
                              tmuConst1_vec, iterColorVec,
                              SimdF(detailFactor1), SimdF(lodFrac1),
                              tmu1Out.r, tmu1Out.g, tmu1Out.b);
      }
      if ((extTexAlphaCombine1 & 0x80000000u) != 0u) {
        tmu1Out.a = EvaluateExtTmuAlphaVec(
            extTexAlphaCombine1, tmu1Color, iterColorVec, tmuConst1_vec,
            iterColorVec, SimdF(detailFactor1), SimdF(lodFrac1));
      }

      // --- TMU 0 (Downstream) ---
      TmuColorSIMD tmu0Color = {one_vec, one_vec, one_vec, one_vec};
      float detailFactor0 = 0.0f;
      float lodFrac0 =
          (state.texLodBlend[0] && ((state.texLargeLod[0] & 1) != 0)) ? 1.0f
                                                                      : 0.0f;
      if constexpr (HasTexture) {
        if (tex) {
          SimdF texS = Fma(w0_vec, a_s0, Fma(w1_vec, b_s0, w2_vec * c_s0));
          SimdF texT = Fma(w0_vec, a_t0, Fma(w1_vec, b_t0, w2_vec * c_t0));

          SimdF invW = one_vec / divW0;
          SimdF trueS = texS * invW;
          SimdF trueT = texT * invW;

          if (!needLod0) {
            tmu0Color = SampleTextureLevelSIMD<SimdF, SimdI, SimdM>(
                tex0Mip0Pixels, texW, texH, texW - 1u, texH - 1u, tex0IsPow2W,
                tex0WShift, trueS * scaleU0_vec, trueT * scaleV0_vec, clampS,
                clampT, minFilter, tex0ChromaEnabled, 0u, state);
          } else {
            float refInvW = 0.0f;
            float refTrueS = 0.0f;
            float refTrueT = 0.0f;
            bool usedCenter = false;
            if (__builtin_expect(blockFullyCovered, 1)) {
              float centerX = static_cast<float>(x) + SimdTraits::kCenterOffsetX;
              float centerY = static_cast<float>(y) + SimdTraits::kCenterOffsetY;
              float centerW0 = (a0 * centerX + b0 * centerY + c0) * invArea;
              float centerW1 = (a1 * centerX + b1 * centerY + c1) * invArea;
              float centerW2 = (a2 * centerX + b2 * centerY + c2) * invArea;
              float centerDivW0 =
                  (stwHintMask & 0x2)
                      ? (centerW0 * a.tmu_oow[0] + centerW1 * b.tmu_oow[0] +
                         centerW2 * c.tmu_oow[0])
                      : (centerW0 * a.pos[3] + centerW1 * b.pos[3] +
                         centerW2 * c.pos[3]);
              if (centerDivW0 > 0.0f) {
                refInvW = 1.0f / centerDivW0;
                refTrueS = (centerW0 * a.tex[0] + centerW1 * b.tex[0] +
                            centerW2 * c.tex[0]) *
                           refInvW;
                refTrueT = (centerW0 * a.tex[1] + centerW1 * b.tex[1] +
                            centerW2 * c.tex[1]) *
                           refInvW;
                usedCenter = true;
              }
            }
            if (!usedCenter) {
              // Partial edge block: evaluate LOD derivatives at an active
              // covered pixel strictly inside the triangle so perspective W
              // never extrapolates toward <= 0 and spikes LOD to the 1x1 mip.
              const int lane =
                  __builtin_ctz(static_cast<unsigned>(coverageMask.MoveMask()));
              alignas(64) float invWLanes[16];
              alignas(64) float sLanes[16];
              alignas(64) float tLanes[16];
              SimdF::StoreAligned(invWLanes, invW);
              SimdF::StoreAligned(sLanes, trueS);
              SimdF::StoreAligned(tLanes, trueT);
              refInvW = invWLanes[lane];
              refTrueS = sLanes[lane];
              refTrueT = tLanes[lane];
            }

            float du_dx =
                (dSp_dx - refTrueS * dQ_dx) * refInvW * scaleU;
            float du_dy =
                (dSp_dy - refTrueS * dQ_dy) * refInvW * scaleU;
            float dv_dx =
                (dTp_dx - refTrueT * dQ_dx) * refInvW * scaleV;
            float dv_dy =
                (dTp_dy - refTrueT * dQ_dy) * refInvW * scaleV;

            float d = std::max(du_dx * du_dx + dv_dx * dv_dx,
                               du_dy * du_dy + dv_dy * dv_dy);
            float rawLod = (d > 1e-8f) ? 0.5f * fast_log2(d) : -10.0f;
            detailFactor0 = std::clamp(
                (static_cast<float>(state.texDetailBias[0]) - rawLod) *
                    detailScaleMul0,
                0.0f, state.texDetailMax[0]);
            float lod = rawLod + state.texLodBias[0];

            const uint32_t activeFilter =
                (lod <= 0.0f) ? magFilter : minFilter;
            const int maxMipIdx =
                static_cast<int>(tex->swizzledMipLevels.size()) - 1;
            float clampedLod =
                std::clamp(lod, 0.0f, static_cast<float>(maxMipIdx));
            const float mipFrac0 = clampedLod - std::floor(clampedLod);
            const float absLod0 = std::clamp(
                static_cast<float>(state.texLargeLod[0]) + lod,
                static_cast<float>(state.texLargeLod[0]),
                static_cast<float>(state.texSmallLod[0]));
            const float baseFrac0 = absLod0 - std::floor(absLod0);
            lodFrac0 = (state.texLodBlend[0] &&
                        ((static_cast<int>(std::floor(absLod0)) & 1) != 0))
                           ? (1.0f - baseFrac0)
                           : baseFrac0;

            if (!mipmappingEnabled) {
              tmu0Color = SampleTextureLevelSIMD<SimdF, SimdI, SimdM>(
                  tex0Mip0Pixels, texW, texH, texW - 1u, texH - 1u, tex0IsPow2W,
                  tex0WShift, trueS * scaleU0_vec, trueT * scaleV0_vec, clampS,
                  clampT, activeFilter, tex0ChromaEnabled, 0u, state);
            } else if (lodBlend) {
              int level0 = static_cast<int>(std::floor(clampedLod));
              int lodIdx0 = std::clamp(level0, 0, maxMipIdx);
              int lodIdx1 = std::clamp(level0 + 1, 0, maxMipIdx);
              float lodFraction = mipFrac0;

              TmuColorSIMD c0_m = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex, lodIdx0, trueS, trueT, scaleU, scaleV, clampS, clampT,
                  activeFilter, tex0ChromaEnabled, 0u, state);
              TmuColorSIMD c1_m = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex, lodIdx1, trueS, trueT, scaleU, scaleV, clampS, clampT,
                  activeFilter, tex0ChromaEnabled, 0u, state);

              SimdF frac(lodFraction);
              tmu0Color.r = Fma(c1_m.r - c0_m.r, frac, c0_m.r);
              tmu0Color.g = Fma(c1_m.g - c0_m.g, frac, c0_m.g);
              tmu0Color.b = Fma(c1_m.b - c0_m.b, frac, c0_m.b);
              tmu0Color.a = Fma(c1_m.a - c0_m.a, frac, c0_m.a);
            } else {
              // Authentic 3dfx GR_MIPMAP_NEAREST (mode 1) truncates LOD (floor);
              // GR_MIPMAP_NEAREST_DITHER (mode 2) averages near k + 0.5.
              int rawIdx = (state.texMipMapMode[0] == 1)
                               ? static_cast<int>(std::floor(clampedLod))
                               : static_cast<int>(clampedLod + 0.5f);
              int lodIdx = std::clamp(rawIdx, 0, maxMipIdx);
              tmu0Color = SampleMipLevelSIMD<SimdF, SimdI, SimdM>(
                  tex, lodIdx, trueS, trueT, scaleU, scaleV, clampS, clampT,
                  activeFilter, tex0ChromaEnabled, 0u, state);
            }
          }
        }

        if (tmu0Passthrough) {
          tmu0Out = tmu0Color;
        } else {
          tmu0Out = EvaluateTmuStageVec(
              state.texCombinerRgbFunc[0], state.texCombinerRgbFactor[0],
              state.texCombinerAlphaFunc[0], state.texCombinerAlphaFactor[0],
              state.texCombinerRgbInvert[0], state.texCombinerAlphaInvert[0],
              tmu0Color, tmu1Out, iterColorVec, SimdF(detailFactor0),
              SimdF(lodFrac0));
        }
      } else {
        tmu0Out = tmu1Out;
      }
      if ((extTexColorCombine0 & 0x80000000u) != 0u) {
        EvaluateExtTmuRgbVec(extTexColorCombine0, tmu0Color, tmu1Out,
                              tmuConst0_vec, iterColorVec,
                              SimdF(detailFactor0), SimdF(lodFrac0),
                              tmu0Out.r, tmu0Out.g, tmu0Out.b);
      }
      if ((extTexAlphaCombine0 & 0x80000000u) != 0u) {
        tmu0Out.a = EvaluateExtTmuAlphaVec(
            extTexAlphaCombine0, tmu0Color, tmu1Out, tmuConst0_vec,
            iterColorVec, SimdF(detailFactor0), SimdF(lodFrac0));
      }

      // 6. Alpha & Color Combiner Stage
      const SimdF texR = tmu0Out.r;
      const SimdF texG = tmu0Out.g;
      const SimdF texB = tmu0Out.b;
      const SimdF texA = tmu0Out.a;

      SimdF red, green, blue, alpha;
      SimdF aLocal_fbi =
          (alphaCombinerLocal == 0)
              ? iterA
              : ((alphaCombinerLocal == 2)
                     ? Min(Max(Fma(w2_vec, dc_z, Fma(w1_vec, db_z, a_z)),
                               zero_vec),
                           one_vec)
                     : constA_vec);
      SimdF aOther_fbi =
          (alphaCombinerOther == 0)
              ? iterA
              : ((alphaCombinerOther == 1) ? texA : constA_vec);

      // Fast paths for dominant Alpha Combiner configurations
      if ((extAlphaCombine & 0x80000000u) != 0u) {
        alpha = EvaluateExtFbiAlphaVec(extAlphaCombine, iterA, constA_vec,
                                        texA, aLocal_fbi, aOther_fbi);
      } else if (acFastPath == 1) {
        alpha = aLocal_fbi;
      } else if (acFastPath == 2) {
        alpha = texA;
      } else if (acFastPath == 3) {
        alpha = texA * aLocal_fbi;
      } else {
        SimdF factA_comb = zero_vec;
        switch (alphaCombinerFactor) {
          case 1:
          case 3:
            factA_comb = aLocal_fbi;
            break;
          case 2:
            factA_comb = aOther_fbi;
            break;
          case 4:
            factA_comb = texA;
            break;
          case 8:
            factA_comb = one_vec;
            break;
          case 9:
          case 11:
            factA_comb = one_vec - aLocal_fbi;
            break;
          case 10:
            factA_comb = one_vec - aOther_fbi;
            break;
          case 12:
            factA_comb = one_vec - texA;
            break;
        }

        alpha = zero_vec;
        switch (alphaCombinerFunc) {
          case 1:
          case 2:
            alpha = aLocal_fbi;
            break;
          case 3:
            alpha = aOther_fbi * factA_comb;
            break;
          case 4:
          case 5:
            alpha = Fma(aOther_fbi, factA_comb, aLocal_fbi);
            break;
          case 6:
            alpha = (aOther_fbi - aLocal_fbi) * factA_comb;
            break;
          case 7:
          case 8:
            alpha = Fma(aOther_fbi - aLocal_fbi, factA_comb, aLocal_fbi);
            break;
          case 9:
          case 16:
            alpha = aLocal_fbi * (one_vec - factA_comb);
            break;
        }
        if (alphaCombinerInvert) alpha = one_vec - alpha;
      }

      // Fast paths for dominant Color Combiner configurations
      if ((extColorCombine & 0x80000000u) != 0u) {
        EvaluateExtFbiColorVec(extColorCombine, iterColorVec, constColorVec,
                                tmu0Out, aLocal_fbi, aOther_fbi, red, green,
                                blue);
      } else if (ccFastPath == 1) {
        red = texR;
        green = texG;
        blue = texB;
      } else if (ccFastPath == 2) {
        const SimdF cLocalR = (colorCombinerLocal == 0) ? iterR : constR_vec;
        const SimdF cLocalG = (colorCombinerLocal == 0) ? iterG : constG_vec;
        const SimdF cLocalB = (colorCombinerLocal == 0) ? iterB : constB_vec;
        red = texR * cLocalR;
        green = texG * cLocalG;
        blue = texB * cLocalB;
      } else if (ccFastPath == 3) {
        red = (colorCombinerLocal == 0) ? iterR : constR_vec;
        green = (colorCombinerLocal == 0) ? iterG : constG_vec;
        blue = (colorCombinerLocal == 0) ? iterB : constB_vec;
      } else {
        SimdF cLocalR_comb = (colorCombinerLocal == 0) ? iterR : constR_vec;
        SimdF cLocalG_comb = (colorCombinerLocal == 0) ? iterG : constG_vec;
        SimdF cLocalB_comb = (colorCombinerLocal == 0) ? iterB : constB_vec;

        SimdF cOtherR_comb =
            (colorCombinerOther == 0)
                ? iterR
                : ((colorCombinerOther == 1) ? texR : constR_vec);
        SimdF cOtherG_comb =
            (colorCombinerOther == 0)
                ? iterG
                : ((colorCombinerOther == 1) ? texG : constG_vec);
        SimdF cOtherB_comb =
            (colorCombinerOther == 0)
                ? iterB
                : ((colorCombinerOther == 1) ? texB : constB_vec);

        SimdF factR_comb = zero_vec, factG_comb = zero_vec,
               factB_comb = zero_vec;
        switch (colorCombinerFactor) {
          case 1:
            factR_comb = cLocalR_comb;
            factG_comb = cLocalG_comb;
            factB_comb = cLocalB_comb;
            break;
          case 2:
            factR_comb = aOther_fbi;
            factG_comb = aOther_fbi;
            factB_comb = aOther_fbi;
            break;
          case 3:
            factR_comb = aLocal_fbi;
            factG_comb = aLocal_fbi;
            factB_comb = aLocal_fbi;
            break;
          case 4:
            factR_comb = texA;
            factG_comb = texA;
            factB_comb = texA;
            break;
          case 5:
            factR_comb = texR;
            factG_comb = texG;
            factB_comb = texB;
            break;
          case 8:
            factR_comb = one_vec;
            factG_comb = one_vec;
            factB_comb = one_vec;
            break;
          case 9:
            factR_comb = one_vec - cLocalR_comb;
            factG_comb = one_vec - cLocalG_comb;
            factB_comb = one_vec - cLocalB_comb;
            break;
          case 10:
            factR_comb = one_vec - aOther_fbi;
            factG_comb = one_vec - aOther_fbi;
            factB_comb = one_vec - aOther_fbi;
            break;
          case 11:
            factR_comb = one_vec - aLocal_fbi;
            factG_comb = one_vec - aLocal_fbi;
            factB_comb = one_vec - aLocal_fbi;
            break;
          case 12:
            factR_comb = one_vec - texA;
            factG_comb = one_vec - texA;
            factB_comb = one_vec - texA;
            break;
        }

        red = zero_vec;
        green = zero_vec;
        blue = zero_vec;
        switch (colorCombinerFunc) {
          case 1:
            red = cLocalR_comb;
            green = cLocalG_comb;
            blue = cLocalB_comb;
            break;
          case 2:
            red = aLocal_fbi;
            green = aLocal_fbi;
            blue = aLocal_fbi;
            break;
          case 3:
            red = cOtherR_comb * factR_comb;
            green = cOtherG_comb * factG_comb;
            blue = cOtherB_comb * factB_comb;
            break;
          case 4:
            red = Fma(cOtherR_comb, factR_comb, cLocalR_comb);
            green = Fma(cOtherG_comb, factG_comb, cLocalG_comb);
            blue = Fma(cOtherB_comb, factB_comb, cLocalB_comb);
            break;
          case 5:
            red = Fma(cOtherR_comb, factR_comb, aLocal_fbi);
            green = Fma(cOtherG_comb, factG_comb, aLocal_fbi);
            blue = Fma(cOtherB_comb, factB_comb, aLocal_fbi);
            break;
          case 6:
            red = (cOtherR_comb - cLocalR_comb) * factR_comb;
            green = (cOtherG_comb - cLocalG_comb) * factG_comb;
            blue = (cOtherB_comb - cLocalB_comb) * factB_comb;
            break;
          case 7:
            red = Fma(cOtherR_comb - cLocalR_comb, factR_comb, cLocalR_comb);
            green = Fma(cOtherG_comb - cLocalG_comb, factG_comb, cLocalG_comb);
            blue = Fma(cOtherB_comb - cLocalB_comb, factB_comb, cLocalB_comb);
            break;
          case 8:
            red = Fma(cOtherR_comb - cLocalR_comb, factR_comb, aLocal_fbi);
            green = Fma(cOtherG_comb - cLocalG_comb, factG_comb, aLocal_fbi);
            blue = Fma(cOtherB_comb - cLocalB_comb, factB_comb, aLocal_fbi);
            break;
          case 9:
            red = cLocalR_comb * (one_vec - factR_comb);
            green = cLocalG_comb * (one_vec - factG_comb);
            blue = cLocalB_comb * (one_vec - factB_comb);
            break;
          case 16:
            red = aLocal_fbi - cLocalR_comb * factR_comb;
            green = aLocal_fbi - cLocalG_comb * factG_comb;
            blue = aLocal_fbi - cLocalB_comb * factB_comb;
            break;
        }
        if (colorCombinerInvert) {
          red = one_vec - red;
          green = one_vec - green;
          blue = one_vec - blue;
        }
      }

      red = Max(zero_vec, Min(one_vec, red));
      green = Max(zero_vec, Min(one_vec, green));
      blue = Max(zero_vec, Min(one_vec, blue));
      alpha = Max(zero_vec, Min(one_vec, alpha));

      // Preserve full 8-bit alpha into blending; RGB565 dithering runs
      // post-blend on color channels only (authentic 3dfx pipeline order).
      SimdF blendAlphaVal = alpha;

      // 8. Chromakey Emulation (matches authentic 3dfx cOther semantics, or
      // tex/combined RGB under VSA-100 ext combine, independent of stale
      // unbound-by-combiner TMU textures).
      if (chromakeyMode == 1) {
        const bool hasTex = HasTexture || hasTexture1;
        SimdF testR = red;
        SimdF testG = green;
        SimdF testB = blue;
        if ((extColorCombine & 0x80000000u) != 0u) {
          if (hasTex) {
            testR = texR;
            testG = texG;
            testB = texB;
          }
        } else if (colorCombinerOther == 1) {
          testR = texR;
          testG = texG;
          testB = texB;
        } else if (colorCombinerOther == 0) {
          testR = iterR;
          testG = iterG;
          testB = iterB;
        } else {
          testR = constR_vec;
          testG = constG_vec;
          testB = constB_vec;
        }

        SimdM chromaFail;
        const bool rangeEnabled = ((chromakeyRangeMode >> 28) & 1u) == 1u;
        if (rangeEnabled) {
          SimdM rMatch =
              (testR >= SimdF(chromaMinR)) & (testR <= SimdF(chromaMaxR));
          SimdM gMatch =
              (testG >= SimdF(chromaMinG)) & (testG <= SimdF(chromaMaxG));
          SimdM bMatch =
              (testB >= SimdF(chromaMinB)) & (testB <= SimdF(chromaMaxB));

          SimdM rRes = ((chromakeyRangeMode >> 26) & 1) ? !rMatch : rMatch;
          SimdM gRes = ((chromakeyRangeMode >> 25) & 1) ? !gMatch : gMatch;
          SimdM bRes = ((chromakeyRangeMode >> 24) & 1) ? !bMatch : bMatch;

          if ((chromakeyRangeMode >> 27) & 1) {
            chromaFail = rRes | gRes | bRes;
          } else {
            chromaFail = rRes & gRes & bRes;
          }
        } else {
          chromaFail = (Abs(testR - SimdF(chromaR)) < SimdF(0.001f)) &
                       (Abs(testG - SimdF(chromaG)) < SimdF(0.001f)) &
                       (Abs(testB - SimdF(chromaB)) < SimdF(0.001f));
        }
        coverageMask = coverageMask & !chromaFail;
        if (coverageMask.AllZero()) continue;
      }

      // 9. Alpha Testing
      if (alphaTestOp != 7) {
        SimdM alphaPass;
        SimdF ref(alphaTestRef);
        switch (alphaTestOp) {
          case 0:
            alphaPass = SimdM::False();
            break;
          case 1:
            alphaPass = alpha < ref;
            break;
          case 2:
            alphaPass = alpha == ref;
            break;
          case 3:
            alphaPass = alpha <= ref;
            break;
          case 4:
            alphaPass = alpha > ref;
            break;
          case 5:
            alphaPass = alpha != ref;
            break;
          case 6:
            alphaPass = alpha >= ref;
            break;
          default:
            alphaPass = SimdM::True();
            break;
        }
        coverageMask = coverageMask & alphaPass;
        if (coverageMask.AllZero()) continue;
      }

      // 9.5. Hardware Stencil Testing (before Depth Test — fully vectorized)
      SimdM stencilPassMask = coverageMask;
      SimdI curStencil;
      uint8_t* stencilPtr = nullptr;
      bool stencilDirty = false;
      if (__builtin_expect(stencilEnabled && stencilBuffer != nullptr, 0)) {
        stencilPtr = &stencilBuffer[static_cast<size_t>(y) * width + x];
        curStencil = SimdTraits::LoadStencilBlock(stencilPtr, width);
        const SimdM sCmp = EvaluateStencilCompareVec<SimdI, SimdM>(
            stencilCompareOp, stencilMaskedRef_vec,
            curStencil & stencilReadMask_vec);
        stencilPassMask = coverageMask & sCmp;
        const SimdM stencilFailMask = coverageMask & !sCmp;
        if (stencilWriteMask != 0u && stencilFailOp != 0u &&
            stencilFailMask.AnyTrue()) {
          const SimdI failedVal = ApplyStencilOpVec(
              stencilFailOp, curStencil, stencilRef_vec, stencilWriteMask_vec,
              stencilInvWriteMask_vec);
          curStencil = Select(stencilFailMask, failedVal, curStencil);
          stencilDirty = true;
        }
        if (stencilPassMask.AllZero()) {
          if (stencilDirty) {
            SimdTraits::StoreStencilBlock(stencilPtr, width, curStencil);
          }
          continue;
        }
        coverageMask = stencilPassMask;
      }

      // 10. Depth Testing (late path for alpha-test / chromakey / stencil)
      if (needDepthOp && !canEarlyDepth) {
        if (!evalAndApplyDepth(x, y, w1_vec, w2_vec, wVal, coverageMask)) {
          continue;
        }
      }

      // 10.5. Hardware Stencil ZFail / ZPass updates (fully vectorized)
      if (__builtin_expect(stencilEnabled && stencilBuffer != nullptr, 0)) {
        const SimdM zPassMask = coverageMask;
        const SimdM zFailMask = stencilPassMask & !zPassMask;
        if (stencilWriteMask != 0u) {
          if (stencilZFailOp != 0u && zFailMask.AnyTrue()) {
            const SimdI zfVal = ApplyStencilOpVec(
                stencilZFailOp, curStencil, stencilRef_vec,
                stencilWriteMask_vec, stencilInvWriteMask_vec);
            curStencil = Select(zFailMask, zfVal, curStencil);
            stencilDirty = true;
          }
          if (stencilZPassOp != 0u && zPassMask.AnyTrue()) {
            const SimdI zpVal = ApplyStencilOpVec(
                stencilZPassOp, curStencil, stencilRef_vec,
                stencilWriteMask_vec, stencilInvWriteMask_vec);
            curStencil = Select(zPassMask, zpVal, curStencil);
            stencilDirty = true;
          }
        }
        if (stencilDirty) {
          SimdTraits::StoreStencilBlock(stencilPtr, width, curStencil);
        }
        if (zPassMask.AllZero()) continue;
      }

      // Capture pre-fog color for GR_BLEND_PREFOG_COLOR (multi-pass fog)
      const SimdF preFogR = red;
      const SimdF preFogG = green;
      const SimdF preFogB = blue;

      // 11. Fog Stage (fully vectorized table fog — 0-mismatch index vs scalar)
      if ((fogMode & 0x0Fu) != 0u) {
        SimdF f_vec = zero_vec;
        uint32_t fogSource = fogMode & 0x0F;
        if (fogSource == 4) {
          f_vec = iterA;
        } else if (fogSource == 3) {
          const SimdF zFog = Fma(w2_vec, dc_z, Fma(w1_vec, db_z, a_z));
          f_vec = Min(Max(zFog, zero_vec), one_vec);
        } else if (fogSource == 1) {
          const SimdF fogVal =
              Fma(w2_vec, dc_fog, Fma(w1_vec, db_fog, a_fog));
          f_vec = EvaluateTableFogVec<SimdF, SimdI, SimdM>(fogVal, fogTableF);
        } else {
          f_vec = EvaluateTableFogVec<SimdF, SimdI, SimdM>(wVal, fogTableF);
        }

        SimdF srcScale =
            ((fogMode & 0x100) != 0) ? zero_vec : (one_vec - f_vec);
        SimdF fogScale = ((fogMode & 0x200) != 0) ? zero_vec : f_vec;

        red = Fma(red, srcScale, SimdF(fogR) * fogScale);
        green = Fma(green, srcScale, SimdF(fogG) * fogScale);
        blue = Fma(blue, srcScale, SimdF(fogB) * fogScale);
      }

      // 12. Framebuffer Write & Alpha Blending
      uint32_t* pixPtr = &pixels[y * width + x];
      SimdF blendedR = red;
      SimdF blendedG = green;
      SimdF blendedB = blue;
      SimdF blendedA = blendAlphaVal;
      SimdI dstWord;

      if constexpr (BlendEnabled) {
        dstWord = SimdTraits::LoadColorBlock(pixPtr, width);
        SimdF dstR = SimdF::Convert((dstWord >> 16) & maskFF_i) * inv255_vec;
        SimdF dstG = SimdF::Convert((dstWord >> 8) & maskFF_i) * inv255_vec;
        SimdF dstB = SimdF::Convert(dstWord & maskFF_i) * inv255_vec;

        if (blendFastPath == 1) {
          SimdF omA = one_vec - blendAlphaVal;
          blendedR = Min(one_vec, Fma(red, blendAlphaVal, dstR * omA));
          blendedG = Min(one_vec, Fma(green, blendAlphaVal, dstG * omA));
          blendedB = Min(one_vec, Fma(blue, blendAlphaVal, dstB * omA));
          blendedA = Min(one_vec, blendAlphaVal);
        } else if (blendFastPath == 2) {
          blendedR = Min(one_vec, red * dstR);
          blendedG = Min(one_vec, green * dstG);
          blendedB = Min(one_vec, blue * dstB);
          blendedA = Min(one_vec, blendAlphaVal);
        } else if (blendFastPath == 3) {
          blendedR = Min(one_vec, red + dstR);
          blendedG = Min(one_vec, green + dstG);
          blendedB = Min(one_vec, blue + dstB);
          blendedA = Min(one_vec, blendAlphaVal);
        } else {
          SimdF dstA = blendNeedsDstA
                            ? (SimdF::Convert((dstWord >> 24) & maskFF_i) *
                               inv255_vec)
                            : zero_vec;
          blendedR = ApplyBlendOpVec(
              rgbBlendOp,
              red * GetBlendFactorSIMD(rgbSrcBlend, red, preFogR, dstR,
                                       blendAlphaVal, dstA, false),
              dstR * GetBlendFactorSIMD(rgbDstBlend, red, preFogR, dstR,
                                        blendAlphaVal, dstA, true));
          blendedG = ApplyBlendOpVec(
              rgbBlendOp,
              green * GetBlendFactorSIMD(rgbSrcBlend, green, preFogG, dstG,
                                         blendAlphaVal, dstA, false),
              dstG * GetBlendFactorSIMD(rgbDstBlend, green, preFogG, dstG,
                                        blendAlphaVal, dstA, true));
          blendedB = ApplyBlendOpVec(
              rgbBlendOp,
              blue * GetBlendFactorSIMD(rgbSrcBlend, blue, preFogB, dstB,
                                        blendAlphaVal, dstA, false),
              dstB * GetBlendFactorSIMD(rgbDstBlend, blue, preFogB, dstB,
                                        blendAlphaVal, dstA, true));
          blendedA = ApplyBlendOpVec(
              alphaBlendOp,
              blendAlphaVal *
                  GetBlendFactorSIMD(alphaSrcBlend, blendAlphaVal,
                                     blendAlphaVal, dstA, blendAlphaVal, dstA,
                                     false),
              dstA * GetBlendFactorSIMD(alphaDstBlend, blendAlphaVal,
                                        blendAlphaVal, dstA, blendAlphaVal,
                                        dstA, true));
        }
      }

      SimdI rVal = SimdI::Convert(
          Max(zero_vec, Min(c255_vec, Fma(blendedR, c255_vec, half_vec))));
      SimdI gVal = SimdI::Convert(
          Max(zero_vec, Min(c255_vec, Fma(blendedG, c255_vec, half_vec))));
      SimdI bVal = SimdI::Convert(
          Max(zero_vec, Min(c255_vec, Fma(blendedB, c255_vec, half_vec))));
      SimdI aVal = SimdI::Convert(
          Max(zero_vec, Min(c255_vec, Fma(blendedA, c255_vec, half_vec))));

      if constexpr (DitherEnabled) {
        SimdI ditheredR =
            ((rVal << 1) - (rVal >> 4) + (rVal >> 7) + rowDith) >> 1;
        SimdI r = Min(SimdI(31), ditheredR >> 3);

        SimdI ditheredG =
            ((gVal << 2) - (gVal >> 4) + (gVal >> 6) + rowDith) >> 2;
        SimdI g = Min(SimdI(63), ditheredG >> 2);

        SimdI ditheredB =
            ((bVal << 1) - (bVal >> 4) + (bVal >> 7) + rowDith) >> 1;
        SimdI b = Min(SimdI(31), ditheredB >> 3);

        rVal = (r << 3) | (r >> 2);
        gVal = (g << 2) | (g >> 4);
        bVal = (b << 3) | (b >> 2);
      }

      SimdI finalColor = (aVal << 24) | (rVal << 16) | (gVal << 8) | bVal;

      if constexpr (!BlendEnabled) {
        if (fullColorMask && coverageMask.AllTrue()) {
          SimdTraits::StoreColorBlock(pixPtr, width, finalColor);
          continue;
        }
        dstWord = SimdTraits::LoadColorBlock(pixPtr, width);
      }

      if (!fullColorMask) {
        finalColor = (finalColor & colorMask_vec) | (dstWord & invColorMask_vec);
      }

      SimdI writeColor = Select(coverageMask, finalColor, dstWord);
      SimdTraits::StoreColorBlock(pixPtr, width, writeColor);
    }
  }
}


}  // namespace GlideWrapper
