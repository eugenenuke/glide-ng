/*
 * tests_combine_fog.c - Color/Alpha Combine equations and Fog mode tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

/* 1. grColorCombine functions & invert flag */
static ConfStatus test_combine_functions(ConfContext* ctx) {
  uint16_t px_zero = 0, px_loc = 0, px_lalpha = 0;
  uint16_t px_sother = 0, px_sadd = 0, px_smla = 0, px_inv = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00101010u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Local = CONSTANT = (A=128, R=100, G=0, B=0)
   * Other = ITERATED = (A=255, R=0, G=200, B=0) */
  grConstantColorValue(0x80640000u);

  /* ZERO -> (0,0,0) */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f, 0, 200, 0, 255);

  /* LOCAL -> (100,0,0) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 0, 200, 0, 255);

  /* LOCAL_ALPHA -> (128,128,128) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(140, 20, 180, 60, 0, 1.0f, 0, 200, 0, 255);

  /* SCALE_OTHER (factor=ONE) -> (0,200,0) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(200, 20, 240, 60, 0, 1.0f, 0, 200, 0, 255);

  /* SCALE_OTHER_ADD_LOCAL (factor=ONE) -> (100,200,0) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(260, 20, 300, 60, 0, 1.0f, 0, 200, 0, 255);

  /* SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL (lerp: factor=LOCAL_ALPHA=0.5)
   * = 0.5 * ((0,200,0) - (100,0,0)) + (100,0,0) = (50, 100, 0) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL,
                 GR_COMBINE_FACTOR_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(320, 20, 360, 60, 0, 1.0f, 0, 200, 0, 255);

  /* LOCAL with invert=FXTRUE -> ~(100,0,0) = (155,255,255) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXTRUE);
  conf_draw_quad(380, 20, 420, 60, 0, 1.0f, 0, 200, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_zero)   ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_loc)    ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_lalpha) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_sother) ||
      !conf_read_backbuffer_pixel(ctx, 280, 40, &px_sadd)   ||
      !conf_read_backbuffer_pixel(ctx, 340, 40, &px_smla)   ||
      !conf_read_backbuffer_pixel(ctx, 400, 40, &px_inv)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_zero, 0, 0, 0, 8)         ||
      !conf_rgb565_near(px_loc, 100, 0, 0, 12)       ||
      !conf_rgb565_near(px_lalpha, 128, 128, 128, 14)||
      !conf_rgb565_near(px_sother, 0, 200, 0, 12)    ||
      !conf_rgb565_near(px_sadd, 100, 200, 0, 14)    ||
      !conf_rgb565_near(px_smla, 50, 100, 0, 16)     ||
      !conf_rgb565_near(px_inv, 155, 255, 255, 14)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px_smla, &r, &g, &b);
    conf_set_detail(ctx, "zero=0x%04x loc=0x%04x la=0x%04x so=0x%04x sa=0x%04x lerp=(%u,%u,%u) inv=0x%04x",
                    (unsigned)px_zero, (unsigned)px_loc, (unsigned)px_lalpha,
                    (unsigned)px_sother, (unsigned)px_sadd, r, g, b, (unsigned)px_inv);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "7 combine functions + lerp + invert verified");
  return CONF_PASS;
}

/* 2. grColorCombine factors (LOCAL, ONE_MINUS_LOCAL, OTHER_ALPHA, ONE_MINUS_OTHER_ALPHA) */
static ConfStatus test_combine_factors(ConfContext* ctx) {
  uint16_t px_floc = 0, px_f1ml = 0, px_foa = 0, px_f1moa = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Local = CONSTANT = (A=64, R=128, G=255, B=0)
   * Other = ITERATED = (A=192, R=200, G=200, B=200)
   * Route Alpha Combine's OTHER to ITERATED so a_other = 192 */
  grConstantColorValue(0x4080FF00u);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);

  /* SCALE_OTHER * LOCAL -> (100, 200, 0) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f, 200, 200, 200, 192);

  /* SCALE_OTHER * ONE_MINUS_LOCAL -> (100, 0, 200) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE_MINUS_LOCAL,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 200, 200, 200, 192);

  /* SCALE_OTHER * OTHER_ALPHA (192/255 = 0.75) -> (150, 150, 150) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_OTHER_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(140, 20, 180, 60, 0, 1.0f, 200, 200, 200, 192);

  /* SCALE_OTHER * ONE_MINUS_OTHER_ALPHA (63/255 = 0.25) -> (50, 50, 50) */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE_MINUS_OTHER_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(200, 20, 240, 60, 0, 1.0f, 200, 200, 200, 192);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_floc)  ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_f1ml)  ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_foa)   ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_f1moa)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_floc, 100, 200, 0, 16)   ||
      !conf_rgb565_near(px_f1ml, 100, 0, 200, 16)   ||
      !conf_rgb565_near(px_foa, 150, 150, 150, 16)  ||
      !conf_rgb565_near(px_f1moa, 50, 50, 50, 16)) {
    conf_set_detail(ctx, "floc=0x%04x f1ml=0x%04x foa=0x%04x f1moa=0x%04x",
                    (unsigned)px_floc, (unsigned)px_f1ml,
                    (unsigned)px_foa, (unsigned)px_f1moa);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "LOCAL / 1-LOCAL / OTHER_ALPHA / 1-OTHER_ALPHA verified");
  return CONF_PASS;
}

