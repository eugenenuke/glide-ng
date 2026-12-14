#include "CpuLfbStaging.h"

#include <algorithm>
#include <cstring>

#include "backends/GlideStateTracker.h"
#include "backends/software/ThreadPool.h"
#include "core/GlideConstants.h"
#include "core/Logger.h"
#include "core/SimdKernels.h"

namespace GlideWrapper {

namespace {

inline uint16_t Color24ToRgb565(uint32_t color, uint32_t pixelFormatOverride) {
  const uint32_t argb = GrColorToCanonicalArgb(color, pixelFormatOverride);
  const uint32_t r = (argb >> 16) & 0xFFu;
  const uint32_t g = (argb >> 8) & 0xFFu;
  const uint32_t b = argb & 0xFFu;
  return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

inline uint16_t Color24ToRgb555(uint32_t color, uint32_t pixelFormatOverride) {
  const uint32_t argb = GrColorToCanonicalArgb(color, pixelFormatOverride);
  const uint32_t r = (argb >> 16) & 0xFFu;
  const uint32_t g = (argb >> 8) & 0xFFu;
  const uint32_t b = argb & 0xFFu;
  return static_cast<uint16_t>(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
}

inline uint32_t Color24ToRgb888(uint32_t color, uint32_t pixelFormatOverride) {
  return GrColorToCanonicalArgb(color, pixelFormatOverride) & 0x00FFFFFFu;
}

inline void EvalRgbBlendFactor(uint32_t factorEnum, bool isSrc, uint32_t srcA,
                               uint32_t dstA, uint32_t srcR, uint32_t srcG,
                               uint32_t srcB, uint32_t dstR, uint32_t dstG,
                               uint32_t dstB, float& fR, float& fG,
                               float& fB) {
  switch (factorEnum) {
    case 0:  // GR_BLEND_ZERO
      fR = fG = fB = 0.0f;
      return;
    case 1:  // GR_BLEND_SRC_ALPHA
      fR = fG = fB = srcA / 255.0f;
      return;
    case 2:  // GR_BLEND_DST_COLOR (src) / GR_BLEND_SRC_COLOR (dst)
      if (isSrc) {
        fR = dstR / 255.0f;
        fG = dstG / 255.0f;
        fB = dstB / 255.0f;
      } else {
        fR = srcR / 255.0f;
        fG = srcG / 255.0f;
        fB = srcB / 255.0f;
      }
      return;
    case 3:  // GR_BLEND_DST_ALPHA
      fR = fG = fB = dstA / 255.0f;
      return;
    case 4:  // GR_BLEND_ONE
      fR = fG = fB = 1.0f;
      return;
    case 5:  // GR_BLEND_ONE_MINUS_SRC_ALPHA
      fR = fG = fB = 1.0f - (srcA / 255.0f);
      return;
    case 6:  // GR_BLEND_ONE_MINUS_DST_COLOR (src) / ONE_MINUS_SRC_COLOR (dst)
      if (isSrc) {
        fR = 1.0f - (dstR / 255.0f);
        fG = 1.0f - (dstG / 255.0f);
        fB = 1.0f - (dstB / 255.0f);
      } else {
        fR = 1.0f - (srcR / 255.0f);
        fG = 1.0f - (srcG / 255.0f);
        fB = 1.0f - (srcB / 255.0f);
      }
      return;
    case 7:  // GR_BLEND_ONE_MINUS_DST_ALPHA
      fR = fG = fB = 1.0f - (dstA / 255.0f);
      return;
    case 8:  // GR_BLEND_SAME_COLOR_EXT
      if (isSrc) {
        fR = srcR / 255.0f;
        fG = srcG / 255.0f;
        fB = srcB / 255.0f;
      } else {
        fR = dstR / 255.0f;
        fG = dstG / 255.0f;
        fB = dstB / 255.0f;
      }
      return;
    case 9:  // GR_BLEND_ONE_MINUS_SAME_COLOR_EXT
      if (isSrc) {
        fR = 1.0f - (srcR / 255.0f);
        fG = 1.0f - (srcG / 255.0f);
        fB = 1.0f - (srcB / 255.0f);
      } else {
        fR = 1.0f - (dstR / 255.0f);
        fG = 1.0f - (dstG / 255.0f);
        fB = 1.0f - (dstB / 255.0f);
      }
      return;
    case 15:  // GR_BLEND_ALPHA_SATURATE (src) / GR_BLEND_PREFOG_COLOR (dst)
      if (isSrc) {
        const uint32_t invDstA = (dstA < 255u) ? (255u - dstA) : 0u;
        const float f = std::min(srcA, invDstA) / 255.0f;
        fR = fG = fB = f;
      } else {
        // LFB pixel-pipeline writes bypass vertex/table fog, so pre-fog
        // color equals the incoming source RGB pixel.
        fR = srcR / 255.0f;
        fG = srcG / 255.0f;
        fB = srcB / 255.0f;
      }
      return;
    default:
      fR = fG = fB = isSrc ? 1.0f : 0.0f;
      return;
  }
}

template <uint32_t SrcFmt, bool ChromakeyEnabled, bool BlendEnabled,
          bool HasRefData>
struct LfbRowProcessor {
  static inline void ProcessRow(uint32_t y, uint32_t dstX, uint32_t dstY,
                                uint32_t srcWidth, uint32_t fbWidth,
                                uint32_t fbHeight,
                                uint32_t pixelFormatOverride, uint32_t* pixels,
                                const uint8_t* inBytes, const uint8_t* refBytes,
                                int32_t srcStride,
                                const LfbPipelineConfig& config,
                                uint32_t& rowModifiedCount) {
    uint32_t writeY = dstY + y;
    if (writeY >= fbHeight) return;

    const std::ptrdiff_t rowOffset =
        static_cast<std::ptrdiff_t>(y) * static_cast<std::ptrdiff_t>(srcStride);
    const uint8_t* rowIn = inBytes + rowOffset;
    const uint8_t* rowRef = HasRefData ? (refBytes + rowOffset) : nullptr;

    if (dstX >= fbWidth) return;
    const uint32_t activeWidth = std::min(srcWidth, fbWidth - dstX);
    constexpr bool is16Bit =
        (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 12 ||
         SrcFmt == 13 || SrcFmt == 14 || SrcFmt == 15);
    constexpr size_t srcElemBytes =
        (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 15) ? 2u : 4u;
    if constexpr (HasRefData) {
      if (std::memcmp(rowIn, rowRef,
                      static_cast<size_t>(activeWidth) * srcElemBytes) == 0) {
        return;
      }
    }

    if constexpr (!ChromakeyEnabled && !BlendEnabled && !HasRefData) {
      if (!config.swizzleBytes && !config.swapWords &&
          config.writeColorFormat == 0u) {
        uint32_t* dstRow =
            pixels + static_cast<size_t>(writeY) * fbWidth + dstX;
        if constexpr (SrcFmt == 0) {
          GetSimdKernels().ConvertRgb565ToBgra32(
              reinterpret_cast<const uint16_t*>(rowIn), dstRow, activeWidth);
          rowModifiedCount += activeWidth;
          return;
        } else if constexpr (SrcFmt == 1 || SrcFmt == 2) {
          GetSimdKernels().ConvertArgb1555ToBgra32(
              reinterpret_cast<const uint16_t*>(rowIn), dstRow, activeWidth,
              /*preserveAlpha=*/(SrcFmt == 2));
          rowModifiedCount += activeWidth;
          return;
        } else if constexpr (SrcFmt == 0x100u) {
          std::memcpy(dstRow, rowIn,
                      static_cast<size_t>(activeWidth) * sizeof(uint32_t));
          rowModifiedCount += activeWidth;
          return;
        }
      }
    }

    uint16_t chroma16 = 0;
    uint32_t chroma24 = 0;
    if constexpr (ChromakeyEnabled) {
      if constexpr (SrcFmt == 0 || SrcFmt == 12) {
        chroma16 = Color24ToRgb565(config.chromakeyValue, pixelFormatOverride);
      } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                           SrcFmt == 14) {
        chroma16 = Color24ToRgb555(config.chromakeyValue, pixelFormatOverride);
      } else {
        chroma24 = Color24ToRgb888(config.chromakeyValue, pixelFormatOverride);
      }
    }

    for (uint32_t x = 0; x < activeWidth; ++x) {
      uint32_t writeX = dstX + x;

      // 1. Extract raw source pixel
      uint16_t c16 = 0;
      uint32_t c32 = 0;
      if constexpr (is16Bit) {
        if constexpr (SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 14) {
          c16 = static_cast<uint16_t>(
              reinterpret_cast<const uint32_t*>(rowIn)[x] & 0xFFFF);
        } else {
          c16 = reinterpret_cast<const uint16_t*>(rowIn)[x];
        }
      } else {
        c32 = reinterpret_cast<const uint32_t*>(rowIn)[x];
      }

      // 2. Dirty tracking check (on raw unswizzled sentinel before swizzle)
      if constexpr (HasRefData) {
        if constexpr (is16Bit) {
          uint16_t ref16;
          if constexpr (SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 14) {
            ref16 = static_cast<uint16_t>(
                reinterpret_cast<const uint32_t*>(rowRef)[x] & 0xFFFF);
          } else {
            ref16 = reinterpret_cast<const uint16_t*>(rowRef)[x];
          }
          if (c16 == ref16) continue;
        } else {
          uint32_t ref32 = reinterpret_cast<const uint32_t*>(rowRef)[x];
          if (c32 == ref32) continue;
        }
      }

      // 2b. Optional grLfbWriteColorSwizzle (byte-swap / word-swap)
      if (config.swizzleBytes) {
        if constexpr (is16Bit) {
          c16 = static_cast<uint16_t>((c16 >> 8) | (c16 << 8));
        } else {
          c32 = ((c32 & 0x000000FFu) << 24) | ((c32 & 0x0000FF00u) << 8) |
                ((c32 & 0x00FF0000u) >> 8) | ((c32 & 0xFF000000u) >> 24);
        }
      }
      if (config.swapWords && !is16Bit) {
        c32 = (c32 >> 16) | (c32 << 16);
      }

      // 3. Chroma Keying check
      if constexpr (ChromakeyEnabled) {
        if constexpr (SrcFmt == 0 || SrcFmt == 12) {
          if (c16 == chroma16) continue;
        } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                             SrcFmt == 14) {
          if ((c16 & 0x7FFFu) == chroma16) continue;
        } else if constexpr (!is16Bit) {
          if ((c32 & 0x00FFFFFFu) == chroma24) continue;
        }
      }

      // 4. Unpack pixel to 32-bit ARGB
      uint32_t pWord = 0xFF000000;
      if constexpr (SrcFmt == 0 || SrcFmt == 12) {
        uint32_t r = kExpand5[(c16 >> 11) & 0x1F];
        uint32_t g = kExpand6[(c16 >> 5) & 0x3F];
        uint32_t b = kExpand5[c16 & 0x1F];
        pWord = (255u << 24) | (r << 16) | (g << 8) | b;
      } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                           SrcFmt == 14) {
        uint32_t r = kExpand5[(c16 >> 10) & 0x1F];
        uint32_t g = kExpand5[(c16 >> 5) & 0x1F];
        uint32_t b = kExpand5[c16 & 0x1F];
        uint32_t a =
            (SrcFmt == 2 || SrcFmt == 14) ? (((c16 >> 15) & 1) ? 255 : 0) : 255;
        pWord = (a << 24) | (r << 16) | (g << 8) | b;
      } else if constexpr (SrcFmt == 0x100u) {
        // Internal lossless canonical 0xAARRGGBB restore (used by TEXTUREBUFFER).
        (void)pixelFormatOverride;
        pWord = c32;
      } else {
        // Glide LFB 888/8888 pixel words honor grLfbWriteColorFormat
        // (0=ARGB, 1=ABGR, 2=RGBA, 3=BGRA).
        (void)pixelFormatOverride;
        const uint32_t canon32 =
            (config.writeColorFormat == 0u)
                ? c32
                : GrColorToCanonicalArgb(c32, config.writeColorFormat);
        uint32_t r8 = kExpand5[((canon32 >> 16) & 0xFF) >> 3];
        uint32_t g8 = kExpand6[((canon32 >> 8) & 0xFF) >> 2];
        uint32_t b8 = kExpand5[(canon32 & 0xFF) >> 3];
        uint32_t a8 = (canon32 >> 24) & 0xFF;
        if constexpr (SrcFmt == 4 || SrcFmt == 15) {
          a8 = 255;
        }
        pWord = (a8 << 24) | (r8 << 16) | (g8 << 8) | b8;
      }

      // 5. Alpha Blending
      if constexpr (BlendEnabled) {
        uint32_t srcA = (pWord >> 24) & 0xFF;
        uint32_t srcR = (pWord >> 16) & 0xFF;
        uint32_t srcG = (pWord >> 8) & 0xFF;
        uint32_t srcB = pWord & 0xFF;

        if constexpr (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 4 ||
                      SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 15) {
          srcA = config.constantAlpha;
        }

        uint32_t dstWord = pixels[writeY * fbWidth + writeX];
        uint32_t dstA = (dstWord >> 24) & 0xFF;
        uint32_t dstR = (dstWord >> 16) & 0xFF;
        uint32_t dstG = (dstWord >> 8) & 0xFF;
        uint32_t dstB = dstWord & 0xFF;

        float sR, sG, sB, dR, dG, dB;
        EvalRgbBlendFactor(config.rgbSrcBlend, true, srcA, dstA, srcR, srcG,
                           srcB, dstR, dstG, dstB, sR, sG, sB);
        EvalRgbBlendFactor(config.rgbDstBlend, false, srcA, dstA, srcR, srcG,
                           srcB, dstR, dstG, dstB, dR, dG, dB);

        uint32_t finalR =
            static_cast<uint32_t>(srcR * sR + dstR * dR + 0.5f);
        uint32_t finalG =
            static_cast<uint32_t>(srcG * sG + dstG * dG + 0.5f);
        uint32_t finalB =
            static_cast<uint32_t>(srcB * sB + dstB * dB + 0.5f);

        finalR = std::min(255u, finalR);
        finalG = std::min(255u, finalG);
        finalB = std::min(255u, finalB);

        pWord = (255u << 24) | (finalR << 16) | (finalG << 8) | finalB;
      }

      pixels[writeY * fbWidth + writeX] = pWord;
      rowModifiedCount++;
    }
  }
};

template <uint32_t SrcFmt, bool ChromakeyEnabled,
          CpuLfbStaging::OverlayBlendMode Mode, bool HasRefData>
struct LfbOverlayRowProcessor {
  static inline void ProcessRow(uint32_t y, uint32_t dstX, uint32_t dstY,
                                uint32_t srcWidth, uint32_t fbWidth,
                                uint32_t fbHeight,
                                uint32_t pixelFormatOverride, uint32_t* overlay,
                                const uint8_t* inBytes, const uint8_t* refBytes,
                                int32_t srcStride,
                                const LfbPipelineConfig& config,
                                uint32_t& rowModifiedCount) {
    uint32_t writeY = dstY + y;
    if (writeY >= fbHeight) return;

    const std::ptrdiff_t rowOffset =
        static_cast<std::ptrdiff_t>(y) * static_cast<std::ptrdiff_t>(srcStride);
    const uint8_t* rowIn = inBytes + rowOffset;
    const uint8_t* rowRef = HasRefData ? (refBytes + rowOffset) : nullptr;

    if (dstX >= fbWidth) return;
    const uint32_t activeWidth = std::min(srcWidth, fbWidth - dstX);
    constexpr bool is16Bit =
        (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 12 ||
         SrcFmt == 13 || SrcFmt == 14 || SrcFmt == 15);
    constexpr size_t srcElemBytes =
        (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 15) ? 2u : 4u;
    if constexpr (HasRefData) {
      if (std::memcmp(rowIn, rowRef,
                      static_cast<size_t>(activeWidth) * srcElemBytes) == 0) {
        return;
      }
    }

    uint16_t chroma16 = 0;
    uint32_t chroma24 = 0;
    if constexpr (ChromakeyEnabled) {
      if constexpr (SrcFmt == 0 || SrcFmt == 12) {
        chroma16 = Color24ToRgb565(config.chromakeyValue, pixelFormatOverride);
      } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                           SrcFmt == 14) {
        chroma16 = Color24ToRgb555(config.chromakeyValue, pixelFormatOverride);
      } else {
        chroma24 = Color24ToRgb888(config.chromakeyValue, pixelFormatOverride);
      }
    }

