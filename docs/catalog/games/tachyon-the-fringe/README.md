# Tachyon: The Fringe (2000 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3 / `2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · `800×600` · **`1024×768`** *(default & max playable; auto-synced to `RES=0..2` in `Tachyon.cfg` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | Internal `50.0 FPS` (`20.0 ms`) engine tick cap |
| **Recommended Card Profile** | `Voodoo3` (default) · `Voodoo2` (`2.56`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (`Voodoo2`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

NovaLogic's 2000 space combat simulator *Tachyon: The Fringe* ships a dedicated Glide 2.x hardware renderer (`Hw_3dfx.dll` → `glide2x.dll`, selected via `USE_HARDWARE=1` and `HW_TYPE=1` in `Tachyon.cfg`) alongside Direct3D (`Hw_d3d.dll`, `HW_TYPE=2`). Although NovaLogic hid 3dfx from the `Tachyon.exe` launcher picker before release, the GOG edition ships pre-configured for `HW_TYPE=1` and runs cleanly through `glide-ng` once its bundled nGlide DLLs are removed.

*Tachyon* exercises authentic 3dfx **4.12 floating-point (logarithmic) W-buffer `grDepthBiasLevel`** semantics — issuing `grDepthBiasLevel(-1024)` once at startup (`4096` LSBs per octave = `2^(-0.25) ≈ 0.841×` W scale), dual-TMU pass-through (`TMU1 → TMU0`), and a fullscreen `GR_BLEND_DST_COLOR + GR_BLEND_ONE` (`2×`) overbright pass. Under `glide-ng`, Vulkan, OpenGL 3.3 Core (WGL), and CPU Software render cleanly at `1024×768` with zero LFB reads and `11` total Vulkan PSOs.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **GOG DRM-Free `space.exe` + `Hw_3dfx.dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Remove GOG-bundled `glide*.dll` and `3DfxSpl*.dll` so `glide-ng` loads. Launch `space.exe` directly with `USE_HARDWARE=1` and `HW_TYPE=1` in `Tachyon.cfg`. |
| **Retail CD `SPACE.EXE` + `SPACE.ICD`** | SafeDisc v1 | No *(under Wine)* | Retail CD uses kernel-mode SafeDisc v1 (`secdrv.sys` / `drvmgt.dll`), which fails to decrypt `SPACE.ICD` on Wine; use the DRM-free GOG edition. |
| **`space.exe` + `Hw_d3d.dll`** | Direct3D 6/7 | No *(Comparison baseline)* | Selectable via `HW_TYPE=2` (`--variant=d3d` in [`game.sh`](./game.sh)). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `space.exe`, replacing GOG's bundled `glide2x.dll` (and removing `glide.dll`, `glide3x.dll`, and `3DfxSpl*.dll`).

### Prefix & Media Setup (Wine)

1. Extract the DRM-free GOG Inno Setup installer (`innoextract`) into `drive_c/NovaLogic/Tachyon`, flattening `app/` and deleting GOG's bundled `glide*.dll` / `3DfxSpl*.dll`.
2. Ensure `Tachyon.cfg` has **`USE_HARDWARE=1`** and **`HW_TYPE=1`** with **CRLF (`\r\n`)** line endings (`RES=0` `640×480`, `RES=1` `800×600`, `RES=2` `1024×768`; `RES=3` `1280×1024` clamps the in-game mouse cursor to `1024×768`).
3. Keep **`win32_overlay = false`** in [`glide-ng.ini`](./glide-ng.ini) so `space.exe` receives DirectInput/Win32 mouse input cleanly, and launch **`space.exe`** directly (rather than `Tachyon.exe`, which exits in the background and causes Gamescope to tear down the session).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` extracts the GOG installer, flattens `app/`, strips bundled nGlide DLLs, and configures `Tachyon.cfg` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear, win32_overlay=false) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear --force-grab-cursor -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./space.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# Authentic Voodoo2 (Glide 2.56): swap glide-ng.ini -> glide-ng.voodoo2.ini
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, replace GOG's `glide2x.dll` with `glide-ng`'s `glide2x.dll`, place `glide-ng.ini` next to `space.exe`, verify `HW_TYPE=1` in `Tachyon.cfg`, and launch `space.exe`.)*

