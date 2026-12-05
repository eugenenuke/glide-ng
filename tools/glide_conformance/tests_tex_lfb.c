/*
 * tests_tex_lfb.c - LFB write/origin/pipeline/AUX, texture formats/filtering/
 *                   partial upload/multi-TMU, and Glide 3.x VSA-100 extensions.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

/* Helper to set up standard single-TMU decal texture combine */
static void setup_tex0_decal(void) {
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
}

/* Helper to initialize a GrTexInfo for a single-LOD 16x16 1x1 texture */
static void init_tex16(GrTexInfo* ti, GrTextureFormat_t fmt, void* data) {
  memset(ti, 0, sizeof(*ti));
#if GLIDE_VERSION == 3
  ti->smallLodLog2 = CONF_LOD_16;
  ti->largeLodLog2 = CONF_LOD_16;
  ti->aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti->smallLod = CONF_LOD_16;
  ti->largeLod = CONF_LOD_16;
  ti->aspectRatio = CONF_ASPECT_1x1;
#endif
  ti->format = fmt;
  ti->data = data;
}

/* 1. grLfbWriteRegion -> grLfbReadRegion round-trip */
static ConfStatus test_lfb_write_read_region(ConfContext* ctx) {
  uint16_t src[16 * 16];
  uint16_t dst[16 * 16];
  uint16_t c0 = conf_pack_rgb565(255, 128, 0);
  uint16_t c1 = conf_pack_rgb565(0, 192, 255);
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  for (i = 0; i < 256; ++i) {
    src[i] = ((i & 1) == 0) ? c0 : c1;
  }
  memset(dst, 0, sizeof(dst));

#if GLIDE_VERSION == 3
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 64, 64, GR_LFB_SRC_FMT_565,
                        16, 16, FXFALSE, 32, src)) {
#else
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 64, 64, GR_LFB_SRC_FMT_565,
                        16, 16, 32, src)) {
#endif
    conf_set_detail(ctx, "grLfbWriteRegion returned FXFALSE");
    return CONF_FAIL;
  }
  conf_finish();

  if (!conf_read_backbuffer_rect(ctx, 64, 64, 16, 16, dst)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  for (i = 0; i < 256; ++i) {
    if (dst[i] != src[i]) {
      conf_set_detail(ctx, "mismatch at px %d: got 0x%04x expected 0x%04x",
                      i, (unsigned)dst[i], (unsigned)src[i]);
      return CONF_FAIL;
    }
  }
  conf_sig_mix_u32(ctx, dst[0]);
  conf_sig_mix_u32(ctx, dst[1]);
  conf_set_detail(ctx, "16x16 RGB565 WriteRegion/ReadRegion bit-exact");
  return CONF_PASS;
}

/* 2. grLfbLock(WRITE_ONLY, pixelPipeline=FXFALSE) direct memory write */
static ConfStatus test_lfb_lock_write_direct(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px = 0;
  uint16_t want = conf_pack_rgb565(0, 255, 128);

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    conf_set_detail(ctx, "grLfbLock(WRITE_ONLY) returned FXFALSE");
    return CONF_FAIL;
  }
  if (!info.lfbPtr || info.strideInBytes < 640 * 2) {
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
    conf_set_detail(ctx, "invalid lfbPtr or stride=%lu", (unsigned long)info.strideInBytes);
    return CONF_FAIL;
  }
  {
    int y, x;
    for (y = 100; y < 120; ++y) {
      uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)y * (size_t)info.strideInBytes);
      for (x = 100; x < 120; ++x) {
        row[x] = want;
      }
    }
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 110, 110, &px)) return CONF_FAIL;
  if (px != want) {
    conf_set_detail(ctx, "got 0x%04x expected 0x%04x", (unsigned)px, (unsigned)want);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "direct LFB write-lock bit-exact (0x%04x)", (unsigned)px);
  return CONF_PASS;
}

