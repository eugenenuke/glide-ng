/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Chapter III: The T-Buffer Escapement & Optical Lens (obs_03_tbuffer)
 * Part of The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * Glide 3.x + VSA-100 (Voodoo5) Showcase:
 *   - grSstWinOpenExt(..., GR_PIXFMT_AA_4_ARGB_8888) + GR_AA_MULTI_SAMPLE
 *   - grTBufferWriteMaskExt:
 *       Mode A: 4-Sample Temporal Motion Blur + 4-Pass Soft Floor Reflections
 *       Mode B: 4-Sample Aperture Depth-of-Field Rack Focus
 *       Mode C: 1x vs 4x FSAA Vertical Split Wipe (grClipWindow)
 *       Mode D: 1x Bypass
 *   - GR_CLIP_COORDS + grViewport / grDepthRange (Star Vault, Amber Corona,
 *     and Geometric Optical Reticle)
 *   - GR_TEXTURECLAMP_MIRROR_EXT (TEXMIRROR) baroque mandala floor & filigree
 *   - 4-Input COMBINE (grColorCombineExt shift=1 2x specular optical sheen +
 *     grAlphaBlendFunctionExt additive caustics)
 *   - GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT (GR_PARAM_FOG_EXT per-vertex haze)
 *   - Compact interleaved grVertexLayout, grDrawVertexArray strips/fans,
 *     and RGB565 LFB HUD (obs_hud.h).
 */

#include "obs_cli.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <glide.h>

#include "obs_geom.h"
#include "obs_hud.h"
#include "obs_math.h"
#include "obs_texgen.h"

/* =========================================================================
 * Constants & Configuration
 * ========================================================================= */
#define TEX_SIZE          128
#define TEX_LOD           GR_LOD_LOG2_128
#define TEX_MIP_COUNT     8     /* 128 -> 1 */
#define MAX_CLIP_BATCH    2048  /* Triangles per temporary vertex batch */
#define MAX_RETICLE_VERTS 64

#define PENDULUM_PIVOT_Y  5.45f
#define PENDULUM_PIVOT_Z  2.40f
#define PENDULUM_LEN      3.85f
#define PENDULUM_FREQ     5.20f
#define PENDULUM_AMP      0.62f
#define PENDULUM_SUB_DT   0.032f

#define LENS_FRONT_X     -1.75f
#define LENS_FRONT_Y      2.15f
#define LENS_FRONT_Z      0.45f

#define LENS_BACK_X       2.35f
#define LENS_BACK_Y       2.55f
#define LENS_BACK_Z       4.35f

#define FOG_COLOR_ARGB    0xFF070810u
#define CLEAR_COLOR_ARGB  0xFF070810u
#define FOG_NEAR_DIST     4.5f
#define FOG_FAR_DIST      24.0f
#define WDEPTH_FAR_DEFAULT 0xFFFFu

typedef enum TBufferMode {
  TB_MODE_MOTION_REFL = 0,
  TB_MODE_DOF         = 1,
  TB_MODE_SPLIT_FSAA  = 2,
  TB_MODE_BYPASS_1X   = 3,
  TB_MODE_COUNT       = 4
} TBufferMode;

typedef enum CamPreset {
  CAM_PENDULUM_SWEEP = 0,
  CAM_LENS_RACK      = 1,
  CAM_FLOOR_MANDALA  = 2,
  CAM_PRESET_COUNT   = 3
} CamPreset;

/* =========================================================================
 * VSA-100 Extension Function Pointers (queried via grGetProcAddress)
 * ========================================================================= */
typedef GrContext_t (FX_CALL *PfnWinOpenExt)(
    AnyPtr, GrScreenResolution_t, GrScreenRefresh_t, GrColorFormat_t,
    GrOriginLocation_t, GrPixelFormat_t, int, int);
typedef void (FX_CALL *PfnTBufferWriteMaskExt)(FxU32);
typedef void (FX_CALL *PfnColorCombineExt)(
    GrCCUColor_t, GrCombineMode_t, GrCCUColor_t, GrCombineMode_t,
    GrCCUColor_t, FxBool, GrCCUColor_t, FxBool, FxU32, FxBool);
typedef void (FX_CALL *PfnAlphaCombineExt)(
    GrACUColor_t, GrCombineMode_t, GrACUColor_t, GrCombineMode_t,
    GrACUColor_t, FxBool, GrACUColor_t, FxBool, FxU32, FxBool);
typedef void (FX_CALL *PfnAlphaBlendFunctionExt)(
    GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t,
    GrAlphaBlendFnc_t, GrAlphaBlendFnc_t, GrAlphaBlendOp_t);

typedef struct VsaProcs {
  PfnWinOpenExt            win_open_ext;
  PfnTBufferWriteMaskExt   tbuf_write_mask;
  PfnColorCombineExt       color_combine_ext;
  PfnAlphaCombineExt       alpha_combine_ext;
  PfnAlphaBlendFunctionExt alpha_blend_ext;
  int has_pixext;
  int has_combine;
  int has_texmirror;
  int has_fogcoord;
  int aa_samples;
} VsaProcs;

/* =========================================================================
 * Compact Interleaved Glide 3.x Vertex Layout
 * ========================================================================= */
typedef struct ObsG3Vert {
  float    x;
  float    y;
  float    z;
  float    w_or_oow;  /* GR_PARAM_Q in WINDOW_COORDS; GR_PARAM_W in CLIP_COORDS */
  uint32_t pargb;     /* GR_PARAM_PARGB (0xAARRGGBB) */
  float    s0;        /* GR_PARAM_ST0 */
  float    t0;
  float    fog;       /* GR_PARAM_FOG_EXT (reciprocal 1 / W_fog) */
} ObsG3Vert;

typedef struct TexSlot {
  FxU32     addr;
  GrTexInfo info;
  void*     data;
} TexSlot;

typedef enum TexId {
  TEX_MANDALA_FLOOR = 0,
  TEX_BRASS_FILIGREE = 1,
  TEX_CHROME_ENV    = 2,
  TEX_BRUSHED_BRASS = 3,
  TEX_AMBER_LENS    = 4,
  TEX_CAUSTIC_GLOW  = 5,
  TEX_STAR_VAULT    = 6,
  TEX_COUNT         = 7
} TexId;

typedef struct DemoState {
  ObsCliConfig cli;
  VsaProcs     vsa;
  GrContext_t  ctx;
  int          width;
  int          height;
  int          coord_mode; /* 0 = WINDOW, 1 = CLIP */
  FxU32        wdepth_far;

  /* Interactive toggles */
  int tbuf_mode;
  int soft_reflections;
  int tex_mirror;
  int optical_sheen_2x;
  int fogcoord_enabled;
  int cam_preset;
  int paused;
  int show_hud;

  /* Timing & telemetry */
  float  sim_time;
  double fps_smooth;
  int    frame_idx;
  float  osc_wave[48];

  /* Textures */
  TexSlot textures[TEX_COUNT];

  /* Procedural meshes */
  ObsMesh mesh_floor;
  ObsMesh mesh_pillars;
  ObsMesh mesh_arches;
  ObsMesh mesh_dome;
  ObsMesh mesh_dial_ring;
  ObsMesh mesh_dial_hand;
  ObsMesh mesh_gear_large;
  ObsMesh mesh_gear_small;
  ObsMesh mesh_pendulum_arm;
  ObsMesh mesh_pendulum_bob;
  ObsMesh mesh_escape_wheel;
  ObsMesh mesh_lens_frame;
  ObsMesh mesh_lens_glass;
  ObsMesh mesh_lens_inner;

  /* Reusable vertex batch buffer */
  ObsG3Vert* batch_verts;
  void**     batch_ptrs;
  uint32_t   batch_cap;
} DemoState;

/* =========================================================================
 * Extension Resolution & Coordinate Space / Layout Helpers
 * ========================================================================= */
static int ext_list_contains(const char* ext_str, const char* token) {
  size_t tlen;
  const char* p;
  if (!ext_str || !token || !token[0]) return 0;
  tlen = strlen(token);
  p = ext_str;
  while ((p = strstr(p, token)) != NULL) {
    int left_ok  = (p == ext_str || p[-1] == ' ');
    int right_ok = (p[tlen] == '\0' || p[tlen] == ' ');
    if (left_ok && right_ok) return 1;
    p += tlen;
  }
  return 0;
}

static void resolve_vsa_procs(VsaProcs* vsa) {
  const char* exts = grGetString(GR_EXTENSION);
  GrProc p;
  memset(vsa, 0, sizeof(*vsa));

  vsa->has_pixext    = ext_list_contains(exts, "PIXEXT");
  vsa->has_combine   = ext_list_contains(exts, "COMBINE");
  vsa->has_texmirror = ext_list_contains(exts, "TEXMIRROR");
  vsa->has_fogcoord  = ext_list_contains(exts, "FOGCOORD");

#define LOAD_PROC(field, sym)                        \
  do {                                               \
    p = grGetProcAddress((char*)(sym));              \
    if (p) {                                         \
      memcpy(&vsa->field, &p, sizeof(vsa->field));   \
    }                                                \
  } while (0)

  LOAD_PROC(win_open_ext,      "grSstWinOpenExt");
  LOAD_PROC(tbuf_write_mask,   "grTBufferWriteMaskExt");
  LOAD_PROC(color_combine_ext, "grColorCombineExt");
  LOAD_PROC(alpha_combine_ext, "grAlphaCombineExt");
  LOAD_PROC(alpha_blend_ext,   "grAlphaBlendFunctionExt");
#undef LOAD_PROC
}

static void set_tbuffer_mask(const DemoState* st, FxU32 mask) {
  if (st->vsa.tbuf_write_mask && st->vsa.aa_samples >= 4) {
    st->vsa.tbuf_write_mask(mask);
  }
}

static void setup_vertex_layout(DemoState* st, int use_clip_coords) {
  if (st->coord_mode == use_clip_coords) return;

  grReset(GR_VERTEX_PARAMETER);
  grVertexLayout(GR_PARAM_XY,      (FxI32)offsetof(ObsG3Vert, x),        GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_Z,       (FxI32)offsetof(ObsG3Vert, z),        GR_PARAM_ENABLE);
  if (use_clip_coords) {
    grVertexLayout(GR_PARAM_W,     (FxI32)offsetof(ObsG3Vert, w_or_oow), GR_PARAM_ENABLE);
  } else {
    grVertexLayout(GR_PARAM_Q,     (FxI32)offsetof(ObsG3Vert, w_or_oow), GR_PARAM_ENABLE);
  }
  grVertexLayout(GR_PARAM_PARGB,   (FxI32)offsetof(ObsG3Vert, pargb),    GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_ST0,     (FxI32)offsetof(ObsG3Vert, s0),       GR_PARAM_ENABLE);
  grVertexLayout(GR_PARAM_FOG_EXT, (FxI32)offsetof(ObsG3Vert, fog),      GR_PARAM_ENABLE);

  grCoordinateSpace(use_clip_coords ? GR_CLIP_COORDS : GR_WINDOW_COORDS);
  if (use_clip_coords) {
    grViewport(0, 0, (FxI32)st->width, (FxI32)st->height);
    grDepthRange(0.0f, 1.0f);
  }
  st->coord_mode = use_clip_coords;
}

