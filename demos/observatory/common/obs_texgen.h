/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * obs_texgen.h - Procedural Texture Generators, Mipmap Pyramid Builder &
 * Clean-Room 3dfx/VSA-100 Texture Format Encoders for The Amber & Chrome
 * Observatory Glide Demo Anthology.
 *
 * Canonical intermediate pixel format: uint32_t ARGB8888 (0xAARRGGBB).
 * Pure C99 & C++20 compatible, zero VLAs, tiny stack footprint for DOS/32.
 */
#ifndef OBS_TEXGEN_H
#define OBS_TEXGEN_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "obs_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- ARGB8888 packing/unpacking helpers --- */
static inline uint32_t obs_argb(uint32_t a, uint32_t r, uint32_t g, uint32_t b) {
  return ((a & 0xFFu) << 24) | ((r & 0xFFu) << 16) |
         ((g & 0xFFu) << 8)  |  (b & 0xFFu);
}

static inline uint32_t obs_argb_a(uint32_t c) { return (c >> 24) & 0xFFu; }
static inline uint32_t obs_argb_r(uint32_t c) { return (c >> 16) & 0xFFu; }
static inline uint32_t obs_argb_g(uint32_t c) { return (c >> 8)  & 0xFFu; }
static inline uint32_t obs_argb_b(uint32_t c) { return  c        & 0xFFu; }

static inline uint32_t obs_clamp_u8(int v) {
  if (v < 0) return 0u;
  if (v > 255) return 255u;
  return (uint32_t)v;
}

static inline uint32_t obs_argb_f(float a, float r, float g, float b) {
  return obs_argb(obs_clamp_u8((int)(a * 255.0f + 0.5f)),
                  obs_clamp_u8((int)(r * 255.0f + 0.5f)),
                  obs_clamp_u8((int)(g * 255.0f + 0.5f)),
                  obs_clamp_u8((int)(b * 255.0f + 0.5f)));
}

/* Binary-compatible with Glide 2.x/3.x GuNccTable */
typedef struct ObsNccTable {
  uint8_t  yRGB[16];
  int16_t  iRGB[4][3];
  int16_t  qRGB[4][3];
  uint32_t packed_data[12];
} ObsNccTable;

/* --- Deterministic Integer Hash & Periodic Value Noise / FBM --- */
static inline uint32_t obs_hash2u(uint32_t x, uint32_t y, uint32_t seed) {
  uint32_t h = x * 374761393u + y * 668265263u + seed * 1442695041u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

static inline float obs_hash2f(int x, int y, uint32_t seed) {
  return (float)(obs_hash2u((uint32_t)x, (uint32_t)y, seed) & 0xFFFFu) / 65535.0f;
}

static inline float obs_vnoise_tile(float x, float y, int period, uint32_t seed) {
  int xi = (int)obs_floorf(x);
  int yi = (int)obs_floorf(y);
  float xf = x - (float)xi;
  float yf = y - (float)yi;
  float u = xf * xf * (3.0f - 2.0f * xf);
  float v = yf * yf * (3.0f - 2.0f * yf);
  int x0 = ((xi % period) + period) % period;
  int y0 = ((yi % period) + period) % period;
  int x1 = (x0 + 1) % period;
  int y1 = (y0 + 1) % period;
  float n00 = obs_hash2f(x0, y0, seed);
  float n10 = obs_hash2f(x1, y0, seed);
  float n01 = obs_hash2f(x0, y1, seed);
  float n11 = obs_hash2f(x1, y1, seed);
  return obs_lerpf(obs_lerpf(n00, n10, u), obs_lerpf(n01, n11, u), v);
}

static inline float obs_fbm_tile(float u, float v, int base_freq, int octaves,
                                 uint32_t seed) {
  float sum = 0.0f;
  float amp = 0.5f;
  float norm = 0.0f;
  int freq = base_freq;
  int o;
  for (o = 0; o < octaves; ++o) {
    sum += amp * obs_vnoise_tile(u * (float)freq, v * (float)freq, freq,
                                 seed + (uint32_t)o * 97u);
    norm += amp;
    amp *= 0.5f;
    freq *= 2;
  }
  return (norm > OBS_EPSILON) ? (sum / norm) : 0.0f;
}

/* --- 1. Brushed Metal (variant: 0=chrome, 1=brass, 2=dark iron) --- */
static inline void obs_tex_brushed_metal(uint32_t* dst, int w, int h,
                                         int variant) {
  int x, y;
  float base_r, base_g, base_b;
  if (!dst || w <= 0 || h <= 0) return;

  if (variant == 1) {
    base_r = 0.80f; base_g = 0.62f; base_b = 0.28f; /* warm brass */
  } else if (variant == 2) {
    base_r = 0.28f; base_g = 0.30f; base_b = 0.35f; /* dark iron */
  } else {
    base_r = 0.78f; base_g = 0.82f; base_b = 0.88f; /* polished chrome */
  }

  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    float row_streak = obs_vnoise_tile(0.0f, fv * 32.0f, 32, 101u + (uint32_t)variant);
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float fine = obs_vnoise_tile(fu * 8.0f, fv * 64.0f, 64, 211u + (uint32_t)variant);
      float sheen = 0.82f + 0.24f * (0.65f * row_streak + 0.35f * fine);

      /* Panel seams at borders and center */
      int seam = (x == 0 || y == 0 || x == w / 2 || y == h / 2);
      int bevel = (x == 1 || y == 1 || x == w / 2 + 1 || y == h / 2 + 1);
      if (seam) {
        sheen *= 0.42f;
      } else if (bevel) {
        sheen *= 1.16f;
      }

      /* Corner rivets in each quadrant */
      {
        int qx = x % (w / 2 > 0 ? w / 2 : 1);
        int qy = y % (h / 2 > 0 ? h / 2 : 1);
        int qw = (w / 2 > 0) ? w / 2 : w;
        int qh = (h / 2 > 0) ? h / 2 : h;
        int margin = (qw >= 32) ? 5 : 2;
        int dx0 = qx - margin;
        int dy0 = qy - margin;
        int dx1 = qx - (qw - 1 - margin);
        int dy1 = qy - (qh - 1 - margin);
        int r2 = (qw >= 32) ? 6 : 2;
        if (dx0 * dx0 + dy0 * dy0 <= r2 || dx1 * dx1 + dy0 * dy0 <= r2 ||
            dx0 * dx0 + dy1 * dy1 <= r2 || dx1 * dx1 + dy1 * dy1 <= r2) {
          sheen *= 1.25f;
        }
      }

      dst[y * w + x] = obs_argb_f(1.0f,
                                  obs_clampf(base_r * sheen, 0.0f, 1.0f),
                                  obs_clampf(base_g * sheen, 0.0f, 1.0f),
                                  obs_clampf(base_b * sheen, 0.0f, 1.0f));
    }
  }
}

