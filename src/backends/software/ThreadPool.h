#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <condition_variable>
#include <mutex>
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <immintrin.h>
#endif

namespace GlideWrapper {

class ThreadPool {
 public:
  explicit ThreadPool(size_t numThreads)
      : m_slots(numThreads > 0 ? std::make_unique<WorkerSlot[]>(numThreads)
                               : nullptr),
        m_totalTasks(0),
        m_chunkSize(1),
        m_activeWorkers(0),
        m_completedThreads(0),
        m_mainWaiting(false),
        m_shutdown(false) {
#if defined(_WIN32)
    InitializeSRWLock(&m_endSrwLock);
    InitializeConditionVariable(&m_cvEnd);
#endif
    m_threads.reserve(numThreads);
    for (size_t i = 0; i < numThreads; ++i) {
      m_threads.emplace_back([this, i]() { WorkerLoop(i); });
    }
  }

  ~ThreadPool() {
#if defined(_WIN32)
    // During Win32 ExitProcess / DLL unload, CRT static destructors execute
    // while the OS loader lock is held and worker threads may already have been
    // terminated by the kernel. Joining inside RtlDllShutdownInProgress() can
    // deadlock or block on loader_section; detach only in that terminal case.
    using RtlShutdownFn = unsigned char(__stdcall*)();
    bool processTerminating = false;
    if (HMODULE ntdll = GetModuleHandleA("ntdll.dll")) {
      const FARPROC proc = GetProcAddress(ntdll, "RtlDllShutdownInProgress");
      RtlShutdownFn fn = nullptr;
      if (proc) {
        std::memcpy(&fn, &proc, sizeof(fn));
        if (fn() != 0) {
          processTerminating = true;
        }
      }
    }
    m_shutdown.store(true, std::memory_order_seq_cst);
    for (size_t i = 0; i < m_threads.size(); ++i) {
      WorkerSlot& slot = m_slots[i];
      AcquireSRWLockExclusive(&slot.srwLock);
      ReleaseSRWLockExclusive(&slot.srwLock);
      WakeConditionVariable(&slot.cvStart);
    }
    AcquireSRWLockExclusive(&m_endSrwLock);
    ReleaseSRWLockExclusive(&m_endSrwLock);
    WakeAllConditionVariable(&m_cvEnd);
    for (auto& t : m_threads) {
      if (!t.joinable()) continue;
      if (processTerminating) {
        t.detach();
      } else {
        t.join();
      }
    }
#else
    m_shutdown.store(true, std::memory_order_seq_cst);
    for (size_t i = 0; i < m_threads.size(); ++i) {
      WorkerSlot& slot = m_slots[i];
      {
        std::unique_lock<std::mutex> lock(slot.mutex);
      }
      slot.cvStart.notify_one();
    }
    {
      std::unique_lock<std::mutex> lock(m_endMutex);
    }
    m_cvEnd.notify_all();
    for (auto& t : m_threads) {
      if (t.joinable()) t.join();
    }
#endif
  }

