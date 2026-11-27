# Descent II (1996 / v1.2 + Dynamic 3dfx Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/DESCENT_II.cue"
# PATCH_DIR="" # optional host directory containing v1.2 (D2PTCH12.EXE) + D2_3DFX.EXE patch

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd GAMES/DESCENT2" "SETUP.EXE")
PATCH_CMD=("cd GAMES/DESCENT2" "D2PTCH12.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd GAMES/DESCENT2" "D2_3DFX.EXE")
RUN_CMD_vga=("cd GAMES/DESCENT2" "DESCENT2.EXE")

pre_patch() {
  # Uncomment and adjust filenames if extracting patch archives automatically:
  # extract_patch "${PATCH_DIR}/d2_12_patch.zip" ./GAMES/DESCENT2
  # extract_patch "${PATCH_DIR}/d2_3dfx_patch.zip" ./GAMES/DESCENT2
  :
}

post_patch() {
  strip_glide_ovl ./GAMES/DESCENT2
}
