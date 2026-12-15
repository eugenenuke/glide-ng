#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include "glide_ng/env_vars.h"

#include "core/3dfParser.h"
#include "core/BackendManager.h"
#include "core/GlideEntryCommon.h"
#include "core/GlideSplashAnimator.h"
#include "core/LfbManager.h"
#include "core/Logger.h"
#include "core/MathUtils.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"
#include "core/VertexLayout.h"
#include "core/WrapperConfig.h"

#if !defined(_WIN32) && !defined(__linux__)
#define __linux__
#endif

#pragma GCC diagnostic ignored "-Wwrite-strings"

#include <glide.h>

// Fallback legacy defines if internal headers omitted them
#ifndef GR_VERSION
#define GR_EXTENSION 0xa0
#define GR_HARDWARE 0xa1
#define GR_RENDERER 0xa2
#define GR_VENDOR 0xa3
#define GR_VERSION 0xa4
#endif

#ifndef GR_TEXFMT_P_8_6666
#define GR_TEXFMT_P_8_6666 0x6
#endif
#ifndef GR_TEXFMT_P_8_6666_EXT
#define GR_TEXFMT_P_8_6666_EXT 0x6
#endif
#ifndef GR_TEXTABLE_PALETTE_6666_EXT
#define GR_TEXTABLE_PALETTE_6666_EXT 0x3
#endif

extern "C" uint32_t s_sstOrigin;

namespace {
namespace EntryCommon = GlideWrapper::EntryCommon;

EntryCommon::SharedFrontendState s_state;

std::chrono::steady_clock::time_point s_lastSwapTime =
    std::chrono::steady_clock::now();

typedef FxI32 GrChromaRangeMode_t;

uint32_t s_stwHintMask = 0;  // Default: 0 (GR_STWHINT_W_OK)
bool s_shamelessPlugEnabled = false;

std::vector<GrMipMapInfo> s_guTextures;
uint32_t s_guTexNextAddress = 0;
GrMipMapId_t s_currentMipMap[2] = {GR_NULL_MIPMAP_HANDLE,
                                   GR_NULL_MIPMAP_HANDLE};
GrMipMapId_t s_mpMipMap[GLIDE_NUM_VIRTUAL_TMU] = {GR_NULL_MIPMAP_HANDLE,
                                                  GR_NULL_MIPMAP_HANDLE};
GrMPTextureCombineFnc_t s_mpTexCombineFnc = GR_MPTEXTURECOMBINE_ADD;
std::string s_movieName;
bool s_movieRecording = false;

bool s_alphaControlsITRGBLighting = false;
GrErrorCallbackFnc_t s_errorCallback = nullptr;
float s_gammaCorrectionValue = 1.0f;

// Optimized 16-bit 3dfx RLE Decompression Helper
static void Decompress3dfxRle(int width, int height, const uint8_t* src,
                              uint16_t* dst) {
  int count = width * height;
  while (count > 0) {
    uint8_t code = *src++;
    int run = (code & 0x7F) + 1;
    if (code & 0x80) {  // Run-Length Packet
      uint16_t val = 0;
      std::memcpy(&val, src, sizeof(val));
      src += 2;
      for (int i = 0; i < run && count > 0; ++i) {
        *dst++ = val;
        count--;
      }
    } else {  // Literal Packet
      for (int i = 0; i < run && count > 0; ++i) {
        uint16_t val = 0;
        std::memcpy(&val, src, sizeof(val));
        *dst++ = val;
        src += 2;
        count--;
      }
    }
  }
}

inline void SanitizeVertex(GlideWrapper::ModernVertex& mv) {
  EntryCommon::SanitizeVertex(s_state, mv);
}

static bool s_windowOpen = false;

void ResetFrontendState() {
  s_lastSwapTime = std::chrono::steady_clock::now();
  s_state.Reset(/*defaultLfbConstantAlpha=*/255, /*defaultTexCombineFunc=*/0);
  s_windowOpen = false;
  s_stwHintMask = 0;
  s_shamelessPlugEnabled = false;
  s_guTextures.clear();
  s_guTexNextAddress = 0;
  s_currentMipMap[0] = s_currentMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpMipMap[0] = s_mpMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpTexCombineFnc = GR_MPTEXTURECOMBINE_ADD;
  s_movieName.clear();
  s_movieRecording = false;
  s_alphaControlsITRGBLighting = false;
  s_errorCallback = nullptr;
  s_gammaCorrectionValue = 1.0f;
  s_sstOrigin = 0;
  EntryCommon::ResetAutoSplashState();
}
}  // namespace

extern "C" {
uint32_t s_sstOrigin = 0;  // GR_ORIGIN_UPPER_LEFT (Global for grSplash)
FX_ENTRY void FX_CALL grShamelessPlug(
    void);  // Forward declaration of internal watermark renderer

// Opaque state container matching GrState's char padding
// Opaque state container matching GrState's char padding (exactly 312 bytes for
// Glide 2.x ABI!)
struct __attribute__((packed)) GlideWrapperState {
  uint8_t depthMode;
  uint8_t depthCompare;
  uint8_t depthMask;
  int32_t depthBias;

  uint8_t alphaTestOp;
  uint8_t alphaTestRef;

  uint8_t clampS[2];
  uint8_t clampT[2];
  uint8_t minFilter[2];
  uint8_t magFilter[2];

  uint8_t colorFunc;
  uint8_t colorFactor;
  uint8_t colorLocal;
  uint8_t colorOther;
  uint8_t colorInvert;
  uint8_t alphaFunc;
  uint8_t alphaFactor;
  uint8_t alphaLocal;
  uint8_t alphaOther;
  uint8_t alphaInvert;

  uint8_t texRgbFunc[2];
  uint8_t texRgbFactor[2];
  uint8_t texAlphaFunc[2];
  uint8_t texAlphaFactor[2];
  uint32_t boundTex[2];
  uint32_t stwHintMask;

  uint32_t constantColor;
  uint8_t rgbSrcBlend;
  uint8_t rgbDstBlend;
  uint8_t alphaSrcBlend;
  uint8_t alphaDstBlend;
  uint8_t cullMode;
  uint8_t sstOrigin;
  uint32_t clipMinX;
  uint32_t clipMinY;
  uint32_t clipMaxX;
  uint32_t clipMaxY;
  uint8_t fogMode;
  uint32_t fogColor;
  uint8_t fogTable[64];

  uint8_t colorMaskRgb;
  uint8_t colorMaskAlpha;

  uint8_t chromakeyMode;
  uint32_t chromakeyValue;
  uint32_t chromakeyRangeMin;
  uint32_t chromakeyRangeMax;
  uint8_t chromakeyRangeMode;
  struct {
    uint8_t mode;
    GrColor_t minColor;
    GrColor_t maxColor;
  } texChromaState[2];
  uint8_t mipmapMode[2];
  uint8_t lodBlend[2];
  float texLodBias[2];  // Added to support save/restore of LOD bias
  uint8_t ditherMode;
  uint8_t lfbConstantAlpha;
  uint32_t lfbWriteColorFormat;
  uint8_t colorMaskExtMask;
  int8_t texDetailBias[2];
  uint8_t texDetailScale[2];
  float texDetailMax[2];
  uint8_t hasM10ExtState;
  uint8_t texInvertMask;
  uint8_t hasLfbAndTexChromaRangeState;
  uint8_t texChromaRangeMode[2];
  uint16_t lfbConstantDepth;
  uint8_t lfbWriteColorSwizzle;
  uint8_t lfbWriteColorSwizzleSwap;

  // Explicit padding to align exactly to the Glide 2.x standard 312-byte layout
  // size
  uint8_t pad[90];
};

static_assert(sizeof(GlideWrapperState) == 312,
              "GlideWrapperState must be exactly 312 bytes for Glide 2.x ABI "
              "compatibility!");

FX_ENTRY void FX_CALL grGlideInit(void) {
#ifdef GLIDE_NG_FRONTEND_211
  EntryCommon::InitGlide("Glide 2.11", ResetFrontendState,
                         GlideWrapper::CardModel::VoodooGraphics,
                         GlideWrapper::ApiVersion::GLIDE_2_11,
                         /*hasCustomDefaultGlide2Api=*/true);
#else
  EntryCommon::InitGlide("Glide 2.x", ResetFrontendState);
#endif
}

inline void EnsureEngineInitialized() {
#ifdef GLIDE_NG_FRONTEND_211
  EntryCommon::EnsureEngineInitialized(ResetFrontendState,
                                       GlideWrapper::CardModel::VoodooGraphics,
                                       GlideWrapper::ApiVersion::GLIDE_2_11,
                                       /*hasCustomDefaultGlide2Api=*/true);
#else
  EntryCommon::EnsureEngineInitialized(ResetFrontendState);
#endif
}

FX_ENTRY void FX_CALL grGlideShutdown(void) {
  s_windowOpen = false;
#ifdef GLIDE_NG_FRONTEND_211
  EntryCommon::ShutdownGlide("Glide 2.11");
#else
  EntryCommon::ShutdownGlide("Glide 2.x");
#endif
}

FX_ENTRY FxBool FX_CALL grSstWinOpen(AnyPtr hWnd,
                                     GrScreenResolution_t resolution,
                                     GrScreenRefresh_t refresh,
                                     GrColorFormat_t format,
                                     GrOriginLocation_t origin, int nColBuffers,
                                     int nAuxBuffers) {
  EnsureEngineInitialized();
  const auto& cfg = GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
  if (s_windowOpen && cfg.ignoreReopen) {
    GLIDE_LOG(INFO, "Frontend",
              "grSstWinOpen (Glide 2.x) ignored while window is active "
              "(FX_GLIDE_IGNORE_REOPEN=1).");
    return FXTRUE;
  }
  GlideWrapper::BackendManager::GetInstance().SetSplashAnimator(
      std::make_unique<GlideWrapper::GlideSplashAnimator>());
  GLIDE_LOG(INFO, "Frontend",
            "grSstWinOpen (Glide 2.x) invoked. Res="
                << resolution << ", ColorFmt=" << format
                << ", Buffers=" << nColBuffers << ", Aux=" << nAuxBuffers
                << ", Origin=" << origin);
  s_sstOrigin = origin;
  GlideWrapper::VertexLayout::GetInstance().ResetToGlide2Canonical();
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend) return FXFALSE;

  const auto dims = EntryCommon::ResolveResolution(resolution);
  const uint32_t width = dims.width;
  const uint32_t height = dims.height;

  // Reset all frontend static global states to canonical Glide defaults
  s_state.Reset(/*defaultLfbConstantAlpha=*/255, /*defaultTexCombineFunc=*/1,
                width, height);
  s_stwHintMask = 0;
  s_shamelessPlugEnabled = false;
  s_guTextures.clear();
  s_guTexNextAddress = 0;
  s_currentMipMap[0] = s_currentMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpMipMap[0] = s_mpMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpTexCombineFnc = GR_MPTEXTURECOMBINE_ADD;
  s_movieName.clear();
  s_movieRecording = false;
  s_alphaControlsITRGBLighting = false;
  s_gammaCorrectionValue = 1.0f;

  bool attached = GlideWrapper::BackendManager::GetInstance()
                      .AttachWindowWithFallback(
                          cfg,
                          reinterpret_cast<void*>(static_cast<uintptr_t>(hWnd)),
                          width, height, hWnd != 0, /*requestedMsaaSamples=*/0u,
                          s_stwHintMask);
  backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend) return FXFALSE;
  backend->SetPixelFormat(format);
  if (attached) {
    s_windowOpen = true;
    EntryCommon::ConfigureTmuMemoryLimits();
    EntryCommon::ApplySharedStateToBackend(s_state, s_sstOrigin,
                                           /*includeTexInvert=*/true);
    EntryCommon::ApplyPostWinOpenOverrides(s_state, format, nColBuffers,
                                           nAuxBuffers);
    backend->SetSTWHintState(s_stwHintMask);
    EntryCommon::MaybeRunAutoStartupSplash(
        width, height, [](uint32_t w, uint32_t h) {
          grSplash(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h),
                   0u);
        });
  }
  return attached ? FXTRUE : FXFALSE;
}

FX_ENTRY void FX_CALL grSstWinClose(void) {
  EnsureEngineInitialized();
  s_windowOpen = false;
  EntryCommon::CloseWindow("grSstWinClose invoked.");
}

static inline uint32_t EffectiveBackendStwHintMask(uint32_t hintMask) noexcept {
  // Authentic 3dfx CVG rule (gglide.c:1579, 2263): when GR_STWHINT_W_DIFF_TMU0
  // (0x02) is set without GR_STWHINT_W_DIFF_TMU1 (0x08), VertexLayout broadcasts
  // tmuvtx[0].oow into v.tmu_oow[1], so the backend must also sample tmu_oow[1].
  return (hintMask & GR_STWHINT_W_DIFF_TMU0)
             ? (hintMask | GR_STWHINT_W_DIFF_TMU1)
             : hintMask;
}

FX_ENTRY void FX_CALL grHints(GrHint_t hintType, FxU32 hintMask) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grHints invoked: Type=" << hintType << ", Mask=" << hintMask);
  if (hintType == GR_HINT_STWHINT) {
    s_stwHintMask = hintMask;
    GlideWrapper::VertexLayout::GetInstance().SetSTWHintMask(hintMask);
    auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
    if (backend) {
      backend->SetSTWHintState(EffectiveBackendStwHintMask(hintMask));
    }
  }
}

FX_ENTRY void FX_CALL grBufferClear(GrColor_t color, GrAlpha_t alpha,
                                    FxU16 depth) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grBufferClear invoked: color=0x"
                << std::hex << color << std::dec
                << ", alpha=" << static_cast<uint32_t>(alpha)
                << ", depth=" << depth);
  // Flush any persistent LFB write lock before clearing so pre-3D LFB writes
  // (e.g. Carmageddon Voodoo Graphics mode writing the 2D map before clearing
  // depth and drawing the 3D miniscreen) commit chronologically before clear/3D.
  EntryCommon::FlushActiveLfbWriteLock(s_state);
  EntryCommon::ClearBuffer(color, alpha, depth);
}

FX_ENTRY void FX_CALL grBufferSwap(int swap_interval) {
  EnsureEngineInitialized();
  EntryCommon::FlushActiveLfbWriteLock(s_state);
  if (EntryCommon::ShouldRenderShamelessPlug(s_shamelessPlugEnabled)) {
    grShamelessPlug();
  }
  s_lastSwapTime = std::chrono::steady_clock::now();
  EntryCommon::SwapBuffers();
}

FX_ENTRY void FX_CALL grRenderBuffer(GrBuffer_t buffer) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grRenderBuffer invoked for Buffer=" << buffer);
  EntryCommon::SetRenderBuffer(buffer);
}

FX_ENTRY void FX_CALL grDrawTriangle(const GrVertex* a, const GrVertex* b,
                                     const GrVertex* c) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend || !a || !b || !c) return;

  GLIDE_PROFILE_SCOPE("API::grDrawTriangle");
  GLIDE_LOG(TRACE, "Frontend",
            "grDrawTriangle (Glide 2.x) invoked: a=("
                << a->x << "," << a->y << ",oow=" << a->oow << ",rgba=" << a->r
                << "," << a->g << "," << a->b << "," << a->a << ") b=(" << b->x
                << "," << b->y << ",oow=" << b->oow << ") c=(" << c->x << ","
                << c->y << ",oow=" << c->oow << ")");
  GLIDE_INCREMENT_TRIANGLES_PROCESSED(1);

  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  GlideWrapper::ModernVertex va;
  GlideWrapper::ModernVertex vb;
  GlideWrapper::ModernVertex vc;
  layout.DecodeVertexInto(a, va);
  layout.DecodeVertexInto(b, vb);
  layout.DecodeVertexInto(c, vc);

  EntryCommon::SanitizeTriangle(s_state, va, vb, vc);

  EntryCommon::SyncTexturesBeforeDraw(s_state);
  backend->DrawTriangle(va, vb, vc);
}

