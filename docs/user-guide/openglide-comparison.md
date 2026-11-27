# Comparing `glide-ng` and OpenGLide

For DOSBox users running 3dfx Glide games on Linux, **OpenGLide** has historically served as the default open-source wrapper alongside `dosbox_openglide` / DOSBox-SVN and DOSBox-X. **glide-ng** replaces that legacy OpenGL 1.x translation layer with modern Vulkan, OpenGL ES 3.2 (and Win32 WGL OpenGL 3.3 Core), and AVX-512 Software backends across DOSBox, Linux, and Win32/Wine.

This guide highlights the concrete architectural, rendering, and DOSBox compatibility differences between the two wrappers so you can choose the right wrapper and understand what changes when switching or A/B-testing side by side.

---

## 1. Feature & Compatibility Matrix

| Capability | OpenGLide (Historic OpenGL 1.x) | `glide-ng` |
| :--- | :--- | :--- |
| **Glide APIs** | Glide 2.x only (`~126` `gr`/`gu` functions) | Glide 2.11 (`161`), Glide 2.x (`152`), and Glide 3.x (`129`) + VSA-100 extensions |
| **Target Platforms** | Primarily Linux DOSBox in modern setups | Linux DOSBox, native Linux demos/tests, and Win32/Wine (`glide.dll`, `glide2x.dll`, `glide3x.dll`) |
| **Rendering Backends** | Fixed-function OpenGL 1.x (`EXT` extensions) | Vulkan 1.1+, OpenGL ES 3.2 (EGL) / Win32 OpenGL 3.3 Core (WGL), and CPU Software (Scalar / AVX2 / AVX-512) |
| **Hardware Profiles & TMUs** | Hardcoded single-TMU SST-1 (`nTexelfx = 1`) | 7 board profiles (`VoodooGraphics` through `Voodoo5`) with dual-TMU multitexturing (`tmu_count = 1..3`) |
| **`lfb = full` (`GR_BUFFER_AUXBUFFER`)** | **Not supported** — aux reads capture `GL_FRONT` and aux writes draw raw `RGB565` pixels over the screen; requires `lfb = full_noaux` | **Supported on all backends** — `GR_BUFFER_AUXBUFFER` readback and `ZA16` depth-mask writes work on Vulkan, OpenGL ES/WGL, and Software |
| **Depth Bias Compare Modes** | `COMPARE_TO_BIAS` mapped to standard Z/W buffering — breaks depth-buffer stencil masks (such as cockpit cutouts) and bias-tested decals | Faithful two-pass / depth-bias comparison (`WBUFFER_COMPARE_TO_BIAS` and `ZBUFFER_COMPARE_TO_BIAS`) |
| **Table Fog Precision & Modes** | Per-vertex via legacy `GL_EXT_fog_coord` (fog bands swim on large polygons); approximates `GR_FOG_ADD2` via zero fog color, breaks `GR_FOG_MULT2`, and strips both from saved state | Per-pixel 64-entry logarithmic W-table lookup in shaders/CPU kernels; full `WITH_TABLE`, `ITERATED_ALPHA`, `ADD2`, and `MULT2` |
| **Mipmapping Default** | Disabled by default (`EnableMipMaps = 0`) | Enabled by default across all backends with analytical LOD and trilinear blending |
| **Wayland Gamma Correction** | Broken (`SetGamma()` OS ramp calls are no-ops on Wayland -> stuck at `1.0`) | 256-entry RAMDAC gamma LUT applied directly inside every backend's presentation pass |
| **DOSBox `GLIDE2X.OVL` Bridge** | Stock DOSBox/OpenGLide OVL omits several `gu*` helpers | Clean-room GPL-3.0 `glide2x.ovl` exporting all 130 DOSBox bridge symbols plus `guFbReadRegion` / `guFbWriteRegion` |
| **LFB / Texture Performance** | Synchronous `glReadPixels` / `glDrawPixels` and fixed-function uploads | Content-addressed texture cache with zero-CPU-decode reuse, GPU sparse LFB overlay quads, and `FrontBufferPacer` |
| **DOSBox-X & Modern SDL2/SDL3** | Upstream targets SDL 1.2 / GLX only; `qemu-3dfx` SDL2 fork fails/crashes in `InitialiseOpenGLWindow()` under `sdl2-compat`/SDL3; context-hijacking SDL2 forks require tight host GL coupling (such as `SDL12COMPAT_OPENGL_SCALING=0` under SVN) | Native child-surface embedding (`NativeSurfaceHost`: X11 child `Window` / Wayland `wl_subsurface`) without touching host GL state |
| **Presentation Extras** | Basic scaling/filtering | Aspect-preserving letterboxing, configurable MSAA (`1×`–`16×`), optional Hyllian CRT shader, DXVK-style HUD, CSV perf telemetry, multi-frame PPM snapshots |

---

## 2. Where `glide-ng` Differs in Real Games

### Full Auxiliary LFB Support (`lfb = full`)

