# Wine / Proton runner discovery and selection for glide-wine.

list_runners() {
  if [[ -n "${WINE_BIN:-}" && -x "$WINE_BIN" ]]; then
    local sys_ws=""
    sys_ws="$(dirname "$WINE_BIN")/wineserver"
    [[ -x "$sys_ws" ]] || sys_ws="$(command -v wineserver 2>/dev/null || true)"
    printf 'system|wine|/usr|%s|%s\n' "$WINE_BIN" "$sys_ws"
  fi

  local d base ws
  if [[ -n "${WINE_RUNNERS_DIR:-}" && -d "$WINE_RUNNERS_DIR" ]]; then
    (
      shopt -s nullglob
      for d in "${WINE_RUNNERS_DIR}"/*; do
        [[ -d "$d" ]] || continue
        base="$(basename "$d")"
        if [[ -x "${d}/proton" && -x "${d}/files/bin/wine" ]]; then
          ws="${d}/files/bin/wineserver"
          [[ -x "$ws" ]] || ws=""
          printf '%s|proton|%s|%s|%s\n' "$base" "$d" "${d}/files/bin/wine" "$ws"
        elif [[ -x "${d}/bin/wine" ]]; then
          ws="${d}/bin/wineserver"
          [[ -x "$ws" ]] || ws=""
          printf '%s|wine|%s|%s|%s\n' "$base" "$d" "${d}/bin/wine" "$ws"
        fi
      done
    ) | LC_ALL=C sort -t'|' -k1,1
  fi

  if [[ -n "${STEAM_COMMON_DIR:-}" && -d "$STEAM_COMMON_DIR" ]]; then
    (
      shopt -s nullglob
      for d in "${STEAM_COMMON_DIR}"/Proton*; do
        [[ -d "$d" && -x "${d}/proton" ]] || continue
        base="$(basename "$d")"
        if [[ -x "${d}/files/bin/wine" ]]; then
          ws="${d}/files/bin/wineserver"
          [[ -x "$ws" ]] || ws=""
          printf '%s|proton|%s|%s|%s\n' "$base" "$d" "${d}/files/bin/wine" "$ws"
        elif [[ -x "${d}/dist/bin/wine" ]]; then
          ws="${d}/dist/bin/wineserver"
          [[ -x "$ws" ]] || ws=""
          printf '%s|proton|%s|%s|%s\n' "$base" "$d" "${d}/dist/bin/wine" "$ws"
        fi
      done
    ) | LC_ALL=C sort -t'|' -k1,1
  fi
}

_sanitize_runner_tag() {
  local s="${1,,}"
  s="${s//[^a-z0-9._-]/_}"
  printf '%s\n' "$s"
}

resolve_runner() {
  local requested="${1:-${DEFAULT_RUNNER:-system}}"
  local no_umu="${2:-0}"
  [[ -z "$requested" ]] && requested="system"

  RUNNER_NAME=""
  RUNNER_TAG=""
  RUNNER_KIND=""
  RUNNER_DIR=""
  RUNNER_WINE=""
  RUNNER_WINESERVER=""
  RUNNER_USE_UMU=0

  # Support explicit path to a Wine binary or runner/Proton directory.
  if [[ "$requested" == */* ]]; then
    if [[ -f "$requested" && -x "$requested" ]]; then
      RUNNER_WINE="$requested"
      RUNNER_DIR="$(cd "$(dirname "$requested")/.." 2>/dev/null && pwd || dirname "$requested")"
      RUNNER_NAME="$(basename "$RUNNER_DIR")"
      RUNNER_KIND="wine"
      local ws="$(dirname "$requested")/wineserver"
      [[ -x "$ws" ]] && RUNNER_WINESERVER="$ws"
    elif [[ -d "$requested" ]]; then
      local abs_dir
      abs_dir="$(cd "$requested" && pwd)"
      RUNNER_DIR="$abs_dir"
      RUNNER_NAME="$(basename "$abs_dir")"
      if [[ -x "${abs_dir}/proton" && -x "${abs_dir}/files/bin/wine" ]]; then
        RUNNER_KIND="proton"
        RUNNER_WINE="${abs_dir}/files/bin/wine"
        [[ -x "${abs_dir}/files/bin/wineserver" ]] && RUNNER_WINESERVER="${abs_dir}/files/bin/wineserver"
      elif [[ -x "${abs_dir}/bin/wine" ]]; then
        RUNNER_KIND="wine"
        RUNNER_WINE="${abs_dir}/bin/wine"
        [[ -x "${abs_dir}/bin/wineserver" ]] && RUNNER_WINESERVER="${abs_dir}/bin/wineserver"
      else
        echo "Error: runner directory '${requested}' does not contain proton or bin/wine." >&2
        exit 1
      fi
    else
      echo "Error: runner path not found: ${requested}" >&2
      exit 1
    fi
  else
    local req_lower="${requested,,}"
    local rows=() row name kind dir wbin wsbin
    mapfile -t rows < <(list_runners)

    local exact_match=""
    local substr_matches=()
    for row in ${rows[@]+"${rows[@]}"}; do
      [[ -z "$row" ]] && continue
      IFS='|' read -r name kind dir wbin wsbin <<< "$row"
      if [[ "${name,,}" == "$req_lower" ]]; then
        exact_match="$row"
        break
      elif [[ "${name,,}" == *"$req_lower"* ]]; then
        substr_matches+=("$row")
      fi
    done

    local chosen=""
    if [[ -n "$exact_match" ]]; then
      chosen="$exact_match"
    elif (( ${#substr_matches[@]} == 1 )); then
      chosen="${substr_matches[0]}"
    elif (( ${#substr_matches[@]} > 1 )); then
      echo "Error: ambiguous runner '${requested}'. Matches:" >&2
      for row in "${substr_matches[@]}"; do
        IFS='|' read -r name kind dir wbin wsbin <<< "$row"
        echo "  - ${name} (${kind})" >&2
      done
      exit 1
    else
      echo "Error: unknown Wine runner '${requested}'." >&2
      if (( ${#rows[@]} > 0 )); then
        echo "Available runners:" >&2
        for row in "${rows[@]}"; do
          IFS='|' read -r name kind dir wbin wsbin <<< "$row"
          echo "  - ${name} (${kind})" >&2
        done
      else
        echo "No Wine runners discovered (check WINE_BIN or WINE_RUNNERS_DIR in ${LAUNCHER_CONF})." >&2
      fi
      exit 1
    fi

    IFS='|' read -r RUNNER_NAME RUNNER_KIND RUNNER_DIR RUNNER_WINE RUNNER_WINESERVER <<< "$chosen"
  fi

  RUNNER_TAG="$(_sanitize_runner_tag "$RUNNER_NAME")"
  if [[ "$RUNNER_KIND" == "proton" && "$no_umu" -eq 0 && -n "${UMU_BIN:-}" && -x "$UMU_BIN" ]]; then
    RUNNER_USE_UMU=1
  fi
}

cmd_list_runners() {
  local rows=()
  mapfile -t rows < <(list_runners)
  local def="${DEFAULT_RUNNER:-system}"

  echo "Wine / Proton runners:"
  if (( ${#rows[@]} == 0 )); then
    echo "  (none found; install wine or set WINE_RUNNERS_DIR in ${LAUNCHER_CONF})"
    return 0
  fi

  local row name kind dir wbin wsbin marker path_info
  for row in "${rows[@]}"; do
    IFS='|' read -r name kind dir wbin wsbin <<< "$row"
    marker=" "
    [[ "${name,,}" == "${def,,}" ]] && marker="*"
    if [[ "$kind" == "proton" ]]; then
      if [[ -n "${UMU_BIN:-}" && -x "$UMU_BIN" ]]; then
        path_info="${dir} (umu-run -> proton)"
      else
        path_info="${wbin} (no umu-run)"
      fi
    else
      path_info="$wbin"
    fi
    printf '  %s %-36s [%-6s] %s\n' "$marker" "$name" "$kind" "$path_info"
  done
}
