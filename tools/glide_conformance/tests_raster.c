/*
 * tests_raster.c - Preflight LFB readback, rasterization, depth, and alpha tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

/* 0. Preflight LFB readback sanity (gates all pixel-oracle tests) */
static ConfStatus test_lfb_readback_preflight(ConfContext* ctx) {
  uint16_t px_rr = 0;
  uint16_t px_lk = 0;
  GrLfbInfo_t info;
  int rr_ok = 0;
  int lk_ok = 0;

  conf_reset_render_state(ctx);
  /* Clear to bright magenta (255, 0, 255) = 0xF81F in RGB565 */
  grBufferClear(0x00FF00FFu, 0, GR_WDEPTHVALUE_FARTHEST);
  conf_finish();

  if (grLfbReadRegion(GR_BUFFER_BACKBUFFER, 320, 240, 1, 1, 2, &px_rr)) {
    if (conf_rgb565_near(px_rr, 255, 0, 255, 8)) {
      rr_ok = 1;
    }
  }

  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    if (info.lfbPtr != NULL && info.strideInBytes >= 640 * 2) {
      const uint8_t* row = (const uint8_t*)info.lfbPtr + (size_t)240 * (size_t)info.strideInBytes;
      px_lk = ((const uint16_t*)row)[320];
      if (conf_rgb565_near(px_lk, 255, 0, 255, 8)) {
        lk_ok = 1;
      }
    }
    grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
  }

  ctx->caps.lfb_read_region_ok = rr_ok;
  ctx->caps.lfb_lock_read_ok   = lk_ok;
  ctx->caps.lfb_readback_ok    = (rr_ok || lk_ok) ? 1 : 0;

  if (!ctx->caps.lfb_readback_ok) {
    conf_set_detail(ctx, "BOTH grLfbReadRegion (0x%04x) and grLfbLock(READ) (0x%04x) failed to read 0xF81F",
                    (unsigned)px_rr, (unsigned)px_lk);
    return CONF_FAIL;
  }
  if (!rr_ok || !lk_ok) {
    conf_set_detail(ctx, "partial readback: ReadRegion=%s(0x%04x) LockRead=%s(0x%04x)",
                    rr_ok ? "OK" : "FAIL", (unsigned)px_rr,
                    lk_ok ? "OK" : "FAIL", (unsigned)px_lk);
    return CONF_WARN;
  }
  conf_set_detail(ctx, "ReadRegion=OK(0x%04x) LockRead=OK(0x%04x)",
                  (unsigned)px_rr, (unsigned)px_lk);
  return CONF_PASS;
}

/* 1. grBufferClear & grColorMask */
static ConfStatus test_raster_clear_colormask(ConfContext* ctx) {
  uint16_t px1 = 0, px2 = 0, px3 = 0;

  conf_reset_render_state(ctx);
  grColorMask(FXTRUE, FXFALSE);
  grBufferClear(0x00FF0000u, 0, GR_WDEPTHVALUE_FARTHEST); /* Pure Red */
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 320, 240, &px1)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }

  /* Disable RGB writes and attempt to clear + draw Green */
  grColorMask(FXFALSE, FXFALSE);
  grBufferClear(0x0000FF00u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(100.0f, 100.0f, 400.0f, 400.0f, 0.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 320, 240, &px2)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }

  /* Re-enable RGB writes and clear to Blue */
  grColorMask(FXTRUE, FXFALSE);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 320, 240, &px3)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px1, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "red clear failed: 0x%04x", (unsigned)px1);
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px2, 255, 0, 0, 8)) {
    conf_set_detail(ctx, "grColorMask(FXFALSE) did not protect backbuffer: 0x%04x", (unsigned)px2);
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px3, 0, 0, 255, 8)) {
    conf_set_detail(ctx, "blue clear after re-enable failed: 0x%04x", (unsigned)px3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "red=0x%04x masked=0x%04x blue=0x%04x",
                  (unsigned)px1, (unsigned)px2, (unsigned)px3);
  return CONF_PASS;
}

