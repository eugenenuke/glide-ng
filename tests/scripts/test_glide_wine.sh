#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -P "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
TOOL_DIR="${REPO_ROOT}/tools/glide-wine"
GLIDE_WINE="${TOOL_DIR}/glide-wine"

PASS=0
FAIL=0

pass() {
  PASS=$((PASS + 1))
  printf '  [PASS] %s\n' "$1"
}

fail() {
  FAIL=$((FAIL + 1))
  printf '  [FAIL] %s\n' "$1" >&2
}

assert_eq() {
  local name="$1" expected="$2" actual="$3"
  if [[ "$expected" == "$actual" ]]; then
    pass "$name"
  else
    fail "$name (expected: [$expected], actual: [$actual])"
  fi
}

assert_contains() {
  local name="$1" haystack="$2" needle="$3"
  if [[ "$haystack" == *"$needle"* ]]; then
    pass "$name"
  else
    fail "$name (missing substring: [$needle])"
    printf '    output was:\n%s\n' "$haystack" | sed 's/^/      /' >&2
  fi
}

assert_not_contains() {
  local name="$1" haystack="$2" needle="$3"
  if [[ "$haystack" != *"$needle"* ]]; then
    pass "$name"
  else
    fail "$name (unexpected substring: [$needle])"
  fi
}

fmt_q() {
  printf '%q' "$1"
}

TMP_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/glide-wine-test.XXXXXX")"
trap 'rm -rf -- "$TMP_ROOT"' EXIT

echo "=== 1. Unit tests: helpers.sh & media.sh (Win32 paths, prefix arch, .reg, CDEmu parsing) ==="
# shellcheck source=../lib/helpers.sh
source "${TOOL_DIR}/lib/helpers.sh"
# shellcheck source=../lib/media.sh
source "${TOOL_DIR}/lib/media.sh"

GAME_DIR="/opt/games/demo-game"
assert_eq "to_win_path absolute" 'Z:\opt\games\demo-game\glide-ng.ini' "$(to_win_path '/opt/games/demo-game/glide-ng.ini')"
assert_eq "to_win_path relative ./" 'Z:\opt\games\demo-game\logs\perf.csv' "$(to_win_path './logs/perf.csv')"
assert_eq "to_win_path trailing slash" 'Z:\opt\games\demo-game\logs\shots\' "$(to_win_path './logs/shots/')"
assert_eq "to_win_path already Win32" 'C:\GAME\test.log' "$(to_win_path 'C:\GAME\test.log')"
assert_eq "to_win_path_spec with @" 'Z:\opt\games\demo-game\logs\shots_gng\@60+60:15' "$(to_win_path_spec './logs/shots_gng/@60+60:15')"
assert_eq "to_win_path_spec without @" 'Z:\tmp\shot.png' "$(to_win_path_spec '/tmp/shot.png')"

mkdir -p "${TMP_ROOT}/pfx32" "${TMP_ROOT}/pfx64"
printf 'WINE REGISTRY Version 2\n#arch=win32\n' > "${TMP_ROOT}/pfx32/system.reg"
printf 'WINE REGISTRY Version 2\n#arch=win64\n' > "${TMP_ROOT}/pfx64/system.reg"
assert_eq "detect_prefix_arch win32" "win32" "$(detect_prefix_arch "${TMP_ROOT}/pfx32")"
assert_eq "detect_prefix_arch win64" "win64" "$(detect_prefix_arch "${TMP_ROOT}/pfx64")"
assert_eq "detect_prefix_arch missing" "" "$(detect_prefix_arch "${TMP_ROOT}/missing")"

REG64="${TMP_ROOT}/out64.reg"
emit_reg_file "$REG64" "win64" \
  'HKLM\Software\Sierra On-Line\CyberGladiators|Source|REG_SZ|D:\' \
  'HKLM\Software\Wine\Drives|d:|REG_SZ|cdrom' \
  'HKCU\Software\Crystal Dynamics\Pandemonium|KbdControls|REG_BINARY|48504B4D1D392D2C1C3B4501' \
  'HKLM\System\CurrentControlSet\Services\winebus|EnableHidraw|REG_DWORD|0'
REG64_TXT="$(tr -d '\r' < "$REG64")"
assert_contains "reg64 header" "$REG64_TXT" "Windows Registry Editor Version 5.00"
assert_contains "reg64 SZ escaping" "$REG64_TXT" '"Source"="D:\\"'
assert_contains "reg64 Wow6432Node mirror" "$REG64_TXT" '[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Sierra On-Line\CyberGladiators]'
assert_not_contains "reg64 Wine key not mirrored" "$REG64_TXT" '[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Wine\Drives]'
assert_contains "reg64 REG_BINARY" "$REG64_TXT" '"KbdControls"=hex:48,50,4b,4d,1d,39,2d,2c,1c,3b,45,01'
assert_contains "reg64 REG_DWORD" "$REG64_TXT" '"EnableHidraw"=dword:00000000'
if LC_ALL=C grep -q $'\r$' "$REG64"; then
  pass "reg64 uses CRLF line endings"
else
  fail "reg64 missing CRLF line endings"
fi

REG32="${TMP_ROOT}/out32.reg"
emit_reg_file "$REG32" "win32" 'HKLM\Software\Sierra On-Line\CyberGladiators|Source|REG_SZ|D:\'
REG32_TXT="$(tr -d '\r' < "$REG32")"
assert_not_contains "reg32 does not mirror Wow6432Node" "$REG32_TXT" 'Wow6432Node'

write_crlf_file "${TMP_ROOT}/sierra.ini" <<'EOF'
[Config]
CDROM=4
CPU=Pentium-200 Mhz
EOF
assert_eq "write_crlf_file byte length" "40" "$(wc -c < "${TMP_ROOT}/sierra.ini")"

MAP_SAMPLE=$'Device mapping:\nDEV   SCSI CD-ROM     SCSI generic   \n0     /dev/sr1        /dev/sg0       \n1     /dev/sr2        /dev/sg1       \n'
assert_eq "parse cdemu device-mapping dev 0" "/dev/sr1" "$(_parse_cdemu_device_mapping 0 <<< "$MAP_SAMPLE")"
assert_eq "parse cdemu device-mapping dev 1" "/dev/sr2" "$(_parse_cdemu_device_mapping 1 <<< "$MAP_SAMPLE")"

MAP_EMPTY=$'Device mapping:\nDEV   SCSI CD-ROM     SCSI generic   \n0                                    \n'
assert_eq "parse cdemu empty device-mapping dev 0" "" "$(_parse_cdemu_device_mapping 0 <<< "$MAP_EMPTY")"

LSBLK_SAMPLE=$'/dev/sr0     HL-DT-ST DVD-RAM\n/dev/sr1     CDEmu    CD-ROM\n/dev/sr2     CDEmu    CD-ROM\n'
assert_eq "parse lsblk cdemu dev 0 skips physical sr0" "/dev/sr1" "$(_parse_lsblk_cdemu_dev 0 <<< "$LSBLK_SAMPLE")"
assert_eq "parse lsblk cdemu dev 1 selects second CDEmu" "/dev/sr2" "$(_parse_lsblk_cdemu_dev 1 <<< "$LSBLK_SAMPLE")"

printf 'FILE "a.bin" BINARY\r\n  TRACK 01 AUDIO\r\n    INDEX 01 00:00:00\r\n' > "${TMP_ROOT}/audio_only.cue"
printf 'FILE "m.bin" BINARY\r\n  TRACK 01 MODE1/2352\r\n  TRACK 02 AUDIO\r\n' > "${TMP_ROOT}/mixed.cue"
printf 'FILE "d.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n' > "${TMP_ROOT}/data_only.cue"
printf '[CloneCD]\r\n[Entry 0]\r\nControl=0x00\r\n[Entry 3]\r\nControl=0x02\r\n' > "${TMP_ROOT}/audio_only.ccd"
printf '[CloneCD]\r\n[Entry 0]\r\nControl=0x04\r\n[Entry 3]\r\nControl=0x00\r\n' > "${TMP_ROOT}/mixed.ccd"
_is_audio_only_cd_image "${TMP_ROOT}/audio_only.cue" && pass "_is_audio_only_cd_image true for audio-only .cue" || fail "_is_audio_only_cd_image expected true for audio-only .cue"
! _is_audio_only_cd_image "${TMP_ROOT}/mixed.cue" && pass "_is_audio_only_cd_image false for mixed-mode .cue" || fail "_is_audio_only_cd_image expected false for mixed-mode .cue"
! _is_audio_only_cd_image "${TMP_ROOT}/data_only.cue" && pass "_is_audio_only_cd_image false for data-only .cue" || fail "_is_audio_only_cd_image expected false for data-only .cue"
_is_audio_only_cd_image "${TMP_ROOT}/audio_only.ccd" && pass "_is_audio_only_cd_image true for audio-only .ccd" || fail "_is_audio_only_cd_image expected true for audio-only .ccd"
! _is_audio_only_cd_image "${TMP_ROOT}/mixed.ccd" && pass "_is_audio_only_cd_image false for mixed-mode .ccd" || fail "_is_audio_only_cd_image expected false for mixed-mode .ccd"

