/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Chapter I: The Molten Amber Crucible (obs_01_crucible)
 * The Amber & Chrome Observatory - Glide 2.x Showcase Demo
 *
 * Pure C99, portable across Linux (libglide2x.so), Win32 (glide2x.dll),
 * and DOS/32 CauseWay (GLIDE2X.OVL).
 *
 * Exercises Glide 2.x features organically:
 *  - 64-entry W-buffer exponential table fog (guFogGenerateExp / grFogTable)
 *  - GR_FOG_ADD2 (additive corona & embers) & GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR
 *    (alcove soot attenuation & 1-TMU 2-pass lightmap fallback)
 *  - GR_TEXFMT_P_8 animated palette cycling (zero texel re-upload)
 *  - GR_TEXFMT_YIQ_422 compressed 8bpp stone masonry (GR_TEXTABLE_NCC0)
 *  - Dual-TMU (TMU0 albedo + TMU1 warm radial amber lightmap) with automatic
 *    nTexelfx detection and 1-TMU Voodoo1 2-pass degradation (plus T toggle)
 *  - grChromakeyMode / grChromakeyValue (0xFFFF00FF) perforated brass grates
 *  - grDepthBiasLevel (-28) coplanar etched brass floor runes (zero Z-fighting)
 *  - 9-level mipmap chains with live filter/trilinear & LOD-band debug cycle (F)
 *  - GR_LFB_READ_ONLY 3x3 pixel occlusion probe dimming the golden corona
 *    whenever spinning chrome turbine blades pass in front of the core
 *  - GR_LFB_WRITE_ONLY brass-bezel HUD, waveform oscilloscope & minimap
 *  - grGammaCorrectionValue smooth fade-in and interactive pulse (G)
 */

#define GLIDE_VERSION 2
#define GLIDE_TOOL_LOADER_IMPLEMENTATION

#include "glide2_dos_ovl.h"
#include "obs_cli.h"
#include "obs_math.h"
#include "obs_geom.h"
#include "obs_texgen.h"
#include "obs_hud.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Constants & Tunable Scene Parameters
 * ------------------------------------------------------------------------- */
#define CORE_CENTER_Y        3.40f
#define CHAMBER_RADIUS      13.60f
#define PILLAR_RING_RADIUS   9.40f
#define PILLAR_HEIGHT        7.60f
#define PIT_RADIUS           4.20f
#define CHANNEL_HALF_W       1.10f
#define NUM_PILLARS          8
#define NUM_BLADES           6
#define NUM_EMBERS          36
#define OSC_SAMPLES         48

#define CHROMA_MAGENTA      0xFFFF00FFu
#define FOG_COLOR_AMBER     0x00122648u /* ABGR: warm molten-amber forge haze (R=72, G=38, B=18) */
#define FOG_COLOR_ARGB      0x00482612u /* ARGB: R=72, G=38, B=18 */

typedef enum FilterMode {
  FILT_POINT = 0,
  FILT_BILINEAR = 1,
  FILT_MIP_NEAREST = 2,
  FILT_TRILINEAR = 3,
  FILT_LOD_DEBUG = 4,
  FILT_COUNT = 5
} FilterMode;

static const char* const kFilterNames[FILT_COUNT] = {
  "POINT", "BILINEAR", "MIP-NEAR", "TRILINEAR", "LOD-BAND"
};

typedef enum CamMode {
  CAM_ORBIT = 0,
  CAM_CLOSEUP = 1,
  CAM_LOW_ANGLE = 2,
  CAM_COUNT = 3
} CamMode;

static const char* const kCamNames[CAM_COUNT] = {
  "ORBIT", "CLOSE-UP", "LOW-ANGLE"
};

/* -------------------------------------------------------------------------
 * Texture & VRAM Slot Bookkeeping
 * ------------------------------------------------------------------------- */
typedef struct TexSlot {
  FxU32     addr;
  GrTexInfo info;
  void*     cpu_data;
} TexSlot;

typedef struct CrucibleTextures {
  TexSlot     masonry_yiq;   /* TMU0: 256x256 YIQ_422 9-mip */
  TexSlot     molten_p8;     /* TMU0: 256x256 P_8 9-mip */
  TexSlot     chrome_env;    /* TMU0: 128x128 RGB_565 8-mip */
  TexSlot     iron_metal;    /* TMU0: 128x128 RGB_565 8-mip */
  TexSlot     brass_grate;   /* TMU0: 128x128 RGB_565 1-mip (chromakey) */
  TexSlot     runes_decal;   /* TMU0: 256x256 ARGB_4444 9-mip */
  TexSlot     amber_glow0;   /* TMU0: 128x128 RGB_565 8-mip */
  TexSlot     lod_debug;     /* TMU0: 256x256 RGB_565 9-mip false-color */
  TexSlot     amber_glow1;   /* TMU1: 128x128 RGB_565 8-mip (dual-TMU lightmap) */
  ObsNccTable ncc0_table;
  FxU32       tmu0_bytes;
  FxU32       tmu1_bytes;
  int         has_tmu1;
} CrucibleTextures;

typedef struct CrucibleMeshes {
  ObsMesh floor_stone;
  ObsMesh walls_vault;
  ObsMesh pillars;
  ObsMesh arches;
  ObsMesh soot_alcoves;
  ObsMesh magma;
  ObsMesh grates;
  ObsMesh runes;
  ObsMesh collars;
  ObsMesh gimbal_a;
  ObsMesh gimbal_b;
  ObsMesh turbine_blades;
  ObsMesh core_outer;
  ObsMesh core_inner;
} CrucibleMeshes;

typedef struct CrucibleState {
  ObsCliConfig     cli;
  CrucibleTextures tex;
  CrucibleMeshes   mesh;

  int      screen_w;
  int      screen_h;
  int      hw_num_tmu;
  int      use_dual_tmu;
  int      fog_enabled;
  int      hud_enabled;
  int      paused;
  int      filter_mode;
  int      cam_mode;
  int      frame_count;
  int      tris_this_frame;

  float    sim_time;
  float    gamma_pulse_timer;
  float    current_gamma;
  float    core_visibility;
  float    fps_smooth;

  float    osc_ring[OSC_SAMPLES];
  int      osc_head;
  float    pillar_poi_xz[NUM_PILLARS * 2 + 2];

  GrFog_t  fog_table[GR_FOG_TABLE_SIZE];
  uint32_t molten_pal[256];
} CrucibleState;

/* -------------------------------------------------------------------------
 * Resolution Mapping
 * ------------------------------------------------------------------------- */
static GrScreenResolution_t map_resolution(int w) {
  if (w == 800)  return GR_RESOLUTION_800x600;
  if (w == 1024) return GR_RESOLUTION_1024x768;
  if (w == 1280) return GR_RESOLUTION_1280x1024;
  return GR_RESOLUTION_640x480;
}

/* -------------------------------------------------------------------------
 * Texture Generation & TMU Upload Helpers
 * ------------------------------------------------------------------------- */
static FxU32 align_tex_addr(FxU32 addr) {
  return (addr + 7u) & ~7u;
}

static int upload_slot(GrChipID_t tmu, FxU32* cursor, TexSlot* slot,
                       GrLOD_t large_lod, GrLOD_t small_lod,
                       GrTextureFormat_t fmt, void* data) {
  FxU32 req;
  slot->info.smallLod    = small_lod;
  slot->info.largeLod    = large_lod;
  slot->info.aspectRatio = GR_ASPECT_1x1;
  slot->info.format      = fmt;
  slot->info.data        = data;
  slot->cpu_data         = data;

  *cursor = align_tex_addr(*cursor);
  req = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  if (*cursor + req > grTexMaxAddress(tmu)) {
    return 0;
  }
  slot->addr = *cursor;
  grTexDownloadMipMap(tmu, slot->addr, GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  *cursor += req;
  return 1;
}

static void build_p8_mipchain(const uint8_t* base_idx, int size, uint8_t* dst) {
  int cw = size, ch = size;
  int offset = size * size;
  const uint8_t* prev = dst;
  memcpy(dst, base_idx, (size_t)(size * size));

  while (cw > 1 || ch > 1) {
    int nw = (cw > 1) ? (cw >> 1) : 1;
    int nh = (ch > 1) ? (ch >> 1) : 1;
    uint8_t* out = dst + offset;
    int x, y;
    for (y = 0; y < nh; ++y) {
      int sy0 = y * 2;
      int sy1 = (sy0 + 1 < ch) ? (sy0 + 1) : sy0;
      for (x = 0; x < nw; ++x) {
        int sx0 = x * 2;
        int sx1 = (sx0 + 1 < cw) ? (sx0 + 1) : sx0;
        uint32_t s = (uint32_t)prev[sy0 * cw + sx0] +
                     (uint32_t)prev[sy0 * cw + sx1] +
                     (uint32_t)prev[sy1 * cw + sx0] +
                     (uint32_t)prev[sy1 * cw + sx1];
        out[y * nw + x] = (uint8_t)((s + 2u) >> 2);
      }
    }
    prev = out;
    offset += nw * nh;
    cw = nw;
    ch = nh;
  }
}

static void build_lod_debug_rgb565(uint16_t* dst) {
  /* Distinct false-color per mip level (256..1) with subtle grid lines */
  static const uint32_t kMipCols[9][3] = {
    {255,  70,  40}, /* LOD 0: 256 - bright crimson-orange */
    {255, 175,  30}, /* LOD 1: 128 - molten amber */
    {235, 240,  50}, /* LOD 2:  64 - bright yellow */
    { 70, 235,  90}, /* LOD 3:  32 - emerald green */
    { 40, 215, 240}, /* LOD 4:  16 - cyan */
    { 70, 110, 255}, /* LOD 5:   8 - cobalt blue */
    {185,  70, 255}, /* LOD 6:   4 - violet */
    {255,  80, 200}, /* LOD 7:   2 - magenta */
    {240, 240, 240}  /* LOD 8:   1 - white */
  };
  int lvl;
  int sz = 256;
  int offset = 0;
  for (lvl = 0; lvl < 9; ++lvl) {
    int x, y;
    for (y = 0; y < sz; ++y) {
      for (x = 0; x < sz; ++x) {
        int border = (sz >= 8) && (x == 0 || y == 0 || x == sz - 1 || y == sz - 1);
        uint32_t r = border ? (kMipCols[lvl][0] >> 1) : kMipCols[lvl][0];
        uint32_t g = border ? (kMipCols[lvl][1] >> 1) : kMipCols[lvl][1];
        uint32_t b = border ? (kMipCols[lvl][2] >> 1) : kMipCols[lvl][2];
        dst[offset + y * sz + x] = obs_pack_rgb565_u8(r, g, b);
      }
    }
    offset += sz * sz;
    sz = (sz > 1) ? (sz >> 1) : 1;
  }
}

static void build_steel_chrome_envmap(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w * 2.0f - 1.0f;
      float r2 = fu * fu + fv * fv;
      float nz = (r2 < 1.0f) ? obs_sqrtf(1.0f - r2) : 0.0f;
      ObsVec3 n = obs_vec3_normalize(obs_vec3(fu, -fv, nz));
      /* High-contrast liquid-chrome spherical map: deep gunmetal shadow band,
       * sharp silver horizon reflection, and warm molten-amber forge highlights */
      float d_amber = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3(-0.55f, -0.35f, 0.75f))));
      float d_key   = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3( 0.45f,  0.60f, 0.66f))));
      float spec_a  = obs_powf(d_amber, 6.0f);
      float spec_k  = obs_powf(d_key, 14.0f);
      float horizon = obs_smoothstepf(-0.12f, 0.14f, n.y);
      float band    = 0.52f * obs_powf(obs_maxf(0.0f, 1.0f - obs_fabsf(n.y - 0.05f) * 5.0f), 2.5f);

      float r = 0.14f + 0.34f * horizon + band + 0.65f * spec_a + 0.48f * spec_k;
      float g = 0.16f + 0.37f * horizon + band + 0.34f * spec_a + 0.50f * spec_k;
      float b = 0.22f + 0.44f * horizon + band + 0.08f * spec_a + 0.55f * spec_k;
      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(r, 0.0f, 1.0f),
                                  obs_clampf(g, 0.0f, 1.0f),
                                  obs_clampf(b, 0.0f, 1.0f));
    }
  }
}

