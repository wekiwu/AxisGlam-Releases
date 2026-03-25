#!/usr/bin/env bash
# Build LaserApp for iOS using Qt6 + Xcode (must run on macOS).
#
# Usage:
#   ./build_ios.sh [options]
#
# Options:
#   --clean              Remove build directory before configuring
#   --config <cfg>       CMake build type: Debug or Release (default: Release)
#   --verbose            Pass --verbose to cmake --build
#   --simulator          Build for iOS Simulator instead of physical device
#   --sdk <sdk>          Override iOS SDK (e.g. iphoneos17.0). Default: latest.
#   --team <id>          Apple Developer Team ID for code signing
#                        (can also be set via APPLE_TEAM_ID env var)
#   --bundle-id <id>     App bundle identifier
#                        (default: com.wekiwu.axisglam)
#   --archive            Create .xcarchive + unsigned .ipa after build
#
# Environment overrides:
#   QT_IOS_PREFIX        Path to Qt6 ios prefix    (overrides auto-detection)
#   QT_HOST_PREFIX       Path to Qt6 macos prefix  (required for host tools)
#   CMAKE                Path to cmake binary       (overrides auto-detection)
#   APPLE_TEAM_ID        Apple Developer Team ID
#
# Requirements:
#   - macOS 13+ with Xcode 14+  (xcode-select --install)
#   - Qt 6.x for iOS — install via Qt Online Installer
#     * Must also install the Qt for macOS kit (needed for host tools like moc/uic)
#   - Apple Developer account for device builds (free account = simulator only)
#
# First-time setup:
#   1. Install Qt Online Installer → select "Qt 6.x.x > iOS"
#      and "Qt 6.x.x > macOS" (host tools)
#   2. In Xcode: Preferences > Accounts > add your Apple ID
#   3. Find your Team ID at: https://developer.apple.com/account/
#   4. Run: ./build_ios.sh --team <YOUR_TEAM_ID> --config Release
#
# Example:
#   ./build_ios.sh --clean --config Release --team ABCDE12345
#   ./build_ios.sh --simulator --config Debug

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
QT_VERSION="6.10.2"

# ── Defaults ──────────────────────────────────────────────────────────────────
CONFIG="Release"
CLEAN=0
VERBOSE=0
SIMULATOR=0
SDK=""
TEAM="${APPLE_TEAM_ID:-}"
BUNDLE_ID="com.wekiwu.axisglam"
ARCHIVE=0

# ── Argument parsing ──────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case "$1" in
        --clean)         CLEAN=1 ;;
        --config)        CONFIG="$2"; shift ;;
        --verbose)       VERBOSE=1 ;;
        --simulator)     SIMULATOR=1 ;;
        --sdk)           SDK="$2"; shift ;;
        --team)          TEAM="$2"; shift ;;
        --bundle-id)     BUNDLE_ID="$2"; shift ;;
        --archive)       ARCHIVE=1 ;;
        -h|--help)
            sed -n '2,/^set -/p' "$0" | grep '^#' | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
    shift
done

# ── Directories ───────────────────────────────────────────────────────────────
if [[ $SIMULATOR -eq 1 ]]; then
    BUILD_DIR="$SCRIPT_DIR/build-ios-simulator"
    SDK_FLAG="iphonesimulator"
    ARCH_FLAG="x86_64"
    # On Apple Silicon Macs, simulator uses arm64
    [[ "$(uname -m)" == "arm64" ]] && ARCH_FLAG="arm64"
else
    BUILD_DIR="$SCRIPT_DIR/build-ios-device"
    SDK_FLAG="iphoneos"
    ARCH_FLAG="arm64"
fi

# ── Qt detection ──────────────────────────────────────────────────────────────
if [[ -z "${QT_IOS_PREFIX:-}" ]]; then
    QT_IOS_CANDIDATES=(
        "$HOME/Qt/$QT_VERSION/ios"
    )
    for c in "${QT_IOS_CANDIDATES[@]}"; do
        if [[ -d "$c/lib/cmake/Qt6" ]]; then
            QT_IOS_PREFIX="$c"
            break
        fi
    done
