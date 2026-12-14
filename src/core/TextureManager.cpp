#include "TextureManager.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "core/BackendManager.h"
#include "core/GlideConstants.h"
#include "core/GlideEntryCommon.h"
#include "core/IGraphicsBackend.h"
#include "core/SimdKernels.h"
#include "core/Telemetry.h"
#include "core/WrapperConfig.h"

namespace GlideWrapper {

namespace {
uint64_t CalcSwizzledUploadBytes(const VirtualTexture& tex) {
  uint64_t total = 0;
  if (tex.swizzledMipLevels.empty() && !tex.rawCompressedMipLevels.empty()) {
    for (const auto& lvl : tex.rawCompressedMipLevels) {
      total += static_cast<uint64_t>(lvl.size());
    }
    return total;
  }
  for (const auto& lvl : tex.swizzledMipLevels) {
    total += static_cast<uint64_t>(lvl.size()) * sizeof(uint32_t);
  }
  return total;
}
GuNccTable GetActiveNccTableOrDefault(const GuNccTable* nccTables,
                                      const bool* nccTablesLoaded,
                                      uint32_t activeNccTable) {
  if (nccTablesLoaded[activeNccTable]) {
    return nccTables[activeNccTable];
  }
  // Return a default identity table (grayscale mapping)
  GuNccTable ncc;
  for (int y = 0; y < 16; ++y) {
    int val = y * 255 / 15;
    ncc.yRGB[y] = val;
  }
  std::memset(ncc.iRGB, 0, sizeof(ncc.iRGB));
  std::memset(ncc.qRGB, 0, sizeof(ncc.qRGB));
  return ncc;
}

inline int16_t sign_extend_9bit(int16_t val) {
  // Sign-extend from 9-bit two's complement: handles both already-signed
  // FxI16 (-256..255) and unsigned 9-bit (0..511) representations without
  // double-subtracting 512 on negative FxI16 inputs.
  const int32_t v = static_cast<int32_t>(val) & 0x01FF;
  return static_cast<int16_t>((v & 0x0100) ? (v - 512) : v);
}

uint32_t swizzleYiq(uint8_t val, const GuNccTable& ncc) {
  uint8_t y = (val >> 4) & 0xF;
  uint8_t i = (val >> 2) & 0x3;
  uint8_t q = val & 0x3;

  int r = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][0]) +
          sign_extend_9bit(ncc.qRGB[q][0]);
  int g = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][1]) +
          sign_extend_9bit(ncc.qRGB[q][1]);
  int b = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][2]) +
          sign_extend_9bit(ncc.qRGB[q][2]);

  r = std::clamp(r, 0, 255);
  g = std::clamp(g, 0, 255);
  b = std::clamp(b, 0, 255);

  return (255u << 24) | (static_cast<uint32_t>(r) << 16) |
         (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

uint32_t swizzleAyiq(uint16_t val, const GuNccTable& ncc) {
  uint8_t a = (val >> 8) & 0xFF;
  uint8_t y = (val >> 4) & 0xF;
  uint8_t i = (val >> 2) & 0x3;
  uint8_t q = val & 0x3;

  int r = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][0]) +
          sign_extend_9bit(ncc.qRGB[q][0]);
  int g = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][1]) +
          sign_extend_9bit(ncc.qRGB[q][1]);
  int b = ncc.yRGB[y] + sign_extend_9bit(ncc.iRGB[i][2]) +
          sign_extend_9bit(ncc.qRGB[q][2]);

  r = std::clamp(r, 0, 255);
  g = std::clamp(g, 0, 255);
  b = std::clamp(b, 0, 255);

  return (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) |
         (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

uint32_t swizzleAp88(uint16_t val, const uint32_t* palette) {
  uint8_t a = (val >> 8) & 0xFF;
  uint8_t idx = val & 0xFF;
  uint32_t color = palette[idx];
  return (static_cast<uint32_t>(a) << 24) | (color & 0x00FFFFFF);
}

// Returns bytes-per-texel (1 or 2) for uncompressed Glide texture formats whose
// TMU linear RAM layout depends only on texel bit-width (8-bit vs 16-bit), or 0
// for block-compressed/reserved formats. Authentic 3dfx hardware downloads raw
// 8-bit/16-bit texels in grTexDownloadMipMap* and interprets the pixel format
// at grTexSource() time via info->format (e.g., Requiem downloads ARGB_1555
// lightmaps with GR_TEXFMT_RGB_565 and binds them as GR_TEXFMT_ARGB_1555).
uint32_t GetUncompressedBytesPerTexel(uint32_t format) {
  if (format <= 0x6u) return 1u;
  if (format >= 0x8u && format <= 0xeu) return 2u;
  return 0u;
}

inline uint64_t FastHashBytes64(uint64_t h, const uint8_t* data, size_t len) {
  return Hash::NonZeroHash64(GetSimdKernels().HashBytes64(h, data, len));
}

uint64_t HashTableBytes(const void* data, size_t len) {
  return FastHashBytes64(Hash::kFnv1aOffsetBasis64,
                         reinterpret_cast<const uint8_t*>(data), len);
}

// Domain tag separating lazily-computed per-level raw table hashes from
// single-call DownloadMipMap incomingHash values (prevents false bypasses in
// DownloadMipMap's rawDataHash equality check while giving
// CalculateVirtualTextureHash a stable O(1) key across palette/NCC table swaps).
constexpr uint64_t kLazyRawTableHashDomainTag = 0x50414C5441424C45ULL;  // "PALTABLE"

uint64_t ComputeRawTableDataHash(const VirtualTexture& tex) {
  uint64_t h = Hash::kFnv1aOffsetBasis64 ^ kLazyRawTableHashDomainTag;
  const uint32_t header[4] = {
      static_cast<uint32_t>(tex.largeLod),
      static_cast<uint32_t>(tex.smallLod),
      tex.aspectRatio,
      tex.format,
  };
  h = FastHashBytes64(h, reinterpret_cast<const uint8_t*>(header),
                      sizeof(header));
  auto hashVec8 = [&h](const std::vector<std::vector<uint8_t>>& levels) {
    if (levels.empty()) return false;
    for (const auto& lvl : levels) {
      const uint32_t sz = static_cast<uint32_t>(lvl.size());
      h = FastHashBytes64(h, reinterpret_cast<const uint8_t*>(&sz), sizeof(sz));
      if (!lvl.empty()) {
        h = FastHashBytes64(h, lvl.data(), lvl.size());
      }
    }
    return true;
  };
  auto hashVec16 = [&h](const std::vector<std::vector<uint16_t>>& levels) {
    if (levels.empty()) return false;
    for (const auto& lvl : levels) {
      const uint32_t sz = static_cast<uint32_t>(lvl.size());
      h = FastHashBytes64(h, reinterpret_cast<const uint8_t*>(&sz), sizeof(sz));
      if (!lvl.empty()) {
        h = FastHashBytes64(h, reinterpret_cast<const uint8_t*>(lvl.data()),
                            lvl.size() * sizeof(uint16_t));
      }
    }
    return true;
  };
  bool hashed = false;
  if (tex.format == 0x5u || tex.format == 0x6u) {
    hashed = hashVec8(tex.raw8BitMipLevels);
  } else if (tex.format == 0x1u) {
    hashed = hashVec8(tex.rawYiqMipLevels);
  } else if (tex.format == 0x9u) {
    hashed = hashVec16(tex.rawAyiqMipLevels);
  } else if (tex.format == 0xeu) {
    hashed = hashVec16(tex.rawAp88MipLevels);
  }
  return hashed ? Hash::NonZeroHash64(h) : 0ULL;
}

constexpr uint32_t kTexFmtFxt1 = 0x11u;
constexpr uint32_t kTexFmtArgb8888 = 0x12u;
constexpr uint32_t kTexFmtYuyv422 = 0x13u;
constexpr uint32_t kTexFmtUyvy422 = 0x14u;
constexpr uint32_t kTexFmtAyuv444 = 0x15u;
constexpr uint32_t kTexFmtDxt1 = 0x16u;
constexpr uint32_t kTexFmtDxt2 = 0x17u;
constexpr uint32_t kTexFmtDxt3 = 0x18u;
constexpr uint32_t kTexFmtDxt4 = 0x19u;
constexpr uint32_t kTexFmtDxt5 = 0x1Au;
constexpr uint32_t kTexFmtRgb888 = 0xFFu;

inline bool IsHardwareBcnFormat(uint32_t format) {
  return format >= kTexFmtDxt1 && format <= kTexFmtDxt5;
}

inline uint32_t CalculateLevelByteSize(uint32_t w, uint32_t h,
                                       uint32_t format) {
  switch (format) {
    case kTexFmtFxt1:
      return ((w + 7u) / 8u) * ((h + 3u) / 4u) * 16u;
    case kTexFmtDxt1:
      return ((w + 3u) / 4u) * ((h + 3u) / 4u) * 8u;
    case kTexFmtDxt2:
    case kTexFmtDxt3:
    case kTexFmtDxt4:
    case kTexFmtDxt5:
      return ((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u;
    case kTexFmtArgb8888:
    case kTexFmtAyuv444:
      return w * h * 4u;
    case kTexFmtRgb888:
      return w * h * 3u;
    case kTexFmtYuyv422:
    case kTexFmtUyvy422:
      return w * h * 2u;
    default: {
      const uint32_t bpp = (format >= 0x10u) ? 4u : ((format >= 0x8u) ? 2u : 1u);
      return w * h * bpp;
    }
  }
}

// BT.601 studio-swing YUV -> RGB matching 3dfx Texus2 (_txCalcRGBFromYUV).
inline uint32_t CalcRgbFromYuv(uint32_t y, uint32_t u, uint32_t v,
                               uint32_t alpha) {
  const int y16 = static_cast<int>(y) - 16;
  const int u128 = static_cast<int>(u) - 128;
  const int v128 = static_cast<int>(v) - 128;
  const int r = std::clamp(
      static_cast<int>(1.164f * y16 + 1.596f * v128 + 0.5f), 0, 255);
  const int g = std::clamp(
      static_cast<int>(1.164f * y16 - 0.391f * u128 - 0.813f * v128 + 0.5f), 0,
      255);
  const int b = std::clamp(
      static_cast<int>(1.164f * y16 + 2.018f * u128 + 0.5f), 0, 255);
  return (alpha << 24) | (static_cast<uint32_t>(r) << 16) |
         (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

inline void DecodeDxtColorBlock(const uint8_t blk[8], bool allowTransparent,
                                uint32_t out16[16]) {
  uint16_t c0 = 0, c1 = 0;
  uint32_t indices = 0;
  std::memcpy(&c0, blk + 0, 2);
  std::memcpy(&c1, blk + 2, 2);
  std::memcpy(&indices, blk + 4, 4);

  uint32_t pal[4];
  const uint32_t r0 = kExpand5[(c0 >> 11) & 0x1Fu];
  const uint32_t g0 = kExpand6[(c0 >> 5) & 0x3Fu];
  const uint32_t b0 = kExpand5[c0 & 0x1Fu];
  const uint32_t r1 = kExpand5[(c1 >> 11) & 0x1Fu];
  const uint32_t g1 = kExpand6[(c1 >> 5) & 0x3Fu];
  const uint32_t b1 = kExpand5[c1 & 0x1Fu];

  pal[0] = 0xFF000000u | (r0 << 16) | (g0 << 8) | b0;
  pal[1] = 0xFF000000u | (r1 << 16) | (g1 << 8) | b1;
  if (!allowTransparent || c0 > c1) {
    const uint32_t r2 = (2u * r0 + r1 + 1u) / 3u;
    const uint32_t g2 = (2u * g0 + g1 + 1u) / 3u;
    const uint32_t b2 = (2u * b0 + b1 + 1u) / 3u;
    const uint32_t r3 = (r0 + 2u * r1 + 1u) / 3u;
    const uint32_t g3 = (g0 + 2u * g1 + 1u) / 3u;
    const uint32_t b3 = (b0 + 2u * b1 + 1u) / 3u;
    pal[2] = 0xFF000000u | (r2 << 16) | (g2 << 8) | b2;
    pal[3] = 0xFF000000u | (r3 << 16) | (g3 << 8) | b3;
  } else {
    const uint32_t r2 = (r0 + r1) / 2u;
    const uint32_t g2 = (g0 + g1) / 2u;
    const uint32_t b2 = (b0 + b1) / 2u;
    pal[2] = 0xFF000000u | (r2 << 16) | (g2 << 8) | b2;
    pal[3] = 0x00000000u;
  }

  for (int i = 0; i < 16; ++i) {
    out16[i] = pal[(indices >> (i * 2)) & 3u];
  }
}

inline void DecodeDxt3AlphaBlock(const uint8_t blk[8], uint8_t outAlpha[16]) {
  uint64_t bits = 0;
  std::memcpy(&bits, blk, 8);
  for (int i = 0; i < 16; ++i) {
    outAlpha[i] = static_cast<uint8_t>(((bits >> (i * 4)) & 0xFu) * 17u);
  }
}

inline void DecodeDxt5AlphaBlock(const uint8_t blk[8], uint8_t outAlpha[16]) {
  const uint32_t a0 = blk[0];
  const uint32_t a1 = blk[1];
  uint8_t pal[8];
  pal[0] = static_cast<uint8_t>(a0);
  pal[1] = static_cast<uint8_t>(a1);
  if (a0 > a1) {
    for (uint32_t k = 1; k <= 6; ++k) {
      pal[1 + k] = static_cast<uint8_t>(((7u - k) * a0 + k * a1 + 3u) / 7u);
    }
  } else {
    for (uint32_t k = 1; k <= 4; ++k) {
      pal[1 + k] = static_cast<uint8_t>(((5u - k) * a0 + k * a1 + 2u) / 5u);
    }
    pal[6] = 0u;
    pal[7] = 255u;
  }
  uint64_t idxBits = 0;
  for (int b = 0; b < 6; ++b) {
    idxBits |= static_cast<uint64_t>(blk[2 + b]) << (b * 8);
  }
  for (int i = 0; i < 16; ++i) {
    outAlpha[i] = pal[(idxBits >> (i * 3)) & 7u];
  }
}

inline uint32_t ReadFxt1Bits(const uint32_t cc[4], int bitPos, int count) {
  const int word = bitPos >> 5;
  const int shift = bitPos & 31;
  uint64_t val = cc[word];
  if (word < 3) {
    val |= (static_cast<uint64_t>(cc[word + 1]) << 32);
  }
  return static_cast<uint32_t>((val >> shift) & ((1u << count) - 1u));
}

inline uint32_t Fxt1Lerp(uint32_t n, uint32_t t, uint32_t c0, uint32_t c1) {
  return ((n - t) * c0 + t * c1 + n / 2u) / n;
}

inline void DecodeFxt1Block(const uint8_t blk[16], uint32_t out8x4[32]) {
  uint32_t cc[4];
  std::memcpy(cc, blk, 16);
  const uint32_t mode = ReadFxt1Bits(cc, 125, 3);

  uint32_t linear[32];

  if ((mode & 6u) == 0u) {
    // CC_HI (mode "00?"): 2 RGB555 endpoints + 3-bit indices (idx 7 = transparent)
    const uint32_t b0 = kExpand5[ReadFxt1Bits(cc, 96, 5)];
    const uint32_t g0 = kExpand5[ReadFxt1Bits(cc, 101, 5)];
    const uint32_t r0 = kExpand5[ReadFxt1Bits(cc, 106, 5)];
    const uint32_t b1 = kExpand5[ReadFxt1Bits(cc, 111, 5)];
    const uint32_t g1 = kExpand5[ReadFxt1Bits(cc, 116, 5)];
    const uint32_t r1 = kExpand5[ReadFxt1Bits(cc, 121, 5)];
    for (int t = 0; t < 32; ++t) {
      const uint32_t idx = ReadFxt1Bits(cc, t * 3, 3);
      if (idx == 7u) {
        linear[t] = 0x00000000u;
      } else {
        const uint32_t r = Fxt1Lerp(6u, idx, r0, r1);
        const uint32_t g = Fxt1Lerp(6u, idx, g0, g1);
        const uint32_t b = Fxt1Lerp(6u, idx, b0, b1);
        linear[t] = 0xFF000000u | (r << 16) | (g << 8) | b;
      }
    }
  } else if (mode == 2u) {
    // CC_CHROMA (mode "010"): 4 opaque RGB555 colors + 2-bit direct indices
    uint32_t pal[4];
    for (int k = 0; k < 4; ++k) {
      const int base = 64 + k * 15;
      const uint32_t b = kExpand5[ReadFxt1Bits(cc, base, 5)];
      const uint32_t g = kExpand5[ReadFxt1Bits(cc, base + 5, 5)];
      const uint32_t r = kExpand5[ReadFxt1Bits(cc, base + 10, 5)];
      pal[k] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    for (int t = 0; t < 32; ++t) {
      linear[t] = pal[ReadFxt1Bits(cc, t * 2, 2)];
    }
  } else if (mode == 3u) {
    // CC_ALPHA (mode "011"): 3 ARGB5555 colors + lerp bit 124
    uint32_t cr[3], cg[3], cb[3], ca[3];
    for (int k = 0; k < 3; ++k) {
      const int base = 64 + k * 15;
      cb[k] = kExpand5[ReadFxt1Bits(cc, base, 5)];
      cg[k] = kExpand5[ReadFxt1Bits(cc, base + 5, 5)];
      cr[k] = kExpand5[ReadFxt1Bits(cc, base + 10, 5)];
      ca[k] = kExpand5[ReadFxt1Bits(cc, 109 + k * 5, 5)];
    }
    const bool lerp = (ReadFxt1Bits(cc, 124, 1) != 0u);
    if (lerp) {
      for (int t = 0; t < 32; ++t) {
        const int cLo = (t < 16) ? 0 : 2;
        const uint32_t idx = ReadFxt1Bits(cc, t * 2, 2);
        const uint32_t r = Fxt1Lerp(3u, idx, cr[cLo], cr[1]);
        const uint32_t g = Fxt1Lerp(3u, idx, cg[cLo], cg[1]);
        const uint32_t b = Fxt1Lerp(3u, idx, cb[cLo], cb[1]);
        const uint32_t a = Fxt1Lerp(3u, idx, ca[cLo], ca[1]);
        linear[t] = (a << 24) | (r << 16) | (g << 8) | b;
      }
    } else {
      for (int t = 0; t < 32; ++t) {
        const uint32_t idx = ReadFxt1Bits(cc, t * 2, 2);
        if (idx == 3u) {
          linear[t] = 0x00000000u;
        } else {
          linear[t] =
              (ca[idx] << 24) | (cr[idx] << 16) | (cg[idx] << 8) | cb[idx];
        }
      }
    }
  } else {
    // CC_MIXED (mode "1??"): two 4x4 sub-blocks, each with its own endpoint pair
    const bool hasAlpha = (ReadFxt1Bits(cc, 124, 1) != 0u);
    for (int half = 0; half < 2; ++half) {
      const int base0 = 64 + half * 30;
      const int base1 = base0 + 15;
      const uint32_t b0 = kExpand5[ReadFxt1Bits(cc, base0, 5)];
      const uint32_t g0Raw = ReadFxt1Bits(cc, base0 + 5, 5);
      const uint32_t r0 = kExpand5[ReadFxt1Bits(cc, base0 + 10, 5)];
      const uint32_t b1 = kExpand5[ReadFxt1Bits(cc, base1, 5)];
      const uint32_t g1Raw = ReadFxt1Bits(cc, base1 + 5, 5);
      const uint32_t r1 = kExpand5[ReadFxt1Bits(cc, base1 + 10, 5)];
      const uint32_t glsb = ReadFxt1Bits(cc, 125 + half, 1);
      const uint32_t selb = ReadFxt1Bits(cc, half == 0 ? 1 : 33, 1);

      const uint32_t g1 = kExpand6[(g1Raw << 1) | glsb];
      if (hasAlpha) {
        const uint32_t g0 = kExpand5[g0Raw];
        for (int k = 0; k < 16; ++k) {
          const int t = half * 16 + k;
          const uint32_t idx = ReadFxt1Bits(cc, t * 2, 2);
          if (idx == 3u) {
            linear[t] = 0x00000000u;
          } else if (idx == 0u) {
            linear[t] = 0xFF000000u | (r0 << 16) | (g0 << 8) | b0;
          } else if (idx == 2u) {
            linear[t] = 0xFF000000u | (r1 << 16) | (g1 << 8) | b1;
          } else {
            const uint32_t rm = (r0 + r1) / 2u;
            const uint32_t gm = (g0 + g1) / 2u;
            const uint32_t bm = (b0 + b1) / 2u;
            linear[t] = 0xFF000000u | (rm << 16) | (gm << 8) | bm;
          }
        }
      } else {
        const uint32_t g0 = kExpand6[(g0Raw << 1) | (glsb ^ selb)];
        for (int k = 0; k < 16; ++k) {
          const int t = half * 16 + k;
          const uint32_t idx = ReadFxt1Bits(cc, t * 2, 2);
          const uint32_t r = Fxt1Lerp(3u, idx, r0, r1);
          const uint32_t g = Fxt1Lerp(3u, idx, g0, g1);
          const uint32_t b = Fxt1Lerp(3u, idx, b0, b1);
          linear[t] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
      }
    }
  }

  // Remap two 4x4 sub-blocks (0..15 left, 16..31 right) into row-major 8x4.
  for (int t = 0; t < 32; ++t) {
    const int lx = ((t & 16) ? 4 : 0) + (t & 3);
    const int ly = (t >> 2) & 3;
    out8x4[ly * 8 + lx] = linear[t];
  }
}

// Hoisted per-format texel decoder producing canonical 32-bit BGRA (0xAARRGGBB).
// Optional raw output pointers are populated when non-null for paletted/NCC
// formats so later palette/NCC table reloads can re-swizzle without guest data.
void DecodeTexelsToBgra(uint32_t format, const uint8_t* rawSrc, uint32_t width,
                        uint32_t height, uint32_t* dstBgra, bool paletteLoaded,
                        const uint32_t* paletteTable,
                        const GuNccTable* activeNcc, uint8_t* dstRaw8,
                        uint8_t* dstRawYiq, uint16_t* dstRawAyiq,
                        uint16_t* dstRawAp88) {
  const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
  if (count == 0) return;

  switch (format) {
    case kTexFmtArgb8888: {
      // 32-bit ARGB_8888 is already canonical 0xAARRGGBB in little-endian.
      std::memcpy(dstBgra, rawSrc, count * sizeof(uint32_t));
      return;
    }
    case kTexFmtRgb888: {
      for (size_t i = 0; i < count; ++i) {
        const uint32_t r = rawSrc[i * 3u + 0u];
        const uint32_t g = rawSrc[i * 3u + 1u];
        const uint32_t b = rawSrc[i * 3u + 2u];
        dstBgra[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
      }
      return;
    }
    case kTexFmtYuyv422:
    case kTexFmtUyvy422: {
      const bool isYuyv = (format == kTexFmtYuyv422);
      const auto* src16 = reinterpret_cast<const uint16_t*>(rawSrc);
      size_t i = 0;
      for (; i + 1 < count; i += 2) {
        const uint16_t w0 = src16[i];
        const uint16_t w1 = src16[i + 1];
        const uint32_t y0 = isYuyv ? (w0 & 0xFFu) : (w0 >> 8);
        const uint32_t u = isYuyv ? (w0 >> 8) : (w0 & 0xFFu);
        const uint32_t y1 = isYuyv ? (w1 & 0xFFu) : (w1 >> 8);
        const uint32_t v = isYuyv ? (w1 >> 8) : (w1 & 0xFFu);
        dstBgra[i] = CalcRgbFromYuv(y0, u, v, 0xFFu);
        dstBgra[i + 1] = CalcRgbFromYuv(y1, u, v, 0xFFu);
      }
      if (i < count) {
        const uint16_t w0 = src16[i];
        const uint32_t y0 = isYuyv ? (w0 & 0xFFu) : (w0 >> 8);
        const uint32_t u = isYuyv ? (w0 >> 8) : (w0 & 0xFFu);
        dstBgra[i] = CalcRgbFromYuv(y0, u, 128u, 0xFFu);
      }
      return;
    }
    case kTexFmtAyuv444: {
      const auto* src32 = reinterpret_cast<const uint32_t*>(rawSrc);
      for (size_t i = 0; i < count; ++i) {
        const uint32_t val = src32[i];
        const uint32_t a = (val >> 24) & 0xFFu;
        const uint32_t y = (val >> 16) & 0xFFu;
        const uint32_t u = (val >> 8) & 0xFFu;
        const uint32_t v = val & 0xFFu;
        dstBgra[i] = CalcRgbFromYuv(y, u, v, a);
      }
      return;
    }
    case kTexFmtFxt1: {
      const uint32_t blocksX = (width + 7u) / 8u;
      const uint32_t blocksY = (height + 3u) / 4u;
      const uint8_t* blk = rawSrc;
      uint32_t decoded[32];
      for (uint32_t by = 0; by < blocksY; ++by) {
        for (uint32_t bx = 0; bx < blocksX; ++bx) {
          DecodeFxt1Block(blk, decoded);
          blk += 16;
          for (uint32_t ly = 0; ly < 4u; ++ly) {
            const uint32_t py = by * 4u + ly;
            if (py >= height) break;
            for (uint32_t lx = 0; lx < 8u; ++lx) {
              const uint32_t px = bx * 8u + lx;
              if (px >= width) break;
              dstBgra[static_cast<size_t>(py) * width + px] =
                  decoded[ly * 8u + lx];
            }
          }
        }
      }
      return;
    }
    case kTexFmtDxt1: {
      const uint32_t blocksX = (width + 3u) / 4u;
      const uint32_t blocksY = (height + 3u) / 4u;
      const uint8_t* blk = rawSrc;
      uint32_t decoded[16];
      for (uint32_t by = 0; by < blocksY; ++by) {
        for (uint32_t bx = 0; bx < blocksX; ++bx) {
          DecodeDxtColorBlock(blk, /*allowTransparent=*/true, decoded);
          blk += 8;
          for (uint32_t ly = 0; ly < 4u; ++ly) {
            const uint32_t py = by * 4u + ly;
            if (py >= height) break;
            for (uint32_t lx = 0; lx < 4u; ++lx) {
              const uint32_t px = bx * 4u + lx;
              if (px >= width) break;
              dstBgra[static_cast<size_t>(py) * width + px] =
                  decoded[ly * 4u + lx];
            }
          }
        }
      }
      return;
    }
    case kTexFmtDxt2:
    case kTexFmtDxt3:
    case kTexFmtDxt4:
    case kTexFmtDxt5: {
      const bool isDxt5 = (format == kTexFmtDxt4 || format == kTexFmtDxt5);
      const uint32_t blocksX = (width + 3u) / 4u;
      const uint32_t blocksY = (height + 3u) / 4u;
      const uint8_t* blk = rawSrc;
      uint8_t alphas[16];
      uint32_t colors[16];
      for (uint32_t by = 0; by < blocksY; ++by) {
        for (uint32_t bx = 0; bx < blocksX; ++bx) {
          if (isDxt5) {
            DecodeDxt5AlphaBlock(blk, alphas);
          } else {
            DecodeDxt3AlphaBlock(blk, alphas);
          }
          DecodeDxtColorBlock(blk + 8, /*allowTransparent=*/false, colors);
          blk += 16;
          for (uint32_t ly = 0; ly < 4u; ++ly) {
            const uint32_t py = by * 4u + ly;
            if (py >= height) break;
            for (uint32_t lx = 0; lx < 4u; ++lx) {
              const uint32_t px = bx * 4u + lx;
              if (px >= width) break;
              const uint32_t idx = ly * 4u + lx;
              dstBgra[static_cast<size_t>(py) * width + px] =
                  (static_cast<uint32_t>(alphas[idx]) << 24) |
                  (colors[idx] & 0x00FFFFFFu);
            }
          }
        }
      }
      return;
    }
    case 0xa: {  // RGB_565
      GetSimdKernels().ConvertRgb565ToBgra32(
          reinterpret_cast<const uint16_t*>(rawSrc), dstBgra, count);
      return;
    }
    case 0xc: {  // ARGB_4444
      GetSimdKernels().ConvertArgb4444ToBgra32(
          reinterpret_cast<const uint16_t*>(rawSrc), dstBgra, count);
      return;
    }
    case 0xb: {  // ARGB_1555
      GetSimdKernels().ConvertArgb1555ToBgra32(
          reinterpret_cast<const uint16_t*>(rawSrc), dstBgra, count,
          /*preserveAlpha=*/true);
      return;
    }
    case 0xd: {  // ALPHA_INTENSITY_88
      const auto* src16 = reinterpret_cast<const uint16_t*>(rawSrc);
      for (size_t i = 0; i < count; ++i) {
        const uint16_t val = src16[i];
        const uint32_t a = (val >> 8) & 0xFFu;
        const uint32_t intensity = val & 0xFFu;
        dstBgra[i] = (a << 24) | (intensity * kRgbByteBroadcast);
      }
      return;
    }
    case 0x8: {  // ARGB_8332
      const auto* src16 = reinterpret_cast<const uint16_t*>(rawSrc);
      for (size_t i = 0; i < count; ++i) {
        const uint16_t val = src16[i];
        const uint32_t a = (val >> 8) & 0xFFu;
        const uint32_t r = kExpand3[(val >> 5) & 0x7u];
        const uint32_t g = kExpand3[(val >> 2) & 0x7u];
        const uint32_t b = (val & 0x3u) * 85u;
        dstBgra[i] = (a << 24) | (r << 16) | (g << 8) | b;
      }
      return;
    }
    case 0x9: {  // AYIQ_8422
      const auto* src16 = reinterpret_cast<const uint16_t*>(rawSrc);
      if (dstRawAyiq) {
        std::memcpy(dstRawAyiq, src16, count * sizeof(uint16_t));
      }
      for (size_t i = 0; i < count; ++i) {
        dstBgra[i] = swizzleAyiq(src16[i], *activeNcc);
      }
      return;
    }
    case 0xe: {  // AP_88
      const auto* src16 = reinterpret_cast<const uint16_t*>(rawSrc);
      if (dstRawAp88) {
        std::memcpy(dstRawAp88, src16, count * sizeof(uint16_t));
      }
      if (paletteLoaded) {
        for (size_t i = 0; i < count; ++i) {
          dstBgra[i] = swizzleAp88(src16[i], paletteTable);
        }
      } else {
        for (size_t i = 0; i < count; ++i) {
          const uint16_t val = src16[i];
          const uint32_t a = (val >> 8) & 0xFFu;
          const uint32_t idx = val & 0xFFu;
          dstBgra[i] = (a << 24) | (idx * kRgbByteBroadcast);
        }
      }
      return;
    }
    case 0x5:
    case 0x6: {  // P_8 or P_8_6666
      if (dstRaw8) {
        std::memcpy(dstRaw8, rawSrc, count);
      }
      if (paletteLoaded) {
        GetSimdKernels().DecodeP8ToBgra32(rawSrc, paletteTable, dstBgra, count);
      } else {
        for (size_t i = 0; i < count; ++i) {
          const uint32_t val = rawSrc[i];
          dstBgra[i] = 0xFF000000u | (val * kRgbByteBroadcast);
        }
      }
      return;
    }
    case 0x2: {  // ALPHA_8
      for (size_t i = 0; i < count; ++i) {
        const uint32_t val = rawSrc[i];
        dstBgra[i] = val * kRgbaByteBroadcast;
      }
      return;
    }
    case 0x3: {  // INTENSITY_8
      for (size_t i = 0; i < count; ++i) {
        const uint32_t val = rawSrc[i];
        dstBgra[i] = 0xFF000000u | (val * kRgbByteBroadcast);
      }
      return;
    }
    case 0x0: {  // RGB_332
      for (size_t i = 0; i < count; ++i) {
        const uint8_t val = rawSrc[i];
        const uint32_t r = kExpand3[(val >> 5) & 0x7u];
        const uint32_t g = kExpand3[(val >> 2) & 0x7u];
        const uint32_t b = (val & 0x3u) * 85u;
        dstBgra[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
      }
      return;
    }
    case 0x1: {  // YIQ_422
      if (dstRawYiq) {
        std::memcpy(dstRawYiq, rawSrc, count);
      }
      for (size_t i = 0; i < count; ++i) {
        dstBgra[i] = swizzleYiq(rawSrc[i], *activeNcc);
      }
      return;
    }
    case 0x4: {  // ALPHA_INTENSITY_44
      for (size_t i = 0; i < count; ++i) {
        const uint8_t val = rawSrc[i];
        const uint32_t a = ((val >> 4) & 0xFu) * 17u;
        const uint32_t intensity = (val & 0xFu) * 17u;
        dstBgra[i] = (a << 24) | (intensity * kRgbByteBroadcast);
      }
      return;
    }
    default: {
      if (format >= 0x8) {
        // Unknown 16-bit format fallback (matches prior default: a=255, r=g=b=0)
        std::fill(dstBgra, dstBgra + count, 0xFF000000u);
      } else {
        for (size_t i = 0; i < count; ++i) {
          const uint32_t val = rawSrc[i];
          dstBgra[i] = 0xFF000000u | (val * kRgbByteBroadcast);
        }
      }
      return;
    }
  }
}

uint32_t LodToDimension(int32_t lod) {
  return (lod >= 0) ? (256 >> lod) : (256 << (-lod));
}

void ComputeLodDimensions(int32_t lod, uint32_t aspect, uint32_t& outW,
                          uint32_t& outH) {
  const uint32_t maxDim = LodToDimension(lod);
  outW = maxDim;
  outH = maxDim;
  switch (aspect) {
    case 0:
      outH = std::max(1u, maxDim / 8);
      break;  // 8x1
    case 1:
      outH = std::max(1u, maxDim / 4);
      break;  // 4x1
    case 2:
      outH = std::max(1u, maxDim / 2);
      break;  // 2x1
    case 3:
      break;  // 1x1
    case 4:
      outW = std::max(1u, maxDim / 2);
      break;  // 1x2
    case 5:
      outW = std::max(1u, maxDim / 4);
      break;  // 1x4
    case 6:
      outW = std::max(1u, maxDim / 8);
      break;  // 1x8
  }
}
}  // namespace

uint64_t TextureManager::GetActiveTableHash_Locked(const TmuState& state,
                                                   const VirtualTexture& tex) {
  if (tex.isPaletted) {
    return state.paletteTableLoaded ? state.paletteHash : 0;
  }
  if (tex.isNcc) {
    return state.nccTablesLoaded[state.activeNccTable]
               ? state.nccHashes[state.activeNccTable]
               : 0;
  }
  return 0;
}

void TextureManager::MaterializeRawMipLevels_Locked(VirtualTexture& tex) {
  if (!tex.sharedRawPayload) return;
  const RawMipPayload& payload = *tex.sharedRawPayload;
  if (payload.smallLod < payload.largeLod) {
    tex.sharedRawPayload.reset();
    return;
  }

  const uint32_t numLevels =
      static_cast<uint32_t>(payload.smallLod - payload.largeLod + 1);
  const bool isHwBcn = IsHardwareBcnFormat(tex.format);
  if (isHwBcn) {
    if (tex.rawCompressedMipLevels.empty()) {
      tex.rawCompressedMipLevels.resize(numLevels);
    }
  } else if (tex.format == 0x5 || tex.format == 0x6) {
    if (tex.raw8BitMipLevels.empty()) tex.raw8BitMipLevels.resize(numLevels);
  } else if (tex.format == 0x1) {
    if (tex.rawYiqMipLevels.empty()) tex.rawYiqMipLevels.resize(numLevels);
  } else if (tex.format == 0x9) {
    if (tex.rawAyiqMipLevels.empty()) tex.rawAyiqMipLevels.resize(numLevels);
  } else if (tex.format == 0xe) {
    if (tex.rawAp88MipLevels.empty()) tex.rawAp88MipLevels.resize(numLevels);
  } else {
    if (tex.rawUncompressedMipLevels.empty()) {
      tex.rawUncompressedMipLevels.resize(numLevels);
    }
  }

  const uint8_t* rawData = payload.bytes.data();
  const size_t totalBytes = payload.bytes.size();
  size_t byteOffset = 0;
  for (int32_t L = payload.largeLod; L <= payload.smallLod; ++L) {
    uint32_t w = 1u, h = 1u;
    ComputeLodDimensions(L, payload.aspectRatio, w, h);
    const uint32_t levelBytes = CalculateLevelByteSize(w, h, payload.format);
    const size_t avail =
        (byteOffset < totalBytes)
            ? std::min<size_t>(levelBytes, totalBytes - byteOffset)
            : 0u;
    const uint32_t destIdx = static_cast<uint32_t>(L - payload.largeLod);
    const size_t texelCount = static_cast<size_t>(w) * h;

    if (isHwBcn && destIdx < tex.rawCompressedMipLevels.size() &&
        tex.rawCompressedMipLevels[destIdx].empty()) {
      tex.rawCompressedMipLevels[destIdx].assign(
          rawData + byteOffset, rawData + byteOffset + avail);
    } else if ((tex.format == 0x5 || tex.format == 0x6) &&
               destIdx < tex.raw8BitMipLevels.size() &&
               tex.raw8BitMipLevels[destIdx].empty()) {
      tex.raw8BitMipLevels[destIdx].resize(texelCount);
      if (avail > 0) {
        std::memcpy(tex.raw8BitMipLevels[destIdx].data(), rawData + byteOffset,
                    std::min<size_t>(avail, texelCount));
      }
    } else if (tex.format == 0x1 && destIdx < tex.rawYiqMipLevels.size() &&
               tex.rawYiqMipLevels[destIdx].empty()) {
      tex.rawYiqMipLevels[destIdx].resize(texelCount);
      if (avail > 0) {
        std::memcpy(tex.rawYiqMipLevels[destIdx].data(), rawData + byteOffset,
                    std::min<size_t>(avail, texelCount));
      }
    } else if (tex.format == 0x9 && destIdx < tex.rawAyiqMipLevels.size() &&
               tex.rawAyiqMipLevels[destIdx].empty()) {
      tex.rawAyiqMipLevels[destIdx].resize(texelCount);
      if (avail > 0) {
        std::memcpy(tex.rawAyiqMipLevels[destIdx].data(), rawData + byteOffset,
                    std::min<size_t>(avail, texelCount * sizeof(uint16_t)));
      }
    } else if (tex.format == 0xe && destIdx < tex.rawAp88MipLevels.size() &&
               tex.rawAp88MipLevels[destIdx].empty()) {
      tex.rawAp88MipLevels[destIdx].resize(texelCount);
      if (avail > 0) {
        std::memcpy(tex.rawAp88MipLevels[destIdx].data(), rawData + byteOffset,
                    std::min<size_t>(avail, texelCount * sizeof(uint16_t)));
      }
    } else if (!isHwBcn && tex.format != 0x5 && tex.format != 0x6 &&
               tex.format != 0x1 && tex.format != 0x9 && tex.format != 0xe &&
               destIdx < tex.rawUncompressedMipLevels.size() &&
               tex.rawUncompressedMipLevels[destIdx].empty()) {
      tex.rawUncompressedMipLevels[destIdx].assign(
          rawData + byteOffset, rawData + byteOffset + avail);
    }
    byteOffset += levelBytes;
  }

  tex.sharedRawPayload.reset();
}

std::shared_ptr<const RawMipPayload>
TextureManager::AcquireOrCacheRawPayload_Locked(
    uint64_t rawHash, uint32_t format, uint32_t aspect, int32_t largeLod,
    int32_t smallLod, const uint8_t* rawData, size_t rawBytes) {
  const RawMipCacheKey key{rawHash, format, aspect, largeLod, smallLod};
  auto it = m_rawMipCache.find(key);
  if (it != m_rawMipCache.end() && it->second.payload &&
      it->second.payload->bytes.size() == rawBytes) {
    m_rawMipLru.splice(m_rawMipLru.begin(), m_rawMipLru, it->second.lruIt);
    return it->second.payload;
  }

  auto payload = std::make_shared<RawMipPayload>();
  if (rawData != nullptr && rawBytes > 0u) {
    payload->bytes.assign(rawData, rawData + rawBytes);
  }
  payload->format = format;
  payload->aspectRatio = aspect;
  payload->largeLod = largeLod;
  payload->smallLod = smallLod;

  if (rawBytes <= kMaxRawMipCacheBytes) {
    if (it != m_rawMipCache.end()) {
      m_rawMipCacheBytes -=
          it->second.payload ? it->second.payload->bytes.size() : 0u;
      m_rawMipLru.erase(it->second.lruIt);
      m_rawMipCache.erase(it);
    }
    while (m_rawMipCache.size() >= kMaxRawMipCacheEntries ||
           m_rawMipCacheBytes + rawBytes > kMaxRawMipCacheBytes) {
      if (m_rawMipLru.empty()) break;
      const RawMipCacheKey victimKey = m_rawMipLru.back();
      m_rawMipLru.pop_back();
      auto vit = m_rawMipCache.find(victimKey);
      if (vit != m_rawMipCache.end()) {
        m_rawMipCacheBytes -=
            vit->second.payload ? vit->second.payload->bytes.size() : 0u;
        m_rawMipCache.erase(vit);
      }
    }
    m_rawMipLru.push_front(key);
    RawMipCacheNode node;
    node.key = key;
    node.payload = payload;
    node.lruIt = m_rawMipLru.begin();
    m_rawMipCache.emplace(key, std::move(node));
    m_rawMipCacheBytes += rawBytes;
  }

  return payload;
}

void TextureManager::ClearRawMipCache_Locked() {
  m_rawMipCache.clear();
  m_rawMipLru.clear();
  m_rawMipCacheBytes = 0;
}

void TextureManager::CollectOverlappingTextures_Locked(
    const std::map<uint32_t, std::shared_ptr<VirtualTexture>>& textures,
    uint32_t startAddress, uint32_t newBytes, uint32_t skipAddress,
    OverlapScanResult& outResult) {
  auto entryByteSize = [this](const VirtualTexture& e) -> uint64_t {
    return (e.allocatedByteSize > 0)
               ? static_cast<uint64_t>(e.allocatedByteSize)
               : static_cast<uint64_t>(CalculateMemoryRequired(
                     e.largeLod, e.smallLod, e.aspectRatio, e.format));
  };

  const uint64_t newRangeStart = static_cast<uint64_t>(startAddress);
  const uint64_t newRangeEnd = newRangeStart + static_cast<uint64_t>(newBytes);

  auto it = textures.lower_bound(startAddress);
  if (it != textures.begin()) {
    auto prev = std::prev(it);
    if (prev->first < kMultibaseCompositeBase && prev->first != skipAddress) {
      const uint64_t pSize = entryByteSize(*prev->second);
      if (static_cast<uint64_t>(prev->first) + pSize > newRangeStart) {
        it = prev;
      }
    }
  }

  for (; it != textures.end() && it->first < kMultibaseCompositeBase; ++it) {
    const uint64_t eStart = static_cast<uint64_t>(it->first);
    if (eStart >= newRangeEnd && it->first != startAddress) {
      break;
    }
    if (it->first == skipAddress) {
      continue;
    }
    const uint64_t eSize = entryByteSize(*it->second);
    const uint64_t eEnd = eStart + eSize;
    if (it->first == startAddress ||
        (eStart < newRangeEnd && newRangeStart < eEnd)) {
      outResult.Push(it->first, eSize);
    }
  }
}

void TextureManager::ReswizzleTexture_Locked(const TmuState& state,
                                             VirtualTexture& tex) {
  MaterializeRawMipLevels_Locked(tex);
  if (tex.isPaletted) {
    if (tex.format == 0x5 || tex.format == 0x6) {  // P_8 or P_8_6666
      const size_t nLevels = tex.raw8BitMipLevels.size();
      tex.swizzledMipLevels.resize(nLevels);
      for (size_t lvl = 0; lvl < nLevels; ++lvl) {
        const auto& raw8 = tex.raw8BitMipLevels[lvl];
        auto& dst = tex.swizzledMipLevels[lvl];
        dst.resize(raw8.size());
        if (state.paletteTableLoaded) {
          GetSimdKernels().DecodeP8ToBgra32(raw8.data(), state.paletteTable,
                                            dst.data(), raw8.size());
        } else {
          for (size_t pIdx = 0; pIdx < raw8.size(); ++pIdx) {
            uint8_t val = raw8[pIdx];
            dst[pIdx] = (255u << 24) | (static_cast<uint32_t>(val) << 16) |
                        (static_cast<uint32_t>(val) << 8) | val;
          }
        }
      }
    } else if (tex.format == 0xe) {  // AP_88
      const size_t nLevels = tex.rawAp88MipLevels.size();
      tex.swizzledMipLevels.resize(nLevels);
      for (size_t lvl = 0; lvl < nLevels; ++lvl) {
        const auto& raw16 = tex.rawAp88MipLevels[lvl];
        auto& dst = tex.swizzledMipLevels[lvl];
        dst.resize(raw16.size());
        if (state.paletteTableLoaded) {
          for (size_t pIdx = 0; pIdx < raw16.size(); ++pIdx) {
            dst[pIdx] = swizzleAp88(raw16[pIdx], state.paletteTable);
          }
        } else {
          for (size_t pIdx = 0; pIdx < raw16.size(); ++pIdx) {
            uint8_t a = static_cast<uint8_t>((raw16[pIdx] >> 8) & 0xFF);
            uint8_t idx = static_cast<uint8_t>(raw16[pIdx] & 0xFF);
            dst[pIdx] = (static_cast<uint32_t>(a) << 24) |
                        (static_cast<uint32_t>(idx) << 16) |
                        (static_cast<uint32_t>(idx) << 8) | idx;
          }
        }
      }
    }
    tex.swizzledWithTable = state.paletteTableLoaded;
    tex.swizzledTableHash = GetActiveTableHash_Locked(state, tex);
  } else if (tex.isNcc) {
    const GuNccTable activeNcc = GetActiveNccTableOrDefault(
        state.nccTables, state.nccTablesLoaded, state.activeNccTable);
    if (tex.format == 0x1) {  // YIQ_422
      const size_t nLevels = tex.rawYiqMipLevels.size();
      tex.swizzledMipLevels.resize(nLevels);
      for (size_t lvl = 0; lvl < nLevels; ++lvl) {
        const auto& raw8 = tex.rawYiqMipLevels[lvl];
        auto& dst = tex.swizzledMipLevels[lvl];
        dst.resize(raw8.size());
        for (size_t pIdx = 0; pIdx < raw8.size(); ++pIdx) {
          dst[pIdx] = swizzleYiq(raw8[pIdx], activeNcc);
        }
      }
    } else if (tex.format == 0x9) {  // AYIQ_8422
      const size_t nLevels = tex.rawAyiqMipLevels.size();
      tex.swizzledMipLevels.resize(nLevels);
      for (size_t lvl = 0; lvl < nLevels; ++lvl) {
        const auto& raw16 = tex.rawAyiqMipLevels[lvl];
        auto& dst = tex.swizzledMipLevels[lvl];
        dst.resize(raw16.size());
        for (size_t pIdx = 0; pIdx < raw16.size(); ++pIdx) {
          dst[pIdx] = swizzleAyiq(raw16[pIdx], activeNcc);
        }
      }
    }
    tex.swizzledWithTable = state.nccTablesLoaded[state.activeNccTable];
    tex.swizzledTableHash = GetActiveTableHash_Locked(state, tex);
  }
}

void TextureManager::EnsureCompressedSwizzled_Locked(VirtualTexture& tex) {
  MaterializeRawMipLevels_Locked(tex);
  if (!tex.swizzledMipLevels.empty() || tex.rawCompressedMipLevels.empty()) {
    return;
  }
  const size_t nLevels = tex.rawCompressedMipLevels.size();
  tex.swizzledMipLevels.resize(nLevels);
  for (size_t i = 0; i < nLevels; ++i) {
    uint32_t lw = std::max(1u, tex.baseWidth >> i);
    uint32_t lh = std::max(1u, tex.baseHeight >> i);
    const size_t texelCount = static_cast<size_t>(lw) * lh;
    tex.swizzledMipLevels[i].resize(texelCount, 0u);
    const auto& rawLvl = tex.rawCompressedMipLevels[i];
    if (rawLvl.size() >= CalculateLevelByteSize(lw, lh, tex.format)) {
      DecodeTexelsToBgra(tex.format, rawLvl.data(), lw, lh,
                         tex.swizzledMipLevels[i].data(), false, nullptr,
                         nullptr, nullptr, nullptr, nullptr, nullptr);
    }
  }
}

void TextureManager::EnsureUncompressedSwizzled_Locked(VirtualTexture& tex) {
  MaterializeRawMipLevels_Locked(tex);
  if (!tex.swizzledMipLevels.empty() || tex.rawUncompressedMipLevels.empty()) {
    return;
  }
  const size_t nLevels = tex.rawUncompressedMipLevels.size();
  tex.swizzledMipLevels.resize(nLevels);
  for (size_t i = 0; i < nLevels; ++i) {
    uint32_t lw = std::max(1u, tex.baseWidth >> i);
    uint32_t lh = std::max(1u, tex.baseHeight >> i);
    const size_t texelCount = static_cast<size_t>(lw) * lh;
    tex.swizzledMipLevels[i].resize(texelCount, 0u);
    const auto& rawLvl = tex.rawUncompressedMipLevels[i];
    if (rawLvl.size() >= CalculateLevelByteSize(lw, lh, tex.format)) {
      DecodeTexelsToBgra(tex.format, rawLvl.data(), lw, lh,
                         tex.swizzledMipLevels[i].data(), false, nullptr,
                         nullptr, nullptr, nullptr, nullptr, nullptr);
    }
  }
  tex.swizzledWithTable = true;
}

void TextureManager::EnsureTextureReady_Locked(
    uint32_t tmu, std::shared_ptr<VirtualTexture>& texPtr,
    bool uploadToBackend) {
  if (!texPtr || tmu >= 2) return;

  const bool usesTable = (texPtr->isPaletted || texPtr->isNcc);
  const TmuState* tableStatePtr = usesTable ? &TableState_Locked(tmu) : nullptr;
  const uint64_t activeHash =
      usesTable ? GetActiveTableHash_Locked(*tableStatePtr, *texPtr) : 0ULL;
  const bool activeTableLoaded =
      !usesTable ||
      (texPtr->isPaletted
           ? tableStatePtr->paletteTableLoaded
           : tableStatePtr->nccTablesLoaded[tableStatePtr->activeNccTable]);

  if (uploadToBackend) {
    // Fast path 1: already uploaded/bound on this TMU with active table.
    const bool tmuUpToDate =
        texPtr->uploadedToBackendPerTmu[tmu] &&
        (!usesTable ||
         (texPtr->uploadedTableHashPerTmu[tmu] == activeHash &&
          (!texPtr->isPaletted || tableStatePtr->paletteTableLoaded)));
    if (tmuUpToDate) {
      return;
    }

    // Lazily populate rawDataHash for partially or incrementally downloaded
    // paletted/NCC textures (e.g. grTexDownloadMipMapLevelPartial / merged
    // grTexDownloadMipMapLevel) so Fast Path 2 (backend content-addressed GPU
    // cache) can bypass per-frame CPU reswizzle + full upload on palette swaps.
    if (usesTable && texPtr->rawDataHash == 0) {
      const uint64_t lazyHash = ComputeRawTableDataHash(*texPtr);
      if (lazyHash != 0) {
        if (texPtr.use_count() > 1) {
          texPtr = std::make_shared<VirtualTexture>(*texPtr);
        }
        texPtr->rawDataHash = lazyHash;
      }
    }

    // Fast path 2: backend content-addressed GPU cache already holds this
    // texture under activeHash — bind without CPU reswizzle or BGRA decode.
    if (texPtr->rawDataHash != 0 &&
        (!texPtr->isPaletted || tableStatePtr->paletteTableLoaded)) {
      if (auto* b = BackendManager::GetInstance().GetBackend()) {
        VirtualTexture probe;
        probe.startAddress = texPtr->startAddress;
        probe.format = texPtr->format;
        probe.aspectRatio = texPtr->aspectRatio;
        probe.baseWidth = texPtr->baseWidth;
        probe.baseHeight = texPtr->baseHeight;
        probe.smallLod = texPtr->smallLod;
        probe.largeLod = texPtr->largeLod;
        probe.isPaletted = texPtr->isPaletted;
        probe.isNcc = texPtr->isNcc;
        probe.rawDataHash = texPtr->rawDataHash;
        probe.swizzledWithTable = activeTableLoaded;
        probe.swizzledTableHash = activeHash;
        if (b->TryBindCachedTexture(tmu, texPtr->startAddress, probe)) {
          texPtr->uploadedToBackend = true;
          texPtr->uploadedTableHash = activeHash;
          texPtr->uploadedToBackendPerTmu[tmu] = true;
          texPtr->uploadedTableHashPerTmu[tmu] = activeHash;
          m_skippedCpuDecodeCount.fetch_add(1, std::memory_order_relaxed);
          return;
        }
      }
    }
  }

  // Slow path: ensure CPU swizzledMipLevels exist for CPU readers/upload.
  if (usesTable) {
    const bool needsSwizzle =
        (texPtr->isPaletted &&
         (texPtr->swizzledMipLevels.empty() ||
          (tableStatePtr->paletteTableLoaded &&
           (!texPtr->swizzledWithTable ||
            texPtr->swizzledTableHash != activeHash)))) ||
        (texPtr->isNcc &&
         (texPtr->swizzledMipLevels.empty() ||
          texPtr->swizzledTableHash != activeHash));

    if (needsSwizzle) {
      // Copy-on-write: never mutate a VirtualTexture snapshot still held by
      // SoftwareBackend's deferred tile bins.
      if (texPtr.use_count() > 1) {
        texPtr = std::make_shared<VirtualTexture>(*texPtr);
      }
      ReswizzleTexture_Locked(*tableStatePtr, *texPtr);
    }
  } else if (texPtr->swizzledMipLevels.empty() &&
             (texPtr->sharedRawPayload != nullptr ||
              !texPtr->rawUncompressedMipLevels.empty())) {
    if (texPtr.use_count() > 1) {
      texPtr = std::make_shared<VirtualTexture>(*texPtr);
    }
    EnsureUncompressedSwizzled_Locked(*texPtr);
  }

  if (uploadToBackend) {
    if (texPtr->sharedRawPayload != nullptr) {
      if (texPtr.use_count() > 1) {
        texPtr = std::make_shared<VirtualTexture>(*texPtr);
      }
      MaterializeRawMipLevels_Locked(*texPtr);
    }
    const bool hasCpuData = !texPtr->swizzledMipLevels.empty() ||
                            !texPtr->rawCompressedMipLevels.empty();
    const bool tableChanged =
        usesTable &&
        (texPtr->uploadedTableHashPerTmu[tmu] != texPtr->swizzledTableHash);
    if (hasCpuData && (!texPtr->uploadedToBackendPerTmu[tmu] || tableChanged)) {
      if (auto* b = BackendManager::GetInstance().GetBackend()) {
        TelemetryManager::GetInstance().RecordTexUpload(
            CalcSwizzledUploadBytes(*texPtr));
        b->UploadTexture(tmu, texPtr->startAddress, *texPtr);
        texPtr->uploadedToBackend = true;
        texPtr->uploadedTableHash = texPtr->swizzledTableHash;
        texPtr->uploadedToBackendPerTmu[tmu] = true;
        texPtr->uploadedTableHashPerTmu[tmu] = texPtr->swizzledTableHash;
      }
    }
  }
}

uint32_t TextureManager::CalculateMemoryRequired(int32_t lodMin,
                                                 int32_t lodMax,
                                                 uint32_t aspect,
                                                 uint32_t format, bool packed,
                                                 uint32_t evenOddMask) {
  int32_t start = std::min(lodMin, lodMax);
  int32_t end = std::max(lodMin, lodMax);
  const uint32_t mask = (evenOddMask & 0x3u);

  uint32_t totalBytes = 0;

  for (int32_t i = start; i <= end; ++i) {
    // Authentic 3dfx GR_MIPMAPLEVELMASK_EVEN (FXBIT(0)=0x1) selects even LODs
    // (256, 64, 16, 4, 1); GR_MIPMAPLEVELMASK_ODD (FXBIT(1)=0x2) selects odd
    // LODs (128, 32, 8, 2).
    const uint32_t levelBit = ((i & 1) == 0) ? 0x1u : 0x2u;
    if ((mask & levelBit) == 0u) continue;

    uint32_t w = 1, h = 1;
    ComputeLodDimensions(i, aspect, w, h);

    const uint32_t levelBytes = CalculateLevelByteSize(w, h, format);
    if (packed) {
      totalBytes += levelBytes;
    } else {
      // Align MIP level footprint to 8-byte silicon TMU memory bounds
      totalBytes += (levelBytes + 7u) & ~7u;
    }
  }

  GLIDE_LOG(DEBUG, "TextureManager",
            "Calculated MIP-map footprint: " << totalBytes << " bytes for LODs "
                                             << start << ".." << end
                                             << ", Format=" << format);
  return totalBytes;
}

bool TextureManager::DownloadMipMap(uint32_t tmu, uint32_t startAddress,
                                    int32_t lodMin, int32_t lodMax,
                                    uint32_t aspect, uint32_t format,
                                    const void* data, bool replaceExisting,
                                    int32_t baseLargeLod) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || !data) return false;

  // VULN-05: Strict validation of LOD limits and aspect ratios to prevent out-of-bounds memory access
  if (lodMin > lodMax) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMap: lodMin (" << lodMin << ") is greater than lodMax (" << lodMax << ")!");
    return false;
  }
  if (aspect > 6) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMap: aspect ratio (" << aspect << ") is out of range (0..6)!");
    return false;
  }

  // Card-specific bounds check (Voodoo3+: 2048 -> LOD -3, Voodoo1/2: 256 -> LOD 0)
  auto model = EmulationRegistry::GetInstance().GetConfig().model;
  int32_t minValidLod = (model >= CardModel::Voodoo3) ? -3 : 0;
  if (lodMin < minValidLod || lodMin > 8 || lodMax < minValidLod || lodMax > 8) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMap: LOD index out of emulated card bounds!");
    return false;
  }

  const int32_t start = std::min(lodMin, lodMax);
  const int32_t end = std::max(lodMin, lodMax);
  const int32_t effectiveDeclaredLarge =
      (baseLargeLod != kNoBaseLargeLod) ? baseLargeLod : start;

  uint32_t rawBytes = CalculateMemoryRequired(
      lodMin, lodMax, aspect, format,
      true);  // Use packed unaligned size for raw input data hashing!

  // 1. Fast 64-bit word hash of metadata + raw input mipmap bytes
  uint64_t metaSeed = Hash::kFnv1aOffsetBasis64;
  metaSeed ^= (static_cast<uint64_t>(static_cast<uint32_t>(lodMin)) << 32) |
              static_cast<uint64_t>(static_cast<uint32_t>(lodMax));
  metaSeed *= Hash::kGoldenRatio64;
  metaSeed ^= (static_cast<uint64_t>(aspect) << 32) |
              static_cast<uint64_t>(format);
  metaSeed = (metaSeed ^ (metaSeed >> 27)) * Hash::kSplitMix64Mul1;

  const uint8_t* byteData = reinterpret_cast<const uint8_t*>(data);
  const uint64_t incomingHash = FastHashBytes64(metaSeed, byteData, rawBytes);

  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  const auto& tableState = TableState_Locked(tmu);

  // 2. Intercept and bypass if an identical complete texture is already loaded
  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it != m_tmus[storeTmu].textures.end()) {
    auto& cachedTex = it->second;
    if (cachedTex->rawDataHash == incomingHash && cachedTex->format == format &&
        cachedTex->aspectRatio == aspect && cachedTex->largeLod == start &&
        cachedTex->smallLod == end &&
        (replaceExisting ||
         cachedTex->declaredLargeLod == effectiveDeclaredLarge)) {
      EnsureTextureReady_Locked(tmu, it->second, true);
      GLIDE_LOG(DEBUG, "TextureManager",
                "DownloadMipMap Address=0x"
                    << std::hex << startAddress << std::dec
                    << " raw data unmodified (hash match: 0x" << std::hex
                    << incomingHash << std::dec
                    << "). Bypassing swizzle and download!");
      return true;
    }
  }

  // Determine whether this call merges a single level into an existing mipmap
  // chain (grTexDownloadMipMapLevel) or replaces the texture at startAddress
  // (grTexDownloadMipMap, or a new texture reusing the address).
  std::shared_ptr<VirtualTexture> existingToMerge;
  int32_t newLarge = start;
  int32_t newSmall = end;

  if (!replaceExisting && it != m_tmus[storeTmu].textures.end()) {
    const auto& existing = it->second;
    const bool sameBaseChain =
        (existing->format == format && existing->aspectRatio == aspect &&
         (existing->declaredLargeLod == effectiveDeclaredLarge ||
          existing->largeLod == effectiveDeclaredLarge) &&
         start >= effectiveDeclaredLarge);
    if (sameBaseChain) {
      existingToMerge = existing;
      newLarge = std::min(existing->largeLod, start);
      newSmall = std::max(existing->smallLod, end);
    }
  }

  const uint32_t newBytes =
      CalculateMemoryRequired(newLarge, newSmall, aspect, format);

  // Identify all resident textures in this TMU whose byte range overlaps the
  // incoming texture footprint [startAddress, startAddress + newBytes).
  OverlapScanResult overlapResult;
  CollectOverlappingTextures_Locked(m_tmus[storeTmu].textures, startAddress,
                                    newBytes, kUnboundTexAddress,
                                    overlapResult);

  // Enforce user-configured TmuMemoryMb silicon ceiling atomically before
  // evicting any existing textures.
  const uint64_t budgetLimit =
      m_umaEnabled.load(std::memory_order_relaxed)
          ? (static_cast<uint64_t>(m_tmuMemoryLimits[0]) +
             static_cast<uint64_t>(m_tmuMemoryLimits[1]))
          : static_cast<uint64_t>(m_tmuMemoryLimits[tmu]);
  const uint64_t currentUsed = m_tmus[storeTmu].allocatedBytes;
  const uint64_t usedAfterEvict = (currentUsed >= overlapResult.evictedBytes)
                                      ? (currentUsed - overlapResult.evictedBytes)
                                      : 0ULL;
  if (usedAfterEvict + newBytes > budgetLimit) {
    GLIDE_LOG(CRITICAL, "TextureManager",
              "TMU" << tmu << " silicon budget exceeded!");
    return false;
  }

  uint32_t numLevels = static_cast<uint32_t>(newSmall - newLarge + 1);
  auto* activeBackend = BackendManager::GetInstance().GetBackend();
  const bool isHwBcn = IsHardwareBcnFormat(format);
  const bool useNativeBcn =
      isHwBcn && activeBackend != nullptr &&
      activeBackend->SupportsCompressedBcnTextures();

  // Zero-CPU-decode fast path: when the backend already caches an uploaded GPU
  // image matching (incomingHash, activeTableHash, dims, mips, format), bind it
  // immediately and keep only the compact raw source bytes for lazy CPU use.
  const bool isPalettedFmt =
      (format == 0x5 || format == 0x6 || format == 0xe);
  const bool isNccFmt = (format == 0x1 || format == 0x9);
  const bool tableReady =
      isPalettedFmt
          ? tableState.paletteTableLoaded
          : (isNccFmt ? tableState.nccTablesLoaded[tableState.activeNccTable]
                      : true);
  if (activeBackend != nullptr && !existingToMerge && incomingHash != 0 &&
      tableReady) {
    uint32_t baseW = 1, baseH = 1;
    ComputeLodDimensions(newLarge, aspect, baseW, baseH);

    VirtualTexture probe;
    probe.startAddress = startAddress;
    probe.format = format;
    probe.aspectRatio = aspect;
    probe.baseWidth = baseW;
    probe.baseHeight = baseH;
    probe.largeLod = newLarge;
    probe.smallLod = newSmall;
    probe.isPaletted = isPalettedFmt;
    probe.isNcc = isNccFmt;
    probe.rawDataHash = incomingHash;
    probe.swizzledWithTable = true;
    const uint64_t activeTableHash =
        GetActiveTableHash_Locked(tableState, probe);
    probe.swizzledTableHash = activeTableHash;

    if (activeBackend->TryBindCachedTexture(tmu, startAddress, probe)) {
      auto tex = std::make_shared<VirtualTexture>();
      tex->startAddress = startAddress;
      tex->format = format;
      tex->aspectRatio = aspect;
      tex->baseWidth = baseW;
      tex->baseHeight = baseH;
      tex->largeLod = newLarge;
      tex->smallLod = newSmall;
      tex->declaredLargeLod = effectiveDeclaredLarge;
      tex->allocatedByteSize = newBytes;
      tex->isPaletted = isPalettedFmt;
      tex->isNcc = isNccFmt;
      tex->sharedRawPayload = AcquireOrCacheRawPayload_Locked(
          incomingHash, format, aspect, newLarge, newSmall, byteData, rawBytes);

      tex->rawDataHash = incomingHash;
      tex->swizzledWithTable = false;
      tex->swizzledTableHash = 0ULL;
      tex->uploadedToBackend = true;
      tex->uploadedTableHash = activeTableHash;
      tex->uploadedToBackendPerTmu[0] = (tmu == 0);
      tex->uploadedToBackendPerTmu[1] = (tmu == 1);
      tex->uploadedTableHashPerTmu[tmu] = activeTableHash;

      overlapResult.EraseFrom(m_tmus[storeTmu].textures);
      m_tmus[storeTmu].allocatedBytes =
          static_cast<uint32_t>(usedAfterEvict + newBytes);
      m_tmus[storeTmu].textures[startAddress] = std::move(tex);
      m_skippedCpuDecodeCount.fetch_add(1, std::memory_order_relaxed);

      GLIDE_LOG(DEBUG, "TextureManager",
                "DownloadMipMap Address=0x"
                    << std::hex << startAddress << std::dec
                    << " hit backend cache (hash=0x" << std::hex << incomingHash
                    << std::dec << "). Skipped CPU decode and GPU upload!");
      return true;
    }
  }

  // Always construct a fresh VirtualTexture instance so active copy-on-write
  // snapshots held by SoftwareBackend's deferred tile bins remain immutable.
  auto tex = std::make_shared<VirtualTexture>();
  tex->startAddress = startAddress;
  tex->format = format;
  tex->aspectRatio = aspect;
  tex->declaredLargeLod = effectiveDeclaredLarge;
  tex->allocatedByteSize = newBytes;

  std::vector<std::vector<uint32_t>> newSwizzled;
  if (!useNativeBcn) newSwizzled.resize(numLevels);
  std::vector<std::vector<uint8_t>> newRawCompressed;
  if (isHwBcn) newRawCompressed.resize(numLevels);
  std::vector<std::vector<uint8_t>> newRaw8Bit;
  std::vector<std::vector<uint8_t>> newRawYiq;
  std::vector<std::vector<uint16_t>> newRawAyiq;
  std::vector<std::vector<uint16_t>> newRawAp88;
  std::vector<std::vector<uint8_t>> newRawUncompressed;

  const uint32_t uncompressedBpp = GetUncompressedBytesPerTexel(format);
  const bool keepRawUncompressed =
      (!isHwBcn && uncompressedBpp > 0u && !isPalettedFmt && !isNccFmt);

  if (format == 0x5 || format == 0x6) newRaw8Bit.resize(numLevels);
  if (format == 0x1) newRawYiq.resize(numLevels);
  if (format == 0x9) newRawAyiq.resize(numLevels);
  if (format == 0xe) newRawAp88.resize(numLevels);
  if (keepRawUncompressed) newRawUncompressed.resize(numLevels);

  if (existingToMerge) {
    tex->isPaletted = existingToMerge->isPaletted;
    tex->isNcc = existingToMerge->isNcc;
    if (existingToMerge->sharedRawPayload != nullptr) {
      if (existingToMerge.use_count() > 1) {
        existingToMerge = std::make_shared<VirtualTexture>(*existingToMerge);
      }
      MaterializeRawMipLevels_Locked(*existingToMerge);
    }
    if (!useNativeBcn && existingToMerge->swizzledMipLevels.empty()) {
      if (!existingToMerge->rawCompressedMipLevels.empty()) {
        if (existingToMerge.use_count() > 1) {
          existingToMerge = std::make_shared<VirtualTexture>(*existingToMerge);
        }
        EnsureCompressedSwizzled_Locked(*existingToMerge);
      } else {
        EnsureTextureReady_Locked(tmu, existingToMerge, false);
      }
    }
    for (int32_t L = existingToMerge->largeLod; L <= existingToMerge->smallLod;
         ++L) {
      uint32_t oldIdx = static_cast<uint32_t>(L - existingToMerge->largeLod);
      uint32_t newIdx = static_cast<uint32_t>(L - newLarge);
      if (!useNativeBcn && oldIdx < existingToMerge->swizzledMipLevels.size()) {
        newSwizzled[newIdx] = existingToMerge->swizzledMipLevels[oldIdx];
      }
      if (isHwBcn && oldIdx < existingToMerge->rawCompressedMipLevels.size()) {
        newRawCompressed[newIdx] =
            existingToMerge->rawCompressedMipLevels[oldIdx];
      }
      if (existingToMerge->format == 0x5 || existingToMerge->format == 0x6) {
        if (oldIdx < existingToMerge->raw8BitMipLevels.size()) {
          newRaw8Bit[newIdx] = existingToMerge->raw8BitMipLevels[oldIdx];
        }
      } else if (existingToMerge->format == 0x1) {
        if (oldIdx < existingToMerge->rawYiqMipLevels.size()) {
          newRawYiq[newIdx] = existingToMerge->rawYiqMipLevels[oldIdx];
        }
      } else if (existingToMerge->format == 0x9) {
        if (oldIdx < existingToMerge->rawAyiqMipLevels.size()) {
          newRawAyiq[newIdx] = existingToMerge->rawAyiqMipLevels[oldIdx];
        }
      } else if (existingToMerge->format == 0xe) {
        if (oldIdx < existingToMerge->rawAp88MipLevels.size()) {
          newRawAp88[newIdx] = existingToMerge->rawAp88MipLevels[oldIdx];
        }
      } else if (keepRawUncompressed &&
                 oldIdx < existingToMerge->rawUncompressedMipLevels.size()) {
        newRawUncompressed[newIdx] =
            existingToMerge->rawUncompressedMipLevels[oldIdx];
      }
    }
  }

  const auto* rawData = reinterpret_cast<const uint8_t*>(data);
  size_t byteOffset = 0;

  const bool needsNcc = (format == 0x1 || format == 0x9);
  GuNccTable activeNcc{};
  if (needsNcc) {
    activeNcc = GetActiveNccTableOrDefault(tableState.nccTables,
                                           tableState.nccTablesLoaded,
                                           tableState.activeNccTable);
  }
  const bool paletteLoaded = tableState.paletteTableLoaded;
  const uint32_t* paletteTable = tableState.paletteTable;

  for (int32_t i = start; i <= end; ++i) {
    uint32_t maxDim = LodToDimension(i);
    uint32_t w = maxDim;
    uint32_t h = maxDim;

    switch (aspect) {
      case 0:
        h = std::max(1u, maxDim / 8);
        break;  // 8x1
      case 1:
        h = std::max(1u, maxDim / 4);
        break;  // 4x1
      case 2:
        h = std::max(1u, maxDim / 2);
        break;  // 2x1
      case 3:
        break;  // 1x1
      case 4:
        w = std::max(1u, maxDim / 2);
        break;  // 1x2
      case 5:
        w = std::max(1u, maxDim / 4);
        break;  // 1x4
      case 6:
        w = std::max(1u, maxDim / 8);
        break;  // 1x8
    }

    const uint32_t levelBytes = CalculateLevelByteSize(w, h, format);
    uint32_t destIdx = static_cast<uint32_t>(i - newLarge);
    if (isHwBcn) {
      std::vector<uint8_t> compBytes(levelBytes);
      std::memcpy(compBytes.data(), rawData + byteOffset, levelBytes);
      newRawCompressed[destIdx] = std::move(compBytes);
    }

    if (!useNativeBcn) {
      const size_t texelCount = static_cast<size_t>(w) * h;
      std::vector<uint32_t> levelPixels(texelCount);
      std::vector<uint8_t> levelRaw;
      if (format == 0x5 ||
          format == 0x6) {  // GR_TEXFMT_P_8 or GR_TEXFMT_P_8_6666
        tex->isPaletted = true;
        levelRaw.resize(texelCount);
      }
      std::vector<uint8_t> levelYiq;
      if (format == 0x1) {  // GR_TEXFMT_YIQ_422
        tex->isNcc = true;
        levelYiq.resize(texelCount);
      }
      std::vector<uint16_t> levelAyiq;
      if (format == 0x9) {  // GR_TEXFMT_AYIQ_8422
        tex->isNcc = true;
        levelAyiq.resize(texelCount);
      }
      std::vector<uint16_t> levelAp88;
      if (format == 0xe) {  // GR_TEXFMT_AP_88
        tex->isPaletted = true;
        levelAp88.resize(texelCount);
      }

      DecodeTexelsToBgra(
          format, rawData + byteOffset, w, h, levelPixels.data(),
          paletteLoaded, paletteTable, needsNcc ? &activeNcc : nullptr,
          levelRaw.empty() ? nullptr : levelRaw.data(),
          levelYiq.empty() ? nullptr : levelYiq.data(),
          levelAyiq.empty() ? nullptr : levelAyiq.data(),
          levelAp88.empty() ? nullptr : levelAp88.data());

      newSwizzled[destIdx] = std::move(levelPixels);
      if (format == 0x5 || format == 0x6) {
        newRaw8Bit[destIdx] = std::move(levelRaw);
      } else if (format == 0x1) {
        newRawYiq[destIdx] = std::move(levelYiq);
      } else if (format == 0x9) {
        newRawAyiq[destIdx] = std::move(levelAyiq);
      } else if (format == 0xe) {
        newRawAp88[destIdx] = std::move(levelAp88);
      } else if (keepRawUncompressed) {
        newRawUncompressed[destIdx].assign(
            rawData + byteOffset, rawData + byteOffset + levelBytes);
      }
    }
    byteOffset += levelBytes;  // Advancing packed unaligned input bytes offset!
  }

  // Guarantee every mip level slot in [newLarge..newSmall] is populated to its
  // exact size so no backend can ever dereference an empty gap mip level.
  for (int32_t L = newLarge; L <= newSmall; ++L) {
    const uint32_t idx = static_cast<uint32_t>(L - newLarge);
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(L, aspect, lw, lh);
    if (isHwBcn) {
      const size_t expectedBytes = CalculateLevelByteSize(lw, lh, format);
      if (newRawCompressed[idx].size() != expectedBytes) {
        newRawCompressed[idx].resize(expectedBytes, 0);
      }
    }
    if (!useNativeBcn) {
      const size_t expectedTexels = static_cast<size_t>(lw) * lh;
      if (newSwizzled[idx].size() != expectedTexels) {
        newSwizzled[idx].resize(expectedTexels, 0);
        // Synthesize gap mip levels (e.g. split-TMU EVEN/ODD chains where
        // intermediate parity LODs are intentionally skipped) by box-filtering
        // from the immediately finer populated level instead of leaving solid
        // black zeroes.
        if (idx > 0u) {
          uint32_t pw = 1u, ph = 1u;
          ComputeLodDimensions(L - 1, aspect, pw, ph);
          const auto& prev = newSwizzled[idx - 1u];
          if (prev.size() == static_cast<size_t>(pw) * ph && pw > 0u &&
              ph > 0u) {
            auto& dst = newSwizzled[idx];
            for (uint32_t y = 0u; y < lh; ++y) {
              const uint32_t sy0 = std::min(y * 2u, ph - 1u);
              const uint32_t sy1 = std::min(sy0 + 1u, ph - 1u);
              for (uint32_t x = 0u; x < lw; ++x) {
                const uint32_t sx0 = std::min(x * 2u, pw - 1u);
                const uint32_t sx1 = std::min(sx0 + 1u, pw - 1u);
                const uint32_t p00 = prev[static_cast<size_t>(sy0) * pw + sx0];
                const uint32_t p10 = prev[static_cast<size_t>(sy0) * pw + sx1];
                const uint32_t p01 = prev[static_cast<size_t>(sy1) * pw + sx0];
                const uint32_t p11 = prev[static_cast<size_t>(sy1) * pw + sx1];
                const uint32_t a =
                    (((p00 >> 24) & 0xFFu) + ((p10 >> 24) & 0xFFu) +
                     ((p01 >> 24) & 0xFFu) + ((p11 >> 24) & 0xFFu) + 2u) >>
                    2;
                const uint32_t r =
                    (((p00 >> 16) & 0xFFu) + ((p10 >> 16) & 0xFFu) +
                     ((p01 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu) + 2u) >>
                    2;
                const uint32_t g =
                    (((p00 >> 8) & 0xFFu) + ((p10 >> 8) & 0xFFu) +
                     ((p01 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu) + 2u) >>
                    2;
                const uint32_t b =
                    ((p00 & 0xFFu) + (p10 & 0xFFu) + (p01 & 0xFFu) +
                     (p11 & 0xFFu) + 2u) >>
                    2;
                dst[static_cast<size_t>(y) * lw + x] =
                    (a << 24) | (r << 16) | (g << 8) | b;
              }
            }
          }
        }
      }
      if ((format == 0x5 || format == 0x6) &&
          newRaw8Bit[idx].size() != expectedTexels) {
        newRaw8Bit[idx].resize(expectedTexels, 0);
      } else if (format == 0x1 && newRawYiq[idx].size() != expectedTexels) {
        newRawYiq[idx].resize(expectedTexels, 0);
      } else if (format == 0x9 && newRawAyiq[idx].size() != expectedTexels) {
        newRawAyiq[idx].resize(expectedTexels, 0);
      } else if (format == 0xe && newRawAp88[idx].size() != expectedTexels) {
        newRawAp88[idx].resize(expectedTexels, 0);
      } else if (keepRawUncompressed) {
        const size_t expectedRawBytes = expectedTexels * uncompressedBpp;
        if (newRawUncompressed[idx].size() != expectedRawBytes) {
          newRawUncompressed[idx].resize(expectedRawBytes, 0);
        }
      }
    }
  }

  tex->swizzledMipLevels = std::move(newSwizzled);
  if (isHwBcn) tex->rawCompressedMipLevels = std::move(newRawCompressed);
  if (format == 0x5 || format == 0x6)
    tex->raw8BitMipLevels = std::move(newRaw8Bit);
  else if (format == 0x1)
    tex->rawYiqMipLevels = std::move(newRawYiq);
  else if (format == 0x9)
    tex->rawAyiqMipLevels = std::move(newRawAyiq);
  else if (format == 0xe)
    tex->rawAp88MipLevels = std::move(newRawAp88);
  else if (keepRawUncompressed)
    tex->rawUncompressedMipLevels = std::move(newRawUncompressed);

  tex->largeLod = newLarge;
  tex->smallLod = newSmall;

  // Update base dimensions to correspond to newLarge
  ComputeLodDimensions(newLarge, aspect, tex->baseWidth, tex->baseHeight);

  // Only store rawDataHash when the stored chain exactly matches the hashed
  // download range; merged chains should not falsely bypass subsequent calls.
  tex->rawDataHash =
      (newLarge == start && newSmall == end) ? incomingHash : 0ULL;
  tex->swizzledTableHash = GetActiveTableHash_Locked(tableState, *tex);
  tex->swizzledWithTable =
      tex->isPaletted
          ? tableState.paletteTableLoaded
          : (tex->isNcc
                 ? tableState.nccTablesLoaded[tableState.activeNccTable]
                 : true);
  tex->uploadedToBackend = false;
  tex->uploadedToBackendPerTmu[0] = false;
  tex->uploadedToBackendPerTmu[1] = false;
  tex->uploadedTableHashPerTmu[0] = 0;
  tex->uploadedTableHashPerTmu[1] = 0;

  // Commit overlapping evictions and insert the new VirtualTexture
  overlapResult.EraseFrom(m_tmus[storeTmu].textures);
  m_tmus[storeTmu].allocatedBytes =
      static_cast<uint32_t>(usedAfterEvict + newBytes);
  m_tmus[storeTmu].textures[startAddress] = tex;

  GLIDE_LOG(DEBUG, "TextureManager",
            "Successfully downloaded Virtual Texture MIP Chain at Address=0x"
                << std::hex << startAddress << std::dec << " Base("
                << tex->baseWidth << "x" << tex->baseHeight << "), Levels="
                << std::max(tex->swizzledMipLevels.size(),
                            tex->rawCompressedMipLevels.size())
                << " into TMU" << tmu
                << ". Allocated pool: " << m_tmus[storeTmu].allocatedBytes
                << " bytes.");

  // If this texture is fully swizzled (either not paletted, or paletted with a
  // pre-loaded table), upload it immediately!
  if (!tex->isPaletted || tableState.paletteTableLoaded) {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
      TelemetryManager::GetInstance().RecordTexUpload(
          CalcSwizzledUploadBytes(*tex));
      b->UploadTexture(tmu, startAddress, *tex);
      tex->uploadedToBackend = true;
      tex->uploadedTableHash = tex->swizzledTableHash;
      tex->uploadedToBackendPerTmu[tmu] = true;
      tex->uploadedTableHashPerTmu[tmu] = tex->swizzledTableHash;
    }
  }

  return true;
}

bool TextureManager::DownloadMipMapPartial(uint32_t tmu, uint32_t startAddress,
                                           int32_t thisLod, int32_t largeLod,
                                           uint32_t aspectRatio,
                                           uint32_t format, const void* data,
                                           int startRow, int endRow) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || !data) return false;

  // VULN-05: Strict validation of LOD limits and aspect ratios to prevent out-of-bounds memory access
  if (thisLod < largeLod) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMapPartial: thisLod (" << thisLod << ") is smaller than base largeLod (" << largeLod << ")!");
    return false;
  }
  if (aspectRatio > 6) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMapPartial: aspect ratio (" << aspectRatio << ") is out of range (0..6)!");
    return false;
  }

  // Card-specific bounds check (Voodoo3+: 2048 -> LOD -3, Voodoo1/2: 256 -> LOD 0)
  auto model = EmulationRegistry::GetInstance().GetConfig().model;
  int32_t minValidLod = (model >= CardModel::Voodoo3) ? -3 : 0;
  if (thisLod < minValidLod || thisLod > 8 || largeLod < minValidLod || largeLod > 8) {
    GLIDE_LOG(CRITICAL, "TextureManager", "DownloadMipMapPartial: LOD index out of emulated card bounds!");
    return false;
  }

  uint32_t w = 1, h = 1;
  ComputeLodDimensions(thisLod, aspectRatio, w, h);

  if (endRow > static_cast<int>(h)) {
    endRow = static_cast<int>(h);
  }
  if (startRow < 0 || startRow >= static_cast<int>(h) || endRow <= startRow) {
    GLIDE_LOG(WARN, "TextureManager",
              "DownloadMipMapPartial: invalid row range ["
                  << startRow << ".." << endRow << ") for height " << h);
    return false;
  }

  // Compute the exact VRAM byte footprint written by this partial upload (do
  // NOT inflate to the full power-of-2 mip height: engines such as Unreal
  // Engine 1 / GlideDrv.dll pack non-power-of-two height lightmaps tightly via
  // grTexDownloadMipMapLevelPartial(start=0, end=actualRows-1) without a prior
  // grTexDownloadMipMap() call, placing the very next texture immediately after
  // row endRow).
  uint32_t prefixBytes = 0;
  for (int32_t L = largeLod; L < thisLod; ++L) {
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(L, aspectRatio, lw, lh);
    prefixBytes += (CalculateLevelByteSize(lw, lh, format) + 7u) & ~7u;
  }
  const uint32_t partialBytes =
      (CalculateLevelByteSize(w, static_cast<uint32_t>(endRow), format) + 7u) &
      ~7u;
  const uint32_t writtenBytes = std::max(8u, prefixBytes + partialBytes);

  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  const auto& tableState = TableState_Locked(tmu);
  auto it = m_tmus[storeTmu].textures.find(startAddress);

  const uint32_t incomingBpp = GetUncompressedBytesPerTexel(format);
  const bool canReuseExisting =
      (it != m_tmus[storeTmu].textures.end() &&
       (it->second->format == format ||
        (it->second->formatReinterpreted &&
         it->second->downloadedFormat == format && incomingBpp > 0u &&
         GetUncompressedBytesPerTexel(it->second->format) == incomingBpp)) &&
       it->second->aspectRatio == aspectRatio &&
       (it->second->largeLod == largeLod ||
        it->second->declaredLargeLod == largeLod));

  std::shared_ptr<VirtualTexture> tex;
  if (!canReuseExisting) {
    // Authentic 3dfx grTexDownloadMipMapLevelPartial writes straight to TMU
    // linear RAM without requiring a prior full-mipmap download. Allocate a
    // zero-initialized VirtualTexture sized for [largeLod..thisLod] and evict
    // only previously cached entries whose written footprint overlaps
    // [startAddress, startAddress + writtenBytes).
    OverlapScanResult partialEvict;
    CollectOverlappingTextures_Locked(m_tmus[storeTmu].textures, startAddress,
                                      writtenBytes, kUnboundTexAddress,
                                      partialEvict);
    const uint64_t budgetLimit =
        m_umaEnabled.load(std::memory_order_relaxed)
            ? (static_cast<uint64_t>(m_tmuMemoryLimits[0]) +
               static_cast<uint64_t>(m_tmuMemoryLimits[1]))
            : static_cast<uint64_t>(m_tmuMemoryLimits[tmu]);
    const uint64_t currentUsed = m_tmus[storeTmu].allocatedBytes;
    const uint64_t usedAfterEvict =
        (currentUsed >= partialEvict.evictedBytes)
            ? (currentUsed - partialEvict.evictedBytes)
            : 0ULL;
    if (usedAfterEvict + writtenBytes > budgetLimit) {
      GLIDE_LOG(CRITICAL, "TextureManager",
                "DownloadMipMapPartial: TMU" << tmu
                                             << " silicon budget exceeded!");
      return false;
    }
    partialEvict.EraseFrom(m_tmus[storeTmu].textures);

    tex = std::make_shared<VirtualTexture>();
    tex->startAddress = startAddress;
    tex->format = format;
    tex->downloadedFormat = format;
    tex->formatReinterpreted = false;
    tex->aspectRatio = aspectRatio;
    tex->largeLod = largeLod;
    tex->smallLod = thisLod;
    tex->declaredLargeLod = largeLod;
    tex->allocatedByteSize = writtenBytes;
    ComputeLodDimensions(largeLod, aspectRatio, tex->baseWidth,
                         tex->baseHeight);
    tex->isPaletted = (format == 0x5 || format == 0x6 || format == 0xe);
    tex->isNcc = (format == 0x1 || format == 0x9);

    const uint32_t numLevels = static_cast<uint32_t>(thisLod - largeLod + 1);
    const bool keepRawUncompressed =
        (incomingBpp > 0u && !tex->isPaletted && !tex->isNcc);
    tex->swizzledMipLevels.resize(numLevels);
    if (format == 0x5 || format == 0x6) tex->raw8BitMipLevels.resize(numLevels);
    if (format == 0x1) tex->rawYiqMipLevels.resize(numLevels);
    if (format == 0x9) tex->rawAyiqMipLevels.resize(numLevels);
    if (format == 0xe) tex->rawAp88MipLevels.resize(numLevels);
    if (keepRawUncompressed) tex->rawUncompressedMipLevels.resize(numLevels);
    for (int32_t L = largeLod; L <= thisLod; ++L) {
      const uint32_t idx = static_cast<uint32_t>(L - largeLod);
      uint32_t lw = 1, lh = 1;
      ComputeLodDimensions(L, aspectRatio, lw, lh);
      const size_t texels = static_cast<size_t>(lw) * lh;
      tex->swizzledMipLevels[idx].assign(texels, 0u);
      if (format == 0x5 || format == 0x6)
        tex->raw8BitMipLevels[idx].assign(texels, 0u);
      else if (format == 0x1)
        tex->rawYiqMipLevels[idx].assign(texels, 0u);
      else if (format == 0x9)
        tex->rawAyiqMipLevels[idx].assign(texels, 0u);
      else if (format == 0xe)
        tex->rawAp88MipLevels[idx].assign(texels, 0u);
      else if (keepRawUncompressed)
        tex->rawUncompressedMipLevels[idx].assign(texels * incomingBpp, 0u);
    }
    tex->swizzledTableHash = GetActiveTableHash_Locked(tableState, *tex);
    tex->swizzledWithTable =
        tex->isPaletted
            ? tableState.paletteTableLoaded
            : (tex->isNcc ? tableState.nccTablesLoaded[tableState.activeNccTable]
                          : true);
    tex->uploadedToBackend = false;
    tex->uploadedToBackendPerTmu[0] = false;
    tex->uploadedToBackendPerTmu[1] = false;
    tex->uploadedTableHashPerTmu[0] = 0;
    tex->uploadedTableHashPerTmu[1] = 0;
    m_tmus[storeTmu].allocatedBytes =
        static_cast<uint32_t>(usedAfterEvict + writtenBytes);
    it = m_tmus[storeTmu].textures.emplace(startAddress, tex).first;
  } else {
    // Copy-on-write before mutating pixels so deferred SoftwareBackend
    // snapshots remain immutable.
    if (it->second.use_count() > 1) {
      it->second = std::make_shared<VirtualTexture>(*it->second);
    }
    tex = it->second;
    MaterializeRawMipLevels_Locked(*tex);
    if (tex->swizzledMipLevels.empty()) {
      if (!tex->rawCompressedMipLevels.empty()) {
        EnsureCompressedSwizzled_Locked(*tex);
        tex->rawCompressedMipLevels.clear();
      } else if (tex->isPaletted || tex->isNcc) {
        ReswizzleTexture_Locked(tableState, *tex);
      } else if (!tex->rawUncompressedMipLevels.empty()) {
        EnsureUncompressedSwizzled_Locked(*tex);
      }
    }
    // Expand mip chain cleanly if a new finer or coarser LOD streams in.
    if (thisLod < tex->largeLod || thisLod > tex->smallLod) {
      const int32_t newLarge = std::min(tex->largeLod, thisLod);
      const int32_t newSmall = std::max(tex->smallLod, thisLod);
      const uint32_t newLevels =
          static_cast<uint32_t>(newSmall - newLarge + 1);
      auto expandVec32 = [&](std::vector<std::vector<uint32_t>>& vec) {
        std::vector<std::vector<uint32_t>> dst(newLevels);
        for (int32_t L = tex->largeLod; L <= tex->smallLod; ++L) {
          const uint32_t oi = static_cast<uint32_t>(L - tex->largeLod);
          if (oi < vec.size()) {
            dst[static_cast<uint32_t>(L - newLarge)] = std::move(vec[oi]);
          }
        }
        vec = std::move(dst);
      };
      expandVec32(tex->swizzledMipLevels);
      auto expandRaw8 = [&](std::vector<std::vector<uint8_t>>& vec) {
        if (vec.empty()) return;
        std::vector<std::vector<uint8_t>> dst(newLevels);
        for (int32_t L = tex->largeLod; L <= tex->smallLod; ++L) {
          const uint32_t oi = static_cast<uint32_t>(L - tex->largeLod);
          if (oi < vec.size()) {
            dst[static_cast<uint32_t>(L - newLarge)] = std::move(vec[oi]);
          }
        }
        vec = std::move(dst);
      };
      auto expandRaw16 = [&](std::vector<std::vector<uint16_t>>& vec) {
        if (vec.empty()) return;
        std::vector<std::vector<uint16_t>> dst(newLevels);
        for (int32_t L = tex->largeLod; L <= tex->smallLod; ++L) {
          const uint32_t oi = static_cast<uint32_t>(L - tex->largeLod);
          if (oi < vec.size()) {
            dst[static_cast<uint32_t>(L - newLarge)] = std::move(vec[oi]);
          }
        }
        vec = std::move(dst);
      };
      expandRaw8(tex->raw8BitMipLevels);
      expandRaw8(tex->rawYiqMipLevels);
      expandRaw16(tex->rawAyiqMipLevels);
      expandRaw16(tex->rawAp88MipLevels);
      expandRaw8(tex->rawUncompressedMipLevels);
      tex->largeLod = newLarge;
      tex->smallLod = newSmall;
      ComputeLodDimensions(newLarge, aspectRatio, tex->baseWidth,
                           tex->baseHeight);
      const uint32_t activeFormat = tex->format;
      const uint32_t activeBpp = GetUncompressedBytesPerTexel(activeFormat);
      for (int32_t L = newLarge; L <= newSmall; ++L) {
        const uint32_t idx = static_cast<uint32_t>(L - newLarge);
        uint32_t lw = 1, lh = 1;
        ComputeLodDimensions(L, aspectRatio, lw, lh);
        const size_t texels = static_cast<size_t>(lw) * lh;
        if (tex->swizzledMipLevels[idx].size() != texels) {
          tex->swizzledMipLevels[idx].assign(texels, 0u);
        }
        if ((activeFormat == 0x5 || activeFormat == 0x6) &&
            tex->raw8BitMipLevels.size() == newLevels &&
            tex->raw8BitMipLevels[idx].size() != texels) {
          tex->raw8BitMipLevels[idx].assign(texels, 0u);
        } else if (activeFormat == 0x1 &&
                   tex->rawYiqMipLevels.size() == newLevels &&
                   tex->rawYiqMipLevels[idx].size() != texels) {
          tex->rawYiqMipLevels[idx].assign(texels, 0u);
        } else if (activeFormat == 0x9 &&
                   tex->rawAyiqMipLevels.size() == newLevels &&
                   tex->rawAyiqMipLevels[idx].size() != texels) {
          tex->rawAyiqMipLevels[idx].assign(texels, 0u);
        } else if (activeFormat == 0xe &&
                   tex->rawAp88MipLevels.size() == newLevels &&
                   tex->rawAp88MipLevels[idx].size() != texels) {
          tex->rawAp88MipLevels[idx].assign(texels, 0u);
        } else if (activeBpp > 0u &&
                   tex->rawUncompressedMipLevels.size() == newLevels &&
                   tex->rawUncompressedMipLevels[idx].size() !=
                       texels * activeBpp) {
          tex->rawUncompressedMipLevels[idx].assign(texels * activeBpp, 0u);
        }
      }
      tex->uploadedToBackend = false;
      tex->uploadedToBackendPerTmu[0] = false;
      tex->uploadedToBackendPerTmu[1] = false;
    }
    if (writtenBytes > tex->allocatedByteSize) {
      OverlapScanResult expandEvict;
      CollectOverlappingTextures_Locked(m_tmus[storeTmu].textures, startAddress,
                                        writtenBytes, startAddress,
                                        expandEvict);
      const uint64_t budgetLimit =
          m_umaEnabled.load(std::memory_order_relaxed)
              ? (static_cast<uint64_t>(m_tmuMemoryLimits[0]) +
                 static_cast<uint64_t>(m_tmuMemoryLimits[1]))
              : static_cast<uint64_t>(m_tmuMemoryLimits[tmu]);
      const uint64_t delta =
          static_cast<uint64_t>(writtenBytes - tex->allocatedByteSize);
      const uint64_t currentUsed = m_tmus[storeTmu].allocatedBytes;
      const uint64_t usedAfterEvict =
          (currentUsed >= expandEvict.evictedBytes)
              ? (currentUsed - expandEvict.evictedBytes)
              : 0ULL;
      if (usedAfterEvict + delta > budgetLimit) {
        GLIDE_LOG(CRITICAL, "TextureManager",
                  "DownloadMipMapPartial: TMU" << tmu
                                               << " silicon budget exceeded!");
        return false;
      }
      expandEvict.EraseFrom(m_tmus[storeTmu].textures);
      it = m_tmus[storeTmu].textures.find(startAddress);
      tex->allocatedByteSize = writtenBytes;
      m_tmus[storeTmu].allocatedBytes =
          static_cast<uint32_t>(usedAfterEvict + delta);
    }
  }

  const uint32_t lodIdx = static_cast<uint32_t>(thisLod - tex->largeLod);
  if (lodIdx >= tex->swizzledMipLevels.size()) {
    GLIDE_LOG(
        WARN, "TextureManager",
        "DownloadMipMapPartial: LOD index " << lodIdx << " out of bounds");
    return false;
  }

  // Decode only the partial rows
  int numRows = endRow - startRow;
  size_t partialTexels = static_cast<size_t>(numRows) * w;

  const auto* rawData = reinterpret_cast<const uint8_t*>(data);
  const uint32_t decodeFmt = tex->format;
  const bool needsNcc = (decodeFmt == 0x1 || decodeFmt == 0x9);
  GuNccTable activeNcc{};
  if (needsNcc) {
    activeNcc = GetActiveNccTableOrDefault(tableState.nccTables,
                                           tableState.nccTablesLoaded,
                                           tableState.activeNccTable);
  }

  // If a paletted/NCC texture was previously swizzled with a different table,
  // re-swizzle its existing levels first so partial rows don't mix palettes.
  if (tex->isPaletted || tex->isNcc) {
    EnsureTextureReady_Locked(tmu, it->second, false);
    tex = it->second;
  }
  tex->rawDataHash = 0;  // Partial edit invalidates full-mipmap raw hash

  // Update swizzled mip levels
  auto& levelPixels = tex->swizzledMipLevels[lodIdx];
  const size_t baseOffset = static_cast<size_t>(startRow) * w;

  if (incomingBpp > 0u && lodIdx < tex->rawUncompressedMipLevels.size()) {
    const size_t byteBase = baseOffset * incomingBpp;
    const size_t byteLen = partialTexels * incomingBpp;
    if (byteBase + byteLen <= tex->rawUncompressedMipLevels[lodIdx].size()) {
      std::memcpy(tex->rawUncompressedMipLevels[lodIdx].data() + byteBase,
                  rawData, byteLen);
    }
  }

  uint8_t* dstRaw8 =
      ((decodeFmt == 0x5 || decodeFmt == 0x6) &&
       lodIdx < tex->raw8BitMipLevels.size())
          ? (tex->raw8BitMipLevels[lodIdx].data() + baseOffset)
          : nullptr;
  uint8_t* dstRawYiq =
      (decodeFmt == 0x1 && lodIdx < tex->rawYiqMipLevels.size())
          ? (tex->rawYiqMipLevels[lodIdx].data() + baseOffset)
          : nullptr;
  uint16_t* dstRawAyiq =
      (decodeFmt == 0x9 && lodIdx < tex->rawAyiqMipLevels.size())
          ? (tex->rawAyiqMipLevels[lodIdx].data() + baseOffset)
          : nullptr;
  uint16_t* dstRawAp88 =
      (decodeFmt == 0xe && lodIdx < tex->rawAp88MipLevels.size())
          ? (tex->rawAp88MipLevels[lodIdx].data() + baseOffset)
          : nullptr;

  DecodeTexelsToBgra(decodeFmt, rawData, w, static_cast<uint32_t>(numRows),
                     levelPixels.data() + baseOffset,
                     tableState.paletteTableLoaded, tableState.paletteTable,
                     needsNcc ? &activeNcc : nullptr, dstRaw8, dstRawYiq,
                     dstRawAyiq, dstRawAp88);

  // Call the backend to perform the partial (or full, if palette changed) GPU upload
  const bool umaActive = m_umaEnabled.load(std::memory_order_relaxed);
  const bool needFullUpload =
      !tex->uploadedToBackendPerTmu[tmu] ||
      ((tex->isPaletted || tex->isNcc) &&
       tex->uploadedTableHashPerTmu[tmu] != tex->swizzledTableHash);
  GLIDE_LOG(TRACE, "TextureManager",
            "DownloadMipMapPartial: tmu=" << tmu << " addr=0x" << std::hex
                << startAddress << std::dec << " lod=" << thisLod << "/"
                << largeLod << " dim=" << w << "x" << h << " fmt=" << decodeFmt
                << " rows=" << startRow << ".." << endRow
                << " reuse=" << (canReuseExisting ? 1 : 0)
                << " path=" << (needFullUpload ? "full" : "partial")
                << " uma=" << (umaActive ? 1 : 0));
  if (auto* b = BackendManager::GetInstance().GetBackend()) {
    if (needFullUpload) {
      TelemetryManager::GetInstance().RecordTexUpload(
          CalcSwizzledUploadBytes(*tex));
      b->UploadTexture(tmu, startAddress, *tex);
      tex->uploadedToBackend = true;
      tex->uploadedTableHash = tex->swizzledTableHash;
      tex->uploadedToBackendPerTmu[tmu] = true;
      tex->uploadedTableHashPerTmu[tmu] = tex->swizzledTableHash;
    } else {
      TelemetryManager::GetInstance().RecordTexUpload(
          static_cast<uint64_t>(partialTexels) * sizeof(uint32_t));
      b->UploadTexturePartial(tmu, startAddress, *tex, lodIdx, startRow,
                              endRow);
    }
    // In UMA mode, invalidate the other TMU's upload flag so next bind syncs.
    if (umaActive) {
      tex->uploadedToBackendPerTmu[1u - tmu] = false;
    }
  }

  return true;
}
bool TextureManager::DownloadTable(uint32_t tmu, uint32_t type,
                                   const void* data) {
  const int end = (type == 0 || type == 1) ? 11 : 255;
  return DownloadTablePartial(tmu, type, data, 0, end);
}

