/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Chapter II: The Brass & Chrome Orrery (obs_02_orrery)
 * Part of The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * Pure C99 Glide 2.x showcase portable across Linux (libglide2x.so),
 * Windows (MinGW i686 + glide2x.dll), and DOS/32 (Open Watcom v2 + CauseWay
 * + GLIDE2X.OVL).
 *
 * Glide 2.x features exercised organically:
 *   1. Dual-TMU (TMU0 + TMU1) spherical chrome environment mapping on
 *      astrolabe rings & planetoids + scrolling planetary lightmap on floor
 *      (auto-detects nTexelfx with clean 1-TMU 2-pass fallback & T key toggle).
 *   2. Trilinear mipmaps (grTexMipMapMode(GR_MIPMAP_NEAREST, FXTRUE)) +
 *      live filter/LOD-band debug cycle (F key) down receding brass walkways.
 *   3. grChromakeyMode / grChromakeyValue (0xFFFF00FF) for hollow filigree
 *      gear spokes & astrolabe lattice cutouts.
 *   4. grDepthBiasLevel for coplanar engraved degree markings & alchemical
 *      runes inlaid flush on the observatory floor ring (zero Z-fighting).
 *   5. GR_FOG_ADD2 / GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR for warm volumetric
 *      light shafts & atmospheric dust halos inside 64-entry W-buffer fog.
 *   6. GR_TEXFMT_YIQ_422 (GR_TEXTABLE_NCC0) vaulted celestial dome frescoes
 *      + GR_TEXFMT_P_8 animated palette cycling on glowing amber planetoids.
 *   7. GR_LFB_WRITE_ONLY orbital phase diagram minimap & telemetry HUD +
 *      GR_LFB_READ_ONLY sun occlusion probe driving additive corona flare.
 *   8. grGammaCorrectionValue smooth launch fade-in & conjunction pulse (G).
 *
 * Controls:
 *   Space   Pause / resume animation
 *   C       Cycle camera presets (Orbit / Walkway / Orrery / Dome)
 *   F       Cycle texture filter (Trilinear / Bilinear / Point / LOD-Bands)
 *   M       Toggle W-buffer indigo-amber dome fog
 *   T       Toggle 2-TMU single-pass vs 1-TMU 2-pass A/B mode
 *   H       Toggle LFB telemetry HUD & orbital phase diagram
 *   G       Trigger gamma conjunction pulse
 *   Esc / Q Quit
 */

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLIDE_TOOL_LOADER_IMPLEMENTATION
#include "glide2_dos_ovl.h"

#include "obs_cli.h"
#include "obs_geom.h"
#include "obs_hud.h"
#include "obs_math.h"
#include "obs_texgen.h"

/* =========================================================================
 * Constants & Budget Guards
 * ========================================================================= */

#define ORR_CHROMAKEY_MAGENTA  0xFFFF00FFu
#define ORR_FOG_COLOR          0x00111528u  /* Deep indigo-midnight dome fog */
#define ORR_CLEAR_COLOR        0x000B0E1Du
#define ORR_Z_NEAR             0.35f
#define ORR_Z_FAR              95.0f
#define ORR_SUN_Y              5.2f
#define ORR_NUM_PLANETS        3
#define ORR_NUM_CAMERAS        4
#define ORR_NUM_FILTERS        4

typedef enum OrrFilterMode {
  ORR_FILTER_TRILINEAR = 0,
  ORR_FILTER_BILINEAR  = 1,
  ORR_FILTER_POINT     = 2,
  ORR_FILTER_LOD_BANDS = 3
} OrrFilterMode;

typedef struct OrrTexSlot {
  FxU32     addr;
  GrTexInfo info;
  FxU32     bytes;
} OrrTexSlot;

typedef struct OrrState {
  /* Capabilities */
  int    hw_tmu_count;
  int    use_dual_tmu;
  int    screen_w;
  int    screen_h;
  int    vp_x;
  int    vp_y;
  int    vp_w;
  int    vp_h;
  int    lowpoly;

  /* Interactive toggles */
  int    paused;
  int    cam_mode;
  int    filter_mode;
  int    fog_enabled;
  int    hud_enabled;
  int    detail_enabled;
  int    pip_enabled;
  float  gamma_pulse;
  float  launch_fade;

  /* Animation & telemetry */
  float  sim_time;
  float  sun_visibility;
  int    last_tris;
  double fps_smooth;

  /* TMU0 texture slots */
  OrrTexSlot tex_brass_floor;
  OrrTexSlot tex_lod_debug;
  OrrTexSlot tex_filigree;
  OrrTexSlot tex_runes;
  OrrTexSlot tex_dome_yiq;
  OrrTexSlot tex_amber_p8;
  OrrTexSlot tex_column_marble;
  OrrTexSlot tex_corona;
  OrrTexSlot tex_tmu0_chrome;
  OrrTexSlot tex_tmu0_lightmap;
  FxU32      tmu0_used_bytes;

  /* TMU1 texture slots (when hw_tmu_count >= 2) */
  OrrTexSlot tex_tmu1_chrome;
  OrrTexSlot tex_tmu1_lightmap;
  FxU32      tmu1_used_bytes;

  /* Tables */
  ObsNccTable dome_ncc;
  uint32_t    amber_palette[256];
  GrFog_t     fog_table[GR_FOG_TABLE_SIZE];

  /* Static world meshes (heap-backed, built once at init) */
  ObsMesh mesh_dome;
  ObsMesh mesh_floor;
  ObsMesh mesh_runes_ring;
  ObsMesh mesh_columns;
  ObsMesh mesh_arches;
  ObsMesh mesh_pedestal;

  /* Animated centerpiece meshes (local space, transformed per frame) */
  ObsMesh mesh_ring_outer;
  ObsMesh mesh_ring_mid;
  ObsMesh mesh_ring_inner;
  ObsMesh mesh_gear_main;
  ObsMesh mesh_gear_sub;
  ObsMesh mesh_filigree_disc;
  ObsMesh mesh_pendulum;
  ObsMesh mesh_sun;
  ObsMesh mesh_planet;
  ObsMesh mesh_shafts;
  ObsMesh mesh_dust_halo;

  /* Planetoid world positions for minimap */
  float planet_xz[ORR_NUM_PLANETS * 2];
} OrrState;

/* Static instance to keep DOS/32 CauseWay 64 KB stack completely clear */
static OrrState g_orr;

/* =========================================================================
 * Procedural Texture Builders Specific to The Brass & Chrome Orrery
 * ========================================================================= */

/* Deep indigo & gold celestial star-chart fresco for the vaulted dome (YIQ_422) */
static void orr_gen_dome_fresco(uint32_t* dst, int w, int h) {
  int x, y;
  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h; /* 0 = zenith, 1 = horizon */
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float neb = obs_fbm_tile(fu, fv, 4, 4, 911u);
      float fine = obs_fbm_tile(fu, fv, 16, 2, 1301u);

      /* Deep midnight indigo zenith warming to twilight amber at horizon */
      float horizon_glow = obs_powf(obs_clampf(fv, 0.0f, 1.0f), 2.4f);
      float r = 0.05f + 0.14f * neb + 0.36f * horizon_glow;
      float g = 0.07f + 0.13f * neb + 0.22f * horizon_glow;
      float b = 0.18f + 0.26f * neb + 0.08f * (1.0f - horizon_glow);

      /* Golden celestial meridian & latitude grid lines */
      {
        float gx = obs_fabsf(obs_sinf(fu * 8.0f * OBS_PI));
        float gy = obs_fabsf(obs_sinf(fv * 6.0f * OBS_PI));
        float ecliptic = obs_fabsf(fv - (0.45f + 0.16f * obs_sinf(fu * OBS_TWO_PI)));
        if (gx < 0.045f || gy < 0.045f || ecliptic < 0.018f) {
          float g_str = (ecliptic < 0.018f) ? 0.85f : 0.48f;
          r = obs_lerpf(r, 0.96f, g_str);
          g = obs_lerpf(g, 0.74f, g_str);
          b = obs_lerpf(b, 0.28f, g_str);
        }
      }

      /* Crisp starfield & zodiacal gold nodes */
      {
        uint32_t sh = obs_hash2u((uint32_t)(x >> 1), (uint32_t)(y >> 1), 4099u);
        if ((sh & 0x1FFu) == 0u && fv < 0.85f) {
          float br = 0.75f + 0.25f * fine;
          r = obs_clampf(r + 0.95f * br, 0.0f, 1.0f);
          g = obs_clampf(g + 0.85f * br, 0.0f, 1.0f);
          b = obs_clampf(b + 0.65f * br, 0.0f, 1.0f);
        }
      }

      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(r, 0.0f, 1.0f),
                                  obs_clampf(g, 0.0f, 1.0f),
                                  obs_clampf(b, 0.0f, 1.0f));
    }
  }
}

/* Color-coded LOD-band mipmap chain for the F-key trilinear debug mode */
static void orr_gen_lod_debug_chain(uint16_t* dst_565, int base_w, int base_h) {
  static const uint8_t kLodRgb[9][3] = {
    {240, 190,  55}, /* LOD 0 (256): Warm Gold */
    { 50, 220, 240}, /* LOD 1 (128): Bright Cyan */
    { 60, 225, 105}, /* LOD 2 ( 64): Emerald */
    {185,  85, 245}, /* LOD 3 ( 32): Violet */
    {250, 120,  40}, /* LOD 4 ( 16): Orange */
    {240,  55,  70}, /* LOD 5 (  8): Crimson */
    {245, 245, 245}, /* LOD 6 (  4): White */
    {160, 160, 180}, /* LOD 7 (  2): Silver */
    { 90,  90, 110}  /* LOD 8 (  1): Slate */
  };
  int cw = base_w;
  int ch = base_h;
  int lvl = 0;
  int off = 0;

  while (lvl < 9) {
    int y, x;
    uint32_t br = kLodRgb[lvl][0];
    uint32_t bg = kLodRgb[lvl][1];
    uint32_t bb = kLodRgb[lvl][2];
    for (y = 0; y < ch; ++y) {
      for (x = 0; x < cw; ++x) {
        int border = (cw >= 8) && (x == 0 || y == 0 || x == cw / 2 || y == ch / 2);
        int checker = ((x >> (cw >= 32 ? 3 : 1)) ^ (y >> (ch >= 32 ? 3 : 1))) & 1;
        uint32_t r = br;
        uint32_t g = bg;
        uint32_t b = bb;
        if (border) {
          r = (r * 2u) / 5u;
          g = (g * 2u) / 5u;
          b = (b * 2u) / 5u;
        } else if (checker) {
          r = (r * 4u) / 5u;
          g = (g * 4u) / 5u;
          b = (b * 4u) / 5u;
        }
        dst_565[off + y * cw + x] = obs_pack_rgb565_u8(r, g, b);
      }
    }
    off += cw * ch;
    if (cw == 1 && ch == 1) break;
    cw = (cw > 1) ? (cw >> 1) : 1;
    ch = (ch > 1) ? (ch >> 1) : 1;
    ++lvl;
  }
}

/* =========================================================================
 * TMU Upload Helpers
 * ========================================================================= */

static FxU32 orr_align8(FxU32 v) {
  return (v + 7u) & ~7u;
}

