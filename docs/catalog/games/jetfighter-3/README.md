# JetFighter III: Platinum (1997 — 3dfx DOS)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1996 (3dfx Platinum Edition: 1997 · Update 3: July 1998) |
| **Platform(s)** | `DOS/32 (GLIDE2X.OVL via DOSBox Glide pass-through)` |
| **Glide API & Version** | Glide 2.x (`2.56` on Voodoo2 / `2.48` on Voodoo Graphics) |
| **Glide Resolution(s)** | Fixed `640×480` (`Update 3` `JF3X.EXE`) |
| **Frame Pacing** | Uncapped (`max_fps = 60` optional; DOSBox CPU-bound) |
| **Recommended Card Profile** | `Voodoo2` (default) · `VoodooGraphics` (authentic SST-1) |
| **Verified Backends** | Vulkan · OpenGL ES · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (Voodoo2) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA`) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) (SST-1) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) (DOSBox Launcher) |
| **Status** | Verified |

---

## Overview

Mission Studios' carrier-based combat flight simulator *JetFighter III: Platinum Edition* pairs a 2D VGA point-and-click USS *Constellation* deck & Operations Room launcher (**`JF3.EXE`**) with the **`JF3X.EXE`** 3D flight engine. **Always launch the game via `JF3.EXE`** (even with 3dfx Voodoo enabled), which runs the carrier menus and mission planner, writes mission parameters to `JF3X10.DAT`, and spawns `JF3X.EXE`.

Applying the **Update 3** patch (`JF3UPDT3.TXT`, July 1998) is **mandatory** for `glide-ng`: the unpatched retail Platinum `JF3X.EXE` (`714,049` B) is statically linked to raw SST-1 PCI registers and ignores `GLIDE2X.OVL`, whereas Update 3 ships a dynamic **`GLIDE2X.OVL`** engine build (`3,927,139` B) that renders the Andes mountains, ocean, sky gradient, `ALPHA_8` volumetric overcast cloud decks, and an interactive F/A-22N glass cockpit at **`640×480`**.

Compared with the native DOS software renderer (`320×200` unfiltered terrain and blocky pixelated cockpit HUD lettering), the 3dfx Glide path doubles both vertical and horizontal resolution to crisp `640×480`, enables smooth bilinear-filtered mountain/forest textures, distance-faded haze horizons, layered translucent cloud sheets, crisp antialiasing-friendly green HUD overlays, and legible dual multifunction displays (`FLIGHT INFO` & `NAVIGATION INFO`).

---

## Editions, Patches & Executables

| Executable / Patch | Renderer | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`JF3.EXE` (Main Launcher)** | DOS VGA / spawns `JF3X.EXE` | **Yes (Main Entry Point)** | Front-end launcher (`16,948` B) — **always launch the game via `JF3.EXE`, even with 3dfx Voodoo enabled**. Runs the USS *Constellation* Operations Room, pilot roster, mission planner, and briefing, writes mission state to `JF3X10.DAT`, and invokes `JF3X.EXE`. |
| **`JF3X.EXE` (Update 3, Jul 1998)** | Glide 2.x (`GLIDE2X.OVL`) | **Yes (Engine / Re-Fly Shortcut)** | **Mandatory Update 3 (`JF3UPDT3`) 3dfx flight engine (`3,927,139` B).** Dynamically loads `glide-ng`'s clean-room **`GLIDE2X.OVL`** (`dos/GLIDE2X.OVL`) when `3Dfx Voodoo card` is enabled via `INSTALL.EXE`. Running directly works only as a re-fly shortcut once `JF3.EXE` has created `JF3X10.DAT`; launching it on a fresh install without `JF3X10.DAT` aborts with `MISSION FILE NOT FOUND / MISSION INITIALIZATION ERROR`. |
| **`JF3X.EXE` (Unpatched Retail Platinum, Sep 1997)** | Static SST-1 (PCI MMIO) | **No (Static SST-1)** | Stock disc binary (`714,049` B, CauseWay-compressed). Statically linked to raw Voodoo Graphics PCI registers — does **not** load `GLIDE2X.OVL` and cannot use `glide-ng` pass-through. **Applying Update 3 (`JF3UPDT3`) is mandatory.** |
| **`INSTALL.EXE` (Setup Utility)** | DOS VGA | Setup tool | Interactive configurator (`159,496` B, updated by Update 3) for **`2 - SETUP 3D CARD`**, **`3 - SETUP SOUNDS`**, **`4 - SETUP MUSIC`**, and **`5 - SETUP JOYSTICK`**. Saves settings to `JF3.CFG` (`1,108` B). Run after applying Update 3. |
| **`JF3X.EXE` (Software setting)** | DOS CPU Software (`320×200` VGA) | No (No 3dfx) | Same binary toggled back to software mode in `INSTALL.EXE` (`2 - SETUP 3D CARD`). Blocky `320×200` unfiltered terrain, useful for visual comparison. |

---

## Setup & Launch

For scripted installs, patching, and backend switching with `tools/glide-dosbox`, copy or initialize the bundled [`game.sh`](./game.sh) preset (`glide-dosbox init --catalog=jetfighter-3 --cdimg=/path/to/JF3PLATINUM.cue`), then run `./run.sh install`, `./run.sh patch`, `./run.sh setup`, `./run.sh` (`JF3.EXE`), or `./run.sh --variant=quick` (re-fly shortcut via `JF3X.EXE` after `JF3X10.DAT` exists).

If configuring DOSBox manually, keep overrides minimal — only non-default settings are shown below.

> **Important Configuration Notes:**
> 1. **Apply Update 3 (`JF3UPDT3`) — mandatory:** Overlay the Update 3 files (`JF3X.EXE` = `3,927,139` B, `INSTALL.EXE`, `STARTUP.EXE`, `CAMPAIGN/`, `RESOURCE/`, `SIMDATA/`) over the Platinum disc installation. The unpatched retail `JF3X.EXE` (`714,049` B) is statically linked to SST-1 PCI hardware, ignores `GLIDE2X.OVL`, and under DOSBox-X (`voodoo_card = auto`) falls through to DOSBox-X's built-in OpenGL Voodoo renderer instead of `glide-ng`.
> 2. **Run `INSTALL.EXE` after patching:** Update 3 updates `INSTALL.EXE` and its `RESOURCE/` tables; select **`2 - SETUP 3D CARD`** → **`3Dfx Voodoo card`**, **`3 - SETUP SOUNDS`** → **`Sound Blaster 16`** (`IRQ 7`, `DMA 1/5`, `220h`), **`4 - SETUP MUSIC`**, and exit with **`7 - EXIT AND SAVE`** to write `JF3.CFG`.
> 3. **Provide `GLIDE2X.OVL`:** Place `glide-ng`'s clean-room HLE pass-through **`GLIDE2X.OVL`** (`dos/GLIDE2X.OVL`) in the installed `JF3` directory alongside `JF3X.EXE` (or expose it on `PATH` via `glide-dosbox`).
> 4. **Mount CD-ROM & memory:** Mount the Platinum CD-ROM image as **`D:`** (`-t iso`) with standard **`[dosbox] memsize = 32`** (the game targets 8–16 MB DOS systems per `README.TXT` and runs cleanly on the 32 MB default — no `memsize = 63` override required).
> 5. **Launch via `JF3.EXE`:** Always launch **`JF3.EXE`** (even with 3dfx Voodoo enabled); invoke `JF3X.EXE` directly (`./run.sh --variant=quick`) only after `JF3.EXE` has written a scenario to `JF3X10.DAT`.

Base Glide pass-through settings live in [`tools/glide-dosbox/configs/dosbox-svn.conf`](../../../../tools/glide-dosbox/configs/dosbox-svn.conf) and [`dosbox-x.conf`](../../../../tools/glide-dosbox/configs/dosbox-x.conf). Add only the game-specific delta below in a local `dosbox-override.conf`:

```ini
[dosbox]
memsize = 32
```

### Option A: Patched DOSBox-SVN (Glide Pass-Through → `glide-ng`) *(Recommended)*

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  dosbox -conf /path/to/tools/glide-dosbox/configs/dosbox-svn.conf -conf ./dosbox-override.conf \
  -c "mount C /path/to/jf3/game -freesize 512" \
  -c "imgmount D /path/to/JF3PLATINUM.iso -t iso" \
  -c "C:" \
  -c "JF3.EXE"
```

