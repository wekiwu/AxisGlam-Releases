/*
 * AxisGlam Auxiliary I/O Firmware
 *
 * Implements the text protocol for AxisGlam's Auxiliary I/O system.
 * Upload this sketch to an Arduino (Uno, Nano, Mega, etc.) and connect
 * via USB serial. In AxisGlam, open View > Panels > Show Auxiliary I/O,
 * select the COM port, set baud to 115200, and click Add Device + Connect.
 *
 * Protocol: newline-terminated text commands.
 *   Command              Response
 *   -------              --------
 *   PING                 OK PONG
 *   INFO                 OK name=AxisGlam-Aux type=Arduino version=1.1
 *   DIGITAL_WRITE p v    OK
 *   DIGITAL_READ p       OK v          (0 or 1)
 *   ANALOG_READ p        OK v          (0-1023)
 *   PWM p v              OK            (analogWrite, 0-255)
 *   SERVO p a            OK            (angle 0-180, requires Servo lib)
 *   CONVEYOR START       OK
 *   CONVEYOR STOP        OK
 *   CONVEYOR SPEED v     OK            (0-255)
 *   CONVEYOR DIR v       OK            (0=forward, 1=reverse)
 *   WATCH p              OK            (monitor pin, sends PIN p v on change)
 *   UNWATCH p            OK            (stop monitoring pin)
 *   UNWATCH_ALL          OK            (stop monitoring all pins)
 *
 * Unsolicited output:
 *   PIN p v              Sent when a watched pin changes state
 *
 * Conveyor wiring (adjust pins to match your setup):
 *   CONVEYOR_EN_PIN   (6)  - PWM speed via analogWrite
 *   CONVEYOR_DIR_PIN  (7)  - direction HIGH/LOW
 *
 * License: same as AxisGlam (see repository root)
 */

#include <Servo.h>

// ─── Configuration ──────────────────────────────────────────────────────────

#define SERIAL_BAUD  115200
#define MAX_CMD_LEN  64

// Conveyor motor pins (adjust for your wiring)
#define CONVEYOR_EN_PIN   6
#define CONVEYOR_DIR_PIN  7

// Pin watch polling interval (milliseconds)
#define WATCH_POLL_MS  50

// ─── Globals ────────────────────────────────────────────────────────────────

static char cmdBuf[MAX_CMD_LEN + 1];
static uint8_t cmdLen = 0;

// Conveyor state
static bool     convRunning  = false;
static uint8_t  convSpeed    = 128;
static uint8_t  convDir      = 0;  // 0 = forward

// Servo instances (created on demand)
#define MAX_SERVOS 4
static Servo servos[MAX_SERVOS];
static int8_t servoPins[MAX_SERVOS] = {-1, -1, -1, -1};

// Pin watch state
#define MAX_WATCHES 12
static int8_t  watchPins[MAX_WATCHES];
static uint8_t watchStates[MAX_WATCHES];
static uint8_t watchCount = 0;
static unsigned long lastWatchPoll = 0;

// ─── Helpers ────────────────────────────────────────────────────────────────

// Find or allocate a Servo slot for the given pin. Returns index or -1.
static int8_t servoSlot(int pin) {
	for (int8_t i = 0; i < MAX_SERVOS; i++) {
		if (servoPins[i] == pin) return i;
	}
	for (int8_t i = 0; i < MAX_SERVOS; i++) {
		if (servoPins[i] < 0) {
			servoPins[i] = pin;
			servos[i].attach(pin);
			return i;
		}
	}
	return -1;
}

// Skip whitespace, return pointer to next token.
static char *skipWs(char *p) {
	while (*p == ' ' || *p == '\t') p++;
	return p;
}

// Parse an integer at *p, advance p past it. Returns true on success.
static bool parseInt(char *&p, int &out) {
	p = skipWs(p);
	if (*p == '\0') return false;
	char *end;
	long v = strtol(p, &end, 10);
	if (end == p) return false;
	out = (int)v;
	p = end;
	return true;
}

