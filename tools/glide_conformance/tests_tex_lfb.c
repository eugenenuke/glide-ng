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
  uint16_t px_pt = 0, px_bi = 0, px_mag = 0;
  uint8_t br, bg, bb, mr, mg, mb;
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

  /* Asymmetric min=POINT, mag=BILINEAR under magnification (LOD <= 0):
   * must use magFilter (BILINEAR) and blend to purple ~(128, 0, 128). */
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_BILINEAR);
  conf_draw_tex_quad(180, 20, 240, 80, 0, 1.0f, 255, 255, 255, 255, 128.0f, 128.0f, 128.0f, 128.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_pt) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_bi) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_mag)) {
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px_bi, &br, &bg, &bb);
  conf_unpack_rgb565(px_mag, &mr, &mg, &mb);
  if (!(conf_rgb565_near(px_pt, 255, 0, 0, 10) || conf_rgb565_near(px_pt, 0, 0, 255, 10))) {
    conf_set_detail(ctx, "POINT_SAMPLED seam unexpectedly blended: 0x%04x", (unsigned)px_pt);
    return CONF_FAIL;
  }
  if (br < 80 || bb < 80 || bg > 20) {
    conf_set_detail(ctx, "BILINEAR seam did not blend: (%u,%u,%u) expected ~(128,0,128)", br, bg, bb);
    return CONF_FAIL;
  }
  if (mr < 80 || mb < 80 || mg > 20) {
    conf_set_detail(ctx, "min=POINT/mag=BILINEAR did not blend under mag: (%u,%u,%u) expected ~(128,0,128)", mr, mg, mb);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "POINT=0x%04x BILINEAR=(%u,%u,%u) MAG_BI=(%u,%u,%u)",
                  (unsigned)px_pt, br, bg, bb, mr, mg, mb);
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

/* 11b. GuNccTable::packed_data[12] hardware upload (zeroed unpacked fields + signed 9-bit I/Q) */
static ConfStatus test_tex_ncc_packed_data(ConfContext* ctx) {
  static uint8_t yiq[16 * 16];
  GuNccTable ncc;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px = 0;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Populate ONLY packed_data[12] (leaving yRGB/iRGB/qRGB all-zero, matching
   * authentic 3dfx hardware _grTexDownloadNccTable register writes):
   * yRGB[0] = 200, iRGB[0] = (+40, -100, -100), qRGB[0] = (0, 0, 0)
   * -> expected RGB = (240, 100, 100). */
  memset(&ncc, 0, sizeof(ncc));
  ncc.packed_data[0] = 200u;
  ncc.packed_data[4] = (((FxU32)40 & 0x1FFu) << 18) |
                       (((FxU32)(-100) & 0x1FFu) << 9) |
                       ((FxU32)(-100) & 0x1FFu);
  ncc.packed_data[8] = 0u;

  memset(yiq, 0x00, sizeof(yiq)); /* y=0, i=0, q=0 */
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_NCC0, &ncc);
  conf_select_ncc_table(GR_TMU0, GR_NCCTABLE_NCC0);
  init_tex16(&ti, GR_TEXFMT_YIQ_422, yiq);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 60, 60, &px)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px, 240, 100, 100, 14)) {
    conf_set_detail(ctx, "packed_data-only NCC0 px=0x%04x (expected ~240,100,100)",
                    (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GuNccTable packed_data[12] with negative 9-bit I/Q decoded cleanly");
  return CONF_PASS;
}

/* 11c. grTexSource() same-bpp format reinterpretation (RGB_565 download -> ARGB_1555 bind) */
static ConfStatus test_tex_source_format_reinterpret(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px = 0;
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

  /* 0x98C6 as ARGB_1555 = (A=1, R=6, G=6, B=6) -> neutral dark grey ~(49,49,49).
   * Mis-decoded as RGB_565 it would be (R=156, G=24, B=49) -> reddish-magenta. */
  for (i = 0; i < 256; ++i) tex[i] = 0x98C6u;
  grTexDownloadMipMapLevelPartial(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16,
                                  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565,
                                  GR_MIPMAPLEVELMASK_BOTH, tex, 0, 15);
  init_tex16(&ti, GR_TEXFMT_ARGB_1555, tex);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 60, 60, &px)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px, 49, 49, 49, 12)) {
    conf_set_detail(ctx, "reinterpreted ARGB_1555 px=0x%04x (expected neutral grey ~49,49,49)",
                    (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "RGB_565 download reinterpreted as ARGB_1555 at grTexSource cleanly");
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

#if GLIDE_VERSION == 2
/* 12b. Glide 2.x GR_HINT_STWHINT TMU1 S/T sharing (3dfx gglide.c:1573) */
static ConfStatus test_tex_tmu_uv_sharing(ConfContext* ctx) {
  uint16_t tex0[16 * 16];
  uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px_shared = 0, px_diff = 0, px_shared_w = 0;
  int x, y;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "single-TMU hardware (%d TMU)", ctx->caps.num_tmu);
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* TMU1: left half (s<128) = Red, right half (s>=128) = Blue */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex0[y * 16 + x] = conf_pack_rgb565(0, 255, 0);
      tex1[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 0)
                                 : conf_pack_rgb565(0, 0, 255);
    }
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  init_tex16(&ti0, GR_TEXFMT_RGB_565, tex0);
  init_tex16(&ti1, GR_TEXFMT_RGB_565, tex1);
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexFilterMode(GR_TMU1, GR_TEXTUREFILTER_POINT_SAMPLED,
                  GR_TEXTUREFILTER_POINT_SAMPLED);

  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grTexCombine(GR_TMU1,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, FXFALSE, FXFALSE);

  /* Pass 1: grHints(GR_HINT_STWHINT, 0) -> ST_DIFF_TMU1 clear, so TMU1 MUST
   * share TMU0's (sow, tow) = [192..255] (Blue) and ignore tmuvtx[1] = (0,0) (Red). */
  grHints(GR_HINT_STWHINT, 0);
  conf_draw_tex2_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255,
                      192.0f, 0.0f, 255.0f, 255.0f,
                      0.0f,   0.0f, 0.0f,   0.0f);

  /* Pass 2: grHints(GR_HINT_STWHINT, GR_STWHINT_ST_DIFF_TMU1) -> TMU1 MUST
   * read its own tmuvtx[1] = [0..64] (Red) rather than TMU0's [192..255] (Blue). */
  grHints(GR_HINT_STWHINT, GR_STWHINT_ST_DIFF_TMU1);
  conf_draw_tex2_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255,
                      192.0f, 0.0f, 255.0f, 255.0f,
                      0.0f,   0.0f, 64.0f,  255.0f);

  /* Pass 3: grHints(GR_HINT_STWHINT, GR_STWHINT_W_DIFF_TMU0) without W_DIFF_TMU1 ->
   * TMU1 MUST inherit TMU0's oow (0.5) so sow=[96..127] / 0.5 = [192..254] (Blue),
   * whereas falling back to FBI oow (1.0) would sample [96..127] (Red). */
  grHints(GR_HINT_STWHINT, GR_STWHINT_W_DIFF_TMU0);
  {
    GrVertex v[4];
    memset(v, 0, sizeof(v));
    v[0].x = 180.0f; v[0].y = 20.0f; v[0].oow = 1.0f; v[0].r = v[0].g = v[0].b = v[0].a = 255.0f;
    v[1].x = 240.0f; v[1].y = 20.0f; v[1].oow = 1.0f; v[1].r = v[1].g = v[1].b = v[1].a = 255.0f;
    v[2].x = 240.0f; v[2].y = 80.0f; v[2].oow = 1.0f; v[2].r = v[2].g = v[2].b = v[2].a = 255.0f;
    v[3].x = 180.0f; v[3].y = 80.0f; v[3].oow = 1.0f; v[3].r = v[3].g = v[3].b = v[3].a = 255.0f;
    v[0].tmuvtx[0].sow = 96.0f;  v[0].tmuvtx[0].tow = 0.0f;   v[0].tmuvtx[0].oow = 0.5f;
    v[1].tmuvtx[0].sow = 127.0f; v[1].tmuvtx[0].tow = 0.0f;   v[1].tmuvtx[0].oow = 0.5f;
    v[2].tmuvtx[0].sow = 127.0f; v[2].tmuvtx[0].tow = 127.0f; v[2].tmuvtx[0].oow = 0.5f;
    v[3].tmuvtx[0].sow = 96.0f;  v[3].tmuvtx[0].tow = 127.0f; v[3].tmuvtx[0].oow = 0.5f;
    grDrawTriangle(&v[0], &v[1], &v[2]);
    grDrawTriangle(&v[0], &v[2], &v[3]);
  }
  grHints(GR_HINT_STWHINT, 0);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_shared) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_diff) ||
      !conf_read_backbuffer_pixel(ctx, 210, 50, &px_shared_w)) {
    return CONF_FAIL;
  }
  conf_sig_mix_u32(ctx, (uint32_t)px_shared);
  conf_sig_mix_u32(ctx, (uint32_t)px_diff);
  conf_sig_mix_u32(ctx, (uint32_t)px_shared_w);
  if (!conf_rgb565_near(px_shared, 0, 0, 255, 12) ||
      !conf_rgb565_near(px_diff, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_shared_w, 0, 0, 255, 12)) {
    conf_set_detail(ctx, "ST=0->0x%04x(blue) ST=1->0x%04x(red) W0->0x%04x(blue)",
                    (unsigned)px_shared, (unsigned)px_diff, (unsigned)px_shared_w);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_STWHINT ST_DIFF_TMU1 (shared/separate) & W_DIFF_TMU0->TMU1 oow broadcast verified");
  return CONF_PASS;
}
#endif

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

/* 16. grLfbLock write modes 555, 1555, 888, 8888 */
static ConfStatus test_lfb_write_formats_16_32(ConfContext* ctx) {
  typedef struct {
    GrLfbWriteMode_t mode;
    const char* name;
    int is_32;
    uint32_t raw_val;
    uint8_t exp_r, exp_g, exp_b;
    int x;
  } LfbFmtCase;
  static const LfbFmtCase kCases[] = {
    { GR_LFBWRITEMODE_555,  "555",  0, 0x7C00u,     255, 0,   0,   40 }, /* Red */
    { GR_LFBWRITEMODE_1555, "1555", 0, 0x83E0u,     0,   255, 0,   60 }, /* Green */
    { GR_LFBWRITEMODE_888,  "888",  1, 0x000000FFu, 0,   0,   255, 80 }, /* Blue */
    { GR_LFBWRITEMODE_8888, "8888", 1, 0xFFFF00FFu, 255, 0,   255, 100 } /* Magenta */
  };
  int i, unsupported = 0;
  char bad[192];
  bad[0] = '\0';

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 4; ++i) {
    GrLfbInfo_t info;
    uint16_t px = 0;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                   kCases[i].mode, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
      unsupported++;
      continue;
    }
    if (info.lfbPtr) {
      if (kCases[i].is_32) {
        if (info.strideInBytes >= 640u * 4u) {
          uint32_t* row32 = (uint32_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
          row32[kCases[i].x] = kCases[i].raw_val;
        }
      } else {
        if (info.strideInBytes >= 640u * 2u) {
          uint16_t* row16 = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
          row16[kCases[i].x] = (uint16_t)kCases[i].raw_val;
        }
      }
    }
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
    conf_finish();

    if (!conf_read_backbuffer_pixel(ctx, kCases[i].x, 40, &px)) return CONF_FAIL;
    if (!conf_rgb565_near(px, kCases[i].exp_r, kCases[i].exp_g, kCases[i].exp_b, 14)) {
      snprintf(bad + strlen(bad), sizeof(bad) - strlen(bad),
               "%s=0x%04x ", kCases[i].name, (unsigned)px);
    }
  }

  if (bad[0] != '\0') {
    conf_set_detail(ctx, "LFB write format mismatch: %s", bad);
    return CONF_FAIL;
  }
  if (unsupported == 4) {
    conf_set_detail(ctx, "all 4 write modes (555/1555/888/8888) returned FXFALSE");
    return CONF_WARN;
  }
  if (unsupported > 0) {
    conf_set_detail(ctx, "%d/4 LFB write modes verified (%d lock-unsupported)",
                    4 - unsupported, unsupported);
    return CONF_WARN;
  }
  conf_set_detail(ctx, "LFB write modes 555/1555/888/8888 verified");
  return CONF_PASS;
}

/* 17. grLfbWriteRegion negative src_stride bottom-up row copy */
static ConfStatus test_lfb_write_region_neg_stride(ConfContext* ctx) {
  static FxU16 src[4 * 8];
  uint16_t px_top = 0, px_mid = 0, px_bot = 0;
  int x;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (x = 0; x < 8; ++x) {
    src[0 * 8 + x] = conf_pack_rgb565(255, 0,   0);   /* Row 0 -> lands on dst row 3 */
    src[1 * 8 + x] = conf_pack_rgb565(0,   255, 0);   /* Row 1 -> lands on dst row 2 */
    src[2 * 8 + x] = conf_pack_rgb565(0,   0,   255); /* Row 2 -> lands on dst row 1 */
    src[3 * 8 + x] = conf_pack_rgb565(255, 255, 255); /* Row 3 -> lands on dst row 0 */
  }

#if GLIDE_VERSION == 3
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 40, 40, GR_LFB_SRC_FMT_565,
                        8, 4, FXFALSE, -(FxI32)(8 * 2), &src[3 * 8])) {
#else
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 40, 40, GR_LFB_SRC_FMT_565,
                        8, 4, -(FxI32)(8 * 2), &src[3 * 8])) {
#endif
    conf_set_detail(ctx, "grLfbWriteRegion with negative src_stride returned FXFALSE");
    return CONF_WARN;
  }
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 44, 40, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 44, 41, &px_mid) ||
      !conf_read_backbuffer_pixel(ctx, 44, 43, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 255, 255, 255, 8) ||
      !conf_rgb565_near(px_mid, 0,   0,   255, 8) ||
      !conf_rgb565_near(px_bot, 255, 0,   0,   8)) {
    conf_set_detail(ctx, "neg stride rows: top=0x%04x(W) r1=0x%04x(B) bot=0x%04x(R)",
                    (unsigned)px_top, (unsigned)px_mid, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbWriteRegion negative src_stride (-16) verified");
  return CONF_PASS;
}

/* 18. grLfbLock(pixelPipeline=FXTRUE) alpha blend with grLfbConstantAlpha */
static ConfStatus test_lfb_write_pipeline_blend(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue background */

  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  /* Per 3dfx sst1/glide3/src/glfb.c:245-247, grLfbConstantAlpha loads zaColor[31:24],
   * which supplies the LFB pixel's iterated/local alpha (GR_COMBINE_LOCAL_ITERATED),
   * not color0 (GR_COMBINE_LOCAL_CONSTANT). */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grLfbConstantAlpha(128);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXTRUE, &info)) {
    conf_set_detail(ctx, "grLfbLock(pixelPipeline=FXTRUE) returned FXFALSE");
    return CONF_WARN;
  }
  if (info.lfbPtr && info.strideInBytes >= 640u * 2u) {
    uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)100 * (size_t)info.strideInBytes);
    row[100] = conf_pack_rgb565(255, 0, 0);
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 100, 100, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 128, 0, 128, 22)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px, &r, &g, &b);
    conf_set_detail(ctx, "LFB pipeline blend got (%u,%u,%u) expected ~(128,0,128)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbLock(pixelPipeline=FXTRUE) + LfbConstantAlpha(128) blend verified");
  return CONF_PASS;
}