FX_ENTRY void FX_CALL grTriStats(FxU32* processed, FxU32* drawn) {
  uint32_t p = 0;
  uint32_t d = 0;
  EntryCommon::GetTriStats(processed ? &p : nullptr, drawn ? &d : nullptr);
  if (processed) *processed = static_cast<FxU32>(p);
  if (drawn) *drawn = static_cast<FxU32>(d);
}

FX_ENTRY void FX_CALL grResetTriStats(void) { EntryCommon::ResetTriStats(); }

FX_ENTRY void FX_CALL grSstPerfStats(GrSstPerfStats_t* stats) {
  if (stats) {
    std::memset(stats, 0, sizeof(GrSstPerfStats_t));
    uint32_t pixelsIn = 0;
    uint32_t chromaFail = 0;
    EntryCommon::GetPerfStats(pixelsIn, chromaFail);
    stats->pixelsIn = static_cast<FxU32>(pixelsIn);
    stats->chromaFail = static_cast<FxU32>(chromaFail);
  }
}

FX_ENTRY void FX_CALL grSstResetPerfStats(void) {
  EntryCommon::ResetPerfStats();
}

FX_ENTRY void FX_CALL grDrawLine(const GrVertex* a, const GrVertex* b) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend || !a || !b) return;
  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  GlideWrapper::ModernVertex va = layout.DecodeVertex(a);
  GlideWrapper::ModernVertex vb = layout.DecodeVertex(b);
  SanitizeVertex(va);
  SanitizeVertex(vb);
  GLIDE_LOG(TRACE, "Frontend",
            "grDrawLine (Glide 2.x): a=(" << va.pos[0] << "," << va.pos[1]
                                          << ",z=" << va.pos[2]
                                          << ",oow=" << va.pos[3] << ") b=("
                                          << vb.pos[0] << "," << vb.pos[1]
                                          << ",z=" << vb.pos[2]
                                          << ",oow=" << vb.pos[3] << ")");
  EntryCommon::SyncTexturesBeforeDraw(s_state);
  backend->DrawLine(va, vb);
}

FX_ENTRY void FX_CALL grDrawPoint(const GrVertex* pt) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  GLIDE_LOG(TRACE, "Frontend", "grDrawPoint (Glide 2.x) invoked.");
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend || !pt) return;
  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  GlideWrapper::ModernVertex vpt = layout.DecodeVertex(pt);
  SanitizeVertex(vpt);
  EntryCommon::SyncTexturesBeforeDraw(s_state);
  backend->DrawPoint(vpt);
}

// =============================================================================
// Polygon Fan Decomposition & Forwarding Helpers
// =============================================================================
static void DrawPolygonHelper(const int nverts, const GrVertex vlist[]) {
  if (nverts < 3 || !vlist) return;
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend) return;

  GLIDE_INCREMENT_TRIANGLES_PROCESSED(static_cast<uint64_t>(nverts - 2));
  EntryCommon::SyncTexturesBeforeDraw(s_state);

  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  constexpr int kStackCap = 32;
  GlideWrapper::ModernVertex stackVerts[kStackCap];
  std::vector<GlideWrapper::ModernVertex> heapVerts;
  GlideWrapper::ModernVertex* verts = stackVerts;
  if (nverts > kStackCap) {
    heapVerts.resize(static_cast<size_t>(nverts));
    verts = heapVerts.data();
  }
  for (int i = 0; i < nverts; ++i) {
    layout.DecodeVertexInto(&vlist[i], verts[i]);
    SanitizeVertex(verts[i]);
  }
  GLIDE_LOG(TRACE, "Frontend",
            "DrawPolygonHelper (Glide 2.x): nverts="
                << nverts << " v0=(" << verts[0].pos[0] << ","
                << verts[0].pos[1] << ",z=" << verts[0].pos[2]
                << ",oow=" << verts[0].pos[3] << ",st0=" << verts[0].tex[0]
                << "," << verts[0].tex[1] << ")");
  backend->DrawTriangleFan(verts, static_cast<uint32_t>(nverts));
}

static void DrawPolygonIndexedHelper(const int nverts, const int ilist[],
                                     const GrVertex vlist[]) {
  if (nverts < 3 || !ilist || !vlist) return;
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  if (!backend) return;

  GLIDE_INCREMENT_TRIANGLES_PROCESSED(static_cast<uint64_t>(nverts - 2));
  EntryCommon::SyncTexturesBeforeDraw(s_state);

  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  constexpr int kStackCap = 32;
  GlideWrapper::ModernVertex stackVerts[kStackCap];
  std::vector<GlideWrapper::ModernVertex> heapVerts;
  GlideWrapper::ModernVertex* verts = stackVerts;
  if (nverts > kStackCap) {
    heapVerts.resize(static_cast<size_t>(nverts));
    verts = heapVerts.data();
  }
  for (int i = 0; i < nverts; ++i) {
    layout.DecodeVertexInto(&vlist[ilist[i]], verts[i]);
    SanitizeVertex(verts[i]);
  }
  GLIDE_LOG(TRACE, "Frontend",
            "DrawPolygonIndexedHelper (Glide 2.x): nverts="
                << nverts << " v0=(" << verts[0].pos[0] << ","
                << verts[0].pos[1] << ",z=" << verts[0].pos[2]
                << ",oow=" << verts[0].pos[3] << ",st0=" << verts[0].tex[0]
                << "," << verts[0].tex[1] << ")");
  backend->DrawTriangleFan(verts, static_cast<uint32_t>(nverts));
}

// =============================================================================
// Standard Polygon Drawing APIs (Milestone 3)
// =============================================================================
FX_ENTRY void FX_CALL grDrawPolygon(const int nverts, const int ilist[],
                                    const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonIndexedHelper(nverts, ilist, vlist);
}

FX_ENTRY void FX_CALL grDrawPolygonVertexList(const int nverts,
                                              const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonHelper(nverts, vlist);
}

FX_ENTRY void FX_CALL grDrawPlanarPolygon(const int nverts, const int ilist[],
                                          const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonIndexedHelper(nverts, ilist, vlist);
}

FX_ENTRY void FX_CALL grDrawPlanarPolygonVertexList(const int nverts,
                                                    const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonHelper(nverts, vlist);
}

// =============================================================================
// Anti-Aliased Geometry Forwarding APIs (Milestone 2)
// =============================================================================
FX_ENTRY void FX_CALL grAADrawPoint(const GrVertex* pt) { GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw); grDrawPoint(pt); }

FX_ENTRY void FX_CALL grAADrawLine(const GrVertex* v1, const GrVertex* v2) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  grDrawLine(v1, v2);
}

FX_ENTRY void FX_CALL grAADrawTriangle(const GrVertex* a, const GrVertex* b,
                                       const GrVertex* c, FxBool ab_antialias,
                                       FxBool bc_antialias,
                                       FxBool ca_antialias) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  (void)ab_antialias;
  (void)bc_antialias;
  (void)ca_antialias;
  grDrawTriangle(a, b, c);
}

FX_ENTRY void FX_CALL grAADrawPolygon(const int nverts, const int ilist[],
                                      const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonIndexedHelper(nverts, ilist, vlist);
}

FX_ENTRY void FX_CALL grAADrawPolygonVertexList(const int nverts,
                                                const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  DrawPolygonHelper(nverts, vlist);
}

// =============================================================================
// Clipped Utility Forwarding APIs (Milestone 2)
// =============================================================================
FX_ENTRY void FX_CALL guDrawTriangleWithClip(const GrVertex* a,
                                             const GrVertex* b,
                                             const GrVertex* c) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  grDrawTriangle(a, b, c);
}

FX_ENTRY void FX_CALL guAADrawTriangleWithClip(const GrVertex* a,
                                               const GrVertex* b,
                                               const GrVertex* c) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  grDrawTriangle(a, b, c);
}

FX_ENTRY void FX_CALL grDrawVertexArray(FxU32 mode, FxU32 count,
                                        void* pointers) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  GLIDE_LOG(TRACE, "Frontend",
            "grDrawVertexArray (Glide 2.x) invoked: mode=" << mode << ", count="
                                                           << count);
  if (!pointers || count == 0) return;

  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  const void* const* ptrs = static_cast<const void* const*>(pointers);

  std::vector<GlideWrapper::ModernVertex> vertices(count);
  for (FxU32 i = 0; i < count; ++i) {
    vertices[i] = layout.DecodeVertex(ptrs[i]);
    SanitizeVertex(vertices[i]);
  }

  EntryCommon::DrawVertexList(s_state, mode, count, vertices.data(),
                              /*allowPointsAndLines=*/true);
}

FX_ENTRY void FX_CALL grDrawVertexArrayLinear(FxU32 mode, FxU32 count,
                                              void* pointers, FxU32 stride) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  GLIDE_LOG(TRACE, "Frontend",
            "grDrawVertexArrayLinear (Glide 2.x) invoked: mode="
                << mode << ", count=" << count << ", stride=" << stride);
  if (!pointers || count == 0 || stride == 0) return;

  auto& layout = GlideWrapper::VertexLayout::GetInstance();
  int32_t maxOffset = layout.GetMaxActiveOffset();
  if (static_cast<int32_t>(stride) < maxOffset) {
    GLIDE_LOG(WARN, "Frontend",
              "grDrawVertexArrayLinear: stride ("
                  << stride
                  << ") is smaller than maximum active layout offset ("
                  << maxOffset
                  << "). Rejecting draw call to prevent buffer overflow.");
    return;
  }

  const char* rawBytes = static_cast<const char*>(pointers);

  std::vector<GlideWrapper::ModernVertex> vertices(count);
  for (FxU32 i = 0; i < count; ++i) {
    vertices[i] = layout.DecodeVertex(rawBytes + i * stride);
    SanitizeVertex(vertices[i]);
  }

  EntryCommon::DrawVertexList(s_state, mode, count, vertices.data(),
                              /*allowPointsAndLines=*/true);
}

FX_ENTRY FxBool FX_CALL grSstQueryHardware(GrHwConfiguration* hwconfig) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grSstQueryHardware invoked.");
  if (!hwconfig) return FXFALSE;

  auto& reg = GlideWrapper::EmulationRegistry::GetInstance();
  auto& config = reg.GetConfig();

  std::memset(hwconfig, 0, sizeof(*hwconfig));
  const int tmuCount = static_cast<int>(config.tmuCount);
  const int clampedTmus = std::min(tmuCount, GLIDE_NUM_TMU);

  hwconfig->num_sst = 1;
  if (config.model == GlideWrapper::CardModel::VoodooGraphics) {
    hwconfig->SSTs[0].type = GR_SSTTYPE_VOODOO;
    auto& v = hwconfig->SSTs[0].sstBoard.VoodooConfig;
    v.fbRam = static_cast<int>(config.fbiMemoryMb);
    v.fbiRev = 2;
    v.nTexelfx = tmuCount;
    v.sliDetect = config.enableSli ? FXTRUE : FXFALSE;
    for (int i = 0; i < clampedTmus; ++i) {
      v.tmuConfig[i].tmuRev = 1;
      v.tmuConfig[i].tmuRam = static_cast<int>(config.tmuMemoryMb);
    }
  } else if (config.model == GlideWrapper::CardModel::VoodooRush) {
    hwconfig->SSTs[0].type = GR_SSTTYPE_SST96;
    auto& r = hwconfig->SSTs[0].sstBoard.SST96Config;
    r.fbRam = static_cast<int>(config.fbiMemoryMb);
    r.nTexelfx = tmuCount;
    r.tmuConfig.tmuRev = 1;
    r.tmuConfig.tmuRam = static_cast<int>(config.tmuMemoryMb);
  } else if (config.model == GlideWrapper::CardModel::Voodoo2) {
    // Authentic 3dfx CVG Glide 2.50-2.56 behavior (disst.c:147):
    // grSstQueryHardware translates GR_SSTTYPE_Voodoo2 (3) to GR_SSTTYPE_VOODOO
    // (0) unless FX_GLIDE_REPORT_REAL_HW is defined (strict != NULL check, so
    // any set value including "0" enables raw reporting; unset to disable).
    // Legacy SST-1 apps and 3dfx MiniGL drivers (GLQuake, Quake II, Half-Life)
    // expect GR_SSTTYPE_VOODOO and identify CVG via fbiRev (0x100|rev dual-TMU,
    // 0x80|rev single-TMU). Note GrVoodoo2Config_t is a typedef of
    // GrVoodooConfig_t.
    const bool reportRawType =
        (std::getenv(GLIDE_FX_ENV_REPORT_REAL_HW) != nullptr) ||
        config.reportRealHwFromIni;
    hwconfig->SSTs[0].type =
        reportRawType ? GR_SSTTYPE_Voodoo2 : GR_SSTTYPE_VOODOO;
    auto& v2 = hwconfig->SSTs[0].sstBoard.Voodoo2Config;
    v2.fbRam = static_cast<int>(config.fbiMemoryMb);
    v2.fbiRev = (tmuCount >= 2) ? 0x102 : 0x82;
    v2.nTexelfx = tmuCount;
    v2.sliDetect = config.enableSli ? FXTRUE : FXFALSE;
    for (int i = 0; i < clampedTmus; ++i) {
      v2.tmuConfig[i].tmuRev = 1;
      v2.tmuConfig[i].tmuRam = static_cast<int>(config.tmuMemoryMb);
    }
  } else {
    // Authentic 3dfx H3/H5 Glide 2.60/2.61 encoding (gpci.c:763-803):
    // Banshee/Voodoo3/Voodoo4/Voodoo5 report GR_SSTTYPE_VOODOO (or
    // GR_SSTTYPE_SST96 when FX_GLIDE_EMUL_RUSH is enabled) with
    // fbiRev/tmuRev = 0x1002 (Banshee) or 0x11002 (Voodoo3/VSA-100).
    const int revBase =
        (config.model == GlideWrapper::CardModel::VoodooBanshee) ? 0x1002
                                                                 : 0x11002;
    bool reportRush = config.emulRushFromIni;
    if (const char* envRush = std::getenv(GLIDE_FX_ENV_EMUL_RUSH)) {
      if (envRush[0] != '\0') {
        std::string val(envRush);
        std::transform(val.begin(), val.end(), val.begin(),
                       [](unsigned char c) {
                         return static_cast<char>(std::tolower(c));
                       });
        reportRush = !(val == "0" || val == "false" || val == "off" ||
                       val == "no");
      }
    }
    if (reportRush) {
      hwconfig->SSTs[0].type = GR_SSTTYPE_SST96;
      auto& r = hwconfig->SSTs[0].sstBoard.SST96Config;
      r.fbRam = static_cast<int>(config.fbiMemoryMb);
      r.nTexelfx = tmuCount;
      r.tmuConfig.tmuRev = revBase;
      r.tmuConfig.tmuRam = static_cast<int>(config.tmuMemoryMb);
    } else {
      hwconfig->SSTs[0].type = GR_SSTTYPE_VOODOO;
      auto& v = hwconfig->SSTs[0].sstBoard.VoodooConfig;
      v.fbRam = static_cast<int>(config.fbiMemoryMb);
      v.fbiRev = revBase;
      v.nTexelfx = tmuCount;
      v.sliDetect = FXFALSE;
      for (int i = 0; i < clampedTmus; ++i) {
        v.tmuConfig[i].tmuRev = revBase;
        v.tmuConfig[i].tmuRam = static_cast<int>(config.tmuMemoryMb);
      }
    }
  }

  return FXTRUE;
}