### Option B: DOSBox-X (Glide Pass-Through → `glide-ng`)

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  dosbox-x -conf /path/to/tools/glide-dosbox/configs/dosbox-x.conf -conf ./dosbox-override.conf -nopromptfolder \
  -c "mount C /path/to/jf3/game -freesize 512" \
  -c "imgmount D /path/to/JF3PLATINUM.iso -t iso" \
  -c "C:" \
  -c "JF3.EXE"
```

### Option C: CPU Software Fallback (`glide-ng.software.ini`)

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.software.ini \
  dosbox -conf /path/to/tools/glide-dosbox/configs/dosbox-svn.conf -conf ./dosbox-override.conf \
  -c "mount C /path/to/jf3/game -freesize 512" \
  -c "imgmount D /path/to/JF3PLATINUM.iso -t iso" \
  -c "C:" \
  -c "JF3.EXE"
```

### Reference Comparison: DOSBox-X Software Voodoo (No `glide-ng`)

```ini
# dosbox-x-sw.conf
[dosbox]
memsize = 32

[cpu]
cycles = max

[voodoo]
voodoo_card = software
glide = false
```

Replace the pass-through `GLIDE2X.OVL` with a real SST-1 **Glide 2.43** `GLIDE2X.OVL`.

---

## Visual Progression Gallery

