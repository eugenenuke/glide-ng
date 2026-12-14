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
    /* Some Vulkan/DXVK-based wrappers (e.g., gxvk) lazily defer grBufferClear
     * until a draw starts a render pass. Probe a drawn magenta quad so pixel
     * tests can still run while flagging the deferred-clear bug as WARN. */
    uint16_t px_draw_rr = 0, px_draw_lk = 0;
    int draw_rr_ok = 0, draw_lk_ok = 0;

    grConstantColorValue(0xFFFF00FFu);
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
    conf_draw_quad(280.0f, 200.0f, 360.0f, 280.0f, 0.0f, 1.0f, 255, 0, 255, 255);
    conf_finish();

    if (grLfbReadRegion(GR_BUFFER_BACKBUFFER, 320, 240, 1, 1, 2, &px_draw_rr) &&
        conf_rgb565_near(px_draw_rr, 255, 0, 255, 8)) {
      draw_rr_ok = 1;
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                  GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
      if (info.lfbPtr != NULL && info.strideInBytes >= 640 * 2) {
        const uint8_t* row = (const uint8_t*)info.lfbPtr + (size_t)240 * (size_t)info.strideInBytes;
        px_draw_lk = ((const uint16_t*)row)[320];
        if (conf_rgb565_near(px_draw_lk, 255, 0, 255, 8)) {
          draw_lk_ok = 1;
        }
      }
      grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
    }

    if (draw_rr_ok || draw_lk_ok) {
      ctx->caps.lfb_read_region_ok = draw_rr_ok;
      ctx->caps.lfb_lock_read_ok   = draw_lk_ok;
      ctx->caps.lfb_readback_ok    = 1;
      conf_set_detail(ctx, "clear-only readback failed (0x%04x/0x%04x, deferred clear); post-draw readback OK (0x%04x/0x%04x)",
                      (unsigned)px_rr, (unsigned)px_lk, (unsigned)px_draw_rr, (unsigned)px_draw_lk);
      return ctx->strict ? CONF_FAIL : CONF_WARN;
    }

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

  /* Large negative bias (-1024) in 4.12 log W-buffer space scales W by
   * 2^(-1024/4096) (~0.841x) rather than subtracting 1024 linear W units;
   * near W=350 (Red) must still occlude far W=450 (Blue) under LEQUAL. */
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthBufferFunction(GR_CMP_LEQUAL);
  grDepthBiasLevel(-1024);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f / 350.0f, 255, 0, 0, 255);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f / 450.0f, 0, 0, 255, 255);
  conf_finish();
  {
    uint16_t px_log = 0;
    if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_log)) {
      grDepthBiasLevel(0);
      return CONF_FAIL;
    }
    grDepthBiasLevel(0);
    if (!conf_rgb565_near(px_neg, 0, 255, 0, 8) ||
        !conf_rgb565_near(px_pos, 0, 255, 0, 8) ||
        !conf_rgb565_near(px_log, 255, 0, 0, 8)) {
      conf_set_detail(ctx, "bias(-200)=0x%04x(green) bias(+200)=0x%04x(green) bias(-1024,W350v450)=0x%04x(red)",
                      (unsigned)px_neg, (unsigned)px_pos, (unsigned)px_log);
      return CONF_FAIL;
    }
  }
#if GLIDE_VERSION == 3
  /* Authentic 3dfx Glide 3.x (h3/h5 gglide.c) writes ((FxI16)level & 0xFFFF)
   * into the 16-bit signed zaColor bias register. Titles such as Slave Zero
   * zero-extend (FxI16)-1 to 65535 (0x0000FFFF); it must pull closer (-1),
   * NOT push to the far plane as +65535. Use W=40 (oow=0.025) so a 1-LSB
   * 4:12 shift is >= 2 LSBs even on 24-bit UNORM depth buffers. */
  {
    uint16_t px_u16 = 0;
    grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthBiasLevel(0);
    grConstantColorValue(0xFF0000FFu);
    conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.025f, 0, 0, 255, 255);
    grDepthBiasLevel(65535);
    grConstantColorValue(0xFF00FF00u);
    conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.025f, 0, 255, 0, 255);
    conf_finish();
    grDepthBiasLevel(0);
    if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_u16)) return CONF_FAIL;
    if (!conf_rgb565_near(px_u16, 0, 255, 0, 8)) {
      conf_set_detail(ctx, "bias(65535 / 0xFFFF)=0x%04x (expected green via signed 16-bit -1)",
                      (unsigned)px_u16);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "negative bias pulls closer, positive pushes farther, -1024 log-W & 0xFFFF->-1 ok");
#else
  conf_set_detail(ctx, "negative bias pulls closer, positive pushes farther, -1024 log-W preserves order");
#endif
  return CONF_PASS;
}

/* 10b. W-buffer 4:12 integer bias parity with GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS */
static ConfStatus test_depth_wbuffer_compare_to_bias(ConfContext* ctx) {
  uint16_t px_protected = 0, px_outside = 0, px_unlocked = 0;

#if GLIDE_VERSION == 2
  if (!G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    conf_set_detail(ctx, "grDepthBiasLevel not exported");
    return CONF_SKIP;
  }
#endif

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* 1. Stamp Red HUD quad with WBUFFER, ALWAYS, oow=1.0 (W=1.0 -> raw16=0),
   * bias=+1 -> stored 16-bit W-buffer value == 1. */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);
  grDepthBiasLevel(1);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 1.0f, 255, 0, 0, 255);

  /* 2. Draw Green 3D scene quad using WBUFFER_COMPARE_TO_BIAS + NOTEQUAL +
   * bias=1 spanning both the protected HUD box [100..200] and cleared [200..260]. */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS);
  grDepthBufferFunction(GR_CMP_NOTEQUAL);
  grDepthMask(FXTRUE);
  grDepthBiasLevel(1);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(100.0f, 100.0f, 260.0f, 200.0f, 0.0f, 0.01f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_protected) ||
      !conf_read_backbuffer_pixel(ctx, 230, 150, &px_outside)) {
    grDepthBiasLevel(0);
    return CONF_FAIL;
  }

  /* 3. Unlock HUD pixels with WBUFFER + ALWAYS + oow=0.5 (W=2.0 -> raw16=4096),
   * then overwrite with Blue under WBUFFER_COMPARE_TO_BIAS + NOTEQUAL + bias=1. */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);
  grDepthBiasLevel(0);
  grConstantColorValue(0xFF000000u);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.5f, 0, 0, 0, 255);

  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS);
  grDepthBufferFunction(GR_CMP_NOTEQUAL);
  grDepthBiasLevel(1);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.01f, 0, 0, 255, 255);
  conf_finish();
  grDepthBiasLevel(0);

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_unlocked)) {
    return CONF_FAIL;
  }

  if (!conf_rgb565_near(px_protected, 255, 0, 0, 8) ||
      !conf_rgb565_near(px_outside, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_unlocked, 0, 0, 255, 8)) {
    conf_set_detail(ctx, "protected=0x%04x(red) outside=0x%04x(green) unlocked=0x%04x(blue)",
                    (unsigned)px_protected, (unsigned)px_outside,
                    (unsigned)px_unlocked);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "WBUFFER oow=1.0+bias=1 matched COMPARE_TO_BIAS NOTEQUAL bias=1 and unlocked via oow=0.5");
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

/* 12b. Exhaustive grDepthBufferFunction coverage for all 8 GrCmpFnc_t modes (0x0..0x7) */
static ConfStatus test_depth_compare_all(ConfContext* ctx) {
  static const GrCmpFnc_t cmps[8] = {
    GR_CMP_NEVER, GR_CMP_LESS, GR_CMP_EQUAL, GR_CMP_LEQUAL,
    GR_CMP_GREATER, GR_CMP_NOTEQUAL, GR_CMP_GEQUAL, GR_CMP_ALWAYS
  };
  static const int truth[8][3] = {
    { 0, 0, 0 }, /* NEVER */
    { 1, 0, 0 }, /* LESS */
    { 0, 1, 0 }, /* EQUAL */
    { 1, 1, 0 }, /* LEQUAL */
    { 0, 0, 1 }, /* GREATER */
    { 1, 0, 1 }, /* NOTEQUAL */
    { 0, 1, 1 }, /* GEQUAL */
    { 1, 1, 1 }  /* ALWAYS */
  };
  static const char* const names[8] = {
    "NEVER", "LESS", "EQUAL", "LEQUAL", "GREATER", "NOTEQUAL", "GEQUAL", "ALWAYS"
  };
  static const float test_oow[3] = { 1.0f / 8.0f, 1.0f / 16.0f, 1.0f / 32.0f };
  int i, j;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Stamp Red background at W=16.0 across the entire test grid */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(10.0f, 10.0f, 620.0f, 320.0f, 0.0f, 1.0f / 16.0f, 255, 0, 0, 255);

  /* Keep stored W=16.0 intact while probing < (W=8), == (W=16), > (W=32) for all 8 ops */
  grDepthMask(FXFALSE);
  grConstantColorValue(0xFF00FF00u);
  for (i = 0; i < 8; ++i) {
    float xbase = 20.0f + (float)((i % 4) * 140);
    float ybase = 20.0f + (float)((i / 4) * 120);
    GrCmpFnc_t sentinel = (cmps[i] == GR_CMP_NEVER) ? GR_CMP_ALWAYS : GR_CMP_NEVER;
    grDepthBufferFunction(sentinel);
    grDepthBufferFunction(cmps[i]);
    for (j = 0; j < 3; ++j) {
      float x0 = xbase + (float)(j * 40);
      conf_draw_quad(x0, ybase, x0 + 32.0f, ybase + 32.0f, 0.0f, test_oow[j],
                     0, 255, 0, 255);
    }
  }
  conf_finish();

  for (i = 0; i < 8; ++i) {
    int xbase = 20 + (i % 4) * 140;
    int ybase = 20 + (i / 4) * 120;
    for (j = 0; j < 3; ++j) {
      uint16_t px = 0;
      if (!conf_read_backbuffer_pixel(ctx, xbase + j * 40 + 16, ybase + 16, &px)) {
        return CONF_FAIL;
      }
      conf_sig_mix_u32(ctx, (uint32_t)px);
      if (truth[i][j]) {
        if (!conf_rgb565_near(px, 0, 255, 0, 12)) {
          conf_set_detail(ctx, "depth %s case %d(<,==,>) got 0x%04x expected Green(pass)",
                          names[i], j, (unsigned)px);
          return CONF_FAIL;
        }
      } else {
        if (!conf_rgb565_near(px, 255, 0, 0, 12)) {
          conf_set_detail(ctx, "depth %s case %d(<,==,>) got 0x%04x expected Red(reject)",
                          names[i], j, (unsigned)px);
          return CONF_FAIL;
        }
      }
    }
  }
  conf_set_detail(ctx, "all 8 grDepthBufferFunction comparators (24 <,==,> cases) verified");
  return CONF_PASS;
}