FX_ENTRY FxBool FX_CALL grSstQueryBoards(GrHwConfiguration* hwconfig) {
  return grSstQueryHardware(hwconfig);
}

FX_ENTRY void FX_CALL grGlideGetVersion(char version[80]) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grGlideGetVersion invoked.");
  if (version) {
    const auto& config =
        GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
    std::strncpy(version, GlideWrapper::FormatApiVersionString(config.apiVersion),
                 80);
    version[79] = '\0';
  }
}

FX_ENTRY void FX_CALL grSstSelect(int which_sst) {
  GLIDE_LOG(DEBUG, "Frontend", "grSstSelect invoked for SST=" << which_sst);
}

FX_ENTRY void FX_CALL grGet(FxU32 pname, FxU32 plength, FxI32* params) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grGet (Glide 2.x) invoked for pname: " << pname);
  if (!params) return;

  const auto& config =
      GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
  GlideWrapper::CardModel card = config.model;

  switch (pname) {
    case GR_MEMORY_FB:
      if (plength >= 4) {
        const uint32_t fbMb = std::max(1u, config.fbiMemoryMb);
        params[0] = static_cast<FxI32>(fbMb * 1024u * 1024u);
      }
      break;
    case GR_MEMORY_TMU:
      if (plength >= 4) {
        const uint32_t tmuMb = std::max(1u, config.tmuMemoryMb);
        params[0] = static_cast<FxI32>(tmuMb * 1024u * 1024u);
      }
      break;
    case GR_NUM_BOARDS:
      if (plength >= 4) {
        params[0] = 1;
      }
      break;
    case GR_NUM_TMU:
      if (plength >= 4) {
        params[0] = static_cast<FxI32>(config.tmuCount);
      }
      break;
    case GR_MAX_TEXTURE_SIZE:
      if (plength >= 4) {
        params[0] = (card >= GlideWrapper::CardModel::Voodoo4) ? 2048 : 256;
      }
      break;
    case GR_MAX_TEXTURE_ASPECT_RATIO:
      if (plength >= 4) {
        params[0] = 3;
      }
      break;
    case GR_BITS_DEPTH:
      if (plength >= 4) {
        params[0] = 16;
      }
      break;
    case GR_BITS_RGBA:
      if (plength >= 16) {
        params[0] = 5;
        params[1] = 6;
        params[2] = 5;
        params[3] = 0;
      } else if (plength >= 4) {
        params[0] = 16;
      }
      break;
    case GR_FOG_TABLE_ENTRIES:
      if (plength >= 4) {
        params[0] = 64;
      }
      break;
    case GR_GAMMA_TABLE_ENTRIES:
      if (plength >= 4) {
        params[0] = 256;
      }
      break;
    case GR_REVISION_FB:
    case GR_REVISION_TMU:
      if (plength >= 4) {
        switch (card) {
          case GlideWrapper::CardModel::VoodooGraphics:
            params[0] = (pname == GR_REVISION_FB) ? 2 : 1;
            break;
          case GlideWrapper::CardModel::VoodooRush:
            params[0] = 1;
            break;
          case GlideWrapper::CardModel::Voodoo2:
            params[0] = (pname == GR_REVISION_FB)
                            ? ((config.tmuCount >= 2u) ? 0x102 : 0x82)
                            : 1;
            break;
          case GlideWrapper::CardModel::VoodooBanshee:
            params[0] = 0x1000;
            break;
          case GlideWrapper::CardModel::Voodoo3:
            params[0] = 0x11100;
            break;
          case GlideWrapper::CardModel::Voodoo4:
            params[0] = 0x11104;
            break;
          case GlideWrapper::CardModel::Voodoo5:
            params[0] = 0x11105;
            break;
        }
      }
      break;
    case GR_IS_BUSY:
      if (plength >= 4) {
        params[0] = 0;
      }
      break;
    case GR_WDEPTH_MIN_MAX:
      if (plength >= 8) {
        params[0] = 0;
        params[1] = 65535;
      }
      break;
    case GR_ZDEPTH_MIN_MAX:
      if (plength >= 8) {
        params[0] = 65535;
        params[1] = 0;
      }
      break;
    default:
      GLIDE_LOG(WARN, "Frontend",
                "grGet (Glide 2.x) unknown or unsupported pname=" << pname);
      break;
  }
}

FX_ENTRY void FX_CALL grClipWindow(FxU32 minx, FxU32 miny, FxU32 maxx,
                                   FxU32 maxy) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grClipWindow invoked: " << minx << "," << miny << " to " << maxx
                                     << "," << maxy);
  EntryCommon::SetClipWindow(s_state, minx, miny, maxx, maxy);
}

FX_ENTRY FxU32 FX_CALL grTexMinAddress(GrChipID_t tmu) {
  GLIDE_LOG(DEBUG, "Frontend", "grTexMinAddress invoked for TMU=" << tmu);
  return 0;
}

FX_ENTRY FxU32 FX_CALL grTexMaxAddress(GrChipID_t tmu) {
  EnsureEngineInitialized();
  const auto& config = GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
  if (tmu < 0 || static_cast<uint32_t>(tmu) >= config.tmuCount) {
    GLIDE_LOG(DEBUG, "Frontend",
              "grTexMaxAddress invoked for unavailable TMU=" << tmu << " -> 0");
    return 0;
  }
  const uint32_t tmuBytes = std::max(1u, config.tmuMemoryMb) * 1024u * 1024u;
  // Authentic 3dfx ditex.c returns the last valid aligned texture start
  // address (total_mem - SST_TEXTURE_ALIGN: 8 bytes on SST-1/CVG, 16 bytes on
  // H3/H5).
  const uint32_t texAlign =
      (config.model >= GlideWrapper::CardModel::VoodooBanshee) ? 16u : 8u;
  const uint32_t maxAddress = tmuBytes - texAlign;
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexMaxAddress invoked for TMU=" << tmu << " -> 0x" << std::hex
                                               << maxAddress << std::dec);
  return maxAddress;
}

FX_ENTRY FxU32 FX_CALL grTexCalcMemRequired(GrLOD_t lodmin, GrLOD_t lodmax,
                                            GrAspectRatio_t aspect,
                                            GrTextureFormat_t fmt) {
  GLIDE_LOG(DEBUG, "Frontend", "grTexCalcMemRequired invoked.");
  return GlideWrapper::TextureManager::GetInstance().CalculateMemoryRequired(
      lodmin, lodmax, aspect, fmt);
}

FX_ENTRY void FX_CALL grGlideGetState(GrState* state) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grGlideGetState invoked.");
  if (!state) return;
  auto* ws = reinterpret_cast<GlideWrapperState*>(state);
  std::memset(ws, 0, sizeof(GlideWrapperState));
  ws->depthMode = s_state.depthMode;
  ws->depthCompare = s_state.depthCompare;
  ws->depthMask = s_state.depthMask ? 1 : 0;
  ws->depthBias = s_state.depthBias;
  ws->alphaTestOp = s_state.alphaTestOp;
  ws->alphaTestRef = s_state.alphaTestRef;
  for (int i = 0; i < 2; ++i) {
    ws->clampS[i] = static_cast<uint8_t>(s_state.clampS[i]);
    ws->clampT[i] = static_cast<uint8_t>(s_state.clampT[i]);
    ws->minFilter[i] = static_cast<uint8_t>(s_state.minFilter[i]);
    ws->magFilter[i] = static_cast<uint8_t>(s_state.magFilter[i]);
  }
  ws->colorFunc = s_state.colorFunc;
  ws->colorFactor = s_state.colorFactor;
  ws->colorLocal = s_state.colorLocal;
  ws->colorOther = s_state.colorOther;
  ws->colorInvert = s_state.colorInvert ? 1 : 0;
  ws->alphaFunc = s_state.alphaFunc;
  ws->alphaFactor = s_state.alphaFactor;
  ws->alphaLocal = s_state.alphaLocal;
  ws->alphaOther = s_state.alphaOther;
  ws->alphaInvert = s_state.alphaInvert ? 1 : 0;
  for (int i = 0; i < 2; ++i) {
    ws->texRgbFunc[i] = static_cast<uint8_t>(s_state.texRgbFunc[i]);
    ws->texRgbFactor[i] = static_cast<uint8_t>(s_state.texRgbFactor[i]);
    ws->texAlphaFunc[i] = static_cast<uint8_t>(s_state.texAlphaFunc[i]);
    ws->texAlphaFactor[i] = static_cast<uint8_t>(s_state.texAlphaFactor[i]);
  }
  std::memcpy(ws->boundTex, s_state.boundTex, sizeof(s_state.boundTex));
  ws->stwHintMask = s_stwHintMask;
  ws->constantColor = s_state.constantColor;
  ws->rgbSrcBlend = s_state.rgbSrcBlend;
  ws->rgbDstBlend = s_state.rgbDstBlend;
  ws->alphaSrcBlend = s_state.alphaSrcBlend;
  ws->alphaDstBlend = s_state.alphaDstBlend;
  ws->cullMode = s_state.cullMode;
  ws->sstOrigin = s_sstOrigin;
  ws->clipMinX = s_state.clipMinX;
  ws->clipMinY = s_state.clipMinY;
  ws->clipMaxX = s_state.clipMaxX;
  ws->clipMaxY = s_state.clipMaxY;
  ws->fogMode = s_state.fogMode;
  ws->fogColor = s_state.fogColor;
  std::memcpy(ws->fogTable, s_state.fogTable, sizeof(s_state.fogTable));
  ws->colorMaskRgb = s_state.colorMaskRgb ? 1 : 0;
  ws->colorMaskAlpha = s_state.colorMaskAlpha ? 1 : 0;
  ws->chromakeyMode = s_state.chromakeyMode;
  ws->chromakeyValue = s_state.chromakeyValue;
  ws->chromakeyRangeMin = s_state.chromakeyRangeMin;
  ws->chromakeyRangeMax = s_state.chromakeyRangeMax;
  ws->chromakeyRangeMode = s_state.chromakeyRangeMode;
  for (int i = 0; i < 2; ++i) {
    ws->texChromaState[i].mode = s_state.texChromaState[i].mode;
    ws->texChromaState[i].minColor = s_state.texChromaState[i].minColor;
    ws->texChromaState[i].maxColor = s_state.texChromaState[i].maxColor;
  }
  for (int i = 0; i < 2; ++i) {
    ws->mipmapMode[i] = static_cast<uint8_t>(s_state.mipmapMode[i]);
  }
  for (int i = 0; i < 2; ++i) {
    ws->lodBlend[i] = s_state.lodBlend[i] ? 1 : 0;
  }
  std::memcpy(ws->texLodBias, s_state.texLodBias, sizeof(s_state.texLodBias));
  ws->ditherMode = s_state.ditherMode;
  ws->lfbConstantAlpha = s_state.lfbConstantAlpha;
  ws->lfbWriteColorFormat = s_state.lfbWriteColorFormat;
  ws->colorMaskExtMask = static_cast<uint8_t>(
      (s_state.colorMaskR ? 1u : 0u) | (s_state.colorMaskG ? 2u : 0u) |
      (s_state.colorMaskB ? 4u : 0u));
  for (int i = 0; i < 2; ++i) {
    ws->texDetailBias[i] = static_cast<int8_t>(s_state.texDetailBias[i]);
    ws->texDetailScale[i] = s_state.texDetailScale[i];
    ws->texDetailMax[i] = s_state.texDetailMax[i];
  }
  ws->hasM10ExtState = 1u;
  ws->texInvertMask = static_cast<uint8_t>(
      (s_state.texRgbInvert[0] ? 1u : 0u) |
      (s_state.texAlphaInvert[0] ? 2u : 0u) |
      (s_state.texRgbInvert[1] ? 4u : 0u) |
      (s_state.texAlphaInvert[1] ? 8u : 0u));
  ws->hasLfbAndTexChromaRangeState = 1u;
  for (int i = 0; i < 2; ++i) {
    ws->texChromaRangeMode[i] =
        static_cast<uint8_t>(s_state.texChromaState[i].rangeMode);
  }
  ws->lfbConstantDepth = s_state.lfbConstantDepth;
  ws->lfbWriteColorSwizzle = s_state.lfbWriteColorSwizzle ? 1u : 0u;
  ws->lfbWriteColorSwizzleSwap = s_state.lfbWriteColorSwizzleSwap ? 1u : 0u;
}

