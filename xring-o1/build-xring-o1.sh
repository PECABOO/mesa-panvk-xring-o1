#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build helper for XRING O1 (Mali-G925-Immortalis MC16 / mali_kbase).
# Supports PanVK+Zink, Native Gallium Panfrost, or a unified build with both.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"

MODE="both"
PREFIX=""
BUILD_DIR=""
CROSS_FILE=""
PKG_CONFIG_PATH_OPT=""
JOBS="$(command -v nproc >/dev/null 2>&1 && nproc || echo 4)"
DRY_RUN=0
RUN_TESTS=0
DO_INSTALL=0
USE_LLVM=1

usage() {
  cat <<'EOF'
Usage: build-xring-o1.sh [OPTIONS]

Build Mesa (PanVK / Native Gallium Panfrost / Zink) for XRING O1 (mali_kbase).

Modes (pick one):
  --both                  Build PanVK + Native Panfrost + Zink (default)
  --panvk                 Build PanVK + Zink/kopper only
  --panfrost              Build Native Gallium Panfrost + PanVK ICD

Options:
  --prefix DIR            Meson install prefix
  --build-dir DIR         Meson build directory (default: <repo>/build-xring-o1-<mode>)
  --cross-file FILE       Meson cross-file for cross-compilation
  --pkg-config-path PATH  Pass -Dpkg_config_path=PATH to meson
  --no-llvm               Disable target LLVM and use system mesa_clc/precomp compiler
  --jobs N                Parallel ninja jobs (default: nproc)
  --tests                 Build and run pan-kmod-host unit tests
  --install               Run 'meson install --no-rebuild' after building
  --dry-run               Print commands without executing them
  -h, --help              Show this help message
EOF
}

run_cmd() {
  printf '+'
  printf ' %q' "$@"
  printf '\n'
  if [ "$DRY_RUN" -eq 0 ]; then
    "$@"
  fi
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --both)
      MODE="both"
      ;;
    --panvk)
      MODE="panvk"
      ;;
    --panfrost)
      MODE="panfrost"
      ;;
    --prefix)
      [ "$#" -ge 2 ] || { echo "Error: --prefix requires a directory" >&2; exit 2; }
      PREFIX="$2"
      shift
      ;;
    --build-dir)
      [ "$#" -ge 2 ] || { echo "Error: --build-dir requires a directory" >&2; exit 2; }
      BUILD_DIR="$2"
      shift
      ;;
    --cross-file)
      [ "$#" -ge 2 ] || { echo "Error: --cross-file requires a file path" >&2; exit 2; }
      CROSS_FILE="$2"
      shift
      ;;
    --pkg-config-path)
      [ "$#" -ge 2 ] || { echo "Error: --pkg-config-path requires a path" >&2; exit 2; }
      PKG_CONFIG_PATH_OPT="$2"
      shift
      ;;
    --no-llvm)
      USE_LLVM=0
      ;;
    --jobs)
      [ "$#" -ge 2 ] || { echo "Error: --jobs requires a number" >&2; exit 2; }
      JOBS="$2"
      shift
      ;;
    --tests)
      RUN_TESTS=1
      ;;
    --install)
      DO_INSTALL=1
      ;;
    --dry-run)
      DRY_RUN=1
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Error: unknown option: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
  shift
done

case "$MODE" in
  panvk)
    GALLIUM_DRIVERS="zink"
    DEFAULT_PREFIX="/opt/u2604-panvk"
    ;;
  panfrost)
    GALLIUM_DRIVERS="panfrost"
    DEFAULT_PREFIX="/opt/u2604-panfrost-exp"
    ;;
  both)
    GALLIUM_DRIVERS="panfrost,zink"
    DEFAULT_PREFIX="/opt/u2604-mesa-xring-o1"
    ;;
esac

if [ -z "$PREFIX" ]; then
  PREFIX="$DEFAULT_PREFIX"
fi
if [ -z "$BUILD_DIR" ]; then
  BUILD_DIR="$REPO_ROOT/build-xring-o1-$MODE"
fi

MESON_ARGS=(
  setup "$BUILD_DIR" "$REPO_ROOT"
  "-Dprefix=$PREFIX"
  "-Dlibdir=lib"
  "-Dplatforms=wayland,x11"
  "-Dvulkan-drivers=panfrost"
  "-Dgallium-drivers=$GALLIUM_DRIVERS"
  "-Dpanfrost-kmds=kbase,panthor"
  "-Dopengl=true"
  "-Dgles1=enabled"
  "-Dgles2=enabled"
  "-Degl=enabled"
  "-Dglx=dri"
  "-Dglvnd=enabled"
  "-Dglvnd-vendor-name=mesa"
  "-Dgbm=enabled"
  "-Dxmlconfig=enabled"
  "-Dvalgrind=disabled"
  "-Dbuildtype=debugoptimized"
  "-Doptimization=3"
  "-Db_ndebug=true"
)

if [ "$USE_LLVM" -eq 1 ]; then
  MESON_ARGS+=("-Dllvm=enabled")
else
  MESON_ARGS+=(
    "-Dllvm=disabled"
    "-Dmesa-clc=system"
    "-Dprecomp-compiler=system"
    "-Dpanfrost-disassemble=true"
  )
fi

if [ "$RUN_TESTS" -eq 1 ]; then
  MESON_ARGS+=("-Dbuild-tests=true")
else
  MESON_ARGS+=("-Dbuild-tests=false")
fi

if [ -n "$PKG_CONFIG_PATH_OPT" ]; then
  MESON_ARGS+=("-Dpkg_config_path=$PKG_CONFIG_PATH_OPT")
fi

if [ -n "$CROSS_FILE" ]; then
  MESON_ARGS+=("--cross-file=$CROSS_FILE")
fi

run_cmd meson "${MESON_ARGS[@]}"
run_cmd ninja -C "$BUILD_DIR" -j"$JOBS"

if [ "$RUN_TESTS" -eq 1 ]; then
  run_cmd meson test -C "$BUILD_DIR" --suite pan-kmod-host --print-errorlogs
fi

if [ "$DO_INSTALL" -eq 1 ]; then
  run_cmd meson install -C "$BUILD_DIR" --no-rebuild
  cat <<EOF
Install finished under: $PREFIX
Remember on XRING O1 (non-MediaTek) to set:
  export PANVK_KBASE_MTK_PROFILE=off
  export PAN_KMOD_RESTRICT_TO_BACKENDS=kbase
  export PANFROST_KBASE_SYNC_FD=1
  export PANFROST_KBASE_FAST_BATCH_4K=1
EOF
fi