fi

if [[ -z "${QT_HOST_PREFIX:-}" ]]; then
    QT_HOST_CANDIDATES=(
        "$HOME/Qt/$QT_VERSION/macos"
        "/opt/homebrew/opt/qt@6"
        "/usr/local/opt/qt@6"
    )
    for c in "${QT_HOST_CANDIDATES[@]}"; do
        if [[ -d "$c/lib/cmake/Qt6" ]]; then
            QT_HOST_PREFIX="$c"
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

# ── Banner ────────────────────────────────────────────────────────────────────
TARGET_LABEL="iOS Device"
[[ $SIMULATOR -eq 1 ]] && TARGET_LABEL="iOS Simulator"

echo -e "\033[0;36mLaserApp iOS Build Script\033[0m"
echo -e "\033[0;36m==========================\033[0m"
echo -e "\033[0;36mTarget: $TARGET_LABEL ($ARCH_FLAG)\n\033[0m"

# ── Prerequisites check ───────────────────────────────────────────────────────
echo "Checking prerequisites..."
MISSING=()

[[ "$(uname)" != "Darwin" ]]     && MISSING+=("macOS required — iOS builds must run on macOS")
[[ -z "${CMAKE:-}" ]]             && MISSING+=("cmake — install via Qt Installer or: brew install cmake")
[[ -z "${QT_IOS_PREFIX:-}" ]]     && MISSING+=("Qt6 for iOS — install via Qt Online Installer, select 'Qt $QT_VERSION > iOS'")
[[ -z "${QT_HOST_PREFIX:-}" ]]    && MISSING+=("Qt6 for macOS (host tools) — install via Qt Online Installer, select 'Qt $QT_VERSION > macOS'")
command -v xcodebuild &>/dev/null || MISSING+=("Xcode — install from App Store, then: xcode-select --install")

