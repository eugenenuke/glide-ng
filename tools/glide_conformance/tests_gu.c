/*
 * tests_gu.c - High-level Glide utility (gu*) conformance tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

#if GLIDE_VERSION == 2

/* 1. guColorCombineFunction presets (Glide 2.4 Ref Manual) */
static ConfStatus test_gu_color_combine_presets(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_cc = 0, px_it = 0, px_decal = 0, px_mul_cc = 0, px_mul_it = 0;
  int i;

  if (!G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    conf_set_detail(ctx, "guColorCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Cyan texture (0, 255, 255) on TMU0 */
  for (i = 0; i < 256; ++i) tex[i] = conf_pack_rgb565(0, 255, 255);
  ti.smallLod = CONF_LOD_16;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = tex;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  /* A: CCRGB -> Constant Red (255,0,0) */
  grConstantColorValue(0xFFFF0000u);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  conf_draw_tex_quad(10, 20, 70, 80, 0, 1.0f, 0, 255, 0, 255, 0, 0, 255, 255);

  /* B: ITRGB -> Iterated Green (0,255,0) */
  guColorCombineFunction(GR_COLORCOMBINE_ITRGB);
  conf_draw_tex_quad(90, 20, 150, 80, 0, 1.0f, 0, 255, 0, 255, 0, 0, 255, 255);

  /* C: DECAL_TEXTURE -> Cyan (0,255,255) */
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  conf_draw_tex_quad(170, 20, 230, 80, 0, 1.0f, 255, 255, 0, 255, 0, 0, 255, 255);

  /* D: TEXTURE_TIMES_CCRGB -> Cyan(0,255,255) * Magenta(255,0,255) = Blue(0,0,255) */
  grConstantColorValue(0xFFFF00FFu);
  guColorCombineFunction(GR_COLORCOMBINE_TEXTURE_TIMES_CCRGB);
  conf_draw_tex_quad(250, 20, 310, 80, 0, 1.0f, 0, 0, 0, 255, 0, 0, 255, 255);

  /* E: TEXTURE_TIMES_ITRGB -> Cyan(0,255,255) * Yellow(255,255,0) = Green(0,255,0) */
  guColorCombineFunction(GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB);
  conf_draw_tex_quad(330, 20, 390, 80, 0, 1.0f, 255, 255, 0, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 50, &px_cc) ||
      !conf_read_backbuffer_pixel(ctx, 120, 50, &px_it) ||
      !conf_read_backbuffer_pixel(ctx, 200, 50, &px_decal) ||
      !conf_read_backbuffer_pixel(ctx, 280, 50, &px_mul_cc) ||
      !conf_read_backbuffer_pixel(ctx, 360, 50, &px_mul_it)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_cc,     255, 0,   0,   8) ||
      !conf_rgb565_near(px_it,     0,   255, 0,   8) ||
      !conf_rgb565_near(px_decal,  0,   255, 255, 8) ||
      !conf_rgb565_near(px_mul_cc, 0,   0,   255, 8) ||
      !conf_rgb565_near(px_mul_it, 0,   255, 0,   8)) {
    conf_set_detail(ctx, "CC=0x%04x(R) IT=0x%04x(G) DECAL=0x%04x(C) TCC=0x%04x(B) TIT=0x%04x(G)",
                    (unsigned)px_cc, (unsigned)px_it, (unsigned)px_decal,
                    (unsigned)px_mul_cc, (unsigned)px_mul_it);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "CCRGB/ITRGB/DECAL/TEXTURE_TIMES_{CC,IT}RGB verified");
  return CONF_PASS;
}

