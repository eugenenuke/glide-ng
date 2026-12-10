# Descent: FreeSpace - The Great War (1998, Volition / Interplay) - glide-wine configuration
# Glide 2.x (FS.exe -> glide2x.dll, 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Freespace - The Great War"
WIN_GAME_DIR="Games/FreeSpace"
RUN_CMD=("FS.exe")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
# 2-disc set: freespace_1.iso (install + play disc 1), freespace_2.iso (disc 2)
CDIMG="${GAME_MEDIA_DIR}/freespace_1.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Stock SETUP.EXE is a 16-bit InstallShield 5 stub (fails under win64 WoW64);
# all files are stored uncompressed on CD1 so post_install() copies them cleanly
# and stages the official UK v1.06 patch.
INST_CMD=()
CONF_CMD=("FreeSpace.exe")
PATCH_CMD=("cmd" "/c" "cd /d C:\\fs1_patch\\PATCHUK_1.06 && setup.exe")
BINARY_PATCHES=("freespace-the-great-war/ram-check-fix")
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Volition\FreeSpace|InstallPath|REG_SZ|C:\Games\FreeSpace'
  'HKLM\Software\Volition\FreeSpace|Videocard|REG_SZ|3DFX Glide'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Native Direct3D comparison baseline (bypassing Glide):
RUN_CMD_d3d=("FS.exe")
RUN_WRAPPER_d3d="native"
RUN_GAMESCOPE_d3d="640x480"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local want="3DFX Glide"
  if [[ "${ACTIVE_VARIANT_TAG:-}" == "d3d" ]]; then
    want="Direct 3D - Primary Display Driver"
  fi
  WINEPREFIX="$WINE_PREFIX" "$WINE_BIN" reg add 'HKLM\Software\Volition\FreeSpace' \
    /v Videocard /t REG_SZ /d "$want" /f /reg:32 >/dev/null 2>&1 || true
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -f "${CDDIR}/root.vp" ]]; then
    echo "[glide-wine] Error: FreeSpace CD1 not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi

  echo "[glide-wine] Copying uncompressed FreeSpace payload from CD1 into ${dest}..."
  mkdir -p "$dest" "$dest/Data" "$dest/Data/Players/Single" "$dest/Data/Players/Multi" \
           "$dest/Data/Cache" "$dest/Data/Missions"

  cp "${CDDIR}/fs.ex_"        "${dest}/FS.exe"
  cp "${CDDIR}/freespace.ex_" "${dest}/FreeSpace.exe"
  cp "${CDDIR}/fred.ex_"      "${dest}/Fred.exe"

  local f
  for f in root.vp patchw32.dll FSuninst.dll CMS16.DLL cms32_95.dll CMS32_NT.DLL \
           readme.txt refcard.rtf Fred.hlp Fred.rtf; do
    if [[ -f "${CDDIR}/${f}" ]]; then
      cp "${CDDIR}/${f}" "${dest}/${f}"
    fi
  done

  if [[ -d "${CDDIR}/Data" ]]; then
    cp -r "${CDDIR}/Data/." "${dest}/Data/"
  fi

  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe 2>/dev/null || true

  # Stage UK v1.06 patch archive if present
  local patch_rar="${PATCH_DIR}/Conflict_Freespace_The_Great_War_patch_106_UK.rar"
  local patch_stage="${WINE_PREFIX}/drive_c/fs1_patch"
  if [[ -f "$patch_rar" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Staging UK v1.06 patch into ${patch_stage}..."
    mkdir -p "$patch_stage"
    7z x -y -o"$patch_stage" "$patch_rar" >/dev/null
    chmod -R u+w "$patch_stage"
    chmod u+rx "$patch_stage/PATCHUK_1.06/setup.exe" 2>/dev/null || true
  fi
}
