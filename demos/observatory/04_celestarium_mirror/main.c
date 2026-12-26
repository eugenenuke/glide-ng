/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Chapter IV: The Grand VSA-100 Celestarium & Scrying Mirror
 * (obs_04_celestarium)
 *
 * The Amber & Chrome Observatory - Glide 3.x + VSA-100 (Voodoo5) Finale.
 *
 * Showcases:
 *   1. All 6 VSA-100 TEXFMT formats simultaneously in unified TEXUMA memory:
 *        - Monolith 1: GR_TEXFMT_ARGB_CMP_FXT1  (carved star-chart stonework)
 *        - Monolith 2: GR_TEXFMT_ARGB_CMP_DXT1  (1-bit alpha cutout brass cage)
 *        - Monolith 3: GR_TEXFMT_ARGB_CMP_DXT3  (sharp-alpha calibration runes)
 *        - Monolith 4: GR_TEXFMT_ARGB_CMP_DXT5  (feathered astral nebula glass)
 *        - Monolith 5: GR_TEXFMT_ARGB_8888      (lossless Shield heraldry crest)
 *        - Monolith 6: GR_TEXFMT_YUYV_422       (chroma-subsampled amber tapestry)
 *   2. Live 256x256 TEXTUREBUFFER Render-to-Texture (grTextureBufferExt +
 *      grTextureAuxBufferExt + grAuxBufferExt) driving a gilded Scrying Mirror.
 *   3. 4x Spatial FSAA (grSstWinOpenExt(GR_PIXFMT_AA_4_ARGB_8888) +
 *      grTBufferWriteMaskExt) with grClipWindow 1x vs 4x split-screen wipe.
 *   4. 8-bit Hardware Stencil Shadow Volumes (obs_extrude_shadow_volume).
 *   5. 4-Input COMBINE (grColorCombineExt shift=1 2x overbright rim glints +
 *      grAlphaBlendFunctionExt SUB/REVSUB), TEXMIRROR dome vaulting,
 *      FOGCOORD astral indigo-gold mist, and GR_CLIP_COORDS.
 *   6. Crisp RGB565 LFB HUD (obs_hud.h) & interactive 1-6 / F1-F6 toggles.
 *
 * Pure C99. Builds cleanly on Linux and Win32 MinGW-w64 with -Werror.
 */

#include <glide.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "obs_cli.h"
#include "obs_geom.h"
#include "obs_hud.h"
#include "obs_math.h"
#include "obs_texgen.h"

/* =========================================================================
 * Constants & VSA-100 Extension Function Pointer Table
 * ========================================================================= */

#define OBS06_TEX_DIM      128
#define OBS06_RTT_DIM      256
#define OBS06_NUM_MONOLITHS 6
#define OBS06_MIRROR_Z     8.40f
#define OBS06_MIRROR_Y     3.40f
#define OBS06_MIRROR_W     7.20f
#define OBS06_MIRROR_H     5.20f
#define OBS06_DOME_RADIUS  14.5f
#define OBS06_ORBIT_RADIUS 4.10f

typedef GrContext_t (FX_CALL *PfnSstWinOpenExt)(
    AnyPtr, GrScreenResolution_t, GrScreenRefresh_t, GrColorFormat_t,
    GrOriginLocation_t, GrPixelFormat_t, int, int);
typedef void (FX_CALL *PfnTBufferWriteMaskExt)(FxU32);
typedef void (FX_CALL *PfnStencilFuncExt)(GrCmpFnc_t, GrStencil_t, GrStencil_t);
typedef void (FX_CALL *PfnStencilMaskExt)(GrStencil_t);
typedef void (FX_CALL *PfnStencilOpExt)(GrStencilOp_t, GrStencilOp_t, GrStencilOp_t);
typedef void (FX_CALL *PfnBufferClearExt)(GrColor_t, GrAlpha_t, FxU32, GrStencil_t);
typedef void (FX_CALL *PfnColorMaskExt)(FxBool, FxBool, FxBool, FxBool);
typedef void (FX_CALL *PfnColorCombineExt)(
    GrCCUColor_t, GrCombineMode_t, GrCCUColor_t, GrCombineMode_t,
    GrCCUColor_t, FxBool, GrCCUColor_t, FxBool, FxU32, FxBool);
typedef void (FX_CALL *PfnAlphaCombineExt)(
    GrACUColor_t, GrCombineMode_t, GrACUColor_t, GrCombineMode_t,
    GrACUColor_t, FxBool, GrACUColor_t, FxBool, FxU32, FxBool);
typedef void (FX_CALL *PfnTexColorCombineExt)(
    GrChipID_t, GrTCCUColor_t, GrCombineMode_t, GrTCCUColor_t, GrCombineMode_t,
    GrTCCUColor_t, FxBool, GrTCCUColor_t, FxBool, FxU32, FxBool);
typedef void (FX_CALL *PfnConstantColorValueExt)(GrChipID_t, GrColor_t);
typedef void (FX_CALL *PfnAlphaBlendFunctionExt)(
    GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t,
    GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t);
typedef void (FX_CALL *PfnTextureBufferExt)(
    GrChipID_t, FxU32, GrLOD_t, GrLOD_t, GrAspectRatio_t,
    GrTextureFormat_t, FxU32);
typedef void (FX_CALL *PfnTextureAuxBufferExt)(
    GrChipID_t, FxU32, GrLOD_t, GrLOD_t, GrAspectRatio_t,
    GrTextureFormat_t, FxU32);
typedef void (FX_CALL *PfnAuxBufferExt)(GrBuffer_t);

typedef struct VsaExtProcs {
  int has_pixext;
  int has_combine;
  int has_texfmt;
  int has_texuma;
  int has_texbuf;
  int has_texmirror;
  int has_fogcoord;

  PfnSstWinOpenExt         win_open_ext;
  PfnTBufferWriteMaskExt   tbuf_write_mask;
  PfnStencilFuncExt        stencil_func;
  PfnStencilMaskExt        stencil_mask;
  PfnStencilOpExt          stencil_op;
  PfnBufferClearExt        buffer_clear_ext;
  PfnColorMaskExt          color_mask_ext;
  PfnColorCombineExt       color_combine_ext;
  PfnAlphaCombineExt       alpha_combine_ext;
  PfnTexColorCombineExt    tex_color_combine_ext;
  PfnConstantColorValueExt const_color_ext;
  PfnAlphaBlendFunctionExt alpha_blend_ext;
  PfnTextureBufferExt      tex_buf_ext;
  PfnTextureAuxBufferExt   tex_aux_buf_ext;
  PfnAuxBufferExt          aux_buf_ext;
} VsaExtProcs;

/* Glide 3.x GR_CLIP_COORDS vertex layout */
typedef struct ClipVert {
  float x, y, z, w;      /* GR_PARAM_XY (0), GR_PARAM_Z (8), GR_PARAM_W (12) */
  float r, g, b, a;      /* GR_PARAM_RGB (16), GR_PARAM_A (28) */
  float s0, t0;          /* GR_PARAM_ST0 (32) */
  float fog;             /* GR_PARAM_FOG_EXT (40) */
} ClipVert;

typedef struct TexSlot {
  FxU32     addr;
  GrTexInfo info;
} TexSlot;

typedef enum RttMode {
  RTT_LIVE   = 0,
  RTT_FROZEN = 1,
  RTT_BYPASS = 2
} RttMode;

typedef struct DemoState {
  int     fsaa_wipe;      /* 1 = 1x vs 4x split-screen wipe, 0 = full 4x FSAA */
  RttMode rtt_mode;       /* Live / Frozen / Bypass */
  int     rtt_rendered;   /* 1 once at least one RTT frame has been drawn */
  int     stencil_on;     /* 1 = 8-bit stencil shadow volumes enabled */
  int     overbright_on;  /* 1 = 2x overbright COMBINE + SUB/REVSUB rim */
  int     fog_on;         /* 1 = FOGCOORD astral mist enabled */
  int     inspect_idx;    /* 0 = overview, 1..6 = close-up on monolith 1..6 */
  int     paused;
  int     show_hud;
  float   sim_time;
  float   fps;
} DemoState;

static const char* kMonolithNames[OBS06_NUM_MONOLITHS] = {
  "1:FXT1 STONE",
  "2:DXT1 CUTOUT",
  "3:DXT3 RUNES",
  "4:DXT5 NEBULA",
  "5:ARGB8888 CREST",
  "6:YUYV422 TAPESTRY"
};

static const char* kMonolithSpecs[OBS06_NUM_MONOLITHS] = {
  "GR_TEXFMT_ARGB_CMP_FXT1 (4 BPP CC_MIXED)",
  "GR_TEXFMT_ARGB_CMP_DXT1 (4 BPP 1-BIT ALPHA C0<=C1)",
  "GR_TEXFMT_ARGB_CMP_DXT3 (8 BPP EXPLICIT 4-BIT ALPHA)",
  "GR_TEXFMT_ARGB_CMP_DXT5 (8 BPP INTERPOLATED ALPHA)",
  "GR_TEXFMT_ARGB_8888 (32 BPP LOSSLESS HERALDRY)",
  "GR_TEXFMT_YUYV_422 (16 BPP BT.601 CHROMA 4:2:2)"
};

/* =========================================================================
 * Extension Loader & Resolution Mapping
 * ========================================================================= */

static int has_ext_token(const char* ext_str, const char* token) {
  char needle[64];
  if (!ext_str || !token) return 0;
  snprintf(needle, sizeof(needle), " %s ", token);
  if (strstr(ext_str, needle) != NULL) return 1;
  return strstr(ext_str, token) != NULL;
}

static void load_proc(void* dst_fn_ptr, const char* name) {
  GrProc p = grGetProcAddress((char*)name);
  if (p != NULL) {
    memcpy(dst_fn_ptr, &p, sizeof(p));
  }
}