if ! extract_installshield "${TMP_ROOT}/missing_data1.cab" "${TMP_ROOT}/unshield_out" >/dev/null 2>&1; then
  pass "extract_installshield rejects missing cabinet"
else
  fail "extract_installshield rejects missing cabinet (expected non-zero)"
fi

if ! extract_iso "${TMP_ROOT}/missing_disc.img" "${TMP_ROOT}/iso_out" >/dev/null 2>&1; then
  pass "extract_iso rejects missing image"
else
  fail "extract_iso rejects missing image (expected non-zero)"
fi

MERGE_SRC="${TMP_ROOT}/merge_src"
MERGE_DST="${TMP_ROOT}/merge_dst"
mkdir -p "${MERGE_SRC}/FeData/Sub" "${MERGE_DST}/fedata/sub"
printf 'old\n' > "${MERGE_DST}/fedata/sub/foo.txt"
printf 'new\n' > "${MERGE_SRC}/FeData/Sub/FOO.TXT"
merge_tree_ci "$MERGE_SRC" "$MERGE_DST"
if [[ ! -d "${MERGE_DST}/FeData" && "$(cat "${MERGE_DST}/fedata/sub/foo.txt")" == "new" ]]; then
  pass "merge_tree_ci merges case-insensitively without duplicate dirs"
else
  fail "merge_tree_ci failed to merge case-insensitively"
fi

INI_TEST="${TMP_ROOT}/nfs5.ini"
printf '[NFS5]\r\nThrashDriver=opengl1\r\nSingleProcAffinity=1\r\n' > "$INI_TEST"
set_ini_key "$INI_TEST" "NFS5" "thrashdriver" "glide3x"
set_ini_key "$INI_TEST" "NFS5" "NoMovies" "1"
INI_BYTES="$(od -An -tx1 "$INI_TEST" | tr -d ' \n')"
INI_TXT="$(tr -d '\r' < "$INI_TEST")"
assert_contains "set_ini_key preserves CRLF" "$INI_BYTES" "0d0a"
assert_contains "set_ini_key updates key case-insensitively" "$INI_TXT" "thrashdriver=glide3x"
assert_contains "set_ini_key appends missing key in section" "$INI_TXT" "NoMovies=1"

STRIP_DIR="${TMP_ROOT}/strip_rec"
mkdir -p "${STRIP_DIR}/Drivers/nglide"
touch "${STRIP_DIR}/glide.dll" "${STRIP_DIR}/Drivers/nglide/glide3x.dll" "${STRIP_DIR}/Drivers/nglide/voodoo2z.dll"
strip_glide_dlls --recursive "$STRIP_DIR" 2>/dev/null
if [[ ! -e "${STRIP_DIR}/glide.dll" && ! -e "${STRIP_DIR}/Drivers/nglide/glide3x.dll" && -e "${STRIP_DIR}/Drivers/nglide/voodoo2z.dll" ]]; then
  pass "strip_glide_dlls --recursive removes nested glide DLLs safely"
else
  fail "strip_glide_dlls --recursive unexpected state"
fi

# setup_fake_cd multi-disc (d: and e:)
FAKE_CD_PFX="${TMP_ROOT}/fake_cd_pfx"
FAKE_CD_SRC1="${TMP_ROOT}/fake_cd_src1"
FAKE_CD_SRC2="${TMP_ROOT}/fake_cd_src2"
mkdir -p "$FAKE_CD_PFX" "$FAKE_CD_SRC1" "$FAKE_CD_SRC2" "${FAKE_CD_PFX}/dosdevices"
touch "${FAKE_CD_SRC1}/DISK1.TXT" "${FAKE_CD_SRC2}/DISK2.TXT"
ln -sfn /dev/sr1 "${FAKE_CD_PFX}/dosdevices/d::"
setup_fake_cd "$FAKE_CD_PFX" "d" "$FAKE_CD_SRC1" "DISC1"
setup_fake_cd "$FAKE_CD_PFX" "e" "$FAKE_CD_SRC2" "DISC2"
assert_eq "setup_fake_cd D: label" "DISC1" "$(cat "${FAKE_CD_PFX}/.cd_drive/.windows-label")"
assert_eq "setup_fake_cd E: label" "DISC2" "$(cat "${FAKE_CD_PFX}/.cd_drive_e/.windows-label")"
assert_eq "setup_fake_cd dosdevices/d: target" "${FAKE_CD_PFX}/.cd_drive" "$(readlink "${FAKE_CD_PFX}/dosdevices/d:")"
assert_eq "setup_fake_cd dosdevices/e: target" "${FAKE_CD_PFX}/.cd_drive_e" "$(readlink "${FAKE_CD_PFX}/dosdevices/e:")"
if ! [[ -L "${FAKE_CD_PFX}/dosdevices/d::" || -e "${FAKE_CD_PFX}/dosdevices/d::" ]]; then
  pass "setup_fake_cd removes stale dosdevices/d:: block symlink"
else
  fail "setup_fake_cd left stale dosdevices/d:: block symlink"
fi
if [[ -L "${FAKE_CD_PFX}/.cd_drive/DISK1.TXT" && ! -e "${FAKE_CD_PFX}/.cd_drive/DISK2.TXT" && -L "${FAKE_CD_PFX}/.cd_drive_e/DISK2.TXT" ]]; then
  pass "setup_fake_cd keeps d: and e: trees isolated"
else
  fail "setup_fake_cd d: and e: trees collided"
fi

# extract_inno argument forwarding
INNO_MOCK_BIN="${TMP_ROOT}/inno_bin"
INNO_MOCK_EXE="${TMP_ROOT}/setup_dummy.exe"
INNO_MOCK_DST="${TMP_ROOT}/inno_out"
INNO_MOCK_ARGS="${TMP_ROOT}/inno_args.txt"
mkdir -p "$INNO_MOCK_BIN"
touch "$INNO_MOCK_EXE"
cat > "${INNO_MOCK_BIN}/innoextract" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@"
EOF
chmod +x "${INNO_MOCK_BIN}/innoextract"
PATH="${INNO_MOCK_BIN}:${PATH}" extract_inno "$INNO_MOCK_EXE" "$INNO_MOCK_DST" -I dos/ --language=en-US > "$INNO_MOCK_ARGS"
assert_eq "extract_inno forwards flags cleanly" $'--silent\n--exclude-temp\n-d\n'"${INNO_MOCK_DST}"$'\n-I\ndos/\n--language=en-US\n'"${INNO_MOCK_EXE}" "$(cat "$INNO_MOCK_ARGS")"

# resolve_catalog_patch_spec & apply_binary_patch
assert_eq "resolve_catalog_patch_spec shorthand nfs2-se/cdstream-noterm" \
  "${REPO_ROOT}/docs/catalog/games/nfs2-se/patches/cdstream-noterm.json" \
  "$(resolve_catalog_patch_spec 'nfs2-se/cdstream-noterm')"

BP_DIR="${TMP_ROOT}/binpatch"
mkdir -p "${BP_DIR}/game"
BP_ORIG="${BP_DIR}/orig.bin"
BP_EXE="${BP_DIR}/game/TARGET.EXE"
BP_SPEC="${BP_DIR}/fix.json"
python3 - "$BP_ORIG" "$BP_EXE" "$BP_SPEC" <<'PY'
import hashlib, json, pathlib, sys
orig = b"HEADER" + b"\x01\x02\x03\x04" + b"FOOTER"
pat = b"HEADER" + b"\xaa\xbb\xcc\xdd" + b"FOOTER"
pathlib.Path(sys.argv[1]).write_bytes(orig)
pathlib.Path(sys.argv[2]).write_bytes(orig)
spec = {
    "schema_version": 1,
    "id": "mock/fix",
    "title": "Mock Binary Fix",
    "category": "game-bugfix",
    "summary": "Mock test",
    "variants": [{
        "name": "Mock v1",
        "target": "TARGET.EXE",
        "expected_size": len(orig),
        "orig_sha256": hashlib.sha256(orig).hexdigest(),
        "patched_sha256": hashlib.sha256(pat).hexdigest(),
        "hunks": [{"offset": 6, "orig": "01020304", "patch": "aabbccdd"}],
    }],
}
pathlib.Path(sys.argv[3]).write_text(json.dumps(spec), encoding="utf-8")
PY

assert_eq "resolve_catalog_patch_spec explicit path" "$BP_SPEC" "$(resolve_catalog_patch_spec "$BP_SPEC")"
if ! resolve_catalog_patch_spec "no-such-slug/no-such-patch" >/dev/null 2>&1; then
  pass "resolve_catalog_patch_spec rejects missing spec"
else
  fail "resolve_catalog_patch_spec should reject missing spec"
fi

BP_OUT="$(apply_binary_patch "$BP_SPEC" "$BP_EXE" 2>&1)"
assert_contains "apply_binary_patch applies mock fix" "$BP_OUT" "[PATCHED]"
if [[ -f "${BP_EXE}.orig" ]] && cmp -s "$BP_ORIG" "${BP_EXE}.orig"; then
  pass "apply_binary_patch creates .orig backup matching original"
else
  fail "apply_binary_patch backup mismatch"
fi

