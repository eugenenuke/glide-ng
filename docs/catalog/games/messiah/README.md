# Messiah (2000 — Win32 3dfx Glide 3.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2000 *(v1.2 patch: 2000)* |
| **Platform(s)** | `Win32 / Wine (glide3x.dll)` |
| **Glide API & Version** | **Glide 3.x (`glide3x.dll`, Voodoo5 `3.10` `PIXEXT` / Voodoo3 `3.10` / Voodoo2 `3.03`)** |
| **Glide Resolution(s)** | `640×480` · `800×600` · `1024×768` · `1280×1024` · `1600×1200` via `OPTIONS → VIDEO SETTINGS` (`MessiahGlide3x.exe`) |
| **Frame Pacing** | Uncapped (`max_fps = 60` optional) |
| **Recommended Card Profile** | `Voodoo5` (`3.10`, native **`PIXEXT` 4× FSAA** via `grSstWinOpenExt`) · `Voodoo3` (`3.10`) · `Voodoo2` (`3.03`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`1×`, Voodoo2) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (**Voodoo5 `PIXEXT` `4×` AA** + Linear, recommended) · [`glide-ng.voodoo3.ini`](./glide-ng.voodoo3.ini) (Voodoo3 `3.10`) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software `2×2 SSAA`) |
| **Helper File(s)** | [`game.sh`](./game.sh) (`glide-wine` declarative launcher) · [`patches/mci-resume-fix.json`](./patches/mci-resume-fix.json) (Audio CD unpause fix for Wine `mcicda.dll`) |
| **Status** | Verified |

---

## Overview

Shiny Entertainment's cyberpunk action-adventure *Messiah* ships two dedicated Windows executables built on a real-time adaptive tessellation engine (**RT-LOD**): **`MessiahGlide3x.exe` (3dfx Glide 3.x)** and **`MessiahD3D.exe` (Direct3D 7 HAL)**. The **v1.2** executable is also a rare commercial showcase for 3dfx **VSA-100 (`Voodoo5`)** extensions: when **`PIXEXT`** and **`TEXFMT`** are reported in `GR_EXTENSION`, **`MessiahGlide3x.exe`** resolves **`grSstWinOpenExt`** and **`grTBufferWriteMaskExt`** automatically and opens its context with **`GR_PIXFMT_AA_4_ARGB_8888` (`0x000b`)** (32-bit 4× FSAA / T-Buffer).

Under **`glide-ng`**, **`MessiahGlide3x.exe`** runs reliably across **Vulkan** (`Voodoo2`, `Voodoo3`, and **`Voodoo5` `4×` FSAA**), **OpenGL 3.3 Core (WGL)**, and **CPU Software AVX2 (`2×2 SSAA`)**, matching **`MessiahD3D.exe`** (Direct3D 7 HAL) across additive flame bursts, laser gates, floating sparks, dark cyberpunk shadows, dynamic per-frame gamma table fades, and smooth tessellated character models while adding crisp hardware anti-aliasing.

---

## Editions, Patches & Executables

| Binary / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`MessiahGlide3x.exe`** (`v1.2`) | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Probes `PIXEXT` + `TEXFMT`. On **`Voodoo5` (`3.10`)**, auto-opens **`grSstWinOpenExt(..., GR_PIXFMT_AA_4_ARGB_8888)`** (`4×` FSAA) and lists `VOODOO5` in `OPTIONS → VIDEO SETTINGS`. On **`Voodoo2` / `Voodoo3`**, uses standard `grSstWinOpen`. |
| **`MessiahD3D.exe`** (`v1.2`) | Direct3D 7 HAL | No *(Comparison baseline)* | Works on WineD3D's default `gl` renderer for direct visual parity comparison against `MessiahGlide3x.exe`. |

> **Command-line switches (`README.txt` §11.0):** `-i` skips startup logo movies (`Interplay.MVE`, `Slogo.mve`, `ttslogo.mve`), `-s` disables sound, `-o` disables fog, `-v` disables mip-mapping, and `+!` enables the official Win2K menu-transition workaround (`Messiah 3DFX (SafeMode).bat`).

---

## Setup & Launch

### Quick Start (`glide-wine`, Linux)

```bash
glide-wine init --game-dir=/path/to/messiah --catalog=messiah
cd /path/to/messiah
./run.sh install   # mounts Data CD1 (mess1.cue), runs SETUP.EXE, disables EREG2000 popup
./run.sh patch     # applies v1.2 patch + messiah/mci-resume-fix Audio CD resume patch
./run.sh --preset=hq --variant=1280
```