/* 12c. Exhaustive grAlphaTestFunction coverage for all 8 GrCmpFnc_t modes (0x0..0x7) */
static ConfStatus test_alpha_test_compare_all(ConfContext* ctx) {
  static const GrCmpFnc_t cmps[8] = {
    GR_CMP_NEVER, GR_CMP_LESS, GR_CMP_EQUAL, GR_CMP_LEQUAL,
    GR_CMP_GREATER, GR_CMP_NOTEQUAL, GR_CMP_GEQUAL, GR_CMP_ALWAYS
  };
  static const int truth[8][3] = {
    { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 },
    { 0, 0, 1 }, { 1, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 }
  };
  static const char* const names[8] = {
    "NEVER", "LESS", "EQUAL", "LEQUAL", "GREATER", "NOTEQUAL", "GEQUAL", "ALWAYS"
  };
  static const uint32_t test_cc[3] = { 0x4000FF00u, 0x8000FF00u, 0xC000FF00u };
  static const float test_a[3] = { 64.0f, 128.0f, 192.0f };
  int i, j;

  conf_reset_render_state(ctx);
  grBufferClear(0x00FF0000u, 0, GR_WDEPTHVALUE_FARTHEST); /* Red background */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaTestReferenceValue(128);

  for (i = 0; i < 8; ++i) {
    float xbase = 20.0f + (float)((i % 4) * 140);
    float ybase = 20.0f + (float)((i / 4) * 120);
    GrCmpFnc_t sentinel = (cmps[i] == GR_CMP_NEVER) ? GR_CMP_ALWAYS : GR_CMP_NEVER;
    grAlphaTestFunction(sentinel);
    grAlphaTestFunction(cmps[i]);
    for (j = 0; j < 3; ++j) {
      float x0 = xbase + (float)(j * 40);
      grConstantColorValue(test_cc[j]);
      conf_draw_quad(x0, ybase, x0 + 32.0f, ybase + 32.0f, 0.0f, 1.0f,
                     0, 255, 0, test_a[j]);
    }
  }
  conf_finish();

  for (i = 0; i < 8; ++i) {
    int xbase = 20 + (i % 4) * 140;
    int ybase = 20 + (i / 4) * 120;
    for (j = 0; j < 3; ++j) {
      uint16_t px = 0;
      if (!conf_read_backbuffer_pixel(ctx, xbase + j * 40 + 16, ybase + 16, &px)) {
        return CONF_FAIL;
      }
      conf_sig_mix_u32(ctx, (uint32_t)px);
      if (truth[i][j]) {
        if (!conf_rgb565_near(px, 0, 255, 0, 12)) {
          conf_set_detail(ctx, "alpha %s case %d(<,==,>) got 0x%04x expected Green(pass)",
                          names[i], j, (unsigned)px);
          return CONF_FAIL;
        }
      } else {
        if (!conf_rgb565_near(px, 255, 0, 0, 12)) {
          conf_set_detail(ctx, "alpha %s case %d(<,==,>) got 0x%04x expected Red(reject)",
                          names[i], j, (unsigned)px);
          return CONF_FAIL;
        }
      }
    }
  }
  conf_set_detail(ctx, "all 8 grAlphaTestFunction comparators (24 <,==,> cases) verified");
  return CONF_PASS;
}

/* 12d. Exhaustive grAlphaBlendFunction RGB source & dest factor matrix (12 factors) */
static ConfStatus test_alpha_blend_matrix(ConfContext* ctx) {
  static const GrAlphaBlendFnc_t sf_list[6] = {
    GR_BLEND_ZERO, GR_BLEND_SRC_ALPHA, GR_BLEND_DST_COLOR,
    GR_BLEND_ONE, GR_BLEND_ONE_MINUS_SRC_ALPHA, GR_BLEND_ONE_MINUS_DST_COLOR
  };
  static const GrAlphaBlendFnc_t df_list[6] = {
    GR_BLEND_ZERO, GR_BLEND_SRC_ALPHA, GR_BLEND_SRC_COLOR,
    GR_BLEND_ONE, GR_BLEND_ONE_MINUS_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_COLOR
  };
  static const char* const sf_names[6] = {
    "SF_ZERO", "SF_SRC_A", "SF_DST_C", "SF_ONE", "SF_1-SRC_A", "SF_1-DST_C"
  };
  static const char* const df_names[6] = {
    "DF_ZERO", "DF_SRC_A", "DF_SRC_C", "DF_ONE", "DF_1-SRC_A", "DF_1-SRC_C"
  };
  /* Background dst = (192, 128, 64), Foreground src = (200, 100, 200), src_a = 192 (0.753) */
  static const uint8_t exp_sf[6][3] = {
    {   0,   0,   0 }, /* ZERO */
    { 151,  75, 151 }, /* SRC_ALPHA * src */
    { 151,  50,  50 }, /* DST_COLOR * src */
    { 200, 100, 200 }, /* ONE * src */
    {  49,  25,  49 }, /* (1 - SRC_ALPHA) * src */
    {  49,  50, 150 }  /* (1 - DST_COLOR) * src */
  };
  static const uint8_t exp_df[6][3] = {
    {   0,   0,   0 }, /* ZERO */
    { 145,  96,  48 }, /* SRC_ALPHA * dst */
    { 151,  50,  50 }, /* SRC_COLOR * dst */
    { 192, 128,  64 }, /* ONE * dst */
    {  47,  32,  16 }, /* (1 - SRC_ALPHA) * dst */
    {  41,  78,  14 }  /* (1 - SRC_COLOR) * dst */
  };
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x00C08040u, 0, GR_WDEPTHVALUE_FARTHEST); /* dst = (192, 128, 64) */
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grConstantColorValue(0xC0C864C8u); /* A=192, src=(200, 100, 200) */

  /* Row 0: 6 source factors with rgb_df = GR_BLEND_ZERO */
  for (i = 0; i < 6; ++i) {
    float x0 = 20.0f + (float)(i * 80);
    GrAlphaBlendFnc_t sent = (sf_list[i] == GR_BLEND_ZERO) ? GR_BLEND_ONE : GR_BLEND_ZERO;
    grAlphaBlendFunction(sent, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    grAlphaBlendFunction(sf_list[i], GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    conf_draw_quad(x0, 20.0f, x0 + 60.0f, 80.0f, 0.0f, 1.0f, 200, 100, 200, 192);
  }

  /* Row 1: 6 dest factors with rgb_sf = GR_BLEND_ZERO */
  for (i = 0; i < 6; ++i) {
    float x0 = 20.0f + (float)(i * 80);
    GrAlphaBlendFnc_t sent = (df_list[i] == GR_BLEND_ZERO) ? GR_BLEND_ONE : GR_BLEND_ZERO;
    grAlphaBlendFunction(GR_BLEND_ZERO, sent, GR_BLEND_ONE, GR_BLEND_ZERO);
    grAlphaBlendFunction(GR_BLEND_ZERO, df_list[i], GR_BLEND_ONE, GR_BLEND_ZERO);
    conf_draw_quad(x0, 120.0f, x0 + 60.0f, 180.0f, 0.0f, 1.0f, 200, 100, 200, 192);
  }
  conf_finish();

  for (i = 0; i < 6; ++i) {
    uint16_t px = 0;
    if (!conf_read_backbuffer_pixel(ctx, 20 + i * 80 + 30, 50, &px)) return CONF_FAIL;
    conf_sig_mix_u32(ctx, (uint32_t)px);
    if (!conf_rgb565_near(px, exp_sf[i][0], exp_sf[i][1], exp_sf[i][2], 22)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px, &r, &g, &b);
      conf_set_detail(ctx, "%s=(%u,%u,%u) expected (%u,%u,%u)",
                      sf_names[i], r, g, b, exp_sf[i][0], exp_sf[i][1], exp_sf[i][2]);
      return CONF_FAIL;
    }
  }
  for (i = 0; i < 6; ++i) {
    uint16_t px = 0;
    if (!conf_read_backbuffer_pixel(ctx, 20 + i * 80 + 30, 150, &px)) return CONF_FAIL;
    conf_sig_mix_u32(ctx, (uint32_t)px);
    if (!conf_rgb565_near(px, exp_df[i][0], exp_df[i][1], exp_df[i][2], 22)) {
      uint8_t r, g, b;
      conf_unpack_rgb565(px, &r, &g, &b);
      conf_set_detail(ctx, "%s=(%u,%u,%u) expected (%u,%u,%u)",
                      df_names[i], r, g, b, exp_df[i][0], exp_df[i][1], exp_df[i][2]);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "all 6 RGB source & 6 RGB dest blend factors verified");
  return CONF_PASS;
}

/* 12e. Exhaustive grDepthBufferMode coverage for all 5 GrDepthBufferMode_t enums (0x0..0x4) */
static ConfStatus test_depth_modes_all(ConfContext* ctx) {
  uint16_t px_dis = 0, px_zp = 0, px_zr = 0, px_wp = 0, px_wr = 0;
  uint16_t px_zbp = 0, px_zbr = 0, px_wbp = 0, px_wbr = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* 0: DISABLE (after WBUFFER + NEVER sentinel) -> Red passes */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_NEVER);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(20, 20, 64, 64, 0.0f, 1.0f, 255, 0, 0, 255);

  /* 1: ZBUFFER (stamp Red at ooz=32768; GREATER passes 49152, rejects 16384) */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthMask(FXTRUE);
  grDepthBiasLevel(0);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(80, 20, 170, 64, 32768.0f, 1.0f, 255, 0, 0, 255);
  grDepthBufferFunction(GR_CMP_GREATER);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(80, 20, 120, 64, 49152.0f, 1.0f, 0, 255, 0, 255);  /* pass */
  conf_draw_quad(130, 20, 170, 64, 16384.0f, 1.0f, 0, 255, 0, 255); /* reject */

  /* 2: WBUFFER (stamp Red at W=16; LESS passes W=8, rejects W=32) */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(190, 20, 280, 64, 0.0f, 1.0f / 16.0f, 255, 0, 0, 255);
  grDepthBufferFunction(GR_CMP_LESS);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(190, 20, 230, 64, 0.0f, 1.0f / 8.0f,  0, 255, 0, 255); /* pass */
  conf_draw_quad(240, 20, 280, 64, 0.0f, 1.0f / 32.0f, 0, 255, 0, 255); /* reject */

  /* 3: ZBUFFER_COMPARE_TO_BIAS (stamp Red at ooz=10000; LESS compares bias vs 10000) */
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthBiasLevel(0);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(20, 90, 110, 134, 10000.0f, 1.0f, 255, 0, 0, 255);
  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS);
  grDepthBufferFunction(GR_CMP_LESS);
  grConstantColorValue(0xFF00FF00u);
  grDepthBiasLevel(5000);  /* 5000 < 10000 -> pass */
  conf_draw_quad(20, 90, 60, 134, 40000.0f, 1.0f, 0, 255, 0, 255);
  grDepthBiasLevel(20000); /* 20000 < 10000 -> reject */
  conf_draw_quad(70, 90, 110, 134, 1000.0f, 1.0f, 0, 255, 0, 255);

  /* 4: WBUFFER_COMPARE_TO_BIAS (stamp Red at W=16 -> raw16=16384; LESS compares bias vs 16384) */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grDepthBiasLevel(0);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(130, 90, 220, 134, 0.0f, 1.0f / 16.0f, 255, 0, 0, 255);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS);
  grDepthBufferFunction(GR_CMP_LESS);
  grConstantColorValue(0xFF00FF00u);
  grDepthBiasLevel(8000);  /* 8000 < 16384 -> pass */
  conf_draw_quad(130, 90, 170, 134, 0.0f, 1.0f / 64.0f, 0, 255, 0, 255);
  grDepthBiasLevel(24000); /* 24000 < 16384 -> reject */
  conf_draw_quad(180, 90, 220, 134, 0.0f, 1.0f / 2.0f,  0, 255, 0, 255);
  grDepthBiasLevel(0);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  42,  42, &px_dis) ||
      !conf_read_backbuffer_pixel(ctx, 100,  42, &px_zp)  ||
      !conf_read_backbuffer_pixel(ctx, 150,  42, &px_zr)  ||
      !conf_read_backbuffer_pixel(ctx, 210,  42, &px_wp)  ||
      !conf_read_backbuffer_pixel(ctx, 260,  42, &px_wr)  ||
      !conf_read_backbuffer_pixel(ctx,  40, 112, &px_zbp) ||
      !conf_read_backbuffer_pixel(ctx,  90, 112, &px_zbr) ||
      !conf_read_backbuffer_pixel(ctx, 150, 112, &px_wbp) ||
      !conf_read_backbuffer_pixel(ctx, 200, 112, &px_wbr)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_dis, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_zp,    0, 255, 0, 12) ||
      !conf_rgb565_near(px_zr,  255, 0, 0, 12) ||
      !conf_rgb565_near(px_wp,    0, 255, 0, 12) ||
      !conf_rgb565_near(px_wr,  255, 0, 0, 12) ||
      !conf_rgb565_near(px_zbp,   0, 255, 0, 12) ||
      !conf_rgb565_near(px_zbr, 255, 0, 0, 12) ||
      !conf_rgb565_near(px_wbp,   0, 255, 0, 12) ||
      !conf_rgb565_near(px_wbr, 255, 0, 0, 12)) {
    conf_set_detail(ctx, "DIS=0x%04x Z=%04x/%04x W=%04x/%04x ZB=%04x/%04x WB=%04x/%04x",
                    (unsigned)px_dis, (unsigned)px_zp, (unsigned)px_zr,
                    (unsigned)px_wp, (unsigned)px_wr, (unsigned)px_zbp,
                    (unsigned)px_zbr, (unsigned)px_wbp, (unsigned)px_wbr);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "all 5 grDepthBufferMode modes (0x0..0x4) verified");
  return CONF_PASS;
}

