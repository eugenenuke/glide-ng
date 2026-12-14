#pragma once

#include "core/IGraphicsBackend.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>
#include <mutex>
#include <cstring>

namespace GlideWrapper {

class LfbManager {
public:
    static LfbManager& GetInstance() {
        static LfbManager instance;
        return instance;
    }

    // Glide 2.x/3.x lock type bitmask:
    //   GR_LFB_READ_ONLY = 0x00, GR_LFB_WRITE_ONLY = 0x01,
    //   GR_LFB_WRITE_ONLY_EXPLICIT_EXT = 0x02, GR_LFB_NOIDLE = 0x10.
    static constexpr bool IsWriteLockType(uint32_t type) {
        const uint32_t baseType = type & 0x0Fu;
        return baseType == 1u || baseType == 2u;
    }

    // Resolve pixel byte width from Glide 2.x/3.x GR_LFBWRITEMODE_* values:
    //   2 BPP: 565 (0x0), 555 (0x1), 1555 (0x2), ZA16 (0xf)
    //   4 BPP: 888 (0x4), 8888 (0x5), 565_DEPTH (0xc), 555_DEPTH (0xd),
    //          1555_DEPTH (0xe)
    static constexpr uint32_t PixelSizeForWriteMode(uint32_t writeMode) {
        switch (writeMode) {
            case 0x0:
            case 0x1:
            case 0x2:
            case 0xf:
                return 2u;
            case 0x4:
            case 0x5:
            case 0xc:
            case 0xd:
            case 0xe:
                return 4u;
            default:
                return 0u;
        }
    }

    static constexpr uint32_t kBlendZero = 0u;
    static constexpr uint32_t kBlendOne = 4u;

    // A pixelPipeline=true lock with chromakey disabled and opaque ONE/ZERO RGB
    // blending produces bit-identical output to a bypassed write, so consecutive
    // non-front locks can safely defer and coalesce in stagingBuffer.
    static constexpr bool IsEffectivelyOpaque(const LfbPipelineConfig& cfg) noexcept {
        return !cfg.pixelPipeline ||
               (!cfg.chromakeyEnabled &&
                cfg.rgbSrcBlend == kBlendOne &&
                cfg.rgbDstBlend == kBlendZero);
    }

    template <typename LfbInfoType>
    bool Lock(uint32_t type, uint32_t buffer, uint32_t writeMode, uint32_t origin,
              bool pixelPipeline, LfbInfoType* info,
              uint32_t forcedStridePixels = 0,
              bool pixelPipelineIsOpaque = false) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!info) return false;

        auto* b = GetActiveBackend();
        if (!b) return false;

        const uint32_t width = GetBackendWidth();
        const uint32_t height = GetBackendHeight();

        uint32_t resolvedMode = writeMode;
        if (resolvedMode == 0xFF) { // GR_LFBWRITEMODE_ANY
            resolvedMode = 0;      // GR_LFBWRITEMODE_565
        }

        uint32_t pixelSize = PixelSizeForWriteMode(resolvedMode);
        if (pixelSize == 0u) {
            LogErrorUnsupportedWriteMode(writeMode);
            return false;
        }

        const uint32_t stridePixels =
            (forcedStridePixels > width) ? forcedStridePixels : width;
        const uint32_t stride = stridePixels * pixelSize;
        const size_t byteSize = static_cast<size_t>(stride) * height;
        // Authentic 3dfx SST-1/CVG linear framebuffers map a full vertical
        // aperture past the last visible scanline (1024 rows: 2 MiB @ 16-bit,
        // 4 MiB @ 32-bit). Keep a trailing guard region on the backing staging
        // vector so guest off-by-one loops (e.g. writing y == height), unclipped
        // HUD/cockpit blits, or tile-rounded clears past the bottom edge cannot
        // corrupt adjacent heap chunks. `originalBuffer` and dirty-band upload
        // remain strictly bounded to the visible `byteSize = stride * height`.
        const uint32_t minApertureRows =
            (forcedStridePixels >= 1024u) ? 1024u : (height + 64u);
        const uint32_t allocRows = std::max(height + 64u, minApertureRows);
        const size_t allocBytes = static_cast<size_t>(stride) * allocRows;

