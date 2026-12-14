#include "SoftwareBackendBase.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "backends/software/ThreadPool.h"
#include "core/Logger.h"
#include "core/SimdKernels.h"

namespace GlideWrapper {

void SoftwareBackendBase::ParallelForRows_Locked(
    uint32_t rowCount, size_t pixelCount,
    const std::function<void(uint32_t yStart, uint32_t yEnd)>& rowRangeFunc,
    size_t maxTotalThreads) {
  constexpr size_t kParallelPixelThreshold = 64000u;
  if (rowCount == 0u) return;
  ThreadPool* pool = GetParallelPool_Locked();
  if (pool && pool->GetThreadCount() > 0u && rowCount > 1u &&
      pixelCount > kParallelPixelThreshold) {
    pool->ParallelForRows(rowCount, rowRangeFunc, maxTotalThreads);
    return;
  }
  rowRangeFunc(0u, rowCount);
}

void SoftwareBackendBase::ResetState() {
  std::lock_guard<std::mutex> lock(m_mutex);
  ResetState_Locked();
}

void SoftwareBackendBase::ResetState_Locked() {
  GlideStateTracker::ResetState_Locked();
  m_pendingCpuColorClear[0] = {};
  m_pendingCpuColorClear[1] = {};
  m_pendingCpuDepthClear = false;
  m_pendingCpuDepthValue = 1.0f;
  m_binnedHasDepthWrite = false;
  MarkAuxShadowFullDirty_Locked();
}

void SoftwareBackendBase::ClearBuffer(uint32_t color, uint32_t alpha, float z,
                                      uint32_t clearMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ClearBufferExt_Locked(color, alpha, z, 0u, clearMask & ~0x4u);
}

void SoftwareBackendBase::ClearBufferExt(uint32_t color, uint32_t alpha,
                                         float z, uint8_t stencil,
                                         uint32_t clearMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  ClearBufferExt_Locked(color, alpha, z, stencil, clearMask);
}

void SoftwareBackendBase::ClearBuffer_Locked(uint32_t color, uint32_t alpha,
                                             float z, uint32_t clearMask) {
  ClearBufferExt_Locked(color, alpha, z, 0u, clearMask & ~0x4u);
}

void SoftwareBackendBase::ClearBufferExt_Locked(uint32_t color, uint32_t alpha,
                                                float z, uint8_t stencil,
                                                uint32_t clearMask) {
  FlushBins_Locked();
  GLIDE_LOG(DEBUG, "Rasterizer",
            "ClearBuffer CPU side invoked: color=0x"
                << std::hex << color << ", alpha=" << alpha << ", mask="
                << clearMask << std::dec << ", map=" << m_headlessPixelMap);
  if (!m_windowAttached || !m_headlessPixelMap) return;

  uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  if (!ComputeClipRectTopDown_Locked(x0, y0, x1, y1)) {
    return;
  }
  const bool fullClip =
      (x0 == 0 && y0 == 0 && x1 == m_headlessWidth && y1 == m_headlessHeight);

  uint32_t activeSlot =
      (m_activeRenderBuffer == 0) ? m_frontBufferIdx : m_backBufferIdx;
  const uint32_t tbufMask =
      (m_ssaaScale == 2) ? (m_tbufferWriteMask & 0x0Fu) : 0x0Fu;
  const bool isTbufMasked = (m_ssaaScale == 2 && tbufMask != 0x0Fu);
  if (isTbufMasked && tbufMask == 0u) {
    return;
  }

  if (clearMask & 0x1) {  // Color Clear
    BumpLfbReadGen_Locked(m_activeRenderBuffer);
    if (fullClip && !isTbufMasked) {
      m_pendingCpuColorClear[activeSlot].pending = false;
    } else {
      // Materialize any prior deferred full-screen clear before modifying a
      // clipped sub-rectangle or T-Buffer sample subset so untouched
      // pixels/samples are preserved.
      MaterializeLazyCpuClear_Locked(activeSlot);
    }

    const uint32_t a = (alpha > 0) ? alpha : 255u;
    const uint32_t clearRgb =
        GrColorToCanonicalArgb(color, m_pixelFormatOverride) & 0x00FFFFFFu;

    uint32_t writeMask = 0;
    if (m_colorMaskR) writeMask |= 0x00FF0000u;
    if (m_colorMaskG) writeMask |= 0x0000FF00u;
    if (m_colorMaskB) writeMask |= 0x000000FFu;
    if (m_colorMaskAlpha) writeMask |= 0xFF000000u;

    if (writeMask == 0) {
      GLIDE_LOG(DEBUG, "Rasterizer",
                "ClearBuffer color clear skipped due to zero color mask (write "
                "masking active).");
    } else {
      const uint32_t clearWord = (a << 24) | clearRgb;
      const uint32_t keepMask = ~writeMask;
      const uint32_t maskedClearWord =
          (writeMask == 0xFFFFFFFFu) ? clearWord : (clearWord & writeMask);
      uint32_t* pixels = reinterpret_cast<uint32_t*>(m_headlessPixelMap);
      const uint32_t spanW = x1 - x0;
      const auto& kernels = GetSimdKernels();
      const uint32_t stride = m_headlessWidth;

      const uint32_t rowCount = (y1 > y0) ? (y1 - y0) : 0u;
      const size_t pixelCount = static_cast<size_t>(rowCount) * spanW;
      if (isTbufMasked) {
        ParallelForRows_Locked(
            rowCount, pixelCount,
            [y0, stride, x0, x1, pixels, &kernels, clearWord, keepMask,
             maskedClearWord, tbufMask](uint32_t rStart, uint32_t rEnd) {
              for (uint32_t r = rStart; r < rEnd; ++r) {
                const uint32_t y = y0 + r;
                const uint32_t rowMask = (tbufMask >> ((y & 1u) << 1)) & 3u;
                if (rowMask == 0u) continue;
                uint32_t* row = pixels + static_cast<size_t>(y) * stride;
                kernels.ClearColorTBufferRow(row, x0, x1, clearWord, keepMask,
                                             maskedClearWord, rowMask);
              }
            });
      } else {
        ParallelForRows_Locked(
            rowCount, pixelCount,
            [y0, stride, x0, spanW, pixels, &kernels, maskedClearWord,
             keepMask](uint32_t rStart, uint32_t rEnd) {
              for (uint32_t r = rStart; r < rEnd; ++r) {
                const uint32_t y = y0 + r;
                uint32_t* row = pixels + static_cast<size_t>(y) * stride + x0;
                kernels.ClearColorMasked(row, spanW, maskedClearWord, keepMask);
              }
            });
      }
      GLIDE_LOG(DEBUG, "Rasterizer",
                "Cleared color buffer rect (" << x0 << "," << y0 << ")-(" << x1
                                              << "," << y1 << ") with word 0x"
                                              << std::hex << clearWord
                                              << " using write mask 0x"
                                              << writeMask << std::dec);
    }
  }

  if ((clearMask & 0x2) && m_depthMask) {  // Depth Clear (obeys grDepthMask)
    BumpLfbReadGen_Locked(kLfbBufferAux);
    const auto& kernels = GetSimdKernels();
    const uint32_t stride = m_headlessWidth;
    [[maybe_unused]] const uint32_t spanW = x1 - x0;
    if (fullClip && !isTbufMasked) {
      MarkAuxShadowFullDirty_Locked();
      m_pendingCpuDepthClear = false;
      if (!m_headlessDepthBuffer.empty()) {
        float* depthData = m_headlessDepthBuffer.data();
        ParallelForRows_Locked(
            m_headlessHeight, static_cast<size_t>(m_headlessHeight) * stride,
            [depthData, stride, z, &kernels](uint32_t yStart, uint32_t yEnd) {
              for (uint32_t y = yStart; y < yEnd; ++y) {
                kernels.ClearDepthTBufferRow(
                    depthData + static_cast<size_t>(y) * stride, 0u, stride, z,
                    3u);
              }
            });
        GLIDE_LOG(DEBUG, "Rasterizer", "Cleared depth buffer with value " << z);
      }
    } else {
      MaterializeLazyCpuDepthClear_Locked();
      MarkAuxShadowRectDirty_Locked(
          x0 / m_ssaaScale, y0 / m_ssaaScale,
          (x1 + m_ssaaScale - 1u) / m_ssaaScale,
          (y1 + m_ssaaScale - 1u) / m_ssaaScale);
      if (!m_headlessDepthBuffer.empty()) {
        float* depthData = m_headlessDepthBuffer.data();
        const uint32_t rowCount = (y1 > y0) ? (y1 - y0) : 0u;
        const size_t pixelCount = static_cast<size_t>(rowCount) * spanW;
        if (isTbufMasked) {
          ParallelForRows_Locked(
              rowCount, pixelCount,
              [y0, stride, x0, x1, depthData, z, tbufMask,
               &kernels](uint32_t rStart, uint32_t rEnd) {
                for (uint32_t r = rStart; r < rEnd; ++r) {
                  const uint32_t y = y0 + r;
                  const uint32_t rowMask = (tbufMask >> ((y & 1u) << 1)) & 3u;
                  if (rowMask == 0u) continue;
                  kernels.ClearDepthTBufferRow(
                      depthData + static_cast<size_t>(y) * stride, x0, x1, z,
                      rowMask);
                }
              });
        } else {
          ParallelForRows_Locked(
              rowCount, pixelCount,
              [y0, stride, x0, x1, depthData, z,
               &kernels](uint32_t rStart, uint32_t rEnd) {
                for (uint32_t r = rStart; r < rEnd; ++r) {
                  const uint32_t y = y0 + r;
                  kernels.ClearDepthTBufferRow(
                      depthData + static_cast<size_t>(y) * stride, x0, x1, z,
                      3u);
                }
              });
        }
        GLIDE_LOG(DEBUG, "Rasterizer",
                  "Cleared depth buffer rect (" << x0 << "," << y0 << ")-("
                                                << x1 << "," << y1
                                                << ") with value " << z);
      }
    }
  }

  // Stencil Clear (obeys GR_STENCIL_MODE_EXT, grStencilMaskExt, grClipWindow,
  // and T-Buffer write mask).
  if ((clearMask & 0x4) && m_stencilEnabled && m_stencilWriteMask != 0u &&
      !m_headlessStencilBuffer.empty()) {
    const uint8_t wmask = m_stencilWriteMask;
    const uint8_t keepMask = static_cast<uint8_t>(~wmask);
    const uint8_t maskedStencil =
        (wmask == 0xFFu) ? stencil : static_cast<uint8_t>(stencil & wmask);
    uint8_t* stencilBuf = m_headlessStencilBuffer.data();
    const uint32_t spanW = x1 - x0;
    const uint32_t stride = m_headlessWidth;
    const auto& kernels = GetSimdKernels();

    const uint32_t rowCount = (y1 > y0) ? (y1 - y0) : 0u;
    const size_t pixelCount = static_cast<size_t>(rowCount) * spanW;
    if (isTbufMasked) {
      ParallelForRows_Locked(
          rowCount, pixelCount,
          [y0, stride, x0, x1, stencilBuf, stencil, maskedStencil, keepMask,
           tbufMask, &kernels](uint32_t rStart, uint32_t rEnd) {
            for (uint32_t r = rStart; r < rEnd; ++r) {
              const uint32_t y = y0 + r;
              const uint32_t rowMask = (tbufMask >> ((y & 1u) << 1)) & 3u;
              if (rowMask == 0u) continue;
              uint8_t* sRow = stencilBuf + static_cast<size_t>(y) * stride;
              kernels.ClearStencilTBufferRow(sRow, x0, x1, stencil,
                                             maskedStencil, keepMask, rowMask);
            }
          });
    } else {
      ParallelForRows_Locked(
          rowCount, pixelCount,
          [y0, stride, x0, spanW, stencilBuf, maskedStencil, keepMask,
           &kernels](uint32_t rStart, uint32_t rEnd) {
            for (uint32_t r = rStart; r < rEnd; ++r) {
              const uint32_t y = y0 + r;
              uint8_t* sRow =
                  stencilBuf + static_cast<size_t>(y) * stride + x0;
              kernels.ClearStencilMasked(sRow, spanW, maskedStencil, keepMask);
            }
          });
    }
  }
}

void SoftwareBackendBase::ScheduleLazyCpuClear(uint32_t color, uint32_t alpha,
                                               float z, uint32_t clearMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_windowAttached || !m_headlessPixelMap) return;