static void set_standard_combiner(int textured) {
  if (textured) {
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED,
                   GR_COMBINE_OTHER_TEXTURE,
                   FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER,
                   GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED,
                   GR_COMBINE_OTHER_TEXTURE,
                   FXFALSE);
  } else {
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
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
}

static void set_optical_2x_combiner(const DemoState* st, uint32_t spec_rim_argb) {
  if (st->optical_sheen_2x && st->vsa.has_combine &&
      st->vsa.color_combine_ext && st->vsa.alpha_combine_ext) {
    grConstantColorValue(spec_rim_argb);
    /* 4-input VSA-100 COMBINE with shift=1 (2x overbright optical sheen):
     * RGB = ((TEX_RGB + 0) * ITRGB + CONSTANT_COLOR) * 2
     */
    st->vsa.color_combine_ext(
        GR_CMBX_TEXTURE_RGB,    GR_FUNC_MODE_X,
        GR_CMBX_ZERO,           GR_FUNC_MODE_ZERO,
        GR_CMBX_ITRGB,          FXFALSE,
        GR_CMBX_CONSTANT_COLOR, FXFALSE,
        1u, FXFALSE);
    st->vsa.alpha_combine_ext(
        GR_CMBX_TEXTURE_ALPHA,  GR_FUNC_MODE_X,
        GR_CMBX_ZERO,           GR_FUNC_MODE_ZERO,
        GR_CMBX_ITALPHA,        FXFALSE,
        GR_CMBX_ZERO,           FXFALSE,
        0u, FXFALSE);
  } else {
    set_standard_combiner(1);
  }
}

static void set_blend_opaque(const DemoState* st) {
  if (st->vsa.has_combine && st->vsa.alpha_blend_ext) {
    st->vsa.alpha_blend_ext(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD,
                            GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
  } else {
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  }
}

static void set_blend_alpha(const DemoState* st) {
  if (st->vsa.has_combine && st->vsa.alpha_blend_ext) {
    st->vsa.alpha_blend_ext(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                            GR_BLEND_OP_ADD,
                            GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
  } else {
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
  }
}

static void set_blend_additive(const DemoState* st) {
  if (st->vsa.has_combine && st->vsa.alpha_blend_ext) {
    st->vsa.alpha_blend_ext(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE, GR_BLEND_OP_ADD,
                            GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_OP_ADD);
  } else {
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE,
                         GR_BLEND_ONE, GR_BLEND_ZERO);
  }
}

static void apply_fog_state(const DemoState* st, int enable) {
  if (enable && st->fogcoord_enabled && st->vsa.has_fogcoord) {
    grFogMode(GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT);
  } else {
    grFogMode(GR_FOG_DISABLE);
  }
}

static void bind_texture(const DemoState* st, TexId id, int allow_mirror) {
  const TexSlot* slot = &st->textures[id];
  GrTextureClampMode_t clamp = GR_TEXTURECLAMP_WRAP;
  if (allow_mirror && st->tex_mirror && st->vsa.has_texmirror) {
    clamp = GR_TEXTURECLAMP_MIRROR_EXT;
  } else if (!allow_mirror && (id == TEX_AMBER_LENS || id == TEX_CAUSTIC_GLOW ||
                               id == TEX_CHROME_ENV)) {
    clamp = GR_TEXTURECLAMP_CLAMP;
  }
  grTexClampMode(GR_TMU0, clamp, clamp);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_NEAREST, FXFALSE);
  grTexSource(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH,
              (GrTexInfo*)&slot->info);
}

/* =========================================================================
 * Procedural Texture Generators (Chapter III Custom Quarter-Tiles & Optics)
 * ========================================================================= */

/* Quarter-tile obsidian & inlaid brass mandala designed to fold symmetrically
 * under GR_TEXTURECLAMP_MIRROR_EXT!
 */
static void gen_tex_mandala_quarter(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h; /* 0..1 quadrant */
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w; /* 0..1 quadrant */
      /* Quarter-tile mandala center sits at corner (0,0) so MIRROR_EXT unfolds
       * a full 4-way symmetrical obsidian & brass astrolabe medallion! */
      float r = obs_sqrtf(fu * fu + fv * fv);
      float ang = obs_atan2f(fv, fu);
      float turb = obs_fbm_tile(fu, fv, 4, 3, 911u);
      float vein = obs_powf(
          obs_clampf(1.0f - obs_fabsf(obs_sinf((fu * 2.5f + fv * 2.0f + turb * 2.2f) * OBS_PI)),
                     0.0f, 1.0f),
          5.0f);

      /* Deep dark obsidian marble base */
      float cr = 0.055f + 0.055f * turb + 0.24f * vein;
      float cg = 0.062f + 0.060f * turb + 0.18f * vein;
      float cb = 0.095f + 0.085f * turb + 0.11f * vein;

      /* Concentric brass compass arcs around (0,0) and corner rosette at (1,1) */
      float r_corner = obs_sqrtf((1.0f - fu) * (1.0f - fu) + (1.0f - fv) * (1.0f - fv));
      int ring_main = (obs_fabsf(r - 0.86f) < 0.024f ||
                       obs_fabsf(r - 0.58f) < 0.020f ||
                       obs_fabsf(r - 0.28f) < 0.018f);
      int radial_spoke = (r > 0.26f && r < 0.88f &&
                          obs_fabsf(obs_sinf(ang * 6.0f)) < 0.075f);
      int rosette = (obs_fabsf(r_corner - 0.22f) < 0.018f ||
                     (r_corner < 0.10f));
      int border = (fu > 0.965f || fv > 0.965f);
      int diag_inlay = (obs_fabsf(fu - fv) < 0.014f && r > 0.28f && r < 0.86f);

      if (ring_main || radial_spoke || rosette || diag_inlay) {
        float sheen = 0.78f + 0.22f * obs_sinf((fu + fv) * 14.0f);
        cr = 0.88f * sheen;
        cg = 0.66f * sheen;
        cb = 0.24f * sheen;
      } else if (border) {
        cr = 0.55f;
        cg = 0.42f;
        cb = 0.18f;
      }

      dst[y * w + x] = obs_argb_f(1.0f, cr, cg, cb);
    }
  }
}

/* Quarter-tile baroque brass filigree for pillars, arches & clockwork dials
 * (folds symmetrically via GR_TEXTURECLAMP_MIRROR_EXT).
 */
static void gen_tex_brass_filigree_quarter(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w;
      float grain = obs_vnoise_tile(fu * 16.0f, fv * 32.0f, 32, 1337u);
      /* Dark bronze recessed ground */
      float cr = 0.18f + 0.08f * grain;
      float cg = 0.14f + 0.06f * grain;
      float cb = 0.09f + 0.04f * grain;

      /* Asymmetric scroll curve + corner arch that mirrors into ornate gothic tracery */
      float d_arc = obs_sqrtf((fu - 0.15f) * (fu - 0.15f) + (fv - 0.15f) * (fv - 0.15f));
      float scroll = obs_fabsf(fv - (0.50f + 0.28f * obs_sinf(fu * OBS_PI * 1.5f)));
      int trim = (fu < 0.06f || fv < 0.06f || fu > 0.94f || fv > 0.94f);
      int filigree = (obs_fabsf(d_arc - 0.62f) < 0.032f ||
                      obs_fabsf(d_arc - 0.36f) < 0.025f ||
                      scroll < 0.040f);
      if (trim || filigree) {
        float bevel = 0.80f + 0.25f * grain;
        cr = obs_clampf(0.84f * bevel, 0.0f, 1.0f);
        cg = obs_clampf(0.64f * bevel, 0.0f, 1.0f);
        cb = obs_clampf(0.25f * bevel, 0.0f, 1.0f);
      }
      dst[y * w + x] = obs_argb_f(1.0f, cr, cg, cb);
    }
  }
}

/* Concentric amber optical lens glass with Fresnel rim & etched optical rings */
static void gen_tex_amber_lens(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f;
      float r = obs_sqrtf(fu * fu + fv * fv);
      if (r > 1.0f) {
        dst[y * w + x] = 0x00000000u;
        continue;
      }
      {
        float ang = obs_atan2f(fv, fu);
        float fresnel = obs_powf(r, 2.2f);
        float spec = obs_powf(obs_maxf(0.0f, 1.0f - obs_sqrtf((fu + 0.35f) * (fu + 0.35f) +
                                                              (fv + 0.35f) * (fv + 0.35f)) * 1.4f),
                              3.0f);
        int ring = (obs_fabsf(r - 0.90f) < 0.030f ||
                    obs_fabsf(r - 0.62f) < 0.018f ||
                    obs_fabsf(r - 0.32f) < 0.014f);
        int cross = ((obs_fabsf(fu) < 0.012f || obs_fabsf(fv) < 0.012f) && r > 0.32f && r < 0.90f);
        float caustic = 0.08f * (0.5f + 0.5f * obs_sinf(ang * 8.0f + r * 9.0f));

        float cr = obs_clampf(0.42f + 0.45f * fresnel + 0.65f * spec + caustic, 0.0f, 1.0f);
        float cg = obs_clampf(0.24f + 0.34f * fresnel + 0.55f * spec + caustic * 0.7f, 0.0f, 1.0f);
        float cb = obs_clampf(0.06f + 0.14f * fresnel + 0.40f * spec, 0.0f, 1.0f);
        float ca = obs_clampf(0.24f + 0.58f * fresnel + 0.25f * spec, 0.0f, 0.95f);

        if (ring || cross) {
          cr = 1.0f;
          cg = 0.84f;
          cb = 0.40f;
          ca = 0.92f;
        }
        dst[y * w + x] = obs_argb_f(ca, cr, cg, cb);
      }
    }
  }
}

/* Vaulted obsidian starfield dome with amber celestial meridian grid */
static void gen_tex_star_vault(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float neb = obs_fbm_tile(fu, fv, 4, 3, 2029u);
      float cr = 0.03f + 0.06f * neb;
      float cg = 0.04f + 0.06f * neb;
      float cb = 0.08f + 0.12f * neb;

      /* Subtle golden astrolabe celestial latitude/longitude arcs */
      int grid_u = ((x * 4) % w < 1);
      int grid_v = ((y * 4) % h < 1);
      if (grid_u || grid_v) {
        cr += 0.22f;
        cg += 0.16f;
        cb += 0.05f;
      }
      /* Deterministic star speckles */
      if ((obs_hash2u((uint32_t)x, (uint32_t)y, 777u) & 0xFFu) == 0u) {
        cr = 1.0f;
        cg = 0.90f;
        cb = 0.68f;
      }
      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(cr, 0.0f, 1.0f),
                                  obs_clampf(cg, 0.0f, 1.0f),
                                  obs_clampf(cb, 0.0f, 1.0f));
    }
  }
}

