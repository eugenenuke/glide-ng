# Tachyon: The Fringe (2000, NovaLogic) - glide-wine configuration
# Glide 2.x (space.exe + Hw_3dfx.dll -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Tachyon. The Fringe"
GOG_INSTALLER="${GAME_MEDIA_DIR}/gog/setup_tachyon_the_fringe_2.0.0.3.exe"
WIN_GAME_DIR="NovaLogic/Tachyon"
# Launch space.exe directly so Gamescope's primary child does not exit when
# the Tachyon.exe launcher closes in the background.
RUN_CMD=("space.exe")

DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
CDIMG=""
PATCH_DIR=""

INST_CMD=()
CONF_CMD=("Tachyon.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("space.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("space.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("space.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_D3D=("space.exe")
RUN_GAMESCOPE_D3D="1024x768"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local cfg="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/Tachyon.cfg"
  [[ -f "$cfg" ]] || return 0
  local res_idx=""
  case "${ACTIVE_GAMESCOPE:-${DEFAULT_GAMESCOPE:-1024x768}}" in
    640x480)   res_idx="0" ;;
    800x600)   res_idx="1" ;;
    1024x768)  res_idx="2" ;;
  esac
  # Preserve CRLF (\r\n) line endings — space.exe's CFG parser requires \r\n
  # and skips the following line (HW_TYPE) if a preceding line ends in bare LF.
  if [[ -n "$res_idx" ]]; then
    sed -i "s/^RES=.*/RES=${res_idx}\r/" "$cfg"
  fi
  sed -i "s/^USE_HARDWARE=.*/USE_HARDWARE=1\r/" "$cfg"
  if [[ "${ACTIVE_VARIANT:-}" == "d3d" ]]; then
    sed -i "s/^HW_TYPE=.*/HW_TYPE=2\r/" "$cfg"
  else
    sed -i "s/^HW_TYPE=.*/HW_TYPE=1\r/" "$cfg"
  fi
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  rm -rf "$dest"
  mkdir -p "$dest"

  extract_inno "$GOG_INSTALLER" "$dest"
  if [[ -d "${dest}/app" ]]; then
    mv -f "${dest}/app"/* "$dest/"
    rm -rf "${dest}/app" "${dest}/tmp"
  fi
  # Remove GOG-bundled nGlide DLLs so glide-wine's WINEPATH wrapper takes effect.
  rm -f "${dest}"/{glide,glide2x,glide3x,3DfxSpl,3DfxSpl2,3DfxSpl3}.dll

  # Enable 3dfx Glide 2.x hardware renderer (HW_TYPE=1 -> Hw_3dfx.dll -> glide2x.dll)
  local cfg=""
  for f in "${dest}/Tachyon.cfg" "${dest}/TACHYON.CFG"; do
    [[ -f "$f" ]] && cfg="$f" && break
  done
  if [[ -n "$cfg" ]]; then
    sed -i "s/^USE_HARDWARE=.*/USE_HARDWARE=1\r/" "$cfg"
    sed -i "s/^HW_TYPE=.*/HW_TYPE=1\r/" "$cfg"
  fi
}