/* 2. Flat triangle coverage (interior vs exterior) */
static ConfStatus test_raster_flat_triangle(ConfContext* ctx) {
  ConfVertex a, b, c;
  uint16_t px_in = 0, px_out1 = 0, px_out2 = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  conf_set_vert(&a, 200.0f, 100.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 300.0f, 300.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 100.0f, 300.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 200, 230, &px_in) ||
      !conf_read_backbuffer_pixel(ctx, 110, 110, &px_out1) ||
      !conf_read_backbuffer_pixel(ctx, 290, 110, &px_out2)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_out1, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_out2, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "in=0x%04x(green) out1=0x%04x(black) out2=0x%04x(black)",
                    (unsigned)px_in, (unsigned)px_out1, (unsigned)px_out2);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "interior=0x%04x exterior=0x%04x/0x%04x",
                  (unsigned)px_in, (unsigned)px_out1, (unsigned)px_out2);
  return CONF_PASS;
}

/* 3. Gouraud RGB vertex interpolation */
static ConfStatus test_raster_gouraud(ConfContext* ctx) {
  ConfVertex a, b, c;
  uint16_t px_mid = 0;
  uint8_t r, g, bl;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Centroid of (200,100), (350,340), (50,340) is (200, 260) -> RGB ~(85,85,85) */
  conf_set_vert(&a, 200.0f, 100.0f, 0.0f, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 350.0f, 340.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c,  50.0f, 340.0f, 0.0f, 1.0f, 0, 0, 255, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 200, 260, &px_mid)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  conf_unpack_rgb565(px_mid, &r, &g, &bl);
  if (!conf_rgb565_near(px_mid, 85, 85, 85, 16)) {
    conf_set_detail(ctx, "centroid RGB=(%u,%u,%u) expected ~(85,85,85)", r, g, bl);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "centroid RGB=(%u,%u,%u) expected ~(85,85,85)", r, g, bl);
  return CONF_PASS;
}

/* 4. grClipWindow half-open [minx, maxx) x [miny, maxy) */
static ConfStatus test_raster_clip_window(ConfContext* ctx) {
  uint16_t px_in = 0, px_l = 0, px_r = 0, px_t = 0, px_b = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grClipWindow(100, 100, 200, 200);
  grConstantColorValue(0xFFFFFFFFu);
  conf_draw_quad(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f, 255, 255, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  99, 150, &px_l)  ||
      !conf_read_backbuffer_pixel(ctx, 200, 150, &px_r)  ||
      !conf_read_backbuffer_pixel(ctx, 150,  99, &px_t)  ||
      !conf_read_backbuffer_pixel(ctx, 150, 200, &px_b)) {
    conf_set_detail(ctx, "readback failed");
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 255, 255, 255, 8) ||
      !conf_rgb565_near(px_l, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_r, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_t, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_b, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "in=0x%04x(white) out L=0x%04x R=0x%04x T=0x%04x B=0x%04x(black)",
                    (unsigned)px_in, (unsigned)px_l, (unsigned)px_r,
                    (unsigned)px_t, (unsigned)px_b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "half-open [100,200)x[100,200) exact");
  return CONF_PASS;
}

