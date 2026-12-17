/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * obs_hud.h - Compact 5x7 ASCII Bitmap Font & RGB565 LFB Drawing Primitives
 * for The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * Targets GR_LFB_WRITE_ONLY RGB565 buffers while strictly honoring
 * GrLfbInfo_t::strideInBytes. Pure C99 & C++20 compatible.
 */
#ifndef OBS_HUD_H
#define OBS_HUD_H

#include <stddef.h>
#include <stdint.h>

#include "obs_math.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ObsLfbSurface {
  void*    lfb_ptr;
  uint32_t stride_bytes;
  int      width;
  int      height;
} ObsLfbSurface;

static inline uint16_t obs_rgb565(uint32_t r, uint32_t g, uint32_t b) {
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

#define OBS_COL565_AMBER    ((uint16_t)0xFD20u)
#define OBS_COL565_GOLD     ((uint16_t)0xFEA8u)
#define OBS_COL565_CHROME   ((uint16_t)0xD6BAu)
#define OBS_COL565_CYAN     ((uint16_t)0x479Fu)
#define OBS_COL565_OBSIDIAN ((uint16_t)0x1083u)
#define OBS_COL565_DIM      ((uint16_t)0x39E7u)
#define OBS_COL565_RED      ((uint16_t)0xF8A4u)
#define OBS_COL565_GREEN    ((uint16_t)0x47E8u)
#define OBS_COL565_WHITE    ((uint16_t)0xFFFFu)

/* 5x7 bitmap font for ASCII 32..95 (lowercase mapped to uppercase).
 * Each glyph has 7 rows; bits 4..0 represent columns left-to-right.
 */
static const uint8_t kObsFont5x7[64][7] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32 ' ' */
  {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* 33 '!' */
  {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}, /* 34 '"' */
  {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, /* 35 '#' */
  {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* 36 '$' */
  {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* 37 '%' */
  {0x08,0x14,0x14,0x08,0x15,0x12,0x0D}, /* 38 '&' */
  {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, /* 39 '\'' */
  {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* 40 '(' */
  {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* 41 ')' */
  {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* 42 '*' */
  {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* 43 '+' */
  {0x00,0x00,0x00,0x00,0x00,0x04,0x08}, /* 44 ',' */
  {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* 45 '-' */
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* 46 '.' */
  {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, /* 47 '/' */
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 48 '0' */
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 49 '1' */
  {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* 50 '2' */
  {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E}, /* 51 '3' */
  {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 52 '4' */
  {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 53 '5' */
  {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 54 '6' */
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 55 '7' */
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 56 '8' */
  {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 57 '9' */
  {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, /* 58 ':' */
  {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* 59 ';' */
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* 60 '<' */
  {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* 61 '=' */
  {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* 62 '>' */
  {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* 63 '?' */
  {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, /* 64 '@' */
  {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 65 'A' */
  {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 66 'B' */
  {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 67 'C' */
  {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* 68 'D' */
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 69 'E' */
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 70 'F' */
  {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 71 'G' */
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 72 'H' */
  {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 73 'I' */
  {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}, /* 74 'J' */
  {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 75 'K' */
  {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 76 'L' */
  {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 77 'M' */
  {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* 78 'N' */
  {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 79 'O' */
  {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 80 'P' */
  {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 81 'Q' */
  {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 82 'R' */
  {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* 83 'S' */
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 84 'T' */
  {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 85 'U' */
  {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* 86 'V' */
  {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* 87 'W' */
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 88 'X' */
  {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* 89 'Y' */
  {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 90 'Z' */
  {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* 91 '[' */
  {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, /* 92 '\\' */
  {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* 93 ']' */
  {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* 94 '^' */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}  /* 95 '_' */
};

static inline void obs_lfb_plot(const ObsLfbSurface* s, int x, int y,
                                uint16_t color) {
  uint8_t* row;
  if (!s || !s->lfb_ptr) return;
  if (x < 0 || y < 0 || x >= s->width || y >= s->height) return;
  row = (uint8_t*)s->lfb_ptr + (size_t)y * (size_t)s->stride_bytes;
  ((uint16_t*)row)[x] = color;
}

static inline void obs_lfb_line(const ObsLfbSurface* s, int x0, int y0,
                                int x1, int y1, uint16_t color) {
  int dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
  int dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
  int sx = (x0 < x1) ? 1 : -1;
  int sy = (y0 < y1) ? 1 : -1;
  int err = dx - dy;

  for (;;) {
    int e2;
    obs_lfb_plot(s, x0, y0, color);
    if (x0 == x1 && y0 == y1) break;
    e2 = err * 2;
    if (e2 > -dy) {
      err -= dy;
      x0 += sx;
    }
    if (e2 < dx) {
      err += dx;
      y0 += sy;
    }
  }
}

static inline void obs_lfb_rect(const ObsLfbSurface* s, int x, int y,
                                int w, int h, uint16_t color, int filled) {
  int px, py;
  if (!s || !s->lfb_ptr || w <= 0 || h <= 0) return;

  if (filled) {
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > s->width) ? s->width : (x + w);
    int y1 = (y + h > s->height) ? s->height : (y + h);
    for (py = y0; py < y1; ++py) {
      uint16_t* row = (uint16_t*)((uint8_t*)s->lfb_ptr +
                                  (size_t)py * (size_t)s->stride_bytes);
      for (px = x0; px < x1; ++px) {
        row[px] = color;
      }
    }
  } else {
    obs_lfb_line(s, x,         y,         x + w - 1, y,         color);
    obs_lfb_line(s, x,         y + h - 1, x + w - 1, y + h - 1, color);
    obs_lfb_line(s, x,         y,         x,         y + h - 1, color);
    obs_lfb_line(s, x + w - 1, y,         x + w - 1, y + h - 1, color);
  }
}

static inline void obs_lfb_text(const ObsLfbSurface* s, int x, int y,
                                const char* text, uint16_t color, int scale) {
  int cx = x;
  int cy = y;
  if (!s || !s->lfb_ptr || !text) return;
  if (scale < 1) scale = 1;

  while (*text) {
    unsigned char ch = (unsigned char)*text++;
    if (ch == '\n') {
      cx = x;
      cy += 9 * scale;
      continue;
    }
    if (ch >= 'a' && ch <= 'z') {
      ch = (unsigned char)(ch - 'a' + 'A');
    }
    if (ch < 32u || ch > 95u) {
      ch = ' ';
    }
    {
      int row, col, sy, sx;
      const uint8_t* glyph = kObsFont5x7[ch - 32u];
      for (row = 0; row < 7; ++row) {
        uint8_t bits = glyph[row];
        for (col = 0; col < 5; ++col) {
          if (bits & (1u << (4 - col))) {
            for (sy = 0; sy < scale; ++sy) {
              for (sx = 0; sx < scale; ++sx) {
                obs_lfb_plot(s, cx + col * scale + sx,
                             cy + row * scale + sy, color);
              }
            }
          }
        }
      }
    }
    cx += 6 * scale;
  }
}

/* Framed oscilloscope waveform (samples in [-1.0, +1.0]). */
static inline void obs_lfb_oscilloscope(const ObsLfbSurface* s,
                                        int x, int y, int w, int h,
                                        const float* samples, int sample_count,
                                        uint16_t border_col,
                                        uint16_t trace_col) {
  int i;
  int mid_y;
  int prev_x = 0, prev_y = 0;
  if (!s || !s->lfb_ptr || w < 4 || h < 4) return;

  obs_lfb_rect(s, x, y, w, h, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(s, x, y, w, h, border_col, 0);

  mid_y = y + h / 2;
  obs_lfb_line(s, x + 1, mid_y, x + w - 2, mid_y, OBS_COL565_DIM);

  if (!samples || sample_count < 2) return;
  for (i = 0; i < sample_count; ++i) {
    int px = x + 2 + (i * (w - 5)) / (sample_count - 1);
    float v = obs_clampf(samples[i], -1.0f, 1.0f);
    int py = mid_y - (int)(v * (float)(h / 2 - 2));
    if (i > 0) {
      obs_lfb_line(s, prev_x, prev_y, px, py, trace_col);
    }
    prev_x = px;
    prev_y = py;
  }
}

/* Framed top-down radar minimap with camera arrow & optional POI markers
 * (poi_xz is packed as [x0, z0, x1, z1, ...]).
 */
static inline void obs_lfb_minimap(const ObsLfbSurface* s,
                                   int x, int y, int w, int h,
                                   float cam_x, float cam_z, float cam_yaw,
                                   float world_radius,
                                   const float* poi_xz, int poi_count,
                                   uint16_t border_col,
                                   uint16_t cam_col,
                                   uint16_t poi_col) {
  int cx, cy, rx, ry, i;
  if (!s || !s->lfb_ptr || w < 8 || h < 8) return;
  if (world_radius < OBS_EPSILON) world_radius = 1.0f;

  obs_lfb_rect(s, x, y, w, h, OBS_COL565_OBSIDIAN, 1);
  obs_lfb_rect(s, x, y, w, h, border_col, 0);

  cx = x + w / 2;
  cy = y + h / 2;
  rx = (w - 6) / 2;
  ry = (h - 6) / 2;

  /* Crosshairs */
  obs_lfb_line(s, x + 2, cy, x + w - 3, cy, OBS_COL565_DIM);
  obs_lfb_line(s, cx, y + 2, cx, y + h - 3, OBS_COL565_DIM);

  /* Points of interest */
  if (poi_xz && poi_count > 0) {
    for (i = 0; i < poi_count; ++i) {
      float nx = obs_clampf(poi_xz[i * 2 + 0] / world_radius, -1.0f, 1.0f);
      float nz = obs_clampf(poi_xz[i * 2 + 1] / world_radius, -1.0f, 1.0f);
      int px = cx + (int)(nx * (float)rx);
      int py = cy - (int)(nz * (float)ry);
      obs_lfb_rect(s, px - 1, py - 1, 3, 3, poi_col, 1);
    }
  }

  /* Camera marker & heading arrow */
  {
    float nx = obs_clampf(cam_x / world_radius, -1.0f, 1.0f);
    float nz = obs_clampf(cam_z / world_radius, -1.0f, 1.0f);
    int px = cx + (int)(nx * (float)rx);
    int py = cy - (int)(nz * (float)ry);
    int ax = px + (int)(obs_sinf(cam_yaw) * 6.0f);
    int ay = py - (int)(obs_cosf(cam_yaw) * 6.0f);
    obs_lfb_rect(s, px - 1, py - 1, 3, 3, cam_col, 1);
    obs_lfb_line(s, px, py, ax, ay, cam_col);
  }
}

#ifdef __cplusplus
}
#endif

#endif /* OBS_HUD_H */
