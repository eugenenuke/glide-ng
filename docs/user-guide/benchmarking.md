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
| `lfb` | `core` | 3D scene + sparse `GR_LFB_WRITE_ONLY` HUD writes | [*Extreme Assault*](../catalog/games/extreme-assault/README.md), [*Archimedean Dynasty*](../catalog/games/archimedean-dynasty/README.md) (`BACKBUFFER` HUD, `ZA16` aux mask, `FRONTBUFFER`), [*JetFighter: Full Burn*](../catalog/games/jetfighter-full-burn/README.md) (`268` HUD write-locks/frame), [*Carmageddon*](../catalog/games/carmageddon/README.md), [*Lands of Lore II*](../catalog/games/lands-of-lore-2/README.md), [*Prost Grand Prix*](../catalog/games/prost-grand-prix/README.md), [*GTA*](../catalog/games/gta/README.md) |
| `multipass` | `core` | Two-pass `GR_FOG_ADD2`/`MULT2`, `PREFOG_COLOR`, mipmaps | [*Pył*](../catalog/games/pyl/README.md), [*Myth: The Fallen Lords*](../catalog/games/myth-the-fallen-lords/README.md), [*Quake III Arena*](../catalog/games/quake-3/README.md), [*Unreal*](../catalog/games/unreal/README.md) (SST-1 fallback), [*3dfx Demo Room*](../catalog/demos/3dfx-demo-room/README.md), [*The Wizard's Tower*](../catalog/demos/3dfx-wizards-tower/README.md) |
| `fog` | `extended` | `12×` full-screen 64-entry W-buffer Table Fog | [*Archimedean Dynasty*](../catalog/games/archimedean-dynasty/README.md), [*Redguard*](../catalog/games/redguard/README.md), [*Turok 2*](../catalog/games/turok-2/README.md), [*Hitman: Codename 47*](../catalog/games/hitman-codename-47/README.md), [*Longbow 2*](../catalog/games/longbow-2/README.md), [*NFS III: Hot Pursuit*](../catalog/games/nfs3-hot-pursuit/README.md) |
| `multitex` | `extended` | `10×` dual-TMU (`TMU0 * TMU1`) bilinear fill | [*Unreal*](../catalog/games/unreal/README.md) (`Voodoo2`), [*Half-Life*](../catalog/games/half-life/README.md), [*Quake III Arena*](../catalog/games/quake-3/README.md), [*Diablo II*](../catalog/games/diablo-2/README.md), [*3dfx Surf*](../catalog/demos/3dfx-surf/README.md) |
| `lfb_read` | `extended` | Full-frame RGB565 LFB read + write roundtrip | [*Motorhead*](../catalog/games/motorhead/README.md) (per-frame `AUXBUFFER` depth occlusion readbacks with `ZRead On`), [*Pył*](../catalog/games/pyl/README.md) (per-frame `AUXBUFFER` lamp-flare occlusion + sniper-scope color readbacks), [*Redguard*](../catalog/games/redguard/README.md) (on-demand pause-book `grLfbReadRegion` thumbnails); full-frame per-frame color readback represents a worst-case ceiling |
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
- **OS:** Linux `7.3.6`.

Because the Ryzen 9 7945HX boost clock is capped at **3.60 GHz** here, CPU-bound scenes (including CPU Software, `tex_churn`, and high-rate draw dispatch on fast discrete GPUs) show lower single-thread peaks than uncapped `5.46 GHz` runs, while remaining thermally repeatable across multi-backend sweeps.

### 3.1 Glide 3.x 640×480 Cross-Backend Comparison

Measured with `glide3_bench`, `GLIDE_NG_CARD_MODEL=voodoo5`, `GLIDE_NG_HEADLESS=1` (FPS, **higher is better**).

| Scene | RTX 4070 Vulkan | RTX 4070 OpenGL ES | Radeon 610M Vulkan | Radeon 610M OpenGL ES | Software AVX-512 |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | **2,067.2** | 1,915.9 | **196.3** | 180.1 | 305.7 |
| `tris` | **3,468.5** | 3,171.1 | **2,796.7** | 2,750.7 | 751.7 |
| `state` | **4,622.9** | 4,047.9 | **3,472.7** | 3,448.2 | 2,023.1 |
| `tex` | **3,387.8** | 3,180.8 | 2,481.2 | **2,584.6** | 1,658.9 |
| `lfb` | **4,853.6** | 4,748.5 | **2,579.6** | 2,522.0 | 1,921.8 |
| `multipass` | **6,812.2** | 6,698.7 | **1,262.8** | 1,223.1 | 530.0 |
| `fog` | **2,190.7** | 2,019.0 | **208.9** | 194.8 | 304.0 |
| `multitex` | **2,679.9** | 2,526.0 | **270.9** | 229.1 | 352.9 |
| `lfb_read` | **1,994.1** | 1,656.4 | **1,371.0** | 1,210.7 | **2,774.2** *(CPU peak)* |
| `tex_churn` | **2,870.2** | 2,841.8 | **2,701.1** | 2,515.0 | 1,105.0 |
| `poly_fan` | **4,351.8** | 3,576.0 | **3,852.2** | 3,212.8 | 881.8 |
| `earlyz` | **11,397.4** | 10,890.4 | **624.2** | 512.0 | 577.7 |
| `stencil` | **8,338.0** | 6,620.9 | 831.1 | **848.7** | 932.6 |
| `ext_combine` | **1,398.2** | 1,235.2 | **162.8** | 119.7 | 235.5 |
| `texfmt` | **17,735.8** | 14,442.9 | **2,414.8** | 2,091.0 | 2,402.4 |
| `rtt` | **14,299.4** | 9,882.7 | **1,967.6** | 1,746.9 | 1,320.9 |
| `tbuffer` (4× AA) | **5,981.9** | 4,621.2 | **649.4** | 604.0 | 281.2 |
| **Core 6 Geomean (FPS)** | **3,935.1** | 3,681.2 | **1,577.4** | 1,545.4 | 960.6 |
| **Core GlideMark (pts)** | **131,169** | 122,706 | **52,581** | 51,512 | 32,019 |
| **All-17 Composite GM (FPS)** | **4,460.3** | 3,926.8 | **1,071.6** | 977.8 | 806.4 |
| **All-17 GlideMark (pts)** | **148,677** | 130,892 | **35,721** | 32,593 | 26,880 |

### 3.2 Glide 2.x 640×480: glide-ng vs. OpenGLide

Measured with `glide2_bench` at `640×480` comparing `glide-ng 0.9.3` (`Voodoo2`, headless) against **OpenGLide `0.09rc9`** (`voyageur/openglide` fork over X11/GLX, `SST-1` hardware profile, `EnableMipMaps=0`, `vblank_mode=0 __GL_SYNC_TO_VBLANK=0`, FPS **higher is better**).

| Scene | RTX 4070 (`glide-ng` VK) | RTX 4070 (`glide-ng` GLES) | RTX 4070 (OpenGLide) | 610M (`glide-ng` VK) | 610M (`glide-ng` GLES) | 610M (OpenGLide) | `glide-ng` SW (AVX-512) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | 2,035.2 | 1,904.2 | **4,610.5** | 196.2 | 179.8 | **1,169.4** | 308.4 |
| `tris` | **4,037.6** | 3,834.0 | 3,511.8 | 2,820.0 | 2,754.7 | **4,251.9** | 672.8 |
| `state` | **4,707.1** | 4,362.6 | 3,472.9 | 3,503.5 | 3,499.2 | **4,267.2** | 2,333.5 |
| `tex` | **3,229.4** | 3,167.0 | 384.7 | 2,517.5 | **2,614.7** | 526.0 | 1,548.2 |
| `lfb` | **4,607.1** | 4,527.0 | 2,205.0 | **2,593.0** | 2,527.5 | 2,370.4 | 1,790.5 |
| `multipass` | 7,397.8 | **7,690.3** | 2,634.6 | 1,257.1 | 1,218.2 | **3,117.7** | 527.9 |
| `fog` | 2,154.5 | 2,018.7 | **3,861.4** | 207.7 | 193.9 | **1,320.2** | 255.9 |
| `multitex` | **2,630.2** | 2,516.2 | *SKIP (1 TMU)* | **270.8** | 230.5 | *SKIP (1 TMU)* | 287.6 |
| `lfb_read` | 1,974.8 | 1,628.9 | 697.0 | 1,373.1 | 1,206.6 | 839.4 | **2,361.3** |
| `tex_churn` | **2,883.7** | 2,853.6 | 36.6 | **2,715.9** | 2,481.3 | 58.9 | 1,121.9 |
| `poly_fan` | **5,945.1** | 4,631.6 | 3,042.3 | 3,910.6 | 3,400.0 | **4,108.1** | 1,224.5 |
| `earlyz` | **11,371.8** | 10,578.7 | 3,897.8 | 629.7 | 513.4 | **4,274.0** | 802.8 |
| **Core 6 GM (FPS)** | **4,025.8** | 3,898.7 | 2,238.0 | 1,585.9 | 1,551.6 | **2,086.3** | 944.2 |
| **Core Score (pts)** | **134,195** | 129,955 | 74,601 | 52,862 | 51,721 | **69,545** | 31,473 |
| **Composite GM (FPS)** | **3,807.7** *(12)* | 3,554.1 *(12)* | 1,574.0 *(11)* | 1,191.8 *(12)* | 1,103.5 *(12)* | **1,512.1** *(11)* | 846.7 *(12)* |
| **Composite Score (pts)** | **126,923** *(12)* | 118,470 *(12)* | 52,468 *(11)* | 39,728 *(12)* | 36,782 *(12)* | **50,404** *(11)* | 28,224 *(12)* |

#### Interpreting the Trade-Offs

- **Where `glide-ng` is substantially faster:**
  - **Texture streaming & palette churn (`tex_churn` +`46×`–`79×`, `tex` +`4.8×`–`8.4×`):** OpenGLide performs synchronous CPU palette/pixel conversions and fixed-function OpenGL 1.x texture uploads on TMU address rotation (`36.6 FPS` on RTX 4070 and `58.9 FPS` on Radeon 610M in `tex_churn`). `glide-ng` combines SIMD 128-byte striped `HashBytes64` deduplication, zero-copy raw mip payload sharing, content-addressed GPU texture caches, and device-local slab sub-allocation (`2,883.7 FPS` / `2,715.9 FPS`).
  - **LFB reads and overlay writes (`lfb_read` +`1.6×`–`2.8×` GPU / `+3.4×` Software, `lfb` up to `+2.1×`):** `glide-ng` avoids synchronous `glReadPixels`/`glDrawPixels` pipeline stalls via coalesced SIMD dirty-span LFB overlay quads, generation-cached read locks, and zero-copy host-cached Vulkan readback buffers.
  - **Discrete GPU geometry & multipass (`RTX 4070` Core `+1.80×`, Composite `+2.42×`):** On RTX 4070, `glide-ng` Vulkan also leads OpenGLide across `tris`, `state`, `multipass` (`2.81×`; `2.92×` on OpenGL ES), `poly_fan` (`1.95×`), and `earlyz` (`2.92×`), alongside dual-TMU `multitex` and full Glide 3.x / VSA-100 feature support omitted by OpenGLide.
- **Where OpenGLide `0.09rc9` scores higher:**
  - **Synthetic pixel fillrate & 2-CU integrated GPU overdraw (`fillrate`, `fog`, and Radeon 610M `earlyz` / `multipass`):** OpenGLide targets fixed-function OpenGL 1.x (`EnableMipMaps=0` by default) and computes table fog **per vertex** (`GL_EXT_fog_coord`) rather than per fragment. That minimal fixed-function pipeline avoids programmable fragment shader combiner instructions, conditional `discard` paths (alpha-test/chromakey), and per-pixel 64-entry logarithmic W-fog table evaluation — trading per-pixel table fog and `COMPARE_TO_BIAS`/`AUXBUFFER` accuracy for higher raw overdraw throughput, especially on a bandwidth- and shader-constrained 2-CU integrated GPU. See [`glide-ng` vs. OpenGLide](openglide-comparison.md) for the exact rendering differences in real games.

### 3.3 High-Resolution Software Scaling (Zen 4 @ 3.60 GHz Cap, AVX2 vs. AVX-512)

Measured with `glide3_bench`, `GLIDE_NG_CARD_MODEL=voodoo5`, `GLIDE_NG_HEADLESS=1` (FPS, **higher is better**).

| Scene | 1280×1024 AVX2 | 1280×1024 AVX-512 | Delta | 1600×1200 AVX2 | 1600×1200 AVX-512 | Delta |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `fillrate` | 78.4 | **105.5** | +34.6% | 55.5 | **73.3** | +32.1% |
| `fog` | 80.9 | **103.0** | +27.3% | 56.6 | **71.9** | +27.0% |
| `multitex` | 92.7 | **123.9** | +33.7% | 65.5 | **87.0** | +32.8% |
| `stencil` | 216.8 | **285.4** | +31.6% | 152.4 | **199.6** | +31.0% |
| `ext_combine` | 47.5 | **71.8** | +51.2% | 33.2 | **50.7** | +52.7% |
| `tbuffer` (4× AA) | 70.8 | **93.4** | +31.9% | 48.6 | **64.5** | +32.7% |
| **6-Scene Composite GM** | **86.8** | **117.1** | **+34.9%** | **60.9** | **81.8** | **+34.3%** |

---

## 4. Choosing the Right Backend

- **Vulkan *(recommended default)***: Fastest overall on discrete and integrated GPUs — excels at high resolutions (≥1024×768), 4× Spatial AA / T-Buffer (`tbuffer`), hardware BC1–BC3 (`texfmt`), zero-readback GPU render-to-texture (`rtt`), Early-Z depth rejection, and micro-batch state changes (`state`).
- **OpenGL ES 3.2 / Win32 WGL OpenGL 3.3 Core**: Strong fallback on older GPUs or Wine environments without a 32-bit Vulkan ICD, with native S3TC/BCn upload, zero-copy BGRA texture swizzle, immutable sampler caching, GPU-side RTT blit, and split Early-Z / W-buffer shaders.
- **Software (`avx2` default, `avx512` on AVX-512 CPUs)**: Ideal when no hardware GPU driver is available, when debugging rendering behavior against a bit-exact reference oracle, or for workloads dominated by synchronous per-frame GPU-to-CPU LFB readbacks (`lfb_read`, such as per-frame depth occlusion queries like *Motorhead* with `ZRead On` or *Pył*'s volumetric flares, or read-modify-write CPU framebuffer blending), where avoiding PCIe readback stalls yields higher throughput (`2,774 FPS` on Zen 4). Most HUD and menu overlays in tested catalog games use LFB *writes* (`lfb`), which Vulkan and OpenGL ES composite directly on GPU without readbacks.
