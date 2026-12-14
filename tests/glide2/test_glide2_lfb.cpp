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
#include "core/CpuAuxDepthShadow.h"
#include "core/IniConfigLoader.h"
#include "core/LfbManager.h"
#include "core/Logger.h"
#include "core/MathUtils.h"
#include "core/SimdDispatch.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"
#include "core/VertexLayout.h"
#include "core/WrapperConfig.h"
#include "backends/GlideStateTracker.h"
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

TEST_CASE("Glide 2.x: LFB Access, 1024-px Stride & Aperture Safety", "[Glide2][LFB]") {
  SECTION("Direct LFB read/write access") {
#ifdef __linux__
  void* handle = OpenGlide2Handle();
  REQUIRE(handle != nullptr);

  using GlideInitFunc = void (*)(void);
  using SstSelectFunc = void (*)(int);
  using WinOpenFunc = FxBool (*)(FxU32, GrScreenResolution_t, GrScreenRefresh_t,
                                 GrColorFormat_t, GrOriginLocation_t, int, int);
  using BufferClearFunc = void (*)(GrColor_t, GrAlpha_t, FxU16);
  using LfbReadRegionFunc =
      FxBool (*)(GrBuffer_t, FxU32, FxU32, FxU32, FxU32, FxU32, void*);
  using GlideShutdownFunc = void (*)(void);

  using LfbLockFunc = FxBool (*)(GrLock_t, GrBuffer_t, GrLfbWriteMode_t,
                                 GrOriginLocation_t, FxBool, GrLfbInfo_t*);
  using LfbUnlockFunc = FxBool (*)(GrLock_t, GrBuffer_t);
  using LfbWriteRegionFunc = FxBool (*)(GrBuffer_t, FxU32, FxU32, GrLfbSrcFmt_t,
                                        FxU32, FxU32, FxI32, void*);
  using DitherModeFunc = void (*)(GrDitherMode_t);

  auto glideInit = (GlideInitFunc)dlsym(handle, "grGlideInit");
  auto sstSelect = (SstSelectFunc)dlsym(handle, "grSstSelect");
  auto winOpen = (WinOpenFunc)dlsym(handle, "grSstWinOpen");
  auto bufferClear = (BufferClearFunc)dlsym(handle, "grBufferClear");
  auto readLfb = (LfbReadRegionFunc)dlsym(handle, "grLfbReadRegion");
  auto shutdown = (GlideShutdownFunc)dlsym(handle, "grGlideShutdown");

  auto lfbLock = (LfbLockFunc)dlsym(handle, "grLfbLock");
  auto lfbUnlock = (LfbUnlockFunc)dlsym(handle, "grLfbUnlock");
  auto lfbWriteRegion = (LfbWriteRegionFunc)dlsym(handle, "grLfbWriteRegion");
  auto ditherMode = (DitherModeFunc)dlsym(handle, "grDitherMode");

  REQUIRE(glideInit != nullptr);
  REQUIRE(sstSelect != nullptr);
  REQUIRE(winOpen != nullptr);
  REQUIRE(bufferClear != nullptr);
  REQUIRE(readLfb != nullptr);
  REQUIRE(shutdown != nullptr);
  REQUIRE(lfbLock != nullptr);
  REQUIRE(lfbUnlock != nullptr);
  REQUIRE(lfbWriteRegion != nullptr);
  REQUIRE(ditherMode != nullptr);

  glideInit();
  sstSelect(0);
  FxBool openOk = winOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                          GR_COLORFORMAT_ABGR, GR_ORIGIN_UPPER_LEFT, 2, 1);
  REQUIRE(openOk == FXTRUE);

  SECTION("SDK parity (11): LFB Direct Lock & Copy") {
    ditherMode(GR_DITHER_DISABLE);

    // Create Source 64x64 565 procedural pattern
    std::vector<uint16_t> colorBuf(64 * 64);
    for (int y = 0; y < 64; y++) {
      for (int x = 0; x < 64; x++) {
        uint8_t red = x << 2;
        uint8_t grn = y << 2;
        uint8_t blu = (x + y) << 1;
        uint16_t color = (red & 0xF8) << 8;
        color |= (grn & 0xFC) << 3;
        color |= (blu & 0xF8) >> 3;
        colorBuf[y * 64 + x] = color;
      }
    }

    bufferClear(0x00, 0, 0);

    GrLfbInfo_t info;
    info.size = sizeof(GrLfbInfo_t);

    // Lock back buffer for writing
    FxBool lockWriteOk =
        lfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565,
                GR_ORIGIN_UPPER_LEFT, FXFALSE, &info);
    REQUIRE(lockWriteOk == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);

    int startX = 100;
    int startY = 100;

    // Write image directly to LFB
    for (int y = 0; y < 64; y++) {
      for (int x = 0; x < 64; x++) {
        uint16_t* pixel =
            (uint16_t*)(((char*)info.lfbPtr) +
                        (y + startY) * info.strideInBytes + (x + startX) * 2);
        *pixel = colorBuf[y * 64 + x];
      }
    }
    lfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);

    // Lock back buffer for reading
    FxBool lockReadOk =
        lfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_ANY,
                GR_ORIGIN_UPPER_LEFT, FXFALSE, &info);
    REQUIRE(lockReadOk == FXTRUE);

    // Grab image back from LFB
    std::vector<uint16_t> grabBuf(64 * 64, 0);
    for (int y = 0; y < 64; y++) {
      for (int x = 0; x < 64; x++) {
        uint16_t* pixel =
            (uint16_t*)(((char*)info.lfbPtr) +
                        (y + startY) * info.strideInBytes + (x + startX) * 2);
        grabBuf[y * 64 + x] = *pixel;
      }
    }
    lfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);

    // Assert byte-for-byte identity
    REQUIRE(std::memcmp(colorBuf.data(), grabBuf.data(), colorBuf.size() * 2) ==
            0);
  }

  SECTION("SDK parity (26): LFB Region Copying & Formats") {
    ditherMode(GR_DITHER_DISABLE);

    // Generate a 256x256 procedural 565 source pattern in memory
    std::vector<uint16_t> textureData(256 * 256);
    for (int y = 0; y < 256; y++) {
      for (int x = 0; x < 256; x++) {
        uint8_t red = x;
        uint8_t grn = y;
        uint8_t blu = x + y;
        textureData[y * 256 + x] =
            ((red & 0xF8) << 8) | ((grn & 0xFC) << 3) | ((blu & 0xF8) >> 3);
      }
    }

    // Helper function for converting our procedural texture to various formats
    auto imageConvert = [](void* dst, void* src, GrLfbSrcFmt_t format,
                           uint32_t* outBpp) {
      uint16_t* srcData = (uint16_t*)src;
      uint16_t* shortData = (uint16_t*)dst;
      uint32_t* longData = (uint32_t*)dst;

      switch (format) {
        case GR_LFB_SRC_FMT_565:
        case GR_LFB_SRC_FMT_555:
        case GR_LFB_SRC_FMT_1555:
          *outBpp = 2;
          break;
        case GR_LFB_SRC_FMT_888:
        case GR_LFB_SRC_FMT_8888:
        case GR_LFB_SRC_FMT_565_DEPTH:
        case GR_LFB_SRC_FMT_1555_DEPTH:
        case GR_LFB_SRC_FMT_555_DEPTH:
          *outBpp = 4;
          break;
        default:
          *outBpp = 2;
          break;
      }

      for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
          uint16_t shortColor = srcData[y * 256 + x];
          uint32_t longColor = shortColor;

          switch (format) {
            case GR_LFB_SRC_FMT_565:
              shortData[y * 256 + x] = shortColor;
              break;
            case GR_LFB_SRC_FMT_555:
            case GR_LFB_SRC_FMT_1555:
              shortColor = ((0x8000) | ((shortColor >> 1) & 0x7C00) |
                            ((shortColor >> 1) & 0x03E0) | (shortColor & 0x1F));
              shortData[y * 256 + x] = shortColor;
              break;
            case GR_LFB_SRC_FMT_888:
            case GR_LFB_SRC_FMT_8888:
              longColor = ((0xFF000000) | ((longColor << 8) & 0x00F80000) |
                           ((longColor << 5) & 0x0000FC00) |
                           ((longColor << 3) & 0x000000F8));
              longData[y * 256 + x] = longColor;
              break;
            case GR_LFB_SRC_FMT_565_DEPTH:
              longData[y * 256 + x] = longColor;
              break;
            case GR_LFB_SRC_FMT_1555_DEPTH:
            case GR_LFB_SRC_FMT_555_DEPTH:
              longColor =
                  ((0x00008000) | ((longColor >> 1) & 0x00007C00) |
                   ((longColor >> 1) & 0x000003E0) | (longColor & 0x0000001F));
              longData[y * 256 + x] = longColor;
              break;
            default:
              break;
          }
        }
      }
    };

    const GrLfbSrcFmt_t validFormats[] = {
        GR_LFB_SRC_FMT_565,       GR_LFB_SRC_FMT_555,
        GR_LFB_SRC_FMT_1555,      GR_LFB_SRC_FMT_888,
        GR_LFB_SRC_FMT_8888,      GR_LFB_SRC_FMT_565_DEPTH,
        GR_LFB_SRC_FMT_555_DEPTH, GR_LFB_SRC_FMT_1555_DEPTH};

    std::vector<uint32_t> imageBuffer(256 * 256);

    for (auto sourceFormat : validFormats) {
      std::memset(imageBuffer.data(), 0, imageBuffer.size() * 4);
      uint32_t bpp = 0;
      imageConvert(imageBuffer.data(), textureData.data(), sourceFormat, &bpp);

      bufferClear(0x00303030, 0, 0);

      FxBool writeOk = lfbWriteRegion(GR_BUFFER_BACKBUFFER, 0, 0, sourceFormat,
                                      256, 256, 256 * bpp, imageBuffer.data());
      REQUIRE(writeOk == FXTRUE);

      if (sourceFormat == GR_LFB_SRC_FMT_565) {
        std::vector<uint16_t> readImage(256 * 256, 0xFFFF);
        FxBool readOk = readLfb(GR_BUFFER_BACKBUFFER, 0, 0, 256, 256, 256 * 2,
                                readImage.data());
        REQUIRE(readOk == FXTRUE);

        REQUIRE(std::memcmp(imageBuffer.data(), readImage.data(),
                            256 * 256 * 2) == 0);
      }
    }
  }

  shutdown();
  ::dlclose(handle);
#endif
  }

  SECTION("SST-1/CVG fixed 1024-px stride & guTexMemReset filter/clamp persistence") {
#ifdef __linux__
  const char* prevBackend = std::getenv("GLIDE_NG_BACKEND");
  std::string savedBackend = prevBackend ? prevBackend : "";
  const bool hadPrevBackend = (prevBackend != nullptr);

  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);

  SECTION("grLfbLock exposes authentic 1024-pixel SST-1/CVG stride at 640x480") {
    ::setenv("GLIDE_NG_BACKEND", "software", 1);
    grGlideInit();
    grSstSelect(0);
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

    // 16-bit write mode (RGB565): fixed stride = 1024 * 2 = 2048 bytes.
    GrLfbInfo_t info16{};
    info16.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info16) == FXTRUE);
    REQUIRE(info16.lfbPtr != nullptr);
    CHECK(info16.strideInBytes == 2048u);

    // Write using hardcoded y * 1024 + x indexing all the way to bottom row
    // y = 479 without relying on info16.strideInBytes (mirrors 1997 Glide 2.x
    // Programming Guide callers such as Extreme Assault).
    auto* fb16 = static_cast<uint16_t*>(info16.lfbPtr);
    for (uint32_t y = 0; y < 480; ++y) {
      fb16[y * 1024u + 0u] = 0xF800u;    // Red left border
      fb16[y * 1024u + 639u] = 0x07E0u;  // Green right border
    }
    fb16[479u * 1024u + 320u] = 0x001Fu;  // Blue bottom-center pixel
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    grBufferSwap(0);
    uint32_t pxLeft = 0, pxRight = 0, pxBottom = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 0, 479, 1, 1, 4, &pxLeft) ==
            FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 639, 479, 1, 1, 4,
                            &pxRight) == FXTRUE);
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 320, 479, 1, 1, 4,
                            &pxBottom) == FXTRUE);
    CHECK(((pxLeft >> 16) & 0xFFu) >= 240);
    CHECK(((pxLeft >> 8) & 0xFFu) <= 15);
    CHECK(((pxRight >> 8) & 0xFFu) >= 240);
    CHECK((pxRight & 0xFFu) <= 15);
    CHECK((pxBottom & 0xFFu) >= 240);
    CHECK(((pxBottom >> 16) & 0xFFu) <= 15);

    // 32-bit write mode (8888): fixed stride = 1024 * 4 = 4096 bytes.
    GrLfbInfo_t info32{};
    info32.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_8888, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info32) == FXTRUE);
    REQUIRE(info32.lfbPtr != nullptr);
    CHECK(info32.strideInBytes == 4096u);
    auto* fb32 = static_cast<uint32_t*>(info32.lfbPtr);
    fb32[479u * 1024u + 100u] = 0xFFFF00FFu;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    grSstWinClose();
    grGlideShutdown();
  }

  SECTION(
      "guTexMemReset preserves TMU bilinear filter and clamp register state") {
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

      // Configure TMU0 via guTexSource(0) with bilinear + clamp, then call
      // guTexMemReset() just like Extreme Assault does before switching to
      // direct grTexDownloadMipMap() + grTexSource().
      GrMipMapId_t probeId = guTexAllocateMemory(
          GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_RGB_565,
          GR_MIPMAP_DISABLE, GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
          GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
          GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR, 0.0f, FXFALSE);
      REQUIRE(probeId != GR_NULL_MIPMAP_HANDLE);
      guTexSource(probeId);
      guTexMemReset();

      // Upload a 2x2 texel checkerboard via low-level grTexDownloadMipMap
      // (left column black 0x0000, right column white 0xFFFF) stored inside a
      // 16x16 RGB565 texture (left half x<8 black, right half x>=8 white).
      std::vector<uint16_t> tex(16 * 16, 0x0000u);
      for (int y = 0; y < 16; ++y) {
        for (int x = 8; x < 16; ++x) {
          tex[static_cast<size_t>(y) * 16 + x] = 0xFFFFu;
        }
      }
      GrTexInfo tInfo{};
      tInfo.smallLod = GR_LOD_16;
      tInfo.largeLod = GR_LOD_16;
      tInfo.aspectRatio = GR_ASPECT_1x1;
      tInfo.format = GR_TEXFMT_RGB_565;
      tInfo.data = tex.data();
      const FxU32 addr = grTexMinAddress(GR_TMU0);
      grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &tInfo);
      grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &tInfo);
      grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
                   FXFALSE);
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
      grCullMode(GR_CULL_DISABLE);
      grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

      // Draw a wide magnified quad spanning [0..320] x [0..160] mapped tightly
      // across the black->white seam between texel 7 and texel 8.
      // With BILINEAR preserved, pixels inside the transition band contain
      // smooth intermediate grays (40..215). With broken POINT_SAMPLED reset,
      // every single pixel snaps to either 0 or 255!
      auto mkV = [](float x, float y, float s, float t) {
        GrVertex v{};
        v.x = x;
        v.y = y;
        v.oow = 1.0f;
        v.tmuvtx[0].sow = s;
        v.tmuvtx[0].tow = t;
        return v;
      };
      GrVertex q[4] = {
          mkV(0.0f, 0.0f, 0.0f, 0.0f),
          mkV(320.0f, 0.0f, 255.0f, 0.0f),
          mkV(320.0f, 160.0f, 255.0f, 255.0f),
          mkV(0.0f, 160.0f, 0.0f, 255.0f),
      };
      grDrawPolygonVertexList(4, q);

      // Draw a second quad at [0..160] x [200..300] sampling s in [256..512]
      // (outside [0..255]!). With CLAMP preserved, every texel remains WHITE
      // (~255). If guTexMemReset wiped clamp to WRAP, left half would wrap to
      // BLACK (0).
      GrVertex qc[4] = {
          mkV(0.0f, 200.0f, 260.0f, 128.0f),
          mkV(160.0f, 200.0f, 380.0f, 128.0f),
          mkV(160.0f, 300.0f, 380.0f, 128.0f),
          mkV(0.0f, 300.0f, 260.0f, 128.0f),
      };
      grDrawPolygonVertexList(4, qc);
      grBufferSwap(0);

      int intermediateCount = 0;
      for (uint32_t x = 130; x < 190; ++x) {
        uint32_t px = 0;
        REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, x, 80, 1, 1, 4, &px) ==
                FXTRUE);
        const uint32_t r = (px >> 16) & 0xFFu;
        if (r >= 40 && r <= 215) {
          ++intermediateCount;
        }
      }
      INFO("Backend=" << backendName
                      << " intermediateCount=" << intermediateCount);
      CHECK(intermediateCount >= 4);

      uint32_t pxClamp = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 40, 250, 1, 1, 4,
                              &pxClamp) == FXTRUE);
      INFO("Backend=" << backendName << " pxClamp=0x" << std::hex << pxClamp
                      << std::dec);
      CHECK(((pxClamp >> 16) & 0xFFu) >= 240);

      grSstWinClose();
      grGlideShutdown();
    }
  }

  if (hadPrevBackend) {
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  } else {
    ::unsetenv("GLIDE_NG_BACKEND");
  }
