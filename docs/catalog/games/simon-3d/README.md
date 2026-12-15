# Simon the Sorcerer 3D (2002 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 2002 |
| **Platform(s)** | `Win32 / Wine (Simon3D.exe → glide2x.dll)` |
| **Glide API & Version** | **Glide 2.x** (`2.61` on Voodoo3) |
| **Glide Resolution(s)** | **`640×480` · `800×600` · `1024×768`** *(configured in `SimonSetup.exe` / `settings.txt`)* |
| **Frame Pacing** | `60 FPS` *(VSync-paced; `vsync = true`)* |
| **Recommended Card Profile** | **`Voodoo3` (default)** *(single-chip `1024×768` + multitexture + trilinear)* |
| **Verified Backends** | Vulkan · OpenGL ES 3.2 (WGL 3.3 Core) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo3`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Headfirst Productions and Adventure Soft's 2002 3D point-and-click adventure *Simon the Sorcerer 3D* runs on the **NetImmerse** engine with a native **3dfx Glide 2.x** renderer (`Simon3D.exe` loading `glide2x.dll`), supporting trilinear filtering, dual-TMU multitexture effects, and `1024×768` output on `Voodoo3`, alongside Miles Sound System MP3 music and speech.

Under `glide-ng`, **all three backends** — Vulkan (`1×` and `4× MSAA`), OpenGL ES / OpenGL 3.3 Core, and CPU Software — render cleanly at `1024×768` with crisp stone temple textures, smooth lightmapped gradients, night skyboxes, and full Miles Sound System audio.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`Simon3D.exe -snafu`** *(patched v2)* | **Glide 2.x (`glide2x.dll`)** | **Yes (Recommended)** | Native NetImmerse Glide 2.x path (`640×480` / `800×600` / `1024×768`, trilinear + multitexture). Requires `-snafu` on the command line. |
| `Simon3D.exe -snafu` *(DirectDraw HAL)* | Direct3D 7 | N/A | Optional comparison via `./run.sh --variant=d3d` (`1024×768×32`). |
| `SimonSetup.exe` | Win32 setup | N/A | Configures Display Driver (`Glide` / `DirectDraw HAL`), resolution, trilinear filtering, dithering, multitexture, sound, and controls in `settings.txt` (`./run.sh setup`). |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/simon-3d && cd ~/Games/simon-3d
glide-wine init --catalog=simon-3d \
  --game-media-dir="/path/to/Simon the Sorcerer 3D"

./run.sh install   # Unattended: extracts Disc 1 + Disc 2, Miles Redist/win32 (Mp3dec.asi), and patched Simon3D.exe
./run.sh setup     # Select Glide, 1024 * 768 * 16, Tri Linear Filtering, and Multitexture Effects
./run.sh           # Mounts Disc 1 via CDEmu and launches Simon3D.exe -snafu (Vulkan, Voodoo3, 1024x768)
```

Optional overrides:

```bash
./run.sh --preset=hq       # Vulkan 4x MSAA + Linear + no_dither_sub (1024x768)
./run.sh --gl              # OpenGL ES / OpenGL 3.3 Core backend
./run.sh --sw              # CPU Software Reference (AVX2 / AVX-512)
./run.sh --variant=d3d     # Native Direct3D comparison (1024x768x32)
```

### Manual Windows / Wine Setup

1. Extract the game folders from Disc 1 (`Data/`, `Faces/`, `Fades/`, `Icons/`, `Music/`, `Mss32.dll`, `Qmixmss.dll`, `SimonSetup.exe`, `Sound1.wav`–`Sound3.wav`) and Disc 2 (`Data/`, `Faces/`, `Fades/`, `Icons/`, `Music/`, `SFX/`, `Voice/`, and **`Redist/win32/`** for `Mp3dec.asi` and Miles `.m3d`/`.flt` plugins) into `C:\Games\Simon3D\`, then place the patched `Simon3D.exe` from `Simon_the_Sorcerer_3D_patch.rar` in the same folder.
2. Keep Disc 1 mounted on `D:` (register `HKLM\Software\Wine\Drives` `"d:"="cdrom"` under Wine).
3. Copy `glide-ng`'s `glide2x.dll` and [`glide-ng.ini`](./glide-ng.ini) from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into `C:\Games\Simon3D\`.
4. Run `SimonSetup.exe` once to select **Glide** @ `1024 * 768 * 16`, then launch `Simon3D.exe -snafu`.

---

## Visual Progression Gallery

| Vulkan (`1024×768`) — Temple Steps | Vulkan HQ (`4× MSAA`) — Temple Steps |
| :---: | :---: |
| ![Vulkan Temple](./screenshots/temple_vk.jpg) | ![Vulkan HQ Temple](./screenshots/temple_hq.jpg) |

| OpenGL ES (`1024×768`) — Temple Steps | Software (`1024×768`) — Temple Ascent |
| :---: | :---: |
| ![OpenGL ES Temple](./screenshots/temple_gl.jpg) | ![Software Temple](./screenshots/temple_sw.jpg) |

| Direct3D Comparison (`1024×768×32`) — Sordid's Tower |
| :---: |
| ![Direct3D Tower](./screenshots/tower_d3d.jpg) |

---

## Visual Quality & Performance Tuning

* **`card_model = Voodoo3` (default):** NetImmerse explicitly probes for `3dfx Voodoo3` (`2.61`) to expose single-chip `1024×768` with trilinear filtering and multitexture effects cleanly.
* **Anti-Aliasing (`msaa = 4`, `glide-ng.hq.ini`):** Smooths temple stonework edges, foliage, and character silhouettes cleanly at `1024×768`.
* **Color & Gamma (`no_dither_sub = true`):** Eliminates 16-bit skybox and shadow banding; the game sets `grGammaCorrectionValue(1.32)` automatically at startup.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **`"Please run Simon3D from the Start menu."`:** `Simon3D.exe` checks for the `-snafu` command-line flag (set by the Start Menu shortcut) and aborts if omitted. Always launch as `Simon3D.exe -snafu` (handled automatically by [`game.sh`](./game.sh)).
* **No music or sound effects:** *Simon 3D*'s `Music/` and `SFX/` assets are `.mp3` files decoded by Miles Sound System (`Mss32.dll`), which requires **`Mp3dec.asi`** (and the `.m3d`/`.flt` plugins) from Disc 2's `Redist/win32/` in the game directory (extracted automatically by `./run.sh install`).
* **Switching between Glide and Direct3D:** `settings.txt` stores the display driver on line 1 (`Glide` vs. `DirectDraw HAL`) and resolution on line 2. [`game.sh`](./game.sh)'s `pre_run()` hook updates both lines automatically per variant (`--variant=d3d` vs. default Glide).

### Useful Controls
* `Arrow Keys` / `WASD` — Move Simon
* `Enter` / `Space` — Interact / Talk / Pick up
* `Tab` — Inventory
* `Esc` — Options / Save / Load menu