BP_OUT2="$(apply_binary_patch "$BP_SPEC" "$BP_EXE" 2>&1)"
assert_contains "apply_binary_patch is idempotent" "$BP_OUT2" "[ALREADY PATCHED]"

BP_CHK="$(apply_binary_patch "$BP_SPEC" "$BP_EXE" --check 2>&1)"
assert_contains "apply_binary_patch --check passes on patched" "$BP_CHK" "[PATCHED]"

BP_REV="$(apply_binary_patch "$BP_SPEC" "$BP_EXE" --revert 2>&1)"
assert_contains "apply_binary_patch --revert restores original" "$BP_REV" "[REVERTED]"
if cmp -s "$BP_ORIG" "$BP_EXE"; then
  pass "apply_binary_patch --revert restored exact original bytes"
else
  fail "apply_binary_patch --revert bytes mismatch"
fi

printf 'BADBYTES' > "${BP_DIR}/bad.bin"
if ! apply_binary_patch "$BP_SPEC" "${BP_DIR}/bad.bin" >/dev/null 2>&1; then
  pass "apply_binary_patch rejects mismatching binary"
else
  fail "apply_binary_patch should reject mismatching binary"
fi

# DirectDraw resolve_ddraw unit tests (missing non-explicit fallback vs explicit error)
DDRAW_FALLBACK_OUT="$(
  source "${TOOL_DIR}/lib/wrappers.sh"
  OPT_DRY_RUN=0
  LAUNCHER_CONF="mock.conf"
  DDRAW_CNC_DIR=""
  resolve_ddraw "cnc-ddraw" 0 2>&1
  printf 'DDRAW=%s DIRS=%d OVR=%d\n' "$DDRAW" "${#DDRAW_DIRS[@]}" "${#DDRAW_DLL_OVERRIDES[@]}"
)"
assert_contains "resolve_ddraw non-explicit missing dir warns and falls back" "$DDRAW_FALLBACK_OUT" "falling back to Wine builtin"
assert_contains "resolve_ddraw non-explicit missing dir resets to builtin" "$DDRAW_FALLBACK_OUT" "DDRAW=builtin DIRS=0 OVR=0"

if ! (
  source "${TOOL_DIR}/lib/wrappers.sh"
  OPT_DRY_RUN=0
  LAUNCHER_CONF="mock.conf"
  DDRAW_CNC_DIR=""
  resolve_ddraw "cnc-ddraw" 1
) >/dev/null 2>&1; then
  pass "resolve_ddraw explicit missing dir exits non-zero"
else
  fail "resolve_ddraw explicit missing dir should fail"
fi

# resolve_ddraw_stage_dir, stage_ddraw_symlinks, and cleanup_ddraw_symlinks unit tests
STAGE_TEST_ROOT="${TMP_ROOT}/stage_test"
STAGE_PFX="${STAGE_TEST_ROOT}/pfx"
STAGE_CWD="${STAGE_PFX}/drive_c/MYGAME"
STAGE_GAME_DIR="${STAGE_TEST_ROOT}/game_cfg"
STAGE_SRC="${STAGE_TEST_ROOT}/cnc-ddraw"
STAGE_DIR2="${STAGE_TEST_ROOT}/stage2"
mkdir -p "${STAGE_CWD}/System" "${STAGE_CWD}/bin" "${STAGE_GAME_DIR}" "${STAGE_SRC}/Shaders" "${STAGE_DIR2}"
touch "${STAGE_SRC}/ddraw.dll" "${STAGE_SRC}/ddraw.ini.sample" "${STAGE_SRC}/License.txt" "${STAGE_SRC}/Shaders/nearest.glsl"
printf '[ddraw]\nwindowed=true\n' > "${STAGE_GAME_DIR}/ddraw.ini"
printf 'keep\n' > "${STAGE_CWD}/keep.txt"
printf 'user_ini\n' > "${STAGE_DIR2}/ddraw.ini"

STAGE_UNIT_OUT="$(
  source "${TOOL_DIR}/lib/wrappers.sh"
  WINE_PREFIX="$STAGE_PFX"
  GAME_DIR="$STAGE_GAME_DIR"
  DDRAW_DIR="$STAGE_TEST_ROOT"
  DDRAW_CNC_DIR="$STAGE_SRC"
  printf 'S_PLAIN=%s\n' "$(resolve_ddraw_stage_dir "$STAGE_CWD" "LB2.EXE")"
  printf 'S_REL=%s\n' "$(resolve_ddraw_stage_dir "$STAGE_CWD" 'System\Unreal.exe')"
  printf 'S_DRV=%s\n' "$(resolve_ddraw_stage_dir "$STAGE_CWD" 'C:\MYGAME\bin\game.exe')"

  stage_ddraw_symlinks "cnc-ddraw" "$STAGE_SRC" "$STAGE_CWD"
  printf 'L_DLL=%s\n' "$([[ -L "${STAGE_CWD}/ddraw.dll" ]] && echo yes || echo no)"
  printf 'L_INI=%s\n' "$([[ -L "${STAGE_CWD}/ddraw.ini" ]] && readlink "${STAGE_CWD}/ddraw.ini" || echo no)"
  printf 'L_SHD=%s\n' "$([[ -L "${STAGE_CWD}/Shaders" && -d "${STAGE_CWD}/Shaders" ]] && echo yes || echo no)"
  printf 'SKIP_SAMPLE=%s\n' "$([[ ! -e "${STAGE_CWD}/ddraw.ini.sample" ]] && echo yes || echo no)"
  printf 'SKIP_LIC=%s\n' "$([[ ! -e "${STAGE_CWD}/License.txt" ]] && echo yes || echo no)"

  stage_ddraw_symlinks "cnc-ddraw" "$STAGE_SRC" "$STAGE_DIR2"
  printf 'NON_CLOBBER=%s\n' "$([[ -f "${STAGE_DIR2}/ddraw.ini" && ! -L "${STAGE_DIR2}/ddraw.ini" ]] && cat "${STAGE_DIR2}/ddraw.ini" || echo bad)"

  cleanup_ddraw_symlinks
  printf 'AFTER_CLEAN=%s\n' "$([[ ! -e "${STAGE_CWD}/ddraw.dll" && ! -L "${STAGE_CWD}/ddraw.dll" && ! -e "${STAGE_CWD}/ddraw.ini" && ! -L "${STAGE_CWD}/ddraw.ini" && ! -e "${STAGE_CWD}/Shaders" && ! -L "${STAGE_CWD}/Shaders" && -f "${STAGE_CWD}/keep.txt" ]] && echo clean || echo dirty)"
)"
assert_contains "resolve_ddraw_stage_dir plain exe -> exec_cwd" "$STAGE_UNIT_OUT" "S_PLAIN=${STAGE_CWD}"
assert_contains "resolve_ddraw_stage_dir relative subdir -> subdir" "$STAGE_UNIT_OUT" "S_REL=${STAGE_CWD}/System"
assert_contains "resolve_ddraw_stage_dir drive C path -> drive_c subdir" "$STAGE_UNIT_OUT" "S_DRV=${STAGE_CWD}/bin"
assert_contains "stage_ddraw_symlinks links ddraw.dll" "$STAGE_UNIT_OUT" "L_DLL=yes"
assert_contains "stage_ddraw_symlinks links per-game ddraw.ini" "$STAGE_UNIT_OUT" "L_INI=${STAGE_GAME_DIR}/ddraw.ini"
assert_contains "stage_ddraw_symlinks links Shaders dir" "$STAGE_UNIT_OUT" "L_SHD=yes"
assert_contains "stage_ddraw_symlinks skips *.sample" "$STAGE_UNIT_OUT" "SKIP_SAMPLE=yes"
assert_contains "stage_ddraw_symlinks skips non-dll/ini/shaders" "$STAGE_UNIT_OUT" "SKIP_LIC=yes"
assert_contains "stage_ddraw_symlinks never clobbers real file" "$STAGE_UNIT_OUT" "NON_CLOBBER=user_ini"
assert_contains "cleanup_ddraw_symlinks removes all staged symlinks and keeps keep.txt" "$STAGE_UNIT_OUT" "AFTER_CLEAN=clean"

echo ""
echo "=== 2. End-to-end CLI dry-run tests (wrappers, runners, presets, debug, variants, init, reg) ==="

MOCK_ROOT="${TMP_ROOT}/mock"
mkdir -p \
  "${MOCK_ROOT}/wrappers/gng" \
  "${MOCK_ROOT}/wrappers/nglide" \
  "${MOCK_ROOT}/wrappers/dgvoodoo/Napalm" \
  "${MOCK_ROOT}/ddraw/cnc-ddraw" \
  "${MOCK_ROOT}/ddraw/dgvoodoo" \
  "${MOCK_ROOT}/ddraw/dxwrapper" \
  "${MOCK_ROOT}/ddraw/ddrawcompat" \
  "${MOCK_ROOT}/runners/ge-proton/files/bin" \
  "${MOCK_ROOT}/runners/wine-11.6-wow64/bin" \
  "${MOCK_ROOT}/bin" \
  "${MOCK_ROOT}/game/drive_c/MYGAME"

