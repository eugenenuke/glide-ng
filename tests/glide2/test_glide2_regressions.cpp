#include "../test_lfb_read32.h"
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
#ifdef __linux__
#include <GLES3/gl32.h>
#endif
#include <glide.h>
#include "common/test_helpers.h"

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

TEST_CASE("Glide 2.x: Legacy Texture Budget & Palette Churn Regressions", "[Glide2][Regression]") {
#ifdef __linux__
  setenv("GLIDE_NG_HEADLESS", "1", 1);
  setenv("GLIDE_NG_NO_SPLASH", "1", 1);
  setenv("GLIDE_NG_SHAMELESS_PLUG", "0", 1);

  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);

  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grCullMode(GR_CULL_DISABLE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grFogMode(GR_FOG_DISABLE);
  grColorMask(FXTRUE, FXTRUE);
  grDepthMask(FXTRUE);

  auto drawColoredQuad = [](float x0, float y0, float x1, float y1, float r,
                            float g, float b, float oow, float tmu0Oow,
                            float ooz = 0.5f) {
    GrVertex v0{}, v1{}, v2{}, v3{};
    auto initV = [&](GrVertex& v, float x, float y, float s, float t) {
      v.x = x;
      v.y = y;
      v.z = ooz;
      v.ooz = ooz;
      v.r = r;
      v.g = g;
      v.b = b;
      v.a = 255.0f;
      v.oow = oow;
      v.tmuvtx[0].sow = s;
      v.tmuvtx[0].tow = t;
      v.tmuvtx[0].oow = tmu0Oow;
    };
    initV(v0, x0, y0, 0.0f, 0.0f);
    initV(v1, x1, y0, 255.0f, 0.0f);
    initV(v2, x1, y1, 255.0f, 255.0f);
    initV(v3, x0, y1, 0.0f, 255.0f);
    grDrawTriangle(&v0, &v1, &v2);
    grDrawTriangle(&v0, &v2, &v3);
  };

  SECTION(
      "ITRGB_DELTA0 and TEXTURE_TIMES_ITRGB_DELTA0 use constant color, not "
      "iterated RGB") {
    grBufferClear(0x00000000u, 0xFF, GR_WDEPTHVALUE_FARTHEST);
    grConstantColorValue(0xFF0080FFu);  // R=0, G=128, B=255
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB_DELTA0);
    // Deliberately pass bright magenta vertex RGB (255, 0, 255) — must be
    // ignored in favor of constantColor (0, 128, 255).
    drawColoredQuad(40.0f, 40.0f, 160.0f, 160.0f, 255.0f, 0.0f, 255.0f, 1.0f,
                    1.0f);

    // Also verify GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_DELTA0 with a white
    // texture multiplied by constantColor (0, 255, 0), ignoring magenta vertex
    // RGB.
    const FxU32 addr = grTexMinAddress(GR_TMU0);
    GuTexPalette pal{};
    pal.data[1] = 0x00FFFFFFu;  // White (no top-byte alpha!)
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);
    std::vector<uint8_t> white16(16 * 16, 1);
    GrTexInfo ti{};
    ti.smallLod = GR_LOD_16;
    ti.largeLod = GR_LOD_16;
    ti.aspectRatio = GR_ASPECT_1x1;
    ti.format = GR_TEXFMT_P_8;
    ti.data = white16.data();
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    grConstantColorValue(0xFF00FF00u);  // Pure green
    guColorCombineFunction(GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_DELTA0);
    drawColoredQuad(240.0f, 40.0f, 360.0f, 160.0f, 255.0f, 0.0f, 255.0f, 1.0f,
                    1.0f);

    grBufferSwap(0);

    uint32_t pxFlat = 0, pxTex = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 100, 100, 1, 1, 4,
                            &pxFlat) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 300, 100, 1, 1, 4, &pxTex) ==
            FXTRUE);

    // Flat ITRGB_DELTA0 -> constantColor (0, 128, 255)
    CHECK(((pxFlat >> 16) & 0xFFu) <= 10);
    CHECK(((pxFlat >> 8) & 0xFFu) >= 118);
    CHECK(((pxFlat >> 8) & 0xFFu) <= 138);
    CHECK((pxFlat & 0xFFu) >= 240);

    // TEXTURE_TIMES_ITRGB_DELTA0 -> white * green = (0, 255, 0)
    CHECK(((pxTex >> 16) & 0xFFu) <= 10);
    CHECK(((pxTex >> 8) & 0xFFu) >= 240);
    CHECK((pxTex & 0xFFu) <= 10);
  }

  SECTION(
      "guTexSource(GR_NULL_MIPMAP_HANDLE) unbinds TMU0 so untextured oow=0 "
      "quads render cleanly") {
    // First bind a real texture on TMU0 (simulating previous frame's state).
    const FxU32 addr = grTexMinAddress(GR_TMU0);
    GuTexPalette pal{};
    pal.data[1] = 0x00FF0000u;
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);
    std::vector<uint8_t> red16(16 * 16, 1);
    GrTexInfo ti{};
    ti.smallLod = GR_LOD_16;
    ti.largeLod = GR_LOD_16;
    ti.aspectRatio = GR_ASPECT_1x1;
    ti.format = GR_TEXFMT_P_8;
    ti.data = red16.data();
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

    // Clear to bright yellow so any discarded sky quad is immediately visible.
    grBufferClear(0x00FFFF00u, 0xFF, GR_WDEPTHVALUE_FARTHEST);

    // Replicate Carmageddon's sky-quad setup: unbind TMU0 via guTexSource(NULL)
    // and draw a dark-blue untextured quad with v->oow == 0.0f.
    guTexSource(GR_NULL_MIPMAP_HANDLE);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ZERO);
    grConstantColorValue(0xFF000040u);  // Dark blue
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB_DELTA0);
    drawColoredQuad(50.0f, 50.0f, 300.0f, 200.0f, 255.0f, 255.0f, 0.0f,
                    /*oow=*/0.0f, /*tmu0Oow=*/0.0f);

    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 150, 120, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 16) & 0xFFu) <= 10);
    CHECK(((px >> 8) & 0xFFu) <= 10);
    CHECK((px & 0xFFu) >= 54);
    CHECK((px & 0xFFu) <= 74);
  }

  SECTION(
      "GR_TEXTABLE_PALETTE forces opaque alpha for P_8 and STW_HINT_W_DIFF_TMU0 "
      "renders with v->oow == 0") {
    const FxU32 addr = grTexMinAddress(GR_TMU0);
    GuTexPalette pal{};
    // Top byte intentionally 0x00 (standard Glide 24-bit 0x00RRGGBB palette).
    pal.data[1] = 0x0000FF80u;  // R=0, G=255, B=128
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);

    std::vector<uint8_t> tex16(16 * 16, 1);
    GrTexInfo ti{};
    ti.smallLod = GR_LOD_16;
    ti.largeLod = GR_LOD_16;
    ti.aspectRatio = GR_ASPECT_1x1;
    ti.format = GR_TEXFMT_P_8;
    ti.data = tex16.data();
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED,
                    GR_TEXTUREFILTER_POINT_SAMPLED);
    grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);

    // Use texture alpha for standard alpha blending — if P_8 palette didn't
    // force 0xFF alpha, this quad would blend to 0% (invisible).
    grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);

    // Also enable table fog with an all-zero fog table and pass v->oow == 0.0f
    // with GR_STWHINT_W_DIFF_TMU0 (tmuvtx[0].oow == 1.0f) to verify neither
    // near-plane clipping nor fog 1/oow discards or NaN-corrupts the quad.
    GrFog_t fogTbl[GR_FOG_TABLE_SIZE] = {};
    grFogTable(fogTbl);
    grFogColorValue(0x00FF0000u);
    grFogMode(GR_FOG_WITH_TABLE);
    grHints(GR_HINT_STWHINT, GR_STWHINT_W_DIFF_TMU0);

    grBufferClear(0x00FF0000u, 0xFF, GR_WDEPTHVALUE_FARTHEST);
    drawColoredQuad(100.0f, 100.0f, 260.0f, 260.0f, 0.0f, 0.0f, 0.0f,
                    /*oow=*/0.0f, /*tmu0Oow=*/1.0f);

    grHints(GR_HINT_STWHINT, 0);
    grFogMode(GR_FOG_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 180, 180, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 16) & 0xFFu) <= 10);
    CHECK(((px >> 8) & 0xFFu) >= 240);
    CHECK((px & 0xFFu) >= 118);
    CHECK((px & 0xFFu) <= 138);
  }

  SECTION("grBufferClear obeys grDepthMask(FXFALSE) and grColorMask(FXFALSE)") {
    guTexSource(GR_NULL_MIPMAP_HANDLE);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ZERO);
    guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grColorMask(FXTRUE, FXTRUE);

    // Clear color to black and depth to far (1.0), then draw a near red quad at
    // Z=0.2 so depth buffer holds 0.2.
    grBufferClear(0x00000000u, 0xFF, GR_WDEPTHVALUE_FARTHEST);
    grConstantColorValue(0xFFFF0000u);  // Red
    drawColoredQuad(100.0f, 100.0f, 260.0f, 260.0f, 0.0f, 0.0f, 0.0f, 1.0f,
                    1.0f, /*ooz=*/0.2f);

    // Disable BOTH color and depth write masks, then call grBufferClear to blue
    // + far depth. Neither color (red) nor depth (0.2) should be overwritten!
    grColorMask(FXFALSE, FXFALSE);
    grDepthMask(FXFALSE);
    grBufferClear(0x000000FFu, 0xFF, GR_WDEPTHVALUE_FARTHEST);

    // Re-enable color writes and draw a farther green quad at Z=0.6.
    // Because depth (0.2) was NOT cleared, 0.6 < 0.2 is FALSE -> green must be
    // rejected and red must remain visible!
    grColorMask(FXTRUE, FXTRUE);
    grConstantColorValue(0xFF00FF00u);  // Green
    drawColoredQuad(100.0f, 100.0f, 260.0f, 260.0f, 0.0f, 0.0f, 0.0f, 1.0f,
                    1.0f, /*ooz=*/0.6f);

    grDepthMask(FXTRUE);
    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 180, 180, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 16) & 0xFFu) >= 240);  // Red preserved!
    CHECK(((px >> 8) & 0xFFu) <= 10);
    CHECK((px & 0xFFu) <= 10);
  }

  SECTION("Glide 2.x TMU memory queries honor configured tmuMemoryMb") {
    const auto& cfg =
        GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
    const FxU32 expectedBytes =
        std::max(2u, cfg.tmuMemoryMb) * 1024u * 1024u;
    const FxU32 texAlign =
        (cfg.model >= GlideWrapper::CardModel::VoodooBanshee) ? 16u : 8u;
    CHECK(grTexMaxAddress(GR_TMU0) == expectedBytes - texAlign);
    CHECK(guTexMemQueryAvail(GR_TMU0) == expectedBytes);
    FxI32 reportedMem = 0;
    grGet(GR_MEMORY_TMU, sizeof(reportedMem), &reportedMem);
    CHECK(static_cast<FxU32>(reportedMem) == expectedBytes);
  }

  grSstWinClose();
  grGlideShutdown();
