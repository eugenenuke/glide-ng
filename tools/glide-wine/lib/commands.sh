# Standalone commands (help, init, doctor, reg, completion install) for glide-wine.

usage() {
  cat <<'EOF'
Usage:
  glide-wine [ACTION] [WRAPPER] [OPTIONS...] [--] [extra game/wine args...]
  glide-wine init [--media-dir=DIR] [--cdimg=PATH] [--install-cdimg=PATH] [--patch-dir=DIR] [--win-dir=SUBDIR] [--arch=win32|win64] [--catalog=SLUG] [--wrapper=NAME] [--runner=NAME] [--force] [--no-symlink]
  glide-wine doctor
  glide-wine --install-completion

Actions:
  run                      Mount CD if configured, launch game via RUN_CMD (default action)
  shell, sh, cmd           Open interactive Wine cmd console (mounts CD; never runs RUN_CMD)
  exec                     Run an arbitrary command inside the game prefix (--exec ... or trailing args)
  install                  Boot prefix if missing, install winetricks/reg keys, run INST_CMD, post_install(), auto-patch
  patch                    Run pre_patch(), PATCH_CMD, post_patch(), and BINARY_PATCHES
  setup, conf, reconfigure Run CONF_CMD inside prefix
  reg                      Apply declared REG_KEYS (auto Wow6432Node on win64) and REG_FILES via regedit /S
  tricks, winetricks       Run winetricks for WINETRICKS_VERBS (or trailing verb args) inside prefix
  winecfg, regedit, joy    Launch winecfg, regedit, or joy.cpl inside prefix
  kill                     Run wineserver -k for this prefix and exit
  runners                  List discovered system/Lutris/Proton runners
  init                     Create starter ./game.sh (+ ./run.sh symlink; --catalog copies glide-ng*.ini & ddraw config)
  doctor, info             Check Wine/Proton/umu/winetricks/cdemu, 32-bit Vulkan ICDs, wrappers, and ./game.sh health

Wrappers & Runners:
  gng[@VER]                Inject glide-ng Win32 DLLs via WINEPATH (default)
  nglide[@VER]             Inject nGlide DLLs via WINEPATH
  dgvoodoo[@VER], dgv      Inject dgVoodoo2 DLLs via WINEPATH (e.g. dgvoodoo@2.8.2)
  dgvoodoo-napalm[@VER]    Inject dgVoodoo2 Napalm Glide3x (falling back to dgVoodoo2) via WINEPATH
  gxvk[@VER]               Inject gxvk (DXVK-based Glide) DLLs via WINEPATH
  native                   No wrapper DLL injection (stock prefix / native DLLs)
  --wrapper=NAME[@VER]     Explicit wrapper override (gng | nglide | dgvoodoo | dgvoodoo-napalm | gxvk | native)
  --ddraw=NAME             Layer a DirectDraw wrapper alongside Glide (builtin | cnc-ddraw | dgvoodoo | dxwrapper | ddrawcompat)
  --no-ddraw               Force Wine builtin ddraw.dll (overrides game DEFAULT_DDRAW / DLL_OVERRIDES)
  --d3d=NAME[@VER]         Layer a Vulkan Direct3D translator (builtin | dxvk[@ver] | d7vk[@ver]; auto-stages x32 DLLs)
  --no-d3d                 Force Wine builtin Direct3D / WineD3D (overrides DEFAULT_D3D / RUN_D3D_<variant>)
  --runner=NAME|PATH       Select Wine/Proton runner (system | ge-proton | wine-11.6-... | Steam Proton | path)
  --list-runners           List discovered Wine and Proton runners and exit
  --no-umu                 Invoke Proton's files/bin/wine directly instead of umu-run
  --arch=ARCH              Prefix architecture when creating a new prefix (win32 | win64)
  --prefix=DIR             Override WINEPREFIX path (default: $GAME_DIR)
  --dll=SPEC               Append WINEDLLOVERRIDES entry (repeatable, e.g. --dll=ddraw=n,b)
  --desktop[=WxH]          Run inside Wine virtual desktop (default 1024x768 when bare)
  --gamescope[=WxH|off]    Wrap 'run' in gamescope microcompositor (default 800x600; --no-gamescope disables)
  --winedebug=SPEC         Set WINEDEBUG (e.g. -all or +loaddll)
  --no-cd                  Skip CDEmu / CD-ROM mounting even when CDIMG is set

GPU & glide-ng Backend Selection:
  --vk, --vulkan           Force glide-ng Vulkan backend
  --gl, --gles             Force glide-ng OpenGL ES backend
  --sw, --software         Force glide-ng Software CPU backend
  --backend=BACKEND        Explicit glide-ng backend (vk | gl | sw)
  --gpu=GPU                Select host GPU (default | discrete | integrated | llvmpipe | name:<substr>)

Execution & Preset Control:
  --variant=NAME           Select per-game runtime variant from RUN_CMD_<NAME> (`--flavor=`, `--flavour=`)
  --list-variants          List runtime variants defined in ./game.sh and exit
  --preset=NAME            Select glide-ng*.ini preset (default, hq, software, or path; `--ini=`, `--config=`)
  --list-presets           List glide-ng*.ini presets in game directory and exit
  --exec CMD               Execute Win32 command instead of RUN_CMD (repeatable for exec/patch/setup/install)
  --cd                     Start shell/exec with CWD in CD root when CDIMG is mounted
  --no-patch               In `install`, skip automatic `patch` phase chaining
  --extract                In `patch`, extract PATCH_ARCHIVE / PATCH_ARCHIVES into PATCH_DEST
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

Everyday glide-ng Overrides:
  --hud[=SPEC]             Enable HUD overlay (default: full)
  --perf[=FILE]            Record per-frame perf CSV (default: ./logs/perf_<tag>.csv)
  --log[=LEVEL]            Set log level (default: debug) and default ./logs/<tag>.log
  --log-file=FILE          Override glide-ng log file path (auto-converted to Z:\...)
  --tag=SUFFIX             Append custom suffix to auto-generated log/perf/shot filenames (`--suffix=`)
  --console                Mirror glide-ng log output to stdout
  --trace=A-B              Trace api,lfb,tex,perf for frame range A-B (implies level=trace)
  --snap=SPEC              Set FX_GLIDE_SNAPSHOT (e.g. shots/@60+60:15; auto-converted to Z:\...)
  -w, --windowed           Force GLIDE_NG_FULLSCREEN=0
  --uncap                  Disable VSync and FPS cap (GLIDE_NG_VSYNC=0, GLIDE_NG_MAX_FPS=0)
  --msaa=N                 Override MSAA sample count (1, 2, 4, 8, 16)
  --no-splash              Skip automatic 3dfx startup splash animation
  --card=MODEL             Override card_model (VoodooGraphics, Voodoo2, Voodoo3, Voodoo5, ...)
  --tmu-mem=MB             Override per-TMU RAM in MB (GLIDE_NG_TMU_MEM_MB)
  --crt[=MODE]             Enable Hyllian CRT shader (off|auto|vga|vga-4k|arcade; default: auto when bare)
  --dry-run                Print resolved command, Wine env, and registry preview without mutating anything

Setup / Help:
  --install-completion     Install Bash completions for glide-wine and conflict-free ./run.sh dispatcher
  -h, --help               Show this help message

Configuration Paths & Notes:
  - Host config file: ${XDG_CONFIG_HOME:-$HOME/.config}/glide-ng/wine-launcher.conf (override: GLIDE_WINE_CONF).
  - Per-game files: ./game.sh, optional ./glide-ng.ini (auto-bound when present for gng).

Examples:
  ./run.sh --vk --debug=1
  ./run.sh --ddraw=cnc-ddraw
  ./run.sh nglide --desktop=1280x960
  ./run.sh dgvoodoo --preset=hq
  ./run.sh --runner=ge-proton --vk
  ./run.sh reg --dry-run
  ./run.sh doctor
EOF
}

