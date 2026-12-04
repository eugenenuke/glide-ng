# Half-Life (1998, Valve / Sierra) - glide-wine game configuration
# 3dfx MiniGL (gldrv/3dfxgl.dll -> glide2x.dll), retail v1.0.0.5 -> v1.1.1.0

GAME_MEDIA_DIR="${MEDIA_DIR}/Half Life"
WIN_GAME_DIR="Sierra/Half-Life"
CDIMG="${GAME_MEDIA_DIR}/HALF_LIFE.cue"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

# Isolate X11 fullscreen menus/dialogs via gamescope (prevents Esc submenu shrink/focus loss);
# pass --gamescope=off / --no-gamescope to bypass, or -w for windowed gamescope.
DEFAULT_GAMESCOPE="800x600"

# Optional HD pack (Blue Shift models/sounds): uncomment and run ./run.sh patch --extract (or copy patches/valve into drive_c/Sierra/Half-Life/)
# PATCH_ARCHIVE="${PATCH_DIR}/Half_Life_HD.rar"

# Alternate user-provided retail keys (13 digits, stripped of hyphens):
#   2118325034288
#   1374653317652
REG_KEYS=(
  'HKCU\Software\Valve\Half-Life\Settings|InstallPath|REG_SZ|C:\Sierra\Half-Life'
  'HKCU\Software\Valve\Half-Life\Settings|Key|REG_SZ|2480022348064'
  'HKCU\Software\Valve\Half-Life\Settings|EngineGLDriver|REG_SZ|gldrv\3dfxgl.dll'
  'HKCU\Software\Valve\Half-Life\Settings|EngineMode|REG_DWORD|2'
  'HKCU\Software\Valve\Half-Life\Settings|ScreenWidth|REG_DWORD|800'
  'HKCU\Software\Valve\Half-Life\Settings|ScreenHeight|REG_DWORD|600'
  'HKCU\Software\Valve\Half-Life\Settings|ScreenBPP|REG_DWORD|16'
  'HKLM\Software\Valve\Half-Life|InstallPath|REG_SZ|C:\Sierra\Half-Life'
  'HKLM\Software\Valve\Half-Life|InstalledVersion|REG_SZ|1.00.742'
  'HKLM\Software\Sierra OnLine\Setup\HALFLIFE|Directory|REG_SZ|C:\Sierra\Half-Life'
  # Optional: disable unused Wine Bluetooth/USB enumerators (requires `./run.sh reg` once;
  # host USB mice and Bluetooth audio via PipeWire/PulseAudio are unaffected):
  # 'HKLM\System\CurrentControlSet\Services\winebth|Start|REG_DWORD|4'
  # 'HKLM\System\CurrentControlSet\Services\wineusb|Start|REG_DWORD|4'
)

# SETUP.EXE on CD is a 16-bit NE InstallShield 5 stub (unsupported in Wine64 WoW64);
# post_install() unpacks data1.cab directly with unshield.
INST_CMD=()
PATCH_CMD=("${PATCH_DIR}/hl1110.exe" "/s")
RUN_CMD=("hl.exe" "-gl" "-width" "800" "-height" "600" "-bpp" "16" "-console")

# Clamp GlobalMemoryStatus() dwTotalPhys to 2 GiB - 1 (0x7fffffff); hl.exe checks
# dwTotalPhys >= 15 MiB with a signed compare, so 4 GiB-1 (0xffffffff) reads as -0.00K.
GAME_ENV=("WINE_LARGE_ADDRESS_AWARE=0")

# Resolution & renderer variants (--variant=NAME)
RUN_CMD_640=("hl.exe" "-gl" "-width" "640" "-height" "480" "-bpp" "16" "-console")
RUN_GAMESCOPE_640="640x480"
RUN_CMD_1024=("hl.exe" "-gl" "-width" "1024" "-height" "768" "-bpp" "16" "-console")
RUN_GAMESCOPE_1024="1024x768"
RUN_CMD_1280=("hl.exe" "-gl" "-width" "1280" "-height" "1024" "-bpp" "16" "-console")
RUN_GAMESCOPE_1280="1280x1024"
RUN_CMD_1600=("hl.exe" "-gl" "-width" "1600" "-height" "1200" "-bpp" "16" "-console")
RUN_GAMESCOPE_1600="1600x1200"