    uint32_t* dstRow = overlay + static_cast<size_t>(writeY) * fbWidth;
    if constexpr (Mode == CpuLfbStaging::OverlayBlendMode::AlphaOver &&
                  !ChromakeyEnabled && !HasRefData) {
      const bool alphaBlendOverlay =
          config.pixelPipeline && (config.rgbSrcBlend == 1u);
      if (!alphaBlendOverlay) {
        if constexpr (SrcFmt == 0) {
          GetSimdKernels().ConvertRgb565ToBgra32(
              reinterpret_cast<const uint16_t*>(rowIn), dstRow + dstX,
              activeWidth);
          rowModifiedCount += activeWidth;
          return;
        } else if constexpr (SrcFmt == 1 || SrcFmt == 2) {
          GetSimdKernels().ConvertArgb1555ToBgra32(
              reinterpret_cast<const uint16_t*>(rowIn), dstRow + dstX,
              activeWidth, /*preserveAlpha=*/false);
          rowModifiedCount += activeWidth;
          return;
        }
      }
    }
    for (uint32_t x = 0; x < activeWidth; ++x) {
      uint32_t writeX = dstX + x;

      uint16_t c16 = 0;
      uint32_t c32 = 0;
      if constexpr (is16Bit) {
        if constexpr (SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 14) {
          c16 = static_cast<uint16_t>(
              reinterpret_cast<const uint32_t*>(rowIn)[x] & 0xFFFF);
        } else {
          c16 = reinterpret_cast<const uint16_t*>(rowIn)[x];
        }
      } else {
        c32 = reinterpret_cast<const uint32_t*>(rowIn)[x];
      }

      if constexpr (HasRefData) {
        if constexpr (is16Bit) {
          uint16_t ref16;
          if constexpr (SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 14) {
            ref16 = static_cast<uint16_t>(
                reinterpret_cast<const uint32_t*>(rowRef)[x] & 0xFFFF);
          } else {
            ref16 = reinterpret_cast<const uint16_t*>(rowRef)[x];
          }
          if (c16 == ref16) continue;
        } else {
          uint32_t ref32 = reinterpret_cast<const uint32_t*>(rowRef)[x];
          if (c32 == ref32) continue;
        }
      }

      if constexpr (ChromakeyEnabled) {
        if constexpr (SrcFmt == 0 || SrcFmt == 12) {
          if (c16 == chroma16) continue;
        } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                             SrcFmt == 14) {
          if ((c16 & 0x7FFFu) == chroma16) continue;
        } else if constexpr (!is16Bit) {
          if ((c32 & 0x00FFFFFFu) == chroma24) continue;
        }
      }

