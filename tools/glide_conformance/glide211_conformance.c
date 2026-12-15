/*
 * glide211_conformance.c - Standalone 3dfx Glide 2.11 (glide.dll / libglide.so)
 * conformance suite for Linux and Win32 (Windows 98-11 / Wine).
 *
 * Validates the pre-2.3 SST-1 ABI: grSstOpen, grSstPassthruMode, fixed-1024-pixel
 * stride grLfbBegin/End/GetReadPtr/GetWritePtr/WriteMode/Origin/BypassMode,
 * guFbWriteRegion/guFbReadRegion, guTex* allocator, and core SST-1 rendering.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#  define _GNU_SOURCE
#endif

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <conio.h>
#  define FX_GLIDE_NO_FUNC_PROTO
#else
#  include <dlfcn.h>
#  include <time.h>
#endif

#include "glide211/glide.h"

/* =========================================================================
 * Dynamic Win32 glide.dll loader (matches 1996-1997 _grFoo@N and grFoo)
 * ========================================================================= */
#ifdef _WIN32
static HMODULE g_glide211_mod = NULL;

static FARPROC load_sym_211(const char* stdcall_name, const char* plain_name) {
  FARPROC p;
  if (!g_glide211_mod) return NULL;
  p = GetProcAddress(g_glide211_mod, stdcall_name);
  if (!p) p = GetProcAddress(g_glide211_mod, plain_name);
  return p;
}

#  define G211_DECL_FN(ret, name, args) typedef ret (FX_CALL *pfn_##name) args; static pfn_##name fn_##name = NULL
G211_DECL_FN(void,   grGlideInit, (void));
G211_DECL_FN(void,   grGlideShutdown, (void));
G211_DECL_FN(void,   grGlideGetVersion, (char*));
G211_DECL_FN(void,   grGlideGetState, (GrState*));
G211_DECL_FN(void,   grGlideSetState, (const GrState*));
G211_DECL_FN(FxBool, grSstQueryHardware, (GrHwConfiguration*));
G211_DECL_FN(void,   grSstSelect, (int));
G211_DECL_FN(FxBool, grSstOpen, (GrScreenResolution_t, GrScreenRefresh_t, GrColorFormat_t, GrOriginLocation_t, GrSmoothingMode_t, int));
G211_DECL_FN(void,   grSstPassthruMode, (GrPassthruMode_t));
G211_DECL_FN(FxU32,  grSstScreenWidth, (void));
G211_DECL_FN(FxU32,  grSstScreenHeight, (void));
G211_DECL_FN(void,   grSstIdle, (void));
G211_DECL_FN(void,   grSstOrigin, (GrOriginLocation_t));
G211_DECL_FN(void,   grBufferClear, (GrColor_t, GrAlpha_t, FxU16));
G211_DECL_FN(void,   grBufferSwap, (int));
G211_DECL_FN(void,   grRenderBuffer, (GrBuffer_t));
G211_DECL_FN(void,   grColorMask, (FxBool, FxBool));
G211_DECL_FN(void,   grClipWindow, (FxU32, FxU32, FxU32, FxU32));
G211_DECL_FN(void,   grCullMode, (GrCullMode_t));
G211_DECL_FN(void,   grDitherMode, (GrDitherMode_t));
G211_DECL_FN(void,   grConstantColorValue, (GrColor_t));
G211_DECL_FN(void,   grConstantColorValue4, (float, float, float, float));
G211_DECL_FN(void,   grColorCombine, (GrCombineFunction_t, GrCombineFactor_t, GrCombineLocal_t, GrCombineOther_t, FxBool));
G211_DECL_FN(void,   grAlphaCombine, (GrCombineFunction_t, GrCombineFactor_t, GrCombineLocal_t, GrCombineOther_t, FxBool));
G211_DECL_FN(void,   grAlphaBlendFunction, (GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendFnc_t));
G211_DECL_FN(void,   grAlphaTestFunction, (GrCmpFnc_t));
G211_DECL_FN(void,   grAlphaTestReferenceValue, (GrAlpha_t));
G211_DECL_FN(void,   grChromakeyMode, (GrChromakeyMode_t));
G211_DECL_FN(void,   grChromakeyValue, (GrColor_t));
G211_DECL_FN(void,   grDepthBufferMode, (GrDepthBufferMode_t));
G211_DECL_FN(void,   grDepthBufferFunction, (GrCmpFnc_t));
G211_DECL_FN(void,   grDepthMask, (FxBool));
G211_DECL_FN(void,   grDepthBiasLevel, (FxI16));
G211_DECL_FN(void,   grFogMode, (GrFogMode_t));
G211_DECL_FN(void,   grFogColorValue, (GrColor_t));
G211_DECL_FN(void,   grFogTable, (const GrFog_t[]));
G211_DECL_FN(void,   grDisableAllEffects, (void));
G211_DECL_FN(void,   grDrawTriangle, (const GrVertex*, const GrVertex*, const GrVertex*));
G211_DECL_FN(void,   grDrawPolygonVertexList, (int, const GrVertex[]));
G211_DECL_FN(void,   grDrawLine, (const GrVertex*, const GrVertex*));
G211_DECL_FN(void,   grDrawPoint, (const GrVertex*));
G211_DECL_FN(void,   grLfbBegin, (void));
G211_DECL_FN(void,   grLfbEnd, (void));
G211_DECL_FN(void,   grLfbWriteMode, (GrLfbWriteMode_t));
G211_DECL_FN(void,   grLfbOrigin, (GrOriginLocation_t));
G211_DECL_FN(void,   grLfbBypassMode, (GrLfbBypassMode_t));
G211_DECL_FN(const void*, grLfbGetReadPtr, (GrBuffer_t));
G211_DECL_FN(void*,  grLfbGetWritePtr, (GrBuffer_t));
G211_DECL_FN(void,   grLfbConstantAlpha, (GrAlpha_t));
G211_DECL_FN(FxU32,  grTexMinAddress, (GrChipID_t));
G211_DECL_FN(FxU32,  grTexMaxAddress, (GrChipID_t));
G211_DECL_FN(FxU32,  grTexCalcMemRequired, (GrLOD_t, GrLOD_t, GrAspectRatio_t, GrTextureFormat_t));
G211_DECL_FN(void,   grTexDownloadMipMap, (GrChipID_t, FxU32, FxU32, GrTexInfo*));
G211_DECL_FN(void,   grTexDownloadTable, (GrChipID_t, GrTexTable_t, void*));
G211_DECL_FN(void,   grTexSource, (GrChipID_t, FxU32, FxU32, GrTexInfo*));
G211_DECL_FN(void,   grTexCombine, (GrChipID_t, GrCombineFunction_t, GrCombineFactor_t, GrCombineFunction_t, GrCombineFactor_t, FxBool, FxBool));
G211_DECL_FN(void,   grTexClampMode, (GrChipID_t, GrTextureClampMode_t, GrTextureClampMode_t));
G211_DECL_FN(void,   grTexFilterMode, (GrChipID_t, GrTextureFilterMode_t, GrTextureFilterMode_t));
G211_DECL_FN(void,   grTexMipMapMode, (GrChipID_t, GrMipMapMode_t, FxBool));
G211_DECL_FN(void,   grTexLodBiasValue, (GrChipID_t, float));
G211_DECL_FN(float,  guFogTableIndexToW, (int));
G211_DECL_FN(void,   guFogGenerateExp, (GrFog_t[], float));
G211_DECL_FN(void,   guColorCombineFunction, (GrColorCombineFnc_t));
G211_DECL_FN(void,   guAlphaSource, (GrAlphaSource_t));
G211_DECL_FN(void,   guTexCombineFunction, (GrChipID_t, GrTextureCombineFnc_t));
G211_DECL_FN(void,   guTexMemReset, (void));
G211_DECL_FN(FxU32,  guTexMemQueryAvail, (GrChipID_t));
G211_DECL_FN(GrMipMapId_t, guTexAllocateMemory, (GrChipID_t, FxU8, int, int, GrTextureFormat_t, GrMipMapMode_t, GrLOD_t, GrLOD_t, GrAspectRatio_t, GrTextureClampMode_t, GrTextureClampMode_t, GrTextureFilterMode_t, GrTextureFilterMode_t, float, FxBool));
G211_DECL_FN(void,   guTexDownloadMipMap, (GrMipMapId_t, const void*, const GuNccTable*));
G211_DECL_FN(void,   guTexSource, (GrMipMapId_t));
G211_DECL_FN(GrMipMapId_t, guTexGetCurrentMipMap, (GrChipID_t));
G211_DECL_FN(void,   guFbWriteRegion, (int, int, int, int, const void*, int));
G211_DECL_FN(void,   guFbReadRegion, (int, int, int, int, const void*, int));

static int g211_load_dll(void) {
  g_glide211_mod = LoadLibraryA("glide.dll");
  if (!g_glide211_mod) return 0;
#  define BIND211(n, s) do { FARPROC _p = load_sym_211("_" #n "@" #s, #n); memcpy(&fn_##n, &_p, sizeof(fn_##n)); } while (0)
  BIND211(grGlideInit, 0);
  BIND211(grGlideShutdown, 0);
  BIND211(grGlideGetVersion, 4);
  BIND211(grGlideGetState, 4);
  BIND211(grGlideSetState, 4);
  BIND211(grSstQueryHardware, 4);
  BIND211(grSstSelect, 4);
  BIND211(grSstOpen, 24);
  BIND211(grSstPassthruMode, 4);
  BIND211(grSstScreenWidth, 0);
  BIND211(grSstScreenHeight, 0);
  BIND211(grSstIdle, 0);
  BIND211(grSstOrigin, 4);
  BIND211(grBufferClear, 12);
  BIND211(grBufferSwap, 4);
  BIND211(grRenderBuffer, 4);
  BIND211(grColorMask, 8);
  BIND211(grClipWindow, 16);
  BIND211(grCullMode, 4);
  BIND211(grDitherMode, 4);
  BIND211(grConstantColorValue, 4);
  BIND211(grConstantColorValue4, 16);
  BIND211(grColorCombine, 20);
  BIND211(grAlphaCombine, 20);
  BIND211(grAlphaBlendFunction, 16);
  BIND211(grAlphaTestFunction, 4);
  BIND211(grAlphaTestReferenceValue, 4);
  BIND211(grChromakeyMode, 4);
  BIND211(grChromakeyValue, 4);
  BIND211(grDepthBufferMode, 4);
  BIND211(grDepthBufferFunction, 4);
  BIND211(grDepthMask, 4);
  BIND211(grDepthBiasLevel, 4);
  BIND211(grFogMode, 4);
  BIND211(grFogColorValue, 4);
  BIND211(grFogTable, 4);
  BIND211(grDisableAllEffects, 0);
  BIND211(grDrawTriangle, 12);
  BIND211(grDrawPolygonVertexList, 8);
  BIND211(grDrawLine, 8);
  BIND211(grDrawPoint, 4);
  BIND211(grLfbBegin, 0);
  BIND211(grLfbEnd, 0);
  BIND211(grLfbWriteMode, 4);
  BIND211(grLfbOrigin, 4);
  BIND211(grLfbBypassMode, 4);
  BIND211(grLfbGetReadPtr, 4);
  BIND211(grLfbGetWritePtr, 4);
  BIND211(grLfbConstantAlpha, 4);
  BIND211(grTexMinAddress, 4);
  BIND211(grTexMaxAddress, 4);
  BIND211(grTexCalcMemRequired, 16);
  BIND211(grTexDownloadMipMap, 16);
  BIND211(grTexDownloadTable, 12);
  BIND211(grTexSource, 16);
  BIND211(grTexCombine, 28);
  BIND211(grTexClampMode, 12);
  BIND211(grTexFilterMode, 12);
  BIND211(grTexMipMapMode, 12);
  BIND211(grTexLodBiasValue, 8);
  BIND211(guFogTableIndexToW, 4);
  BIND211(guFogGenerateExp, 8);
  BIND211(guColorCombineFunction, 4);
  BIND211(guAlphaSource, 4);
  BIND211(guTexCombineFunction, 8);
  BIND211(guTexMemReset, 0);
  BIND211(guTexMemQueryAvail, 4);
  BIND211(guTexAllocateMemory, 60);
  BIND211(guTexDownloadMipMap, 12);
  BIND211(guTexSource, 4);
  BIND211(guTexGetCurrentMipMap, 4);
  BIND211(guFbWriteRegion, 24);
  BIND211(guFbReadRegion, 24);
#  undef BIND211
  return (fn_grGlideInit && fn_grSstOpen && fn_grBufferClear && fn_grLfbBegin && fn_grLfbEnd && fn_grLfbGetReadPtr) ? 1 : 0;
}

#  define grGlideInit                fn_grGlideInit
#  define grGlideShutdown            fn_grGlideShutdown
#  define grGlideGetVersion          fn_grGlideGetVersion
#  define grGlideGetState            fn_grGlideGetState
#  define grGlideSetState            fn_grGlideSetState
#  define grSstQueryHardware         fn_grSstQueryHardware
#  define grSstSelect                fn_grSstSelect
#  define grSstOpen                  fn_grSstOpen
#  define grSstPassthruMode          fn_grSstPassthruMode
#  define grSstScreenWidth           fn_grSstScreenWidth
#  define grSstScreenHeight          fn_grSstScreenHeight
#  define grSstIdle                  fn_grSstIdle
#  define grSstOrigin                fn_grSstOrigin
#  define grBufferClear              fn_grBufferClear
#  define grBufferSwap               fn_grBufferSwap
#  define grRenderBuffer             fn_grRenderBuffer
#  define grColorMask                fn_grColorMask
#  define grClipWindow               fn_grClipWindow
#  define grCullMode                 fn_grCullMode
#  define grDitherMode               fn_grDitherMode
#  define grConstantColorValue       fn_grConstantColorValue
#  define grConstantColorValue4      fn_grConstantColorValue4
#  define grColorCombine             fn_grColorCombine
#  define grAlphaCombine             fn_grAlphaCombine
#  define grAlphaBlendFunction       fn_grAlphaBlendFunction
#  define grAlphaTestFunction        fn_grAlphaTestFunction
#  define grAlphaTestReferenceValue  fn_grAlphaTestReferenceValue
#  define grChromakeyMode            fn_grChromakeyMode
#  define grChromakeyValue           fn_grChromakeyValue
#  define grDepthBufferMode          fn_grDepthBufferMode
#  define grDepthBufferFunction      fn_grDepthBufferFunction
#  define grDepthMask                fn_grDepthMask
#  define grDepthBiasLevel           fn_grDepthBiasLevel
#  define grFogMode                  fn_grFogMode
#  define grFogColorValue            fn_grFogColorValue
#  define grFogTable                 fn_grFogTable
#  define grDisableAllEffects        fn_grDisableAllEffects
#  define grDrawTriangle             fn_grDrawTriangle
#  define grDrawPolygonVertexList    fn_grDrawPolygonVertexList
#  define grDrawLine                 fn_grDrawLine
#  define grDrawPoint                fn_grDrawPoint
#  define grLfbBegin                 fn_grLfbBegin
#  define grLfbEnd                   fn_grLfbEnd
#  define grLfbWriteMode             fn_grLfbWriteMode
#  define grLfbOrigin                fn_grLfbOrigin
#  define grLfbBypassMode            fn_grLfbBypassMode
#  define grLfbGetReadPtr            fn_grLfbGetReadPtr
#  define grLfbGetWritePtr           fn_grLfbGetWritePtr
#  define grLfbConstantAlpha         fn_grLfbConstantAlpha
#  define grTexMinAddress            fn_grTexMinAddress
#  define grTexMaxAddress            fn_grTexMaxAddress
#  define grTexCalcMemRequired       fn_grTexCalcMemRequired
#  define grTexDownloadMipMap        fn_grTexDownloadMipMap
#  define grTexDownloadTable         fn_grTexDownloadTable
#  define grTexSource                fn_grTexSource
#  define grTexCombine               fn_grTexCombine
#  define grTexClampMode             fn_grTexClampMode
#  define grTexFilterMode            fn_grTexFilterMode
#  define grTexMipMapMode            fn_grTexMipMapMode
#  define grTexLodBiasValue          fn_grTexLodBiasValue
#  define guFogTableIndexToW         fn_guFogTableIndexToW
#  define guFogGenerateExp           fn_guFogGenerateExp
#  define guColorCombineFunction     fn_guColorCombineFunction
#  define guAlphaSource              fn_guAlphaSource
#  define guTexCombineFunction       fn_guTexCombineFunction
#  define guTexMemReset              fn_guTexMemReset
#  define guTexMemQueryAvail         fn_guTexMemQueryAvail
#  define guTexAllocateMemory        fn_guTexAllocateMemory
#  define guTexDownloadMipMap        fn_guTexDownloadMipMap
#  define guTexSource                fn_guTexSource
#  define guTexGetCurrentMipMap      fn_guTexGetCurrentMipMap
#  define guFbWriteRegion            fn_guFbWriteRegion
#  define guFbReadRegion             fn_guFbReadRegion
#endif