static void gen_tex_liquid_chrome(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f;
      float r2 = fu * fu + fv * fv;
      float nz = (r2 < 1.0f) ? obs_sqrtf(1.0f - r2) : 0.0f;
      ObsVec3 n = obs_vec3_normalize(obs_vec3(fu, -fv, nz));
      float d_amber = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3(-0.55f, -0.30f, 0.78f))));
      float d_key   = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3( 0.45f,  0.60f, 0.66f))));
      float spec_a  = obs_powf(d_amber, 6.0f);
      float spec_k  = obs_powf(d_key, 12.0f);
      float horizon = obs_smoothstepf(-0.14f, 0.16f, n.y);
      float band    = 0.48f * obs_powf(obs_maxf(0.0f, 1.0f - obs_fabsf(n.y - 0.06f) * 4.8f), 2.2f);
      float r = 0.16f + 0.36f * horizon + band + 0.58f * spec_a + 0.45f * spec_k;
      float g = 0.18f + 0.38f * horizon + band + 0.32f * spec_a + 0.47f * spec_k;
      float b = 0.22f + 0.42f * horizon + band + 0.10f * spec_a + 0.52f * spec_k;
      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(r, 0.0f, 1.0f),
                                  obs_clampf(g, 0.0f, 1.0f),
                                  obs_clampf(b, 0.0f, 1.0f));
    }
  }
}

static int upload_procedural_texture(DemoState* st, TexId id,
                                     const uint32_t* base_rgba,
                                     GrTextureFormat_t fmt,
                                     FxU32* io_tmu_addr) {
  int total_texels = obs_mipchain_texel_count(TEX_SIZE, TEX_SIZE, TEX_MIP_COUNT);
  uint32_t* mip_rgba = (uint32_t*)malloc((size_t)total_texels * sizeof(uint32_t));
  uint16_t* encoded  = (uint16_t*)malloc((size_t)total_texels * sizeof(uint16_t));
  TexSlot* slot = &st->textures[id];
  FxU32 mem_req;

  if (!mip_rgba || !encoded) {
    free(mip_rgba);
    free(encoded);
    return 0;
  }

  obs_build_mipchain_rgba(base_rgba, TEX_SIZE, TEX_SIZE, mip_rgba, TEX_MIP_COUNT);
  if (fmt == GR_TEXFMT_ARGB_4444) {
    obs_encode_argb4444(mip_rgba, total_texels, 1, encoded);
  } else {
    obs_encode_rgb565(mip_rgba, total_texels, 1, encoded);
  }
  free(mip_rgba);

  slot->info.smallLodLog2    = GR_LOD_LOG2_1;
  slot->info.largeLodLog2    = TEX_LOD;
  slot->info.aspectRatioLog2 = GR_ASPECT_LOG2_1x1;
  slot->info.format          = fmt;
  slot->info.data            = encoded;
  slot->data                 = encoded;

  mem_req = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  slot->addr = *io_tmu_addr;
  grTexDownloadMipMap(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  *io_tmu_addr += mem_req;
  return 1;
}

static int init_textures(DemoState* st) {
  uint32_t* scratch = (uint32_t*)malloc((size_t)(TEX_SIZE * TEX_SIZE) * sizeof(uint32_t));
  FxU32 tmu_addr = grTexMinAddress(GR_TMU0);
  int ok = 1;
  if (!scratch) return 0;

  gen_tex_mandala_quarter(scratch, TEX_SIZE, TEX_SIZE);
  ok = ok && upload_procedural_texture(st, TEX_MANDALA_FLOOR, scratch, GR_TEXFMT_RGB_565, &tmu_addr);

  gen_tex_brass_filigree_quarter(scratch, TEX_SIZE, TEX_SIZE);
  ok = ok && upload_procedural_texture(st, TEX_BRASS_FILIGREE, scratch, GR_TEXFMT_RGB_565, &tmu_addr);

  gen_tex_liquid_chrome(scratch, TEX_SIZE, TEX_SIZE);
  ok = ok && upload_procedural_texture(st, TEX_CHROME_ENV, scratch, GR_TEXFMT_RGB_565, &tmu_addr);

  obs_tex_brushed_metal(scratch, TEX_SIZE, TEX_SIZE, 1);
  ok = ok && upload_procedural_texture(st, TEX_BRUSHED_BRASS, scratch, GR_TEXFMT_RGB_565, &tmu_addr);

  gen_tex_amber_lens(scratch, TEX_SIZE, TEX_SIZE);
  ok = ok && upload_procedural_texture(st, TEX_AMBER_LENS, scratch, GR_TEXFMT_ARGB_4444, &tmu_addr);

  obs_tex_lightmap_glow(scratch, TEX_SIZE, TEX_SIZE, 1);
  ok = ok && upload_procedural_texture(st, TEX_CAUSTIC_GLOW, scratch, GR_TEXFMT_ARGB_4444, &tmu_addr);

  gen_tex_star_vault(scratch, TEX_SIZE, TEX_SIZE);
  ok = ok && upload_procedural_texture(st, TEX_STAR_VAULT, scratch, GR_TEXFMT_RGB_565, &tmu_addr);

  free(scratch);
  return ok;
}

/* =========================================================================
 * Procedural Scene Geometry Construction
 * ========================================================================= */
static void build_floor_mesh(ObsMesh* m, int grid_n) {
  int ix, iz;
  float min_x = -9.5f, max_x = 9.5f;
  float min_z = -5.5f, max_z = 16.5f;
  obs_mesh_init(m);

  for (iz = 0; iz < grid_n; ++iz) {
    float tz0 = (float)iz / (float)grid_n;
    float tz1 = (float)(iz + 1) / (float)grid_n;
    float z0 = obs_lerpf(min_z, max_z, tz0);
    float z1 = obs_lerpf(min_z, max_z, tz1);
    float v0 = tz0 * 6.0f; /* 6 quarter-tile mirrors across hall depth */
    float v1 = tz1 * 6.0f;
    for (ix = 0; ix < grid_n; ++ix) {
      float tx0 = (float)ix / (float)grid_n;
      float tx1 = (float)(ix + 1) / (float)grid_n;
      float x0 = obs_lerpf(min_x, max_x, tx0);
      float x1 = obs_lerpf(min_x, max_x, tx1);
      float u0 = tx0 * 6.0f;
      float u1 = tx1 * 6.0f;
      ObsVec3 n = obs_vec3(0.0f, 1.0f, 0.0f);
      uint32_t a = obs_mesh_push_vert(m, obs_vec3(x0, 0.0f, z0), n, u0, v0, 0xA8FFFFFFu);
      uint32_t b = obs_mesh_push_vert(m, obs_vec3(x1, 0.0f, z0), n, u1, v0, 0xA8FFFFFFu);
      uint32_t c = obs_mesh_push_vert(m, obs_vec3(x1, 0.0f, z1), n, u1, v1, 0xA8FFFFFFu);
      uint32_t d = obs_mesh_push_vert(m, obs_vec3(x0, 0.0f, z1), n, u0, v1, 0xA8FFFFFFu);
      obs_mesh_push_quad(m, a, b, c, d);
    }
  }
}

static void build_disc_mesh(ObsMesh* m, float radius, int segs, uint32_t col) {
  int i;
  uint32_t center_v;
  obs_mesh_init(m);
  center_v = obs_mesh_push_vert(m, obs_vec3(0.0f, 0.0f, 0.0f),
                                obs_vec3(0.0f, 0.0f, -1.0f), 0.5f, 0.5f, col);
  for (i = 0; i < segs; ++i) {
    float a0 = (float)i * OBS_TWO_PI / (float)segs;
    float a1 = (float)(i + 1) * OBS_TWO_PI / (float)segs;
    float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
    float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
    uint32_t v0 = obs_mesh_push_vert(m, obs_vec3(c0 * radius, s0 * radius, 0.0f),
                                     obs_vec3(0.0f, 0.0f, -1.0f),
                                     0.5f + 0.5f * c0, 0.5f - 0.5f * s0, col);
    uint32_t v1 = obs_mesh_push_vert(m, obs_vec3(c1 * radius, s1 * radius, 0.0f),
                                     obs_vec3(0.0f, 0.0f, -1.0f),
                                     0.5f + 0.5f * c1, 0.5f - 0.5f * s1, col);
    obs_mesh_push_tri(m, center_v, v0, v1);
  }
}

static void init_scene_meshes(DemoState* st) {
  int i;
  int low = st->cli.lowpoly;

  /* 1. Mandala Mirror Floor */
  build_floor_mesh(&st->mesh_floor, low ? 8 : 14);

  /* 2. Obsidian-and-Brass Colonnade Pillars (8 pillars in 4 pairs) */
  obs_mesh_init(&st->mesh_pillars);
  for (i = 0; i < 4; ++i) {
    float pz = -1.2f + (float)i * 4.4f;
    obs_mesh_append_chamfered_pillar(&st->mesh_pillars, obs_vec3(-5.2f, 0.0f, pz),
                                     0.62f, 6.2f, 0.16f, 0xFFFFFFFFu);
    obs_mesh_append_chamfered_pillar(&st->mesh_pillars, obs_vec3( 5.2f, 0.0f, pz),
                                     0.62f, 6.2f, 0.16f, 0xFFFFFFFFu);
    /* Brass plinth caps */
    obs_mesh_append_box(&st->mesh_pillars, obs_vec3(-5.2f, 0.18f, pz),
                        1.55f, 0.36f, 1.55f, 0xFFD8B870u);
    obs_mesh_append_box(&st->mesh_pillars, obs_vec3( 5.2f, 0.18f, pz),
                        1.55f, 0.36f, 1.55f, 0xFFD8B870u);
  }

  /* 3. Vaulted Arches & Pendulum Gantry Crossbeam */
  obs_mesh_init(&st->mesh_arches);
  for (i = 0; i < 4; ++i) {
    float pz = -1.2f + (float)i * 4.4f;
    obs_mesh_append_vaulted_arch(&st->mesh_arches, obs_vec3(0.0f, 5.4f, pz),
                                 4.75f, 5.45f, 0.55f, low ? 10 : 18, 0xFFE8C880u);
  }
  /* Central pendulum bridge beam */
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(0.0f, PENDULUM_PIVOT_Y + 0.18f, PENDULUM_PIVOT_Z),
                      10.4f, 0.34f, 0.42f, 0xFFE8C880u);
  /* Grounded brass floor pedestals & stanchions anchoring both optical lenses */
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(LENS_FRONT_X, 0.14f, LENS_FRONT_Z),
                      0.92f, 0.28f, 0.62f, 0xFFD8B874u);
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(LENS_FRONT_X, 0.80f, LENS_FRONT_Z),
                      0.18f, 1.32f, 0.18f, 0xFFE8C880u);
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(LENS_BACK_X, 0.14f, LENS_BACK_Z),
                      1.05f, 0.28f, 0.68f, 0xFFD8B874u);
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(LENS_BACK_X, 0.94f, LENS_BACK_Z),
                      0.20f, 1.60f, 0.20f, 0xFFE8C880u);

  /* 4. Vaulted Celestial Star Dome (rendered via GR_CLIP_COORDS) */
  obs_mesh_init(&st->mesh_dome);
  obs_mesh_append_dome(&st->mesh_dome, obs_vec3(0.0f, 1.5f, 5.0f),
                       19.5f, low ? 6 : 10, low ? 12 : 20, 1, 0xFFFFFFFFu);

  /* 5. Etched Brass Dial Bezel & Rotating Hand */
  obs_mesh_init(&st->mesh_dial_ring);
  obs_mesh_append_astrolabe_ring(&st->mesh_dial_ring, obs_vec3(0.0f, 0.0f, 0.0f),
                                 1.45f, 1.85f, 0.22f, low ? 16 : 28, 0xFFFFDDA0u);
  /* Rotate ring from XZ to XY plane */
  obs_mesh_transform(&st->mesh_dial_ring, obs_mat4_rotate_x(OBS_HALF_PI));

  obs_mesh_init(&st->mesh_dial_hand);
  obs_mesh_append_box(&st->mesh_dial_hand, obs_vec3(0.0f, 0.65f, 0.0f),
                      0.11f, 1.30f, 0.08f, 0xFFFFE090u);

  /* 6. Distant Meshing Gears */
  obs_mesh_init(&st->mesh_gear_large);
  obs_mesh_append_gear(&st->mesh_gear_large, obs_vec3(0.0f, 0.0f, 0.0f),
                       0.55f, 1.55f, 0.28f, 0.26f, low ? 10 : 16, 0xFFFFDDA0u);

  obs_mesh_init(&st->mesh_gear_small);
  obs_mesh_append_gear(&st->mesh_gear_small, obs_vec3(0.0f, 0.0f, 0.0f),
                       0.32f, 0.92f, 0.24f, 0.24f, low ? 8 : 12, 0xFFE6C888u);

  /* 7. High-Speed Chrome Escapement Pendulum (pivot at local origin, hangs -Y) */
  obs_mesh_init(&st->mesh_pendulum_arm);
  obs_mesh_append_box(&st->mesh_pendulum_arm, obs_vec3(0.0f, -PENDULUM_LEN * 0.5f, 0.0f),
                      0.14f, PENDULUM_LEN, 0.10f, 0xFFE8F0FFu);
  obs_mesh_append_box(&st->mesh_pendulum_arm, obs_vec3(0.0f, -PENDULUM_LEN * 0.34f, 0.0f),
                      0.78f, 0.11f, 0.14f, 0xFFFFD888u);
  obs_mesh_append_box(&st->mesh_pendulum_arm, obs_vec3(0.0f, -PENDULUM_LEN * 0.70f, 0.0f),
                      0.56f, 0.09f, 0.14f, 0xFFFFD888u);

  obs_mesh_init(&st->mesh_pendulum_bob);
  obs_mesh_append_crystal(&st->mesh_pendulum_bob, obs_vec3(0.0f, -PENDULUM_LEN, 0.0f),
                          0.68f, 0.84f, low ? 6 : 8, 0xFFFFFFFFu);
  {
    ObsMesh rim;
    obs_mesh_init(&rim);
    obs_mesh_append_torus(&rim, obs_vec3(0.0f, 0.0f, 0.0f),
                          0.82f, 0.11f, low ? 14 : 22, low ? 6 : 10, 0xFFFFE6A8u);
    obs_mesh_transform(&rim, obs_mat4_mul(obs_mat4_translate(0.0f, -PENDULUM_LEN, 0.0f),
                                          obs_mat4_rotate_x(OBS_HALF_PI)));
    {
      uint32_t k, base_v = st->mesh_pendulum_bob.vert_count;
      for (k = 0u; k < rim.vert_count; ++k) {
        obs_mesh_push_vert(&st->mesh_pendulum_bob, rim.verts[k].pos,
                           rim.verts[k].normal, rim.verts[k].u, rim.verts[k].v,
                           rim.verts[k].color);
      }
      for (k = 0u; k + 2u < rim.index_count; k += 3u) {
        obs_mesh_push_tri(&st->mesh_pendulum_bob,
                          base_v + rim.indices[k],
                          base_v + rim.indices[k + 1u],
                          base_v + rim.indices[k + 2u]);
      }
    }
    obs_mesh_free(&rim);
  }

  /* 8. Chrome Escapement Wheel */
  obs_mesh_init(&st->mesh_escape_wheel);
  obs_mesh_append_gear(&st->mesh_escape_wheel, obs_vec3(0.0f, 0.0f, 0.0f),
                       0.38f, 1.15f, 0.26f, 0.16f, low ? 10 : 14, 0xFFE8F0FFu);

  /* 9. Floating Concentric Amber Optical Lens Assembly */
  obs_mesh_init(&st->mesh_lens_frame);
  obs_mesh_append_astrolabe_ring(&st->mesh_lens_frame, obs_vec3(0.0f, 0.0f, 0.0f),
                                 0.88f, 1.06f, 0.14f, low ? 16 : 28, 0xFFFFD888u);
  obs_mesh_transform(&st->mesh_lens_frame, obs_mat4_rotate_x(OBS_HALF_PI));

  obs_mesh_init(&st->mesh_lens_inner);
  obs_mesh_append_astrolabe_ring(&st->mesh_lens_inner, obs_vec3(0.0f, 0.0f, 0.0f),
                                 0.66f, 0.76f, 0.10f, low ? 14 : 22, 0xFFE8F0FFu);
  obs_mesh_transform(&st->mesh_lens_inner, obs_mat4_rotate_x(OBS_HALF_PI));

  build_disc_mesh(&st->mesh_lens_glass, 0.88f, low ? 16 : 24, 0xCCFFB850u);
}

