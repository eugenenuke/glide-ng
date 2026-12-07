# Total Annihilation: Kingdoms (1999, Cavedog Entertainment) - glide-wine configuration
# Glide 3.x (Kingdoms.exe v3.0BB + ChooseRenderer.exe -> glide3x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Total Annihilation. Kingdoms"
WIN_GAME_DIR="Cavedog/Kingdoms"
# -fixcursor aligns Win32 mouse coordinates between the 640x480 Glide menu and
# higher in-game resolutions (e.g., 1024x768) inside gamescope.
RUN_CMD=("Kingdoms.exe" "-fixcursor")

DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/TAK.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock InstallShield 5 D:\Setup.exe spawns _INS5576._MP asynchronously and exits
# early (unmounting D: -> MoveData -106). Unpack data1.cab natively via unshield.
# Official v3.0 patch (tak30bbupdate.exe) is a 16-bit Wise SFX (fails under
# WoW64 winevdm); unpack it natively via rewise in post_patch().
INST_CMD=()
CONF_CMD=("ChooseRenderer.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Cavedog Entertainment\Kingdoms|Path|REG_SZ|C:\Cavedog\Kingdoms'
  'HKLM\Software\Cavedog Entertainment\Kingdoms|CDPath|REG_SZ|D:'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("Kingdoms.exe" "-fixcursor")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("Kingdoms.exe" "-fixcursor")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("Kingdoms.exe" "-fixcursor")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_1280=("Kingdoms.exe" "-fixcursor")
RUN_GAMESCOPE_1280="1280x1024"

RUN_CMD_1600=("Kingdoms.exe" "-fixcursor")
RUN_GAMESCOPE_1600="1600x1200"

# Native Direct3D / Software renderer baselines (-forcerendererchoice opens the
# renderer picker on launch without deploying Glide DLLs).
RUN_CMD_native_640=("Kingdoms.exe" "-forcerendererchoice")
RUN_GAMESCOPE_native_640="640x480"
RUN_WRAPPER_native_640="native"

RUN_CMD_native_800=("Kingdoms.exe" "-forcerendererchoice")
RUN_GAMESCOPE_native_800="800x600"
RUN_WRAPPER_native_800="native"

RUN_CMD_native_1024=("Kingdoms.exe" "-forcerendererchoice")
RUN_GAMESCOPE_native_1024="1024x768"
RUN_WRAPPER_native_1024="native"

RUN_CMD_native_1280=("Kingdoms.exe" "-forcerendererchoice")
RUN_GAMESCOPE_native_1280="1280x1024"
RUN_WRAPPER_native_1280="native"

RUN_CMD_native_1600=("Kingdoms.exe" "-forcerendererchoice")
RUN_GAMESCOPE_native_1600="1600x1200"
RUN_WRAPPER_native_1600="native"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  rm -rf -- "$dest"
  mkdir -p "$dest"

  if [[ -z "${CD_MOUNT_POINT:-}" || ! -f "${CD_MOUNT_POINT}/data1.cab" ]]; then
    echo "Error: TAK CD not mounted at ${CD_MOUNT_POINT:-<none>}" >&2
    return 1
  fi

  echo "[glide-wine] Extracting data1.cab via unshield..." >&2
  extract_installshield "${CD_MOUNT_POINT}/data1.cab" "$dest"

  echo "[glide-wine] Copying *.hpi archives & Movies from CD..." >&2
  cp -f "${CD_MOUNT_POINT}"/*.hpi "${CD_MOUNT_POINT}/KINGDOMS.ID" "$dest/"
  if [[ -d "${CD_MOUNT_POINT}/Movies" ]]; then
    cp -r "${CD_MOUNT_POINT}/Movies" "$dest/"
  fi
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
}

pre_patch() {
  :
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local stage="${WINE_PREFIX}/.tak_patch"
  rm -rf -- "$stage"
  mkdir -p "$stage/out"

  if ! command -v rewise >/dev/null 2>&1; then
    echo "Error: 'rewise' is required to unpack 16-bit Wise patch tak30bbupdate.exe." >&2
    return 1
  fi

  echo "[glide-wine] Extracting TAK v3.0 patch (tak30bbupdate.exe) via rewise..." >&2
  extract_patch "${PATCH_DIR}/Total_Annihilation_Kingdoms_30_patch.rar" "$stage"
  rewise -x "$stage/out" "$stage/tak30bbupdate.exe" >/dev/null
  merge_tree_ci "$stage/out/%MAINDIR%" "$dest"
  chmod -R u+w -- "$dest"
  rm -rf -- "$stage"
  strip_glide_dlls "$dest"
}
