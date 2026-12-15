# Simon the Sorcerer 3D (2002, Headfirst Productions / Adventure Soft)
# 2-CD Retail (NetImmerse engine -> Simon3D.exe -> glide2x.dll / D3D / OpenGL)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Simon the Sorcerer 3D"
WIN_GAME_DIR="Games/Simon3D"

CDIMG="${GAME_MEDIA_DIR}/dev-s3da.cue"
CD_METHOD="cdemu"

DEFAULT_WRAPPER="gng"
DEFAULT_RUNNER="system"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Simon3D.exe|Path|REG_SZ|C:\Games\Simon3D'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Simon3D.exe||REG_SZ|C:\Games\Simon3D\Simon3D.exe'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("SimonSetup.exe")
RUN_CMD=("Simon3D.exe" "-snafu")

# Direct3D comparison variant (DirectDraw HAL, 1024x768x32)
RUN_CMD_d3d=("Simon3D.exe" "-snafu")
RUN_WRAPPER_d3d="native"

pre_run() {
  local cfg="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/settings.txt"
  [[ -f "${cfg}" ]] || return 0
  local drv="Glide" mode="1024 * 768 * 16"
  if [[ "${ACTIVE_VARIANT:-}" == "d3d" ]]; then
    drv="DirectDraw HAL"
    mode="1024 * 768 * 32"
  fi
  python3 - "${cfg}" "${drv}" "${mode}" <<'PY'
import sys
path, drv, mode = sys.argv[1], sys.argv[2], sys.argv[3]
with open(path, "r", encoding="latin1", newline="") as fh:
    lines = fh.readlines()
if len(lines) >= 2:
    lines[0] = drv + "\r\n"
    lines[1] = mode + "\r\n"
    with open(path, "w", encoding="latin1", newline="") as fh:
        fh.writelines(lines)
PY
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local diag="${REPO_ROOT}/scripts/dos_diag.py"
  local cd1="${GAME_MEDIA_DIR}/dev-s3da.cue"
  local cd2="${GAME_MEDIA_DIR}/dev-s3db.cue"
  local patch_rar="${GAME_MEDIA_DIR}/patches/Simon_the_Sorcerer_3D_patch.rar"
  mkdir -p "${dest}"
  if [[ ! -f "${dest}/Simon3D.exe" ]]; then
    echo "[glide-wine] Extracting Simon the Sorcerer 3D Disc 1 payload to ${dest}..." >&2
    for item in Data Faces Fades Icons Music Mss32.dll Qmixmss.dll SimonSetup.exe Sound1.wav Sound2.wav Sound3.wav; do
      python3 "${diag}" disc extract "${cd1}" "${item}" --out "${dest}" >/dev/null
    done
    echo "[glide-wine] Extracting Simon the Sorcerer 3D Disc 2 payload to ${dest}..." >&2
    for item in Data Faces Fades Icons Music SFX Voice; do
      python3 "${diag}" disc extract "${cd2}" "${item}" --out "${dest}" >/dev/null
    done
    local tmp
    tmp="$(mktemp -d)"
    python3 "${diag}" disc extract "${cd2}" Redist/win32 --out "${tmp}" >/dev/null
    cp -a "${tmp}/Redist/win32/." "${dest}/"
    rm -rf "${tmp}"
    if [[ -f "${patch_rar}" ]]; then
      echo "[glide-wine] Extracting patched Simon3D.exe from Simon_the_Sorcerer_3D_patch.rar..." >&2
      7z e -y "${patch_rar}" myts3d2/Simon3D.exe -o"${dest}" >/dev/null
    fi
  fi
  chmod -R u+w "${dest}" 2>/dev/null || true
  strip_glide_dlls "${dest}"
}