touch \
  "${MOCK_ROOT}/wrappers/gng/glide.dll" \
  "${MOCK_ROOT}/wrappers/gng/glide2x.dll" \
  "${MOCK_ROOT}/wrappers/gng/glide3x.dll" \
  "${MOCK_ROOT}/wrappers/nglide/glide2x.dll" \
  "${MOCK_ROOT}/wrappers/dgvoodoo/Glide2x.dll" \
  "${MOCK_ROOT}/wrappers/dgvoodoo/Napalm/Glide3x.dll" \
  "${MOCK_ROOT}/ddraw/cnc-ddraw/ddraw.dll" \
  "${MOCK_ROOT}/ddraw/dgvoodoo/ddraw.dll" \
  "${MOCK_ROOT}/ddraw/dgvoodoo/d3dimm.dll" \
  "${MOCK_ROOT}/ddraw/dxwrapper/ddraw.dll" \
  "${MOCK_ROOT}/ddraw/dxwrapper/dxwrapper.dll" \
  "${MOCK_ROOT}/ddraw/ddrawcompat/ddraw.dll"

for b in \
  "${MOCK_ROOT}/runners/ge-proton/proton" \
  "${MOCK_ROOT}/runners/ge-proton/files/bin/wine" \
  "${MOCK_ROOT}/runners/ge-proton/files/bin/wineserver" \
  "${MOCK_ROOT}/runners/wine-11.6-wow64/bin/wine" \
  "${MOCK_ROOT}/runners/wine-11.6-wow64/bin/wineserver" \
  "${MOCK_ROOT}/bin/gamescope"; do
  printf '#!/bin/sh\nexit 0\n' > "$b"
  chmod +x "$b"
done

printf 'WINE REGISTRY Version 2\n#arch=win64\n' > "${MOCK_ROOT}/game/system.reg"
printf '[General]\nbackend=vulkan\n' > "${MOCK_ROOT}/game/glide-ng.ini"
printf '[General]\nbackend=vulkan\nresolution=1280x960\n' > "${MOCK_ROOT}/game/glide-ng.hq.ini"
printf '[General]\nbackend=software\n' > "${MOCK_ROOT}/game/glide-ng.software.ini"

cat > "${MOCK_ROOT}/wine-launcher.conf" <<EOF
GLIDE_NG_REPO="${REPO_ROOT}"
GNG_WIN32_DIR="${MOCK_ROOT}/wrappers/gng"
NGLIDE_DIR="${MOCK_ROOT}/wrappers/nglide"
DGVOODOO_DIR="${MOCK_ROOT}/wrappers/dgvoodoo"
DGVOODOO_NAPALM_DIR="${MOCK_ROOT}/wrappers/dgvoodoo/Napalm"
DDRAW_DIR="${MOCK_ROOT}/ddraw"
WINE_RUNNERS_DIR="${MOCK_ROOT}/runners"
STEAM_COMMON_DIR="${MOCK_ROOT}/no-steam"
MEDIA_DIR="${MOCK_ROOT}/media"
GAMESCOPE_BIN="${MOCK_ROOT}/bin/gamescope"
DEFAULT_WRAPPER="gng"
DEFAULT_RUNNER="system"
EOF

cat > "${MOCK_ROOT}/game/game.sh" <<'EOF'
WIN_GAME_DIR="MYGAME"
DLL_OVERRIDES=("ddraw=n,b")
REG_KEYS=(
  'HKLM\Software\TestVendor\MyGame|Install|REG_SZ|C:\MYGAME\'
)
RUN_CMD=("GAME.EXE")
RUN_CMD_alt=("GAME_ALT.EXE" "-fast")
RUN_WRAPPER_alt="nglide"
RUN_DESKTOP_alt="800x600"
RUN_GAMESCOPE_alt="640x480"
RUN_AFFINITY_alt="0-1"
RUN_ENV_alt=("FOO_VAR=1")
GAME_ENV=("SDL_GAMECONTROLLERCONFIG=0500test,PS4 Controller,a:b0")
EOF
ln -sf "$GLIDE_WINE" "${MOCK_ROOT}/game/run.sh"

# Provide mock system wine/wineserver/umu-run stubs so dry-run tests do not
# require host Wine or umu-launcher on headless CI runners.
mkdir -p "${MOCK_ROOT}/bin"
printf '#!/usr/bin/env bash\necho "mock-wine"\n' > "${MOCK_ROOT}/bin/wine"
printf '#!/usr/bin/env bash\nexit 0\n' > "${MOCK_ROOT}/bin/wineserver"
printf '#!/usr/bin/env bash\necho "mock-umu-run"\n' > "${MOCK_ROOT}/bin/umu-run"
chmod +x "${MOCK_ROOT}/bin/wine" "${MOCK_ROOT}/bin/wineserver" "${MOCK_ROOT}/bin/umu-run"

run_mock() {
  PATH="${MOCK_ROOT}/bin:${PATH}" GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "${MOCK_ROOT}/game/run.sh" "$@"
}

MOCK_WIN="${MOCK_ROOT//\//\\}"

OUT="$(run_mock --dry-run 2>&1)"
assert_contains "default gng runner label clean" "$OUT" "runner=system(wine)"
assert_contains "default gng tag clean" "$OUT" "tag=gng preset=default"
assert_contains "default gng WINEPATH" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\wrappers\\gng")"
assert_contains "default gng WINEDLLOVERRIDES" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide2x,glide3x=n;ddraw=n,b")"
assert_contains "auto-bound default glide-ng.ini" "$OUT" "$(fmt_q "GLIDE_NG_CONFIG=Z:${MOCK_WIN}\\game\\glide-ng.ini")"
assert_contains "default log file in GAME_DIR" "$OUT" "$(fmt_q "GLIDE_NG_LOG_FILE=Z:${MOCK_WIN}\\game\\glide-ng.log")"
assert_contains "default vk cache in GAME_DIR" "$OUT" "$(fmt_q "GLIDE_NG_VK_CACHE_PATH=Z:${MOCK_WIN}\\game\\.glide-ng-vkcache.bin")"
assert_contains "target exe" "$OUT" "GAME.EXE"

# Global user base INI (~/.config/glide-ng/glide-ng.ini) auto-bridged into Wine
mkdir -p "${MOCK_ROOT}/xdg/glide-ng"
printf '[glide]\nno_splash = true\n' > "${MOCK_ROOT}/xdg/glide-ng/glide-ng.ini"
OUT="$(XDG_CONFIG_HOME="${MOCK_ROOT}/xdg" GLIDE_NG_GLOBAL_CONFIG="" GLIDE_NG_NO_GLOBAL_CONFIG="" run_mock --dry-run 2>&1)"
assert_contains "auto-bridged global user INI" "$OUT" "$(fmt_q "GLIDE_NG_GLOBAL_CONFIG=Z:${MOCK_WIN}\\xdg\\glide-ng\\glide-ng.ini")"
OUT="$(XDG_CONFIG_HOME="${MOCK_ROOT}/xdg" GLIDE_NG_GLOBAL_CONFIG="" GLIDE_NG_NO_GLOBAL_CONFIG=1 run_mock --dry-run 2>&1)"
assert_not_contains "GLIDE_NG_NO_GLOBAL_CONFIG=1 skips global INI bridge" "$OUT" "GLIDE_NG_GLOBAL_CONFIG="

OUT="$(run_mock nglide --dll=dinput=n --dry-run 2>&1)"
assert_contains "nglide WINEPATH" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\wrappers\\nglide")"
assert_contains "nglide merged --dll" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide2x,glide3x=n;ddraw=n,b;dinput=n")"
assert_not_contains "nglide skips GLIDE_NG_CONFIG" "$OUT" "GLIDE_NG_CONFIG="

OUT="$(run_mock dgvoodoo-napalm --dry-run 2>&1)"
assert_contains "dgvoodoo-napalm WINEPATH order" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\wrappers\\dgvoodoo\\Napalm;Z:${MOCK_WIN}\\wrappers\\dgvoodoo")"

OUT="$(run_mock native --dry-run 2>&1)"
assert_not_contains "native omits WINEPATH" "$OUT" "WINEPATH="
assert_contains "native keeps game DLL_OVERRIDES" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=ddraw=n,b")"
assert_not_contains "native omits glide override" "$OUT" "glide2x"

OUT="$(run_mock --dll=glide2x=b --dry-run 2>&1)"
assert_contains "--dll=glide2x=b rewrites comma-list override last-wins" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide3x=n;ddraw=n,b;glide2x=b")"

# Variant RUN_DLL_* overrides earlier DLL_OVERRIDES with last-wins deduplication
cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_dll"
printf 'DLL_OVERRIDES=("opengl32=n")\nRUN_CMD_gl=("GAME_GL.EXE")\nRUN_WRAPPER_gl="native"\nRUN_DLL_gl=("opengl32=b")\n' >> "${MOCK_ROOT}/game/game.sh"
OUT="$(run_mock --variant=gl --dry-run 2>&1)"
mv "${MOCK_ROOT}/game/game.sh.bak_dll" "${MOCK_ROOT}/game/game.sh"
assert_contains "variant RUN_DLL_gl deduplicates WINEDLLOVERRIDES" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=opengl32=b")"
assert_not_contains "variant RUN_DLL_gl removes earlier opengl32=n" "$OUT" "opengl32=n"