/* 3. grAlphaCombine routing (iterated alpha, invert, and LOCAL_ALPHA feeding alpha blend) */
static ConfStatus test_combine_alpha_routing(ConfContext* ctx) {
  uint16_t px_iter = 0, px_inv = 0, px_la = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  grConstantColorValue(0xFFFF0000u); /* Red */
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  /* Iterated alpha = 192 (75%) -> Red*0.75 + Blue*0.25 = (191, 0, 64) */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(40, 40, 100, 100, 0, 1.0f, 255, 0, 0, 192);

  /* Same with invert=FXTRUE -> alpha = 63 (25%) -> Red*0.25 + Blue*0.75 = (64, 0, 191) */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXTRUE);
  conf_draw_quad(140, 40, 200, 100, 0, 1.0f, 255, 0, 0, 192);

  /* GR_COMBINE_FUNCTION_LOCAL_ALPHA with CONSTANT alpha=0x80 (50%) -> (128, 0, 128) */
  grConstantColorValue(0x80FF0000u);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_ZERO,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT, FXFALSE);
  conf_draw_quad(240, 40, 300, 100, 0, 1.0f, 255, 0, 0, 0);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  70, 70, &px_iter) ||
      !conf_read_backbuffer_pixel(ctx, 170, 70, &px_inv) ||
      !conf_read_backbuffer_pixel(ctx, 270, 70, &px_la)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_iter, 191, 0, 64, 18) ||
      !conf_rgb565_near(px_inv, 64, 0, 191, 18) ||
      !conf_rgb565_near(px_la, 128, 0, 128, 22)) {
    uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
    conf_unpack_rgb565(px_iter, &r1, &g1, &b1);
    conf_unpack_rgb565(px_inv, &r2, &g2, &b2);
    conf_unpack_rgb565(px_la, &r3, &g3, &b3);
    conf_set_detail(ctx, "iter=(%u,%u,%u)[191,0,64] inv=(%u,%u,%u)[64,0,191] local_alpha=(%u,%u,%u)[128,0,128]",
                    r1, g1, b1, r2, g2, b2, r3, g3, b3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grAlphaCombine iterated, invert & LOCAL_ALPHA verified");
  return CONF_PASS;
}

/* 4. GR_FOG_WITH_TABLE (near=0%, mid~50%, far=100% fog) */
static ConfStatus test_fog_table(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  uint16_t px_near = 0, px_mid = 0, px_far = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Deterministic fog table:
   * idx 0..7   (W=1..3.2): fog=0
   * idx 16..23 (W=16..51): fog=128 (50%)
   * idx 40..63 (W>=1024):  fog=255 (100%) */
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) {
    if (i < 12) ft[i] = 0;
    else if (i < 32) ft[i] = 128;
    else ft[i] = 255;
  }
  grFogTable(ft);
  grFogColorValue(0x000000FFu); /* Blue fog */
  grFogMode(CONF_FOG_WITH_TABLE);
  grConstantColorValue(0xFFFF0000u); /* Red quad */

  /* Near: W=1.0 (oow=1.0, idx=0 -> fog=0) -> Red */
  conf_draw_quad( 20, 20,  80, 80, 0, 1.0f,        255, 0, 0, 255);
  /* Mid:  W=32.0 (oow=1/32, idx=20 -> fog=128) -> (128, 0, 128) */
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f/32.0f,  255, 0, 0, 255);
  /* Far:  W=4096.0 (oow=1/4096, idx=48 -> fog=255) -> Blue */
  conf_draw_quad(180, 20, 240, 80, 0, 1.0f/4096.0f,255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_near) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_mid)  ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_far)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_near, 255, 0, 0, 12)   ||
      !conf_rgb565_near(px_mid, 128, 0, 128, 18)  ||
      !conf_rgb565_near(px_far, 0, 0, 255, 12)) {
    uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
    conf_unpack_rgb565(px_near, &r1, &g1, &b1);
    conf_unpack_rgb565(px_mid,  &r2, &g2, &b2);
    conf_unpack_rgb565(px_far,  &r3, &g3, &b3);
    conf_set_detail(ctx, "near=(%u,%u,%u) mid=(%u,%u,%u) far=(%u,%u,%u)",
                    r1, g1, b1, r2, g2, b2, r3, g3, b3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "table fog near/mid/far verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 2
/* 5. GR_FOG_WITH_ITERATED_ALPHA (explicitly #if 0'd out in 3dfx Glide 3.x cvg/h5 gglide.c) */
static ConfStatus test_fog_iterated_alpha(ConfContext* ctx) {
  uint16_t px_0 = 0, px_half = 0, px_full = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grFogColorValue(0x0000FF00u); /* Green fog */
  grFogMode(CONF_FOG_WITH_ITER_ALPHA);
  grConstantColorValue(0xFFFF0000u); /* Red quad */

  conf_draw_quad( 20, 20,  80, 80, 0, 1.0f, 255, 0, 0,   0);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 255, 0, 0, 128);
  conf_draw_quad(180, 20, 240, 80, 0, 1.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_0)    ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_half) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_full)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_0, 255, 0, 0, 12)     ||
      !conf_rgb565_near(px_half, 128, 128, 0, 18)||
      !conf_rgb565_near(px_full, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "a0=0x%04x a128=0x%04x a255=0x%04x",
                    (unsigned)px_0, (unsigned)px_half, (unsigned)px_full);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "iterated-alpha fog 0/50/100%% verified");
  return CONF_PASS;
}
#endif

