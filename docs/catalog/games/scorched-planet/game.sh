# Scorched Planet (1996, Criterion Studios) - glide-wine configuration
# Authentic Glide 2.11 (spvoodoo.exe + rwdlvood.dll -> glide.dll, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Scorched Planet"
WIN_GAME_DIR="ScorchedPlanet"
RUN_CMD=("spvoodoo.exe")

# Single-core CPU affinity avoids 1996 Win95 timer / menu deadlocks on multi-core hosts.
CPU_AFFINITY="0"
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Scorched.Planet-GP.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# All game files are uncompressed under D:\splanet\ and D:\voodoo\.
# Copy them natively in post_install() (omitting the CD's 1996 glide.dll/sst1init.dll).
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_software=("splanetw.exe")
RUN_WRAPPER_software="native"
RUN_DDRAW_software="dxwrapper"
RUN_GAMESCOPE_software="640x480"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "$dest"

  if [[ -z "${CD_MOUNT_POINT:-}" || ! -d "${CD_MOUNT_POINT}/splanet" ]]; then
    echo "Error: Scorched Planet CD not mounted at ${CD_MOUNT_POINT:-<none>}" >&2
    return 1
  fi

  echo "[glide-wine] Copying Scorched Planet payload + 3dfx Voodoo (Glide 2.11) files..." >&2
  cp -r "${CD_MOUNT_POINT}/splanet/." "$dest/"
  chmod -R u+w -- "$dest"
  cp -f "${CD_MOUNT_POINT}/voodoo/spvoodoo.exe" "${CD_MOUNT_POINT}/voodoo/rwdlvood.dll" "$dest/"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}
