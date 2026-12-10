# FreeSpace 2 (1999 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`) · **`1024×768`** (`Res=12`, recommended; requires `sparky_hi_fs2.vp`) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | **`Voodoo3` (`2.61`, default)** |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) |
| **Status** | Verified |

---

## Overview

Volition and Interplay's 1999 space combat simulator *FreeSpace 2* ships a unified Win32 binary (`FS2.exe`) supporting **3dfx Glide 2.x** (`glide2x.dll`) and Direct3D 5/6 at `640×480` and `1024×768` (high-resolution UI/cockpit art in `sparky_hi_fs2.vp`). Under Glide 2.x, *FreeSpace 2* uses volumetric alpha-blended nebulae, additive engine/weapon glows, translucent HUD gauges, 3D target viewports, and full-screen LFB blits in the 2D ready-room/briefing menus.

Under `glide-ng` with `Voodoo3` (`2.61`), *FreeSpace 2* v1.20 runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software at **`1024×768`**, matching the native 32-bit Direct3D renderer's nebula blending, fighter lighting, and HUD fidelity across all `640×480` ↔ `1024×768` cutscene/menu transitions and `grGlideShutdown`.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`FS2.exe` v1.20** *(3DFX Glide)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Supports `640×480` and `1024×768`. Requires the 1-byte [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) patch on >2 GB RAM hosts. |
| **`FS2.exe` v1.20** *(Direct3D 32-bit)* | Direct3D 5/6 | No *(Comparison baseline)* | Launchable via `--variant=d3d`. |
| **`FreeSpace2.exe`** | Win32 Launcher | Utility | Configuration dialog (`./run.sh config`); writes `HKLM\Software\Volition\FreeSpace2`. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\FreeSpace2\` next to `FS2.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **3-Disc Install (Bypassing 16-bit `Setup.exe`):** Retail CD1's `Setup.exe` is a 16-bit InstallShield 5 stub (`_INST16.EX_`) that fails under `win64` WoW64 (`krnl386.exe16`). Extract CD1 `data1.cab` natively via `unshield` (renaming `Executables/*.ex_` → `*.exe` and copying `Basic_Install_Files/`, `High_Res_Files/sparky_hi_fs2.vp`, `Intel_Anims/`, `Music_Compressed/`, `Hud_Config_Files/`, and `Data_Directory_Files/`), then extract the loose `.vp` and `.mve` files from CD2 and CD3 into `C:\Games\FreeSpace2\` for a full hard-drive install.
2. **Play Disc:** Mount **CD2** (`CDIMG`) when launching the game (CD1 is install-only: `CDIMG_INSTALL`).
3. **Official v1.20 Patch & >2 GB RAM Fix:** Run `fs21x-12.exe` against `C:\Games\FreeSpace2`, then apply the 1-byte SHA-256-verified RAM check patch:
   ```bash
   python3 scripts/apply_catalog_patch.py freespace-2/ram-check-fix /path/to/FreeSpace2/FS2.exe
   ```
4. **Case-Sensitive Registry Value:** `FS2.exe` checks `HKLM\Software\Volition\FreeSpace2\Videocard` with a **case-sensitive** substring match for `"3DFX Glide"` (uppercase `DFX`). Set `Videocard` to **`3DFX Glide (1024x768)`** (or `3DFX Glide (640x480)`).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` handles CD1 `unshield` extraction, CD2/CD3 payload copy, registry setup, the v1.20 patch, and `BINARY_PATCHES` automatically, and `pre_run()` switches `Videocard` automatically for `--variant=1024`, `--variant=640`, and `--variant=d3d`.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo3, Linear) at 1024x768 via gamescope:
gamescope -W 1024 -H 768 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./FS2.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software --gamescope=none)
# 640x480 Glide variant: ./run.sh --variant=640
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `FS2.exe` and launch directly.)*

---

## Visual Progression Gallery

All captures depict the `1024×768` Aquitaine Main Hall and Training Module TSM-103c (nebula backdrop + GTF Myrmidon instructor) across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native 32-bit Direct3D renderer baseline:

| Aquitaine Main Hall (`1024×768`, Vulkan HQ) | TSM-103c Nebula (`1024×768`, Vulkan) | TSM-103c Nebula (`1024×768`, Native Direct3D) |
| :---: | :---: | :---: |
| ![Main Hall — Vulkan HQ 1024x768](./images/mainhall_hq.jpg)<br>*Aquitaine Main Hall (`1024×768`, `4× MSAA`)* | ![TSM-103c — Vulkan 1024x768](./images/combat_vk.jpg)<br>*TSM-103c (`1024×768`, Vulkan)* | ![TSM-103c — Native Direct3D 1024x768](./images/combat_d3d.jpg)<br>*TSM-103c (Native Direct3D 32-bit baseline)* |

| TSM-103c Nebula (`1024×768`, Vulkan HQ `4× MSAA`) | TSM-103c Nebula (`1024×768`, OpenGL WGL) | TSM-103c Nebula (`1024×768`, CPU Software) |
| :---: | :---: | :---: |
| ![TSM-103c — Vulkan HQ 1024x768](./images/combat_hq.jpg)<br>*TSM-103c (`1024×768`, `4× MSAA`)* | ![TSM-103c — OpenGL WGL 1024x768](./images/combat_gl.jpg)<br>*TSM-103c (`1024×768`, OpenGL WGL)* | ![TSM-103c — CPU Software 1024x768](./images/combat_sw.jpg)<br>*TSM-103c (`1024×768`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) smooths fighter silhouettes and HUD lines at `1024×768` on Vulkan.
- **CPU Software Presentation Under `gamescope`:** On Wine + `gamescope`, GDI `StretchDIBits` presentation at `1024×768` can stall in XWayland; pass `--gamescope=none` when running `--preset=software` to bypass the compositor GDI bottleneck.

---

## Quirks, Known Issues & Controls

- **`0MB of free memory` Error on >2 GB RAM Hosts:** Wine's `GlobalMemoryStatus()` clamps `dwTotalPhys` to `0xffffffff` (`-1` signed), tripping `FS2.exe` v1.20's signed `jge` check at `VA 0x4072df`. Fixed cleanly by [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) (`jge` → unsigned `jae`).
- **Case-Sensitive `Videocard` Registry Key:** `FS2.exe` requires uppercase **`3DFX Glide`** (`3DFX Glide (1024x768)` or `3DFX Glide (640x480)`); lowercase `3Dfx` silently falls back to `640×480`.
