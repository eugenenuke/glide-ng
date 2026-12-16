#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
LAUNCHER_DIR="${REPO_ROOT}/tools/glide-dosbox"
LAUNCHER_BIN="${LAUNCHER_DIR}/glide-dosbox"

PASS_COUNT=0
FAIL_COUNT=0

pass() {
  PASS_COUNT=$((PASS_COUNT + 1))
}

fail() {
  echo "FAIL: $*" >&2
  FAIL_COUNT=$((FAIL_COUNT + 1))
}

assert_contains() {
  local haystack="$1" needle="$2" label="$3"
  if [[ "$haystack" == *"$needle"* ]]; then
    pass
  else
    fail "${label}: expected to find '${needle}' in output:\n${haystack}"
  fi
}

assert_not_contains() {
  local haystack="$1" needle="$2" label="$3"
  if [[ "$haystack" != *"$needle"* ]]; then
    pass
  else
    fail "${label}: did NOT expect to find '${needle}' in output:\n${haystack}"
  fi
}

assert_file_exists() {
  local path="$1" label="$2"
  if [[ -e "$path" ]]; then
    pass
  else
    fail "${label}: expected file/symlink to exist: ${path}"
  fi
}

TMP_ROOT="$(mktemp -d)"
trap 'rm -rf "$TMP_ROOT"' EXIT

# Isolate from host environment and user config files.
unset DEFAULT_MODE DEFAULT_ADMIN_MODE DEFAULT_VARIANT DEFAULT_PRESET GNG_LIBS GNG_OVL_DIR OG_LIBS OGLIBS OG_OVL_DIR HW_OVL_DIR
unset DOSBOX_SVN DOSBOX_X DOSBOX_STAGING DOSBOX_ST MEDIA_DIR
export HOME="${TMP_ROOT}/home"
export XDG_CONFIG_HOME="${TMP_ROOT}/xdg_cfg"
export XDG_DATA_HOME="${TMP_ROOT}/xdg_data"
mkdir -p "$HOME" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"

# 1. Bash syntax validation across all launcher scripts.
bash -n "$LAUNCHER_BIN"
for f in "${LAUNCHER_DIR}/lib/"*.sh "${LAUNCHER_DIR}/completions/glide-dosbox.bash"; do
  bash -n "$f"
done
pass

# 2. Public-repo PII check (must not embed /home/<user>).
if grep -rn '/home/' "$LAUNCHER_DIR" >/dev/null 2>&1; then
  fail "PII check: found hardcoded '/home/' under tools/glide-dosbox/"
else
  pass
fi

# Create controlled fake bins, libs, OVLs, and ICDs.
FAKE_BIN="${TMP_ROOT}/fake_bin"
FAKE_GNG_LIBS="${TMP_ROOT}/gng_libs"
FAKE_OG_LIBS="${TMP_ROOT}/og_libs"
FAKE_GNG_OVL="${TMP_ROOT}/ovl/gng"
FAKE_OG_OVL="${TMP_ROOT}/ovl/og"
FAKE_HW_OVL="${TMP_ROOT}/ovl/hw"
FAKE_ICD="${TMP_ROOT}/icd"
mkdir -p "$FAKE_BIN" "$FAKE_GNG_LIBS" "$FAKE_OG_LIBS" "$FAKE_GNG_OVL" "$FAKE_OG_OVL" "$FAKE_HW_OVL" "$FAKE_ICD"

for exe in dosbox_openglide dosbox-x dosbox-staging; do
  cat > "${FAKE_BIN}/${exe}" <<'EOF'
#!/usr/bin/env bash
exit 0
EOF
  chmod +x "${FAKE_BIN}/${exe}"
done
: > "${FAKE_GNG_LIBS}/libglide2x.so.2.0.0"
: > "${FAKE_GNG_OVL}/glide2x.ovl"
: > "${FAKE_OG_OVL}/GLIDE2X.OVL"
: > "${FAKE_HW_OVL}/GLIDE2X.OVL"
: > "${FAKE_ICD}/10_nvidia.json"
: > "${FAKE_ICD}/50_mesa.json"

CONF_FILE="${TMP_ROOT}/launcher.conf"
cat > "$CONF_FILE" <<EOF
GNG_LIBS="${FAKE_GNG_LIBS}"
GNG_OVL_DIR="${FAKE_GNG_OVL}"
OG_LIBS="${FAKE_OG_LIBS}"
OG_OVL_DIR="${FAKE_OG_OVL}"
HW_OVL_DIR="${FAKE_HW_OVL}"
DOSBOX_SVN="${FAKE_BIN}/dosbox_openglide"
DOSBOX_X="${FAKE_BIN}/dosbox-x"
DOSBOX_STAGING="${FAKE_BIN}/dosbox-staging"
DEFAULT_MODE="gng"
DEFAULT_ADMIN_MODE="gng"
EOF

export GLIDE_DOSBOX_CONF="$CONF_FILE"
export GLIDE_DOSBOX_NVIDIA_EGL_ICD="${FAKE_ICD}/10_nvidia.json"
export GLIDE_DOSBOX_MESA_EGL_ICD="${FAKE_ICD}/50_mesa.json"

# 3. --help output check (outside a game dir).
OUT="$("$LAUNCHER_BIN" --help)"
assert_contains "$OUT" "shell, sh, dos, exec" "--help shell action"
assert_contains "$OUT" "--emu=EMU" "--help orthogonal emu"
assert_contains "$OUT" "--wrapper=WRAP" "--help orthogonal wrapper"
assert_contains "$OUT" "--preset=NAME" "--help preset selector"
assert_contains "$OUT" "--list-presets" "--help list presets"
assert_contains "$OUT" "--exit" "--help --exit flag"
assert_contains "$OUT" "--gpu=GPU" "--help gpu selector"
assert_contains "$OUT" "--install-completion" "--help completion"

# 4. doctor outside and inside a game dir.
OUT="$(cd "$TMP_ROOT" && "$LAUNCHER_BIN" doctor)"
assert_contains "$OUT" "[OK  ] DOSBOX_SVN" "doctor checks DOSBOX_SVN"
assert_contains "$OUT" "[OK  ] GNG_LIBS" "doctor checks GNG_LIBS"
assert_contains "$OUT" "User config   : ${CONF_FILE} (loaded)" "doctor formats loaded user config"
assert_contains "$OUT" "0 warnings" "doctor outside game dir clean"

# 5. init + catalog preset copy + symlink invocation + non-overwrite guard.
GAME_INIT="${TMP_ROOT}/game_init"
OUT="$(cd "$TMP_ROOT" && "$LAUNCHER_BIN" init --game-dir="$GAME_INIT" --cdimg="${TMP_ROOT}/disc.cue" --patch-dir="${TMP_ROOT}/patches" --mode=dbx --catalog=tomb-raider)"
assert_file_exists "${GAME_INIT}/game.sh" "init game.sh"
assert_file_exists "${GAME_INIT}/run.sh" "init run.sh symlink"
assert_file_exists "${GAME_INIT}/glide-ng.ini" "init catalog glide-ng.ini"
assert_file_exists "${GAME_INIT}/glide-ng.hq.ini" "init catalog glide-ng.hq.ini"
assert_file_exists "${GAME_INIT}/glide-ng.software.ini" "init catalog glide-ng.software.ini"
if "$LAUNCHER_BIN" init --game-dir="$GAME_INIT" >/dev/null 2>&1; then
  fail "init should refuse overwriting existing game.sh without --force"
else
  pass
fi

# 6. Symlinked tool dir (`<tmp>/bin/glide-dosbox -> tools/glide-dosbox`) + --install-completion.
STABLE_BIN="${TMP_ROOT}/bin"
mkdir -p "$STABLE_BIN"
ln -sfn "$LAUNCHER_DIR" "${STABLE_BIN}/glide-dosbox"
OUT="$("${STABLE_BIN}/glide-dosbox/glide-dosbox" --install-completion)"
assert_file_exists "${XDG_DATA_HOME}/bash-completion/completions/glide-dosbox" "completion glide-dosbox"
assert_file_exists "${XDG_DATA_HOME}/bash-completion/completions/run.sh" "completion run.sh"
assert_file_exists "${XDG_DATA_HOME}/bash-completion/completions/launch.sh" "completion launch.sh"
COMP_LINK="$(readlink "${XDG_DATA_HOME}/bash-completion/completions/glide-dosbox")"
assert_contains "$COMP_LINK" "${STABLE_BIN}/glide-dosbox/completions/glide-dosbox.bash" "completion symlink preserves stable dir"
RUN_COMP_LINK="$(readlink "${XDG_DATA_HOME}/bash-completion/completions/run.sh")"
assert_contains "$RUN_COMP_LINK" "run-sh-dispatcher.bash" "run.sh completion installs shared conflict-free dispatcher"
OUT="$(bash -c '
  set -euo pipefail
  _sentinel_run_sh() { :; }
  complete -F _sentinel_run_sh run.sh
  source "'"${LAUNCHER_DIR}/completions/glide-dosbox.bash"'"
  complete -p run.sh
')"
assert_contains "$OUT" "_sentinel_run_sh" "sourcing glide-dosbox.bash does not clobber existing run.sh completion"