  if (!IsFullScreenClip_Locked() ||
      (m_ssaaScale == 2 && (m_tbufferWriteMask & 0x0Fu) != 0x0Fu)) {
    ClearBuffer_Locked(color, alpha, z, clearMask);
    return;
  }

  uint32_t activeSlot =
      (m_activeRenderBuffer == 0) ? m_frontBufferIdx : m_backBufferIdx;

  if (clearMask & 0x1) {
    const uint8_t mask4 = GetColorWriteMask4();
    if (mask4 != 0u) {
      BumpLfbReadGen_Locked(m_activeRenderBuffer);
      auto& slotState = m_pendingCpuColorClear[activeSlot];
      if (slotState.pending && mask4 != 0xFu &&
          slotState.colorWriteMask4 != mask4) {
        MaterializeLazyCpuClear_Locked(activeSlot);
      }
      slotState.pending = true;
      slotState.color = color;
      slotState.alpha = alpha;
      slotState.pixelFormat = m_pixelFormatOverride;
      slotState.colorWriteMask4 = mask4;
    }
  }

  if ((clearMask & 0x2) && m_depthMask) {
    BumpLfbReadGen_Locked(kLfbBufferAux);
    MarkAuxShadowFullDirty_Locked();
    m_pendingCpuDepthClear = true;
    m_pendingCpuDepthValue = z;
  }
}

