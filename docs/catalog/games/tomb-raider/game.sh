# Tomb Raider (1996 / Jun 1997 3dfx Voodoo Rush Patch) — glide-dosbox config
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/TOMBENG.cue"
# PATCH_DIR="" # optional host directory containing the Jun 1997 3dfx Rush patch

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd TOMBRAID" "SETUP.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd TOMBRAID" "TOMB.EXE")
RUN_CMD_vga=("cd TOMBRAID" "TOMBVGA.EXE")

post_install() {
  [[ -f ./TOMBRAID/TOMBVGA.EXE ]] || mv ./TOMBRAID/TOMB.EXE ./TOMBRAID/TOMBVGA.EXE
  # Uncomment and adjust filename if extracting the Jun 1997 3dfx Rush patch automatically:
  # extract_patch "${PATCH_DIR}/tomb_3dfx_rush.zip" ./TOMBRAID
  strip_glide_ovl ./TOMBRAID
}