---

## Visual Progression Gallery

All captures depict the `1024×768` title menu, the `1024×768 4× MSAA` Vulkan HQ station flyby, and the opening spacecraft sequence across `glide-ng`'s Vulkan, OpenGL 3.3 Core (WGL), and CPU Software backends alongside the native Direct3D (`Hw_d3d.dll`) baseline:

| Title Menu (`1024×768`, OpenGL WGL) | Space Station & Solar Panels (`1024×768 4× MSAA`, Vulkan HQ) |
| :---: | :---: |
| ![Title Menu — OpenGL WGL 1024x768](./images/menu_gl.jpg)<br>*Main Title Menu (`1024×768`, OpenGL WGL)* | ![Space Station — Vulkan 1024x768 4x MSAA](./images/station_hq_1024.jpg)<br>*Space Station (`1024×768 4× MSAA`, Vulkan HQ — clean 4.12 W-buffer occlusion)* |

| `glide-ng` Vulkan (`1024×768`) | `glide-ng` OpenGL 3.3 Core (WGL) | `glide-ng` CPU Software (AVX2/AVX-512) | Native Direct3D (`Hw_d3d.dll`) |
| :---: | :---: | :---: | :---: |
| ![Spacecraft — Vulkan](./images/scene_vk.jpg)<br>*Opening Flyby (`1024×768`, Vulkan)* | ![Spacecraft — OpenGL WGL](./images/scene_gl.jpg)<br>*Opening Flyby (`1024×768`, OpenGL WGL)* | ![Spacecraft — CPU Software](./images/scene_sw.jpg)<br>*Opening Flyby (`1024×768`, CPU Software)* | ![Spacecraft — Native Direct3D](./images/scene_d3d.jpg)<br>*Opening Flyby (`1024×768`, Native D3D baseline)* |

---

## Visual Quality & Performance Tuning

- **Reference Performance (`1024×768`, `0` LFB reads, locked `50.0 FPS` internal engine cap):**
  - **Vulkan (1×):** `49.9` median FPS (`19.93 ms` frame time, `3.47 ms` wrapper, `11` total PSO builds)
  - **Vulkan HQ (`4× MSAA`):** `50.0` median FPS (`19.95 ms` frame time, `3.29 ms` wrapper, `11` total PSO builds)
  - **OpenGL 3.3 Core (WGL):** `49.9` median FPS (`19.93 ms` frame time, `1.93 ms` wrapper)
  - **CPU Software (`1024×768`, AVX-512):** `45.8` median FPS (`21.26 ms` frame time, `11.90 ms` wrapper)
- **Anti-Aliasing:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`, `win32_overlay = false`) sharpens spacecraft wings, station trusses, and HUD vector rings with zero frame-rate penalty.

---

## Quirks, Known Issues & Controls

- **GOG bundled nGlide DLLs shadow `glide-ng`:** Delete `glide.dll`, `glide2x.dll`, `glide3x.dll`, and `3DfxSpl*.dll` from the game folder after installing GOG (`post_install()` in [`game.sh`](./game.sh) removes them automatically).
- **DirectInput / Win32 mouse requires `win32_overlay = false`:** All bundled presets disable the Win32 presentation overlay so menu and in-game mouse input work reliably.
- **Launch `space.exe` directly under Gamescope:** `Tachyon.exe` spawns `space.exe` and exits in the background, causing Gamescope to terminate the session (`Primary child shut down`). [`game.sh`](./game.sh) launches `space.exe` directly and keeps `Tachyon.exe` on `./run.sh setup`.
- **CRLF (`\r\n`) required in `Tachyon.cfg`:** `space.exe`'s config parser expects `\r\n` line endings; a bare LF on `RES=` causes it to skip the following `HW_TYPE=1` line and silently fall back to Direct3D (`Hw_d3d.dll`).
- **Creating a pilot slot:** Under **Single Player**, click an empty slot, type a callsign on the keyboard, and press **Enter** before clicking **Play**.