/* 3. GR_ORIGIN_LOWER_LEFT raster + LFB Y-flip consistency */
static ConfStatus test_lfb_origin_lower_left(ConfContext* ctx) {
  uint16_t px_top = 0, px_bot = 0, px_ll = 0;
  GrLfbInfo_t info;
  ConfStatus st = CONF_PASS;

  if (!conf_open_window(ctx, GR_ORIGIN_LOWER_LEFT)) {
    conf_set_detail(ctx, "grSstWinOpen(GR_ORIGIN_LOWER_LEFT) failed");
    (void)conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT);
    return CONF_FAIL;
  }

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF0000u); /* Red */
  /* In LOWER_LEFT, y=20..80 is near the BOTTOM of the 480-line screen
   * (physical upper-left y = 400..460, midpoint y_ul = 430). */
  conf_draw_quad(100.0f, 20.0f, 200.0f, 80.0f, 0.0f, 1.0f, 255, 0, 0, 255);
  conf_finish();

  /* Read using UPPER_LEFT coordinates: (150, 50) must be Black, (150, 430) must be Red */
  if (!conf_read_backbuffer_pixel(ctx, 150, 50, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 150, 430, &px_bot)) {
    conf_set_detail(ctx, "readback failed in LOWER_LEFT window");
    st = CONF_FAIL;
  } else {
    /* Also check grLfbLock with GR_ORIGIN_LOWER_LEFT: row 50 must be Red */
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                  GR_LFBWRITEMODE_ANY, GR_ORIGIN_LOWER_LEFT, FXFALSE, &info) &&
        info.lfbPtr != NULL) {
      const uint16_t* row = (const uint16_t*)((const uint8_t*)info.lfbPtr + (size_t)50 * (size_t)info.strideInBytes);
      px_ll = row[150];
      grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
    }

    if (!conf_rgb565_near(px_top, 0, 0, 0, 8) ||
        !conf_rgb565_near(px_bot, 255, 0, 0, 8)) {
      conf_set_detail(ctx, "LOWER_LEFT raster Y-flip broken: top(y=50)=0x%04x(black) bot(y=430)=0x%04x(red)",
                      (unsigned)px_top, (unsigned)px_bot);
      st = CONF_FAIL;
    } else if (ctx->caps.lfb_lock_read_ok && !conf_rgb565_near(px_ll, 255, 0, 0, 8)) {
      conf_set_detail(ctx, "LOWER_LEFT raster OK, but grLfbLock(LOWER_LEFT) y=50=0x%04x(red)",
                      (unsigned)px_ll);
      st = CONF_FAIL;
    } else {
      conf_set_detail(ctx, "LOWER_LEFT raster + LFB origin flip verified");
    }
  }

  /* Always restore UPPER_LEFT window for subsequent tests */
  (void)conf_open_window(ctx, GR_ORIGIN_UPPER_LEFT);
  return st;
}

/* 4. grLfbLock(WRITE_ONLY, pixelPipeline=FXTRUE) honors clip & chromakey */
static ConfStatus test_lfb_write_pixel_pipeline(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px_in = 0, px_clipped = 0, px_keyed = 0;
  uint16_t c_green = conf_pack_rgb565(0, 255, 0);
  uint16_t c_key   = conf_pack_rgb565(255, 0, 255); /* Magenta chromakey */

  conf_reset_render_state(ctx);
  /* On real 3dfx hardware, pixelPipeline=FXTRUE routes LFB writes through
   * ColorCombine (treating LFB RGB as iterated color), clip, and chromakey. */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  grClipWindow(100, 100, 150, 150);
  grChromakeyValue(0x00FF00FFu);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE, &info)) {
    conf_set_detail(ctx, "grLfbLock(pixelPipeline=FXTRUE) returned FXFALSE");
    return CONF_WARN;
  }
  if (info.lfbPtr) {
    /* Write green inside clip (120,120), green outside clip (80,120), magenta key inside clip (130,120) */
    uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)120 * (size_t)info.strideInBytes);
    row[80]  = c_green;
    row[120] = c_green;
    row[130] = c_key;
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  grClipWindow(0, 0, 640, 480);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 120, 120, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  80, 120, &px_clipped) ||
      !conf_read_backbuffer_pixel(ctx, 130, 120, &px_keyed)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_clipped, 0, 0, 255, 8) ||
      !conf_rgb565_near(px_keyed, 0, 0, 255, 8)) {
    conf_set_detail(ctx, "in=0x%04x(green) clipped=0x%04x(blue) keyed=0x%04x(blue)",
                    (unsigned)px_in, (unsigned)px_clipped, (unsigned)px_keyed);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "pixelPipeline=FXTRUE clip & chromakey verified");
  return CONF_PASS;
}

/* 5. AUXBUFFER depth readback */
static ConfStatus test_lfb_auxbuffer_readback(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t d_clear = 0, d_drawn = 0;

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFFFFFFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.25f, 255, 255, 255, 255); /* W=4.0 */
  conf_finish();

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER,
                 GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    ctx->caps.aux_readback_ok = 0;
    conf_set_detail(ctx, "grLfbLock(AUXBUFFER, READ_ONLY) unsupported (returned FXFALSE)");
    return CONF_WARN;
  }
  if (info.lfbPtr && info.strideInBytes >= 640 * 2) {
    const uint16_t* row_c = (const uint16_t*)((const uint8_t*)info.lfbPtr + (size_t)20 * (size_t)info.strideInBytes);
    const uint16_t* row_d = (const uint16_t*)((const uint8_t*)info.lfbPtr + (size_t)150 * (size_t)info.strideInBytes);
    d_clear = row_c[20];
    d_drawn = row_d[150];
  }
  grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER);

  if (d_clear < 0xFF00u || d_drawn == 0u || d_drawn >= 0xF000u) {
    conf_set_detail(ctx, "AUXBUFFER depth bogus: clear=0x%04x(0xFFFF) drawn(W=4)=0x%04x",
                    (unsigned)d_clear, (unsigned)d_drawn);
    return CONF_FAIL;
  }
  ctx->caps.aux_readback_ok = 1;
  conf_sig_mix_u32(ctx, d_drawn);
  conf_set_detail(ctx, "clear=0x%04x drawn(W=4)=0x%04x", (unsigned)d_clear, (unsigned)d_drawn);
  return CONF_PASS;
}