bool TextureManager::DownloadTablePartial(uint32_t tmu, uint32_t type,
                                          const void* data, int start,
                                          int end) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || !data) return false;

  // type can be: GR_TEXTABLE_NCC0 (0), GR_TEXTABLE_NCC1 (1),
  // GR_TEXTABLE_PALETTE (2), or GR_TEXTABLE_PALETTE_6666_EXT (3)
  if (type > 3) {
    GLIDE_LOG(WARN, "TextureManager",
              "Unsupported texture table type: " << type << ". Skipping.");
    return false;
  }

  if (type == 0 || type == 1) {
    if (start > end) return true;
    const auto* incomingNcc = reinterpret_cast<const GuNccTable*>(data);
    GuNccTable resolvedNcc = *incomingNcc;
    // Authentic 3dfx Glide hardware uploads GuNccTable::packed_data[12]
    // directly to the TMU nccTable registers (ignoring unpacked yRGB/iRGB/qRGB).
    // Titles such as Requiem: Avenging Angel copy ONLY packed_data[12] before
    // calling grTexDownloadTable(), leaving yRGB/iRGB/qRGB stale or zero.
    // Unpack packed_data whenever any packed word is non-zero; fall back to
    // unpacked fields only when packed_data is all-zero.
    bool hasPackedData = false;
    for (int k = 0; k < 12; ++k) {
      if (incomingNcc->packed_data[k] != 0u) {
        hasPackedData = true;
        break;
      }
    }
    if (hasPackedData) {
      for (int k = 0; k < 4; ++k) {
        const uint32_t yWord = incomingNcc->packed_data[k];
        resolvedNcc.yRGB[k * 4 + 0] = static_cast<uint8_t>(yWord & 0xFFu);
        resolvedNcc.yRGB[k * 4 + 1] =
            static_cast<uint8_t>((yWord >> 8u) & 0xFFu);
        resolvedNcc.yRGB[k * 4 + 2] =
            static_cast<uint8_t>((yWord >> 16u) & 0xFFu);
        resolvedNcc.yRGB[k * 4 + 3] =
            static_cast<uint8_t>((yWord >> 24u) & 0xFFu);

        const uint32_t iWord = incomingNcc->packed_data[4 + k];
        resolvedNcc.iRGB[k][0] =
            sign_extend_9bit(static_cast<int16_t>((iWord >> 18u) & 0x1FFu));
        resolvedNcc.iRGB[k][1] =
            sign_extend_9bit(static_cast<int16_t>((iWord >> 9u) & 0x1FFu));
        resolvedNcc.iRGB[k][2] =
            sign_extend_9bit(static_cast<int16_t>(iWord & 0x1FFu));

        const uint32_t qWord = incomingNcc->packed_data[8 + k];
        resolvedNcc.qRGB[k][0] =
            sign_extend_9bit(static_cast<int16_t>((qWord >> 18u) & 0x1FFu));
        resolvedNcc.qRGB[k][1] =
            sign_extend_9bit(static_cast<int16_t>((qWord >> 9u) & 0x1FFu));
        resolvedNcc.qRGB[k][2] =
            sign_extend_9bit(static_cast<int16_t>(qWord & 0x1FFu));
      }
    }
    if (m_tmus[tmu].nccTablesLoaded[type] &&
        std::memcmp(&m_tmus[tmu].nccTables[type], &resolvedNcc,
                    sizeof(GuNccTable)) == 0) {
      return true;  // Identical NCC table — zero work!
    }

    const bool wasLoaded = m_tmus[tmu].nccTablesLoaded[type];
    m_tmus[tmu].nccTables[type] = resolvedNcc;
    m_tmus[tmu].nccTablesLoaded[type] = true;
    m_tmus[tmu].nccHashes[type] =
        HashTableBytes(&resolvedNcc, sizeof(GuNccTable));

    if (m_tmus[tmu].activeNccTable == type) {
      m_tmuTableDirty[tmu].store(true, std::memory_order_release);
      if (m_tmus[tmu].multibaseEnabled && m_tmus[tmu].lastTexSource.valid) {
        m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
      }
      EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
      if (!wasLoaded) {
        // First-ever NCC table load: decode any pre-downloaded NCC textures
        // on CPU immediately (GPU upload remains lazy on bind/draw).
        int swizzledCount = 0;
        for (auto& pair : m_tmus[tmu].textures) {
          auto& tex = pair.second;
          if (tex->isNcc && !tex->swizzledWithTable) {
            if (tex.use_count() > 1) {
              tex = std::make_shared<VirtualTexture>(*tex);
            }
            ReswizzleTexture_Locked(m_tmus[tmu], *tex);
            swizzledCount++;
          }
        }
        GLIDE_LOG(DEBUG, "TextureManager",
                  "Initial NCC" << type << " download on TMU" << tmu
                                << " decoded " << swizzledCount
                                << " queued textures (GPU upload deferred).");
      } else {
        GLIDE_LOG(DEBUG, "TextureManager",
                  "Updated NCC" << type << " table on TMU" << tmu
                                << " (lazy per-bind swizzle enabled).");
      }
    }
  } else if (type == 2 || type == 3) {
    const int s = std::max(start, 0);
    const int e = std::min(end, 255);
    if (s > e) return true;

    uint32_t newPalette[256];
    if (m_tmus[tmu].paletteTableLoaded) {
      std::memcpy(newPalette, m_tmus[tmu].paletteTable, sizeof(newPalette));
    } else {
      for (int i = 0; i < 256; ++i) {
        const uint32_t g = static_cast<uint32_t>(i);
        newPalette[i] = 0xFF000000u | (g << 16) | (g << 8) | g;
      }
    }
    const auto* paletteData = reinterpret_cast<const uint32_t*>(data);
    if (type == 2) {
      // GR_TEXTABLE_PALETTE entries are 24-bit 0x00RRGGBB; top byte is unused
      // by hardware and P_8 texels have implicit opaque alpha (0xFF).
      for (int i = s; i <= e; ++i) {
        newPalette[i] = paletteData[i] | 0xFF000000u;
      }
    } else {
      // GR_TEXTABLE_PALETTE_6666_EXT (type == 3): Per 3dfx Glide 3.x driver
      // silicon behavior (cvg/h3/h5 gtexdl.c), callers pass standard 32-bit
      // ARGB8888 entries (0xAARRGGBB). Hardware packs the top 6 bits of each
      // 8-bit channel (0xFC000000 / 0x00FC0000 / 0x0000FC00 / 0x000000FC) into
      // the 24-bit nccTable0 register as A6R6G6B6; reconstruct 8-bit channels
      // with authentic MSB-to-LSB bit replication ((c6 << 2) | (c6 >> 4)).
      for (int i = s; i <= e; ++i) {
        const uint32_t val = paletteData[i];
        const uint32_t a6 = (val >> 26) & 0x3Fu;
        const uint32_t r6 = (val >> 18) & 0x3Fu;
        const uint32_t g6 = (val >> 10) & 0x3Fu;
        const uint32_t b6 = (val >> 2) & 0x3Fu;
        newPalette[i] =
            (((a6 << 2) | (a6 >> 4)) << 24) |
            (((r6 << 2) | (r6 >> 4)) << 16) |
            (((g6 << 2) | (g6 >> 4)) << 8) |
            ((b6 << 2) | (b6 >> 4));
      }
    }

    if (m_tmus[tmu].paletteTableLoaded &&
        std::memcmp(m_tmus[tmu].paletteTable, newPalette, sizeof(newPalette)) ==
            0) {
      return true;  // Identical palette — zero work!
    }

    const bool wasLoaded = m_tmus[tmu].paletteTableLoaded;
    std::memcpy(m_tmus[tmu].paletteTable, newPalette, sizeof(newPalette));
    m_tmus[tmu].paletteTableLoaded = true;
    m_tmus[tmu].paletteHash = HashTableBytes(newPalette, sizeof(newPalette));
    m_tmuTableDirty[tmu].store(true, std::memory_order_release);
    if (m_tmus[tmu].multibaseEnabled && m_tmus[tmu].lastTexSource.valid) {
      m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
    }
    EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);

    if (!wasLoaded) {
      // First-ever palette load: decode any pre-downloaded paletted textures
      // on CPU immediately (GPU upload remains lazy on bind/draw).
      int swizzledCount = 0;
      for (auto& pair : m_tmus[tmu].textures) {
        auto& tex = pair.second;
        if (tex->isPaletted && !tex->swizzledWithTable) {
          if (tex.use_count() > 1) {
            tex = std::make_shared<VirtualTexture>(*tex);
          }
          ReswizzleTexture_Locked(m_tmus[tmu], *tex);
          swizzledCount++;
        }
      }
      GLIDE_LOG(DEBUG, "TextureManager",
                "Initial palette download (type=" << type << ", range " << s
                                                  << ".." << e << ") on TMU"
                                                  << tmu << " decoded "
                                                  << swizzledCount
                                                  << " queued textures (GPU upload deferred).");
    } else {
      GLIDE_LOG(DEBUG, "TextureManager",
                "Updated palette (type=" << type << ", range " << s << ".." << e
                                         << ") on TMU" << tmu
                                         << " (lazy per-bind swizzle enabled).");
    }
  }

  return true;
}

