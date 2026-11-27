# Benchmarking & Performance Guide

`glide-ng` includes a cross-platform benchmark suite (`glide2_bench` and `glide3_bench` on Linux, Win32/Wine, and DOS/32) that exercises classic Glide 2.x and VSA-100 Glide 3.x workloads and reports a composite **GlideMark** score.

For complete CLI options, CSV export flags, and drop-in benchmark presets, see [`docs/catalog/tools/glide-bench/README.md`](../catalog/tools/glide-bench/README.md).

---

## 1. Benchmark Scenes

All 17 scenes partition into three groups (`--scene core`, `--scene extended`, and `--scene vsa100`; `--scene vsa100` requires `Voodoo4` or `Voodoo5`):

| Scene | Set | Workload | Representative Catalog Titles |
| :--- | :--- | :--- | :--- |
| `fillrate` | `core` | `16×` full-screen alpha-blended overdraw | Synthetic fillrate ceiling (for example, translucent particles/weather in [*Turok 2*](../catalog/games/turok-2/README.md), [*NFS II SE*](../catalog/games/nfs2-se/README.md)) |
| `tris` | `core` | `4,050`-triangle waving 3D mesh (`1` batch) | Synthetic vertex ceiling (for example, RT-LOD tessellation in [*Messiah*](../catalog/games/messiah/README.md), Bezier patches in [*Quake III Arena*](../catalog/games/quake-3/README.md)) |
| `state` | `core` | `120` micro-batch state switches/frame | [*Blood*](../catalog/games/blood/README.md), [*Shadow Warrior*](../catalog/games/shadow-warrior/README.md), [*Carmageddon*](../catalog/games/carmageddon/README.md) |
| `tex` | `core` | `64×` `P_8` texture + palette streaming | [*Carmageddon*](../catalog/games/carmageddon/README.md), [*Longbow 2*](../catalog/games/longbow-2/README.md), [*Diablo II*](../catalog/games/diablo-2/README.md), [*Unreal*](../catalog/games/unreal/README.md), [*GLQuake*](../catalog/games/quake/README.md) |
| `lfb` | `core` | 3D scene + sparse `GR_LFB_WRITE_ONLY` HUD writes | [*Extreme Assault*](../catalog/games/extreme-assault/README.md), [*Archimedean Dynasty*](../catalog/games/archimedean-dynasty/README.md) (`BACKBUFFER` HUD, `ZA16` aux mask, `FRONTBUFFER`), [*Carmageddon*](../catalog/games/carmageddon/README.md), [*Lands of Lore II*](../catalog/games/lands-of-lore-2/README.md), [*Prost Grand Prix*](../catalog/games/prost-grand-prix/README.md), [*GTA*](../catalog/games/gta/README.md) |
| `multipass` | `core` | Two-pass `GR_FOG_ADD2`/`MULT2`, `PREFOG_COLOR`, mipmaps | [*Pył*](../catalog/games/pyl/README.md), [*Myth: The Fallen Lords*](../catalog/games/myth-the-fallen-lords/README.md), [*Quake III Arena*](../catalog/games/quake-3/README.md), [*Unreal*](../catalog/games/unreal/README.md) (SST-1 fallback), [*3dfx Demo Room*](../catalog/demos/3dfx-demo-room/README.md), [*The Wizard's Tower*](../catalog/demos/3dfx-wizards-tower/README.md) |
| `fog` | `extended` | `12×` full-screen 64-entry W-buffer Table Fog | [*Archimedean Dynasty*](../catalog/games/archimedean-dynasty/README.md), [*Redguard*](../catalog/games/redguard/README.md), [*Turok 2*](../catalog/games/turok-2/README.md), [*Hitman: Codename 47*](../catalog/games/hitman-codename-47/README.md), [*Longbow 2*](../catalog/games/longbow-2/README.md), [*NFS III: Hot Pursuit*](../catalog/games/nfs3-hot-pursuit/README.md) |
| `multitex` | `extended` | `10×` dual-TMU (`TMU0 * TMU1`) bilinear fill | [*Unreal*](../catalog/games/unreal/README.md) (`Voodoo2`), [*Half-Life*](../catalog/games/half-life/README.md), [*Quake III Arena*](../catalog/games/quake-3/README.md), [*Diablo II*](../catalog/games/diablo-2/README.md), [*3dfx Surf*](../catalog/demos/3dfx-surf/README.md) |
| `lfb_read` | `extended` | Full-frame RGB565 LFB read + write roundtrip | [*Motorhead*](../catalog/games/motorhead/README.md) (per-frame `AUXBUFFER` depth occlusion readbacks with `ZRead On`), [*Redguard*](../catalog/games/redguard/README.md) (on-demand pause-book `grLfbReadRegion` thumbnails); full-frame per-frame color readback represents a worst-case ceiling |
| `tex_churn` | `extended` | `192×` rotated `P_8`/`RGB_565` across 2 MB ring + palette switches | [*Blood*](../catalog/games/blood/README.md), [*Shadow Warrior*](../catalog/games/shadow-warrior/README.md), [*Carmageddon*](../catalog/games/carmageddon/README.md), [*Unreal*](../catalog/games/unreal/README.md) (dynamic surface/lightmap cache churn) |
| `poly_fan` | `extended` | `768×` 8-vertex convex polygon fans (`4,608` tris/frame) | [*MDK*](../catalog/games/mdk/README.md), [*Myth: The Fallen Lords*](../catalog/games/myth-the-fallen-lords/README.md) (`grDrawPolygonVertexList`) |
| `earlyz` | `extended` | `16×` front-to-back `GR_DEPTHBUFFER_ZBUFFER` occluded overdraw | [*Motorhead*](../catalog/games/motorhead/README.md), [*Turok 2*](../catalog/games/turok-2/README.md) (`GR_DEPTHBUFFER_ZBUFFER`) |
| `stencil` | `vsa100` *(3.x)* | `PIXEXT` 8-bit hardware stencil shadow volumes | VSA-100 capability test *(no verified commercial catalog title yet)* |
| `ext_combine` | `vsa100` *(3.x)* | `COMBINE` 4-input equation + `grAlphaBlendFunctionExt` | VSA-100 capability test *(extension probed by `3dfxVGL.dll` in [*Quake III Arena*](../catalog/games/quake-3/README.md))* |
| `texfmt` | `vsa100` *(3.x)* | `DXT1`–`DXT5`, `FXT1`, `YUYV`, `ARGB_8888` uploads | VSA-100 capability test *(extension probed by [*Messiah*](../catalog/games/messiah/README.md) and [*Quake III Arena*](../catalog/games/quake-3/README.md); compressed `FXT1`/`DXT` gameplay streams not yet profiled)* |
| `rtt` | `vsa100` *(3.x)* | `TEXTUREBUFFER` live `128×128` render-to-texture | VSA-100 capability test *(no verified commercial catalog title yet)* |
| `tbuffer` | `vsa100` *(3.x)* | `4×` Spatial AA + T-Buffer mask + resolve (`PIXEXT`) | [*Messiah*](../catalog/games/messiah/README.md) (`v1.2` `Voodoo5` `4×` FSAA), [*3dfx Rocket Burger*](../catalog/demos/3dfx-rocket-burger/README.md), [*3dfx Museum*](../catalog/demos/3dfx-museum/README.md), [*3dfx Kitty Hawk*](../catalog/demos/3dfx-kitty-hawk/README.md) |

---

## 2. Running Reproducible Benchmarks

Always use a **Release** build (`build_release/`), disable frame pacing (`GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0`), and use headless mode (`GLIDE_NG_HEADLESS=1`) for repeatable measurements:

```bash
# Glide 3.x full 17-scene Voodoo5 benchmark across Vulkan, OpenGL ES, and Software
for be in vulkan opengl_es software; do
  echo "=== $be ==="
  GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=$be GLIDE_NG_CARD_MODEL=voodoo5 \
    GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
    ./build_release/bin/glide3_bench --scene all --res 640 --no-hud --seconds 2
done
```

> **Thermal & Frequency Stability on Laptops:** Sustained multi-minute `--scene all` runs on mobile CPUs can trigger dynamic power-limit or thermal throttling (for example, AMD STAPM or Intel PL1 decay) halfway through a sweep. Pinning a moderate maximum CPU frequency (such as a `3.60 GHz` balanced profile cap on Ryzen mobile hardware) keeps temperatures flat and eliminates mid-run CPU throttling variance.

> **DOSBox Virtual Clock Drift Detection (`glide_bench.exe`):** Under DOSBox (`cycles = max`), heavy synchronous host Glide wrappers can stall DOSBox's emulated PIT timer behind real wall-clock time, causing scenes such as `tex_churn` or `poly_fan` to report artificially inflated FPS. `glide_bench.exe` samples the host-backed CMOS RTC wall clock around each scene, marks drifted scenes with `*` in the summary table, and prints the estimated real wall-clock FPS in a footnote.

### Selecting Integrated vs. Discrete GPUs (`GLIDE_NG_GPU`)

On dual-GPU Linux systems (such as integrated + discrete switchable graphics), pass `GLIDE_NG_GPU=integrated` or `GLIDE_NG_GPU=discrete` to test each GPU without changing system ICD settings:

```bash
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=vulkan GLIDE_NG_GPU=integrated \
  GLIDE_NG_CARD_MODEL=voodoo5 GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
  ./build_release/bin/glide3_bench --scene all --res 640 --no-hud --seconds 2
```

For headless Linux `opengl_es`, `glide-ng` enumerates EGL adapters via `EGL_EXT_device_enumeration` (`EGL_PLATFORM_DEVICE_EXT`), so `GLIDE_NG_GPU=integrated`, `discrete`, and `llvmpipe` select Mesa, NVIDIA, or `llvmpipe` directly without `__EGL_VENDOR_LIBRARY_FILENAMES` overrides.

### Benchmarking Software SIMD Tiers (`scalar` vs. `avx2` vs. `avx512`)

```bash
for simd in avx2 avx512; do
  echo "=== software ($simd) ==="
  GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=software GLIDE_NG_SW_SIMD=$simd \
    GLIDE_NG_CARD_MODEL=voodoo5 GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
    ./build_release/bin/glide3_bench --scene fillrate,fog,multitex,stencil,ext_combine,tbuffer \
    --res 1280 --no-hud --seconds 2
done
```

### Benchmarking Against Mesa `llvmpipe` (Software Vulkan & OpenGL ES)

To compare `glide-ng`'s native CPU Software backend directly against Mesa's LLVM-JIT software Vulkan (`lavapipe`) and OpenGL ES (`llvmpipe`) drivers on Linux:

```bash
# Headless OpenGL ES via Mesa llvmpipe (selected directly via EGL_EXT_device_enumeration)
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=opengl_es GLIDE_NG_GPU=llvmpipe \
  GLIDE_NG_CARD_MODEL=voodoo5 GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
  ./build_release/bin/glide3_bench --scene all --res 640 --no-hud --seconds 2

# Headless Vulkan via Mesa llvmpipe (when enumerated) or pinned lavapipe ICD
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=vulkan GLIDE_NG_GPU=llvmpipe \
  GLIDE_NG_CARD_MODEL=voodoo5 GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0 \
  ./build_release/bin/glide3_bench --scene all --res 640 --no-hud --seconds 2
```

---

## 3. Reference Results (`glide-ng 0.9.3`)

Measured on **`glide-ng 0.9.3`** (`build_release/`), **--no-hud --seconds 2**, `GLIDE_NG_MAX_FPS=0 GLIDE_NG_VSYNC=0 FX_GLIDE_SWAPINTERVAL=0`, using the following testbed:

- **CPU:** AMD Ryzen 9 7945HX (16C/32T Zen 4 with AVX-512), **boost capped at 3.60 GHz** (`balanced` platform profile for thermal and throttling control; sustained CPU temp `62–64°C`, avoiding transient `5.46 GHz` boost spikes followed by STAPM power throttling).
- **Discrete GPU:** NVIDIA GeForce RTX 4070 Laptop GPU (`NVIDIA 620.73.04`, Vulkan `1.4.357`).
- **Integrated GPU:** AMD Radeon 610M (2-CU RDNA 2, Mesa `26.3.1` RADV / `radeonsi`).
- **OS:** Linux `7.3.5`.

Because the Ryzen 9 7945HX boost clock is capped at **3.60 GHz** here, CPU-bound scenes (including CPU Software, `tex_churn`, and high-rate draw dispatch on fast discrete GPUs) show lower single-thread peaks than uncapped `5.46 GHz` runs, while remaining thermally repeatable across multi-backend sweeps.

### 3.1 Glide 3.x 640×480 Cross-Backend Comparison

Measured with `glide3_bench`, `GLIDE_NG_CARD_MODEL=voodoo5`, `GLIDE_NG_HEADLESS=1` (FPS, **higher is better**).

| Scene | RTX 4070 Vulkan | RTX 4070 OpenGL ES | Radeon 610M Vulkan | Radeon 610M OpenGL ES | Software AVX-512 |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | **2,083.1** | 1,930.5 | **195.8** | 180.9 | 279.1 |
| `tris` | **3,456.0** | 3,075.5 | **2,791.0** | 2,606.4 | 940.9 |
| `state` | **4,326.1** | 3,993.2 | 3,509.2 | **3,517.8** | 2,209.9 |
| `tex` | 3,181.5 | **3,211.6** | 2,505.3 | **2,600.2** | 1,531.0 |
| `lfb` | 4,389.6 | **4,530.8** | **2,582.0** | 2,525.5 | 1,861.4 |
| `multipass` | **6,414.5** | 6,322.9 | **1,258.1** | 1,224.9 | 595.1 |
| `fog` | **2,189.2** | 2,078.3 | **207.5** | 194.5 | 291.3 |
| `multitex` | **2,705.4** | 2,574.4 | **270.3** | 230.1 | 324.4 |
| `lfb_read` | **1,971.0** | 1,660.5 | **1,400.0** | 1,209.3 | **2,708.2** *(CPU peak)* |
| `tex_churn` | **2,923.9** | 2,830.3 | **2,671.1** | 2,550.3 | 1,087.6 |
| `poly_fan` | **4,110.5** | 3,442.7 | **3,612.4** | 3,198.6 | 1,024.4 |
| `earlyz` | **11,650.1** | 11,016.4 | **626.3** | 512.9 | 535.2 |
| `stencil` | **8,453.3** | 6,658.7 | 834.3 | **847.9** | 811.3 |
| `ext_combine` | **1,417.2** | 1,249.7 | **163.4** | 119.4 | 171.8 |
| `texfmt` | **18,442.5** | 14,774.0 | **2,442.2** | 2,099.1 | 1,869.0 |
| `rtt` | **14,365.8** | 10,321.4 | **1,956.0** | 1,735.2 | 1,179.5 |
| `tbuffer` (4× AA) | **6,058.8** | 4,621.0 | **649.5** | 607.6 | 225.6 |
| **Core 6 Geomean (FPS)** | **3,752.0** | 3,601.2 | **1,580.9** | 1,540.0 | 997.4 |
| **Core GlideMark (pts)** | **125,068** | 120,042 | **52,696** | 51,335 | 33,245 |
| **All-17 Composite GM (FPS)** | **4,402.5** | 3,920.2 | **1,069.5** | 977.3 | 764.5 |
| **All-17 GlideMark (pts)** | **146,752** | 130,674 | **35,649** | 32,577 | 25,484 |

### 3.2 Glide 2.x 640×480: glide-ng vs. OpenGLide

Measured with `glide2_bench` at `640×480` comparing `glide-ng 0.9.3` (`Voodoo2`, headless) against **OpenGLide `0.09rc9`** (`voyageur/openglide` fork over X11/GLX, `SST-1` hardware profile, `EnableMipMaps=0`, `vblank_mode=0 __GL_SYNC_TO_VBLANK=0`, FPS **higher is better**).

| Scene | RTX 4070 (`glide-ng` VK) | RTX 4070 (`glide-ng` GLES) | RTX 4070 (OpenGLide) | 610M (`glide-ng` VK) | 610M (`glide-ng` GLES) | 610M (OpenGLide) | `glide-ng` SW (AVX-512) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | 2,097.9 | 1,897.6 | **4,610.5** | 196.2 | 180.7 | **1,169.4** | 278.7 |
| `tris` | **4,019.5** | 3,835.2 | 3,511.8 | 2,828.1 | 2,719.3 | **4,251.9** | 899.3 |
| `state` | **4,792.6** | 4,344.1 | 3,472.9 | 3,533.7 | 3,529.3 | **4,267.2** | 2,209.5 |
| `tex` | **3,277.5** | 3,191.9 | 384.7 | 2,512.0 | **2,614.5** | 526.0 | 1,499.2 |
| `lfb` | 4,147.1 | **4,313.8** | 2,205.0 | **2,597.8** | 2,498.2 | 2,370.4 | 1,828.8 |
| `multipass` | **7,789.0** | 7,701.7 | 2,634.6 | 1,263.9 | 1,225.7 | **3,117.7** | 596.2 |
| `fog` | 2,191.7 | 2,048.8 | **3,861.4** | 207.8 | 194.6 | **1,320.2** | 291.4 |
| `multitex` | **2,696.8** | 2,560.7 | *SKIP (1 TMU)* | 270.5 | 230.3 | *SKIP (1 TMU)* | 312.7 |
| `lfb_read` | 1,971.2 | 1,660.3 | 697.0 | 1,329.2 | 1,207.9 | 839.4 | **2,698.9** |
| `tex_churn` | **2,855.4** | 2,839.1 | 36.6 | **2,760.3** | 2,464.8 | 58.9 | 1,101.0 |
| `poly_fan` | **5,772.9** | 4,751.7 | 3,042.3 | 3,888.6 | 3,410.5 | **4,108.1** | 1,188.4 |
| `earlyz` | **11,709.4** | 10,901.1 | 3,897.8 | 626.8 | 514.2 | **4,274.0** | 496.3 |
| **Core 6 GM (FPS)** | **4,029.2** | 3,868.7 | 2,238.0 | 1,590.2 | 1,550.4 | **2,086.3** | 983.6 |
| **Core Score (pts)** | **134,305** | 128,957 | 74,601 | 53,006 | 51,679 | **69,545** | 32,785 |
| **Composite GM (FPS)** | **3,818.9** *(12)* | 3,570.6 *(12)* | 1,574.0 *(11)* | 1,190.8 *(12)* | 1,103.2 *(12)* | **1,512.1** *(11)* | 851.2 *(12)* |
| **Composite Score (pts)** | **127,296** *(12)* | 119,021 *(12)* | 52,468 *(11)* | 39,692 *(12)* | 36,774 *(12)* | **50,404** *(11)* | 28,372 *(12)* |

#### Interpreting the Trade-Offs

- **Where `glide-ng` is substantially faster:**
  - **Texture streaming & palette churn (`tex_churn` +`46×`–`78×`, `tex` +`4.8×`–`8.5×`):** OpenGLide performs synchronous CPU palette/pixel conversions and fixed-function OpenGL 1.x texture uploads on TMU address rotation (`36.6 FPS` on RTX 4070 and `58.9 FPS` on Radeon 610M in `tex_churn`). `glide-ng` combines SIMD 128-byte striped `HashBytes64` deduplication, zero-copy raw mip payload sharing, content-addressed GPU texture caches, and device-local slab sub-allocation (`2,855.4 FPS` / `2,760.3 FPS`).
  - **LFB reads and overlay writes (`lfb_read` +`1.6×`–`2.8×` GPU / `+3.9×` Software, `lfb` up to `+2.0×`):** `glide-ng` avoids synchronous `glReadPixels`/`glDrawPixels` pipeline stalls via GPU-composited dirty-band LFB overlay quads and zero-copy host-cached Vulkan readback buffers.
  - **Discrete GPU geometry & multipass (`RTX 4070` Core `+1.80×`, Composite `+2.43×`):** On RTX 4070, `glide-ng` Vulkan also leads OpenGLide across `tris`, `state`, `multipass` (`2.96×`), `poly_fan` (`1.90×`), and `earlyz` (`3.00×`), alongside dual-TMU `multitex` and full Glide 3.x / VSA-100 feature support omitted by OpenGLide.
- **Where OpenGLide `0.09rc9` scores higher:**
  - **Synthetic pixel fillrate & 2-CU integrated GPU overdraw (`fillrate`, `fog`, and Radeon 610M `earlyz` / `multipass`):** OpenGLide targets fixed-function OpenGL 1.x (`EnableMipMaps=0` by default) and computes table fog **per vertex** (`GL_EXT_fog_coord`) rather than per fragment. That minimal fixed-function pipeline avoids programmable fragment shader combiner instructions, conditional `discard` paths (alpha-test/chromakey), and per-pixel 64-entry logarithmic W-fog table evaluation — trading per-pixel table fog and `COMPARE_TO_BIAS`/`AUXBUFFER` accuracy for higher raw overdraw throughput, especially on a bandwidth- and shader-constrained 2-CU integrated GPU. See [`glide-ng` vs. OpenGLide](openglide-comparison.md) for the exact rendering differences in real games.

### 3.3 High-Resolution Software Scaling (Zen 4 @ 3.60 GHz Cap, AVX2 vs. AVX-512)

Measured with `glide3_bench`, `GLIDE_NG_CARD_MODEL=voodoo5`, `GLIDE_NG_HEADLESS=1` (FPS, **higher is better**).

| Scene | 1280×1024 AVX2 | 1280×1024 AVX-512 | Delta | 1600×1200 AVX2 | 1600×1200 AVX-512 | Delta |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | 72.7 | **97.9** | +34.7% | 53.4 | **67.3** | +26.0% |
| `fog` | 70.9 | **102.6** | +44.7% | 53.9 | **63.5** | +17.8% |
| `multitex` | 89.2 | **122.3** | +37.1% | 63.4 | **80.4** | +26.8% |
| `stencil` | 204.6 | **277.6** | +35.7% | 151.1 | **188.4** | +24.7% |
| `ext_combine` | 46.0 | **61.2** | +33.0% | 32.9 | **46.7** | +41.9% |
| `tbuffer` (4× AA) | 66.1 | **91.3** | +38.1% | 45.9 | **63.2** | +37.7% |
| **6-Scene Composite GM** | **81.2** | **111.4** | **+37.2%** | **58.9** | **75.9** | **+28.9%** |

---

## 4. Choosing the Right Backend

- **Vulkan *(recommended default)***: Fastest overall on discrete and integrated GPUs — excels at high resolutions (≥1024×768), 4× Spatial AA / T-Buffer (`tbuffer`), hardware BC1–BC3 (`texfmt`), zero-readback GPU render-to-texture (`rtt`), Early-Z depth rejection, and micro-batch state changes (`state`).
- **OpenGL ES 3.2 / Win32 WGL OpenGL 3.3 Core**: Strong fallback on older GPUs or Wine environments without a 32-bit Vulkan ICD, with native S3TC/BCn upload, zero-copy BGRA texture swizzle, immutable sampler caching, GPU-side RTT blit, and split Early-Z / W-buffer shaders.
- **Software (`avx2` default, `avx512` on AVX-512 CPUs)**: Ideal when no hardware GPU driver is available, when debugging rendering behavior against a bit-exact reference oracle, or for workloads dominated by synchronous per-frame GPU-to-CPU LFB readbacks (`lfb_read`, such as per-frame depth occlusion queries like *Motorhead* with `ZRead On`, or read-modify-write CPU framebuffer blending), where avoiding PCIe readback stalls yields higher throughput (`2,708 FPS` on Zen 4). Most HUD and menu overlays in tested catalog games use LFB *writes* (`lfb`), which Vulkan and OpenGL ES composite directly on GPU without readbacks.
