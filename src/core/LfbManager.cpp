#include "core/LfbManager.h"
#include "core/BackendManager.h"
#include "core/Logger.h"
#include "core/SimdKernels.h"
#include "core/Telemetry.h"
#include <algorithm>

namespace GlideWrapper {

void* LfbManager::GetActiveBackend() {
    return BackendManager::GetInstance().GetBackend();
}

uint32_t LfbManager::GetBackendWidth() {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
        return b->GetGuestWidth();
    }
    return 640;
}

uint32_t LfbManager::GetBackendHeight() {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
        return b->GetGuestHeight();
    }
    return 480;
}

void LfbManager::ReadLFBData(uint32_t buffer, uint32_t width, uint32_t height, uint32_t stride, uint8_t* dest, bool dstIs32Bit) {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
        b->ReadLFB(buffer, 0, 0, width, height, stride, dest,
                   dstIs32Bit ? IGraphicsBackend::LfbReadFormat::Bgra32
                              : IGraphicsBackend::LfbReadFormat::Rgb565);
    }
}

uint64_t LfbManager::GetBackendLfbReadGeneration(uint32_t buffer) {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
        return b->GetLfbReadGeneration(buffer);
    }
    return 0u;
}

const void* LfbManager::AcquireBackendDirectLfbReadPtr(
    uint32_t buffer, uint32_t origin, uint32_t pixelSize,
    uint32_t minStridePixels, uint32_t& outStrideBytes) {
    if (auto* b = BackendManager::GetInstance().GetBackend()) {
        return b->AcquireDirectLfbReadPtr(buffer, origin, pixelSize,
                                          minStridePixels, outStrideBytes);
    }
    outStrideBytes = 0u;
    return nullptr;
}

void LfbManager::FlipRows(uint8_t* data, uint32_t height, uint32_t stride) {
    std::vector<uint8_t> tempRow(stride);
    for (uint32_t y = 0; y < height / 2; ++y) {
        uint8_t* rowTop = data + static_cast<size_t>(y) * stride;
        uint8_t* rowBottom = data + static_cast<size_t>(height - 1 - y) * stride;
        std::memcpy(tempRow.data(), rowTop, stride);
        std::memcpy(rowTop, rowBottom, stride);
        std::memcpy(rowBottom, tempRow.data(), stride);
    }
}

void LfbManager::FillSentinel(uint8_t* dst, uint32_t pixelCount, uint32_t pixelSize) {
    if (!dst || pixelCount == 0) return;
    if (pixelSize == 2) {
        auto* p16 = reinterpret_cast<uint16_t*>(dst);
        std::fill_n(p16, pixelCount, kLfbSentinel16);
    } else if (pixelSize == 4) {
        auto* p32 = reinterpret_cast<uint32_t*>(dst);
        std::fill_n(p32, pixelCount, kLfbSentinel32);
    } else {
        std::memset(dst, 0xA5, static_cast<size_t>(pixelCount) * pixelSize);
    }
}

void LfbManager::LogErrorUnsupportedWriteMode(uint32_t writeMode) {
    GLIDE_LOG(CRITICAL, "LFB", "LfbManager: Unsupported writeMode=" << writeMode);
}

void LfbManager::LogLockSuccess(uint32_t type, uint32_t buffer, uint32_t writeMode, uint32_t origin, size_t byteSize) {
    if (!IsWriteLockType(type)) {
        TelemetryManager::GetInstance().RecordLfbRead(byteSize);
    }
    GLIDE_LOG(DEBUG, "LFB", "LfbManager: locked type=" << type
              << ", buffer=" << buffer << ", mode=" << writeMode
              << ", origin=" << origin << ", bytes=" << byteSize);
}

void LfbManager::RefreshWriteLockedFlag_Locked() {
    const bool anyLocked = m_writeLocks[0].isLocked ||
                           m_writeLocks[1].isLocked ||
                           m_writeLocks[2].isLocked;
    m_writeLocked.store(anyLocked, std::memory_order_release);
}

void LfbManager::RefreshDeferredWriteFlag_Locked() {
    const bool anyDeferred = m_writeLocks[0].hasDeferredWrites ||
                             m_writeLocks[1].hasDeferredWrites ||
                             m_writeLocks[2].hasDeferredWrites;
    s_hasDeferredWrites.store(anyDeferred, std::memory_order_release);
}