static void init_vsa_procs(VsaExtProcs* ext) {
  const char* ext_str = grGetString(GR_EXTENSION);
  memset(ext, 0, sizeof(*ext));

  ext->has_pixext    = has_ext_token(ext_str, "PIXEXT");
  ext->has_combine   = has_ext_token(ext_str, "COMBINE");
  ext->has_texfmt    = has_ext_token(ext_str, "TEXFMT");
  ext->has_texuma    = has_ext_token(ext_str, "TEXUMA");
  ext->has_texbuf    = has_ext_token(ext_str, "TEXTUREBUFFER");
  ext->has_texmirror = has_ext_token(ext_str, "TEXMIRROR");
  ext->has_fogcoord  = has_ext_token(ext_str, "FOGCOORD");

  load_proc(&ext->win_open_ext,          "grSstWinOpenExt");
  load_proc(&ext->tbuf_write_mask,       "grTBufferWriteMaskExt");
  load_proc(&ext->stencil_func,          "grStencilFuncExt");
  load_proc(&ext->stencil_mask,          "grStencilMaskExt");
  load_proc(&ext->stencil_op,            "grStencilOpExt");
  load_proc(&ext->buffer_clear_ext,      "grBufferClearExt");
  load_proc(&ext->color_mask_ext,        "grColorMaskExt");
  load_proc(&ext->color_combine_ext,     "grColorCombineExt");
  load_proc(&ext->alpha_combine_ext,     "grAlphaCombineExt");
  load_proc(&ext->tex_color_combine_ext, "grTexColorCombineExt");
  load_proc(&ext->const_color_ext,       "grConstantColorValueExt");
  load_proc(&ext->alpha_blend_ext,       "grAlphaBlendFunctionExt");
  load_proc(&ext->tex_buf_ext,           "grTextureBufferExt");
  load_proc(&ext->tex_aux_buf_ext,       "grTextureAuxBufferExt");
  load_proc(&ext->aux_buf_ext,           "grAuxBufferExt");
}

static GrScreenResolution_t res_to_glide_enum(int width) {
  if (width == 800)  return GR_RESOLUTION_800x600;
  if (width == 1024) return GR_RESOLUTION_1024x768;
  if (width == 1280) return GR_RESOLUTION_1280x1024;
  return GR_RESOLUTION_640x480;
}

/* =========================================================================
 * Procedural Texture Generators (Chapter IV Specialty Surfaces)
 * ========================================================================= */

/* Monolith 3 (DXT3): Sharp-alpha glowing amber calibration runes on dark glass */
static void gen_tex_dxt3_runes(uint32_t* dst, int w, int h) {
  int x, y;
  obs_tex_runes_decal(dst, w, h);
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h - 0.5f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w - 0.5f;
      int frame = (obs_fabsf(fu) > 0.44f || obs_fabsf(fv) > 0.44f);
      uint32_t c = dst[y * w + x];
      if (frame) {
        dst[y * w + x] = obs_argb_f(1.0f, 0.86f, 0.64f, 0.22f);
      } else if (obs_argb_a(c) < 32u) {
        /* Sharp step-alpha translucent indigo-amber glass panel */
        int band = ((x / 16 + y / 16) & 1);
        float a = band ? 0.52f : 0.28f;
        dst[y * w + x] = obs_argb_f(a, 0.24f, 0.18f, 0.42f);
      }
    }
  }
}

/* Monolith 4 (DXT5): Smoothly alpha-feathered astral nebula glass */
static void gen_tex_dxt5_nebula(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h;
    float dy = fv - 0.5f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w;
      float dx = fu - 0.5f;
      float dist = obs_sqrtf(dx * dx + dy * dy) * 2.0f;
      float fbm = obs_fbm_tile(fu, fv, 4, 4, 919u);
      float swirl = 0.5f + 0.5f * obs_sinf(obs_atan2f(dy, dx) * 3.0f + dist * 6.0f + fbm * 4.0f);
      /* Smooth radial alpha feathering tailored for DXT5 interpolated alpha */
      float alpha = obs_clampf((1.0f - obs_smoothstepf(0.18f, 0.98f, dist)) * (0.45f + 0.55f * swirl), 0.08f, 0.96f);
      float r = obs_clampf(0.18f + 0.85f * swirl * fbm, 0.0f, 1.0f);
      float g = obs_clampf(0.16f + 0.55f * swirl + 0.25f * fbm, 0.0f, 1.0f);
      float b = obs_clampf(0.42f + 0.58f * (1.0f - swirl * 0.4f), 0.0f, 1.0f);
      if (obs_fabsf(dx) > 0.46f || obs_fabsf(dy) > 0.46f) {
        alpha = 0.95f;
        r = 0.78f; g = 0.62f; b = 0.28f;
      }
      dst[y * w + x] = obs_argb_f(alpha, r, g, b);
    }
  }
}

/* Monolith 5 (ARGB_8888): Lossless Chrome & Amber Shield Crest on obsidian plate */
static void gen_tex_argb8888_crest(uint32_t* dst, int w, int h) {
  int x, y;
  obs_tex_shield_crest(dst, w, h);
  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      uint32_t c = dst[y * w + x];
      if (obs_argb_a(c) == 0u) {
        int border = (x < 4 || y < 4 || x >= w - 4 || y >= h - 4);
        if (border) {
          dst[y * w + x] = obs_argb_f(1.0f, 0.80f, 0.84f, 0.92f);
        } else {
          float g = obs_fbm_tile(fu, fv, 6, 3, 1021u);
          dst[y * w + x] = obs_argb_f(1.0f, 0.10f + 0.08f * g,
                                      0.12f + 0.09f * g, 0.22f + 0.14f * g);
        }
      }
    }
  }
}

/* Monolith 6 (YUYV_422): Rich warm brass & amber astronomical tapestry */
static void gen_tex_yuyv_tapestry(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float weave = 0.88f + 0.12f * obs_sinf((float)x * 1.57f) * obs_cosf((float)y * 1.57f);
      float wave = obs_sinf(fu * OBS_TWO_PI * 2.0f + obs_sinf(fv * OBS_TWO_PI * 3.0f));
      float dx = fu - 0.5f;
      float dy = fv - 0.5f;
      float dist = obs_sqrtf(dx * dx + dy * dy);
      int sun = (dist < 0.18f);
      int rays = (dist >= 0.18f && dist < 0.34f &&
                  obs_fabsf(obs_sinf(obs_atan2f(dy, dx) * 8.0f)) < 0.30f);
      float r, g, b;
      if (sun || rays) {
        r = 0.96f; g = 0.72f; b = 0.20f;
      } else {
        float t = 0.5f + 0.5f * wave;
        r = obs_lerpf(0.48f, 0.84f, t);
        g = obs_lerpf(0.16f, 0.44f, t);
        b = obs_lerpf(0.10f, 0.18f, t);
      }
      dst[y * w + x] = obs_argb_f(1.0f,
                                  obs_clampf(r * weave, 0.0f, 1.0f),
                                  obs_clampf(g * weave, 0.0f, 1.0f),
                                  obs_clampf(b * weave, 0.0f, 1.0f));
    }
  }
}

/* Celestial Dome Trim (TEXMIRROR): Indigo starfield with gilded ribs */
static void gen_tex_celestial_dome(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float n = obs_fbm_tile(fu, fv, 4, 3, 1301u);
      float r = 0.06f + 0.08f * n + 0.12f * (1.0f - fv);
      float g = 0.08f + 0.09f * n + 0.08f * (1.0f - fv);
      float b = 0.18f + 0.18f * n + 0.16f * fv;
      /* Gilded meridian rib along u=0 edge (mirrored cleanly by TEXMIRROR) */
      if (fu < 0.055f || obs_fabsf(fv - 0.50f) < 0.025f || fv < 0.04f) {
        r = 0.78f; g = 0.60f; b = 0.24f;
      } else {
        uint32_t hval = obs_hash2u((uint32_t)x, (uint32_t)y, 7717u);
        if ((hval & 0xFFu) == 0u) {
          r = 1.0f; g = 0.90f; b = 0.65f;
        }
      }
      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(r, 0.0f, 1.0f),
                                  obs_clampf(g, 0.0f, 1.0f),
                                  obs_clampf(b, 0.0f, 1.0f));
    }
  }
}

/* =========================================================================
 * Procedural Geodesic-Style Sphere Builder for Central Celestial Sphere
 * ========================================================================= */

static int append_uv_sphere(ObsMesh* m, ObsVec3 center, float radius,
                            int rings, int sectors, uint32_t color) {
  int r, s;
  uint32_t base_v;
  if (rings < 4) rings = 4;
  if (sectors < 8) sectors = 8;

  if (!obs_mesh_reserve(m, m->vert_count + (uint32_t)((rings + 1) * (sectors + 1)),
                        m->index_count + (uint32_t)(rings * sectors * 6))) {
    return 0;
  }

  base_v = m->vert_count;
  for (r = 0; r <= rings; ++r) {
    float v = (float)r / (float)rings;
    float phi = (v - 0.5f) * OBS_PI; /* -PI/2 .. +PI/2 */
    float cp = obs_cosf(phi);
    float sp = obs_sinf(phi);
    for (s = 0; s <= sectors; ++s) {
      float u = (float)s / (float)sectors;
      float theta = u * OBS_TWO_PI;
      ObsVec3 n = obs_vec3(cp * obs_cosf(theta), sp, cp * obs_sinf(theta));
      ObsVec3 p = obs_vec3_add(center, obs_vec3_scale(n, radius));
      obs_mesh_push_vert(m, p, n, u, 1.0f - v, color);
    }
  }
  for (r = 0; r < rings; ++r) {
    for (s = 0; s < sectors; ++s) {
      uint32_t i0 = base_v + (uint32_t)(r * (sectors + 1) + s);
      uint32_t i1 = base_v + (uint32_t)((r + 1) * (sectors + 1) + s);
      obs_mesh_push_quad(m, i0, i1, i1 + 1u, i0 + 1u);
    }
  }
  return 1;
}