void TextureManager::SetActiveNccTable(uint32_t tmu, uint32_t table) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || table >= 2) return;

  if (m_tmus[tmu].activeNccTable == table) return;  // No change

  m_tmus[tmu].activeNccTable = table;
  m_tmuTableDirty[tmu].store(true, std::memory_order_release);
  if (m_tmus[tmu].multibaseEnabled && m_tmus[tmu].lastTexSource.valid) {
    m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
  }
  EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
  GLIDE_LOG(DEBUG, "TextureManager",
            "TMU" << tmu << " active NCC table switched to: NCC" << table
                  << " (lazy per-bind swizzle enabled).");
}

void TextureManager::SetTmuMemoryLimitMb(uint32_t tmu, uint32_t limitMb) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu < 2) {
    m_tmuMemoryLimits[tmu] = limitMb * 1024 * 1024;
    GLIDE_LOG(
        INFO, "TextureManager",
        "Configured TMU" << tmu << " silicon budget to " << limitMb << " MB.");
  }
}

void TextureManager::SetUmaMode(bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const bool wasEnabled = m_umaEnabled.exchange(enabled, std::memory_order_acq_rel);
  if (wasEnabled != enabled) {
    GLIDE_LOG(INFO, "TextureManager",
              "TEXUMA (GR_TEXTURE_UMA_EXT) " << (enabled ? "ENABLED" : "DISABLED"));
  }
}