static int orr_upload_tex(GrChipID_t tmu, FxU32* cursor, OrrTexSlot* slot,
                          GrLOD_t large_lod, GrLOD_t small_lod,
                          GrAspectRatio_t aspect, GrTextureFormat_t fmt,
                          void* data) {
  FxU32 need;
  FxU32 max_addr = grTexMaxAddress(tmu);
  slot->info.largeLod    = large_lod;
  slot->info.smallLod    = small_lod;
  slot->info.aspectRatio = aspect;
  slot->info.format      = fmt;
  slot->info.data        = data;

  need = grTexTextureMemRequired(GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  *cursor = orr_align8(*cursor);
  if (*cursor + need > max_addr) {
    fprintf(stderr, "obs_02_orrery: TMU%d out of memory (need %lu, avail %lu)\n",
            (int)tmu, (unsigned long)need, (unsigned long)(max_addr - *cursor));
    return 0;
  }
  slot->addr  = *cursor;
  slot->bytes = need;
  grTexDownloadMipMap(tmu, slot->addr, GR_MIPMAPLEVELMASK_BOTH, &slot->info);
  *cursor = orr_align8(*cursor + need);
  return 1;
}

static int orr_init_textures(OrrState* st) {
  FxU32 c0 = grTexMinAddress(GR_TMU0);
  FxU32 c1 = (st->hw_tmu_count >= 2) ? grTexMinAddress(GR_TMU1) : 0u;
  uint32_t* rgba_base = NULL;
  uint32_t* rgba_mips = NULL;
  uint16_t* buf16     = NULL;
  uint8_t*  buf8      = NULL;
  int ok = 1;

  /* Reusable heap scratch buffers (max 256x256 full mipchain = 87,381 texels) */
  int max_mips = obs_mipchain_texel_count(256, 256, 0);
  rgba_base = (uint32_t*)malloc((size_t)(256 * 256) * sizeof(uint32_t));
  rgba_mips = (uint32_t*)malloc((size_t)max_mips * sizeof(uint32_t));
  buf16     = (uint16_t*)malloc((size_t)max_mips * sizeof(uint16_t));
  buf8      = (uint8_t*)malloc((size_t)(256 * 256) * sizeof(uint8_t));
  if (!rgba_base || !rgba_mips || !buf16 || !buf8) {
    free(rgba_base); free(rgba_mips); free(buf16); free(buf8);
    return 0;
  }

  /* 1. Tiled Brushed Brass Floor & Walkways (256x256 RGB565 full mipchain) */
  obs_tex_brushed_metal(rgba_base, 256, 256, 1);
  {
    int cnt = obs_build_mipchain_rgba(rgba_base, 256, 256, rgba_mips, 0);
    obs_encode_rgb565(rgba_mips, cnt, 1, buf16);
    ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_brass_floor,
                              GR_LOD_256, GR_LOD_1, GR_ASPECT_1x1,
                              GR_TEXFMT_RGB_565, buf16);
  }

  /* 2. LOD-Band Debug Mipchain (256x256 RGB565 full mipchain) */
  orr_gen_lod_debug_chain(buf16, 256, 256);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_lod_debug,
                            GR_LOD_256, GR_LOD_1, GR_ASPECT_1x1,
                            GR_TEXFMT_RGB_565, buf16);

  /* 3. Hollow Filigree Gear Grate (128x128 RGB565 with chromakey 0xFFFF00FF) */
  obs_tex_filigree_grate(rgba_base, 128, 128, 1);
  obs_encode_rgb565(rgba_base, 128, 128, buf16);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_filigree,
                            GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                            GR_TEXFMT_RGB_565, buf16);

  /* 4. Engraved Degree Markings & Alchemical Runes (256x256 ARGB4444 smooth alpha mips) */
  obs_tex_runes_decal(rgba_base, 256, 256);
  {
    int cnt = obs_build_mipchain_rgba(rgba_base, 256, 256, rgba_mips, 0);
    obs_encode_argb4444(rgba_mips, cnt, 1, buf16);
    ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_runes,
                              GR_LOD_256, GR_LOD_1, GR_ASPECT_1x1,
                              GR_TEXFMT_ARGB_4444, buf16);
  }

  /* 5. Vaulted Dome Celestial Fresco (256x256 YIQ_422 + NCC0 table) */
  orr_gen_dome_fresco(rgba_base, 256, 256);
  obs_encode_yiq422_ncc(rgba_base, 256, 256, buf8, &st->dome_ncc);
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_NCC0, &st->dome_ncc);
  if (G2_HAS_OPTIONAL_FUNC(grTexNCCTable)) {
    grTexNCCTable(GR_TMU0, GR_NCCTABLE_NCC0);
  }
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_dome_yiq,
                            GR_LOD_256, GR_LOD_256, GR_ASPECT_1x1,
                            GR_TEXFMT_YIQ_422, buf8);

  /* 6. Molten Amber Planetoid Core (128x128 P_8 + animated palette) */
  obs_tex_molten_amber(buf8, 128, 128);
  obs_palette_molten_amber(st->amber_palette, 0.0f);
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, st->amber_palette);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_amber_p8,
                            GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                            GR_TEXFMT_P_8, buf8);

  /* 7. Obsidian Veined Marble for Fluted Columns & Pedestal (128x128 RGB565 mips) */
  obs_tex_marble(rgba_base, 128, 128, 1);
  {
    int cnt = obs_build_mipchain_rgba(rgba_base, 128, 128, rgba_mips, 0);
    obs_encode_rgb565(rgba_mips, cnt, 1, buf16);
    ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_column_marble,
                              GR_LOD_128, GR_LOD_1, GR_ASPECT_1x1,
                              GR_TEXFMT_RGB_565, buf16);
  }

  /* 8. Warm Radial Corona & Volumetric Shaft Glow (64x64 ARGB4444) */
  obs_tex_lightmap_glow(rgba_base, 64, 64, 1);
  obs_encode_argb4444(rgba_base, 64, 64, buf16);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_corona,
                            GR_LOD_64, GR_LOD_64, GR_ASPECT_1x1,
                            GR_TEXFMT_ARGB_4444, buf16);

  /* 9. Spherical Chrome Reflection Map (128x128 RGB565 -> TMU0 fallback + TMU1) */
  obs_tex_envmap_chrome(rgba_base, 128, 128);
  obs_encode_rgb565(rgba_base, 128, 128, buf16);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_tmu0_chrome,
                            GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                            GR_TEXFMT_RGB_565, buf16);
  if (st->hw_tmu_count >= 2) {
    ok = ok && orr_upload_tex(GR_TMU1, &c1, &st->tex_tmu1_chrome,
                              GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                              GR_TEXFMT_RGB_565, buf16);
  }

  /* 10. Scrolling Planetary Floor Lightmap (128x128 RGB565 -> TMU0 fallback + TMU1) */
  obs_tex_lightmap_glow(rgba_base, 128, 128, 1);
  obs_encode_rgb565(rgba_base, 128, 128, buf16);
  ok = ok && orr_upload_tex(GR_TMU0, &c0, &st->tex_tmu0_lightmap,
                            GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                            GR_TEXFMT_RGB_565, buf16);
  if (st->hw_tmu_count >= 2) {
    ok = ok && orr_upload_tex(GR_TMU1, &c1, &st->tex_tmu1_lightmap,
                              GR_LOD_128, GR_LOD_128, GR_ASPECT_1x1,
                              GR_TEXFMT_RGB_565, buf16);
  }

  st->tmu0_used_bytes = c0 - grTexMinAddress(GR_TMU0);
  st->tmu1_used_bytes = (st->hw_tmu_count >= 2) ? (c1 - grTexMinAddress(GR_TMU1)) : 0u;

  free(rgba_base);
  free(rgba_mips);
  free(buf16);
  free(buf8);
  return ok;
}

/* =========================================================================
 * Procedural Scene Geometry Construction
 * ========================================================================= */

static void orr_append_floor_quad(ObsMesh* m, float x0, float z0,
                                  float x1, float z1, float y,
                                  float uv_scale, uint32_t col) {
  ObsVec3 n = obs_vec3(0.0f, 1.0f, 0.0f);
  uint32_t v0 = obs_mesh_push_vert(m, obs_vec3(x0, y, z0), n, x0 * uv_scale, z0 * uv_scale, col);
  uint32_t v1 = obs_mesh_push_vert(m, obs_vec3(x1, y, z0), n, x1 * uv_scale, z0 * uv_scale, col);
  uint32_t v2 = obs_mesh_push_vert(m, obs_vec3(x1, y, z1), n, x1 * uv_scale, z1 * uv_scale, col);
  uint32_t v3 = obs_mesh_push_vert(m, obs_vec3(x0, y, z1), n, x0 * uv_scale, z1 * uv_scale, col);
  obs_mesh_push_quad(m, v0, v3, v2, v1);
}

