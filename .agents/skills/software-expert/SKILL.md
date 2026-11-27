---
name: software-expert
description: Specialized CPU software reference rasterizer backend expert covering winding math, SIMD (AVX2 / AVX-512), LFB coordinate mapping, compilation sharding, and headless validation rules.
---

# Workspace Skill: Software Reference Rasterizer Backend Expert

Activate this skill when analyzing, modifying, or debugging the CPU reference rasterizer inside [src/backends/software/](../../../src/backends/software/), [src/backends/SoftwareBackendBase.h](../../../src/backends/SoftwareBackendBase.h), or shared CPU SIMD kernels inside `src/core/SimdDispatch.{h,cpp}` and `src/core/SimdKernels*.cpp`.

## 1. Ground-Truth Reference & Math

- **Authoritative Parity Baseline**: The Software backend serves as the ground-truth reference implementing 3dfx Voodoo specs (`VulkanBackend` and `OpenGLESBackend` parity is validated against it).
- **Winding & Backface Culling**:
  - Evaluate backface culling on the **logical, pre-flipped** coordinates supplied by the application before display origin Y-flipping:
    $$\text{Area} = (x_B - x_A)(y_C - y_A) - (y_B - y_A)(x_C - x_A)$$
  - Discard or accept based on the sign matching active `grCullMode`.
- **Non-Destructive RAMDAC Gamma Scanout**:
  - Keep raw 16-bit/32-bit framebuffer contents untouched by the gamma LUT so LFB readbacks return unmodified pixel values. Apply the gamma table non-destructively inside **`SoftwareBackend::ResolveFrontBuffer()`** during scanout/presentation.

## 2. Linear Frame Buffer (LFB) Coordinate Mapping

- When `sstOrigin == GR_ORIGIN_UPPER_LEFT`, rows map 1-to-1 in memory.
- When `sstOrigin == GR_ORIGIN_LOWER_LEFT`, flip rows vertically:
  $$\text{PhysicalRow} = \text{ScreenHeight} - 1 - \text{LogicalRow}$$
- Symmetrically flip on both LFB lock/read and unlock/write so readbacks remain spatially consistent.

## 3. Architecture & Class Hierarchy

- `GlideStateTracker` ([src/backends/GlideStateTracker.h](../../../src/backends/GlideStateTracker.h)) holds shared Glide render state for **all three backends**. `VulkanBackend` and `OpenGLESBackend` inherit directly from **`GlideStateTracker`**, **not** `SoftwareBackendBase`.
- `SoftwareBackendBase` owns CPU framebuffer/LFB backing buffers solely for `SoftwareBackend` (plus shared helpers in `CpuLfbStaging`).
- **Headless Mode (`forceNoWindow`):** `SoftwareBackend::AttachWindow()` must respect `m_config.forceNoWindow` (`GLIDE_NG_HEADLESS=1`) and skip all OS window/SDL/GDI/X11/Wayland calls. Never call `SDL_PumpEvents()` when headless.
- **Presentation (`NativeSurfaceHost`):** Present resolved pixels through `NativeSurfaceHost` (`XPutImage`/`XShmPutImage` on X11, `wl_shm` on Wayland, `StretchDIBits` on Win32, SDL2 only in standalone `hWnd == 0` mode) with aspect-ratio letterboxing. Track standalone ownership (`m_sdlWindowOwned`, `m_sdlRendererOwned`).
- **Un-swapped Front-Buffer Writes (`FrontBufferFlushTimer`):** Trailing-edge timer flushes un-swapped `GR_BUFFER_FRONTBUFFER` writes so classic menus update reliably without spinning the render loop.

## 4. SIMD Tiers, Compilation Sharding & Threading

- Tiled software rasterization, clears, LFB writes, SSAA resolves, gamma LUT scanout, and X11/Wayland scaled blits run across the self-contained `ThreadPool.h` (two-pass per-worker `WorkerSlot` wakeup, `ParallelForRows`, cache-isolated lock-free end barrier, and pixel-area adaptive light-raster capping via `SelectRasterExtraWorkers`, with no external threading runtime dependency) and three selectable SIMD tiers (`GLIDE_NG_SW_SIMD=scalar|avx2|avx512|auto`):
  - **Scalar:** `SoftwareRasterizer.cpp` (+ `src/core/SimdKernels.cpp`)
  - **AVX2 + FMA:** `SimdVec.h` + `SoftwareRasterizerSimd.cpp` + `SoftwareRasterizerSimdImpl.inl` + `src/core/SimdKernelsAvx2.cpp` (`-mavx2 -mfma`)
  - **AVX-512:** `SimdVec512.h` + `SoftwareRasterizerAvx512.cpp` + `src/core/SimdKernelsAvx512.cpp` (`-mavx512f -mavx512dq -mavx512bw -mavx512vl`, 16-pixel `4×4` kernel)
- **Shared CPU SIMD Kernels & `avx2` Default (`SimdKernels*`, `TextureManager`):** `[software] simd` (`GLIDE_NG_SW_SIMD`) also governs shared CPU kernels invoked by GPU backends (including the 128-byte striped `SimdKernelTable::HashBytes64` texture hasher). Keep `avx2` as the built-in default to avoid Intel AVX-512 License 2 all-core turbo downclocking, and maintain bit-exact output across Scalar, AVX2, and AVX-512 (verified by `Glide3xWrapperTests "[SIMD]"`).
- **Zero-Copy Raw Mip Payload Sharing (`TextureManager`):** Keep immutable `RawMipPayload` (`sharedRawPayload`) shared via bounded LRU (`1,024` entries / `32 MiB`) with lazy COW materialization on partial updates, and keep `TmuState::textures` ordered (`std::map`) for `O(log N + k)` range overlap eviction (`CollectOverlappingTextures_Locked`).
- **Parallel Compilation Sharding (`src/CMakeLists.txt`):** Heavy rasterizer templates are auto-sharded via generated wrapper files using **`GLIDE_RAST_SHARD`** (**8** scalar, **4** AVX2, **4** AVX-512 shards) to parallelize builds; these shards set `SKIP_PRECOMPILE_HEADERS ON` to avoid ISA flag mismatch with GCC PCH.
- Keep inner rasterization loops free of per-pixel heap allocations and data races.
- **Early-Z Depth Pre-Test & Block Coverage (`SoftwareRasterizerSimdImpl.inl`):** When `canEarlyDepth` holds (both Z-buffer and W-buffer modes), run `evalAndApplyDepth()` before attribute interpolation, texture sampling, and combiners across Scalar, AVX2, and AVX-512. Always capture `const bool blockFullyCovered = coverageMask.AllTrue();` **before** Early-Z occlusion masks out lanes so mipmap LOD center-vs-corner selection stays bit-exact, and keep edge accumulators stepping at the bottom of the tile loop on early-continue paths.
- **Combiner-Gated TMU Activation (`SoftwareBackend.cpp`):** Select active TMU texture addresses via `IsTmuActive_Locked()` so unreferenced stale `GR_TMU1` bindings skip sampling work.
- **Test Harness Pixel Format Default (`GlideStateTracker.h`):** `m_pixelFormatOverride` defaults to `1` (`ABGR`); Catch2 tests asserting ARGB packed outputs (`SetPixelFormat(0u)`) must explicitly set `0u` or match `ABGR` byte order.
- Validate SIMD/rasterizer edits with `Glide3xWrapperTests "[SIMD]"`, `tests/glide3/test_glide3_simd_vec.cpp`, `tests/glide3/test_glide3_simd.cpp`, and `glide3_bench`.