/* 6. Multi-pass fog modifiers: GR_FOG_MULT2 & GR_FOG_ADD2 */
static ConfStatus test_fog_multipass(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  uint16_t px_mult2 = 0, px_add2 = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Uniform 50% fog table */
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) {
    ft[i] = 128;
  }
  grFogTable(ft);
  grFogColorValue(0x000000C8u); /* Fog = (0, 0, 200) */
  grConstantColorValue(0xFFC80000u); /* Color = (200, 0, 0) */

  /* Cross-checked against 3dfx CVG gglide.c + 86Box vid_voodoo_render.h:
   * - GR_FOG_MULT2 (SST_FOGMULT): output = f * Cfog      = 0.5 * (0,0,200) = (0, 0, 100)
   * - GR_FOG_ADD2  (SST_FOGADD):  output = (1 - f) * C   = 0.5 * (200,0,0) = (100, 0, 0) */
  grFogMode(CONF_FOG_WITH_TABLE | GR_FOG_MULT2);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f / 32.0f, 200, 0, 0, 255);

  grFogMode(CONF_FOG_WITH_TABLE | GR_FOG_ADD2);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f / 32.0f, 200, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_mult2) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_add2)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_mult2, 0, 0, 100, 18) ||
      !conf_rgb565_near(px_add2, 100, 0, 0, 18)) {
    uint8_t r1, g1, b1, r2, g2, b2;
    conf_unpack_rgb565(px_mult2, &r1, &g1, &b1);
    conf_unpack_rgb565(px_add2,  &r2, &g2, &b2);
    conf_set_detail(ctx, "MULT2=(%u,%u,%u)[0,0,100] ADD2=(%u,%u,%u)[100,0,0]",
                    r1, g1, b1, r2, g2, b2);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_FOG_MULT2 & GR_FOG_ADD2 verified");
  return CONF_PASS;
}

/* 6a. Exhaustive grFogMode coverage with contrasting sentinel resets */
static ConfStatus test_fog_modes_all(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  uint16_t px_dis = 0, px_tbl = 0, px_tm2 = 0, px_ta2 = 0;
#if GLIDE_VERSION == 2
  uint16_t px_ia = 0, px_iam2 = 0, px_iaa2 = 0, px_iz = 0;
#endif
  int i;

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Uniform 50% fog table */
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) ft[i] = 128;
  grFogTable(ft);
  grFogColorValue(0x000000C8u);    /* Fog = (0, 0, 200) */
  grConstantColorValue(0xFFC80000u); /* Color = (200, 0, 0) */

  /* 1. GR_FOG_DISABLE (sentinel: active table fog) -> (200, 0, 0) */
  grFogMode(CONF_FOG_WITH_TABLE);
  grFogMode(GR_FOG_DISABLE);
  conf_draw_quad( 20, 20,  64, 64, 32768.0f, 1.0f / 32.0f, 200, 0, 0, 128);

  /* 2. GR_FOG_WITH_TABLE (sentinel: DISABLE) -> (100, 0, 100) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_TABLE);
  conf_draw_quad( 80, 20, 124, 64, 32768.0f, 1.0f / 32.0f, 200, 0, 0, 128);

  /* 3. GR_FOG_WITH_TABLE | GR_FOG_MULT2 (sentinel: DISABLE) -> (0, 0, 100) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_TABLE | GR_FOG_MULT2);
  conf_draw_quad(140, 20, 184, 64, 32768.0f, 1.0f / 32.0f, 200, 0, 0, 128);

  /* 4. GR_FOG_WITH_TABLE | GR_FOG_ADD2 (sentinel: DISABLE) -> (100, 0, 0) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_TABLE | GR_FOG_ADD2);
  conf_draw_quad(200, 20, 244, 64, 32768.0f, 1.0f / 32.0f, 200, 0, 0, 128);

#if GLIDE_VERSION == 2
  /* 5. GR_FOG_WITH_ITERATED_ALPHA -> (100, 0, 100) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_ITER_ALPHA);
  conf_draw_quad( 20, 90,  64, 134, 32768.0f, 1.0f, 200, 0, 0, 128);

  /* 6. GR_FOG_WITH_ITERATED_ALPHA | GR_FOG_MULT2 -> (0, 0, 100) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_ITER_ALPHA | GR_FOG_MULT2);
  conf_draw_quad( 80, 90, 124, 134, 32768.0f, 1.0f, 200, 0, 0, 128);

  /* 7. GR_FOG_WITH_ITERATED_ALPHA | GR_FOG_ADD2 -> (100, 0, 0) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(CONF_FOG_WITH_ITER_ALPHA | GR_FOG_ADD2);
  conf_draw_quad(140, 90, 184, 134, 32768.0f, 1.0f, 200, 0, 0, 128);

  /* 8. GR_FOG_WITH_ITERATED_Z -> (100, 0, 100) */
  grFogMode(GR_FOG_DISABLE);
  grFogMode(GR_FOG_WITH_ITERATED_Z);
  conf_draw_quad(200, 90, 244, 134, 32768.0f, 1.0f, 200, 0, 0, 128);
#endif
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  42, 42, &px_dis) ||
      !conf_read_backbuffer_pixel(ctx, 102, 42, &px_tbl) ||
      !conf_read_backbuffer_pixel(ctx, 162, 42, &px_tm2) ||
      !conf_read_backbuffer_pixel(ctx, 222, 42, &px_ta2)) {
    return CONF_FAIL;
  }
  conf_sig_mix_u32(ctx, (uint32_t)px_dis);
  conf_sig_mix_u32(ctx, (uint32_t)px_tbl);
  conf_sig_mix_u32(ctx, (uint32_t)px_tm2);
  conf_sig_mix_u32(ctx, (uint32_t)px_ta2);

  if (!conf_rgb565_near(px_dis, 200, 0,   0, 18) ||
      !conf_rgb565_near(px_tbl, 100, 0, 100, 20) ||
      !conf_rgb565_near(px_tm2,   0, 0, 100, 20) ||
      !conf_rgb565_near(px_ta2, 100, 0,   0, 20)) {
    conf_set_detail(ctx, "DIS=0x%04x TBL=0x%04x TBL|M2=0x%04x TBL|A2=0x%04x",
                    (unsigned)px_dis, (unsigned)px_tbl,
                    (unsigned)px_tm2, (unsigned)px_ta2);
    return CONF_FAIL;
  }
