# The Fifth Element (1998, Kalisto Entertainment / Activision)
# Retail CD (Glide 2.x -> PC.EXE -> GLIDE2X.DLL)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Fifth Element"
WIN_GAME_DIR="Games/FifthElement"

# Mixed-mode Nero .nrg (295 MB ISO data + ~300 MB Redbook CD-Audio tracks, loaded via CDEmu).
CDIMG="${GAME_MEDIA_DIR}/The Fifth Element.nrg"
CD_METHOD="cdemu"

PATCH_DIR="${GAME_MEDIA_DIR}/patches"
PATCH_ARCHIVE="${PATCH_DIR}/Fifth_Element_Fix.rar"
PATCH_DEST="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"

REG_KEYS=(
  'HKLM\Software\UbiSoft\5 Element\HAL|EnableHAL|REG_DWORD|1'
  'HKLM\Software\UbiSoft\5 Element\VideoMode|Detail|REG_SZ|High'
  'HKLM\Software\UbiSoft\5 Element\VideoMode|Mode|REG_SZ|640x480'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("3DSetup.exe")
RUN_CMD=("PC.EXE")

# Optional Direct3D comparison variant (--variant=d3d)
RUN_CMD_d3d=("PC.EXE" "-D3D")
RUN_WRAPPER_d3d="native"

# Extract loose game files directly from the CD image (InstallShield data1.cab is empty)
# and apply Fifth_Element_Fix.rar (PC.EXE compatibility patch).
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "${dest}"
  if [[ ! -f "${dest}/PC.EXE" ]]; then
    echo "[glide-wine] Extracting The Fifth Element CD payload to ${dest}..." >&2
    7z x -y -o"${dest}" "${CDIMG}" \
      PC.EXE 3DSetup.exe Game.ini Kalisto.ico BERLIN.TGA pc640_16.BMP pc800_16.BMP \
      INTRO MAP0 MAP1 MAP2 MAP3 MAP4 MAP5 MENU MOVIES WAV >/dev/null
  fi
  if [[ -f "${PATCH_ARCHIVE}" && ! -f "${dest}/PC.EXE.orig" ]]; then
    cp -a "${dest}/PC.EXE" "${dest}/PC.EXE.orig"
    echo "[glide-wine] Applying Fifth_Element_Fix.rar (PC.EXE)..." >&2
    7z e -y -o"${dest}" "${PATCH_ARCHIVE}" PC.EXE >/dev/null
  fi
  strip_glide_dlls "${dest}"
}