  void ParallelFor(int totalTasks, const std::function<void(int)>& taskFunc,
                   size_t maxExtraWorkers = SIZE_MAX) {
    if (totalTasks <= 0) return;
    const size_t activeWorkers = std::min(
        std::min(m_threads.size(), maxExtraWorkers),
        static_cast<size_t>(totalTasks - 1));
    if (activeWorkers == 0) {
      for (int i = 0; i < totalTasks; ++i) {
        taskFunc(i);
      }
      return;
    }

    const int chunkSize = (totalTasks >= 64) ? 4 : 1;
    m_taskFunc = &taskFunc;
    m_nextTaskIndex.store(0, std::memory_order_relaxed);
    m_totalTasks = totalTasks;
    m_chunkSize = chunkSize;
    m_activeWorkers = activeWorkers;
    m_completedThreads.store(0, std::memory_order_relaxed);
    // Publish all task state before bumping any active worker's generation.
    std::atomic_thread_fence(std::memory_order_release);

    // Pass 1: publish generation bumps to all active workers first so spinning
    // workers start work immediately without waiting behind futex wakes.
    for (size_t i = 0; i < activeWorkers; ++i) {
      WorkerSlot& slot = m_slots[i];
      const uint32_t nextGen =
          slot.generation.load(std::memory_order_relaxed) + 1u;
      // Dekker seq_cst pair with WorkerLoop sleeping.store(true, seq_cst).
      slot.generation.store(nextGen, std::memory_order_seq_cst);
    }
    // Pass 2: wake only workers that entered sleep on their slot.
    for (size_t i = 0; i < activeWorkers; ++i) {
      WorkerSlot& slot = m_slots[i];
      if (slot.sleeping.load(std::memory_order_seq_cst)) {
#if defined(_WIN32)
        AcquireSRWLockExclusive(&slot.srwLock);
        ReleaseSRWLockExclusive(&slot.srwLock);
        WakeConditionVariable(&slot.cvStart);
#else
        {
          std::unique_lock<std::mutex> lock(slot.mutex);
        }
        slot.cvStart.notify_one();
#endif
      }
    }

    // Main thread helps with the work
    while (true) {
      int startIdx =
          m_nextTaskIndex.fetch_add(chunkSize, std::memory_order_relaxed);
      if (startIdx >= totalTasks) {
        break;
      }
      const int endIdx =
          (startIdx + chunkSize < totalTasks) ? (startIdx + chunkSize) : totalTasks;
      for (int taskIdx = startIdx; taskIdx < endIdx; ++taskIdx) {
        taskFunc(taskIdx);
      }
    }

    // Brief spin before taking the lock/sleeping so sub-millisecond frames
    // complete without kernel/wineserver round-trips.
    for (int spin = 0; spin < 512; ++spin) {
      if (m_completedThreads.load(std::memory_order_acquire) == activeWorkers) {
        return;
      }
      CpuPause();
    }

#if defined(_WIN32)
    AcquireSRWLockExclusive(&m_endSrwLock);
    m_mainWaiting.store(true, std::memory_order_seq_cst);
    while (m_completedThreads.load(std::memory_order_seq_cst) != activeWorkers &&
           !m_shutdown.load(std::memory_order_seq_cst)) {
      SleepConditionVariableSRW(&m_cvEnd, &m_endSrwLock, INFINITE, 0);
    }
    m_mainWaiting.store(false, std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&m_endSrwLock);
#else
    std::unique_lock<std::mutex> lock(m_endMutex);
    m_mainWaiting.store(true, std::memory_order_seq_cst);
    m_cvEnd.wait(lock, [this, activeWorkers]() {
      return m_completedThreads.load(std::memory_order_seq_cst) == activeWorkers ||
             m_shutdown.load(std::memory_order_seq_cst);
    });
    m_mainWaiting.store(false, std::memory_order_relaxed);
#endif
  }

  void ParallelForRows(
      uint32_t rowCount,
      const std::function<void(uint32_t yStart, uint32_t yEnd)>& rowRangeFunc,
      size_t maxTotalThreads = 4u) {
    if (rowCount == 0) return;
    const size_t totalThreads = std::min(
        std::min(maxTotalThreads, m_threads.size() + 1u),
        static_cast<size_t>(rowCount));
    if (totalThreads <= 1) {
      rowRangeFunc(0, rowCount);
      return;
    }

    const int bands = static_cast<int>(totalThreads);
    ParallelFor(
        bands,
        [rowCount, totalThreads, &rowRangeFunc](int bandIdx) {
          const uint32_t yStart = static_cast<uint32_t>(
              (static_cast<uint64_t>(rowCount) *
               static_cast<uint64_t>(bandIdx)) /
              totalThreads);
          const uint32_t yEnd = static_cast<uint32_t>(
              (static_cast<uint64_t>(rowCount) *
               static_cast<uint64_t>(bandIdx + 1)) /
              totalThreads);
          if (yStart < yEnd) {
            rowRangeFunc(yStart, yEnd);
          }
        },
        totalThreads - 1u);
  }

  size_t GetThreadCount() const { return m_threads.size(); }

 private:
  struct alignas(64) WorkerSlot {
#if defined(_WIN32)
    SRWLOCK srwLock{};
    CONDITION_VARIABLE cvStart{};
    WorkerSlot() {
      InitializeSRWLock(&srwLock);
      InitializeConditionVariable(&cvStart);
    }
#else
    std::mutex mutex;
    std::condition_variable cvStart;
#endif
    std::atomic<uint32_t> generation{0};
    std::atomic<bool> sleeping{false};
  };

