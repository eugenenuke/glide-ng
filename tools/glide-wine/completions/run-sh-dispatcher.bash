# Shared ./run.sh Bash completion dispatcher for glide-dosbox and glide-wine.
# Avoids clobbering ./run.sh completions between DOSBox and Wine game directories.

_GLIDE_RUN_SH_DISP_DIR="$(cd -P "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"

_glide_run_sh_dispatch() {
  local cmd="${COMP_WORDS[0]}"
  local resolved=""

  if [[ "$cmd" == */* ]]; then
    resolved="$(readlink -f -- "$cmd" 2>/dev/null || true)"
  else
    local path_cmd
    path_cmd="$(type -P -- "$cmd" 2>/dev/null || true)"
    [[ -n "$path_cmd" ]] && resolved="$(readlink -f -- "$path_cmd" 2>/dev/null || true)"
  fi

  case "$resolved" in
    */glide-wine/glide-wine|*/glide-wine)
      if ! declare -F _glide_wine_complete >/dev/null 2>&1; then
        local wine_comp=""
        local cand
        for cand in \
          "${_GLIDE_RUN_SH_DISP_DIR}/glide-wine.bash" \
          "${_GLIDE_RUN_SH_DISP_DIR}/glide-wine" \
          "$(dirname "$resolved")/completions/glide-wine.bash" \
          "${XDG_DATA_HOME:-$HOME/.local/share}/bash-completion/completions/glide-wine" \
          "/usr/share/glide-ng/completions/glide-wine.bash" \
          "/usr/share/bash-completion/completions/glide-wine"; do
          if [[ -f "$cand" ]]; then
            wine_comp="$cand"
            break
          fi
        done
        if [[ -n "$wine_comp" ]]; then
          # shellcheck disable=SC1090
          source "$wine_comp"
        fi
      fi
      if declare -F _glide_wine_complete >/dev/null 2>&1; then
        _glide_wine_complete "$@"
      fi
      ;;

    */glide-dosbox/glide-dosbox|*/glide-dosbox|*/dosbox/common/launch.sh)
      if ! declare -F _glide_dosbox_complete >/dev/null 2>&1; then
        local db_comp=""
        local cand
        for cand in \
          "${_GLIDE_RUN_SH_DISP_DIR}/glide-dosbox.bash" \
          "${_GLIDE_RUN_SH_DISP_DIR}/glide-dosbox" \
          "$(dirname "$resolved")/completions/glide-dosbox.bash" \
          "${XDG_DATA_HOME:-$HOME/.local/share}/bash-completion/completions/glide-dosbox" \
          "/usr/share/glide-ng/completions/glide-dosbox.bash" \
          "/usr/share/bash-completion/completions/glide-dosbox"; do
          if [[ -f "$cand" ]]; then
            db_comp="$cand"
            break
          fi
        done
        if [[ -n "$db_comp" ]]; then
          # shellcheck disable=SC1090
          source "$db_comp"
          # glide-dosbox.bash binds run.sh directly; re-assert our dispatcher immediately.
          complete -o bashdefault -o default -F _glide_run_sh_dispatch run.sh
        fi
      fi
      if declare -F _glide_dosbox_complete >/dev/null 2>&1; then
        _glide_dosbox_complete "$@"
      fi
      ;;
  esac
}

complete -o bashdefault -o default -F _glide_run_sh_dispatch run.sh