        if (IsWriteLockType(type)) {
            const uint32_t slotIdx = WriteSlotForBuffer(buffer);
            for (uint32_t i = 0; i < kNumWriteLockSlots; ++i) {
                if (i != slotIdx && m_writeLocks[i].hasDeferredWrites) {
                    FlushSlotDeferred_Locked(m_writeLocks[i]);
                }
            }
            WriteLockState& slot = m_writeLocks[slotIdx];

            // Re-entrant nested lock on the SAME buffer & format (e.g.
            // Archimedean Dynasty locks BACKBUFFER, calls nested sub-locks to
            // draw HUD lines/text, then unwinds unlocks). Preserve already-
            // written pixels instead of resetting to the sentinel buffer!
            if (slot.isLocked && slot.lockCount > 0 &&
                slot.width == width && slot.height == height &&
                slot.stride == stride && slot.writeMode == resolvedMode &&
                slot.origin == origin &&
                slot.stagingBuffer.size() >= allocBytes) {
                ++slot.lockCount;
                slot.pixelPipeline = slot.pixelPipeline || pixelPipeline;
                info->size = sizeof(*info);
                info->writeMode = static_cast<decltype(info->writeMode)>(resolvedMode);
                info->origin = static_cast<decltype(info->origin)>(origin);
                info->strideInBytes = slot.stride;
                info->lfbPtr = slot.stagingBuffer.data();
                LogLockSuccess(type, buffer, writeMode, origin, byteSize);
                return true;
            }

            if (slot.isLocked && slot.lockCount > 0) {
                // Rare format/origin switch while locked: commit prior bytes
                // before re-initializing the staging buffer.
                LfbPipelineConfig flushCfg;
                flushCfg.pixelPipeline = slot.pixelPipeline;
                SubmitWriteLock_Locked(slot, flushCfg, /*keepLocked=*/false);
            }

            if (!slot.isLocked && slot.hasDeferredWrites) {
                const bool incomingOpaque = !pixelPipeline || pixelPipelineIsOpaque;
                const bool canCoalesce =
                    incomingOpaque && IsEffectivelyOpaque(slot.deferredConfig) &&
                    slot.buffer == buffer &&
                    slot.width == width && slot.height == height &&
                    slot.stride == stride && slot.writeMode == resolvedMode &&
                    slot.origin == origin &&
                    slot.stagingBuffer.size() >= allocBytes;
                if (canCoalesce) {
                    slot.hasDeferredWrites = false;
                    slot.isLocked = true;
                    slot.coalescedFromDeferred = true;
                    slot.lockCount = 1u;
                    slot.type = type;
                    slot.pixelPipeline = pixelPipeline;
                    slot.stagingClean = false;
                    m_writeLocked.store(true, std::memory_order_release);
                    RefreshDeferredWriteFlag_Locked();
                    RefreshCoalescedPipelineFlag_Locked();
                    info->size = sizeof(*info);
                    info->writeMode = static_cast<decltype(info->writeMode)>(resolvedMode);
                    info->origin = static_cast<decltype(info->origin)>(origin);
                    info->strideInBytes = slot.stride;
                    info->lfbPtr = slot.stagingBuffer.data();
                    LogLockSuccess(type, buffer, writeMode, origin, byteSize);
                    return true;
                }
                FlushSlotDeferred_Locked(slot);
            }

            slot.width = width;
            slot.height = height;
            slot.pixelSize = pixelSize;
            slot.stride = stride;

            // Fill with a non-black, non-cyan sentinel instead of performing a
            // synchronous GPU ReadLFB stall (write-only locks may only be
            // written, never read, per the Glide 2.x/3.x specification).
            // Reuse the existing sentinel reference buffer and already-cleaned
            // staging buffer across frames of the same resolution/format.
            if (slot.originalBuffer.size() != byteSize ||
                slot.originalSentinelPixelSize != pixelSize) {
                slot.originalBuffer.resize(byteSize);
                FillSentinel(slot.originalBuffer.data(), stridePixels * height, pixelSize);
                slot.originalSentinelPixelSize = pixelSize;
                slot.stagingClean = false;
            }
            if (!slot.stagingClean || slot.stagingBuffer.size() < allocBytes) {
                slot.stagingBuffer.resize(allocBytes, 0u);
                std::memcpy(slot.stagingBuffer.data(),
                            slot.originalBuffer.data(), byteSize);
            }
            // Staging buffer is now handed to the guest and may be modified.
            slot.stagingClean = false;

            info->size = sizeof(*info);
            info->writeMode = static_cast<decltype(info->writeMode)>(resolvedMode);
            info->origin = static_cast<decltype(info->origin)>(origin);
            info->strideInBytes = slot.stride;
            info->lfbPtr = slot.stagingBuffer.data();

            slot.isLocked = true;
            slot.coalescedFromDeferred = false;
            slot.lockCount = (slot.lockCount > 0) ? (slot.lockCount + 1u) : 1u;
            slot.type = type;
            slot.buffer = buffer;
            slot.writeMode = resolvedMode;
            slot.origin = origin;
            slot.pixelPipeline = pixelPipeline;
            m_writeLocked.store(true, std::memory_order_release);
            RefreshCoalescedPipelineFlag_Locked();

            LogLockSuccess(type, buffer, writeMode, origin, byteSize);
            return true;
        }

