#!/usr/bin/env bash
set -euo pipefail

# Package stripped, targeted per-platform glide-ng release archives:
#   - glide-ng-<version>-win32.zip                     (32-bit Win32/Wine/Proton DLLs)
#   - glide-ng-<version>-dos.zip                       (clean-room GPL-3.0 DOS/32 GLIDE2X.OVL)
#   - glide-ng-<version>-linux-<flavor>-x86_64.tar.xz  (per-distro 64-bit Linux .so libraries)
#   - glide-ng-<version>-tools.zip                     (Win32, DOS, and Linux tools & showcase demos)
#   - glide-ng-<version>-debug-symbols.zip             (detached .debug symbol files for backtraces / gdb)
#   - SHA256SUMS.txt
#
# Supports combining multiple Linux distro flavors passed via --linux-flavor
# <label>:<lib_dir>[:<bin_dir>] (used by GitHub Actions matrix and Docker builds).

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

VERSION=""
WIN32_BIN_DIR=""
DOS_DIR=""
BUILD_DIR="${REPO_ROOT}/build_release"
OUT_DIR="${REPO_ROOT}/dist"
INCLUDE_DEMOS=1
KEEP_HOST_LINUX=1
LINUX_FLAVORS=()

usage() {
  cat <<'EOF'
Usage: scripts/package_release.sh [options]

Options:
  --version <ver>           Release version string (default: read from root VERSION)
  --build-dir <dir>         Primary CMake build directory (default: build_release)
  --win32-bin <dir>         Override Win32 DLL/tool bin dir (default: <build-dir>/win32/bin)
  --dos-dir <dir>           Override DOS/32 OVL/tool dir (default: <build-dir>/dos)
  --linux-flavor <spec>     Add Linux x86_64 flavor as <label>:<lib_dir>[:<bin_dir>]
                            (can be specified multiple times; disables auto host pickup)
  --host-label <label>      Label when packaging the local host <build-dir> Linux build
  --out-dir <dir>           Output archive directory (default: dist)
  --no-demos                Exclude Linux showcase demos from tools archive
  -h, --help                Show this help text

Examples:
  # Package from local build_release/
  scripts/package_release.sh

  # Package multi-distro release assembled from CI or Docker build artifacts
  scripts/package_release.sh \
    --version 0.9.0 \
    --win32-bin artifacts/win32/bin \
    --dos-dir artifacts/dos \
    --linux-flavor ubuntu-22.04:artifacts/ubuntu/lib:artifacts/ubuntu/bin \
    --linux-flavor fedora:artifacts/fedora/lib:artifacts/fedora/bin \
    --linux-flavor arch:artifacts/arch/lib:artifacts/arch/bin
EOF
}

HOST_LABEL=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --version) VERSION="$2"; shift 2 ;;
    --build-dir) BUILD_DIR="$2"; shift 2 ;;
    --win32-bin) WIN32_BIN_DIR="$2"; shift 2 ;;
    --dos-dir) DOS_DIR="$2"; shift 2 ;;
    --linux-flavor)
      LINUX_FLAVORS+=("$2")
      KEEP_HOST_LINUX=0
      shift 2
      ;;
    --host-label) HOST_LABEL="$2"; shift 2 ;;
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --no-demos) INCLUDE_DEMOS=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
  esac
done

if [[ -z "${VERSION}" ]]; then
  VERSION="$(tr -d '[:space:]' < "${REPO_ROOT}/VERSION")"
fi
if [[ -z "${WIN32_BIN_DIR}" ]]; then
  WIN32_BIN_DIR="${BUILD_DIR}/win32/bin"
fi
if [[ -z "${DOS_DIR}" ]]; then
  DOS_DIR="${BUILD_DIR}/dos"
fi

