# Need for Speed: High Stakes (1999 — Win32 3dfx Glide 3.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 *(v4.50 official patch, 2001)* |
| **Platform(s)** | `Win32 / Wine (glide3x.dll)` |
| **Glide API & Version** | **Glide 3.x** (`3.10` on Voodoo3 / `3.03` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` (menus) · `640×480` / `800×600` / `960×720` / `1024×768` (Voodoo2 max) · **`1600×1200`** unlocked on Voodoo3 (`1280×1024` is not offered by `voodoo2a.dll`) |
| **Frame Pacing** | Uncapped in-race (~64 FPS self-capped in 640×480 menus; `max_fps = 60` optional) |
| **Recommended Card Profile** | `Voodoo3` (default, unlocks `1600×1200`) · `Voodoo2` (`3.03`, up to `1024×768`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

EA Canada's 1999 racing title *Need for Speed: High Stakes* (*Need for Speed: Road Challenge* in Europe) builds on the modular **Thrash** renderer architecture introduced in *Need for Speed III* (`voodoo2a.dll` → `glide3x.dll`, `d3da.dll` → Direct3D 6, and `softtria.dll` → CPU software). Unlike *Need for Speed III*'s Glide 2.x driver, *High Stakes*'s `voodoo2a.dll` targets **Glide 3.x** (`glide3x.dll`) and queries available video modes dynamically through `grQueryResolutions`.

Under Glide 3.x, the full hardware graphics feature set unlocks — **Car Shading**, **Z-Buffer**, **Projected Headlights**, **Atmospheric Fog**, and **Lens Flare** (all greyed out under the `softtria.dll` software renderer) — alongside 3D animated menus (`640×480`) and clean `grSstWinOpen` transitions into high-resolution races (`1024×768` on `Voodoo2`, or `1600×1200` on `Voodoo3`).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`nfshs.exe` + `voodoo2a.dll`** *(v4.50)* | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Official v4.50 executable with EA's Glide 3.x Thrash driver. Full Car Shading, Z-Buffer, Projected Headlights, Fog, and Lens Flare. Unlocks `1600×1200` under `card_model = Voodoo3`. |
| **`nfshs.exe` + `d3da.dll`** *(v4.50)* | Direct3D 6 | No *(Not recommended on Wine)* | Direct3D Thrash driver (`Thrash Driver = d3d`, `Group = D3D`). Unplayably slow in menus under WineD3D and `dxwrapper`, and crashes with `EXCEPTION_ACCESS_VIOLATION` under `dgvoodoo` / `ddrawcompat`. |
| **`nfshs.exe` + `softtria.dll`** *(v4.50)* | CPU Software | No *(Comparison baseline)* | EA's built-in software Thrash driver (`--variant=software` in [`game.sh`](./game.sh)). Disables Car Shading, Z-Buffer, Projected Headlights, Fog, and Lens Flare; produces unfiltered textures and harsh shadow boxes. |

---

## Setup & Launch

Copy `win32/glide3x.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `nfshs.exe`, and remove any bundled stock `glide3x.dll`.

### Prefix & Media Setup (Wine)

The retail InstallShield 5 `D:\SETUP.EXE` commonly fails under Wine with `MoveData` error `-117`. Use the community Inno Setup 5.5 replacement installer (`NFS4RCHS.exe`, which installs v4.50 directly from the retail disc and requires `Version=winxp` or newer), then apply the 3dfx Thrash registry keys afterward (the installer resets them to `Software Renderer`):

```bash
WINEPREFIX=/path/to/prefix wineboot -u
WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d winxp /f

# After installation, select EA's Glide 3.x Thrash driver (keep Triple Buffer = 0):
KEY='HKLM\Software\Electronic Arts\Need For Speed High Stakes'
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'Group' /t REG_SZ /d '3Dfx' /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'Thrash Driver' /t REG_SZ /d 'voodoo2' /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v '3D Device Description' /t REG_SZ /d '3Dfx Voodoo 2' /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v '3D Card' /t REG_SZ /d '3Dfx Voodoo 2' /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'D3D Device' /t REG_DWORD /d 0 /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'Hardware Acceleration' /t REG_DWORD /d 1 /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'Triple Buffer' /t REG_DWORD /d 0 /f
WINEPREFIX=/path/to/prefix wine reg add "$KEY" /v 'Thrash Resolution' /t REG_SZ /d '1024x768' /f
```

*(On `win64` prefixes, mirror the `HKLM\Software\Electronic Arts\...` values under `HKLM\Software\Wow6432Node\...`, or use the bundled [`game.sh`](./game.sh) with `glide-wine`, which handles both `NFS4RCHS.exe` and `Wow6432Node` mirroring automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

*High Stakes* switches between DirectDraw intro/setup windows and `640×480` → `1024×768` / `1600×1200` Glide 3.x surfaces. Run either inside **`gamescope`** (default in [`game.sh`](./game.sh)) or natively without `gamescope` by pairing Wine with **`cnc-ddraw`** (`--no-gamescope --ddraw=cnc-ddraw`):

```bash
# Default Vulkan (Voodoo3, unlocks 1600x1200) via gamescope:
gamescope -W 1024 -H 768 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide3x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./nfshs.exe

# Alternative without gamescope (pair with cnc-ddraw for clean fullscreen/DPI handling):
./run.sh --no-gamescope --ddraw=cnc-ddraw

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo2 (up to 1024x768): swap glide-ng.ini -> glide-ng.voodoo2.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide3x.dll` and `glide-ng.ini` next to `nfshs.exe` and launch directly without `WINEDLLOVERRIDES`.)*

---

## Visual Progression Gallery

All captures depict the `640×480` frontend menu, *Celtic Ruins* track loading screen, and race start across `glide-ng`'s Vulkan `1×`, Vulkan `4× MSAA` HQ, OpenGL 3.3 Core (WGL), CPU Software (AVX2), and `Voodoo3` `1600×1200` configurations:

| | |
| :---: | :---: |
| ![Single Race Menu](./screenshots/01_menu_single_race.webp)<br>**1. Single Race Menu (`640×480`, Glide 3.x Vulkan)**<br>Animated 3D tiled frontend rendered through `voodoo2a.dll` with smooth `presentation_filter = linear` upscaling. | ![Celtic Ruins Loading](./screenshots/02_loading_celtic_ruins.webp)<br>**2. Track Loading Screen (`1600×1200`, `Voodoo3`)**<br>High-resolution *Celtic Ruins* circuit map unlocked under `card_model = Voodoo3`. |
| ![Race Start Vulkan 1x](./screenshots/03_race_start_vk_960.webp)<br>**3. Race Start — Vulkan `1×` (`960×720`, [`glide-ng.ini`](./glide-ng.ini))**<br>Porsche 911 Turbo under the tunnel with additive brake light blooms, distant mountain fog, and analog telemetry HUD. | ![Race Start Vulkan 4x MSAA HQ](./screenshots/04_race_start_hq_960.webp)<br>**4. Race Start — Vulkan `4× MSAA` HQ (`960×720`, [`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Smoothed car roofline, road markings, and tunnel silhouette with 24-bit gradients (`no_dither_sub = true`). |
| ![Race Start OpenGL WGL](./screenshots/05_race_start_gl_960.webp)<br>**5. Race Start — OpenGL 3.3 Core / WGL (`960×720`, `--gl`)**<br>Visual parity with Vulkan across tunnel lighting, countdown lamps, additive brake glows, and specular bodywork. | ![Race Start Software AVX2](./screenshots/06_race_start_sw_960.webp)<br>**6. Race Start — CPU Software AVX2 (`960×720`, [`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Pure CPU reference rasterizer matching GPU backends on fog depth, specular paint, and translucent gauges. |
| ![Race Launch Vulkan 1600x1200](./screenshots/07_race_launch_vk_1600.webp)<br>**7. Race Launch — `1600×1200` Vulkan (`Voodoo3`)**<br>Crisp native `1600×1200` Glide 3.x launch with alpha-blended tire smoke and razor-sharp tachometer dials. | ![Celtic Ruins Village Software AVX2](./screenshots/08_race_castle_sw_960.webp)<br>**8. Celtic Ruins Village — CPU Software AVX2 (`960×720`)**<br>Atmospheric valley fog, stone castle architecture, streetlights, and smooth horizon gradients. |
| ![Comparison Baseline Software Chase](./screenshots/09_ref_software.webp)<br>**9. Comparison Baseline — EA Software (`softtria.dll`, Chase Cam)**<br>Unfiltered textures, harsh black shadow box under the car, no valley fog, no car shading, and flat brake lights (`--variant=software`). | ![Comparison Baseline Software Cockpit](./screenshots/10_ref_software_cockpit.webp)<br>**10. Comparison Baseline — EA Software (`softtria.dll`, Cockpit Cam)**<br>Blocky unfiltered dashboard, no atmospheric fog, and disabled hardware lighting compared to Glide 3.x. |

---

## Visual Quality & Performance Tuning

* **Recommended Card Profile (`Voodoo3` vs `Voodoo2`)**: `card_model = Voodoo3` (default in [`glide-ng.ini`](./glide-ng.ini) and [`glide-ng.hq.ini`](./glide-ng.hq.ini)) unlocks **`1600×1200`** in *Options → Graphics → Screen Size* via `grQueryResolutions` (`1280×1024` is not exposed by `voodoo2a.dll`). Use [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) if authentic `Voodoo2` (`3.03`) behavior capped at `1024×768` is preferred.
* **Menu Text Smoothness (`presentation_filter = linear`)**: The `640×480` frontend menus render typography onto textured Glide 3.x quads. With `presentation_filter = nearest`, non-integer upscaling onto high-DPI displays (such as 1600p/2160p panels) produces uneven pixel rows and stepped menu text on Vulkan and OpenGL ES. Keeping `presentation_filter = linear` smooths the `640×480` menu upscale cleanly across all GPU backends.
* **24-bit Gradients (`no_dither_sub = true`)**: Disables 16-bit RGB565 dither subtraction to keep twilight skies, atmospheric fog, and car bodywork reflections smooth.
* **Performance Profile (`1024×768` race)**: `voodoo2a.dll` submits ~250–285 draw calls per frame with ~1 state flush per draw and zero LFB writes (`LFB W=0`), making it lightweight on GPU backends (Vulkan ~5.9 ms median / ~170 FPS uncapped; OpenGL WGL ~10.1 ms / ~99 FPS uncapped) and hitting the 60 FPS cap on the multi-threaded AVX2 CPU software rasterizer when CPU affinity is left unpinned.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Do NOT Enable Triple Buffering (`AMF=5 screen.c(563)` Crash)**: Enabling **Triple Buffer** in *Options → Graphics → Advanced Settings* writes a flag into `SaveData/config.dat` that causes *High Stakes* to abort right after the intro movies with `Abort message: AMF=5 screen.c(563)` on subsequent launches. Always leave **Triple Buffer = Off** (Vulkan in `glide-ng` already manages a 4-image swapchain internally regardless of the game's buffer count). If triggered, delete `SaveData/config.dat` to recover.
* **Stock `D:\SETUP.EXE` MoveData `-117` Error**: Use the Inno Setup 5.5 replacement installer (`NFS4RCHS.exe`, requires `Version=winxp` in Wine) and re-apply the 3dfx Thrash registry keys afterward, because the installer resets the registry to `Software Renderer` (`softtri`).
* **`3dsetup.exe` Working Directory**: `3dSetup\3dsetup.exe` reads `3ddata.dat` from the current working directory and fails with `Error! Could not open data file.` if launched from the game root. Run it from inside `3dSetup\` (handled automatically by `./run.sh setup` in [`game.sh`](./game.sh)).
* **Alternative to `gamescope` (`--no-gamescope --ddraw=cnc-ddraw`)**: Launching with `--no-gamescope` alone can fail DirectDraw mode negotiation on HiDPI/Wayland desktops. Pairing `--no-gamescope` with `--ddraw=cnc-ddraw` provides a clean native fullscreen alternative to `gamescope`.
* **Multi-Core Affinity (`CPU_AFFINITY` unset by default)**: Leave `CPU_AFFINITY` unset so `glide-ng`'s multi-threaded AVX2/AVX-512 Software rasterizer scales across all cores (reaches the 60 FPS cap at `1024×768`, vs ~17 FPS when pinned to a single core). Only enable `# CPU_AFFINITY="0"` in [`game.sh`](./game.sh) if legacy FMV or race-timer races appear on a specific host.

### Useful Controls
* `Arrow Keys` — Steer / Accelerate / Brake
* `Space` — Handbrake
* `C` — Cycle Camera View (Bumper / Hood / Cockpit / Chase)
* `H` — Toggle Headlights
* `N` — Horn / Siren (Hot Pursuit)
* `Esc` — Pause / In-Race Graphics Menu