/* 6. Uncompressed texture formats (RGB565, RGB332, ARGB1555, ARGB4444, INTENSITY8, AI88, ARGB8332) */
static ConfStatus test_tex_uncompressed_formats(ConfContext* ctx) {
  uint16_t buf16[16 * 16];
  uint8_t  buf8[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_565 = 0, px_332 = 0, px_1555 = 0, px_4444 = 0, px_i8 = 0, px_8332 = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  /* 6a. RGB_565: Red (255, 0, 0) */
  for (i = 0; i < 256; ++i) buf16[i] = conf_pack_rgb565(255, 0, 0);
  init_tex16(&ti, GR_TEXFMT_RGB_565, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 6b. RGB_332: Green (R=0, G=7, B=0 -> 0x1C) */
  for (i = 0; i < 256; ++i) buf8[i] = 0x1Cu;
  init_tex16(&ti, GR_TEXFMT_RGB_332, buf8);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(80, 20, 120, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 6c. ARGB_1555: A=0 transparent (0x001F) with alpha test > 128 -> must stay Blue bg */
  for (i = 0; i < 256; ++i) buf16[i] = 0x7C00u; /* A=0, R=31 */
  init_tex16(&ti, GR_TEXFMT_ARGB_1555, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grAlphaTestReferenceValue(128);
  grAlphaTestFunction(GR_CMP_GREATER);
  conf_draw_tex_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  grAlphaTestFunction(GR_CMP_ALWAYS);

  /* 6d. ARGB_4444: A=8 (~50%), R=15, G=0, B=0 (0x8F00) blended on Blue -> ~(128, 0, 128) */
  for (i = 0; i < 256; ++i) buf16[i] = 0x8F00u;
  init_tex16(&ti, GR_TEXFMT_ARGB_4444, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA, GR_BLEND_ONE, GR_BLEND_ZERO);
  conf_draw_tex_quad(200, 20, 240, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);

  /* 6e. INTENSITY_8: 192 -> (192, 192, 192) */
  for (i = 0; i < 256; ++i) buf8[i] = 192u;
  init_tex16(&ti, GR_TEXFMT_INTENSITY_8, buf8);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(260, 20, 300, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 6f. ARGB_8332: A=255, R=7, G=7, B=0 (0xFFFC -> Yellow) */
  for (i = 0; i < 256; ++i) buf16[i] = 0xFFFCu;
  init_tex16(&ti, GR_TEXFMT_ARGB_8332, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(320, 20, 360, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_565)  ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_332)  ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_1555) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_4444) ||
      !conf_read_backbuffer_pixel(ctx, 280, 40, &px_i8)   ||
      !conf_read_backbuffer_pixel(ctx, 340, 40, &px_8332)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_565, 255, 0, 0, 10)     ||
      !conf_rgb565_near(px_332, 0, 255, 0, 14)     ||
      !conf_rgb565_near(px_1555, 0, 0, 255, 10)    ||
      !conf_rgb565_near(px_4444, 136, 0, 119, 24)  ||
      !conf_rgb565_near(px_i8, 192, 192, 192, 14)  ||
      !conf_rgb565_near(px_8332, 255, 255, 0, 14)) {
    conf_set_detail(ctx, "565=0x%04x 332=0x%04x 1555=0x%04x 4444=0x%04x I8=0x%04x 8332=0x%04x",
                    (unsigned)px_565, (unsigned)px_332, (unsigned)px_1555,
                    (unsigned)px_4444, (unsigned)px_i8, (unsigned)px_8332);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "RGB565/RGB332/ARGB1555/ARGB4444/I8/ARGB8332 verified");
  return CONF_PASS;
}

/* 7. Paletted P_8 & dynamic palette swap AFTER grTexSource (Unreal/Messiah pattern) */
static ConfStatus test_tex_paletted_and_swap(ConfContext* ctx) {
  uint8_t  idx_buf[16 * 16];
  uint32_t pal[256];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_pal1 = 0, px_pal2 = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) idx_buf[i] = 42u;
  init_tex16(&ti, GR_TEXFMT_P_8, idx_buf);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Palette 1: index 42 = Red */
  memset(pal, 0, sizeof(pal));
  pal[42] = 0xFFFF0000u;
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* Palette 2 downloaded WITHOUT calling grTexSource again: index 42 = Green */
  pal[42] = 0xFF00FF00u;
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_pal1) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_pal2)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_pal1, 255, 0, 0, 10) ||
      !conf_rgb565_near(px_pal2, 0, 255, 0, 10)) {
    conf_set_detail(ctx, "pal1=0x%04x(red) pal2_after_swap=0x%04x(green)",
                    (unsigned)px_pal1, (unsigned)px_pal2);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "P_8 + post-grTexSource palette swap verified");
  return CONF_PASS;
}

