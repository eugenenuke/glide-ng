#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace GlideWrapper {

// Sentinel TMU start address indicating no texture is currently bound.
inline constexpr uint32_t kUnboundTexAddress = 0xFFFFFFFFu;

// Bit 31 of packed VSA-100 / Napalm extended combiner state words; when set,
// the extended combiner equation overrides legacy Glide 2.x/3.x combine mode.
inline constexpr uint32_t kExtCombineActiveBit = 0x80000000u;

// Glide LFB target buffer identifiers (mirrors GR_BUFFER_* ABI without pulling
// platform Glide headers into backend cores).
inline constexpr uint32_t kLfbBufferFront = 0u;  // GR_BUFFER_FRONTBUFFER
inline constexpr uint32_t kLfbBufferBack = 1u;   // GR_BUFFER_BACKBUFFER
inline constexpr uint32_t kLfbBufferAux = 2u;    // GR_BUFFER_AUXBUFFER

// Glide LFB 16-bit depth/alpha source format (GR_LFB_SRC_FMT_ZA16).
inline constexpr uint32_t kLfbSrcFmtZa16 = 0x0Fu;

// 24-bit unsigned normalized depth buffer scaling constants (2^24 - 1).
inline constexpr uint32_t kDepth24MaxU32 = 0x00FFFFFFu;  // 16777215
inline constexpr float kDepth24MaxF = 16777215.0f;
inline constexpr float kInvDepth24MaxF = 1.0f / kDepth24MaxF;

// Byte-replication multipliers for expanding an 8-bit intensity/alpha sample
// across packed 32-bit RGB (0x00RRGGBB) or RGBA (0xAARRGGBB) lanes.
inline constexpr uint32_t kRgbByteBroadcast = 0x00010101u;
inline constexpr uint32_t kRgbaByteBroadcast = 0x01010101u;

// Authentic 3dfx Voodoo (SST-1/CVG/H3/VSA-100) MSB-to-LSB channel bit
// replication. Real silicon replicates top MSBs into LSBs rather than floored
// `(i * 255) / MaxVal`, which exact 8-bit `grChromakeyValue` comparisons on
// RGB_565 / ARGB_1555 / RGB_332 / ARGB_8332 textures depend on.
inline constexpr uint8_t Expand3To8(uint32_t c3) noexcept {
  const uint32_t v = c3 & 0x7u;
  return static_cast<uint8_t>((v << 5) | (v << 2) | (v >> 1));
}

inline constexpr uint8_t Expand5To8(uint32_t c5) noexcept {
  const uint32_t v = c5 & 0x1Fu;
  return static_cast<uint8_t>((v << 3) | (v >> 2));
}

inline constexpr uint8_t Expand6To8(uint32_t c6) noexcept {
  const uint32_t v = c6 & 0x3Fu;
  return static_cast<uint8_t>((v << 2) | (v >> 4));
}

template <std::size_t N, uint8_t (*ExpandFn)(uint32_t) noexcept>
constexpr std::array<uint8_t, N> MakeBitRepLut() noexcept {
  std::array<uint8_t, N> lut{};
  for (std::size_t i = 0; i < N; ++i) {
    lut[i] = ExpandFn(static_cast<uint32_t>(i));
  }
  return lut;
}

inline constexpr std::array<uint8_t, 8> kExpand3 =
    MakeBitRepLut<8, Expand3To8>();
inline constexpr std::array<uint8_t, 32> kExpand5 =
    MakeBitRepLut<32, Expand5To8>();
inline constexpr std::array<uint8_t, 64> kExpand6 =
    MakeBitRepLut<64, Expand6To8>();

}  // namespace GlideWrapper
