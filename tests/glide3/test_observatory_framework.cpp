#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/TextureManager.h"

#include "obs_cli.h"
#include "obs_math.h"
#include "obs_geom.h"
#include "obs_texgen.h"
#include "obs_hud.h"

namespace {

static double MeanAbsRgbError(const std::vector<uint32_t>& a,
                              const std::vector<uint32_t>& b) {
  REQUIRE(a.size() == b.size());
  double err = 0.0;
  for (size_t i = 0; i < a.size(); ++i) {
    const int dr = static_cast<int>(obs_argb_r(a[i])) -
                   static_cast<int>(obs_argb_r(b[i]));
    const int dg = static_cast<int>(obs_argb_g(a[i])) -
                   static_cast<int>(obs_argb_g(b[i]));
    const int db = static_cast<int>(obs_argb_b(a[i])) -
                   static_cast<int>(obs_argb_b(b[i]));
    err += static_cast<double>(std::abs(dr) + std::abs(dg) + std::abs(db)) /
           3.0;
  }
  return err / static_cast<double>(a.size());
}

}  // namespace

TEST_CASE("Observatory Framework: obs_math matrices, quats, camera & near-plane clipping",
          "[Observatory][Math]") {
  SECTION("LookAt (+Z forward) & perspective projection") {
    const ObsVec3 eye = obs_vec3(0.0f, 2.0f, -10.0f);
    const ObsVec3 target = obs_vec3(0.0f, 2.0f, 0.0f);
    const ObsVec3 up = obs_vec3(0.0f, 1.0f, 0.0f);
    const ObsMat4 view = obs_mat4_lookat(eye, target, up);
    const ObsVec3 vt = obs_mat4_transform_point(view, target);

    REQUIRE(std::fabs(vt.x) < 1e-4f);
    REQUIRE(std::fabs(vt.y) < 1e-4f);
    REQUIRE(std::fabs(vt.z - 10.0f) < 1e-4f);

    float sx = 0.0f, sy = 0.0f, oow = 0.0f;
    obs_project_view_point(vt, 60.0f * OBS_DEG2RAD, 640.0f, 480.0f, &sx, &sy,
                           &oow);
    REQUIRE(std::fabs(sx - 320.0f) < 1e-3f);
    REQUIRE(std::fabs(sy - 240.0f) < 1e-3f);
    REQUIRE(std::fabs(oow - 0.1f) < 1e-5f);
  }

  SECTION("Quaternion axis-angle rotation matches matrix rotation") {
    const ObsVec3 v = obs_vec3(1.0f, 0.0f, 0.0f);
    const ObsQuat q = obs_quat_from_axis_angle(obs_vec3(0.0f, 1.0f, 0.0f),
                                               OBS_HALF_PI);
    const ObsVec3 vq = obs_quat_rotate_vec3(q, v);
    const ObsVec3 vm = obs_mat4_transform_dir(obs_mat4_rotate_y(OBS_HALF_PI), v);
    REQUIRE(std::fabs(vq.x - vm.x) < 1e-4f);
    REQUIRE(std::fabs(vq.y - vm.y) < 1e-4f);
    REQUIRE(std::fabs(vq.z - vm.z) < 1e-4f);
  }

  SECTION("Near-plane frustum clipper guarantees pos.z >= z_near (oow > 0)") {
    const float zNear = 0.5f;
    ObsClipVertex tri[3];
    ObsClipVertex out[2][3];
    std::memset(tri, 0, sizeof(tri));

    // Case 1: All behind near plane -> 0 triangles
    tri[0].pos = obs_vec3(-1.0f, 0.0f, -2.0f);
    tri[1].pos = obs_vec3( 1.0f, 0.0f, -1.0f);
    tri[2].pos = obs_vec3( 0.0f, 1.0f,  0.1f);
    REQUIRE(obs_clip_tri_near(tri, zNear, out) == 0);

    // Case 2: One vertex in front, two behind -> 1 triangle
    tri[0].pos = obs_vec3( 0.0f, 2.0f,  2.5f);
    tri[0].u0 = 1.0f; tri[0].r = 1.0f; tri[0].fog = 0.8f;
    tri[0].normal = obs_vec3(0.0f, 1.0f, 0.0f);
    tri[1].pos = obs_vec3(-2.0f, 0.0f, -1.5f);
    tri[1].u0 = 0.0f; tri[1].r = 0.0f; tri[1].fog = 0.0f;
    tri[1].normal = obs_vec3(0.0f, 1.0f, 0.0f);
    tri[2].pos = obs_vec3( 2.0f, 0.0f, -1.5f);
    tri[2].u0 = 0.0f; tri[2].r = 0.0f; tri[2].fog = 0.0f;
    tri[2].normal = obs_vec3(0.0f, 1.0f, 0.0f);

    int n = obs_clip_tri_near(tri, zNear, out);
    REQUIRE(n == 1);
    for (int k = 0; k < 3; ++k) {
      REQUIRE(out[0][k].pos.z >= zNear - 1e-6f);
      REQUIRE(1.0f / out[0][k].pos.z > 0.0f);
    }
    // Midpoint interpolation: z goes from 2.5 to -1.5, so z=0.5 is t=0.5
    REQUIRE(std::fabs(out[0][1].u0 - 0.5f) < 1e-4f);
    REQUIRE(std::fabs(out[0][1].r - 0.5f) < 1e-4f);
    REQUIRE(std::fabs(out[0][1].fog - 0.4f) < 1e-4f);

    // Case 3: Two vertices in front, one behind -> 2 triangles
    tri[0].pos = obs_vec3(-1.0f, 0.0f,  2.0f);
    tri[1].pos = obs_vec3( 1.0f, 0.0f,  2.0f);
    tri[2].pos = obs_vec3( 0.0f, 1.0f, -1.0f);
    n = obs_clip_tri_near(tri, zNear, out);
    REQUIRE(n == 2);
    for (int t = 0; t < n; ++t) {
      for (int k = 0; k < 3; ++k) {
        REQUIRE(out[t][k].pos.z >= zNear - 1e-6f);
      }
    }
  }

  SECTION("5-plane view-frustum clipper prevents off-screen 12.4 wrap") {
    const float fovY = 64.0f * OBS_DEG2RAD;
    const float aspect = 800.0f / 600.0f;
    const float zNear = 0.35f;
    ObsClipVertex tri[3];
    ObsClipVertex out[OBS_FRUSTUM_MAX_TRIS][3];
    std::memset(tri, 0, sizeof(tri));

    // Case 1: Off-screen left side pillar face that previously projected to
    // sx in [-7745, -6491] and wrapped modulo 4096 onto the visible screen.
    tri[0].pos = obs_vec3(-6.0f, 0.0f, 0.35f);
    tri[1].pos = obs_vec3(-5.8f, 0.0f, 0.41f);
    tri[2].pos = obs_vec3(-6.0f, 4.0f, 0.35f);
    REQUIRE(obs_clip_tri_frustum(tri, fovY, aspect, zNear, out) == 0);

    // Case 2: Large wall straddling both near plane and right frustum edge ->
    // every emitted vertex must project well inside 3dfx 12.4 [-2048, +2047].
    tri[0].pos = obs_vec3( 0.0f, -1.0f,  5.0f);
    tri[1].pos = obs_vec3(12.0f, -1.0f, -1.0f);
    tri[2].pos = obs_vec3(12.0f,  5.0f, -1.0f);
    int n = obs_clip_tri_frustum(tri, fovY, aspect, zNear, out);
    REQUIRE(n >= 1);
    REQUIRE(n <= OBS_FRUSTUM_MAX_TRIS);
    for (int t = 0; t < n; ++t) {
      for (int k = 0; k < 3; ++k) {
        float sx = 0.0f, sy = 0.0f, oow = 0.0f;
        REQUIRE(out[t][k].pos.z >= zNear - 1e-5f);
        obs_project_view_point(out[t][k].pos, fovY, 800.0f, 600.0f, &sx, &sy, &oow);
        REQUIRE(sx > -200.0f);
        REQUIRE(sx < 1000.0f);
        REQUIRE(sy > -200.0f);
        REQUIRE(sy < 800.0f);
      }
    }

    // Case 3: 2D off-screen helper
    REQUIRE(obs_tri_offscreen_2d(-7745.0f, 100.0f, -6491.0f, 200.0f, -7000.0f, 500.0f, 800.0f, 600.0f) == 1);
    REQUIRE(obs_tri_offscreen_2d(100.0f, 100.0f, 900.0f, 200.0f, 400.0f, 500.0f, 800.0f, 600.0f) == 0);
  }

  SECTION("Catmull-Rom spline & orbit camera are deterministic") {
    const ObsVec3 pts[4] = {
      obs_vec3(0.0f, 0.0f, 0.0f),
      obs_vec3(4.0f, 1.0f, 0.0f),
      obs_vec3(4.0f, 2.0f, 4.0f),
      obs_vec3(0.0f, 1.0f, 4.0f)
    };
    const ObsVec3 pA = obs_spline_eval(pts, 4, 0.35f, 1);
    const ObsVec3 pB = obs_spline_eval(pts, 4, 0.35f, 1);
    REQUIRE(pA.x == pB.x);
    REQUIRE(pA.y == pB.y);
    REQUIRE(pA.z == pB.z);

    ObsCamera cam;
    obs_camera_orbit(obs_vec3(0.0f, 0.0f, 0.0f), 10.0f, 0.0f, 0.0f, &cam);
    REQUIRE(std::fabs(cam.pos.z + 10.0f) < 1e-4f);
  }
}