/* 2. guAlphaSource presets (CC_ALPHA, ITERATED_ALPHA, TEXTURE_ALPHA) */
static ConfStatus test_gu_alpha_source_presets(ConfContext* ctx) {
  static uint16_t tex4444[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_cc = 0, px_it = 0, px_tex = 0;
  int i;

  if (!G2_HAS_OPTIONAL_FUNC(guAlphaSource) ||
      !G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    conf_set_detail(ctx, "guAlphaSource/guColorCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue background */

  /* ARGB_4444 Red with 50% alpha (0x8F00) */
  for (i = 0; i < 256; ++i) tex4444[i] = 0x8F00u;
  ti.smallLod = CONF_LOD_16;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
  ti.format = GR_TEXFMT_ARGB_4444;
  ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  /* A: CC_ALPHA = 0x80 (~128) */
  grConstantColorValue(0x80FF0000u);
  guColorCombineFunction(GR_COLORCOMBINE_CCRGB);
  guAlphaSource(GR_ALPHASOURCE_CC_ALPHA);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 0, 0, 0, 0);

  /* B: ITERATED_ALPHA = 128.0 */
  grConstantColorValue(0xFFFF0000u);
  guAlphaSource(GR_ALPHASOURCE_ITERATED_ALPHA);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 255, 0, 0, 128.0f);

  /* C: TEXTURE_ALPHA = 0x8/0xF (~136/255 = 0.53) */
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  guAlphaSource(GR_ALPHASOURCE_TEXTURE_ALPHA);
  conf_draw_tex_quad(180, 20, 240, 80, 0, 1.0f, 0, 0, 0, 0, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_cc) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_it) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_tex)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_cc,  128, 0, 128, 20) ||
      !conf_rgb565_near(px_it,  128, 0, 128, 20) ||
      !conf_rgb565_near(px_tex, 136, 0, 119, 24)) {
    uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
    conf_unpack_rgb565(px_cc,  &r1, &g1, &b1);
    conf_unpack_rgb565(px_it,  &r2, &g2, &b2);
    conf_unpack_rgb565(px_tex, &r3, &g3, &b3);
    conf_set_detail(ctx, "CC=(%u,%u,%u) IT=(%u,%u,%u) TEX=(%u,%u,%u)",
                    r1, g1, b1, r2, g2, b2, r3, g3, b3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "CC_ALPHA, ITERATED_ALPHA, TEXTURE_ALPHA verified");
  return CONF_PASS;
}