        // Flush any deferred non-front write locks before readback so
        // read-only locks observe all prior unlocked writes.
        FlushDeferredWriteLocks_Locked();

        uint32_t directStride = 0u;
        if (const void* directPtr = AcquireBackendDirectLfbReadPtr(
                buffer, origin, pixelSize, stridePixels, directStride);
            directPtr != nullptr && directStride >= stride) {
            m_readLock.width = width;
            m_readLock.height = height;
            m_readLock.pixelSize = pixelSize;
            m_readLock.stride = directStride;
            m_readLock.origin = origin;
            m_readLock.buffer = buffer;
            m_readLock.cacheValid = false;
            m_readLock.cachedGen = 0u;
            m_readLock.isLocked = true;

            info->size = sizeof(*info);
            info->writeMode = static_cast<decltype(info->writeMode)>(resolvedMode);
            info->origin = static_cast<decltype(info->origin)>(origin);
            info->strideInBytes = directStride;
            info->lfbPtr = const_cast<void*>(directPtr);
            LogLockSuccess(type, buffer, writeMode, origin, byteSize);
            return true;
        }

        // Read-only lock uses an independent staging buffer so it never
        // disturbs a persistent write-only lock pointer (e.g. DOSBox LFB map).
        const uint64_t genBefore = GetBackendLfbReadGeneration(buffer);
        const bool geometryMatches =
            (m_readLock.width == width && m_readLock.height == height &&
             m_readLock.pixelSize == pixelSize && m_readLock.stride == stride &&
             m_readLock.stagingBuffer.size() >= allocBytes);
        const bool cacheHit =
            (genBefore != 0u && m_readLock.cacheValid &&
             m_readLock.cachedGen == genBefore &&
             m_readLock.buffer == buffer &&
             m_readLock.origin == origin &&
             geometryMatches);

