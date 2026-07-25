// PCA9685_PerChannel_Config
// Each channel has its own pulse calibration (pmin/pmax), allowed angle
// range (minAngle/maxAngle), and direction (invert). Lets you mix servo
// brands and protect mechanically-limited joints from over-rotation.
//
// Edit the cfg[] table at the top of the file to match your hardware.
//
// Board   : ESP32 dev board
// Wiring  : PCA9685 SDA → GPIO 21, SCL → GPIO 22, VCC → 3V3, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V supply).
// Library : Adafruit PWM Servo Driver Library
// Serial  : 115200 baud, line ending "Newline". Type 'help' for commands.
//
// Pulse values are PCA9685 ticks at 50 Hz: ticks = µs × 4096 / 20000.
// Defaults 102/491 ≈ 500/2400 µs — the safe range for SG90/MG996R-class servos.

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);

const int NUM_CH = 16;

struct ChannelConfig {
  uint16_t pmin;       // pulse value at minAngle
  uint16_t pmax;       // pulse value at maxAngle
  uint8_t  minAngle;   // user-facing minimum (clamped before sending)
  uint8_t  maxAngle;   // user-facing maximum (clamped before sending)
  bool     invert;     // reverse direction (for inverted linkages)
};

// Example mix:
//   ch 0-3 : SG90, full 0-180 range
//   ch 4   : MG996R, mechanically limited to 30-150 (e.g. arm joint)
//   ch 5   : SG90 mounted reversed -> invert
//   ch 6-15: SG90 defaults
ChannelConfig cfg[NUM_CH] = {
  /* 0  */ {102, 491,   0, 180, false},
  /* 1  */ {102, 491,   0, 180, false},
  /* 2  */ {102, 491,   0, 180, false},
  /* 3  */ {102, 491,   0, 180, false},
  /* 4  */ {110, 480,  30, 150, false},
  /* 5  */ {102, 491,   0, 180, true},
  /* 6  */ {102, 491,   0, 180, false},
  /* 7  */ {102, 491,   0, 180, false},
  /* 8  */ {102, 491,   0, 180, false},
  /* 9  */ {102, 491,   0, 180, false},
  /* 10 */ {102, 491,   0, 180, false},
  /* 11 */ {102, 491,   0, 180, false},
  /* 12 */ {102, 491,   0, 180, false},
  /* 13 */ {102, 491,   0, 180, false},
  /* 14 */ {102, 491,   0, 180, false},
  /* 15 */ {102, 491,   0, 180, false},
};

int currentAngles[NUM_CH];

String inputString = "";
bool stringComplete = false;

int angleToPulse(int ch, int angle) {
  angle = constrain(angle, cfg[ch].minAngle, cfg[ch].maxAngle);
  if (cfg[ch].invert) {
    angle = cfg[ch].maxAngle - (angle - cfg[ch].minAngle);
  }
  return map(angle, cfg[ch].minAngle, cfg[ch].maxAngle, cfg[ch].pmin, cfg[ch].pmax);
}

void moveChannel(int ch, int requestedAngle) {
  int safeAngle = constrain(requestedAngle, cfg[ch].minAngle, cfg[ch].maxAngle);
  pwm.setPWM(ch, 0, angleToPulse(ch, safeAngle));
  currentAngles[ch] = safeAngle;

  if (safeAngle != requestedAngle) {
    Serial.print("⚠️ ch"); Serial.print(ch);
    Serial.print(" requested "); Serial.print(requestedAngle);
    Serial.print("° clamped to "); Serial.print(safeAngle);
    Serial.println("°");
  } else {
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" → "); Serial.println(safeAngle);
  }
}

void dumpConfig() {
  Serial.println("ch | pmin pmax | minA maxA | inv");
  for (int i = 0; i < NUM_CH; i++) {
    Serial.print(' '); if (i < 10) Serial.print(' '); Serial.print(i);
    Serial.print(" | ");  Serial.print(cfg[i].pmin);
    Serial.print("  ");   Serial.print(cfg[i].pmax);
    Serial.print(" |  "); Serial.print(cfg[i].minAngle);
    Serial.print("  ");   Serial.print(cfg[i].maxAngle);
    Serial.print("   | "); Serial.println(cfg[i].invert ? "Y" : "N");
  }
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("set ")) {
    int sp1 = cmd.indexOf(' ', 4);
    if (sp1 == -1) { Serial.println("❌ Use: set <ch> <ang>"); return; }
    int ch  = cmd.substring(4, sp1).toInt();
    int ang = cmd.substring(sp1 + 1).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    moveChannel(ch, ang);
    return;
  }

  if (cmd == "config" || cmd == "dump") { dumpConfig(); return; }

  if (cmd == "show") {
    for (int i = 0; i < NUM_CH; i++) {
      Serial.print("ch"); if (i < 10) Serial.print(' '); Serial.print(i);
      Serial.print(": "); Serial.println(currentAngles[i]);
    }
    return;
  }

  if (cmd == "help") {
    Serial.println("Per-channel config sketch — clamps requested angles to safe ranges,");
    Serial.println("uses per-channel pulse calibration, and supports inverted mounts.");
    Serial.println("Edit the cfg[] table at the top of the file to match your hardware.");
    Serial.println("Commands:");
    Serial.println("  set <ch> <ang>  - move (clamped to channel's minAngle/maxAngle)");
    Serial.println("  config          - print configuration table");
    Serial.println("  show            - print current angles");
    return;
  }

  Serial.print("❌ Unknown: ");
  Serial.println(cmd);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  // Verify the PCA9685 is actually on the bus before using it.
  Wire.beginTransmission(PCA_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("❌ PCA9685 not found at 0x40. Check wiring (SDA=21, SCL=22) and power, then reset.");
    while (true) delay(1000);  // Halt — nothing works without the driver board
  }

  pwm.begin();
  pwm.setPWMFreq(50);
  delay(10);

  // Initialise each channel to the midpoint of its allowed range.
  for (int i = 0; i < NUM_CH; i++) {
    int mid = (cfg[i].minAngle + cfg[i].maxAngle) / 2;
    currentAngles[i] = mid;
    pwm.setPWM(i, 0, angleToPulse(i, mid));
  }

  Serial.println("=== PCA9685 Per-Channel Config ===");
  Serial.println("Each channel respects its own pulse calibration, angle limits, and inversion.");
  Serial.println("Type 'help' for commands.");
  dumpConfig();
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    handleCommand(inputString);
    inputString = "";
    stringComplete = false;
  }
}

void serialEvent() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n')                       stringComplete = true;
    else if (inputString.length() < 64)  inputString += c;
  }
}
