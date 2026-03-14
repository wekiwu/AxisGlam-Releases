// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// k40_protocol.h — Lihuiyu M2/M3-Nano (K40) protocol primitives.
//
// The K40 laser cutter uses the LHYMicro-GL protocol over CH341 USB
// (VID=0x1A86, PID=0x5512) in EPP 1.9 mode.
//
// Protocol overview:
//   - Speed codes encode acceleration level (1–4) + stepping parameters.
//   - Positions are absolute, encoded as signed integers x1000.
//   - Laser power via PPI (0–1000 pulses/inch) on M2; hardware PWM on M3.
//   - Commands are byte-encoded with an 'I' (initialize) / 'S' (end-of-packet)
//     framing, and data bytes are incrementally sent over USB bulk transfers.
//
// References:
//   https://github.com/meerk40t/meerk40t  (MIT)
//   K40 Whisperer by Scorch
//   LHYMicro-GL reverse engineering community docs

#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <cmath>
#include <cstdint>

namespace laserapp {
namespace k40 {

// ── Board variants ──────────────────────────────────────────────────────
enum class BoardVariant : uint8_t {
    M2,     // Original M2-Nano — PPI power control
    M3,     // M3-Nano — hardware PWM for analog power
    B2,     // Older revision
    Unknown
};

inline QString boardVariantString(BoardVariant v) {
    switch (v) {
        case BoardVariant::M2: return QStringLiteral("M2-Nano");
        case BoardVariant::M3: return QStringLiteral("M3-Nano");
        case BoardVariant::B2: return QStringLiteral("B2");
        default:               return QStringLiteral("Unknown");
    }
}

// ── USB constants ───────────────────────────────────────────────────────
constexpr uint16_t CH341_VID     = 0x1A86;
constexpr uint16_t CH341_PID     = 0x5512;
constexpr int      CH341_TIMEOUT = 500;         // ms
constexpr int      USB_PACKET_SIZE = 32;         // CH341 EPP packet size

// ── Speed / acceleration ────────────────────────────────────────────────
//
// The K40 uses acceleration levels 1–4 combined with piecewise-linear
// speed tables.  Speed is commanded in a multi-byte code where the first
// byte selects the acceleration level and subsequent bytes encode the
// step period divisor.

struct SpeedEntry {
    double mm_per_sec;
    uint8_t accelerationLevel;  // 1 – 4
    double stepPeriod;          // µs per step
};

// Precomputed default speed table (covers 1 – 500 mm/s, M2 board).
// Derived from the meerk40t lihuiyu speed-code generator.
inline double speedToStepPeriod(double speed_mm_s, int accelLevel = 1) {
    // Empirical formula from K40 reverse engineering:
    //   period_us = base + slope / speed
    // with different coefficients per acceleration level.
    static constexpr double bases[] = { 0,  24.0,  24.0,  22.0,  22.0 };
    static constexpr double slopes[] = { 0, 25400.0, 25400.0, 25400.0, 25400.0 };
    if (accelLevel < 1) accelLevel = 1;
    if (accelLevel > 4) accelLevel = 4;
    if (speed_mm_s < 0.1) speed_mm_s = 0.1;
    return bases[accelLevel] + slopes[accelLevel] / speed_mm_s;
}

inline int recommendedAccelLevel(double speed_mm_s) {
    if (speed_mm_s <= 25.0) return 1;
    if (speed_mm_s <= 60.0) return 2;
    if (speed_mm_s <= 127.0) return 3;
    return 4;
}

// ── LHYMicro-GL speed-code encoding ─────────────────────────────────────
//
// Encodes speed + accel into the byte sequence used by LHYMicro-GL.
// Returns a QByteArray like "CV1221491291G" for vector moves.

inline QByteArray encodeSpeedCode(double speed_mm_s, bool isRaster = false) {
    int accel = recommendedAccelLevel(speed_mm_s);
    double period = speedToStepPeriod(speed_mm_s, accel);

    // Convert period to the integral step value the board expects
    long stepVal = static_cast<long>(std::round(period));
    if (stepVal < 1) stepVal = 1;

    // Encode as multi-character decimal string
    QByteArray code;
    code.append('C');
    code.append(isRaster ? 'R' : 'V');
    code.append(QByteArray::number(accel));
    // Step value is split into 3–4 digit groups, zero-padded
    QString sv = QString::number(stepVal).rightJustified(9, '0');
    code.append(sv.left(3).toLatin1());
    code.append(sv.mid(3, 3).toLatin1());
    code.append(sv.mid(6, 3).toLatin1());
    code.append('G');
    return code;
}

// ── Position encoding ───────────────────────────────────────────────────
//
// Positions are encoded as signed values where 1 unit = 1/1000 mm.
// The byte stream encodes the absolute coordinate as 'X' + 7 ASCII digits.

inline QByteArray encodePosition(double x_mm, double y_mm) {
    long ix = static_cast<long>(std::round(x_mm * 1000.0));
    long iy = static_cast<long>(std::round(y_mm * 1000.0));

    QByteArray data;
    // X coordinate — sign + 7-digit absolute value
    if (ix < 0) {
        data.append('l');  // left = negative X
        ix = -ix;
    } else {
        data.append('r');  // right = positive X
    }
    data.append(QString::number(ix).rightJustified(7, '0').toLatin1());

    // Y coordinate
    if (iy < 0) {
        data.append('t');  // top = negative Y
        iy = -iy;
    } else {
        data.append('b');  // bottom = positive Y
    }
    data.append(QString::number(iy).rightJustified(7, '0').toLatin1());

    return data;
}

// ── PPI (Pulses Per Inch) power encoding ────────────────────────────────
//
// On M2 boards, power is PPI-based (0–1000).
// On M3, a separate PWM register is used.

inline QByteArray encodePPI(int ppi) {
    if (ppi < 0) ppi = 0;
    if (ppi > 1000) ppi = 1000;
    QByteArray code;
    code.append("D");
    code.append(QString::number(ppi).rightJustified(4, '0').toLatin1());
    return code;
}

// ── Command framing ─────────────────────────────────────────────────────
//
// Each command packet is framed with 'I' (init) and 'S' (seal/end).

inline QByteArray framePacket(const QByteArray &payload) {
    QByteArray pkt;
    pkt.reserve(payload.size() + 2);
    pkt.append('I');
    pkt.append(payload);
    pkt.append('S');
    return pkt;
}

// ── Standard commands ───────────────────────────────────────────────────

inline QByteArray cmdHome()         { return framePacket("IPP"); }
inline QByteArray cmdUnlock()       { return framePacket("IS2P"); }
inline QByteArray cmdLaserOn()      { return framePacket("D"); }
inline QByteArray cmdLaserOff()     { return framePacket("U"); }
inline QByteArray cmdReset()        { return framePacket("@"); }
inline QByteArray cmdStatusQuery()  { return QByteArray(1, '\xa6'); }  // Status request byte

// Move absolute (rapid)
inline QByteArray cmdMoveAbsolute(double x_mm, double y_mm, double speed_mm_s = 200.0) {
    QByteArray payload;
    payload.append(encodeSpeedCode(speed_mm_s, false));
    payload.append(encodePosition(x_mm, y_mm));
    payload.append('N');  // Execute
    return framePacket(payload);
}

// Cut to position (laser on)
inline QByteArray cmdCutTo(double x_mm, double y_mm, double speed_mm_s, int ppi = 1000) {
    QByteArray payload;
    payload.append(encodeSpeedCode(speed_mm_s, false));
    payload.append(encodePPI(ppi));
    payload.append(encodePosition(x_mm, y_mm));
    payload.append('N');
    return framePacket(payload);
}

// Raster line
inline QByteArray cmdRasterLine(double x_mm, double y_mm, double speed_mm_s,
                                const QByteArray &scanlineData) {
    QByteArray payload;
    payload.append(encodeSpeedCode(speed_mm_s, true));
    payload.append(encodePosition(x_mm, y_mm));
    payload.append(scanlineData);
    payload.append('N');
    return framePacket(payload);
}

// ── Status response parsing ─────────────────────────────────────────────

struct K40Status {
    bool busy = false;
    bool paused = false;
    bool lidOpen = false;
    bool waterProtect = false;
    bool eStop = false;
    uint8_t rawByte = 0;
};

inline K40Status parseStatusByte(uint8_t raw) {
    K40Status s;
    s.rawByte = raw;
    // Bit assignments from K40 reverse engineering:
    s.busy         = (raw & 0x20) != 0;
    s.paused       = (raw & 0x10) != 0;
    s.lidOpen      = (raw & 0x04) != 0;
    s.waterProtect = (raw & 0x08) != 0;
    s.eStop        = (raw & 0x01) != 0;
    return s;
}

} // namespace k40
} // namespace laserapp