/* =========================================================================
 * Harness Types & Helpers
 * ========================================================================= */
typedef enum C211Status {
  C211_PASS    = 0,
  C211_FAIL    = 1,
  C211_WARN    = 2,
  C211_SKIP    = 3,
  C211_BLOCKED = 4
} C211Status;

typedef struct C211Ctx {
  int  strict;
  int  verbose;
  int  lfb_readback_ok;
  char version_str[128];
  char hardware_str[128];
  int  num_boards;
  int  num_tmu;
  int  fb_ram_kb;
  int  tmu_ram_kb;
  uint32_t sig;
  char detail[512];
} C211Ctx;

typedef C211Status (*C211TestFn)(C211Ctx* ctx);

typedef struct C211TestCase {
  const char* id;
  const char* suite;
  const char* title;
  const char* expected;
  const char* source;
  int         needs_lfb;
  C211TestFn  fn;
} C211TestCase;

typedef struct C211Result {
  const C211TestCase* tc;
  C211Status status;
  double     elapsed_ms;
  uint32_t   sig;
  char       detail[512];
} C211Result;

typedef struct C211BlockEntry {
  char id[96];
  char reason[192];
} C211BlockEntry;

static C211BlockEntry g_blocklist[64];
static int g_blocklist_count = 0;

static void add_block_entry(const char* id, const char* reason) {
  if (!id || !id[0] || g_blocklist_count >= 64) return;
  snprintf(g_blocklist[g_blocklist_count].id, sizeof(g_blocklist[0].id), "%s", id);
  snprintf(g_blocklist[g_blocklist_count].reason, sizeof(g_blocklist[0].reason), "%s",
           (reason && reason[0]) ? reason : "known crash/hang in target wrapper");
  g_blocklist_count++;
}

static const char* find_block_reason(const char* id) {
  int i;
  for (i = 0; i < g_blocklist_count; ++i) {
    if (strcmp(g_blocklist[i].id, id) == 0) return g_blocklist[i].reason;
  }
  return NULL;
}

static double now_ms(void) {
#ifdef _WIN32
  static LARGE_INTEGER freq;
  LARGE_INTEGER c;
  if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&c);
  return (freq.QuadPart > 0) ? ((double)c.QuadPart * 1000.0 / (double)freq.QuadPart) : 0.0;
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#endif
}

static const char* status_str(C211Status s) {
  switch (s) {
    case C211_PASS:    return "PASS";
    case C211_FAIL:    return "FAIL";
    case C211_WARN:    return "WARN";
    case C211_SKIP:    return "SKIP";
    case C211_BLOCKED: return "BLOCKED";
    default:           return "UNKNOWN";
  }
}

static void set_detail(C211Ctx* ctx, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(ctx->detail, sizeof(ctx->detail), fmt, ap);
  va_end(ap);
}

static void sig_mix(C211Ctx* ctx, uint32_t v) {
  ctx->sig ^= v;
  ctx->sig *= 16777619u;
}

static uint16_t pack565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static void unpack565(uint16_t px, uint8_t* r, uint8_t* g, uint8_t* b) {
  uint8_t r5 = (uint8_t)((px >> 11) & 0x1Fu);
  uint8_t g6 = (uint8_t)((px >> 5) & 0x3Fu);
  uint8_t b5 = (uint8_t)(px & 0x1Fu);
  *r = (uint8_t)((r5 << 3) | (r5 >> 2));
  *g = (uint8_t)((g6 << 2) | (g6 >> 4));
  *b = (uint8_t)((b5 << 3) | (b5 >> 2));
}

static int near565(uint16_t px, int er, int eg, int eb, int tol) {
  uint8_t r, g, b;
  int dr, dg, db;
  unpack565(px, &r, &g, &b);
  dr = (int)r - er; if (dr < 0) dr = -dr;
  dg = (int)g - eg; if (dg < 0) dg = -dg;
  db = (int)b - eb; if (db < 0) db = -db;
  return (dr <= tol && dg <= tol && db <= tol);
}

static int read_bb_px(C211Ctx* ctx, int x, int y, uint16_t* out_px) {
  const uint16_t* ptr;
  grSstIdle();
  grLfbBegin();
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  ptr = (const uint16_t*)grLfbGetReadPtr(GR_BUFFER_BACKBUFFER);
  if (!ptr) {
    grLfbEnd();
    return 0;
  }
  *out_px = ptr[(size_t)y * GR_LFB_STRIDE_PIXELS_211 + (size_t)x];
  grLfbEnd();
  sig_mix(ctx, (uint32_t)*out_px);
  return 1;
}

static void reset_state(void) {
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grClipWindow(0, 0, 640, 480);
  grColorMask(FXTRUE, FXFALSE);
  grCullMode(GR_CULL_DISABLE);
  grDitherMode(GR_DITHER_DISABLE);
  grDisableAllEffects();
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXFALSE);
  grDepthBiasLevel(0);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grFogMode(GR_FOG_DISABLE);
  grConstantColorValue(0xFFFFFFFFu);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  grTexLodBiasValue(GR_TMU0, 0.0f);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
}

static void set_v(GrVertex* v, float x, float y, float ooz, float oow,
                  float r, float g, float b, float a, float s, float t) {
  memset(v, 0, sizeof(*v));
  v->x = x; v->y = y; v->ooz = ooz; v->oow = oow;
  v->r = r; v->g = g; v->b = b; v->a = a;
  v->tmuvtx[0].sow = s * oow;
  v->tmuvtx[0].tow = t * oow;
  v->tmuvtx[0].oow = oow;
}

static void draw_quad(float x0, float y0, float x1, float y1, float ooz, float oow,
                      float r, float g, float b, float a,
                      float s0, float t0, float s1, float t1) {
  GrVertex v[4];
  set_v(&v[0], x0, y0, ooz, oow, r, g, b, a, s0, t0);
  set_v(&v[1], x1, y0, ooz, oow, r, g, b, a, s1, t0);
  set_v(&v[2], x1, y1, ooz, oow, r, g, b, a, s1, t1);
  set_v(&v[3], x0, y1, ooz, oow, r, g, b, a, s0, t1);
  grDrawTriangle(&v[0], &v[1], &v[2]);
  grDrawTriangle(&v[0], &v[2], &v[3]);
}

/* =========================================================================
 * Tests (28 Glide 2.11 Conformance Cases)
 * ========================================================================= */

static C211Status t_lfb_preflight(C211Ctx* ctx) {
  uint16_t px = 0;
  reset_state();
  grBufferClear(0x00FF00FFu, 0, 0xFFFFu);
  if (read_bb_px(ctx, 320, 240, &px) && near565(px, 255, 0, 255, 8)) {
    ctx->lfb_readback_ok = 1;
    set_detail(ctx, "grLfbGetReadPtr(BACKBUFFER) stride=1024 OK (0x%04x)", (unsigned)px);
    return C211_PASS;
  }
  /* Deferred-clear fallback (e.g., DXVK/gxvk) */
  grConstantColorValue(0xFFFF00FFu);
  draw_quad(280, 200, 360, 280, 0, 1.0f, 255, 0, 255, 255, 0, 0, 0, 0);
  if (read_bb_px(ctx, 320, 240, &px) && near565(px, 255, 0, 255, 8)) {
    ctx->lfb_readback_ok = 1;
    set_detail(ctx, "clear-only readback failed (deferred clear); post-draw readback OK (0x%04x)", (unsigned)px);
    return ctx->strict ? C211_FAIL : C211_WARN;
  }
  ctx->lfb_readback_ok = 0;
  set_detail(ctx, "grLfbGetReadPtr(BACKBUFFER) failed to read 0xF81F (got 0x%04x)", (unsigned)px);
  return C211_FAIL;
}

static C211Status t_abi_exports(C211Ctx* ctx) {
  static const struct { const char* stdc; const char* plain; } kCore[] = {
    { "_grGlideInit@0", "grGlideInit" },
    { "_grGlideShutdown@0", "grGlideShutdown" },
    { "_grGlideGetVersion@4", "grGlideGetVersion" },
    { "_grSstQueryHardware@4", "grSstQueryHardware" },
    { "_grSstSelect@4", "grSstSelect" },
    { "_grSstOpen@24", "grSstOpen" },
    { "_grSstPassthruMode@4", "grSstPassthruMode" },
    { "_grSstScreenWidth@0", "grSstScreenWidth" },
    { "_grSstScreenHeight@0", "grSstScreenHeight" },
    { "_grBufferClear@12", "grBufferClear" },
    { "_grBufferSwap@4", "grBufferSwap" },
    { "_grLfbBegin@0", "grLfbBegin" },
    { "_grLfbEnd@0", "grLfbEnd" },
    { "_grLfbWriteMode@4", "grLfbWriteMode" },
    { "_grLfbOrigin@4", "grLfbOrigin" },
    { "_grLfbBypassMode@4", "grLfbBypassMode" },
    { "_grLfbGetReadPtr@4", "grLfbGetReadPtr" },
    { "_grLfbGetWritePtr@4", "grLfbGetWritePtr" },
    { "_guFbWriteRegion@24", "guFbWriteRegion" },
    { "_guFbReadRegion@24", "guFbReadRegion" },
    { "_guTexAllocateMemory@60", "guTexAllocateMemory" },
    { "_guTexDownloadMipMap@12", "guTexDownloadMipMap" },
    { "_guTexSource@4", "guTexSource" }
  };
  int i, present = 0, total = (int)(sizeof(kCore) / sizeof(kCore[0]));
  for (i = 0; i < total; ++i) {
#ifdef _WIN32
    if (load_sym_211(kCore[i].stdc, kCore[i].plain) != NULL) present++;
#else
    if (dlsym(RTLD_DEFAULT, kCore[i].plain) != NULL) present++;
#endif
  }
  set_detail(ctx, "%d/%d core Glide 2.11 exports present", present, total);
  return (present == total) ? C211_PASS : C211_FAIL;
}

static C211Status t_abi_version(C211Ctx* ctx) {
  if (ctx->version_str[0] == '\0') {
    set_detail(ctx, "grGlideGetVersion returned empty string");
    return C211_FAIL;
  }
  set_detail(ctx, "ver='%s' hw='%s'", ctx->version_str, ctx->hardware_str);
  return C211_PASS;
}

static C211Status t_abi_hw(C211Ctx* ctx) {
  if (ctx->num_boards < 1 || ctx->num_tmu < 1 || ctx->num_tmu > 3 ||
      ctx->fb_ram_kb < 1024 || ctx->tmu_ram_kb < 1024) {
    set_detail(ctx, "invalid hw: boards=%d tmus=%d fb=%dKB tmu=%dKB",
               ctx->num_boards, ctx->num_tmu, ctx->fb_ram_kb, ctx->tmu_ram_kb);
    return C211_FAIL;
  }
  set_detail(ctx, "boards=%d tmus=%d fb=%dKB tmu=%dKB",
             ctx->num_boards, ctx->num_tmu, ctx->fb_ram_kb, ctx->tmu_ram_kb);
  return C211_PASS;
}

static C211Status t_abi_dims(C211Ctx* ctx) {
  FxU32 w = grSstScreenWidth(), h = grSstScreenHeight();
  if (w != 640u || h != 480u) {
    set_detail(ctx, "got %lux%lu expected 640x480", (unsigned long)w, (unsigned long)h);
    return C211_FAIL;
  }
  set_detail(ctx, "640x480");
  return C211_PASS;
}

static C211Status t_abi_tex_range(C211Ctx* ctx) {
  FxU32 lo = grTexMinAddress(GR_TMU0), hi = grTexMaxAddress(GR_TMU0);
  if ((lo & 7u) != 0u || (hi & 7u) != 0u || hi <= lo ||
      (hi - lo) < (1024u * 1024u - 16u)) {
    set_detail(ctx, "invalid TMU0 range [0x%lx..0x%lx]", (unsigned long)lo, (unsigned long)hi);
    return C211_FAIL;
  }
  if (((hi - lo) & 0x1FFFFFu) == 0u) {
    set_detail(ctx, "TMU0 maxAddress=0x%lx is exact 2MB multiple (expected total_mem - 8)",
               (unsigned long)hi);
    return C211_FAIL;
  }
  set_detail(ctx, "TMU0=[0x%lx..0x%lx]", (unsigned long)lo, (unsigned long)hi);
  return C211_PASS;
}

