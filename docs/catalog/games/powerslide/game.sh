# Powerslide (1998, Ratbag / GT Interactive) - glide-wine configuration
# Glide 2.x (powerslide.exe -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Powerslide"
WIN_GAME_DIR="Ratbag/Powerslide"
RUN_CMD=("powerslide.exe")

# Native Wine desktop avoids Gamescope focus issues with win32_overlay=false
# and lets Esc -> DirectDraw menu -> race resume work cleanly on Vulkan.
# For OpenGL (--gl), pass --ddraw=dxwrapper so Wine's wined3d DirectDraw does
# not collide with WGL on the shared HWND during Esc / race resume.
DEFAULT_GAMESCOPE="none"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
# Mixed-mode CD (Track 01 MODE1/2352 + Tracks 02-10 Redbook Audio).
CDIMG="${GAME_MEDIA_DIR}/Powerslide.cue"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock SETUP.EXE is a 16-bit InstallShield binary (fails under win64 WoW64);
# copy the uncompressed payload directly from the mounted CD in post_install().
INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("powerslide.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("powerslide.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("powerslide.exe")
RUN_GAMESCOPE_1024="1024x768"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local marker="${dest}/.cd_copied"

  if [[ -f "$marker" ]]; then
    echo "[glide-wine] Powerslide payload already copied; skipping."
    return 0
  fi

  local src="${CD_MOUNT_POINT:-}"
  if [[ -z "$src" || ! -d "$src" ]]; then
    echo "[glide-wine] ERROR: Powerslide CD is not mounted." >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed Powerslide payload from CD into ${dest}..."
  mkdir -p "$dest"

  cp -f "${src}/Common/"* "$dest/"
  cp -f "${src}/Data/"* "$dest/"
  cp -f "${src}/English/powerslide.exe" "$dest/"

  chmod -R u+w "$dest"
  touch "$marker"
  echo "[glide-wine] Powerslide CD payload copied cleanly."
}