/* --- 2. Veined Marble Tiles (dark_obsidian != 0 for obsidian, 0 for alabaster) --- */
static inline void obs_tex_marble(uint32_t* dst, int w, int h,
                                  int dark_obsidian) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float turb = obs_fbm_tile(fu, fv, 4, 4, dark_obsidian ? 307u : 409u);
      float vein = obs_fabsf(obs_sinf((fu * 3.0f + fv * 2.0f + turb * 2.8f) * OBS_PI));
      float sharp_vein = obs_powf(obs_clampf(1.0f - vein, 0.0f, 1.0f), 4.0f);
      int grout = (x < 2 || y < 2 || x == w / 2 || y == h / 2);
      float r, g, b;

      if (dark_obsidian) {
        r = 0.08f + 0.10f * turb + 0.65f * sharp_vein;
        g = 0.09f + 0.11f * turb + 0.48f * sharp_vein;
        b = 0.13f + 0.14f * turb + 0.22f * sharp_vein;
      } else {
        r = 0.86f - 0.14f * turb - 0.35f * sharp_vein;
        g = 0.84f - 0.14f * turb - 0.36f * sharp_vein;
        b = 0.80f - 0.12f * turb - 0.32f * sharp_vein;
      }

      if (grout) {
        r *= 0.45f; g *= 0.45f; b *= 0.45f;
      }
      dst[y * w + x] = obs_argb_f(1.0f, r, g, b);
    }
  }
}

/* --- 3. Soot-Darkened Amber-Lit Stonework / Carved Star-Chart Masonry --- */
static inline void obs_tex_masonry(uint32_t* dst, int w, int h) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    int row = (y * 4) / h;
    int row_y = (y * 4) % h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      int shift = (row & 1) ? (w / 4) : 0;
      int bx = (x + shift) % (w / 2 > 0 ? w / 2 : 1);
      int mortar = (row_y < 2 || bx < 2);
      float grain = obs_fbm_tile(fu, fv, 8, 3, 521u);
      float soot = 0.55f + 0.45f * obs_fbm_tile(fu, fv, 2, 2, 613u);
      float r = (0.30f + 0.18f * grain) * soot;
      float g = (0.25f + 0.14f * grain) * soot;
      float b = (0.21f + 0.10f * grain) * soot;

      /* Subtle warm amber carved star-chart circle near tile center */
      {
        float dx = fu - 0.5f;
        float dy = fv - 0.5f;
        float dist = obs_sqrtf(dx * dx + dy * dy);
        if (obs_fabsf(dist - 0.28f) < 0.015f ||
            obs_fabsf(dist - 0.14f) < 0.012f) {
          r += 0.36f; g += 0.22f; b += 0.04f;
        }
      }
      if (mortar) {
        r *= 0.35f; g *= 0.35f; b *= 0.35f;
      }
      dst[y * w + x] = obs_argb_f(1.0f, r, g, b);
    }
  }
}

/* --- 4. Molten Amber P_8 Scalar Field & Animated Palettes --- */
static inline void obs_tex_molten_amber(uint8_t* dst_idx, int w, int h) {
  int x, y;
  if (!dst_idx || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      float f1 = obs_fbm_tile(fu, fv, 4, 4, 733u);
      float swirl = 0.5f + 0.5f * obs_sinf((fu * 2.0f + f1 * 2.5f) * OBS_TWO_PI);
      float val = 0.6f * f1 + 0.4f * swirl;
      dst_idx[y * w + x] = (uint8_t)obs_clamp_u8((int)(val * 255.0f + 0.5f));
    }
  }
}

static inline void obs_palette_molten_amber(uint32_t out_pal[256], float phase) {
  int i;
  if (!out_pal) return;
  for (i = 0; i < 256; ++i) {
    float t = ((float)i / 255.0f) + phase;
    t = t - obs_floorf(t);
    {
      float glow = 0.5f - 0.5f * obs_cosf(t * OBS_TWO_PI);
      float r = obs_clampf(0.20f + 1.15f * glow, 0.0f, 1.0f);
      float g = obs_clampf(0.05f + 0.78f * glow * glow, 0.0f, 1.0f);
      float b = obs_clampf(0.02f + 0.35f * glow * glow * glow, 0.0f, 1.0f);
      out_pal[i] = obs_argb_f(1.0f, r, g, b);
    }
  }
}

static inline void obs_palette_plasma_arc(uint32_t out_pal[256], float phase) {
  int i;
  if (!out_pal) return;
  for (i = 0; i < 256; ++i) {
    float t = ((float)i / 255.0f) + phase;
    t = t - obs_floorf(t);
    {
      float s = 0.5f - 0.5f * obs_cosf(t * OBS_TWO_PI);
      float r = obs_clampf(0.10f + 0.85f * s * s * s, 0.0f, 1.0f);
      float g = obs_clampf(0.22f + 0.78f * s * s, 0.0f, 1.0f);
      float b = obs_clampf(0.45f + 0.55f * s, 0.0f, 1.0f);
      out_pal[i] = obs_argb_f(1.0f, r, g, b);
    }
  }
}

/* --- 5. Perforated Filigree Grate (chromakey magenta or 1-bit alpha cutout) --- */
static inline void obs_tex_filigree_grate(uint32_t* dst, int w, int h,
                                          int use_chromakey_magenta) {
  int x, y;
  uint32_t hole_color = use_chromakey_magenta ? 0xFFFF00FFu : 0x00000000u;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h - 0.5f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w - 0.5f;
      float r = obs_sqrtf(fu * fu + fv * fv);
      float ang = obs_atan2f(fv, fu);
      int border = (obs_fabsf(fu) > 0.43f || obs_fabsf(fv) > 0.43f);
      int ring = (obs_fabsf(r - 0.34f) < 0.055f || obs_fabsf(r - 0.14f) < 0.045f);
      int spoke = (r < 0.36f && obs_fabsf(obs_sinf(ang * 4.0f)) < 0.20f);
      if (border || ring || spoke) {
        float n = 0.82f + 0.18f * obs_hash2f(x, y, 829u);
        dst[y * w + x] = obs_argb_f(1.0f, 0.82f * n, 0.64f * n, 0.26f * n);
      } else {
        dst[y * w + x] = hole_color;
      }
    }
  }
}