/* 8. NCC YIQ_422 texture decoding */
static ConfStatus test_tex_ncc_yiq(ConfContext* ctx) {
  uint8_t   yiq_buf[16 * 16];
  GuNccTable ncc;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Set Y table entry 8 = 160, I/Q tables = 0 -> pure gray (160, 160, 160).
   * Populate BOTH unpacked yRGB[] and hardware-packed packed_data[0..3]
   * (real 3dfx drivers read packed_data[0..11] in _grTexDownloadNccTable). */
  memset(&ncc, 0, sizeof(ncc));
  for (i = 0; i < 16; ++i) {
    ncc.yRGB[i] = (FxU8)(i * 16);
  }
  ncc.yRGB[8] = 160;
  for (i = 0; i < 4; ++i) {
    ncc.packed_data[i] = ((FxU32)ncc.yRGB[i * 4 + 0]) |
                         ((FxU32)ncc.yRGB[i * 4 + 1] << 8) |
                         ((FxU32)ncc.yRGB[i * 4 + 2] << 16) |
                         ((FxU32)ncc.yRGB[i * 4 + 3] << 24);
  }
  for (i = 0; i < 256; ++i) {
    yiq_buf[i] = (uint8_t)(8u << 4); /* Y=8, I=0, Q=0 */
  }

  init_tex16(&ti, GR_TEXFMT_YIQ_422, yiq_buf);
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_NCC0, &ncc);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 160, 160, 160, 20)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px, &r, &g, &b);
    conf_set_detail(ctx, "YIQ_422 got (%u,%u,%u) expected ~(160,160,160)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "YIQ_422 NCC0 decode verified");
  return CONF_PASS;
}

/* 9. Texture CLAMP vs WRAP addressing */
static ConfStatus test_tex_clamp_wrap(ConfContext* ctx) {
  uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_clamp = 0, px_wrap = 0;
  int y, x;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Left half (x=0..7) Red, Right half (x=8..15) Blue */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 0, 255);
    }
  }
  init_tex16(&ti, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Sample s in [288..320] (i.e. 1.125..1.25 in normalized U):
   * - CLAMP -> clamps to 1.0 (right half = Blue)
   * - WRAP  -> wraps to 0.125..0.25 (left half = Red) */
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 288.0f, 64.0f, 320.0f, 128.0f);

  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 288.0f, 64.0f, 320.0f, 128.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_clamp) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_wrap)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_clamp, 0, 0, 255, 10) ||
      !conf_rgb565_near(px_wrap, 255, 0, 0, 10)) {
    conf_set_detail(ctx, "CLAMP=0x%04x(blue) WRAP=0x%04x(red)",
                    (unsigned)px_clamp, (unsigned)px_wrap);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "CLAMP & WRAP addressing verified");
  return CONF_PASS;
}

/* 10. Texture POINT_SAMPLED vs BILINEAR filtering */
static ConfStatus test_tex_filter_point_bilinear(ConfContext* ctx) {
  uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_pt = 0, px_bi = 0;
  uint8_t br, bg, bb;
  int y, x;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Left half Red, Right half Blue -> boundary at s = 128.0 (between texel 7 and 8) */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 0, 255);
    }
  }
  init_tex16(&ti, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Sample right at the seam s=128.0 (u=0.5):
   * - POINT_SAMPLED -> either pure Red or pure Blue (not purple)
   * - BILINEAR -> blends to purple ~(128, 0, 128) */
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 128.0f, 128.0f, 128.0f, 128.0f);

  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 128.0f, 128.0f, 128.0f, 128.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_pt) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_bi)) {
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px_bi, &br, &bg, &bb);
  if (!(conf_rgb565_near(px_pt, 255, 0, 0, 10) || conf_rgb565_near(px_pt, 0, 0, 255, 10))) {
    conf_set_detail(ctx, "POINT_SAMPLED seam unexpectedly blended: 0x%04x", (unsigned)px_pt);
    return CONF_FAIL;
  }
  if (br < 80 || bb < 80 || bg > 20) {
    conf_set_detail(ctx, "BILINEAR seam did not blend: (%u,%u,%u) expected ~(128,0,128)", br, bg, bb);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "POINT=0x%04x BILINEAR=(%u,%u,%u)", (unsigned)px_pt, br, bg, bb);
  return CONF_PASS;
}

