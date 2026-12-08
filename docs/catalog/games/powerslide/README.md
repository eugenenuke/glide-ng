# Powerslide (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | `640×480` · `800×600` · **`1024×768`** (in-game Video Options, default recommended) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL, with `--ddraw=dxwrapper`) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear, `win32_overlay=false`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Ratbag Games' 1998 post-apocalyptic off-road racer *Powerslide* (built on the Difference Engine) ships a unified Win32 binary (`powerslide.exe`) supporting both a built-in CPU software renderer and **3dfx Glide 2.x** (`glide2x.dll`) up to **`1024×768`**. Its Glide 2.x renderer makes extensive use of Voodoo2 dual-TMU hardware features: `grTexMultibase` / `grTexMultibaseAddress` split-mip addressing (updated after `grTexSource`), dual-TMU hardware trilinear filtering (`GR_COMBINE_FUNCTION_BLEND_OTHER` with `GR_COMBINE_FACTOR_LOD_FRACTION` and odd/even `GR_MIPMAPLEVELMASK_*` parity swaps), and `grHints(GR_HINT_STWHINT, GR_STWHINT_ST_DIFF_TMU0)` shared TMU0→TMU1 UV coordinates for 2D HUD and starting-gantry overlays.

Under `glide-ng` with `Voodoo2` (`2.56`), `win32_overlay = false`, and native Wine desktop presentation (`DEFAULT_GAMESCOPE="none"`), *Powerslide* runs cleanly at `1024×768` across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL with `--ddraw=dxwrapper`), and CPU Software with full pixel-for-pixel visual parity and clean `Esc` menu / race-resume transitions.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`powerslide.exe`** *(3dfx Glide mode)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Select **3dfx** and **`1024×768`** in the in-game *Video Options* menu. Uses Voodoo2 dual-TMU multibase trilinear filtering. |
| **`powerslide.exe`** *(Software mode)* | DirectDraw (CPU) | No *(Comparison baseline)* | Built-in software renderer selectable in-game for visual reference. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `powerslide.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Native CD copy (bypassing 16-bit InstallShield):** Stock `SETUP.EXE` is a 16-bit NE binary (`krnl386.exe16` fails under `win64` WoW64 Wine). Copy the uncompressed CD payload (`Common/*`, `Data/*`, and `English/powerslide.exe`) directly into `drive_c/Ratbag/Powerslide` (`chmod -R u+w`).
2. **Mixed-mode CD audio:** *Powerslide* uses a mixed-mode CD (Track 01 data + Tracks 02–10 Redbook Audio); mount `Powerslide.cue` via CDEmu for full in-game music.
3. **Keep `win32_overlay = false` with native Wine desktop (`--no-gamescope`):** `powerslide.exe` polls steering via DirectInput (`DISCL_FOREGROUND`) and calls `grSstWinClose()` on `Esc` to return to its 2D DirectDraw menu. Using `win32_overlay = false` without Gamescope keeps keyboard controls, the `Esc` pause menu, and race resume all working cleanly on Vulkan and Software.
4. **OpenGL WGL (`--gl`) requires `--ddraw=dxwrapper`:** Because `win32_overlay = false` shares the main `HWND` between Glide and the 2D DirectDraw menu, Wine's builtin `wined3d` OpenGL DirectDraw collides with WGL on race resume. Passing `--ddraw=dxwrapper` decouples the 2D menu cleanly so `--gl` handles `Esc` → menu → resume without crashing.

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` copies the uncompressed CD payload automatically and defaults to `DEFAULT_GAMESCOPE="none"`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear, win32_overlay=false) on native Wine desktop:
WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./powerslide.exe

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --hq)
# OpenGL 3.3 Core (WGL): use --gl --ddraw=dxwrapper (or GLIDE_NG_BACKEND=opengl_es with dxwrapper)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `powerslide.exe`, select **3dfx** and `1024×768` in Video Options, and launch `powerslide.exe`.)*

---

## Visual Progression Gallery

All `glide-ng` captures depict the Desert Canyon track at **`1024×768`** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the game's built-in software renderer baseline:

| Starting Grid & Gantry (`1024×768`, Vulkan) | Canyon Race (`1024×768`, Vulkan) | Canyon Race (Built-In Software Renderer) |
| :---: | :---: | :---: |
| ![Starting Grid — Vulkan 1024x768](./images/grid_vk.jpg)<br>*Starting Grid & Gantry (`1024×768`, Vulkan)* | ![Canyon Race — Vulkan 1024x768](./images/race_vk.jpg)<br>*Desert Canyon (`1024×768`, Vulkan)* | ![Canyon Race — Game Software](./images/race_game_sw.jpg)<br>*Desert Canyon (Game's built-in software baseline)* |

| Canyon Race (`1024×768`, Vulkan HQ `4× MSAA`) | Canyon Race (`1024×768`, OpenGL WGL) | Canyon Race (`1024×768`, CPU Software) |
| :---: | :---: | :---: |
| ![Canyon Race — Vulkan HQ 1024x768](./images/race_hq.jpg)<br>*Desert Canyon (`1024×768`, `4× MSAA`)* | ![Canyon Race — OpenGL WGL 1024x768](./images/race_gl.jpg)<br>*Desert Canyon (`1024×768`, OpenGL WGL + `dxwrapper`)* | ![Canyon Race — CPU Software 1024x768](./images/race_sw.jpg)<br>*Desert Canyon (`1024×768`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) enables `msaa = 4` and `no_dither_sub = true` on Vulkan at `1024×768`, smoothing canyon ridge silhouettes, suspension geometry, and the 3D direction arrow.
- **CPU Software Performance:** Even at `1024×768`, *Powerslide*'s lean geometry and `glide-ng`'s O(1) multibase composite cache keep the AVX2 / AVX-512 CPU software rasterizer locked at full speed.

---

## Quirks, Known Issues & Controls

- **Gamescope + `win32_overlay = false`:** Under Gamescope, returning to the 2D DirectDraw menu via `Esc` can leave a black screen on Vulkan; running on the native Wine desktop (`DEFAULT_GAMESCOPE="none"` / `--no-gamescope`) resolves this completely.
- **OpenGL WGL (`--gl`) Esc / Resume:** Always pair `--gl` with `--ddraw=dxwrapper` so Wine's `wined3d` DirectDraw does not fight WGL over the shared `HWND` during `grSstWinClose()` → `grSstWinOpen()`.