void SoftwareBackendBase::MaterializeLazyCpuClear_Locked(uint32_t bufferSlot) {
  if (bufferSlot >= 2 || !m_pendingCpuColorClear[bufferSlot].pending) return;

  const PendingCpuColorClear pending = m_pendingCpuColorClear[bufferSlot];
  m_pendingCpuColorClear[bufferSlot].pending = false;

  if (m_cpuBuffers[bufferSlot].empty()) return;

  uint32_t writeMask = 0;
  if (pending.colorWriteMask4 & 0x1u) writeMask |= 0x00FF0000u;
  if (pending.colorWriteMask4 & 0x2u) writeMask |= 0x0000FF00u;
  if (pending.colorWriteMask4 & 0x4u) writeMask |= 0x000000FFu;
  if (pending.colorWriteMask4 & 0x8u) writeMask |= 0xFF000000u;
  if (writeMask == 0) return;

  const uint32_t a = (pending.alpha > 0) ? pending.alpha : 255u;
  const uint32_t clearRgb =
      GrColorToCanonicalArgb(pending.color, pending.pixelFormat) & 0x00FFFFFFu;

  const uint32_t clearWord = (a << 24) | clearRgb;
  const uint32_t keepMask = ~writeMask;
  const uint32_t maskedClearWord =
      (writeMask == 0xFFFFFFFFu) ? clearWord : (clearWord & writeMask);
  uint32_t* pixels =
      reinterpret_cast<uint32_t*>(m_cpuBuffers[bufferSlot].data());
  const auto& kernels = GetSimdKernels();
  const uint32_t stride = m_headlessWidth;
  ParallelForRows_Locked(
      m_headlessHeight, static_cast<size_t>(m_headlessHeight) * stride,
      [pixels, stride, maskedClearWord, keepMask, &kernels](uint32_t yStart,
                                                            uint32_t yEnd) {
        for (uint32_t y = yStart; y < yEnd; ++y) {
          kernels.ClearColorMasked(pixels + static_cast<size_t>(y) * stride,
                                   stride, maskedClearWord, keepMask);
        }
      });
}

void SoftwareBackendBase::MaterializeLazyCpuDepthClear_Locked() {
  if (!m_pendingCpuDepthClear) return;
  m_pendingCpuDepthClear = false;
  if (!m_headlessDepthBuffer.empty()) {
    const auto& kernels = GetSimdKernels();
    float* depthData = m_headlessDepthBuffer.data();
    const uint32_t stride = m_headlessWidth;
    const float z = m_pendingCpuDepthValue;
    ParallelForRows_Locked(
        m_headlessHeight, static_cast<size_t>(m_headlessHeight) * stride,
        [depthData, stride, z, &kernels](uint32_t yStart, uint32_t yEnd) {
          for (uint32_t y = yStart; y < yEnd; ++y) {
            kernels.ClearDepthTBufferRow(
                depthData + static_cast<size_t>(y) * stride, 0u, stride, z, 3u);
          }
        });
  }
}

