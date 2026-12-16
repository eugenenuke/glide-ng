# Standalone commands (help, init, doctor, completion install) for glide-dosbox.

usage() {
  cat <<'EOF'
Usage:
  glide-dosbox [ACTION] [PROFILE] [OPTIONS...] [--] [extra dosbox args...]
  glide-dosbox init [--media-dir=DIR] [--cdimg=PATH] [--install-cdimg=PATH] [--patch-dir=DIR] [--dos-dir=SUBDIR] [--catalog=SLUG] [--mode=PROFILE] [--force] [--no-symlink]
  glide-dosbox doctor
  glide-dosbox --install-completion

Actions:
  run                      Launch game via RUN_CMD (default action)
  shell, sh, dos, exec     Open interactive DOSBox prompt (uses SHELL_CMD; empty () by default; never runs RUN_CMD)
  install                  Run pre_install(), INST_CMD (D: if INSTALL_CDIMG/CDIMG set; skips DOSBox when INST_CMD=() with hooks), post_install(), then auto-patch (unless --no-patch)
  patch                    Run pre_patch(), PATCH_CMD (mounts P: if PATCH_DIR set), and post_patch()
  setup, conf, reconfigure Run CONF_CMD using admin profile
  init                     Create starter ./game.sh (+ ./run.sh symlink; --catalog copies game.sh, glide-ng*.ini, dosbox-override.conf)
  doctor, info             Check binaries, OVL/shared libraries, GPU ICDs, and ./game.sh health

Profiles & Orthogonal Overrides:
  gng                      DOSBox-SVN + glide-ng (default unless DEFAULT_MODE overridden)
  og                       DOSBox-SVN + OpenGLide
  dbx                      DOSBox-X + glide-ng (defaults SDL_VIDEODRIVER=x11)
  dbx-og                   DOSBox-X + OpenGLide
  sw, dbx-sw               DOSBox-X built-in software Voodoo (no glide-ng)
  st, staging              DOSBox Staging built-in software Voodoo (no glide-ng)
  --emu=EMU                Override emulator (svn | dbx | staging) — e.g. `run.sh og --emu=dbx`
  --wrapper=WRAP           Override Glide target (gng | og | hw)

GPU & Backend Selection:
  --vk, --vulkan           Force glide-ng Vulkan backend
  --gl, --gles             Force glide-ng OpenGL ES backend
  --sw, --software         Force glide-ng Software CPU backend
  --backend=BACKEND        Explicit glide-ng backend (vk | gl | sw)
  --gpu=GPU                Select host GPU (default | discrete | integrated | llvmpipe | name:<substr>)

Execution & Shell Control:
  --variant=NAME           Select per-game runtime variant from RUN_CMD_<NAME> (`--flavor=`, `--flavour=`)
  --list-variants          List runtime variants defined in ./game.sh and exit
  --preset=NAME            Select glide-ng*.ini preset (e.g. default, hq, voodoo1, sw) or path (`--ini=`, `--config=`)
  --list-presets           List glide-ng*.ini presets in game directory and exit
  --exec CMD               Replace DOS commands with CMD (repeatable; auto-calls .bat; stays open unless --exit)
  --exit                   Exit DOSBox automatically after commands finish (overrides shell/--exec default)
  --no-exit                Keep DOSBox open at the DOS prompt after commands finish (overrides run/install/patch/setup default)
  --cd                     In `shell` (or `--exec`), start on D: when CDIMG is set
  --no-patch               In `install`, skip automatic `PATCH_CMD` / patch hook chaining
  --extract                In `patch`, extract PATCH_ARCHIVE / PATCH_ARCHIVES into PATCH_DEST (default: DOS_GAME_DIR or .)
  --game-dir=DIR, -C DIR   Run against game directory DIR instead of invoked symlink/CWD

Debug Scenarios (--debug[=SCENARIO], writes under ./logs/):
  --debug, --debug=1, --debug=perf
                           Full HUD + per-frame perf CSV + info log
  --debug=2, --debug=diag, --debug=debug
                           Perf scenario + debug logging + console output
  --debug=3[:A-B], --debug=trace[:A-B]
                           Perf scenario + trace on api,lfb,tex,perf (default frames 100-105)
  --debug=4, --debug=visual, --debug=snap
                           Perf scenario + periodic FX_GLIDE_SNAPSHOT (./logs/shots_<tag>/@60+60:15)
  --debug=wsi              WSI/general debug log + console output + windowed mode

Everyday Overrides (take precedence over game.sh and glide-ng.ini):
  --hud[=SPEC]             Enable HUD overlay (default: full)
  --perf[=FILE]            Record per-frame perf CSV (default: ./logs/perf_<tag>.csv)
  --log[=LEVEL]            Set log level (default: debug) and default ./logs/<tag>.log
  --log-file=FILE          Override glide-ng log file path
  --tag=SUFFIX             Append custom suffix to auto-generated log/perf/shot filenames (`--suffix=`)
  --console                Mirror glide-ng log output to stdout
  --trace=A-B              Trace api,lfb,tex,perf for frame range A-B (implies level=trace)
  --snap=SPEC              Set FX_GLIDE_SNAPSHOT (e.g. shots/@60+60:15)
  -w, --windowed           Force windowed mode via configs/dosbox-windowed.conf
  --uncap                  Disable VSync and FPS cap (GLIDE_NG_VSYNC=0, GLIDE_NG_MAX_FPS=0)
  --msaa=N                 Override MSAA sample count (1, 2, 4, 8, 16)
  --no-splash              Skip automatic 3dfx startup splash animation
  --card=MODEL             Override card_model (VoodooGraphics, Voodoo2, Voodoo3, Voodoo5, ...)
  --tmu-mem=MB             Override per-TMU RAM in MB (GLIDE_NG_TMU_MEM_MB)
  --crt[=MODE]             Enable Hyllian CRT shader (off|auto|vga|vga-4k|arcade; default: auto when bare)
  --dry-run                Print resolved command and environment without launching DOSBox

Setup / Help:
  --install-completion     Install Bash completions for glide-dosbox, run.sh, and launch.sh
  -h, --help               Show this help message

Configuration Paths & Notes:
  - Host config file: ${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/dosbox-launcher.conf (override: GLIDE_DOSBOX_CONF).
    See templates/launcher.conf.example; auto-discovers repo build_release/ or build/ outputs when omitted.
  - Per-game files: ./game.sh, optional ./glide-ng.ini, optional ./dosbox-override.conf.
  - Extra DOSBox flags after action/profile or `--` are forwarded verbatim.

Examples:
  ./run.sh --vk --debug=1
  ./run.sh --preset=hq
  ./run.sh --variant=hires
  ./run.sh og --emu=dbx
  ./run.sh shell --cd
  ./run.sh --exec "dir /w"
  ./run.sh --exec "SETSOUND.BAT" --exit
  ./run.sh --vk --gpu=discrete -w
EOF
}

resolve_completion_target() {
  if [[ -f "${INVOKED_TOOL_DIR}/completions/glide-dosbox.bash" ]]; then
    echo "${INVOKED_TOOL_DIR}/completions/glide-dosbox.bash"
    return 0
  fi
  if [[ -L "$INVOKED_SCRIPT" ]]; then
    local link_dest link_dir
    link_dest="$(readlink "$INVOKED_SCRIPT")"
    if [[ "$link_dest" != /* ]]; then
      link_dest="$(cd "$(dirname "$INVOKED_SCRIPT")" && pwd)/$link_dest"
    fi
    link_dir="$(dirname "$link_dest")"
    if [[ -f "${link_dir}/completions/glide-dosbox.bash" ]]; then
      echo "${link_dir}/completions/glide-dosbox.bash"
      return 0
    fi
  fi
  echo "${TOOL_DIR}/completions/glide-dosbox.bash"
}

resolve_run_sh_dispatcher() {
  local target="${1:-}"
  local target_dir=""
  [[ -n "$target" ]] && target_dir="$(dirname "$target")"
  local sys_prefix="${GLIDE_NG_SYS_PREFIX:-/usr}"
  local cand
  for cand in \
    "${target_dir:+${target_dir}/run-sh-dispatcher.bash}" \
    "${TOOL_DIR}/../glide-wine/completions/run-sh-dispatcher.bash" \
    "${sys_prefix}/share/glide-ng/completions/run-sh-dispatcher.bash"; do
    if [[ -n "$cand" && -f "$cand" ]]; then
      echo "$cand"
      return 0
    fi
  done
  echo "$target"
}

install_completion() {
  local comp_dir="${XDG_DATA_HOME:-$HOME/.local/share}/bash-completion/completions"
  local target dispatcher
  target="$(resolve_completion_target)"
  dispatcher="$(resolve_run_sh_dispatcher "$target")"
  mkdir -p "$comp_dir"
  ln -sf "$target" "${comp_dir}/glide-dosbox"
  ln -sf "$dispatcher" "${comp_dir}/run.sh"
  ln -sf "$target" "${comp_dir}/launch.sh"
  echo "Installed Bash completion symlinks in ${comp_dir}:"
  echo "  glide-dosbox -> ${target}"
  echo "  run.sh       -> ${dispatcher}"
  echo "  launch.sh    -> ${target}"
  echo "Activates automatically via bash-completion (open a new shell or re-source completion)."
}

escape_dquote() {
  local s="$1"
  s="${s//\\/\\\\}"
  s="${s//\"/\\\"}"
  s="${s//\$/\\\$}"
  echo "$s"
}

set_or_prepend_sh_var() {
  local file="$1" var="$2" val="$3"
  local q_val tmp_file replaced=0 line
  q_val="$(escape_dquote "$val")"
  tmp_file="$(mktemp "${file}.tmp.XXXXXX")"

  # Pass 1: replace existing uncommented assignment if present.
  if grep -qE "^${var}=" "$file"; then
    while IFS= read -r line || [[ -n "$line" ]]; do
      if [[ "$replaced" -eq 0 && "$line" =~ ^${var}= ]]; then
        printf '%s="%s"\n' "$var" "$q_val"
        replaced=1
      else
        printf '%s\n' "$line"
      fi
    done < "$file" > "$tmp_file"
    mv "$tmp_file" "$file"
    return 0
  fi

  # Pass 2: uncomment and replace existing commented assignment if present.
  if grep -qE "^#[[:space:]]*${var}=" "$file"; then
    while IFS= read -r line || [[ -n "$line" ]]; do
      if [[ "$replaced" -eq 0 && "$line" =~ ^#[[:space:]]*${var}= ]]; then
        printf '%s="%s"\n' "$var" "$q_val"
        replaced=1
      else
        printf '%s\n' "$line"
      fi
    done < "$file" > "$tmp_file"
    mv "$tmp_file" "$file"
    return 0
  fi

  # Pass 3: prepend after leading comment/blank header lines.
  while IFS= read -r line || [[ -n "$line" ]]; do
    if [[ "$replaced" -eq 0 && ! "$line" =~ ^[[:space:]]*(#.*)?$ ]]; then
      printf '%s="%s"\n' "$var" "$q_val"
      replaced=1
    fi
    printf '%s\n' "$line"
  done < "$file" > "$tmp_file"
  if [[ "$replaced" -eq 0 ]]; then
    printf '%s="%s"\n' "$var" "$q_val" >> "$tmp_file"
  fi
  mv "$tmp_file" "$file"
}

cmd_init() {
  local media_dir="" cdimg="" install_cdimg="" patch_dir="" dos_game_dir="" catalog="" mode="" force=0 no_symlink=0
  local arg
  for arg in "$@"; do
    case "$arg" in
      --media-dir=*|--game-media-dir=*) media_dir="${arg#*=}" ;;
      --cdimg=*) cdimg="${arg#*=}" ;;
      --install-cdimg=*) install_cdimg="${arg#*=}" ;;
      --patch-dir=*) patch_dir="${arg#*=}" ;;
      --dos-dir=*|--dos-game-dir=*) dos_game_dir="${arg#*=}" ;;
      --catalog=*) catalog="${arg#*=}" ;;
      --mode=*) mode="${arg#*=}" ;;
      --force) force=1 ;;
      --no-symlink) no_symlink=1 ;;
      *)
        echo "Error: unknown init option '$arg'." >&2
        echo "Usage: glide-dosbox init [--media-dir=DIR] [--cdimg=PATH] [--install-cdimg=PATH] [--patch-dir=DIR] [--dos-dir=SUBDIR] [--catalog=SLUG] [--mode=PROFILE] [--force] [--no-symlink]" >&2
        exit 1
        ;;
    esac
  done

  if [[ -n "$mode" ]] && ! is_known_profile "$mode"; then
    echo "Error: invalid --mode '$mode' (expected gng, og, dbx, dbx-og, sw, dbx-sw, st, or staging)." >&2
    exit 1
  fi

  mkdir -p "$GAME_DIR"
  cd "$GAME_DIR"

  if [[ -f ./game.sh && "$force" -eq 0 ]]; then
    echo "Error: ${GAME_DIR}/game.sh already exists (pass --force to overwrite)." >&2
    exit 1
  fi

  local catalog_dir=""
  if [[ -n "$catalog" ]]; then
    catalog_dir="$(discover_catalog_dir "$catalog")"
  fi

  if [[ -n "$catalog_dir" && -f "${catalog_dir}/game.sh" ]]; then
    cp "${catalog_dir}/game.sh" ./game.sh
    echo "Copied catalog game.sh docs/catalog/games/${catalog}/game.sh -> ${GAME_DIR}/game.sh"
  else
    cp "${TOOL_DIR}/templates/game.sh.template" ./game.sh
    echo "Created ${GAME_DIR}/game.sh"
  fi

  [[ -n "$media_dir" ]] && set_or_prepend_sh_var ./game.sh GAME_MEDIA_DIR "$media_dir"
  [[ -n "$cdimg" ]] && set_or_prepend_sh_var ./game.sh CDIMG "$cdimg"
  [[ -n "$install_cdimg" ]] && set_or_prepend_sh_var ./game.sh INSTALL_CDIMG "$install_cdimg"
  [[ -n "$patch_dir" ]] && set_or_prepend_sh_var ./game.sh PATCH_DIR "$patch_dir"
  [[ -n "$dos_game_dir" ]] && set_or_prepend_sh_var ./game.sh DOS_GAME_DIR "$dos_game_dir"
  [[ -n "$mode" ]] && set_or_prepend_sh_var ./game.sh DEFAULT_MODE "$mode"

  if [[ "$no_symlink" -eq 0 ]]; then
    local link_target
    if [[ "$INVOKED_BASE" == "glide-dosbox" ]]; then
      link_target="${INVOKED_TOOL_DIR}/glide-dosbox"
    elif [[ -L "$INVOKED_SCRIPT" ]]; then
      link_target="$(readlink "$INVOKED_SCRIPT")"
      [[ "$link_target" != /* ]] && link_target="${TOOL_DIR}/glide-dosbox"
    else
      link_target="${TOOL_DIR}/glide-dosbox"
    fi
    if [[ ! -e ./run.sh || -L ./run.sh || "$force" -eq 1 ]]; then
      ln -sf "$link_target" ./run.sh
      echo "Linked ${GAME_DIR}/run.sh -> ${link_target}"
    else
      echo "Note: ${GAME_DIR}/run.sh exists and is not a symlink; left untouched."
    fi
  fi

  if [[ -n "$catalog" ]]; then
    if [[ -n "$catalog_dir" && -d "$catalog_dir" ]]; then
      local copied_inis=0 ini_src ini_base
      local nullglob_was_set=0
      shopt -q nullglob && nullglob_was_set=1
      shopt -s nullglob
      for ini_src in "${catalog_dir}"/glide-ng*.ini; do
        [[ -f "$ini_src" ]] || continue
        ini_base="$(basename "$ini_src")"
        if [[ -f "./${ini_base}" && "$force" -eq 0 ]]; then
          echo "Note: ${GAME_DIR}/${ini_base} already exists; left untouched."
        else
          cp "$ini_src" "./${ini_base}"
          echo "Copied catalog preset docs/catalog/games/${catalog}/${ini_base} -> ${GAME_DIR}/${ini_base}"
        fi
        copied_inis=$((copied_inis + 1))
      done
      (( ! nullglob_was_set )) && shopt -u nullglob
      if (( copied_inis == 0 )); then
        echo "Warning: catalog glide-ng*.ini not found for '${catalog}'." >&2
      fi

      if [[ -f "${catalog_dir}/dosbox-override.conf" ]]; then
        if [[ -f ./dosbox-override.conf && "$force" -eq 0 ]]; then
          echo "Note: ${GAME_DIR}/dosbox-override.conf already exists; left untouched."
        else
          cp "${catalog_dir}/dosbox-override.conf" ./dosbox-override.conf
          echo "Copied catalog override docs/catalog/games/${catalog}/dosbox-override.conf -> ${GAME_DIR}/dosbox-override.conf"
        fi
      fi
    else
      echo "Warning: catalog preset not found for '${catalog}'." >&2
    fi
  fi
}

print_check_row() {
  local status="$1" label="$2" detail="$3"
  printf '  [%-4s] %-18s %s\n' "$status" "$label" "$detail"
}

check_binary_caps() {
  local label="$1" bin_path="$2"
  command -v getcap >/dev/null 2>&1 || return 0
  local caps=""
  caps="$(getcap -- "$bin_path" 2>/dev/null || true)"
  [[ -z "$caps" ]] && return 0
  caps="${caps#"$bin_path"}"
  caps="${caps#"${caps%%[![:space:]]*}"}"
  print_check_row "WARN" "${label} caps" "file capabilities set (${caps}); glibc AT_SECURE strips LD_LIBRARY_PATH, ignoring GNG_LIBS/OG_LIBS"
  return 1
}

cmd_doctor() {
  local issues=0

  local conf_status="not found, using defaults"
  [[ -n "$LAUNCHER_CONF_LOADED" ]] && conf_status="loaded"
  echo "glide-dosbox doctor"
  echo "  Tool dir      : ${TOOL_DIR}"
  echo "  Game dir      : ${GAME_DIR}"
  echo "  User config   : ${LAUNCHER_CONF} (${conf_status})"
  [[ -n "$REPO_ROOT" ]] && echo "  Repo root     : ${REPO_ROOT}"

  echo ""
  echo "Emulators & Wrappers:"
  if [[ -n "$DOSBOX_SVN" && -x "$DOSBOX_SVN" ]]; then
    print_check_row "OK" "DOSBOX_SVN" "$DOSBOX_SVN"
    check_binary_caps "DOSBOX_SVN" "$DOSBOX_SVN" || issues=$((issues + 1))
  else
    print_check_row "WARN" "DOSBOX_SVN" "${DOSBOX_SVN:-not found}"
    issues=$((issues + 1))
  fi

  if [[ -n "$DOSBOX_X" && -x "$DOSBOX_X" ]]; then
    print_check_row "OK" "DOSBOX_X" "$DOSBOX_X"
    check_binary_caps "DOSBOX_X" "$DOSBOX_X" || issues=$((issues + 1))
  else
    print_check_row "WARN" "DOSBOX_X" "${DOSBOX_X:-not found}"
  fi

  if [[ -n "$DOSBOX_STAGING" && -x "$DOSBOX_STAGING" ]]; then
    print_check_row "OK" "DOSBOX_STAGING" "$DOSBOX_STAGING"
  else
    print_check_row "INFO" "DOSBOX_STAGING" "${DOSBOX_STAGING:-not configured}"
  fi

  if [[ -n "$GNG_LIBS" ]] && compgen -G "${GNG_LIBS}/libglide2x.so*" >/dev/null; then
    print_check_row "OK" "GNG_LIBS" "$GNG_LIBS"
  else
    print_check_row "WARN" "GNG_LIBS" "${GNG_LIBS:-not found (libglide2x.so missing)}"
    issues=$((issues + 1))
  fi

  if [[ -n "$GNG_OVL_DIR" && -n "$(discover_first_ovl_dir "$GNG_OVL_DIR")" ]]; then
    print_check_row "OK" "GNG_OVL_DIR" "$GNG_OVL_DIR"
  else
    print_check_row "WARN" "GNG_OVL_DIR" "${GNG_OVL_DIR:-not found (GLIDE2X.OVL missing; build with Open Watcom or set path)}"
    issues=$((issues + 1))
  fi

  if [[ -n "$OG_LIBS" ]]; then
    if [[ -d "$OG_LIBS" ]]; then
      print_check_row "OK" "OG_LIBS" "$OG_LIBS"
    else
      print_check_row "WARN" "OG_LIBS" "$OG_LIBS (directory missing)"
    fi
  else
    print_check_row "INFO" "OG_LIBS" "(not configured)"
  fi

  if [[ -n "$OG_OVL_DIR" ]]; then
    print_check_row "OK" "OG_OVL_DIR" "$OG_OVL_DIR"
  else
    print_check_row "INFO" "OG_OVL_DIR" "(not configured; og falls back to GNG_OVL_DIR)"
  fi

  if [[ -n "$HW_OVL_DIR" ]]; then
    print_check_row "OK" "HW_OVL_DIR" "$HW_OVL_DIR"
  else
    print_check_row "INFO" "HW_OVL_DIR" "(not configured; sw/staging expect SST-1 GLIDE2X.OVL on PATH or game dir)"
  fi

  echo ""
  echo "Host GPU Discovery:"
  local nv_icd mesa_icd
  nv_icd="$(find_glvnd_egl_icd nvidia)"
  mesa_icd="$(find_glvnd_egl_icd mesa)"
  print_check_row "INFO" "EGL NVIDIA ICD" "${nv_icd:-none detected}"
  print_check_row "INFO" "EGL Mesa ICD" "${mesa_icd:-none detected}"

  echo ""
  echo "Game Directory (${GAME_DIR}):"
  if [[ -f "${GAME_DIR}/game.sh" ]]; then
    reset_game_vars
    # shellcheck disable=SC1091
    source "${GAME_DIR}/game.sh"
    print_check_row "OK" "game.sh" "found (DEFAULT_MODE=${DEFAULT_MODE:-gng}, DEFAULT_ADMIN_MODE=${DEFAULT_ADMIN_MODE:-gng})"
    if [[ -n "${GAME_MEDIA_DIR:-}" ]]; then
      if [[ -d "$GAME_MEDIA_DIR" ]]; then
        print_check_row "OK" "GAME_MEDIA_DIR" "$GAME_MEDIA_DIR"
      else
        print_check_row "WARN" "GAME_MEDIA_DIR" "$GAME_MEDIA_DIR (directory missing)"
        issues=$((issues + 1))
      fi
    fi
    if [[ -n "${INSTALL_CDIMG:-}" ]]; then
      if [[ -f "$INSTALL_CDIMG" || -d "$INSTALL_CDIMG" ]]; then
        print_check_row "OK" "INSTALL_CDIMG" "$INSTALL_CDIMG"
      elif [[ -n "${DOS_GAME_DIR:-}" && -d "${GAME_DIR}/${DOS_GAME_DIR}" ]]; then
        print_check_row "INFO" "INSTALL_CDIMG" "$INSTALL_CDIMG (missing; game already installed)"
      else
        print_check_row "WARN" "INSTALL_CDIMG" "$INSTALL_CDIMG (file/directory missing)"
        issues=$((issues + 1))
      fi
    fi

    if [[ -n "${CDIMG:-}" ]]; then
      if [[ -f "$CDIMG" || -d "$CDIMG" ]]; then
        print_check_row "OK" "CDIMG" "$CDIMG"
      else
        print_check_row "WARN" "CDIMG" "$CDIMG (file missing)"
        issues=$((issues + 1))
      fi
    else
      print_check_row "INFO" "CDIMG" "(none)"
    fi

    if [[ -n "${C_FREESIZE:-}" ]]; then
      if [[ "$C_FREESIZE" =~ ^[1-9][0-9]*$ ]]; then
        print_check_row "OK" "C_FREESIZE" "${C_FREESIZE} MB"
      else
        print_check_row "WARN" "C_FREESIZE" "${C_FREESIZE} (expected positive integer MB)"
        issues=$((issues + 1))
      fi
    fi

    if [[ -n "${PATCH_DIR:-}" ]]; then
      if [[ -d "$PATCH_DIR" ]]; then
        print_check_row "OK" "PATCH_DIR" "$PATCH_DIR"
      else
        print_check_row "WARN" "PATCH_DIR" "$PATCH_DIR (directory missing)"
        issues=$((issues + 1))
      fi
    fi

    if [[ -n "${DOS_GAME_DIR:-}" ]]; then
      if [[ -d "${GAME_DIR}/${DOS_GAME_DIR}" ]]; then
        print_check_row "OK" "DOS_GAME_DIR" "$DOS_GAME_DIR"
      else
        print_check_row "INFO" "DOS_GAME_DIR" "$DOS_GAME_DIR (not installed yet)"
      fi
    fi

    [[ -f "${GAME_DIR}/glide-ng.ini" ]] \
      && print_check_row "OK" "glide-ng.ini" "present" \
      || print_check_row "INFO" "glide-ng.ini" "(absent; using defaults)"

    local preset_keys=()
    mapfile -t preset_keys < <(list_ini_presets "$GAME_DIR")
    if (( ${#preset_keys[@]} > 0 )); then
      local pdef="default"
      if [[ -n "${DEFAULT_PRESET:-}" ]]; then
        if find_ini_preset_file "$DEFAULT_PRESET" "${CALLER_PWD:-}" >/dev/null 2>&1; then
          pdef="$RESOLVED_PRESET_NAME"
        else
          pdef="$DEFAULT_PRESET"
        fi
      elif [[ ! -f "${GAME_DIR}/glide-ng.ini" ]]; then
        pdef=""
      fi
      local pformatted=() pk
      for pk in "${preset_keys[@]}"; do
        if [[ "$pk" == "$pdef" ]]; then
          pformatted+=("${pk} (default)")
        else
          pformatted+=("$pk")
        fi
      done
      local pjoined="${pformatted[0]}" pi
      for (( pi = 1; pi < ${#pformatted[@]}; ++pi )); do
        pjoined+=", ${pformatted[pi]}"
      done
      print_check_row "OK" "INI presets" "$pjoined"
    fi

    [[ -f "${GAME_DIR}/dosbox-override.conf" ]] \
      && print_check_row "OK" "dosbox-override" "present" \
      || print_check_row "INFO" "dosbox-override" "(absent)"

    local variant_keys=()
    mapfile -t variant_keys < <(list_defined_variants)
    if (( ${#variant_keys[@]} > 0 )); then
      local vdef=""
      [[ -n "${DEFAULT_VARIANT:-}" ]] && vdef="$(find_variant_key "$DEFAULT_VARIANT" || true)"
      local formatted=() vk
      for vk in "${variant_keys[@]}"; do
        if [[ "$vk" == "$vdef" ]]; then
          formatted+=("${vk} (default)")
        else
          formatted+=("$vk")
        fi
      done
      local vjoined=""
      local IFS=", "
      vjoined="${formatted[*]}"
      print_check_row "OK" "Variants" "$vjoined"
    fi

    local ovls
    ovls="$(find_local_glide_ovls "$GAME_DIR")"
    if [[ -n "$ovls" ]]; then
      print_check_row "WARN" "Local OVL" "found local GLIDE2X.OVL (may shadow V:\\ in gng/og): ${ovls//$'\n'/, }"
    else
      print_check_row "OK" "Local OVL" "clean (none found under depth 3)"
    fi
  else
    print_check_row "INFO" "game.sh" "not present in current directory"
  fi

  echo ""
  if (( issues == 0 )); then
    echo "Doctor summary: healthy (0 warnings)."
  else
    echo "Doctor summary: ${issues} warning(s) above."
  fi
}