/* --- 6. Engraved Degree Markings & Alchemical Runes Decal --- */
static inline void obs_tex_runes_decal(uint32_t* dst, int w, int h) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = (float)y / (float)h;
    for (x = 0; x < w; ++x) {
      float fu = (float)x / (float)w;
      int tick_major = ((x * 8) % w < 2) && (fv < 0.32f || fv > 0.68f);
      int tick_minor = ((x * 32) % w < 1) && (fv < 0.18f || fv > 0.82f);
      int rail = (obs_fabsf(fv - 0.18f) < 0.025f || obs_fabsf(fv - 0.82f) < 0.025f);
      /* Periodic geometric rune diamonds along centerline */
      float cell_u = (fu * 8.0f) - obs_floorf(fu * 8.0f) - 0.5f;
      float cell_v = fv - 0.5f;
      float manhattan = obs_fabsf(cell_u * 0.45f) + obs_fabsf(cell_v);
      int rune = (obs_fabsf(manhattan - 0.16f) < 0.03f) ||
                 (obs_fabsf(cell_u) < 0.04f && obs_fabsf(cell_v) < 0.16f);

      if (tick_major || tick_minor || rail || rune) {
        float glow = tick_major ? 1.0f : 0.85f;
        dst[y * w + x] = obs_argb_f(1.0f, 1.0f * glow, 0.78f * glow, 0.32f * glow);
      } else {
        dst[y * w + x] = 0x00000000u;
      }
    }
  }
}

/* --- 7. Dual-Lobe Amber & Indigo Spherical Chrome Reflection Map --- */
static inline void obs_tex_envmap_chrome(uint32_t* dst, int w, int h) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float ny = 1.0f - 2.0f * (((float)y + 0.5f) / (float)h);
    for (x = 0; x < w; ++x) {
      float nx = 2.0f * (((float)x + 0.5f) / (float)w) - 1.0f;
      float r2 = nx * nx + ny * ny;
      float nz = (r2 < 1.0f) ? obs_sqrtf(1.0f - r2) : 0.0f;
      ObsVec3 n = obs_vec3_normalize(obs_vec3(nx, ny, nz));

      /* Warm amber key lobe (upper-left) & cool indigo rim lobe (lower-right) */
      float d_amber  = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3(-0.55f, 0.65f, 0.52f))));
      float d_indigo = obs_maxf(0.0f, obs_vec3_dot(n, obs_vec3_normalize(obs_vec3( 0.65f, -0.35f, 0.67f))));
      float spec_a = obs_powf(d_amber, 10.0f);
      float spec_i = obs_powf(d_indigo, 6.0f);
      float horizon = obs_smoothstepf(-0.15f, 0.15f, n.y);

      float r = 0.12f + 0.22f * horizon + 0.95f * spec_a + 0.20f * spec_i;
      float g = 0.14f + 0.20f * horizon + 0.68f * spec_a + 0.32f * spec_i;
      float b = 0.24f + 0.26f * (1.0f - horizon) + 0.24f * spec_a + 0.88f * spec_i;
      dst[y * w + x] = obs_argb_f(1.0f, obs_clampf(r, 0.0f, 1.0f),
                                  obs_clampf(g, 0.0f, 1.0f),
                                  obs_clampf(b, 0.0f, 1.0f));
    }
  }
}

/* --- 8. Radial Warm Amber / Cool Cyan Lightmap & Caustic Pattern --- */
static inline void obs_tex_lightmap_glow(uint32_t* dst, int w, int h,
                                         int warm_amber) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h - 0.5f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w - 0.5f;
      float d = obs_sqrtf(fu * fu + fv * fv) * 2.0f;
      float radial = obs_powf(obs_clampf(1.0f - d, 0.0f, 1.0f), 1.8f);
      float ang = obs_atan2f(fv, fu);
      float caustic = 0.78f + 0.22f * obs_sinf(ang * 6.0f + d * 10.0f);
      float intensity = obs_clampf(radial * caustic, 0.0f, 1.0f);
      if (warm_amber) {
        dst[y * w + x] = obs_argb_f(intensity, intensity,
                                    intensity * 0.68f, intensity * 0.22f);
      } else {
        dst[y * w + x] = obs_argb_f(intensity, intensity * 0.25f,
                                    intensity * 0.82f, intensity);
      }
    }
  }
}

/* --- 9. Crisp Chrome & Amber Shield Emblem --- */
static inline void obs_tex_shield_crest(uint32_t* dst, int w, int h) {
  int x, y;
  if (!dst || w <= 0 || h <= 0) return;

  for (y = 0; y < h; ++y) {
    float fv = ((float)y + 0.5f) / (float)h - 0.5f;
    for (x = 0; x < w; ++x) {
      float fu = ((float)x + 0.5f) / (float)w - 0.5f;
      /* Heraldic shield SDF: flat top, curved tapered sides to bottom point */
      float half_w = (fv < 0.0f) ? 0.36f : obs_maxf(0.0f, 0.36f * (1.0f - (fv / 0.42f) * (fv / 0.42f)));
      int inside = (fv >= -0.38f && fv <= 0.42f && obs_fabsf(fu) <= half_w);
      int rim = inside && (fv < -0.32f || obs_fabsf(fu) > half_w - 0.045f);
      if (!inside) {
        dst[y * w + x] = 0x00000000u;
      } else if (rim) {
        /* Polished chrome rim */
        float sheen = 0.78f + 0.22f * obs_cosf((fu - fv) * 6.0f);
        dst[y * w + x] = obs_argb_f(1.0f, 0.85f * sheen, 0.88f * sheen, 0.94f * sheen);
      } else {
        /* Quartered obsidian & glowing amber field with central cross */
        int cross = (obs_fabsf(fu) < 0.045f || obs_fabsf(fv + 0.02f) < 0.045f);
        int quad = ((fu < 0.0f) ^ (fv < -0.02f));
        if (cross) {
          dst[y * w + x] = obs_argb_f(1.0f, 0.98f, 0.74f, 0.22f);
        } else if (quad) {
          dst[y * w + x] = obs_argb_f(1.0f, 0.78f, 0.42f, 0.08f);
        } else {
          dst[y * w + x] = obs_argb_f(1.0f, 0.12f, 0.14f, 0.20f);
        }
      }
    }
  }
}