void* SoftwareBackendBase::GetLfbWritePtr() {
  std::lock_guard<std::mutex> lock(m_mutex);
  MaterializeLazyCpuClear_Locked(m_frontBufferIdx);
  MaterializeLazyCpuClear_Locked(m_backBufferIdx);
  BumpLfbReadGen_Locked(0u);
  BumpLfbReadGen_Locked(1u);
  m_lfbDirty = true;
  m_lfbBufferDirty[0] = true;
  m_lfbBufferDirty[1] = true;
  return m_headlessPixelMap;
}

uint64_t SoftwareBackendBase::GetLfbReadGeneration(uint32_t buffer) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_windowAttached || m_cpuBuffers[0].empty()) return 0u;
  return m_lfbReadGen[LfbGenSlot(buffer)];
}

void SoftwareBackendBase::MarkAuxShadowRectDirty_Locked(
    uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) noexcept {
  if (m_swAuxShadow16.empty() || m_swAuxShadowFullDirty ||
      m_swAuxTileCols == 0u || m_swAuxTileRows == 0u ||
      m_swAuxShadowW == 0u || m_swAuxShadowH == 0u) {
    return;
  }
  const uint32_t cx0 = std::min(x0, m_swAuxShadowW);
  const uint32_t cy0 = std::min(y0, m_swAuxShadowH);
  const uint32_t cx1 = std::min(x1, m_swAuxShadowW);
  const uint32_t cy1 = std::min(y1, m_swAuxShadowH);
  if (cx0 >= cx1 || cy0 >= cy1) return;

  const uint32_t tx0 = cx0 >> kSwAuxTileShift;
  const uint32_t tx1 = (cx1 - 1u) >> kSwAuxTileShift;
  const uint32_t ty0 = cy0 >> kSwAuxTileShift;
  const uint32_t ty1 = (cy1 - 1u) >> kSwAuxTileShift;
  for (uint32_t ty = ty0; ty <= ty1; ++ty) {
    const uint32_t rowBase = ty * m_swAuxTileCols;
    for (uint32_t tx = tx0; tx <= tx1; ++tx) {
      const uint32_t idx = rowBase + tx;
      if (m_swAuxDirtyTiles[idx] == 0u) {
        m_swAuxDirtyTiles[idx] = 1u;
        m_swAuxDirtyTileList.push_back(idx);
      }
    }
  }
}