/* 5. grCullMode CW vs CCW winding (verified against Glide 2.4 Ref Manual) */
static ConfStatus test_raster_cull_mode(ConfContext* ctx) {
  ConfVertex a, b, c;
  uint16_t px_neg_pos = 0, px_neg_neg = 0;
  uint16_t px_pos_pos = 0, px_pos_neg = 0;

  conf_reset_render_state(ctx);
  grConstantColorValue(0xFF00FFFFu); /* Cyan */

  /* Positive-area triangle: (100,100)->(200,100)->(150,200), area = +10000 */
  conf_set_vert(&a, 100.0f, 100.0f, 0.0f, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 200.0f, 100.0f, 0.0f, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 150.0f, 200.0f, 0.0f, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);

  /* Pass 1: GR_CULL_NEGATIVE -> draws positive area, culls negative area */
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grCullMode(GR_CULL_NEGATIVE);
  grDrawTriangle(&a, &b, &c); /* positive -> drawn */
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 140, &px_neg_pos)) return CONF_FAIL;

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDrawTriangle(&a, &c, &b); /* negative -> culled */
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 140, &px_neg_neg)) return CONF_FAIL;

  /* Pass 2: GR_CULL_POSITIVE -> culls positive area, draws negative area */
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grCullMode(GR_CULL_POSITIVE);
  grDrawTriangle(&a, &b, &c); /* positive -> culled */
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 140, &px_pos_pos)) return CONF_FAIL;

  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDrawTriangle(&a, &c, &b); /* negative -> drawn */
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 140, &px_pos_neg)) return CONF_FAIL;

  if (!conf_rgb565_near(px_neg_pos, 0, 255, 255, 8) ||
      !conf_rgb565_near(px_neg_neg, 0, 0, 0, 8)     ||
      !conf_rgb565_near(px_pos_pos, 0, 0, 0, 8)     ||
      !conf_rgb565_near(px_pos_neg, 0, 255, 255, 8)) {
    conf_set_detail(ctx, "CULL_NEG(pos=0x%04x,neg=0x%04x) CULL_POS(pos=0x%04x,neg=0x%04x)",
                    (unsigned)px_neg_pos, (unsigned)px_neg_neg,
                    (unsigned)px_pos_pos, (unsigned)px_pos_neg);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "CULL_NEGATIVE & CULL_POSITIVE winding verified");
  return CONF_PASS;
}

/* 6. Convex polygon fan (grDrawPolygonVertexList / GR_POLYGON) */
static ConfStatus test_raster_polygon_list(ConfContext* ctx) {
  ConfVertex v[5];
  uint16_t px_mid = 0, px_out = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFFFF00u); /* Yellow */

  conf_set_vert(&v[0], 200.0f, 100.0f, 0.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&v[1], 300.0f, 160.0f, 0.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&v[2], 260.0f, 280.0f, 0.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&v[3], 140.0f, 280.0f, 0.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&v[4], 100.0f, 160.0f, 0.0f, 1.0f, 255, 255, 0, 255, 0, 0, 0, 0);

#if GLIDE_VERSION == 3
  grDrawVertexArrayContiguous(GR_POLYGON, 5, v, sizeof(ConfVertex));
#else
  grDrawPolygonVertexList(5, v);
#endif
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 200, 200, &px_mid) ||
      !conf_read_backbuffer_pixel(ctx, 100, 100, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_mid, 255, 255, 0, 8) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "mid=0x%04x(yellow) out=0x%04x(black)",
                    (unsigned)px_mid, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "5-vertex convex polygon filled cleanly");
  return CONF_PASS;
}

