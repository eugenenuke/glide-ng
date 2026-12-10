# Die by the Sword (1998, Treyarch / Interplay) - glide-wine configuration
# Glide 2.x (windie.exe -> rl3dfx.dll -> glide2x.dll, 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Die by the Sword"
WIN_GAME_DIR="Games/DieByTheSword"
RUN_CMD=("windie.exe")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")
GAME_ENV=("PULSE_LATENCY_MSEC=60")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/DieByTheSword.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Entire game payload is stored uncompressed under D:\die\; post_install()
# copies it cleanly with writable permissions, removes the reg32a.exe nag,
# and applies the v1.04 windie.exe.
INST_CMD=()
CONF_CMD=("cmd" "/c" "reg delete \"HKCU\\Software\\Treyarch\\Die By The Sword\\1.0\" /v \"Select Hardware Message\" /f >nul 2>&1 & windie.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKCU\Software\Treyarch\Die By The Sword\1.0|RL_DLL_NAME|REG_SZ|rl3dfx.dll'
  'HKCU\Software\Treyarch\Die By The Sword\1.0|Select Hardware Message|REG_SZ|n'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Native Direct3D comparison baseline (bypassing Glide):
RUN_CMD_d3d=("windie.exe")
RUN_WRAPPER_d3d="native"
RUN_GAMESCOPE_d3d="640x480"

# Built-in CPU software renderer comparison baseline:
RUN_CMD_sw_native=("windie.exe")
RUN_WRAPPER_sw_native="native"
RUN_GAMESCOPE_sw_native="640x480"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local dll='rl3dfx.dll'
  case "${ACTIVE_VARIANT_TAG:-}" in
    d3d)       dll='rld3d.dll' ;;
    sw_native) dll='none' ;;
  esac
  WINEPREFIX="$WINE_PREFIX" "$WINE_BIN" reg add 'HKCU\Software\Treyarch\Die By The Sword\1.0' \
    /v RL_DLL_NAME /t REG_SZ /d "$dll" /f >/dev/null 2>&1 || true
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -d "${CDDIR}/die" ]]; then
    echo "[glide-wine] Error: Die by the Sword CD not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed Die by the Sword payload from CD into ${dest}..."
  mkdir -p "$dest"
  cp -r "${CDDIR}/die/." "$dest/"
  chmod -R u+w "$dest"

  # Remove Interplay online registration nag executable
  rm -f "${dest}/reg32a.exe"

  # Apply official v1.04 no-CD windie.exe if present
  local patch_rar="${PATCH_DIR}/Die_By_The_Sword_104_nocd.rar"
  if [[ -f "$patch_rar" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Applying v1.04 windie.exe..."
    7z e -y -o"$dest" "$patch_rar" "windie.exe" >/dev/null
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe 2>/dev/null || true
}