        if (!cacheHit) {
            if (!geometryMatches) {
                m_readLock.stagingBuffer.assign(allocBytes, 0u);
            }

            // Use packed intermediate copy only when reading 16-bit color with
            // a wide padded stride (>= width * 4), so CpuLfbStaging's stride-
            // based 16/32-bit heuristic never misclassifies it as 32-bit BGRA.
            const bool needsPackedRead =
                (buffer != kLfbBufferAux) && (stridePixels > width) &&
                (pixelSize == 2u) && (stride >= width * 4u);
            if (needsPackedRead) {
                const uint32_t packedStride = width * pixelSize;
                const size_t packedBytes =
                    static_cast<size_t>(packedStride) * height;
                if (m_readLock.packedScratch.size() < packedBytes) {
                    m_readLock.packedScratch.resize(packedBytes, 0u);
                }
                ReadLFBData(buffer, width, height, packedStride,
                            m_readLock.packedScratch.data(), pixelSize == 4u);
                for (uint32_t y = 0; y < height; ++y) {
                    std::memcpy(
                        m_readLock.stagingBuffer.data() +
                            static_cast<size_t>(y) * stride,
                        m_readLock.packedScratch.data() +
                            static_cast<size_t>(y) * packedStride,
                        packedStride);
                }
            } else {
                ReadLFBData(buffer, width, height, stride,
                            m_readLock.stagingBuffer.data(), pixelSize == 4u);
            }

            if (origin == 1) { // GR_ORIGIN_LOWER_LEFT
                FlipRows(m_readLock.stagingBuffer.data(), height, stride);
            }

            m_readLock.width = width;
            m_readLock.height = height;
            m_readLock.pixelSize = pixelSize;
            m_readLock.stride = stride;
            m_readLock.origin = origin;
            m_readLock.buffer = buffer;

            const uint64_t genAfter = GetBackendLfbReadGeneration(buffer);
            m_readLock.cachedGen = genAfter;
            m_readLock.cacheValid = (genAfter != 0u);
        }

        info->size = sizeof(*info);
        info->writeMode = static_cast<decltype(info->writeMode)>(resolvedMode);
        info->origin = static_cast<decltype(info->origin)>(origin);
        info->strideInBytes = m_readLock.stride;
        info->lfbPtr = m_readLock.stagingBuffer.data();

        m_readLock.isLocked = true;

        LogLockSuccess(type, buffer, writeMode, origin, byteSize);
        return true;
    }

    bool Unlock(uint32_t type, uint32_t buffer, const LfbPipelineConfig& config,
                bool allowOpaqueDefer = true);

    static bool HasDeferredWrites() noexcept {
        return s_hasDeferredWrites.load(std::memory_order_acquire);
    }

    static bool HasCoalescedPipelineLock() noexcept {
        return s_hasCoalescedPipelineLock.load(std::memory_order_acquire);
    }

    // Flush any unlocked non-front LFB write locks that were deferred at Unlock()
    // so consecutive write bursts coalesce into a single staging scan & upload.
    bool FlushDeferredWriteLocks();

    // Flush any modified pixels from a persistent write-only lock (games like
    // Carmageddon lock BACK once at startup and never call grLfbUnlock) without
    // invalidating or reallocating the mapped lfbPtr.
    bool FlushActiveWriteLock(const LfbPipelineConfig& config);

    // Flush any pending writes under the active lock's current mode, then
    // switch writeMode/origin/pixelPipeline in-place while preserving the
    // mapped lfbPtr address (used by Glide 2.11 apps that cache
    // grLfbGetWritePtr() once and later call grLfbWriteMode/grLfbOrigin/
    // grLfbBypassMode). Returns false if the slot is not locked or if the
    // pixel byte size changed (e.g. 16-bit <-> 32-bit).
    bool ReconfigureActiveWriteLock(uint32_t buffer, uint32_t newWriteMode,
                                    uint32_t newOrigin, bool newPixelPipeline,
                                    const LfbPipelineConfig& flushConfig);

    // Clear lock flags when closing a window or shutting down Glide.
    void Reset();

    // Expose lock state for verification/telemetry and fast-path swap checks.
    bool IsLocked() const {
        return m_writeLocks[0].isLocked || m_writeLocks[1].isLocked ||
               m_writeLocks[2].isLocked || m_readLock.isLocked;
    }
    bool IsWriteLocked() const { return m_writeLocked.load(std::memory_order_acquire); }
    bool IsPixelPipeline(uint32_t buffer = 1u) const {
        const uint32_t slot = WriteSlotForBuffer(buffer);
        if (m_writeLocks[slot].isLocked) return m_writeLocks[slot].pixelPipeline;
        for (const auto& s : m_writeLocks) {
            if (s.isLocked) return s.pixelPipeline;
        }
        return false;
    }