#endif
}

TEST_CASE("Glide 2.x: Palette Persistence, W-Buffer & Depth Bias Regressions", "[Glide2][Regression][WBuffer]") {
#ifdef __linux__
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);
  ::setenv("GLIDE_NG_SHAMELESS_PLUG", "0", 1);

  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);

  auto makeQuadVert = [](float x, float y, float oow, float s, float t,
                         float r, float g, float b) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.ooz = 0.0f;
    v.oow = oow;
    v.r = r;
    v.g = g;
    v.b = b;
    v.a = 255.0f;
    v.tmuvtx[0].sow = s * oow;
    v.tmuvtx[0].tow = t * oow;
    v.tmuvtx[0].oow = oow;
    return v;
  };

  auto drawPolyQuad = [&](float x0, float y0, float x1, float y1, float oow,
                          float r = 255.0f, float g = 255.0f,
                          float b = 255.0f) {
    GrVertex q[4] = {
        makeQuadVert(x0, y0, oow, 0.0f, 0.0f, r, g, b),
        makeQuadVert(x1, y0, oow, 255.0f, 0.0f, r, g, b),
        makeQuadVert(x1, y1, oow, 255.0f, 255.0f, r, g, b),
        makeQuadVert(x0, y1, oow, 0.0f, 255.0f, r, g, b),
    };
    grDrawPolygonVertexList(4, q);
  };

  SECTION("guTexMemReset preserves TMU palette for subsequent P_8 textures") {
    // Replicate Tomb Raider 1 startup / level load:
    // grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE) -> guTexMemReset() ->
    // guTexAllocateMemory / guTexDownloadMipMap(P_8).
    GuTexPalette pal{};
    pal.data[1] = 0x00FF8020u;  // Bright orange (R=255, G=128, B=32)
    pal.data[2] = 0x002080FFu;  // Bright blue   (R=32,  G=128, B=255)
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);

    guTexMemReset();
    CHECK(guTexGetCurrentMipMap(GR_TMU0) == GR_NULL_MIPMAP_HANDLE);

    // 16x16 P_8 texture: left half index 1 (orange), right half index 2 (blue)
    std::vector<uint8_t> texBuf(16 * 16, 1);
    for (int y = 0; y < 16; ++y) {
      for (int x = 8; x < 16; ++x) {
        texBuf[static_cast<size_t>(y) * 16 + x] = 2;
      }
    }

    GrMipMapId_t mmid = guTexAllocateMemory(
        GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_P_8,
        GR_MIPMAP_DISABLE, GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
        GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
        GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED, 0.0f,
        FXFALSE);
    REQUIRE(mmid != GR_NULL_MIPMAP_HANDLE);
    guTexDownloadMipMap(mmid, texBuf.data(), nullptr);
    guTexSource(mmid);

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    guColorCombineFunction(GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    drawPolyQuad(100.0f, 100.0f, 300.0f, 200.0f, 1.0f);
    grBufferSwap(0);

    uint32_t pxLeft = 0, pxRight = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 150, 150, 1, 1, 4,
                            &pxLeft) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 250, 150, 1, 1, 4,
                            &pxRight) == FXTRUE);

    // Left must be bright orange (NOT grayscale 1,1,1)
    CHECK(((pxLeft >> 16) & 0xFFu) >= 240);
    CHECK(((pxLeft >> 8) & 0xFFu) >= 118);
    CHECK(((pxLeft >> 8) & 0xFFu) <= 138);
    CHECK((pxLeft & 0xFFu) >= 20);
    CHECK((pxLeft & 0xFFu) <= 45);

    // Right must be bright blue (NOT grayscale 2,2,2)
    CHECK(((pxRight >> 16) & 0xFFu) >= 20);
    CHECK(((pxRight >> 16) & 0xFFu) <= 45);
    CHECK(((pxRight >> 8) & 0xFFu) >= 118);
    CHECK(((pxRight >> 8) & 0xFFu) <= 138);
    CHECK((pxRight & 0xFFu) >= 240);
  }

  SECTION(
      "W-buffer oow > 1.0 renders background, 3D ring item, and text overlay "
      "with accurate perspective UV division") {
    guTexMemReset();
    // 16x16 RGB565 texture: left half green (0x07E0), right half red (0xF800)
    std::vector<uint16_t> bgTex(16 * 16, 0x07E0u);
    for (int y = 0; y < 16; ++y) {
      for (int x = 8; x < 16; ++x) {
        bgTex[static_cast<size_t>(y) * 16 + x] = 0xF800u;
      }
    }
    GrMipMapId_t mmBg = guTexAllocateMemory(
        GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_RGB_565,
        GR_MIPMAP_DISABLE, GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
        GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
        GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED, 0.0f,
        FXFALSE);
    REQUIRE(mmBg != GR_NULL_MIPMAP_HANDLE);
    guTexDownloadMipMap(mmBg, bgTex.data(), nullptr);

    grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthBiasLevel(0);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    // Pass 1: 2D background tile with grDepthMask(FXFALSE) and oow = 16.0 > 1.0
    grDepthMask(FXFALSE);
    guColorCombineFunction(GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB);
    guTexSource(mmBg);
    drawPolyQuad(40.0f, 40.0f, 600.0f, 440.0f, 16.0f);

    // Pass 2: 3D ring object at W = 20.0 (oow = 0.05) with grDepthMask(FXTRUE)
    grDepthMask(FXTRUE);
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
    drawPolyQuad(180.0f, 140.0f, 460.0f, 340.0f, 0.05f, 0.0f, 0.0f, 255.0f);

    // Pass 3: 2D menu text label overlay at oow = 65535.0 (> 1.0 -> depth 0.0)
    // overlapping the 3D object; must pass GR_CMP_LESS against W=20.0!
    drawPolyQuad(260.0f, 200.0f, 380.0f, 280.0f, 65535.0f, 255.0f, 255.0f,
                 0.0f);

    grBufferSwap(0);

    uint32_t pxBgLeft = 0, pxBgRight = 0, pxObj = 0, pxText = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 100, 240, 1, 1, 4,
                            &pxBgLeft) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 540, 240, 1, 1, 4,
                            &pxBgRight) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 210, 240, 1, 1, 4, &pxObj) ==
            FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 320, 240, 1, 1, 4,
                            &pxText) == FXTRUE);

    // Background left half = Green, right half = Red (proves sow/oow exact!)
    CHECK(((pxBgLeft >> 16) & 0xFFu) <= 10);
    CHECK(((pxBgLeft >> 8) & 0xFFu) >= 240);
    CHECK((pxBgLeft & 0xFFu) <= 10);

    CHECK(((pxBgRight >> 16) & 0xFFu) >= 240);
    CHECK(((pxBgRight >> 8) & 0xFFu) <= 10);
    CHECK((pxBgRight & 0xFFu) <= 10);

    // 3D ring object = Blue (proves Pass 1 grDepthMask(0) didn't block 3D!)
    CHECK(((pxObj >> 16) & 0xFFu) <= 10);
    CHECK(((pxObj >> 8) & 0xFFu) <= 10);
    CHECK((pxObj & 0xFFu) >= 240);

    // 2D text overlay = Yellow (proves oow = 65535 renders in front of W = 20!)
    CHECK(((pxText >> 16) & 0xFFu) >= 240);
    CHECK(((pxText >> 8) & 0xFFu) >= 240);
    CHECK((pxText & 0xFFu) <= 10);
  }

  SECTION("W-buffer grDepthBiasLevel pulls coplanar decals/shadows closer") {
    grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grDepthBiasLevel(0);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    // Base floor at W = 100.0 (oow = 0.01) in Green
    drawPolyQuad(100.0f, 100.0f, 500.0f, 380.0f, 0.01f, 0.0f, 255.0f, 0.0f);

    // Coplanar shadow/decal at W = 100.0 with negative depthBias (-32) in Red
    grDepthBiasLevel(-32);
    drawPolyQuad(150.0f, 150.0f, 300.0f, 300.0f, 0.01f, 255.0f, 0.0f, 0.0f);

    // Coplanar quad at W = 100.0 with positive depthBias (+32) in Blue -> must
    // fail GR_CMP_LESS against the floor
    grDepthBiasLevel(32);
    drawPolyQuad(320.0f, 150.0f, 450.0f, 300.0f, 0.01f, 0.0f, 0.0f, 255.0f);
    grDepthBiasLevel(0);

    grBufferSwap(0);

    uint32_t pxNegBias = 0, pxPosBias = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 225, 225, 1, 1, 4,
                            &pxNegBias) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 385, 225, 1, 1, 4,
                            &pxPosBias) == FXTRUE);

    // Negative bias wins -> Red
    CHECK(((pxNegBias >> 16) & 0xFFu) >= 240);
    CHECK(((pxNegBias >> 8) & 0xFFu) <= 10);
    CHECK((pxNegBias & 0xFFu) <= 10);

    // Positive bias loses -> remains Green floor
    CHECK(((pxPosBias >> 16) & 0xFFu) <= 10);
    CHECK(((pxPosBias >> 8) & 0xFFu) >= 240);
    CHECK((pxPosBias & 0xFFu) <= 10);
  }

  SECTION(
      "W-buffer large negative grDepthBiasLevel(-1024) preserves depth "
      "ordering") {
    // Regression for Tachyon: The Fringe (calls grDepthBiasLevel(-1024) once at
    // startup in W-buffer mode). Authentic 3dfx 4.12 float W-buffer has 4096
    // LSBs per octave, so -1024 scales W by 2^(-0.25) (~0.841x) rather than
    // subtracting 1024 linear W units (which collapsed W <= 1025 to 0.0).
    grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
    grDepthBufferFunction(GR_CMP_LEQUAL);
    grDepthMask(FXTRUE);
    grDepthBiasLevel(-1024);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    // Near opaque quad at W = 350.0 in Red
    drawPolyQuad(100.0f, 100.0f, 400.0f, 350.0f, 1.0f / 350.0f, 255.0f, 0.0f,
                 0.0f);
    // Farther quad at W = 450.0 in Blue -> must FAIL GR_CMP_LEQUAL
    drawPolyQuad(150.0f, 150.0f, 350.0f, 300.0f, 1.0f / 450.0f, 0.0f, 0.0f,
                 255.0f);
    grDepthBiasLevel(0);

    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 250, 225, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 16) & 0xFFu) >= 240);
    CHECK(((px >> 8) & 0xFFu) <= 10);
    CHECK((px & 0xFFu) <= 10);
  }

  SECTION(
      "Chromakey with bound TMU texture does not punch holes in untextured "
      "GR_COLORCOMBINE_ITRGB polygons") {
    guTexMemReset();
    GuTexPalette pal{};
    pal.data[0] = 0x00604020u;  // Tomb Raider 1 transparent key color
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);

    std::vector<uint8_t> keyTex(16 * 16, 0);  // 100% chromakey color!
    GrMipMapId_t mmKey = guTexAllocateMemory(
        GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_P_8,
        GR_MIPMAP_DISABLE, GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
        GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
        GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED, 0.0f,
        FXFALSE);
    REQUIRE(mmKey != GR_NULL_MIPMAP_HANDLE);
    guTexDownloadMipMap(mmKey, keyTex.data(), nullptr);
    guTexSource(mmKey);  // Keep TMU0 bound!

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grConstantColorValue(0x7F000000u);  // Black RGB, half alpha (TR1 default)
    grChromakeyValue(0x00604020u);
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    // Switch to untextured Gouraud (Function=LOCAL, Local=ITERATED,
    // Other=CONSTANT) while TMU0 still holds the 0x604020 texture.
    guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    drawPolyQuad(150.0f, 150.0f, 350.0f, 300.0f, 1.0f, 240.0f, 160.0f, 80.0f);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 250, 225, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 16) & 0xFFu) >= 225);
    CHECK(((px >> 8) & 0xFFu) >= 145);
    CHECK(((px >> 8) & 0xFFu) <= 175);
    CHECK((px & 0xFFu) >= 65);
    CHECK((px & 0xFFu) <= 95);
  }

  SECTION(
      "grDrawLine W-buffer depth test and write preserves TR1 health bar "
      "against later black background lines") {
    grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grDepthBiasLevel(0);
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    grChromakeyValue(0x00604020u);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT,
                   FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT,
                   FXFALSE);
    grBufferClear(0xFF202080u, 0, GR_WDEPTHVALUE_FARTHEST);

    auto drawHLine = [](float x0, float x1, float y, FxU32 color) {
      grConstantColorValue(color);
      GrVertex a{}, b{};
      a.x = x0;
      a.y = y;
      a.z = 0.0f;
      a.oow = 81.92f;
      b.x = x1;
      b.y = y;
      b.z = 0.0f;
      b.oow = 81.92f;
      grDrawLine(&a, &b);
    };

    // Exact Tomb Raider 1 sequence: yellow-gold filled health lines first,
    // then full-width black background lines at identical oow = 81.92.
    for (int y = 8; y <= 12; ++y) {
      drawHLine(8.0f, 68.0f, static_cast<float>(y), 0x00A47848u);
    }
    for (int y = 7; y <= 13; ++y) {
      drawHLine(7.0f, 109.0f, static_cast<float>(y), 0x00000000u);
    }
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grBufferSwap(0);

    // Interior of filled health bar must remain yellowish-gold (NOT overwritten
    // by the later black lines since 0.0 < 0.0 fails GR_CMP_LESS).
    uint32_t pxFill = 0;
    uint32_t pxEmpty = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 30, 10, 1, 1, 4, &pxFill) ==
            FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 90, 10, 1, 1, 4, &pxEmpty) ==
            FXTRUE);

    // GR_COLORFORMAT_ARGB -> R=0xA4(164), G=0x78(120), B=0x48(72)
    CHECK(((pxFill >> 16) & 0xFFu) >= 145);
    CHECK(((pxFill >> 8) & 0xFFu) >= 100);
    CHECK(((pxFill >> 8) & 0xFFu) <= 140);
    CHECK((pxFill & 0xFFu) >= 55);
    CHECK((pxFill & 0xFFu) <= 90);

    // Unfilled right portion of health bar must be black.
    CHECK(((pxEmpty >> 16) & 0xFFu) <= 10);
    CHECK(((pxEmpty >> 8) & 0xFFu) <= 10);
    CHECK((pxEmpty & 0xFFu) <= 10);
  }

  SECTION(
      "Perspective mipmap edge block never spikes to 1x1 mip via "
      "out-of-triangle block-center W extrapolation") {
    guTexMemReset();
    // Build a 256x256 RGB565 mip chain (9 levels: 256..1):
    //   mip 0..2: bright GREEN (0x07E0)
    //   mip 3..8: pure RED (0xF800) — must NOT be sampled at 1:1 edge pixel!
    std::vector<uint16_t> mipChain;
    for (int lvl = 0; lvl <= 8; ++lvl) {
      const size_t dim = static_cast<size_t>(256u >> lvl);
      const uint16_t color = (lvl <= 2) ? 0x07E0u : 0xF800u;
      mipChain.insert(mipChain.end(), dim * dim, color);
    }
    GrTexInfo info{};
    info.smallLod = GR_LOD_1;
    info.largeLod = GR_LOD_256;
    info.aspectRatio = GR_ASPECT_1x1;
    info.format = GR_TEXFMT_RGB_565;
    info.data = mipChain.data();

    const FxU32 texAddr = grTexMinAddress(GR_TMU0);
    grTexDownloadMipMap(GR_TMU0, texAddr, GR_MIPMAPLEVELMASK_BOTH, &info);
    grTexSource(GR_TMU0, texAddr, GR_MIPMAPLEVELMASK_BOTH, &info);
    grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR,
                    GR_TEXTUREFILTER_BILINEAR);
    grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
    grTexLodBiasValue(GR_TMU0, 0.0f);

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    grBufferClear(0xFF000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    // Pixel (104, 100) lies strictly inside this steep perspective triangle
    // (1 texel/pixel -> LOD ~0, GREEN), while the 2x4 SIMD block center
    // (105.5, 100.5) extrapolates outside the triangle to divW ~ 3.5e-6.
    GrVertex a{}, b{}, c{};
    a.x = 100.0f;
    a.y = 100.0f;
    a.oow = 0.002f;
    a.tmuvtx[0].sow = 0.0f;
    a.tmuvtx[0].tow = 0.0f;

    b.x = 105.0f;
    b.y = 100.0f;
    b.oow = 0.000185f;
    b.tmuvtx[0].sow = 5.0f * b.oow;
    b.tmuvtx[0].tow = 0.0f;

    c.x = 100.0f;
    c.y = 120.0f;
    c.oow = 0.002f;
    c.tmuvtx[0].sow = 0.0f;
    c.tmuvtx[0].tow = 20.0f * c.oow;

    grDrawTriangle(&a, &b, &c);
    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 104, 100, 1, 1, 4, &px) ==
            FXTRUE);
    CHECK(((px >> 8) & 0xFFu) >= 240);   // GREEN (low mip)
    CHECK(((px >> 16) & 0xFFu) <= 15);   // NOT RED (no 1x1 mip spike!)
  }

  grSstWinClose();
  grGlideShutdown();
