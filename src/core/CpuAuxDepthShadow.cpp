#include "core/CpuAuxDepthShadow.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "backends/GlideStateTracker.h"
#include "core/SimdKernels.h"

namespace GlideWrapper {

namespace {

inline bool CompareDepth16(uint16_t incoming, uint16_t current,
                           uint32_t compareOp) noexcept {
  switch (compareOp) {
    case 0u:
      return false;
    case 1u:
      return incoming < current;
    case 2u:
      return incoming == current;
    case 3u:
      return incoming <= current;
    case 4u:
      return incoming > current;
    case 5u:
      return incoming != current;
    case 6u:
      return incoming >= current;
    case 7u:
      return true;
    default:
      return false;
  }
}

}  // namespace

void CpuAuxDepthShadow::Resize(uint32_t width, uint32_t height,
                                 uint32_t minStridePixels) {
  const uint32_t targetStride = std::max(width, minStridePixels);
  const uint32_t allocRows = std::max(height + 64u, 1024u);
  const size_t requiredWords = static_cast<size_t>(targetStride) * allocRows;

  if (m_width == width && m_height == height &&
      m_stridePixels == targetStride && m_depth16.size() >= requiredWords) {
    return;
  }

  m_width = width;
  m_height = height;
  m_stridePixels = targetStride;
  m_depth16.assign(requiredWords, 0xFFFFu);
  m_pendingTris.clear();
  if (m_pendingTris.capacity() < 4096u) {
    m_pendingTris.reserve(4096u);
  }
  m_clearPending = false;
  m_clearVal16 = 0xFFFFu;
}

void CpuAuxDepthShadow::Reset() {
  m_pendingTris.clear();
  m_depth16.clear();
  m_depth16.shrink_to_fit();
  m_width = 0u;
  m_height = 0u;
  m_stridePixels = 0u;
  m_readsThisFrame = 0u;
  m_zeroReadStreak = 0u;
  m_activeDepthEncoding = 0u;
  m_armed = false;
  m_live = false;
  m_clearPending = false;
  m_clearVal16 = 0xFFFFu;
}

void CpuAuxDepthShadow::OnSwapBuffers() noexcept {
  if (m_readsThisFrame >= kArmReadThreshold) {
    m_armed = true;
    m_zeroReadStreak = 0u;
  } else if (m_readsThisFrame == 0u) {
    if (m_armed || m_live) {
      ++m_zeroReadStreak;
      if (m_zeroReadStreak >= kDisarmZeroReadFrames) {
        Reset();
      }
    }
  } else {
    m_zeroReadStreak = 0u;
  }
  m_readsThisFrame = 0u;
}

void CpuAuxDepthShadow::NoteAuxReadAccess() noexcept {
  ++m_readsThisFrame;
  if (m_readsThisFrame >= kArmReadThreshold) {
    m_armed = true;
    m_zeroReadStreak = 0u;
  }
}

void CpuAuxDepthShadow::OnDepthClear(uint16_t clearVal16, uint32_t guestWidth,
                                       uint32_t guestHeight, uint32_t clipMinX,
                                       uint32_t clipMinY, uint32_t clipMaxX,
                                       uint32_t clipMaxY, bool fullClip) {
  if (!m_armed && !m_live) return;
  if (m_armed && fullClip) {
    Resize(guestWidth, guestHeight, 1024u);
    m_live = true;
    Clear(clearVal16, 0u, 0u, guestWidth, guestHeight);
    return;
  }
  if (m_live) {
    if (guestWidth != m_width || guestHeight != m_height) {
      AbortFrame();
      return;
    }
    Clear(clearVal16, clipMinX, clipMinY, clipMaxX, clipMaxY);
  }
}

void CpuAuxDepthShadow::ActivateFromSnapshot(uint32_t guestWidth,
                                             uint32_t guestHeight,
                                             uint32_t srcStrideBytes,
                                             const uint16_t* srcData) {
  if (!srcData || guestWidth == 0u || guestHeight == 0u) return;
  Resize(guestWidth, guestHeight, 1024u);
  m_live = true;
  m_clearPending = false;
  m_activeDepthEncoding = 0u;
  m_pendingTris.clear();
  WriteRegion(0u, 0u, guestWidth, guestHeight, srcStrideBytes, srcData);
}

void CpuAuxDepthShadow::MaterializeClear_Locked() {
  if (!m_clearPending || m_width == 0u || m_height == 0u) {
    m_clearPending = false;
    return;
  }
  for (uint32_t y = 0u; y < m_height; ++y) {
    std::fill_n(m_depth16.data() + static_cast<size_t>(y) * m_stridePixels,
                m_width, m_clearVal16);
  }
  m_clearPending = false;
}

void CpuAuxDepthShadow::Clear(uint16_t clearVal16, uint32_t clipMinX,
                                uint32_t clipMinY, uint32_t clipMaxX,
                                uint32_t clipMaxY) {
  if (m_width == 0u || m_height == 0u || m_depth16.empty()) return;

  const uint32_t x0 = std::min(clipMinX, m_width);
  const uint32_t x1 = std::min(clipMaxX, m_width);
  const uint32_t y0 = std::min(clipMinY, m_height);
  const uint32_t y1 = std::min(clipMaxY, m_height);
  if (x0 >= x1 || y0 >= y1) return;

  if (x0 == 0u && y0 == 0u && x1 == m_width && y1 == m_height) {
    m_pendingTris.clear();
    m_activeDepthEncoding = 0u;
    m_clearPending = true;
    m_clearVal16 = clearVal16;
    return;
  }

  FlushPending();
  const uint32_t clearW = x1 - x0;
  for (uint32_t y = y0; y < y1; ++y) {
    std::fill_n(m_depth16.data() + static_cast<size_t>(y) * m_stridePixels + x0,
                clearW, clearVal16);
  }
}

void CpuAuxDepthShadow::WriteRegion(uint32_t dstX, uint32_t dstY,
                                      uint32_t width, uint32_t height,
                                      uint32_t srcStrideBytes,
                                      const uint16_t* srcData) {
  if (!srcData || width == 0u || height == 0u || dstX >= m_width ||
      dstY >= m_height || m_depth16.empty()) {
    return;
  }
  FlushPending();

  const uint32_t copyW = std::min(width, m_width - dstX);
  const uint32_t copyH = std::min(height, m_height - dstY);
  const auto* srcBytes = reinterpret_cast<const uint8_t*>(srcData);
  for (uint32_t y = 0u; y < copyH; ++y) {
    const auto* rowIn = reinterpret_cast<const uint16_t*>(
        srcBytes + static_cast<size_t>(y) * srcStrideBytes);
    uint16_t* rowOut =
        m_depth16.data() + static_cast<size_t>(dstY + y) * m_stridePixels +
        dstX;
    std::memcpy(rowOut, rowIn, static_cast<size_t>(copyW) * sizeof(uint16_t));
  }
}

void CpuAuxDepthShadow::WriteMaskedRegion(uint32_t dstX, uint32_t dstY,
                                            uint32_t width, uint32_t height,
                                            int32_t srcStrideBytes,
                                            const uint16_t* srcData,
                                            const uint16_t* refData) {
  if (!srcData || width == 0u || height == 0u || dstX >= m_width ||
      dstY >= m_height || m_depth16.empty()) {
    return;
  }
  if (!refData && srcStrideBytes >= 0) {
    WriteRegion(dstX, dstY, width, height,
                static_cast<uint32_t>(srcStrideBytes), srcData);
    return;
  }
  FlushPending();

  const uint32_t copyW = std::min(width, m_width - dstX);
  const uint32_t copyH = std::min(height, m_height - dstY);
  const auto* inBase = reinterpret_cast<const uint8_t*>(srcData);
  const auto* refBase = reinterpret_cast<const uint8_t*>(refData);
  for (uint32_t y = 0u; y < copyH; ++y) {
    const auto* rowIn = reinterpret_cast<const uint16_t*>(
        inBase + static_cast<std::ptrdiff_t>(y) * srcStrideBytes);
    const auto* rowRef =
        refBase ? reinterpret_cast<const uint16_t*>(
                      refBase + static_cast<std::ptrdiff_t>(y) * srcStrideBytes)
                : nullptr;
    uint16_t* rowOut =
        m_depth16.data() + static_cast<size_t>(dstY + y) * m_stridePixels +
        dstX;
    for (uint32_t x = 0u; x < copyW; ++x) {
      const uint16_t d16 = rowIn[x];
      if (rowRef && d16 == rowRef[x]) continue;
      rowOut[x] = d16;
    }
  }
}

void CpuAuxDepthShadow::EnqueueTriangle(
    const ModernVertex& a, const ModernVertex& b, const ModernVertex& c,
    uint32_t cullMode, uint32_t sstOrigin, uint32_t depthMode,
    uint32_t compareOp, int32_t biasLevel, float depthNear, float depthFar,
    uint32_t clipMinX, uint32_t clipMinY, uint32_t clipMaxX,
    uint32_t clipMaxY) {
  if (m_width == 0u || m_height == 0u || depthMode == 0u || compareOp == 0u) {
    return;
  }
  if (depthMode == 1u || depthMode == 2u) {
    if (m_activeDepthEncoding == 0u) {
      m_activeDepthEncoding = depthMode;
    } else if (m_activeDepthEncoding != depthMode) {
      AbortFrame();
      return;
    }
  }
  const uint32_t cx0 = std::min(clipMinX, m_width);
  const uint32_t cy0 = std::min(clipMinY, m_height);
  const uint32_t cx1 = std::min(clipMaxX, m_width);
  const uint32_t cy1 = std::min(clipMaxY, m_height);
  if (cx0 >= cx1 || cy0 >= cy1) return;

  // Backface culling matches SoftwareBackend on pre-flipped logical coords.
  if (cullMode != 0u) {
    const float logicalArea =
        (b.pos[0] - a.pos[0]) * (c.pos[1] - a.pos[1]) -
        (b.pos[1] - a.pos[1]) * (c.pos[0] - a.pos[0]);
    if (cullMode == 1u && logicalArea < 0.0f) return;
    if (cullMode == 2u && logicalArea > 0.0f) return;
  }

  const float fh = static_cast<float>(m_height);
  const float x0 = a.pos[0];
  const float x1 = b.pos[0];
  const float x2 = c.pos[0];
  const float y0 = (sstOrigin == 1u) ? (fh - a.pos[1]) : a.pos[1];
  const float y1 = (sstOrigin == 1u) ? (fh - b.pos[1]) : b.pos[1];
  const float y2 = (sstOrigin == 1u) ? (fh - c.pos[1]) : c.pos[1];
  if (!std::isfinite(x0) || !std::isfinite(x1) || !std::isfinite(x2) ||
      !std::isfinite(y0) || !std::isfinite(y1) || !std::isfinite(y2)) {
    return;
  }

  const float triMinX = std::min({x0, x1, x2});
  const float triMaxX = std::max({x0, x1, x2});
  const float triMinY = std::min({y0, y1, y2});
  const float triMaxY = std::max({y0, y1, y2});
  if (triMaxX <= static_cast<float>(cx0) ||
      triMinX >= static_cast<float>(cx1) ||
      triMaxY <= static_cast<float>(cy0) ||
      triMinY >= static_cast<float>(cy1)) {
    return;
  }

  const float area = (x2 - x0) * (y1 - y0) - (y2 - y0) * (x1 - x0);
  if (std::abs(area) < 1e-4f) return;
  const float invArea = 1.0f / area;
  const float orientSign = (area >= 0.0f) ? 1.0f : -1.0f;

  // Pineda edge equations matching SoftwareRasterizer: E_i(x, y) = a_i*x + b_i*y + c_i
  const float a0 = y2 - y1;
  const float b0 = x1 - x2;
  const float c0 = y1 * x2 - x1 * y2;

  const float a1 = y0 - y2;
  const float b1 = x2 - x0;
  const float c1 = y2 * x0 - x2 * y0;

  const float a2 = y1 - y0;
  const float b2 = x0 - x1;
  const float c2 = y0 * x1 - x0 * y1;

  auto makeEdge = [orientSign](float ea, float eb, float ec) noexcept {
    const float ae = orientSign * ea;
    const float be = orientSign * eb;
    const float ce = orientSign * ec;
    const bool isTopLeft = (ae > 0.0f) || (ae == 0.0f && be > 0.0f);
    return DepthEdge{ae, be, ce, isTopLeft};
  };

  DepthTri tri{};
  tri.edges[0] = makeEdge(a0, b0, c0);
  tri.edges[1] = makeEdge(a1, b1, c1);
  tri.edges[2] = makeEdge(a2, b2, c2);
  tri.yMin = triMinY;
  tri.yMax = triMaxY;
  tri.xRef = x0;
  tri.yRef = y0;
  tri.clipMinX = cx0;
  tri.clipMinY = cy0;
  tri.clipMaxX = cx1;
  tri.clipMaxY = cy1;
  tri.compareOp = compareOp;

  const float depthSpan = depthFar - depthNear;
  const bool useW = (depthMode == 2u) && (depthSpan > 1e-6f);
  const float biasNorm =
      (biasLevel != 0) ? (static_cast<float>(biasLevel) / 65535.0f) : 0.0f;
  tri.useW = useW;
  tri.biasNorm = biasNorm;
  tri.depthNear = depthNear;
  tri.depthSpan = depthSpan;

  if (useW) {
    const float f0 = a.pos[3];
    const float df1 = b.pos[3] - f0;
    const float df2 = c.pos[3] - f0;
    tri.fRef = f0;
    tri.dfDx = (a1 * df1 + a2 * df2) * invArea;
    tri.dfDy = (b1 * df1 + b2 * df2) * invArea;
  } else {
    const float f0 = (a.pos[2] + biasNorm) * 65535.0f;
    const float f1 = (b.pos[2] + biasNorm) * 65535.0f;
    const float f2 = (c.pos[2] + biasNorm) * 65535.0f;
    const float df1 = f1 - f0;
    const float df2 = f2 - f0;
    tri.fRef = f0;
    tri.dfDx = (a1 * df1 + a2 * df2) * invArea;
    tri.dfDy = (b1 * df1 + b2 * df2) * invArea;
  }

  if (m_pendingTris.size() >= 65536u) {
    FlushPending();
  }
  m_pendingTris.push_back(tri);
}

void CpuAuxDepthShadow::RasterizeTriangle_Locked(const DepthTri& tri) {
  const float fMinY = std::max(static_cast<float>(tri.clipMinY), tri.yMin);
  const float fMaxY = std::min(static_cast<float>(tri.clipMaxY), tri.yMax);
  if (fMinY >= fMaxY) return;

  const int32_t yStart = std::max<int32_t>(
      static_cast<int32_t>(tri.clipMinY),
      static_cast<int32_t>(std::floor(fMinY)));
  const int32_t yEnd = std::min<int32_t>(
      static_cast<int32_t>(tri.clipMaxY),
      static_cast<int32_t>(std::ceil(fMaxY)) + 1);
  if (yStart >= yEnd) return;

  const auto& kernels = GetSimdKernels();
  const float depthRangeInv = tri.useW ? (1.0f / tri.depthSpan) : 0.0f;

  for (int32_t y = yStart; y < yEnd; ++y) {
    const float py = static_cast<float>(y) + 0.5f;
    int32_t xLeft = static_cast<int32_t>(tri.clipMinX);
    int32_t xRight = static_cast<int32_t>(tri.clipMaxX);
    bool empty = false;

    for (const DepthEdge& e : tri.edges) {
      const float bpc = e.b * py + e.c;
      const bool tl = e.isTopLeft;
      auto inside = [ea = e.a, bpc, tl](int32_t x) noexcept -> bool {
        const float v = ea * (static_cast<float>(x) + 0.5f) + bpc;
        return tl ? (v >= 0.0f) : (v > 0.0f);
      };

      if (e.a == 0.0f) {
        if (!(tl ? (bpc >= 0.0f) : (bpc > 0.0f))) {
          empty = true;
          break;
        }
      } else if (e.a > 0.0f) {
        const float raw = (-bpc / e.a) - 0.5f;
        if (!(raw < static_cast<float>(xRight))) {
          empty = true;
          break;
        }
        int32_t xCut = !(raw > static_cast<float>(xLeft))
                           ? xLeft
                           : static_cast<int32_t>(std::ceil(raw));
        while (xCut < xRight && !inside(xCut)) ++xCut;
        while (xCut > xLeft && inside(xCut - 1)) --xCut;
        xLeft = xCut;
      } else {
        const float raw = (-bpc / e.a) - 0.5f;
        if (!(raw >= static_cast<float>(xLeft) - 1.0f)) {
          empty = true;
          break;
        }
        int32_t xCut = !(raw < static_cast<float>(xRight))
                           ? xRight
                           : (static_cast<int32_t>(std::floor(raw)) + 1);
        while (xCut > xLeft && !inside(xCut - 1)) --xCut;
        while (xCut < xRight && inside(xCut)) ++xCut;
        xRight = xCut;
      }

      if (xLeft >= xRight) {
        empty = true;
        break;
      }
    }

    if (empty || xLeft >= xRight) continue;

    uint16_t* rowPtr =
        m_depth16.data() + static_cast<size_t>(y) * m_stridePixels;
    const float px0 = static_cast<float>(xLeft) + 0.5f;
    const float fStart =
        tri.fRef + (px0 - tri.xRef) * tri.dfDx + (py - tri.yRef) * tri.dfDy;

    if (!tri.useW) {
      kernels.RasterizeAuxDepthSpanZ(
          rowPtr, static_cast<uint32_t>(xLeft), static_cast<uint32_t>(xRight),
          fStart, tri.dfDx, tri.compareOp);
    } else {
      const uint32_t count = static_cast<uint32_t>(xRight - xLeft);
      const float wBiasScale =
          (tri.biasNorm != 0.0f)
              ? std::exp2(tri.biasNorm * (65535.0f / 4096.0f))
              : 1.0f;
      for (uint32_t k = 0u; k < count; ++k) {
        const float oow = fStart + static_cast<float>(k) * tri.dfDx;
        if (oow <= 0.0f) continue;
        const float w = (1.0f / oow) * wBiasScale;
        const float norm =
            std::clamp((w - tri.depthNear) * depthRangeInv, 0.0f, 1.0f);
        const uint16_t d16 = detail::EncodeNormDepthToAux16Fast<true>(
            norm, tri.depthNear, tri.depthSpan);
        const uint32_t x = static_cast<uint32_t>(xLeft) + k;
        if (CompareDepth16(d16, rowPtr[x], tri.compareOp)) {
          rowPtr[x] = d16;
        }
      }
    }
  }
}

void CpuAuxDepthShadow::FlushPending() {
  if (m_depth16.empty() || m_width == 0u || m_height == 0u) {
    m_pendingTris.clear();
    m_clearPending = false;
    return;
  }
  if (m_clearPending) {
    MaterializeClear_Locked();
  }
  for (const DepthTri& tri : m_pendingTris) {
    RasterizeTriangle_Locked(tri);
  }
  m_pendingTris.clear();
}

void CpuAuxDepthShadow::CopyRegionTo(uint32_t srcX, uint32_t srcY,
                                       uint32_t srcWidth, uint32_t srcHeight,
                                       uint32_t dstStrideBytes,
                                       void* dstData) const {
  if (!dstData || srcWidth == 0u || srcHeight == 0u || m_depth16.empty() ||
      srcX >= m_width || srcY >= m_height) {
    return;
  }
  const uint32_t copyW = std::min(srcWidth, m_width - srcX);
  const uint32_t copyH = std::min(srcHeight, m_height - srcY);
  auto* outBytes = reinterpret_cast<uint8_t*>(dstData);
  for (uint32_t y = 0u; y < copyH; ++y) {
    const uint16_t* rowIn =
        m_depth16.data() + static_cast<size_t>(srcY + y) * m_stridePixels +
        srcX;
    auto* rowOut = reinterpret_cast<uint16_t*>(
        outBytes + static_cast<size_t>(y) * dstStrideBytes);
    std::memcpy(rowOut, rowIn, static_cast<size_t>(copyW) * sizeof(uint16_t));
  }
}

}  // namespace GlideWrapper
