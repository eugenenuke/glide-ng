# The Fifth Element (1998 — Win32 3dfx Glide 2.x)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | 1998 |
| **Platform(s)** | `Win32 / Wine (PC.EXE → GLIDE2X.DLL)` |
| **Glide API & Version** | **Glide 2.x** (`2.56` on Voodoo2) |
| **Glide Resolution(s)** | **`640×480`** *(only Glide resolution exposed by `PC.EXE` / `3DSetup.exe`)* |
| **Frame Pacing** | `~37–60 FPS` *(internal engine pacing; `max_fps = 60`)* |
| **Recommended Card Profile** | `Voodoo2` |
| **Verified Backends** | Vulkan · OpenGL ES 3.2 (WGL 3.3 Core) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) (`Voodoo2`, `1×`) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) (`4× MSAA` + Linear) · [`glide-ng.software.ini`](./glide-ng.software.ini) (CPU Software) |
| **Helper File(s)** | [`game.sh`](./game.sh) |
| **Status** | Verified |

---

## Overview

Kalisto Entertainment and Activision's 1998 third-person action-adventure *The Fifth Element* (built on Kalisto's *Nightmare Creatures* engine) lets players alternate between Korben Dallas and Leeloo across 16 movie-inspired levels, with Redbook CD-Audio music and a native **3dfx Glide 2.x** path (`PC.EXE` dynamically loading `GLIDE2X.DLL`).

Under `glide-ng`, **all three backends** — Vulkan (`1×` and `4× MSAA`), OpenGL ES / OpenGL 3.3 Core, and CPU Software — reproduce the iconic Multipass menu, Korben's flying taxi rooftops, alpha-blended railings, translucent HUD gauges, force-field glow, and character drop shadows cleanly at `640×480`.

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`PC.EXE`** *(with `Fifth_Element_Fix.rar`)* | **Glide 2.x (`GLIDE2X.DLL`)** | **Yes (Recommended)** | Compatibility-patched `PC.EXE` (808,960 B) fixes NT/XP+ stability while preserving native Glide 2.x. Only `640×480` is supported in Glide mode (`pc800_16.BMP` on disc is unused by the 3dfx path). |
| `PC.EXE -D3D` | Direct3D 5 | N/A | Optional comparison via `./run.sh --variant=d3d`; fails to initialize under `d7vk` on Wine. |
| `3DSetup.exe` | Win32 MFC setup | N/A | Configures `HKLM\Software\UbiSoft\5 Element\HAL` and `VideoMode` (`./run.sh setup`). |

---

## Setup & Launch

### Recommended: `glide-wine` Launcher

See [Win32 / Wine Launcher (`glide-wine`)](../../../user-guide/wine-launcher.md) for one-time host setup.

```bash
mkdir -p ~/Games/fifth-element && cd ~/Games/fifth-element
glide-wine init --catalog=fifth-element \
  --game-media-dir="/path/to/Fifth Element"

./run.sh install   # Unattended: extracts loose CD payload from .nrg, applies Fifth_Element_Fix.rar, seeds registry
./run.sh setup     # Optional: verify 3Dfx selection in 3DSetup.exe
./run.sh           # Mounts The Fifth Element.nrg via CDEmu and launches PC.EXE at 640x480 (Vulkan, Voodoo2)
```

Optional overrides:

```bash
./run.sh --preset=hq    # Vulkan 4x MSAA + Linear + no_dither_sub
./run.sh --gl           # OpenGL ES / OpenGL 3.3 Core backend
./run.sh --sw           # CPU Software Reference (AVX2 / AVX-512)
```

### Manual Windows / Wine Setup

1. Copy the loose game files and folders (`PC.EXE`, `3DSetup.exe`, `Game.ini`, `INTRO/`, `MAP0/`–`MAP5/`, `MENU/`, `MOVIES/`, `WAV/`) from the retail CD into `C:\Games\FifthElement\` (the InstallShield `data1.cab` is empty).
2. Apply `Fifth_Element_Fix.rar` (`PC.EXE`) for modern Windows / Wine compatibility.
3. Keep the retail CD (or mixed-mode Nero `.nrg` image via CDEmu) mounted for Redbook CD-Audio music.
4. Copy `glide-ng`'s `glide2x.dll` and [`glide-ng.ini`](./glide-ng.ini) into `C:\Games\FifthElement\`, run `3DSetup.exe` once to select 3dfx (`640×480`), and launch `PC.EXE`.

---

## Visual Progression Gallery

| Vulkan (`640×480`) — Multipass Menu (Ruby Rhod) | Vulkan (`640×480`) — Korben Rooftop & Taxi |
| :---: | :---: |
| ![Vulkan Multipass](./screenshots/multipass_vk.jpg) | ![Vulkan Rooftop](./screenshots/rooftop_vk.jpg) |

| Vulkan HQ (`4× MSAA`) — Korben Rooftop & Taxi | OpenGL ES (`640×480`) — Korben Rooftop & Taxi |
| :---: | :---: |
| ![Vulkan HQ Rooftop](./screenshots/rooftop_hq.jpg) | ![OpenGL ES Rooftop](./screenshots/rooftop_gl.jpg) |

| Software (`640×480`) — Korben Rooftop & Taxi |
| :---: |
| ![Software Rooftop](./screenshots/rooftop_sw.jpg) |

---

## Visual Quality & Performance Tuning

* **Fixed `640×480` Glide Output:** `PC.EXE` and `3DSetup.exe` expose `640×480` as the only Glide resolution; use `glide-ng`'s aspect-preserving presentation scaler (`presentation_filter = linear` in `glide-ng.hq.ini`) for smooth fullscreen upscaling.
* **Anti-Aliasing (`msaa = 4`, `glide-ng.hq.ini`):** Smooths rooftop railing silhouettes and thin geometric edges cleanly without breaking alpha-blended HUD overlays or character drop shadows.
* **Color & Frame Pacing (`no_dither_sub = true`, `max_fps = 60`):** Removes 16-bit gradient banding on skyboxes and force fields while keeping the engine's internal pacing steady.

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **Empty InstallShield `data1.cab` on retail CD:** Copy the loose files and folders (`PC.EXE`, `3DSetup.exe`, `Game.ini`, `INTRO/`, `MAP0/`–`MAP5/`, `MENU/`, `MOVIES/`, `WAV/`) directly from the CD (handled automatically by `./run.sh install`).
* **Modern Windows / Wine stability:** Apply `Fifth_Element_Fix.rar` (`PC.EXE`, 808,960 B) to fix NT/XP+ startup crashes while keeping native Glide 2.x support.
* **Redbook CD-Audio music:** Keep the mixed-mode `.nrg` image mounted via CDEmu so level music streams properly.

### Useful Controls
* `Arrow Keys` — Move Korben / Leeloo
* `Ctrl` / `Space` — Action / Jump
* `Esc` — Pause / Multipass menu