# 7. Comprehensive game fixture covering all modes, orthogonal overrides, GPU, debug, OVL warning.
GAME_DIR="${TMP_ROOT}/test_game"
PATCH_DIR_REAL="${TMP_ROOT}/patches_real"
mkdir -p "${GAME_DIR}/GAME" "$PATCH_DIR_REAL"
: > "${TMP_ROOT}/game.cue"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${GAME_DIR}/run.sh"

cat > "${GAME_DIR}/game.sh" <<'EOF'
INST_CMD=(-c "INSTALL.EXE")
CONF_CMD=(-c "cd GAME" -c "SETUP.EXE" -c "exit")
PATCH_CMD=(-c "xcopy /y P:\\*.* GAME\\" -c "cd GAME" -c "PATCH.EXE" -c "exit")
SHELL_CMD=()
RUN_CMD=(-c "cd GAME" -c "GAME3DFX.EXE" -c "exit")
GAME_ENV=(CUSTOM_GAME_FLAG=1)
EOF
printf 'CDIMG="%s"\nPATCH_DIR="%s"\n' "${TMP_ROOT}/game.cue" "$PATCH_DIR_REAL" >> "${GAME_DIR}/game.sh"

# Symlink ./run.sh invoked from arbitrary CWD resolves GAME_DIR to test_game.
OUT="$(cd /tmp && "${GAME_DIR}/run.sh" --dry-run)"
assert_contains "$OUT" "cwd=${GAME_DIR} action=run profile=gng" "symlink run resolves GAME_DIR"
assert_contains "$OUT" "GAME3DFX.EXE" "default run invokes RUN_CMD"
assert_contains "$OUT" "CUSTOM_GAME_FLAG=1" "GAME_ENV preserved"

# Direct glide-dosbox invocation uses PWD as GAME_DIR.
OUT="$(cd "$GAME_DIR" && "${STABLE_BIN}/glide-dosbox/glide-dosbox" --dry-run)"
assert_contains "$OUT" "cwd=${GAME_DIR} action=run profile=gng" "direct glide-dosbox resolves CWD"

# Orthogonal override: og + --emu=dbx -> dbx-og.
OUT="$("${GAME_DIR}/run.sh" og --emu=dbx --dry-run)"
assert_contains "$OUT" "profile=dbx-og emu=dbx wrapper=og tag=dbx-og" "og --emu=dbx resolves to dbx-og"
assert_contains "$OUT" "${FAKE_BIN}/dosbox-x" "og --emu=dbx selects dosbox-x"
assert_contains "$OUT" "SDL_VIDEODRIVER=x11" "og --emu=dbx sets SDL_VIDEODRIVER=x11"
assert_contains "$OUT" "LD_LIBRARY_PATH=${FAKE_OG_LIBS}" "og --emu=dbx uses OG_LIBS"
assert_contains "$OUT" "${FAKE_OG_OVL}" "og --emu=dbx mounts OG OVL"

# Built-in preset dbx-og + sw + staging.
OUT="$("${GAME_DIR}/run.sh" dbx-og --dry-run)"
assert_contains "$OUT" "profile=dbx-og" "dbx-og preset"
OUT="$("${GAME_DIR}/run.sh" sw --dry-run)"
assert_contains "$OUT" "profile=sw emu=dbx wrapper=hw" "sw preset"
assert_contains "$OUT" "dosbox-x-sw.conf" "sw uses dosbox-x-sw.conf"
OUT="$("${GAME_DIR}/run.sh" staging --dry-run)"
assert_contains "$OUT" "profile=staging emu=staging wrapper=hw" "staging preset"
assert_contains "$OUT" "--conf ${LAUNCHER_DIR}/configs/dosbox-staging.conf" "staging uses --conf"

# Invalid emulator x wrapper pairs must fail.
if "${GAME_DIR}/run.sh" --emu=svn --wrapper=hw --dry-run >/dev/null 2>&1; then
  fail "expected --emu=svn --wrapper=hw to fail"
else
  pass
fi
if "${GAME_DIR}/run.sh" --emu=staging --wrapper=gng --dry-run >/dev/null 2>&1; then
  fail "expected --emu=staging --wrapper=gng to fail"
else
  pass
fi

# shell mode: empty SHELL_CMD by default, mounts D: & P:, never runs RUN_CMD, --cd starts on D:.
OUT="$("${GAME_DIR}/run.sh" shell --dry-run)"
assert_contains "$OUT" "action=shell" "shell action"
assert_contains "$OUT" "imgmount d" "shell mounts CD D:"
assert_contains "$OUT" "mount p" "shell mounts PATCH_DIR P:"
assert_contains "$OUT" $'\n  c:' "shell defaults to C:"
assert_not_contains "$OUT" "GAME3DFX.EXE" "shell never runs RUN_CMD"

OUT="$("${GAME_DIR}/run.sh" shell --cd --dry-run)"
assert_contains "$OUT" $'\n  d:' "shell --cd starts on D:"

# patch & install (chaining & --no-patch).
OUT="$("${GAME_DIR}/run.sh" patch --dry-run)"
assert_contains "$OUT" "action=patch" "patch action"
assert_contains "$OUT" "mount p" "patch mounts P:"
assert_contains "$OUT" "PATCH.EXE" "patch runs PATCH_CMD"

OUT="$("${GAME_DIR}/run.sh" install --dry-run)"
assert_contains "$OUT" "action=install" "install action"
assert_contains "$OUT" "INSTALL.EXE" "install runs INST_CMD"
assert_contains "$OUT" "action=patch" "install chains patch by default"

OUT="$("${GAME_DIR}/run.sh" install --no-patch --dry-run)"
assert_not_contains "$OUT" "action=patch" "install --no-patch skips patch phase"

# --exec & --no-exit overrides.
OUT="$("${GAME_DIR}/run.sh" --exec "DIR /W" --dry-run)"
assert_contains "$OUT" "  DIR /W" "--exec runs custom DOS command"
assert_not_contains "$OUT" "GAME3DFX.EXE" "--exec skips RUN_CMD"

OUT="$("${GAME_DIR}/run.sh" --no-exit --dry-run)"
assert_contains "$OUT" "GAME3DFX.EXE" "--no-exit preserves main command"
assert_not_contains "$OUT" $'\n  exit' "--no-exit strips trailing exit"

# --gpu flags.
OUT="$("${GAME_DIR}/run.sh" --vk --gpu=discrete --dry-run)"
assert_contains "$OUT" "GLIDE_NG_GPU=discrete" "--gpu=discrete sets GLIDE_NG_GPU"
assert_contains "$OUT" "__NV_PRIME_RENDER_OFFLOAD=1" "--gpu=discrete sets NVIDIA PRIME"

OUT="$("${GAME_DIR}/run.sh" --gl --gpu=integrated --dry-run)"
assert_contains "$OUT" "GLIDE_NG_GPU=integrated" "--gpu=integrated sets GLIDE_NG_GPU"
assert_contains "$OUT" "DRI_PRIME=0" "--gpu=integrated sets DRI_PRIME=0"

OUT="$("${GAME_DIR}/run.sh" --gl --gpu=llvmpipe --dry-run)"
assert_contains "$OUT" "GLIDE_NG_GPU=llvmpipe" "--gpu=llvmpipe sets GLIDE_NG_GPU"
assert_contains "$OUT" "LIBGL_ALWAYS_SOFTWARE=1" "--gpu=llvmpipe sets LIBGL_ALWAYS_SOFTWARE"

OUT="$("${GAME_DIR}/run.sh" --vk --gpu=name:RTX --dry-run)"
assert_contains "$OUT" "GLIDE_NG_GPU=name:RTX" "--gpu=name:RTX sets GLIDE_NG_GPU"

if "${GAME_DIR}/run.sh" --gpu=bogus --dry-run >/dev/null 2>&1; then
  fail "expected --gpu=bogus to fail"
else
  pass
fi

# --crt / --crt=MODE flags and validation.
OUT="$("${GAME_DIR}/run.sh" --vk --crt --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CRT_SHADER=auto" "--crt defaults to auto"
OUT="$("${GAME_DIR}/run.sh" --vk --crt=vga --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CRT_SHADER=vga" "--crt=vga sets vga"
OUT="$("${GAME_DIR}/run.sh" --vk --crt=vga-4k --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CRT_SHADER=vga-4k" "--crt=vga-4k sets vga-4k"
OUT="$("${GAME_DIR}/run.sh" --gl --crt=arcade --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CRT_SHADER=arcade" "--crt=arcade sets arcade"
OUT="$("${GAME_DIR}/run.sh" --vk --crt=off --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CRT_SHADER=off" "--crt=off sets off"
if "${GAME_DIR}/run.sh" --crt=bogus --dry-run >/dev/null 2>&1; then
  fail "expected --crt=bogus to fail"
else
  pass
fi

