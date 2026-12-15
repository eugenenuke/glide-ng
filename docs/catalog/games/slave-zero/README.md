# Slave Zero (1999 — Win32 3dfx Glide 3.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1999 |
| **Platform(s)** | `Win32 / Wine (3dfx.dll → glide3x.dll)` |
| **Glide API & Version** | **Glide 3.x** (`3.10` on Voodoo3) |
| **Glide Resolution(s)** | `640×480` · `800×600` · `1024×768` · **`1280×1024`** · `1600×1200` *(selectable via `szHardware.ini` / `--variant=640\|800\|1024\|1280\|1600`)* |
| **Frame Pacing** | `60 FPS` (`max_fps = 60`) |
| **Recommended Card Profile** | `Voodoo3` (16 MB TMU RAM, supports up to `1600×1200`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) · [`patches/cli-sti-fix.json`](./patches/cli-sti-fix.json) |
| **Status** | Verified |

---

## Overview

Accolade and Infogrames North America's 1999 third-person mecha action shooter *Slave Zero* runs on the Ecstasy Engine with a pluggable **3dfx Glide 3.x** renderer (`3dfx.dll` → `glide3x.dll`) alongside Direct3D (`d3d.dll`). Its towering cyberpunk Megacity S1-9 skyline, glowing neon billboards, multi-textured mecha armor, dynamic fog, and real-time in-engine cutscenes showcase late-era Glide 3.x rendering at high resolutions (`1280×1024` and `1600×1200`).

Under `glide-ng` with the `Voodoo3` profile and the SHA-256-verified Ring-3 `cli`/`sti` compatibility patch ([`patches/cli-sti-fix.json`](./patches/cli-sti-fix.json)), GOG v5.7 *Slave Zero* runs with **zero warnings and zero critical errors** across Vulkan, Vulkan HQ (`4× MSAA`), OpenGL 3.3 Core (WGL), and CPU Software — sustaining locked `60.0 FPS` on both GPU backends at `1280×1024` with full visual parity across city skylines, neon signs, mecha models, W-buffer decals, and HUD.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`SlaveZero.exe` (GOG v5.7) + `3dfx.dll`** | **Glide 3.x (`glide3x.dll`)** | **Yes (Recommended)** | Requires [`patches/cli-sti-fix.json`](./patches/cli-sti-fix.json) (NOPs Ring-3 `cli`/`sti` around RDTSC calibration; applied automatically during `./run.sh install`). Bundled nGlide DLLs are stripped on install. |
| `SlaveZero.exe` + `d3d.dll` | Direct3D 6/7 | N/A | Selectable via `./run.sh --variant=d3d` (generates a matching `szHardware.ini` entry and uses `--d3d=d7vk` when installed, or WineD3D otherwise). |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/slave-zero && cd ~/Games/slave-zero
glide-wine init --catalog=slave-zero \
  --game-media-dir="/path/to/Slave Zero"

