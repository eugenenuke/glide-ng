#version 450

// SPDX-FileCopyrightText: 2020-2026 The DOSBox Staging Team
// SPDX-FileCopyrightText: 2020-2021 Hyllian <sergiogdb@gmail.com>
// SPDX-FileCopyrightText: 2020 Tyrells
// SPDX-FileCopyrightText: 2026 glide-ng Contributors
// SPDX-License-Identifier: MIT
//
// Hyllian's CRT Shader (crt-hyllian) adapted for glide-ng Vulkan presentation.
// Includes hunterk's public-domain CRT phosphor mask_weights() function.

layout(set = 0, binding = 0) uniform sampler2D uSrcTex;
layout(set = 0, binding = 1) uniform sampler2D uGammaLut;

layout(push_constant) uniform CrtPush {
  vec4 rectNdc;    // (x0, y0, x1, y1) in Vulkan NDC [-1, +1] (used by hud.vert)
  vec4 dims;       // xy = guestSize, zw = dstOriginPx (dst.x, dst.y)
  vec4 beam;       // x = scanlinesStrength, y = beamMinWidth, z = beamMaxWidth, w = colorBoost
  vec4 maskGamma;  // x = phosphorLayout, y = maskIntensity, z = inputGamma, w = outputGamma
  vec4 flags;      // x = useGammaLut (>0.5), y = antiRinging, z = sharpnessHack, w = hfilterProfile (>0.5 => Catmull-Rom)
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

// CRT phosphor mask weights by hunterk (Public Domain), adapted from
// cgwg's crt-geom-deluxe LUTs. Active layouts match DOSBox Staging presets.
vec3 mask_weights(vec2 coord, float mask_intensity, int phosphor_layout) {
  vec3 weights = vec3(1.0, 1.0, 1.0);

  float on = 1.0;
  float off = 1.0 - mask_intensity;

  vec3 red     = vec3(on,  off, off);
  vec3 green   = vec3(off, on,  off);
  vec3 blue    = vec3(off, off, on);
  vec3 magenta = vec3(on,  off, on);
  vec3 yellow  = vec3(on,  on,  off);
  vec3 cyan    = vec3(off, on,  on);
  vec3 black   = vec3(off, off, off);

  vec3 aperture_weights = mix(magenta, green, floor(mod(coord.x, 2.0)));

  if (phosphor_layout == 0) {
    return weights;
  } else if (phosphor_layout == 1) {
    return aperture_weights;
  } else if (phosphor_layout == 2) {
    vec3 inverse_aperture = mix(green, magenta, floor(mod(coord.x, 2.0)));
    return mix(aperture_weights, inverse_aperture, floor(mod(coord.y, 2.0)));
  } else if (phosphor_layout == 4) {
    return mix(yellow, blue, floor(mod(coord.x, 2.0)));
  } else if (phosphor_layout == 9) {
    vec3 big_ap_rgb[4] = vec3[4](red, yellow, cyan, blue);
    int w = int(floor(mod(coord.x, 4.0)));
    return big_ap_rgb[w];
  } else if (phosphor_layout == 11) {
    vec3 delta_1_1[4] = vec3[4](red, green, blue, black);
    vec3 delta_1_2[4] = vec3[4](blue, black, red, green);
    int w = int(floor(mod(coord.y, 2.0)));
    int z = int(floor(mod(coord.x, 4.0)));
    return (w == 1) ? delta_1_1[z] : delta_1_2[z];
  } else if (phosphor_layout == 14) {
    vec3 slot2_1[6] = vec3[6](magenta, green, black, black,   black, black);
    vec3 slot2_2[6] = vec3[6](magenta, green, black, magenta, green, black);
    vec3 slot2_3[6] = vec3[6](black,   black, black, magenta, green, black);
    int w = int(floor(mod(coord.y, 3.0)));
    int z = int(floor(mod(coord.x, 6.0)));
    return (w == 1) ? slot2_1[z] : (w == 2) ? slot2_2[z] : slot2_3[z];
  } else if (phosphor_layout == 17) {
    vec3 slot_1[10] = vec3[10](red,   magenta, blue,  green, green, red,   magenta, blue,  green, green);
    vec3 slot_2[10] = vec3[10](black, blue,    blue,  green, green, red,   red,     black, black, black);
    vec3 slot_3[10] = vec3[10](red,   magenta, blue,  green, green, red,   magenta, blue,  green, green);
    vec3 slot_4[10] = vec3[10](red,   red,     black, black, black, black, blue,    blue,  green, green);
    int w = int(floor(mod(coord.y, 4.0)));
    int z = int(floor(mod(coord.x, 10.0)));
    return (w == 1) ? slot_1[z] : (w == 2) ? slot_2[z] : (w == 3) ? slot_3[z] : slot_4[z];
  }
  return weights;
}

mat4 get_hfilter_profile(float hfilterProfile) {
  float bf = 0.0;
  float cf = (hfilterProfile > 0.5) ? 0.5 : 0.0;

  return mat4(
                 (-bf - 6.0 * cf) / 6.0,          (3.0 * bf + 12.0 * cf) / 6.0, (-3.0 * bf - 6.0 * cf) / 6.0,             bf / 6.0,
       (12.0 - 9.0 * bf - 6.0 * cf) / 6.0, (-18.0 + 12.0 * bf + 6.0 * cf) / 6.0,                         0.0, (6.0 - 2.0 * bf) / 6.0,
      -(12.0 - 9.0 * bf - 6.0 * cf) / 6.0,  (18.0 - 15.0 * bf - 12.0 * cf) / 6.0, (3.0 * bf + 6.0 * cf) / 6.0,             bf / 6.0,
                  (bf + 6.0 * cf) / 6.0,                                    -cf,                         0.0,                 0.0
  );
}

vec4 sampleLinear(vec2 uv) {
  vec3 c = texture(uSrcTex, uv).rgb;
  if (pc.flags.x > 0.5) {
    vec3 corrected;
    corrected.r = texture(uGammaLut, vec2((c.r * 255.0 + 0.5) / 256.0, 0.5)).r;
    corrected.g = texture(uGammaLut, vec2((c.g * 255.0 + 0.5) / 256.0, 0.5)).g;
    corrected.b = texture(uGammaLut, vec2((c.b * 255.0 + 0.5) / 256.0, 0.5)).b;
    c = corrected;
  }
  return vec4(pow(clamp(c, vec3(0.0), vec3(1.0)), vec3(pc.maskGamma.z)), 1.0);
}

void main() {
  float scanlines_strength = 4.0 * pc.beam.x;
  float beam_min_width     = pc.beam.y;
  float beam_max_width     = pc.beam.z;
  float color_boost        = pc.beam.w;

  vec2 TextureSize = vec2(pc.dims.x * pc.flags.z, pc.dims.y);
  vec2 dx = vec2(1.0 / TextureSize.x, 0.0);
  vec2 dy = vec2(0.0, 1.0 / TextureSize.y);

  vec2 pix_coord = vUV * TextureSize + vec2(-0.5, 0.5);
  vec2 tc = (floor(pix_coord) + vec2(0.5, 0.5)) / TextureSize;
  vec2 fp = fract(pix_coord);

  vec4 c00 = sampleLinear(tc - dx - dy);
  vec4 c01 = sampleLinear(tc - dy);
  vec4 c02 = sampleLinear(tc + dx - dy);
  vec4 c03 = sampleLinear(tc + 2.0 * dx - dy);

  vec4 c10 = sampleLinear(tc - dx);
  vec4 c11 = sampleLinear(tc);
  vec4 c12 = sampleLinear(tc + dx);
  vec4 c13 = sampleLinear(tc + 2.0 * dx);

  mat4 invX = get_hfilter_profile(pc.flags.w);

  mat4 color_matrix0 = mat4(c00, c01, c02, c03);
  mat4 color_matrix1 = mat4(c10, c11, c12, c13);

  vec4 invX_Px = vec4(fp.x * fp.x * fp.x, fp.x * fp.x, fp.x, 1.0) * invX;
  vec4 color0  = color_matrix0 * invX_Px;
  vec4 color1  = color_matrix1 * invX_Px;

  // Anti-ringing
  vec4 min_sample0 = min(c01, c02);
  vec4 max_sample0 = max(c01, c02);
  vec4 min_sample1 = min(c11, c12);
  vec4 max_sample1 = max(c11, c12);

  vec4 aux = color0;
  color0   = clamp(color0, min_sample0, max_sample0);
  color0   = mix(aux, color0, pc.flags.y * step(0.0, (c00 - c01) * (c02 - c03)));

  aux      = color1;
  color1   = clamp(color1, min_sample1, max_sample1);
  color1   = mix(aux, color1, pc.flags.y * step(0.0, (c10 - c11) * (c12 - c13)));

  float pos0 = fp.y;
  float pos1 = 1.0 - fp.y;

  vec4 lum0 = mix(vec4(beam_min_width), vec4(beam_max_width), color0);
  vec4 lum1 = mix(vec4(beam_min_width), vec4(beam_max_width), color1);

  vec4 d0 = scanlines_strength * pos0 / (lum0 + 0.0000001);
  vec4 d1 = scanlines_strength * pos1 / (lum1 + 0.0000001);

  d0 = exp(-d0 * d0);
  d1 = exp(-d1 * d1);

  vec4 color = color_boost * (color0 * d0 + color1 * d1);

  vec2 mask_coords = gl_FragCoord.xy - pc.dims.zw;
  color.rgb *= mask_weights(mask_coords, pc.maskGamma.y, int(pc.maskGamma.x + 0.5));

  vec3 outRgb = clamp(
      pow(max(color.rgb, vec3(0.0)), vec3(1.0 / max(pc.maskGamma.w, 0.1))),
      0.0, 1.0);
  outColor = vec4(outRgb, 1.0);
}
