# Motorhead (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 *(v3.0 / a3.1 / p3.1 patches: 1998–2000)* |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x (`glide2x.dll`, Voodoo2 `2.56` / Voodoo1 `2.48`)** |
| **Glide Resolution(s)** | `512×384` · `640×400` · `640×480` · `800×600` · `1024×768` (`Voodoo2` unlocks up to `1024×768` via `16 MB` FBI RAM; scroll right on `Screen size` in Options) |
| **Frame Pacing** | Uncapped (~200–250 FPS at `1024×768` `4× MSAA`; `max_fps = 60` optional) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, unlocks up to `1024×768`) · `VoodooGraphics` (`2.48`, up to `640×480`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`1×`, Vulkan) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear, recommended) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (Voodoo1 SST-1) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software `2×2 SSAA`) |
| **Helper File(s)** | [`game.sh`](./game.sh) (`glide-wine` Launcher) |
| **Status** | Verified |

---

## Overview

Digital Illusions CE's (*DICE*) futuristic TransAtlantic-style arcade racer pairs a sleek `640×400×8` DirectDraw radial tachometer menu with a fast hardware-accelerated 3D racing engine supporting **`voodoo` (3dfx Glide 2.x)**, **`display` (Direct3D 5 HAL)**, `psgl` (PowerSGL), and **`cliff` (DICE's CPU software rasterizer)**.

In **`voodoo`** mode, **`motor.exe`** runs an **inverted 16-bit Z-buffer** (`GR_DEPTHBUFFER_ZBUFFER`, `GR_CMP_GEQUAL`, cleared to `0`), specular chrome car-body reflection shading, additive headlamp beams, and per-frame **`GR_BUFFER_AUXBUFFER`** occlusion readbacks (`ZRead On`) that dynamically gate glowing red brake/taillight halos, trackside floodlight blooms, and stacked hexagonal lens-flare ghosts behind buildings, gantries, and opponent cars.

