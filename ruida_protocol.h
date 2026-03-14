// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// ruida_protocol.h — Ruida binary protocol primitives.
//
// Ported from meerk40t (MIT license) by meerk40t contributors.
// https://github.com/meerk40t/meerk40t
//
// This header provides:
//   - Swizzle / unswizzle byte encoding (the "encryption" Ruida uses)
//   - Look-up table generation for fast encode/decode
//   - Value encoding helpers (14-bit, 32-bit, coordinates, power, speed)
//   - Protocol command constants
//   - UDP packet framing helpers

#include <QByteArray>
#include <QtGlobal>
#include <array>
#include <cstdint>

namespace laserapp {
namespace ruida {

// ===========================================================================
// Swizzle / unswizzle — the Ruida "encryption" layer
// ===========================================================================

/// Encode a single byte with the Ruida swizzle algorithm + magic key.
/// Reference: meerk40t/ruida/rdjob.py  swizzle_byte()
inline uint8_t swizzleByte(uint8_t b, uint8_t magic) {
    b ^= (b >> 7) & 0xFF;
    b ^= (b << 7) & 0xFF;
    b ^= (b >> 7) & 0xFF;
    b ^= magic;
    b = (b + 1) & 0xFF;
    return b;
}

/// Decode a single byte with the Ruida unswizzle algorithm + magic key.
/// Reference: meerk40t/ruida/rdjob.py  unswizzle_byte()
inline uint8_t unswizzleByte(uint8_t b, uint8_t magic) {
    b = (b - 1) & 0xFF;
    b ^= magic;
    b ^= (b >> 7) & 0xFF;
    b ^= (b << 7) & 0xFF;
    b ^= (b >> 7) & 0xFF;
    return b;
}

/// 256-entry look-up table for fast swizzle/unswizzle.
using SwizzleLUT = std::array<uint8_t, 256>;

/// Build both swizzle and unswizzle LUTs for the given magic value.
inline void buildSwizzleLUTs(uint8_t magic, SwizzleLUT &enc, SwizzleLUT &dec) {
    for (int i = 0; i < 256; ++i) {
        enc[i] = swizzleByte(static_cast<uint8_t>(i), magic);
        dec[i] = unswizzleByte(static_cast<uint8_t>(i), magic);
    }
}

/// Swizzle a byte array in-place using a pre-built LUT.
inline QByteArray swizzle(const QByteArray &data, const SwizzleLUT &lut) {
    QByteArray out(data.size(), '\0');
    for (int i = 0; i < data.size(); ++i)
        out[i] = static_cast<char>(lut[static_cast<uint8_t>(data[i])]);
    return out;
}

/// Unswizzle a byte array using a pre-built LUT.
inline QByteArray unswizzle(const QByteArray &data, const SwizzleLUT &lut) {
    return swizzle(data, lut);  // same operation, just use the decode LUT
}

// ===========================================================================
// Value encoding — Ruida uses 7-bit-per-byte encodings
// ===========================================================================

/// Encode a value as 2 bytes (14-bit encoding, 7 bits per byte).
inline QByteArray encode14(int v) {
    char buf[2];
    buf[0] = static_cast<char>((v >> 7) & 0x7F);
    buf[1] = static_cast<char>(v & 0x7F);
    return QByteArray(buf, 2);
}

/// Encode a value as 5 bytes (35-bit encoding, 7 bits per byte).
/// Used for coordinates, speeds, times.
inline QByteArray encode32(int32_t v) {
    char buf[5];
    buf[0] = static_cast<char>((v >> 28) & 0x7F);
    buf[1] = static_cast<char>((v >> 21) & 0x7F);
    buf[2] = static_cast<char>((v >> 14) & 0x7F);
    buf[3] = static_cast<char>((v >> 7) & 0x7F);
    buf[4] = static_cast<char>(v & 0x7F);
    return QByteArray(buf, 5);
}

/// Decode unsigned 14-bit value from 2 bytes.
inline uint16_t decodeU14(const uint8_t *data) {
    return static_cast<uint16_t>(((data[0] & 0x7F) << 7) | (data[1] & 0x7F));
}

/// Decode signed 14-bit value.
inline int16_t decode14(const uint8_t *data) {
    uint16_t v = decodeU14(data);
    return (v > 0x1FFF) ? static_cast<int16_t>(v - 0x4000) : static_cast<int16_t>(v);
}

/// Decode unsigned 35-bit value from 5 bytes.
inline uint32_t decodeU35(const uint8_t *data) {
    return ((static_cast<uint32_t>(data[0] & 0x7F)) << 28)
         | ((static_cast<uint32_t>(data[1] & 0x7F)) << 21)
         | ((static_cast<uint32_t>(data[2] & 0x7F)) << 14)
         | ((static_cast<uint32_t>(data[3] & 0x7F)) << 7)
         | (static_cast<uint32_t>(data[4] & 0x7F));
}

/// Decode signed 32-bit value from 5-byte encoding.
inline int32_t decode32(const uint8_t *data) {
    uint32_t v = decodeU35(data);
    if (v > 0x7FFFFFFF)
        return static_cast<int32_t>(v - 0x100000000LL);
    return static_cast<int32_t>(v);
}

/// Encode a coordinate (in device units, typically microns).
inline QByteArray encodeCoord(int32_t coord) { return encode32(coord); }

/// Encode a relative coordinate as 14-bit.
inline QByteArray encodeRelCoord(int16_t coord) { return encode14(coord); }

/// Encode power (0–100%) → Ruida units (0–16384, where 16384 = 100%).
inline QByteArray encodePower(double percent) {
    int v = static_cast<int>(percent * 163.84);  // 16384 / 100
    return encode14(v);
}

/// Encode speed in mm/s → Ruida units (speed * 1000).
inline QByteArray encodeSpeed(double mmPerSec) {
    return encode32(static_cast<int32_t>(mmPerSec * 1000.0));
}

/// Encode time in seconds → Ruida units (ms).
inline QByteArray encodeTime(double seconds) {
    return encode32(static_cast<int32_t>(seconds * 1000.0));
}

/// Encode frequency in Hz.
inline QByteArray encodeFrequency(uint32_t hz) {
    return encode32(static_cast<int32_t>(hz));
}

/// Parse power from Ruida response (14-bit → percentage).
inline double parsePower(const uint8_t *data) {
    return decodeU14(data) / 163.84;
}

/// Parse speed from Ruida response (35-bit → mm/s).
inline double parseSpeed(const uint8_t *data) {
    return static_cast<double>(decode32(data)) / 1000.0;
}

// ===========================================================================
// Protocol command constants
// ===========================================================================

// -- Handshake / flow control --
constexpr uint8_t CMD_ACK = 0xCC;
constexpr uint8_t CMD_NAK = 0xCF;
constexpr uint8_t CMD_ERR = 0xCD;
constexpr uint8_t CMD_ENQ = 0xCE;  // Keep-alive / ping
constexpr uint8_t CMD_EOF = 0xD7;  // End of file marker

// -- Process control --
constexpr uint8_t CMD_START_PROCESS_0 = 0xD8;
constexpr uint8_t CMD_START_PROCESS_1 = 0x00;
constexpr uint8_t CMD_STOP_PROCESS_1  = 0x01;
constexpr uint8_t CMD_PAUSE_PROCESS_1 = 0x02;
constexpr uint8_t CMD_RESUME_PROCESS_1 = 0x03;

// -- Reference points / homing --
constexpr uint8_t CMD_REF_POINT_0 = 0xD8;  // + 0x10 = machine zero
// 0xD8 0x10 = REF_POINT_2 (machine zero / absolute position)
// 0xD8 0x11 = REF_POINT_1 (anchor point / user origin)
// 0xD8 0x12 = REF_POINT_0 (current position)

// -- Memory read/write --
// GET_SETTING = 0xDA 0x00 + mem(2)    → read a memory register
// SET_SETTING = 0xDA 0x01 + mem(2) + value(5)
constexpr uint8_t CMD_GET_SETTING_0 = 0xDA;
constexpr uint8_t CMD_GET_SETTING_1 = 0x00;
constexpr uint8_t CMD_SET_SETTING_1 = 0x01;

// -- Important memory addresses (2 bytes, encoded as 14-bit) --
// Machine status register
constexpr uint8_t MEM_MACHINE_STATUS_0 = 0x04;
constexpr uint8_t MEM_MACHINE_STATUS_1 = 0x00;

// Bed size
constexpr uint8_t MEM_BED_SIZE_X_0 = 0x00;
constexpr uint8_t MEM_BED_SIZE_X_1 = 0x26;
constexpr uint8_t MEM_BED_SIZE_Y_0 = 0x00;
constexpr uint8_t MEM_BED_SIZE_Y_1 = 0x36;

// Current position (from meerk40t: MEM_CURRENT_X/Y/Z/U)
constexpr uint8_t MEM_CURRENT_X_0 = 0x04;
constexpr uint8_t MEM_CURRENT_X_1 = 0x21; // X position
constexpr uint8_t MEM_CURRENT_Y_0 = 0x04;
constexpr uint8_t MEM_CURRENT_Y_1 = 0x31; // Y position
constexpr uint8_t MEM_CURRENT_Z_0 = 0x04;
constexpr uint8_t MEM_CURRENT_Z_1 = 0x41; // Z position
constexpr uint8_t MEM_CURRENT_U_0 = 0x04;
constexpr uint8_t MEM_CURRENT_U_1 = 0x51; // U axis (rotary)

// Card ID
constexpr uint8_t MEM_CARD_ID_0 = 0x05;
constexpr uint8_t MEM_CARD_ID_1 = 0x7E;

// Machine status bit masks
constexpr uint32_t STATUS_MOVING       = 0x01000000;
constexpr uint32_t STATUS_PART_END     = 0x00000002;
constexpr uint32_t STATUS_JOB_RUNNING  = 0x00000001;

// -- Axis movement --
// 0x80 0x00 + abscoord(5) = Axis X Move
// 0x80 0x08 + abscoord(5) = Axis Z Move
// 0x88 + abscoord(5) + abscoord(5) = Absolute XY move (cut)
// 0x89 + relcoord(2) + relcoord(2) = Relative XY move (cut)
// 0xA8 + abscoord(5) + abscoord(5) = Absolute XY rapid move
// 0xA9 + relcoord(2) + relcoord(2) = Relative XY rapid move

// -- Layer settings --
// 0xC6 0x01 + part(1) + speed(5) = Layer speed
// 0xC6 0x02 + part(1) + power(2) = Layer max power
// 0xC6 0x05 + part(1) + power(2) = Layer min power
// 0xC6 0x06 + part(1) + color_r(1) + color_g(1) + color_b(1) = Layer color
// 0xC6 0x30 + part(1) + frequency(5) = Layer engrave frequency
// 0xC6 0x31 + part(1) = Layer engrave mode

// -- Interface / panel simulation commands (sent on jog port 50207) --
// These simulate the physical panel buttons and are used for real-time jogging.
// From meerk40t rdjob.py: INTERFACE_*
constexpr uint8_t CMD_INTERFACE = 0xA5;
constexpr uint8_t CMD_KEYDOWN   = 0x50;  // 0xA5 0x50 + direction
constexpr uint8_t CMD_KEYUP     = 0x51;  // 0xA5 0x51 + direction
constexpr uint8_t CMD_FRAME     = 0x53;  // 0xA5 0x53 0x00 = run frame

// Jog direction bytes (used with CMD_KEYDOWN / CMD_KEYUP):
// 0x01 = X minus (left)
// 0x02 = X plus  (right)
// 0x03 = Y plus  (down/away from home)
// 0x04 = Y minus (up/toward home)
// 0x05 = Z up
// 0x06 = Z down
// 0x07 = U plus
// 0x08 = U minus
constexpr uint8_t JOG_DIR_X_MINUS = 0x01;
constexpr uint8_t JOG_DIR_X_PLUS  = 0x02;
constexpr uint8_t JOG_DIR_Y_PLUS  = 0x03;
constexpr uint8_t JOG_DIR_Y_MINUS = 0x04;
constexpr uint8_t JOG_DIR_Z_UP    = 0x05;
constexpr uint8_t JOG_DIR_Z_DOWN  = 0x06;
constexpr uint8_t JOG_DIR_U_PLUS  = 0x07;
constexpr uint8_t JOG_DIR_U_MINUS = 0x08;

// -- Rapid move commands (0xD9 xx — in-file move commands, NOT jog) --
// 0xD9 0x00 + options(1) + abscoord(5) = Rapid move X
// 0xD9 0x01 + options(1) + abscoord(5) = Rapid move Y
// 0xD9 0x10 + options(1) + abscoord(5) + abscoord(5) = Rapid move XY
constexpr uint8_t CMD_RAPID_MOVE = 0xD9;

// -- File upload --
// 0xE5 0x00 + filenumber(1) = Document page number (start upload)
// 0xE5 0x02 = Document data end

// -- Rapid options --
// 0xE7 0x03 + abscoord(5) + abscoord(5) = Process top-left
// 0xE7 0x07 + abscoord(5) + abscoord(5) = Process bottom-right

// ===========================================================================
// UDP framing helpers
// ===========================================================================

/// Default Ruida UDP ports.
constexpr uint16_t UDP_SEND_PORT    = 50200;
constexpr uint16_t UDP_LISTEN_PORT  = 40200;
constexpr uint16_t UDP_JOG_SEND_PORT   = 50207;
constexpr uint16_t UDP_JOG_LISTEN_PORT = 40207;

/// Default magic key for most Ruida controllers (0x88).
/// The 634XG series uses 0x11, some variants use 0x38.
constexpr uint8_t DEFAULT_MAGIC = 0x88;

/// Maximum payload in a single UDP packet (Ruida limit).
constexpr int UDP_MAX_PAYLOAD = 1470;

/// Build a UDP packet: [checksum_hi][checksum_lo][swizzled_data...].
/// The checksum is sum of the swizzled bytes (not the original data).
inline QByteArray buildUdpPacket(const QByteArray &rawData, const SwizzleLUT &encLut) {
    QByteArray swizzled = swizzle(rawData, encLut);
    uint16_t checksum = 0;
    for (int i = 0; i < swizzled.size(); ++i)
        checksum += static_cast<uint8_t>(swizzled[i]);
    checksum &= 0xFFFF;
    QByteArray packet;
    packet.reserve(2 + swizzled.size());
    packet.append(static_cast<char>((checksum >> 8) & 0xFF));
    packet.append(static_cast<char>(checksum & 0xFF));
    packet.append(swizzled);
    return packet;
}

/// Build a GET_SETTING command for a memory address.
inline QByteArray buildGetSetting(uint8_t memHi, uint8_t memLo) {
    QByteArray cmd;
    cmd.append(static_cast<char>(CMD_GET_SETTING_0));
    cmd.append(static_cast<char>(CMD_GET_SETTING_1));
    cmd.append(static_cast<char>(memHi));
    cmd.append(static_cast<char>(memLo));
    return cmd;
}

/// Build a process control command (start/stop/pause/resume).
inline QByteArray buildProcessCmd(uint8_t subCmd) {
    QByteArray cmd;
    cmd.append(static_cast<char>(CMD_START_PROCESS_0));
    cmd.append(static_cast<char>(subCmd));
    return cmd;
}

/// Build a jog keydown command (sent on port 50207).
/// direction: JOG_DIR_X_MINUS, JOG_DIR_X_PLUS, etc.
inline QByteArray buildJogKeyDown(uint8_t direction) {
    QByteArray cmd;
    cmd.append(static_cast<char>(CMD_INTERFACE));
    cmd.append(static_cast<char>(CMD_KEYDOWN));
    cmd.append(static_cast<char>(direction));
    return cmd;
}

/// Build a jog keyup command (sent on port 50207).
inline QByteArray buildJogKeyUp(uint8_t direction) {
    QByteArray cmd;
    cmd.append(static_cast<char>(CMD_INTERFACE));
    cmd.append(static_cast<char>(CMD_KEYUP));
    cmd.append(static_cast<char>(direction));
    return cmd;
}

/// Build the frame (trace boundary) interface command (sent on port 50207).
inline QByteArray buildFrameCmd() {
    QByteArray cmd;
    cmd.append(static_cast<char>(CMD_INTERFACE));
    cmd.append(static_cast<char>(CMD_FRAME));
    cmd.append(static_cast<char>(0x00));
    return cmd;
}

/// Build a reference point (homing) command.
/// subCmd: 0x10 = machine zero, 0x11 = anchor point, 0x12 = current position
inline QByteArray buildRefPointCmd(uint8_t subCmd) {
    QByteArray cmd;
    cmd.append(static_cast<char>(0xD8));
    cmd.append(static_cast<char>(subCmd));
    return cmd;
}

/// Determine the magic key from a blob of swizzled data using histogram analysis.
/// The most frequent byte in Ruida data is swizzle(0, magic) = magic + 1.
/// Reference: meerk40t rdjob.py determine_magic_via_histogram()
inline int determineMagicViaHistogram(const QByteArray &data) {
    if (data.isEmpty()) return DEFAULT_MAGIC;
    int histogram[256] = {};
    int prev = -1;
    for (int i = 0; i < data.size(); ++i) {
        int d = static_cast<uint8_t>(data[i]);
        histogram[d] += (prev == d) ? 5 : 1;
        prev = d;
    }
    int maxCount = 0;
    int magic = DEFAULT_MAGIC;
    for (int i = 0; i < 256; ++i) {
        if (histogram[i] > maxCount) {
            maxCount = histogram[i];
            magic = (i - 1) & 0xFF;
        }
    }
    return magic;
}

// -- Layer / work mode constants --
constexpr uint8_t CMD_LAYER_END   = 0xCA;  // + 0x01 0x00
constexpr uint8_t CMD_WORK_MODE_1 = 0x01;  // 0xCA 0x01 0x01 = engrave Y (vertical scan)
constexpr uint8_t CMD_WORK_MODE_3 = 0x03;  // 0xCA 0x01 0x03 = engrave X (horizontal scan)
constexpr uint8_t CMD_AIR_OFF     = 0x12;  // 0xCA 0x01 0x12 = air assist off
constexpr uint8_t CMD_AIR_ON      = 0x13;  // 0xCA 0x01 0x13 = air assist on

// -- Speed commands --
// 0xC9 0x02 + speed(5) = Speed laser 1
// 0xC9 0x04 + part(1) + speed(5) = Speed per layer

/// Parse a command from data to split into individual commands.
/// Ruida commands start with byte >= 0x80. Returns list of command byte arrays.
inline QVector<QByteArray> parseCommands(const QByteArray &data) {
    QVector<QByteArray> commands;
    int mark = 0;
    for (int i = 1; i < data.size(); ++i) {
        if (static_cast<uint8_t>(data[i]) >= 0x80) {
            commands.append(data.mid(mark, i - mark));
            mark = i;
        }
    }
    if (mark < data.size())
        commands.append(data.mid(mark));
    return commands;
}

// ===========================================================================
// Card ID to model name mapping
// ===========================================================================
inline QString cardIdToModel(uint32_t cardId) {
    switch (cardId) {
    case 0x65106510: return QStringLiteral("RDC6442S");
    case 0x65006500: return QStringLiteral("RDC6442G");
    default:
        return QStringLiteral("Ruida (ID: 0x%1)").arg(cardId, 8, 16, QLatin1Char('0'));
    }
}

} // namespace ruida
} // namespace laserapp