All captures below show *JetFighter III: Platinum* (`Update 3`, Free Flight over the Andes) under patched DOSBox-SVN at `640×480` (software `320×200` upscaled for comparison):

| | |
| :---: | :---: |
| ![Carrier Operations Room](./screenshots/01_carrier_ops.webp)<br>**1. USS *Constellation* Operations (`JF3.EXE`)**<br>Interactive deck navigation hub leading to pilot roster, tactical radar screens, briefings, and Free Flight mission launcher (`O` → `F`). | ![Cockpit Software](./screenshots/02_cockpit_software.webp)<br>**2. Native DOS Software (`JF3X.EXE`, `320×200` VGA)**<br>Forward F/A-22N HUD view using the built-in CPU renderer: coarse unfiltered terrain blocks, flat haze sky band, and jagged HUD characters. |
| ![Cockpit 3dfx Vulkan](./screenshots/03_cockpit_3dfx_vk.webp)<br>**3. 3dfx Glide (`Vulkan 4× MSAA`, `640×480`)**<br>Clean slate-blue sky dome, wispy overcast `ALPHA_8` cloud strata, bilinear-filtered snow-capped Andes peaks, smooth distant fog band, and anti-aliased HUD glass. | ![Cockpit 3dfx OpenGL ES](./screenshots/04_cockpit_3dfx_gl.webp)<br>**4. 3dfx Glide (`OpenGL ES 1×`, `640×480`)**<br>Full glass cockpit frame showcasing both illuminated lower multifunction displays (`FLIGHT INFO` and `NAVIGATION INFO`), central radar ring, and UFC keypad buttons. |
| ![Andes HUD-Only 3dfx](./screenshots/05_andes_3dfx_hud.webp)<br>**5. HUD-Only Panoramic View (`P` · `Vulkan 1×`)**<br>Cockpit framing toggled off (`P`), exposing uninterrupted terrain shading across forested valleys, snow peaks, and the semi-transparent cloud deck. | ![Rear Tail View 3dfx](./screenshots/06_tail_3dfx_vk.webp)<br>**6. Rear Stabilizer Look-Back (`F4` · `Vulkan 1×`)**<br>Over-the-shoulder look-back over the starboard canted vertical tail fin and translucent wing plane against the alpine horizon. |