#endif
  }

  SECTION("Off-by-one vertical aperture guard padding") {
#if defined(HAVE_GLIDE2_WRAPPER_SYMBOLS) || !defined(_WIN32)
  const char* prevBackend = std::getenv("GLIDE_NG_BACKEND");
  const bool hadPrevBackend = (prevBackend != nullptr);
  const std::string savedBackend = hadPrevBackend ? prevBackend : "";

  ::setenv("GLIDE_NG_BACKEND", "software", 1);
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  // 16-bit write lock (RGB565, fixed 1024-pixel stride -> 2048 B/row).
  // Authentic SST-1/CVG exposes at least 1024 rows (2 MiB @ 16-bit). Guest code
  // with off-by-one LFB blit loops (e.g. y == 480) or full-aperture clears up
  // to y == 1023 must NOT corrupt adjacent heap chunks or visible scanlines.
  GrLfbInfo_t info16{};
  info16.size = sizeof(GrLfbInfo_t);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                    &info16) == FXTRUE);
  REQUIRE(info16.lfbPtr != nullptr);
  REQUIRE(info16.strideInBytes == 2048u);

  auto* fb16 = static_cast<uint16_t*>(info16.lfbPtr);
  // Visible bottom scanline (y = 479) and off-by-one scanline (y = 480) plus
  // the last SST-1 16-bit aperture scanline (y = 1023).
  for (uint32_t x = 0; x < 640u; ++x) {
    fb16[479u * 1024u + x] = 0x07E0u;   // Bright green visible bottom row
    fb16[480u * 1024u + x] = 0x10A2u;   // Off-by-one row (must be absorbed)
    fb16[1023u * 1024u + x] = 0xF800u;  // Last 2 MiB aperture row
  }
  REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

  // Nested re-entrant 16-bit lock should retain pointer & aperture guard.
  GrLfbInfo_t infoNestedA{}, infoNestedB{};
  infoNestedA.size = sizeof(GrLfbInfo_t);
  infoNestedB.size = sizeof(GrLfbInfo_t);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &infoNestedA) == FXTRUE);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &infoNestedB) == FXTRUE);
  CHECK(infoNestedA.lfbPtr == infoNestedB.lfbPtr);
  static_cast<uint16_t*>(infoNestedB.lfbPtr)[480u * 1024u + 10u] = 0x55AAu;
  REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
  REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

  // Visible bottom scanline must survive swap intact.
  grBufferSwap(0);
  uint32_t pxVisible = 0;
  REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 320, 479, 1, 1, 4,
                          &pxVisible) == FXTRUE);
  CHECK(((pxVisible >> 8) & 0xFFu) >= 240);
  CHECK(((pxVisible >> 16) & 0xFFu) <= 15);
  CHECK((pxVisible & 0xFFu) <= 15);

  // Read-only lock also guards trailing off-by-one reads as zero.
  GrLfbInfo_t infoRead{};
  infoRead.size = sizeof(GrLfbInfo_t);
  REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_FRONTBUFFER,
                    GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &infoRead) == FXTRUE);
  REQUIRE(infoRead.lfbPtr != nullptr);
  const auto* rd16 = static_cast<const uint16_t*>(infoRead.lfbPtr);
  CHECK(rd16[480u * 1024u + 0u] == 0u);
  CHECK(rd16[1023u * 1024u + 639u] == 0u);
  REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_FRONTBUFFER) == FXTRUE);

  // 32-bit write lock (8888, fixed 1024-pixel stride -> 4096 B/row -> 4 MiB).
  GrLfbInfo_t info32{};
  info32.size = sizeof(GrLfbInfo_t);
  REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                    GR_LFBWRITEMODE_8888, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                    &info32) == FXTRUE);
  REQUIRE(info32.lfbPtr != nullptr);
  REQUIRE(info32.strideInBytes == 4096u);
  auto* fb32 = static_cast<uint32_t*>(info32.lfbPtr);
  fb32[480u * 1024u + 0u] = 0xDEADBEEFu;
  fb32[1023u * 1024u + 639u] = 0xCAFEBABEu;
  REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

  // Churn large heap allocations matching CpuLfbStaging overlay size to prove
  // allocator metadata was not corrupted.
  std::vector<uint8_t> churnA(640u * 480u * 4u, 0x11u);
  std::vector<uint8_t> churnB(640u * 480u * 4u, 0x22u);
  CHECK(churnA.back() == 0x11u);
  CHECK(churnB.front() == 0x22u);

  grSstWinClose();
  grGlideShutdown();

  if (hadPrevBackend) {
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  } else {
    ::unsetenv("GLIDE_NG_BACKEND");
  }
#endif
  }

}

TEST_CASE("Glide 2.x: LFB & Linear Draw Stride Bounds Validation", "[Glide2][LFB][Bounds]") {
  SECTION("LFB readback stride validation") {
#ifdef __linux__
  void* handle = OpenGlide2Handle();
  REQUIRE(handle != nullptr);

  auto glideInit = (void (*)(void))dlsym(handle, "grGlideInit");
  auto sstSelect = (void (*)(int))dlsym(handle, "grSstSelect");
  auto winOpen = (FxBool (*)(FxU32, GrScreenResolution_t, GrScreenRefresh_t,
                             GrColorFormat_t, GrOriginLocation_t, int,
                             int))dlsym(handle, "grSstWinOpen");
  auto readLfb = (FxBool (*)(GrBuffer_t, FxU32, FxU32, FxU32, FxU32, FxU32,
                             void*))dlsym(handle, "grLfbReadRegion");
  auto shutdown = (void (*)(void))dlsym(handle, "grGlideShutdown");

  REQUIRE(glideInit != nullptr);
  REQUIRE(sstSelect != nullptr);
  REQUIRE(winOpen != nullptr);
  REQUIRE(readLfb != nullptr);
  REQUIRE(shutdown != nullptr);

  glideInit();
  sstSelect(0);
  FxBool openOk = winOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                          GR_COLORFORMAT_ABGR, GR_ORIGIN_UPPER_LEFT, 2, 1);
  REQUIRE(openOk == FXTRUE);

  // We read a 100x100 region.
  // Native/determined format is 16-bit, so required stride is 100 * 2 = 200
  // bytes.
  std::vector<uint8_t> buffer(20000, 0);

  // Test case 1: Pass an invalid stride (100 bytes, which is less than 200)
  FxBool status1 =
      readLfb(GR_BUFFER_BACKBUFFER, 0, 0, 100, 100, 100, buffer.data());
  // It should fail and return FXFALSE to prevent overflow!
  REQUIRE(status1 == FXFALSE);

  // Test case 2: Pass a valid stride (200 bytes)
  FxBool status2 =
      readLfb(GR_BUFFER_BACKBUFFER, 0, 0, 100, 100, 200, buffer.data());
  // It should succeed and return FXTRUE!
  REQUIRE(status2 == FXTRUE);

  shutdown();
  ::dlclose(handle);
#endif
  }

  SECTION("Linear draw stride validation") {
#ifdef __linux__
  void* handle = OpenGlide2Handle();
  REQUIRE(handle != nullptr);

  auto glideInit = (void (*)(void))dlsym(handle, "grGlideInit");
  auto sstSelect = (void (*)(int))dlsym(handle, "grSstSelect");
  auto winOpen = (FxBool (*)(FxU32, GrScreenResolution_t, GrScreenRefresh_t,
                             GrColorFormat_t, GrOriginLocation_t, int,
                             int))dlsym(handle, "grSstWinOpen");
  auto drawVertexArrayLinear = (void (*)(FxU32, FxU32, void*, FxU32))dlsym(
      handle, "grDrawVertexArrayLinear");
  auto shutdown = (void (*)(void))dlsym(handle, "grGlideShutdown");

  REQUIRE(glideInit != nullptr);
  REQUIRE(sstSelect != nullptr);
  REQUIRE(winOpen != nullptr);
  REQUIRE(drawVertexArrayLinear != nullptr);
  REQUIRE(shutdown != nullptr);

  glideInit();
  sstSelect(0);
  FxBool openOk = winOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                          GR_COLORFORMAT_ABGR, GR_ORIGIN_UPPER_LEFT, 2, 1);
  REQUIRE(openOk == FXTRUE);

  // Set a custom layout to simulate active offsets
  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  layout.ResetToGlide2Canonical();  // m_offsetXY = 0, m_offsetRGB = 12, etc.
                                    // (max offset is 48!)
  int32_t maxOffset = layout.GetMaxActiveOffset();
  REQUIRE(maxOffset > 0);

  // Create a buffer for 3 vertices.
  // Stride of 20 bytes is smaller than maxOffset (48 bytes).
  // Calling grDrawVertexArrayLinear with stride = 20 should be caught and
  // rejected!
  std::vector<uint8_t> dummyVertices(300, 0);

  // We check that this call runs without crashing!
  // (In a real legacy app, this would have crashed or corrupted memory because
  // maxOffset > 20) By returning early, the wrapper prevents the out-of-bounds
  // read!
  drawVertexArrayLinear(0, 3, dummyVertices.data(), 20);

  // Now verify that it works fine with a valid stride (64 bytes, which is >=
  // maxOffset)
  drawVertexArrayLinear(0, 3, dummyVertices.data(), 64);

  shutdown();
  ::dlclose(handle);
#endif
  }

}