void SoftwareBackendBase::SyncSwAuxShadow_Locked() {
  const uint32_t guestW = (m_guestWidth > 0u) ? m_guestWidth : m_headlessWidth;
  const uint32_t guestH =
      (m_guestHeight > 0u) ? m_guestHeight : m_headlessHeight;
  if (guestW == 0u || guestH == 0u) return;

  const uint32_t targetStride = std::max(guestW, 1024u);
  const uint32_t allocRows = std::max(guestH + 64u, 1024u);
  const size_t requiredWords = static_cast<size_t>(targetStride) * allocRows;

  const bool layoutChanged =
      (m_swAuxShadowW != guestW || m_swAuxShadowH != guestH ||
       m_swAuxShadowStride != targetStride ||
       m_swAuxShadow16.size() < requiredWords);
  const float wNear = GetEffectiveWDepthNear();
  const float wFar = GetEffectiveWDepthFar();
  const bool depthMappingChanged =
      (m_swAuxShadowDepthMode != m_depthMode ||
       m_swAuxShadowNear != wNear || m_swAuxShadowFar != wFar);

  if (layoutChanged) {
    m_swAuxShadowW = guestW;
    m_swAuxShadowH = guestH;
    m_swAuxShadowStride = targetStride;
    m_swAuxShadow16.assign(requiredWords, 0xFFFFu);
    m_swAuxTileCols = (guestW + kSwAuxTileSize - 1u) >> kSwAuxTileShift;
    m_swAuxTileRows = (guestH + kSwAuxTileSize - 1u) >> kSwAuxTileShift;
    m_swAuxDirtyTiles.assign(
        static_cast<size_t>(m_swAuxTileCols) * m_swAuxTileRows, 0u);
    m_swAuxDirtyTileList.clear();
    m_swAuxDirtyTileList.reserve(m_swAuxDirtyTiles.size());
    m_swAuxShadowFullDirty = true;
  } else if (depthMappingChanged) {
    m_swAuxShadowFullDirty = true;
  }

  m_swAuxShadowDepthMode = m_depthMode;
  m_swAuxShadowNear = wNear;
  m_swAuxShadowFar = wFar;

  if (!m_swAuxShadowFullDirty && m_swAuxDirtyTileList.empty()) {
    return;
  }

  if (m_headlessDepthBuffer.empty()) {
    if (m_swAuxShadowFullDirty) {
      std::fill_n(m_swAuxShadow16.data(),
                  static_cast<size_t>(guestH) * targetStride,
                  static_cast<uint16_t>(0xFFFFu));
      std::fill(m_swAuxDirtyTiles.begin(), m_swAuxDirtyTiles.end(), 0u);
      m_swAuxDirtyTileList.clear();
      m_swAuxShadowFullDirty = false;
    } else {
      for (uint32_t tileIdx : m_swAuxDirtyTileList) {
        m_swAuxDirtyTiles[tileIdx] = 0u;
        const uint32_t tx = tileIdx % m_swAuxTileCols;
        const uint32_t ty = tileIdx / m_swAuxTileCols;
        const uint32_t x0 = tx << kSwAuxTileShift;
        const uint32_t y0 = ty << kSwAuxTileShift;
        const uint32_t w = std::min(kSwAuxTileSize, guestW - x0);
        const uint32_t h = std::min(kSwAuxTileSize, guestH - y0);
        for (uint32_t y = y0; y < y0 + h; ++y) {
          std::fill_n(m_swAuxShadow16.data() +
                          static_cast<size_t>(y) * targetStride + x0,
                      w, static_cast<uint16_t>(0xFFFFu));
        }
      }
      m_swAuxDirtyTileList.clear();
    }
    return;
  }

  const float* depthBase = m_headlessDepthBuffer.data();
  const uint32_t depthStride = m_headlessWidth;
  uint16_t* shadowBase = m_swAuxShadow16.data();
  const uint32_t ssaa = m_ssaaScale;
  const uint32_t mode = m_depthMode;
  const float dNear = wNear;
  const float dFar = wFar;
  const auto& kernels = GetSimdKernels();

  if (m_swAuxShadowFullDirty) {
    ParallelForRows_Locked(
        guestH, static_cast<size_t>(guestW) * guestH,
        [depthBase, depthStride, shadowBase, targetStride, guestW, ssaa, mode,
         dNear, dFar, &kernels](uint32_t yStart, uint32_t yEnd) {
          for (uint32_t y = yStart; y < yEnd; ++y) {
            const float* dRow =
                depthBase + static_cast<size_t>(y * ssaa) * depthStride;
            uint16_t* sRow =
                shadowBase + static_cast<size_t>(y) * targetStride;
            if (ssaa == 1u) {
              kernels.ConvertDepthToAux16Float32(dRow, sRow, guestW, mode,
                                                 dNear, dFar);
            } else {
              for (uint32_t x = 0u; x < guestW; ++x) {
                sRow[x] = EncodeNormDepthToAux16(dRow[x * ssaa], mode, dNear,
                                                 dFar);
              }
            }
          }
        });
    std::fill(m_swAuxDirtyTiles.begin(), m_swAuxDirtyTiles.end(), 0u);
    m_swAuxDirtyTileList.clear();
    m_swAuxShadowFullDirty = false;
    return;
  }

  for (uint32_t tileIdx : m_swAuxDirtyTileList) {
    m_swAuxDirtyTiles[tileIdx] = 0u;
    const uint32_t tx = tileIdx % m_swAuxTileCols;
    const uint32_t ty = tileIdx / m_swAuxTileCols;
    const uint32_t x0 = tx << kSwAuxTileShift;
    const uint32_t y0 = ty << kSwAuxTileShift;
    const uint32_t w = std::min(kSwAuxTileSize, guestW - x0);
    const uint32_t h = std::min(kSwAuxTileSize, guestH - y0);
    for (uint32_t y = y0; y < y0 + h; ++y) {
      const float* dRow =
          depthBase + static_cast<size_t>(y * ssaa) * depthStride + x0 * ssaa;
      uint16_t* sRow =
          shadowBase + static_cast<size_t>(y) * targetStride + x0;
      if (ssaa == 1u) {
        kernels.ConvertDepthToAux16Float32(dRow, sRow, w, mode, dNear, dFar);
      } else {
        for (uint32_t dx = 0u; dx < w; ++dx) {
          sRow[dx] =
              EncodeNormDepthToAux16(dRow[dx * ssaa], mode, dNear, dFar);
        }
      }
    }
  }
  m_swAuxDirtyTileList.clear();
}

const void* SoftwareBackendBase::AcquireDirectLfbReadPtr(
    uint32_t buffer, uint32_t origin, uint32_t pixelSize,
    uint32_t minStridePixels, uint32_t& outStrideBytes) {
  outStrideBytes = 0u;
  if (buffer != kLfbBufferAux || origin != 0u || pixelSize != 2u) {
    return nullptr;
  }
  std::lock_guard<std::mutex> lock(m_mutex);
  if (!m_windowAttached || m_cpuBuffers[0].empty()) {
    return nullptr;
  }
  if (m_binnedHasDepthWrite) {
    FlushBins_Locked();
  }
  MaterializeLazyCpuDepthClear_Locked();
  SyncSwAuxShadow_Locked();
  if (m_swAuxShadowStride < minStridePixels || m_swAuxShadow16.empty()) {
    return nullptr;
  }
  outStrideBytes =
      m_swAuxShadowStride * static_cast<uint32_t>(sizeof(uint16_t));
  return m_swAuxShadow16.data();
}

