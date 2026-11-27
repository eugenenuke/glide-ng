# Grand Theft Auto (1997 / DOS 3dfx) — glide-dosbox config
# The CD installer shells out to XCOPY, which is absent in DOSBox-SVN.
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/GTA.cue"

INST_CMD=("INSTALL.BAT")
CONF_CMD=("cd GTA/GTADOS" "K.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd GTA/GTADOS" "GTAFX.EXE")
RUN_CMD_24bit=("cd GTA/GTADOS" "GTA24.EXE")
RUN_CMD_8bit=("cd GTA/GTADOS" "GTA8.EXE")