static void orr_build_scene_meshes(OrrState* st) {
  int i;
  int dome_rings = st->lowpoly ? 5 : 7;
  int dome_secs  = st->lowpoly ? 12 : 16;
  int col_count  = 8; /* Always 8 at half-step angles so all 4 cardinal walkways stay clear */
  int col_segs   = st->lowpoly ? 6 : 8;
  int ring_s1    = st->lowpoly ? 12 : 16;
  int ring_s2    = st->lowpoly ? 10 : 14;
  int ring_s3    = st->lowpoly ? 10 : 12;

  obs_mesh_init(&st->mesh_dome);
  obs_mesh_init(&st->mesh_floor);
  obs_mesh_init(&st->mesh_runes_ring);
  obs_mesh_init(&st->mesh_columns);
  obs_mesh_init(&st->mesh_arches);
  obs_mesh_init(&st->mesh_pedestal);
  obs_mesh_init(&st->mesh_ring_outer);
  obs_mesh_init(&st->mesh_ring_mid);
  obs_mesh_init(&st->mesh_ring_inner);
  obs_mesh_init(&st->mesh_gear_main);
  obs_mesh_init(&st->mesh_gear_sub);
  obs_mesh_init(&st->mesh_filigree_disc);
  obs_mesh_init(&st->mesh_pendulum);
  obs_mesh_init(&st->mesh_sun);
  obs_mesh_init(&st->mesh_planet);
  obs_mesh_init(&st->mesh_shafts);
  obs_mesh_init(&st->mesh_dust_halo);

  /* 1. Vaulted Observatory Dome (inward-facing hemisphere, radius 26) */
  obs_mesh_append_dome(&st->mesh_dome, obs_vec3(0.0f, -0.5f, 0.0f),
                       26.0f, dome_rings, dome_secs, 1, 0xFFFFFFFFu);

  /* 2. Central Brass Observatory Floor + 4 Long Receding Brass Walkways
   *    High UV tiling (0.45 tiles/unit) makes trilinear mipmapping dramatic! */
  {
    int gx, gz;
    const float tile = 4.5f;
    for (gz = -2; gz < 2; ++gz) {
      for (gx = -2; gx < 2; ++gx) {
        orr_append_floor_quad(&st->mesh_floor,
                              (float)gx * tile, (float)gz * tile,
                              (float)(gx + 1) * tile, (float)(gz + 1) * tile,
                              0.0f, 0.45f, 0xFFE8D8B8u);
      }
    }
    /* Four long receding brass walkways extending to +/- 25 units */
    for (i = 0; i < 4; ++i) {
      float s0 = 9.0f + (float)i * 4.0f;
      float s1 = s0 + 4.0f;
      orr_append_floor_quad(&st->mesh_floor, -2.6f,  s0,  2.6f,  s1, 0.0f, 0.55f, 0xFFF2E2C2u);
      orr_append_floor_quad(&st->mesh_floor, -2.6f, -s1,  2.6f, -s0, 0.0f, 0.55f, 0xFFF2E2C2u);
      orr_append_floor_quad(&st->mesh_floor,  s0, -2.6f,  s1,  2.6f, 0.0f, 0.55f, 0xFFF2E2C2u);
      orr_append_floor_quad(&st->mesh_floor, -s1, -2.6f, -s0,  2.6f, 0.0f, 0.55f, 0xFFF2E2C2u);
    }
    /* Recessed dark obsidian gallery sub-floor filling all 4 corner bays out to dome wall */
    {
      int segs = 24;
      float r_in = 8.9f;
      float r_out = 25.6f;
      ObsVec3 up = obs_vec3(0.0f, 1.0f, 0.0f);
      for (i = 0; i < segs; ++i) {
        float a0 = (float)i * OBS_TWO_PI / (float)segs;
        float a1 = (float)(i + 1) * OBS_TWO_PI / (float)segs;
        float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
        float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
        uint32_t v0 = obs_mesh_push_vert(&st->mesh_floor, obs_vec3(c0 * r_in,  -0.06f, s0 * r_in),  up, c0 * 2.5f, s0 * 2.5f, 0xFF3A3446u);
        uint32_t v1 = obs_mesh_push_vert(&st->mesh_floor, obs_vec3(c0 * r_out, -0.06f, s0 * r_out), up, c0 * 6.0f, s0 * 6.0f, 0xFF282436u);
        uint32_t v2 = obs_mesh_push_vert(&st->mesh_floor, obs_vec3(c1 * r_out, -0.06f, s1 * r_out), up, c1 * 6.0f, s1 * 6.0f, 0xFF282436u);
        uint32_t v3 = obs_mesh_push_vert(&st->mesh_floor, obs_vec3(c1 * r_in,  -0.06f, s1 * r_in),  up, c1 * 2.5f, s1 * 2.5f, 0xFF3A3446u);
        obs_mesh_push_quad(&st->mesh_floor, v0, v3, v2, v1);
      }
    }
  }

  /* 3. Coplanar Engraved Degree & Alchemical Rune Floor Ring (y = 0.0f EXACTLY,
   *    relies on grDepthBiasLevel for clean zero-Z-fighting inlay!) */
  {
    int segs = 24;
    float r_in = 5.4f;
    float r_out = 7.4f;
    ObsVec3 up = obs_vec3(0.0f, 1.0f, 0.0f);
    for (i = 0; i < segs; ++i) {
      float u0 = (float)i / (float)segs;
      float u1 = (float)(i + 1) / (float)segs;
      float a0 = u0 * OBS_TWO_PI;
      float a1 = u1 * OBS_TWO_PI;
      float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
      float c1 = obs_cosf(a1), s1 = obs_sinf(a1);
      uint32_t v0 = obs_mesh_push_vert(&st->mesh_runes_ring, obs_vec3(c0 * r_in,  0.0f, s0 * r_in),  up, u0 * 6.0f, 0.0f, 0xFFFFFFFFu);
      uint32_t v1 = obs_mesh_push_vert(&st->mesh_runes_ring, obs_vec3(c0 * r_out, 0.0f, s0 * r_out), up, u0 * 6.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v2 = obs_mesh_push_vert(&st->mesh_runes_ring, obs_vec3(c1 * r_out, 0.0f, s1 * r_out), up, u1 * 6.0f, 1.0f, 0xFFFFFFFFu);
      uint32_t v3 = obs_mesh_push_vert(&st->mesh_runes_ring, obs_vec3(c1 * r_in,  0.0f, s1 * r_in),  up, u1 * 6.0f, 0.0f, 0xFFFFFFFFu);
      obs_mesh_push_quad(&st->mesh_runes_ring, v0, v3, v2, v1);
    }
  }

  /* 4. Perimeter Fluted Observatory Columns, Brass Cornice Ring & Grounded Vaulted Arches
   *    Columns sit at half-step angles (22.5 deg + i*45 deg) so all 4 cardinal walkways
   *    stay clear; the vaulted roof arches align directly onto the column capitals! */
  for (i = 0; i < col_count; ++i) {
    float ang = ((float)i + 0.5f) * OBS_TWO_PI / (float)col_count;
    float cx = obs_cosf(ang) * 14.5f;
    float cz = obs_sinf(ang) * 14.5f;
    obs_mesh_append_fluted_column(&st->mesh_columns, obs_vec3(cx, 0.0f, cz),
                                  0.78f, 11.2f, 8, col_segs, 0xFFD0C8D8u);
    /* Brass capital block topping each column */
    obs_mesh_append_box(&st->mesh_arches, obs_vec3(cx, 11.15f, cz),
                        1.95f, 0.45f, 1.95f, 0xFFE6C88Au);
  }
  /* Perimeter brass cornice ring tying all 8 column capitals together */
  obs_mesh_append_astrolabe_ring(&st->mesh_arches, obs_vec3(0.0f, 11.2f, 0.0f),
                                 13.65f, 15.15f, 0.55f, 16, 0xFFD8B878u);
  /* Two monumental crossing vaulted arches landing directly on opposite column capitals */
  for (i = 0; i < 2; ++i) {
    ObsMesh arch_tmp;
    float arch_yaw = (OBS_PI / 8.0f) + (float)i * OBS_HALF_PI;
    uint32_t base_v, k;
    obs_mesh_init(&arch_tmp);
    obs_mesh_append_vaulted_arch(&arch_tmp, obs_vec3(0.0f, 11.0f, 0.0f),
                                 13.75f, 14.95f, 0.85f, 10, 0xFFE6C88Au);
    obs_mesh_transform(&arch_tmp, obs_mat4_rotate_y(arch_yaw));
    base_v = st->mesh_arches.vert_count;
    for (k = 0u; k < arch_tmp.vert_count; ++k) {
      ObsVertex* v = &arch_tmp.verts[k];
      obs_mesh_push_vert(&st->mesh_arches, v->pos, v->normal, v->u, v->v, v->color);
    }
    for (k = 0u; k < arch_tmp.index_count; k += 3u) {
      obs_mesh_push_tri(&st->mesh_arches,
                        base_v + arch_tmp.indices[k],
                        base_v + arch_tmp.indices[k + 1u],
                        base_v + arch_tmp.indices[k + 2u]);
    }
    obs_mesh_free(&arch_tmp);
  }
  /* Two brass cantilever gantry brackets bolted to opposite columns to suspend the pendulums */
  {
    int p;
    for (p = 0; p < 2; ++p) {
      float ang = (p == 0) ? (OBS_PI / 8.0f) : (OBS_PI + OBS_PI / 8.0f);
      float ca = obs_cosf(ang), sa = obs_sinf(ang);
      ObsMesh arm;
      uint32_t base_v, k;
      obs_mesh_init(&arm);
      obs_mesh_append_box(&arm, obs_vec3(12.2f, 9.6f, 0.0f), 4.6f, 0.28f, 0.28f, 0xFFE4C88Au);
      obs_mesh_append_box(&arm, obs_vec3(13.2f, 8.8f, 0.0f), 2.4f, 0.22f, 0.22f, 0xFFCFA868u);
      obs_mesh_transform(&arm, obs_mat4_rotate_y(-ang));
      (void)ca; (void)sa;
      base_v = st->mesh_arches.vert_count;
      for (k = 0u; k < arm.vert_count; ++k) {
        ObsVertex* v = &arm.verts[k];
        obs_mesh_push_vert(&st->mesh_arches, v->pos, v->normal, v->u, v->v, v->color);
      }
      for (k = 0u; k < arm.index_count; k += 3u) {
        obs_mesh_push_tri(&st->mesh_arches,
                          base_v + arm.indices[k],
                          base_v + arm.indices[k + 1u],
                          base_v + arm.indices[k + 2u]);
      }
      obs_mesh_free(&arm);
    }
  }
  /* Two brass floor stands anchoring the diagonal filigree lattice panels */
  {
    static const float kStandSign[2] = { -1.0f, 1.0f };
    int s;
    for (s = 0; s < 2; ++s) {
      float sx = kStandSign[s] * 7.8f;
      float sz = kStandSign[s] * 7.8f;
      obs_mesh_append_box(&st->mesh_arches, obs_vec3(sx, 0.18f, sz), 2.4f, 0.36f, 0.75f, 0xFFD8B878u);
      obs_mesh_append_box(&st->mesh_arches, obs_vec3(sx - 0.95f, 1.75f, sz + 0.95f), 0.18f, 3.2f, 0.18f, 0xFFE6C88Au);
      obs_mesh_append_box(&st->mesh_arches, obs_vec3(sx + 0.95f, 1.75f, sz - 0.95f), 0.18f, 3.2f, 0.18f, 0xFFE6C88Au);
    }
  }

  /* 5. Central Obsidian & Brass Orrery Pedestal + Horizontal Gear Drive Axle */
  obs_mesh_append_chamfered_pillar(&st->mesh_pedestal, obs_vec3(0.0f, 0.0f, 0.0f),
                                   2.1f, 0.75f, 0.45f, 0xFFE0D0B8u);
  obs_mesh_append_chamfered_pillar(&st->mesh_pedestal, obs_vec3(0.0f, 0.75f, 0.0f),
                                   0.45f, 1.10f, 0.10f, 0xFFD8BA80u);
  /* Horizontal brass axle & stanchions grounding the two flanking vertical gears */
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(0.0f, 1.55f, 0.0f),
                      7.3f, 0.24f, 0.24f, 0xFFE4C88Au);
  obs_mesh_append_box(&st->mesh_arches, obs_vec3(-2.65f, 0.85f, 0.0f),
                      0.26f, 1.70f, 0.32f, 0xFFD8BA80u);
  obs_mesh_append_box(&st->mesh_arches, obs_vec3( 2.65f, 0.85f, 0.0f),
                      0.26f, 1.70f, 0.32f, 0xFFD8BA80u);

  /* 6. Three Giant Concentric Chrome Astrolabe Rings (strictly nested 3D spherical clearances)
   *    - Sun core:   r <= 0.84f
   *    - Inner ring: r = 1.20..1.46f (max 3D r = 1.463f)
   *    - Mid ring:   r = 1.85..2.15f (max 3D r = 2.153f)
   *    - Outer ring: r = 2.55..2.90f (max 3D r = 2.903f, y_min = 5.20 - 2.91 = 2.29f) */
  obs_mesh_append_astrolabe_ring(&st->mesh_ring_outer, obs_vec3(0, 0, 0),
                                 2.55f, 2.90f, 0.28f, ring_s1, 0xFFE8EEFFu);
  obs_mesh_append_astrolabe_ring(&st->mesh_ring_mid, obs_vec3(0, 0, 0),
                                 1.85f, 2.15f, 0.22f, ring_s2, 0xFFF2E6D0u);
  obs_mesh_append_astrolabe_ring(&st->mesh_ring_inner, obs_vec3(0, 0, 0),
                                 1.20f, 1.46f, 0.18f, ring_s3, 0xFFDCE8FFu);

  /* 7. Sculpted Brass Gear Wheels & Hollow Chromakey Filigree Lattice Discs */
  obs_mesh_append_gear(&st->mesh_gear_main, obs_vec3(0, 0, 0),
                       0.45f, 1.05f, 0.20f, 0.22f, 6, 0xFFF2D082u);
  obs_mesh_append_gear(&st->mesh_gear_sub, obs_vec3(0, 0, 0),
                       0.32f, 0.75f, 0.16f, 0.18f, 6, 0xFFD8B874u);

  /* Double-sided hollow filigree disc (chromakey magenta holes) */
  obs_mesh_append_quad_billboard(&st->mesh_filigree_disc, obs_vec3(0, 0, 0),
                                 obs_vec3(1, 0, 0), obs_vec3(0, 1, 0),
                                 2.6f, 2.6f, 0xFFFFFFFFu);

  /* 8. Counter-Weighted Pendulum (pivots around local origin) */
  obs_mesh_append_box(&st->mesh_pendulum, obs_vec3(0.0f, -1.6f, 0.0f),
                      0.14f, 3.2f, 0.14f, 0xFFE4C88Au);
  obs_mesh_append_crystal(&st->mesh_pendulum, obs_vec3(0.0f, -3.35f, 0.0f),
                          0.52f, 0.72f, 6, 0xFFE8F0FFu);

  /* 9. Glowing Amber Sun Core & Faceted Planetoid */
  obs_mesh_append_crystal(&st->mesh_sun, obs_vec3(0, 0, 0),
                          0.72f, 0.84f, 8, 0xFFFFFFFFu);
  obs_mesh_append_crystal(&st->mesh_planet, obs_vec3(0, 0, 0),
                          0.38f, 0.44f, 6, 0xFFFFFFFFu);

  /* 10. Volumetric Golden Light Shafts descending from Dome Oculus */
  for (i = 0; i < 6; ++i) {
    float ang = (float)i * (OBS_PI / 3.0f);
    float ca = obs_cosf(ang);
    float sa = obs_sinf(ang);
    float top_r = 2.2f;
    float bot_r = 6.8f;
    ObsVec3 n = obs_vec3(-sa, 0.0f, ca);
    uint32_t c_top = 0x58FFE090u;
    uint32_t c_bot = 0x06FFA838u;
    uint32_t v0 = obs_mesh_push_vert(&st->mesh_shafts, obs_vec3(-ca * top_r, 17.0f, -sa * top_r), n, 0.0f, 0.0f, c_top);
    uint32_t v1 = obs_mesh_push_vert(&st->mesh_shafts, obs_vec3( ca * top_r, 17.0f,  sa * top_r), n, 1.0f, 0.0f, c_top);
    uint32_t v2 = obs_mesh_push_vert(&st->mesh_shafts, obs_vec3( ca * bot_r,  0.2f,  sa * bot_r), n, 1.0f, 1.0f, c_bot);
    uint32_t v3 = obs_mesh_push_vert(&st->mesh_shafts, obs_vec3(-ca * bot_r,  0.2f, -sa * bot_r), n, 0.0f, 1.0f, c_bot);
    obs_mesh_push_quad(&st->mesh_shafts, v0, v1, v2, v3);
  }

  /* 11. Atmospheric Dust Halo (uses GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR) */
  for (i = 0; i < 2; ++i) {
    float ang = (float)i * OBS_HALF_PI + 0.4f;
    ObsVec3 right = obs_vec3(obs_cosf(ang), 0.0f, obs_sinf(ang));
    obs_mesh_append_quad_billboard(&st->mesh_dust_halo,
                                   obs_vec3(0.0f, ORR_SUN_Y, 0.0f),
                                   right, obs_vec3(0.0f, 1.0f, 0.0f),
                                   9.5f, 5.5f, 0x38D8A850u);
  }
}

