// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QVector>
#include <cstdint>

namespace laserapp {
namespace mavlink {

// ---------------------------------------------------------------------------
// MAVLink v2 header
// ---------------------------------------------------------------------------

struct MavlinkHeader {
	uint8_t magic = 0xFD;        // MAVLink v2 start byte
	uint8_t payloadLen = 0;
	uint8_t incompatFlags = 0;
	uint8_t compatFlags = 0;
	uint8_t seq = 0;
	uint8_t sysId = 1;
	uint8_t compId = 1;
	uint32_t msgId = 0;          // 24-bit message ID (3 bytes on wire)
};

// ---------------------------------------------------------------------------
// Message IDs we use
// ---------------------------------------------------------------------------

constexpr uint32_t MSG_HEARTBEAT = 0;
constexpr uint32_t MSG_SYS_STATUS = 1;
constexpr uint32_t MSG_LOCAL_POSITION_NED = 32;
constexpr uint32_t MSG_GLOBAL_POSITION_INT = 33;
constexpr uint32_t MSG_COMMAND_LONG = 76;
constexpr uint32_t MSG_COMMAND_ACK = 77;
constexpr uint32_t MSG_SET_POSITION_TARGET_LOCAL_NED = 84;
constexpr uint32_t MSG_STATUSTEXT = 253;

// ---------------------------------------------------------------------------
// MAV_CMD constants
// ---------------------------------------------------------------------------

constexpr uint16_t MAV_CMD_NAV_RETURN_TO_LAUNCH = 20;
constexpr uint16_t MAV_CMD_NAV_LAND = 21;
constexpr uint16_t MAV_CMD_NAV_TAKEOFF = 22;
constexpr uint16_t MAV_CMD_COMPONENT_ARM_DISARM = 400;

// ---------------------------------------------------------------------------
// Other MAVLink constants
// ---------------------------------------------------------------------------

constexpr uint8_t MAV_MODE_FLAG_SAFETY_ARMED = 128;
constexpr uint8_t MAV_TYPE_QUADROTOR = 2;
constexpr uint8_t MAV_TYPE_GCS = 6;
constexpr uint8_t MAV_AUTOPILOT_INVALID = 8;
constexpr uint8_t MAV_STATE_ACTIVE = 4;
constexpr uint8_t MAV_RESULT_ACCEPTED = 0;
constexpr uint8_t MAV_FRAME_LOCAL_NED = 1;

// ---------------------------------------------------------------------------
// Parsed message payloads
// ---------------------------------------------------------------------------

struct Heartbeat {
	uint32_t customMode;
	uint8_t type;
	uint8_t autopilot;
	uint8_t baseMode;
	uint8_t systemStatus;
	uint8_t mavlinkVersion;
};

struct SysStatus {
	uint16_t voltageBattery;     // mV
	int16_t currentBattery;      // cA (10 mA units)
	int8_t batteryRemaining;     // %, -1 = unknown
};

struct LocalPositionNed {
	uint32_t timeBootMs;
	float x, y, z;              // metres, NED frame (z negative = up)
	float vx, vy, vz;           // m/s
};

struct CommandAck {
	uint16_t command;
	uint8_t result;              // 0 = accepted
};

struct StatusText {
	uint8_t severity;
	char text[50];
};

// ---------------------------------------------------------------------------
// Generic parsed message
// ---------------------------------------------------------------------------

struct MavlinkMessage {
	MavlinkHeader header;
	uint32_t msgId = 0;
	QByteArray payload;
	uint16_t checksum = 0;
};

// ---------------------------------------------------------------------------
// Parser / builder
// ---------------------------------------------------------------------------

class MavlinkParser {
public:
	MavlinkParser();

	/// Feed raw bytes, returns fully parsed messages.
	QVector<MavlinkMessage> parse(const QByteArray &data);

	// ---- outgoing builders ----
	QByteArray buildCommandLong(uint8_t targetSys, uint8_t targetComp,
	                            uint16_t command, float p1 = 0, float p2 = 0,
	                            float p3 = 0, float p4 = 0, float p5 = 0,
	                            float p6 = 0, float p7 = 0);
	QByteArray buildSetPositionTargetLocalNed(uint8_t targetSys,
	                                         uint8_t targetComp,
	                                         float x, float y, float z);
	QByteArray buildHeartbeat();
	QByteArray buildSetMode(uint8_t targetSys, uint8_t baseMode,
	                        uint32_t customMode);

	// ---- payload decoders ----
	static Heartbeat decodeHeartbeat(const QByteArray &payload);
	static SysStatus decodeSysStatus(const QByteArray &payload);
	static LocalPositionNed decodeLocalPositionNed(const QByteArray &payload);
	static CommandAck decodeCommandAck(const QByteArray &payload);
	static StatusText decodeStatusText(const QByteArray &payload);

private:
	QByteArray buffer_;
	uint8_t seq_ = 0;
	uint8_t sysId_ = 255;       // GCS system ID
	uint8_t compId_ = 190;      // GCS component ID

	static uint16_t crc16(const uint8_t *data, int len, uint8_t crcExtra);
	static constexpr uint8_t MSG_SET_MODE = 11;
	static uint8_t crcExtraForMsgId(uint32_t msgId);
	QByteArray buildFrame(uint32_t msgId, const QByteArray &payload);
};

} // namespace mavlink
} // namespace laserapp
