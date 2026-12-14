// Auto-modularized Glide 2.x Catch2 test suite unit.
#include <dlfcn.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>

#include "backends/CpuLfbStaging.h"
#include "backends/vulkan/VulkanSubAllocator.h"
#include "core/BackendManager.h"
#include "core/IniConfigLoader.h"
#include "core/LfbManager.h"
#include "core/Logger.h"
#include "core/MathUtils.h"
#include "core/SimdDispatch.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"
#include "core/VertexLayout.h"
#include "core/WrapperConfig.h"
#include "software/SoftwareBackend.h"
#include "software/ThreadPool.h"
#ifdef __linux__
#include <GLES3/gl32.h>
#endif
#include <glide.h>
#include "common/test_helpers.h"

#define GLIDE_TOOL_CMOS_HELPERS_ONLY 1
#include "../../tools/common/glide_tool_platform.h"

namespace {
[[maybe_unused]] inline void* OpenGlide2Handle(int flags = RTLD_LAZY) {
  return GlideTestHelpers::OpenGlideSelfHandle(flags);
}
[[maybe_unused]] inline void* OpenGlide2DsoHandle(int flags = RTLD_LAZY) {
  return GlideTestHelpers::OpenGlideLibrary("libglide2x.so", flags);
}
[[maybe_unused]] inline void* OpenGlide3DsoHandle(int flags = RTLD_LAZY) {
  return GlideTestHelpers::OpenGlideLibrary("libglide3x.so", flags);
}
}  // namespace

TEST_CASE("Core: Utility Math, Fog & Texture Helpers", "[Core][Utility]") {
  SECTION("Glide gu* helpers") {
  SECTION("Endian Swapping") {
    void* handle = OpenGlide2Handle();
    REQUIRE(handle != nullptr);

    using SwapWordsFunc = FxU32 (*)(FxU32);
    using SwapBytesFunc = FxU16 (*)(FxU16);

    auto swapWords =
        reinterpret_cast<SwapWordsFunc>(::dlsym(handle, "guEndianSwapWords"));
    auto swapBytes =
        reinterpret_cast<SwapBytesFunc>(::dlsym(handle, "guEndianSwapBytes"));

    REQUIRE(swapWords != nullptr);
    REQUIRE(swapBytes != nullptr);

    // Test word swap (swaps high and low 16-bit words of a 32-bit value)
    REQUIRE(swapWords(0x12345678) == 0x56781234);
    REQUIRE(swapWords(0x0000FFFF) == 0xFFFF0000);
    REQUIRE(swapWords(0xABCDEF01) == 0xEF01ABCD);

    // Test byte swap (swaps two bytes of a 16-bit value)
    REQUIRE(swapBytes(0x1234) == 0x3412);
    REQUIRE(swapBytes(0x00FF) == 0xFF00);
    REQUIRE(swapBytes(0xABCD) == 0xCDAB);

    ::dlclose(handle);
  }

  SECTION("RLE 16-bit Encoding") {
    void* handle = OpenGlide2Handle();
    REQUIRE(handle != nullptr);

    using EncodeRLEFunc = int (*)(void*, void*, FxU32, FxU32);
    auto encodeRLE =
        reinterpret_cast<EncodeRLEFunc>(::dlsym(handle, "guEncodeRLE16"));
    REQUIRE(encodeRLE != nullptr);

    // Construct 8x2 test image (16 pixels)
    // 8 pixels of Red (0xF800), 4 pixels of Green (0x07E0), 4 pixels of Blue
    // (0x001F)
    std::vector<uint16_t> src(16);
    for (int i = 0; i < 8; ++i) src[i] = 0xF800;
    for (int i = 8; i < 12; ++i) src[i] = 0x07E0;
    for (int i = 12; i < 16; ++i) src[i] = 0x001F;

    // 1. Query size only
    int bytesNeeded = encodeRLE(nullptr, src.data(), 8, 2);
    REQUIRE(bytesNeeded == 12);  // 3 runs * 4 bytes/run = 12 bytes

    // 2. Perform encoding
    std::vector<uint32_t> dst(3, 0);
    int bytesWritten = encodeRLE(dst.data(), src.data(), 8, 2);
    REQUIRE(bytesWritten == 12);

    // 3. Verify encoded runs
    // Run 0: 8 of Red (0xF800) -> 0x0008F800
    REQUIRE(dst[0] == 0x0008F800);
    // Run 1: 4 of Green (0x07E0) -> 0x000407E0
    REQUIRE(dst[1] == 0x000407E0);
    // Run 2: 4 of Blue (0x001F) -> 0x0004001F
    REQUIRE(dst[2] == 0x0004001F);

    ::dlclose(handle);
  }

  SECTION("Color MipMap Creation") {
    void* handle = OpenGlide2Handle();
    REQUIRE(handle != nullptr);

    using CreateMipMapFunc = FxU16* (*)(void);
    auto createMipMap = reinterpret_cast<CreateMipMapFunc>(
        ::dlsym(handle, "guTexCreateColorMipMap"));
    REQUIRE(createMipMap != nullptr);

    FxU16* mipmap = createMipMap();
    REQUIRE(mipmap != nullptr);

    // Verify colors at the start of each mipmap level
    // Level 0 (256x256): starts at offset 0, Red (0xF800)
    REQUIRE(mipmap[0] == 0xF800);
    REQUIRE(mipmap[256 * 256 - 1] == 0xF800);

    // Level 1 (128x128): starts at offset 65536, Green (0x07E0)
    REQUIRE(mipmap[65536] == 0x07E0);
    REQUIRE(mipmap[65536 + 128 * 128 - 1] == 0x07E0);

    // Level 2 (64x64): starts at offset 81920, Blue (0x001F)
    REQUIRE(mipmap[81920] == 0x001F);

    // Level 3 (32x32): starts at offset 86016, White (0xFFFF)
    REQUIRE(mipmap[86016] == 0xFFFF);

    // Level 4 (16x16): starts at offset 87040, Black (0x0000)
    REQUIRE(mipmap[87040] == 0x0000);

    // Level 5 (8x8): starts at offset 87296, Red (0xF800)
    REQUIRE(mipmap[87296] == 0xF800);

    // Level 6 (4x4): starts at offset 87360, Green (0x07E0)
    REQUIRE(mipmap[87360] == 0x07E0);

    // Level 7 (2x2): starts at offset 87376, Blue (0x001F)
    REQUIRE(mipmap[87376] == 0x001F);

    // Level 8 (1x1): starts at offset 87380, White (0xFFFF)
    REQUIRE(mipmap[87380] == 0xFFFF);

    std::free(mipmap);
    ::dlclose(handle);
  }

  SECTION("Combiner Preset State Routing") {
    void* handle = OpenGlide2Handle();
    REQUIRE(handle != nullptr);

    using InitFunc = void (*)(void);
    using SelectSstFunc = void (*)(int);
    using OpenWinFunc =
        FxBool (*)(FxU32, GrScreenResolution_t, GrScreenRefresh_t,
                   GrColorFormat_t, GrOriginLocation_t, int, int);
    using CloseWinFunc = void (*)(void);
    using AlphaSourceFunc = void (*)(GrAlphaSource_t);
    using ColorCombineFunc = void (*)(GrColorCombineFnc_t);
    using ShutdownFunc = void (*)(void);

    auto glideInit = reinterpret_cast<InitFunc>(::dlsym(handle, "grGlideInit"));
    auto sstSelect =
        reinterpret_cast<SelectSstFunc>(::dlsym(handle, "grSstSelect"));
    auto winOpen =
        reinterpret_cast<OpenWinFunc>(::dlsym(handle, "grSstWinOpen"));
    auto winClose =
        reinterpret_cast<CloseWinFunc>(::dlsym(handle, "grSstWinClose"));
    auto alphaSrc =
        reinterpret_cast<AlphaSourceFunc>(::dlsym(handle, "guAlphaSource"));
    auto colorComb = reinterpret_cast<ColorCombineFunc>(
        ::dlsym(handle, "guColorCombineFunction"));
    auto glideShutdown =
        reinterpret_cast<ShutdownFunc>(::dlsym(handle, "grGlideShutdown"));

    REQUIRE(glideInit != nullptr);
    REQUIRE(sstSelect != nullptr);
    REQUIRE(winOpen != nullptr);
    REQUIRE(winClose != nullptr);
    REQUIRE(alphaSrc != nullptr);
    REQUIRE(colorComb != nullptr);
    REQUIRE(glideShutdown != nullptr);

    // Open a headless window context to instantiate the backend
    glideInit();
    sstSelect(0);
    FxBool ok = winOpen(0, GR_RESOLUTION_800x600, GR_REFRESH_60Hz,
                        GR_COLORFORMAT_ARGB, GR_ORIGIN_LOWER_LEFT, 2, 0);
    REQUIRE(ok == FXTRUE);

    // Call the combiner helpers under the active context
    // These should execute successfully and update the combiner state without
    // throwing/crashing
    REQUIRE_NOTHROW(alphaSrc(GR_ALPHASOURCE_TEXTURE_ALPHA));
    REQUIRE_NOTHROW(alphaSrc(GR_ALPHASOURCE_ITERATED_ALPHA));

    REQUIRE_NOTHROW(colorComb(GR_COLORCOMBINE_DECAL_TEXTURE));
    REQUIRE_NOTHROW(colorComb(GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB));

    winClose();
    glideShutdown();
    ::dlclose(handle);
  }
  }

  SECTION("MathUtils fog table calculations") {
  SECTION("FogTableIndexToW calculations") {
    REQUIRE(GlideWrapper::MathUtils::FogTableIndexToW(0) == 1.0f);
    REQUIRE(GlideWrapper::MathUtils::FogTableIndexToW(63) == 52428.800781f);
    // Clamp boundaries
    REQUIRE(GlideWrapper::MathUtils::FogTableIndexToW(-1) == 1.0f);
    REQUIRE(GlideWrapper::MathUtils::FogTableIndexToW(100) == 52428.800781f);
  }

  SECTION("FogGenerateLinear generates correct linear mapping") {
    uint8_t table[64];
    std::memset(table, 0, sizeof(table));

    // Define linear range between 1.0 and 100.0
    GlideWrapper::MathUtils::FogGenerateLinear(table, 1.0f, 100.0f);

    // Under W=1.0, fog value should be 0 (no fog)
    REQUIRE(table[0] == 0);
    // Under W=52428.8, since it's far above farW (100.0), it should be 255
    // (full fog)
    REQUIRE(table[63] == 255);
  }

  SECTION("FogGenerateExp behaves exponentially") {
    uint8_t table[64];
    std::memset(table, 0, sizeof(table));

    GlideWrapper::MathUtils::FogGenerateExp(table, 0.01f);
    // Exponential values should increase monotonically
    for (int i = 1; i < 64; ++i) {
      REQUIRE(table[i] >= table[i - 1]);
    }
  }
  }

  SECTION("LfbManager initial & unlock edge cases") {
  auto& manager = GlideWrapper::LfbManager::GetInstance();

  SECTION("Initial state is unlocked") { REQUIRE(manager.IsLocked() == false); }

  SECTION("Unlock fails gracefully if not locked") {
    GlideWrapper::LfbPipelineConfig config;
    bool status = manager.Unlock(0, 0, config);
    REQUIRE(status == false);
    REQUIRE(manager.IsLocked() == false);
  }
  }

}