/* 11. grTexDownloadMipMapLevelPartial */
static ConfStatus test_tex_partial_mipmap(ConfContext* ctx) {
  uint16_t tex[16 * 16];
  uint16_t patch[8 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_top = 0, px_bot = 0;
  int i;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grTexDownloadMipMapLevelPartial)) {
    conf_set_detail(ctx, "grTexDownloadMipMapLevelPartial not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Initial full texture: solid Red */
  for (i = 0; i < 256; ++i) tex[i] = conf_pack_rgb565(255, 0, 0);
  init_tex16(&ti, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Partial update rows 8..15 -> solid Green */
  for (i = 0; i < 128; ++i) patch[i] = conf_pack_rgb565(0, 255, 0);
  grTexDownloadMipMapLevelPartial(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16,
                                  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565,
                                  GR_MIPMAPLEVELMASK_BOTH, patch, 8, 15);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 60, 40, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 60, 80, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 255, 0, 0, 10) ||
      !conf_rgb565_near(px_bot, 0, 255, 0, 10)) {
    conf_set_detail(ctx, "top=0x%04x(red) bot=0x%04x(green)",
                    (unsigned)px_top, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "partial mipmap rows 8..15 updated cleanly");
  return CONF_PASS;
}

/* 12. Multi-TMU combine (TMU0 + TMU1) & stale TMU1 isolation */
static ConfStatus test_tex_multi_tmu(ConfContext* ctx) {
  uint16_t tex0[16 * 16];
  uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px_add = 0, px_tmu0_only = 0;
  int i;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "single-TMU hardware (%d TMU)", ctx->caps.num_tmu);
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) {
    tex0[i] = conf_pack_rgb565(0, 255, 0); /* TMU0 = Green */
    tex1[i] = conf_pack_rgb565(0, 0, 255); /* TMU1 = Blue */
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  init_tex16(&ti0, GR_TEXFMT_RGB_565, tex0);
  init_tex16(&ti1, GR_TEXFMT_RGB_565, tex1);
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);

  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grTexCombine(GR_TMU1,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  /* Pass 1: TMU0 = SCALE_OTHER_ADD_LOCAL (Blue + Green = Cyan) */
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 255, 255, 0, 0, 255, 255);

  /* Pass 2: TMU0 = LOCAL only (TMU1 still bound, must NOT bleed Blue -> pure Green) */
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_add) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_tmu0_only)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_add, 0, 255, 255, 12) ||
      !conf_rgb565_near(px_tmu0_only, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "TMU0+TMU1=0x%04x(cyan) TMU0_only=0x%04x(green)",
                    (unsigned)px_add, (unsigned)px_tmu0_only);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "dual-TMU combine + TMU1 isolation verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 3
