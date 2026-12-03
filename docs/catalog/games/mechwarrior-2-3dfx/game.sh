# MechWarrior 2: 31st Century Combat — 3Dfx Edition (1996, Activision / 3Dfx OEM) - glide-wine configuration
# Original Win95 release (MECH2 CD) + Mech2_3DFX_Conversion.zip (MW2.DLL -> glide.dll, Glide 2.11, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/MechWarrior 2"
WIN_GAME_DIR="Mech2_3dfx"
RUN_CMD=("MECH2.EXE")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/MECH2.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
BINARY_PATCHES=(
  "mechwarrior-2-3dfx/mw2shell-3dfx-wine-fix"
  "mechwarrior-2-3dfx/wail32-wine-timer-fix"
)

# MECH2.img uses a 16-bit DOS/Win16 InstallShield 3 installer (INSTALL.EXE /
# _INST32I.EX_); post_install() stages the uncompressed Win95 files natively.
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win95'
  'HKLM\Software\Activision\MechWarrior 2\1.0|QuickTips|REG_DWORD|1'
  'HKLM\Software\Activision\MechWarrior 2\1.0|ShowDialog|REG_DWORD|1'
  'HKLM\Software\Activision\MechWarrior 2\1.0|LittleMovies|REG_DWORD|1'
)

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${CDIMG%.cue}.img"
  local stage="${WINE_PREFIX}/.mw2_3dfx_stage"

  if [[ ! -f "$img" ]]; then
    img="${CDIMG%.cue}.bin"
  fi
  if [[ ! -f "$img" ]]; then
    echo "Error: MechWarrior 2 disc image not found: ${CDIMG%.cue}.img" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$dest" "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true

  echo "[glide-wine] Extracting MechWarrior 2 (Win95) from ${img}..." >&2
  extract_iso "$img" "$stage"

  # Copy shared data banks and fallback *.MAP layouts from MECH2/ first so root
  # Win95 files cleanly take precedence during merge_tree_ci below.
  local mech2_sub
  mech2_sub="$(find "$stage" -maxdepth 1 -type d -iname 'mech2' | head -n 1 || true)"
  if [[ -n "$mech2_sub" ]]; then
    local f
    while IFS= read -r -d '' f; do
      cp -f -- "$f" "$dest/"
    done < <(find "$mech2_sub" -maxdepth 1 -type f \( -iname 'ARCH*.MW2' -o -iname 'DATABASE.MW2' -o -iname '*.MAP' \) -print0)
  fi

  # Strip DOS-only subdir and 16-bit InstallShield/autorun setup files
  find "$stage" -maxdepth 1 -mindepth 1 \( \
    -iname 'MECH2' -o -iname 'DIRECTX' -o -iname 'GIDDIDOS' -o \
    -iname 'INSTALL.EXE' -o -iname 'UNINST.EXE' -o -iname 'START.EXE' -o \
    -iname 'AUTORUN.INF' -o -iname '_INST32I.EX_' -o -iname '_ISDEL.EXE' -o \
    -iname '_ISUSER.DLL' -o -iname '_MINST.EXE' -o -iname '_SETUP.*' -o \
    -iname 'SETUP.*' -o -iname 'DSET*' -o -iname 'EREG*' -o \
    -iname 'ISDBGN.DLL' -o -iname 'ADSET.DLL' -o -iname 'REGISTER.*' -o \
    -iname 'FIXBOOT.EXE' -o -iname 'VESACHK.EXE' -o -iname 'BINMOD.EXE' -o \
    -iname 'CPU.EXE' -o -iname 'INWIN.EXE' -o -iname 'SETSOUND.EXE' -o \
    -iname 'OLD_HERC.DRV' -o -iname 'DISK1.ID' \
  \) -exec rm -rf -- {} +

  merge_tree_ci "$stage" "$dest"

  local exe_compressed
  exe_compressed="$(find "$dest" -maxdepth 1 -type f -iname 'MECH2.EX_' | head -n 1 || true)"
  if [[ -n "$exe_compressed" ]]; then
    mv -f -- "$exe_compressed" "${dest}/MECH2.EXE"
  fi
  if [[ ! -f "${dest}/MECH2.EXE" ]]; then
    echo "Error: MECH2.EXE not found in ${dest} after extraction." >&2
    rm -rf -- "$stage"
    return 1
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local conv_zip="${PATCH_DIR}/Mech2_3DFX_Conversion.zip"
  local stage="${WINE_PREFIX}/.mw2_3dfx_patch_stage"
  [[ -d "$dest" ]] || return 0

  # Guard against clobbering an already-patched MW2SHELL.DLL on repeat `patch` runs
  local mw2_dll mw2_mip
  mw2_dll="$(find "$dest" -maxdepth 1 -type f -iname 'MW2.DLL' | head -n 1 || true)"
  mw2_mip="$(find "$dest" -maxdepth 1 -type f -iname 'MW2.MIP' | head -n 1 || true)"
  if [[ -n "$mw2_dll" && -n "$mw2_mip" ]] && [[ "$(stat -c %s "$mw2_dll")" -eq 724480 ]]; then
    echo "[glide-wine] 3Dfx conversion (MW2.DLL 724480 B + MW2.MIP) already present; skipping overlay." >&2
    strip_glide_dlls -r "$dest"
    return 0
  fi

  if [[ ! -f "$conv_zip" ]]; then
    echo "Error: 3Dfx conversion archive not found: ${conv_zip}" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$stage"
  echo "[glide-wine] Overlaying Mech2_3DFX_Conversion.zip (Glide 2.11 MW2.DLL)..." >&2
  extract_patch "$conv_zip" "$stage"
  merge_tree_ci "$stage" "$dest"
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls -r "$dest"
}
