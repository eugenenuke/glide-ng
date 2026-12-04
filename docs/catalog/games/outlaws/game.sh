# Outlaws (1997, LucasArts) - glide-wine configuration
# Glide 2.x (LECGL23.DLL -> glide2x.dll, recommended) & Glide 2.11 (LECGLIDE.DLL -> glide.dll)

# === Common Settings (edit these first) =======================================
GAME_MEDIA_DIR="${MEDIA_DIR}/Outlaws"
WIN_GAME_DIR="Outlaws"
RUN_CMD=("olwin.exe")

DEFAULT_GAMESCOPE="640x480"
GAMESCOPE_ARGS=("-F" "linear" "--force-grab-cursor")

# === Prefix, Media & Patching =================================================
CDIMG="${GAME_MEDIA_DIR}/OUTLAWS_CD1.mds"
CD_METHOD="auto"
PATCH_DIR="${GAME_MEDIA_DIR}/patches"

INST_CMD=()
CONF_CMD=("olcfg.exe")
PATCH_CMD=()
SHELL_CMD=()

# === Registry & Winetricks ====================================================
# Outlaws reads Display Width, Display Height, and SafeExit as REG_SZ strings
# (NOT REG_DWORD — REG_DWORD triggers an immediate memory.c Line: 653 crash).
REG_KEYS=(
  'HKCU\Software\Wine|Version|REG_SZ|win98'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Driver|REG_SZ|LECGL23.DLL'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Width|REG_SZ|640'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Height|REG_SZ|480'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.0|SafeExit|REG_SZ|YUP'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Driver|REG_SZ|LECGL23.DLL'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Width|REG_SZ|640'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Height|REG_SZ|480'
  'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.1|SafeExit|REG_SZ|YUP'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Driver|REG_SZ|LECGL23.DLL'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Width|REG_SZ|640'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.0|Display Height|REG_SZ|480'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.0|SafeExit|REG_SZ|YUP'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Driver|REG_SZ|LECGL23.DLL'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Width|REG_SZ|640'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.1|Display Height|REG_SZ|480'
  'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.1|SafeExit|REG_SZ|YUP'
)

# === Optional Multi-Variant Overrides (--variant=NAME) ========================
# Glide 2.11 (LECGLIDE.DLL -> glide.dll): use alongside --preset=glide211
RUN_CMD_glide211=("olwin.exe")
RUN_GAMESCOPE_glide211="640x480"

RUN_CMD_512=("olwin.exe")
RUN_GAMESCOPE_512="512x384"

# === Lifecycle Hooks ==========================================================
pre_run() {
  local drv="LECGL23.DLL" w="640" h="480"
  case "${OPT_VARIANT:-}" in
    glide211) drv="LECGLIDE.DLL" ;;
    512)      w="512"; h="384" ;;
  esac
  local rk
  for rk in \
    'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.0' \
    'HKCU\Software\LucasArts Entertainment Company\Outlaws\v1.1' \
    'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.0' \
    'HKLM\Software\LucasArts Entertainment Company\Outlaws\v1.1'; do
    env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
      "$RUNNER_WINE" reg add "$rk" /v 'Display Driver' /t REG_SZ /d "$drv" /f >/dev/null 2>&1 || true
    env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
      "$RUNNER_WINE" reg add "$rk" /v 'Display Width'  /t REG_SZ /d "$w"   /f >/dev/null 2>&1 || true
    env "WINEPREFIX=${WINE_PREFIX}" ${RUNNER_WINESERVER:+"WINESERVER=${RUNNER_WINESERVER}"} \
      "$RUNNER_WINE" reg add "$rk" /v 'Display Height' /t REG_SZ /d "$h"   /f >/dev/null 2>&1 || true
  done
}

post_install() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  local cd_root="${CDDIR:-}"
  if [[ -z "$cd_root" || ! -d "$cd_root" ]]; then
    echo "Error: Outlaws CD1 is not mounted (CDDIR empty); cannot copy OUTLAWS/ payload." >&2
    return 1
  fi
  local ol_src
  ol_src="$(find "$cd_root" -maxdepth 1 -iname 'OUTLAWS' -type d | head -n 1 || true)"
  if [[ -z "$ol_src" ]]; then
    echo "Error: 'OUTLAWS/' directory not found on mounted CD (${cd_root})." >&2
    return 1
  fi
  echo "[glide-wine] Copying Outlaws payload from ${ol_src} -> ${dest}..." >&2
  mkdir -p "$dest"
  cp -a "${ol_src}/." "$dest/"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}