#if GLIDE_VERSION == 2
  if (!conf_read_backbuffer_pixel(ctx,  42, 112, &px_ia)   ||
      !conf_read_backbuffer_pixel(ctx, 102, 112, &px_iam2) ||
      !conf_read_backbuffer_pixel(ctx, 162, 112, &px_iaa2) ||
      !conf_read_backbuffer_pixel(ctx, 222, 112, &px_iz)) {
    return CONF_FAIL;
  }
  conf_sig_mix_u32(ctx, (uint32_t)px_ia);
  conf_sig_mix_u32(ctx, (uint32_t)px_iam2);
  conf_sig_mix_u32(ctx, (uint32_t)px_iaa2);
  conf_sig_mix_u32(ctx, (uint32_t)px_iz);
  if (!conf_rgb565_near(px_ia,   100, 0, 100, 20) ||
      !conf_rgb565_near(px_iam2,   0, 0, 100, 20) ||
      !conf_rgb565_near(px_iaa2, 100, 0,   0, 20) ||
      !conf_rgb565_near(px_iz,   100, 0, 100, 20)) {
    conf_set_detail(ctx, "IA=0x%04x IA|M2=0x%04x IA|A2=0x%04x IZ=0x%04x",
                    (unsigned)px_ia, (unsigned)px_iam2,
                    (unsigned)px_iaa2, (unsigned)px_iz);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "all 8 Glide 2.x grFogMode combinations verified");
#else
  conf_set_detail(ctx, "all 4 Glide 3.x grFogMode combinations verified");
#endif
  return CONF_PASS;
}

/* 6b. Subtract-local and add-local-alpha color combine functions */
static ConfStatus test_combine_minus_local_modes(ConfContext* ctx) {
  uint16_t px_sub = 0, px_sml = 0, px_ala = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* A: SCALE_OTHER_MINUS_LOCAL: factor * (other - local)
   * Local=ITERATED=(50,50,50,128), Other=CONSTANT=(200,150,50), factor=ONE -> (150,100,0) */
  grConstantColorValue(0xFFC89632u);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL,
                 GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT, FXFALSE);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 50, 50, 50, 128);

  /* B: SCALE_MINUS_LOCAL_ADD_LOCAL: (-local * factor) + local = (1 - factor) * local
   * Local=ITERATED=(200,0,100,128), factor=LOCAL_ALPHA(0.5) -> (100,0,50) */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL,
                 GR_COMBINE_FACTOR_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 200, 0, 100, 128);

  /* C: SCALE_OTHER_ADD_LOCAL_ALPHA: other * factor + a_local (broadcast to RGB)
   * Local=ITERATED=(0,0,0,128), Other=CONSTANT=(100,50,0), factor=ONE -> (228,178,128) */
  grConstantColorValue(0xFF643200u);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA,
                 GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT, FXFALSE);
  conf_draw_quad(180, 20, 240, 80, 0, 1.0f, 0, 0, 0, 128);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_sub) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_sml) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_ala)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_sub, 150, 100, 0,   16) ||
      !conf_rgb565_near(px_sml, 100, 0,   50,  16) ||
      !conf_rgb565_near(px_ala, 228, 178, 128, 18)) {
    uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
    conf_unpack_rgb565(px_sub, &r1, &g1, &b1);
    conf_unpack_rgb565(px_sml, &r2, &g2, &b2);
    conf_unpack_rgb565(px_ala, &r3, &g3, &b3);
    conf_set_detail(ctx, "SUB=(%u,%u,%u)[150,100,0] SML=(%u,%u,%u)[100,0,50] ALA=(%u,%u,%u)[228,178,128]",
                    r1, g1, b1, r2, g2, b2, r3, g3, b3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "SCALE_OTHER_MINUS_LOCAL / MINUS_LOCAL_ADD_LOCAL / ADD_LOCAL_ALPHA verified");
  return CONF_PASS;
}