static int append_octagonal_floor(ObsMesh* m, float radius, int segs,
                                  uint32_t color) {
  int i;
  uint32_t center_v;
  if (segs < 8) segs = 8;
  center_v = obs_mesh_push_vert(m, obs_vec3(0.0f, 0.0f, 0.0f),
                                obs_vec3(0.0f, 1.0f, 0.0f), 0.0f, 0.0f, color);
  for (i = 0; i < segs; ++i) {
    float a0 = (float)i * OBS_TWO_PI / (float)segs;
    float a1 = (float)(i + 1) * OBS_TWO_PI / (float)segs;
    ObsVec3 p0 = obs_vec3(obs_cosf(a0) * radius, 0.0f, obs_sinf(a0) * radius);
    ObsVec3 p1 = obs_vec3(obs_cosf(a1) * radius, 0.0f, obs_sinf(a1) * radius);
    uint32_t v0 = obs_mesh_push_vert(m, p0, obs_vec3(0.0f, 1.0f, 0.0f),
                                     p0.x * 0.28f, p0.z * 0.28f, color);
    uint32_t v1 = obs_mesh_push_vert(m, p1, obs_vec3(0.0f, 1.0f, 0.0f),
                                     p1.x * 0.28f, p1.z * 0.28f, color);
    obs_mesh_push_tri(m, center_v, v1, v0);
  }
  return 1;
}

/* =========================================================================
 * Unified TEXUMA Texture Pool Manager
 * ========================================================================= */

typedef struct TexPool {
  TexSlot monolith[OBS06_NUM_MONOLITHS];
  TexSlot dome;
  TexSlot floor_marble;
  TexSlot chrome_env;
  TexSlot brass_metal;
  TexSlot rtt_color;
  FxU32   rtt_aux_addr;
  FxU32   total_bytes;
} TexPool;

static FxU32 align_up(FxU32 val, FxU32 align) {
  if (align <= 1u) return val;
  return (val + align - 1u) & ~(align - 1u);
}

static void upload_tex_slot(TexSlot* slot, FxU32* cursor, FxU32 align,
                            GrLOD_t lod, GrTextureFormat_t fmt, void* data) {
  FxU32 req;
  slot->info.smallLodLog2    = lod;
  slot->info.largeLodLog2    = lod;
  slot->info.aspectRatioLog2 = GR_ASPECT_LOG2_1x1;
  slot->info.format          = fmt;
  slot->info.data            = data;

  *cursor = align_up(*cursor, align);
  slot->addr = *cursor;
  if (data != NULL) {
    grTexDownloadMipMap(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  }
  req = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  if (req < 256u) req = 256u;
  *cursor += req;
}

static int build_texture_pool(TexPool* pool, const VsaExtProcs* ext) {
  const int dim = OBS06_TEX_DIM;
  const size_t px_count = (size_t)dim * (size_t)dim;
  uint32_t* rgba = (uint32_t*)malloc(px_count * sizeof(uint32_t));
  uint8_t*  buf  = (uint8_t*)malloc(px_count * 4u);
  FxI32 tex_align_i = 256;
  FxU32 tex_align = 256u;
  FxU32 cursor;

  if (!rgba || !buf) {
    free(rgba);
    free(buf);
    return 0;
  }

  memset(pool, 0, sizeof(*pool));
  if (ext->has_texuma) {
    grEnable(GR_TEXTURE_UMA_EXT);
  }
  grGet(GR_TEXTURE_ALIGN, sizeof(tex_align_i), &tex_align_i);
  if (tex_align_i > 0) tex_align = (FxU32)tex_align_i;
  if (tex_align < 256u) tex_align = 256u;

  cursor = grTexMinAddress(GR_TMU0);

  /* Monolith 1: FXT1 carved star-chart stonework */
  obs_tex_masonry(rgba, dim, dim);
  if (ext->has_texfmt) {
    obs_encode_fxt1(rgba, dim, dim, buf, 0);
    upload_tex_slot(&pool->monolith[0], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_CMP_FXT1, buf);
  } else {
    obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[0], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);
  }

  /* Monolith 2: DXT1 1-bit alpha cutout perforated brass cage */
  obs_tex_filigree_grate(rgba, dim, dim, 0);
  if (ext->has_texfmt) {
    obs_encode_dxt1(rgba, dim, dim, buf, 1);
    upload_tex_slot(&pool->monolith[1], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_CMP_DXT1, buf);
  } else {
    obs_encode_argb1555(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[1], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_1555, buf);
  }

  /* Monolith 3: DXT3 explicit 4-bit alpha calibration runes */
  gen_tex_dxt3_runes(rgba, dim, dim);
  if (ext->has_texfmt) {
    obs_encode_dxt3(rgba, dim, dim, buf);
    upload_tex_slot(&pool->monolith[2], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_CMP_DXT3, buf);
  } else {
    obs_encode_argb4444(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[2], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_4444, buf);
  }

  /* Monolith 4: DXT5 smoothly interpolated alpha astral nebula glass */
  gen_tex_dxt5_nebula(rgba, dim, dim);
  if (ext->has_texfmt) {
    obs_encode_dxt5(rgba, dim, dim, buf);
    upload_tex_slot(&pool->monolith[3], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_CMP_DXT5, buf);
  } else {
    obs_encode_argb4444(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[3], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_4444, buf);
  }

  /* Monolith 5: ARGB_8888 lossless Chrome & Amber Shield heraldry crest */
  gen_tex_argb8888_crest(rgba, dim, dim);
  if (ext->has_texfmt) {
    obs_encode_argb8888(rgba, dim, dim, (uint32_t*)buf);
    upload_tex_slot(&pool->monolith[4], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_ARGB_8888, buf);
  } else {
    obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[4], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);
  }

  /* Monolith 6: YUYV_422 chroma-subsampled warm brass & amber tapestry */
  gen_tex_yuyv_tapestry(rgba, dim, dim);
  if (ext->has_texfmt) {
    obs_encode_yuyv422(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[5], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_YUYV_422, buf);
  } else {
    obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
    upload_tex_slot(&pool->monolith[5], &cursor, tex_align,
                    GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);
  }

  /* Architectural textures */
  gen_tex_celestial_dome(rgba, dim, dim);
  obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
  upload_tex_slot(&pool->dome, &cursor, tex_align,
                  GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);

  obs_tex_marble(rgba, dim, dim, 1);
  obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
  upload_tex_slot(&pool->floor_marble, &cursor, tex_align,
                  GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);

  obs_tex_envmap_chrome(rgba, dim, dim);
  obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
  upload_tex_slot(&pool->chrome_env, &cursor, tex_align,
                  GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);

  obs_tex_brushed_metal(rgba, dim, dim, 1);
  obs_encode_rgb565(rgba, dim, dim, (uint16_t*)buf);
  upload_tex_slot(&pool->brass_metal, &cursor, tex_align,
                  GR_LOD_LOG2_128, GR_TEXFMT_RGB_565, buf);

  /* Live 256x256 TEXTUREBUFFER RTT color + aux depth surfaces */
  upload_tex_slot(&pool->rtt_color, &cursor, 4096u,
                  GR_LOD_LOG2_256, GR_TEXFMT_RGB_565, NULL);
  cursor = align_up(cursor, 4096u);
  pool->rtt_aux_addr = cursor;
  cursor += grTexCalcMemRequired(GR_LOD_LOG2_256, GR_LOD_LOG2_256,
                                 GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565);

  pool->total_bytes = cursor - grTexMinAddress(GR_TMU0);

  free(rgba);
  free(buf);
  return 1;
}

/* =========================================================================
 * Scene Geometry Collection
 * ========================================================================= */

typedef struct SceneMeshes {
  ObsMesh dome;
  ObsMesh floor_mesh;
  ObsMesh compass_ring;
  ObsMesh columns;
  ObsMesh pedestal;
  ObsMesh sphere;
  ObsMesh sphere_shadow_proxy;
  ObsMesh astrolabe_outer;
  ObsMesh astrolabe_inner;
  ObsMesh monolith_body;
  ObsMesh monolith_trim;
  ObsMesh mirror_frame;
  ObsMesh shadow_vol;
} SceneMeshes;