void LfbManager::RefreshCoalescedPipelineFlag_Locked() {
    const bool anyCoalescedPipeline =
        (m_writeLocks[0].isLocked && m_writeLocks[0].pixelPipeline &&
         m_writeLocks[0].coalescedFromDeferred) ||
        (m_writeLocks[1].isLocked && m_writeLocks[1].pixelPipeline &&
         m_writeLocks[1].coalescedFromDeferred) ||
        (m_writeLocks[2].isLocked && m_writeLocks[2].pixelPipeline &&
         m_writeLocks[2].coalescedFromDeferred);
    s_hasCoalescedPipelineLock.store(anyCoalescedPipeline,
                                     std::memory_order_release);
}

bool LfbManager::SubmitWriteLock_Locked(WriteLockState& slot, const LfbPipelineConfig& config, bool keepLocked) {
    if (!slot.isLocked && !slot.hasDeferredWrites) return false;
    auto* b = BackendManager::GetInstance().GetBackend();
    if (!b) return false;

    const uint32_t width = slot.width;
    const uint32_t height = slot.height;
    const uint32_t pixelSize = slot.pixelSize;
    const uint32_t stride = slot.stride;
    const size_t byteSize = static_cast<size_t>(height) * stride;
    if (width == 0 || byteSize == 0 || pixelSize == 0 ||
        slot.stagingBuffer.size() < byteSize ||
        slot.originalBuffer.size() < byteSize) {
        return false;
    }

    uint32_t srcFmt = 0;
    switch (slot.writeMode) {
        case 0x0: srcFmt = 0x0; break; // GR_LFBWRITEMODE_565
        case 0x1: srcFmt = 0x1; break; // GR_LFBWRITEMODE_555
        case 0x2: srcFmt = 0x2; break; // GR_LFBWRITEMODE_1555
        case 0x4: srcFmt = 0x4; break; // GR_LFBWRITEMODE_888
        case 0x5: srcFmt = 0x5; break; // GR_LFBWRITEMODE_8888
        case 0xc: srcFmt = 0xc; break; // GR_LFBWRITEMODE_565_DEPTH
        case 0xd: srcFmt = 0xd; break; // GR_LFBWRITEMODE_555_DEPTH
        case 0xe: srcFmt = 0xe; break; // GR_LFBWRITEMODE_1555_DEPTH
        case 0xf: srcFmt = 0xf; break; // GR_LFBWRITEMODE_ZA16
        default:
            LogErrorUnsupportedWriteMode(slot.writeMode);
            return false;
    }

    uint8_t* stagingData = slot.stagingBuffer.data();
    const uint8_t* origData = slot.originalBuffer.data();
    const auto& kernels = GetSimdKernels();

    // Scan ONLY the visible [0..width-1] pixels per row against constant sentinel
    // (skipping 1024-pixel stride padding and avoiding originalBuffer reads),
    // and collect tight horizontal + vertical dirty bands.
    auto scanRow = [&](uint32_t rowIdx, uint32_t& outMinX, uint32_t& outMaxX) -> bool {
        const uint8_t* rowPtr = stagingData + static_cast<size_t>(rowIdx) * stride;
        if (pixelSize == 2u) {
            return kernels.FindDirtySpan16(
                reinterpret_cast<const uint16_t*>(rowPtr), width,
                kLfbSentinel16, outMinX, outMaxX);
        }
        if (pixelSize == 4u) {
            return kernels.FindDirtySpan32(
                reinterpret_cast<const uint32_t*>(rowPtr), width,
                kLfbSentinel32, outMinX, outMaxX);
        }
        const uint8_t* origRow = origData + static_cast<size_t>(rowIdx) * stride;
        if (std::memcmp(rowPtr, origRow, static_cast<size_t>(width) * pixelSize) != 0) {
            outMinX = 0u;
            outMaxX = width - 1u;
            return true;
        }
        return false;
    };

    struct RowBand {
        uint32_t startY;
        uint32_t endY;
        uint32_t minX;
        uint32_t maxX;
    };
    std::vector<RowBand> dirtyBands;
    dirtyBands.reserve(8);
    uint32_t y = 0;
    while (y < height) {
        uint32_t rowMinX = 0u;
        uint32_t rowMaxX = 0u;
        if (scanRow(y, rowMinX, rowMaxX)) {
            const uint32_t bandStart = y;
            uint32_t bandEnd = y;
            uint32_t bandMinX = rowMinX;
            uint32_t bandMaxX = rowMaxX;
            ++y;
            while (y < height && scanRow(y, rowMinX, rowMaxX)) {
                bandMinX = std::min(bandMinX, rowMinX);
                bandMaxX = std::max(bandMaxX, rowMaxX);
                bandEnd = y;
                ++y;
            }
            dirtyBands.push_back({bandStart, bandEnd, bandMinX, bandMaxX});
        } else {
            ++y;
        }
    }

    if (dirtyBands.empty()) {
        slot.coalescedFromDeferred = false;
        RefreshCoalescedPipelineFlag_Locked();
        if (!keepLocked) {
            slot.stagingClean = true;
        }
        return true;
    }

    auto resetBandSpan = [&](const RowBand& band, uint32_t spanW) {
        const size_t xByteOffset = static_cast<size_t>(band.minX) * pixelSize;
        for (uint32_t r = band.startY; r <= band.endY; ++r) {
            FillSentinel(stagingData + static_cast<size_t>(r) * stride + xByteOffset,
                         spanW, pixelSize);
        }
    };

    const bool applyClip = config.pixelPipeline && config.clipEnabled;
    const uint32_t clipMinX = applyClip ? std::min(config.clipMinX, width) : 0u;
    const uint32_t clipMaxX = applyClip ? std::min(config.clipMaxX, width) : width;
    const uint32_t clipMinY = applyClip ? std::min(config.clipMinY, height) : 0u;
    const uint32_t clipMaxY = applyClip ? std::min(config.clipMaxY, height) : height;

    auto evalDepthCmp = [](uint32_t op, uint16_t srcD, uint16_t dstD) -> bool {
        switch (op) {
            case 0: return false;         // GR_CMP_NEVER
            case 1: return srcD < dstD;   // GR_CMP_LESS
            case 2: return srcD == dstD;  // GR_CMP_EQUAL
            case 3: return srcD <= dstD;  // GR_CMP_LEQUAL
            case 4: return srcD > dstD;   // GR_CMP_GREATER
            case 5: return srcD != dstD;  // GR_CMP_NOTEQUAL
            case 6: return srcD >= dstD;  // GR_CMP_GEQUAL
            default: return true;         // GR_CMP_ALWAYS
        }
    };

    auto filterBandByConstantDepth = [&](uint32_t subMinX, uint32_t subMinY,
                                         uint32_t subW, uint32_t subH,
                                         uint8_t* bandData) {
        if (!config.pixelPipeline || !config.depthTestEnabled ||
            slot.buffer == 2u || (pixelSize != 2u && pixelSize != 4u)) {
            return;
        }
        std::vector<uint16_t> auxDepth(static_cast<size_t>(subW) * subH, 0xFFFFu);
        if (!b->ReadLFB(2u, subMinX, subMinY, subW, subH, subW * 2u, auxDepth.data())) {
            return;
        }
        bool anyDepthWritten = false;
        for (uint32_t ry = 0; ry < subH; ++ry) {
            uint8_t* rowPtr = bandData + static_cast<size_t>(ry) * stride;
            uint16_t* depthRow = auxDepth.data() + static_cast<size_t>(ry) * subW;
            for (uint32_t rx = 0; rx < subW; ++rx) {
                const bool dirty = (pixelSize == 2u)
                    ? (reinterpret_cast<uint16_t*>(rowPtr)[rx] != kLfbSentinel16)
                    : (reinterpret_cast<uint32_t*>(rowPtr)[rx] != kLfbSentinel32);
                if (!dirty) continue;
                if (!evalDepthCmp(config.depthCompareOp, config.constantDepth, depthRow[rx])) {
                    if (pixelSize == 2u) {
                        reinterpret_cast<uint16_t*>(rowPtr)[rx] = kLfbSentinel16;
                    } else {
                        reinterpret_cast<uint32_t*>(rowPtr)[rx] = kLfbSentinel32;
                    }
                } else if (config.depthMask) {
                    depthRow[rx] = config.constantDepth;
                    anyDepthWritten = true;
                }
            }
        }
        if (anyDepthWritten) {
            b->WriteLFB(2u, subMinX, subMinY, subW, subH, subW * 2u, 0xFu,
                        auxDepth.data(), nullptr, LfbPipelineConfig{});
        }
    };

    auto transformBandSwizzleAndFormat = [&](uint32_t subW, uint32_t subH,
                                             uint8_t* bandData) {
        const bool needSwiz = config.swizzleBytes || config.swapWords;
        const bool needFmt =
            (config.writeColorFormat != 0u) && (srcFmt == 0x4u || srcFmt == 0x5u);
        if (!needSwiz && !needFmt) return;
        for (uint32_t ry = 0; ry < subH; ++ry) {
            uint8_t* rowPtr = bandData + static_cast<size_t>(ry) * stride;
            if (pixelSize == 2u) {
                auto* p16 = reinterpret_cast<uint16_t*>(rowPtr);
                for (uint32_t rx = 0; rx < subW; ++rx) {
                    if (p16[rx] == kLfbSentinel16) continue;
                    if (config.swizzleBytes) {
                        p16[rx] = static_cast<uint16_t>((p16[rx] >> 8) | (p16[rx] << 8));
                    }
                }
            } else if (pixelSize == 4u) {
                auto* p32 = reinterpret_cast<uint32_t*>(rowPtr);
                for (uint32_t rx = 0; rx < subW; ++rx) {
                    if (p32[rx] == kLfbSentinel32) continue;
                    uint32_t v = p32[rx];
                    if (config.swizzleBytes) {
                        v = ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
                            ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
                    }
                    if (config.swapWords) {
                        v = (v >> 16) | (v << 16);
                    }
                    if (needFmt) {
                        // Convert from GrColorFormat_t (1=ABGR, 2=RGBA, 3=BGRA) to ARGB
                        switch (config.writeColorFormat) {
                            case 1u: // ABGR -> ARGB
                                v = (v & 0xFF00FF00u) | ((v & 0xFFu) << 16) | ((v >> 16) & 0xFFu);
                                break;
                            case 2u: // RGBA -> ARGB
                                v = ((v & 0xFFu) << 24) | (v >> 8);
                                break;
                            case 3u: // BGRA -> ARGB
                                v = ((v & 0xFFu) << 24) | ((v & 0xFF00u) << 8) |
                                    ((v >> 8) & 0xFF00u) | ((v >> 24) & 0xFFu);
                                break;
                            default:
                                break;
                        }
                    }
                    p32[rx] = v;
                }
            }
        }
    };

    LfbPipelineConfig submitConfig = config;
    submitConfig.swizzleBytes = false;
    submitConfig.swapWords = false;
    submitConfig.writeColorFormat = 0u;

    if (slot.origin == 0) { // GR_ORIGIN_UPPER_LEFT
        for (const auto& band : dirtyBands) {
            const uint32_t fullSpanW = band.maxX - band.minX + 1u;
            const uint32_t subMinX = std::max(band.minX, clipMinX);
            const uint32_t subMaxXExcl = std::min(band.maxX + 1u, clipMaxX);
            const uint32_t subMinY = std::max(band.startY, clipMinY);
            const uint32_t subMaxYExcl = std::min(band.endY + 1u, clipMaxY);
            if (subMinX < subMaxXExcl && subMinY < subMaxYExcl) {
                const uint32_t subW = subMaxXExcl - subMinX;
                const uint32_t subH = subMaxYExcl - subMinY;
                const size_t bandOffset =
                    static_cast<size_t>(subMinY) * stride +
                    static_cast<size_t>(subMinX) * pixelSize;
                const size_t bandBytes =
                    static_cast<size_t>(subH) * subW * pixelSize;
                TelemetryManager::GetInstance().RecordLfbWrite(bandBytes);
                filterBandByConstantDepth(subMinX, subMinY, subW, subH,
                                          stagingData + bandOffset);
                transformBandSwizzleAndFormat(subW, subH, stagingData + bandOffset);
                if ((srcFmt == 0xCu || srcFmt == 0xDu || srcFmt == 0xEu) &&
                    slot.buffer != 2u && pixelSize == 4u) {
                    // Combined 32-bit color+depth LFB writes (565_DEPTH / 555_DEPTH / 1555_DEPTH):
                    // commit the upper 16-bit depth half to GR_BUFFER_AUXBUFFER (2u).
                    std::vector<uint16_t> auxDepth(static_cast<size_t>(subW) * subH, kLfbSentinel16);
                    std::vector<uint16_t> refDepth(static_cast<size_t>(subW) * subH, kLfbSentinel16);
                    bool anyDepth = false;
                    for (uint32_t ry = 0; ry < subH; ++ry) {
                        const auto* row32 = reinterpret_cast<const uint32_t*>(
                            stagingData + bandOffset + static_cast<size_t>(ry) * stride);
                        uint16_t* dRow = auxDepth.data() + static_cast<size_t>(ry) * subW;
                        for (uint32_t rx = 0; rx < subW; ++rx) {
                            if (row32[rx] == kLfbSentinel32) continue;
                            dRow[rx] = static_cast<uint16_t>((row32[rx] >> 16) & 0xFFFFu);
                            anyDepth = true;
                        }
                    }
                    if (anyDepth) {
                        b->WriteLFB(2u, subMinX, subMinY, subW, subH, subW * 2u, 0xFu,
                                    auxDepth.data(), refDepth.data(), LfbPipelineConfig{});
                    }
                }
                b->WriteLFB(slot.buffer, subMinX, subMinY, subW,
                            subH, stride, srcFmt, stagingData + bandOffset,
                            origData + bandOffset, submitConfig);
            }
            resetBandSpan(band, fullSpanW);
        }
    } else { // GR_ORIGIN_LOWER_LEFT: map tight [minX..maxX] x [startY..endY] to top-down dstY
        for (const auto& band : dirtyBands) {
            const uint32_t fullSpanW = band.maxX - band.minX + 1u;
            const uint32_t bandRows = band.endY - band.startY + 1u;
            const uint32_t dstYTop = height - 1u - band.endY;
            const uint32_t subMinX = std::max(band.minX, clipMinX);
            const uint32_t subMaxXExcl = std::min(band.maxX + 1u, clipMaxX);
            const uint32_t subMinY = std::max(dstYTop, clipMinY);
            const uint32_t subMaxYExcl = std::min(dstYTop + bandRows, clipMaxY);
            if (subMinX < subMaxXExcl && subMinY < subMaxYExcl) {
                const uint32_t subW = subMaxXExcl - subMinX;
                const uint32_t subH = subMaxYExcl - subMinY;
                const size_t subRowBytes = static_cast<size_t>(subW) * pixelSize;
                const size_t bandBytes = static_cast<size_t>(subH) * subRowBytes;
                if (slot.flipScratch.size() < bandBytes) {
                    slot.flipScratch.resize(bandBytes);
                }
                const size_t xByteOffset = static_cast<size_t>(subMinX) * pixelSize;
                for (uint32_t r = 0; r < subH; ++r) {
                    const uint32_t topY = subMinY + r;
                    const uint32_t guestRow = height - 1u - topY;
                    const uint8_t* srcRow =
                        stagingData + static_cast<size_t>(guestRow) * stride + xByteOffset;
                    uint8_t* dstRow =
                        slot.flipScratch.data() + static_cast<size_t>(r) * subRowBytes;
                    std::memcpy(dstRow, srcRow, subRowBytes);
                }
                TelemetryManager::GetInstance().RecordLfbWrite(bandBytes);
                b->WriteLFB(slot.buffer, subMinX, subMinY, subW, subH,
                            static_cast<int32_t>(subRowBytes), srcFmt,
                            slot.flipScratch.data(), origData, config);
            }
            resetBandSpan(band, fullSpanW);
        }
    }

    slot.coalescedFromDeferred = false;
    RefreshCoalescedPipelineFlag_Locked();
    if (!keepLocked) {
        // Every modified row has been restored to sentinel; next Lock() of the
        // same resolution/mode can skip the full-buffer sentinel memcpy.
        slot.stagingClean = true;
    }
    return true;
}