static void orr_free_meshes(OrrState* st) {
  obs_mesh_free(&st->mesh_dome);
  obs_mesh_free(&st->mesh_floor);
  obs_mesh_free(&st->mesh_runes_ring);
  obs_mesh_free(&st->mesh_columns);
  obs_mesh_free(&st->mesh_arches);
  obs_mesh_free(&st->mesh_pedestal);
  obs_mesh_free(&st->mesh_ring_outer);
  obs_mesh_free(&st->mesh_ring_mid);
  obs_mesh_free(&st->mesh_ring_inner);
  obs_mesh_free(&st->mesh_gear_main);
  obs_mesh_free(&st->mesh_gear_sub);
  obs_mesh_free(&st->mesh_filigree_disc);
  obs_mesh_free(&st->mesh_pendulum);
  obs_mesh_free(&st->mesh_sun);
  obs_mesh_free(&st->mesh_planet);
  obs_mesh_free(&st->mesh_shafts);
  obs_mesh_free(&st->mesh_dust_halo);
}

/* =========================================================================
 * Software Vertex Transform, Lighting, Near-Plane Clipping & Glide 2.x Draw
 * ========================================================================= */

typedef enum OrrUv1Mode {
  ORR_UV1_NONE = 0,
  ORR_UV1_SPHERE_ENV = 1,
  ORR_UV1_FLOOR_LIGHTMAP = 2
} OrrUv1Mode;

