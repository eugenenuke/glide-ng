#pragma once

#include <vulkan/vulkan.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "backends/vulkan/VulkanSubAllocator.h"

namespace GlideWrapper {

class VulkanTextureMemoryPool;

/// RAII handle representing either a sub-allocated slice inside a shared
/// device-local VulkanTextureMemoryPool slab or a dedicated
/// vk::UniqueDeviceMemory for oversized images.
class TextureMemoryHandle {
 public:
  TextureMemoryHandle() = default;
  TextureMemoryHandle(const TextureMemoryHandle&) = delete;
  TextureMemoryHandle& operator=(const TextureMemoryHandle&) = delete;

  TextureMemoryHandle(TextureMemoryHandle&& other) noexcept {
    MoveFrom(std::move(other));
  }
  TextureMemoryHandle& operator=(TextureMemoryHandle&& other) noexcept {
    if (this != &other) {
      reset();
      MoveFrom(std::move(other));
    }
    return *this;
  }
  ~TextureMemoryHandle() { reset(); }

  explicit operator bool() const {
    return static_cast<bool>(m_dedicated) || (m_pool != nullptr && m_valid);
  }

  vk::DeviceMemory memory() const {
    return m_dedicated ? m_dedicated.get() : m_backingMemory;
  }
  vk::DeviceSize offset() const { return m_offset; }
  bool isDedicated() const { return static_cast<bool>(m_dedicated); }

  void reset();

 private:
  friend class VulkanTextureMemoryPool;

  void MoveFrom(TextureMemoryHandle&& other) noexcept {
    m_pool = other.m_pool;
    m_backingMemory = other.m_backingMemory;
    m_slabIndex = other.m_slabIndex;
    m_offset = other.m_offset;
    m_size = other.m_size;
    m_valid = other.m_valid;
    m_dedicated = std::move(other.m_dedicated);

    other.m_pool = nullptr;
    other.m_backingMemory = vk::DeviceMemory{};
    other.m_slabIndex = 0;
    other.m_offset = 0;
    other.m_size = 0;
    other.m_valid = false;
  }

  VulkanTextureMemoryPool* m_pool{nullptr};
  vk::DeviceMemory m_backingMemory{};
  uint32_t m_slabIndex{0};
  vk::DeviceSize m_offset{0};
  vk::DeviceSize m_size{0};
  bool m_valid{false};
  vk::UniqueDeviceMemory m_dedicated;
};

/// Sub-allocator for device-local sampled texture images, pooling 16 MiB
/// (8 MiB on 32-bit) VkDeviceMemory slabs to avoid per-texture kernel/driver
/// memory allocation overhead under high-churn workloads.
class VulkanTextureMemoryPool {
 public:
  static constexpr vk::DeviceSize kDefaultSlabBytes =
      (sizeof(void*) <= 4) ? (8ull * 1024ull * 1024ull)
                           : (16ull * 1024ull * 1024ull);

  VulkanTextureMemoryPool() = default;
  VulkanTextureMemoryPool(const VulkanTextureMemoryPool&) = delete;
  VulkanTextureMemoryPool& operator=(const VulkanTextureMemoryPool&) = delete;

  void Initialize(vk::Device device) {
    Reset();
    m_device = device;
  }

  void Reset() {
    m_slabs.clear();
    m_device = vk::Device{};
    m_dedicatedFallbackCount = 0;
  }

  TextureMemoryHandle Allocate(const vk::MemoryRequirements& memReqs,
                               uint32_t memoryTypeIndex) {
    TextureMemoryHandle handle;
    if (!m_device || memReqs.size == 0) {
      return handle;
    }

    const vk::DeviceSize align = std::max<vk::DeviceSize>(
        memReqs.alignment, static_cast<vk::DeviceSize>(256u));

    if (memReqs.size > kDefaultSlabBytes / 2u) {
      return AllocateDedicated(memReqs.size, memoryTypeIndex);
    }

    uint64_t subOffset = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_slabs.size()); ++i) {
      auto& slab = m_slabs[i];
      if (!slab.memory || slab.memoryTypeIndex != memoryTypeIndex) {
        continue;
      }
      if (slab.freeList.Allocate(static_cast<uint64_t>(memReqs.size),
                                 static_cast<uint64_t>(align), subOffset)) {
        handle.m_pool = this;
        handle.m_backingMemory = slab.memory.get();
        handle.m_slabIndex = i;
        handle.m_offset = static_cast<vk::DeviceSize>(subOffset);
        handle.m_size = memReqs.size;
        handle.m_valid = true;
        return handle;
      }
    }

