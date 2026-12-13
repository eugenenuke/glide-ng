# Carmageddon II: Carpocalypse Now (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (hardcoded in BRender `3dfx_win.bdd` / `CARMA2_HW.EXE`) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Stainless Software's 1998 vehicular combat racer *Carmageddon II: Carpocalypse Now* (built on Argonaut's BRender engine) ships a dedicated hardware-accelerated Win32 executable (`CARMA2_HW.EXE`) that defaults directly to **3dfx Glide 2.x** (`3dfx_win.bdd` → `glide2x.dll`) at `640×480` without requiring the launcher dialog, plus `-D3D` for Direct3D and `CARMA2_SW.EXE` for CPU software rendering.

Under `glide-ng` with `Voodoo2` (`2.56`), *Carmageddon II* runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, rendering translucent HUD overlays, LFB-drawn minimaps, distance fog, and car damage with full visual parity against native Direct3D (`CARMA2_HW.EXE -D3D`).

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`CARMA2_HW.EXE`** *(default)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Defaults directly to 3dfx Glide 2.x (`640×480`, `Res=7`) with no setup dialog needed. Use the unpacked official v1.2/2.0 executable to bypass retail SafeDisc v1 `.icd` protection. |
| **`CARMA2_HW.EXE -D3D`** | Direct3D 6 | No *(Comparison baseline)* | Selectable via `--variant=d3d` in [`game.sh`](./game.sh). |
| **`CARMA2_SW.EXE`** | DirectDraw (CPU) | No *(Comparison baseline)* | Selectable via `--variant=sw_native` in [`game.sh`](./game.sh). |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `CARMA2_HW.EXE` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

[`game.sh`](./game.sh) auto-detects the **GOG DRM-free edition** first and falls back to the **Retail CD** automatically (`glide-wine init --catalog=carmageddon-ii` → `./run.sh install` → `./run.sh`):

- **GOG Edition (Preferred):** `post_install()` unpacks `setup_carmageddon2*.exe` unattended via `innoextract`, strips GOG's bundled nGlide DLLs (`glide*.dll`, `3DfxSpl*.dll`) so `glide-ng`'s `glide2x.dll` loads via `WINEPATH`, and enables `DLL_OVERRIDES=("winmm=n,b")` so GOG's bundled OGG soundtrack (`music/Track02–08.ogg`) plays without mounting a CD.
- **Retail CD Fallback:**
  1. **Native CD copy (bypassing 16-bit InstallShield):** Stock `SETUP.EXE` is a 16-bit NE binary (`krnl386.exe16` fails under `win64` WoW64 Wine). Copy the uncompressed `carma/` and `data/` folders directly from the CD into `drive_c/Program Files (x86)/SCi/Carmageddon II` (`chmod -R u+w`).
  2. **Official v1.2/2.0 unpacked executable:** Retail CD `CARMA2_HW.EXE` (`159 KB`) is a SafeDisc v1 stub wrapping `CARMA2_HW.icd`; replace it with the unpacked official v1.2/2.0 `CARMA2_HW.EXE` (`2.68 MB`).
  3. **Mixed-mode CD audio:** Mount `CARMAGEDDON 2.cue` via CDEmu for full Redbook Audio tracks (Iron Maiden / Sentience soundtrack).

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 640x480 via gamescope:
gamescope -W 640 -H 480 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine ./CARMA2_HW.EXE

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --sw)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `CARMA2_HW.EXE` and launch `CARMA2_HW.EXE` directly.)*

---

## Visual Progression Gallery

All `glide-ng` captures depict Beaver City at **`640×480`** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native Direct3D (`CARMA2_HW.EXE -D3D`) baseline:

| Beaver City (`640×480`, Vulkan) | Beaver City Street (`640×480`, Vulkan) | Beaver City (Native Direct3D `-D3D`) |
| :---: | :---: | :---: |
| ![Beaver City — Vulkan 640x480](./images/race_vk.jpg)<br>*Beaver City (`640×480`, Vulkan)* | ![Beaver City Street — Vulkan 640x480](./images/street_vk.jpg)<br>*Beaver City Street (`640×480`, Vulkan)* | ![Beaver City — Native Direct3D](./images/race_d3d.jpg)<br>*Beaver City (Native `CARMA2_HW.EXE -D3D` baseline)* |

| Beaver City (`640×480`, Vulkan HQ `4× MSAA`) | Beaver City (`640×480`, OpenGL WGL) | Beaver City (`640×480`, CPU Software) |
| :---: | :---: | :---: |
| ![Beaver City — Vulkan HQ 640x480](./images/street_hq.jpg)<br>*Beaver City (`640×480`, `4× MSAA`)* | ![Beaver City — OpenGL WGL 640x480](./images/street_gl.jpg)<br>*Beaver City (`640×480`, OpenGL WGL)* | ![Beaver City — CPU Software 640x480](./images/street_sw.jpg)<br>*Beaver City (`640×480`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because BRender's `3dfx_win.bdd` hardcodes `640×480` on Glide, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) noticeably smooths car silhouettes, bridges, and road markings on Vulkan.

---

## Quirks, Known Issues & Controls

- **Hardcoded `640×480` Glide Mode:** Retail `3dfx_win.bdd` always opens `GR_RESOLUTION_640x480` (`Res=7`); use [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`) for sharper presentation.
- **No Setup Dialog Needed:** Running `CARMA2_HW.EXE` directly selects 3dfx Glide automatically; `./run.sh setup` (`carma2.exe`) is only needed if you want to adjust launcher options manually.