/* 12f. grAlphaBlendFunction GR_BLEND_PREFOG_COLOR (0xf dest factor with active fog) */
static ConfStatus test_alpha_blend_prefog(ConfContext* ctx) {
  GrFog_t ft[CONF_FOG_TABLE_SIZE];
  uint16_t px = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x00C8C8C8u, 0, GR_WDEPTHVALUE_FARTHEST); /* dst = (200, 200, 200) */
  for (i = 0; i < CONF_FOG_TABLE_SIZE; ++i) ft[i] = 255; /* 100% fog */
  grFogTable(ft);
  grFogColorValue(0x00000064u); /* C_postfog = (0, 0, 100) */
  grFogMode(CONF_FOG_WITH_TABLE);
  grConstantColorValue(0xFF804000u); /* C_prefog = (128, 64, 0) */

  /* out = 1 * C_postfog + C_prefog * C_dst = (0,0,100) + (100,50,0) = (100,50,100) */
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_PREFOG_COLOR, GR_BLEND_ONE, GR_BLEND_ZERO);
  conf_draw_quad(40, 40, 120, 120, 0.0f, 1.0f / 32.0f, 128, 64, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 80, 80, &px)) return CONF_FAIL;
  conf_sig_mix_u32(ctx, (uint32_t)px);
  if (!conf_rgb565_near(px, 100, 50, 100, 22)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px, &r, &g, &b);
    conf_set_detail(ctx, "PREFOG_COLOR=(%u,%u,%u) expected (100,50,100)", r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_BLEND_PREFOG_COLOR (postfog + prefog*dst) verified");
  return CONF_PASS;
}

/* 12g. Pipeline ordering: alpha-test & chromakey discards must NOT write depth */
static ConfStatus test_pipeline_discard_before_depth(ConfContext* ctx) {
  uint16_t px_a = 0, px_ck = 0;

  conf_reset_render_state(ctx);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Probe A: Alpha-rejected NEAR quad (W=2) followed by opaque FAR quad (W=16) */
  grAlphaTestFunction(GR_CMP_GREATER);
  grAlphaTestReferenceValue(128);
  grConstantColorValue(0x40FF0000u); /* A=64 -> rejected */
  conf_draw_quad(20, 20, 80, 80, 0.0f, 1.0f / 2.0f, 255, 0, 0, 64);

  grAlphaTestFunction(GR_CMP_ALWAYS);
  grConstantColorValue(0xFF00FF00u); /* Green at W=16 -> must pass */
  conf_draw_quad(20, 20, 80, 80, 0.0f, 1.0f / 16.0f, 0, 255, 0, 255);

  /* Probe B: Chromakey-rejected NEAR quad (W=2) followed by opaque FAR quad (W=16) */
  grChromakeyValue(0x00FF00FFu);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  grConstantColorValue(0xFFFF00FFu); /* Magenta -> rejected */
  conf_draw_quad(100, 20, 160, 80, 0.0f, 1.0f / 2.0f, 255, 0, 255, 255);

  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grConstantColorValue(0xFF0000FFu); /* Blue at W=16 -> must pass */
  conf_draw_quad(100, 20, 160, 80, 0.0f, 1.0f / 16.0f, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_a) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_ck)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_a,  0, 255,   0, 12) ||
      !conf_rgb565_near(px_ck, 0,   0, 255, 12)) {
    conf_set_detail(ctx, "alphaDiscard=0x%04x(G) chromaDiscard=0x%04x(B)",
                    (unsigned)px_a, (unsigned)px_ck);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "alpha-test & chromakey discards do not pollute depth buffer");
  return CONF_PASS;
}

