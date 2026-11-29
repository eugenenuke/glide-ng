#include "core/SimdKernels.h"

#include <algorithm>
#include <cstring>

#include "core/GlideConstants.h"
#include "core/HashUtils.h"
#include "core/SimdDispatch.h"

namespace GlideWrapper {

namespace {

void ResolveSsaa2x2RowScalar(const uint32_t* srcRow0, const uint32_t* srcRow1,
                             uint32_t* dstRow, uint32_t dstW) {
  for (uint32_t x = 0; x < dstW; ++x) {
    const uint32_t p00 = srcRow0[2u * x];
    const uint32_t p10 = srcRow0[2u * x + 1u];
    const uint32_t p01 = srcRow1[2u * x];
    const uint32_t p11 = srcRow1[2u * x + 1u];
    const uint32_t a = (((p00 >> 24) & 0xFFu) + ((p10 >> 24) & 0xFFu) +
                        ((p01 >> 24) & 0xFFu) + ((p11 >> 24) & 0xFFu)) >>
                       2;
    const uint32_t r = (((p00 >> 16) & 0xFFu) + ((p10 >> 16) & 0xFFu) +
                        ((p01 >> 16) & 0xFFu) + ((p11 >> 16) & 0xFFu)) >>
                       2;
    const uint32_t g = (((p00 >> 8) & 0xFFu) + ((p10 >> 8) & 0xFFu) +
                        ((p01 >> 8) & 0xFFu) + ((p11 >> 8) & 0xFFu)) >>
                       2;
    const uint32_t b =
        ((p00 & 0xFFu) + (p10 & 0xFFu) + (p01 & 0xFFu) + (p11 & 0xFFu)) >> 2;
    dstRow[x] = (a << 24) | (r << 16) | (g << 8) | b;
  }
}

void ApplyGammaLutScalar(uint32_t* pixels, size_t count,
                         const uint8_t lutR[256], const uint8_t lutG[256],
                         const uint8_t lutB[256]) {
  for (size_t i = 0; i < count; ++i) {
    const uint32_t p = pixels[i];
    pixels[i] = (p & 0xFF000000u) |
                (static_cast<uint32_t>(lutR[(p >> 16) & 0xFFu]) << 16) |
                (static_cast<uint32_t>(lutG[(p >> 8) & 0xFFu]) << 8) |
                static_cast<uint32_t>(lutB[p & 0xFFu]);
  }
}

void ClearColorMaskedScalar(uint32_t* dst, size_t count,
                            uint32_t maskedClearWord, uint32_t keepMask) {
  if (keepMask == 0u) {
    std::fill_n(dst, count, maskedClearWord);
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    dst[i] = (dst[i] & keepMask) | maskedClearWord;
  }
}

void ClearColorTBufferRowScalar(uint32_t* row, uint32_t x0, uint32_t x1,
                                uint32_t clearWord, uint32_t keepMask,
                                uint32_t maskedClearWord,
                                uint32_t rowParityMask) {
  if (rowParityMask == 0u || x0 >= x1) return;
  if (rowParityMask == 3u) {
    ClearColorMaskedScalar(row + x0, x1 - x0,
                           (keepMask == 0u) ? clearWord : maskedClearWord,
                           keepMask);
    return;
  }
  const uint32_t targetParity = (rowParityMask == 1u) ? 0u : 1u;
  uint32_t x = x0;
  if ((x & 1u) != targetParity) ++x;
  if (keepMask == 0u) {
    for (; x < x1; x += 2u) {
      row[x] = clearWord;
    }
  } else {
    for (; x < x1; x += 2u) {
      row[x] = (row[x] & keepMask) | maskedClearWord;
    }
  }
}

void ClearDepthTBufferRowScalar(float* row, uint32_t x0, uint32_t x1,
                                float zVal, uint32_t rowParityMask) {
  if (rowParityMask == 0u || x0 >= x1) return;
  if (rowParityMask == 3u) {
    std::fill_n(row + x0, x1 - x0, zVal);
    return;
  }
  const uint32_t targetParity = (rowParityMask == 1u) ? 0u : 1u;
  uint32_t x = x0;
  if ((x & 1u) != targetParity) ++x;
  for (; x < x1; x += 2u) {
    row[x] = zVal;
  }
}

void ClearStencilMaskedScalar(uint8_t* dst, size_t count,
                              uint8_t maskedClearVal, uint8_t keepMask) {
  if (keepMask == 0u) {
    std::fill_n(dst, count, maskedClearVal);
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    dst[i] = static_cast<uint8_t>((dst[i] & keepMask) | maskedClearVal);
  }
}

void ClearStencilTBufferRowScalar(uint8_t* row, uint32_t x0, uint32_t x1,
                                  uint8_t clearVal, uint8_t maskedClearVal,
                                  uint8_t keepMask, uint32_t rowParityMask) {
  if (rowParityMask == 0u || x0 >= x1) return;
  if (rowParityMask == 3u) {
    ClearStencilMaskedScalar(row + x0, x1 - x0,
                             (keepMask == 0u) ? clearVal : maskedClearVal,
                             keepMask);
    return;
  }
  const uint32_t targetParity = (rowParityMask == 1u) ? 0u : 1u;
  uint32_t x = x0;
  if ((x & 1u) != targetParity) ++x;
  if (keepMask == 0u) {
    for (; x < x1; x += 2u) {
      row[x] = clearVal;
    }
  } else {
    for (; x < x1; x += 2u) {
      row[x] = static_cast<uint8_t>((row[x] & keepMask) | maskedClearVal);
    }
  }
}

void ConvertRgb565ToBgra32Scalar(const uint16_t* src, uint32_t* dst,
                                 size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const uint16_t c16 = src[i];
    const uint32_t r = kExpand5[(c16 >> 11) & 0x1Fu];
    const uint32_t g = kExpand6[(c16 >> 5) & 0x3Fu];
    const uint32_t b = kExpand5[c16 & 0x1Fu];
    dst[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
  }
}

void ConvertArgb1555ToBgra32Scalar(const uint16_t* src, uint32_t* dst,
                                   size_t count, bool preserveAlpha) {
  for (size_t i = 0; i < count; ++i) {
    const uint16_t c16 = src[i];
    const uint32_t r = kExpand5[(c16 >> 10) & 0x1Fu];
    const uint32_t g = kExpand5[(c16 >> 5) & 0x1Fu];
    const uint32_t b = kExpand5[c16 & 0x1Fu];
    const uint32_t a =
        preserveAlpha ? ((c16 & 0x8000u) ? 0xFF000000u : 0u) : 0xFF000000u;
    dst[i] = a | (r << 16) | (g << 8) | b;
  }
}

void ConvertArgb4444ToBgra32Scalar(const uint16_t* src, uint32_t* dst,
                                   size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const uint16_t val = src[i];
    const uint32_t a = ((val >> 12) & 0xFu) * 17u;
    const uint32_t r = ((val >> 8) & 0xFu) * 17u;
    const uint32_t g = ((val >> 4) & 0xFu) * 17u;
    const uint32_t b = (val & 0xFu) * 17u;
    dst[i] = (a << 24) | (r << 16) | (g << 8) | b;
  }
}

void ConvertBgra32ToRgb565Scalar(const uint32_t* src, uint16_t* dst,
                                 size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const uint32_t pWord = src[i];
    const uint32_t rVal = (pWord >> 16) & 0xFFu;
    const uint32_t gVal = (pWord >> 8) & 0xFFu;
    const uint32_t bVal = pWord & 0xFFu;
    const uint16_t r = static_cast<uint16_t>((rVal * 31u + 127u) / 255u);
    const uint16_t g = static_cast<uint16_t>((gVal * 63u + 127u) / 255u);
    const uint16_t b = static_cast<uint16_t>((bVal * 31u + 127u) / 255u);
    dst[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
  }
}

void DecodeP8ToBgra32Scalar(const uint8_t* src, const uint32_t palette[256],
                            uint32_t* dst, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    dst[i] = palette[src[i]];
  }
}