FX_ENTRY void FX_CALL grGlideSetState(const GrState* state) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grGlideSetState invoked.");
  if (!state) return;
  const auto* ws = reinterpret_cast<const GlideWrapperState*>(state);

  // Sanitize all restored state enums and boundaries (parity with Glide 3.x)
  s_state.depthMode =
      (ws->depthMode > GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS)
          ? GR_DEPTHBUFFER_DISABLE
          : ws->depthMode;
  s_state.depthCompare =
      (ws->depthCompare > 7) ? 1 : ws->depthCompare;  // GR_CMP_LESS
  s_state.depthMask = ws->depthMask != 0;
  s_state.depthBias = ws->depthBias;
  s_state.alphaTestOp =
      (ws->alphaTestOp > 7) ? 7 : ws->alphaTestOp;  // GR_CMP_ALWAYS
  s_state.alphaTestRef = ws->alphaTestRef;
  for (int i = 0; i < 2; ++i) {
    s_state.clampS[i] = (ws->clampS[i] > 2) ? 0 : ws->clampS[i];
    s_state.clampT[i] = (ws->clampT[i] > 2) ? 0 : ws->clampT[i];
    s_state.minFilter[i] = (ws->minFilter[i] > 1) ? 0 : ws->minFilter[i];
    s_state.magFilter[i] = (ws->magFilter[i] > 1) ? 0 : ws->magFilter[i];
  }
  s_state.colorFunc = ws->colorFunc;
  s_state.colorFactor = ws->colorFactor;
  s_state.colorLocal = ws->colorLocal;
  s_state.colorOther = ws->colorOther;
  s_state.colorInvert = ws->colorInvert != 0;
  s_state.alphaFunc = ws->alphaFunc;
  s_state.alphaFactor = ws->alphaFactor;
  s_state.alphaLocal = ws->alphaLocal;
  s_state.alphaOther = ws->alphaOther;
  s_state.alphaInvert = ws->alphaInvert != 0;
  for (int i = 0; i < 2; ++i) {
    s_state.texRgbFunc[i] = ws->texRgbFunc[i];
    s_state.texRgbFactor[i] = ws->texRgbFactor[i];
    s_state.texAlphaFunc[i] = ws->texAlphaFunc[i];
    s_state.texAlphaFactor[i] = ws->texAlphaFactor[i];
  }
  std::memcpy(s_state.boundTex, ws->boundTex, sizeof(s_state.boundTex));
  s_stwHintMask = ws->stwHintMask;
  GlideWrapper::VertexLayout::GetInstance().SetSTWHintMask(s_stwHintMask);
  s_state.constantColor = ws->constantColor;
  s_state.rgbSrcBlend =
      (ws->rgbSrcBlend > 15) ? 4 : ws->rgbSrcBlend;  // GR_BLEND_ONE
  s_state.rgbDstBlend =
      (ws->rgbDstBlend > 15) ? 0 : ws->rgbDstBlend;  // GR_BLEND_ZERO
  s_state.alphaSrcBlend = (ws->alphaSrcBlend > 15) ? 4 : ws->alphaSrcBlend;
  s_state.alphaDstBlend = (ws->alphaDstBlend > 15) ? 0 : ws->alphaDstBlend;
  s_state.cullMode =
      (ws->cullMode > 2) ? 0 : ws->cullMode;  // GR_CULL_DISABLE
  s_sstOrigin = (ws->sstOrigin > 1) ? 0 : ws->sstOrigin;

  uint32_t winWidth = 640;
  uint32_t winHeight = 480;
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    winWidth = b->GetGuestWidth();
    winHeight = b->GetGuestHeight();
  }
  s_state.clipMinX = std::min(ws->clipMinX, winWidth);
  s_state.clipMinY = std::min(ws->clipMinY, winHeight);
  s_state.clipMaxX = std::max(s_state.clipMinX, std::min(ws->clipMaxX, winWidth));
  s_state.clipMaxY =
      std::max(s_state.clipMinY, std::min(ws->clipMaxY, winHeight));
  s_state.fogMode = ws->fogMode;
  s_state.fogColor = ws->fogColor;
  std::memcpy(s_state.fogTable, ws->fogTable, sizeof(s_state.fogTable));
  s_state.colorMaskRgb = ws->colorMaskRgb != 0;
  s_state.colorMaskAlpha = ws->colorMaskAlpha != 0;
  s_state.chromakeyMode = ws->chromakeyMode;
  s_state.chromakeyValue = ws->chromakeyValue;
  s_state.chromakeyRangeMin = ws->chromakeyRangeMin;
  s_state.chromakeyRangeMax = ws->chromakeyRangeMax;
  s_state.chromakeyRangeMode = ws->chromakeyRangeMode;
  for (int i = 0; i < 2; ++i) {
    s_state.texChromaState[i].mode = ws->texChromaState[i].mode;
    s_state.texChromaState[i].minColor = ws->texChromaState[i].minColor;
    s_state.texChromaState[i].maxColor = ws->texChromaState[i].maxColor;
  }
  for (int i = 0; i < 2; ++i) {
    s_state.mipmapMode[i] = (ws->mipmapMode[i] > 2) ? 0 : ws->mipmapMode[i];
  }
  for (int i = 0; i < 2; ++i) {
    s_state.lodBlend[i] = ws->lodBlend[i] != 0;
  }
  std::memcpy(s_state.texLodBias, ws->texLodBias, sizeof(s_state.texLodBias));
  s_state.ditherMode = (ws->ditherMode > 2) ? 0 : ws->ditherMode;
  s_state.lfbConstantAlpha = ws->lfbConstantAlpha;
  s_state.lfbWriteColorFormat = ws->lfbWriteColorFormat;
  if (ws->hasM10ExtState != 0) {
    s_state.colorMaskR = (ws->colorMaskExtMask & 1u) != 0;
    s_state.colorMaskG = (ws->colorMaskExtMask & 2u) != 0;
    s_state.colorMaskB = (ws->colorMaskExtMask & 4u) != 0;
    s_state.colorMaskRgb =
        (s_state.colorMaskR || s_state.colorMaskG || s_state.colorMaskB);
    for (int i = 0; i < 2; ++i) {
      s_state.texDetailBias[i] =
          std::clamp<int32_t>(ws->texDetailBias[i], -32, 31);
      s_state.texDetailScale[i] = std::min<uint8_t>(ws->texDetailScale[i], 7u);
      s_state.texDetailMax[i] = std::clamp(ws->texDetailMax[i], 0.0f, 1.0f);
    }
    s_state.texRgbInvert[0] = (ws->texInvertMask & 1u) != 0;
    s_state.texAlphaInvert[0] = (ws->texInvertMask & 2u) != 0;
    s_state.texRgbInvert[1] = (ws->texInvertMask & 4u) != 0;
    s_state.texAlphaInvert[1] = (ws->texInvertMask & 8u) != 0;
  } else {
    s_state.colorMaskR = s_state.colorMaskRgb;
    s_state.colorMaskG = s_state.colorMaskRgb;
    s_state.colorMaskB = s_state.colorMaskRgb;
    s_state.texRgbInvert[0] = false;
    s_state.texAlphaInvert[0] = false;
    s_state.texRgbInvert[1] = false;
    s_state.texAlphaInvert[1] = false;
  }
  if (ws->hasLfbAndTexChromaRangeState != 0) {
    for (int i = 0; i < 2; ++i) {
      s_state.texChromaState[i].rangeMode = ws->texChromaRangeMode[i];
    }
    s_state.lfbConstantDepth = ws->lfbConstantDepth;
    const bool newSwiz = (ws->lfbWriteColorSwizzle != 0);
    const bool newSwap = (ws->lfbWriteColorSwizzleSwap != 0);
    if (s_state.lfbWriteColorSwizzle != newSwiz ||
        s_state.lfbWriteColorSwizzleSwap != newSwap) {
      EntryCommon::FlushActiveLfbWriteLock(s_state);
    }
    s_state.lfbWriteColorSwizzle = newSwiz;
    s_state.lfbWriteColorSwizzleSwap = newSwap;
  } else {
    for (int i = 0; i < 2; ++i) {
      s_state.texChromaState[i].rangeMode = s_state.texChromaState[i].mode;
    }
  }

  EntryCommon::ApplySharedStateToBackend(s_state, s_sstOrigin,
                                         /*includeTexInvert=*/true);
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    b->SetSTWHintState(EffectiveBackendStwHintMask(s_stwHintMask));
  }
}

FX_ENTRY void FX_CALL grColorCombine(GrCombineFunction_t fnc,
                                     GrCombineFactor_t factor,
                                     GrCombineLocal_t local,
                                     GrCombineOther_t other, FxBool invert) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grColorCombine invoked: Function="
                << fnc << ", Factor=" << factor << ", Local=" << local
                << ", Other=" << other << ", Invert=" << invert);
  EntryCommon::SetColorCombine(s_state, fnc, factor, local, other, invert != 0);
}

FX_ENTRY void FX_CALL grAlphaCombine(GrCombineFunction_t fnc,
                                     GrCombineFactor_t factor,
                                     GrCombineLocal_t local,
                                     GrCombineOther_t other, FxBool invert) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grAlphaCombine invoked: Function="
                << fnc << ", Factor=" << factor << ", Local=" << local
                << ", Other=" << other << ", Invert=" << invert);
  EntryCommon::SetAlphaCombine(s_state, fnc, factor, local, other, invert != 0);
}

FX_ENTRY void FX_CALL grTexCombine(GrChipID_t tmu, GrCombineFunction_t rgbFnc,
                                   GrCombineFactor_t rgbFactor,
                                   GrCombineFunction_t alphaFnc,
                                   GrCombineFactor_t alphaFactor,
                                   FxBool rgbInvert, FxBool alphaInvert) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexCombine invoked for TMU="
                << tmu << " rgb=(" << rgbFnc << "," << rgbFactor << ","
                << rgbInvert << ") alpha=(" << alphaFnc << "," << alphaFactor
                << "," << alphaInvert << ")");
  EntryCommon::SetTexCombine(s_state, tmu, rgbFnc, rgbFactor, alphaFnc,
                             alphaFactor, rgbInvert != 0, alphaInvert != 0,
                             /*forwardInverts=*/true);
}

FX_ENTRY void FX_CALL grAlphaBlendFunction(GrAlphaBlendFnc_t rgbSf,
                                           GrAlphaBlendFnc_t rgbDf,
                                           GrAlphaBlendFnc_t alphaSf,
                                           GrAlphaBlendFnc_t alphaDf) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grAlphaBlendFunction invoked: rgb=("
                << rgbSf << "," << rgbDf << "), alpha=(" << alphaSf << ","
                << alphaDf << ")");
  EntryCommon::SetAlphaBlendFunction(s_state, rgbSf, rgbDf, alphaSf, alphaDf);
}

FX_ENTRY void FX_CALL grAlphaTestFunction(GrCmpFnc_t fnc) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grAlphaTestFunction invoked: fnc=" << fnc);
  EntryCommon::SetAlphaTestFunction(s_state, fnc);
}

FX_ENTRY void FX_CALL grAlphaTestReferenceValue(GrAlpha_t refVal) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grAlphaTestReferenceValue invoked: " << static_cast<int>(refVal));
  EntryCommon::SetAlphaTestReferenceValue(s_state, refVal);
}

FX_ENTRY void FX_CALL grTexFilterMode(GrChipID_t tmu,
                                      GrTextureFilterMode_t minfilter,
                                      GrTextureFilterMode_t magfilter) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexFilterMode invoked for TMU=" << tmu << ", min=" << minfilter
                                               << ", mag=" << magfilter);
  EntryCommon::SetTexFilterMode(s_state, tmu, minfilter, magfilter);
}

FX_ENTRY void FX_CALL grTexClampMode(GrChipID_t tmu,
                                     GrTextureClampMode_t s_clampmode,
                                     GrTextureClampMode_t t_clampmode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexClampMode invoked for TMU=" << tmu << ", s=" << s_clampmode
                                              << ", t=" << t_clampmode);
  EntryCommon::SetTexClampMode(s_state, tmu, s_clampmode, t_clampmode);
}

FX_ENTRY void FX_CALL grTexMipMapMode(GrChipID_t tmu, GrMipMapMode_t mode,
                                      FxBool lodBlend) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexMipMapMode (Glide 2.x) invoked for TMU="
                << tmu << ", mode=" << mode << ", lodBlend=" << lodBlend);
  EntryCommon::SetTexMipMapMode(s_state, tmu, mode, lodBlend != 0);
}

FX_ENTRY void FX_CALL grDepthBufferMode(GrDepthBufferMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grDepthBufferMode invoked: " << mode);
  EntryCommon::SetDepthMode(s_state, mode);
}

FX_ENTRY void FX_CALL grDepthBufferFunction(GrCmpFnc_t fnc) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grDepthBufferFunction invoked: fnc=" << fnc);
  EntryCommon::SetDepthFunction(s_state, fnc);
}

FX_ENTRY void FX_CALL grDepthMask(FxBool mask) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grDepthMask invoked: " << mask);
  EntryCommon::SetDepthMask(s_state, mask != 0);
}

FX_ENTRY void FX_CALL grDepthBiasLevel(FxI16 level) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grDepthBiasLevel invoked: " << level);
  EntryCommon::SetDepthBias(s_state, level);
}

FX_ENTRY void FX_CALL grSstOrigin(GrOriginLocation_t origin) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grSstOrigin invoked: " << origin);
  EntryCommon::SetSstOrigin(s_sstOrigin, origin);
}

FX_ENTRY void FX_CALL grSstIdle(void) {
  GLIDE_LOG(DEBUG, "Frontend", "grSstIdle invoked.");
  EntryCommon::SstIdle();
}

FX_ENTRY void FX_CALL grCullMode(GrCullMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "grCullMode invoked: " << mode);
  EntryCommon::SetCullMode(s_state, mode);
}

FX_ENTRY void FX_CALL grTexDownloadMipMap(GrChipID_t tmu, FxU32 startAddress,
                                          FxU32 evenOdd, GrTexInfo* info) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  if (info) {
    GLIDE_LOG(DEBUG, "Frontend",
              "grTexDownloadMipMap invoked for TMU="
                  << tmu << ", addr=0x" << std::hex << startAddress << std::dec
                  << ", largeLod=" << info->largeLod
                  << ", smallLod=" << info->smallLod
                  << ", aspect=" << info->aspectRatio
                  << ", fmt=" << info->format);
  } else {
    GLIDE_LOG(DEBUG, "Frontend",
              "grTexDownloadMipMap invoked for TMU=" << tmu << " (info=NULL)");
  }
  if (info && info->data) {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    const uint32_t mask = evenOdd & 0x3u;
    if (mask == 0x1u || mask == 0x2u) {
      // Authentic 3dfx grTexDownloadMipMap (ditex.c:582-594): info->data
      // always contains the complete mip chain [largeLod..smallLod]; src_base
      // advances past EVERY level even when evenOdd skips uploading it.
      const int32_t start = std::min(info->largeLod, info->smallLod);
      const int32_t end = std::max(info->largeLod, info->smallLod);
      const uint8_t* ptr = static_cast<const uint8_t*>(info->data);
      bool first = true;
      for (int32_t lod = start; lod <= end; ++lod) {
        const uint32_t levelBytes = tm.CalculateMemoryRequired(
            lod, lod, info->aspectRatio, info->format, /*packed=*/true);
        const uint32_t levelBit = ((lod & 1) == 0) ? 0x1u : 0x2u;
        if ((mask & levelBit) != 0u) {
          tm.DownloadMipMap(tmu, startAddress, lod, lod, info->aspectRatio,
                            info->format, ptr, /*replaceExisting=*/first,
                            /*baseLargeLod=*/info->largeLod);
          first = false;
        }
        ptr += levelBytes;
      }
    } else {
      tm.DownloadMipMap(tmu, startAddress, info->largeLod, info->smallLod,
                        info->aspectRatio, info->format, info->data,
                        /*replaceExisting=*/true);
    }
  }
}

FX_ENTRY void FX_CALL
grTexDownloadMipMapLevel(GrChipID_t tmu, FxU32 startAddress, GrLOD_t thisLod,
                         GrLOD_t largeLod, GrAspectRatio_t aspectRatio,
                         GrTextureFormat_t format, FxU32 evenOdd, void* data) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexDownloadMipMapLevel invoked for TMU=" << tmu
                                                        << ", LOD=" << thisLod);
  if (data) {
    const uint32_t mask = evenOdd & 0x3u;
    if (mask != 0u) {
      const uint32_t levelBit = ((thisLod & 1) == 0) ? 0x1u : 0x2u;
      if ((mask & levelBit) == 0u) return;
    }
    GlideWrapper::TextureManager::GetInstance().DownloadMipMap(
        tmu, startAddress, thisLod, thisLod, aspectRatio, format, data,
        /*replaceExisting=*/false, /*baseLargeLod=*/largeLod);
  }
}

FX_ENTRY void FX_CALL grTexDownloadTable(GrChipID_t tmu, GrTexTable_t type,
                                         void* data) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexDownloadTable invoked for TMU=" << tmu << ", Type=" << type);
  if (data) {
    // Authentic 3dfx Glide 2.x (cvg/h3 gtexdl.c: SST_CHIP(hw, 0xE)) broadcasts
    // palette and NCC table downloads to all TMUs regardless of `tmu`. Engines
    // such as Unreal Engine 1 (GlideDrv.dll) rely on a single shared palette
    // across TMU0 and TMU1 and skip re-downloading to TMU0 after uploading via
    // GR_TMU1.
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.DownloadTable(GR_TMU0, type, data);
    tm.DownloadTable(GR_TMU1, type, data);
  }
}