void TextureManager::SetMultibase(uint32_t tmu, bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return;
  if (m_tmus[tmu].multibaseEnabled != enabled) {
    m_tmus[tmu].multibaseEnabled = enabled;
    if (m_tmus[tmu].lastTexSource.valid) {
      m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
      EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
    }
  }
  GLIDE_LOG(DEBUG, "TextureManager",
            "SetMultibase TMU" << tmu << ": " << (enabled ? "ON" : "OFF"));
}

void TextureManager::SetMultibaseAddress(uint32_t tmu, uint32_t canonicalRange,
                                         uint32_t startAddress) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || canonicalRange >= 8) return;
  m_tmus[tmu].multibaseAddr[canonicalRange] = startAddress;
  if (m_tmus[tmu].multibaseEnabled && m_tmus[tmu].lastTexSource.valid) {
    m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
    EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
  }
  GLIDE_LOG(DEBUG, "TextureManager",
            "SetMultibaseAddress TMU" << tmu << " range=" << canonicalRange
                                      << " addr=0x" << std::hex << startAddress
                                      << std::dec);
}

bool TextureManager::IsMultibaseEnabled(uint32_t tmu) const {
  std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(m_mutex));
  return (tmu < 2) ? m_tmus[tmu].multibaseEnabled : false;
}

