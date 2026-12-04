# Need for Speed: Porsche Unleashed (2000, EA Canada) - glide-wine configuration
# Base retail CD + Verok Combined Patch v1.1 (includes No-CD nfs5.exe + 4 bonus cars)

GAME_MEDIA_DIR="${MEDIA_DIR}/Need for Speed Porsche Unleashed"
WIN_GAME_DIR="NFSPU"

# Combined Patch v1.1 runs completely disc-free once FEData + GameData live under drive_c/NFSPU/.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Isolate X11 fullscreen via gamescope (prevents voodoo2z.dll Alt+Tab crash and confines cursor);
# 1600x1200 matches Voodoo3's max in-game Glide 3.x mode. Pass --gamescope=off / --no-gamescope to bypass.
DEFAULT_GAMESCOPE="1600x1200"
GAMESCOPE_ARGS=("-F" "linear")

# Optional folder of extra .rar/.zip/.7z bonus car packs (merged via merge_tree_ci on ./run.sh patch).
# Combined Patch v1.1 already bundles all 4 official bonus cars from Need_for_Speed_Porsche_Unleashed_Cars.rar
# (928 GTS, 959, 911 GT2, 911 GT3) plus updated nfs5.car/nfs5.prt/carcmn.fsh.
EXTRA_CARS_DIR="${EXTRA_CARS_DIR:-}"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Electronic Arts\Need For Speed - Porsche Unleashed|InstallPath|REG_SZ|C:\NFSPU'
  'HKLM\Software\Electronic Arts\Need For Speed - Porsche Unleashed|Thrash Driver|REG_SZ|voodoo2'
  'HKLM\Software\Electronic Arts\Need For Speed - Porsche Unleashed|Group|REG_SZ|3Dfx'
)

INST_CMD=()
CONF_CMD=("config.exe")
PATCH_CMD=()
RUN_CMD=("nfs5.exe")

# Resolution gamescope variants (--variant=640|800|1024|1280|1600; select matching mode in-game)
RUN_CMD_640=("nfs5.exe")
RUN_GAMESCOPE_640="640x480"
RUN_CMD_800=("nfs5.exe")
RUN_GAMESCOPE_800="800x600"
RUN_CMD_1024=("nfs5.exe")
RUN_GAMESCOPE_1024="1024x768"
RUN_CMD_1280=("nfs5.exe")
RUN_GAMESCOPE_1280="1280x1024"
RUN_CMD_1600=("nfs5.exe")
RUN_GAMESCOPE_1600="1600x1200"

# Thrash renderer comparison variants (--variant=NAME; updates nfs5.ini in pre_run)
RUN_CMD_opengl3=("nfs5.exe")
RUN_WRAPPER_opengl3="native"

RUN_CMD_opengl1=("nfs5.exe")
RUN_WRAPPER_opengl1="native"

RUN_CMD_dx7=("nfs5.exe")
RUN_WRAPPER_dx7="native"

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/Need for Speed - Porsche Unleashed (USA).bin"
  mkdir -p "$dest"

  echo "[glide-wine] Extracting NFS Porsche Unleashed CD payload (Joliet) from ${img##*/}..." >&2
  extract_iso "$img" "$dest" \
    FEData GameData drivers gimme.dll mrbupd.dll Porsche.exe PORSCHE.ICD \
    NFS5.ico fe.txt install.txt readme.txt version.txt

  chmod -R u+w -- "$dest"
  mkdir -p "${dest}/SaveData"
  if [[ -f "${dest}/install.txt" && ! -f "${dest}/install.win" ]]; then
    cp -f -- "${dest}/install.txt" "${dest}/install.win"
  fi
  strip_glide_dlls --recursive "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local patch_rar="${PATCH_DIR}/Need_for_Speed_Porshe_Unleashed_Combined_Patch.rar"
  local stage="${WINE_PREFIX}/.nfs5_patch_stage"

  if [[ ! -f "$patch_rar" ]]; then
    echo "Error: NFS Porsche Combined Patch not found: ${patch_rar}" >&2
    return 1
  fi

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"

  echo "[glide-wine] Merging Combined Patch v1.1 (incl. 928/959/GT2/GT3 bonus cars)..." >&2
  extract_patch "$patch_rar" "$stage"
  if [[ -d "${stage}/NFS5_Combined_Patch/Copy" ]]; then
    merge_tree_ci "${stage}/NFS5_Combined_Patch/Copy" "$dest"
  else
    echo "Error: expected NFS5_Combined_Patch/Copy inside ${patch_rar}." >&2
    rm -rf -- "$stage"
    return 1
  fi
  rm -rf -- "$stage"

  # Remove Combined Patch's bundled nGlide glide3x.dll (and any stale root copy) so glide-ng injects cleanly.
  strip_glide_dlls --recursive "$dest"

  # Optional custom car packs (.rar/.zip/.7z matching GameData/ + FEData/ structure)
  if [[ -n "$EXTRA_CARS_DIR" && -d "$EXTRA_CARS_DIR" ]]; then
    shopt -s nullglob
    local car_arc car_stage="${WINE_PREFIX}/.nfs5_car_stage"
    for car_arc in "$EXTRA_CARS_DIR"/*.rar "$EXTRA_CARS_DIR"/*.zip "$EXTRA_CARS_DIR"/*.7z; do
      echo "[glide-wine] Merging extra car pack: ${car_arc##*/}..." >&2
      rm -rf -- "$car_stage"
      extract_patch "$car_arc" "$car_stage"
      merge_tree_ci "$car_stage" "$dest"
    done
    shopt -u nullglob
    rm -rf -- "$car_stage"
  fi

  # Configure nfs5.ini for glide3x + multi-core Software SIMD headroom.
  local ini="${dest}/nfs5.ini"
  set_ini_key "$ini" "NFS5" "Language" "english"
  set_ini_key "$ini" "NFS5" "ThrashDriver" "glide3x"
  set_ini_key "$ini" "NFS5" "WindowedMode" "0"
  set_ini_key "$ini" "NFS5" "SingleProcAffinity" "0"

  chmod -R u+w -- "$dest"
}

pre_run() {
  local ini="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}/nfs5.ini"
  [[ -f "$ini" ]] || return 0
  case "${ACTIVE_VARIANT:-}" in
    opengl3|opengl1|dx7)
      set_ini_key "$ini" "NFS5" "ThrashDriver" "$ACTIVE_VARIANT"
      ;;
    *)
      set_ini_key "$ini" "NFS5" "ThrashDriver" "glide3x"
      ;;
  esac
}