bool LfbManager::FlushSlotDeferred_Locked(WriteLockState& slot) {
    if (!slot.hasDeferredWrites) return false;
    const bool ok = SubmitWriteLock_Locked(slot, slot.deferredConfig, /*keepLocked=*/false);
    slot.hasDeferredWrites = false;
    RefreshDeferredWriteFlag_Locked();
    return ok;
}

bool LfbManager::FlushDeferredWriteLocks_Locked() {
    bool anyFlushed = false;
    for (auto& slot : m_writeLocks) {
        if (slot.hasDeferredWrites) {
            anyFlushed |= FlushSlotDeferred_Locked(slot);
        }
    }
    RefreshDeferredWriteFlag_Locked();
    return anyFlushed;
}

bool LfbManager::FlushDeferredWriteLocks() {
    if (!s_hasDeferredWrites.load(std::memory_order_acquire)) {
        return false;
    }
    GLIDE_CPU_SCOPE(CpuBucket::Lfb);
    std::lock_guard<std::mutex> lock(m_mutex);
    return FlushDeferredWriteLocks_Locked();
}

bool LfbManager::Unlock(uint32_t type, uint32_t buffer,
                        const LfbPipelineConfig& config,
                        bool allowOpaqueDefer) {
    GLIDE_CPU_SCOPE(CpuBucket::Lfb);
    std::lock_guard<std::mutex> lock(m_mutex);
    if (IsWriteLockType(type)) {
        const uint32_t slotIdx = WriteSlotForBuffer(buffer);
        WriteLockState& slot = m_writeLocks[slotIdx];
        if (!slot.isLocked) {
            // Backward-compatible fallback: if a caller unlocked an alias buffer
            // when exactly one write slot is active, release that slot cleanly.
            WriteLockState* singleActive = nullptr;
            uint32_t activeCount = 0;
            for (auto& s : m_writeLocks) {
                if (s.isLocked) {
                    singleActive = &s;
                    ++activeCount;
                }
            }
            if (activeCount == 1 && singleActive != nullptr && buffer < 2u &&
                singleActive->buffer < 2u) {
                const bool ok = SubmitWriteLock_Locked(*singleActive, config, /*keepLocked=*/false);
                singleActive->isLocked = false;
                singleActive->coalescedFromDeferred = false;
                singleActive->lockCount = 0;
                RefreshWriteLockedFlag_Locked();
                RefreshCoalescedPipelineFlag_Locked();
                return ok;
            }
            GLIDE_LOG(WARN, "LFB", "LfbManager::Unlock: No active LFB write lock found!");
            return false;
        }
        if (slot.lockCount > 1u) {
            --slot.lockCount;
            // Flush modified bands immediately so interleaved graphics / locks see
            // inner writes in order, while keeping the outer lock pointer live.
            const bool ok = SubmitWriteLock_Locked(slot, config, /*keepLocked=*/true);
            GLIDE_LOG(DEBUG, "LFB", "LfbManager: unlocked nested write buffer=" << buffer
                      << " (remaining depth=" << slot.lockCount << ") ok=" << ok);
            return ok;
        }
        if (allowOpaqueDefer && IsEffectivelyOpaque(config) &&
            slot.buffer != kLfbBufferFront) {
            slot.deferredConfig = config;
            slot.hasDeferredWrites = true;
            slot.isLocked = false;
            slot.coalescedFromDeferred = false;
            slot.lockCount = 0;
            RefreshWriteLockedFlag_Locked();
            RefreshDeferredWriteFlag_Locked();
            RefreshCoalescedPipelineFlag_Locked();
            GLIDE_LOG(DEBUG, "LFB", "LfbManager: deferred write unlock buffer=" << buffer
                      << " (type=" << type << ")");
            return true;
        }
        const bool ok = SubmitWriteLock_Locked(slot, config, /*keepLocked=*/false);
        slot.isLocked = false;
        slot.coalescedFromDeferred = false;
        slot.lockCount = 0;
        RefreshWriteLockedFlag_Locked();
        RefreshCoalescedPipelineFlag_Locked();
        GLIDE_LOG(DEBUG, "LFB", "LfbManager: unlocked write buffer=" << buffer << " (type=" << type << ") ok=" << ok);
        return ok;
    }

    if (!m_readLock.isLocked) {
        // Fallback: if caller mismatched unlock type while a write lock is active,
        // avoid leaving a dangling lock.
        const uint32_t slotIdx = WriteSlotForBuffer(buffer);
        if (m_writeLocks[slotIdx].isLocked && m_writeLocks[slotIdx].buffer == buffer) {
            m_writeLocks[slotIdx].isLocked = false;
            m_writeLocks[slotIdx].coalescedFromDeferred = false;
            m_writeLocks[slotIdx].lockCount = 0;
            RefreshWriteLockedFlag_Locked();
            RefreshCoalescedPipelineFlag_Locked();
            return true;
        }
        GLIDE_LOG(WARN, "LFB", "LfbManager::Unlock: No active LFB read lock found!");
        return false;
    }

    m_readLock.isLocked = false;
    GLIDE_LOG(DEBUG, "LFB", "LfbManager: unlocked read buffer=" << buffer << " (type=" << type << ") successfully.");
    return true;
}

