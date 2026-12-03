# MechWarrior 2: 31st Century Combat — Titanium Edition (1998 — Win32 3dfx)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (plugin/zglide.dll → glide2x.dll)` |
| **Glide API & Version** | Glide 2.x (`2.56` on Voodoo2 / `2.48` on Voodoo Graphics) |
| **Glide Resolution(s)** | Fixed `640×480` (`plugin/zglide.dll`) |
| **Frame Pacing** | Uncapped (`max_fps = 60` recommended) |
| **Recommended Card Profile** | `Voodoo2` (default / `4× MSAA` HQ) · `VoodooGraphics` (optional) |
| **Verified Backends** | Vulkan · OpenGL ES / WGL · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (Voodoo2) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (Voodoo2 + 4× MSAA + Linear) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (Voodoo1 SST-1) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) (`glide-wine` Launcher) · [`patches/mw2shell-bitblt-fix.json`](./patches/mw2shell-bitblt-fix.json) · [`patches/wail32-wine-timer-fix.json`](./patches/wail32-wine-timer-fix.json) |
| **Status** | Verified |

---

## Overview

Activision's **1998 Titanium Edition** remastered the 1995 Battletech simulation *MechWarrior 2: 31st Century Combat* with a 16-bit Win32 hardware-accelerated combat engine (`mercsw.dll`) built around pluggable rasterizer DLLs inside the `plugin/` directory (`zglide.dll` for 3dfx Glide 2.x, `dx5draw.dll` for Direct3D 5, and `zredline.dll` for Rendition Verite).

When paired with `glide-ng`'s `glide2x.dll`, the `zglide.dll` driver renders full `640×480×16` bilinear terrain, smooth sky-dome clouds, atmospheric distance fog, dynamic weapon ground-lighting flashes (`erMLAS`), ground-projected BattleMech drop shadows, clipped 3D target silhouette MFDs (`F4`), and live **picture-in-picture secondary 3D views** such as the **`REAR` camera mirror (`F7`)**. By contrast, Wine 10's Direct3D 5 emulation (`dx5draw.dll`) clips out a vertical strip along the left edge of the viewport behind the target MFD and exhibits jagged horizon seams.

---

## Editions, Patches & Executables

Only the **16-bit Titanium Edition (`Install/16bit`)** contains the **`plugin/zglide.dll`** 3dfx Glide 2.x renderer. Place `glide-ng`'s **`glide2x.dll` directly alongside `Mw2win.exe` / `realMW2Win.exe`**, **not** inside `plugin/` (`MW2SHELL.DLL` treats every DLL in `plugin/` as an Activision rasterizer driver).

| Executable / Renderer | Engine / API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`plugin/zglide.dll`** *(16-bit Titanium 3Dfx)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Full bilinear terrain, smooth distance fog, crisp 3D HUD & live `REAR` camera MFD (`F7`), dynamic laser ground lighting, and `4× MSAA` compatibility. Select via **`Options → Video Options → 3Dfx`** (saved to `dllfile.ini` and `rend.cfg`). |
| **`plugin/dx5draw.dll`** *(16-bit Titanium Direct3D 5)* | DirectDraw / Direct3D 5 (`DDRAW.dll`) | No (Comparison) | Runs under Wine 10 `wined3d`, but suffers a severe full-height black clipping strip down the left column above the target MFD plus hard fog-band edges along the horizon. |
| **`plugin/zredline.dll`** *(Rendition Verite)* | Rendition Redline | No | Legacy third-party Redline driver (`redline.dll` required). |
| **`Install/8bit/MW2WIN.EXE`** *(8-bit Software)* | DirectDraw 8-bit CPU | No (No Glide support) | Alternate 256-color software edition shipped on the Titanium disc (`Install/8bit`). |
| **[3Dfx Edition (Oct 1996 OEM, `MW2.DLL`)](../mechwarrior-2-3dfx/README.md)** | **Glide 2.11 (`glide.dll`)** | **Yes (Separate Card)** | Earlier 1996 `Voodoo Graphics` (`SST-1`) Win32 release built against **`glide.dll`** (`MW2.MIP` + `SKYGND.PAR`). Covered on its own [catalog entry](../mechwarrior-2-3dfx/README.md). |
| **Original DOS Edition** *(`MECH2.EXE` / `MW2.EXE`)* | DOS 8-bit Software (`DOS/4GW`) | No (No Glide in 1.1) | Pure software DOS release (unaccelerated 256-color `DOS/4GW` renderer). |

