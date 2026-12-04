# Pandemonium! (1997, Crystal Dynamics) - glide-wine game configuration

GAME_MEDIA_DIR="${MEDIA_DIR}/Pandemonium"
WIN_GAME_DIR="PANDY"
CDIMG="${GAME_MEDIA_DIR}/Pandemonium.cue"

REG_KEYS=(
  'HKCU\Software\Crystal Dynamics\Pandemonium|CDPath|REG_SZ|D:\'
  'HKCU\Software\Crystal Dynamics\Pandemonium|KbdControls|REG_BINARY|48504B4D1D392D2C1C3B4501'
  'HKLM\Software\Crystal Dynamics\Pandemonium\1.00|CDPath|REG_SZ|D:\'
  'HKLM\System\CurrentControlSet\Services\winebus|EnableHidraw|REG_DWORD|0'
  'HKLM\System\CurrentControlSet\Services\winebus|DisableHidraw|REG_DWORD|1'
  'HKLM\System\CurrentControlSet\Services\winebus|Enable SDL|REG_DWORD|1'
  'HKLM\System\CurrentControlSet\Services\winebus|Map Controllers|REG_DWORD|1'
)

GAME_ENV=(
  'SDL_GAMECONTROLLERCONFIG=05008fe54c050000cc09000000006800,PS4 Controller,a:b0,b:b1,back:b4,guide:b5,leftshoulder:b9,leftstick:b7,lefttrigger:a4,-leftx:h0.8,+leftx:h0.2,-lefty:h0.1,+lefty:h0.4,rightshoulder:b10,rightstick:b8,righttrigger:a5,rightx:a2,righty:a3,start:b6,x:b2,y:b3,touchpad:b11,platform:Linux,'
)

RUN_CMD=("PANDY3.EXE")

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "$dest"

  if [[ -n "${CDDIR:-}" && -d "$CDDIR" ]]; then
    cp -R "${CDDIR}/charles" "$dest/"
    cp "${CDDIR}"/*.pkg "${CDDIR}"/*.avi "${CDDIR}/charles.exe" "${CDDIR}/readme.txt" "${CDDIR}/xanlib.dll" "$dest/"
    cp "${CDDIR}/full3.cnf" "${dest}/resource.cnf"
  else
    echo "Warning: CDDIR is unavailable; skipped copying Pandemonium game files from CD." >&2
  fi

  chmod -R u+w "$dest"
  strip_glide_dlls "$dest"
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local exe="${GAME_MEDIA_DIR}/PANDY3.EXE"
  if [[ -f "$exe" ]]; then
    mkdir -p "$dest"
    backup_file "${dest}/PANDY3.EXE"
    cp "$exe" "${dest}/PANDY3.EXE"
    chmod u+w "${dest}/PANDY3.EXE"
  fi
  strip_glide_dlls "$dest"
}
