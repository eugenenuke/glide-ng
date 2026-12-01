# Archimedean Dynasty (1996 / 1997 3dfx Patch — DOS)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1996 (October 1997 3dfx Patch) |
| **Platform(s)** | `DOS/32 (GLIDE2X.OVL via DOSBox Glide pass-through)` |
| **Glide API & Version** | Glide 2.x (`2.48` on Voodoo Graphics / `2.56` on Voodoo2; targets `2.42+`) |
| **Glide Resolution(s)** | Fixed `640×480` (`AD3DFX.EXE` / `FIGHT3.EXE`) |
| **Frame Pacing** | Uncapped (`max_fps = 60` optional; DOSBox CPU-bound in heavy combat) |
| **Recommended Card Profile** | `VoodooGraphics` (default, SST-1) · `Voodoo2` (optional) |
| **Verified Backends** | Vulkan · OpenGL ES · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (Voodoo1 SST-1) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (4× MSAA + Linear) · [`glide-ng.voodoo2.ini`](./glide-ng.voodoo2.ini) (Voodoo2) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) (DOSBox Launcher) |
| **Status** | Verified |

---

## Overview

Massive Development and Blue Byte's 1996 underwater combat simulator *Archimedean Dynasty* (known as *Schleichfahrt* in Germany) received an official **October 1997 3dfx Glide 2.x patch** (`v1.120`, targeting Glide `2.42+`). In 3dfx mode (`AD3DFX.EXE` → `FIGHT3.EXE`), the combat engine upgrades from `640×400` 256-color software rendering (`AD2.EXE` / `FIGHT2.EXE`) to **native `640×480×16`** with perspective-corrected Gouraud shading, bilinear texture filtering, full transparency, `GR_FOG_WITH_TABLE` exponential dark-blue underwater fog (`#000028`), and `4×4` hardware dithering.

Technically, `FIGHT3.EXE` is one of the most demanding DOS Glide 2.x LFB and depth-buffer workloads in the catalog, exercising four advanced SST-1 hardware techniques in every cockpit frame:

* **Aux/Depth LFB Masking (`GR_BUFFER_AUXBUFFER` / `GR_LFB_SRC_FMT_ZA16`):** Clips 3D submarine terrain and stations behind the diagonal 2D cockpit struts by writing a 16-bit depth mask (`0x0000` inside struts, `0xFFFF` outside) directly into the auxiliary W-buffer via `grLfbLock`.
* **Bias-Compare Depth Mode (`GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS`):** Combines the `ZA16` depth mask with `GR_CMP_NOTEQUAL` against a fixed depth bias (`grDepthBiasLevel`) so visible ocean geometry renders and populates unbiased depth while cockpit mask pixels remain untouched.
* **Nested Re-Entrant LFB Write Locks:** Acquires overlapping `grLfbLock(WRITE_ONLY, BACKBUFFER)` regions when painting the dynamic cockpit HUD (compass, depth/pitch ladders, torpedo indicator, 3D sonar heightmap, and armor hologram) over the rendered 3D scene.
* **Direct Front-Buffer Briefing Rendering:** Draws the animated tactical mission briefing screen (`GR_BUFFER_FRONTBUFFER`) directly into the front buffer via `grLfbLock` writes without issuing `grBufferSwap`, including typewriter scrolling text and blinking map target reticles.

---

## Editions, Patches & Executables

*Archimedean Dynasty* is a **DOS-only** release; no native Windows executable exists on the retail disc. Install the v1.0 CD release, apply the official **v1.120 software update (`AD2.EXE`)**, and apply the **October 1997 3dfx patch (`AD_3Dfx.exe`)**.