TEST_CASE("Glide 2.x: Persistent LFB Write-Lock & HUD Overlay", "[Glide2][LFB][Overlay]") {
  SECTION("Persistent write-lock, 3D+HUD overlay & NOIDLE") {
#ifdef __linux__
  const char* prevNoSplash = std::getenv("FX_GLIDE_NO_SPLASH");
  const char* prevPlug = std::getenv("FX_GLIDE_SHAMELESS_PLUG");
  std::string savedNoSplash = prevNoSplash ? prevNoSplash : "";
  std::string savedPlug = prevPlug ? prevPlug : "";
  ::setenv("FX_GLIDE_NO_SPLASH", "1", 1);
  ::unsetenv("FX_GLIDE_SHAMELESS_PLUG");
  struct EnvRestorer {
    bool hadSplash;
    std::string splashVal;
    bool hadPlug;
    std::string plugVal;
    ~EnvRestorer() {
      if (hadSplash)
        ::setenv("FX_GLIDE_NO_SPLASH", splashVal.c_str(), 1);
      else
        ::unsetenv("FX_GLIDE_NO_SPLASH");
      if (hadPlug)
        ::setenv("FX_GLIDE_SHAMELESS_PLUG", plugVal.c_str(), 1);
      else
        ::unsetenv("FX_GLIDE_SHAMELESS_PLUG");
    }
  } restorer{prevNoSplash != nullptr, savedNoSplash, prevPlug != nullptr,
             savedPlug};

  SECTION("Persistent LFB write-lock flushes across grBufferSwap (menus)") {
    grGlideInit();
    grSstSelect(0);
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grDitherMode(GR_DITHER_DISABLE);

    // Carmageddon menu pattern: lock ONCE, draw frame 1, swap, draw frame 2,
    // swap, without calling grLfbUnlock between swaps.
    GrLfbInfo_t info{};
    info.size = sizeof(info);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info) == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);
    REQUIRE(info.strideInBytes >= 640 * 2);

    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    // Frame 1: draw a pure RED (0xF800) rectangle at x=[100..200), y=[100..150)
    for (uint32_t y = 100; y < 150; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
      for (uint32_t x = 100; x < 200; ++x) {
        row[x] = 0xF800u;
      }
    }
    grBufferSwap(0);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 150, 125, 1, 1, 4, &px) ==
            FXTRUE);
    REQUIRE(((px >> 16) & 0xFFu) >= 240);  // R
    REQUIRE(((px >> 8) & 0xFFu) <= 10);    // G
    REQUIRE((px & 0xFFu) <= 10);           // B

    // Frame 2 (still locked! no grLfbUnlock!): clear and draw pure GREEN
    // (0x07E0) at x=[300..400), y=[200..250).
    grBufferClear(0x00000000, 0, GR_WDEPTHVALUE_FARTHEST);
    for (uint32_t y = 200; y < 250; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
      for (uint32_t x = 300; x < 400; ++x) {
        row[x] = 0x07E0u;
      }
    }
    grBufferSwap(0);

    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 350, 225, 1, 1, 4, &px) ==
            FXTRUE);
    REQUIRE(((px >> 16) & 0xFFu) <= 10);   // R
    REQUIRE(((px >> 8) & 0xFFu) >= 240);   // G
    REQUIRE((px & 0xFFu) <= 10);           // B

    // Frame 1's old pixels should NOT have leaked into Frame 2 (staging reset
    // to sentinel after swap).
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 150, 125, 1, 1, 4, &px) ==
            FXTRUE);
    REQUIRE((px & 0x00FFFFFFu) == 0x00000000u);

    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    grSstWinClose();
    grGlideShutdown();
  }

  SECTION("3D geometry + persistent 2D HUD overlay + Shameless Plug") {
    ::setenv("FX_GLIDE_SHAMELESS_PLUG", "1", 1);
    grGlideInit();
    grSstSelect(0);
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grDitherMode(GR_DITHER_DISABLE);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

    GrLfbInfo_t info{};
    info.size = sizeof(info);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info) == FXTRUE);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);

    for (int frame = 0; frame < 2; ++frame) {
      grBufferClear(0x00000000, 0, GR_WDEPTHVALUE_FARTHEST);
      // Draw large 3D GREEN triangle covering (320, 200) and extending into the
      // HUD/plug scanline band at (320, 425) to verify untouched pixels on the
      // same scanlines as the sparse overlay remain green.
      grConstantColorValue(0xFF00FF00);
      GrVertex a{}, b{}, c{};
      a.x = 120.0f;
      a.y = 60.0f;
      a.oow = 1.0f;
      b.x = 520.0f;
      b.y = 60.0f;
      b.oow = 1.0f;
      c.x = 320.0f;
      c.y = 460.0f;
      c.oow = 1.0f;
      grDrawTriangle(&a, &b, &c);

      // Write 2D HUD bar at y=[410..440), x=[40..240) via persistent LFB ptr:
      // frame 0 = RED (0xF800), frame 1 = BLUE (0x001F).
      const uint16_t hudColor = (frame == 0) ? 0xF800u : 0x001Fu;
      for (uint32_t y = 410; y < 440; ++y) {
        auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
        for (uint32_t x = 40; x < 240; ++x) {
          row[x] = hudColor;
        }
      }

      grBufferSwap(0);

      // 1. 3D triangle interior (both outside and inside the HUD scanline band)
      // must still be GREEN (NOT clobbered by sparse LFB overlay!).
      uint32_t px3d = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 320, 200, 1, 1, 4,
                              &px3d) == FXTRUE);
      REQUIRE(((px3d >> 16) & 0xFFu) <= 10);
      REQUIRE(((px3d >> 8) & 0xFFu) >= 240);
      REQUIRE((px3d & 0xFFu) <= 10);

      uint32_t px3dInBand = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 320, 425, 1, 1, 4,
                              &px3dInBand) == FXTRUE);
      REQUIRE(((px3dInBand >> 16) & 0xFFu) <= 10);
      REQUIRE(((px3dInBand >> 8) & 0xFFu) >= 240);
      REQUIRE((px3dInBand & 0xFFu) <= 10);

      // 2. 2D HUD bar must be visible with the current frame's color
      uint32_t pxHud = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 140, 425, 1, 1, 4,
                              &pxHud) == FXTRUE);
      if (frame == 0) {
        REQUIRE(((pxHud >> 16) & 0xFFu) >= 240);  // R
        REQUIRE((pxHud & 0xFFu) <= 10);           // B
      } else {
        REQUIRE(((pxHud >> 16) & 0xFFu) <= 10);  // R
        REQUIRE((pxHud & 0xFFu) >= 240);         // B
      }

      // 3. Shameless Plug (lower-right 180x90) must also be non-black AND must
      // not have broken the persistent write lock!
      std::vector<uint32_t> plugRegion(180 * 90, 0);
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 640 - 180, 480 - 90, 180,
                              90, 180 * 4, plugRegion.data()) == FXTRUE);
      uint32_t nonBlackPlugPixels = 0;
      for (uint32_t p : plugRegion) {
        if ((p & 0x00FFFFFFu) != 0) ++nonBlackPlugPixels;
      }
      REQUIRE(nonBlackPlugPixels > 100);
    }

    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    grSstWinClose();
    grGlideShutdown();
  }

  SECTION("GR_LFB_WRITE_ONLY | GR_LFB_NOIDLE lock/unlock writes work") {
    grGlideInit();
    grSstSelect(0);
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grBufferClear(0x00000000, 0, GR_WDEPTHVALUE_FARTHEST);

    GrLfbInfo_t info{};
    info.size = sizeof(info);
    const GrLock_t writeNoIdle = GR_LFB_WRITE_ONLY | GR_LFB_NOIDLE;
    REQUIRE(grLfbLock(writeNoIdle, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565,
                      GR_ORIGIN_UPPER_LEFT, FXFALSE, &info) == FXTRUE);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    for (uint32_t y = 50; y < 80; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
      for (uint32_t x = 50; x < 80; ++x) {
        row[x] = 0x001Fu;  // Pure BLUE
      }
    }
    REQUIRE(grLfbUnlock(writeNoIdle, GR_BUFFER_BACKBUFFER) == FXTRUE);

    uint32_t px = 0;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_BACKBUFFER, 65, 65, 1, 1, 4, &px) ==
            FXTRUE);
    REQUIRE(((px >> 16) & 0xFFu) <= 10);
    REQUIRE(((px >> 8) & 0xFFu) <= 10);
    REQUIRE((px & 0xFFu) >= 240);

    grSstWinClose();
    grGlideShutdown();
  }
#endif
  }

  SECTION("Write-lock chronological flush before clear & draw") {
#ifdef __linux__
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);
  ::setenv("GLIDE_NG_SHAMELESS_PLUG", "0", 1);

  const char* prevBackendEnv = std::getenv("GLIDE_NG_BACKEND");
  const std::string savedBackend = prevBackendEnv ? prevBackendEnv : "";
  const bool hadPrevBackend = (prevBackendEnv != nullptr);

  for (const char* backendName : {"software", "vulkan", "opengl_es"}) {
    DYNAMIC_SECTION("Backend: " << backendName) {
      ::setenv("GLIDE_NG_BACKEND", backendName, 1);

      grGlideInit();
      grSstSelect(0);
      if (grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1) !=
          FXTRUE) {
        grGlideShutdown();
        WARN("Skipping backend " << backendName
                                 << " (unavailable in this test environment)");
        continue;
      }

      // Carmageddon Voodoo Graphics mode locks BACK once at startup with
      // pixelPipeline=FXFALSE and never unlocks.
      GrLfbInfo_t lfbInfo{};
      lfbInfo.size = sizeof(lfbInfo);
      REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &lfbInfo) == FXTRUE);
      REQUIRE(lfbInfo.lfbPtr != nullptr);

      auto writeRect565 = [&](uint32_t x0, uint32_t y0, uint32_t x1,
                              uint32_t y1, uint16_t color565) {
        auto* base = static_cast<uint8_t*>(lfbInfo.lfbPtr);
        for (uint32_t y = y0; y < y1; ++y) {
          auto* row = reinterpret_cast<uint16_t*>(
              base + static_cast<size_t>(y) * lfbInfo.strideInBytes);
          for (uint32_t x = x0; x < x1; ++x) {
            row[x] = color565;
          }
        }
      };

      // Step 1: Write 2D map background (GREEN 0x07E0) with a solid WHITE
      // (0xFFFF) inset box at [10..150, 10..110] via the persistent LFB lock.
      writeRect565(0, 0, 640, 480, 0x07E0u);
      writeRect565(10, 10, 150, 110, 0xFFFFu);

      // Step 2: Depth-only clear (grColorMask(0, 0) + grBufferClear) — exact
      // Carmageddon map-screen sequence before rendering the 3D miniscreen.
      grColorMask(FXFALSE, FXFALSE);
      grDepthMask(FXTRUE);
      grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
      grColorMask(FXTRUE, FXFALSE);

      // Step 3: Draw a RED 3D quad covering the white inset [10..150, 10..110].
      grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
      grDepthBufferFunction(GR_CMP_LESS);
      grChromakeyMode(GR_CHROMAKEY_DISABLE);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                           GR_BLEND_ZERO);
      guColorCombineFunction(GR_COLORCOMBINE_ITRGB);

      auto makeV = [](float x, float y) {
        GrVertex v{};
        v.x = x;
        v.y = y;
        v.oow = 0.5f;
        v.r = 255.0f;
        v.g = 0.0f;
        v.b = 0.0f;
        v.a = 255.0f;
        return v;
      };
      GrVertex q[4] = {
          makeV(10.0f, 10.0f),
          makeV(150.0f, 10.0f),
          makeV(150.0f, 110.0f),
          makeV(10.0f, 110.0f),
      };
      grDrawPolygonVertexList(4, q);

      // Step 4: Write a BLUE (0x001F) player-arrow marker inside the inset via
      // the SAME persistent LFB lock AFTER 3D rendering, then swap.
      writeRect565(70, 50, 90, 70, 0x001Fu);
      grBufferSwap(0);

      // Verify all three chronological layers survived in exact hardware order:
      //  - (300, 300): GREEN 2D map background (preserved across depth clear)
      //  - (30, 30):   RED 3D miniscreen (NOT clobbered by Step 1 WHITE box!)
      //  - (80, 60):   BLUE post-3D LFB player arrow (on top of RED 3D scene!)
      uint32_t pxMap = 0, pxInset3d = 0, pxArrow = 0;
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 300, 300, 1, 1, 4,
                              &pxMap) == FXTRUE);
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 30, 30, 1, 1, 4,
                              &pxInset3d) == FXTRUE);
      REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, 80, 60, 1, 1, 4,
                              &pxArrow) == FXTRUE);

      INFO("Backend=" << backendName << " pxMap=0x" << std::hex << pxMap
                      << " pxInset3d=0x" << pxInset3d << " pxArrow=0x"
                      << pxArrow << std::dec);

      // Map surround = GREEN
      CHECK(((pxMap >> 16) & 0xFFu) <= 15);
      CHECK(((pxMap >> 8) & 0xFFu) >= 240);
      CHECK((pxMap & 0xFFu) <= 15);

      // Inset 3D scene = RED (not WHITE!)
      CHECK(((pxInset3d >> 16) & 0xFFu) >= 240);
      CHECK(((pxInset3d >> 8) & 0xFFu) <= 15);
      CHECK((pxInset3d & 0xFFu) <= 15);

      // Post-3D LFB marker = BLUE
      CHECK(((pxArrow >> 16) & 0xFFu) <= 15);
      CHECK(((pxArrow >> 8) & 0xFFu) <= 15);
      CHECK((pxArrow & 0xFFu) >= 240);

      // Also verify grLfbReadRegion reads pending writes from an active
      // persistent write lock on the backbuffer before swap!
      writeRect565(200, 200, 220, 220, 0xFFE0u);  // YELLOW
      uint16_t pxLiveRead = 0;
      REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 210, 210, 1, 1, 2,
                              &pxLiveRead) == FXTRUE);
      CHECK(((pxLiveRead >> 11) & 0x1Fu) >= 28u);
      CHECK(((pxLiveRead >> 5) & 0x3Fu) >= 56u);
      CHECK((pxLiveRead & 0x1Fu) <= 2u);

      grSstWinClose();
      grGlideShutdown();
    }
  }

  if (hadPrevBackend) {
    ::setenv("GLIDE_NG_BACKEND", savedBackend.c_str(), 1);
  } else {
    ::unsetenv("GLIDE_NG_BACKEND");
  }
#endif
  }

}