static void orr_apply_filter_mode(OrrState* st, GrChipID_t tmu, int has_mips) {
  if (!has_mips) {
    grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
    grTexMipMapMode(tmu, GR_MIPMAP_DISABLE, FXFALSE);
    grTexLodBiasValue(tmu, 0.0f);
    return;
  }
  switch (st->filter_mode) {
    case ORR_FILTER_TRILINEAR:
    case ORR_FILTER_LOD_BANDS:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(tmu, GR_MIPMAP_NEAREST, FXTRUE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
    case ORR_FILTER_BILINEAR:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(tmu, GR_MIPMAP_NEAREST, FXFALSE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
    case ORR_FILTER_POINT:
    default:
      grTexFilterMode(tmu, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
      grTexMipMapMode(tmu, GR_MIPMAP_DISABLE, FXFALSE);
      grTexLodBiasValue(tmu, 0.0f);
      break;
  }
}

static void orr_emit_clip_vertex(const ObsClipVertex* cv, float fov_y,
                                 float sw, float sh, int use_uv1,
                                 GrVertex* out) {
  float sx, sy, oow;
  obs_project_view_point(cv->pos, fov_y, sw, sh, &sx, &sy, &oow);
  out->x = sx;
  out->y = sy;
  out->z = 0.0f;
  out->ooz = 65535.0f * oow;
  out->oow = oow;
  out->r = obs_clampf(cv->r, 0.0f, 255.0f);
  out->g = obs_clampf(cv->g, 0.0f, 255.0f);
  out->b = obs_clampf(cv->b, 0.0f, 255.0f);
  out->a = obs_clampf(cv->a, 0.0f, 255.0f);

  out->tmuvtx[0].sow = cv->u0 * 256.0f * oow;
  out->tmuvtx[0].tow = cv->v0 * 256.0f * oow;
  out->tmuvtx[0].oow = oow;

  if (use_uv1) {
    out->tmuvtx[1].sow = cv->u1 * 256.0f * oow;
    out->tmuvtx[1].tow = cv->v1 * 256.0f * oow;
    out->tmuvtx[1].oow = oow;
  }
}

static int orr_draw_mesh(const OrrState* st, const ObsMesh* mesh,
                         ObsMat4 model, ObsMat4 view, const ObsCamera* cam,
                         int lit, int cull_back, OrrUv1Mode uv1_mode,
                         int swap_uv1_to_tmu0, float lm_scroll_x,
                         float lm_scroll_z, float emissive_boost) {
  ObsMat4 mv = obs_mat4_mul(view, model);
  ObsVec3 light_w = obs_vec3(0.0f, ORR_SUN_Y, 0.0f);
  ObsVec3 rim_dir = obs_vec3_normalize(obs_vec3(-0.55f, 0.65f, -0.52f));
  float sw = (float)((st->vp_w > 0) ? st->vp_w : st->screen_w);
  float sh = (float)((st->vp_h > 0) ? st->vp_h : st->screen_h);
  float ox = (float)st->vp_x;
  float oy = (float)st->vp_y;
  int drawn_tris = 0;
  uint32_t t;
  uint32_t tri_count;

  if (!mesh || mesh->index_count < 3u) return 0;
  tri_count = mesh->index_count / 3u;

  for (t = 0u; t < tri_count; ++t) {
    ObsClipVertex in_tri[3];
    ObsClipVertex out_tris[OBS_FRUSTUM_MAX_TRIS][3];
    int k, n_clipped, ci;

    for (k = 0; k < 3; ++k) {
      const ObsVertex* src = &mesh->verts[mesh->indices[t * 3u + (uint32_t)k]];
      ObsVec3 wp = obs_mat4_transform_point(model, src->pos);
      ObsVec3 wn = obs_vec3_normalize(obs_mat4_transform_dir(model, src->normal));
      ObsVec3 vp = obs_mat4_transform_point(mv, src->pos);
      ObsVec3 vn = obs_vec3_normalize(obs_mat4_transform_dir(mv, src->normal));

      float cr = (float)obs_argb_r(src->color);
      float cg = (float)obs_argb_g(src->color);
      float cb = (float)obs_argb_b(src->color);
      float ca = (float)obs_argb_a(src->color);

      if (lit) {
        /* Warm central amber sun point light + cool indigo dome rim light */
        ObsVec3 to_l = obs_vec3_sub(light_w, wp);
        float dist = obs_vec3_len(to_l);
        ObsVec3 ldir = (dist > OBS_EPSILON) ? obs_vec3_scale(to_l, 1.0f / dist)
                                            : obs_vec3(0.0f, 1.0f, 0.0f);
        float atten = 1.0f / (1.0f + 0.0085f * dist * dist);
        float ndl = obs_maxf(0.0f, obs_vec3_dot(wn, ldir));
        float rim = obs_maxf(0.0f, obs_vec3_dot(wn, rim_dir));
        float lr = 0.24f + emissive_boost + 1.05f * ndl * atten + 0.14f * rim;
        float lg = 0.22f + emissive_boost + 0.80f * ndl * atten + 0.18f * rim;
        float lb = 0.28f + emissive_boost + 0.42f * ndl * atten + 0.36f * rim;
        cr = obs_clampf(cr * lr, 0.0f, 255.0f);
        cg = obs_clampf(cg * lg, 0.0f, 255.0f);
        cb = obs_clampf(cb * lb, 0.0f, 255.0f);
      }

      in_tri[k].pos    = vp;
      in_tri[k].normal = vn;
      in_tri[k].u0     = src->u;
      in_tri[k].v0     = src->v;
      in_tri[k].u1     = src->u;
      in_tri[k].v1     = src->v;

      if (uv1_mode == ORR_UV1_SPHERE_ENV) {
        /* Spherical chrome environment mapping: s = 0.5 + 0.5*nx, t = 0.5 - 0.5*ny */
        in_tri[k].u1 = obs_clampf(0.5f + 0.5f * vn.x, 0.02f, 0.98f);
        in_tri[k].v1 = obs_clampf(0.5f - 0.5f * vn.y, 0.02f, 0.98f);
      } else if (uv1_mode == ORR_UV1_FLOOR_LIGHTMAP) {
        /* Scrolling planetary lightmap projected across the observatory floor */
        in_tri[k].u1 = 0.5f + (wp.x - lm_scroll_x) * 0.055f;
        in_tri[k].v1 = 0.5f + (wp.z - lm_scroll_z) * 0.055f;
      }

      if (swap_uv1_to_tmu0) {
        in_tri[k].u0 = in_tri[k].u1;
        in_tri[k].v0 = in_tri[k].v1;
      }

      in_tri[k].r   = cr;
      in_tri[k].g   = cg;
      in_tri[k].b   = cb;
      in_tri[k].a   = ca;
      in_tri[k].fog = 0.0f;
    }

    n_clipped = obs_clip_tri_frustum(in_tri, cam->fov_y_rad, sw / sh, cam->z_near, out_tris);
    for (ci = 0; ci < n_clipped; ++ci) {
      GrVertex gv[3];
      int use_uv1 = (!swap_uv1_to_tmu0 && uv1_mode != ORR_UV1_NONE && st->use_dual_tmu);
      orr_emit_clip_vertex(&out_tris[ci][0], cam->fov_y_rad, sw, sh, use_uv1, &gv[0]);
      orr_emit_clip_vertex(&out_tris[ci][1], cam->fov_y_rad, sw, sh, use_uv1, &gv[1]);
      orr_emit_clip_vertex(&out_tris[ci][2], cam->fov_y_rad, sw, sh, use_uv1, &gv[2]);

      if (cull_back) {
        /* Screen-space signed area backface cull (upper-left origin) */
        float area = (gv[1].x - gv[0].x) * (gv[2].y - gv[0].y) -
                     (gv[2].x - gv[0].x) * (gv[1].y - gv[0].y);
        if (area >= 0.0f) continue;
      }

      /* Reject triangles completely outside current viewport bounds */
      if ((gv[0].x < -4.0f && gv[1].x < -4.0f && gv[2].x < -4.0f) ||
          (gv[0].x > sw + 4.0f && gv[1].x > sw + 4.0f && gv[2].x > sw + 4.0f) ||
          (gv[0].y < -4.0f && gv[1].y < -4.0f && gv[2].y < -4.0f) ||
          (gv[0].y > sh + 4.0f && gv[1].y > sh + 4.0f && gv[2].y > sh + 4.0f)) {
        continue;
      }

      gv[0].x += ox; gv[0].y += oy;
      gv[1].x += ox; gv[1].y += oy;
      gv[2].x += ox; gv[2].y += oy;

      grDrawTriangle(&gv[0], &gv[1], &gv[2]);
      ++drawn_tris;
    }
  }
  return drawn_tris;
}

/* =========================================================================
 * Dual-TMU / 1-TMU 2-Pass Helpers
 * ========================================================================= */

static void orr_set_1tmu_opaque(OrrState* st, const OrrTexSlot* slot, int has_mips) {
  if (G2_HAS_OPTIONAL_FUNC(grHints)) {
    grHints(GR_HINT_STWHINT, 0);
  }
  grTexSource(GR_TMU0, slot->addr, GR_MIPMAPLEVELMASK_BOTH, (GrTexInfo*)&slot->info);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
  orr_apply_filter_mode(st, GR_TMU0, has_mips);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grDepthMask(FXTRUE);
  grDepthBufferFunction(GR_CMP_LESS);
}

static int orr_draw_chrome_mesh(OrrState* st, const ObsMesh* mesh,
                                const OrrTexSlot* base_tex, int base_has_mips,
                                ObsMat4 model, ObsMat4 view, const ObsCamera* cam,
                                float emissive) {
  int tris = 0;
  if (st->use_dual_tmu) {
    /* Single-pass Dual-TMU: TMU0 = base texture, TMU1 = spherical chrome envmap */
    if (G2_HAS_OPTIONAL_FUNC(grHints)) {
      grHints(GR_HINT_STWHINT, GR_STWHINT_ST_DIFF_TMU1);
    }
    grTexSource(GR_TMU0, base_tex->addr, GR_MIPMAPLEVELMASK_BOTH, (GrTexInfo*)&base_tex->info);
    grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
    orr_apply_filter_mode(st, GR_TMU0, base_has_mips);

    grTexSource(GR_TMU1, st->tex_tmu1_chrome.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_tmu1_chrome.info);
    grTexClampMode(GR_TMU1, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    grTexFilterMode(GR_TMU1, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
    grTexMipMapMode(GR_TMU1, GR_MIPMAP_DISABLE, FXFALSE);

    grTexCombine(GR_TMU1,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
    grTexCombine(GR_TMU0,
                 GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE,
                 GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                 FXFALSE, FXFALSE);
    grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
    grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_NONE, FXFALSE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    grDepthMask(FXTRUE);
    grDepthBufferFunction(GR_CMP_LESS);

    tris += orr_draw_mesh(st, mesh, model, view, cam, 1, 0,
                          ORR_UV1_SPHERE_ENV, 0, 0.0f, 0.0f, emissive);
  } else {
    /* 1-TMU 2-pass fallback: Pass 1 base opaque, Pass 2 additive chrome reflection */
    orr_set_1tmu_opaque(st, base_tex, base_has_mips);
    tris += orr_draw_mesh(st, mesh, model, view, cam, 1, 0,
                          ORR_UV1_NONE, 0, 0.0f, 0.0f, emissive);

    grTexSource(GR_TMU0, st->tex_tmu0_chrome.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_tmu0_chrome.info);
    grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
    grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
    grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
    grDepthMask(FXFALSE);
    grDepthBufferFunction(GR_CMP_LEQUAL);
    if (st->fog_enabled) {
      grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
    }

    tris += orr_draw_mesh(st, mesh, model, view, cam, 1, 0,
                          ORR_UV1_SPHERE_ENV, 1, 0.0f, 0.0f, emissive);

    if (st->fog_enabled) {
      grFogMode(GR_FOG_WITH_TABLE);
    }
    grDepthMask(FXTRUE);
    grDepthBufferFunction(GR_CMP_LESS);
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  }
  return tris;
}

/* =========================================================================
 * LFB Readback Occlusion Probe & Telemetry HUD + Orbital Phase Minimap
 * ========================================================================= */

/* Probes the backbuffer at the projected screen coordinate of the central sun
 * via GR_LFB_READ_ONLY to detect occlusion by astrolabe rings & gears. */
static float orr_probe_sun_occlusion(const OrrState* st, ObsMat4 view,
                                     const ObsCamera* cam,
                                     float* out_sx, float* out_sy) {
  ObsVec3 vp = obs_mat4_transform_point(view, obs_vec3(0.0f, ORR_SUN_Y, 0.0f));
  float sx, sy, oow;
  GrLfbInfo_t info;
  int cx, cy, dx, dy;
  int warm_hits = 0;
  int total = 0;

  if (vp.z <= cam->z_near) {
    if (out_sx) *out_sx = -100.0f;
    if (out_sy) *out_sy = -100.0f;
    return 0.0f;
  }

  obs_project_view_point(vp, cam->fov_y_rad, (float)st->screen_w, (float)st->screen_h,
                         &sx, &sy, &oow);
  if (out_sx) *out_sx = sx;
  if (out_sy) *out_sy = sy;

  cx = (int)(sx + 0.5f);
  cy = (int)(sy + 0.5f);
  if (cx < 4 || cy < 4 || cx >= st->screen_w - 4 || cy >= st->screen_h - 4) {
    return 0.0f;
  }

  info.size = (int)sizeof(GrLfbInfo_t);
  if (!grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_ANY, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    return 0.5f;
  }

  if (info.lfbPtr) {
    for (dy = -2; dy <= 2; ++dy) {
      const uint16_t* row = (const uint16_t*)((const uint8_t*)info.lfbPtr +
                                              (size_t)(cy + dy) * (size_t)info.strideInBytes);
      for (dx = -2; dx <= 2; ++dx) {
        uint16_t px = row[cx + dx];
        uint32_t r = ((px >> 11) & 0x1Fu) << 3;
        uint32_t g = ((px >> 5)  & 0x3Fu) << 2;
        uint32_t b = ( px        & 0x1Fu) << 3;
        /* Central amber sun pixels are bright warm gold/amber (high R, R > B + 60) */
        if (r >= 150u && g >= 60u && r > b + 55u) {
          ++warm_hits;
        }
        ++total;
      }
    }
  }

  grLfbUnlock(GR_LFB_READ_ONLY, GR_BUFFER_BACKBUFFER);
  return (total > 0) ? ((float)warm_hits / (float)total) : 0.0f;
}

/* Draw additive sun corona billboard modulated by LFB occlusion visibility */
static int orr_draw_sun_corona(OrrState* st, const ObsCamera* cam,
                               ObsMat4 view, float visibility) {
  ObsMesh quad;
  ObsVec3 sun_p = obs_vec3(0.0f, ORR_SUN_Y, 0.0f);
  ObsVec3 to_cam = obs_vec3_normalize(obs_vec3_sub(cam->pos, sun_p));
  ObsVec3 right = obs_vec3_normalize(obs_vec3_cross(cam->up, to_cam));
  ObsVec3 up = obs_vec3_cross(to_cam, right);
  float size = 2.6f + 2.4f * visibility;
  uint32_t alpha = obs_clamp_u8((int)(visibility * 215.0f));
  uint32_t col = obs_argb(alpha, 255u, 198u, 78u);
  int tris;

  if (visibility < 0.04f) return 0;

  obs_mesh_init(&quad);
  obs_mesh_append_quad_billboard(&quad, sun_p, right, up, size, size, col);

  if (G2_HAS_OPTIONAL_FUNC(grHints)) {
    grHints(GR_HINT_STWHINT, 0);
  }
  grTexSource(GR_TMU0, st->tex_corona.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_corona.info);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
  grDepthMask(FXFALSE);
  grDepthBufferFunction(GR_CMP_ALWAYS);
  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
  }

  tris = orr_draw_mesh(st, &quad, obs_mat4_identity(), view, cam, 0, 0,
                       ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);

  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE);
  }
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  obs_mesh_free(&quad);
  return tris;
}

static void orr_draw_lfb_hud(const OrrState* st, const ObsCamera* cam) {
  static const char* kCamNames[ORR_NUM_CAMERAS] = {
    "ORBIT", "WALKWAY", "ORRERY", "DOME"
  };
  static const char* kFilterNames[ORR_NUM_FILTERS] = {
    "TRILINEAR", "BILINEAR", "POINT", "LOD-BAND"
  };
  GrLfbInfo_t info;
  ObsLfbSurface surf;
  char line[96];

  if (!st->hud_enabled) return;

  info.size = (int)sizeof(GrLfbInfo_t);
  if (!grLfbLock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER,
                 GR_LFBWRITEMODE_565, GR_ORIGIN_UPPER_LEFT, FXFALSE, &info)) {
    return;
  }

  surf.lfb_ptr      = info.lfbPtr;
  surf.stride_bytes = info.strideInBytes;
  surf.width        = st->screen_w;
  surf.height       = st->screen_h;

  /* Top-left title & telemetry box */
  obs_lfb_rect(&surf, 8, 8, 308, 74, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(&surf, 8, 8, 308, 74, OBS_COL565_AMBER, 0);
  obs_lfb_text(&surf, 14, 13, "CH.II: BRASS & CHROME ORRERY", OBS_COL565_GOLD, 1);

  snprintf(line, sizeof(line), "FPS:%4.0f  TRIS:%4d  TMU:%s",
           st->fps_smooth, st->last_tris,
           st->use_dual_tmu ? "2-TMU" : "1-TMU 2P");
  obs_lfb_text(&surf, 14, 26, line, OBS_COL565_CHROME, 1);

  snprintf(line, sizeof(line), "FLT:%-9s FOG:%s CAM:%s",
           kFilterNames[st->filter_mode % ORR_NUM_FILTERS],
           st->fog_enabled ? "ON " : "OFF",
           kCamNames[st->cam_mode % ORR_NUM_CAMERAS]);
  obs_lfb_text(&surf, 14, 38, line, OBS_COL565_CYAN, 1);

  snprintf(line, sizeof(line), "DTL:%s PIP:%s SUN:%3d%%",
           st->detail_enabled ? "ON " : "OFF",
           st->pip_enabled ? "ON " : "OFF",
           (int)(st->sun_visibility * 100.0f + 0.5f));
  obs_lfb_text(&surf, 14, 50, line, OBS_COL565_AMBER, 1);

  snprintf(line, sizeof(line), "MIRROR FLOOR + CLIPWIN  T0:%luK T1:%luK",
           (unsigned long)(st->tmu0_used_bytes / 1024u),
           (unsigned long)(st->tmu1_used_bytes / 1024u));
  obs_lfb_text(&surf, 14, 62, line, OBS_COL565_DIM, 1);

  /* Top-right crisp orbital phase diagram minimap */
  {
    int mw = 88;
    int mh = 88;
    int mx = st->screen_w - mw - 10;
    int my = 8;
    float cam_yaw = obs_atan2f(cam->target.x - cam->pos.x,
                               cam->target.z - cam->pos.z);
    int cx = mx + mw / 2;
    int cy = my + mh / 2;
    int ring_r;

    obs_lfb_minimap(&surf, mx, my, mw, mh,
                    cam->pos.x, cam->pos.z, cam_yaw, 18.0f,
                    st->planet_xz, ORR_NUM_PLANETS,
                    OBS_COL565_AMBER, OBS_COL565_CYAN, OBS_COL565_GOLD);

    /* Draw concentric orbital phase rings & central sun dot */
    for (ring_r = 12; ring_r <= 32; ring_r += 10) {
      int step;
      for (step = 0; step < 24; ++step) {
        float a = (float)step * OBS_TWO_PI / 24.0f;
        int px = cx + (int)(obs_cosf(a) * (float)ring_r);
        int py = cy + (int)(obs_sinf(a) * (float)ring_r);
        obs_lfb_plot(&surf, px, py, OBS_COL565_DIM);
      }
    }
    obs_lfb_rect(&surf, cx - 2, cy - 2, 5, 5, OBS_COL565_AMBER, 1);
    obs_lfb_text(&surf, mx + 6, my + mh + 3, "ORBIT PHASE", OBS_COL565_GOLD, 1);
  }

  /* Bottom-right brass telescope bezel around grClipWindow PiP inset */
  if (st->pip_enabled && st->screen_w >= 640) {
    int pw = 164;
    int ph = 116;
    int px = st->screen_w - pw - 10;
    int py = st->screen_h - ph - 32;
    int cx = px + pw / 2;
    int cy = py + ph / 2;
    obs_lfb_rect(&surf, px - 2, py - 2, pw + 4, ph + 4, OBS_COL565_AMBER, 0);
    obs_lfb_rect(&surf, px - 1, py - 1, pw + 2, ph + 2, OBS_COL565_GOLD, 0);
    /* Subtle telescope crosshair reticle */
    obs_lfb_line(&surf, cx - 10, cy, cx - 3, cy, OBS_COL565_DIM);
    obs_lfb_line(&surf, cx + 3, cy, cx + 10, cy, OBS_COL565_DIM);
    obs_lfb_line(&surf, cx, cy - 10, cx, cy - 3, OBS_COL565_DIM);
    obs_lfb_line(&surf, cx, cy + 3, cx, cy + 10, OBS_COL565_DIM);
    obs_lfb_text(&surf, px + 4, py + 4, "TELESCOPE (CLIPWIN)", OBS_COL565_GOLD, 1);
  }

  /* Bottom key legend strip */
  obs_lfb_rect(&surf, 8, st->screen_h - 20, st->screen_w - 16, 14, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(&surf, 8, st->screen_h - 20, st->screen_w - 16, 14, OBS_COL565_DIM, 0);
  obs_lfb_text(&surf, 14, st->screen_h - 16,
               "[SPC]PAU [C]CAM [F]FLT [M]FOG [T]TMU [D]TL [P]IP [G]GAM [H]HUD [Q]UIT",
               OBS_COL565_CHROME, 1);

  grLfbUnlock(GR_LFB_WRITE_ONLY, GR_BUFFER_BACKBUFFER);
}

/* =========================================================================
 * Camera Director & Per-Frame Renderer
 * ========================================================================= */

static void orr_update_camera(const OrrState* st, ObsCamera* cam) {
  float t = st->sim_time;
  cam->fov_y_rad = 56.0f * OBS_DEG2RAD;
  cam->z_near    = ORR_Z_NEAR;
  cam->z_far     = ORR_Z_FAR;
  cam->up        = obs_vec3(0.0f, 1.0f, 0.0f);

  switch (st->cam_mode) {
    case 0: /* Grand Sweeping Observatory Orbit (strictly inside column ring r=14.5) */
    default: {
      float yaw   = 0.58f + t * 0.24f;
      float pitch = 0.32f + 0.06f * obs_sinf(t * 0.35f);
      float rad   = 11.2f + 0.6f * obs_cosf(t * 0.28f);
      obs_camera_orbit(obs_vec3(0.0f, ORR_SUN_Y - 0.4f, 0.0f), rad, yaw, pitch, cam);
      break;
    }
    case 1: /* Receding Brass Walkway (unobstructed down cardinal -Z walkway) */
      cam->pos    = obs_vec3(1.0f * obs_sinf(t * 0.3f), 1.85f, -14.5f + 1.8f * obs_sinf(t * 0.2f));
      cam->target = obs_vec3(0.0f, 3.2f, 2.0f);
      break;
    case 2: /* Close-Up Orrery Astrolabe & Planets (clears Planet 2 r<=7.61 and pendulums r>=8.91) */
      obs_camera_orbit(obs_vec3(0.0f, ORR_SUN_Y, 0.0f), 8.25f,
                       1.05f + t * 0.38f, 0.18f + 0.10f * obs_sinf(t * 0.5f), cam);
      break;
    case 3: /* Vaulted YIQ_422 Dome Fresco & Volumetric Golden Shafts */
      cam->pos    = obs_vec3(8.4f * obs_cosf(t * 0.22f), 1.4f, 8.4f * obs_sinf(t * 0.22f));
      cam->target = obs_vec3(0.0f, 10.0f, 0.0f);
      break;
  }
}

static void orr_render_frame(OrrState* st) {
  ObsCamera cam;
  ObsMat4 view;
  float t = st->sim_time;
  float lm_scroll_x = obs_cosf(t * 0.45f) * 3.8f;
  float lm_scroll_z = obs_sinf(t * 0.45f) * 3.8f;
  int tris = 0;
  int i;

  orr_update_camera(st, &cam);
  view = obs_camera_view_mat(&cam);

  /* Animate P_8 molten amber palette every frame */
  obs_palette_molten_amber(st->amber_palette, t * 0.22f);
  grTexDownloadTable(GR_TMU0, GR_TEXTABLE_PALETTE, st->amber_palette);

  /* Clear backbuffer & W-buffer */
  grBufferClear(ORR_CLEAR_COLOR, 0, GR_WDEPTHVALUE_FARTHEST);

  grCullMode(GR_CULL_DISABLE);
  grDitherMode(GR_DITHER_4x4);
  grDepthBufferMode(GR_DEPTHBUFFER_WBUFFER);
  grDepthBufferFunction(GR_CMP_LESS);
  grDepthMask(FXTRUE);
  grChromakeyMode(GR_CHROMAKEY_DISABLE);
  grAlphaTestFunction(GR_CMP_ALWAYS);
  if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    grDepthBiasLevel(0);
  }

  if (st->fog_enabled) {
    grFogColorValue(ORR_FOG_COLOR);
    grFogTable(st->fog_table);
    grFogMode(GR_FOG_WITH_TABLE);
  } else {
    grFogMode(GR_FOG_DISABLE);
  }

  /* -----------------------------------------------------------------------
   * Pass 1: Vaulted Celestial Observatory Dome (GR_TEXFMT_YIQ_422 / NCC0)
   * ----------------------------------------------------------------------- */
  if (G2_HAS_OPTIONAL_FUNC(grTexNCCTable)) {
    grTexNCCTable(GR_TMU0, GR_NCCTABLE_NCC0);
  }
  orr_set_1tmu_opaque(st, &st->tex_dome_yiq, 0);
  tris += orr_draw_mesh(st, &st->mesh_dome, obs_mat4_rotate_y(t * 0.03f),
                        view, &cam, 0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);

  /* -----------------------------------------------------------------------
   * Pass 1b: Live Planar Mirror Floor Reflection (Glide 2.x Multi-Pass)
   *          Renders mirrored astrolabe, sun, orbiting planets, gears &
   *          fluted columns below y = 0 before blending the translucent floor!
   * ----------------------------------------------------------------------- */
  {
    ObsMat4 mirror_y = obs_mat4_scale(1.0f, -1.0f, 1.0f);
    ObsMat4 center = obs_mat4_translate(0.0f, ORR_SUN_Y, 0.0f);
    ObsMat4 m_outer = obs_mat4_mul(mirror_y, obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_y(t * 0.32f), obs_mat4_rotate_x(0.42f + 0.18f * obs_sinf(t * 0.4f)))));
    ObsMat4 m_mid = obs_mat4_mul(mirror_y, obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_z(t * 0.52f), obs_mat4_rotate_x(1.15f + t * 0.26f))));
    ObsMat4 m_sun = obs_mat4_mul(mirror_y, obs_mat4_mul(center, obs_mat4_rotate_y(t * 0.65f)));
    ObsMat4 m_g1 = obs_mat4_mul(mirror_y, obs_mat4_mul(obs_mat4_translate(-3.45f, 1.55f, 0.0f),
                                obs_mat4_rotate_z(t * 0.95f)));
    ObsMat4 m_g2 = obs_mat4_mul(mirror_y, obs_mat4_mul(obs_mat4_translate(3.45f, 1.55f, 0.0f),
                                obs_mat4_rotate_z(-t * 1.45f + 0.3f)));

    grDepthMask(FXFALSE);
    /* Mirrored columns & flanking gears */
    orr_set_1tmu_opaque(st, &st->tex_column_marble, 1);
    tris += orr_draw_mesh(st, &st->mesh_columns, mirror_y, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.10f);
    orr_set_1tmu_opaque(st, &st->tex_brass_floor, 1);
    tris += orr_draw_mesh(st, &st->mesh_gear_main, m_g1, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.18f);
    tris += orr_draw_mesh(st, &st->mesh_gear_sub, m_g2, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.18f);
    tris += orr_draw_mesh(st, &st->mesh_ring_outer, m_outer, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.22f);
    tris += orr_draw_mesh(st, &st->mesh_ring_mid, m_mid, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.26f);
    /* Mirrored glowing amber sun & 3 orbiting planetoids */
    orr_set_1tmu_opaque(st, &st->tex_amber_p8, 0);
    tris += orr_draw_mesh(st, &st->mesh_sun, m_sun, view, &cam,
                          0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);
    for (i = 0; i < ORR_NUM_PLANETS; ++i) {
      static const float kOrbitR[ORR_NUM_PLANETS] = { 3.85f, 5.35f, 7.05f };
      static const float kScale[ORR_NUM_PLANETS]  = { 0.82f, 1.05f, 1.28f };
      float speed = 0.85f - (float)i * 0.22f;
      float phase = (float)i * 2.094f + t * speed;
      float px    = obs_cosf(phase) * kOrbitR[i];
      float pz    = obs_sinf(phase) * kOrbitR[i];
      float py    = ORR_SUN_Y + 0.45f * obs_sinf(phase * 1.5f + (float)i);
      float sc    = kScale[i];
      ObsMat4 mp  = obs_mat4_mul(mirror_y,
          obs_mat4_mul(obs_mat4_translate(px, py, pz),
          obs_mat4_mul(obs_mat4_rotate_y(t * 1.4f + (float)i),
                       obs_mat4_scale(sc, sc, sc))));
      tris += orr_draw_mesh(st, &st->mesh_planet, mp, view, &cam,
                            0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);
    }
    grDepthMask(FXTRUE);
  }

  /* -----------------------------------------------------------------------
   * Pass 2: Semi-Transparent Polished Brass Floor & Walkways + Lightmap
   *         (Blends over Pass 1b reflection; Dual-TMU or 1-TMU 2-Pass)
   * ----------------------------------------------------------------------- */
  {
    const OrrTexSlot* floor_tex = (st->filter_mode == ORR_FILTER_LOD_BANDS)
                                      ? &st->tex_lod_debug
                                      : &st->tex_brass_floor;
    if (G2_HAS_OPTIONAL_FUNC(grTexDetailControl)) {
      if (st->detail_enabled) {
        grTexDetailControl(GR_TMU0, 2, 2, 0.72f);
      } else {
        grTexDetailControl(GR_TMU0, 0, 0, 0.0f);
      }
    }
    grConstantColorValue(0xA4FFFFFFu); /* ~64% opaque floor revealing live mirror reflections */
    if (st->use_dual_tmu) {
      if (G2_HAS_OPTIONAL_FUNC(grHints)) {
        grHints(GR_HINT_STWHINT, GR_STWHINT_ST_DIFF_TMU1);
      }
      grTexSource(GR_TMU0, floor_tex->addr, GR_MIPMAPLEVELMASK_BOTH, (GrTexInfo*)&floor_tex->info);
      grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_WRAP, GR_TEXTURECLAMP_WRAP);
      orr_apply_filter_mode(st, GR_TMU0, 1);

      grTexSource(GR_TMU1, st->tex_tmu1_lightmap.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_tmu1_lightmap.info);
      grTexClampMode(GR_TMU1, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
      grTexFilterMode(GR_TMU1, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(GR_TMU1, GR_MIPMAP_DISABLE, FXFALSE);

      /* TMU0 * (1 + TMU1) -> warm scrolling planetary lightmap over brass */
      grTexCombine(GR_TMU1,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   FXFALSE, FXFALSE);
      grTexCombine(GR_TMU0,
                   GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_LOCAL,
                   GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                   FXFALSE, FXFALSE);
      grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                     GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                           GR_BLEND_ONE, GR_BLEND_ZERO);
      grDepthMask(FXTRUE);
      grDepthBufferFunction(GR_CMP_LESS);

      tris += orr_draw_mesh(st, &st->mesh_floor, obs_mat4_identity(), view, &cam,
                            1, 0, ORR_UV1_FLOOR_LIGHTMAP, 0, lm_scroll_x, lm_scroll_z, 0.12f);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    } else {
      /* 1-TMU 2-pass fallback: Pass 1 translucent brass floor, Pass 2 dst*(1 + lightmap) */
      orr_set_1tmu_opaque(st, floor_tex, 1);
      grAlphaCombine(GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
                     GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_NONE, FXFALSE);
      grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                           GR_BLEND_ONE, GR_BLEND_ZERO);
      tris += orr_draw_mesh(st, &st->mesh_floor, obs_mat4_identity(), view, &cam,
                            1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.12f);

      grTexSource(GR_TMU0, st->tex_tmu0_lightmap.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_tmu0_lightmap.info);
      grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
      grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
      grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
      grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE);
      grDepthMask(FXFALSE);
      grDepthBufferFunction(GR_CMP_LEQUAL);
      if (st->fog_enabled) {
        grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
      }
      tris += orr_draw_mesh(st, &st->mesh_floor, obs_mat4_identity(), view, &cam,
                            1, 0, ORR_UV1_FLOOR_LIGHTMAP, 1, lm_scroll_x, lm_scroll_z, 0.12f);
      if (st->fog_enabled) {
        grFogMode(GR_FOG_WITH_TABLE);
      }
      grDepthMask(FXTRUE);
      grDepthBufferFunction(GR_CMP_LESS);
      grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    }
    if (G2_HAS_OPTIONAL_FUNC(grTexDetailControl)) {
      grTexDetailControl(GR_TMU0, 0, 0, 0.0f);
    }
  }

  /* -----------------------------------------------------------------------
   * Pass 3: Coplanar Engraved Degree Markings & Alchemical Runes Floor Ring
   *         (grDepthBiasLevel(-24) inlaid flush at y = 0.0f, smooth ARGB4444)
   * ----------------------------------------------------------------------- */
  orr_set_1tmu_opaque(st, &st->tex_runes, 1);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE_MINUS_SRC_ALPHA,
                       GR_BLEND_ONE, GR_BLEND_ZERO);
  grDepthMask(FXFALSE);
  if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    grDepthBiasLevel(-24);
  }
  tris += orr_draw_mesh(st, &st->mesh_runes_ring, obs_mat4_rotate_y(t * 0.08f),
                        view, &cam, 0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);
  if (G2_HAS_OPTIONAL_FUNC(grDepthBiasLevel)) {
    grDepthBiasLevel(0);
  }
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grDepthMask(FXTRUE);

  /* -----------------------------------------------------------------------
   * Pass 4: Fluted Columns, Vaulted Cathedral Arches & Central Pedestal
   * ----------------------------------------------------------------------- */
  orr_set_1tmu_opaque(st, &st->tex_column_marble, 1);
  tris += orr_draw_mesh(st, &st->mesh_columns, obs_mat4_identity(),
                        view, &cam, 1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.05f);
  tris += orr_draw_mesh(st, &st->mesh_pedestal, obs_mat4_identity(),
                        view, &cam, 1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.08f);

  orr_set_1tmu_opaque(st, &st->tex_brass_floor, 1);
  tris += orr_draw_mesh(st, &st->mesh_arches, obs_mat4_identity(),
                        view, &cam, 1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.08f);

  /* -----------------------------------------------------------------------
   * Pass 5: Giant Concentric Chrome Astrolabe Rings (Dual-TMU Chrome Envmap)
   * ----------------------------------------------------------------------- */
  {
    ObsMat4 center = obs_mat4_translate(0.0f, ORR_SUN_Y, 0.0f);
    ObsMat4 m_outer = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_y(t * 0.32f), obs_mat4_rotate_x(0.42f + 0.18f * obs_sinf(t * 0.4f))));
    ObsMat4 m_mid = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_z(t * 0.52f), obs_mat4_rotate_x(1.15f + t * 0.26f)));
    ObsMat4 m_inner = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_y(-t * 0.78f), obs_mat4_rotate_z(0.85f + t * 0.40f)));

    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_outer, &st->tex_brass_floor, 1,
                                 m_outer, view, &cam, 0.10f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_mid, &st->tex_brass_floor, 1,
                                 m_mid, view, &cam, 0.14f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_inner, &st->tex_brass_floor, 1,
                                 m_inner, view, &cam, 0.18f);
  }

  /* -----------------------------------------------------------------------
   * Pass 6: Sculpted Interlocking Gears & Counter-Weighted Pendulums
   *         (strictly clear of pedestal, astrolabe, planets, filigree & columns)
   * ----------------------------------------------------------------------- */
  {
    ObsMat4 m_g1 = obs_mat4_mul(obs_mat4_translate(-3.45f, 1.55f, 0.0f),
                                obs_mat4_rotate_z(t * 0.95f));
    ObsMat4 m_g2 = obs_mat4_mul(obs_mat4_translate(3.45f, 1.55f, 0.0f),
                                obs_mat4_rotate_z(-t * 1.45f + 0.3f));
    float swing = 0.38f * obs_sinf(t * 1.35f);
    float pa = OBS_PI / 8.0f;
    float p_r = 10.2f;
    ObsMat4 m_p1 = obs_mat4_mul(obs_mat4_translate( obs_cosf(pa) * p_r, 9.55f,  obs_sinf(pa) * p_r),
                                obs_mat4_mul(obs_mat4_rotate_y(-pa), obs_mat4_rotate_x(swing)));
    ObsMat4 m_p2 = obs_mat4_mul(obs_mat4_translate(-obs_cosf(pa) * p_r, 9.55f, -obs_sinf(pa) * p_r),
                                obs_mat4_mul(obs_mat4_rotate_y(-pa), obs_mat4_rotate_x(-swing)));

    orr_set_1tmu_opaque(st, &st->tex_brass_floor, 1);
    tris += orr_draw_mesh(st, &st->mesh_gear_main, m_g1, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.10f);
    tris += orr_draw_mesh(st, &st->mesh_gear_sub, m_g2, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.10f);

    tris += orr_draw_chrome_mesh(st, &st->mesh_pendulum, &st->tex_brass_floor, 1,
                                 m_p1, view, &cam, 0.12f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_pendulum, &st->tex_brass_floor, 1,
                                 m_p2, view, &cam, 0.12f);
  }

  /* -----------------------------------------------------------------------
   * Pass 7: Hollow Filigree Gear Spokes & Astrolabe Lattice Cutouts
   *         (grChromakeyMode / grChromakeyValue 0xFFFF00FF)
   * ----------------------------------------------------------------------- */
  orr_set_1tmu_opaque(st, &st->tex_filigree, 0);
  /* Point sampling prevents magenta fringe around chromakey hole boundaries */
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_POINT_SAMPLED, GR_TEXTUREFILTER_POINT_SAMPLED);
  grChromakeyValue(ORR_CHROMAKEY_MAGENTA);
  grChromakeyMode(GR_CHROMAKEY_ENABLE);
  {
    /* f1 sits cleanly between pedestal top (1.85) and outer astrolabe ring bottom (2.29) */
    ObsMat4 f1 = obs_mat4_mul(obs_mat4_translate(0.0f, 1.92f, 0.0f),
        obs_mat4_mul(obs_mat4_rotate_x(OBS_HALF_PI), obs_mat4_rotate_z(t * 0.55f)));
    /* f2, f3 seated cleanly inside the two grounded brass floor stands at (+/-7.8, 1.85, +/-7.8) */
    ObsMat4 f2 = obs_mat4_mul(obs_mat4_translate(-7.8f, 1.85f, -7.8f),
        obs_mat4_mul(obs_mat4_rotate_y(-0.7854f), obs_mat4_rotate_z(-t * 0.72f)));
    ObsMat4 f3 = obs_mat4_mul(obs_mat4_translate( 7.8f, 1.85f,  7.8f),
        obs_mat4_mul(obs_mat4_rotate_y(-0.7854f), obs_mat4_rotate_z( t * 0.72f)));

    tris += orr_draw_mesh(st, &st->mesh_filigree_disc, f1, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.15f);
    tris += orr_draw_mesh(st, &st->mesh_filigree_disc, f2, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.15f);
    tris += orr_draw_mesh(st, &st->mesh_filigree_disc, f3, view, &cam,
                          1, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.15f);
  }
  grChromakeyMode(GR_CHROMAKEY_DISABLE);

  /* -----------------------------------------------------------------------
   * Pass 8: Central Glowing Amber Sun & Orbiting Faceted Amber Planetoids
   *         (GR_TEXFMT_P_8 Animated Palette + Dual-TMU Chrome Specular Sheen)
   * ----------------------------------------------------------------------- */
  {
    ObsMat4 m_sun = obs_mat4_mul(obs_mat4_translate(0.0f, ORR_SUN_Y, 0.0f),
                                 obs_mat4_rotate_y(t * 0.65f));
    orr_set_1tmu_opaque(st, &st->tex_amber_p8, 0);
    tris += orr_draw_mesh(st, &st->mesh_sun, m_sun, view, &cam,
                          0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);

    for (i = 0; i < ORR_NUM_PLANETS; ++i) {
      /* Strictly non-overlapping radial bands outside outer astrolabe ring (r <= 2.91f):
       * P0: 3.85 +/- 0.36, P1: 5.35 +/- 0.46, P2: 7.05 +/- 0.56 (all y >= 4.19f) */
      static const float kOrbitR[ORR_NUM_PLANETS] = { 3.85f, 5.35f, 7.05f };
      static const float kScale[ORR_NUM_PLANETS]  = { 0.82f, 1.05f, 1.28f };
      float orbit_r = kOrbitR[i];
      float speed   = 0.85f - (float)i * 0.22f;
      float phase   = (float)i * 2.094f + t * speed;
      float px      = obs_cosf(phase) * orbit_r;
      float pz      = obs_sinf(phase) * orbit_r;
      float py      = ORR_SUN_Y + 0.45f * obs_sinf(phase * 1.5f + (float)i);
      float sc      = kScale[i];
      ObsMat4 mp = obs_mat4_mul(
          obs_mat4_translate(px, py, pz),
          obs_mat4_mul(obs_mat4_rotate_y(t * 1.4f + (float)i),
                       obs_mat4_scale(sc, sc, sc)));

      st->planet_xz[i * 2 + 0] = px;
      st->planet_xz[i * 2 + 1] = pz;

      tris += orr_draw_chrome_mesh(st, &st->mesh_planet, &st->tex_amber_p8, 0,
                                   mp, view, &cam, 0.55f);
    }
  }

  /* -----------------------------------------------------------------------
   * Pass 9: GR_LFB_READ_ONLY Occlusion Probe on Central Sun
   *         (Measures whether astrolabe rings block the sun; drives corona)
   * ----------------------------------------------------------------------- */
  {
    float raw_vis = orr_probe_sun_occlusion(st, view, &cam, NULL, NULL);
    st->sun_visibility = obs_lerpf(st->sun_visibility, raw_vis, 0.35f);
  }

  /* -----------------------------------------------------------------------
   * Pass 10: Volumetric Golden Light Shafts (GR_FOG_ADD2) +
   *          Atmospheric Dust Halo (GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR) +
   *          Occlusion-Driven Sun Corona Flare
   * ----------------------------------------------------------------------- */
  if (G2_HAS_OPTIONAL_FUNC(grHints)) {
    grHints(GR_HINT_STWHINT, 0);
  }
  grTexSource(GR_TMU0, st->tex_corona.addr, GR_MIPMAPLEVELMASK_BOTH, &st->tex_corona.info);
  grTexClampMode(GR_TMU0, GR_TEXTURECLAMP_CLAMP, GR_TEXTURECLAMP_CLAMP);
  grTexFilterMode(GR_TMU0, GR_TEXTUREFILTER_BILINEAR, GR_TEXTUREFILTER_BILINEAR);
  grTexMipMapMode(GR_TMU0, GR_MIPMAP_DISABLE, FXFALSE);
  grTexCombine(GR_TMU0,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               GR_COMBINE_FUNCTION_LOCAL, GR_COMBINE_FACTOR_NONE,
               FXFALSE, FXFALSE);
  grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grAlphaCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL,
                 GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE);
  grDepthMask(FXFALSE);
  grDepthBufferFunction(GR_CMP_LESS);

  /* 10a. Atmospheric Dust Halo: GR_FOG_MULT2 + GR_BLEND_PREFOG_COLOR when fogged */
  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE | GR_FOG_MULT2);
    grAlphaBlendFunction(GR_BLEND_PREFOG_COLOR, GR_BLEND_ONE,
                         GR_BLEND_ZERO, GR_BLEND_ONE);
  } else {
    grFogMode(GR_FOG_DISABLE);
    grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE,
                         GR_BLEND_ZERO, GR_BLEND_ONE);
  }
  tris += orr_draw_mesh(st, &st->mesh_dust_halo, obs_mat4_rotate_y(t * 0.14f),
                        view, &cam, 0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);

  /* 10b. Volumetric Golden Light Shafts: GR_FOG_ADD2 + additive SRC_ALPHA */
  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE | GR_FOG_ADD2);
  }
  grAlphaBlendFunction(GR_BLEND_SRC_ALPHA, GR_BLEND_ONE,
                       GR_BLEND_ZERO, GR_BLEND_ONE);
  tris += orr_draw_mesh(st, &st->mesh_shafts, obs_mat4_rotate_y(t * 0.05f),
                        view, &cam, 0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);

  /* 10c. Sun Corona Flare driven by GR_LFB_READ_ONLY occlusion probe */
  tris += orr_draw_sun_corona(st, &cam, view, st->sun_visibility);

  /* Restore default fog/depth/blend state */
  if (st->fog_enabled) {
    grFogMode(GR_FOG_WITH_TABLE);
  }
  grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
  grDepthMask(FXTRUE);

  /* -----------------------------------------------------------------------
   * Pass 10d: Live grClipWindow Celestial Telescope PiP Inset (Bottom-Right)
   *           Exercises hardware scissor-clipped grBufferClear + second 3D
   *           telephoto camera pass directly into a sub-viewport!
   * ----------------------------------------------------------------------- */
  if (st->pip_enabled && st->screen_w >= 640) {
    int pw = 164;
    int ph = 116;
    int px = st->screen_w - pw - 10;
    int py = st->screen_h - ph - 32;
    ObsCamera pip_cam;
    ObsMat4 pip_view;
    ObsMat4 center = obs_mat4_translate(0.0f, ORR_SUN_Y, 0.0f);
    ObsMat4 m_outer = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_y(t * 0.32f), obs_mat4_rotate_x(0.42f + 0.18f * obs_sinf(t * 0.4f))));
    ObsMat4 m_mid = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_z(t * 0.52f), obs_mat4_rotate_x(1.15f + t * 0.26f)));
    ObsMat4 m_inner = obs_mat4_mul(center,
        obs_mat4_mul(obs_mat4_rotate_y(-t * 0.78f), obs_mat4_rotate_z(0.85f + t * 0.40f)));
    ObsMat4 m_sun = obs_mat4_mul(center, obs_mat4_rotate_y(t * 0.65f));

    obs_camera_orbit(obs_vec3(0.0f, ORR_SUN_Y, 0.0f), 9.2f,
                     -t * 0.22f + 1.8f, 0.18f, &pip_cam);
    pip_cam.fov_y_rad = 32.0f * OBS_DEG2RAD;
    pip_cam.z_near    = 0.35f;
    pip_cam.z_far     = 40.0f;
    pip_view = obs_camera_view_mat(&pip_cam);

    st->vp_x = px;
    st->vp_y = py;
    st->vp_w = pw;
    st->vp_h = ph;
    grClipWindow((FxU32)px, (FxU32)py, (FxU32)(px + pw), (FxU32)(py + ph));
    grBufferClear(0xFF0A0818u, 0, GR_WDEPTHVALUE_FARTHEST);
    grFogMode(GR_FOG_DISABLE);

    orr_set_1tmu_opaque(st, &st->tex_amber_p8, 0);
    tris += orr_draw_mesh(st, &st->mesh_sun, m_sun, pip_view, &pip_cam,
                          0, 0, ORR_UV1_NONE, 0, 0.0f, 0.0f, 0.0f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_outer, &st->tex_brass_floor, 1,
                                 m_outer, pip_view, &pip_cam, 0.14f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_mid, &st->tex_brass_floor, 1,
                                 m_mid, pip_view, &pip_cam, 0.18f);
    tris += orr_draw_chrome_mesh(st, &st->mesh_ring_inner, &st->tex_brass_floor, 1,
                                 m_inner, pip_view, &pip_cam, 0.22f);

    st->vp_x = 0;
    st->vp_y = 0;
    st->vp_w = st->screen_w;
    st->vp_h = st->screen_h;
    grClipWindow(0, 0, (FxU32)st->screen_w, (FxU32)st->screen_h);
    if (st->fog_enabled) {
      grFogMode(GR_FOG_WITH_TABLE);
    }
  }

  st->last_tris = tris;

  /* -----------------------------------------------------------------------
   * Pass 11: GR_LFB_WRITE_ONLY Telemetry HUD & Orbital Phase Diagram Minimap
   * ----------------------------------------------------------------------- */
  orr_draw_lfb_hud(st, &cam);
}