FX_ENTRY void FX_CALL grTexDownloadTablePartial(GrChipID_t tmu,
                                                GrTexTable_t type, void* data,
                                                int start, int end) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexDownloadTablePartial invoked for TMU="
                << tmu << ", Type=" << type << ", range " << start << ".."
                << end);
  if (data) {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.DownloadTablePartial(GR_TMU0, type, data, start, end);
    tm.DownloadTablePartial(GR_TMU1, type, data, start, end);
  }
}

FX_ENTRY void FX_CALL grTexNCCTable(GrChipID_t tmu, GrNCCTable_t table) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexNCCTable invoked for TMU=" << tmu << ", Table=" << table);
  GlideWrapper::TextureManager::GetInstance().SetActiveNccTable(tmu, table);
}

FX_ENTRY void FX_CALL grTexSource(GrChipID_t tmu, FxU32 startAddress,
                                  FxU32 evenOdd, GrTexInfo* info) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexSource invoked for TMU=" << tmu << ", addr=0x" << std::hex
                                           << startAddress << std::dec
                                           << ", evenOdd=" << evenOdd);
  auto& tm = GlideWrapper::TextureManager::GetInstance();
  if (info && tm.RecordTexSource(static_cast<uint32_t>(tmu), startAddress,
                                 info->largeLod, info->smallLod,
                                 static_cast<uint32_t>(info->aspectRatio),
                                 info->format, evenOdd)) {
    if (static_cast<uint32_t>(tmu) < 2u) {
      s_state.boundTex[tmu] = startAddress;
    }
    return;
  }
  EntryCommon::BindTexSource(s_state, tmu, startAddress);
}

FX_ENTRY FxU32 FX_CALL grTexTextureMemRequired(FxU32 evenOdd, GrTexInfo* info) {
  GLIDE_LOG(DEBUG, "Frontend", "grTexTextureMemRequired invoked");
  if (!info) return 0;
  return GlideWrapper::TextureManager::GetInstance().CalculateMemoryRequired(
      info->smallLod, info->largeLod, info->aspectRatio, info->format,
      /*packed=*/false, evenOdd);
}

FX_ENTRY void FX_CALL grTexDetailControl(GrChipID_t tmu, int lod_bias,
                                         FxU8 detail_scale, float detail_max) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexDetailControl invoked for TMU="
                << tmu << ", lod_bias=" << lod_bias
                << ", detail_scale=" << (int)detail_scale
                << ", detail_max=" << detail_max);
  EntryCommon::SetTexDetailControl(s_state, tmu, lod_bias, detail_scale,
                                   detail_max);
}

FX_ENTRY void FX_CALL grTexLodBiasValue(GrChipID_t tmu, float bias) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexLodBiasValue: tmu=" << tmu << ", bias=" << bias);
  EntryCommon::SetTexLodBias(s_state, tmu, bias);
}

FX_ENTRY void FX_CALL grTexCombineFunction(GrChipID_t tmu,
                                           GrTextureCombineFnc_t func) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexCombineFunction: tmu=" << tmu << ", func=" << func);
  switch (func) {
    case GR_TEXTURECOMBINE_ZERO:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_ZERO, FXFALSE,
                   FXFALSE);
      break;
    case GR_TEXTURECOMBINE_DECAL:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE,
                   FXFALSE);
      break;
    case GR_TEXTURECOMBINE_OTHER:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_ADD:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                   GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                   GR_COMBINE_FACTOR_ONE, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_MULTIPLY:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_LOCAL, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_SUBTRACT:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL,
                   GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL,
                   GR_COMBINE_FACTOR_ONE, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_DETAIL:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR,
                   GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_DETAIL_OTHER:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_DETAIL_FACTOR, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_DETAIL_FACTOR, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_TRILINEAR_ODD:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION,
                   GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_TRILINEAR_EVEN:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_LOD_FRACTION, GR_COMBINE_FUNCTION_BLEND,
                   GR_COMBINE_FACTOR_LOD_FRACTION, FXFALSE, FXFALSE);
      break;
    case GR_TEXTURECOMBINE_ONE:
      grTexCombine(tmu, GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_ZERO,
                   GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_ZERO, FXTRUE,
                   FXTRUE);
      break;
    default:
      GLIDE_LOG(WARN, "Frontend",
                "Unsupported grTexCombineFunction enum: " << func);
      break;
  }
}

FX_ENTRY void FX_CALL grTexMultibase(GrChipID_t tmu, FxBool enable) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grTexMultibase")) {
    GLIDE_LOG(WARN, "API",
              "GATED CALL: grTexMultibase is not available under the active "
              "version/device profile.");
    return;
  }
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexMultibase: tmu=" << tmu << ", enable=" << enable);
  GlideWrapper::TextureManager::GetInstance().SetMultibase(
      static_cast<uint32_t>(tmu), enable != 0);
}

FX_ENTRY void FX_CALL grTexMultibaseAddress(GrChipID_t tmu,
                                            GrTexBaseRange_t range,
                                            FxU32 startAddress, FxU32 evenOdd,
                                            GrTexInfo* info) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  (void)evenOdd;
  (void)info;
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grTexMultibaseAddress")) {
    GLIDE_LOG(WARN, "API",
              "GATED CALL: grTexMultibaseAddress is not available under the "
              "active version/device profile.");
    return;
  }
  // Glide 2.x uses 0=256, 1=128, 2=64, 3=32_TO_1 (inverse of Glide 3.x).
  const uint32_t canonicalRange =
      (range <= 3) ? static_cast<uint32_t>(3 - range)
                   : static_cast<uint32_t>(range);
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexMultibaseAddress: tmu=" << tmu << ", range=" << range
                                          << " (canonical=" << canonicalRange
                                          << "), startAddress=0x" << std::hex
                                          << startAddress << std::dec);
  GlideWrapper::TextureManager::GetInstance().SetMultibaseAddress(
      static_cast<uint32_t>(tmu), canonicalRange, startAddress);
}

FX_ENTRY GrMipMapId_t FX_CALL guTexAllocateMemory(
    GrChipID_t tmu, FxU8 odd_even_mask, int width, int height,
    GrTextureFormat_t fmt, GrMipMapMode_t mm_mode, GrLOD_t smallest_lod,
    GrLOD_t largest_lod, GrAspectRatio_t aspect,
    GrTextureClampMode_t s_clamp_mode, GrTextureClampMode_t t_clamp_mode,
    GrTextureFilterMode_t minfilter_mode, GrTextureFilterMode_t magfilter_mode,
    float lod_bias, FxBool trilinear) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "guTexAllocateMemory: tmu=" << tmu << ", dim=" << width << "x"
                                        << height << ", format=" << fmt);

  GrMipMapInfo tex;
  std::memset(&tex, 0, sizeof(GrMipMapInfo));
  tex.valid = FXTRUE;
  tex.width = width;
  tex.height = height;
  tex.aspect_ratio = aspect;
  tex.format = fmt;
  tex.mipmap_mode = mm_mode;
  tex.magfilter_mode = magfilter_mode;
  tex.minfilter_mode = minfilter_mode;
  tex.s_clamp_mode = s_clamp_mode;
  tex.t_clamp_mode = t_clamp_mode;
  int32_t bias_fixed = static_cast<int32_t>(std::round(lod_bias * 4.0f));
  if (bias_fixed < -32) bias_fixed = -32;
  if (bias_fixed > 31) bias_fixed = 31;
  tex.lod_bias = static_cast<FxU32>(bias_fixed & 0x3F);
  tex.lod_min = smallest_lod;
  tex.lod_max = largest_lod;
  tex.tmu = tmu;
  tex.odd_even_mask = odd_even_mask;
  tex.trilinear = trilinear;

  // Calculate VRAM size required and allocate within emulated TMU budget
  const auto& cfg = GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
  const uint32_t tmuMemBytes =
      static_cast<uint32_t>(std::max(1u, cfg.tmuMemoryMb)) * 1024u * 1024u;
  uint32_t bytesRequired =
      grTexCalcMemRequired(smallest_lod, largest_lod, aspect, fmt);
  const uint32_t alignedAddr = (s_guTexNextAddress + 7u) & ~7u;
  if (s_guTextures.size() >= MAX_MIPMAPS_PER_SST ||
      alignedAddr > tmuMemBytes ||
      bytesRequired > (tmuMemBytes - alignedAddr)) {
    GLIDE_LOG(DEBUG, "Frontend",
              "guTexAllocateMemory: TMU" << tmu << " budget exhausted (used="
                                         << alignedAddr << ", need="
                                         << bytesRequired << ", limit="
                                         << tmuMemBytes << ")");
    return GR_NULL_MIPMAP_HANDLE;
  }
  tex.tmu_base_address = alignedAddr;
  s_guTexNextAddress = alignedAddr + bytesRequired;

  s_guTextures.push_back(tex);
  GrMipMapId_t id = static_cast<GrMipMapId_t>(s_guTextures.size() - 1);
  return id;
}

FX_ENTRY void FX_CALL guTexSource(GrMipMapId_t id) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexSource: id=" << id);
  if (id == GR_NULL_MIPMAP_HANDLE) {
    EntryCommon::BindTexSource(s_state, 0, 0xFFFFFFFFu);
    s_currentMipMap[0] = GR_NULL_MIPMAP_HANDLE;
    return;
  }
  if (id >= (GrMipMapId_t)s_guTextures.size() || !s_guTextures[id].valid) {
    return;
  }

  auto& tex = s_guTextures[id];
  GrTexInfo info;
  info.smallLod = tex.lod_min;
  info.largeLod = tex.lod_max;
  info.aspectRatio = tex.aspect_ratio;
  info.format = tex.format;
  info.data = tex.data;

  grTexSource(tex.tmu, tex.tmu_base_address, tex.odd_even_mask, &info);
  grTexClampMode(tex.tmu, tex.s_clamp_mode, tex.t_clamp_mode);
  grTexFilterMode(tex.tmu, tex.minfilter_mode, tex.magfilter_mode);
  grTexMipMapMode(tex.tmu, tex.mipmap_mode, tex.trilinear);

  int32_t raw_bias = static_cast<int32_t>(tex.lod_bias & 0x3F);
  if (raw_bias & 0x20) {
    raw_bias |= ~0x3F;  // Sign-extend from 6 bits to 32 bits
  }
  float bias = static_cast<float>(raw_bias) / 4.0f;
  grTexLodBiasValue(tex.tmu, bias);

  s_currentMipMap[tex.tmu] = id;
}

FX_ENTRY void FX_CALL guTexDownloadMipMap(GrMipMapId_t id, const void* src,
                                          const GuNccTable* table) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexDownloadMipMap: id=" << id);
  if (id == GR_NULL_MIPMAP_HANDLE || id >= (GrMipMapId_t)s_guTextures.size() ||
      !s_guTextures[id].valid) {
    return;
  }

  auto& tex = s_guTextures[id];
  tex.data = const_cast<void*>(src);
  if (table) {
    tex.ncc_table = *table;
  }

  GrTexInfo info;
  info.smallLod = tex.lod_min;
  info.largeLod = tex.lod_max;
  info.aspectRatio = tex.aspect_ratio;
  info.format = tex.format;
  info.data = tex.data;

  grTexDownloadMipMap(tex.tmu, tex.tmu_base_address, tex.odd_even_mask, &info);
}

FX_ENTRY FxBool FX_CALL guTexChangeAttributes(
    GrMipMapId_t id, int width, int height, GrTextureFormat_t fmt,
    GrMipMapMode_t mm_mode, GrLOD_t smallest_lod, GrLOD_t largest_lod,
    GrAspectRatio_t aspect, GrTextureClampMode_t s_clamp_mode,
    GrTextureClampMode_t t_clamp_mode, GrTextureFilterMode_t minfilter_mode,
    GrTextureFilterMode_t magfilter_mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexChangeAttributes: id=" << id);
  if (id == GR_NULL_MIPMAP_HANDLE || id >= (GrMipMapId_t)s_guTextures.size() ||
      !s_guTextures[id].valid) {
    return FXFALSE;
  }

  auto& tex = s_guTextures[id];
  if (width != -1) tex.width = width;
  if (height != -1) tex.height = height;
  if (static_cast<int32_t>(fmt) != -1) tex.format = fmt;
  if (static_cast<int32_t>(mm_mode) != -1) tex.mipmap_mode = mm_mode;
  if (static_cast<int32_t>(smallest_lod) != -1) tex.lod_min = smallest_lod;
  if (static_cast<int32_t>(largest_lod) != -1) tex.lod_max = largest_lod;
  if (static_cast<int32_t>(aspect) != -1) tex.aspect_ratio = aspect;
  if (static_cast<int32_t>(s_clamp_mode) != -1) tex.s_clamp_mode = s_clamp_mode;
  if (static_cast<int32_t>(t_clamp_mode) != -1) tex.t_clamp_mode = t_clamp_mode;
  if (static_cast<int32_t>(minfilter_mode) != -1) tex.minfilter_mode = minfilter_mode;
  if (static_cast<int32_t>(magfilter_mode) != -1) tex.magfilter_mode = magfilter_mode;

  return FXTRUE;
}

FX_ENTRY GrMipMapId_t FX_CALL guTexGetCurrentMipMap(GrChipID_t tmu) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexGetCurrentMipMap: tmu=" << tmu);
  if (tmu < 0 || tmu > 1) return GR_NULL_MIPMAP_HANDLE;
  return s_currentMipMap[tmu];
}

FX_ENTRY GrMipMapInfo* FX_CALL guTexGetMipMapInfo(GrMipMapId_t id) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexGetMipMapInfo: id=" << id);
  if (id == GR_NULL_MIPMAP_HANDLE || id >= (GrMipMapId_t)s_guTextures.size() ||
      !s_guTextures[id].valid) {
    return nullptr;
  }
  return &s_guTextures[id];
}

namespace {
uint32_t GetMipLevelSizeInBytes(GrLOD_t lod, GrAspectRatio_t aspect,
                                GrTextureFormat_t format) {
  uint32_t maxDim = 256 >> lod;
  uint32_t w = maxDim;
  uint32_t h = maxDim;
  switch (aspect) {
    case 0:
      h = std::max(1u, maxDim / 8);
      break;  // 8x1
    case 1:
      h = std::max(1u, maxDim / 4);
      break;  // 4x1
    case 2:
      h = std::max(1u, maxDim / 2);
      break;  // 2x1
    case 3:
      break;  // 1x1
    case 4:
      w = std::max(1u, maxDim / 2);
      break;  // 1x2
    case 5:
      w = std::max(1u, maxDim / 4);
      break;  // 1x4
    case 6:
      w = std::max(1u, maxDim / 8);
      break;  // 1x8
  }
  uint32_t bytesPerTexel = (format >= 0x10) ? 4 : ((format >= 0x8) ? 2 : 1);
  return w * h * bytesPerTexel;
}
}  // namespace