#endif
}

TEST_CASE("Glide 2.x: Combiner-Gated TMU Activation & Subnormal OOW", "[Glide2][Regression][Combiner]") {
#ifdef __linux__
  const char* prevBackend = std::getenv("GLIDE_NG_BACKEND");
  std::string savedBackend = prevBackend ? prevBackend : "";
  const bool hadPrevBackend = (prevBackend != nullptr);

  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);

  int testedBackends = 0;
  for (const char* backendName : {"software", "vulkan", "opengl_es"}) {
    ::setenv("GLIDE_NG_BACKEND", backendName, 1);
    grGlideInit();
    grSstSelect(0);
    if (grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                     GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                     1) == FXFALSE) {
      grGlideShutdown();
      continue;
    }
    ++testedBackends;

    // Upload a uniform 16x16 ALPHA_8 texture with alpha = 0x80 (~50%).
    std::vector<uint8_t> alphaTex(16 * 16, 0x80u);
    GrTexInfo tInfo{};
    tInfo.smallLod = GR_LOD_16;
    tInfo.largeLod = GR_LOD_16;
    tInfo.aspectRatio = GR_ASPECT_1x1;
    tInfo.format = GR_TEXFMT_ALPHA_8;
    tInfo.data = alphaTex.data();
    const FxU32 addr = grTexMinAddress(GR_TMU0);
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &tInfo);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &tInfo);
    grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
                 FXFALSE);

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grCullMode(GR_CULL_DISABLE);
    grFogMode(GR_FOG_DISABLE);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaTestFunction(GR_CMP_ALWAYS);
    grColorMask(FXTRUE, FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE,
                   FXFALSE);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT,
                   FXFALSE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grBufferClear(0xFF000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    auto drawQuad = [](float x0, float y0, float x1, float y1, float r, float g,
                       float b, float a, float oow) {
      auto mk = [&](float x, float y, float s, float t) {
        GrVertex v{};
        v.x = x;
        v.y = y;
        v.oow = oow;
        v.r = r;
        v.g = g;
        v.b = b;
        v.a = a;
        v.tmuvtx[0].sow = s * oow;
        v.tmuvtx[0].tow = t * oow;
        return v;
      };
      GrVertex q[4] = {
          mk(x0, y0, 0.0f, 0.0f),
          mk(x1, y0, 255.0f, 0.0f),
          mk(x1, y1, 255.0f, 255.0f),
          mk(x0, y1, 0.0f, 255.0f),
      };
      grDrawPolygonVertexList(4, q);
    };

    // Untextured sky-gradient style strips with stale grTexSource + stale
    // grAlphaCombine(..., TEXTURE) and subnormal / zero / negative vertex oow.
    drawQuad(0.0f, 0.0f, 300.0f, 100.0f, 20.0f, 60.0f, 200.0f, 255.0f,
             6.63809e-39f);
    drawQuad(0.0f, 120.0f, 100.0f, 220.0f, 20.0f, 60.0f, 200.0f, 255.0f, 0.0f);
    drawQuad(0.0f, 240.0f, 100.0f, 340.0f, 20.0f, 60.0f, 200.0f, 255.0f, -1.0f);

    // Without re-binding grTexSource, enable src-alpha blending (e.g. ALPHA_8
    // cloud sheets). TMU0 must resume sampling and blend ~50% white over blue.
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    drawQuad(100.0f, 0.0f, 200.0f, 100.0f, 255.0f, 255.0f, 255.0f, 255.0f,
             1.0f);

    // Without re-binding grTexSource, switch to opaque blend + alpha test
    // (> 0xC0). The ALPHA_8 texel (0x80) must fail and discard the red quad.
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grAlphaTestFunction(GR_CMP_GREATER);
    grAlphaTestReferenceValue(0xC0);
    drawQuad(200.0f, 0.0f, 300.0f, 100.0f, 255.0f, 0.0f, 0.0f, 255.0f, 1.0f);

    // Disable alpha test again and verify a subnormal-oow green quad renders.
    grAlphaTestFunction(GR_CMP_ALWAYS);
    drawQuad(200.0f, 120.0f, 300.0f, 220.0f, 10.0f, 220.0f, 30.0f, 255.0f,
             2.94736e-39f);

    grBufferSwap(0);

    auto readPx = [](uint32_t x, uint32_t y) {
      uint32_t px = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, x, y, 1, 1, 4, &px) ==
              FXTRUE);
      return px;
    };
    const uint32_t pSub = readPx(50, 50);
    const uint32_t pZero = readPx(50, 170);
    const uint32_t pNeg = readPx(50, 290);
    const uint32_t pCloud = readPx(150, 50);
    const uint32_t pAlphaTest = readPx(250, 50);
    const uint32_t pGreen = readPx(250, 170);

    INFO("Backend=" << backendName << " pSub=0x" << std::hex << pSub
                    << " pZero=0x" << pZero << " pNeg=0x" << pNeg
                    << " pCloud=0x" << pCloud << " pAlphaTest=0x" << pAlphaTest
                    << " pGreen=0x" << pGreen << std::dec);

    // Pure blue strips: none may be discarded to cleared black!
    for (uint32_t p : {pSub, pZero, pNeg}) {
      CHECK(((p >> 16) & 0xFFu) <= 35);
      CHECK(((p >> 8) & 0xFFu) >= 45);
      CHECK((p & 0xFFu) >= 185);
    }
    // ~50% blended white over (20, 60, 200) -> approx (138, 158, 228).
    CHECK(((pCloud >> 16) & 0xFFu) >= 115);
    CHECK(((pCloud >> 16) & 0xFFu) <= 165);
    CHECK(((pCloud >> 8) & 0xFFu) >= 135);
    CHECK(((pCloud >> 8) & 0xFFu) <= 185);
    // Alpha-tested red quad discarded -> underlying blue preserved.
    CHECK(((pAlphaTest >> 16) & 0xFFu) <= 35);
    CHECK((pAlphaTest & 0xFFu) >= 185);
    // Restored untextured green quad with subnormal oow rendered solidly.
    CHECK(((pGreen >> 16) & 0xFFu) <= 30);
    CHECK(((pGreen >> 8) & 0xFFu) >= 200);
    CHECK((pGreen & 0xFFu) <= 50);

    // Descent II (D2_3DFX.EXE) leaves default grColorMask(FXTRUE, FXTRUE) and
    // stale grAlphaCombine(..., TEXTURE) active while issuing flat wireframe
    // grDrawLine() / HUD erase polygons with uninitialized stack integers in
    // GrVertex.oow (e.g. 14 -> 1.93715e-41f, subnormal < FLT_MIN). GPU FTZ/DAZ
    // would flush 1.93715e-41f to 0.0f and discard fragments if not sanitized.
    {
      constexpr float kSubnormalInt14 = 1.93715e-41f;
      grColorMask(FXTRUE, FXTRUE);
      grBufferClear(0xFF000000u, 0, GR_WDEPTHVALUE_FARTHEST);
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT,
                     FXFALSE);
      grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE,
                     FXFALSE);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                           GR_BLEND_ZERO);

      // 1. Horizontal grDrawLine with mixed subnormal / 1.0f oow (automap).
      GrVertex la{}, lb{};
      la.x = 40.0f;
      la.y = 60.0f;
      la.oow = kSubnormalInt14;
      la.r = 240.0f;
      la.g = 240.0f;
      la.b = 240.0f;
      la.a = 255.0f;
      lb.x = 200.0f;
      lb.y = 60.0f;
      lb.oow = kSubnormalInt14;
      lb.r = 240.0f;
      lb.g = 240.0f;
      lb.b = 240.0f;
      lb.a = 255.0f;
      grDrawLine(&la, &lb);

      // 2. Quad with one subnormal vertex and three 1.0f vertices (HUD shield
      // box clear quad), plus fully-subnormal quad.
      GrVertex qMix[4]{};
      qMix[0].x = 40.0f;  qMix[0].y = 120.0f; qMix[0].oow = kSubnormalInt14;
      qMix[1].x = 140.0f; qMix[1].y = 120.0f; qMix[1].oow = 1.0f;
      qMix[2].x = 140.0f; qMix[2].y = 200.0f; qMix[2].oow = 1.0f;
      qMix[3].x = 40.0f;  qMix[3].y = 200.0f; qMix[3].oow = 1.0f;
      for (auto& v : qMix) {
        v.r = 220.0f;
        v.g = 180.0f;
        v.b = 40.0f;
        v.a = 255.0f;
      }
      grDrawPolygonVertexList(4, qMix);
      drawQuad(200.0f, 120.0f, 300.0f, 200.0f, 40.0f, 220.0f, 220.0f, 255.0f,
               kSubnormalInt14);

      grBufferSwap(0);

      // Scan row band y in [59..61] so minor line rasterizer rounding matches
      // across Software, Vulkan, and OpenGL ES.
      bool sawWhiteLine = false;
      for (uint32_t y = 59; y <= 61; ++y) {
        const uint32_t lp = readPx(120, y);
        if (((lp >> 16) & 0xFFu) >= 200 && ((lp >> 8) & 0xFFu) >= 200 &&
            (lp & 0xFFu) >= 200) {
          sawWhiteLine = true;
        }
      }
      CHECK(sawWhiteLine);

      // Both halves of the mixed-oow quad must survive (not diagonally split).
      const uint32_t pMixTL = readPx(55, 135);
      const uint32_t pMixBR = readPx(125, 185);
      CHECK(((pMixTL >> 16) & 0xFFu) >= 195);
      CHECK(((pMixTL >> 8) & 0xFFu) >= 155);
      CHECK(((pMixBR >> 16) & 0xFFu) >= 195);
      CHECK(((pMixBR >> 8) & 0xFFu) >= 155);

      const uint32_t pFullSub = readPx(250, 160);
      CHECK(((pFullSub >> 8) & 0xFFu) >= 195);
      CHECK((pFullSub & 0xFFu) >= 195);

      // Smoke check: direct un-swapped GR_BUFFER_FRONTBUFFER draw & LFB write
      // in headless mode does not crash or corrupt pixels.
      grRenderBuffer(GR_BUFFER_FRONTBUFFER);
      grBufferClear(0xFF102030u, 0, GR_WDEPTHVALUE_FARTHEST);
      drawQuad(10.0f, 10.0f, 40.0f, 40.0f, 200.0f, 50.0f, 200.0f, 255.0f, 1.0f);
      const uint32_t pFront = readPx(25, 25);
      CHECK(((pFront >> 16) & 0xFFu) >= 175);
      CHECK((pFront & 0xFFu) >= 175);
      grRenderBuffer(GR_BUFFER_BACKBUFFER);
    }

    grSstWinClose();
    grGlideShutdown();
  }
  CHECK(testedBackends >= 1);

  // Dual-TMU combiner gating checks (Voodoo2): stale TMU1 must be skipped when
  // TMU0 does not read OTHER, and reactivated when TMU0 reads OTHER again.
  {
    const char* prevModel = std::getenv("GLIDE_NG_CARD_MODEL");
    std::string savedModel = prevModel ? prevModel : "";
    const bool hadPrevModel = (prevModel != nullptr);
    ::setenv("GLIDE_NG_CARD_MODEL", "voodoo2", 1);

    int testedDualTmuBackends = 0;
    for (const char* backendName : {"software", "vulkan", "opengl_es"}) {
      ::setenv("GLIDE_NG_BACKEND", backendName, 1);
      grGlideInit();
      grSstSelect(0);
      if (grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXFALSE) {
        grGlideShutdown();
        continue;
      }
      if (grTexMaxAddress(GR_TMU1) <= grTexMinAddress(GR_TMU1)) {
        grSstWinClose();
        grGlideShutdown();
        continue;
      }
      ++testedDualTmuBackends;

      std::vector<uint16_t> redTex(16 * 16, 0xF800u);     // RGB565 Red
      std::vector<uint16_t> greenTex(16 * 16, 0x80F0u);   // ARGB4444 Green (~53% A)
      GrTexInfo tInfo0{};
      tInfo0.smallLod = GR_LOD_16;
      tInfo0.largeLod = GR_LOD_16;
      tInfo0.aspectRatio = GR_ASPECT_1x1;
      tInfo0.format = GR_TEXFMT_RGB_565;
      tInfo0.data = redTex.data();
      GrTexInfo tInfo1 = tInfo0;
      tInfo1.format = GR_TEXFMT_ARGB_4444;
      tInfo1.data = greenTex.data();

      const FxU32 addr0 = grTexMinAddress(GR_TMU0);
      const FxU32 addr1 = grTexMinAddress(GR_TMU1);
      grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &tInfo0);
      grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &tInfo1);
      grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &tInfo0);
      grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &tInfo1);
      grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
                   FXFALSE);

      grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
      grCullMode(GR_CULL_DISABLE);
      grFogMode(GR_FOG_DISABLE);
      grChromakeyMode(GR_CHROMAKEY_DISABLE);
      grAlphaTestFunction(GR_CMP_ALWAYS);
      grColorMask(FXTRUE, FXTRUE);
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      grConstantColorValue(0xFFFFFFFFu);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                           GR_BLEND_ZERO);
      grHints(GR_HINT_STWHINT, GR_STWHINT_W_DIFF_TMU1);
      grBufferClear(0xFF000000u, 0, GR_WDEPTHVALUE_FARTHEST);

      auto drawTmuQuad = [](float x0, float y0, float x1, float y1,
                            float oow1) {
        auto mk = [oow1](float x, float y, float s, float t) {
          GrVertex v{};
          v.x = x;
          v.y = y;
          v.oow = 1.0f;
          v.tmuvtx[0].sow = s;
          v.tmuvtx[0].tow = t;
          v.tmuvtx[0].oow = 1.0f;
          v.tmuvtx[1].sow = s * oow1;
          v.tmuvtx[1].tow = t * oow1;
          v.tmuvtx[1].oow = oow1;
          return v;
        };
        GrVertex q[4] = {
            mk(x0, y0, 0.0f, 0.0f),
            mk(x1, y0, 255.0f, 0.0f),
            mk(x1, y1, 255.0f, 255.0f),
            mk(x0, y1, 0.0f, 255.0f),
        };
        grDrawPolygonVertexList(4, q);
      };

      // 1. TMU0 reads OTHER+LOCAL -> Yellow (Red TMU0 + Green TMU1)
      grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                   GR_COMBINE_FACTOR_ONE, GR_COMBINE_FUNCTION_LOCAL,
                   GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
      drawTmuQuad(0.0f, 0.0f, 100.0f, 100.0f, 1.0f);

      // 2. TMU0 switches to LOCAL only; stale TMU1 stays bound with
      //    tmuvtx[1].oow <= 0 -> TMU1 must stay gated OFF -> Solid Red.
      grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
                   FXFALSE);
      drawTmuQuad(100.0f, 0.0f, 200.0f, 100.0f, 0.0f);
      drawTmuQuad(200.0f, 0.0f, 300.0f, 100.0f, -1.0f);

      // 3. Re-enable TMU1 reads via SCALE_OTHER without rebinding grTexSource ->
      //    Green.
      grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_ONE, GR_COMBINE_FUNCTION_LOCAL,
                   GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
      drawTmuQuad(300.0f, 0.0f, 400.0f, 100.0f, 1.0f);

      // 4. Function 9 (SCALE_MINUS_LOCAL_ADD_LOCAL) reading FACTOR_OTHER_ALPHA ->
      //    Red * (1 - 0.533) ~= 119.
      grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                   GR_COMBINE_FACTOR_OTHER_ALPHA, GR_COMBINE_FUNCTION_LOCAL,
                   GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
      drawTmuQuad(400.0f, 0.0f, 500.0f, 100.0f, 1.0f);

      grBufferSwap(0);
      auto readFront = [](uint32_t x, uint32_t y) {
        uint32_t px = 0u;
        REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, x, y, 1, 1, 4, &px) ==
                FXTRUE);
        return px;
      };
      const uint32_t pYellow = readFront(50, 50);
      const uint32_t pZero = readFront(150, 50);
      const uint32_t pNeg = readFront(250, 50);
      const uint32_t pGreen = readFront(350, 50);
      const uint32_t pAtten = readFront(450, 50);

      INFO("Backend=" << backendName << " pYellow=0x" << std::hex << pYellow
                      << " pZero=0x" << pZero << " pNeg=0x" << pNeg
                      << " pGreen=0x" << pGreen << " pAtten=0x" << pAtten
                      << std::dec);
      CHECK(((pYellow >> 16) & 0xFFu) >= 220u);
      CHECK(((pYellow >> 8) & 0xFFu) >= 220u);
      CHECK((pYellow & 0xFFu) <= 30u);

      for (uint32_t p : {pZero, pNeg}) {
        CHECK(((p >> 16) & 0xFFu) >= 220u);
        CHECK(((p >> 8) & 0xFFu) <= 30u);
        CHECK((p & 0xFFu) <= 30u);
      }

      CHECK(((pGreen >> 16) & 0xFFu) <= 30u);
      CHECK(((pGreen >> 8) & 0xFFu) >= 220u);
      CHECK((pGreen & 0xFFu) <= 30u);

      CHECK(((pAtten >> 16) & 0xFFu) >= 90u);
      CHECK(((pAtten >> 16) & 0xFFu) <= 165u);
      CHECK(((pAtten >> 8) & 0xFFu) <= 30u);
      CHECK((pAtten & 0xFFu) <= 30u);

      grHints(GR_HINT_STWHINT, 0);
      grSstWinClose();
      grGlideShutdown();
    }
    CHECK(testedDualTmuBackends >= 1);

    if (hadPrevModel) {
      ::setenv("GLIDE_NG_CARD_MODEL", savedModel.c_str(), 1);
    } else {
      ::unsetenv("GLIDE_NG_CARD_MODEL");
    }
  }

  if (hadPrevBackend) {
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  } else {
    ::unsetenv("GLIDE_NG_BACKEND");
  }
