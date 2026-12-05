/*
 * conformance_helpers.c - Shared window, vertex, readback, and math helpers
 * for glide_conformance.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "conformance.h"

#if defined(_WIN32)
static HWND g_conf_hwnd = NULL;
static int  g_conf_wndclass_registered = 0;

static LRESULT CALLBACK conf_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_ERASEBKGND) {
    return 1;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

static FxU32 conf_ensure_win32_hwnd(int w, int h) {
  if (!g_conf_wndclass_registered) {
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = conf_wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "GlideConformanceWnd";
    wc.style = CS_OWNDC;
    if (RegisterClassA(&wc) != 0) {
      g_conf_wndclass_registered = 1;
    }
  }
  if (!g_conf_hwnd) {
    g_conf_hwnd = CreateWindowExA(
        0, "GlideConformanceWnd", "glide_conformance",
        WS_POPUP | WS_VISIBLE,
        0, 0, w, h, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (g_conf_hwnd) {
      ShowWindow(g_conf_hwnd, SW_SHOW);
      UpdateWindow(g_conf_hwnd);
    }
  }
  if (g_conf_hwnd) {
    MSG msg;
    while (PeekMessageA(&msg, g_conf_hwnd, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
    }
  }
  return (FxU32)(uintptr_t)g_conf_hwnd;
}

static void conf_destroy_win32_hwnd(void) {
  if (g_conf_hwnd) {
    DestroyWindow(g_conf_hwnd);
    g_conf_hwnd = NULL;
  }
}
#endif

void conf_shutdown_platform(void) {
#if defined(_WIN32)
  conf_destroy_win32_hwnd();
#endif
}

const char* conf_status_str(ConfStatus s) {
  switch (s) {
    case CONF_PASS:    return "PASS";
    case CONF_FAIL:    return "FAIL";
    case CONF_WARN:    return "WARN";
    case CONF_SKIP:    return "SKIP";
    case CONF_BLOCKED: return "BLOCKED";
  }
  return "UNKNOWN";
}

void conf_setup_vertex_layout(void) {
#if GLIDE_VERSION == 3
  grVertexLayout(GR_PARAM_XY,   offsetof(ConfVertex, x),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Z,    offsetof(ConfVertex, ooz), GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Q,    offsetof(ConfVertex, oow), GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_RGB,  offsetof(ConfVertex, r),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_A,    offsetof(ConfVertex, a),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_ST0,  offsetof(ConfVertex, s0),  GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_ST1,  offsetof(ConfVertex, s1),  GR_PARAM_ENABLE);
#endif
}

int conf_open_window_fmt(ConfContext* ctx, GrColorFormat_t fmt, GrOriginLocation_t origin) {
  FxU32 hwnd = 0;
  if (ctx->caps.is_open) {
    conf_close_window(ctx);
  }
#if defined(_WIN32)
  hwnd = conf_ensure_win32_hwnd(640, 480);
#endif

#if GLIDE_VERSION == 3
  ctx->caps.ctx = grSstWinOpen(
      hwnd, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
      fmt, origin, 2, 1);
  if (!ctx->caps.ctx) {
    return 0;
  }
  ctx->caps.is_open = 1;
  ctx->caps.screen_w = 640;
  ctx->caps.screen_h = 480;
  conf_setup_vertex_layout();
#else
  if (!grSstWinOpen(
          hwnd, GR_RESOLUTION_640x480, GR_REFRESH_60Hz,
          fmt, origin, 2, 1)) {
    return 0;
  }
  ctx->caps.is_open = 1;
  ctx->caps.screen_w = (int)grSstScreenWidth();
  ctx->caps.screen_h = (int)grSstScreenHeight();
#endif
  conf_reset_render_state(ctx);
  return 1;
}

int conf_open_window(ConfContext* ctx, GrOriginLocation_t origin) {
  return conf_open_window_fmt(ctx, GR_COLORFORMAT_ARGB, origin);
}

void conf_close_window(ConfContext* ctx) {
  if (!ctx->caps.is_open) {
    return;
  }
#if GLIDE_VERSION == 3
  grSstWinClose(ctx->caps.ctx);
  ctx->caps.ctx = 0;
#else
  grSstWinClose();
#endif
  ctx->caps.is_open = 0;
}

void conf_reset_render_state(ConfContext* ctx) {
  int w = ctx->caps.screen_w > 0 ? ctx->caps.screen_w : 640;
  int h = ctx->caps.screen_h > 0 ? ctx->caps.screen_h : 480;

  grDisableAllEffects();
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grClipWindow(0, 0, (FxU32)w, (FxU32)h);
  grCullMode(GR_CULL_DISABLE);
  grDitherMode(GR_DITHER_DISABLE);
  grColorMask(FXTRUE, FXFALSE);
  grDepthMask(FXFALSE);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  grDepthBufferFunction(GR_CMP_LESS);
#if GLIDE_VERSION == 3
  grDepthBiasLevel(0);
#else
  if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    grDepthBiasLevel(0);
  }
#endif
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grAlphaTestReferenceValue(0);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grChromakeyValue(0);
  grFogMode(GR_FOG_DISABLE);
  grFogColorValue(0);
  grConstantColorValue(0xFFFFFFFFu);
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
  grTexCombine(GR_TMU0, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  if (ctx->caps.num_tmu >= 2) {
    grTexCombine(GR_TMU1, GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE, FXFALSE, FXFALSE);
    grTexFilterMode(GR_TMU1, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
    grTexClampMode(GR_TMU1, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
    grTexMipMapMode(GR_TMU1, GR_MIPMAP_DISABLE, FXFALSE);
  }
#if GLIDE_VERSION == 3
  conf_setup_vertex_layout();
#endif
}

void conf_set_vert(ConfVertex* v, float x, float y, float ooz, float oow,
                   float r, float g, float b, float a,
                   float s0, float t0, float s1, float t1) {
  memset(v, 0, sizeof(*v));
#if GLIDE_VERSION == 3
  v->x = x;
  v->y = y;
  v->ooz = ooz;
  v->oow = oow;
  v->r = r;
  v->g = g;
  v->b = b;
  v->a = a;
  v->s0 = s0 * oow;
  v->t0 = t0 * oow;
  v->s1 = s1 * oow;
  v->t1 = t1 * oow;
#else
  v->x = x;
  v->y = y;
  v->z = 0.0f;
  v->ooz = ooz;
  v->oow = oow;
  v->r = r;
  v->g = g;
  v->b = b;
  v->a = a;
  v->tmuvtx[0].sow = s0 * oow;
  v->tmuvtx[0].tow = t0 * oow;
  v->tmuvtx[0].oow = oow;
#if GLIDE_NUM_TMU > 1
  v->tmuvtx[1].sow = s1 * oow;
  v->tmuvtx[1].tow = t1 * oow;
  v->tmuvtx[1].oow = oow;
#endif
#endif
}

void conf_draw_quad(float x0, float y0, float x1, float y1,
                    float ooz, float oow,
                    float r, float g, float b, float a) {
  conf_draw_tex2_quad(x0, y0, x1, y1, ooz, oow, r, g, b, a,
                      0.0f, 0.0f, 0.0f, 0.0f,
                      0.0f, 0.0f, 0.0f, 0.0f);
}

void conf_draw_tex_quad(float x0, float y0, float x1, float y1,
                        float ooz, float oow,
                        float r, float g, float b, float a,
                        float s0, float t0, float s1, float t1) {
  conf_draw_tex2_quad(x0, y0, x1, y1, ooz, oow, r, g, b, a,
                      s0, t0, s1, t1,
                      0.0f, 0.0f, 0.0f, 0.0f);
}

void conf_draw_tex2_quad(float x0, float y0, float x1, float y1,
                         float ooz, float oow,
                         float r, float g, float b, float a,
                         float s0, float t0, float s1, float t1,
                         float u0, float v0, float u1, float v1) {
  ConfVertex tl, tr, br, bl;
  conf_set_vert(&tl, x0, y0, ooz, oow, r, g, b, a, s0, t0, u0, v0);
  conf_set_vert(&tr, x1, y0, ooz, oow, r, g, b, a, s1, t0, u1, v0);
  conf_set_vert(&br, x1, y1, ooz, oow, r, g, b, a, s1, t1, u1, v1);
  conf_set_vert(&bl, x0, y1, ooz, oow, r, g, b, a, s0, t1, u0, v1);
  grDrawTriangle(&tl, &tr, &br);
  grDrawTriangle(&tl, &br, &bl);
}

uint16_t conf_pack_rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)((((uint16_t)(r >> 3)) << 11) |
                    (((uint16_t)(g >> 2)) << 5) |
                    ((uint16_t)(b >> 3)));
}

/* Authentic 3dfx MSB-to-LSB bit replication */
void conf_unpack_rgb565(uint16_t px, uint8_t* r, uint8_t* g, uint8_t* b) {
  uint8_t r5 = (uint8_t)((px >> 11) & 0x1Fu);
  uint8_t g6 = (uint8_t)((px >> 5) & 0x3Fu);
  uint8_t b5 = (uint8_t)(px & 0x1Fu);
  *r = (uint8_t)((r5 << 3) | (r5 >> 2));
  *g = (uint8_t)((g6 << 2) | (g6 >> 4));
  *b = (uint8_t)((b5 << 3) | (b5 >> 2));
}

