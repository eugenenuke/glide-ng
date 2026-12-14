#pragma once

#include <cstdint>
#include <cstring>
#include <dlfcn.h>

#include "core/BackendManager.h"
#include "core/IGraphicsBackend.h"
#include "core/LfbManager.h"

namespace GlideTestHelpers {

// Direct-linked 32-bit BGRA backbuffer/frontbuffer readback for Catch2 unit
// tests. Public grLfbReadRegion() is strictly 16-bit RGB565 per the authentic
// 3dfx Glide specification; tests needing lossless 32-bit BGRA readback use
// this helper instead.
inline int TestReadLfbRegion32(uint32_t srcBuf, uint32_t srcX, uint32_t srcY,
                               uint32_t srcWidth, uint32_t srcHeight,
                               uint32_t dstStride, void* dstData) {
  GlideWrapper::LfbManager::GetInstance().FlushDeferredWriteLocks();
  if (auto* b = GlideWrapper::BackendManager::GetInstance().GetBackend()) {
    return b->ReadLFB(srcBuf, srcX, srcY, srcWidth, srcHeight, dstStride,
                      dstData,
                      GlideWrapper::IGraphicsBackend::LfbReadFormat::Bgra32)
               ? 1
               : 0;
  }
  return 0;
}

// dlopen-safe 32-bit BGRA readback via authentic Glide grLfbLock(READ_ONLY,
// GR_LFBWRITEMODE_8888) for tests that dynamically load libglide2x.so or
// libglide3x.so.
inline int TestReadLfbRegion32Dl(void* dlHandle, uint32_t srcBuf, uint32_t srcX,
                                 uint32_t srcY, uint32_t srcWidth,
                                 uint32_t srcHeight, uint32_t dstStride,
                                 void* dstData) {
  if (!dlHandle || !dstData || srcWidth == 0u || srcHeight == 0u) return 0;
  struct RawLfbInfo {
    int size;
    void* lfbPtr;
    uint32_t strideInBytes;
    uint32_t writeMode;
    uint32_t origin;
  };
  using LockFn = int (*)(uint32_t, uint32_t, uint32_t, uint32_t, int,
                         RawLfbInfo*);
  using UnlockFn = int (*)(uint32_t, uint32_t);
  auto fnLock = reinterpret_cast<LockFn>(::dlsym(dlHandle, "grLfbLock"));
  auto fnUnlock = reinterpret_cast<UnlockFn>(::dlsym(dlHandle, "grLfbUnlock"));
  if (!fnLock || !fnUnlock) return 0;

  // GR_LFB_READ_ONLY = 0, GR_LFBWRITEMODE_8888 = 5, GR_ORIGIN_UPPER_LEFT = 0
  RawLfbInfo info{};
  info.size = static_cast<int>(sizeof(RawLfbInfo));
  if (!fnLock(0u, srcBuf, 5u, 0u, 0, &info) || !info.lfbPtr) return 0;

  const auto* srcBase = static_cast<const uint8_t*>(info.lfbPtr);
  auto* dstBase = static_cast<uint8_t*>(dstData);
  const size_t rowBytes = static_cast<size_t>(srcWidth) * 4u;
  for (uint32_t y = 0u; y < srcHeight; ++y) {
    const uint8_t* sRow =
        srcBase + static_cast<size_t>(srcY + y) * info.strideInBytes +
        static_cast<size_t>(srcX) * 4u;
    std::memcpy(dstBase + static_cast<size_t>(y) * dstStride, sRow, rowBytes);
  }
  fnUnlock(0u, srcBuf);
  return 1;
}

}  // namespace GlideTestHelpers
