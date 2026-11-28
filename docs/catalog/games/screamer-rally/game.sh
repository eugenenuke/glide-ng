# Screamer Rally (1997 / Apr 1998 Voodoo2 Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
DEFAULT_VARIANT="v2"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Screamer Rally"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/srally.cue}"
DOS_GAME_DIR="SR"

# Cap CPU cycles during INSTALL.BAT / ST.EXE to avoid exception 00h divide-by-zero
INST_CMD=("cycles fixed 75000" "INSTALL.BAT")
CONF_CMD=("cd ${DOS_GAME_DIR}" "cycles fixed 75000" "ST.EXE")
SHELL_CMD=()

RUN_CMD_v2=("cd ${DOS_GAME_DIR}" "SR3DFX2.EXE")
RUN_CMD_v1=("cd ${DOS_GAME_DIR}" "STRT3FX.EXE")
RUN_CMD_hires=("cd ${DOS_GAME_DIR}" "START65H.EXE")
RUN_CMD_lowres=("cd ${DOS_GAME_DIR}" "START65L.EXE")

post_install() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
