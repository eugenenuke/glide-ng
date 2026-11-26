#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace GlideWrapper {

/// Pure-C++ offset sub-allocator managing a contiguous byte range with
/// alignment, splitting, and adjacent free-block coalescing. Intentionally free
/// of Vulkan headers so unit tests can exercise it directly without breaking
/// Vulkan PCH isolation.
class SlabFreeList {
 public:
  SlabFreeList() = default;
  explicit SlabFreeList(uint64_t capacity) { Reset(capacity); }

  void Reset(uint64_t capacity) {
    m_freeByOffset.clear();
    m_freeBySize.clear();
    m_capacity = capacity;
    m_usedBytes = 0;
    if (capacity > 0) {
      m_freeByOffset.emplace(0, capacity);
      m_freeBySize.emplace(capacity, 0);
    }
  }

  /// Allocate `size` bytes aligned up to `alignment`. Returns false if no free
  /// span accommodates the aligned range.
  bool Allocate(uint64_t size, uint64_t alignment, uint64_t& outOffset) {
    if (size == 0 || m_capacity == 0) {
      return false;
    }
    const uint64_t align = std::max<uint64_t>(1, alignment);

    for (auto it = m_freeBySize.lower_bound({size, 0});
         it != m_freeBySize.end(); ++it) {
      const uint64_t blkSize = it->first;
      const uint64_t blkOffset = it->second;
      uint64_t alignedOffset = 0;
      if (!AlignUpSafe(blkOffset, align, alignedOffset)) {
        continue;
      }
      const uint64_t blkEnd = blkOffset + blkSize;
      if (alignedOffset > blkEnd || blkEnd - alignedOffset < size) {
        continue;
      }

      const uint64_t prefix = alignedOffset - blkOffset;
      const uint64_t allocEnd = alignedOffset + size;
      const uint64_t suffix = blkEnd - allocEnd;

      m_freeBySize.erase(it);
      m_freeByOffset.erase(blkOffset);

      if (prefix > 0) {
        m_freeByOffset.emplace(blkOffset, prefix);
        m_freeBySize.emplace(prefix, blkOffset);
      }
      if (suffix > 0) {
        m_freeByOffset.emplace(allocEnd, suffix);
        m_freeBySize.emplace(suffix, allocEnd);
      }

      m_usedBytes += size;
      outOffset = alignedOffset;
      return true;
    }

    return false;
  }

  /// Return a previously allocated `[offset, offset + size)` span and coalesce
  /// with any physically adjacent preceding or following free blocks.
  bool Free(uint64_t offset, uint64_t size) {
    if (size == 0 || size > m_usedBytes || offset > m_capacity ||
        size > m_capacity - offset) {
      return false;
    }

    auto nextIt = m_freeByOffset.lower_bound(offset);
    if (nextIt != m_freeByOffset.end() && offset + size > nextIt->first) {
      return false;
    }
    if (nextIt != m_freeByOffset.begin()) {
      auto prevIt = std::prev(nextIt);
      if (prevIt->first + prevIt->second > offset) {
        return false;
      }
    }

    uint64_t mergedOffset = offset;
    uint64_t mergedSize = size;

    if (nextIt != m_freeByOffset.begin()) {
      auto prevIt = std::prev(nextIt);
      if (prevIt->first + prevIt->second == mergedOffset) {
        mergedOffset = prevIt->first;
        mergedSize += prevIt->second;
        m_freeBySize.erase({prevIt->second, prevIt->first});
        m_freeByOffset.erase(prevIt);
      }
    }

    if (nextIt != m_freeByOffset.end() &&
        mergedOffset + mergedSize == nextIt->first) {
      mergedSize += nextIt->second;
      m_freeBySize.erase({nextIt->second, nextIt->first});
      m_freeByOffset.erase(nextIt);
    }

    m_freeByOffset.emplace(mergedOffset, mergedSize);
    m_freeBySize.emplace(mergedSize, mergedOffset);
    m_usedBytes -= size;
    return true;
  }

  uint64_t Capacity() const { return m_capacity; }
  uint64_t UsedBytes() const { return m_usedBytes; }
  uint64_t FreeBytes() const { return m_capacity - m_usedBytes; }
  size_t FreeBlockCount() const { return m_freeByOffset.size(); }
  uint64_t LargestFreeBlock() const {
    return m_freeBySize.empty() ? 0 : m_freeBySize.rbegin()->first;
  }
  bool IsEmpty() const { return m_usedBytes == 0; }

 private:
  static bool AlignUpSafe(uint64_t value, uint64_t align, uint64_t& out) {
    if ((align & (align - 1)) == 0) {
      const uint64_t mask = align - 1;
      if (value > std::numeric_limits<uint64_t>::max() - mask) {
        return false;
      }
      out = (value + mask) & ~mask;
      return true;
    }
    const uint64_t rem = value % align;
    if (rem == 0) {
      out = value;
      return true;
    }
    const uint64_t add = align - rem;
    if (value > std::numeric_limits<uint64_t>::max() - add) {
      return false;
    }
    out = value + add;
    return true;
  }

  uint64_t m_capacity{0};
  uint64_t m_usedBytes{0};
  std::map<uint64_t, uint64_t> m_freeByOffset;
  std::set<std::pair<uint64_t, uint64_t>> m_freeBySize;
};

}  // namespace GlideWrapper
