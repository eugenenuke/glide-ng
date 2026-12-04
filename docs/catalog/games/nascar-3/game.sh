# NASCAR Racing 3 (1999, Papyrus / Sierra) - glide-wine configuration
# Glide 2.x (NASCAR Racing 3.exe + 3dfxdll.dll -> glide2x.dll, 800x600 / 640x480)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/NASCAR Racing 3"
WIN_GAME_DIR="Sierra/NASCAR3"
RUN_CMD=("NASCAR Racing 3.exe")

DEFAULT_GAMESCOPE="800x600"
GAMESCOPE_ARGS=("-F" "linear")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/NASCAR3.ccd"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

INST_CMD=()
CONF_CMD=()
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Sierra OnLine\Setup\NASCAR3|Directory|REG_SZ|C:\Sierra\NASCAR3'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
RUN_CMD_640=("NASCAR Racing 3.exe")
RUN_GAMESCOPE_640="640x480"

RUN_CMD_800=("NASCAR Racing 3.exe")
RUN_GAMESCOPE_800="800x600"

RUN_CMD_voodoo3=("NASCAR Racing 3.exe")
RUN_GAMESCOPE_voodoo3="800x600"
RUN_ENV_voodoo3=("GLIDE_NG_CARD_MODEL=Voodoo3")

# === Lifecycle Hooks ==========================================================
post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local cd_root="${CDDIR:-}"
  if [[ -z "$cd_root" || ! -d "$cd_root" ]]; then
    echo "Error: NASCAR Racing 3 CD is not mounted (CDDIR empty); cannot copy nr3/ payload." >&2
    return 1
  fi
  local nr3_src
  nr3_src="$(find "$cd_root" -maxdepth 1 -iname 'nr3' -type d | head -n 1 || true)"
  if [[ -z "$nr3_src" ]]; then
    echo "Error: 'nr3/' directory not found on mounted CD (${cd_root})." >&2
    return 1
  fi
  echo "[glide-wine] Copying NASCAR Racing 3 payload from ${nr3_src} -> ${dest}..." >&2
  mkdir -p "$dest"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  cp -a "${nr3_src}/." "$dest/"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  local inf_src
  inf_src="$(find "$cd_root" -maxdepth 1 -iname 'sierra.inf' -type f | head -n 1 || true)"
  [[ -n "$inf_src" ]] && cp -f "$inf_src" "${dest}/sierra.inf"
  chmod u+w -- "${dest}/sierra.inf" 2>/dev/null || true
  # Register install path in SIERRA.INI for official v1.2.0.4 updater (n3_1204.exe)
  mkdir -p "${WINE_PREFIX}/drive_c/windows"
  printf '[NASCAR3]\r\nDirectory=C:\\Sierra\\NASCAR3\r\n' > "${WINE_PREFIX}/drive_c/windows/SIERRA.INI"
  strip_glide_dlls -r "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local rar="${PATCH_DIR}/Nascar_Racing_3_1204_patch.rar"
  [[ -f "$rar" && -d "$dest" ]] || return 0
  local stage
  stage="$(mktemp -d)"

  extract_patch "$rar" "$stage"
  local patcher
  patcher="$(find "$stage" -maxdepth 2 -iname 'n3_1204.exe' | head -n 1 || true)"
  if [[ -n "$patcher" ]]; then
    echo "[glide-wine] Launching NASCAR Racing 3 v1.2.0.4 patcher (/S)..." >&2
    (
      cd "$dest"
      env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
        "$RUNNER_WINE" "$patcher" /S
    )
  fi
  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}
