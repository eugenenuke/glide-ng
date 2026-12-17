#!/usr/bin/env bash
set -euo pipefail

# Stage component-tagged CMake installs and build split .deb / .rpm packages via nfpm.
#
# Usage:
#   packaging/build_packages.sh [options]
#
# Options:
#   --build-dir <dir>       CMake build directory (default: build_release)
#   --out-dir <dir>         Output directory for packages (default: dist/packages)
#   --format <fmt>          Package format: deb, rpm, or all (default: all)
#   --components <list>     Comma-separated components to package:
#                           libs,tools,dos,win32,launchers,meta (default: all)
#   --distro <label>        Optional distro tag appended to arch-specific filenames
#                           (e.g. ubuntu22.04, ubuntu24.04, fedora41)
#   --version <ver>         Package version (default: $VERSION or root VERSION file)
#   --release <rel>         Package release number (default: $RELEASE or 1)
#   --arch <arch>           Target architecture (default: $ARCH or amd64)
#   --no-strip              Skip stripping ELF binaries during cmake --install
#   -h, --help              Show this help text

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

BUILD_DIR="${REPO_ROOT}/build_release"
OUT_DIR="${REPO_ROOT}/dist/packages"
FORMAT="all"
COMPONENTS="libs,tools,dos,win32,launchers,meta"
DISTRO_TAG=""
PKG_VERSION="${VERSION:-}"
PKG_RELEASE="${RELEASE:-1}"
PKG_ARCH="${ARCH:-amd64}"
STRIP_INSTALL=1

usage() {
  sed -n '4,22p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --build-dir) BUILD_DIR="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --format) FORMAT="$2"; shift 2 ;;
    --components) COMPONENTS="$2"; shift 2 ;;
    --distro) DISTRO_TAG="$2"; shift 2 ;;
    --version) PKG_VERSION="$2"; shift 2 ;;
    --release) PKG_RELEASE="$2"; shift 2 ;;
    --arch) PKG_ARCH="$2"; shift 2 ;;
    --no-strip) STRIP_INSTALL=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
  esac
done

if [[ -z "${PKG_VERSION}" ]]; then
  PKG_VERSION="$(tr -d '[:space:]' < "${REPO_ROOT}/VERSION")"
fi

if ! command -v nfpm >/dev/null 2>&1; then
  echo "Error: nfpm not found on PATH. Install from https://nfpm.goreleaser.com/install/" >&2
  exit 1
fi

if [[ ! -d "${BUILD_DIR}" ]]; then
  echo "Error: build directory not found: ${BUILD_DIR}" >&2
  exit 1
fi

case "${FORMAT}" in
  deb) FORMATS=("deb") ;;
  rpm) FORMATS=("rpm") ;;
  all) FORMATS=("deb" "rpm") ;;
  *) echo "Error: invalid --format '${FORMAT}' (expected deb, rpm, or all)" >&2; exit 1 ;;
esac

STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

mkdir -p "${OUT_DIR}"
OUT_DIR="$(cd "${OUT_DIR}" && pwd)"

INSTALL_EXTRA=()
if [[ "${STRIP_INSTALL}" -eq 1 ]]; then
  INSTALL_EXTRA+=(--strip)
fi

stage_component() {
  local comp="$1"
  local dest="${STAGE_DIR}/${comp}"
  mkdir -p "${dest}"
  case "${comp}" in
    libs)
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component libs "${INSTALL_EXTRA[@]}" >/dev/null
      ;;
    tools)
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component tools "${INSTALL_EXTRA[@]}" >/dev/null
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component demos "${INSTALL_EXTRA[@]}" >/dev/null
      ;;
    dos)
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component dos >/dev/null
      ;;
    win32)
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component win32 >/dev/null
      ;;
    launchers)
      DESTDIR="${dest}" cmake --install "${BUILD_DIR}" --prefix /usr --component launchers >/dev/null
      ;;
    meta)
      ;;
    *)
      echo "Error: unknown component '${comp}'" >&2
      exit 1
      ;;
  esac
}