FX_ENTRY void FX_CALL guTexMemReset(void) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexMemReset invoked.");
  s_guTextures.clear();
  s_guTexNextAddress = 0;
  s_currentMipMap[0] = s_currentMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpMipMap[0] = s_mpMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_state.boundTex[0] = s_state.boundTex[1] = 0xFFFFFFFFu;

  // Authentic Glide 2.x guTexMemReset() resets only the utility mipmap
  // allocator and current mipmap bindings. It MUST NOT wipe hardware TMU
  // register state: palette/NCC tables, filter modes (minFilter/magFilter),
  // or clamp modes (clampS/clampT) survive until changed via grTexFilterMode/
  // grTexClampMode/guTexSource. Games such as Extreme Assault probe/configure
  // TMU state via guTexSource(0), call guTexMemReset(), then upload textures
  // with grTexDownloadMipMap() + grTexSource() without re-issuing filter/clamp.
  GlideWrapper::TextureManager::GetInstance().ClearTextures();
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    EntryCommon::BindTexSource(s_state, 0, 0xFFFFFFFFu);
    EntryCommon::BindTexSource(s_state, 1, 0xFFFFFFFFu);
    b->PurgeTextures();
  }
}

FX_ENTRY FxU32 FX_CALL guTexMemQueryAvail(GrChipID_t tmu) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "guTexMemQueryAvail: tmu=" << tmu);

  const auto& config = GlideWrapper::EmulationRegistry::GetInstance().GetConfig();
  if (tmu < 0 || static_cast<uint32_t>(tmu) >= config.tmuCount) {
    return 0;
  }
  const uint32_t totalBytes =
      std::max(1u, config.tmuMemoryMb) * 1024u * 1024u;

  return (s_guTexNextAddress < totalBytes) ? (totalBytes - s_guTexNextAddress)
                                           : 0;
}

FX_ENTRY void FX_CALL guTexDownloadMipMapLevel(GrMipMapId_t id, GrLOD_t lod,
                                               const void** src) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "guTexDownloadMipMapLevel: id=" << id << ", lod=" << lod);
  if (id == GR_NULL_MIPMAP_HANDLE || id >= (GrMipMapId_t)s_guTextures.size() ||
      !s_guTextures[id].valid || !src || !*src) {
    return;
  }

  auto& tex = s_guTextures[id];
  grTexDownloadMipMapLevel(tex.tmu, tex.tmu_base_address, lod, tex.lod_max,
                           tex.aspect_ratio, tex.format, tex.odd_even_mask,
                           const_cast<void*>(*src));

  uint32_t levelSize =
      GetMipLevelSizeInBytes(lod, tex.aspect_ratio, tex.format);
  *src = reinterpret_cast<const uint8_t*>(*src) + levelSize;
}

FX_ENTRY void FX_CALL guTexCombineFunction(GrChipID_t tmu,
                                           GrTextureCombineFnc_t func) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  grTexCombineFunction(tmu, func);
}

FX_ENTRY void FX_CALL grConstantColorValue(GrColor_t value) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grConstantColorValue invoked: " << std::hex << value << std::dec);
  EntryCommon::SetConstantColor(s_state, value);
}

FX_ENTRY void FX_CALL grConstantColorValue4(float a, float r, float g,
                                            float b) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grConstantColorValue4 invoked: a=" << a << ", r=" << r
                                                << ", g=" << g << ", b=" << b);
  uint32_t aInt = static_cast<uint32_t>(a + 0.5f);
  uint32_t rInt = static_cast<uint32_t>(r + 0.5f);
  uint32_t gInt = static_cast<uint32_t>(g + 0.5f);
  uint32_t bInt = static_cast<uint32_t>(b + 0.5f);
  aInt = std::max(0u, std::min(255u, aInt));
  rInt = std::max(0u, std::min(255u, rInt));
  gInt = std::max(0u, std::min(255u, gInt));
  bInt = std::max(0u, std::min(255u, bInt));
  uint32_t packed = (aInt << 24) | (rInt << 16) | (gInt << 8) | bInt;
  grConstantColorValue(packed);
}

FX_ENTRY void FX_CALL grColorMask(FxBool rgb, FxBool a) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grColorMask invoked: rgb=" << rgb << ", a=" << a);
  EntryCommon::SetColorMask(s_state, rgb != 0, a != 0);
}

FX_ENTRY void FX_CALL grDisableAllEffects(void) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grDisableAllEffects invoked");
  EntryCommon::DisableAllEffects(s_state, /*clearCachedFogMode=*/true);
}

FX_ENTRY void FX_CALL grGlideShamelessPlug(const FxBool on) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grGlideShamelessPlug invoked: on=" << on);
  s_shamelessPlugEnabled = (on != 0);
}

FX_ENTRY FxBool FX_CALL grLfbReadRegion(GrBuffer_t srcBuf, FxU32 srcX,
                                        FxU32 srcY, FxU32 srcWidth,
                                        FxU32 srcHeight, FxU32 dstStride,
                                        void* dstData) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLfbReadRegion invoked.");
  EntryCommon::FlushActiveLfbWriteLock(s_state);
  return EntryCommon::LfbReadRegion(srcBuf, srcX, srcY, srcWidth, srcHeight,
                                    dstStride, dstData)
             ? FXTRUE
             : FXFALSE;
}

FX_ENTRY FxBool FX_CALL grLfbWriteRegion(GrBuffer_t dstBuf, FxU32 dstX,
                                         FxU32 dstY, GrLfbSrcFmt_t srcFmt,
                                         FxU32 srcWidth, FxU32 srcHeight,
                                         FxI32 srcStride, void* srcData) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grLfbWriteRegion invoked: " << srcWidth << "x" << srcHeight);
  return EntryCommon::LfbWriteRegion(dstBuf, dstX, dstY, srcFmt, srcWidth,
                                     srcHeight, srcStride, srcData)
             ? FXTRUE
             : FXFALSE;
}

// LFB locking, unlocking, and row-flipping are managed by the unified
// GlideWrapper::LfbManager.

FX_ENTRY void FX_CALL grLfbConstantAlpha(FxU8 alpha) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLfbConstantAlpha: " << (int)alpha);
  s_state.lfbConstantAlpha = alpha;
}

FX_ENTRY void FX_CALL grLfbWriteColorFormat(GrColorFormat_t format) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLfbWriteColorFormat: " << format);
  if (s_state.lfbWriteColorFormat != static_cast<uint32_t>(format)) {
    EntryCommon::FlushActiveLfbWriteLock(s_state);
    s_state.lfbWriteColorFormat = static_cast<uint32_t>(format);
  }
}

FX_ENTRY FxBool FX_CALL grLfbLock(GrLock_t type, GrBuffer_t buffer,
                                  GrLfbWriteMode_t writeMode,
                                  GrOriginLocation_t origin,
                                  FxBool pixelPipeline, GrLfbInfo_t* info) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grLfbLock invoked: type="
                << type << ", buffer=" << buffer << ", mode=" << writeMode
                << ", origin=" << origin
                << ", pixelPipeline=" << pixelPipeline);
  if (!GlideWrapper::LfbManager::IsWriteLockType(type)) {
    EntryCommon::FlushActiveLfbWriteLock(s_state);
  }
  // Authentic 3dfx SST-1 (Voodoo Graphics) and CVG (Voodoo2) hardware exposes
  // a fixed 1024-pixel LFB row stride (2048 B for 16-bit, 4096 B for 32-bit)
  // for all resolutions <= 1024 px wide. Several DOS and Win32 Glide 2.x games
  // (e.g. Extreme Assault) follow the 3dfx Glide 2.x Programming Guide and
  // index locked pointers by hardcoded `y * 1024` rather than reading
  // `info->strideInBytes`; a tight `width * pixelSize` staging allocation
  // would cause out-of-bounds heap overwrites past `info->lfbPtr`.
  return GlideWrapper::LfbManager::GetInstance().Lock(
             type, buffer, writeMode, origin, pixelPipeline != 0, info,
             /*forcedStridePixels=*/1024u,
             EntryCommon::IsLfbPixelPipelineOpaque(s_state))
             ? FXTRUE
             : FXFALSE;
}

FX_ENTRY FxBool FX_CALL grLfbUnlock(GrLock_t type, GrBuffer_t buffer) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grLfbUnlock invoked: type=" << type << ", buffer=" << buffer);
  return EntryCommon::LfbUnlockWithState(s_state, type, buffer) ? FXTRUE
                                                                : FXFALSE;
}

FX_ENTRY FxBool FX_CALL gu3dfGetInfo(const char* filename, Gu3dfInfo* info) {
  GLIDE_LOG(DEBUG, "Frontend",
            "gu3dfGetInfo invoked for: " << (filename ? filename : "unknown"));
  if (!filename || !info) return FXFALSE;

  GlideWrapper::Texture::Shared3dfHeader sharedHeader;
  uint32_t memRequired = 0;
  if (!GlideWrapper::Texture::Parse3dfHeader(filename, sharedHeader,
                                             memRequired)) {
    return FXFALSE;
  }

  info->header.format = static_cast<GrTextureFormat_t>(sharedHeader.format);
  info->header.aspect_ratio = static_cast<GrAspectRatio_t>(
      EntryCommon::Map3dfAspectToGlide2(sharedHeader.aspectW,
                                        sharedHeader.aspectH));
  info->header.small_lod =
      static_cast<GrLOD_t>(EntryCommon::Map3dfLodToGlide2(sharedHeader.smallLod));
  info->header.large_lod =
      static_cast<GrLOD_t>(EntryCommon::Map3dfLodToGlide2(sharedHeader.largeLod));
  info->header.width = sharedHeader.width;
  info->header.height = sharedHeader.height;
  info->mem_required = memRequired;

  return FXTRUE;
}

FX_ENTRY FxBool FX_CALL gu3dfLoad(const char* filename, Gu3dfInfo* info) {
  GLIDE_LOG(DEBUG, "Frontend",
            "gu3dfLoad invoked for: " << (filename ? filename : "unknown"));
  if (!filename || !info) return FXFALSE;

  if (!gu3dfGetInfo(filename, info)) return FXFALSE;

  if (!info->data) {
    GLIDE_LOG(WARN, "Frontend",
              "gu3dfLoad: Destination info->data is NULL! Caller must allocate "
              "memory.");
    return FXFALSE;
  }

  const bool isPalettized = (info->header.format == GR_TEXFMT_P_8 ||
                             info->header.format == GR_TEXFMT_AP_88);
  uint32_t paletteTmp[256] = {};
  const bool ok = EntryCommon::Load3dfPixelsAndPalette(
      filename, info->header.format, isPalettized ? paletteTmp : nullptr,
      info->data);
  if (ok && isPalettized) {
    for (int i = 0; i < 256; ++i) {
      info->table.palette.data[i] = static_cast<FxU32>(paletteTmp[i]);
    }
  }
  return ok ? FXTRUE : FXFALSE;
}

// ==========================================
// Phase 1: Fogging Entry Points & Utilities
// ==========================================

FX_ENTRY float FX_CALL guFogTableIndexToW(int i) {
  return GlideWrapper::MathUtils::FogTableIndexToW(i);
}

FX_ENTRY void FX_CALL guFogGenerateExp(GrFog_t* fogtable, float density) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GlideWrapper::MathUtils::FogGenerateExp(fogtable, density);
}

FX_ENTRY void FX_CALL guFogGenerateExp2(GrFog_t* fogtable, float density) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GlideWrapper::MathUtils::FogGenerateExp2(fogtable, density);
}

FX_ENTRY void FX_CALL guFogGenerateLinear(GrFog_t* fogtable, float nearZ,
                                          float farZ) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GlideWrapper::MathUtils::FogGenerateLinear(fogtable, nearZ, farZ);
}

FX_ENTRY void FX_CALL grFogMode(GrFogMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grFogMode invoked: " << mode);

  uint32_t baseMode = mode & 0x0F;
  uint32_t flags = mode & ~(0x0F);
  uint32_t unifiedBase = 0;

  if (baseMode == 0) {  // GR_FOG_DISABLE
    unifiedBase = 0;
  } else if (baseMode == 1) {  // GR_FOG_WITH_ITERATED_ALPHA
    unifiedBase = 4;           // Unified Iterated Alpha
  } else if (baseMode == 2) {  // GR_FOG_WITH_TABLE
    unifiedBase = 2;           // Unified Table on W/Z
  } else if (baseMode == 3) {  // GR_FOG_WITH_ITERATED_Z
    unifiedBase = 3;           // Unified Iterated Z
  }

  EntryCommon::SetFogMode(s_state, unifiedBase | flags);
}

FX_ENTRY void FX_CALL grFogColorValue(GrColor_t fogcolor) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grFogColorValue invoked: " << std::hex << fogcolor << std::dec);
  EntryCommon::SetFogColor(s_state, fogcolor);
}

FX_ENTRY void FX_CALL grFogTable(const GrFog_t ft[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grFogTable invoked.");
  EntryCommon::SetFogTable(s_state, ft);
}

FX_ENTRY FxU32 FX_CALL guEndianSwapWords(FxU32 value) {
  return ((value & 0xFFFF0000) >> 16) | (value << 16);
}

FX_ENTRY FxU16 FX_CALL guEndianSwapBytes(FxU16 value) {
  return ((value & 0xFF00) >> 8) | (value << 8);
}

FX_ENTRY void FX_CALL guAlphaSource(GrAlphaSource_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "guAlphaSource invoked: " << mode);
  switch (mode) {
    case GR_ALPHASOURCE_CC_ALPHA:
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_ALPHASOURCE_ITERATED_ALPHA:
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_ALPHASOURCE_TEXTURE_ALPHA:
      grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_ALPHASOURCE_TEXTURE_ALPHA_TIMES_ITERATED_ALPHA:
      grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE,
                     FXFALSE);
      break;

    default:
      GLIDE_LOG(WARN, "Frontend",
                "guAlphaSource: unknown alpha source mode: " << mode);
      break;
  }
}

FX_ENTRY void FX_CALL guColorCombineFunction(GrColorCombineFnc_t fnc) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  GLIDE_LOG(DEBUG, "Frontend", "guColorCombineFunction invoked: " << fnc);
  switch (fnc) {
    case GR_COLORCOMBINE_ZERO:
      grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_COLORCOMBINE_CCRGB:
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_COLORCOMBINE_ITRGB_DELTA0:
      // Authentic 3dfx cc_delta0mode latches startR/G/B from grConstantColorValue
      // with zero deltas (dRGB/dX = dRGB/dY = 0) and skips per-vertex RGB.
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_COLORCOMBINE_ITRGB:
      grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
      break;

    case GR_COLORCOMBINE_DECAL_TEXTURE:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_CCRGB:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE,
                     FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_DELTA0:
      // Authentic 3dfx cc_delta0mode: texture * constantColor (0x38c..0x394).
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE,
                     FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE,
                     FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_ADD_ALPHA:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA,
                     GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                     GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_NONE,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA_ADD_ITRGB:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                     GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_ADD_ITRGB:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                     GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_TEXTURE_SUB_ITRGB:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL,
                     GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_CCRGB_BLEND_ITRGB_ON_TEXALPHA:
      grColorCombine(GR_COMBINE_FUNCTION_BLEND, GR_COMBINE_FACTOR_TEXTURE_ALPHA,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED,
                     FXFALSE);
      break;

    case GR_COLORCOMBINE_DIFF_SPEC_A:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                     GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_DIFF_SPEC_B:
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA,
                     GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED,
                     GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      break;

    case GR_COLORCOMBINE_ONE:
      grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXTRUE);
      break;

    default:
      GLIDE_LOG(WARN, "Frontend",
                "guColorCombineFunction: unsupported color combine function: "
                    << fnc);
      break;
  }
}

FX_ENTRY int FX_CALL guEncodeRLE16(void* dst, void* src, FxU32 width,
                                   FxU32 height) {
  return EntryCommon::EncodeRLE16(dst, src, static_cast<uint32_t>(width),
                                  static_cast<uint32_t>(height));
}