---

## Visual Quality & Performance Tuning

### Recommended Settings & Backends
* **`glide-ng.hq.ini` (`4× MSAA`, `no_dither_sub = true`) is clean and recommended:** Unlike Build Engine 3dfx titles, `JF3X.EXE` draws full 3D polygons cleanly with zero MSAA halo artifacts across the sky dome, translucent cloud planes, green HUD vector ladder, and radar rings. Enabling **`msaa = 4`** on Vulkan (or **`aa = ssaa`** on the CPU Software backend) smooths the angled HUD combiner struts, aircraft tail geometry, and horizon seams.
* **Gamma calibration:** Linear **`gamma = 1.0`** preserves natural overcast cloud contrast and bright green HUD legibility; avoid high SST-1 gamma overrides (`1.7`) which wash out the snow-capped Andes slopes.
* **Software `1×` horizon line:** Under `software` backend `1×` (`aa = none`), a thin horizontal edge pixel seam can occasionally appear along the distant left/right horizon edge when pitching; enabling **`aa = ssaa`** (`2×2` supersampling) or running Vulkan / OpenGL ES eliminates it.

### Performance Notes
* **Direct 3D sim fast-start:** Launching a sortie from `JF3.EXE` saves mission parameters to **`JF3X10.DAT`**. While a valid `JF3X10.DAT` exists in the game folder, executing **`JF3X.EXE`** directly (`./run.sh --variant=quick` with [`game.sh`](./game.sh)) skips the 2D deck menus and jumps straight into the previous sortie; running `JF3X.EXE` before `JF3X10.DAT` exists aborts with `MISSION FILE NOT FOUND / MISSION INITIALIZATION ERROR`.
* **CD-ROM image conversion:** If starting from an Alcohol 120% `.mdf`/`.mds` disc image (`JF3PLATINUM.mdf`), convert track 1 to standard ISO (`mdf2iso JF3PLATINUM.mdf JF3PLATINUM.iso`) before mounting with DOSBox `imgmount`.

---

## Quirks, Known Issues & Controls

### Installation & Engine Notes
* **First-boot welcome emails:** After creating a pilot in the Roster (`JF3.EXE`), press **`Esc`** to dismiss each of the two welcome emails from Commander Davenport and Commander Holden Kohl before entering the carrier corridor.
* **Audio initialization:** Use **`INSTALL.EXE`** → **`3 - SETUP SOUNDS`** and **`4 - SETUP MUSIC`** to pick **`Sound Blaster 16`** matching DOSBox's `SET BLASTER=A220 I7 D1 H5 T6` defaults.
* **Wheel brakes engaged on takeoff:** Update 3 enables wheel brakes automatically when starting on the carrier deck or runway — press **`B`** to release brakes before applying throttle.
* **Startup splash:** Uncomment `no_splash = true` in `glide-ng.ini` (or pass `FX_GLIDE_NO_SPLASH=1` / `GLIDE_NG_NO_SPLASH=1`) to skip the one-shot startup splash animation.

### Useful Controls

| Key | Action |
| :--- | :--- |
| **`O` / `F`** *(in `JF3.EXE`)* | Jump to Operations room / open Free Flight screen |
| **`Esc`** *(in `JF3.EXE`)* | Dismiss welcome emails / back out of console screen |
| **`F1` / `F2` / `F3` / `F4`** | Cockpit forward / look right / look left / look rear tail |
| **`F5` / `F7` / `F8`** | Tactical view / zoom right MFD / zoom lower center MFD |
| **`P`** | Toggle cockpit frame on/off (HUD-only view) |
| **`B` / `G` / `Shift+G`** | Toggle wheel brakes / landing gear |
| **`+` / `-` or `0`–`9`** | Throttle control |
| **Arrow keys** | Pitch / roll flight controls |
| **`Esc` / `Q`** | Exit sortie / confirm return to carrier |
