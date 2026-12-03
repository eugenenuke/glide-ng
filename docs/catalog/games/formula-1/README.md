# Formula 1 (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x (`glide2x.dll`, Voodoo2 `2.56` / Voodoo1 `2.48`)** |
| **Glide Resolution(s)** | Fixed `640×480` only |
| **Frame Pacing** | Uncapped (`max_fps = 60` recommended) |
| **Recommended Card Profile** | `Voodoo2` (`2.56`, default) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`1×`, Vulkan) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (Voodoo1 SST-1) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) (`glide-wine` Launcher) |
| **Status** | Verified |

---

## Overview

*Formula 1* (Bizarre Creations / Psygnosis, 1997 PC port of the classic 1996 PlayStation championship racer) brings the full **1995 FIA Formula One World Championship** — all 17 circuits, 26 cars, dual game modes (*Arcade* and *Grand Prix*), and Murray Walker / Jonathan Palmer commentary — with dedicated **3dfx Glide 2.x (`f1win.exe`)**, **Rendition Vérité (`f1red.exe`)**, and **Microsoft Direct3D (`f1d3d.exe`)** executables bundled straight out of the Wise CD installer.

Through `glide-ng`, **`f1win.exe`** turns flat nearest-neighbor Direct3D polygons into crisp **bilinear-filtered asphalt, pitwall banners, catch-fencing, Benetton / Williams / Ferrari car liveries, smooth blue painted skyboxes, distance atmospheric table fog, and translucent red starting-light halos**, while keeping sharp animated frontend menus and real-time in-game HUD overlays (`BEST TIME`, `LAP TIME`, tachometer, position counter).

---

## Editions, Patches & Executables

| Binary | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`f1win.exe`** *(retail `714,240 B` / Cyrix patch `714,752 B`)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Native **`640×480`** 3dfx executable installed when checking **`3Dfx Voodoo Chipset`** during `SETUP.EXE`. Uses `ARGB_1555` (`format=11`) textures, bilinear filtering, table fog, alpha-blended lenses/flares, and authentic `s12.4` fixed-point window vertices. |
| **`f1d3d.exe`** *(`804,352 B`)* | Direct3D (DirectX 3) | No *(Comparison baseline)* | Bundled Direct3D executable; under software/RGB emulation renders nearest-neighbor blocky texels, banded flat skies, missing skybox clouds, and solid un-blended banners. |
| **`f1red.exe`** *(`727,552 B`)* | Rendition Vérité (`verite.dll`) | No | Proprietary Speedy3D/RRedline build for Rendition hardware. |

> **Official Cyrix / 3dfx Patch (`Formula1_Cyrix_3dfx.EXE`):** Extracts updated June 1997 **`F1win.exe`** (`714,752 B`) and **`F1d3d.exe`** (`804,352 B`). It is a standard ZIP self-extracting archive unpackable natively with `7z`, and both retail and patched `f1win.exe` builds work cleanly with `glide-ng`.

---

## Setup & Launch

Run the disc's Wise installer (**`D:\SETUP.EXE`**) inside a 32-bit multilib Wine prefix — or unpack **`SETUP.EXE`** (`81 MB`, 16-bit Wise installer that crashes `winevdm.exe` on pure-WoW64 Wine builds) natively via `scripts/dos_diag.py disc extract` + `tools/glide-dosbox/lib/extract_wise.py` — to populate the required **`Frontend/`**, **`ingame/`** (including all 17 track folders and **`lang.txt`** set to `ENG\r\n`), **`extra/`**, and **`hiscore/`** subdirectories. Do **not** extract flat without subdirectories, because `f1win.exe` reads data from those exact relative folders. Copy `win32/glide2x.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the installation folder next to `f1win.exe`, replacing any bundled 1997 `glide2x.dll`.

### Automated Setup (`glide-wine`)

Run `glide-wine init --catalog=formula-1` inside your prefix directory to copy [`game.sh`](./game.sh) and all `glide-ng*.ini` presets (or copy [`game.sh`](./game.sh) manually). [`game.sh`](./game.sh) automates native `SETUP.EXE` Wise extraction, setting `ingame/lang.txt` to `ENG`, overlaying `Formula1_Cyrix_3dfx.EXE`, mounting the `.cue`/`.bin` image via CDEmu for mixed-mode CD audio, setting `quartz=d` and `GLIDE_NG_WIN32_OVERLAY=0`, and exposing `--variant=d3d` for comparing `f1d3d.exe`.

### One-Time Wine Prefix & CD Setup

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix wineboot -u
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d win98 /f

