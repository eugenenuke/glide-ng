# Grand Theft Auto (1997 / DOS 3dfx) — glide-dosbox config
# The CD installer shells out to XCOPY, which is absent in DOSBox-SVN.
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/GTA"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/GTA.cue}"
DOS_GAME_DIR="GTA/GTADOS"

INST_CMD=("INSTALL.BAT")
CONF_CMD=("cd ${DOS_GAME_DIR}" "K.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "GTAFX.EXE")
RUN_CMD_24bit=("cd ${DOS_GAME_DIR}" "GTA24.EXE")
RUN_CMD_8bit=("cd ${DOS_GAME_DIR}" "GTA8.EXE")
