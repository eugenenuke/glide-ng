# FreeSpace 2 (1999, Volition / Interplay) - glide-wine configuration
# Glide 2.x (FS2.exe -> glide2x.dll, 640x480 / 1024x768)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Freespace 2"
WIN_GAME_DIR="Games/FreeSpace2"
RUN_CMD=("FS2.exe")

DEFAULT_GAMESCOPE="1024x768"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
# 3-disc set: CD1 is install-only (CDIMG_INSTALL); CD2 is the play disc (CDIMG).
# CD2 & CD3 .vp/.mve payloads are copied to the hard drive in post_install().
CDIMG_INSTALL="${GAME_MEDIA_DIR}/Freespace_2_CD1.ISO"
CDIMG="${GAME_MEDIA_DIR}/Freespace_2_CD2.ISO"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock Setup.exe is a 16-bit InstallShield 5 stub (fails under win64 WoW64);
# post_install() extracts CD1 data1.cab via unshield + CD2/CD3 .vp/.mve files
# for a complete 3-CD hard-drive install, and stages the v1.20 patch.
INST_CMD=()
CONF_CMD=("FreeSpace2.exe")
PATCH_CMD=("C:\\fs2_patch\\fs21x-12.exe")
BINARY_PATCHES=("freespace-2/ram-check-fix")
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Volition\FreeSpace2|InstallPath|REG_SZ|C:\Games\FreeSpace2'
  'HKLM\Software\Volition\FreeSpace2|Videocard|REG_SZ|3DFX Glide (1024x768)'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("FS2.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_1024=("FS2.exe")
RUN_GAMESCOPE_1024="1024x768"

# Native Direct3D 32-bit comparison baseline (bypassing Glide):
RUN_CMD_d3d=("FS2.exe")
RUN_WRAPPER_d3d="native"
RUN_GAMESCOPE_d3d="1024x768"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local want="3DFX Glide (1024x768)"
  case "${ACTIVE_VARIANT_TAG:-}" in
    640) want="3DFX Glide (640x480)" ;;
    d3d) want="Direct 3D - Primary Display Driver (32 bit) (1024x768)" ;;
  esac
  WINEPREFIX="$WINE_PREFIX" "$WINE_BIN" reg add 'HKLM\Software\Volition\FreeSpace2' \
    /v Videocard /t REG_SZ /d "$want" /f /reg:32 >/dev/null 2>&1 || true
}
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -f "${CDDIR}/data1.cab" ]]; then
    echo "[glide-wine] Error: FreeSpace 2 CD1 not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "[glide-wine] Error: 'unshield' is required to extract data1.cab" >&2
    return 1
  fi

  echo "[glide-wine] Extracting FreeSpace 2 CD1 (data1.cab) into ${dest}..."
  local tmpdir
  tmpdir="$(mktemp -d)"
  unshield -d "$tmpdir" x "${CDDIR}/data1.cab" >/dev/null

  mkdir -p "$dest" "$dest/data" "$dest/data/players/single" "$dest/data/players/multi" \
           "$dest/data/cache" "$dest/data/missions" "$dest/data/movies"

  # Executables (.ex_ -> .exe)
  cp "${tmpdir}/Executables/FS2.ex_"            "${dest}/FS2.exe"
  cp "${tmpdir}/Executables/freespace2.ex_"     "${dest}/FreeSpace2.exe"
  cp "${tmpdir}/Executables/Fred2.ex_"          "${dest}/Fred2.exe"
  cp "${tmpdir}/Executables/UpdateLauncher.ex_" "${dest}/UpdateLauncher.exe"
  cp "${tmpdir}/Executables/patchw32.dll"       "${dest}/patchw32.dll"
  cp "${tmpdir}/Executables/Readme.txt"         "${dest}/Readme.txt"

  # Core, High-Res (1024x768), Intel Anims, Music, HUD, and Data files
  cp "${tmpdir}/Basic_Install_Files/"*.vp       "${dest}/"
  cp "${tmpdir}/High_Res_Files/"*.vp            "${dest}/"
  cp "${tmpdir}/Intel_Anims/"*.vp               "${dest}/"
  cp "${tmpdir}/Music_Compressed/"*.vp          "${dest}/"
  cp "${tmpdir}/Hud_Config_Files/"*.hcf         "${dest}/"
  cp "${tmpdir}/Data_Directory_Files/"*         "${dest}/data/"
  rm -rf "$tmpdir"

  # Extract CD2 and CD3 .vp and .mve payloads for a full 3-disc HD install
  if command -v 7z >/dev/null 2>&1; then
    local iso
    for iso in "${GAME_MEDIA_DIR}/Freespace_2_CD2.ISO" "${GAME_MEDIA_DIR}/Freespace_2_CD3.ISO"; do
      if [[ -f "$iso" ]]; then
        echo "[glide-wine] Extracting $(basename "$iso") (.vp / .mve) into ${dest}..."
        7z e -y -o"$dest" "$iso" "*.vp" "*.MVE" "*.mve" >/dev/null 2>&1 || true
      fi
    done

    local patch_rar="${PATCH_DIR}/Freespace_2_patch12.rar"
    local patch_stage="${WINE_PREFIX}/drive_c/fs2_patch"
    if [[ -f "$patch_rar" ]]; then
      echo "[glide-wine] Staging v1.20 patch into ${patch_stage}..."
      mkdir -p "$patch_stage"
      7z x -y -o"$patch_stage" "$patch_rar" >/dev/null
      chmod u+rx "$patch_stage/fs21x-12.exe"
    fi
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe 2>/dev/null || true
}