static int init_textures(CrucibleState* st) {
  FxU32 tmu0_cur = grTexMinAddress(GR_TMU0);
  FxU32 tmu0_start = tmu0_cur;
  uint32_t* tmp_base = NULL;
  uint32_t* tmp_chain = NULL;
  int ok = 1;

  memset(&st->tex, 0, sizeof(st->tex));
  st->tex.has_tmu1 = (st->hw_num_tmu >= 2) ? 1 : 0;

  tmp_base  = (uint32_t*)malloc(256u * 256u * sizeof(uint32_t));
  tmp_chain = (uint32_t*)malloc((size_t)obs_mipchain_texel_count(256, 256, 9) * sizeof(uint32_t));
  if (!tmp_base || !tmp_chain) {
    free(tmp_base);
    free(tmp_chain);
    return 0;
  }

  /* 1. Soot-darkened carved stone masonry -> YIQ_422 256x256 (9 mips) + NCC0 */
  {
    int total = obs_mipchain_texel_count(256, 256, 9);
    uint8_t* yiq_buf = (uint8_t*)malloc((size_t)total);
    if (!yiq_buf) { ok = 0; goto cleanup; }
    obs_tex_masonry(tmp_base, 256, 256);
    obs_build_mipchain_rgba(tmp_base, 256, 256, tmp_chain, 9);
    obs_encode_yiq422_ncc(tmp_chain, total, 1, yiq_buf, &st->tex.ncc0_table);
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_NCC0, &st->tex.ncc0_table);
    if (G2_HAS_OPTIONAL_FUNC(grTexNCCTable)) {
      grTexNCCTable(GR_TMU0, GR_NCCTABLE_NCC0);
    }
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.masonry_yiq,
                     GR_LOD_256, GR_LOD_1, GR_TEXFMT_YIQ_422, yiq_buf)) {
      free(yiq_buf);
      ok = 0;
      goto cleanup;
    }
  }

  /* 2. Molten amber scalar field -> P_8 256x256 (9 mips) + initial palette */
  {
    int total = obs_mipchain_texel_count(256, 256, 9);
    uint8_t* p8_base = (uint8_t*)malloc(256u * 256u);
    uint8_t* p8_chain = (uint8_t*)malloc((size_t)total);
    if (!p8_base || !p8_chain) {
      free(p8_base);
      free(p8_chain);
      ok = 0;
      goto cleanup;
    }
    obs_tex_molten_amber(p8_base, 256, 256);
    build_p8_mipchain(p8_base, 256, p8_chain);
    free(p8_base);

    obs_palette_molten_amber(st->molten_pal, 0.0f);
    grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, st->molten_pal);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.molten_p8,
                     GR_LOD_256, GR_LOD_1, GR_TEXFMT_P_8, p8_chain)) {
      free(p8_chain);
      ok = 0;
      goto cleanup;
    }
  }

  /* 3. Polished silver-steel/chrome reflection map -> RGB_565 128x128 (8 mips) */
  {
    int total = obs_mipchain_texel_count(128, 128, 8);
    uint16_t* buf = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
    if (!buf) { ok = 0; goto cleanup; }
    build_steel_chrome_envmap(tmp_base, 128, 128);
    obs_build_mipchain_rgba(tmp_base, 128, 128, tmp_chain, 8);
    obs_encode_rgb565(tmp_chain, total, 1, buf);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.chrome_env,
                     GR_LOD_128, GR_LOD_1, GR_TEXFMT_RGB_565, buf)) {
      free(buf);
      ok = 0;
      goto cleanup;
    }
  }

  /* 4. Brushed dark iron/brass metal -> RGB_565 128x128 (8 mips) */
  {
    int total = obs_mipchain_texel_count(128, 128, 8);
    uint16_t* buf = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
    if (!buf) { ok = 0; goto cleanup; }
    obs_tex_brushed_metal(tmp_base, 128, 128, 1); /* warm hammered brass */
    obs_build_mipchain_rgba(tmp_base, 128, 128, tmp_chain, 8);
    obs_encode_rgb565(tmp_chain, total, 1, buf);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.iron_metal,
                     GR_LOD_128, GR_LOD_1, GR_TEXFMT_RGB_565, buf)) {
      free(buf);
      ok = 0;
      goto cleanup;
    }
  }

  /* 5. Perforated brass floor grate -> RGB_565 128x128 (1 mip, chromakey magenta) */
  {
    uint16_t* buf = (uint16_t*)malloc(128u * 128u * sizeof(uint16_t));
    if (!buf) { ok = 0; goto cleanup; }
    obs_tex_filigree_grate(tmp_base, 128, 128, 1);
    obs_encode_rgb565(tmp_base, 128, 128, buf);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.brass_grate,
                     GR_LOD_128, GR_LOD_128, GR_TEXFMT_RGB_565, buf)) {
      free(buf);
      ok = 0;
      goto cleanup;
    }
  }

  /* 6. Etched brass runes decal -> ARGB_4444 256x256 (9 mips) */
  {
    int total = obs_mipchain_texel_count(256, 256, 9);
    uint16_t* buf = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
    if (!buf) { ok = 0; goto cleanup; }
    obs_tex_runes_decal(tmp_base, 256, 256);
    obs_build_mipchain_rgba(tmp_base, 256, 256, tmp_chain, 9);
    obs_encode_argb4444(tmp_chain, total, 1, buf);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.runes_decal,
                     GR_LOD_256, GR_LOD_1, GR_TEXFMT_ARGB_4444, buf)) {
      free(buf);
      ok = 0;
      goto cleanup;
    }
  }

  /* 7. Radial warm amber lightmap & ember/corona sprite -> RGB_565 128x128 (8 mips) */
  {
    int total = obs_mipchain_texel_count(128, 128, 8);
    uint16_t* buf0 = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
    if (!buf0) { ok = 0; goto cleanup; }
    obs_tex_lightmap_glow(tmp_base, 128, 128, 1);
    obs_build_mipchain_rgba(tmp_base, 128, 128, tmp_chain, 8);
    obs_encode_rgb565(tmp_chain, total, 1, buf0);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.amber_glow0,
                     GR_LOD_128, GR_LOD_1, GR_TEXFMT_RGB_565, buf0)) {
      free(buf0);
      ok = 0;
      goto cleanup;
    }

    if (st->tex.has_tmu1) {
      FxU32 tmu1_cur = grTexMinAddress(GR_TMU1);
      FxU32 tmu1_start = tmu1_cur;
      uint16_t* buf1 = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
      if (buf1) {
        memcpy(buf1, buf0, (size_t)total * sizeof(uint16_t));
        if (!upload_slot(GR_TMU1, &tmu1_cur, &st->tex.amber_glow1,
                         GR_LOD_128, GR_LOD_1, GR_TEXFMT_RGB_565, buf1)) {
          free(buf1);
          st->tex.has_tmu1 = 0;
        } else {
          st->tex.tmu1_bytes = tmu1_cur - tmu1_start;
        }
      } else {
        st->tex.has_tmu1 = 0;
      }
    }
  }

  /* 8. LOD-band debug texture -> RGB_565 256x256 (9 mips) */
  {
    int total = obs_mipchain_texel_count(256, 256, 9);
    uint16_t* buf = (uint16_t*)malloc((size_t)total * sizeof(uint16_t));
    if (!buf) { ok = 0; goto cleanup; }
    build_lod_debug_rgb565(buf);
    if (!upload_slot(GR_TMU0, &tmu0_cur, &st->tex.lod_debug,
                     GR_LOD_256, GR_LOD_1, GR_TEXFMT_RGB_565, buf)) {
      free(buf);
      ok = 0;
      goto cleanup;
    }
  }

  st->tex.tmu0_bytes = tmu0_cur - tmu0_start;

cleanup:
  free(tmp_base);
  free(tmp_chain);
  return ok;
}

static void free_textures(CrucibleTextures* tex) {
  free(tex->masonry_yiq.cpu_data);
  free(tex->molten_p8.cpu_data);
  free(tex->chrome_env.cpu_data);
  free(tex->iron_metal.cpu_data);
  free(tex->brass_grate.cpu_data);
  free(tex->runes_decal.cpu_data);
  free(tex->amber_glow0.cpu_data);
  free(tex->lod_debug.cpu_data);
  free(tex->amber_glow1.cpu_data);
  memset(tex, 0, sizeof(*tex));
}

/* -------------------------------------------------------------------------
 * Procedural Forge Architecture & Crucible Mesh Builders
 * ------------------------------------------------------------------------- */
static void append_horiz_quad(ObsMesh* m, float x0, float z0, float x1, float z1,
                              float y, float u0, float v0, float u1, float v1,
                              uint32_t col) {
  ObsVec3 n = obs_vec3(0.0f, 1.0f, 0.0f);
  uint32_t a = obs_mesh_push_vert(m, obs_vec3(x0, y, z0), n, u0, v0, col);
  uint32_t b = obs_mesh_push_vert(m, obs_vec3(x1, y, z0), n, u1, v0, col);
  uint32_t c = obs_mesh_push_vert(m, obs_vec3(x1, y, z1), n, u1, v1, col);
  uint32_t d = obs_mesh_push_vert(m, obs_vec3(x0, y, z1), n, u0, v1, col);
  obs_mesh_push_quad(m, a, b, c, d);
}