void SwapRB32Scalar(const uint32_t* src, uint32_t* dst, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const uint32_t p = src[i];
    dst[i] = (p & 0xFF00FF00u) | ((p & 0xFFu) << 16) | ((p >> 16) & 0xFFu);
  }
}

uint64_t HashBytes64Scalar(uint64_t seed, const uint8_t* data, size_t len) {
  if (data == nullptr || len < Hash::kSimdHashStripeBytes) {
    return Hash::MixBytes64(seed, data, data ? len : 0u);
  }
  uint64_t acc[16];
  Hash::InitSimdHashAccumulators(seed, acc);
  size_t i = 0;
  for (; i + Hash::kSimdHashStripeBytes <= len;
       i += Hash::kSimdHashStripeBytes) {
    uint64_t v[16];
    std::memcpy(v, data + i, Hash::kSimdHashStripeBytes);
    for (size_t k = 0; k < 16u; ++k) {
      const uint64_t prime = ((k & 4u) == 0u)
                                 ? static_cast<uint64_t>(Hash::kSimdHashPrime1)
                                 : static_cast<uint64_t>(Hash::kSimdHashPrime2);
      const uint64_t x = acc[k] ^ v[k];
      acc[k] = static_cast<uint64_t>(static_cast<uint32_t>(x)) * prime +
               (x >> 32);
    }
  }
  return Hash::FoldSimdHashAccumulators(seed, acc, len, data + i, len - i);
}