detect_host_label() {
  local id="linux" ver=""
  if [[ -f /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release || true
    id="${ID:-linux}"
    ver="${VERSION_ID:-}"
  fi
  local glibc_ver=""
  glibc_ver="$(ldd --version 2>/dev/null | head -n1 | grep -oE '[0-9]+\.[0-9]+$' || true)"
  if [[ -n "${ver}" ]]; then
    echo "${id}-${ver}"
  elif [[ -n "${glibc_ver}" ]]; then
    echo "${id}-glibc${glibc_ver}"
  else
    echo "${id}"
  fi
}

if [[ "${KEEP_HOST_LINUX}" -eq 1 && -d "${BUILD_DIR}/lib" ]]; then
  if [[ -z "${HOST_LABEL}" ]]; then
    HOST_LABEL="$(detect_host_label)"
  fi
  LINUX_FLAVORS+=("${HOST_LABEL}:${BUILD_DIR}/lib:${BUILD_DIR}/bin")
fi

strip_elf_with_debug() {
  local src="$1" dst_bin="$2" dst_dbg="$3" mode="$4"
  cp -L "${src}" "${dst_bin}"
  chmod 0755 "${dst_bin}"
  if command -v objcopy >/dev/null 2>&1; then
    if objcopy --only-keep-debug "${dst_bin}" "${dst_dbg}" 2>/dev/null; then
      chmod 0644 "${dst_dbg}"
      strip "${mode}" "${dst_bin}"
      objcopy --remove-section=.gnu_debuglink "${dst_bin}" 2>/dev/null || true
      (cd "$(dirname "${dst_dbg}")" && objcopy --add-gnu-debuglink="$(basename "${dst_dbg}")" "${dst_bin}" 2>/dev/null || true)
      return 0
    fi
  fi
  strip "${mode}" "${dst_bin}"
}

strip_pe_with_debug() {
  local src="$1" dst_bin="$2" dst_dbg="$3" mode="$4"
  local pe_strip="i686-w64-mingw32-strip"
  local pe_objcopy="i686-w64-mingw32-objcopy"
  cp -L "${src}" "${dst_bin}"
  chmod 0755 "${dst_bin}"
  if command -v "${pe_objcopy}" >/dev/null 2>&1 && command -v "${pe_strip}" >/dev/null 2>&1; then
    if "${pe_objcopy}" --only-keep-debug "${dst_bin}" "${dst_dbg}" 2>/dev/null; then
      chmod 0644 "${dst_dbg}"
    fi
    "${pe_strip}" "${mode}" "${dst_bin}"
  elif command -v "${pe_strip}" >/dev/null 2>&1; then
    "${pe_strip}" "${mode}" "${dst_bin}"
  fi
}

max_glibc_floor() {
  local so="$1"
  objdump -T "${so}" 2>/dev/null | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sort -uV | tail -n1 || echo "unknown"
}

max_glibcxx_floor() {
  local so="$1"
  local res
  res="$(objdump -T "${so}" 2>/dev/null | grep -oE 'GLIBCXX_[0-9]+\.[0-9]+(\.[0-9]+)?' | sort -uV | tail -n1 || true)"
  if [[ -z "${res}" ]]; then
    echo "static (embedded libstdc++)"
  else
    echo "${res}"
  fi
}

STAGE="$(mktemp -d)"
trap 'rm -rf "${STAGE}"' EXIT

TOOLS_DIR="${STAGE}/tools/glide-ng-${VERSION}-tools"
DBG_DIR="${STAGE}/debug/glide-ng-${VERSION}-debug-symbols"
mkdir -p "${TOOLS_DIR}" "${DBG_DIR}" "${OUT_DIR}"
OUT_DIR="$(cd "${OUT_DIR}" && pwd)"

cp "${REPO_ROOT}/LICENSE" "${REPO_ROOT}/THIRD_PARTY_NOTICES.md" "${TOOLS_DIR}/"
cp "${REPO_ROOT}/LICENSE" "${REPO_ROOT}/THIRD_PARTY_NOTICES.md" "${DBG_DIR}/"

GENERATED_ARCHIVES=()

# ---- 1. Win32 (32-bit i686 DLLs & tools) ----
WIN32_PACKAGED=0
if [[ -d "${WIN32_BIN_DIR}" ]]; then
  WIN32_ROOT="glide-ng-${VERSION}-win32"
  WIN32_DIR="${STAGE}/win32/${WIN32_ROOT}"
  mkdir -p "${WIN32_DIR}" "${DBG_DIR}/win32"
  for dll in glide.dll glide2x.dll glide3x.dll; do
    if [[ -f "${WIN32_BIN_DIR}/${dll}" ]]; then
      strip_pe_with_debug "${WIN32_BIN_DIR}/${dll}" "${WIN32_DIR}/${dll}" "${DBG_DIR}/win32/${dll}.debug" --strip-unneeded
      WIN32_PACKAGED=1
    fi
  done
  if [[ "${WIN32_PACKAGED}" -eq 1 ]]; then
    cp "${REPO_ROOT}/LICENSE" "${REPO_ROOT}/THIRD_PARTY_NOTICES.md" "${REPO_ROOT}/glide-ng.ini.example" "${WIN32_DIR}/"
    cat > "${WIN32_DIR}/README.txt" <<EOF
glide-ng ${VERSION} — Win32 / Wine / Steam Proton Drop-In DLLs
License: GNU GPLv3 (GPL-3.0-or-later) — see LICENSE & THIRD_PARTY_NOTICES.md

CONTENTS
--------
- glide.dll              Glide 2.11 (pre-2.3 SST-1 titles)
- glide2x.dll            Glide 2.x (2.30 - 2.61)
- glide3x.dll            Glide 3.x / VSA-100 (3.00 - 3.10)
- glide-ng.ini.example   Template configuration file (copy as glide-ng.ini next to game.exe)

All three DLLs are self-contained 32-bit i686 PE binaries with zero external DLL
dependencies beyond built-in Windows/Wine system DLLs.

QUICK START
-----------
  Windows:
    Copy glide.dll / glide2x.dll / glide3x.dll next to game.exe.

  Wine / Steam Proton (Linux):
    Copy the DLL(s) next to game.exe (or inject via glide-wine) and set:
      WINEDLLOVERRIDES="glide,glide2x,glide3x=n"
    Ensure your distro's 32-bit Vulkan ICD is installed for the Vulkan backend
    (e.g. mesa-vulkan-drivers:i386 / lib32-vulkan-radeon / lib32-nvidia-utils).

Full documentation & per-game catalog presets:
  https://github.com/eugenenuke/glide-ng/tree/main/docs
EOF
  fi
  mkdir -p "${TOOLS_DIR}/win32"
  WIN32_TOOL_EXES=(
    glide2_info.exe glide3_info.exe
    glide2_bench.exe glide3_bench.exe
    glide2_envtest.exe glide3_envtest.exe
    glide211_conformance.exe glide2_conformance.exe glide3_conformance.exe
  )
  if [[ "${INCLUDE_DEMOS}" -eq 1 ]]; then
    WIN32_TOOL_EXES+=(
      obs_01_crucible.exe obs_02_orrery.exe
      obs_03_tbuffer.exe obs_04_celestarium.exe
    )
  fi
  for exe in "${WIN32_TOOL_EXES[@]}"; do
    if [[ -f "${WIN32_BIN_DIR}/${exe}" ]]; then
      strip_pe_with_debug "${WIN32_BIN_DIR}/${exe}" "${TOOLS_DIR}/win32/${exe}" "${DBG_DIR}/win32/${exe}.debug" --strip-all
    fi
  done
fi

# ---- 2. DOS/32 (GLIDE2X.OVL & CauseWay tools) ----
DOS_PACKAGED=0
if [[ -d "${DOS_DIR}" ]]; then
  DOS_ROOT="glide-ng-${VERSION}-dos"
  DOS_STAGE_DIR="${STAGE}/dos/${DOS_ROOT}"
  if [[ -f "${DOS_DIR}/glide2x.ovl" ]]; then
    mkdir -p "${DOS_STAGE_DIR}"
    cp "${DOS_DIR}/glide2x.ovl" "${DOS_STAGE_DIR}/GLIDE2X.OVL"
    DOS_PACKAGED=1
  elif [[ -f "${DOS_DIR}/GLIDE2X.OVL" ]]; then
    mkdir -p "${DOS_STAGE_DIR}"
    cp "${DOS_DIR}/GLIDE2X.OVL" "${DOS_STAGE_DIR}/GLIDE2X.OVL"
    DOS_PACKAGED=1
  fi
  if [[ "${DOS_PACKAGED}" -eq 1 ]]; then
    cp "${REPO_ROOT}/LICENSE" "${REPO_ROOT}/THIRD_PARTY_NOTICES.md" "${DOS_STAGE_DIR}/"
    cat > "${DOS_STAGE_DIR}/README.txt" <<EOF
glide-ng ${VERSION} — Clean-Room DOS/32 Pass-Through Overlay (GLIDE2X.OVL)
License: GNU GPLv3 (GPL-3.0-or-later) — see LICENSE & THIRD_PARTY_NOTICES.md

CONTENTS
--------
- GLIDE2X.OVL   Flat 32-bit OS/2 LE overlay (132 exported symbols, DOSBox I/O port 0x600)

QUICK START
-----------
  1. Copy GLIDE2X.OVL into your DOS game directory (or onto the DOS PATH inside DOSBox),
     replacing any legacy third-party GLIDE2X.OVL.
  2. Pair with the matching host library:
       - Linux DOSBox-X / DOSBox-SVN: glide-ng-${VERSION}-linux-<distro>-x86_64.tar.xz
       - Windows DOSBox-X / DOSBox-SVN: glide-ng-${VERSION}-win32.zip (glide2x.dll)

Full documentation & per-game DOSBox presets:
  https://github.com/eugenenuke/glide-ng/tree/main/docs
EOF
  fi
  mkdir -p "${TOOLS_DIR}/dos"
  DOS_TOOL_EXES=(
    glide_info.exe glide_bench.exe glide_envtest.exe glide_conformance.exe
  )
  if [[ "${INCLUDE_DEMOS}" -eq 1 ]]; then
    DOS_TOOL_EXES+=(obs_01_crucible.exe obs_02_orrery.exe)
  fi
  for exe in "${DOS_TOOL_EXES[@]}"; do
    if [[ -f "${DOS_DIR}/${exe}" ]]; then
      cp "${DOS_DIR}/${exe}" "${TOOLS_DIR}/dos/${exe}"
    fi
  done
fi

# ---- 3. Linux x86_64 shared library & tool flavors (one .tar.xz per distro) ----
LINUX_CORE_TOOLS=(
  glide2_info glide3_info
  glide2_bench glide3_bench
  glide2_envtest glide3_envtest
  glide211_conformance glide2_conformance glide3_conformance
  glide2_cube glide3_cube
  glide2_gears glide3_gears
)
LINUX_DEMOS=(
  glide2_fog glide2_gamma glide2_mipmap
  glide3_state glide3_extensions
  obs_01_crucible obs_02_orrery obs_03_tbuffer obs_04_celestarium
)
LINUX_ARCHIVE_SPECS=()

for spec in "${LINUX_FLAVORS[@]}"; do
  IFS=':' read -r label lib_dir bin_dir <<< "${spec}"
  [[ -d "${lib_dir}" ]] || { echo "Missing Linux lib dir for flavor '${label}': ${lib_dir}" >&2; exit 1; }

  lx_root="glide-ng-${VERSION}-linux-${label}-x86_64"
  rt_sub="${STAGE}/linux_${label}/${lx_root}"
  dbg_sub="${DBG_DIR}/linux-x86_64-${label}"
  mkdir -p "${rt_sub}" "${dbg_sub}"

  lib_specs=(
    "libglide.so.2.11.0:libglide.so.0:libglide.so"
    "libglide2x.so.2.0.0:libglide2x.so.0:libglide2x.so"
    "libglide3x.so.3.0.0:libglide3x.so.0:libglide3x.so"
  )
  floor_glibc="unknown"
  floor_cxx="unknown"
  for ls_entry in "${lib_specs[@]}"; do
    IFS=':' read -r real_so soname_so link_so <<< "${ls_entry}"
    src_so=""
    if [[ -f "${lib_dir}/${real_so}" ]]; then
      src_so="${lib_dir}/${real_so}"
    elif [[ -f "${lib_dir}/${link_so}" ]]; then
      src_so="${lib_dir}/${link_so}"
    fi
    if [[ -n "${src_so}" ]]; then
      strip_elf_with_debug "${src_so}" "${rt_sub}/${real_so}" "${dbg_sub}/${real_so}.debug" --strip-unneeded
      ln -sf "${real_so}" "${rt_sub}/${soname_so}"
      ln -sf "${soname_so}" "${rt_sub}/${link_so}"
      if [[ "${link_so}" == "libglide2x.so" ]]; then
        floor_glibc="$(max_glibc_floor "${rt_sub}/${real_so}")"
        floor_cxx="$(max_glibcxx_floor "${rt_sub}/${real_so}")"
      fi
    fi
  done

  if [[ -f "${lib_dir}/BUILD_INFO.txt" ]]; then
    cp "${lib_dir}/BUILD_INFO.txt" "${rt_sub}/BUILD_INFO.txt"
  else
    {
      echo "glide-ng version : ${VERSION}"
      echo "Flavor           : linux-x86_64-${label}"
      echo "Max GLIBC symbol : ${floor_glibc}"
      echo "libstdc++ mode   : ${floor_cxx}"
      echo "Dynamic exports  :"
      for name in libglide.so.2.11.0 libglide2x.so.2.0.0 libglide3x.so.3.0.0; do
        if [[ -f "${rt_sub}/${name}" ]]; then
          printf "  %-22s %s exported symbols (%s)\n" \
            "${name}" \
            "$(nm -D --defined-only "${rt_sub}/${name}" | wc -l)" \
            "$(du -h "${rt_sub}/${name}" | awk '{print $1}')"
        fi
      done
      echo ""
      echo "Dynamic library dependencies (libglide2x.so):"
      readelf -d "${rt_sub}/libglide2x.so.2.0.0" 2>/dev/null | grep '(NEEDED)' || true
    } > "${rt_sub}/BUILD_INFO.txt"
  fi

  cp "${REPO_ROOT}/LICENSE" "${REPO_ROOT}/THIRD_PARTY_NOTICES.md" "${REPO_ROOT}/glide-ng.ini.example" "${rt_sub}/"
  cat > "${rt_sub}/README.txt" <<EOF
glide-ng ${VERSION} — Linux x86_64 Shared Libraries (${label})
License: GNU GPLv3 (GPL-3.0-or-later) — see LICENSE & THIRD_PARTY_NOTICES.md

CONTENTS
--------
- libglide.so*           Glide 2.11 shared library
- libglide2x.so*         Glide 2.x shared library (DOSBox pass-through & native Linux)
- libglide3x.so*         Glide 3.x / VSA-100 shared library
- BUILD_INFO.txt         Max GLIBC symbol floor (${floor_glibc}) & dynamic library info
- glide-ng.ini.example   Template configuration file

QUICK START (DOSBox-X / DOSBox-SVN on Linux)
--------------------------------------------
  1. Place GLIDE2X.OVL from glide-ng-${VERSION}-dos.zip inside your DOS game folder.
  2. Launch DOSBox with LD_LIBRARY_PATH pointing at this extracted directory:
       LD_LIBRARY_PATH="/path/to/${lx_root}:\${LD_LIBRARY_PATH:-}" \\
         dosbox-x -conf dosbox.conf

MINIMAL LINUX RUNTIME PACKAGES (no compilers / -dev packages required)
----------------------------------------------------------------------
  Debian / Ubuntu / Mint:
    sudo apt-get install libvulkan1 libsdl2-2.0-0 libegl1 libgles2 \\
      libx11-6 libxext6 libwayland-client0 libwayland-egl1

  Arch / CachyOS / EndeavourOS / Manjaro:
    sudo pacman -S vulkan-icd-loader sdl2 mesa gcc-libs libx11 libxext wayland

  Fedora / Nobara:
    sudo dnf install vulkan-loader SDL2 mesa-libEGL mesa-libGLES \\
      libX11 libXext wayland-libs-client

Full documentation & per-game catalog presets:
  https://github.com/eugenenuke/glide-ng/tree/main/docs
EOF
  LINUX_ARCHIVE_SPECS+=("${label}:${lx_root}")

  if [[ -n "${bin_dir:-}" && -d "${bin_dir}" ]]; then
    tool_sub="${TOOLS_DIR}/linux-x86_64-${label}"
    mkdir -p "${tool_sub}"
    for t in "${LINUX_CORE_TOOLS[@]}"; do
      if [[ -f "${bin_dir}/${t}" ]]; then
        strip_elf_with_debug "${bin_dir}/${t}" "${tool_sub}/${t}" "${dbg_sub}/${t}.debug" --strip-all
      fi
    done
    if [[ "${INCLUDE_DEMOS}" -eq 1 ]]; then
      mkdir -p "${tool_sub}/demos"
      for d in "${LINUX_DEMOS[@]}"; do
        if [[ -f "${bin_dir}/${d}" ]]; then
          strip_elf_with_debug "${bin_dir}/${d}" "${tool_sub}/demos/${d}" "${dbg_sub}/${d}.debug" --strip-all
        fi
      done
    fi
  fi
done

# ---- 4. User-friendly README.txt inside tools & debug archives ----
cat > "${TOOLS_DIR}/README.txt" <<EOF
glide-ng ${VERSION} — Diagnostic, Benchmark & Showcase Tools
License: GNU GPLv3 (GPL-3.0-or-later)

CONTENTS
--------
- win32/            glide2_info.exe, glide3_info.exe, glide2_bench.exe, glide3_bench.exe,
                    glide2_envtest.exe, glide3_envtest.exe,
                    glide211_conformance.exe, glide2_conformance.exe, glide3_conformance.exe,
                    obs_01_crucible.exe, obs_02_orrery.exe, obs_03_tbuffer.exe, obs_04_celestarium.exe
                    (Place next to glide2x.dll & glide3x.dll from glide-ng-${VERSION}-win32.zip.)
- dos/              glide_info.exe, glide_bench.exe, glide_envtest.exe, glide_conformance.exe,
                    obs_01_crucible.exe, obs_02_orrery.exe
                    (CauseWay DOS/32; pair with GLIDE2X.OVL from glide-ng-${VERSION}-dos.zip.)
- linux-x86_64-*/   Native Linux tools (incl. glide211/2/3_conformance) +
                    glide2_cube / glide3_cube / glide2_gears / glide3_gears (+ demos/, incl. obs_01..04).
                    Launch with LD_LIBRARY_PATH pointing at the matching Linux runtime archive:
                      LD_LIBRARY_PATH=/path/to/glide-ng-${VERSION}-linux-<distro>-x86_64 ./glide2_bench
EOF

cat > "${DBG_DIR}/README.txt" <<EOF
glide-ng ${VERSION} — Detached Debug Symbols
License: GNU GPLv3 (GPL-3.0-or-later)

Optional symbol archive for crash investigation and backtraces. Not needed to run games.

Usage (Linux / gdb):
  Place the matching *.debug file next to its stripped .so (or inside a gdb debug dir):
    gdb -ex "set debug-file-directory /path/to/linux-x86_64-<distro>" ...

Usage (Win32 / MinGW / Wine):
  i686-w64-mingw32-addr2line -e glide2x.dll.debug <offset>
EOF

# ---- 5. Emit targeted archives + SHA256SUMS.txt ----
rm -f "${OUT_DIR}/glide-ng-${VERSION}-"*.zip \
      "${OUT_DIR}/glide-ng-${VERSION}-"*.tar.xz \
      "${OUT_DIR}/SHA256SUMS.txt"

if [[ "${WIN32_PACKAGED}" -eq 1 ]]; then
  WIN32_ZIP="glide-ng-${VERSION}-win32.zip"
  (cd "${STAGE}/win32" && zip -r -y -9 -q "${OUT_DIR}/${WIN32_ZIP}" "glide-ng-${VERSION}-win32")
  GENERATED_ARCHIVES+=("${WIN32_ZIP}")
fi

if [[ "${DOS_PACKAGED}" -eq 1 ]]; then
  DOS_ZIP="glide-ng-${VERSION}-dos.zip"
  (cd "${STAGE}/dos" && zip -r -y -9 -q "${OUT_DIR}/${DOS_ZIP}" "glide-ng-${VERSION}-dos")
  GENERATED_ARCHIVES+=("${DOS_ZIP}")
fi

for lx_spec in "${LINUX_ARCHIVE_SPECS[@]}"; do
  IFS=':' read -r label lx_root <<< "${lx_spec}"
  LX_TXZ="${lx_root}.tar.xz"
  (cd "${STAGE}/linux_${label}" && tar -cJf "${OUT_DIR}/${LX_TXZ}" "${lx_root}")
  GENERATED_ARCHIVES+=("${LX_TXZ}")
done

TOOLS_ZIP="glide-ng-${VERSION}-tools.zip"
DBG_ZIP="glide-ng-${VERSION}-debug-symbols.zip"
(cd "${STAGE}/tools" && zip -r -y -9 -q "${OUT_DIR}/${TOOLS_ZIP}" "glide-ng-${VERSION}-tools")
(cd "${STAGE}/debug" && zip -r -y -9 -q "${OUT_DIR}/${DBG_ZIP}" "glide-ng-${VERSION}-debug-symbols")
GENERATED_ARCHIVES+=("${TOOLS_ZIP}" "${DBG_ZIP}")

(cd "${OUT_DIR}" && sha256sum "${GENERATED_ARCHIVES[@]}" > SHA256SUMS.txt)

echo "Packaged release archives for glide-ng v${VERSION} in ${OUT_DIR}/:"
ls -lh "${OUT_DIR}"
echo ""
cat "${OUT_DIR}/SHA256SUMS.txt"