static void build_scene_meshes(CrucibleState* st) {
  CrucibleMeshes* cm = &st->mesh;
  int i;
  int ring_segs = st->cli.lowpoly ? 10 : 16;
  int arch_segs = st->cli.lowpoly ? 6 : 8;
  int dome_rings = st->cli.lowpoly ? 4 : 5;
  int dome_secs  = st->cli.lowpoly ? 8 : 12;

  obs_mesh_init(&cm->floor_stone);
  obs_mesh_init(&cm->walls_vault);
  obs_mesh_init(&cm->pillars);
  obs_mesh_init(&cm->arches);
  obs_mesh_init(&cm->soot_alcoves);
  obs_mesh_init(&cm->magma);
  obs_mesh_init(&cm->grates);
  obs_mesh_init(&cm->runes);
  obs_mesh_init(&cm->collars);
  obs_mesh_init(&cm->gimbal_a);
  obs_mesh_init(&cm->gimbal_b);
  obs_mesh_init(&cm->turbine_blades);
  obs_mesh_init(&cm->core_outer);
  obs_mesh_init(&cm->core_inner);

  /* 1. Stone floor quadrants around central magma pit & 4 radial channels */
  {
    static const float kSign[4][2] = {{1,1}, {-1,1}, {-1,-1}, {1,-1}};
    int q;
    for (q = 0; q < 4; ++q) {
      float sx = kSign[q][0];
      float sz = kSign[q][1];
      /* Two sub-quads per quadrant so vertices sample radial amber light smoothly */
      float inner = CHANNEL_HALF_W;
      float mid   = 5.8f;
      float outer = CHAMBER_RADIUS;
      float x0 = (sx > 0) ? inner : -outer;
      float x1 = (sx > 0) ? outer : -inner;
      float xm = (sx > 0) ? mid   : -mid;
      float z0 = (sz > 0) ? inner : -outer;
      float z1 = (sz > 0) ? outer : -inner;
      float zm = (sz > 0) ? mid   : -mid;
      append_horiz_quad(&cm->floor_stone, x0, z0, xm, zm, 0.0f, 0.0f, 0.0f, 1.5f, 1.5f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->floor_stone, xm, z0, x1, zm, 0.0f, 1.5f, 0.0f, 3.0f, 1.5f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->floor_stone, x0, zm, xm, z1, 0.0f, 0.0f, 1.5f, 1.5f, 3.0f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->floor_stone, xm, zm, x1, z1, 0.0f, 1.5f, 1.5f, 3.0f, 3.0f, 0xFFFFFFFFu);
    }
    /* Low stone pit curb wall dropping into the magma basin */
    for (i = 0; i < 16; ++i) {
      float a0 = (float)i * OBS_TWO_PI / 16.0f;
      float a1 = (float)(i + 1) * OBS_TWO_PI / 16.0f;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      ObsVec3 n = obs_vec3(-c0, 0.0f, -s0);
      uint32_t v0 = obs_mesh_push_vert(&cm->floor_stone, obs_vec3(c0 * PIT_RADIUS, -0.60f, s0 * PIT_RADIUS), n, 0.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&cm->floor_stone, obs_vec3(c1 * PIT_RADIUS, -0.60f, s1 * PIT_RADIUS), n, 0.5f, 1.0f, 0xFFFFFFFFu);
      uint32_t v2 = obs_mesh_push_vert(&cm->floor_stone, obs_vec3(c1 * PIT_RADIUS,  0.14f, s1 * PIT_RADIUS), n, 0.5f, 0.0f, 0xFFFFFFFFu);
      uint32_t v3 = obs_mesh_push_vert(&cm->floor_stone, obs_vec3(c0 * PIT_RADIUS,  0.14f, s0 * PIT_RADIUS), n, 0.0f, 0.0f, 0xFFFFFFFFu);
      obs_mesh_push_quad(&cm->floor_stone, v0, v1, v2, v3);
    }
  }

  /* 2. Octagonal subterranean forge perimeter walls + vaulted dome ceiling */
  {
    const float wall_h = 7.4f;
    for (i = 0; i < 8; ++i) {
      float a0 = ((float)i + 0.5f) * OBS_TWO_PI / 8.0f;
      float a1 = ((float)i + 1.5f) * OBS_TWO_PI / 8.0f;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      float am = (a0 + a1) * 0.5f;
      ObsVec3 n = obs_vec3(-obs_cosf(am), 0.0f, -obs_sinf(am));
      uint32_t v0 = obs_mesh_push_vert(&cm->walls_vault, obs_vec3(c0 * CHAMBER_RADIUS, 0.0f,   s0 * CHAMBER_RADIUS), n, 0.0f, 2.0f, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&cm->walls_vault, obs_vec3(c1 * CHAMBER_RADIUS, 0.0f,   s1 * CHAMBER_RADIUS), n, 2.5f, 2.0f, 0xFFFFFFFFu);
      uint32_t v2 = obs_mesh_push_vert(&cm->walls_vault, obs_vec3(c1 * CHAMBER_RADIUS, wall_h, s1 * CHAMBER_RADIUS), n, 2.5f, 0.0f, 0xFFFFFFFFu);
      uint32_t v3 = obs_mesh_push_vert(&cm->walls_vault, obs_vec3(c0 * CHAMBER_RADIUS, wall_h, s0 * CHAMBER_RADIUS), n, 0.0f, 0.0f, 0xFFFFFFFFu);
      obs_mesh_push_quad(&cm->walls_vault, v0, v1, v2, v3);

      /* Every second bay gets a dark soot-attenuation overlay panel (MULT2 + PREFOG_COLOR) */
      if ((i & 1) == 0) {
        float inset = CHAMBER_RADIUS - 0.12f;
        uint32_t s0v = obs_mesh_push_vert(&cm->soot_alcoves, obs_vec3(c0 * inset, 0.2f,   s0 * inset), n, 0.0f, 1.0f, 0xFF3A3430u);
        uint32_t s1v = obs_mesh_push_vert(&cm->soot_alcoves, obs_vec3(c1 * inset, 0.2f,   s1 * inset), n, 1.0f, 1.0f, 0xFF3A3430u);
        uint32_t s2v = obs_mesh_push_vert(&cm->soot_alcoves, obs_vec3(c1 * inset, wall_h - 0.3f, s1 * inset), n, 1.0f, 0.0f, 0xFF1E1A18u);
        uint32_t s3v = obs_mesh_push_vert(&cm->soot_alcoves, obs_vec3(c0 * inset, wall_h - 0.3f, s0 * inset), n, 0.0f, 0.0f, 0xFF1E1A18u);
        obs_mesh_push_quad(&cm->soot_alcoves, s0v, s1v, s2v, s3v);
      }
    }
    /* Vaulted stone dome ceiling */
    obs_mesh_append_dome(&cm->walls_vault, obs_vec3(0.0f, wall_h - 0.4f, 0.0f),
                         CHAMBER_RADIUS + 0.6f, dome_rings, dome_secs, 1, 0xFFFFFFFFu);
  }

  /* 3. Eight chamfered stone pillars + minimap POI coordinates */
  for (i = 0; i < NUM_PILLARS; ++i) {
    float ang = ((float)i + 0.5f) * OBS_TWO_PI / (float)NUM_PILLARS;
    float px = obs_cosf(ang) * PILLAR_RING_RADIUS;
    float pz = obs_sinf(ang) * PILLAR_RING_RADIUS;
    st->pillar_poi_xz[i * 2 + 0] = px;
    st->pillar_poi_xz[i * 2 + 1] = pz;
    obs_mesh_append_chamfered_pillar(&cm->pillars, obs_vec3(px, 0.0f, pz),
                                     0.72f, PILLAR_HEIGHT, 0.22f, 0xFFFFFFFFu);
  }
  /* Center core POI for minimap */
  st->pillar_poi_xz[NUM_PILLARS * 2 + 0] = 0.0f;
  st->pillar_poi_xz[NUM_PILLARS * 2 + 1] = 0.0f;

  /* 4. Four monumental vaulted stone arches crossing overhead */
  for (i = 0; i < 4; ++i) {
    ObsMesh arch_tmp;
    float yaw = ((float)i + 0.5f) * (OBS_PI / 4.0f);
    obs_mesh_init(&arch_tmp);
    obs_mesh_append_vaulted_arch(&arch_tmp, obs_vec3(0.0f, 5.4f, 0.0f),
                                 7.9f, 9.1f, 0.90f, arch_segs, 0xFFFFFFFFu);
    obs_mesh_transform(&arch_tmp, obs_mat4_rotate_y(yaw));
    {
      uint32_t base_v = cm->arches.vert_count;
      uint32_t k;
      for (k = 0; k < arch_tmp.vert_count; ++k) {
        obs_mesh_push_vert(&cm->arches, arch_tmp.verts[k].pos,
                           arch_tmp.verts[k].normal, arch_tmp.verts[k].u * 2.0f,
                           arch_tmp.verts[k].v, 0xFFFFFFFFu);
      }
      for (k = 0; k < arch_tmp.index_count; k += 3u) {
        obs_mesh_push_tri(&cm->arches,
                          base_v + arch_tmp.indices[k],
                          base_v + arch_tmp.indices[k + 1u],
                          base_v + arch_tmp.indices[k + 2u]);
      }
    }
    obs_mesh_free(&arch_tmp);
  }

  /* 5. Molten amber central basin + 4 radial magma channels (P_8 animated palette) */
  {
    uint32_t center_v = obs_mesh_push_vert(&cm->magma, obs_vec3(0.0f, -0.52f, 0.0f),
                                           obs_vec3(0.0f, 1.0f, 0.0f), 0.5f, 0.5f, 0xFFFFFFFFu);
    for (i = 0; i < 16; ++i) {
      float a0 = (float)i * OBS_TWO_PI / 16.0f;
      float a1 = (float)(i + 1) * OBS_TWO_PI / 16.0f;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      uint32_t v0 = obs_mesh_push_vert(&cm->magma, obs_vec3(c0 * (PIT_RADIUS + 0.1f), -0.52f, s0 * (PIT_RADIUS + 0.1f)),
                                       obs_vec3(0.0f, 1.0f, 0.0f), 0.5f + 0.5f * c0, 0.5f + 0.5f * s0, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&cm->magma, obs_vec3(c1 * (PIT_RADIUS + 0.1f), -0.52f, s1 * (PIT_RADIUS + 0.1f)),
                                       obs_vec3(0.0f, 1.0f, 0.0f), 0.5f + 0.5f * c1, 0.5f + 0.5f * s1, 0xFFFFFFFFu);
      obs_mesh_push_tri(&cm->magma, center_v, v0, v1);
    }
    /* Four radial magma channels */
    append_horiz_quad(&cm->magma,  PIT_RADIUS - 0.2f, -CHANNEL_HALF_W,  CHAMBER_RADIUS,  CHANNEL_HALF_W, -0.50f, 0.0f, 0.0f, 3.0f, 1.0f, 0xFFFFFFFFu);
    append_horiz_quad(&cm->magma, -CHAMBER_RADIUS,    -CHANNEL_HALF_W, -PIT_RADIUS + 0.2f, CHANNEL_HALF_W, -0.50f, 0.0f, 0.0f, 3.0f, 1.0f, 0xFFFFFFFFu);
    append_horiz_quad(&cm->magma, -CHANNEL_HALF_W,  PIT_RADIUS - 0.2f,  CHANNEL_HALF_W,  CHAMBER_RADIUS, -0.50f, 0.0f, 0.0f, 1.0f, 3.0f, 0xFFFFFFFFu);
    append_horiz_quad(&cm->magma, -CHANNEL_HALF_W, -CHAMBER_RADIUS,     CHANNEL_HALF_W, -PIT_RADIUS + 0.2f, -0.50f, 0.0f, 0.0f, 1.0f, 3.0f, 0xFFFFFFFFu);
  }

  /* 6. Perforated brass floor grates over the magma channels & pit apron (chromakey) */
  {
    /* Grate tiles spanning each of the 4 magma channels */
    for (i = 0; i < 4; ++i) {
      float t0 = PIT_RADIUS + (float)i * 2.0f;
      float t1 = t0 + 2.0f;
      append_horiz_quad(&cm->grates,  t0, -CHANNEL_HALF_W,  t1, CHANNEL_HALF_W, 0.02f, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->grates, -t1, -CHANNEL_HALF_W, -t0, CHANNEL_HALF_W, 0.02f, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->grates, -CHANNEL_HALF_W,  t0, CHANNEL_HALF_W,  t1, 0.02f, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu);
      append_horiz_quad(&cm->grates, -CHANNEL_HALF_W, -t1, CHANNEL_HALF_W, -t0, 0.02f, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu);
    }
    /* Annular grate walkway ring overhanging the outer edge of the central magma pit */
    for (i = 0; i < 8; ++i) {
      float a0 = (float)i * OBS_TWO_PI / 8.0f;
      float a1 = (float)(i + 1) * OBS_TWO_PI / 8.0f;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      float r_in = 2.75f, r_out = PIT_RADIUS + 0.05f;
      ObsVec3 n = obs_vec3(0.0f, 1.0f, 0.0f);
      uint32_t v0 = obs_mesh_push_vert(&cm->grates, obs_vec3(c0 * r_in,  0.02f, s0 * r_in),  n, 0.0f, 0.0f, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&cm->grates, obs_vec3(c0 * r_out, 0.02f, s0 * r_out), n, 1.0f, 0.0f, 0xFFFFFFFFu);
      uint32_t v2 = obs_mesh_push_vert(&cm->grates, obs_vec3(c1 * r_out, 0.02f, s1 * r_out), n, 1.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v3 = obs_mesh_push_vert(&cm->grates, obs_vec3(c1 * r_in,  0.02f, s1 * r_in),  n, 0.0f, 1.0f, 0xFFFFFFFFu);
      obs_mesh_push_quad(&cm->grates, v0, v1, v2, v3);
    }
  }

  /* 7. Coplanar etched brass runes/plates strictly at y = 0.0 (depth-biased!) */
  {
    for (i = 0; i < 8; ++i) {
      float a0 = (float)i * OBS_TWO_PI / 8.0f;
      float a1 = (float)(i + 1) * OBS_TWO_PI / 8.0f;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      float r_in = 4.60f, r_out = 6.20f;
      ObsVec3 n = obs_vec3(0.0f, 1.0f, 0.0f);
      uint32_t v0 = obs_mesh_push_vert(&cm->runes, obs_vec3(c0 * r_in,  0.0f, s0 * r_in),  n, 0.0f, 0.0f, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&cm->runes, obs_vec3(c0 * r_out, 0.0f, s0 * r_out), n, 0.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v2 = obs_mesh_push_vert(&cm->runes, obs_vec3(c1 * r_out, 0.0f, s1 * r_out), n, 1.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v3 = obs_mesh_push_vert(&cm->runes, obs_vec3(c1 * r_in,  0.0f, s1 * r_in),  n, 1.0f, 0.0f, 0xFFFFFFFFu);
      obs_mesh_push_quad(&cm->runes, v0, v1, v2, v3);
    }
  }

  /* 8. Static brass/iron containment collars above & below the crucible */
  obs_mesh_append_astrolabe_ring(&cm->collars, obs_vec3(0.0f, 0.85f, 0.0f),
                                 2.85f, 3.35f, 0.35f, ring_segs, 0xFFFFFFFFu);
  obs_mesh_append_astrolabe_ring(&cm->collars, obs_vec3(0.0f, 5.95f, 0.0f),
                                 2.65f, 3.15f, 0.35f, ring_segs, 0xFFFFFFFFu);
  for (i = 0; i < 4; ++i) {
    float ang = ((float)i + 0.5f) * OBS_HALF_PI;
    float sx = obs_cosf(ang) * 3.15f;
    float sz = obs_sinf(ang) * 3.15f;
    obs_mesh_append_box(&cm->collars, obs_vec3(sx, 0.42f, sz), 0.36f, 0.88f, 0.36f, 0xFFFFFFFFu);
  }

  /* 9. Counter-rotating chrome astrolabe gimbal rings (strictly nested concentric clearances)
   *    - Core crystal + bob: max radius <= 0.62f (<= 0.65f)
   *    - Inner gimbal (gimbal_b): r_inner = 0.86f, r_outer = 1.04f, height = 0.16f (max 3D r = 1.043f <= 1.05f)
   *    - Outer gimbal (gimbal_a): r_inner = 1.26f, r_outer = 1.44f, height = 0.18f (max 3D r = 1.443f <= 1.45f)
   *    - Outer turbine assembly:  r_inner = 1.76f, blades seated at r = 1.90f..2.34f
   */
  obs_mesh_append_astrolabe_ring(&cm->gimbal_a, obs_vec3(0.0f, 0.0f, 0.0f),
                                 1.26f, 1.44f, 0.18f, ring_segs, 0xFFFFFFFFu);
  obs_mesh_append_astrolabe_ring(&cm->gimbal_b, obs_vec3(0.0f, 0.0f, 0.0f),
                                 0.86f, 1.04f, 0.16f, ring_segs, 0xFFFFFFFFu);

  /* 10. Outer horizontal chrome turbine mounting ring (r = 1.76..1.94) + six blades
   *     rotating as one coherent rigid assembly around Y, completely clearing both gimbals */
  obs_mesh_append_astrolabe_ring(&cm->turbine_blades, obs_vec3(0.0f, 0.0f, 0.0f),
                                 1.76f, 1.94f, 0.16f, ring_segs, 0xFFFFFFFFu);
  for (i = 0; i < NUM_BLADES; ++i) {
    ObsMesh blade;
    float ang = (float)i * OBS_TWO_PI / (float)NUM_BLADES;
    ObsMat4 xform;
    uint32_t base_v, k;

    obs_mesh_init(&blade);
    obs_mesh_append_shield_petal(&blade, obs_vec3(0.0f, 0.0f, 0.0f),
                                 0.44f, 1.65f, 0.18f, 0xFFFFFFFFu);
    /* Seat blade root cleanly onto outer rim of turbine ring (x = 1.90..2.34 >= 1.76)
     * and pitch tangentially around radial X axis so no vertex ever leans inward */
    xform = obs_mat4_mul(obs_mat4_rotate_y(ang),
            obs_mat4_mul(obs_mat4_translate(2.12f, -0.22f, 0.0f),
                         obs_mat4_rotate_x(0.32f)));
    obs_mesh_transform(&blade, xform);

    base_v = cm->turbine_blades.vert_count;
    for (k = 0; k < blade.vert_count; ++k) {
      obs_mesh_push_vert(&cm->turbine_blades, blade.verts[k].pos,
                         blade.verts[k].normal, blade.verts[k].u,
                         blade.verts[k].v, 0xFFFFFFFFu);
    }
    for (k = 0; k < blade.index_count; k += 3u) {
      obs_mesh_push_tri(&cm->turbine_blades,
                        base_v + blade.indices[k],
                        base_v + blade.indices[k + 1u],
                        base_v + blade.indices[k + 2u]);
    }
    obs_mesh_free(&blade);
  }

  /* 11. Radiant molten amber crystal core (max radius <= 0.62f incl. vertical bob) */
  obs_mesh_append_crystal(&cm->core_outer, obs_vec3(0.0f, 0.0f, 0.0f),
                          0.46f, 0.54f, 8, 0xFFFFFFFFu);
  obs_mesh_append_crystal(&cm->core_inner, obs_vec3(0.0f, 0.0f, 0.0f),
                          0.28f, 0.36f, 6, 0xFFFFFFFFu);
}

static void free_scene_meshes(CrucibleMeshes* cm) {
  obs_mesh_free(&cm->floor_stone);
  obs_mesh_free(&cm->walls_vault);
  obs_mesh_free(&cm->pillars);
  obs_mesh_free(&cm->arches);
  obs_mesh_free(&cm->soot_alcoves);
  obs_mesh_free(&cm->magma);
  obs_mesh_free(&cm->grates);
  obs_mesh_free(&cm->runes);
  obs_mesh_free(&cm->collars);
  obs_mesh_free(&cm->gimbal_a);
  obs_mesh_free(&cm->gimbal_b);
  obs_mesh_free(&cm->turbine_blades);
  obs_mesh_free(&cm->core_outer);
  obs_mesh_free(&cm->core_inner);
}

/* -------------------------------------------------------------------------
 * Filter / Mipmap / TMU State Helpers
 * ------------------------------------------------------------------------- */
static void apply_filter_state(GrChipID_t tmu, int filter_mode, int is_chromakey) {
  if (is_chromakey) {
    /* Authentic 3dfx chromakey requires point sampling to prevent magenta fringe */
    grTexFilterMode(tmu, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
    grTexMipMapMode(tmu, GR_MIPMAP_DISABLE, FXFALSE);
    grTexLodBiasValue(tmu, 0.0f);
    return;
  }

  switch (filter_mode) {
    case FILT_POINT:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
      grTexMipMapMode(tmu, GR_MIPMAP_DISABLE, FXFALSE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
    case FILT_BILINEAR:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(tmu, GR_MIPMAP_DISABLE, FXFALSE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
    case FILT_MIP_NEAREST:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(tmu, GR_MIPMAP_NEAREST, FXFALSE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
    case FILT_TRILINEAR:
    case FILT_LOD_DEBUG:
    default:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(tmu, GR_MIPMAP_NEAREST_DITHER, FXTRUE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
  }
}

static void bind_tmu0_single(const TexSlot* slot, int filter_mode, int is_chromakey) {
  grTexSource(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH, (GrTexInfo*)&slot->info);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  apply_filter_state(GR_TMU0, filter_mode, is_chromakey);
}

static void bind_dual_tmu_lightmap(const CrucibleState* st, const TexSlot* base_slot) {
  const TexSlot* slot0 = (st->filter_mode == FILT_LOD_DEBUG) ? &st->tex.lod_debug : base_slot;
  grTexSource(GR_TMU0, slot0->addr, GR_MIPMAPLEVELMASK_BOTH, (GrTexInfo*)&slot0->info);
  apply_filter_state(GR_TMU0, st->filter_mode, 0);

  if (st->use_dual_tmu && st->tex.has_tmu1) {
    grTexSource(GR_TMU1, st->tex.amber_glow1.addr, GR_MIPMAPLEVELMASK_BOTH,
                (GrTexInfo*)&st->tex.amber_glow1.info);
    apply_filter_state(GR_TMU1, st->filter_mode, 0);
    grTexClampMode(GR_TMU1, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    grTexCombine(GR_TMU1,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
    /* TMU0 = TMU0_local + TMU1_other * TMU0_local (base + warm radial amber lightmap) */
    grTexCombine(GR_TMU0,
                 GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL,
                 GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_FUNCTION_LOCAL,
                 GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
  } else {
    grTexCombine(GR_TMU0,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
  }
}

/* -------------------------------------------------------------------------
 * Core Vertex Transform, Lighting, Clipping & Glide 2.x Submission
 * ------------------------------------------------------------------------- */
typedef enum ShadeMode {
  SHADE_FORGE_LIT = 0,     /* Dynamic point-light from molten amber core + ambient */
  SHADE_CHROME_ENVMAP = 1, /* Spherical reflection UVs + warm amber specular rim */
  SHADE_SELF_LIT = 2,      /* Full-bright emissive (magma, crystal core) */
  SHADE_SOOT_OVERLAY = 3,  /* Vertex-colored dark soot attenuation */
  SHADE_LIGHTMAP_PASS = 4  /* 1-TMU 2-pass lightmap projection */
} ShadeMode;

static void emit_clipped_tri(CrucibleState* st, const ObsClipVertex tri[3],
                             const ObsCamera* cam, int use_tmu1) {
  ObsClipVertex clipped[OBS_FRUSTUM_MAX_TRIS][3];
  float sw = (float)st->screen_w;
  float sh = (float)st->screen_h;
  int n_tris = obs_clip_tri_frustum(tri, cam->fov_y_rad, sw / sh, cam->z_near, clipped);
  int t, v;

  for (t = 0; t < n_tris; ++t) {
    GrVertex gv[3];
    for (v = 0; v < 3; ++v) {
      float sx, sy, oow;
      const ObsClipVertex* cv = &clipped[t][v];
      obs_project_view_point(cv->pos, cam->fov_y_rad, sw, sh, &sx, &sy, &oow);
      memset(&gv[v], 0, sizeof(GrVertex));
      gv[v].x   = sx;
      gv[v].y   = sy;
      gv[v].oow = oow;
      gv[v].ooz = oow * 65535.0f;
      gv[v].r   = obs_clampf(cv->r, 0.0f, 255.0f);
      gv[v].g   = obs_clampf(cv->g, 0.0f, 255.0f);
      gv[v].b   = obs_clampf(cv->b, 0.0f, 255.0f);
      gv[v].a   = obs_clampf(cv->a, 0.0f, 255.0f);

      gv[v].tmuvtx[0].sow = cv->u0 * 256.0f * oow;
      gv[v].tmuvtx[0].tow = cv->v0 * 256.0f * oow;
      gv[v].tmuvtx[0].oow = oow;

      if (use_tmu1) {
        gv[v].tmuvtx[1].sow = cv->u1 * 256.0f * oow;
        gv[v].tmuvtx[1].tow = cv->v1 * 256.0f * oow;
        gv[v].tmuvtx[1].oow = oow;
      }
    }
    grDrawTriangle(&gv[0], &gv[1], &gv[2]);
    st->tris_this_frame++;
  }
}

static void draw_mesh_pass(CrucibleState* st, const ObsMesh* m,
                           ObsMat4 model, ObsMat4 view, const ObsCamera* cam,
                           ShadeMode shade, float light_flicker,
                           float uv_scroll_u, float uv_scroll_v,
                           int use_tmu1) {
  uint32_t t;
  ObsVec3 light_pos = obs_vec3(0.0f, CORE_CENTER_Y, 0.0f);
  ObsVec3 pit_pos   = obs_vec3(0.0f, -0.2f, 0.0f);

  for (t = 0u; t + 2u < m->index_count; t += 3u) {
    ObsClipVertex tri[3];
    int k;
    int all_behind = 1;

    for (k = 0; k < 3; ++k) {
      const ObsVertex* src = &m->verts[m->indices[t + (uint32_t)k]];
      ObsVec3 wp = obs_mat4_transform_point(model, src->pos);
      ObsVec3 wn = obs_vec3_normalize(obs_mat4_transform_dir(model, src->normal));
      ObsVec3 vp = obs_mat4_transform_point(view, wp);
      ObsVec3 vn = obs_vec3_normalize(obs_mat4_transform_dir(view, wn));

      if (vp.z >= cam->z_near) all_behind = 0;

      tri[k].pos    = vp;
      tri[k].normal = vn;
      tri[k].u0     = src->u + uv_scroll_u;
      tri[k].v0     = src->v + uv_scroll_v;
      /* World-radial lightmap projection for TMU1 / 2-pass lightmap */
      tri[k].u1     = 0.5f + wp.x / (CHAMBER_RADIUS * 1.45f);
      tri[k].v1     = 0.5f + wp.z / (CHAMBER_RADIUS * 1.45f);
      tri[k].fog    = 0.0f;
      tri[k].a      = 255.0f;

      if (shade == SHADE_FORGE_LIT) {
        ObsVec3 to_core = obs_vec3_sub(light_pos, wp);
        float d2 = obs_vec3_len_sq(to_core) + 1.8f;
        float dist = obs_sqrtf(d2);
        ObsVec3 ldir = obs_vec3_scale(to_core, 1.0f / dist);
        float ndl = obs_maxf(0.0f, obs_vec3_dot(wn, ldir));
        float att = (24.0f * light_flicker) / d2;

        /* Warm magma pit uplight */
        ObsVec3 to_pit = obs_vec3_sub(pit_pos, wp);
        float pd2 = obs_vec3_len_sq(to_pit) + 2.6f;
        float p_ndl = obs_maxf(0.0f, obs_vec3_dot(wn, obs_vec3_normalize(to_pit)));
        float p_att = 9.0f / pd2;

        /* Cool indigo vault fill from above so dark iron/stone stays rich */
        float sky = 0.5f + 0.5f * wn.y;
        float r = 0.22f + 0.08f * sky + (1.05f * ndl * att) + (1.00f * p_ndl * p_att);
        float g = 0.19f + 0.09f * sky + (0.68f * ndl * att) + (0.46f * p_ndl * p_att);
        float b = 0.24f + 0.15f * sky + (0.22f * ndl * att) + (0.12f * p_ndl * p_att);

        tri[k].r = obs_clampf(r, 0.0f, 1.0f) * 255.0f;
        tri[k].g = obs_clampf(g, 0.0f, 1.0f) * 255.0f;
        tri[k].b = obs_clampf(b, 0.0f, 1.0f) * 255.0f;
      } else if (shade == SHADE_CHROME_ENVMAP) {
        /* Spherical environment reflection mapping in view space */
        ObsVec3 view_dir = obs_vec3_normalize(vp);
        ObsVec3 refl = obs_vec3_reflect(view_dir, vn);
        float m_env = 2.0f * obs_sqrtf(refl.x * refl.x + refl.y * refl.y +
                                       (refl.z + 1.0f) * (refl.z + 1.0f));
        if (m_env < OBS_EPSILON) m_env = 1.0f;
        tri[k].u0 = refl.x / m_env + 0.5f;
        tri[k].v0 = 0.5f - refl.y / m_env;

        /* Polished silver-steel/chrome base with warm amber reflections from the core */
        {
          ObsVec3 to_core = obs_vec3_normalize(obs_vec3_sub(light_pos, wp));
          float ndl = obs_maxf(0.0f, obs_vec3_dot(wn, to_core));
          float r = 0.80f + 0.26f * ndl * light_flicker;
          float g = 0.85f + 0.18f * ndl * light_flicker;
          float b = 0.92f + 0.04f * ndl * light_flicker;
          tri[k].r = obs_clampf(r, 0.0f, 1.0f) * 255.0f;
          tri[k].g = obs_clampf(g, 0.0f, 1.0f) * 255.0f;
          tri[k].b = obs_clampf(b, 0.0f, 1.0f) * 255.0f;
        }
      } else if (shade == SHADE_SELF_LIT) {
        tri[k].r = obs_clampf(0.92f + 0.14f * light_flicker, 0.0f, 1.0f) * 255.0f;
        tri[k].g = obs_clampf(0.84f + 0.14f * light_flicker, 0.0f, 1.0f) * 255.0f;
        tri[k].b = obs_clampf(0.70f + 0.12f * light_flicker, 0.0f, 1.0f) * 255.0f;
      } else if (shade == SHADE_SOOT_OVERLAY) {
        tri[k].r = (float)obs_argb_r(src->color);
        tri[k].g = (float)obs_argb_g(src->color);
        tri[k].b = (float)obs_argb_b(src->color);
      } else { /* SHADE_LIGHTMAP_PASS */
        tri[k].u0 = tri[k].u1;
        tri[k].v0 = tri[k].v1;
        tri[k].r  = 255.0f;
        tri[k].g  = 255.0f;
        tri[k].b  = 255.0f;
      }
    }

    if (all_behind) continue;
    emit_clipped_tri(st, tri, cam, use_tmu1);
  }
}

/* -------------------------------------------------------------------------
 * 3x3 GR_LFB_READ_ONLY Occlusion Probe at Projected Core Center
 * ------------------------------------------------------------------------- */
static float probe_core_occlusion(CrucibleState* st, ObsMat4 view,
                                  const ObsCamera* cam,
                                  float* out_sx, float* out_sy) {
  ObsVec3 core_world = obs_vec3(0.0f, CORE_CENTER_Y, 0.0f);
  ObsVec3 core_view = obs_mat4_transform_point(view, core_world);
  float sx = 0.0f, sy = 0.0f, oow = 0.0f;
  int cx, cy;
  GrLfbInfo_t lfb;
  int visible_samples = 0;
  int total_samples = 0;

  if (core_view.z <= cam->z_near) {
    if (out_sx) *out_sx = -100.0f;
    if (out_sy) *out_sy = -100.0f;
    return 0.0f;
  }

  obs_project_view_point(core_view, cam->fov_y_rad,
                         (float)st->screen_w, (float)st->screen_h,
                         &sx, &sy, &oow);
  if (out_sx) *out_sx = sx;
  if (out_sy) *out_sy = sy;

  cx = (int)(sx + 0.5f);
  cy = (int)(sy + 0.5f);
  if (cx < 2 || cy < 2 || cx >= st->screen_w - 2 || cy >= st->screen_h - 2) {
    return 0.0f;
  }

  memset(&lfb, 0, sizeof(lfb));
  lfb.size = sizeof(GrLfbInfo_t);
  if (grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &lfb)) {
    if (lfb.lfbPtr && lfb.strideInBytes > 0u) {
      int dy, dx;
      for (dy = -1; dy <= 1; ++dy) {
        const uint16_t* row = (const uint16_t*)((const uint8_t*)lfb.lfbPtr +
                                                (size_t)(cy + dy) * (size_t)lfb.strideInBytes);
        for (dx = -1; dx <= 1; ++dx) {
          uint32_t r = 0, g = 0, b = 0;
          obs_unpack_rgb565(row[cx + dx], &r, &g, &b);
          /* Molten amber core is bright warm orange/gold; chrome blades are cooler/darker */
          if (r >= 175u && g >= 95u && r > b + 45u) {
            visible_samples++;
          }
          total_samples++;
        }
      }
    }
    grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
  }

  if (total_samples <= 0) return 0.5f;
  return (float)visible_samples / (float)total_samples;
}

/* -------------------------------------------------------------------------
 * Additive Billboards: Rising Embers & Occlusion-Scaled Golden Corona
 * ------------------------------------------------------------------------- */
static void draw_billboard(CrucibleState* st, ObsVec3 world_pos,
                           float half_size, float r, float g, float b,
                           ObsMat4 view, const ObsCamera* cam) {
  ObsVec3 vp = obs_mat4_transform_point(view, world_pos);
  ObsClipVertex tri0[3], tri1[3];
  ObsVec3 p0, p1, p2, p3;
  int i;

  if (vp.z < cam->z_near + 0.05f) return;

  p0 = obs_vec3(vp.x - half_size, vp.y - half_size, vp.z);
  p1 = obs_vec3(vp.x + half_size, vp.y - half_size, vp.z);
  p2 = obs_vec3(vp.x + half_size, vp.y + half_size, vp.z);
  p3 = obs_vec3(vp.x - half_size, vp.y + half_size, vp.z);

  tri0[0].pos = p0; tri0[0].u0 = 0.0f; tri0[0].v0 = 1.0f;
  tri0[1].pos = p1; tri0[1].u0 = 1.0f; tri0[1].v0 = 1.0f;
  tri0[2].pos = p2; tri0[2].u0 = 1.0f; tri0[2].v0 = 0.0f;

  tri1[0].pos = p0; tri1[0].u0 = 0.0f; tri1[0].v0 = 1.0f;
  tri1[1].pos = p2; tri1[1].u0 = 1.0f; tri1[1].v0 = 0.0f;
  tri1[2].pos = p3; tri1[2].u0 = 0.0f; tri1[2].v0 = 0.0f;

  for (i = 0; i < 3; ++i) {
    tri0[i].normal = obs_vec3(0.0f, 0.0f, -1.0f);
    tri0[i].u1 = 0.0f; tri0[i].v1 = 0.0f; tri0[i].fog = 0.0f;
    tri0[i].r = r; tri0[i].g = g; tri0[i].b = b; tri0[i].a = 255.0f;

    tri1[i].normal = obs_vec3(0.0f, 0.0f, -1.0f);
    tri1[i].u1 = 0.0f; tri1[i].v1 = 0.0f; tri1[i].fog = 0.0f;
    tri1[i].r = r; tri1[i].g = g; tri1[i].b = b; tri1[i].a = 255.0f;
  }

  emit_clipped_tri(st, tri0, cam, 0);
  emit_clipped_tri(st, tri1, cam, 0);
}

static void draw_embers_and_corona(CrucibleState* st, ObsMat4 view,
                                   const ObsCamera* cam, float flicker) {
  int i;

  /* Additive pass with GR_FOG_ADD2: fog attenuates additive light by (1 - f)
   * without adding fog color on top of the scene! */
  grDepthMask(FXFALSE);
  grCullMode(GR_CULL_DISABLE);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
  } else {
    grFogMode(GR_FOG_DISABLE);
  }
  bind_tmu0_single(&st->tex.amber_glow0, st->filter_mode, 0);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);

  /* 1. Rising helical ember & spark billboards (depth-tested against geometry) */
  grDepthBufferFunction(GR_CMP_LEQUAL);
  for (i = 0; i < NUM_EMBERS; ++i) {
    float seed = (float)i * 0.6180339f;
    float cycle = st->sim_time * (0.22f + 0.14f * (float)(i % 5) / 4.0f) + seed;
    float frac = cycle - obs_floorf(cycle);
    float y = -0.25f + frac * 7.8f;
    float rad = 1.15f + 2.85f * obs_sinf(seed * 9.0f) * obs_sinf(seed * 9.0f) +
                0.35f * obs_sinf(st->sim_time * 1.5f + (float)i);
    float ang = seed * OBS_TWO_PI + st->sim_time * (0.45f + 0.25f * (float)(i & 3));
    float fade = obs_sinf(frac * OBS_PI);
    float sz = (0.14f + 0.16f * (float)(i % 3) * 0.5f) * (0.65f + 0.35f * fade);
    ObsVec3 pos = obs_vec3(obs_cosf(ang) * rad, y, obs_sinf(ang) * rad);
    draw_billboard(st, pos, sz,
                   255.0f * fade, 170.0f * fade, 45.0f * fade,
                   view, cam);
  }

  /* 2. Golden lens-flare corona scaled by 3x3 LFB occlusion probe! */
  if (st->core_visibility > 0.02f) {
    float vis = st->core_visibility * flicker;
    ObsVec3 core_pos = obs_vec3(0.0f, CORE_CENTER_Y, 0.0f);
    grDepthBufferFunction(GR_CMP_ALWAYS);
    /* Wide warm amber halo */
    draw_billboard(st, core_pos, 3.10f * (0.75f + 0.25f * vis),
                   215.0f * vis, 128.0f * vis, 28.0f * vis,
                   view, cam);
    /* Hot gold inner flare */
    draw_billboard(st, core_pos, 1.45f * (0.80f + 0.20f * vis),
                   255.0f * vis, 215.0f * vis, 110.0f * vis,
                   view, cam);
  }

  grDepthBufferFunction(GR_CMP_LEQUAL);
  grDepthMask(FXTRUE);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
}

/* -------------------------------------------------------------------------
 * Brass-Bezel LFB Telemetry HUD, Oscilloscope & Top-Down Minimap
 * ------------------------------------------------------------------------- */
static void draw_hud(const CrucibleState* st, const ObsCamera* cam) {
  GrLfbInfo_t lfb;
  ObsLfbSurface surf;
  char line[96];
  int w = st->screen_w;
  int h = st->screen_h;

  if (!st->hud_enabled) return;

  memset(&lfb, 0, sizeof(lfb));
  lfb.size = sizeof(GrLfbInfo_t);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE, &lfb)) {
    return;
  }

  surf.lfb_ptr      = lfb.lfbPtr;
  surf.stride_bytes = lfb.strideInBytes;
  surf.width        = w;
  surf.height       = h;

  /* Top-left telemetry plaque with double brass bezel */
  obs_lfb_rect(&surf, 8, 8, 250, 74, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(&surf, 8, 8, 250, 74, OBS_COL565_AMBER, 0);
  obs_lfb_rect(&surf, 10, 10, 246, 70, OBS_COL565_DIM, 0);

  obs_lfb_text(&surf, 14, 14, "CH.I: MOLTEN AMBER CRUCIBLE", OBS_COL565_GOLD, 1);
  snprintf(line, sizeof(line), "FPS:%5.1f  TRIS:%4d  CAM:%s",
           st->fps_smooth, st->tris_this_frame, kCamNames[st->cam_mode]);
  obs_lfb_text(&surf, 14, 26, line, OBS_COL565_CHROME, 1);

  snprintf(line, sizeof(line), "FILT:%-9s TMU:%s",
           kFilterNames[st->filter_mode],
           (st->use_dual_tmu && st->tex.has_tmu1) ? "2-TMU" : "1-TMU 2P");
  obs_lfb_text(&surf, 14, 38, line, OBS_COL565_AMBER, 1);

  snprintf(line, sizeof(line), "FOG:%-3s CORE VIS:%3d%% GAM:%.2f",
           st->fog_enabled ? "ON" : "OFF",
           (int)(st->core_visibility * 100.0f + 0.5f),
           st->current_gamma);
  obs_lfb_text(&surf, 14, 50, line, OBS_COL565_CHROME, 1);

  snprintf(line, sizeof(line), "VRAM T0:%uK T1:%uK  YIQ+P8",
           (unsigned)(st->tex.tmu0_bytes / 1024u),
           (unsigned)(st->tex.tmu1_bytes / 1024u));
  obs_lfb_text(&surf, 14, 62, line, OBS_COL565_DIM, 1);

  /* Top-right compact key legend */
  if (w >= 640) {
    int rx = w - 210;
    obs_lfb_rect(&surf, rx, 8, 202, 32, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_rect(&surf, rx, 8, 202, 32, OBS_COL565_AMBER, 0);
    obs_lfb_text(&surf, rx + 6, 13, "[C]AM [F]ILT [M]FOG [T]MU", OBS_COL565_GOLD, 1);
    obs_lfb_text(&surf, rx + 6, 25, "[G]AM [H]UD [SPC]PAU [Q]UIT", OBS_COL565_CHROME, 1);
  }

  /* Bottom-left brass-bezel turbine waveform oscilloscope */
  {
    float ordered[OSC_SAMPLES];
    int i;
    for (i = 0; i < OSC_SAMPLES; ++i) {
      ordered[i] = st->osc_ring[(st->osc_head + i) % OSC_SAMPLES];
    }
    obs_lfb_oscilloscope(&surf, 8, h - 62, 168, 54,
                         ordered, OSC_SAMPLES,
                         OBS_COL565_AMBER, OBS_COL565_GOLD);
    obs_lfb_text(&surf, 13, h - 58, "TURBINE HARMONIC", OBS_COL565_CHROME, 1);
  }

  /* Bottom-right brass-bezel top-down chamber minimap */
  {
    float cam_yaw = obs_atan2f(cam->target.x - cam->pos.x,
                               cam->target.z - cam->pos.z);
    obs_lfb_minimap(&surf, w - 82, h - 82, 74, 74,
                    cam->pos.x, cam->pos.z, cam_yaw,
                    CHAMBER_RADIUS,
                    st->pillar_poi_xz, NUM_PILLARS + 1,
                    OBS_COL565_AMBER, OBS_COL565_CYAN, OBS_COL565_GOLD);
    obs_lfb_text(&surf, w - 77, h - 78, "CHAMBER", OBS_COL565_CHROME, 1);
  }

  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
}

/* -------------------------------------------------------------------------
 * Frame Rendering
 * ------------------------------------------------------------------------- */
static void render_frame(CrucibleState* st, float dt) {
  ObsCamera cam;
  ObsMat4 view;
  float flicker;
  float core_bob;
  float probe_vis;
  float core_sx = 0.0f, core_sy = 0.0f;

  st->tris_this_frame = 0;

  /* 1. Smooth startup gamma fade-in + interactive G-key furnace surge */
  {
    float fade_t = (st->cli.headless || st->cli.auto_tour)
                       ? 1.0f
                       : obs_clampf(st->sim_time / 0.85f, 0.0f, 1.0f);
    float base_gamma = obs_lerpf(0.45f, 1.15f, obs_smoothstepf(0.0f, 1.0f, fade_t));
    float pulse = 0.0f;
    if (st->gamma_pulse_timer > 0.0f) {
      pulse = 0.85f * obs_sinf(obs_clampf(st->gamma_pulse_timer, 0.0f, 1.0f) * OBS_PI);
      st->gamma_pulse_timer -= dt * 0.55f;
      if (st->gamma_pulse_timer < 0.0f) st->gamma_pulse_timer = 0.0f;
    }
    st->current_gamma = base_gamma + pulse;
    if (G2_HAS_OPTIONAL_FUNC(grGammaCorrectionValue)) {
      grGammaCorrectionValue(st->current_gamma);
    }
  }

  /* 2. Animate P_8 molten amber palette (zero texel re-upload!) */
  obs_palette_molten_amber(st->molten_pal, st->sim_time * 0.24f);
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, st->molten_pal);

  /* 3. Furnace flicker & oscilloscope sample */
  flicker = 0.92f + 0.08f * obs_sinf(st->sim_time * 5.7f) +
            0.05f * obs_sinf(st->sim_time * 13.3f);
  core_bob = 0.08f * obs_sinf(st->sim_time * 1.9f);
  st->osc_ring[st->osc_head] =
      0.55f * obs_sinf(st->sim_time * 6.5f) +
      0.30f * obs_cosf(st->sim_time * 14.0f) * st->core_visibility;
  st->osc_head = (st->osc_head + 1) % OSC_SAMPLES;

  /* 4. Camera setup (strictly inside 8-pillar ring: r <= 9.40 - 0.72 - 1.20 = 7.48f) */
  cam.fov_y_rad = 64.0f * OBS_DEG2RAD;
  cam.z_near    = 0.35f;
  cam.z_far     = 48.0f;
  {
    float yaw = st->sim_time * 0.36f + 0.35f;
    if (st->cam_mode == CAM_CLOSEUP) {
      obs_camera_orbit(obs_vec3(0.0f, CORE_CENTER_Y, 0.0f),
                       4.4f, yaw * 1.15f, 0.12f + 0.08f * obs_sinf(st->sim_time * 0.7f),
                       &cam);
    } else if (st->cam_mode == CAM_LOW_ANGLE) {
      obs_camera_orbit(obs_vec3(0.0f, CORE_CENTER_Y + 0.25f, 0.0f),
                       6.9f, yaw * 0.85f, -0.14f, &cam);
      if (cam.pos.y < 1.25f) cam.pos.y = 1.25f;
    } else {
      obs_camera_orbit(obs_vec3(0.0f, CORE_CENTER_Y - 0.55f, 0.0f),
                       6.8f, yaw, 0.28f + 0.07f * obs_sinf(st->sim_time * 0.5f),
                       &cam);
    }
  }
  view = obs_camera_view_mat(&cam);

  /* 5. Clear color & W-buffer */
  grBufferClear(FOG_COLOR_ARGB, 0, GR_WDEPTHVALUE_FARTHEST);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LEQUAL);
  grDepthMask(FXTRUE);
  grCullMode(GR_CULL_DISABLE);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO, GR_BLEND_ZERO);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);

  if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    grDepthBiasLevel(0);
  }

  /* 6. Render YIQ_422 masonry architecture (Dual-TMU or 1-TMU 2-pass!) */
  {
    int dual = (st->use_dual_tmu && st->tex.has_tmu1);
    ObsMat4 id = obs_mat4_identity();

    grFogMode(st->fog_enabled ? GR_FOG_WITH_TABLE : GR_FOG_DISABLE);

    bind_dual_tmu_lightmap(st, &st->tex.masonry_yiq);
    draw_mesh_pass(st, &st->mesh.floor_stone, id, view, &cam, SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, dual);
    draw_mesh_pass(st, &st->mesh.walls_vault, id, view, &cam, SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, dual);
    draw_mesh_pass(st, &st->mesh.pillars,     id, view, &cam, SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, dual);
    draw_mesh_pass(st, &st->mesh.arches,      id, view, &cam, SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, dual);

    /* 1-TMU Voodoo1 parity fallback: Pass 2 computes dst * (1 + lightmap) via
     * GR_BLEND_DST_COLOR + GR_BLEND_ONE, matching 2-TMU SCALE_OTHER_ADD_LOCAL
     * across the entire chamber (with GR_FOG_ADD2 attenuating the glow in fog). */
    if (!dual) {
      grDepthMask(FXFALSE);
      if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
        grDepthBiasLevel(-8);
      }
      grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO);
      if (st->fog_enabled) {
        grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
      } else {
        grFogMode(GR_FOG_DISABLE);
      }
      bind_tmu0_single(&st->tex.amber_glow0, st->filter_mode, 0);
      grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
      draw_mesh_pass(st, &st->mesh.floor_stone, id, view, &cam, SHADE_LIGHTMAP_PASS, flicker, 0.0f, 0.0f, 0);
      draw_mesh_pass(st, &st->mesh.walls_vault, id, view, &cam, SHADE_LIGHTMAP_PASS, flicker, 0.0f, 0.0f, 0);
      draw_mesh_pass(st, &st->mesh.pillars,     id, view, &cam, SHADE_LIGHTMAP_PASS, flicker, 0.0f, 0.0f, 0);
      draw_mesh_pass(st, &st->mesh.arches,      id, view, &cam, SHADE_LIGHTMAP_PASS, flicker, 0.0f, 0.0f, 0);
      grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO, GR_BLEND_ZERO);
      if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
        grDepthBiasLevel(0);
      }
      grDepthMask(FXTRUE);
    }
  }

  /* 7. Alcove dark soot attenuation (GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR when fogged,
   *    pure multiplicative GR_BLEND_ZERO + GR_BLEND_SRC_COLOR when fog is disabled) */
  {
    grDepthMask(FXFALSE);
    if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
      grDepthBiasLevel(-12);
    }
    grColorCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    if (st->fog_enabled) {
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_PREFOG_COLOR, GR_BLEND_ZERO, GR_BLEND_ZERO);
      grFogMode(GR_FOG_WITH_TABLE | GR_FOG_MULT2);
    } else {
      grAlphaBlendFunction(GR_BLEND_ZERO, GR_BLEND_SRC_COLOR, GR_BLEND_ZERO, GR_BLEND_ZERO);
      grFogMode(GR_FOG_DISABLE);
    }
    draw_mesh_pass(st, &st->mesh.soot_alcoves, obs_mat4_identity(), view, &cam,
                   SHADE_SOOT_OVERLAY, flicker, 0.0f, 0.0f, 0);

    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO, GR_BLEND_ZERO);
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
      grDepthBiasLevel(0);
    }
    grDepthMask(FXTRUE);
  }

  /* Restore standard table fog for remaining opaque geometry */
  grFogMode(st->fog_enabled ? GR_FOG_WITH_TABLE : GR_FOG_DISABLE);

  /* 8. Flowing molten amber pit & channels (P_8 palette-cycled + gentle UV drift) */
  {
    const TexSlot* magma_slot = (st->filter_mode == FILT_LOD_DEBUG)
                                    ? &st->tex.lod_debug
                                    : &st->tex.molten_p8;
    bind_tmu0_single(magma_slot, st->filter_mode, 0);
    draw_mesh_pass(st, &st->mesh.magma, obs_mat4_identity(), view, &cam,
                   SHADE_SELF_LIT, flicker, st->sim_time * 0.08f, st->sim_time * 0.05f, 0);
  }

  /* 9. Perforated brass floor grates over the magma pit (grChromakeyMode) */
  {
    grChromakeyMode(GR_CHROMAKEY_ENABLE);
    grChromakeyValue(CHROMA_MAGENTA);
    bind_tmu0_single(&st->tex.brass_grate, st->filter_mode, 1);
    draw_mesh_pass(st, &st->mesh.grates, obs_mat4_identity(), view, &cam,
                   SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, 0);
    grChromakeyMode(GR_CHROMAKEY_DISABLE);
  }

  /* 10. Coplanar etched brass runes/plates on the forge floor (grDepthBiasLevel) */
  {
    grDepthMask(FXFALSE);
    if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
      grDepthBiasLevel(-28);
    }
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                         GR_BLEND_ZERO, GR_BLEND_ZERO);
    grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE,
                   GR_COMBINE_LOCAL_NONE, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    bind_tmu0_single(&st->tex.runes_decal, st->filter_mode, 0);
    draw_mesh_pass(st, &st->mesh.runes, obs_mat4_identity(), view, &cam,
                   SHADE_SELF_LIT, flicker, 0.0f, 0.0f, 0);

    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ZERO, GR_BLEND_ZERO);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
      grDepthBiasLevel(0);
    }
    grDepthMask(FXTRUE);
  }

  /* 11. Brass/iron containment collars */
  bind_tmu0_single((st->filter_mode == FILT_LOD_DEBUG) ? &st->tex.lod_debug : &st->tex.iron_metal,
                   st->filter_mode, 0);
  draw_mesh_pass(st, &st->mesh.collars, obs_mat4_identity(), view, &cam,
                 SHADE_FORGE_LIT, flicker, 0.0f, 0.0f, 0);

  /* 12. Rotating chrome gimbal rings & chrome-ribbed turbine blades (envmap) */
  {
    ObsMat4 base_t = obs_mat4_translate(0.0f, CORE_CENTER_Y, 0.0f);
    ObsMat4 m_gim_a = obs_mat4_mul(base_t,
                      obs_mat4_mul(obs_mat4_rotate_y(st->sim_time * 0.65f),
                                   obs_mat4_rotate_x(0.45f + st->sim_time * 0.45f)));
    ObsMat4 m_gim_b = obs_mat4_mul(base_t,
                      obs_mat4_mul(obs_mat4_rotate_y(-st->sim_time * 0.95f),
                                   obs_mat4_rotate_z(0.65f - st->sim_time * 0.55f)));
    ObsMat4 m_turb  = obs_mat4_mul(base_t, obs_mat4_rotate_y(st->sim_time * 1.15f));

    bind_tmu0_single((st->filter_mode == FILT_LOD_DEBUG) ? &st->tex.lod_debug : &st->tex.chrome_env,
                     st->filter_mode, 0);
    draw_mesh_pass(st, &st->mesh.gimbal_a,       m_gim_a, view, &cam, SHADE_CHROME_ENVMAP, flicker, 0.0f, 0.0f, 0);
    draw_mesh_pass(st, &st->mesh.gimbal_b,       m_gim_b, view, &cam, SHADE_CHROME_ENVMAP, flicker, 0.0f, 0.0f, 0);
    draw_mesh_pass(st, &st->mesh.turbine_blades, m_turb,  view, &cam, SHADE_CHROME_ENVMAP, flicker, 0.0f, 0.0f, 0);
  }

  /* 13. Radiant molten amber crystal core (counter-rotating P_8 crystals) */
  {
    ObsMat4 m_core_out = obs_mat4_mul(obs_mat4_translate(0.0f, CORE_CENTER_Y + core_bob, 0.0f),
                         obs_mat4_mul(obs_mat4_rotate_y(-st->sim_time * 0.80f),
                                      obs_mat4_rotate_z(0.18f * obs_sinf(st->sim_time))));
    ObsMat4 m_core_in  = obs_mat4_mul(obs_mat4_translate(0.0f, CORE_CENTER_Y + core_bob, 0.0f),
                                      obs_mat4_rotate_y(st->sim_time * 1.65f));
    bind_tmu0_single(&st->tex.molten_p8, st->filter_mode, 0);
    draw_mesh_pass(st, &st->mesh.core_outer, m_core_out, view, &cam, SHADE_SELF_LIT, flicker, 0.0f, 0.0f, 0);
    draw_mesh_pass(st, &st->mesh.core_inner, m_core_in,  view, &cam, SHADE_SELF_LIT, flicker * 1.15f, 0.25f, 0.25f, 0);
  }

  /* 14. 3x3 GR_LFB_READ_ONLY occlusion probe at projected core center */
  probe_vis = probe_core_occlusion(st, view, &cam, &core_sx, &core_sy);
  st->core_visibility = obs_lerpf(st->core_visibility, probe_vis, 0.35f);

  /* 15. Additive rising embers & occlusion-modulated golden lens-flare corona */
  draw_embers_and_corona(st, view, &cam, flicker);

  /* 16. Brass-bezel corner HUD (GR_LFB_WRITE_ONLY) */
  draw_hud(st, &cam);

  grBufferSwap(0);
}

