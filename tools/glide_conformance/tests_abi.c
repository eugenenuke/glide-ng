/*
 * tests_abi.c - ABI, hardware query, memory math, state & lifecycle tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

/* 1. Version & identity strings */
static ConfStatus test_abi_version_string(ConfContext* ctx) {
  if (ctx->caps.version_str[0] == '\0') {
    conf_set_detail(ctx, "version string is empty");
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "ver='%s' hw='%s' renderer='%s'",
                  ctx->caps.version_str,
                  ctx->caps.hardware_str[0] ? ctx->caps.hardware_str : "-",
                  ctx->caps.renderer_str[0] ? ctx->caps.renderer_str : "-");
  return CONF_PASS;
}

/* 2. Hardware query invariants */
static ConfStatus test_abi_hw_query_invariants(ConfContext* ctx) {
  if (ctx->caps.num_boards < 1) {
    conf_set_detail(ctx, "num_boards=%d (< 1)", ctx->caps.num_boards);
    return CONF_FAIL;
  }
  if (ctx->caps.num_tmu < 1 || ctx->caps.num_tmu > 4) {
    conf_set_detail(ctx, "num_tmu=%d (expected 1..4)", ctx->caps.num_tmu);
    return CONF_FAIL;
  }
  if (ctx->caps.fb_ram_kb < 1024 || ctx->caps.tmu_ram_kb < 1024) {
    conf_set_detail(ctx, "fb_ram=%d KB, tmu_ram=%d KB (expected >= 1024 KB)",
                    ctx->caps.fb_ram_kb, ctx->caps.tmu_ram_kb);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "boards=%d tmus=%d fb=%dKB tmu=%dKB maxTex=%d",
                  ctx->caps.num_boards, ctx->caps.num_tmu,
                  ctx->caps.fb_ram_kb, ctx->caps.tmu_ram_kb,
                  ctx->caps.max_tex_size);
  return CONF_PASS;
}