| Executable / Patch | Renderer | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`AD3DFX.EXE`** *(Oct 1997 3dfx patch launcher)* | DOS/32 (`DESKTOP3.EXE` → `FIGHT3.EXE`) | **Yes (Recommended)** | Official 3dfx launcher (`SPLASH.EXE` → `DESKTOP3.EXE` 2D VGA hub → `FIGHT3.EXE` Glide `640×480×16` combat engine). Loads `GLIDE2X.OVL` dynamically; replace the bundled SST-1 `GLIDE2X.OVL` with `glide-ng`'s clean-room HLE pass-through `glide2x.ovl`. |
| **`FIGHT3.EXE solo`** *(3dfx combat engine)* | Glide 2.x (`GLIDE2X.OVL`) | **Yes (Direct Launch)** | Direct entry point for `DAT\SAVE\FIGHTIN.DES` (instant action mission, e.g. *Moghs — Svesda Wostock*) without stepping through `SPLASH.EXE` / `DESKTOP3.EXE`. Requires the `solo` argument. |
| **`AD2.EXE` / `FIGHT2.EXE`** *(v1.120 DOS Software)* | DOS/32 8-bit Software (`640×400` VGA/VESA) | No (Software comparison) | Patched software combat engine. Renders letterboxed `640×400` inside `640×480` with brighter palette-based depth cueing and pixelated textures; does not use Glide. |
| **`AD.EXE` / `FIGHT.EXE`** *(Retail v1.0 DOS Software)* | DOS/32 8-bit Software (`320×200` / `640×400`) | No (Software only) | Original unpatched CD release. Retains no 3dfx support. |

> **Preserve `AD.bin` / `AD.cue` for CD Audio:** The retail disc includes 5 tracks (data + 4 Redbook audio tracks). Mounting `AD.cue` (rather than a stripped `.iso`) preserves in-game CD music. Keep the game's original SST-1 `GLIDE2X.OVL` backed up (e.g. `GLIDE2X.SST1.OVL`) if testing against DOSBox-X's low-level software Voodoo emulator.

---

## Setup & Launch

For scripted installs, patching, and backend switching with `tools/glide-dosbox`, initialize the bundled [`game.sh`](./game.sh) preset (`glide-dosbox init --catalog=archimedean-dynasty --cdimg=/path/to/AD.cue`), then run `./run.sh install`, `./run.sh patch`, `./run.sh setup` (`SETUP.EXE` with `DOS16M=:8192`), and `./run.sh`.

If configuring DOSBox manually, keep overrides minimal — only non-default settings are shown below.

> **Set `[dosbox] memsize = 32`:**
> Blue Byte's 3dfx patch `README.TXT` specifies 16 MB minimum RAM and recommends **32 MB** (`memsize = 32`) to keep high-resolution textures enabled (`LORES_TEXTURE=1` is only needed on sub-16 MB systems).

The launch commands below assume `glide-ng`'s `libglide2x.so` is installed system-wide (if running directly from a local build directory instead of a system package, prepend `LD_LIBRARY_PATH=/path/to/glide-ng-runtime/linux-x86_64`; see [Building & Installing](../../../user-guide/building-and-installing.md)). Copy the clean-room DOSBox HLE pass-through `glide2x.ovl` (`dos/GLIDE2X.OVL`) into `C:\BLUEBYTE\AD\` or onto DOS `PATH` (replacing or shadowing the stock SST-1 `GLIDE2X.OVL`).

Base Glide pass-through settings live in [`tools/glide-dosbox/configs/dosbox-svn.conf`](../../../../tools/glide-dosbox/configs/dosbox-svn.conf) and [`dosbox-x.conf`](../../../../tools/glide-dosbox/configs/dosbox-x.conf). Add only the game-specific delta below in a local `dosbox-override.conf`:

```ini
[dosbox]
memsize = 32
```

### Option A: Patched DOSBox-SVN (Glide Pass-Through → `glide-ng`) *(Recommended)*

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  dosbox -conf /path/to/tools/glide-dosbox/configs/dosbox-svn.conf -conf ./dosbox-override.conf \
  -c "imgmount D /path/to/AD.cue -t iso" \
  -c "mount C /path/to/C_DRIVE" \
  -c "C:" \
  -c "cd BLUEBYTE\\AD" \
  -c "AD3DFX.EXE"