static void free_scene_meshes(DemoState* st) {
  obs_mesh_free(&st->mesh_floor);
  obs_mesh_free(&st->mesh_pillars);
  obs_mesh_free(&st->mesh_arches);
  obs_mesh_free(&st->mesh_dome);
  obs_mesh_free(&st->mesh_dial_ring);
  obs_mesh_free(&st->mesh_dial_hand);
  obs_mesh_free(&st->mesh_gear_large);
  obs_mesh_free(&st->mesh_gear_small);
  obs_mesh_free(&st->mesh_pendulum_arm);
  obs_mesh_free(&st->mesh_pendulum_bob);
  obs_mesh_free(&st->mesh_escape_wheel);
  obs_mesh_free(&st->mesh_lens_frame);
  obs_mesh_free(&st->mesh_lens_glass);
  obs_mesh_free(&st->mesh_lens_inner);
}

/* =========================================================================
 * Lighting, FogCoord & Mesh Submission (WINDOW_COORDS & CLIP_COORDS)
 * ========================================================================= */
static float compute_fog_oow(float view_z) {
  /* Map view distance [FOG_NEAR_DIST .. FOG_FAR_DIST] into authentic Glide
   * fog-table W range [1 .. 65535], returning reciprocal 1 / W_fog for
   * GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT (GR_PARAM_FOG_EXT).
   */
  float t = obs_clampf((view_z - FOG_NEAR_DIST) / (FOG_FAR_DIST - FOG_NEAR_DIST),
                       0.0f, 1.0f);
  float w_fog = 1.0f + t * t * 65534.0f;
  return 1.0f / w_fog;
}

static uint32_t shade_vertex_color(ObsVec3 world_n, uint32_t base_argb,
                                   int metallic_chrome) {
  ObsVec3 n = obs_vec3_normalize(world_n);
  /* Warm amber overhead key + cool indigo rim bounce */
  ObsVec3 l_key = obs_vec3_normalize(obs_vec3(-0.35f, 0.82f, -0.45f));
  ObsVec3 l_rim = obs_vec3_normalize(obs_vec3( 0.55f, 0.25f,  0.79f));
  float ndl1 = obs_maxf(0.0f, obs_vec3_dot(n, l_key));
  float ndl2 = obs_maxf(0.0f, obs_vec3_dot(n, l_rim));

  float a = (float)obs_argb_a(base_argb) / 255.0f;
  float r = (float)obs_argb_r(base_argb) / 255.0f;
  float g = (float)obs_argb_g(base_argb) / 255.0f;
  float b = (float)obs_argb_b(base_argb) / 255.0f;

  float lit_r, lit_g, lit_b;
  if (metallic_chrome) {
    float spec = obs_powf(ndl1, 3.0f) * 0.72f;
    lit_r = r * (0.62f + 0.72f * ndl1 + 0.22f * ndl2 + spec);
    lit_g = g * (0.65f + 0.68f * ndl1 + 0.28f * ndl2 + spec * 0.95f);
    lit_b = b * (0.72f + 0.58f * ndl1 + 0.42f * ndl2 + spec * 0.90f);
  } else {
    lit_r = r * (0.34f + 0.78f * ndl1 + 0.16f * ndl2);
    lit_g = g * (0.32f + 0.66f * ndl1 + 0.20f * ndl2);
    lit_b = b * (0.36f + 0.48f * ndl1 + 0.32f * ndl2);
  }

  return obs_argb_f(a, obs_clampf(lit_r, 0.0f, 1.0f),
                    obs_clampf(lit_g, 0.0f, 1.0f),
                    obs_clampf(lit_b, 0.0f, 1.0f));
}

static void flush_window_batch(DemoState* st, uint32_t vert_count) {
  if (vert_count < 3u) return;
  grDrawVertexArrayContiguous(GR_TRIANGLES, vert_count, st->batch_verts,
                              (FxU32)sizeof(ObsG3Vert));
}

static void draw_mesh_window(DemoState* st, const ObsMesh* m, ObsMat4 model,
                             ObsMat4 view, const ObsCamera* cam,
                             float uv_scale, int spherical_envmap,
                             int metallic_chrome, float alpha_scale) {
  uint32_t t, tri_count;
  uint32_t batch_v = 0u;
  float sw = (float)st->width;
  float sh = (float)st->height;
  ObsMat4 mv = obs_mat4_mul(view, model);

  if (!m || m->index_count < 3u) return;
  setup_vertex_layout(st, 0);

  tri_count = m->index_count / 3u;
  for (t = 0u; t < tri_count; ++t) {
    ObsClipVertex tri_in[3];
    ObsClipVertex clipped[OBS_FRUSTUM_MAX_TRIS][3];
    int c_count, c_idx, k;

    for (k = 0; k < 3; ++k) {
      const ObsVertex* sv = &m->verts[m->indices[t * 3u + (uint32_t)k]];
      ObsVec3 vp = obs_mat4_transform_point(mv, sv->pos);
      ObsVec3 wn = obs_vec3_normalize(obs_mat4_transform_dir(model, sv->normal));
      ObsVec3 vn = obs_vec3_normalize(obs_mat4_transform_dir(view, wn));
      uint32_t col = shade_vertex_color(wn, sv->color, metallic_chrome);

      tri_in[k].pos    = vp;
      tri_in[k].normal = vn;
      if (spherical_envmap) {
        tri_in[k].u0 = 0.5f + 0.48f * vn.x;
        tri_in[k].v0 = 0.5f - 0.48f * vn.y;
      } else {
        tri_in[k].u0 = sv->u * uv_scale;
        tri_in[k].v0 = sv->v * uv_scale;
      }
      tri_in[k].u1  = 0.0f;
      tri_in[k].v1  = 0.0f;
      tri_in[k].r   = (float)obs_argb_r(col) / 255.0f;
      tri_in[k].g   = (float)obs_argb_g(col) / 255.0f;
      tri_in[k].b   = (float)obs_argb_b(col) / 255.0f;
      tri_in[k].a   = ((float)obs_argb_a(col) / 255.0f) * alpha_scale;
      tri_in[k].fog = compute_fog_oow(vp.z);
    }

    c_count = obs_clip_tri_frustum(tri_in, cam->fov_y_rad, sw / sh, cam->z_near, clipped);
    for (c_idx = 0; c_idx < c_count; ++c_idx) {
      if (batch_v + 3u > st->batch_cap) {
        flush_window_batch(st, batch_v);
        batch_v = 0u;
      }
      for (k = 0; k < 3; ++k) {
        const ObsClipVertex* cv = &clipped[c_idx][k];
        ObsG3Vert* dst = &st->batch_verts[batch_v++];
        float sx, sy, oow;
        obs_project_view_point(cv->pos, cam->fov_y_rad, sw, sh, &sx, &sy, &oow);
        dst->x        = sx;
        dst->y        = sy;
        dst->z        = 0.0f;
        dst->w_or_oow = oow;
        dst->pargb    = obs_argb_f(cv->a, cv->r, cv->g, cv->b);
        dst->s0       = cv->u0 * 256.0f * oow;
        dst->t0       = cv->v0 * 256.0f * oow;
        dst->fog      = cv->fog;
      }
    }
  }

  flush_window_batch(st, batch_v);
}