/* -------------------------------------------------------------------------
 * Main Entry Point
 * ------------------------------------------------------------------------- */
int main(int argc, char** argv) {
  static CrucibleState st;
  GrHwConfiguration hw;
  char loader_src[260];
  char loader_err[260];
  double start_t, prev_t;
  int running = 1;

  memset(&st, 0, sizeof(st));
  if (!obs_cli_parse(argc, argv, &st.cli)) {
    obs_cli_print_usage(argv[0], "Chapter I: The Molten Amber Crucible (Glide 2.x)");
    return 1;
  }
  if (st.cli.show_help) {
    obs_cli_print_usage(argv[0], "Chapter I: The Molten Amber Crucible (Glide 2.x)");
    return 0;
  }

  if (!gtool_glide_load(loader_src, sizeof(loader_src), loader_err, sizeof(loader_err))) {
    fprintf(stderr, "obs_01_crucible: %s\n", loader_err);
    return 1;
  }

  grGlideInit();
  memset(&hw, 0, sizeof(hw));
  if (!grSstQueryHardware(&hw) || hw.num_sst <= 0) {
    fprintf(stderr, "obs_01_crucible: grSstQueryHardware failed\n");
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  st.hw_num_tmu = 1;
  if (hw.SSTs[0].type == GR_SSTTYPE_VOODOO || hw.SSTs[0].type == GR_SSTTYPE_Voodoo2) {
    st.hw_num_tmu = hw.SSTs[0].sstBoard.VoodooConfig.nTexelfx;
  } else if (hw.SSTs[0].type == GR_SSTTYPE_SST96) {
    st.hw_num_tmu = hw.SSTs[0].sstBoard.SST96Config.nTexelfx;
  }
  if (st.hw_num_tmu < 1) st.hw_num_tmu = 1;

  grSstSelect(0);
  if (!grSstWinOpen(0, map_resolution(st.cli.res_width),
                    GR_REFRESH_60Hz, GR_COLORFORMAT_ARGB,
                    GR_ORIGIN_UPPER_LEFT, 2, 1)) {
    fprintf(stderr, "obs_01_crucible: grSstWinOpen failed\n");
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  st.screen_w        = (int)grSstScreenWidth();
  st.screen_h        = (int)grSstScreenHeight();
  st.use_dual_tmu    = (st.hw_num_tmu >= 2) ? 1 : 0;
  st.fog_enabled     = 1;
  st.hud_enabled     = 1;
  st.filter_mode     = FILT_TRILINEAR;
  st.cam_mode        = CAM_ORBIT;
  st.core_visibility = 0.85f;
  st.fps_smooth      = 60.0f;

  grDitherMode(GR_DITHER_4x4);
  grClipWindow(0, 0, (FxU32)st.screen_w, (FxU32)st.screen_h);

  /* Build 64-entry logarithmic W-buffer fog table (rich molten-amber atmospheric depth) */
  if (G2_HAS_OPTIONAL_FUNC(guFogGenerateExp)) {
    guFogGenerateExp(st.fog_table, 0.052f);
  } else {
    int i;
    for (i = 0; i < GR_FOG_TABLE_SIZE; ++i) {
      float f = (float)i / (float)(GR_FOG_TABLE_SIZE - 1);
      st.fog_table[i] = (GrFog_t)(f * f * 230.0f);
    }
  }
  grFogColorValue(FOG_COLOR_ARGB);
  grFogTable(st.fog_table);

  /* Pre-seed oscilloscope ring so frame 0 already displays a live harmonic trace */
  {
    int i;
    for (i = 0; i < OSC_SAMPLES; ++i) {
      float t = (float)i * (1.0f / 60.0f);
      st.osc_ring[i] = 0.55f * obs_sinf(t * 6.5f) + 0.28f * obs_cosf(t * 14.0f);
    }
  }

  if (!init_textures(&st)) {
    fprintf(stderr, "obs_01_crucible: texture initialization failed\n");
    free_textures(&st.tex);
    grSstWinClose();
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  build_scene_meshes(&st);

  if (!st.cli.headless) {
    obs_input_begin();
  }

  start_t = obs_time_sec();
  prev_t  = start_t;

  while (running) {
    double now_t = obs_time_sec();
    float real_dt = (float)(now_t - prev_t);
    float sim_dt;
    prev_t = now_t;

    if (real_dt < 0.0005f) real_dt = 0.0005f;
    if (real_dt > 0.1f)    real_dt = 0.1f;

    /* Deterministic 60 Hz step in --auto or --frames validation mode */
    if (st.cli.auto_tour || st.cli.max_frames > 0) {
      sim_dt = 1.0f / 60.0f;
    } else {
      sim_dt = real_dt;
    }

    st.fps_smooth = obs_lerpf(st.fps_smooth, 1.0f / real_dt, 0.12f);

    if (!st.paused) {
      st.sim_time += sim_dt;
    }

    /* Automated tour cycles camera & modes periodically for long demos */
    if (st.cli.auto_tour && st.frame_count > 0 && (st.frame_count % 240) == 0) {
      st.cam_mode = (st.cam_mode + 1) % CAM_COUNT;
    }

    render_frame(&st, sim_dt);
    st.frame_count++;

    if (!st.cli.headless) {
      int ch = obs_poll_key();
      if (ch == 27 || ch == 'q' || ch == 'Q') {
        running = 0;
      } else if (ch == ' ') {
        st.paused = !st.paused;
      } else if (ch == 'c' || ch == 'C') {
        st.cam_mode = (st.cam_mode + 1) % CAM_COUNT;
      } else if (ch == 'f' || ch == 'F') {
        st.filter_mode = (st.filter_mode + 1) % FILT_COUNT;
      } else if (ch == 'm' || ch == 'M') {
        st.fog_enabled = !st.fog_enabled;
      } else if (ch == 't' || ch == 'T') {
        if (st.tex.has_tmu1) {
          st.use_dual_tmu = !st.use_dual_tmu;
        }
      } else if (ch == 'h' || ch == 'H') {
        st.hud_enabled = !st.hud_enabled;
      } else if (ch == 'g' || ch == 'G') {
        st.gamma_pulse_timer = 1.0f;
      }
    }

    if (obs_should_stop(&st.cli, st.frame_count, now_t - start_t)) {
      running = 0;
    }
  }

  if (!st.cli.headless) {
    obs_input_end();
  }

  /* Restore neutral gamma on exit */
  if (G2_HAS_OPTIONAL_FUNC(grGammaCorrectionValue)) {
    grGammaCorrectionValue(1.0f);
  }

  free_scene_meshes(&st.mesh);
  free_textures(&st.tex);
  grSstWinClose();
  grGlideShutdown();
  gtool_glide_unload();
  return 0;
}