    uint32_t slabIdx = static_cast<uint32_t>(m_slabs.size());
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_slabs.size()); ++i) {
      if (!m_slabs[i].memory) {
        slabIdx = i;
        break;
      }
    }

    SlabEntry newSlab;
    newSlab.memoryTypeIndex = memoryTypeIndex;
    newSlab.memory = m_device.allocateMemoryUnique(
        vk::MemoryAllocateInfo(kDefaultSlabBytes, memoryTypeIndex));
    newSlab.freeList.Reset(static_cast<uint64_t>(kDefaultSlabBytes));

    if (!newSlab.freeList.Allocate(static_cast<uint64_t>(memReqs.size),
                                   static_cast<uint64_t>(align), subOffset)) {
      return AllocateDedicated(memReqs.size, memoryTypeIndex);
    }

    if (slabIdx == m_slabs.size()) {
      m_slabs.push_back(std::move(newSlab));
    } else {
      m_slabs[slabIdx] = std::move(newSlab);
    }

    handle.m_pool = this;
    handle.m_backingMemory = m_slabs[slabIdx].memory.get();
    handle.m_slabIndex = slabIdx;
    handle.m_offset = static_cast<vk::DeviceSize>(subOffset);
    handle.m_size = memReqs.size;
    handle.m_valid = true;
    return handle;
  }

  size_t ActiveSlabCount() const {
    size_t count = 0;
    for (const auto& slab : m_slabs) {
      if (slab.memory) ++count;
    }
    return count;
  }

  uint64_t TotalCommittedBytes() const {
    uint64_t total = 0;
    for (const auto& slab : m_slabs) {
      if (slab.memory) total += slab.freeList.Capacity();
    }
    return total;
  }

  uint64_t DedicatedFallbackCount() const { return m_dedicatedFallbackCount; }

 private:
  friend class TextureMemoryHandle;

  struct SlabEntry {
    uint32_t memoryTypeIndex{0};
    vk::UniqueDeviceMemory memory;
    SlabFreeList freeList;
  };

  TextureMemoryHandle AllocateDedicated(vk::DeviceSize size,
                                        uint32_t memoryTypeIndex) {
    TextureMemoryHandle handle;
    handle.m_dedicated = m_device.allocateMemoryUnique(
        vk::MemoryAllocateInfo(size, memoryTypeIndex));
    handle.m_size = size;
    ++m_dedicatedFallbackCount;
    return handle;
  }

  void FreeSlice(uint32_t slabIndex, vk::DeviceSize offset,
                 vk::DeviceSize size) {
    if (slabIndex >= m_slabs.size()) return;
    auto& slab = m_slabs[slabIndex];
    if (!slab.memory) return;
    slab.freeList.Free(static_cast<uint64_t>(offset),
                       static_cast<uint64_t>(size));

    if (slab.freeList.IsEmpty()) {
      size_t sameTypeActive = 0;
      for (const auto& s : m_slabs) {
        if (s.memory && s.memoryTypeIndex == slab.memoryTypeIndex) {
          ++sameTypeActive;
        }
      }
      if (sameTypeActive > 1) {
        slab.memory.reset();
        slab.freeList.Reset(0);
      }
    }
  }

  vk::Device m_device{};
  std::vector<SlabEntry> m_slabs;
  uint64_t m_dedicatedFallbackCount{0};
};

inline void TextureMemoryHandle::reset() {
  if (m_dedicated) {
    m_dedicated.reset();
  } else if (m_pool && m_valid) {
    m_pool->FreeSlice(m_slabIndex, m_offset, m_size);
  }
  m_pool = nullptr;
  m_backingMemory = vk::DeviceMemory{};
  m_slabIndex = 0;
  m_offset = 0;
  m_size = 0;
  m_valid = false;
}

}  // namespace GlideWrapper
