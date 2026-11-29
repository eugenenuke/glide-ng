# Shadow Warrior (1997 / Jan 1998 3dfx Patch v1.1) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
DEFAULT_VARIANT="3dfx"
# DEFAULT_PRESET="default"  # available: default, voodoo1, software (no hq preset; msaa = 1 required)

GAME_MEDIA_DIR="${MEDIA_DIR:-}"  # e.g. "${MEDIA_DIR}/Shadow Warrior"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/sw.cue}"
PATCH_DIR="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/patches}"  # host dir (mounted as P:) containing SW3DFX11.EXE
DOS_GAME_DIR="SW"

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd ${DOS_GAME_DIR}" "SET3DFX.EXE")
SHELL_CMD=("cd ${DOS_GAME_DIR}")
PATCH_CMD=("cd ${DOS_GAME_DIR}" "P:\\SW3DFX11.EXE")

RUN_CMD_3dfx=("cd ${DOS_GAME_DIR}" "SW3DFX.EXE")
RUN_CMD_vga=("cd ${DOS_GAME_DIR}" "SW.EXE")

post_patch() {
  strip_glide_ovl "./${DOS_GAME_DIR}"
}
