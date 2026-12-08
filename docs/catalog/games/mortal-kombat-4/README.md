# Mortal Kombat 4 (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, hardcoded in `Mortal Kombat 4.exe` Glide 2.x mode) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Eurocom and Midway's 1998 3D fighting game *Mortal Kombat 4* ships a unified Win32 binary (`Mortal Kombat 4.exe`) supporting **3dfx Glide 2.x** (`glide2x.dll`, **`F5`**), Direct3D (**`F6`**), and CPU software rendering (**`F7`** / **`F9`** Hi-Res `640×480`). When `glide2x.dll` is present, the game automatically starts in `640×480` Glide 2.x mode with bilinear filtering, dynamic torch lighting, translucent mist/projectile effects, and depth fog.

Under `glide-ng` with `Voodoo2` (`2.56`), *Mortal Kombat 4* runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, including clean `grSstWinOpen` → `grSstWinClose` → `grGlideShutdown` transitions.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Mortal Kombat 4.exe`** *(F5: Glide 3D)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Starts in `640×480` Glide 2.x automatically. Official Patch 3 adds `F9` Hi-Res software mode and Win98/DX6/movie fixes; use the patched Patch 3 executable if Wine's MCI CD check rejects the mounted disc. |
| **`Mortal Kombat 4.exe`** *(F6: Direct3D)* | Direct3D 5/6 | No *(Comparison baseline)* | Switchable live in-game via `F6`. |
| **`Mortal Kombat 4.exe`** *(F7/F9: Software)* | DirectDraw (CPU) | No *(Comparison baseline)* | Switchable live in-game via `F7` / `F9`. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Program Files\Mortal Kombat 4\` next to `Mortal Kombat 4.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Install from CD:** Run `D:\SETUP.EXE` (`./run.sh install`), which installs cleanly into `C:\Program Files\Mortal Kombat 4\`.
2. **Official Patch 3 (and CD-check fix):** Retail `Mortal Kombat 4.exe` performs an MCI CD-audio TOC check that can prompt *"INSERT THE GAME CD"* under Wine even with the CloneCD image mounted via CDEmu; applying the patched Patch 3 `Mortal Kombat 4.exe` resolves this cleanly.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` runs `D:\SETUP.EXE` and applies the patched Patch 3 executable in `post_install()` if present under `PATCH_DIR`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 640x480 via gamescope:
gamescope -W 640 -H 480 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./Mortal Kombat 4.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `Mortal Kombat 4.exe` and launch directly.)*

---

## Visual Progression Gallery

All `glide-ng` captures depict the Practice Mode menu and Goro's Lair arena (Sonya vs. Sub-Zero) at **`640×480`** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the game's built-in software renderer baseline:

| Practice Menu (`640×480`, Vulkan) | Goro's Lair (`640×480`, Vulkan) | Goro's Lair (Built-In Software Renderer) |
| :---: | :---: | :---: |
| ![Practice Menu — Vulkan 640x480](./images/menu_vk.jpg)<br>*Practice Mode Menu (`640×480`, Vulkan)* | ![Goro's Lair — Vulkan 640x480](./images/arena_vk.jpg)<br>*Goro's Lair (`640×480`, Vulkan)* | ![Goro's Lair — Game Software](./images/arena_game_sw.jpg)<br>*Goro's Lair (Game's built-in software baseline)* |

| Goro's Lair (`640×480`, Vulkan HQ `4× MSAA`) | Goro's Lair (`640×480`, OpenGL WGL) | Goro's Lair (`640×480`, CPU Software) |
| :---: | :---: | :---: |
| ![Goro's Lair — Vulkan HQ 640x480](./images/arena_hq.jpg)<br>*Goro's Lair (`640×480`, `4× MSAA`)* | ![Goro's Lair — OpenGL WGL 640x480](./images/arena_gl.jpg)<br>*Goro's Lair (`640×480`, OpenGL WGL)* | ![Goro's Lair — CPU Software 640x480](./images/arena_sw.jpg)<br>*Goro's Lair (`640×480`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because *Mortal Kombat 4* locks Glide output to `640×480`, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) cleans up fighter silhouettes and stone archway edges on Vulkan.

---

## Quirks, Known Issues & Controls

- **In-Game Renderer & Options Hotkeys:** `F1` = Help, `F2` = Options, `F4` = Pause & Quit, `F5` = 3dfx Glide, `F6` = Direct3D, `F7` = Software, `F9` = Software Hi-Res (`640×480`, Patch 3).
- **Hardcoded `640×480` Glide Mode:** Glide 2.x mode always opens `GR_RESOLUTION_640x480` (`Res=7`).