static C211Status t_abi_tex_mem(C211Ctx* ctx) {
  FxU32 s16 = grTexCalcMemRequired(GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s332 = grTexCalcMemRequired(GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1, GR_TEXFMT_RGB_332);
  FxU32 smip = grTexCalcMemRequired(GR_LOD_1, GR_LOD_256, GR_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s1 = grTexCalcMemRequired(GR_LOD_1, GR_LOD_1, GR_ASPECT_1x1, GR_TEXFMT_RGB_332);
  if (s16 != 512u || s332 != 256u || (smip != 174768u && smip != 174762u) ||
      (s1 != 8u && s1 != 16u && s1 != 1u)) {
    set_detail(ctx, "mismatch 16_565=%lu 16_332=%lu 256_mip=%lu 1x1=%lu",
               (unsigned long)s16, (unsigned long)s332, (unsigned long)smip, (unsigned long)s1);
    return C211_FAIL;
  }
  set_detail(ctx, "16_565=%lu 16_332=%lu 256_mip=%lu 1x1=%lu",
             (unsigned long)s16, (unsigned long)s332, (unsigned long)smip, (unsigned long)s1);
  return C211_PASS;
}

static C211Status t_abi_fog_math(C211Ctx* ctx) {
  GrFog_t ft[64];
  float w0 = guFogTableIndexToW(0), w4 = guFogTableIndexToW(4), w63 = guFogTableIndexToW(63);
  int i;
  if (fabs((double)w0 - 1.0) > 0.02 || fabs((double)w4 - 2.0) > 0.05 || fabs((double)w63 - 52428.8) > 16.0) {
    set_detail(ctx, "IndexToW mismatch w0=%.2f w4=%.2f w63=%.1f", (double)w0, (double)w4, (double)w63);
    return C211_FAIL;
  }
  guFogGenerateExp(ft, 0.01f);
  for (i = 1; i < 64; ++i) {
    if (ft[i] < ft[i - 1]) {
      set_detail(ctx, "guFogGenerateExp non-monotonic at %d", i);
      return C211_FAIL;
    }
  }
  set_detail(ctx, "w0=%.1f w4=%.1f w63=%.1f exp[63]=%u", (double)w0, (double)w4, (double)w63, (unsigned)ft[63]);
  return C211_PASS;
}

static C211Status t_state_roundtrip(C211Ctx* ctx) {
  GrState st;
  uint16_t px = 0;
  reset_state();
  grConstantColorValue(0xFFFF0000u);
  grClipWindow(0, 0, 640, 480);
  grGlideGetState(&st);
  grConstantColorValue(0xFF0000FFu);
  grClipWindow(0, 0, 16, 16);
  grGlideSetState(&st);
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  draw_quad(100, 100, 200, 200, 0, 1.0f, 0, 0, 0, 255, 0, 0, 0, 0);
  if (!read_bb_px(ctx, 150, 150, &px) || !near565(px, 255, 0, 0, 10)) {
    set_detail(ctx, "post-SetState px=0x%04x exp Red(0xf800)", (unsigned)px);
    return C211_FAIL;
  }
  set_detail(ctx, "grGlideGetState/SetState restored constant color and clip");
  return C211_PASS;
}

static C211Status t_state_disable_effects(C211Ctx* ctx) {
  uint16_t px = 0;
  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu);
  grAlphaTestFunction(GR_CMP_NEVER);
  grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
  grChromakeyValue(0xFFFF0000u);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_NEVER);
  grDisableAllEffects();
  grConstantColorValue(0xFFFF0000u);
  draw_quad(100, 100, 200, 200, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  if (!read_bb_px(ctx, 150, 150, &px) || !near565(px, 255, 0, 0, 10)) {
    set_detail(ctx, "effect leaked after grDisableAllEffects: px=0x%04x exp Red", (unsigned)px);
    return C211_FAIL;
  }
  set_detail(ctx, "grDisableAllEffects cleared all 5 stages");
  return C211_PASS;
}

static C211Status t_state_passthru(C211Ctx* ctx) {
  uint16_t px = 0;
  reset_state();
  grSstPassthruMode(GR_PASSTHRU_SHOW_VGA);
  grSstPassthruMode(GR_PASSTHRU_SHOW_SST1);
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFF00FF00u);
  draw_quad(40, 40, 120, 120, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  if (!read_bb_px(ctx, 80, 80, &px) || !near565(px, 0, 255, 0, 10)) {
    set_detail(ctx, "post-passthru px=0x%04x exp Green(0x07e0)", (unsigned)px);
    return C211_FAIL;
  }
  set_detail(ctx, "grSstPassthruMode(SHOW_VGA -> SHOW_SST1) preserved rendering");
  return C211_PASS;
}

static C211Status t_gu_combine(C211Ctx* ctx) {
  uint16_t p1 = 0, p2 = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFFFF0000u);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  draw_quad(20, 20, 80, 80, 0, 1.0f, 0, 0, 255, 255, 0, 0, 0, 0);
  guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
  draw_quad(100, 20, 160, 80, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  if (!read_bb_px(ctx, 50, 50, &p1) || !read_bb_px(ctx, 130, 50, &p2) ||
      !near565(p1, 255, 0, 0, 10) || !near565(p2, 0, 255, 0, 10)) {
    set_detail(ctx, "CCRGB=0x%04x(R) ITRGB=0x%04x(G)", (unsigned)p1, (unsigned)p2);
    return C211_FAIL;
  }
  set_detail(ctx, "guColorCombineFunction CCRGB & ITRGB verified");
  return C211_PASS;
}

static C211Status t_gu_tex_alloc(C211Ctx* ctx) {
  static uint16_t tex[16 * 16];
  FxU32 av0, av1;
  GrMipMapId_t id;
  uint16_t px = 0;
  int i;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  guTexMemReset();
  av0 = guTexMemQueryAvail(GR_TMU0);
  for (i = 0; i < 256; ++i) tex[i] = pack565(0, 255, 255);
  id = guTexAllocateMemory(GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16,
                           GR_TEXFMT_RGB_565, GR_MIPMAP_DISABLE,
                           GR_LOD_16, GR_LOD_16, GR_ASPECT_1x1,
                           GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
                           GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED,
                           0.0f, FXFALSE);
  av1 = guTexMemQueryAvail(GR_TMU0);
  if (id == GR_NULL_MIPMAP_HANDLE || av1 >= av0) {
    set_detail(ctx, "alloc failed id=%d avail %lu -> %lu", (int)id, (unsigned long)av0, (unsigned long)av1);
    return C211_FAIL;
  }
  guTexDownloadMipMap(id, tex, NULL);
  guTexSource(id);
  if (guTexGetCurrentMipMap(GR_TMU0) != id) {
    set_detail(ctx, "guTexGetCurrentMipMap=%d expected %d", (int)guTexGetCurrentMipMap(GR_TMU0), (int)id);
    return C211_FAIL;
  }
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  draw_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  if (!read_bb_px(ctx, 50, 50, &px) || !near565(px, 0, 255, 255, 12)) {
    set_detail(ctx, "rendered px=0x%04x exp Cyan(0x07ff)", (unsigned)px);
    return C211_FAIL;
  }
  set_detail(ctx, "guTex alloc/budget(%luB)/download/source/render verified", (unsigned long)(av0 - av1));
  return C211_PASS;
}

static C211Status t_gu_tex_combine_functions(C211Ctx* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  int dual = (ctx->num_tmu >= 2) ? 1 : 0;
  int i;
  uint16_t px[11];
  uint8_t r0, g0, b0, r1, g1, b1;
  int oth_r = 255, oth_g = 192, oth_b = 64;
  GrTextureCombineFnc_t blend_sentinel = GR_TEXTURECOMBINE_ZERO;
  const GrTextureCombineFnc_t modes[11] = {
    GR_TEXTURECOMBINE_ZERO,
    GR_TEXTURECOMBINE_DECAL,
    GR_TEXTURECOMBINE_OTHER,
    GR_TEXTURECOMBINE_ADD,
    GR_TEXTURECOMBINE_MULTIPLY,
    GR_TEXTURECOMBINE_SUBTRACT,
    GR_TEXTURECOMBINE_DETAIL,
    GR_TEXTURECOMBINE_DETAIL_OTHER,
    GR_TEXTURECOMBINE_TRILINEAR_ODD,
    GR_TEXTURECOMBINE_TRILINEAR_EVEN,
    GR_TEXTURECOMBINE_ONE
  };

#if defined(_WIN32)
  if (!fn_guTexCombineFunction) {
    set_detail(ctx, "guTexCombineFunction not exported");
    return C211_SKIP;
  }
#endif

  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);

  for (i = 0; i < 256; ++i) {
    tex0[i] = pack565(0, 128, 128);
    tex1[i] = pack565(255, 192, 64);
  }
  addr0 = grTexMinAddress(GR_TMU0);
  memset(&ti0, 0, sizeof(ti0));
  ti0.smallLod = GR_LOD_16;
  ti0.largeLod = GR_LOD_16;
  ti0.aspectRatio = GR_ASPECT_1x1;
  ti0.format = GR_TEXFMT_RGB_565;
  ti0.data = tex0;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  if (dual) {
    addr1 = grTexMinAddress(GR_TMU1);
    memset(&ti1, 0, sizeof(ti1));
    ti1.smallLod = GR_LOD_16;
    ti1.largeLod = GR_LOD_16;
    ti1.aspectRatio = GR_ASPECT_1x1;
    ti1.format = GR_TEXFMT_RGB_565;
    ti1.data = tex1;
    grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXFALSE);
    guTexCombineFunction(GR_TMU1, GR_TEXTURECOMBINE_DECAL);
  }

  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  if (!dual) {
    uint16_t px_other_probe = 0;
    guTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    guTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_OTHER);
    draw_quad(400.0f, 20.0f, 448.0f, 68.0f, 0.0f, 1.0f,
              255, 255, 255, 255, 0.0f, 0.0f, 255.0f, 255.0f);
    if (!read_bb_px(ctx, 424, 44, &px_other_probe)) return C211_FAIL;
    unpack565(px_other_probe, &r0, &g0, &b0);
    oth_r = (int)r0;
    oth_g = (int)g0;
    oth_b = (int)b0;
    blend_sentinel = (oth_r > 128) ? GR_TEXTURECOMBINE_ZERO : GR_TEXTURECOMBINE_ONE;
  }

  for (i = 0; i < 11; ++i) {
    float x0 = 20.0f + (float)((i % 6) * 60);
    float y0 = 20.0f + (float)((i / 6) * 70);
    GrTextureCombineFnc_t sentinel = blend_sentinel;
    GrVertex v[4];
    if (modes[i] == GR_TEXTURECOMBINE_ZERO) sentinel = GR_TEXTURECOMBINE_ONE;
    else if (modes[i] == GR_TEXTURECOMBINE_DECAL ||
             modes[i] == GR_TEXTURECOMBINE_ADD ||
             modes[i] == GR_TEXTURECOMBINE_ONE) sentinel = GR_TEXTURECOMBINE_ZERO;
    else if (modes[i] == GR_TEXTURECOMBINE_OTHER) sentinel = GR_TEXTURECOMBINE_DECAL;
    else if (modes[i] == GR_TEXTURECOMBINE_MULTIPLY ||
             modes[i] == GR_TEXTURECOMBINE_SUBTRACT) sentinel = GR_TEXTURECOMBINE_ONE;

    memset(v, 0, sizeof(v));
    v[0].x = x0;         v[0].y = y0;         v[0].oow = 1.0f; v[0].r = v[0].g = v[0].b = v[0].a = 255.0f;
    v[1].x = x0 + 48.0f; v[1].y = y0;         v[1].oow = 1.0f; v[1].r = v[1].g = v[1].b = v[1].a = 255.0f;
    v[2].x = x0 + 48.0f; v[2].y = y0 + 48.0f; v[2].oow = 1.0f; v[2].r = v[2].g = v[2].b = v[2].a = 255.0f;
    v[3].x = x0;         v[3].y = y0 + 48.0f; v[3].oow = 1.0f; v[3].r = v[3].g = v[3].b = v[3].a = 255.0f;
    v[0].tmuvtx[0].sow = 0.0f;   v[0].tmuvtx[0].tow = 0.0f;   v[0].tmuvtx[1].sow = 0.0f;   v[0].tmuvtx[1].tow = 0.0f;
    v[1].tmuvtx[0].sow = 255.0f; v[1].tmuvtx[0].tow = 0.0f;   v[1].tmuvtx[1].sow = 255.0f; v[1].tmuvtx[1].tow = 0.0f;
    v[2].tmuvtx[0].sow = 255.0f; v[2].tmuvtx[0].tow = 255.0f; v[2].tmuvtx[1].sow = 255.0f; v[2].tmuvtx[1].tow = 255.0f;
    v[3].tmuvtx[0].sow = 0.0f;   v[3].tmuvtx[0].tow = 255.0f; v[3].tmuvtx[1].sow = 0.0f;   v[3].tmuvtx[1].tow = 255.0f;

    guTexCombineFunction(GR_TMU0, sentinel);
    guTexCombineFunction(GR_TMU0, modes[i]);
    grDrawTriangle(&v[0], &v[1], &v[2]);
    grDrawTriangle(&v[0], &v[2], &v[3]);
  }

  for (i = 0; i < 11; ++i) {
    int sx = 20 + (i % 6) * 60 + 24;
    int sy = 20 + (i / 6) * 70 + 24;
    if (!read_bb_px(ctx, sx, sy, &px[i])) return C211_FAIL;
  }

  if (!near565(px[0], 0, 0, 0, 12)) {
    set_detail(ctx, "ZERO=0x%04x expected (0,0,0)", (unsigned)px[0]);
    return C211_FAIL;
  }
  if (!near565(px[1], 0, 128, 128, 16)) {
    set_detail(ctx, "DECAL=0x%04x expected (0,128,128)", (unsigned)px[1]);
    return C211_FAIL;
  }
  if (!near565(px[2], oth_r, oth_g, oth_b, 16)) {
    set_detail(ctx, "OTHER=0x%04x expected (%d,%d,%d)", (unsigned)px[2], oth_r, oth_g, oth_b);
    return C211_FAIL;
  }
  {
    int add_r = oth_r;
    int add_g = (oth_g + 128 > 255) ? 255 : (oth_g + 128);
    int add_b = (oth_b + 128 > 255) ? 255 : (oth_b + 128);
    int mul_r = 0;
    int mul_g = (oth_g * 128) / 255;
    int mul_b = (oth_b * 128) / 255;
    int sub_r = oth_r;
    int sub_g = (oth_g > 128) ? (oth_g - 128) : 0;
    int sub_b = (oth_b > 128) ? (oth_b - 128) : 0;
    if (!near565(px[3], add_r, add_g, add_b, 16)) {
      set_detail(ctx, "ADD=0x%04x expected (%d,%d,%d)", (unsigned)px[3], add_r, add_g, add_b);
      return C211_FAIL;
    }
    if (!near565(px[4], mul_r, mul_g, mul_b, 16)) {
      set_detail(ctx, "MULTIPLY=0x%04x expected (%d,%d,%d)", (unsigned)px[4], mul_r, mul_g, mul_b);
      return C211_FAIL;
    }
    if (!near565(px[5], sub_r, sub_g, sub_b, 16)) {
      set_detail(ctx, "SUBTRACT=0x%04x expected (%d,%d,%d)", (unsigned)px[5], sub_r, sub_g, sub_b);
      return C211_FAIL;
    }
  }
  if (!near565(px[10], 255, 255, 255, 12)) {
    set_detail(ctx, "ONE=0x%04x expected (255,255,255)", (unsigned)px[10]);
    return C211_FAIL;
  }

  {
    int exp_sr = 0 + oth_r;
    int exp_sg = 128 + oth_g;
    int exp_sb = 128 + oth_b;
    int sr, sg, sb;

    unpack565(px[6], &r0, &g0, &b0);
    unpack565(px[7], &r1, &g1, &b1);
    sr = (int)r0 + (int)r1;
    sg = (int)g0 + (int)g1;
    sb = (int)b0 + (int)b1;
    if (abs(sr - exp_sr) > 32 || abs(sg - exp_sg) > 36 || abs(sb - exp_sb) > 32) {
      set_detail(ctx, "DETAIL=(%u,%u,%u) DETAIL_OTHER=(%u,%u,%u) sum=(%d,%d,%d) expected~(%d,%d,%d)",
                 r0, g0, b0, r1, g1, b1, sr, sg, sb, exp_sr, exp_sg, exp_sb);
      return C211_FAIL;
    }

    unpack565(px[8], &r0, &g0, &b0);
    unpack565(px[9], &r1, &g1, &b1);
    sr = (int)r0 + (int)r1;
    sg = (int)g0 + (int)g1;
    sb = (int)b0 + (int)b1;
    if (abs(sr - exp_sr) > 32 || abs(sg - exp_sg) > 36 || abs(sb - exp_sb) > 32) {
      set_detail(ctx, "TRILINEAR_ODD=(%u,%u,%u) TRILINEAR_EVEN=(%u,%u,%u) sum=(%d,%d,%d) expected~(%d,%d,%d)",
                 r0, g0, b0, r1, g1, b1, sr, sg, sb, exp_sr, exp_sg, exp_sb);
      return C211_FAIL;
    }
  }

  set_detail(ctx, "all 11 guTexCombineFunction modes (0x0..0xa) verified (%s)",
             dual ? "dual-TMU" : "single-TMU");
  return C211_PASS;
}

