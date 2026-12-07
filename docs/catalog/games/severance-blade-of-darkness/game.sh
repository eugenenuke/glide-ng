# Severance: Blade of Darkness (2001, Rebel Act Studios / Codemasters) — glide-wine configuration
# Glide 2.x (Bin/Blade.exe + Bin/Raster/r3Dfx Voodoo 1-2.dll -> glide2x.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Severance. Blade of Darkness"
WIN_GAME_DIR="Codemasters/Severance/Bin"
RUN_CMD=("Blade.exe")

DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# Wine builtin ddraw returns DDERR_INVALIDRECT (0x88760096) in quartz VMR7 for
# Data/video/EnglishUS/main.mpg; dxwrapper fixes DirectShow intro video playback
# while glide-ng's glide2x.dll handles all 3D Glide rendering.
DEFAULT_DDRAW="dxwrapper"

# === Prefix, Media & Patching =================================================
# Classic GOG release (DRM-free, pre-patched, no SecuROM CD check).
# Note: The 2021 Steam/GOG remaster dropped 3dfx Glide support.
GOG_INSTALLER="${GAME_MEDIA_DIR}/gog/setup_blade_of_darkness_2.1.0.8.exe"
CDIMG=""
CD_METHOD="auto"

INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# Declarative SHA-256 patch fixing Blade.exe's unsigned fixed-timestep tick
# underflow (VA 0x0043B64D) that stalls level loading on modern systems / Wine.
BINARY_PATCHES=(
  "severance-blade-of-darkness/tick-underflow-fix"
)

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("Blade.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("Blade.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_1024=("Blade.exe")
RUN_GAMESCOPE_1024="1024x768"

RUN_CMD_d3d=("Blade.exe")
RUN_GAMESCOPE_d3d="1024x768"

RUN_CMD_opengl=("Blade.exe")
RUN_GAMESCOPE_opengl="1024x768"

# === Lifecycle Hooks ==========================================================
post_install() {
  local game_root="${WINE_PREFIX}/drive_c/Codemasters/Severance"
  local marker="${game_root}/.gog_installed"

  if [[ -f "$marker" ]]; then
    echo "[glide-wine] GOG Blade of Darkness already unpacked; skipping."
    return 0
  fi

  if [[ ! -f "$GOG_INSTALLER" ]]; then
    echo "[glide-wine] ERROR: Classic GOG installer not found at: $GOG_INSTALLER" >&2
    return 1
  fi

  if ! command -v innoextract >/dev/null 2>&1; then
    echo "[glide-wine] ERROR: innoextract is required to unpack the GOG installer." >&2
    return 1
  fi

  echo "[glide-wine] Unpacking GOG Blade of Darkness into ${game_root}..."
  rm -rf "$game_root"
  mkdir -p "$game_root"
  innoextract -s -d "$game_root" "$GOG_INSTALLER"

  if [[ -d "${game_root}/app" ]]; then
    shopt -s dotglob nullglob
    mv "${game_root}/app/"* "$game_root/"
    shopt -u dotglob nullglob
    rmdir "${game_root}/app" 2>/dev/null || true
  fi
  rm -rf "${game_root}/tmp"

  # Strip GOG-bundled nGlide DLLs so glide-ng's glide2x.dll in syswow64 is loaded.
  rm -f "${game_root}/Bin/glide.dll" \
        "${game_root}/Bin/glide2x.dll" \
        "${game_root}/Bin/glide3x.dll" \
        "${game_root}/Bin/3DfxSpl.dll" \
        "${game_root}/Bin/3DfxSpl2.dll" \
        "${game_root}/Bin/3DfxSpl3.dll" \
        "${game_root}/Bin/nglide_config.exe" \
        "${game_root}/Bin/nGlideEULA.txt" \
        "${game_root}/Bin/nglide_readme.txt"

  touch "$marker"
  echo "[glide-wine] GOG Blade of Darkness unpacked cleanly (nGlide stripped)."
}

pre_run() {
  local cfg_dir="${WINE_PREFIX}/drive_c/Codemasters/Severance/Config"
  [[ -d "$cfg_dir" ]] || return 0

  local variant="${OPT_VARIANT:-}"
  case "$variant" in
    d3d)
      # Raster index 3 = Bin/Raster/D3d.dll
      python3 -c 'import struct,sys; open(sys.argv[1],"wb").write(struct.pack("<III",7,3,1))' "${cfg_dir}/Blade.config"
      ;;
    opengl)
      # Raster index 5 = Bin/Raster/rOpenGL.dll (sync rOpenGL.ini to 1024x768)
      python3 -c 'import struct,sys; open(sys.argv[1],"wb").write(struct.pack("<III",7,5,1))' "${cfg_dir}/Blade.config"
      if [[ -f "${cfg_dir}/rOpenGL.ini" ]]; then
        sed -i -E 's/^Width=[0-9]+/Width=1024/; s/^Height=[0-9]+/Height=768/' "${cfg_dir}/rOpenGL.ini"
      fi
      ;;
    640|800|1024|"")
      # Raster index 4 = Bin/Raster/r3Dfx Voodoo 1-2.dll (Glide 2.x)
      local w=1024 h=768
      case "$variant" in
        640) w=640; h=480 ;;
        800) w=800; h=600 ;;
        1024|"") w=1024; h=768 ;;
      esac
      python3 -c 'import struct,sys; open(sys.argv[1],"wb").write(struct.pack("<III",7,4,1))' "${cfg_dir}/Blade.config"
      python3 -c 'import struct,sys; open(sys.argv[1],"wb").write(struct.pack("<III",int(sys.argv[2]),int(sys.argv[3]),60))' "${cfg_dir}/3dfx.cfg" "$w" "$h"
      ;;
  esac
}