void TextureManager::ReinterpretTextureFormat_Locked(
    uint32_t tmu, std::shared_ptr<VirtualTexture>& texPtr, uint32_t newFormat) {
  if (!texPtr || tmu >= 2u || texPtr->format == newFormat) return;
  const uint32_t oldBpp = GetUncompressedBytesPerTexel(texPtr->format);
  const uint32_t newBpp = GetUncompressedBytesPerTexel(newFormat);
  if (oldBpp == 0u || oldBpp != newBpp) return;

  // Copy-on-write so any in-flight SoftwareBackend tile snapshot stays intact.
  if (texPtr.use_count() > 1) {
    texPtr = std::make_shared<VirtualTexture>(*texPtr);
  }
  VirtualTexture& tex = *texPtr;
  MaterializeRawMipLevels_Locked(tex);

  const uint32_t numLevels =
      (tex.smallLod >= tex.largeLod)
          ? static_cast<uint32_t>(tex.smallLod - tex.largeLod + 1)
          : 0u;
  if (numLevels == 0u) return;

  // Extract raw per-level byte views from whichever raw storage holds them.
  std::vector<std::vector<uint8_t>> rawLevels(numLevels);
  for (uint32_t lvl = 0; lvl < numLevels; ++lvl) {
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(tex.largeLod + static_cast<int32_t>(lvl),
                         tex.aspectRatio, lw, lh);
    const size_t expectedBytes = static_cast<size_t>(lw) * lh * oldBpp;
    if (lvl < tex.rawUncompressedMipLevels.size() &&
        tex.rawUncompressedMipLevels[lvl].size() == expectedBytes) {
      rawLevels[lvl] = tex.rawUncompressedMipLevels[lvl];
    } else if (oldBpp == 1u && lvl < tex.raw8BitMipLevels.size() &&
               tex.raw8BitMipLevels[lvl].size() == expectedBytes) {
      rawLevels[lvl] = tex.raw8BitMipLevels[lvl];
    } else if (oldBpp == 1u && lvl < tex.rawYiqMipLevels.size() &&
               tex.rawYiqMipLevels[lvl].size() == expectedBytes) {
      rawLevels[lvl] = tex.rawYiqMipLevels[lvl];
    } else if (oldBpp == 2u && lvl < tex.rawAyiqMipLevels.size() &&
               tex.rawAyiqMipLevels[lvl].size() * 2u == expectedBytes) {
      rawLevels[lvl].resize(expectedBytes);
      std::memcpy(rawLevels[lvl].data(), tex.rawAyiqMipLevels[lvl].data(),
                  expectedBytes);
    } else if (oldBpp == 2u && lvl < tex.rawAp88MipLevels.size() &&
               tex.rawAp88MipLevels[lvl].size() * 2u == expectedBytes) {
      rawLevels[lvl].resize(expectedBytes);
      std::memcpy(rawLevels[lvl].data(), tex.rawAp88MipLevels[lvl].data(),
                  expectedBytes);
    } else {
      return;  // Missing raw bytes — cannot losslessly reinterpret.
    }
  }

  const uint32_t oldFormat = tex.format;
  const TmuState& tableState = TableState_Locked(tmu);
  const bool newIsPaletted =
      (newFormat == 0x5 || newFormat == 0x6 || newFormat == 0xe);
  const bool newIsNcc = (newFormat == 0x1 || newFormat == 0x9);
  GuNccTable activeNcc{};
  if (newIsNcc) {
    activeNcc = GetActiveNccTableOrDefault(tableState.nccTables,
                                           tableState.nccTablesLoaded,
                                           tableState.activeNccTable);
  }

  if (!tex.formatReinterpreted) {
    tex.downloadedFormat = oldFormat;
  }
  tex.format = newFormat;
  tex.formatReinterpreted = (newFormat != tex.downloadedFormat);
  tex.isPaletted = newIsPaletted;
  tex.isNcc = newIsNcc;
  tex.raw8BitMipLevels.clear();
  tex.rawYiqMipLevels.clear();
  tex.rawAyiqMipLevels.clear();
  tex.rawAp88MipLevels.clear();
  tex.rawUncompressedMipLevels.clear();
  tex.swizzledMipLevels.resize(numLevels);
  if (newFormat == 0x5 || newFormat == 0x6) tex.raw8BitMipLevels.resize(numLevels);
  else if (newFormat == 0x1) tex.rawYiqMipLevels.resize(numLevels);
  else if (newFormat == 0x9) tex.rawAyiqMipLevels.resize(numLevels);
  else if (newFormat == 0xe) tex.rawAp88MipLevels.resize(numLevels);
  else tex.rawUncompressedMipLevels = rawLevels;

  for (uint32_t lvl = 0; lvl < numLevels; ++lvl) {
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(tex.largeLod + static_cast<int32_t>(lvl),
                         tex.aspectRatio, lw, lh);
    const size_t texels = static_cast<size_t>(lw) * lh;
    tex.swizzledMipLevels[lvl].resize(texels);

    uint8_t* dstRaw8 = nullptr;
    uint8_t* dstRawYiq = nullptr;
    uint16_t* dstRawAyiq = nullptr;
    uint16_t* dstRawAp88 = nullptr;
    if (newFormat == 0x5 || newFormat == 0x6) {
      tex.raw8BitMipLevels[lvl].resize(texels);
      dstRaw8 = tex.raw8BitMipLevels[lvl].data();
    } else if (newFormat == 0x1) {
      tex.rawYiqMipLevels[lvl].resize(texels);
      dstRawYiq = tex.rawYiqMipLevels[lvl].data();
    } else if (newFormat == 0x9) {
      tex.rawAyiqMipLevels[lvl].resize(texels);
      dstRawAyiq = tex.rawAyiqMipLevels[lvl].data();
    } else if (newFormat == 0xe) {
      tex.rawAp88MipLevels[lvl].resize(texels);
      dstRawAp88 = tex.rawAp88MipLevels[lvl].data();
    }

    DecodeTexelsToBgra(newFormat, rawLevels[lvl].data(), lw, lh,
                       tex.swizzledMipLevels[lvl].data(),
                       tableState.paletteTableLoaded, tableState.paletteTable,
                       newIsNcc ? &activeNcc : nullptr, dstRaw8, dstRawYiq,
                       dstRawAyiq, dstRawAp88);
  }

  tex.rawDataHash = 0;
  tex.swizzledTableHash = GetActiveTableHash_Locked(tableState, tex);
  tex.swizzledWithTable =
      newIsPaletted
          ? tableState.paletteTableLoaded
          : (newIsNcc ? tableState.nccTablesLoaded[tableState.activeNccTable]
                      : true);
  tex.uploadedToBackend = false;
  tex.uploadedToBackendPerTmu[0] = false;
  tex.uploadedToBackendPerTmu[1] = false;
  tex.uploadedTableHashPerTmu[0] = 0;
  tex.uploadedTableHashPerTmu[1] = 0;

  GLIDE_LOG(DEBUG, "TextureManager",
            "Reinterpreted TMU" << tmu << " texture at 0x" << std::hex
                                << tex.startAddress << std::dec
                                << " from format " << oldFormat << " to "
                                << newFormat << " (" << numLevels
                                << " mip level(s)).");
}

