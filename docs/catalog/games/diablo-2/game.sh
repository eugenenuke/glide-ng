# Diablo II + Lord of Destruction (2000/2001, Blizzard North) - glide-wine configuration
# Supports:
#   - Fresh install: 3-disc Diablo II Full Install -> optional LoD expansion -> v1.13d No-CD
#   - In-place upgrade: if Diablo II is already installed without LoD, `./run.sh install`
#     stages only the LoD disc and runs LODPatch_113d.exe on top of the existing install.

GAME_MEDIA_DIR="${MEDIA_DIR}/Diablo II"
LOD_MEDIA_DIR="${MEDIA_DIR}/Diablo II. Lord of Destruction"
LOD_IMG="${LOD_MEDIA_DIR}/DiabloII_LoD_Expansion_Disk.img"
WIN_GAME_DIR="Diablo II"

# v1.13d runs disc-free once d2music.mpq/d2video.mpq (+ d2xmusic.mpq/d2xvideo.mpq for LoD)
# live in drive_c/Diablo II/.
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"
LOD_PATCH_DIR="${LOD_MEDIA_DIR}/patches"

# Uncomment if XWayland fullscreen menu/focus switching causes issues on Wayland:
# DEFAULT_GAMESCOPE="800x600"

# Reference retail keys provided by user (entered during Blizzard install.exe GUI;
# install.exe encrypts keys into MPQs rather than the registry):
#   Base D2 : 2P8D-897Z-BNNJ-PJRM | EBPE-F7XN-9HWC-K97K | 496B-6N7G-RCV4-27EN
#   LoD Exp : FX7D-82PH-FTWB-2BR2
REG_KEYS=(
  # Wine 10 workaround: prevents Fog.dll startup crash (0x6FF61AFB)
  'HKCU\Software\Wine|Version|REG_SZ|winxp'
  'HKLM\Software\Wine\Drives|m:|REG_SZ|cdrom'
  'HKCU\Software\Blizzard Entertainment\Diablo II|InstallPath|REG_SZ|C:\Diablo II'
  'HKCU\Software\Blizzard Entertainment\Diablo II|Save Path|REG_SZ|C:\Diablo II\save\'
  'HKCU\Software\Blizzard Entertainment\Diablo II\VideoConfig|Render|REG_DWORD|3'
)

_d2_has_file_ci() {
  local dir="$1" want="$2"
  [[ -d "$dir" ]] || return 1
  find "$dir" -maxdepth 1 -type f -iname "$want" -print -quit 2>/dev/null | grep -q .
}

_d2_find_file_ci() {
  local dir="$1" want="$2"
  [[ -d "$dir" ]] || return 1
  find "$dir" -maxdepth 1 -type f -iname "$want" -print -quit 2>/dev/null
}

D2_INSTALL_DIR="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
D2_INSTALL_MODE="full"
if [[ -f "${D2_INSTALL_DIR}/Game.exe" && -f "$LOD_IMG" ]]; then
  D2_INSTALL_MODE="lod_upgrade"
fi

if [[ "$D2_INSTALL_MODE" == "lod_upgrade" ]]; then
  INST_CMD=("M:\\INSTALL.EXE")
else
  INST_CMD=("M:\\install.exe")
fi

CONF_CMD=("D2VidTst.exe")

# Auto-select LoD v1.13d vs Classic v1.13d (modular D2Glide.dll -> glide3x.dll)
if _d2_has_file_ci "$D2_INSTALL_DIR" "d2exp.mpq"; then
  PATCH_CMD=("${LOD_PATCH_DIR}/LODPatch_113d.exe")
else
  PATCH_CMD=("${PATCH_DIR}/D2Patch_113d.exe")
fi

RUN_CMD=("Game.exe" "-3dfx")

# Alternate native engine comparison variants (--variant=NAME)
RUN_CMD_ddraw=("Game.exe" "-ddraw")
RUN_WRAPPER_ddraw="native"

