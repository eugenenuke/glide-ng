# Blood (1997 / Mar 1998 3dfx Beta Patch) — glide-dosbox config
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/BLOODCD1.cue"
# PATCH_DIR=""

# Retail v1.0 CD uses INSTALL.EXE; One Unit Whole Blood / Plasma Pack discs also ship R0011.EXE / R0020.EXE
INST_CMD=("INSTALL.EXE" "cd .." "R0011.EXE" "R0020.EXE")
CONF_CMD=("cd BLOOD" "SETUP.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd BLOOD" "SET BUILD_640X480=1" "SET BUILD_GAMMA=1" "3DFX.EXE")
RUN_CMD_vga=("cd BLOOD" "BLOOD.EXE")
