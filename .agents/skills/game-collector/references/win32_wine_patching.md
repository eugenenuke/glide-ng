# Win32 `glide-wine` Pre-Flight Audit & PE32 Patching Guide

Load this reference when validating a Win32 title under `tools/glide-wine/`, writing or reviewing a catalog `game.sh`, diagnosing Wine/Gamescope UI quirks, or authoring a declarative PE32 binary patch under `docs/catalog/games/<slug>/patches/*.json`.

---

## 1. Pre-Flight Audit Checklist (Before First Human Launch)

Run this read-only audit **before** asking the user to run `./run.sh install` or `./run.sh`. Catching installer, path, archive, and known DLL blockers upfront avoids multi-turn trial-and-error.

1. **Inspect existing scaffolding & media read-only:**
   - Review `game.sh` (`RUN_CMD`, `INSTALL_CMD`, `REG_KEYS`, `DEFAULT_GAMESCOPE`, `DEFAULT_DDRAW`, `BINARY_PATCHES`, `pre_patch()`/`post_patch()`).
   - List optical disc contents without mounting (`python3 scripts/dos_diag.py disc info <img_or_cue>` and `disc ls <img_or_cue> --recursive`).
   - List patch archives (`unzip -l`, `7z l`, `cabextract -l`) and check any read-only local install notes when present.
2. **Verify installer executable & WoW64 compatibility:**
   - Confirm `INSTALL_CMD` actually exists at that exact path on disc.
   - Check `file` / headers on `SETUP.EXE` and any patch `.exe`. **16-bit NE/MZ Win16 installers** (InstallShield 3/5, Wise, 16-bit RTPatch `Patchit.exe`) fail under `winevdm.exe` on pure-WoW64 Wine 10.
   - **Fix:** Replace Win16 installers in `post_install()` with native `glide-wine` helpers (`extract_iso`, `extract_installshield`, `extract_inno`, `extract_patch`, `merge_tree_ci`, `write_crlf_file`, `set_ini_key`), or document `--runner=<multilib-wine>` when a Win16 binary-delta patcher cannot be extracted natively.
3. **Verify exact `RUN_CMD`, renamed files, and `REG_KEYS`:**
   - Confirm the target executable filename (watch for compressed/renamed disc binaries such as `MECH2.EX_` -> `MECH2.EXE` or version-specific `.exe` names).
   - Verify required registry entries (`REG_KEYS`) and generated `.ini`/`.cfg` files (including exact fixed-width/NUL-padded binary config formats when applicable).
4. **Enforce idempotent `post_patch()`:**
   - If `post_patch()` extracts an overlay archive containing `.exe`/`.dll` files that are also patched by `BINARY_PATCHES`, guard extraction (e.g., check a marker or existing `.orig` backup / patched SHA-256) so re-running `./run.sh patch` does not overwrite already-patched binaries before `apply_catalog_patch.py` runs.
5. **Pre-scan game binaries against known Win95 -> Wine traps:**
   - Hash DLLs (`sha256sum`) and check against `python3 scripts/apply_catalog_patch.py --list` (shared middleware such as Miles `WAIL32.DLL` `2a213455...` can reuse an existing spec verbatim).
   - Check PE imports (`objdump -p <bin> | grep -E 'DLL Name|GlobalMemoryStatus|BitBlt|StretchBlt|CreateDIBSection|SetMenu|DirectDrawCreate'`) to spot likely >2 GB RAM, GDI `BitBlt`/palette, Gamescope `SetMenu`, or DirectDraw issues early.
   - Run `./run.sh doctor` before handing launch commands to the user.

---

## 2. Safe Wine Debug Trace Capture

- **Never pipe a live Wine command through `| tee log | grep ... | head`.** Early `explorer.exe` startup noise satisfies `head`, closes the pipe, and `SIGPIPE`-kills `tee` before the game executable even creates a window.
- Always redirect the full trace to disk first, then inspect:

```bash
./run.sh --preset=hq --winedebug=+menu,+win,+ddraw > ./logs/wine_trace.log 2>&1
grep -iE 'SetMenu|WM_NCCALCSIZE|SetDisplayMode|CreateWindow' ./logs/wine_trace.log | head -n 80
```

Useful focused channel sets:
- **Window/menu/DirectDraw layout:** `--winedebug=+menu,+win,+ddraw`
- **Crashes & DLL load order:** `--winedebug=err+all,fixme-all,+seh,+loaddll`
- **Audio/timer deadlocks:** `--winedebug=+wave,+winmm,+seh`

