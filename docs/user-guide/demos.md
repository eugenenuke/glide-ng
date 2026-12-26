# Showcase Demos — The Amber & Chrome Observatory

`glide-ng` ships **The Amber & Chrome Observatory**, a four-chapter portable pure-C99 demo anthology built to showcase and cross-validate 3dfx Glide 2.x, Glide 3.x, and VSA-100 (`Voodoo5`) hardware features across Vulkan, OpenGL ES / WGL 3.3 Core, and CPU Software backends, alongside five targeted single-feature micro-demos.

---

## 1. The Amber & Chrome Observatory Overview

Every chapter shares a unified procedural C99 framework (`demos/observatory/common/`) with zero external asset files: all geometry, mipmapped textures, palettes, NCC tables, compressed FXT1/DXT1/DXT3/DXT5 blocks, and 8×8 LFB telemetry HUDs are generated deterministically at startup.

| Chapter | Target | Glide ABI | Platforms | Scene Theme | Key 3dfx / VSA-100 APIs Exercised |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **I** | `obs_01_crucible` | Glide 2.x | Linux, Win32, DOS/32 | Subterranean Molten Crucible | Multi-pass `GR_FOG_ADD2` / `GR_FOG_MULT2` + `PREFOG_COLOR`, 1-TMU vs. 2-TMU live parity, 64-entry W-buffer fog (`guFogGenerateExp`), `grDepthBiasLevel` floor runes, chromakey iron grates, `P_8` animated molten palette (`grTexDownloadTable`), `YIQ_422` NCC reliefs (`grTexNCCTable`), `grGammaCorrectionValue` forge pulse, `LFB_WRITE_ONLY` HUD & oscilloscope |
| **II** | `obs_02_orrery` | Glide 2.x | Linux, Win32, DOS/32 | Brass & Chrome Clockwork Orrery | Dual-TMU `grTexDetailControl` detail texturing, planar mirror floor reflections, live `grClipWindow` bottom-right Telescope PiP, `GR_MIPMAP_NEAREST` / `lodBlend` trilinear mipmaps with `grTexLodBiasValue`, `GR_COMBINE_FACTOR_LOD_FRACTION`, `grHints(GR_HINT_STWHINT)`, `grConstantColorValue`, `LFB_READ_ONLY` solar occlusion probe + `LFB_WRITE_ONLY` orbital phase radar |
| **III** | `obs_03_tbuffer` | Glide 3.x / VSA-100 | Linux, Win32 | Escapement Pendulum & T-Buffer Lab | `grSstWinOpenExt(GR_PIXFMT_AA_4_ARGB_8888)` 4× Spatial AA, `grTBufferWriteMaskExt` hardware T-Buffer **Motion Blur**, **Depth of Field**, and **Soft Reflections** (`0x1`–`0x8` sub-buffers), `GR_TEXTURECLAMP_MIRROR_EXT` mirrored floor tiling, `grColorCombineExt` 2× optical sheen, `GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT` per-vertex `FOGCOORD` mist, `grDrawVertexArray` / `grCoordinateSpace(GR_CLIP_COORDS)` |
| **IV** | `obs_04_celestarium` | Glide 3.x / VSA-100 | Linux, Win32 | Grand Celestarium & Scrying Mirror | `grSstWinOpenExt` 4× FSAA with `grClipWindow` live 1× vs. 4× split-screen wipe, live `GR_BUFFER_TEXTUREBUFFER_EXT` (`grTextureBufferExt` / `grTextureAuxBufferExt`) render-to-texture scrying mirror, 8-bit hardware stencil shadow volumes (`grStencilFuncExt`, `grStencilOpExt`, `grStencilMaskExt`, Carmack's Reverse Z-fail), `grColorCombineExt` / `grAlphaBlendFunctionExt` 2× overbright & `SUB`/`REVSUB`, `grColorMaskExt`, `GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT`, and 6-monolith `TEXFMT` + `TEXUMA` gallery (`FXT1`, `DXT1`, `DXT3`, `DXT5`, `ARGB_8888`, `YUYV_422`) |

> [!NOTE]
> Chapters III and IV (`obs_03_tbuffer`, `obs_04_celestarium`) automatically default `GLIDE_NG_CARD_MODEL` to `Voodoo5` when unset so VSA-100 extensions (`AA_4`, T-Buffer, Stencil, `TEXTUREBUFFER`, `TEXFMT`) activate out of the box without manual environment configuration.

---

## 2. Building & Running

All four Observatory chapters build automatically alongside the wrapper libraries when configured with CMake (see [Building & Installing](building-and-installing.md) for prerequisites).

### Linux Native

```bash
# Build all four Observatory chapters
cmake --build build_release -j$(nproc) \
  --target obs_01_crucible obs_02_orrery obs_03_tbuffer obs_04_celestarium

# Run on Vulkan (default), OpenGL ES, or CPU Software
./build_release/bin/obs_01_crucible
GLIDE_NG_BACKEND=opengl_es ./build_release/bin/obs_02_orrery --res 800
GLIDE_NG_BACKEND=software  ./build_release/bin/obs_03_tbuffer --res 640
./build_release/bin/obs_04_celestarium --res 1024
```

When installed via FHS packaging (`glide-ng-tools`), demo binaries are placed under `/usr/libexec/glide-ng/demos/`.

### Windows / Wine (32-Bit MinGW-w64)

When `i686-w64-mingw32-g++` is available, `win32_tools` cross-compiles all four chapters into `build_release/win32/bin/obs_*.exe` linked against classic `MSVCRT.DLL` (`-march=i586`):

```bash
cmake --build build_release -j$(nproc) --target win32_tools

WINEDLLOVERRIDES="glide2x,glide3x=n" \
  WINEPATH="$(winepath -w "$PWD/build_release/win32/bin")" \
  wine build_release/win32/bin/obs_04_celestarium.exe --res 800
```

### DOS/32 CauseWay (`GLIDE2X.OVL` under DOSBox-X / DOSBox-SVN)

When Open Watcom v2 is detected, Chapters I and II build as 32-bit DOS/32 CauseWay executables (`build_release/dos/obs_01_crucible.exe` and `build_release/dos/obs_02_orrery.exe`) that load `GLIDE2X.OVL` dynamically:

```bash
cmake --build build_release -j$(nproc) --target dos_obs_01_crucible dos_obs_02_orrery

# Place build_release/dos/glide2x.ovl alongside the .exe and run in DOSBox with pass-through:
LD_LIBRARY_PATH="$PWD/build_release/lib:${LD_LIBRARY_PATH:-}" \
  dosbox-x -c "mount c $PWD/build_release/dos" -c "c:" -c "obs_01_crucible.exe --lowpoly"
```

---

## 3. Shared Command-Line Options

All four chapters accept the same deterministic CLI flags defined in `demos/observatory/common/obs_cli.h`:

| Flag | Description |
| :--- | :--- |
| `--res 640\|800\|1024\|1280` | Display resolution (`640×480`, `800×600`, `1024×768`, or `1280×1024`; default `640`). |
| `--frames N` | Exit cleanly after rendering `N` frames (useful for scripted snapshots and CI). |
| `--seconds S` | Exit cleanly after `S` elapsed seconds. |
| `--auto` | Run an automated deterministic camera and feature tour. |
| `--headless` | Non-interactive validation mode (also auto-enabled when `GLIDE_NG_HEADLESS=1`). |
| `--lowpoly` | Reduce procedural mesh subdivision for lower-power hosts or DOSBox CPU budgets. |
| `--help`, `-h` | Print usage and chapter-specific interactive controls, then exit. |

Example headless cross-backend validation run:

```bash
GLIDE_NG_HEADLESS=1 GLIDE_NG_BACKEND=software \
  ./build_release/bin/obs_04_celestarium --headless --frames 30
```

---

## 4. Chapter Details & Interactive Controls

### Chapter I — The Molten Foundry Crucible (`obs_01_crucible`)

A subterranean octagonal brass-and-basalt furnace room built on **Glide 2.x**. Highlights authentic Voodoo1/Voodoo2 multi-pass lighting and fog math (`GR_FOG_ADD2`, `GR_FOG_MULT2`, and `GR_COMBINE_LOCAL_PREFOG_COLOR`), animated `P_8` molten lava palettes, `YIQ_422` NCC stone reliefs, chromakeyed iron furnace grates, `grDepthBiasLevel` inlaid floor runes, a 1.8-second RAMDAC gamma forge pulse, and an LFB-drawn HUD with a live frametime oscilloscope.

| Key | Action |
| :--- | :--- |
| `Space` | Pause / resume animation |
| `C` | Cycle camera presets (Orbit, Low-Angle, Overhead) |
| `F` | Cycle texture filter & mipmap mode (Point, Bilinear, Trilinear, LOD-Colorized Debug) |
| `M` | Toggle 64-entry W-buffer forge fog |
| `T` | Toggle 2-TMU single-pass vs. 1-TMU two-pass lightmap mode (when `>= 2` TMUs present) |
| `G` | Trigger RAMDAC hardware gamma pulse (`grGammaCorrectionValue`) |
| `H` | Toggle LFB telemetry HUD & oscilloscope |
| `Q` / `Esc` | Quit (closing the window via `X` also exits cleanly) |

### Chapter II — The Brass & Chrome Orrery Cathedral (`obs_02_orrery`)

An elevated celestial clockwork hall built on **Glide 2.x** showcasing a central astrolabe, orbiting planets, grounded brass gear-drive axles, and a domed starfield. Focuses on **planar floor reflections**, dual-TMU **`grTexDetailControl` detail texturing**, a live **`grClipWindow` Telescope Picture-in-Picture** viewport in the bottom-right corner, trilinear mipmap `LOD_FRACTION` blending, and an `LFB_READ_ONLY` solar occlusion probe paired with an orbital phase radar.

| Key | Action |
| :--- | :--- |
| `Space` | Pause / resume orbital motion |
| `C` | Cycle camera presets (Orbit, Walkway, High Gallery) |
| `F` | Cycle texture filter & mipmap mode (Point, Bilinear, Trilinear, LOD-Colorized Debug) |
| `M` | Toggle atmospheric W-buffer fog |
| `T` | Toggle 2-TMU vs. 1-TMU mode (when `>= 2` TMUs present) |
| `D` | Toggle dual-TMU `grTexDetailControl` detail texture pass |
| `P` | Toggle bottom-right `grClipWindow` Telescope PiP |
| `G` | Trigger RAMDAC gamma pulse |
| `H` | Toggle LFB telemetry HUD & orbital radar |
| `Q` / `Esc` | Quit |

### Chapter III — The Escapement Pendulum & T-Buffer Lab (`obs_03_tbuffer`)

A precision horological chamber built on **Glide 3.x + VSA-100 (`Voodoo5`)**. Demonstrates VSA-100's 4-buffer hardware **T-Buffer** (`grSstWinOpenExt` with `GR_PIXFMT_AA_4_ARGB_8888` and `grTBufferWriteMaskExt` sub-buffer masks `0x1`–`0x8`) across three live optical modes: **4× Spatial AA**, **Temporal Motion Blur** (sweeping chrome escapement and pendulum), and **Aperture Depth of Field** (jittered camera focal plane across twin grounded optical lenses). Also exercises `GR_TEXTURECLAMP_MIRROR_EXT`, `grColorCombineExt` 2× optical sheen, `GR_FOG_WITH_TABLE_ON_FOGCOORD_EXT` per-vertex fog, and `GR_CLIP_COORDS` vertex arrays.

| Key | Action |
| :--- | :--- |
| `1` / `F1` | Cycle T-Buffer mode (`4× Spatial AA` → `Motion Blur` → `Depth of Field`) |
| `2` / `F2` | Toggle T-Buffer soft reflections |
| `3` / `F3` | Toggle `GR_TEXTURECLAMP_MIRROR_EXT` mirrored floor tiling |
| `4` / `F4` | Toggle `grColorCombineExt` 2× optical sheen |
| `5` / `F5` | Toggle `FOGCOORD` per-vertex atmospheric haze |
| `6` / `F6` | Cycle camera presets |
| `Space` | Pause / resume pendulum motion |
| `H` | Toggle LFB telemetry HUD |
| `Q` / `Esc` | Quit |

### Chapter IV — The Grand VSA-100 Celestarium & Scrying Mirror (`obs_04_celestarium`)

The flagship **Glide 3.x + VSA-100 (`Voodoo5`)** showcase chamber uniting all major Napalm extensions in a single scene:

- **4× FSAA Split-Screen Wipe**: Uses `grClipWindow` + `grTBufferWriteMaskExt` to compare 4× Spatial AA against 1× aliased rendering side by side.
- **Live `TEXTUREBUFFER` RTT Scrying Mirror**: Renders the rotating celestial sphere and monolith hall into an off-screen `GR_BUFFER_TEXTUREBUFFER_EXT` target (`grTextureBufferExt` / `grTextureAuxBufferExt`) and maps it live onto the central mirror frame.
- **8-Bit Hardware Stencil Shadow Volumes**: Casts crisp real-time shadows from orbiting monoliths onto the chamber floor and walls using Carmack's Reverse (Z-fail) stencil volumes (`grStencilFuncExt`, `grStencilOpExt`, `grStencilMaskExt`, `grColorMaskExt`).
- **6-Monolith `TEXFMT` + `TEXUMA` Gallery**: Displays six procedural monoliths simultaneously resident in unified texture memory (`GR_TEXFMT_ARGB_CMP_FXT1`, `DXT1`, `DXT3`, `DXT5`, `ARGB_8888`, and `YUYV_422`), with a dedicated close-up inspector camera for each format.
- **`COMBINE` & `FOGCOORD`**: Combines 2× overbright specular lighting, `GR_BLEND_OP_SUB` / `GR_BLEND_OP_REVSUB` energy rims (`grAlphaBlendFunctionExt`), and per-vertex `FOGCOORD` astral mist.

| Key | Action |
| :--- | :--- |
| `1` / `F1` | Toggle 4× FSAA split-screen wipe |
| `2` / `F2` | Cycle live `TEXTUREBUFFER` RTT scrying mirror (`Live` → `Frozen` → `Bypass`) |
| `3` / `F3` | Toggle 8-bit hardware stencil shadow volumes |
| `4` / `F4` | Toggle 2× overbright `COMBINE` & `SUB`/`REVSUB` rim effects |
| `5` / `F5` | Toggle `FOGCOORD` astral mist |
| `6` / `F6` | Cycle `TEXFMT` Monolith Inspector (`Overview` → `FXT1` → `DXT1` → `DXT3` → `DXT5` → `ARGB_8888` → `YUYV_422`) |
| `Space` | Pause / resume |
| `H` | Toggle LFB telemetry HUD |
| `Q` / `Esc` | Quit |

---

## 5. Targeted Single-Feature Micro-Demos (Linux)

In addition to the Observatory quartet, five compact Linux C++ micro-demos under `demos/` isolate individual Glide subsystems for quick visual debugging:

| Target | Glide ABI | Subsystem Isolated |
| :--- | :--- | :--- |
| `glide2_fog` | Glide 2.x | 64-entry fog table modes: disabled, standard haze, subtractive cavern, and additive volumetric glow. |
| `glide2_gamma` | Glide 2.x | Hardware RAMDAC gamma LUT (`grLoadGammaTable`, `guGammaCorrectionRGB`) live RGB curve adjustment. |
| `glide2_mipmap` | Glide 2.x | Perspective-correct mipmap level selection, point/bilinear filtering, and trilinear `lodBlend`. |
| `glide3_state` | Glide 3.x | `grCoordinateSpace` (`GR_CLIP_COORDS` vs. `GR_WINDOW_COORDS`) and Glide 3.x state management. |
| `glide3_extensions` | Glide 3.x | `GR_TEXTURECLAMP_MIRROR_EXT`, `grTexChromaRangeExt`, and `GR_TEXFMT_P_8_6666` (`PALETTE6666`). |

Build and run any micro-demo directly from the build tree:

```bash
cmake --build build_release -j$(nproc) --target glide2_fog glide3_extensions
./build_release/bin/glide2_fog
```