/* 3. Screen dimensions after grSstWinOpen(640x480) */
static ConfStatus test_abi_screen_dimensions(ConfContext* ctx) {
#if GLIDE_VERSION == 3
  FxI32 vp[4] = {0, 0, 0, 0};
  if (grGet(GR_VIEWPORT, sizeof(vp), vp) == 0) {
    conf_set_detail(ctx, "grGet(GR_VIEWPORT) returned 0");
    return CONF_FAIL;
  }
  if (vp[2] != 640 || vp[3] != 480) {
    conf_set_detail(ctx, "GR_VIEWPORT=%dx%d (expected 640x480)", (int)vp[2], (int)vp[3]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_VIEWPORT=(%d,%d,%d,%d)", (int)vp[0], (int)vp[1], (int)vp[2], (int)vp[3]);
  return CONF_PASS;
#else
  FxU32 w = grSstScreenWidth();
  FxU32 h = grSstScreenHeight();
  if (w != 640u || h != 480u) {
    conf_set_detail(ctx, "grSstScreenWidth/Height=%lux%lu (expected 640x480)",
                    (unsigned long)w, (unsigned long)h);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "%lux%lu", (unsigned long)w, (unsigned long)h);
  return CONF_PASS;
#endif
}

/* 4. TMU texture address bounds & alignment */
static ConfStatus test_abi_tex_address_range(ConfContext* ctx) {
  FxU32 min0 = grTexMinAddress(GR_TMU0);
  FxU32 max0 = grTexMaxAddress(GR_TMU0);
  if (max0 <= min0) {
    conf_set_detail(ctx, "TMU0 invalid range: min=0x%lx max=0x%lx",
                    (unsigned long)min0, (unsigned long)max0);
    return CONF_FAIL;
  }
  if ((min0 & 7u) != 0u) {
    conf_set_detail(ctx, "TMU0 minAddress=0x%lx not 8-byte aligned", (unsigned long)min0);
    return CONF_FAIL;
  }
  if (ctx->caps.num_tmu >= 2) {
    FxU32 min1 = grTexMinAddress(GR_TMU1);
    FxU32 max1 = grTexMaxAddress(GR_TMU1);
    if (max1 <= min1) {
      conf_set_detail(ctx, "TMU1 invalid range: min=0x%lx max=0x%lx",
                      (unsigned long)min1, (unsigned long)max1);
      return CONF_FAIL;
    }
    conf_set_detail(ctx, "TMU0=[0x%lx..0x%lx] TMU1=[0x%lx..0x%lx]",
                    (unsigned long)min0, (unsigned long)max0,
                    (unsigned long)min1, (unsigned long)max1);
  } else {
    conf_set_detail(ctx, "TMU0=[0x%lx..0x%lx] (1 TMU)",
                    (unsigned long)min0, (unsigned long)max0);
  }
  return CONF_PASS;
}

/* 5. grTexCalcMemRequired exact byte sizing & 8-byte alignment
 * Cross-checked against 3dfx CVG ditex.c (_grTexTextureMemRequired):
 *   - 16x16 1x1 RGB565 single LOD = 512 bytes
 *   - 16x16 1x1 RGB332 single LOD = 256 bytes
 *   - 16x8  2x1 RGB565 single LOD = 256 bytes
 *   - 256->1 1x1 RGB565 full mip  = (87381 * 2 + 7) & ~7 = 174768 bytes
 *   - 1x1   1x1 RGB332 single LOD = (1 + 7) & ~7 = 8 bytes (8-byte alignment!)
 */
static ConfStatus test_abi_tex_calc_mem_required(ConfContext* ctx) {
  FxU32 s_16_565   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s_16_332   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_1x1, GR_TEXFMT_RGB_332);
  FxU32 s_16_2x1   = grTexCalcMemRequired(CONF_LOD_16,  CONF_LOD_16,  CONF_ASPECT_2x1, GR_TEXFMT_RGB_565);
  FxU32 s_256_mip  = grTexCalcMemRequired(CONF_LOD_1,   CONF_LOD_256, CONF_ASPECT_1x1, GR_TEXFMT_RGB_565);
  FxU32 s_1_332    = grTexCalcMemRequired(CONF_LOD_1,   CONF_LOD_1,   CONF_ASPECT_1x1, GR_TEXFMT_RGB_332);
  int warns = 0;

  conf_sig_mix_u32(ctx, s_16_565);
  conf_sig_mix_u32(ctx, s_16_332);
  conf_sig_mix_u32(ctx, s_16_2x1);
  conf_sig_mix_u32(ctx, s_256_mip);
  conf_sig_mix_u32(ctx, s_1_332);

  if (s_16_565 != 512u || s_16_332 != 256u || s_16_2x1 != 256u) {
    conf_set_detail(ctx, "single-LOD mismatch: 16x16_565=%lu(512) 16x16_332=%lu(256) 16_2x1_565=%lu(256)",
                    (unsigned long)s_16_565, (unsigned long)s_16_332, (unsigned long)s_16_2x1);
    return CONF_FAIL;
  }
  /* Allow 174768 (8-byte rounded) or 174762 (unrounded) with WARN if unrounded */
  if (s_256_mip != 174768u) {
    if (s_256_mip == 174762u) {
      warns++;
    } else {
      conf_set_detail(ctx, "256->1 RGB565 mip=%lu (expected 174768)", (unsigned long)s_256_mip);
      return CONF_FAIL;
    }
  }
  if (s_1_332 != 8u) {
    if (s_1_332 == 1u) {
      warns++;
    } else {
      conf_set_detail(ctx, "1x1 RGB332=%lu (expected 8)", (unsigned long)s_1_332);
      return CONF_FAIL;
    }
  }
  if (warns > 0) {
    conf_set_detail(ctx, "missing 8-byte alignment rounding: 256_mip=%lu(174768) 1x1_332=%lu(8)",
                    (unsigned long)s_256_mip, (unsigned long)s_1_332);
    return ctx->strict ? CONF_FAIL : CONF_WARN;
  }
  conf_set_detail(ctx, "16_565=512 16_332=256 16_2x1=256 256_mip=174768 1x1_332=8");
  return CONF_PASS;
}

/* 6. guFogTableIndexToW & guFogGenerateExp (3dfx gu.c formula)
 * Cross-checked across SST1, CVG, and H5 gu.c:
 *   guFogTableIndexToW(i) = pow(2.0, 3.0 + (i >> 2)) / (8 - (i & 3))
 *   i=0 -> 1.0, i=4 -> 2.0, i=8 -> 4.0, i=63 -> 52428.8
 */
static ConfStatus test_abi_fog_table_math(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  int i;
  int monotonic = 1;
  float w0, w4, w63;
  float exp_w63 = 262144.0f / 5.0f; /* 52428.8 */

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(guFogTableIndexToW) || !G2_HAS_OPTIONAL_FUNC(guFogGenerateExp)) {
    conf_set_detail(ctx, "guFogTableIndexToW/guFogGenerateExp not exported");
    return CONF_SKIP;
  }
#endif

  w0  = guFogTableIndexToW(0);
  w4  = guFogTableIndexToW(4);
  w63 = guFogTableIndexToW(63);
  if (fabs((double)w0 - 1.0) > 0.01 || fabs((double)w4 - 2.0) > 0.01 || fabs((double)w63 - (double)exp_w63) > 10.0) {
    conf_set_detail(ctx, "IndexToW mismatch: w0=%.2f(1.0) w4=%.2f(2.0) w63=%.1f(%.1f)",
                    (double)w0, (double)w4, (double)w63, (double)exp_w63);
    return CONF_FAIL;
  }

  memset(ft, 0, sizeof(ft));
  guFogGenerateExp(ft, 0.01f);
  for (i = 1; i < CONF_FOG_TABLE_SIZE; ++i) {
    if (ft[i] < ft[i - 1]) {
      monotonic = 0;
      break;
    }
  }
  if (!monotonic || ft[CONF_FOG_TABLE_SIZE - 1] < 250) {
    conf_set_detail(ctx, "guFogGenerateExp non-monotonic or low far fog (ft[0]=%u ft[63]=%u)",
                    (unsigned)ft[0], (unsigned)ft[CONF_FOG_TABLE_SIZE - 1]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "w0=%.1f w4=%.1f w63=%.1f exp[0]=%u exp[63]=%u",
                  (double)w0, (double)w4, (double)w63,
                  (unsigned)ft[0], (unsigned)ft[CONF_FOG_TABLE_SIZE - 1]);
  return CONF_PASS;
}

/* 7. Optional exports / Glide 3.x extensions inventory */
static ConfStatus test_abi_optional_exports(ConfContext* ctx) {
#if GLIDE_VERSION == 3
  conf_set_detail(ctx, "TEXFMT=%d COMBINE=%d PIXEXT=%d TEXBUF=%d TEXUMA=%d GETGAMMA=%d",
                  ctx->caps.has_ext_texfmt, ctx->caps.has_ext_combine,
                  ctx->caps.has_ext_pixext, ctx->caps.has_ext_texbuf,
                  ctx->caps.has_ext_texuma, ctx->caps.has_ext_getgamma);
  return CONF_PASS;
#else
  int have = 0;
  int total = 0;
  total++; if (G2_HAS_OPTIONAL_FUNC(grGlideGetState)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grGlideSetState)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grTexDownloadMipMapLevel)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grTexDownloadMipMapLevelPartial)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDrawPoint)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grDrawLine)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grSstOrigin)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbConstantAlpha)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbConstantDepth)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grLfbWriteColorFormat)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(guFogTableIndexToW)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(guFogGenerateLinear)) have++;
  total++; if (G2_HAS_OPTIONAL_FUNC(grSstStatus)) have++;
  conf_set_detail(ctx, "%d/%d extended Glide 2.x exports present", have, total);
  return (have == total) ? CONF_PASS : CONF_WARN;
