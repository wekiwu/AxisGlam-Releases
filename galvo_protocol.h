// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// galvo_protocol.h — JCZ/BJJCZ LMC (Laser Marking Controller) protocol constants.
//
// Protocol reference: meerk40t/balormk (MIT license)
//   https://github.com/meerk40t/meerk40t/tree/main/meerk40t/balormk
//
// The JCZ/BJJCZ controller family is connected via USB bulk transfer:
//   - VID 0x9588, PID 0x9899
//   - Write endpoint: 0x02 (bulk out)
//   - Read  endpoint: 0x88 (bulk in)
//
// Commands are 12 bytes each: 6 little-endian uint16 values.
//   struct LmcCommand { uint16_t cmd, v1, v2, v3, v4, v5; };
//
// Two command classes:
//   - Single/immediate commands (0x0000–0x7FFF): sent as 12-byte packets.
//     Controller responds with 8 bytes.
//   - List commands (0x8000–0xFFFF): written into a 0xC00-byte list buffer
//     (256 commands × 12 bytes per command = 3072 bytes per list packet).
//     List packets are queued and executed with ExecuteList (0x0005).
//
// Coordinate system:
//   - Galvo field: 0x0000–0xFFFF (65536 units)
//   - Center of field: 0x8000 (32768)
//   - Mapping: pixelCoord = 0x8000 + (mm_offset * scale)
//   - Scale depends on field size and correction table

#include <cstdint>

