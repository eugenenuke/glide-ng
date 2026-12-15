/*
 * tests_vsa100.c - Glide 3.x VSA-100 / Napalm extension conformance tests
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"
#include <stdlib.h>

#if GLIDE_VERSION == 3

#ifndef GR_LOD_LOG2_512
#  define GR_LOD_LOG2_512 0x9
#endif
#ifndef GR_LOD_LOG2_1024
#  define GR_LOD_LOG2_1024 0xa
#endif

static GrProc get_ext_proc(const char* name) {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s", name);
  return grGetProcAddress(buf);
}

static void setup_tex0_decal(void) {
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
}

static void setup_tex0_decal_with_alpha(void) {
  setup_tex0_decal();
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
}

static void init_tex_info(GrTexInfo* ti, GrLOD_t lod, GrAspectRatio_t aspect,
                          GrTextureFormat_t fmt, void* data) {
  memset(ti, 0, sizeof(*ti));
  ti->smallLodLog2 = lod;
  ti->largeLodLog2 = lod;
  ti->aspectRatioLog2 = aspect;
  ti->format = fmt;
  ti->data = data;
}

/* 1. VSA-100 TEXFMT: DXT3 explicit 4-bit alpha + DXT5 interpolated alpha */
static ConfStatus test_ext_vsa100_dxt3_dxt5(ConfContext* ctx) {
  static uint8_t dxt3[4 * 16]; /* 8x8 = 2x2 blocks * 16B */
  static uint8_t dxt5[4 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px3 = 0, px5 = 0;
  int b, k;

  if (!ctx->caps.has_ext_texfmt) {
    conf_set_detail(ctx, "TEXFMT extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal_with_alpha();
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  /* DXT3: alpha nibbles = 0x8 (~53% alpha), color c0 = RGB565 Red (0xF800) */
  for (b = 0; b < 4; ++b) {
    uint8_t* blk = &dxt3[b * 16];
    for (k = 0; k < 8; ++k) blk[k] = 0x88u;
    blk[8] = 0x00u; blk[9] = 0xF8u;
    blk[10] = 0x1Fu; blk[11] = 0x00u;
    blk[12] = blk[13] = blk[14] = blk[15] = 0x00u;
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_ARGB_CMP_DXT3, dxt3);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 84, 84, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  /* DXT5: a0=128, a1=128 -> 50% alpha, color c0 = RGB565 Green (0x07E0) */
  for (b = 0; b < 4; ++b) {
    uint8_t* blk = &dxt5[b * 16];
    blk[0] = 0x80u; blk[1] = 0x80u;
    for (k = 2; k < 8; ++k) blk[k] = 0x00u;
    blk[8] = 0xE0u; blk[9] = 0x07u;
    blk[10] = 0x1Fu; blk[11] = 0x00u;
    blk[12] = blk[13] = blk[14] = blk[15] = 0x00u;
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_ARGB_CMP_DXT5, dxt5);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(100, 20, 164, 84, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 52, 52, &px3) ||
      !conf_read_backbuffer_pixel(ctx, 132, 52, &px5)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px3, 136, 0, 119, 22) ||
      !conf_rgb565_near(px5, 0, 128, 127, 22)) {
    conf_set_detail(ctx, "DXT3=0x%04x(exp ~136,0,119) DXT5=0x%04x(exp ~0,128,127)",
                    (unsigned)px3, (unsigned)px5);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 DXT3 and DXT5 RGB+Alpha decode verified");
  return CONF_PASS;
}

/* 2. VSA-100 TEXFMT: FXT1 CC_CHROMA (mode=2) decode */
static ConfStatus test_ext_vsa100_fxt1(ConfContext* ctx) {
  static uint32_t fxt1[2 * 4]; /* Two stacked 8x4 blocks -> 8x8 */
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_left = 0, px_right = 0;
  int blk;

  if (!ctx->caps.has_ext_texfmt) {
    conf_set_detail(ctx, "TEXFMT extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* CC_CHROMA mode=2 (bits 125..127 = 010 -> cc[3] = 2u << 29):
   * pal[0] at bits 64..78 = Red RGB555 (0x7C00), pal[1] at 79..93 = Green RGB555 (0x03E0)
   * left 4x4 (cc[0]) all index 0 -> Red; right 4x4 (cc[1]) all index 1 -> Green */
  for (blk = 0; blk < 2; ++blk) {
    fxt1[blk * 4 + 0] = 0x00000000u;
    fxt1[blk * 4 + 1] = 0x55555555u;
    fxt1[blk * 4 + 2] = 0x7C00u | (0x03E0u << 15);
    fxt1[blk * 4 + 3] = (2u << 29);
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_ARGB_CMP_FXT1, fxt1);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_left) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_right)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_left, 255, 0, 0, 14) ||
      !conf_rgb565_near(px_right, 0, 255, 0, 14)) {
    conf_set_detail(ctx, "FXT1 CC_CHROMA left=0x%04x(red) right=0x%04x(green)",
                    (unsigned)px_left, (unsigned)px_right);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 FXT1 CC_CHROMA decode verified");
  return CONF_PASS;
}

/* 3. VSA-100 TEXFMT: ARGB_8888 and YUYV_422 formats */
static ConfStatus test_ext_vsa100_argb8888_yuyv(ConfContext* ctx) {
  static uint32_t tex8888[8 * 8];
  static uint8_t  texYuyv[8 * 8 * 2];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px8 = 0, pxY = 0;
  uint8_t ry, gy, by;
  int i;

  if (!ctx->caps.has_ext_texfmt) {
    conf_set_detail(ctx, "TEXFMT extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal_with_alpha();
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  for (i = 0; i < 64; ++i) tex8888[i] = 0x80FF0000u; /* 50% alpha Red */
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_ARGB_8888, tex8888);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 84, 84, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  setup_tex0_decal();
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  /* Saturated Red in both BT.601 studio & full range: Y=82, U=90, V=240 */
  for (i = 0; i < 32; ++i) {
    texYuyv[i * 4 + 0] = 82u;
    texYuyv[i * 4 + 1] = 90u;
    texYuyv[i * 4 + 2] = 82u;
    texYuyv[i * 4 + 3] = 240u;
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_YUYV_422, texYuyv);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(100, 20, 164, 84, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 52, 52, &px8) ||
      !conf_read_backbuffer_pixel(ctx, 132, 52, &pxY)) {
    return CONF_FAIL;
  }
  conf_unpack_rgb565(pxY, &ry, &gy, &by);
  if (!conf_rgb565_near(px8, 128, 0, 127, 22) ||
      ry < 210 || gy > 35 || by > 35) {
    conf_set_detail(ctx, "ARGB8888=0x%04x(exp ~128,0,127) YUYV=(%u,%u,%u)(exp Red)",
                    (unsigned)px8, ry, gy, by);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 ARGB_8888 and YUYV_422 decode verified");
  return CONF_PASS;
}

/* 4. Large 512x512 texture (GR_LOD_LOG2_512) */
static ConfStatus test_ext_vsa100_large_tex_512(ConfContext* ctx) {
  uint16_t* tex;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_left = 0, px_right = 0;
  int x, y;

  if (ctx->caps.max_tex_size < 512) {
    conf_set_detail(ctx, "max_tex_size=%d < 512", ctx->caps.max_tex_size);
    return CONF_SKIP;
  }
  tex = (uint16_t*)malloc(512u * 512u * sizeof(uint16_t));
  if (!tex) {
    conf_set_detail(ctx, "malloc failed for 512x512 RGB565 buffer");
    return CONF_FAIL;
  }
  for (y = 0; y < 512; ++y) {
    uint16_t* row = tex + (size_t)y * 512u;
    for (x = 0; x < 256; ++x) row[x] = conf_pack_rgb565(255, 0, 0);
    for (x = 256; x < 512; ++x) row[x] = conf_pack_rgb565(0, 0, 255);
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  init_tex_info(&ti, GR_LOD_LOG2_512, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 180, 180, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();
  free(tex);

  if (!conf_read_backbuffer_pixel(ctx, 60, 100, &px_left) ||
      !conf_read_backbuffer_pixel(ctx, 140, 100, &px_right)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_left, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_right, 0, 0, 255, 12)) {
    conf_set_detail(ctx, "512x512 left=0x%04x(red) right=0x%04x(blue)",
                    (unsigned)px_left, (unsigned)px_right);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "512x512 GR_LOD_LOG2_512 upload & [0..256] UV verified");
  return CONF_PASS;
}

/* 5. VSA-100 COMBINE extensions + grAlphaBlendFunctionExt (SUB / REVSUB) */
static ConfStatus test_ext_vsa100_combine_ext(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_ColorCombineExt)(
      GrCCUColor_t, GrCombineMode_t, GrCCUColor_t, GrCombineMode_t,
      GrCCUColor_t, FxBool, GrCCUColor_t, FxBool, FxU32, FxBool);
  typedef void (FX_CALL *pfn_AlphaCombineExt)(
      GrACUColor_t, GrCombineMode_t, GrACUColor_t, GrCombineMode_t,
      GrACUColor_t, FxBool, GrACUColor_t, FxBool, FxU32, FxBool);
  typedef void (FX_CALL *pfn_TexColorCombineExt)(
      GrChipID_t, GrTCCUColor_t, GrCombineMode_t, GrTCCUColor_t, GrCombineMode_t,
      GrTCCUColor_t, FxBool, GrTCCUColor_t, FxBool, FxU32, FxBool);
  typedef void (FX_CALL *pfn_ConstantColorValueExt)(GrChipID_t, GrColor_t);
  typedef void (FX_CALL *pfn_AlphaBlendFunctionExt)(
      GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t,
      GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t);

  pfn_ColorCombineExt fn_cc = NULL;
  pfn_AlphaCombineExt fn_ac = NULL;
  pfn_TexColorCombineExt fn_tcc = NULL;
  pfn_ConstantColorValueExt fn_const = NULL;
  pfn_AlphaBlendFunctionExt fn_blend = NULL;
  GrProc p;
  uint16_t px_cc = 0, px_tmu = 0, px_sub = 0, px_rev = 0;

  if (!ctx->caps.has_ext_combine) {
    conf_set_detail(ctx, "COMBINE extension not advertised");
    return CONF_SKIP;
  }
  if ((p = get_ext_proc("grColorCombineExt")) == NULL) {
    conf_set_detail(ctx, "COMBINE advertised but grColorCombineExt missing");
    return CONF_FAIL;
  }
  memcpy(&fn_cc, &p, sizeof(fn_cc));
  if ((p = get_ext_proc("grAlphaCombineExt")) == NULL) return CONF_FAIL;
  memcpy(&fn_ac, &p, sizeof(fn_ac));
  if ((p = get_ext_proc("grTexColorCombineExt")) == NULL) return CONF_FAIL;
  memcpy(&fn_tcc, &p, sizeof(fn_tcc));
  if ((p = get_ext_proc("grConstantColorValueExt")) == NULL) return CONF_FAIL;
  memcpy(&fn_const, &p, sizeof(fn_const));
  if ((p = get_ext_proc("grAlphaBlendFunctionExt")) == NULL) return CONF_FAIL;
  memcpy(&fn_blend, &p, sizeof(fn_blend));

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Quad 1: ITRGB(20,40,60) + CONSTANT(100,80,40) = (120,120,100) via ColorCombineExt */
  grConstantColorValue(0xFF645028u);
  fn_cc(GR_CMBX_ITRGB, GR_FUNC_MODE_X,
        GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
        GR_CMBX_ZERO, FXTRUE,
        GR_CMBX_CONSTANT_COLOR, FXFALSE, 0u, FXFALSE);
  fn_ac(GR_CMBX_CONSTANT_ALPHA, GR_FUNC_MODE_X,
        GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
        GR_CMBX_ZERO, FXTRUE,
        GR_CMBX_ZERO, FXFALSE, 0u, FXFALSE);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 20, 40, 60, 255);

  /* Quad 2: grConstantColorValueExt(TMU0) routed through grTexColorCombineExt */
  fn_const(GR_TMU0, 0xFF30C060u);
  fn_tcc(GR_TMU0, GR_CMBX_TMU_CCOLOR, GR_FUNC_MODE_X,
         GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
         GR_CMBX_ZERO, FXTRUE,
         GR_CMBX_ZERO, FXFALSE, 0u, FXFALSE);
  fn_cc(GR_CMBX_TEXTURE_RGB, GR_FUNC_MODE_X,
        GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
        GR_CMBX_ZERO, FXTRUE,
        GR_CMBX_ZERO, FXFALSE, 0u, FXFALSE);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  /* Restore local iterated combine for blend op checks */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Quad 3: SUB (Src - Dst): Dst(60,100,230), Src(220,190,50) -> (160,90,0) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  conf_draw_quad(180, 20, 240, 80, 0, 1.0f, 60, 100, 230, 255);
  fn_blend(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_OP_SUB,
           GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
  conf_draw_quad(180, 20, 240, 80, 0, 1.0f, 220, 190, 50, 255);

  /* Quad 4: REVSUB (Dst - Src): Dst(60,100,230), Src(220,190,50) -> (0,0,180) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  conf_draw_quad(260, 20, 320, 80, 0, 1.0f, 60, 100, 230, 255);
  fn_blend(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_OP_REVSUB,
           GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
  conf_draw_quad(260, 20, 320, 80, 0, 1.0f, 220, 190, 50, 255);

  conf_reset_render_state(ctx);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_cc) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_tmu) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_sub) ||
      !conf_read_backbuffer_pixel(ctx, 290, 50, &px_rev)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_cc, 120, 120, 100, 14) ||
      !conf_rgb565_near(px_tmu, 48, 192, 96, 14) ||
      !conf_rgb565_near(px_sub, 160, 90, 0, 14) ||
      !conf_rgb565_near(px_rev, 0, 0, 180, 14)) {
    conf_set_detail(ctx, "COMBINE/BlendExt cc=0x%04x tmu=0x%04x sub=0x%04x rev=0x%04x",
                    (unsigned)px_cc, (unsigned)px_tmu,
                    (unsigned)px_sub, (unsigned)px_rev);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 Color/Alpha/TexCombineExt & BlendOp SUB/REVSUB verified");
  return CONF_PASS;
}

/* 6. VSA-100 TEXTUREBUFFER render-to-texture */
static ConfStatus test_ext_vsa100_texturebuffer_rtt(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_TextureBufferExt)(
      GrChipID_t, FxU32, GrLOD_t, GrLOD_t, GrAspectRatio_t,
      GrTextureFormat_t, FxU32);
  pfn_TextureBufferExt fn_tbuf = NULL;
  GrProc p;
  GrTexInfo ti;
  FxU32 addr;
  uint16_t px_border = 0, px_center = 0;

  if (!ctx->caps.has_ext_texbuf) {
    conf_set_detail(ctx, "TEXTUREBUFFER extension not advertised");
    return CONF_SKIP;
  }
  p = get_ext_proc("grTextureBufferExt");
  if (!p) {
    conf_set_detail(ctx, "TEXTUREBUFFER advertised but grTextureBufferExt missing");
    return CONF_FAIL;
  }
  memcpy(&fn_tbuf, &p, sizeof(fn_tbuf));

  addr = grTexMinAddress(GR_TMU0);
  if (addr + 0x20000u <= grTexMaxAddress(GR_TMU0)) {
    addr += 0x10000u;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grRenderBuffer(GR_BUFFER_TEXTUREBUFFER_EXT);
  fn_tbuf(GR_TMU0, addr, GR_LOD_LOG2_64, GR_LOD_LOG2_64, GR_ASPECT_LOG2_1x1,
          GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH);
  grBufferClear(0xFF00FF00u, 255, GR_WDEPTHVALUE_FARTHEST); /* Green RTT bg */
  conf_draw_quad(16, 16, 48, 48, 0, 1.0f, 255, 0, 0, 255); /* Red center */

  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grClipWindow(0, 0, (FxU32)ctx->caps.screen_w, (FxU32)ctx->caps.screen_h);

  setup_tex0_decal();
  init_tex_info(&ti, GR_LOD_LOG2_64, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, NULL);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 148, 148, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 32, 32, &px_border) ||
      !conf_read_backbuffer_pixel(ctx, 84, 84, &px_center)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_border, 0, 255, 0, 14) ||
      !conf_rgb565_near(px_center, 255, 0, 0, 14)) {
    conf_set_detail(ctx, "RTT sample border=0x%04x(green) center=0x%04x(red)",
                    (unsigned)px_border, (unsigned)px_center);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 grTextureBufferExt render-to-texture verified");
  return CONF_PASS;
}

/* 7. VSA-100 CHROMARANGE + TEXCHROMA */
static ConfStatus test_ext_vsa100_chromarange_texchroma(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_ChromaRangeModeExt)(GrChromakeyMode_t);
  typedef void (FX_CALL *pfn_ChromaRangeExt)(GrColor_t, GrColor_t, GrChromaRangeMode_t);
  typedef void (FX_CALL *pfn_TexChromaModeExt)(GrChipID_t, GrTexChromakeyMode_t);
  typedef void (FX_CALL *pfn_TexChromaRangeExt)(GrChipID_t, GrColor_t, GrColor_t, GrTexChromakeyMode_t);

  static uint16_t tex[8 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  int x, y;
  uint16_t px_fb_rej = 0, px_fb_pass = 0, px_t_rej = 0, px_t_pass = 0;

  if (!ctx->caps.has_ext_chromarange && !ctx->caps.has_ext_texchroma) {
    conf_set_detail(ctx, "Neither CHROMARANGE nor TEXCHROMA advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  if (ctx->caps.has_ext_chromarange) {
    pfn_ChromaRangeModeExt fn_crm = NULL;
    pfn_ChromaRangeExt fn_cr = NULL;
    GrProc p1 = get_ext_proc("grChromaRangeModeExt");
    GrProc p2 = get_ext_proc("grChromaRangeExt");
    if (!p1 || !p2) {
      conf_set_detail(ctx, "CHROMARANGE advertised but procs missing");
      return CONF_FAIL;
    }
    memcpy(&fn_crm, &p1, sizeof(fn_crm));
    memcpy(&fn_cr, &p2, sizeof(fn_cr));

    /* FBI chromakey compares against cOther (Glide 2.4/3.x spec), so route
     * iterated vertex RGB through GR_COMBINE_OTHER_ITERATED here. */
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_ITERATED, FXFALSE);
    fn_crm(GR_CHROMARANGE_ENABLE_EXT);
    fn_cr(0xFF00C000u, 0xFF00FF40u, GR_CHROMARANGE_RGB_ALL_EXT);
    conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 0, 240, 0, 255);  /* In range -> rejected (Blue) */
    conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 255, 0, 0, 255); /* Out of range -> Red */
    fn_crm(GR_CHROMARANGE_DISABLE_EXT);
  }

  if (ctx->caps.has_ext_texchroma) {
    pfn_TexChromaModeExt fn_tcm = NULL;
    pfn_TexChromaRangeExt fn_tcr = NULL;
    GrProc p1 = get_ext_proc("grTexChromaModeExt");
    GrProc p2 = get_ext_proc("grTexChromaRangeExt");
    if (!p1 || !p2) {
      conf_set_detail(ctx, "TEXCHROMA advertised but procs missing");
      return CONF_FAIL;
    }
    memcpy(&fn_tcm, &p1, sizeof(fn_tcm));
    memcpy(&fn_tcr, &p2, sizeof(fn_tcr));

    for (y = 0; y < 8; ++y) {
      for (x = 0; x < 4; ++x) tex[y * 8 + x] = conf_pack_rgb565(0, 240, 0);
      for (x = 4; x < 8; ++x) tex[y * 8 + x] = conf_pack_rgb565(255, 0, 0);
    }
    setup_tex0_decal_with_alpha();
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, tex);
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    fn_tcm(GR_TMU0, GR_TEXCHROMA_ENABLE_EXT);
    fn_tcr(GR_TMU0, 0xFF00C000u, 0xFF00FF40u, GR_TEXCHROMARANGE_RGB_ALL_EXT);
    conf_draw_tex_quad(180, 20, 260, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
    fn_tcm(GR_TMU0, GR_TEXCHROMA_DISABLE_EXT);
  }
  conf_reset_render_state(ctx);
  conf_finish();

  if (ctx->caps.has_ext_chromarange) {
    if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_fb_rej) ||
        !conf_read_backbuffer_pixel(ctx, 130, 50, &px_fb_pass)) {
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px_fb_rej, 0, 0, 255, 14) ||
        !conf_rgb565_near(px_fb_pass, 255, 0, 0, 14)) {
      conf_set_detail(ctx, "ChromaRange rej=0x%04x(blue) pass=0x%04x(red)",
                      (unsigned)px_fb_rej, (unsigned)px_fb_pass);
      return CONF_FAIL;
    }
  }
  if (ctx->caps.has_ext_texchroma) {
    if (!conf_read_backbuffer_pixel(ctx, 200, 60, &px_t_rej) ||
        !conf_read_backbuffer_pixel(ctx, 240, 60, &px_t_pass)) {
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px_t_rej, 0, 0, 255, 16) ||
        !conf_rgb565_near(px_t_pass, 255, 0, 0, 16)) {
      conf_set_detail(ctx, "TexChroma left=0x%04x(blue) right=0x%04x(red)",
                      (unsigned)px_t_rej, (unsigned)px_t_pass);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "CHROMARANGE and TEXCHROMA key rejection verified");
  return CONF_PASS;
}

