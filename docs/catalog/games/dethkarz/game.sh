# Dethkarz (1998, Beam Software / Melbourne House)
# Retail CD (Glide 2.x -> Device Libraries/Vertigo 3Dfx (Glide 2).dll -> glide2x.dll)

GAME_MEDIA_DIR="${MEDIA_DIR}/3DFX/Dethkarz"
WIN_GAME_DIR="Games/Dethkarz"

# Mixed-mode Nero .nrg (210 MB data + 535 MB Redbook CD-Audio tracks, loaded via CDEmu).
CDIMG="${GAME_MEDIA_DIR}/dethkarz.nrg"
CD_METHOD="cdemu"

# Gamescope stalls on the DirectDraw intro -> Glide 2.x transition; run natively.
DEFAULT_GAMESCOPE=""

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
  'HKLM\SOFTWARE\Melbourne House\Dethkarz|Install Path|REG_SZ|C:\Games\Dethkarz'
  'HKLM\SOFTWARE\Melbourne House\Dethkarz|Install Type|REG_SZ|Full'
)

INST_CMD=()
PATCH_CMD=()
CONF_CMD=("Dethkarz.exe")
RUN_CMD=("Dethkarz.exe")

# Native comparison variants (--variant=d3d | --variant=soft)
# Clears cached Device key in pre_run() so the Select 3D Graphics Driver dialog opens cleanly.
RUN_CMD_d3d=("Dethkarz.exe")
RUN_WRAPPER_d3d="native"

RUN_CMD_soft=("Dethkarz.exe")
RUN_WRAPPER_soft="native"

pre_run() {
  local need_reset=0
  if [[ "${ACTIVE_VARIANT:-}" == "d3d" || "${ACTIVE_VARIANT:-}" == "soft" ]]; then
    need_reset=1
  elif [[ -f "${WINE_PREFIX}/system.reg" ]] && \
       grep -qi 'Melbourne House\\\\Dethkarz\\\\Device' "${WINE_PREFIX}/system.reg" && \
       ! grep -A3 -i 'Melbourne House\\\\Dethkarz\\\\Device' "${WINE_PREFIX}/system.reg" | grep -qi '33,44,66,78'; then
    # Cached device is non-3Dfx (e.g. left over from --variant=d3d or --variant=soft);
    # clear it so the Select 3D Graphics Driver dialog reopens for Glide.
    need_reset=1
  fi
  if (( need_reset )); then
    local wenv=(env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"})
    "${wenv[@]}" "$RUNNER_WINE" reg delete 'HKLM\SOFTWARE\Melbourne House\Dethkarz\Device' /f /reg:32 >/dev/null 2>&1 || true
    "${wenv[@]}" "$RUNNER_WINE" reg delete 'HKLM\SOFTWARE\Melbourne House\Dethkarz\Device' /f >/dev/null 2>&1 || true
  fi
}

post_install() {
  local root="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local nrg="${GAME_MEDIA_DIR}/dethkarz.nrg"
  local stage="${WINE_PREFIX}/.dethkarz_cd_stage"

  rm -rf -- "$stage"
  mkdir -p "$root/Data" "$stage/cab" "$stage/cd_data"
  chmod -R u+w -- "$root" 2>/dev/null || true

  echo "[glide-wine] Extracting Dethkarz CD payload (7z + extract_installshield)..." >&2
  7z x -y -o"$stage/cab" "$nrg" DATA1.CAB >/dev/null
  extract_installshield "$stage/cab/DATA1.CAB" "$root" "Dethkarz Main Files"
  extract_installshield "$stage/cab/DATA1.CAB" "$root/Data" "Data"

  # Copy full CD DATA/ (DETHKARZ.DKZ + FMV/*.VBC) for fast hard-drive loading
  7z x -y -o"$stage/cd_data" "$nrg" DATA >/dev/null
  [[ -d "$stage/cd_data/DATA" ]] && merge_tree_ci "$stage/cd_data/DATA" "$root/Data"

  rm -rf -- "$stage"
  chmod -R u+w -- "$root"
  strip_glide_dlls "$root"
}