template <typename T>
bool FindDirtySpanScalar(const T* row, uint32_t count, T sentinel,
                         uint32_t& outMinX, uint32_t& outMaxX) {
  if (!row || count == 0u) return false;
  if (row[0] != sentinel && row[count - 1u] != sentinel) {
    outMinX = 0u;
    outMaxX = count - 1u;
    return true;
  }
  uint32_t first = 0u;
  while (first < count && row[first] == sentinel) {
    ++first;
  }
  if (first == count) return false;
  uint32_t last = count - 1u;
  while (last > first && row[last] == sentinel) {
    --last;
  }
  outMinX = first;
  outMaxX = last;
  return true;
}

bool FindDirtySpan16Scalar(const uint16_t* row, uint32_t count,
                           uint16_t sentinel, uint32_t& outMinX,
                           uint32_t& outMaxX) {
  return FindDirtySpanScalar(row, count, sentinel, outMinX, outMaxX);
}

bool FindDirtySpan32Scalar(const uint32_t* row, uint32_t count,
                           uint32_t sentinel, uint32_t& outMinX,
                           uint32_t& outMaxX) {
  return FindDirtySpanScalar(row, count, sentinel, outMinX, outMaxX);
}

void ConvertDepthToAux16Float32Scalar(const float* src, uint16_t* dst,
                                      size_t count, uint32_t depthMode,
                                      float depthNear, float depthFar) {
  if (!src || !dst || count == 0u) return;
  const float depthSpan = depthFar - depthNear;
  const bool useW = (depthMode == 2u || depthMode == 4u) && (depthSpan > 1e-6f);
  if (useW) {
    for (size_t i = 0; i < count; ++i) {
      const float norm = src[i];
      if (!(norm > 0.0f)) {
        dst[i] = 0u;
      } else if (norm >= 1.0f) {
        dst[i] = 0xFFFFu;
      } else {
        const float w = depthNear + norm * depthSpan;
        if (w <= 1.0f) {
          dst[i] = 0u;
        } else if (w >= 65528.0f) {
          dst[i] = 0xFFFFu;
        } else {
          uint32_t bits = 0u;
          std::memcpy(&bits, &w, sizeof(bits));
          const uint32_t exp = ((bits >> 23u) & 0xFFu) - 127u;
          uint32_t mant = ((bits & 0x7FFFFFu) + 0x400u) >> 11u;
          if (mant > 0xFFFu) mant = 0xFFFu;
          dst[i] = static_cast<uint16_t>((exp << 12u) | mant);
        }
      }
    }
  } else {
    for (size_t i = 0; i < count; ++i) {
      const float norm = src[i];
      if (!(norm > 0.0f)) {
        dst[i] = 0u;
      } else if (norm >= 1.0f) {
        dst[i] = 0xFFFFu;
      } else {
        dst[i] = static_cast<uint16_t>(norm * 65535.0f + 0.5f);
      }
    }
  }
}