> **Modern-OS & Wine Compatibility Fixes (Opt-In Catalog Patches):** Stock **`Mw2win.exe`** runs cleanly on Windows NT+ and pure-WoW64 Wine without third-party MechVM shims (`Kernel42.dll` / `AdvApi42.dll` / `gdi42.dll`) once two SHA-256-verified patches are applied automatically via `BINARY_PATCHES` in [`game.sh`](./game.sh) — or manually via `python3 scripts/apply_catalog_patch.py mechwarrior-2/<patch> /path/to/Mech2Titanium` (which preserves `.orig` backups and supports `--revert`):
> - [`patches/mw2shell-bitblt-fix.json`](./patches/mw2shell-bitblt-fix.json) (**`MW2SHELL.DLL`**): Fixes all five GDI `BitBlt()`/`StretchBlt()` BOOL-vs-height return checks (`VA 0x1002118f`, `0x10021202`, `0x1002127f`, `0x100212de`, `0x10021336`) that otherwise exit with `"vdriver error"` (`exit(2)`) under Windows NT+ and Wine, and hooks `WM_NCCALCSIZE` (`0x83`) via a position-independent trampoline (`VA 0x1001c23b` → `.text` cave `VA 0x1004e270`) to reserve `GetSystemMetrics(SM_CYMENU)` when Proton / `wine-cachyos` Gamescope (`steamcompmgr`) skips non-client menu sizing.
> - [`patches/wail32-wine-timer-fix.json`](./patches/wail32-wine-timer-fix.json) (**`WAIL32.DLL`**): Bypasses the 1995 Miles Sound System `DuplicateHandle(GetCurrentThread())` → `SuspendThread(hMainThread)` self-deadlock on `waveOutOpen(WOM_OPEN)` (which otherwise hangs the 2D shell on entry) and restores `ESP` via an in-function trampoline (`VA 0x200011da`) after timer callback dispatch (`VA 0x2000131d`) so `mercsw.dll`'s `__cdecl` callbacks do not corrupt Wine's `TIME_MMSysTimeThread`.

---

## Setup & Launch

### Recommended: `glide-wine` Launcher (Linux / Wine)

Run `glide-wine init --catalog mechwarrior-2` inside the prefix directory to install [`game.sh`](./game.sh) and all `glide-ng*.ini` presets, then extract, patch, and launch the game:

```bash
glide-wine init --catalog mechwarrior-2
./run.sh install
./run.sh patch
./run.sh --preset=hq
```

- Because **`D:\Install\SETUP.EXE`** is a 16-bit Win16 InstallShield 5 bootstrapper (`Install/data1.cab` has zero files) that crashes `winevdm.exe` on pure-WoW64 Wine, `post_install()` in [`game.sh`](./game.sh) extracts the uncompressed Titanium Edition files directly from `Mechwarrior2Titanium.bin` (`Install/data` first, overlaid by `Install/16bit` so the 16-bit `MW2SHELL.DLL` replaces the 8-bit copy, plus `Smk/` and `launch/`), writes both `dllfile.ini` and `rend.cfg` (`zglide.dll`), and applies both opt-in patches.
- [`game.sh`](./game.sh) sets `DEFAULT_GAMESCOPE="640x480"` (`-F linear`) so Alt-Tab and focus changes do not shrink the `640×480` GDI shell on high-DPI desktops. Pass **`--variant=mechvm`** if using MechVM's `realMW2Win.exe` wrapper instead of stock `Mw2win.exe`.

### Manual Wine / Windows Layout

The Titanium Edition uses a standalone Win32 launcher (`Mw2win.exe`, or MechVM `realMW2Win.exe`) wrapped around `MW2SHELL.DLL` and the 3D simulation DLL (`mercsw.dll`). Copy `win32/glide2x.dll` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) directly alongside `Mw2win.exe`:

```text
<game-dir>/
├── glide2x.dll        <- glide-ng Win32 DLL (NOT inside plugin/!)
├── glide-ng.ini       <- Optional preset (or pass GLIDE_NG_CONFIG=...)
├── Mw2win.exe         <- Stock Titanium launcher (or MechVM realMW2Win.exe)
├── MW2SHELL.DLL       <- Apply patches/mw2shell-bitblt-fix.json on NT/Wine
├── WAIL32.DLL         <- Apply patches/wail32-wine-timer-fix.json on NT/Wine
├── mercsw.dll
├── dllfile.ini        <- Contains: zglide.dll
├── rend.cfg           <- 256-byte NUL-padded active plugin record (zglide.dll)
└── plugin/
    ├── dx5draw.dll
    ├── zglide.dll     <- Loads glide2x.dll from the game root
    └── zredline.dll
```

