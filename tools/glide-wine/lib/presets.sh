# Per-game glide-ng*.ini preset selection (--preset / DEFAULT_PRESET) for glide-wine.

list_ini_presets() {
  local dir="${1:-$GAME_DIR}"
  [[ -f "${dir}/glide-ng.ini" ]] && echo "default"
  local f base name
  (
    shopt -s nullglob
    for f in "${dir}"/glide-ng.*.ini; do
      [[ -f "$f" ]] || continue
      base="$(basename "$f")"
      name="${base#glide-ng.}"
      name="${name%.ini}"
      if [[ -n "$name" && "$name" != "default" ]]; then
        printf '%s\n' "$name"
      fi
    done
  ) | LC_ALL=C sort -u
}

format_preset_list() {
  local dir="${1:-$GAME_DIR}"
  local keys=()
  mapfile -t keys < <(list_ini_presets "$dir")
  if (( ${#keys[@]} == 0 )); then
    echo "<none>"
    return 0
  fi
  local out="${keys[0]}" i
  for (( i = 1; i < ${#keys[@]}; ++i )); do
    out+=", ${keys[i]}"
  done
  echo "$out"
}

find_ini_preset_file() {
  local req="$1"
  local caller_pwd="${2:-}"
  RESOLVED_PRESET_NAME=""
  RESOLVED_PRESET_PATH=""

  if [[ "${req,,}" == "default" ]]; then
    RESOLVED_PRESET_NAME="default"
    if [[ -f "${GAME_DIR}/glide-ng.ini" ]]; then
      RESOLVED_PRESET_PATH="${GAME_DIR}/glide-ng.ini"
    fi
    return 0
  fi

  if [[ "$req" == */* || "${req,,}" == *.ini ]]; then
    local cand=""
    if [[ "$req" == /* && -f "$req" ]]; then
      cand="$req"
    elif [[ -f "${GAME_DIR}/${req}" ]]; then
      cand="${GAME_DIR}/${req}"
    elif [[ -n "$caller_pwd" && -f "${caller_pwd}/${req}" ]]; then
      cand="${caller_pwd}/${req}"
    elif [[ -f "$req" ]]; then
      cand="$req"
    else
      return 1
    fi

    local abs_dir base lower_base
    abs_dir="$(cd "$(dirname "$cand")" && pwd)"
    base="$(basename "$cand")"
    RESOLVED_PRESET_PATH="${abs_dir}/${base}"
    lower_base="${base,,}"
    if [[ "$lower_base" == "glide-ng.ini" ]]; then
      RESOLVED_PRESET_NAME="default"
    elif [[ "$lower_base" == glide-ng.*.ini ]]; then
      RESOLVED_PRESET_NAME="${base:9:${#base}-13}"
    else
      RESOLVED_PRESET_NAME="${base%.ini}"
    fi
    return 0
  fi

  if [[ -f "${GAME_DIR}/glide-ng.${req}.ini" ]]; then
    RESOLVED_PRESET_NAME="$req"
    RESOLVED_PRESET_PATH="${GAME_DIR}/glide-ng.${req}.ini"
    return 0
  fi

  local req_lower="${req,,}"
  local k
  while IFS= read -r k; do
    [[ -z "$k" ]] && continue
    if [[ "${k,,}" == "$req_lower" ]]; then
      if [[ "$k" == "default" ]]; then
        RESOLVED_PRESET_NAME="default"
        RESOLVED_PRESET_PATH="${GAME_DIR}/glide-ng.ini"
        return 0
      elif [[ -f "${GAME_DIR}/glide-ng.${k}.ini" ]]; then
        RESOLVED_PRESET_NAME="$k"
        RESOLVED_PRESET_PATH="${GAME_DIR}/glide-ng.${k}.ini"
        return 0
      fi
    fi
  done < <(list_ini_presets "$GAME_DIR")

  if [[ "$req_lower" == "sw" && -f "${GAME_DIR}/glide-ng.software.ini" ]]; then
    RESOLVED_PRESET_NAME="software"
    RESOLVED_PRESET_PATH="${GAME_DIR}/glide-ng.software.ini"
    return 0
  fi

  return 1
}

resolve_ini_preset() {
  local opt_preset="$1"
  local wrapper="$2"
  local caller_pwd="${3:-}"

  ACTIVE_PRESET=""
  ACTIVE_PRESET_PATH=""
  ACTIVE_PRESET_TAG=""
  PRESET_ENV=()
  PRESET_IS_EXPLICIT=0

  local requested="${DEFAULT_PRESET:-}"
  if [[ -n "$opt_preset" ]]; then
    requested="$opt_preset"
    PRESET_IS_EXPLICIT=1
  fi

  if [[ "$wrapper" != "gng" ]]; then
    if (( PRESET_IS_EXPLICIT )); then
      echo "Warning: --preset=${opt_preset} only applies to glide-ng (--wrapper=gng); ignoring." >&2
    fi
    return 0
  fi

  # Auto-bind ${GAME_DIR}/glide-ng.ini when running from Wine CWD under drive_c/
  # so game-root INI settings take effect even when --preset and DEFAULT_PRESET are omitted.
  if [[ -z "$requested" ]]; then
    if [[ -f "${GAME_DIR}/glide-ng.ini" ]]; then
      ACTIVE_PRESET="default"
      ACTIVE_PRESET_PATH="${GAME_DIR}/glide-ng.ini"
      PRESET_ENV=("GLIDE_NG_CONFIG=$(to_win_path "$ACTIVE_PRESET_PATH")")
    fi
  else
    if ! find_ini_preset_file "$requested" "$caller_pwd"; then
      local available
      available="$(format_preset_list "$GAME_DIR")"
      if [[ "$available" == "<none>" ]]; then
        echo "Error: unknown glide-ng INI preset '${requested}' (no glide-ng*.ini files found in ${GAME_DIR})." >&2
      else
        echo "Error: unknown glide-ng INI preset '${requested}' in ${GAME_DIR} (available: ${available})." >&2
      fi
      exit 1
    fi

    ACTIVE_PRESET="$RESOLVED_PRESET_NAME"
    ACTIVE_PRESET_PATH="$RESOLVED_PRESET_PATH"
    if [[ -n "$ACTIVE_PRESET_PATH" ]]; then
      PRESET_ENV=("GLIDE_NG_CONFIG=$(to_win_path "$ACTIVE_PRESET_PATH")")
    fi
    if (( PRESET_IS_EXPLICIT )) && [[ "$ACTIVE_PRESET" != "default" ]]; then
      ACTIVE_PRESET_TAG="${ACTIVE_PRESET//[^A-Za-z0-9_-]/_}"
    fi
  fi

  # Bridge the Linux global user base INI (~/.config/glide-ng/glide-ng.ini) into
  # Wine via GLIDE_NG_GLOBAL_CONFIG unless explicitly set or disabled.
  if [[ -z "${GLIDE_NG_GLOBAL_CONFIG:-}" ]]; then
    local no_global="${GLIDE_NG_NO_GLOBAL_CONFIG:-}"
    case "${no_global,,}" in
      1|true|yes|on) ;;
      *)
        local global_ini="${XDG_CONFIG_HOME:-${HOME}/.config}/glide-ng/glide-ng.ini"
        if [[ -f "$global_ini" ]]; then
          PRESET_ENV+=("GLIDE_NG_GLOBAL_CONFIG=$(to_win_path "$global_ini")")
        fi
        ;;
    esac
  fi
}

cmd_list_presets() {
  local keys=()
  mapfile -t keys < <(list_ini_presets "$GAME_DIR")
  local default_name=""
  if [[ -n "${DEFAULT_PRESET:-}" ]]; then
    if find_ini_preset_file "$DEFAULT_PRESET" "${CALLER_PWD:-}" >/dev/null 2>&1; then
      default_name="$RESOLVED_PRESET_NAME"
    else
      default_name="$DEFAULT_PRESET"
    fi
  elif [[ -f "${GAME_DIR}/glide-ng.ini" ]]; then
    default_name="default"
  fi

  echo "INI presets (${GAME_DIR}):"
  if (( ${#keys[@]} == 0 )); then
    echo "  (no glide-ng*.ini presets found; using built-in defaults)"
    return 0
  fi

  local k marker fname
  for k in "${keys[@]}"; do
    marker=" "
    [[ "$k" == "$default_name" ]] && marker="*"
    if [[ "$k" == "default" ]]; then
      fname="glide-ng.ini"
    else
      fname="glide-ng.${k}.ini"
    fi
    printf '  %s %-16s %s\n' "$marker" "$k" "$fname"
  done
}
