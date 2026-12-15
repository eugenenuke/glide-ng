# Incubation: Time Is Running Out (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2 / `2.48` on Voodoo1) |
| **Glide Resolution(s)** | Fixed `640×480` (`ENG3DFX.DLL` hardcodes `GR_RESOLUTION_640x480` around `640×480` LFB UI overlays) |
| **Frame Pacing** | Self-paced ~35–45 FPS in 3D tactical combat (uncapped in 2D LFB menus; `max_fps = 60` default) |
| **Recommended Card Profile** | `Voodoo2` (default) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `win32_overlay = false`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (`Voodoo1`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Blue Byte's 1997 turn-based 3D squad tactics classic *Incubation: Time Is Running Out* (part of the *Battle Isle* universe) pairs a 3D isometric/free-camera tactical battlefield with a `640×480` LFB-rendered metallic HUD frame and briefing interface. Launching `Incubation.exe -3dfx` activates `ENG3DFX.DLL` → `glide2x.dll`, upgrading the DirectX software renderer (`Incubation.exe -directx`) with bilinear-filtered industrial floor tiles, smooth Gouraud/dynamic lighting on space marines and Scay'Ger aliens, and crisp hardware depth buffering.

Because *Incubation* reads DirectInput mouse events directly on its main Win32 HWND, all presets set **`win32_overlay = false`** so the pointer works seamlessly across Vulkan, OpenGL 3.3 Core (WGL), and CPU Software backends.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Incubation.exe -3dfx`** + `ENG3DFX.DLL` | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Fixed `640×480` hardware Glide 2.x mode with write-only LFB UI/menus around the 3D tactical viewport. |
| **`Incubation.exe -directx`** + `Eng3d.dll` | DirectDraw / Software | No *(Comparison baseline)* | Unfiltered software 3D renderer (`--variant=software` in [`game.sh`](./game.sh)). |

---

## Setup & Launch

### Automated Setup via `glide-wine` (Recommended on Linux)

```bash
glide-wine init --game-dir=/path/to/incubation --catalog=incubation
cd /path/to/incubation
./run.sh install
./run.sh            # Vulkan default (--preset=hq | --gl | --sw)
```

Uses this title's [`game.sh`](./game.sh) recipe to scaffold the Wine prefix, apply title-specific registry/media setup, and inject `glide-ng` non-destructively via `WINEPATH`. See the [Wine / Proton Glide Launcher Guide](../../../user-guide/wine-launcher.md) for host configuration.

### Manual Wine / Windows Setup

Copy `win32/glide2x.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `Incubation.exe`, and remove any bundled stock `glide2x.dll`.

### Prefix & Media Setup (Wine)

`D:\Incubation\Install\SETUP.EXE` is a 16-bit InstallShield 5 stub (`winevdm.exe` fails on WoW64 Wine), and `data1.cab` is empty — all game files are stored uncompressed under `D:\Incubation\`. Copy `D:\Incubation\` into `C:\BlueByte\Incubation\`, create the `Work\` subdirectories expected by the engine, and register `App Paths\Incubation.exe` (automated by `./run.sh install` in [`game.sh`](./game.sh)):

```bash
mkdir -p /path/to/prefix/drive_c/BlueByte/Incubation/Work/{Options,Saves/PBM,Saves/Scenario,Temp}
WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Incubation.exe' \
  /ve /t REG_SZ /d 'C:\BlueByte\Incubation\Incubation.exe' /f
WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Incubation.exe' \
  /v Path /t REG_SZ /d 'C:\BlueByte\Incubation' /f
```

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan 1x (640x480, win32_overlay = false for DirectInput mouse)
WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  gamescope -w 640 -h 480 -f -F linear --force-grab-cursor -- \
  wine ./Incubation.exe -3dfx

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo1 (2.48): swap glide-ng.ini -> glide-ng.voodoo1.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `Incubation.exe` and launch `Incubation.exe -3dfx` directly without `WINEDLLOVERRIDES`.)*

---

## Visual Progression Gallery

All captures depict the `640×480` title artwork, LFB frontend menus, and *Spaceport* 3D tactical combat across `glide-ng`'s Vulkan `1×`, Vulkan `4× MSAA` HQ, OpenGL 3.3 Core (WGL), and CPU Software (AVX2) backends alongside the native DirectX software (`-directx`) baseline:

| | |
| :---: | :---: |
| ![Title Splash](./screenshots/01_title_splash.webp)<br>**1. Title Splash (`640×480`, LFB-Rendered Vulkan)**<br>Full-color title artwork rendered via write-only LFB blits through `ENG3DFX.DLL`. | ![Main Menu](./screenshots/02_main_menu.webp)<br>**2. Main Menu (`640×480`, Glide 2.x Vulkan)**<br>Industrial metallic UI with Space Marine backdrop and responsive DirectInput cursor (`win32_overlay = false`). |
| ![Spaceport Deployment Vulkan 1x](./screenshots/03_deploy_vk.webp)<br>**3. Squad Deployment — *Spaceport* (`Vulkan 1×`, [`glide-ng.ini`](./glide-ng.ini))**<br>Top-down 3D deployment grid inside the metallic `640×480` LFB command frame. | ![Tactical Combat Vulkan 4x MSAA HQ](./screenshots/04_combat_hq.webp)<br>**4. Tactical Combat — Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Anti-aliased metallic crates, hazard stripes, bilinear floor textures, and glowing muzzle flash against Scay'Ger aliens. |
| ![Tactical Combat OpenGL WGL](./screenshots/05_combat_gl.webp)<br>**5. Tactical Combat — OpenGL 3.3 Core / WGL (`640×480`, `--gl`)**<br>Exact parity with Vulkan across weapon fire, alpha-blended explosions, dynamic lighting, and radar HUD. | ![Tactical Combat Software AVX2](./screenshots/06_combat_sw.webp)<br>**6. Tactical Combat — CPU Software AVX2 ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Pure CPU reference rasterizer matching GPU backends cleanly at ~34 FPS in 3D combat. |
| ![Close-Up Firing Camera HQ](./screenshots/07_closeup_hq.webp)<br>**7. Close-Up Action Camera — Vulkan `4× MSAA` HQ**<br>Smooth Gouraud-shaded red power armor, directional facing indicators, and crisp metallic specular highlights. | ![Comparison Baseline DirectX Software](./screenshots/08_ref_directx_sw.webp)<br>**8. Comparison Baseline — DirectX Software (`Incubation.exe -directx`)**<br>Unfiltered nearest-neighbor crates and floor textures (`--variant=software`), contrasting sharply with Glide 2.x bilinear filtering. |

---

## Visual Quality & Performance Tuning

* **DirectInput Mouse (`win32_overlay = false`)**: Required across all presets so `Incubation.exe`'s main HWND receives DirectInput pointer events directly. Pair with `--force-grab-cursor` when running inside `gamescope`.
* **Performance Profile (`640×480`)**: Light ~54–56 draw / ~850–920 triangle 3D tactical frames with ~3–4 LFB writes/frame for the surrounding HUD (`LFB R` negligible). Vulkan (~3.1 ms) and OpenGL WGL (~3.3 ms) easily hit the game's ~35–45 FPS internal tactical pacing; CPU Software runs smoothly at ~34 FPS in 3D combat (~22 ms) and ~92 FPS in 2D menus.
* **Anti-Aliasing (`msaa = 4`) & Linear Scaling**: [`glide-ng.hq.ini`](./glide-ng.hq.ini) smooths oblique floor grids, marine silhouettes, and weapon beams inside the `640×480` 3D viewport while `presentation_filter = linear` keeps the LFB briefing typography clean on high-DPI displays.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Missing `Work\Options\` Causes Silent Exit**: *Incubation* immediately exits if `Work\Options\Game.opt` cannot be created (`STATUS_OBJECT_PATH_NOT_FOUND`). Create `Work/Options`, `Work/Saves/PBM`, `Work/Saves/Scenario`, and `Work/Temp` (automated in [`game.sh`](./game.sh)).
* **Spawns `Autorun.exe` on Launch**: Requires both the `HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Incubation.exe` registry entry and an explicit renderer flag (`-3dfx` or `-directx`).
* **Unresponsive Mouse Under Default Overlay**: Set `win32_overlay = false` (`GLIDE_NG_WIN32_OVERLAY=0`, baked into all presets) and include `--force-grab-cursor` in `GAMESCOPE_ARGS`.
* **Mixed-Mode `.cue` Filename Case**: Some rips reference uppercase `INCUBATION - TIME IS RUNNING OUT.BIN` inside the `.cue` while the `.bin` file is mixed-case; CDEmu handles it on most setups, or match the filename case if mounting fails.

### Useful Controls
* `Left Click` — Select Marine / Move / Target Enemy
* `Right Click` — Rotate Camera / Cancel Action
* `Arrow Keys` — Pan Tactical Camera
* `Enter` / `Space` — End Turn / Confirm
* `Esc` — Options / Quit Menu