OUT="$(run_mock --runner=ge-proton --dry-run 2>&1)"
assert_contains "ge-proton runner header" "$OUT" "runner=ge-proton(proton,umu)"
assert_contains "ge-proton tag includes runner" "$OUT" "tag=gng_ge-proton"
assert_contains "ge-proton uses PROTONPATH" "$OUT" "PROTONPATH=${MOCK_ROOT}/runners/ge-proton"
assert_contains "ge-proton invokes umu-run" "$OUT" "umu-run GAME.EXE"

OUT="$(run_mock --runner=ge-proton --no-umu --dry-run 2>&1)"
assert_contains "ge-proton --no-umu runner header" "$OUT" "runner=ge-proton(proton)"
assert_not_contains "ge-proton --no-umu omits PROTONPATH" "$OUT" "PROTONPATH="
assert_contains "ge-proton --no-umu uses files/bin/wine" "$OUT" "${MOCK_ROOT}/runners/ge-proton/files/bin/wine GAME.EXE"

OUT="$(run_mock --runner=11.6 --dry-run 2>&1)"
assert_contains "substring runner match" "$OUT" "${MOCK_ROOT}/runners/wine-11.6-wow64/bin/wine GAME.EXE"
assert_contains "runner WINESERVER set" "$OUT" "WINESERVER=${MOCK_ROOT}/runners/wine-11.6-wow64/bin/wineserver"

OUT="$(run_mock --preset=hq --vk --debug=1 --gpu=discrete -w --desktop=1280x960 --dry-run 2>&1)"
assert_contains "debug=1 tag clean" "$OUT" "tag=gng_vk_hq preset=hq"
assert_contains "preset hq config" "$OUT" "$(fmt_q "GLIDE_NG_CONFIG=Z:${MOCK_WIN}\\game\\glide-ng.hq.ini")"
assert_contains "debug=1 perf CSV Win32 path" "$OUT" "$(fmt_q "GLIDE_NG_PERF_LOG=Z:${MOCK_WIN}\\game\\logs\\perf_gng_vk_hq.csv")"
assert_contains "debug=1 log Win32 path" "$OUT" "$(fmt_q "GLIDE_NG_LOG_FILE=Z:${MOCK_WIN}\\game\\logs\\gng_vk_hq.log")"
assert_contains "windowed sets GLIDE_NG_FULLSCREEN=0" "$OUT" "GLIDE_NG_FULLSCREEN=0"
assert_contains "gpu=discrete sets GLIDE_NG_GPU" "$OUT" "GLIDE_NG_GPU=discrete"
assert_contains "desktop wraps explorer" "$OUT" "explorer $(fmt_q "/desktop=glide_wine,1280x960") GAME.EXE"

OUT="$(run_mock --debug=3:50-60 --dry-run 2>&1)"
assert_contains "debug=3 trace frames" "$OUT" "GLIDE_NG_TRACE_FRAMES=50-60"
assert_contains "debug=3 trace log Win32 path" "$OUT" "$(fmt_q "GLIDE_NG_LOG_FILE=Z:${MOCK_WIN}\\game\\logs\\trace_gng.log")"

OUT="$(run_mock --debug=4 --dry-run 2>&1)"
assert_contains "debug=4 FX_GLIDE_SNAPSHOT Win32 spec" "$OUT" "$(fmt_q "FX_GLIDE_SNAPSHOT=Z:${MOCK_WIN}\\game\\logs\\shots_gng\\@60+60:15")"

OUT="$(run_mock --list-variants 2>&1)"
assert_contains "--list-variants shows alt" "$OUT" "alt"
OUT="$(run_mock --variant=alt --dry-run 2>&1)"
assert_contains "variant alt uses nglide" "$OUT" "wrapper=nglide"
assert_contains "variant alt uses desktop 800x600" "$OUT" "explorer $(fmt_q "/desktop=glide_wine,800x600") GAME_ALT.EXE -fast"
TASKSET_BIN="$(command -v taskset)"
assert_contains "variant alt uses gamescope 640x480" "$OUT" "${MOCK_ROOT}/bin/gamescope -w 640 -h 480 -f -- ${TASKSET_BIN} -c 0-1 env"
assert_contains "variant alt affinity header" "$OUT" "affinity=0-1"
assert_contains "variant alt env" "$OUT" "FOO_VAR=1"

OUT="$(run_mock --variant=alt --gamescope=off --dry-run 2>&1)"
assert_not_contains "variant alt --gamescope=off disables gamescope" "$OUT" "gamescope"

OUT="$(run_mock --gamescope --dry-run 2>&1)"
assert_contains "--gamescope bare defaults to 800x600" "$OUT" "gamescope=800x600"
assert_contains "--gamescope bare emits fullscreen -f command" "$OUT" "${MOCK_ROOT}/bin/gamescope -w 800 -h 600 -f -- env"

OUT="$(run_mock --gamescope=1024x768 -w --dry-run 2>&1)"
assert_contains "--gamescope=1024x768 -w header" "$OUT" "gamescope=1024x768"
assert_contains "--gamescope=1024x768 -w omits -f in command" "$OUT" "${MOCK_ROOT}/bin/gamescope -w 1024 -h 768 -- env"

OUT="$(run_mock --gamescope=800x600 --no-gamescope --dry-run 2>&1)"
assert_not_contains "--no-gamescope disables gamescope" "$OUT" "gamescope"

printf 'CPU_AFFINITY="0"\n' >> "${MOCK_ROOT}/game/game.sh"
OUT="$(run_mock --dry-run 2>&1)"
assert_contains "CPU_AFFINITY header" "$OUT" "affinity=0"
assert_contains "CPU_AFFINITY wraps with taskset -c 0" "$OUT" "${TASKSET_BIN} -c 0 env"

OUT="$(run_mock reg --dry-run 2>&1)"
assert_contains "reg --dry-run shows Wow6432Node mirror" "$OUT" '[HKEY_LOCAL_MACHINE\Software\Wow6432Node\TestVendor\MyGame]'

OUT="$(run_mock joy --dry-run 2>&1)"
assert_contains "joy --dry-run forwards GAME_ENV SDL_GAMECONTROLLERCONFIG" "$OUT" "$(fmt_q 'SDL_GAMECONTROLLERCONFIG=0500test,PS4 Controller,a:b0')"
assert_contains "joy --dry-run launches control joy.cpl" "$OUT" 'control joy.cpl'
assert_not_contains "joy --dry-run omits Glide WINEPATH" "$OUT" 'WINEPATH='

INIT_DIR="${TMP_ROOT}/init-cyber"
OUT="$(GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "$GLIDE_WINE" -C "$INIT_DIR" init --catalog=cybergladiators --win-dir=cyber 2>&1)"
assert_contains "init --catalog copies glide-ng.ini" "$OUT" "glide-ng.ini"
if [[ -L "${INIT_DIR}/run.sh" && -f "${INIT_DIR}/game.sh" && -f "${INIT_DIR}/glide-ng.hq.ini" ]]; then
  pass "init created run.sh, game.sh, and catalog glide-ng.hq.ini"
else
  fail "init missing expected files in ${INIT_DIR}"
fi

INIT_LB2_DIR="${TMP_ROOT}/init-lb2"
OUT="$(GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "$GLIDE_WINE" -C "$INIT_LB2_DIR" init --catalog=longbow-2 --win-dir=lb2 2>&1)"
assert_contains "init --catalog=longbow-2 copies ddraw.ini" "$OUT" "Copied catalog DDraw config docs/catalog/games/longbow-2/ddraw.ini"
if [[ -f "${INIT_LB2_DIR}/game.sh" && -f "${INIT_LB2_DIR}/glide-ng.ini" && -f "${INIT_LB2_DIR}/ddraw.ini" ]] && \
   cmp -s "${REPO_ROOT}/docs/catalog/games/longbow-2/ddraw.ini" "${INIT_LB2_DIR}/ddraw.ini"; then
  pass "init --catalog=longbow-2 created matching ddraw.ini alongside game.sh and glide-ng.ini"
else
  fail "init --catalog=longbow-2 missing or mismatched ddraw.ini in ${INIT_LB2_DIR}"
fi
printf '# custom sentinel\n' > "${INIT_LB2_DIR}/ddraw.ini"
rm -f "${INIT_LB2_DIR}/game.sh"
OUT="$(GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "$GLIDE_WINE" -C "$INIT_LB2_DIR" init --catalog=longbow-2 --win-dir=lb2 2>&1)"
assert_contains "init preserves existing ddraw.ini without --force" "$OUT" "ddraw.ini already exists; left untouched."
assert_contains "existing ddraw.ini sentinel preserved" "$(cat "${INIT_LB2_DIR}/ddraw.ini")" "# custom sentinel"
OUT="$(GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "$GLIDE_WINE" -C "$INIT_LB2_DIR" init --catalog=longbow-2 --win-dir=lb2 --force 2>&1)"
if cmp -s "${REPO_ROOT}/docs/catalog/games/longbow-2/ddraw.ini" "${INIT_LB2_DIR}/ddraw.ini"; then
  pass "init --force overwrites existing ddraw.ini with catalog copy"