template <typename CmpFn>
inline void RasterizeAuxDepthSpanLoop(uint16_t* dstRow, uint32_t xStart,
                                      uint32_t xEnd, float zStart, float dzDx,
                                      CmpFn&& cmp) {
  const uint32_t count = xEnd - xStart;
  for (uint32_t k = 0u; k < count; ++k) {
    float z = zStart + static_cast<float>(k) * dzDx;
    if (!(z > 0.0f)) {
      z = 0.0f;
    } else if (z > 65535.0f) {
      z = 65535.0f;
    }
    const uint16_t z16 = static_cast<uint16_t>(z + 0.5f);
    const uint16_t cur = dstRow[xStart + k];
    if (cmp(z16, cur)) {
      dstRow[xStart + k] = z16;
    }
  }
}

void RasterizeAuxDepthSpanZScalar(uint16_t* dstRow, uint32_t xStart,
                                  uint32_t xEnd, float zStart, float dzDx,
                                  uint32_t compareOp) {
  if (!dstRow || xStart >= xEnd || compareOp == 0u) return;
  switch (compareOp) {
    case 1u:  // GR_CMP_LESS
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a < b; });
      break;
    case 2u:  // GR_CMP_EQUAL
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a == b; });
      break;
    case 3u:  // GR_CMP_LEQUAL
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a <= b; });
      break;
    case 4u:  // GR_CMP_GREATER
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a > b; });
      break;
    case 5u:  // GR_CMP_NOTEQUAL
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a != b; });
      break;
    case 6u:  // GR_CMP_GEQUAL
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t a, uint16_t b) noexcept { return a >= b; });
      break;
    case 7u:  // GR_CMP_ALWAYS
      RasterizeAuxDepthSpanLoop(
          dstRow, xStart, xEnd, zStart, dzDx,
          [](uint16_t, uint16_t) noexcept { return true; });
      break;
    default:
      break;
  }
}

const SimdKernelTable kScalarKernels = {
    ResolveSsaa2x2RowScalar,     ApplyGammaLutScalar,
    ClearColorMaskedScalar,      ClearColorTBufferRowScalar,
    ClearDepthTBufferRowScalar,  ClearStencilMaskedScalar,
    ClearStencilTBufferRowScalar, ConvertRgb565ToBgra32Scalar,
    ConvertArgb1555ToBgra32Scalar, ConvertArgb4444ToBgra32Scalar,
    ConvertBgra32ToRgb565Scalar, DecodeP8ToBgra32Scalar,
    SwapRB32Scalar,              HashBytes64Scalar,
    FindDirtySpan16Scalar,       FindDirtySpan32Scalar,
    ConvertDepthToAux16Float32Scalar, RasterizeAuxDepthSpanZScalar,
};

}  // namespace

const SimdKernelTable& GetScalarKernelTable() { return kScalarKernels; }

const SimdKernelTable& GetSimdKernelsForLevel(SwSimdLevel level) {
  const SwSimdLevel eff = ResolveEffectiveSimdLevel(level, nullptr);
  switch (eff) {
    case SwSimdLevel::Avx512:
      return GetAvx512KernelTable();
    case SwSimdLevel::Avx2:
      return GetAvx2KernelTable();
    case SwSimdLevel::Scalar:
    case SwSimdLevel::Auto:
    default:
      return kScalarKernels;
  }
}

const SimdKernelTable& GetSimdKernels() {
  switch (GetActiveSimdLevel()) {
    case SwSimdLevel::Avx512:
      return GetAvx512KernelTable();
    case SwSimdLevel::Avx2:
      return GetAvx2KernelTable();
    case SwSimdLevel::Scalar:
    case SwSimdLevel::Auto:
    default:
      return kScalarKernels;
  }
}

}  // namespace GlideWrapper
