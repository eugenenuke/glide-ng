# Dethkarz (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (Device Libraries/Vertigo 3Dfx (Glide 2).dll → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | `512×384` · `640×480` · **`800×600`** · **`1024×768`** *(max resolution in `Vertigo 3Dfx (Glide 2).dll`, selectable on first launch or via Options)* |
| **Frame Pacing** | `60 FPS` (`max_fps = 60`) |
| **Recommended Card Profile** | `Voodoo2` (unlocks all 4 modes up to `1024×768`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Beam Software and Melbourne House's 1998 futuristic combat racer *Dethkarz* runs on the Vertigo 3D engine with pluggable driver libraries under `Device Libraries/`, shipping native **3dfx Glide 2.x** (`Vertigo 3Dfx (Glide 2).dll` → `glide2x.dll`) alongside Direct3D and CPU Software plugins. Its 3dfx renderer delivers metallic car reflections, glowing neon Metro City signage, dynamic track lighting, lens flares, and smooth 60 FPS arcade racing.

Under `glide-ng` with the `Voodoo2` profile, *Dethkarz* runs with **zero warnings and zero critical errors** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software — sustaining locked `60.0 FPS` across every backend (including CPU Software) with zero LFB reads/writes and full visual parity across tracks, lighting, and HUD.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Dethkarz.exe` + `Vertigo 3Dfx (Glide 2).dll`** | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Appears as `3Dfx Voodoo Driver 1.00.0414` in the *Select 3D Graphics Driver* dialog (`512×384` through `1024×768` on `Voodoo2`). |
| `Dethkarz.exe` + `Vertigo Direct3D.dll` | Direct3D 6 | N/A | Selectable via `./run.sh --variant=d3d` (clears cached `Device` key so the driver picker opens). |
| `Dethkarz.exe` + `Vertigo Software (555/565).dll` | Native CPU Software | N/A | Selectable via `./run.sh --variant=soft`. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/dethkarz && cd ~/Games/dethkarz
glide-wine init --catalog=dethkarz \
  --cdimg=/path/to/dethkarz.nrg

./run.sh install   # Unattended: extracts DATA1.CAB (preserving "Device Libraries") + CD DATA/ + FMVs
./run.sh           # First launch opens Select 3D Graphics Driver -> pick 3Dfx Voodoo Driver (800x600 or 1024x768)
```

Optional overrides:

```bash
./run.sh --preset=hq       # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl              # OpenGL 3.3 Core (WGL)
./run.sh --sw              # CPU Software Reference (60 FPS capable)
./run.sh --variant=d3d     # Re-opens driver picker with native Direct3D
./run.sh --variant=soft    # Re-opens driver picker with native CPU Software
```

### Manual Windows / Wine Setup

1. Extract `DATA1.CAB` from the CD with `unshield -R` (preserving the space in `Device Libraries/`) into `C:\Games\Dethkarz\`, and copy `DATA/DETHKARZ.DKZ` + `DATA/FMV/*.VBC` into `C:\Games\Dethkarz\Data\`.
2. Mount `dethkarz.nrg` via CDEmu for the Redbook CD-Audio soundtrack and seed `HKLM\SOFTWARE\Melbourne House\Dethkarz` (`Install Path`, `Install Type = Full`).
3. Copy `win32/glide2x.dll` from the `glide-ng` release archive and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\Dethkarz\`.
4. Under Wine, set `WINEDLLOVERRIDES="glide2x=n"` and launch `Dethkarz.exe`.

---

## Visual Progression Gallery

| Vulkan `1×` (`glide-ng.ini`, Metro City) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Dethkarz Vulkan 1x Metro City](./screenshots/metro_vk.jpg) | ![Dethkarz Vulkan HQ Metro City](./screenshots/metro_hq.jpg) |
| **OpenGL 3.3 Core (WGL)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Dethkarz OpenGL 3.3 Core Metro City](./screenshots/metro_gl.jpg) | ![Dethkarz glide-ng Software Metro City](./screenshots/metro_sw.jpg) |
| **High-Speed Corner (`Vulkan HQ 4× MSAA`)** | **Lens Flare & Neon Turn Arrow (`OpenGL WGL`)** |
| ![Dethkarz Vulkan HQ Corner](./screenshots/metro_race_hq.jpg) | ![Dethkarz OpenGL Lens Flare](./screenshots/metro_flare_gl.jpg) |
| **Native Direct3D Baseline (`--variant=d3d`)** | **Native CPU Software Baseline (`--variant=soft`)** |
| ![Dethkarz Native Direct3D](./screenshots/metro_d3d_native.jpg) | ![Dethkarz Native Software](./screenshots/metro_sw_native.jpg) |

---

## Visual Quality & Performance Tuning

- **Default (`glide-ng.ini`, Voodoo2):** Locked `60.0 FPS` with zero LFB reads/writes and full metallic reflections, lens flares, and neon lighting on Vulkan and OpenGL 3.3 Core (WGL).
- **High Quality (`glide-ng.hq.ini`):** Enables `4× MSAA`, linear presentation filtering, and `no_dither_sub = true` for razor-sharp car silhouettes, checkered liveries, and distant skyline edges.
- **CPU Software (`glide-ng.software.ini`):** Zero LFB traffic allows the CPU Software backend to sustain locked `60.0 FPS` at `800×600` with identical lighting and reflections.

---

## Quirks, Known Issues & Controls

- **Do Not Use Gamescope (`DEFAULT_GAMESCOPE=""`):** *Dethkarz* plays DirectDraw intro FMVs before opening its Glide 2.x surface; Gamescope stalls on that transition with a black screen. Running natively works cleanly (if the intro FMVs initially appear in a small top-left box, press `Esc`/`Space` to skip straight to the fullscreen Glide menu, or `Alt+Tab` twice).
- **`Device Libraries` Directory Space:** Extracting `DATA1.CAB` without `unshield -R` renames `Device Libraries` to `Device_Libraries`, causing `"Received error number 2 from Vertigo"`. [`game.sh`](./game.sh) uses `extract_installshield` (`unshield -R`) to preserve exact directory names.
- **Software Backend Keyboard Focus:** On `--sw`, if arrow keys do not respond at the race start, click inside the game window once (or `Alt+Tab` out and back) to restore DirectInput keyboard focus.
- **Controls:** `Arrow keys` accelerate/brake/steer, `Ctrl` / `Space` fire weapons, `C` camera view, `Esc` pause/menu.