/* 12h. GR_ORIGIN_LOWER_LEFT + grClipWindow scissored clear + grCullMode interaction */
static ConfStatus test_raster_origin_cull_clip(ConfContext* ctx) {
  ConfVertex a, b, c;
  uint16_t px_in = 0, px_out = 0, px_cw = 0, px_ccw = 0;

  conf_reset_render_state(ctx);
  grSstOrigin(GR_ORIGIN_LOWER_LEFT);
  grClipWindow(0, 0, 640, 480);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Lower-left clip [100,200) x [40,120) corresponds to upper-left y=[360,440) */
  grClipWindow(100, 40, 200, 120);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST);
  grClipWindow(0, 0, 640, 480);

  /* Under GR_ORIGIN_LOWER_LEFT, test GR_CULL_NEGATIVE:
   * Signed area = (x1-x0)*(y2-y0) - (y1-y0)*(x2-x0) in active origin coords.
   * Tri1 (250,40)-(350,40)-(300,140): area = 100*100 = +10000 (passes)
   * Tri2 (400,40)-(450,140)-(500,40): area = 50*0 - 100*100 = -10000 (culled) */
  grCullMode(GR_CULL_NEGATIVE);
  grConstantColorValue(0xFF00FF00u);
  conf_set_vert(&a, 250,  40, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 350,  40, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 300, 140, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);

  grConstantColorValue(0xFFFF0000u);
  conf_set_vert(&a, 400,  40, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 450, 140, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c, 500,  40, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&a, &b, &c);
  conf_finish();

  /* Restore UPPER_LEFT before upper-left LFB readback */
  grSstOrigin(GR_ORIGIN_UPPER_LEFT);

  if (!conf_read_backbuffer_pixel(ctx, 150, 400, &px_in)  ||
      !conf_read_backbuffer_pixel(ctx, 150,  80, &px_out) ||
      !conf_read_backbuffer_pixel(ctx, 300, 400, &px_ccw) ||
      !conf_read_backbuffer_pixel(ctx, 450, 400, &px_cw)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in,  0,   0, 255, 12) ||
      !conf_rgb565_near(px_out, 0,   0,   0, 12) ||
      !conf_rgb565_near(px_ccw, 0, 255,   0, 12) ||
      !conf_rgb565_near(px_cw,  0,   0,   0, 12)) {
    conf_set_detail(ctx, "clipIn=0x%04x(B) clipOut=0x%04x(K) posArea=0x%04x(G) negArea=0x%04x(K)",
                    (unsigned)px_in, (unsigned)px_out,
                    (unsigned)px_ccw, (unsigned)px_cw);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_ORIGIN_LOWER_LEFT clip-clear & GR_CULL_NEGATIVE verified");
  return CONF_PASS;
}

/* 12i. grBufferClear obeys grDepthMask(FXFALSE) (must not overwrite depth buffer) */
static ConfStatus test_depth_clear_respects_depthmask(ConfContext* ctx) {
  uint16_t px_protected = 0, px_cleared = 0;

  conf_reset_render_state(ctx);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Stamp near W=4.0 across [40..120) x [40..100) */
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(40, 40, 120, 100, 0.0f, 1.0f / 4.0f, 255, 0, 0, 255);

  /* Disable depth writes and clear color+depth: depth=4.0 MUST survive! */
  grDepthMask(FXFALSE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Draw farther Green quad (W=16.0) with LESS:
   * - inside [40..120): W=16 < W=4 is FALSE -> stays Black!
   * - outside [120..180): depth is still FARTHEST -> passes (Green)! */
  grDepthBufferFunction(GR_CMP_LESS);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(40, 40, 180, 100, 0.0f, 1.0f / 16.0f, 0, 255, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  80, 70, &px_protected) ||
      !conf_read_backbuffer_pixel(ctx, 150, 70, &px_cleared)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_protected, 0,   0, 0, 12) ||
      !conf_rgb565_near(px_cleared,   0, 255, 0, 12)) {
    conf_set_detail(ctx, "protected=0x%04x(K) outside=0x%04x(G)",
                    (unsigned)px_protected, (unsigned)px_cleared);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grBufferClear preserved depth buffer under grDepthMask(FXFALSE)");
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

/* 17. GR_DITHER_DISABLE vs GR_DITHER_4x4 ordered dithering */
static ConfStatus test_raster_dither_modes(ConfContext* ctx) {
  uint16_t patch_off[16 * 16];
  uint16_t patch_on[16 * 16];
  int i;
  int uniq_off = 0, uniq_on = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Color (132, 130, 132) falls between RGB565 quantization steps */
  grConstantColorValue(0xFF848284u);
  grDitherMode(GR_DITHER_DISABLE);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 132, 130, 132, 255);

  grDitherMode(GR_DITHER_4x4);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 132, 130, 132, 255);
  conf_finish();

  if (!conf_read_backbuffer_rect(ctx,  40, 40, 16, 16, patch_off) ||
      !conf_read_backbuffer_rect(ctx, 120, 40, 16, 16, patch_on)) {
    return CONF_FAIL;
  }

  for (i = 1; i < 256; ++i) {
    if (patch_off[i] != patch_off[0]) uniq_off++;
    if (patch_on[i] != patch_on[0]) uniq_on++;
  }
  conf_sig_mix_u32(ctx, (uint32_t)(uniq_off * 1000 + uniq_on));

  if (!conf_rgb565_near(patch_off[0], 132, 130, 132, 10) ||
      !conf_rgb565_near(patch_on[0], 132, 130, 132, 16)) {
    conf_set_detail(ctx, "mid-tone color off=0x%04x on=0x%04x expected ~(132,130,132)",
                    (unsigned)patch_off[0], (unsigned)patch_on[0]);
    return CONF_FAIL;
  }
  if (uniq_off > 0) {
    conf_set_detail(ctx, "GR_DITHER_DISABLE had spatial variance (%d/255 diffs)", uniq_off);
    return CONF_FAIL;
  }
  if (uniq_on == 0) {
    conf_set_detail(ctx, "GR_DITHER_4x4 uniform (pure 32-bit presentation without 16-bit Bayer matrix)");
    return CONF_WARN;
  }
  conf_set_detail(ctx, "DITHER_DISABLE=uniform DITHER_4x4=%d/255 dithered diffs", uniq_on);
  return CONF_PASS;
}

