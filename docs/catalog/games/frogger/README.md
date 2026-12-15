# Frogger (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (FROGGER.EXE → MRGLD16R.DLL → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2; requires Glide 2.43+) |
| **Glide Resolution(s)** | **`640×480`** *(only Glide resolution exposed by `VideoSetup.exe` / `MRGLD16R.DLL`)* |
| **Frame Pacing** | `25 FPS` *(PAL / v3.0e internal engine pacing)* |
| **Recommended Card Profile** | `Voodoo2` |
| **Verified Backends** | Vulkan · OpenGL ES 3.2 (WGL 3.3 Core) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Millennium Interactive and Hasbro Interactive's 1997 3D remake of *Frogger* brings the arcade classic into multi-zone 3D stages with Redbook CD-Audio music, Escape FMV cutscenes, and a native **3dfx Glide 2.x** renderer (`MRGLD16R.DLL` dynamically loading `glide2x.dll`).

Under `glide-ng`, **all three backends** — Vulkan (`1×` and `4× MSAA`), OpenGL ES / OpenGL 3.3 Core, and CPU Software — render cleanly at `640×480` with vibrant water caustics, smooth Gouraud-shaded vehicles and turtles, translucent exhaust particles, and crisp HUD overlays.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`FROGGER.EXE`** *(v3.0e)* + `MRGLD16R.DLL` | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Native 3dfx Glide renderer (`640×480`), selected via the 192-byte `MR_RENDERER_CORE` registry blob under `HKLM\Software\Hasbro Interactive\Frogger`. |
| `FROGGER.EXE` + `MRD3D16R.DLL` | Direct3D 5 | N/A | Optional comparison via `./run.sh --variant=d3d` (`MRD3DSetupRenderer`). |
| `VIDSETUP.EXE` (`C:\windows\VideoSetup.exe`) | Win32 setup | N/A | Enumerates games from `HKLM\Software\SCEE\Cambridge\GAMES` and writes `MR_RENDERER_CORE`. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/frogger && cd ~/Games/frogger
glide-wine init --catalog=frogger \
  --game-media-dir="/path/to/Frogger"

./run.sh install   # Unattended: extracts FROGGER/, DLLS/, ESCAPE/, stages VideoSetup.exe & MR*.DLL, seeds registry
./run.sh           # Mounts FROGGER.mds via CDEmu and launches FROGGER.EXE (Vulkan, Voodoo2, 640x480)
```

Optional overrides:

```bash
./run.sh --preset=hq       # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl              # OpenGL ES / OpenGL 3.3 Core backend
./run.sh --sw              # CPU Software Reference (AVX2 / AVX-512)
./run.sh --variant=d3d     # Native Direct3D comparison (MRD3D16R.DLL)
```

### Manual Windows / Wine Setup

1. Mount the mixed-mode retail CD (`FROGGER.mds`/`FROGGER.mdf`, volume `FROGGER`) on `D:` for Redbook CD-Audio tracks. Under Wine, register `HKLM\Software\Wine\Drives` `"d:"="cdrom"`.
2. Copy the contents of `FROGGER/`, `DLLS/`, and `ESCAPE/` (`WINPLAY.DLL` and codec DLLs) from the CD into `C:\Games\Frogger\`, and copy `VIDSETUP.EXE` to `C:\windows\VideoSetup.exe` and `MR*.DLL` to `C:\windows\syswow64\` (or `C:\windows\system32\` on 32-bit prefixes).
3. Copy `glide-ng`'s `glide2x.dll` and [`glide-ng.ini`](./glide-ng.ini) from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\Frogger\`.
4. Seed `HKLM\Software\Hasbro Interactive\Frogger` (`MR_RENDERER_CORE` for `MRgld16R.dll` / `MRGlideSetupRenderer`, `Valid=1`, `Radio=3` — automated in [`game.sh`](./game.sh)) and launch `FROGGER.EXE`.

---

## Visual Progression Gallery

| Vulkan (`640×480`) — River & Turtles | Vulkan HQ (`4× MSAA`) — Highway Traffic |
| :---: | :---: |
| ![Vulkan River](./screenshots/river_vk.jpg) | ![Vulkan HQ Highway](./screenshots/highway_hq.jpg) |

| OpenGL ES (`640×480`) — River Logs | Software (`640×480`) — Riverbank Leap |
| :---: | :---: |
| ![OpenGL ES River](./screenshots/river_gl.jpg) | ![Software Leap](./screenshots/leap_sw.jpg) |

| Direct3D Comparison — Highway Traffic |
| :---: |
| ![Direct3D Highway](./screenshots/highway_d3d.jpg) |

---

## Visual Quality & Performance Tuning

* **Internal `25 FPS` Pacing:** European v3.0e (`FROGGER.EXE`) paces gameplay internally to `25 FPS`; leave `max_fps` commented out in `glide-ng*.ini` to avoid dual-limiter jitter.
* **Anti-Aliasing (`msaa = 4`, `glide-ng.hq.ini`):** Smooths diagonal vehicle silhouettes, turtle flippers, and foliage edges cleanly without affecting 2D HUD sprites.
* **Color & Scaling (`no_dither_sub = true`, `presentation_filter = linear`):** Eliminates 16-bit banding on water caustics and sky/grass gradients while providing clean fullscreen upscaling from native `640×480`.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Missing `WINPLAY.DLL` on manual copy:** `FROGGER.EXE` imports `WINPLAY.DLL` (plus `DEC130.DLL`, `EDEC.DLL`, `WINSDEC.DLL`, `WINSTR.DLL`) from the CD's `ESCAPE/` directory; extract `ESCAPE/` alongside `FROGGER/` and `DLLS/` (automated by `./run.sh install`).
* **`"Could not read value from Registry. Running the Video Setup Utility."`:** `FROGGER.EXE` reads the 192-byte `MR_RENDERER_CORE` binary value from `HKLM\Software\Hasbro Interactive\Frogger` (under `Wow6432Node` on 64-bit Wine). [`game.sh`](./game.sh)'s `pre_run()` hook writes the exact `MR_RENDERER_CORE` struct automatically for both default Glide (`MRgld16R.dll`) and `--variant=d3d` (`MRd3d16R.dll`).
* **Retail CD v3.0e already includes Patch 2.4:** The European v3.0e retail disc ships the same `FROGGER.EXE` and `MRGLD16R.DLL` binaries as `Frogger_24_patch.rar`, so no extra patch step is needed.

### Useful Controls
* `Arrow Keys` — Hop forward / back / left / right
* `Shift` / `Ctrl` — Super hop / tongue / croak
* `Esc` / `P` — Pause menu