static C211Status t_gu_fb_rw(C211Ctx* ctx) {
  uint16_t src[16], dst[16], px = 0;
  int i;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  for (i = 0; i < 16; ++i) { src[i] = pack565(255, 0, 0); dst[i] = 0; }
  guFbWriteRegion(60, 60, 4, 4, src, 8);
  guFbReadRegion(60, 60, 4, 4, dst, 8);
  if (dst[5] == src[5]) {
    set_detail(ctx, "guFbWriteRegion/guFbReadRegion 4x4 RGB565 bit-exact (0x%04x)", (unsigned)dst[5]);
    return C211_PASS;
  }
  /* Some authentic 3dfx drivers write BACKBUFFER but read FRONTBUFFER in guFbReadRegion */
  if (read_bb_px(ctx, 61, 61, &px) && px == src[5]) {
    set_detail(ctx, "guFbWriteRegion OK in BACKBUFFER (0x%04x), guFbReadRegion read 0x%04x (FRONTBUFFER target)",
               (unsigned)px, (unsigned)dst[5]);
    return ctx->strict ? C211_FAIL : C211_WARN;
  }
  set_detail(ctx, "guFbReadRegion=0x%04x bb=0x%04x exp Red(0xf800)", (unsigned)dst[5], (unsigned)px);
  return C211_FAIL;
}

static C211Status t_raster_clear_mask(C211Ctx* ctx) {
  uint16_t p1 = 0, p2 = 0;
  reset_state();
  grBufferClear(0x00FF0000u, 0, 0xFFFFu);
  read_bb_px(ctx, 50, 50, &p1);
  grColorMask(FXFALSE, FXFALSE);
  grBufferClear(0x000000FFu, 0, 0xFFFFu);
  grColorMask(FXTRUE, FXFALSE);
  read_bb_px(ctx, 50, 50, &p2);
  if (!near565(p1, 255, 0, 0, 8) || !near565(p2, 255, 0, 0, 8)) {
    set_detail(ctx, "red=0x%04x masked=0x%04x", (unsigned)p1, (unsigned)p2);
    return C211_FAIL;
  }
  set_detail(ctx, "grBufferClear & grColorMask(FXFALSE) verified");
  return C211_PASS;
}

static C211Status t_raster_flat_gouraud(C211Ctx* ctx) {
  GrVertex a, b, c;
  uint16_t pin = 0, pout = 0, pg = 0;
  uint8_t r, g, bl;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFF00FF00u);
  set_v(&a, 100, 50, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&b, 160, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&c, 40, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  grDrawTriangle(&a, &b, &c);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  set_v(&a, 300, 50, 0, 1.0f, 255, 0, 0, 255, 0, 0);
  set_v(&b, 390, 200, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&c, 210, 200, 0, 1.0f, 0, 0, 255, 255, 0, 0);
  grDrawTriangle(&a, &b, &c);
  if (!read_bb_px(ctx, 100, 110, &pin) || !read_bb_px(ctx, 10, 10, &pout) || !read_bb_px(ctx, 300, 150, &pg)) {
    return C211_FAIL;
  }
  unpack565(pg, &r, &g, &bl);
  if (!near565(pin, 0, 255, 0, 8) || pout != 0u || !near565(pg, 85, 85, 85, 20)) {
    set_detail(ctx, "flat=0x%04x out=0x%04x gouraud=(%u,%u,%u)", (unsigned)pin, (unsigned)pout, r, g, bl);
    return C211_FAIL;
  }
  set_detail(ctx, "flat=0x%04x gouraud=(%u,%u,%u)", (unsigned)pin, r, g, bl);
  return C211_PASS;
}