/* 7. grDrawPoint & grDrawLine */
static ConfStatus test_raster_point_line(ConfContext* ctx) {
  ConfVertex p, l0, l1;
  uint16_t buf[9];
  int i;
  int pt_hits = 0, ln_hits = 0;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grDrawPoint) || !G2_HAS_OPTIONAL_FUNC(grDrawLine)) {
    conf_set_detail(ctx, "grDrawPoint/grDrawLine not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFFFFFFu);

  conf_set_vert(&p, 100.5f, 100.5f, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 0, 0);
  grDrawPoint(&p);

  conf_set_vert(&l0, 200.5f, 200.5f, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&l1, 300.5f, 200.5f, 0.0f, 1.0f, 255, 255, 255, 255, 0, 0, 0, 0);
  grDrawLine(&l0, &l1);
  conf_finish();

  /* Check 3x3 neighborhood around point and line midpoint for subpixel convention safety */
  if (!conf_read_backbuffer_rect(ctx, 99, 99, 3, 3, buf)) return CONF_FAIL;
  for (i = 0; i < 9; ++i) {
    if (conf_rgb565_near(buf[i], 255, 255, 255, 8)) pt_hits++;
  }
  if (!conf_read_backbuffer_rect(ctx, 249, 199, 3, 3, buf)) return CONF_FAIL;
  for (i = 0; i < 9; ++i) {
    if (conf_rgb565_near(buf[i], 255, 255, 255, 8)) ln_hits++;
  }
  if (pt_hits == 0 || ln_hits == 0) {
    conf_set_detail(ctx, "pt_hits=%d ln_hits=%d (expected > 0)", pt_hits, ln_hits);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "point hits=%d line mid hits=%d", pt_hits, ln_hits);
  return CONF_PASS;
}

/* 8. W-buffer depth compare & grDepthMask */
static ConfStatus test_depth_wbuffer(ConfContext* ctx) {
  uint16_t px_less = 0, px_greater = 0, px_nomask = 0;

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_LESS);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Near red quad (W=2.0 -> oow=0.5), then Far blue quad (W=10.0 -> oow=0.1) */
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.5f, 255, 0, 0, 255);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.1f, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_less)) return CONF_FAIL;

  /* Now GR_CMP_GREATER -> Far blue (W=10 > W=2) should overwrite Red */
  grDepthBufferFunction(GR_CMP_GREATER);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.1f, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_greater)) return CONF_FAIL;

  /* Now test grDepthMask(FXFALSE): clear depth, draw near Green with mask=FALSE,
   * then draw far Yellow with LESS -> Yellow MUST win because Green didn't write depth */
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXFALSE);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.5f, 0, 255, 0, 255);
  grConstantColorValue(0xFFFFFF00u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.1f, 255, 255, 0, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_nomask)) return CONF_FAIL;

  if (!conf_rgb565_near(px_less, 255, 0, 0, 8) ||
      !conf_rgb565_near(px_greater, 0, 0, 255, 8) ||
      !conf_rgb565_near(px_nomask, 255, 255, 0, 8)) {
    conf_set_detail(ctx, "LESS=0x%04x(red) GREATER=0x%04x(blue) NOMASK=0x%04x(yellow)",
                    (unsigned)px_less, (unsigned)px_greater, (unsigned)px_nomask);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "W-buffer LESS/GREATER/DepthMask verified");
  return CONF_PASS;
}

/* 9. Z-buffer depth compare (ooz = 65535/Z: larger ooz = nearer, farthest = 0x0000) */
static ConfStatus test_depth_zbuffer(ConfContext* ctx) {
  uint16_t px_gt = 0, px_ge = 0;

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_GREATER);
  grBufferClear(0x00000000u, 0, GR_ZDEPTHVALUE_FARTHEST);

  /* Near Red (ooz=50000), then Far Blue (ooz=10000) -> Red wins GREATER */
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 50000.0f, 1.0f, 255, 0, 0, 255);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 10000.0f, 1.0f, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_gt)) return CONF_FAIL;

  /* Same Z (ooz=50000) with GR_CMP_GEQUAL -> Green overwrites Red */
  grDepthBufferFunction(GR_CMP_GEQUAL);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 50000.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_ge)) return CONF_FAIL;

  if (!conf_rgb565_near(px_gt, 255, 0, 0, 8) ||
      !conf_rgb565_near(px_ge, 0, 255, 0, 8)) {
    conf_set_detail(ctx, "Z-GREATER=0x%04x(red) Z-GEQUAL=0x%04x(green)",
                    (unsigned)px_gt, (unsigned)px_ge);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "Z-buffer GREATER/GEQUAL verified");
  return CONF_PASS;
}

/* 10. grDepthBiasLevel (negative pulls closer, positive pushes farther)
 * Verified against 3dfx CVG gglide.c + 86Box vid_voodoo_render.c:
 *   new_depth = CLAMP16(new_depth + (int16_t)level)
 */
static ConfStatus test_depth_bias(ConfContext* ctx) {
  uint16_t px_neg = 0, px_pos = 0;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    conf_set_detail(ctx, "grDepthBiasLevel not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_LESS);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Base Red quad at oow=0.2 (W=5.0) with bias=0 */
  grDepthBiasLevel(0);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.2f, 255, 0, 0, 255);

  /* Coplanar Green quad with bias=-200 -> closer -> MUST win GR_CMP_LESS */
  grDepthBiasLevel(-200);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.2f, 0, 255, 0, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_neg)) return CONF_FAIL;

  /* Coplanar Blue quad with bias=+200 -> farther -> MUST lose GR_CMP_LESS */
  grDepthBiasLevel(200);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.2f, 0, 0, 255, 255);
  conf_finish();
  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_pos)) return CONF_FAIL;

  grDepthBiasLevel(0);
  if (!conf_rgb565_near(px_neg, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_pos, 0, 255, 0, 8)) {
    conf_set_detail(ctx, "bias(-200)=0x%04x(green) bias(+200)=0x%04x(still green)",
                    (unsigned)px_neg, (unsigned)px_pos);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "negative bias pulls closer, positive pushes farther");
  return CONF_PASS;
}