DOSBox's Glide pass-through supports two full-LFB modes: `lfb = full` (forwarding color and auxiliary depth buffers) and `lfb = full_noaux` (omitting `GR_BUFFER_AUXBUFFER`).

- **`glide-ng`**: All three backends (**Vulkan**, **OpenGL ES / WGL**, and **Software**) implement `GR_BUFFER_AUXBUFFER` locks/readback and `ZA16` depth-mask writes (`lfb = full` is the default in `glide-dosbox` profiles `gng` and `dbx`). Titles that lock or paint into the depth buffer — such as cockpit overlays or horizon depth masks in *Archimedean Dynasty* — work directly.
- **OpenGLide**: `grguLfb.cpp` ignores `GR_BUFFER_AUXBUFFER` on lock/unlock (`glReadBuffer` falls back to `GL_FRONT`, and aux writes are converted from `RGB565` into color pixels drawn over `GL_BACK`/`GL_FRONT`). Running an aux-locking game on OpenGLide with `lfb = full` splats magenta/corrupted depth masks across the screen unless DOSBox overrides `lfb = full_noaux`.

### Per-Pixel Table Fog & `ADD2` / `MULT2` Modes

- **`glide-ng`**: Evaluates Glide's 64-entry logarithmic W-fog table **per pixel** inside fragment shaders and SIMD CPU kernels, implementing the hardware fog equation (`C_out = C_in * (1 - mult) * (1 - f) + C_fog * (1 - add) * f`) with full support for `GR_FOG_WITH_TABLE`, `GR_FOG_WITH_ITERATED_ALPHA`, `GR_FOG_ADD2`, and `GR_FOG_MULT2`.
- **OpenGLide**: Looks up `OpenGL.FogTable[(FxU16)(1.0f / v->oow)]` **per vertex** (`GLRender.cpp`) and passes the scalar fog coordinate through legacy `GL_EXT_fog_coord` (or omits fog entirely when that extension is missing). This is visibly worse on large near-to-far triangles (roads, floors, ocean surfaces, canyon walls): linear screen-space interpolation between vertex fog values causes fog density to bow and "swim" as the camera rotates, and the unchecked `FxU16` cast wraps modulo `65536` on very distant horizon vertices (`oow < 1/65535`). In addition, `grFogMode()` (`grguFog.cpp`) routes both `GR_FOG_ADD2` and `GR_FOG_MULT2` into a zero `GL_FOG_COLOR` branch and strips both bits from `Glide.State.FogMode` — which approximates `GR_FOG_ADD2` (`C_in * (1 - f)`) while **breaking `GR_FOG_MULT2`** (producing `C_in * (1 - f)` instead of `C_fog * f` in multi-pass fog scenes such as official SDK `test22`).

### `COMPARE_TO_BIAS` Depth Modes, Dual-TMU Texturing & Mipmaps

- **`COMPARE_TO_BIAS` & Its Ramifications**: On real 3dfx hardware, standard Z/W buffering compares `fragment_depth + bias` against the depth buffer, whereas `GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS` and `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS` compare the **constant `grDepthBiasLevel()` value** against the live depth buffer and write the **unbiased** fragment depth when the test passes. Because Voodoo1/Voodoo2 lacked a stencil buffer, engines used this mode to turn the 16-bit auxiliary buffer into a hardware stencil/mask channel. OpenGLide aliases both `COMPARE_TO_BIAS` modes directly onto plain Z-buffering and W-buffering (`grguDepth.cpp`), causing two visible classes of glitches:
  - **Broken depth-buffer stencil masks:** Games such as *Archimedean Dynasty* write cockpit strut masks into `GR_BUFFER_AUXBUFFER` via `ZA16` LFB transfers and then draw the 3D ocean with `WBUFFER_COMPARE_TO_BIAS`, bias `0`, and `GR_CMP_NOTEQUAL` so geometry only renders outside the cockpit mask. Without bias-compare testing, ocean polygons test against their own W instead of `0`, so cockpit masking fails and world geometry bleeds across the frame.
  - **Coplanar decals & layered HUD overlays:** Decals or overlays tested against a constant depth-bias sentinel either vanish or Z-fight against underlying surfaces.
  `glide-ng` implements both `COMPARE_TO_BIAS` modes faithfully across Vulkan, OpenGL ES/WGL, and Software.
- **Single-TMU Limit**: OpenGLide's `grSstQueryHardware()` hardcodes `nTexelfx = 1` (`SST-1`), whereas `glide-ng` exposes authentic single-, dual-, and tri-TMU topologies (`tmu_count = 1..3`) with full dual-TMU register combiners.
- **Mipmapping**: OpenGLide ships with `EnableMipMaps = 0` by default; `glide-ng` enables mipmap LOD chains by default (`test22`, *Screamer Rally*, *Carmageddon*, *Unreal* engines).

### DOS `GLIDE2X.OVL` Coverage & Cross-Wrapper Pairing

`glide-ng` builds a clean-room 32-bit OS/2 LE `glide2x.ovl` under `src/dos_ovl/` exporting **130** DOSBox Glide bridge entry points alongside Glide 2.11 `guFbReadRegion` / `guFbWriteRegion` support.