if [[ ${#MISSING[@]} -gt 0 ]]; then
    echo -e "\033[0;31mERROR: Missing required tools:\033[0m" >&2
    for m in "${MISSING[@]}"; do echo "  - $m" >&2; done
    exit 1
fi

if [[ $SIMULATOR -eq 0 && -z "$TEAM" ]]; then
    echo -e "\033[0;33m  [WARN] No --team ID provided. Device builds require a Team ID for code signing.\033[0m"
    echo -e "\033[0;33m         Use --simulator for unsigned simulator builds, or pass --team <TEAM_ID>.\033[0m"
fi

echo -e "  \033[0;32m[OK] cmake          : $CMAKE\033[0m"
echo -e "  \033[0;32m[OK] Qt6 iOS        : $QT_IOS_PREFIX\033[0m"
echo -e "  \033[0;32m[OK] Qt6 host tools : $QT_HOST_PREFIX\033[0m"
[[ -n "$TEAM" ]] && echo -e "  \033[0;32m[OK] Team ID        : $TEAM\033[0m"

# ── Resolve iOS SDK path ──────────────────────────────────────────────────────
if [[ -z "$SDK" ]]; then
    SDK="$(xcrun --sdk $SDK_FLAG --show-sdk-path)"
fi
echo -e "  \033[0;32m[OK] iOS SDK        : $SDK\033[0m"

# ── Clean ─────────────────────────────────────────────────────────────────────
if [[ $CLEAN -eq 1 && -d "$BUILD_DIR" ]]; then
    echo -e "\nCleaning $BUILD_DIR..."
    rm -rf "$BUILD_DIR"
fi
mkdir -p "$BUILD_DIR"

# ── CMake configure ───────────────────────────────────────────────────────────
echo -e "\nConfiguring CMake for iOS..."

CMAKE_ARGS=(
    # iOS cross-compilation
    "-DCMAKE_SYSTEM_NAME=iOS"
    "-DCMAKE_OSX_ARCHITECTURES=$ARCH_FLAG"
    "-DCMAKE_OSX_SYSROOT=$SDK"

    # Qt
    "-DCMAKE_PREFIX_PATH=$QT_IOS_PREFIX"
    "-DQT_HOST_PATH=$QT_HOST_PREFIX"
    "-DQT_HOST_PATH_CMAKE_DIR=$QT_HOST_PREFIX/lib/cmake"

    # Build type
    "-DCMAKE_BUILD_TYPE=$CONFIG"

    # Xcode generator is required for iOS
    "-G" "Xcode"

    "-S" "$SCRIPT_DIR"
    "-B" "$BUILD_DIR"
)

# iOS simulator flag
[[ $SIMULATOR -eq 1 ]] && CMAKE_ARGS+=("-DCMAKE_XCODE_ATTRIBUTE_SDKROOT=iphonesimulator")

# Code signing
if [[ -n "$TEAM" ]]; then
    CMAKE_ARGS+=(
        "-DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM=$TEAM"
        "-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic"
        "-DCMAKE_XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER=$BUNDLE_ID"
    )
else
    CMAKE_ARGS+=(
        "-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY="
        "-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED=NO"
        "-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO"
    )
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

# ── Locate .app bundle ────────────────────────────────────────────────────────
APP=$(find "$BUILD_DIR" -name "LaserApp.app" -type d 2>/dev/null | head -1 || true)
[[ -n "$APP" ]] && echo -e "\033[0;32mApp bundle: $APP\033[0m"

# ── Simulator launch hint ─────────────────────────────────────────────────────
if [[ $SIMULATOR -eq 1 && -n "$APP" ]]; then
    echo -e "\nTo install and launch on a booted simulator:"
    echo "  xcrun simctl install booted \"$APP\""
    echo "  xcrun simctl launch booted $BUNDLE_ID"
fi

# ── Archive + IPA (device only) ──────────────────────────────────────────────
if [[ $ARCHIVE -eq 1 && $SIMULATOR -eq 0 ]]; then
    ARCHIVE_PATH="$BUILD_DIR/AxisGlam.xcarchive"
    IPA_DIR="$BUILD_DIR/ipa"

    echo -e "\nArchiving..."
    xcodebuild archive \
        -project "$BUILD_DIR/LaserApp.xcodeproj" \
        -scheme LaserApp \
        -configuration "$CONFIG" \
        -archivePath "$ARCHIVE_PATH" \
        CODE_SIGN_IDENTITY="" \
        CODE_SIGNING_REQUIRED=NO

    echo -e "\nExporting unsigned IPA..."
    mkdir -p "$IPA_DIR"

    # Export options plist for ad-hoc / developer distribution
    EXPORT_PLIST="$BUILD_DIR/ExportOptions.plist"
    cat > "$EXPORT_PLIST" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>method</key>
    <string>development</string>
    <key>teamID</key>
    <string>${TEAM:-}</string>
    <key>signingStyle</key>
    <string>automatic</string>
    <key>stripSwiftSymbols</key>
    <true/>
    <key>compileBitcode</key>
    <false/>
</dict>
</plist>
PLIST

    xcodebuild -exportArchive \
        -archivePath "$ARCHIVE_PATH" \
        -exportPath "$IPA_DIR" \
        -exportOptionsPlist "$EXPORT_PLIST"

    IPA=$(find "$IPA_DIR" -name "*.ipa" | head -1 || true)
    if [[ -n "$IPA" ]]; then
        # Copy to repo root alongside the Android APK
        cp "$IPA" "$SCRIPT_DIR/AxisGlam-ios-arm64.ipa"
        echo -e "\033[0;32m[OK] IPA: $SCRIPT_DIR/AxisGlam-ios-arm64.ipa\033[0m"
    fi
fi
