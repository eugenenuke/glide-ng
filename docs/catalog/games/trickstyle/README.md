# TrickStyle (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` (`vidmode=9`) · **`800×600`** (`vidmode=10`, default & max 4:3) · `856×480` (`vidmode=11`, 16:9) *(auto-synced to `game.ini` via `--variant=<res>` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear, `win32_overlay=false`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Criterion Games' 1999 futuristic hoverboard racer *TrickStyle* (built on RenderWare) ships dedicated Win32 executables for **3dfx Glide 2.x** (`TS_3DFX.exe` → `glide2x.dll`) and Direct3D (`TS_D3D.exe`). RenderWare's hardcoded Glide 2.x mode table tops out at `800×600` (`vidmode=10`, plus `856×480` widescreen at `vidmode=11`), making **`Voodoo2` (`2.56`)** the natural default card profile.

Under `glide-ng` with `win32_overlay = false` (for DirectInput keyboard focus) and `game.ini` set to `800×600` (`vidmode=10`), *TrickStyle* runs cleanly across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software with zero warnings and full parity against native Direct3D (`TS_D3D.exe`).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`TS_3DFX.exe`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Dedicated RenderWare Glide 2.x binary (`TS_3DFX.exe resselect` opens the built-in resolution picker). Use `vidmode=10` (`800×600`) rather than the factory `vidmode=7` (`640×350`). |
| **`TS_D3D.exe`** | Direct3D 6 | No *(Comparison baseline)* | Selectable via `--variant=d3d` (`--variant=d3d_setup` for `resselect`) in [`game.sh`](./game.sh). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `TS_3DFX.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Native CD copy (bypassing 16-bit InstallShield):** Stock `SETUP.EXE` is a 16-bit NE binary (`krnl386.exe16` fails under `win64` WoW64 Wine). The entire game payload (`audio/`, `boards/`, `surfers/`, `tracks/`, `*.pak`, `*.ini`, `*.csv`, `*.sav`, `IFORCE2.dll`, `TS_3DFX.exe`, `TS_D3D.exe`) is uncompressed on the CD and can be copied directly into `drive_c/Acclaim/TrickStyle` (`chmod -R u+w`).
2. **Keep `win32_overlay = false`:** `TS_3DFX.exe` polls keyboard input via DirectInput (`IDirectInputDevice::SetCooperativeLevel`); `win32_overlay = false` in [`glide-ng.ini`](./glide-ng.ini) ensures the main window retains focus so menus never become unresponsive.
3. **Set `vidmode=10` (`800×600`) in `game.ini`:** The retail `game.ini` defaults to `vidmode=7`, which maps to `640×350` in RenderWare's Glide 2.x table; switching to `800×600` (`vidmode=10`, or running `./run.sh setup`) resolves startup delays and gives crisp 4:3 presentation.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` copies the uncompressed CD payload, applies `TrickStyle_fixed.rar` if present, and `pre_run()` syncs `game.ini` to `800×600` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear, win32_overlay=false) at 800x600 via gamescope:
gamescope -W 800 -H 600 -F linear --force-grab-cursor -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./TS_3DFX.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `TS_3DFX.exe`, run `TS_3DFX.exe resselect` to select `800 x 600 x 16`, and launch `TS_3DFX.exe`.)*

---

## Visual Progression Gallery

All `glide-ng` captures depict the Velodrome Guide and Jump Training Arena at **`800×600`** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native Direct3D (`TS_D3D.exe`) baseline:

| Jump Training (`800×600`, Vulkan) | Jump Training (`800×600`, Vulkan HQ `4× MSAA`) | Jump Training (Native Direct3D `TS_D3D.exe`) |
| :---: | :---: | :---: |
| ![Jump Training — Vulkan 800x600](./images/arena_vk.jpg)<br>*Velodrome Jump Training (`800×600`, Vulkan)* | ![Jump Training — Vulkan HQ 800x600](./images/arena_hq.jpg)<br>*Velodrome Jump Training (`800×600`, `4× MSAA`)* | ![Jump Training — Native Direct3D](./images/arena_d3d.jpg)<br>*Velodrome Jump Training (Native `TS_D3D.exe` baseline)* |

| Velodrome Guide (`800×600`, Vulkan) | Velodrome Guide (`800×600`, Vulkan HQ `4× MSAA`) | Guide Menu (`800×600`, OpenGL WGL) | Guide Menu (`800×600`, CPU Software) |
| :---: | :---: | :---: | :---: |
| ![Velodrome Guide — Vulkan](./images/guide_vk.jpg)<br>*Velodrome Guide (`800×600`, Vulkan)* | ![Velodrome Guide — Vulkan HQ](./images/guide_hq.jpg)<br>*Velodrome Guide (`800×600`, `4× MSAA`)* | ![Guide Menu — OpenGL WGL](./images/guide_gl.jpg)<br>*Guide Menu (`800×600`, OpenGL WGL)* | ![Guide Menu — CPU Software](./images/guide_sw.jpg)<br>*Guide Menu (`800×600`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because `TS_3DFX.exe` caps 4:3 Glide output at `800×600`, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`Voodoo2`, `msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`, `win32_overlay = false`) cleans up arena fencing, hoverboard silhouettes, and HUD overlays on Vulkan.
- **Widescreen Mode:** RenderWare's Glide 2.x table also exposes `856×480` (`vidmode=11`, selectable via `--variant=856` in [`game.sh`](./game.sh)).

---

## Quirks, Known Issues & Controls

- **Empty "Select 3D Device" Box in `resselect`:** The shared configuration dialog leaves the Direct3D device dropdown blank under `TS_3DFX.exe` because Glide 2.x is hardcoded; pick `800 x 600 x 16` under *Select Screen Resolution* and click **Play Trickstyle**.
- **Factory `640×350` Mode (`vidmode=7`):** Running with the unmodified CD `game.ini` (`vidmode=7`) opens `640×350` (`Res=5`) and can stall between splash screens; switching to `800×600` (`vidmode=10`, automated by [`game.sh`](./game.sh)) fixes it.
