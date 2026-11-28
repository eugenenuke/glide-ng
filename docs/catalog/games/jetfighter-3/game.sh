# JetFighter III: Platinum Edition (1997 / Update 3 Jul 1998) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/JetFighter III"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/JF3PLATINUM.cue}"
# PATCH_DIR="${GAME_MEDIA_DIR}"  # optional host dir containing mandatory Update 3 (JF3UPDT3) archive
DOS_GAME_DIR="JF3"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "INSTALL.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

# Always launch via JF3.EXE (writes JF3X10.DAT and spawns JF3X.EXE).
# Use `--variant=quick` to jump directly into the last saved sortie.
RUN_CMD=("cd ${DOS_GAME_DIR}" "JF3.EXE")
RUN_CMD_quick=("cd ${DOS_GAME_DIR}" "JF3X.EXE")

GAME_ENV=()

pre_patch() {
  # Mandatory: stock retail JF3X.EXE is statically linked to SST-1 PCI hardware.
  # Uncomment and adjust filename if extracting the Update 3 (JF3UPDT3) archive automatically:
  # extract_patch "${GAME_MEDIA_DIR}/jf3updt3.zip" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
