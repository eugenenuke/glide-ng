# Need for Speed II: Special Edition (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2 / `2.48` on Voodoo Graphics) |
| **Glide Resolution(s)** | Fixed `640×480` only |
| **Frame Pacing** | `~64–65 FPS` active racing (`128 Hz` engine tick / 2) / uncapped `300+ FPS` pause orbit camera; presets set `max_fps = 30` |
| **Recommended Card Profile** | `Voodoo2` (default) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (Voodoo2) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (4× MSAA + Linear) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (Voodoo1 SST-1) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) (Wine Launcher) · [`patches/cdstream-noterm.json`](./patches/cdstream-noterm.json) (Binary Patch Spec) |
| **Status** | Verified |

---

## Overview

*Need for Speed II: Special Edition* (EA Seattle / Electronic Arts, September 1997) is the hardware-accelerated expansion of *Need for Speed II*, adding the bonus **Last Resort** track, extra supercars (including the *FZR 2000*, *Ferrari F355 F1*, and *Ford Indigo*), Wild driving physics, and native **3dfx Glide 2.x** support via **`NFS2SEA.EXE`** (`LoadLibraryA("glide2x.dll")`).

Unlike the flat, unlit **DirectDraw software build (`NFS2SEN.EXE`)**, the Glide 2.x executable (**`NFS2SEA.EXE`**) adds hardware **bilinear filtering**, smooth specular **twilight/night skyboxes**, **projected headlight cones on wet tarmac**, **diagonal rain/snow streaks**, **translucent camera-lens water droplets** (plus flying bugs and leaves on daytime circuits), **alpha-blended skid marks and smoke**, animated overhead banners/flags, transparent race radar overlays, and a **live picture-in-picture rear-view mirror** over a fixed `640×480` framebuffer.

---

## Editions, Patches & Executables

| Executable | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`NFS2SEA.EXE`** *(975,360 B retail Sep 1997 / 984,576 B official Dec 1997 EA patch)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Official 3dfx Special Edition executable. Dynamically loads `glide2x.dll` after spinning up the `640×480` DirectDraw golden globe frontend. The Dec 1997 EA update fixes compatibility issues and is recommended when available. |
| **`NFS2SEN.EXE`** *(900,096 B retail / 909,312 B EA patch)* | DirectDraw Software | No *(Comparison baseline)* | Unaccelerated 16-bit software renderer shipped on the same disc. Crisp nearest-neighbor baseline without bilinear filtering, wet tarmac headlight cones, rain streaks, lens droplets, or live smooth fog shading. |

> **Manual CD Installation (`install.win`):** When copying disc contents directly to a directory without running the 16-bit InstallShield installer, copy `INSTALL.NFS` verbatim to **`install.win`** (`cp INSTALL.NFS install.win`). **Do not strip the 3-character prefix tokens** from `INSTALL.NFS` — `NFS2SEA.EXE` parses and removes those tokens internally at launch.

> **Multi-Core Movie Decoder Note (`SHOWDCT`):** `NFS2SEA.EXE`'s DCT intro decoder uses a tight 2-second busy-spin startup timeout (`SHOWDCT: No DCT chunks found!`) without yielding the CPU. Pin execution to a single logical CPU core using **`taskset -c 0`** under Linux/Wine (or CPU affinity mask `1` on Windows); if startup CPU contention still triggers the dialog under software rendering, dismiss it and retry.

> **Upstream Wine Bug 54807 (`TerminateThread` Deadlock Workaround):** In `CDSTREAM` worker teardown (`0x49399b`), `NFS2SEA.EXE` waits on its acknowledge event and immediately calls `TerminateThread(hThread, 0)` while the worker thread is still exiting (`LdrShutdownThread` / `NtClose`). Across Wine 6.5+ (including WoW64, `ntsync`, and Proton), terminating a thread holding Wine's internal `fd_cache_mutex` or `loader_section` permanently deadlocks handle operations across all Glide wrappers (`glide-ng` and nGlide alike). Pinning to core 0 reduces the race window on GPU backends, while the opt-in SHA-256-verified spec [`patches/cdstream-noterm.json`](./patches/cdstream-noterm.json) eliminates the deadlock by replacing that `TerminateThread` call in the Dec 1997 `NFS2SEA.EXE` build (`984,576 B`) with `WaitForMultipleObjectsEx(INFINITE)` + `CloseHandle` (saving `NFS2SEA.EXE.orig`):
>
> ```bash
> python3 scripts/apply_catalog_patch.py \
>   docs/catalog/games/nfs2-se/patches/cdstream-noterm.json \
>   /path/to/NFS2SE/NFS2SEA.EXE
> ```
>
> Pass `--revert` to restore the unpatched executable.

---

## Setup & Launch

### Automated Setup via `glide-wine` (Recommended on Linux)

```bash
glide-wine init --game-dir=/path/to/nfs2-se --catalog=nfs2-se
cd /path/to/nfs2-se
./run.sh install
./run.sh            # Vulkan default (--preset=hq | --gl | --sw)
```

