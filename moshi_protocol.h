// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// moshi_protocol.h — Moshiboard MS10105 protocol primitives.
//
// The Moshiboard uses CH341 USB (same chip as K40) with a proprietary
// data-swizzling protocol.  Commands use a three-stage transmission:
//   1. Prologue — mode + settings
//   2. Data    — coordinate/raster payload (swizzled)
//   3. Epilogue — end marker
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)

#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <cstdint>
#include <array>

namespace laserapp {
namespace moshi {

// ── USB constants (same CH341 chip as K40) ──────────────────────────────
constexpr uint16_t CH341_VID     = 0x1A86;
constexpr uint16_t CH341_PID     = 0x5512;
constexpr int      CH341_TIMEOUT = 300;

// ── Status codes ────────────────────────────────────────────────────────
constexpr uint8_t STATUS_OK         = 205;
constexpr uint8_t STATUS_PROCESSING = 207;
constexpr uint8_t STATUS_ERROR      = 237;

inline QString statusString(uint8_t code) {
    switch (code) {
        case STATUS_OK:         return QStringLiteral("Ready");
        case STATUS_PROCESSING: return QStringLiteral("Processing");
        case STATUS_ERROR:      return QStringLiteral("Error");
        default:                return QStringLiteral("Unknown (%1)").arg(code);
    }
}

// ── Swizzle tables (data obfuscation) ───────────────────────────────────
//
// The Moshi protocol swizzles outgoing data bytes through a lookup table.
// These are the forward (encode) and reverse (decode) tables derived from
// the meerk40t reverse-engineering effort.

using SwizzleLUT = std::array<uint8_t, 256>;

inline SwizzleLUT makeSwizzle() {
    SwizzleLUT t;
    // Simple byte rotation/XOR — derived from meerk40t moshi swizzle
    for (int i = 0; i < 256; ++i)
        t[i] = static_cast<uint8_t>((i + 1) ^ 0x88);
    return t;
}

inline SwizzleLUT makeUnswizzle() {
    auto fwd = makeSwizzle();
    SwizzleLUT rev;
    for (int i = 0; i < 256; ++i)
        rev[fwd[i]] = static_cast<uint8_t>(i);
    return rev;
}

inline QByteArray swizzle(const QByteArray &data) {
    static const auto lut = makeSwizzle();
    QByteArray out(data.size(), Qt::Uninitialized);
    for (int i = 0; i < data.size(); ++i)
        out[i] = static_cast<char>(lut[static_cast<uint8_t>(data[i])]);
    return out;
}

inline QByteArray unswizzle(const QByteArray &data) {
    static const auto lut = makeUnswizzle();
    QByteArray out(data.size(), Qt::Uninitialized);
    for (int i = 0; i < data.size(); ++i)
        out[i] = static_cast<char>(lut[static_cast<uint8_t>(data[i])]);
    return out;
}

// ── Coordinate encoding ─────────────────────────────────────────────────
//
// Coordinates are sent as 16-bit unsigned values in device units.
// The bed is 330 × 210 mm; 1 unit ≈ 0.01 mm (1/2540 inch).

constexpr double BED_WIDTH_MM  = 330.0;
constexpr double BED_HEIGHT_MM = 210.0;
constexpr double UNITS_PER_MM  = 100.0;  // 0.01 mm resolution

inline uint16_t mmToUnits(double mm) {
    long v = static_cast<long>(mm * UNITS_PER_MM);
    if (v < 0) v = 0;
    if (v > 65535) v = 65535;
    return static_cast<uint16_t>(v);
}

inline double unitsToMm(uint16_t u) {
    return u / UNITS_PER_MM;
}

inline QByteArray encodeCoord16(uint16_t val) {
    QByteArray b(2, Qt::Uninitialized);
    b[0] = static_cast<char>((val >> 8) & 0xFF);
    b[1] = static_cast<char>(val & 0xFF);
    return b;
}

// ── Command building ────────────────────────────────────────────────────

// Prologue: sets speed + power before the data phase
inline QByteArray cmdSetSpeed(double speed_mm_s) {
    // Speed is encoded as a 16-bit value, in 0.1 mm/s units
    uint16_t sv = static_cast<uint16_t>(speed_mm_s * 10.0);
    QByteArray cmd;
    cmd.append(static_cast<char>(0xC9));  // SET_SPEED opcode
    cmd.append(encodeCoord16(sv));
    return cmd;
}

inline QByteArray cmdSetPower(double powerPercent) {
    // Power 0–100% mapped to 0–255
    uint8_t pv = static_cast<uint8_t>(powerPercent * 2.55);
    QByteArray cmd;
    cmd.append(static_cast<char>(0xC6));  // SET_POWER opcode
    cmd.append(static_cast<char>(pv));
    return cmd;
}

inline QByteArray cmdMoveTo(double x_mm, double y_mm) {
    QByteArray cmd;
    cmd.append(static_cast<char>(0x88));  // MOVE opcode
    cmd.append(encodeCoord16(mmToUnits(x_mm)));
    cmd.append(encodeCoord16(mmToUnits(y_mm)));
    return swizzle(cmd);
}

inline QByteArray cmdCutTo(double x_mm, double y_mm) {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xA8));  // CUT opcode
    cmd.append(encodeCoord16(mmToUnits(x_mm)));
    cmd.append(encodeCoord16(mmToUnits(y_mm)));
    return swizzle(cmd);
}

inline QByteArray cmdHome() {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xD8));  // HOME
    return swizzle(cmd);
}

inline QByteArray cmdAbort() {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xE8));  // ABORT
    return swizzle(cmd);
}

inline QByteArray cmdStatusQuery() {
    return QByteArray(1, static_cast<char>(0xA7));
}

// Prologue (start of program)
inline QByteArray cmdPrologue() {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xD0));  // PROLOGUE marker
    return swizzle(cmd);
}

// Epilogue (end of program)
inline QByteArray cmdEpilogue() {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xD7));  // EPILOGUE marker
    return swizzle(cmd);
}

} // namespace moshi
} // namespace laserapp