/* 2b. Exhaustive guColorCombineFunction coverage for all 17 GrColorCombineFnc_t enums (0x0..0x10) */
static ConfStatus test_gu_color_combine_all(ConfContext* ctx) {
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
    {   0,   0,   0 }, /* 0x0 ZERO */
    { 200,  64,  32 }, /* 0x1 CCRGB */
    {  64, 128, 200 }, /* 0x2 ITRGB */
    { 200,  64,  32 }, /* 0x3 ITRGB_DELTA0 */
    {  68, 204, 136 }, /* 0x4 DECAL_TEXTURE */
    {  53,  51,  17 }, /* 0x5 TEXTURE_TIMES_CCRGB */
    {  17, 102, 107 }, /* 0x6 TEXTURE_TIMES_ITRGB */
    {  53,  51,  17 }, /* 0x7 TEXTURE_TIMES_ITRGB_DELTA0 */
    { 145, 230, 235 }, /* 0x8 TEXTURE_TIMES_ITRGB_ADD_ALPHA */
    {  34, 102,  68 }, /* 0x9 TEXTURE_TIMES_ALPHA */
    {  98, 230, 255 }, /* 0xa TEXTURE_TIMES_ALPHA_ADD_ITRGB */
    { 132, 255, 255 }, /* 0xb TEXTURE_ADD_ITRGB */
    {   4,  76,   0 }, /* 0xc TEXTURE_SUB_ITRGB */
    { 127,  98, 122 }, /* 0xd CCRGB_BLEND_ITRGB_ON_TEXALPHA */
    {  98, 230, 255 }, /* 0xe DIFF_SPEC_A */
    { 145, 230, 235 }, /* 0xf DIFF_SPEC_B */
    { 255, 255, 255 }  /* 0x10 ONE */
  };
  const char* const names[17] = {
    "ZERO", "CCRGB", "ITRGB", "ITRGB_DELTA0", "DECAL_TEXTURE",
    "TEX*CC", "TEX*IT", "TEX*IT_DELTA0", "TEX*IT+A", "TEX*A",
    "TEX*A+IT", "TEX+IT", "TEX-IT", "CC_BLEND_IT_ON_TA",
    "DIFF_SPEC_A", "DIFF_SPEC_B", "ONE"
  };

  if (!G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    conf_set_detail(ctx, "guColorCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* ARGB_4444 texture: A=0x8 (136), R=0x4 (68), G=0xC (204), B=0x8 (136) */
  for (i = 0; i < 256; ++i) tex4444[i] = 0x84C8u;
  memset(&ti, 0, sizeof(ti));
  ti.smallLod = CONF_LOD_16;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
  ti.format = GR_TEXFMT_ARGB_4444;
  ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  /* Constant = (A=128, R=200, G=64, B=32); Iterated = (A=128, R=64, G=128, B=200) */
  grConstantColorValue(0x80C84020u);
  if (G2_HAS_OPTIONAL_FUNC(grConstantColorValue4)) {
    grConstantColorValue4(128.0f, 200.0f, 64.0f, 32.0f);
  }
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  for (i = 0; i < 17; ++i) {
    float x0 = 20.0f + (float)((i % 6) * 60);
    float y0 = 20.0f + (float)((i / 6) * 60);
    GrColorCombineFnc_t sentinel = (modes[i] == GR_COLORCOMBINE_ZERO)
        ? GR_COLORCOMBINE_ONE : GR_COLORCOMBINE_ZERO;
    guColorCombineFunction(sentinel);
    guColorCombineFunction(modes[i]);
    conf_draw_tex_quad(x0, y0, x0 + 44.0f, y0 + 44.0f, 0.0f, 1.0f,
                       64, 128, 200, 128, 0.0f, 0.0f, 255.0f, 255.0f);
  }
  conf_finish();

  for (i = 0; i < 17; ++i) {
    int sx = 20 + (i % 6) * 60 + 22;
    int sy = 20 + (i / 6) * 60 + 22;
    if (!conf_read_backbuffer_pixel(ctx, sx, sy, &px[i])) return CONF_FAIL;
    conf_sig_mix_u32(ctx, (uint32_t)px[i]);
  }

  for (i = 0; i < 17; ++i) {
    if (!conf_rgb565_near(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 22)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px[i], &r, &g, &b);
      conf_set_detail(ctx, "mode 0x%x(%s)=(%u,%u,%u) expected (%u,%u,%u)",
                      (unsigned)modes[i], names[i], r, g, b,
                      exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "all 17 guColorCombineFunction modes (0x0..0x10) verified");
  return CONF_PASS;
}

/* 2c. Exhaustive guAlphaSource coverage for all 4 GrAlphaSource_t enums (0x0..0x3) */
static ConfStatus test_gu_alpha_source_all(ConfContext* ctx) {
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
    {  64, 0, 191 }, /* CC_ALPHA = 64/255 */
    { 192, 0,  63 }, /* ITERATED_ALPHA = 192/255 */
    { 136, 0, 119 }, /* TEXTURE_ALPHA = 136/255 */
    { 102, 0, 153 }  /* TEX_ALPHA * ITER_ALPHA = (136*192)/(255*255) ~= 102/255 */
  };
  const char* const names[4] = {
    "CC_ALPHA", "ITERATED_ALPHA", "TEXTURE_ALPHA", "TEX_ALPHA*ITER_ALPHA"
  };

  if (!G2_HAS_OPTIONAL_FUNC(guAlphaSource) ||
      !G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    conf_set_detail(ctx, "guAlphaSource/guColorCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue background */

  /* ARGB_4444 Red with A=0x8 (136/255) */
  for (i = 0; i < 256; ++i) tex4444[i] = 0x8F00u;
  memset(&ti, 0, sizeof(ti));
  ti.smallLod = CONF_LOD_16;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
  ti.format = GR_TEXFMT_ARGB_4444;
  ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  grConstantColorValue(0x40FF0000u); /* A=64, Red */
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  for (i = 0; i < 4; ++i) {
    float x0 = 20.0f + (float)(i * 80);
    /* Reset alpha to 0 sentinel before each mode so unimplemented enums stay pure Blue */
    grAlphaCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
    guAlphaSource(modes[i]);
    conf_draw_tex_quad(x0, 20.0f, x0 + 60.0f, 80.0f, 0.0f, 1.0f,
                       255, 0, 0, 192, 0.0f, 0.0f, 255.0f, 255.0f);
  }
  conf_finish();

  for (i = 0; i < 4; ++i) {
    int sx = 20 + i * 80 + 30;
    if (!conf_read_backbuffer_pixel(ctx, sx, 50, &px[i])) return CONF_FAIL;
    conf_sig_mix_u32(ctx, (uint32_t)px[i]);
  }

  for (i = 0; i < 4; ++i) {
    if (!conf_rgb565_near(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 24)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px[i], &r, &g, &b);
      conf_set_detail(ctx, "mode 0x%x(%s)=(%u,%u,%u) expected (%u,%u,%u)",
                      (unsigned)modes[i], names[i], r, g, b,
                      exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "all 4 guAlphaSource modes (0x0..0x3) verified");
  return CONF_PASS;
}

/* 3. guTex* high-level texture allocator lifecycle */
static ConfStatus test_gu_tex_allocator(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrMipMapId_t mmid, cur;
  GrMipMapInfo* info;
  FxU32 avail_before, avail_after;
  uint16_t px = 0;
  int i;

  if (!G2_HAS_OPTIONAL_FUNC(guTexMemReset) ||
      !G2_HAS_OPTIONAL_FUNC(guTexMemQueryAvail) ||
      !G2_HAS_OPTIONAL_FUNC(guTexAllocateMemory) ||
      !G2_HAS_OPTIONAL_FUNC(guTexDownloadMipMap) ||
      !G2_HAS_OPTIONAL_FUNC(guTexSource) ||
      !G2_HAS_OPTIONAL_FUNC(guTexCombineFunction) ||
      !G2_HAS_OPTIONAL_FUNC(guTexGetCurrentMipMap) ||
      !G2_HAS_OPTIONAL_FUNC(guTexGetMipMapInfo) ||
      !G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    conf_set_detail(ctx, "guTex* allocator functions not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  guTexMemReset();
  avail_before = guTexMemQueryAvail(GR_TMU0);
  if (avail_before < 4096u) {
    conf_set_detail(ctx, "guTexMemQueryAvail too small: %lu", (unsigned long)avail_before);
    return CONF_FAIL;
  }

  mmid = guTexAllocateMemory(
      GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_RGB_565,
      GR_MIPMAP_DISABLE, CONF_LOD_16, CONF_LOD_16, CONF_ASPECT_1x1,
      GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP,
      GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED,
      0.0f, FXFALSE);
  if (mmid == GR_NULL_MIPMAP_HANDLE) {
    conf_set_detail(ctx, "guTexAllocateMemory returned GR_NULL_MIPMAP_HANDLE");
    return CONF_FAIL;
  }

  avail_after = guTexMemQueryAvail(GR_TMU0);
  if (avail_after >= avail_before) {
    conf_set_detail(ctx, "guTexMemQueryAvail did not decrease (%lu -> %lu)",
                    (unsigned long)avail_before, (unsigned long)avail_after);
    guTexMemReset();
    return CONF_FAIL;
  }

  info = guTexGetMipMapInfo(mmid);
  if (!info || info->width != 16 || info->height != 16) {
    conf_set_detail(ctx, "guTexGetMipMapInfo returned invalid metadata");
    guTexMemReset();
    return CONF_FAIL;
  }

  for (i = 0; i < 256; ++i) tex[i] = conf_pack_rgb565(0, 255, 255); /* Cyan */
  guTexDownloadMipMap(mmid, tex, NULL);
  guTexSource(mmid);
  cur = guTexGetCurrentMipMap(GR_TMU0);
  if (cur != mmid) {
    conf_set_detail(ctx, "guTexGetCurrentMipMap=%ld expected=%ld",
                    (long)cur, (long)mmid);
    guTexMemReset();
    return CONF_FAIL;
  }

  guTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
  guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  guTexMemReset();

  if (!conf_read_backbuffer_pixel(ctx, 60, 60, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 0, 255, 255, 8)) {
    conf_set_detail(ctx, "guTex draw pixel=0x%04x expected Cyan(0,255,255)", (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "guTex alloc(%luB) info/download/source/render verified",
                  (unsigned long)(avail_before - avail_after));
  return CONF_PASS;
}

#endif /* GLIDE_VERSION == 2 */

/* 4. guFogGenerateLinear & guFogGenerateExp2 (Glide 2.x & Glide 3.x) */
static ConfStatus test_gu_fog_generators(ConfContext* ctx) {
  GrFog_t ft_lin[CONF_FOG_TABLE_SIZE];
  GrFog_t ft_exp2[CONF_FOG_TABLE_SIZE];
  int i;
  int mono_lin = 1, mono_exp2 = 1;
  double w24, expected_exp2_24;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(guFogGenerateLinear) ||
      !G2_HAS_OPTIONAL_FUNC(guFogGenerateExp2) ||
      !G2_HAS_OPTIONAL_FUNC(guFogTableIndexToW)) {
    conf_set_detail(ctx, "guFogGenerateLinear/Exp2/IndexToW not exported");
    return CONF_SKIP;
  }
#endif

  memset(ft_lin, 0, sizeof(ft_lin));
  memset(ft_exp2, 0, sizeof(ft_exp2));
  guFogGenerateLinear(ft_lin, 10.0f, 100.0f);
  guFogGenerateExp2(ft_exp2, 0.01f);

  for (i = 1; i < CONF_FOG_TABLE_SIZE; ++i) {
    if (ft_lin[i] < ft_lin[i - 1]) mono_lin = 0;
    if (ft_exp2[i] < ft_exp2[i - 1]) mono_exp2 = 0;
  }

  /* Index 24 has W = 64.0:
   * - Linear(10, 100): (64 - 10) / 90 * 255 = 153
   * - Exp2(0.01): 255 * (1 - exp(-(0.64)^2)) ~= 85 */
  w24 = (double)guFogTableIndexToW(24);
  expected_exp2_24 = 255.0 * (1.0 - exp(-(0.01 * w24) * (0.01 * w24)));

  conf_sig_mix_u32(ctx, (uint32_t)ft_lin[24] | ((uint32_t)ft_exp2[24] << 8));

  if (!mono_lin || ft_lin[0] != 0 || ft_lin[CONF_FOG_TABLE_SIZE - 1] != 255 ||
      abs((int)ft_lin[24] - 153) > 4) {
    conf_set_detail(ctx, "guFogGenerateLinear mismatch: mono=%d [0]=%u [24]=%u(153) [63]=%u",
                    mono_lin, (unsigned)ft_lin[0], (unsigned)ft_lin[24],
                    (unsigned)ft_lin[CONF_FOG_TABLE_SIZE - 1]);
    return CONF_FAIL;
  }
  if (!mono_exp2 || ft_exp2[CONF_FOG_TABLE_SIZE - 1] < 250 ||
      fabs((double)ft_exp2[24] - expected_exp2_24) > 5.0) {
    conf_set_detail(ctx, "guFogGenerateExp2 mismatch: mono=%d [24]=%u(%.1f) [63]=%u",
                    mono_exp2, (unsigned)ft_exp2[24], expected_exp2_24,
                    (unsigned)ft_exp2[CONF_FOG_TABLE_SIZE - 1]);
    return CONF_FAIL;
  }

  conf_set_detail(ctx, "Linear[24]=%u Exp2[24]=%u(%.1f)",
                  (unsigned)ft_lin[24], (unsigned)ft_exp2[24], expected_exp2_24);
  return CONF_PASS;
}

#if GLIDE_VERSION == 2
/* 5. guEndianSwap*, guTexChangeAttributes/DownloadMipMapLevel, guFbWrite/ReadRegion */
static ConfStatus test_gu_tex_attr_endian_fb(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  static uint16_t fb_src[4 * 4];
  static uint16_t fb_dst[4 * 4];
  int i, fb_checked = 0;
  uint16_t px = 0;

  if (G2_HAS_OPTIONAL_FUNC(guEndianSwapWords)) {
    FxU32 w = guEndianSwapWords(0x12345678u);
    if (w != 0x56781234u) {
      conf_set_detail(ctx, "guEndianSwapWords(0x12345678)=0x%08lx exp 0x56781234",
                      (unsigned long)w);
      return CONF_FAIL;
    }
  }
  if (G2_HAS_OPTIONAL_FUNC(guEndianSwapBytes)) {
    FxU16 b = guEndianSwapBytes(0x1234u);
    if (b != 0x3412u) {
      conf_set_detail(ctx, "guEndianSwapBytes(0x1234)=0x%04x exp 0x3412", (unsigned)b);
      return CONF_FAIL;
    }
  }

  if (G2_HAS_OPTIONAL_FUNC(guTexMemReset) &&
      G2_HAS_OPTIONAL_FUNC(guTexAllocateMemory) &&
      G2_HAS_OPTIONAL_FUNC(guTexChangeAttributes) &&
      G2_HAS_OPTIONAL_FUNC(guTexDownloadMipMapLevel) &&
      G2_HAS_OPTIONAL_FUNC(guTexSource) &&
      G2_HAS_OPTIONAL_FUNC(guTexCombineFunction) &&
      G2_HAS_OPTIONAL_FUNC(guColorCombineFunction)) {
    GrMipMapId_t mmid;
    const void* src_ptr = tex;
    for (i = 0; i < 256; ++i) tex[i] = conf_pack_rgb565(0, 255, 0);

    conf_reset_render_state(ctx);
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
    guTexMemReset();
    mmid = guTexAllocateMemory(
        GR_TMU0, GR_MIPMAPLEVELMASK_BOTH, 16, 16, GR_TEXFMT_RGB_565,
        GR_MIPMAP_DISABLE, CONF_LOD_16, CONF_LOD_16, CONF_ASPECT_1x1,
        GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP,
        GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED,
        0.0f, FXFALSE);
    if (mmid == GR_NULL_MIPMAP_HANDLE) {
      conf_set_detail(ctx, "guTexAllocateMemory failed");
      return CONF_FAIL;
    }
    guTexChangeAttributes(mmid, -1, -1, -1, -1, -1, -1, -1,
                          GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP,
                          GR_TEXTUREFILTER_POINT_SAMPLED,
                          GR_TEXTUREFILTER_POINT_SAMPLED);
    guTexDownloadMipMapLevel(mmid, CONF_LOD_16, &src_ptr);
    guTexSource(mmid);
    guTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    guColorCombineFunction(GR_COLORCOMBINE_DECAL_TEXTURE);
    conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
    conf_finish();
    guTexMemReset();

    if (!conf_read_backbuffer_pixel(ctx, 60, 60, &px)) return CONF_FAIL;
    if (!conf_rgb565_near(px, 0, 255, 0, 10)) {
      conf_set_detail(ctx, "guTexChangeAttributes/DownloadLevel px=0x%04x exp Green",
                      (unsigned)px);
      return CONF_FAIL;
    }
  }

  /* Dynamically probe guFbWriteRegion / guFbReadRegion (absent in OpenGLide) */
  {
    typedef void (FX_CALL *pfn_GuFbWrite)(int, int, int, int, const void*, int);
    typedef void (FX_CALL *pfn_GuFbRead)(int, int, int, int, const void*, int);
    pfn_GuFbWrite fn_w = NULL;
    pfn_GuFbRead  fn_r = NULL;
#if defined(__DOS__) || defined(__MSDOS__)
    if (G2_HAS_OPTIONAL_FUNC(guFbWriteRegion) && G2_HAS_OPTIONAL_FUNC(guFbReadRegion)) {
      fn_w = guFbWriteRegion;
      fn_r = guFbReadRegion;
    }
#elif defined(_WIN32)
    HMODULE mod = GetModuleHandleA("glide2x.dll");
    if (mod) {
      FARPROC pw = GetProcAddress(mod, "_guFbWriteRegion@24");
      FARPROC pr = GetProcAddress(mod, "_guFbReadRegion@24");
      if (!pw) pw = GetProcAddress(mod, "guFbWriteRegion");
      if (!pr) pr = GetProcAddress(mod, "guFbReadRegion");
      if (pw) memcpy(&fn_w, &pw, sizeof(fn_w));
      if (pr) memcpy(&fn_r, &pr, sizeof(fn_r));
    }
#else
    void* pw = dlsym(RTLD_DEFAULT, "guFbWriteRegion");
    void* pr = dlsym(RTLD_DEFAULT, "guFbReadRegion");
    if (pw) memcpy(&fn_w, &pw, sizeof(fn_w));
    if (pr) memcpy(&fn_r, &pr, sizeof(fn_r));
#endif
    if (fn_w && fn_r) {
      for (i = 0; i < 16; ++i) {
        fb_src[i] = conf_pack_rgb565(255, 0, 0);
        fb_dst[i] = 0u;
      }
      fn_w(140, 20, 4, 4, fb_src, 8);
      fn_r(140, 20, 4, 4, fb_dst, 8);
      if (!conf_rgb565_near(fb_dst[5], 255, 0, 0, 10)) {
        conf_set_detail(ctx, "guFbReadRegion got 0x%04x exp Red(0xf800)",
                        (unsigned)fb_dst[5]);
        return CONF_FAIL;
      }
      fb_checked = 1;
    }
  }

  conf_set_detail(ctx, "guEndianSwap, guTexChangeAttr/Level%s verified",
                  fb_checked ? ", guFbWrite/ReadRegion" : "");
  return CONF_PASS;
}
#endif

static const ConfTestCase kGuTests[] = {
#if GLIDE_VERSION == 2
  { "gu.color_combine_presets", "gu", "guColorCombineFunction presets",          1, test_gu_color_combine_presets, 0 },
  { "gu.color_combine_all",     "gu", "all 17 guColorCombineFunction modes (0..16)", 1, test_gu_color_combine_all, 0 },
  { "gu.alpha_source_presets",  "gu", "guAlphaSource CC/iterated/texture alpha", 1, test_gu_alpha_source_presets,  0 },
  { "gu.alpha_source_all",      "gu", "all 4 guAlphaSource modes (0x0..0x3)",    1, test_gu_alpha_source_all,      0 },
  { "gu.tex_allocator",         "gu", "guTexAllocateMemory/Download/Source",     1, test_gu_tex_allocator,         0 },
  { "gu.tex_attr_endian_fb",    "gu", "guEndianSwap, guTexAttr/Level & guFbRW",  1, test_gu_tex_attr_endian_fb,    0 },
#endif
  { "gu.fog_generators",        "gu", "guFogGenerateLinear & guFogGenerateExp2", 0, test_gu_fog_generators,        0 }
};

const ConfTestCase* conf_get_gu_tests(int* out_count) {
  *out_count = (int)(sizeof(kGuTests) / sizeof(kGuTests[0]));
  return kGuTests;
}