#endif
}

TEST_CASE("Glide 2.x: RGB_565 Chromakey Uses 3dfx MSB-to-LSB Bit Replication",
          "[Glide2][Regression][Chroma]") {
#ifdef __linux__
  const char* prevBackend = std::getenv("GLIDE_NG_BACKEND");
  const std::string savedBackend = prevBackend ? prevBackend : "";
  const bool hadPrevBackend = (prevBackend != nullptr);

  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);

  int testedBackends = 0;
  for (const char* backendName : {"software", "vulkan", "opengl_es"}) {
    ::setenv("GLIDE_NG_BACKEND", backendName, 1);
    grGlideInit();
    grSstSelect(0);
    if (grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                     GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                     1) == FXFALSE) {
      grGlideShutdown();
      continue;
    }
    ++testedBackends;

    struct ChromaCase {
      uint16_t key565;
      uint32_t chromaRgb24;
      float x0;
    };
    const ChromaCase cases[] = {
        // Screamer 2 England bird / spectator RGB_565 keys where (i*255)/MaxVal
        // differed by -1 LSB from 3dfx bit replication.
        {0x0618u, 0x0000C3C6u, 40.0f},   // R=0, G=195 (vs 194), B=198 (vs 197)
        {0x0208u, 0x00004142u, 260.0f},  // R=0, G=65 (vs 64), B=66 (vs 65)
    };

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grCullMode(GR_CULL_DISABLE);
    grFogMode(GR_FOG_DISABLE);
    grAlphaTestFunction(GR_CMP_ALWAYS);
    grColorMask(FXTRUE, FXTRUE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE,
                   FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grConstantColorValue(0xFFFFFFFFu);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED,
                    GR_TEXTUREFILTER_POINT_SAMPLED);
    grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    // Distinct dark blue background so undiscarded cyan keys stand out clearly.
    grBufferClear(0xFF204080u, 0, GR_WDEPTHVALUE_FARTHEST);

    const FxU32 baseAddr = grTexMinAddress(GR_TMU0);
    for (size_t idx = 0; idx < 2; ++idx) {
      std::vector<uint16_t> tex(16 * 16, cases[idx].key565);
      for (int y = 6; y < 10; ++y) {
        for (int x = 6; x < 10; ++x) {
          tex[static_cast<size_t>(y) * 16u + static_cast<size_t>(x)] = 0xF800u;
        }
      }
      GrTexInfo ti{};
      ti.smallLod = GR_LOD_16;
      ti.largeLod = GR_LOD_16;
      ti.aspectRatio = GR_ASPECT_1x1;
      ti.format = GR_TEXFMT_RGB_565;
      ti.data = tex.data();

      const FxU32 addr = baseAddr + static_cast<FxU32>(idx * 0x1000u);
      grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
      grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
      grChromakeyValue(cases[idx].chromaRgb24);
      grChromakeyMode(GR_CHROMAKEY_ENABLE);

      auto mk = [](float x, float y, float s, float t) {
        GrVertex v{};
        v.x = x;
        v.y = y;
        v.oow = 1.0f;
        v.tmuvtx[0].sow = s;
        v.tmuvtx[0].tow = t;
        v.tmuvtx[0].oow = 1.0f;
        return v;
      };
      const float x0 = cases[idx].x0;
      const float x1 = x0 + 160.0f;
      GrVertex q[4] = {
          mk(x0, 40.0f, 0.0f, 0.0f),
          mk(x1, 40.0f, 255.0f, 0.0f),
          mk(x1, 200.0f, 255.0f, 255.0f),
          mk(x0, 200.0f, 0.0f, 255.0f),
      };
      grDrawPolygonVertexList(4, q);
    }

    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grBufferSwap(0);

    for (size_t idx = 0; idx < 2; ++idx) {
      uint32_t pxKey = 0;
      uint32_t pxOpaque = 0;
      const FxU32 keyX = static_cast<FxU32>(cases[idx].x0 + 15.0f);
      const FxU32 centerX = static_cast<FxU32>(cases[idx].x0 + 80.0f);
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, keyX, 55, 1, 1, 4,
                              &pxKey) == FXTRUE);
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, centerX, 120, 1, 1, 4,
                              &pxOpaque) == FXTRUE);

      INFO("Backend=" << backendName << " case=" << idx << " pxKey=0x"
                      << std::hex << pxKey << " pxOpaque=0x" << pxOpaque
                      << std::dec);
      // Key texels must be discarded, preserving clear color (~32, 64, 128).
      CHECK(((pxKey >> 16) & 0xFFu) >= 20u);
      CHECK(((pxKey >> 16) & 0xFFu) <= 45u);
      CHECK(((pxKey >> 8) & 0xFFu) >= 50u);
      CHECK(((pxKey >> 8) & 0xFFu) <= 80u);
      CHECK((pxKey & 0xFFu) >= 115u);
      CHECK((pxKey & 0xFFu) <= 145u);

      // Center opaque red texels (0xF800) must render solid red.
      CHECK(((pxOpaque >> 16) & 0xFFu) >= 240u);
      CHECK(((pxOpaque >> 8) & 0xFFu) <= 16u);
      CHECK((pxOpaque & 0xFFu) <= 16u);
    }

    grSstWinClose();
    grGlideShutdown();
  }
  CHECK(testedBackends >= 1);

  if (hadPrevBackend) {
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  } else {
    ::unsetenv("GLIDE_NG_BACKEND");
  }