TEST_CASE("Observatory Framework: obs_geom procedural meshes & shadow-volume extrusion",
          "[Observatory][Geom]") {
  auto verifyMesh = [](const ObsMesh& m) {
    REQUIRE(m.vert_count > 0u);
    REQUIRE(m.index_count > 0u);
    REQUIRE((m.index_count % 3u) == 0u);
    for (uint32_t i = 0; i < m.index_count; ++i) {
      REQUIRE(m.indices[i] < m.vert_count);
    }
    for (uint32_t i = 0; i < m.vert_count; ++i) {
      const float nlen = obs_vec3_len(m.verts[i].normal);
      REQUIRE(nlen > 0.9f);
      REQUIRE(nlen < 1.1f);
    }
    for (uint32_t i = 0; i < m.index_count; i += 3u) {
      const ObsVertex& v0 = m.verts[m.indices[i + 0u]];
      const ObsVertex& v1 = m.verts[m.indices[i + 1u]];
      const ObsVertex& v2 = m.verts[m.indices[i + 2u]];
      const ObsVec3 geoN = obs_vec3_cross(obs_vec3_sub(v1.pos, v0.pos),
                                          obs_vec3_sub(v2.pos, v0.pos));
      if (obs_vec3_len_sq(geoN) > 1e-10f) {
        const ObsVec3 avgN = obs_vec3_add(obs_vec3_add(v0.normal, v1.normal),
                                          v2.normal);
        REQUIRE(obs_vec3_dot(geoN, avgN) > 0.0f);
      }
    }
  };

  ObsMesh m;
  obs_mesh_init(&m);
  const ObsVec3 c = obs_vec3(0.0f, 0.0f, 0.0f);

  SECTION("All 11 procedural mesh builders produce valid topology") {
    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_box(&m, c, 2.0f, 2.0f, 2.0f, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_chamfered_pillar(&m, c, 1.0f, 4.0f, 0.25f, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_fluted_column(&m, c, 0.8f, 5.0f, 12, 24, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_vaulted_arch(&m, c, 2.0f, 2.8f, 1.0f, 12, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_dome(&m, c, 5.0f, 8, 16, 1, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_dome(&m, c, 5.0f, 8, 16, 0, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_torus(&m, c, 3.0f, 0.4f, 16, 8, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_gear(&m, c, 0.5f, 2.0f, 0.35f, 0.4f, 12, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_astrolabe_ring(&m, c, 2.2f, 2.6f, 0.2f, 24, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_crystal(&m, c, 1.0f, 2.0f, 6, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_shield_petal(&m, c, 1.2f, 2.4f, 0.3f, 0xFFFFFFFFu) == 1);
    verifyMesh(m);

    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_quad_billboard(&m, c, obs_vec3(1, 0, 0),
                                           obs_vec3(0, 1, 0), 2.0f, 2.0f,
                                           0xFFFFFFFFu) == 1);
    verifyMesh(m);
  }

  SECTION("Shadow-volume extrusion from closed box produces front cap, back cap & silhouette sides") {
    obs_mesh_clear(&m);
    REQUIRE(obs_mesh_append_box(&m, c, 2.0f, 2.0f, 2.0f, 0xFFFFFFFFu) == 1);

    ObsMesh vol;
    obs_mesh_init(&vol);
    // Light directly above +Y sees exactly 1 face (2 triangles) -> 4 silhouette edges (8 side tris)
    // Total triangles = 2 (front cap) + 2 (back cap) + 8 (silhouette sides) = 12 triangles = 36 indices
    REQUIRE(obs_extrude_shadow_volume(&m, obs_vec3(0.0f, 10.0f, 0.0f), 25.0f, &vol) == 1);
    verifyMesh(vol);
    REQUIRE(vol.index_count == 36u);

    // Light at diagonal (10, 10, 10) sees 3 faces (6 triangles) -> 6 silhouette edges (12 side tris)
    // Total = 6 + 6 + 12 = 24 triangles = 72 indices
    REQUIRE(obs_extrude_shadow_volume(&m, obs_vec3(10.0f, 10.0f, 10.0f), 25.0f, &vol) == 1);
    verifyMesh(vol);
    REQUIRE(vol.index_count == 72u);

    obs_mesh_free(&vol);
  }

  obs_mesh_free(&m);
}

TEST_CASE("Observatory Framework: obs_texgen generators, mipchain & TextureManager encoder parity",
          "[Observatory][TexGen]") {
  const int W = 16;
  const int H = 16;
  std::vector<uint32_t> src(static_cast<size_t>(W * H), 0u);
  std::vector<uint8_t> p8(static_cast<size_t>(W * H), 0u);
  uint32_t pal[256];

  SECTION("All procedural texture generators & mipmap pyramid produce non-degenerate output") {
    obs_tex_brushed_metal(src.data(), W, H, 0);
    REQUIRE(src[0] != 0u);
    obs_tex_marble(src.data(), W, H, 1);
    REQUIRE(src[W * 4 + 4] != 0u);
    obs_tex_masonry(src.data(), W, H);
    REQUIRE(src[W * 3 + 3] != 0u);
    obs_tex_molten_amber(p8.data(), W, H);
    obs_palette_molten_amber(pal, 0.25f);
    REQUIRE(pal[128] != pal[0]);
    obs_palette_plasma_arc(pal, 0.5f);
    REQUIRE(pal[128] != pal[0]);
    obs_tex_filigree_grate(src.data(), W, H, 1);
    obs_tex_runes_decal(src.data(), W, H);
    obs_tex_envmap_chrome(src.data(), W, H);
    obs_tex_lightmap_glow(src.data(), W, H, 1);
    obs_tex_shield_crest(src.data(), W, H);

    const int expectedCount = obs_mipchain_texel_count(W, H, 0);
    REQUIRE(expectedCount == 16 * 16 + 8 * 8 + 4 * 4 + 2 * 2 + 1);
    std::vector<uint32_t> chain(static_cast<size_t>(expectedCount), 0u);
    REQUIRE(obs_build_mipchain_rgba(src.data(), W, H, chain.data(), 0) ==
            expectedCount);
  }

  SECTION("Texture format encoders round-trip cleanly through TextureManager decoders") {
    auto& tm = GlideWrapper::TextureManager::GetInstance();
    tm.ClearTextures();

    // Canonical Glide 2 LOD index 4 == 16x16, aspect 3 == 1x1
    constexpr int32_t kLod16 = 4;
    constexpr uint32_t kAspect1x1 = 3u;

    // Generate rich amber-and-indigo chrome reflection map as opaque test source
    obs_tex_envmap_chrome(src.data(), W, H);

    // 1. YIQ_422 + NCC table
    {
      std::vector<uint8_t> yiq(static_cast<size_t>(W * H));
      ObsNccTable ncc;
      static_assert(sizeof(ObsNccTable) == sizeof(GuNccTable),
                    "ObsNccTable must be binary-compatible with GuNccTable");
      obs_encode_yiq422_ncc(src.data(), W, H, yiq.data(), &ncc);

      REQUIRE(tm.DownloadTable(0u, 0u /* GR_TEXTABLE_NCC0 */, &ncc));
      tm.SetActiveNccTable(0u, 0u);
      REQUIRE(tm.DownloadMipMap(0u, 0x0000u, kLod16, kLod16, kAspect1x1,
                                0x1u /* GR_TEXFMT_YIQ_422 */, yiq.data()));
      auto* vt = tm.GetTexture(0u, 0x0000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      REQUIRE(MeanAbsRgbError(src, vt->swizzledMipLevels[0]) < 24.0);
    }

    // 2. DXT1 opaque + 1-bit alpha cutout (filigree grate)
    {
      std::vector<uint32_t> grate(static_cast<size_t>(W * H));
      obs_tex_filigree_grate(grate.data(), W, H, 0 /* 1-bit alpha cutout */);
      std::vector<uint8_t> dxt1(static_cast<size_t>((W / 4) * (H / 4) * 8));
      obs_encode_dxt1(grate.data(), W, H, dxt1.data(), 1);

      REQUIRE(tm.DownloadMipMap(0u, 0x1000u, kLod16, kLod16, kAspect1x1,
                                0x16u /* GR_TEXFMT_ARGB_CMP_DXT1 */, dxt1.data()));
      auto* vt = tm.GetTexture(0u, 0x1000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      int transMatches = 0, transTotal = 0;
      for (size_t i = 0; i < grate.size(); ++i) {
        if (obs_argb_a(grate[i]) < 128u) {
          ++transTotal;
          if (obs_argb_a(vt->swizzledMipLevels[0][i]) == 0u) ++transMatches;
        }
      }
      REQUIRE(transTotal > 0);
      REQUIRE(transMatches == transTotal);
    }

    // 3. DXT3 (explicit 4-bit alpha)
    {
      std::vector<uint32_t> glow(static_cast<size_t>(W * H));
      obs_tex_lightmap_glow(glow.data(), W, H, 1);
      std::vector<uint8_t> dxt3(static_cast<size_t>((W / 4) * (H / 4) * 16));
      obs_encode_dxt3(glow.data(), W, H, dxt3.data());

      REQUIRE(tm.DownloadMipMap(0u, 0x2000u, kLod16, kLod16, kAspect1x1,
                                0x18u /* GR_TEXFMT_ARGB_CMP_DXT3 */, dxt3.data()));
      auto* vt = tm.GetTexture(0u, 0x2000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      REQUIRE(MeanAbsRgbError(glow, vt->swizzledMipLevels[0]) < 20.0);
    }

    // 4. DXT5 (interpolated alpha)
    {
      std::vector<uint32_t> glow(static_cast<size_t>(W * H));
      obs_tex_lightmap_glow(glow.data(), W, H, 0);
      std::vector<uint8_t> dxt5(static_cast<size_t>((W / 4) * (H / 4) * 16));
      obs_encode_dxt5(glow.data(), W, H, dxt5.data());

      REQUIRE(tm.DownloadMipMap(0u, 0x3000u, kLod16, kLod16, kAspect1x1,
                                0x1Au /* GR_TEXFMT_ARGB_CMP_DXT5 */, dxt5.data()));
      auto* vt = tm.GetTexture(0u, 0x3000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      REQUIRE(MeanAbsRgbError(glow, vt->swizzledMipLevels[0]) < 20.0);
    }

    // 5. FXT1 (8x4 CC_MIXED opaque + alpha cutout)
    {
      std::vector<uint8_t> fxt1(static_cast<size_t>((W / 8) * (H / 4) * 16));
      obs_encode_fxt1(src.data(), W, H, fxt1.data(), 0);

      REQUIRE(tm.DownloadMipMap(0u, 0x4000u, kLod16, kLod16, kAspect1x1,
                                0x11u /* GR_TEXFMT_ARGB_CMP_FXT1 */, fxt1.data()));
      auto* vt = tm.GetTexture(0u, 0x4000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      REQUIRE(MeanAbsRgbError(src, vt->swizzledMipLevels[0]) < 18.0);
    }

    // 6. YUYV_422
    {
      std::vector<uint16_t> yuyv(static_cast<size_t>(W * H));
      obs_encode_yuyv422(src.data(), W, H, yuyv.data());

      REQUIRE(tm.DownloadMipMap(0u, 0x5000u, kLod16, kLod16, kAspect1x1,
                                0x13u /* GR_TEXFMT_YUYV_422 */, yuyv.data()));
      auto* vt = tm.GetTexture(0u, 0x5000u);
      REQUIRE(vt != nullptr);
      REQUIRE(!vt->swizzledMipLevels.empty());
      REQUIRE(MeanAbsRgbError(src, vt->swizzledMipLevels[0]) < 16.0);
    }

    tm.ClearTextures();
  }
}

TEST_CASE("Observatory Framework: obs_hud RGB565 LFB primitives & obs_cli parser",
          "[Observatory][Hud][Cli]") {
  SECTION("HUD primitives honor padded strideInBytes without out-of-bounds writes") {
    constexpr int W = 64;
    constexpr int H = 48;
    constexpr uint32_t kStrideBytes = (W + 16) * 2u; /* 16-pixel sentinel pad */
    std::vector<uint8_t> buf(static_cast<size_t>(H) * kStrideBytes, 0xAAu);

    ObsLfbSurface surf;
    surf.lfb_ptr = buf.data();
    surf.stride_bytes = kStrideBytes;
    surf.width = W;
    surf.height = H;

    obs_lfb_rect(&surf, 0, 0, W, H, OBS_COL565_OBSIDIAN, 1);
    obs_lfb_text(&surf, 4, 4, "OBS 3DFX", OBS_COL565_AMBER, 1);
    const float wave[4] = {-0.8f, 0.5f, -0.3f, 0.9f};
    obs_lfb_oscilloscope(&surf, 2, 16, 28, 16, wave, 4,
                         OBS_COL565_CHROME, OBS_COL565_CYAN);
    const float pois[4] = {2.0f, -3.0f, -4.0f, 5.0f};
    obs_lfb_minimap(&surf, 34, 16, 26, 26, 0.0f, 0.0f, 0.5f, 10.0f,
                    pois, 2, OBS_COL565_GOLD, OBS_COL565_GREEN, OBS_COL565_AMBER);

    // Sentinel padding bytes at end of every scanline must remain untouched
    for (int y = 0; y < H; ++y) {
      for (uint32_t b = W * 2u; b < kStrideBytes; ++b) {
        REQUIRE(buf[static_cast<size_t>(y) * kStrideBytes + b] == 0xAAu);
      }
    }
  }

  SECTION("CLI parser handles all Observatory flags and rejects unknown flags") {
    ObsCliConfig cfg;
    char a0[] = "obs_demo";
    char a1[] = "--res";
    char a2[] = "1024";
    char a3[] = "--frames";
    char a4[] = "120";
    char a5[] = "--seconds";
    char a6[] = "4.5";
    char a7[] = "--auto";
    char a8[] = "--headless";
    char a9[] = "--lowpoly";
    char* argv[] = {a0, a1, a2, a3, a4, a5, a6, a7, a8, a9};

    REQUIRE(obs_cli_parse(10, argv, &cfg) == 1);
    REQUIRE(cfg.res_width == 1024);
    REQUIRE(cfg.res_height == 768);
    REQUIRE(cfg.max_frames == 120);
    REQUIRE(std::fabs(cfg.max_seconds - 4.5) < 1e-6);
    REQUIRE(cfg.auto_tour == 1);
    REQUIRE(cfg.headless == 1);
    REQUIRE(cfg.lowpoly == 1);
    REQUIRE(obs_should_stop(&cfg, 120, 1.0) == 1);
    REQUIRE(obs_should_stop(&cfg, 10, 5.0) == 1);
    REQUIRE(obs_should_stop(&cfg, 10, 1.0) == 0);

    char bad[] = "--bogus";
    char* bad_argv[] = {a0, bad};
    REQUIRE(obs_cli_parse(2, bad_argv, &cfg) == 0);
  }
}
