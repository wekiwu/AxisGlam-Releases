# Android Build Instructions

## Prerequisites
1. Qt 6.x for Android (arm64-v8a recommended)
2. Android SDK (API 28+) and NDK (r23+)
3. Java JDK 11 or newer
4. Android build tools and platform-tools

## Build Steps

### 1. Configure Qt Creator for Android
- Open Qt Creator
- Go to Tools → Options → Devices → Android
- Set paths for:
  - Android SDK location
  - Android NDK location  
  - JDK location

### 2. Configure the Project
```bash
# From Qt Creator, open CMakeLists.txt and select Android kit
# Or from command line:
cmake -S . -B build-android \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DQt6_DIR=/path/to/Qt/6.x/android_arm64_v8a/lib/cmake/Qt6
```

### 3. Build
```bash
cmake --build build-android --config Release
```

### 4. Package APK
Qt Creator will automatically run `androiddeployqt` to create the APK.

Or manually:
```bash
$QTDIR/bin/androiddeployqt \
  --input build-android/android-LaserApp-deployment-settings.json \
  --output build-android/android-build \
  --android-platform android-28 \
  --gradle
```

### 5. Install on Device
```bash
adb install build-android/android-build/build/outputs/apk/debug/android-build-debug.apk
```

## Known Issues
- **USB permissions**: App will prompt for USB device access when a laser controller is plugged in
- **Storage permissions**: May need manual grant for file operations on Android 11+
- **3D preview performance**: May need tuning on lower-end devices

## Testing Checklist
- [ ] App launches without crashes
- [ ] USB device enumeration works
- [ ] Connection to GRBL laser controller succeeds
- [ ] Canvas rendering performance is acceptable
- [ ] File open/save works (check scoped storage behavior)
- [ ] Network connectivity (Wi-Fi controllers) works

## Troubleshooting

### Build fails with "usb-serial-for-android not found"
Ensure build.gradle has proper Maven repository access. Check network connectivity.

### App crashes on startup
Check logcat output:
```bash
adb logcat | grep LaserApp
```

### USB device not detected
1. Enable USB debugging on Android device
2. Connect laser controller via USB-OTG cable
3. Grant USB permission when prompted
4. Check Logcat for permission/device errors

### Qt modules missing
Ensure all required Qt modules are installed for Android:
- Qt6::Core, Gui, Widgets, Svg, SvgWidgets, Network, OpenGLWidgets, Charts