TEST_CASE("Glide 2.x: Auxiliary Buffer Depth Readback (AUXBUFFER)", "[Glide2][LFB][Depth]") {
#ifdef __linux__
  struct EnvGuard {
    std::string key;
    bool had{false};
    std::string saved;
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
  EnvGuard msaaGuard("GLIDE_NG_MSAA");

  struct Case {
    const char* backend;
    const char* msaa;
  };
  const Case cases[] = {
      {"software", "1"},
      {"vulkan", "1"},
      {"vulkan", "4"},
      {"opengl_es", "1"},
      {"opengl_es", "4"},
  };

  auto makeVtx = [](float x, float y, float ooz, float r, float g, float b) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.z = 0.0f;
    v.ooz = ooz;
    v.oow = 1.0f;
    v.r = r;
    v.g = g;
    v.b = b;
    v.a = 255.0f;
    return v;
  };

  for (const auto& tc : cases) {
    CAPTURE(tc.backend, tc.msaa);
    ::setenv("GLIDE_NG_BACKEND", tc.backend, 1);
    ::setenv("GLIDE_NG_MSAA", tc.msaa, 1);

    grGlideInit();
    FxBool opened =
        grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                     GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1);
    REQUIRE(opened == FXTRUE);

    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthMask(FXTRUE);

    // 1. Inverted Z-buffer (depth cleared to 0 = far, GEQUAL — Motorhead style)
    grDepthBufferFunction(GR_CMP_GEQUAL);
    grBufferClear(0xFF000000u, 0, 0u);

    uint16_t clearedDepth = 0xBEEFu;
    REQUIRE(grLfbReadRegion(GR_BUFFER_AUXBUFFER, 320, 240, 1, 1, 2,
                            &clearedDepth) == FXTRUE);
    CHECK(clearedDepth == 0u);

    // Draw a triangle covering (160..480, 100..400) at ooz = 32768 (~0.5)
    GrVertex a = makeVtx(160.0f, 100.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    GrVertex b = makeVtx(480.0f, 100.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    GrVertex c = makeVtx(320.0f, 400.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    grDrawTriangle(&a, &b, &c);

    // Full-frame grLfbLock(READ_ONLY, AUXBUFFER) occlusion probe (unoccluded
    // sky must read 0, NOT 0xFFFF; triangle interior must read ~32768).
    GrLfbInfo_t lfb{};
    lfb.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                      GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &lfb) == FXTRUE);
    REQUIRE(lfb.lfbPtr != nullptr);
    const auto* base = static_cast<const uint8_t*>(lfb.lfbPtr);
    const uint16_t skyZ =
        reinterpret_cast<const uint16_t*>(base + 20u * lfb.strideInBytes)[20u];
    const uint16_t triZ = reinterpret_cast<const uint16_t*>(
        base + 220u * lfb.strideInBytes)[320u];
    REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
    CHECK(skyZ <= 4u);
    CHECK(triZ >= 32600u);
    CHECK(triZ <= 32900u);

    // Draw an additive billboard with depth write disabled; cached depth must
    // still read identical sky=0 / triangle=~32768.
    grDepthMask(FXFALSE);
    GrVertex f0 = makeVtx(10.0f, 10.0f, 60000.0f, 0.0f, 255.0f, 0.0f);
    GrVertex f1 = makeVtx(40.0f, 10.0f, 60000.0f, 0.0f, 255.0f, 0.0f);
    GrVertex f2 = makeVtx(25.0f, 40.0f, 60000.0f, 0.0f, 255.0f, 0.0f);
    grDrawTriangle(&f0, &f1, &f2);
    uint16_t skyAfterNoWrite = 0xBEEFu;
    REQUIRE(grLfbReadRegion(GR_BUFFER_AUXBUFFER, 20, 20, 1, 1, 2,
                            &skyAfterNoWrite) == FXTRUE);
    CHECK(skyAfterNoWrite <= 4u);

    // 2. Standard Z-buffer (cleared to 0xFFFF = far, LESS)
    grDepthMask(FXTRUE);
    grDepthBufferFunction(GR_CMP_LESS);
    grBufferClear(0xFF000000u, 0, 0xFFFFu);
    GrVertex s0 = makeVtx(160.0f, 100.0f, 16384.0f, 0.0f, 0.0f, 255.0f);
    GrVertex s1 = makeVtx(480.0f, 100.0f, 16384.0f, 0.0f, 0.0f, 255.0f);
    GrVertex s2 = makeVtx(320.0f, 400.0f, 16384.0f, 0.0f, 0.0f, 255.0f);
    grDrawTriangle(&s0, &s1, &s2);

    uint16_t stdSky = 0u;
    uint16_t stdTri = 0u;
    REQUIRE(grLfbReadRegion(GR_BUFFER_AUXBUFFER, 20, 20, 1, 1, 2, &stdSky) ==
            FXTRUE);
    REQUIRE(grLfbReadRegion(GR_BUFFER_AUXBUFFER, 320, 220, 1, 1, 2, &stdTri) ==
            FXTRUE);
    CHECK(stdSky >= 0xFFFBu);
    CHECK(stdTri >= 16250u);
    CHECK(stdTri <= 16520u);

    grSstWinClose();
    grGlideShutdown();
  }
#endif
}

TEST_CASE("Glide 2.x: Blended LFB Overlay Quads Cross-Backend Parity",
          "[Glide2][LFB][Blend]") {
#ifdef __linux__
  struct EnvGuard {
    std::string key;
    bool had{false};
    std::string saved;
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
  EnvGuard msaaGuard("GLIDE_NG_MSAA");

  struct BackendCase {
    const char* backend;
    const char* msaa;
  };
  const BackendCase cases[] = {
      {"software", "1"},
      {"vulkan", "1"},
      {"vulkan", "4"},
      {"opengl_es", "1"},
      {"opengl_es", "4"},
  };

  auto makeTriVtx = [](float x, float y, float r, float g, float b) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.z = 0.5f;
    v.ooz = 32768.0f;
    v.oow = 1.0f;
    v.r = r;
    v.g = g;
    v.b = b;
    v.a = 255.0f;
    return v;
  };

  auto writeBox565 = [](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
                        uint16_t color565) {
    GrLfbInfo_t info{};
    info.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                      &info) == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    for (uint32_t y = y0; y < y1; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
      for (uint32_t x = x0; x < x1; ++x) {
        row[x] = color565;
      }
    }
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
  };

  auto readPixelArgb = [](uint32_t x, uint32_t y) -> uint32_t {
    uint32_t px = 0u;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_FRONTBUFFER, x, y, 1, 1, 4, &px) ==
            FXTRUE);
    return px;
  };

  auto drawBackground = [&](uint32_t clearColor) {
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grBufferClear(clearColor, 0xFFu, 0xFFFFu);
    // Large solid triangle covering [80..560, 80..400] with R=100, G=160, B=80.
    GrVertex v0 = makeTriVtx(80.0f, 80.0f, 100.0f, 160.0f, 80.0f);
    GrVertex v1 = makeTriVtx(600.0f, 80.0f, 100.0f, 160.0f, 80.0f);
    GrVertex v2 = makeTriVtx(80.0f, 440.0f, 100.0f, 160.0f, 80.0f);
    grDrawTriangle(&v0, &v1, &v2);
  };

  // Probe points: {x, y}
  struct ProbePoint {
    const char* name;
    uint32_t x;
    uint32_t y;
  };
  const ProbePoint probes[] = {
      {"untouched_clear", 20, 20},
      {"untouched_tri", 110, 110},
      {"add1_only", 135, 135},
      {"add_overlap", 175, 160},
      {"add2_only", 215, 185},
      {"add_alpha", 250, 135},
      {"mul_prefog", 135, 225},
      {"mul_prefog_chroma_hole", 145, 225},
      {"mul_src_color", 215, 225},
      {"mul_dst_color", 275, 225},
      {"screen_4_6", 135, 285},
      {"screen_6_4", 215, 285},
      {"interleaved_add_a", 135, 340},
      {"interleaved_opaque", 175, 340},
      {"interleaved_add_coal", 215, 340},
      {"interleaved_mul", 255, 340},
      {"interleaved_opaque_end", 295, 340},
  };
  constexpr size_t kNumProbes = sizeof(probes) / sizeof(probes[0]);
  std::vector<uint32_t> swRefPixels;

  for (size_t cIdx = 0; cIdx < sizeof(cases) / sizeof(cases[0]); ++cIdx) {
    const auto& tc = cases[cIdx];
    CAPTURE(tc.backend, tc.msaa);
    ::setenv("GLIDE_NG_BACKEND", tc.backend, 1);
    ::setenv("GLIDE_NG_MSAA", tc.msaa, 1);

    grGlideInit();
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);

    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
    grDitherMode(GR_DITHER_DISABLE);

    std::vector<uint32_t> actual(kNumProbes, 0u);

    // Frame A: Additive, Alpha-Additive, Multiply variants, Screen variants
    // Clear = ARGB(FF, 28, 3C, 50) = (40, 60, 80)
    drawBackground(0xFF283C50u);

    // 1) Additive (ONE, ONE): single + overlapping stacked writes before flush
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(120, 120, 190, 175, 0x318Cu);  // ~ (49, 48, 99)
    writeBox565(160, 145, 230, 200, 0x2948u);  // ~ (41, 40, 66)

    // 2) Alpha-scaled additive (SRC_ALPHA, ONE) with constantAlpha=128
    grLfbConstantAlpha(128u);
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(240, 120, 270, 150, 0xF800u);  // ~ 50% of Red (128, 0, 0)

    // 3) Multiply (ZERO, PREFOG_COLOR=15) with chromakey hole at (145, 225)
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    grChromakeyValue(0xFF00FF00u);  // pure green key (expands to 0x07E0)
    grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_PREFOG_COLOR, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    {
      GrLfbInfo_t info{};
      info.size = sizeof(GrLfbInfo_t);
      REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                        &info) == FXTRUE);
      auto* base = static_cast<uint8_t*>(info.lfbPtr);
      for (uint32_t y = 215; y < 245; ++y) {
        auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
        for (uint32_t x = 120; x < 160; ++x) {
          row[x] = (x == 145u && y == 225u) ? 0x07E0u : 0x8410u;  // key vs ~50% grey
        }
      }
      REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }
    grChromakeyMode(GR_CHROMAKEY_DISABLE);

    // 4) Multiply (ZERO, SRC_COLOR=2) & (DST_COLOR=2, ZERO)
    grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_SRC_COLOR, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(200, 215, 235, 245, 0xFC0Fu);  // ~(255, 130, 123)
    grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(260, 215, 295, 245, 0x87E0u);  // ~(131, 255, 0)

    // 5) Screen (ONE, ONE_MINUS_SRC_COLOR=6) & (ONE_MINUS_DST_COLOR=6, ONE)
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE_MINUS_SRC_COLOR,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    writeBox565(120, 270, 160, 300, 0x4208u);  // ~ (66, 65, 66)
    grAlphaBlendFunction(GR_BLEND_ONE_MINUS_DST_COLOR, GR_BLEND_ONE,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    writeBox565(200, 270, 240, 300, 0x8410u);  // ~ (131, 130, 131)

    grBufferSwap(0);
    for (size_t i = 0; i < 12; ++i) {
      actual[i] = readPixelArgb(probes[i].x, probes[i].y);
    }

    // Frame B: Interleaved Extreme Assault sequence
    drawBackground(0xFF283C50u);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(120, 325, 155, 355, 0x318Cu);  // add A
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(160, 325, 195, 355, 0xF800u);  // opaque
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(200, 325, 235, 355, 0x2000u);  // coalesced add 1
    writeBox565(200, 325, 235, 355, 0x0400u);  // coalesced add 2
    writeBox565(200, 325, 235, 355, 0x0010u);  // coalesced add 3
    grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_PREFOG_COLOR, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(240, 325, 275, 355, 0x8410u);  // multiply
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    writeBox565(280, 325, 315, 355, 0x07E0u);  // opaque end
    grBufferSwap(0);

    for (size_t i = 12; i < kNumProbes; ++i) {
      actual[i] = readPixelArgb(probes[i].x, probes[i].y);
    }

    if (cIdx == 0u) {
      swRefPixels = actual;
      // Sanity-check key analytical outcomes on Software reference:
      // untouched_clear = (40, 60, 80)
      CHECK(std::abs(static_cast<int>((actual[0] >> 16) & 0xFFu) - 40) <= 1);
      // mul_prefog darkened triangle (not black 0!)
      CHECK(((actual[6] >> 16) & 0xFFu) >= 45u);
      CHECK(((actual[6] >> 8) & 0xFFu) >= 75u);
      // mul_prefog_chroma_hole still shows intact 3D triangle (R~100, G~160, B~80)
      CHECK(std::abs(static_cast<int>((actual[7] >> 16) & 0xFFu) - 100) <= 2);
      CHECK(std::abs(static_cast<int>((actual[7] >> 8) & 0xFFu) - 160) <= 2);
      // add_overlap > tri alone
      CHECK(((actual[3] >> 16) & 0xFFu) > 170u);
    } else {
      for (size_t i = 0; i < kNumProbes; ++i) {
        CAPTURE(probes[i].name, actual[i], swRefPixels[i]);
        for (int shift : {16, 8, 0}) {
          const int a = static_cast<int>((actual[i] >> shift) & 0xFFu);
          const int e = static_cast<int>((swRefPixels[i] >> shift) & 0xFFu);
          CHECK(std::abs(a - e) <= 2);
        }
      }
    }

    grSstWinClose();
    grGlideShutdown();
  }
#endif
}

TEST_CASE("Glide 2.x: Tight-Span Sparse LFB Bounds & Padding Safety",
          "[Glide2][LFB]") {
#ifdef __linux__
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);

  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);

  auto readPixelArgb = [](uint32_t x, uint32_t y) -> uint32_t {
    uint32_t px = 0u;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(GR_BUFFER_BACKBUFFER, x, y, 1, 1, 4, &px) ==
            FXTRUE);
    return px;
  };

  SECTION("16-bit RGB565 UPPER_LEFT edge pixels and off-screen padding ignored") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    GrLfbInfo_t info{};
    info.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info) == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    auto* rowTop = reinterpret_cast<uint16_t*>(base + 10u * info.strideInBytes);
    rowTop[0] = 0xF800u;     // Pure red at x=0
    rowTop[639] = 0x07E0u;   // Pure green at x=width-1
    auto* rowMid = reinterpret_cast<uint16_t*>(base + 200u * info.strideInBytes);
    rowMid[320] = 0x001Fu;   // Pure blue at x=320
    auto* rowPadOnly = reinterpret_cast<uint16_t*>(base + 300u * info.strideInBytes);
    rowPadOnly[640] = 0xFFFFu;  // Off-screen stride padding only
    rowPadOnly[1023] = 0xFFFFu;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    CHECK((readPixelArgb(0u, 10u) & 0x00FFFFFFu) == 0x00FF0000u);
    CHECK((readPixelArgb(639u, 10u) & 0x00FFFFFFu) == 0x0000FF00u);
    CHECK((readPixelArgb(100u, 10u) & 0x00FFFFFFu) == 0x00102030u);
    CHECK((readPixelArgb(320u, 200u) & 0x00FFFFFFu) == 0x000000FFu);
    CHECK((readPixelArgb(639u, 300u) & 0x00FFFFFFu) == 0x00102030u);
  }

  SECTION("32-bit ARGB8888 LOWER_LEFT tight span Y-flips accurately") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    GrLfbInfo_t info{};
    info.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_8888, GR_ORIGIN_LOWER_LEFT, FXFALSE,
                      &info) == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    // Logical y=12 (lower-left) maps to physical row 479 - 12 = 467
    auto* rowBottom = reinterpret_cast<uint32_t*>(base + 12u * info.strideInBytes);
    rowBottom[20] = 0xFF10AA42u;
    rowBottom[610] = 0xFF21BA52u;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    CHECK((readPixelArgb(20u, 467u) & 0x00FFFFFFu) == 0x0010AA42u);
    CHECK((readPixelArgb(610u, 467u) & 0x00FFFFFFu) == 0x0021BA52u);
    CHECK((readPixelArgb(300u, 467u) & 0x00FFFFFFu) == 0x00102030u);
    CHECK((readPixelArgb(20u, 12u) & 0x00FFFFFFu) == 0x00102030u);
  }

  grSstWinClose();
  grGlideShutdown();