### Option A: Default Balanced Profile (`glide-ng.ini`, Vulkan `1×`)

```bash
export WINEPREFIX=/path/to/mw2-prefix
export WINEARCH=win32
export WINEDLLOVERRIDES="glide2x=n"
export GLIDE_NG_CONFIG=/path/to/glide-ng.ini

wine ./Mw2win.exe
```

### Option B: Best Visuals (`glide-ng.hq.ini`, `4× MSAA` + Linear + `no_dither_sub`) *(Recommended)*

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
WINEDLLOVERRIDES="glide2x=n" \
  wine ./Mw2win.exe
```

### Option C: OpenGL / WGL Backend Override

```bash
GLIDE_NG_BACKEND=opengl_es \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
WINEDLLOVERRIDES="glide2x=n" \
  wine ./Mw2win.exe
```

### Option D: Pure CPU Software Backend (`glide-ng.software.ini`)

Useful on software-rendered systems or headless environments without a 32-bit hardware Vulkan ICD:

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.software.ini \
WINEDLLOVERRIDES="glide2x=n" \
  wine ./Mw2win.exe
```

*(When running in a software Vulkan container or CPU rasterizer such as Mesa `llvmpipe`, export `LP_NUM_THREADS=4` to stay within the 32-bit Wine virtual address budget.)*

### Selecting the `3Dfx` Driver In-Game

1. Move the pointer to the top edge of the `MW2SHELL.DLL` launcher screen (or press **`Alt+O`** directly) to open the Win32 menu bar (`Clan | Options | Help`).
2. Open **`Options → Video Options`** and select **`3Dfx`** (`zglide.dll` appears automatically once `glide2x.dll` resides next to the executable).
3. Click **`OK`** to update `dllfile.ini` and `rend.cfg`. (`MW2SHELL.DLL` reads the 256-byte NUL-padded `rend.cfg` on startup; if `rend.cfg` is missing, it falls back alphabetically to `dx5draw.dll` and overwrites `dllfile.ini`.)

---

## Visual Progression Gallery

All simulation captures depict *Trials of Grievance* (`Instant Action` Nova / Black Hawk OmniMech) inside `640×480` using `plugin/zglide.dll` (`glide-ng`) compared directly against `plugin/dx5draw.dll` (`Direct3D 5` under Wine 10 `wined3d`):

