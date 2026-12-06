# Incubation: Time Is Running Out (1997, Blue Byte) - glide-wine configuration
# Glide 2.x (Incubation.exe -3dfx + ENG3DFX.DLL -> glide2x.dll, fixed 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Incubation. Time Is Running Out"
WIN_GAME_DIR="BlueByte/Incubation"
RUN_CMD=("Incubation.exe" "-3dfx")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
# Mixed-mode CD (Track 01 MODE2/2352 + Tracks 02-20 Redbook Audio).
CDIMG="${GAME_MEDIA_DIR}/Incubation - Time Is Running Out.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# D:\Incubation\Install\SETUP.EXE is a 16-bit InstallShield 5 stub (winevdm fails
# under WoW64 Wine), and data1.cab is empty — all game files are uncompressed in
# D:\Incubation\. Copy them natively in post_install().
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# App Paths\Incubation.exe is required or Incubation.exe spawns Autorun.exe.
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Blue Byte\Incubation|InstallDir|REG_SZ|C:\BlueByte\Incubation'
  'HKLM\Software\Blue Byte\Incubation|CDRom|REG_SZ|D:'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Incubation.exe|@|REG_SZ|C:\BlueByte\Incubation\Incubation.exe'
  'HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths\Incubation.exe|Path|REG_SZ|C:\BlueByte\Incubation'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_software=("Incubation.exe" "-directx")
RUN_WRAPPER_software="native"
RUN_GAMESCOPE_software="640x480"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "$dest"

  if [[ -z "${CD_MOUNT_POINT:-}" || ! -d "${CD_MOUNT_POINT}/Incubation" ]]; then
    echo "Error: Incubation CD not mounted at ${CD_MOUNT_POINT:-<none>}" >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed Incubation payload from ${CD_MOUNT_POINT}/Incubation..." >&2
  cp -a "${CD_MOUNT_POINT}/Incubation/." "$dest/"
  chmod -R u+w -- "$dest"
  rm -rf -- "${dest}/Install"
  mkdir -p "${dest}/Work/Options" "${dest}/Work/Saves/PBM" "${dest}/Work/Saves/Scenario" "${dest}/Work/Temp"
  strip_glide_dlls "$dest"
}