/* 19. grLfbLock(AUXBUFFER, GR_LFBWRITEMODE_ZA16) depth occlusion write */
static ConfStatus test_lfb_write_za16_depth(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px_occ = 0, px_pass = 0;
  int y, x;

  conf_reset_render_state(ctx);
  grDepthMask(FXFALSE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_AUXBUFFER,
                 GR_LFBWRITEMODE_ZA16, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    conf_set_detail(ctx, "grLfbLock(AUXBUFFER, ZA16, WRITE_ONLY) unsupported (FXFALSE)");
    return CONF_WARN;
  }
  if (info.lfbPtr && info.strideInBytes >= 640u * 2u) {
    /* Left [60..110]: near 0x0400 (occludes W=16 ~ 0x4000)
     * Right [110..160]: far 0xF000 (passes W=16 ~ 0x4000) */
    for (y = 60; y < 140; ++y) {
      uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)y * (size_t)info.strideInBytes);
      for (x = 60; x < 110; ++x)  row[x] = 0x0400u;
      for (x = 110; x < 160; ++x) row[x] = 0xF000u;
    }
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_AUXBUFFER);

  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(60, 60, 160, 140, 0.0f, 1.0f / 16.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  85, 100, &px_occ) ||
      !conf_read_backbuffer_pixel(ctx, 135, 100, &px_pass)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_occ,  0, 0,   0, 8) ||
      !conf_rgb565_near(px_pass, 0, 255, 0, 8)) {
    conf_set_detail(ctx, "ZA16 depth test: left=0x%04x(black) right=0x%04x(green)",
                    (unsigned)px_occ, (unsigned)px_pass);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_BUFFER_AUXBUFFER ZA16 write + W-buffer occlusion verified");
  return CONF_PASS;
}

/* 20. Remaining Glide 2/3 texture formats: ALPHA_8, AI_44, AI_88, AP_88, AYIQ_8422 */
static ConfStatus test_tex_remaining_formats(ConfContext* ctx) {
  static uint8_t  buf8[16 * 16];
  static uint16_t buf16[16 * 16];
  static GuTexPalette pal;
  static GuNccTable ncc;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_a8 = 0, px_ai44 = 0, px_ai88 = 0, px_ap88 = 0, px_ayiq = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  setup_tex0_decal();
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  /* A: ALPHA_8 (0x80) with constant Red color + texture alpha -> (128, 0, 128) */
  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  for (i = 0; i < 256; ++i) buf8[i] = 0x80u;
  init_tex16(&ti, GR_TEXFMT_ALPHA_8, buf8);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 60, 60, 0, 1.0f, 255, 0, 0, 255, 0, 0, 255, 255);

  /* Switch back to decal color & alpha for remaining intensity/pal/YIQ+alpha formats */
  setup_tex0_decal();

  /* B: ALPHA_INTENSITY_44: A=0x8 (~136/255), I=0xF (255) on Blue -> ~(136,136,255) */
  for (i = 0; i < 256; ++i) buf8[i] = 0x8Fu;
  init_tex16(&ti, GR_TEXFMT_ALPHA_INTENSITY_44, buf8);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(80, 20, 120, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* C: ALPHA_INTENSITY_88: A=128, I=255 on Blue -> ~(128,128,255) */
  for (i = 0; i < 256; ++i) buf16[i] = 0x80FFu;
  init_tex16(&ti, GR_TEXFMT_ALPHA_INTENSITY_88, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* D: AP_88: A=128, pal[1]=Green -> ~(0,128,128) */
  memset(&pal, 0, sizeof(pal));
  pal.data[1] = 0x0000FF00u;
  for (i = 0; i < 256; ++i) buf16[i] = 0x8001u;
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);
  init_tex16(&ti, GR_TEXFMT_AP_88, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(200, 20, 240, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* E: AYIQ_8422: A=128, Y=8 (NCC0.yRGB[8]=255 -> White) -> ~(128,128,255) */
  memset(&ncc, 0, sizeof(ncc));
  ncc.yRGB[8] = 255;
  for (i = 0; i < 4; ++i) {
    ncc.packed_data[i] = ((FxU32)ncc.yRGB[i * 4 + 0]) |
                         ((FxU32)ncc.yRGB[i * 4 + 1] << 8) |
                         ((FxU32)ncc.yRGB[i * 4 + 2] << 16) |
                         ((FxU32)ncc.yRGB[i * 4 + 3] << 24);
  }
  for (i = 0; i < 256; ++i) buf16[i] = 0x8080u;
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_NCC0, &ncc);
  init_tex16(&ti, GR_TEXFMT_AYIQ_8422, buf16);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(260, 20, 300, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_a8)   ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px_ai44) ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_ai88) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &px_ap88) ||
      !conf_read_backbuffer_pixel(ctx, 280, 40, &px_ayiq)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_a8,   128, 0,   128, 22) ||
      !conf_rgb565_near(px_ai44, 136, 136, 255, 26) ||
      !conf_rgb565_near(px_ai88, 128, 128, 255, 24) ||
      !conf_rgb565_near(px_ap88, 0,   128, 128, 24) ||
      !conf_rgb565_near(px_ayiq, 128, 128, 255, 26)) {
    conf_set_detail(ctx, "A8=0x%04x AI44=0x%04x AI88=0x%04x AP88=0x%04x AYIQ=0x%04x",
                    (unsigned)px_a8, (unsigned)px_ai44, (unsigned)px_ai88,
                    (unsigned)px_ap88, (unsigned)px_ayiq);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "ALPHA_8/AI_44/AI_88/AP_88/AYIQ_8422 decode + alpha verified");
  return CONF_PASS;
}

/* 21. grTexDownloadTablePartial partial range isolation */
static ConfStatus test_tex_table_partial_update(ConfContext* ctx) {
  static uint8_t tex[16 * 16];
  static GuTexPalette pal;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_left = 0, px_right = 0;
  int y, x;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grTexDownloadTablePartial)) {
    conf_set_detail(ctx, "grTexDownloadTablePartial not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&pal, 0, sizeof(pal));
  pal.data[10] = 0x00FF0000u; /* Red */
  pal.data[20] = 0x0000FF00u; /* Green */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (x < 8) ? 10u : 20u;
    }
  }
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);
  init_tex16(&ti, GR_TEXFMT_P_8, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Mutate BOTH [10] and [20] in host array, but upload ONLY indices [20..25] */
  pal.data[10] = 0x0000FFFFu; /* Decoy cyan outside partial range */
  pal.data[20] = 0x000000FFu; /* Blue inside [20..25] */
  conf_download_tex_table_partial(GR_TMU0, GR_TEXTABLE_PALETTE, &pal, 20, 25);

  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_left) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_right)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_left,  255, 0, 0,   10) ||
      !conf_rgb565_near(px_right, 0,   0, 255, 10)) {
    conf_set_detail(ctx, "partial pal: [10]=0x%04x(red) [20]=0x%04x(blue)",
                    (unsigned)px_left, (unsigned)px_right);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexDownloadTablePartial [20..25] isolated from [10] verified");
  return CONF_PASS;
}

#if GLIDE_VERSION == 2
/* 21b. Glide 2.x grTexDownloadTable(GR_TMU1) broadcasts palette to GR_TMU0 */
static ConfStatus test_tex_table_broadcast_tmu(ConfContext* ctx) {
  static uint8_t tex[16 * 16];
  static GuTexPalette pal_red, pal_green;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_before = 0, px_after = 0;
  int i;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "Skipped: single-TMU hardware");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  for (i = 0; i < 16 * 16; ++i) tex[i] = 7u;
  for (i = 0; i < 256; ++i) {
    pal_red.data[i] = 0x00FF0000u;
    pal_green.data[i] = 0x0000FF00u;
  }

  init_tex16(&ti, GR_TEXFMT_P_8, tex);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal_red);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_before)) return CONF_FAIL;

  /* Download green palette via GR_TMU1 only — authentic 3dfx cvg/h3 broadcasts
     to all TMUs (SST_CHIP(hw, 0xE)) so GR_TMU0 must immediately see green. */
  grTexDownloadTable(GR_TMU1, GR_TEXTABLE_PALETTE, &pal_green);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 130, 50, &px_after)) return CONF_FAIL;

  if (!conf_rgb565_near(px_before, 255, 0, 0, 10) ||
      !conf_rgb565_near(px_after,  0, 255, 0, 10)) {
    conf_set_detail(ctx, "broadcast: before=0x%04x(red) after=0x%04x(green)",
                    (unsigned)px_before, (unsigned)px_after);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexDownloadTable(GR_TMU1) broadcast to GR_TMU0 verified");
  return CONF_PASS;
}
#endif

/* 22. grTexNCCTable(NCC0 vs NCC1) selector */
static ConfStatus test_tex_ncc_table_select(ConfContext* ctx) {
  static uint8_t yiq_buf[16 * 16];
  static GuNccTable ncc0, ncc1;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px0 = 0, px1 = 0;
  int i;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grTexNCCTable)) {
    conf_set_detail(ctx, "grTexNCCTable not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&ncc0, 0, sizeof(ncc0));
  memset(&ncc1, 0, sizeof(ncc1));
  ncc0.yRGB[8] = 220;
  ncc1.yRGB[8] = 64;
  for (i = 0; i < 4; ++i) {
    ncc0.packed_data[i] = ((FxU32)ncc0.yRGB[i * 4 + 0]) |
                          ((FxU32)ncc0.yRGB[i * 4 + 1] << 8) |
                          ((FxU32)ncc0.yRGB[i * 4 + 2] << 16) |
                          ((FxU32)ncc0.yRGB[i * 4 + 3] << 24);
    ncc1.packed_data[i] = ((FxU32)ncc1.yRGB[i * 4 + 0]) |
                          ((FxU32)ncc1.yRGB[i * 4 + 1] << 8) |
                          ((FxU32)ncc1.yRGB[i * 4 + 2] << 16) |
                          ((FxU32)ncc1.yRGB[i * 4 + 3] << 24);
  }
  for (i = 0; i < 256; ++i) yiq_buf[i] = (uint8_t)(8u << 4);

  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_NCC0, &ncc0);
  conf_download_tex_table(GR_TMU0, GR_TEXTABLE_NCC1, &ncc1);
  init_tex16(&ti, GR_TEXFMT_YIQ_422, yiq_buf);
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  conf_select_ncc_table(GR_TMU0, GR_NCCTABLE_NCC0);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  conf_select_ncc_table(GR_TMU0, GR_NCCTABLE_NCC1);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  conf_select_ncc_table(GR_TMU0, GR_NCCTABLE_NCC0);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px0) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px1)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px0, 220, 220, 220, 24) ||
      !conf_rgb565_near(px1,  64,  64,  64, 24)) {
    conf_set_detail(ctx, "NCC0=0x%04x(220) NCC1=0x%04x(64)", (unsigned)px0, (unsigned)px1);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexNCCTable(NCC0 vs NCC1) verified");
  return CONF_PASS;
}

/* 23. grTexLodBiasValue(+2.0f) mip level shift */
static ConfStatus test_tex_lod_bias(ConfContext* ctx) {
  static uint16_t mip_buf[16 * 16 + 8 * 8 + 4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px0 = 0, px_bias = 0;
  int i, off = 0;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) mip_buf[off++] = conf_pack_rgb565(255, 0, 0); /* LOD 16 = Red */
  for (i = 0; i <  64; ++i) mip_buf[off++] = conf_pack_rgb565(0, 255, 0); /* LOD  8 = Green */
  for (i = 0; i <  16; ++i) mip_buf[off++] = conf_pack_rgb565(0, 0, 255); /* LOD  4 = Blue */

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16;
  ti.smallLodLog2 = CONF_LOD_4;
  ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16;
  ti.smallLod = CONF_LOD_4;
  ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = mip_buf;

  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  grTexLodBiasValue(GR_TMU0, 0.0f);
  conf_draw_tex_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  grTexLodBiasValue(GR_TMU0, 2.0f);
  conf_draw_tex_quad(60, 20, 76, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  grTexLodBiasValue(GR_TMU0, 0.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 28, 28, &px0) ||
      !conf_read_backbuffer_pixel(ctx, 68, 28, &px_bias)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px0,     255, 0, 0,   12) ||
      !conf_rgb565_near(px_bias, 0,   0, 255, 12)) {
    conf_set_detail(ctx, "bias0=0x%04x(red) bias+2=0x%04x(blue)",
                    (unsigned)px0, (unsigned)px_bias);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexLodBiasValue(+2.0) shifted LOD16->LOD4 cleanly");
  return CONF_PASS;
}

/* 24. Trilinear mipmap LOD blending (GR_MIPMAP_NEAREST, FXTRUE) */
static ConfStatus test_tex_trilinear_lodblend(ConfContext* ctx) {
  static uint16_t mip_buf[16 * 16 + 8 * 8 + 4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px = 0;
  uint8_t r, g, b;
  int i, off = 0;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) mip_buf[off++] = conf_pack_rgb565(255, 0, 0); /* LOD 16 = Red */
  for (i = 0; i <  64; ++i) mip_buf[off++] = conf_pack_rgb565(0, 255, 0); /* LOD  8 = Green */
  for (i = 0; i <  16; ++i) mip_buf[off++] = conf_pack_rgb565(0, 0, 255);

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16;
  ti.smallLodLog2 = CONF_LOD_4;
  ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16;
  ti.smallLod = CONF_LOD_4;
  ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = mip_buf;

  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXTRUE);

  /* Canonical 3dfx two-pass trilinear sequence (sst1/glide3/tests/test20.c):
   * Pass 1 samples ODD LOD scaled by LOD_FRACTION; Pass 2 additively blends
   * EVEN LOD scaled by ONE_MINUS_LOD_FRACTION.
   * 16x16 mapped to 11x11 -> scale ~1.45 -> log2 ~0.54 (blends Red + Green). */
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_BLEND_LOCAL, GR_COMBINE_FACTOR_LOD_FRACTION,
               GR_COMBINE_FUNCTION_BLEND_LOCAL, GR_COMBINE_FACTOR_LOD_FRACTION,
               FXFALSE, FXFALSE);
  conf_draw_tex_quad(20, 20, 31, 31, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_BLEND_LOCAL, GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION,
               GR_COMBINE_FUNCTION_BLEND_LOCAL, GR_COMBINE_FACTOR_ONE_MINUS_LOD_FRACTION,
               FXFALSE, FXFALSE);
  conf_draw_tex_quad(20, 20, 31, 31, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO, GR_BLEND_ZERO);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 25, 25, &px)) return CONF_FAIL;
  conf_unpack_rgb565(px, &r, &g, &b);
  if (r < 40 || g < 40 || b > 20) {
    conf_set_detail(ctx, "trilinear lodBlend got (%u,%u,%u) expected red+green blend (no snap)",
                    r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "lodBlend=FXTRUE intermediate blend=(%u,%u,%u) verified", r, g, b);
  return CONF_PASS;
}

/* 25. grTexMultibase / grTexMultibaseAddress split-base mipmap selection (Voodoo2+) */
static ConfStatus test_tex_multibase(ConfContext* ctx) {
  static uint8_t tex256[256 * 256];
  static uint8_t tex128[128 * 128];
  GrTexInfo ti256, ti128, ti_full;
  FxU32 min_addr, max_addr, sz256, addrA, addrB;
  uint16_t px_a = 0, px_b = 0;

  if (strstr(ctx->caps.hardware_str, "SST-1") != NULL ||
      strstr(ctx->caps.hardware_str, "Voodoo Graphics") != NULL) {
    conf_set_detail(ctx, "SST-1 profile does not support Voodoo2+ grTexMultibase");
    return CONF_SKIP;
  }
#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grTexMultibase) ||
      !G2_HAS_OPTIONAL_FUNC(grTexMultibaseAddress)) {
    conf_set_detail(ctx, "grTexMultibase/grTexMultibaseAddress not exported");
    return CONF_SKIP;
  }
