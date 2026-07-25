// PCA9685_Calibration_Wizard
// Interactively find true SERVO_MIN / SERVO_MAX pulse values per channel.
// Workflow:
//   1. `ch <n>`         — pick a channel
//   2. `+`  / `-`       — nudge the pulse ±5 (use ++/-- for ±25)
//   3. When the horn just touches the 0° endpoint, type `setmin`
//   4. Nudge to the 180° endpoint, type `setmax`
//   5. `save` to persist to NVS, `dump` to print paste-ready C arrays
//
// Useful when mixing servo brands (SG90, MG996R, MG90, etc.) on one PCA9685.
//
// Board   : ESP32 dev board
// Wiring  : PCA9685 SDA → GPIO 21, SCL → GPIO 22, VCC → 3V3, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V supply).
// Library : Adafruit PWM Servo Driver Library (Preferences is built into the
//           ESP32 Arduino core)
// Serial  : 115200 baud, line ending "Newline". Type 'help' for commands.

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Preferences.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);
Preferences prefs;

const int NUM_CH = 16;

// Default endpoints: safe SG90/MG996R pulse range ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const uint16_t DEFAULT_PMIN = 102;   // ≈ 500 µs
const uint16_t DEFAULT_PMAX = 491;   // ≈ 2400 µs

struct Cal { uint16_t pmin; uint16_t pmax; };
Cal cal[NUM_CH];

int      currentChannel = 0;
uint16_t currentPulse   = 307;   // ≈ 1500 µs — servo neutral position

String inputString = "";
bool stringComplete = false;

void writePulse(uint16_t p) {
  pwm.setPWM(currentChannel, 0, p);
  currentPulse = p;
  Serial.print("ch"); Serial.print(currentChannel);
  Serial.print(" pulse="); Serial.println(p);
}

void saveCal() {
  prefs.begin("servocal", false);
  prefs.putBytes("cal", cal, sizeof(cal));
  prefs.end();
  Serial.println("💾 Calibration saved to NVS");
}

void loadCal() {
  prefs.begin("servocal", true);
  size_t len = prefs.getBytesLength("cal");
  if (len == sizeof(cal)) {
    prefs.getBytes("cal", cal, sizeof(cal));
    Serial.println("📂 Calibration loaded from NVS");
  } else {
    for (int i = 0; i < NUM_CH; i++) { cal[i].pmin = DEFAULT_PMIN; cal[i].pmax = DEFAULT_PMAX; }
    Serial.println("ℹ️ No saved calibration — using defaults 102/491 (≈500/2400 µs)");
  }
  prefs.end();
}

void dumpCal() {
  Serial.println("Channel | pmin | pmax");
  for (int i = 0; i < NUM_CH; i++) {
    Serial.print("   "); if (i < 10) Serial.print(' '); Serial.print(i);
    Serial.print("   |  "); Serial.print(cal[i].pmin);
    Serial.print(" |  ");   Serial.println(cal[i].pmax);
  }
  Serial.println("\nPaste into your sketch:");
  Serial.print("const uint16_t SERVO_MIN[16] = {");
  for (int i = 0; i < NUM_CH; i++) {
    Serial.print(cal[i].pmin);
    if (i < NUM_CH - 1) Serial.print(',');
  }
  Serial.println("};");
  Serial.print("const uint16_t SERVO_MAX[16] = {");
  for (int i = 0; i < NUM_CH; i++) {
    Serial.print(cal[i].pmax);
    if (i < NUM_CH - 1) Serial.print(',');
  }
  Serial.println("};");
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("ch ")) {
    int ch = cmd.substring(3).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    currentChannel = ch;
    Serial.print("Selected ch"); Serial.println(currentChannel);
    writePulse(currentPulse);
    return;
  }

  // Clamp nudge commands to a safe range. Going below ~50 sends 0 to PCA9685
  // which makes the servo limp — confusing during calibration. Use 'p 0'
  // explicitly if you really want to release the channel.
  const int PULSE_NUDGE_MIN = 50;
  const int PULSE_NUDGE_MAX = 4095;
  if (cmd == "+")  { writePulse(min(PULSE_NUDGE_MAX, (int)currentPulse + 5));  return; }
  if (cmd == "++") { writePulse(min(PULSE_NUDGE_MAX, (int)currentPulse + 25)); return; }
  if (cmd == "-")  { writePulse(max(PULSE_NUDGE_MIN, (int)currentPulse - 5));  return; }
  if (cmd == "--") { writePulse(max(PULSE_NUDGE_MIN, (int)currentPulse - 25)); return; }

  if (cmd.startsWith("p ")) {
    int p = cmd.substring(2).toInt();
    if (p < 0 || p > 4095) { Serial.println("❌ Pulse 0-4095"); return; }
    writePulse(p);
    return;
  }

  if (cmd == "setmin") {
    cal[currentChannel].pmin = currentPulse;
    Serial.print("✅ ch"); Serial.print(currentChannel);
    Serial.print(" pmin = "); Serial.println(currentPulse);
    return;
  }
  if (cmd == "setmax") {
    cal[currentChannel].pmax = currentPulse;
    Serial.print("✅ ch"); Serial.print(currentChannel);
    Serial.print(" pmax = "); Serial.println(currentPulse);
    return;
  }

  if (cmd == "min")  { writePulse(cal[currentChannel].pmin); return; }
  if (cmd == "max")  { writePulse(cal[currentChannel].pmax); return; }
  if (cmd == "save") { saveCal(); return; }
  if (cmd == "load") { loadCal(); return; }
  if (cmd == "dump") { dumpCal(); return; }

  if (cmd == "help") {
    Serial.println("Workflow: pick channel, jog with +/- until horn just touches each endpoint,");
    Serial.println("then mark with setmin / setmax. Save with save, copy out with dump.");
    Serial.println("Commands:");
    Serial.println("  ch <n>      - select channel 0-15");
    Serial.println("  + / -       - nudge pulse ±5");
    Serial.println("  ++ / --     - nudge pulse ±25");
    Serial.println("  p <n>       - set pulse directly (0-4095)");
    Serial.println("  setmin      - mark current pulse as the 0° endpoint");
    Serial.println("  setmax      - mark current pulse as the 180° endpoint");
    Serial.println("  min / max   - jump to current channel's saved pmin / pmax");
    Serial.println("  save        - save calibration table to NVS");
    Serial.println("  load        - reload calibration from NVS");
    Serial.println("  dump        - print table + paste-ready C arrays");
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

  loadCal();

  Serial.println("=== PCA9685 Calibration Wizard ===");
  Serial.println("Type 'help' for commands. Selected ch0.");
  writePulse(currentPulse);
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
