# Screamer 4x4 (2000 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, menus & low-res race) · **`800×600`** (`Res=8`, recommended in-race) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Clever's Development and Virgin Interactive's 2000 off-road simulation *Screamer 4x4* ships three dedicated Win32 renderer binaries: **3dfx Glide 2.x** (`Screamer4x4_glide.exe` → `glide2x.dll`), **OpenGL** (`Screamer4x4_gl.exe`), and **Direct3D** (`Screamer4x4_d3d.exe`). The Glide executable opens the 3D menus (rotating relief terrain and vehicle previews) at `640×480` and seamlessly switches to `800×600` (or `640×480`) in-race via `grSstWinOpen`.

Under `glide-ng` with `Voodoo2` (`2.56`), *Screamer 4x4* v1.2 runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, matching the native OpenGL renderer's terrain fog, alpha-tested pine trees and foliage, vehicle shadows, cockpit gauges, and 4x4 drivetrain HUD across all `640×480` ↔ `800×600` transitions and `grGlideShutdown`.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Screamer4x4_glide.exe`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Hardcodes `640×480` and `800×600` Glide resolutions; menus always run at `640×480`, and in-race resolution is selected under *Options → Graphics* (`800×600` recommended). |
| **`Screamer4x4_gl.exe`** | OpenGL | No *(Comparison baseline)* | Native OpenGL renderer (`--variant=gl`). |
| **`Screamer4x4_d3d.exe`** | Direct3D 7 | No *(Comparison baseline)* | Native Direct3D renderer (`--variant=d3d`). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Program Files (x86)\Virgin Interactive\Screamer 4x4\` next to `Screamer4x4_glide.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **CD Image Mounting:** The retail disc is a CD-ROM XA Mode 2 (`2352`-byte sector) image; mount it via **CDEmu** rather than `mount -o loop` / `fuseiso`.
2. **Bypassing InstallShield 5 Error `-117`:** Under Wine, the retail InstallShield 5 `SETUP.EXE` fails with error `-117` when copying read-only root DLLs (`XA_DSOUND_OUTPUT.DLL`). Extract `DATA1.CAB` natively with `unshield` (`data/*`, `l_eng/Language.cod`, `bigtextures/BigTextures.cod`), copy the loose CD root executables/DLLs with writable permissions, and create the empty runtime directories **`Cfg/`**, **`Saved/`**, **`Res/`**, and **`Cache/`** (missing `Res/` causes a NULL-pointer crash on race start when writing `Res\Start2_16.raw`).
3. **Official v1.2 Patch:** Set `HKLM\Software\clevers\4x4` (`Installpath` + `Language = eng`) in the Wine registry so `Screamer4x4Patch.exe` detects the installation cleanly and installs `Patch12.cod` + updated executables.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` handles CDEmu mounting, `unshield` extraction, writable runtime directories, registry keys, and staging/running the official v1.2 patch automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 800x600 via gamescope:
gamescope -W 800 -H 600 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./Screamer4x4_glide.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
# 640x480 gamescope variant: ./run.sh --variant=640
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `Screamer4x4_glide.exe` and launch directly.)*

---

## Visual Progression Gallery

All `glide-ng` in-race captures depict Cloud Peak Mountain (`800×600`, chase view) across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native OpenGL renderer baseline (`Screamer4x4_gl.exe`) and the `640×480` 3D Terrain Select relief map:

| Terrain Select (`640×480`, Vulkan HQ) | Cloud Peak Mountain (`800×600`, Vulkan) | Cloud Peak Mountain (`800×600`, Native OpenGL) |
| :---: | :---: | :---: |
| ![Terrain Select — Vulkan HQ 640x480](./images/terrain_hq.jpg)<br>*3D Terrain Select relief map (`640×480`, `4× MSAA`)* | ![Cloud Peak Mountain — Vulkan 800x600](./images/race_vk.jpg)<br>*Cloud Peak Mountain (`800×600`, Vulkan)* | ![Cloud Peak Mountain — Native OpenGL 800x600](./images/race_native_gl.jpg)<br>*Cloud Peak Mountain (Native OpenGL baseline)* |

| Cloud Peak Mountain (`800×600`, Vulkan HQ `4× MSAA`) | Cloud Peak Mountain (`800×600`, OpenGL WGL) | Cloud Peak Mountain (`800×600`, CPU Software) |
| :---: | :---: | :---: |
| ![Cloud Peak Mountain — Vulkan HQ 800x600](./images/race_hq.jpg)<br>*Cloud Peak Mountain (`800×600`, `4× MSAA`)* | ![Cloud Peak Mountain — OpenGL WGL 800x600](./images/race_gl.jpg)<br>*Cloud Peak Mountain (`800×600`, OpenGL WGL)* | ![Cloud Peak Mountain — CPU Software 800x600](./images/race_sw.jpg)<br>*Cloud Peak Mountain (`800×600`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) smooths vehicle rooflines, cockpit pillars, pine branches, and 3D menu relief edges cleanly on Vulkan.
- **In-Race Resolution:** Select **`800×600`** once under *Options → Graphics* in-game; the game remembers it in `Saved/` while keeping the menu screens at `640×480`.

---

## Quirks, Known Issues & Controls

- **Required Writable Directories:** When installing without `SETUP.EXE`, ensure `Cfg/`, `Saved/`, `Res/`, and `Cache/` exist inside the game folder; `Screamer4x4_glide.exe` crashes on race start if `Res/` is missing (`Res\Start2_16.raw`).
- **Pause Menu Focus:** If mouse focus is lost on the in-race pause bar (`Esc`), click inside the window or use arrow keys + `Enter` to select `quit` / `restart` / `continue`.