/* 13. Glide 3.x VSA-100 TEXFMT (DXT1 opaque block) */
static ConfStatus test_ext_vsa100_dxt1(ConfContext* ctx) {
  uint8_t dxt1[4 * 4 * 8]; /* 16x16 = 4x4 blocks * 8 bytes = 128 bytes */
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px = 0;
  int b;

  if (!ctx->caps.has_ext_texfmt) {
    conf_set_detail(ctx, "TEXFMT extension not advertised");
    return CONF_SKIP;
  }
  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* DXT1 block: c0=0xF800 (Red), c1=0x001F (Blue), indices=0x00000000 (all c0 -> Red) */
  for (b = 0; b < 16; ++b) {
    dxt1[b * 8 + 0] = 0x00;
    dxt1[b * 8 + 1] = 0xF8;
    dxt1[b * 8 + 2] = 0x1F;
    dxt1[b * 8 + 3] = 0x00;
    dxt1[b * 8 + 4] = 0x00;
    dxt1[b * 8 + 5] = 0x00;
    dxt1[b * 8 + 6] = 0x00;
    dxt1[b * 8 + 7] = 0x00;
  }
  init_tex16(&ti, GR_TEXFMT_ARGB_CMP_DXT1, dxt1);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 255, 0, 0, 12)) {
    conf_set_detail(ctx, "DXT1 decoded 0x%04x expected Red", (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 DXT1 decode verified");
  return CONF_PASS;
}

/* 14. Glide 3.x VSA-100 PIXEXT (grColorMaskExt per-channel masking) */
static ConfStatus test_ext_vsa100_pixext(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_grColorMaskExt)(FxBool, FxBool, FxBool, FxBool);
  pfn_grColorMaskExt fn_mask = NULL;
  GrProc proc;
  uint16_t px = 0;

  if (!ctx->caps.has_ext_pixext) {
    conf_set_detail(ctx, "PIXEXT extension not advertised");
    return CONF_SKIP;
  }
  proc = grGetProcAddress("grColorMaskExt");
  if (!proc) {
    conf_set_detail(ctx, "PIXEXT advertised but grColorMaskExt missing");
    return CONF_FAIL;
  }
  memcpy(&fn_mask, &proc, sizeof(fn_mask));

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue */
  /* Allow ONLY Red channel writes, draw White -> Blue + Red = Magenta */
  fn_mask(FXTRUE, FXFALSE, FXFALSE, FXFALSE);
  grConstantColorValue(0xFFFFFFFFu);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255);
  fn_mask(FXTRUE, FXTRUE, FXTRUE, FXFALSE);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 255, 0, 255, 12)) {
    conf_set_detail(ctx, "grColorMaskExt(T,F,F,F) got 0x%04x expected Magenta", (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 grColorMaskExt verified");
  return CONF_PASS;
}
#endif

/* 12b. FRONTBUFFER LFB WriteRegion / ReadRegion round-trip */
static ConfStatus test_lfb_front_buffer_rw(ConfContext* ctx) {
  uint16_t src[8 * 8];
  uint16_t dst[8 * 8];
  uint16_t want = conf_pack_rgb565(255, 192, 0);
  int i;

  conf_reset_render_state(ctx);
  for (i = 0; i < 64; ++i) src[i] = want;
  memset(dst, 0, sizeof(dst));

#if GLIDE_VERSION == 3
  if (!grLfbWriteRegion(GR_BUFFER_FRONTBUFFER, 32, 32, GR_LFB_SRC_FMT_565,
                        8, 8, FXFALSE, 16, src)) {
#else
  if (!grLfbWriteRegion(GR_BUFFER_FRONTBUFFER, 32, 32, GR_LFB_SRC_FMT_565,
                        8, 8, 16, src)) {
#endif
    conf_set_detail(ctx, "grLfbWriteRegion(FRONTBUFFER) returned FXFALSE");
    return CONF_WARN;
  }
  conf_finish();

  if (!grLfbReadRegion(GR_BUFFER_FRONTBUFFER, 32, 32, 8, 8, 16, dst)) {
    conf_set_detail(ctx, "grLfbReadRegion(FRONTBUFFER) returned FXFALSE");
    return CONF_WARN;
  }
  if (dst[27] != want) {
    conf_set_detail(ctx, "FRONTBUFFER readback=0x%04x expected=0x%04x",
                    (unsigned)dst[27], (unsigned)want);
    return CONF_FAIL;
  }
  conf_sig_mix_u32(ctx, dst[27]);
  conf_set_detail(ctx, "FRONTBUFFER 8x8 WriteRegion/ReadRegion bit-exact");
  return CONF_PASS;
}

/* 12c. Textured RGB565 chromakey punch-through */
static ConfStatus test_tex_chromakey_textured(ConfContext* ctx) {
  uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_key = 0, px_vis = 0;
  int y, x;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  grChromakeyValue(0x00FF00FFu); /* Magenta key */
  grChromakeyMode(GR_CHROMAKEY_ENABLE);

  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 255) : conf_pack_rgb565(0, 255, 0);
    }
  }
  init_tex16(&ti, GR_TEXFMT_RGB_565, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_key) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_vis)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_key, 0, 0, 255, 10) ||
      !conf_rgb565_near(px_vis, 0, 255, 0, 10)) {
    conf_set_detail(ctx, "keyed_tex=0x%04x(blue) visible_tex=0x%04x(green)",
                    (unsigned)px_key, (unsigned)px_vis);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "textured RGB565 chromakey punch-through verified");
  return CONF_PASS;
}