# Debug scenario 3 + everyday flags.
OUT="$("${GAME_DIR}/run.sh" --vk --debug=3:50-55 --tag=smoke --msaa=4 --uncap --no-splash --card=Voodoo2 --tmu-mem=4 -w --dry-run)"
assert_contains "$OUT" "GLIDE_NG_BACKEND=vulkan" "--vk flag"
assert_contains "$OUT" "GLIDE_NG_TRACE_FRAMES=50-55" "--debug=3 trace frames"
assert_contains "$OUT" "GLIDE_NG_LOG_FILE=./logs/trace_gng_vk_smoke.log" "trace log filename"
assert_contains "$OUT" "GLIDE_NG_MSAA=4" "--msaa=4"
assert_contains "$OUT" "GLIDE_NG_VSYNC=0" "--uncap vsync"
assert_contains "$OUT" "GLIDE_NG_NO_SPLASH=1" "--no-splash"
assert_contains "$OUT" "GLIDE_NG_CARD_MODEL=Voodoo2" "--card"
assert_contains "$OUT" "GLIDE_NG_TMU_MEM_MB=4" "--tmu-mem"
assert_contains "$OUT" "dosbox-windowed.conf" "-w windowed"

# Local GLIDE2X.OVL conflict warning check.
: > "${GAME_DIR}/GAME/GLIDE2X.OVL"
OUT_WARN="$("${GAME_DIR}/run.sh" --dry-run 2>&1)"
assert_contains "$OUT_WARN" "Warning: local GLIDE2X.OVL found in game tree" "local OVL warning"

# 8. Unit test hook helpers (backup_file, extract_patch, strip_glide_ovl) + legacy config aliases.
HELP_DIR="${TMP_ROOT}/helpers_test"
mkdir -p "${HELP_DIR}/sub" "${HELP_DIR}/dest"
echo "orig" > "${HELP_DIR}/target.exe"
(
  source "${LAUNCHER_DIR}/lib/helpers.sh"
  backup_file "${HELP_DIR}/target.exe"
  echo "modified" > "${HELP_DIR}/target.exe"
  backup_file "${HELP_DIR}/target.exe" # must NOT overwrite existing .bak
  [[ "$(cat "${HELP_DIR}/target.exe.bak")" == "orig" ]]

  echo "hi" > "${HELP_DIR}/sub/patch.txt"
  tar -czf "${HELP_DIR}/patch.tar.gz" -C "${HELP_DIR}/sub" patch.txt
  extract_patch "${HELP_DIR}/patch.tar.gz" "${HELP_DIR}/dest"
  [[ "$(cat "${HELP_DIR}/dest/patch.txt")" == "hi" ]]

  : > "${HELP_DIR}/dest/GLIDE2X.OVL"
  strip_glide_ovl "${HELP_DIR}/dest" >/dev/null 2>&1
  [[ ! -e "${HELP_DIR}/dest/GLIDE2X.OVL" ]]

  # Synthetic 16-bit NE + Wise installer helper verification.
  python3 - "${HELP_DIR}" <<'PYEOF'
import pathlib, struct, sys, zlib

help_dir = pathlib.Path(sys.argv[1])

def raw_deflate(payload: bytes) -> bytes:
    c = zlib.compressobj(9, zlib.DEFLATED, -zlib.MAX_WBITS)
    return c.compress(payload) + c.flush()

def build_wise_exe(out_path: pathlib.Path, items: list[tuple[bytes, bytes]]) -> None:
    payloads_blob = bytearray()
    script = bytearray(b"WISE0001")
    for name, data in items:
        d_start = len(payloads_blob)
        crc = zlib.crc32(data) & 0xFFFFFFFF
        payloads_blob += raw_deflate(data) + struct.pack("<I", crc)
        d_end = len(payloads_blob)
        script += struct.pack(
            "<BHIIHHI20sI",
            0x00, 0x0008, d_start, d_end, 0x246A, 0x8593, len(data), b"\x00" * 20, crc
        ) + name + b"\x00"

    script_crc = zlib.crc32(script) & 0xFFFFFFFF
    s0_blob = raw_deflate(bytes(script)) + struct.pack("<I", script_crc)

    stub = bytearray(0x110)
    stub[0:2] = b"MZ"
    struct.pack_into("<I", stub, 0x3C, 0x80)
    stub[0x80:0x82] = b"NE"
    struct.pack_into("<H", stub, 0x80 + 0x1C, 1)
    struct.pack_into("<H", stub, 0x80 + 0x22, 0x40)
    struct.pack_into("<H", stub, 0x80 + 0x24, 0x48)
    struct.pack_into("<H", stub, 0x80 + 0x32, 4)
    struct.pack_into("<HHHH", stub, 0x80 + 0x40, 0x10, 0x10, 0, 0x10)

    out_path.write_bytes(bytes(stub) + (b"\x00" * 16) + s0_blob + bytes(payloads_blob))

build_wise_exe(
    help_dir / "wise_patch.exe",
    [
        (b"%TEMP%\\%READMEFILE%", b"temp readme"),
        (b"%MAINDIR%\\PATCH.EXE", b"MZpatch"),
        (b"%MAINDIR%\\sub\\README.TXT", b"hello wise"),
    ],
)
build_wise_exe(
    help_dir / "wise_traversal.exe",
    [(b"%MAINDIR%\\..\\escape.txt", b"bad")],
)
(help_dir / "not_wise.exe").write_bytes(b"MZ" + (b"\x00" * 128))
PYEOF

  WISE_LIST="$(python3 "${LAUNCHER_DIR}/lib/extract_wise.py" --list "${HELP_DIR}/wise_patch.exe")"
  [[ "$WISE_LIST" == *"%MAINDIR%\\PATCH.EXE"* ]]
  [[ "$WISE_LIST" == *"%MAINDIR%\\sub\\README.TXT"* ]]
  [[ "$WISE_LIST" == *"%TEMP%\\%READMEFILE%"* ]]

  extract_patch "${HELP_DIR}/wise_patch.exe" "${HELP_DIR}/wise_dest"
  [[ "$(cat "${HELP_DIR}/wise_dest/PATCH.EXE")" == "MZpatch" ]]
  [[ "$(cat "${HELP_DIR}/wise_dest/sub/README.TXT")" == "hello wise" ]]
  [[ ! -e "${HELP_DIR}/wise_dest/%TEMP%" ]]
  [[ ! -e "${HELP_DIR}/wise_dest/%READMEFILE%" ]]

  python3 "${LAUNCHER_DIR}/lib/extract_wise.py" -q --all "${HELP_DIR}/wise_patch.exe" "${HELP_DIR}/wise_all"
  [[ "$(cat "${HELP_DIR}/wise_all/%MAINDIR%/PATCH.EXE")" == "MZpatch" ]]
  [[ "$(cat "${HELP_DIR}/wise_all/%MAINDIR%/sub/README.TXT")" == "hello wise" ]]
  [[ "$(cat "${HELP_DIR}/wise_all/%TEMP%/%READMEFILE%")" == "temp readme" ]]

  if python3 "${LAUNCHER_DIR}/lib/extract_wise.py" -q "${HELP_DIR}/wise_traversal.exe" "${HELP_DIR}/wise_bad" 2>/dev/null; then
    exit 1
  fi
  [[ ! -e "${HELP_DIR}/escape.txt" ]]

  rc=0
  python3 "${LAUNCHER_DIR}/lib/extract_wise.py" -q "${HELP_DIR}/not_wise.exe" "${HELP_DIR}/wise_none" 2>/dev/null || rc=$?
  [[ "$rc" -eq 2 ]]
)
pass

LEGACY_CONF="${TMP_ROOT}/legacy.conf"
cat > "$LEGACY_CONF" <<EOF
GNG_LIBS="${FAKE_GNG_LIBS}"
GNG_OVL_DIR="${FAKE_GNG_OVL}"
OGLIBS="${FAKE_OG_LIBS}"
DOSBOX_SVN="${FAKE_BIN}/dosbox_openglide"
DOSBOX_X="${FAKE_BIN}/dosbox-x"
DOSBOX_ST="${FAKE_BIN}/dosbox-staging"
EOF
OUT="$(GLIDE_DOSBOX_CONF="$LEGACY_CONF" "${GAME_DIR}/run.sh" og --dry-run 2>/dev/null)"
assert_not_contains "$OUT" "LD_LIBRARY_PATH=${FAKE_OG_LIBS}" "dropped legacy OGLIBS alias is ignored"
OUT="$(GLIDE_DOSBOX_CONF="$LEGACY_CONF" PATH="/usr/bin:/bin" "${GAME_DIR}/run.sh" st --dry-run 2>/dev/null)"
assert_not_contains "$OUT" "${FAKE_BIN}/dosbox-staging" "dropped legacy DOSBOX_ST alias is ignored"

# 9. Runtime variants (DEFAULT_VARIANT, --variant/--flavor/--flavour, RUN_ENV_*, RUN_MODE_*, --list-variants, completion).
VAR_GAME="${TMP_ROOT}/variant_game"
mkdir -p "${VAR_GAME}/GAME"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${VAR_GAME}/run.sh"
cat > "${VAR_GAME}/game.sh" <<'EOF'
DEFAULT_VARIANT="3dfx"
RUN_CMD_3dfx=(-c "cd GAME" -c "GAME3DFX.EXE" -c "exit")
RUN_CMD_v1=(-c "cd GAME" -c "GAMEV1.EXE" -c "exit")
RUN_CMD_vga_hires=(-c "cd GAME" -c "GAMEVGA.EXE -hires" -c "exit")
GAME_ENV=(SHARED_VAR=1 GLIDE_NG_CARD_MODEL=Voodoo2)
RUN_ENV_v1=(GLIDE_NG_CARD_MODEL=VoodooGraphics VARIANT_VAR=v1)
RUN_MODE_v1="dbx"
EOF

