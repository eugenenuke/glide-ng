/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * obs_geom.h - Procedural 3D Mesh Builders & Shadow-Volume Extruder
 * for The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * All meshes are heap-allocated to stay safe inside DOS/32 CauseWay's 64 KB
 * stack. Pure C99 & C++20 compatible.
 */
#ifndef OBS_GEOM_H
#define OBS_GEOM_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "obs_math.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ObsVertex {
  ObsVec3 pos;
  ObsVec3 normal;
  float u;
  float v;
  uint32_t color; /* 0xAARRGGBB */
} ObsVertex;

typedef struct ObsMesh {
  ObsVertex* verts;
  uint32_t* indices;
  uint32_t vert_count;
  uint32_t vert_cap;
  uint32_t index_count;
  uint32_t index_cap;
} ObsMesh;

static inline void obs_mesh_init(ObsMesh* m) {
  if (!m) return;
  m->verts = NULL;
  m->indices = NULL;
  m->vert_count = 0u;
  m->vert_cap = 0u;
  m->index_count = 0u;
  m->index_cap = 0u;
}

static inline void obs_mesh_clear(ObsMesh* m) {
  if (!m) return;
  m->vert_count = 0u;
  m->index_count = 0u;
}

static inline void obs_mesh_free(ObsMesh* m) {
  if (!m) return;
  free(m->verts);
  free(m->indices);
  obs_mesh_init(m);
}

static inline int obs_mesh_reserve(ObsMesh* m, uint32_t vcap, uint32_t icap) {
  if (!m) return 0;
  if (vcap > m->vert_cap) {
    uint32_t next = (m->vert_cap == 0u) ? 64u : m->vert_cap;
    ObsVertex* nv;
    while (next < vcap) next *= 2u;
    nv = (ObsVertex*)realloc(m->verts, (size_t)next * sizeof(ObsVertex));
    if (!nv) return 0;
    m->verts = nv;
    m->vert_cap = next;
  }
  if (icap > m->index_cap) {
    uint32_t next = (m->index_cap == 0u) ? 128u : m->index_cap;
    uint32_t* ni;
    while (next < icap) next *= 2u;
    ni = (uint32_t*)realloc(m->indices, (size_t)next * sizeof(uint32_t));
    if (!ni) return 0;
    m->indices = ni;
    m->index_cap = next;
  }
  return 1;
}

static inline uint32_t obs_mesh_push_vert(ObsMesh* m, ObsVec3 pos,
                                          ObsVec3 normal, float u, float v,
                                          uint32_t color) {
  ObsVertex vert;
  if (!obs_mesh_reserve(m, m->vert_count + 1u, m->index_count)) {
    return 0u;
  }
  vert.pos = pos;
  vert.normal = obs_vec3_normalize(normal);
  vert.u = u;
  vert.v = v;
  vert.color = color;
  m->verts[m->vert_count] = vert;
  return m->vert_count++;
}

static inline int obs_mesh_push_tri(ObsMesh* m, uint32_t a, uint32_t b,
                                    uint32_t c) {
  if (!obs_mesh_reserve(m, m->vert_count, m->index_count + 3u)) {
    return 0;
  }
  m->indices[m->index_count++] = a;
  m->indices[m->index_count++] = b;
  m->indices[m->index_count++] = c;
  return 1;
}

static inline int obs_mesh_push_quad(ObsMesh* m, uint32_t a, uint32_t b,
                                     uint32_t c, uint32_t d) {
  return obs_mesh_push_tri(m, a, b, c) && obs_mesh_push_tri(m, a, c, d);
}

static inline void obs_mesh_transform(ObsMesh* m, ObsMat4 xform) {
  uint32_t i;
  if (!m) return;
  for (i = 0u; i < m->vert_count; ++i) {
    m->verts[i].pos = obs_mat4_transform_point(xform, m->verts[i].pos);
    m->verts[i].normal =
        obs_vec3_normalize(obs_mat4_transform_dir(xform, m->verts[i].normal));
  }
}

/* --- 1. Axis-Aligned Box centered at `center` with full extents (sx, sy, sz) --- */
static inline int obs_mesh_append_box(ObsMesh* m, ObsVec3 center,
                                      float sx, float sy, float sz,
                                      uint32_t color) {
  float hx = sx * 0.5f;
  float hy = sy * 0.5f;
  float hz = sz * 0.5f;
  static const float kFaceN[6][3] = {
    { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f},
    { 1.0f,  0.0f,  0.0f}, {-1.0f,  0.0f,  0.0f},
    { 0.0f,  1.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}
  };
  static const float kFaceP[6][4][3] = {
    {{-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1}}, /* +Z */
    {{ 1,-1,-1}, {-1,-1,-1}, {-1, 1,-1}, { 1, 1,-1}}, /* -Z */
    {{ 1,-1, 1}, { 1,-1,-1}, { 1, 1,-1}, { 1, 1, 1}}, /* +X */
    {{-1,-1,-1}, {-1,-1, 1}, {-1, 1, 1}, {-1, 1,-1}}, /* -X */
    {{-1, 1, 1}, { 1, 1, 1}, { 1, 1,-1}, {-1, 1,-1}}, /* +Y */
    {{-1,-1,-1}, { 1,-1,-1}, { 1,-1, 1}, {-1,-1, 1}}  /* -Y */
  };
  static const float kFaceUV[4][2] = {
    {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}
  };
  int f;

  if (!obs_mesh_reserve(m, m->vert_count + 24u, m->index_count + 36u)) {
    return 0;
  }
  for (f = 0; f < 6; ++f) {
    uint32_t base = m->vert_count;
    ObsVec3 n = obs_vec3(kFaceN[f][0], kFaceN[f][1], kFaceN[f][2]);
    int k;
    for (k = 0; k < 4; ++k) {
      ObsVec3 p = obs_vec3(center.x + kFaceP[f][k][0] * hx,
                           center.y + kFaceP[f][k][1] * hy,
                           center.z + kFaceP[f][k][2] * hz);
      obs_mesh_push_vert(m, p, n, kFaceUV[k][0], kFaceUV[k][1], color);
    }
    obs_mesh_push_quad(m, base + 0u, base + 1u, base + 2u, base + 3u);
  }
  return 1;
}

