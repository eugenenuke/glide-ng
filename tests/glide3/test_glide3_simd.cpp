// Auto-modularized Glide 3.x Catch2 test suite unit.
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <type_traits>
#include <vector>

#include <SDL2/SDL.h>

#include "backends/GlideStateTracker.h"
#include "core/BackendManager.h"
#include "core/GlideEntryCommon.h"
#include "core/HudOverlay.h"
#include "core/IniConfigLoader.h"
#include "core/Logger.h"
#include "core/NativeSurfaceHost.h"
#include "core/SimdDispatch.h"
#include "core/SimdKernels.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"
#include "core/VertexLayout.h"
#include "core/WrapperConfig.h"
#include "software/SoftwareBackend.h"
#include "common/test_helpers.h"

#ifdef __linux__
#include <GLES3/gl32.h>
#endif
#include <glide.h>

namespace {
struct StandardVert {
  float x, y;     // 0, 4
  float z;        // 8
  float r, g, b;  // 12, 16, 20
  float ooz;      // 24
  float a;        // 28
  float oow;      // 32
  float s, t;     // 36, 40
  float w;        // 44
};

[[maybe_unused]] inline void* OpenGlide3Handle() {
  return GlideTestHelpers::OpenGlideSelfHandle();
}
[[maybe_unused]] inline void* OpenGlide3DsoHandle() {
  return GlideTestHelpers::OpenGlideLibrary("libglide3x.so");
}
[[maybe_unused]] inline void* OpenGlide2DsoHandle() {
  return GlideTestHelpers::OpenGlideLibrary("libglide2x.so");
}
}  // namespace

