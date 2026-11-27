# Screamer Rally (1997 / Apr 1998 Voodoo2 Patch) — glide-dosbox config
DEFAULT_MODE="dbx"
DEFAULT_ADMIN_MODE="gng"
DEFAULT_VARIANT="v2"

CDIMG=""      # e.g. "${MEDIA_DIR}/srally.cue"

# Cap CPU cycles during INSTALL.BAT / ST.EXE to avoid exception 00h divide-by-zero
INST_CMD=("cycles fixed 75000" "INSTALL.BAT")
CONF_CMD=("cd SR" "cycles fixed 75000" "ST.EXE")
SHELL_CMD=()

RUN_CMD_v2=("cd SR" "SR3DFX2.EXE")
RUN_CMD_v1=("cd SR" "STRT3FX.EXE")
RUN_CMD_hires=("cd SR" "START65H.EXE")
RUN_CMD_lowres=("cd SR" "START65L.EXE")

post_install() {
  strip_glide_ovl ./SR
}
