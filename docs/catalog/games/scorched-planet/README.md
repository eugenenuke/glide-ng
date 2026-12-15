# Scorched Planet (1996 — Win32 3dfx Glide 2.11)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1996 |
| **Platform(s)** | `Win32 / Wine (glide.dll)` |
| **Glide API & Version** | **Glide 2.11** (`2.1.1` on Voodoo1) |
| **Glide Resolution(s)** | Fixed `640×480` (`rwdlvood.dll` locks the Options resolution entry in the 3dfx build) |
| **Frame Pacing** | Uncapped (`max_fps = 60` default) |
| **Recommended Card Profile** | `VoodooGraphics` (`2.11`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo1` `2.11`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Criterion Studios' September 1996 sci-fi vehicle combat title *Scorched Planet* is one of the earliest commercial Win32 **3dfx Glide 2.11 (`glide.dll`)** releases, powered by Criterion's RenderWare 3dfx driver (`rwdlvood.dll`). Unlike the software build (`splanetw.exe`), `spvoodoo.exe` combines write-only LFB menu backdrops (`grLfbBegin` / `grLfbGetWritePtr` / `grLfbEnd`) with bilinear-filtered 3D terrain, transforming hovertank/fighter combat, atmospheric exponential fog (`guFogGenerateExp2`), and `SRC_ALPHA`-blended 3D menu widgets.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`spvoodoo.exe` + `rwdlvood.dll`** | **Glide 2.11 (`glide.dll`)** | **Yes (Recommended)** | Authentic 1996 RenderWare 3dfx Voodoo Graphics build (`D:\voodoo\`). Omit the CD's bundled 1996 `glide.dll`, `sst1init.dll`, and `fxmemmap.vxd`. |
| **`splanetw.exe`** | Win32 Software (8-bit) | No *(Comparison baseline)* | Unfiltered 8-bit Win32 software renderer; fails on stock WineD3D (`P8` palette), but runs cleanly via `--variant=software` (`RUN_DDRAW_software="dxwrapper"` in [`game.sh`](./game.sh)). |

---

## Setup & Launch

### Automated Setup via `glide-wine` (Recommended on Linux)

```bash
glide-wine init --game-dir=/path/to/scorched-planet --catalog=scorched-planet
cd /path/to/scorched-planet
./run.sh install
./run.sh            # Vulkan default (--preset=hq | --gl | --sw)
```

Uses this title's [`game.sh`](./game.sh) recipe to scaffold the Wine prefix, apply title-specific registry/media setup, and inject `glide-ng` non-destructively via `WINEPATH`. See the [Wine / Proton Glide Launcher Guide](../../../user-guide/wine-launcher.md) for host configuration.

### Manual Wine / Windows Setup

Copy `win32/glide.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `spvoodoo.exe`, and remove any bundled 1996 `glide.dll`, `sst1init.dll`, or `fxmemmap.vxd`.

### Prefix & Media Setup (Wine)

All game files are stored uncompressed on the retail disc under `D:\splanet\` and `D:\voodoo\`. Copy `D:\splanet\` plus `D:\voodoo\spvoodoo.exe` and `D:\voodoo\rwdlvood.dll` into `C:\ScorchedPlanet\` (automated by `./run.sh install` in [`game.sh`](./game.sh)).

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan 1x (Glide 2.11, single-core affinity avoids Esc-menu timer deadlock)
taskset -c 0 gamescope -w 640 -h 480 -f -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./spvoodoo.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide.dll` and `glide-ng.ini` next to `spvoodoo.exe` and launch directly without `WINEDLLOVERRIDES`.)*

---

## Visual Progression Gallery

All captures depict the `640×480` Options menu, LFB-rendered Smacker FMV briefing, and *Trial by Fire: Stage 1* Martian desert colony approach across `glide-ng`'s Vulkan `1×`, Vulkan `4× MSAA` HQ, OpenGL 3.3 Core (WGL), and CPU Software (AVX2) backends under **Glide 2.11 (`glide.dll`)**:

