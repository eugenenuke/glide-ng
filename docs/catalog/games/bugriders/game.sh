# BugRiders: The Race of Kings (1997, n-Space / GT Interactive)
# Retail CD (Glide 2.x -> BIN/RIDERS.EXE -> BIN/VOODOO.DLL -> glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/BugRiders. The Race of Kings"
WIN_GAME_DIR="Games/BugRiders"

# Mixed-mode CUE/BIN (1 data track + 14 Redbook CD-Audio tracks, loaded via CDEmu).
CDIMG="${GAME_MEDIA_DIR}/game-brk.cue"
CD_METHOD="cdemu"

DEFAULT_WRAPPER="gng"
DEFAULT_RUNNER="system"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("CONFIG.EXE")
RUN_CMD=("BIN\\RIDERS.EXE" "/P" "D:")

# Non-Glide renderer variants (for side-by-side comparison):
#   --variant=d3d   Direct3D (D3d.DLL, up to 1024x768)
#   --variant=soft  n-Space Software Renderer (16bit.DLL, 640x480)
RUN_CMD_d3d=("BIN\\RIDERS.EXE" "/P" "D:")
RUN_WRAPPER_d3d="native"
RUN_CMD_soft=("BIN\\RIDERS.EXE" "/P" "D:")
RUN_WRAPPER_soft="native"

pre_run() {
  local reg_key='HKLM\Software\Wow6432Node\n-Space\BugRiders'
  local dll="VooDoo.DLL" accel="2" rez="640"
  case "${ACTIVE_VARIANT:-}" in
    d3d)  dll="D3d.DLL";   accel="1"; rez="1024" ;;
    soft) dll="16bit.DLL"; accel="0"; rez="640"  ;;
  esac
  # Keep renderer registry keys in sync with the requested variant so switching
  # back from --variant=d3d or --variant=soft always restores 3Dfx Glide.
  WINEPREFIX="${WINE_PREFIX}" "${WINE_BIN}" reg add "${reg_key}" /v "Render DLL"  /t REG_SZ /d "${dll}"   /f >/dev/null 2>&1 || true
  WINEPREFIX="${WINE_PREFIX}" "${WINE_BIN}" reg add "${reg_key}" /v "Accelerator" /t REG_SZ /d "${accel}" /f >/dev/null 2>&1 || true
  WINEPREFIX="${WINE_PREFIX}" "${WINE_BIN}" reg add "${reg_key}" /v "Video_Rez"   /t REG_SZ /d "${rez}"   /f >/dev/null 2>&1 || true
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local diag="${REPO_ROOT}/scripts/dos_diag.py"
  mkdir -p "${dest}"
  if [[ ! -f "${dest}/BIN/RIDERS.EXE" ]]; then
    echo "[glide-wine] Extracting BugRiders CD payload to ${dest}..." >&2
    for item in BIN DATA MOVIE CONFIG.EXE SPLASH.EXE BUG.BMP README.TXT; do
      python3 "${diag}" disc extract "${CDIMG}" "${item}" --out "${dest}" >/dev/null
    done
  fi
  chmod -R u+w "${dest}" 2>/dev/null || true
  strip_glide_dlls "${dest}"
}