bool TextureManager::RecordTexSource(uint32_t tmu, uint32_t startAddress,
                                     int32_t glide2LargeLod,
                                     int32_t glide2SmallLod, uint32_t aspect,
                                     uint32_t format, uint32_t evenOdd) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return false;
  const uint32_t normalizedMask =
      (evenOdd == 1u || evenOdd == 2u) ? evenOdd : 3u;
  const int32_t clampedLarge =
      std::clamp(std::min(glide2LargeLod, glide2SmallLod), -3, 8);
  const int32_t clampedSmall =
      std::clamp(std::max(glide2LargeLod, glide2SmallLod), -3, 8);
  m_tmuLodRange[tmu].store(
      0x100u | (static_cast<uint32_t>(clampedLarge + 3) & 0xFu) |
          ((static_cast<uint32_t>(clampedSmall + 3) & 0xFu) << 4u),
      std::memory_order_release);
  m_tmus[tmu].lastTexSource = {true,          startAddress, glide2LargeLod,
                               glide2SmallLod, aspect,       format,
                               normalizedMask};
  if (m_tmus[tmu].multibaseEnabled) {
    m_tmuMultibaseDirty[tmu].store(true, std::memory_order_release);
    EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
    return true;
  }
  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it != m_tmus[storeTmu].textures.end() && it->second &&
      it->second->format != format) {
    ReinterpretTextureFormat_Locked(tmu, it->second, format);
  }
  m_tmuMultibaseDirty[tmu].store(false, std::memory_order_release);
  return false;
}

