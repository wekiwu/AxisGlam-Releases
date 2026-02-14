# Android Porting Notes

This document captures the initial Android scaffolding and known gaps.

## Status
- Android packaging scaffolded via CMake and android/AndroidManifest.xml.
- ONNX Runtime is disabled automatically on Android builds.
- Sleep inhibition is a stub on Android (no WakeLock yet).
- USB-serial JNI bridge targets usb-serial-for-android.
- **GRBL controller now supports Android USB serial via transport abstraction.**
- USB device filter XML configured for common laser controller chipsets.

## Prerequisites
- Qt 6.x with Android kits installed.
- Android SDK + NDK (r23 or newer recommended).
- CMake configured for Android toolchain.

## Build Sketch
1. Configure CMake with the Qt Android toolchain.
2. Build the target: LaserApp.
3. Use Qt deploy tools (androiddeployqt) to generate APK.

## Known Gaps
- USB-HID / Bulk transport for K40/Moshi/Newly/Galvo controllers not yet implemented.
- Smoothie controller needs refactoring to use transport abstraction (currently uses direct QSerialPort pointers).
- Crash dump handling is Windows-only.
- Licensing device fingerprint is Windows-biased.
- 3D OpenGL widgets need on-device validation.
- WakeLock support not yet implemented in SleepGuard.

## Next Steps
- Add JNI bridge for USB Host and a USB-serial library.
- Add Android WakeLock support for SleepGuard.
- Audit storage paths and scoped storage behavior.
