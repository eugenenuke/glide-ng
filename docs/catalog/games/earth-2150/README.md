# Earth 2150: Escape from the Blue Planet (2000 — Win32 3dfx Glide 3.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 |
| **Platform(s)** | `Win32 / Wine (glide3x.dll)` |
| **Glide API & Version** | **Glide 3.x** (`3.10` on Voodoo3) |
| **Glide Resolution(s)** | `640×480` · `800×600` · `1024×768` · **`1280×1024`** · `1600×1200` *(Voodoo3 profile; selectable via `Setup.exe` or `--variant=1024|1280|1600` in [`game.sh`](./game.sh))* |
| **Frame Pacing** | Engine-paced (`~20 FPS` internal simulation tick) |
| **Recommended Card Profile** | `Voodoo3` (unlocks `1280×1024` and `1600×1200` in `Setup.exe` via `grQueryResolutions`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Reality Pump and TopWare Interactive's 2000 full-3D real-time strategy title *Earth 2150: Escape from the Blue Planet* runs on the Earth-2 engine and ships with native **3dfx Glide 3.x** (`glide3x.dll`, selectable as `Glide 0` in `Setup.exe`) alongside Direct3D HAL and OpenGL Hardware renderers. Its 3D RTS engine makes heavy use of mipmapped terrain and structure meshes (`grTexMultibase`, `grTexMultibaseAddress`), vertex arrays (`grDrawVertexArrayContiguous`), dynamic lighting, day/night cycles, translucent fog-of-war, alpha-blended construction beams, and live 3D unit/structure UI previews.

Under `glide-ng` with the `Voodoo3` profile at `1280×1024`, *Earth 2150* v2.8.7.1 runs with **zero warnings and zero critical errors** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software, with clean mipmap LOD transitions across camera zooms, zero depth/Z-fighting artifacts, zero LFB reads/writes, and full visual parity with the native OpenGL renderer.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Earth2150.exe` (Patch v2.8.7.1) + `Glide 0`** | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Core Glide 3.0 (`RendererType=2`, `BitDepth=16`). Patch v2.8.7.1 (`Earth2150.exe` + `WDFiles/Update008.wd`) replaces the SafeDisc v1 retail stub (`EARTH2150.ICD`) with a clean unpacked executable. |
| `Earth2150.exe` (`OpenGL Hardware`) | OpenGL | N/A | Available via `./run.sh --variant=opengl` (`RendererType=1`, `32-bit`) for side-by-side comparison. |
| `Earth2150.exe` (`Direct3D HAL`) | Direct3D 7 | N/A | Available via `./run.sh --variant=d3d` (`RendererType=0`, `16-bit`) for side-by-side comparison. |
| `Setup.exe` | Win32 Configurator | **Yes** | Run via `./run.sh setup` to benchmark/select renderer, resolution, and intro playback. |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/earth-2150 && cd ~/Games/earth-2150
glide-wine init --catalog=earth-2150 \
  --cdimg="/path/to/Earth 2150 Escape from the Blue Planet cd2.ccd"

./run.sh install   # Unattended: extracts CD1 data1.cab (unshield) + applies Patch 2871 + seeds registry
./run.sh           # Vulkan 1x, Voodoo3, 1280x1024 Glide 3.x (default)
```

Optional overrides:

```bash
./run.sh setup              # Open Earth 2150 Setup.exe (renderer, resolution, Play intro)
./run.sh --preset=hq        # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl               # OpenGL 3.3 Core (WGL)
./run.sh --sw               # CPU Software Reference (full engine speed at 1280x1024)
./run.sh --variant=1600     # 1600x1200 Glide 3.x (Voodoo3)
./run.sh --variant=1024     # 1024x768 Glide 3.x
./run.sh --variant=opengl   # Native OpenGL Hardware baseline
./run.sh --variant=d3d      # Native Direct3D HAL baseline
```

### Manual Windows / Wine Setup

1. Extract CD1's `data1.cab` (`unshield x data1.cab`) into `C:\Games\Earth2150\` (`program\*` → root, including `WDFiles\*.wd`, `ijl10.dll`, and `Setup.exe`), then apply **Patch v2.8.7.1** (`Earth2150.exe` → root, `Update008.wd` → `WDFiles\`).
2. Mount **CD2** (`EARTH2150_2`, containing `Game\Music\` and `Game\Video\`) as `D:`.
3. Seed `HKLM\Software\Topware\Earth 2150\BaseGame\FileSystem` (and `HKCU` / `Wow6432Node` on 64-bit Windows/Wine) with Reality Pump's `/>` recursive VFS suffix:
   - `OutputDir` = `C:\Games\Earth2150`
   - `DataPath` = `C:\Games\Earth2150/>;D:\Game/>`
4. Copy `win32/glide3x.dll` from the `glide-ng` release archive and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\Earth2150\`.
5. Under Wine, set `WINEDLLOVERRIDES="glide3x=n"`, run `Setup.exe` to select `Glide 0` at `1280×1024` (or `1600×1200`), and launch `Earth2150.exe`.

---

## Visual Progression Gallery

| Vulkan `1×` (`1280×1024`, Voodoo3) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Earth 2150 Vulkan 1x Base](./screenshots/base_vk.jpg) | ![Earth 2150 Vulkan HQ Base](./screenshots/base_hq.jpg) |
| **OpenGL 3.3 Core (WGL, `1280×1024`)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Earth 2150 OpenGL 3.3 Core Base](./screenshots/base_gl.jpg) | ![Earth 2150 glide-ng Software Base](./screenshots/base_sw.jpg) |
| **Native OpenGL Baseline (`--variant=opengl`)** | **Lunar Corp Dropship Construction (`Vulkan HQ`)** |
| ![Earth 2150 Native OpenGL Base](./screenshots/base_opengl_native.jpg) | ![Earth 2150 Vulkan HQ Dropship Beams](./screenshots/dropship_hq.jpg) |

---

## Visual Quality & Performance Tuning

- **Default (`glide-ng.ini`, Voodoo3 `1280×1024`):** Recommended starting point for Vulkan and OpenGL 3.3 Core (WGL). Using `card_model = Voodoo3` unlocks `1280×1024` and `1600×1200` in `Setup.exe` (`Voodoo2` caps at `1024×768`). *Earth 2150* performs zero LFB reads or writes during gameplay.
- **High Quality (`glide-ng.hq.ini`):** Enables `4× MSAA`, linear presentation filtering, and `no_dither_sub = true` for crisp structure edges, hazard stripes, and smooth orbital construction beams.
- **CPU Software (`glide-ng.software.ini`):** Because *Earth 2150* runs at an engine-paced `~20 FPS` simulation tick with zero LFB traffic, the CPU Software backend sustains near-full engine speed even at `1280×1024` with identical mipmaps and lighting.

---

## Quirks, Known Issues & Controls

- **Reality Pump `/>` VFS Suffix:** `Earth2150.exe` exits with `"Earth 2150 isn't properly installed"` if `DataPath` omits the `/>` recursive directory marker (`C:\Games\Earth2150/>;D:\Game/>`). [`game.sh`](./game.sh) seeds the exact `setup.ins` registry schema automatically and extracts CD1 unattended via `unshield` (avoiding InstallShield's mid-install Disk 2 swap prompt).
- **Intro Video Playback (`ShowOnStart`):** *Earth 2150*'s `.wd1` intro player streams from CD2 in a blocking loop that can starve the Win32 message pump on Linux compositors (triggering an unresponsive-window dialog and blocking `Esc`). [`game.sh`](./game.sh) defaults `Intro\ShowOnStart = 0`; re-enable **Play intro** anytime via `./run.sh setup`.
- **Controls:** `LMB` select / issue orders, `RMB` context action / cancel, mouse wheel or `+`/`-` zoom camera, `Arrow keys` / screen edges pan, `F1`–`F6` panels, `Esc` menu.
