#!/usr/bin/env bash
# Build LaserApp for macOS using Qt6.
#
# Usage:
#   ./build_macos.sh [options]
#
# Options:
#   --clean          Remove build directory before configuring
#   --config <cfg>   CMake build type: Debug or Release (default: Release)
#   --verbose        Pass --verbose to cmake --build
#   --arch <arch>    Target architecture: arm64, x86_64, or universal
#                    (default: native — matches current machine)
#   --no-ninja       Use Xcode generator instead of Ninja
#
# Environment overrides:
#   QT_PREFIX        Path to Qt6 macos prefix   (overrides auto-detection)
#   CMAKE            Path to cmake binary        (overrides auto-detection)
#   NINJA            Path to ninja binary        (overrides auto-detection)
#
# Requirements:
#   - macOS 12+ (Monterey or later recommended)
#   - Xcode 14+ with Command Line Tools  (xcode-select --install)
#   - Qt 6.x for macOS — install via Qt Online Installer
#   - CMake 3.21+
#
# Example:
#   ./build_macos.sh --clean --config Release
#   ./build_macos.sh --arch universal --no-ninja

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build-macos"
QT_VERSION="6.10.2"

# ── Defaults ──────────────────────────────────────────────────────────────────
CONFIG="Release"
CLEAN=0
VERBOSE=0
USE_NINJA=1
ARCH=""          # empty = native

# ── Argument parsing ──────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case "$1" in
        --clean)         CLEAN=1 ;;
        --config)        CONFIG="$2"; shift ;;
        --verbose)       VERBOSE=1 ;;
        --arch)          ARCH="$2"; shift ;;
        --no-ninja)      USE_NINJA=0 ;;
        -h|--help)
            sed -n '2,/^set -/p' "$0" | grep '^#' | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
    shift
done

# Universal binary needs a separate build dir per arch then lipo
if [[ "$ARCH" == "universal" ]]; then
    BUILD_DIR="$SCRIPT_DIR/build-macos-universal"
fi

# ── Qt detection ──────────────────────────────────────────────────────────────
if [[ -z "${QT_PREFIX:-}" ]]; then
    QT_CANDIDATES=(
        "$HOME/Qt/$QT_VERSION/macos"
        "/opt/homebrew/opt/qt@6"
        "/usr/local/opt/qt@6"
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
        "$HOME/Qt/Tools/CMake/CMake.app/Contents/bin/cmake"
        "/Applications/CMake.app/Contents/bin/cmake"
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
        "$(command -v ninja 2>/dev/null || true)"
        "/opt/homebrew/bin/ninja"
    )
    for c in "${NINJA_CANDIDATES[@]}"; do
        if [[ -n "$c" && -x "$c" ]]; then
            NINJA="$c"
            break
        fi
    done
    if [[ -z "${NINJA:-}" ]]; then
        echo "  [WARN] Ninja not found, falling back to Xcode generator" >&2
        USE_NINJA=0
    fi
fi

# ── Banner ────────────────────────────────────────────────────────────────────
echo -e "\033[0;36mLaserApp macOS Build Script\033[0m"
echo -e "\033[0;36m============================\n\033[0m"

# ── Prerequisites check ───────────────────────────────────────────────────────
echo "Checking prerequisites..."
MISSING=()
[[ -z "${CMAKE:-}" ]]     && MISSING+=("cmake      -- install via Qt Installer or: brew install cmake")
[[ -z "${QT_PREFIX:-}" ]] && MISSING+=("Qt6 macos  -- install via Qt Online Installer (https://www.qt.io/download-open-source)")
command -v xcode-select &>/dev/null || MISSING+=("Xcode Command Line Tools -- run: xcode-select --install")