_outlaws_unpack_pftw() {
  local exe="$1" out_dir="$2"
  python3 - "$exe" "$out_dir" <<'PY'
import os, struct, sys, zlib

exe, out_dir = sys.argv[1], sys.argv[2]
skip = {
    "setup.exe", "setup.ini", "setup.ins", "_inst32i.ex_",
    "_isdel.exe", "_setup.dll", "_setup.lib", "autorun.inf",
}
data = open(exe, "rb").read()
pos = 0
extracted = 0
while True:
    idx = data.find(b"PK\x03\x04", pos)
    if idx < 0 or idx + 30 > len(data):
        break
    ver, flags, method, mtime, mdate, crc, csz, usz, nlen, elen = struct.unpack_from("<HHHHHIIIHH", data, idx + 4)
    name_start = idx + 30
    data_start = name_start + nlen + elen
    if nlen == 0 or nlen > 260 or method not in (0, 8) or data_start + csz > len(data):
        pos = idx + 4
        continue
    name = data[name_start : name_start + nlen].decode("latin1", "replace").replace("\\", "/")
    base = os.path.basename(name)
    pos = data_start + csz
    if not base or base.lower() in skip:
        continue
    comp = data[data_start : data_start + csz]
    raw = comp if method == 0 else zlib.decompress(comp, -15)
    if (zlib.crc32(raw) & 0xFFFFFFFF) != crc or len(raw) != usz:
        raise RuntimeError(f"CRC/size mismatch for {base} in {exe}")
    with open(os.path.join(out_dir, base), "wb") as f:
        f.write(raw)
    extracted += 1
if extracted == 0:
    raise RuntimeError(f"No PKZIP payload entries found in {exe}")
PY
}

post_patch() {
  local dest="${WINE_PREFIX}/drive_c/${WIN_GAME_DIR}"
  [[ -d "$dest" ]] || return 0

  local stage
  stage="$(mktemp -d)"

  # 1. v1.1 (LECGLIDE.DLL + olpatch1.lab) & v2.0 (LECGL23.DLL + olpatch2.lab):
  #    16-bit multi-member PKZIP SFX archives (winevdm crashes on Wine 10 wow64).
  local rar
  for rar in \
    "${PATCH_DIR}/Outlaws_11_patch.rar" \
    "${PATCH_DIR}/Outlaws_20_patch.rar"; do
    [[ -f "$rar" ]] || continue
    local sub="${stage}/$(basename "$rar" .rar)"
    local payload="${sub}/payload"
    mkdir -p "$sub" "$payload"
    extract_patch "$rar" "$sub"
    local exe
    exe="$(find "$sub" -maxdepth 2 -iname '*.exe' | head -n 1 || true)"
    if [[ -n "$exe" ]]; then
      echo "[glide-wine] Unpacking $(basename "$exe") -> ${dest}..." >&2
      _outlaws_unpack_pftw "$exe" "$payload"
      merge_tree_ci "$payload" "$dest"
    fi
  done

  # 2. v2.01 (olupd201.exe): InstallShield SFX containing updated olwin.exe & Update.txt.
  local rar201="${PATCH_DIR}/Outlaws_201_patch.rar"
  if [[ -f "$rar201" ]]; then
    local sub="${stage}/Outlaws_201_patch"
    local payload="${sub}/payload"
    mkdir -p "$sub" "$payload"
    extract_patch "$rar201" "$sub"
    local exe
    exe="$(find "$sub" -maxdepth 2 -iname '*.exe' | head -n 1 || true)"
    if [[ -n "$exe" ]]; then
      echo "[glide-wine] Unpacking $(basename "$exe") -> ${dest}..." >&2
      7z x -y -o"${sub}/sfx" "$exe" >/dev/null
      local f
      for f in olwin.exe Update.txt; do
        local match
        match="$(find "${sub}/sfx" -maxdepth 2 -iname "$f" -type f | head -n 1 || true)"
        [[ -n "$match" ]] && cp -f "$match" "${payload}/${f}"
      done
      merge_tree_ci "$payload" "$dest"
    fi
  fi

  rm -rf -- "$stage"
  chmod -R u+w -- "$dest" 2>/dev/null || true
  strip_glide_dlls -r "$dest"
}