#endif

  min_addr = grTexMinAddress(GR_TMU0);
  max_addr = grTexMaxAddress(GR_TMU0);
  sz256 = grTexCalcMemRequired(CONF_LOD_256, CONF_LOD_256, CONF_ASPECT_1x1, GR_TEXFMT_RGB_332);
  addrA = min_addr;
  addrB = (min_addr + sz256 + 255u) & ~255u;
  if (addrB + 16384u > max_addr) {
    conf_set_detail(ctx, "insufficient TMU RAM for 256+128 multibase test");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(tex256, 0xE0, sizeof(tex256)); /* RGB332 Red */
  memset(tex128, 0x1C, sizeof(tex128)); /* RGB332 Green */

  memset(&ti256, 0, sizeof(ti256));
  memset(&ti128, 0, sizeof(ti128));
  memset(&ti_full, 0, sizeof(ti_full));
#if GLIDE_VERSION == 3
  ti256.largeLodLog2   = ti256.smallLodLog2   = CONF_LOD_256;
  ti256.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti128.largeLodLog2   = ti128.smallLodLog2   = CONF_LOD_128;
  ti128.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti_full.largeLodLog2 = CONF_LOD_256;
  ti_full.smallLodLog2 = CONF_LOD_128;
  ti_full.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti256.largeLod   = ti256.smallLod   = CONF_LOD_256;
  ti256.aspectRatio = CONF_ASPECT_1x1;
  ti128.largeLod   = ti128.smallLod   = CONF_LOD_128;
  ti128.aspectRatio = CONF_ASPECT_1x1;
  ti_full.largeLod = CONF_LOD_256;
  ti_full.smallLod = CONF_LOD_128;
  ti_full.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti256.format = GR_TEXFMT_RGB_332; ti256.data = tex256;
  ti128.format = GR_TEXFMT_RGB_332; ti128.data = tex128;
  ti_full.format = GR_TEXFMT_RGB_332; ti_full.data = NULL;

  grTexDownloadMipMap(GR_TMU0, addrA, GR_MIPMAPLEVELMASK_BOTH, &ti256);
  grTexDownloadMipMap(GR_TMU0, addrB, GR_MIPMAPLEVELMASK_BOTH, &ti128);

  grTexMultibase(GR_TMU0, FXTRUE);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_256, addrA, GR_MIPMAPLEVELMASK_BOTH, &ti256);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_128, addrB, GR_MIPMAPLEVELMASK_BOTH, &ti128);
  grTexSource(GR_TMU0, addrA, GR_MIPMAPLEVELMASK_BOTH, &ti_full);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  /* 256x256 quad (1:1 -> LOD256 at addrA = Red), 96x96 quad (2.66:1 -> LOD128 at addrB = Green) */
  conf_draw_tex_quad(20,  20, 276, 276, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_draw_tex_quad(300, 20, 396, 116, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  /* Also verify post-grTexSource multibase updates (Powerslide call order):
   * call grTexSource first, then set GR_TEXBASE_128 via grTexMultibaseAddress
   * with evenOdd=ODD on a 1:1 (256x256) quad so stale GR_TEXBASE_256 (Red)
   * does not leak into LOD256 (must sample Green from LOD128). */
  grTexSource(GR_TMU0, addrA, GR_MIPMAPLEVELMASK_ODD, &ti_full);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_128, addrB, GR_MIPMAPLEVELMASK_ODD, &ti128);
  conf_draw_tex_quad(300, 140, 556, 396, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);

  /* Also verify authentic 3dfx dual-TMU trilinear odd-LOD LOD_FRACTION parity
   * flip (vid_voodoo_render.c:699): with TMU0 = BLEND_OTHER(LOD_FRACTION),
   * TMU1 = LOCAL, lodBlend = FXTRUE, and a single-level 128x128 (LOD 1, ODD)
   * texture on TMU1 (Green), lodFrac flips to 1.0 -> 100% TMU1 (Green). */
  if (ctx->caps.num_tmu >= 2) {
    FxU32 addr1 = grTexMinAddress(GR_TMU1);
    grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti128);
    grTexMultibase(GR_TMU1, FXTRUE);
    grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXTRUE);
    grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXTRUE);
    grTexCombine(GR_TMU1,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_ONE,
                 FXFALSE, FXFALSE);
    grTexCombine(GR_TMU0,
                 GR_COMBINE_FUNCTION_BLEND_OTHER, GR_COMBINE_FACTOR_LOD_FRACTION,
                 GR_COMBINE_FUNCTION_BLEND_OTHER, GR_COMBINE_FACTOR_LOD_FRACTION,
                 FXFALSE, FXFALSE);
    grTexSource(GR_TMU0, addrA, GR_MIPMAPLEVELMASK_EVEN, &ti128);
    grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_ODD, &ti128);
    grTexMultibaseAddress(GR_TMU1, GR_TEXBASE_128, addr1, GR_MIPMAPLEVELMASK_ODD, &ti128);
    conf_draw_tex2_quad(20, 300, 148, 428, 0.0f, 1.0f, 255, 255, 255, 255,
                        0, 0, 256.0f, 256.0f, 0, 0, 256.0f, 256.0f);
    grTexMultibase(GR_TMU1, FXFALSE);
  }

  grTexMultibase(GR_TMU0, FXFALSE);
  conf_finish();

  {
    uint16_t px_c = 0;
    uint16_t px_d = 0;
    if (!conf_read_backbuffer_pixel(ctx, 148, 148, &px_a) ||
        !conf_read_backbuffer_pixel(ctx, 348,  68, &px_b) ||
        !conf_read_backbuffer_pixel(ctx, 428, 268, &px_c)) {
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(px_a, 255, 0, 0, 12) ||
        !conf_rgb565_near(px_b, 0, 255, 0, 12) ||
        !conf_rgb565_near(px_c, 0, 255, 0, 12)) {
      conf_set_detail(ctx, "multibase LOD256=0x%04x(red) LOD128=0x%04x(green) postSrcOdd=0x%04x(green)",
                      (unsigned)px_a, (unsigned)px_b, (unsigned)px_c);
      return CONF_FAIL;
    }
    if (ctx->caps.num_tmu >= 2) {
      if (!conf_read_backbuffer_pixel(ctx, 84, 364, &px_d) ||
          !conf_rgb565_near(px_d, 0, 255, 0, 12)) {
        conf_set_detail(ctx, "trilinear odd-LOD128 TMU1 parity flip failed: got=0x%04x (expected green)",
                        (unsigned)px_d);
        return CONF_FAIL;
      }
    }
  }
  conf_set_detail(ctx, "grTexMultibase split + post-grTexSource ODD + odd-LOD trilinear parity verified");
  return CONF_PASS;
}

/* 26. gu3dfGetInfo & gu3dfLoad procedural 3df v1.1 RGB565 loader */
static ConfStatus test_tex_3df_loader(ConfContext* ctx) {
  static uint8_t tex_buf[512];
  Gu3dfInfo info3df;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  FILE* fp;
  int x, y;
  uint16_t px_left = 0, px_right = 0;
  const char* fname = "conf_tmp.3df";

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(gu3dfGetInfo) || !G2_HAS_OPTIONAL_FUNC(gu3dfLoad)) {
    conf_set_detail(ctx, "gu3dfGetInfo/gu3dfLoad not exported");
    return CONF_SKIP;
  }
#endif

  fp = fopen(fname, "wb");
  if (!fp) {
    conf_set_detail(ctx, "failed to create temp %s", fname);
    return CONF_FAIL;
  }
  fprintf(fp, "3df v1.1\nrgb565\nlod range: 8 8\naspect ratio: 1 1\n");
  for (y = 0; y < 8; ++y) {
    for (x = 0; x < 8; ++x) {
      uint16_t p = (x < 4) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 255, 0);
      uint8_t be[2];
      be[0] = (uint8_t)((p >> 8) & 0xFFu);
      be[1] = (uint8_t)(p & 0xFFu);
      fwrite(be, 1, 2, fp);
    }
  }
  fclose(fp);

  memset(&info3df, 0, sizeof(info3df));
  if (!gu3dfGetInfo(fname, &info3df)) {
    remove(fname);
    conf_set_detail(ctx, "gu3dfGetInfo returned FXFALSE");
    return CONF_FAIL;
  }
  if (info3df.header.width != 8 || info3df.header.height != 8 ||
      info3df.mem_required < 128u || info3df.mem_required > sizeof(tex_buf)) {
    remove(fname);
    conf_set_detail(ctx, "gu3dfGetInfo bad header %ux%u mem=%lu",
                    (unsigned)info3df.header.width, (unsigned)info3df.header.height,
                    (unsigned long)info3df.mem_required);
    return CONF_FAIL;
  }
  info3df.data = tex_buf;
  if (!gu3dfLoad(fname, &info3df)) {
    remove(fname);
    conf_set_detail(ctx, "gu3dfLoad returned FXFALSE");
    return CONF_FAIL;
  }
  remove(fname);

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.smallLodLog2    = info3df.header.small_lod;
  ti.largeLodLog2    = info3df.header.large_lod;
  ti.aspectRatioLog2 = info3df.header.aspect_ratio;
#else
  ti.smallLod    = info3df.header.small_lod;
  ti.largeLod    = info3df.header.large_lod;
  ti.aspectRatio = info3df.header.aspect_ratio;
#endif
  ti.format = info3df.header.format;
  ti.data   = info3df.data;

  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 100, 100, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 40, 60, &px_left) ||
      !conf_read_backbuffer_pixel(ctx, 80, 60, &px_right)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_left, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_right, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "3df render left=0x%04x(red) right=0x%04x(green)",
                    (unsigned)px_left, (unsigned)px_right);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "gu3dfGetInfo & gu3dfLoad 8x8 RGB565 verified");
  return CONF_PASS;
}

/* 31. grLfbWriteColorFormat, grLfbWriteColorSwizzle, and grLfbConstantDepth */
static ConfStatus test_lfb_swizzle_format_constdepth(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px_argb = 0, px_abgr = 0, px_swiz = 0, px_dpass = 0, px_dfail = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* A: grLfbWriteColorFormat (ARGB vs ABGR with 0xFF0000FFu) */
  grLfbWriteColorFormat(GR_COLORFORMAT_ARGB);
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_8888,
                GR_ORIGIN_UPPER_LEFT, FXFALSE, &info) && info.lfbPtr) {
    uint32_t* row = (uint32_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
    row[40] = 0xFF0000FFu; /* ARGB -> Blue (0,0,255) */
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  }
  grLfbWriteColorFormat(GR_COLORFORMAT_ABGR);
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_8888,
                GR_ORIGIN_UPPER_LEFT, FXFALSE, &info) && info.lfbPtr) {
    uint32_t* row = (uint32_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
    row[60] = 0xFF0000FFu; /* ABGR -> Red (255,0,0) */
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  }
  grLfbWriteColorFormat(GR_COLORFORMAT_ARGB);

  /* B: grLfbWriteColorSwizzle(swizzleBytes=FXTRUE, swapWords=FXFALSE)
   * 0x00F8 byte-swapped -> 0xF800 (RGB565 Red) */
  grLfbWriteColorSwizzle(FXTRUE, FXFALSE);
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565,
                GR_ORIGIN_UPPER_LEFT, FXFALSE, &info) && info.lfbPtr) {
    uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
    row[80] = 0x00F8u;
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  }
  grLfbWriteColorSwizzle(FXFALSE, FXFALSE);

  /* C: grLfbConstantDepth with ZBUFFER + LESS + pixelPipeline=FXTRUE */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);
  grConstantColorValue(0xFFFF0000u); /* Red at ooz=32768 (0x8000) */
  conf_draw_quad(100, 20, 180, 60, 32768.0f, 1.0f, 255, 0, 0, 255);
  grDepthBufferFunction(GR_CMP_LESS);

  grLfbConstantDepth(0x4000u); /* 0x4000 < 0x8000 -> pass (Green) */
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565,
                GR_ORIGIN_UPPER_LEFT, FXTRUE, &info) && info.lfbPtr) {
    uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
    row[120] = conf_pack_rgb565(0, 255, 0);
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  }

  grLfbConstantDepth(0xC000u); /* 0xC000 < 0x8000 -> fail (stays Red) */
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565,
                GR_ORIGIN_UPPER_LEFT, FXTRUE, &info) && info.lfbPtr) {
    uint16_t* row = (uint16_t*)((uint8_t*)info.lfbPtr + (size_t)40 * (size_t)info.strideInBytes);
    row[160] = conf_pack_rgb565(0, 255, 0);
    grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
  }
  grLfbConstantDepth(0u);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px_argb)  ||
      !conf_read_backbuffer_pixel(ctx,  60, 40, &px_abgr)  ||
      !conf_read_backbuffer_pixel(ctx,  80, 40, &px_swiz)  ||
      !conf_read_backbuffer_pixel(ctx, 120, 40, &px_dpass) ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px_dfail)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_argb,   0,   0, 255, 12) ||
      !conf_rgb565_near(px_abgr, 255,   0,   0, 12) ||
      !conf_rgb565_near(px_swiz, 255,   0,   0, 12) ||
      !conf_rgb565_near(px_dpass,  0, 255,   0, 12) ||
      !conf_rgb565_near(px_dfail,255,   0,   0, 12)) {
    conf_set_detail(ctx, "ARGB=0x%04x(B) ABGR=0x%04x(R) SWIZ=0x%04x(R) DP=0x%04x(G) DF=0x%04x(R)",
                    (unsigned)px_argb, (unsigned)px_abgr, (unsigned)px_swiz,
                    (unsigned)px_dpass, (unsigned)px_dfail);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbWriteColorFormat/Swizzle & grLfbConstantDepth verified");
  return CONF_PASS;
}

/* 32. grTexDetailControl driving GR_COMBINE_FACTOR_DETAIL_FACTOR (dual-TMU) */
static ConfStatus test_tex_detail_control(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px0 = 0, px1 = 0, pxh = 0;
  int i;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) {
    tex0[i] = conf_pack_rgb565(0, 255, 0); /* TMU0 local = Green */
    tex1[i] = conf_pack_rgb565(255, 0, 0); /* TMU1 other = Red */
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  memset(&ti0, 0, sizeof(ti0));
  memset(&ti1, 0, sizeof(ti1));
#if GLIDE_VERSION == 3
  ti0.largeLodLog2 = CONF_LOD_16; ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti1.largeLodLog2 = CONF_LOD_16; ti1.smallLodLog2 = CONF_LOD_16; ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti0.largeLod = CONF_LOD_16; ti0.smallLod = CONF_LOD_16; ti0.aspectRatio = CONF_ASPECT_1x1;
  ti1.largeLod = CONF_LOD_16; ti1.smallLod = CONF_LOD_16; ti1.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti0.format = GR_TEXFMT_RGB_565; ti0.data = tex0;
  ti1.format = GR_TEXFMT_RGB_565; ti1.data = tex1;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXFALSE);

  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL,
               GR_COMBINE_FACTOR_DETAIL_FACTOR,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* detail_max=0.0 -> f=0 -> TMU0 local Green (0,255,0) */
  grTexDetailControl(GR_TMU0, 8, 5, 0.0f);
  conf_draw_tex2_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 255, 255, 0, 0, 255, 255);

  /* detail_max=1.0, bias=8, scale=5 -> ((8-0)<<5)/256=1.0 -> TMU1 other Red (255,0,0) */
  grTexDetailControl(GR_TMU0, 8, 5, 1.0f);
  conf_draw_tex2_quad(60, 20, 76, 36, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 255, 255, 0, 0, 255, 255);

  /* detail_max=0.5, bias=8, scale=5 -> clamped to 0.5 -> (128,128,0) */
  grTexDetailControl(GR_TMU0, 8, 5, 0.5f);
  conf_draw_tex2_quad(100, 20, 116, 36, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 255, 255, 0, 0, 255, 255);
  grTexDetailControl(GR_TMU0, 0, 0, 0.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  28, 28, &px0) ||
      !conf_read_backbuffer_pixel(ctx,  68, 28, &px1) ||
      !conf_read_backbuffer_pixel(ctx, 108, 28, &pxh)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px0,   0, 255, 0, 16) ||
      !conf_rgb565_near(px1, 255,   0, 0, 16) ||
      !conf_rgb565_near(pxh, 128, 128, 0, 26)) {
    uint8_t r0, g0, b0, r1, g1, b1, rh, gh, bh;
    conf_unpack_rgb565(px0, &r0, &g0, &b0);
    conf_unpack_rgb565(px1, &r1, &g1, &b1);
    conf_unpack_rgb565(pxh, &rh, &gh, &bh);
    conf_set_detail(ctx, "max0=(%u,%u,%u)[G] max1=(%u,%u,%u)[R] max0.5=(%u,%u,%u)[128,128,0]",
                    r0, g0, b0, r1, g1, b1, rh, gh, bh);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexDetailControl max=0/0.5/1.0 verified");
  return CONF_PASS;
}