/* 18. Indexed polygons (G2 grDrawPolygon) / Triangle strips & fans (G3) */
static ConfStatus test_raster_indexed_polygon_and_strips(ConfContext* ctx) {
#if GLIDE_VERSION == 3
  static ConfVertex strip_v[4];
  static ConfVertex fan_v[4];
  uint16_t px_s1 = 0, px_s2 = 0, px_f1 = 0, px_f2 = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* Triangle strip quad (20..120, 20..120) Green */
  conf_set_vert(&strip_v[0],  20,  20, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&strip_v[1], 120,  20, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&strip_v[2],  20, 120, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&strip_v[3], 120, 120, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawVertexArrayContiguous(GR_TRIANGLE_STRIP, 4, strip_v, (FxU32)sizeof(ConfVertex));

  /* Triangle fan quad (160..260, 20..120) Cyan */
  conf_set_vert(&fan_v[0], 160,  20, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&fan_v[1], 260,  20, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&fan_v[2], 260, 120, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&fan_v[3], 160, 120, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, fan_v, (FxU32)sizeof(ConfVertex));
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  40,  40, &px_s1) ||
      !conf_read_backbuffer_pixel(ctx, 100, 100, &px_s2) ||
      !conf_read_backbuffer_pixel(ctx, 180,  40, &px_f1) ||
      !conf_read_backbuffer_pixel(ctx, 240, 100, &px_f2)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_s1, 0, 255, 0,   8) ||
      !conf_rgb565_near(px_s2, 0, 255, 0,   8) ||
      !conf_rgb565_near(px_f1, 0, 255, 255, 8) ||
      !conf_rgb565_near(px_f2, 0, 255, 255, 8)) {
    conf_set_detail(ctx, "STRIP=(0x%04x,0x%04x) FAN=(0x%04x,0x%04x)",
                    (unsigned)px_s1, (unsigned)px_s2, (unsigned)px_f1, (unsigned)px_f2);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_TRIANGLE_STRIP & GR_TRIANGLE_FAN verified");
  return CONF_PASS;
#else
  ConfVertex vlist[5];
  static const int ilist[4] = { 4, 2, 0, 3 };
  uint16_t px_in = 0, px_out = 0;

  if (!G2_HAS_OPTIONAL_FUNC(grDrawPolygon)) {
    conf_set_detail(ctx, "grDrawPolygon not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF80u);

  /* Populate out-of-order array so wrong sequential fetch would miss */
  conf_set_vert(&vlist[0], 160, 160, 0, 1.0f, 0, 255, 128, 255, 0, 0, 0, 0); /* BR */
  conf_set_vert(&vlist[1], 500, 400, 0, 1.0f, 0, 255, 128, 255, 0, 0, 0, 0); /* Unused decoy */
  conf_set_vert(&vlist[2], 160,  40, 0, 1.0f, 0, 255, 128, 255, 0, 0, 0, 0); /* TR */
  conf_set_vert(&vlist[3],  40, 160, 0, 1.0f, 0, 255, 128, 255, 0, 0, 0, 0); /* BL */
  conf_set_vert(&vlist[4],  40,  40, 0, 1.0f, 0, 255, 128, 255, 0, 0, 0, 0); /* TL */
  grDrawPolygon(4, ilist, vlist);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 100, 100, &px_in) ||
      !conf_read_backbuffer_pixel(ctx, 400, 350, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 128, 10) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "grDrawPolygon in=0x%04x out=0x%04x", (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grDrawPolygon non-sequential indexed quad verified");
  return CONF_PASS;
#endif
}

#if GLIDE_VERSION == 2
/* 19. Antialiased triangle & line primitives (G2) */
static ConfStatus test_raster_aa_primitives(ConfContext* ctx) {
  ConfVertex a, b, c, l1, l2;
  uint16_t patch[32 * 32];
  uint16_t px_tri = 0;
  int i, line_hits = 0;

  if (!G2_HAS_OPTIONAL_FUNC(grAADrawTriangle) ||
      !G2_HAS_OPTIONAL_FUNC(grAADrawLine)) {
    conf_set_detail(ctx, "grAADrawTriangle/Line not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grConstantColorValue(0xFFFF8000u);

  conf_set_vert(&a, 100, 40,  0, 1.0f, 255, 128, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 180, 160, 0, 1.0f, 255, 128, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&c,  40, 160, 0, 1.0f, 255, 128, 0, 255, 0, 0, 0, 0);
  grAADrawTriangle(&a, &b, &c, FXTRUE, FXTRUE, FXTRUE);

  grConstantColorValue(0xFF00FFFFu);
  conf_set_vert(&l1, 220,  60, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&l2, 240,  60, 0, 1.0f, 0, 255, 255, 255, 0, 0, 0, 0);
  grAADrawLine(&l1, &l2);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 100, 120, &px_tri) ||
      !conf_read_backbuffer_rect(ctx, 215, 50, 32, 20, patch)) {
    return CONF_FAIL;
  }
  for (i = 0; i < 32 * 20; ++i) {
    uint8_t r, g, bl;
    conf_unpack_rgb565(patch[i], &r, &g, &bl);
    if (g > 100 || bl > 100) line_hits++;
  }
  if (!conf_rgb565_near(px_tri, 255, 128, 0, 16) || line_hits == 0) {
    conf_set_detail(ctx, "AA tri=0x%04x line_hits=%d", (unsigned)px_tri, line_hits);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grAADrawTriangle interior & grAADrawLine(%d hits) verified", line_hits);
  return CONF_PASS;
}
#else
/* 19. Glide 3.x stipple pattern */
static ConfStatus test_raster_stipple_pattern(ConfContext* ctx) {
  typedef void (FX_CALL *pfn_StippleMode)(GrStippleMode_t);
  typedef void (FX_CALL *pfn_StipplePattern)(GrStipplePattern_t);
  pfn_StippleMode fn_mode = NULL;
  pfn_StipplePattern fn_pat = NULL;
  uint16_t patch[16 * 16];
  int i, lit = 0, unlit = 0;

#if defined(_WIN32)
  {
    HMODULE mod = GetModuleHandleA("glide3x.dll");
    if (mod) {
      FARPROC p_mode = GetProcAddress(mod, "_grStippleMode@4");
      FARPROC p_pat  = GetProcAddress(mod, "_grStipplePattern@4");
      if (!p_mode) p_mode = GetProcAddress(mod, "grStippleMode");
      if (!p_pat)  p_pat  = GetProcAddress(mod, "grStipplePattern");
      if (p_mode) memcpy(&fn_mode, &p_mode, sizeof(fn_mode));
      if (p_pat)  memcpy(&fn_pat,  &p_pat,  sizeof(fn_pat));
    }
    if (!fn_mode || !fn_pat) {
      conf_set_detail(ctx, "grStippleMode/grStipplePattern not exported");
      return CONF_SKIP;
    }
  }
#else
  {
    void* sym_mode = dlsym(RTLD_DEFAULT, "grStippleMode");
    void* sym_pat  = dlsym(RTLD_DEFAULT, "grStipplePattern");
    if (sym_mode) memcpy(&fn_mode, &sym_mode, sizeof(fn_mode));
    if (sym_pat)  memcpy(&fn_pat,  &sym_pat,  sizeof(fn_pat));
    if (!fn_mode || !fn_pat) {
      conf_set_detail(ctx, "grStippleMode/grStipplePattern not exported");
      return CONF_SKIP;
    }
  }
#endif

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFFFFFFu);
  fn_pat(0xAAAA5555u);
  fn_mode(GR_STIPPLE_PATTERN);
  conf_draw_quad(100, 100, 200, 200, 0, 1.0f, 255, 255, 255, 255);
  fn_mode(GR_STIPPLE_DISABLE);
  conf_finish();

  if (!conf_read_backbuffer_rect(ctx, 120, 120, 16, 16, patch)) return CONF_FAIL;
  for (i = 0; i < 256; ++i) {
    if (patch[i] == 0u) unlit++;
    else if (conf_rgb565_near(patch[i], 255, 255, 255, 10)) lit++;
  }
  conf_sig_mix_u32(ctx, (uint32_t)(lit * 1000 + unlit));
  if (lit < 96 || unlit < 96) {
    conf_set_detail(ctx, "stipple 0xAAAA5555 gave lit=%d unlit=%d (expected ~128/128)", lit, unlit);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_STIPPLE_PATTERN lit=%d unlit=%d / 256 verified", lit, unlit);
  return CONF_PASS;
}

/* 20. Glide 3.x GR_CLIP_COORDS + grViewport + grDepthRange */
static ConfStatus test_raster_clip_coords_viewport(ConfContext* ctx) {
  static ConfVertex q[4];
  uint16_t px_in = 0, px_out = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);

  /* Per 3dfx cvg/glide3/tests/test32.c:398-403, GR_CLIP_COORDS expects homogeneous
   * W via GR_PARAM_W (and GR_PARAM_Q disabled) rather than 1/w via GR_PARAM_Q. */
  grVertexLayout(GR_PARAM_Q, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_DISABLE);
  grVertexLayout(GR_PARAM_W, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_ENABLE);
  grCoordinateSpace(GR_CLIP_COORDS);
  grViewport(160, 120, 320, 240);
  grDepthRange(0.0f, 1.0f);

  conf_set_vert(&q[0], -1.0f, -1.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1],  1.0f, -1.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2],  1.0f,  1.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3], -1.0f,  1.0f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, q, (FxU32)sizeof(ConfVertex));

  /* Restore WINDOW_COORDS, GR_PARAM_Q, and full 640x480 viewport before readback */
  grDepthRange(0.0f, 1.0f);
  grCoordinateSpace(GR_WINDOW_COORDS);
  grVertexLayout(GR_PARAM_W, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_DISABLE);
  grVertexLayout(GR_PARAM_Q, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_ENABLE);
  grViewport(0, 0, 640, 480);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 320, 240, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  80,  60, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 8) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "CLIP_COORDS vp(160,120,320,240): center=0x%04x(G) out=0x%04x(K)",
                    (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_CLIP_COORDS + grViewport(160,120,320,240) verified");
  return CONF_PASS;
}

/* 20b. Glide 3.x indirect grDrawVertexArray(void* pointers[]) & grEnable/grDisable */
static ConfStatus test_raster_vertex_array_indirect(ConfContext* ctx) {
  static ConfVertex pool[8];
  void* ptrs[4];
  uint16_t px_in = 0, px_out = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  grEnable(GR_AA_ORDERED);
  grDisable(GR_AA_ORDERED);
  grEnable(GR_ALLOW_MIPMAP_DITHER);
  grDisable(GR_ALLOW_MIPMAP_DITHER);

  /* Populate non-contiguous slots so sequential reads would miss */
  memset(pool, 0, sizeof(pool));
  conf_set_vert(&pool[5],  40,  40, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&pool[1], 160,  40, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&pool[7], 160, 160, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&pool[3],  40, 160, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  ptrs[0] = &pool[5];
  ptrs[1] = &pool[1];
  ptrs[2] = &pool[7];
  ptrs[3] = &pool[3];

  grDrawVertexArray(GR_TRIANGLE_FAN, 4, ptrs);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 100, 100, &px_in) ||
      !conf_read_backbuffer_pixel(ctx, 300, 300, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 10) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 8)) {
    conf_set_detail(ctx, "grDrawVertexArray in=0x%04x(G) out=0x%04x(K)",
                    (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grDrawVertexArray indirect pointers[] & grEnable/Disable verified");
  return CONF_PASS;
}

/* 20c. Glide 3.x GR_CLIP_COORDS 3D frustum clipping across X=+-W and near Z=-W */
static ConfStatus test_raster_clip_coords_frustum(ConfContext* ctx) {
  static ConfVertex tri[3];
  uint16_t px_in = 0, px_out = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFF00FF00u);

  grVertexLayout(GR_PARAM_Q, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_DISABLE);
  grVertexLayout(GR_PARAM_W, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_ENABLE);
  grCoordinateSpace(GR_CLIP_COORDS);
  grViewport(0, 0, 640, 480);
  grDepthRange(0.0f, 1.0f);

  /* Triangle straddling left/right frustum (x=-2..+2, w=1) and covering center (320,240) */
  conf_set_vert(&tri[0], -2.0f, -0.5f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&tri[1],  2.0f, -0.5f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&tri[2],  0.0f,  1.5f, 0.0f, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawTriangle(&tri[0], &tri[1], &tri[2]);

  grCoordinateSpace(GR_WINDOW_COORDS);
  grVertexLayout(GR_PARAM_W, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_DISABLE);
  grVertexLayout(GR_PARAM_Q, (FxI32)offsetof(ConfVertex, oow), GR_PARAM_ENABLE);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 320, 240, &px_in) ||
      !conf_read_backbuffer_pixel(ctx,  20,  20, &px_out)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_in, 0, 255, 0, 12) ||
      !conf_rgb565_near(px_out, 0, 0, 0, 12)) {
    conf_set_detail(ctx, "frustum-clipped center=0x%04x(G) corner=0x%04x(K)",
                    (unsigned)px_in, (unsigned)px_out);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_CLIP_COORDS frustum-straddling triangle clipped cleanly");
  return CONF_PASS;
}