/* --- 2. Chamfered Pillar (octagonal shaft with plinth & capital) --- */
static inline int obs_mesh_append_chamfered_pillar(ObsMesh* m, ObsVec3 base_pos,
                                                   float radius, float height,
                                                   float chamfer,
                                                   uint32_t color) {
  float r = radius;
  float c = obs_clampf(chamfer, 0.05f * r, 0.45f * r);
  float a = r - c;
  float px[8], pz[8];
  int i;
  uint32_t top_center, bot_center;

  px[0] = -a; pz[0] =  r;
  px[1] =  a; pz[1] =  r;
  px[2] =  r; pz[2] =  a;
  px[3] =  r; pz[3] = -a;
  px[4] =  a; pz[4] = -r;
  px[5] = -a; pz[5] = -r;
  px[6] = -r; pz[6] = -a;
  px[7] = -r; pz[7] =  a;

  if (!obs_mesh_reserve(m, m->vert_count + 64u, m->index_count + 96u)) {
    return 0;
  }

  for (i = 0; i < 8; ++i) {
    int j = (i + 1) & 7;
    ObsVec3 p0 = obs_vec3(base_pos.x + px[i], base_pos.y, base_pos.z + pz[i]);
    ObsVec3 p1 = obs_vec3(base_pos.x + px[j], base_pos.y, base_pos.z + pz[j]);
    ObsVec3 p2 = obs_vec3(base_pos.x + px[j], base_pos.y + height, base_pos.z + pz[j]);
    ObsVec3 p3 = obs_vec3(base_pos.x + px[i], base_pos.y + height, base_pos.z + pz[i]);
    ObsVec3 edge = obs_vec3_sub(p1, p0);
    ObsVec3 n = obs_vec3_normalize(obs_vec3_cross(edge, obs_vec3(0.0f, 1.0f, 0.0f)));
    float u0 = (float)i / 8.0f;
    float u1 = (float)(i + 1) / 8.0f;
    uint32_t v0 = obs_mesh_push_vert(m, p0, n, u0, 1.0f, color);
    uint32_t v1 = obs_mesh_push_vert(m, p1, n, u1, 1.0f, color);
    uint32_t v2 = obs_mesh_push_vert(m, p2, n, u1, 0.0f, color);
    uint32_t v3 = obs_mesh_push_vert(m, p3, n, u0, 0.0f, color);
    obs_mesh_push_quad(m, v0, v1, v2, v3);
  }

  top_center = obs_mesh_push_vert(
      m, obs_vec3(base_pos.x, base_pos.y + height, base_pos.z),
      obs_vec3(0.0f, 1.0f, 0.0f), 0.5f, 0.5f, color);
  bot_center = obs_mesh_push_vert(
      m, base_pos, obs_vec3(0.0f, -1.0f, 0.0f), 0.5f, 0.5f, color);

  for (i = 0; i < 8; ++i) {
    int j = (i + 1) & 7;
    uint32_t t0 = obs_mesh_push_vert(
        m, obs_vec3(base_pos.x + px[i], base_pos.y + height, base_pos.z + pz[i]),
        obs_vec3(0.0f, 1.0f, 0.0f), 0.5f + px[i] / (2.0f * r), 0.5f + pz[i] / (2.0f * r), color);
    uint32_t t1 = obs_mesh_push_vert(
        m, obs_vec3(base_pos.x + px[j], base_pos.y + height, base_pos.z + pz[j]),
        obs_vec3(0.0f, 1.0f, 0.0f), 0.5f + px[j] / (2.0f * r), 0.5f + pz[j] / (2.0f * r), color);
    uint32_t b0 = obs_mesh_push_vert(
        m, obs_vec3(base_pos.x + px[i], base_pos.y, base_pos.z + pz[i]),
        obs_vec3(0.0f, -1.0f, 0.0f), 0.5f + px[i] / (2.0f * r), 0.5f + pz[i] / (2.0f * r), color);
    uint32_t b1 = obs_mesh_push_vert(
        m, obs_vec3(base_pos.x + px[j], base_pos.y, base_pos.z + pz[j]),
        obs_vec3(0.0f, -1.0f, 0.0f), 0.5f + px[j] / (2.0f * r), 0.5f + pz[j] / (2.0f * r), color);
    obs_mesh_push_tri(m, top_center, t0, t1);
    obs_mesh_push_tri(m, bot_center, b1, b0);
  }
  return 1;
}