bool TextureManager::ResolvePendingMultibase(uint32_t tmu,
                                             uint32_t& outBoundAddress) {
  if (tmu >= 2u ||
      !m_tmuMultibaseDirty[tmu].load(std::memory_order_acquire)) {
    return false;
  }
  GLIDE_CPU_SCOPE(CpuBucket::Tex);
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_tmuMultibaseDirty[tmu].exchange(false, std::memory_order_acq_rel)) {
    return false;
  }
  const auto& src = m_tmus[tmu].lastTexSource;
  if (!src.valid) return false;
  if (m_tmus[tmu].multibaseEnabled) {
    outBoundAddress = ResolveMultibaseSource_Locked(
        tmu, src.startAddress, src.largeLod, src.smallLod, src.aspect,
        src.format, src.evenOdd);
  } else {
    outBoundAddress = src.startAddress;
  }
  return true;
}

uint32_t TextureManager::ResolveMultibaseSource(uint32_t tmu,
                                                uint32_t startAddress,
                                                int32_t glide2LargeLod,
                                                int32_t glide2SmallLod,
                                                uint32_t aspect,
                                                uint32_t format,
                                                uint32_t evenOdd) {
  std::lock_guard<std::mutex> lock(m_mutex);
  return ResolveMultibaseSource_Locked(tmu, startAddress, glide2LargeLod,
                                       glide2SmallLod, aspect, format, evenOdd);
}

uint32_t TextureManager::ResolveMultibaseSource_Locked(uint32_t tmu,
                                                       uint32_t startAddress,
                                                       int32_t glide2LargeLod,
                                                       int32_t glide2SmallLod,
                                                       uint32_t aspect,
                                                       uint32_t format,
                                                       uint32_t evenOdd) {
  if (tmu >= 2 || !m_tmus[tmu].multibaseEnabled) return startAddress;

  const int32_t start = std::min(glide2LargeLod, glide2SmallLod);
  const int32_t end = std::max(glide2LargeLod, glide2SmallLod);
  const uint32_t numLevels = static_cast<uint32_t>(end - start + 1);
  if (numLevels == 0u || numLevels > kMaxMultibaseLods) return startAddress;

  const uint32_t evenOddMask = (evenOdd == 1u || evenOdd == 2u) ? evenOdd : 3u;
  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  auto& texMap = m_tmus[storeTmu].textures;
  const auto& tableState = TableState_Locked(tmu);

  struct MatchedLevel {
    std::shared_ptr<VirtualTexture> src;
    uint32_t addr = kUnboundTexAddress;
  };
  MatchedLevel matched[kMaxMultibaseLods];

  auto pickCandidate = [&](uint32_t maxDim, int32_t lod) -> MatchedLevel {
    uint32_t cands[3] = {kUnboundTexAddress, kUnboundTexAddress, startAddress};
    if (maxDim >= 2048u) {
      cands[0] = m_tmus[tmu].multibaseAddr[7];  // GR_TEXBASE_2048
      cands[1] = m_tmus[tmu].multibaseAddr[3];  // GR_TEXBASE_256 (test39 style)
    } else if (maxDim == 1024u) {
      cands[0] = m_tmus[tmu].multibaseAddr[6];  // GR_TEXBASE_1024
      cands[1] = m_tmus[tmu].multibaseAddr[3];
    } else if (maxDim == 512u) {
      cands[0] = m_tmus[tmu].multibaseAddr[5];  // GR_TEXBASE_512
      cands[1] = m_tmus[tmu].multibaseAddr[3];
    } else if (maxDim == 256u) {
      cands[0] = m_tmus[tmu].multibaseAddr[3];  // GR_TEXBASE_256
      cands[1] = m_tmus[tmu].multibaseAddr[4];  // GR_TEXBASE_256_TO_1
    } else if (maxDim == 128u) {
      cands[0] = m_tmus[tmu].multibaseAddr[2];  // GR_TEXBASE_128
      cands[1] = m_tmus[tmu].multibaseAddr[4];
    } else if (maxDim == 64u) {
      cands[0] = m_tmus[tmu].multibaseAddr[1];  // GR_TEXBASE_64
      cands[1] = m_tmus[tmu].multibaseAddr[4];
    } else {
      cands[0] = m_tmus[tmu].multibaseAddr[0];  // GR_TEXBASE_32_TO_1
      cands[1] = m_tmus[tmu].multibaseAddr[4];
    }
    for (uint32_t addr : cands) {
      if (addr == kUnboundTexAddress) continue;
      auto it = texMap.find(addr);
      if (it == texMap.end()) continue;
      auto& src = it->second;
      if (lod >= src->largeLod && lod <= src->smallLod) {
        return {src, addr};
      }
    }
    return {};
  };

  MultibaseCacheKey cacheKey;
  cacheKey.largeLod = start;
  cacheKey.smallLod = end;
  cacheKey.aspect = aspect;
  cacheKey.format = format;
  cacheKey.evenOdd = evenOddMask;
  for (size_t i = 0; i < kMaxMultibaseLods; ++i) {
    cacheKey.levelAddr[i] = kUnboundTexAddress;
    cacheKey.levelHash[i] = 0u;
  }

  bool anyMatched = false;
  for (int32_t L = start; L <= end; ++L) {
    const uint32_t dstIdx = static_cast<uint32_t>(L - start);
    // Authentic Glide 2.x LOD parity: 256(0), 64(2), 16(4), 4(6), 1(8) are
    // EVEN (bit 0); 128(1), 32(3), 8(5), 2(7) are ODD (bit 1). When a TMU is
    // configured with GR_MIPMAPLEVELMASK_EVEN or _ODD (dual-TMU trilinear),
    // skip opposite-parity ranges so stale multibase addresses from earlier
    // draws are never blended into this composite chain.
    const uint32_t levelMask = (L & 1) ? 2u : 1u;
    if ((evenOddMask & levelMask) == 0u) {
      continue;
    }
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(L, aspect, lw, lh);
    const uint32_t maxDim = std::max(lw, lh);
    matched[dstIdx] = pickCandidate(maxDim, L);
    if (matched[dstIdx].src) {
      anyMatched = true;
      cacheKey.levelAddr[dstIdx] = matched[dstIdx].addr;
      uint64_t h = matched[dstIdx].src->rawDataHash;
      if (matched[dstIdx].src->isPaletted || matched[dstIdx].src->isNcc) {
        h ^= GetActiveTableHash_Locked(tableState, *matched[dstIdx].src) *
             Hash::kGoldenRatio64;
      }
      cacheKey.levelHash[dstIdx] = h;
    }
  }

  if (!anyMatched) return startAddress;

  // O(1) composite cache lookup: avoids per-draw pixel copies, hashing, and
  // redundant GPU texture uploads when the same multibase combination is reused
  // across frames (e.g. Powerslide's ~73 split-mip textures per frame).
  auto& mbCache = m_tmus[tmu].multibaseCache;
  auto cacheIt = mbCache.find(cacheKey);
  if (cacheIt != mbCache.end()) {
    const uint32_t cachedAddr = cacheIt->second;
    auto existingIt = texMap.find(cachedAddr);
    if (existingIt != texMap.end() && existingIt->second) {
      if (!existingIt->second->uploadedToBackendPerTmu[tmu]) {
        if (auto* b = BackendManager::GetInstance().GetBackend()) {
          TelemetryManager::GetInstance().RecordTexUpload(
              CalcSwizzledUploadBytes(*existingIt->second));
          b->UploadTexture(tmu, cachedAddr, *existingIt->second);
          existingIt->second->uploadedToBackend = true;
          existingIt->second->uploadedToBackendPerTmu[tmu] = true;
        }
      }
      return cachedAddr;
    }
    mbCache.erase(cacheIt);
  }

  // Evict oldest composite slot when cache reaches capacity.
  while (mbCache.size() >= kMaxMultibaseCacheEntries &&
         !m_tmus[tmu].multibaseCacheOrder.empty()) {
    const MultibaseCacheKey oldestKey = m_tmus[tmu].multibaseCacheOrder.front();
    m_tmus[tmu].multibaseCacheOrder.pop_front();
    auto evIt = mbCache.find(oldestKey);
    if (evIt != mbCache.end()) {
      texMap.erase(evIt->second);
      mbCache.erase(evIt);
    }
  }

  // Allocate a unique synthetic composite address in [kMultibaseCompositeBase,
  // kUnboundTexAddress) partitioned per TMU.
  uint32_t compositeAddr =
      kMultibaseCompositeBase + (tmu << 16u) + m_tmus[tmu].nextMultibaseSlot;
  m_tmus[tmu].nextMultibaseSlot = (m_tmus[tmu].nextMultibaseSlot + 1u) & 0xFFFFu;

  auto comp = std::make_shared<VirtualTexture>();
  comp->startAddress = compositeAddr;
  comp->format = format;
  comp->aspectRatio = aspect;
  comp->largeLod = start;
  comp->smallLod = end;
  comp->declaredLargeLod = start;
  ComputeLodDimensions(start, aspect, comp->baseWidth, comp->baseHeight);
  comp->swizzledMipLevels.resize(numLevels);

  bool levelPresent[kMaxMultibaseLods]{};
  uint32_t levelW[kMaxMultibaseLods]{};
  uint32_t levelH[kMaxMultibaseLods]{};

  for (int32_t L = start; L <= end; ++L) {
    const uint32_t dstIdx = static_cast<uint32_t>(L - start);
    ComputeLodDimensions(L, aspect, levelW[dstIdx], levelH[dstIdx]);
    auto& src = matched[dstIdx].src;
    if (!src) continue;
    EnsureTextureReady_Locked(tmu, src, false);
    if (src->swizzledMipLevels.empty() &&
        (src->sharedRawPayload != nullptr ||
         !src->rawCompressedMipLevels.empty())) {
      if (src.use_count() > 1) {
        src = std::make_shared<VirtualTexture>(*src);
      }
      EnsureCompressedSwizzled_Locked(*src);
    }
    const uint32_t srcIdx = static_cast<uint32_t>(L - src->largeLod);
    const size_t expectedPx =
        static_cast<size_t>(levelW[dstIdx]) * levelH[dstIdx];
    if (srcIdx < src->swizzledMipLevels.size() &&
        src->swizzledMipLevels[srcIdx].size() == expectedPx) {
      comp->swizzledMipLevels[dstIdx] = src->swizzledMipLevels[srcIdx];
      levelPresent[dstIdx] = true;
    }
  }

  // Fill any unselected (even/odd split) or missing mip levels cleanly from the
  // nearest present level in the same composite chain so GPU mip samplers never
  // read zeroed or stale textures.
  for (uint32_t dstIdx = 1u; dstIdx < numLevels; ++dstIdx) {
    if (levelPresent[dstIdx] || !levelPresent[dstIdx - 1u]) continue;
    const uint32_t srcW = levelW[dstIdx - 1u];
    const uint32_t srcH = levelH[dstIdx - 1u];
    const uint32_t dstW = levelW[dstIdx];
    const uint32_t dstH = levelH[dstIdx];
    const auto& srcPx = comp->swizzledMipLevels[dstIdx - 1u];
    auto& dstPx = comp->swizzledMipLevels[dstIdx];
    dstPx.resize(static_cast<size_t>(dstW) * dstH);
    for (uint32_t y = 0; y < dstH; ++y) {
      const uint32_t sy0 = std::min(y * 2u, srcH - 1u);
      const uint32_t sy1 = std::min(sy0 + 1u, srcH - 1u);
      for (uint32_t x = 0; x < dstW; ++x) {
        const uint32_t sx0 = std::min(x * 2u, srcW - 1u);
        const uint32_t sx1 = std::min(sx0 + 1u, srcW - 1u);
        const uint32_t p00 = srcPx[sy0 * srcW + sx0];
        const uint32_t p10 = srcPx[sy0 * srcW + sx1];
        const uint32_t p01 = srcPx[sy1 * srcW + sx0];
        const uint32_t p11 = srcPx[sy1 * srcW + sx1];
        const uint32_t a = (((p00 >> 24) & 0xFFu) + ((p10 >> 24) & 0xFFu) +
                            ((p01 >> 24) & 0xFFu) + ((p11 >> 24) & 0xFFu) +
                            2u) >>
                           2;
        const uint32_t r = (((p00 >> 16) & 0xFFu) + ((p10 >> 16) & 0xFFu) +
                            ((p01 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu) +
                            2u) >>
                           2;
        const uint32_t g = (((p00 >> 8) & 0xFFu) + ((p10 >> 8) & 0xFFu) +
                            ((p01 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu) + 2u) >>
                           2;
        const uint32_t b =
            ((p00 & 0xFFu) + (p10 & 0xFFu) + (p01 & 0xFFu) + (p11 & 0xFFu) +
             2u) >>
            2;
        dstPx[y * dstW + x] = (a << 24) | (r << 16) | (g << 8) | b;
      }
    }
    levelPresent[dstIdx] = true;
  }
  for (uint32_t i = numLevels; i >= 2u; --i) {
    const uint32_t dstIdx = i - 2u;
    if (levelPresent[dstIdx] || !levelPresent[dstIdx + 1u]) continue;
    const uint32_t srcW = levelW[dstIdx + 1u];
    const uint32_t srcH = levelH[dstIdx + 1u];
    const uint32_t dstW = levelW[dstIdx];
    const uint32_t dstH = levelH[dstIdx];
    const auto& srcPx = comp->swizzledMipLevels[dstIdx + 1u];
    auto& dstPx = comp->swizzledMipLevels[dstIdx];
    dstPx.resize(static_cast<size_t>(dstW) * dstH);
    for (uint32_t y = 0; y < dstH; ++y) {
      const uint32_t sy = std::min((y * srcH) / dstH, srcH - 1u);
      for (uint32_t x = 0; x < dstW; ++x) {
        const uint32_t sx = std::min((x * srcW) / dstW, srcW - 1u);
        dstPx[y * dstW + x] = srcPx[sy * srcW + sx];
      }
    }
    levelPresent[dstIdx] = true;
  }

  uint64_t compHash = Hash::kFnv1aOffsetBasis64;
  for (uint32_t dstIdx = 0u; dstIdx < numLevels; ++dstIdx) {
    const size_t expectedPx =
        static_cast<size_t>(levelW[dstIdx]) * levelH[dstIdx];
    if (comp->swizzledMipLevels[dstIdx].size() != expectedPx) {
      comp->swizzledMipLevels[dstIdx].resize(expectedPx, 0u);
    }
    compHash = FastHashBytes64(
        compHash,
        reinterpret_cast<const uint8_t*>(
            comp->swizzledMipLevels[dstIdx].data()),
        comp->swizzledMipLevels[dstIdx].size() * sizeof(uint32_t));
  }
  comp->rawDataHash = compHash;

  texMap[compositeAddr] = comp;
  mbCache.emplace(cacheKey, compositeAddr);
  m_tmus[tmu].multibaseCacheOrder.push_back(cacheKey);
  if (auto* b = BackendManager::GetInstance().GetBackend()) {
    TelemetryManager::GetInstance().RecordTexUpload(
        CalcSwizzledUploadBytes(*comp));
    b->UploadTexture(tmu, compositeAddr, *comp);
    comp->uploadedToBackend = true;
    comp->uploadedToBackendPerTmu[tmu] = true;
  }
  return compositeAddr;
}

VirtualTexture* TextureManager::GetTexture(uint32_t tmu,
                                           uint32_t startAddress) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return nullptr;
  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it == m_tmus[storeTmu].textures.end()) return nullptr;
  if (it->second->isPaletted || it->second->isNcc ||
      (it->second->swizzledMipLevels.empty() &&
       (it->second->sharedRawPayload != nullptr ||
        !it->second->rawUncompressedMipLevels.empty()))) {
    EnsureTextureReady_Locked(tmu, it->second, false);
  }
  if (it->second->swizzledMipLevels.empty() &&
      (it->second->sharedRawPayload != nullptr ||
       !it->second->rawCompressedMipLevels.empty())) {
    if (it->second.use_count() > 1) {
      it->second = std::make_shared<VirtualTexture>(*it->second);
    }
    EnsureCompressedSwizzled_Locked(*it->second);
  }
  return it->second.get();
}

