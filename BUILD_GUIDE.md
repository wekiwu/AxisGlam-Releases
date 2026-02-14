# LaserApp Build Guide

This project supports building for both **Windows Desktop** and **Android**.

## Desktop Build (Windows)

### Prerequisites
1. **Qt 6.10.2 for MSVC 2022**
   - Download [Qt Installer](https://www.qt.io/download-open-source)
   - Install Qt 6.10.2 → MSVC 2022 64-bit

2. **CMake 3.21+** (comes with Qt Installer under "Developer and Designer Tools")

3. **Visual Studio 2022** or just MSVC Build Tools

### Build Desktop

```powershell
# Simple build
.\build_desktop.ps1

# Clean build (remove previous artifacts)
.\build_desktop.ps1 -Clean

# Release build (default is already Release)
.\build_desktop.ps1 -Config Release

# Debug build
.\build_desktop.ps1 -Config Debug

# Using Ninja instead of Visual Studio
.\build_desktop.ps1 -UseNinja
```

The executable will be created in `build-desktop/` directory.

### Troubleshooting Desktop Build

**CMake error: "Could not find Qt6"**
- Verify Qt is installed at `C:/Qt/6.10.2/msvc2022_64`
- If installed elsewhere, manually set `-DCMAKE_PREFIX_PATH=<your-qt-path>`

**Compiler errors about missing headers**
- Make sure you installed the full MSVC 2022 toolset with C++ support
- Alternatively, install Visual Studio 2022 Community Edition

---

## Android Build

### Prerequisites

1. **Qt 6.10.2 for Android (arm64-v8a)**
   - Download [Qt Installer](https://www.qt.io/download-open-source)
   - Install Qt 6.10.2 → Android → Android arm64-v8a (pick API 28+)

2. **Android SDK** (API 28 or higher)
   - Comes with Qt Installer under "Android" category, or
   - Download separately from [Android Studio](https://developer.android.com/studio)
   - Install at `C:/Android/sdk`

3. **Android NDK r26c**
   - Install from [Android Studio](https://developer.android.com/studio) SDK Manager, or
   - Download from [NDK releases](https://developer.android.com/ndk/downloads)
   - Install at `C:/Android/android-ndk-r26c`

4. **CMake 3.21+** and **Ninja**
   - Included in Qt Installer under "Developer and Designer Tools"

### Build Android

```powershell
# Build Android APK (Release by default)
.\build_android.ps1

# Clean build
.\build_android.ps1 -Clean

# Debug build
.\build_android.ps1 -Config Debug

# Verbose output (shows all CMake details)
.\build_android.ps1 -Verbose
```

The build output will be in `build-android/` directory. You'll then use `androiddeployqt` to package the APK.

### Troubleshooting Android Build

**CMake error: "Qt6 for Android not found"**
- Verify Qt6 for Android is installed at:
  ```
  C:/Qt/6.10.2/android_arm64_v8a/lib/cmake/Qt6/Qt6Config.cmake
  ```
- If installed elsewhere, edit `build_android.ps1` and update `$QT_DIR`

**Error: "Android NDK not found"**
- Verify NDK is at `C:/Android/android-ndk-r26c`
- Or edit `build_android.ps1` and update `$ANDROID_NDK`

**Build fails with linker errors**
- Make sure you selected **arm64-v8a architecture only** (that's what Qt6 is built for)
- Other architectures like armeabi-v7a or x86_64 are not supported with the current Qt setup

---

## VS Code / IDE Support

When you open this project in VS Code:

1. **Desktop build is assumed by default** (no special config needed)
2. **CMake extension** will auto-detect your Qt installation
3. **IntelliSense** should work for Qt libraries after first CMake configure

If you see CMake errors in VS Code:
- Use the **CMake: Configure** command
- Or rebuild: **CMake: Build** → Select target → **LaserApp**

---

## File Structure

```
LaserApp/
├── build_desktop.ps1          # ← Use this for Windows desktop build
├── build_android.ps1          # ← Use this for Android build  
├── CMakeLists.txt             # Main build configuration
├── android/                   # Android-specific resources
├── src/                       # Platform-independent source code
├── main.cpp                   # Application entry point
└── resources/                 # Shared resources (icons, materials, etc.)
```

---

## Build Variables

### For Desktop

| Variable | Default | Description |
|----------|---------|-------------|
| `CMAKE_BUILD_TYPE` | Release | Debug or Release |
| `CMAKE_PREFIX_PATH` | Auto-detected | Qt6 installation path |
| `LASERAPP_USE_ZINT` | ON | Enable barcode support |
| `LASERAPP_USE_ONNXRUNTIME` | ON | Enable AI features (Windows only) |

### For Android

| Variable | Default | Description |
|----------|---------|-------------|
| `CMAKE_ANDROID_ARCH_ABI` | arm64-v8a | Must be arm64-v8a |
| `CMAKE_ANDROID_PLATFORM` | android-33 | Android API level |
| `CMAKE_TOOLCHAIN_FILE` | Required | Mobile SDK toolchain |
| `LASERAPP_USE_ZINT` | OFF | Disabled on Android |
| `LASERAPP_USE_ONNXRUNTIME` | OFF | Disabled on Android |

---

## Next Steps

### After Desktop Build
The executable is at `build-desktop/LaserApp.exe`. Just run it!

### After Android Build
1. Use Qt Creator's Android Deployment Tool, or
2. Run `androiddeployqt` manually:
   ```powershell
   androiddeployqt `
     --input build-android/android-LaserApp-deployment-settings.json `
     --output build-android/android-build `
     --android-platform android-33 `
     --gradle
   ```
3. Deploy the APK to your device via `adb install build-android/android-build/build/outputs/apk/debug/android-LaserApp-debug.apk`

---

## Common Issues

### "cmake: command not found"
The scripts assume CMake is at `C:/Qt/Tools/CMake_64/bin/cmake.exe`. Update the scripts if it's somewhere else.

### Qt6 detection fails
Clear your CMake cache: `rm -r build-desktop/CMakeCache.txt`

### Android serial port not connecting
Android requires USB OTG support. Make sure your device/machine supports it and OTG is enabled.

---

Need help? Check the error messages in the build log files:
- `build-desktop/CMakeOutput.txt` for desktop builds
- `build-android/CMakeOutput.txt` for Android builds