| | |
| :---: | :---: |
| ![Clan Selection Splash](./screenshots/01_clan_select.webp)<br>**1. Title Splash & Clan Selector (`MW2SHELL.DLL`)**<br>Main selection screen with Jade Falcon (left), *Trials of Grievance* instant action (center Timber Wolf), and Clan Wolf (right). | ![Video Options Dialog](./screenshots/02_video_options_3dfx.webp)<br>**2. `Options → Video Options` Driver Picker**<br>`zglide.dll` automatically probes `glide-ng`'s `glide2x.dll` and registers **`3Dfx`** alongside **`Direct3D`**. |
| ![Clan Wolf Hall](./screenshots/03_clan_wolf_hall.webp)<br>**3. Clan Wolf Great Hall (`MW2SHELL.DLL`)**<br>Pre-rendered Win32 campaign hub running smoothly on modern Wine once `MW2SHELL.DLL` and `WAIL32.DLL` compatibility patches are applied. | ![Direct3D 5 Cockpit Defect](./screenshots/04_cockpit_d3d.webp)<br>**4. Companion Direct3D 5 (`dx5draw.dll` under Wine `wined3d`)**<br>Defective full-height vertical black strip occludes the left viewport column above the target display, with a harsh jagged horizon seam. |
| ![glide-ng Vulkan 1x Cockpit](./screenshots/05_cockpit_vulkan_1x.webp)<br>**5. `glide-ng` Vulkan `1×` ([`glide-ng.ini`](./glide-ng.ini))**<br>Complete unobstructed cockpit frame with bilinear terrain, distance fog, animated 3D enemy silhouette (`Enemy 1 / 1.14k`), targeting reticle, and radar HUD. | ![glide-ng Vulkan HQ Cockpit](./screenshots/06_cockpit_vulkan_hq.webp)<br>**6. `glide-ng` Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Best visuals: `4×` MSAA + linear filtering + `no_dither_sub = true` with smooth canopy edges, fog gradient, and live **`REAR`** camera MFD (`F7`). |
| ![glide-ng OpenGL ES Cockpit](./screenshots/07_cockpit_gles.webp)<br>**7. `glide-ng` OpenGL ES / WGL (`backend = opengl_es`)**<br>Matches Vulkan output with clean distance fog, smooth terrain shading, targeting diamond, and crisp HUD bitmap overlays. | ![glide-ng Software AVX2 Cockpit](./screenshots/08_cockpit_software.webp)<br>**8. `glide-ng` CPU Software ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Multi-threaded AVX2/AVX-512 reference rasterizer matches GPU output pixel-for-pixel, including both the target wireframe and live **`REAR`** picture-in-picture camera. |
| ![Dynamic Laser Flash](./screenshots/09_laser_flash_vulkan.webp)<br>**9. `erMLAS` Weapon Fire & Dynamic Terrain Glow (`glide-ng` Vulkan)**<br>Alpha strike flashes glowing green dynamic lighting over the textured valley floor while raising the bottom-center heat-dissipation fan and `dH/dT` indicator. | ![External Chase Cam HQ](./screenshots/10_external_cam_hq.webp)<br>**10. External Chase Camera (`c`, `glide-ng` Vulkan `4× MSAA`)**<br>Nova / Black Hawk OmniMech chassis with dark metallic texturing, projected ground shadows, target MFD, and active **`REAR`** picture-in-picture view. |
| ![Starmate & Rear PiP Camera](./screenshots/11_starmate_cockpit_rear.webp)<br>**11. Starmate BattleMech & `REAR` View (`glide-ng` Vulkan)**<br>Turned cockpit perspective displaying a friendly OmniMech on the right silhouette along with both live clipped sub-viewports (`Enemy 1` and `REAR`). | ![External Chase Cam Direct3D](./screenshots/12_external_cam_d3d.webp)<br>**12. External Chase Camera — Direct3D 5 (`dx5draw.dll`)**<br>Side-by-side comparison shows the same persistent black column clipping artifact down the left quadrant in the Direct3D 5 renderer under Wine. |

---

## Visual Quality & Performance Tuning

### Flavour Comparison: `3Dfx` Glide (`zglide.dll`) vs. `Direct3D 5` (`dx5draw.dll`)
* **`plugin/zglide.dll` (`glide-ng`, [`glide-ng.hq.ini`](./glide-ng.hq.ini)) is the clear winner:** smooth fog-blended horizon, unobstructed picture-in-picture MFDs (`F4` target silhouette and `F7` `REAR` camera), dynamic laser lighting pools, clean `4×` MSAA canopy struts, and zero viewport-clipping artifacts across all three backends (Vulkan, OpenGL ES/WGL, and CPU Software).
* **`plugin/dx5draw.dll` (Direct3D 5 under Wine `wined3d`)** suffers a vertical black scissor/clear artifact slicing across the left quarter of the screen above the target MFD (visible in both cockpit and external views), a jagged horizon fog border, and inferior dithering/filtering compared with Glide 2.x.

### In-Game Notes
* **Verified Vulkan `4× MSAA` telemetry ([`glide-ng.hq.ini`](./glide-ng.hq.ini), `640×480`):** Sustained active combat averages **`~384 FPS`** (`217 FPS` 1% low across 34,450 combat frames, ~210 draws/frame, ~573 triangles/frame, 5 write-only HUD LFB uploads/frame, zero LFB readbacks, and zero wrapper warnings/errors). Keep `vsync = true` or `max_fps = 60` for consistent simulation pacing.
* **Combat Variables (`Options → Combat Variables`) in 3Dfx mode:**
  * **`RESOLUTION` (`320X200`)** and the disabled **`OBJECT TEXTURES`** / **`TERRAIN TEXTURES`** toggles are ignored by `plugin/zglide.dll`, which hardcodes `GR_RESOLUTION_640x480` at both `grSstWinOpen` call sites and always renders with texturing enabled.
  * Set **`DISPLAY DETAIL` → `HIGH`**, **`OBJECT DENSITY` → `HIGH`**, and **`AUTO ADJUST` → `OFF`** so `mercsw.dll` uses maximum 3D draw distance and geometry detail without letting the 1998 auto-adjuster (`AUTADJST.IMT`) scale detail downward.