std::shared_ptr<const VirtualTexture> TextureManager::GetTextureSnapshot(
    uint32_t tmu, uint32_t startAddress) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || startAddress == kUnboundTexAddress) return nullptr;
  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it == m_tmus[storeTmu].textures.end()) return nullptr;
  if (it->second->isPaletted || it->second->isNcc ||
      (it->second->swizzledMipLevels.empty() &&
       (it->second->sharedRawPayload != nullptr ||
        !it->second->rawUncompressedMipLevels.empty()))) {
    EnsureTextureReady_Locked(tmu, it->second, false);
  }
  if (it->second->swizzledMipLevels.empty() &&
      (it->second->sharedRawPayload != nullptr ||
       !it->second->rawCompressedMipLevels.empty())) {
    if (it->second.use_count() > 1) {
      it->second = std::make_shared<VirtualTexture>(*it->second);
    }
    EnsureCompressedSwizzled_Locked(*it->second);
  }
  return it->second;
}

void TextureManager::PrepareTextureForBind(uint32_t tmu,
                                           uint32_t startAddress) {
  GLIDE_CPU_SCOPE(CpuBucket::Tex);
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2) return;
  m_tmus[tmu].boundAddress = startAddress;
  if (startAddress == kUnboundTexAddress) return;
  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it != m_tmus[storeTmu].textures.end()) {
    if (it->second->isPaletted || it->second->isNcc) {
      // Defer palette/NCC swizzle and backend upload until the next draw call
      // (SyncBoundTextures). Games like Unreal (GlideDrv.dll) call
      // grTexSource() *before* grTexDownloadTable() for the texture's palette;
      // eagerly uploading here would reswizzle with the *previous* texture's
      // palette and pollute the backend texture cache.
      m_tmuTableDirty[tmu].store(true, std::memory_order_release);
      EntryCommon::g_anyTmuTableDirty.store(true, std::memory_order_release);
      return;
    }
    EnsureTextureReady_Locked(tmu, it->second, true);
  }
}

void TextureManager::SyncBoundTextures() {
  GLIDE_CPU_SCOPE(CpuBucket::Tex);
  std::lock_guard<std::mutex> lock(m_mutex);
  EntryCommon::g_anyTmuTableDirty.store(false, std::memory_order_release);
  for (uint32_t tmu = 0; tmu < 2; ++tmu) {
    if (!m_tmuTableDirty[tmu].exchange(false, std::memory_order_acq_rel)) {
      continue;
    }
    const uint32_t addr = m_tmus[tmu].boundAddress;
    if (addr == kUnboundTexAddress) continue;
    const uint32_t storeTmu = StorageTmu_Locked(tmu);
    auto it = m_tmus[storeTmu].textures.find(addr);
    if (it != m_tmus[storeTmu].textures.end()) {
      EnsureTextureReady_Locked(tmu, it->second, true);
    }
  }
}

void TextureManager::ClearTextures() {
  std::lock_guard<std::mutex> lock(m_mutex);
  EntryCommon::g_anyTmuTableDirty.store(false, std::memory_order_release);
  ClearRawMipCache_Locked();
  for (int i = 0; i < 2; ++i) {
    m_tmus[i].allocatedBytes = 0;
    m_tmus[i].textures.clear();
    m_tmus[i].boundAddress = kUnboundTexAddress;
    for (int r = 0; r < 8; ++r) {
      m_tmus[i].multibaseAddr[r] = kUnboundTexAddress;
    }
    m_tmus[i].lastTexSource = {};
    m_tmus[i].multibaseCache.clear();
    m_tmus[i].multibaseCacheOrder.clear();
    m_tmus[i].nextMultibaseSlot = 0;
    m_tmuTableDirty[i].store(false, std::memory_order_release);
    m_tmuMultibaseDirty[i].store(false, std::memory_order_release);
    m_tmuLodRange[i].store(0u, std::memory_order_release);
  }
  GLIDE_LOG(INFO, "TextureManager",
            "Cleared Virtual TMU texture pools (palette & NCC tables "
            "preserved).");
}

void TextureManager::InvalidateBackendUploads() {
  std::lock_guard<std::mutex> lock(m_mutex);
  for (int i = 0; i < 2; ++i) {
    for (auto& kv : m_tmus[i].textures) {
      if (kv.second) {
        kv.second->uploadedToBackend = false;
        kv.second->uploadedToBackendPerTmu[0] = false;
        kv.second->uploadedToBackendPerTmu[1] = false;
      }
    }
  }
}

void TextureManager::Reset() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_umaEnabled.store(false, std::memory_order_release);
  EntryCommon::g_anyTmuTableDirty.store(false, std::memory_order_release);
  m_skippedCpuDecodeCount.store(0, std::memory_order_relaxed);
  ClearRawMipCache_Locked();
  for (int i = 0; i < 2; ++i) {
    m_tmus[i].allocatedBytes = 0;
    m_tmus[i].textures.clear();
    m_tmus[i].paletteTableLoaded = false;
    m_tmus[i].paletteHash = 0;
    std::memset(m_tmus[i].paletteTable, 0, sizeof(m_tmus[i].paletteTable));
    std::memset(m_tmus[i].nccTables, 0, sizeof(m_tmus[i].nccTables));
    m_tmus[i].nccTablesLoaded[0] = false;
    m_tmus[i].nccTablesLoaded[1] = false;
    m_tmus[i].nccHashes[0] = 0;
    m_tmus[i].nccHashes[1] = 0;
    m_tmus[i].activeNccTable = 0;
    m_tmus[i].boundAddress = 0xFFFFFFFFu;
    m_tmus[i].multibaseEnabled = false;
    for (int r = 0; r < 8; ++r) {
      m_tmus[i].multibaseAddr[r] = 0xFFFFFFFFu;
    }
    m_tmus[i].lastTexSource = {};
    m_tmus[i].multibaseCache.clear();
    m_tmus[i].multibaseCacheOrder.clear();
    m_tmus[i].nextMultibaseSlot = 0;
    m_tmuTableDirty[i].store(false, std::memory_order_release);
    m_tmuMultibaseDirty[i].store(false, std::memory_order_release);
    m_tmuLodRange[i].store(0u, std::memory_order_release);
  }
  GLIDE_LOG(INFO, "TextureManager",
            "Purged and reset all Virtual TMU state pools.");
}

bool TextureManager::CommitRenderedTexture(
    uint32_t tmu, uint32_t startAddress, int32_t thisLod, int32_t largeLod,
    uint32_t aspect, uint32_t format,
    const std::vector<uint32_t>& canonicalArgb) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || aspect > 6) return false;
  auto model = EmulationRegistry::GetInstance().GetConfig().model;
  const int32_t minValidLod = (model >= CardModel::Voodoo3) ? -3 : 0;
  if (thisLod < minValidLod || thisLod > 8 || largeLod < minValidLod ||
      largeLod > 8 || thisLod < largeLod) {
    return false;
  }

  uint32_t w = 1, h = 1;
  ComputeLodDimensions(thisLod, aspect, w, h);
  if (canonicalArgb.size() != static_cast<size_t>(w) * h) {
    return false;
  }

  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  std::shared_ptr<VirtualTexture> existingToMerge;
  int32_t newLarge = thisLod;
  int32_t newSmall = thisLod;

  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it != m_tmus[storeTmu].textures.end()) {
    const auto& existing = it->second;
    if (existing->format == format && existing->aspectRatio == aspect &&
        (existing->declaredLargeLod == largeLod ||
         existing->largeLod == largeLod)) {
      existingToMerge = existing;
      newLarge = std::min(existing->largeLod, thisLod);
      newSmall = std::max(existing->smallLod, thisLod);
    }
  }

  const uint32_t newBytes =
      CalculateMemoryRequired(newLarge, newSmall, aspect, format);
  OverlapScanResult overlapResult;
  CollectOverlappingTextures_Locked(m_tmus[storeTmu].textures, startAddress,
                                    newBytes, kUnboundTexAddress,
                                    overlapResult);

  const uint64_t currentUsed = m_tmus[storeTmu].allocatedBytes;
  const uint64_t usedAfterEvict =
      (currentUsed >= overlapResult.evictedBytes)
          ? (currentUsed - overlapResult.evictedBytes)
          : 0ULL;

  auto tex = std::make_shared<VirtualTexture>();
  tex->startAddress = startAddress;
  tex->format = format;
  tex->aspectRatio = aspect;
  tex->largeLod = newLarge;
  tex->smallLod = newSmall;
  tex->declaredLargeLod = largeLod;
  tex->allocatedByteSize = newBytes;
  tex->isPaletted = false;
  tex->isNcc = false;
  tex->rawDataHash = 0;
  tex->swizzledWithTable = true;
  ComputeLodDimensions(newLarge, aspect, tex->baseWidth, tex->baseHeight);

  const uint32_t numLevels = static_cast<uint32_t>(newSmall - newLarge + 1);
  tex->swizzledMipLevels.resize(numLevels);
  if (existingToMerge) {
    if (existingToMerge->sharedRawPayload != nullptr) {
      if (existingToMerge.use_count() > 1) {
        existingToMerge = std::make_shared<VirtualTexture>(*existingToMerge);
      }
      MaterializeRawMipLevels_Locked(*existingToMerge);
    }
    if (existingToMerge->swizzledMipLevels.empty()) {
      if (!existingToMerge->rawCompressedMipLevels.empty()) {
        if (existingToMerge.use_count() > 1) {
          existingToMerge = std::make_shared<VirtualTexture>(*existingToMerge);
        }
        EnsureCompressedSwizzled_Locked(*existingToMerge);
      } else {
        EnsureTextureReady_Locked(tmu, existingToMerge, false);
      }
    }
    for (int32_t L = existingToMerge->largeLod; L <= existingToMerge->smallLod;
         ++L) {
      const uint32_t oldIdx =
          static_cast<uint32_t>(L - existingToMerge->largeLod);
      const uint32_t newIdx = static_cast<uint32_t>(L - newLarge);
      if (oldIdx < existingToMerge->swizzledMipLevels.size()) {
        tex->swizzledMipLevels[newIdx] =
            existingToMerge->swizzledMipLevels[oldIdx];
      }
    }
  }
  tex->swizzledMipLevels[static_cast<uint32_t>(thisLod - newLarge)] =
      canonicalArgb;

  for (int32_t L = newLarge; L <= newSmall; ++L) {
    const uint32_t idx = static_cast<uint32_t>(L - newLarge);
    uint32_t lw = 1, lh = 1;
    ComputeLodDimensions(L, aspect, lw, lh);
    const size_t expected = static_cast<size_t>(lw) * lh;
    if (tex->swizzledMipLevels[idx].size() != expected) {
      tex->swizzledMipLevels[idx].resize(expected, 0xFF000000u);
    }
  }

  overlapResult.EraseFrom(m_tmus[storeTmu].textures);
  m_tmus[storeTmu].allocatedBytes =
      static_cast<uint32_t>(usedAfterEvict + newBytes);
  m_tmus[storeTmu].textures[startAddress] = tex;

  tex->uploadedToBackend = false;
  tex->uploadedToBackendPerTmu[0] = false;
  tex->uploadedToBackendPerTmu[1] = false;
  if (auto* b = BackendManager::GetInstance().GetBackend()) {
    TelemetryManager::GetInstance().RecordTexUpload(
        CalcSwizzledUploadBytes(*tex));
    b->UploadTexture(tmu, startAddress, *tex);
    tex->uploadedToBackend = true;
    tex->uploadedToBackendPerTmu[tmu] = true;
  }
  return true;
}

bool TextureManager::CommitGpuRenderedTexture(
    uint32_t tmu, uint32_t startAddress, int32_t thisLod, int32_t largeLod,
    uint32_t aspect, uint32_t format, uint32_t copyWidth, uint32_t copyHeight,
    uint32_t origin) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2 || aspect > 6 || copyWidth == 0 || copyHeight == 0) return false;
  auto* backend = BackendManager::GetInstance().GetBackend();
  if (!backend) return false;

  auto model = EmulationRegistry::GetInstance().GetConfig().model;
  const int32_t minValidLod = (model >= CardModel::Voodoo3) ? -3 : 0;
  if (thisLod < minValidLod || thisLod > 8 || largeLod < minValidLod ||
      largeLod > 8 || thisLod < largeLod) {
    return false;
  }

  const uint32_t storeTmu = StorageTmu_Locked(tmu);
  const bool umaActive = m_umaEnabled.load(std::memory_order_acquire);
  std::shared_ptr<VirtualTexture> existingToMerge;
  int32_t newLarge = thisLod;
  int32_t newSmall = thisLod;

  auto it = m_tmus[storeTmu].textures.find(startAddress);
  if (it != m_tmus[storeTmu].textures.end()) {
    const auto& existing = it->second;
    if (existing->format == format && existing->aspectRatio == aspect &&
        (existing->declaredLargeLod == largeLod ||
         existing->largeLod == largeLod)) {
      if (thisLod < existing->largeLod) {
        // Growing the base mip level requires preserving smaller mips; fall
        // back to CPU merge path for this rare transition.
        return false;
      }
      existingToMerge = existing;
      newLarge = std::min(existing->largeLod, thisLod);
      newSmall = std::max(existing->smallLod, thisLod);
    }
  }

  uint32_t baseW = 1, baseH = 1;
  ComputeLodDimensions(newLarge, aspect, baseW, baseH);
  const uint32_t totalMipLevels = static_cast<uint32_t>(newSmall - newLarge + 1);
  const uint32_t mipLevel = static_cast<uint32_t>(thisLod - newLarge);

  if (!backend->CommitGpuTextureBuffer(tmu, startAddress, baseW, baseH,
                                       mipLevel, totalMipLevels, copyWidth,
                                       copyHeight, origin)) {
    return false;
  }
  bool otherTmuCommitted = false;
  if (umaActive) {
    otherTmuCommitted = backend->CommitGpuTextureBuffer(
        1u - tmu, startAddress, baseW, baseH, mipLevel, totalMipLevels,
        copyWidth, copyHeight, origin);
  }

  // O(1) steady-state fast path when re-rendering to the exact same RTT target
  // (zero heap allocation, zero overlap scan).
  if (existingToMerge && existingToMerge->largeLod == newLarge &&
      existingToMerge->smallLod == newSmall &&
      existingToMerge->declaredLargeLod == largeLod &&
      existingToMerge->baseWidth == baseW &&
      existingToMerge->baseHeight == baseH &&
      existingToMerge->swizzledMipLevels.empty() &&
      existingToMerge->rawCompressedMipLevels.empty() &&
      existingToMerge->rawUncompressedMipLevels.empty() &&
      !existingToMerge->sharedRawPayload) {
    existingToMerge->rawDataHash = 0;
    existingToMerge->uploadedToBackend = true;
    existingToMerge->uploadedToBackendPerTmu[tmu] = true;
    if (otherTmuCommitted) {
      existingToMerge->uploadedToBackendPerTmu[1u - tmu] = true;
    }
    return true;
  }

  const uint32_t newBytes =
      CalculateMemoryRequired(newLarge, newSmall, aspect, format);
  OverlapScanResult overlapResult;
  CollectOverlappingTextures_Locked(m_tmus[storeTmu].textures, startAddress,
                                    newBytes, kUnboundTexAddress,
                                    overlapResult);

  const uint64_t currentUsed = m_tmus[storeTmu].allocatedBytes;
  const uint64_t usedAfterEvict =
      (currentUsed >= overlapResult.evictedBytes)
          ? (currentUsed - overlapResult.evictedBytes)
          : 0ULL;

  auto tex = std::make_shared<VirtualTexture>();
  tex->startAddress = startAddress;
  tex->format = format;
  tex->aspectRatio = aspect;
  tex->largeLod = newLarge;
  tex->smallLod = newSmall;
  tex->declaredLargeLod = largeLod;
  tex->allocatedByteSize = newBytes;
  tex->baseWidth = baseW;
  tex->baseHeight = baseH;
  tex->isPaletted = false;
  tex->isNcc = false;
  tex->rawDataHash = 0;
  tex->swizzledWithTable = true;
  tex->uploadedToBackend = true;
  tex->uploadedToBackendPerTmu[0] = (tmu == 0) || otherTmuCommitted;
  tex->uploadedToBackendPerTmu[1] = (tmu == 1) || otherTmuCommitted;

  overlapResult.EraseFrom(m_tmus[storeTmu].textures);
  m_tmus[storeTmu].allocatedBytes =
      static_cast<uint32_t>(usedAfterEvict + newBytes);
  m_tmus[storeTmu].textures[startAddress] = std::move(tex);
  return true;
}

}  // namespace GlideWrapper
