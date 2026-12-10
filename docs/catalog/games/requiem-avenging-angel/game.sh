# Requiem: Avenging Angel (1999, Cyclone Studios / 3DO) - glide-wine configuration
# Glide 2.x (3Dfx.exe -> glide2x.dll, 640x480 / 800x600 / 1024x768)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Requiem. Avenging Angel"
WIN_GAME_DIR="3DO/Requiem"
RUN_CMD=("3Dfx.exe")

# Requiem switches between DirectDraw (640x480 menus/Esc) and Glide (3D);
# running without gamescope preserves Esc pause menu visibility on Vulkan.
DEFAULT_GAMESCOPE="none"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/REQUIEM.nrg"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Retail SETUP.EXE forks _setup/Setup.exe -> _INS5576._MP asynchronously and
# hits -115 copy errors under Wine; post_install() extracts _setup/data1.cab
# via unshield and copies Maps/Movies cleanly.
INST_CMD=()
CONF_CMD=("Config.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKCU\Software\Wine\DirectInput|MouseWarpOverride|REG_SZ|enable'
  'HKCU\Software\Wine\X11 Driver|GrabFullscreen|REG_SZ|Y'
  'HKLM\Software\Microsoft\DirectX|Version|REG_SZ|4.06.02.0436'
  'HKLM\Software\3DO\Requiem|InstallPath|REG_SZ|C:\3DO\Requiem'
  'HKLM\Software\3DO\Requiem|CDDrive|REG_SZ|D:\'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Note: 3Dfx.exe selects resolution in-game (Options -> Graphics: 640x480 up to
# 1280x1024 under Voodoo3) and runs without gamescope by default so Esc menus
# remain visible.

# Native Direct3D comparison baseline (bypassing Glide):
RUN_CMD_d3d=("D3D.exe")
RUN_WRAPPER_d3d="native"
RUN_GAMESCOPE_d3d="800x600"

# Built-in CPU software renderer comparison baseline:
RUN_CMD_sw_native=("Software.exe")
RUN_WRAPPER_sw_native="native"
RUN_GAMESCOPE_sw_native="640x480"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -f "${CDDIR}/_setup/data1.cab" ]]; then
    echo "[glide-wine] Error: Requiem CD not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "[glide-wine] Error: 'unshield' is required to extract data1.cab" >&2
    return 1
  fi

  echo "[glide-wine] Extracting Requiem: Avenging Angel (_setup/data1.cab) into ${dest}..."
  local tmpdir
  tmpdir="$(mktemp -d)"
  unshield -d "$tmpdir" x "${CDDIR}/_setup/data1.cab" >/dev/null

  mkdir -p "$dest" "$dest/Maps" "$dest/Movies" "$dest/Save"
  local grp
  for grp in Critical_Files 3Dfx D3D Software_Rasterizer Game_Levels; do
    if [[ -d "${tmpdir}/${grp}" ]]; then
      cp -r "${tmpdir}/${grp}/." "$dest/"
    fi
  done
  rm -rf "$tmpdir"

  # unshield replaces spaces with underscores by default; Requiem hardcodes
  # "media\dibs\load screen\loading.bmp" (the only spaced path in data1.cab).
  if [[ -d "$dest/media/DIBs/Load_Screen" && ! -d "$dest/media/DIBs/Load Screen" ]]; then
    mv "$dest/media/DIBs/Load_Screen" "$dest/media/DIBs/Load Screen"
  fi

  echo "[glide-wine] Copying Requiem Maps and Movies from CD..."
  if [[ -d "${CDDIR}/_setup/Maps" ]]; then
    cp -r "${CDDIR}/_setup/Maps/." "$dest/Maps/"
  fi
  if [[ -d "${CDDIR}/Movies" ]]; then
    cp -r "${CDDIR}/Movies/." "$dest/Movies/"
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe "$dest"/*.EXE 2>/dev/null || true
}