if [[ ${#MISSING[@]} -gt 0 ]]; then
    echo -e "\033[0;31mERROR: Missing required tools:\033[0m" >&2
    for m in "${MISSING[@]}"; do echo "  - $m" >&2; done
    exit 1
fi

NATIVE_ARCH="$(uname -m)"
echo -e "  \033[0;32m[OK] cmake      : $CMAKE\033[0m"
echo -e "  \033[0;32m[OK] Qt6        : $QT_PREFIX\033[0m"
echo -e "  \033[0;32m[OK] host arch  : $NATIVE_ARCH\033[0m"
[[ $USE_NINJA -eq 1 ]] && echo -e "  \033[0;32m[OK] ninja      : $NINJA\033[0m"

# ── Universal binary helper ───────────────────────────────────────────────────
# For a proper universal binary we configure and build arm64 + x86_64 separately,
# then lipo the resulting LaserApp binaries together.
if [[ "$ARCH" == "universal" ]]; then
    echo -e "\n\033[0;33mUniversal binary: building arm64 + x86_64 then lipo-ing.\033[0m"

    for SLICE_ARCH in arm64 x86_64; do
        SLICE_BUILD="$SCRIPT_DIR/build-macos-$SLICE_ARCH"

        if [[ $CLEAN -eq 1 && -d "$SLICE_BUILD" ]]; then
            rm -rf "$SLICE_BUILD"
        fi
        mkdir -p "$SLICE_BUILD"

        echo -e "\n-- Configuring for $SLICE_ARCH --"
        SLICE_ARGS=(
            "-DCMAKE_PREFIX_PATH=$QT_PREFIX"
            "-DCMAKE_BUILD_TYPE=$CONFIG"
            "-DCMAKE_OSX_ARCHITECTURES=$SLICE_ARCH"
            "-S" "$SCRIPT_DIR"
            "-B" "$SLICE_BUILD"
        )
        if [[ $USE_NINJA -eq 1 ]]; then
            SLICE_ARGS+=("-G" "Ninja" "-DCMAKE_MAKE_PROGRAM=$NINJA")
        fi
        "$CMAKE" "${SLICE_ARGS[@]}"
        "$CMAKE" --build "$SLICE_BUILD" --config "$CONFIG"
    done

    APP_ARM64=$(find "$SCRIPT_DIR/build-macos-arm64" -name "LaserApp" -type f 2>/dev/null | head -1 || true)
    APP_X8664=$(find "$SCRIPT_DIR/build-macos-x86_64" -name "LaserApp" -type f 2>/dev/null | head -1 || true)

    if [[ -z "$APP_ARM64" || -z "$APP_X8664" ]]; then
        echo -e "\033[0;31mERROR: Could not locate LaserApp binaries for lipo.\033[0m" >&2
        exit 1
    fi

    mkdir -p "$BUILD_DIR"
    UNIVERSAL_OUT="$BUILD_DIR/LaserApp"
    lipo -create "$APP_ARM64" "$APP_X8664" -output "$UNIVERSAL_OUT"
    echo -e "\n\033[0;32m✓ Universal binary created: $UNIVERSAL_OUT\033[0m"
    lipo -info "$UNIVERSAL_OUT"
    exit 0
fi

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

if [[ -n "$ARCH" ]]; then
    CMAKE_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=$ARCH")
fi

if [[ $USE_NINJA -eq 1 ]]; then
    CMAKE_ARGS+=("-G" "Ninja" "-DCMAKE_MAKE_PROGRAM=$NINJA")
else
    CMAKE_ARGS+=("-G" "Xcode")
fi

[[ $VERBOSE -eq 1 ]] && CMAKE_ARGS+=("--debug-output")

"$CMAKE" "${CMAKE_ARGS[@]}"

# ── Build ─────────────────────────────────────────────────────────────────────
echo -e "\nBuilding (config: $CONFIG)..."

BUILD_ARGS=(--build "$BUILD_DIR" --config "$CONFIG")
[[ $VERBOSE -eq 1 ]] && BUILD_ARGS+=(--verbose)

"$CMAKE" "${BUILD_ARGS[@]}"

# ── App bundle ────────────────────────────────────────────────────────────────
APP=$(find "$BUILD_DIR" -name "LaserApp.app" -type d 2>/dev/null | head -1 || true)
EXE=$(find "$BUILD_DIR" -name "LaserApp" -not -path "*.app/*" -type f 2>/dev/null | head -1 || true)

echo -e "\n\033[0;32m✓ Build completed successfully!\033[0m"
echo -e "\033[0;36mBuild artifacts: $BUILD_DIR\033[0m"

if [[ -n "$APP" ]]; then
    echo -e "\033[0;32mApp bundle: $APP\033[0m"
    echo -e "\nTo run:"
    echo "  open \"$APP\""
    echo -e "\nTo deploy (bundle Qt frameworks):"
    echo "  \$(dirname \$($CMAKE --variable=QT_INSTALL_BINS))/macdeployqt \"$APP\""
elif [[ -n "$EXE" ]]; then
    echo -e "\033[0;32mExecutable: $EXE\033[0m"
fi