* `Mw2win.exe` locks the Titanium Edition combat viewport to **`640×480`**. A subtle 1-pixel diagonal seam appears near the lower-right cockpit strut joint across *both* Glide (`glide-ng`) and Direct3D (`dx5draw.dll`) renderers; this is caused by original 1998 canopy mesh vertex coordinates rather than wrapper rasterization.
* All three `glide-ng` backends render identical sky gradients, fog density, ground shadows, `erMLAS` lighting pulses, and picture-in-picture `REAR` camera projections. On discrete GPUs, choose `glide-ng.hq.ini` (`msaa = 4`, `no_dither_sub = true`, `presentation_filter = linear`).

---

## Quirks, Known Issues & Controls

### Installation & Engine Notes
* **Never put `glide2x.dll` inside `plugin/`:** `MW2SHELL.DLL` scans `plugin\*.dll` expecting Activision driver exports. Keep `glide2x.dll` in the **game root folder** beside `Mw2win.exe` (or `realMW2Win.exe`) so Windows resolves it strictly as an import of `plugin\zglide.dll`.
* **16-bit Win16 installer bypass & `TITAN_MW2` CD check:** `D:\Install\SETUP.EXE` is a 16-bit Win16 bootstrapper that fails on pure-WoW64 Wine builds, whereas `Install/data`, `Install/16bit`, `Smk`, and `launch` sit uncompressed on the disc image. Mount or point drive `D:` (`type = cdrom`) to the disc root labeled **`TITAN_MW2`**, and keep both `dllfile.ini` and the 256-byte NUL-padded `rend.cfg` (`zglide.dll`) in the game root.
* **`MW2SHELL.DLL` NT/Wine & Gamescope fixes ([`patches/mw2shell-bitblt-fix.json`](./patches/mw2shell-bitblt-fix.json)):** Fixes all five GDI `BitBlt()`/`StretchBlt()` BOOL-vs-height return checks (`"vdriver error"` / `exit(2)`) and adds a position-independent `WM_NCCALCSIZE` (`0x83`) handler so the hover-triggered top menu bar (`Clan | Options | Help`) paints cleanly inside Gamescope (`steamcompmgr`) on Proton / `wine-cachyos`. `Alt+C`, **`Alt+O`**, and `Alt+H` also open the dropdown menus directly from the keyboard.
* **`WAIL32.DLL` self-deadlock, timer ESP corruption & headless audio ([`patches/wail32-wine-timer-fix.json`](./patches/wail32-wine-timer-fix.json)):** The 1995 Miles Sound System `WAIL32.DLL` hangs Thread 1 on shell entry via `SuspendThread(hMainThread)` inside `waveOutOpen(WOM_OPEN)`, and `mercsw.dll` registers `__cdecl` (`ret`) timer callbacks (`_AIL_register_timer@4`) with `WAIL32.DLL`'s `__stdcall` (`ret 4`) dispatcher, faulting `TIME_MMSysTimeThread`. Applying [`patches/wail32-wine-timer-fix.json`](./patches/wail32-wine-timer-fix.json) resolves both issues with audio enabled; on headless systems without PulseAudio/PipeWire/ALSA, disable the Wine audio driver (`HKCU\Software\Wine\Drivers\Audio = ""`).
* **Alt-Tab & high-DPI shell scaling:** `MW2SHELL.DLL` blits `640×480` via GDI `BitBlt`; under bare XWayland Wine `fs_hack`, losing focus can restore the desktop mode and shrink the 2D shell into the top-left corner. Launching inside a **`640×480` Gamescope container** (`DEFAULT_GAMESCOPE="640x480"`, `-F linear`) keeps the 2D shell fullscreen across Alt-Tab and focus changes.

### Useful Controls (`GAMEKEY.MAP`)

| Key | Action |
| :--- | :--- |
| **`0`–`9`** | Set throttle (`0` stop, `5` half speed, `9` max flank speed) |
| **`Left` / `Right` / `Up` / `Down`** | Turn legs / pitch torso |
| **`e` / `t` / `f`** | Target nearest enemy / cycle target / target friendly starmate |
| **`;` / `p` / `Shift+p`** | Fire selected weapon group / cycle group / alpha strike |
| **`c`** | Cycle cockpit and external chase/drone camera views |
| **`u`** | Toggle cockpit canopy frame visibility |
| **`F4` / `F7` / `F8`** | Toggle target silhouette / `REAR` camera / downward view MFD |
| **`F2` / `F3`** | Cycle radar mode / toggle satellite map |
| **`w`** | Toggle Enhanced Vision (wireframe/low-light) |
| **`Esc` / `Alt+Q`** | In-mission pause menu / exit simulation |
