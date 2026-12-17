/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * obs_math.h - Pure C99 3D Math, Near-Plane Frustum Clipper & Camera Helpers
 * for The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * Conventions:
 *   - Column-major 4x4 matrices (m[col * 4 + row]).
 *   - View space: +X right, +Y up, +Z forward (so z >= z_near > 0 in front
 *     of the camera, matching 3dfx Glide positive W / oow = 1/z).
 *   - Pure C99 & C++20 compatible, zero VLAs, tiny stack footprint for
 *     DOS/32 CauseWay (64 KB stack) and Open Watcom v2 (-za99 -wx).
 */
#ifndef OBS_MATH_H
#define OBS_MATH_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBS_PI       3.14159265358979323846f
#define OBS_TWO_PI   6.28318530717958647692f
#define OBS_HALF_PI  1.57079632679489661923f
#define OBS_DEG2RAD  (OBS_PI / 180.0f)
#define OBS_RAD2DEG  (180.0f / OBS_PI)
#define OBS_EPSILON  1e-6f

/* --- Portable scalar math wrappers (Open Watcom C99 libm safe) --- */
static inline float obs_sinf(float x)   { return (float)sin((double)x); }
static inline float obs_cosf(float x)   { return (float)cos((double)x); }
static inline float obs_tanf(float x)   { return (float)tan((double)x); }
static inline float obs_sqrtf(float x)  { return (float)sqrt((double)x); }
static inline float obs_fabsf(float x)  { return (float)fabs((double)x); }
static inline float obs_floorf(float x) { return (float)floor((double)x); }
static inline float obs_acosf(float x)  { return (float)acos((double)x); }
static inline float obs_atan2f(float y, float x) {
  return (float)atan2((double)y, (double)x);
}
static inline float obs_powf(float b, float e) {
  return (float)pow((double)b, (double)e);
}

static inline float obs_minf(float a, float b) { return (a < b) ? a : b; }
static inline float obs_maxf(float a, float b) { return (a > b) ? a : b; }