/* 20d. Glide 3.x GR_PARAM_PARGB packed color & per-TMU GR_PARAM_Q0/Q1 */
static ConfStatus test_raster_vertex_layout_pargb_and_q01(ConfContext* ctx) {
  typedef struct PargbVert {
    float x, y;
    uint32_t pargb;
    float q0, s0, t0;
    float q1, s1, t1;
  } PargbVert;
  static uint8_t saved_layout[1024];
  static uint16_t tex0[16 * 16];
  static uint16_t tex1[16 * 16];
  GrTexInfo ti0, ti1;
  PargbVert v[4];
  uint16_t px_pargb = 0, px_q01 = 0;
  int i;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  memset(saved_layout, 0, sizeof(saved_layout));
  grGlideGetVertexLayout(saved_layout);

  grReset(GR_VERTEX_PARAMETER);
  grVertexLayout(GR_PARAM_XY,    (FxI32)offsetof(PargbVert, x),     GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_PARGB, (FxI32)offsetof(PargbVert, pargb), GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Q0,    (FxI32)offsetof(PargbVert, q0),    GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_ST0,   (FxI32)offsetof(PargbVert, s0),    GR_PARAM_ENABLE);
  if (ctx->caps.num_tmu >= 2) {
    grVertexLayout(GR_PARAM_Q1,  (FxI32)offsetof(PargbVert, q1),    GR_PARAM_ENABLE);
    grVertexLayout(GR_PARAM_ST1, (FxI32)offsetof(PargbVert, s1),    GR_PARAM_ENABLE);
  }

  /* 1. GR_PARAM_PARGB = 0x80FF0000 (50% Red) over Blue bg -> (128, 0, 128) */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);

  memset(v, 0, sizeof(v));
  v[0].x = 20;  v[0].y = 20;  v[0].pargb = 0x80FF0000u; v[0].q0 = 1.0f; v[0].q1 = 0.5f;
  v[1].x = 80;  v[1].y = 20;  v[1].pargb = 0x80FF0000u; v[1].q0 = 1.0f; v[1].q1 = 0.5f;
  v[2].x = 80;  v[2].y = 80;  v[2].pargb = 0x80FF0000u; v[2].q0 = 1.0f; v[2].q1 = 0.5f;
  v[3].x = 20;  v[3].y = 80;  v[3].pargb = 0x80FF0000u; v[3].q0 = 1.0f; v[3].q1 = 0.5f;
  grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, v, (FxU32)sizeof(PargbVert));

  /* 2. Per-TMU Q0=1.0 vs Q1=0.5 (if dual-TMU) */
  if (ctx->caps.num_tmu >= 2) {
    FxU32 a0 = grTexMinAddress(GR_TMU0), a1 = grTexMinAddress(GR_TMU1);
    for (i = 0; i < 256; ++i) {
      tex0[i] = ((i % 16) < 8) ? conf_pack_rgb565(255, 0, 0) : conf_pack_rgb565(0, 0, 0);
      tex1[i] = ((i % 16) >= 8) ? conf_pack_rgb565(0, 255, 0) : conf_pack_rgb565(0, 0, 0);
    }
    memset(&ti0, 0, sizeof(ti0)); memset(&ti1, 0, sizeof(ti1));
    ti0.largeLodLog2 = CONF_LOD_16; ti0.smallLodLog2 = CONF_LOD_16; ti0.aspectRatioLog2 = CONF_ASPECT_1x1;
    ti1.largeLodLog2 = CONF_LOD_16; ti1.smallLodLog2 = CONF_LOD_16; ti1.aspectRatioLog2 = CONF_ASPECT_1x1;
    ti0.format = GR_TEXFMT_RGB_565; ti0.data = tex0;
    ti1.format = GR_TEXFMT_RGB_565; ti1.data = tex1;
    grTexDownloadMipMap(GR_TMU0, a0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
    grTexDownloadMipMap(GR_TMU1, a1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexSource(GR_TMU0, a0, GR_MIPMAPLEVELMASK_BOTH, &ti0);
    grTexSource(GR_TMU1, a1, GR_MIPMAPLEVELMASK_BOTH, &ti1);
    grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
    grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);

    /* TMU0 samples u0=0.25 (Red: s0=64, q0=1.0); TMU1 samples u1=0.75 (Green: s1=96, q1=0.5 -> s1/q1=192) -> Yellow! */
    v[0].x = 100; v[0].y = 20; v[0].q0 = 1.0f; v[0].s0 = 64.0f; v[0].t0 = 64.0f; v[0].q1 = 0.5f; v[0].s1 = 96.0f; v[0].t1 = 32.0f;
    v[1].x = 160; v[1].y = 20; v[1].q0 = 1.0f; v[1].s0 = 64.0f; v[1].t0 = 64.0f; v[1].q1 = 0.5f; v[1].s1 = 96.0f; v[1].t1 = 32.0f;
    v[2].x = 160; v[2].y = 80; v[2].q0 = 1.0f; v[2].s0 = 64.0f; v[2].t0 = 64.0f; v[2].q1 = 0.5f; v[2].s1 = 96.0f; v[2].t1 = 32.0f;
    v[3].x = 100; v[3].y = 80; v[3].q0 = 1.0f; v[3].s0 = 64.0f; v[3].t0 = 64.0f; v[3].q1 = 0.5f; v[3].s1 = 96.0f; v[3].t1 = 32.0f;
    grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, v, (FxU32)sizeof(PargbVert));
  }

  grGlideSetVertexLayout(saved_layout);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 50, 50, &px_pargb)) return CONF_FAIL;
  if (!conf_rgb565_near(px_pargb, 128, 0, 128, 22)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px_pargb, &r, &g, &b);
    conf_set_detail(ctx, "PARGB=(%u,%u,%u) exp (128,0,128)", r, g, b);
    return CONF_FAIL;
  }
  if (ctx->caps.num_tmu >= 2) {
    if (!conf_read_backbuffer_pixel(ctx, 130, 50, &px_q01)) return CONF_FAIL;
    if (!conf_rgb565_near(px_q01, 255, 255, 0, 16)) {
      conf_set_detail(ctx, "Q0/Q1 dual-TMU=0x%04x exp Yellow(0xffe0)", (unsigned)px_q01);
      return CONF_FAIL;
    }
  }
  conf_set_detail(ctx, "GR_PARAM_PARGB & per-TMU GR_PARAM_Q0/Q1 verified");
  return CONF_PASS;
}

/* 20d. Glide 3.x grCoordinateSpace(CLIP_COORDS <-> WINDOW_COORDS) & grDepthRange */
static ConfStatus test_raster_g3_coord_space_depth_range(ConfContext* ctx) {
  typedef struct { float x, y, z, w; } ClipV;
  static uint8_t saved_layout[1024];
  ClipV q[4];
  uint16_t px_depth = 0, px_win = 0;

  conf_reset_render_state(ctx);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  memset(saved_layout, 0, sizeof(saved_layout));
  grGlideGetVertexLayout(saved_layout);

  grCoordinateSpace(GR_CLIP_COORDS);
  grViewport(100, 100, 200, 200);
  grReset(GR_VERTEX_PARAMETER);
  grVertexLayout(GR_PARAM_XY, 0, GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Z,  8, GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_W, 12, GR_PARAM_ENABLE);

  grDepthBufferMode(GR_DEPTHBUFFER_ZBUFFER);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_LESS);

  /* Quad 1: Red at NDC z=0 with grDepthRange(0.5, 1.0) -> depth = 0.75 */
  grDepthRange(0.5f, 1.0f);
  grConstantColorValue(0xFFFF0000u);
  q[0].x = -0.8f; q[0].y = -0.8f; q[0].z = 0.0f; q[0].w = 1.0f;
  q[1].x =  0.8f; q[1].y = -0.8f; q[1].z = 0.0f; q[1].w = 1.0f;
  q[2].x =  0.8f; q[2].y =  0.8f; q[2].z = 0.0f; q[2].w = 1.0f;
  q[3].x = -0.8f; q[3].y =  0.8f; q[3].z = 0.0f; q[3].w = 1.0f;
  grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, q, (FxU32)sizeof(ClipV));

  /* Quad 2: Green at identical NDC z=0 with grDepthRange(0.0, 0.4) -> depth = 0.20 (nearer -> wins LESS!) */
  grDepthRange(0.0f, 0.4f);
  grConstantColorValue(0xFF00FF00u);
  grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 4, q, (FxU32)sizeof(ClipV));

  /* Restore WINDOW_COORDS + default layout + draw Blue quad at (360,120..440,200) */
  grDepthRange(0.0f, 1.0f);
  grViewport(0, 0, 640, 480);
  grCoordinateSpace(GR_WINDOW_COORDS);
  grGlideSetVertexLayout(saved_layout);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grConstantColorValue(0xFF0000FFu);
  conf_draw_quad(360, 120, 440, 200, 0, 1.0f, 0, 0, 255, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 200, 200, &px_depth) ||
      !conf_read_backbuffer_pixel(ctx, 400, 160, &px_win)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_depth, 0, 255, 0, 12) ||
      !conf_rgb565_near(px_win,   0, 0, 255, 12)) {
    conf_set_detail(ctx, "depthRange=0x%04x(G) winRestore=0x%04x(B)",
                    (unsigned)px_depth, (unsigned)px_win);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grCoordinateSpace(CLIP<->WINDOW) & grDepthRange Z remap verified");
  return CONF_PASS;
}
#endif