ln -sfn /path/to/cd_drive /path/to/prefix/dosdevices/d:
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Wine\Drives' /v 'd:' /t REG_SZ /d cdrom /f
```

Create `.windows-label` containing **`F13DFX`** inside `cd_drive/`.

> **DirectShow MPEG-1 Intro Bypass (`quartz=d`):** On systems lacking a 32-bit `quartz.dll` MPEG-1 video decoder, *Formula 1*'s startup `PlayMovie("D:\\movies\\intro.mpg")` call reports **`FATAL ERROR: Formula 1 CD NOT Found`**. Setting `WINEDLLOVERRIDES="glide2x=n;quartz=d"` cleanly skips the opening MPEG movie and launches straight into the 3dfx title screen.

### Option A: Standard Glide 2.x (`glide-ng.ini` — Vulkan `1×`)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n;quartz=d" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  wine explorer /desktop=Formula1,640x480 ./f1win.exe
```

Add `GLIDE_NG_BACKEND=opengl_es` to use the Win32 WGL OpenGL 3.3 Core backend without editing the preset. Pass [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) for a period-accurate single-TMU Voodoo Graphics (`2.48`) profile.

### Option B: Best Visuals (`glide-ng.hq.ini` — Vulkan `4× MSAA` + Linear) *(Recommended)*

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n;quartz=d" \
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  wine explorer /desktop=Formula1,640x480 ./f1win.exe
```

### Option C: CPU Software Rasterizer (`glide-ng.software.ini` — AVX2 / AVX-512)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n;quartz=d" \
GLIDE_NG_CONFIG=/path/to/glide-ng.software.ini \
  wine explorer /desktop=Formula1,640x480 ./f1win.exe
```

---

## Visual Progression Gallery

All in-game frames captured at native **`640×480`**:

| | |
| :---: | :---: |
| ![Title Screen](./screenshots/01_title.webp)<br>**1. Title Splash (`640×480`, `f1win.exe`)**<br>Opening 16-bit LFB splash artwork with gold Formula 1 car, Dolby Surround, Bizarre Creations, and Psygnosis emblems. | ![Main Menu](./screenshots/02_menu_gameselect.webp)<br>**2. Game Select Frontend (`640×480`, Vulkan `4× MSAA`)**<br>Spinning 3D F1 car box, animated checkered background grid, clean button glyphs (`NEW GAME`, `QUICK RACE`, `RESUME`, `OPTIONS`, `QUIT`), and status bar. |
| ![Direct3D Comparison](./screenshots/03_race_d3d.webp)<br>**3. Native Direct3D Baseline (`f1d3d.exe`, Silverstone Demo)**<br>Blocky nearest-neighbor barriers and track surfaces, banded grey gradient sky without clouds, jagged edge stair-stepping, and hard cutout transparency. | ![Glide Vulkan HQ Race](./screenshots/04_race_glide_vk_hq.webp)<br>**4. 3dfx Glide 2.x — Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Best overall visuals: Interlagos (Brazil) starting grid with smooth bilinear asphalt, crisp yellow-grey rumble strips, `4× MSAA` suspension wishbones, painted blue clouds, and razor-sharp HUD typography. |
| ![Glide OpenGL ES Race](./screenshots/05_race_glide_gl.webp)<br>**5. 3dfx Glide 2.x — OpenGL 3.3 Core / WGL `1×`**<br>Identical bilinear textures, cloud skybox, table-fog horizon, packed grandstand mesh fencing, Benetton livery, and full HUD overlay matching Vulkan. | ![Glide Software AVX2 Race](./screenshots/06_race_glide_sw.webp)<br>**6. 3dfx Glide 2.x — CPU Software AVX2 `1×` ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Full visual parity on Interlagos (Quick Race pitwall view with glowing red translucent starting-light halo flare, atmospheric skyline fog, and glossy *EDS* barrier). |

---

## Visual Quality & Performance Tuning