      uint32_t r = 0, g = 0, b = 0, a = 255;
      if constexpr (SrcFmt == 0 || SrcFmt == 12) {
        r = kExpand5[(c16 >> 11) & 0x1F];
        g = kExpand6[(c16 >> 5) & 0x3F];
        b = kExpand5[c16 & 0x1F];
      } else if constexpr (SrcFmt == 1 || SrcFmt == 2 || SrcFmt == 13 ||
                           SrcFmt == 14) {
        r = kExpand5[(c16 >> 10) & 0x1F];
        g = kExpand5[(c16 >> 5) & 0x1F];
        b = kExpand5[c16 & 0x1F];
        a = (SrcFmt == 2 || SrcFmt == 14) ? (((c16 >> 15) & 1) ? 255 : 0) : 255;
      } else if constexpr (SrcFmt == 0x100u) {
        (void)pixelFormatOverride;
        r = (c32 >> 16) & 0xFFu;
        g = (c32 >> 8) & 0xFFu;
        b = c32 & 0xFFu;
        a = (c32 >> 24) & 0xFFu;
      } else {
        (void)pixelFormatOverride;
        r = kExpand5[((c32 >> 16) & 0xFF) >> 3];
        g = kExpand6[((c32 >> 8) & 0xFF) >> 2];
        b = kExpand5[(c32 & 0xFF) >> 3];
        a = (SrcFmt == 4 || SrcFmt == 15) ? 255 : ((c32 >> 24) & 0xFF);
      }

      const uint32_t existing = dstRow[writeX];
      const uint32_t existingA = (existing >> 24) & 0xFFu;

      if constexpr (Mode == CpuLfbStaging::OverlayBlendMode::AlphaOver) {
        uint32_t outA = 255u;
        if (config.pixelPipeline && config.rgbSrcBlend == 1u) {
          if constexpr (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 4 ||
                        SrcFmt == 12 || SrcFmt == 13 || SrcFmt == 15) {
            outA = config.constantAlpha;
          } else {
            outA = a;
          }
        }
        if (outA == 0u) {
          continue;
        }
        if (outA == 255u || existingA == 0u) {
          dstRow[writeX] = (outA << 24) | (r << 16) | (g << 8) | b;
        } else {
          // Porter-Duff SRC OVER DST when stacking two LFB overlays before
          // flush (e.g., persistent guest LFB write followed by grShamelessPlug).
          const float sa = outA / 255.0f;
          const float da = existingA / 255.0f;
          const float resA = sa + da * (1.0f - sa);
          const float invResA = (resA > 0.0f) ? (1.0f / resA) : 0.0f;
          const uint32_t er = (existing >> 16) & 0xFFu;
          const uint32_t eg = (existing >> 8) & 0xFFu;
          const uint32_t eb = existing & 0xFFu;
          const uint32_t rr = std::min(
              255u,
              static_cast<uint32_t>((r * sa + er * da * (1.0f - sa)) * invResA +
                                    0.5f));
          const uint32_t rg = std::min(
              255u,
              static_cast<uint32_t>((g * sa + eg * da * (1.0f - sa)) * invResA +
                                    0.5f));
          const uint32_t rb = std::min(
              255u,
              static_cast<uint32_t>((b * sa + eb * da * (1.0f - sa)) * invResA +
                                    0.5f));
          const uint32_t ra =
              std::min(255u, static_cast<uint32_t>(resA * 255.0f + 0.5f));
          dstRow[writeX] = (ra << 24) | (rr << 16) | (rg << 8) | rb;
        }
      } else if constexpr (Mode == CpuLfbStaging::OverlayBlendMode::Additive) {
        if (config.rgbSrcBlend == 1u) {
          const uint32_t sa =
              (SrcFmt == 0 || SrcFmt == 1 || SrcFmt == 4 || SrcFmt == 12 ||
               SrcFmt == 13 || SrcFmt == 15)
                  ? config.constantAlpha
                  : a;
          if (sa == 0u) {
            continue;
          }
          if (sa < 255u) {
            r = (r * sa + 127u) / 255u;
            g = (g * sa + 127u) / 255u;
            b = (b * sa + 127u) / 255u;
          }
        }
        if (existingA == 0u) {
          dstRow[writeX] = 0xFF000000u | (r << 16) | (g << 8) | b;
        } else {
          const uint32_t rr = std::min(255u, ((existing >> 16) & 0xFFu) + r);
          const uint32_t rg = std::min(255u, ((existing >> 8) & 0xFFu) + g);
          const uint32_t rb = std::min(255u, (existing & 0xFFu) + b);
          dstRow[writeX] = 0xFF000000u | (rr << 16) | (rg << 8) | rb;
        }
      } else if constexpr (Mode == CpuLfbStaging::OverlayBlendMode::Multiply) {
        if (existingA == 0u) {
          dstRow[writeX] = 0xFF000000u | (r << 16) | (g << 8) | b;
        } else {
          const uint32_t rr = (((existing >> 16) & 0xFFu) * r + 127u) / 255u;
          const uint32_t rg = (((existing >> 8) & 0xFFu) * g + 127u) / 255u;
          const uint32_t rb = ((existing & 0xFFu) * b + 127u) / 255u;
          dstRow[writeX] = 0xFF000000u | (rr << 16) | (rg << 8) | rb;
        }
      } else {
        // Screen: (ONE, ONE_MINUS_SRC_COLOR) or (ONE_MINUS_DST_COLOR, ONE).
        if (existingA == 0u) {
          dstRow[writeX] = 0xFF000000u | (r << 16) | (g << 8) | b;
        } else {
          const uint32_t er = (existing >> 16) & 0xFFu;
          const uint32_t eg = (existing >> 8) & 0xFFu;
          const uint32_t eb = existing & 0xFFu;
          const uint32_t rr = std::min(255u, er + r - (er * r + 127u) / 255u);
          const uint32_t rg = std::min(255u, eg + g - (eg * g + 127u) / 255u);
          const uint32_t rb = std::min(255u, eb + b - (eb * b + 127u) / 255u);
          dstRow[writeX] = 0xFF000000u | (rr << 16) | (rg << 8) | rb;
        }
      }
      rowModifiedCount++;
    }
  }
};

template <uint32_t SrcFmt, bool ChromakeyEnabled,
          CpuLfbStaging::OverlayBlendMode Mode, bool HasRefData>