private:
    static constexpr uint32_t kNumWriteLockSlots = 3u;  // 0=FRONT, 1=BACK, 2=AUX
    // Non-black, non-cyan sentinel values written into write-only staging buffers
    // so untouched pixels are detected via constant comparison without a GPU readback.
    static constexpr uint16_t kLfbSentinel16 = 0xF81Eu;
    static constexpr uint32_t kLfbSentinel32 = 0x01F800F7u;
    static constexpr uint32_t WriteSlotForBuffer(uint32_t buffer) {
        if (buffer == kLfbBufferFront) return kLfbBufferFront;
        if (buffer == kLfbBufferAux) return kLfbBufferAux;
        return kLfbBufferBack;
    }

    LfbManager() = default;
    ~LfbManager() = default;

    struct WriteLockState {
        bool isLocked{false};
        bool hasDeferredWrites{false};
        bool coalescedFromDeferred{false};
        LfbPipelineConfig deferredConfig{};
        uint32_t lockCount{0};
        uint32_t type{0};
        uint32_t buffer{0};
        uint32_t writeMode{0};
        uint32_t origin{0};
        bool pixelPipeline{false};
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> stagingBuffer;
        std::vector<uint8_t> originalBuffer;
        std::vector<uint8_t> flipScratch;
        uint32_t stride{0};
        uint32_t pixelSize{0};
        uint32_t originalSentinelPixelSize{0};
        bool stagingClean{false};
    };

    struct ReadLockState {
        bool isLocked{false};
        uint32_t buffer{0};
        uint32_t origin{0};
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> stagingBuffer;
        std::vector<uint8_t> packedScratch;
        uint32_t stride{0};
        uint32_t pixelSize{0};
        uint64_t cachedGen{0};
        bool cacheValid{false};
    };

    WriteLockState m_writeLocks[kNumWriteLockSlots];
    ReadLockState m_readLock;
    std::atomic<bool> m_writeLocked{false};
    inline static std::atomic<bool> s_hasDeferredWrites{false};
    inline static std::atomic<bool> s_hasCoalescedPipelineLock{false};
    mutable std::mutex m_mutex;

    // Helper functions implemented in LfbManager.cpp to hide backend dependencies
    void* GetActiveBackend();
    uint32_t GetBackendWidth();
    uint32_t GetBackendHeight();
    void ReadLFBData(uint32_t buffer, uint32_t width, uint32_t height, uint32_t stride, uint8_t* dest, bool dstIs32Bit);
    uint64_t GetBackendLfbReadGeneration(uint32_t buffer);
    const void* AcquireBackendDirectLfbReadPtr(uint32_t buffer, uint32_t origin,
                                               uint32_t pixelSize,
                                               uint32_t minStridePixels,
                                               uint32_t& outStrideBytes);
    void FlipRows(uint8_t* data, uint32_t height, uint32_t stride);
    static void FillSentinel(uint8_t* dst, uint32_t pixelCount, uint32_t pixelSize);
    bool SubmitWriteLock_Locked(WriteLockState& slot, const LfbPipelineConfig& config, bool keepLocked);
    bool FlushSlotDeferred_Locked(WriteLockState& slot);
    bool FlushDeferredWriteLocks_Locked();
    void RefreshWriteLockedFlag_Locked();
    void RefreshDeferredWriteFlag_Locked();
    void RefreshCoalescedPipelineFlag_Locked();
    void LogErrorUnsupportedWriteMode(uint32_t writeMode);
    void LogLockSuccess(uint32_t type, uint32_t buffer, uint32_t writeMode, uint32_t origin, size_t byteSize);
};

} // namespace GlideWrapper
