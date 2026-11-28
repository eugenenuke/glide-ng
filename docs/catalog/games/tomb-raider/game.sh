# Tomb Raider (1996 / Jun 1997 3dfx Voodoo Rush Patch) — glide-dosbox config
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Tomb Raider"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/TOMBENG.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing the Jun 1997 3dfx Rush patch
DOS_GAME_DIR="TOMBRAID"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=()
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "TOMB.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "TOMBVGA.EXE")

pre_patch() {
  # Uncomment and adjust filename if extracting the Jun 1997 3dfx Rush patch automatically:
  # [[ -f "./${DOS_GAME_DIR}/TOMBVGA.EXE" ]] || mv "./${DOS_GAME_DIR}/TOMB.EXE" "./${DOS_GAME_DIR}/TOMBVGA.EXE"
  # extract_patch "${GAME_MEDIA_DIR}/tomb_3dfx_rush.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