#endif
}

TEST_CASE("Glide 2.x: Deferred & Coalesced LFB Write-Lock Ordering",
          "[Glide2][LFB]") {
#ifdef __linux__
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_NO_SPLASH", "1", 1);

  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);
  grDitherMode(GR_DITHER_DISABLE);
  grCullMode(GR_CULL_DISABLE);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);

  auto readPixelArgb = [](GrBuffer_t buf, uint32_t x, uint32_t y) -> uint32_t {
    uint32_t px = 0u;
    REQUIRE(GlideTestHelpers::TestReadLfbRegion32(buf, x, y, 1, 1, 4, &px) == FXTRUE);
    return px;
  };

  auto fillLockRect565 = [](uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
                            uint16_t color565, FxBool pixelPipeline) {
    GrLfbInfo_t info{};
    info.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, pixelPipeline,
                      &info) == FXTRUE);
    REQUIRE(info.lfbPtr != nullptr);
    auto* base = static_cast<uint8_t*>(info.lfbPtr);
    for (uint32_t y = y0; y < y1; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base + y * info.strideInBytes);
      for (uint32_t x = x0; x < x1; ++x) {
        row[x] = color565;
      }
    }
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
  };

  SECTION("Coalesced consecutive opaque BACKBUFFER write locks") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);

    GrLfbInfo_t info1{};
    info1.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info1) == FXTRUE);
    auto* base1 = static_cast<uint8_t*>(info1.lfbPtr);
    reinterpret_cast<uint16_t*>(base1 + 50u * info1.strideInBytes)[40] = 0xF800u;
    reinterpret_cast<uint16_t*>(base1 + 50u * info1.strideInBytes)[80] = 0xF800u;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    auto& lfbMgr = GlideWrapper::LfbManager::GetInstance();
    CHECK(lfbMgr.IsLocked() == false);
    CHECK(lfbMgr.IsWriteLocked() == false);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    GrLfbInfo_t info2{};
    info2.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                      &info2) == FXTRUE);
    auto* base2 = static_cast<uint8_t*>(info2.lfbPtr);
    reinterpret_cast<uint16_t*>(base2 + 50u * info2.strideInBytes)[80] = 0x07E0u;
    reinterpret_cast<uint16_t*>(base2 + 120u * info2.strideInBytes)[200] = 0x001Fu;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 40u, 50u) & 0x00FFFFFFu) ==
          0x00FF0000u);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 80u, 50u) & 0x00FFFFFFu) ==
          0x0000FF00u);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 200u, 120u) & 0x00FFFFFFu) ==
          0x000000FFu);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 100u, 50u) & 0x00FFFFFFu) ==
          0x00102030u);

    grBufferSwap(0);
    CHECK((readPixelArgb(GR_BUFFER_FRONTBUFFER, 40u, 50u) & 0x00FFFFFFu) ==
          0x00FF0000u);
    CHECK((readPixelArgb(GR_BUFFER_FRONTBUFFER, 80u, 50u) & 0x00FFFFFFu) ==
          0x0000FF00u);
    CHECK((readPixelArgb(GR_BUFFER_FRONTBUFFER, 200u, 120u) & 0x00FFFFFFu) ==
          0x000000FFu);
  }

  SECTION("Interleaved LFB -> 3D triangle -> LFB preserves chronological layering") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    fillLockRect565(100u, 100u, 200u, 200u, 0xF800u, FXFALSE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    grConstantColorValue(0xFF00FF00u);
    GrVertex a{}, b{}, c{};
    a.x = 120.0f;
    a.y = 120.0f;
    a.oow = 1.0f;
    b.x = 190.0f;
    b.y = 120.0f;
    b.oow = 1.0f;
    c.x = 155.0f;
    c.y = 195.0f;
    c.oow = 1.0f;
    grDrawTriangle(&a, &b, &c);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);

    fillLockRect565(145u, 145u, 155u, 155u, 0x001Fu, FXFALSE);

    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 110u, 110u) & 0x00FFFFFFu) ==
          0x00FF0000u);
    const uint32_t triPx = readPixelArgb(GR_BUFFER_BACKBUFFER, 155u, 130u);
    CHECK(((triPx >> 16) & 0xFFu) <= 2u);
    CHECK(((triPx >> 8) & 0xFFu) >= 253u);
    CHECK((triPx & 0xFFu) <= 2u);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 150u, 150u) & 0x00FFFFFFu) ==
          0x000000FFu);
  }

  SECTION("Deferred writes flush before grLfbWriteRegion and grBufferClear") {
    grBufferClear(0x00000000u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    fillLockRect565(20u, 20u, 40u, 40u, 0xF800u, FXFALSE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    std::vector<uint16_t> greenPixels(10u * 10u, 0x07E0u);
    REQUIRE(grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 25u, 25u,
                             GR_LFB_SRC_FMT_565, 10u, 10u, 20,
                             greenPixels.data()) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 30u, 30u) & 0x00FFFFFFu) ==
          0x0000FF00u);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 22u, 22u) & 0x00FFFFFFu) ==
          0x00FF0000u);

    fillLockRect565(20u, 20u, 30u, 30u, 0xF800u, FXFALSE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);
    grBufferClear(0x000000FFu, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 22u, 22u) & 0x00FFFFFFu) ==
          0x000000FFu);
  }

  SECTION("Deferred opaque lock flushes before pixelPipeline=FXTRUE blended lock") {
    grBufferClear(0x00202020u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    fillLockRect565(60u, 60u, 80u, 80u, 0xF800u, FXFALSE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    fillLockRect565(65u, 65u, 75u, 75u, 0x07E0u, FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);

    const uint32_t blendedPx = readPixelArgb(GR_BUFFER_BACKBUFFER, 70u, 70u);
    CHECK(((blendedPx >> 16) & 0xFFu) >= 240u);
    CHECK(((blendedPx >> 8) & 0xFFu) >= 240u);
    CHECK((blendedPx & 0xFFu) <= 10u);

    const uint32_t redPx = readPixelArgb(GR_BUFFER_BACKBUFFER, 62u, 62u);
    CHECK(((redPx >> 16) & 0xFFu) >= 240u);
    CHECK(((redPx >> 8) & 0xFFu) <= 10u);
    CHECK((redPx & 0xFFu) <= 10u);
  }

  SECTION("Coalesced consecutive pixelPipeline=FXTRUE locks when blend is ONE/ZERO and chromakey off") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);

    GrLfbInfo_t info1{};
    info1.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                      &info1) == FXTRUE);
    auto* base1 = static_cast<uint8_t*>(info1.lfbPtr);
    reinterpret_cast<uint16_t*>(base1 + 60u * info1.strideInBytes)[40] = 0xF800u;
    reinterpret_cast<uint16_t*>(base1 + 60u * info1.strideInBytes)[80] = 0xF800u;
    grLfbConstantDepth(10u);
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

    auto& lfbMgr = GlideWrapper::LfbManager::GetInstance();
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);
    CHECK(lfbMgr.IsLocked() == false);

    // Redundant opaque blend updates must preserve coalescing.
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    GrLfbInfo_t info2{};
    info2.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                      &info2) == FXTRUE);
    auto* base2 = static_cast<uint8_t*>(info2.lfbPtr);
    reinterpret_cast<uint16_t*>(base2 + 60u * info2.strideInBytes)[80] = 0x07E0u;
    reinterpret_cast<uint16_t*>(base2 + 140u * info2.strideInBytes)[200] = 0x001Fu;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 40u, 60u) & 0x00FFFFFFu) ==
          0x00FF0000u);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 80u, 60u) & 0x00FFFFFFu) ==
          0x0000FF00u);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 200u, 140u) & 0x00FFFFFFu) ==
          0x000000FFu);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 100u, 60u) & 0x00FFFFFFu) ==
          0x00102030u);
  }

  SECTION("Mid-lock blend transition after coalescing flushes prior opaque lock first") {
    grBufferClear(0x00202020u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);

    fillLockRect565(60u, 60u, 80u, 80u, 0xF800u, FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    GrLfbInfo_t info2{};
    info2.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                      &info2) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasCoalescedPipelineLock() == true);

    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                         GR_BLEND_ZERO);
    CHECK(GlideWrapper::LfbManager::HasCoalescedPipelineLock() == false);

    auto* base2 = static_cast<uint8_t*>(info2.lfbPtr);
    for (uint32_t y = 65u; y < 75u; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(base2 + y * info2.strideInBytes);
      for (uint32_t x = 65u; x < 75u; ++x) {
        row[x] = 0x07E0u;
      }
    }
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);

    const uint32_t blendedPx = readPixelArgb(GR_BUFFER_BACKBUFFER, 70u, 70u);
    CHECK(((blendedPx >> 16) & 0xFFu) >= 240u);
    CHECK(((blendedPx >> 8) & 0xFFu) >= 240u);
    CHECK((blendedPx & 0xFFu) <= 10u);

    const uint32_t redPx = readPixelArgb(GR_BUFFER_BACKBUFFER, 62u, 62u);
    CHECK(((redPx >> 16) & 0xFFu) >= 240u);
    CHECK(((redPx >> 8) & 0xFFu) <= 10u);
    CHECK((redPx & 0xFFu) <= 10u);
  }

  SECTION("Enabling chromakey flushes deferred opaque pixelPipeline lock before next lock") {
    grBufferClear(0x00102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE,
                         GR_BLEND_ZERO);

    fillLockRect565(90u, 90u, 110u, 110u, 0xF800u, FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == true);

    grChromakeyValue(0xFF00FF00u);  // pure green key (expands to 0x07E0)
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);

    GrLfbInfo_t info2{};
    info2.size = sizeof(GrLfbInfo_t);
    REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                      GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE,
                      &info2) == FXTRUE);
    auto* base2 = static_cast<uint8_t*>(info2.lfbPtr);
    reinterpret_cast<uint16_t*>(base2 + 100u * info2.strideInBytes)[100] = 0x07E0u;
    reinterpret_cast<uint16_t*>(base2 + 100u * info2.strideInBytes)[102] = 0x001Fu;
    REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    CHECK(GlideWrapper::LfbManager::HasDeferredWrites() == false);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);

    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 100u, 100u) & 0x00FFFFFFu) ==
          0x00FF0000u);
    CHECK((readPixelArgb(GR_BUFFER_BACKBUFFER, 102u, 100u) & 0x00FFFFFFu) ==
          0x000000FFu);
  }

  grSstWinClose();
  grGlideShutdown();
#endif
}

