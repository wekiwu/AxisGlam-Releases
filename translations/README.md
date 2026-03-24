# AxisGlam Translations

This directory contains Qt Linguist translation source files (`.ts`) and compiled
translation binaries (`.qm`) for the AxisGlam app.

## Structure

```
translations/
  axisglam_en.ts      — English (US) base/source language (no .qm needed)
  axisglam_de.ts      — German (create when ready)
  axisglam_fr.ts      — French (create when ready)
  axisglam_zh_CN.ts   — Simplified Chinese (create when ready)
  axisglam_ja.ts      — Japanese (create when ready)
  ...
```

## Adding a new language

1. Copy `axisglam_en.ts` → `axisglam_<locale>.ts`  (e.g. `axisglam_de.ts`)
2. Open the `.ts` file in **Qt Linguist** and translate all strings.
3. In Qt Linguist: **File → Release** (or run `lrelease axisglam_de.ts`) to produce `axisglam_de.qm`.
4. Place `axisglam_de.qm` next to the executable under a `translations/` subdirectory, **or** embed it in Qt resources.

## Updating source strings

When new strings are added to the app source code (via `tr("...")` calls), run:

```sh
lupdate . -ts translations/axisglam_en.ts
```

This scans all `.cpp`/`.h` source files and adds new/obsolete entries to the `.ts` file.

## Runtime

At startup (`main_new.cpp`) the app:
1. Reads `ui/language` from `QSettings("AxisGlam","AxisGlam")` — or falls back to the system locale.
2. Loads `qt_<locale>.qm` from Qt's built-in translations directory (for Qt dialog strings).
3. Loads `axisglam_<locale>.qm` from `<exe dir>/translations/` or `:/translations/` (Qt resource).

Users can change the language via **Preferences → Language** (future UI).