bool SoftwareBackendBase::ReadLFB(uint32_t buffer, uint32_t srcX, uint32_t srcY,
                                  uint32_t srcWidth, uint32_t srcHeight,
                                  uint32_t dstStride, void* dstData,
                                  LfbReadFormat readFmt) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (buffer != kLfbBufferAux || m_binnedHasDepthWrite) {
    FlushBins_Locked();
  }
  if (!dstData || m_cpuBuffers[0].empty()) return false;

  // GR_BUFFER_AUXBUFFER (2): read back the 16-bit depth/ZA16 buffer instead of
  // falling through into the color backbuffer!
  if (buffer == kLfbBufferAux) {
    MaterializeLazyCpuDepthClear_Locked();
    if (m_headlessDepthBuffer.empty()) {
      for (uint32_t y = 0; y < srcHeight; ++y) {
        std::memset(reinterpret_cast<uint8_t*>(dstData) +
                        static_cast<size_t>(y) * dstStride,
                    0xFF, static_cast<size_t>(srcWidth) * sizeof(uint16_t));
      }
      return true;
    }
    const uint32_t guestW = (m_guestWidth > 0) ? m_guestWidth : m_headlessWidth;
    const uint32_t guestH = (m_guestHeight > 0) ? m_guestHeight : m_headlessHeight;
    if (srcX >= guestW || srcY >= guestH) return true;
    const uint32_t copyW = std::min(srcWidth, guestW - srcX);
    const uint32_t copyH = std::min(srcHeight, guestH - srcY);
    const auto& kernels = GetSimdKernels();
    auto* outBase = reinterpret_cast<uint8_t*>(dstData);
    for (uint32_t y = 0; y < copyH; ++y) {
      auto* rowOut = reinterpret_cast<uint16_t*>(outBase + static_cast<size_t>(y) * dstStride);
      const uint32_t depthY = (srcY + y) * m_ssaaScale;
      const float* depthRow =
          m_headlessDepthBuffer.data() + static_cast<size_t>(depthY) * m_headlessWidth;
      const float wNear = GetEffectiveWDepthNear();
      const float wFar = GetEffectiveWDepthFar();
      if (m_ssaaScale == 1u) {
        kernels.ConvertDepthToAux16Float32(depthRow + srcX, rowOut, copyW,
                                           m_depthMode, wNear, wFar);
      } else {
        for (uint32_t x = 0; x < copyW; ++x) {
          const float d = depthRow[(srcX + x) * m_ssaaScale];
          rowOut[x] = EncodeNormDepthToAux16(d, m_depthMode, wNear, wFar);
        }
      }
    }
    return true;
  }

  uint32_t readSlot = (buffer == 0) ? m_frontBufferIdx : m_backBufferIdx;
  MaterializeLazyCpuClear_Locked(readSlot);

  const uint32_t* pixels = nullptr;
  uint32_t width = m_headlessWidth;
  uint32_t height = m_headlessHeight;

  if (m_ssaaScale > 1) {
    const uint32_t* srcPixels =
        reinterpret_cast<const uint32_t*>(m_cpuBuffers[readSlot].data());
    uint32_t* dstPixels = reinterpret_cast<uint32_t*>(m_resolvedBuffer.data());
    uint32_t nativeWidth = m_headlessWidth / m_ssaaScale;
    uint32_t nativeHeight = m_headlessHeight / m_ssaaScale;

    const auto& kernels = GetSimdKernels();
    const uint32_t srcStride = m_headlessWidth;
    ParallelForRows_Locked(
        nativeHeight, static_cast<size_t>(nativeHeight) * nativeWidth,
        [srcPixels, dstPixels, srcStride, nativeWidth, &kernels](
            uint32_t yStart, uint32_t yEnd) {
          for (uint32_t y = yStart; y < yEnd; ++y) {
            const uint32_t* sRow0 =
                srcPixels + static_cast<size_t>(2u * y) * srcStride;
            const uint32_t* sRow1 =
                srcPixels + static_cast<size_t>(2u * y + 1u) * srcStride;
            uint32_t* dRow = dstPixels + static_cast<size_t>(y) * nativeWidth;
            kernels.ResolveSsaa2x2Row(sRow0, sRow1, dRow, nativeWidth);
          }
        });
    pixels = dstPixels;
    width = nativeWidth;
    height = nativeHeight;
  } else {
    pixels = reinterpret_cast<const uint32_t*>(m_cpuBuffers[readSlot].data());
  }

  return CpuLfbStaging::ReadPixelsRegion(pixels, width, height, srcX, srcY,
                                         srcWidth, srcHeight, dstStride,
                                         dstData, readFmt);
}

