# Blood (1997 / Mar 1998 3dfx Beta Patch) — glide-dosbox config
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="default"  # available: default, software (no hq preset; msaa = 1 required)

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Blood"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/BLOODCD1.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"
DOS_GAME_DIR="BLOOD"

# Retail v1.0 CD uses INSTALL.EXE; One Unit Whole Blood / Plasma Pack discs also ship R0011.EXE / R0020.EXE
INST_CMD=("INSTALL.EXE" "cd .." "R0011.EXE" "R0020.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "SET BUILD_640X480=1" "SET BUILD_GAMMA=1" "3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "BLOOD.EXE")
