# glide-ng Game, Demo & Benchmark Compatibility Catalog

A curated per-title catalog of real-world 3dfx Glide games, official 3dfx tech demos, hardware test utilities, and `glide-ng` diagnostic/benchmark tools — each with its own verified **compatibility guide** and **drop-in `glide-ng.ini` preset**.

> **Organization**: Titles are grouped by kind (`games/`, `demos/`, `tools/`) rather than split into separate DOS vs. Windows trees, because many classic titles exist in both DOS and Win32 editions (or ship both Glide 2.x and Glide 3.x binaries). Platform badges (**DOS/32**, **Win32 / Wine**, **Linux**) are shown in every table and title card, and multi-variant titles keep alternate presets (`glide-ng.<variant>.ini`) alongside the primary `glide-ng.ini` in the same folder.

---

## How Drop-In `glide-ng.ini` Presets Work

1. **Copy the title's `glide-ng.ini`** (from its catalog directory below) into the same folder as the game or demo executable — or point to it directly without copying via `GLIDE_NG_CONFIG=/path/to/glide-ng.ini`. Verified catalog titles that include a portable `game.sh` can scaffold the entire game folder in one command via `glide-dosbox init --catalog=<slug>` (DOS/32, see [DOSBox Glide Launcher Guide](../user-guide/dosbox-launcher.md)) or `glide-wine init --catalog=<slug>` (Win32/Wine, see [Wine / Proton Glide Launcher Guide](../user-guide/wine-launcher.md)).
2. **Ensure `glide-ng` is available**:
   - **Linux / DOSBox pass-through**: Install `glide-ng` system-wide (no loader overrides needed), or set `LD_LIBRARY_PATH=/path/to/glide-ng/lib` when running directly from a local build directory (see [Building & Installing](../user-guide/building-and-installing.md)).
   - **Win32 / Wine / Proton**: Copy `glide-ng`'s `glide.dll` (Glide 2.11), `glide2x.dll`, and/or `glide3x.dll` next to the `.exe` and pass `WINEDLLOVERRIDES="glide,glide2x,glide3x=n"`.
3. **Override on the fly**: Configuration precedence is always (lowest → highest):
   `Built-in defaults` < `Global user INI (~/.config/glide-ng/glide-ng.ini)` < `Per-game glide-ng.ini` < `Authentic 3dfx env vars (FX_GLIDE_* / SST_* / SSTV2_*)` < `GLIDE_NG_* env vars`.
   For example, `GLIDE_NG_BACKEND=software GLIDE_NG_SW_SIMD=avx512` overrides `[core] backend` and `[software] simd` from any preset without editing the file.

See [Configuration & Environment Variables](../user-guide/configuration.md), [Hardware Profiles & Glide Versions](../user-guide/hardware-and-versions.md), [Troubleshooting Guide](../user-guide/troubleshooting.md), and [`glide-ng.ini.example`](../../glide-ng.ini.example) for the complete reference of supported keys.

---

## Reference Validation Environment & Tuning Scope

Classic Glide games often depend on legacy OS assumptions (16-bit installers, single-core timing, `<2 GB` RAM arithmetic, direct hardware I/O probes, or unguarded DirectDraw/Glide mode transitions) that require complementary tuning alongside `glide-ng`. All catalog entries, presets, and `game.sh` recipes below are empirically validated on the following reference stack:

- **Win32 / Wine:** `wine-cachyos` 10.0 (`win64` WoW64 prefix) + `gamescope` on Linux Wayland/XWayland. In rare cases where a 16-bit installer or legacy Win9x runtime cannot execute under WoW64, recipes either unpack CD payloads host-side (`unshield`, direct CD copy, native SFX extraction) or select a 32-bit `wine-ge-8-26` runner (e.g., *Jane's Longbow 2*).
- **DOS / 32-Bit:** `DOSBox-X` and 3dfx-patched `DOSBox-SVN` using `glide-ng`'s `GLIDE2X.OVL` pass-through bridge.
- **Complementary Compatibility Layers:** Orthogonal DirectDraw wrappers (`cnc-ddraw`, `dgVoodoo2`, `dxwrapper`, `DDrawCompat`) via `glide-wine --ddraw=<name>` for 2D menus/FMVs, CDEmu for mixed-mode or pure Redbook Audio CDs, and opt-in SHA-256-verified binary patches (`patches/*.json`) for upstream executable bugs.

---

## Optional Binary Patch Specs (`patches/*.json`)

Some catalog titles ship with upstream executable bugs or legacy Win32 threading quirks that wrappers cannot resolve safely inside `glide2x.dll`/`glide3x.dll` alone. Opt-in fixes for those cases live alongside each title's card under `docs/catalog/games/<slug>/patches/*.json` and are applied with [`scripts/apply_catalog_patch.py`](../../scripts/apply_catalog_patch.py):

- **Strict SHA-256 verification:** Every spec declares exact file sizes, original/patched SHA-256 hashes, and byte hunks before writing, refusing regional or unknown builds without modifying them.
- **Reversible with automatic backups:** The first apply saves a `<executable>.orig` backup and supports `--check`, `--dry-run`, and `--revert` across Linux, macOS, and Windows using Python 3's standard library only.

```bash
# List and inspect available catalog patch specs
python3 scripts/apply_catalog_patch.py --list
python3 scripts/apply_catalog_patch.py --check <slug>/<patch-name> /path/to/game/GAME.EXE

# Apply (creates GAME.EXE.orig) or revert cleanly
python3 scripts/apply_catalog_patch.py <slug>/<patch-name> /path/to/game/GAME.EXE
python3 scripts/apply_catalog_patch.py --revert <slug>/<patch-name> /path/to/game/GAME.EXE
```

---

## 1. Commercial Games (`games/`)

> **76 commercial titles:** 19 DOS/32 · 57 Win32 | 5 Glide 2.11 · 60 Glide 2.x *(incl. 2 dual 2.11 & 3 MiniGL)* · 11 Glide 3.x *(incl. 1 dual 2.x & 1 OpenGL ICD)*

| Title | Year | Platform(s) | Glide API | Card Profile |
| :--- | :---: | :--- | :---: | :--- |
| **[Archimedean Dynasty](./games/archimedean-dynasty/README.md)** | 1996 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[Blood](./games/blood/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[BugRiders: The Race of Kings](./games/bugriders/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Burnout: Championship Drag Racing](./games/burnout/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Carmageddon](./games/carmageddon/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Carmageddon II: Carpocalypse Now](./games/carmageddon-ii/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[CyberGladiators](./games/cybergladiators/README.md)** | 1996 | Win32 / Wine (`glide.dll`) | Glide 2.11 | Voodoo1 (`2.11`) |
| **[Descent](./games/descent/README.md)** | 1995 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Descent II](./games/descent-2/README.md)** | 1996 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Descent 3](./games/descent-iii/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) |
| **[Descent: FreeSpace — The Great War](./games/freespace-the-great-war/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Dethkarz](./games/dethkarz/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Deus Ex](./games/deus-ex/README.md)** | 2000 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) / Voodoo2 (`2.56`) |
| **[Diablo II](./games/diablo-2/README.md)** | 2000 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo2 (`3.03`) / Voodoo3 (`3.10`) |
| **[Die by the Sword](./games/die-by-the-sword/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Earth 2150: Escape from the Blue Planet](./games/earth-2150/README.md)** | 2000 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo3 (`3.10`, default) |
| **[Extreme Assault](./games/extreme-assault/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Formula 1](./games/formula-1/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[FreeSpace 2](./games/freespace-2/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) |
| **[Frogger](./games/frogger/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Grand Theft Auto](./games/gta/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Half-Life](./games/half-life/README.md)** | 1998 | Win32 / Wine (`gldrv/3dfxgl.dll` → `glide2x.dll`) | Glide 2.x *(MiniGL)* | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Hardwar: The Future Is Greedy](./games/hardwar/README.md)** | 1998 | Win32 / Wine (`glide3x.dll` / `glide2x.dll`) | Glide 3.x & 2.x | Voodoo3 (`3.10` / `2.61`, default) |
| **[Hitman: Codename 47](./games/hitman-codename-47/README.md)** | 2000 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo5 (`3.10`) / Voodoo3 (`3.10`) |
| **[Incubation: Time Is Running Out](./games/incubation/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Interstate '76 Gold Edition](./games/interstate-76/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Jane's Longbow 2](./games/longbow-2/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[JetFighter III: Platinum](./games/jetfighter-3/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[JetFighter: Full Burn](./games/jetfighter-full-burn/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Lands of Lore: Guardians of Destiny](./games/lands-of-lore-2/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[MDK](./games/mdk/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[MechWarrior 2: 31st Century Combat (3Dfx Edition)](./games/mechwarrior-2-3dfx/README.md)** | 1996 | Win32 / Wine (`glide.dll`) | Glide 2.11 | Voodoo1 (`2.11`) |
| **[MechWarrior 2: 31st Century Combat (Titanium Edition)](./games/mechwarrior-2/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Messiah](./games/messiah/README.md)** | 2000 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo5 (`3.10`, `PIXEXT`) / Voodoo3 (`3.10`) / Voodoo2 (`3.03`) |
| **[Metal Fatigue](./games/metal-fatigue/README.md)** | 2000 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) |
| **[Mortal Kombat 4](./games/mortal-kombat-4/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Motorhead](./games/motorhead/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Myth: The Fallen Lords](./games/myth-the-fallen-lords/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[NASCAR Racing 2](./games/nascar-2/README.md)** | 1996 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[NASCAR Racing 3](./games/nascar-3/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo3 (`2.60`) |
| **[Need for Speed II: Special Edition](./games/nfs2-se/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Need for Speed III: Hot Pursuit](./games/nfs3-hot-pursuit/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Need for Speed: High Stakes](./games/nfs4-high-stakes/README.md)** | 1999 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo3 (`3.10`) / Voodoo2 (`3.03`) |
| **[Need for Speed: Porsche Unleashed](./games/nfs-porsche-unleashed/README.md)** | 2000 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo2 (`3.03`) / Voodoo3 (`3.10`) |
| **[Nightmare Creatures](./games/nightmare-creatures/README.md)** | 1997 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Outlaws](./games/outlaws/README.md)** | 1997 | Win32 / Wine (`glide2x.dll` / `glide.dll`) | Glide 2.x & 2.11 | Voodoo2 (`2.56`) / Voodoo1 (`2.11`) |
| **[Pandemonium!](./games/pandemonium/README.md)** | 1997 | Win32 / Wine (`glide.dll`) | Glide 2.11 | Voodoo1 (`2.11`) |
| **[Planet of Death / POD Gold](./games/planet-of-death/README.md)** | 1997 | Win32 / Wine (`glide2x.dll` / `glide.dll`) | Glide 2.x & 2.11 | Voodoo2 (`2.56`) / Voodoo1 (`2.11`) |
| **[Powerslide](./games/powerslide/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Prost Grand Prix](./games/prost-grand-prix/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[Pył](./games/pyl/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Quake / GLQuake](./games/quake/README.md)** | 1996 | Win32 / Wine (`3dfx MiniGL` → `glide2x.dll`) | Glide 2.x *(MiniGL)* | Voodoo1 (`2.48`) |
| **[Quake II](./games/quake-2/README.md)** | 1997 | Win32 / Wine (`3dfxgl.dll` → `glide2x.dll`) | Glide 2.x *(MiniGL)* | Voodoo1 (`2.48`) |
| **[Quake III Arena](./games/quake-3/README.md)** | 1999 | Win32 / Wine (`3dfxVGL.dll` → `glide3x.dll`) | Glide 3.x *(OpenGL ICD)* | Voodoo3 (`3.10`) / Voodoo5 (`3.10`) / Voodoo2 (`3.03`) |
| **[Rayman 2: The Great Escape](./games/rayman-2/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) / Voodoo1 (`2.48`) |
| **[Redguard (The Elder Scrolls Adventures)](./games/redguard/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Requiem: Avenging Angel](./games/requiem-avenging-angel/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) |
| **[S.C.A.R.S.](./games/scars/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Scorched Planet](./games/scorched-planet/README.md)** | 1996 | Win32 / Wine (`glide.dll`) | Glide 2.11 | Voodoo1 (`2.11`) |
| **[Screamer 2](./games/screamer-2/README.md)** | 1996 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Screamer 4x4](./games/screamer-4x4/README.md)** | 2000 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Screamer Rally](./games/screamer-rally/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Severance: Blade of Darkness](./games/severance-blade-of-darkness/README.md)** | 2001 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) / Voodoo2 (`2.56`) |
| **[Shadow Warrior](./games/shadow-warrior/README.md)** | 1997 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Simon the Sorcerer 3D](./games/simon-3d/README.md)** | 2002 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) |
| **[Slave Zero](./games/slave-zero/README.md)** | 1999 | Win32 / Wine (`3dfx.dll` → `glide3x.dll`) | Glide 3.x | Voodoo3 (`3.10`, default) |
| **[Tachyon: The Fringe](./games/tachyon-the-fringe/README.md)** | 2000 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) / Voodoo2 (`2.56`) |
| **[The Fifth Element](./games/fifth-element/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Tie Break Tennis](./games/tie-break-tennis/README.md)** | 1998 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Time Warriors](./games/time-warriors/README.md)** | 1997 | Win32 / Wine (`glide.dll`) | Glide 2.11 | Voodoo1 (`2.11`) |
| **[Tomb Raider](./games/tomb-raider/README.md)** | 1996 | DOS/32 (`GLIDE2X.OVL`) | Glide 2.x | Voodoo1 (`2.48`) / Voodoo2 (`2.56`) |
| **[Total Annihilation: Kingdoms](./games/total-annihilation-kingdoms/README.md)** | 1999 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo3 (`3.10`, default) / Voodoo2 (`3.03`) |
| **[TrickStyle](./games/trickstyle/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) |
| **[Turok 2: Seeds of Evil](./games/turok-2/README.md)** | 1999 | Win32 / Wine (`glide3x.dll`) | Glide 3.x | Voodoo3 (`3.10`, default) / Voodoo2 (`3.03`) |
| **[Unreal](./games/unreal/README.md)** | 1998 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo2 (`2.56`) / Voodoo1 (`2.48`) |
| **[Unreal Tournament](./games/unreal-tournament/README.md)** | 1999 | Win32 / Wine (`glide2x.dll`) | Glide 2.x | Voodoo3 (`2.61`, default) / Voodoo2 (`2.56`) |