/* Helper to draw an axis-aligned quad with independent GR_PARAM_FOG_EXT */
static void draw_fogcoord_quad(float x0, float y0, float x1, float y1,
                               float r, float g, float b, float fog_val) {
  ConfVertex v[4];
  int i;
  conf_set_vert(&v[0], x0, y0, 0.0f, 1.0f, r, g, b, 255.0f, 0, 0, 0, 0);
  conf_set_vert(&v[1], x1, y0, 0.0f, 1.0f, r, g, b, 255.0f, 0, 0, 0, 0);
  conf_set_vert(&v[2], x1, y1, 0.0f, 1.0f, r, g, b, 255.0f, 0, 0, 0, 0);
  conf_set_vert(&v[3], x0, y1, 0.0f, 1.0f, r, g, b, 255.0f, 0, 0, 0, 0);
  for (i = 0; i < 4; ++i) v[i].fog = fog_val;
  grDrawTriangle(&v[0], &v[1], &v[2]);
  grDrawTriangle(&v[0], &v[2], &v[3]);
}

/* 8. VSA-100 FOGCOORD: GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT independent of oow */
static ConfStatus test_ext_vsa100_fogcoord(ConfContext* ctx) {
  static GrFog_t tbl[CONF_FOG_TABLE_SIZE];
  uint16_t px_near = 0, px_far = 0;

  if (!ctx->caps.has_ext_fogcoord) {
    conf_set_detail(ctx, "FOGCOORD extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  guFogGenerateLinear(tbl, 1.0f, 64.0f);
  grFogTable(tbl);
  grFogColorValue(0x000000FFu); /* Blue fog */
  grVertexLayout(GR_PARAM_FOG_EXT, offsetof(ConfVertex, fog), GR_PARAM_ENABLE);
  grFogMode(GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT);

  /* Both quads keep oow=1.0f constant while fog differs! */
  draw_fogcoord_quad(20, 20, 80, 80, 255, 0, 0, 1.0f);         /* fog W=1 -> Red */
  draw_fogcoord_quad(100, 20, 160, 80, 255, 0, 0, 1.0f / 64.0f); /* fog W=64 -> Blue */

  grFogMode(GR_FOG_DISABLE);
  grVertexLayout(GR_PARAM_FOG_EXT, 0, GR_PARAM_DISABLE);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_near) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_far)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_near, 255, 0, 0, 16) ||
      !conf_rgb565_near(px_far, 0, 0, 255, 16)) {
    conf_set_detail(ctx, "FOGCOORD near=0x%04x(red) far=0x%04x(blue)",
                    (unsigned)px_near, (unsigned)px_far);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT verified");
  return CONF_PASS;
}