TEST_CASE("Glide 2.x: Read-Only LFB Lock Caching & Invalidation",
          "[Glide2][LFB][Depth]") {
#ifdef __linux__
  struct EnvGuard {
    std::string key;
    bool had{false};
    std::string saved;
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
  EnvGuard msaaGuard("GLIDE_NG_MSAA");

  auto makeVtx = [](float x, float y, float ooz, float r, float g, float b) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.ooz = ooz;
    v.oow = 1.0f;
    v.r = r;
    v.g = g;
    v.b = b;
    v.a = 255.0f;
    return v;
  };

  auto readAux16 = [&](GrOriginLocation_t origin, uint32_t x, uint32_t y) {
    GrLfbInfo_t lfb{};
    lfb.size = sizeof(lfb);
    REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                      GR_LFBWRITEMODE_ANY, origin, FXFALSE, &lfb) == FXTRUE);
    REQUIRE(lfb.lfbPtr != nullptr);
    const auto* base = static_cast<const uint8_t*>(lfb.lfbPtr);
    const uint16_t val =
        reinterpret_cast<const uint16_t*>(base + y * lfb.strideInBytes)[x];
    REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
    return val;
  };

  const char* backends[] = {"software", "vulkan", "opengl_es"};
  for (const char* be : backends) {
    CAPTURE(be);
    ::setenv("GLIDE_NG_BACKEND", be, 1);
    ::setenv("GLIDE_NG_MSAA", "1", 1);

    grGlideInit();
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
    REQUIRE(backend != nullptr);

    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);

    // 1. Repeat AUXBUFFER read locks hit cache (generation stays stable), then
    //    invalidate when depth-writing triangle draws.
    grBufferClear(0xFF102030u, 0u, 0xFFFFu);
    GrVertex t0 = makeVtx(160.0f, 100.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    GrVertex t1 = makeVtx(480.0f, 100.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    GrVertex t2 = makeVtx(320.0f, 400.0f, 32768.0f, 255.0f, 0.0f, 0.0f);
    grDrawTriangle(&t0, &t1, &t2);

    const uint16_t zFirst = readAux16(GR_ORIGIN_UPPER_LEFT, 320u, 220u);
    const uint64_t auxGen1 = backend->GetLfbReadGeneration(GR_BUFFER_AUXBUFFER);
    REQUIRE(auxGen1 != 0u);
    const uint16_t zSecond = readAux16(GR_ORIGIN_UPPER_LEFT, 320u, 220u);
    const uint64_t auxGen2 = backend->GetLfbReadGeneration(GR_BUFFER_AUXBUFFER);
    CHECK(zSecond == zFirst);
    CHECK(auxGen2 == auxGen1);
    CHECK(zFirst >= 32600u);
    CHECK(zFirst <= 32900u);

    // 2. Non-depth-writing draw keeps AUXBUFFER generation intact while
    //    advancing BACKBUFFER read generation.
    {
      GrLfbInfo_t cinfo{};
      cinfo.size = sizeof(cinfo);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &cinfo) == FXTRUE);
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }
    grDepthMask(FXFALSE);
    GrVertex g0 = makeVtx(10.0f, 10.0f, 16384.0f, 0.0f, 255.0f, 0.0f);
    GrVertex g1 = makeVtx(80.0f, 10.0f, 16384.0f, 0.0f, 255.0f, 0.0f);
    GrVertex g2 = makeVtx(45.0f, 80.0f, 16384.0f, 0.0f, 255.0f, 0.0f);
    grDrawTriangle(&g0, &g1, &g2);
    CHECK(backend->GetLfbReadGeneration(GR_BUFFER_AUXBUFFER) == auxGen2);
    CHECK(readAux16(GR_ORIGIN_UPPER_LEFT, 40u, 30u) >= 0xFFFBu);
    {
      GrLfbInfo_t cinfo{};
      cinfo.size = sizeof(cinfo);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &cinfo) == FXTRUE);
      const auto* base = static_cast<const uint8_t*>(cinfo.lfbPtr);
      const uint16_t green565 =
          reinterpret_cast<const uint16_t*>(base + 30u * cinfo.strideInBytes)[40u];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
      CHECK(green565 == 0x07E0u);
    }

    // 3. Depth-writing draw invalidates AUXBUFFER cache and returns new depth.
    grDepthMask(FXTRUE);
    GrVertex f0 = makeVtx(160.0f, 100.0f, 12000.0f, 0.0f, 0.0f, 255.0f);
    GrVertex f1 = makeVtx(480.0f, 100.0f, 12000.0f, 0.0f, 0.0f, 255.0f);
    GrVertex f2 = makeVtx(320.0f, 400.0f, 12000.0f, 0.0f, 0.0f, 255.0f);
    grDrawTriangle(&f0, &f1, &f2);
    const uint16_t zNear = readAux16(GR_ORIGIN_UPPER_LEFT, 320u, 220u);
    CHECK(backend->GetLfbReadGeneration(GR_BUFFER_AUXBUFFER) != auxGen2);
    CHECK(zNear >= 11850u);
    CHECK(zNear <= 12150u);

    // 4. Write-lock & WriteRegion invalidate AUXBUFFER read cache.
    {
      GrLfbInfo_t winfo{};
      winfo.size = sizeof(winfo);
      REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_AUXBUFFER,
                        GR_LFBWRITEMODE_ZA16, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &winfo) == FXTRUE);
      auto* base = static_cast<uint8_t*>(winfo.lfbPtr);
      reinterpret_cast<uint16_t*>(base + 220u * winfo.strideInBytes)[320u] =
          22222u;
      REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
    }
    const uint16_t zWrittenLock = readAux16(GR_ORIGIN_UPPER_LEFT, 320u, 220u);
    CHECK(zWrittenLock >= 22050u);
    CHECK(zWrittenLock <= 22400u);

    uint16_t patchZ[4] = {44444u, 44444u, 44444u, 44444u};
    REQUIRE(grLfbWriteRegion(GR_BUFFER_AUXBUFFER, 319u, 219u,
                             GR_LFB_SRC_FMT_ZA16, 2u, 2u, 4,
                             patchZ) == FXTRUE);
    const uint16_t zWrittenRegion = readAux16(GR_ORIGIN_UPPER_LEFT, 320u, 220u);
    CHECK(zWrittenRegion >= 44250u);
    CHECK(zWrittenRegion <= 44650u);

    // 5. Color BACKBUFFER cache invalidation on clear / write lock / write
    //    region / buffer swap + origin flip & writeMode switch.
    grClipWindow(0u, 0u, 640u, 240u);
    grBufferClear(0xFFFF0000u, 0xFFu, 0xFFFFu);
    grClipWindow(0u, 240u, 640u, 480u);
    grBufferClear(0xFF0000FFu, 0xFFu, 0xFFFFu);
    grClipWindow(0u, 0u, 640u, 480u);

    {
      GrLfbInfo_t ul{};
      ul.size = sizeof(ul);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &ul) == FXTRUE);
      CHECK(ul.strideInBytes == 2048);
      const auto* base = static_cast<const uint8_t*>(ul.lfbPtr);
      const uint16_t top565 =
          reinterpret_cast<const uint16_t*>(base + 20u * ul.strideInBytes)[100u];
      const uint16_t bot565 =
          reinterpret_cast<const uint16_t*>(base + 420u * ul.strideInBytes)[100u];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
      CHECK(top565 == 0xF800u);
      CHECK(bot565 == 0x001Fu);
    }

    // Flip origin only (must bypass cache and return flipped rows).
    {
      GrLfbInfo_t ll{};
      ll.size = sizeof(ll);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_LOWER_LEFT, FXFALSE,
                        &ll) == FXTRUE);
      const auto* base = static_cast<const uint8_t*>(ll.lfbPtr);
      const uint16_t top565Flipped =
          reinterpret_cast<const uint16_t*>(base + 20u * ll.strideInBytes)[100u];
      const uint16_t bot565Flipped =
          reinterpret_cast<const uint16_t*>(base + 420u * ll.strideInBytes)[100u];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
      CHECK(top565Flipped == 0x001Fu);
      CHECK(bot565Flipped == 0xF800u);
    }

    // Switch writeMode 565 -> 8888 (must expand stride and return 32-bit ARGB).
    {
      GrLfbInfo_t argb{};
      argb.size = sizeof(argb);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_8888, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &argb) == FXTRUE);
      CHECK(argb.strideInBytes == 4096);
      const auto* base = static_cast<const uint8_t*>(argb.lfbPtr);
      const uint32_t top32 =
          reinterpret_cast<const uint32_t*>(base + 20u * argb.strideInBytes)[100u];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
      CHECK((top32 & 0x00FFFFFFu) == 0x00FF0000u);
    }

    // Color write-lock + WriteRegion + SwapBuffers invalidation.
    {
      GrLfbInfo_t wl{};
      wl.size = sizeof(wl);
      REQUIRE(grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &wl) == FXTRUE);
      auto* base = static_cast<uint8_t*>(wl.lfbPtr);
      reinterpret_cast<uint16_t*>(base + 20u * wl.strideInBytes)[100u] = 0x07E0u;
      REQUIRE(grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);

      GrLfbInfo_t rl{};
      rl.size = sizeof(rl);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &rl) == FXTRUE);
      const auto* rbase = static_cast<const uint8_t*>(rl.lfbPtr);
      CHECK(reinterpret_cast<const uint16_t*>(rbase + 20u * rl.strideInBytes)[100u] ==
            0x07E0u);
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }

    uint16_t cyan565 = 0x07FFu;
    REQUIRE(grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 100u, 20u,
                             GR_LFB_SRC_FMT_565, 1u, 1u, 2,
                             &cyan565) == FXTRUE);
    {
      GrLfbInfo_t rl{};
      rl.size = sizeof(rl);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &rl) == FXTRUE);
      const auto* rbase = static_cast<const uint8_t*>(rl.lfbPtr);
      CHECK(reinterpret_cast<const uint16_t*>(rbase + 20u * rl.strideInBytes)[100u] ==
            0x07FFu);
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }

    // Prepare green in backbuffer, swap, clear new backbuffer to black, verify
    // new backbuffer reads black (not cached cyan).
    grBufferSwap(0);
    grBufferClear(0xFF000000u, 0xFFu, 0xFFFFu);
    {
      GrLfbInfo_t rl{};
      rl.size = sizeof(rl);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &rl) == FXTRUE);
      const auto* rbase = static_cast<const uint8_t*>(rl.lfbPtr);
      CHECK(reinterpret_cast<const uint16_t*>(rbase + 20u * rl.strideInBytes)[100u] ==
            0x0000u);
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }

    grSstWinClose();

    // 6. 512x384 padded 1024-px 16-bit stride (2048 B >= 512 * 4): verify
    //    packedScratch path returns true RGB565 pixels (not 32-bit BGRA).
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_512x384, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grBufferClear(0xFFFF0000u, 0xFFu, 0xFFFFu);
    {
      GrLfbInfo_t rl{};
      rl.size = sizeof(rl);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &rl) == FXTRUE);
      CHECK(rl.strideInBytes == 2048);
      const auto* rbase = static_cast<const uint8_t*>(rl.lfbPtr);
      CHECK(reinterpret_cast<const uint16_t*>(rbase + 100u * rl.strideInBytes)[100u] ==
            0xF800u);
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
    }
    grSstWinClose();
    grGlideShutdown();
  }
#endif
}