#endif
}

TEST_CASE("Glide 2.x: 2D GR_CMP_ALWAYS Sub-Viewport Depth Clear Quad Preserves "
          "Reverse-Z Pass",
          "[Glide2x][Depth][Regressions]") {
#if !defined(_WIN32)
  struct EnvGuard {
    std::string key;
    std::string saved;
    bool had{false};
    explicit EnvGuard(const char* k) : key(k) {
      if (const char* v = std::getenv(k)) {
        had = true;
        saved = v;
      }
    }
    ~EnvGuard() {
      if (had) {
        ::setenv(key.c_str(), saved.c_str(), 1);
      } else {
        ::unsetenv(key.c_str());
      }
    }
  };
  EnvGuard backendGuard("GLIDE_NG_BACKEND");
  EnvGuard headlessGuard("GLIDE_NG_HEADLESS");
  EnvGuard noSplashGuard("GLIDE_NG_NO_SPLASH");
  EnvGuard plugGuard("GLIDE_NG_SHAMELESS_PLUG");
  EnvGuard msaaGuard("GLIDE_NG_MSAA");

  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);
  ::setenv("GLIDE_NG_SHAMELESS_PLUG", "0", 1);
  ::setenv("GLIDE_NG_MSAA", "1", 1);

  auto makeVtx = [](float x, float y, float ooz, float oow) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.ooz = ooz;
    v.oow = oow;
    return v;
  };
  auto drawQuad = [&](float x0, float y0, float x1, float y1, float ooz,
                      float oow) {
    GrVertex q[4] = {
        makeVtx(x0, y0, ooz, oow),
        makeVtx(x1, y0, ooz, oow),
        makeVtx(x1, y1, ooz, oow),
        makeVtx(x0, y1, ooz, oow),
    };
    grDrawPolygonVertexList(4, q);
  };
  auto readRgb565 = [](const GrLfbInfo_t& info, uint32_t x, uint32_t y,
                       uint32_t& outR, uint32_t& outG, uint32_t& outB) {
    const auto* row = reinterpret_cast<const uint16_t*>(
        static_cast<const uint8_t*>(info.lfbPtr) +
        static_cast<size_t>(y) * info.strideInBytes);
    const uint16_t px = row[x];
    const uint32_t r5 = (px >> 11) & 0x1Fu;
    const uint32_t g6 = (px >> 5) & 0x3Fu;
    const uint32_t b5 = px & 0x1Fu;
    outR = (r5 << 3) | (r5 >> 2);
    outG = (g6 << 2) | (g6 >> 4);
    outB = (b5 << 3) | (b5 >> 2);
  };

  int testedBackends = 0;
  for (const char* backendName : {"software", "vulkan", "opengl_es"}) {
    CAPTURE(backendName);
    ::setenv("GLIDE_NG_BACKEND", backendName, 1);
    grGlideInit();
    grSstSelect(0);
    if (grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                     GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                     1) == FXFALSE) {
      grGlideShutdown();
      continue;
    }
    ++testedBackends;

    grCullMode(GR_CULL_DISABLE);
    grFogMode(GR_FOG_DISABLE);
    grAlphaTestFunction(GR_CMP_ALWAYS);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grColorMask(FXTRUE, FXTRUE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthMask(FXTRUE);
    grDepthBufferFunction(GR_CMP_GEQUAL);

    grBufferClear(0xFF102030u, 0xFFu, 0u);

    // 1. Reverse-Z red foreground scene across (100..540, 80..400).
    grConstantColorValue(0xFFFF2020u);
    drawQuad(100.0f, 80.0f, 540.0f, 400.0f, 40000.0f, 0.6f);

    // 2. Pyl-style 2D sub-viewport depth clear quad (ooz=0, oow=1,
    // GR_CMP_ALWAYS + grDepthMask(FXTRUE)) across (160..320, 120..280).
    grDepthBufferFunction(GR_CMP_ALWAYS);
    grConstantColorValue(0xFF000000u);
    drawQuad(160.0f, 120.0f, 320.0f, 280.0f, 0.0f, 1.0f);

    // 3. Zoomed Reverse-Z green 3D pass (ooz=12000 < 32768) inside the cleared
    // sub-viewport. Must pass GR_CMP_GEQUAL against cleared depth 0.
    grDepthBufferFunction(GR_CMP_GEQUAL);
    grConstantColorValue(0xFF20E040u);
    drawQuad(180.0f, 140.0f, 300.0f, 260.0f, 12000.0f, 0.2f);

    // 4. Unclipped 2D overlay with depth writes disabled and far-out-of-range
    // ooz (-50000): must render blue without clipping and without altering Z.
    grDepthBufferFunction(GR_CMP_ALWAYS);
    grDepthMask(FXFALSE);
    grConstantColorValue(0xFF2040FFu);
    drawQuad(400.0f, 140.0f, 460.0f, 200.0f, -50000.0f, 1.0f);
    grDepthMask(FXTRUE);

    GrLfbInfo_t colorInfo{};
    colorInfo.size = sizeof(colorInfo);
    REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &colorInfo) == FXTRUE);
    REQUIRE(colorInfo.lfbPtr != nullptr);

    uint32_t r = 0, g = 0, b = 0;
    // Zoomed quad center (240, 200) -> green.
    readRgb565(colorInfo, 240u, 200u, r, g, b);
    CHECK(g >= 200u);
    CHECK(r <= 48u);
    CHECK(b <= 80u);

    // Cleared sub-rect margin (168, 128) -> black.
    readRgb565(colorInfo, 168u, 128u, r, g, b);
    CHECK(r <= 16u);
    CHECK(g <= 16u);
    CHECK(b <= 16u);

    // Outer red scene (120, 100) -> red.
    readRgb565(colorInfo, 120u, 100u, r, g, b);
    CHECK(r >= 220u);
    CHECK(g <= 48u);
    CHECK(b <= 48u);

    // Read-only GR_CMP_ALWAYS overlay (430, 170) -> blue.
    readRgb565(colorInfo, 430u, 170u, r, g, b);
    CHECK(b >= 220u);
    CHECK(r <= 48u);

    REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    GrLfbInfo_t auxInfo{};
    auxInfo.size = sizeof(auxInfo);
    REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                      GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &auxInfo) == FXTRUE);
    REQUIRE(auxInfo.lfbPtr != nullptr);
    auto readAux = [&](uint32_t x, uint32_t y) -> uint16_t {
      const auto* row = reinterpret_cast<const uint16_t*>(
          static_cast<const uint8_t*>(auxInfo.lfbPtr) +
          static_cast<size_t>(y) * auxInfo.strideInBytes);
      return row[x];
    };
    CHECK(readAux(168u, 128u) == 0u);
    const uint16_t zoomedZ = readAux(240u, 200u);
    CHECK(zoomedZ >= 11900u);
    CHECK(zoomedZ <= 12100u);
    const uint16_t overlayZ = readAux(430u, 170u);
    CHECK(overlayZ >= 39900u);
    CHECK(overlayZ <= 40100u);
    REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);

    grBufferSwap(0);
    grSstWinClose();
    grGlideShutdown();
  }
  CHECK(testedBackends >= 1);