/* Direct 4D clip-space submission using GR_CLIP_COORDS + grViewport/grDepthRange
 * + grDrawVertexArray (indirect pointer array) for the vaulted star dome.
 */
static void draw_mesh_clip_coords(DemoState* st, const ObsMesh* m,
                                  ObsMat4 model, ObsMat4 view,
                                  const ObsCamera* cam) {
  float aspect = (float)st->width / (float)st->height;
  float f = 1.0f / obs_tanf(cam->fov_y_rad * 0.5f);
  float zn = cam->z_near;
  float zf = cam->z_far;
  float inv_z = 1.0f / (zf - zn);
  ObsMat4 mv = obs_mat4_mul(view, model);
  uint32_t t, tri_count = m->index_count / 3u;
  uint32_t batch_v = 0u;

  if (!m || tri_count == 0u) return;
  setup_vertex_layout(st, 1);

  for (t = 0u; t < tri_count; ++t) {
    int k;
    if (batch_v + 3u > st->batch_cap) {
      grDrawVertexArray(GR_TRIANGLES, batch_v, st->batch_ptrs);
      batch_v = 0u;
    }
    for (k = 0; k < 3; ++k) {
      const ObsVertex* sv = &m->verts[m->indices[t * 3u + (uint32_t)k]];
      ObsVec3 vp = obs_mat4_transform_point(mv, sv->pos);
      ObsG3Vert* dst = &st->batch_verts[batch_v];
      st->batch_ptrs[batch_v] = dst;
      ++batch_v;

      /* Homogeneous clip coordinates:
       * X_clip = vp.x * (f / aspect)
       * Y_clip = -vp.y * f   (GR_ORIGIN_UPPER_LEFT maps yNdc=-1 to top)
       * Z_clip = vp.z * (zf + zn)/(zf - zn) - 2*zf*zn/(zf - zn)  -> [-w, +w]
       * W_clip = vp.z
       */
      dst->x        = vp.x * (f / aspect);
      dst->y        = -vp.y * f;
      dst->z        = vp.z * (zf + zn) * inv_z - (2.0f * zf * zn) * inv_z;
      dst->w_or_oow = vp.z;
      dst->pargb    = sv->color;
      dst->s0       = sv->u;
      dst->t0       = sv->v;
      dst->fog      = compute_fog_oow(vp.z) * vp.z; /* projected by 1/w in CLIP_COORDS */
    }
  }

  if (batch_v >= 3u) {
    grDrawVertexArray(GR_TRIANGLES, batch_v, st->batch_ptrs);
  }
}

/* Draw a radial amber lens corona billboard using GR_CLIP_COORDS + GR_TRIANGLE_FAN */
static void draw_clip_corona_quad(DemoState* st, ObsVec3 world_pos,
                                  ObsMat4 view, const ObsCamera* cam,
                                  float radius, uint32_t color_argb) {
  float aspect = (float)st->width / (float)st->height;
  float f = 1.0f / obs_tanf(cam->fov_y_rad * 0.5f);
  float zn = cam->z_near;
  float zf = cam->z_far;
  float inv_z = 1.0f / (zf - zn);
  ObsVec3 vp = obs_mat4_transform_point(view, world_pos);
  ObsG3Vert quad[4];
  void* ptrs[4];
  static const float kOff[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f},
                                   { 1.0f,  1.0f}, {-1.0f,  1.0f}};
  static const float kUV[4][2]  = {{0.0f, 1.0f}, {1.0f, 1.0f},
                                   {1.0f, 0.0f}, {0.0f, 0.0f}};
  int i;

  if (vp.z <= zn + 0.1f) return;
  setup_vertex_layout(st, 1);

  for (i = 0; i < 4; ++i) {
    float vx = vp.x + kOff[i][0] * radius;
    float vy = vp.y + kOff[i][1] * radius;
    quad[i].x        = vx * (f / aspect);
    quad[i].y        = -vy * f;
    quad[i].z        = vp.z * (zf + zn) * inv_z - (2.0f * zf * zn) * inv_z;
    quad[i].w_or_oow = vp.z;
    quad[i].pargb    = color_argb;
    quad[i].s0       = kUV[i][0];
    quad[i].t0       = kUV[i][1];
    quad[i].fog      = 1.0f;
    ptrs[i]          = &quad[i];
  }
  grDrawVertexArray(GR_TRIANGLE_FAN, 4, ptrs);
}

/* Crisp geometric optical reticle drawn via GR_CLIP_COORDS + grViewport/grDepthRange
 * using GR_TRIANGLE_STRIP rings & crosshair ticks!
 */
static void draw_clip_optical_reticle(DemoState* st) {
  ObsG3Vert verts[MAX_RETICLE_VERTS];
  void* ptrs[MAX_RETICLE_VERTS];
  float aspect = (float)st->width / (float)st->height;
  float r_in  = 0.56f;
  float r_out = 0.575f;
  int segs = 24;
  int i;
  uint32_t col_ring = 0x58FFB848u;
  uint32_t col_tick = 0x70FFE090u;

  setup_vertex_layout(st, 1);
  grDepthMask(FXFALSE);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  apply_fog_state(st, 0);
  set_standard_combiner(0);
  set_blend_additive(st);
  grCullMode(GR_CULL_DISABLE);

  /* Thin concentric optical reticle ring (GR_TRIANGLE_STRIP) */
  for (i = 0; i <= segs; ++i) {
    float ang = (float)i * OBS_TWO_PI / (float)segs;
    float ca = obs_cosf(ang);
    float sa = obs_sinf(ang);
    int idx = i * 2;
    verts[idx].x        = (ca * r_in) / aspect;
    verts[idx].y        = sa * r_in;
    verts[idx].z        = 0.0f;
    verts[idx].w_or_oow = 1.0f;
    verts[idx].pargb    = col_ring;
    verts[idx].s0       = 0.0f;
    verts[idx].t0       = 0.0f;
    verts[idx].fog      = 1.0f;
    ptrs[idx]           = &verts[idx];

    verts[idx + 1].x        = (ca * r_out) / aspect;
    verts[idx + 1].y        = sa * r_out;
    verts[idx + 1].z        = 0.0f;
    verts[idx + 1].w_or_oow = 1.0f;
    verts[idx + 1].pargb    = col_ring;
    verts[idx + 1].s0       = 0.0f;
    verts[idx + 1].t0       = 0.0f;
    verts[idx + 1].fog      = 1.0f;
    ptrs[idx + 1]           = &verts[idx + 1];
  }
  grDrawVertexArray(GR_TRIANGLE_STRIP, (FxU32)((segs + 1) * 2), ptrs);

  /* Four cardinal optical calibration ticks */
  for (i = 0; i < 4; ++i) {
    float ang = (float)i * OBS_HALF_PI;
    float ca = obs_cosf(ang);
    float sa = obs_sinf(ang);
    float tx = -sa * 0.008f;
    float ty =  ca * 0.008f;
    float r0 = 0.50f;
    float r1 = 0.64f;
    ObsG3Vert tick[4];
    void* tptrs[4];
    tick[0].x = (ca * r0 - tx) / aspect; tick[0].y = sa * r0 - ty;
    tick[1].x = (ca * r1 - tx) / aspect; tick[1].y = sa * r1 - ty;
    tick[2].x = (ca * r1 + tx) / aspect; tick[2].y = sa * r1 + ty;
    tick[3].x = (ca * r0 + tx) / aspect; tick[3].y = sa * r0 + ty;
    {
      int k;
      for (k = 0; k < 4; ++k) {
        tick[k].z = 0.0f;
        tick[k].w_or_oow = 1.0f;
        tick[k].pargb = col_tick;
        tick[k].s0 = 0.0f;
        tick[k].t0 = 0.0f;
        tick[k].fog = 1.0f;
        tptrs[k] = &tick[k];
      }
    }
    grDrawVertexArray(GR_TRIANGLE_FAN, 4, tptrs);
  }

  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
}

/* =========================================================================
 * Scene Sub-Passes (Architecture, Gears, Pendulum, Optical Lenses)
 * ========================================================================= */
static void draw_static_hall(DemoState* st, ObsMat4 root_xform,
                             ObsMat4 view, const ObsCamera* cam,
                             float t, int is_reflection) {
  ObsMat4 m;

  /* Starfield Vault Dome (main pass only, via GR_CLIP_COORDS) */
  if (!is_reflection) {
    grDepthMask(FXFALSE);
    grDepthBufferFunction(GR_CMP_LEQUAL);
    apply_fog_state(st, 0);
    set_standard_combiner(1);
    set_blend_opaque(st);
    bind_texture(st, TEX_STAR_VAULT, 0);
    grCullMode(GR_CULL_DISABLE);
    draw_mesh_clip_coords(st, &st->mesh_dome, root_xform, view, cam);
    grDepthBufferFunction(GR_CMP_LESS);
    grDepthMask(FXTRUE);
  }

  apply_fog_state(st, 1);
  set_standard_combiner(1);
  set_blend_opaque(st);
  grCullMode(GR_CULL_DISABLE);

  /* Pillars & Vaulted Arches with TEXMIRROR baroque brass filigree */
  bind_texture(st, TEX_BRASS_FILIGREE, 1);
  draw_mesh_window(st, &st->mesh_pillars, root_xform, view, cam,
                   2.0f, 0, 0, is_reflection ? 0.85f : 1.0f);
  draw_mesh_window(st, &st->mesh_arches, root_xform, view, cam,
                   2.0f, 0, 0, is_reflection ? 0.85f : 1.0f);

  /* Etched Brass Dials on rear gallery & side alcoves */
  bind_texture(st, TEX_BRUSHED_BRASS, 0);
  {
    static const float kDialPos[3][3] = {
      { 0.0f, 3.3f, 11.2f},
      {-2.85f, 3.0f, 6.20f},
      { 2.85f, 3.0f, 6.20f}
    };
    static const float kDialYaw[3] = {0.0f, 0.48f, -0.48f};
    int d;
    for (d = 0; d < 3; ++d) {
      ObsMat4 base = obs_mat4_mul(
          root_xform,
          obs_mat4_mul(obs_mat4_translate(kDialPos[d][0], kDialPos[d][1], kDialPos[d][2]),
                       obs_mat4_rotate_y(kDialYaw[d])));
      draw_mesh_window(st, &st->mesh_dial_ring, base, view, cam, 1.0f, 0, 0, 1.0f);
      m = obs_mat4_mul(base, obs_mat4_rotate_z(-t * (0.9f + 0.3f * (float)d)));
      draw_mesh_window(st, &st->mesh_dial_hand, m, view, cam, 1.0f, 0, 1, 1.0f);
    }
  }

  /* Distant Meshing Clockwork Gears (ideal focal-depth targets for Mode B DoF!) */
  {
    float ang_l = t * 0.85f;
    float ang_s = -t * 0.85f * (16.0f / 12.0f) + 0.22f;

    m = obs_mat4_mul(root_xform,
                     obs_mat4_mul(obs_mat4_translate(-2.45f, 3.40f, 9.20f),
                                  obs_mat4_rotate_z(ang_l)));
    draw_mesh_window(st, &st->mesh_gear_large, m, view, cam, 1.0f, 0, 0, 1.0f);

    m = obs_mat4_mul(root_xform,
                     obs_mat4_mul(obs_mat4_translate(-0.05f, 4.25f, 9.20f),
                                  obs_mat4_rotate_z(ang_s)));
    draw_mesh_window(st, &st->mesh_gear_small, m, view, cam, 1.0f, 0, 1, 1.0f);

    m = obs_mat4_mul(root_xform,
                     obs_mat4_mul(obs_mat4_translate(2.55f, 3.30f, 9.40f),
                                  obs_mat4_rotate_z(-ang_l * 0.9f)));
    draw_mesh_window(st, &st->mesh_gear_large, m, view, cam, 1.0f, 0, 0, 1.0f);

    m = obs_mat4_mul(root_xform,
                     obs_mat4_mul(obs_mat4_translate(0.95f, 2.05f, 10.60f),
                                  obs_mat4_rotate_z(ang_s * 1.15f)));
    draw_mesh_window(st, &st->mesh_gear_small, m, view, cam, 1.0f, 0, 1, 1.0f);
  }
}