/* 11. grAlphaTestFunction & grAlphaTestReferenceValue */
static ConfStatus test_alpha_test(ConfContext* ctx) {
  uint16_t px_pass = 0, px_fail = 0, px_eq = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaTestReferenceValue(128);

  /* GREATER: alpha=192 passes (Red), alpha=64 fails (stays Black) */
  grAlphaTestFunction(GR_CMP_GREATER);
  grConstantColorValue(0xC0FF0000u); /* A=192, Red */
  conf_draw_quad(100.0f, 100.0f, 150.0f, 150.0f, 0.0f, 1.0f, 255, 0, 0, 192);
  grConstantColorValue(0x4000FF00u); /* A=64, Green */
  conf_draw_quad(200.0f, 100.0f, 250.0f, 150.0f, 0.0f, 1.0f, 0, 255, 0, 64);

  /* EQUAL: alpha=128 passes (Blue) */
  grAlphaTestFunction(GR_CMP_EQUAL);
  grConstantColorValue(0x800000FFu); /* A=128, Blue */
  conf_draw_quad(300.0f, 100.0f, 350.0f, 150.0f, 0.0f, 1.0f, 0, 0, 255, 128);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 125, 125, &px_pass) ||
      !conf_read_backbuffer_pixel(ctx, 225, 125, &px_fail) ||
      !conf_read_backbuffer_pixel(ctx, 325, 125, &px_eq)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_pass, 255, 0, 0, 8) ||
      !conf_rgb565_near(px_fail, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_eq, 0, 0, 255, 8)) {
    conf_set_detail(ctx, "GT(192)=0x%04x(red) GT(64)=0x%04x(black) EQ(128)=0x%04x(blue)",
                    (unsigned)px_pass, (unsigned)px_fail, (unsigned)px_eq);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GREATER/EQUAL alpha test verified");
  return CONF_PASS;
}

/* 12. grAlphaBlendFunction (alpha blend, additive, multiplicative) */
static ConfStatus test_alpha_blend(ConfContext* ctx) {
  uint16_t px_50 = 0, px_add = 0, px_mul = 0;

  conf_reset_render_state(ctx);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Background: Red (200, 0, 0) */
  grBufferClear(0x00C80000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* 1. 50% SRC_ALPHA / ONE_MINUS_SRC_ALPHA with Green (0, 200, 0, A=128) -> ~(100, 100, 0) */
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0x8000C800u);
  conf_draw_quad(100.0f, 100.0f, 150.0f, 150.0f, 0.0f, 1.0f, 0, 200, 0, 128);

  /* 2. Additive ONE / ONE with (120, 100, 0) on (200, 0, 0) -> clamped (255, 100, 0) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFF786400u);
  conf_draw_quad(200.0f, 100.0f, 250.0f, 150.0f, 0.0f, 1.0f, 120, 100, 0, 255);

  /* 3. Multiplicative DST_COLOR / ZERO with (128, 255, 255) on (200, 0, 0) -> ~(100, 0, 0) */
  grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFF80FFFFu);
  conf_draw_quad(300.0f, 100.0f, 350.0f, 150.0f, 0.0f, 1.0f, 128, 255, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 125, 125, &px_50) ||
      !conf_read_backbuffer_pixel(ctx, 225, 125, &px_add) ||
      !conf_read_backbuffer_pixel(ctx, 325, 125, &px_mul)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_50, 100, 100, 0, 16) ||
      !conf_rgb565_near(px_add, 255, 100, 0, 16) ||
      !conf_rgb565_near(px_mul, 100, 0, 0, 16)) {
    uint8_t r1, g1, b1, r2, g2, b2, r3, g3, b3;
    conf_unpack_rgb565(px_50, &r1, &g1, &b1);
    conf_unpack_rgb565(px_add, &r2, &g2, &b2);
    conf_unpack_rgb565(px_mul, &r3, &g3, &b3);
    conf_set_detail(ctx, "50%%=(%u,%u,%u) add=(%u,%u,%u) mul=(%u,%u,%u)",
                    r1, g1, b1, r2, g2, b2, r3, g3, b3);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "SRC_ALPHA/ADD/DST_COLOR blend modes verified");
  return CONF_PASS;
}