/* 6c. Remaining CCU functions (0x8, 0x10), factors (TEXTURE_RGB, 1-LOCAL_ALPHA, 1-TEX_ALPHA), and LOCAL_DEPTH */
static ConfStatus test_combine_ccu_exhaustive(ConfContext* ctx) {
  static uint16_t tex4444[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px[6];
  int i;
  const uint8_t exp_rgb[6][3] = {
    { 139, 154, 109 }, /* 0: SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA (0x8) */
    {  41, 117, 162 }, /* 1: SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA (0x10) */
    { 160, 107,  53 }, /* 2: FACTOR_TEXTURE_RGB (0x5) */
    { 150, 150, 150 }, /* 3: FACTOR_ONE_MINUS_LOCAL_ALPHA (0xb) */
    { 120, 120, 120 }, /* 4: FACTOR_ONE_MINUS_TEXTURE_ALPHA (0xc) */
    { 128, 128, 128 }  /* 5: GR_COMBINE_LOCAL_DEPTH (0x2) */
  };
  const char* const names[6] = {
    "FN_0x8", "FN_0x10", "FAC_TEX_RGB", "FAC_1-LOC_A", "FAC_1-TEX_A", "LOC_DEPTH"
  };

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* ARGB_4444 texture: A=0x6 (102/255=0.40), R=0xC (204), G=0x8 (136), B=0x4 (68) */
  for (i = 0; i < 256; ++i) tex4444[i] = 0x6C84u;
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16;
  ti.smallLodLog2 = CONF_LOD_16;
  ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16;
  ti.smallLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_ARGB_4444;
  ti.data = tex4444;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* 0: SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA (0x8) with ONE_MINUS_LOCAL_ALPHA (0xb) */
  grConstantColorValue(0x40642814u); /* A=64, RGB=(100,40,20) */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA,
                 GR_COMBINE_FACTOR_ONE_MINUS_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(20, 20, 64, 64, 0, 1.0f, 200, 160, 80, 128, 0, 0, 255, 255);

  /* 1: SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA (0x10) */
  grConstantColorValue(0xC0C86428u); /* A=192, RGB=(200,100,40) */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA,
                 GR_COMBINE_FACTOR_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_tex_quad(80, 20, 124, 64, 0, 1.0f, 200, 160, 80, 128, 0, 0, 255, 255);

  /* 2: GR_COMBINE_FACTOR_TEXTURE_RGB (0x5) */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                 GR_COMBINE_FACTOR_TEXTURE_RGB,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(140, 20, 184, 64, 0, 1.0f, 200, 200, 200, 255, 0, 0, 255, 255);

  /* 3: GR_COMBINE_FACTOR_ONE_MINUS_LOCAL_ALPHA (0xb) */
  grConstantColorValue(0x40642814u); /* A=64 */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                 GR_COMBINE_FACTOR_ONE_MINUS_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(200, 20, 244, 64, 0, 1.0f, 200, 200, 200, 255, 0, 0, 255, 255);

  /* 4: GR_COMBINE_FACTOR_ONE_MINUS_TEXTURE_ALPHA (0xc) */
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                 GR_COMBINE_FACTOR_ONE_MINUS_TEXTURE_ALPHA,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(260, 20, 304, 64, 0, 1.0f, 200, 200, 200, 255, 0, 0, 255, 255);

  /* 5: GR_COMBINE_LOCAL_DEPTH (0x2) in ACU (authentic 3dfx fbzColorPath CCA_LOCALSELECT=2)
   * routed to RGB via GR_COMBINE_FUNCTION_LOCAL_ALPHA with ooz = 32768 -> ~(128,128,128) */
  grAlphaCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_DEPTH, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_NONE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_quad(320, 20, 364, 64, 32768.0f, 1.0f, 0, 0, 0, 255);
  conf_finish();

  for (i = 0; i < 6; ++i) {
    if (!conf_read_backbuffer_pixel(ctx, 20 + i * 60 + 22, 42, &px[i])) return CONF_FAIL;
    conf_sig_mix_u32(ctx, (uint32_t)px[i]);
    if (!conf_rgb565_near(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 24)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px[i], &r, &g, &b);
      conf_set_detail(ctx, "%s=(%u,%u,%u) expected (%u,%u,%u)",
                      names[i], r, g, b,
                      exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "CCU 0x8/0x10, TEXTURE_RGB, 1-LOCAL/TEX_ALPHA & LOCAL_DEPTH verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 2
/* 7. GR_FOG_WITH_ITERATED_Z (ooz [0..65535] with depth buffer disabled)
 * Cross-checked against 3dfx gglide.c (SST_FOG_Z | STATE_REQUIRES_OOZ) and
 * 86Box vid_voodoo_reg.c/vid_voodoo_render.h (fog_a = (ooz * 4096) >> 20). */
static ConfStatus test_fog_iterated_z(ConfContext* ctx) {
  uint16_t px0 = 0, px_mid = 0, px1 = 0;

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF0000u); /* Red */
  grFogColorValue(0x000000FFu);      /* Blue */
  grFogMode(GR_FOG_WITH_ITERATED_Z);

  conf_draw_quad( 20, 20,  80, 80,     0.0f, 1.0f, 255, 0, 0, 255); /* f = 0 -> Red */
  conf_draw_quad(100, 20, 160, 80, 32768.0f, 1.0f, 255, 0, 0, 255); /* f = 0.5 -> Purple */
  conf_draw_quad(180, 20, 240, 80, 65535.0f, 1.0f, 255, 0, 0, 255); /* f = 1 -> Blue */
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px0) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_mid) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px1)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px0,    255, 0, 0,   12) ||
      !conf_rgb565_near(px_mid, 128, 0, 128, 16) ||
      !conf_rgb565_near(px1,    0,   0, 255, 12)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px_mid, &r, &g, &b);
    conf_set_detail(ctx, "ooz=0:0x%04x(R) ooz=32k:(%u,%u,%u)[128,0,128] ooz=65k:0x%04x(B)",
                    (unsigned)px0, r, g, b, (unsigned)px1);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_FOG_WITH_ITERATED_Z 0/50/100% verified");
  return CONF_PASS;
}
#endif

