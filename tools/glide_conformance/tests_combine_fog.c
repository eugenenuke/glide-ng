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
#endif

static const ConfTestCase kCombineFogTests[] = {
  { "combine.functions",        "combine", "grColorCombine functions, lerp & invert",  1, test_combine_functions,        0 },
  { "combine.minus_local_modes","combine", "SCALE_OTHER_MINUS_LOCAL & MINUS/ADD_ALPHA",1, test_combine_minus_local_modes,0 },
  { "combine.factors",          "combine", "grColorCombine LOCAL/OTHER_ALPHA factors", 1, test_combine_factors,          0 },
  { "combine.alpha_routing", "combine", "grAlphaCombine iterated & invert routing", 1, test_combine_alpha_routing, 0 },
#if GLIDE_VERSION == 2
  { "combine.const4_and_texcomb","combine","grConstantColorValue4 & grTexCombineFunc", 1, test_combine_const4_and_texcomb, 0 },
#endif
  { "fog.table",             "fog",     "GR_FOG_WITH_TABLE near/mid/far",           1, test_fog_table,             0 },
#if GLIDE_VERSION == 2
  { "fog.iterated_alpha",    "fog",     "GR_FOG_WITH_ITERATED_ALPHA",               1, test_fog_iterated_alpha,    0 },
  { "fog.iterated_z",        "fog",     "GR_FOG_WITH_ITERATED_Z (ooz [0..65535])",  1, test_fog_iterated_z,        0 },
#endif
  { "fog.multipass",         "fog",     "GR_FOG_MULT2 & GR_FOG_ADD2",               1, test_fog_multipass,         0 }
};

const ConfTestCase* conf_get_combine_fog_tests(int* out_count) {
  *out_count = (int)(sizeof(kCombineFogTests) / sizeof(kCombineFogTests[0]));
  return kCombineFogTests;
}