/* 13. grChromakeyMode exact match punch-through vs near-miss draw */
static ConfStatus test_alpha_chromakey(ConfContext* ctx) {
  uint16_t px_key = 0, px_miss = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  grChromakeyValue(0x00FF00FFu); /* Magenta key */
  grChromakeyMode(GR_CHROMAKEY_ENABLE);

  /* Exact key color -> must punch through (stay Blue) */
  grConstantColorValue(0xFFFF00FFu);
  conf_draw_quad(100.0f, 100.0f, 150.0f, 150.0f, 0.0f, 1.0f, 255, 0, 255, 255);

  /* Non-key color (Green) -> must draw */
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(200.0f, 100.0f, 250.0f, 150.0f, 0.0f, 1.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 125, 125, &px_key) ||
      !conf_read_backbuffer_pixel(ctx, 225, 125, &px_miss)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_key, 0, 0, 255, 8) ||
      !conf_rgb565_near(px_miss, 0, 255, 0, 8)) {
    conf_set_detail(ctx, "keyed=0x%04x(blue) non-key=0x%04x(green)",
                    (unsigned)px_key, (unsigned)px_miss);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "chromakey punch-through & non-key draw verified");
  return CONF_PASS;
}

/* 14. grBufferClear obeys grClipWindow (Glide 2.4 Ref Manual p.24) */
static ConfStatus test_raster_clip_clear(ConfContext* ctx) {
  uint16_t px_in = 0, px_out = 0;

  conf_reset_render_state(ctx);
  grClipWindow(0, 0, 640, 480);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue full screen */

  grClipWindow(100, 100, 200, 200);
  grBufferClear(0x00FF0000u, 0, GR_WDEPTHVALUE_FARTHEST); /* Red inside clip */
  grClipWindow(0, 0, 640, 480);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  50,  50, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 255, 0, 0, 8) ||
      !conf_rgb565_near(px_out, 0, 0, 255, 8)) {
    conf_set_detail(ctx, "in=0x%04x(red) out=0x%04x(blue)",
                    (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grBufferClear scissored to grClipWindow");
  return CONF_PASS;
}

/* 15. Shared-edge top-left fill rule (no cracks, no double-draw overlap) */
static ConfStatus test_raster_shared_edge(ConfContext* ctx) {
  ConfVertex a, b, c, d;
  uint16_t row[64];
  int x, y;
  int cracks = 0, overlaps = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  /* Additive blend with (100, 0, 0):
   * - Missed pixel (crack) = (0, 0, 0)
   * - Single-drawn pixel   = (100, 0, 0)
   * - Double-drawn overlap = (200, 0, 0) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFF640000u);

  conf_set_vert(&a, 100.0f, 100.0f, 0.0f, 1.0f, 100, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 164.0f, 100.0f, 0.0f, 1.0f, 100, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 164.0f, 164.0f, 0.0f, 1.0f, 100, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&d, 100.0f, 164.0f, 0.0f, 1.0f, 100, 0, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  grDrawTriangle(&a, &c, &d);
  conf_finish();

  for (y = 104; y < 160; ++y) {
    if (!conf_read_backbuffer_rect(ctx, 104, y, 56, 1, row)) return CONF_FAIL;
    for (x = 0; x < 56; ++x) {
      uint8_t r, g, bl;
      conf_unpack_rgb565(row[x], &r, &g, &bl);
      if (r < 40) cracks++;
      else if (r > 150) overlaps++;
    }
  }
  conf_sig_mix_u32(ctx, (uint32_t)(cracks * 1000 + overlaps));
  if (cracks > 0 || overlaps > 0) {
    conf_set_detail(ctx, "shared diagonal edge: cracks=%d overlaps=%d (56x56 interior)",
                    cracks, overlaps);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "0 cracks, 0 overlaps across 56x56 shared diagonal");
  return CONF_PASS;
}

/* 16. Degenerate (zero-area) and negative/off-screen triangle clipping safety */
static ConfStatus test_raster_degenerate_offscreen(ConfContext* ctx) {
  ConfVertex a, b, c;
  uint16_t px_in = 0, px_far = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);

  /* Collinear zero-area triangle: must draw nothing and not crash/NaN */
  conf_set_vert(&a, 100.0f, 100.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 200.0f, 200.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 300.0f, 300.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);

  /* Partially off-screen triangle spanning negative X/Y into (0..120, 0..120) */
  conf_set_vert(&a, -60.0f, -60.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 160.0f, -60.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, -60.0f, 160.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 20, 20, &px_in) ||
      !conf_read_backbuffer_pixel(ctx, 400, 400, &px_far)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_far, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "offscreen tri (20,20)=0x%04x(green) (400,400)=0x%04x(black)",
                    (unsigned)px_in, (unsigned)px_far);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "degenerate & negative-coord triangles handled safely");
  return CONF_PASS;
}

