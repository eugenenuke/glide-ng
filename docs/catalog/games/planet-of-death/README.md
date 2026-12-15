# Planet of Death / POD Gold (1997 — Win32 3dfx Glide 2.x & 2.11)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 *(OEM Glide 2.11, Feb 1997; POD Gold Glide 2.x, 1999)* |
| **Platform(s)** | `Win32 / Wine (glide2x.dll / glide.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2 / `2.48` on Voodoo1 — POD Gold) · **Glide 2.11** (`2.1.1` on Voodoo1 — OEM Edition) |
| **Glide Resolution(s)** | Fixed `640×480` on retail `PODX3DFX.EXE` (`DisplayMode=5` in `Ubi.ini`; `DisplayMode=6` `800×600` is GOG-build only) |
| **Frame Pacing** | Uncapped *(physics speed scales with FPS — `max_fps = 60` required in presets)* |
| **Recommended Card Profile** | `Voodoo2` (default, POD Gold) · `VoodooGraphics` (`2.11` OEM / `2.48` Gold) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `60 FPS` cap) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.glide211.ini`](./glide-ng.glide211.ini) (`Voodoo1` `2.11` OEM) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (`Voodoo1` `2.48`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Ubisoft's 1997 futuristic arcade racer *Planet of Death* (*POD Gold*) was one of the flagship Intel Pentium MMX + 3dfx Voodoo showcase titles of the era. Its 3dfx Glide 2.x executable (`PODX3DFX.EXE` → `glide2x.dll`) upgrades the software MMX renderer (`PODMMX.EXE`) with bilinear-filtered futuristic track geometry, perspective-correct metallic vehicles, smooth specular lighting, and LFB-rendered frontend menus.

Because *POD*'s simulation loop is coupled to frame rate when uncapped — reaching 700–1,200+ FPS on modern Vulkan/WGL GPUs and ~670 FPS on `glide-ng`'s AVX2 software rasterizer — a **`max_fps = 60`** cap is mandatory in all presets for authentic playable speed.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`PODX3DFX.EXE`** *(POD Gold + `PodHacks`)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | MMX + 3dfx Glide 2.x build. Requires `PodHacks` (or `POD_P4AMD_Patcher`) to bypass the 1997 Pentium MMX CPUID check; `PodHacks` also spoofs 16-bit desktop depth. |
| **`podx3dfx.exe` / `wpod3dfx.exe`** *(OEM Feb 1997 + `PodHacks`)* | **Glide 2.11 (`glide.dll`)** | **Yes (Verified)** | Original Pentium MMX OEM release importing **`glide.dll`**. Runs across Vulkan, OpenGL WGL, and CPU Software with [`glide-ng.glide211.ini`](./glide-ng.glide211.ini) (`WINEDLLOVERRIDES="glide=n"`). |
| **`WPOD3DFX.EXE`** *(POD Gold)* | Glide 2.x (`glide2x.dll`) | Yes *(Alternate)* | Non-MMX 3dfx Glide 2.x executable. |
| **`PODMMX.EXE`** *(POD Gold)* | CPU Software (MMX) | No *(Comparison baseline)* | Unfiltered software MMX renderer (`--variant=software` in [`game.sh`](./game.sh)). |
| **`PODD3DX.EXE`** *(POD Gold)* | Direct3D 5 | No *(Comparison baseline)* | Legacy Direct3D 5 executable. |

---

## Setup & Launch

### Automated Setup via `glide-wine` (Recommended on Linux)

```bash
glide-wine init --game-dir=/path/to/planet-of-death --catalog=planet-of-death
cd /path/to/planet-of-death
./run.sh install
./run.sh            # Vulkan default (--preset=hq | --gl | --sw)
```

Uses this title's [`game.sh`](./game.sh) recipe to scaffold the Wine prefix, apply title-specific registry/media setup, and inject `glide-ng` non-destructively via `WINEPATH`. See the [Wine / Proton Glide Launcher Guide](../../../user-guide/wine-launcher.md) for host configuration.

### Manual Wine / Windows Setup

Copy `win32/glide2x.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `PODX3DFX.EXE`, and remove any bundled stock `glide2x.dll`.

### Prefix & Media Setup (Wine)

`UBISETUP.EXE` on the retail disc is a legacy Win95 Ubisoft installer that fails under modern WoW64 Wine. Unpack the uncompressed CD payload (`DATA/`, `OSD/`, `GS.DLL`, `LOADER.INI`, and `POD*.EXE`) directly into `C:\UbiSoft\POD2_0\`, create `C:\windows\UbiSoft\Ubi.ini`, and apply `PodHacks` (via `./run.sh setup` in [`game.sh`](./game.sh)) to patch `PODX3DFX.EXE`:

```ini
; C:\windows\UbiSoft\Ubi.ini
[SYSTEM]
Language=English
Cdrom=D:\

[POD2_0]
Directory=C:\UbiSoft\POD2_0\
DisplayMode=5
```

*(Set `DisplayMode=5` for `640×480` or `DisplayMode=6` for `800×600` with `PodHacks` — handled automatically by `--variant=640` and `--variant=800` in [`game.sh`](./game.sh). For AVI intro/outro playback, copy `INSTALL/IR32_32.DLL` and `INSTALL/IR41_32.DLL` from the retail CD into `windows/syswow64` and register `vidc.iv31`, `vidc.iv32`, and `vidc.iv41` under `Drivers32`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan 1x (640x480, 60 FPS cap)
WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  gamescope -w 640 -h 480 -f -F linear -- wine ./PODX3DFX.EXE

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# 800x600 (with PodHacks): ./run.sh --variant=800
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo1 (2.48): swap glide-ng.ini -> glide-ng.voodoo1.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `PODX3DFX.EXE` and launch directly without `WINEDLLOVERRIDES`.)*

---

## Visual Progression Gallery

All captures depict the `640×480` LFB frontend menus, 3D vehicle selector, and *Beltane* race start across `glide-ng`'s Vulkan `1×`, Vulkan `4× MSAA` HQ, OpenGL 3.3 Core (WGL), and CPU Software (AVX2) backends alongside the native `PODMMX.EXE` software baseline:

| | |
| :---: | :---: |
| ![Main Menu](./screenshots/01_main_menu.webp)<br>**1. Main Menu (`640×480`, LFB-Rendered Vulkan)**<br>Industrial metallic frontend rendered via write-only LFB overlays with smooth `presentation_filter = linear` scaling. | ![Car Select](./screenshots/02_car_select.webp)<br>**2. Car Select — Gamma (`640×480`, Vulkan `4× MSAA` HQ)**<br>3D rotating vehicle preview framed inside the rusted steel stats console. |
| ![Race Start Vulkan 1x](./screenshots/03_race_start_vk.webp)<br>**3. Race Start — Vulkan `1×` (`640×480`, [`glide-ng.ini`](./glide-ng.ini))**<br>*Beltane* tunnel start at countdown `1` with smooth bilinear-filtered concrete textures and glowing ceiling strip lights. | ![Race Start Vulkan 4x MSAA HQ](./screenshots/04_race_start_hq.webp)<br>**4. Race Start — Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Anti-aliased vehicle silhouette, tunnel rails, and overhead structure with 24-bit gradients (`no_dither_sub = true`). |
| ![Race Start OpenGL WGL](./screenshots/05_race_start_gl.webp)<br>**5. Race Start — OpenGL 3.3 Core / WGL (`640×480`, `--gl`)**<br>Visual parity with Vulkan across track shading, reflections, countdown typography, and telemetry HUD. | ![Race Start Software AVX2](./screenshots/06_race_start_sw.webp)<br>**6. Race Start — CPU Software AVX2 ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Pure CPU reference rasterizer matching GPU backends cleanly at ~673 FPS uncapped (`60 FPS` capped). |
| ![Beltane Action HQ](./screenshots/07_race_action_hq.webp)<br>**7. High-Speed Action — *Beltane* (`Vulkan 4× MSAA` HQ)**<br>Glowing amber energy strip, multi-level industrial skyline, and clean alpha-blended lighting at 129 MPH. | ![Comparison Baseline PODMMX](./screenshots/08_ref_software_mmx.webp)<br>**8. Comparison Baseline — Software MMX (`PODMMX.EXE`)**<br>Unfiltered nearest-neighbor road and wall textures (`--variant=software`), highlighting the dramatic Glide 2.x bilinear upgrade. |

---

## Visual Quality & Performance Tuning

* **Mandatory Frame-Rate Cap (`max_fps = 60`)**: Uncapped, *POD* runs at 700–1,200+ FPS on Vulkan/WGL (~165–173 draws, ~940 triangles per race frame) and ~670 FPS on the AVX2 software rasterizer, making steering and race timers unplayably fast. Keep `max_fps = 60` (or `max_fps = 30` for classic Pentium 166 / Voodoo1 pacing).
* **Zero Wrapper Bottlenecks**: All three backends run with zero warnings/errors and write-only LFB menus (`LFB R=0`), leaving huge headroom for `4× MSAA` (`glide-ng.hq.ini`).
* **Smooth Scaling (`presentation_filter = linear`)**: Softens `640×480` / `800×600` non-integer upscaling on high-DPI displays; switch to `nearest` for crisp 1:1 retro pixels.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Legacy `UBISETUP.EXE` Installer Fails on WoW64 Wine**: Unpack the uncompressed CD payload directly from `POD Gold.iso` and generate `C:\windows\UbiSoft\Ubi.ini` (automated by `./run.sh install` in [`game.sh`](./game.sh)).
* **Modern CPU Detection & 16-bit Depth Check**: Stock `PODX3DFX.EXE` fails on post-Pentium-III CPUs and 32-bit desktops. Run `./run.sh setup` (`PodHacks.exe`) once and click `PODX3DFX.EXE` to enable the runtime hook (which also unlocks `DisplayMode=6` `800×600`).
* **Intel Indeo Video Codec (`You must install Indeo to play the video`)**: Leave Intel Indeo (`ir41_32.dll`) **uninstalled** under Wine — registering `ir41_32.dll` causes Wine's `avifile` player to hang on the Ubisoft splash screen after `grSstWinClose` when attempting to play `INTROPOD.AVI`. Without Indeo registered, *POD* displays a brief prompt and skips cleanly into the Glide 2.x main menu.
* **OEM Edition Exit Hang**: On the Feb 1997 OEM Glide 2.11 build (`podx3dfx.exe`), the game process may hang on exit *after* `grGlideShutdown (Glide 2.11)` has already completed cleanly (occurs across all 3 backends; kill the Wine process or exit `gamescope` cleanly).

### Useful Controls
* `Arrow Keys` — Steer / Accelerate / Brake
* `Space` — Brake / Handbrake
* `C` / `F1`–`F4` — Cycle Camera Views
* `Esc` — Pause / Skip Intro Videos