TEST_CASE("Core: VertexLayout Decoding (Glide 2.x & Multi-TMU)", "[Core][VertexLayout]") {
  SECTION("Glide 2.x single-TMU vertex layout") {
  SECTION("Glide 2 Canonical Vertex Decoding") {
    auto& layout = GlideWrapper::VertexLayout::GetInstance();
    layout.ResetToGlide2Canonical();

    // Prepare mock raw Glide 2 vertex matching canonical offsets:
    // x,y at 0, z at 8, rgb at 12, ooz at 24, a at 28, oow at 32, st0 at 36
    struct MockGlide2Vertex {
      float x, y;
      float z;
      float r, g, b;
      float ooz;
      float a;
      float oow;
      float s, t;
    };

    MockGlide2Vertex v2;
    v2.x = 100.0f;
    v2.y = 200.0f;
    v2.z = 30000.0f;
    v2.r = 128.0f;
    v2.g = 192.0f;
    v2.b = 255.0f;
    v2.ooz = 40000.0f;
    v2.a = 200.0f;
    v2.oow = 0.5f;
    v2.s = 5.0f;
    v2.t = 10.0f;

    GlideWrapper::ModernVertex mv = layout.DecodeVertex(&v2);

    REQUIRE(mv.pos[0] == 100.0f);
    REQUIRE(mv.pos[1] == 200.0f);
    REQUIRE(mv.pos[2] == 40000.0f / 65535.0f);
    REQUIRE(mv.color[0] == 128.0f / 255.0f);
    REQUIRE(mv.color[1] == 192.0f / 255.0f);
    REQUIRE(mv.color[2] == 255.0f / 255.0f);
    REQUIRE(mv.color[3] == 200.0f / 255.0f);
    REQUIRE(mv.pos[3] == 0.5f);
    REQUIRE(mv.tex[0] == 5.0f);
  }
  }

  SECTION("Dual-TMU (TMU1) vertex layout decoding") {
  auto& layout = GlideWrapper::VertexLayout::GetInstance();

  SECTION("Glide 2 TMU 1 Decoding (Canonical)") {
    layout.ResetToGlide2Canonical();
    layout.SetSTWHintMask(0x10u);  // GR_STWHINT_ST_DIFF_TMU1

    struct MockGlide2TMU1Vertex {
      float x, y;
      float z;
      float r, g, b;
      float ooz;
      float a;
      float oow;
      float s0, t0;
      float padding[1];  // Pad to offset 48
      float s1, t1;
    };

    MockGlide2TMU1Vertex v;
    v.x = 100.0f;
    v.y = 200.0f;
    v.z = 0.0f;
    v.r = 255.0f;
    v.g = 255.0f;
    v.b = 255.0f;
    v.ooz = 0.0f;
    v.a = 255.0f;
    v.oow = 1.0f;
    v.s0 = 5.0f;
    v.t0 = 10.0f;
    v.s1 = 15.0f;
    v.t1 = 20.0f;

    GlideWrapper::ModernVertex mv = layout.DecodeVertex(&v);

    REQUIRE(mv.pos[0] == 100.0f);
    REQUIRE(mv.pos[1] == 200.0f);
    REQUIRE(mv.tex[0] == 5.0f);
    REQUIRE(mv.tex[1] == 10.0f);
    REQUIRE(mv.tex[2] == 15.0f);
    REQUIRE(mv.tex[3] == 20.0f);
    REQUIRE(mv.tmu_oow[1] == 1.0f);  // Default when separate W disabled
  }

  SECTION("Glide 2 STW hint: ST_DIFF_TMU0 without ST_DIFF_TMU1 shares TMU0 S/T with TMU1") {
    layout.ResetToGlide2Canonical();

    struct MockGlide2DualVertex {
      float x, y, z, r, g, b, ooz, a, oow;
      float s0, t0, w0;
      float s1, t1, w1;
    };
    MockGlide2DualVertex v{};
    v.x = 100.0f;
    v.y = 200.0f;
    v.oow = 1.0f;
    v.s0 = 32.0f;
    v.t0 = 64.0f;
    v.s1 = 0.0f;
    v.t1 = 0.0f;

    // Mask = 0x00 (default): TMU1 shares TMU0's (sow, tow) per 3dfx gglide.c:1573.
    layout.SetSTWHintMask(0x00u);
    GlideWrapper::ModernVertex sharedDefault = layout.DecodeVertex(&v);
    CHECK(sharedDefault.tex[0] == 32.0f);
    CHECK(sharedDefault.tex[1] == 64.0f);
    CHECK(sharedDefault.tex[2] == 32.0f);
    CHECK(sharedDefault.tex[3] == 64.0f);

    // Mask = 0x04 (GR_STWHINT_ST_DIFF_TMU0 only): TMU1 still shares TMU0's (sow, tow).
    layout.SetSTWHintMask(0x04u);
    GlideWrapper::ModernVertex shared = layout.DecodeVertex(&v);
    CHECK(shared.tex[0] == 32.0f);
    CHECK(shared.tex[1] == 64.0f);
    CHECK(shared.tex[2] == 32.0f);
    CHECK(shared.tex[3] == 64.0f);

    // Mask = 0x10 (GR_STWHINT_ST_DIFF_TMU1): TMU1 reads its own tmuvtx[1].
    v.s1 = 128.0f;
    v.t1 = 192.0f;
    layout.SetSTWHintMask(0x10u);
    GlideWrapper::ModernVertex separate = layout.DecodeVertex(&v);
    CHECK(separate.tex[2] == 128.0f);
    CHECK(separate.tex[3] == 192.0f);

    // Mask = 0x02 (GR_STWHINT_W_DIFF_TMU0 without W_DIFF_TMU1): TMU1 inherits TMU0's oow.
    v.w0 = 0.25f;
    v.w1 = 0.75f;
    layout.SetSTWHintMask(0x02u);
    GlideWrapper::ModernVertex sharedW = layout.DecodeVertex(&v);
    CHECK(sharedW.tmu_oow[0] == 0.25f);
    CHECK(sharedW.tmu_oow[1] == 0.25f);
  }

  SECTION("Glide 2 TMU 1 Decoding (Canonical with separate W)") {
    layout.ResetToGlide2Canonical();
    layout.SetSTWHintMask(0x8u | 0x10u);  // GR_STWHINT_W_DIFF_TMU1 | GR_STWHINT_ST_DIFF_TMU1

    struct MockGlide2TMU1Vertex {
      float x, y;
      float z;
      float r, g, b;
      float ooz;
      float a;
      float oow;
      float s0, t0;
      float padding[1];  // Pad to offset 48
      float s1, t1, w1;
    };

    MockGlide2TMU1Vertex v;
    v.x = 100.0f;
    v.y = 200.0f;
    v.z = 0.0f;
    v.r = 255.0f;
    v.g = 255.0f;
    v.b = 255.0f;
    v.ooz = 0.0f;
    v.a = 255.0f;
    v.oow = 0.5f;
    v.s0 = 5.0f;
    v.t0 = 10.0f;
    v.s1 = 15.0f;
    v.t1 = 20.0f;
    v.w1 = 0.25f;

    GlideWrapper::ModernVertex mv = layout.DecodeVertex(&v);

    REQUIRE(mv.pos[0] == 100.0f);
    REQUIRE(mv.pos[1] == 200.0f);
    REQUIRE(mv.tex[0] == 5.0f);
    REQUIRE(mv.tex[1] == 10.0f);
    REQUIRE(mv.tex[2] == 15.0f);
    REQUIRE(mv.tex[3] == 20.0f);
    REQUIRE(mv.tmu_oow[1] == 0.25f);
  }

  SECTION("Glide 3 TMU 1 Decoding (Voodoo2 Canonical on Glide 3)") {
    layout.ResetToGlide2Canonical();
    layout.SetSTWHintMask(0x10u);  // GR_STWHINT_ST_DIFF_TMU1

    struct MockVoodoo2Vertex {
      float x, y;     // 0, 4
      float z;        // 8
      float r, g, b;  // 12, 16, 20
      float ooz;      // 24
      float a;        // 28
      float oow;      // 32
      float s0, t0;   // 36, 40
      float oow0;     // 44
      float s1, t1;   // 48, 52 (TMU 1!)
      float oow1;     // 56
    };

    MockVoodoo2Vertex v;
    v.x = 120.0f;
    v.y = 240.0f;
    v.z = 0.5f;
    v.r = 255.0f;
    v.g = 128.0f;
    v.b = 0.0f;
    v.ooz = 32768.0f;
    v.a = 255.0f;
    v.oow = 0.5f;
    v.s0 = 10.0f;
    v.t0 = 20.0f;
    v.oow0 = 0.5f;
    v.s1 = 100.0f;
    v.t1 = 200.0f;
    v.oow1 = 0.5f;

    GlideWrapper::ModernVertex mv = layout.DecodeVertex(&v);

    REQUIRE(mv.pos[0] == 120.0f);
    REQUIRE(mv.pos[1] == 240.0f);
    REQUIRE(mv.pos[3] == 0.5f);
    REQUIRE(mv.tex[0] == 10.0f);
    REQUIRE(mv.tex[1] == 20.0f);
    REQUIRE(mv.tex[2] == 100.0f);
    REQUIRE(mv.tex[3] == 200.0f);
  }

  SECTION("Glide 3 TMU 1 Decoding (Glide 3 Custom Layout)") {
    layout.ResetToGlide3Canonical();

    layout.SetParamOffsetGlide3(0x01, 0, 1);   // GR_PARAM_XY
    layout.SetParamOffsetGlide3(0x04, 12, 1);  // GR_PARAM_Q
    layout.SetParamOffsetGlide3(0x20, 16, 1);  // GR_PARAM_RGB
    layout.SetParamOffsetGlide3(0x10, 28, 1);  // GR_PARAM_A
    layout.SetParamOffsetGlide3(0x40, 32, 1);  // GR_PARAM_ST0
    layout.SetParamOffsetGlide3(0x41, 40, 1);  // GR_PARAM_ST1

    struct MockGlide3Vertex {
      float x, y;     // 0, 4
      float pad_ooz;  // 8
      float q;        // 12
      float r, g, b;  // 16, 20, 24
      float a;        // 28
      float s0, t0;   // 32, 36
      float s1, t1;   // 40, 44 (TMU 1!)
    };

    MockGlide3Vertex v;
    v.x = 300.0f;
    v.y = 150.0f;
    v.q = 0.2f;
    v.r = 0.0f;
    v.g = 255.0f;
    v.b = 255.0f;
    v.a = 128.0f;
    v.s0 = 5.0f;
    v.t0 = 8.0f;
    v.s1 = 50.0f;
    v.t1 = 80.0f;

    GlideWrapper::ModernVertex mv = layout.DecodeVertex(&v);

    REQUIRE(mv.pos[0] == 300.0f);
    REQUIRE(mv.pos[1] == 150.0f);
    REQUIRE(mv.pos[3] == 0.2f);
    REQUIRE(mv.tex[0] == 5.0f);
    REQUIRE(mv.tex[1] == 8.0f);
    REQUIRE(mv.tex[2] == 50.0f);
    REQUIRE(mv.tex[3] == 80.0f);
  }
  }

}