A frequent question is what happens if you point OpenGLide at `glide-ng`'s `glide2x.ovl` instead of the older OpenGLide/DOSBox OVL:

- **What it unlocks (*Blood*)**: Stock DOSBox/OpenGLide OVLs omit symbols such as `guEncodeRLE16`, `guEndianSwapBytes`, `guEndianSwapWords`, and `guTexCreateColorMipMap`. Using `glide-ng`'s `glide2x.ovl` satisfies DOS/4GW DLL symbol resolution so `3DFX.EXE` gets past load-time missing-import errors — though OpenGLide's host `libglide2x.so` still stubs `guEncodeRLE16()` (returning `1`) and `guTexCreateColorMipMap()` (returning `NULL`), whereas `glide-ng` implements them across all backends.
- **What it does *not* unlock (*Archimedean Dynasty*)**: Switching the `.OVL` alone cannot add host-side support for `GR_BUFFER_AUXBUFFER` (`lfb = full`), `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS`, or `FrontBufferPacer` front-buffer synchronization. *Archimedean Dynasty* still fails or renders incorrectly under OpenGLide even with `glide-ng`'s `glide2x.ovl`.

### Performance, Wayland Gamma & Modern Linux Compatibility

- **Texture & LFB Fast Paths**: OpenGLide relies on synchronous `glReadPixels()` / `glDrawPixels()` textured-quad roundtrips on LFB locks, which stall pipelined 3D engines on menus and HUD overlays. `glide-ng` uses a bounded content-addressed texture cache (`TryBindCachedTexture()`), GPU-blended sparse LFB overlay quads (`CpuLfbStaging`), batched polygon fans/vertex arrays, and coalesced front-buffer flushing (`FrontBufferPacer`). See [Glide 2.x Reference Benchmarks (`glide-ng` vs. OpenGLide)](benchmarking.md#32-glide-2x-640480-glide-ng-vs-openglide) for measured per-scene `glide2_bench` results across discrete and integrated GPUs.
- **Wayland Gamma**: OpenGLide applies `grGammaCorrectionValue()` via X11 `XF86VidModeSetGammaRamp` or `SDL_SetGammaRamp`, both of which are no-ops on Wayland compositors — leaving dark SST-1/Voodoo2 games dim at `1.0`. `glide-ng` executes the 256-entry RAMDAC gamma LUT inside Vulkan, OpenGL ES/WGL, and Software presentation on both X11 and Wayland.
- **DOSBox-X & Modern Linux Windowing**: OpenGLide behavior on modern Linux depends heavily on which OpenGLide fork/backend is in use:
  - **Upstream OpenGLide**: Targets SDL 1.2 (`SDL_SetVideoMode`) or raw X11 GLX (`--disable-sdl`) and does not support SDL2 DOSBox-X builds.
  - **Common `qemu-3dfx` SDL2 fork**: Passes DOSBox-X's 32-bit X11 window ID through `dlopen("libSDL2-2.0.so.0")` -> `unsetenv("SDL_VIDEODRIVER")` -> `SDL_CreateWindowFrom()` and creates a temporary `SDL_Renderer`, which fails or crashes inside `InitialiseOpenGLWindow()` on modern Linux distributions where DOSBox-X links SDL2 through `sdl2-compat` over SDL3.
  - **Context-hijacking SDL2 forks**: Forks patched to skip `dlopen` / `SDL_CreateWindowFrom()` and call `SDL_GL_GetCurrentWindow()` / `SDL_GL_GetCurrentContext()` directly *can* run under DOSBox-X on `sdl2-compat`/SDL3, at the cost of tightly sharing DOSBox's OpenGL context (requiring `output = opengl` and workarounds such as `SDL12COMPAT_OPENGL_SCALING=0` under SDL 1.2 `dosbox_openglide` so host scaling FBOs do not clash with wrapper drawing).
  - **`glide-ng`**: Isolates rendering inside `NativeSurfaceHost` child surfaces (`XCreateWindow` + `XShape` or Wayland `wl_subsurface`), avoiding context hijacking and running reliably across DOSBox-SVN, DOSBox-X (`sdl2-compat`/SDL3), X11, and Wayland without disabling emulator scaling.

---

## 3. Side-by-Side A/B Testing with `glide-dosbox`

When configured via [`glide-dosbox`](dosbox-launcher.md), you can compare `glide-ng` against OpenGLide or DOSBox's built-in software Voodoo from the same game directory without touching files inside the game tree:

```bash
# glide-ng Vulkan (default: DOSBox-SVN, lfb = full)
./run.sh --vk --debug=1

# OpenGLide reference (auto-uses configs/dosbox-svn-og.conf with lfb = full_noaux)
./run.sh og

# OpenGLide under DOSBox-X (auto-uses configs/dosbox-x-og.conf with lfb = full_noaux)
./run.sh og --emu=dbx
```

See [DOSBox Glide Launcher](dosbox-launcher.md#4-profiles--orthogonal-overrides) for full profile and `lfb` configuration details.