// Case-insensitive prefix match. Returns pointer past the prefix or NULL.
static char *matchCmd(char *buf, const char *prefix) {
	while (*prefix) {
		char a = *buf, b = *prefix;
		if (a >= 'a' && a <= 'z') a -= 32;
		if (b >= 'a' && b <= 'z') b -= 32;
		if (a != b) return NULL;
		buf++;
		prefix++;
	}
	return buf;
}

// ─── Watch helpers ──────────────────────────────────────────────────────────

static bool addWatch(int pin) {
	// Check if already watched
	for (uint8_t i = 0; i < watchCount; i++) {
		if (watchPins[i] == pin) return true;  // already watching
	}
	if (watchCount >= MAX_WATCHES) return false;
	pinMode(pin, INPUT_PULLUP);
	watchPins[watchCount] = (int8_t)pin;
	watchStates[watchCount] = digitalRead(pin);
	watchCount++;
	return true;
}

static bool removeWatch(int pin) {
	for (uint8_t i = 0; i < watchCount; i++) {
		if (watchPins[i] == pin) {
			// Shift remaining entries down
			for (uint8_t j = i; j < watchCount - 1; j++) {
				watchPins[j] = watchPins[j + 1];
				watchStates[j] = watchStates[j + 1];
			}
			watchCount--;
			return true;
		}
	}
	return false;
}

static void removeAllWatches() {
	watchCount = 0;
}

static void pollWatches() {
	for (uint8_t i = 0; i < watchCount; i++) {
		uint8_t val = digitalRead(watchPins[i]);
		if (val != watchStates[i]) {
			watchStates[i] = val;
			Serial.print(F("PIN "));
			Serial.print(watchPins[i]);
			Serial.print(' ');
			Serial.println(val);
		}
	}
}

// ─── Conveyor helpers ───────────────────────────────────────────────────────

static void conveyorApply() {
	if (convRunning) {
		digitalWrite(CONVEYOR_DIR_PIN, convDir ? HIGH : LOW);
		analogWrite(CONVEYOR_EN_PIN, convSpeed);
	} else {
		analogWrite(CONVEYOR_EN_PIN, 0);
	}
}

// ─── Command dispatch ───────────────────────────────────────────────────────

