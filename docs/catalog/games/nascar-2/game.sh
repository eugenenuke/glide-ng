# NASCAR Racing 2 (1996 / Official v1.03 + 3dfx Beta Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="dbx"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="hq"

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/NASCAR Racing 2"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/Nascar_Racing_2.iso}"
# PATCH_DIR="${GAME_MEDIA_DIR}/patches"  # optional host dir containing v1.03 & N2-3DFX.EXE patches
DOS_GAME_DIR="NASCAR2"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SETUP.EXE")
PATCH_CMD=()
SHELL_CMD=("cd ${DOS_GAME_DIR}")

# Launch NAS3DFX.EXE directly with N2FXLOAD=0xffffffff (avoids stock NAS3DFX.BAT's
# 1 MB texture cap 0x100000 and glitchy N2FXAA=2 cockpit edge-AA lines).
RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "set N2FXLOAD=0xffffffff" "NAS3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "N2.BAT")

GAME_ENV=()

pre_patch() {
  # Uncomment and adjust filenames to extract v1.03 and the 16-bit Wise 3dfx patch automatically:
  # extract_patch "${GAME_MEDIA_DIR}/nr2_v103.zip" "./${DOS_GAME_DIR}"
  # extract_patch "${GAME_MEDIA_DIR}/N2-3DFX.EXE" "./${DOS_GAME_DIR}"
  :
}

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