bool SoftwareBackendBase::WriteLFB(uint32_t buffer, uint32_t dstX,
                                   uint32_t dstY, uint32_t srcWidth,
                                   uint32_t srcHeight, int32_t srcStride,
                                   uint32_t srcFmt, const void* srcData,
                                   const void* refData,
                                   const LfbPipelineConfig& config) {
  std::lock_guard<std::mutex> lock(m_mutex);
  FlushBins_Locked();
  if (!srcData || m_cpuBuffers[0].empty()) return false;

  if (!CpuLfbStaging::IsValidSrcFormat(srcFmt)) {
    GLIDE_LOG(WARN, "WriteLFB",
              "Invalid or undefined LFB source format: " << srcFmt);
    return false;
  }

  // GR_BUFFER_AUXBUFFER (2) / GR_LFB_SRC_FMT_ZA16 (0x0f): write 16-bit depth
  // values into the depth buffer directly instead of corrupting the color buffer!
  if (buffer == kLfbBufferAux || srcFmt == kLfbSrcFmtZa16) {
    if (m_headlessDepthBuffer.empty()) return true;
    MaterializeLazyCpuDepthClear_Locked();
    const uint32_t guestW = (m_guestWidth > 0) ? m_guestWidth : m_headlessWidth;
    const uint32_t guestH = (m_guestHeight > 0) ? m_guestHeight : m_headlessHeight;
    if (dstX >= guestW || dstY >= guestH || srcWidth == 0 || srcHeight == 0) {
      return true;
    }
    const uint32_t copyW = std::min(srcWidth, guestW - dstX);
    const uint32_t copyH = std::min(srcHeight, guestH - dstY);
    const auto* inBase = reinterpret_cast<const uint8_t*>(srcData);
    const auto* refBase = reinterpret_cast<const uint8_t*>(refData);
    const uint32_t activeMode = m_depthMode;
    uint32_t zeroCount = 0;
    uint32_t modifiedDepth = 0;
    for (uint32_t y = 0; y < copyH; ++y) {
      const auto* rowIn = reinterpret_cast<const uint16_t*>(
          inBase + static_cast<std::ptrdiff_t>(y) * srcStride);
      const auto* rowRef =
          refBase ? reinterpret_cast<const uint16_t*>(
                        refBase + static_cast<std::ptrdiff_t>(y) * srcStride)
                  : nullptr;
      const uint32_t gy = dstY + y;
      for (uint32_t x = 0; x < copyW; ++x) {
        const uint16_t d16 = rowIn[x];
        if (rowRef && d16 == rowRef[x]) continue;
        const float dNorm = DecodeAuxDepth16ToNorm(
            d16, activeMode, GetEffectiveWDepthNear(), GetEffectiveWDepthFar());
        if (d16 == 0u) ++zeroCount;
        ++modifiedDepth;
        const uint32_t gx = dstX + x;
        if (m_ssaaScale == 2) {
          const uint32_t baseX = gx * 2u;
          const uint32_t baseY = gy * 2u;
          float* r0 = m_headlessDepthBuffer.data() +
                      static_cast<size_t>(baseY) * m_headlessWidth + baseX;
          float* r1 = m_headlessDepthBuffer.data() +
                      static_cast<size_t>(baseY + 1u) * m_headlessWidth + baseX;
          r0[0] = dNorm;
          r0[1] = dNorm;
          r1[0] = dNorm;
          r1[1] = dNorm;
        } else {
          m_headlessDepthBuffer[static_cast<size_t>(gy) * m_headlessWidth + gx] =
              dNorm;
        }
      }
    }
    if (modifiedDepth > 0u) {
      BumpLfbReadGen_Locked(kLfbBufferAux);
      MarkAuxShadowRectDirty_Locked(dstX, dstY, dstX + copyW, dstY + copyH);
    }
    GLIDE_LOG(DEBUG, "WriteLFB",
              "WriteAuxDepth (SW): rect=(" << dstX << "," << dstY << " "
                                           << copyW << "x" << copyH
                                           << "), modified=" << modifiedDepth
                                           << ", zeroMask=" << zeroCount);
    return true;
  }

  uint32_t targetSlot = (buffer == 0) ? m_frontBufferIdx : m_backBufferIdx;
  MaterializeLazyCpuClear_Locked(targetSlot);
  uint32_t* pixels =
      reinterpret_cast<uint32_t*>(m_cpuBuffers[targetSlot].data());

  uint32_t modifiedCount = 0;
  if (m_ssaaScale == 2 && m_guestWidth > 0 && m_guestHeight > 0 &&
      !m_resolvedBuffer.empty()) {
    const uint32_t guestW = m_guestWidth;
    const uint32_t guestH = m_guestHeight;
    if (dstX >= guestW || dstY >= guestH || srcWidth == 0 || srcHeight == 0) {
      return true;
    }
    const uint32_t rx0 = dstX;
    const uint32_t ry0 = dstY;
    const uint32_t rx1 = std::min(guestW, dstX + srcWidth);
    const uint32_t ry1 = std::min(guestH, dstY + srcHeight);
    const uint32_t rw = rx1 - rx0;
    const uint32_t rh = ry1 - ry0;

    auto* resolved = reinterpret_cast<uint32_t*>(m_resolvedBuffer.data());
    const bool sparsePreserve =
        (refData != nullptr || config.chromakeyEnabled || config.pixelPipeline);

    // Resolve ONLY the destination rect into guest-resolution scratch so
    // blending / sparse overlays see authentic pre-existing pixels.
    const auto& kernels = GetSimdKernels();
    for (uint32_t y = ry0; y < ry1; ++y) {
      const uint32_t* sRow0 =
          pixels + static_cast<size_t>(2u * y) * m_headlessWidth + 2u * rx0;
      const uint32_t* sRow1 =
          pixels + static_cast<size_t>(2u * y + 1u) * m_headlessWidth + 2u * rx0;
      uint32_t* dRow = resolved + static_cast<size_t>(y) * guestW + rx0;
      kernels.ResolveSsaa2x2Row(sRow0, sRow1, dRow, rw);
    }

    std::vector<uint32_t> preRect;
    if (sparsePreserve) {
      preRect.resize(static_cast<size_t>(rw) * rh);
      for (uint32_t y = ry0; y < ry1; ++y) {
        std::memcpy(preRect.data() + static_cast<size_t>(y - ry0) * rw,
                    resolved + static_cast<size_t>(y) * guestW + rx0,
                    static_cast<size_t>(rw) * sizeof(uint32_t));
      }
    }

    modifiedCount = CpuLfbStaging::WritePixelsRegion(
        resolved, guestW, guestH, dstX, dstY, srcWidth, srcHeight, srcStride,
        srcFmt, srcData, refData, config, m_pixelFormatOverride,
        GetParallelPool_Locked());

    if (modifiedCount > 0) {
      for (uint32_t y = ry0; y < ry1; ++y) {
        const uint32_t* rRow = resolved + static_cast<size_t>(y) * guestW;
        uint32_t* dRow0 =
            pixels + static_cast<size_t>(2u * y) * m_headlessWidth;
        uint32_t* dRow1 =
            pixels + static_cast<size_t>(2u * y + 1u) * m_headlessWidth;
        const uint32_t* preRow =
            sparsePreserve
                ? (preRect.data() + static_cast<size_t>(y - ry0) * rw)
                : nullptr;
        for (uint32_t x = rx0; x < rx1; ++x) {
          const uint32_t val = rRow[x];
          if (sparsePreserve && val == preRow[x - rx0]) continue;
          dRow0[2u * x] = val;
          dRow0[2u * x + 1u] = val;
          dRow1[2u * x] = val;
          dRow1[2u * x + 1u] = val;
        }
      }
    }
  } else {
    modifiedCount = CpuLfbStaging::WritePixelsRegion(
        pixels, m_headlessWidth, m_headlessHeight, dstX, dstY, srcWidth,
        srcHeight, srcStride, srcFmt, srcData, refData, config,
        m_pixelFormatOverride, GetParallelPool_Locked());
  }

  const bool wrotePixel = (modifiedCount > 0);
  if (wrotePixel) {
    BumpLfbReadGen_Locked(buffer);
    m_lfbDirty = true;
    m_lfbBufferDirty[buffer == 0 ? 0 : 1] = true;
  }
  GLIDE_LOG(DEBUG, "WriteLFB",
            "WriteLFB finished: wrotePixel="
                << (wrotePixel ? "Yes" : "No")
                << ", modifiedPixels=" << modifiedCount
                << ", m_lfbDirty=" << (m_lfbDirty ? "Yes" : "No"));
  return true;
}