RUN_CMD_d3d=("Game.exe" "-d3d")
RUN_WRAPPER_d3d="native"

RUN_CMD_gdi=("Game.exe" "-w")
RUN_WRAPPER_gdi="native"

_stage_lod_disc() {
  local lod_stage="${WINE_PREFIX}/.d2_lod_stage"
  if [[ ! -f "$LOD_IMG" ]]; then
    echo "Error: Lord of Destruction disc image not found: ${LOD_IMG}" >&2
    return 1
  fi
  if ! _d2_has_file_ci "$lod_stage" "d2exp.mpq" || ! _d2_has_file_ci "$lod_stage" "install.exe"; then
    echo "[glide-wine] Staging Diablo II: Lord of Destruction disc into ${lod_stage}..." >&2
    rm -rf -- "$lod_stage"
    mkdir -p "$lod_stage"
    extract_iso "$LOD_IMG" "$lod_stage" \
      autorun.inf binkw32.dll d2com_01.exe d2exp.mpq d2x.ico \
      d2xmusic.mpq d2xtalk.mpq d2xvideo.mpq install.exe setup.exe \
      setup.mpq support xreadme.htm
  fi
  printf 'EXPANSION\n' > "${lod_stage}/.windows-label"
  mkdir -p "${WINE_PREFIX}/dosdevices"
  ln -sfn "$lod_stage" "${WINE_PREFIX}/dosdevices/m:"

  local lod_key="FX7D-82PH-FTWB-2BR2"
  if [[ -f "${LOD_MEDIA_DIR}/sn.txt" ]]; then
    lod_key="$(tr -d '\r\n' < "${LOD_MEDIA_DIR}/sn.txt")"
  fi
  cat >&2 <<EOF
[glide-wine] Diablo II: Lord of Destruction installer prompts:
  1. Expansion Key: ${lod_key}
  2. Confirm existing C:\\Diablo II path when prompted.
  3. Skip DirectX / Video Test at the end (glide-ng + VideoConfig\\Render=3 handles both).
EOF
}

_finalize_lod_install() {
  local lod_stage="${WINE_PREFIX}/.d2_lod_stage"
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"

  if ! _d2_has_file_ci "$dest" "d2exp.mpq"; then
    echo "Warning: d2exp.mpq not found in ${dest} (LoD installer may have been cancelled)." >&2
    return 1
  fi

  local mpq src_mpq
  for mpq in d2xmusic.mpq d2xvideo.mpq; do
    if ! _d2_has_file_ci "$dest" "$mpq"; then
      src_mpq="$(_d2_find_file_ci "$lod_stage" "$mpq" || true)"
      if [[ -n "$src_mpq" && -f "$src_mpq" ]]; then
        echo "[glide-wine] Copying ${mpq} for official LoD v1.13d No-CD play..." >&2
        cp -f -- "$src_mpq" "${dest}/${mpq}"
      fi
    fi
  done

  rm -rf -- "$lod_stage"
  if [[ -L "${WINE_PREFIX}/dosdevices/m:" ]]; then
    rm -f -- "${WINE_PREFIX}/dosdevices/m:"
  fi

  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
  cmd_reg

  # Switch upcoming auto-patch step to LoD v1.13d
  if [[ -f "${LOD_PATCH_DIR}/LODPatch_113d.exe" ]]; then
    PATCH_CMD=("${LOD_PATCH_DIR}/LODPatch_113d.exe")
  fi
}