resolve_completion_dir() {
  if [[ -f "${INVOKED_TOOL_DIR}/completions/glide-wine.bash" ]]; then
    echo "${INVOKED_TOOL_DIR}/completions"
    return 0
  fi
  if [[ -L "$INVOKED_SCRIPT" ]]; then
    local link_dest link_dir
    link_dest="$(readlink "$INVOKED_SCRIPT")"
    if [[ "$link_dest" != /* ]]; then
      link_dest="$(cd "$(dirname "$INVOKED_SCRIPT")" && pwd)/$link_dest"
    fi
    link_dir="$(dirname "$link_dest")"
    if [[ -f "${link_dir}/completions/glide-wine.bash" ]]; then
      echo "${link_dir}/completions"
      return 0
    fi
  fi
  echo "${TOOL_DIR}/completions"
}

install_completion() {
  local comp_dir="${XDG_DATA_HOME:-$HOME/.local/share}/bash-completion/completions"
  local src_dir
  src_dir="$(resolve_completion_dir)"
  mkdir -p "$comp_dir"
  ln -sf "${src_dir}/glide-wine.bash" "${comp_dir}/glide-wine"
  ln -sf "${src_dir}/run-sh-dispatcher.bash" "${comp_dir}/run.sh"
  echo "Installed Bash completion symlinks in ${comp_dir}:"
  echo "  glide-wine -> ${src_dir}/glide-wine.bash"
  echo "  run.sh     -> ${src_dir}/run-sh-dispatcher.bash (dispatches DOSBox vs Wine per target)"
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
  local media_dir="" cdimg="" install_cdimg="" patch_dir="" win_game_dir="" arch="" catalog="" wrapper="" runner="" force=0 no_symlink=0
  local arg
  for arg in "$@"; do
    case "$arg" in
      --media-dir=*|--game-media-dir=*) media_dir="${arg#*=}" ;;
      --cdimg=*) cdimg="${arg#*=}" ;;
      --install-cdimg=*) install_cdimg="${arg#*=}" ;;
      --patch-dir=*) patch_dir="${arg#*=}" ;;
      --win-dir=*|--win-game-dir=*) win_game_dir="${arg#*=}" ;;
      --arch=*) arch="${arg#*=}" ;;
      --catalog=*) catalog="${arg#*=}" ;;
      --wrapper=*) wrapper="${arg#*=}" ;;
      --runner=*) runner="${arg#*=}" ;;
      --force) force=1 ;;
      --no-symlink) no_symlink=1 ;;
      *)
        echo "Error: unknown init option '$arg'." >&2
        echo "Usage: glide-wine init [--media-dir=DIR] [--cdimg=PATH] [--install-cdimg=PATH] [--patch-dir=DIR] [--win-dir=SUBDIR] [--arch=win32|win64] [--catalog=SLUG] [--wrapper=NAME] [--runner=NAME] [--force] [--no-symlink]" >&2
        exit 1
        ;;
    esac
  done

  if [[ -n "$arch" && "$arch" != "win32" && "$arch" != "win64" ]]; then
    echo "Error: invalid --arch '$arch' (expected win32 or win64)." >&2
    exit 1
  fi
  if [[ -n "$wrapper" ]] && ! is_known_wrapper "$wrapper"; then
    echo "Error: invalid --wrapper '$wrapper' (expected gng, nglide, dgvoodoo, dgvoodoo-napalm, gxvk, or native)." >&2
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
  [[ -n "$win_game_dir" ]] && set_or_prepend_sh_var ./game.sh WIN_GAME_DIR "$win_game_dir"
  [[ -n "$arch" ]] && set_or_prepend_sh_var ./game.sh WINE_ARCH "$arch"
  [[ -n "$wrapper" ]] && set_or_prepend_sh_var ./game.sh DEFAULT_WRAPPER "$(normalize_wrapper "$wrapper")"
  [[ -n "$runner" ]] && set_or_prepend_sh_var ./game.sh DEFAULT_RUNNER "$runner"

  if [[ "$no_symlink" -eq 0 ]]; then
    local link_target
    if [[ "$INVOKED_BASE" == "glide-wine" ]]; then
      link_target="${INVOKED_TOOL_DIR}/glide-wine"
    elif [[ -L "$INVOKED_SCRIPT" ]]; then
      link_target="$(readlink "$INVOKED_SCRIPT")"
      [[ "$link_target" != /* ]] && link_target="${TOOL_DIR}/glide-wine"
    else
      link_target="${TOOL_DIR}/glide-wine"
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
      local ddraw_kind ddraw_cfg_name ddraw_cfg_src ddraw_cfg_base
      for ddraw_kind in cnc-ddraw dgvoodoo dxwrapper ddrawcompat; do
        ddraw_cfg_name="$(ddraw_game_config_name "$ddraw_kind")"
        [[ -n "$ddraw_cfg_name" ]] || continue
        ddraw_cfg_src="$(_find_ci_entry_in_dir "$catalog_dir" "$ddraw_cfg_name")"
        [[ -n "$ddraw_cfg_src" && -f "$ddraw_cfg_src" ]] || continue
        ddraw_cfg_base="$(basename -- "$ddraw_cfg_src")"
        if [[ -f "./${ddraw_cfg_base}" && "$force" -eq 0 ]]; then
          echo "Note: ${GAME_DIR}/${ddraw_cfg_base} already exists; left untouched."
        else
          cp "$ddraw_cfg_src" "./${ddraw_cfg_base}"
          echo "Copied catalog DDraw config docs/catalog/games/${catalog}/${ddraw_cfg_base} -> ${GAME_DIR}/${ddraw_cfg_base}"
        fi
      done
    else
      echo "Warning: catalog preset directory not found for '${catalog}'." >&2
    fi
  fi
}

print_check_row() {
  local status="$1" label="$2" detail="$3"
  printf '  [%-4s] %-18s %s\n' "$status" "$label" "$detail"
}

check_wrapper_dir_status() {
  local label="$1" dir="$2"
  local required_warn="${3:-0}"
  if [[ -z "$dir" ]]; then
    if (( required_warn )); then
      print_check_row "WARN" "$label" "(not configured)"
      return 1
    fi
    print_check_row "INFO" "$label" "(not configured)"
    return 0
  fi
  if [[ ! -d "$dir" ]]; then
    print_check_row "WARN" "$label" "$dir (directory missing)"
    return 1
  fi
  local found=() broken=() f
  for f in "$dir"/*.[dD][lL][lL]; do
    [[ -L "$f" && ! -e "$f" ]] && broken+=("$(basename "$f")")
    [[ -f "$f" ]] && found+=("$(basename "$f")")
  done
  if (( ${#broken[@]} > 0 )); then
    print_check_row "WARN" "$label" "$dir (broken symlinks: ${broken[*]})"
    return 1
  fi
  if (( ${#found[@]} == 0 )); then
    print_check_row "WARN" "$label" "$dir (no .dll files found)"
    return 1
  fi
  print_check_row "OK" "$label" "$dir (${found[*]})"
  return 0
}

cmd_doctor() {
  local issues=0

  local conf_status="not found, using defaults"
  [[ -n "$LAUNCHER_CONF_LOADED" ]] && conf_status="loaded"
  echo "glide-wine doctor"
  echo "  Tool dir      : ${TOOL_DIR}"
  echo "  Game dir      : ${GAME_DIR}"
  echo "  User config   : ${LAUNCHER_CONF} (${conf_status})"
  [[ -n "$REPO_ROOT" ]] && echo "  Repo root     : ${REPO_ROOT}"

  echo ""
  echo "Host Tools & Media:"
  if [[ -n "$WINE_BIN" && -x "$WINE_BIN" ]]; then
    local wver
    wver="$("$WINE_BIN" --version 2>/dev/null || echo "unknown")"
    print_check_row "OK" "wine" "${WINE_BIN} (${wver})"
  else
    print_check_row "WARN" "wine" "not found on PATH"
    issues=$((issues + 1))
  fi
  if [[ -n "$UMU_BIN" && -x "$UMU_BIN" ]]; then
    print_check_row "OK" "umu-run" "$UMU_BIN"
  else
    print_check_row "INFO" "umu-run" "not found (Proton runners will invoke files/bin/wine directly)"
  fi
  if [[ -n "$WINETRICKS_BIN" && -x "$WINETRICKS_BIN" ]]; then
    print_check_row "OK" "winetricks" "$WINETRICKS_BIN"
  else
    print_check_row "INFO" "winetricks" "not found"
  fi
  if [[ -n "${GAMESCOPE_BIN:-}" && -x "$GAMESCOPE_BIN" ]]; then
    print_check_row "OK" "gamescope" "$GAMESCOPE_BIN"
  else
    print_check_row "INFO" "gamescope" "not found (optional; needed only for --gamescope / DEFAULT_GAMESCOPE)"
  fi
  if command -v cdemu >/dev/null 2>&1; then
    local cst cst_state="" cst_img="" cst_desc="unknown" cblk=""
    cst="$(cdemu_status_for_dev "${CDEMU_DEV:-0}" || true)"
    if [[ -n "$cst" ]]; then
      IFS='|' read -r cst_state cst_img <<< "$cst"
      if [[ "$cst_state" == "UNLOADED" ]]; then
        cst_desc="unloaded"
      elif [[ "$cst_state" == "LOADED" ]]; then
        cst_desc="loaded: ${cst_img}"
      fi
    fi
    cblk="$(detect_cdemu_block_dev "${CDEMU_DEV:-0}")"
    if [[ -b "$cblk" ]]; then
      local busy_pids=""
      if [[ "$cst_state" == "UNLOADED" ]] && [[ -z "$(findmnt -nl --first-only -o TARGET "$cblk" 2>/dev/null || true)" ]] && command -v fuser >/dev/null 2>&1; then
        busy_pids="$(fuser -m "$cblk" 2>/dev/null | tr '\n' ' ' | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' || true)"
      fi
      if [[ -n "$busy_pids" ]]; then
        print_check_row "WARN" "cdemu" "$(command -v cdemu) (dev ${CDEMU_DEV:-0} -> ${cblk}: ${cst_desc}; BUSY — stale holder PID(s): ${busy_pids})"
        issues=$((issues + 1))
      else
        print_check_row "OK" "cdemu" "$(command -v cdemu) (dev ${CDEMU_DEV:-0} -> ${cblk}: ${cst_desc})"
      fi
    else
      print_check_row "WARN" "cdemu" "$(command -v cdemu) (dev ${CDEMU_DEV:-0} -> ${cblk} missing: ${cst_desc})"
      issues=$((issues + 1))
    fi
  else
    print_check_row "WARN" "cdemu" "not found (CDIMG auto-mounting unavailable)"
  fi
  if command -v udisksctl >/dev/null 2>&1; then
    print_check_row "OK" "udisksctl" "$(command -v udisksctl)"
  else
    print_check_row "INFO" "udisksctl" "not found (relies on desktop automount for CDEmu)"
  fi
  local tool tpath
  for tool in 7z innoextract cabextract unshield; do
    tpath="$(command -v "$tool" 2>/dev/null || true)"
    if [[ -n "$tpath" ]]; then
      print_check_row "OK" "$tool" "$tpath"
    else
      print_check_row "INFO" "$tool" "not installed"
    fi
  done

  echo ""
  echo "32-bit Vulkan & Host GPU Runtime:"
  if [[ -e /usr/lib32/libvulkan.so.1 ]]; then
    print_check_row "OK" "libvulkan (32b)" "$(readlink -f /usr/lib32/libvulkan.so.1)"
  else
    print_check_row "WARN" "libvulkan (32b)" "/usr/lib32/libvulkan.so.1 missing (required for 32-bit Win32 Vulkan)"
    issues=$((issues + 1))
  fi
  local vk_icds=()
  if [[ -d /usr/share/vulkan/icd.d ]]; then
    local icd
    for icd in /usr/share/vulkan/icd.d/*.json; do
      [[ -f "$icd" ]] && vk_icds+=("$(basename "$icd")")
    done
  fi
  if (( ${#vk_icds[@]} > 0 )); then
    print_check_row "OK" "Vulkan ICDs" "${vk_icds[*]}"
  else
    print_check_row "WARN" "Vulkan ICDs" "none found in /usr/share/vulkan/icd.d/"
    issues=$((issues + 1))
  fi
  local nv_icd mesa_icd
  nv_icd="$(find_glvnd_egl_icd nvidia)"
  mesa_icd="$(find_glvnd_egl_icd mesa)"
  print_check_row "INFO" "EGL NVIDIA ICD" "${nv_icd:-none detected}"
  print_check_row "INFO" "EGL Mesa ICD" "${mesa_icd:-none detected}"

  echo ""
  echo "Glide Win32 Wrappers:"
  check_wrapper_dir_status "GNG_WIN32_DIR" "$GNG_WIN32_DIR" 1 || issues=$((issues + 1))
  check_wrapper_dir_status "NGLIDE_DIR" "$NGLIDE_DIR" 0 || true
  check_wrapper_dir_status "DGVOODOO_DIR" "$DGVOODOO_DIR" 0 || true
  check_wrapper_dir_status "DGVOODOO_NAPALM" "$DGVOODOO_NAPALM_DIR" 0 || true
  check_wrapper_dir_status "GXVK_DIR" "$GXVK_DIR" 0 || true
  local wver_canon wver_dir wver_list
  for wver_canon in gng nglide dgvoodoo gxvk; do
    wver_dir="$(wrapper_versions_dir_for "$wver_canon")"
    if [[ -n "$wver_dir" && -d "$wver_dir" ]]; then
      wver_list="$(list_wrapper_versions "$wver_canon" | tr '\n' ' ' | sed 's/[[:space:]]*$//')"
      if [[ -n "$wver_list" ]]; then
        print_check_row "OK" "${wver_canon} versions" "${wver_list} (${wver_dir})"
      else
        print_check_row "INFO" "${wver_canon} versions" "none found in ${wver_dir}"
      fi
    fi
  done

  echo ""
  echo "DirectDraw Win32 Wrappers:"
  check_wrapper_dir_status "DDRAW_CNC_DIR" "$DDRAW_CNC_DIR" 0 || true
  check_wrapper_dir_status "DDRAW_DGVOODOO_DIR" "$DDRAW_DGVOODOO_DIR" 0 || true
  check_wrapper_dir_status "DDRAW_DXWRAPPER_DIR" "$DDRAW_DXWRAPPER_DIR" 0 || true
  check_wrapper_dir_status "DDRAW_COMPAT_DIR" "$DDRAW_COMPAT_DIR" 0 || true
  local dd_var dd_dir
  for dd_var in DDRAW_CNC_DIR DDRAW_DGVOODOO_DIR DDRAW_DXWRAPPER_DIR DDRAW_COMPAT_DIR; do
    dd_dir="${!dd_var:-}"
    if [[ -n "$dd_dir" && -d "$dd_dir" ]] && find "$dd_dir" -maxdepth 1 \( -type f -o -type l \) \( -iname 'glide.dll' -o -iname 'glide2x.dll' -o -iname 'glide3x.dll' \) -print -quit 2>/dev/null | grep -q .; then
      print_check_row "WARN" "$dd_var" "$dd_dir (contains glide*.dll; remove to avoid shadowing glide-ng)"
      issues=$((issues + 1))
    fi
  done

  echo ""
  echo "Direct3D Vulkan Translators (DXVK / D7VK):"
  local d3d_name d3d_vdir d3d_vers d3d_def
  for d3d_name in dxvk d7vk; do
    d3d_vdir="$(d3d_versions_dir_for "$d3d_name")"
    d3d_def="$(d3d_default_version_for "$d3d_name")"
    if [[ -n "$d3d_vdir" && -d "$d3d_vdir" ]]; then
      d3d_vers="$(list_d3d_versions "$d3d_name" | tr '\n' ' ' | sed 's/ $//')"
      if [[ -n "$d3d_vers" ]]; then
        print_check_row "OK" "${d3d_name} versions" "${d3d_vers}${d3d_def:+ (default: ${d3d_def})} (${d3d_vdir})"
      else
        print_check_row "INFO" "${d3d_name} versions" "none found in ${d3d_vdir}"
      fi
    else
      print_check_row "INFO" "${d3d_name} versions" "not configured (set D3D_DIR in wine-launcher.conf)"
    fi
  done

  echo ""
  echo "Runners:"
  local runner_rows=()
  mapfile -t runner_rows < <(list_runners)
  if (( ${#runner_rows[@]} == 0 )); then
    print_check_row "WARN" "runners" "none discovered"
    issues=$((issues + 1))
  else
    local row rname rkind rdir rwbin rws
    for row in "${runner_rows[@]}"; do
      IFS='|' read -r rname rkind rdir rwbin rws <<< "$row"
      print_check_row "OK" "$rname" "[$rkind] $rdir"
    done
  fi

  echo ""
  echo "Game Directory (${GAME_DIR}):"
  if [[ -f "${GAME_DIR}/game.sh" ]]; then
    load_game_config
    print_check_row "OK" "game.sh" "found (DEFAULT_WRAPPER=${DEFAULT_WRAPPER:-gng}, DEFAULT_RUNNER=${DEFAULT_RUNNER:-system})"

    if [[ -n "${DEFAULT_DDRAW:-}" ]]; then
      if ! is_known_ddraw "$DEFAULT_DDRAW"; then
        print_check_row "WARN" "DEFAULT_DDRAW" "${DEFAULT_DDRAW} (unknown DirectDraw wrapper)"
        issues=$((issues + 1))
      else
        local dd_canon dd_cdir
        dd_canon="$(normalize_ddraw "$DEFAULT_DDRAW")"
        if [[ "$dd_canon" != "builtin" ]]; then
          dd_cdir="$(ddraw_dir_for "$dd_canon")"
          if [[ -n "$dd_cdir" && -d "$dd_cdir" ]] && find "$dd_cdir" -maxdepth 1 \( -type f -o -type l \) -iname 'ddraw.dll' -print -quit 2>/dev/null | grep -q .; then
            print_check_row "OK" "DEFAULT_DDRAW" "${dd_canon} (${dd_cdir})"
          else
            print_check_row "WARN" "DEFAULT_DDRAW" "${dd_canon} (wrapper not configured or ddraw.dll missing; will fall back to builtin)"
            issues=$((issues + 1))
          fi
        fi
      fi
    fi

    local prefix_dir="${WINE_PREFIX:-$GAME_DIR}"
    local arch_found=""
    arch_found="$(detect_prefix_arch "$prefix_dir")"
    if [[ -f "${prefix_dir}/system.reg" ]]; then
      print_check_row "OK" "WINE_PREFIX" "${prefix_dir} (arch: ${arch_found:-unknown})"
    else
      print_check_row "INFO" "WINE_PREFIX" "${prefix_dir} (not booted yet)"
    fi

    if [[ -n "${WIN_GAME_DIR:-}" ]]; then
      if [[ -d "${prefix_dir}/drive_c/${WIN_GAME_DIR}" ]]; then
        print_check_row "OK" "WIN_GAME_DIR" "drive_c/${WIN_GAME_DIR}"
      else
        print_check_row "INFO" "WIN_GAME_DIR" "drive_c/${WIN_GAME_DIR} (not installed yet)"
      fi
    fi

    if [[ -n "${DEFAULT_GAMESCOPE:-}" ]]; then
      if [[ -n "${GAMESCOPE_BIN:-}" && -x "$GAMESCOPE_BIN" ]]; then
        print_check_row "OK" "DEFAULT_GAMESCOPE" "$DEFAULT_GAMESCOPE"
      else
        print_check_row "WARN" "DEFAULT_GAMESCOPE" "${DEFAULT_GAMESCOPE} (gamescope binary missing)"
        issues=$((issues + 1))
      fi
    fi

    if [[ -n "${GAME_MEDIA_DIR:-}" ]]; then
      if [[ -d "$GAME_MEDIA_DIR" ]]; then
        print_check_row "OK" "GAME_MEDIA_DIR" "$GAME_MEDIA_DIR"
      else
        print_check_row "WARN" "GAME_MEDIA_DIR" "$GAME_MEDIA_DIR (directory missing)"
        issues=$((issues + 1))
      fi
    fi

    if [[ -n "${CDIMG:-}" ]]; then
      if [[ -f "$CDIMG" || -d "$CDIMG" ]]; then
        print_check_row "OK" "CDIMG" "$CDIMG"
      else
        print_check_row "WARN" "CDIMG" "$CDIMG (missing)"
        issues=$((issues + 1))
      fi
    else
      print_check_row "INFO" "CDIMG" "(none)"
    fi

    local install_cd_label="" install_cd_val=""
    if [[ -n "${INSTALL_CDIMG:-}" ]]; then
      install_cd_label="INSTALL_CDIMG"
      install_cd_val="$INSTALL_CDIMG"
    elif [[ -n "${CDIMG_INSTALL:-}" ]]; then
      install_cd_label="CDIMG_INSTALL"
      install_cd_val="$CDIMG_INSTALL"
    fi
    if [[ -n "$install_cd_val" ]]; then
      if [[ -f "$install_cd_val" || -d "$install_cd_val" ]]; then
        print_check_row "OK" "$install_cd_label" "$install_cd_val"
      else
        print_check_row "WARN" "$install_cd_label" "$install_cd_val (missing)"
        issues=$((issues + 1))
      fi
    fi

    local d_link="${prefix_dir}/dosdevices/${CD_DRIVE_LETTER,,}:"
    if [[ -L "$d_link" ]]; then
      local d_dest
      d_dest="$(readlink "$d_link" || true)"
      if [[ -e "$d_link" ]]; then
        print_check_row "OK" "dosdevices/${CD_DRIVE_LETTER}:" "-> ${d_dest}"
      else
        print_check_row "INFO" "dosdevices/${CD_DRIVE_LETTER}:" "-> ${d_dest} (mounted dynamically on run)"
      fi
    fi

    local preset_keys=()
    mapfile -t preset_keys < <(list_ini_presets "$GAME_DIR")
    if (( ${#preset_keys[@]} > 0 )); then
      print_check_row "OK" "INI presets" "$(format_preset_list "$GAME_DIR")"
    else
      print_check_row "INFO" "INI presets" "(none; using built-in defaults)"
    fi

    local variant_keys=()
    mapfile -t variant_keys < <(list_defined_variants)
    if (( ${#variant_keys[@]} > 0 )); then
      print_check_row "OK" "Variants" "$(format_variant_list)"
      local vk="" vgs_var="" vgs_val=""
      for vk in "${variant_keys[@]}"; do
        vgs_var="RUN_GAMESCOPE_${vk}"
        vgs_val="${!vgs_var:-}"
        if [[ -n "${DEFAULT_GAMESCOPE:-}" && "$vk" =~ ^(640|800|1024|1280|1600)$ && -z "$vgs_val" ]]; then
          print_check_row "WARN" "Variant '${vk}'" "inherits DEFAULT_GAMESCOPE=${DEFAULT_GAMESCOPE}; set RUN_GAMESCOPE_${vk} to avoid resolution mismatch"
          issues=$((issues + 1))
        elif [[ -z "${DEFAULT_GAMESCOPE:-}" && -n "$vgs_val" ]]; then
          print_check_row "INFO" "Variant '${vk}'" "enables RUN_GAMESCOPE_${vk}=${vgs_val} while DEFAULT_GAMESCOPE is disabled"
        fi
      done
    fi

    if declare -p RUN_ENV >/dev/null 2>&1; then
      print_check_row "WARN" "RUN_ENV" "ignored by glide-wine; use GAME_ENV=() for global env or RUN_ENV_<variant>=()"
      issues=$((issues + 1))
    fi

    (( ${#REG_KEYS[@]} > 0 || ${#REG_FILES[@]} > 0 )) \
      && print_check_row "OK" "Registry rules" "${#REG_KEYS[@]} REG_KEYS, ${#REG_FILES[@]} REG_FILES"
    (( ${#WINETRICKS_VERBS[@]} > 0 )) \
      && print_check_row "OK" "Winetricks" "${WINETRICKS_VERBS[*]}"

    if (( ${#BINARY_PATCHES[@]} > 0 )); then
      local bp_tool bp_entry bp_spec bp_bad=0 bp_names=()
      bp_tool="$(find_catalog_patch_tool || true)"
      for bp_entry in "${BINARY_PATCHES[@]}"; do
        bp_spec="${bp_entry%%|*}"
        bp_names+=("$bp_spec")
        if [[ -z "$bp_tool" ]] || ! resolve_catalog_patch_spec "$bp_spec" >/dev/null 2>&1; then
          bp_bad=1
        fi
      done
      if [[ -z "$bp_tool" ]]; then
        print_check_row "WARN" "Binary patches" "${bp_names[*]} (apply_catalog_patch.py missing; set GLIDE_NG_REPO)"
        issues=$((issues + 1))
      elif (( bp_bad )); then
        print_check_row "WARN" "Binary patches" "spec not found among: ${bp_names[*]}"
        issues=$((issues + 1))
      else
        print_check_row "OK" "Binary patches" "${bp_names[*]}"
      fi
    fi

    local exec_cwd="$prefix_dir"
    if [[ -n "${WIN_GAME_DIR:-}" && -d "${prefix_dir}/drive_c/${WIN_GAME_DIR}" ]]; then
      exec_cwd="${prefix_dir}/drive_c/${WIN_GAME_DIR}"
    fi
    local stray_dlls
    stray_dlls="$(find_local_glide_dlls "$prefix_dir" "$exec_cwd")"
    if [[ -n "$stray_dlls" ]]; then
      print_check_row "WARN" "Local DLLs" "found shadowing Glide DLLs: ${stray_dlls//$'\n'/, }"
    else
      print_check_row "OK" "Local DLLs" "clean (none shadowing WINEPATH)"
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

cmd_reg() {
  local reg_entries=(${REG_KEYS[@]+"${REG_KEYS[@]}"})
  local has_drive_rule=0
  local drv="${CD_DRIVE_LETTER,,}:"
  local e
  for e in ${reg_entries[@]+"${reg_entries[@]}"}; do
    if [[ "${e,,}" == *"\\software\\wine\\drives|${drv}|"* ]]; then
      has_drive_rule=1
      break
    fi
  done
  if [[ -n "${CDIMG:-${INSTALL_CDIMG:-${CDIMG_INSTALL:-}}}" ]] && (( ! OPT_NO_CD && ! has_drive_rule )); then
    reg_entries+=("HKLM\\Software\\Wine\\Drives|${drv}|REG_SZ|cdrom")
  fi

  if (( ${#reg_entries[@]} == 0 && ${#REG_FILES[@]} == 0 )); then
    echo "Note: no REG_KEYS, REG_FILES, or CDIMG drive entries configured in ${GAME_DIR}/game.sh." >&2
    return 0
  fi

  local eff_arch
  eff_arch="$(detect_prefix_arch "$WINE_PREFIX")"
  [[ -z "$eff_arch" ]] && eff_arch="${ACTIVE_PREFIX_ARCH:-win64}"

  local tmp_reg=""
  if (( ${#reg_entries[@]} > 0 )); then
    tmp_reg="$(mktemp "${TMPDIR:-/tmp}/glide-wine-reg.XXXXXX.reg")"
    GLIDE_WINE_TMP_FILES+=("$tmp_reg")
    emit_reg_file "$tmp_reg" "$eff_arch" "${reg_entries[@]}"
  fi

  if (( OPT_DRY_RUN )); then
    echo "[dry-run] reg prefix=${WINE_PREFIX} arch=${eff_arch} runner=${RUNNER_NAME}"
    if [[ -n "$tmp_reg" ]]; then
      echo "[dry-run] generated .reg:"
      tr -d '\r' < "$tmp_reg" | sed 's/^/  /'
    fi
    local rf
    for rf in ${REG_FILES[@]+"${REG_FILES[@]}"}; do
      echo "[dry-run] would import REG_FILE: ${rf}"
    done
    return 0
  fi

  if [[ -z "${RUNNER_WINE:-}" || ! -x "$RUNNER_WINE" ]]; then
    echo "Error: Wine binary not executable for runner '${RUNNER_NAME}': '${RUNNER_WINE:-<unset>}'." >&2
    exit 1
  fi

  local wine_env=("WINEPREFIX=${WINE_PREFIX}")
  [[ -n "${RUNNER_WINESERVER:-}" ]] && wine_env+=("WINESERVER=${RUNNER_WINESERVER}")

  if [[ -n "$tmp_reg" ]]; then
    echo "[glide-wine] Applying ${#reg_entries[@]} registry entry/entries (arch=${eff_arch})..." >&2
    env "${wine_env[@]}" "$RUNNER_WINE" regedit /S "$tmp_reg"
  fi
  local rf
  for rf in ${REG_FILES[@]+"${REG_FILES[@]}"}; do
    if [[ ! -f "$rf" ]]; then
      echo "Error: REG_FILES entry not found: $rf" >&2
      exit 1
    fi
    echo "[glide-wine] Importing registry file: $rf" >&2
    env "${wine_env[@]}" "$RUNNER_WINE" regedit /S "$rf"
  done
}