void RunWriteOverlay(uint32_t srcHeight, uint32_t dstX, uint32_t dstY,
                     uint32_t srcWidth, uint32_t fbWidth, uint32_t fbHeight,
                     uint32_t pixelFormatOverride, uint32_t* overlay,
                     const uint8_t* inBytes, const uint8_t* refBytes,
                     int32_t srcStride, const LfbPipelineConfig& config,
                     uint32_t& modifiedCount,
                     CpuLfbStaging::DirtyBand* outBands,
                     size_t& outBandCount) {
  outBandCount = 0;
  bool inBand = false;
  uint32_t bandStart = 0;
  uint32_t bandEnd = 0;
  auto pushBand = [&](uint32_t bMin, uint32_t bMax) {
    if (outBandCount > 0 && outBands[outBandCount - 1].maxY + 5 >= bMin) {
      outBands[outBandCount - 1].maxY = std::max(outBands[outBandCount - 1].maxY, bMax);
      return;
    }
    if (outBandCount < CpuLfbStaging::kMaxOverlayBands) {
      outBands[outBandCount++] = {bMin, bMax};
    } else {
      // Collapse into the last band to keep band count bounded.
      outBands[outBandCount - 1].maxY = std::max(outBands[outBandCount - 1].maxY, bMax);
    }
  };
  for (uint32_t y = 0; y < srcHeight; ++y) {
    uint32_t rowModifiedCount = 0;
    LfbOverlayRowProcessor<SrcFmt, ChromakeyEnabled, Mode,
                           HasRefData>::ProcessRow(y, dstX, dstY, srcWidth,
                                                   fbWidth, fbHeight,
                                                   pixelFormatOverride, overlay,
                                                   inBytes, refBytes, srcStride,
                                                   config, rowModifiedCount);
    if (rowModifiedCount > 0) {
      const uint32_t wy = dstY + y;
      if (!inBand) {
        inBand = true;
        bandStart = wy;
        bandEnd = wy;
      } else {
        bandEnd = wy;
      }
      modifiedCount += rowModifiedCount;
    } else if (inBand) {
      pushBand(bandStart, bandEnd);
      inBand = false;
    }
  }
  if (inBand) {
    pushBand(bandStart, bandEnd);
  }
}

template <uint32_t SrcFmt, CpuLfbStaging::OverlayBlendMode Mode>
void DispatchOverlayFormatMode(bool chromakeyEnabled, bool hasRefData,
                               uint32_t srcHeight, uint32_t dstX, uint32_t dstY,
                               uint32_t srcWidth, uint32_t fbWidth,
                               uint32_t fbHeight, uint32_t pixelFormatOverride,
                               uint32_t* overlay, const uint8_t* inBytes,
                               const uint8_t* refBytes, int32_t srcStride,
                               const LfbPipelineConfig& config,
                               uint32_t& modifiedCount,
                               CpuLfbStaging::DirtyBand* outBands,
                               size_t& outBandCount) {
  if (chromakeyEnabled) {
    if (hasRefData) {
      RunWriteOverlay<SrcFmt, true, Mode, true>(
          srcHeight, dstX, dstY, srcWidth, fbWidth, fbHeight,
          pixelFormatOverride, overlay, inBytes, refBytes, srcStride, config,
          modifiedCount, outBands, outBandCount);
    } else {
      RunWriteOverlay<SrcFmt, true, Mode, false>(
          srcHeight, dstX, dstY, srcWidth, fbWidth, fbHeight,
          pixelFormatOverride, overlay, inBytes, refBytes, srcStride, config,
          modifiedCount, outBands, outBandCount);
    }
  } else {
    if (hasRefData) {
      RunWriteOverlay<SrcFmt, false, Mode, true>(
          srcHeight, dstX, dstY, srcWidth, fbWidth, fbHeight,
          pixelFormatOverride, overlay, inBytes, refBytes, srcStride, config,
          modifiedCount, outBands, outBandCount);
    } else {
      RunWriteOverlay<SrcFmt, false, Mode, false>(
          srcHeight, dstX, dstY, srcWidth, fbWidth, fbHeight,
          pixelFormatOverride, overlay, inBytes, refBytes, srcStride, config,
          modifiedCount, outBands, outBandCount);
    }
  }
}

template <uint32_t SrcFmt>
void DispatchOverlayFormat(CpuLfbStaging::OverlayBlendMode mode,
                           bool chromakeyEnabled, bool hasRefData,
                           uint32_t srcHeight, uint32_t dstX, uint32_t dstY,
                           uint32_t srcWidth, uint32_t fbWidth,
                           uint32_t fbHeight, uint32_t pixelFormatOverride,
                           uint32_t* overlay, const uint8_t* inBytes,
                           const uint8_t* refBytes, int32_t srcStride,
                           const LfbPipelineConfig& config,
                           uint32_t& modifiedCount,
                           CpuLfbStaging::DirtyBand* outBands,
                           size_t& outBandCount) {
  switch (mode) {
    case CpuLfbStaging::OverlayBlendMode::Additive:
      DispatchOverlayFormatMode<SrcFmt, CpuLfbStaging::OverlayBlendMode::Additive>(
          chromakeyEnabled, hasRefData, srcHeight, dstX, dstY, srcWidth,
          fbWidth, fbHeight, pixelFormatOverride, overlay, inBytes, refBytes,
          srcStride, config, modifiedCount, outBands, outBandCount);
      return;
    case CpuLfbStaging::OverlayBlendMode::Multiply:
      DispatchOverlayFormatMode<SrcFmt, CpuLfbStaging::OverlayBlendMode::Multiply>(
          chromakeyEnabled, hasRefData, srcHeight, dstX, dstY, srcWidth,
          fbWidth, fbHeight, pixelFormatOverride, overlay, inBytes, refBytes,
          srcStride, config, modifiedCount, outBands, outBandCount);
      return;
    case CpuLfbStaging::OverlayBlendMode::Screen:
      DispatchOverlayFormatMode<SrcFmt, CpuLfbStaging::OverlayBlendMode::Screen>(
          chromakeyEnabled, hasRefData, srcHeight, dstX, dstY, srcWidth,
          fbWidth, fbHeight, pixelFormatOverride, overlay, inBytes, refBytes,
          srcStride, config, modifiedCount, outBands, outBandCount);
      return;
    case CpuLfbStaging::OverlayBlendMode::AlphaOver:
    default:
      DispatchOverlayFormatMode<SrcFmt, CpuLfbStaging::OverlayBlendMode::AlphaOver>(
          chromakeyEnabled, hasRefData, srcHeight, dstX, dstY, srcWidth,
          fbWidth, fbHeight, pixelFormatOverride, overlay, inBytes, refBytes,
          srcStride, config, modifiedCount, outBands, outBandCount);
      return;
  }
}

template <uint32_t SrcFmt, bool ChromakeyEnabled, bool BlendEnabled,
          bool HasRefData>
void RunWriteLFBParallel(uint32_t srcHeight, uint32_t dstX, uint32_t dstY,
                         uint32_t srcWidth, uint32_t fbWidth, uint32_t fbHeight,
                         uint32_t pixelFormatOverride, uint32_t* pixels,
                         const uint8_t* inBytes, const uint8_t* refBytes,
                         int32_t srcStride, const LfbPipelineConfig& config,
                         uint32_t& modifiedCount, ThreadPool* threadPool) {
  constexpr size_t kParallelPixelThreshold = 64000u;
  constexpr size_t kMaxWriteLfbThreads = 4u;
  if (threadPool && threadPool->GetThreadCount() > 0u && srcHeight > 1u &&
      static_cast<size_t>(srcHeight) * srcWidth > kParallelPixelThreshold) {
    const size_t bands = std::min(
        kMaxWriteLfbThreads,
        std::min(threadPool->GetThreadCount() + 1u,
                 static_cast<size_t>(srcHeight)));
    struct alignas(64) BandCounter {
      uint32_t count{0u};
    };
    std::array<BandCounter, kMaxWriteLfbThreads> bandCounts{};
    threadPool->ParallelFor(
        static_cast<int>(bands),
        [srcHeight, bands, dstX, dstY, srcWidth, fbWidth, fbHeight,
         pixelFormatOverride, pixels, inBytes, refBytes, srcStride, &config,
         &bandCounts](int bandIdx) {
          const uint32_t yStart = static_cast<uint32_t>(
              (static_cast<uint64_t>(srcHeight) *
               static_cast<uint64_t>(bandIdx)) /
              bands);
          const uint32_t yEnd = static_cast<uint32_t>(
              (static_cast<uint64_t>(srcHeight) *
               static_cast<uint64_t>(bandIdx + 1)) /
              bands);
          uint32_t localModified = 0u;
          for (uint32_t y = yStart; y < yEnd; ++y) {
            uint32_t rowModifiedCount = 0u;
            LfbRowProcessor<SrcFmt, ChromakeyEnabled, BlendEnabled,
                            HasRefData>::ProcessRow(y, dstX, dstY, srcWidth,
                                                    fbWidth, fbHeight,
                                                    pixelFormatOverride, pixels,
                                                    inBytes, refBytes,
                                                    srcStride, config,
                                                    rowModifiedCount);
            localModified += rowModifiedCount;
          }
          bandCounts[static_cast<size_t>(bandIdx)].count = localModified;
        },
        bands - 1u);
    for (size_t b = 0u; b < bands; ++b) {
      modifiedCount += bandCounts[b].count;
    }
    return;
  }

  for (uint32_t y = 0u; y < srcHeight; ++y) {
    uint32_t rowModifiedCount = 0u;
    LfbRowProcessor<SrcFmt, ChromakeyEnabled, BlendEnabled,
                    HasRefData>::ProcessRow(y, dstX, dstY, srcWidth, fbWidth,
                                            fbHeight, pixelFormatOverride,
                                            pixels, inBytes, refBytes,
                                            srcStride, config,
                                            rowModifiedCount);
    modifiedCount += rowModifiedCount;
  }
}