static void processCommand(char *cmd) {
	char *p;

	// PING
	if (matchCmd(cmd, "PING")) {
		Serial.println(F("OK PONG"));
		return;
	}

	// INFO
	if (matchCmd(cmd, "INFO")) {
		Serial.println(F("OK name=AxisGlam-Aux type=Arduino version=1.1"));
		return;
	}

	// DIGITAL_WRITE pin value
	if ((p = matchCmd(cmd, "DIGITAL_WRITE"))) {
		int pin, val;
		if (parseInt(p, pin) && parseInt(p, val)) {
			pinMode(pin, OUTPUT);
			digitalWrite(pin, val ? HIGH : LOW);
			Serial.println(F("OK"));
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// DIGITAL_READ pin
	if ((p = matchCmd(cmd, "DIGITAL_READ"))) {
		int pin;
		if (parseInt(p, pin)) {
			pinMode(pin, INPUT);
			int val = digitalRead(pin);
			Serial.print(F("OK "));
			Serial.println(val);
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// ANALOG_READ pin
	if ((p = matchCmd(cmd, "ANALOG_READ"))) {
		int pin;
		if (parseInt(p, pin)) {
			int val = analogRead(pin);
			Serial.print(F("OK "));
			Serial.println(val);
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// PWM pin value
	if ((p = matchCmd(cmd, "PWM"))) {
		int pin, val;
		if (parseInt(p, pin) && parseInt(p, val)) {
			pinMode(pin, OUTPUT);
			analogWrite(pin, constrain(val, 0, 255));
			Serial.println(F("OK"));
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// SERVO pin angle
	if ((p = matchCmd(cmd, "SERVO"))) {
		int pin, angle;
		if (parseInt(p, pin) && parseInt(p, angle)) {
			int8_t slot = servoSlot(pin);
			if (slot >= 0) {
				servos[slot].write(constrain(angle, 0, 180));
				Serial.println(F("OK"));
			} else {
				Serial.println(F("ERROR max servos"));
			}
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// WATCH pin — begin monitoring for state changes
	if ((p = matchCmd(cmd, "WATCH"))) {
		// Check for WATCH vs WATCH_ALL — but WATCH_ALL is not a command,
		// only UNWATCH_ALL. So any "WATCH" not matching WATCH_ prefix is WATCH pin.
		int pin;
		if (parseInt(p, pin)) {
			if (addWatch(pin)) {
				Serial.println(F("OK"));
			} else {
				Serial.println(F("ERROR max watches"));
			}
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// UNWATCH_ALL — stop monitoring all pins (must match before UNWATCH)
	if (matchCmd(cmd, "UNWATCH_ALL")) {
		removeAllWatches();
		Serial.println(F("OK"));
		return;
	}

	// UNWATCH pin — stop monitoring a specific pin
	if ((p = matchCmd(cmd, "UNWATCH"))) {
		int pin;
		if (parseInt(p, pin)) {
			removeWatch(pin);
			Serial.println(F("OK"));
		} else {
			Serial.println(F("ERROR bad args"));
		}
		return;
	}

	// CONVEYOR subcommands
	if ((p = matchCmd(cmd, "CONVEYOR"))) {
		p = skipWs(p);

		if (matchCmd(p, "START"))  { convRunning = true;  conveyorApply(); Serial.println(F("OK")); return; }
		if (matchCmd(p, "STOP"))   { convRunning = false; conveyorApply(); Serial.println(F("OK")); return; }

		char *sp;
		if ((sp = matchCmd(p, "SPEED"))) {
			int val;
			if (parseInt(sp, val)) {
				convSpeed = constrain(val, 0, 255);
				conveyorApply();
				Serial.println(F("OK"));
			} else {
				Serial.println(F("ERROR bad args"));
			}
			return;
		}
		if ((sp = matchCmd(p, "DIR"))) {
			int val;
			if (parseInt(sp, val)) {
				convDir = val ? 1 : 0;
				conveyorApply();
				Serial.println(F("OK"));
			} else {
				Serial.println(F("ERROR bad args"));
			}
			return;
		}

		Serial.println(F("ERROR unknown conveyor cmd"));
		return;
	}

	Serial.println(F("ERROR unknown cmd"));
}

// ─── Arduino entry points ───────────────────────────────────────────────────

void setup() {
	Serial.begin(SERIAL_BAUD);
	while (!Serial) { ; }  // Wait for USB serial (Leonardo/Micro)

	// Conveyor pins
	pinMode(CONVEYOR_EN_PIN, OUTPUT);
	pinMode(CONVEYOR_DIR_PIN, OUTPUT);
	analogWrite(CONVEYOR_EN_PIN, 0);

	// Initialize watch arrays
	for (uint8_t i = 0; i < MAX_WATCHES; i++) {
		watchPins[i] = -1;
		watchStates[i] = 0;
	}
}

void loop() {
	// Process serial commands
	while (Serial.available()) {
		char c = Serial.read();
		if (c == '\n' || c == '\r') {
			if (cmdLen > 0) {
				cmdBuf[cmdLen] = '\0';
				processCommand(cmdBuf);
				cmdLen = 0;
			}
		} else if (cmdLen < MAX_CMD_LEN) {
			cmdBuf[cmdLen++] = c;
		}
	}

	// Poll watched pins for state changes
	if (watchCount > 0) {
		unsigned long now = millis();
		if (now - lastWatchPoll >= WATCH_POLL_MS) {
			lastWatchPoll = now;
			pollWatches();
		}
	}
}
