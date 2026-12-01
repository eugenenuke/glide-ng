# <Game Title> (<Year> — 3dfx DOS)

| Field | Value |
| :--- | :--- |
| **Category** | Commercial Game |
| **Year** | `<Year>` *(optional 3dfx patch year)* |
| **Platform(s)** | `DOS/32 (GLIDE2X.OVL via DOSBox Glide pass-through)` |
| **Glide API & Version** | Glide 2.x (`2.56` on Voodoo2 / `2.48` on Voodoo Graphics) |
| **Glide Resolution(s)** | `<e.g., Fixed 640×480 only — or 640×480 / 800×600 (in-game / key)>` |
| **Frame Pacing** | `<e.g., 30 FPS (internal engine cap) — or Uncapped (max_fps = 60 recommended)>` |
| **Recommended Card Profile** | `Voodoo2` (default) · `VoodooGraphics` (`2.48`) |
| **Verified Backends** | Vulkan · OpenGL ES · Software (AVX2 / AVX-512 / Scalar) |
| **Preset File(s)** | [`glide-ng.ini`](./glide-ng.ini) · [`glide-ng.hq.ini`](./glide-ng.hq.ini) · [`glide-ng.voodoo1.ini`](./glide-ng.voodoo1.ini) · [`glide-ng.software.ini`](./glide-ng.software.ini) |
| **Helper File(s)** | [`game.sh`](./game.sh) (DOSBox Launcher) · [`dosbox-override.conf`](./dosbox-override.conf) *(omit if none)* |
| **Status** | Verified |

---

## Overview

<1–2 concise paragraphs describing the title, its 3dfx DOS Glide 2.x executable, visual improvements over DOS software rendering, and notable Glide API / hardware-rendering characteristics.>

---

## Editions, Patches & Executables

<Brief note on required official/fan patch and release runtime bundle `dos/GLIDE2X.OVL`.>

| Executable / Patch | Renderer | Works with `glide-ng`? | Technical Notes |
| :--- | :--- | :---: | :--- |
| **`<3DFX_EXE>`** *(<version>)* | Glide 2.x (`GLIDE2X.OVL`) | **Yes (Recommended)** | <Key capabilities, memory/CD requirements, and flags.> |
| **`<SW_EXE>`** *(Stock DOS)* | DOS VGA / VESA Software | No *(Comparison baseline)* | <Brief baseline contrast.> |

---

## Setup & Launch

Obtain `dos/GLIDE2X.OVL` and `linux-x86_64/libglide2x.so` from the `glide-ng-<version>-runtime` release bundle (or build from source — see [Building & Installing](../../../user-guide/building-and-installing.md)).

### Turnkey Launch (`glide-dosbox`) *(Recommended)*

```bash
glide-dosbox init --catalog=<slug> --cdimg=/path/to/disc.cue
./run.sh install
./run.sh setup
./run.sh            # Vulkan default (--preset=hq | --gl | --sw | --preset=voodoo1)
```

Uses the shared base configs in [`tools/glide-dosbox/configs/`](../../../../tools/glide-dosbox/configs/) paired with this title's [`game.sh`](./game.sh) *(and [`dosbox-override.conf`](./dosbox-override.conf) when present)*. See the [DOSBox Glide Launcher Guide](../../../user-guide/dosbox-launcher.md) for setup details.

### Manual DOSBox-SVN / DOSBox-X

Use [`tools/glide-dosbox/configs/dosbox-svn.conf`](../../../../tools/glide-dosbox/configs/dosbox-svn.conf) (recommended) or [`tools/glide-dosbox/configs/dosbox-x.conf`](../../../../tools/glide-dosbox/configs/dosbox-x.conf) as the base config, copy `dos/GLIDE2X.OVL` from the `glide-ng` runtime bundle into the game directory (or onto DOS `PATH`), and apply only the game-specific overrides below *(or pass `-conf dosbox-override.conf`)*:

```ini
# Game-specific DOSBox delta (omit if base config defaults suffice)
[dosbox]
memsize = 32
```

```bash
GLIDE_NG_CONFIG=/path/to/glide-ng.ini \
  dosbox -conf /path/to/dosbox-svn.conf -conf /path/to/dosbox-override.conf \
  -c "mount C /path/to/<GameDir>" \
  -c "imgmount D /path/to/disc.cue -t iso" \
  -c "C:" -c "<3DFX_EXE>"
```

*(If `libglide2x.so` is not installed system-wide, prepend `LD_LIBRARY_PATH=/path/to/glide-ng-runtime/linux-x86_64`.)*

---

## Visual Progression Gallery

<2-column Markdown table comparing DOS software baseline, `glide-ng` Vulkan `1×`, `4× MSAA` HQ, OpenGL ES, and CPU Software captures stored in `./screenshots/`.>

---

## Visual Quality & Performance Tuning

<Concise notes on `msaa`, `presentation_filter`, `no_dither_sub`, `gamma`, and `max_fps` behavior for this title.>

---

## Quirks, Known Issues & Controls

### Quirks & Fixes
* **<Quirk>**: <Cause and verified fix.>

### Useful Controls
* `<Key>` — <Action>