static void setlevel(FxU16* data, FxU16 color, int width, int height) {
  int s, t;
  for (t = 0; t < height; t++) {
    for (s = 0; s < width; s++) {
      *data = color;
      data++;
    }
  }
}

FX_ENTRY FxU16* FX_CALL guTexCreateColorMipMap(void) {
  FxU32 memrequired;
  FxU16* data;
  FxU16* start;

  GLIDE_LOG(DEBUG, "Frontend", "guTexCreateColorMipMap invoked.");
  memrequired = 2 * (256 * 256 + 128 * 128 + 64 * 64 + 32 * 32 + 16 * 16 +
                     8 * 8 + 4 * 4 + 2 * 2 + 1 * 1);
  start = data = reinterpret_cast<FxU16*>(std::malloc(memrequired));
  if (!data) return nullptr;

  setlevel(data, 0xF800, 256, 256);               // Red
  setlevel(data += 256 * 256, 0x07e0, 128, 128);  // Green
  setlevel(data += 128 * 128, 0x001F, 64, 64);    // Blue
  setlevel(data += 64 * 64, 0xFFFF, 32, 32);      // White
  setlevel(data += 32 * 32, 0x0000, 16, 16);      // Black
  setlevel(data += 16 * 16, 0xF800, 8, 8);        // Red
  setlevel(data += 8 * 8, 0x07e0, 4, 4);          // Green
  setlevel(data += 4 * 4, 0x001f, 2, 2);          // Blue
  setlevel(data += 2 * 2, 0xFFFF, 1, 1);          // White

  return start;
}

FX_ENTRY void FX_CALL grChromakeyMode(GrChromakeyMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grChromakeyMode invoked: mode=" << mode);
  EntryCommon::SetChromakeyMode(s_state, mode);
}

FX_ENTRY void FX_CALL grChromakeyValue(GrColor_t value) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(
      DEBUG, "Frontend",
      "grChromakeyValue invoked: value=0x" << std::hex << value << std::dec);
  EntryCommon::SetChromakeyValue(s_state, value);
}

FX_ENTRY void FX_CALL grDitherMode(GrDitherMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grDitherMode invoked: mode=" << mode);
  EntryCommon::SetDitherMode(s_state, mode);
}

FX_ENTRY FxU32 FX_CALL grSstScreenWidth(void) {
  EnsureEngineInitialized();
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    return b->GetGuestWidth();
  }
  return 0;
}

FX_ENTRY FxU32 FX_CALL grSstScreenHeight(void) {
  EnsureEngineInitialized();
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    return b->GetGuestHeight();
  }
  return 0;
}

FX_ENTRY FxBool FX_CALL grSstIsBusy(void) {
  EnsureEngineInitialized();
  return FXFALSE;
}

FX_ENTRY FxU32 FX_CALL grSstStatus(void) {
  EnsureEngineInitialized();
  // Authentic 3dfx SST-1/CVG status register layout (idle hardware):
  //   bits  5:0  (0x0000003F) - PCI FIFO freespace (0x3F = empty / idle)
  //   bit   6    (0x00000040) - Vertical retrace (active-low: 0 = in retrace)
  //   bit   7    (0x00000080) - FBI graphics engine busy (0 = idle)
  //   bit   8    (0x00000100) - TMU/TREX busy (0 = idle)
  //   bit   9    (0x00000200) - SST-1/CVG busy (0 = idle)
  //   bits 11:10 (0x00000C00) - Displayed buffer index (0)
  //   bits 27:12 (0x0FFFF000) - Memory FIFO freespace (0xFFFF = empty / idle)
  //   bits 30:28 (0x70000000) - Swap buffers pending (0)
  //   bit  31    (0x80000000) - PCI interrupt generated (0)
  FxU32 status = 0x0FFFF03Fu;
  if (grSstVRetraceOn() == FXFALSE) {
    status |= 0x40u;
  }
  return status;
}

FX_ENTRY FxU32 FX_CALL grSstVideoLine(void) {
  EnsureEngineInitialized();
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  uint32_t height = backend ? backend->GetGuestHeight() : 480;
  if (height == 0) height = 480;

  uint32_t totalLines = height + 30;  // height + 30 VBLANK lines
  auto now = std::chrono::steady_clock::now();
  auto elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(
                       now - s_lastSwapTime)
                       .count();

  const uint64_t frameTimeUs = 16666;  // 1/60 sec
  uint64_t currentFrameTimeUs = elapsedUs % frameTimeUs;

  return static_cast<uint32_t>((currentFrameTimeUs * totalLines) / frameTimeUs);
}

FX_ENTRY FxBool FX_CALL grSstVRetraceOn(void) {
  EnsureEngineInitialized();
  auto* backend = GlideWrapper::BackendManager::GetInstance().GetBackend();
  uint32_t height = backend ? backend->GetGuestHeight() : 480;
  if (height == 0) height = 480;

  return (grSstVideoLine() >= height) ? FXTRUE : FXFALSE;
}

FX_ENTRY int FX_CALL grBufferNumPending(void) {
  EnsureEngineInitialized();
  return 0;
}

FX_ENTRY void FX_CALL grCheckForRoom(FxI32 n) { EnsureEngineInitialized(); }

// Define the local typedef for GrChromaRangeMode_t which is guarded in glide2.h

// Forward declarations of Glide 2.x Extensions & Stubs
FX_ENTRY void FX_CALL grChromakeyRangeExt(GrColor_t minColor,
                                          GrColor_t maxColor,
                                          GrChromaRangeMode_t mode);
FX_ENTRY void FX_CALL grTexChromaModeExt(GrChipID_t tmu, uint32_t mode);
FX_ENTRY void FX_CALL grTexChromaRangeExt(GrChipID_t tmu, GrColor_t minColor,
                                          GrColor_t maxColor, uint32_t mode);
FX_ENTRY void FX_CALL grColorMaskExt(FxBool r, FxBool g, FxBool b, FxBool a);
FX_ENTRY void FX_CALL grStencilFuncExt(FxU32 func, FxU32 ref, FxU32 mask);
FX_ENTRY void FX_CALL grStencilMaskExt(FxU32 mask);
FX_ENTRY void FX_CALL grStencilOpExt(FxU32 fail, FxU32 zfail, FxU32 zpass);
FX_ENTRY void FX_CALL grBufferClearExt(GrColor_t color, GrAlpha_t alpha,
                                       FxU32 depth, FxU32 stencil);
FX_ENTRY void FX_CALL grLfbConstantStencilExt(FxU32 stencil);
FX_ENTRY void FX_CALL grTBufferWriteMaskExt(FxU32 mask);
FX_ENTRY void FX_CALL grAlphaBlendFunctionExt(FxU32 rgb_sf, FxU32 rgb_df,
                                              FxU32 rgb_op, FxU32 alpha_sf,
                                              FxU32 alpha_df, FxU32 alpha_op);
FX_ENTRY void FX_CALL grSplashCb(float x, float y, float w, float h,
                                 FxU32 frame, void (*callback)(int frame));

// Authentic Glide 2.x DLLs/OVLs do not export grGetString or grGetProcAddress
// (both were introduced in Glide 3.x). Extension functions below remain
// directly exported for static/dlsym callers and gated internally by profile.

FX_ENTRY void FX_CALL grChromakeyRangeExt(GrColor_t minColor,
                                          GrColor_t maxColor,
                                          GrChromaRangeMode_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grChromakeyRangeExt")) {
    GLIDE_LOG(WARN, "Frontend",
              "GATED CALL: grChromakeyRangeExt called but gated out under "
              "active version/device profile.");
    return;
  }
  GLIDE_LOG(DEBUG, "Frontend",
            "grChromakeyRangeExt: minColor=0x"
                << std::hex << minColor << ", maxColor=0x" << maxColor
                << ", mode=" << std::dec << mode);
  EntryCommon::SetChromakeyRange(s_state, minColor, maxColor, mode);
}

FX_ENTRY void FX_CALL grTexChromaModeExt(GrChipID_t tmu, uint32_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grTexChromaModeExt")) {
    GLIDE_LOG(WARN, "Frontend",
              "GATED CALL: grTexChromaModeExt called but gated out under "
              "active version/device profile.");
    return;
  }
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexChromaModeExt (Glide 2.x): tmu=" << tmu << ", mode=" << mode);
  EntryCommon::SetTexChromakeyMode(s_state, tmu, mode);
}

FX_ENTRY void FX_CALL grTexChromaRangeExt(GrChipID_t tmu, GrColor_t minColor,
                                          GrColor_t maxColor, uint32_t mode) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grTexChromaRangeExt")) {
    GLIDE_LOG(WARN, "Frontend",
              "GATED CALL: grTexChromaRangeExt called but gated out under "
              "active version/device profile.");
    return;
  }
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexChromaRangeExt (Glide 2.x): tmu="
                << tmu << ", min=0x" << std::hex << minColor
                << ", max=" << maxColor << ", mode=" << std::dec << mode);
  EntryCommon::SetTexChromakeyRange(s_state, tmu, minColor, maxColor, mode);
}

// Extension Implementations (Glide 2.x)
FX_ENTRY void FX_CALL grColorMaskExt(FxBool r, FxBool g, FxBool b, FxBool a) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grColorMaskExt: R=" << (int)r << ", G=" << (int)g
                                 << ", B=" << (int)b << ", A=" << (int)a);
  EntryCommon::SetColorMaskExt(s_state, r != 0, g != 0, b != 0, a != 0);
}

FX_ENTRY void FX_CALL grStencilFuncExt(FxU32 func, FxU32 ref, FxU32 mask) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grStencilFuncExt: func=" << func << ", ref=" << ref
                                      << ", mask=" << mask);
  EntryCommon::SetStencilFunc(s_state, func, static_cast<uint8_t>(ref),
                              static_cast<uint8_t>(mask));
}

FX_ENTRY void FX_CALL grStencilMaskExt(FxU32 mask) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grStencilMaskExt: mask=" << mask);
  EntryCommon::SetStencilMask(s_state, static_cast<uint8_t>(mask));
}

FX_ENTRY void FX_CALL grStencilOpExt(FxU32 fail, FxU32 zfail, FxU32 zpass) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grStencilOpExt: fail=" << fail << ", zfail=" << zfail
                                    << ", zpass=" << zpass);
  EntryCommon::SetStencilOp(s_state, fail, zfail, zpass);
}

FX_ENTRY void FX_CALL grBufferClearExt(GrColor_t color, GrAlpha_t alpha,
                                       FxU32 depth, FxU32 stencil) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grBufferClearExt: color=0x"
                << std::hex << color << std::dec << ", alpha=" << (int)alpha
                << ", depth=" << depth << ", stencil=" << stencil);
  EntryCommon::ClearBufferExt(color, static_cast<uint8_t>(alpha), depth,
                              static_cast<uint8_t>(stencil));
}

FX_ENTRY void FX_CALL grLfbConstantStencilExt(FxU32 stencil) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLfbConstantStencilExt: stencil=" << stencil);
  s_state.lfbConstantStencil = static_cast<uint8_t>(stencil);
}

FX_ENTRY void FX_CALL grTBufferWriteMaskExt(FxU32 mask) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTBufferWriteMaskExt: mask=0x" << std::hex << mask << std::dec);
  if (auto* backend =
          GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    backend->SetTBufferWriteMask(static_cast<uint32_t>(mask));
  }
}

FX_ENTRY void FX_CALL grAlphaBlendFunctionExt(FxU32 rgb_sf, FxU32 rgb_df,
                                              FxU32 rgb_op, FxU32 alpha_sf,
                                              FxU32 alpha_df, FxU32 alpha_op) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grAlphaBlendFunctionExt: rgb=("
                << rgb_sf << "," << rgb_df << ",op=" << rgb_op << ") alpha=("
                << alpha_sf << "," << alpha_df << ",op=" << alpha_op << ")");
  EntryCommon::SetAlphaBlendFunctionExt(s_state, rgb_sf, rgb_df, rgb_op,
                                        alpha_sf, alpha_df, alpha_op);
}

FX_ENTRY void FX_CALL grErrorSetCallback(GrErrorCallbackFnc_t fnc) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grErrorSetCallback invoked");
  s_errorCallback = fnc;
}

FX_ENTRY void FX_CALL grLfbConstantDepth(FxU16 depth) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLfbConstantDepth: " << depth);
  s_state.lfbConstantDepth = depth;
}

FX_ENTRY void FX_CALL grLfbWriteColorSwizzle(FxBool swizzleBytes,
                                             FxBool swapWords) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grLfbWriteColorSwizzle: swizzleBytes="
                << swizzleBytes << ", swapWords=" << swapWords);
  const bool newSwiz = (swizzleBytes != 0);
  const bool newSwap = (swapWords != 0);
  if (s_state.lfbWriteColorSwizzle != newSwiz ||
      s_state.lfbWriteColorSwizzleSwap != newSwap) {
    EntryCommon::FlushActiveLfbWriteLock(s_state);
  }
  s_state.lfbWriteColorSwizzle = newSwiz;
  s_state.lfbWriteColorSwizzleSwap = newSwap;
}

FX_ENTRY void FX_CALL grAlphaControlsITRGBLighting(FxBool enable) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::State);
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grAlphaControlsITRGBLighting")) {
    GLIDE_LOG(WARN, "Frontend",
              "GATED CALL: grAlphaControlsITRGBLighting called but gated out "
              "under active version/device profile.");
    return;
  }
  GLIDE_LOG(DEBUG, "Frontend", "grAlphaControlsITRGBLighting: " << enable);
  s_alphaControlsITRGBLighting = (enable != 0);
}

FX_ENTRY void FX_CALL grGammaCorrectionValue(float value) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grGammaCorrectionValue: " << value);
  s_gammaCorrectionValue = value;
  EntryCommon::SetGammaCorrection(value);
}

FX_ENTRY void FX_CALL grLoadGammaTable(FxU32 nentries, FxU32* red, FxU32* green,
                                       FxU32* blue) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grLoadGammaTable: nentries=" << nentries);
  std::vector<uint32_t> rBuf;
  std::vector<uint32_t> gBuf;
  std::vector<uint32_t> bBuf;
  if (red && nentries > 0) {
    rBuf.assign(red, red + nentries);
  }
  if (green && nentries > 0) {
    gBuf.assign(green, green + nentries);
  }
  if (blue && nentries > 0) {
    bBuf.assign(blue, blue + nentries);
  }
  EntryCommon::LoadGammaTable(
      static_cast<uint32_t>(nentries), rBuf.empty() ? nullptr : rBuf.data(),
      gBuf.empty() ? nullptr : gBuf.data(),
      bBuf.empty() ? nullptr : bBuf.data());
}

FX_ENTRY void FX_CALL guGammaCorrectionRGB(FxFloat red, FxFloat green,
                                           FxFloat blue) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "guGammaCorrectionRGB: red=" << red << ", green=" << green
                                         << ", blue=" << blue);
  EntryCommon::SetGammaCorrectionRGB(red, green, blue);
}

FX_ENTRY FxBool FX_CALL grSstControl(FxU32 code) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend", "grSstControl invoked: code=" << code);
  return FXTRUE;
}

