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
| **Depth Bias Compare Modes** | `COMPARE_TO_BIAS` mapped to standard Z/W buffering | Faithful two-pass / depth-bias comparison (`WBUFFER_COMPARE_TO_BIAS` and `ZBUFFER_COMPARE_TO_BIAS`) |
| **Table Fog Precision & Modes** | Per-vertex via legacy `GL_EXT_fog_coord`; strips `GR_FOG_ADD2` and `GR_FOG_MULT2` | Per-pixel 64-entry logarithmic W-table lookup in shaders/CPU kernels; full `WITH_TABLE`, `ITERATED_ALPHA`, `ADD2`, and `MULT2` |
| **Mipmapping Default** | Disabled by default (`EnableMipMaps = 0`) | Enabled by default across all backends with analytical LOD and trilinear blending |
| **Wayland Gamma Correction** | Broken (`SetGamma()` OS ramp calls are no-ops on Wayland -> stuck at `1.0`) | 256-entry RAMDAC gamma LUT applied directly inside every backend's presentation pass |
| **DOSBox `GLIDE2X.OVL` Bridge** | Stock DOSBox/OpenGLide OVL omits several `gu*` helpers | Clean-room GPL-3.0 `glide2x.ovl` exporting all 130 DOSBox bridge symbols plus `guFbReadRegion` / `guFbWriteRegion` |
| **LFB / Texture Performance** | Synchronous `glReadPixels` / `glDrawPixels` and fixed-function uploads | Content-addressed texture cache with zero-CPU-decode reuse, GPU sparse LFB overlay quads, and `FrontBufferPacer` |
| **Modern Linux (`sdl2-compat`/SDL3)** | Crashes in `InitialiseOpenGLWindow()` under DOSBox-X with SDL2-over-SDL3 | Native child-surface embedding (`NativeSurfaceHost`: X11 child `Window` / Wayland `wl_subsurface`) without touching host GL state |
| **Presentation Extras** | Basic scaling/filtering | Aspect-preserving letterboxing, configurable MSAA (`1×`–`16×`), optional Hyllian CRT shader, DXVK-style HUD, CSV perf telemetry, multi-frame PPM snapshots |

---

## 2. Where `glide-ng` Differs in Real Games

### Full Auxiliary LFB Support (`lfb = full`)

DOSBox's Glide pass-through supports two full-LFB modes: `lfb = full` (forwarding color and auxiliary depth buffers) and `lfb = full_noaux` (omitting `GR_BUFFER_AUXBUFFER`).

- **`glide-ng`**: All three backends (**Vulkan**, **OpenGL ES / WGL**, and **Software**) implement `GR_BUFFER_AUXBUFFER` locks/readback and `ZA16` depth-mask writes (`lfb = full` is the default in `glide-dosbox` profiles `gng` and `dbx`). Titles that lock or paint into the depth buffer — such as cockpit overlays or horizon depth masks in *Archimedean Dynasty* — work directly.
- **OpenGLide**: `grguLfb.cpp` ignores `GR_BUFFER_AUXBUFFER` on lock/unlock (`glReadBuffer` falls back to `GL_FRONT`, and aux writes are converted from `RGB565` into color pixels drawn over `GL_BACK`/`GL_FRONT`). Running an aux-locking game on OpenGLide with `lfb = full` splats magenta/corrupted depth masks across the screen unless DOSBox overrides `lfb = full_noaux`.

### Per-Pixel Table Fog & `ADD2` / `MULT2` Modes

- **`glide-ng`**: Evaluates Glide's 64-entry logarithmic W-fog table **per pixel** inside fragment shaders and SIMD CPU kernels, supporting `GR_FOG_WITH_TABLE`, `GR_FOG_WITH_ITERATED_ALPHA`, `GR_FOG_ADD2`, and `GR_FOG_MULT2`.
- **OpenGLide**: Looks up `OpenGL.FogTable[(FxU16)(1.0f / v->oow)]` **per vertex** and passes it through legacy `GL_EXT_fog_coord` (or omits fog entirely when that extension is missing). Large triangles exhibit linear vertex-interpolated fog swimming, and `grFogMode()` strips `GR_FOG_ADD2` / `GR_FOG_MULT2` down to a zero fog-color workaround rather than implementing true two-stage fog blending.

