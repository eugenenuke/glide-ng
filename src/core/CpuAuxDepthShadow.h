#pragma once

#include <cstdint>
#include <vector>

#include "core/VertexLayout.h"

namespace GlideWrapper {

/**
 * @brief Lightweight adaptive CPU shadow of the 16-bit ZA16 AUXBUFFER.
 *
 * Activated adaptively by GPU backends when an application performs multiple
 * mid-frame depth-interleaved grLfbLock(GR_LFB_READ_ONLY, GR_BUFFER_AUXBUFFER)
 * calls per frame (e.g., CPU Z-buffer occlusion culling and flare probes).
 * Batches depth clears, writes, and geometry cleanly in guest memory with an
 * authentic 1024-pixel aperture stride so read locks become zero-sync,
 * zero-copy pointer hands.
 */
class CpuAuxDepthShadow {
 public:
  static constexpr uint32_t kArmReadThreshold = 4u;
  static constexpr uint32_t kDisarmZeroReadFrames = 60u;

  void Resize(uint32_t width, uint32_t height,
              uint32_t minStridePixels = 1024u);
  void Reset();

  // Adaptive lifecycle hooks shared across GPU backends.
  bool IsArmed() const noexcept { return m_armed; }
  bool IsLive() const noexcept { return m_live; }
  void AbortFrame() noexcept {
    m_live = false;
    m_pendingTris.clear();
    m_clearPending = false;
    m_activeDepthEncoding = 0u;
  }
  void OnSwapBuffers() noexcept;
  void OnDepthModeChange(uint32_t oldMode, uint32_t newMode) noexcept {
    if (!m_live || oldMode == newMode) return;
    if ((oldMode == 1u && newMode == 2u) ||
        (oldMode == 2u && newMode == 1u) ||
        (m_activeDepthEncoding == 1u && (newMode == 2u || newMode == 4u)) ||
        (m_activeDepthEncoding == 2u && (newMode == 1u || newMode == 3u))) {
      AbortFrame();
    }
  }
  void OnDepthClear(uint16_t clearVal16, uint32_t guestWidth,
                    uint32_t guestHeight, uint32_t clipMinX,
                    uint32_t clipMinY, uint32_t clipMaxX, uint32_t clipMaxY,
                    bool fullClip);
  void ActivateFromSnapshot(uint32_t guestWidth, uint32_t guestHeight,
                            uint32_t srcStrideBytes, const uint16_t* srcData);
  void NoteAuxReadAccess() noexcept;

  void Clear(uint16_t clearVal16, uint32_t clipMinX, uint32_t clipMinY,
             uint32_t clipMaxX, uint32_t clipMaxY);

  void WriteRegion(uint32_t dstX, uint32_t dstY, uint32_t width,
                   uint32_t height, uint32_t srcStrideBytes,
                   const uint16_t* srcData);
  void WriteMaskedRegion(uint32_t dstX, uint32_t dstY, uint32_t width,
                         uint32_t height, int32_t srcStrideBytes,
                         const uint16_t* srcData, const uint16_t* refData);

  void EnqueueTriangle(const ModernVertex& a, const ModernVertex& b,
                       const ModernVertex& c, uint32_t cullMode,
                       uint32_t sstOrigin, uint32_t depthMode,
                       uint32_t compareOp, int32_t biasLevel, float depthNear,
                       float depthFar, uint32_t clipMinX, uint32_t clipMinY,
                       uint32_t clipMaxX, uint32_t clipMaxY);

  void FlushPending();

  bool IsAllocated() const noexcept { return !m_depth16.empty(); }
  uint32_t GetWidth() const noexcept { return m_width; }
  uint32_t GetHeight() const noexcept { return m_height; }
  uint32_t GetStridePixels() const noexcept { return m_stridePixels; }
  uint32_t GetStrideBytes() const noexcept {
    return m_stridePixels * static_cast<uint32_t>(sizeof(uint16_t));
  }
  const uint16_t* GetBufferPtr() const noexcept {
    return m_depth16.empty() ? nullptr : m_depth16.data();
  }

  void CopyRegionTo(uint32_t srcX, uint32_t srcY, uint32_t srcWidth,
                    uint32_t srcHeight, uint32_t dstStrideBytes,
                    void* dstData) const;

 private:
  struct DepthEdge {
    float a;
    float b;
    float c;
    bool isTopLeft;
  };

  struct DepthTri {
    DepthEdge edges[3];
    float yMin;
    float yMax;
    float xRef;
    float yRef;
    float fRef;
    float dfDx;
    float dfDy;
    float biasNorm;
    float depthNear;
    float depthSpan;
    uint32_t clipMinX;
    uint32_t clipMinY;
    uint32_t clipMaxX;
    uint32_t clipMaxY;
    uint32_t compareOp;
    bool useW;
  };

  void MaterializeClear_Locked();
  void RasterizeTriangle_Locked(const DepthTri& tri);

  std::vector<uint16_t> m_depth16;
  std::vector<DepthTri> m_pendingTris;
  uint32_t m_width{0};
  uint32_t m_height{0};
  uint32_t m_stridePixels{0};
  uint32_t m_readsThisFrame{0};
  uint32_t m_zeroReadStreak{0};
  uint32_t m_activeDepthEncoding{0u};
  bool m_armed{false};
  bool m_live{false};
  bool m_clearPending{false};
  uint16_t m_clearVal16{0xFFFFu};
};

}  // namespace GlideWrapper