RUN_CMD_native_gl=("hl.exe" "-gl" "-width" "800" "-height" "600" "-bpp" "16" "-console")
RUN_WRAPPER_native_gl="native"
RUN_ENV_native_gl=("MESA_EXTENSION_MAX_YEAR=1999" "__GL_ExtensionStringVersion=17700")

RUN_CMD_soft=("hl.exe" "-soft" "-width" "640" "-height" "480" "-bpp" "16" "-console")
RUN_GAMESCOPE_soft="640x480"
RUN_WRAPPER_soft="native"

RUN_CMD_d3d=("hl.exe" "-d3d" "-width" "800" "-height" "600" "-bpp" "16" "-console")
RUN_WRAPPER_d3d="native"

post_install() {
  local dest_c="${WINE_PREFIX}/drive_c"
  local dest="${dest_c}/${WIN_GAME_DIR}"
  mkdir -p "$dest"

  if [[ -n "${CDDIR:-}" && -f "${CDDIR}/data1.cab" ]]; then
    echo "[glide-wine] Extracting Half-Life files from ${CDDIR}/data1.cab via unshield..." >&2
    extract_installshield "${CDDIR}/data1.cab" "$dest" \
      "Executable" "Half-Life Program Files" "Half-Life PAK File"
  else
    echo "Error: data1.cab not found in mounted CD (${CDDIR:-<unset>}); cannot extract Half-Life." >&2
    return 1
  fi

  write_crlf_file "${dest_c}/windows/SIERRA.INI" <<'EOF'
[Sierra]
SierraDir=C:\Sierra
[Half-Life]
InstallPath=C:\Sierra\Half-Life
CDPath=D:\
EOF

  write_crlf_file "${dest}/gldrv/drvmap.txt" <<'EOF'
Default Default
gldrv/3dfxgl.dll 3Dfx Mini Driver
EOF

  chmod -R u+w "$dest"
  strip_glide_dlls "$dest"
}

pre_patch() {
  if [[ ! -f "${PATCH_DIR}/hl1110.exe" && -f "${PATCH_DIR}/Half_Life_1110_patch.rar" ]]; then
    extract_patch "${PATCH_DIR}/Half_Life_1110_patch.rar" "${PATCH_DIR}"
  fi
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  mkdir -p "${dest}/gldrv"
  write_crlf_file "${dest}/gldrv/drvmap.txt" <<'EOF'
Default Default
gldrv/3dfxgl.dll 3Dfx Mini Driver
EOF
  strip_glide_dlls "$dest"
}

pre_run() {
  [[ -n "${RUNNER_WINE:-}" && -x "$RUNNER_WINE" ]] || return 0
  local reg_key='HKCU\Software\Valve\Half-Life\Settings'
  local wine_env=("WINEPREFIX=${WINE_PREFIX}")
  [[ -n "${RUNNER_WINESERVER:-}" ]] && wine_env+=("WINESERVER=${RUNNER_WINESERVER}")

  case "${ACTIVE_VARIANT:-}" in
    native_gl)
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineGLDriver /t REG_SZ /d 'Default' /f >/dev/null 2>&1 || true
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineMode /t REG_DWORD /d 2 /f >/dev/null 2>&1 || true
      ;;
    soft)
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineMode /t REG_DWORD /d 0 /f >/dev/null 2>&1 || true
      ;;
    d3d)
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineMode /t REG_DWORD /d 1 /f >/dev/null 2>&1 || true
      ;;
    *)
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineGLDriver /t REG_SZ /d 'gldrv\3dfxgl.dll' /f >/dev/null 2>&1 || true
      env "${wine_env[@]}" "$RUNNER_WINE" reg add "$reg_key" /v EngineMode /t REG_DWORD /d 2 /f >/dev/null 2>&1 || true
      ;;
  esac
}
