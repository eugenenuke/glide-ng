# Extreme Assault (1997 / v1.20-v1.23 Patches) — glide-dosbox config
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/EA.cue"
# PATCH_DIR="" # optional host directory containing XA_E120..XA_A123 patches

# Cap DOS/4GW to 8 MB XMS for SETUP.EXE so nested CauseWay DRIVERS/SETSOUND.EXE has free XMS.
INST_CMD=("set DOS16M=:8192" "INSTALL.BAT")
CONF_CMD=("set DOS16M=:8192" "cd BLUEBYTE/EXTREME" "SETUP.EXE")
PATCH_CMD=("cd BLUEBYTE/EXTREME" "XA_E120.EXE" "XA_A121.EXE" "XA_A122.EXE" "XA_A123.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd BLUEBYTE/EXTREME" "XA_3DFX.EXE")
RUN_CMD_vga=("cd BLUEBYTE/EXTREME" "XA.EXE")
RUN_CMD_lowcol=("cd BLUEBYTE/EXTREME" "XA.EXE forbid16bitcolor")

pre_patch() {
  # Uncomment and adjust filename if extracting patch archives automatically:
  # extract_patch "${PATCH_DIR}/ea_patches.zip" ./BLUEBYTE/EXTREME
  :
}

post_patch() {
  strip_glide_ovl ./BLUEBYTE/EXTREME
}