TEST_CASE("Glide 2.x: AUXBUFFER Depth Encoder Parity & Interleaved Readback",
          "[Glide2][LFB][Depth]") {
  // 1. Reference scalar while-loop vs branchless IEEE-754 EncodeNormDepthToAux16
  auto refEncode = [](float norm, uint32_t depthMode, float depthNear,
                      float depthFar) -> uint16_t {
    if (norm <= 0.0f) return 0u;
    if (norm >= 1.0f) return 0xFFFFu;
    const bool isW = (depthMode == 2u || depthMode == 4u);
    if (!isW || (depthFar - depthNear) <= 1e-6f) {
      return static_cast<uint16_t>(norm * 65535.0f + 0.5f);
    }
    const float w = depthNear + norm * (depthFar - depthNear);
    if (w <= 1.0f) return 0u;
    if (w >= 65528.0f) return 0xFFFFu;
    uint32_t exp = 0;
    float scaled = w;
    while (scaled >= 2.0f && exp < 15u) {
      scaled *= 0.5f;
      ++exp;
    }
    uint32_t mant = static_cast<uint32_t>((scaled - 1.0f) * 4096.0f + 0.5f);
    if (mant > 0xFFFu) mant = 0xFFFu;
    return static_cast<uint16_t>((exp << 12u) | mant);
  };

  std::vector<float> norms;
  norms.reserve(10200);
  norms.push_back(-0.1f);
  norms.push_back(0.0f);
  norms.push_back(1.0f);
  norms.push_back(1.25f);
  for (uint32_t exp = 0; exp < 16u; ++exp) {
    const float baseW = static_cast<float>(1u << exp);
    for (int d = -2; d <= 2; ++d) {
      const float w = baseW + static_cast<float>(d) * (baseW / 8192.0f);
      norms.push_back((w - 1.0f) / 65534.0f);
    }
  }
  for (uint32_t i = 0; i < 10000u; ++i) {
    norms.push_back(static_cast<float>(i) / 9999.0f);
  }

  for (uint32_t mode : {1u, 2u}) {
    CAPTURE(mode);
    for (float n : norms) {
      const uint16_t got =
          GlideWrapper::EncodeNormDepthToAux16(n, mode, 1.0f, 65535.0f);
      const uint16_t expected = refEncode(n, mode, 1.0f, 65535.0f);
      REQUIRE(got == expected);
    }

    // 2. Bulk converter parity (Float32, D24S8, D16, Rgba24)
    const size_t nCount = 256u;
    std::vector<float> fSrc(nCount);
    std::vector<uint32_t> d24Src(nCount);
    std::vector<uint16_t> d16Src(nCount);
    std::vector<uint8_t> rgbaSrc(nCount * 4u);
    std::vector<uint16_t> out(nCount);
    for (size_t i = 0; i < nCount; ++i) {
      const float fn = static_cast<float>(i) / 255.0f;
      fSrc[i] = fn;
      const uint32_t u24 = static_cast<uint32_t>(fn * 16777215.0f + 0.5f);
      d24Src[i] = (0xA5u << 24u) | (u24 & 0x00FFFFFFu);
      rgbaSrc[i * 4u + 0u] = static_cast<uint8_t>((u24 >> 16u) & 0xFFu);
      rgbaSrc[i * 4u + 1u] = static_cast<uint8_t>((u24 >> 8u) & 0xFFu);
      rgbaSrc[i * 4u + 2u] = static_cast<uint8_t>(u24 & 0xFFu);
      rgbaSrc[i * 4u + 3u] = 0xFFu;
      d16Src[i] = static_cast<uint16_t>(fn * 65535.0f + 0.5f);
    }

    GlideWrapper::ConvertDepthToAux16_Float32(fSrc.data(), out.data(), nCount,
                                              mode, 1.0f, 65535.0f);
    for (size_t i = 0; i < nCount; ++i) {
      REQUIRE(out[i] == GlideWrapper::EncodeNormDepthToAux16(fSrc[i], mode,
                                                             1.0f, 65535.0f));
    }

    GlideWrapper::ConvertDepthToAux16_D24S8(d24Src.data(), out.data(), nCount,
                                            mode, 1.0f, 65535.0f);
    for (size_t i = 0; i < nCount; ++i) {
      const float dn =
          static_cast<float>(d24Src[i] & 0x00FFFFFFu) * (1.0f / 16777215.0f);
      REQUIRE(out[i] == GlideWrapper::EncodeNormDepthToAux16(dn, mode,
                                                             1.0f, 65535.0f));
    }

    GlideWrapper::ConvertDepthToAux16_Rgba24(rgbaSrc.data(), out.data(), nCount,
                                             mode, 1.0f, 65535.0f);
    for (size_t i = 0; i < nCount; ++i) {
      const float dn =
          static_cast<float>(d24Src[i] & 0x00FFFFFFu) * (1.0f / 16777215.0f);
      REQUIRE(out[i] == GlideWrapper::EncodeNormDepthToAux16(dn, mode,
                                                             1.0f, 65535.0f));
    }

    GlideWrapper::ConvertDepthToAux16_D16(d16Src.data(), out.data(), nCount,
                                          mode, 1.0f, 65535.0f);
    for (size_t i = 0; i < nCount; ++i) {
      const float dn = static_cast<float>(d16Src[i]) * (1.0f / 65535.0f);
      REQUIRE(out[i] == GlideWrapper::EncodeNormDepthToAux16(dn, mode,
                                                             1.0f, 65535.0f));
    }
  }

#ifdef __linux__
  // 3. Interleaved 16x depth-draw + AUXBUFFER lock stress in a single frame
  struct EnvGuard {
    std::string key;
    bool had{false};
    std::string saved;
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
  EnvGuard msaaGuard("GLIDE_NG_MSAA");

  const char* backends[] = {"software", "vulkan", "opengl_es"};
  for (const char* be : backends) {
    CAPTURE(be);
    ::setenv("GLIDE_NG_BACKEND", be, 1);
    ::setenv("GLIDE_NG_MSAA", "1", 1);

    grGlideInit();
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grBufferClear(0xFF000000u, 0xFFu, 0xFFFFu);

    auto makeVtx = [](float x, float y, float ooz) {
      GrVertex v{};
      v.x = x;
      v.y = y;
      v.ooz = ooz;
      v.oow = 1.0f;
      v.r = 255.0f;
      v.g = 255.0f;
      v.b = 255.0f;
      v.a = 255.0f;
      return v;
    };

    for (uint32_t j = 0; j < 16u; ++j) {
      const float dx = static_cast<float>((j % 4u) * 100u + 40u);
      const float dy = static_cast<float>((j / 4u) * 90u + 40u);
      const uint32_t expectedZ = 16000u + j * 1000u;
      const float ooz = static_cast<float>(expectedZ);
      GrVertex a = makeVtx(dx, dy, ooz);
      GrVertex b = makeVtx(dx + 80.0f, dy, ooz);
      GrVertex c = makeVtx(dx + 40.0f, dy + 70.0f, ooz);
      grDrawTriangle(&a, &b, &c);

      GrLfbInfo_t lfb{};
      lfb.size = sizeof(lfb);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                        GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &lfb) == FXTRUE);
      const auto* base = static_cast<const uint8_t*>(lfb.lfbPtr);
      const uint32_t px = static_cast<uint32_t>(dx) + 40u;
      const uint32_t py = static_cast<uint32_t>(dy) + 30u;
      const uint16_t gotZ =
          reinterpret_cast<const uint16_t*>(base + py * lfb.strideInBytes)[px];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
      CHECK(gotZ >= expectedZ - 160u);
      CHECK(gotZ <= expectedZ + 160u);
    }

    grBufferSwap(0);
    grSstWinClose();
    grGlideShutdown();
  }

  // 4. W-buffer GPU compute pack parity, mixed AUX+BACKBUFFER staging slot
  //    handoff, sparse AUX writes, and resolution-switch descriptor rebind.
  struct WCase {
    const char* backend;
    const char* msaa;
  };
  const WCase wCases[] = {
      {"software", "1"},
      {"vulkan", "1"},
      {"vulkan", "4"},
      {"opengl_es", "1"},
  };
  for (const auto& tc : wCases) {
    CAPTURE(tc.backend, tc.msaa);
    ::setenv("GLIDE_NG_BACKEND", tc.backend, 1);
    ::setenv("GLIDE_NG_MSAA", tc.msaa, 1);

    grGlideInit();
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grBufferClear(0xFF102030u, 0xFFu, GR_WDEPTHVALUE_FARTHEST);

    auto makeWVtx = [](float x, float y, float wVal, float r, float g,
                       float b) {
      GrVertex v{};
      v.x = x;
      v.y = y;
      v.oow = 1.0f / wVal;
      v.r = r;
      v.g = g;
      v.b = b;
      v.a = 255.0f;
      return v;
    };

    const float w1 = 96.0f;
    const float w2 = 1536.0f;
    GrVertex a1 = makeWVtx(80.0f, 80.0f, w1, 255.0f, 0.0f, 0.0f);
    GrVertex b1 = makeWVtx(240.0f, 80.0f, w1, 255.0f, 0.0f, 0.0f);
    GrVertex c1 = makeWVtx(160.0f, 240.0f, w1, 255.0f, 0.0f, 0.0f);
    grDrawTriangle(&a1, &b1, &c1);

    GrVertex a2 = makeWVtx(320.0f, 80.0f, w2, 0.0f, 0.0f, 255.0f);
    GrVertex b2 = makeWVtx(480.0f, 80.0f, w2, 0.0f, 0.0f, 255.0f);
    GrVertex c2 = makeWVtx(400.0f, 240.0f, w2, 0.0f, 0.0f, 255.0f);
    grDrawTriangle(&a2, &b2, &c2);

    const uint16_t expW1 = GlideWrapper::EncodeNormDepthToAux16(
        (w1 - 1.0f) / 65534.0f, 2u, 1.0f, 65535.0f);
    const uint16_t expW2 = GlideWrapper::EncodeNormDepthToAux16(
        (w2 - 1.0f) / 65534.0f, 2u, 1.0f, 65535.0f);

    auto readAuxWord = [](uint32_t px, uint32_t py) -> uint16_t {
      GrLfbInfo_t lfb{};
      lfb.size = sizeof(lfb);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                        GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &lfb) == FXTRUE);
      const auto* base = static_cast<const uint8_t*>(lfb.lfbPtr);
      const uint16_t val =
          reinterpret_cast<const uint16_t*>(base + py * lfb.strideInBytes)[px];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
      return val;
    };

    const uint16_t gotW1 = readAuxWord(160u, 140u);
    const uint16_t gotW2 = readAuxWord(400u, 140u);
    const uint16_t gotSky = readAuxWord(20u, 20u);
    CHECK(std::abs(static_cast<int>(gotW1) - static_cast<int>(expW1)) <= 8);
    CHECK(std::abs(static_cast<int>(gotW2) - static_cast<int>(expW2)) <= 8);
    CHECK(gotSky >= 0xFFFBu);

    // Read BACKBUFFER color while AUX shadow is cached, then verify repeat
    // AUX readback still preserves materialized shadow data.
    {
      GrLfbInfo_t colorInfo{};
      colorInfo.size = sizeof(colorInfo);
      REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                        GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE,
                        &colorInfo) == FXTRUE);
      const auto* base = static_cast<const uint8_t*>(colorInfo.lfbPtr);
      const uint16_t red565 = reinterpret_cast<const uint16_t*>(
          base + 140u * colorInfo.strideInBytes)[160u];
      REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER) == FXTRUE);
      CHECK(red565 == 0xF800u);
    }
    CHECK(std::abs(static_cast<int>(readAuxWord(160u, 140u)) -
                   static_cast<int>(expW1)) <= 8);
    CHECK(std::abs(static_cast<int>(readAuxWord(400u, 140u)) -
                   static_cast<int>(expW2)) <= 8);

    // Sparse AUX write updates patched region and preserves untouched depth.
    uint16_t patchZ[4] = {33333u, 33333u, 33333u, 33333u};
    REQUIRE(grLfbWriteRegion(GR_BUFFER_AUXBUFFER, 159u, 139u,
                             GR_LFB_SRC_FMT_ZA16, 2u, 2u, 4,
                             patchZ) == FXTRUE);
    const uint16_t patchedVal = readAuxWord(160u, 140u);
    CHECK(patchedVal >= 33133u);
    CHECK(patchedVal <= 33533u);
    CHECK(std::abs(static_cast<int>(readAuxWord(400u, 140u)) -
                   static_cast<int>(expW2)) <= 8);

    grSstWinClose();

    // Resolution switch rebinds AUX depth pack descriptors cleanly.
    REQUIRE(grSstWinOpen(0, GR_RESOLUTION_512x384, GR_REFRESH_60Hz,
                         GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                         1) == FXTRUE);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
    grBufferClear(0xFF000000u, 0xFFu, 0xFFFFu);
    GrVertex z0{};
    z0.x = 120.0f;
    z0.y = 100.0f;
    z0.ooz = 20000.0f;
    z0.oow = 1.0f;
    z0.r = 255.0f;
    z0.a = 255.0f;
    GrVertex z1 = z0;
    z1.x = 360.0f;
    GrVertex z2 = z0;
    z2.x = 240.0f;
    z2.y = 300.0f;
    grDrawTriangle(&z0, &z1, &z2);
    const uint16_t resZ = readAuxWord(240u, 180u);
    CHECK(resZ >= 19840u);
    CHECK(resZ <= 20160u);
    CHECK(readAuxWord(20u, 20u) >= 0xFFFBu);

    grSstWinClose();
    grGlideShutdown();
  }
#endif
}