/* --- Mipmap Box-Filter Pyramid Builder --- */
static inline int obs_mipchain_texel_count(int w, int h, int max_levels) {
  int total = 0;
  int lvl = 0;
  if (w <= 0 || h <= 0) return 0;
  while (max_levels <= 0 || lvl < max_levels) {
    total += w * h;
    if (w == 1 && h == 1) break;
    w = (w > 1) ? (w >> 1) : 1;
    h = (h > 1) ? (h >> 1) : 1;
    ++lvl;
  }
  return total;
}

static inline int obs_build_mipchain_rgba(const uint32_t* base_rgba,
                                          int w, int h,
                                          uint32_t* out_chain,
                                          int max_levels) {
  int cw = w;
  int ch = h;
  int lvl = 0;
  int offset = 0;
  const uint32_t* prev = out_chain;

  if (!base_rgba || !out_chain || w <= 0 || h <= 0) return 0;

  memcpy(out_chain, base_rgba, (size_t)(w * h) * sizeof(uint32_t));
  offset = w * h;
  lvl = 1;

  while ((max_levels <= 0 || lvl < max_levels) && (cw > 1 || ch > 1)) {
    int nw = (cw > 1) ? (cw >> 1) : 1;
    int nh = (ch > 1) ? (ch >> 1) : 1;
    uint32_t* dst = out_chain + offset;
    int x, y;
    for (y = 0; y < nh; ++y) {
      int sy0 = y * 2;
      int sy1 = (sy0 + 1 < ch) ? (sy0 + 1) : sy0;
      for (x = 0; x < nw; ++x) {
        int sx0 = x * 2;
        int sx1 = (sx0 + 1 < cw) ? (sx0 + 1) : sx0;
        uint32_t c00 = prev[sy0 * cw + sx0];
        uint32_t c10 = prev[sy0 * cw + sx1];
        uint32_t c01 = prev[sy1 * cw + sx0];
        uint32_t c11 = prev[sy1 * cw + sx1];
        uint32_t a = (obs_argb_a(c00) + obs_argb_a(c10) + obs_argb_a(c01) + obs_argb_a(c11) + 2u) >> 2;
        uint32_t r = (obs_argb_r(c00) + obs_argb_r(c10) + obs_argb_r(c01) + obs_argb_r(c11) + 2u) >> 2;
        uint32_t g = (obs_argb_g(c00) + obs_argb_g(c10) + obs_argb_g(c01) + obs_argb_g(c11) + 2u) >> 2;
        uint32_t b = (obs_argb_b(c00) + obs_argb_b(c10) + obs_argb_b(c01) + obs_argb_b(c11) + 2u) >> 2;
        dst[y * nw + x] = obs_argb(a, r, g, b);
      }
    }
    prev = dst;
    offset += nw * nh;
    cw = nw;
    ch = nh;
    ++lvl;
  }
  return offset;
}

/* =========================================================================
 * Clean-Room Texture Format Encoders
 * ========================================================================= */