int conf_read_backbuffer_rect(ConfContext* ctx, int x, int y, int w, int h, uint16_t* out_buf) {
  if (!out_buf || w <= 0 || h <= 0) {
    return 0;
  }
  if (ctx->caps.lfb_read_region_ok) {
    if (grLfbReadRegion(GR_BUFFER_BACKBUFFER, (FxU32)x, (FxU32)y,
                        (FxU32)w, (FxU32)h, (FxU32)(w * 2), out_buf)) {
      return 1;
    }
  }
  if (ctx->caps.lfb_lock_read_ok || !ctx->caps.lfb_read_region_ok) {
    GrLfbInfo_t info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                  GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
      int row;
      const uint8_t* base = (const uint8_t*)info.lfbPtr;
      for (row = 0; row < h; ++row) {
        const uint16_t* src = (const uint16_t*)(base + (size_t)(y + row) * (size_t)info.strideInBytes);
        memcpy(out_buf + (size_t)row * (size_t)w, src + x, (size_t)w * sizeof(uint16_t));
      }
      grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
      return 1;
    }
  }
  return 0;
}

int conf_read_backbuffer_pixel(ConfContext* ctx, int x, int y, uint16_t* out_px) {
  uint16_t px = 0;
  if (!conf_read_backbuffer_rect(ctx, x, y, 1, 1, &px)) {
    return 0;
  }
  *out_px = px;
  conf_sig_mix_u32(ctx, (uint32_t)px);
  return 1;
}