```

### Option B: DOSBox-X (Glide Pass-Through → `glide-ng`)

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  dosbox-x -conf /path/to/tools/glide-dosbox/configs/dosbox-x.conf -conf ./dosbox-override.conf -nopromptfolder \
  -c "imgmount D /path/to/AD.cue -t iso" \
  -c "mount C /path/to/C_DRIVE" \
  -c "C:" \
  -c "cd BLUEBYTE\\AD" \
  -c "AD3DFX.EXE"
```

### Option C: Best Visuals (`glide-ng.hq.ini`, `4× MSAA` + Linear + `no_dither_sub`)

Launch with [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`msaa = 4`, `presentation_filter = linear`, `no_dither_sub = true`) on hardware Vulkan or OpenGL ES GPUs:

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.hq.ini \
  dosbox -conf /path/to/tools/glide-dosbox/configs/dosbox-svn.conf -conf ./dosbox-override.conf \
  -c "imgmount D /path/to/AD.cue -t iso" \
  -c "mount C /path/to/C_DRIVE" \
  -c "C:" \
  -c "cd BLUEBYTE\\AD" \
  -c "AD3DFX.EXE"
```

*(On CPU-only hosts, substitute [`glide-ng.software.ini`](./glide-ng.software.ini); `aa = ssaa` can be enabled for `2×2` supersampled edges.)*

### Reference Comparison: DOSBox-X Software Voodoo (No `glide-ng`)

To compare output directly against DOSBox-X's built-in register-level SST-1 software emulator, swap back the **original 1997 SST-1 `GLIDE2X.OVL`** (`348,791` bytes, shipped with the 3dfx patch) and run:

```ini
# dosbox-x-sw.conf
[dosbox]
memsize = 32

[cpu]
cycles = max
use dynamic core with fpu = true

[voodoo]
voodoo_card = software
glide = false
```

Both DOSBox-X's SST-1 emulator and all three `glide-ng` backends produce matching dark-blue underwater fog density (`#000028`), identical diagonal cockpit depth-mask clipping, and crisp HUD overlays.

---

## Visual Progression Gallery

All captures below depict the *Moghs* (*Svesda Wostock*) instant action mission launched via `FIGHT2.EXE solo` (DOS Software) and `FIGHT3.EXE solo` (3dfx Glide 2.x, `640×480×16`):