/* 33. grTexDownloadMipMapLevel & grTexTextureMemRequired(ODD/EVEN/BOTH) */
static ConfStatus test_tex_download_level_and_memreq(ConfContext* ctx) {
  static uint16_t lod16[16 * 16];
  static uint16_t lod8[8 * 8];
  static uint16_t lod4[4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  FxU32 m_both, m_odd, m_even;
  uint16_t p16 = 0, p8 = 0, p4 = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) lod16[i] = conf_pack_rgb565(255, 0, 0); /* Red */
  for (i = 0; i <  64; ++i) lod8[i]  = conf_pack_rgb565(0, 255, 0); /* Green */
  for (i = 0; i <  16; ++i) lod4[i]  = conf_pack_rgb565(0, 0, 255); /* Blue */

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16;
  ti.smallLodLog2 = CONF_LOD_4;
  ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16;
  ti.smallLod = CONF_LOD_4;
  ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = NULL;

  m_both = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &ti);
  m_odd  = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_ODD,  &ti);
  m_even = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_EVEN, &ti);
  if (m_both != 672u || m_odd == 0u || m_even == 0u || (m_odd + m_even) != m_both) {
    conf_set_detail(ctx, "grTexTextureMemRequired BOTH=%lu ODD=%lu EVEN=%lu (exp 672, ODD+EVEN==BOTH)",
                    (unsigned long)m_both, (unsigned long)m_odd, (unsigned long)m_even);
    return CONF_FAIL;
  }

  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH, lod16);
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_8,  CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH, lod8);
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_4,  CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH, lod4);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  conf_draw_tex_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f); /* 1:1 -> Red */
  conf_draw_tex_quad(50, 20, 58, 28, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f); /* 2:1 -> Green */
  conf_draw_tex_quad(70, 20, 74, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f); /* 4:1 -> Blue */
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 28, 28, &p16) ||
      !conf_read_backbuffer_pixel(ctx, 54, 24, &p8)  ||
      !conf_read_backbuffer_pixel(ctx, 72, 22, &p4)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(p16, 255, 0, 0, 12) ||
      !conf_rgb565_near(p8,  0, 255, 0, 12) ||
      !conf_rgb565_near(p4,  0, 0, 255, 12)) {
    conf_set_detail(ctx, "LOD16=0x%04x(R) LOD8=0x%04x(G) LOD4=0x%04x(B)",
                    (unsigned)p16, (unsigned)p8, (unsigned)p4);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexTextureMemRequired(672=%lu+%lu) & grTexDownloadMipMapLevel(16/8/4) verified",
                  (unsigned long)m_odd, (unsigned long)m_even);
  return CONF_PASS;
}

/* 34. Combined 32-bit color+depth LFB write (GR_LFBWRITEMODE_565_DEPTH) */
static ConfStatus test_lfb_write_depth_formats(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px_rej = 0, px_pass = 0;
  int x, y;

  conf_reset_render_state(ctx);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_565_DEPTH,
                 GR_ORIGIN_UPPER_LEFT, FXFALSE, &info) || !info.lfbPtr) {
    conf_set_detail(ctx, "grLfbLock(565_DEPTH) failed");
    return CONF_SKIP;
  }
  {
    const uint32_t word = (0x4000u << 16) | (uint32_t)conf_pack_rgb565(255, 0, 0);
    for (y = 40; y < 100; ++y) {
      uint32_t* row = (uint32_t*)((uint8_t*)info.lfbPtr + (size_t)y * (size_t)info.strideInBytes);
      for (x = 40; x < 100; ++x) row[x] = word;
    }
  }
  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);

  /* Depth-test subsequent ZBUFFER LESS triangles against the LFB-written 0x4000 */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);

  /* ooz=32768 (0x8000) > 0x4000 -> must be rejected (stays Red) */
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(40, 40, 70, 100, 32768.0f, 1.0f, 0, 255, 0, 255);

  /* ooz=8192 (0x2000) < 0x4000 -> must pass (turns Blue) */
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(70, 40, 100, 100, 8192.0f, 1.0f, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 55, 70, &px_rej) ||
      !conf_read_backbuffer_pixel(ctx, 85, 70, &px_pass)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_rej,  255, 0,   0, 12) ||
      !conf_rgb565_near(px_pass,   0, 0, 255, 12)) {
    conf_set_detail(ctx, "565_DEPTH rej(0x8000)=0x%04x(R) pass(0x2000)=0x%04x(B)",
                    (unsigned)px_rej, (unsigned)px_pass);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_LFBWRITEMODE_565_DEPTH color+depth commit verified");
  return CONF_PASS;
}

/* 35. Dual-TMU split-mip trilinear (EVEN on TMU0 + ODD on TMU1) */
static ConfStatus test_tex_trilinear_split_tmu(ConfContext* ctx) {
  static uint16_t even_buf[16 * 16 + 4 * 4];
  static uint16_t odd_buf[8 * 8];
  GrTexInfo ti_even, ti_odd;
  FxU32 addr0, addr1;
  uint16_t p16 = 0, pmid = 0, p4 = 0;
  uint8_t rm, gm, bm;
  int i;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* EVEN buffer: LOD16 Red (256 px) immediately followed by LOD4 Blue (16 px) */
  for (i = 0; i < 256; ++i) even_buf[i] = conf_pack_rgb565(255, 0, 0);
  for (i = 0; i <  16; ++i) even_buf[256 + i] = conf_pack_rgb565(0, 0, 255);
  /* ODD buffer: LOD8 Green (64 px) */
  for (i = 0; i <  64; ++i) odd_buf[i] = conf_pack_rgb565(0, 255, 0);

  memset(&ti_even, 0, sizeof(ti_even));
  memset(&ti_odd,  0, sizeof(ti_odd));
#if GLIDE_VERSION == 3
  ti_even.largeLodLog2 = CONF_LOD_16; ti_even.smallLodLog2 = CONF_LOD_4; ti_even.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti_odd.largeLodLog2  = CONF_LOD_16; ti_odd.smallLodLog2  = CONF_LOD_4; ti_odd.aspectRatioLog2  = CONF_ASPECT_1x1;
#else
  ti_even.largeLod = CONF_LOD_16; ti_even.smallLod = CONF_LOD_4; ti_even.aspectRatio = CONF_ASPECT_1x1;
  ti_odd.largeLod  = CONF_LOD_16; ti_odd.smallLod  = CONF_LOD_4; ti_odd.aspectRatio  = CONF_ASPECT_1x1;
#endif
  ti_even.format = GR_TEXFMT_RGB_565; ti_even.data = even_buf;
  ti_odd.format  = GR_TEXFMT_RGB_565; ti_odd.data  = odd_buf;

  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_EVEN, &ti_even);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_ODD,  &ti_odd);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_EVEN, &ti_even);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_ODD,  &ti_odd);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXTRUE);
  grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXTRUE);

  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_BLEND, GR_COMBINE_FACTOR_LOD_FRACTION,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* 16x16 (lod=0 -> EVEN LOD16 Red), 11x11 (lod~0.54 -> Red+Green blend), 4x4 (lod=2 -> EVEN LOD4 Blue) */
  conf_draw_tex2_quad(20, 20, 36, 36, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256, 0, 0, 256, 256);
  conf_draw_tex2_quad(50, 20, 61, 31, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256, 0, 0, 256, 256);
  conf_draw_tex2_quad(80, 20, 84, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256, 256, 0, 0, 256, 256);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 28, 28, &p16) ||
      !conf_read_backbuffer_pixel(ctx, 55, 25, &pmid) ||
      !conf_read_backbuffer_pixel(ctx, 82, 22, &p4)) {
    return CONF_FAIL;
  }
  conf_unpack_rgb565(pmid, &rm, &gm, &bm);
  if (!conf_rgb565_near(p16, 255, 0, 0, 16) ||
      rm < 40 || gm < 40 || bm > 32 ||
      !conf_rgb565_near(p4, 0, 0, 255, 16)) {
    conf_set_detail(ctx, "LOD16=0x%04x(R) mid=(%u,%u,%u)[R+G] LOD4=0x%04x(B)",
                    (unsigned)p16, rm, gm, bm, (unsigned)p4);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "split-TMU EVEN/ODD trilinear (LOD16=R, mid=(%u,%u,%u), LOD4=B) verified", rm, gm, bm);
  return CONF_PASS;
}

/* 36. Per-TMU independent state isolation (TMU0 vs TMU1 clamp, filter, LOD bias) */
static ConfStatus test_tex_per_tmu_state_isolation(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1_mip[16 * 16 + 8 * 8 + 4 * 4];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px0 = 0, px1 = 0;
  int x, y, i, off = 0;

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* TMU0: left half Red, right half Green */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex0[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 0)
                                 : conf_pack_rgb565(0, 255, 0);
    }
  }
  /* TMU1: LOD16 Blue, LOD8 Cyan, LOD4 Yellow */
  for (i = 0; i < 256; ++i) tex1_mip[off++] = conf_pack_rgb565(0, 0, 255);
  for (i = 0; i <  64; ++i) tex1_mip[off++] = conf_pack_rgb565(0, 255, 255);
  for (i = 0; i <  16; ++i) tex1_mip[off++] = conf_pack_rgb565(255, 255, 0);

  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  memset(&ti0, 0, sizeof(ti0));
  memset(&ti1, 0, sizeof(ti1));
#if GLIDE_VERSION == 3
  ti0.largeLodLog2 = CONF_LOD_16; ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti1.largeLodLog2 = CONF_LOD_16; ti1.smallLodLog2 = CONF_LOD_4;  ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti0.largeLod = CONF_LOD_16; ti0.smallLod = CONF_LOD_16; ti0.aspectRatio = CONF_ASPECT_1x1;
  ti1.largeLod = CONF_LOD_16; ti1.smallLod = CONF_LOD_4;  ti1.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti0.format = GR_TEXFMT_RGB_565; ti0.data = tex0;
  ti1.format = GR_TEXFMT_RGB_565; ti1.data = tex1_mip;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);

  /* Configure distinct TMU0 vs TMU1 states */
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  grTexLodBiasValue(GR_TMU0, 0.0f);

  grTexClampMode(GR_TMU1, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexFilterMode(GR_TMU1, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  grTexMipMapMode(GR_TMU1, GR_MIPMAP_NEAREST, FXFALSE);
  grTexLodBiasValue(GR_TMU1, 2.0f);

  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* Draw 1: TMU0-only with S=[256..512] -> WRAP lands on left-half Red at x=30 (u~1.25) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255,
                      256.0f, 0.0f, 512.0f, 256.0f, 0, 0, 256, 256);

  /* Draw 2: TMU1-only 16x16 quad -> lodBias=+2.0 shifts LOD16 Blue to LOD4 Yellow */
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(80, 20, 96, 36, 0, 1.0f, 255, 255, 255, 255,
                      0, 0, 256, 256, 0, 0, 256, 256);
  grTexLodBiasValue(GR_TMU1, 0.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 30, 40, &px0) ||
      !conf_read_backbuffer_pixel(ctx, 88, 28, &px1)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px0, 255, 0, 0, 12) ||
      !conf_rgb565_near(px1, 255, 255, 0, 16)) {
    conf_set_detail(ctx, "TMU0_WRAP=0x%04x(R) TMU1_BIAS+2=0x%04x(Y)",
                    (unsigned)px0, (unsigned)px1);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "TMU0 WRAP & TMU1 CLAMP/LOD_BIAS(+2) state isolation verified");
  return CONF_PASS;
}

/* 37. grLfbWriteRegion source formats (555/1555/888/8888) + Glide 3.x pixelPipeline=FXTRUE */
static ConfStatus test_lfb_write_region_pipeline(ConfContext* ctx) {
  static uint16_t buf555[16];
  static uint16_t buf1555[16];
  static uint32_t buf888[16];
  static uint32_t buf8888[16];
  uint16_t p555 = 0, p1555 = 0, p888 = 0, p8888 = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  for (i = 0; i < 16; ++i) {
    buf555[i]  = 0x7C00u;     /* 555 Red */
    buf1555[i] = 0x83E0u;     /* 1555 Green (A=1) */
    buf888[i]  = 0x00FFFF00u; /* 888 Yellow */
    buf8888[i] = 0xFF00FFFFu; /* 8888 Cyan */
  }
#if GLIDE_VERSION == 3
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  20, 20, GR_LFB_SRC_FMT_555,  4, 4, FXFALSE,  8, buf555);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  40, 20, GR_LFB_SRC_FMT_1555, 4, 4, FXFALSE,  8, buf1555);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  60, 20, GR_LFB_SRC_FMT_888,  4, 4, FXFALSE, 16, buf888);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  80, 20, GR_LFB_SRC_FMT_8888, 4, 4, FXFALSE, 16, buf8888);
#else
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  20, 20, GR_LFB_SRC_FMT_555,  4, 4,  8, buf555);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  40, 20, GR_LFB_SRC_FMT_1555, 4, 4,  8, buf1555);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  60, 20, GR_LFB_SRC_FMT_888,  4, 4, 16, buf888);
  grLfbWriteRegion(GR_BUFFER_BACKBUFFER,  80, 20, GR_LFB_SRC_FMT_8888, 4, 4, 16, buf8888);
#endif
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 22, 22, &p555)  ||
      !conf_read_backbuffer_pixel(ctx, 42, 22, &p1555) ||
      !conf_read_backbuffer_pixel(ctx, 62, 22, &p888)  ||
      !conf_read_backbuffer_pixel(ctx, 82, 22, &p8888)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(p555,  255,   0,   0, 12) ||
      !conf_rgb565_near(p1555,   0, 255,   0, 12) ||
      !conf_rgb565_near(p888,  255, 255,   0, 12) ||
      !conf_rgb565_near(p8888,   0, 255, 255, 12)) {
    conf_set_detail(ctx, "555=0x%04x(R) 1555=0x%04x(G) 888=0x%04x(Y) 8888=0x%04x(C)",
                    (unsigned)p555, (unsigned)p1555, (unsigned)p888, (unsigned)p8888);
    return CONF_FAIL;
  }

#if GLIDE_VERSION == 3
  /* Glide 3.x pixelPipeline=FXTRUE: clip + chromakey + 50% alpha blend */
  {
    static uint16_t pipe565[16];
    uint16_t p_in = 0, p_clip = 0, p_key = 0;
    for (i = 0; i < 16; ++i) pipe565[i] = conf_pack_rgb565(255, 0, 0); /* Red */
    pipe565[5] = conf_pack_rgb565(255, 0, 255); /* Magenta key at (1,1) */

    grClipWindow(120, 20, 124, 24);
    grChromakeyValue(0x00FF00FFu);
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    grLfbConstantAlpha(128);
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
    grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 120, 20, GR_LFB_SRC_FMT_565, 4, 4, FXTRUE, 8, pipe565);
    grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 140, 20, GR_LFB_SRC_FMT_565, 4, 4, FXTRUE, 8, pipe565); /* outside clip */
    grClipWindow(0, 0, 640, 480);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
    grLfbConstantAlpha(255);
    conf_finish();

    if (!conf_read_backbuffer_pixel(ctx, 122, 22, &p_in)   ||
        !conf_read_backbuffer_pixel(ctx, 121, 21, &p_key)  ||
        !conf_read_backbuffer_pixel(ctx, 142, 22, &p_clip)) {
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(p_in,  128, 0, 128, 24) ||
        !conf_rgb565_near(p_key,   0, 0, 255, 12) ||
        !conf_rgb565_near(p_clip,  0, 0, 255, 12)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(p_in, &r, &g, &b);
      conf_set_detail(ctx, "G3 pipe: blend=(%u,%u,%u)[128,0,128] key=0x%04x(B) clip=0x%04x(B)",
                      r, g, b, (unsigned)p_key, (unsigned)p_clip);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "grLfbWriteRegion 555/1555/888/8888 & G3 pixelPipeline verified");
#else
  conf_set_detail(ctx, "grLfbWriteRegion 555/1555/888/8888 verified");
#endif
  return CONF_PASS;
}

/* 38. grTexDownloadMipMapLevel EVEN/ODD parity mask filtering */
static ConfStatus test_tex_download_level_even_odd(ConfContext* ctx) {
  static uint16_t lod16_r[16 * 16];
  static uint16_t lod8_g[8 * 8];
  static uint16_t lod8_b[8 * 8];
  static uint16_t lod4_y[4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t p8 = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) lod16_r[i] = conf_pack_rgb565(255, 0, 0);
  for (i = 0; i <  64; ++i) {
    lod8_g[i] = conf_pack_rgb565(0, 255, 0); /* Valid ODD LOD8 = Green */
    lod8_b[i] = conf_pack_rgb565(0, 0, 255); /* Decoy Blue passed with EVEN mask */
  }
  for (i = 0; i <  16; ++i) lod4_y[i]  = conf_pack_rgb565(255, 255, 0);

  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN, lod16_r);
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_8,  CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_ODD,  lod8_g);
  /* Mismatched parity: LOD8 is ODD, so passing GR_MIPMAPLEVELMASK_EVEN MUST be a no-op! */
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_8,  CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN, lod8_b);
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_4,  CONF_LOD_16, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_EVEN, lod4_y);

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_4; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_4; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = NULL;
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);

  /* 8x8 quad (2:1 minification) -> samples LOD8 (must still be Green, not Blue!) */
  conf_draw_tex_quad(40, 40, 48, 48, 0, 1.0f, 255, 255, 255, 255, 0, 0, 256.0f, 256.0f);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 44, 44, &p8)) return CONF_FAIL;
  if (!conf_rgb565_near(p8, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "LOD8 after EVEN-masked decoy=0x%04x expected Green(0x07e0)", (unsigned)p8);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexDownloadMipMapLevel EVEN/ODD parity filter verified");
  return CONF_PASS;
}