#endif
}

/* 8. grSstWinClose -> grSstWinOpen reopen lifecycle + clean render */
static ConfStatus test_state_win_reopen(ConfContext* ctx) {
  uint16_t px = 0;

  conf_close_window(ctx);
  if (!conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT)) {
    conf_set_detail(ctx, "grSstWinOpen failed on reopen");
    return CONF_FAIL;
  }
  grBufferClear(0x00102030u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed after reopen");
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px, 0, 255, 0, 8)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px, &r, &g, &b);
    conf_set_detail(ctx, "post-reopen pixel=(%u,%u,%u) expected=(0,255,0)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "reopen + draw verified (0,255,0)");
  return CONF_PASS;
}

/* 9. grGlideGetState / grGlideSetState rendering round-trip */
static ConfStatus test_state_get_set_roundtrip(ConfContext* ctx) {
  uint16_t px = 0;
  uint8_t r, g, b;

#if GLIDE_VERSION == 3
  FxI32 state_sz = 0;
  void* state_buf = NULL;
  if (grGet(GR_GLIDE_STATE_SIZE, sizeof(state_sz), &state_sz) == 0 || state_sz <= 0 || state_sz > 65536) {
    conf_set_detail(ctx, "grGet(GR_GLIDE_STATE_SIZE) returned invalid size %ld", (long)state_sz);
    return CONF_FAIL;
  }
  state_buf = malloc((size_t)state_sz);
  if (!state_buf) {
    conf_set_detail(ctx, "malloc(%ld) failed", (long)state_sz);
    return CONF_FAIL;
  }
#else
  GrState saved_state;
  if (!G2_HAS_OPTIONAL_FUNC(grGlideGetState) || !G2_HAS_OPTIONAL_FUNC(grGlideSetState)) {
    conf_set_detail(ctx, "grGlideGetState/SetState not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  /* Set known "saved" state: constant RED, full clip, no cull */
  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grClipWindow(0, 0, 640, 480);

#if GLIDE_VERSION == 3
  grGlideGetState(state_buf);
#else
  grGlideGetState(&saved_state);
#endif

  /* Mutate state heavily: constant BLUE, tiny clip excluding (150,150), inverted combine */
  grConstantColorValue(0xFF0000FFu);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXTRUE);
  grClipWindow(0, 0, 32, 32);

  /* Restore saved state */
#if GLIDE_VERSION == 3
  grGlideSetState(state_buf);
  free(state_buf);
#else
  grGlideSetState(&saved_state);
#endif

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 0, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px, &r, &g, &b);
  if (!conf_rgb565_near(px, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "after grGlideSetState got (%u,%u,%u) expected RED (255,0,0)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "state round-trip restored constant color, combine, and clip");
  return CONF_PASS;
}

/* 10. grDisableAllEffects disables blend, alpha-test, chromakey, depth, fog */
static ConfStatus test_state_disable_all_effects(ConfContext* ctx) {
  uint16_t px = 0;
  uint8_t r, g, b;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue background */

  /* Enable hostile effects that would block or alter a red quad */
  grAlphaTestFunction(GR_CMP_NEVER);
  grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
  grChromakeyValue(0xFFFF0000u);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_NEVER);
  grFogColorValue(0x0000FF00u);
  grFogMode(CONF_FOG_WITH_ITER_ALPHA);

  /* Now disable all effects in one call */
  grDisableAllEffects();

  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px, &r, &g, &b);
  if (!conf_rgb565_near(px, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "effect leaked after grDisableAllEffects: got (%u,%u,%u) expected (255,0,0)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "blend/alpha-test/chromakey/depth/fog all cleared");
  return CONF_PASS;
}

static const ConfTestCase kAbiTests[] = {
  { "abi.version_string",       "abi",   "Version & identity strings",               0, test_abi_version_string,        0 },
  { "abi.hw_query_invariants",  "abi",   "Hardware query invariants",                0, test_abi_hw_query_invariants,     0 },
  { "abi.screen_dimensions",    "abi",   "Screen dimensions (640x480)",              0, test_abi_screen_dimensions,       0 },
  { "abi.tex_address_range",    "abi",   "TMU min/max texture address & alignment",  0, test_abi_tex_address_range,       0 },
  { "abi.tex_calc_mem_required","abi",   "grTexCalcMemRequired sizing & 8B align",   0, test_abi_tex_calc_mem_required,   0 },
  { "abi.fog_table_math",       "abi",   "guFogTableIndexToW & guFogGenerateExp",    0, test_abi_fog_table_math,          0 },
  { "abi.optional_exports",     "abi",   "Optional exports / extensions inventory",  0, test_abi_optional_exports,        0 },
  { "state.win_reopen",         "state", "grSstWinClose -> grSstWinOpen lifecycle",  1, test_state_win_reopen,            1 },
  { "state.get_set_roundtrip",  "state", "grGlideGetState/SetState render restore",  1, test_state_get_set_roundtrip,     0 },
  { "state.disable_all_effects","state", "grDisableAllEffects clears 5 stages",      1, test_state_disable_all_effects,   0 }
};

const ConfTestCase* conf_get_abi_tests(int* out_count) {
  *out_count = (int)(sizeof(kAbiTests) / sizeof(kAbiTests[0]));
  return kAbiTests;
}