static void draw_pendulum_at_time(DemoState* st, ObsMat4 root_xform,
                                  ObsMat4 view, const ObsCamera* cam,
                                  float t_sample) {
  float swing = PENDULUM_AMP * obs_sinf(t_sample * PENDULUM_FREQ);
  float esc_ang = t_sample * 4.2f + 0.35f * obs_sinf(t_sample * PENDULUM_FREQ * 2.0f);
  ObsMat4 pivot = obs_mat4_mul(
      root_xform,
      obs_mat4_translate(0.0f, PENDULUM_PIVOT_Y, PENDULUM_PIVOT_Z));
  ObsMat4 pend_mat = obs_mat4_mul(pivot, obs_mat4_rotate_z(swing));
  ObsMat4 esc_mat  = obs_mat4_mul(
      root_xform,
      obs_mat4_mul(obs_mat4_translate(0.0f, PENDULUM_PIVOT_Y - 0.35f, PENDULUM_PIVOT_Z + 0.55f),
                   obs_mat4_rotate_z(esc_ang)));

  apply_fog_state(st, 1);
  set_standard_combiner(1);
  set_blend_opaque(st);
  grCullMode(GR_CULL_DISABLE);

  /* Gleaming chrome environment-mapped pendulum & escapement wheel */
  bind_texture(st, TEX_CHROME_ENV, 0);
  draw_mesh_window(st, &st->mesh_pendulum_arm, pend_mat, view, cam, 1.0f, 1, 1, 1.0f);
  draw_mesh_window(st, &st->mesh_pendulum_bob, pend_mat, view, cam, 1.0f, 1, 1, 1.0f);
  draw_mesh_window(st, &st->mesh_escape_wheel, esc_mat,  view, cam, 1.0f, 1, 1, 1.0f);
}

static void draw_optical_lenses(DemoState* st, ObsMat4 root_xform,
                                ObsMat4 view, const ObsCamera* cam,
                                float t, int is_reflection) {
  /* Two floating concentric amber optical lenses:
   *   0: Foreground hero astrolabe lens (focal plane for Mode B Rack-Focus)
   *   1: Midground rear optical lens behind the pendulum
   */
  ObsVec3 pos_arr[2];
  float   scale_arr[2];
  int     i;

  pos_arr[0] = obs_vec3(LENS_FRONT_X, LENS_FRONT_Y, LENS_FRONT_Z);
  pos_arr[1] = obs_vec3(LENS_BACK_X,  LENS_BACK_Y,  LENS_BACK_Z);
  scale_arr[0] = 0.74f;
  scale_arr[1] = 0.88f;

  apply_fog_state(st, 1);
  grCullMode(GR_CULL_DISABLE);

  /* 1. Opaque rotating brass & chrome astrolabe rings */
  set_standard_combiner(1);
  set_blend_opaque(st);
  for (i = 0; i < 2; ++i) {
    float yaw_tilt = (i == 0) ? 0.34f : -0.32f;
    ObsMat4 base = obs_mat4_mul(
        root_xform,
        obs_mat4_mul(obs_mat4_translate(pos_arr[i].x, pos_arr[i].y, pos_arr[i].z),
                     obs_mat4_mul(obs_mat4_rotate_y(yaw_tilt),
                                  obs_mat4_scale(scale_arr[i], scale_arr[i], scale_arr[i]))));
    ObsMat4 outer_m = obs_mat4_mul(base, obs_mat4_rotate_z(t * (0.45f - 0.25f * (float)i)));
    ObsMat4 inner_m = obs_mat4_mul(base,
                                   obs_mat4_mul(obs_mat4_rotate_y(0.24f * obs_sinf(t * 1.2f)),
                                                obs_mat4_rotate_z(-t * 0.85f)));
    bind_texture(st, TEX_BRUSHED_BRASS, 0);
    draw_mesh_window(st, &st->mesh_lens_frame, outer_m, view, cam, 1.0f, 0, 0, 1.0f);
    bind_texture(st, TEX_CHROME_ENV, 0);
    draw_mesh_window(st, &st->mesh_lens_inner, inner_m, view, cam, 1.0f, 1, 1, 1.0f);
  }

  /* 2. Translucent Amber Optical Glass Discs with 4-input COMBINE 2x Specular Sheen */
  grDepthMask(FXFALSE);
  bind_texture(st, TEX_AMBER_LENS, 0);
  set_optical_2x_combiner(st, 0xFF3A240Au);
  set_blend_alpha(st);
  for (i = 1; i >= 0; --i) {
    float yaw_tilt = (i == 0) ? 0.34f : -0.32f;
    ObsMat4 base = obs_mat4_mul(
        root_xform,
        obs_mat4_mul(obs_mat4_translate(pos_arr[i].x, pos_arr[i].y, pos_arr[i].z),
                     obs_mat4_mul(obs_mat4_rotate_y(yaw_tilt),
                                  obs_mat4_scale(scale_arr[i], scale_arr[i], scale_arr[i]))));
    draw_mesh_window(st, &st->mesh_lens_glass, base, view, cam,
                     1.0f, 0, 0, is_reflection ? 0.55f : 0.78f);
  }

  /* 3. Additive Optical Caustic Corona Quads (GR_CLIP_COORDS) */
  if (!is_reflection) {
    bind_texture(st, TEX_CAUSTIC_GLOW, 0);
    set_optical_2x_combiner(st, 0xFF281804u);
    set_blend_additive(st);
    for (i = 0; i < 2; ++i) {
      float pulse = 1.0f + 0.08f * obs_sinf(t * 3.0f + (float)i * 1.7f);
      draw_clip_corona_quad(st, pos_arr[i], view, cam,
                            scale_arr[i] * 1.38f * pulse,
                            st->optical_sheen_2x ? 0x60FFB040u : 0x48E09030u);
    }
  }

  set_standard_combiner(1);
  set_blend_opaque(st);
  grDepthMask(FXTRUE);
}

static void draw_mandala_floor(DemoState* st, ObsMat4 view, const ObsCamera* cam,
                               int translucent) {
  apply_fog_state(st, 1);
  set_standard_combiner(1);
  bind_texture(st, TEX_MANDALA_FLOOR, 1);
  grCullMode(GR_CULL_DISABLE);

  if (translucent) {
    set_blend_alpha(st);
    draw_mesh_window(st, &st->mesh_floor, obs_mat4_identity(), view, cam,
                     1.0f, 0, 0, 0.64f);
    set_blend_opaque(st);
  } else {
    set_blend_opaque(st);
    draw_mesh_window(st, &st->mesh_floor, obs_mat4_identity(), view, cam,
                     1.0f, 0, 0, 1.0f);
  }
}

/* =========================================================================
 * Camera Presets & Automated Tour
 * ========================================================================= */
static void eval_camera(const DemoState* st, float t, ObsCamera* out_cam,
                        ObsVec3* out_focal_pt) {
  out_cam->fov_y_rad = 54.0f * OBS_DEG2RAD;
  out_cam->z_near    = 0.25f;
  out_cam->z_far     = 48.0f;
  out_cam->up        = obs_vec3(0.0f, 1.0f, 0.0f);

  if (st->cam_preset == CAM_LENS_RACK) {
    /* Close-up looking past the foreground astrolabe lens toward
     * the swinging pendulum and distant meshing gears!
     */
    float drift = 0.25f * obs_sinf(t * 0.45f);
    out_cam->pos    = obs_vec3(-2.35f + drift, 2.25f, -2.25f);
    out_cam->target = obs_vec3(-0.35f, 2.25f, 3.40f);
    *out_focal_pt   = obs_vec3(LENS_FRONT_X, LENS_FRONT_Y, LENS_FRONT_Z);
  } else if (st->cam_preset == CAM_FLOOR_MANDALA) {
    /* Low dramatic angle emphasizing the soft-reflected obsidian mandala floor */
    float yaw = 0.28f * obs_sinf(t * 0.35f);
    out_cam->pos    = obs_vec3(3.4f * obs_sinf(yaw), 1.35f, -3.10f);
    out_cam->target = obs_vec3(0.0f, 1.65f, 3.20f);
    *out_focal_pt   = obs_vec3(0.0f, 1.85f, PENDULUM_PIVOT_Z);
  } else {
    /* Default: Grand Pendulum Sweep framing floor, flanking optical lenses, pendulum & gears */
    float sweep = 0.24f * obs_sinf(t * 0.38f);
    out_cam->pos    = obs_vec3(1.65f * obs_sinf(sweep),
                               2.45f + 0.16f * obs_cosf(t * 0.5f),
                               -3.75f);
    out_cam->target = obs_vec3(0.0f, 2.20f, 2.60f);
    *out_focal_pt   = obs_vec3(LENS_FRONT_X, LENS_FRONT_Y, LENS_FRONT_Z);
  }
}

/* =========================================================================
 * Complete Frame Render (4 T-Buffer Modes)
 * ========================================================================= */
static void clear_depth_only_all_samples(DemoState* st) {
  set_tbuffer_mask(st, 0x0Fu);
  grColorMask(FXFALSE, FXFALSE);
  grDepthMask(FXTRUE);
  grBufferClear(0u, 0u, st->wdepth_far);
  grColorMask(FXTRUE, FXTRUE);
}