else
  fail "init --force did not overwrite ddraw.ini in ${INIT_LB2_DIR}"
fi

# BINARY_PATCHES patch --dry-run & doctor integration
cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_bp"
cat >> "${MOCK_ROOT}/game/game.sh" <<EOF
BINARY_PATCHES=("nfs2-se/cdstream-noterm" "${BP_SPEC}|TARGET.EXE")
EOF
OUT="$(run_mock patch --dry-run 2>&1)"
assert_contains "patch --dry-run previews shorthand BINARY_PATCHES" "$OUT" "[dry-run] would apply binary patch nfs2-se/cdstream-noterm (${REPO_ROOT}/docs/catalog/games/nfs2-se/patches/cdstream-noterm.json) -> ${MOCK_ROOT}/game/drive_c/MYGAME"
assert_contains "patch --dry-run previews relative explicit BINARY_PATCHES" "$OUT" "[dry-run] would apply binary patch ${BP_SPEC} (${BP_SPEC}) -> ${MOCK_ROOT}/game/drive_c/MYGAME/TARGET.EXE"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor OK for valid BINARY_PATCHES" "$OUT" "[OK  ] Binary patches"
cp "${MOCK_ROOT}/game/game.sh.bak_bp" "${MOCK_ROOT}/game/game.sh"
printf 'BINARY_PATCHES=("missing-slug/no-such-patch")\n' >> "${MOCK_ROOT}/game/game.sh"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor WARN for missing BINARY_PATCHES spec" "$OUT" "[WARN] Binary patches"
mv "${MOCK_ROOT}/game/game.sh.bak_bp" "${MOCK_ROOT}/game/game.sh"

# Doctor lints: Gamescope/resolution variant parity & bare RUN_ENV typo
cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_lint"
cat >> "${MOCK_ROOT}/game/game.sh" <<'EOF'
DEFAULT_GAMESCOPE="800x600"
RUN_CMD_1024=("game.exe")
RUN_ENV=("FOO=1")
EOF
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor WARN when resolution variant lacks RUN_GAMESCOPE" "$OUT" "[WARN] Variant '1024'"
assert_contains "doctor WARN when bare RUN_ENV is set" "$OUT" "[WARN] RUN_ENV"
cp "${MOCK_ROOT}/game/game.sh.bak_lint" "${MOCK_ROOT}/game/game.sh"
cat >> "${MOCK_ROOT}/game/game.sh" <<'EOF'
DEFAULT_GAMESCOPE=""
RUN_CMD_1600=("game.exe")
RUN_GAMESCOPE_1600="1600x1200"
EOF
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor INFO for orphan RUN_GAMESCOPE while DEFAULT_GAMESCOPE disabled" "$OUT" "[INFO] Variant '1600'"
mv "${MOCK_ROOT}/game/game.sh.bak_lint" "${MOCK_ROOT}/game/game.sh"

# Orthogonal DirectDraw wrapper (--ddraw, --no-ddraw, DEFAULT_DDRAW, RUN_DDRAW_*, doctor)
OUT="$(run_mock --ddraw=cnc-ddraw --dry-run 2>&1)"
assert_contains "--ddraw=cnc-ddraw header" "$OUT" "wrapper=gng ddraw=cnc-ddraw"
assert_contains "--ddraw=cnc-ddraw WINEPATH keeps gng first and appends cnc-ddraw" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\wrappers\\gng;Z:${MOCK_WIN}\\ddraw\\cnc-ddraw")"
assert_contains "--ddraw=cnc-ddraw WINEDLLOVERRIDES" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide2x,glide3x=n;ddraw=n,b")"
assert_contains "--ddraw=cnc-ddraw dry-run staging preview" "$OUT" "[dry-run] would stage ddraw (cnc-ddraw) into ${MOCK_ROOT}/game/drive_c/MYGAME: ddraw.dll"

OUT="$(run_mock --ddraw=dgv --dry-run 2>&1)"
assert_contains "--ddraw=dgv alias resolves dgvoodoo" "$OUT" "ddraw=dgvoodoo"
assert_contains "--ddraw=dgv WINEPATH" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\wrappers\\gng;Z:${MOCK_WIN}\\ddraw\\dgvoodoo")"
assert_contains "--ddraw=dgv WINEDLLOVERRIDES sets ddraw,d3dimm=n,b" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide2x,glide3x=n;ddraw,d3dimm=n,b")"

OUT="$(run_mock --ddraw=dxw --dry-run 2>&1)"
assert_contains "--ddraw=dxw alias resolves dxwrapper" "$OUT" "ddraw=dxwrapper"
assert_contains "--ddraw=dxw WINEPATH" "$OUT" "$(fmt_q "Z:${MOCK_WIN}\\ddraw\\dxwrapper")"

OUT="$(run_mock --ddraw=ddc --dry-run 2>&1)"
assert_contains "--ddraw=ddc alias resolves ddrawcompat" "$OUT" "ddraw=ddrawcompat"
assert_contains "--ddraw=ddc WINEPATH" "$OUT" "$(fmt_q "Z:${MOCK_WIN}\\ddraw\\ddrawcompat")"

OUT="$(run_mock native --ddraw=cnc-ddraw --dry-run 2>&1)"
assert_contains "native --ddraw=cnc-ddraw WINEPATH" "$OUT" "$(fmt_q "WINEPATH=Z:${MOCK_WIN}\\ddraw\\cnc-ddraw")"
assert_not_contains "native --ddraw=cnc-ddraw omits glide override" "$OUT" "glide2x"

OUT="$(run_mock --no-ddraw --dry-run 2>&1)"
assert_contains "--no-ddraw header" "$OUT" "ddraw=builtin"
assert_contains "--no-ddraw forces ddraw=b last-wins" "$OUT" "$(fmt_q "WINEDLLOVERRIDES=glide,glide2x,glide3x=n;ddraw=b")"
assert_not_contains "--no-ddraw WINEPATH omits ddraw dir" "$OUT" "ddraw\\\\"

cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_ddraw"
cat >> "${MOCK_ROOT}/game/game.sh" <<'EOF'
DEFAULT_DDRAW="cnc-ddraw"
RUN_DDRAW_alt="dgvoodoo"
EOF
OUT="$(run_mock --dry-run 2>&1)"
assert_contains "DEFAULT_DDRAW=cnc-ddraw sets header" "$OUT" "ddraw=cnc-ddraw"
assert_contains "DEFAULT_DDRAW=cnc-ddraw WINEPATH" "$OUT" "$(fmt_q "Z:${MOCK_WIN}\\ddraw\\cnc-ddraw")"
OUT="$(run_mock --variant=alt --dry-run 2>&1)"
assert_contains "RUN_DDRAW_alt=dgvoodoo overrides DEFAULT_DDRAW" "$OUT" "ddraw=dgvoodoo"
assert_contains "RUN_DDRAW_alt=dgvoodoo WINEPATH" "$OUT" "$(fmt_q "Z:${MOCK_WIN}\\ddraw\\dgvoodoo")"
OUT="$(run_mock --no-ddraw --dry-run 2>&1)"
assert_contains "--no-ddraw overrides DEFAULT_DDRAW" "$OUT" "ddraw=builtin"
assert_not_contains "--no-ddraw omits DEFAULT_DDRAW WINEPATH" "$OUT" "ddraw\\\\cnc-ddraw"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor OK for DDRAW_CNC_DIR" "$OUT" "[OK  ] DDRAW_CNC_DIR"
assert_contains "doctor OK for DDRAW_DGVOODOO_DIR" "$OUT" "[OK  ] DDRAW_DGVOODOO_DIR"
assert_contains "doctor OK for DEFAULT_DDRAW" "$OUT" "[OK  ] DEFAULT_DDRAW"
touch "${MOCK_ROOT}/ddraw/cnc-ddraw/glide2x.dll"
OUT="$(run_mock doctor 2>&1)"
rm -f "${MOCK_ROOT}/ddraw/cnc-ddraw/glide2x.dll"
assert_contains "doctor WARNs on glide2x.dll inside ddraw dir" "$OUT" "contains glide*.dll"
mv "${MOCK_ROOT}/game/game.sh.bak_ddraw" "${MOCK_ROOT}/game/game.sh"

# Direct3D Vulkan translator (--d3d=dxvk[@ver] / d7vk[@ver] / --no-d3d) tests
mkdir -p "${MOCK_ROOT}/d3d/dxvk/2.4/x32" "${MOCK_ROOT}/d3d/dxvk/3.2.1/x32" "${MOCK_ROOT}/d3d/d7vk/2.5/x32"
touch "${MOCK_ROOT}/d3d/dxvk/2.4/x32/d3d9.dll" "${MOCK_ROOT}/d3d/dxvk/3.2.1/x32/d3d9.dll" "${MOCK_ROOT}/d3d/dxvk/3.2.1/x32/dxgi.dll"
touch "${MOCK_ROOT}/d3d/d7vk/2.5/x32/ddraw.dll"
OUT="$(run_mock --d3d=d7vk --dry-run 2>&1)"
assert_contains "--d3d=d7vk resolves latest version" "$OUT" "d3d=d7vk@2.5"
assert_contains "--d3d=d7vk stages ddraw.dll" "$OUT" "would stage d3d (d7vk@2.5)"
assert_contains "--d3d=d7vk sets ddraw override" "$OUT" "ddraw=n"
OUT="$(run_mock --d3d=dxvk@2.4 --dry-run 2>&1)"
assert_contains "--d3d=dxvk@2.4 pins explicit version" "$OUT" "d3d=dxvk@2.4"
assert_contains "--d3d=dxvk@2.4 stages d3d9.dll" "$OUT" "would stage d3d (dxvk@2.4)"
OUT="$(run_mock --d3d=dxvk --dry-run 2>&1)"
assert_contains "--d3d=dxvk picks highest version (3.2.1)" "$OUT" "d3d=dxvk@3.2.1"
OUT="$(run_mock --no-d3d --dry-run 2>&1)"
assert_contains "--no-d3d forces builtin" "$OUT" "d3d=builtin"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor lists dxvk versions" "$OUT" "[OK  ] dxvk versions"
assert_contains "doctor lists d7vk versions" "$OUT" "[OK  ] d7vk versions"

