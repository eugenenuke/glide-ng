# Burnout: Championship Drag Racing (1998 / v1.23 Glide Patch) — glide-dosbox config
DEFAULT_MODE="dbx"

CDIMG=""      # e.g. "${MEDIA_DIR}/BURNOUT.cue"
# PATCH_DIR="" # optional host directory containing v1.23 Glide patch (burn123h.exe)

INST_CMD=("INSTALL.EXE")
CONF_CMD=("cd BURNOUT" "SETSOUND.BAT")
PATCH_CMD=("cd BURNOUT" "burn123h.exe -d -o")
SHELL_CMD=()
RUN_CMD=("cd BURNOUT" "BURNOUT.EXE")

post_install() {
  echo 'D:\' > ./BURNOUT/BURNOUT.CFG
}

pre_patch() {
  # Uncomment and adjust filename if extracting the v1.23 patch archive automatically:
  # extract_patch "${PATCH_DIR}/burn123h.zip" ./BURNOUT
  :
}

post_patch() {
  strip_glide_ovl ./BURNOUT
}