static void render_frame(DemoState* st) {
  ObsCamera cam;
  ObsVec3 focal_pt;
  ObsMat4 view;
  float t = st->sim_time;
  int s;

  /* 4-sample micro-jitter pattern for Soft Reflections & Depth-of-Field aperture */
  static const float kJitter4[4][2] = {
    {-0.707f, -0.707f},
    { 0.707f, -0.354f},
    {-0.354f,  0.707f},
    { 0.707f,  0.707f}
  };

  eval_camera(st, t, &cam, &focal_pt);
  view = obs_camera_view_mat(&cam);

  grClipWindow(0, 0, (FxU32)st->width, (FxU32)st->height);
  set_tbuffer_mask(st, 0x0Fu);

  if (st->tbuf_mode == TB_MODE_BYPASS_1X) {
    grDisable(GR_AA_MULTI_SAMPLE);
    grBufferClear(CLEAR_COLOR_ARGB, 0u, st->wdepth_far);

    if (st->soft_reflections) {
      ObsMat4 refl = obs_mat4_scale(1.0f, -1.0f, 1.0f);
      draw_static_hall(st, refl, view, &cam, t, 1);
      draw_pendulum_at_time(st, refl, view, &cam, t);
      draw_optical_lenses(st, refl, view, &cam, t, 1);
      clear_depth_only_all_samples(st);
      draw_mandala_floor(st, view, &cam, 1);
    } else {
      draw_mandala_floor(st, view, &cam, 0);
    }
    draw_static_hall(st, obs_mat4_identity(), view, &cam, t, 0);
    draw_pendulum_at_time(st, obs_mat4_identity(), view, &cam, t);
    draw_optical_lenses(st, obs_mat4_identity(), view, &cam, t, 0);
    draw_clip_optical_reticle(st);
  } else if (st->tbuf_mode == TB_MODE_DOF) {
    /* Mode B: 4-Sample Aperture Depth-of-Field Rack Focus */
    ObsVec3 fwd   = obs_vec3_normalize(obs_vec3_sub(cam.target, cam.pos));
    ObsVec3 right = obs_vec3_normalize(obs_vec3_cross(cam.up, fwd));
    ObsVec3 up_v  = obs_vec3_cross(fwd, right);
    float aperture = 0.16f;

    if (st->vsa.aa_samples >= 4) {
      grEnable(GR_AA_MULTI_SAMPLE);
    }
    grBufferClear(CLEAR_COLOR_ARGB, 0u, st->wdepth_far);

    for (s = 0; s < 4; ++s) {
      ObsCamera sub_cam = cam;
      ObsMat4   sub_view;
      ObsVec3   off = obs_vec3_add(
          obs_vec3_scale(right, kJitter4[s][0] * aperture),
          obs_vec3_scale(up_v,  kJitter4[s][1] * aperture));
      /* Shift camera eye on aperture disk while aiming directly at focal_pt */
      sub_cam.pos    = obs_vec3_add(cam.pos, off);
      sub_cam.target = focal_pt;
      sub_view       = obs_camera_view_mat(&sub_cam);

      set_tbuffer_mask(st, (FxU32)(1u << s));
      draw_mandala_floor(st, sub_view, &sub_cam, 0);
      draw_static_hall(st, obs_mat4_identity(), sub_view, &sub_cam, t, 0);
      draw_pendulum_at_time(st, obs_mat4_identity(), sub_view, &sub_cam, t);
      draw_optical_lenses(st, obs_mat4_identity(), sub_view, &sub_cam, t, 0);
    }

    set_tbuffer_mask(st, 0x0Fu);
    draw_clip_optical_reticle(st);
  } else if (st->tbuf_mode == TB_MODE_SPLIT_FSAA) {
    /* Mode C: 4x FSAA Vertical Split Wipe via grClipWindow */
    FxU32 split_x = (FxU32)((0.50f + 0.24f * obs_sinf(t * 0.9f)) * (float)st->width);
    if (split_x < 40u) split_x = 40u;
    if (split_x > (FxU32)st->width - 40u) split_x = (FxU32)st->width - 40u;

    grBufferClear(CLEAR_COLOR_ARGB, 0u, st->wdepth_far);

    /* Left side: 1x non-AA single-pass */
    grClipWindow(0u, 0u, split_x, (FxU32)st->height);
    grDisable(GR_AA_MULTI_SAMPLE);
    set_tbuffer_mask(st, 0x0Fu);
    draw_mandala_floor(st, view, &cam, 0);
    draw_static_hall(st, obs_mat4_identity(), view, &cam, t, 0);
    draw_pendulum_at_time(st, obs_mat4_identity(), view, &cam, t);
    draw_optical_lenses(st, obs_mat4_identity(), view, &cam, t, 0);

    /* Right side: 4x FSAA + 4-sample temporal T-Buffer motion blur */
    grClipWindow(split_x, 0u, (FxU32)st->width, (FxU32)st->height);
    if (st->vsa.aa_samples >= 4) {
      grEnable(GR_AA_MULTI_SAMPLE);
    }
    set_tbuffer_mask(st, 0x0Fu);
    draw_mandala_floor(st, view, &cam, 0);
    draw_static_hall(st, obs_mat4_identity(), view, &cam, t, 0);
    for (s = 0; s < 4; ++s) {
      float t_sub = t - (float)s * PENDULUM_SUB_DT;
      set_tbuffer_mask(st, (FxU32)(1u << s));
      draw_pendulum_at_time(st, obs_mat4_identity(), view, &cam, t_sub);
    }
    set_tbuffer_mask(st, 0x0Fu);
    draw_optical_lenses(st, obs_mat4_identity(), view, &cam, t, 0);

    /* Crisp amber vertical split-wipe divider bar */
    grClipWindow(0u, 0u, (FxU32)st->width, (FxU32)st->height);
    draw_clip_optical_reticle(st);
    {
      ObsG3Vert bar[4];
      void* bptrs[4];
      float x0 = (float)split_x - 1.5f;
      float x1 = (float)split_x + 1.5f;
      float h  = (float)st->height;
      int k;
      setup_vertex_layout(st, 0);
      grDepthMask(FXFALSE);
      grDepthBufferFunction(GR_CMP_ALWAYS);
      apply_fog_state(st, 0);
      set_standard_combiner(0);
      set_blend_opaque(st);
      bar[0].x = x0; bar[0].y = 0.0f;
      bar[1].x = x1; bar[1].y = 0.0f;
      bar[2].x = x1; bar[2].y = h;
      bar[3].x = x0; bar[3].y = h;
      for (k = 0; k < 4; ++k) {
        bar[k].z = 0.0f;
        bar[k].w_or_oow = 1.0f;
        bar[k].pargb = 0xFFFFC040u;
        bar[k].s0 = 0.0f;
        bar[k].t0 = 0.0f;
        bar[k].fog = 1.0f;
        bptrs[k] = &bar[k];
      }
      grDrawVertexArray(GR_TRIANGLE_FAN, 4, bptrs);
      grDepthBufferFunction(GR_CMP_LESS);
      grDepthMask(FXTRUE);
    }
  } else {
    /* Mode A (Default): 4-Sample Temporal Motion Blur + 4-Pass Soft Reflections */
    if (st->vsa.aa_samples >= 4) {
      grEnable(GR_AA_MULTI_SAMPLE);
    }
    grBufferClear(CLEAR_COLOR_ARGB, 0u, st->wdepth_far);

    /* 1. Soft Mirrored Floor Reflections across 4 jittered T-Buffer samples */
    if (st->soft_reflections) {
      for (s = 0; s < 4; ++s) {
        float jx = kJitter4[s][0] * 0.075f;
        float jz = kJitter4[s][1] * 0.075f;
        float t_sub = t - (float)s * (PENDULUM_SUB_DT * 0.75f);
        ObsMat4 refl = obs_mat4_mul(obs_mat4_translate(jx, 0.0f, jz),
                                    obs_mat4_scale(1.0f, -1.0f, 1.0f));
        set_tbuffer_mask(st, (FxU32)(1u << s));
        draw_static_hall(st, refl, view, &cam, t, 1);
        draw_pendulum_at_time(st, refl, view, &cam, t_sub);
        draw_optical_lenses(st, refl, view, &cam, t, 1);
      }
      /* Clear depth across all 4 samples, then blend translucent obsidian floor */
      clear_depth_only_all_samples(st);
      set_tbuffer_mask(st, 0x0Fu);
      draw_mandala_floor(st, view, &cam, 1);
    } else {
      set_tbuffer_mask(st, 0x0Fu);
      draw_mandala_floor(st, view, &cam, 0);
    }

    /* 2. Static Hall Architecture, Vault Dome, Gears & Dials (all 4 samples) */
    set_tbuffer_mask(st, 0x0Fu);
    draw_static_hall(st, obs_mat4_identity(), view, &cam, t, 0);

    /* 3. High-Speed Chrome Pendulum & Escapement Wheel (4 temporal sub-frames) */
    for (s = 0; s < 4; ++s) {
      float t_sub = t - (float)s * PENDULUM_SUB_DT;
      set_tbuffer_mask(st, (FxU32)(1u << s));
      draw_pendulum_at_time(st, obs_mat4_identity(), view, &cam, t_sub);
    }

    /* 4. Foreground Concentric Amber Optical Lenses + 2x Sheen + Reticle */
    set_tbuffer_mask(st, 0x0Fu);
    draw_optical_lenses(st, obs_mat4_identity(), view, &cam, t, 0);
    draw_clip_optical_reticle(st);
  }
}

/* =========================================================================
 * Crisp RGB565 LFB HUD (obs_hud.h)
 * ========================================================================= */
static const char* tbuf_mode_name(int mode) {
  switch (mode) {
    case TB_MODE_MOTION_REFL: return "MOTION BLUR + SOFT REFL";
    case TB_MODE_DOF:         return "DOF RACK FOCUS (4X)";
    case TB_MODE_SPLIT_FSAA:  return "1X / 4X FSAA SPLIT WIPE";
    default:                  return "BYPASS 1X";
  }
}

static const char* cam_preset_name(int preset) {
  switch (preset) {
    case CAM_LENS_RACK:     return "OPTICAL LENS RACK";
    case CAM_FLOOR_MANDALA: return "FLOOR MANDALA";
    default:                return "PENDULUM SWEEP";
  }
}