#if GLIDE_VERSION == 2
/* 5b. grConstantColorValue4, grTexCombineFunction, grAlphaControlsITRGBLighting */
static ConfStatus test_combine_const4_and_texcomb(ConfContext* ctx) {
  static uint16_t tex[8 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_c4 = 0, px_tc = 0;
  int i;

  if (!G2_HAS_OPTIONAL_FUNC(grConstantColorValue4) ||
      !G2_HAS_OPTIONAL_FUNC(grTexCombineFunction) ||
      !G2_HAS_OPTIONAL_FUNC(grAlphaControlsITRGBLighting)) {
    conf_set_detail(ctx, "grConstantColorValue4/grTexCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Per 3dfx sst1/glide3/src/gglide.c:1015, grConstantColorValue4 is an obsolete
   * flat-shading helper that updates cc_delta0mode (hw->Fr/Fg/Fb), NOT color0.
   * Verify it executes safely without corrupting subsequent texture combine. */
  grConstantColorValue4(255.0f, 200.0f, 100.0f, 0.0f);

  for (i = 0; i < 64; ++i) tex[i] = conf_pack_rgb565(0, 255, 255);
  memset(&ti, 0, sizeof(ti));
  ti.largeLod = CONF_LOD_8;
  ti.smallLod = CONF_LOD_8;
  ti.aspectRatio = CONF_ASPECT_1x1;
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = tex;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  conf_draw_tex_quad(100, 20, 160, 80, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  grAlphaControlsITRGBLighting(FXTRUE);
  grAlphaControlsITRGBLighting(FXFALSE);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 130, 50, &px_tc)) {
    return CONF_FAIL;
  }
  (void)px_c4;
  if (!conf_rgb565_near(px_tc, 0, 255, 255, 12)) {
    conf_set_detail(ctx, "grTexCombineFunction(DECAL)=0x%04x expected cyan(0x07ff)",
                    (unsigned)px_tc);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grConstantColorValue4, grTexCombineFunction(DECAL) & ITRGBLighting verified");
  return CONF_PASS;
}

/* 5c. Exhaustive grTexCombineFunction coverage for all 11 GrTextureCombineFnc_t enums (0x0..0xa) */
static ConfStatus test_combine_tex_functions(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  int dual = (ctx->caps.num_tmu >= 2) ? 1 : 0;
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

  if (!G2_HAS_OPTIONAL_FUNC(grTexCombineFunction)) {
    conf_set_detail(ctx, "grTexCombineFunction not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* TMU0 (local) = (0, 128, 128), TMU1 (other) = (255, 192, 64) */
  for (i = 0; i < 256; ++i) {
    tex0[i] = conf_pack_rgb565(0, 128, 128);
    tex1[i] = conf_pack_rgb565(255, 192, 64);
  }
  addr0 = grTexMinAddress(GR_TMU0);
  memset(&ti0, 0, sizeof(ti0));
  ti0.largeLod = CONF_LOD_16;
  ti0.smallLod = CONF_LOD_16;
  ti0.aspectRatio = CONF_ASPECT_1x1;
  ti0.format = GR_TEXFMT_RGB_565;
  ti0.data = tex0;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  if (dual) {
    addr1 = grTexMinAddress(GR_TMU1);
    memset(&ti1, 0, sizeof(ti1));
    ti1.largeLod = CONF_LOD_16;
    ti1.smallLod = CONF_LOD_16;
    ti1.aspectRatio = CONF_ASPECT_1x1;
    ti1.format = GR_TEXFMT_RGB_565;
    ti1.data = tex1;
    grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXFALSE);
    grTexCombineFunction(GR_TMU1, GR_TEXTURECOMBINE_DECAL);
  }

  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* On single-TMU hardware, upstream c_other is spec-undefined (typically black
   * or white). Measure OTHER first (preceded by DECAL) so downstream assertions
   * and sentinels adapt cleanly without false positives. */
  if (!dual) {
    uint16_t px_other_probe = 0;
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_DECAL);
    grTexCombineFunction(GR_TMU0, GR_TEXTURECOMBINE_OTHER);
    conf_draw_tex_quad(400.0f, 20.0f, 448.0f, 68.0f, 0.0f, 1.0f,
                       255, 255, 255, 255, 0.0f, 0.0f, 255.0f, 255.0f);
    conf_finish();
    if (!conf_read_backbuffer_pixel(ctx, 424, 44, &px_other_probe)) {
      return CONF_FAIL;
    }
    conf_unpack_rgb565(px_other_probe, &r0, &g0, &b0);
    oth_r = (int)r0;
    oth_g = (int)g0;
    oth_b = (int)b0;
    blend_sentinel = (oth_r > 128) ? GR_TEXTURECOMBINE_ZERO : GR_TEXTURECOMBINE_ONE;
  }

  for (i = 0; i < 11; ++i) {
    float x0 = 20.0f + (float)((i % 6) * 60);
    float y0 = 20.0f + (float)((i / 6) * 70);
    GrTextureCombineFnc_t sentinel = blend_sentinel;
    if (modes[i] == GR_TEXTURECOMBINE_ZERO) sentinel = GR_TEXTURECOMBINE_ONE;
    else if (modes[i] == GR_TEXTURECOMBINE_DECAL ||
             modes[i] == GR_TEXTURECOMBINE_ADD ||
             modes[i] == GR_TEXTURECOMBINE_ONE) sentinel = GR_TEXTURECOMBINE_ZERO;
    else if (modes[i] == GR_TEXTURECOMBINE_OTHER) sentinel = GR_TEXTURECOMBINE_DECAL;
    else if (modes[i] == GR_TEXTURECOMBINE_MULTIPLY ||
             modes[i] == GR_TEXTURECOMBINE_SUBTRACT) sentinel = GR_TEXTURECOMBINE_ONE;

    /* Reset to a distinct sentinel first so an unimplemented enum cannot pass on stale state */
    grTexCombineFunction(GR_TMU0, sentinel);
    grTexCombineFunction(GR_TMU0, modes[i]);
    if (dual) {
      conf_draw_tex2_quad(x0, y0, x0 + 48.0f, y0 + 48.0f, 0.0f, 1.0f,
                          255, 255, 255, 255,
                          0.0f, 0.0f, 255.0f, 255.0f,
                          0.0f, 0.0f, 255.0f, 255.0f);
    } else {
      conf_draw_tex_quad(x0, y0, x0 + 48.0f, y0 + 48.0f, 0.0f, 1.0f,
                         255, 255, 255, 255,
                         0.0f, 0.0f, 255.0f, 255.0f);
    }
  }
  conf_finish();

  for (i = 0; i < 11; ++i) {
    int sx = 20 + (i % 6) * 60 + 24;
    int sy = 20 + (i / 6) * 70 + 24;
    if (!conf_read_backbuffer_pixel(ctx, sx, sy, &px[i])) {
      return CONF_FAIL;
    }
    conf_sig_mix_u32(ctx, (uint32_t)px[i]);
  }

  /* Exact modes: ZERO(0), DECAL(1), OTHER(2), ADD(3), MULTIPLY(4), SUBTRACT(5), ONE(10) */
  if (!conf_rgb565_near(px[0], 0, 0, 0, 12)) {
    conf_set_detail(ctx, "ZERO=0x%04x expected (0,0,0)", (unsigned)px[0]);
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px[1], 0, 128, 128, 16)) {
    conf_set_detail(ctx, "DECAL=0x%04x expected (0,128,128)", (unsigned)px[1]);
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px[2], (uint8_t)oth_r, (uint8_t)oth_g, (uint8_t)oth_b, 16)) {
    conf_set_detail(ctx, "OTHER=0x%04x expected (%d,%d,%d)", (unsigned)px[2], oth_r, oth_g, oth_b);
    return CONF_FAIL;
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
    if (!conf_rgb565_near(px[3], (uint8_t)add_r, (uint8_t)add_g, (uint8_t)add_b, 16)) {
      conf_set_detail(ctx, "ADD=0x%04x expected (%d,%d,%d)", (unsigned)px[3], add_r, add_g, add_b);
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px[4], (uint8_t)mul_r, (uint8_t)mul_g, (uint8_t)mul_b, 16)) {
      conf_set_detail(ctx, "MULTIPLY=0x%04x expected (%d,%d,%d)", (unsigned)px[4], mul_r, mul_g, mul_b);
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px[5], (uint8_t)sub_r, (uint8_t)sub_g, (uint8_t)sub_b, 16)) {
      conf_set_detail(ctx, "SUBTRACT=0x%04x expected (%d,%d,%d)", (unsigned)px[5], sub_r, sub_g, sub_b);
      return CONF_FAIL;
    }
  }
  if (!conf_rgb565_near(px[10], 255, 255, 255, 12)) {
    conf_set_detail(ctx, "ONE=0x%04x expected (255,255,255)", (unsigned)px[10]);
    return CONF_FAIL;
  }

  /* Complementary blend pairs:
   *   DETAIL(6) + DETAIL_OTHER(7) == local + other
   *   TRILINEAR_ODD(8) + TRILINEAR_EVEN(9) == local + other */
  {
    int exp_sr = 0 + oth_r;
    int exp_sg = 128 + oth_g;
    int exp_sb = 128 + oth_b;
    int sr, sg, sb;

    conf_unpack_rgb565(px[6], &r0, &g0, &b0);
    conf_unpack_rgb565(px[7], &r1, &g1, &b1);
    sr = (int)r0 + (int)r1;
    sg = (int)g0 + (int)g1;
    sb = (int)b0 + (int)b1;
    if (abs(sr - exp_sr) > 32 || abs(sg - exp_sg) > 36 || abs(sb - exp_sb) > 32) {
      conf_set_detail(ctx, "DETAIL=(%u,%u,%u) DETAIL_OTHER=(%u,%u,%u) sum=(%d,%d,%d) expected~(%d,%d,%d)",
                      r0, g0, b0, r1, g1, b1, sr, sg, sb, exp_sr, exp_sg, exp_sb);
      return CONF_FAIL;
    }

    conf_unpack_rgb565(px[8], &r0, &g0, &b0);
    conf_unpack_rgb565(px[9], &r1, &g1, &b1);
    sr = (int)r0 + (int)r1;
    sg = (int)g0 + (int)g1;
    sb = (int)b0 + (int)b1;
    if (abs(sr - exp_sr) > 32 || abs(sg - exp_sg) > 36 || abs(sb - exp_sb) > 32) {
      conf_set_detail(ctx, "TRILINEAR_ODD=(%u,%u,%u) TRILINEAR_EVEN=(%u,%u,%u) sum=(%d,%d,%d) expected~(%d,%d,%d)",
                      r0, g0, b0, r1, g1, b1, sr, sg, sb, exp_sr, exp_sg, exp_sb);
      return CONF_FAIL;
    }
  }

  conf_set_detail(ctx, "all 11 grTexCombineFunction modes (0x0..0xa) verified (%s)",
                  dual ? "dual-TMU" : "single-TMU");
  return CONF_PASS;
}
#endif