void SoftwareBackendBase::AllocateCpuBuffers_Locked(uint32_t width,
                                                    uint32_t height) {
  // Include 3 guard rows so 2x4 (AVX2) and 4x4 (AVX-512) SIMD quad/tile
  // loads/stores stay strictly in-bounds even on heights not divisible by 4
  // (e.g., 640x350).
  size_t rawSize = static_cast<size_t>(width) * (height + 3u) * 4u;
  size_t paddedSize = (rawSize + 63) & ~size_t(63);
  size_t allocatedSize = paddedSize + 64;

  m_cpuBuffers[0].resize(allocatedSize);
  m_cpuBuffers[1].resize(allocatedSize);

  size_t resolvedRawSize =
      static_cast<size_t>(width / m_ssaaScale) * (height / m_ssaaScale) * 4;
  size_t resolvedPaddedSize = (resolvedRawSize + 63) & ~size_t(63);
  size_t resolvedAllocatedSize = resolvedPaddedSize + 64;
  m_resolvedBuffer.resize(resolvedAllocatedSize);

  std::memset(m_cpuBuffers[0].data(), 0, m_cpuBuffers[0].size());
  std::memset(m_cpuBuffers[1].data(), 0, m_cpuBuffers[1].size());
  std::memset(m_resolvedBuffer.data(), 0, m_resolvedBuffer.size());
  m_pendingCpuColorClear[0] = {};
  m_pendingCpuColorClear[1] = {};
  m_pendingCpuDepthClear = false;
  m_frontBufferIdx = 0;
  m_backBufferIdx = 1;
  m_activeRenderBuffer = 1;  // BACKBUFFER
  m_headlessPixelMap = m_cpuBuffers[m_backBufferIdx].data();
  BumpAllLfbReadGens_Locked();
  GLIDE_LOG(INFO, "SoftwareBackendBase",
            "Allocated CPU double buffers (padded for SIMD safety): "
                << width << "x" << height << ", map=" << m_headlessPixelMap
                << ", resolved size=" << m_resolvedBuffer.size());
}

void SoftwareBackendBase::FreeCpuBuffers_Locked() {
  m_cpuBuffers[0].clear();
  m_cpuBuffers[0].shrink_to_fit();
  m_cpuBuffers[1].clear();
  m_cpuBuffers[1].shrink_to_fit();
  m_resolvedBuffer.clear();
  m_resolvedBuffer.shrink_to_fit();
  m_headlessDepthBuffer.clear();
  m_headlessDepthBuffer.shrink_to_fit();
  m_headlessStencilBuffer.clear();
  m_headlessStencilBuffer.shrink_to_fit();
  std::vector<uint16_t>{}.swap(m_swAuxShadow16);
  std::vector<uint8_t>{}.swap(m_swAuxDirtyTiles);
  std::vector<uint32_t>{}.swap(m_swAuxDirtyTileList);
  m_swAuxShadowW = 0u;
  m_swAuxShadowH = 0u;
  m_swAuxShadowStride = 0u;
  m_swAuxTileCols = 0u;
  m_swAuxTileRows = 0u;
  m_swAuxShadowFullDirty = true;
  m_binnedHasDepthWrite = false;
  m_pendingCpuColorClear[0] = {};
  m_pendingCpuColorClear[1] = {};
  m_pendingCpuDepthClear = false;
  m_headlessPixelMap = nullptr;
  BumpAllLfbReadGens_Locked();
  GLIDE_LOG(INFO, "SoftwareBackendBase", "Freed CPU double buffers.");
}

void SoftwareBackendBase::SetRenderBuffer_Locked(uint32_t target) {
  GlideStateTracker::SetRenderBuffer_Locked(target);
  uint32_t slot = (m_activeRenderBuffer == 0) ? m_frontBufferIdx
                                              : m_backBufferIdx;
  m_headlessPixelMap =
      m_cpuBuffers[slot].empty() ? nullptr : m_cpuBuffers[slot].data();
  GLIDE_LOG(DEBUG, "SoftwareBackendBase",
            "SetRenderBuffer: target=" << target
                                       << ", map=" << m_headlessPixelMap);
}

void SoftwareBackendBase::SetRenderBuffer(uint32_t target) {
  std::lock_guard<std::mutex> lock(m_mutex);
  SetRenderBuffer_Locked(target);
}

void SoftwareBackendBase::ResolveAAMode(const std::string& aaMode) {
  m_softwareAaMode = "analytical";
  m_ssaaScale = 1;
  if (aaMode == "ssaa") {
    m_softwareAaMode = "ssaa";
    m_ssaaScale = 2;
    GLIDE_LOG(
        INFO, "Software",
        "Supersampling Anti-Aliasing (SSAA) mode enabled (2x scaling).");
  } else {
    GLIDE_LOG(INFO, "Software",
              "Analytical Point/Line Anti-Aliasing mode enabled (default).");
  }
}

}  // namespace GlideWrapper