#if GLIDE_VERSION == 2
/* 21. Glide 2.x planar polygons, clip utility draws & AA polygons */
static ConfStatus test_raster_planar_and_clip_utils(ConfContext* ctx) {
  ConfVertex q[4];
  int idx[4] = { 0, 1, 2, 3 };
  uint16_t px_pp = 0, px_ppl = 0, px_tc = 0, px_pc = 0, px_aa = 0;

  if (!G2_HAS_OPTIONAL_FUNC(grDrawPlanarPolygon) ||
      !G2_HAS_OPTIONAL_FUNC(grDrawPlanarPolygonVertexList) ||
      !G2_HAS_OPTIONAL_FUNC(guDrawTriangleWithClip) ||
      !G2_HAS_OPTIONAL_FUNC(guDrawPolygonVertexListWithClip) ||
      !G2_HAS_OPTIONAL_FUNC(guAADrawTriangleWithClip) ||
      !G2_HAS_OPTIONAL_FUNC(grAADrawPolygon) ||
      !G2_HAS_OPTIONAL_FUNC(grAADrawPolygonVertexList)) {
    conf_set_detail(ctx, "planar/clip/AA polygon helpers not exported");
    return CONF_SKIP;
  }

  conf_reset_render_state(ctx);
  grDepthMask(FXTRUE);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);

  /* 1. grDrawPlanarPolygon -> Red */
  conf_set_vert(&q[0],  20, 20, 0, 1, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1],  80, 20, 0, 1, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2],  80, 80, 0, 1, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3],  20, 80, 0, 1, 255, 0, 0, 255, 0, 0, 0, 0);
  grDrawPlanarPolygon(4, idx, q);

  /* 2. grDrawPlanarPolygonVertexList -> Green */
  conf_set_vert(&q[0], 100, 20, 0, 1, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1], 160, 20, 0, 1, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2], 160, 80, 0, 1, 0, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3], 100, 80, 0, 1, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawPlanarPolygonVertexList(4, q);

  /* 3. guDrawTriangleWithClip -> Blue */
  conf_set_vert(&q[0], 220, 15, 0, 1, 0, 0, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1], 270, 85, 0, 1, 0, 0, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2], 180, 85, 0, 1, 0, 0, 255, 255, 0, 0, 0, 0);
  guDrawTriangleWithClip(&q[0], &q[1], &q[2]);

  /* 4. guDrawPolygonVertexListWithClip -> Yellow */
  conf_set_vert(&q[0], 290, 20, 0, 1, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1], 350, 20, 0, 1, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2], 350, 80, 0, 1, 255, 255, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3], 290, 80, 0, 1, 255, 255, 0, 255, 0, 0, 0, 0);
  guDrawPolygonVertexListWithClip(4, q);

  /* 5. guAADrawTriangleWithClip + grAADrawPolygon + grAADrawPolygonVertexList -> Cyan */
  conf_set_vert(&q[0],  20, 120, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1],  80, 120, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2],  80, 180, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3],  20, 180, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  grAADrawPolygon(4, idx, q);
  conf_set_vert(&q[0], 100, 120, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1], 160, 120, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2], 160, 180, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[3], 100, 180, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  grAADrawPolygonVertexList(4, q);
  conf_set_vert(&q[0], 220, 115, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[1], 270, 185, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  conf_set_vert(&q[2], 180, 185, 0, 1, 0, 255, 255, 255, 0, 0, 0, 0);
  guAADrawTriangleWithClip(&q[0], &q[1], &q[2]);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50,  50, &px_pp) ||
      !conf_read_backbuffer_pixel(ctx, 130,  50, &px_ppl) ||
      !conf_read_backbuffer_pixel(ctx, 220,  60, &px_tc) ||
      !conf_read_backbuffer_pixel(ctx, 320,  50, &px_pc) ||
      !conf_read_backbuffer_pixel(ctx, 130, 150, &px_aa)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_pp,  255,   0,   0, 12) ||
      !conf_rgb565_near(px_ppl,   0, 255,   0, 12) ||
      !conf_rgb565_near(px_tc,    0,   0, 255, 12) ||
      !conf_rgb565_near(px_pc,  255, 255,   0, 12) ||
      !conf_rgb565_near(px_aa,    0, 255, 255, 12)) {
    conf_set_detail(ctx, "pp=0x%04x ppl=0x%04x tc=0x%04x pc=0x%04x aa=0x%04x",
                    (unsigned)px_pp, (unsigned)px_ppl, (unsigned)px_tc,
                    (unsigned)px_pc, (unsigned)px_aa);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "planar polygons, guDraw*WithClip & grAADrawPolygon* verified");
  return CONF_PASS;
}
#endif

/* 22. GR_ORIGIN_LOWER_LEFT with grDrawLine & grDrawPoint */
static ConfStatus test_raster_origin_lower_left_line_point(ConfContext* ctx) {
  ConfVertex a, b, p;
  uint16_t px_line_bot = 0, px_line_top = 0, px_pt_bot = 0, px_pt_top = 0;
  int hit_line = 0, hit_pt = 0, dy;

  conf_reset_render_state(ctx);
  grSstOrigin(GR_ORIGIN_LOWER_LEFT);
  grClipWindow(0, 0, 640, 480);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);

  /* Horizontal Red line at LOWER_LEFT y=60.5 -> physical top-down y ~= 419 */
  grConstantColorValue(0xFFFF0000u);
  conf_set_vert(&a,  40.5f, 60.5f, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 140.5f, 60.5f, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDrawLine(&a, &b);

  /* Green point at LOWER_LEFT (200.5, 60.5) -> physical top-down (200, ~419) */
  grConstantColorValue(0xFF00FF00u);
  conf_set_vert(&p, 200.5f, 60.5f, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawPoint(&p);

  conf_finish();
  grSstOrigin(GR_ORIGIN_UPPER_LEFT);

  /* Allow +/-1 px vertical rounding around 480 - 1 - 60 = 419 */
  for (dy = -1; dy <= 1; ++dy) {
    uint16_t px = 0;
    if (conf_read_backbuffer_pixel(ctx, 90, 419 + dy, &px) &&
        conf_rgb565_near(px, 255, 0, 0, 16)) {
      hit_line = 1;
      px_line_bot = px;
    }
    if (conf_read_backbuffer_pixel(ctx, 200, 419 + dy, &px) &&
        conf_rgb565_near(px, 0, 255, 0, 16)) {
      hit_pt = 1;
      px_pt_bot = px;
    }
  }
  if (!conf_read_backbuffer_pixel(ctx,  90, 60, &px_line_top) ||
      !conf_read_backbuffer_pixel(ctx, 200, 60, &px_pt_top)) {
    return CONF_FAIL;
  }
  if (!hit_line || !hit_pt ||
      !conf_rgb565_near(px_line_top, 0, 0, 0, 8) ||
      !conf_rgb565_near(px_pt_top,   0, 0, 0, 8)) {
    conf_set_detail(ctx, "line(bot=%d/0x%04x top=0x%04x) pt(bot=%d/0x%04x top=0x%04x)",
                    hit_line, (unsigned)px_line_bot, (unsigned)px_line_top,
                    hit_pt, (unsigned)px_pt_bot, (unsigned)px_pt_top);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "GR_ORIGIN_LOWER_LEFT Y-flip on grDrawLine & grDrawPoint verified");
  return CONF_PASS;
}

/* 23. grClipWindow half-open [min, max) clipping on grDrawLine & grDrawPoint */
static ConfStatus test_raster_clip_window_line_point(ConfContext* ctx) {
  ConfVertex a, b, p;
  uint16_t px_lin_in = 0, px_lin_lo = 0, px_lin_hi = 0, px_lin_edge = 0;
  uint16_t px_pt_in = 0, px_pt_out = 0, px_pt_edge = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x00000000u, 0, GR_WDEPTHVALUE_FARTHEST);
  grClipWindow(100, 100, 200, 200);

  /* Horizontal Red line spanning x=50..250 at y=150.5 */
  grConstantColorValue(0xFFFF0000u);
  conf_set_vert(&a,  50.5f, 150.5f, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  conf_set_vert(&b, 250.5f, 150.5f, 0, 1.0f, 255, 0, 0, 255, 0, 0, 0, 0);
  grDrawLine(&a, &b);

  /* Green points: inside (150,170), outside (60,170), exclusive max edge (200,170) */
  grConstantColorValue(0xFF00FF00u);
  conf_set_vert(&p, 150.5f, 170.5f, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawPoint(&p);
  conf_set_vert(&p,  60.5f, 170.5f, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawPoint(&p);
  conf_set_vert(&p, 200.5f, 170.5f, 0, 1.0f, 0, 255, 0, 255, 0, 0, 0, 0);
  grDrawPoint(&p);

  grClipWindow(0, 0, 640, 480);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx, 150, 150, &px_lin_in)   ||
      !conf_read_backbuffer_pixel(ctx,  70, 150, &px_lin_lo)   ||
      !conf_read_backbuffer_pixel(ctx, 230, 150, &px_lin_hi)   ||
      !conf_read_backbuffer_pixel(ctx, 200, 150, &px_lin_edge) ||
      !conf_read_backbuffer_pixel(ctx, 150, 170, &px_pt_in)    ||
      !conf_read_backbuffer_pixel(ctx,  60, 170, &px_pt_out)   ||
      !conf_read_backbuffer_pixel(ctx, 200, 170, &px_pt_edge)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_lin_in,   255, 0, 0, 16) ||
      !conf_rgb565_near(px_lin_lo,     0, 0, 0, 8)  ||
      !conf_rgb565_near(px_lin_hi,     0, 0, 0, 8)  ||
      !conf_rgb565_near(px_lin_edge,   0, 0, 0, 8)  ||
      !conf_rgb565_near(px_pt_in,      0, 255, 0, 16) ||
      !conf_rgb565_near(px_pt_out,     0, 0, 0, 8)  ||
      !conf_rgb565_near(px_pt_edge,    0, 0, 0, 8)) {
    conf_set_detail(ctx, "line(in=0x%04x lo=0x%04x hi=0x%04x edge=0x%04x) pt(in=0x%04x out=0x%04x edge=0x%04x)",
                    (unsigned)px_lin_in, (unsigned)px_lin_lo, (unsigned)px_lin_hi, (unsigned)px_lin_edge,
                    (unsigned)px_pt_in, (unsigned)px_pt_out, (unsigned)px_pt_edge);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grClipWindow [min,max) clipping on grDrawLine & grDrawPoint verified");
  return CONF_PASS;
}

/* 24. grChromakeyMode with untextured CONSTANT & ITERATED color sources */
static ConfStatus test_alpha_chromakey_constant_and_iterated(ConfContext* ctx) {
  uint16_t px_ck_const = 0, px_keep_const = 0, px_ck_iter = 0, px_keep_iter = 0;

  conf_reset_render_state(ctx);
  grBufferClear(0x000000FFu, 0, GR_WDEPTHVALUE_FARTHEST); /* Blue bg */
  grChromakeyValue(0x00FF00FFu); /* Magenta key */
  grChromakeyMode(GR_CHROMAKEY_ENABLE);

  /* 1. CONSTANT: exact Magenta discarded (Blue shows), Green kept */
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grConstantColorValue(0xFFFF00FFu);
  conf_draw_quad(20, 20, 70, 70, 0, 1.0f, 255, 0, 255, 255);
  grConstantColorValue(0xFF00FF00u);
  conf_draw_quad(90, 20, 140, 70, 0, 1.0f, 0, 255, 0, 255);

  /* 2. ITERATED as c_other (hardware chromakey compares c_other): Magenta discarded, Red kept */
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_ITERATED, FXFALSE);
  conf_draw_quad(160, 20, 210, 70, 0, 1.0f, 255, 0, 255, 255);
  conf_draw_quad(230, 20, 280, 70, 0, 1.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  45, 45, &px_ck_const)   ||
      !conf_read_backbuffer_pixel(ctx, 115, 45, &px_keep_const) ||
      !conf_read_backbuffer_pixel(ctx, 185, 45, &px_ck_iter)    ||
      !conf_read_backbuffer_pixel(ctx, 255, 45, &px_keep_iter)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_ck_const,     0,   0, 255, 12) ||
      !conf_rgb565_near(px_keep_const,   0, 255,   0, 12) ||
      !conf_rgb565_near(px_ck_iter,      0,   0, 255, 12) ||
      !conf_rgb565_near(px_keep_iter,  255,   0,   0, 12)) {
    conf_set_detail(ctx, "const(key=0x%04x keep=0x%04x) iter(key=0x%04x keep=0x%04x)",
                    (unsigned)px_ck_const, (unsigned)px_keep_const,
                    (unsigned)px_ck_iter, (unsigned)px_keep_iter);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grChromakeyMode with CONSTANT & ITERATED color sources verified");
  return CONF_PASS;
}

