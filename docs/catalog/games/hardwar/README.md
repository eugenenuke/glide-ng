# Hardwar: The Future Is Greedy (1998 — Win32 3dfx Glide 3.x / 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (glide3x.dll / glide2x.dll)` |
| **Glide API & Version** | **Glide 3.x** (`3.10`, default `3DMode=2`) · **Glide 2.x** (`2.61`, `--variant=glide2`, `3DMode=1`) |
| **Glide Resolution(s)** | `640×480` · `800×600` · **`1024×768`** *(max resolution in `Hardman.exe` U2.04)* |
| **Frame Pacing** | Engine-paced (`~27 FPS` internal simulation tick) |
| **Recommended Card Profile** | `Voodoo3` (single profile covering both Glide 3.x `3.10` and Glide 2.x `2.61` at `1024×768`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

The Software Refinery's 1998 open-world sci-fi trading and Moth-combat simulator *Hardwar: The Future Is Greedy* (set in the domed Titan crater city of Misplaced Optimism) ships with native **3dfx Glide 3.x** (`3DMode=2`, `glide3x.dll`) and **3dfx Glide 2.x** (`3DMode=1`, `glide2x.dll`) renderers alongside Direct3D (`3DMode=3`) and CPU Software (`3DMode=0`). Patch **U2.04** adds `1024×768` support, Glide 3.x rendering, dynamic lens flares, clouds, and fog-depth controls through the *Hardwar Manager* (`Hardman.exe`).

Under `glide-ng` with the `Voodoo3` profile at `1024×768`, *Hardwar* U2.04 runs cleanly across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software on both Glide 3.x and Glide 2.x with zero critical errors, zero LFB reads, full engine speed across all backends, and full visual parity with the native Direct3D renderer.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Hardman.exe` → `HardwarW.exe` (U2.04, `3DMode=2`)** | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Default in [`game.sh`](./game.sh) (`--variant=glide3`). Uses core Glide 3.0 with `1024×768`, mipmaps, lens flares, and clouds. |
| **`Hardman.exe` → `HardwarW.exe` (U2.04, `3DMode=1`)** | **Glide 2.x (`glide2x.dll`)** | **Yes** | Selectable via `./run.sh --variant=glide2` (or *Display → 3D Rendering → 3DFX Glide2* in `Hardman.exe`). |
| `Hardman.exe` → `HardwarW.exe` (`3DMode=3`) | Direct3D 6 | N/A | Available via `./run.sh --variant=d3d` for side-by-side visual comparison. |
| `Hardman.exe` → `HardwarW.exe` (`3DMode=0`) | Native CPU Software | N/A | Available via `./run.sh --variant=soft`. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/hardwar && cd ~/Games/hardwar
glide-wine init --catalog=hardwar \
  --cdimg=/path/to/HARD_UK1.cue

./run.sh install   # Extracts CD1 payload + applies U2.04 CAB patch & registry keys
./run.sh           # Opens Hardman.exe (Glide 3.x, Vulkan 1x, Voodoo3)
```

In the *Hardwar Manager* (`Hardman.exe`) **Display** tab, confirm **3D Rendering** is set to `3DFX Glide3` and **Game resolution** to `1024 x 768`, then click **Launch!** on the **Game** tab.

Optional overrides:

```bash
./run.sh --preset=hq          # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl                 # OpenGL 3.3 Core (WGL)
./run.sh --sw                 # CPU Software Reference (full engine speed at 1024x768)
./run.sh --variant=glide2     # 3DFX Glide 2.x (glide2x.dll)
./run.sh --variant=d3d        # Native Direct3D baseline
./run.sh --variant=soft       # Native CPU Software baseline
```

### Manual Windows / Wine Setup

1. Extract the CD1 payload (`Hardwar.res`, `HardwarW.exe`, `Hardman.exe`, `Media.txt`, `VFX.DLL`, `MFC42.DLL`, `MSVCRT.DLL`, `dsetup.dll`, `dsetup32.dll`) into `C:\Program Files (x86)\Hardwar\` and overlay the official **U2.04** patch CAB (`HardwarW.exe`, `Hardman.exe`, `Hardwar.res`, etc.).
2. Populate `HKCU\Software\Refinery\Hardman\Config` with `Installed="V2"`, `Version="U2.04"`, `RunPath`, `SourcePath` (`D:\`), `SavePath`, `DataPath`, `DataPath2`, and `GDVPath`–`GDVPath4` (`D:\`).
3. Copy `win32/glide3x.dll` and `win32/glide2x.dll` from the `glide-ng` release archive plus [`glide-ng.ini`](./glide-ng.ini) into the game directory.
4. Under Wine, set `WINEDLLOVERRIDES="glide3x,glide2x=n"` and launch `Hardman.exe` (keep `dsetup.dll` and `dsetup32.dll` in the game directory; `Hardman.exe` imports `DSETUP.dll`).

---

## Visual Progression Gallery

| Vulkan `1×` (`1024×768`, Glide 3.x) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Hardwar Vulkan 1x Depot](./screenshots/depot_vk.jpg) | ![Hardwar Vulkan HQ Depot](./screenshots/depot_hq.jpg) |
| **OpenGL 3.3 Core (WGL, `1024×768`)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Hardwar OpenGL 3.3 Core Depot](./screenshots/depot_gl.jpg) | ![Hardwar glide-ng Software Depot](./screenshots/depot_sw.jpg) |
| **Native Direct3D Baseline (`--variant=d3d`)** | **Titan Flight Cockpit (`Vulkan 1×`, `1024×768`)** |
| ![Hardwar Native Direct3D Depot](./screenshots/depot_d3d.jpg) | ![Hardwar Vulkan 1x Flight](./screenshots/flight_vk.jpg) |

---

## Visual Quality & Performance Tuning

- **Default (`glide-ng.ini`, Voodoo3 `1024×768`):** Recommended for both Glide 3.x (`--variant=glide3`) and Glide 2.x (`--variant=glide2`) on Vulkan and OpenGL 3.3 Core (WGL). *Hardwar* uses pure core Glide 3.0 / 2.x without VSA-100 extensions, zero LFB reads, and light UI LFB writes.
- **High Quality (`glide-ng.hq.ini`):** Enables `4× MSAA`, linear presentation filtering, and `no_dither_sub = true` for crisp Moth geometry, hangar grates, and clean cockpit HUD readouts.
- **CPU Software (`glide-ng.software.ini`):** Because *Hardwar* runs at an internal `~27 FPS` simulation tick with zero LFB reads, the CPU Software backend sustains full engine speed at `1024×768` with no frame drops.
- **In-Game Display Options:** Enable **Lens Flare** and **Clouds** in `Hardman.exe`'s **Display** tab; **MipMaps** and **Building Smoke** can also be toggled freely.

---

## Quirks, Known Issues & Controls

- **CD1 Installer & `Hardman.exe` Launch Requirement:** The retail `Setup.exe` invokes a legacy DirectX 5 `DSetup.DLL` installer that fails under modern Wine, and `HardwarW.exe` refuses to run directly (`"Please run Hardwar from the Hardwar Manager only."`). [`game.sh`](./game.sh) avoids this by extracting CD1 + the U2.04 CAB payload directly on the host, seeding the full `HKCU\Software\Refinery\Hardman\Config` schema (`Installed="V2"`, `GDVPath`–`GDVPath4`), and launching through `Hardman.exe`.
- **`dsetup.dll` Dependency:** `Hardman.exe` statically imports `DSETUP.dll`. Keep `dsetup.dll` and `dsetup32.dll` from CD1 in the game directory under Wine (which does not ship a builtin `dsetup.dll`).
- **Dynamic Lighting & Day/Night Cycle:** *Hardwar* smoothly transitions Titan's sky, fog, and terrain tinting across its in-game day/night cycle and hangar lighting zones.
- **Controls:** Mouse or arrow keys to steer Moth, `A`/`Z` throttle, `Space`/`LMB` primary fire, `Tab` target cycle, `F1`–`F6` camera views, `M` map/console, `Esc` menu.