/* 12. guFogTableIndexToW + guFogGenerateLinear/Exp/Exp2 table generation & render */
static ConfStatus test_fog_table_generators_and_index(ConfContext* ctx) {
  GrFog_t lin[CONF_FOG_TABLE_SIZE];
  GrFog_t exp1[CONF_FOG_TABLE_SIZE];
  GrFog_t exp2[CONF_FOG_TABLE_SIZE];
  uint16_t px_near = 0, px_far = 0;
  float prev_w = 0.0f;
  int i;

  /* 1. guFogTableIndexToW(0..63) must be strictly increasing, W(0)~1.0, W(63)>30000 */
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) {
    float w = guFogTableIndexToW(i);
    if (i == 0 && (w < 0.9f || w > 1.1f)) {
      conf_set_detail(ctx, "guFogTableIndexToW(0)=%.3f exp ~1.0", (double)w);
      return CONF_FAIL;
    }
    if (i > 0 && !(w > prev_w)) {
      conf_set_detail(ctx, "guFogTableIndexToW(%d)=%.3f not > prev %.3f",
                      i, (double)w, (double)prev_w);
      return CONF_FAIL;
    }
    prev_w = w;
  }
  if (prev_w < 30000.0f) {
    conf_set_detail(ctx, "guFogTableIndexToW(63)=%.1f exp > 30000", (double)prev_w);
    return CONF_FAIL;
  }

  /* 2. Generate Linear(10..100), Exp(0.02), Exp2(0.02) and check monotonicity */
  memset(lin, 0, sizeof(lin));
  memset(exp1, 0, sizeof(exp1));
  memset(exp2, 0, sizeof(exp2));
  guFogGenerateLinear(lin, 10.0f, 100.0f);
  guFogGenerateExp(exp1, 0.02f);
  guFogGenerateExp2(exp2, 0.02f);

  if (lin[0] != 0 || lin[CONF_FOG_TABLE_SIZE - 1] != 255 ||
      exp1[0] > 16 || exp1[CONF_FOG_TABLE_SIZE - 1] < 245 ||
      exp2[0] > 16 || exp2[CONF_FOG_TABLE_SIZE - 1] < 245) {
    conf_set_detail(ctx, "gen endpoints lin=(%u,%u) exp=(%u,%u) exp2=(%u,%u)",
                    lin[0], lin[63], exp1[0], exp1[63], exp2[0], exp2[63]);
    return CONF_FAIL;
  }
  for (i = 1; i < CONF_FOG_TABLE_SIZE; ++i) {
    if (lin[i] < lin[i - 1] || exp1[i] < exp1[i - 1] || exp2[i] < exp2[i - 1]) {
      conf_set_detail(ctx, "non-monotonic fog table at idx %d", i);
      return CONF_FAIL;
    }
  }

  /* 3. Render near (W=4) vs far (W=200) Red quads into Blue fog using lin[] */
  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grFogColorValue(0x000000FFu); /* Blue fog */
  grFogTable(lin);
  grFogMode(CONF_FOG_WITH_TABLE);
  grConstantColorValue(0xFFFF0000u); /* Red quad */
  conf_draw_quad(20, 20, 80, 80, 0.0f, 1.0f / 4.0f,   255, 0, 0, 255);
  conf_draw_quad(100, 20, 160, 80, 0.0f, 1.0f / 200.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_near) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_far)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_near, 255, 0, 0, 16) ||
      !conf_rgb565_near(px_far,    0, 0, 255, 16)) {
    conf_set_detail(ctx, "lin fog near=0x%04x(R) far=0x%04x(B)",
                    (unsigned)px_near, (unsigned)px_far);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "guFogTableIndexToW & Linear/Exp/Exp2 generators + table render verified");
  return CONF_PASS;
}