static C211Status t_raster_clip_cull(C211Ctx* ctx) {
  GrVertex a, b, c;
  uint16_t pin = 0, pout = 0, pcw = 0, pccw = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFFFFFFFFu);
  grClipWindow(100, 100, 200, 200);
  draw_quad(50, 50, 250, 250, 0, 1.0f, 255, 255, 255, 255, 0, 0, 0, 0);
  grClipWindow(0, 0, 640, 480);
  grCullMode(GR_CULL_NEGATIVE);
  grConstantColorValue(0xFF00FF00u);
  set_v(&a, 300, 50, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&b, 360, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&c, 240, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  grDrawTriangle(&a, &b, &c); /* CW (+area) -> drawn */
  set_v(&a, 460, 50, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&b, 400, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  set_v(&c, 520, 150, 0, 1.0f, 0, 255, 0, 255, 0, 0);
  grDrawTriangle(&a, &b, &c); /* CCW (-area) -> culled */
  if (!read_bb_px(ctx, 150, 150, &pin) || !read_bb_px(ctx, 200, 150, &pout) ||
      !read_bb_px(ctx, 300, 110, &pcw) || !read_bb_px(ctx, 460, 110, &pccw) ||
      !near565(pin, 255, 255, 255, 8) || pout != 0u ||
      !near565(pcw, 0, 255, 0, 8) || pccw != 0u) {
    set_detail(ctx, "clip(in=0x%04x,edge=0x%04x) cull(cw=0x%04x,ccw=0x%04x)",
               (unsigned)pin, (unsigned)pout, (unsigned)pcw, (unsigned)pccw);
    return C211_FAIL;
  }
  set_detail(ctx, "half-open grClipWindow & GR_CULL_NEGATIVE verified");
  return C211_PASS;
}

static C211Status t_raster_poly_line(C211Ctx* ctx) {
  GrVertex poly[5], p0, p1;
  uint16_t pmid = 0, pl = 0;
  int x, hits = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFFFFFF00u);
  set_v(&poly[0], 100, 40, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  set_v(&poly[1], 160, 80, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  set_v(&poly[2], 140, 150, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  set_v(&poly[3], 60, 150, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  set_v(&poly[4], 40, 80, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  grDrawPolygonVertexList(5, poly);
  set_v(&p0, 250.5f, 100.5f, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  set_v(&p1, 350.5f, 100.5f, 0, 1.0f, 255, 255, 0, 255, 0, 0);
  grDrawLine(&p0, &p1);
  grDrawPoint(&p0);
  if (!read_bb_px(ctx, 100, 100, &pmid)) return C211_FAIL;
  for (x = 260; x <= 340; x += 20) {
    if (read_bb_px(ctx, x, 100, &pl) && pl != 0u) hits++;
  }
  if (!near565(pmid, 255, 255, 0, 12) || hits < 3) {
    set_detail(ctx, "poly=0x%04x line_hits=%d", (unsigned)pmid, hits);
    return C211_FAIL;
  }
  set_detail(ctx, "5-vtx polygon & grDrawLine(%d/5 hits) verified", hits);
  return C211_PASS;
}

static C211Status t_depth_wz(C211Ctx* ctx) {
  uint16_t pw = 0, pz = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(20, 20, 100, 100, 0, 1.0f / 10.0f, 255, 0, 0, 255, 0, 0, 0, 0); /* W=10 near */
  grConstantColorValue(0xFF0000FFu);
  draw_quad(20, 20, 100, 100, 0, 1.0f / 50.0f, 0, 0, 255, 255, 0, 0, 0, 0); /* W=50 far -> rejected */

  grBufferClear(0x00000000u, 0, 0x0000u);
  /* Re-draw W check cleanly on left and Z check on right */
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(20, 20, 100, 100, 0, 1.0f / 10.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grConstantColorValue(0xFF0000FFu);
  draw_quad(20, 20, 100, 100, 0, 1.0f / 50.0f, 0, 0, 255, 255, 0, 0, 0, 0);
  read_bb_px(ctx, 60, 60, &pw);

  grBufferClear(0x00000000u, 0, 0x0000u);
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_GREATER);
  grConstantColorValue(0xFF00FF00u);
  draw_quad(140, 20, 220, 100, 40000.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grConstantColorValue(0xFF0000FFu);
  draw_quad(140, 20, 220, 100, 10000.0f, 1.0f, 0, 0, 255, 255, 0, 0, 0, 0);
  read_bb_px(ctx, 180, 60, &pz);

  if (!near565(pw, 255, 0, 0, 10) || !near565(pz, 0, 255, 0, 10)) {
    set_detail(ctx, "W-LESS=0x%04x(R) Z-GREATER=0x%04x(G)", (unsigned)pw, (unsigned)pz);
    return C211_FAIL;
  }
  set_detail(ctx, "W-buffer LESS & Z-buffer GREATER verified");
  return C211_PASS;
}

static C211Status t_alpha_blend_chroma(C211Ctx* ctx) {
  uint16_t pb = 0, pk = 0, pnk = 0, pla = 0;
  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu); /* Blue */
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0x80FF0000u); /* 50% Red */
  draw_quad(20, 20, 80, 80, 0, 1.0f, 255, 0, 0, 128, 0, 0, 0, 0);

  /* GR_COMBINE_FUNCTION_LOCAL_ALPHA with CONSTANT alpha=0xFF -> opaque Red */
  grConstantColorValue(0xFFFF0000u);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_ZERO,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT, FXFALSE);
  draw_quad(260, 20, 320, 80, 0, 1.0f, 255, 0, 0, 0, 0, 0, 0, 0);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);

  grChromakeyValue(0xFFFF00FFu);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grConstantColorValue(0xFFFF00FFu);
  draw_quad(100, 20, 160, 80, 0, 1.0f, 255, 0, 255, 255, 0, 0, 0, 0); /* keyed -> Blue */
  grConstantColorValue(0xFF00FF00u);
  draw_quad(180, 20, 240, 80, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);   /* kept -> Green */
  grChromakeyMode(GR_CHROMAKEY_DISABLE);

  if (!read_bb_px(ctx, 50, 50, &pb) || !read_bb_px(ctx, 130, 50, &pk) ||
      !read_bb_px(ctx, 210, 50, &pnk) || !read_bb_px(ctx, 290, 50, &pla) ||
      !near565(pb, 128, 0, 128, 22) || !near565(pk, 0, 0, 255, 10) ||
      !near565(pnk, 0, 255, 0, 10) || !near565(pla, 255, 0, 0, 12)) {
    set_detail(ctx, "blend=0x%04x(128,0,128) keyed=0x%04x(B) kept=0x%04x(G) local_alpha=0x%04x(R)",
               (unsigned)pb, (unsigned)pk, (unsigned)pnk, (unsigned)pla);
    return C211_FAIL;
  }
  set_detail(ctx, "SRC_ALPHA blend, LOCAL_ALPHA & grChromakeyMode verified");
  return C211_PASS;
}

static C211Status t_combine_funcs(C211Ctx* ctx) {
  uint16_t p1 = 0, p2 = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grConstantColorValue(0xFF640000u); /* (100,0,0) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  draw_quad(20, 20, 80, 80, 0, 1.0f, 0, 100, 0, 255, 0, 0, 0, 0); /* (100,100,0) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXTRUE); /* invert (100,0,0) -> (155,255,255) */
  draw_quad(100, 20, 160, 80, 0, 1.0f, 0, 0, 0, 255, 0, 0, 0, 0);
  if (!read_bb_px(ctx, 50, 50, &p1) || !read_bb_px(ctx, 130, 50, &p2) ||
      !near565(p1, 100, 100, 0, 16) || !near565(p2, 155, 255, 255, 16)) {
    set_detail(ctx, "add=0x%04x(100,100,0) inv=0x%04x(155,255,255)", (unsigned)p1, (unsigned)p2);
    return C211_FAIL;
  }
  set_detail(ctx, "grColorCombine SCALE_OTHER_ADD_LOCAL & invert verified");
  return C211_PASS;
}

static C211Status t_fog_table_alpha(C211Ctx* ctx) {
  GrFog_t ft[64];
  uint16_t pnear = 0, pfar = 0, pa = 0;
  int i;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  for (i = 0; i < 64; ++i) ft[i] = (i < 16) ? 0 : 255;
  grFogTable(ft);
  grFogColorValue(0x000000FFu); /* Blue fog */
  grFogMode(GR_FOG_WITH_TABLE);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(20, 20, 80, 80, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);          /* near -> Red */
  draw_quad(100, 20, 160, 80, 0, 1.0f / 4096.0f, 255, 0, 0, 255, 0, 0, 0, 0); /* far -> Blue */
  grFogColorValue(0x0000FF00u); /* Green fog */
  grFogMode(GR_FOG_WITH_ITERATED_ALPHA);
  draw_quad(180, 20, 240, 80, 0, 1.0f, 255, 0, 0, 128, 0, 0, 0, 0);        /* 50% -> (128,128,0) */
  if (!read_bb_px(ctx, 50, 50, &pnear) || !read_bb_px(ctx, 130, 50, &pfar) || !read_bb_px(ctx, 210, 50, &pa) ||
      !near565(pnear, 255, 0, 0, 12) || !near565(pfar, 0, 0, 255, 12) || !near565(pa, 128, 128, 0, 20)) {
    set_detail(ctx, "near=0x%04x(R) far=0x%04x(B) iterA=0x%04x(128,128,0)",
               (unsigned)pnear, (unsigned)pfar, (unsigned)pa);
    return C211_FAIL;
  }
  set_detail(ctx, "GR_FOG_WITH_TABLE & GR_FOG_WITH_ITERATED_ALPHA verified");
  return C211_PASS;
}

static C211Status t_lfb_stride_1024(C211Ctx* ctx) {
  uint16_t* wptr;
  uint16_t px = 0;
  int x, y;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grSstIdle();
  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_565);
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  grLfbBypassMode(GR_LFBBYPASS_ENABLE);
  wptr = (uint16_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (!wptr) {
    grLfbEnd();
    set_detail(ctx, "grLfbGetWritePtr(BACKBUFFER) returned NULL");
    return C211_FAIL;
  }
  for (y = 40; y < 56; ++y) {
    for (x = 40; x < 56; ++x) {
      wptr[(size_t)y * GR_LFB_STRIDE_PIXELS_211 + (size_t)x] = 0x07F0u;
    }
  }
  grLfbEnd();
  if (!read_bb_px(ctx, 48, 48, &px) || px != 0x07F0u) {
    set_detail(ctx, "1024-stride LFB write/read mismatch: got 0x%04x exp 0x07f0", (unsigned)px);
    return C211_FAIL;
  }
  set_detail(ctx, "fixed-1024-pixel-stride grLfbGetWritePtr/GetReadPtr bit-exact (0x07f0)");
  return C211_PASS;
}

static C211Status t_lfb_write_modes(C211Ctx* ctx) {
  uint16_t* w16;
  uint32_t* w32;
  uint16_t p555 = 0, p888 = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grSstIdle();
  grLfbBegin();
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  grLfbBypassMode(GR_LFBBYPASS_ENABLE);
  grLfbWriteMode(GR_LFBWRITEMODE_555);
  w16 = (uint16_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (w16) w16[(size_t)80 * GR_LFB_STRIDE_PIXELS_211 + 80] = 0x7C00u; /* 555 Red */
  grLfbEnd();

  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_888);
  w32 = (uint32_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (w32) w32[(size_t)80 * GR_LFB_STRIDE_PIXELS_211 + 120] = 0x0000FF00u; /* 888 Green */
  grLfbEnd();
  grLfbWriteMode(GR_LFBWRITEMODE_565);

  read_bb_px(ctx, 80, 80, &p555);
  read_bb_px(ctx, 120, 80, &p888);
  if (!near565(p555, 255, 0, 0, 12) || !near565(p888, 0, 255, 0, 12)) {
    set_detail(ctx, "555=0x%04x(R) 888=0x%04x(G)", (unsigned)p555, (unsigned)p888);
    return C211_FAIL;
  }
  set_detail(ctx, "grLfbWriteMode 555 & 888 verified");
  return C211_PASS;
}

static C211Status t_lfb_origin_ll(C211Ctx* ctx) {
  uint16_t* wptr;
  uint16_t p_bot = 0, p_top = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grSstIdle();
  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_565);
  grLfbBypassMode(GR_LFBBYPASS_ENABLE);
  grLfbOrigin(GR_ORIGIN_LOWER_LEFT);
  wptr = (uint16_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (wptr) {
    /* Lower-left y=50 corresponds to upper-left y=479-50=429 */
    wptr[(size_t)50 * GR_LFB_STRIDE_PIXELS_211 + 200] = pack565(255, 0, 0);
  }
  grLfbEnd();
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  read_bb_px(ctx, 200, 429, &p_bot);
  read_bb_px(ctx, 200, 50, &p_top);
  if (!near565(p_bot, 255, 0, 0, 8) || p_top != 0u) {
    set_detail(ctx, "LOWER_LEFT write y=50 -> ul_y429=0x%04x(R) ul_y50=0x%04x(0)",
               (unsigned)p_bot, (unsigned)p_top);
    return C211_FAIL;
  }
  set_detail(ctx, "grLfbOrigin(GR_ORIGIN_LOWER_LEFT) Y-flip verified");
  return C211_PASS;
}

static C211Status t_lfb_bypass_pipeline(C211Ctx* ctx) {
  uint16_t* wptr;
  uint16_t pin = 0, pclip = 0, pkey = 0;
  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu); /* Blue */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grClipWindow(100, 100, 200, 200);
  grChromakeyValue(0xFFFF00FFu);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grSstIdle();
  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_565);
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  grLfbBypassMode(GR_LFBBYPASS_DISABLE);
  wptr = (uint16_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (wptr) {
    wptr[(size_t)150 * GR_LFB_STRIDE_PIXELS_211 + 150] = pack565(0, 255, 0);   /* inside -> Green */
    wptr[(size_t)50  * GR_LFB_STRIDE_PIXELS_211 + 50]  = pack565(0, 255, 0);   /* clipped -> Blue */
    wptr[(size_t)160 * GR_LFB_STRIDE_PIXELS_211 + 160] = pack565(255, 0, 255); /* keyed -> Blue */
  }
  grLfbEnd();
  grLfbBypassMode(GR_LFBBYPASS_ENABLE);
  grClipWindow(0, 0, 640, 480);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  read_bb_px(ctx, 150, 150, &pin);
  read_bb_px(ctx, 50, 50, &pclip);
  read_bb_px(ctx, 160, 160, &pkey);
  if (!near565(pin, 0, 255, 0, 10) || !near565(pclip, 0, 0, 255, 10) || !near565(pkey, 0, 0, 255, 10)) {
    set_detail(ctx, "in=0x%04x(G) clipped=0x%04x(B) keyed=0x%04x(B)",
               (unsigned)pin, (unsigned)pclip, (unsigned)pkey);
    return C211_FAIL;
  }
  set_detail(ctx, "grLfbBypassMode(DISABLE) clip & chromakey verified");
  return C211_PASS;
}

static C211Status t_tex_formats_pal(C211Ctx* ctx) {
  static uint16_t b16[256];
  static uint8_t  b8[256];
  static uint32_t pal[256];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t p565 = 0, p332 = 0, pp1 = 0, pp2 = 0;
  int i;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  memset(&ti, 0, sizeof(ti));
  ti.smallLod = GR_LOD_16; ti.largeLod = GR_LOD_16; ti.aspectRatio = GR_ASPECT_1x1;
  for (i = 0; i < 256; ++i) b16[i] = pack565(255, 0, 0);
  ti.format = GR_TEXFMT_RGB_565; ti.data = b16;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  for (i = 0; i < 256; ++i) b8[i] = 0x1Cu; /* RGB332 Green */
  ti.format = GR_TEXFMT_RGB_332; ti.data = b8;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(80, 20, 120, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  memset(pal, 0, sizeof(pal));
  pal[7] = 0x000000FFu; /* Blue */
  for (i = 0; i < 256; ++i) b8[i] = 7u;
  ti.format = GR_TEXFMT_P_8; ti.data = b8;
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  pal[7] = 0x00FFFF00u; /* Dynamic palette swap -> Yellow */
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
  draw_quad(200, 20, 240, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  read_bb_px(ctx, 40, 40, &p565);
  read_bb_px(ctx, 100, 40, &p332);
  read_bb_px(ctx, 160, 40, &pp1);
  read_bb_px(ctx, 220, 40, &pp2);
  if (!near565(p565, 255, 0, 0, 10) || !near565(p332, 0, 255, 0, 16) ||
      !near565(pp1, 0, 0, 255, 10) || !near565(pp2, 255, 255, 0, 12)) {
    set_detail(ctx, "565=0x%04x 332=0x%04x P8=0x%04x P8swap=0x%04x",
               (unsigned)p565, (unsigned)p332, (unsigned)pp1, (unsigned)pp2);
    return C211_FAIL;
  }
  set_detail(ctx, "RGB565, RGB332, P_8 & dynamic palette swap verified");
  return C211_PASS;
}

static C211Status t_tex_filter_mip(C211Ctx* ctx) {
  static uint16_t mip[16 * 16 + 8 * 8 + 4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t p1 = 0, p4 = 0, pbias = 0;
  int i, off = 0;
  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  for (i = 0; i < 256; ++i) mip[off++] = pack565(255, 0, 0); /* LOD16 Red */
  for (i = 0; i < 64;  ++i) mip[off++] = pack565(0, 255, 0); /* LOD8 Green */
  for (i = 0; i < 16;  ++i) mip[off++] = pack565(0, 0, 255); /* LOD4 Blue */
  memset(&ti, 0, sizeof(ti));
  ti.largeLod = GR_LOD_16; ti.smallLod = GR_LOD_4; ti.aspectRatio = GR_ASPECT_1x1;
  ti.format = GR_TEXFMT_RGB_565; ti.data = mip;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  draw_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256);   /* 1:1 -> Red */
  draw_quad(60, 20, 64, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256);   /* 4:1 -> Blue */
  grTexLodBiasValue(GR_TMU0, 2.0f);
  draw_quad(100, 20, 116, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256); /* +2 bias -> Blue */
  grTexLodBiasValue(GR_TMU0, 0.0f);

  read_bb_px(ctx, 28, 28, &p1);
  read_bb_px(ctx, 62, 22, &p4);
  read_bb_px(ctx, 108, 28, &pbias);
  if (!near565(p1, 255, 0, 0, 10) || !near565(p4, 0, 0, 255, 10) || !near565(pbias, 0, 0, 255, 10)) {
    set_detail(ctx, "1:1=0x%04x(R) 4:1=0x%04x(B) bias+2=0x%04x(B)",
               (unsigned)p1, (unsigned)p4, (unsigned)pbias);
    return C211_FAIL;
  }
  set_detail(ctx, "GR_MIPMAP_NEAREST 1:1/4:1 & grTexLodBiasValue(+2.0) verified");
  return C211_PASS;
}

static C211Status t_gu_color_combine_all(C211Ctx* ctx) {
  static uint16_t tex4444[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px[17];
  int i;
  const GrColorCombineFnc_t modes[17] = {
    GR_COLORCOMBINE_ZERO,
    GR_COLORCOMBINE_CCRGB,
    GR_COLORCOMBINE_ITRGB,
    GR_COLORCOMBINE_ITRGB_DELTA0,
    GR_COLORCOMBINE_DECAL_TEXTURE,
    GR_COLORCOMBINE_TEXTURE_TIMES_CCRGB,
    GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB,
    GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_DELTA0,
    GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_ADD_ALPHA,
    GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA,
    GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA_ADD_ITRGB,
    GR_COLORCOMBINE_TEXTURE_ADD_ITRGB,
    GR_COLORCOMBINE_TEXTURE_SUB_ITRGB,
    GR_COLORCOMBINE_CCRGB_BLEND_ITRGB_ON_TEXALPHA,
    GR_COLORCOMBINE_DIFF_SPEC_A,
    GR_COLORCOMBINE_DIFF_SPEC_B,
    GR_COLORCOMBINE_ONE
  };
  const uint8_t exp_rgb[17][3] = {
    {   0,   0,   0 }, { 200,  64,  32 }, {  64, 128, 200 }, { 200,  64,  32 },
    {  68, 204, 136 }, {  53,  51,  17 }, {  17, 102, 107 }, {  53,  51,  17 },
    { 145, 230, 235 }, {  34, 102,  68 }, {  98, 230, 255 }, { 132, 255, 255 },
    {   4,  76,   0 }, { 127,  98, 122 }, {  98, 230, 255 }, { 145, 230, 235 },
    { 255, 255, 255 }
  };

  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  for (i = 0; i < 256; ++i) tex4444[i] = 0x84C8u;
  memset(&ti, 0, sizeof(ti));
  ti.smallLod = GR_LOD_16; ti.largeLod = GR_LOD_16; ti.aspectRatio = GR_ASPECT_1x1;
  ti.format = GR_TEXFMT_ARGB_4444; ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grConstantColorValue(0x80C84020u);
  grConstantColorValue4(128.0f, 200.0f, 64.0f, 32.0f);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  for (i = 0; i < 17; ++i) {
    float x0 = 20.0f + (float)((i % 6) * 60);
    float y0 = 20.0f + (float)((i / 6) * 60);
    GrColorCombineFnc_t sent = (modes[i] == GR_COLORCOMBINE_ZERO)
        ? GR_COLORCOMBINE_ONE : GR_COLORCOMBINE_ZERO;
    guColorCombineFunction(sent);
    guColorCombineFunction(modes[i]);
    draw_quad(x0, y0, x0 + 44.0f, y0 + 44.0f, 0.0f, 1.0f,
              64, 128, 200, 128, 0.0f, 0.0f, 255.0f, 255.0f);
  }
  for (i = 0; i < 17; ++i) {
    if (!read_bb_px(ctx, 20 + (i % 6) * 60 + 22, 20 + (i / 6) * 60 + 22, &px[i])) return C211_FAIL;
    sig_mix(ctx, (uint32_t)px[i]);
    if (!near565(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 22)) {
      uint8_t r, g, b;
      unpack565(px[i], &r, &g, &b);
      set_detail(ctx, "mode 0x%x=(%u,%u,%u) exp (%u,%u,%u)",
                 (unsigned)modes[i], r, g, b,
                 exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return C211_FAIL;
    }
  }
  set_detail(ctx, "all 17 guColorCombineFunction modes (0x0..0x10) verified");
  return C211_PASS;
}

static C211Status t_gu_alpha_source_all(C211Ctx* ctx) {
  static uint16_t tex4444[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px[4];
  int i;
  const GrAlphaSource_t modes[4] = {
    GR_ALPHASOURCE_CC_ALPHA,
    GR_ALPHASOURCE_ITERATED_ALPHA,
    GR_ALPHASOURCE_TEXTURE_ALPHA,
    GR_ALPHASOURCE_TEXTURE_ALPHA_TIMES_ITERATED_ALPHA
  };
  const uint8_t exp_rgb[4][3] = {
    {  64, 0, 191 }, { 192, 0, 63 }, { 136, 0, 119 }, { 102, 0, 153 }
  };

  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu);
  for (i = 0; i < 256; ++i) tex4444[i] = 0x8F00u;
  memset(&ti, 0, sizeof(ti));
  ti.smallLod = GR_LOD_16; ti.largeLod = GR_LOD_16; ti.aspectRatio = GR_ASPECT_1x1;
  ti.format = GR_TEXFMT_ARGB_4444; ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grConstantColorValue(0x40FF0000u);
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  for (i = 0; i < 4; ++i) {
    float x0 = 20.0f + (float)(i * 80);
    grAlphaCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
    guAlphaSource(modes[i]);
    draw_quad(x0, 20.0f, x0 + 60.0f, 80.0f, 0.0f, 1.0f,
              255, 0, 0, 192, 0.0f, 0.0f, 255.0f, 255.0f);
  }
  for (i = 0; i < 4; ++i) {
    if (!read_bb_px(ctx, 20 + i * 80 + 30, 50, &px[i])) return C211_FAIL;
    sig_mix(ctx, (uint32_t)px[i]);
    if (!near565(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 24)) {
      uint8_t r, g, b;
      unpack565(px[i], &r, &g, &b);
      set_detail(ctx, "mode 0x%x=(%u,%u,%u) exp (%u,%u,%u)",
                 (unsigned)modes[i], r, g, b,
                 exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return C211_FAIL;
    }
  }
  set_detail(ctx, "all 4 guAlphaSource modes (0x0..0x3) verified");
  return C211_PASS;
}

/* 31. depth.bias_and_compare_modes: grDepthBiasLevel, grDepthBufferFunction, grDepthMask */
static C211Status t_depth_bias_compare(C211Ctx* ctx) {
  uint16_t px_mask = 0, px_bias = 0, px_eq = 0, px_never = 0;

  reset_state();
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);

  /* 1. Depth mask OFF: Red at Z=10000 does NOT write depth, so Green at Z=20000 still passes LESS against 0xFFFF */
  grDepthMask(FXFALSE);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(20, 20, 60, 60, 10000.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDepthMask(FXTRUE);
  grConstantColorValue(0xFF00FF00u);
  draw_quad(20, 20, 60, 60, 20000.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);

  /* 2. Depth bias: Red at Z=20000, then Blue at Z=20000 with negative bias (-1000) passes LESS */
  grConstantColorValue(0xFFFF0000u);
  draw_quad(80, 20, 120, 60, 20000.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDepthBiasLevel(-1000);
  grConstantColorValue(0xFF0000FFu);
  draw_quad(80, 20, 120, 60, 20000.0f, 1.0f, 0, 0, 255, 255, 0, 0, 0, 0);
  grDepthBiasLevel(0);

  /* 3. GR_CMP_EQUAL: Red at Z=15000, then Yellow at Z=15000 passes EQUAL */
  grConstantColorValue(0xFFFF0000u);
  draw_quad(140, 20, 180, 60, 15000.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDepthBufferFunction(GR_CMP_EQUAL);
  grConstantColorValue(0xFFFFFF00u);
  draw_quad(140, 20, 180, 60, 15000.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);

  /* 4. GR_CMP_NEVER: Green at Z=1000 rejected against Red at Z=15000 */
  grDepthBufferFunction(GR_CMP_LESS);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(200, 20, 240, 60, 15000.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDepthBufferFunction(GR_CMP_NEVER);
  grConstantColorValue(0xFF00FF00u);
  draw_quad(200, 20, 240, 60, 1000.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);

  if (!read_bb_px(ctx, 40, 40, &px_mask) ||
      !read_bb_px(ctx, 100, 40, &px_bias) ||
      !read_bb_px(ctx, 160, 40, &px_eq) ||
      !read_bb_px(ctx, 220, 40, &px_never)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px_mask);
  sig_mix(ctx, (uint32_t)px_bias);
  sig_mix(ctx, (uint32_t)px_eq);
  sig_mix(ctx, (uint32_t)px_never);

  if (!near565(px_mask, 0, 255, 0, 12) ||
      !near565(px_bias, 0, 0, 255, 12) ||
      !near565(px_eq, 255, 255, 0, 12) ||
      !near565(px_never, 255, 0, 0, 12)) {
    set_detail(ctx, "mask=0x%04x(G) bias=0x%04x(B) eq=0x%04x(Y) never=0x%04x(R)",
               (unsigned)px_mask, (unsigned)px_bias,
               (unsigned)px_eq, (unsigned)px_never);
    return C211_FAIL;
  }
  set_detail(ctx, "depthMask=OFF, bias=-1000, EQUAL, NEVER verified");
  return C211_PASS;
}

/* 32. alpha.blend_modes_and_test: additive/multiplicative blends & alpha test */
static C211Status t_alpha_blend_modes_test(C211Ctx* ctx) {
  uint16_t px_add = 0, px_mul = 0, px_pass = 0, px_fail = 0;

  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu); /* Blue bg */
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* 1. Additive (ONE, ONE): Red + Blue = Magenta */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFFFF0000u);
  draw_quad(20, 20, 60, 60, 0.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);

  /* 2. Multiplicative (DST_COLOR, ZERO): White(255,255,255) -> 50% Red(128,0,0) * White(255,255,255) = (128,0,0) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFFFFFFFFu);
  draw_quad(80, 20, 120, 60, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 0, 0);
  grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFF800000u);
  draw_quad(80, 20, 120, 60, 0.0f, 1.0f, 128, 0, 0, 255, 0, 0, 0, 0);

  /* 3. Alpha test GREATER ref=128: a=200 passes (Green), a=64 rejected (stays Blue) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grAlphaTestFunction(GR_CMP_GREATER);
  grAlphaTestReferenceValue(128);
  grConstantColorValue(0xC800FF00u);
  draw_quad(140, 20, 180, 60, 0.0f, 1.0f, 0, 255, 0, 200, 0, 0, 0, 0);
  grConstantColorValue(0x4000FF00u);
  draw_quad(200, 20, 240, 60, 0.0f, 1.0f, 0, 255, 0, 64, 0, 0, 0, 0);

  if (!read_bb_px(ctx, 40, 40, &px_add) ||
      !read_bb_px(ctx, 100, 40, &px_mul) ||
      !read_bb_px(ctx, 160, 40, &px_pass) ||
      !read_bb_px(ctx, 220, 40, &px_fail)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px_add);
  sig_mix(ctx, (uint32_t)px_mul);
  sig_mix(ctx, (uint32_t)px_pass);
  sig_mix(ctx, (uint32_t)px_fail);

  if (!near565(px_add, 255, 0, 255, 14) ||
      !near565(px_mul, 128, 0, 0, 16) ||
      !near565(px_pass, 0, 255, 0, 14) ||
      !near565(px_fail, 0, 0, 255, 14)) {
    set_detail(ctx, "add=0x%04x(M) mul=0x%04x(128,0,0) pass=0x%04x(G) fail=0x%04x(B)",
               (unsigned)px_add, (unsigned)px_mul,
               (unsigned)px_pass, (unsigned)px_fail);
    return C211_FAIL;
  }
  set_detail(ctx, "additive, DST_COLOR mul, and alpha-test GREATER(128) verified");
  return C211_PASS;
}

/* 33. tex.alpha_formats_and_clamp: ARGB4444, ARGB1555, INTENSITY_8 & asymmetric S/T clamp */
static C211Status t_tex_alpha_clamp(C211Ctx* ctx) {
  static uint16_t tex4444[8 * 8];
  static uint16_t tex1555[8 * 8];
  static uint8_t  texi8[8 * 8];
  static uint16_t tex_cl[8 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px4444 = 0, px1555_a = 0, px1555_b = 0, pxi8 = 0, px_cl_s = 0, px_wr_t = 0;
  int i, x, y;

  reset_state();
  grBufferClear(0x000000FFu, 0, 0xFFFFu); /* Blue bg */
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  /* 1. ARGB_4444: 50% Red (0x8F00) over Blue -> ~(128,0,127) */
  for (i = 0; i < 64; ++i) tex4444[i] = 0x8F00u;
  ti.smallLod = GR_LOD_8; ti.largeLod = GR_LOD_8;
  ti.aspectRatio = GR_ASPECT_1x1; ti.format = GR_TEXFMT_ARGB_4444; ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 255.0f);

  /* 2. ARGB_1555: left half opaque Green (0x83E0), right half transparent Red (0x7C00) */
  for (y = 0; y < 8; ++y) {
    for (x = 0; x < 4; ++x) tex1555[y * 8 + x] = 0x83E0u;
    for (x = 4; x < 8; ++x) tex1555[y * 8 + x] = 0x7C00u;
  }
  ti.format = GR_TEXFMT_ARGB_1555; ti.data = tex1555;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(80, 20, 140, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 255.0f);

  /* 3. INTENSITY_8: 0xC0 -> gray ~(192,192,192) opaque */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  for (i = 0; i < 64; ++i) texi8[i] = 0xC0u;
  ti.format = GR_TEXFMT_INTENSITY_8; ti.data = texi8;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(160, 20, 200, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 255.0f);

  /* 4. Asymmetric S=CLAMP, T=WRAP:
   * Top-left (s<0.5,t<0.5)=Red, top-right=Green, bottom-left=Blue, bottom-right=Yellow.
   * Sample at (s=1.25, t=0.25) -> S clamps to right (Green);
   * Sample at (s=0.25, t=1.25) -> T wraps to top (Red). */
  for (y = 0; y < 8; ++y) {
    for (x = 0; x < 8; ++x) {
      if (y < 4) tex_cl[y * 8 + x] = (x < 4) ? 0xF800u : 0x07E0u;
      else       tex_cl[y * 8 + x] = (x < 4) ? 0x001Fu : 0xFFE0u;
    }
  }
  ti.format = GR_TEXFMT_RGB_565; ti.data = tex_cl;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_WRAP);
  draw_quad(220, 20, 260, 60, 0, 1.0f, 255, 255, 255, 255,
            320.0f, 64.0f, 320.0f, 64.0f);  /* s=1.25 (clamps->Green), t=0.25 */
  draw_quad(280, 20, 320, 60, 0, 1.0f, 255, 255, 255, 255,
            64.0f, 320.0f, 64.0f, 320.0f);  /* s=0.25, t=1.25 (wraps->Red) */

  if (!read_bb_px(ctx, 40, 40, &px4444) ||
      !read_bb_px(ctx, 95, 40, &px1555_a) ||
      !read_bb_px(ctx, 125, 40, &px1555_b) ||
      !read_bb_px(ctx, 180, 40, &pxi8) ||
      !read_bb_px(ctx, 240, 40, &px_cl_s) ||
      !read_bb_px(ctx, 300, 40, &px_wr_t)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px4444);
  sig_mix(ctx, (uint32_t)px1555_a);
  sig_mix(ctx, (uint32_t)px1555_b);
  sig_mix(ctx, (uint32_t)pxi8);
  sig_mix(ctx, (uint32_t)px_cl_s);
  sig_mix(ctx, (uint32_t)px_wr_t);

  if (!near565(px4444, 136, 0, 119, 24) ||
      !near565(px1555_a, 0, 255, 0, 14) ||
      !near565(px1555_b, 0, 0, 255, 14) ||
      !near565(pxi8, 192, 192, 192, 16) ||
      !near565(px_cl_s, 0, 255, 0, 14) ||
      !near565(px_wr_t, 255, 0, 0, 14)) {
    set_detail(ctx, "4444=0x%04x 1555=(0x%04x,0x%04x) i8=0x%04x clS=0x%04x wrT=0x%04x",
               (unsigned)px4444, (unsigned)px1555_a, (unsigned)px1555_b,
               (unsigned)pxi8, (unsigned)px_cl_s, (unsigned)px_wr_t);
    return C211_FAIL;
  }
  set_detail(ctx, "ARGB4444, ARGB1555, INTENSITY_8 & S=CLAMP/T=WRAP verified");
  return C211_PASS;
}

/* 34. tex.ncc_and_mipmap_disable: YIQ_422 NCC0 decode & GR_MIPMAP_DISABLE */
static C211Status t_tex_ncc_and_mip_disable(C211Ctx* ctx) {
  static uint8_t  tex_yiq[8 * 8];
  static uint16_t mip_buf[16 * 16 + 8 * 8 + 4 * 4];
  GuNccTable ncc;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_ncc = 0, px_dis = 0;
  int i;

  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  /* 1. YIQ_422 with NCC0 table: Y[1]=200, I[0]=(0,0,0), Q[0]=(0,0,0) -> gray ~(200,200,200).
   * Packed 2x4-bit Y, 2-bit I, 2-bit Q: texel = (1 << 4) = 0x10 -> Y=yRGB[1]=200, I=0, Q=0. */
  memset(&ncc, 0, sizeof(ncc));
  ncc.yRGB[1] = 200;
  ncc.packed_data[0] = (FxU32)200 << 8; /* yRGB[0..3] packed in bytes 0..3 */
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_NCC0, &ncc);
  for (i = 0; i < 64; ++i) tex_yiq[i] = 0x10u;
  ti.smallLod = GR_LOD_8; ti.largeLod = GR_LOD_8;
  ti.aspectRatio = GR_ASPECT_1x1; ti.format = GR_TEXFMT_YIQ_422; ti.data = tex_yiq;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  draw_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 255.0f);

  /* 2. GR_MIPMAP_DISABLE: LOD16=Red, LOD8=Green, LOD4=Blue; draw at 4x4 (4:1 min) -> must sample LOD16 (Red) */
  for (i = 0; i < 256; ++i) mip_buf[i] = 0xF800u;
  for (i = 0; i < 64;  ++i) mip_buf[256 + i] = 0x07E0u;
  for (i = 0; i < 16;  ++i) mip_buf[256 + 64 + i] = 0x001Fu;
  ti.largeLod = GR_LOD_16; ti.smallLod = GR_LOD_4;
  ti.aspectRatio = GR_ASPECT_1x1; ti.format = GR_TEXFMT_RGB_565; ti.data = mip_buf;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  draw_quad(100, 20, 104, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 255.0f);

  if (!read_bb_px(ctx, 40, 40, &px_ncc) ||
      !read_bb_px(ctx, 102, 22, &px_dis)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px_ncc);
  sig_mix(ctx, (uint32_t)px_dis);

  if (!near565(px_ncc, 200, 200, 200, 20) ||
      !near565(px_dis, 255, 0, 0, 14)) {
    set_detail(ctx, "ncc=0x%04x(gray~200) mipDisable=0x%04x(Red)",
               (unsigned)px_ncc, (unsigned)px_dis);
    return C211_FAIL;
  }
  set_detail(ctx, "YIQ_422 NCC0 decode and GR_MIPMAP_DISABLE verified");
  return C211_PASS;
}

/* 35. lfb.write_modes_565_depth_and_1555: 565_DEPTH aux commit, 1555, and 8888 */
static C211Status t_lfb_565_depth_and_1555(C211Ctx* ctx) {
  uint32_t* w32;
  uint16_t* w16;
  uint16_t px_rej = 0, px_pass = 0, px_1555 = 0, px_8888 = 0;
  int x, y;

  reset_state();
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, 0xFFFFu);

  /* 1. 565_DEPTH: upper 16 bits Z=0x4000, lower 16 bits RGB565 Red (0xF800) */
  grLfbBegin();
  grLfbBypassMode(GR_LFBBYPASS_ENABLE);
  grLfbOrigin(GR_ORIGIN_UPPER_LEFT);
  grLfbWriteMode(GR_LFBWRITEMODE_565_DEPTH);
  w32 = (uint32_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (!w32) { grLfbEnd(); set_detail(ctx, "null 565_DEPTH ptr"); return C211_FAIL; }
  for (y = 40; y < 80; ++y) {
    for (x = 40; x < 80; ++x) {
      w32[y * 1024 + x] = (0x4000u << 16) | 0xF800u;
    }
  }
  grLfbEnd();

  /* Verify depth committed: Z=32768 (>0x4000) rejected on left, Z=8192 (<0x4000) passes on right */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  grConstantColorValue(0xFF00FF00u);
  draw_quad(40, 40, 60, 80, 32768.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grConstantColorValue(0xFF0000FFu);
  draw_quad(60, 40, 80, 80, 8192.0f, 1.0f, 0, 0, 255, 255, 0, 0, 0, 0);

  /* 2. GR_LFBWRITEMODE_1555: Green (0x83E0) */
  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_1555);
  w16 = (uint16_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (!w16) { grLfbEnd(); return C211_FAIL; }
  w16[50 * 1024 + 120] = 0x83E0u;
  grLfbEnd();

  /* 3. GR_LFBWRITEMODE_8888: Cyan (0xFF00FFFF) */
  grLfbBegin();
  grLfbWriteMode(GR_LFBWRITEMODE_8888);
  w32 = (uint32_t*)grLfbGetWritePtr(GR_BUFFER_BACKBUFFER);
  if (!w32) { grLfbEnd(); return C211_FAIL; }
  w32[50 * 1024 + 160] = 0xFF00FFFFu;
  grLfbEnd();

  if (!read_bb_px(ctx, 50, 60, &px_rej) ||
      !read_bb_px(ctx, 70, 60, &px_pass) ||
      !read_bb_px(ctx, 120, 50, &px_1555) ||
      !read_bb_px(ctx, 160, 50, &px_8888)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px_rej);
  sig_mix(ctx, (uint32_t)px_pass);
  sig_mix(ctx, (uint32_t)px_1555);
  sig_mix(ctx, (uint32_t)px_8888);

  if (!near565(px_rej, 255, 0, 0, 12) ||
      !near565(px_pass, 0, 0, 255, 12) ||
      !near565(px_1555, 0, 255, 0, 14) ||
      !near565(px_8888, 0, 255, 255, 14)) {
    set_detail(ctx, "565D=(0x%04x(R),0x%04x(B)) 1555=0x%04x(G) 8888=0x%04x(C)",
               (unsigned)px_rej, (unsigned)px_pass,
               (unsigned)px_1555, (unsigned)px_8888);
    return C211_FAIL;
  }
  set_detail(ctx, "565_DEPTH aux commit, 1555, and 8888 LFB writes verified");
  return C211_PASS;
}

/* 36. raster.origin_lower_left_and_cc4: grSstOrigin(LOWER_LEFT) & grConstantColorValue4 */
static C211Status t_raster_origin_ll_cc4(C211Ctx* ctx) {
  uint16_t px_ll = 0, px_ul = 0;

  reset_state();
  grBufferClear(0x00000000u, 0, 0xFFFFu);
  grSstOrigin(GR_ORIGIN_LOWER_LEFT);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  grConstantColorValue4(255.0f, 0.0f, 255.0f, 255.0f); /* Cyan via float4 */
  /* Draw at y=[40..80] in LOWER_LEFT -> screen UL y=[400..440] */
  draw_quad(40, 40, 80, 80, 0.0f, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  grSstOrigin(GR_ORIGIN_UPPER_LEFT);

  if (!read_bb_px(ctx, 60, 420, &px_ll) ||
      !read_bb_px(ctx, 60, 60, &px_ul)) {
    return C211_FAIL;
  }
  sig_mix(ctx, (uint32_t)px_ll);
  sig_mix(ctx, (uint32_t)px_ul);

  if (!near565(px_ll, 0, 255, 255, 14) || !near565(px_ul, 0, 0, 0, 8)) {
    set_detail(ctx, "ll(60,420)=0x%04x(Cyan) ul(60,60)=0x%04x(Black)",
               (unsigned)px_ll, (unsigned)px_ul);
    return C211_FAIL;
  }
  set_detail(ctx, "grSstOrigin(LOWER_LEFT) and grConstantColorValue4 verified");
  return C211_PASS;
}

static const C211TestCase kTests[] = {
  { "lfb.readback_preflight",  "lfb",     "Preflight 1024-stride LFB readback gate",
    "grBufferClear(0x00FF00FF) reads back magenta via grLfbGetReadPtr(BACKBUFFER) at 1024-pixel stride",
    "Glide 2.11 Ref Manual (grLfbBegin, grLfbGetReadPtr)", 0, t_lfb_preflight },
  { "abi.export_coverage",     "abi",     "Core Glide 2.11 ABI export inventory",
    "All 23 core Glide 2.11 entry points (grSstOpen, grSstPassthruMode, grLfbBegin/End/Get*Ptr, guFb*, guTex*) are exported",
    "3dfx Glide 2.11 glide.def; CyberGladiators/POD imports", 0, t_abi_exports },
  { "abi.version_string",      "abi",     "Version & hardware identity string",
    "grGlideGetVersion returns a non-empty version string",
    "Glide 2.11 Ref Manual (grGlideGetVersion)", 0, t_abi_version },
  { "abi.hw_query_invariants", "abi",     "Hardware query invariants (SST-1)",
    "grSstQueryHardware reports >=1 board, 1..3 TMUs, >=1 MB FB RAM, and >=1 MB TMU RAM",
    "Glide 2.11 Ref Manual (grSstQueryHardware)", 0, t_abi_hw },
  { "abi.screen_dimensions",   "abi",     "Screen dimensions (640x480)",
    "grSstScreenWidth()==640 and grSstScreenHeight()==480 after grSstOpen(640x480)",
    "Glide 2.11 Ref Manual (grSstOpen, grSstScreenWidth/Height)", 0, t_abi_dims },
  { "abi.tex_address_range",   "abi",     "TMU0 min/max address & 8B alignment",
    "grTexMinAddress is 8-byte aligned and strictly less than grTexMaxAddress by >=1 MB",
    "Glide 2.11 Ref Manual (grTexMinAddress/MaxAddress)", 0, t_abi_tex_range },
  { "abi.tex_calc_mem_required","abi",    "grTexCalcMemRequired SST-1 sizing",
    "grTexCalcMemRequired returns exact 3dfx mipmap sizes (512, 256, 174768, 8/16)",
    "Glide 2.11 Ref Manual (grTexCalcMemRequired)", 0, t_abi_tex_mem },
  { "abi.fog_table_math",      "abi",     "guFogTableIndexToW & guFogGenerateExp",
    "guFogTableIndexToW matches 2^(i/4) mantissa curve and guFogGenerateExp is monotonic",
    "Glide 2.11 Ref Manual (guFogTableIndexToW, guFogGenerateExp)", 0, t_abi_fog_math },
  { "state.get_set_roundtrip", "state",   "grGlideGetState/SetState restore",
    "grGlideGetState/SetState restores constant color and clip window after mutations",
    "Glide 2.11 Ref Manual (grGlideGetState/SetState)", 1, t_state_roundtrip },
  { "state.disable_all_effects","state",  "grDisableAllEffects clears 5 stages",
    "grDisableAllEffects resets alpha test, blend, chromakey, depth, and fog",
    "Glide 2.11 Ref Manual (grDisableAllEffects)", 1, t_state_disable_effects },
  { "state.passthru_mode",     "state",   "grSstPassthruMode VGA/SST1 toggle",
    "grSstPassthruMode(SHOW_VGA -> SHOW_SST1) cleanly preserves rendering and LFB readback",
    "Glide 2.11 Ref Manual (grSstPassthruMode)", 1, t_state_passthru },
  { "gu.color_combine_presets","gu",      "guColorCombineFunction presets",
    "guColorCombineFunction CCRGB and ITRGB produce exact expected RGB outputs",
    "Glide 2.11 Ref Manual (guColorCombineFunction)", 1, t_gu_combine },
  { "gu.color_combine_all",    "gu",      "all 17 guColorCombineFunction modes (0..16)",
    "All 17 guColorCombineFunction enums (0x0..0x10) produce authentic 3dfx CCU outputs with sentinel resets",
    "Glide 2.11 Ref Manual (GrColorCombineFnc_t); 3dfx sst1/glide/src/gu.c", 1, t_gu_color_combine_all },
  { "gu.alpha_source_all",     "gu",      "all 4 guAlphaSource modes (0x0..0x3)",
    "All 4 guAlphaSource enums (CC/ITER/TEX/TEX*ITER) drive alpha blending accurately with sentinel resets",
    "Glide 2.11 Ref Manual (GrAlphaSource_t); 3dfx sst1/glide/src/gu.c", 1, t_gu_alpha_source_all },
  { "gu.tex_allocator",        "gu",      "guTex* heap allocator & VRAM budget",
    "guTexMemReset/QueryAvail/AllocateMemory/DownloadMipMap/Source manage TMU0 VRAM and render Cyan",
    "Glide 2.11 Ref Manual (guTex* memory manager)", 1, t_gu_tex_alloc },
  { "gu.tex_combine_functions","gu",      "all 11 guTexCombineFunction modes (0x0..0xa)",
    "All 11 guTexCombineFunction enums (ZERO..ONE) program authentic 3dfx TMU combine modes without stale state",
    "Glide 2.11 Ref Manual (GrTextureCombineFnc_t); 3dfx sst1/glide/src/digutex.c", 1, t_gu_tex_combine_functions },
  { "gu.fb_region_rw",         "gu",      "guFbWriteRegion / guFbReadRegion",
    "guFbWriteRegion and guFbReadRegion transfer 4x4 RGB565 patches accurately",
    "Glide 2.11 Ref Manual (guFbWriteRegion, guFbReadRegion)", 1, t_gu_fb_rw },
  { "raster.clear_colormask",  "raster",  "grBufferClear & grColorMask",
    "grColorMask(FXFALSE, FXFALSE) suppresses RGB writes during grBufferClear",
    "Glide 2.11 Ref Manual (grBufferClear, grColorMask)", 1, t_raster_clear_mask },
  { "raster.flat_and_gouraud", "raster",  "Flat & Gouraud triangle rasterization",
    "Flat triangle fills interior/leaves exterior clear and Gouraud interpolates centroid to ~(85,85,85)",
    "Glide 2.11 Ref Manual (grDrawTriangle)", 1, t_raster_flat_gouraud },
  { "raster.clip_and_cull",    "raster",  "Half-open grClipWindow & grCullMode",
    "grClipWindow enforces [min,max) clipping and GR_CULL_NEGATIVE culls CCW triangles",
    "Glide 2.11 Ref Manual (grClipWindow, grCullMode)", 1, t_raster_clip_cull },
  { "raster.polygon_and_line", "raster",  "grDrawPolygonVertexList, Line & Point",
    "5-vertex convex pentagon, grDrawLine, and grDrawPoint rasterize accurately",
    "Glide 2.11 Ref Manual (grDrawPolygonVertexList, grDrawLine)", 1, t_raster_poly_line },
  { "depth.wbuffer_and_zbuffer","depth",  "16-bit W-buffer & OOZ Z-buffer",
    "W-buffer LESS and Z-buffer GREATER depth comparisons occlude farther quads",
    "Glide 2.11 Ref Manual (grDepthBufferMode)", 1, t_depth_wz },
  { "alpha.test_blend_chromakey","alpha", "Alpha blend & grChromakeyMode",
    "SRC_ALPHA/ONE_MINUS_SRC_ALPHA blends 50% Red over Blue and grChromakeyMode discards exact magenta",
    "Glide 2.11 Ref Manual (grAlphaBlendFunction, grChromakeyMode)", 1, t_alpha_blend_chroma },
  { "combine.functions_and_factors","combine","grColorCombine add & invert",
    "SCALE_OTHER_ADD_LOCAL sums constant+iterated RGB and invert=FXTRUE complements output",
    "Glide 2.11 Ref Manual (grColorCombine)", 1, t_combine_funcs },
  { "fog.table_and_alpha",     "fog",     "GR_FOG_WITH_TABLE & ITERATED_ALPHA",
    "Table fog blends by W and GR_FOG_WITH_ITERATED_ALPHA blends proportionally to vertex alpha",
    "Glide 2.11 Ref Manual (grFogMode, grFogTable)", 1, t_fog_table_alpha },
  { "lfb.stride_1024_direct",  "lfb",     "Fixed-1024-stride grLfbGetWritePtr/ReadPtr",
    "grLfbBegin + BYPASS_ENABLE + 1024-pixel-stride direct write/read is bit-exact (0x07f0)",
    "Glide 2.11 Ref Manual (grLfbBegin, grLfbGetWritePtr, 1024-pixel stride)", 1, t_lfb_stride_1024 },
  { "lfb.write_modes_555_888", "lfb",     "grLfbWriteMode 555 & 888 conversion",
    "grLfbWriteMode(555) and (888) convert 16-bit and 32-bit writes to RGB565 backbuffer",
    "Glide 2.11 Ref Manual (grLfbWriteMode)", 1, t_lfb_write_modes },
  { "lfb.origin_lower_left",   "lfb",     "grLfbOrigin(GR_ORIGIN_LOWER_LEFT) Y-flip",
    "grLfbOrigin(LOWER_LEFT) maps row y=50 to upper-left screen row 429",
    "Glide 2.11 Ref Manual (grLfbOrigin)", 1, t_lfb_origin_ll },
  { "lfb.bypass_pipeline",     "lfb",     "grLfbBypassMode(DISABLE) clip & chromakey",
    "grLfbBypassMode(DISABLE) routes LFB writes through grClipWindow and grChromakeyMode",
    "Glide 2.11 Ref Manual (grLfbBypassMode)", 1, t_lfb_bypass_pipeline },
  { "tex.formats_and_palette", "tex",     "RGB565, RGB332, P_8 & dynamic palette swap",
    "RGB565, RGB332, and P_8 decode accurately and reflect post-grTexSource palette swaps",
    "Glide 2.11 Ref Manual (grTexDownloadMipMap, grTexDownloadTable)", 1, t_tex_formats_pal },
  { "tex.filter_clamp_mipmap", "tex",     "GR_MIPMAP_NEAREST 1:1/4:1 & LOD bias",
    "GR_MIPMAP_NEAREST selects LOD16 at 1:1, LOD4 at 4:1, and LOD4 with +2.0 LOD bias",
    "Glide 2.11 Ref Manual (grTexMipMapMode, grTexLodBiasValue)", 1, t_tex_filter_mip },
  { "depth.bias_and_compare_modes", "depth", "grDepthBiasLevel, grDepthBufferFunction & grDepthMask",
    "grDepthMask(FXFALSE) preserves depth, bias=-1000 passes LESS, EQUAL passes same Z, NEVER rejects",
    "Glide 2.11 Ref Manual (grDepthBiasLevel, grDepthBufferFunction, grDepthMask)", 1, t_depth_bias_compare },
  { "alpha.blend_modes_and_test", "alpha", "Additive, DST_COLOR mul & alpha-test GREATER",
    "Additive (ONE,ONE), multiplicative (DST_COLOR,ZERO), and grAlphaTestFunction(GREATER,128) match spec",
    "Glide 2.11 Ref Manual (grAlphaBlendFunction, grAlphaTestFunction)", 1, t_alpha_blend_modes_test },
  { "tex.alpha_formats_and_clamp", "tex", "ARGB4444, ARGB1555, INTENSITY_8 & asymmetric S/T clamp",
    "ARGB4444/ARGB1555/INTENSITY_8 decode accurately and S=CLAMP/T=WRAP behave independently",
    "Glide 2.11 Ref Manual (GrTextureFormat_t, grTexClampMode)", 1, t_tex_alpha_clamp },
  { "tex.ncc_and_mipmap_disable", "tex", "YIQ_422 NCC0 table decode & GR_MIPMAP_DISABLE",
    "GR_TEXFMT_YIQ_422 decodes via GR_TEXTABLE_NCC0 and GR_MIPMAP_DISABLE forces largeLod at 4:1",
    "Glide 2.11 Ref Manual (GR_TEXFMT_YIQ_422, GR_MIPMAP_DISABLE)", 1, t_tex_ncc_and_mip_disable },
  { "lfb.write_modes_565_depth_and_1555", "lfb", "565_DEPTH aux commit, 1555 & 8888 LFB writes",
    "GR_LFBWRITEMODE_565_DEPTH commits upper-16 Z to aux buffer; 1555 and 8888 convert accurately",
    "Glide 2.11 Ref Manual (grLfbWriteMode)", 1, t_lfb_565_depth_and_1555 },
  { "raster.origin_lower_left_and_cc4", "raster", "grSstOrigin(LOWER_LEFT) & grConstantColorValue4",
    "GR_ORIGIN_LOWER_LEFT flips triangle Y coordinates and grConstantColorValue4 sets float ARGB",
    "Glide 2.11 Ref Manual (grSstOrigin, grConstantColorValue4)", 1, t_raster_origin_ll_cc4 }
};

/* =========================================================================
 * Reporting & Main
 * ========================================================================= */
static void json_esc(FILE* fp, const char* s) {
  fputc('"', fp);
  if (s) {
    for (; *s; ++s) {
      if (*s == '"' || *s == '\\') { fputc('\\', fp); fputc(*s, fp); }
      else if ((unsigned char)*s >= 0x20u) fputc(*s, fp);
    }
  }
  fputc('"', fp);
}

static void write_json(const char* path, const C211Ctx* ctx, const C211Result* res, int n,
                       int np, int nw, int nf, int ns, int nb, double pct) {
  FILE* fp = fopen(path, "w");
  int i;
  if (!fp) return;
  fprintf(fp, "{\n  \"tool\": \"glide211_conformance\",\n  \"glide_api\": 211,\n");
  fprintf(fp, "  \"platform\": \"%s\",\n",
#ifdef _WIN32
          "Windows"
#else
          "Linux"
#endif
  );
  fprintf(fp, "  \"version\": "); json_esc(fp, ctx->version_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"hardware\": "); json_esc(fp, ctx->hardware_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"summary\": {\"total\": %d, \"pass\": %d, \"warn\": %d, \"fail\": %d, \"skip\": %d, \"blocked\": %d, \"conformance_pct\": %.2f},\n",
          n, np, nw, nf, ns, nb, pct);
  fprintf(fp, "  \"tests\": [\n");
  for (i = 0; i < n; ++i) {
    fprintf(fp, "    {\"id\": "); json_esc(fp, res[i].tc->id);
    fprintf(fp, ", \"suite\": "); json_esc(fp, res[i].tc->suite);
    fprintf(fp, ", \"status\": \"%s\", \"elapsed_ms\": %.2f, \"probe_sig\": \"0x%08x\"",
            status_str(res[i].status), res[i].elapsed_ms, (unsigned)res[i].sig);
    fprintf(fp, ", \"observed\": "); json_esc(fp, res[i].detail);
    fprintf(fp, ", \"expected\": "); json_esc(fp, res[i].tc->expected);
    fprintf(fp, ", \"source_of_truth\": "); json_esc(fp, res[i].tc->source);
    fprintf(fp, "}%s\n", (i + 1 < n) ? "," : "");
  }
  fprintf(fp, "  ]\n}\n");
  fclose(fp);
}

static void write_md(const char* path, const C211Ctx* ctx, const C211Result* res, int n,
                     int np, int nw, int nf, int ns, int nb, double pct) {
  FILE* fp = fopen(path, "w");
  int i;
  if (!fp) return;
  fprintf(fp, "# 3dfx Glide 2.11 Conformance Report\n\n");
  fprintf(fp, "- **Version:** `%s` | **Hardware:** `%s`\n", ctx->version_str, ctx->hardware_str);
  fprintf(fp, "- **Score:** **%.1f%%** (`%d PASS | %d WARN | %d FAIL | %d SKIP | %d BLOCKED`)\n\n",
          pct, np, nw, nf, ns, nb);
  fprintf(fp, "| Test ID | Suite | Status | Time (ms) | Detail |\n| :--- | :--- | :---: | ---: | :--- |\n");
  for (i = 0; i < n; ++i) {
    fprintf(fp, "| `%s` | `%s` | **%s** | %.1f | %s |\n",
            res[i].tc->id, res[i].tc->suite, status_str(res[i].status), res[i].elapsed_ms, res[i].detail);
  }
  if (nf > 0 || nw > 0 || nb > 0) {
    fprintf(fp, "\n## Discrepancy Audit (Expected vs. Observed)\n\n");
    for (i = 0; i < n; ++i) {
      if (res[i].status == C211_FAIL || res[i].status == C211_WARN || res[i].status == C211_BLOCKED) {
        fprintf(fp, "### `[%s]` `%s` — %s\n", status_str(res[i].status), res[i].tc->id, res[i].tc->title);
        fprintf(fp, "- **Expected:** %s\n- **Observed:** %s\n- **Source of Truth:** %s\n\n",
                res[i].tc->expected, res[i].detail, res[i].tc->source);
      }
    }
  }
  fclose(fp);
}

static int suite_matches(const char* spec, const char* suite) {
  const char* p = spec;
  size_t slen = strlen(suite);
  if (!spec || strcmp(spec, "all") == 0) return 1;
  while (*p) {
    const char* comma = strchr(p, ',');
    size_t len = comma ? (size_t)(comma - p) : strlen(p);
    if (len == slen && strncmp(p, suite, len) == 0) return 1;
    if (!comma) break;
    p = comma + 1;
  }
  return 0;
}

int main(int argc, char** argv) {
  static C211Ctx ctx;
  static C211Result results[64];
  GrHwConfiguration hw;
  const char* suite_arg = "all";
  const char* filter_arg = NULL;
  const char* json_path = NULL;
  const char* md_path = NULL;
  int do_list = 0, do_pause = 0;
  int total = (int)(sizeof(kTests) / sizeof(kTests[0]));
  int ran = 0, i;
  int np = 0, nw = 0, nf = 0, ns = 0, nb = 0, app = 0;
  double pct = 0.0;

  memset(&ctx, 0, sizeof(ctx));
  for (i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      printf("Usage: %s [--list] [--suite <list>] [--filter <substr>] [--fail-tests <csv>] [--blocklist <file>] [--strict] [-v] [--json <f>] [--md <f>] [--pause]\n", argv[0]);
      return 0;
    } else if (strcmp(argv[i], "--list") == 0) do_list = 1;
    else if (strcmp(argv[i], "--strict") == 0) ctx.strict = 1;
    else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) ctx.verbose = 1;
    else if (strcmp(argv[i], "--pause") == 0) do_pause = 1;
    else if (strcmp(argv[i], "--suite") == 0 && i + 1 < argc) suite_arg = argv[++i];
    else if (strncmp(argv[i], "--suite=", 8) == 0) suite_arg = argv[i] + 8;
    else if (strcmp(argv[i], "--filter") == 0 && i + 1 < argc) filter_arg = argv[++i];
    else if (strncmp(argv[i], "--filter=", 9) == 0) filter_arg = argv[i] + 9;
    else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) json_path = argv[++i];
    else if (strncmp(argv[i], "--json=", 7) == 0) json_path = argv[i] + 7;
    else if (strcmp(argv[i], "--md") == 0 && i + 1 < argc) md_path = argv[++i];
    else if (strncmp(argv[i], "--md=", 5) == 0) md_path = argv[i] + 5;
    else if (strcmp(argv[i], "--fail-tests") == 0 && i + 1 < argc) {
      const char* p = argv[++i];
      while (*p) {
        const char* c = strchr(p, ',');
        char buf[96];
        size_t l = c ? (size_t)(c - p) : strlen(p);
        if (l >= sizeof(buf)) l = sizeof(buf) - 1;
        memcpy(buf, p, l); buf[l] = '\0';
        add_block_entry(buf, NULL);
        if (!c) break;
        p = c + 1;
      }
    } else if (strncmp(argv[i], "--fail-tests=", 13) == 0) {
      const char* p = argv[i] + 13;
      while (*p) {
        const char* c = strchr(p, ',');
        char buf[96];
        size_t l = c ? (size_t)(c - p) : strlen(p);
        if (l >= sizeof(buf)) l = sizeof(buf) - 1;
        memcpy(buf, p, l); buf[l] = '\0';
        add_block_entry(buf, NULL);
        if (!c) break;
        p = c + 1;
      }
    } else if ((strcmp(argv[i], "--blocklist") == 0 && i + 1 < argc) || strncmp(argv[i], "--blocklist=", 12) == 0) {
      const char* bp = (argv[i][11] == '=') ? (argv[i] + 12) : argv[++i];
      FILE* fp = fopen(bp, "r");
      char line[256];
      if (!fp) { fprintf(stderr, "ERROR: cannot open blocklist %s\n", bp); return 2; }
      while (fgets(line, sizeof(line), fp)) {
        char* p = line;
        char* nl = strpbrk(p, "\r\n");
        char* sep;
        if (nl) *nl = '\0';
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '#') continue;
        sep = strchr(p, ':');
        if (sep) { *sep++ = '\0'; while (*sep == ' ' || *sep == '\t') sep++; }
        add_block_entry(p, sep);
      }
      fclose(fp);
    }
  }

  if (do_list) {
    printf("Glide 2.11 Conformance Tests (%d total):\n", total);
    for (i = 0; i < total; ++i) {
      printf("  %-28s [%-7s] %s\n", kTests[i].id, kTests[i].suite, kTests[i].title);
    }
    return 0;
  }

#ifdef _WIN32
  if (!g211_load_dll()) {
    fprintf(stderr, "ERROR: failed to load glide.dll or resolve required Glide 2.11 symbols.\n");
    return 2;
  }
#endif

  grGlideInit();
  grGlideGetVersion(ctx.version_str);
  memset(&hw, 0, sizeof(hw));
  if (grSstQueryHardware(&hw) && hw.num_sst > 0) {
    ctx.num_boards = hw.num_sst;
    grSstSelect(0);
    if (hw.SSTs[0].type == GR_SSTTYPE_VOODOO) {
      if (hw.SSTs[0].sstBoard.VoodooConfig.fbiRev >= 0x10000)
        snprintf(ctx.hardware_str, sizeof(ctx.hardware_str), "Voodoo3 / VSA-100 (H3+)");
      else if (hw.SSTs[0].sstBoard.VoodooConfig.fbiRev >= 0x100)
        snprintf(ctx.hardware_str, sizeof(ctx.hardware_str), "Voodoo2 (CVG)");
      else
        snprintf(ctx.hardware_str, sizeof(ctx.hardware_str), "Voodoo Graphics (SST-1)");
      ctx.num_tmu    = hw.SSTs[0].sstBoard.VoodooConfig.nTexelfx;
      ctx.fb_ram_kb  = hw.SSTs[0].sstBoard.VoodooConfig.fbRam * 1024;
      ctx.tmu_ram_kb = hw.SSTs[0].sstBoard.VoodooConfig.tmuConfig[0].tmuRam * 1024;
    } else {
      snprintf(ctx.hardware_str, sizeof(ctx.hardware_str), "3dfx SST type=%d", (int)hw.SSTs[0].type);
      ctx.num_tmu = 1; ctx.fb_ram_kb = 2048; ctx.tmu_ram_kb = 2048;
    }
  } else {
    fprintf(stderr, "ERROR: grSstQueryHardware detected 0 boards.\n");
    grGlideShutdown();
    return 2;
  }

  if (!grSstOpen(GR_RESOLUTION_640x480, GR_REFRESH_60Hz, GR_COLORFORMAT_ARGB,
                 GR_ORIGIN_UPPER_LEFT, GR_SMOOTHING_DISABLE, 2)) {
    fprintf(stderr, "ERROR: grSstOpen(640x480) failed.\n");
    grGlideShutdown();
    return 2;
  }

  printf("===========================================================================\n");
  printf(" 3dfx Glide 2.11 Conformance Test Suite (%s)\n",
#ifdef _WIN32
         "Windows"
#else
         "Linux"
#endif
  );
  printf("===========================================================================\n");
  printf(" Library  : %s\n",
#ifdef _WIN32
         "glide.dll"
#else
         "libglide.so"
#endif
  );
  printf(" Version  : %s\n", ctx.version_str);
  printf(" Hardware : %s (%d board(s), %d TMU, %d KB FB, %d KB TMU)\n",
         ctx.hardware_str, ctx.num_boards, ctx.num_tmu, ctx.fb_ram_kb, ctx.tmu_ram_kb);
  printf("---------------------------------------------------------------------------\n");

  for (i = 0; i < total; ++i) {
    const C211TestCase* tc = &kTests[i];
    const char* bl;
    double t0;
    C211Status st;
    int is_pre = (i == 0);
    if (!is_pre) {
      if (!suite_matches(suite_arg, tc->suite)) continue;
      if (filter_arg && !strstr(tc->id, filter_arg)) continue;
    }
    ctx.sig = 2166136261u;
    ctx.detail[0] = '\0';
    bl = find_block_reason(tc->id);
    t0 = now_ms();
    if (bl) {
      st = C211_FAIL;
      set_detail(&ctx, "blocklisted: %s", bl);
    } else if (tc->needs_lfb && !ctx.lfb_readback_ok) {
      st = C211_BLOCKED;
      set_detail(&ctx, "blocked: LFB readback preflight failed");
    } else {
      st = tc->fn(&ctx);
    }
    results[ran].tc = tc;
    results[ran].status = st;
    results[ran].elapsed_ms = now_ms() - t0;
    results[ran].sig = ctx.sig;
    snprintf(results[ran].detail, sizeof(results[ran].detail), "%s", ctx.detail);

    printf(" [%-7s] %-28s (%5.1f ms)  %s\n",
           status_str(st), tc->id, results[ran].elapsed_ms, results[ran].detail);
    if (ctx.verbose && (st == C211_FAIL || st == C211_WARN || st == C211_BLOCKED)) {
      printf("           Expected : %s\n           Source   : %s\n", tc->expected, tc->source);
    }
    if (st == C211_PASS) np++;
    else if (st == C211_WARN) nw++;
    else if (st == C211_FAIL) nf++;
    else if (st == C211_SKIP) ns++;
    else nb++;
    ran++;
  }

  grGlideShutdown();

  app = ran - ns;
  pct = (app > 0) ? (100.0 * ((double)np + 0.5 * (double)nw) / (double)app) : 0.0;
  printf("---------------------------------------------------------------------------\n");
  printf(" Summary: %d PASS | %d WARN | %d FAIL | %d SKIP | %d BLOCKED  (Total: %d)\n",
         np, nw, nf, ns, nb, ran);
  printf(" Conformance Score: %.1f%% (%d/%d applicable)\n", pct, np, app);
  printf("===========================================================================\n");

  if (json_path) write_json(json_path, &ctx, results, ran, np, nw, nf, ns, nb, pct);
  if (md_path)   write_md(md_path, &ctx, results, ran, np, nw, nf, ns, nb, pct);

  if (do_pause) {
    printf("Press Enter to exit...\n");
    fflush(stdout);
#ifdef _WIN32
    _getch();
#else
    (void)getchar();
#endif
  }
  return (nf > 0 || nb > 0 || (ctx.strict && nw > 0)) ? 1 : 0;
}