/* 9. PALETTE6666: GR_TEXFMT_P_8_6666_EXT + GR_TEXTABLE_PALETTE_6666_EXT */
static ConfStatus test_ext_vsa100_palette6666(ConfContext* ctx) {
  static uint32_t pal[256];
  static uint8_t  tex[8 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_blend = 0, px_solid = 0;
  int x, y;

  if (!ctx->caps.has_ext_pal6666) {
    conf_set_detail(ctx, "PALETTE6666 extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal_with_alpha();
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  memset(pal, 0, sizeof(pal));
  pal[1] = 0x80FF0000u; /* ~50% alpha Red */
  pal[2] = 0xFF00FF00u; /* Opaque Green */
  grTexDownloadTable(GR_TEXTABLE_PALETTE_6666_EXT, pal);

  for (y = 0; y < 8; ++y) {
    for (x = 0; x < 4; ++x) tex[y * 8 + x] = 1u;
    for (x = 4; x < 8; ++x) tex[y * 8 + x] = 2u;
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_P_8_6666_EXT, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_blend) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_solid)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_blend, 128, 0, 127, 22) ||
      !conf_rgb565_near(px_solid, 0, 255, 0, 14)) {
    conf_set_detail(ctx, "PALETTE6666 blend=0x%04x(exp ~128,0,127) solid=0x%04x(green)",
                    (unsigned)px_blend, (unsigned)px_solid);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_TEXFMT_P_8_6666_EXT RGBA6666 palette verified");
  return CONF_PASS;
}

/* 10. grSelectContext, grAlphaControlsITRGBLighting & VSA-100 TBuffer/Aux proc probes */
static ConfStatus test_state_context_and_tbuffer(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_TBufferWriteMaskExt)(FxU32);
  pfn_TBufferWriteMaskExt fn_tmask = NULL;
  GrProc p;
  int has_winopen_ext = 0, has_texaux = 0, has_auxbuf = 0, has_tmask = 0;

  if (!grSelectContext(ctx->caps.ctx)) {
    conf_set_detail(ctx, "grSelectContext(active_ctx) returned FXFALSE");
    return CONF_FAIL;
  }
  grAlphaControlsITRGBLighting(FXFALSE);

  if (get_ext_proc("grSstWinOpenExt") != NULL) has_winopen_ext = 1;
  if (get_ext_proc("grTextureAuxBufferExt") != NULL) has_texaux = 1;
  if (get_ext_proc("grAuxBufferExt") != NULL) has_auxbuf = 1;
  p = get_ext_proc("grTBufferWriteMaskExt");
  if (p != NULL) {
    memcpy(&fn_tmask, &p, sizeof(fn_tmask));
    fn_tmask(0xFu);
    has_tmask = 1;
  }

  conf_set_detail(ctx, "grSelectContext OK; procs winOpenExt=%d texAux=%d aux=%d tmask=%d",
                  has_winopen_ext, has_texaux, has_auxbuf, has_tmask);
  return CONF_PASS;
}