/* --- 3. Fluted Column (sinusoidal radial flutes + vertical stacks) --- */
static inline int obs_mesh_append_fluted_column(ObsMesh* m, ObsVec3 base_pos,
                                                float radius, float height,
                                                int flutes, int segs,
                                                uint32_t color) {
  int rings = 4;
  int r_idx, s_idx;
  uint32_t base_v;
  if (segs < 8) segs = 8;
  if (flutes < 0) flutes = 0;

  if (!obs_mesh_reserve(m, m->vert_count + (uint32_t)((rings + 1) * (segs + 1)),
                        m->index_count + (uint32_t)(rings * segs * 6))) {
    return 0;
  }

  base_v = m->vert_count;
  for (r_idx = 0; r_idx <= rings; ++r_idx) {
    float v = (float)r_idx / (float)rings;
    float y = base_pos.y + v * height;
    /* Subtle entasis taper + plinth/capital flare */
    float flare = (r_idx == 0 || r_idx == rings) ? 1.12f : (1.0f - 0.06f * v);
    for (s_idx = 0; s_idx <= segs; ++s_idx) {
      float u = (float)s_idx / (float)segs;
      float ang = u * OBS_TWO_PI;
      float flute_mod = (flutes > 0 && r_idx > 0 && r_idx < rings)
                            ? (1.0f - 0.07f * obs_fabsf(obs_sinf(ang * (float)flutes * 0.5f)))
                            : 1.0f;
      float rad = radius * flare * flute_mod;
      float ca = obs_cosf(ang);
      float sa = obs_sinf(ang);
      ObsVec3 p = obs_vec3(base_pos.x + ca * rad, y, base_pos.z + sa * rad);
      ObsVec3 n = obs_vec3(ca, 0.0f, sa);
      obs_mesh_push_vert(m, p, n, u * 2.0f, 1.0f - v, color);
    }
  }

  for (r_idx = 0; r_idx < rings; ++r_idx) {
    for (s_idx = 0; s_idx < segs; ++s_idx) {
      uint32_t row0 = base_v + (uint32_t)(r_idx * (segs + 1) + s_idx);
      uint32_t row1 = base_v + (uint32_t)((r_idx + 1) * (segs + 1) + s_idx);
      obs_mesh_push_quad(m, row0, row1, row1 + 1u, row0 + 1u);
    }
  }
  return 1;
}

/* --- 4. Vaulted Arch (semicircular observatory arch in XY plane, extruded Z) --- */
static inline int obs_mesh_append_vaulted_arch(ObsMesh* m, ObsVec3 center,
                                               float inner_r, float outer_r,
                                               float depth, int segs,
                                               uint32_t color) {
  float hz = depth * 0.5f;
  int i;
  if (segs < 4) segs = 4;

  for (i = 0; i < segs; ++i) {
    float t0 = (float)i / (float)segs;
    float t1 = (float)(i + 1) / (float)segs;
    float a0 = t0 * OBS_PI;
    float a1 = t1 * OBS_PI;
    float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
    float c1 = obs_cosf(a1), s1 = obs_sinf(a1);

    ObsVec3 in0f  = obs_vec3(center.x + c0 * inner_r, center.y + s0 * inner_r, center.z + hz);
    ObsVec3 out0f = obs_vec3(center.x + c0 * outer_r, center.y + s0 * outer_r, center.z + hz);
    ObsVec3 out1f = obs_vec3(center.x + c1 * outer_r, center.y + s1 * outer_r, center.z + hz);
    ObsVec3 in1f  = obs_vec3(center.x + c1 * inner_r, center.y + s1 * inner_r, center.z + hz);

    ObsVec3 in0b  = obs_vec3(in0f.x,  in0f.y,  center.z - hz);
    ObsVec3 out0b = obs_vec3(out0f.x, out0f.y, center.z - hz);
    ObsVec3 out1b = obs_vec3(out1f.x, out1f.y, center.z - hz);
    ObsVec3 in1b  = obs_vec3(in1f.x,  in1f.y,  center.z - hz);

    uint32_t v0, v1, v2, v3;
    ObsVec3 n_front = obs_vec3(0.0f, 0.0f, 1.0f);
    ObsVec3 n_back  = obs_vec3(0.0f, 0.0f, -1.0f);
    ObsVec3 n_out0  = obs_vec3(c0, s0, 0.0f);
    ObsVec3 n_out1  = obs_vec3(c1, s1, 0.0f);
    ObsVec3 n_in0   = obs_vec3(-c0, -s0, 0.0f);
    ObsVec3 n_in1   = obs_vec3(-c1, -s1, 0.0f);

    /* Front face */
    v0 = obs_mesh_push_vert(m, in0f,  n_front, t0, 1.0f, color);
    v1 = obs_mesh_push_vert(m, out0f, n_front, t0, 0.0f, color);
    v2 = obs_mesh_push_vert(m, out1f, n_front, t1, 0.0f, color);
    v3 = obs_mesh_push_vert(m, in1f,  n_front, t1, 1.0f, color);
    obs_mesh_push_quad(m, v0, v1, v2, v3);

    /* Back face */
    v0 = obs_mesh_push_vert(m, out0b, n_back, t0, 0.0f, color);
    v1 = obs_mesh_push_vert(m, in0b,  n_back, t0, 1.0f, color);
    v2 = obs_mesh_push_vert(m, in1b,  n_back, t1, 1.0f, color);
    v3 = obs_mesh_push_vert(m, out1b, n_back, t1, 0.0f, color);
    obs_mesh_push_quad(m, v0, v1, v2, v3);

    /* Outer rim */
    v0 = obs_mesh_push_vert(m, out0f, n_out0, t0, 0.0f, color);
    v1 = obs_mesh_push_vert(m, out0b, n_out0, t0, 1.0f, color);
    v2 = obs_mesh_push_vert(m, out1b, n_out1, t1, 1.0f, color);
    v3 = obs_mesh_push_vert(m, out1f, n_out1, t1, 0.0f, color);
    obs_mesh_push_quad(m, v0, v1, v2, v3);

    /* Inner soffit */
    v0 = obs_mesh_push_vert(m, in0b, n_in0, t0, 1.0f, color);
    v1 = obs_mesh_push_vert(m, in0f, n_in0, t0, 0.0f, color);
    v2 = obs_mesh_push_vert(m, in1f, n_in1, t1, 0.0f, color);
    v3 = obs_mesh_push_vert(m, in1b, n_in1, t1, 1.0f, color);
    obs_mesh_push_quad(m, v0, v1, v2, v3);
  }
  return 1;
}