Available `--variant=` presets: `640`, `800` (default), `1024`, `1280`, `1600`, and `d3d` (`MessiahD3D.exe`). Match `--variant=` to the resolution selected in `OPTIONS → VIDEO SETTINGS`.

### Manual Wine Prefix & Disc Setup

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix wineboot -u
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d win98 /f

ln -sfn /path/to/cd1 /path/to/prefix/dosdevices/d:
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Wine\Drives' /v 'd:' /t REG_SZ /d cdrom /f
```

Add a `.windows-label` file containing **`MESSIAH`** inside `cd1/`.

> **Audio CD2 prompt:** On launch, if CD2 (audio disc) is not mounted, click **OK** (or press **`Enter`** / **`Space`**) on *"Please insert Messiah CD2 and wait for the drive light to turn off."* to enter the main menu immediately.

### Option A: Best Visuals — Voodoo5 `PIXEXT` `4×` AA (`glide-ng.hq.ini`) *(Recommended)*

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide3x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  wine explorer /desktop=MS,640x480 MessiahGlide3x.exe -i
```

Match the `/desktop=MS,WxH` resolution to the mode configured inside **`OPTIONS → VIDEO SETTINGS`** (e.g. **`640x480`** default, or **`800x600`**). On CPU-only Vulkan hosts (`llvmpipe`), pass `LP_NUM_THREADS=4`.

### Option B: Voodoo2 Vulkan `1×` (`glide-ng.ini`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide3x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  wine explorer /desktop=MS,640x480 MessiahGlide3x.exe -i
```

### Option C: Voodoo3 Vulkan `1×` (`glide-ng.voodoo3.ini`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide3x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.voodoo3.ini \
  wine explorer /desktop=MS,640x480 MessiahGlide3x.exe -i
```

### Option D: OpenGL 3.3 Core (WGL)

Thanks to `win32_overlay = true` (default) and `win32_restore_display_mode = true` (enabled in all *Messiah* presets), **OpenGL 3.3 Core (WGL)** works cleanly across `Mmac3.dll` DirectDraw video transitions without Wine `renderer=no3d` registry overrides:

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide3x=n" GLIDE_NG_BACKEND=opengl_es \
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  wine explorer /desktop=MS,1280x1024 MessiahGlide3x.exe -i
```

### Option E: CPU Software Rasterizer (`glide-ng.software.ini` — `2×2 SSAA`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide3x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.software.ini \
  wine explorer /desktop=MS,640x480 MessiahGlide3x.exe -i
```

---

## Visual Progression Gallery

All captures below are from *Messiah* **`v1.2`** (`640×480`) opening sector inside Wine32 (`MessiahGlide3x.exe` vs. `MessiahD3D.exe`):

| | |
| :---: | :---: |
| ![Main Menu](./screenshots/01_main_menu.webp)<br>**1. Main Menu (`Voodoo5` `4×` AA · `640×480`)**<br>Rotating silver wireframe badge and translucent glowing blue text highlights. | ![Video Settings Dialog (Voodoo5)](./screenshots/02_video_settings_voodoo5.webp)<br>**2. `VIDEO SETTINGS` (`VOODOO5` Detected)**<br>Reports `DRIVER: 3DFX INTERACTIVE`, `DEVICE: VOODOO5`, gamma calibration ramp, and native `FULL SCENE ANTI-ALIASING` toggle. |
| ![Direct3D 7 HAL Baseline](./screenshots/03_d3d_baseline.webp)<br>**3. Direct3D 7 HAL Baseline (`MessiahD3D.exe`)**<br>WineD3D Direct3D 7 reference of the burning-barrel alley firefight and red laser door `02`. | ![Glide 3.x Voodoo2 Vulkan 1x](./screenshots/04_glide_vk_voodoo2.webp)<br>**4. Glide 3.x — Vulkan `1×` (`Voodoo2 3.03`)**<br>Clean parity with the D3D7 baseline across dynamic glow sparks, laser barrier, shadows, and hexagonal floor panels. |
| ![Glide 3.x Voodoo5 PIXEXT 4x](./screenshots/05_glide_vk_voodoo5.webp)<br>**5. Glide 3.x — Vulkan `Voodoo5` `PIXEXT` `4×` AA (`glide-ng.hq.ini`)**<br>Opened via **`grSstWinOpenExt(..., GR_PIXFMT_AA_4_ARGB_8888)`**; smooth curved worker armor, glowing golden overhead halo, and crisp steel ribbing. | ![Glide 3.x Voodoo3 Close-Up](./screenshots/06_glide_vk_voodoo3.webp)<br>**6. Glide 3.x — Vulkan `Voodoo3` (`3.10`) Close-Up**<br>Real-time RT-LOD Light Cop mesh silhouetted against additive barrel flames and neon gate lighting. |
| ![Glide 3.x OpenGL WGL](./screenshots/07_glide_gl.webp)<br>**7. Glide 3.x — OpenGL 3.3 Core (WGL)**<br>Hardware OpenGL 3.3 Core parity across `grSstWinClose` / FMV transition / reopen (`win32_overlay = true`). | ![Glide 3.x Software SSAA](./screenshots/08_glide_sw_ssaa.webp)<br>**8. Glide 3.x — CPU Software AVX2 (`2×2 SSAA`)**<br>Zero-GPU rasterizer matching Direct3D 7's exact camera angle, burning flames, ceiling spark cluster, and smooth diagonal edges. |