/* 11. VSA-100 TEXFMT: DXT1 1-bit alpha punchthrough (c0 <= c1, index 3 = transparent) */
static ConfStatus test_ext_vsa100_dxt1_alpha_cutout(ConfContext* ctx) {
  static uint8_t dxt1[4 * 8]; /* 8x8 = 2x2 blocks * 8B */
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_opaque = 0, px_trans = 0;
  int bx, by;

  if (!ctx->caps.has_ext_texfmt) {
    conf_set_detail(ctx, "TEXFMT extension not advertised");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal_with_alpha();
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grBufferClear(0x0000FF00u, 0, GR_WDEPTHVALUE_FARTHEST); /* Green bg */

  /* c0 = 0x001F (Blue) <= c1 = 0xF800 (Red) -> 3-color + transparent (index 3) mode.
   * Left column blocks (bx==0): all texels index 1 (opaque Red).
   * Right column blocks (bx==1): all texels index 3 (transparent -> Green bg shows through). */
  for (by = 0; by < 2; ++by) {
    for (bx = 0; bx < 2; ++bx) {
      uint8_t* blk = &dxt1[(by * 2 + bx) * 8];
      uint8_t idx_byte = (bx == 0) ? 0x55u : 0xFFu; /* 01_01_01_01 vs 11_11_11_11 */
      blk[0] = 0x1Fu; blk[1] = 0x00u; /* c0 = 0x001F */
      blk[2] = 0x00u; blk[3] = 0xF8u; /* c1 = 0xF800 */
      blk[4] = blk[5] = blk[6] = blk[7] = idx_byte;
    }
  }
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1,
                GR_TEXFMT_ARGB_CMP_DXT1, dxt1);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_opaque) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_trans)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_opaque, 255, 0, 0, 14) ||
      !conf_rgb565_near(px_trans, 0, 255, 0, 14)) {
    conf_set_detail(ctx, "DXT1 cutout opaque=0x%04x(Red) trans=0x%04x(Green)",
                    (unsigned)px_opaque, (unsigned)px_trans);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "DXT1 c0<=c1 1-bit alpha cutout verified");
  return CONF_PASS;
}