/* =========================================================================
 * Resolution Mapping & Entry Point
 * ========================================================================= */

static GrScreenResolution_t orr_pick_resolution(int w) {
  if (w >= 1024) return GR_RESOLUTION_1024x768;
  if (w >= 800)  return GR_RESOLUTION_800x600;
  return GR_RESOLUTION_640x480;
}

int main(int argc, char** argv) {
  ObsCliConfig cli;
  GrHwConfiguration hw;
  char loader_src[128];
  char loader_err[256];
  double t_start, t_prev;
  int frame_idx = 0;
  int running = 1;

  if (!obs_cli_parse(argc, argv, &cli)) {
    obs_cli_print_usage(argv[0], "Chapter II: The Brass & Chrome Orrery (Glide 2.x)");
    return 1;
  }
  if (cli.show_help) {
    obs_cli_print_usage(argv[0], "Chapter II: The Brass & Chrome Orrery (Glide 2.x)");
    return 0;
  }

  if (!gtool_glide_load(loader_src, sizeof(loader_src), loader_err, sizeof(loader_err))) {
    fprintf(stderr, "obs_02_orrery: failed to load Glide 2.x (%s)\n", loader_err);
    return 1;
  }

  memset(&g_orr, 0, sizeof(g_orr));
  g_orr.lowpoly     = cli.lowpoly;
  g_orr.fog_enabled = 1;
  g_orr.hud_enabled = 1;
  g_orr.filter_mode = ORR_FILTER_TRILINEAR;
  g_orr.cam_mode    = 0;
  g_orr.sun_visibility = 0.65f;
  g_orr.fps_smooth  = 60.0;
  g_orr.launch_fade = (cli.headless || cli.auto_tour) ? 1.0f : 0.0f;

  grGlideInit();
  memset(&hw, 0, sizeof(hw));
  if (!grSstQueryHardware(&hw) || hw.num_sst <= 0) {
    fprintf(stderr, "obs_02_orrery: no Glide 2.x hardware detected\n");
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  g_orr.hw_tmu_count = 1;
  if (hw.SSTs[0].type == GR_SSTTYPE_VOODOO) {
    g_orr.hw_tmu_count = hw.SSTs[0].sstBoard.VoodooConfig.nTexelfx;
  } else if (hw.SSTs[0].type == GR_SSTTYPE_Voodoo2) {
    g_orr.hw_tmu_count = hw.SSTs[0].sstBoard.Voodoo2Config.nTexelfx;
  } else if (hw.SSTs[0].type == GR_SSTTYPE_SST96) {
    g_orr.hw_tmu_count = hw.SSTs[0].sstBoard.SST96Config.nTexelfx;
  }
  if (g_orr.hw_tmu_count < 1) g_orr.hw_tmu_count = 1;
  g_orr.use_dual_tmu = (g_orr.hw_tmu_count >= 2) ? 1 : 0;

  grSstSelect(0);
  if (!grSstWinOpen(0, orr_pick_resolution(cli.res_width),
                    GR_REFRESH_60Hz, GR_COLORFORMAT_ARGB,
                    GR_ORIGIN_UPPER_LEFT, 2, 1)) {
    fprintf(stderr, "obs_02_orrery: grSstWinOpen failed\n");
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  g_orr.screen_w = (int)grSstScreenWidth();
  g_orr.screen_h = (int)grSstScreenHeight();
  g_orr.vp_x = 0;
  g_orr.vp_y = 0;
  g_orr.vp_w = g_orr.screen_w;
  g_orr.vp_h = g_orr.screen_h;
  g_orr.detail_enabled = 1;
  g_orr.pip_enabled = 1;
  grClipWindow(0, 0, (FxU32)g_orr.screen_w, (FxU32)g_orr.screen_h);

  /* Generate 64-entry exponential W-buffer dome fog table */
  if (G2_HAS_OPTIONAL_FUNC(guFogGenerateExp)) {
    guFogGenerateExp(g_orr.fog_table, 0.032f);
  } else {
    int fi;
    for (fi = 0; fi < GR_FOG_TABLE_SIZE; ++fi) {
      float f = (float)fi / (float)(GR_FOG_TABLE_SIZE - 1);
      g_orr.fog_table[fi] = (GrFog_t)obs_clamp_u8((int)(f * f * 220.0f));
    }
  }

  if (!orr_init_textures(&g_orr)) {
    fprintf(stderr, "obs_02_orrery: texture initialization failed\n");
    grSstWinClose();
    grGlideShutdown();
    gtool_glide_unload();
    return 1;
  }

  orr_build_scene_meshes(&g_orr);

  if (!cli.headless) {
    obs_input_begin();
  }

  t_start = obs_time_sec();
  t_prev  = t_start;

  while (running) {
    double t_now = obs_time_sec();
    double dt_raw = t_now - t_prev;
    float dt;
    t_prev = t_now;

    if (cli.auto_tour || cli.headless) {
      /* Deterministic 30 Hz step for reproducible automated tour & snapshots */
      dt = 1.0f / 30.0f;
    } else {
      dt = (float)obs_clampf((float)dt_raw, 0.001f, 0.08f);
    }
    if (dt_raw > 1e-4) {
      g_orr.fps_smooth = 0.90 * g_orr.fps_smooth + 0.10 * (1.0 / dt_raw);
    }

    if (!g_orr.paused) {
      g_orr.sim_time += dt;
    }

    /* Smooth launch gamma fade-in + conjunction pulse (grGammaCorrectionValue) */
    if (g_orr.launch_fade < 1.0f) {
      g_orr.launch_fade = obs_minf(1.0f, g_orr.launch_fade + dt * 0.85f);
    }
    if (g_orr.gamma_pulse > 0.0f) {
      g_orr.gamma_pulse = obs_maxf(0.0f, g_orr.gamma_pulse - dt * 1.15f);
    }
    if (G2_HAS_OPTIONAL_FUNC(grGammaCorrectionValue)) {
      float fade_g = obs_lerpf(0.45f, 1.0f, obs_smoothstepf(0.0f, 1.0f, g_orr.launch_fade));
      float pulse_g = 0.48f * obs_sinf(g_orr.gamma_pulse * OBS_PI);
      grGammaCorrectionValue(fade_g + pulse_g);
    }

    /* Automated tour cycles camera presets every 12 seconds (after frame 45) */
    if (cli.auto_tour && frame_idx >= 45) {
      g_orr.cam_mode = ((frame_idx - 45) / 180) % ORR_NUM_CAMERAS;
    }

    orr_render_frame(&g_orr);
    grBufferSwap(cli.headless ? 0 : 1);
    ++frame_idx;

    if (!cli.headless) {
      int ch = obs_poll_key();
      while (ch > 0) {
        int up = toupper(ch);
        if (ch == 27 || up == 'Q') {
          running = 0;
        } else if (ch == ' ') {
          g_orr.paused = !g_orr.paused;
        } else if (up == 'C') {
          g_orr.cam_mode = (g_orr.cam_mode + 1) % ORR_NUM_CAMERAS;
        } else if (up == 'F') {
          g_orr.filter_mode = (g_orr.filter_mode + 1) % ORR_NUM_FILTERS;
        } else if (up == 'M') {
          g_orr.fog_enabled = !g_orr.fog_enabled;
        } else if (up == 'T') {
          if (g_orr.hw_tmu_count >= 2) {
            g_orr.use_dual_tmu = !g_orr.use_dual_tmu;
          }
        } else if (up == 'H') {
          g_orr.hud_enabled = !g_orr.hud_enabled;
        } else if (up == 'D') {
          g_orr.detail_enabled = !g_orr.detail_enabled;
        } else if (up == 'P') {
          g_orr.pip_enabled = !g_orr.pip_enabled;
        } else if (up == 'G') {
          g_orr.gamma_pulse = 1.0f;
        }
        ch = obs_poll_key();
      }
    }

    if (obs_should_stop(&cli, frame_idx, t_now - t_start)) {
      running = 0;
    }
  }

  /* Restore neutral gamma before shutdown */
  if (G2_HAS_OPTIONAL_FUNC(grGammaCorrectionValue)) {
    grGammaCorrectionValue(1.0f);
  }
  if (!cli.headless) {
    obs_input_end();
  }

  orr_free_meshes(&g_orr);
  grSstWinClose();
  grGlideShutdown();
  gtool_glide_unload();
  return 0;
}
