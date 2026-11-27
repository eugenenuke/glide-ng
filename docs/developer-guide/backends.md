# Rendering Backends

All three rendering backends inherit `GlideStateTracker` (implementing `IGraphicsBackend`), host surfaces through `NativeSurfaceHost`, and share `TextureManager`, `LfbManager`, `HudOverlay`, and `SimdKernels`.

---

## 1. Vulkan Backend (`src/backends/vulkan/`)

Primary GPU backend on Linux (`VK_KHR_xlib_surface`, `VK_KHR_wayland_surface`, headless off-screen) and Win32/Wine (`VK_KHR_win32_surface` with dynamic `vulkan-1.dll` loading via `VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1`).

### Module Layout
- `VulkanBackend.cpp` — Instance/device selection, swapchain lifecycle, `NativeSurfaceHost` integration, host-cached LFB readback heap probing (`FindHostReadbackMemoryType`), `SwapBuffers` presentation pass (aspect-ratio blit + RAMDAC Gamma LUT or optional `crt-hyllian` CRT shader + HUD) with per-slot bulk `vkResetCommandPool`, and Wayland `MAILBOX` VSync selection.
- `VulkanPipeline.cpp` — Graphics pipeline caching (`VkPipelineCache` persisted to `.glide-ng-vkcache.bin`), blend/stencil/cull/depth PSO keys, and push-constant layout (256 bytes).
- `VulkanTextures.cpp` / `VulkanSubAllocator.h` / `VulkanTextureMemoryPool.h` — Content-addressed `VkImage` cache, 16 MiB (8 MiB on 32-bit) device-local slab sub-allocator with LRU bucketed reuse pool, primary-CB outside-renderpass texture upload coalescing (`m_primaryCmdHasTexUploads`), native hardware BC1/BC2/BC3 (`DXT1`–`DXT5`) upload when `textureCompressionBC` is supported (falling back cleanly to decoded RGBA8), and zero-readback GPU-side `TEXTUREBUFFER` RTT via `vkCmdCopyImage` with scratch backbuffer save/restore.
- `VulkanDraw.cpp` — State-deduplicated vertex batching, host-cached coherent dynamic vertex ring buffer, combiner-gated TMU1 activation, and draw submission.
- `VulkanLfb.cpp` — Hardware-blended sparse overlay quad fast path (`ResolveOverlayBlendMode` for `AlphaOver`, `Additive`, `Multiply`, `Screen`), plus zero-copy host-cached LFB readback staging (`m_lfbReadCacheGpuSlot[2]`) and lazy row-band overlay compositing on `ReadLFB`.
- `VulkanHud.cpp` — Post-scene HUD pass rendered directly into the presentation target.

### Shader Pipeline (`src/backends/vulkan/shaders/`)

Eight GLSL sources compile at build time via `glslangValidator` into **12** embedded SPIR-V C++ headers (`tools/spv_to_hex.py`):
- `color.vert` — Normalized `ModernVertex` projection and dual-TMU / fog / clip-space interpolation.
- `color.frag` — Single-source fragment shader (with O(1) IEEE-754 mantissa Table Fog lookup across `pcs.fogTable[4]`) compiled into four specialized SPIR-V variants:
  - Standard Z-buffer / depth-off (`color_frag_spv`) — **zero `gl_FragDepth` writes** (`0 DepthReplacing` instructions), preserving hardware Early-Z / Hi-Z rejection on real GPUs.
  - Dual-source blend (`-DUSE_DUAL_SRC_BLEND`) for `GR_BLEND_PREFOG_COLOR` and extended blend factors.
  - W-buffer (`-DUSE_WBUFFER_DEPTH`) writing exact 3dfx 16-bit W-buffer depth.
  - Combined Dual-Source + W-buffer (`-DUSE_DUAL_SRC_BLEND -DUSE_WBUFFER_DEPTH`).
- `hud.vert` / `hud.frag` — Post-scene bitmap HUD rendering (`hud_vert_spv` / `hud_frag_spv`), plus `hud.frag` compiled with `-DDISCARD_ZERO_ALPHA` (`lfb_overlay_frag_spv`) for GPU LFB overlay quads.
- `lfb_depth.frag` — Full-screen fragment-depth upload pass for `GR_BUFFER_AUXBUFFER` / `ZA16` depth writes.
- `msaa_depth_resolve.frag` — Custom MSAA auxiliary/depth resolve pass for `AUXBUFFER` readback.
- `present_gamma.frag` — Full-screen presentation blit applying the 256-entry RGB RAMDAC Gamma LUT.
- `present_crt.frag` — Optional Hyllian CRT presentation pass (`crt-hyllian` scanlines, phosphor masks, and cubic filtering with pre-RAMDAC snapshot preservation).

---

## 2. OpenGL ES 3.2 / Win32 WGL 3.3 Core Backend (`src/backends/opengl_es/`)

Secondary GPU backend using Direct EGL 1.5 (`OpenGL ES 3.2`, including headless multi-GPU probing via `EGL_EXT_device_enumeration` / `EGL_PLATFORM_DEVICE_EXT` and `SelectEglDeviceCandidate`) on Linux (X11 child window, Wayland `wl_egl_window` subsurface, surfaceless headless `EGL_KHR_surfaceless_context`, or standalone SDL2) and native Win32 WGL (`OpenGL 3.3 Core`) on Windows/Wine.

