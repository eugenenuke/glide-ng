# Descent: FreeSpace — The Great War (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** (`Res=7`, fixed across all retail renderers) |
| **Frame Pacing** | `60 FPS` VSync (`16.7 ms`) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, Linear) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) |
| **Status** | Verified |

---

## Overview

Volition and Interplay's 1998 space combat simulator *Descent: FreeSpace — The Great War* (released in Europe as *Conflict: FreeSpace — The Great War*) ships a unified Win32 binary (`FS.exe`) supporting **3dfx Glide 2.x** (`glide2x.dll`), Direct3D 5, and CPU software rendering at `640×480`.

Under `glide-ng` with `Voodoo2` (`2.56`), *FreeSpace* v1.06 runs cleanly with zero warnings across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, matching the native Direct3D renderer's fighter lighting, emerald HUD gauges, 3D target viewport, full-screen LFB menu blits, and clean `grGlideShutdown` teardown.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`FS.exe` v1.06** *(3DFX Glide)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Fixed `640×480` Glide 2.x. Requires the 2-byte [`patches/ram-check-fix.json`](./patches/ram-check-fix.json) patch on >2 GB RAM hosts. Also covers the ***Silent Threat*** expansion pack (same `FS.exe` engine & renderer). |
| **`FS.exe` v1.06** *(Direct3D)* | Direct3D 5 | No *(Comparison baseline)* | Launchable via `--variant=d3d`. |
| **`FreeSpace.exe`** | Win32 Launcher | Utility | Configuration dialog (`./run.sh config`); writes `HKLM\Software\Volition\FreeSpace`. |

---

## Setup & Launch

Copy `win32/glide2x.dll` from the `glide-ng-<version>-win32.zip` release archive (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\FreeSpace\` next to `FS.exe` (or into `syswow64` with `WINEDLLOVERRIDES="glide2x=n"`).

### Prefix & Media Setup (Wine)

1. **Install (Bypassing 16-bit `SETUP.EXE`):** Retail CD1's `SETUP.EXE` is a 16-bit InstallShield 5 stub (`krnl386.exe16`), and the retail discs are CD-ROM XA Mode 2 (`2352`-byte sector) images that require **CDEmu**. Because all game files are stored uncompressed on CD1, copy `fs.ex_` → `FS.exe`, `freespace.ex_` → `FreeSpace.exe`, `fred.ex_` → `Fred.exe`, `root.vp`, DLLs, and `Data/*` directly into `C:\Games\FreeSpace\`.
2. **Official v1.06 Patch & >2 GB RAM Fix:** Apply the official v1.06 patch (`PATCHUK_1.06/setup.exe`), then apply the 2-byte SHA-256-verified RAM check patch:
   ```bash
   python3 scripts/apply_catalog_patch.py freespace-the-great-war/ram-check-fix /path/to/FreeSpace/FS.exe
   ```
3. **Case-Sensitive Registry Value:** Set `HKLM\Software\Volition\FreeSpace\Videocard` to **`3DFX Glide`** (uppercase `DFX`).

*(Or use the bundled [`game.sh`](./game.sh) with `glide-wine`: `./run.sh install` copies the uncompressed CD1 payload, writes the registry keys, runs the v1.06 patch, and applies `BINARY_PATCHES` automatically.)*

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan (Voodoo2, Linear) at 640x480 via gamescope:
gamescope -W 640 -H 480 -F linear -- \
  env WINEPREFIX=/path/to/prefix WINEDLLOVERRIDES="glide2x=n" \
  GLIDE_NG_CONFIG=/path/to/glide-ng.ini wine "./FS.exe"

# Best Visuals (4x MSAA + Linear): swap glide-ng.ini -> glide-ng.hq.ini (or --preset=hq)
# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es (or --gl)
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini (or --preset=software)
```

*(On native Windows, place `glide2x.dll` and `glide-ng.ini` next to `FS.exe` and launch directly.)*

---

## Visual Progression Gallery

All captures depict the `640×480` Galatea Main Hall and Training Mission 1 (GTF Apollo instructor + 3D target viewport) across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software alongside the native Direct3D baseline:

| Galatea Main Hall (`640×480`, Vulkan HQ) | Training Mission 1 (`640×480`, Vulkan) | Training Mission 1 (`640×480`, Native Direct3D) |
| :---: | :---: | :---: |
| ![Galatea Main Hall — Vulkan HQ 640x480](./images/mainhall_hq.jpg)<br>*Galatea Main Hall (`640×480`, `4× MSAA`)* | ![Training Mission 1 — Vulkan 640x480](./images/combat_vk.jpg)<br>*Training Mission 1 (`640×480`, Vulkan)* | ![Training Mission 1 — Native Direct3D 640x480](./images/combat_d3d.jpg)<br>*Training Mission 1 (Native Direct3D baseline)* |

| Training Mission 1 (`640×480`, Vulkan HQ `4× MSAA`) | Training Mission 1 (`640×480`, OpenGL WGL) | Training Mission 1 (`640×480`, CPU Software) |
| :---: | :---: | :---: |
| ![Training Mission 1 — Vulkan HQ 640x480](./images/combat_hq.jpg)<br>*Training Mission 1 (`640×480`, `4× MSAA`)* | ![Training Mission 1 — OpenGL WGL 640x480](./images/combat_gl.jpg)<br>*Training Mission 1 (`640×480`, OpenGL WGL)* | ![Training Mission 1 — CPU Software 640x480](./images/combat_sw.jpg)<br>*Training Mission 1 (`640×480`, CPU Software)* |

---

## Visual Quality & Performance Tuning

- **Anti-Aliasing:** Because *Descent: FreeSpace* is fixed at `640×480`, [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`) noticeably smooths fighter hulls, beam weapons, and HUD lines on Vulkan.

---

## Quirks, Known Issues & Controls

- **`0MB of free memory` Error on >2 GB RAM Hosts:** Wine's `GlobalMemoryStatus()` clamps `dwTotalPhys` to `0xffffffff` (`-1` signed), tripping both the out-of-line (`VA 0x413c51`) and `WinMain`-inlined (`VA 0x413f07`) signed `jge` checks in `FS.exe` v1.06. Fixed cleanly by [`patches/ram-check-fix.json`](./patches/ram-check-fix.json).
- **Expansion Pack (*Silent Threat*):** Installs into the same `C:\Games\FreeSpace\` directory and uses the identical `FS.exe` Glide 2.x renderer and presets.
