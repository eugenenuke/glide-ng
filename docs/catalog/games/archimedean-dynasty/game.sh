# Archimedean Dynasty (1996 / Oct 1997 3dfx Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"

CDIMG=""      # e.g. "${MEDIA_DIR}/AD.cue"
# PATCH_DIR="" # optional host directory containing v1.120 + AD_3Dfx patches

# Cap DOS/4GW to 8 MB XMS for SETUP.EXE so nested CauseWay SFX\DRV\SETSOUND.EXE has free XMS.
INST_CMD=("set DOS16M=:8192" "INSTALL.BAT")
CONF_CMD=("set DOS16M=:8192" "cd BLUEBYTE/AD" "SETUP.EXE")
SHELL_CMD=()

RUN_CMD_3dfx=("cd BLUEBYTE/AD" "AD3DFX.EXE")
RUN_CMD_vga=("cd BLUEBYTE/AD" "AD2.EXE")

post_install() {
  # Uncomment and adjust filenames if applying extracted patch archives automatically:
  # extract_patch "${PATCH_DIR}/ad_1120.zip" ./BLUEBYTE/AD
  # extract_patch "${PATCH_DIR}/ad_3dfx.zip" ./BLUEBYTE/AD
  strip_glide_ovl ./BLUEBYTE/AD
}