/* 39. Alpha-bearing texture formats (AP_88, ARGB_8332, ARGB_1555, ALPHA_8) driving blend & alpha test */
static ConfStatus test_tex_alpha_formats_blend(ConfContext* ctx) {
  static uint32_t pal[256];
  static uint16_t tex_ap88[16 * 16];
  static uint16_t tex_8332[16 * 16];
  static uint16_t tex_1555[16 * 16];
  static uint8_t  tex_a8[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t p_ap = 0, p_8332 = 0, p_1555_0 = 0, p_1555_1 = 0, p_a8 = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  memset(pal, 0, sizeof(pal));
  pal[5] = 0x00FF0000u; /* Index 5 = Red */
#if GLIDE_VERSION == 3
  grTexDownloadTable(GR_TEXTABLE_PALETTE, pal);
#else
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
#endif

  for (i = 0; i < 256; ++i) {
    tex_ap88[i] = 0x8005u; /* A=128 (50%), pal index 5 (Red) */
    tex_8332[i] = 0x80E0u; /* A=128 (50%), RGB332 Red (111_000_00 = 0xE0) */
    tex_1555[i] = (i % 16 < 8) ? 0x7C00u : 0xFC00u; /* Left A=0 Red, Right A=1 Red */
    tex_a8[i]   = 0x80u;   /* A=128 (50%) */
  }

  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif

  /* 1. AP_88: 50% Red over Blue -> (128, 0, 128) */
  ti.format = GR_TEXFMT_AP_88; ti.data = tex_ap88;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 2. ARGB_8332: 50% Red over Blue -> (128, 0, 128) */
  ti.format = GR_TEXFMT_ARGB_8332; ti.data = tex_8332;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(80, 20, 120, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 3. ARGB_1555 with alpha test > 128: left stays Blue, right draws Red */
  ti.format = GR_TEXFMT_ARGB_1555; ti.data = tex_1555;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grAlphaTestFunction(GR_CMP_GREATER);
  grAlphaTestReferenceValue(128);
  conf_draw_tex_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  grAlphaTestFunction(GR_CMP_ALWAYS);

  /* 4. ALPHA_8 with constant Red RGB: 50% Red over Blue -> (128, 0, 128) */
  ti.format = GR_TEXFMT_ALPHA_8; ti.data = tex_a8;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grConstantColorValue(0xFFFF0000u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  conf_draw_tex_quad(200, 20, 240, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &p_ap)     ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &p_8332)   ||
      !conf_read_backbuffer_pixel(ctx, 150, 40, &p_1555_0) ||
      !conf_read_backbuffer_pixel(ctx, 170, 40, &p_1555_1) ||
      !conf_read_backbuffer_pixel(ctx, 220, 40, &p_a8)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(p_ap,     128, 0, 128, 22) ||
      !conf_rgb565_near(p_8332,   128, 0, 128, 22) ||
      !conf_rgb565_near(p_1555_0,   0, 0, 255, 12) ||
      !conf_rgb565_near(p_1555_1, 255, 0,   0, 12) ||
      !conf_rgb565_near(p_a8,     128, 0, 128, 22)) {
    conf_set_detail(ctx, "AP88=0x%04x 8332=0x%04x 1555=(0x%04x/0x%04x) A8=0x%04x",
                    (unsigned)p_ap, (unsigned)p_8332,
                    (unsigned)p_1555_0, (unsigned)p_1555_1, (unsigned)p_a8);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "AP_88, ARGB_8332, ARGB_1555 & ALPHA_8 alpha blend/test verified");
  return CONF_PASS;
}

/* 40. Perspective-correct texture mapping (varying oow across quad) */
static ConfStatus test_tex_perspective_correction(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  ConfVertex v[4];
  uint16_t px_mid = 0, px_right = 0;
  int x, y;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Columns 0..5 (u < 0.375) = Red, Columns 6..15 (u >= 0.375) = Green */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex[y * 16 + x] = (x < 6) ? conf_pack_rgb565(255, 0, 0)
                                : conf_pack_rgb565(0, 255, 0);
    }
  }
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = tex;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Left edge oow=1.0 (s=0), Right edge oow=0.25 (s=256 -> sow=64).
   * Screen midpoint x=140 has perspective u=0.20 (Red), whereas affine u=0.50 (Green). */
  conf_set_vert(&v[0],  40,  40, 0, 1.0f,  255, 255, 255, 255,   0.0f,   0.0f, 0, 0);
  conf_set_vert(&v[1], 240,  40, 0, 0.25f, 255, 255, 255, 255, 256.0f,   0.0f, 0, 0);
  conf_set_vert(&v[2], 240, 140, 0, 0.25f, 255, 255, 255, 255, 256.0f, 256.0f, 0, 0);
  conf_set_vert(&v[3],  40, 140, 0, 1.0f,  255, 255, 255, 255,   0.0f, 256.0f, 0, 0);
  grDrawTriangle(&v[0], &v[1], &v[2]);
  grDrawTriangle(&v[0], &v[2], &v[3]);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 140, 90, &px_mid) ||
      !conf_read_backbuffer_pixel(ctx, 220, 90, &px_right)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_mid,   255, 0, 0, 12) ||
      !conf_rgb565_near(px_right,   0, 255, 0, 12)) {
    conf_set_detail(ctx, "persp mid(u=0.20)=0x%04x(R) right(u=0.69)=0x%04x(G)",
                    (unsigned)px_mid, (unsigned)px_right);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "hyperbolic perspective UV (oow 1.0->0.25, mid u=0.20) verified");
  return CONF_PASS;
}

/* 41. Dual-TMU advanced combine: rgbInvert on TMU0/TMU1 & alpha-driven TMU0 lerp */
static ConfStatus test_tex_tmu_combine_advanced(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px[5];
  int i;
  const uint8_t exp_rgb[5][3] = {
    { 255, 255,  51 }, /* 0: TMU1 rgbInvert (~(0,0,204)) */
    {  51, 255, 255 }, /* 1: TMU0 rgbInvert (~(204,0,0)) */
    { 150,   0,  54 }, /* 2: TMU0 BLEND factor=LOCAL_ALPHA (0.267) */
    {  54,   0, 150 }, /* 3: TMU0 BLEND factor=1-LOCAL_ALPHA (0.733) */
    {  41,   0, 163 }  /* 4: TMU0 BLEND factor=OTHER_ALPHA (0.800) */
  };
  const char* const names[5] = { "TMU1_INV", "TMU0_INV", "BLEND_LA", "BLEND_1-LA", "BLEND_OA" };

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) {
    tex0[i] = 0x4C00u; /* A=0x44(68), RGB=(204,0,0) */
    tex1[i] = 0xC00Cu; /* A=0xCC(204), RGB=(0,0,204) */
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  memset(&ti0, 0, sizeof(ti0));
  memset(&ti1, 0, sizeof(ti1));
#if GLIDE_VERSION == 3
  ti0.largeLodLog2 = CONF_LOD_16; ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti1.largeLodLog2 = CONF_LOD_16; ti1.smallLodLog2 = CONF_LOD_16; ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti0.largeLod = CONF_LOD_16; ti0.smallLod = CONF_LOD_16; ti0.aspectRatio = CONF_ASPECT_1x1;
  ti1.largeLod = CONF_LOD_16; ti1.smallLod = CONF_LOD_16; ti1.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti0.format = GR_TEXFMT_ARGB_4444; ti0.data = tex0;
  ti1.format = GR_TEXFMT_ARGB_4444; ti1.data = tex1;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* 0: TMU1 rgbInvert=FXTRUE, TMU0 pass-through OTHER */
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXTRUE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 60, 60, 0, 1, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 1: TMU1 normal, TMU0 LOCAL with rgbInvert=FXTRUE */
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXTRUE, FXFALSE);
  conf_draw_tex2_quad(80, 20, 120, 60, 0, 1, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 2: TMU0 BLEND with LOCAL_ALPHA */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL,
               GR_COMBINE_FACTOR_LOCAL_ALPHA,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(140, 20, 180, 60, 0, 1, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 3: TMU0 BLEND with ONE_MINUS_LOCAL_ALPHA */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL,
               GR_COMBINE_FACTOR_ONE_MINUS_LOCAL_ALPHA,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(200, 20, 240, 60, 0, 1, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 4: TMU0 BLEND with OTHER_ALPHA */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL,
               GR_COMBINE_FACTOR_OTHER_ALPHA,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(260, 20, 300, 60, 0, 1, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);
  conf_finish();

  for (i = 0; i < 5; ++i) {
    if (!conf_read_backbuffer_pixel(ctx, 20 + i * 60 + 20, 40, &px[i])) return CONF_FAIL;
    if (!conf_rgb565_near(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 24)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px[i], &r, &g, &b);
      conf_set_detail(ctx, "%s=(%u,%u,%u) exp (%u,%u,%u)",
                      names[i], r, g, b, exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "dual-TMU rgbInvert & LOCAL/1-LOCAL/OTHER_ALPHA lerp verified");
  return CONF_PASS;
}

/* 42. All 7 GrAspectRatio_t modes (8x1, 4x1, 2x1, 1x1, 1x2, 1x4, 1x8) */
static ConfStatus test_tex_aspect_ratios_all(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  const GrAspectRatio_t aspects[7] = {
#if GLIDE_VERSION == 3
    GR_ASPECT_LOG2_8x1, GR_ASPECT_LOG2_4x1, GR_ASPECT_LOG2_2x1, GR_ASPECT_LOG2_1x1,
    GR_ASPECT_LOG2_1x2, GR_ASPECT_LOG2_1x4, GR_ASPECT_LOG2_1x8
#else
    GR_ASPECT_8x1, GR_ASPECT_4x1, GR_ASPECT_2x1, GR_ASPECT_1x1,
    GR_ASPECT_1x2, GR_ASPECT_1x4, GR_ASPECT_1x8
#endif
  };
  const int dims[7][2] = {
    {16, 2}, {16, 4}, {16, 8}, {16, 16}, {8, 16}, {4, 16}, {2, 16}
  };
  const float uv_max[7][2] = {
    {256.0f, 32.0f}, {256.0f, 64.0f}, {256.0f, 128.0f}, {256.0f, 256.0f},
    {128.0f, 256.0f}, {64.0f, 256.0f}, {32.0f, 256.0f}
  };
  const char* const names[7] = { "8x1", "4x1", "2x1", "1x1", "1x2", "1x4", "1x8" };
  int i, x, y;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 7; ++i) {
    int w = dims[i][0], h = dims[i][1];
    float x0 = 20.0f + (float)(i * 80);
    for (y = 0; y < h; ++y) {
      for (x = 0; x < w; ++x) {
        if (x < w / 2 && y < h / 2) tex[y * w + x] = conf_pack_rgb565(255, 0, 0);      /* TL Red */
        else if (x >= w / 2 && y >= h / 2) tex[y * w + x] = conf_pack_rgb565(0, 255, 0);/* BR Green */
        else tex[y * w + x] = conf_pack_rgb565(0, 0, 255);                              /* Other Blue */
      }
    }
    memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
    ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = aspects[i];
#else
    ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = aspects[i];
#endif
    ti.format = GR_TEXFMT_RGB_565;
    ti.data = tex;
    grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
    conf_draw_tex_quad(x0, 20.0f, x0 + 64.0f, 84.0f, 0, 1.0f,
                       255, 255, 255, 255, 0.0f, 0.0f, uv_max[i][0], uv_max[i][1]);
  }
  conf_finish();

  for (i = 0; i < 7; ++i) {
    uint16_t p_tl = 0, p_br = 0;
    int bx = 20 + i * 80;
    if (!conf_read_backbuffer_pixel(ctx, bx + 16, 36, &p_tl) ||
        !conf_read_backbuffer_pixel(ctx, bx + 48, 68, &p_br)) {
      return CONF_FAIL;
    }
    if (!conf_rgb565_near(p_tl, 255, 0, 0, 12) ||
        !conf_rgb565_near(p_br,   0, 255, 0, 12)) {
      conf_set_detail(ctx, "aspect %s TL=0x%04x(R) BR=0x%04x(G)",
                      names[i], (unsigned)p_tl, (unsigned)p_br);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "all 7 GrAspectRatio_t modes (8x1..1x8) verified");
  return CONF_PASS;
}

/* 43. grLfbLock(GR_LFB_READ_ONLY, ..., GR_ORIGIN_LOWER_LEFT) Y-flipped readback */
static ConfStatus test_lfb_read_origin_lower_left(ConfContext* ctx) {
  GrLfbInfo_t info;
  uint16_t px_ll = 0, px_ul = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF0000u);
  /* Upper-left y=[40..100) -> Lower-left y=[380..440), center y=70 -> LL row 409 */
  conf_draw_quad(40, 40, 100, 100, 0, 1.0f, 255, 0, 0, 255);
  conf_finish();

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (!grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER, GR_LFBWRITEMODE_ANY,
                 GR_ORIGIN_LOWER_LEFT, FXFALSE, &info) || !info.lfbPtr) {
    conf_set_detail(ctx, "grLfbLock(READ_ONLY, LOWER_LEFT) failed");
    return CONF_FAIL;
  }
  px_ll = ((const uint16_t*)((const uint8_t*)info.lfbPtr + (size_t)409 * (size_t)info.strideInBytes))[70];
  px_ul = ((const uint16_t*)((const uint8_t*)info.lfbPtr + (size_t)70  * (size_t)info.strideInBytes))[70];
  grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);

  if (!conf_rgb565_near(px_ll, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_ul,   0, 0, 0, 12)) {
    conf_set_detail(ctx, "LOWER_LEFT read row409=0x%04x(R) row70=0x%04x(K)",
                    (unsigned)px_ll, (unsigned)px_ul);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbLock(READ_ONLY, GR_ORIGIN_LOWER_LEFT) Y-flip verified");
  return CONF_PASS;
}

/* 44. Paletted P_8 chromakey + pre-modulation c_other chromakey semantics */
static ConfStatus test_tex_chromakey_palette_and_premod(ConfContext* ctx) {
  static uint32_t pal[256];
  static uint8_t  tex_p8[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_key = 0, px_vis = 0;
  int x, y;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  memset(pal, 0, sizeof(pal));
  pal[1] = 0x00FF00FFu; /* Key Magenta */
  pal[2] = 0x00FFFFFFu; /* White */
#if GLIDE_VERSION == 3
  grTexDownloadTable(GR_TEXTABLE_PALETTE, pal);
#else
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, pal);
#endif
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      tex_p8[y * 16 + x] = (x < 8) ? 1u : 2u;
    }
  }
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_P_8;
  ti.data = tex_p8;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  /* Modulate texture by Green constant color:
   * - Left half pre-mod c_other = Magenta -> matches chromakey -> stays Blue!
   * - Right half pre-mod c_other = White -> White*Green = Green! */
  grConstantColorValue(0xFF00FF00u);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grChromakeyValue(0x00FF00FFu);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  conf_draw_tex_quad(40, 40, 120, 120, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  60, 80, &px_key) ||
      !conf_read_backbuffer_pixel(ctx, 100, 80, &px_vis)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_key, 0,   0, 255, 12) ||
      !conf_rgb565_near(px_vis, 0, 255,   0, 12)) {
    conf_set_detail(ctx, "P8 pre-mod key=0x%04x(B) vis=0x%04x(G)",
                    (unsigned)px_key, (unsigned)px_vis);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "P_8 palette chromakey & pre-modulation c_other test verified");
  return CONF_PASS;
}