---

## 2. Official 3dfx Tech Demos & Hardware Tests (`demos/`)

> **Obtaining 3dfx Demos & ATB Libraries**: Third-party 3dfx executables are not bundled in this repository. Official 3dfx tech demos and ATB runtime libraries can be found at [3dfx.retropc.se — 3dfx Artwork & Tech Demos](https://3dfx.retropc.se/artwork.html).

| Title | Year | Platform(s) | Glide API | Card Profile |
| :--- | :---: | :--- | :---: | :--- |
| **[3dfx Donut](./demos/3dfx-donut/README.md)** (`donut.exe`) | 1998 | Win32 / Wine | Glide 2.x | Voodoo2 (`2.56`) |
| **[3dfx Valley of Ra](./demos/3dfx-valley-of-ra/README.md)** (`fight.exe`) | 1997 | Win32 / Wine (ATB) | Glide 2.x | Voodoo2 (`2.56`) |
| **[3dfx Demo Room](./demos/3dfx-demo-room/README.md)** (`demoroom.exe`) | 1997 | Win32 / Wine (ATB) | Glide 2.x | Voodoo1 (`2.48`) |
| **[3dfx Wizard's Tower](./demos/3dfx-wizards-tower/README.md)** (`wiz.exe`) | 1997 | Win32 / Wine (ATB) | Glide 2.x | Voodoo1 (`2.48`) |
| **[3dfx Surf](./demos/3dfx-surf/README.md)** (`surf_glide2x.exe` / `surf_glide3x.exe`) | 1998 | Win32 / Wine | Glide 2.x & 3.x | Voodoo2 (`2.56` / `3.03`) |
| **[3dfx Kitty Hawk](./demos/3dfx-kitty-hawk/README.md)** (`aademo.exe`) | 2000 | Win32 / Wine | Glide 3.x | Voodoo5 (`3.10`) / Voodoo4 |
| **[3dfx Museum](./demos/3dfx-museum/README.md)** (`museum.exe`) | 1999 | Win32 / Wine | Glide 3.x | Voodoo5 (`3.10`) |
| **[3dfx Rocket Burger](./demos/3dfx-rocket-burger/README.md)** (`RocketBurger.exe`) | 1999 | Win32 / Wine | Glide 3.x | Voodoo5 (`3.10`) |
| **[Diamond Monster 3D Test](./demos/monster3d-test/README.md)** (`MNSTRTST.EXE`) | 1997 | Win32 / Wine | Glide 2.x | Voodoo1 (`2.46`) |

---

## 3. Benchmarking, Diagnostic & Verification Tools (`tools/`)

| Tool | Platform(s) | Glide API | Purpose & Highlights |
| :--- | :--- | :---: | :--- |
| **[`glide2_bench` / `glide3_bench`](./tools/glide-bench/README.md)** | Linux · Win32 / Wine · DOS/32 | Glide 2.x & 3.x | 12 Glide 2.x + 17 Glide 3.x VSA-100 scenes, Software SIMD (`scalar`/`avx2`/`avx512`) scaling, and **Mesa `llvmpipe` (Vulkan & OpenGL ES) vs. `glide-ng` Software** benchmark recipes |
| **[`glide2_info` / `glide3_info`](./tools/glide-info/README.md)** | Linux · Win32 / Wine · DOS/32 | Glide 2.x & 3.x | Emulated board/API inspection, extension vs. `grGetProcAddress` verification (`-v`), and active resolution/LFB/TMU hardware probe (`--probe`) |
| **[`glide2_envtest` / `glide3_envtest`](./tools/glide-envtest/README.md)** | Linux · Win32 / Wine · DOS/32 | Glide 2.x & 3.x | 4-quadrant visual test card + automated RGB565 LFB verifier (`--verify --test-reopen --test-bounds`) for INI & authentic 3dfx environment variables |

---

## 4. Common Cross-Title Quirk Recipes

| Symptom / Scenario | Recommended Setting (`glide-ng.ini` or Env) | Why It Works |
| :--- | :--- | :--- |
| **1996–1997 Voodoo1 title looks too dark** (*Demo Room*, *Wizard's Tower*, *GLQuake*, *Tomb Raider*) | `[glide]` → `gamma = 1.7` (or `SST_GAMMA=1.7`) | Authentic Voodoo Graphics (SST-1) `grSstWinOpen` defaulted its RAMDAC LUT to `1.7` (Voodoo2 CVG used `1.3`). `glide-ng` defaults to linear `1.0` so modern and brighter titles are not washed out. |
| **1998 Voodoo2 title looks slightly dark** | `[glide]` → `gamma = 1.3` (or `SSTV2_GAMMA=1.3`) | Matches authentic Voodoo2 (`CVG`) hardware default RAMDAC curve. |
| **Early 1996–1997 title misdetects 2 TMUs or >4 MB VRAM** | `[hardware]` → `card_model = VoodooGraphics` (or `GLIDE_NG_CARD_MODEL=voodoo1`) | Automatically sets 4 MB FB, 1×2 MB TMU, and Glide `2.48` / `3.04` single-TMU SST-1 capabilities. |
| **Voodoo4/5 (`VSA-100`) demo checks `PIXEXT` for FSAA / T-Buffer effects** (*Kitty Hawk*, *Museum*, *Rocket Burger*) | `[hardware]` → `card_model = Voodoo5` (or `GLIDE_NG_CARD_MODEL=voodoo5`) | Advertises `PIXEXT`, `COMBINE`, and `TEXFMT` in `GR_EXTENSION`, enabling `grSstWinOpenExt`, `grTBufferWriteMaskExt`, 4× Spatial AA, Soft Reflectance, Motion Blur, and Depth of Field across all 3 backends. |
| **Force 4× anti-aliasing on any Glide 2.x or 3.x title** | `[display]` → `msaa = 4` (or `GLIDE_NG_MSAA=4`) | Activates 4× MSAA on Vulkan and OpenGL ES/WGL (offscreen MSAA FBOs) and 2×2 SSAA on the Software backend. |
| **Enable AVX-512 Software rasterization on Zen 4 / AVX-512 CPUs** | `[software]` → `simd = avx512` (or `GLIDE_NG_SW_SIMD=avx512` / `auto`) | Uses the 4×4 (16-pixel) AVX-512 rasterizer and 14 AVX-512 CPU kernels (+20–50% over default AVX2 on Zen 4; safely falls back to AVX2/Scalar on CPUs without AVX-512). |
| **Game calls `grSstWinOpen` twice without closing / flickers on reopen** | `[glide]` → `ignore_reopen = true` (or `FX_GLIDE_IGNORE_REOPEN=1`) | Suppresses redundant window teardown/recreation while active. |
| **16-bit dither banding visible on smooth gradients** | `[glide]` → `no_dither_sub = true` (or `FX_GLIDE_NO_DITHER_SUB=1`) | Keeps full 24-bit color precision without 16-bit dither subtraction. |
| **Point-sampled textures desired to be smoother** | `[glide]` → `force_bilinear = true` or `force_trilinear = true` | Overrides app's `GR_TEXTUREFILTER_POINT_SAMPLED` to bilinear/trilinear filtering. |
| **High-DPI / multi-monitor fullscreen Win32 demo opens awkwardly under Wine** | `wine explorer /desktop=Glide,1024x768 ./game.exe` (or `1600x1200` on 2× HiDPI; avoid maximizing) | Constrains Win32 fullscreen desktop bounds cleanly without disturbing host displays. Maximizing a Wine virtual desktop pins the canvas top-left with black margins. |
| **Wine 10 + GNOME Wayland `explorer /desktop=...` opens fullscreen with black borders on cold start** | `wine explorer /desktop=V5,1024x768 cmd /c exit && wine explorer /desktop=V5,1024x768 ./game.exe ...` | Priming the virtual desktop once avoids a cold `wineserver` / Mutter `_NET_WM_STATE` race (alternatively press `Alt+F11` to un-fullscreen). |
| **Win95/98 `go.bat` fails with `couldn't open file ...~1\...` under Wine** | Launch the `.exe` directly with the full long path (e.g. `-model 'data\DistressedMuseum\museum.gxf'`) | Linux filesystems do not synthesize Windows 8.3 short names (`distre~1`, `smallt~1`), and `.exe` filenames are case-sensitive on POSIX paths. |
| **Wine complains `could not load kernel32.dll, status c0000135`** | `WINEARCH=win32 wineboot -u` | Initializes a 32-bit Wine prefix when `wine32:i386` is installed without `wine64`. |
| **Host lacks a 32-bit hardware Vulkan ICD (`llvmpipe` fallback)** | Install 32-bit Vulkan ICD (`mesa-vulkan-drivers:i386` / NVIDIA 32-bit), or use `GLIDE_NG_BACKEND=software` | `glide-ng`'s Software AVX2/AVX-512 backend is typically **3–4× faster** than CPU-emulated Vulkan `llvmpipe` (see [`glide-bench` guide](./tools/glide-bench/README.md#5-comparing-mesa-llvmpipe-vulkan-and-opengl-es-vs-glide-ng-software)). |

---

## 5. Contributing a New Entry

1. Copy the canonical template ([`_templates/game-dos.md`](./_templates/game-dos.md) or [`_templates/game-win32.md`](./_templates/game-win32.md)) into `docs/catalog/<games|demos|tools>/<slug>/README.md`.
2. Fill in `README.md` with verified findings (editions/patches, launch commands, quirks, controls) and tune `glide-ng.ini` using authentic card-to-version pairs (or omit `api_version` to inherit the card's authentic default).
3. Add a row to the appropriate table in this index (`docs/catalog/README.md`).
4. Run the automated Catch2 catalog validator (`GLIDE_NG_HEADLESS=1 ./build/bin/Glide3xWrapperTests "[Catalog]"`) to confirm every catalog `.ini` parses with zero unknown keys, zero invalid values, and zero card/version warnings.