/* --- 5. Observatory Dome (hemisphere; inward_normals=1 for interior sky dome) --- */
static inline int obs_mesh_append_dome(ObsMesh* m, ObsVec3 center,
                                       float radius, int rings, int sectors,
                                       int inward_normals, uint32_t color) {
  int r, s;
  uint32_t base_v;
  if (rings < 3) rings = 3;
  if (sectors < 6) sectors = 6;

  if (!obs_mesh_reserve(m, m->vert_count + (uint32_t)((rings + 1) * (sectors + 1)),
                        m->index_count + (uint32_t)(rings * sectors * 6))) {
    return 0;
  }

  base_v = m->vert_count;
  for (r = 0; r <= rings; ++r) {
    float v = (float)r / (float)rings;
    float phi = v * OBS_HALF_PI; /* 0 = equator, PI/2 = zenith */
    float cp = obs_cosf(phi);
    float sp = obs_sinf(phi);
    for (s = 0; s <= sectors; ++s) {
      float u = (float)s / (float)sectors;
      float theta = u * OBS_TWO_PI;
      float ct = obs_cosf(theta);
      float st = obs_sinf(theta);
      ObsVec3 n = obs_vec3(cp * ct, sp, cp * st);
      ObsVec3 p = obs_vec3_add(center, obs_vec3_scale(n, radius));
      if (inward_normals) n = obs_vec3_neg(n);
      obs_mesh_push_vert(m, p, n, u * 4.0f, 1.0f - v, color);
    }
  }

  for (r = 0; r < rings; ++r) {
    for (s = 0; s < sectors; ++s) {
      uint32_t i0 = base_v + (uint32_t)(r * (sectors + 1) + s);
      uint32_t i1 = base_v + (uint32_t)((r + 1) * (sectors + 1) + s);
      if (inward_normals) {
        obs_mesh_push_quad(m, i0, i0 + 1u, i1 + 1u, i1);
      } else {
        obs_mesh_push_quad(m, i0, i1, i1 + 1u, i0 + 1u);
      }
    }
  }
  return 1;
}

/* --- 6. Torus (lies in XZ plane around Y axis) --- */
static inline int obs_mesh_append_torus(ObsMesh* m, ObsVec3 center,
                                        float major_r, float minor_r,
                                        int major_segs, int minor_segs,
                                        uint32_t color) {
  int i, j;
  uint32_t base_v;
  if (major_segs < 6) major_segs = 6;
  if (minor_segs < 4) minor_segs = 4;

  if (!obs_mesh_reserve(
          m, m->vert_count + (uint32_t)((major_segs + 1) * (minor_segs + 1)),
          m->index_count + (uint32_t)(major_segs * minor_segs * 6))) {
    return 0;
  }

  base_v = m->vert_count;
  for (i = 0; i <= major_segs; ++i) {
    float u = (float)i / (float)major_segs;
    float theta = u * OBS_TWO_PI;
    float ct = obs_cosf(theta);
    float st = obs_sinf(theta);
    for (j = 0; j <= minor_segs; ++j) {
      float v = (float)j / (float)minor_segs;
      float phi = v * OBS_TWO_PI;
      float cp = obs_cosf(phi);
      float sp = obs_sinf(phi);
      float ring_r = major_r + minor_r * cp;
      ObsVec3 p = obs_vec3(center.x + ring_r * ct,
                           center.y + minor_r * sp,
                           center.z + ring_r * st);
      ObsVec3 n = obs_vec3(cp * ct, sp, cp * st);
      obs_mesh_push_vert(m, p, n, u * 4.0f, v, color);
    }
  }

  for (i = 0; i < major_segs; ++i) {
    for (j = 0; j < minor_segs; ++j) {
      uint32_t r0 = base_v + (uint32_t)(i * (minor_segs + 1) + j);
      uint32_t r1 = base_v + (uint32_t)((i + 1) * (minor_segs + 1) + j);
      obs_mesh_push_quad(m, r0, r0 + 1u, r1 + 1u, r1);
    }
  }
  return 1;
}