---

## 3. Gamescope (`steamcompmgr`) `WM_NCCALCSIZE` Menu-Bar Fix

**Root cause:** Proton / `wine-cachyos` patches `win32u.so` `DefWindowProc(WM_NCCALCSIZE)` to return early without reserving non-client menu-bar space whenever the X11 WM is `steamcompmgr` (Gamescope) and `SteamGameId` is not in a small internal allowlist.

**Symptoms:**
- Top menu bar (`SetMenu`) is invisible (`draw_menu_item rect=(0,0)-(0,0)`).
- Client rendering shifts upward by ~19 px (`SM_CYMENU`), and hover-triggered `SetMenu` bars flip-flop rapidly.
- Keyboard accelerators (`Alt+<key>`) still open menu popups (because `nc_paint` and `WM_NCHITTEST` do not carry the `steamcompmgr` guard).

**Approaches that do NOT work (do not repeat):**
- Adding `--desktop=640x480` or `--desktop=800x600` inside Gamescope (still runs under `steamcompmgr`, and `IDirectDraw::SetDisplayMode(640,480,8)` overrides desktop dimensions).
- Spoofing `SteamGameId` (fragile, tied to Proton-internal allowlists).
- Reading an app-level `g_menuShown` flag inside `WM_NCCALCSIZE` (`SetMenu()` sends `WM_NCCALCSIZE` synchronously *after* storing the menu handle in `GWL_ID (-12)` and *before* returning to application code).

**Canonical universal fix (no-op outside Gamescope):**
Intercept `WM_NCCALCSIZE` (`0x83`) in the window procedure via a PIC code cave:
1. Save `rgrc[0].top` when `wParam != 0`, then call `DefWindowProcA(hWnd, 0x83, wParam, lParam)`.
2. If `wParam != 0`, `rgrc[0].top` is unchanged (meaning `DefWindowProcA` skipped menu-bar sizing), AND `GetWindowLongA(hWnd, -12) != 0` (`GWL_ID` holds the `HMENU` for overlapped windows):
   - Query `cy = GetSystemMetrics(15)` (`SM_CYMENU`).
   - Add `cy` to `rgrc[0].top` (clamping `rgrc[0].bottom >= rgrc[0].top`).
3. Return `DefWindowProcA`'s return value. Outside Gamescope, `DefWindowProcA` already adjusts `rgrc[0].top`, so the cave is a strict no-op.

---

## 4. PE32 Declarative Binary Patch Guardrails (`scripts/apply_catalog_patch.py`)

Follow every guardrail below when authoring `docs/catalog/games/<slug>/patches/*.json`:

1. **Zero `.reloc` collisions:** Parse the PE `.reloc` table before choosing patch offsets. Never overwrite relocated address bytes unless the relocation entry is accounted for.
2. **100% Position-Independent Code (PIC) in DLL caves:** DLLs rebase at runtime under Wine/ASLR. Compute cave-relative addresses for globals and IAT thunk pointers using `call $+5; pop <reg>` + constant delta — never emit raw image-base-dependent absolute addresses inside a code cave.
3. **Bump `.text` `VirtualSize` when using section slack:** Placing a code cave in trailing zero bytes of `.text` (`VirtualSize <= cave_rva < SizeOfRawData`) risks zero-truncation by Windows/Wine `ntdll` during image mapping. Always include a 4-byte hunk bumping `.text`'s `VirtualSize` in the section header, keeping `new_VirtualSize <= SizeOfRawData` within the same 4 KB page alignment so `SizeOfImage` and subsequent section RVAs stay unchanged.
4. **Two-pass assembly & disassembly verification:** Assemble x86-32 caves with `as --32` and link with `ld -m elf_i386 -Ttext=<cave_va>` (avoids GNU `as` cross-section expression errors when computing deltas to IAT slots), then verify every opcode and displacement with `objdump -D -b binary -m i386 -M intel`.
5. **One JSON spec per target binary:** `apply_catalog_patch.py` validates `orig_sha256` on disk and stores one `.orig` backup per target file. Consolidate all fixes for the same `.exe`/`.dll` into a single JSON spec, and restore `.orig` before re-applying an updated spec.
6. **Always validate the spec before testing or committing:**
   ```bash
   python3 scripts/apply_catalog_patch.py --validate docs/catalog/games/<slug>/patches/*.json
   python3 tests/scripts/test_catalog_patch.py
   ```