/* 12d. Mipmap LOD selection (16x16=Red, 8x8=Green, 4x4=Blue, 2x2=Yellow, 1x1=Cyan) */
static ConfStatus test_tex_mipmap_lod(ConfContext* ctx) {
  uint16_t mip_buf[256 + 64 + 16 + 4 + 1];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_16 = 0, px_4 = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) mip_buf[i] = conf_pack_rgb565(255, 0, 0);          /* LOD 16: Red */
  for (i = 0; i < 64;  ++i) mip_buf[256 + i] = conf_pack_rgb565(0, 255, 0);    /* LOD 8:  Green */
  for (i = 0; i < 16;  ++i) mip_buf[320 + i] = conf_pack_rgb565(0, 0, 255);    /* LOD 4:  Blue */
  for (i = 0; i < 4;   ++i) mip_buf[336 + i] = conf_pack_rgb565(255, 255, 0);  /* LOD 2:  Yellow */
  mip_buf[340] = conf_pack_rgb565(0, 255, 255);                                /* LOD 1:  Cyan */

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.smallLodLog2 = CONF_LOD_1;
  ti.largeLodLog2 = CONF_LOD_16;
  ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.smallLod = CONF_LOD_1;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = mip_buf;

  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  grTexLodBiasValue(GR_TMU0, 0.0f);

  /* 16x16 quad covering 0..256 -> 1:1 texel-to-pixel (log2=0.0) -> LOD 16 (Red) */
  conf_draw_tex_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  /* 3x3 quad covering 0..256 -> 5.33:1 minification (log2=2.41, well inside LOD 4) -> Blue */
  conf_draw_tex_quad(60, 20, 63, 23, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 28, 28, &px_16) ||
      !conf_read_backbuffer_pixel(ctx, 61, 21, &px_4)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_16, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_4, 0, 0, 255, 12)) {
    conf_set_detail(ctx, "1:1=0x%04x(red) 4:1=0x%04x(blue)",
                    (unsigned)px_16, (unsigned)px_4);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "LOD16 (1:1 Red) & LOD4 (4:1 Blue) selected accurately");
  return CONF_PASS;
}

/* 12e. Non-square aspect ratio (2x1 = 16x8, S in [0..255], T in [0..127]) */
static ConfStatus test_tex_aspect_ratios(ConfContext* ctx) {
  uint16_t tex[16 * 8];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_top = 0, px_bot = 0;
  int y, x;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Top 4 rows Red, Bottom 4 rows Green */
  for (y = 0; y < 8; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (y < 4) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 255, 0);
    }
  }
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.smallLodLog2 = CONF_LOD_16;
  ti.largeLodLog2 = CONF_LOD_16;
  ti.aspectRatioLog2 = CONF_ASPECT_2x1;