/* --- 7. Gear Wheel (with involute-style teeth & inner hub bore, in XY plane) --- */
static inline int obs_mesh_append_gear(ObsMesh* m, ObsVec3 center,
                                       float inner_r, float outer_r,
                                       float tooth_depth, float thickness,
                                       int teeth, uint32_t color) {
  float hz = thickness * 0.5f;
  float r1 = outer_r;
  float r2 = outer_r + tooth_depth;
  int i;
  if (teeth < 4) teeth = 4;

  for (i = 0; i < teeth; ++i) {
    float a0 = ((float)i + 0.00f) * OBS_TWO_PI / (float)teeth;
    float a1 = ((float)i + 0.25f) * OBS_TWO_PI / (float)teeth;
    float a2 = ((float)i + 0.50f) * OBS_TWO_PI / (float)teeth;
    float a3 = ((float)i + 0.75f) * OBS_TWO_PI / (float)teeth;
    float a4 = ((float)i + 1.00f) * OBS_TWO_PI / (float)teeth;

    float angs[5];
    float rads[5];
    int s;
    angs[0] = a0; rads[0] = r1;
    angs[1] = a1; rads[1] = r2;
    angs[2] = a2; rads[2] = r2;
    angs[3] = a3; rads[3] = r1;
    angs[4] = a4; rads[4] = r1;

    for (s = 0; s < 4; ++s) {
      float c0 = obs_cosf(angs[s]),     s0 = obs_sinf(angs[s]);
      float c1 = obs_cosf(angs[s + 1]), s1 = obs_sinf(angs[s + 1]);
      ObsVec3 o0f = obs_vec3(center.x + c0 * rads[s],     center.y + s0 * rads[s],     center.z + hz);
      ObsVec3 o1f = obs_vec3(center.x + c1 * rads[s + 1], center.y + s1 * rads[s + 1], center.z + hz);
      ObsVec3 o0b = obs_vec3(o0f.x, o0f.y, center.z - hz);
      ObsVec3 o1b = obs_vec3(o1f.x, o1f.y, center.z - hz);

      ObsVec3 i0f = obs_vec3(center.x + c0 * inner_r, center.y + s0 * inner_r, center.z + hz);
      ObsVec3 i1f = obs_vec3(center.x + c1 * inner_r, center.y + s1 * inner_r, center.z + hz);
      ObsVec3 i0b = obs_vec3(i0f.x, i0f.y, center.z - hz);
      ObsVec3 i1b = obs_vec3(i1f.x, i1f.y, center.z - hz);

      ObsVec3 edge = obs_vec3_sub(o1f, o0f);
      ObsVec3 n_out = obs_vec3_normalize(obs_vec3(edge.y, -edge.x, 0.0f));
      ObsVec3 n_in  = obs_vec3(-c0, -s0, 0.0f);
      ObsVec3 n_in1 = obs_vec3(-c1, -s1, 0.0f);
      uint32_t v0, v1, v2, v3;
      float u0 = ((float)i + (float)s * 0.25f) / (float)teeth;
      float u1 = ((float)i + (float)(s + 1) * 0.25f) / (float)teeth;

      /* Front face */
      v0 = obs_mesh_push_vert(m, i0f, obs_vec3(0, 0, 1), 0.5f + 0.5f * c0 * (inner_r / r2), 0.5f + 0.5f * s0 * (inner_r / r2), color);
      v1 = obs_mesh_push_vert(m, o0f, obs_vec3(0, 0, 1), 0.5f + 0.5f * c0 * (rads[s] / r2), 0.5f + 0.5f * s0 * (rads[s] / r2), color);
      v2 = obs_mesh_push_vert(m, o1f, obs_vec3(0, 0, 1), 0.5f + 0.5f * c1 * (rads[s + 1] / r2), 0.5f + 0.5f * s1 * (rads[s + 1] / r2), color);
      v3 = obs_mesh_push_vert(m, i1f, obs_vec3(0, 0, 1), 0.5f + 0.5f * c1 * (inner_r / r2), 0.5f + 0.5f * s1 * (inner_r / r2), color);
      obs_mesh_push_quad(m, v0, v1, v2, v3);

      /* Back face */
      v0 = obs_mesh_push_vert(m, o0b, obs_vec3(0, 0, -1), 0.5f + 0.5f * c0 * (rads[s] / r2), 0.5f + 0.5f * s0 * (rads[s] / r2), color);
      v1 = obs_mesh_push_vert(m, i0b, obs_vec3(0, 0, -1), 0.5f + 0.5f * c0 * (inner_r / r2), 0.5f + 0.5f * s0 * (inner_r / r2), color);
      v2 = obs_mesh_push_vert(m, i1b, obs_vec3(0, 0, -1), 0.5f + 0.5f * c1 * (inner_r / r2), 0.5f + 0.5f * s1 * (inner_r / r2), color);
      v3 = obs_mesh_push_vert(m, o1b, obs_vec3(0, 0, -1), 0.5f + 0.5f * c1 * (rads[s + 1] / r2), 0.5f + 0.5f * s1 * (rads[s + 1] / r2), color);
      obs_mesh_push_quad(m, v0, v1, v2, v3);

      /* Outer tooth rim */
      v0 = obs_mesh_push_vert(m, o0f, n_out, u0, 0.0f, color);
      v1 = obs_mesh_push_vert(m, o0b, n_out, u0, 1.0f, color);
      v2 = obs_mesh_push_vert(m, o1b, n_out, u1, 1.0f, color);
      v3 = obs_mesh_push_vert(m, o1f, n_out, u1, 0.0f, color);
      obs_mesh_push_quad(m, v0, v1, v2, v3);

      /* Inner bore */
      v0 = obs_mesh_push_vert(m, i0b, n_in,  u0, 1.0f, color);
      v1 = obs_mesh_push_vert(m, i0f, n_in,  u0, 0.0f, color);
      v2 = obs_mesh_push_vert(m, i1f, n_in1, u1, 0.0f, color);
      v3 = obs_mesh_push_vert(m, i1b, n_in1, u1, 1.0f, color);
      obs_mesh_push_quad(m, v0, v1, v2, v3);
    }
  }
  return 1;
}

