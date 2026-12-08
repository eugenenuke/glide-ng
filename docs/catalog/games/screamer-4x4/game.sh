# Screamer 4x4 (2000, Clever's Development / Virgin Interactive) - glide-wine configuration
# Glide 2.x (Screamer4x4_glide.exe -> glide2x.dll, 640x480 menu / 800x600 race)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Screamer 4x4"
WIN_GAME_DIR="Program Files (x86)/Virgin Interactive/Screamer 4x4"
RUN_CMD=("Screamer4x4_glide.exe")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/Screamer 4x4.iso"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# InstallShield 5 SETUP.EXE hits error -117 copying read-only CD root DLLs
# under Wine; post_install() performs a clean native extraction via unshield.
INST_CMD=()
CONF_CMD=()
PATCH_CMD=("cmd" "/c" "cd /d C:\\screamer4x4_patch && Screamer4x4Patch.exe")
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\clevers\4x4|Installpath|REG_SZ|C:\Program Files (x86)\Virgin Interactive\Screamer 4x4'
  'HKLM\Software\clevers\4x4|Language|REG_SZ|eng'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# 640x480 Glide variant (matching 640x480 gamescope output):
RUN_CMD_640=("Screamer4x4_glide.exe")
RUN_GAMESCOPE_640="640x480"

# Native Direct3D comparison baseline (bypassing Glide):
RUN_CMD_d3d=("Screamer4x4_d3d.exe")
RUN_WRAPPER_d3d="native"

# Native OpenGL comparison baseline (bypassing Glide):
RUN_CMD_gl=("Screamer4x4_gl.exe")
RUN_WRAPPER_gl="native"

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  if [[ -z "${CDDIR:-}" || ! -f "${CDDIR}/DATA1.CAB" ]]; then
    echo "[glide-wine] Error: Screamer 4x4 CD not mounted at CDDIR='${CDDIR:-}'" >&2
    return 1
  fi
  if ! command -v unshield >/dev/null 2>&1; then
    echo "[glide-wine] Error: 'unshield' is required to extract DATA1.CAB" >&2
    return 1
  fi

  echo "[glide-wine] Extracting Screamer 4x4 DATA1.CAB into ${dest}..."
  local tmpdir
  tmpdir="$(mktemp -d)"
  unshield -d "$tmpdir" x "${CDDIR}/DATA1.CAB" >/dev/null

  mkdir -p "$dest" "$dest/Cfg" "$dest/Saved" "$dest/Res" "$dest/Cache"
  chmod -R u+w "$dest"
  cp -r "${tmpdir}/data/." "$dest/"
  cp "${tmpdir}/l_eng/Language.cod" "$dest/Language.cod"
  cp "${tmpdir}/bigtextures/BigTextures.cod" "$dest/BigTextures.cod"
  rm -rf "$tmpdir"

  echo "[glide-wine] Copying Screamer 4x4 executables and DLLs from CD..."
  local f
  for f in Screamer4x4_glide.exe Screamer4x4_gl.exe Screamer4x4_d3d.exe \
           LAUNCHER.EXE MVPLR.DLL XAUDIO.DLL XA_DSOUND_OUTPUT.DLL \
           TEXTS.INI IMAGE.TGA PF.ICO; do
    if [[ -f "${CDDIR}/${f}" ]]; then
      cp "${CDDIR}/${f}" "${dest}/${f}"
    fi
  done
  chmod -R u+w "$dest"
  chmod u+rx "$dest"/*.exe "$dest"/*.EXE 2>/dev/null || true

  # Stage v1.2 patch archive if present so `./run.sh patch` works immediately
  local patch_rar="${PATCH_DIR}/Screamer_4x4_1.2_patch.rar"
  local patch_stage="${WINE_PREFIX}/drive_c/screamer4x4_patch"
  if [[ -f "$patch_rar" ]] && command -v 7z >/dev/null 2>&1; then
    echo "[glide-wine] Staging v1.2 patch into ${patch_stage}..."
    mkdir -p "$patch_stage"
    7z x -y -o"$patch_stage" "$patch_rar" >/dev/null
    chmod u+rx "$patch_stage/Screamer4x4Patch.exe"
  fi
}