### Module Layout
- `OpenGLESBackend.cpp` — Context/surface initialization (`EnsureContextCurrent()` fast-path caching across frames), 108-slot immutable sampler cache (`GetOrCreateGlesSampler_Locked`), shadowed depth/blend GL state tracking, off-screen render FBO (supporting MSAA renderbuffers for Spatial AA), 2-slot `GLsync` headless frame ring, presentation FBO blit with Gamma LUT (or optional `crt-hyllian` CRT shader) + HUD, and `SwapBuffers`.
- `OpenGLESShaders.cpp` — Runtime shader prologue adaptation between GLSL ES `300 es` (Linux EGL) and GLSL `330 core` (Win32 WGL), implementing Dual Early-Z vs. W-buffer shader splitting (`kGeomProgEarlyZ` omitting `gl_FragDepth` vs. `kGeomProgWBuf`, tracked via `m_glesProgDirtyMask[2]`), per-program `CachedGeomUniforms` shadowing, O(1) IEEE-754 mantissa Table Fog (`uvec4` `uFogTable[4]`), full legacy + VSA-100 `COMBINE`, dual-TMU sampling, chromakeying, stipple, dithering, and `crt-hyllian` presentation shaders.
- `OpenGLESTextures.cpp` — Bounded content-addressed `GLuint` texture cache, zero-copy BGRA upload via hardware `GL_TEXTURE_SWIZZLE_R/B` (`swizzledBgra`), native `GL_EXT_texture_compression_s3tc` (`DXT1`–`DXT5`) fast path, and GPU-side Y-flipped `glBlitFramebuffer` for `TEXTUREBUFFER` RTT.
- `OpenGLESDraw.cpp` — State-deduplicated geometry batching over a 3-region `GLsync`-fenced persistent-mapped coherent streaming VBO (`UploadGeomVertices_Locked`, configurable via `[opengl_es] vbo_size_mb`, default 8 MB, with dynamic fallback), combiner-gated TMU1 activation, and hardware-blended LFB overlay quad compositing.

---

## 3. Software Backend (`src/backends/software/`)

Multi-threaded, tiled CPU rasterizer serving both as a **bit-exact ground-truth visual oracle** and as a high-throughput fallback when no GPU driver is available (or on LFB-readback-dominated titles).

### Module Layout
- `ThreadPool.h` — Unified, self-contained C++ worker thread pool with two-pass selective worker wakeup and cache-isolated completion barriers across Linux and Win32 (zero OpenMP / `libgomp` dependency).
- `SoftwareBackendBase.cpp` — Double-buffered CPU color/depth/stencil/T-Buffer allocation (with 3 guard rows so 2×4 AVX2 and 4×4 AVX-512 tile stores remain unconditionally in-bounds), SSAA buffers, and parallel `ThreadPool::ParallelForRows` clear/LFB/gamma loops.
- `SoftwareBackend.cpp` — Content-addressed decoded-mipmap cache, worker pool orchestration (`GLIDE_NG_SW_THREADS`, adaptive light-raster worker capping), tile grid management (`GLIDE_NG_SW_TILE_SIZE`, default 32×32), SIMD tier selection, `NativeSurfaceHost` presentation (SDL2 / X11 / Wayland / Win32 GDI `StretchDIBits`), and post-scene Gamma LUT + HUD.
- `SoftwareCombiner.cpp` — Reference scalar implementation of legacy and VSA-100 `COMBINE` equations, blending, alpha test, chromakeying, and Table Fog.
- `SoftwareRasterizer.cpp` — Triangle binning, edge setup, analytical point/line AA, Early-Z depth pre-test, and scalar reference pixel pipeline.
- `SoftwareRasterizerSimd.cpp` — 2×4 (8-pixel) AVX2+FMA tiled rasterizer compiled with `-mavx2 -mfma`.
- `SoftwareRasterizerAvx512.cpp` — 4×4 (16-pixel) AVX-512 (F/DQ/BW/VL) tiled rasterizer with native `__mmask16` predication and single-ZMM 4×4 Bayer dithering, compiled with `-mavx512f -mavx512dq -mavx512bw -mavx512vl`.
- `SoftwareRasterizerSimdImpl.inl` — Shared parameterized SIMD rasterizer template driving both AVX2 and AVX-512 paths (Early-Z depth pre-test and tile rejection for Z/W buffers when alpha test, chromakey, and stencil allow, vectorized Table Fog with 0-LSB scalar parity across all 64 intervals, vectorized 8-bit hardware Stencil, and vectorized 32×32 Stipple).

### Key Software Invariants
1. **Bit-exact SIMD parity**: Scalar, AVX2, and AVX-512 paths must match pixel-for-pixel across color/alpha combiners, mipmap LOD selection, Table Fog, hardware Stencil, 32×32 Stipple, and 2×2 / 4×4 Bayer dithering.
2. **Thread determinism**: Multi-threaded tiled rendering produces output identical to single-threaded execution because each tile is owned exclusively by one worker per pass.
3. **32-bit Win32 stack safety**: MinGW builds pass `-mstackrealign` so AVX2/AVX-512 spills remain aligned even when called from 4-byte-aligned 1990s Win32 game stacks.