static inline float obs_clampf(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static inline float obs_lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

static inline float obs_smoothstepf(float edge0, float edge1, float x) {
  float t;
  if (obs_fabsf(edge1 - edge0) < OBS_EPSILON) {
    return (x < edge0) ? 0.0f : 1.0f;
  }
  t = obs_clampf((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

/* --- 3D & 4D Vectors --- */
typedef struct ObsVec3 {
  float x;
  float y;
  float z;
} ObsVec3;

typedef struct ObsVec4 {
  float x;
  float y;
  float z;
  float w;
} ObsVec4;

static inline ObsVec3 obs_vec3(float x, float y, float z) {
  ObsVec3 v;
  v.x = x;
  v.y = y;
  v.z = z;
  return v;
}

static inline ObsVec3 obs_vec3_add(ObsVec3 a, ObsVec3 b) {
  return obs_vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline ObsVec3 obs_vec3_sub(ObsVec3 a, ObsVec3 b) {
  return obs_vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline ObsVec3 obs_vec3_scale(ObsVec3 a, float s) {
  return obs_vec3(a.x * s, a.y * s, a.z * s);
}

static inline ObsVec3 obs_vec3_mul(ObsVec3 a, ObsVec3 b) {
  return obs_vec3(a.x * b.x, a.y * b.y, a.z * b.z);
}

static inline ObsVec3 obs_vec3_neg(ObsVec3 a) {
  return obs_vec3(-a.x, -a.y, -a.z);
}

static inline float obs_vec3_dot(ObsVec3 a, ObsVec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline ObsVec3 obs_vec3_cross(ObsVec3 a, ObsVec3 b) {
  return obs_vec3(a.y * b.z - a.z * b.y,
                  a.z * b.x - a.x * b.z,
                  a.x * b.y - a.y * b.x);
}

static inline float obs_vec3_len_sq(ObsVec3 a) {
  return obs_vec3_dot(a, a);
}

static inline float obs_vec3_len(ObsVec3 a) {
  return obs_sqrtf(obs_vec3_len_sq(a));
}

static inline ObsVec3 obs_vec3_normalize(ObsVec3 a) {
  float len = obs_vec3_len(a);
  if (len <= OBS_EPSILON) {
    return obs_vec3(0.0f, 1.0f, 0.0f);
  }
  return obs_vec3_scale(a, 1.0f / len);
}

static inline ObsVec3 obs_vec3_lerp(ObsVec3 a, ObsVec3 b, float t) {
  return obs_vec3(obs_lerpf(a.x, b.x, t),
                  obs_lerpf(a.y, b.y, t),
                  obs_lerpf(a.z, b.z, t));
}

static inline ObsVec3 obs_vec3_reflect(ObsVec3 incident, ObsVec3 normal) {
  float d = 2.0f * obs_vec3_dot(incident, normal);
  return obs_vec3_sub(incident, obs_vec3_scale(normal, d));
}

/* --- 4x4 Column-Major Matrix --- */
typedef struct ObsMat4 {
  float m[16];
} ObsMat4;

static inline ObsMat4 obs_mat4_identity(void) {
  ObsMat4 r;
  int i;
  for (i = 0; i < 16; ++i) r.m[i] = 0.0f;
  r.m[0] = 1.0f;
  r.m[5] = 1.0f;
  r.m[10] = 1.0f;
  r.m[15] = 1.0f;
  return r;
}

static inline ObsMat4 obs_mat4_mul(ObsMat4 a, ObsMat4 b) {
  ObsMat4 r;
  int col, row, k;
  for (col = 0; col < 4; ++col) {
    for (row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (k = 0; k < 4; ++k) {
        sum += a.m[k * 4 + row] * b.m[col * 4 + k];
      }
      r.m[col * 4 + row] = sum;
    }
  }
  return r;
}

static inline ObsMat4 obs_mat4_translate(float tx, float ty, float tz) {
  ObsMat4 r = obs_mat4_identity();
  r.m[12] = tx;
  r.m[13] = ty;
  r.m[14] = tz;
  return r;
}

static inline ObsMat4 obs_mat4_scale(float sx, float sy, float sz) {
  ObsMat4 r = obs_mat4_identity();
  r.m[0] = sx;
  r.m[5] = sy;
  r.m[10] = sz;
  return r;
}

static inline ObsMat4 obs_mat4_rotate_x(float rad) {
  ObsMat4 r = obs_mat4_identity();
  float c = obs_cosf(rad);
  float s = obs_sinf(rad);
  r.m[5] = c;
  r.m[6] = s;
  r.m[9] = -s;
  r.m[10] = c;
  return r;
}

static inline ObsMat4 obs_mat4_rotate_y(float rad) {
  ObsMat4 r = obs_mat4_identity();
  float c = obs_cosf(rad);
  float s = obs_sinf(rad);
  r.m[0] = c;
  r.m[2] = -s;
  r.m[8] = s;
  r.m[10] = c;
  return r;
}

static inline ObsMat4 obs_mat4_rotate_z(float rad) {
  ObsMat4 r = obs_mat4_identity();
  float c = obs_cosf(rad);
  float s = obs_sinf(rad);
  r.m[0] = c;
  r.m[1] = s;
  r.m[4] = -s;
  r.m[5] = c;
  return r;
}

static inline ObsMat4 obs_mat4_rotate_axis(ObsVec3 axis, float rad) {
  ObsMat4 r = obs_mat4_identity();
  ObsVec3 a = obs_vec3_normalize(axis);
  float c = obs_cosf(rad);
  float s = obs_sinf(rad);
  float t = 1.0f - c;

  r.m[0]  = t * a.x * a.x + c;
  r.m[1]  = t * a.x * a.y + s * a.z;
  r.m[2]  = t * a.x * a.z - s * a.y;

  r.m[4]  = t * a.x * a.y - s * a.z;
  r.m[5]  = t * a.y * a.y + c;
  r.m[6]  = t * a.y * a.z + s * a.x;

  r.m[8]  = t * a.x * a.z + s * a.y;
  r.m[9]  = t * a.y * a.z - s * a.x;
  r.m[10] = t * a.z * a.z + c;
  return r;
}

/* View matrix with +X right, +Y up, +Z forward (points in front have z > 0). */
static inline ObsMat4 obs_mat4_lookat(ObsVec3 eye, ObsVec3 target, ObsVec3 up) {
  ObsMat4 r = obs_mat4_identity();
  ObsVec3 f = obs_vec3_normalize(obs_vec3_sub(target, eye));
  ObsVec3 s = obs_vec3_cross(up, f);
  ObsVec3 u;
  if (obs_vec3_len_sq(s) <= OBS_EPSILON) {
    /* Fallback up axis when viewing straight up or down */
    ObsVec3 alt_up = (obs_fabsf(f.y) > 0.9f) ? obs_vec3(0.0f, 0.0f, 1.0f)
                                             : obs_vec3(0.0f, 1.0f, 0.0f);
    s = obs_vec3_cross(alt_up, f);
  }
  s = obs_vec3_normalize(s);
  u = obs_vec3_cross(f, s);

  r.m[0]  = s.x;  r.m[4]  = s.y;  r.m[8]  = s.z;  r.m[12] = -obs_vec3_dot(s, eye);
  r.m[1]  = u.x;  r.m[5]  = u.y;  r.m[9]  = u.z;  r.m[13] = -obs_vec3_dot(u, eye);
  r.m[2]  = f.x;  r.m[6]  = f.y;  r.m[10] = f.z;  r.m[14] = -obs_vec3_dot(f, eye);
  r.m[3]  = 0.0f; r.m[7]  = 0.0f; r.m[11] = 0.0f; r.m[15] = 1.0f;
  return r;
}

/* Perspective projection matrix for +Z forward view space -> [0, 1] depth. */
static inline ObsMat4 obs_mat4_perspective(float fov_y_rad, float aspect,
                                           float z_near, float z_far) {
  ObsMat4 r;
  int i;
  float f;
  float inv_range;
  for (i = 0; i < 16; ++i) r.m[i] = 0.0f;
  if (aspect < OBS_EPSILON) aspect = 1.0f;
  if (z_near < OBS_EPSILON) z_near = 0.01f;
  if (z_far <= z_near + OBS_EPSILON) z_far = z_near + 100.0f;

  f = 1.0f / obs_tanf(fov_y_rad * 0.5f);
  inv_range = 1.0f / (z_far - z_near);

  r.m[0]  = f / aspect;
  r.m[5]  = f;
  r.m[10] = z_far * inv_range;
  r.m[11] = 1.0f;
  r.m[14] = -(z_far * z_near) * inv_range;
  return r;
}

static inline ObsVec3 obs_mat4_transform_point(ObsMat4 m, ObsVec3 p) {
  return obs_vec3(m.m[0] * p.x + m.m[4] * p.y + m.m[8]  * p.z + m.m[12],
                  m.m[1] * p.x + m.m[5] * p.y + m.m[9]  * p.z + m.m[13],
                  m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
}

static inline ObsVec3 obs_mat4_transform_dir(ObsMat4 m, ObsVec3 d) {
  return obs_vec3(m.m[0] * d.x + m.m[4] * d.y + m.m[8]  * d.z,
                  m.m[1] * d.x + m.m[5] * d.y + m.m[9]  * d.z,
                  m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z);
}

static inline ObsVec4 obs_mat4_transform_vec4(ObsMat4 m, ObsVec4 v) {
  ObsVec4 r;
  r.x = m.m[0] * v.x + m.m[4] * v.y + m.m[8]  * v.z + m.m[12] * v.w;
  r.y = m.m[1] * v.x + m.m[5] * v.y + m.m[9]  * v.z + m.m[13] * v.w;
  r.z = m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * v.w;
  r.w = m.m[3] * v.x + m.m[7] * v.y + m.m[11] * v.z + m.m[15] * v.w;
  return r;
}

/* --- Quaternions & Euler Helpers --- */
typedef struct ObsQuat {
  float x;
  float y;
  float z;
  float w;
} ObsQuat;

static inline ObsQuat obs_quat_identity(void) {
  ObsQuat q;
  q.x = 0.0f;
  q.y = 0.0f;
  q.z = 0.0f;
  q.w = 1.0f;
  return q;
}

static inline ObsQuat obs_quat_normalize(ObsQuat q) {
  float len = obs_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (len <= OBS_EPSILON) return obs_quat_identity();
  q.x /= len;
  q.y /= len;
  q.z /= len;
  q.w /= len;
  return q;
}

static inline ObsQuat obs_quat_from_axis_angle(ObsVec3 axis, float rad) {
  ObsVec3 a = obs_vec3_normalize(axis);
  float half = rad * 0.5f;
  float s = obs_sinf(half);
  ObsQuat q;
  q.x = a.x * s;
  q.y = a.y * s;
  q.z = a.z * s;
  q.w = obs_cosf(half);
  return q;
}

/* Yaw (Y), Pitch (X), Roll (Z) Euler angles in radians. */
static inline ObsQuat obs_quat_from_euler(float yaw, float pitch, float roll) {
  float cy = obs_cosf(yaw * 0.5f);
  float sy = obs_sinf(yaw * 0.5f);
  float cp = obs_cosf(pitch * 0.5f);
  float sp = obs_sinf(pitch * 0.5f);
  float cr = obs_cosf(roll * 0.5f);
  float sr = obs_sinf(roll * 0.5f);
  ObsQuat q;
  q.w = cr * cp * cy + sr * sp * sy;
  q.x = cr * sp * cy + sr * cp * sy;
  q.y = cr * cp * sy - sr * sp * cy;
  q.z = sr * cp * cy - cr * sp * sy;
  return obs_quat_normalize(q);
}

static inline ObsQuat obs_quat_mul(ObsQuat a, ObsQuat b) {
  ObsQuat q;
  q.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
  q.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
  q.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
  q.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
  return q;
}

static inline ObsQuat obs_quat_slerp(ObsQuat a, ObsQuat b, float t) {
  float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  ObsQuat r;
  if (dot < 0.0f) {
    dot = -dot;
    b.x = -b.x;
    b.y = -b.y;
    b.z = -b.z;
    b.w = -b.w;
  }
  if (dot > 0.9995f) {
    r.x = obs_lerpf(a.x, b.x, t);
    r.y = obs_lerpf(a.y, b.y, t);
    r.z = obs_lerpf(a.z, b.z, t);
    r.w = obs_lerpf(a.w, b.w, t);
    return obs_quat_normalize(r);
  }
  {
    float theta = obs_acosf(obs_clampf(dot, -1.0f, 1.0f));
    float sin_theta = obs_sinf(theta);
    float w0 = obs_sinf((1.0f - t) * theta) / sin_theta;
    float w1 = obs_sinf(t * theta) / sin_theta;
    r.x = a.x * w0 + b.x * w1;
    r.y = a.y * w0 + b.y * w1;
    r.z = a.z * w0 + b.z * w1;
    r.w = a.w * w0 + b.w * w1;
    return obs_quat_normalize(r);
  }
}

static inline ObsVec3 obs_quat_rotate_vec3(ObsQuat q, ObsVec3 v) {
  ObsVec3 u = obs_vec3(q.x, q.y, q.z);
  ObsVec3 t = obs_vec3_scale(obs_vec3_cross(u, v), 2.0f);
  return obs_vec3_add(obs_vec3_add(v, obs_vec3_scale(t, q.w)),
                      obs_vec3_cross(u, t));
}

static inline ObsMat4 obs_quat_to_mat4(ObsQuat q) {
  ObsMat4 r = obs_mat4_identity();
  float xx = q.x * q.x;
  float yy = q.y * q.y;
  float zz = q.z * q.z;
  float xy = q.x * q.y;
  float xz = q.x * q.z;
  float yz = q.y * q.z;
  float wx = q.w * q.x;
  float wy = q.w * q.y;
  float wz = q.w * q.z;

  r.m[0]  = 1.0f - 2.0f * (yy + zz);
  r.m[1]  = 2.0f * (xy + wz);
  r.m[2]  = 2.0f * (xz - wy);

  r.m[4]  = 2.0f * (xy - wz);
  r.m[5]  = 1.0f - 2.0f * (xx + zz);
  r.m[6]  = 2.0f * (yz + wx);

  r.m[8]  = 2.0f * (xz + wy);
  r.m[9]  = 2.0f * (yz - wx);
  r.m[10] = 1.0f - 2.0f * (xx + yy);
  return r;
}

/* --- Near-Plane Frustum Clipper (guarantees pos.z >= z_near -> oow > 0) --- */
typedef struct ObsClipVertex {
  ObsVec3 pos;
  ObsVec3 normal;
  float u0;
  float v0;
  float u1;
  float v1;
  float r;
  float g;
  float b;
  float a;
  float fog;
} ObsClipVertex;

static inline ObsClipVertex obs_clip_vertex_lerp(const ObsClipVertex* a,
                                                 const ObsClipVertex* b,
                                                 float t,
                                                 float z_near) {
  ObsClipVertex out;
  out.pos    = obs_vec3_lerp(a->pos, b->pos, t);
  out.pos.z  = z_near;
  out.normal = obs_vec3_normalize(obs_vec3_lerp(a->normal, b->normal, t));
  out.u0     = obs_lerpf(a->u0, b->u0, t);
  out.v0     = obs_lerpf(a->v0, b->v0, t);
  out.u1     = obs_lerpf(a->u1, b->u1, t);
  out.v1     = obs_lerpf(a->v1, b->v1, t);
  out.r      = obs_lerpf(a->r, b->r, t);
  out.g      = obs_lerpf(a->g, b->g, t);
  out.b      = obs_lerpf(a->b, b->b, t);
  out.a      = obs_lerpf(a->a, b->a, t);
  out.fog    = obs_lerpf(a->fog, b->fog, t);
  return out;
}

/* Clips a single 3D view-space triangle against z >= z_near.
 * Writes 0, 1, or 2 triangles into out_tris and returns the triangle count.
 * Guarantees every emitted vertex has pos.z >= z_near (so oow = 1/z > 0).
 */
static inline int obs_clip_tri_near(const ObsClipVertex in_tri[3],
                                    float z_near,
                                    ObsClipVertex out_tris[2][3]) {
  ObsClipVertex poly[4];
  int poly_count = 0;
  int i;

  if (z_near < OBS_EPSILON) {
    z_near = OBS_EPSILON;
  }

  for (i = 0; i < 3; ++i) {
    const ObsClipVertex* curr = &in_tri[i];
    const ObsClipVertex* next = &in_tri[(i + 1) % 3];
    int curr_in = (curr->pos.z >= z_near);
    int next_in = (next->pos.z >= z_near);

    if (curr_in) {
      poly[poly_count++] = *curr;
    }
    if (curr_in != next_in) {
      float denom = next->pos.z - curr->pos.z;
      float t = (obs_fabsf(denom) > OBS_EPSILON)
                    ? obs_clampf((z_near - curr->pos.z) / denom, 0.0f, 1.0f)
                    : 0.0f;
      poly[poly_count++] = obs_clip_vertex_lerp(curr, next, t, z_near);
    }
  }

  if (poly_count < 3) {
    return 0;
  }

  out_tris[0][0] = poly[0];
  out_tris[0][1] = poly[1];
  out_tris[0][2] = poly[2];
  if (poly_count == 3) {
    return 1;
  }

  out_tris[1][0] = poly[0];
  out_tris[1][1] = poly[2];
  out_tris[1][2] = poly[3];
  return 2;
}

#define OBS_FRUSTUM_MAX_TRIS 8

static inline ObsClipVertex obs_clip_vertex_lerp_any(const ObsClipVertex* a,
                                                     const ObsClipVertex* b,
                                                     float t) {
  ObsClipVertex out;
  out.pos    = obs_vec3_lerp(a->pos, b->pos, t);
  out.normal = obs_vec3_normalize(obs_vec3_lerp(a->normal, b->normal, t));
  out.u0     = obs_lerpf(a->u0, b->u0, t);
  out.v0     = obs_lerpf(a->v0, b->v0, t);
  out.u1     = obs_lerpf(a->u1, b->u1, t);
  out.v1     = obs_lerpf(a->v1, b->v1, t);
  out.r      = obs_lerpf(a->r, b->r, t);
  out.g      = obs_lerpf(a->g, b->g, t);
  out.b      = obs_lerpf(a->b, b->b, t);
  out.a      = obs_lerpf(a->a, b->a, t);
  out.fog    = obs_lerpf(a->fog, b->fog, t);
  return out;
}

static inline int obs_clip_poly_plane(const ObsClipVertex* in_pts,
                                      int in_count,
                                      ObsClipVertex* out_pts,
                                      int max_out,
                                      float nx, float ny, float nz,
                                      float d_bias) {
  int out_count = 0;
  int i;
  if (in_count < 3) return 0;

  for (i = 0; i < in_count; ++i) {
    const ObsClipVertex* curr = &in_pts[i];
    const ObsClipVertex* next = &in_pts[(i + 1) % in_count];
    float dc = nx * curr->pos.x + ny * curr->pos.y + nz * curr->pos.z + d_bias;
    float dn = nx * next->pos.x + ny * next->pos.y + nz * next->pos.z + d_bias;
    int curr_in = (dc >= 0.0f);
    int next_in = (dn >= 0.0f);

    if (curr_in && out_count < max_out) {
      out_pts[out_count++] = *curr;
    }
    if (curr_in != next_in && out_count < max_out) {
      float denom = dc - dn;
      float t = (obs_fabsf(denom) > OBS_EPSILON)
                    ? obs_clampf(dc / denom, 0.0f, 1.0f)
                    : 0.0f;
      out_pts[out_count++] = obs_clip_vertex_lerp_any(curr, next, t);
    }
  }
  return out_count;
}

/* Clips a 3D view-space triangle against the near plane and all 4 side planes
 * of the perspective frustum (with a small 8% viewport guard margin).
 * Guarantees every emitted vertex has pos.z >= z_near and projects well inside
 * 3dfx SST-1/Voodoo2's 12.4 fixed-point [-2048, +2047] coordinate range, while
 * rejecting completely off-screen triangles (returns 0).
 */
static inline int obs_clip_tri_frustum(const ObsClipVertex in_tri[3],
                                       float fov_y_rad,
                                       float aspect,
                                       float z_near,
                                       ObsClipVertex out_tris[OBS_FRUSTUM_MAX_TRIS][3]) {
  ObsClipVertex buf_a[10];
  ObsClipVertex buf_b[10];
  float half_tan_y;
  float half_tan_x;
  int count;
  int i;

  if (z_near < OBS_EPSILON) z_near = OBS_EPSILON;
  if (aspect < OBS_EPSILON) aspect = 4.0f / 3.0f;
  half_tan_y = obs_tanf(fov_y_rad * 0.5f) * 1.08f;
  half_tan_x = half_tan_y * aspect;

  buf_a[0] = in_tri[0];
  buf_a[1] = in_tri[1];
  buf_a[2] = in_tri[2];

  /* 1. Near: z >= z_near */
  count = obs_clip_poly_plane(buf_a, 3,     buf_b, 10,  0.0f,  0.0f, 1.0f,       -z_near);
  if (count < 3) return 0;
  /* 2. Left: x + half_tan_x * z >= 0 */
  count = obs_clip_poly_plane(buf_b, count, buf_a, 10,  1.0f,  0.0f, half_tan_x,  0.0f);
  if (count < 3) return 0;
  /* 3. Right: -x + half_tan_x * z >= 0 */
  count = obs_clip_poly_plane(buf_a, count, buf_b, 10, -1.0f,  0.0f, half_tan_x,  0.0f);
  if (count < 3) return 0;
  /* 4. Bottom: y + half_tan_y * z >= 0 */
  count = obs_clip_poly_plane(buf_b, count, buf_a, 10,  0.0f,  1.0f, half_tan_y,  0.0f);
  if (count < 3) return 0;
  /* 5. Top: -y + half_tan_y * z >= 0 */
  count = obs_clip_poly_plane(buf_a, count, buf_b, 10,  0.0f, -1.0f, half_tan_y,  0.0f);
  if (count < 3) return 0;

  /* Fan-triangulate the convex clipped polygon */
  {
    int n_tris = count - 2;
    if (n_tris > OBS_FRUSTUM_MAX_TRIS) n_tris = OBS_FRUSTUM_MAX_TRIS;
    for (i = 0; i < n_tris; ++i) {
      out_tris[i][0] = buf_b[0];
      out_tris[i][1] = buf_b[i + 1];
      out_tris[i][2] = buf_b[i + 2];
    }
    return n_tris;
  }
}

/* Returns 1 if a projected 2D triangle lies completely outside [0, sw] x [0, sh]. */
static inline int obs_tri_offscreen_2d(float x0, float y0,
                                       float x1, float y1,
                                       float x2, float y2,
                                       float sw, float sh) {
  if (x0 < 0.0f && x1 < 0.0f && x2 < 0.0f) return 1;
  if (x0 > sw   && x1 > sw   && x2 > sw)   return 1;
  if (y0 < 0.0f && y1 < 0.0f && y2 < 0.0f) return 1;
  if (y0 > sh   && y1 > sh   && y2 > sh)   return 1;
  return 0;
}

/* Project a view-space point (with pos.z >= z_near > 0) to Glide upper-left
 * screen coordinates (sx, sy) and reciprocal depth (oow = 1 / z).
 */
static inline void obs_project_view_point(ObsVec3 view_pos,
                                          float fov_y_rad,
                                          float screen_w,
                                          float screen_h,
                                          float* out_sx,
                                          float* out_sy,
                                          float* out_oow) {
  float f = 1.0f / obs_tanf(fov_y_rad * 0.5f);
  float z = (view_pos.z > OBS_EPSILON) ? view_pos.z : OBS_EPSILON;
  float oow = 1.0f / z;
  float half_h = screen_h * 0.5f;
  float half_w = screen_w * 0.5f;
  float scale = half_h * f;

  if (out_sx)  *out_sx  = half_w + (view_pos.x * scale) * oow;
  if (out_sy)  *out_sy  = half_h - (view_pos.y * scale) * oow;
  if (out_oow) *out_oow = oow;
}

/* --- Deterministic Spline & Orbit Camera Helpers --- */
typedef struct ObsCamera {
  ObsVec3 pos;
  ObsVec3 target;
  ObsVec3 up;
  float fov_y_rad;
  float z_near;
  float z_far;
} ObsCamera;

static inline ObsVec3 obs_catmull_rom_vec3(ObsVec3 p0, ObsVec3 p1,
                                           ObsVec3 p2, ObsVec3 p3,
                                           float t) {
  float t2 = t * t;
  float t3 = t2 * t;
  ObsVec3 out;
  out.x = 0.5f * ((2.0f * p1.x) +
                  (-p0.x + p2.x) * t +
                  (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 +
                  (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3);
  out.y = 0.5f * ((2.0f * p1.y) +
                  (-p0.y + p2.y) * t +
                  (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 +
                  (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3);
  out.z = 0.5f * ((2.0f * p1.z) +
                  (-p0.z + p2.z) * t +
                  (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * t2 +
                  (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * t3);
  return out;
}

static inline ObsVec3 obs_spline_eval(const ObsVec3* pts, int count,
                                      float t_norm, int loop) {
  float scaled;
  int seg;
  float local_t;
  int i0, i1, i2, i3;

  if (!pts || count <= 0) return obs_vec3(0.0f, 0.0f, 0.0f);
  if (count == 1) return pts[0];

  if (loop) {
    t_norm = t_norm - obs_floorf(t_norm);
    scaled = t_norm * (float)count;
    seg = (int)obs_floorf(scaled) % count;
    if (seg < 0) seg += count;
    local_t = scaled - obs_floorf(scaled);
    i0 = (seg - 1 + count) % count;
    i1 = seg;
    i2 = (seg + 1) % count;
    i3 = (seg + 2) % count;
  } else {
    t_norm = obs_clampf(t_norm, 0.0f, 1.0f);
    scaled = t_norm * (float)(count - 1);
    seg = (int)obs_floorf(scaled);
    if (seg >= count - 1) {
      seg = count - 2;
      local_t = 1.0f;
    } else {
      local_t = scaled - (float)seg;
    }
    i0 = (seg > 0) ? (seg - 1) : 0;
    i1 = seg;
    i2 = seg + 1;
    i3 = (seg + 2 < count) ? (seg + 2) : (count - 1);
  }
  return obs_catmull_rom_vec3(pts[i0], pts[i1], pts[i2], pts[i3], local_t);
}

static inline void obs_camera_orbit(ObsVec3 center, float radius,
                                    float yaw_rad, float pitch_rad,
                                    ObsCamera* out_cam) {
  float cp = obs_cosf(pitch_rad);
  float sp = obs_sinf(pitch_rad);
  float cy = obs_cosf(yaw_rad);
  float sy = obs_sinf(yaw_rad);
  if (!out_cam) return;
  out_cam->target = center;
  out_cam->pos = obs_vec3(center.x + radius * cp * sy,
                          center.y + radius * sp,
                          center.z - radius * cp * cy);
  out_cam->up = obs_vec3(0.0f, 1.0f, 0.0f);
}

static inline ObsMat4 obs_camera_view_mat(const ObsCamera* cam) {
  return obs_mat4_lookat(cam->pos, cam->target, cam->up);
}

static inline ObsMat4 obs_camera_proj_mat(const ObsCamera* cam, float aspect) {
  return obs_mat4_perspective(cam->fov_y_rad, aspect, cam->z_near, cam->z_far);
}

#ifdef __cplusplus
}
#endif

#endif /* OBS_MATH_H */
