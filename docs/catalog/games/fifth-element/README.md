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

Under `glide-ng`, **all three backends** — Vulkan (`1×` and `4× MSAA`), OpenGL ES / OpenGL 3.3 Core, and CPU Software — run with **zero warnings and zero critical errors** (0.45–1.46 ms average wrapper CPU), reproducing the iconic Multipass menu, Korben's flying taxi rooftops, alpha-blended railings, translucent HUD gauges, force-field glow, and character drop shadows cleanly at `640×480`.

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
| ![Vulkan Multipass](./gallery/multipass_vk.jpg) | ![Vulkan Rooftop](./gallery/rooftop_vk.jpg) |

| Vulkan HQ (`4× MSAA`) — Korben Rooftop & Taxi | OpenGL ES (`640×480`) — Korben Rooftop & Taxi |
| :---: | :---: |
| ![Vulkan HQ Rooftop](./gallery/rooftop_hq.jpg) | ![OpenGL ES Rooftop](./gallery/rooftop_gl.jpg) |

| Software (`640×480`) — Korben Rooftop & Taxi |
| :---: |
| ![Software Rooftop](./gallery/rooftop_sw.jpg) |

---

## Visual Quality & Performance Tuning

| Preset / Backend | Target Use | Notes |
| :--- | :--- | :--- |
| **`glide-ng.ini` (Vulkan, `Voodoo2`)** | Default `640×480` play | `0 CRIT / 0 WARN`, 1.46 ms avg wrapper CPU, 8 PSO builds, crisp alpha-blended railings and HUD. |
| **`glide-ng.hq.ini` (Vulkan, `4× MSAA` + Linear)** | High-quality GPU play | `0 CRIT / 0 WARN`, 1.07 ms avg wrapper CPU; smooths rooftop railing geometry with `4× MSAA` and `no_dither_sub = true`. |
| **OpenGL ES / WGL 3.3 Core (`--gl`)** | Secondary GPU backend | `0 CRIT / 0 WARN`, 0.45 ms avg wrapper CPU; pixel-identical to Vulkan. |
| **`glide-ng.software.ini` (CPU Software)** | Pixel-exact reference | `0 CRIT / 0 WARN`, 1.35 ms avg wrapper CPU; pixel-identical to Vulkan and OpenGL ES. |

---

## Verified Test Matrix (`v0.9.5+`)

| Backend | Preset | Frames | Wrapper CPU Avg | CRIT / WARN | Visual Result |
| :--- | :--- | ---: | ---: | :---: | :--- |
| **Vulkan 1.1** | `1×` (`--vk`) | 2,741 | 1.46 ms | `0 / 0` | Clean — zero artifacts |
| **Vulkan 1.1 HQ** | `4× MSAA` (`--preset=hq`) | 1,479 | 1.07 ms | `0 / 0` | Clean — smooth railings & shadows |
| **OpenGL ES / WGL** | `1×` (`--gl`) | 1,327 | 0.45 ms | `0 / 0` | Clean — matches Vulkan |
| **CPU Software** | `1×` (`--sw`) | 1,415 | 1.35 ms | `0 / 0` | Clean — matches Vulkan & GLES |