/* 12. VSA-100 PIXEXT: Stencil INCR_CLAMP, DECR_CLAMP, INVERT, zfail & write-mask */
static ConfStatus test_ext_vsa100_stencil_ops_all(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_StencilFuncExt)(GrCmpFnc_t, GrStencil_t, GrStencil_t);
  typedef void (FX_CALL *pfn_StencilMaskExt)(GrStencil_t);
  typedef void (FX_CALL *pfn_StencilOpExt)(GrStencilOp_t, GrStencilOp_t, GrStencilOp_t);
  typedef void (FX_CALL *pfn_BufferClearExt)(GrColor_t, GrAlpha_t, FxU32, GrStencil_t);
  pfn_StencilFuncExt fn_sfunc = NULL;
  pfn_StencilMaskExt fn_smask = NULL;
  pfn_StencilOpExt   fn_sop = NULL;
  pfn_BufferClearExt fn_clrext = NULL;
  GrProc p;
  uint16_t px_inc = 0, px_dec = 0, px_inv = 0, px_zfail = 0;

  if (!ctx->caps.has_ext_pixext) {
    conf_set_detail(ctx, "PIXEXT extension not advertised");
    return CONF_SKIP;
  }
  p = get_ext_proc("grStencilFuncExt");   if (p) memcpy(&fn_sfunc, &p, sizeof(p));
  p = get_ext_proc("grStencilMaskExt");   if (p) memcpy(&fn_smask, &p, sizeof(p));
  p = get_ext_proc("grStencilOpExt");     if (p) memcpy(&fn_sop, &p, sizeof(p));
  p = get_ext_proc("grBufferClearExt");   if (p) memcpy(&fn_clrext, &p, sizeof(p));
  if (!fn_sfunc || !fn_smask || !fn_sop || !fn_clrext) {
    conf_set_detail(ctx, "Stencil EXT procs missing");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grEnable(GR_STENCIL_MODE_EXT);
  fn_smask(0xFFu);
  fn_clrext(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST, 0u);

  /* 1. INCR_CLAMP twice (0 -> 1 -> 2), then test EQUAL 2 -> Green */
  fn_sfunc(GR_CMP_ALWAYS, 0u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_INCR_CLAMP);
  grColorMask(FXFALSE, FXFALSE);
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f, 0, 0, 0, 255);
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f, 0, 0, 0, 255);
  grColorMask(FXTRUE, FXFALSE);
  fn_sfunc(GR_CMP_EQUAL, 2u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(20, 20, 60, 60, 0, 1.0f, 0, 255, 0, 255);

  /* 2. DECR_CLAMP (2 -> 1) on [80..120]: first INCR twice, then DECR once, test EQUAL 1 -> Blue */
  fn_sfunc(GR_CMP_ALWAYS, 0u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_INCR_CLAMP);
  grColorMask(FXFALSE, FXFALSE);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 0, 0, 0, 255);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 0, 0, 0, 255);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_DECR_CLAMP);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 0, 0, 0, 255);
  grColorMask(FXTRUE, FXFALSE);
  fn_sfunc(GR_CMP_EQUAL, 1u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(80, 20, 120, 60, 0, 1.0f, 0, 0, 255, 255);

  /* 3. INVERT with write-mask 0x0F on [140..180]: 0x00 -> 0x0F, test EQUAL 0x0F -> Yellow */
  fn_smask(0x0Fu);
  fn_sfunc(GR_CMP_ALWAYS, 0u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_INVERT);
  grColorMask(FXFALSE, FXFALSE);
  conf_draw_quad(140, 20, 180, 60, 0, 1.0f, 0, 0, 0, 255);
  fn_smask(0xFFu);
  grColorMask(FXTRUE, FXFALSE);
  fn_sfunc(GR_CMP_EQUAL, 0x0Fu, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grConstantColorValue(0xFFFFFF00u);
  conf_draw_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 0, 255);

  /* 4. zfail op on [200..240]: write Z=10000, then draw at Z=30000 (depth fails LESS -> zfail=REPLACE 5),
   * then disable depth and test stencil EQUAL 5 -> Cyan */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  fn_sfunc(GR_CMP_ALWAYS, 0u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grColorMask(FXFALSE, FXFALSE);
  conf_draw_quad(200, 20, 240, 60, 10000.0f, 1.0f, 0, 0, 0, 255);
  fn_sfunc(GR_CMP_ALWAYS, 5u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_REPLACE, GR_STENCILOP_KEEP);
  conf_draw_quad(200, 20, 240, 60, 30000.0f, 1.0f, 0, 0, 0, 255);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grColorMask(FXTRUE, FXFALSE);
  fn_sfunc(GR_CMP_EQUAL, 5u, 0xFFu);
  fn_sop(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grConstantColorValue(0xFF00FFFFu);
  conf_draw_quad(200, 20, 240, 60, 0, 1.0f, 0, 255, 255, 255);

  grDisable(GR_STENCIL_MODE_EXT);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 40, &px_inc) ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_dec) ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_inv) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_zfail)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_inc, 0, 255, 0, 14) ||
      !conf_rgb565_near(px_dec, 0, 0, 255, 14) ||
      !conf_rgb565_near(px_inv, 255, 255, 0, 14) ||
      !conf_rgb565_near(px_zfail, 0, 255, 255, 14)) {
    conf_set_detail(ctx, "stencil inc=0x%04x(G) dec=0x%04x(B) inv=0x%04x(Y) zfail=0x%04x(C)",
                    (unsigned)px_inc, (unsigned)px_dec,
                    (unsigned)px_inv, (unsigned)px_zfail);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 stencil INCR/DECR/INVERT+mask/zfail verified");
  return CONF_PASS;
}