static void build_scene_meshes(SceneMeshes* s, int lowpoly) {
  int i;
  memset(s, 0, sizeof(*s));
  obs_mesh_init(&s->dome);
  obs_mesh_init(&s->floor_mesh);
  obs_mesh_init(&s->compass_ring);
  obs_mesh_init(&s->columns);
  obs_mesh_init(&s->pedestal);
  obs_mesh_init(&s->sphere);
  obs_mesh_init(&s->sphere_shadow_proxy);
  obs_mesh_init(&s->astrolabe_outer);
  obs_mesh_init(&s->astrolabe_inner);
  obs_mesh_init(&s->monolith_body);
  obs_mesh_init(&s->monolith_trim);
  obs_mesh_init(&s->mirror_frame);
  obs_mesh_init(&s->shadow_vol);

  /* 1. Vaulted celestial dome (inward normals) */
  obs_mesh_append_dome(&s->dome, obs_vec3(0.0f, -0.2f, 0.0f),
                       OBS06_DOME_RADIUS, lowpoly ? 6 : 10,
                       lowpoly ? 16 : 24, 1, 0xFFFFFFFFu);

  /* 2. Obsidian marble floor & inlaid brass zodiac ring */
  append_octagonal_floor(&s->floor_mesh, OBS06_DOME_RADIUS,
                         lowpoly ? 12 : 24, 0xFFFFFFFFu);
  obs_mesh_append_astrolabe_ring(&s->compass_ring, obs_vec3(0.0f, 0.04f, 0.0f),
                                 3.75f, 4.45f, 0.06f, lowpoly ? 16 : 28,
                                 0xFFEED088u);

  /* 3. Six fluted perimeter columns supporting the dome */
  for (i = 0; i < 6; ++i) {
    float ang = (float)i * OBS_TWO_PI / 6.0f + OBS_PI / 6.0f;
    float cx = obs_cosf(ang) * 11.4f;
    float cz = obs_sinf(ang) * 11.4f;
    obs_mesh_append_fluted_column(&s->columns, obs_vec3(cx, 0.0f, cz),
                                  0.55f, 8.2f, 8, lowpoly ? 10 : 14,
                                  0xFFD8C49Au);
  }

  /* 4. Central observatory dais & pedestal */
  obs_mesh_append_chamfered_pillar(&s->pedestal, obs_vec3(0.0f, 0.0f, 0.0f),
                                   1.85f, 0.45f, 0.35f, 0xFFE0C890u);
  obs_mesh_append_chamfered_pillar(&s->pedestal, obs_vec3(0.0f, 0.45f, 0.0f),
                                   0.90f, 0.70f, 0.20f, 0xFFD4B87Au);

  /* 5. Central chrome celestial sphere + watertight shadow proxy */
  append_uv_sphere(&s->sphere, obs_vec3(0.0f, 0.0f, 0.0f), 1.32f,
                   lowpoly ? 8 : 12, lowpoly ? 14 : 20, 0xFFFFFFFFu);
  obs_mesh_append_crystal(&s->sphere_shadow_proxy, obs_vec3(0.0f, 0.0f, 0.0f),
                          1.28f, 1.28f, 6, 0xFFFFFFFFu);

  /* 6. Dual brass astrolabe rings around the celestial sphere */
  obs_mesh_append_astrolabe_ring(&s->astrolabe_outer, obs_vec3(0.0f, 0.0f, 0.0f),
                                 1.92f, 2.14f, 0.14f, lowpoly ? 18 : 28,
                                 0xFFFFDC90u);
  obs_mesh_append_astrolabe_ring(&s->astrolabe_inner, obs_vec3(0.0f, 0.0f, 0.0f),
                                 1.56f, 1.72f, 0.11f, lowpoly ? 16 : 24,
                                 0xFFD0E4FFu);

  /* 7. Alchemical Monolith stele (body + gilded cap/base) */
  obs_mesh_append_box(&s->monolith_body, obs_vec3(0.0f, 0.0f, 0.0f),
                      1.45f, 2.35f, 0.34f, 0xFFFFFFFFu);
  obs_mesh_append_box(&s->monolith_trim, obs_vec3(0.0f,  1.26f, 0.0f),
                      1.62f, 0.18f, 0.48f, 0xFFFFD888u);
  obs_mesh_append_box(&s->monolith_trim, obs_vec3(0.0f, -1.26f, 0.0f),
                      1.62f, 0.18f, 0.48f, 0xFFFFD888u);

  /* 8. Monumental Gilded Arched Scrying Mirror Frame at z = OBS06_MIRROR_Z */
  obs_mesh_append_chamfered_pillar(
      &s->mirror_frame,
      obs_vec3(-OBS06_MIRROR_W * 0.5f - 0.36f, 0.0f, OBS06_MIRROR_Z),
      0.44f, OBS06_MIRROR_Y + OBS06_MIRROR_H * 0.40f, 0.14f, 0xFFFFD67Cu);
  obs_mesh_append_chamfered_pillar(
      &s->mirror_frame,
      obs_vec3( OBS06_MIRROR_W * 0.5f + 0.36f, 0.0f, OBS06_MIRROR_Z),
      0.44f, OBS06_MIRROR_Y + OBS06_MIRROR_H * 0.40f, 0.14f, 0xFFFFD67Cu);
  obs_mesh_append_vaulted_arch(
      &s->mirror_frame,
      obs_vec3(0.0f, OBS06_MIRROR_Y + OBS06_MIRROR_H * 0.38f, OBS06_MIRROR_Z),
      OBS06_MIRROR_W * 0.46f, OBS06_MIRROR_W * 0.58f, 0.65f,
      lowpoly ? 10 : 18, 0xFFFFDC88u);
  obs_mesh_append_box(
      &s->mirror_frame,
      obs_vec3(0.0f, 0.35f, OBS06_MIRROR_Z),
      OBS06_MIRROR_W + 1.50f, 0.70f, 0.90f, 0xFFE8C068u);
}

static void free_scene_meshes(SceneMeshes* s) {
  obs_mesh_free(&s->dome);
  obs_mesh_free(&s->floor_mesh);
  obs_mesh_free(&s->compass_ring);
  obs_mesh_free(&s->columns);
  obs_mesh_free(&s->pedestal);
  obs_mesh_free(&s->sphere);
  obs_mesh_free(&s->sphere_shadow_proxy);
  obs_mesh_free(&s->astrolabe_outer);
  obs_mesh_free(&s->astrolabe_inner);
  obs_mesh_free(&s->monolith_body);
  obs_mesh_free(&s->monolith_trim);
  obs_mesh_free(&s->mirror_frame);
  obs_mesh_free(&s->shadow_vol);
}

/* =========================================================================
 * Clip-Space Vertex Transform, Lighting, EnvMap & Draw Helpers
 * ========================================================================= */

typedef struct RenderCtx {
  ObsMat4 view;
  float   fov_y_rad;
  float   aspect;
  float   z_near;
  float   z_far;
  float   proj_x;
  float   proj_y;
  float   proj_z_a;
  float   proj_z_b;
  ObsVec3 light_pos;
  ObsVec3 cam_pos;
  int     fog_enabled;
} RenderCtx;

static void render_ctx_init(RenderCtx* rc, const ObsCamera* cam, float aspect,
                            ObsVec3 light_pos, int fog_enabled) {
  float f = 1.0f / obs_tanf(cam->fov_y_rad * 0.5f);
  float zn = cam->z_near;
  float zf = cam->z_far;
  rc->view        = obs_camera_view_mat(cam);
  rc->fov_y_rad   = cam->fov_y_rad;
  rc->aspect      = aspect;
  rc->z_near      = zn;
  rc->z_far       = zf;
  rc->proj_x      = f / aspect;
  rc->proj_y      = f;
  rc->proj_z_a    = (zf + zn) / (zf - zn);
  rc->proj_z_b    = -(2.0f * zf * zn) / (zf - zn);
  rc->light_pos   = light_pos;
  rc->cam_pos     = cam->pos;
  rc->fog_enabled = fog_enabled;
}

static ClipVert make_clip_vert(const RenderCtx* rc, ObsVec3 world_pos,
                               ObsVec3 world_n, float u, float v,
                               float r, float g, float b, float a,
                               int spherical_envmap) {
  ClipVert cv;
  ObsVec3 vp = obs_mat4_transform_point(rc->view, world_pos);
  float w = vp.z;
  float fog_w;

  /* Clip-space coordinates for GR_ORIGIN_UPPER_LEFT (+Y world -> -Y clip -> top) */
  cv.x = vp.x * rc->proj_x;
  cv.y = -vp.y * rc->proj_y;
  cv.z = vp.z * rc->proj_z_a + rc->proj_z_b;
  cv.w = w;

  /* Glide 3.x GR_CLIP_COORDS expects normalized [0.0 .. 1.0] float RGB/A */
  cv.r = obs_clampf(r, 0.0f, 255.0f) / 255.0f;
  cv.g = obs_clampf(g, 0.0f, 255.0f) / 255.0f;
  cv.b = obs_clampf(b, 0.0f, 255.0f) / 255.0f;
  cv.a = obs_clampf(a, 0.0f, 255.0f) / 255.0f;

  if (spherical_envmap) {
    ObsVec3 vn = obs_vec3_normalize(obs_mat4_transform_dir(rc->view, world_n));
    cv.s0 = 0.5f + 0.48f * vn.x;
    cv.t0 = 0.5f - 0.48f * vn.y;
  } else {
    cv.s0 = u;
    cv.t0 = v;
  }

  /* Custom FOGCOORD: astral indigo-gold mist denser near floor & outer walls */
  {
    float dist = obs_maxf(1.0f, w);
    float floor_mist = obs_clampf((2.6f - world_pos.y) / 2.6f, 0.0f, 1.0f);
    fog_w = dist * (0.65f + 1.35f * floor_mist);
    if (fog_w < 1.0f) fog_w = 1.0f;
  }
  cv.fog = (w > 0.01f) ? (w / fog_w) : 1.0f;
  return cv;
}

static void draw_mesh_lit(const RenderCtx* rc, const ObsMesh* m,
                          ObsMat4 model, float ambient, float diffuse_str,
                          float tint_r, float tint_g, float tint_b,
                          int envmap, int unlit) {
  uint32_t t;
  uint32_t tri_count = m->index_count / 3u;
  for (t = 0u; t < tri_count; ++t) {
    ClipVert v[3];
    int k;
    for (k = 0; k < 3; ++k) {
      const ObsVertex* ov = &m->verts[m->indices[t * 3u + (uint32_t)k]];
      ObsVec3 wp = obs_mat4_transform_point(model, ov->pos);
      ObsVec3 wn = obs_vec3_normalize(obs_mat4_transform_dir(model, ov->normal));
      float base_r = (float)obs_argb_r(ov->color) * tint_r;
      float base_g = (float)obs_argb_g(ov->color) * tint_g;
      float base_b = (float)obs_argb_b(ov->color) * tint_b;
      float base_a = (float)obs_argb_a(ov->color);
      float lr, lg, lb;

      if (unlit) {
        lr = base_r;
        lg = base_g;
        lb = base_b;
      } else {
        ObsVec3 to_l = obs_vec3_normalize(obs_vec3_sub(rc->light_pos, wp));
        float ndl = obs_maxf(0.0f, obs_vec3_dot(wn, to_l));
        /* Cool astral indigo rim light from opposite direction */
        float rim = obs_maxf(0.0f, obs_vec3_dot(wn, obs_vec3(-0.4f, 0.3f, -0.86f)));
        float warm = ambient + diffuse_str * ndl;
        lr = base_r * (warm + 0.08f * rim);
        lg = base_g * (warm * 0.96f + 0.14f * rim);
        lb = base_b * (warm * 0.88f + 0.32f * rim);
      }
      v[k] = make_clip_vert(rc, wp, wn, ov->u, ov->v, lr, lg, lb, base_a, envmap);
    }
    grDrawTriangle(&v[0], &v[1], &v[2]);
  }
}

static void draw_mesh_shadow_volume(const RenderCtx* rc, const ObsMesh* m) {
  uint32_t t;
  uint32_t tri_count = m->index_count / 3u;
  for (t = 0u; t < tri_count; ++t) {
    ClipVert v[3];
    int k;
    for (k = 0; k < 3; ++k) {
      const ObsVertex* ov = &m->verts[m->indices[t * 3u + (uint32_t)k]];
      v[k] = make_clip_vert(rc, ov->pos, ov->normal, 0.0f, 0.0f,
                            255.0f, 255.0f, 255.0f, 255.0f, 0);
    }
    grDrawTriangle(&v[0], &v[1], &v[2]);
  }
}

/* =========================================================================
 * Combiner & Texture Binding Helpers
 * ========================================================================= */

