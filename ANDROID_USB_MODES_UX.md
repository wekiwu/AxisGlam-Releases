# Android USB Modes UX and Capability Detection

This document defines the exact Android UX flow for dual USB modes and the capability gates used by the app.

## Goals

- Support two Android machine-delivery modes:
  - Live Serial: stream commands/G-code directly.
  - Offline Upload: export/share a job file for transfer to machine storage or companion app.
- Automatically show only valid send options for the active machine.

## Capability API

MainWindow exposes:

- `supportsLiveSerial()`
- `supportsOfflineUpload()`

Android USB bridge exposes:

- `AndroidUsbSerialBridge::supportsSerial(deviceId)`
- `AndroidUsbSerialBridge::supportsMassStorage(deviceId)`
- `AndroidUsbSerialBridge::saveAndShareFile(suggestedName, data)`

## Detection Logic

1. Resolve active machine profile (`ProfilesManager::activeMachineName()`).
2. Read `extras.machineType` (lowercased) and optional override `extras.supportsOfflineUpload`.
3. Evaluate:

- `supportsLiveSerial()`
  - True when machine looks serial-family (`grbl*`, `smoothie`) and:
    - Android: at least one attached USB device probes as serial OR already connected.
    - Desktop: true for that family.

- `supportsOfflineUpload()`
  - True when:
    - profile override `supportsOfflineUpload=true`, or
    - machine type is upload-oriented (`ruida_dsp`, `k40`, `moshiboard`, `newly_draw`, `galvo_ezcad`), or
    - Android mass-storage USB device detected.

## Process Job Send Menu UX

The send menu auto-refreshes on open and sets visibility/default action based on capabilities:

- Wi-Fi machine (`SendMethod::XtoolWifi`):
  - Show Wi-Fi send + Wi-Fi start mode actions.
  - Default button action: Wi-Fi send.
- Live Serial available:
  - Show `Send` and `Queue to GRBL`.
  - Default button action: `Send`.
- Android Offline Upload available but no live serial:
  - Show `Upload to USB/External Device...`.
  - Default button action: Upload.
- Neither available:
  - Default to `Save G-code...` (export-only fallback).

## Offline Upload UX Flow (Android)

1. User opens Process Job.
2. User taps `Upload to USB/External Device...`.
3. App validates active G-code is present.
4. App generates filename: `<project>-YYYYMMDD-HHMMSS.gcode`.
5. App writes file to Android Downloads (`MediaStore.Downloads`).
6. App launches Android share chooser with the saved file URI.
7. User picks Files/USB/companion app target.

## User-facing Messaging

- If live serial is unavailable and user tries live send:
  - Prompt to use offline upload when available.
- If offline preparation fails:
  - Show explicit Android upload failure message.

## Notes

- This flow is Android-specific for USB dual mode.
- iOS should continue preferring network workflows for machine delivery.