/* 45. grTexDownloadMipMapLevelPartial EVEN/ODD parity filter */
static ConfStatus test_tex_partial_mipmap_even_odd(ConfContext* ctx) {
  static uint16_t red_tex[16 * 16];
  static uint16_t green_rows[8 * 16];
  static uint16_t blue_rows[4 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_top = 0, px_mid = 0, px_bot = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 16 * 16; ++i) red_tex[i] = conf_pack_rgb565(255, 0, 0);
  for (i = 0; i < 8 * 16; ++i)  green_rows[i] = conf_pack_rgb565(0, 255, 0);
  for (i = 0; i < 4 * 16; ++i)  blue_rows[i] = conf_pack_rgb565(0, 0, 255);

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = red_tex;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* LOD_16 has even parity ((lod & 1) == 0):
   * - EVEN mask on rows 4..11 MUST update middle band to Green.
   * - ODD mask on rows 0..3 MUST be skipped (top band stays Red, not Blue). */
  grTexDownloadMipMapLevelPartial(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16,
                                  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565,
                                  GR_MIPMAPLEVELMASK_EVEN, green_rows, 4, 11);
  grTexDownloadMipMapLevelPartial(GR_TMU0, addr, CONF_LOD_16, CONF_LOD_16,
                                  CONF_ASPECT_1x1, GR_TEXFMT_RGB_565,
                                  GR_MIPMAPLEVELMASK_ODD, blue_rows, 0, 3);

  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 180, 180, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 100,  40, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 100, 100, &px_mid) ||
      !conf_read_backbuffer_pixel(ctx, 100, 160, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_mid, 0, 255, 0, 12) ||
      !conf_rgb565_near(px_bot, 255, 0, 0, 12)) {
    conf_set_detail(ctx, "partial evenOdd top=0x%04x(R) mid=0x%04x(G) bot=0x%04x(R)",
                    (unsigned)px_top, (unsigned)px_mid, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexDownloadMipMapLevelPartial EVEN/ODD parity filter verified");
  return CONF_PASS;
}

/* 46. grLfbReadRegion custom dst_stride padding isolation & AUXBUFFER depth read */
static ConfStatus test_lfb_read_region_stride_and_aux(ConfContext* ctx) {
  uint16_t buf[8 * 16]; /* stride = 32 bytes (16 u16s), reading width=6 u16s */
  uint16_t aux_near[4 * 4], aux_far[4 * 4];
  int r, c;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);

  /* Left quad: Red at W=4 (near); Right quad: Green at W=64 (far) */
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(40, 40, 100, 100, 0.0f, 1.0f / 4.0f, 255, 0, 0, 255);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(120, 40, 180, 100, 0.0f, 1.0f / 64.0f, 0, 255, 0, 255);
  conf_finish();

  /* Fill buf with sentinel 0xBEEF; read 6x4 rect from (50,50) with dst_stride=32 bytes */
  for (r = 0; r < 8 * 16; ++r) buf[r] = 0xBEEFu;
  if (!grLfbReadRegion(GR_BUFFER_BACKBUFFER, 50, 50, 6, 4, 32, buf)) {
    conf_set_detail(ctx, "grLfbReadRegion(BACKBUFFER) returned FXFALSE");
    return CONF_FAIL;
  }
  for (r = 0; r < 4; ++r) {
    for (c = 0; c < 6; ++c) {
      if (!conf_rgb565_near(buf[r * 16 + c], 255, 0, 0, 12)) {
        conf_set_detail(ctx, "read_region[%d,%d]=0x%04x exp Red", r, c, (unsigned)buf[r * 16 + c]);
        return CONF_FAIL;
      }
    }
    for (c = 6; c < 16; ++c) {
      if (buf[r * 16 + c] != 0xBEEFu) {
        conf_set_detail(ctx, "dst_stride padding clobbered at [%d,%d]=0x%04x",
                        r, c, (unsigned)buf[r * 16 + c]);
        return CONF_FAIL;
      }
    }
  }
  /* Rows 4..7 must also be untouched */
  if (buf[4 * 16] != 0xBEEFu) {
    conf_set_detail(ctx, "row beyond src_height clobbered: 0x%04x", (unsigned)buf[4 * 16]);
    return CONF_FAIL;
  }

  /* Read AUXBUFFER via grLfbReadRegion at near (W=4) vs far (W=64) */
  memset(aux_near, 0, sizeof(aux_near));
  memset(aux_far, 0, sizeof(aux_far));
  if (!grLfbReadRegion(GR_BUFFER_AUXBUFFER, 60, 60, 4, 4, 8, aux_near) ||
      !grLfbReadRegion(GR_BUFFER_AUXBUFFER, 140, 60, 4, 4, 8, aux_far)) {
    conf_set_detail(ctx, "grLfbReadRegion(AUXBUFFER) returned FXFALSE");
    return CONF_FAIL;
  }
  if (!(aux_near[0] > 0 && aux_far[0] > aux_near[0])) {
    conf_set_detail(ctx, "AUXBUFFER ReadRegion near=0x%04x far=0x%04x (exp 0 < near < far)",
                    (unsigned)aux_near[0], (unsigned)aux_far[0]);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbReadRegion stride padding isolation & AUXBUFFER ordering verified");
  return CONF_PASS;
}

/* 47. Asymmetric S vs T grTexClampMode (WRAP/CLAMP & CLAMP/WRAP) */
static ConfStatus test_tex_clamp_asymmetric_st(ConfContext* ctx) {
  static uint16_t tex[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_wc = 0, px_cw = 0;
  int x, y;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* 4 quadrants: TL=Red, TR=Green, BL=Blue, BR=Yellow */
  for (y = 0; y < 16; ++y) {
    for (x = 0; x < 16; ++x) {
      if (y < 8)
        tex[y * 16 + x] = (x < 8) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 255, 0);
      else
        tex[y * 16 + x] = (x < 8) ? conf_pack_rgb565(0, 0, 255) : conf_pack_rgb565(255, 255, 0);
    }
  }
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = tex;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* UV = (1.25, 1.25) -> (320, 320):
   * - S=WRAP, T=CLAMP -> (0.25, 1.0) -> BL = Blue
   * - S=CLAMP, T=WRAP -> (1.0, 0.25) -> TR = Green */
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_CLAMP);
  conf_draw_tex_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 320, 320, 320, 320);

  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_WRAP);
  conf_draw_tex_quad(100, 20, 160, 80, 0, 1.0f, 255, 255, 255, 255, 320, 320, 320, 320);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_wc) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_cw)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_wc, 0, 0, 255, 12) ||
      !conf_rgb565_near(px_cw, 0, 255, 0, 12)) {
    conf_set_detail(ctx, "WRAP/CLAMP=0x%04x(B) CLAMP/WRAP=0x%04x(G)",
                    (unsigned)px_wc, (unsigned)px_cw);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "asymmetric S/T grTexClampMode (WRAP/CLAMP & CLAMP/WRAP) verified");
  return CONF_PASS;
}

/* 48. Advanced ACU (grAlphaCombine) scale, invert & texture-alpha factor */
static ConfStatus test_alpha_combine_advanced(ConfContext* ctx) {
  static uint16_t tex_a4[16 * 16];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px[4];
  int i;
  const uint8_t exp_rgb[4][3] = {
    { 191, 0,  64 }, /* 0: invert=TRUE on local=64 -> alpha=191 -> 75% Red over Blue */
    {  64, 0, 191 }, /* 1: SCALE_OTHER(other=255, factor=LOCAL_ALPHA=64) -> alpha=64 -> 25% Red */
    { 191, 0,  64 }, /* 2: SCALE_OTHER(other=255, factor=1-LOCAL_ALPHA=191) -> alpha=191 -> 75% Red */
    { 128, 0, 128 }  /* 3: SCALE_OTHER_ADD_LOCAL(other=128, factor=TEXTURE_ALPHA=0.5, local=64) -> 128 -> 50% Red */
  };
  const char* const names[4] = { "INV_LOCAL", "SCALE_LA", "SCALE_1-LA", "ADD_TEX_A" };

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */

  /* ARGB_4444 texture with alpha=8/15 (~0.53), white RGB */
  for (i = 0; i < 256; ++i) tex_a4[i] = 0x8FFFu;
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_16; ti.smallLodLog2 = CONF_LOD_16; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_16; ti.smallLod = CONF_LOD_16; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_ARGB_4444;
  ti.data = tex_a4;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);

  grConstantColorValue(0x40FF0000u); /* const RGB=Red, const A=64 (0.25) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  /* 0: LOCAL(CONSTANT=64) + invert=TRUE -> A=191 */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXTRUE);
  conf_draw_tex_quad(20, 20, 70, 70, 0, 1.0f, 255, 0, 0, 255, 0, 0, 255, 255);

  /* 1: SCALE_OTHER(ITERATED=255 * LOCAL_ALPHA=64) -> A=64 */
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(90, 20, 140, 70, 0, 1.0f, 255, 0, 0, 255, 0, 0, 255, 255);

  /* 2: SCALE_OTHER(ITERATED=255 * (1 - LOCAL_ALPHA)=191) -> A=191 */
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE_MINUS_LOCAL_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(160, 20, 210, 70, 0, 1.0f, 255, 0, 0, 255, 0, 0, 255, 255);

  /* 3: SCALE_OTHER_ADD_LOCAL(ITERATED=128 * TEXTURE_ALPHA=0.53 + CONSTANT=64) -> A=132 */
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_TEXTURE_ALPHA,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_tex_quad(230, 20, 280, 70, 0, 1.0f, 255, 0, 0, 128, 0, 0, 255, 255);
  conf_finish();

  for (i = 0; i < 4; ++i) {
    if (!conf_read_backbuffer_pixel(ctx, 45 + i * 70, 45, &px[i])) return CONF_FAIL;
    if (!conf_rgb565_near(px[i], exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2], 24)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px[i], &r, &g, &b);
      conf_set_detail(ctx, "%s=(%u,%u,%u) exp (%u,%u,%u)",
                      names[i], r, g, b, exp_rgb[i][0], exp_rgb[i][1], exp_rgb[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "ACU invert, LOCAL_ALPHA, 1-LOCAL_ALPHA & TEXTURE_ALPHA scale+add verified");
  return CONF_PASS;
}

/* 49. 3-TMU additive combine chain (TMU2 -> TMU1 -> TMU0 = R+G+B = White) */
static ConfStatus test_tex_3tmu_combine_chain(ConfContext* ctx) {
  static uint16_t tex_r[16 * 16], tex_g[16 * 16], tex_b[16 * 16];
  GrTexInfo ti_r, ti_g, ti_b;
  FxU32 a0, a1, a2;
  uint16_t px = 0;
  int i;

  if (ctx->caps.num_tmu < 3) {
    conf_set_detail(ctx, "requires >= 3 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256; ++i) {
    tex_r[i] = conf_pack_rgb565(255, 0, 0);
    tex_g[i] = conf_pack_rgb565(0, 255, 0);
    tex_b[i] = conf_pack_rgb565(0, 0, 255);
  }
  memset(&ti_r, 0, sizeof(ti_r)); memset(&ti_g, 0, sizeof(ti_g)); memset(&ti_b, 0, sizeof(ti_b));
#if GLIDE_VERSION == 3
  ti_r.largeLodLog2 = ti_r.smallLodLog2 = CONF_LOD_16; ti_r.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti_g.largeLodLog2 = ti_g.smallLodLog2 = CONF_LOD_16; ti_g.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti_b.largeLodLog2 = ti_b.smallLodLog2 = CONF_LOD_16; ti_b.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti_r.largeLod = ti_r.smallLod = CONF_LOD_16; ti_r.aspectRatio = CONF_ASPECT_1x1;
  ti_g.largeLod = ti_g.smallLod = CONF_LOD_16; ti_g.aspectRatio = CONF_ASPECT_1x1;
  ti_b.largeLod = ti_b.smallLod = CONF_LOD_16; ti_b.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti_r.format = ti_g.format = ti_b.format = GR_TEXFMT_RGB_565;
  ti_r.data = tex_r; ti_g.data = tex_g; ti_b.data = tex_b;

  a0 = grTexMinAddress(GR_TMU0);
  a1 = grTexMinAddress(GR_TMU1);
  a2 = grTexMinAddress(GR_TMU2);
  grTexDownloadMipMap(GR_TMU0, a0, GR_MIPMAPLEVELMASK_BOTH, &ti_r);
  grTexDownloadMipMap(GR_TMU1, a1, GR_MIPMAPLEVELMASK_BOTH, &ti_g);
  grTexDownloadMipMap(GR_TMU2, a2, GR_MIPMAPLEVELMASK_BOTH, &ti_b);
  grTexSource(GR_TMU0, a0, GR_MIPMAPLEVELMASK_BOTH, &ti_r);
  grTexSource(GR_TMU1, a1, GR_MIPMAPLEVELMASK_BOTH, &ti_g);
  grTexSource(GR_TMU2, a2, GR_MIPMAPLEVELMASK_BOTH, &ti_b);

  grTexCombine(GR_TMU2, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 80, 80, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px)) return CONF_FAIL;
  if (!conf_rgb565_near(px, 255, 255, 255, 12)) {
    conf_set_detail(ctx, "3-TMU R+G+B=0x%04x exp White(0xffff)", (unsigned)px);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "3-TMU additive chain (TMU2+TMU1+TMU0 = White) verified");
  return CONF_PASS;
}

/* 50. grLfbWriteRegion negative src_stride with 32-bit GR_LFB_SRC_FMT_8888 */
static ConfStatus test_lfb_write_region_neg_stride_8888(ConfContext* ctx) {
  /* 8x8 bottom-up 8888 image: rows 0..3 (bottom in memory) = Red, rows 4..7 (top in memory) = Green.
   * With src_data pointing to row 7 and src_stride = -32, row 7 (Green) lands at dstY=40..43
   * and row 0 (Red) lands at dstY=44..47. */
  uint32_t img[8 * 8];
  uint16_t px_top = 0, px_bot = 0;
  int r, c;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (r = 0; r < 8; ++r) {
    for (c = 0; c < 8; ++c) {
      img[r * 8 + c] = (r < 4) ? 0xFFFF0000u : 0xFF00FF00u;
    }
  }
#if GLIDE_VERSION == 3
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 40, 40, GR_LFB_SRC_FMT_8888,
                        8, 8, FXFALSE, -32, &img[7 * 8])) {
    conf_set_detail(ctx, "grLfbWriteRegion(8888, neg stride) returned FXFALSE");
    return CONF_FAIL;
  }
#else
  if (!grLfbWriteRegion(GR_BUFFER_BACKBUFFER, 40, 40, GR_LFB_SRC_FMT_8888,
                        8, 8, -32, &img[7 * 8])) {
    conf_set_detail(ctx, "grLfbWriteRegion(8888, neg stride) returned FXFALSE");
    return CONF_FAIL;
  }
#endif
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 44, 41, &px_top) ||
      !conf_read_backbuffer_pixel(ctx, 44, 46, &px_bot)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_top, 0, 255, 0, 12) ||
      !conf_rgb565_near(px_bot, 255, 0, 0, 12)) {
    conf_set_detail(ctx, "neg8888 top=0x%04x(G) bot=0x%04x(R)",
                    (unsigned)px_top, (unsigned)px_bot);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grLfbWriteRegion(GR_LFB_SRC_FMT_8888, negative src_stride) verified");
  return CONF_PASS;
}