static void bind_tex_slot(const TexSlot* slot, GrTextureClampMode_t clamp_s,
                          GrTextureClampMode_t clamp_t) {
  grTexClampMode(GR_TMU0, clamp_s, clamp_t);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  grTexSource(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH,
              (GrTexInfo*)&slot->info);
}

static void set_combine_tex_mod_iter(int use_tex_alpha) {
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                 GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED,
                 GR_COMBINE_OTHER_TEXTURE,
                 FXFALSE);
  if (use_tex_alpha) {
    grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED,
                   GR_COMBINE_OTHER_TEXTURE,
                   FXFALSE);
  } else {
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL,
                   GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED,
                   GR_COMBINE_OTHER_NONE,
                   FXFALSE);
  }
}

static void set_combine_iter_only(void) {
  grColorCombine(GR_COMBINE_FUNCTION_LOCAL,
                 GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED,
                 GR_COMBINE_OTHER_NONE,
                 FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL,
                 GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED,
                 GR_COMBINE_OTHER_NONE,
                 FXFALSE);
}

/* Compute monolith world transform for index 0..5 */
static ObsMat4 monolith_model_mat(int idx, float sim_time, ObsVec3* out_pos) {
  float orbit_ang = (float)idx * (OBS_TWO_PI / (float)OBS06_NUM_MONOLITHS) +
                    sim_time * 0.34f;
  float mx = obs_cosf(orbit_ang) * OBS06_ORBIT_RADIUS;
  float mz = obs_sinf(orbit_ang) * OBS06_ORBIT_RADIUS;
  float my = 2.15f + 0.22f * obs_sinf(sim_time * 1.4f + (float)idx * 1.05f);
  /* Face radially outward with gentle spin */
  float face_yaw = -orbit_ang + OBS_HALF_PI + 0.15f * obs_sinf(sim_time + (float)idx);
  if (out_pos) *out_pos = obs_vec3(mx, my, mz);
  return obs_mat4_mul(obs_mat4_translate(mx, my, mz), obs_mat4_rotate_y(face_yaw));
}

/* =========================================================================
 * Chamber Renderer (shared by Main Pass & Live RTT Scrying Mirror Pass)
 * ========================================================================= */