bool LfbManager::FlushActiveWriteLock(const LfbPipelineConfig& config) {
    if (!m_writeLocked.load(std::memory_order_acquire) &&
        !s_hasDeferredWrites.load(std::memory_order_acquire)) {
        return false;
    }
    GLIDE_CPU_SCOPE(CpuBucket::Lfb);
    std::lock_guard<std::mutex> lock(m_mutex);
    bool anyFlushed = false;
    for (auto& slot : m_writeLocks) {
        if (slot.isLocked) {
            LfbPipelineConfig slotCfg = config;
            slotCfg.pixelPipeline = slot.pixelPipeline;
            anyFlushed |= SubmitWriteLock_Locked(slot, slotCfg, /*keepLocked=*/true);
        } else if (slot.hasDeferredWrites) {
            anyFlushed |= FlushSlotDeferred_Locked(slot);
        }
    }
    RefreshWriteLockedFlag_Locked();
    RefreshDeferredWriteFlag_Locked();
    RefreshCoalescedPipelineFlag_Locked();
    return anyFlushed;
}

bool LfbManager::ReconfigureActiveWriteLock(uint32_t buffer, uint32_t newWriteMode,
                                            uint32_t newOrigin, bool newPixelPipeline,
                                            const LfbPipelineConfig& flushConfig) {
    GLIDE_CPU_SCOPE(CpuBucket::Lfb);
    std::lock_guard<std::mutex> lock(m_mutex);
    const uint32_t slotIdx = WriteSlotForBuffer(buffer);
    WriteLockState& slot = m_writeLocks[slotIdx];
    if (!slot.isLocked) {
        return false;
    }

    const uint32_t resolvedMode = (newWriteMode == 0xFFu) ? 0u : newWriteMode;
    const uint32_t newPixelSize = PixelSizeForWriteMode(resolvedMode);
    if (newPixelSize == 0u || newPixelSize != slot.pixelSize) {
        return false;
    }

    if (slot.writeMode == resolvedMode && slot.origin == newOrigin &&
        slot.pixelPipeline == newPixelPipeline) {
        return true;
    }

    // Flush any pending writes under the previous mode/origin/bypass state
    // before switching interpretation of the staging pointer in-place.
    LfbPipelineConfig prevCfg = flushConfig;
    prevCfg.pixelPipeline = slot.pixelPipeline;
    SubmitWriteLock_Locked(slot, prevCfg, /*keepLocked=*/true);

    slot.writeMode = resolvedMode;
    slot.origin = newOrigin;
    slot.pixelPipeline = newPixelPipeline;
    return true;
}

void LfbManager::Reset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& slot : m_writeLocks) {
        slot.isLocked = false;
        slot.hasDeferredWrites = false;
        slot.coalescedFromDeferred = false;
        slot.lockCount = 0;
        slot.stagingClean = false;
    }
    m_readLock.isLocked = false;
    m_readLock.cacheValid = false;
    m_readLock.cachedGen = 0u;
    m_writeLocked.store(false, std::memory_order_release);
    s_hasDeferredWrites.store(false, std::memory_order_release);
    s_hasCoalescedPipelineLock.store(false, std::memory_order_release);
}

} // namespace GlideWrapper