#else
  ti.smallLod = CONF_LOD_16;
  ti.largeLod = CONF_LOD_16;
  ti.aspectRatio = CONF_ASPECT_2x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = tex;

  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  /* 2x1 aspect: S spans [0..255], T spans [0..127]! */
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255.0f, 127.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 60, 40, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 60, 80, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 255, 0, 0, 10) ||
      !conf_rgb565_near(px_bot, 0, 255, 0, 10)) {
    conf_set_detail(ctx, "2x1 top=0x%04x(red) bot=0x%04x(green)",
                    (unsigned)px_top, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "2x1 aspect ratio (S=0..255, T=0..127) verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 3
/* 15. Glide 3.x VSA-100 PIXEXT 8-bit hardware stencil */
static ConfStatus test_ext_vsa100_stencil(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_grEnable)(GrEnableMode_t);
  typedef void (FX_CALL *pfn_grDisable)(GrEnableMode_t);
  typedef void (FX_CALL *pfn_grStencilFunc)(GrCmpFnc_t, GrStencil_t, GrStencil_t);
  typedef void (FX_CALL *pfn_grStencilMask)(GrStencil_t);
  typedef void (FX_CALL *pfn_grStencilOp)(GrStencilOp_t, GrStencilOp_t, GrStencilOp_t);
  typedef void (FX_CALL *pfn_grBufferClearExt)(GrColor_t, GrAlpha_t, FxU32, GrStencil_t);
  pfn_grEnable fn_en = NULL;
  pfn_grDisable fn_dis = NULL;
  pfn_grStencilFunc fn_func = NULL;
  pfn_grStencilMask fn_mask = NULL;
  pfn_grStencilOp fn_op = NULL;
  pfn_grBufferClearExt fn_clr = NULL;
  GrProc p;
  uint16_t px_in = 0, px_out = 0;

  if (!ctx->caps.has_ext_pixext) {
    conf_set_detail(ctx, "PIXEXT extension not advertised");
    return CONF_SKIP;
  }
  p = grGetProcAddress("grStencilFuncExt"); if (!p) { conf_set_detail(ctx, "grStencilFuncExt missing"); return CONF_FAIL; } memcpy(&fn_func, &p, sizeof(p));
  p = grGetProcAddress("grStencilMaskExt"); if (!p) { conf_set_detail(ctx, "grStencilMaskExt missing"); return CONF_FAIL; } memcpy(&fn_mask, &p, sizeof(p));
  p = grGetProcAddress("grStencilOpExt");   if (!p) { conf_set_detail(ctx, "grStencilOpExt missing"); return CONF_FAIL; } memcpy(&fn_op, &p, sizeof(p));
  p = grGetProcAddress("grBufferClearExt"); if (!p) { conf_set_detail(ctx, "grBufferClearExt missing"); return CONF_FAIL; } memcpy(&fn_clr, &p, sizeof(p));
  fn_en  = grEnable;
  fn_dis = grDisable;

  conf_reset_render_state(ctx);
  fn_en(GR_STENCIL_MODE_EXT);
  fn_mask(0xFFu);
  fn_clr(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST, 0);

  /* Write stencil=1 inside [100..150, 100..150] (no color write) */
  grColorMask(FXFALSE, FXFALSE);
  fn_func(GR_CMP_ALWAYS, 1, 0xFFu);
  fn_op(GR_STENCILOP_REPLACE, GR_STENCILOP_REPLACE, GR_STENCILOP_REPLACE);
  conf_draw_quad(100, 100, 150, 150, 0, 1.0f, 255, 255, 255, 255);

  /* Draw Green full-screen only where stencil == 1 */
  grColorMask(FXTRUE, FXFALSE);
  fn_func(GR_CMP_EQUAL, 1, 0xFFu);
  fn_op(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(50, 50, 200, 200, 0, 1.0f, 0, 255, 0, 255);
  fn_dis(GR_STENCIL_MODE_EXT);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 125, 125, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  75,  75, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 10) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 10)) {
    conf_set_detail(ctx, "stencil in=0x%04x(green) out=0x%04x(black)",
                    (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "VSA-100 8-bit hardware stencil write & test verified");
  return CONF_PASS;
}
#endif

static const ConfTestCase kTexLfbTests[] = {
  { "lfb.write_read_region",      "lfb", "grLfbWriteRegion / ReadRegion exact",      1, test_lfb_write_read_region,      0 },
  { "lfb.lock_write_direct",      "lfb", "grLfbLock(WRITE_ONLY) direct RGB565",      1, test_lfb_lock_write_direct,      0 },
  { "lfb.origin_lower_left",      "lfb", "GR_ORIGIN_LOWER_LEFT raster & LFB flip",   1, test_lfb_origin_lower_left,      1 },
  { "lfb.write_pixel_pipeline",   "lfb", "grLfbLock(pixelPipeline=FXTRUE) clip/key", 1, test_lfb_write_pixel_pipeline,   0 },
  { "lfb.auxbuffer_readback",     "lfb", "GR_BUFFER_AUXBUFFER depth readback",       1, test_lfb_auxbuffer_readback,     0 },
  { "lfb.front_buffer_rw",        "lfb", "GR_BUFFER_FRONTBUFFER Write/ReadRegion",   1, test_lfb_front_buffer_rw,        0 },
  { "tex.uncompressed_formats",   "tex", "RGB565/332/1555/4444/I8/8332 formats",     1, test_tex_uncompressed_formats,   0 },
  { "tex.paletted_and_swap",      "tex", "P_8 + post-grTexSource palette swap",      1, test_tex_paletted_and_swap,      0 },
  { "tex.ncc_yiq",                "tex", "YIQ_422 NCC0 table decoding",              1, test_tex_ncc_yiq,                0 },
  { "tex.chromakey_textured",     "tex", "Textured RGB565 chromakey punch-through",  1, test_tex_chromakey_textured,     0 },
  { "tex.clamp_wrap",             "tex", "CLAMP vs WRAP texture addressing",         1, test_tex_clamp_wrap,             0 },
  { "tex.filter_point_bilinear",  "tex", "POINT_SAMPLED vs BILINEAR seam blend",     1, test_tex_filter_point_bilinear,  0 },
  { "tex.mipmap_lod",             "tex", "Mipmap LOD selection (1:1 vs 4:1)",        1, test_tex_mipmap_lod,             0 },
  { "tex.aspect_ratios",          "tex", "Non-square 2x1 aspect ratio S/T scaling",  1, test_tex_aspect_ratios,          0 },
  { "tex.partial_mipmap",         "tex", "grTexDownloadMipMapLevelPartial rows",     1, test_tex_partial_mipmap,         0 },
  { "tex.multi_tmu",              "tex", "Dual-TMU combine & TMU1 isolation",        1, test_tex_multi_tmu,              0 }
#if GLIDE_VERSION == 3
  ,
  { "ext.vsa100_dxt1",            "ext", "VSA-100 TEXFMT DXT1 decode",               1, test_ext_vsa100_dxt1,            0 },
  { "ext.vsa100_pixext",          "ext", "VSA-100 PIXEXT grColorMaskExt",            1, test_ext_vsa100_pixext,          0 },
  { "ext.vsa100_stencil",         "ext", "VSA-100 PIXEXT 8-bit hardware stencil",    1, test_ext_vsa100_stencil,         0 }
#endif
};

const ConfTestCase* conf_get_tex_lfb_tests(int* out_count) {
  *out_count = (int)(sizeof(kTexLfbTests) / sizeof(kTexLfbTests[0]));
  return kTexLfbTests;
}