#endif
}

TEST_CASE(
    "grAlphaCombine LOCAL_ALPHA evaluates local alpha in Software rasterizer "
    "(Scorched Planet QUIT modal regression)",
    "[Glide2][Combiner][Software]") {
  // Scorched Planet (RenderWare rwdlvood.dll) draws 3D menu icons (e.g. the
  // red checkmark/X on the QUIT GAME dialog) with:
  //   grConstantColorValue(0xFFF04040)
  //   grColorCombine(LOCAL, ZERO, CONSTANT, CONSTANT, FXFALSE)
  //   grAlphaCombine(LOCAL_ALPHA, ZERO, CONSTANT, CONSTANT, FXFALSE)
  //   grAlphaBlendFunction(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ZERO)
  // Missing case 2 (GR_COMBINE_FUNCTION_LOCAL_ALPHA) in SoftwareBackend left
  // finalA == 0.0f, making blended 3D UI elements invisible.
  const char* prevBackendEnv = std::getenv("GLIDE_NG_BACKEND");
  const std::string savedBackend = prevBackendEnv ? prevBackendEnv : "";
  const bool hadBackend = (prevBackendEnv != nullptr);
  const char* prevSimdEnv = std::getenv("GLIDE_NG_SW_SIMD");
  const std::string savedSimd = prevSimdEnv ? prevSimdEnv : "";
  const bool hadSimd = (prevSimdEnv != nullptr);

  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);
  ::setenv("GLIDE_NG_BACKEND", "software", 1);

  for (const char* simdTier : {"scalar", "avx2", "avx512"}) {
    ::setenv("GLIDE_NG_SW_SIMD", simdTier, 1);
    grGlideInit();
    grSstSelect(0);
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);

    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grCullMode(GR_CULL_DISABLE);
    grAlphaTestFunction(GR_CMP_ALWAYS);
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    grConstantColorValue(0xFFF04040u);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT,
                   FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT,
                   FXFALSE);
    grBufferClear(0xFF000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    GrVertex v0{}, v1{}, v2{};
    v0.x = 100.0f; v0.y = 100.0f; v0.oow = 1.0f;
    v1.x = 300.0f; v1.y = 100.0f; v1.oow = 1.0f;
    v2.x = 100.0f; v2.y = 300.0f; v2.oow = 1.0f;
    grDrawTriangle(&v0, &v1, &v2);

    // Also exercise the general (non-fast-path) alpha combiner via invert=FXTRUE
    // with constant alpha = 0x00 -> inverted to 0xFF (opaque green).
    grConstantColorValue(0x0020E020u);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT,
                   FXTRUE);
    GrVertex g0{}, g1{}, g2{};
    g0.x = 350.0f; g0.y = 100.0f; g0.oow = 1.0f;
    g1.x = 550.0f; g1.y = 100.0f; g1.oow = 1.0f;
    g2.x = 350.0f; g2.y = 300.0f; g2.oow = 1.0f;
    grDrawTriangle(&g0, &g1, &g2);

    grBufferSwap(0);

    uint32_t pxRed = 0, pxGreen = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 150, 150, 1, 1, 4,
                            &pxRed) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 400, 150, 1, 1, 4,
                            &pxGreen) == FXTRUE);

    INFO("SIMD tier: " << simdTier);
    CHECK(((pxRed >> 16) & 0xFFu) >= 220u);
    CHECK(((pxRed >> 8) & 0xFFu) <= 80u);
    CHECK(((pxGreen >> 8) & 0xFFu) >= 200u);
    CHECK(((pxGreen >> 16) & 0xFFu) <= 60u);

    grSstWinClose();
    grGlideShutdown();
  }

  if (hadSimd)
    ::setenv("GLIDE_NG_SW_SIMD", savedSimd.c_str(), 1);
  else
    ::unsetenv("GLIDE_NG_SW_SIMD");
  if (hadBackend)
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  else
    ::unsetenv("GLIDE_NG_BACKEND");
}