| | |
| :---: | :---: |
| ![3dfx Tactical Briefing Map](./screenshots/01_briefing_map_3dfx.webp)<br>**1. 3dfx Mission Briefing Map (`FIGHT3.EXE`, `glide-ng` Vulkan)**<br>Painted straight into `GR_BUFFER_FRONTBUFFER` via LFB writes without calling `grBufferSwap`, showing the typewriter briefing, map callouts, and blinking green target reticle. | ![DOS Software Cockpit](./screenshots/02_cockpit_dos_sw.webp)<br>**2. DOS 8-bit Software Cockpit (`FIGHT2.EXE`, `640×400`)**<br>Unfiltered 256-color software renderer letterboxed inside `640×480`. Palette-based depth cueing makes distant *Svesda Wostock* towers much brighter than the authentic 3dfx fog curve. |
| ![DOSBox-X Software Voodoo Cockpit](./screenshots/03_cockpit_3dfx_sst1.webp)<br>**3. DOSBox-X Software Voodoo (`FIGHT3.EXE`, SST-1)**<br>Low-level register-level SST-1 emulation (cropped to `640×480`). Shows the dark-blue `#000028` exponential underwater fog and diagonal cockpit strut clipping mask. | ![glide-ng Vulkan 1x Cockpit](./screenshots/04_cockpit_vulkan_1x.webp)<br>**4. `glide-ng` Vulkan `1×` Cockpit ([`glide-ng.ini`](./glide-ng.ini))**<br>Matches DOSBox-X software Voodoo output across cockpit strut masking (`ZA16` + `COMPARE_TO_BIAS`), bilinear-filtered towers, bubbles, compass, ladders, torpedo readout, and 3D orange sonar heightmap. |
| ![glide-ng Vulkan 4x MSAA HQ Cockpit](./screenshots/05_cockpit_vulkan_hq.webp)<br>**5. `glide-ng` Vulkan `4× MSAA` HQ Cockpit ([`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Best visuals: preserves diagonal cockpit struts under `4×` hardware MSAA while removing `4×4` dither banding (`no_dither_sub = true`). | ![glide-ng OpenGL ES Cockpit](./screenshots/06_cockpit_gles.webp)<br>**6. `glide-ng` OpenGL ES 3.2 Cockpit (`backend = opengl_es`)**<br>Full parity with Vulkan and DOSBox-X software Voodoo across `ZA16` aux-buffer masking, HUD overlays, and underwater fog gradients. |
| ![glide-ng Software AVX2 Cockpit](./screenshots/07_cockpit_software.webp)<br>**7. `glide-ng` CPU Software Cockpit ([`glide-ng.software.ini`](./glide-ng.software.ini))**<br>Multi-threaded AVX2/AVX-512 CPU rasterizer matches the hardware backends with clean `W`-buffer occlusion. | ![DOS Software Chase View](./screenshots/08_chase_dos_sw.webp)<br>**8. DOS 8-bit Software Chase View (`FIGHT2.EXE`, `KP_0`)**<br>External *Succubus* hull and underwater base towers without bilinear filtering; brighter palette-mapped distance lighting than the 3dfx build. |
| ![DOSBox-X Software Voodoo Chase View](./screenshots/09_chase_3dfx_sst1.webp)<br>**9. DOSBox-X Software Voodoo Chase View (`KP_0`, SST-1)**<br>Shows the dark-blue exponential fog envelope (`grFogColorValue(0x2800)` in `RGBA` = `#000028`) wrapping the outer *Svesda Wostock* dome and seafloor. | ![glide-ng Vulkan HQ Chase View](./screenshots/10_chase_vulkan_hq.webp)<br>**10. `glide-ng` Vulkan `4× MSAA` Chase View (`KP_0`, [`glide-ng.hq.ini`](./glide-ng.hq.ini))**<br>Matches SST-1 fog density and bilinear hull shading while smoothing the submarine silhouette and floor geometry. |

---

## Visual Quality & Performance Tuning

### Why 3dfx Underwater Visibility Is Darker Than DOS Software
* Comparing captures `#2` (`FIGHT2.EXE` software) against `#3` (authentic DOSBox-X SST-1 software Voodoo emulator) and `#4–#7` (`glide-ng`) confirms that the deeper blue atmospheric fog (`#000028`) is **authentic October 1997 3dfx patch behavior** — not a wrapper bug. `FIGHT3.EXE` intentionally drives `grFogMode(GR_FOG_WITH_TABLE)` with a dense `RGBA` fog color (`0x2800` → `#000028`) and omits the ambient lighting lift used by the 8-bit palette LUT.
* For greater contrast in brightly lit rooms, cycle the built-in 3dfx gamma correction hotkey **`Shift+F3`** inside `FIGHT3.EXE`, or uncomment `gamma = 1.4` inside [`glide-ng.ini`](./glide-ng.ini).

### Flavour Comparison: 3dfx Glide vs. DOS Software
* **`FIGHT3.EXE` (`glide-ng` + [`glide-ng.hq.ini`](./glide-ng.hq.ini)) wins overall**: true full-height `640×480×16` (vs. letterboxed `640×400`), 16-bit bilinear texture filtering, perspective-corrected Gouraud lighting, smooth translucent bubbles/explosions, `4× MSAA` silhouette edges, and atmospheric dark-blue depth fog without palette banding.
* **`FIGHT2.EXE` (DOS Software)** stays slightly more readable at long range due to its gentler palette depth cueing, but lacks bilinear filtering, true high-color gradients, and full `640×480` vertical resolution.

### Anti-Aliasing & Filtering
* **`4× MSAA` (`glide-ng.hq.ini`):** Smooths submarine silhouettes and seafloor station edges while keeping the diagonal 2D cockpit struts masked cleanly.
* **In-game `Shift+F1` / `Shift+F2`:** `FIGHT3.EXE` defaults to bilinear filtering **ON** and `4×4` dithering **ON**. Combine [`glide-ng.hq.ini`](./glide-ng.hq.ini)'s `no_dither_sub = true` (or cycle `Shift+F2` to `Off`) for clean 24-bit fog gradients without speckle bands.

---

## Quirks, Known Issues & Controls

### Installation & Engine Notes
* **Direct combat launch requires `solo`:** Running `FIGHT3.EXE` with no argument aborts with `ERROR: please run ad.exe to play ARCHIMEDEAN DYNASTY`. Start normally through **`AD3DFX.EXE`**, or pass **`FIGHT3.EXE solo`** to jump directly into the active `DAT\SAVE\FIGHTIN.DES` mission.
* **Wait for the briefing typewriter before pressing a key:** On the tactical briefing map (`MOGHS`), `FIGHT3.EXE` ignores keyboard input until the scrolling text concludes with `PRESS ANY KEY TO START`.
* **Original `GLIDE2X.OVL` vs. pass-through:** The `VRUSH\` directory inside the 3dfx patch is not required under `glide-ng`. Back up the original SST-1 `GLIDE2X.OVL` and drop `glide-ng`'s `dos/GLIDE2X.OVL` into `C:\BLUEBYTE\AD\` when using DOSBox Glide pass-through.
* **No `LORES_TEXTURE=1` needed:** Leave `LORES_TEXTURE` unset with `memsize = 32` so all submarine hulls and underwater stations load at full texture resolution.
* **Sound setup XMS headroom (`SETSOUND.EXE` vs. `SETUP.EXE`):** Like *Extreme Assault*, `SETUP.EXE` (`DOS/4GW 1.97`) claims 100% of XMS at startup, leaving `0 KB` free XMS when it spawns the nested CauseWay `SFX\DRV\SETSOUND.EXE` utility. Running `set DOS16M=:8192` before `INSTALL.BAT` / `SETUP.EXE` (configured automatically in [`game.sh`](./game.sh) for `./run.sh install` and `./run.sh setup`) leaves free extended memory for `SETSOUND.EXE` while preserving full 32 MB XMS for `AD3DFX.EXE` (or invoke `SETSOUND.BAT` directly).
* **Startup splash:** Uncomment `no_splash = true` in `glide-ng.ini` (or pass `FX_GLIDE_NO_SPLASH=1`) to skip the one-shot startup splash on `grSstWinOpen()`.
* **DOSBox-X x87 FPU dynamic core (`use dynamic core with fpu = true`):** DOSBox-X's default `use dynamic core with fpu = auto` disables FPU translation in `dynamic_rec`, bouncing every x87 instruction in `FIGHT3.EXE` to the normal interpreter (~14 FPS instead of 100+ FPS). Enable `use dynamic core with fpu = true` under `[cpu]` (included in `tools/glide-dosbox/configs/dosbox-x.conf`).
* **DOSBox-SVN (`sdl12-compat`) 2D menu cursor capture (`DESKTOP3.EXE`):** On Linux/Wayland systems running DOSBox-SVN through `sdl12-compat` → `sdl2-compat` → `SDL3`, the 2D hub cursor may initially stay clamped to a corner region. Press **`Ctrl+F10`** to release mouse capture and click back inside the window to re-lock relative mouse input across the full screen. If pointer travel feels slow on HiDPI displays, raise `[sdl] sensitivity` in a local override config; keep `output = opengl` in `dosbox-svn.conf` to avoid `SDL_UpdateRects` crashes under `sdl12-compat`.

### Useful Controls
* `Arrow keys` / Mouse — Pitch & Turn · `+` / `-` (or `1`–`9`) — Throttle · `Ctrl` / `Space` — Primary cannon / Fire torpedo · `Tab` — Target nearest / cycle · `F1` — Cockpit view · `Numpad 0` (`KP_0`) — Chase view · **`Shift+F1`** — Toggle bilinear texture filtering · **`Shift+F2`** — Cycle dithering (`Off` / `2×2` / `4×4`) · **`Shift+F3`** — Cycle 3dfx gamma correction (unsupported on Voodoo Rush) · `P` — Pause · `Esc` — Abort / Quit mission