static void draw_scrying_mirror_glass(const RenderCtx* rc, const TexPool* tex,
                                      const VsaExtProcs* ext,
                                      const DemoState* st) {
  float hw = OBS06_MIRROR_W * 0.48f;
  float y0 = 0.72f;
  float y1 = OBS06_MIRROR_Y + OBS06_MIRROR_H * 0.40f;
  float z  = OBS06_MIRROR_Z - 0.18f;
  ObsVec3 n = obs_vec3(0.0f, 0.0f, -1.0f);
  ClipVert q[4];
  int use_rtt = (st->rtt_mode != RTT_BYPASS) && st->rtt_rendered &&
                ext->has_texbuf && ext->tex_buf_ext != NULL;

  if (use_rtt) {
    bind_tex_slot(&tex->rtt_color, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  } else {
    bind_tex_slot(&tex->chrome_env, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  }

  /* 4-input COMBINE: when overbright_on, apply slight 2x specular lift via shift=1 */
  if (st->overbright_on && ext->has_combine && ext->color_combine_ext != NULL) {
    grTexCombine(GR_TMU0,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
    grConstantColorValue(0xFF1C160Cu); /* Subtle warm gilded mirror tint */
    /* (TEXTURE_RGB * ITRGB + CONSTANT_COLOR) << 1 */
    ext->color_combine_ext(GR_CMBX_TEXTURE_RGB, GR_FUNC_MODE_X,
                           GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
                           GR_CMBX_ITRGB, FXFALSE,
                           GR_CMBX_CONSTANT_COLOR, FXFALSE,
                           1u, FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  } else {
    set_combine_tex_mod_iter(0);
  }

  /* Mirror UVs flipped horizontally (1 -> 0) for authentic reflection */
  {
    float br = st->overbright_on ? 158.0f : 245.0f;
    float bg = st->overbright_on ? 152.0f : 240.0f;
    float bb = st->overbright_on ? 168.0f : 255.0f;
    q[0] = make_clip_vert(rc, obs_vec3(-hw, y0, z), n, 1.0f, 1.0f, br, bg, bb, 255.0f, 0);
    q[1] = make_clip_vert(rc, obs_vec3( hw, y0, z), n, 0.0f, 1.0f, br, bg, bb, 255.0f, 0);
    q[2] = make_clip_vert(rc, obs_vec3( hw, y1, z), n, 0.0f, 0.0f, br, bg, bb, 255.0f, 0);
    q[3] = make_clip_vert(rc, obs_vec3(-hw, y1, z), n, 1.0f, 0.0f, br, bg, bb, 255.0f, 0);
  }
  grCullMode(GR_CULL_DISABLE);
  grDrawTriangle(&q[0], &q[1], &q[2]);
  grDrawTriangle(&q[0], &q[2], &q[3]);

  /* Semicircular arched mirror lunette above y1 */
  {
    int segs = 12;
    int i;
    float arch_r = hw;
    float br = st->overbright_on ? 158.0f : 245.0f;
    float bg = st->overbright_on ? 152.0f : 240.0f;
    float bb = st->overbright_on ? 168.0f : 255.0f;
    ClipVert vc = make_clip_vert(rc, obs_vec3(0.0f, y1, z), n,
                                 0.5f, 0.16f, br, bg, bb, 255.0f, 0);
    for (i = 0; i < segs; ++i) {
      float a0 = (float)i * OBS_PI / (float)segs;
      float a1 = (float)(i + 1) * OBS_PI / (float)segs;
      float x0 = obs_cosf(a0) * arch_r;
      float yy0 = y1 + obs_sinf(a0) * (arch_r * 0.52f);
      float x1 = obs_cosf(a1) * arch_r;
      float yy1 = y1 + obs_sinf(a1) * (arch_r * 0.52f);
      float u0 = 0.5f - 0.5f * obs_cosf(a0);
      float v0 = 0.16f - 0.16f * obs_sinf(a0);
      float u1 = 0.5f - 0.5f * obs_cosf(a1);
      float v1 = 0.16f - 0.16f * obs_sinf(a1);
      ClipVert va = make_clip_vert(rc, obs_vec3(x0, yy0, z), n, u0, v0, br, bg, bb, 255.0f, 0);
      ClipVert vb = make_clip_vert(rc, obs_vec3(x1, yy1, z), n, u1, v1, br, bg, bb, 255.0f, 0);
      grDrawTriangle(&vc, &va, &vb);
    }
  }

  /* Arcane rim-glint halo using grAlphaBlendFunctionExt(REVSUB / SUB) */
  if (st->overbright_on && ext->has_combine && ext->alpha_blend_ext != NULL) {
    float rim_z = z - 0.04f;
    float pad = 0.14f;
    ClipVert r0 = make_clip_vert(rc, obs_vec3(-hw - pad, y0, rim_z), n, 0, 0, 14.0f, 10.0f, 22.0f, 255.0f, 0);
    ClipVert r1 = make_clip_vert(rc, obs_vec3( hw + pad, y0, rim_z), n, 0, 0, 14.0f, 10.0f, 22.0f, 255.0f, 0);
    ClipVert r2 = make_clip_vert(rc, obs_vec3( hw + pad, y0 + 0.45f, rim_z), n, 0, 0, 2.0f, 2.0f, 4.0f, 255.0f, 0);
    ClipVert r3 = make_clip_vert(rc, obs_vec3(-hw - pad, y0 + 0.45f, rim_z), n, 0, 0, 2.0f, 2.0f, 4.0f, 255.0f, 0);
    set_combine_iter_only();
    grDepthMask(FXFALSE);
    /* REVSUB: Dst - Src creates a crisp dark arcane mirror-base shadow edge */
    ext->alpha_blend_ext(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_OP_REVSUB,
                         GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
    grDrawTriangle(&r0, &r1, &r2);
    grDrawTriangle(&r0, &r2, &r3);
    /* Restore standard ADD blending */
    ext->alpha_blend_ext(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD,
                         GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
    grDepthMask(FXTRUE);
  }
}

static void render_chamber_opaque(const RenderCtx* rc, const SceneMeshes* sm,
                                  const TexPool* tex, const VsaExtProcs* ext,
                                  const DemoState* st, int include_mirror) {
  int i;
  ObsMat4 id = obs_mat4_identity();

  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grCullMode(GR_CULL_DISABLE);

  if (st->fog_on && ext->has_fogcoord) {
    grFogMode(GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT);
  } else {
    grFogMode(GR_FOG_DISABLE);
  }

  /* 1. Celestial Vaulted Dome with TEXMIRROR symmetrical star-ribs */
  bind_tex_slot(&tex->dome,
                ext->has_texmirror ? GR_TEXTURECLAMP_MIRROR_EXT : GR_TEXTURECLAMP_WRAP,
                ext->has_texmirror ? GR_TEXTURECLAMP_MIRROR_EXT : GR_TEXTURECLAMP_WRAP);
  set_combine_tex_mod_iter(0);
  draw_mesh_lit(rc, &sm->dome, id, 0.85f, 0.25f, 1.0f, 1.0f, 1.0f, 0, 1);

  /* 2. Obsidian Veined Marble Floor */
  bind_tex_slot(&tex->floor_marble, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  draw_mesh_lit(rc, &sm->floor_mesh, id, 0.42f, 0.72f, 1.0f, 1.0f, 1.0f, 0, 0);

  /* 3. Brass Architecture (compass ring, columns, pedestal, mirror frame) */
  bind_tex_slot(&tex->brass_metal, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  draw_mesh_lit(rc, &sm->compass_ring, id, 0.45f, 0.75f, 1.0f, 0.96f, 0.88f, 0, 0);
  draw_mesh_lit(rc, &sm->columns,      id, 0.35f, 0.78f, 0.92f, 0.86f, 0.76f, 0, 0);
  draw_mesh_lit(rc, &sm->pedestal,     id, 0.38f, 0.75f, 0.96f, 0.88f, 0.74f, 0, 0);
  if (include_mirror) {
    if (st->overbright_on && ext->has_combine && ext->color_combine_ext != NULL) {
      /* 2x overbright gilded mirror arch rim glints */
      grConstantColorValue(0xFF281C08u);
      ext->color_combine_ext(GR_CMBX_TEXTURE_RGB, GR_FUNC_MODE_X,
                             GR_CMBX_ZERO, GR_FUNC_MODE_ZERO,
                             GR_CMBX_ITRGB, FXFALSE,
                             GR_CMBX_CONSTANT_COLOR, FXFALSE,
                             1u, FXFALSE);
      draw_mesh_lit(rc, &sm->mirror_frame, id, 0.30f, 0.55f, 0.88f, 0.80f, 0.62f, 0, 0);
      set_combine_tex_mod_iter(0);
    } else {
      draw_mesh_lit(rc, &sm->mirror_frame, id, 0.42f, 0.78f, 1.0f, 0.92f, 0.72f, 0, 0);
    }
  }

  /* 4. Central Rotating Chrome Celestial Sphere + Counter-Rotating Astrolabe Rings */
  {
    ObsMat4 sphere_xform = obs_mat4_mul(
        obs_mat4_translate(0.0f, 3.05f, 0.0f),
        obs_mat4_mul(obs_mat4_rotate_y(st->sim_time * 0.65f),
                     obs_mat4_rotate_x(0.28f * obs_sinf(st->sim_time * 0.5f))));
    ObsMat4 ring1_xform = obs_mat4_mul(
        obs_mat4_translate(0.0f, 3.05f, 0.0f),
        obs_mat4_mul(obs_mat4_rotate_z(0.55f + 0.25f * obs_sinf(st->sim_time * 0.7f)),
                     obs_mat4_rotate_y(st->sim_time * 0.90f)));
    ObsMat4 ring2_xform = obs_mat4_mul(
        obs_mat4_translate(0.0f, 3.05f, 0.0f),
        obs_mat4_mul(obs_mat4_rotate_x(0.82f),
                     obs_mat4_rotate_y(-st->sim_time * 1.25f)));

    bind_tex_slot(&tex->chrome_env, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    draw_mesh_lit(rc, &sm->sphere, sphere_xform, 0.90f, 0.30f, 1.0f, 1.0f, 1.0f, 1, 0);

    bind_tex_slot(&tex->brass_metal, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
    draw_mesh_lit(rc, &sm->astrolabe_outer, ring1_xform, 0.48f, 0.78f, 1.0f, 0.92f, 0.72f, 0, 0);
    draw_mesh_lit(rc, &sm->astrolabe_inner, ring2_xform, 0.50f, 0.75f, 0.85f, 0.92f, 1.0f, 0, 0);
  }

  /* 5. Opaque & 1-bit Alpha-Cutout Alchemical Monoliths (0=FXT1, 1=DXT1, 4=ARGB8888, 5=YUYV) */
  for (i = 0; i < OBS06_NUM_MONOLITHS; ++i) {
    ObsMat4 mmat = monolith_model_mat(i, st->sim_time, NULL);
    /* Always draw gilded cap/base trim opaque */
    bind_tex_slot(&tex->brass_metal, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
    set_combine_tex_mod_iter(0);
    grAlphaTestFunction(GR_CMP_ALWAYS);
    draw_mesh_lit(rc, &sm->monolith_trim, mmat, 0.42f, 0.72f, 1.0f, 0.92f, 0.72f, 0, 0);

    /* Skip DXT3 (2) and DXT5 (3) bodies for the translucent pass */
    if (i == 2 || i == 3) continue;

    bind_tex_slot(&tex->monolith[i], GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    if (i == 1) {
      /* Monolith 2: DXT1 1-bit alpha cutout cage */
      set_combine_tex_mod_iter(1);
      grAlphaTestFunction(GR_CMP_GREATER);
      grAlphaTestReferenceValue(128u);
      draw_mesh_lit(rc, &sm->monolith_body, mmat, 0.55f, 0.65f, 1.0f, 1.0f, 1.0f, 0, 0);
      grAlphaTestFunction(GR_CMP_ALWAYS);
    } else {
      set_combine_tex_mod_iter(0);
      draw_mesh_lit(rc, &sm->monolith_body, mmat, 0.52f, 0.68f, 1.0f, 1.0f, 1.0f, 0, 0);
    }
  }

  /* 6. Live Scrying Mirror Glass */
  if (include_mirror) {
    draw_scrying_mirror_glass(rc, tex, ext, st);
  }
}

static void render_chamber_translucent(const RenderCtx* rc, const SceneMeshes* sm,
                                       const TexPool* tex, const VsaExtProcs* ext,
                                       const DemoState* st) {
  int idx_list[2] = { 2, 3 };
  int k;

  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXFALSE);
  grCullMode(GR_CULL_DISABLE);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  if (st->fog_on && ext->has_fogcoord) {
    grFogMode(GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT);
  } else {
    grFogMode(GR_FOG_DISABLE);
  }
  set_combine_tex_mod_iter(1);

  /* Monolith 3 (DXT3 sharp-alpha runes) & Monolith 4 (DXT5 feathered nebula) */
  for (k = 0; k < 2; ++k) {
    int i = idx_list[k];
    ObsMat4 mmat = monolith_model_mat(i, st->sim_time, NULL);
    bind_tex_slot(&tex->monolith[i], GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    draw_mesh_lit(rc, &sm->monolith_body, mmat, 0.72f, 0.45f, 1.0f, 1.0f, 1.0f, 0, 0);
  }

  grDepthMask(FXTRUE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
}

/* =========================================================================
 * 8-Bit Hardware Stencil Shadow Volumes Pass
 * ========================================================================= */

static void render_stencil_shadows(const RenderCtx* rc, SceneMeshes* sm,
                                   const VsaExtProcs* ext,
                                   const DemoState* st) {
  ObsMesh world_caster;
  int i;

  if (!st->stencil_on || !ext->has_pixext ||
      !ext->stencil_func || !ext->stencil_mask || !ext->stencil_op) {
    return;
  }

  obs_mesh_init(&world_caster);

  /* Extrude shadows for central sphere proxy + 4 solid monoliths
   * (Carmack's Reverse / Z-fail so camera-in-shadow never inverts the scene!) */
  grEnable(GR_STENCIL_MODE_EXT);
  ext->stencil_mask(0xFFu);
  ext->stencil_func(GR_CMP_ALWAYS, 0u, 0xFFu);
  if (ext->color_mask_ext != NULL) {
    ext->color_mask_ext(FXFALSE, FXFALSE, FXFALSE, FXFALSE);
  } else {
    grColorMask(FXFALSE, FXFALSE);
  }
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LEQUAL);
  grDepthMask(FXFALSE);
  grFogMode(GR_FOG_DISABLE);
  set_combine_iter_only();

  for (i = -1; i < OBS06_NUM_MONOLITHS; ++i) {
    const ObsMesh* src_mesh;
    ObsMat4 mmat;
    uint32_t v_idx;

    if (i == -1) {
      src_mesh = &sm->sphere_shadow_proxy;
      mmat = obs_mat4_translate(0.0f, 3.05f, 0.0f);
    } else {
      /* Skip translucent nebula glass from casting hard solid shadow */
      if (i == 3) continue;
      src_mesh = &sm->monolith_body;
      mmat = monolith_model_mat(i, st->sim_time, NULL);
    }

    obs_mesh_clear(&world_caster);
    obs_mesh_reserve(&world_caster, src_mesh->vert_count, src_mesh->index_count);
    for (v_idx = 0u; v_idx < src_mesh->vert_count; ++v_idx) {
      ObsVertex ov = src_mesh->verts[v_idx];
      obs_mesh_push_vert(&world_caster,
                         obs_mat4_transform_point(mmat, ov.pos),
                         obs_mat4_transform_dir(mmat, ov.normal),
                         ov.u, ov.v, ov.color);
    }
    for (v_idx = 0u; v_idx < src_mesh->index_count; v_idx += 3u) {
      obs_mesh_push_tri(&world_caster, src_mesh->indices[v_idx],
                        src_mesh->indices[v_idx + 1u],
                        src_mesh->indices[v_idx + 2u]);
    }

    if (obs_extrude_shadow_volume(&world_caster, rc->light_pos, 18.0f,
                                  &sm->shadow_vol)) {
      /* Carmack's Reverse (Z-fail):
       * Pass 1: Back faces increment stencil on depth-fail */
      grCullMode(GR_CULL_POSITIVE);
      ext->stencil_op(GR_STENCILOP_KEEP, GR_STENCILOP_INCR_WRAP,
                      GR_STENCILOP_KEEP);
      draw_mesh_shadow_volume(rc, &sm->shadow_vol);

      /* Pass 2: Front faces decrement stencil on depth-fail */
      grCullMode(GR_CULL_NEGATIVE);
      ext->stencil_op(GR_STENCILOP_KEEP, GR_STENCILOP_DECR_WRAP,
                      GR_STENCILOP_KEEP);
      draw_mesh_shadow_volume(rc, &sm->shadow_vol);
    }
  }

  obs_mesh_free(&world_caster);

  /* Shadow darkening fullscreen quad where stencil != 0 */
  if (ext->color_mask_ext != NULL) {
    ext->color_mask_ext(FXTRUE, FXTRUE, FXTRUE, FXFALSE);
  } else {
    grColorMask(FXTRUE, FXFALSE);
  }
  grCullMode(GR_CULL_DISABLE);
  grDepthBufferMode(GR_DEPTHBUFFER_DISABLE);
  ext->stencil_func(GR_CMP_NOTEQUAL, 0u, 0xFFu);
  ext->stencil_op(GR_STENCILOP_KEEP, GR_STENCILOP_KEEP, GR_STENCILOP_KEEP);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  {
    ClipVert q[4];
    int k;
    static const float kQuadXY[4][2] = {
      {-1.0f, -1.0f}, { 1.0f, -1.0f}, { 1.0f,  1.0f}, {-1.0f,  1.0f}
    };
    for (k = 0; k < 4; ++k) {
      q[k].x = kQuadXY[k][0];
      q[k].y = kQuadXY[k][1];
      q[k].z = 0.0f;
      q[k].w = 1.0f;
      q[k].r = 8.0f / 255.0f;
      q[k].g = 10.0f / 255.0f;
      q[k].b = 26.0f / 255.0f;
      q[k].a = 128.0f / 255.0f;
      q[k].s0 = 0.0f;
      q[k].t0 = 0.0f;
      q[k].fog = 1.0f;
    }
    grDrawTriangle(&q[0], &q[1], &q[2]);
    grDrawTriangle(&q[0], &q[2], &q[3]);
  }

  /* Restore pipeline state */
  grDisable(GR_STENCIL_MODE_EXT);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthMask(FXTRUE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
}

/* =========================================================================
 * Camera & Scrying Mirror Reflection Camera
 * ========================================================================= */

static void compute_main_camera(const DemoState* st, ObsCamera* cam) {
  cam->fov_y_rad = 56.0f * OBS_DEG2RAD;
  cam->z_near    = 0.35f;
  cam->z_far     = 48.0f;
  cam->up        = obs_vec3(0.0f, 1.0f, 0.0f);

  if (st->inspect_idx >= 1 && st->inspect_idx <= OBS06_NUM_MONOLITHS) {
    /* Close-up inspector camera framing the selected TEXFMT monolith
     * (max orbit radius 4.10 + 2.75 = 6.85, strictly clearing Scrying Mirror at z >= 7.95)
     */
    ObsVec3 mpos;
    int idx = st->inspect_idx - 1;
    ObsMat4 mmat = monolith_model_mat(idx, st->sim_time, &mpos);
    ObsVec3 forward = obs_vec3_normalize(obs_mat4_transform_dir(mmat, obs_vec3(0.0f, 0.0f, 1.0f)));
    cam->pos    = obs_vec3_add(mpos, obs_vec3_scale(forward, 2.75f));
    cam->pos.y += 0.20f;
    cam->target = mpos;
  } else {
    /* Grand sweeping Celestarium view framing sphere, 6 monoliths & Scrying Mirror */
    float sway = obs_sinf(st->sim_time * 0.35f);
    cam->pos    = obs_vec3(sway * 3.4f, 4.15f + 0.55f * obs_cosf(st->sim_time * 0.25f), -8.90f);
    cam->target = obs_vec3(0.0f, 2.95f, 1.80f);
  }
}

static void compute_mirror_camera(const ObsCamera* main_cam, ObsCamera* mir_cam) {
  /* Virtual camera reflected across the Scrying Mirror plane z = OBS06_MIRROR_Z */
  mir_cam->fov_y_rad = 68.0f * OBS_DEG2RAD;
  mir_cam->z_near    = 0.40f;
  mir_cam->z_far     = 48.0f;
  mir_cam->up        = obs_vec3(0.0f, 1.0f, 0.0f);
  mir_cam->pos       = obs_vec3(main_cam->pos.x * 0.45f,
                                obs_clampf(main_cam->pos.y * 0.82f, 2.2f, 4.4f),
                                OBS06_MIRROR_Z - 0.30f);
  mir_cam->target    = obs_vec3(0.0f, 2.25f, -0.50f);
}

/* =========================================================================
 * LFB HUD Overlay (obs_hud.h)
 * ========================================================================= */

static void draw_hud(const ObsCliConfig* cfg, const DemoState* st,
                     const VsaExtProcs* ext, int split_x) {
  GrLfbInfo_t lfb;
  ObsLfbSurface surf;
  char line[128];
  const char* rtt_str = (st->rtt_mode == RTT_LIVE) ? "LIVE"
                        : (st->rtt_mode == RTT_FROZEN ? "FRZ" : "BYP");

  memset(&lfb, 0, sizeof(lfb));
  lfb.size = sizeof(lfb);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE, &lfb)) {
    return;
  }

  surf.lfb_ptr      = lfb.lfbPtr;
  surf.stride_bytes = (uint32_t)lfb.strideInBytes;
  surf.width        = cfg->res_width;
  surf.height       = cfg->res_height;

  /* Split-screen FSAA wipe divider bar */
  if (st->fsaa_wipe && split_x > 8 && split_x < surf.width - 8) {
    obs_lfb_rect(&surf, split_x - 1, 22, 2, surf.height - 48, OBS_COL565_GOLD, 1);
    obs_lfb_rect(&surf, split_x - 52, 26, 46, 13, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_rect(&surf, split_x - 52, 26, 46, 13, OBS_COL565_CHROME, 0);
    obs_lfb_text(&surf, split_x - 48, 29, "1X OFF", OBS_COL565_CHROME, 1);

    obs_lfb_rect(&surf, split_x + 6, 26, 52, 13, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_rect(&surf, split_x + 6, 26, 52, 13, OBS_COL565_AMBER, 0);
    obs_lfb_text(&surf, split_x + 10, 29, "4X FSAA", OBS_COL565_GOLD, 1);
  }

  if (st->show_hud) {
    /* Top banner */
    obs_lfb_rect(&surf, 0, 0, surf.width, 20, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_line(&surf, 0, 20, surf.width - 1, 20, OBS_COL565_AMBER);
    obs_lfb_text(&surf, 6, 6, "CH.IV: VSA-100 CELESTARIUM & SCRYING MIRROR",
                 OBS_COL565_GOLD, 1);
    snprintf(line, sizeof(line), "%s  %.0f FPS",
             ext->has_texfmt ? "VSA-100" : "GLIDE3",
             cfg->headless ? 60.0 : (double)st->fps);
    obs_lfb_text(&surf, surf.width - 116, 6, line, OBS_COL565_CYAN, 1);

    /* Monolith Inspector Badge when focused */
    if (st->inspect_idx >= 1 && st->inspect_idx <= OBS06_NUM_MONOLITHS) {
      int idx = st->inspect_idx - 1;
      obs_lfb_rect(&surf, 8, 28, surf.width - 16, 24, OBS_COL565_OBSIDIAN, 1);
      obs_lfb_rect(&surf, 8, 28, surf.width - 16, 24, OBS_COL565_GOLD, 0);
      snprintf(line, sizeof(line), "INSPECT %s  |  %s",
               kMonolithNames[idx], kMonolithSpecs[idx]);
      obs_lfb_text(&surf, 14, 36, line, OBS_COL565_WHITE, 1);
    }

    /* Bottom toggle status bar */
    obs_lfb_rect(&surf, 0, surf.height - 24, surf.width, 24, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_line(&surf, 0, surf.height - 24, surf.width - 1, surf.height - 24,
                 OBS_COL565_AMBER);
    snprintf(line, sizeof(line),
             "1:FSAA[%s] 2:RTT[%s] 3:STENCIL[%s] 4:COMB[%s] 5:FOG[%s] 6:TEX[%s]",
             st->fsaa_wipe ? "WIPE" : "4X",
             rtt_str,
             st->stencil_on ? "ON" : "OFF",
             st->overbright_on ? "2X" : "1X",
             st->fog_on ? "ON" : "OFF",
             (st->inspect_idx == 0) ? "ALL" : kMonolithNames[st->inspect_idx - 1]);
    obs_lfb_text(&surf, 6, surf.height - 16, line, OBS_COL565_CHROME, 1);
  }

  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
}

/* =========================================================================
 * Interactive Input Handling (1-6, F1-F6, Space, H, Esc/Q)
 * ========================================================================= */

static int poll_key_decoded(void) {
  int ch = obs_poll_key();
  if (ch == 27) {
    /* Check if ANSI escape sequence for F1-F6 follows immediately */
    int c1 = obs_poll_key();
    if (c1 == 0) return 27; /* Standalone ESC */
    if (c1 == 'O') {
      int c2 = obs_poll_key();
      if (c2 == 'P') return '1';
      if (c2 == 'Q') return '2';
      if (c2 == 'R') return '3';
      if (c2 == 'S') return '4';
    } else if (c1 == '[') {
      int c2 = obs_poll_key();
      int c3 = obs_poll_key();
      (void)obs_poll_key(); /* trailing '~' */
      if (c2 == '1' && c3 == '1') return '1';
      if (c2 == '1' && c3 == '2') return '2';
      if (c2 == '1' && c3 == '3') return '3';
      if (c2 == '1' && c3 == '4') return '4';
      if (c2 == '1' && c3 == '5') return '5';
      if (c2 == '1' && c3 == '7') return '6';
    }
    return 0;
  }
  return ch;
}

/* =========================================================================
 * Entry Point
 * ========================================================================= */

int main(int argc, char** argv) {
  ObsCliConfig cfg;
  VsaExtProcs  ext;
  TexPool      tex;
  SceneMeshes  sm;
  DemoState    st;
  GrContext_t  ctx = 0;
  GrFog_t      fog_table[64];
  FxI32        wdepth_mm[2] = { 0, 0xFFFF };
  FxU32        wdepth_far = 0xFFFFu;
  double       start_sec, prev_sec;
  int          frame_idx = 0;
  int          running = 1;

  if (!obs_cli_parse(argc, argv, &cfg)) {
    obs_cli_print_usage(argv[0],
                        "Chapter IV: The Grand VSA-100 Celestarium & Scrying Mirror");
    return 1;
  }
  if (cfg.show_help) {
    obs_cli_print_usage(argv[0],
                        "Chapter IV: The Grand VSA-100 Celestarium & Scrying Mirror");
    printf("\nInteractive Controls:\n");
    printf("  1 / F1    Toggle 4x FSAA split-screen wipe\n");
    printf("  2 / F2    Cycle Live TEXTUREBUFFER RTT Scrying Mirror (Live/Frozen/Bypass)\n");
    printf("  3 / F3    Toggle 8-bit Hardware Stencil Shadow Volumes\n");
    printf("  4 / F4    Toggle 2x Overbright COMBINE & SUB/REVSUB rim\n");
    printf("  5 / F5    Toggle FOGCOORD astral indigo-gold mist\n");
    printf("  6 / F6    Cycle TEXFMT Monolith Inspector (Overview/FXT1/DXT1/DXT3/DXT5/8888/YUYV)\n");
    printf("  Space     Pause/Resume   |   H   HUD toggle   |   Esc/Q   Quit\n");
    return 0;
  }

  obs_request_vsa100_default();
  grGlideInit();
  grSstSelect(0);
  init_vsa_procs(&ext);

  if (ext.win_open_ext != NULL) {
    ctx = ext.win_open_ext(0, res_to_glide_enum(cfg.res_width),
                           GR_REFRESH_60Hz, GR_COLORFORMAT_ARGB,
                           GR_ORIGIN_UPPER_LEFT, GR_PIXFMT_AA_4_ARGB_8888,
                           2, 1);
  }
  if (ctx == 0) {
    ctx = grSstWinOpen(0, res_to_glide_enum(cfg.res_width),
                       GR_REFRESH_60Hz, GR_COLORFORMAT_ARGB,
                       GR_ORIGIN_UPPER_LEFT, 2, 1);
  }
  if (ctx == 0) {
    fprintf(stderr, "[obs_04_celestarium] Failed to open Glide 3.x context.\n");
    grGlideShutdown();
    return 1;
  }

  /* Configure GR_CLIP_COORDS & custom vertex layout with FOGCOORD */
  grCoordinateSpace(GR_CLIP_COORDS);
  grViewport(0, 0, cfg.res_width, cfg.res_height);
  grDepthRange(0.0f, 1.0f);
  grReset(GR_VERTEX_PARAMETER);
  grVertexLayout(GR_PARAM_XY,      (FxI32)offsetof(ClipVert, x),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Z,       (FxI32)offsetof(ClipVert, z),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_W,       (FxI32)offsetof(ClipVert, w),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_RGB,     (FxI32)offsetof(ClipVert, r),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_A,       (FxI32)offsetof(ClipVert, a),   GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_ST0,     (FxI32)offsetof(ClipVert, s0),  GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_FOG_EXT, (FxI32)offsetof(ClipVert, fog), GR_PARAM_ENABLE);

  if (ext.tbuf_write_mask != NULL) {
    ext.tbuf_write_mask(0xFu);
  }
  grEnable(GR_AA_MULTI_SAMPLE);
  if (grGet(GR_WDEPTH_MIN_MAX, sizeof(wdepth_mm), wdepth_mm) >= 8 &&
      wdepth_mm[1] > 0) {
    wdepth_far = (FxU32)wdepth_mm[1];
  }

  /* Astral indigo-gold FOGCOORD table */
  guFogGenerateExp(fog_table, 0.022f);
  grFogTable(fog_table);
  grFogColorValue(0x001E223Au); /* Deep astral indigo (ARGB) */

  /* Build unified TEXUMA texture atlas & procedural 3D meshes */
  if (!build_texture_pool(&tex, &ext)) {
    fprintf(stderr, "[obs_04_celestarium] Failed to allocate textures.\n");
    grSstWinClose(ctx);
    grGlideShutdown();
    return 1;
  }
  build_scene_meshes(&sm, cfg.lowpoly);

  memset(&st, 0, sizeof(st));
  st.fsaa_wipe     = 1;
  st.rtt_mode      = RTT_LIVE;
  st.stencil_on    = 1;
  st.overbright_on = 1;
  st.fog_on        = 1;
  st.inspect_idx   = 0;
  st.show_hud      = 1;
  st.fps           = 60.0f;

  if (!cfg.headless) {
    obs_input_begin();
  }

  start_sec = obs_time_sec();
  prev_sec  = start_sec;

  while (running) {
    double now_sec = obs_time_sec();
    double dt = now_sec - prev_sec;
    ObsCamera main_cam, mir_cam;
    ObsVec3 light_pos;
    RenderCtx rc;
    int split_x;

    prev_sec = now_sec;
    if (dt > 1e-4) {
      st.fps = st.fps * 0.85f + (float)(1.0 / dt) * 0.15f;
    }

    if (!cfg.headless) {
      int key = poll_key_decoded();
      if (key == 27 || key == 'q' || key == 'Q') {
        running = 0;
        break;
      } else if (key == '1') {
        st.fsaa_wipe = !st.fsaa_wipe;
      } else if (key == '2') {
        st.rtt_mode = (RttMode)(((int)st.rtt_mode + 1) % 3);
      } else if (key == '3') {
        st.stencil_on = !st.stencil_on;
      } else if (key == '4') {
        st.overbright_on = !st.overbright_on;
      } else if (key == '5') {
        st.fog_on = !st.fog_on;
      } else if (key == '6') {
        st.inspect_idx = (st.inspect_idx + 1) % (OBS06_NUM_MONOLITHS + 1);
      } else if (key == ' ') {
        st.paused = !st.paused;
      } else if (key == 'h' || key == 'H') {
        st.show_hud = !st.show_hud;
      }
    }

    if (!st.paused) {
      /* Deterministic fixed timestep in --auto or --headless mode */
      st.sim_time += (cfg.auto_tour || cfg.headless)
                         ? (1.0f / 30.0f)
                         : obs_clampf((float)dt, 0.001f, 0.05f);
    }

    light_pos = obs_vec3(2.4f * obs_cosf(st.sim_time * 0.45f),
                         9.2f,
                         -2.2f + 1.4f * obs_sinf(st.sim_time * 0.45f));

    compute_main_camera(&st, &main_cam);
    compute_mirror_camera(&main_cam, &mir_cam);

    /* ---------------------------------------------------------------------
     * PASS 1: Live 256x256 TEXTUREBUFFER Render-to-Texture (Scrying Mirror)
     * --------------------------------------------------------------------- */
    if (ext.has_texbuf && ext.tex_buf_ext != NULL &&
        (st.rtt_mode == RTT_LIVE || (st.rtt_mode == RTT_FROZEN && !st.rtt_rendered))) {
      ext.tex_buf_ext(GR_TMU0, tex.rtt_color.addr,
                      GR_LOD_LOG2_256, GR_LOD_LOG2_256,
                      GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565,
                      GR_MIPMAPLEVELMASK_BOTH);
      if (ext.tex_aux_buf_ext != NULL) {
        ext.tex_aux_buf_ext(GR_TMU0, tex.rtt_aux_addr,
                            GR_LOD_LOG2_256, GR_LOD_LOG2_256,
                            GR_ASPECT_LOG2_1x1, GR_TEXFMT_RGB_565,
                            GR_MIPMAPLEVELMASK_BOTH);
      }
      grRenderBuffer(GR_BUFFER_TEXTUREBUFFER_EXT);
      if (ext.aux_buf_ext != NULL) {
        ext.aux_buf_ext(GR_BUFFER_TEXTUREAUXBUFFER_EXT);
      }
      grViewport(0, 0, OBS06_RTT_DIM, OBS06_RTT_DIM);
      grClipWindow(0, 0, OBS06_RTT_DIM, OBS06_RTT_DIM);
      grBufferClear(0xFF14182Eu, 0, wdepth_far);

      render_ctx_init(&rc, &mir_cam, 1.0f, light_pos, st.fog_on);
      render_chamber_opaque(&rc, &sm, &tex, &ext, &st, 0);
      render_chamber_translucent(&rc, &sm, &tex, &ext, &st);

      /* Commit RTT & restore main backbuffer + aux buffer */
      if (ext.aux_buf_ext != NULL) {
        ext.aux_buf_ext(GR_BUFFER_AUXBUFFER);
      }
      grRenderBuffer(GR_BUFFER_BACKBUFFER);
      grViewport(0, 0, cfg.res_width, cfg.res_height);
      grClipWindow(0, 0, (FxU32)cfg.res_width, (FxU32)cfg.res_height);
      st.rtt_rendered = 1;
    }

    /* ---------------------------------------------------------------------
     * PASS 2: Main Celestarium Chamber (with 1x vs 4x FSAA split-screen wipe)
     * --------------------------------------------------------------------- */
    if (ext.buffer_clear_ext != NULL) {
      ext.buffer_clear_ext(0xFF12162Cu, 0u, wdepth_far, 0u);
    } else {
      grBufferClear(0xFF12162Cu, 0u, wdepth_far);
    }

    render_ctx_init(&rc, &main_cam,
                    (float)cfg.res_width / (float)cfg.res_height,
                    light_pos, st.fog_on);

    split_x = (int)((float)cfg.res_width *
                    (0.46f + 0.18f * obs_sinf(st.sim_time * 0.55f)));

    if (st.fsaa_wipe) {
      /* Left side: 1x aliased */
      grClipWindow(0u, 0u, (FxU32)split_x, (FxU32)cfg.res_height);
      grDisable(GR_AA_MULTI_SAMPLE);
      render_chamber_opaque(&rc, &sm, &tex, &ext, &st, 1);
      render_stencil_shadows(&rc, &sm, &ext, &st);
      render_chamber_translucent(&rc, &sm, &tex, &ext, &st);

      /* Right side: 4x Spatial FSAA */
      grClipWindow((FxU32)split_x, 0u, (FxU32)cfg.res_width, (FxU32)cfg.res_height);
      grEnable(GR_AA_MULTI_SAMPLE);
      if (ext.tbuf_write_mask != NULL) {
        ext.tbuf_write_mask(0xFu);
      }
      render_chamber_opaque(&rc, &sm, &tex, &ext, &st, 1);
      render_stencil_shadows(&rc, &sm, &ext, &st);
      render_chamber_translucent(&rc, &sm, &tex, &ext, &st);

      grClipWindow(0u, 0u, (FxU32)cfg.res_width, (FxU32)cfg.res_height);
    } else {
      grClipWindow(0u, 0u, (FxU32)cfg.res_width, (FxU32)cfg.res_height);
      grEnable(GR_AA_MULTI_SAMPLE);
      if (ext.tbuf_write_mask != NULL) {
        ext.tbuf_write_mask(0xFu);
      }
      render_chamber_opaque(&rc, &sm, &tex, &ext, &st, 1);
      render_stencil_shadows(&rc, &sm, &ext, &st);
      render_chamber_translucent(&rc, &sm, &tex, &ext, &st);
    }

    /* ---------------------------------------------------------------------
     * PASS 3: Crisp RGB565 LFB HUD Overlay & Swap
     * --------------------------------------------------------------------- */
    draw_hud(&cfg, &st, &ext, split_x);
    grBufferSwap(0);

    ++frame_idx;
    if (obs_should_stop(&cfg, frame_idx, obs_time_sec() - start_sec)) {
      running = 0;
    }
  }

  if (!cfg.headless) {
    obs_input_end();
  }

  if (ext.has_texuma) {
    grDisable(GR_TEXTURE_UMA_EXT);
  }
  free_scene_meshes(&sm);
  grSstWinClose(ctx);
  grGlideShutdown();
  return 0;
}