Under **`glide-ng`**, patched **`p3.1`** (European Retail) and **`a3.1`** (CreativeLabs OEM) builds launch cleanly at **`640×480`**, **`800×600`**, and native **`1024×768`** (unlocked by `glide-ng`'s `16 MB` Voodoo2 framebuffer profile) across **Vulkan** (`1×` and **`4× MSAA`**), **OpenGL 3.3 Core (WGL)**, and **CPU Software AVX2 (`2×2 SSAA`)**, paired with **`cnc-ddraw`** for flicker-free Smacker intro videos and radial menus.

---

## Editions, Patches & Executables

| Binary / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`motor.exe`** (`Renderer voodoo`, `a3.1`/`p3.1`: `1,085,952 B`, `a3.0`/`p3.0`: `1,101,312 B`, base OEM `a2.2`: `1,120,256 B`) | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Native **`1024×768`**, **`800×600`**, and **`640×480`** (`Voodoo2`; up to `640×480` on `Voodoo1`). Full bilinear filtering, car reflection shading, smooth shadow projection, overhead floodlight halos, brake/taillight glows, and hexagonal sun lens flares (`4× MSAA` cleanly anti-aliases chassis & guardrail edges). |
| **`motor.exe`** (`Renderer display`) | Direct3D 5 HAL | No *(Comparison baseline)* | Works on WineD3D when `glide2x.dll` is not loaded (`glide2x.dll` auto-defaults to `voodoo` if present). Comparable lighting and lens flares at `640×480`, without Glide `4× MSAA` smoothing. |
| **`motor.exe`** (`Renderer cliff`) | CPU Software (`DI's Software Driver`) | No *(Comparison baseline)* | Runs without hardware acceleration. Point-sampled road and wall textures, horizontal shading bands across wet asphalt, stepped polygon edges, and oversized HUD minimap. |
| **`motor.exe`** (`Renderer psgl`) | PowerVR `PowerSGL` | No | Legacy NEC/VideoLogic PowerVR PCX driver; ignored without `sgl.dll`. |

> **OEM vs. Retail Disc Layouts & Patches (`v3.0` → `a3.1`/`p3.1`):**
> - **CreativeLabs OEM bundle discs** (`a2.2`) store the installer under `mhead\Motor\disk1\data1.cab` and movies at `mhead\Movies\movies.pak` (alongside 10 Redbook CD audio tracks). Use the matching OEM patch executables (**`a3.0`** from `mhp30.exe`'s `CreativeLabs` group and **`a3.1`** from `MH_setup.exe`) so `motor.exe` reads `D:\mhead\movies\movies.pak` and plays live CD audio without subfolder symlinks.
> - **European/US Retail discs** store movies at `D:\movies\movies.pak`; use **`p3.0`** / **`p3.1`** (`Program_Executable_Files`) or `u3.1`.
> - Apply **`mhp30.exe`** (`v3.0`) first so `DataNoDiamond/Tracks/Track3/Packed` remaps merge case-insensitively into `Tracks/track3/Packed/`, and **`Game_Misc/`** + `Cars/Car11`–`Car14` are installed.
> - When extracting `a3.1` / `p3.1` from `Motorhead_Modern_OS_Installer` (`MH_setup.exe`), copy **only** the matching `motor.exe` — exclude its bundled `dgVoodoo2` (`Glide*.dll`, `DDraw.dll`, `D3D*.dll`) and `IndirectSound` (`dsound.dll`) DLLs so they do not shadow `glide-ng`.

---

## Setup & Launch

### Quick Start with `glide-wine` (Linux, Recommended)

```bash
glide-wine init --catalog=motorhead
./run.sh install
./run.sh --preset=hq
```

Both the original disc `SETUP.EXE` (`D:\mhead\Motor\disk1\SETUP.EXE`) and `mhp30.exe`'s inner `SETUP.EXE` are 16-bit NE Win16 InstallShield 5 stubs that fail under `winevdm.exe` on pure-WoW64 Wine 10. [game.sh](./game.sh) unpacks `data1.cab` natively via `unshield`, merges official `v3.0` (`Data/`, `DataNoDiamond/` Track 3 remaps, `Game_Misc/`) via `merge_tree_ci`, auto-detects OEM vs. Retail discs to install `a3.0`/`a3.1` or `p3.0`/`p3.1`, populates `HKLM\SOFTWARE\Digital Illusions\Motorhead`, and enables `DEFAULT_DDRAW="cnc-ddraw"` + `DEFAULT_GAMESCOPE="1024x768"`.

Additional launcher variants in [game.sh](./game.sh):
- `./run.sh --preset=hq --variant=800` — run inside an `800×600` Gamescope container
- `./run.sh --preset=voodoo1 --variant=640` — authentic `640×480` Voodoo1 SST-1 profile
- `./run.sh --variant=d3d` — native Direct3D 5 comparison baseline

### Manual Wine Prefix & Disc Setup

Keep **`Direct3D`** at Wine's default OpenGL renderer (**do not** set `renderer=no3d`/`gdi`, which crashes in the 8-bit DirectDraw menu under `wined3d`, and **do not** set `renderer=vulkan`, which rejects the `640×400×8` menu mode). Pairing with **`cnc-ddraw`** (`ddraw=n`) resolves Smacker intro flickering and DirectInput keyboard skip issues.

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix wineboot -u
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d win98 /f

# Retail / p3.1 motor.exe checks D:\movies\movies.pak;
# OEM / a3.1 motor.exe checks D:\mhead\movies\movies.pak.
ln -sfn /path/to/cd /path/to/prefix/dosdevices/d:
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Wine\Drives' /v 'd:' /t REG_SZ /d cdrom /f
```

Add a `.windows-label` file containing **`Motorhead`** inside the linked `D:` disc directory when using directory-based mounts.

### `Game/MotorHead.CFG` Key Visual Settings

```text
Renderer        voodoo
ScreenDimension 1024 768
DetailMode      Max
LensFlares      On
Halos           On
Shadow          On
SkidMarks       On
ZRead           On
SkyImage        On
CarShading      Reflection
```

> Match the virtual desktop or Gamescope size (`DEFAULT_GAMESCOPE="1024x768"` or `800x600`, or `explorer /desktop=MH,1024x768` / `800x600`) to `ScreenDimension W H`. Launching bare Wine on headless X11 leaves the game window sized at its `640×400` 2D menu geometry and clips the lower portion of the 3D racing viewport.

### Option A: Best Visuals — `1024×768` / `800×600` with `4× MSAA` (`glide-ng.hq.ini`) *(Recommended)*

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  wine explorer /desktop=MH,1024x768 motor.exe
```

On CPU-only Vulkan hosts (`llvmpipe`), add `LP_NUM_THREADS=4` to conserve 32-bit Wine virtual address space.

### Option B: Native Vulkan `1×` (`glide-ng.ini`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  wine explorer /desktop=MH,800x600 motor.exe
```

### Option C: OpenGL 3.3 Core (WGL)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" GLIDE_NG_BACKEND=opengl_es \
  wine explorer /desktop=MH,800x600 motor.exe
```

### Option D: CPU Software Rasterizer (`glide-ng.software.ini` — `2×2 SSAA`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" GLIDE_NG_BACKEND=software GLIDE_NG_SW_AA=ssaa \
  wine explorer /desktop=MH,640x480 motor.exe
```

---

## Visual Progression Gallery

All captures below are from *Motorhead* **`p3.1`** (`RedRock` track, `DetailMode Max`, `ZRead On`, `LensFlares On`, `Halos On`) inside Wine32:

| | |
| :---: | :---: |
| ![Main Tachometer Menu](./screenshots/01_main_menu.webp)<br>**1. Main Menu (`640×400×8` inside `640×480` Desktop)**<br>The `p3.1` radial tachometer dial rotates counter-clockwise/clockwise with **`Left`** / **`Right`**. Requires Wine's default `gl` DirectDraw path or `cnc-ddraw`. | ![Native CPU Software Baseline](./screenshots/02_software_cliff_baseline.webp)<br>**2. Native CPU Software (`Renderer cliff` · `640×480`)**<br>Unfiltered point-sampled road textures show visible staircase striping and rough polygon edges across `Resonic` and trackside walls. |
| ![Direct3D 5 HAL Baseline](./screenshots/03_d3d_baseline.webp)<br>**3. Direct3D 5 HAL Baseline (`Renderer display` · `640×480`)**<br>WineD3D Direct3D 5 camera pan showing smooth lighting, floodlight glare, and translucent hexagonal bokeh flares. | ![Glide 2.x Vulkan 800x600 HQ](./screenshots/04_glide_vk_800x600_hq.webp)<br>**4. Glide 2.x — Vulkan `4× MSAA` (`800×600`, `glide-ng.hq.ini`)**<br>Crisp native **`800×600`** Voodoo2 race grid with bilinear road reflection, glowing brake/taillight halos, booming **OLYMPUS** bridge flare, overhead lamp bloom, and hexagonal bokeh stack. |
| ![Glide 2.x Bumper View 800x600](./screenshots/05_glide_vk_bumper_800x600.webp)<br>**5. Glide 2.x — Bumper Cam (`F1` · `800×600` Vulkan `4× MSAA`)**<br>Race start **`GO!`** inside-car perspective highlighting translucent opponent nameplate overlays, starting-line horizon glare, and vertical lens-flare stack. | ![Glide 2.x Vulkan 1x 640x480](./screenshots/08_glide_vk_640x480.webp)<br>**6. Glide 2.x — Vulkan `1×` (`640×480`, `glide-ng.ini`)**<br>Unfiltered `1×` Voodoo2 parity matching the `800×600` HQ chase camera and full red brake-light halos. |
| ![Glide 2.x OpenGL WGL 640x480](./screenshots/06_glide_gl_640x480.webp)<br>**7. Glide 2.x — OpenGL 3.3 Core (WGL, `640×480`)**<br>Identical lamp blooms, taillight glows, metallic chassis shading, and hexagonal flare occlusion via desktop OpenGL 3.3 Core. | ![Glide 2.x Software SSAA 640x480](./screenshots/07_glide_sw_ssaa_640x480.webp)<br>**8. Glide 2.x — CPU Software AVX2 (`2×2 SSAA`, `640×480`)**<br>Zero-GPU rasterizer parity showing every glowing taillight halo, floodlight bloom, and vertical lens-flare ring. |

---

## Visual Quality & Performance Tuning

* **`1024×768` & `800×600` Voodoo2 resolution + `4× MSAA`:** With `card_model = Voodoo2` (`16 MB` FBI RAM), *Motorhead* exposes `512×384`, `640×400`, `640×480`, `800×600`, and **`1024×768`**. Because the **Options → Screen** row shows only three resolutions at once, highlight **`Screen size`** and press **`Right`** past `640×480` to select `800×600` or `1024×768`. Both run cleanly with **`msaa = 4`** (`glide-ng.hq.ini`) and zero polygon seam artifacts or sprite glitches.
* **Measured Vulkan `1024×768` `4× MSAA` telemetry (`a3.1`):** Across `7,877` uncapped frames (`40.95 s`, `0` warnings/errors on an integrated AMD Radeon 610M RADV GPU), *Motorhead* sustains **`201 FPS` median (`191–250 FPS`, `p50 = 4.96 ms`, `p95 = 5.83 ms`, `p99 = 6.51 ms`)**. Frame time is primarily game-CPU-bound (`3.13 ms` app CPU vs. `1.44 ms` wrapper CPU + `0.35 ms` present); inside the wrapper, the main cost is `0.68 ms/f` (`0.60 ms` GPU sync) for the per-frame `1,536 KB` 16-bit depth-buffer LFB occlusion readback (`1.0R/f`) plus ~80 draw/flush calls (`0` runtime PSO rebuilds after startup). No engine FPS cap is enforced when VSync is off.
* **Depth-buffer occlusion (`ZRead On`):** Leave **`ZRead On`**, **`LensFlares On`**, and **`Halos On`** in `Game/MotorHead.CFG` (or select **`Custom`** after choosing **`Max`** detail, which defaults `ZRead Off` on some fresh configs) so *Motorhead* hides opponent taillight glows and sun flares when occluded by cars, walls, and tunnels. Setting `ZRead Off` removes the per-frame `1,536 KB` LFB readback at the cost of flares shining through solid geometry.
* **Color depth:** Select a **24-bit** desktop display when launching under X11/Xvfb (`16-bit` X visuals fail `wined3d` GL menu blits).

---

## Quirks, Known Issues & Controls

### Installation & Engine Notes
* **Win16 InstallShield 5 stubs on pure-WoW64 Wine 10:** Both `SETUP.EXE` on the disc and `SETUP.EXE` inside `mhp30.exe` are 16-bit NE executables that fail under `winevdm.exe`. Extract their `data1.cab` archives natively with `unshield` and merge directories case-insensitively (`merge_tree_ci` in [game.sh](./game.sh)).
* **Smacker intro flicker & unresponsive `Esc` without `cnc-ddraw`:** The Smacker player (`SMACKW32.DLL`) switches DirectDraw to `640×480×16`, renders frames via `GetDC()`/`SmackBufferBlit()`/`ReleaseDC()`, and polls DirectInput (`DIK_ESCAPE` / `DIK_RETURN`) without reacquiring on `DIERR_NOTACQUIRED`. Under Wine's builtin `wined3d` OpenGL DirectDraw inside Gamescope, intro movies flicker and fail to register `Esc`. Enabling **`cnc-ddraw`** (`DEFAULT_DDRAW="cnc-ddraw"`) stops the flicker and restores clean `Esc`/`Enter` movie skipping and exit.
* **Initial keyboard controls under Wine:** On a first install, `Game/Keyboard.clo` ships key names that can map steering/throttle to `XF86*` codes or fall back to mouse steering under Wine DirectInput. Open **Options → Controls** once to rebind **Accelerate**, **Brake**, **Turn Left**, and **Turn Right** (saved cleanly into `Game/Keyboard.clo`).
* **Initial SFX volume:** A freshly generated `Game/MotorHead.CFG` may initialize `SFXVolume 0.00`; raise SFX volume in Audio options if engine/collision sound effects are silent.
* **DirectDraw menu exit / resolution:** Match Gamescope (`DEFAULT_GAMESCOPE`) or `explorer /desktop` dimensions to **`ScreenDimension W H`** in `Game/MotorHead.CFG` so the transition from the `640×400` 2D menu into the `640×480`, `800×600`, or `1024×768` Glide framebuffer never clips the lower HUD or minimap.
* **OEM vs. Retail disc paths:** OEM bundle discs (`a2.2` / `a3.0` / `a3.1`) look for `D:\mhead\movies\movies.pak`, whereas Retail discs (`p3.0` / `p3.1`) expect `D:\movies\movies.pak`. Match the executable variant to the disc layout (or link `dosdevices/d:` to the subfolder containing `Movies/` when using an OEM disc with Retail `p3.1` without CD audio).

### Useful Controls

| Action | Key |
| :--- | :--- |
| **Skip Intro Movies / Pause / Race Menu** | `Esc` *(also `Enter` during intro)* |
| **Rotate Menu Tachometer Dial** | `Left` / `Right` |
| **Confirm Menu Selection** | `Enter` |
| **Accelerate / Brake & Reverse** | Rebind in **Options → Controls** *(default `Up` / `Down`)* |
| **Steer Left / Right** | Rebind in **Options → Controls** *(default `Left` / `Right`)* |
| **1st-Person Bumper / In-Car View** | `F1` |
| **3rd-Person Chase / Out-of-Car View** | `F2` |
| **External Camera View** | `F3` |
| **Cycle Players** | `F4` |
| **Toggle Rear-View Mirror** | `F5` |
| **Look Back (Rear View)** | `Q` |
| **Toggle HUD Info** | `Tab` |
| **Shift Up / Down (Manual)** | `A` / `Z` |
| **Handbrake** | `Shift` |
| **Horn** | `Space` |
| **Screenshot** | `F12` |