inline uint32_t ComposeOverlayPixel(uint32_t dst, uint32_t ov,
                                    CpuLfbStaging::OverlayBlendMode mode) {
  const uint32_t ovA = (ov >> 24) & 0xFFu;
  if (ovA == 0u) return dst;

  const uint32_t dstR = (dst >> 16) & 0xFFu;
  const uint32_t dstG = (dst >> 8) & 0xFFu;
  const uint32_t dstB = dst & 0xFFu;
  const uint32_t ovR = (ov >> 16) & 0xFFu;
  const uint32_t ovG = (ov >> 8) & 0xFFu;
  const uint32_t ovB = ov & 0xFFu;

  switch (mode) {
    case CpuLfbStaging::OverlayBlendMode::Additive: {
      const uint32_t r = std::min(255u, dstR + ovR);
      const uint32_t g = std::min(255u, dstG + ovG);
      const uint32_t b = std::min(255u, dstB + ovB);
      return 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    case CpuLfbStaging::OverlayBlendMode::Multiply: {
      const uint32_t r = (dstR * ovR + 127u) / 255u;
      const uint32_t g = (dstG * ovG + 127u) / 255u;
      const uint32_t b = (dstB * ovB + 127u) / 255u;
      return 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    case CpuLfbStaging::OverlayBlendMode::Screen: {
      const uint32_t r =
          std::min(255u, ovR + dstR - (ovR * dstR + 127u) / 255u);
      const uint32_t g =
          std::min(255u, ovG + dstG - (ovG * dstG + 127u) / 255u);
      const uint32_t b =
          std::min(255u, ovB + dstB - (ovB * dstB + 127u) / 255u);
      return 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    case CpuLfbStaging::OverlayBlendMode::AlphaOver:
    default: {
      if (ovA == 255u) return ov;
      const uint32_t invA = 255u - ovA;
      const uint32_t dstA = (dst >> 24) & 0xFFu;
      const uint32_t r = (ovR * ovA + dstR * invA + 127u) / 255u;
      const uint32_t g = (ovG * ovA + dstG * invA + 127u) / 255u;
      const uint32_t b = (ovB * ovA + dstB * invA + 127u) / 255u;
      const uint32_t outA =
          std::min(255u, ovA + (dstA * invA + 127u) / 255u);
      return (outA << 24) | (r << 16) | (g << 8) | b;
    }
  }
}

}  // namespace

void CpuLfbStaging::Configure(uint32_t width, uint32_t height,
                              bool allocateEagerly) {
  m_width = width;
  m_height = height;
  m_frontIdx = 0;
  m_backIdx = 1;
  m_dirty = false;
  m_bufferDirty[0] = false;
  m_bufferDirty[1] = false;
  m_overlayDirty[0] = false;
  m_overlayDirty[1] = false;
  m_overlayBlendMode[0] = OverlayBlendMode::AlphaOver;
  m_overlayBlendMode[1] = OverlayBlendMode::AlphaOver;
  m_overlayBandCount[0] = 0;
  m_overlayBandCount[1] = 0;
  m_pendingClear[0] = {};
  m_pendingClear[1] = {};

  m_overlayBuffers[0].clear();
  m_overlayBuffers[0].shrink_to_fit();
  m_overlayBuffers[1].clear();
  m_overlayBuffers[1].shrink_to_fit();

  if (allocateEagerly) {
    EnsureAllocated();
  } else {
    // Release any stale buffers from a previous resolution; allocate lazily on
    // first LFB access so pure 3D GPU workloads incur zero CPU framebuffer RSS.
    m_buffers[0].clear();
    m_buffers[0].shrink_to_fit();
    m_buffers[1].clear();
    m_buffers[1].shrink_to_fit();
  }
}

void CpuLfbStaging::Release() {
  m_buffers[0].clear();
  m_buffers[0].shrink_to_fit();
  m_buffers[1].clear();
  m_buffers[1].shrink_to_fit();
  m_overlayBuffers[0].clear();
  m_overlayBuffers[0].shrink_to_fit();
  m_overlayBuffers[1].clear();
  m_overlayBuffers[1].shrink_to_fit();
  m_width = 0;
  m_height = 0;
  m_frontIdx = 0;
  m_backIdx = 1;
  m_dirty = false;
  m_bufferDirty[0] = false;
  m_bufferDirty[1] = false;
  m_overlayDirty[0] = false;
  m_overlayDirty[1] = false;
  m_overlayBlendMode[0] = OverlayBlendMode::AlphaOver;
  m_overlayBlendMode[1] = OverlayBlendMode::AlphaOver;
  m_overlayBandCount[0] = 0;
  m_overlayBandCount[1] = 0;
  m_pendingClear[0] = {};
  m_pendingClear[1] = {};
}

void CpuLfbStaging::ResetPendingAndDirty() {
  m_dirty = false;
  m_bufferDirty[0] = false;
  m_bufferDirty[1] = false;
  ClearOverlay(0);
  ClearOverlay(1);
  m_pendingClear[0] = {};
  m_pendingClear[1] = {};
}

bool CpuLfbStaging::EnsureOverlayAllocated() {
  if (m_width == 0 || m_height == 0) return false;
  const size_t totalPixels = static_cast<size_t>(m_width) * m_height;
  if (m_overlayBuffers[0].size() == totalPixels &&
      m_overlayBuffers[1].size() == totalPixels) {
    return true;
  }
  m_overlayBuffers[0].assign(totalPixels, 0u);
  m_overlayBuffers[1].assign(totalPixels, 0u);
  m_overlayDirty[0] = false;
  m_overlayDirty[1] = false;
  m_overlayBlendMode[0] = OverlayBlendMode::AlphaOver;
  m_overlayBlendMode[1] = OverlayBlendMode::AlphaOver;
  m_overlayBandCount[0] = 0;
  m_overlayBandCount[1] = 0;
  GLIDE_LOG(INFO, "CpuLfbStaging",
            "Lazily allocated sparse LFB overlay buffers: "
                << m_width << "x" << m_height << " ("
                << (totalPixels * sizeof(uint32_t) * 2) << " bytes).");
  return true;
}

void CpuLfbStaging::AddOverlayBand(uint32_t idx, uint32_t minY, uint32_t maxY) {
  if (minY > maxY || maxY >= m_height) return;
  auto* bands = m_overlayBands[idx];
  size_t& count = m_overlayBandCount[idx];

  // Insert and coalesce overlapping or nearby bands (gap <= 4 rows).
  constexpr uint32_t kMergeGap = 4;
  DirtyBand merged{minY, maxY};
  DirtyBand next[kMaxOverlayBands + 1];
  size_t nextCount = 0;
  bool inserted = false;

  for (size_t i = 0; i < count; ++i) {
    const DirtyBand& cur = bands[i];
    if (cur.maxY + kMergeGap + 1 < merged.minY) {
      next[nextCount++] = cur;
    } else if (merged.maxY + kMergeGap + 1 < cur.minY) {
      if (!inserted) {
        next[nextCount++] = merged;
        inserted = true;
      }
      next[nextCount++] = cur;
    } else {
      merged.minY = std::min(merged.minY, cur.minY);
      merged.maxY = std::max(merged.maxY, cur.maxY);
    }
  }
  if (!inserted) {
    next[nextCount++] = merged;
  }

  // If still above kMaxOverlayBands, merge the two adjacent bands with the
  // smallest gap so we stay within kMaxOverlayBands while minimizing wasted rows.
  while (nextCount > kMaxOverlayBands) {
    size_t bestIdx = 0;
    uint32_t bestGap = UINT32_MAX;
    for (size_t i = 0; i + 1 < nextCount; ++i) {
      const uint32_t gap = next[i + 1].minY - next[i].maxY;
      if (gap < bestGap) {
        bestGap = gap;
        bestIdx = i;
      }
    }
    next[bestIdx].maxY = next[bestIdx + 1].maxY;
    for (size_t i = bestIdx + 1; i + 1 < nextCount; ++i) {
      next[i] = next[i + 1];
    }
    --nextCount;
  }

  for (size_t i = 0; i < nextCount; ++i) {
    bands[i] = next[i];
  }
  count = nextCount;
  m_overlayDirty[idx] = (count > 0);
}

void CpuLfbStaging::ClearOverlay(uint32_t logicalBuffer) {
  const uint32_t idx = (logicalBuffer == 0) ? 0u : 1u;
  if (m_overlayDirty[idx] && !m_overlayBuffers[idx].empty() && m_width > 0) {
    for (size_t i = 0; i < m_overlayBandCount[idx]; ++i) {
      const DirtyBand& b = m_overlayBands[idx][i];
      if (b.minY <= b.maxY && b.maxY < m_height) {
        const size_t startPx = static_cast<size_t>(b.minY) * m_width;
        const size_t clearRows = static_cast<size_t>(b.maxY - b.minY + 1);
        std::memset(m_overlayBuffers[idx].data() + startPx, 0,
                    clearRows * m_width * sizeof(uint32_t));
      }
    }
  }
  m_overlayDirty[idx] = false;
  m_overlayBlendMode[idx] = OverlayBlendMode::AlphaOver;
  m_overlayBandCount[idx] = 0;
}

bool CpuLfbStaging::ResolveOverlayBlendMode(const LfbPipelineConfig& config,
                                            OverlayBlendMode& outMode) {
  if (!config.pixelPipeline) {
    outMode = OverlayBlendMode::AlphaOver;
    return true;
  }
  const uint32_t s = config.rgbSrcBlend;
  const uint32_t d = config.rgbDstBlend;
  if ((s == 4u && d == 0u) || (s == 1u && d == 5u)) {
    outMode = OverlayBlendMode::AlphaOver;
    return true;
  }
  if ((s == 4u && d == 4u) || (s == 1u && d == 4u)) {
    outMode = OverlayBlendMode::Additive;
    return true;
  }
  if ((s == 0u && d == 2u) || (s == 0u && d == 15u) || (s == 2u && d == 0u)) {
    outMode = OverlayBlendMode::Multiply;
    return true;
  }
  if ((s == 4u && d == 6u) || (s == 6u && d == 4u)) {
    outMode = OverlayBlendMode::Screen;
    return true;
  }
  return false;
}

bool CpuLfbStaging::WriteOverlayLFB(uint32_t logicalBuffer, uint32_t dstX,
                                    uint32_t dstY, uint32_t srcWidth,
                                    uint32_t srcHeight, int32_t srcStride,
                                    uint32_t srcFmt, const void* srcData,
                                    const void* refData,
                                    const LfbPipelineConfig& config,
                                    uint32_t pixelFormatOverride) {
  if (!srcData || m_width == 0 || m_height == 0) return false;
  if (!IsValidSrcFormat(srcFmt)) {
    GLIDE_LOG(WARN, "WriteLFB",
              "Invalid or undefined LFB source format: " << srcFmt);
    return false;
  }
  OverlayBlendMode mode = OverlayBlendMode::AlphaOver;
  if (!ResolveOverlayBlendMode(config, mode)) {
    return false;
  }
  if (!EnsureOverlayAllocated()) return false;

  const uint32_t idx = (logicalBuffer == 0) ? 0u : 1u;
  uint32_t* overlay = m_overlayBuffers[idx].data();
  const auto* inBytes = reinterpret_cast<const uint8_t*>(srcData);
  const auto* refBytes = reinterpret_cast<const uint8_t*>(refData);

  const bool chromakeyEnabled = config.pixelPipeline && config.chromakeyEnabled;
  const bool hasRefData = (refBytes != nullptr);

  uint32_t modifiedCount = 0;
  DirtyBand localBands[kMaxOverlayBands]{};
  size_t localBandCount = 0;

#define DISPATCH_OVERLAY_CASE(Fmt)                                             \
  case Fmt:                                                                    \
    DispatchOverlayFormat<Fmt>(mode, chromakeyEnabled, hasRefData, srcHeight,  \
                               dstX, dstY, srcWidth, m_width, m_height,        \
                               pixelFormatOverride, overlay, inBytes,          \
                               refBytes, srcStride, config, modifiedCount,     \
                               localBands, localBandCount);                    \
    break;

  switch (srcFmt) {
    DISPATCH_OVERLAY_CASE(0)
    DISPATCH_OVERLAY_CASE(1)
    DISPATCH_OVERLAY_CASE(2)
    DISPATCH_OVERLAY_CASE(4)
    DISPATCH_OVERLAY_CASE(5)
    DISPATCH_OVERLAY_CASE(12)
    DISPATCH_OVERLAY_CASE(13)
    DISPATCH_OVERLAY_CASE(14)
    DISPATCH_OVERLAY_CASE(15)
    DISPATCH_OVERLAY_CASE(0x100u)
    default:
      break;
  }
#undef DISPATCH_OVERLAY_CASE

  if (modifiedCount > 0) {
    m_overlayBlendMode[idx] = mode;
    for (size_t i = 0; i < localBandCount; ++i) {
      AddOverlayBand(idx, localBands[i].minY, localBands[i].maxY);
    }
  }
  return true;
}

const uint32_t* CpuLfbStaging::GetOverlayBandsForGpuUpload(
    uint32_t logicalBuffer, const DirtyBand*& outBands,
    size_t& outCount) const {
  const uint32_t idx = (logicalBuffer == 0) ? 0u : 1u;
  if (!m_overlayDirty[idx] || m_overlayBandCount[idx] == 0 ||
      m_overlayBuffers[idx].empty()) {
    outBands = nullptr;
    outCount = 0;
    return nullptr;
  }
  outBands = m_overlayBands[idx];
  outCount = m_overlayBandCount[idx];
  return m_overlayBuffers[idx].data();
}

bool CpuLfbStaging::EnsureAllocated() {
  if (m_width == 0 || m_height == 0) return false;
  const size_t rawSize = static_cast<size_t>(m_width) * m_height * 4;
  const size_t paddedSize = (rawSize + 63) & ~size_t(63);
  const size_t allocatedSize = paddedSize + 64;

  if (m_buffers[0].size() == allocatedSize &&
      m_buffers[1].size() == allocatedSize) {
    return true;
  }

  m_buffers[0].resize(allocatedSize);
  m_buffers[1].resize(allocatedSize);
  std::memset(m_buffers[0].data(), 0, m_buffers[0].size());
  std::memset(m_buffers[1].data(), 0, m_buffers[1].size());
  GLIDE_LOG(INFO, "CpuLfbStaging",
            "Lazily allocated CPU LFB staging double buffers: "
                << m_width << "x" << m_height << " (" << (allocatedSize * 2)
                << " bytes).");
  return true;
}

void CpuLfbStaging::ScheduleLazyClearMask(uint32_t logicalBuffer,
                                          uint32_t color, uint32_t alpha,
                                          uint32_t pixelFormatOverride,
                                          uint8_t colorWriteMask4) {
  if (m_width == 0 || m_height == 0) return;
  const uint8_t mask4 = colorWriteMask4 & 0xFu;
  if (mask4 == 0u) return;

  const uint32_t slot = SlotFor(logicalBuffer);
  auto& slotState = m_pendingClear[slot];

  // If a prior partial-mask clear is pending and this clear also uses a
  // different partial mask, materialize the earlier clear first so masked-out
  // channels retain their prior cleared bits.
  if (slotState.pending && mask4 != 0xFu &&
      slotState.colorWriteMask4 != mask4) {
    MaterializeSlot(slot);
  }

  slotState.pending = true;
  slotState.color = color;
  slotState.alpha = alpha;
  slotState.pixelFormat = pixelFormatOverride;
  slotState.colorWriteMask4 = mask4;
}

void CpuLfbStaging::MaterializeSlot(uint32_t slot) {
  if (slot >= 2 || !m_pendingClear[slot].pending) return;

  const PendingColorClear pending = m_pendingClear[slot];
  m_pendingClear[slot].pending = false;

  if (!EnsureAllocated()) return;

  uint32_t writeMask = 0;
  if (pending.colorWriteMask4 & 0x1u) writeMask |= 0x00FF0000u;  // R
  if (pending.colorWriteMask4 & 0x2u) writeMask |= 0x0000FF00u;  // G
  if (pending.colorWriteMask4 & 0x4u) writeMask |= 0x000000FFu;  // B
  if (pending.colorWriteMask4 & 0x8u) writeMask |= 0xFF000000u;  // A
  if (writeMask == 0) return;

  const uint32_t a = (pending.alpha > 0) ? pending.alpha : 255u;
  const uint32_t clearRgb =
      GrColorToCanonicalArgb(pending.color, pending.pixelFormat) & 0x00FFFFFFu;
  const uint32_t clearWord = (a << 24) | clearRgb;
  const uint32_t keepMask = ~writeMask;
  const uint32_t maskedClearWord =
      (writeMask == 0xFFFFFFFFu) ? clearWord : (clearWord & writeMask);
  auto* pixels = reinterpret_cast<uint32_t*>(m_buffers[slot].data());
  const size_t totalPixels = static_cast<size_t>(m_width) * m_height;
  GetSimdKernels().ClearColorMasked(pixels, totalPixels, maskedClearWord,
                                    keepMask);
}

void CpuLfbStaging::DiscardLazyClear(uint32_t logicalBuffer) {
  m_pendingClear[SlotFor(logicalBuffer)].pending = false;
}

void CpuLfbStaging::SwapBuffers() {
  std::swap(m_frontIdx, m_backIdx);
  std::swap(m_bufferDirty[0], m_bufferDirty[1]);
}

uint8_t* CpuLfbStaging::PrepareBufferForGpuReadback(uint32_t logicalBuffer) {
  if (!EnsureAllocated()) return nullptr;
  const uint32_t slot = SlotFor(logicalBuffer);
  m_pendingClear[slot].pending = false;
  return m_buffers[slot].data();
}

const uint8_t* CpuLfbStaging::PrepareBufferForGpuUpload(
    uint32_t logicalBuffer) {
  if (!IsAllocated()) return nullptr;
  const uint32_t slot = SlotFor(logicalBuffer);
  MaterializeSlot(slot);
  return m_buffers[slot].data();
}

void* CpuLfbStaging::GetWritePtr(uint32_t activeRenderBuffer) {
  if (!EnsureAllocated()) return nullptr;
  MaterializeSlot(m_frontIdx);
  MaterializeSlot(m_backIdx);
  m_dirty = true;
  m_bufferDirty[0] = true;
  m_bufferDirty[1] = true;
  return m_buffers[SlotFor(activeRenderBuffer)].data();
}

bool CpuLfbStaging::IsValidSrcFormat(uint32_t srcFmt) {
  switch (srcFmt) {
    case 0:   // GR_LFB_SRC_FMT_565
    case 1:   // GR_LFB_SRC_FMT_555
    case 2:   // GR_LFB_SRC_FMT_1555
    case 4:   // GR_LFB_SRC_FMT_888
    case 5:   // GR_LFB_SRC_FMT_8888
    case 12:  // GR_LFB_SRC_FMT_565_DEPTH
    case 13:  // GR_LFB_SRC_FMT_555_DEPTH
    case 14:  // GR_LFB_SRC_FMT_1555_DEPTH
    case 15:  // GR_LFB_SRC_FMT_ZA16
    case 0x100u:  // Internal lossless canonical ARGB8888 restore
      return true;
    default:
      return false;
  }
}

bool CpuLfbStaging::ShouldUseSubRectColorReadback(
    uint32_t srcX, uint32_t srcY, uint32_t srcWidth, uint32_t srcHeight,
    uint32_t fbWidth, uint32_t fbHeight, uint32_t subRectReadsSinceDraw) {
  // Only bypass the full-frame readback cache on the first small in-bounds
  // color probe after a draw/clear/swap (e.g. 4x4 lens-flare probes in NFS:
  // Porsche Unleashed). A second consecutive probe without an intervening draw
  // falls back to the full-frame cache so multi-probe sweeps stay O(1) syncs.
  constexpr uint64_t kMaxSubRectColorReadbackPixels = 65536ull;  // 256x256
  if (subRectReadsSinceDraw != 0u || srcWidth == 0u || srcHeight == 0u ||
      fbWidth == 0u || fbHeight == 0u) {
    return false;
  }
  if (static_cast<uint64_t>(srcX) + srcWidth > fbWidth ||
      static_cast<uint64_t>(srcY) + srcHeight > fbHeight) {
    return false;
  }
  const uint64_t rectPixels =
      static_cast<uint64_t>(srcWidth) * static_cast<uint64_t>(srcHeight);
  const uint64_t fbPixels =
      static_cast<uint64_t>(fbWidth) * static_cast<uint64_t>(fbHeight);
  return rectPixels <= kMaxSubRectColorReadbackPixels &&
         rectPixels * 4ull < fbPixels;
}

bool CpuLfbStaging::ReadPixelsRegion(const uint32_t* pixels, uint32_t width,
                                     uint32_t height, uint32_t srcX,
                                     uint32_t srcY, uint32_t srcWidth,
                                     uint32_t srcHeight, uint32_t dstStride,
                                     void* dstData,
                                     IGraphicsBackend::LfbReadFormat readFmt) {
  if (!pixels || !dstData) return false;
  auto* outBytes = reinterpret_cast<uint8_t*>(dstData);

  const bool is32Bit =
      IGraphicsBackend::ResolveLfbReadIs32Bit(readFmt, srcWidth, dstStride);
  GLIDE_LOG(DEBUG, "ReadLFB",
            "ReadLFB invoked: srcX="
                << srcX << ", srcY=" << srcY << ", srcWidth=" << srcWidth
                << ", srcHeight=" << srcHeight << ", dstStride=" << dstStride
                << ", is32Bit=" << is32Bit);

  // VULN-04: Prevent out-of-bounds row writes if dstStride is too small
  const size_t requiredStride = is32Bit ? (srcWidth * 4) : (srcWidth * 2);
  if (dstStride < requiredStride) {
    GLIDE_LOG(WARN, "Backend",
              "ReadLFB: dstStride ("
                  << dstStride << ") is smaller than required stride ("
                  << requiredStride << ") for width " << srcWidth
                  << ". Rejecting read to prevent buffer overflow.");
    return false;
  }

  for (uint32_t y = 0; y < srcHeight; ++y) {
    uint32_t readY = srcY + y;
    if (readY >= height) break;

    if (is32Bit) {
      auto* destRow32 = reinterpret_cast<uint32_t*>(outBytes + y * dstStride);
      uint32_t safeWidth =
          (srcX >= width) ? 0 : std::min(srcWidth, width - srcX);
      if (safeWidth > 0) {
        std::memcpy(destRow32, &pixels[readY * width + srcX],
                    safeWidth * sizeof(uint32_t));
      }
    } else {
      auto* destRow16 = reinterpret_cast<uint16_t*>(outBytes + y * dstStride);
      const uint32_t safeWidth =
          (srcX >= width) ? 0u : std::min(srcWidth, width - srcX);
      if (safeWidth > 0u) {
        GetSimdKernels().ConvertBgra32ToRgb565(
            &pixels[static_cast<size_t>(readY) * width + srcX], destRow16,
            safeWidth);
      }
    }
  }
  return true;
}

uint32_t CpuLfbStaging::WritePixelsRegion(
    uint32_t* pixels, uint32_t width, uint32_t height, uint32_t dstX,
    uint32_t dstY, uint32_t srcWidth, uint32_t srcHeight, int32_t srcStride,
    uint32_t srcFmt, const void* srcData, const void* refData,
    const LfbPipelineConfig& config, uint32_t pixelFormatOverride,
    ThreadPool* threadPool) {
  uint32_t modifiedCount = 0;
  const auto* inBytes = reinterpret_cast<const uint8_t*>(srcData);
  const auto* refBytes = reinterpret_cast<const uint8_t*>(refData);

  const bool chromakeyEnabled = config.pixelPipeline && config.chromakeyEnabled;
  const bool blendEnabled = config.pixelPipeline;
  const bool hasRefData = (refBytes != nullptr);

#define DISPATCH_CASE(Fmt)                                                 \
  case Fmt:                                                                \
    if (chromakeyEnabled) {                                                \
      if (blendEnabled) {                                                  \
        if (hasRefData) {                                                  \
          RunWriteLFBParallel<Fmt, true, true, true>(                      \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        } else {                                                           \
          RunWriteLFBParallel<Fmt, true, true, false>(                     \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        }                                                                  \
      } else {                                                             \
        if (hasRefData) {                                                  \
          RunWriteLFBParallel<Fmt, true, false, true>(                     \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        } else {                                                           \
          RunWriteLFBParallel<Fmt, true, false, false>(                    \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        }                                                                  \
      }                                                                    \
    } else {                                                               \
      if (blendEnabled) {                                                  \
        if (hasRefData) {                                                  \
          RunWriteLFBParallel<Fmt, false, true, true>(                     \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        } else {                                                           \
          RunWriteLFBParallel<Fmt, false, true, false>(                    \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        }                                                                  \
      } else {                                                             \
        if (hasRefData) {                                                  \
          RunWriteLFBParallel<Fmt, false, false, true>(                    \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        } else {                                                           \
          RunWriteLFBParallel<Fmt, false, false, false>(                   \
              srcHeight, dstX, dstY, srcWidth, width, height,              \
              pixelFormatOverride, pixels, inBytes, refBytes, srcStride,   \
              config, modifiedCount, threadPool);                          \
        }                                                                  \
      }                                                                    \
    }                                                                      \
    break;

  switch (srcFmt) {
    DISPATCH_CASE(0)
    DISPATCH_CASE(1)
    DISPATCH_CASE(2)
    DISPATCH_CASE(4)
    DISPATCH_CASE(5)
    DISPATCH_CASE(12)
    DISPATCH_CASE(13)
    DISPATCH_CASE(14)
    DISPATCH_CASE(15)
    DISPATCH_CASE(0x100u)
    default:
      break;
  }
#undef DISPATCH_CASE

  return modifiedCount;
}

bool CpuLfbStaging::WriteLFB(uint32_t logicalBuffer, uint32_t dstX,
                             uint32_t dstY, uint32_t srcWidth,
                             uint32_t srcHeight, int32_t srcStride,
                             uint32_t srcFmt, const void* srcData,
                             const void* refData,
                             const LfbPipelineConfig& config,
                             uint32_t pixelFormatOverride) {
  if (!srcData || m_width == 0 || m_height == 0) return false;
  if (!IsValidSrcFormat(srcFmt)) {
    GLIDE_LOG(WARN, "WriteLFB",
              "Invalid or undefined LFB source format: " << srcFmt);
    return false;
  }

  if (!EnsureAllocated()) return false;

  GLIDE_LOG(DEBUG, "WriteLFB",
            "WriteLFB invoked: buffer=" << logicalBuffer << ", dst=(" << dstX
                                        << "," << dstY << "), size=" << srcWidth
                                        << "x" << srcHeight << ", stride="
                                        << srcStride << ", fmt=" << srcFmt);

  const uint32_t targetSlot = SlotFor(logicalBuffer);
  MaterializeSlot(targetSlot);

  auto* pixels = reinterpret_cast<uint32_t*>(m_buffers[targetSlot].data());
  const uint32_t modifiedCount = WritePixelsRegion(
      pixels, m_width, m_height, dstX, dstY, srcWidth, srcHeight, srcStride,
      srcFmt, srcData, refData, config, pixelFormatOverride);

  if (modifiedCount > 0) {
    m_dirty = true;
    m_bufferDirty[logicalBuffer == 0 ? 0 : 1] = true;
  }
  GLIDE_LOG(DEBUG, "WriteLFB",
            "WriteLFB finished: wrotePixel="
                << (modifiedCount > 0 ? "Yes" : "No")
                << ", modifiedPixels=" << modifiedCount
                << ", m_lfbDirty=" << (m_dirty ? "Yes" : "No"));
  return true;
}

bool CpuLfbStaging::ReadRegionWithOverlay(
    uint32_t logicalBuffer, uint32_t srcX, uint32_t srcY, uint32_t srcWidth,
    uint32_t srcHeight, uint32_t dstStride, void* dstData,
    IGraphicsBackend::LfbReadFormat readFmt) {
  if (!dstData || m_width == 0 || m_height == 0) return false;
  if (!EnsureAllocated()) return false;
  const uint32_t readSlot = SlotFor(logicalBuffer);
  MaterializeSlot(readSlot);
  const auto* pixels =
      reinterpret_cast<const uint32_t*>(m_buffers[readSlot].data());
  return ReadRegionFromExternalWithOverlay(logicalBuffer, pixels, srcX, srcY,
                                           srcWidth, srcHeight, dstStride,
                                           dstData, readFmt);
}

bool CpuLfbStaging::ReadRegionFromExternalWithOverlay(
    uint32_t logicalBuffer, const uint32_t* externalBasePixels, uint32_t srcX,
    uint32_t srcY, uint32_t srcWidth, uint32_t srcHeight, uint32_t dstStride,
    void* dstData, IGraphicsBackend::LfbReadFormat readFmt) const {
  if (!externalBasePixels || !dstData || m_width == 0 || m_height == 0) {
    return false;
  }
  const uint32_t idx = (logicalBuffer == 0u) ? 0u : 1u;
  if (!m_overlayDirty[idx] || m_overlayBandCount[idx] == 0u ||
      m_overlayBuffers[idx].empty() || srcHeight == 0u || srcY >= m_height) {
    return ReadPixelsRegion(externalBasePixels, m_width, m_height, srcX, srcY,
                            srcWidth, srcHeight, dstStride, dstData, readFmt);
  }

  const uint32_t clampedRows = std::min(srcHeight, m_height - srcY);
  const uint32_t clampedEndY = srcY + clampedRows - 1u;
  const DirtyBand* bands = m_overlayBands[idx];
  const size_t bandCount = m_overlayBandCount[idx];

  bool overlapsBand = false;
  for (size_t bi = 0; bi < bandCount; ++bi) {
    if (bands[bi].maxY >= srcY && bands[bi].minY <= clampedEndY) {
      overlapsBand = true;
      break;
    }
  }
  if (!overlapsBand) {
    return ReadPixelsRegion(externalBasePixels, m_width, m_height, srcX, srcY,
                            srcWidth, srcHeight, dstStride, dstData, readFmt);
  }

  const bool is32Bit =
      IGraphicsBackend::ResolveLfbReadIs32Bit(readFmt, srcWidth, dstStride);
  const size_t requiredStride =
      is32Bit ? (static_cast<size_t>(srcWidth) * 4u)
              : (static_cast<size_t>(srcWidth) * 2u);
  if (dstStride < requiredStride) {
    GLIDE_LOG(WARN, "Backend",
              "ReadLFB: dstStride ("
                  << dstStride << ") is smaller than required stride ("
                  << requiredStride << ") for width " << srcWidth
                  << ". Rejecting read to prevent buffer overflow.");
    return false;
  }

  const uint32_t safeWidth =
      (srcX >= m_width) ? 0u : std::min(srcWidth, m_width - srcX);
  if (safeWidth == 0u) {
    return true;
  }

  auto* outBytes = reinterpret_cast<uint8_t*>(dstData);
  const uint32_t* overlayBase = m_overlayBuffers[idx].data();
  const OverlayBlendMode blendMode = m_overlayBlendMode[idx];
  std::vector<uint32_t> rowScratch(safeWidth);

  for (uint32_t y = 0; y < clampedRows; ++y) {
    const uint32_t readY = srcY + y;
    bool rowInBand = false;
    for (size_t bi = 0; bi < bandCount; ++bi) {
      if (readY >= bands[bi].minY && readY <= bands[bi].maxY) {
        rowInBand = true;
        break;
      }
    }

    const size_t rowOffset = static_cast<size_t>(readY) * m_width + srcX;
    const uint32_t* srcRow = externalBasePixels + rowOffset;
    if (rowInBand) {
      const uint32_t* ovRow = overlayBase + rowOffset;
      for (uint32_t x = 0; x < safeWidth; ++x) {
        rowScratch[x] = ComposeOverlayPixel(srcRow[x], ovRow[x], blendMode);
      }
      srcRow = rowScratch.data();
    }

    if (is32Bit) {
      auto* destRow32 =
          reinterpret_cast<uint32_t*>(outBytes + static_cast<size_t>(y) * dstStride);
      std::memcpy(destRow32, srcRow,
                  static_cast<size_t>(safeWidth) * sizeof(uint32_t));
    } else {
      auto* destRow16 =
          reinterpret_cast<uint16_t*>(outBytes + static_cast<size_t>(y) * dstStride);
      GetSimdKernels().ConvertBgra32ToRgb565(srcRow, destRow16, safeWidth);
    }
  }
  return true;
}

}  // namespace GlideWrapper
