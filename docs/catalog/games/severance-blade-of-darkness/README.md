# Severance: Blade of Darkness (2001 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2001 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3 / `2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · `800×600` · **`1024×768`** *(default & max in `r3Dfx Voodoo 1-2.dll`; auto-synced to `Config/3dfx.cfg` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo3` (default) · `Voodoo2` (`2.56`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/tick-underflow-fix.json`](./patches/tick-underflow-fix.json) |
| **Status** | Verified |

---

## Overview

Rebel Act Studios' 2001 dark-fantasy action RPG *Severance: Blade of Darkness* (also released as *Blade of Darkness*) ships a modular rasterizer architecture under `Bin/Raster/`, including a dedicated **Glide 2.x** plugin (`Bin/Raster/r3Dfx Voodoo 1-2.dll` → `glide2x.dll`) alongside Direct3D (`D3d.dll`) and OpenGL (`rOpenGL.dll`). The classic GOG release (`2.1.0.8`) ships DRM-free and pre-configured for Glide (`Config/Blade.config` raster index `4`) and runs cleanly through `glide-ng` once its bundled nGlide DLLs are removed.

The engine's signature real-time projected dynamic shadows, atmospheric canyon fog, torch/fire lighting, alpha-blended UI overlays, and live 3D character-select tavern render cleanly at `1024×768` across `glide-ng`'s Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software backends, matching the native OpenGL (`rOpenGL.dll`) baseline.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **Classic GOG `Bin/Blade.exe` + `Bin/Raster/r3Dfx Voodoo 1-2.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | DRM-free (`setup_blade_of_darkness_2.1.0.8.exe`). Remove GOG-bundled `glide*.dll`, `3DfxSpl*.dll`, and `nglide_*` from `Bin/` so `glide-ng` loads. Hardcoded max Glide resolution is `1024×768` (`Config/3dfx.cfg`). |
| **Retail CD `Bin/Blade.exe` (v1.00 / v1.001 `sevpatch.exe`)** | SecuROM v4 | No *(under Wine)* | Retail `Blade.exe` is wrapped in SecuROM v4 (`.cms_t` / `.cms_d`), which fails its optical-drive check (`"no disk inserted"`) under Wine even with CDEmu; use the classic DRM-free GOG edition. |
| **2021 Steam / GOG Remaster** | OpenGL / D3D11 | No | Modern re-release dropped legacy 3dfx Glide rasterizers. |
| **Classic `Bin/Blade.exe` + `rOpenGL.dll` / `D3d.dll`** | OpenGL / Direct3D | No *(Comparison baselines)* | Selectable via `Config/Blade.config` (`--variant=opengl` or `--variant=d3d` in [`game.sh`](./game.sh)). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `Bin/` next to `Blade.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`), removing GOG's bundled `glide.dll`, `glide2x.dll`, `glide3x.dll`, and `3DfxSpl*.dll`.

### Prefix & Media Setup (Wine)

1. Extract the classic DRM-free GOG Inno Setup installer (`innoextract`) into `drive_c/Codemasters/Severance`, flattening `app/` and deleting GOG's bundled nGlide DLLs from `Bin/`.
2. **Apply the declarative tick-underflow PE patch ([`patches/tick-underflow-fix.json`](./patches/tick-underflow-fix.json)):** Fixes an unsigned 32-bit fixed-timestep underflow in `Blade.exe` (`VA 0x0043B64D`) where negative/NaN clock deltas at level start wrap to `0xFFFFFFFF` / `0x80000000` and stall on the loading bar. With this patch applied, no CPU affinity pinning (`CPU_AFFINITY`) or `WINENTSYNC=0` workaround is needed.
3. **DirectShow intro video (`Data/video/EnglishUS/main.mpg`):** Wine's builtin `ddraw` returns `DDERR_INVALIDRECT` (`0x88760096`) in `quartz` VMR7, playing audio over a black screen. Using **`dxwrapper`** (`DEFAULT_DDRAW="dxwrapper"` in [`game.sh`](./game.sh)) fixes intro video playback while `glide-ng` handles all 3D Glide rendering.
4. **Resolution & Rasterizer Config:** `Config/Blade.config` (12-byte little-endian `uint32[3]`: `{7, raster_idx, 1}`, where `4` = `r3Dfx Voodoo 1-2.dll`, `3` = `D3d.dll`, `5` = `rOpenGL.dll`) and `Config/3dfx.cfg` (`{width, height, refresh}`, max `1024×768`).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` extracts the classic GOG installer, flattens `app/`, strips bundled nGlide DLLs, and applies `severance-blade-of-darkness/tick-underflow-fix` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear --force-grab-cursor -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./Blade.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo2 (Glide 2.56): swap glide-ng.ini -> glide-ng.voodoo2.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, replace GOG's `glide2x.dll` in `Bin/` with `glide-ng`'s `glide2x.dll`, place `glide-ng.ini` next to `Blade.exe`, and launch `Blade.exe`.)*