TEST_CASE("Glide 2.x: Adaptive CpuAuxDepthShadow Lifecycle & Parity",
          "[Glide2][LFB][Depth]") {
  // Part A: Direct unit verification of GlideWrapper::CpuAuxDepthShadow
  {
    GlideWrapper::CpuAuxDepthShadow shadow;
    CHECK_FALSE(shadow.IsArmed());
    CHECK_FALSE(shadow.IsLive());
    CHECK(shadow.GetBufferPtr() == nullptr);

    // 1. Arming threshold: kArmReadThreshold (4) reads arm the shadow.
    for (uint32_t i = 0;
         i + 1u < GlideWrapper::CpuAuxDepthShadow::kArmReadThreshold; ++i) {
      shadow.NoteAuxReadAccess();
      CHECK_FALSE(shadow.IsArmed());
    }
    shadow.NoteAuxReadAccess();
    REQUIRE(shadow.IsArmed());
    CHECK_FALSE(shadow.IsLive());

    // 2. Full-clip OnDepthClear transitions !live -> live with 1024-px stride.
    shadow.OnDepthClear(0xFFFFu, 640u, 480u, 0u, 0u, 640u, 480u, true);
    REQUIRE(shadow.IsLive());
    CHECK(shadow.GetStridePixels() >= 1024u);
    CHECK(shadow.GetStrideBytes() >= 2048u);
    REQUIRE(shadow.GetBufferPtr() != nullptr);

    auto makeV = [](float x, float y, float zNorm, float oow = 1.0f) {
      GlideWrapper::ModernVertex v{};
      v.pos[0] = x;
      v.pos[1] = y;
      v.pos[2] = zNorm;
      v.pos[3] = oow;
      return v;
    };

    // 3. Standard Z (GR_CMP_LESS=1) with depth bias + occlusion rejection.
    shadow.EnqueueTriangle(makeV(100.0f, 100.0f, 0.5f),
                           makeV(200.0f, 100.0f, 0.5f),
                           makeV(150.0f, 200.0f, 0.5f),
                           /*cullMode=*/0u, /*sstOrigin=*/0u,
                           /*depthMode=*/1u, /*compareOp=*/1u,
                           /*biasLevel=*/100, 1.0f, 65535.0f, 0u, 0u, 640u,
                           480u);
    // Farther triangle at same center (depth 0.8) must be rejected by LESS.
    shadow.EnqueueTriangle(makeV(100.0f, 100.0f, 0.8f),
                           makeV(200.0f, 100.0f, 0.8f),
                           makeV(150.0f, 200.0f, 0.8f), 0u, 0u, 1u, 1u, 0,
                           1.0f, 65535.0f, 0u, 0u, 640u, 480u);
    shadow.FlushPending();
    const uint32_t stridePx = shadow.GetStridePixels();
    const uint16_t* ptr = shadow.GetBufferPtr();
    const uint16_t expectedBiasedZ = static_cast<uint16_t>(
        (0.5f + 100.0f / 65535.0f) * 65535.0f + 0.5f);
    CHECK(std::abs(static_cast<int>(ptr[130u * stridePx + 150u]) -
                   static_cast<int>(expectedBiasedZ)) <= 2);
    CHECK(ptr[20u * stridePx + 20u] == 0xFFFFu);

    // 4. Disable<->Z mode toggle preserves live shadow; Z<->W aborts.
    shadow.OnDepthModeChange(1u, 0u);
    CHECK(shadow.IsLive());
    shadow.OnDepthModeChange(0u, 1u);
    CHECK(shadow.IsLive());
    shadow.OnDepthModeChange(1u, 2u);
    CHECK_FALSE(shadow.IsLive());

    // 5. ActivateFromSnapshot + clipped clear preserves outside-clip border.
    std::vector<uint16_t> snap(640u * 480u, 11111u);
    shadow.ActivateFromSnapshot(640u, 480u, 640u * sizeof(uint16_t),
                                snap.data());
    REQUIRE(shadow.IsLive());
    shadow.OnDepthClear(0u, 640u, 480u, 0u, 40u, 640u, 440u, false);
    // Reverse-Z (compareOp=6 GR_CMP_GEQUAL) inside (0,40..640,440).
    shadow.EnqueueTriangle(makeV(200.0f, 100.0f, 0.4f),
                           makeV(360.0f, 100.0f, 0.4f),
                           makeV(280.0f, 260.0f, 0.4f), 0u, 0u, 1u, 6u, 0,
                           1.0f, 65535.0f, 0u, 40u, 640u, 440u);
    shadow.FlushPending();
    ptr = shadow.GetBufferPtr();
    CHECK(ptr[20u * stridePx + 320u] == 11111u);
    CHECK(ptr[460u * stridePx + 320u] == 11111u);
    CHECK(ptr[50u * stridePx + 20u] == 0u);
    CHECK(std::abs(static_cast<int>(ptr[150u * stridePx + 280u]) - 26214) <=
          2);

    // 6. WriteMaskedRegion + CopyRegionTo parity.
    uint16_t patch[4] = {0xFFFFu, 44444u, 44444u, 0xFFFFu};
    uint16_t ref[4] = {0xFFFFu, 0u, 0u, 0xFFFFu};
    shadow.WriteMaskedRegion(280u, 150u, 4u, 1u, 8, patch, ref);
    uint16_t readBack[4]{};
    shadow.CopyRegionTo(280u, 150u, 4u, 1u, 8u, readBack);
    CHECK(std::abs(static_cast<int>(readBack[0]) - 26214) <= 2);
    CHECK(readBack[1] == 44444u);
    CHECK(readBack[2] == 44444u);
    CHECK(std::abs(static_cast<int>(readBack[3]) - 26214) <= 2);

    // 7. W-buffer with non-positive oow discards cleanly without encoding depthFar.
    shadow.OnDepthClear(0xFFFFu, 640u, 480u, 0u, 0u, 640u, 480u, true);
    shadow.EnqueueTriangle(makeV(100.0f, 100.0f, 0.5f, -0.05f),
                           makeV(220.0f, 100.0f, 0.5f, -0.05f),
                           makeV(160.0f, 220.0f, 0.5f, -0.05f), 0u, 0u, 2u, 1u,
                           0, 1.0f, 65535.0f, 0u, 0u, 640u, 480u);
    shadow.FlushPending();
    CHECK(shadow.GetBufferPtr()[140u * stridePx + 160u] == 0xFFFFu);

    // 8. Finish the read frame, then 60 zero-read frames disarm and release.
    shadow.OnSwapBuffers();
    CHECK(shadow.IsArmed());
    for (uint32_t f = 0;
         f < GlideWrapper::CpuAuxDepthShadow::kDisarmZeroReadFrames; ++f) {
      shadow.OnSwapBuffers();
    }
    CHECK_FALSE(shadow.IsArmed());
    CHECK_FALSE(shadow.IsLive());
    CHECK(shadow.GetBufferPtr() == nullptr);
  }

#ifdef __linux__
  // Part B: Multi-frame Glide 2.x E2E parity across software, vulkan, opengl_es
  struct EnvGuard {
    std::string key;
    bool had{false};
    std::string saved;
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
  EnvGuard msaaGuard("GLIDE_NG_MSAA");
  ::setenv("GLIDE_NG_MSAA", "1", 1);

  auto makeZ = [](float x, float y, float ooz, float alpha = 255.0f) {
    GrVertex v{};
    v.x = x;
    v.y = y;
    v.ooz = ooz;
    v.oow = 1.0f;
    v.r = 200.0f;
    v.g = 120.0f;
    v.b = 80.0f;
    v.a = alpha;
    return v;
  };
  auto lockAuxPixel = [](GrOriginLocation_t origin, uint32_t x, uint32_t y,
                         FxU32* outStride = nullptr) -> uint16_t {
    GrLfbInfo_t info{};
    info.size = sizeof(info);
    REQUIRE(grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                      GR_LFBWRITEMODE_ANY, origin, FXFALSE, &info) == FXTRUE);
    CHECK(info.strideInBytes >= 2048u);
    if (outStride) *outStride = info.strideInBytes;
    const auto* base = static_cast<const uint8_t*>(info.lfbPtr);
    const uint16_t val =
        reinterpret_cast<const uint16_t*>(base + y * info.strideInBytes)[x];
    REQUIRE(grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER) == FXTRUE);
    return val;
  };

  struct ParitySample {
    uint16_t tri1;
    uint16_t tri2AfterCutout;
    uint16_t patched;
    uint16_t lowerLeftTri1;
    uint16_t lineVal;
    uint16_t revBorderBefore;
    uint16_t revWall;
    uint16_t revCloser;
    uint16_t revSky;
    uint16_t revWeapon;
    uint16_t revBorderAfter;
  };

  ParitySample swRef{};
  const char* backends[] = {"software", "vulkan", "opengl_es"};
  for (const char* be : backends) {
    CAPTURE(be);
    ::setenv("GLIDE_NG_BACKEND", be, 1);

    // Scenario 1: Standard Z, full clear, DISABLE toggle, alpha cutout, LFB
    // write, lower-left read, and depth-writing line fallback.
    ParitySample cur{};
    {
      grGlideInit();
      REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                           GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                           1) == FXTRUE);
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
      grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
      grDepthBufferFunction(GR_CMP_LESS);
      grDepthMask(FXTRUE);

      // Frame 1: 6 interleaved draws + AUX reads arm GPU CpuAuxDepthShadow.
      grBufferClear(0u, 0xFFu, 0xFFFFu);
      for (uint32_t j = 0; j < 6u; ++j) {
        const float dx = static_cast<float>(40u + j * 80u);
        GrVertex a = makeZ(dx, 60.0f, 10000.0f + j * 1500.0f);
        GrVertex b = makeZ(dx + 60.0f, 60.0f, 10000.0f + j * 1500.0f);
        GrVertex c = makeZ(dx + 30.0f, 140.0f, 10000.0f + j * 1500.0f);
        grDrawTriangle(&a, &b, &c);
        (void)lockAuxPixel(GR_ORIGIN_UPPER_LEFT,
                           static_cast<uint32_t>(dx) + 30u, 90u);
      }
      grBufferSwap(0);

      // Frame 2: full clear makes CpuAuxDepthShadow live!
      grBufferClear(0u, 0xFFu, 0xFFFFu);
      {
        GrVertex a = makeZ(80.0f, 80.0f, 24000.0f);
        GrVertex b = makeZ(240.0f, 80.0f, 24000.0f);
        GrVertex c = makeZ(160.0f, 220.0f, 24000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      {
        // Overlapping closer triangle inside same region (15000 < 24000).
        GrVertex a = makeZ(120.0f, 100.0f, 15000.0f);
        GrVertex b = makeZ(200.0f, 100.0f, 15000.0f);
        GrVertex c = makeZ(160.0f, 180.0f, 15000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      // Temporary GR_DEPTHBUFFER_DISABLE HUD overlay + re-enable ZBUFFER.
      grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
      grDepthMask(FXFALSE);
      {
        GrVertex a = makeZ(10.0f, 10.0f, 500.0f);
        GrVertex b = makeZ(260.0f, 10.0f, 500.0f);
        GrVertex c = makeZ(160.0f, 260.0f, 500.0f);
        grDrawTriangle(&a, &b, &c);
      }
      grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
      grDepthMask(FXTRUE);

      // Alpha-tested cutout triangle with alpha=0 must not alter depth at
      // (340,140).
      {
        GrVertex a = makeZ(260.0f, 80.0f, 31000.0f);
        GrVertex b = makeZ(420.0f, 80.0f, 31000.0f);
        GrVertex c = makeZ(340.0f, 220.0f, 31000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      grAlphaTestFunction(GR_CMP_GREATER);
      grAlphaTestReferenceValue(128u);
      {
        GrVertex a = makeZ(280.0f, 90.0f, 5000.0f, 0.0f);
        GrVertex b = makeZ(400.0f, 90.0f, 5000.0f, 0.0f);
        GrVertex c = makeZ(340.0f, 210.0f, 5000.0f, 0.0f);
        grDrawTriangle(&a, &b, &c);
      }
      grAlphaTestFunction(GR_CMP_ALWAYS);

      // Patch a 4x4 AUX region via grLfbWriteRegion.
      uint16_t auxPatch[16];
      std::fill_n(auxPatch, 16, static_cast<uint16_t>(42000u));
      REQUIRE(grLfbWriteRegion(GR_BUFFER_AUXBUFFER, 100u, 300u,
                               GR_LFB_SRC_FMT_ZA16, 4u, 4u, 8,
                               auxPatch) == FXTRUE);

      cur.tri1 = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 160u, 130u);
      cur.tri2AfterCutout = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 340u, 140u);
      cur.patched = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 102u, 302u);
      cur.lowerLeftTri1 =
          lockAuxPixel(GR_ORIGIN_LOWER_LEFT, 160u, 479u - 130u);

      // Depth-writing DrawLine triggers clean fallback to GPU depth.
      {
        GrVertex l0 = makeZ(480.5f, 100.5f, 18000.0f);
        GrVertex l1 = makeZ(560.5f, 100.5f, 18000.0f);
        grDrawLine(&l0, &l1);
      }
      cur.lineVal = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 520u, 100u);

      grBufferSwap(0);
      grSstWinClose();
      grGlideShutdown();
    }

    // Scenario 2: Pyl-style clipped viewport (0,40..640,440), Reverse-Z
    // (clear=0, GR_CMP_GEQUAL + GR_CMP_EQUAL), and grColorMask(0,0) second
    // clear.
    {
      grGlideInit();
      REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                           GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                           1) == FXTRUE);
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
      grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
      grDepthMask(FXTRUE);

      // Frame 1: seed outside-clip marker at (320, 20), then clip to
      // (0,40..640,440) and run 6 Reverse-Z interleaved draws + AUX reads.
      grClipWindow(0u, 0u, 640u, 480u);
      grDepthBufferFunction(GR_CMP_GEQUAL);
      grBufferClear(0u, 0xFFu, 0u);
      {
        GrVertex a = makeZ(240.0f, 4.0f, 22000.0f);
        GrVertex b = makeZ(400.0f, 4.0f, 22000.0f);
        GrVertex c = makeZ(320.0f, 36.0f, 22000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      grClipWindow(0u, 40u, 640u, 440u);
      grDepthBufferFunction(GR_CMP_GEQUAL);
      for (uint32_t j = 0; j < 6u; ++j) {
        const float dx = static_cast<float>(40u + j * 85u);
        GrVertex a = makeZ(dx, 80.0f, 15000.0f + j * 1000.0f);
        GrVertex b = makeZ(dx + 70.0f, 80.0f, 15000.0f + j * 1000.0f);
        GrVertex c = makeZ(dx + 35.0f, 160.0f, 15000.0f + j * 1000.0f);
        grDrawTriangle(&a, &b, &c);
        (void)lockAuxPixel(GR_ORIGIN_UPPER_LEFT,
                           static_cast<uint32_t>(dx) + 35u, 110u);
      }
      grBufferSwap(0);

      // Frame 2: clipped clear activates CpuAuxDepthShadow via
      // ActivateFromSnapshot!
      grBufferClear(0u, 0xFFu, 0u);
      {
        // Primary wall triangle (GR_CMP_GEQUAL, ooz=30000) + coplanar lightmap
        // triangle (GR_CMP_EQUAL, ooz=30000).
        GrVertex a = makeZ(100.0f, 100.0f, 30000.0f);
        GrVertex b = makeZ(340.0f, 100.0f, 30000.0f);
        GrVertex c = makeZ(220.0f, 340.0f, 30000.0f);
        grDrawTriangle(&a, &b, &c);
        grDepthBufferFunction(GR_CMP_EQUAL);
        grDrawTriangle(&a, &b, &c);
        grDepthBufferFunction(GR_CMP_GEQUAL);
      }
      {
        // Farther occluded triangle (12000 < 30000) -> rejected by GEQUAL.
        GrVertex a = makeZ(150.0f, 120.0f, 12000.0f);
        GrVertex b = makeZ(290.0f, 120.0f, 12000.0f);
        GrVertex c = makeZ(220.0f, 260.0f, 12000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      {
        // Closer prop triangle (45000 >= 30000) inside right sub-region.
        GrVertex a = makeZ(220.0f, 130.0f, 45000.0f);
        GrVertex b = makeZ(310.0f, 130.0f, 45000.0f);
        GrVertex c = makeZ(265.0f, 230.0f, 45000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      cur.revBorderBefore = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 320u, 20u);
      cur.revWall = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 190u, 150u);
      cur.revCloser = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 265u, 170u);
      cur.revSky = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 550u, 200u);

      // Second mid-frame depth-only clear (weapon pass) inside (0,40..640,440).
      grColorMask(FXFALSE, FXFALSE);
      grBufferClear(0u, 0u, 0u);
      grColorMask(FXTRUE, FXFALSE);
      {
        GrVertex a = makeZ(180.0f, 120.0f, 20000.0f);
        GrVertex b = makeZ(320.0f, 120.0f, 20000.0f);
        GrVertex c = makeZ(250.0f, 260.0f, 20000.0f);
        grDrawTriangle(&a, &b, &c);
      }
      cur.revWeapon = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 250u, 180u);
      cur.revBorderAfter = lockAuxPixel(GR_ORIGIN_UPPER_LEFT, 320u, 20u);

      grBufferSwap(0);
      grSstWinClose();
      grGlideShutdown();
    }

    if (std::strcmp(be, "software") == 0) {
      swRef = cur;
      CHECK(cur.tri1 >= 14990u);
      CHECK(cur.tri1 <= 15010u);
      CHECK(cur.tri2AfterCutout >= 30990u);
      CHECK(cur.tri2AfterCutout <= 31010u);
      CHECK(cur.patched == 42000u);
      CHECK(cur.lowerLeftTri1 == cur.tri1);
      CHECK(cur.lineVal >= 17900u);
      CHECK(cur.lineVal <= 18100u);
      CHECK(cur.revBorderBefore >= 21990u);
      CHECK(cur.revBorderBefore <= 22010u);
      CHECK(cur.revWall >= 29990u);
      CHECK(cur.revWall <= 30010u);
      CHECK(cur.revCloser >= 44990u);
      CHECK(cur.revCloser <= 45010u);
      CHECK(cur.revSky == 0u);
      CHECK(cur.revWeapon >= 19990u);
      CHECK(cur.revWeapon <= 20010u);
      CHECK(cur.revBorderAfter == cur.revBorderBefore);
    } else {
      CHECK(std::abs(static_cast<int>(cur.tri1) -
                     static_cast<int>(swRef.tri1)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.tri2AfterCutout) -
                     static_cast<int>(swRef.tri2AfterCutout)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.patched) -
                     static_cast<int>(swRef.patched)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.lowerLeftTri1) -
                     static_cast<int>(swRef.lowerLeftTri1)) <= 2);
      // Line fallback reads back GPU depth where D24/D16 tolerance applies.
      CHECK(std::abs(static_cast<int>(cur.lineVal) -
                     static_cast<int>(swRef.lineVal)) <= 160);
      CHECK(std::abs(static_cast<int>(cur.revBorderBefore) -
                     static_cast<int>(swRef.revBorderBefore)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.revWall) -
                     static_cast<int>(swRef.revWall)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.revCloser) -
                     static_cast<int>(swRef.revCloser)) <= 2);
      CHECK(cur.revSky == swRef.revSky);
      CHECK(std::abs(static_cast<int>(cur.revWeapon) -
                     static_cast<int>(swRef.revWeapon)) <= 2);
      CHECK(std::abs(static_cast<int>(cur.revBorderAfter) -
                     static_cast<int>(swRef.revBorderAfter)) <= 2);
    }
  }
#endif
}

TEST_CASE("Glide 2.x: grLfbReadRegion always outputs 16-bit RGB565 even with padded dstStride >= srcWidth*4",
          "[Glide2][LFB][ReadRegionStride]") {
  ::setenv("GLIDE_NG_HEADLESS", "1", 1);
  ::setenv("GLIDE_NG_BACKEND", "software", 1);
  grGlideInit();
  grSstSelect(0);
  REQUIRE(grSstWinOpen(0, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
                       GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2,
                       1) == FXTRUE);

  grBufferClear(0xFFFF0000u, 0, GR_WDEPTHVALUE_FARTHEST);

  // Read a 6x4 rect into a 16-u16-wide (32-byte) padded buffer:
  // dstStride (32) >= srcWidth * 4 (24), which MUST still emit 16-bit RGB565
  // (0xF800) and leave trailing padding bytes (0xBEEF) untouched.
  std::vector<uint16_t> buf(6u * 16u, 0xBEEFu);
  REQUIRE(grLfbReadRegion(GR_BUFFER_BACKBUFFER, 40, 40, 6, 4, 32, buf.data()) ==
          FXTRUE);
  for (uint32_t r = 0; r < 4; ++r) {
    for (uint32_t c = 0; c < 6; ++c) {
      CHECK(buf[r * 16u + c] == 0xF800u);
    }
    for (uint32_t c = 6; c < 16; ++c) {
      CHECK(buf[r * 16u + c] == 0xBEEFu);
    }
  }
  CHECK(buf[4u * 16u] == 0xBEEFu);

  grSstWinClose();
  grGlideShutdown();
}