pre_install() {
  if [[ "$D2_INSTALL_MODE" == "lod_upgrade" ]]; then
    _stage_lod_disc
    return 0
  fi

  local stage="${WINE_PREFIX}/.d2_install_stage"
  local cd1="${GAME_MEDIA_DIR}/DiabloII_CD1_Install_Disk.img"
  local cd2="${GAME_MEDIA_DIR}/DiabloII_CD2_Play_Disk.img"
  local cd3="${GAME_MEDIA_DIR}/DiabloII_CD3_Cinematics_Disk.img"

  if [[ ! -f "${stage}/d2video.mpq" || ! -f "${stage}/setup.mpq" ]]; then
    echo "[glide-wine] Staging Diablo II CD1/CD2/CD3 into ${stage} (zero disc swaps)..." >&2
    rm -rf -- "$stage"
    mkdir -p "$stage"
    extract_iso "$cd1" "$stage" \
      autorun.inf binkw32.dll d2data.mpq d2readme.htm d2sfx.mpq d2speech.mpq \
      diabloii.ico install.exe setup.exe setup.mpq support
    extract_iso "$cd2" "$stage" d2char.mpq d2music.mpq playd2.mpq
    extract_iso "$cd3" "$stage" d2video.mpq
  fi

  mkdir -p "${WINE_PREFIX}/dosdevices"
  ln -sfn "$stage" "${WINE_PREFIX}/dosdevices/m:"

  cat >&2 <<'EOF'
[glide-wine] Diablo II interactive installer prompts (keys not saved until Finish):
  1. Keys: 2P8D-897Z-BNNJ-PJRM  |  EBPE-F7XN-9HWC-K97K  |  496B-6N7G-RCV4-27EN
  2. Choose: Full Install  (zero CD-swap prompts: CD1+CD2+CD3 are pre-staged on M:\)
  3. Destination: C:\Diablo II  (if left at Program Files, post_install moves it automatically)
  4. Skip DirectX / Video Test at the end (glide-ng + VideoConfig\Render=3 handles both).
EOF
}

post_install() {
  if [[ "$D2_INSTALL_MODE" == "lod_upgrade" ]]; then
    _finalize_lod_install
    return $?
  fi

  local stage="${WINE_PREFIX}/.d2_install_stage"
  local dest_c="${WINE_PREFIX}/drive_c"
  local dest="${dest_c}/${WIN_GAME_DIR}"
  local found_dir="" cand

  for cand in "$dest" "${dest_c}/Program Files (x86)/Diablo II" "${dest_c}/Program Files/Diablo II"; do
    if [[ -f "${cand}/Game.exe" ]]; then
      found_dir="$cand"
      break
    fi
  done

  if [[ -z "$found_dir" ]]; then
    echo "Error: Game.exe not found after installer exited (did you cancel installation?)." >&2
    echo "  Staged media remains at ${stage} for retry." >&2
    return 1
  fi

  if [[ "$found_dir" != "$dest" ]]; then
    echo "[glide-wine] Relocating Diablo II install from '${found_dir}' -> '${dest}'..." >&2
    mkdir -p "$dest"
    cp -a "${found_dir}/." "$dest/"
    rm -rf -- "$found_dir"
  fi

  local mpq
  for mpq in d2music.mpq d2video.mpq; do
    if [[ ! -f "${dest}/${mpq}" && -f "${stage}/${mpq}" ]]; then
      echo "[glide-wine] Copying ${mpq} for official v1.13d No-CD play..." >&2
      cp -f -- "${stage}/${mpq}" "${dest}/${mpq}"
    fi
  done

  mkdir -p "${dest}/save"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"

  # Remove ~1.5 GB 3-disc install stage and temporary M: link now that files are in place
  rm -rf -- "$stage"
  if [[ -L "${WINE_PREFIX}/dosdevices/m:" ]]; then
    rm -f -- "${WINE_PREFIX}/dosdevices/m:"
  fi

  # Re-apply Wine winxp + InstallPath + Save Path + VideoConfig\Render=3 before LoD / v1.13d patch
  cmd_reg

  # Chain Lord of Destruction expansion automatically on fresh installs if disc image is present
  if [[ -f "$LOD_IMG" ]]; then
    _stage_lod_disc
    run_wine_cmd "install" "$WINE_PREFIX" 0 "M:\\INSTALL.EXE"
    _finalize_lod_install || true
  fi
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "${dest}/save"
  strip_glide_dlls "$dest"
  cmd_reg
}