/* 25. grColorMask(FALSE, FALSE) clear/draw protection & GR_BLEND_DST_ALPHA */
static ConfStatus test_alpha_colormask_and_dst_alpha(ConfContext* ctx) {
  uint16_t px_masked = 0, px_dst_a = 0;

  conf_reset_render_state(ctx);
  grColorMask(FXTRUE, FXTRUE);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grBufferClear(0x000000FFu, 0x80, GR_WDEPTHVALUE_FARTHEST); /* Blue bg, dest A=128 (0.5) */

  /* 1. With grColorMask(FALSE, FALSE), neither grBufferClear nor draw may modify RGB */
  grColorMask(FXFALSE, FXFALSE);
  grBufferClear(0x0000FF00u, 0xFF, GR_WDEPTHVALUE_FARTHEST);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(20, 20, 80, 80, 0, 1.0f, 255, 0, 0, 255);

  /* 2. Restore grColorMask(TRUE, TRUE) and blend Red using GR_BLEND_DST_ALPHA (0.5) over Blue */
  grColorMask(FXTRUE, FXTRUE);
  grAlphaBlendFunction(GR_BLEND_DST_ALPHA, GR_BLEND_ONE_MINUS_DST_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grConstantColorValue(0xFFFF0000u);
  conf_draw_quad(100, 20, 160, 80, 0, 1.0f, 255, 0, 0, 255);
  conf_finish();

  if (!conf_read_backbuffer_pixel(ctx,  50, 50, &px_masked) ||
      !conf_read_backbuffer_pixel(ctx, 130, 50, &px_dst_a)) {
    return CONF_FAIL;
  }
  if (!conf_rgb565_near(px_masked, 0, 0, 255, 12) ||
      !conf_rgb565_near(px_dst_a, 128, 0, 128, 24)) {
    uint8_t r, g, b;
    conf_unpack_rgb565(px_dst_a, &r, &g, &b);
    conf_set_detail(ctx, "masked=0x%04x(B) dstAlpha=(%u,%u,%u) exp (128,0,128)",
                    (unsigned)px_masked, r, g, b);
    return CONF_FAIL;
  }
  conf_set_detail(ctx, "grColorMask(FALSE) clear/draw guard & GR_BLEND_DST_ALPHA verified");
  return CONF_PASS;
}

static const ConfTestCase kRasterTests[] = {
  { "lfb.readback_preflight",          "lfb",    "Preflight LFB readback sanity gate",     0, test_lfb_readback_preflight,            0 },
  { "raster.clear_colormask",          "raster", "grBufferClear & grColorMask",            1, test_raster_clear_colormask,            0 },
  { "raster.clip_clear",               "raster", "grBufferClear scissored to grClipWindow",1, test_raster_clip_clear,                 0 },
  { "raster.flat_triangle",            "raster", "Flat triangle interior/exterior",        1, test_raster_flat_triangle,              0 },
  { "raster.gouraud",                  "raster", "Gouraud RGB centroid interpolation",     1, test_raster_gouraud,                    0 },
  { "raster.clip_window",              "raster", "grClipWindow half-open bounds",          1, test_raster_clip_window,                0 },
  { "raster.cull_mode",                "raster", "grCullMode NEGATIVE & POSITIVE winding", 1, test_raster_cull_mode,                  0 },
  { "raster.polygon_list",             "raster", "Convex 5-vertex polygon rendering",      1, test_raster_polygon_list,               0 },
  { "raster.indexed_polygon_and_strips","raster","Indexed polygon (G2) / strip & fan (G3)",1, test_raster_indexed_polygon_and_strips, 0 },
  { "raster.point_line",               "raster", "grDrawPoint & grDrawLine",               1, test_raster_point_line,                 0 },
#if GLIDE_VERSION == 2
  { "raster.aa_primitives",            "raster", "grAADrawTriangle & grAADrawLine",        1, test_raster_aa_primitives,              0 },
  { "raster.planar_and_clip_utils",    "raster", "Planar/AA polygons & guDraw*WithClip",   1, test_raster_planar_and_clip_utils,      0 },
#else
  { "raster.stipple_pattern",          "raster", "grStippleMode/Pattern 8x4 checkerboard", 1, test_raster_stipple_pattern,            0 },
  { "raster.clip_coords_viewport",     "raster", "GR_CLIP_COORDS + grViewport transform",  1, test_raster_clip_coords_viewport,       0 },
  { "raster.vertex_array_indirect",    "raster", "grDrawVertexArray ptrs[] & grEnable",    1, test_raster_vertex_array_indirect,      0 },
  { "raster.clip_coords_frustum",      "raster", "GR_CLIP_COORDS 3D frustum clipping",     1, test_raster_clip_coords_frustum,        0 },
  { "raster.vertex_layout_pargb_and_q01","raster","GR_PARAM_PARGB & per-TMU Q0/Q1",        1, test_raster_vertex_layout_pargb_and_q01,0 },
  { "raster.g3_coord_space_depth_range","raster","grCoordinateSpace & grDepthRange Z",     1, test_raster_g3_coord_space_depth_range, 0 },
#endif
  { "raster.origin_lower_left_line_point","raster","GR_ORIGIN_LOWER_LEFT line & point",    1, test_raster_origin_lower_left_line_point,0 },
  { "raster.clip_window_line_point",   "raster", "grClipWindow clipping on line & point",  1, test_raster_clip_window_line_point,     0 },
  { "alpha.chromakey_constant_and_iterated","alpha","grChromakeyMode CONSTANT & ITERATED", 1, test_alpha_chromakey_constant_and_iterated, 0 },
  { "alpha.colormask_and_dst_alpha",   "alpha",  "grColorMask(FALSE) & GR_BLEND_DST_ALPHA",1, test_alpha_colormask_and_dst_alpha,     0 },
  { "raster.dither_modes",             "raster", "GR_DITHER_DISABLE vs GR_DITHER_4x4",     1, test_raster_dither_modes,               0 },
  { "raster.shared_edge",              "raster", "Shared-edge top-left fill (0 cracks)",   1, test_raster_shared_edge,                0 },
  { "raster.degenerate_offscreen",     "raster", "Degenerate & negative-coord triangles",  1, test_raster_degenerate_offscreen,       0 },
  { "depth.wbuffer",                   "depth",  "W-buffer LESS/GREATER & grDepthMask",    1, test_depth_wbuffer,                     0 },
  { "depth.zbuffer",                   "depth",  "Z-buffer GREATER/GEQUAL",                1, test_depth_zbuffer,                     0 },
  { "depth.bias_level",                "depth",  "grDepthBiasLevel (+/- sign)",            1, test_depth_bias,                        0 },
  { "depth.wbuffer_compare_to_bias",   "depth",  "WBUFFER bias=1 vs COMPARE_TO_BIAS",      1, test_depth_wbuffer_compare_to_bias,     0 },
  { "depth.compare_all",               "depth",  "all 8 grDepthBufferFunction ops (0..7)", 1, test_depth_compare_all,                 0 },
  { "depth.modes_all",                 "depth",  "all 5 grDepthBufferMode modes (0..4)",   1, test_depth_modes_all,                   0 },
  { "depth.clear_respects_depthmask",  "depth",  "grBufferClear obeys grDepthMask(FALSE)", 1, test_depth_clear_respects_depthmask,    0 },
  { "alpha.test",                      "alpha",  "grAlphaTestFunction (GT/EQ)",            1, test_alpha_test,                        0 },
  { "alpha.test_compare_all",          "alpha",  "all 8 grAlphaTestFunction ops (0..7)",   1, test_alpha_test_compare_all,            0 },
  { "alpha.blend",                     "alpha",  "grAlphaBlendFunction (SRC_A/ADD/MUL)",   1, test_alpha_blend,                       0 },
  { "alpha.blend_matrix",              "alpha",  "grAlphaBlendFunction 6 src + 6 dst ops", 1, test_alpha_blend_matrix,                0 },
  { "alpha.blend_prefog",              "alpha",  "GR_BLEND_PREFOG_COLOR (0xf dest factor)",1, test_alpha_blend_prefog,                0 },
  { "pipeline.discard_before_depth",   "alpha",  "Alpha/chromakey discard before Z write", 1, test_pipeline_discard_before_depth,     0 },
  { "raster.origin_cull_clip",         "raster", "LOWER_LEFT origin + clip-clear + cull",  1, test_raster_origin_cull_clip,           0 },
  { "alpha.chromakey",                 "alpha",  "grChromakeyMode exact match",            1, test_alpha_chromakey,                   0 }
};

const ConfTestCase* conf_get_raster_tests(int* out_count) {
  *out_count = (int)(sizeof(kRasterTests) / sizeof(kRasterTests[0]));
  return kRasterTests;
}