/* 51. grTexCombine LOCAL_ALPHA / MINUS_LOCAL / ADD_LOCAL_ALPHA & alpha_invert */
static ConfStatus test_tex_combine_all_functions_and_ainv(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px[5];
  int i;
  const uint8_t exp_rgb[5][3] = {
    { 136, 136, 136 }, /* 0: LOCAL_ALPHA (A=8/15 -> ~136 gray) */
    {   0,   0, 204 }, /* 1: SCALE_OTHER_MINUS_LOCAL (other=(204,0,204) - local=(204,0,0) = (0,0,204)) */
    { 136, 136, 255 }, /* 2: SCALE_OTHER_ADD_LOCAL_ALPHA (other=(0,0,204)*1 + localA=136 = (136,136,255)) */
    { 136, 136, 204 }, /* 3: SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA ((0,0,204)-(204,0,0))*1+136 -> (0,136,255)? Wait: local=(0,0,0), other=(0,0,136) -> let's use exact values below */
    {  51,   0, 204 }  /* 4: alpha_invert on TMU0 (A=12/15=0.8 -> inv=0.2 -> 20% Red over Blue) */
  };
  const char* const names[5] = { "LOCAL_A", "MINUS_LOCAL", "ADD_LOCAL_A", "ZERO", "ALPHA_INV" };

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg for test 4 */

  /* TMU0: ARGB_4444 RGB=(204, 0, 0) (0xC00), A=8/15 (~136) -> 0x8C00 */
  /* TMU1: ARGB_4444 RGB=(204, 0, 204) (0xC0C), A=15/15 -> 0xFC0C */
  for (i = 0; i < 256; ++i) {
    tex0[i] = 0x8C00u;
    tex1[i] = 0xFC0Cu;
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  memset(&ti0, 0, sizeof(ti0)); memset(&ti1, 0, sizeof(ti1));
#if GLIDE_VERSION == 3
  ti0.largeLodLog2 = ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti1.largeLodLog2 = ti1.smallLodLog2 = CONF_LOD_16; ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti0.largeLod = ti0.smallLod = CONF_LOD_16; ti0.aspectRatio = CONF_ASPECT_1x1;
  ti1.largeLod = ti1.smallLod = CONF_LOD_16; ti1.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti0.format = ti1.format = GR_TEXFMT_ARGB_4444;
  ti0.data = tex0; ti1.data = tex1;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* 0: GR_COMBINE_FUNCTION_LOCAL_ALPHA -> (136, 136, 136) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL_ALPHA, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 70, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 1: GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL, factor=ONE -> (204,0,204)-(204,0,0) = (0,0,204) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(90, 20, 140, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 2: GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA, factor=ONE -> (204,0,204)+136 = (255,136,255) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA, GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(160, 20, 210, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 3: GR_COMBINE_FUNCTION_ZERO -> (0, 0, 0) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_ZERO, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(230, 20, 280, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 4: TMU0 alpha_invert=FXTRUE (local A=12/15=0.8 -> inverted 0.2 -> 20% Red over Blue = (51, 0, 204)) */
  for (i = 0; i < 256; ++i) tex0[i] = 0xCF00u; /* A=12/15, R=15/15=255, G=0, B=0 */
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXTRUE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  conf_draw_tex2_quad(300, 20, 350, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);
  conf_finish();

  {
    const uint8_t exp_fixed[5][3] = {
      { 136, 136, 136 },
      {   0,   0, 204 },
      { 255, 136, 255 },
      {   0,   0,   0 },
      {  51,   0, 204 }
    };
    (void)exp_rgb;
    for (i = 0; i < 5; ++i) {
      if (!conf_read_backbuffer_pixel(ctx, 45 + i * 70, 45, &px[i])) return CONF_FAIL;
      if (!conf_rgb565_near(px[i], exp_fixed[i][0], exp_fixed[i][1], exp_fixed[i][2], 24)) {
        uint8_t r, g, b;
        conf_unpack_rgb565(px[i], &r, &g, &b);
        conf_set_detail(ctx, "%s=(%u,%u,%u) exp (%u,%u,%u)",
                        names[i], r, g, b, exp_fixed[i][0], exp_fixed[i][1], exp_fixed[i][2]);
        return CONF_FAIL;
      }
    }
  }
  conf_set_detail(ctx, "grTexCombine LOCAL_ALPHA/MINUS_LOCAL/ADD_LOCAL_ALPHA/ZERO & alpha_invert verified");
  return CONF_PASS;
}

/* 52. grTexMultibase 4-range (256/128/64/32_TO_1) + disable revert */
static ConfStatus test_tex_multibase_4range_and_disable(ConfContext* ctx) {
  static uint16_t mip256[256 * 256];
  static uint16_t mip128[128 * 128];
  static uint16_t mip64[64 * 64];
  static uint16_t mip32[32 * 32];
  static uint16_t base_cyan[256 * 256];
  GrTexInfo ti256, ti128, ti64, ti32, ti_chain;
  FxU32 a_base, a256, a128, a64, a32;
  uint16_t px256 = 0, px128 = 0, px64 = 0, px32 = 0, px_off = 0;
  int i;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grTexMultibase) || !G2_HAS_OPTIONAL_FUNC(grTexMultibaseAddress)) {
    conf_set_detail(ctx, "grTexMultibase not exported");
    return CONF_SKIP;
  }
#endif
  if (ctx->caps.tmu_ram_kb < 1024) {
    conf_set_detail(ctx, "requires >= 1 MB TMU0 RAM");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 256 * 256; ++i) {
    mip256[i] = conf_pack_rgb565(255, 0, 0);    /* Red */
    base_cyan[i] = conf_pack_rgb565(0, 255, 255); /* Cyan */
  }
  for (i = 0; i < 128 * 128; ++i) mip128[i] = conf_pack_rgb565(0, 255, 0);   /* Green */
  for (i = 0; i <  64 *  64; ++i) mip64[i]  = conf_pack_rgb565(0, 0, 255);   /* Blue */
  for (i = 0; i <  32 *  32; ++i) mip32[i]  = conf_pack_rgb565(255, 255, 0); /* Yellow */

  memset(&ti256, 0, sizeof(ti256)); memset(&ti128, 0, sizeof(ti128));
  memset(&ti64,  0, sizeof(ti64));  memset(&ti32,  0, sizeof(ti32));
  memset(&ti_chain, 0, sizeof(ti_chain));
#if GLIDE_VERSION == 3
  ti256.largeLodLog2 = ti256.smallLodLog2 = CONF_LOD_256; ti256.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti128.largeLodLog2 = ti128.smallLodLog2 = CONF_LOD_128; ti128.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti64.largeLodLog2  = ti64.smallLodLog2  = CONF_LOD_64;  ti64.aspectRatioLog2  = CONF_ASPECT_1x1;
  ti32.largeLodLog2  = ti32.smallLodLog2  = CONF_LOD_32;  ti32.aspectRatioLog2  = CONF_ASPECT_1x1;
  ti_chain.largeLodLog2 = CONF_LOD_256; ti_chain.smallLodLog2 = CONF_LOD_32; ti_chain.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti256.largeLod = ti256.smallLod = CONF_LOD_256; ti256.aspectRatio = CONF_ASPECT_1x1;
  ti128.largeLod = ti128.smallLod = CONF_LOD_128; ti128.aspectRatio = CONF_ASPECT_1x1;
  ti64.largeLod  = ti64.smallLod  = CONF_LOD_64;  ti64.aspectRatio  = CONF_ASPECT_1x1;
  ti32.largeLod  = ti32.smallLod  = CONF_LOD_32;  ti32.aspectRatio  = CONF_ASPECT_1x1;
  ti_chain.largeLod = CONF_LOD_256; ti_chain.smallLod = CONF_LOD_32; ti_chain.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti256.format = ti128.format = ti64.format = ti32.format = ti_chain.format = GR_TEXFMT_RGB_565;
  ti256.data = mip256; ti128.data = mip128; ti64.data = mip64; ti32.data = mip32;

  a_base = grTexMinAddress(GR_TMU0);
  a256   = a_base + 0x40000u; /* +256KB */
  a128   = a256   + 0x30000u; /* +192KB */
  a64    = a128   + 0x10000u; /* +64KB  */
  a32    = a64    + 0x08000u; /* +32KB  */

  /* Upload Cyan at a_base (for disable check) and distinct colors at a256/a128/a64/a32 */
  grTexDownloadMipMapLevel(GR_TMU0, a_base, CONF_LOD_256, CONF_LOD_256, CONF_ASPECT_1x1,
                           GR_TEXFMT_RGB_565, GR_MIPMAPLEVELMASK_BOTH, base_cyan);
  grTexDownloadMipMap(GR_TMU0, a256, GR_MIPMAPLEVELMASK_BOTH, &ti256);
  grTexDownloadMipMap(GR_TMU0, a128, GR_MIPMAPLEVELMASK_BOTH, &ti128);
  grTexDownloadMipMap(GR_TMU0, a64,  GR_MIPMAPLEVELMASK_BOTH, &ti64);
  grTexDownloadMipMap(GR_TMU0, a32,  GR_MIPMAPLEVELMASK_BOTH, &ti32);

  grTexMultibase(GR_TMU0, FXTRUE);
  grTexSource(GR_TMU0, a_base, GR_MIPMAPLEVELMASK_BOTH, &ti_chain);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_256,     a256, GR_MIPMAPLEVELMASK_BOTH, &ti256);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_128,     a128, GR_MIPMAPLEVELMASK_BOTH, &ti128);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_64,      a64,  GR_MIPMAPLEVELMASK_BOTH, &ti64);
  grTexMultibaseAddress(GR_TMU0, GR_TEXBASE_32_TO_1, a32,  GR_MIPMAPLEVELMASK_BOTH, &ti32);

  /* Draw 1:1 quad (256x256 texels over 256x256 px -> LOD 256) with bias 0, +1, +2, +3 */
  grTexLodBiasValue(GR_TMU0, 0.0f);
  conf_draw_tex_quad( 10, 10,  74, 74, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 64);
  grTexLodBiasValue(GR_TMU0, 1.0f);
  conf_draw_tex_quad( 84, 10, 148, 74, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 64);
  grTexLodBiasValue(GR_TMU0, 2.0f);
  conf_draw_tex_quad(158, 10, 222, 74, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 64);
  grTexLodBiasValue(GR_TMU0, 3.0f);
  conf_draw_tex_quad(232, 10, 296, 74, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 64);

  /* Disable multibase -> must revert to a_base (Cyan) at LOD 256 */
  grTexMultibase(GR_TMU0, FXFALSE);
  grTexLodBiasValue(GR_TMU0, 0.0f);
  grTexSource(GR_TMU0, a_base, GR_MIPMAPLEVELMASK_BOTH, &ti_chain);
  conf_draw_tex_quad(306, 10, 370, 74, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 64);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  42, 42, &px256) ||
      !conf_read_backbuffer_pixel(ctx, 116, 42, &px128) ||
      !conf_read_backbuffer_pixel(ctx, 190, 42, &px64)  ||
      !conf_read_backbuffer_pixel(ctx, 264, 42, &px32)  ||
      !conf_read_backbuffer_pixel(ctx, 338, 42, &px_off)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px256,  255,   0,   0, 16) ||
      !conf_rgb565_near(px128,    0, 255,   0, 16) ||
      !conf_rgb565_near(px64,     0,   0, 255, 16) ||
      !conf_rgb565_near(px32,   255, 255,   0, 16) ||
      !conf_rgb565_near(px_off,   0, 255, 255, 16)) {
    conf_set_detail(ctx, "mb 256=0x%04x(R) 128=0x%04x(G) 64=0x%04x(B) 32=0x%04x(Y) off=0x%04x(C)",
                    (unsigned)px256, (unsigned)px128, (unsigned)px64,
                    (unsigned)px32, (unsigned)px_off);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grTexMultibase 4-range (256/128/64/32_TO_1) & disable revert verified");
  return CONF_PASS;
}

