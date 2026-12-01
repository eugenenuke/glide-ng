# <Game Title> (<Year> — Win32 3dfx Glide <2.11|2.x|3.x>)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | `<Year>` *(optional patch year)* |
| **Platform(s)** | `Win32 / Wine (<glide.dll|glide2x.dll|glide3x.dll>)` |
| **Glide API & Version** | **Glide <2.11|2.x|3.x>** (`<default version>` on `<default card>`) |
| **Glide Resolution(s)** | `<e.g., Fixed 640×480 only — or 640×480 / 800×600 / 1024×768 (how to change)>` |
| **Frame Pacing** | `<e.g., 30 FPS (internal engine cap) — or Uncapped (max_fps = 60 recommended)>` |
| **Recommended Card Profile** | `Voodoo2` (default) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL 3.3 Core (WGL) · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) · [`glide-ng.software.ini`](./glide-ng.software.ini) |
| **Helper File(s)** | [`patches/<name>.json`](./patches/<name>.json) *(omit row if none)* |
| **Status** | Verified |

---

## Overview

<1–2 concise paragraphs describing the title, its Win32 3dfx Glide executable/driver DLL, visual improvements over software/Direct3D/early OpenGL renderers, and notable Glide API characteristics.>

---

## Editions, Patches & Executables

| Executable / Renderer | Graphics API | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`<GAME_EXE>`** *(<version>)* | **Glide <2.11|2.x|3.x> (`<glide*.dll>`)** | **Yes (Recommended)** | <Key capabilities, patch notes, and flags.> |
| **`<ALT_EXE>`** | Direct3D / Software | No *(Comparison baseline)* | <Brief baseline contrast.> |

---

## Setup & Launch

Copy `win32/<glide*.dll>` from the `glide-ng-<version>-runtime.zip` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)) into the game directory next to `<GAME_EXE>`, and remove or back up any bundled stock `glide*.dll`.

### Prefix & Media Setup (Wine)

```bash
WINEPREFIX=/path/to/prefix wineboot -u
# Add only title-specific Wine registry / CD-ROM / patch commands here.
```

### Launch Presets (Vulkan / OpenGL WGL / Software)

```bash
# Default Vulkan 1x (or swap glide-ng.ini -> glide-ng.hq.ini for 4x MSAA + Linear)
WINEPREFIX=/path/to/prefix \
WINEDLLOVERRIDES="<glide|glide2x|glide3x>=n" \
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  wine explorer /desktop=<Title>,640x480 ./<GAME_EXE>

# OpenGL 3.3 Core (WGL): add GLIDE_NG_BACKEND=opengl_es
# CPU Software (AVX2 / AVX-512): swap glide-ng.ini -> glide-ng.software.ini
```

*(On native Windows, place `<glide*.dll>` and `glide-ng.ini` next to `<GAME_EXE>` and launch directly without `WINEDLLOVERRIDES`.)*

---

## Visual Progression Gallery

<2-column Markdown table comparing software/D3D/OpenGL baselines against `glide-ng` Vulkan `1×`, `4× MSAA` HQ, OpenGL WGL, and CPU Software captures stored in `./screenshots/`.>

---

## Visual Quality & Performance Tuning

<Concise notes on `msaa`, `presentation_filter`, `no_dither_sub`, `gamma`, and `max_fps` behavior for this title.>

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **<Quirk>**: <Cause and verified fix.>

### Useful Controls
* `<Key>` — <Action>
