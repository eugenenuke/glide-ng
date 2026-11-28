# Descent II (1996 / v1.2 + Dynamic 3dfx Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Descent II"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/DESCENT_II.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing v1.2 (D2PTCH12.EXE) + D2_3DFX.EXE patch
DOS_GAME_DIR="GAMES/DESCENT2"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=("cd ${DOS_GAME_DIR}" "D2PTCH12.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "D2_3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "DESCENT2.EXE")

pre_patch() {
  # Uncomment and adjust filenames if extracting patch archives automatically:
  # extract_patch "${GAME_MEDIA_DIR}/d2_12_patch.zip" "./${DOS_GAME_DIR}"
  # extract_patch "${GAME_MEDIA_DIR}/d2_3dfx_patch.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
