# Jane's Combat Simulations: Longbow 2 (1997, Origin / EA) - glide-wine configuration
# Glide 2.x (FLIGHT3.DLE -> glide2x.dll, fixed 640x480); requires v2.09F patch

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Janes Longbow 2"
WIN_GAME_DIR="Janes/Longbow2"
RUN_CMD=("LB2.EXE")

DEFAULT_DDRAW="cnc-ddraw"              # Fixes 8-bit Smacker intro palette alongside bundled ddraw.ini
DEFAULT_GAMESCOPE=""
GAMESCOPE_ARGS=("-F" "linear")
CPU_AFFINITY="0"

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/LB2_207F_1.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

INST_CMD=("D:\\SETUP.EXE")
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()
BINARY_PATCHES=(
  "longbow-2/mda-ioport-nop"
  "longbow-2/wrapdll-ioport-nop"
  "longbow-2/flight3-ioport-nop"
)

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Lifecycle Hooks ==========================================================
_lb2_configure_ca_ini() {
  local dest="$1"
  # Ensure Glide 2.x driver (3DFX=1, D3D=0) under [Init] and growable heap
  # (HEAP_PERCENT=0 under [Backdoors], fixing the >366 MB RAM HeapCreate crash)
  if [[ -f "${dest}/CA.INI" ]]; then
    set_ini_key "${dest}/CA.INI" "Init" "3DFX" "1"
    set_ini_key "${dest}/CA.INI" "Init" "D3D" "0"
    set_ini_key "${dest}/CA.INI" "Backdoors" "HEAP_PERCENT" "0"
  fi
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0
  _lb2_configure_ca_ini "$dest"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0

  # Skip RTPatch if LB2.EXE is already upgraded to v2.09F (718,848 bytes)
  if [[ -f "${dest}/LB2.EXE" ]] && [[ "$(stat -c %s "${dest}/LB2.EXE")" -eq 718848 ]]; then
    echo "[glide-wine] LB2.EXE is already v2.09F; skipping RTPatch." >&2
    _lb2_configure_ca_ini "$dest"
    strip_glide_dlls -r "$dest"
    return 0
  fi

  [[ -d "$PATCH_DIR" ]] || return 0

  local stage="${WINE_PREFIX}/.lb2_patch_stage"
  local patcher="" archive="" cab="" patchit="" patchtxt=""
  rm -rf -- "$stage"
  mkdir -p "$stage/rar" "$stage/sfx" "$stage/cab"

  patcher="$(find "$PATCH_DIR" -maxdepth 2 -type f -iname 'lb2209e.exe' | head -n 1 || true)"
  if [[ -z "$patcher" ]]; then
    archive="$(find "$PATCH_DIR" -maxdepth 2 -type f \( -iname 'Janes_Combat_Simulations_Longbow_2_209e_patch.rar' -o -iname '*209*.rar' -o -iname '*209*.zip' \) | LC_ALL=C sort | head -n 1 || true)"
    if [[ -z "$archive" ]]; then
      rm -rf -- "$stage"
      return 0
    fi
    extract_patch "$archive" "$stage/rar"
    patcher="$(find "$stage/rar" -maxdepth 2 -type f -iname 'lb2209e.exe' | head -n 1 || true)"
    if [[ -z "$patcher" ]]; then
      echo "Error: lb2209e.exe not found inside ${archive}" >&2
      rm -rf -- "$stage"
      return 1
    fi
  fi

  if ! command -v 7z >/dev/null 2>&1; then
    echo "Error: 7z is required to unpack ${patcher}." >&2
    rm -rf -- "$stage"
    return 1
  fi

  # Unpack InstallShield 5 SFX + data1.cab natively (avoids 16-bit SETUP.EXE crash under WoW64)
  7z x -y -o"$stage/sfx" "$patcher" >/dev/null
  cab="$(find "$stage/sfx" -iname 'data1.cab' | head -n 1 || true)"
  if [[ -z "$cab" ]]; then
    echo "Error: data1.cab not found inside lb2209e.exe" >&2
    rm -rf -- "$stage"
    return 1
  fi
  extract_installshield "$cab" "$stage/cab"
  patchit="$(find "$stage/cab" -iname 'Patchit.exe' | head -n 1 || true)"
  patchtxt="$(find "$stage/cab" -iname 'Patch.txt' | head -n 1 || true)"
  if [[ -z "$patchit" ]]; then
    echo "Error: Patchit.exe not found inside data1.cab" >&2
    rm -rf -- "$stage"
    return 1
  fi

  cp -f -- "$patchit" "${dest}/Patchit.exe"
  [[ -n "$patchtxt" ]] && cp -f -- "$patchtxt" "${dest}/Patch.txt"

  # Patchit.exe is a 16-bit Win16 RTPatch executable (proprietary binary delta).
  # Standard multilib Wine runners execute it directly; experimental pure-WoW64
  # builds (e.g. wine-cachyos 10.0) crash in winevdm.exe -> re-run with
  # `./run.sh --runner=<multilib-wine> patch` (e.g. wine-ge-8-26).
  echo "[glide-wine] Applying Longbow 2 v2.09F RTPatch (Patchit.exe)..." >&2
  local rc=0
  (
    cd "$dest"
    env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
      "$RUNNER_WINE" "Patchit.exe"
  ) || rc=$?

  rm -f -- "${dest}/Patchit.exe"
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  _lb2_configure_ca_ini "$dest"
  strip_glide_dlls -r "$dest"

  if (( rc != 0 )); then
    echo "Error: Patchit.exe (16-bit Win16 RTPatch) failed (exit ${rc})." >&2
    echo "Hint: Pure-WoW64 Wine builds crash in winevdm.exe; retry with a multilib Wine runner:" >&2
    echo "      ./run.sh --runner=<multilib-wine> patch  # e.g. wine-ge-8-26" >&2
    return "$rc"
  fi
}