/* --- 8. Astrolabe Ring (rectangular cross-section ring in XZ plane) --- */
static inline int obs_mesh_append_astrolabe_ring(ObsMesh* m, ObsVec3 center,
                                                 float inner_r, float outer_r,
                                                 float height, int segs,
                                                 uint32_t color) {
  float hy = height * 0.5f;
  int i;
  if (segs < 8) segs = 8;

  for (i = 0; i < segs; ++i) {
    float u0 = (float)i / (float)segs;
    float u1 = (float)(i + 1) / (float)segs;
    float a0 = u0 * OBS_TWO_PI;
    float a1 = u1 * OBS_TWO_PI;
    float c0 = obs_cosf(a0), s0 = obs_sinf(a0);
    float c1 = obs_cosf(a1), s1 = obs_sinf(a1);

    ObsVec3 o0t = obs_vec3(center.x + c0 * outer_r, center.y + hy, center.z + s0 * outer_r);
    ObsVec3 o0b = obs_vec3(center.x + c0 * outer_r, center.y - hy, center.z + s0 * outer_r);
    ObsVec3 o1t = obs_vec3(center.x + c1 * outer_r, center.y + hy, center.z + s1 * outer_r);
    ObsVec3 o1b = obs_vec3(center.x + c1 * outer_r, center.y - hy, center.z + s1 * outer_r);

    ObsVec3 i0t = obs_vec3(center.x + c0 * inner_r, center.y + hy, center.z + s0 * inner_r);
    ObsVec3 i0b = obs_vec3(center.x + c0 * inner_r, center.y - hy, center.z + s0 * inner_r);
    ObsVec3 i1t = obs_vec3(center.x + c1 * inner_r, center.y + hy, center.z + s1 * inner_r);
    ObsVec3 i1b = obs_vec3(center.x + c1 * inner_r, center.y - hy, center.z + s1 * inner_r);

    uint32_t v0, v1, v2, v3;
    float tu0 = u0 * 4.0f;
    float tu1 = u1 * 4.0f;

    /* Outer face */
    v0 = obs_mesh_push_vert(m, o0b, obs_vec3(c0, 0, s0), tu0, 1.0f, color);
    v1 = obs_mesh_push_vert(m, o1b, obs_vec3(c1, 0, s1), tu1, 1.0f, color);
    v2 = obs_mesh_push_vert(m, o1t, obs_vec3(c1, 0, s1), tu1, 0.0f, color);
    v3 = obs_mesh_push_vert(m, o0t, obs_vec3(c0, 0, s0), tu0, 0.0f, color);
    obs_mesh_push_quad(m, v0, v3, v2, v1);

    /* Inner face */
    v0 = obs_mesh_push_vert(m, i1b, obs_vec3(-c1, 0, -s1), tu1, 1.0f, color);
    v1 = obs_mesh_push_vert(m, i0b, obs_vec3(-c0, 0, -s0), tu0, 1.0f, color);
    v2 = obs_mesh_push_vert(m, i0t, obs_vec3(-c0, 0, -s0), tu0, 0.0f, color);
    v3 = obs_mesh_push_vert(m, i1t, obs_vec3(-c1, 0, -s1), tu1, 0.0f, color);
    obs_mesh_push_quad(m, v0, v3, v2, v1);

    /* Top rim */
    v0 = obs_mesh_push_vert(m, i0t, obs_vec3(0, 1, 0), tu0, 0.0f, color);
    v1 = obs_mesh_push_vert(m, o0t, obs_vec3(0, 1, 0), tu0, 1.0f, color);
    v2 = obs_mesh_push_vert(m, o1t, obs_vec3(0, 1, 0), tu1, 1.0f, color);
    v3 = obs_mesh_push_vert(m, i1t, obs_vec3(0, 1, 0), tu1, 0.0f, color);
    obs_mesh_push_quad(m, v0, v3, v2, v1);

    /* Bottom rim */
    v0 = obs_mesh_push_vert(m, o0b, obs_vec3(0, -1, 0), tu0, 1.0f, color);
    v1 = obs_mesh_push_vert(m, i0b, obs_vec3(0, -1, 0), tu0, 0.0f, color);
    v2 = obs_mesh_push_vert(m, i1b, obs_vec3(0, -1, 0), tu1, 0.0f, color);
    v3 = obs_mesh_push_vert(m, o1b, obs_vec3(0, -1, 0), tu1, 1.0f, color);
    obs_mesh_push_quad(m, v0, v3, v2, v1);
  }
  return 1;
}

/* --- 9. Faceted Crystal / Octahedron (bipyramid with `sides` facets) --- */
static inline int obs_mesh_append_crystal(ObsMesh* m, ObsVec3 center,
                                          float radius, float half_height,
                                          int sides, uint32_t color) {
  ObsVec3 apex_top = obs_vec3(center.x, center.y + half_height, center.z);
  ObsVec3 apex_bot = obs_vec3(center.x, center.y - half_height, center.z);
  int i;
  if (sides < 3) sides = 4;

  for (i = 0; i < sides; ++i) {
    float a0 = (float)i * OBS_TWO_PI / (float)sides;
    float a1 = (float)(i + 1) * OBS_TWO_PI / (float)sides;
    ObsVec3 p0 = obs_vec3(center.x + obs_cosf(a0) * radius, center.y,
                          center.z + obs_sinf(a0) * radius);
    ObsVec3 p1 = obs_vec3(center.x + obs_cosf(a1) * radius, center.y,
                          center.z + obs_sinf(a1) * radius);
    ObsVec3 n_top = obs_vec3_normalize(
        obs_vec3_cross(obs_vec3_sub(p1, apex_top), obs_vec3_sub(p0, apex_top)));
    ObsVec3 n_bot = obs_vec3_normalize(
        obs_vec3_cross(obs_vec3_sub(p0, apex_bot), obs_vec3_sub(p1, apex_bot)));
    uint32_t v0, v1, v2;

    v0 = obs_mesh_push_vert(m, apex_top, n_top, 0.5f, 0.0f, color);
    v1 = obs_mesh_push_vert(m, p1,       n_top, 1.0f, 1.0f, color);
    v2 = obs_mesh_push_vert(m, p0,       n_top, 0.0f, 1.0f, color);
    obs_mesh_push_tri(m, v0, v1, v2);

    v0 = obs_mesh_push_vert(m, apex_bot, n_bot, 0.5f, 1.0f, color);
    v1 = obs_mesh_push_vert(m, p0,       n_bot, 0.0f, 0.0f, color);
    v2 = obs_mesh_push_vert(m, p1,       n_bot, 1.0f, 0.0f, color);
    obs_mesh_push_tri(m, v0, v1, v2);
  }
  return 1;
}

