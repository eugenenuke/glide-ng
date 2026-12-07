/*
 * glide_conformance - Clean-room 3dfx Glide 2.x / 3.x Conformance Test Suite
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Pure C99, zero external assets (all geometry and textures generated
 * procedurally). Builds for Linux (libglide2x.so / libglide3x.so),
 * Win32 (glide2x.dll / glide3x.dll), and DOS/32 CauseWay (GLIDE2X.OVL).
 */
#ifndef GLIDE_CONFORMANCE_H
#define GLIDE_CONFORMANCE_H

#include "glide_tool_platform.h"
#include "glide2_dos_ovl.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>

/* Portable LOD & aspect ratio constants across Glide 2.x and Glide 3.x */
#if GLIDE_VERSION == 3
#  define CONF_LOD_256     GR_LOD_LOG2_256
#  define CONF_LOD_128     GR_LOD_LOG2_128
#  define CONF_LOD_64      GR_LOD_LOG2_64
#  define CONF_LOD_32      GR_LOD_LOG2_32
#  define CONF_LOD_16      GR_LOD_LOG2_16
#  define CONF_LOD_8       GR_LOD_LOG2_8
#  define CONF_LOD_4       GR_LOD_LOG2_4
#  define CONF_LOD_2       GR_LOD_LOG2_2
#  define CONF_LOD_1       GR_LOD_LOG2_1
#  define CONF_ASPECT_8x1  GR_ASPECT_LOG2_8x1
#  define CONF_ASPECT_4x1  GR_ASPECT_LOG2_4x1
#  define CONF_ASPECT_2x1  GR_ASPECT_LOG2_2x1
#  define CONF_ASPECT_1x1  GR_ASPECT_LOG2_1x1
#  define CONF_ASPECT_1x2  GR_ASPECT_LOG2_1x2
#  define CONF_ASPECT_1x4  GR_ASPECT_LOG2_1x4
#  define CONF_ASPECT_1x8  GR_ASPECT_LOG2_1x8
#else
#  define CONF_LOD_256     GR_LOD_256
#  define CONF_LOD_128     GR_LOD_128
#  define CONF_LOD_64      GR_LOD_64
#  define CONF_LOD_32      GR_LOD_32
#  define CONF_LOD_16      GR_LOD_16
#  define CONF_LOD_8       GR_LOD_8
#  define CONF_LOD_4       GR_LOD_4
#  define CONF_LOD_2       GR_LOD_2
#  define CONF_LOD_1       GR_LOD_1
#  define CONF_ASPECT_8x1  GR_ASPECT_8x1
#  define CONF_ASPECT_4x1  GR_ASPECT_4x1
#  define CONF_ASPECT_2x1  GR_ASPECT_2x1
#  define CONF_ASPECT_1x1  GR_ASPECT_1x1
#  define CONF_ASPECT_1x2  GR_ASPECT_1x2
#  define CONF_ASPECT_1x4  GR_ASPECT_1x4
#  define CONF_ASPECT_1x8  GR_ASPECT_1x8
#endif

#ifndef GR_WDEPTHVALUE_FARTHEST
#  define GR_WDEPTHVALUE_FARTHEST 0xFFFFu
#endif
#ifndef GR_ZDEPTHVALUE_FARTHEST
#  define GR_ZDEPTHVALUE_FARTHEST 0x0000u
#endif
#ifndef GR_ZDEPTHVALUE_NEAREST
#  define GR_ZDEPTHVALUE_NEAREST 0xFFFFu
#endif

#if GLIDE_VERSION == 3
#  define CONF_FOG_TABLE_SIZE         64
#  define CONF_FOG_WITH_TABLE         GR_FOG_WITH_TABLE_ON_Q
#  define CONF_FOG_WITH_ITER_ALPHA    GR_FOG_WITH_ITERATED_ALPHA_EXT
#  define conf_finish()               grFinish()
#else
#  define CONF_FOG_TABLE_SIZE         GR_FOG_TABLE_SIZE
#  define CONF_FOG_WITH_TABLE         GR_FOG_WITH_TABLE
#  define CONF_FOG_WITH_ITER_ALPHA    GR_FOG_WITH_ITERATED_ALPHA
#  define conf_finish()               grSstIdle()
#endif

/* Unified vertex type */
#if GLIDE_VERSION == 3
typedef struct ConfVertex {
  float x, y;
  float ooz;
  float oow;
  float r, g, b, a;
  float s0, t0;
  float s1, t1;
  float fog;
} ConfVertex;
#else
typedef GrVertex ConfVertex;
#endif

/* Test outcome classification */
typedef enum ConfStatus {
  CONF_PASS    = 0,
  CONF_FAIL    = 1,
  CONF_WARN    = 2, /* Minor tolerance/quirk difference */
  CONF_SKIP    = 3, /* Capability not supported by target hardware/profile */
  CONF_BLOCKED = 4  /* Prerequisite failed (e.g., LFB readback broken) */
} ConfStatus;

