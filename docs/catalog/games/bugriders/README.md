# BugRiders: The Race of Kings (1997 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1997 |
| **Platform(s)** | `Win32 / Wine (BIN/RIDERS.EXE → BIN/VOODOO.DLL → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** *(only Glide resolution exposed by `CONFIG.EXE` / `VOODOO.DLL`)* |
| **Frame Pacing** | `30 FPS` *(`max_fps = 30` recommended; PSX-port gameplay and timers run 2× fast at 60 FPS)* |
| **Recommended Card Profile** | `Voodoo2` |
| **Verified Backends** | Vulkan · OpenGL ES 3.2 (WGL 3.3 Core) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `1×`, `30 FPS`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

n-Space and GT Interactive's 1997 fantasy aerial insect racer *BugRiders: The Race of Kings* (ported from PlayStation) pairs 3D flight racing with Redbook CD-Audio music and a native **3dfx Glide 2.x** renderer (`BIN\VOODOO.DLL` loading `glide2x.dll`).

Under `glide-ng`, **all three backends** — Vulkan (`1×` and `4× MSAA`), OpenGL ES / OpenGL 3.3 Core, and CPU Software — render cleanly at `640×480` with crisp alpha-blended translucent insect wings, chromakeyed foliage, glowing time-bonus rings, and sharp HUD overlays.

> **Multi-Thread Setup Note:** `VOODOO.DLL` initializes Glide (`grSstWinOpen`, `grGammaCorrectionValue`, and an initial `grBufferClear`) on the setup thread before handing all subsequent rendering to a dedicated worker thread. `glide-ng` automatically releases its WGL/EGL context after pre-first-swap init calls so the OpenGL ES / WGL backend hands off cleanly without `ERROR_BUSY (170)`.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`BIN\RIDERS.EXE /P D:`** + `BIN\VOODOO.DLL` | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Native 3dfx Glide path (`640×480`). Requires `/P D:` (pointing at the mounted `BUGRIDERS95` CD-ROM) so `GetVolumeInformationA` verifies the `"BUGRIDE"` volume label. |
| `BIN\RIDERS.EXE /P D:` + `BIN\D3d.DLL` | Direct3D 5 | N/A | Optional comparison via `./run.sh --variant=d3d` (`320×240` up to `1024×768`). |
| `BIN\RIDERS.EXE /P D:` + `BIN\16bit.DLL` | Software (DirectDraw) | N/A | Optional comparison via `./run.sh --variant=soft` (`320×240` / `640×480`). |
| `CONFIG.EXE` | Win32 setup | N/A | Writes renderer (`Render DLL`, `Accelerator`), resolution (`Video_Rez`), audio, and controls under `HKLM\Software\n-Space\BugRiders` (`./run.sh setup`). |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/bugriders && cd ~/Games/bugriders
glide-wine init --catalog=bugriders \
  --game-media-dir="/path/to/BugRiders. The Race of Kings"

./run.sh install   # Unattended: extracts loose CD payload, registers D: as CD-ROM
./run.sh setup     # Optional: configure controls/audio in CONFIG.EXE
./run.sh           # Mounts game-brk.cue via CDEmu and launches BIN\RIDERS.EXE /P D: (Vulkan, Voodoo2, 30 FPS)
```

Optional overrides:

```bash
./run.sh --preset=hq       # Vulkan 4x MSAA + Linear + no_dither_sub (30 FPS)
./run.sh --gl              # OpenGL ES / OpenGL 3.3 Core backend
./run.sh --sw              # CPU Software Reference (AVX2 / AVX-512)
./run.sh --variant=d3d     # Native Direct3D comparison (1024x768)
./run.sh --variant=soft    # Native n-Space Software Renderer comparison (640x480)
```

### Manual Windows / Wine Setup

1. Mount the mixed-mode retail CD (`BUGRIDERS95` volume label) on `D:` (required both for the `"BUGRIDE"` disc check and Redbook CD-Audio tracks). Under Wine, register `HKLM\Software\Wine\Drives` `"d:"="cdrom"`.
2. Copy `BIN/`, `DATA/`, `MOVIE/`, `CONFIG.EXE`, `SPLASH.EXE`, `BUG.BMP`, and `README.TXT` from the CD into `C:\Games\BugRiders\`.
3. Copy `glide-ng`'s `glide2x.dll` and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\BugRiders\BIN\`.
4. Run `CONFIG.EXE` once to select **3Dfx Glide (`640×480`)**, then launch `BIN\RIDERS.EXE /P D:`.

---

## Visual Progression Gallery

| Vulkan (`640×480`) — Beach & Time Gate | Vulkan HQ (`4× MSAA`) — Forest & Wall |
| :---: | :---: |
| ![Vulkan Race](./screenshots/race_vk.jpg) | ![Vulkan HQ Race](./screenshots/race_hq.jpg) |

| OpenGL ES (`640×480`) — Forest & Castle | Software (`640×480`) — Forest & Time Gate |
| :---: | :---: |
| ![OpenGL ES Race](./screenshots/race_gl.jpg) | ![Software Race](./screenshots/race_sw.jpg) |

| Direct3D Comparison (`1024×768`) — Stone Arch |
| :---: |
| ![Direct3D Race](./screenshots/race_d3d.jpg) |

---

## Visual Quality & Performance Tuning

* **`max_fps = 30` (`vsync = false`):** *BugRiders* is a PlayStation port whose 3D gameplay, timers, and UI blink cadence were authored for 30 FPS (`VOODOO.DLL` calls `grBufferSwap(1)` without an internal 3D cap). Capping to `30 FPS` prevents 2× gameplay speed; level-load map screens still advance quickly on modern SSDs/CD images.
* **Anti-Aliasing (`msaa = 4`, `glide-ng.hq.ini`):** Smooths thin insect leg geometry and distant foliage silhouettes cleanly without alpha-test haloing.
* **Color & Filtering (`no_dither_sub = true`, `presentation_filter = linear`):** Eliminates 16-bit sky-gradient banding in the HQ preset while keeping HUD text crisp.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **`"NO DISC — Insert the BugRiders CD-ROM"`:** Without `/P D:`, `RIDERS.EXE` derives the disc drive letter from its own executable path (`C:\`) and checks `GetVolumeInformationA` against `"BUGRIDE"`. Pass `/P D:` with the `BUGRIDERS95` image mounted on `D:` and `HKLM\Software\Wine\Drives` `"d:"="cdrom"` registered in Wine.
* **Cross-thread Glide initialization:** `VOODOO.DLL` runs `grSstWinOpen`, `grGammaCorrectionValue`, and an initial `grBufferClear` on the setup thread before handing rendering to a dedicated worker thread; `glide-ng` releases its WGL/EGL context automatically before the first swap.
* **Switching between Glide and Direct3D/Software:** `CONFIG.EXE` persists `Render DLL`, `Accelerator`, and `Video_Rez` in `HKLM\Software\n-Space\BugRiders`. The `game.sh` `pre_run()` hook resets these keys automatically per variant (`--variant=d3d`, `--variant=soft`, or default Glide).

### Useful Controls
* `Arrow Keys` — Steer and pitch bug
* `Space` / `Left Ctrl` — Accelerate / Boost
* `Esc` — Pause menu / exit race