---

## Visual Quality & Performance Tuning

* **`Voodoo5` `PIXEXT` `4×` FSAA:** Choosing **`glide-ng.hq.ini`** reports a `32 MB` / TMU **`Voodoo5`** profile (`PIXEXT` + `TEXFMT`), letting `MessiahGlide3x.exe` invoke **`grSstWinOpenExt`** directly for 4× anti-aliasing without losing specular highlights or additive sparks.
* **Color precision & gamma:** *Messiah* updates a 256-entry hardware **`grLoadGammaTable`** LUT smoothly across screen fades; keep `gamma` unset (`1.0` default) and adjust brightness via **`OPTIONS → VIDEO SETTINGS → GAMMA CORRECTION`**.
* **Character detail & mip-mapping:** In `OPTIONS → VIDEO SETTINGS`, you can raise **`CHARACTER TEXTURE RESOLUTION (AGP)`**, **`RESOLUTION`**, and enable **`MIP MAPPING`** / **`POLYGON STRIPS`** on fast hardware Vulkan GPUs.

---

## Quirks, Known Issues & Controls

### Installation & Engine Notes
* **DirectDraw FMV stuck `640×480` mode (`Mmac3.dll`):** When playing `.mve` cutscenes or the menu Intro, `Mmac3.dll` calls `IDirectDraw::SetDisplayMode(640, 480, 16)` and exits with `SetCooperativeLevel(DDSCL_NORMAL)` without calling `RestoreDisplayMode()`. All *Messiah* presets enable **`[display] win32_restore_display_mode = true`**, which automatically restores the native/Gamescope desktop mode on the next `grSstWinOpen()` so higher gameplay resolutions (`800×600`–`1600×1200`) stay razor-sharp.
* **Music soundtrack (`CD2`) & unpause fix (`messiah/mci-resume-fix`):** Background music tracks live as pure Redbook CD-Audio on disc 2 (`mess2.cue`, 33 tracks, mounted raw via CDEmu in `game.sh`). On Wine `mcicda.dll`, unpausing (`Esc → RESUME`) triggers `FAILURE TO READ FROM AUDIO CD!!!` because `MessiahGlide3x.exe` v1.2 passes `MCI_NOTIFY | MCI_TO` (`0x09`) without `MCI_FROM` even though `dwFrom` is already populated; applying [`patches/mci-resume-fix.json`](./patches/mci-resume-fix.json) (`./run.sh patch`) fixes resume cleanly (`0x1e5a: 09 -> 0d`). Without CD2 mounted, dismissing the startup prompt plays all sound effects and voiceovers normally.
* **Interplay registration popup:** `game.sh`'s `post_install` / `post_patch` hooks rename `EREG2000/Reg32.exe` to `Reg32.exe.disabled` so the registration dialog does not appear on launch.
* **Relative mouse/touchpad look in Gamescope:** Pass `--force-grab-cursor` to `gamescope` (pre-configured in [`game.sh`](./game.sh)) so pointer motion does not spin unilaterally on touchpads or Wayland compositors.
* **Corrupted config / controls reset:** All key bindings and video settings are saved in **`Messiah.cfg`**. Delete `Messiah.cfg` in the game folder to restore factory defaults.

### Useful Controls

| Action | Key |
| :--- | :--- |
| **Move Forward / Backward / Turn** | `Up` / `Down` / `Left` / `Right` |
| **Strafe Left / Right** | `Z` / `X` |
| **Jump / Flap Wings** | `Ctrl` |
| **Action / Possess** | `Enter` |
| **Primary Weapon / Shoot** | `Space` / `Mouse 1` |
| **Secondary Weapon / Grenade** | `C` |
| **Depossess Character** | `Backspace` |
| **Crouch / Crawl** | `D` |
| **Walk Toggle** | `Shift` |
| **Freelook** | `A` / `Mouse 2` |
| **Mission Objectives** | `F5` |
| **Skip Cutscene / Pause Menu** | `Esc` |