# Default picks DEFAULT_VARIANT without cluttering base tag.
OUT="$("${VAR_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "variant=3dfx" "DEFAULT_VARIANT sets active variant"
assert_contains "$OUT" "tag=gng variant=3dfx" "DEFAULT_VARIANT keeps default tag"
assert_contains "$OUT" "GAME3DFX.EXE" "DEFAULT_VARIANT runs RUN_CMD_3dfx"

# Explicit --variant with hyphen/case aliases, tag isolation, and --list-variants.
OUT="$("${VAR_GAME}/run.sh" --variant=vga_hires --vk --debug=1 --dry-run)"
assert_contains "$OUT" "variant=vga_hires" "--variant=vga_hires active"
assert_contains "$OUT" "tag=gng_vk_vga_hires" "explicit variant isolates debug tag"
assert_contains "$OUT" "GLIDE_NG_PERF_LOG=./logs/perf_gng_vk_vga_hires.csv" "explicit variant isolates perf log"
assert_contains "$OUT" "GAMEVGA.EXE -hires" "explicit variant keeps CLI flag args"

OUT="$("${VAR_GAME}/run.sh" --variant=vga-hires --dry-run)"
assert_contains "$OUT" "GAMEVGA.EXE -hires" "--variant hyphen normalizes to underscore"

OUT="$("${VAR_GAME}/run.sh" --flavor=VGA_HIRES --dry-run)"
assert_contains "$OUT" "GAMEVGA.EXE -hires" "--flavor case-insensitive lookup"

OUT="$("${VAR_GAME}/run.sh" --flavour v1 --dry-run)"
assert_contains "$OUT" "variant=v1" "--flavour space-separated form"
assert_contains "$OUT" "profile=dbx emu=dbx" "RUN_MODE_v1 overrides default profile"
assert_contains "$OUT" "GLIDE_NG_CARD_MODEL=VoodooGraphics VARIANT_VAR=v1" "RUN_ENV_v1 overrides GAME_ENV"
assert_contains "$OUT" "GAMEV1.EXE" "--flavour v1 runs RUN_CMD_v1"

# CLI profile & CLI --card still override RUN_MODE_* and RUN_ENV_*.
OUT="$("${VAR_GAME}/run.sh" gng --variant=v1 --card=Voodoo3 --dry-run)"
assert_contains "$OUT" "profile=gng emu=svn" "CLI profile overrides RUN_MODE_v1"
assert_contains "$OUT" "GLIDE_NG_CARD_MODEL=Voodoo3" "CLI --card overrides RUN_ENV_v1"

# Env DEFAULT_VARIANT override.
OUT="$(DEFAULT_VARIANT=v1 "${VAR_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "variant=v1" "env DEFAULT_VARIANT overrides game.sh"

# --list-variants and doctor variant listing.
OUT="$("${VAR_GAME}/run.sh" --list-variants)"
assert_contains "$OUT" "* 3dfx" "--list-variants marks default variant"
assert_contains "$OUT" "v1" "--list-variants shows v1"
assert_contains "$OUT" "[mode: dbx]" "--list-variants shows RUN_MODE_v1"

OUT="$("${VAR_GAME}/run.sh" doctor)"
assert_contains "$OUT" "Variants" "doctor displays variants row"
assert_contains "$OUT" "3dfx (default)" "doctor marks default variant"

# Error on unknown variant.
if "${VAR_GAME}/run.sh" --variant=missing --dry-run >/dev/null 2>&1; then
  fail "expected --variant=missing to fail"
else
  pass
fi

# Hybrid game (RUN_CMD default + optional RUN_CMD_vga) + --variant=default + unset default error.
HYB_GAME="${TMP_ROOT}/hybrid_game"
mkdir -p "$HYB_GAME"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${HYB_GAME}/run.sh"
cat > "${HYB_GAME}/game.sh" <<'EOF'
RUN_CMD=(-c "MAIN3DFX.EXE")
RUN_CMD_vga=(-c "MAINVGA.EXE")
EOF
OUT="$("${HYB_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "MAIN3DFX.EXE" "hybrid default uses RUN_CMD"
OUT="$("${HYB_GAME}/run.sh" --variant=vga --dry-run)"
assert_contains "$OUT" "MAINVGA.EXE" "hybrid --variant=vga uses RUN_CMD_vga"
OUT="$("${HYB_GAME}/run.sh" --variant=default --dry-run)"
assert_contains "$OUT" "MAIN3DFX.EXE" "hybrid --variant=default selects RUN_CMD"

# Error if RUN_CMD and DEFAULT_VARIANT are both unset while variants exist.
UNSET_GAME="${TMP_ROOT}/unset_var_game"
mkdir -p "$UNSET_GAME"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${UNSET_GAME}/run.sh"
cat > "${UNSET_GAME}/game.sh" <<'EOF'
RUN_CMD_3dfx=(-c "GAME3DFX.EXE")
RUN_CMD_vga=(-c "GAMEVGA.EXE")
EOF
if "${UNSET_GAME}/run.sh" --dry-run >/dev/null 2>&1; then
  fail "expected unset RUN_CMD and DEFAULT_VARIANT with RUN_CMD_* to fail"
else
  pass
fi
OUT="$("${UNSET_GAME}/run.sh" --exec "DIR" --dry-run)"
assert_contains "$OUT" $'\n  DIR' "--exec succeeds even when DEFAULT_VARIANT is unset"

# Bash completion variant extraction helper works read-only without executing game.sh.
OUT="$(
  source "${LAUNCHER_DIR}/completions/glide-dosbox.bash"
  COMP_WORDS=("${VAR_GAME}/run.sh" "--variant=")
  _glide_dosbox_extract_game_variants "${VAR_GAME}/run.sh"
)"
assert_contains "$OUT" "3dfx" "completion extracts 3dfx"
assert_contains "$OUT" "vga_hires" "completion extracts vga_hires"

# DOSBox-SVN config separation: gng uses lfb=full (dosbox-svn.conf), og uses lfb=full_noaux (dosbox-svn-og.conf).
OUT="$("${GAME_DIR}/run.sh" gng --dry-run 2>/dev/null)"
assert_contains "$OUT" "${LAUNCHER_DIR}/configs/dosbox-svn.conf" "gng selects dosbox-svn.conf"
grep -qE '^[[:space:]]*lfb[[:space:]]*=[[:space:]]*full$' "${LAUNCHER_DIR}/configs/dosbox-svn.conf" || fail "dosbox-svn.conf missing lfb = full"
pass

OUT="$("${GAME_DIR}/run.sh" og --dry-run 2>/dev/null)"
assert_contains "$OUT" "${LAUNCHER_DIR}/configs/dosbox-svn-og.conf" "og selects dosbox-svn-og.conf"
grep -qE '^[[:space:]]*lfb[[:space:]]*=[[:space:]]*full_noaux$' "${LAUNCHER_DIR}/configs/dosbox-svn-og.conf" || fail "dosbox-svn-og.conf missing lfb = full_noaux"
pass

# DOSBox-X configs enable dynamic core FPU for pure-DOS 3D performance and keep lfb/no-op keys clean.
OUT="$("${GAME_DIR}/run.sh" dbx --dry-run 2>/dev/null)"
assert_contains "$OUT" "${LAUNCHER_DIR}/configs/dosbox-x.conf" "dbx selects dosbox-x.conf"
grep -qE '^[[:space:]]*lfb[[:space:]]*=[[:space:]]*full$' "${LAUNCHER_DIR}/configs/dosbox-x.conf" || fail "dosbox-x.conf missing lfb = full"
pass
grep -qE '^[[:space:]]*use dynamic core with fpu[[:space:]]*=[[:space:]]*true$' "${LAUNCHER_DIR}/configs/dosbox-x.conf" \
  || fail "dosbox-x.conf missing use dynamic core with fpu = true"
pass

OUT="$("${GAME_DIR}/run.sh" dbx-og --dry-run 2>/dev/null)"
assert_contains "$OUT" "${LAUNCHER_DIR}/configs/dosbox-x-og.conf" "dbx-og selects dosbox-x-og.conf"
OUT="$("${GAME_DIR}/run.sh" og --emu=dbx --dry-run 2>/dev/null)"
assert_contains "$OUT" "${LAUNCHER_DIR}/configs/dosbox-x-og.conf" "og --emu=dbx selects dosbox-x-og.conf"
grep -qE '^[[:space:]]*lfb[[:space:]]*=[[:space:]]*full_noaux$' "${LAUNCHER_DIR}/configs/dosbox-x-og.conf" || fail "dosbox-x-og.conf missing lfb = full_noaux"
pass
grep -qE '^[[:space:]]*use dynamic core with fpu[[:space:]]*=[[:space:]]*true$' "${LAUNCHER_DIR}/configs/dosbox-x-og.conf" \
  || fail "dosbox-x-og.conf missing use dynamic core with fpu = true"
pass

grep -qE '^[[:space:]]*use dynamic core with fpu[[:space:]]*=[[:space:]]*true$' "${LAUNCHER_DIR}/configs/dosbox-x-sw.conf" \
  || fail "dosbox-x-sw.conf missing use dynamic core with fpu = true"
pass
if grep -qE '^[[:space:]]*(output|lfb|splash)[[:space:]]*=' "${LAUNCHER_DIR}/configs/dosbox-x-sw.conf"; then
  fail "dosbox-x-sw.conf should not contain redundant output or no-op lfb/splash keys"
else
  pass
fi
if grep -qE '^[[:space:]]*output[[:space:]]*=' "${LAUNCHER_DIR}/configs/dosbox-staging.conf"; then
  fail "dosbox-staging.conf should not contain redundant output key"
else
  pass
fi

# Validate every catalog game.sh preset (syntax, PII hygiene, init --catalog, --dry-run, --list-variants, doctor).
FAKE_CATALOG_CUE="${TMP_ROOT}/fake_catalog.cue"
FAKE_CATALOG_PATCH="${TMP_ROOT}/fake_catalog_patches"
: > "$FAKE_CATALOG_CUE"
mkdir -p "$FAKE_CATALOG_PATCH"
CATALOG_COUNT=0
for cat_sh in "${REPO_ROOT}/docs/catalog/games/"*/game.sh; do
  [[ -f "$cat_sh" ]] || continue
  # Skip Win32 glide-wine catalog recipes (validated by GlideWineLauncherSmoke).
  grep -qE '^[[:space:]]*WIN_GAME_DIR=' "$cat_sh" && continue
  CATALOG_COUNT=$((CATALOG_COUNT + 1))
  cat_dir="$(dirname "$cat_sh")"
  slug="$(basename "$cat_dir")"

  bash -n "$cat_sh"
  pass

  if grep -nE '/home/|/Users/|C:\\Users\\|3DFX/|\.tar\.zst' "$cat_sh" >/dev/null 2>&1; then
    fail "PII/personal path check failed for ${cat_sh}"
  else
    pass
  fi
  if [[ -f "${cat_dir}/dosbox-override.conf" ]]; then
    if grep -nE '/home/|/Users/|C:\\Users\\|3DFX/|\.tar\.zst' "${cat_dir}/dosbox-override.conf" >/dev/null 2>&1; then
      fail "PII check failed for ${cat_dir}/dosbox-override.conf"
    else
      pass
    fi
  fi

  CAT_INST="${TMP_ROOT}/cat_init_${slug}"
  "${STABLE_BIN}/glide-dosbox/glide-dosbox" init \
    --game-dir="$CAT_INST" \
    --catalog="$slug" \
    --cdimg="$FAKE_CATALOG_CUE" \
    --patch-dir="$FAKE_CATALOG_PATCH" \
    --mode=gng >/dev/null

  assert_file_exists "${CAT_INST}/game.sh" "catalog ${slug} game.sh"
  assert_file_exists "${CAT_INST}/run.sh" "catalog ${slug} run.sh"
  assert_file_exists "${CAT_INST}/glide-ng.ini" "catalog ${slug} glide-ng.ini"
  if [[ -f "${cat_dir}/glide-ng.hq.ini" ]]; then
    assert_file_exists "${CAT_INST}/glide-ng.hq.ini" "catalog ${slug} glide-ng.hq.ini"
  fi
  if [[ -f "${cat_dir}/dosbox-override.conf" ]]; then
    assert_file_exists "${CAT_INST}/dosbox-override.conf" "catalog ${slug} dosbox-override.conf"
  else
    if [[ -e "${CAT_INST}/dosbox-override.conf" ]]; then
      fail "catalog ${slug}: unexpected dosbox-override.conf copied"
    else
      pass
    fi
  fi

  grep -qF "CDIMG=\"${FAKE_CATALOG_CUE}\"" "${CAT_INST}/game.sh" \
    || fail "catalog ${slug}: --cdimg did not update CDIMG in game.sh"
  pass
  grep -qF "PATCH_DIR=\"${FAKE_CATALOG_PATCH}\"" "${CAT_INST}/game.sh" \
    || fail "catalog ${slug}: --patch-dir did not update PATCH_DIR in game.sh"
  pass
  grep -qE '^DEFAULT_MODE="gng"$' "${CAT_INST}/game.sh" \
    || fail "catalog ${slug}: --mode=gng did not override DEFAULT_MODE in game.sh"
  pass

  OUT="$("${CAT_INST}/run.sh" --dry-run 2>/dev/null)"
  assert_contains "$OUT" "imgmount d" "catalog ${slug} --dry-run mounts D:"
  "${CAT_INST}/run.sh" --list-variants >/dev/null
  pass
  OUT="$("${CAT_INST}/run.sh" doctor)"
  assert_contains "$OUT" "0 warnings" "catalog ${slug} doctor clean"
done
if (( CATALOG_COUNT < 9 )); then
  fail "expected at least 9 catalog game.sh presets, found ${CATALOG_COUNT}"
else
  pass
fi

# 10. INI preset selection (--preset/--ini/--config, --list-presets, DEFAULT_PRESET, precedence, og warning, completion).
PRESET_GAME="${TMP_ROOT}/preset_game"
mkdir -p "${PRESET_GAME}/custom"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${PRESET_GAME}/run.sh"
cat > "${PRESET_GAME}/game.sh" <<'EOF'
DEFAULT_PRESET="hq"
RUN_CMD=(-c "GAME.EXE" -c "exit")
RUN_CMD_v1=(-c "GAMEV1.EXE" -c "exit")
RUN_ENV_v1=(GLIDE_NG_CONFIG=/tmp/variant_should_be_overridden.ini)
EOF
: > "${PRESET_GAME}/glide-ng.ini"
: > "${PRESET_GAME}/glide-ng.hq.ini"
: > "${PRESET_GAME}/glide-ng.software.ini"
: > "${PRESET_GAME}/glide-ng.voodoo1.ini"
: > "${PRESET_GAME}/custom/my.ini"

# --list-presets marks DEFAULT_PRESET="hq" and lists all discovered presets.
OUT="$("${PRESET_GAME}/run.sh" --list-presets)"
assert_contains "$OUT" "default" "--list-presets lists default"
assert_contains "$OUT" "* hq" "--list-presets marks DEFAULT_PRESET=hq"
assert_contains "$OUT" "software" "--list-presets lists software"
assert_contains "$OUT" "voodoo1" "--list-presets lists voodoo1"

# --list-presets marks implicit 'default' when DEFAULT_PRESET is unset.
OUT="$(
  sed '/^DEFAULT_PRESET=/d' "${PRESET_GAME}/game.sh" > "${PRESET_GAME}/game_nopdef.sh"
  mv "${PRESET_GAME}/game_nopdef.sh" "${PRESET_GAME}/game.sh"
  "${PRESET_GAME}/run.sh" --list-presets
)"
assert_contains "$OUT" "* default" "--list-presets marks default when DEFAULT_PRESET unset"
cat > "${PRESET_GAME}/game.sh" <<'EOF'
DEFAULT_PRESET="hq"
RUN_CMD=(-c "GAME.EXE" -c "exit")
RUN_CMD_v1=(-c "GAMEV1.EXE" -c "exit")
RUN_ENV_v1=(GLIDE_NG_CONFIG=/tmp/variant_should_be_overridden.ini)
EOF

# doctor lists INI presets row.
OUT="$("${PRESET_GAME}/run.sh" doctor)"
assert_contains "$OUT" "INI presets" "doctor displays INI presets row"
assert_contains "$OUT" "hq (default)" "doctor marks DEFAULT_PRESET hq"

# --preset=hq sets GLIDE_NG_CONFIG, shows preset=hq, and isolates --debug=1 log tag.
OUT="$("${PRESET_GAME}/run.sh" --preset=hq --vk --debug=1 --dry-run)"
assert_contains "$OUT" "preset=hq" "--preset=hq sets dry-run preset tag"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.hq.ini" "--preset=hq exports GLIDE_NG_CONFIG"
assert_contains "$OUT" "GLIDE_NG_PERF_LOG=./logs/perf_gng_vk_hq.csv" "--preset=hq isolates perf log filename"

# --ini=, space-separated --preset sw (alias -> software), --config=<custom.ini>, and --preset=default.
OUT="$("${PRESET_GAME}/run.sh" --ini=voodoo1 --dry-run)"
assert_contains "$OUT" "preset=voodoo1" "--ini=voodoo1 resolves voodoo1"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.voodoo1.ini" "--ini=voodoo1 exports GLIDE_NG_CONFIG"

OUT="$("${PRESET_GAME}/run.sh" --preset sw --dry-run)"
assert_contains "$OUT" "preset=software" "--preset sw aliases software"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.software.ini" "--preset sw points to glide-ng.software.ini"

OUT="$(cd "$TMP_ROOT" && "${PRESET_GAME}/run.sh" --config="${PRESET_GAME}/custom/my.ini" --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/custom/my.ini" "--config=<custom.ini> resolves custom path"

OUT="$("${PRESET_GAME}/run.sh" --preset=default --dry-run)"
assert_contains "$OUT" "preset=default" "--preset=default overrides DEFAULT_PRESET"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.ini" "--preset=default points to glide-ng.ini"

# Precedence: env DEFAULT_PRESET overrides game.sh; explicit CLI --preset overrides both DEFAULT_PRESET and RUN_ENV_* GLIDE_NG_CONFIG.
OUT="$(DEFAULT_PRESET=voodoo1 "${PRESET_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.voodoo1.ini" "env DEFAULT_PRESET overrides game.sh"

OUT="$("${PRESET_GAME}/run.sh" --variant=v1 --preset=hq --dry-run)"
assert_contains "$OUT" "GLIDE_NG_CONFIG=/tmp/variant_should_be_overridden.ini GLIDE_NG_CONFIG=${PRESET_GAME}/glide-ng.hq.ini" "CLI --preset overrides RUN_ENV_* GLIDE_NG_CONFIG"

# Non-gng wrapper (--wrapper=og / profile og) warns on explicit --preset and does NOT export GLIDE_NG_CONFIG.
OUT_OG="$("${PRESET_GAME}/run.sh" og --preset=hq --dry-run 2>&1)"
assert_contains "$OUT_OG" "Warning: --preset=hq only applies to glide-ng" "og --preset=hq warns"
assert_not_contains "$OUT_OG" "GLIDE_NG_CONFIG=" "og --preset=hq does not export GLIDE_NG_CONFIG"

# Error on unknown preset prints available presets.
if ERR_OUT="$("${PRESET_GAME}/run.sh" --preset=nonexistent --dry-run 2>&1)"; then
  fail "expected --preset=nonexistent to fail"
else
  assert_contains "$ERR_OUT" "available: default, hq, software, voodoo1" "unknown preset reports available list"
fi

# Bash completion INI preset extraction helper discovers default, hq, software, voodoo1.
OUT="$(
  source "${LAUNCHER_DIR}/completions/glide-dosbox.bash"
  COMP_WORDS=("${PRESET_GAME}/run.sh" "--preset=")
  _glide_dosbox_extract_ini_presets "${PRESET_GAME}/run.sh"
)"
assert_contains "$OUT" "default" "completion extracts default"
assert_contains "$OUT" "hq" "completion extracts hq"
assert_contains "$OUT" "software" "completion extracts software"
assert_contains "$OUT" "voodoo1" "completion extracts voodoo1"

# 11. Unified [autoexec] conf, auto-call for .bat/extensionless, >11 commands, --exit/--no-exit, and temp conf cleanup.
AUTO_GAME="${TMP_ROOT}/autoexec_game"
mkdir -p "${AUTO_GAME}/GAME"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${AUTO_GAME}/run.sh"
cat > "${AUTO_GAME}/game.sh" <<'EOF'
INST_CMD=("set DOS16M=:8192" "INSTALL.BAT")
CONF_CMD=("cd GAME" "SETSOUND.BAT")
PATCH_CMD=("cd GAME" "P1.EXE" "P2.EXE" "P3.EXE" "P4.EXE" "P5.EXE" "P6.EXE" "P7.EXE" "P8.EXE" "P9.EXE" "P10.EXE" "P11.EXE" "P12.EXE")
SHELL_CMD=("cd GAME")
RUN_CMD=("cd GAME" "GAME3DFX.EXE")
RUN_CMD_extless=("cd GAME" "RUNME")
EOF

OUT="$("${AUTO_GAME}/run.sh" setup --dry-run)"
assert_contains "$OUT" 'autoexec.conf' "dry-run references <autoexec.conf>"
assert_contains "$OUT" "[dry-run] [autoexec]:" "dry-run prints [autoexec] header"
assert_not_contains "$OUT" " -c " "dry-run does not pass -c switches"
assert_contains "$OUT" $'\n  cd GAME\n' "setup cds into GAME"
assert_contains "$OUT" $'\n  call SETSOUND.BAT\n' "setup auto-wraps .bat with call"
assert_contains "$OUT" $'\n  exit' "setup auto-exits by default"

OUT="$("${AUTO_GAME}/run.sh" install --no-patch --dry-run)"
assert_contains "$OUT" $'\n  set DOS16M=:8192\n' "install preserves set command"
assert_contains "$OUT" $'\n  call INSTALL.BAT\n' "install auto-wraps INSTALL.BAT"
assert_contains "$OUT" $'\n  exit' "install auto-exits by default"

OUT="$("${AUTO_GAME}/run.sh" patch --dry-run)"
for n in 1 2 3 4 5 6 7 8 9 10 11 12; do
  assert_contains "$OUT" "  P${n}.EXE" "patch >11 cmds keeps P${n}.EXE"
done
assert_contains "$OUT" $'\n  exit' "patch >11 cmds preserves exit"

OUT="$("${AUTO_GAME}/run.sh" --variant=extless --dry-run)"
assert_contains "$OUT" $'\n  call RUNME\n' "extensionless command auto-wrapped with call"
assert_contains "$OUT" $'\n  exit' "variant auto-exits by default"

OUT="$("${AUTO_GAME}/run.sh" shell --dry-run)"
assert_contains "$OUT" $'\n  cd GAME' "shell executes SHELL_CMD"
assert_not_contains "$OUT" $'\n  exit' "shell stays open by default"

OUT="$("${AUTO_GAME}/run.sh" shell --exit --dry-run)"
assert_contains "$OUT" $'\n  cd GAME\n' "shell --exit keeps SHELL_CMD"
assert_contains "$OUT" $'\n  exit' "shell --exit appends exit"

OUT="$("${AUTO_GAME}/run.sh" --exec "cd GAME" --exec "SETSOUND.BAT" --dry-run)"
assert_contains "$OUT" $'\n  call SETSOUND.BAT' "--exec auto-wraps .bat with call"
assert_not_contains "$OUT" $'\n  exit' "--exec stays open by default"

OUT="$("${AUTO_GAME}/run.sh" --exec "cd GAME" --exec "SETSOUND.BAT" --exit --dry-run)"
assert_contains "$OUT" $'\n  call SETSOUND.BAT\n' "--exec --exit keeps call SETSOUND.BAT"
assert_contains "$OUT" $'\n  exit' "--exec --exit appends exit"

OUT="$("${AUTO_GAME}/run.sh" --exec "cd.." --exec "cd\\" --exec "cd/foo" --exec "cycles fixed 75000" --exec "@INSTALL.BAT" --exec "call SETSOUND.BAT" --dry-run)"
assert_contains "$OUT" $'\n  cd..\n' "normalize leaves cd.. intact"
assert_contains "$OUT" $'\n  cd\\\n' "normalize leaves cd\\ intact"
assert_contains "$OUT" $'\n  cd/foo\n' "normalize leaves cd/foo intact"
assert_contains "$OUT" $'\n  cycles fixed 75000\n' "normalize leaves cycles builtin intact"
assert_contains "$OUT" $'\n  @call INSTALL.BAT\n' "normalize preserves leading @ on .bat"
assert_contains "$OUT" $'\n  call SETSOUND.BAT' "normalize is idempotent on call"
assert_not_contains "$OUT" "call cd" "normalize must not wrap cd"
assert_not_contains "$OUT" "call cycles" "normalize must not wrap cycles"
assert_not_contains "$OUT" "call call" "normalize must not double-wrap call"

for action in "run" "setup" "install --no-patch" "patch"; do
  # shellcheck disable=SC2086
  OUT="$("${AUTO_GAME}/run.sh" $action --no-exit --dry-run)"
  assert_not_contains "$OUT" $'\n  exit' "${action} --no-exit omits trailing exit"
done

# Legacy -c array deduplicates trailing exit and formats clean --list-variants preview.
OUT="$("${GAME_DIR}/run.sh" --dry-run)"
EXIT_LINES="$(printf '%s\n' "$OUT" | grep -c '^  exit$' || true)"
if [[ "$EXIT_LINES" == "1" ]]; then
  pass
else
  fail "expected single deduplicated exit line for legacy GAME_DIR, got ${EXIT_LINES}:\n${OUT}"
fi
OUT="$("${VAR_GAME}/run.sh" --list-variants)"
assert_contains "$OUT" "cd GAME ; GAME3DFX.EXE ; exit" "--list-variants strips -c in preview"
assert_not_contains "$OUT" "-c " "--list-variants omits raw -c switches"

# Bash completion exposes --exit flag.
grep -q -- '--exit' "${LAUNCHER_DIR}/completions/glide-dosbox.bash" || fail "completion missing --exit"
pass

# Real temp conf handoff & automatic cleanup after DOSBox returns.
CAPTURE_BIN="${TMP_ROOT}/capture_dosbox"
CAPTURED_CONF_RECORD="${TMP_ROOT}/captured_conf_path"
cat > "$CAPTURE_BIN" <<EOF
#!/usr/bin/env bash
last_conf=""
while [[ \$# -gt 0 ]]; do
  if [[ "\$1" == "-conf" || "\$1" == "--conf" ]]; then
    shift
    [[ \$# -gt 0 ]] && last_conf="\$1"
  fi
  shift || true
done
if [[ -z "\$last_conf" || ! -f "\$last_conf" ]]; then
  echo "missing temp conf: \$last_conf" >&2
  exit 2
fi
grep -qx '\[autoexec\]' "\$last_conf" || exit 3
grep -qx 'call SETSOUND.BAT' "\$last_conf" || exit 4
grep -qx 'exit' "\$last_conf" || exit 5
printf '%s\n' "\$last_conf" > "${CAPTURED_CONF_RECORD}"
exit 0
EOF
chmod +x "$CAPTURE_BIN"
CAPTURE_LAUNCHER_CONF="${TMP_ROOT}/capture_launcher.conf"
cat > "$CAPTURE_LAUNCHER_CONF" <<EOF
GNG_LIBS="${FAKE_GNG_LIBS}"
GNG_OVL_DIR="${FAKE_GNG_OVL}"
DOSBOX_SVN="${CAPTURE_BIN}"
EOF
GLIDE_DOSBOX_CONF="$CAPTURE_LAUNCHER_CONF" "${AUTO_GAME}/run.sh" setup
assert_file_exists "$CAPTURED_CONF_RECORD" "real invocation wrote captured temp conf record"
CAPTURED_CONF_PATH="$(cat "$CAPTURED_CONF_RECORD")"
if [[ -e "$CAPTURED_CONF_PATH" ]]; then
  fail "temp autoexec conf leaked after glide-dosbox exited: ${CAPTURED_CONF_PATH}"
else
  pass
fi

# 12. GAME_MEDIA_DIR (pre-populated from MEDIA_DIR) and DOS_GAME_DIR support.
VARS_GAME="${TMP_ROOT}/vars_game"
VARS_MEDIA="${TMP_ROOT}/vars_media"
mkdir -p "${VARS_GAME}/extract_src" "$VARS_MEDIA"
: > "${VARS_MEDIA}/DISC.cue"
echo "patched_ok" > "${VARS_GAME}/extract_src/PATCHED.TXT"
tar -czf "${VARS_MEDIA}/patch.tar.gz" -C "${VARS_GAME}/extract_src" PATCHED.TXT
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${VARS_GAME}/run.sh"
cat > "${VARS_GAME}/game.sh" <<'EOF'
GAME_MEDIA_DIR="${MEDIA_DIR:-}"
CDIMG="${GAME_MEDIA_DIR:+${GAME_MEDIA_DIR}/DISC.cue}"
DOS_GAME_DIR="SUB/GAME"
PATCH_ARCHIVE="${GAME_MEDIA_DIR}/patch.tar.gz"
RUN_CMD=("cd ${DOS_GAME_DIR}" "GAME.EXE")
EOF

OUT="$(MEDIA_DIR="$VARS_MEDIA" "${VARS_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "imgmount d \"${VARS_MEDIA}/DISC.cue\" -t iso" "GAME_MEDIA_DIR inherits MEDIA_DIR for CDIMG"
assert_contains "$OUT" $'\n  cd SUB/GAME\n  GAME.EXE\n  exit' "DOS_GAME_DIR expands cleanly inside RUN_CMD"

OUT="$(MEDIA_DIR="$VARS_MEDIA" "${VARS_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[OK  ] GAME_MEDIA_DIR" "doctor reports existing GAME_MEDIA_DIR"
assert_contains "$OUT" "[OK  ] CDIMG" "doctor reports resolved CDIMG"
assert_contains "$OUT" "[INFO] DOS_GAME_DIR" "doctor reports DOS_GAME_DIR before install"
assert_contains "$OUT" "0 warnings" "doctor clean before install"

OUT="$(MEDIA_DIR="${TMP_ROOT}/missing_media_dir" "${VARS_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[WARN] GAME_MEDIA_DIR" "doctor warns when GAME_MEDIA_DIR is missing"

# patch --extract uses DOS_GAME_DIR when PATCH_DEST is unset.
MEDIA_DIR="$VARS_MEDIA" GLIDE_DOSBOX_CONF="$CONF_FILE" "${VARS_GAME}/run.sh" patch --extract
assert_file_exists "${VARS_GAME}/SUB/GAME/PATCHED.TXT" "patch --extract defaults dest to DOS_GAME_DIR"

OUT="$(MEDIA_DIR="$VARS_MEDIA" "${VARS_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[OK  ] DOS_GAME_DIR" "doctor reports OK once DOS_GAME_DIR exists"

# init --media-dir and --dos-dir populate GAME_MEDIA_DIR and DOS_GAME_DIR in template game.sh.
INIT_VARS_GAME="${TMP_ROOT}/init_vars_game"
"${STABLE_BIN}/glide-dosbox/glide-dosbox" init \
  --game-dir="$INIT_VARS_GAME" \
  --media-dir="$VARS_MEDIA" \
  --dos-dir="CUSTOM/SUB" >/dev/null
grep -qF "GAME_MEDIA_DIR=\"${VARS_MEDIA}\"" "${INIT_VARS_GAME}/game.sh" \
  || fail "init --media-dir did not set GAME_MEDIA_DIR"
pass
grep -qF 'DOS_GAME_DIR="CUSTOM/SUB"' "${INIT_VARS_GAME}/game.sh" \
  || fail "init --dos-dir did not set DOS_GAME_DIR"
pass

# init --catalog=archimedean-dynasty --media-dir=... --dos-dir=CUSTOM/AD auto-resolves CDIMG and cd target.
CAT_MEDIA="${TMP_ROOT}/cat_media_ad"
CAT_AD_GAME="${TMP_ROOT}/cat_ad_game"
mkdir -p "$CAT_MEDIA"
: > "${CAT_MEDIA}/AD.cue"
"${STABLE_BIN}/glide-dosbox/glide-dosbox" init \
  --game-dir="$CAT_AD_GAME" \
  --catalog="archimedean-dynasty" \
  --media-dir="$CAT_MEDIA" \
  --dos-dir="CUSTOM/AD" >/dev/null
OUT="$("${CAT_AD_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "imgmount d \"${CAT_MEDIA}/AD.cue\" -t iso" "catalog --media-dir resolves CDIMG"
assert_contains "$OUT" $'\n  cd CUSTOM/AD\n  AD3DFX.EXE\n  exit' "catalog --dos-dir updates RUN_CMD path"
OUT="$("${CAT_AD_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[OK  ] GAME_MEDIA_DIR" "catalog --media-dir doctor GAME_MEDIA_DIR"
assert_contains "$OUT" "[OK  ] CDIMG" "catalog --media-dir doctor CDIMG"
assert_contains "$OUT" "[INFO] DOS_GAME_DIR" "catalog --dos-dir doctor DOS_GAME_DIR"
assert_contains "$OUT" "0 warnings" "catalog --media-dir --dos-dir doctor clean"

# 13. C_FREESIZE, INSTALL_CDIMG, host-only pre_install() (INST_CMD=()), and extract_iso/extract_installshield helpers.
ADV_GAME="${TMP_ROOT}/adv_install_game"
ADV_CD1_DIR="${TMP_ROOT}/adv_cd1_dir"
ADV_CD2_FILE="${TMP_ROOT}/adv_cd2.cue"
mkdir -p "$ADV_GAME" "$ADV_CD1_DIR"
: > "$ADV_CD2_FILE"
echo "dummy_exe_payload" > "${ADV_CD1_DIR}/Rgfx.exe"
chmod 0444 "${ADV_CD1_DIR}/Rgfx.exe"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${ADV_GAME}/run.sh"
cat > "${ADV_GAME}/game.sh" <<EOF
INSTALL_CDIMG="${ADV_CD1_DIR}"
CDIMG="${ADV_CD2_FILE}"
DOS_GAME_DIR="GAME"
C_FREESIZE="512"
INST_CMD=()
RUN_CMD=("cd GAME" "RGFX.EXE")
pre_install() {
  extract_iso "\$INSTALL_CDIMG" "./\${DOS_GAME_DIR}" Rgfx.exe
}
post_install() {
  echo "post_ok" > "./\${DOS_GAME_DIR}/POST.TXT"
  touch "./\${DOS_GAME_DIR}/GLIDE2X.OVL"
  strip_glide_ovl "./\${DOS_GAME_DIR}"
}
EOF

OUT="$("${ADV_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "mount c . -freesize 512" "C_FREESIZE emits -freesize on mount c"
assert_contains "$OUT" "imgmount d \"${ADV_CD2_FILE}\" -t iso" "run mounts CDIMG play disc"

OUT="$("${ADV_GAME}/run.sh" install --no-patch --dry-run)"
assert_contains "$OUT" "[dry-run] would invoke hook pre_install()" "install --dry-run notes pre_install"
assert_contains "$OUT" "[dry-run] install phase has no INST_CMD; shell hooks only." "host-only install skips DOSBox in dry-run"
assert_contains "$OUT" "[dry-run] would invoke hook post_install()" "install --dry-run notes post_install"
assert_not_contains "$OUT" "action=install" "host-only install does not plan DOSBox run"

OUT="$("${ADV_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[OK  ] INSTALL_CDIMG" "doctor checks INSTALL_CDIMG"
assert_contains "$OUT" "[OK  ] C_FREESIZE" "doctor validates C_FREESIZE"
assert_contains "$OUT" "0 warnings" "doctor clean with valid C_FREESIZE and INSTALL_CDIMG"

# Host-only install execution must NOT invoke DOSBox even when DOSBOX_SVN fails on invocation.
FAIL_BIN="${TMP_ROOT}/fail_dosbox"
cat > "$FAIL_BIN" <<'EOF'
#!/usr/bin/env bash
echo "ERROR: DOSBox should not have been invoked" >&2
exit 99
EOF
chmod +x "$FAIL_BIN"
FAIL_LAUNCHER_CONF="${TMP_ROOT}/fail_launcher.conf"
cat > "$FAIL_LAUNCHER_CONF" <<EOF
GNG_LIBS="${FAKE_GNG_LIBS}"
GNG_OVL_DIR="${FAKE_GNG_OVL}"
DOSBOX_SVN="${FAIL_BIN}"
EOF
GLIDE_DOSBOX_CONF="$FAIL_LAUNCHER_CONF" "${ADV_GAME}/run.sh" install --no-patch
assert_file_exists "${ADV_GAME}/GAME/Rgfx.exe" "pre_install extract_iso copied target"
if [[ -w "${ADV_GAME}/GAME/Rgfx.exe" ]]; then
  pass
else
  fail "extract_iso did not make copied 0444 file user-writable"
fi
assert_file_exists "${ADV_GAME}/GAME/POST.TXT" "post_install executed after pre_install"
if [[ -e "${ADV_GAME}/GAME/GLIDE2X.OVL" ]]; then
  fail "strip_glide_ovl in post_install should remove local GLIDE2X.OVL"
else
  pass
fi

# When game is already installed, missing INSTALL_CDIMG degrades to INFO (0 warnings).
rm -rf "$ADV_CD1_DIR"
OUT="$("${ADV_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[INFO] INSTALL_CDIMG" "doctor downgrades missing INSTALL_CDIMG after install"
assert_contains "$OUT" "0 warnings" "doctor clean with missing INSTALL_CDIMG once installed"

# INSTALL_CDIMG with non-empty INST_CMD overrides CDIMG on install phase (directory -> mount d ... -t cdrom, file -> imgmount d ... -t iso).
INST_ISO_GAME="${TMP_ROOT}/inst_iso_game"
INST_CD1_FILE="${TMP_ROOT}/inst_cd1.iso"
: > "$INST_CD1_FILE"
"${STABLE_BIN}/glide-dosbox/glide-dosbox" init \
  --game-dir="$INST_ISO_GAME" \
  --cdimg="$ADV_CD2_FILE" \
  --install-cdimg="$INST_CD1_FILE" >/dev/null
grep -qF "INSTALL_CDIMG=\"${INST_CD1_FILE}\"" "${INST_ISO_GAME}/game.sh" \
  || fail "init --install-cdimg did not set INSTALL_CDIMG"
pass
cat >> "${INST_ISO_GAME}/game.sh" <<'EOF'
INST_CMD=("INSTALL.EXE")
RUN_CMD=("GAME.EXE")
EOF
OUT="$("${INST_ISO_GAME}/run.sh" install --no-patch --dry-run)"
assert_contains "$OUT" "imgmount d \"${INST_CD1_FILE}\" -t iso" "install uses INSTALL_CDIMG file instead of CDIMG"
OUT="$("${INST_ISO_GAME}/run.sh" --dry-run)"
assert_contains "$OUT" "imgmount d \"${ADV_CD2_FILE}\" -t iso" "run still mounts CDIMG play disc"

# Directory INSTALL_CDIMG emits mount d ... -t cdrom during install.
INST_DIR_MOUNT="${TMP_ROOT}/inst_cd1_dir_mount"
mkdir -p "$INST_DIR_MOUNT"
printf 'INSTALL_CDIMG="%s"\n' "$INST_DIR_MOUNT" >> "${INST_ISO_GAME}/game.sh"
OUT="$("${INST_ISO_GAME}/run.sh" install --no-patch --dry-run)"
assert_contains "$OUT" "mount d \"${INST_DIR_MOUNT}\" -t cdrom" "directory INSTALL_CDIMG uses mount -t cdrom"

# Invalid C_FREESIZE fails fast in --dry-run and warns in doctor.
BAD_FREE_GAME="${TMP_ROOT}/bad_freesize_game"
mkdir -p "$BAD_FREE_GAME"
ln -sf "${STABLE_BIN}/glide-dosbox/glide-dosbox" "${BAD_FREE_GAME}/run.sh"
cat > "${BAD_FREE_GAME}/game.sh" <<'EOF'
C_FREESIZE="not_a_number"
RUN_CMD=("GAME.EXE")
EOF
if "${BAD_FREE_GAME}/run.sh" --dry-run >/dev/null 2>&1; then
  fail "invalid C_FREESIZE should fail --dry-run"
else
  pass
fi
OUT="$("${BAD_FREE_GAME}/run.sh" doctor)"
assert_contains "$OUT" "[WARN] C_FREESIZE" "doctor warns on invalid C_FREESIZE"

# extract_iso / extract_installshield fail cleanly on missing inputs, and completion exposes --install-cdimg.
if ( source "${LAUNCHER_DIR}/lib/helpers.sh" && extract_iso "${TMP_ROOT}/no_such.iso" "${TMP_ROOT}/out_none" >/dev/null 2>&1 ); then
  fail "extract_iso should fail on missing image"
else
  pass
fi
if ( source "${LAUNCHER_DIR}/lib/helpers.sh" && extract_installshield "${TMP_ROOT}/no_such.cab" "${TMP_ROOT}/out_cab" >/dev/null 2>&1 ); then
  fail "extract_installshield should fail on missing cabinet"
else
  pass
fi
grep -q -- '--install-cdimg' "${LAUNCHER_DIR}/completions/glide-dosbox.bash" || fail "completion missing --install-cdimg"
pass

# 14. Space-separated --wrapper <name>, GLIDE_NG_REPO override, and FHS fallback discovery.
OUT="$("${GAME_DIR}/run.sh" --wrapper og --dry-run 2>/dev/null)"
assert_contains "$OUT" "wrapper=og" "space-separated --wrapper og"
assert_contains "$OUT" "LD_LIBRARY_PATH=${FAKE_OG_LIBS}" "space-separated --wrapper og uses OG_LIBS"
if "${GAME_DIR}/run.sh" --wrapper --dry-run >/dev/null 2>&1; then
  fail "bare --wrapper without value should fail"
else
  pass
fi

STANDALONE_DB="${TMP_ROOT}/standalone_glide_dosbox"
cp -a "$LAUNCHER_DIR" "$STANDALONE_DB"
FAKE_FHS="${TMP_ROOT}/fake_usr"
mkdir -p \
  "${FAKE_FHS}/lib" \
  "${FAKE_FHS}/share/glide-ng/dos" \
  "${FAKE_FHS}/share/glide-ng/catalog/games/fhs-game"
: > "${FAKE_FHS}/lib/libglide2x.so"
: > "${FAKE_FHS}/share/glide-ng/dos/GLIDE2X.OVL"
cat > "${FAKE_FHS}/share/glide-ng/catalog/games/fhs-game/game.sh" <<'EOF'
DOS_GAME_DIR="FHSGAME"
RUN_CMD=("FHS.EXE")
EOF
printf '[general]\nbackend = vulkan\n' > "${FAKE_FHS}/share/glide-ng/catalog/games/fhs-game/glide-ng.ini"

OUT="$(GLIDE_DOSBOX_CONF="${TMP_ROOT}/no_such.conf" GLIDE_NG_REPO="$REPO_ROOT" "${STANDALONE_DB}/glide-dosbox" doctor 2>&1)"
assert_contains "$OUT" "Repo root     : ${REPO_ROOT}" "GLIDE_NG_REPO sets REPO_ROOT from standalone copy"

OUT="$(GLIDE_DOSBOX_CONF="${TMP_ROOT}/no_such.conf" GLIDE_NG_REPO="" GLIDE_NG_SYS_PREFIX="$FAKE_FHS" "${STANDALONE_DB}/glide-dosbox" doctor 2>&1)"
assert_contains "$OUT" "[OK  ] GNG_LIBS" "FHS fallback discovers GNG_LIBS"
assert_contains "$OUT" "${FAKE_FHS}/lib" "FHS fallback resolves /usr/lib"
assert_contains "$OUT" "[OK  ] GNG_OVL_DIR" "FHS fallback discovers GNG_OVL_DIR"
assert_contains "$OUT" "${FAKE_FHS}/share/glide-ng/dos" "FHS fallback resolves /usr/share/glide-ng/dos"

FHS_INIT_GAME="${TMP_ROOT}/fhs_init_game"
GLIDE_DOSBOX_CONF="${TMP_ROOT}/no_such.conf" GLIDE_NG_REPO="" GLIDE_NG_SYS_PREFIX="$FAKE_FHS" \
  "${STANDALONE_DB}/glide-dosbox" init --game-dir="$FHS_INIT_GAME" --catalog=fhs-game >/dev/null
assert_file_exists "${FHS_INIT_GAME}/game.sh" "FHS catalog init creates game.sh"
assert_file_exists "${FHS_INIT_GAME}/glide-ng.ini" "FHS catalog init copies glide-ng.ini"
grep -qF 'DOS_GAME_DIR="FHSGAME"' "${FHS_INIT_GAME}/game.sh" || fail "FHS catalog init did not copy catalog game.sh"
pass

if (( FAIL_COUNT > 0 )); then
  echo "test_glide_dosbox.sh: ${PASS_COUNT} passed, ${FAIL_COUNT} failed." >&2
  exit 1
fi
echo "test_glide_dosbox.sh: all ${PASS_COUNT} checks passed."
