# Carmageddon (1997 / 3dfx & Voodoo2 Patches) — glide-dosbox config
DEFAULT_VARIANT="v2"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Carmageddon"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/CARMA.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing CARV24ROW.ZIP / Voodoo2 patch
DOS_GAME_DIR="GAMES/CARMA"

INST_CMD=("DOSINST.BAT")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SNDSETUP.EXE")
PATCH_CMD=()
SHELL_CMD=()

RUN_CMD_v2=("cd ${DOS_GAME_DIR}" "Voodo2C.exe")
RUN_CMD_v1=("cd ${DOS_GAME_DIR}" "CARMAV.EXE")
RUN_ENV_v1=(GLIDE_NG_CARD_MODEL=VoodooGraphics)
RUN_CMD_hires=("cd ${DOS_GAME_DIR}" "CARMA.EXE -hires")
RUN_CMD_lowres=("cd ${DOS_GAME_DIR}" "CARMA.EXE")

pre_patch() {
  # Uncomment and adjust filenames if applying extracted patch archives automatically:
  # extract_patch "${GAME_MEDIA_DIR}/CARV24ROW.ZIP" "./${DOS_GAME_DIR}"
  # extract_patch "${GAME_MEDIA_DIR}/carma_voodoo2.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  rm -f "./${DOS_GAME_DIR}/Voodo2S.exe"
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
