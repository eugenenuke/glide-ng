# TrickStyle (1999, Criterion Games / Acclaim) — glide-wine configuration
# Glide 2.x (TS_3DFX.exe -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/TrickStyle"
WIN_GAME_DIR="Acclaim/TrickStyle"
RUN_CMD=("TS_3DFX.exe")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Trickstyle.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock SETUP.EXE is a 16-bit InstallShield binary (fails under win64 WoW64);
# copy the uncompressed game payload directly from the mounted CD in post_install().
INST_CMD=()
CONF_CMD=("TS_3DFX.exe" "resselect")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("TS_3DFX.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("TS_3DFX.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_856=("TS_3DFX.exe")
RUN_GAMESCOPE_856="856x480"

RUN_CMD_d3d=("TS_D3D.exe")
RUN_GAMESCOPE_d3d="800x600"

RUN_CMD_d3d_setup=("TS_D3D.exe" "resselect")
RUN_GAMESCOPE_d3d_setup="800x600"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local ini="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/game.ini"
  [[ -f "$ini" ]] || return 0

  local variant="${OPT_VARIANT:-}"
  case "$variant" in
    640|800|856|"")
      local w=800 h=600 mode=10
      case "$variant" in
        640)    w=640; h=480; mode=9 ;;
        800|"") w=800; h=600; mode=10 ;;
        856)    w=856; h=480; mode=11 ;;
      esac
      python3 - "$ini" "$w" "$h" "$mode" <<'PY'
import re, sys
path, w, h, mode = sys.argv[1:]
raw = open(path, "rb").read().decode("latin-1")
raw = re.sub(r"(?m)^(vidwidth)=.*$", rf"\1={w}\r", raw)
raw = re.sub(r"(?m)^(vidheight)=.*$", rf"\1={h}\r", raw)
raw = re.sub(r"(?m)^(vidmode)=.*$", rf"\1={mode}\r", raw)
raw = raw.replace("\r\r", "\r")
open(path, "wb").write(raw.encode("latin-1"))
PY
      ;;
  esac
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local marker="${dest}/.cd_copied"

  if [[ -f "$marker" ]]; then
    echo "[glide-wine] TrickStyle payload already copied; skipping."
    return 0
  fi

  local src="${CD_MOUNT_POINT:-}"
  if [[ -z "$src" || ! -d "$src" ]]; then
    echo "[glide-wine] ERROR: TrickStyle CD is not mounted." >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed TrickStyle payload from CD into ${dest}..."
  mkdir -p "$dest"

  local d
  for d in audio boards surfers tracks; do
    if [[ -d "${src}/${d}" ]]; then
      cp -r "${src}/${d}" "${dest}/"
    fi
  done

  shopt -s nullglob
  local f
  for f in "${src}"/*.pak "${src}"/*.ini "${src}"/*.csv "${src}"/*.sav \
           "${src}"/IFORCE2.dll "${src}"/TS_3DFX.exe "${src}"/TS_D3D.exe \
           "${src}"/credits.txt "${src}"/readme.txt; do
    cp -f "$f" "${dest}/"
  done
  shopt -u nullglob

  chmod -R u+w "$dest"
  touch "$marker"
  echo "[glide-wine] TrickStyle CD payload copied cleanly."
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local marker="${dest}/.patched_fixed"
  local rar="${PATCH_DIR}/TrickStyle_fixed.rar"

  [[ -f "$rar" ]] || return 0
  if [[ -f "$marker" ]]; then
    echo "[glide-wine] TrickStyle_fixed.rar already applied; skipping."
    return 0
  fi

  if ! command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] ERROR: 7z is required to unpack TrickStyle_fixed.rar." >&2
    return 1
  fi

  echo "[glide-wine] Applying TrickStyle_fixed.rar (patched TS_3DFX.exe / TS_D3D.exe)..."
  7z x -y -o"$dest" "$rar" TS_3DFX.exe TS_D3D.exe VID_3DFX.bat VID_D3D.bat >/dev/null
  chmod u+w "${dest}/TS_3DFX.exe" "${dest}/TS_D3D.exe"
  touch "$marker"
  echo "[glide-wine] TrickStyle_fixed.rar applied."
}
