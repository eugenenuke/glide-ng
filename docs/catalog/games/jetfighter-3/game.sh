# JetFighter III: Platinum Edition (1997 / Update 3 Jul 1998) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"

CDIMG=""      # e.g. "${MEDIA_DIR}/JF3PLATINUM.cue"
# PATCH_DIR="" # optional host directory containing mandatory Update 3 (JF3UPDT3) archive

INST_CMD=(-c "INSTALL.EXE" -c "exit")
CONF_CMD=(-c "cd JF3" -c "INSTALL.EXE" -c "exit")
PATCH_CMD=()
SHELL_CMD=(-c "cd JF3")

# Always launch via JF3.EXE (writes JF3X10.DAT and spawns JF3X.EXE).
# Use `--variant=quick` to jump directly into the last saved sortie.
RUN_CMD=(-c "cd JF3" -c "JF3.EXE" -c "exit")
RUN_CMD_quick=(-c "cd JF3" -c "JF3X.EXE" -c "exit")

GAME_ENV=()

pre_patch() {
  # Mandatory: stock retail JF3X.EXE is statically linked to SST-1 PCI hardware.
  # Uncomment and adjust filename if extracting the Update 3 (JF3UPDT3) archive automatically:
  # extract_patch "${PATCH_DIR}/jf3updt3.zip" ./JF3
  :
}

post_patch() {
  strip_glide_ovl ./JF3
}
