#!/usr/bin/env bash
# Build LaserApp for Linux Desktop using Qt6.
#
# Usage:
#   ./build_linux.sh [options]
#
# Options:
#   --clean          Remove build directory before configuring
#   --config <cfg>   CMake build type: Debug or Release (default: Release)
#   --verbose        Pass --verbose to cmake --build
#   --no-ninja       Use default make instead of Ninja
#
# Environment overrides:
#   QT_PREFIX        Path to Qt6 gcc_64 prefix  (overrides auto-detection)
#   CMAKE            Path to cmake binary        (overrides auto-detection)
#   NINJA            Path to ninja binary        (overrides auto-detection)
#
# Requirements:
#   - Qt 6.x for Linux (gcc_64) — install via Qt Online Installer
#   - CMake 3.21+
#   - Ninja (recommended) or make
#   - GCC 11+ or Clang 14+  (C++17)
#
# Example:
#   ./build_linux.sh --clean --config Release

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build-linux"
QT_VERSION="6.10.2"

# ── Defaults ─────────────────────────────────────────────────────────────────
CONFIG="Release"
CLEAN=0
VERBOSE=0
USE_NINJA=1

# ── Argument parsing ──────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case "$1" in
        --clean)         CLEAN=1 ;;
        --config)        CONFIG="$2"; shift ;;
        --verbose)       VERBOSE=1 ;;
        --no-ninja)      USE_NINJA=0 ;;
        -h|--help)
            sed -n '2,/^set -/p' "$0" | grep '^#' | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
    shift
done

# ── Qt detection ──────────────────────────────────────────────────────────────
if [[ -z "${QT_PREFIX:-}" ]]; then
    QT_CANDIDATES=(
        "$HOME/Qt/$QT_VERSION/gcc_64"
        "/opt/Qt/$QT_VERSION/gcc_64"
        "/usr/local/Qt-6"
        "/usr/lib/x86_64-linux-gnu"   # Debian/Ubuntu system Qt
    )
    for c in "${QT_CANDIDATES[@]}"; do
        if [[ -d "$c/lib/cmake/Qt6" ]]; then
            QT_PREFIX="$c"
            break
        fi
    done
fi

# ── cmake detection ───────────────────────────────────────────────────────────
if [[ -z "${CMAKE:-}" ]]; then
    CMAKE_CANDIDATES=(
        "$HOME/Qt/Tools/CMake_64/bin/cmake"
        "/opt/Qt/Tools/CMake_64/bin/cmake"
        "$(command -v cmake 2>/dev/null || true)"
    )
    for c in "${CMAKE_CANDIDATES[@]}"; do
        if [[ -n "$c" && -x "$c" ]]; then
            CMAKE="$c"
            break
        fi
    done
fi

# ── Ninja detection ───────────────────────────────────────────────────────────
if [[ $USE_NINJA -eq 1 && -z "${NINJA:-}" ]]; then
    NINJA_CANDIDATES=(
        "$HOME/Qt/Tools/Ninja/ninja"
        "/opt/Qt/Tools/Ninja/ninja"
        "$(command -v ninja 2>/dev/null || true)"
    )
    for c in "${NINJA_CANDIDATES[@]}"; do
        if [[ -n "$c" && -x "$c" ]]; then
            NINJA="$c"
            break
        fi
    done
    if [[ -z "${NINJA:-}" ]]; then
        echo "  [WARN] Ninja not found, falling back to default make" >&2
        USE_NINJA=0
    fi
fi

# ── Banner ────────────────────────────────────────────────────────────────────
echo -e "\033[0;36mLaserApp Linux Build Script\033[0m"
echo -e "\033[0;36m============================\n\033[0m"

# ── Prerequisites check ───────────────────────────────────────────────────────
echo "Checking prerequisites..."
MISSING=()
[[ -z "${CMAKE:-}" ]]     && MISSING+=("cmake        -- install via Qt Installer or: sudo apt install cmake")
[[ -z "${QT_PREFIX:-}" ]] && MISSING+=("Qt6 gcc_64   -- install via Qt Online Installer (https://www.qt.io/download-open-source)")

if [[ ${#MISSING[@]} -gt 0 ]]; then
    echo -e "\033[0;31mERROR: Missing required tools:\033[0m" >&2
    for m in "${MISSING[@]}"; do echo "  - $m" >&2; done
    exit 1
fi

echo -e "  \033[0;32m[OK] cmake   : $CMAKE\033[0m"
echo -e "  \033[0;32m[OK] Qt6     : $QT_PREFIX\033[0m"
[[ $USE_NINJA -eq 1 ]] && echo -e "  \033[0;32m[OK] ninja   : $NINJA\033[0m"

# ── Clean ─────────────────────────────────────────────────────────────────────
if [[ $CLEAN -eq 1 && -d "$BUILD_DIR" ]]; then
    echo -e "\nCleaning $BUILD_DIR..."
    rm -rf "$BUILD_DIR"
fi
mkdir -p "$BUILD_DIR"

# ── CMake configure ───────────────────────────────────────────────────────────
echo -e "\nConfiguring CMake..."

CMAKE_ARGS=(
    "-DCMAKE_PREFIX_PATH=$QT_PREFIX"
    "-DCMAKE_BUILD_TYPE=$CONFIG"
    "-S" "$SCRIPT_DIR"
    "-B" "$BUILD_DIR"
)

if [[ $USE_NINJA -eq 1 ]]; then
    CMAKE_ARGS+=("-G" "Ninja" "-DCMAKE_MAKE_PROGRAM=$NINJA")
fi

[[ $VERBOSE -eq 1 ]] && CMAKE_ARGS+=("--debug-output")

"$CMAKE" "${CMAKE_ARGS[@]}"

# ── Build ─────────────────────────────────────────────────────────────────────
echo -e "\nBuilding (config: $CONFIG)..."

BUILD_ARGS=(--build "$BUILD_DIR" --config "$CONFIG")
[[ $VERBOSE -eq 1 ]] && BUILD_ARGS+=(--verbose)

"$CMAKE" "${BUILD_ARGS[@]}"

echo -e "\n\033[0;32m✓ Build completed successfully!\033[0m"
echo -e "\033[0;36mBuild artifacts: $BUILD_DIR\033[0m"

EXE=$(find "$BUILD_DIR" -name "LaserApp" -type f 2>/dev/null | head -1 || true)
if [[ -n "$EXE" ]]; then
    echo -e "\033[0;32mExecutable: $EXE\033[0m"
    echo -e "\nRun with:"
    echo "  \"$EXE\""
fi