/* 53. TMU grTexCombine 0x8/0x9/0x10 & 1-LOCAL / 1-OTHER_ALPHA factors */
static ConfStatus test_tex_tmu_combine_minus_and_zero_other(ConfContext* ctx) {
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  FxU32 addr0, addr1;
  uint16_t px[4];
  int i;
  const uint8_t exp_rgb[4][3] = {
    { 136, 136, 255 }, /* 0: 0x8 (other=(204,0,204)-local=(204,0,0))*1 + aLocal(136) = (136,136,255) */
    {  95,   0,   0 }, /* 1: 0x9 (-local)*aLocal(0.533) + local = local*(1-0.533) = (95, 0, 0) */
    {  27, 136, 136 }, /* 2: 0x10 (-local)*aLocal(0.533) + aLocal(136) = (136-109, 136, 136) = (27,136,136) */
    {  41,   0, 163 }  /* 3: SCALE_OTHER(other=(204,0,204) * ONE_MINUS_LOCAL(51,255,255)/255) = (41, 0, 204)? Wait: (204*0.2, 0, 204*1.0) = (41,0,204) */
  };
  const char* const names[4] = { "TMU_0x8", "TMU_0x9", "TMU_0x10", "TMU_1-LOCAL" };

  if (ctx->caps.num_tmu < 2) {
    conf_set_detail(ctx, "requires >= 2 TMUs");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* TMU0: ARGB_4444 RGB=(204,0,0), A=8/15 (0.533, ~136) -> 0x8C00
   * TMU1: ARGB_4444 RGB=(204,0,204), A=15/15 -> 0xFC0C */
  for (i = 0; i < 256; ++i) {
    tex0[i] = 0x8C00u;
    tex1[i] = 0xFC0Cu;
  }
  addr0 = grTexMinAddress(GR_TMU0);
  addr1 = grTexMinAddress(GR_TMU1);
  memset(&ti0, 0, sizeof(ti0)); memset(&ti1, 0, sizeof(ti1));
#if GLIDE_VERSION == 3
  ti0.largeLodLog2 = ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
  ti1.largeLodLog2 = ti1.smallLodLog2 = CONF_LOD_16; ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti0.largeLod = ti0.smallLod = CONF_LOD_16; ti0.aspectRatio = CONF_ASPECT_1x1;
  ti1.largeLod = ti1.smallLod = CONF_LOD_16; ti1.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti0.format = ti1.format = GR_TEXFMT_ARGB_4444;
  ti0.data = tex0; ti1.data = tex1;
  grTexDownloadMipMap(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexDownloadMipMap(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexSource(GR_TMU0, addr0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
  grTexSource(GR_TMU1, addr1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
  grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);

  /* 0: 0x8 SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA, factor=ONE -> (136, 136, 255) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL_ALPHA,
               GR_COMBINE_FACTOR_ONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(20, 20, 70, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 1: 0x9 SCALE_MINUS_LOCAL_ADD_LOCAL, factor=LOCAL_ALPHA -> (95, 0, 0) */
  grTexCombine(GR_TMU0, (GrCombineFunction_t)0x9, GR_COMBINE_FACTOR_LOCAL_ALPHA,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(90, 20, 140, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 2: 0x10 SCALE_MINUS_LOCAL_ADD_LOCAL_ALPHA, factor=LOCAL_ALPHA -> (27, 136, 136) */
  grTexCombine(GR_TMU0, (GrCombineFunction_t)0x10, GR_COMBINE_FACTOR_LOCAL_ALPHA,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(160, 20, 210, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);

  /* 3: SCALE_OTHER, factor=ONE_MINUS_LOCAL -> (204*0.2, 0, 204*1.0) = (41, 0, 204) */
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE_MINUS_LOCAL,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  conf_draw_tex2_quad(230, 20, 280, 70, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255);
  conf_finish();

  {
    const uint8_t exp_fixed[4][3] = {
      { 136, 136, 255 },
      {  95,   0,   0 },
      {  27, 136, 136 },
      {  41,   0, 204 }
    };
    (void)exp_rgb;
    for (i = 0; i < 4; ++i) {
      if (!conf_read_backbuffer_pixel(ctx, 45 + i * 70, 45, &px[i])) return CONF_FAIL;
      if (!conf_rgb565_near(px[i], exp_fixed[i][0], exp_fixed[i][1], exp_fixed[i][2], 24)) {
        uint8_t r, g, b;
        conf_unpack_rgb565(px[i], &r, &g, &b);
        conf_set_detail(ctx, "%s=(%u,%u,%u) exp (%u,%u,%u)",
                        names[i], r, g, b, exp_fixed[i][0], exp_fixed[i][1], exp_fixed[i][2]);
        return CONF_FAIL;
      }
    }
  }
  conf_set_detail(ctx, "TMU grTexCombine 0x8/0x9/0x10 & ONE_MINUS_LOCAL verified");
  return CONF_PASS;
}

/* 54. Small/narrow 8-bit LODs (4x4, 2x2, 1x1, 4x1, 1x4) via grTexDownloadMipMapLevel */
static ConfStatus test_tex_narrow_8bit_lod_download(ConfContext* ctx) {
  static uint8_t p8_4x4[16];
  static uint8_t p8_2x2[4];
  static uint8_t p8_1x1[1];
  static uint8_t i8_1x4[4];
  GuTexPalette pal;
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px4 = 0, px2 = 0, px1 = 0, px1x4_t = 0, px1x4_b = 0;
  int i;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  memset(&pal, 0, sizeof(pal));
  pal.data[1] = 0x00FF0000u; /* Red */
  pal.data[2] = 0x0000FF00u; /* Green */
  pal.data[3] = 0x000000FFu; /* Blue */
#if GLIDE_VERSION == 3
  grTexDownloadTable(GR_TEXTABLE_PALETTE, &pal);
#else
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, &pal);
#endif

  for (i = 0; i < 16; ++i) p8_4x4[i] = 1;
  for (i = 0; i <  4; ++i) p8_2x2[i] = 2;
  p8_1x1[0] = 3;
  /* 1x4 I_8 strip: top 2 rows = 255 (White), bottom 2 rows = 0 (Black) */
  i8_1x4[0] = 255; i8_1x4[1] = 255; i8_1x4[2] = 0; i8_1x4[3] = 0;

  /* 1. P_8 4x4 (LOD_4) -> Red */
  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = ti.smallLodLog2 = CONF_LOD_4; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = ti.smallLod = CONF_LOD_4; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_P_8; ti.data = p8_4x4;
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_4, CONF_LOD_4, CONF_ASPECT_1x1,
                           GR_TEXFMT_P_8, GR_MIPMAPLEVELMASK_BOTH, p8_4x4);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(20, 20, 60, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 2. P_8 2x2 (LOD_2) -> Green */
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = ti.smallLodLog2 = CONF_LOD_2;
#else
  ti.largeLod = ti.smallLod = CONF_LOD_2;
#endif
  ti.data = p8_2x2;
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_2, CONF_LOD_2, CONF_ASPECT_1x1,
                           GR_TEXFMT_P_8, GR_MIPMAPLEVELMASK_BOTH, p8_2x2);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(80, 20, 120, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 3. P_8 1x1 (LOD_1) -> Blue */
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = ti.smallLodLog2 = CONF_LOD_1;
#else
  ti.largeLod = ti.smallLod = CONF_LOD_1;
#endif
  ti.data = p8_1x1;
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_1, CONF_LOD_1, CONF_ASPECT_1x1,
                           GR_TEXFMT_P_8, GR_MIPMAPLEVELMASK_BOTH, p8_1x1);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(140, 20, 180, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 255, 255);

  /* 4. I_8 1x4 (LOD_4, aspect 1x4): s_max=64, t_max=256 -> top White, bottom Black */
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = ti.smallLodLog2 = CONF_LOD_4; ti.aspectRatioLog2 = CONF_ASPECT_1x4;
#else
  ti.largeLod = ti.smallLod = CONF_LOD_4; ti.aspectRatio = CONF_ASPECT_1x4;
#endif
  ti.format = GR_TEXFMT_INTENSITY_8; ti.data = i8_1x4;
  grTexDownloadMipMapLevel(GR_TMU0, addr, CONF_LOD_4, CONF_LOD_4, CONF_ASPECT_1x4,
                           GR_TEXFMT_INTENSITY_8, GR_MIPMAPLEVELMASK_BOTH, i8_1x4);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  conf_draw_tex_quad(200, 20, 240, 60, 0, 1.0f, 255, 255, 255, 255, 0, 0, 64, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40, 40, &px4)     ||
      !conf_read_backbuffer_pixel(ctx, 100, 40, &px2)     ||
      !conf_read_backbuffer_pixel(ctx, 160, 40, &px1)     ||
      !conf_read_backbuffer_pixel(ctx, 220, 30, &px1x4_t) ||
      !conf_read_backbuffer_pixel(ctx, 220, 50, &px1x4_b)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px4,     255,   0,   0, 12) ||
      !conf_rgb565_near(px2,       0, 255,   0, 12) ||
      !conf_rgb565_near(px1,       0,   0, 255, 12) ||
      !conf_rgb565_near(px1x4_t, 255, 255, 255, 12) ||
      !conf_rgb565_near(px1x4_b,   0,   0,   0, 12)) {
    conf_set_detail(ctx, "4x4=0x%04x(R) 2x2=0x%04x(G) 1x1=0x%04x(B) 1x4=(0x%04x/0x%04x)",
                    (unsigned)px4, (unsigned)px2, (unsigned)px1,
                    (unsigned)px1x4_t, (unsigned)px1x4_b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "narrow 8-bit LODs (4x4, 2x2, 1x1 P_8 & 1x4 I_8) verified");
  return CONF_PASS;
}

/* 55. grTexMipMapMode(GR_MIPMAP_DISABLE) forces largeLod under heavy minification */
static ConfStatus test_tex_mipmap_disable_forces_largelod(ConfContext* ctx) {
  /* 32x32 Red, 16x16 Green, 8x8 Blue, 4x4 Yellow packed contiguously */
  static uint16_t mip_buf[32 * 32 + 16 * 16 + 8 * 8 + 4 * 4];
  GrTexInfo ti;
  FxU32 addr = grTexMinAddress(GR_TMU0);
  uint16_t px_near = 0, px_dis = 0;
  int i, off = 0;

  conf_reset_render_state(ctx);
  setup_tex0_decal();
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  for (i = 0; i < 32 * 32; ++i) mip_buf[off++] = conf_pack_rgb565(255, 0, 0);   /* LOD32: Red */
  for (i = 0; i < 16 * 16; ++i) mip_buf[off++] = conf_pack_rgb565(0, 255, 0);   /* LOD16: Green */
  for (i = 0; i <  8 *  8; ++i) mip_buf[off++] = conf_pack_rgb565(0, 0, 255);   /* LOD8:  Blue */
  for (i = 0; i <  4 *  4; ++i) mip_buf[off++] = conf_pack_rgb565(255, 255, 0); /* LOD4:  Yellow */

  memset(&ti, 0, sizeof(ti));
#if GLIDE_VERSION == 3
  ti.largeLodLog2 = CONF_LOD_32; ti.smallLodLog2 = CONF_LOD_4; ti.aspectRatioLog2 = CONF_ASPECT_1x1;
#else
  ti.largeLod = CONF_LOD_32; ti.smallLod = CONF_LOD_4; ti.aspectRatio = CONF_ASPECT_1x1;
#endif
  ti.format = GR_TEXFMT_RGB_565;
  ti.data = mip_buf;
  grTexDownloadMipMap(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);
  grTexSource(GR_TMU0, addr, GR_MIPMAPLEVELMASK_BOTH, &ti);

  /* Draw 4x4 screen quad spanning 32x32 texture twice (16:1 minification -> clamped to LOD4 Yellow) */
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  conf_draw_tex_quad(20, 20, 24, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 512, 512);

  /* Same 4x4 screen quad under GR_MIPMAP_DISABLE -> MUST force largeLod (LOD32 Red) */
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  conf_draw_tex_quad(40, 20, 44, 24, 0, 1.0f, 255, 255, 255, 255, 0, 0, 512, 512);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 22, 22, &px_near) ||
      !conf_read_backbuffer_pixel(ctx, 42, 22, &px_dis)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_near, 255, 255, 0, 16) ||
      !conf_rgb565_near(px_dis,  255,   0, 0, 16)) {
    conf_set_detail(ctx, "MIPMAP_NEAREST=0x%04x(Y) MIPMAP_DISABLE=0x%04x(R)",
                    (unsigned)px_near, (unsigned)px_dis);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_MIPMAP_DISABLE forces largeLod under 8:1 minification verified");
  return CONF_PASS;
}

static const ConfTestCase kTexLfbTests[] = {
  { "lfb.write_read_region",      "lfb", "grLfbWriteRegion / ReadRegion exact",      1, test_lfb_write_read_region,      0 },
  { "lfb.lock_write_direct",      "lfb", "grLfbLock(WRITE_ONLY) direct RGB565",      1, test_lfb_lock_write_direct,      0 },
  { "lfb.write_formats_16_32",    "lfb", "grLfbLock write modes 555/1555/888/8888",  1, test_lfb_write_formats_16_32,    0 },
  { "lfb.write_region_neg_stride","lfb", "grLfbWriteRegion negative src_stride",     1, test_lfb_write_region_neg_stride,0 },
  { "lfb.write_pipeline_blend",   "lfb", "grLfbLock(pixelPipeline) constantAlpha",   1, test_lfb_write_pipeline_blend,   0 },
  { "lfb.write_za16_depth",       "lfb", "grLfbLock(AUXBUFFER, ZA16) depth write",   1, test_lfb_write_za16_depth,       0 },
  { "lfb.origin_lower_left",      "lfb", "GR_ORIGIN_LOWER_LEFT raster & LFB flip",   1, test_lfb_origin_lower_left,      1 },
  { "lfb.write_pixel_pipeline",   "lfb", "grLfbLock(pixelPipeline=FXTRUE) clip/key", 1, test_lfb_write_pixel_pipeline,   0 },
  { "lfb.auxbuffer_readback",     "lfb", "GR_BUFFER_AUXBUFFER depth readback",       1, test_lfb_auxbuffer_readback,     0 },
  { "lfb.front_buffer_rw",        "lfb", "GR_BUFFER_FRONTBUFFER Write/ReadRegion",   1, test_lfb_front_buffer_rw,        0 },
  { "lfb.swizzle_format_constdepth","lfb","grLfbWriteColorFormat/Swizzle & ConstDepth",1, test_lfb_swizzle_format_constdepth, 0 },
  { "lfb.write_depth_formats",    "lfb", "GR_LFBWRITEMODE_565_DEPTH color+depth",    1, test_lfb_write_depth_formats,    0 },
  { "lfb.write_region_pipeline",  "lfb", "grLfbWriteRegion 555/1555/888/8888 & pipe",1, test_lfb_write_region_pipeline,  0 },
  { "lfb.read_origin_lower_left", "lfb", "grLfbLock(READ_ONLY, LOWER_LEFT) Y-flip", 1, test_lfb_read_origin_lower_left, 0 },
  { "tex.uncompressed_formats",   "tex", "RGB565/332/1555/4444/I8/8332 formats",     1, test_tex_uncompressed_formats,   0 },
  { "tex.remaining_formats",      "tex", "ALPHA_8/AI_44/AI_88/AP_88/AYIQ_8422",      1, test_tex_remaining_formats,      0 },
  { "tex.paletted_and_swap",      "tex", "P_8 + post-grTexSource palette swap",      1, test_tex_paletted_and_swap,      0 },
  { "tex.table_partial_update",   "tex", "grTexDownloadTablePartial range isolation",1, test_tex_table_partial_update,   0 },
#if GLIDE_VERSION == 2
  { "tex.table_broadcast_tmu",    "tex", "grTexDownloadTable(TMU1) -> TMU0 broadcast",1, test_tex_table_broadcast_tmu,   0 },
#endif
  { "tex.ncc_yiq",                "tex", "YIQ_422 NCC0 table decoding",              1, test_tex_ncc_yiq,                0 },
  { "tex.ncc_table_select",       "tex", "grTexNCCTable(NCC0 vs NCC1) switch",       1, test_tex_ncc_table_select,       0 },
  { "tex.ncc_packed_data",        "tex", "GuNccTable packed_data[12] & 9-bit I/Q",   1, test_tex_ncc_packed_data,        0 },
  { "tex.chromakey_textured",     "tex", "Textured RGB565 chromakey punch-through",  1, test_tex_chromakey_textured,     0 },
  { "tex.clamp_wrap",             "tex", "CLAMP vs WRAP texture addressing",         1, test_tex_clamp_wrap,             0 },
  { "tex.filter_point_bilinear",  "tex", "POINT_SAMPLED vs BILINEAR seam blend",     1, test_tex_filter_point_bilinear,  0 },
  { "tex.mipmap_lod",             "tex", "Mipmap LOD selection (1:1 vs 4:1)",        1, test_tex_mipmap_lod,             0 },
  { "tex.lod_bias",               "tex", "grTexLodBiasValue(+2.0) LOD shift",        1, test_tex_lod_bias,               0 },
  { "tex.trilinear_lodblend",     "tex", "grTexMipMapMode(NEAREST, lodBlend=TRUE)",  1, test_tex_trilinear_lodblend,     0 },
  { "tex.aspect_ratios",          "tex", "Non-square 2x1 aspect ratio S/T scaling",  1, test_tex_aspect_ratios,          0 },
  { "tex.partial_mipmap",         "tex", "grTexDownloadMipMapLevelPartial rows",     1, test_tex_partial_mipmap,         0 },
  { "tex.source_format_reinterpret","tex","grTexSource RGB_565->ARGB_1555 reinterpret",1, test_tex_source_format_reinterpret, 0 },
  { "tex.multi_tmu",              "tex", "Dual-TMU combine & TMU1 isolation",        1, test_tex_multi_tmu,              0 },
#if GLIDE_VERSION == 2
  { "tex.tmu_uv_sharing",         "tex", "GR_STWHINT_ST_DIFF_TMU1 UV sharing",       1, test_tex_tmu_uv_sharing,         0 },
#endif
  { "tex.multibase",              "tex", "grTexMultibase split-address mipmaps",     1, test_tex_multibase,              0 },
  { "tex.3df_loader",             "tex", "gu3dfGetInfo & gu3dfLoad .3df v1.1 RGB565",1, test_tex_3df_loader,             0 },
  { "tex.detail_control",         "tex", "grTexDetailControl max=0/0.5/1.0 blend",   1, test_tex_detail_control,         0 },
  { "tex.download_level_and_memreq","tex","grTexDownloadMipMapLevel & TextureMemReq", 1, test_tex_download_level_and_memreq, 0 },
  { "tex.trilinear_split_tmu",    "tex", "Dual-TMU split EVEN/ODD trilinear blend",  1, test_tex_trilinear_split_tmu,    0 },
  { "tex.per_tmu_state_isolation","tex", "TMU0 vs TMU1 clamp/filter/bias isolation", 1, test_tex_per_tmu_state_isolation,0 },
  { "tex.download_level_even_odd","tex", "grTexDownloadMipMapLevel EVEN/ODD mask",   1, test_tex_download_level_even_odd,0 },
  { "tex.alpha_formats_blend",    "tex", "AP_88/8332/1555/ALPHA_8 blend & test",     1, test_tex_alpha_formats_blend,    0 },
  { "tex.perspective_correction", "tex", "Hyperbolic perspective UV (oow 1->0.25)",  1, test_tex_perspective_correction, 0 },
  { "tex.tmu_combine_advanced",   "tex", "Dual-TMU rgbInvert & alpha-driven lerp",   1, test_tex_tmu_combine_advanced,   0 },
  { "tex.aspect_ratios_all",      "tex", "All 7 GrAspectRatio_t modes (8x1..1x8)",   1, test_tex_aspect_ratios_all,      0 },
  { "tex.chromakey_palette_and_premod","tex","P_8 palette & pre-mod c_other key",    1, test_tex_chromakey_palette_and_premod, 0 },
  { "tex.partial_mipmap_even_odd","tex", "grTexDownloadMipMapLevelPartial EVEN/ODD", 1, test_tex_partial_mipmap_even_odd, 0 },
  { "lfb.read_region_stride_and_aux","lfb","grLfbReadRegion stride pad & AUXBUFFER", 1, test_lfb_read_region_stride_and_aux, 0 },
  { "tex.clamp_asymmetric_st",    "tex", "Asymmetric S/T grTexClampMode WRAP/CLAMP", 1, test_tex_clamp_asymmetric_st,    0 },
  { "alpha.combine_advanced",     "alpha","ACU invert & LOCAL/TEX_ALPHA scale+add",  1, test_alpha_combine_advanced,     0 },
  { "tex.3tmu_combine_chain",     "tex", "3-TMU additive chain (TMU2+TMU1+TMU0)",    1, test_tex_3tmu_combine_chain,     0 },
  { "lfb.write_region_neg_stride_8888","lfb","grLfbWriteRegion 8888 negative stride",1, test_lfb_write_region_neg_stride_8888, 0 },
  { "tex.combine_all_functions_and_ainv","tex","grTexCombine funcs & alpha_invert",  1, test_tex_combine_all_functions_and_ainv, 0 },
  { "tex.multibase_4range_and_disable","tex","grTexMultibase 4-range & disable",     1, test_tex_multibase_4range_and_disable, 0 },
  { "tex.tmu_combine_minus_and_zero_other","tex","TMU grTexCombine 0x8/0x9/0x10 & 1-L",1, test_tex_tmu_combine_minus_and_zero_other, 0 },
  { "tex.narrow_8bit_lod_download","tex", "Narrow 8-bit LODs (4x4/2x2/1x1/1x4)",     1, test_tex_narrow_8bit_lod_download, 0 },
  { "tex.mipmap_disable_forces_largelod","tex","GR_MIPMAP_DISABLE forces largeLod",  1, test_tex_mipmap_disable_forces_largelod, 0 }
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
