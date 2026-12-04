# Cyber Gladiators (1997, Sierra On-Line) - glide-wine game configuration

GAME_MEDIA_DIR="${MEDIA_DIR}/Cyber Gladiators"
WIN_GAME_DIR="cyber"
CDIMG="${GAME_MEDIA_DIR}/CyberGladiators.cue"

REG_KEYS=(
  'HKLM\Software\Sierra On-Line\CyberGladiators|Source|REG_SZ|D:\'
  'HKLM\Software\Sierra On-Line\CyberGladiators|Dest|REG_SZ|C:\SIERRA\CYBER\'
  'HKLM\System\CurrentControlSet\Services\winebus|EnableHidraw|REG_DWORD|0'
  'HKLM\System\CurrentControlSet\Services\winebus|DisableHidraw|REG_DWORD|1'
  'HKLM\System\CurrentControlSet\Services\winebus|Enable SDL|REG_DWORD|1'
  'HKLM\System\CurrentControlSet\Services\winebus|Map Controllers|REG_DWORD|1'
)

GAME_ENV=(
  'SDL_GAMECONTROLLERCONFIG=05008fe54c050000cc09000000006800,PS4 Controller,a:b0,b:b1,back:b4,guide:b5,leftshoulder:b9,leftstick:b7,lefttrigger:a4,-leftx:h0.8,+leftx:h0.2,-lefty:h0.1,+lefty:h0.4,rightshoulder:b10,rightstick:b8,righttrigger:a5,rightx:a2,righty:a3,start:b6,x:b2,y:b3,touchpad:b11,platform:Linux,'
)

RUN_CMD=("CYBER.EXE")

post_install() {
  local dest_c="${WINE_PREFIX}/drive_c"
  local dest="${dest_c}/${WIN_GAME_DIR}"
  mkdir -p "$dest_c" "${dest_c}/windows"

  if [[ -n "${CDDIR:-}" && -d "${CDDIR}/cyber" ]]; then
    cp -R "${CDDIR}/cyber" "${dest_c}/"
  elif [[ -n "${CDDIR:-}" && -d "${CDDIR}/CYBER" ]]; then
    mkdir -p "$dest"
    cp -R "${CDDIR}/CYBER"/* "${dest}/"
  else
    echo "Warning: CDDIR is unavailable; skipped copying Cyber Gladiators game files from CD." >&2
  fi

  write_crlf_file "${dest_c}/windows/SIERRA.INI" <<'EOF'
[Config]
CDROM=4
CPU=Pentium-200 Mhz
EOF

  if [[ -d "$dest" ]]; then
    chmod -R u+w "$dest"
    strip_glide_dlls "$dest"
  fi
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local exe="${GAME_MEDIA_DIR}/CYBER.EXE"
  if [[ -f "$exe" ]]; then
    mkdir -p "$dest"
    backup_file "${dest}/CYBER.EXE"
    cp "$exe" "${dest}/CYBER.EXE"
    chmod u+w "${dest}/CYBER.EXE"
  fi
  strip_glide_dlls "$dest"
}