dir_has_files() {
  local dir="$1"
  [[ -d "${dir}" ]] && [[ -n "$(find "${dir}" -type f -print -quit 2>/dev/null)" ]]
}

pkg_output_path() {
  local pkg_name="$1"
  local is_arch_pkg="$2"
  local fmt="$3"
  local suffix=""
  if [[ "${is_arch_pkg}" -eq 1 && -n "${DISTRO_TAG}" ]]; then
    suffix="_${DISTRO_TAG}"
  fi
  if [[ "${fmt}" == "deb" ]]; then
    local deb_arch="all"
    [[ "${is_arch_pkg}" -eq 1 ]] && deb_arch="${PKG_ARCH}"
    printf '%s/%s_%s-%s%s_%s.deb' "${OUT_DIR}" "${pkg_name}" "${PKG_VERSION}" "${PKG_RELEASE}" "${suffix}" "${deb_arch}"
  else
    local rpm_arch="noarch"
    if [[ "${is_arch_pkg}" -eq 1 ]]; then
      case "${PKG_ARCH}" in
        amd64) rpm_arch="x86_64" ;;
        arm64) rpm_arch="aarch64" ;;
        *) rpm_arch="${PKG_ARCH}" ;;
      esac
    fi
    local rpm_suffix=""
    if [[ "${is_arch_pkg}" -eq 1 && -n "${DISTRO_TAG}" ]]; then
      rpm_suffix=".${DISTRO_TAG}"
    fi
    printf '%s/%s-%s-%s%s.%s.rpm' "${OUT_DIR}" "${pkg_name}" "${PKG_VERSION}" "${PKG_RELEASE}" "${rpm_suffix}" "${rpm_arch}"
  fi
}

export VERSION="${PKG_VERSION}"
export RELEASE="${PKG_RELEASE}"
export ARCH="${PKG_ARCH}"
export STAGE_DIR

IFS=',' read -r -a COMP_LIST <<< "${COMPONENTS}"

cd "${REPO_ROOT}"

for comp in "${COMP_LIST[@]}"; do
  comp="${comp// /}"
  [[ -n "${comp}" ]] || continue

  stage_component "${comp}"

  case "${comp}" in
    libs)      spec="packaging/nfpm/glide-ng-libs.yaml";      pkg_name="glide-ng-libs";      is_arch=1 ;;
    tools)     spec="packaging/nfpm/glide-ng-tools.yaml";     pkg_name="glide-ng-tools";     is_arch=1 ;;
    dos)       spec="packaging/nfpm/glide-ng-dos.yaml";       pkg_name="glide-ng-dos";       is_arch=0 ;;
    win32)     spec="packaging/nfpm/glide-ng-win32.yaml";     pkg_name="glide-ng-win32";     is_arch=0 ;;
    launchers) spec="packaging/nfpm/glide-ng-launchers.yaml"; pkg_name="glide-ng-launchers"; is_arch=0 ;;
    meta)      spec="packaging/nfpm/glide-ng.yaml";           pkg_name="glide-ng";           is_arch=1 ;;
  esac

  if [[ "${comp}" == "dos" || "${comp}" == "win32" ]]; then
    if ! dir_has_files "${STAGE_DIR}/${comp}/usr"; then
      echo "Skipping ${pkg_name}: optional component '${comp}' not present in ${BUILD_DIR}"
      continue
    fi
  fi

  for fmt in "${FORMATS[@]}"; do
    out_file="$(pkg_output_path "${pkg_name}" "${is_arch}" "${fmt}")"
    echo "Building ${fmt}: $(basename "${out_file}")"
    nfpm pkg --config "${spec}" --packager "${fmt}" --target "${out_file}"
  done
done

echo ""
echo "Built packages in ${OUT_DIR}/:"
ls -lh "${OUT_DIR}"