/* --- 10. Interlocked Shield Petal (faceted kite blade for Chrome & Amber crest) --- */
static inline int obs_mesh_append_shield_petal(ObsMesh* m, ObsVec3 center,
                                               float width, float length,
                                               float thickness,
                                               uint32_t color) {
  float hw = width * 0.5f;
  float ht = thickness * 0.5f;
  ObsVec3 tip    = obs_vec3(center.x,      center.y + length * 0.65f, center.z);
  ObsVec3 tail   = obs_vec3(center.x,      center.y - length * 0.35f, center.z);
  ObsVec3 left   = obs_vec3(center.x - hw, center.y + length * 0.15f, center.z);
  ObsVec3 right  = obs_vec3(center.x + hw, center.y + length * 0.15f, center.z);
  ObsVec3 ridgeF = obs_vec3(center.x,      center.y + length * 0.15f, center.z + ht);
  ObsVec3 ridgeB = obs_vec3(center.x,      center.y + length * 0.15f, center.z - ht);

  ObsVec3 tris[8][3];
  int t;
  /* Front 4 facets */
  tris[0][0] = ridgeF; tris[0][1] = right;  tris[0][2] = tip;
  tris[1][0] = ridgeF; tris[1][1] = tip;    tris[1][2] = left;
  tris[2][0] = ridgeF; tris[2][1] = left;   tris[2][2] = tail;
  tris[3][0] = ridgeF; tris[3][1] = tail;   tris[3][2] = right;
  /* Back 4 facets */
  tris[4][0] = ridgeB; tris[4][1] = tip;    tris[4][2] = right;
  tris[5][0] = ridgeB; tris[5][1] = left;   tris[5][2] = tip;
  tris[6][0] = ridgeB; tris[6][1] = tail;   tris[6][2] = left;
  tris[7][0] = ridgeB; tris[7][1] = right;  tris[7][2] = tail;

  for (t = 0; t < 8; ++t) {
    ObsVec3 n = obs_vec3_normalize(
        obs_vec3_cross(obs_vec3_sub(tris[t][1], tris[t][0]),
                       obs_vec3_sub(tris[t][2], tris[t][0])));
    uint32_t v0 = obs_mesh_push_vert(m, tris[t][0], n, 0.5f, 0.5f, color);
    uint32_t v1 = obs_mesh_push_vert(m, tris[t][1], n, 1.0f, 0.0f, color);
    uint32_t v2 = obs_mesh_push_vert(m, tris[t][2], n, 0.0f, 1.0f, color);
    obs_mesh_push_tri(m, v0, v1, v2);
  }
  return 1;
}

/* --- 11. Quad Billboard (oriented by right & up basis vectors) --- */
static inline int obs_mesh_append_quad_billboard(ObsMesh* m, ObsVec3 center,
                                                 ObsVec3 right_dir,
                                                 ObsVec3 up_dir,
                                                 float width, float height,
                                                 uint32_t color) {
  ObsVec3 r = obs_vec3_scale(obs_vec3_normalize(right_dir), width * 0.5f);
  ObsVec3 u = obs_vec3_scale(obs_vec3_normalize(up_dir), height * 0.5f);
  ObsVec3 n = obs_vec3_normalize(obs_vec3_cross(r, u));
  uint32_t v0, v1, v2, v3;

  v0 = obs_mesh_push_vert(m, obs_vec3_sub(obs_vec3_sub(center, r), u), n, 0.0f, 1.0f, color);
  v1 = obs_mesh_push_vert(m, obs_vec3_sub(obs_vec3_add(center, r), u), n, 1.0f, 1.0f, color);
  v2 = obs_mesh_push_vert(m, obs_vec3_add(obs_vec3_add(center, r), u), n, 1.0f, 0.0f, color);
  v3 = obs_mesh_push_vert(m, obs_vec3_add(obs_vec3_sub(center, r), u), n, 0.0f, 0.0f, color);
  return obs_mesh_push_quad(m, v0, v1, v2, v3);
}

/* --- Silhouette-Edge Shadow-Volume Extruder (for Glide 3.x 8-bit Stencil) --- */
typedef struct ObsShadowEdge {
  uint32_t a;
  uint32_t b;
  int count;
} ObsShadowEdge;

static inline int obs_pos_near_equal(ObsVec3 a, ObsVec3 b) {
  const float eps = 1e-4f;
  return (obs_fabsf(a.x - b.x) <= eps) &&
         (obs_fabsf(a.y - b.y) <= eps) &&
         (obs_fabsf(a.z - b.z) <= eps);
}

/* Extrudes a closed shadow volume (front cap + back cap + silhouette side quads)
 * from a closed occluder `src` relative to a point light at `light_pos`.
 * Matches shared edges by welded 3D position so flat-shaded meshes (boxes,
 * crystals) extrude cleanly without cracking.
 * Returns 1 on success, 0 on allocation failure or empty input.
 */