FX_ENTRY void FX_CALL grTexDownloadMipMapLevelPartial(
    GrChipID_t tmu, FxU32 startAddress, GrLOD_t thisLod, GrLOD_t largeLod,
    GrAspectRatio_t aspectRatio, GrTextureFormat_t format, FxU32 evenOdd,
    void* data, int start, int end) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "grTexDownloadMipMapLevelPartial invoked for TMU="
                << tmu << ", addr=0x" << std::hex << startAddress << std::dec
                << ", LOD=" << thisLod << ", rows=" << start << ".." << end);
  if (!data || tmu >= 2) return;
  if (evenOdd != 0) {
    const FxU32 levelMask =
        (thisLod & 1) ? GR_MIPMAPLEVELMASK_ODD : GR_MIPMAPLEVELMASK_EVEN;
    if ((evenOdd & levelMask) == 0) return;
  }
  // Authentic Glide 2.x row bounds [start..end] are inclusive;
  // TextureManager::DownloadMipMapPartial uses half-open [startRow, endRow).
  GlideWrapper::TextureManager::GetInstance().DownloadMipMapPartial(
      tmu, startAddress, thisLod, largeLod, aspectRatio, format, data, start,
      end + 1);
}

FX_ENTRY void FX_CALL guDrawPolygonVertexListWithClip(int nverts,
                                                      const GrVertex vlist[]) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  // Delegate to GPU-native polygon drawer (GPU hardware handles viewport
  // clipping automatically!)
  grDrawPolygonVertexList(nverts, vlist);
}

FX_ENTRY void FX_CALL ConvertAndDownloadRle(
    GrChipID_t tmu, FxU32 startAddress, GrLOD_t thisLod, GrLOD_t largeLod,
    GrAspectRatio_t aspectRatio, GrTextureFormat_t format, FxU32 evenOdd,
    FxU8* bm_data, long bm_h, FxU32 u0, FxU32 v0, FxU32 width, FxU32 height,
    FxU32 dest_width, FxU32 dest_height, FxU16* tlut) {
  EnsureEngineInitialized();
  GLIDE_LOG(DEBUG, "Frontend",
            "ConvertAndDownloadRle: TMU=" << tmu << ", Address=0x" << std::hex
                                          << startAddress);
  if (!bm_data) return;

  // Decompress 16-bit RLE texture pixels in RAM
  std::vector<uint16_t> decompressed(dest_width * dest_height, 0);
  Decompress3dfxRle(dest_width, dest_height, bm_data, decompressed.data());

  // Download the decompressed texture to GPU TMU memory
  grTexDownloadMipMapLevel(tmu, startAddress, thisLod, largeLod, aspectRatio,
                           format, evenOdd, decompressed.data());
}

FX_ENTRY void FX_CALL grShamelessPlug(void) {
  EnsureEngineInitialized();
  EntryCommon::RenderShamelessPlug();
}

FX_ENTRY void FX_CALL grSplash(float x, float y, float w, float h,
                               FxU32 frame) {
  EnsureEngineInitialized();
  EntryCommon::RenderSplash(x, y, w, h, frame, nullptr);
}

FX_ENTRY void FX_CALL grSplashCb(float x, float y, float w, float h,
                                 FxU32 frame, void (*callback)(int frame)) {
  EnsureEngineInitialized();
  if (!GlideWrapper::EmulationRegistry::GetInstance().IsFunctionAvailable(
          "grSplashCb")) {
    GLIDE_LOG(WARN, "API",
              "GATED CALL: grSplashCb is not available under the active "
              "version/device profile.");
    return;
  }
  EntryCommon::RenderSplash(x, y, w, h, frame, callback);
}

/**
 * @brief Standard Glide 2.x hardware pipeline configuration function.
 * Functions as a clean, logged stub.
 */
FX_ENTRY void FX_CALL grSstConfigPipeline(GrChipID_t chip, FxU32 reg,
                                          FxU32 value) {
  GLIDE_LOG(INFO, "Frontend",
            "grSstConfigPipeline called. chip=" << chip << ", reg=" << reg
                                                << ", value=" << value);
}

FX_ENTRY void FX_CALL grSstVidMode(FxU32 whichSst, void* vidTimings) {
  GLIDE_LOG(DEBUG, "Frontend",
            "grSstVidMode (Glide 2.x) stub: whichSst=" << whichSst);
}

#ifndef GLIDE_NG_FRONTEND_211
FX_ENTRY void FX_CALL guFbReadRegion(const int src_x, const int src_y,
                                     const int w, const int h, const void* dst,
                                     const int strideInBytes) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  if (w <= 0 || h <= 0 || !dst || src_x < 0 || src_y < 0 || strideInBytes <= 0) {
    return;
  }
  grLfbReadRegion(GR_BUFFER_BACKBUFFER, static_cast<FxU32>(src_x),
                  static_cast<FxU32>(src_y), static_cast<FxU32>(w),
                  static_cast<FxU32>(h), static_cast<FxU32>(strideInBytes),
                  const_cast<void*>(dst));
}

FX_ENTRY void FX_CALL guFbWriteRegion(const int dst_x, const int dst_y,
                                      const int w, const int h, const void* src,
                                      const int strideInBytes) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Lfb);
  EnsureEngineInitialized();
  if (w <= 0 || h <= 0 || !src || dst_x < 0 || dst_y < 0) {
    return;
  }
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER, static_cast<FxU32>(dst_x),
                   static_cast<FxU32>(dst_y), GR_LFB_SRC_FMT_565,
                   static_cast<FxU32>(w), static_cast<FxU32>(h),
                   static_cast<FxI32>(strideInBytes), const_cast<void*>(src));
}
#endif

FX_ENTRY void FX_CALL guMPInit(void) {
  EnsureEngineInitialized();
  s_mpMipMap[0] = GR_NULL_MIPMAP_HANDLE;
  s_mpMipMap[1] = GR_NULL_MIPMAP_HANDLE;
  s_mpTexCombineFnc = GR_MPTEXTURECOMBINE_ADD;
}

FX_ENTRY void FX_CALL guMPTexCombineFunction(GrMPTextureCombineFnc_t tc_fnc) {
  EnsureEngineInitialized();
  s_mpTexCombineFnc = tc_fnc;
}

FX_ENTRY void FX_CALL guMPTexSource(GrChipID_t virtual_tmu,
                                    GrMipMapId_t mmid) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Tex);
  EnsureEngineInitialized();
  if (virtual_tmu >= 0 && virtual_tmu < GLIDE_NUM_VIRTUAL_TMU) {
    s_mpMipMap[virtual_tmu] = mmid;
  }
}

FX_ENTRY void FX_CALL guMPDrawTriangle(const GrVertex* a, const GrVertex* b,
                                       const GrVertex* c) {
  GLIDE_CPU_SCOPE(GlideWrapper::CpuBucket::Draw);
  EnsureEngineInitialized();
  if (!a || !b || !c) return;
  if (s_mpTexCombineFnc == GR_MPTEXTURECOMBINE_SUBTRACT) {
    if (s_errorCallback) {
      s_errorCallback(
          "guMPDrawTriangle: GR_MPTEXTURECOMBINE_SUBTRACT not supported",
          FXFALSE);
    }
    return;
  }

  // Save state modified across the 2-pass SST-1 multipass emulation.
  const uint32_t savedRgbSrc = s_state.rgbSrcBlend;
  const uint32_t savedRgbDst = s_state.rgbDstBlend;
  const uint32_t savedAlphaSrc = s_state.alphaSrcBlend;
  const uint32_t savedAlphaDst = s_state.alphaDstBlend;
  const uint32_t savedDepthCompare = s_state.depthCompare;
  const bool savedDepthMask = s_state.depthMask;
  const uint32_t savedFogMode = s_state.fogMode;
  const uint32_t savedColorFunc = s_state.colorFunc;
  const uint32_t savedColorFactor = s_state.colorFactor;
  const uint32_t savedColorLocal = s_state.colorLocal;
  const uint32_t savedColorOther = s_state.colorOther;
  const bool savedColorInvert = s_state.colorInvert;
  const uint32_t savedTexRgbFunc0 = s_state.texRgbFunc[0];
  const uint32_t savedTexRgbFactor0 = s_state.texRgbFactor[0];
  const uint32_t savedTexAlphaFunc0 = s_state.texAlphaFunc[0];
  const uint32_t savedTexAlphaFactor0 = s_state.texAlphaFactor[0];
  const bool savedTexRgbInv0 = s_state.texRgbInvert[0];
  const bool savedTexAlphaInv0 = s_state.texAlphaInvert[0];
  const uint32_t savedBoundTex0 = s_state.boundTex[0];
  const GrMipMapId_t savedMm0 = s_currentMipMap[0];

  auto configurePassTexCombine = [&](int pass) {
    switch (s_mpTexCombineFnc) {
      case GR_MPTEXTURECOMBINE_DETAIL0:
        grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_DETAIL_FACTOR
                                 : GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR,
                     GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_DETAIL_FACTOR
                                 : GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR,
                     FXFALSE, FXFALSE);
        break;
      case GR_MPTEXTURECOMBINE_DETAIL1:
        grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR
                                 : GR_COMBINE_FACTOR_DETAIL_FACTOR,
                     GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_ONE_MINUS_DETAIL_FACTOR
                                 : GR_COMBINE_FACTOR_DETAIL_FACTOR,
                     FXFALSE, FXFALSE);
        break;
      case GR_MPTEXTURECOMBINE_TRILINEAR0:
        grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_LOD_FRACTION
                                 : GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION,
                     GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_LOD_FRACTION
                                 : GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION,
                     FXFALSE, FXFALSE);
        break;
      case GR_MPTEXTURECOMBINE_TRILINEAR1:
        grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION
                                 : GR_COMBINE_FACTOR_LOD_FRACTION,
                     GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                     (pass == 0) ? GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION
                                 : GR_COMBINE_FACTOR_LOD_FRACTION,
                     FXFALSE, FXFALSE);
        break;
      case GR_MPTEXTURECOMBINE_ADD:
      case GR_MPTEXTURECOMBINE_MULTIPLY:
      default:
        grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL,
                     GR_COMBINE_FACTOR_NONE, GR_COMBINE_FUNCTION_LOCAL,
                     GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
        break;
    }
  };

  auto bindVirtualTexOnTmu0 = [&](GrMipMapId_t mmid) {
    if (mmid == GR_NULL_MIPMAP_HANDLE ||
        mmid >= static_cast<GrMipMapId_t>(s_guTextures.size()) ||
        !s_guTextures[mmid].valid) {
      EntryCommon::BindTexSource(s_state, GR_TMU0, 0xFFFFFFFFu);
      return;
    }
    const auto& tex = s_guTextures[mmid];
    EntryCommon::BindTexSource(s_state, GR_TMU0, tex.tmu_base_address);
    grTexClampMode(GR_TMU0, tex.s_clamp_mode, tex.t_clamp_mode);
    grTexFilterMode(GR_TMU0, tex.minfilter_mode, tex.magfilter_mode);
    grTexMipMapMode(GR_TMU0, tex.mipmap_mode, tex.trilinear);
    int32_t raw_bias = static_cast<int32_t>(tex.lod_bias & 0x3F);
    if (raw_bias & 0x20) raw_bias |= ~0x3F;
    grTexLodBiasValue(GR_TMU0, static_cast<float>(raw_bias) / 4.0f);
  };

  // Pass 1: virtual TMU 0
  bindVirtualTexOnTmu0(s_mpMipMap[0]);
  configurePassTexCombine(0);
  grDrawTriangle(a, b, c);

  // Pass 2: virtual TMU 1 blended onto Pass 1 output
  if (s_mpMipMap[1] != GR_NULL_MIPMAP_HANDLE) {
    bindVirtualTexOnTmu0(s_mpMipMap[1]);
    configurePassTexCombine(1);

    if (s_state.depthMode != 0) {
      grDepthBufferFunction(GR_CMP_EQUAL);
      grDepthMask(FXFALSE);
    }

    if (s_mpTexCombineFnc == GR_MPTEXTURECOMBINE_MULTIPLY) {
      grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ZERO, GR_BLEND_ONE,
                           GR_BLEND_ZERO);
      grFogMode(GR_FOG_DISABLE);
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                     GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    } else {
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE,
                           GR_BLEND_ONE);
    }

    if ((s_stwHintMask & GR_STWHINT_ST_DIFF_TMU1) != 0) {
      GrVertex a2 = *a;
      GrVertex b2 = *b;
      GrVertex c2 = *c;
      a2.tmuvtx[0] = a->tmuvtx[1];
      b2.tmuvtx[0] = b->tmuvtx[1];
      c2.tmuvtx[0] = c->tmuvtx[1];
      grDrawTriangle(&a2, &b2, &c2);
    } else {
      grDrawTriangle(a, b, c);
    }
  }

  // Restore all touched pipeline state.
  grAlphaBlendFunction(savedRgbSrc, savedRgbDst, savedAlphaSrc, savedAlphaDst);
  if (s_state.depthMode != 0) {
    grDepthBufferFunction(savedDepthCompare);
    grDepthMask(savedDepthMask ? FXTRUE : FXFALSE);
  }
  if (s_state.fogMode != savedFogMode) {
    grFogMode(savedFogMode);
  }
  grColorCombine(savedColorFunc, savedColorFactor, savedColorLocal,
                 savedColorOther, savedColorInvert ? FXTRUE : FXFALSE);
  grTexCombine(GR_TMU0, savedTexRgbFunc0, savedTexRgbFactor0,
               savedTexAlphaFunc0, savedTexAlphaFactor0,
               savedTexRgbInv0 ? FXTRUE : FXFALSE,
               savedTexAlphaInv0 ? FXTRUE : FXFALSE);
  if (savedMm0 != GR_NULL_MIPMAP_HANDLE) {
    guTexSource(savedMm0);
  } else {
    EntryCommon::BindTexSource(s_state, GR_TMU0, savedBoundTex0);
  }
}

FX_ENTRY void FX_CALL guMovieSetName(const char* name) {
  EnsureEngineInitialized();
  s_movieName = name ? name : "";
  GLIDE_LOG(DEBUG, "Frontend", "guMovieSetName: '" << s_movieName << "'");
}

FX_ENTRY void FX_CALL guMovieStart(void) {
  EnsureEngineInitialized();
  s_movieRecording = true;
  GLIDE_LOG(DEBUG, "Frontend", "guMovieStart: '" << s_movieName << "'");
}

FX_ENTRY void FX_CALL guMovieStop(void) {
  EnsureEngineInitialized();
  s_movieRecording = false;
  GLIDE_LOG(DEBUG, "Frontend", "guMovieStop");
}

/**
 * @brief DOSBox-specific configuration extension.
 * Performs a handshake verification by setting the signature pointer to 'SDL2'.
 */
FX_ENTRY void FX_CALL setConfig(FxU32 flags, void* magic) {
  EntryCommon::HandleDosboxSetConfig("Glide 2.x", flags, magic);
}

/**
 * @brief DOSBox-specific resolution configuration extension.
 */
FX_ENTRY void FX_CALL setConfigRes(int res, void (*swap12)()) {
  EntryCommon::HandleDosboxSetConfigRes("Glide 2.x", res, swap12);
}

#if defined(_WIN32)
BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD fdwReason,
                    LPVOID /*lpvReserved*/) {
  if (fdwReason == DLL_PROCESS_DETACH) {
    GlideWrapper::MarkWin32DllProcessDetaching();
  }
  return TRUE;
}
#endif

}  // extern "C"