### Flavour Comparison: 3dfx Glide (`f1win.exe`) vs. Direct3D (`f1d3d.exe`)
* **3dfx Glide (`f1win.exe`) clearly outperforms `f1d3d.exe`.** Direct3D shows coarse nearest-neighbor road/barrier texels, stark horizontal sky banding, missing skybox clouds, and harsh black backgrounds across frontend menus (`GAME SELECT` renders with the subtle tinted checkered grid in `f1win.exe`). Glide delivers smooth bilinear texture filtering, table-fog horizon fading, additive red starting-light halos, and delicate alpha-tested wire catch-fencing.
* **Performance & pacing (`~165 FPS` uncapped HQ / `60 FPS` recommended):** Uncapped Vulkan (`4× MSAA`, [`glide-ng.hq.ini`](./glide-ng.hq.ini)) averages **`~165 FPS`** (`~173 FPS` median, `~101 FPS` 1% low) across active 3D racing (`~975` state-flushed draw calls and `~6,724` triangles per frame, while frontend menus pace around `30 FPS`). Keep `vsync = true` or `max_fps = 60` for steady race pacing.
* **Use [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + linear filtering)** for the cleanest track kerbs, suspension wishbones, overhead timing gantry, and grandstand fence wires.
* **Optional menu brightness (`gamma = 1.7`):** `f1win.exe` draws its animated frontend cards with translucent `50%` vertex alpha (`128.0f`), producing a moody dark aesthetic under linear `gamma = 1.0`. Setting `gamma = 1.7` inside `[glide]` (or passing `SST_GAMMA=1.7` / `SSTV2_GAMMA=1.7` in the environment) matches a classic 1997 Voodoo Graphics (`SST-1`) DAC ramp for brighter menus without blowing out daytime circuits.

---

## Quirks, Known Issues & Controls

### Installation & Compatibility Notes
* **`win32_overlay = false` (`GLIDE_NG_WIN32_OVERLAY=0`) & avoid `gamescope`:** `f1win.exe` closes and reopens `grSstWinOpen()` immediately after the startup splash; under GNOME Mutter / XWayland or `gamescope`, recreating the transient `GlideNGPresentOverlay` window can leave audio playing with no visible window. Setting `win32_overlay = false` (enabled in the GPU presets and via `GLIDE_NG_WIN32_OVERLAY=0` in [`game.sh`](./game.sh)) binds Vulkan and WGL directly onto `f1win.exe`'s own host `HWND` so the post-splash reopen stays visible and focused.
* **16-bit Wise installer on pure-WoW64 Wine (`SETUP.EXE` + `ingame/lang.txt`):** `D:\SETUP.EXE` is a 16-bit Wise installer that crashes `winevdm.exe` on pure-WoW64 Wine builds. Unpack it natively with `scripts/dos_diag.py disc extract` + `tools/glide-dosbox/lib/extract_wise.py` and write `ENG\r\n` to `ingame/lang.txt`, because the European multi-language Wise archive ships `En`/`Fr`/`De`/`Es`/`It` copies of `lang.txt` (automated in [`game.sh`](./game.sh)).
* **Subdirectory tree required:** Always preserve `Frontend/`, `ingame/` (including `lang.txt` and all 17 track folders), `extra/`, and `hiscore/` when staging `f1win.exe`. When installing manually with `D:\SETUP.EXE`, check `3Dfx Voodoo Chipset` (and optionally `Microsoft Direct 3D` for `f1d3d.exe`).
* **PlayStation painter's-order occlusion (cars visible through barriers):** *Formula 1* renders in PlayStation-style back-to-front painter's order with depth testing disabled (`DepthMask=0`, `GR_CMP_ALWAYS`, no hardware Z-buffer occlusion), so distant cars in adjacent track buckets can occasionally draw over closer barriers — authentic original `f1win.exe` behavior.
* **Intro MPEG playback:** Setting `WINEDLLOVERRIDES="glide2x=n;quartz=d"` bypasses `intro.mpg` cleanly on Wine installations lacking a 32-bit GStreamer MPEG-1 plugin (preventing the spurious *"Formula 1 CD NOT Found"* error box).
* **Mixed-mode CD audio:** The retail disc stores music tracks alongside Track 1 (`MODE2/2352`). Leaving the full `.cue`/`.bin` mounted enables soundtrack playback inside menus.
* **Frontend attract demo:** Staying idle on `GAME SELECT` for ~15 seconds launches an automatic rotating AI race demo (*Silverstone*, etc.).

### Useful Controls

| Key / Input | Action |
| :--- | :--- |
| **`Return`** | Advance splash / select menu item / skip waving checkered-flag preview |
| **`Up` / `Down` Arrows** | Navigate menus |
| **`A` / `Z`** *(or `Up`/`Down` configurable)* | Accelerate / Brake |
| **`Left` / `Right` Arrows** *(or `,`/`.`)* | Steer left / right |
| **`Space` / `C`** | Cycle camera angle *(cockpit, nosecone, chase, TV)* |
| **`Esc`** | Pause / open in-race options menu (`Screen`, `Display`, `Sound`, `Control`, `Abandon Race`) |