static inline int obs_extrude_shadow_volume(const ObsMesh* src,
                                            ObsVec3 light_pos,
                                            float extrude_dist,
                                            ObsMesh* out_vol) {
  uint32_t tri_count;
  uint32_t* weld_map = NULL;
  ObsVec3* unique_pos = NULL;
  uint32_t unique_count = 0u;
  uint8_t* tri_lit = NULL;
  ObsShadowEdge* edges = NULL;
  uint32_t edge_count = 0u;
  uint32_t edge_cap = 0u;
  uint32_t i, t;

  if (!src || !out_vol || src->index_count < 3u || src->vert_count == 0u) {
    return 0;
  }
  if (extrude_dist < 0.1f) extrude_dist = 100.0f;

  obs_mesh_clear(out_vol);
  tri_count = src->index_count / 3u;

  weld_map   = (uint32_t*)malloc((size_t)src->vert_count * sizeof(uint32_t));
  unique_pos = (ObsVec3*)malloc((size_t)src->vert_count * sizeof(ObsVec3));
  tri_lit    = (uint8_t*)malloc((size_t)tri_count * sizeof(uint8_t));
  edge_cap   = tri_count * 3u;
  edges      = (ObsShadowEdge*)malloc((size_t)edge_cap * sizeof(ObsShadowEdge));

  if (!weld_map || !unique_pos || !tri_lit || !edges) {
    free(weld_map);
    free(unique_pos);
    free(tri_lit);
    free(edges);
    return 0;
  }

  /* 1. Weld coincident 3D positions so hard-edged faces share topological edges */
  for (i = 0u; i < src->vert_count; ++i) {
    uint32_t u;
    int found = 0;
    for (u = 0u; u < unique_count; ++u) {
      if (obs_pos_near_equal(src->verts[i].pos, unique_pos[u])) {
        weld_map[i] = u;
        found = 1;
        break;
      }
    }
    if (!found) {
      weld_map[i] = unique_count;
      unique_pos[unique_count++] = src->verts[i].pos;
    }
  }

  /* 2. Classify triangles as lit (facing light) vs unlit */
  for (t = 0u; t < tri_count; ++t) {
    ObsVec3 p0 = src->verts[src->indices[t * 3u + 0u]].pos;
    ObsVec3 p1 = src->verts[src->indices[t * 3u + 1u]].pos;
    ObsVec3 p2 = src->verts[src->indices[t * 3u + 2u]].pos;
    ObsVec3 fn = obs_vec3_cross(obs_vec3_sub(p1, p0), obs_vec3_sub(p2, p0));
    ObsVec3 to_light = obs_vec3_sub(light_pos, p0);
    tri_lit[t] = (obs_vec3_dot(fn, to_light) > 0.0f) ? 1u : 0u;
  }

  /* 3. Emit front cap & back cap for all lit triangles, and collect half-edges.
   *    For a closed manifold mesh, every interior lit edge appears twice in
   *    opposite directions (a->b and b->a) and cancels out; silhouette edges
   *    appear exactly once!
   */
  for (t = 0u; t < tri_count; ++t) {
    uint32_t i0, i1, i2;
    ObsVec3 p0, p1, p2;
    ObsVec3 e0, e1, e2;
    ObsVec3 fn;
    uint32_t vf0, vf1, vf2, vb0, vb1, vb2;
    uint32_t tri_w[3];
    int e_idx;

    if (!tri_lit[t]) continue;

    i0 = src->indices[t * 3u + 0u];
    i1 = src->indices[t * 3u + 1u];
    i2 = src->indices[t * 3u + 2u];
    p0 = src->verts[i0].pos;
    p1 = src->verts[i1].pos;
    p2 = src->verts[i2].pos;

    fn = obs_vec3_normalize(
        obs_vec3_cross(obs_vec3_sub(p1, p0), obs_vec3_sub(p2, p0)));

    /* Front cap (same winding as lit triangle) */
    vf0 = obs_mesh_push_vert(out_vol, p0, fn, 0.0f, 0.0f, 0xFFFFFFFFu);
    vf1 = obs_mesh_push_vert(out_vol, p1, fn, 0.0f, 0.0f, 0xFFFFFFFFu);
    vf2 = obs_mesh_push_vert(out_vol, p2, fn, 0.0f, 0.0f, 0xFFFFFFFFu);
    obs_mesh_push_tri(out_vol, vf0, vf1, vf2);

    /* Back cap (extruded away from light, reversed winding for closed volume) */
    e0 = obs_vec3_add(p0, obs_vec3_scale(obs_vec3_normalize(obs_vec3_sub(p0, light_pos)), extrude_dist));
    e1 = obs_vec3_add(p1, obs_vec3_scale(obs_vec3_normalize(obs_vec3_sub(p1, light_pos)), extrude_dist));
    e2 = obs_vec3_add(p2, obs_vec3_scale(obs_vec3_normalize(obs_vec3_sub(p2, light_pos)), extrude_dist));
    vb0 = obs_mesh_push_vert(out_vol, e0, obs_vec3_neg(fn), 0.0f, 0.0f, 0xFFFFFFFFu);
    vb1 = obs_mesh_push_vert(out_vol, e1, obs_vec3_neg(fn), 0.0f, 0.0f, 0xFFFFFFFFu);
    vb2 = obs_mesh_push_vert(out_vol, e2, obs_vec3_neg(fn), 0.0f, 0.0f, 0xFFFFFFFFu);
    obs_mesh_push_tri(out_vol, vb0, vb2, vb1);

    /* Register directed edges (a -> b); cancel if reverse (b -> a) already present */
    tri_w[0] = weld_map[i0];
    tri_w[1] = weld_map[i1];
    tri_w[2] = weld_map[i2];
    for (e_idx = 0; e_idx < 3; ++e_idx) {
      uint32_t ea = tri_w[e_idx];
      uint32_t eb = tri_w[(e_idx + 1) % 3];
      uint32_t k;
      int cancelled = 0;
      for (k = 0u; k < edge_count; ++k) {
        if (edges[k].count > 0 && edges[k].a == eb && edges[k].b == ea) {
          edges[k].count = 0;
          cancelled = 1;
          break;
        }
      }
      if (!cancelled && edge_count < edge_cap) {
        edges[edge_count].a = ea;
        edges[edge_count].b = eb;
        edges[edge_count].count = 1;
        ++edge_count;
      }
    }
  }

  /* 4. Extrude silhouette edges into outward-facing side quads */
  for (i = 0u; i < edge_count; ++i) {
    ObsVec3 p0, p1, p0e, p1e, sn;
    uint32_t v0, v1, v2, v3;
    if (edges[i].count <= 0) continue;
    p0  = unique_pos[edges[i].a];
    p1  = unique_pos[edges[i].b];
    p0e = obs_vec3_add(p0, obs_vec3_scale(obs_vec3_normalize(obs_vec3_sub(p0, light_pos)), extrude_dist));
    p1e = obs_vec3_add(p1, obs_vec3_scale(obs_vec3_normalize(obs_vec3_sub(p1, light_pos)), extrude_dist));
    sn  = obs_vec3_normalize(obs_vec3_cross(obs_vec3_sub(p0e, p0), obs_vec3_sub(p1, p0)));

    v0 = obs_mesh_push_vert(out_vol, p0,  sn, 0.0f, 0.0f, 0xFFFFFFFFu);
    v1 = obs_mesh_push_vert(out_vol, p0e, sn, 0.0f, 1.0f, 0xFFFFFFFFu);
    v2 = obs_mesh_push_vert(out_vol, p1e, sn, 1.0f, 1.0f, 0xFFFFFFFFu);
    v3 = obs_mesh_push_vert(out_vol, p1,  sn, 1.0f, 0.0f, 0xFFFFFFFFu);
    obs_mesh_push_quad(out_vol, v0, v1, v2, v3);
  }

  free(weld_map);
  free(unique_pos);
  free(tri_lit);
  free(edges);
  return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* OBS_GEOM_H */