### `COMPARE_TO_BIAS` Depth Modes, Dual-TMU Texturing & Mipmaps

- **`COMPARE_TO_BIAS`**: OpenGLide aliases `GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS` and `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS` directly onto plain Z-buffering and W-buffering (`grguDepth.cpp`). `glide-ng` tracks the bias comparison semantics needed for coplanar decals, cockpits, and underwater HUD elements.
- **Single-TMU Limit**: OpenGLide's `grSstQueryHardware()` hardcodes `nTexelfx = 1` (`SST-1`), whereas `glide-ng` exposes authentic single-, dual-, and tri-TMU topologies (`tmu_count = 1..3`) with full dual-TMU register combiners.
- **Mipmapping**: OpenGLide ships with `EnableMipMaps = 0` by default; `glide-ng` enables mipmap LOD chains by default (`test22`, *Screamer Rally*, *Carmageddon*, *Unreal* engines).

### DOS `GLIDE2X.OVL` Coverage & Cross-Wrapper Pairing

`glide-ng` builds a clean-room 32-bit OS/2 LE `glide2x.ovl` under `src/dos_ovl/` exporting **130** DOSBox Glide bridge entry points alongside Glide 2.11 `guFbReadRegion` / `guFbWriteRegion` support.

A frequent question is what happens if you point OpenGLide at `glide-ng`'s `glide2x.ovl` instead of the older OpenGLide/DOSBox OVL:

- **What it unlocks (*Blood*)**: Stock DOSBox/OpenGLide OVLs omit symbols such as `guEncodeRLE16`, `guEndianSwapBytes`, `guEndianSwapWords`, and `guTexCreateColorMipMap`. Using `glide-ng`'s `glide2x.ovl` satisfies DOS/4GW DLL symbol resolution so `3DFX.EXE` gets past load-time missing-import errors — though OpenGLide's host `libglide2x.so` still stubs `guEncodeRLE16()` (returning `1`) and `guTexCreateColorMipMap()` (returning `NULL`), whereas `glide-ng` implements them across all backends.
- **What it does *not* unlock (*Archimedean Dynasty*)**: Switching the `.OVL` alone cannot add host-side support for `GR_BUFFER_AUXBUFFER` (`lfb = full`), `GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS`, or `FrontBufferPacer` front-buffer synchronization. *Archimedean Dynasty* still fails or renders incorrectly under OpenGLide even with `glide-ng`'s `glide2x.ovl`.

### Performance, Wayland Gamma & Modern Linux Compatibility

- **Texture & LFB Fast Paths**: OpenGLide relies on synchronous `glReadPixels()` / `glDrawPixels()` textured-quad roundtrips on LFB locks, which stall pipelined 3D engines on menus and HUD overlays. `glide-ng` uses a bounded content-addressed texture cache (`TryBindCachedTexture()`), GPU-blended sparse LFB overlay quads (`CpuLfbStaging`), batched polygon fans/vertex arrays, and coalesced front-buffer flushing (`FrontBufferPacer`).
- **Wayland Gamma**: OpenGLide applies `grGammaCorrectionValue()` via X11 `XF86VidModeSetGammaRamp` or `SDL_SetGammaRamp`, both of which are no-ops on Wayland compositors — leaving dark SST-1/Voodoo2 games dim at `1.0`. `glide-ng` executes the 256-entry RAMDAC gamma LUT inside Vulkan, OpenGL ES/WGL, and Software presentation on both X11 and Wayland.
- **Modern Linux SDL3 Compatibility**: On distributions where `sdl2-compat` routes SDL2 calls onto SDL3, OpenGLide crashes inside `InitialiseOpenGLWindow()` when run under DOSBox-X. `glide-ng` isolates presentation inside `NativeSurfaceHost` child surfaces (`XCreateWindow` + `XShape` or `wl_subsurface`), leaving DOSBox's own window and OpenGL context untouched.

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