TEST_CASE("SIMD: Bit-Exact Kernels, Vectorized Fog/Stipple/Stencil & Multi-ISA Parity", "[SIMD][Parity]") {
  SECTION("Shared CPU & post-process kernel bit-exactness") {
  using namespace GlideWrapper;
  const SwSimdLevel hostMax = DetectHostMaxSimdLevel();
  const auto& scalar = GetSimdKernelsForLevel(SwSimdLevel::Scalar);

  std::vector<SwSimdLevel> targets;
  if (hostMax >= SwSimdLevel::Avx2) {
    targets.push_back(SwSimdLevel::Avx2);
  }
  if (hostMax >= SwSimdLevel::Avx512) {
    targets.push_back(SwSimdLevel::Avx512);
  }
  REQUIRE(!targets.empty());

  // 1. Exhaustive 65536-value 16-bit -> BGRA32 conversions + odd tail counts
  std::vector<uint16_t> all16(65536 + 19);
  for (size_t i = 0; i < all16.size(); ++i) {
    all16[i] = static_cast<uint16_t>(i & 0xFFFFu);
  }
  const size_t oddCounts[] = {0, 1, 3, 7, 8, 15, 16, 17, 31, 32, 33, 65,
                              all16.size()};

  // 2. BGRA32 -> RGB565 inputs covering all 256 byte values on R, G, B, A
  std::vector<uint32_t> bgraIn(4096 + 23);
  for (size_t i = 0; i < bgraIn.size(); ++i) {
    const uint32_t a = static_cast<uint32_t>((i * 37u + 11u) & 0xFFu);
    const uint32_t r = static_cast<uint32_t>((i * 13u + 3u) & 0xFFu);
    const uint32_t g = static_cast<uint32_t>((i * 29u + 7u) & 0xFFu);
    const uint32_t b = static_cast<uint32_t>((i * 53u + 19u) & 0xFFu);
    bgraIn[i] = (a << 24) | (r << 16) | (g << 8) | b;
  }
  // Guarantee every 0..255 value appears in R, G, and B explicitly
  for (uint32_t v = 0; v < 256u; ++v) {
    bgraIn[v] = (v << 24) | (v << 16) | (v << 8) | v;
  }

  // 3. Palette & Gamma LUTs
  uint32_t palette[256];
  uint8_t lutR[256], lutG[256], lutB[256];
  for (uint32_t i = 0; i < 256u; ++i) {
    palette[i] = ((255u - i) << 24) | (((i * 73u) & 0xFFu) << 16) |
                 (((i * 151u) & 0xFFu) << 8) | ((i * 29u + 5u) & 0xFFu);
    lutR[i] = static_cast<uint8_t>((i * 197u + 13u) & 0xFFu);
    lutG[i] = static_cast<uint8_t>((255u - i) ^ 0x5Au);
    lutB[i] = static_cast<uint8_t>(((i * i) >> 8) & 0xFFu);
  }
  std::vector<uint8_t> p8In(512 + 29);
  for (size_t i = 0; i < p8In.size(); ++i) {
    p8In[i] = static_cast<uint8_t>((i * 41u + 7u) & 0xFFu);
  }

  // Verify 16-bit scalar expansion uses authentic 3dfx MSB-to-LSB bit
  // replication across all 65,536 values before comparing AVX2/AVX-512 against
  // scalar (e.g., Screamer 2 RGB_565 chromakeys 0x0618 -> 0x00C3C6).
  {
    std::vector<uint32_t> full565(65536);
    std::vector<uint32_t> full1555NoAlpha(65536);
    std::vector<uint32_t> full1555Alpha(65536);
    scalar.ConvertRgb565ToBgra32(all16.data(), full565.data(), 65536);
    scalar.ConvertArgb1555ToBgra32(all16.data(), full1555NoAlpha.data(), 65536,
                                   false);
    scalar.ConvertArgb1555ToBgra32(all16.data(), full1555Alpha.data(), 65536,
                                   true);
    for (uint32_t px = 0; px < 65536u; ++px) {
      const uint32_t r5 = (px >> 11) & 0x1Fu;
      const uint32_t g6 = (px >> 5) & 0x3Fu;
      const uint32_t b5 = px & 0x1Fu;
      const uint32_t exp565 = 0xFF000000u |
                              (((r5 << 3) | (r5 >> 2)) << 16) |
                              (((g6 << 2) | (g6 >> 4)) << 8) |
                              ((b5 << 3) | (b5 >> 2));
      REQUIRE(full565[px] == exp565);

      const uint32_t ar5 = (px >> 10) & 0x1Fu;
      const uint32_t ag5 = (px >> 5) & 0x1Fu;
      const uint32_t expRgb = (((ar5 << 3) | (ar5 >> 2)) << 16) |
                              (((ag5 << 3) | (ag5 >> 2)) << 8) |
                              ((b5 << 3) | (b5 >> 2));
      REQUIRE(full1555NoAlpha[px] == (0xFF000000u | expRgb));
      const uint32_t a8 = (px & 0x8000u) ? 0xFF000000u : 0u;
      REQUIRE(full1555Alpha[px] == (a8 | expRgb));
    }
    REQUIRE(full565[0x0618u] == 0xFF00C3C6u);
    REQUIRE(full565[0x0208u] == 0xFF004142u);
    REQUIRE(full565[0x0390u] == 0xFF007184u);
    REQUIRE(full565[0x067Au] == 0xFF00CFD6u);
  }

  for (SwSimdLevel lvl : targets) {
    const auto& simd = GetSimdKernelsForLevel(lvl);

    // 16-bit unpack kernels
    for (size_t cnt : oddCounts) {
      std::vector<uint32_t> ref(cnt, 0xDEADBEEFu);
      std::vector<uint32_t> got(cnt, 0xCAFEBABEu);

      scalar.ConvertRgb565ToBgra32(all16.data(), ref.data(), cnt);
      simd.ConvertRgb565ToBgra32(all16.data(), got.data(), cnt);
      REQUIRE(got == ref);

      scalar.ConvertArgb1555ToBgra32(all16.data(), ref.data(), cnt, false);
      simd.ConvertArgb1555ToBgra32(all16.data(), got.data(), cnt, false);
      REQUIRE(got == ref);

      scalar.ConvertArgb1555ToBgra32(all16.data(), ref.data(), cnt, true);
      simd.ConvertArgb1555ToBgra32(all16.data(), got.data(), cnt, true);
      REQUIRE(got == ref);

      scalar.ConvertArgb4444ToBgra32(all16.data(), ref.data(), cnt);
      simd.ConvertArgb4444ToBgra32(all16.data(), got.data(), cnt);
      REQUIRE(got == ref);
    }

    // BGRA32 -> RGB565
    for (size_t cnt :
         {size_t(0), size_t(1), size_t(7), size_t(8), size_t(15), size_t(16),
          size_t(17), size_t(33), bgraIn.size()}) {
      std::vector<uint16_t> ref(cnt, 0xBEEFu);
      std::vector<uint16_t> got(cnt, 0xCAFEu);
      scalar.ConvertBgra32ToRgb565(bgraIn.data(), ref.data(), cnt);
      simd.ConvertBgra32ToRgb565(bgraIn.data(), got.data(), cnt);
      REQUIRE(got == ref);
    }

    // ResolveSsaa2x2Row
    for (uint32_t w : {0u, 1u, 3u, 4u, 7u, 8u, 9u, 15u, 16u, 19u, 64u, 131u}) {
      std::vector<uint32_t> row0(2u * w + 4u);
      std::vector<uint32_t> row1(2u * w + 4u);
      for (size_t i = 0; i < row0.size(); ++i) {
        row0[i] = bgraIn[i % bgraIn.size()];
        row1[i] = bgraIn[(i * 3u + 17u) % bgraIn.size()];
      }
      std::vector<uint32_t> ref(w, 0u);
      std::vector<uint32_t> got(w, 0u);
      scalar.ResolveSsaa2x2Row(row0.data(), row1.data(), ref.data(), w);
      simd.ResolveSsaa2x2Row(row0.data(), row1.data(), got.data(), w);
      REQUIRE(got == ref);
    }

    // ApplyGammaLut
    for (size_t cnt :
         {size_t(0), size_t(1), size_t(7), size_t(8), size_t(15), size_t(16),
          size_t(33), size_t(513)}) {
      std::vector<uint32_t> ref(bgraIn.begin(), bgraIn.begin() + cnt);
      std::vector<uint32_t> got(bgraIn.begin(), bgraIn.begin() + cnt);
      scalar.ApplyGammaLut(ref.data(), cnt, lutR, lutG, lutB);
      simd.ApplyGammaLut(got.data(), cnt, lutR, lutG, lutB);
      REQUIRE(got == ref);
    }

    // DecodeP8ToBgra32 & SwapRB32 (out-of-place & in-place)
    for (size_t cnt :
         {size_t(0), size_t(1), size_t(7), size_t(8), size_t(15), size_t(16),
          size_t(37), p8In.size()}) {
      std::vector<uint32_t> ref(cnt, 0u);
      std::vector<uint32_t> got(cnt, 0u);
      scalar.DecodeP8ToBgra32(p8In.data(), palette, ref.data(), cnt);
      simd.DecodeP8ToBgra32(p8In.data(), palette, got.data(), cnt);
      REQUIRE(got == ref);

      std::vector<uint32_t> swRef(cnt, 0u);
      std::vector<uint32_t> swGot(cnt, 0u);
      scalar.SwapRB32(ref.data(), swRef.data(), cnt);
      simd.SwapRB32(ref.data(), swGot.data(), cnt);
      REQUIRE(swGot == swRef);

      std::vector<uint32_t> inPlace = ref;
      simd.SwapRB32(inPlace.data(), inPlace.data(), cnt);
      REQUIRE(inPlace == swRef);
    }

    // HashBytes64 multi-ISA bit-exactness and single-bit flip sensitivity
    std::vector<uint8_t> hashBuf(16384u);
    for (size_t i = 0; i < hashBuf.size(); ++i) {
      hashBuf[i] = static_cast<uint8_t>((i * 37u + 13u) & 0xFFu);
    }
    for (size_t len : {size_t(0), size_t(1), size_t(7), size_t(13), size_t(64),
                       size_t(127), size_t(128), size_t(129), size_t(255),
                       size_t(256), size_t(333), size_t(4096), size_t(16384)}) {
      const uint64_t seed = 0x123456789ABCDEF0ULL;
      const uint64_t hRef = scalar.HashBytes64(seed, hashBuf.data(), len);
      const uint64_t hSimd = simd.HashBytes64(seed, hashBuf.data(), len);
      REQUIRE(hSimd == hRef);
      REQUIRE(simd.HashBytes64(seed, hashBuf.data(), len) == hSimd);
    }
    const uint64_t hBase = simd.HashBytes64(0x42ULL, hashBuf.data(), 256u);
    for (size_t flipByte : {size_t(0), size_t(4), size_t(128), size_t(132),
                            size_t(251), size_t(255)}) {
      hashBuf[flipByte] ^= 0x01u;
      REQUIRE(simd.HashBytes64(0x42ULL, hashBuf.data(), 256u) != hBase);
      hashBuf[flipByte] ^= 0x01u;
    }

    // ClearColorMasked & ClearColorTBufferRow
    for (uint32_t x0 : {0u, 1u, 3u, 8u}) {
      for (uint32_t len : {0u, 1u, 7u, 8u, 15u, 16u, 35u}) {
        const uint32_t x1 = x0 + len;
        for (uint32_t parity = 0u; parity <= 3u; ++parity) {
          for (uint32_t keepMask : {0u, 0xFF00FF00u}) {
            const uint32_t clearWord = 0xAB123456u;
            const uint32_t maskedClear = clearWord & ~keepMask;
            std::vector<uint32_t> ref(bgraIn.begin(),
                                      bgraIn.begin() + x1 + 8u);
            std::vector<uint32_t> got = ref;
            scalar.ClearColorTBufferRow(ref.data(), x0, x1, clearWord, keepMask,
                                        maskedClear, parity);
            simd.ClearColorTBufferRow(got.data(), x0, x1, clearWord, keepMask,
                                      maskedClear, parity);
            REQUIRE(got == ref);
          }
        }
      }
    }

    // ClearDepthTBufferRow
    for (uint32_t x0 : {0u, 1u, 5u}) {
      for (uint32_t len : {0u, 1u, 7u, 8u, 15u, 16u, 37u}) {
        const uint32_t x1 = x0 + len;
        for (uint32_t parity = 0u; parity <= 3u; ++parity) {
          std::vector<float> ref(x1 + 8u);
          for (size_t i = 0; i < ref.size(); ++i) {
            ref[i] = static_cast<float>(i) * 0.01f;
          }
          std::vector<float> got = ref;
          scalar.ClearDepthTBufferRow(ref.data(), x0, x1, 0.75f, parity);
          simd.ClearDepthTBufferRow(got.data(), x0, x1, 0.75f, parity);
          REQUIRE(got == ref);
        }
      }
    }

    // ClearStencilMasked & ClearStencilTBufferRow
    for (uint32_t x0 : {0u, 1u, 3u, 17u}) {
      for (uint32_t len : {0u, 1u, 15u, 31u, 32u, 63u, 64u, 99u}) {
        const uint32_t x1 = x0 + len;
        for (uint32_t parity = 0u; parity <= 3u; ++parity) {
          for (uint8_t keepMask : {uint8_t(0u), uint8_t(0xA5u)}) {
            const uint8_t clearVal = 0x3Cu;
            const uint8_t maskedClear =
                static_cast<uint8_t>(clearVal & ~keepMask);
            std::vector<uint8_t> ref(p8In.begin(), p8In.begin() + x1 + 8u);
            std::vector<uint8_t> got = ref;
            scalar.ClearStencilTBufferRow(ref.data(), x0, x1, clearVal,
                                          maskedClear, keepMask, parity);
            simd.ClearStencilTBufferRow(got.data(), x0, x1, clearVal,
                                        maskedClear, keepMask, parity);
            REQUIRE(got == ref);
          }
        }
      }
    }

    // FindDirtySpan16 & FindDirtySpan32 constant-sentinel scanner parity
    constexpr uint16_t kSent16 = 0xF81Eu;
    constexpr uint32_t kSent32 = 0x01F800F7u;
    for (uint32_t len : {0u, 1u, 7u, 15u, 16u, 17u, 31u, 32u, 33u, 63u, 64u,
                         65u, 127u, 128u, 129u, 640u, 800u}) {
      std::vector<uint16_t> r16(len, kSent16);
      std::vector<uint32_t> r32(len, kSent32);
      auto check16 = [&]() {
        uint32_t sMin = 0u, sMax = 0u, vMin = 0u, vMax = 0u;
        const bool sDirty =
            scalar.FindDirtySpan16(r16.data(), len, kSent16, sMin, sMax);
        const bool vDirty =
            simd.FindDirtySpan16(r16.data(), len, kSent16, vMin, vMax);
        REQUIRE(vDirty == sDirty);
        if (sDirty) {
          REQUIRE(vMin == sMin);
          REQUIRE(vMax == sMax);
        }
      };
      auto check32 = [&]() {
        uint32_t sMin = 0u, sMax = 0u, vMin = 0u, vMax = 0u;
        const bool sDirty =
            scalar.FindDirtySpan32(r32.data(), len, kSent32, sMin, sMax);
        const bool vDirty =
            simd.FindDirtySpan32(r32.data(), len, kSent32, vMin, vMax);
        REQUIRE(vDirty == sDirty);
        if (sDirty) {
          REQUIRE(vMin == sMin);
          REQUIRE(vMax == sMax);
        }
      };

      // All-clean row
      check16();
      check32();

      if (len > 0u) {
        // Single dirty pixel at start, mid, and end
        for (uint32_t px : {0u, len / 2u, len - 1u}) {
          std::fill(r16.begin(), r16.end(), kSent16);
          std::fill(r32.begin(), r32.end(), kSent32);
          r16[px] = 0x1234u;
          r32[px] = 0xAABBCCDDu;
          check16();
          check32();
        }
        // Dual disjoint dirty islands across SIMD lanes
        if (len >= 5u) {
          std::fill(r16.begin(), r16.end(), kSent16);
          std::fill(r32.begin(), r32.end(), kSent32);
          r16[1u] = 0x0001u;
          r16[len - 2u] = 0xFFFFu;
          r32[1u] = 0x00000001u;
          r32[len - 2u] = 0xFFFFFFFFu;
          check16();
          check32();
        }
        // All-dirty row
        std::fill(r16.begin(), r16.end(), uint16_t(0x07E0u));
        std::fill(r32.begin(), r32.end(), uint32_t(0xFF112233u));
        check16();
        check32();
      }
    }

    // ConvertDepthToAux16Float32 (Z and W modes + boundaries)
    for (uint32_t len : {0u, 1u, 7u, 8u, 9u, 15u, 16u, 17u, 63u, 640u}) {
      std::vector<float> src(len);
      for (uint32_t idx = 0u; idx < len; ++idx) {
        if (idx % 13u == 0u) {
          src[idx] = -0.25f;
        } else if (idx % 13u == 1u) {
          src[idx] = 0.0f;
        } else if (idx % 13u == 2u) {
          src[idx] = 1.0f;
        } else if (idx % 13u == 3u) {
          src[idx] = 1.25f;
        } else if (idx % 13u == 4u) {
          src[idx] = std::numeric_limits<float>::quiet_NaN();
        } else {
          src[idx] = static_cast<float>((idx * 7919u) % 65536u) / 65535.0f;
        }
      }
      for (uint32_t depthMode : {1u, 2u}) {
        std::vector<uint16_t> ref(len, 0xA5A5u);
        std::vector<uint16_t> got(len, 0xA5A5u);
        scalar.ConvertDepthToAux16Float32(src.data(), ref.data(), len,
                                          depthMode, 1.0f, 65528.0f);
        simd.ConvertDepthToAux16Float32(src.data(), got.data(), len,
                                        depthMode, 1.0f, 65528.0f);
        REQUIRE(got == ref);
      }
    }

    // RasterizeAuxDepthSpanZ across all 8 compareOps, unaligned lengths, +/- slopes
    for (uint32_t compareOp = 0u; compareOp <= 7u; ++compareOp) {
      for (uint32_t xStart : {0u, 3u, 15u}) {
        for (uint32_t len : {0u, 1u, 7u, 8u, 9u, 15u, 16u, 17u, 63u, 640u}) {
          for (float dzDx : {-312.5f, 0.0f, 127.375f, 4096.25f}) {
            const uint32_t bufSize = xStart + len + 16u;
            std::vector<uint16_t> ref(bufSize);
            for (uint32_t k = 0u; k < bufSize; ++k) {
              ref[k] = static_cast<uint16_t>((k * 4099u + 137u) & 0xFFFFu);
            }
            if (len > 4u) {
              // Ensure exact equality triggers for EQUAL / NOTEQUAL / LEQUAL / GEQUAL.
              ref[xStart + 2u] = 32768u;
            }
            std::vector<uint16_t> got = ref;
            const float zStart = (dzDx < 0.0f) ? 65000.0f : 32768.0f - 512.0f;
            scalar.RasterizeAuxDepthSpanZ(ref.data(), xStart, xStart + len,
                                          zStart, dzDx, compareOp);
            simd.RasterizeAuxDepthSpanZ(got.data(), xStart, xStart + len,
                                        zStart, dzDx, compareOp);
            REQUIRE(got == ref);
          }
        }
      }
    }
  }
  }

  SECTION("Vectorized table fog, stipple & stencil parity") {
  using namespace GlideWrapper;
  const SwSimdLevel hostMax = DetectHostMaxSimdLevel();
  std::vector<SwSimdLevel> targets;
  if (hostMax >= SwSimdLevel::Avx2) targets.push_back(SwSimdLevel::Avx2);
  if (hostMax >= SwSimdLevel::Avx512) targets.push_back(SwSimdLevel::Avx512);
  REQUIRE(!targets.empty());

  auto makeVert = [](float x, float y, float z, float oow, float r, float g,
                     float b, float a) {
    ModernVertex v{};
    v.pos[0] = x;
    v.pos[1] = y;
    v.pos[2] = z;
    v.pos[3] = oow;
    v.color[0] = r;
    v.color[1] = g;
    v.color[2] = b;
    v.color[3] = a;
    return v;
  };

  auto renderScenario = [&](SwSimdLevel lvl, uint32_t W, uint32_t H,
                            std::vector<uint32_t>& outColor,
                            std::vector<uint8_t>& outStencil, int mode) {
    WrapperConfig cfg{};
    cfg.backend = "software";
    cfg.forceNoWindow = true;
    cfg.swSimdLevel = lvl;
    cfg.swUseSimd = (lvl != SwSimdLevel::Scalar);
    SoftwareBackend be;
    REQUIRE(be.Initialize(cfg));
    REQUIRE(be.AttachWindow(nullptr, W, H, /*windowed=*/true));
    be.SetDitherMode(0);
    be.SetColorMaskExt(true, true, true, true);
    be.SetCombinerMode(1, 0, 0, 0, false, 1, 0, 0, 0, false);  // ITERATED
    be.SetBlendState(4, 0, 4, 0);

    if (mode == 0) {
      // Table Fog sweeping across ALL 64 W-table intervals (including steep
      // jumps, near-clamp w < 1, far-clamp w > 52428, and ADD2/MULT2).
      uint8_t fogTbl[64];
      for (int i = 0; i < 64; ++i) {
        // Non-monotonic + steep steps to catch ANY off-by-1 index error!
        fogTbl[i] = static_cast<uint8_t>(((i * 37 + (i & 1 ? 120 : 10)) & 0xFF));
      }
      be.SetFogTable(fogTbl);
      be.SetFogColor(0x004090E0u);
      be.SetDepthState(0, 7, false, 0);
      be.ClearBufferExt(0x00102030u, 255u, 1.0f, 0u, 0x3u);

      // Strip 1: Standard W-table fog (GR_FOG_WITH_TABLE_ON_W = 0x2) sweeping
      // oow across 1.2 -> 1e-6.
      be.SetFogMode(2u);
      for (int band = 0; band < 16; ++band) {
        const float y0 = static_cast<float>(band * 3);
        const float y1 = static_cast<float>((band + 1) * 3);
        const float oowL = 1.2f / static_cast<float>(1u << band);
        const float oowR =
            std::max(1e-6f, 0.45f / static_cast<float>(1u << band));
        ModernVertex v0 = makeVert(0.0f, y0, 0.5f, oowL, 0.9f, 0.2f, 0.1f, 1.0f);
        ModernVertex v1 =
            makeVert(static_cast<float>(W), y0, 0.5f, oowR, 0.1f, 0.9f, 0.3f, 1.0f);
        ModernVertex v2 =
            makeVert(static_cast<float>(W), y1, 0.5f, oowR, 0.2f, 0.3f, 0.9f, 1.0f);
        ModernVertex v3 = makeVert(0.0f, y1, 0.5f, oowL, 0.8f, 0.7f, 0.2f, 1.0f);
        be.DrawTriangle(v0, v1, v2);
        be.DrawTriangle(v0, v2, v3);
      }

      // Strip 2: Multi-pass GR_FOG_ADD2 (0x202) + GR_FOG_MULT2 (0x102)
      be.SetFogMode(0x202u);
      be.SetBlendState(4, 0, 4, 0);
      {
        ModernVertex v0 = makeVert(0.0f, 48.0f, 0.5f, 0.8f, 0.8f, 0.5f, 0.3f, 1.0f);
        ModernVertex v1 =
            makeVert(static_cast<float>(W), 48.0f, 0.5f, 0.002f, 0.3f, 0.8f, 0.6f, 1.0f);
        ModernVertex v2 = makeVert(static_cast<float>(W), static_cast<float>(H),
                                   0.5f, 0.0005f, 0.6f, 0.2f, 0.9f, 1.0f);
        ModernVertex v3 =
            makeVert(0.0f, static_cast<float>(H), 0.5f, 0.5f, 0.9f, 0.8f, 0.1f, 1.0f);
        be.DrawTriangle(v0, v1, v2);
        be.DrawTriangle(v0, v2, v3);
        be.SetFogMode(0x102u);
        be.SetBlendState(4, 4, 4, 0);  // ONE, ONE additive pass
        be.DrawTriangle(v0, v1, v2);
        be.DrawTriangle(v0, v2, v3);
      }
    } else if (mode == 1) {
      // Stipple transparency (mode 1 = PATTERN, mode 2 = ROTATE)
      be.SetDepthState(0, 7, false, 0);
      be.ClearBufferExt(0x00081828u, 255u, 1.0f, 0u, 0x3u);
      be.SetStippleState(1u, 0xA5C39617u);
      ModernVertex v0 = makeVert(2.0f, 2.0f, 0.5f, 1.0f, 1.0f, 0.2f, 0.2f, 1.0f);
      ModernVertex v1 =
          makeVert(static_cast<float>(W) - 2.0f, 2.0f, 0.5f, 1.0f, 0.2f, 1.0f, 0.2f, 1.0f);
      ModernVertex v2 =
          makeVert(static_cast<float>(W) - 2.0f, static_cast<float>(H) * 0.5f,
                   0.5f, 1.0f, 0.2f, 0.2f, 1.0f, 1.0f);
      be.DrawTriangle(v0, v1, v2);

      be.SetStippleState(2u, 0x3C5AA5C3u);
      ModernVertex u0 =
          makeVert(1.0f, static_cast<float>(H) * 0.4f, 0.5f, 1.0f, 0.9f, 0.9f, 0.1f, 1.0f);
      ModernVertex u1 =
          makeVert(static_cast<float>(W) - 1.0f, static_cast<float>(H) * 0.5f,
                   0.5f, 1.0f, 0.1f, 0.9f, 0.9f, 1.0f);
      ModernVertex u2 =
          makeVert(static_cast<float>(W) * 0.5f, static_cast<float>(H) - 1.0f,
                   0.5f, 1.0f, 0.9f, 0.1f, 0.9f, 1.0f);
      be.DrawTriangle(u0, u1, u2);
    } else if (mode == 2) {
      // Hardware Stencil: exercise ALL 8 compare ops, ALL 8 stencil ops,
      // partial readMask/writeMask, and simultaneous sfail/zfail/zpass in quads.
      be.SetStencilMode(true);
      be.SetStencilMask(0xFFu);
      be.SetDepthState(1, 1, true, 0);  // Z-buffer LESS, write enabled
      be.ClearBufferExt(0x00112233u, 255u, 0.5f, 0x15u, 0x7u);

      // Pass 1: seed half screen with depth=0.25 and stencil=0xAA
      be.SetStencilFunc(7u, 0xAAu, 0xFFu);  // ALWAYS
      be.SetStencilOp(0u, 0u, 2u);          // KEEP, KEEP, REPLACE
      {
        ModernVertex v0 = makeVert(0.0f, 0.0f, 0.25f, 1.0f, 0.2f, 0.4f, 0.6f, 1.0f);
        ModernVertex v1 = makeVert(static_cast<float>(W) * 0.6f, 0.0f, 0.25f,
                                   1.0f, 0.2f, 0.4f, 0.6f, 1.0f);
        ModernVertex v2 = makeVert(static_cast<float>(W) * 0.3f,
                                   static_cast<float>(H), 0.25f, 1.0f, 0.2f,
                                   0.4f, 0.6f, 1.0f);
        be.DrawTriangle(v0, v1, v2);
      }

      // Pass 2..9: sweep every compare op (0..7) & stencil op (0..7) with masks
      for (uint32_t op = 0; op < 8u; ++op) {
        be.SetStencilFunc(op, static_cast<uint8_t>(0x30u + op * 17u), 0x5Fu);
        be.SetStencilMask(static_cast<uint8_t>(0x3Cu | (op & 3u)));
        be.SetStencilOp(op, (op + 3u) & 7u, (op + 5u) & 7u);
        const float xOff = static_cast<float>(op * 6);
        // Sloped Z from 0.1 (passes depth) to 0.9 (fails depth)
        ModernVertex v0 = makeVert(xOff, 0.0f, 0.1f, 1.0f, 0.1f * op, 0.8f,
                                   0.2f, 1.0f);
        ModernVertex v1 = makeVert(static_cast<float>(W), 4.0f + op * 3.0f,
                                   0.9f, 1.0f, 0.9f, 0.1f * op, 0.4f, 1.0f);
        ModernVertex v2 = makeVert(xOff + 10.0f, static_cast<float>(H), 0.4f,
                                   1.0f, 0.3f, 0.5f, 0.1f * op, 1.0f);
        be.DrawTriangle(v0, v1, v2);
      }
    } else if (mode == 3) {
      // FOGCOORD table fog (GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT = 0x1):
      // keep vertex pos[3] (oow) fixed at 1.0 so ONLY v.fog drives the table.
      uint8_t fogTbl[64];
      for (int i = 0; i < 64; ++i) {
        fogTbl[i] = static_cast<uint8_t>(((i * 37 + (i & 1 ? 120 : 10)) & 0xFF));
      }
      be.SetFogTable(fogTbl);
      be.SetFogColor(0x004090E0u);
      be.SetDepthState(0, 7, false, 0);
      be.ClearBufferExt(0x00102030u, 255u, 1.0f, 0u, 0x3u);
      be.SetFogMode(1u);
      for (int band = 0; band < 16; ++band) {
        const float y0 = static_cast<float>(band * 3);
        const float y1 = static_cast<float>((band + 1) * 3);
        const float fogL = 1.2f / static_cast<float>(1u << band);
        const float fogR =
            std::max(1e-6f, 0.45f / static_cast<float>(1u << band));
        ModernVertex v0 = makeVert(0.0f, y0, 0.5f, 1.0f, 0.9f, 0.2f, 0.1f, 1.0f);
        ModernVertex v1 =
            makeVert(static_cast<float>(W), y0, 0.5f, 1.0f, 0.1f, 0.9f, 0.3f, 1.0f);
        ModernVertex v2 =
            makeVert(static_cast<float>(W), y1, 0.5f, 1.0f, 0.2f, 0.3f, 0.9f, 1.0f);
        ModernVertex v3 = makeVert(0.0f, y1, 0.5f, 1.0f, 0.8f, 0.7f, 0.2f, 1.0f);
        v0.fog = fogL;
        v1.fog = fogR;
        v2.fog = fogR;
        v3.fog = fogL;
        be.DrawTriangle(v0, v1, v2);
        be.DrawTriangle(v0, v2, v3);
      }
    }

    be.FlushBins();
    outColor.assign(static_cast<size_t>(W) * H, 0u);
    REQUIRE(be.ReadLFB(1u, 0u, 0u, W, H, W * 4u, outColor.data()));
    outStencil.resize(static_cast<size_t>(W) * H);
    for (uint32_t y = 0; y < H; ++y) {
      for (uint32_t x = 0; x < W; ++x) {
        outStencil[static_cast<size_t>(y) * W + x] =
            be.GetStencilBufferPixel(x, y);
      }
    }
    be.DetachWindow();
    be.Shutdown();
  };

  // Test both standard (64x64) and non-divisible-by-4 height (64x50)
  for (uint32_t H : {64u, 50u}) {
    const uint32_t W = 64u;
    for (int mode = 0; mode < 4; ++mode) {
      std::vector<uint32_t> refColor;
      std::vector<uint8_t> refStencil;
      renderScenario(SwSimdLevel::Scalar, W, H, refColor, refStencil, mode);

      for (SwSimdLevel lvl : targets) {
        std::vector<uint32_t> gotColor;
        std::vector<uint8_t> gotStencil;
        renderScenario(lvl, W, H, gotColor, gotStencil, mode);

        int maxDiff = 0;
        size_t diffPixels = 0;
        for (size_t i = 0; i < refColor.size(); ++i) {
          if (refColor[i] != gotColor[i]) {
            ++diffPixels;
            for (int shift = 0; shift <= 24; shift += 8) {
              const int a = static_cast<int>((refColor[i] >> shift) & 0xFFu);
              const int b = static_cast<int>((gotColor[i] >> shift) & 0xFFu);
              maxDiff = std::max(maxDiff, std::abs(a - b));
            }
          }
        }
        INFO("mode=" << mode << " H=" << H << " diffPixels=" << diffPixels
                     << " maxDiff=" << maxDiff);
        if (mode == 0 || mode == 3) {
          // Table Fog must stay strictly bit-exact (0-LSB diff across all 64 intervals)
          CHECK(maxDiff == 0);
          CHECK(diffPixels == 0);
        } else {
          // FMA vs non-FMA barycentric color ramps can round +-1 LSB at X.5;
          // any stipple or stencil mask bug would jump by >40 vs background.
          CHECK(maxDiff <= 1);
        }
        CHECK(gotStencil == refStencil);
      }
    }
  }
  }

  SECTION("Software rasterizer multi-ISA parity (VSA-100, dither, T-buffer)") {
  using namespace GlideWrapper;
  const SwSimdLevel hostMax = DetectHostMaxSimdLevel();
  std::vector<SwSimdLevel> targets;
  if (hostMax >= SwSimdLevel::Avx2) targets.push_back(SwSimdLevel::Avx2);
  if (hostMax >= SwSimdLevel::Avx512) targets.push_back(SwSimdLevel::Avx512);
  REQUIRE(!targets.empty());

  auto makeVert = [](float x, float y, float z, float oow, float r, float g,
                     float b, float a) {
    ModernVertex v{};
    v.pos[0] = x;
    v.pos[1] = y;
    v.pos[2] = z;
    v.pos[3] = oow;
    v.color[0] = r;
    v.color[1] = g;
    v.color[2] = b;
    v.color[3] = a;
    return v;
  };

  auto renderComplex = [&](SwSimdLevel lvl, uint32_t W, uint32_t H,
                           bool enableSsaa, std::vector<uint32_t>& outColor) {
    WrapperConfig cfg{};
    cfg.backend = "software";
    cfg.forceNoWindow = true;
    cfg.swSimdLevel = lvl;
    cfg.swUseSimd = (lvl != SwSimdLevel::Scalar);
    cfg.swAaMode = enableSsaa ? "ssaa" : "analytical";
    SoftwareBackend be;
    REQUIRE(be.Initialize(cfg));
    REQUIRE(be.AttachWindow(nullptr, W, H, /*windowed=*/true));
    be.SetColorMaskExt(true, true, true, true);
    be.SetDepthState(1, 3, true, 0);  // Z-buffer LEQUAL
    be.ClearBufferExt(0x00182430u, 255u, 1.0f, 0u, 0x3u);

    // 1. VSA-100 COMBINE (iter + const * 0.5) + 4x4 Bayer Dither + Blend
    be.SetDitherMode(2u);
    be.SetConstantColor(0x8040A060u);
    be.SetColorCombineExt(IGraphicsBackend::PackCombineExt(
        0x08u, 1u, 0x05u, 1u, 0x05u, false, 0x00u, false, 0u, false));
    be.SetBlendStateExt(1u, 5u, 0u, 4u, 0u, 0u);  // SRC_ALPHA, 1-SRC_ALPHA
    if (enableSsaa) {
      be.SetAAMultiSample(true);
      be.SetTBufferWriteMask(0x5u);  // subpixels 0 & 2 only
    }
    be.DrawTriangle(makeVert(2.0f, 2.0f, 0.4f, 1.0f, 0.9f, 0.2f, 0.3f, 0.75f),
                    makeVert(static_cast<float>(W) - 3.0f, 6.0f, 0.6f, 0.5f,
                             0.2f, 0.9f, 0.4f, 0.75f),
                    makeVert(static_cast<float>(W) * 0.5f,
                             static_cast<float>(H) - 2.0f, 0.2f, 0.8f, 0.3f,
                             0.4f, 0.9f, 0.75f));

    // 2. Second pass with complementary T-Buffer mask + collapsed AA + 2x2 dither
    be.SetDitherMode(1u);
    be.SetColorCombineExt(0u);
    be.SetCombinerMode(1, 0, 0, 0, false, 1, 0, 0, 0, false);
    be.SetBlendStateExt(4u, 4u, 1u, 4u, 0u, 0u);  // SUBTRACT blend op
    if (enableSsaa) {
      be.SetTBufferWriteMask(0xAu);  // subpixels 1 & 3
      be.SetAAMultiSample(false);    // exercise collapseAa 2x2 guest alignment
    }
    be.DrawTriangle(makeVert(8.0f, 4.0f, 0.3f, 0.9f, 0.8f, 0.7f, 0.2f, 1.0f),
                    makeVert(static_cast<float>(W) - 4.0f,
                             static_cast<float>(H) * 0.6f + 0.13f, 0.5f, 0.4f,
                             0.2f, 0.6f, 0.8f, 1.0f),
                    makeVert(4.0f, static_cast<float>(H) - 4.0f, 0.35f, 0.7f,
                             0.7f, 0.2f, 0.5f, 1.0f));
    if (enableSsaa) {
      be.SetTBufferWriteMask(0xFu);
      be.SetAAMultiSample(true);
    }

    be.FlushBins();
    outColor.assign(static_cast<size_t>(W) * H, 0u);
    REQUIRE(be.ReadLFB(1u, 0u, 0u, W, H, W * 4u, outColor.data()));
    be.DetachWindow();
    be.Shutdown();
  };

  for (bool ssaa : {false, true}) {
    for (uint32_t H : {64u, 50u}) {
      std::vector<uint32_t> ref;
      renderComplex(SwSimdLevel::Scalar, 64u, H, ssaa, ref);
      for (SwSimdLevel lvl : targets) {
        std::vector<uint32_t> got;
        renderComplex(lvl, 64u, H, ssaa, got);
        int maxDiff = 0;
        size_t diffPixels = 0;
        uint32_t firstX = 0, firstY = 0, firstRef = 0, firstGot = 0;
        for (size_t i = 0; i < ref.size(); ++i) {
          if (ref[i] != got[i]) {
            int pDiff = 0;
            for (int shift = 0; shift <= 24; shift += 8) {
              const int a = static_cast<int>((ref[i] >> shift) & 0xFFu);
              const int b = static_cast<int>((got[i] >> shift) & 0xFFu);
              pDiff = std::max(pDiff, std::abs(a - b));
            }
            if (pDiff > maxDiff) {
              maxDiff = pDiff;
              firstX = static_cast<uint32_t>(i % 64u);
              firstY = static_cast<uint32_t>(i / 64u);
              firstRef = ref[i];
              firstGot = got[i];
            }
            if (pDiff > 8) ++diffPixels;
          }
        }
        INFO("ssaa=" << ssaa << " H=" << H << " simd=" << FormatSwSimdLevel(lvl)
                     << " maxDiff=" << maxDiff << " bigDiffPixels=" << diffPixels
                     << " worst=(" << firstX << "," << firstY << ") ref=0x"
                     << std::hex << firstRef << " got=0x" << firstGot
                     << std::dec);
        // Dithered RGB565 quantization can flip one 5-bit step (+-8) if an
        // FMA-vs-non-FMA boundary pixel lands right on a Bayer threshold; verify
        // zero gross corruption (<= 8 for dithered, exact match when AVX2 vs AVX512!).
        CHECK(maxDiff <= 8);
      }
      // On AVX-512 hosts (Zen 4), AVX2 and AVX-512 BOTH use hardware FMA, so
      // their outputs must match within <= 1 LSB (or 0!).
      if (hostMax >= SwSimdLevel::Avx512) {
        std::vector<uint32_t> got2, got512;
        renderComplex(SwSimdLevel::Avx2, 64u, H, ssaa, got2);
        renderComplex(SwSimdLevel::Avx512, 64u, H, ssaa, got512);
        CHECK(got512 == got2);
      }
    }
  }
  }

  SECTION("Early-Z occlusion parity and late-Z fallback (AlphaTest & Chromakey)") {
    using namespace GlideWrapper;
    const SwSimdLevel hostMax = DetectHostMaxSimdLevel();
    std::vector<SwSimdLevel> levels = {SwSimdLevel::Scalar};
    if (hostMax >= SwSimdLevel::Avx2) levels.push_back(SwSimdLevel::Avx2);
    if (hostMax >= SwSimdLevel::Avx512) levels.push_back(SwSimdLevel::Avx512);

    auto makeVert = [](float x, float y, float z, float oow, float r, float g,
                       float b, float a) {
      ModernVertex v{};
      v.pos[0] = x;
      v.pos[1] = y;
      v.pos[2] = z;
      v.pos[3] = oow;
      v.color[0] = r;
      v.color[1] = g;
      v.color[2] = b;
      v.color[3] = a;
      return v;
    };

    auto drawQuad = [&](SoftwareBackend& be, float x0, float y0, float x1,
                        float y1, float z, float oow, float r, float g, float b,
                        float a) {
      ModernVertex v0 = makeVert(x0, y0, z, oow, r, g, b, a);
      ModernVertex v1 = makeVert(x1, y0, z, oow, r, g, b, a);
      ModernVertex v2 = makeVert(x1, y1, z, oow, r, g, b, a);
      ModernVertex v3 = makeVert(x0, y1, z, oow, r, g, b, a);
      be.DrawTriangle(v0, v1, v2);
      be.DrawTriangle(v0, v2, v3);
    };

    auto runEarlyZSuite = [&](SwSimdLevel lvl, std::vector<uint32_t>& outFb) {
      constexpr uint32_t W = 64u, H = 64u;
      WrapperConfig cfg{};
      cfg.backend = "software";
      cfg.forceNoWindow = true;
      cfg.swSimdLevel = lvl;
      cfg.swUseSimd = (lvl != SwSimdLevel::Scalar);
      SoftwareBackend be;
      REQUIRE(be.Initialize(cfg));
      REQUIRE(be.AttachWindow(nullptr, W, H, /*windowed=*/true));
      be.SetPixelFormat(0u);  // ARGB (0xAARRGGBB)
      be.SetColorMaskExt(true, true, true, true);
      be.SetCombinerMode(1, 0, 0, 0, false, 1, 0, 0, 0, false);
      be.SetBlendStateExt(4u, 0u, 0u, 4u, 0u, 0u);  // ONE, ZERO
      be.SetDitherMode(0u);
      be.SetAlphaTestState(7u, 0u);
      be.SetChromakeyMode(0u);

      // Q1 (0..32, 0..32): Z-buffer GR_CMP_GREATER front-to-back occlusion
      be.SetClipWindow(0, 0, 32, 32);
      be.SetDepthState(1u, 4u, true, 0);  // ZBUFFER, GREATER, depthMask=true
      be.ClearBufferExt(0xFF000000u, 255u, 0.0f, 0u, 0x3u);
      drawQuad(be, 0.0f, 0.0f, 32.0f, 32.0f, 0.9f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f);  // Near Cyan
      drawQuad(be, 0.0f, 0.0f, 32.0f, 32.0f, 0.3f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);  // Far Red (occluded)

      // Q2 (32..64, 0..32): W-buffer GR_CMP_LESS front-to-back occlusion
      be.SetClipWindow(32, 0, 64, 32);
      be.SetDepthState(2u, 1u, true, 0);  // WBUFFER, LESS, depthMask=true
      be.ClearBufferExt(0xFF000000u, 255u, 1.0f, 0u, 0x3u);
      drawQuad(be, 32.0f, 0.0f, 64.0f, 32.0f, 0.5f, 1.0f / 5.0f, 0.0f, 1.0f, 0.0f, 1.0f);   // Near Green
      drawQuad(be, 32.0f, 0.0f, 64.0f, 32.0f, 0.5f, 1.0f / 200.0f, 1.0f, 0.0f, 0.0f, 1.0f); // Far Red (occluded)

      // Q3 (0..32, 32..64): Alpha-test late-Z fallback (discarded front quad MUST NOT write depth)
      be.SetClipWindow(0, 32, 32, 64);
      be.SetDepthState(1u, 4u, true, 0);  // ZBUFFER, GREATER
      be.ClearBufferExt(0xFF000000u, 255u, 0.0f, 0u, 0x3u);
      be.SetAlphaTestState(4u, 128u);  // GREATER 0.5
      drawQuad(be, 0.0f, 32.0f, 32.0f, 64.0f, 0.9f, 1.0f, 1.0f, 0.0f, 0.0f, 0.1f);  // Near Red alpha=0.1 (fails alpha test)
      be.SetAlphaTestState(7u, 0u);
      drawQuad(be, 0.0f, 32.0f, 32.0f, 64.0f, 0.3f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f);  // Far Blue MUST win!

      // Q4 (32..64, 32..64): Chromakey late-Z fallback (keyed front quad MUST NOT write depth)
      be.SetClipWindow(32, 32, 64, 64);
      be.SetDepthState(1u, 4u, true, 0);  // ZBUFFER, GREATER
      be.ClearBufferExt(0xFF000000u, 255u, 0.0f, 0u, 0x3u);
      be.SetChromakeyValue(0xFFFF00FFu);  // Magenta key
      be.SetChromakeyMode(1u);
      drawQuad(be, 32.0f, 32.0f, 64.0f, 64.0f, 0.9f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f);  // Near Magenta (keyed out)
      be.SetChromakeyMode(0u);
      drawQuad(be, 32.0f, 32.0f, 64.0f, 64.0f, 0.3f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f);  // Far Yellow MUST win!

      be.FlushBins();
      outFb.assign(static_cast<size_t>(W) * H, 0u);
      REQUIRE(be.ReadLFB(1u, 0u, 0u, W, H, W * 4u, outFb.data()));
      be.DetachWindow();
      be.Shutdown();
    };

    std::vector<uint32_t> scalarRef;
    for (SwSimdLevel lvl : levels) {
      std::vector<uint32_t> fb;
      runEarlyZSuite(lvl, fb);
      const uint32_t q1 = fb[16u * 64u + 16u];  // Cyan: R=0, G=255, B=255
      const uint32_t q2 = fb[16u * 64u + 48u];  // Green: R=0, G=255, B=0
      const uint32_t q3 = fb[48u * 64u + 16u];  // Blue: R=0, G=0, B=255
      const uint32_t q4 = fb[48u * 64u + 48u];  // Yellow: R=255, G=255, B=0
      INFO("simd=" << FormatSwSimdLevel(lvl));
      CHECK((q1 & 0x00FFFFFFu) == 0x0000FFFFu);
      CHECK((q2 & 0x00FFFFFFu) == 0x0000FF00u);
      CHECK((q3 & 0x00FFFFFFu) == 0x000000FFu);
      CHECK((q4 & 0x00FFFFFFu) == 0x00FFFF00u);
      if (lvl == SwSimdLevel::Scalar) {
        scalarRef = fb;
      } else {
        CHECK(fb == scalarRef);
      }
    }
  }

}