# CDIMG_INSTALL & audio-only CDIMG detection tests
mkdir -p "${MOCK_ROOT}/media/MultiDisc"
printf 'FILE "cd1.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n' > "${MOCK_ROOT}/media/MultiDisc/cd1.cue"
printf 'FILE "cd2.bin" BINARY\r\n  TRACK 01 AUDIO\r\n' > "${MOCK_ROOT}/media/MultiDisc/cd2.cue"
cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_cd"
cat >> "${MOCK_ROOT}/game/game.sh" <<'EOF'
CDIMG="${MEDIA_DIR}/MultiDisc/cd2.cue"
CDIMG_INSTALL="${MEDIA_DIR}/MultiDisc/cd1.cue"
EOF
OUT="$(run_mock --dry-run 2>&1)"
assert_contains "run --dry-run uses audio-only CDIMG" "$OUT" "CDIMG=${MOCK_ROOT}/media/MultiDisc/cd2.cue (cdemu dev 0 -> D:: audio-only)"
OUT="$(run_mock install --dry-run 2>&1)"
assert_contains "install --dry-run uses CDIMG_INSTALL" "$OUT" "CDIMG=${MOCK_ROOT}/media/MultiDisc/cd1.cue (cdemu dev 0 -> D:)"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor OK for CDIMG" "$OUT" "[OK  ] CDIMG"
assert_contains "doctor OK for CDIMG_INSTALL" "$OUT" "[OK  ] CDIMG_INSTALL"
mv "${MOCK_ROOT}/game/game.sh.bak_cd" "${MOCK_ROOT}/game/game.sh"

# Canonical INSTALL_CDIMG + init --install-cdimg=PATH tests
cp "${MOCK_ROOT}/game/game.sh" "${MOCK_ROOT}/game/game.sh.bak_icd"
cat >> "${MOCK_ROOT}/game/game.sh" <<'EOF'
CDIMG="${MEDIA_DIR}/MultiDisc/cd2.cue"
INSTALL_CDIMG="${MEDIA_DIR}/MultiDisc/cd1.cue"
EOF
OUT="$(run_mock install --dry-run 2>&1)"
assert_contains "install --dry-run uses INSTALL_CDIMG" "$OUT" "CDIMG=${MOCK_ROOT}/media/MultiDisc/cd1.cue (cdemu dev 0 -> D:)"
OUT="$(run_mock doctor 2>&1)"
assert_contains "doctor OK for INSTALL_CDIMG" "$OUT" "[OK  ] INSTALL_CDIMG"
mv "${MOCK_ROOT}/game/game.sh.bak_icd" "${MOCK_ROOT}/game/game.sh"

INIT_ICD_DIR="${TMP_ROOT}/init-install-cdimg"
OUT="$(GLIDE_WINE_CONF="${MOCK_ROOT}/wine-launcher.conf" "${GLIDE_WINE}" init --game-dir="${INIT_ICD_DIR}" --cdimg="${MOCK_ROOT}/media/MultiDisc/cd2.cue" --install-cdimg="${MOCK_ROOT}/media/MultiDisc/cd1.cue" 2>&1)"
if grep -qF "INSTALL_CDIMG=\"${MOCK_ROOT}/media/MultiDisc/cd1.cue\"" "${INIT_ICD_DIR}/game.sh"; then
  echo "  [PASS] init --install-cdimg writes INSTALL_CDIMG"
  PASS=$((PASS + 1))
else
  echo "  [FAIL] init --install-cdimg did not write INSTALL_CDIMG"
  FAIL=$((FAIL + 1))
fi

echo ""
echo "=== 3. Conflict-free ./run.sh Bash completion dispatcher test ==="
MOCK_DOSBOX_DIR="${TMP_ROOT}/dosbox-game"
mkdir -p "$MOCK_DOSBOX_DIR"
ln -sf "${REPO_ROOT}/tools/glide-dosbox/glide-dosbox" "${MOCK_DOSBOX_DIR}/run.sh"
ln -sf "${GLIDE_WINE}" "${MOCK_ROOT}/game/run.sh"

DISP_OUT="$(bash -c '
  set -euo pipefail
  source "'"${TOOL_DIR}/completions/run-sh-dispatcher.bash"'"

  COMP_WORDS=("'"${MOCK_DOSBOX_DIR}/run.sh"'" "")
  COMP_CWORD=1
  COMPREPLY=()
  _glide_run_sh_dispatch
  echo "DOSBOX_REPLIES=${COMPREPLY[*]}"
  echo "RUN_SH_SPEC_AFTER_DOSBOX=$(complete -p run.sh)"

  COMP_WORDS=("'"${MOCK_ROOT}/game/run.sh"'" "")
  COMP_CWORD=1
  COMPREPLY=()
  _glide_run_sh_dispatch
  echo "WINE_REPLIES=${COMPREPLY[*]}"

  COMP_WORDS=("'"${MOCK_ROOT}/game/run.sh"'" "--preset" "=" "")
  COMP_CWORD=3
  COMPREPLY=()
  _glide_run_sh_dispatch
  echo "WINE_PRESETS=${COMPREPLY[*]}"

  COMP_WORDS=("'"${MOCK_ROOT}/game/run.sh"'" "--ddraw" "=" "")
  COMP_CWORD=3
  COMPREPLY=()
  _glide_run_sh_dispatch
  echo "WINE_DDRAWS=${COMPREPLY[*]}"
')"
assert_contains "dispatcher DOSBox replies include dbx" "$DISP_OUT" "dbx"
assert_contains "dispatcher preserves _glide_run_sh_dispatch on run.sh after DOSBox load" "$DISP_OUT" "RUN_SH_SPEC_AFTER_DOSBOX=complete -o bashdefault -o default -F _glide_run_sh_dispatch run.sh"
assert_contains "dispatcher Wine replies include dgvoodoo" "$DISP_OUT" "dgvoodoo"
assert_contains "dispatcher Wine replies include nglide" "$DISP_OUT" "nglide"
assert_contains "dispatcher Wine --preset= lists hq" "$DISP_OUT" "WINE_PRESETS=default hq software"
assert_contains "dispatcher Wine --ddraw= lists cnc-ddraw" "$DISP_OUT" "cnc-ddraw"
assert_contains "dispatcher Wine --ddraw= lists dgvoodoo" "$DISP_OUT" "dgvoodoo"

echo ""
echo "=== 4. Multi-version wrapper selection (@version) tests ==="
VER_ROOT="${TMP_ROOT}/wrapper-versions"
mkdir -p \
  "${VER_ROOT}/dgv/2.63" \
  "${VER_ROOT}/dgv/v2.8/x32" \
  "${VER_ROOT}/dgv/v2.8.2/x32/Napalm" \
  "${VER_ROOT}/nglide/2.10"
touch \
  "${VER_ROOT}/dgv/2.63/Glide2x.dll" \
  "${VER_ROOT}/dgv/v2.8/x32/Glide2x.dll" \
  "${VER_ROOT}/dgv/v2.8.2/x32/Glide2x.dll" \
  "${VER_ROOT}/dgv/v2.8.2/x32/Napalm/Glide3x.dll" \
  "${VER_ROOT}/nglide/2.10/glide2x.dll"