./run.sh install   # Unattended: unpacks GOG v5.7, strips bundled nGlide, applies cli-sti-fix.json
./run.sh           # Launches Slave Zero at 1280x1024 Glide 3.x (Vulkan, Voodoo3)
```

Optional overrides:

```bash
./run.sh --preset=hq       # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl              # OpenGL 3.3 Core (WGL)
./run.sh --sw              # CPU Software Reference
./run.sh --variant=1600    # Run at 1600x1200 Glide 3.x
./run.sh --variant=d3d     # Native Direct3D comparison (uses d7vk when configured)
```

### Manual Windows / Wine Setup

1. Install the GOG v5.7 release into `C:\Games\SlaveZero\` and remove the bundled `glide.dll`, `glide2x.dll`, `glide3x.dll`, and `3DfxSpl*.dll` files.
2. Apply [`patches/cli-sti-fix.json`](./patches/cli-sti-fix.json) to `SlaveZero.exe` via `python3 scripts/apply_catalog_patch.py apply docs/catalog/games/slave-zero/patches/cli-sti-fix.json C:\Games\SlaveZero\SlaveZero.exe`.
3. Ensure `szOptions.ini` points `Renderer DLL=C:\Games\SlaveZero\3dfx.dll`, `Display Mode Wanted=0`, `Use 3Deep=0`, and `Handle Alt-Tab=0`, with `szHardware.ini` defining `[Display 0]` for `3dfx.dll`.
4. Copy `win32/glide3x.dll` from the `glide-ng` release archive and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\SlaveZero\`.
5. Under Wine, set `WINEDLLOVERRIDES="glide3x=n"` and launch `SlaveZero.exe`.

---

## Visual Progression Gallery

| Vulkan `1×` (`glide-ng.ini`, Megacity S1-9) | Vulkan HQ (`4× MSAA`, Linear) |
| :---: | :---: |
| ![Slave Zero Vulkan 1x Megacity](./screenshots/megacity_vk.jpg) | ![Slave Zero Vulkan HQ Megacity](./screenshots/megacity_hq.jpg) |
| **OpenGL 3.3 Core (WGL, Street Patrol)** | **CPU Software Reference (`glide-ng --sw`)** |
| ![Slave Zero OpenGL 3.3 Core Street](./screenshots/street_gl.jpg) | ![Slave Zero glide-ng Software Megacity](./screenshots/megacity_sw.jpg) |
| **Rebel Command Bridge (`Vulkan 1×`)** | **Mission 1 Drop (`CPU Software`)** |
| ![Slave Zero Vulkan Command Bridge](./screenshots/bridge_vk.jpg) | ![Slave Zero Software Mission 1](./screenshots/mission1_sw.jpg) |
| **Native Direct3D (`--variant=d3d`, `d7vk`)** | **Native Direct3D Command Bridge (`d7vk`)** |
| ![Slave Zero Direct3D Factory](./screenshots/factory_d3d.jpg) | ![Slave Zero Direct3D Command Bridge](./screenshots/bridge_d3d.jpg) |

---

## Visual Quality & Performance Tuning

- **Default (`glide-ng.ini`, Voodoo3):** Locked `60.0 FPS` at `1280×1024` with zero LFB reads/writes across Vulkan and OpenGL 3.3 Core (WGL). Uses `win32_overlay = false` so `SlaveZero.exe` binds directly to its own `HWND`.
- **High Quality (`glide-ng.hq.ini`):** Enables `4× MSAA`, linear presentation filtering, and `no_dither_sub = true` while maintaining locked `60.0 FPS` at `1280×1024`.
- **CPU Software (`glide-ng.software.ini`):** Full-resolution `1280×1024` Software rendering matches GPU output pixel-for-pixel; drop to `--variant=800` or `--variant=640` if higher Software frame rates are desired.

---

## Quirks, Known Issues & Controls

- **Ring-3 `cli`/`sti` Fault on Wine / Modern Windows:** GOG v5.7 `SlaveZero.exe` executes `cli`/`sti` around its 100 ms RDTSC calibration loop, throwing `EXCEPTION_PRIV_INSTRUCTION` under NT/Wine. [`patches/cli-sti-fix.json`](./patches/cli-sti-fix.json) NOPs both instructions (`0x1cc49` and `0x1cc81`) and is applied automatically during `./run.sh install`.
- **Single-Entry `szHardware.ini` Switching:** GOG's `szHardware.ini` only defines `[Display 0]` for `3dfx.dll`. `game.sh` regenerates `szHardware.ini` cleanly in `pre_run()` when switching between Glide resolution variants (`--variant=640|800|1024|1280|1600`) and Direct3D (`--variant=d3d`).
- **Focus Pause (`Handle Alt-Tab=0` & `win32_overlay = false`):** `SlaveZero.exe` pauses rendering whenever its `HWND` loses focus. Setting `Handle Alt-Tab=0` in `szOptions.ini` and `win32_overlay = false` in `glide-ng.ini` keeps focus bound cleanly to the game window.
- **Controls:** `W`/`A`/`S`/`D` move/strafe, `Mouse` aim/fire (`LMB`/`RMB`), `E` jump, `R` super jump, `C` switch weapon, `Ctrl` pickup, `Q` roar, `F` stomp, `Esc` skip intro / pause menu.