| | |
| :---: | :---: |
| ![Options Menu](./screenshots/01_options_menu.webp)<br>**1. Options Menu (`640×480`, Glide 2.11 Vulkan)**<br>Write-only LFB fiery backdrop paired with `SRC_ALPHA`-blended 3D icon widgets. | ![Mission Briefing FMV](./screenshots/02_mission_briefing.webp)<br>**2. Mission Briefing FMV (`640×480`, Glide 2.11 HQ)**<br>Smacker video playback (`smackw32.dll`) blitted cleanly through Glide 2.11 LFB writes. |
| ![Stage 1 Vulkan 1x](./screenshots/03_stage1_vk.webp)<br>**3. Stage 1 Colony Approach — Vulkan `1×` ([`glide-ng.ini`](./glide-ng.ini))**<br>Bilinear-filtered desert dunes, dusk sky horizon, colony domes, and green cockpit radar. | ![Stage 1 Vulkan 4x MSAA HQ](./screenshots/04_stage1_hq.webp)<br>**4. Stage 1 Colony Approach — Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Anti-aliased colony silhouettes and dune ridges with smooth 24-bit sunset gradients (`no_dither_sub = true`). |
| ![Stage 1 OpenGL WGL](./screenshots/05_stage1_gl.webp)<br>**5. Stage 1 Colony Approach — OpenGL 3.3 Core / WGL (`--gl`)**<br>Exact parity with Vulkan across terrain shading, fog distance, and cockpit instruments. | ![Stage 1 Software AVX2](./screenshots/06_stage1_sw.webp)<br>**6. Stage 1 Colony Approach — CPU Software AVX2 ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Pure CPU reference rasterizer matching GPU backends across both 3D terrain and `LOCAL_ALPHA` menu widgets (~276 FPS uncapped). |
| ![Comparison Baseline Software Menu](./screenshots/07_ref_software_menu.webp)<br>**7. Comparison Baseline — Win32 Software Menu (`splanetw.exe` + `dxwrapper`)**<br>8-bit paletted software menu (`--variant=software`), noticeably coarser than Glide 2.11. | ![Comparison Baseline Software Stage 1](./screenshots/08_ref_software_stage1.webp)<br>**8. Comparison Baseline — Win32 Software Stage 1 (`splanetw.exe` + `dxwrapper`)**<br>Blocky unfiltered terrain and colony domes, contrasting sharply with Glide 2.11 bilinear filtering and `4× MSAA`. |

---

## Visual Quality & Performance Tuning

* **Single-Core Affinity (`CPU_AFFINITY="0"`)**: Pinning `spvoodoo.exe` to a single core (`taskset -c 0`) eliminates multi-core Win95 timer / `Esc`-menu deadlocks while maintaining high frame rates across all three backends (uncapped medians on 1 core: OpenGL WGL ~500 FPS / `1.99 ms`, Vulkan ~326 FPS / `3.02 ms`, Software AVX2 ~276 FPS / `3.60 ms`).
* **Anti-Aliasing (`msaa = 4`) & Linear Scaling**: [`glide-ng.hq.ini`](./glide-ng.hq.ini) anti-aliases the `640×480` 3D terrain, hovercraft geometry, and menu icons cleanly without affecting the LFB backdrops.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Esc-Menu Hang on Multi-Core Hosts**: Always run with `CPU_AFFINITY="0"` (`taskset -c 0`, enabled by default in [`game.sh`](./game.sh)).
* **Disabled `RESOLUTION` Text in Options**: The 3dfx Voodoo build locks output to `640×480`; the `RESOLUTION` label in the Options popup is intentionally unpopulated/disabled on `spvoodoo.exe`.
* **Strip Bundled 1996 `glide.dll` / `sst1init.dll`**: Never copy `D:\voodoo\glide.dll`, `sst1init.dll`, or `fxmemmap.vxd` into the game folder so `rwdlvood.dll` loads `glide-ng`'s `glide.dll`.
* **`.cue` Filename Case**: Some rips reference uppercase `SCORCHED.PLANET-GP.BIN` inside the `.cue` while the `.bin` file is mixed-case; CDEmu handles it on most setups, or match the filename case if mounting fails.

### Useful Controls
* `Arrow Keys` — Steer / Pitch
* `Space` / `Ctrl` — Fire Weapons
* `T` — Transform (Hovertank ↔ Fighter)
* `Esc` — Pause / Options Menu