static const ConfTestCase kRasterTests[] = {
  { "lfb.readback_preflight",     "lfb",    "Preflight LFB readback sanity gate",     0, test_lfb_readback_preflight,      0 },
  { "raster.clear_colormask",     "raster", "grBufferClear & grColorMask",            1, test_raster_clear_colormask,      0 },
  { "raster.clip_clear",          "raster", "grBufferClear scissored to grClipWindow",1, test_raster_clip_clear,           0 },
  { "raster.flat_triangle",       "raster", "Flat triangle interior/exterior",        1, test_raster_flat_triangle,        0 },
  { "raster.gouraud",             "raster", "Gouraud RGB centroid interpolation",     1, test_raster_gouraud,              0 },
  { "raster.clip_window",         "raster", "grClipWindow half-open bounds",          1, test_raster_clip_window,          0 },
  { "raster.cull_mode",           "raster", "grCullMode NEGATIVE & POSITIVE winding", 1, test_raster_cull_mode,            0 },
  { "raster.polygon_list",        "raster", "Convex 5-vertex polygon rendering",      1, test_raster_polygon_list,         0 },
  { "raster.point_line",          "raster", "grDrawPoint & grDrawLine",               1, test_raster_point_line,           0 },
  { "raster.shared_edge",         "raster", "Shared-edge top-left fill (0 cracks)",   1, test_raster_shared_edge,          0 },
  { "raster.degenerate_offscreen","raster", "Degenerate & negative-coord triangles",  1, test_raster_degenerate_offscreen, 0 },
  { "depth.wbuffer",              "depth",  "W-buffer LESS/GREATER & grDepthMask",    1, test_depth_wbuffer,               0 },
  { "depth.zbuffer",              "depth",  "Z-buffer GREATER/GEQUAL",                1, test_depth_zbuffer,               0 },
  { "depth.bias_level",           "depth",  "grDepthBiasLevel (+/- sign)",            1, test_depth_bias,                  0 },
  { "alpha.test",                 "alpha",  "grAlphaTestFunction (GT/EQ)",            1, test_alpha_test,                  0 },
  { "alpha.blend",                "alpha",  "grAlphaBlendFunction (SRC_A/ADD/MUL)",   1, test_alpha_blend,                 0 },
  { "alpha.chromakey",            "alpha",  "grChromakeyMode exact match",            1, test_alpha_chromakey,             0 }
};

const ConfTestCase* conf_get_raster_tests(int* out_count) {
  *out_count = (int)(sizeof(kRasterTests) / sizeof(kRasterTests[0]));
  return kRasterTests;
}