---

## Visual Progression Gallery

All captures depict the `1024×768` main menu, live 3D character-select screen (Zoe), and opening canyon tutorial across `glide-ng`'s Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software backends alongside the native OpenGL (`rOpenGL.dll`) baseline:

| Main Menu (`1024×768`, Vulkan) | Character Select — Zoe (`1024×768`, Vulkan) | Vulkan HQ (`1024×768`, `4× MSAA`) |
| :---: | :---: | :---: |
| ![Main Menu — Vulkan 1024x768](./images/menu_vk.jpg)<br>*Iron Mask Main Menu (`1024×768`, Vulkan)* | ![Character Select — Vulkan 1024x768](./images/charselect_vk.jpg)<br>*Live 3D Character Select (`1024×768`, Vulkan)* | ![Canyon Tutorial — Vulkan HQ](./images/scene_hq.jpg)<br>*Opening Canyon (`1024×768`, `4× MSAA`)* |

| `glide-ng` Vulkan (`1024×768`) | `glide-ng` OpenGL 3.3 Core (WGL) | `glide-ng` CPU Software (AVX-512) | Native OpenGL (`rOpenGL.dll`) |
| :---: | :---: | :---: | :---: |
| ![Canyon — Vulkan](./images/scene_vk.jpg)<br>*Opening Canyon (`1024×768`, Vulkan)* | ![Canyon — OpenGL WGL](./images/scene_gl.jpg)<br>*Opening Canyon (`1024×768`, OpenGL WGL)* | ![Canyon — CPU Software](./images/scene_sw.jpg)<br>*Opening Canyon (`1024×768`, CPU Software)* | ![Canyon — Native OpenGL](./images/scene_native_gl.jpg)<br>*Opening Canyon (Native `rOpenGL.dll` baseline)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because `r3Dfx Voodoo 1-2.dll` caps its native Glide resolution at `1024×768`, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) smooths character silhouettes and canyon rock edges cleanly on Vulkan.
- **Gamma / Brightness:** `r3Dfx Voodoo 1-2.dll` initializes `grGammaCorrectionValue(1.0)` (linear `1.0`), which appears darker than GOG's pre-boosted `rOpenGL.ini` (`GammaCorrection=20`, `Brightness=25`, `Contrast=10`). Adjust the in-game **Options → Video → Gamma** slider (which drives `grGammaCorrectionValue` directly) if you prefer brighter dungeon visibility.

---

## Quirks, Known Issues & Controls

- **Level-Load Stall (`Blade.exe` Fixed-Timestep Underflow):** Unpatched `Blade.exe` (`VA 0x0043B644`) compares signed `_ftol(floor(time / tick_step))` with unsigned `jae`/`ja`, causing negative/NaN level-transition timestamps to loop up to `4.29` billion simulation ticks on the loading bar. Applying [`patches/tick-underflow-fix.json`](./patches/tick-underflow-fix.json) (automated by [`game.sh`](./game.sh)) eliminates the stall completely.
- **Mipmapping & Contrast/Brightness (`r3dfx Voodoo1-2.txt`):** As documented in Rebel Act Studios' own `r3dfx Voodoo1-2.txt`, the Glide 2.x rasterizer disables hardware mipmapping and Contrast/Brightness sliders by design; use the in-game Gamma slider instead.
