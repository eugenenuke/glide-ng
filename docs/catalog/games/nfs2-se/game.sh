# Need for Speed II: Special Edition (1997, EA) - glide-wine configuration
# Note: Non-SE Need for Speed II (March 1997) is software-only and has no 3dfx Glide support.

GAME_MEDIA_DIR="${MEDIA_DIR}/Need for Speed II SE"
WIN_GAME_DIR="NFS2SE"

# Uses a separate symlink directory (.cd_drive -> D:) with .windows-label=NFSIISE
# so NFS2SEA.EXE passes the CD check without tripping "must first install".
CDIMG=""
CD_METHOD="none"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Pin execution to core 0 to prevent SHOWDCT multi-core movie decoder races.
CPU_AFFINITY="0"

REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom'
)

# Match NFS2SEA SDB GlobalMemoryStatusLie + win98 2 GiB free-space clamp.
GAME_ENV=("WINE_LARGE_ADDRESS_AWARE=0")

# Scale 640x480 DirectDraw golden-globe frontend and 3Dfx race fullscreen cleanly.
DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("--force-grab-cursor")

# Bypasses 16-bit InstallShield / Windows ACT .sdb shims via direct CD extraction.
INST_CMD=()
PATCH_CMD=()
BINARY_PATCHES=("nfs2-se/cdstream-noterm")
RUN_CMD=("NFS2SEA.EXE")

# Alternate software renderer & DirectSound fix wrapper variants (--variant=NAME)
RUN_CMD_soft=("NFS2SEN.EXE")
RUN_WRAPPER_soft="native"

RUN_CMD_dsound=("NFS2SEA.EXE")
RUN_DLL_dsound=("dsound=n,b")

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local img="${GAME_MEDIA_DIR}/NFS2SE.bin"
  mkdir -p "$dest"

  echo "[glide-wine] Extracting NFS II SE CD payload from ${img##*/}..." >&2
  extract_iso "$img" "$dest" \
    FEDATA GAMEDATA NFS2SEA.EXE NFS2SEN.EXE EACSND.DLL SHELL.DLL DSETUP.DLL \
    INSTALL.NFS IP.EXE IP.CFG README.TXT NFS2SEA.ICO NFS2SEN.ICO

  chmod -R u+w -- "$dest"

  # Copy INSTALL.NFS verbatim to install.win (do NOT strip 3-char prefix tokens).
  if [[ -f "${dest}/install.nfs" ]]; then
    cp -f -- "${dest}/install.nfs" "${dest}/install.win"
  elif [[ -f "${dest}/INSTALL.NFS" ]]; then
    cp -f -- "${dest}/INSTALL.NFS" "${dest}/install.win"
  else
    echo "Error: INSTALL.NFS missing after CD extraction." >&2
    return 1
  fi

  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "NFSIISE"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local patch_rar="${PATCH_DIR}/nfs2se patch.rar"
  local dsound_rar="${PATCH_DIR}/Need_for_Speed_2_Special_Edition_directsound_fix.rar"
  local stage="${WINE_PREFIX}/.nfs2_patch_stage"

  rm -rf -- "$stage"
  mkdir -p "$stage" "$dest"

  if [[ -f "$patch_rar" ]]; then
    echo "[glide-wine] Applying official Dec 1997 EA patch from ${patch_rar##*/}..." >&2
    extract_patch "$patch_rar" "$stage"
    rm -f -- "${dest}/nfs2sea.exe" "${dest}/nfs2sen.exe" "${dest}/NFS2SEA.EXE" "${dest}/NFS2SEN.EXE"
    [[ -f "${stage}/nfs2sea.ex_" ]] && cp -f -- "${stage}/nfs2sea.ex_" "${dest}/NFS2SEA.EXE"
    [[ -f "${stage}/nfs2sen.ex_" ]] && cp -f -- "${stage}/nfs2sen.ex_" "${dest}/NFS2SEN.EXE"

    shopt -s nullglob
    local txt_f
    for txt_f in "${stage}"/text.*; do
      rm -f -- "${dest}/${txt_f##*/}" "${dest}/${txt_f##*/}"
      cp -f -- "$txt_f" "${dest}/${txt_f##*/}"
    done
    shopt -u nullglob
  else
    echo "Warning: NFS II SE patch archive not found: ${patch_rar}" >&2
  fi

  # Stage optional dsound.dll for '--variant=dsound' (inactive by default unless dsound=n,b).
  if [[ -f "$dsound_rar" ]]; then
    local ds_stage="${stage}/dsound"
    extract_patch "$dsound_rar" "$ds_stage"
    if [[ -f "${ds_stage}/NFS2_sound_fix/dsound.dll" ]]; then
      cp -f -- "${ds_stage}/NFS2_sound_fix/dsound.dll" "${dest}/dsound.dll"
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest"
  strip_glide_dlls "$dest"
  setup_fake_cd "$WINE_PREFIX" "d" "$dest" "NFSIISE"
}