TEST_CASE("Glide 2.x: grTexCombineFunction supports DETAIL and TRILINEAR_ODD/EVEN",
          "[Glide2][Texture][Combiner][Regression]") {
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);

  // Two distinct 16x16 RGB565 textures: TMU0 = RED, TMU1 = GREEN
  uint16_t redTex[16 * 16];
  uint16_t greenTex[16 * 16];
  for (int i = 0; i < 16 * 16; ++i) {
    redTex[i] = 0xF800u;
    greenTex[i] = 0x07E0u;
  }
  GrTexInfo info{};
  info.smallLod = GR_LOD_16;
  info.largeLod = GR_LOD_16;
  info.aspectRatio = GR_ASPECT_1x1;
  info.format = GR_TEXFMT_RGB_565;

  info.data = redTex;
  grTexDownloadMipMap(GR_TMU0, 0x0u, GR_MIPMAPLEVELMASK_BOTH, &info);
  grTexSource(GR_TMU0, 0x0u, GR_MIPMAPLEVELMASK_BOTH, &info);

  info.data = greenTex;
  grTexDownloadMipMap(GR_TMU1, 0x0u, GR_MIPMAPLEVELMASK_BOTH, &info);
  grTexSource(GR_TMU1, 0x0u, GR_MIPMAPLEVELMASK_BOTH, &info);

  grTexCombineFunction(GR_TMU1, GR_TEXTURECOMBINE_DECAL);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grConstantColorValue(0xFFFFFFFFu);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);

  auto drawSampledQuad = [&]() {
    grBufferClear(0xFF000000u, 0, 0xFFFFu);
    GrVertex a{}, b{}, c{}, d{};
    a.x = 100.0f; a.y = 100.0f; a.oow = 1.0f; a.tmuvtx[0].sow = 0.0f;   a.tmuvtx[0].tow = 0.0f;   a.tmuvtx[1].sow = 0.0f;   a.tmuvtx[1].tow = 0.0f;
    b.x = 200.0f; b.y = 100.0f; b.oow = 1.0f; b.tmuvtx[0].sow = 255.0f; b.tmuvtx[0].tow = 0.0f;   b.tmuvtx[1].sow = 255.0f; b.tmuvtx[1].tow = 0.0f;
    c.x = 200.0f; c.y = 200.0f; c.oow = 1.0f; c.tmuvtx[0].sow = 255.0f; c.tmuvtx[0].tow = 255.0f; c.tmuvtx[1].sow = 255.0f; c.tmuvtx[1].tow = 255.0f;
    d.x = 100.0f; d.y = 200.0f; d.oow = 1.0f; d.tmuvtx[0].sow = 0.0f;   d.tmuvtx[0].tow = 255.0f; d.tmuvtx[1].sow = 0.0f;   d.tmuvtx[1].tow = 255.0f;
    grDrawTriangle(&a, &b, &c);
    grDrawTriangle(&a, &c, &d);
    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_BACKBUFFER, 150, 150, 1, 1, 4, &px) ==
            FXTRUE);
    return px;
  };

  // Switch from ZERO -> TRILINEAR_ODD / TRILINEAR_EVEN / DETAIL / DETAIL_OTHER:
  // none of these may leave stale ZERO (black) active.
  for (GrTextureCombineFnc_t fn : {GR_TEXTURECOMBINE_TRILINEAR_ODD,
                                   GR_TEXTURECOMBINE_TRILINEAR_EVEN,
                                   GR_TEXTURECOMBINE_DETAIL,
                                   GR_TEXTURECOMBINE_DETAIL_OTHER}) {
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ZERO);
    grTexCombineFunction(GR_TMU0, fn);
    const uint32_t px = drawSampledQuad();
    const uint32_t r = (px >> 16) & 0xFFu;
    const uint32_t g = (px >> 8) & 0xFFu;
    INFO("GrTextureCombineFnc_t=" << fn << " px=0x" << std::hex << px);
    CHECK((r + g) >= 200u);
  }

  // Verify GR_TEXTURECOMBINE_ONE (ZERO + rgbInvert=FXTRUE) outputs white and
  // survives a grGlideGetState / grGlideSetState round-trip.
  grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ZERO);
  grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ONE);
  {
    const uint32_t px = drawSampledQuad();
    CHECK(((px >> 16) & 0xFFu) >= 245u);
    CHECK(((px >> 8) & 0xFFu) >= 245u);
    CHECK((px & 0xFFu) >= 245u);
  }
  GrState saved{};
  grGlideGetState(&saved);
  grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_ZERO);
  grGlideSetState(&saved);
  {
    const uint32_t px = drawSampledQuad();
    CHECK(((px >> 16) & 0xFFu) >= 245u);
    CHECK(((px >> 8) & 0xFFu) >= 245u);
    CHECK((px & 0xFFu) >= 245u);
  }

  grSstWinClose();
  grGlideShutdown();
}