VER_UNIT_OUT="$(
  source "${TOOL_DIR}/lib/wrappers.sh"
  OPT_DRY_RUN=0
  DGVOODOO_DIR=""
  DGVOODOO_NAPALM_DIR=""
  DGVOODOO_VERSIONS_DIR="${VER_ROOT}/dgv"
  DGVOODOO_DEFAULT_VERSION=""
  NGLIDE_DIR=""
  NGLIDE_VERSIONS_DIR="${VER_ROOT}/nglide"
  NGLIDE_DEFAULT_VERSION=""

  printf 'KNOWN_VER=%s\n' "$(is_known_wrapper 'dgvoodoo@2.8.2' && echo yes || echo no)"
  printf 'KNOWN_EMPTY=%s\n' "$(is_known_wrapper 'dgvoodoo@' && echo yes || echo no)"
  printf 'KNOWN_NATIVE=%s\n' "$(is_known_wrapper 'native@1.0' && echo yes || echo no)"
  printf 'LIST_DGV=%s\n' "$(list_wrapper_versions dgvoodoo | tr '\n' ',' | sed 's/,$//')"

  resolve_wrapper 'dgvoodoo@2.63'
  printf 'V263_DIRS=%s TAG=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_TAG"

  resolve_wrapper 'dgvoodoo@2.8.2'
  printf 'V282_DIRS=%s TAG=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_TAG"

  resolve_wrapper 'dgvoodoo-napalm@2.8.2'
  printf 'VNAP_DIRS=%s TAG=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_TAG"

  resolve_wrapper 'dgvoodoo'
  printf 'LATEST_DIRS=%s VER=%s TAG=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_VERSION" "$WRAPPER_TAG"

  DGVOODOO_DEFAULT_VERSION="v2.8"
  resolve_wrapper 'dgvoodoo'
  printf 'DEF_DIRS=%s VER=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_VERSION"

  resolve_wrapper 'nglide@2.10'
  printf 'NG210_DIRS=%s TAG=%s\n' "${WRAPPER_DIRS[*]}" "$WRAPPER_TAG"
)"
assert_contains "is_known_wrapper accepts dgvoodoo@2.8.2" "$VER_UNIT_OUT" "KNOWN_VER=yes"
assert_contains "is_known_wrapper rejects empty @version" "$VER_UNIT_OUT" "KNOWN_EMPTY=no"
assert_contains "is_known_wrapper rejects native@version" "$VER_UNIT_OUT" "KNOWN_NATIVE=no"
assert_contains "list_wrapper_versions version-sorts subdirs" "$VER_UNIT_OUT" "LIST_DGV=2.63,v2.8,v2.8.2"
assert_contains "dgvoodoo@2.63 resolves direct dir and tag" "$VER_UNIT_OUT" "V263_DIRS=${VER_ROOT}/dgv/2.63 TAG=dgv-2.63"
assert_contains "dgvoodoo@2.8.2 matches v-prefix and x32/ layout" "$VER_UNIT_OUT" "V282_DIRS=${VER_ROOT}/dgv/v2.8.2/x32 TAG=dgv-2.8.2"
assert_contains "dgvoodoo-napalm@2.8.2 prepends Napalm dir" "$VER_UNIT_OUT" "VNAP_DIRS=${VER_ROOT}/dgv/v2.8.2/x32/Napalm ${VER_ROOT}/dgv/v2.8.2/x32 TAG=dgv-napalm-2.8.2"
assert_contains "unversioned dgvoodoo picks latest sorted version when DGVOODOO_DIR unset" "$VER_UNIT_OUT" "LATEST_DIRS=${VER_ROOT}/dgv/v2.8.2/x32 VER=v2.8.2 TAG=dgv"
assert_contains "DGVOODOO_DEFAULT_VERSION overrides latest fallback" "$VER_UNIT_OUT" "DEF_DIRS=${VER_ROOT}/dgv/v2.8/x32 VER=v2.8"
assert_contains "nglide@2.10 resolves versioned nGlide" "$VER_UNIT_OUT" "NG210_DIRS=${VER_ROOT}/nglide/2.10 TAG=nglide-2.10"

# End-to-end CLI dry-run + error handling for @version
OUT="$(DGVOODOO_VERSIONS_DIR="${VER_ROOT}/dgv" run_mock dgvoodoo@2.8.2 --dry-run 2>&1)"
assert_contains "CLI dry-run dgvoodoo@2.8.2 uses x32 WINEPATH" "$OUT" 'v2.8.2\\x32'
assert_contains "CLI dry-run dgvoodoo@2.8.2 sets versioned tag" "$OUT" 'tag=dgv-2.8.2'
OUT="$(DGVOODOO_VERSIONS_DIR="${VER_ROOT}/dgv" run_mock doctor 2>&1)"
assert_contains "doctor prints discovered dgvoodoo versions" "$OUT" "dgvoodoo versions"
assert_contains "doctor lists v2.8.2" "$OUT" "v2.8.2"

if DGVOODOO_VERSIONS_DIR="${VER_ROOT}/dgv" run_mock dgvoodoo@9.99 >/dev/null 2>&1; then
  echo "  [FAIL] unknown @version should fail without --dry-run"
  FAIL=$((FAIL + 1))
else
  echo "  [PASS] unknown @version exits non-zero"
  PASS=$((PASS + 1))
fi

# DGVOODOO_DIR containing versioned subdirs (no top-level DLLs) auto-promotes
# to DGVOODOO_VERSIONS_DIR before any Lutris fallback.
OUT="$(DGVOODOO_VERSIONS_DIR="" DGVOODOO_DIR="${VER_ROOT}/dgv" run_mock dgvoodoo@2.63 --dry-run 2>&1)"
assert_contains "DGVOODOO_DIR with versioned subdirs auto-promotes for @version" "$OUT" 'dgv\\2.63'
OUT="$(DGVOODOO_VERSIONS_DIR="" DGVOODOO_DIR="${VER_ROOT}/dgv" run_mock dgvoodoo@fakever 2>&1 || true)"
assert_contains "DGVOODOO_DIR auto-promotion error points to DGVOODOO_DIR" "$OUT" "not found in ${VER_ROOT}/dgv"

echo ""
echo "=== 5. FHS system path fallback & no hardcoded ~/src/glide-ng ==="
STANDALONE_WINE="${TMP_ROOT}/standalone_glide_wine"
cp -a "$TOOL_DIR" "$STANDALONE_WINE"
FAKE_HOME="${TMP_ROOT}/fake_home"
mkdir -p "${FAKE_HOME}/src/glide-ng/include/glide_ng"
FAKE_FHS_WINE="${TMP_ROOT}/fake_usr_wine"
mkdir -p \
  "${FAKE_FHS_WINE}/share/glide-ng/win32" \
  "${FAKE_FHS_WINE}/share/glide-ng/catalog/games/fhs-win/patches" \
  "${FAKE_FHS_WINE}/share/glide-ng/scripts"
: > "${FAKE_FHS_WINE}/share/glide-ng/win32/glide2x.dll"
cat > "${FAKE_FHS_WINE}/share/glide-ng/catalog/games/fhs-win/game.sh" <<'EOF'
WIN_GAME_DIR="FHSWIN"
RUN_CMD=("GAME.EXE")
EOF
printf '[general]\nbackend = vulkan\n' > "${FAKE_FHS_WINE}/share/glide-ng/catalog/games/fhs-win/glide-ng.ini"
printf '{}\n' > "${FAKE_FHS_WINE}/share/glide-ng/catalog/games/fhs-win/patches/fix.json"
printf '#!/usr/bin/env python3\n' > "${FAKE_FHS_WINE}/share/glide-ng/scripts/apply_catalog_patch.py"

OUT="$(HOME="$FAKE_HOME" GLIDE_WINE_CONF="${TMP_ROOT}/no_such.conf" GLIDE_NG_REPO="" GLIDE_NG_SYS_PREFIX="$FAKE_FHS_WINE" "${STANDALONE_WINE}/glide-wine" doctor 2>&1)"
assert_not_contains "detect_repo_root ignores hardcoded ~/src/glide-ng" "$OUT" "${FAKE_HOME}/src/glide-ng"
assert_contains "FHS fallback discovers GNG_WIN32_DIR" "$OUT" "${FAKE_FHS_WINE}/share/glide-ng/win32"

FHS_WINE_INIT="${TMP_ROOT}/fhs_wine_init"
HOME="$FAKE_HOME" GLIDE_WINE_CONF="${TMP_ROOT}/no_such.conf" GLIDE_NG_REPO="" GLIDE_NG_SYS_PREFIX="$FAKE_FHS_WINE" \
  "${STANDALONE_WINE}/glide-wine" init --game-dir="$FHS_WINE_INIT" --catalog=fhs-win >/dev/null
if [[ -f "${FHS_WINE_INIT}/glide-ng.ini" ]] && grep -qF 'WIN_GAME_DIR="FHSWIN"' "${FHS_WINE_INIT}/game.sh"; then
  echo "  [PASS] FHS catalog init copies game.sh and glide-ng.ini"
  PASS=$((PASS + 1))
else
  echo "  [FAIL] FHS catalog init failed"
  FAIL=$((FAIL + 1))
fi

FHS_PATCH_OUT="$(
  source "${STANDALONE_WINE}/lib/helpers.sh"
  REPO_ROOT=""
  GLIDE_NG_REPO=""
  GLIDE_NG_SYS_PREFIX="$FAKE_FHS_WINE"
  printf 'TOOL=%s\n' "$(find_catalog_patch_tool)"
  printf 'SPEC=%s\n' "$(resolve_catalog_patch_spec fhs-win/fix)"
)"
assert_contains "FHS fallback finds apply_catalog_patch.py" "$FHS_PATCH_OUT" "TOOL=${FAKE_FHS_WINE}/share/glide-ng/scripts/apply_catalog_patch.py"
assert_contains "FHS fallback resolves catalog patch spec" "$FHS_PATCH_OUT" "SPEC=${FAKE_FHS_WINE}/share/glide-ng/catalog/games/fhs-win/patches/fix.json"

echo ""
echo "Summary: ${PASS} passed, ${FAIL} failed."
(( FAIL == 0 ))