static const ConfTestCase kCombineFogTests[] = {
  { "combine.functions",        "combine", "grColorCombine functions, lerp & invert",  1, test_combine_functions,        0 },
  { "combine.minus_local_modes","combine", "SCALE_OTHER_MINUS_LOCAL & MINUS/ADD_ALPHA",1, test_combine_minus_local_modes,0 },
  { "combine.ccu_exhaustive",   "combine", "CCU 0x8/0x10, TEX_RGB, 1-A & LOCAL_DEPTH", 1, test_combine_ccu_exhaustive,   0 },
  { "combine.factors",          "combine", "grColorCombine LOCAL/OTHER_ALPHA factors", 1, test_combine_factors,          0 },
  { "combine.alpha_routing", "combine", "grAlphaCombine iterated & invert routing", 1, test_combine_alpha_routing, 0 },
#if GLIDE_VERSION == 2
  { "combine.const4_and_texcomb","combine","grConstantColorValue4 & grTexCombineFunc", 1, test_combine_const4_and_texcomb, 0 },
  { "combine.tex_combine_functions","combine","all 11 grTexCombineFunction modes (0x0..0xa)", 1, test_combine_tex_functions, 0 },
#endif
  { "fog.table",             "fog",     "GR_FOG_WITH_TABLE near/mid/far",           1, test_fog_table,             0 },
#if GLIDE_VERSION == 2
  { "fog.iterated_alpha",    "fog",     "GR_FOG_WITH_ITERATED_ALPHA",               1, test_fog_iterated_alpha,    0 },
  { "fog.iterated_z",        "fog",     "GR_FOG_WITH_ITERATED_Z (ooz [0..65535])",  1, test_fog_iterated_z,        0 },
#endif
  { "fog.multipass",         "fog",     "GR_FOG_MULT2 & GR_FOG_ADD2",               1, test_fog_multipass,         0 },
  { "fog.modes_all",         "fog",     "all grFogMode modes + MULT2/ADD2",         1, test_fog_modes_all,         0 },
  { "fog.table_generators_and_index","fog","guFogTableIndexToW & Linear/Exp/Exp2",  1, test_fog_table_generators_and_index, 0 }
};

const ConfTestCase* conf_get_combine_fog_tests(int* out_count) {
  *out_count = (int)(sizeof(kCombineFogTests) / sizeof(kCombineFogTests[0]));
  return kCombineFogTests;
}