Uses this title's [`game.sh`](./game.sh) recipe to scaffold the Wine prefix, apply title-specific registry/media setup, and inject `glide-ng` non-destructively via `WINEPATH`. See the [Wine / Proton Glide Launcher Guide](../../../user-guide/wine-launcher.md) for host configuration.

### Manual Wine / Windows Setup

Copy the CD payload into a local folder (`game/`), copy `INSTALL.NFS` → `install.win`, drop `glide-ng`'s 32-bit **`glide2x.dll`** next to `NFS2SEA.EXE`, and expose a **separate symlink directory** (`cd_drive/`) holding `.windows-label` set to **`NFSIISE`** as Wine's `D:` **`cdrom`** drive. Keeping `game/` on a fixed drive (`Z:`) and `cd_drive/` mapped as `D:` satisfies the retail CD-ROM check without triggering the `"you must first install it on your computer"` error.

### One-Time Wine Prefix & CD-ROM Setup

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix wineboot -u
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKCU\Software\Wine' /v Version /t REG_SZ /d win98 /f

# Create separate CD-ROM symlink directory and volume label
mkdir -p /path/to/cd_drive
ln -sf /path/to/game/* /path/to/cd_drive/
printf 'NFSIISE\n' > /path/to/cd_drive/.windows-label
ln -sfn /path/to/cd_drive /path/to/prefix/dosdevices/d:
WINEARCH=win32 WINEPREFIX=/path/to/prefix wine reg add \
  'HKLM\Software\Wine\Drives' /v 'd:' /t REG_SZ /d cdrom /f
```

### Option A: Standard Glide 2.x (`glide-ng.ini` — Vulkan `1×`, `nearest` Scaling)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  taskset -c 0 wine explorer /desktop=NFS2SE,640x480 ./NFS2SEA.EXE
```

To use the Win32 WGL OpenGL 3.3 Core backend instead of Vulkan without editing the preset, add `GLIDE_NG_BACKEND=opengl_es`. For authentic 1997 single-TMU `VoodooGraphics` (`2.48`) capability reporting, substitute [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini).

### Option B: Best Visuals (`glide-ng.hq.ini` — Vulkan `4× MSAA` + Linear) *(Recommended)*

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  taskset -c 0 wine explorer /desktop=NFS2SE,640x480 ./NFS2SEA.EXE
```

### Option C: CPU Software Rasterizer (`glide-ng.software.ini` — AVX2 / AVX-512)

```bash
WINEARCH=win32 WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="glide2x=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.software.ini \
  taskset -c 0 wine explorer /desktop=NFS2SE,640x480 ./NFS2SEA.EXE
```

*(For windowed desktop tests inside `explorer /desktop=...`, pass `GLIDE_NG_FULLSCREEN=0` so `glide-ng` remains contained inside the `640×480` virtual desktop window.)*

---

## Visual Progression Gallery

All captures are `640×480` live frames on the **Proving Grounds** night circuit (*McLaren F1*):

| | |
| :---: | :---: |
| ![Main Menu Glide](./screenshots/01_main_menu_3dfx.webp)<br>**1. Main Menu (`640×480`, `NFS2SEA.EXE` DirectDraw/Glide frontend)**<br>Spinning golden globe menu with crisp antialiased title emblem, marquee icons, and clean cursor response before handing the window off to `glide2x.dll`. | ![Software Renderer Chase View](./screenshots/02_proving_grounds_software.webp)<br>**2. Native Software Renderer (`NFS2SEN.EXE`, `640×480`)**<br>Baseline DirectDraw software chase view: pixelated barriers and grass, stepped dark-blue sky band, flat road luminance, no weather effects, no lens droplets, and no rear-view mirror inset. |
| ![Glide Vulkan HQ Chase View](./screenshots/03_proving_grounds_3dfx_chase_vk.webp)<br>**3. Glide 2.x — Vulkan `4× MSAA` HQ ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Exact matching chase camera (*McLaren F1* on start grid): shaded red countdown lights, **live rear-view mirror with twilight horizon**, diagonal rain streaks, translucent windshield droplet ring, smooth wet-tarmac headlights, and bilinear filtering. | ![Glide Vulkan HQ Bridge View](./screenshots/04_proving_grounds_3dfx_vk.webp)<br>**4. Glide 2.x — Vulkan `4× MSAA` HQ (Overhead Bridge)**<br>Smooth pit walkway lighting, bright dynamic headlight cone on wet asphalt, fluttering German flag, diagonal rain lines, soft grass embankments, and crisp speed/timer telemetry HUD. |
| ![Glide OpenGL ES Bridge View](./screenshots/05_proving_grounds_3dfx_gl.webp)<br>**5. Glide 2.x — OpenGL 3.3 Core / WGL `1×`**<br>Exact visual parity with Vulkan across twilight clouds, rippling trackside flags, semi-transparent glass walkway, diagonal rain streaks, and wet headlight highlights. | ![Glide Software AVX2 Bridge View](./screenshots/06_proving_grounds_3dfx_sw.webp)<br>**6. Glide 2.x — CPU Software AVX2 `1×` ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Matches both GPU backends across rain streak alpha, circular water droplets, pit banners, fluttering flags, horizon gradients, and specular road sheen. |

---

## Visual Quality & Performance Tuning

### Flavour Comparison: Glide 2.x (`NFS2SEA.EXE`) vs. DirectDraw Software (`NFS2SEN.EXE`)
* **`NFS2SEA.EXE` (`glide-ng` + [`glide-ng.hq.ini`](./glide-ng.hq.ini)) is overwhelmingly superior to `NFS2SEN.EXE`.** The Glide edition unlocks bilinear texture filtering, wet specular headlight cones, diagonal rain/snow streaks, translucent lens raindrops, 3D glowing starting countdown spheres, animated overhead flags, smooth twilight sky gradients (`no_dither_sub = true`), and the live picture-in-picture rear-view mirror.
* All three `glide-ng` backends (**Vulkan `4× MSAA`**, **OpenGL 3.3 Core / WGL**, and **CPU Software AVX2**) match seamlessly with clean DirectDraw-to-Glide window transitions (`NativeSurfaceHost` recovers automatically when EA's shell hands the Win32 `HWND` over to `glide2x.dll`).
* **`4× MSAA` (`glide-ng.hq.ini`)** visibly smooths supercar rooflines, road lane lines, diagonal flagpoles, and bridge railings without harming HUD legibility or countdown lights.

### Card Profiles & Gamma
* Both **`Voodoo2` (`2.56`)** and **`VoodooGraphics` (`2.48`)** single-TMU SST-1 profiles run cleanly at the native fixed `640×480` framebuffer.
* Leave **`gamma` untouched** (app-controlled) or adjust lightly in game options if night tracks appear dark on a low-brightness display.

### Frame Pacing (`~64 Hz` Gameplay / Uncapped Pause Camera)
* `NFS2SEA.EXE` initializes its master WinMM clock (`timeSetEvent` at `0x4dabcc`) to **`128 Hz`**, pacing active racing on 2 ticks/frame (**`~64–65 FPS`** even when `vsync = false` and `max_fps = 0`) while leaving the pause menu's orbiting camera uncapped (`300+ FPS`).
* All catalog presets enable **`max_fps = 30`** so the pause orbit camera spins smoothly without wasting CPU/GPU power; testers wanting the full native `~64 Hz` race cadence can raise `max_fps = 60` (or `0` with VSync) via `GLIDE_NG_MAX_FPS`.

---

## Quirks, Known Issues & Controls

### Installation & Wine Audio Notes
* **Wine `win98` version & CD-ROM block-symlink hygiene:** Set `HKCU\Software\Wine|Version=win98` so Wine clamps `GetDiskFreeSpaceA` free space below `2 GiB`, preventing `NFS2SEA.EXE`'s signed 32-bit multiplication from overflowing and reporting `"Your hard drive has less than 1MB free space"` on modern hosts. When using a directory symlink as `D:`, also remove any leftover `dosdevices/d::` block-device symlink if a host optical/CDEmu disc is mounted so Wine does not overwrite `dosdevices/d:` on launch.
* **DirectSound audio on legacy / Wine hosts:** `EACSND.DLL` uses legacy DirectSound 3D streaming buffers. On desktops with active PipeWire / PulseAudio sinks, audio initializes automatically; if sound crackles or drops out, the community `dsound.dll` replacement can be dropped next to `NFS2SEA.EXE` with `WINEDLLOVERRIDES="glide2x,dsound=n"`. On headless systems without an audio daemon, `EACSND.DLL` can stall waiting on the audio device until a dummy sink is running or the Wine audio driver is disabled.
* **Keep `game/` off the `D:` CD-ROM mount path:** Mounting `game/` itself as a Wine CD-ROM drive causes `NFS2SEA.EXE` to fail with `"To play Need For Speed II SE, you must first install it on your computer"`. Launch from the fixed-drive path (`Z:\...\game`) while mapping a separate symlink folder as `D:` (`cdrom`).
* **DirectDraw menu transition:** The frontend menu (`640×480`) executes in DirectDraw before opening the Glide 2.x surface (`grSstWinOpen`). Under Wine, launching inside `explorer /desktop=NFS2SE,640x480` avoids unwanted mode-switch flicker on high-resolution displays.
* **Startup splash:** Uncomment `no_splash = true` in `glide-ng.ini` (or pass `FX_GLIDE_NO_SPLASH=1`) to skip the one-shot startup splash animation.

### Useful Controls

| Key / Input | Action |
| :--- | :--- |
| **`Up` / `Down`** | Accelerate / Brake & Reverse |
| **`Left` / `Right`** | Steer left / right |
| **`Space`** | Handbrake |
| **`A` / `Z`** | Shift gear up / down *(manual transmission)* |
| **`C`** | Cycle camera (`Bumper` → `Cockpit` → `Chase` → `Heli` / `Road`) |
| **`B`** | Look behind |
| **`M`** | Toggle live rear-view mirror |
| **`L`** | Toggle headlights |
| **`H`** | Horn |
| **`R`** | Reset car onto track |
| **`Esc` / `P`** | Pause menu / exit to main menu |