/* 13. VSA-100 COMBINE: grConstantColorValueExt + GR_CMBX_TMU_CCOLOR + CCU invert */
static ConfStatus test_ext_vsa100_combine_ext_tmu_ccolor(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_ColorCombineExt)(GrCCUColor_t, GrCombineMode_t, GrCCUColor_t,
                                              GrCombineMode_t, GrCCUColor_t, FxBool,
                                              GrCCUColor_t, FxBool, FxU32, FxBool);
  typedef void (FX_CALL *pfn_TexColorCombineExt)(GrChipID_t, GrTCCUColor_t, GrCombineMode_t,
                                                 GrTCCUColor_t, GrCombineMode_t,
                                                 GrTCCUColor_t, FxBool, GrTCCUColor_t,
                                                 FxBool, FxU32, FxBool);
  typedef void (FX_CALL *pfn_ConstantColorValueExt)(GrChipID_t, GrColor_t);
  pfn_ColorCombineExt fn_ccu = NULL;
  pfn_TexColorCombineExt fn_tccu = NULL;
  pfn_ConstantColorValueExt fn_tcc = NULL;
  static uint16_t tex_white[8 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  GrProc p;
  uint16_t px_tcc = 0, px_inv = 0;
  int i;

  if (!ctx->caps.has_ext_combine) {
    conf_set_detail(ctx, "COMBINE extension not advertised");
    return CONF_SKIP;
  }
  p = get_ext_proc("grColorCombineExt");       if (p) memcpy(&fn_ccu, &p, sizeof(p));
  p = get_ext_proc("grTexColorCombineExt");    if (p) memcpy(&fn_tccu, &p, sizeof(p));
  p = get_ext_proc("grConstantColorValueExt"); if (p) memcpy(&fn_tcc, &p, sizeof(p));
  if (!fn_ccu || !fn_tccu || !fn_tcc) {
    conf_set_detail(ctx, "COMBINE EXT procs missing");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  for (i = 0; i < 64; ++i) tex_white[i] = 0xFFFFu;
  init_tex_info(&ti, GR_LOD_LOG2_8, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, tex_white);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* TMU0 outputs TMU_CCOLOR (Green = 0xFF00FF00) */
  fn_tcc(GR_TMU0, 0xFF00FF00u);
  fn_tccu(GR_TMU0,
          GR_CMBX_TMU_CCOLOR, GR_FUNC_MODE_X,
          GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
          GR_CMBX_ZERO, FXTRUE,
          GR_CMBX_ZERO, FXFALSE, 0, FXFALSE);

  /* Left quad: CCU passes TEXTURE_RGB (Green) */
  fn_ccu(GR_CMBX_TEXTURE_RGB, GR_FUNC_MODE_X,
         GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
         GR_CMBX_ZERO, FXTRUE,
         GR_CMBX_ZERO, FXFALSE, 0, FXFALSE);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  /* Right quad: CCU passes TEXTURE_RGB with invert=FXTRUE -> Magenta */
  fn_ccu(GR_CMBX_TEXTURE_RGB, GR_FUNC_MODE_X,
         GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
         GR_CMBX_ZERO, FXTRUE,
         GR_CMBX_ZERO, FXFALSE, 0, FXTRUE);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_tcc) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_inv)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_tcc, 0, 255, 0, 14) ||
      !conf_rgb565_near(px_inv, 255, 0, 255, 14)) {
    conf_set_detail(ctx, "tmu_ccolor=0x%04x(G) inv=0x%04x(M)",
                    (unsigned)px_tcc, (unsigned)px_inv);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grConstantColorValueExt + GR_CMBX_TMU_CCOLOR + invert verified");
  return CONF_PASS;
}