  static inline void CpuPause() noexcept {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
    _mm_pause();
#endif
  }

  void WorkerLoop(size_t workerIdx) {
    WorkerSlot& slot = m_slots[workerIdx];
    uint32_t localGen = 0;
    while (true) {
      // Short spin between rapid consecutive flushes within the same frame.
      bool wokeFast = false;
      for (int spin = 0; spin < 256; ++spin) {
        if (slot.generation.load(std::memory_order_acquire) != localGen ||
            m_shutdown.load(std::memory_order_acquire)) {
          wokeFast = true;
          break;
        }
        CpuPause();
      }
      if (!wokeFast) {
#if defined(_WIN32)
        AcquireSRWLockExclusive(&slot.srwLock);
        slot.sleeping.store(true, std::memory_order_seq_cst);
        while (slot.generation.load(std::memory_order_seq_cst) == localGen &&
               !m_shutdown.load(std::memory_order_seq_cst)) {
          SleepConditionVariableSRW(&slot.cvStart, &slot.srwLock, INFINITE, 0);
        }
        slot.sleeping.store(false, std::memory_order_relaxed);
        ReleaseSRWLockExclusive(&slot.srwLock);
#else
        std::unique_lock<std::mutex> lock(slot.mutex);
        slot.sleeping.store(true, std::memory_order_seq_cst);
        slot.cvStart.wait(lock, [this, &slot, localGen]() {
          return slot.generation.load(std::memory_order_seq_cst) != localGen ||
                 m_shutdown.load(std::memory_order_seq_cst);
        });
        slot.sleeping.store(false, std::memory_order_relaxed);
#endif
      }

      if (m_shutdown.load(std::memory_order_acquire)) return;

      const uint32_t targetGen =
          slot.generation.load(std::memory_order_acquire);
      if (targetGen == localGen) {
        continue;
      }
      localGen = targetGen;

      const int totalTasks = m_totalTasks;
      const int chunkSize = m_chunkSize;
      const size_t activeWorkers = m_activeWorkers;
      const auto* func = m_taskFunc;

      // Lock-free chunked task processing loop
      while (true) {
        int startIdx =
            m_nextTaskIndex.fetch_add(chunkSize, std::memory_order_relaxed);
        if (startIdx >= totalTasks) {
          break;
        }
        const int endIdx = (startIdx + chunkSize < totalTasks)
                               ? (startIdx + chunkSize)
                               : totalTasks;
        for (int taskIdx = startIdx; taskIdx < endIdx; ++taskIdx) {
          (*func)(taskIdx);
        }
      }

      // Mark completion; signal end-barrier only when main thread entered wait.
      const size_t completed =
          m_completedThreads.fetch_add(1u, std::memory_order_seq_cst) + 1u;
      if (completed == activeWorkers &&
          m_mainWaiting.load(std::memory_order_seq_cst)) {
#if defined(_WIN32)
        AcquireSRWLockExclusive(&m_endSrwLock);
        ReleaseSRWLockExclusive(&m_endSrwLock);
        WakeAllConditionVariable(&m_cvEnd);
#else
        {
          std::unique_lock<std::mutex> lock(m_endMutex);
        }
        m_cvEnd.notify_all();
#endif
      }
    }
  }

  std::unique_ptr<WorkerSlot[]> m_slots;
  std::vector<std::thread> m_threads;
#if defined(_WIN32)
  SRWLOCK m_endSrwLock{};
  CONDITION_VARIABLE m_cvEnd{};
#else
  std::mutex m_endMutex;
  std::condition_variable m_cvEnd;
#endif
  alignas(64) std::atomic<int> m_nextTaskIndex{0};
  int m_totalTasks{0};
  int m_chunkSize{1};
  size_t m_activeWorkers{0};
  alignas(64) std::atomic<size_t> m_completedThreads{0};
  alignas(64) std::atomic<bool> m_mainWaiting{false};
  std::atomic<bool> m_shutdown{false};
  const std::function<void(int)>* m_taskFunc{nullptr};
};

}  // namespace GlideWrapper
