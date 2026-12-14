#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "backends/CpuLfbStaging.h"
#include "backends/GlideStateTracker.h"

namespace GlideWrapper {

class ThreadPool;

/**
 * @brief CPU framebuffer, depth buffer, SSAA resolve buffer, and LFB base
 * exclusively for SoftwareBackend (CPU rasterizer).
 *
 * GPU backends (VulkanBackend, OpenGLESBackend) inherit directly from
 * GlideStateTracker and compose CpuLfbStaging instead, avoiding software depth
 * buffers, SSAA arrays, and eager CPU framebuffer allocations.
 */
class SoftwareBackendBase : public GlideStateTracker {
 public:
  SoftwareBackendBase() = default;
  ~SoftwareBackendBase() override = default;

  void ResetState() override;
  uint32_t GetMsaaSamples() const override { return m_ssaaScale * m_ssaaScale; }

  bool HasPendingLazyCpuClear(uint32_t buffer = 1) const {
    uint32_t slot = (buffer == 0) ? m_frontBufferIdx : m_backBufferIdx;
    return m_pendingCpuColorClear[slot].pending;
  }

  float GetDepthBufferPixel(uint32_t x, uint32_t y) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto* self = const_cast<SoftwareBackendBase*>(this);
    self->FlushBins_Locked();
    self->MaterializeLazyCpuDepthClear_Locked();
    uint32_t pIdx = y * m_headlessWidth + x;
    if (pIdx < m_headlessDepthBuffer.size()) return m_headlessDepthBuffer[pIdx];
    return 0.0f;
  }

  uint8_t GetStencilBufferPixel(uint32_t x, uint32_t y) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto* self = const_cast<SoftwareBackendBase*>(this);
    self->FlushBins_Locked();
    uint32_t pIdx = y * m_headlessWidth + x;
    if (pIdx < m_headlessStencilBuffer.size()) return m_headlessStencilBuffer[pIdx];
    return 0u;
  }

  void ClearBuffer(uint32_t color, uint32_t alpha, float z,
                   uint32_t clearMask) override;
  void ClearBufferExt(uint32_t color, uint32_t alpha, float z, uint8_t stencil,
                      uint32_t clearMask) override;
  void SetRenderBuffer(uint32_t target) override;

  // Linear Framebuffer (LFB) read/write utilities backed by m_cpuBuffers
  void* GetLfbWritePtr() override;
  bool ReadLFB(uint32_t buffer, uint32_t srcX, uint32_t srcY, uint32_t srcWidth,
               uint32_t srcHeight, uint32_t dstStride, void* dstData,
               LfbReadFormat readFmt = LfbReadFormat::Auto) override;
  bool WriteLFB(uint32_t buffer, uint32_t dstX, uint32_t dstY,
                uint32_t srcWidth, uint32_t srcHeight, int32_t srcStride,
                uint32_t srcFmt, const void* srcData,
                const void* refData = nullptr,
                const LfbPipelineConfig& config = {}) override;
  uint64_t GetLfbReadGeneration(uint32_t buffer) override;
  const void* AcquireDirectLfbReadPtr(uint32_t buffer, uint32_t origin,
                                      uint32_t pixelSize,
                                      uint32_t minStridePixels,
                                      uint32_t& outStrideBytes) override;

 protected:
  void SetRenderBuffer_Locked(uint32_t target);
  void ResetState_Locked() override;
  void BumpActiveDrawReadGens_Locked() noexcept {
    BumpLfbReadGen_Locked(m_activeRenderBuffer);
    if (m_depthMode != 0u && m_depthMask) {
      BumpLfbReadGen_Locked(kLfbBufferAux);
      m_binnedHasDepthWrite = true;
    }
  }
  virtual ThreadPool* GetParallelPool_Locked() { return nullptr; }
  void ParallelForRows_Locked(
      uint32_t rowCount, size_t pixelCount,
      const std::function<void(uint32_t yStart, uint32_t yEnd)>& rowRangeFunc,
      size_t maxTotalThreads = 4u);

  void* m_headlessPixelMap{nullptr};
  bool m_lfbDirty{false};
  bool m_lfbBufferDirty[2]{
      false, false};  // 0 = FRONTBUFFER dirty, 1 = BACKBUFFER dirty

  void AllocateCpuBuffers_Locked(uint32_t width, uint32_t height);
  void FreeCpuBuffers_Locked();

  // Deferred CPU-side clear tracking (used by lazy-clear probes and software
  // LFB materialization).
  struct PendingCpuColorClear {
    bool pending{false};
    uint32_t color{0};
    uint32_t alpha{255};
    uint32_t pixelFormat{1};
    uint8_t colorWriteMask4{0xFu};
  };
  PendingCpuColorClear m_pendingCpuColorClear[2];
  bool m_pendingCpuDepthClear{false};
  float m_pendingCpuDepthValue{1.0f};

  void ScheduleLazyCpuClear(uint32_t color, uint32_t alpha, float z,
                            uint32_t clearMask);
  void ClearBuffer_Locked(uint32_t color, uint32_t alpha, float z,
                          uint32_t clearMask);
  void ClearBufferExt_Locked(uint32_t color, uint32_t alpha, float z,
                             uint8_t stencil, uint32_t clearMask);
  void MaterializeLazyCpuClear_Locked(uint32_t bufferSlot);
  void MaterializeLazyCpuDepthClear_Locked();
  void MarkAuxShadowFullDirty_Locked() noexcept {
    m_swAuxShadowFullDirty = true;
  }
  void MarkAuxShadowRectDirty_Locked(uint32_t x0, uint32_t y0, uint32_t x1,
                                     uint32_t y1) noexcept;
  void SyncSwAuxShadow_Locked();

  static constexpr uint32_t kSwAuxTileShift = 5u;
  static constexpr uint32_t kSwAuxTileSize = 1u << kSwAuxTileShift;
  std::vector<uint16_t> m_swAuxShadow16;
  uint32_t m_swAuxShadowW{0};
  uint32_t m_swAuxShadowH{0};
  uint32_t m_swAuxShadowStride{0};
  uint32_t m_swAuxShadowDepthMode{0};
  float m_swAuxShadowNear{1.0f};
  float m_swAuxShadowFar{65535.0f};
  bool m_swAuxShadowFullDirty{true};
  bool m_binnedHasDepthWrite{false};
  uint32_t m_swAuxTileCols{0};
  uint32_t m_swAuxTileRows{0};
  std::vector<uint8_t> m_swAuxDirtyTiles;
  std::vector<uint32_t> m_swAuxDirtyTileList;

  std::vector<uint8_t, AlignedAllocator<uint8_t, 64>> m_cpuBuffers[2];
  std::vector<uint8_t, AlignedAllocator<uint8_t, 64>> m_resolvedBuffer;
  std::vector<float, AlignedAllocator<float, 64>> m_headlessDepthBuffer;
  std::vector<uint8_t, AlignedAllocator<uint8_t, 64>> m_headlessStencilBuffer;
  uint32_t m_frontBufferIdx{0};
  uint32_t m_backBufferIdx{1};

  // Software Anti-Aliasing (AA / SSAA) configuration
  std::string m_softwareAaMode{"analytical"};
  uint32_t m_ssaaScale{1};
  void ResolveAAMode(const std::string& aaMode);
};

}  // namespace GlideWrapper