/* Discovered runtime capabilities */
typedef struct ConfCaps {
  int   glide_api_major;      /* 2 or 3 */
  char  loader_source[256];   /* Path / library name */
  char  version_str[128];     /* grGlideGetVersion / grGetString(GR_VERSION) */
  char  hardware_str[128];    /* Card name */
  char  renderer_str[128];    /* Renderer / wrapper string if available */
  char  vendor_str[128];      /* Vendor string if available */
  char  extensions_str[512];  /* Glide 3.x GR_EXTENSION string */
  int   num_boards;
  int   num_tmu;
  int   fb_ram_kb;
  int   tmu_ram_kb;
  int   screen_w;
  int   screen_h;
  int   max_tex_size;
  int   lfb_read_region_ok;   /* Preflight: grLfbReadRegion works */
  int   lfb_lock_read_ok;     /* Preflight: grLfbLock(READ_ONLY) works */
  int   lfb_readback_ok;      /* Either ReadRegion or Lock(READ_ONLY) works */
  int   aux_readback_ok;      /* AUXBUFFER readback works */
  int   has_ext_texfmt;       /* VSA-100 TEXFMT */
  int   has_ext_combine;      /* VSA-100 COMBINE */
  int   has_ext_pixext;       /* VSA-100 PIXEXT */
  int   has_ext_texbuf;       /* VSA-100 TEXTUREBUFFER */
  int   has_ext_texuma;       /* VSA-100 TEXUMA */
  int   has_ext_getgamma;     /* VSA-100 GETGAMMA */
  int   has_ext_chromarange;  /* CHROMARANGE */
  int   has_ext_texchroma;    /* TEXCHROMA */
  int   has_ext_fogcoord;     /* FOGCOORD */
  int   has_ext_pal6666;      /* PALETTE6666 */
  int   is_open;
#if GLIDE_VERSION == 3
  GrContext_t ctx;
#endif
} ConfCaps;

/* Per-test result record */
typedef struct ConfTestResult {
  const char* id;
  const char* suite;
  const char* title;
  const char* expected;
  const char* source_of_truth;
  ConfStatus  status;
  double      elapsed_ms;
  char        detail[512];
  uint32_t    probe_sig; /* Compact hash of sampled pixels/values for diffing */
} ConfTestResult;

/* Shared runner context passed into every test function */
typedef struct ConfContext {
  ConfCaps caps;
  int      strict;
  int      verbose;
  int      dump_fail_ppm;
  char     ppm_dir[256];
  /* Current test working state */
  char     cur_detail[512];
  uint32_t cur_sig;
} ConfContext;

typedef ConfStatus (*ConfTestFn)(ConfContext* ctx);

typedef struct ConfTestCase {
  const char* id;
  const char* suite;
  const char* title;
  int         needs_lfb_readback;
  ConfTestFn  fn;
  int         is_destructive_reopen;
} ConfTestCase;

/* --- Platform / window helpers --- */
int  conf_open_window_fmt(ConfContext* ctx, GrColorFormat_t fmt, GrOriginLocation_t origin);
int  conf_open_window(ConfContext* ctx, GrOriginLocation_t origin);
#if defined(_WIN32)
FxU32 conf_ensure_win32_hwnd(int w, int h);
#endif
void conf_close_window(ConfContext* ctx);
void conf_shutdown_platform(void);
void conf_setup_vertex_layout(void);
void conf_reset_render_state(ConfContext* ctx);

/* --- Vertex & drawing helpers --- */
void conf_set_vert(ConfVertex* v, float x, float y, float ooz, float oow,
                   float r, float g, float b, float a,
                   float s0, float t0, float s1, float t1);
void conf_draw_quad(float x0, float y0, float x1, float y1,
                    float ooz, float oow,
                    float r, float g, float b, float a);
void conf_draw_tex_quad(float x0, float y0, float x1, float y1,
                        float ooz, float oow,
                        float r, float g, float b, float a,
                        float s0, float t0, float s1, float t1);
void conf_draw_tex2_quad(float x0, float y0, float x1, float y1,
                         float ooz, float oow,
                         float r, float g, float b, float a,
                         float s0, float t0, float s1, float t1,
                         float u0, float v0, float u1, float v1);

/* --- RGB565 & readback helpers --- */
uint16_t conf_pack_rgb565(uint8_t r, uint8_t g, uint8_t b);
void     conf_unpack_rgb565(uint16_t px, uint8_t* r, uint8_t* g, uint8_t* b);
int      conf_read_backbuffer_pixel(ConfContext* ctx, int x, int y, uint16_t* out_px);
int      conf_read_backbuffer_rect(ConfContext* ctx, int x, int y, int w, int h, uint16_t* out_buf);
int      conf_rgb565_near(uint16_t actual, uint8_t exp_r, uint8_t exp_g, uint8_t exp_b, int tol_rgb8);
void     conf_sig_mix_u32(ConfContext* ctx, uint32_t v);
void     conf_set_detail(ConfContext* ctx, const char* fmt, ...);
void     conf_dump_backbuffer_ppm(ConfContext* ctx, const char* test_id);

/* --- Glide 2/3 texture table download shims --- */
void conf_download_tex_table(GrChipID_t tmu, GrTexTable_t type, void* data);
void conf_download_tex_table_partial(GrChipID_t tmu, GrTexTable_t type,
                                     void* data, int start, int end);
void conf_select_ncc_table(GrChipID_t tmu, GrNCCTable_t table);

/* --- Test suite registration getters --- */
const ConfTestCase* conf_get_abi_tests(int* out_count);
const ConfTestCase* conf_get_gu_tests(int* out_count);
const ConfTestCase* conf_get_raster_tests(int* out_count);
const ConfTestCase* conf_get_combine_fog_tests(int* out_count);
const ConfTestCase* conf_get_tex_lfb_tests(int* out_count);
const ConfTestCase* conf_get_vsa100_tests(int* out_count);

/* --- Status string & CIS-style spec metadata --- */
const char* conf_status_str(ConfStatus s);
void conf_lookup_test_spec(const char* id, const char** out_expected,
                           const char** out_source);

#endif /* GLIDE_CONFORMANCE_H */