static inline uint16_t obs_pack_rgb565_u8(uint32_t r, uint32_t g, uint32_t b) {
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline void obs_unpack_rgb565(uint16_t c, uint32_t* r, uint32_t* g, uint32_t* b) {
  uint32_t r5 = (c >> 11) & 0x1Fu;
  uint32_t g6 = (c >> 5)  & 0x3Fu;
  uint32_t b5 =  c        & 0x1Fu;
  *r = (r5 << 3) | (r5 >> 2);
  *g = (g6 << 2) | (g6 >> 4);
  *b = (b5 << 3) | (b5 >> 2);
}

static inline void obs_encode_rgb565(const uint32_t* src, int w, int h,
                                     uint16_t* dst) {
  int i, n = w * h;
  if (!src || !dst || n <= 0) return;
  for (i = 0; i < n; ++i) {
    dst[i] = obs_pack_rgb565_u8(obs_argb_r(src[i]), obs_argb_g(src[i]), obs_argb_b(src[i]));
  }
}

static inline void obs_encode_argb1555(const uint32_t* src, int w, int h,
                                       uint16_t* dst) {
  int i, n = w * h;
  if (!src || !dst || n <= 0) return;
  for (i = 0; i < n; ++i) {
    uint32_t a = (obs_argb_a(src[i]) >= 128u) ? 1u : 0u;
    uint32_t r = obs_argb_r(src[i]) >> 3;
    uint32_t g = obs_argb_g(src[i]) >> 3;
    uint32_t b = obs_argb_b(src[i]) >> 3;
    dst[i] = (uint16_t)((a << 15) | (r << 10) | (g << 5) | b);
  }
}

static inline void obs_encode_argb4444(const uint32_t* src, int w, int h,
                                       uint16_t* dst) {
  int i, n = w * h;
  if (!src || !dst || n <= 0) return;
  for (i = 0; i < n; ++i) {
    uint32_t a = obs_argb_a(src[i]) >> 4;
    uint32_t r = obs_argb_r(src[i]) >> 4;
    uint32_t g = obs_argb_g(src[i]) >> 4;
    uint32_t b = obs_argb_b(src[i]) >> 4;
    dst[i] = (uint16_t)((a << 12) | (r << 8) | (g << 4) | b);
  }
}

static inline void obs_encode_argb8888(const uint32_t* src, int w, int h,
                                       uint32_t* dst) {
  int n = w * h;
  if (!src || !dst || n <= 0) return;
  memcpy(dst, src, (size_t)n * sizeof(uint32_t));
}

/* --- YIQ_422 (8bpp) + Authentic 3dfx NCC Table Encoder --- */
static inline int16_t obs_clamp_i9(int v) {
  if (v < -255) return -255;
  if (v > 255)  return 255;
  return (int16_t)v;
}

static inline void obs_encode_yiq422_ncc(const uint32_t* src, int w, int h,
                                         uint8_t* dst, ObsNccTable* out_ncc) {
  int i, n = w * h;
  float y_min = 255.0f, y_max = 0.0f;
  float i_min = 255.0f, i_max = -255.0f;
  float q_min = 255.0f, q_max = -255.0f;
  float y_vals[16], i_vals[4], q_vals[4];
  int k;

  if (!src || !dst || !out_ncc || n <= 0) return;
  memset(out_ncc, 0, sizeof(*out_ncc));

  for (i = 0; i < n; ++i) {
    float r = (float)obs_argb_r(src[i]);
    float g = (float)obs_argb_g(src[i]);
    float b = (float)obs_argb_b(src[i]);
    float yv =  0.299f * r + 0.587f * g + 0.114f * b;
    float iv =  0.596f * r - 0.274f * g - 0.322f * b;
    float qv =  0.211f * r - 0.523f * g + 0.312f * b;
    if (yv < y_min) y_min = yv;
    if (yv > y_max) y_max = yv;
    if (iv < i_min) i_min = iv;
    if (iv > i_max) i_max = iv;
    if (qv < q_min) q_min = qv;
    if (qv > q_max) q_max = qv;
  }

  for (k = 0; k < 16; ++k) {
    float t = (float)k / 15.0f;
    y_vals[k] = obs_lerpf(y_min, y_max, t);
    out_ncc->yRGB[k] = (uint8_t)obs_clamp_u8((int)(y_vals[k] + 0.5f));
  }
  for (k = 0; k < 4; ++k) {
    float t = (float)k / 3.0f;
    i_vals[k] = obs_lerpf(i_min, i_max, t);
    q_vals[k] = obs_lerpf(q_min, q_max, t);
    out_ncc->iRGB[k][0] = obs_clamp_i9((int)( 0.956f * i_vals[k]));
    out_ncc->iRGB[k][1] = obs_clamp_i9((int)(-0.272f * i_vals[k]));
    out_ncc->iRGB[k][2] = obs_clamp_i9((int)(-1.106f * i_vals[k]));
    out_ncc->qRGB[k][0] = obs_clamp_i9((int)( 0.621f * q_vals[k]));
    out_ncc->qRGB[k][1] = obs_clamp_i9((int)(-0.647f * q_vals[k]));
    out_ncc->qRGB[k][2] = obs_clamp_i9((int)( 1.703f * q_vals[k]));
  }

  /* Pack authentic 3dfx hardware register layout in packed_data[12] */
  for (k = 0; k < 4; ++k) {
    out_ncc->packed_data[k] =
        ((uint32_t)out_ncc->yRGB[k * 4 + 0]) |
        ((uint32_t)out_ncc->yRGB[k * 4 + 1] << 8) |
        ((uint32_t)out_ncc->yRGB[k * 4 + 2] << 16) |
        ((uint32_t)out_ncc->yRGB[k * 4 + 3] << 24);
    out_ncc->packed_data[4 + k] =
        (((uint32_t)(out_ncc->iRGB[k][0] & 0x1FF)) << 18) |
        (((uint32_t)(out_ncc->iRGB[k][1] & 0x1FF)) << 9) |
         ((uint32_t)(out_ncc->iRGB[k][2] & 0x1FF));
    out_ncc->packed_data[8 + k] =
        (((uint32_t)(out_ncc->qRGB[k][0] & 0x1FF)) << 18) |
        (((uint32_t)(out_ncc->qRGB[k][1] & 0x1FF)) << 9) |
         ((uint32_t)(out_ncc->qRGB[k][2] & 0x1FF));
  }

  /* Quantize each pixel to nearest (y, i, q) indices */
  {
    float y_span = (y_max - y_min > 1e-3f) ? (15.0f / (y_max - y_min)) : 0.0f;
    float i_span = (i_max - i_min > 1e-3f) ? (3.0f  / (i_max - i_min)) : 0.0f;
    float q_span = (q_max - q_min > 1e-3f) ? (3.0f  / (q_max - q_min)) : 0.0f;
    for (i = 0; i < n; ++i) {
      float r = (float)obs_argb_r(src[i]);
      float g = (float)obs_argb_g(src[i]);
      float b = (float)obs_argb_b(src[i]);
      float yv =  0.299f * r + 0.587f * g + 0.114f * b;
      float iv =  0.596f * r - 0.274f * g - 0.322f * b;
      float qv =  0.211f * r - 0.523f * g + 0.312f * b;
      int yi = (int)((yv - y_min) * y_span + 0.5f);
      int ii = (int)((iv - i_min) * i_span + 0.5f);
      int qi = (int)((qv - q_min) * q_span + 0.5f);
      if (yi < 0) yi = 0; else if (yi > 15) yi = 15;
      if (ii < 0) ii = 0; else if (ii > 3)  ii = 3;
      if (qi < 0) qi = 0; else if (qi > 3)  qi = 3;
      dst[i] = (uint8_t)((yi << 4) | (ii << 2) | qi);
    }
  }
}

/* --- YUYV_422 (BT.601 studio-swing matching TextureManager::CalcRgbFromYuv) --- */
static inline void obs_rgb_to_yuv601(uint32_t c, uint32_t* out_y,
                                     uint32_t* out_u, uint32_t* out_v) {
  float r = (float)obs_argb_r(c);
  float g = (float)obs_argb_g(c);
  float b = (float)obs_argb_b(c);
  int y = (int)(16.0f  + 0.257f * r + 0.504f * g + 0.098f * b + 0.5f);
  int u = (int)(128.0f - 0.148f * r - 0.291f * g + 0.439f * b + 0.5f);
  int v = (int)(128.0f + 0.439f * r - 0.368f * g - 0.071f * b + 0.5f);
  if (y < 16) y = 16; else if (y > 235) y = 235;
  if (u < 16) u = 16; else if (u > 240) u = 240;
  if (v < 16) v = 16; else if (v > 240) v = 240;
  if (out_y) *out_y = (uint32_t)y;
  if (out_u) *out_u = (uint32_t)u;
  if (out_v) *out_v = (uint32_t)v;
}

static inline void obs_encode_yuyv422(const uint32_t* src, int w, int h,
                                      uint16_t* dst) {
  int i, n = w * h;
  if (!src || !dst || n <= 0) return;
  for (i = 0; i + 1 < n; i += 2) {
    uint32_t y0, u0, v0, y1, u1, v1, u, v;
    obs_rgb_to_yuv601(src[i],     &y0, &u0, &v0);
    obs_rgb_to_yuv601(src[i + 1], &y1, &u1, &v1);
    u = (u0 + u1 + 1u) >> 1;
    v = (v0 + v1 + 1u) >> 1;
    dst[i]     = (uint16_t)((u << 8) | y0);
    dst[i + 1] = (uint16_t)((v << 8) | y1);
  }
  if (i < n) {
    uint32_t y0, u0, v0;
    obs_rgb_to_yuv601(src[i], &y0, &u0, &v0);
    dst[i] = (uint16_t)((u0 << 8) | y0);
  }
}

/* --- Internal DXT Color Block Encoder (4x4 -> 8 bytes) --- */
static inline uint32_t obs_color_dist_sq(uint32_t r0, uint32_t g0, uint32_t b0,
                                         uint32_t r1, uint32_t g1, uint32_t b1) {
  int dr = (int)r0 - (int)r1;
  int dg = (int)g0 - (int)g1;
  int db = (int)b0 - (int)b1;
  return (uint32_t)(dr * dr + dg * dg + db * db);
}

static inline void obs_encode_dxt_color_block(const uint32_t blk[16],
                                              int allow_alpha,
                                              uint8_t out[8]) {
  int i;
  int has_trans = 0;
  uint32_t min_r = 255u, min_g = 255u, min_b = 255u;
  uint32_t max_r = 0u,   max_g = 0u,   max_b = 0u;
  int opaque_count = 0;
  uint16_t c0, c1;
  uint32_t pal_r[4], pal_g[4], pal_b[4];
  uint32_t indices = 0u;

  for (i = 0; i < 16; ++i) {
    if (allow_alpha && obs_argb_a(blk[i]) < 128u) {
      has_trans = 1;
      continue;
    }
    {
      uint32_t r = obs_argb_r(blk[i]);
      uint32_t g = obs_argb_g(blk[i]);
      uint32_t b = obs_argb_b(blk[i]);
      if (r < min_r) min_r = r;
      if (r > max_r) max_r = r;
      if (g < min_g) min_g = g;
      if (g > max_g) max_g = g;
      if (b < min_b) min_b = b;
      if (b > max_b) max_b = b;
      ++opaque_count;
    }
  }

  if (opaque_count == 0) {
    /* Entire block transparent */
    out[0] = 0u; out[1] = 0u; out[2] = 0u; out[3] = 0u;
    out[4] = 0xFFu; out[5] = 0xFFu; out[6] = 0xFFu; out[7] = 0xFFu;
    return;
  }

  c0 = obs_pack_rgb565_u8(max_r, max_g, max_b);
  c1 = obs_pack_rgb565_u8(min_r, min_g, min_b);

  if (has_trans) {
    /* 1-bit alpha mode requires c0 <= c1 */
    if (c0 > c1) {
      uint16_t tmp = c0; c0 = c1; c1 = tmp;
    }
    obs_unpack_rgb565(c0, &pal_r[0], &pal_g[0], &pal_b[0]);
    obs_unpack_rgb565(c1, &pal_r[1], &pal_g[1], &pal_b[1]);
    pal_r[2] = (pal_r[0] + pal_r[1]) / 2u;
    pal_g[2] = (pal_g[0] + pal_g[1]) / 2u;
    pal_b[2] = (pal_b[0] + pal_b[1]) / 2u;

    for (i = 0; i < 16; ++i) {
      uint32_t best = 3u;
      if (obs_argb_a(blk[i]) >= 128u) {
        uint32_t r = obs_argb_r(blk[i]);
        uint32_t g = obs_argb_g(blk[i]);
        uint32_t b = obs_argb_b(blk[i]);
        uint32_t best_d = 0xFFFFFFFFu;
        uint32_t k;
        for (k = 0u; k < 3u; ++k) {
          uint32_t d = obs_color_dist_sq(r, g, b, pal_r[k], pal_g[k], pal_b[k]);
          if (d < best_d) { best_d = d; best = k; }
        }
      }
      indices |= (best << (i * 2));
    }
  } else {
    /* Opaque 4-color mode: ensure c0 > c1 when endpoints differ */
    if (c0 < c1) {
      uint16_t tmp = c0; c0 = c1; c1 = tmp;
    }
    if (c0 == c1) {
      /* All pixels map to index 0 (valid and opaque even if c0 == c1) */
      indices = 0u;
    } else {
      obs_unpack_rgb565(c0, &pal_r[0], &pal_g[0], &pal_b[0]);
      obs_unpack_rgb565(c1, &pal_r[1], &pal_g[1], &pal_b[1]);
      pal_r[2] = (2u * pal_r[0] + pal_r[1] + 1u) / 3u;
      pal_g[2] = (2u * pal_g[0] + pal_g[1] + 1u) / 3u;
      pal_b[2] = (2u * pal_b[0] + pal_b[1] + 1u) / 3u;
      pal_r[3] = (pal_r[0] + 2u * pal_r[1] + 1u) / 3u;
      pal_g[3] = (pal_g[0] + 2u * pal_g[1] + 1u) / 3u;
      pal_b[3] = (pal_b[0] + 2u * pal_b[1] + 1u) / 3u;

      for (i = 0; i < 16; ++i) {
        uint32_t r = obs_argb_r(blk[i]);
        uint32_t g = obs_argb_g(blk[i]);
        uint32_t b = obs_argb_b(blk[i]);
        uint32_t best = 0u;
        uint32_t best_d = 0xFFFFFFFFu;
        uint32_t k;
        for (k = 0u; k < 4u; ++k) {
          uint32_t d = obs_color_dist_sq(r, g, b, pal_r[k], pal_g[k], pal_b[k]);
          if (d < best_d) { best_d = d; best = k; }
        }
        indices |= (best << (i * 2));
      }
    }
  }

  out[0] = (uint8_t)(c0 & 0xFFu);
  out[1] = (uint8_t)((c0 >> 8) & 0xFFu);
  out[2] = (uint8_t)(c1 & 0xFFu);
  out[3] = (uint8_t)((c1 >> 8) & 0xFFu);
  out[4] = (uint8_t)(indices & 0xFFu);
  out[5] = (uint8_t)((indices >> 8) & 0xFFu);
  out[6] = (uint8_t)((indices >> 16) & 0xFFu);
  out[7] = (uint8_t)((indices >> 24) & 0xFFu);
}

static inline void obs_extract_4x4(const uint32_t* src, int w, int h,
                                   int bx, int by, uint32_t blk[16]) {
  int ly, lx;
  for (ly = 0; ly < 4; ++ly) {
    int py = by * 4 + ly;
    if (py >= h) py = h - 1;
    for (lx = 0; lx < 4; ++lx) {
      int px = bx * 4 + lx;
      if (px >= w) px = w - 1;
      blk[ly * 4 + lx] = src[py * w + px];
    }
  }
}

/* --- DXT1 (BC1) Encoder: 8 bytes per 4x4 block --- */
static inline void obs_encode_dxt1(const uint32_t* src, int w, int h,
                                   uint8_t* dst, int allow_alpha) {
  int bx_cnt = (w + 3) / 4;
  int by_cnt = (h + 3) / 4;
  int bx, by;
  uint32_t blk[16];
  if (!src || !dst || w <= 0 || h <= 0) return;

  for (by = 0; by < by_cnt; ++by) {
    for (bx = 0; bx < bx_cnt; ++bx) {
      obs_extract_4x4(src, w, h, bx, by, blk);
      obs_encode_dxt_color_block(blk, allow_alpha, dst);
      dst += 8;
    }
  }
}

/* --- DXT3 (BC2) Encoder: 16 bytes per 4x4 block (4-bit explicit alpha + DXT1) --- */
static inline void obs_encode_dxt3(const uint32_t* src, int w, int h,
                                   uint8_t* dst) {
  int bx_cnt = (w + 3) / 4;
  int by_cnt = (h + 3) / 4;
  int bx, by, i;
  uint32_t blk[16];
  if (!src || !dst || w <= 0 || h <= 0) return;

  for (by = 0; by < by_cnt; ++by) {
    for (bx = 0; bx < bx_cnt; ++bx) {
      uint64_t abits = 0ULL;
      obs_extract_4x4(src, w, h, bx, by, blk);
      for (i = 0; i < 16; ++i) {
        uint32_t a4 = (obs_argb_a(blk[i]) + 8u) / 17u;
        if (a4 > 15u) a4 = 15u;
        abits |= ((uint64_t)a4 << (i * 4));
      }
      for (i = 0; i < 8; ++i) {
        dst[i] = (uint8_t)((abits >> (i * 8)) & 0xFFu);
      }
      obs_encode_dxt_color_block(blk, 0, dst + 8);
      dst += 16;
    }
  }
}

/* --- DXT5 (BC3) Encoder: 16 bytes per 4x4 block (interpolated alpha + DXT1) --- */
static inline void obs_encode_dxt5(const uint32_t* src, int w, int h,
                                   uint8_t* dst) {
  int bx_cnt = (w + 3) / 4;
  int by_cnt = (h + 3) / 4;
  int bx, by, i;
  uint32_t blk[16];
  if (!src || !dst || w <= 0 || h <= 0) return;

  for (by = 0; by < by_cnt; ++by) {
    for (bx = 0; bx < bx_cnt; ++bx) {
      uint32_t min_a = 255u, max_a = 0u;
      uint32_t pal[8];
      uint64_t idx_bits = 0ULL;

      obs_extract_4x4(src, w, h, bx, by, blk);
      for (i = 0; i < 16; ++i) {
        uint32_t a = obs_argb_a(blk[i]);
        if (a < min_a) min_a = a;
        if (a > max_a) max_a = a;
      }

      dst[0] = (uint8_t)max_a;
      dst[1] = (uint8_t)min_a;
      if (max_a == min_a) {
        idx_bits = 0ULL;
      } else {
        uint32_t k;
        pal[0] = max_a;
        pal[1] = min_a;
        for (k = 1u; k <= 6u; ++k) {
          pal[1u + k] = ((7u - k) * max_a + k * min_a + 3u) / 7u;
        }
        for (i = 0; i < 16; ++i) {
          uint32_t a = obs_argb_a(blk[i]);
          uint32_t best = 0u;
          uint32_t best_d = 0xFFFFFFFFu;
          for (k = 0u; k < 8u; ++k) {
            int da = (int)a - (int)pal[k];
            uint32_t d = (uint32_t)(da * da);
            if (d < best_d) { best_d = d; best = k; }
          }
          idx_bits |= ((uint64_t)best << (i * 3));
        }
      }
      for (i = 0; i < 6; ++i) {
        dst[2 + i] = (uint8_t)((idx_bits >> (i * 8)) & 0xFFu);
      }
      obs_encode_dxt_color_block(blk, 0, dst + 8);
      dst += 16;
    }
  }
}

/* --- FXT1 (3dfx VSA-100 8x4 -> 16 bytes, CC_MIXED mode) --- */
static inline void obs_fxt1_write_bits(uint32_t cc[4], int bit_pos, int count,
                                       uint32_t val) {
  int word = bit_pos >> 5;
  int shift = bit_pos & 31;
  uint32_t mask = (count >= 32) ? 0xFFFFFFFFu : ((1u << count) - 1u);
  uint64_t v = (uint64_t)(val & mask) << shift;
  cc[word] |= (uint32_t)(v & 0xFFFFFFFFu);
  if (word < 3 && shift + count > 32) {
    cc[word + 1] |= (uint32_t)(v >> 32);
  }
}

static inline uint32_t obs_expand5(uint32_t v) { return (v << 3) | (v >> 2); }
static inline uint32_t obs_expand6(uint32_t v) { return (v << 2) | (v >> 4); }

/* Encodes RGBA8888 image into 3dfx FXT1 (8x4 CC_MIXED blocks, 16 bytes each),
 * matching TextureManager.cpp's DecodeFxt1Block() bit layout exactly.
 */
static inline void obs_encode_fxt1(const uint32_t* src, int w, int h,
                                   uint8_t* dst, int allow_alpha) {
  int bx_cnt = (w + 7) / 8;
  int by_cnt = (h + 3) / 4;
  int bx, by;
  if (!src || !dst || w <= 0 || h <= 0) return;

  for (by = 0; by < by_cnt; ++by) {
    for (bx = 0; bx < bx_cnt; ++bx) {
      uint32_t cc[4] = {0u, 0u, 0u, 0u};
      uint32_t linear[32];
      int t, half;
      int has_alpha = 0;

      /* Gather 8x4 into two 4x4 linear sub-blocks (0..15 left, 16..31 right) */
      for (t = 0; t < 32; ++t) {
        int lx = ((t & 16) ? 4 : 0) + (t & 3);
        int ly = (t >> 2) & 3;
        int px = bx * 8 + lx;
        int py = by * 4 + ly;
        if (px >= w) px = w - 1;
        if (py >= h) py = h - 1;
        linear[t] = src[py * w + px];
        if (allow_alpha && obs_argb_a(linear[t]) < 128u) {
          has_alpha = 1;
        }
      }

      /* Mode bit 127 = 1 (CC_MIXED), bit 124 = has_alpha */
      obs_fxt1_write_bits(cc, 127, 1, 1u);
      obs_fxt1_write_bits(cc, 124, 1, has_alpha ? 1u : 0u);

      for (half = 0; half < 2; ++half) {
        uint32_t min_r = 255u, min_g = 255u, min_b = 255u;
        uint32_t max_r = 0u,   max_g = 0u,   max_b = 0u;
        int opaque_cnt = 0;
        int k;
        uint32_t r0_5, g0_5, b0_5, r1_5, g1_5, b1_5, g1_lsb;
        uint32_t r0, g0, b0, r1, g1, b1;
        int base0 = 64 + half * 30;
        int base1 = base0 + 15;

        for (k = 0; k < 16; ++k) {
          uint32_t px = linear[half * 16 + k];
          if (has_alpha && obs_argb_a(px) < 128u) continue;
          {
            uint32_t r = obs_argb_r(px);
            uint32_t g = obs_argb_g(px);
            uint32_t b = obs_argb_b(px);
            if (r < min_r) min_r = r;
            if (r > max_r) max_r = r;
            if (g < min_g) min_g = g;
            if (g > max_g) max_g = g;
            if (b < min_b) min_b = b;
            if (b > max_b) max_b = b;
            ++opaque_cnt;
          }
        }
        if (opaque_cnt == 0) {
          min_r = min_g = min_b = max_r = max_g = max_b = 0u;
        }

        r0_5 = min_r >> 3; g0_5 = min_g >> 3; b0_5 = min_b >> 3;
        r1_5 = max_r >> 3; g1_5 = max_g >> 3; b1_5 = max_b >> 3;
        g1_lsb = (max_g >> 2) & 1u;

        obs_fxt1_write_bits(cc, base0,      5, b0_5);
        obs_fxt1_write_bits(cc, base0 + 5,  5, g0_5);
        obs_fxt1_write_bits(cc, base0 + 10, 5, r0_5);
        obs_fxt1_write_bits(cc, base1,      5, b1_5);
        obs_fxt1_write_bits(cc, base1 + 5,  5, g1_5);
        obs_fxt1_write_bits(cc, base1 + 10, 5, r1_5);
        obs_fxt1_write_bits(cc, 125 + half, 1, g1_lsb);

        r0 = obs_expand5(r0_5); b0 = obs_expand5(b0_5);
        r1 = obs_expand5(r1_5); b1 = obs_expand5(b1_5);
        g1 = obs_expand6((g1_5 << 1) | g1_lsb);

        if (has_alpha) {
          uint32_t pal_r[3], pal_g[3], pal_b[3];
          g0 = obs_expand5(g0_5);
          pal_r[0] = r0; pal_g[0] = g0; pal_b[0] = b0;
          pal_r[1] = (r0 + r1) / 2u; pal_g[1] = (g0 + g1) / 2u; pal_b[1] = (b0 + b1) / 2u;
          pal_r[2] = r1; pal_g[2] = g1; pal_b[2] = b1;

          for (k = 0; k < 16; ++k) {
            uint32_t px = linear[half * 16 + k];
            uint32_t best = 3u;
            if (obs_argb_a(px) >= 128u) {
              uint32_t pr = obs_argb_r(px), pg = obs_argb_g(px), pb = obs_argb_b(px);
              uint32_t best_d = 0xFFFFFFFFu;
              uint32_t j;
              for (j = 0u; j < 3u; ++j) {
                uint32_t d = obs_color_dist_sq(pr, pg, pb, pal_r[j], pal_g[j], pal_b[j]);
                if (d < best_d) { best_d = d; best = j; }
              }
            }
            obs_fxt1_write_bits(cc, (half * 16 + k) * 2, 2, best);
          }
        } else {
          uint32_t pal_r[4], pal_g[4], pal_b[4];
          uint32_t idx0 = 0u;
          /* Determine texel 0 index first so selb (bit 1 of idx0) is exact */
          {
            uint32_t px0 = linear[half * 16];
            uint32_t pr = obs_argb_r(px0), pg = obs_argb_g(px0), pb = obs_argb_b(px0);
            uint32_t best_d = 0xFFFFFFFFu;
            uint32_t j;
            g0 = obs_expand5(g0_5);
            for (j = 0u; j < 4u; ++j) {
              uint32_t lr = ((3u - j) * r0 + j * r1 + 1u) / 3u;
              uint32_t lg = ((3u - j) * g0 + j * g1 + 1u) / 3u;
              uint32_t lb = ((3u - j) * b0 + j * b1 + 1u) / 3u;
              uint32_t d = obs_color_dist_sq(pr, pg, pb, lr, lg, lb);
              if (d < best_d) { best_d = d; idx0 = j; }
            }
          }
          g0 = obs_expand6((g0_5 << 1) | (g1_lsb ^ ((idx0 >> 1) & 1u)));
          {
            uint32_t j;
            for (j = 0u; j < 4u; ++j) {
              pal_r[j] = ((3u - j) * r0 + j * r1 + 1u) / 3u;
              pal_g[j] = ((3u - j) * g0 + j * g1 + 1u) / 3u;
              pal_b[j] = ((3u - j) * b0 + j * b1 + 1u) / 3u;
            }
          }
          obs_fxt1_write_bits(cc, (half * 16) * 2, 2, idx0);
          for (k = 1; k < 16; ++k) {
            uint32_t px = linear[half * 16 + k];
            uint32_t pr = obs_argb_r(px), pg = obs_argb_g(px), pb = obs_argb_b(px);
            uint32_t best = 0u;
            uint32_t best_d = 0xFFFFFFFFu;
            uint32_t j;
            for (j = 0u; j < 4u; ++j) {
              uint32_t d = obs_color_dist_sq(pr, pg, pb, pal_r[j], pal_g[j], pal_b[j]);
              if (d < best_d) { best_d = d; best = j; }
            }
            obs_fxt1_write_bits(cc, (half * 16 + k) * 2, 2, best);
          }
        }
      }

      memcpy(dst, cc, 16);
      dst += 16;
    }
  }
}

#ifdef __cplusplus
}
#endif

#endif /* OBS_TEXGEN_H */