int conf_rgb565_near(uint16_t actual, uint8_t exp_r, uint8_t exp_g, uint8_t exp_b, int tol_rgb8) {
  uint8_t ar, ag, ab;
  int dr, dg, db;
  conf_unpack_rgb565(actual, &ar, &ag, &ab);
  dr = (int)ar - (int)exp_r;
  dg = (int)ag - (int)exp_g;
  db = (int)ab - (int)exp_b;
  if (dr < 0) dr = -dr;
  if (dg < 0) dg = -dg;
  if (db < 0) db = -db;
  return (dr <= tol_rgb8 && dg <= tol_rgb8 && db <= tol_rgb8) ? 1 : 0;
}

void conf_sig_mix_u32(ConfContext* ctx, uint32_t v) {
  /* FNV-1a 32-bit mixing for compact differential probe signatures */
  ctx->cur_sig ^= v;
  ctx->cur_sig *= 16777619u;
}

void conf_set_detail(ConfContext* ctx, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(ctx->cur_detail, sizeof(ctx->cur_detail), fmt, ap);
  va_end(ap);
}

void conf_download_tex_table(GrChipID_t tmu, GrTexTable_t type, void* data) {
#if GLIDE_VERSION == 3
  (void)tmu;
  grTexDownloadTable(type, data);
#else
  grTexDownloadTable(tmu, type, data);
#endif
}

void conf_download_tex_table_partial(GrChipID_t tmu, GrTexTable_t type,
                                     void* data, int start, int end) {
#if GLIDE_VERSION == 3
  (void)tmu;
  grTexDownloadTablePartial(type, data, start, end);
#else
  grTexDownloadTablePartial(tmu, type, data, start, end);
#endif
}

void conf_select_ncc_table(GrChipID_t tmu, GrNCCTable_t table) {
#if GLIDE_VERSION == 3
  (void)tmu;
  grTexNCCTable(table);
#else
  grTexNCCTable(tmu, table);
#endif
}

void conf_dump_backbuffer_ppm(ConfContext* ctx, const char* test_id) {
  int w = ctx->caps.screen_w > 0 ? ctx->caps.screen_w : 640;
  int h = ctx->caps.screen_h > 0 ? ctx->caps.screen_h : 480;
  uint16_t* row_buf = NULL;
  uint8_t* rgb_row = NULL;
  char path[512];
  char safe_id[128];
  size_t i;
  FILE* fp;
  int y, x;

  if (!ctx->dump_fail_ppm || !ctx->caps.lfb_readback_ok || !test_id) {
    return;
  }
  for (i = 0; i + 1 < sizeof(safe_id) && test_id[i] != '\0'; ++i) {
    char c = test_id[i];
    safe_id[i] = (isalnum((unsigned char)c) || c == '_' || c == '-') ? c : '_';
  }
  safe_id[i] = '\0';

  if (ctx->ppm_dir[0] != '\0') {
    snprintf(path, sizeof(path), "%s/fail_%s.ppm", ctx->ppm_dir, safe_id);
  } else {
    snprintf(path, sizeof(path), "fail_%s.ppm", safe_id);
  }

  row_buf = (uint16_t*)malloc((size_t)w * sizeof(uint16_t));
  rgb_row = (uint8_t*)malloc((size_t)w * 3u);
  if (!row_buf || !rgb_row) {
    free(row_buf);
    free(rgb_row);
    return;
  }

  fp = fopen(path, "wb");
  if (!fp) {
    free(row_buf);
    free(rgb_row);
    return;
  }
  fprintf(fp, "P6\n%d %d\n255\n", w, h);
  for (y = 0; y < h; ++y) {
    if (!conf_read_backbuffer_rect(ctx, 0, y, w, 1, row_buf)) {
      memset(row_buf, 0, (size_t)w * sizeof(uint16_t));
    }
    for (x = 0; x < w; ++x) {
      conf_unpack_rgb565(row_buf[x], &rgb_row[x * 3], &rgb_row[x * 3 + 1], &rgb_row[x * 3 + 2]);
    }
    fwrite(rgb_row, 1, (size_t)w * 3u, fp);
  }
  fclose(fp);
  free(row_buf);
  free(rgb_row);
}