TEST_CASE("Core: Texture Decoders, PALETTE6666 & Partial Mipmap Packing", "[Core][Texture]") {
  SECTION("Texture decoders & LFB simulation") {
  // Initialize logger to print to console for debug visibility!
  auto& logger = GlideWrapper::Logger::GetInstance();
  logger.Initialize(GlideTestHelpers::TempTestPath("glide_ng_test_debug.log"),
                    GlideWrapper::LogLevel::DEBUG, true);

  SECTION("RGB_332 Texture Format Decoder") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    // 1 pixel of RGB_332
    uint8_t rawData = 0b11111010;  // R=7 (111), G=6 (110), B=2 (10)

    // Download as 1x1 mipmap
    bool ok = tm.DownloadMipMap(0, 0x1000, 8, 8, 3, 0x0, &rawData);
    REQUIRE(ok == true);

    auto* tex = tm.GetTexture(0, 0x1000);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->swizzledMipLevels.size() == 1);
    REQUIRE(tex->swizzledMipLevels[0].size() == 1);

    // Expected ARGB (bitrep): A=255, R=255, G=219 (0xDB), B=170 -> 0xFFFFDBAA
    uint32_t decoded = tex->swizzledMipLevels[0][0];
    REQUIRE(decoded == 0xFFFFDBAA);
  }

  SECTION("ALPHA_INTENSITY_44 Texture Format Decoder") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    uint8_t rawData = 0x8A;  // Alpha = 8, Intensity = 10

    bool ok = tm.DownloadMipMap(0, 0x2000, 8, 8, 3, 0x4, &rawData);
    REQUIRE(ok == true);

    auto* tex = tm.GetTexture(0, 0x2000);
    REQUIRE(tex != nullptr);

    // Expected ARGB: A=136 (0x88), R=G=B=170 (0xAA) -> 0x88AAAAAA
    uint32_t decoded = tex->swizzledMipLevels[0][0];
    REQUIRE(decoded == 0x88AAAAAA);
  }

  SECTION("ARGB_8332 Texture Format Decoder") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    uint16_t rawData = 0x89FA;  // Alpha = 0x89, RGB332 = 0xFA (R=7, G=6, B=2)

    bool ok = tm.DownloadMipMap(0, 0x3000, 8, 8, 3, 0x8, &rawData);
    REQUIRE(ok == true);

    auto* tex = tm.GetTexture(0, 0x3000);
    REQUIRE(tex != nullptr);

    // Expected ARGB (bitrep): A=0x89, R=255 (0xFF), G=219 (0xDB), B=170 (0xAA)
    // -> 0x89FFDBAA
    uint32_t decoded = tex->swizzledMipLevels[0][0];
    REQUIRE(decoded == 0x89FFDBAA);
  }

  SECTION("AP_88 Texture Format Decoder and Deferred Palettization") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    uint16_t rawData = 0xF245;  // Alpha = 0xF2, Index = 0x45

    // Download AP_88 texture before palette is loaded
    bool ok = tm.DownloadMipMap(0, 0x4000, 8, 8, 3, 0xe, &rawData);
    REQUIRE(ok == true);

    auto* tex = tm.GetTexture(0, 0x4000);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->isPaletted == true);

    // 1. Check grayscale fallback: A=0xF2, R=G=B=0x45 -> 0xF2454545
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xF2454545);

    // 2. Load palette table
    uint32_t mockPalette[256] = {0};
    mockPalette[0x45] = 0x00112233;  // RGB color = 0x112233

    ok = tm.DownloadTable(0, 2, mockPalette);  // 2 = GR_TEXTABLE_PALETTE
    REQUIRE(ok == true);

    // 3. Verify texture deferred-swizzles correctly using the new palette table
    // Expected: A=0xF2, R=0x11, G=0x22, B=0x33 -> 0xF2112233
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xF2112233);
  }

  SECTION("AYIQ_8422 Texture Format Decoder and Deferred NCC Swizzling") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    uint16_t rawData = 0xE196;  // Alpha = 0xE1, YIQ = 0x96 (Y=9, I=1, Q=2)

    // Download AYIQ_8422 texture
    bool ok = tm.DownloadMipMap(0, 0x5000, 8, 8, 3, 0x9, &rawData);
    REQUIRE(ok == true);

    auto* tex = tm.GetTexture(0, 0x5000);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->isNcc == true);

    // 1. Check grayscale fallback: A=0xE1, Y=9 -> 9 * 255 / 15 = 153 (0x99) ->
    // 0xE1999999
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xE1999999);

    // 2. Load NCC0 table
    GuNccTable ncc;
    std::memset(&ncc, 0, sizeof(ncc));
    ncc.yRGB[9] = 100;
    ncc.iRGB[1][0] = 10;  // R
    ncc.iRGB[1][1] = 20;  // G
    ncc.iRGB[1][2] = 30;  // B
    ncc.qRGB[2][0] = 5;   // R
    ncc.qRGB[2][1] = 15;  // G
    ncc.qRGB[2][2] = 25;  // B

    // Active NCC table is NCC0 (0) by default. Download table NCC0 (0).
    ok = tm.DownloadTable(0, 0, &ncc);  // 0 = GR_TEXTABLE_NCC0
    REQUIRE(ok == true);

    // 3. Verify texture deferred-swizzles correctly using active NCC table
    // Expected: A=0xE1, R=115 (0x73), G=135 (0x87), B=155 (0x9B) -> 0xE173879B
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xE173879B);

    // 4. Verify negative signed FxI16 AND unsigned 9-bit negative NCC chroma
    //    entries decode identically (regression for double-512 subtraction that
    //    slammed negative channels to 0 and tinted stone magenta/green in
    //    Requiem: Avenging Angel).
    ncc.yRGB[9] = 140;
    ncc.iRGB[1][0] = -20;                  // signed FxI16 (-20)
    ncc.iRGB[1][1] = static_cast<int16_t>(512 - 15);  // unsigned 9-bit (-15)
    ncc.iRGB[1][2] = 10;                   // positive (+10)
    ncc.qRGB[2][0] = 5;                    // R: 140 - 20 + 5 = 125 (0x7D)
    ncc.qRGB[2][1] = -5;                   // G: 140 - 15 - 5 = 120 (0x78)
    ncc.qRGB[2][2] = -30;                  // B: 140 + 10 - 30 = 120 (0x78)
    REQUIRE(tm.DownloadTable(0, 0, &ncc) == true);
    tex = tm.GetTexture(0, 0x5000);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xE17D7878);

    // 5. Verify packed_data[12]-only GuNccTable (Requiem: Avenging Angel copies
    //    only packed_data[12] at +0x40, leaving unpacked yRGB/iRGB/qRGB zeroed).
    GuNccTable packedOnly;
    std::memset(&packedOnly, 0, sizeof(packedOnly));
    // yRGB[9] = 160 -> packed_data[2] byte 1 (bits 15:8)
    packedOnly.packed_data[2] = (160u << 8u);
    // iRGB[1] = (-10, +20, -30) -> packed_data[5]
    packedOnly.packed_data[5] =
        ((static_cast<uint32_t>(-10) & 0x1FFu) << 18u) |
        ((static_cast<uint32_t>(20) & 0x1FFu) << 9u) |
        (static_cast<uint32_t>(-30) & 0x1FFu);
    // qRGB[2] = (+5, -15, +10) -> packed_data[10]
    packedOnly.packed_data[10] =
        ((static_cast<uint32_t>(5) & 0x1FFu) << 18u) |
        ((static_cast<uint32_t>(-15) & 0x1FFu) << 9u) |
        (static_cast<uint32_t>(10) & 0x1FFu);
    // Expected: R = 160-10+5 = 155 (0x9B), G = 160+20-15 = 165 (0xA5),
    //           B = 160-30+10 = 140 (0x8C) -> 0xE19BA58C
    REQUIRE(tm.DownloadTable(0, 0, &packedOnly) == true);
    tex = tm.GetTexture(0, 0x5000);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->swizzledMipLevels[0][0] == 0xE19BA58C);
  }

  SECTION("LFB Blending and Chroma Keying Simulation") {
    GlideWrapper::SoftwareBackend backend;
    GlideWrapper::WrapperConfig cfg;
    cfg.forceNoWindow = true;
    bool ok = backend.Initialize(cfg);
    REQUIRE(ok == true);

    ok = backend.AttachWindow(nullptr, 800, 600, true);
    REQUIRE(ok == true);

    // Clear backbuffer (buffer 1) to solid Blue (0xFF0000FF)
    backend.ClearBuffer(0x000000FF, 0xFF, 1.0f, 1);

    // Verify it was cleared correctly
    uint32_t pixel = 0;
    backend.ReadLFB(1, 0, 0, 1, 1, 4, &pixel);
    REQUIRE(pixel == 0xFF0000FF);

    // 1. Chroma Keying test: Write Green (0x07E0 -> RGB 0x0000FF00) with
    // Chroma Keying matching 24-bit GrColor_t Green
    uint16_t green565 = 0x07E0;

    GlideWrapper::LfbPipelineConfig chromaConfig;
    chromaConfig.pixelPipeline = true;
    chromaConfig.chromakeyEnabled = true;
    chromaConfig.chromakeyValue = 0x0000FF00;  // 24-bit GrColor_t Green

    // Write to (0, 0)
    ok =
        backend.WriteLFB(1, 0, 0, 1, 1, 2, 0, &green565, nullptr, chromaConfig);
    REQUIRE(ok == true);

    // Verify pixel remains Blue (write discarded)
    backend.ReadLFB(1, 0, 0, 1, 1, 4, &pixel);
    REQUIRE(pixel == 0xFF0000FF);

    // 2. Alpha Blending test: Write Green (0x07E0) with 50% constant alpha
    // blending
    GlideWrapper::LfbPipelineConfig blendConfig;
    blendConfig.pixelPipeline = true;
    blendConfig.chromakeyEnabled = false;
    blendConfig.constantAlpha = 128;  // ~50%
    blendConfig.rgbSrcBlend = 1;      // GR_BLEND_SRC_ALPHA (1 in Glide enum)
    blendConfig.rgbDstBlend = 5;      // GR_BLEND_ONE_MINUS_SRC_ALPHA

    ok = backend.WriteLFB(1, 0, 0, 1, 1, 2, 0, &green565, nullptr, blendConfig);
    REQUIRE(ok == true);

    // Verify blended color: Green (0, 255, 0) blended 50/50 with Blue (0, 0,
    // 255) R = 0 G = 255 * (128.0f/255.0f) = 128 B = 255 * (127.0f/255.0f) =
    // 127
    backend.ReadLFB(1, 0, 0, 1, 1, 4, &pixel);
    uint8_t r = (pixel >> 16) & 0xFF;
    uint8_t g = (pixel >> 8) & 0xFF;
    uint8_t b = pixel & 0xFF;

    REQUIRE(r == 0);
    REQUIRE(g >= 127);
    REQUIRE(g <= 129);
    REQUIRE(b >= 126);
    REQUIRE(b <= 128);
  }
  }

  SECTION("PALETTE6666 unpacking & swizzling") {
  auto& tm = GlideWrapper::TextureManager::GetInstance();
  tm.Reset();

  SECTION("Authentic ARGB8888 -> A6R6G6B6 quantization with bit replication") {
    auto expand6666 = [](uint32_t val) -> uint32_t {
      const uint32_t a6 = (val >> 26) & 0x3Fu;
      const uint32_t r6 = (val >> 18) & 0x3Fu;
      const uint32_t g6 = (val >> 10) & 0x3Fu;
      const uint32_t b6 = (val >> 2) & 0x3Fu;
      return (((a6 << 2) | (a6 >> 4)) << 24) |
             (((r6 << 2) | (r6 >> 4)) << 16) |
             (((g6 << 2) | (g6 >> 4)) << 8) |
             ((b6 << 2) | (b6 >> 4));
    };
    CHECK(expand6666(0x00FFFFFFu) == 0x00FFFFFFu);  // Transparent white glyph bg
    CHECK(expand6666(0xFCFFFFFCu) == 0xFFFFFFFFu);  // Opaque white max 6-bit
    CHECK(expand6666(0xFFA8542Cu) == 0xFFAA552Cu);  // 6-bit LSB replication
    CHECK(expand6666(0x00000000u) == 0x00000000u);  // Transparent black
  }

  SECTION("Download PALETTE6666 table and swizzle GR_TEXFMT_P_8_6666 texture") {
    std::vector<uint8_t> rawIndices = {0, 1, 2, 1, 1, 0, 2, 0,
                                       0, 1, 0, 1, 1, 0, 1, 2};

    bool dl_ok =
        tm.DownloadMipMap(0, 0x00010000, 6, 6, 3, 6, rawIndices.data());
    REQUIRE(dl_ok == true);

    auto* tex = tm.GetTexture(0, 0x00010000);
    REQUIRE(tex != nullptr);
    CHECK(tex->isPaletted == true);
    CHECK(tex->format == 6);

    REQUIRE(tex->swizzledMipLevels.size() == 1);
    CHECK(tex->swizzledMipLevels[0][0] == 0xFF000000);
    CHECK(tex->swizzledMipLevels[0][1] == 0xFF010101);

    // 3dfx Glide 3.x GR_TEXTABLE_PALETTE_6666_EXT passes standard 32-bit
    // ARGB8888 (0xAARRGGBB) entries; hardware keeps top 6 bits per channel.
    std::vector<uint32_t> mockPalette(256, 0);
    mockPalette[0] = 0xFFFF0000u;  // Opaque red
    mockPalette[1] = 0xFF00FF00u;  // Opaque green
    mockPalette[2] = 0x00FFFFFFu;  // Fully transparent white (alpha=0!)

    bool tbl_ok = tm.DownloadTable(0, 3, mockPalette.data());
    REQUIRE(tbl_ok == true);

    CHECK(tex->swizzledMipLevels[0][0] == 0xFFFF0000u);
    CHECK(tex->swizzledMipLevels[0][1] == 0xFF00FF00u);
    CHECK(tex->swizzledMipLevels[0][2] == 0x00FFFFFFu);
    CHECK(tex->swizzledMipLevels[0][4] == 0xFF00FF00u);
  }
  }

  SECTION("DownloadMipMapPartial auto-allocation & tight VRAM packing") {
  auto& tm = GlideWrapper::TextureManager::GetInstance();
  tm.Reset();

  // Internal LOD 2 = 64x64, aspect 3 = 1x1, format 0xa = GR_TEXFMT_RGB_565 (2 bpp).
  constexpr uint32_t kWidth = 64u;
  constexpr int32_t kLod64 = 2;
  constexpr int32_t kLod32 = 3;
  constexpr uint32_t kAspect1x1 = 3u;
  constexpr uint32_t kFmtRgb565 = 0xau;
  constexpr uint32_t kRows = 4u;
  constexpr uint32_t kAddrA = 0x5560u;
  constexpr uint32_t kCompactBytes = kWidth * kRows * 2u;  // 512 bytes
  constexpr uint32_t kAddrB = kAddrA + kCompactBytes;      // 0x5760

  SECTION("Auto-allocates without prior DownloadMipMap and keeps tight neighbors") {
    std::vector<uint16_t> redRows(kWidth * kRows, 0xF800u);   // Pure red
    std::vector<uint16_t> blueRows(kWidth * kRows, 0x001Fu);  // Pure blue

    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod64, kLod64, kAspect1x1,
                                     kFmtRgb565, redRows.data(), 0,
                                     static_cast<int>(kRows)));
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrB, kLod64, kLod64, kAspect1x1,
                                     kFmtRgb565, blueRows.data(), 0,
                                     static_cast<int>(kRows)));

    // Both tightly-packed neighbors must stay resident (not falsely evicted by
    // inflating allocatedByteSize to full 64x64 = 8192 bytes).
    auto* texA = tm.GetTexture(0, kAddrA);
    auto* texB = tm.GetTexture(0, kAddrB);
    REQUIRE(texA != nullptr);
    REQUIRE(texB != nullptr);
    CHECK(texA->allocatedByteSize == kCompactBytes);
    CHECK(texB->allocatedByteSize == kCompactBytes);
    CHECK((texA->swizzledMipLevels[0][0] & 0x00FF0000u) == 0x00FF0000u);
    CHECK((texA->swizzledMipLevels[0][0] & 0x000000FFu) == 0x00000000u);
    CHECK((texB->swizzledMipLevels[0][0] & 0x000000FFu) == 0x000000FFu);
    CHECK((texB->swizzledMipLevels[0][0] & 0x00FF0000u) == 0x00000000u);

    // Extending texA to rows [4..8) grows footprint from 512 -> 1024 bytes,
    // which overlaps kAddrB and must evict texB cleanly while keeping rows 0..3.
    std::vector<uint16_t> greenRows(kWidth * kRows, 0x07E0u);  // Pure green
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod64, kLod64, kAspect1x1,
                                     kFmtRgb565, greenRows.data(),
                                     static_cast<int>(kRows),
                                     static_cast<int>(kRows * 2u)));
    CHECK(tm.GetTexture(0, kAddrB) == nullptr);
    texA = tm.GetTexture(0, kAddrA);
    REQUIRE(texA != nullptr);
    CHECK(texA->allocatedByteSize == kCompactBytes * 2u);
    CHECK((texA->swizzledMipLevels[0][0] & 0x00FF0000u) == 0x00FF0000u);
    CHECK((texA->swizzledMipLevels[0][kWidth * kRows] & 0x0000FF00u) ==
          0x0000FF00u);
  }

  SECTION("Expands mip chain when coarser LOD streams in via partial download") {
    std::vector<uint16_t> redRows(kWidth * kRows, 0xF800u);
    std::vector<uint16_t> blueMip(32u * 2u, 0x001Fu);
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod64, kLod64, kAspect1x1,
                                     kFmtRgb565, redRows.data(), 0,
                                     static_cast<int>(kRows)));
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod32, kLod64, kAspect1x1,
                                     kFmtRgb565, blueMip.data(), 0, 2));
    auto* tex = tm.GetTexture(0, kAddrA);
    REQUIRE(tex != nullptr);
    REQUIRE(tex->swizzledMipLevels.size() == 2u);
    CHECK(tex->largeLod == kLod64);
    CHECK(tex->smallLod == kLod32);
    CHECK((tex->swizzledMipLevels[0][0] & 0x00FF0000u) == 0x00FF0000u);
    CHECK((tex->swizzledMipLevels[1][0] & 0x000000FFu) == 0x000000FFu);
  }

  SECTION("Replaces stale entry when format changes at same startAddress") {
    std::vector<uint16_t> red565(kWidth * kRows, 0xF800u);
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod64, kLod64, kAspect1x1,
                                     kFmtRgb565, red565.data(), 0,
                                     static_cast<int>(kRows)));
    // Format 0xc = GR_TEXFMT_ARGB_4444
    std::vector<uint16_t> cyan4444(kWidth * kRows, 0xF0FFu);
    REQUIRE(tm.DownloadMipMapPartial(0, kAddrA, kLod64, kLod64, kAspect1x1,
                                     0xcu, cyan4444.data(), 0,
                                     static_cast<int>(kRows)));
    auto* tex = tm.GetTexture(0, kAddrA);
    REQUIRE(tex != nullptr);
    CHECK(tex->format == 0xcu);
    CHECK(tex->swizzledMipLevels[0][0] == 0xFF00FFFFu);
  }
  }

  SECTION("HashUtils: FNV-1a, MixBytes64 & HashCombine") {
    using namespace GlideWrapper::Hash;
    // Standard FNV-1a 64-bit empty & "foobar" test vectors
    CHECK(kFnv1aOffsetBasis64 == 0xCBF29CE484222325ULL);
    CHECK(kFnv1aPrime64 == 0x00000100000001B3ULL);
    CHECK(Fnv1aBytes64("", 0) == kFnv1aOffsetBasis64);
    const char* sample = "foobar";
    CHECK(Fnv1aBytes64(sample, 6) == 0x85944171F73967E8ULL);
    CHECK(NonZeroHash64(0ULL) == 1ULL);
    CHECK(NonZeroHash64(42ULL) == 42ULL);

    // MixBytes64 handles aligned 8-byte blocks + unaligned tails deterministically
    const uint8_t bufA[13] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
    uint8_t bufB[13] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14};
    const uint64_t hA = MixBytes64(kFnv1aOffsetBasis64, bufA, sizeof(bufA));
    const uint64_t hA2 = MixBytes64(kFnv1aOffsetBasis64, bufA, sizeof(bufA));
    const uint64_t hB = MixBytes64(kFnv1aOffsetBasis64, bufB, sizeof(bufB));
    CHECK(hA == hA2);
    CHECK(hA != hB);

    // HashCombine is deterministic and order-sensitive
    std::size_t s1 = 0, s2 = 0;
    HashCombine(s1, 10u);
    HashCombine(s1, 20u);
    HashCombine(s2, 20u);
    HashCombine(s2, 10u);
    CHECK(s1 != 0u);
    CHECK(s1 != s2);

    // GlideConstants ABI/hardware invariants
    CHECK(GlideWrapper::kUnboundTexAddress == 0xFFFFFFFFu);
    CHECK(GlideWrapper::kExtCombineActiveBit == 0x80000000u);
    CHECK(GlideWrapper::kLfbBufferFront == 0u);
    CHECK(GlideWrapper::kLfbBufferBack == 1u);
    CHECK(GlideWrapper::kLfbBufferAux == 2u);
    CHECK(GlideWrapper::kLfbSrcFmtZa16 == 0x0Fu);
    CHECK(GlideWrapper::kDepth24MaxU32 == 16777215u);
    CHECK(GlideWrapper::kRgbByteBroadcast * 0xABu == 0x00ABABABu);
    CHECK(GlideWrapper::kRgbaByteBroadcast * 0xCDu == 0xCDCDCDCDu);
  }

  SECTION("CpuLfbStaging::WritePixelsRegion extended blend factors & large-block parity") {
    using namespace GlideWrapper;
    auto checkClose = [](uint32_t actual, uint32_t expected) {
      for (int shift : {16, 8, 0}) {
        const int a = static_cast<int>((actual >> shift) & 0xFFu);
        const int e = static_cast<int>((expected >> shift) & 0xFFu);
        CHECK(std::abs(a - e) <= 1);
      }
    };

    // 1. (GR_BLEND_ZERO=0, GR_BLEND_PREFOG_COLOR=15): dst * srcRGB (modulate).
    {
      constexpr uint32_t kW = 640u;
      constexpr uint32_t kH = 6u;  // 3840 px (< 64000 OMP threshold)
      std::vector<uint32_t> fb(kW * kH, 0xFF80C040u);  // R=128, G=192, B=64
      // RGB565 ~(R=255, G=130, B=123): 0xF800 | (0x20 << 5) | 0x0F = 0xFC0F
      // With kExpand5[31]=255, kExpand6[32]=130, kExpand5[15]=123
      std::vector<uint16_t> src(kW * kH, 0xFC0Fu);
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.rgbSrcBlend = 0u;   // GR_BLEND_ZERO
      cfg.rgbDstBlend = 15u;  // GR_BLEND_PREFOG_COLOR

      const uint32_t mod = CpuLfbStaging::WritePixelsRegion(
          fb.data(), kW, kH, 0, 0, kW, kH, static_cast<int32_t>(kW * 2u), 0u,
          src.data(), nullptr, cfg, 1u);
      CHECK(mod == kW * kH);
      // Expected: R = 128 * 255/255 = 128, G = 192 * 130/255 = 98, B = 64 * 123/255 = 31
      checkClose(fb[0], 0xFF80621Fu);
      checkClose(fb[kW * kH - 1u], 0xFF80621Fu);
    }

    // 2. Large block (> 64000 px) under (0, 15) matches small strip identically
    // for both nullptr (GPU single-threaded default) and ThreadPool (Software).
    GlideWrapper::ThreadPool lfbPool(3);
    for (GlideWrapper::ThreadPool* pool :
         std::initializer_list<GlideWrapper::ThreadPool*>{nullptr, &lfbPool}) {
      CAPTURE(pool != nullptr);
      constexpr uint32_t kW = 640u;
      constexpr uint32_t kH = 120u;  // 76800 px (> 64000 parallel threshold)
      std::vector<uint32_t> fb(kW * kH, 0xFF80C040u);
      std::vector<uint16_t> src(kW * kH, 0xFC0Fu);
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.rgbSrcBlend = 0u;
      cfg.rgbDstBlend = 15u;

      const uint32_t mod = CpuLfbStaging::WritePixelsRegion(
          fb.data(), kW, kH, 0, 0, kW, kH, static_cast<int32_t>(kW * 2u), 0u,
          src.data(), nullptr, cfg, 1u, pool);
      CHECK(mod == kW * kH);
      checkClose(fb[0], 0xFF80621Fu);
      checkClose(fb[kW * (kH / 2u) + 320u], 0xFF80621Fu);
      checkClose(fb[kW * kH - 1u], 0xFF80621Fu);
    }

    // 2b. Full 640x480 RGB565 fast-path (!pixelPipeline) matches single-pixel reference.
    for (GlideWrapper::ThreadPool* pool :
         std::initializer_list<GlideWrapper::ThreadPool*>{nullptr, &lfbPool}) {
      CAPTURE(pool != nullptr);
      constexpr uint32_t kW = 640u;
      constexpr uint32_t kH = 480u;
      uint32_t refPx = 0u;
      uint16_t sample565 = 0xFC0Fu;
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = false;
      CHECK(CpuLfbStaging::WritePixelsRegion(&refPx, 1u, 1u, 0u, 0u, 1u, 1u, 2,
                                             0u, &sample565, nullptr, cfg,
                                             1u, pool) == 1u);

      std::vector<uint32_t> fb(static_cast<size_t>(kW) * kH, 0u);
      std::vector<uint16_t> src(static_cast<size_t>(kW) * kH, sample565);
      const uint32_t mod = CpuLfbStaging::WritePixelsRegion(
          fb.data(), kW, kH, 0u, 0u, kW, kH, static_cast<int32_t>(kW * 2u),
          0u, src.data(), nullptr, cfg, 1u, pool);
      CHECK(mod == kW * kH);
      CHECK(fb[0] == refPx);
      CHECK(fb[static_cast<size_t>(kW) * (kH / 2u) + 321u] == refPx);
      CHECK(fb[static_cast<size_t>(kW) * kH - 1u] == refPx);
    }

    // 3. (GR_BLEND_ALPHA_SATURATE=15, GR_BLEND_ZERO=0): min(srcA, 1 - dstA) * srcRGB
    {
      uint32_t fb = 0x80FFFFFFu;  // dstA = 128 -> 1 - dstA = 127/255
      uint16_t src = 0xFFFFu;     // white RGB565 (255, 255, 255)
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.constantAlpha = 255u;
      cfg.rgbSrcBlend = 15u;  // GR_BLEND_ALPHA_SATURATE
      cfg.rgbDstBlend = 0u;   // GR_BLEND_ZERO
      CHECK(CpuLfbStaging::WritePixelsRegion(&fb, 1, 1, 0, 0, 1, 1, 2, 0u, &src,
                                             nullptr, cfg, 1u) == 1u);
      checkClose(fb, 0xFF7F7F7Fu);
    }

    // 4. (GR_BLEND_SAME_COLOR_EXT=8, GR_BLEND_ZERO=0): src * src
    {
      uint32_t fb = 0xFF102030u;
      uint16_t src = 0x8410u;  // (r5=16, g6=32, b5=16)
      // 3dfx bit replication: kExpand5[16]=132, kExpand6[32]=130, kExpand5[16]=132
      // (132*132)/255 = 68 (0x44), (130*130)/255 = 66 (0x42)
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.rgbSrcBlend = 8u;  // GR_BLEND_SAME_COLOR_EXT
      cfg.rgbDstBlend = 0u;  // GR_BLEND_ZERO
      CHECK(CpuLfbStaging::WritePixelsRegion(&fb, 1, 1, 0, 0, 1, 1, 2, 0u, &src,
                                             nullptr, cfg, 1u) == 1u);
      checkClose(fb, 0xFF444244u);
    }

    // 5. (GR_BLEND_ZERO=0, GR_BLEND_ONE_MINUS_SAME_COLOR_EXT=9): dst * (1 - dst)
    {
      uint32_t fb = 0xFF8040C0u;  // R=128 (0.502), G=64 (0.251), B=192 (0.753)
      // R*(1-R)=64, G*(1-G)=48, B*(1-B)=48
      uint16_t src = 0xFFFFu;
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.rgbSrcBlend = 0u;
      cfg.rgbDstBlend = 9u;  // GR_BLEND_ONE_MINUS_SAME_COLOR_EXT
      CHECK(CpuLfbStaging::WritePixelsRegion(&fb, 1, 1, 0, 0, 1, 1, 2, 0u, &src,
                                             nullptr, cfg, 1u) == 1u);
      checkClose(fb, 0xFF403030u);
    }
  }

  SECTION("CpuLfbStaging::ReadRegionWithOverlay lazy coherence across all blend modes") {
    using namespace GlideWrapper;
    auto checkClose = [](uint32_t actual, uint32_t expected) {
      for (int shift : {16, 8, 0}) {
        const int a = static_cast<int>((actual >> shift) & 0xFFu);
        const int e = static_cast<int>((expected >> shift) & 0xFFu);
        CHECK(std::abs(a - e) <= 1);
      }
    };

    constexpr uint32_t kW = 32u;
    constexpr uint32_t kH = 32u;
    CpuLfbStaging staging;
    staging.Configure(kW, kH, /*allocateEagerly=*/false);

    uint32_t* base =
        reinterpret_cast<uint32_t*>(staging.PrepareBufferForGpuReadback(1u));
    REQUIRE(base != nullptr);
    std::fill_n(base, static_cast<size_t>(kW) * kH, 0xFF50A060u);

    // 1. Clean overlay fast path.
    {
      uint32_t px = 0u;
      CHECK(staging.ReadRegionWithOverlay(1u, 4u, 4u, 1u, 1u, 4u, &px));
      CHECK(px == 0xFF50A060u);
    }

    // 2. Opaque AlphaOver at row 8 (both 32-bit and 16-bit RGB565 reads),
    // plus non-overlapping read at row 20 fast path and alpha=0 passthrough.
    {
      LfbPipelineConfig cfg{};
      uint16_t red565 = 0xF800u;
      REQUIRE(staging.WriteOverlayLFB(1u, 10u, 8u, 1u, 1u, 2, 0u, &red565,
                                      nullptr, cfg, 0u));

      // Non-overlapping row 20 stays untouched base color.
      uint32_t untouched32 = 0u;
      CHECK(staging.ReadRegionWithOverlay(1u, 10u, 20u, 1u, 1u, 4u, &untouched32));
      CHECK(untouched32 == 0xFF50A060u);

      // Untouched column on dirty row 8 (alpha == 0 in overlay) keeps base.
      uint32_t sameRowPassthrough = 0u;
      CHECK(staging.ReadRegionWithOverlay(1u, 4u, 8u, 1u, 1u, 4u,
                                          &sameRowPassthrough));
      CHECK(sameRowPassthrough == 0xFF50A060u);

      // Overlaid pixel (32-bit and 16-bit RGB565) reflects overlay twice without
      // mutating base.
      for (int pass = 0; pass < 2; ++pass) {
        uint32_t out32 = 0u;
        uint16_t out16 = 0u;
        CHECK(staging.ReadRegionWithOverlay(1u, 10u, 8u, 1u, 1u, 4u, &out32));
        CHECK(staging.ReadRegionWithOverlay(1u, 10u, 8u, 1u, 1u, 2u, &out16));
        CHECK(out32 == 0xFFFF0000u);
        CHECK(out16 == 0xF800u);
      }
      staging.ClearOverlay(1u);
    }

    // 3. Translucent AlphaOver, Additive, Multiply, Screen + External buffer.
    struct BlendCase {
      uint32_t srcBlend;
      uint32_t dstBlend;
      uint32_t expectedRgb;
    };
    const BlendCase cases[] = {
        {1u, 5u, 0xFF6A9172u},   // AlphaOver (SRC_ALPHA=128): ~(106, 145, 114)
        {4u, 4u, 0xFFD3FFE3u},   // Additive (ONE, ONE): ~(211, 255, 227)
        {0u, 2u, 0xFF295231u},   // Multiply (ZERO, SRC_COLOR): ~(41, 82, 49)
        {4u, 6u, 0xFFAAD1B2u},   // Screen (ONE, 1-SRC_COLOR): ~(170, 209, 178)
    };
    std::vector<uint32_t> extBuf(static_cast<size_t>(kW) * kH, 0xFF50A060u);
    for (const auto& c : cases) {
      LfbPipelineConfig cfg{};
      cfg.pixelPipeline = true;
      cfg.constantAlpha = 128u;
      cfg.rgbSrcBlend = c.srcBlend;
      cfg.rgbDstBlend = c.dstBlend;
      const uint16_t src565 = 0x8410u;
      REQUIRE(staging.WriteOverlayLFB(1u, 6u, 6u, 1u, 1u, 2, 0u, &src565,
                                      nullptr, cfg, 0u));

      // Calling twice must produce the same result (base buffer not mutated).
      uint32_t outInternal1 = 0u, outInternal2 = 0u, outExternal = 0u;
      CHECK(staging.ReadRegionWithOverlay(1u, 6u, 6u, 1u, 1u, 4u, &outInternal1));
      CHECK(staging.ReadRegionWithOverlay(1u, 6u, 6u, 1u, 1u, 4u, &outInternal2));
      CHECK(staging.ReadRegionFromExternalWithOverlay(1u, extBuf.data(), 6u, 6u,
                                                      1u, 1u, 4u, &outExternal));
      CHECK(outInternal1 == outInternal2);
      CHECK(outInternal1 == outExternal);
      checkClose(outInternal1, c.expectedRgb);
      CHECK(base[6u * kW + 6u] == 0xFF50A060u);
      staging.ClearOverlay(1u);
    }
  }

  SECTION("DOS CMOS RTC decode, rollover, and virtual clock drift detection") {
    // 24h BCD mode (status_b = 0x02): 23:59:55 -> 86395 s
    CHECK(gtool_cmos_decode_time_sec(0x55u, 0x59u, 0x23u, 0x02u) == 86395);
    // 24h binary mode (status_b = 0x06): 14:05:09 -> 50709 s
    CHECK(gtool_cmos_decode_time_sec(9u, 5u, 14u, 0x06u) == 50709);
    // 12h BCD mode (status_b = 0x00): 12:00:05 AM -> 5 s, 12:00:05 PM -> 43205 s,
    // 03:15:30 PM -> 54930 s
    CHECK(gtool_cmos_decode_time_sec(0x05u, 0x00u, 0x12u, 0x00u) == 5);
    CHECK(gtool_cmos_decode_time_sec(0x05u, 0x00u, 0x92u, 0x00u) == 43205);
    CHECK(gtool_cmos_decode_time_sec(0x30u, 0x15u, 0x83u, 0x00u) == 54930);
    // Invalid RTC fields return -1
    CHECK(gtool_cmos_decode_time_sec(0x60u, 0x00u, 0x00u, 0x02u) == -1);
    CHECK(gtool_cmos_decode_time_sec(0x00u, 0x00u, 0x24u, 0x02u) == -1);

    // Midnight rollover & error propagation
    CHECK(gtool_cmos_delta_sec(86395, 5) == 10);
    CHECK(gtool_cmos_delta_sec(100, 105) == 5);
    CHECK(gtool_cmos_delta_sec(-1, 105) == -1);
    CHECK(gtool_cmos_delta_sec(100, -1) == -1);

    // Quantization noise (5.0s PIT vs 4s/5s/6s CMOS wall clock) -> 0 (no drift)
    double ratio = 0.0;
    CHECK(gtool_check_clock_drift(5.0, 4, &ratio) == 0);
    CHECK(gtool_check_clock_drift(5.0, 5, &ratio) == 0);
    CHECK(gtool_check_clock_drift(5.0, 6, &ratio) == 0);
    // Short run -> ignore 1s quantization
    CHECK(gtool_check_clock_drift(0.5, 2, &ratio) == 0);
    // Slow emulated PIT clock (5.0s virtual took 35s wall) -> +1 (reported FPS high)
    CHECK(gtool_check_clock_drift(5.0, 35, &ratio) == 1);
    CHECK(ratio == 7.0);
    // Fast emulated PIT clock (5.0s virtual took 2s wall) -> -1 (reported FPS low)
    CHECK(gtool_check_clock_drift(5.0, 2, &ratio) == -1);
    CHECK(ratio == 0.4);
  }

  SECTION("Vulkan SlabFreeList alignment, splitting, and coalescing") {
    GlideWrapper::SlabFreeList slab(65536u);
    CHECK(slab.Capacity() == 65536u);
    CHECK(slab.UsedBytes() == 0u);
    CHECK(slab.FreeBytes() == 65536u);
    CHECK(slab.FreeBlockCount() == 1u);
    CHECK(slab.LargestFreeBlock() == 65536u);

    uint64_t offA = 999u, offB = 999u, offC = 999u, offD = 999u;
    REQUIRE(slab.Allocate(1000u, 256u, offA));
    CHECK(offA == 0u);
    CHECK(slab.UsedBytes() == 1000u);

    // Alignment 4096 after offset 1000 must leave prefix [1000, 4096) free.
    REQUIRE(slab.Allocate(4096u, 4096u, offB));
    CHECK(offB == 4096u);
    CHECK((offB % 4096u) == 0u);
    CHECK(slab.UsedBytes() == 5096u);

    // A small 1024-byte aligned-to-256 request should fit inside the prefix
    // best-fit block [1000, 4096) at aligned offset 1024.
    REQUIRE(slab.Allocate(1024u, 256u, offC));
    CHECK(offC == 1024u);
    CHECK(slab.UsedBytes() == 6120u);

    // Oversized allocation fails cleanly without altering accounting.
    CHECK_FALSE(slab.Allocate(65536u, 4096u, offD));
    CHECK_FALSE(slab.Allocate(0u, 256u, offD));
    CHECK(slab.UsedBytes() == 6120u);

    // Freeing all three in non-allocation order coalesces back to 1 block.
    CHECK(slab.Free(offB, 4096u));
    CHECK(slab.Free(offA, 1000u));
    CHECK(slab.Free(offC, 1024u));
    CHECK(slab.IsEmpty());
    CHECK(slab.UsedBytes() == 0u);
    CHECK(slab.FreeBlockCount() == 1u);
    CHECK(slab.LargestFreeBlock() == 65536u);
  }

  SECTION("TextureManager shared raw mip cache and O(log N) overlap eviction") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    auto& bm = GlideWrapper::BackendManager::GetInstance();
    struct ScopedTmBackend {
      GlideWrapper::TextureManager& tmRef;
      GlideWrapper::BackendManager& bmRef;
      ~ScopedTmBackend() {
        tmRef.Reset();
        bmRef.ShutdownBackend();
      }
    } guard{tm, bm};

    tm.Reset();
    GlideWrapper::WrapperConfig cfg{};
    cfg.backend = "software";
    cfg.forceNoWindow = true;
    cfg.maxFps = 0.0;
    REQUIRE(bm.EstablishBackend(cfg));
    REQUIRE(bm.AttachWindowWithFallback(cfg, nullptr, 64u, 64u, true));

    // Use bit-exact A6R6G6B6-representable palette colors (0xFF / 0x00).
    uint32_t palA[256]{};
    uint32_t palB[256]{};
    palA[1] = 0xFFFF0000u;  // Pure Red
    palA[2] = 0xFF00FF00u;  // Pure Green
    palB[1] = 0xFF00FFFFu;  // Pure Cyan
    palB[2] = 0xFF0000FFu;  // Pure Blue
    REQUIRE(tm.DownloadTable(0u, 2u, palA));  // GR_TEXTABLE_PALETTE

    // Internal LOD 3 = 32x32, aspect 3 = 1x1, format 0x5 = P_8 (1024 bytes).
    std::vector<uint8_t> p8Idx1(32u * 32u, 1u);
    std::vector<uint8_t> p8Idx2Row(32u, 2u);
    constexpr uint32_t kAddrA = 0x10000u;
    constexpr uint32_t kAddrB = 0x20000u;
    constexpr uint32_t kAddrC = 0x30000u;

    const uint64_t skippedBefore = tm.GetSkippedCpuDecodeCount();
    REQUIRE(tm.DownloadMipMap(0u, kAddrA, 3, 3, 3u, 0x5u, p8Idx1.data()));
    REQUIRE(tm.DownloadMipMap(0u, kAddrB, 3, 3, 3u, 0x5u, p8Idx1.data()));
    REQUIRE(tm.DownloadMipMap(0u, kAddrC, 3, 3, 3u, 0x5u, p8Idx1.data()));
    CHECK(tm.GetSkippedCpuDecodeCount() >= skippedBefore + 2u);

    // Swap palette -> lazy materialization on kAddrB + partial overwrite must
    // leave kAddrC intact with the new palette's index-1 color.
    REQUIRE(tm.DownloadTable(0u, 2u, palB));
    REQUIRE(tm.DownloadMipMapPartial(0u, kAddrB, 3, 3, 3u, 0x5u,
                                     p8Idx2Row.data(), 0, 1));
    auto* texB = tm.GetTexture(0u, kAddrB);
    auto* texC = tm.GetTexture(0u, kAddrC);
    REQUIRE(texB != nullptr);
    REQUIRE(texC != nullptr);
    CHECK(texB->swizzledMipLevels[0][0] == 0xFF0000FFu);  // palB[2] Blue
    CHECK(texC->swizzledMipLevels[0][0] == 0xFF00FFFFu);  // palB[1] Cyan

    // Uncompressed RGB565 (0xau) lazy decode on backend-cache hit + O(log N)
    // overlap eviction across preceding, interior, trailing, and disjoint keys.
    std::vector<uint16_t> red565(32u * 32u, 0xF800u);     // 2048 B
    std::vector<uint16_t> big64x32(64u * 32u, 0x07E0u);   // 4096 B (aspect 2)
    REQUIRE(tm.DownloadMipMap(0u, 0x40000u, 3, 3, 3u, 0xau, red565.data()));
    REQUIRE(tm.DownloadMipMap(0u, 0x40800u, 3, 3, 3u, 0xau, red565.data()));
    REQUIRE(tm.DownloadMipMap(0u, 0x41000u, 3, 3, 3u, 0xau, red565.data()));
    REQUIRE(tm.DownloadMipMap(0u, 0x42000u, 3, 3, 3u, 0xau, red565.data()));

    // Check lazy uncompressed materialization before overlapping overwrite
    auto* preOverlap = tm.GetTexture(0u, 0x40800u);
    REQUIRE(preOverlap != nullptr);
    CHECK((preOverlap->swizzledMipLevels[0][0] & 0x00FF0000u) == 0x00FF0000u);

    // Interval [0x40400, 0x41400) overlaps 0x40000 (predecessor), 0x40800
    // (interior), and 0x41000 (trailing), while sparing disjoint 0x42000.
    REQUIRE(tm.DownloadMipMap(0u, 0x40400u, 2, 2, 2u, 0xau, big64x32.data()));
    CHECK(tm.GetTexture(0u, 0x40000u) == nullptr);
    CHECK(tm.GetTexture(0u, 0x40800u) == nullptr);
    CHECK(tm.GetTexture(0u, 0x41000u) == nullptr);
    CHECK(tm.GetTexture(0u, 0x40400u) != nullptr);
    CHECK(tm.GetTexture(0u, 0x42000u) != nullptr);
  }

  SECTION(
      "Deferred paletted bind avoids spurious reswizzle when grTexSource "
      "precedes grTexDownloadTable") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    auto& bm = GlideWrapper::BackendManager::GetInstance();
    auto& tel = GlideWrapper::TelemetryManager::GetInstance();
    struct ScopedTmBackend {
      GlideWrapper::TextureManager& tmRef;
      GlideWrapper::BackendManager& bmRef;
      ~ScopedTmBackend() {
        tmRef.Reset();
        bmRef.ShutdownBackend();
      }
    } guard{tm, bm};

    tm.Reset();
    tel.Reset();

    GlideWrapper::WrapperConfig cfg{};
    cfg.backend = "software";
    cfg.forceNoWindow = true;
    cfg.maxFps = 0.0;
    REQUIRE(bm.EstablishBackend(cfg));
    REQUIRE(bm.AttachWindowWithFallback(cfg, nullptr, 64u, 64u, true));

    uint32_t palA[256]{};
    uint32_t palB[256]{};
    palA[1] = 0xFFFF0000u;  // Pure Red
    palB[1] = 0xFF0000FFu;  // Pure Blue

    std::vector<uint8_t> p8A(32u * 32u, 1u);
    std::vector<uint8_t> p8B(32u * 32u, 1u);
    p8B[0] = 2u;  // Distinct raw payload hash from p8A
    palB[2] = 0xFF00FF00u;

    constexpr uint32_t kAddrA = 0x10000u;
    constexpr uint32_t kAddrB = 0x20000u;
    REQUIRE(tm.DownloadMipMap(1u, kAddrA, 3, 3, 3u, 0x5u, p8A.data()));
    REQUIRE(tm.DownloadMipMap(1u, kAddrB, 3, 3, 3u, 0x5u, p8B.data()));

    // First draw of each texture in Unreal GlideDrv order:
    // grTexSource(tex) -> grTexDownloadTable(pal) -> draw (SyncBoundTextures).
    tm.PrepareTextureForBind(1u, kAddrA);
    REQUIRE(tm.DownloadTable(1u, 2u, palA));
    tm.SyncBoundTextures();

    tm.PrepareTextureForBind(1u, kAddrB);
    REQUIRE(tm.DownloadTable(1u, 2u, palB));
    tm.SyncBoundTextures();

    // Flush initial upload counts into a completed frame.
    tel.OnFrameComplete(1000, 1000, 0, 60.0f);
    CHECK(tel.GetLastFrameMetrics().texUploads == 2u);

    // Subsequent alternating binds must NOT reswizzle/upload with the previous
    // texture's palette during PrepareTextureForBind().
    for (int i = 0; i < 6; ++i) {
      tm.PrepareTextureForBind(1u, kAddrA);
      REQUIRE(tm.DownloadTable(1u, 2u, palA));
      tm.SyncBoundTextures();

      tm.PrepareTextureForBind(1u, kAddrB);
      REQUIRE(tm.DownloadTable(1u, 2u, palB));
      tm.SyncBoundTextures();
    }

    tel.OnFrameComplete(1000, 1000, 0, 60.0f);
    CHECK(tel.GetLastFrameMetrics().texUploads == 0u);

    // Final synced texture (kAddrB with palB) must have exact palB pixels.
    auto* texB = tm.GetTexture(1u, kAddrB);
    REQUIRE(texB != nullptr);
    REQUIRE(!texB->swizzledMipLevels.empty());
    CHECK(texB->swizzledMipLevels[0][0] == 0xFF00FF00u);  // palB[2]
    CHECK(texB->swizzledMipLevels[0][1] == 0xFF0000FFu);  // palB[1]
  }

  SECTION("Multibase deferred resolution, even/odd parity isolation, and composite cache") {
    using namespace GlideWrapper;
    auto& tm = TextureManager::GetInstance();
    auto& bm = BackendManager::GetInstance();
    auto& tel = TelemetryManager::GetInstance();
    struct Guard {
      BackendManager& bmRef;
      TextureManager& tmRef;
      ~Guard() {
        tmRef.Reset();
        bmRef.ShutdownBackend();
      }
    } guard{bm, tm};

    tm.Reset();
    tel.Reset();
    WrapperConfig cfg{};
    cfg.backend = "software";
    cfg.forceNoWindow = true;
    cfg.maxFps = 0.0;
    REQUIRE(bm.EstablishBackend(cfg));
    REQUIRE(bm.AttachWindowWithFallback(cfg, nullptr, 64u, 64u, true));

    // RGB565 solid mip levels at distinct non-contiguous addresses:
    //   0x10000: 256x256 RED   (0xF800 -> ARGB 0xFFFF0000)
    //   0x40000: 128x128 GREEN (0x07E0 -> ARGB 0xFF00FF00)
    //   0x60000: 256x256 BLUE  (0x001F -> ARGB 0xFF0000FF)
    //   0x90000: 128x128 WHITE (0xFFFF -> ARGB 0xFFFFFFFF)
    std::vector<uint16_t> red256(256u * 256u, 0xF800u);
    std::vector<uint16_t> green128(128u * 128u, 0x07E0u);
    std::vector<uint16_t> blue256(256u * 256u, 0x001Fu);
    std::vector<uint16_t> white128(128u * 128u, 0xFFFFu);

    constexpr uint32_t kRed256 = 0x10000u;
    constexpr uint32_t kGreen128 = 0x40000u;
    constexpr uint32_t kBlue256 = 0x60000u;
    constexpr uint32_t kWhite128 = 0x90000u;
    constexpr uint32_t kFmtRgb565 = 0xAu;
    constexpr uint32_t kAspect1x1 = 3u;

    REQUIRE(tm.DownloadMipMap(0u, kRed256, 0, 0, kAspect1x1, kFmtRgb565,
                              red256.data()));
    REQUIRE(tm.DownloadMipMap(0u, kGreen128, 1, 1, kAspect1x1, kFmtRgb565,
                              green128.data()));
    REQUIRE(tm.DownloadMipMap(0u, kBlue256, 0, 0, kAspect1x1, kFmtRgb565,
                              blue256.data()));
    REQUIRE(tm.DownloadMipMap(0u, kWhite128, 1, 1, kAspect1x1, kFmtRgb565,
                              white128.data()));

    tm.SetMultibase(0u, true);

    // 1. Powerslide call order: grTexSource BEFORE grTexMultibaseAddress.
    REQUIRE(tm.RecordTexSource(0u, kRed256, 0, 1, kAspect1x1, kFmtRgb565, 3u));
    tm.SetMultibaseAddress(0u, 3u, kRed256);    // canonical 3 = GR_TEXBASE_256
    tm.SetMultibaseAddress(0u, 2u, kGreen128);  // canonical 2 = GR_TEXBASE_128

    uint32_t compA = 0xFFFFFFFFu;
    REQUIRE(tm.ResolvePendingMultibase(0u, compA));
    CHECK(compA >= TextureManager::kMultibaseCompositeBase);
    auto* texA = tm.GetTexture(0u, compA);
    REQUIRE(texA != nullptr);
    REQUIRE(texA->swizzledMipLevels.size() == 2u);
    CHECK(texA->swizzledMipLevels[0][0] == 0xFFFF0000u);  // LOD 256 = RED
    CHECK(texA->swizzledMipLevels[1][0] == 0xFF00FF00u);  // LOD 128 = GREEN

    // 2. Switch to a second multibase combination via post-grTexSource updates.
    REQUIRE(tm.RecordTexSource(0u, kBlue256, 0, 1, kAspect1x1, kFmtRgb565, 3u));
    tm.SetMultibaseAddress(0u, 3u, kBlue256);
    tm.SetMultibaseAddress(0u, 2u, kWhite128);

    uint32_t compB = 0xFFFFFFFFu;
    REQUIRE(tm.ResolvePendingMultibase(0u, compB));
    CHECK(compB != compA);
    auto* texB = tm.GetTexture(0u, compB);
    REQUIRE(texB != nullptr);
    REQUIRE(texB->swizzledMipLevels.size() == 2u);
    CHECK(texB->swizzledMipLevels[0][0] == 0xFF0000FFu);  // LOD 256 = BLUE
    CHECK(texB->swizzledMipLevels[1][0] == 0xFFFFFFFFu);  // LOD 128 = WHITE

    // 3. Composite cache hit: alternating between A and B uploads 0 textures.
    tel.OnFrameComplete(1000, 1000, 0, 60.0f);
    for (int i = 0; i < 4; ++i) {
      REQUIRE(tm.RecordTexSource(0u, kRed256, 0, 1, kAspect1x1, kFmtRgb565, 3u));
      tm.SetMultibaseAddress(0u, 3u, kRed256);
      tm.SetMultibaseAddress(0u, 2u, kGreen128);
      uint32_t hitA = 0xFFFFFFFFu;
      REQUIRE(tm.ResolvePendingMultibase(0u, hitA));
      CHECK(hitA == compA);

      REQUIRE(tm.RecordTexSource(0u, kBlue256, 0, 1, kAspect1x1, kFmtRgb565, 3u));
      tm.SetMultibaseAddress(0u, 3u, kBlue256);
      tm.SetMultibaseAddress(0u, 2u, kWhite128);
      uint32_t hitB = 0xFFFFFFFFu;
      REQUIRE(tm.ResolvePendingMultibase(0u, hitB));
      CHECK(hitB == compB);
    }
    tel.OnFrameComplete(1000, 1000, 0, 60.0f);
    CHECK(tel.GetLastFrameMetrics().texUploads == 0u);

    // 4. Even/odd parity isolation: with multibaseAddr[3] still holding stale
    // kBlue256, binding evenOdd=ODD (2) and updating ONLY GR_TEXBASE_128 to
    // kGreen128 must NOT leak kBlue256 into LOD 256 (it upsamples LOD 128).
    REQUIRE(tm.RecordTexSource(0u, kRed256, 0, 1, kAspect1x1, kFmtRgb565, 2u));
    tm.SetMultibaseAddress(0u, 2u, kGreen128);
    uint32_t compOdd = 0xFFFFFFFFu;
    REQUIRE(tm.ResolvePendingMultibase(0u, compOdd));
    auto* texOdd = tm.GetTexture(0u, compOdd);
    REQUIRE(texOdd != nullptr);
    REQUIRE(texOdd->swizzledMipLevels.size() == 2u);
    CHECK(texOdd->swizzledMipLevels[0][0] == 0xFF00FF00u);  // upsampled GREEN, not stale BLUE
    CHECK(texOdd->swizzledMipLevels[1][0] == 0xFF00FF00u);  // LOD 128 = GREEN
  }

  SECTION("TextureManager grTexSource same-bpp format reinterpretation (RGB_565 -> ARGB_1555)") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.Reset();

    constexpr uint32_t kAspect1x1 = 3u;
    constexpr uint32_t kFmtRgb565 = 0xau;
    constexpr uint32_t kFmtArgb1555 = 0xbu;
    constexpr uint32_t kFmtArgb4444 = 0xcu;
    constexpr int32_t kLod16 = 4;  // 16x16

    // 1. Download ARGB_1555 neutral grey (A=1, R=6, G=6, B=6 -> 0x98C6) via
    // DownloadMipMapPartial with format=RGB_565 (as Requiem: Avenging Angel
    // does for TMU1 lightmaps), then bind as ARGB_1555 via RecordTexSource.
    std::vector<uint16_t> lmPixels(16u * 16u, 0x98C6u);
    REQUIRE(tm.DownloadMipMapPartial(1u, 0x10000u, kLod16, kLod16, kAspect1x1,
                                     kFmtRgb565, lmPixels.data(), 0, 16));
    auto* beforeTex = tm.GetTexture(1u, 0x10000u);
    REQUIRE(beforeTex != nullptr);
    CHECK(beforeTex->format == kFmtRgb565);

    // RecordTexSource reinterprets the 16-bit raw texels to ARGB_1555.
    CHECK_FALSE(tm.RecordTexSource(1u, 0x10000u, kLod16, kLod16, kAspect1x1,
                                   kFmtArgb1555, 3u));
    auto* afterTex = tm.GetTexture(1u, 0x10000u);
    REQUIRE(afterTex != nullptr);
    CHECK(afterTex->format == kFmtArgb1555);
    REQUIRE(afterTex->swizzledMipLevels.size() == 1u);
    // 6/31 expanded = (6 << 3) | (6 >> 2) = 48 + 1 = 49 (0x31), neutral grey.
    CHECK(afterTex->swizzledMipLevels[0][0] == 0xFF313131u);

    // 2. Subsequent partial update with format=RGB_565 on rows 4..8 reuses the
    // existing texture, keeps rows 0..3 intact, and decodes rows 4..8 as
    // ARGB_1555 (0xC60F -> A=1, R=17, G=16, B=15 -> 0xFF8C847Bu).
    std::vector<uint16_t> patchRows(16u * 4u, 0xC60Fu);
    REQUIRE(tm.DownloadMipMapPartial(1u, 0x10000u, kLod16, kLod16, kAspect1x1,
                                     kFmtRgb565, patchRows.data(), 4, 8));
    auto* patchedTex = tm.GetTexture(1u, 0x10000u);
    REQUIRE(patchedTex != nullptr);
    CHECK(patchedTex->format == kFmtArgb1555);
    CHECK(patchedTex->swizzledMipLevels[0][0] == 0xFF313131u);
    CHECK(patchedTex->swizzledMipLevels[0][4u * 16u] == 0xFF8C847Bu);

    // 3. Full DownloadMipMap (RGB_565) reinterpreted to ARGB_4444 (0xF842 ->
    // A=0xFF, R=0x88, G=0x44, B=0x22).
    std::vector<uint16_t> fullPixels(16u * 16u, 0xF842u);
    REQUIRE(tm.DownloadMipMap(0u, 0x20000u, kLod16, kLod16, kAspect1x1,
                              kFmtRgb565, fullPixels.data()));
    CHECK_FALSE(tm.RecordTexSource(0u, 0x20000u, kLod16, kLod16, kAspect1x1,
                                   kFmtArgb4444, 3u));
    auto* tex4444 = tm.GetTexture(0u, 0x20000u);
    REQUIRE(tex4444 != nullptr);
    CHECK(tex4444->format == kFmtArgb4444);
    CHECK(tex4444->swizzledMipLevels[0][0] == 0xFF884422u);
  }

}

