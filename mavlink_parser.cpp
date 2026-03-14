// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mavlink_parser.h"

#include <cstring>

namespace laserapp {
namespace mavlink {

// ---------------------------------------------------------------------------
// MAVLink v2 wire constants
// ---------------------------------------------------------------------------

static constexpr uint8_t kMavlinkV2Magic = 0xFD;
static constexpr int kHeaderLen = 10;   // magic(1)+len(1)+incomp(1)+compat(1)+seq(1)+sys(1)+comp(1)+msgid(3)
static constexpr int kChecksumLen = 2;

// ---------------------------------------------------------------------------
// CRC-16/MCRF4XX (X.25)
// ---------------------------------------------------------------------------

static inline void crcAccumulate(uint8_t byte, uint16_t &crc)
{
	uint8_t tmp = byte ^ static_cast<uint8_t>(crc & 0xFF);
	tmp ^= (tmp << 4);
	crc = (crc >> 8) ^ (static_cast<uint16_t>(tmp) << 8)
	      ^ (static_cast<uint16_t>(tmp) << 3)
	      ^ (static_cast<uint16_t>(tmp) >> 4);
}

uint16_t MavlinkParser::crc16(const uint8_t *data, int len, uint8_t crcExtra)
{
	uint16_t crc = 0xFFFF;
	for (int i = 0; i < len; ++i)
		crcAccumulate(data[i], crc);
	crcAccumulate(crcExtra, crc);
	return crc;
}

// ---------------------------------------------------------------------------
// CRC extra byte lookup
// ---------------------------------------------------------------------------

uint8_t MavlinkParser::crcExtraForMsgId(uint32_t msgId)
{
	switch (msgId) {
	case MSG_HEARTBEAT:                      return 50;
	case MSG_SYS_STATUS:                     return 124;
	case MSG_SET_MODE:                       return 89;
	case MSG_LOCAL_POSITION_NED:             return 185;
	case MSG_GLOBAL_POSITION_INT:            return 104;
	case MSG_COMMAND_LONG:                   return 152;
	case MSG_COMMAND_ACK:                    return 143;
	case MSG_SET_POSITION_TARGET_LOCAL_NED:  return 143;
	case MSG_STATUSTEXT:                     return 83;
	default:                                 return 0;
	}
}

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

MavlinkParser::MavlinkParser() = default;

// ---------------------------------------------------------------------------
// parse() — incremental MAVLink v2 frame parser
// ---------------------------------------------------------------------------

QVector<MavlinkMessage> MavlinkParser::parse(const QByteArray &data)
{
	buffer_.append(data);
	QVector<MavlinkMessage> messages;

	while (buffer_.size() >= kHeaderLen + kChecksumLen) {
		// Scan for start byte.
		int startIdx = -1;
		for (int i = 0; i < buffer_.size(); ++i) {
			if (static_cast<uint8_t>(buffer_.at(i)) == kMavlinkV2Magic) {
				startIdx = i;
				break;
			}
		}
		if (startIdx < 0) {
			buffer_.clear();
			break;
		}
		if (startIdx > 0)
			buffer_.remove(0, startIdx);

		// Need at least header to read payload length.
		if (buffer_.size() < kHeaderLen)
			break;

		const auto *raw = reinterpret_cast<const uint8_t *>(buffer_.constData());
		uint8_t payloadLen = raw[1];
		int frameLen = kHeaderLen + payloadLen + kChecksumLen;

		if (buffer_.size() < frameLen)
			break; // wait for more data

		// Extract header fields.
		MavlinkMessage msg;
		msg.header.magic = raw[0];
		msg.header.payloadLen = payloadLen;
		msg.header.incompatFlags = raw[2];
		msg.header.compatFlags = raw[3];
		msg.header.seq = raw[4];
		msg.header.sysId = raw[5];
		msg.header.compId = raw[6];
		msg.header.msgId = static_cast<uint32_t>(raw[7])
		                   | (static_cast<uint32_t>(raw[8]) << 8)
		                   | (static_cast<uint32_t>(raw[9]) << 16);
		msg.msgId = msg.header.msgId;

		// Payload.
		msg.payload = buffer_.mid(kHeaderLen, payloadLen);

		// Checksum (little-endian).
		int csOff = kHeaderLen + payloadLen;
		uint16_t rxChecksum = static_cast<uint16_t>(
		    static_cast<uint8_t>(buffer_.at(csOff))
		    | (static_cast<uint8_t>(buffer_.at(csOff + 1)) << 8));
		msg.checksum = rxChecksum;

		// Compute expected CRC over bytes 1..end-of-payload (skip magic).
		uint8_t crcExtra = crcExtraForMsgId(msg.msgId);
		uint16_t expected = crc16(raw + 1,
		                          kHeaderLen - 1 + payloadLen,
		                          crcExtra);

		if (rxChecksum == expected) {
			messages.append(msg);
			buffer_.remove(0, frameLen);
		} else {
			// Bad CRC — skip this start byte and rescan.
			buffer_.remove(0, 1);
		}
	}

	return messages;
}

// ---------------------------------------------------------------------------
// buildFrame() — assemble a complete MAVLink v2 frame
// ---------------------------------------------------------------------------

QByteArray MavlinkParser::buildFrame(uint32_t msgId, const QByteArray &payload)
{
	QByteArray frame;
	frame.reserve(kHeaderLen + payload.size() + kChecksumLen);

	// Header.
	frame.append(static_cast<char>(kMavlinkV2Magic));
	frame.append(static_cast<char>(payload.size()));
	frame.append(static_cast<char>(0)); // incompat flags
	frame.append(static_cast<char>(0)); // compat flags
	frame.append(static_cast<char>(seq_++));
	frame.append(static_cast<char>(sysId_));
	frame.append(static_cast<char>(compId_));
	frame.append(static_cast<char>(msgId & 0xFF));
	frame.append(static_cast<char>((msgId >> 8) & 0xFF));
	frame.append(static_cast<char>((msgId >> 16) & 0xFF));

	// Payload.
	frame.append(payload);

	// CRC over bytes 1..end (everything except magic).
	const auto *raw = reinterpret_cast<const uint8_t *>(frame.constData());
	uint8_t crcExtra = crcExtraForMsgId(msgId);
	uint16_t crc = crc16(raw + 1, frame.size() - 1, crcExtra);

	frame.append(static_cast<char>(crc & 0xFF));
	frame.append(static_cast<char>((crc >> 8) & 0xFF));

	return frame;
}

// ---------------------------------------------------------------------------
// buildHeartbeat()
// ---------------------------------------------------------------------------

QByteArray MavlinkParser::buildHeartbeat()
{
	// Heartbeat payload: custom_mode(4) + type(1) + autopilot(1) +
	//                    base_mode(1) + system_status(1) + mavlink_version(1)
	QByteArray payload(9, '\0');
	auto *p = reinterpret_cast<uint8_t *>(payload.data());

	// custom_mode = 0 (bytes 0-3 already zero)
	p[4] = MAV_TYPE_GCS;
	p[5] = MAV_AUTOPILOT_INVALID;
	p[6] = 0; // base_mode
	p[7] = MAV_STATE_ACTIVE;
	p[8] = 3; // mavlink_version (v2 = 3 per spec)

	return buildFrame(MSG_HEARTBEAT, payload);
}

// ---------------------------------------------------------------------------
// buildCommandLong()
// ---------------------------------------------------------------------------

QByteArray MavlinkParser::buildCommandLong(uint8_t targetSys,
                                           uint8_t targetComp,
                                           uint16_t command,
                                           float p1, float p2, float p3,
                                           float p4, float p5, float p6,
                                           float p7)
{
	// COMMAND_LONG payload layout (33 bytes):
	//   param1..param7 : 7x float (28 bytes)
	//   command         : uint16  (2 bytes)
	//   target_system   : uint8   (1 byte)
	//   target_component: uint8   (1 byte)
	//   confirmation    : uint8   (1 byte)
	QByteArray payload(33, '\0');
	auto *d = reinterpret_cast<uint8_t *>(payload.data());

	float params[7] = {p1, p2, p3, p4, p5, p6, p7};
	std::memcpy(d, params, 28);

	uint16_t cmd = command;
	std::memcpy(d + 28, &cmd, 2);
	d[30] = targetSys;
	d[31] = targetComp;
	d[32] = 0; // confirmation

	return buildFrame(MSG_COMMAND_LONG, payload);
}

// ---------------------------------------------------------------------------
// buildSetPositionTargetLocalNed()
// ---------------------------------------------------------------------------

QByteArray MavlinkParser::buildSetPositionTargetLocalNed(uint8_t targetSys,
                                                         uint8_t targetComp,
                                                         float x, float y,
                                                         float z)
{
	// SET_POSITION_TARGET_LOCAL_NED payload (53 bytes):
	//   time_boot_ms     : uint32 (4)
	//   x, y, z          : float  (12)
	//   vx, vy, vz       : float  (12) — ignored
	//   afx, afy, afz    : float  (12) — ignored
	//   yaw              : float  (4)  — ignored
	//   yaw_rate         : float  (4)  — ignored
	//   type_mask         : uint16 (2)
	//   target_system     : uint8  (1)
	//   target_component  : uint8  (1)
	//   coordinate_frame  : uint8  (1)
	QByteArray payload(53, '\0');
	auto *d = reinterpret_cast<uint8_t *>(payload.data());

	// time_boot_ms = 0 (bytes 0-3 already zero)

	// Position (offset 4).
	std::memcpy(d + 4, &x, 4);
	std::memcpy(d + 8, &y, 4);
	std::memcpy(d + 12, &z, 4);

	// velocity, acceleration, yaw, yaw_rate left zero (offsets 16-47)

	// type_mask at offset 48: 0x0DF8 — use position only, ignore rest.
	uint16_t typeMask = 0x0DF8;
	std::memcpy(d + 48, &typeMask, 2);

	d[50] = targetSys;
	d[51] = targetComp;
	d[52] = MAV_FRAME_LOCAL_NED;

	return buildFrame(MSG_SET_POSITION_TARGET_LOCAL_NED, payload);
}

// ---------------------------------------------------------------------------
// buildSetMode()
// ---------------------------------------------------------------------------

QByteArray MavlinkParser::buildSetMode(uint8_t targetSys, uint8_t baseMode,
                                       uint32_t customMode)
{
	// SET_MODE payload: custom_mode(4) + target_system(1) + base_mode(1) = 6 bytes
	QByteArray payload(6, '\0');
	auto *d = reinterpret_cast<uint8_t *>(payload.data());
	std::memcpy(d, &customMode, 4);
	d[4] = targetSys;
	d[5] = baseMode;
	return buildFrame(MSG_SET_MODE, payload);
}

// ---------------------------------------------------------------------------
// Decode helpers
// ---------------------------------------------------------------------------

Heartbeat MavlinkParser::decodeHeartbeat(const QByteArray &payload)
{
	Heartbeat hb{};
	if (payload.size() < 9)
		return hb;

	const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
	std::memcpy(&hb.customMode, d, 4);
	hb.type = d[4];
	hb.autopilot = d[5];
	hb.baseMode = d[6];
	hb.systemStatus = d[7];
	hb.mavlinkVersion = d[8];
	return hb;
}

SysStatus MavlinkParser::decodeSysStatus(const QByteArray &payload)
{
	SysStatus ss{};
	// SYS_STATUS is large; battery fields at specific offsets:
	//   voltage_battery  : uint16 at offset 14
	//   current_battery  : int16  at offset 16
	//   battery_remaining: int8   at offset 30 (after drop_rate_comm etc.)
	if (payload.size() < 31)
		return ss;

	const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
	std::memcpy(&ss.voltageBattery, d + 14, 2);
	std::memcpy(&ss.currentBattery, d + 16, 2);
	ss.batteryRemaining = static_cast<int8_t>(d[30]);
	return ss;
}

LocalPositionNed MavlinkParser::decodeLocalPositionNed(const QByteArray &payload)
{
	LocalPositionNed lp{};
	if (payload.size() < 28)
		return lp;

	const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
	std::memcpy(&lp.timeBootMs, d, 4);
	std::memcpy(&lp.x, d + 4, 4);
	std::memcpy(&lp.y, d + 8, 4);
	std::memcpy(&lp.z, d + 12, 4);
	std::memcpy(&lp.vx, d + 16, 4);
	std::memcpy(&lp.vy, d + 20, 4);
	std::memcpy(&lp.vz, d + 24, 4);
	return lp;
}

CommandAck MavlinkParser::decodeCommandAck(const QByteArray &payload)
{
	CommandAck ack{};
	if (payload.size() < 8) {
		qWarning("MavlinkParser: truncated COMMAND_ACK (expected 8 bytes, got %d)",
		         payload.size());
		return ack;
	}

	const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
	std::memcpy(&ack.command, d, 2);
	ack.result = d[2];
	return ack;
}

StatusText MavlinkParser::decodeStatusText(const QByteArray &payload)
{
	StatusText st{};
	std::memset(st.text, 0, sizeof(st.text));
	if (payload.isEmpty())
		return st;

	const auto *d = reinterpret_cast<const uint8_t *>(payload.constData());
	st.severity = d[0];

	int textLen = qMin(payload.size() - 1, static_cast<int>(sizeof(st.text) - 1));
	if (textLen > 0)
		std::memcpy(st.text, d + 1, textLen);
	return st;
}

} // namespace mavlink
} // namespace laserapp