TEST_CASE("Glide 2.x: GR_COMBINE_LOCAL_DEPTH routes iterated ooz to ACU a_local",
          "[Glide2][Combiner][Depth]") {
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0x40FF0000u);  // A=64 so fallback to constant is distinct

  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_DEPTH, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  auto mk = [](float x, float y, float ooz) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.ooz = ooz;
    v.oow = 1.0f;
    v.a = 255.0f;
    return v;
  };
  GrVertex a = mk(100.0f, 100.0f, 32768.0f);
  GrVertex b = mk(200.0f, 100.0f, 32768.0f);
  GrVertex c = mk(200.0f, 200.0f, 32768.0f);
  GrVertex d = mk(100.0f, 200.0f, 32768.0f);
  grDrawTriangle(&a, &b, &c);
  grDrawTriangle(&a, &c, &d);

  uint32_t px = 0;
  REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_BACKBUFFER, 150, 150, 1, 1, 4, &px) ==
          FXTRUE);
  const uint32_t r = (px >> 16) & 0xFFu;
  const uint32_t g = (px >> 8) & 0xFFu;
  const uint32_t bl = px & 0xFFu;
  CHECK(r >= 116u);
  CHECK(r <= 140u);
  CHECK(g >= 116u);
  CHECK(g <= 140u);
  CHECK(bl >= 116u);
  CHECK(bl <= 140u);

  grSstWinClose();
  grGlideShutdown();
}

TEST_CASE("Glide 2.x: grTexTextureMemRequired honors GR_MIPMAPLEVELMASK ODD/EVEN/BOTH",
          "[Glide2][Texture][MemRequired]") {
  grGlideInit();
  grSstSelect(0);
  GrTexInfo ti{};
  ti.largeLod = GR_LOD_16;
  ti.smallLod = GR_LOD_4;
  ti.aspectRatio = GR_ASPECT_1x1;
  ti.format = GR_TEXFMT_RGB_565;

  const FxU32 both = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &ti);
  const FxU32 odd = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_ODD, &ti);
  const FxU32 even = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_EVEN, &ti);
  CHECK(both == 672u);
  CHECK(odd == 128u);   // LOD 8 (8x8x2)
  CHECK(even == 544u);  // LOD 16 (16x16x2) + LOD 4 (4x4x2)
  CHECK(odd + even == both);

  grGlideShutdown();
}

TEST_CASE("Glide 2.x: LFB write color format, byte swizzle, and constant depth",
          "[Glide2][LFB][Swizzle]") {
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);

  // 1. grLfbWriteColorFormat(ABGR): 0xFF0000FF -> Red
  grLfbWriteColorFormat(GR_COLORFORMAT_ABGR);
  GrLfbInfo_t info{};
  info.size = sizeof(info);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_8888, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &info) == FXTRUE);
  reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(info.lfbPtr) +
                              40u * info.strideInBytes)[40] = 0xFF0000FFu;
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  grLfbWriteColorFormat(GR_COLORFORMAT_ARGB);

  // 2. grLfbWriteColorSwizzle(bytes=TRUE): 0x00F8 -> 0xF800 (Red)
  grLfbWriteColorSwizzle(FXTRUE, FXFALSE);
  info.size = sizeof(info);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &info) == FXTRUE);
  reinterpret_cast<uint16_t*>(reinterpret_cast<uint8_t*>(info.lfbPtr) +
                              40u * info.strideInBytes)[60] = 0x00F8u;
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  grLfbWriteColorSwizzle(FXFALSE, FXFALSE);

  uint16_t pxAbgr = 0, pxSwiz = 0;
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 40, 40, 1, 1, 2, &pxAbgr) ==
          FXTRUE);
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 60, 40, 1, 1, 2, &pxSwiz) ==
          FXTRUE);
  CHECK(pxAbgr == 0xF800u);
  CHECK(pxSwiz == 0xF800u);

  grSstWinClose();
  grGlideShutdown();
}

TEST_CASE("Glide 2.x: GR_LFBWRITEMODE_565_DEPTH commits color and aux depth",
          "[Glide2][LFB][Depth565]") {
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);

  GrLfbInfo_t info{};
  info.size = sizeof(info);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_565_DEPTH, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &info) == FXTRUE);
  const uint32_t word = (0x4000u << 16) | 0xF800u;  // Z=0x4000 + Red
  for (uint32_t y = 40; y < 80; ++y) {
    auto* row = reinterpret_cast<uint32_t*>(
        reinterpret_cast<uint8_t*>(info.lfbPtr) + y * info.strideInBytes);
    for (uint32_t x = 40; x < 80; ++x) row[x] = word;
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);

  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  auto drawQ = [](float x0, float x1, float ooz) {
    GrVertex v[4]{};
    v[0].x = x0; v[0].y = 40.0f; v[0].ooz = ooz; v[0].oow = 1.0f;
    v[1].x = x1; v[1].y = 40.0f; v[1].ooz = ooz; v[1].oow = 1.0f;
    v[2].x = x1; v[2].y = 80.0f; v[2].ooz = ooz; v[2].oow = 1.0f;
    v[3].x = x0; v[3].y = 80.0f; v[3].ooz = ooz; v[3].oow = 1.0f;
    grDrawTriangle(&v[0], &v[1], &v[2]);
    grDrawTriangle(&v[0], &v[2], &v[3]);
  };
  grConstantColorValue(0xFF00FF00u);
  drawQ(40.0f, 60.0f, 32768.0f);  // 0x8000 > 0x4000 -> rejected (stays Red)
  grConstantColorValue(0xFF0000FFu);
  drawQ(60.0f, 80.0f, 8192.0f);   // 0x2000 < 0x4000 -> passes (turns Blue)

  uint16_t pxRej = 0, pxPass = 0;
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 50, 60, 1, 1, 2, &pxRej) == FXTRUE);
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 70, 60, 1, 1, 2, &pxPass) == FXTRUE);
  CHECK(pxRej == 0xF800u);
  CHECK(pxPass == 0x001Fu);

  grSstWinClose();
  grGlideShutdown();
}

TEST_CASE("Glide 2.x: grTexDownloadMipMapLevel filters by EVEN/ODD parity mask",
          "[Glide2][Texture][EvenOddLevel]") {
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);

  std::vector<uint16_t> lod16(256, 0xF800u);  // Red
  std::vector<uint16_t> lod8g(64, 0x07E0u);   // Green (valid ODD)
  std::vector<uint16_t> lod8b(64, 0x001Fu);   // Blue (decoy with EVEN mask)
  std::vector<uint16_t> lod4(16, 0xFFE0u);    // Yellow

  const FxU32 addr = grTexMinAddress(GR_TMU0);
  grTexDownloadMipMapLevel(GR_TMU0, addr, GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN,
                           lod16.data());
  grTexDownloadMipMapLevel(GR_TMU0, addr, GR_LOD_8, GR_LOD_16, GR_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_ODD,
                           lod8g.data());
  grTexDownloadMipMapLevel(GR_TMU0, addr, GR_LOD_8, GR_LOD_16, GR_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN,
                           lod8b.data());  // Must be ignored!
  grTexDownloadMipMapLevel(GR_TMU0, addr, GR_LOD_4, GR_LOD_16, GR_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN,
                           lod4.data());

  GrTexInfo ti{};
  ti.largeLod = GR_LOD_16;
  ti.smallLod = GR_LOD_4;
  ti.aspectRatio = GR_ASPECT_1x1;
  ti.format = GR_TEXFMT_RGB_565;
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
               FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  GrVertex v[4]{};
  v[0].x = 40; v[0].y = 40; v[0].oow = 1; v[0].tmuvtx[0].sow = 0;   v[0].tmuvtx[0].tow = 0;
  v[1].x = 48; v[1].y = 40; v[1].oow = 1; v[1].tmuvtx[0].sow = 256; v[1].tmuvtx[0].tow = 0;
  v[2].x = 48; v[2].y = 48; v[2].oow = 1; v[2].tmuvtx[0].sow = 256; v[2].tmuvtx[0].tow = 256;
  v[3].x = 40; v[3].y = 48; v[3].oow = 1; v[3].tmuvtx[0].sow = 0;   v[3].tmuvtx[0].tow = 256;
  grDrawTriangle(&v[0], &v[1], &v[2]);
  grDrawTriangle(&v[0], &v[2], &v[3]);

  uint16_t px = 0;
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 44, 44, 1, 1, 2, &px) == FXTRUE);
  CHECK(px == 0x07E0u);  // Must remain Green!

  grSstWinClose();
  grGlideShutdown();
}

TEST_CASE("Glide 2.x: cross-thread grBufferClear on init thread does not block render thread",
          "[Glide2][GLES][CrossThreadInitClear]") {
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) ==
          FXTRUE);
  // Mimic BugRiders (VOODOO.DLL): setup thread calls gamma + initial clear +
  // render buffer selection before handing off all rendering to a worker thread.
  grGammaCorrectionValue(1.0f);
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grRenderBuffer(GR_BUFFER_BACKBUFFER);

  uint16_t workerPx = 0;
  FxBool readOk = FXFALSE;
  std::thread renderThread([&]() {
    grBufferClear(0x00000000u, 0, 0xFFFFu);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grConstantColorValue(0xFF00FF00u);  // Green
    GrVertex v[4]{};
    v[0].x = 40.0f; v[0].y = 40.0f; v[0].oow = 1.0f;
    v[1].x = 80.0f; v[1].y = 40.0f; v[1].oow = 1.0f;
    v[2].x = 80.0f; v[2].y = 80.0f; v[2].oow = 1.0f;
    v[3].x = 40.0f; v[3].y = 80.0f; v[3].oow = 1.0f;
    grDrawTriangle(&v[0], &v[1], &v[2]);
    grDrawTriangle(&v[0], &v[2], &v[3]);
    grBufferSwap(0);
    readOk = grLfbReadRegion(GR_BUFFER_FRONTBUFFER, 60, 60, 1, 1, 2, &workerPx);
  });
  renderThread.join();

  REQUIRE(readOk == FXTRUE);
  CHECK(workerPx == 0x07E0u);

  grSstWinClose();
  grGlideShutdown();
}