namespace laserapp {
namespace galvo {

// ===========================================================================
// USB identifiers
// ===========================================================================
constexpr uint16_t USB_VID            = 0x9588;
constexpr uint16_t USB_PID            = 0x9899;
constexpr uint8_t  USB_EP_WRITE       = 0x02;   // bulk out
constexpr uint8_t  USB_EP_READ        = 0x88;   // bulk in

// ===========================================================================
// Packet sizes
// ===========================================================================
constexpr int CMD_SIZE                = 12;      // bytes per command (6 × uint16)
constexpr int LIST_PACKET_SIZE        = 0xC00;   // 3072 bytes per list packet
constexpr int LIST_CMDS_PER_PACKET    = 256;     // 3072 / 12
constexpr int RESPONSE_SIZE           = 8;       // bytes per read response

// ===========================================================================
// NOP / empty list entry
// ===========================================================================
// Used to fill unused slots in list packets:
//   listEndOfList (0x8002) with all-zero params
constexpr uint16_t NOP_CMD            = 0x8002;

// ===========================================================================
// Single (immediate) commands — 0x0000–0x007F
// ===========================================================================
constexpr uint16_t DisableLaser       = 0x0002;
constexpr uint16_t EnableLaser        = 0x0004;
constexpr uint16_t ExecuteList        = 0x0005;
constexpr uint16_t SetPwmPulseWidth   = 0x0006;
constexpr uint16_t GetVersion         = 0x0007;
constexpr uint16_t GetSerialNo        = 0x0009;
constexpr uint16_t GetListStatus      = 0x000A;
constexpr uint16_t GetPositionXY      = 0x000C;
constexpr uint16_t GotoXY             = 0x000D;
constexpr uint16_t LaserSignalOff     = 0x000E;
constexpr uint16_t LaserSignalOn      = 0x000F;
constexpr uint16_t WriteCorLine       = 0x0010;
constexpr uint16_t ResetList          = 0x0012;
constexpr uint16_t RestartList        = 0x0013;
constexpr uint16_t GetExecStatus      = 0x0014;
constexpr uint16_t WriteCorTable      = 0x0015;
constexpr uint16_t SetControlMode     = 0x0016;
constexpr uint16_t SetDelayMode       = 0x0017;
constexpr uint16_t SetMaxPolyDelay    = 0x0018;
constexpr uint16_t SetEndOfList       = 0x0019;
constexpr uint16_t SetFirstPulseKiller= 0x001A;
constexpr uint16_t SetLaserMode       = 0x001B;
constexpr uint16_t SetTiming          = 0x001C;
constexpr uint16_t SetStandby         = 0x001D;
constexpr uint16_t SetPwmHalfPeriod   = 0x001E;
constexpr uint16_t StopExecute        = 0x001F;
constexpr uint16_t StopList           = 0x0020;
constexpr uint16_t WritePort          = 0x0021;
constexpr uint16_t WriteAnalogPort1   = 0x0022;
constexpr uint16_t WriteAnalogPort2   = 0x0023;
constexpr uint16_t WriteAnalogPortX   = 0x0024;
constexpr uint16_t ReadPort           = 0x0025;
constexpr uint16_t SetAxisMotionParam = 0x0026;
constexpr uint16_t SetAxisOriginParam = 0x0027;
constexpr uint16_t AxisGoOrigin       = 0x0028;
constexpr uint16_t MoveAxisTo         = 0x0029;
constexpr uint16_t GetAxisPos         = 0x002A;
constexpr uint16_t GetFlyWaitCount    = 0x002B;
constexpr uint16_t GetMarkCount       = 0x002D;
constexpr uint16_t SetFpkParam2       = 0x002E;
constexpr uint16_t FiberPulseWidth    = 0x002F;
constexpr uint16_t FiberGetConfigExt  = 0x0030;
constexpr uint16_t InputPort          = 0x0031;
constexpr uint16_t SetFlyRes          = 0x0032;
constexpr uint16_t Fiber_SetMo        = 0x0033;   // MO open(1)/close(0)
constexpr uint16_t Fiber_GetStMO_AP   = 0x0034;
constexpr uint16_t GetUserData        = 0x0036;
constexpr uint16_t GetFlySpeed        = 0x0038;
constexpr uint16_t DisableZ           = 0x0039;
constexpr uint16_t EnableZ            = 0x003A;
constexpr uint16_t SetZData           = 0x003B;
constexpr uint16_t SetSPISimmerCurrent= 0x003C;
constexpr uint16_t Reset              = 0x0040;
constexpr uint16_t GetMarkTime        = 0x0041;
constexpr uint16_t SetFpkParam        = 0x0062;

// ===========================================================================
// List (buffered) commands — 0x8000–0x80FF
// ===========================================================================
constexpr uint16_t ListJumpTo         = 0x8001;   // Jump galvos to (x,y)
constexpr uint16_t ListEndOfList      = 0x8002;   // End-of-list marker
constexpr uint16_t ListLaserOnPoint   = 0x8003;   // Fire laser at point for duration
constexpr uint16_t ListDelayTime      = 0x8004;   // Delay in 10µs units
constexpr uint16_t ListMarkTo         = 0x8005;   // Mark (engrave) to (x,y)
constexpr uint16_t ListJumpSpeed      = 0x8006;   // Set jump speed
constexpr uint16_t ListLaserOnDelay   = 0x8007;   // Set laser-on delay
constexpr uint16_t ListLaserOffDelay  = 0x8008;   // Set laser-off delay
constexpr uint16_t ListMarkFreq       = 0x800A;   // Set mark frequency
constexpr uint16_t ListMarkPowerRatio = 0x800B;   // Set mark power ratio
constexpr uint16_t ListMarkSpeed      = 0x800C;   // Set mark speed
constexpr uint16_t ListJumpDelay      = 0x800D;   // Set jump delay
constexpr uint16_t ListPolygonDelay   = 0x800F;   // Set polygon delay
constexpr uint16_t ListWritePort      = 0x8011;   // Write port bits during list
constexpr uint16_t ListMarkCurrent    = 0x8012;   // Set mark current
constexpr uint16_t ListMarkFreq2      = 0x8013;   // Set mark frequency (alt)
constexpr uint16_t ListFlyEnable      = 0x801A;   // Enable on-the-fly mode
constexpr uint16_t ListQSwitchPeriod  = 0x801B;   // Set Q-switch period
constexpr uint16_t ListDirectLaserSw  = 0x801C;   // Direct laser switch
constexpr uint16_t ListFlyDelay       = 0x801D;   // On-the-fly delay
constexpr uint16_t ListSetCo2FPK      = 0x801E;   // CO2 first pulse killer
constexpr uint16_t ListFlyWaitInput   = 0x801F;   // Fly wait for input
constexpr uint16_t ListFiberOpenMO    = 0x8021;   // MO open/close in list
constexpr uint16_t ListWaitForInput   = 0x8022;   // Wait for input
constexpr uint16_t ListChangeMarkCount= 0x8023;   // Change mark count
constexpr uint16_t ListSetWeldPower   = 0x8024;   // Weld power wave
constexpr uint16_t ListEnableWeldPower= 0x8025;   // Enable weld power wave
constexpr uint16_t ListFiberYLPMPW    = 0x8026;   // YLPM pulse width
constexpr uint16_t ListFlyEncoderCnt  = 0x8028;   // Fly encoder count
constexpr uint16_t ListSetDaZWord     = 0x8029;   // Set DA Z word
constexpr uint16_t ListJptSetParam    = 0x8050;   // JPT set parameter
constexpr uint16_t ListReadyMark      = 0x8051;   // Ready-mark (list start)

// ===========================================================================
// Status flags (from GetListStatus / GetExecStatus responses)
// ===========================================================================
constexpr uint16_t STATUS_BUSY        = 0x04;
constexpr uint16_t STATUS_READY       = 0x20;
constexpr uint16_t STATUS_AXIS        = 0x40;

// ===========================================================================
// Coordinate constants
// ===========================================================================
constexpr uint16_t GALVO_CENTER       = 0x8000;   // Center of field
constexpr uint16_t GALVO_MIN          = 0x0000;
constexpr uint16_t GALVO_MAX          = 0xFFFF;

// ===========================================================================
// Laser source types (affects initialization sequence)
// ===========================================================================
enum class LaserSource {
    Fiber,     // IPG, Raycus, JPT, MAX fiber lasers
    CO2,       // CO2 RF-excited galvo lasers
    UV,        // UV solid-state lasers
    MOPA,      // MOPA fiber (variable pulse width)
    Green,     // 532nm green lasers
    Diode,     // Direct diode lasers
};

// ===========================================================================
// Driver state machine
// ===========================================================================
enum class DriverState {
    Rapid    = 0,   // Idle — galvos can be repositioned freely
    Light    = 1,   // Red light preview — showing outline with guide laser
    Program  = 2,   // Marking — actively engraving/cutting
    Raw      = 3,   // Raw command mode — debug/direct control
};

// ===========================================================================
// Default initialization parameters (from meerk40t defaults)
// ===========================================================================
struct GalvoDefaults {
    uint16_t controlMode       = 0;
    uint16_t laserMode         = 1;      // 0=CO2, 1=Fiber, 2=UV, 4=custom
    uint16_t delayMode         = 0;
    uint16_t timingMode        = 1;
    uint16_t standbyParam1     = 2000;
    uint16_t standbyParam2     = 20;
    uint16_t firstPulseKiller  = 200;    // µs
    uint16_t pwmHalfPeriod     = 5;      // 100ns units → PRF = 1/(2*half_period*100ns)
    uint16_t pwmPulseWidth     = 5;      // 100ns units
    double   defaultRapidSpeed = 5000;   // mm/s
    double   defaultMarkSpeed  = 1000;   // mm/s
    double   defaultFrequency  = 20.0;   // kHz
    double   defaultPower      = 50.0;   // percent
    uint16_t fpk2_p1 = 0, fpk2_p2 = 0, fpk2_p3 = 0, fpk2_p4 = 0;
    uint16_t flyRes1 = 0, flyRes2 = 0, flyRes3 = 0, flyRes4 = 0;
    int      delayOpenMo       = 8;      // ms, delay after opening MO (fiber)
    int      delayEnd          = 300;    // µs, delay at end of mark
    int      jumpDelay         = 100;    // µs
    int      laserOnDelay      = 100;    // µs
    int      laserOffDelay     = 100;    // µs
    int      polygonDelay      = 100;    // µs
};

// ===========================================================================
// Helper: pack a command into 12 bytes
// ===========================================================================
inline void packCommand(uint8_t *out, uint16_t cmd,
                        uint16_t v1 = 0, uint16_t v2 = 0,
                        uint16_t v3 = 0, uint16_t v4 = 0, uint16_t v5 = 0)
{
    // Little-endian packing
    auto put16 = [](uint8_t *p, uint16_t v) {
        p[0] = static_cast<uint8_t>(v & 0xFF);
        p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    };
    put16(out + 0,  cmd);
    put16(out + 2,  v1);
    put16(out + 4,  v2);
    put16(out + 6,  v3);
    put16(out + 8,  v4);
    put16(out + 10, v5);
}

// ===========================================================================
// Helper: convert mm position to galvo units
// ===========================================================================
inline uint16_t mmToGalvo(double mm, double fieldSizeMm) {
    // Map: -fieldSize/2 .. +fieldSize/2 → 0x0000 .. 0xFFFF
    double normalized = mm / fieldSizeMm;  // -0.5 .. +0.5
    int raw = static_cast<int>(GALVO_CENTER + normalized * 0xFFFF);
    if (raw < GALVO_MIN) raw = GALVO_MIN;
    if (raw > GALVO_MAX) raw = GALVO_MAX;
    return static_cast<uint16_t>(raw);
}

// ===========================================================================
// Helper: convert speed (mm/s) to internal hardware units
// Speed scaling depends on hardware; meerk40t uses the formula:
//   internal = speed * (0x8000 / rapid_speed)
// Clamped to 0xFFFF.
// ===========================================================================
inline uint16_t speedToHw(double speedMmPerSec, double fieldSizeMm = 110.0) {
    // Roughly: internal = speed * 65536 / (fieldSize * correction_factor)
    // The exact formula varies by firmware version; this is a reasonable default.
    double factor = 65536.0 / fieldSizeMm;
    int hw = static_cast<int>(speedMmPerSec * factor / 100.0);
    if (hw > 0xFFFF) hw = 0xFFFF;
    if (hw < 1) hw = 1;
    return static_cast<uint16_t>(hw);
}

// ===========================================================================
// Helper: convert frequency (kHz) to hardware period value
// ===========================================================================
inline uint16_t freqToHw(double freqKHz, double baseFreq = 20000.0) {
    if (freqKHz <= 0) return 0;
    double period = baseFreq / freqKHz;
    int hw = static_cast<int>(period);
    if (hw > 0xFFFF) hw = 0xFFFF;
    if (hw < 1) hw = 1;
    return static_cast<uint16_t>(hw);
}

// ===========================================================================
// Helper: convert power percent (0-100) to 12-bit DAC value (0-4095)
// ===========================================================================
inline uint16_t powerToHw(double percent) {
    int hw = static_cast<int>(percent * 40.95);  // 100% = 4095
    if (hw > 4095) hw = 4095;
    if (hw < 0) hw = 0;
    return static_cast<uint16_t>(hw);
}

} // namespace galvo
} // namespace laserapp