static void draw_hud(DemoState* st) {
  GrLfbInfo_t lfb;
  ObsLfbSurface surf;
  char line[128];
  int panel_w = (st->width >= 800) ? 380 : 352;
  int i;

  if (!st->show_hud) return;

  set_tbuffer_mask(st, 0x0Fu);
  grClipWindow(0u, 0u, (FxU32)st->width, (FxU32)st->height);

  memset(&lfb, 0, sizeof(lfb));
  lfb.size = (int)sizeof(lfb);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE, &lfb)) {
    return;
  }

  surf.lfb_ptr      = lfb.lfbPtr;
  surf.stride_bytes = lfb.strideInBytes;
  surf.width        = st->width;
  surf.height       = st->height;

  /* Top-left title & VSA-100 T-Buffer status banner */
  obs_lfb_rect(&surf, 8, 8, panel_w, 60, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(&surf, 8, 8, panel_w, 60, OBS_COL565_AMBER, 0);
  obs_lfb_text(&surf, 14, 14, "CH.III: T-BUFFER ESCAPEMENT & OPTICAL LENS",
               OBS_COL565_GOLD, 1);

  snprintf(line, sizeof(line), "T-BUF[1]: %s", tbuf_mode_name(st->tbuf_mode));
  obs_lfb_text(&surf, 14, 26, line, OBS_COL565_CHROME, 1);

  snprintf(line, sizeof(line), "CAM[6]: %-17s  FPS:%5.1f  AA:%dX",
           cam_preset_name(st->cam_preset),
           st->cli.auto_tour ? 60.0 : st->fps_smooth,
           st->vsa.aa_samples);
  obs_lfb_text(&surf, 14, 38, line, OBS_COL565_CYAN, 1);

  snprintf(line, sizeof(line),
           "REFL[2]:%s  MIRR[3]:%s  2X[4]:%s  FOG[5]:%s",
           st->soft_reflections ? "ON " : "OFF",
           st->tex_mirror       ? "MIR" : "WRP",
           st->optical_sheen_2x ? "2X " : "1X ",
           st->fogcoord_enabled ? "ON " : "OFF");
  obs_lfb_text(&surf, 14, 51, line, OBS_COL565_AMBER, 1);

  /* Top-right pendulum phase oscilloscope */
  for (i = 0; i < 48; ++i) {
    float ph = (st->sim_time - (float)(47 - i) * 0.025f) * PENDULUM_FREQ;
    st->osc_wave[i] = obs_sinf(ph);
  }
  obs_lfb_oscilloscope(&surf, st->width - 116, 8, 108, 42,
                       st->osc_wave, 48, OBS_COL565_AMBER, OBS_COL565_GOLD);

  /* Mode C split labels */
  if (st->tbuf_mode == TB_MODE_SPLIT_FSAA) {
    obs_lfb_text(&surf, 16, st->height - 32, "1X ALIASED", OBS_COL565_CHROME, 1);
    obs_lfb_text(&surf, st->width - 122, st->height - 32, "4X FSAA + T-BUF",
                 OBS_COL565_GOLD, 1);
  }

  /* Bottom compact control bar */
  obs_lfb_rect(&surf, 8, st->height - 20, st->width - 16, 14, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(&surf, 8, st->height - 20, st->width - 16, 14, OBS_COL565_DIM, 0);
  obs_lfb_text(&surf, 14, st->height - 16,
               "[1-6/F1-F6] TOGGLES  [SPACE] PAUSE  [H] HUD  [ESC/Q] QUIT",
               OBS_COL565_CHROME, 1);

  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
}

/* =========================================================================
 * Interactive Input (1-6 / F1-F6 / Space / H / Esc / Q)
 * ========================================================================= */
static int handle_input(DemoState* st) {
  int ch = obs_poll_key();
  if (ch <= 0) return 1;

  if (ch == 27) { /* ESC or ANSI escape sequence (F1..F6) */
    int c1 = obs_poll_key();
    if (c1 <= 0) {
      return 0; /* Bare ESC = quit */
    }
    if (c1 == 'O') {
      int c2 = obs_poll_key();
      if (c2 == 'P') ch = '1';
      else if (c2 == 'Q') ch = '2';
      else if (c2 == 'R') ch = '3';
      else if (c2 == 'S') ch = '4';
    } else if (c1 == '[') {
      int c2 = obs_poll_key();
      int c3 = obs_poll_key();
      (void)obs_poll_key(); /* consume trailing '~' */
      if (c2 == '1' && c3 == '1') ch = '1';
      else if (c2 == '1' && c3 == '2') ch = '2';
      else if (c2 == '1' && c3 == '3') ch = '3';
      else if (c2 == '1' && c3 == '4') ch = '4';
      else if (c2 == '1' && c3 == '5') ch = '5';
      else if (c2 == '1' && c3 == '7') ch = '6';
    }
  }

  switch (ch) {
    case 'q':
    case 'Q':
      return 0;
    case ' ':
      st->paused = !st->paused;
      break;
    case 'h':
    case 'H':
      st->show_hud = !st->show_hud;
      break;
    case '1':
      st->tbuf_mode = (st->tbuf_mode + 1) % TB_MODE_COUNT;
      break;
    case '2':
      st->soft_reflections = !st->soft_reflections;
      break;
    case '3':
      st->tex_mirror = !st->tex_mirror;
      break;
    case '4':
      st->optical_sheen_2x = !st->optical_sheen_2x;
      break;
    case '5':
      st->fogcoord_enabled = !st->fogcoord_enabled;
      break;
    case '6':
      st->cam_preset = (st->cam_preset + 1) % CAM_PRESET_COUNT;
      break;
    default:
      break;
  }
  return 1;
}

static GrScreenResolution_t res_to_glide_enum(int w) {
  if (w >= 1280) return GR_RESOLUTION_1280x1024;
  if (w >= 1024) return GR_RESOLUTION_1024x768;
  if (w >= 800)  return GR_RESOLUTION_800x600;
  return GR_RESOLUTION_640x480;
}

/* =========================================================================
 * Main Entry Point
 * ========================================================================= */
int main(int argc, char** argv) {
  DemoState st;
  GrFog_t fog_tbl[64];
  double start_sec, prev_sec;
  int i;

  memset(&st, 0, sizeof(st));
  if (!obs_cli_parse(argc, argv, &st.cli)) {
    obs_cli_print_usage(argv[0],
                        "Chapter III: The T-Buffer Escapement & Optical Lens (Glide 3.x / VSA-100)");
    return 1;
  }
  if (st.cli.show_help) {
    obs_cli_print_usage(argv[0],
                        "Chapter III: The T-Buffer Escapement & Optical Lens (Glide 3.x / VSA-100)");
    return 0;
  }

  st.width            = st.cli.res_width;
  st.height           = st.cli.res_height;
  st.coord_mode       = -1;
  st.tbuf_mode        = TB_MODE_MOTION_REFL;
  st.soft_reflections = 1;
  st.tex_mirror       = 1;
  st.optical_sheen_2x = 1;
  st.fogcoord_enabled = 1;
  st.cam_preset       = CAM_PENDULUM_SWEEP;
  st.show_hud         = 1;
  st.fps_smooth       = 60.0;

  /* Allocate reusable vertex batch */
  st.batch_cap   = (uint32_t)(MAX_CLIP_BATCH * 3);
  st.batch_verts = (ObsG3Vert*)malloc((size_t)st.batch_cap * sizeof(ObsG3Vert));
  st.batch_ptrs  = (void**)malloc((size_t)st.batch_cap * sizeof(void*));
  if (!st.batch_verts || !st.batch_ptrs) {
    fprintf(stderr, "obs_03_tbuffer: failed to allocate vertex batch\n");
    free(st.batch_verts);
    free(st.batch_ptrs);
    return 1;
  }

  /* Initialize Glide 3.x + VSA-100 context */
  obs_request_vsa100_default();
  grGlideInit();
  grSstSelect(0);
  resolve_vsa_procs(&st.vsa);

  {
    GrScreenResolution_t res_enum = res_to_glide_enum(st.width);
    if (st.vsa.has_pixext && st.vsa.win_open_ext) {
      st.ctx = st.vsa.win_open_ext(0, res_enum, GR_REFRESH_60Hz,
                                   GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT,
                                   GR_PIXFMT_AA_4_ARGB_8888, 2, 1);
      if (st.ctx != 0) {
        st.vsa.aa_samples = 4;
      }
    }
    if (st.ctx == 0) {
      st.ctx = grSstWinOpen(0, res_enum, GR_REFRESH_60Hz,
                            GR_COLORFORMAT_ARGB, GR_ORIGIN_UPPER_LEFT, 2, 1);
      st.vsa.aa_samples = 1;
    }
  }

  if (st.ctx == 0) {
    fprintf(stderr, "obs_03_tbuffer: grSstWinOpen(Ext) failed\n");
    grGlideShutdown();
    free(st.batch_verts);
    free(st.batch_ptrs);
    return 1;
  }

  /* Base Glide 3.x pipeline setup */
  {
    FxI32 w_min_max[2] = {0, (FxI32)WDEPTH_FAR_DEFAULT};
    if (grGet(GR_WDEPTH_MIN_MAX, 8, w_min_max) >= 8 && w_min_max[1] > 0) {
      st.wdepth_far = (FxU32)w_min_max[1];
    } else {
      st.wdepth_far = WDEPTH_FAR_DEFAULT;
    }
  }
  grRenderBuffer(GR_BUFFER_BACKBUFFER);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grDitherMode(GR_DITHER_4x4);
  grColorMask(FXTRUE, FXTRUE);

  /* Atmospheric obsidian fog table for GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT */
  for (i = 0; i < 64; ++i) {
    float f_norm = (float)i / 63.0f;
    float curve = obs_powf(f_norm, 1.35f);
    fog_tbl[i] = (GrFog_t)obs_clamp_u8((int)(curve * 235.0f + 0.5f));
  }
  grFogColorValue(FOG_COLOR_ARGB);
  grFogTable(fog_tbl);

  if (!init_textures(&st)) {
    fprintf(stderr, "obs_03_tbuffer: texture initialization failed\n");
    grSstWinClose(st.ctx);
    grGlideShutdown();
    free(st.batch_verts);
    free(st.batch_ptrs);
    return 1;
  }

  init_scene_meshes(&st);

  if (!st.cli.headless) {
    obs_input_begin();
  }

  start_sec = obs_time_sec();
  prev_sec  = start_sec;

  for (;;) {
    double now = obs_time_sec();
    double dt  = now - prev_sec;
    double elapsed = now - start_sec;
    prev_sec = now;

    if (dt > 0.0005 && dt < 0.5) {
      st.fps_smooth = 0.90 * st.fps_smooth + 0.10 * (1.0 / dt);
    }

    if (!st.cli.headless) {
      if (!handle_input(&st)) break;
    }

    if (st.cli.auto_tour) {
      /* Deterministic 60 Hz step for cross-backend headless validation */
      st.sim_time = (float)st.frame_idx * (1.0f / 60.0f);
      /* Exercise Mode A (Motion Blur + Soft Refl) during default capture,
       * and cycle modes / presets across longer automated tours. */
      if (st.frame_idx >= 120) {
        int seg = ((st.frame_idx - 120) / 120) % 3;
        st.tbuf_mode  = (seg == 0) ? TB_MODE_DOF
                                   : ((seg == 1) ? TB_MODE_SPLIT_FSAA : TB_MODE_MOTION_REFL);
        st.cam_preset = (seg == 0) ? CAM_LENS_RACK
                                   : ((seg == 1) ? CAM_FLOOR_MANDALA : CAM_PENDULUM_SWEEP);
      }
    } else if (!st.paused) {
      float step = (dt > 0.0 && dt < 0.1) ? (float)dt : (1.0f / 60.0f);
      st.sim_time += step;
    }

    render_frame(&st);
    draw_hud(&st);
    grBufferSwap(st.cli.headless ? 0u : 1u);

    st.frame_idx++;
    if (obs_should_stop(&st.cli, st.frame_idx, elapsed)) {
      break;
    }
  }

  if (!st.cli.headless) {
    obs_input_end();
  }

  for (i = 0; i < TEX_COUNT; ++i) {
    free(st.textures[i].data);
  }
  free_scene_meshes(&st);
  free(st.batch_verts);
  free(st.batch_ptrs);

  grSstWinClose(st.ctx);
  grGlideShutdown();
  return 0;
}
