# Nightmare Creatures (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, fixed Glide resolution) |
| **Frame Pacing** | ~`35–39 FPS` *(native engine tick pacing)* |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Kalisto Entertainment and Activision's 1997 gothic survival-horror beat-'em-up *Nightmare Creatures* ships a unified Win32 binary (`NC_V15.EXE` Glide Fix / `NC_V12.EXE` v1.2a) that dynamically loads **3dfx Glide 2.x** (`GLIDE2X.DLL`), **Direct3D** (`-D3D`), or built-in CPU software rendering (`-PC`). In Glide 2.x mode, the game renders 1834 London streets with smooth bilinear-filtered brickwork, distance fog, alpha-blended blood effects, and Redbook CD audio at `640×480`.

Under `glide-ng` with `Voodoo2` (`2.56`), *Nightmare Creatures* (`NC_V15.EXE`) runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, with clean `grGlideShutdown` teardown and identical visual output across all four backends.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`NC_V15.EXE`** *(Glide Fix)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Dynamically loads `GLIDE2X.DLL` by default when present. Fixed `640×480` Glide output. |
| **`NC_V12.EXE`** *(v1.2a)* | **Glide 2.x (`glide2x.dll`)** | **Yes** | Official v1.2a update (`--variant=v12`). |
| **`NC_V15.EXE -D3D`** | Direct3D 5 | No *(Comparison baseline)* | Launchable via `--variant=d3d`. |
| **`NC_V15.EXE -PC`** | DirectDraw (CPU) | No *(Comparison baseline)* | Built-in CPU software renderer (`--variant=sw_native`, point-sampled textures). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Activision\Nightmare Creatures\` next to `NC_V15.EXE` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Uncompressed CD Payload:** The retail `D:\setup.exe → splash.exe → InstallShield` chain stalls on a black screen under Wine, but the entire game lives uncompressed on the CD under `D:\data\`, `D:\crh\`, and `D:\help\`. Copy those folders directly into `C:\Activision\Nightmare Creatures\` with writable permissions and extract `NC_V15.EXE` (Glide Fix) into the same folder.
2. **Mixed-Mode CD Audio:** Keep the mixed-mode CD image (`nightmare_creatures.cue`) mounted via CDEmu so the game finds `D:\DATA\MAP0\Map0.001`, `D:\crh\`, and Redbook audio tracks.
3. **3D Card Utility:** Run `ncsetup.exe` (`./run.sh config`) if needed to confirm **3DFX** is selected.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` copies the CD payload and unpacks `NC_V15.EXE` / `NC_V12.EXE` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 640x480 via gamescope:
gamescope -W 640 -H 480 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./NC_V15.EXE"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `NC_V15.EXE` and launch directly.)*

---

## Visual Progression Gallery

All captures depict the opening 1834 London street (`640×480`) across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the built-in `-PC` software baseline and alley werewolf combat:

| London Street (`640×480`, Vulkan) | London Street (`640×480`, Vulkan HQ `4× MSAA`) | London Street (`640×480`, Built-in `-PC` Software) |
| :---: | :---: | :---: |
| ![London Street — Vulkan 640x480](./images/street_vk.jpg)<br>*London Street (`640×480`, Vulkan)* | ![London Street — Vulkan HQ 640x480](./images/street_hq.jpg)<br>*London Street (`640×480`, `4× MSAA`)* | ![London Street — Built-in -PC Software](./images/street_sw_native.jpg)<br>*Built-in `-PC` software baseline (no bilinear)* |

| London Street (`640×480`, OpenGL WGL) | London Street (`640×480`, CPU Software) | Alley Combat (`640×480`, Vulkan) |
| :---: | :---: | :---: |
| ![London Street — OpenGL WGL 640x480](./images/street_gl.jpg)<br>*London Street (`640×480`, OpenGL WGL)* | ![London Street — CPU Software 640x480](./images/street_sw.jpg)<br>*London Street (`640×480`, CPU Software)* | ![Alley Combat — Vulkan 640x480](./images/combat_vk.jpg)<br>*Werewolf alley combat (`640×480`, Vulkan)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because *Nightmare Creatures* renders at a fixed `640×480` in Glide mode, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) noticeably smooths polygonal silhouettes on Vulkan.

---

## Quirks, Known Issues & Controls

- **Fixed `640×480` Glide Resolution:** The Glide 2.x renderer is locked to `640×480` (`Res=7`) with no higher-resolution selector in-game.
- **No `Alt+Tab` in 3dfx Mode:** `NC_V15.EXE` explicitly disables `Alt+Tab` in 3dfx mode (*"ALT-TAB has not been implemented for the 3DFX/RUSH video card"*).