/* 14. VSA-100 TEXUMA & 1024x1024 Large Texture (GR_LOD_LOG2_1024) */
static ConfStatus test_ext_vsa100_texuma_and_large_1024(ConfContext* ctx) {
  FxI32 max_lod = 0, uma_mem = 0;
  uint16_t* tex = NULL;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_l = 0, px_r = 0;
  int x, y;

  grGet(GR_MAX_TEXTURE_SIZE, sizeof(max_lod), &max_lod);
  if (max_lod < 1024) {
    conf_set_detail(ctx, "GR_MAX_TEXTURE_SIZE=%d (<1024)", (int)max_lod);
    return CONF_SKIP;
  }
  if (ctx->caps.has_ext_texuma) {
    grGet(GR_MEMORY_UMA, sizeof(uma_mem), &uma_mem);
    grEnable(GR_TEXTURE_UMA_EXT);
  }

  tex = (uint16_t*)malloc(1024u * 1024u * sizeof(uint16_t));
  if (!tex) return CONF_FAIL;
  for (y = 0; y < 1024; ++y) {
    uint16_t* row = tex + (size_t)y * 1024u;
    for (x = 0; x < 512;  ++x) row[x] = 0xF800u; /* Red */
    for (x = 512; x < 1024; ++x) row[x] = 0x07FFu; /* Cyan */
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  init_tex_info(&ti, GR_LOD_LOG2_1024, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 140, 140, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();
  free(tex);
  if (ctx->caps.has_ext_texuma) {
    grDisable(GR_TEXTURE_UMA_EXT);
  }

  if (!conf_read_backbuffer_pixel(ctx, 50, 80, &px_l) ||
      !conf_read_backbuffer_pixel(ctx, 110, 80, &px_r)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_l, 255, 0, 0, 14) ||
      !conf_rgb565_near(px_r, 0, 255, 255, 14)) {
    conf_set_detail(ctx, "1024x1024 L=0x%04x(R) R=0x%04x(C) uma=%d",
                    (unsigned)px_l, (unsigned)px_r, (int)uma_mem);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "1024x1024 GR_LOD_LOG2_1024 verified (uma_mem=%d)", (int)uma_mem);
  return CONF_PASS;
}

/* 15. VSA-100 TEXTUREBUFFER RTT with GR_ORIGIN_LOWER_LEFT orientation */
static ConfStatus test_ext_vsa100_texturebuffer_rtt_ll(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_TextureBufferExt)(GrChipID_t, FxU32, GrLOD_t, GrLOD_t,
                                               GrAspectRatio_t, GrTextureFormat_t, FxU32);
  pfn_TextureBufferExt fn_texbuf = NULL;
  GrProc p;
  GrTexInfo ti;
  FxU32 rtt_addr = grTexMinAddress(GR_TMU0);
  uint16_t px_top = 0, px_bot = 0;

  if (!ctx->caps.has_ext_texbuf) {
    conf_set_detail(ctx, "TEXTUREBUFFER extension not advertised");
    return CONF_SKIP;
  }
  p = get_ext_proc("grTextureBufferExt");
  if (!p) {
    conf_set_detail(ctx, "grTextureBufferExt proc missing");
    return CONF_SKIP;
  }
  memcpy(&fn_texbuf, &p, sizeof(p));

  conf_reset_render_state(ctx);
  /* Render into a 64x64 RTT texture in UPPER_LEFT: top half Red, bottom half Green */
  fn_texbuf(GR_TMU0, rtt_addr, GR_LOD_LOG2_64, GR_LOD_LOG2_64,
            GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH);
  grRenderBuffer(GR_BUFFER_TEXTUREBUFFER_EXT);
  grClipWindow(0, 0, 64, 64);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(0, 0, 64, 32, 0, 1.0f, 255, 0, 0, 255);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(0, 32, 64, 64, 0, 1.0f, 0, 255, 0, 255);

  /* Switch back to BACKBUFFER and sample the RTT texture (t=0 -> Red top, t=256 -> Green bottom) */
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grClipWindow(0, 0, (FxU32)ctx->caps.screen_w, (FxU32)ctx->caps.screen_h);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  setup_tex0_decal();
  init_tex_info(&ti, GR_LOD_LOG2_64, GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565, NULL);
  grTexSource(GR_TMU0, rtt_addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(40, 40, 120, 120, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 80, 60, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 80, 100, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 255, 0, 0, 16) ||
      !conf_rgb565_near(px_bot, 0, 255, 0, 16)) {
    conf_set_detail(ctx, "RTT top=0x%04x(Red) bot=0x%04x(Green)",
                    (unsigned)px_top, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 TEXTUREBUFFER RTT top/bottom orientation verified");
  return CONF_PASS;
}

static const ConfTestCase kVsa100Tests[] = {
  { "ext.vsa100_dxt3_dxt5",          "ext", "VSA-100 TEXFMT DXT3/DXT5 decode",           1, test_ext_vsa100_dxt3_dxt5,          0 },
  { "ext.vsa100_fxt1",               "ext", "VSA-100 TEXFMT FXT1 CC_CHROMA decode",      1, test_ext_vsa100_fxt1,               0 },
  { "ext.vsa100_argb8888_yuyv",      "ext", "VSA-100 TEXFMT ARGB8888 and YUYV422",       1, test_ext_vsa100_argb8888_yuyv,      0 },
  { "ext.vsa100_large_tex_512",      "ext", "512x512 large texture (GR_LOD_LOG2_512)",  1, test_ext_vsa100_large_tex_512,      0 },
  { "ext.vsa100_combine_ext",        "ext", "VSA-100 Color/Alpha/TexCombineExt & Blend", 1, test_ext_vsa100_combine_ext,        0 },
  { "ext.vsa100_texturebuffer_rtt",  "ext", "VSA-100 TEXTUREBUFFER render-to-texture",   1, test_ext_vsa100_texturebuffer_rtt,  0 },
  { "ext.vsa100_chromarange_texchroma", "ext", "VSA-100 CHROMARANGE & TEXCHROMA gating", 1, test_ext_vsa100_chromarange_texchroma, 0 },
  { "ext.vsa100_fogcoord",           "ext", "FOGCOORD grFogMode(TABLE_ON_FOGCOORD_EXT)", 1, test_ext_vsa100_fogcoord,           0 },
  { "ext.vsa100_palette6666",        "ext", "PALETTE6666 RGBA6666 indexed texture",      1, test_ext_vsa100_palette6666,        0 },
  { "state.context_and_tbuffer",     "state","grSelectContext, ITRGBLighting & TBuffer", 0, test_state_context_and_tbuffer,     0 },
  { "ext.vsa100_dxt1_alpha_cutout",  "ext", "VSA-100 DXT1 c0<=c1 1-bit alpha cutout",    1, test_ext_vsa100_dxt1_alpha_cutout,  0 },
  { "ext.vsa100_stencil_ops_all",    "ext", "VSA-100 stencil INCR/DECR/INVERT/zfail",    1, test_ext_vsa100_stencil_ops_all,    0 },
  { "ext.vsa100_combine_ext_tmu_ccolor","ext","VSA-100 TMU_CCOLOR & CCU invert EXT",     1, test_ext_vsa100_combine_ext_tmu_ccolor, 0 },
  { "ext.vsa100_texuma_and_large_1024","ext","VSA-100 TEXUMA & 1024x1024 texture",       1, test_ext_vsa100_texuma_and_large_1024, 0 },
  { "ext.vsa100_texturebuffer_rtt_ll","ext","VSA-100 TEXTUREBUFFER RTT orientation",     1, test_ext_vsa100_texturebuffer_rtt_ll, 0 }
};

const ConfTestCase* conf_get_vsa100_tests(int* out_count) {
  if (out_count) *out_count = (int)(sizeof(kVsa100Tests) / sizeof(kVsa100Tests[0]));
  return kVsa100Tests;
}

#else

const ConfTestCase* conf_get_vsa100_tests(int* out_count) {
  if (out_count) *out_count = 0;
  return NULL;
}

#endif /* GLIDE_VERSION == 3 */
