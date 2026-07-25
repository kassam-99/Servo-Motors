// PCA9685_AutoDetect_INA219
// Fully automatic detection of connected servos by measuring current draw
// on the PCA9685's V+ rail with an INA219 current sensor. No user input.
//
// HOW IT WORKS:
//   1. Release all PCA9685 channels (PWM = 0) → baseline current.
//   2. For each channel 0..15:
//        a. Wiggle the channel (alternating pulses around 90°)
//        b. Sample peak current during the wiggle
//        c. Release the channel
//        d. If peak − baseline > threshold (default 40 mA) → mark CONNECTED
//   3. Re-energize only the connected channels at 90°.
//
// WIRING (INA219 in series with PCA9685's servo supply):
//
//             ┌─────────────────────────────────────────────────┐
//             │                                                 │
//   +5/6 V ───┤ V+    INA219    V- ├──── PCA9685 V+ terminal    │
//             │                                                 │
//   GND   ────┴── GND ── (common with ESP32 GND)                │
//             │                                                 │
//             ├── SDA ── ESP32 GPIO 21 ── PCA9685 SDA           │
//             └── SCL ── ESP32 GPIO 22 ── PCA9685 SCL           │
//
//   Set INA219 address to 0x41 (solder the A0 jumper).
//   PCA9685 stays at default 0x40.
//
// LIBRARIES (Library Manager):
//   - Adafruit PWM Servo Driver Library
//   - Adafruit INA219
//   - Preferences (built-in to ESP32 Arduino core)
//
// THRESHOLD TUNING:
//   - SG90 active draw: ~150–300 mA → default 40 mA threshold detects it.
//   - MG996R active: 500 mA+ → easy detection.
//   - If you get false positives (empty channels marked connected): raise
//     threshold with `setthresh 80`. False negatives: lower it.
//
// BOARD: ESP32 dev board.  SERIAL: 115200 baud, line ending "Newline".

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Adafruit_INA219.h>
#include <Preferences.h>

const uint8_t PCA_ADDR = 0x40;  // PCA9685 default address
const uint8_t INA_ADDR = 0x41;  // INA219 with A0 jumper soldered

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);
Adafruit_INA219         ina(INA_ADDR);
Preferences prefs;

const int NUM_CH         = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN      = 102;  // ≈ 500 µs → 0°
const int SERVO_MAX      = 491;  // ≈ 2400 µs → 180°
const int DEFAULT_ANGLE  = 90;
const float DEFAULT_THRESHOLD_MA = 40.0f;

bool connected[NUM_CH];
int  currentAngles[NUM_CH];
float thresholdMa = DEFAULT_THRESHOLD_MA;

bool pcaOk = false;
bool inaOk = false;

String inputString = "";
bool stringComplete = false;

// =========================================================================
// HELPERS
// =========================================================================

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void writeChannel(int ch, int angle) {
  pwm.setPWM(ch, 0, angleToPulse(angle));
  currentAngles[ch] = angle;
}

void releaseChannel(int ch) {
  pwm.setPWM(ch, 0, 0);
}

void releaseAll() {
  for (int ch = 0; ch < NUM_CH; ch++) releaseChannel(ch);
}

bool detectI2C(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

// Average current over N quick samples (mA).
float sampleCurrent(int samples) {
  float sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += ina.getCurrent_mA();
    delay(3);
  }
  return sum / samples;
}

// Sample peak current over a duration (mA).
float peakCurrentDuring(unsigned long durationMs) {
  float peak = 0;
  // Subtraction form is safe across millis() rollover, unlike `millis() < end`.
  unsigned long start = millis();
  while (millis() - start < durationMs) {
    float c = ina.getCurrent_mA();
    if (c > peak) peak = c;
    delay(2);
  }
  return peak;
}

// =========================================================================
// AUTO-DETECTION (current-based)
// =========================================================================

void autoScan() {
  if (!inaOk) {
    Serial.println("❌ INA219 not detected — auto-scan unavailable. Wire it at 0x41.");
    return;
  }

  Serial.println();
  Serial.println("=== Auto-scan (current-based) ===");

  // 1. Release everything, let supply settle.
  releaseAll();
  Serial.print("Settling... ");
  delay(600);

  // 2. Establish baseline current.
  float baseline = sampleCurrent(30);
  float busV     = ina.getBusVoltage_V();
  Serial.print("baseline=");
  Serial.print(baseline, 1);
  Serial.print(" mA @ ");
  Serial.print(busV, 2);
  Serial.println(" V");
  Serial.print("threshold=");
  Serial.print(thresholdMa, 1);
  Serial.println(" mA above baseline");
  Serial.println();
  Serial.println("ch | peak (mA) | Δ (mA) | result");
  Serial.println("---+-----------+--------+----------");

  int detected = 0;

  // 3. Probe each channel.
  for (int ch = 0; ch < NUM_CH; ch++) {
    // Wiggle: alternating pulses for ~1 second total, sample peak.
    float peak = 0;
    for (int rep = 0; rep < 4; rep++) {
      pwm.setPWM(ch, 0, angleToPulse(75));
      float p1 = peakCurrentDuring(180);
      pwm.setPWM(ch, 0, angleToPulse(105));
      float p2 = peakCurrentDuring(180);
      if (p1 > peak) peak = p1;
      if (p2 > peak) peak = p2;
    }

    // Release this channel before testing the next one.
    pwm.setPWM(ch, 0, 0);
    delay(150);

    float delta = peak - baseline;
    bool isConn = (delta > thresholdMa);

    Serial.print(ch < 10 ? " " : "");
    Serial.print(ch);
    Serial.print(" |   ");
    Serial.print(peak, 1);
    Serial.print("  |  ");
    Serial.print(delta, 1);
    Serial.print("  | ");
    Serial.println(isConn ? "CONNECTED ✅" : "empty");

    connected[ch] = isConn;
    if (isConn) {
      currentAngles[ch] = DEFAULT_ANGLE;
      detected++;
    }
  }

  // 4. Re-energize only the connected channels at 90°.
  for (int ch = 0; ch < NUM_CH; ch++) {
    if (connected[ch]) pwm.setPWM(ch, 0, angleToPulse(DEFAULT_ANGLE));
  }

  Serial.println();
  Serial.print("Auto-scan complete: ");
  Serial.print(detected);
  Serial.print(" of ");
  Serial.print(NUM_CH);
  Serial.println(" channels detected.");
  showMap();
}

// =========================================================================
// FALLBACK: INTERACTIVE WIGGLE SCAN (no INA219 needed)
// =========================================================================

void wiggleChannel(int ch) {
  int original = currentAngles[ch];
  for (int rep = 0; rep < 3; rep++) {
    pwm.setPWM(ch, 0, angleToPulse(75));  delay(180);
    pwm.setPWM(ch, 0, angleToPulse(105)); delay(180);
  }
  pwm.setPWM(ch, 0, angleToPulse(original));
}

String readLineBlocking() {
  String s = "";
  while (true) {
    if (Serial.available()) {
      char c = (char)Serial.read();
      if (c == '\n') break;
      if (c != '\r') s += c;
    }
    delay(5);
  }
  s.trim();
  s.toLowerCase();
  return s;
}

void interactiveScan() {
  Serial.println();
  Serial.println("=== Interactive scan (visual confirmation) ===");
  Serial.println("y=connected, n=empty, s=skip, q=quit");
  for (int ch = 0; ch < NUM_CH; ch++) {
    Serial.print(">>> ch"); Serial.print(ch); Serial.println(" wiggling ...");
    wiggleChannel(ch);
    Serial.print("    Did ch"); Serial.print(ch); Serial.print(" move? [y/n/s/q]: ");
    String resp = readLineBlocking();
    Serial.println(resp);
    if      (resp == "q") { Serial.println("Aborted."); break; }
    else if (resp == "y") { connected[ch] = true;  currentAngles[ch] = DEFAULT_ANGLE;
                            pwm.setPWM(ch, 0, angleToPulse(DEFAULT_ANGLE)); }
    else if (resp == "n") { connected[ch] = false; releaseChannel(ch); }
  }
  showMap();
}

// =========================================================================
// MAP / MARK / SHOW
// =========================================================================

void showMap() {
  Serial.println();
  Serial.println("Channel | Connected | Current Angle");
  Serial.println("--------+-----------+--------------");
  int total = 0;
  for (int ch = 0; ch < NUM_CH; ch++) {
    Serial.print("   "); if (ch < 10) Serial.print(' ');
    Serial.print(ch); Serial.print("   |    ");
    if (connected[ch]) { Serial.print("YES"); total++; } else Serial.print(" no");
    Serial.print("    |   ");
    if (connected[ch]) { Serial.print(currentAngles[ch]); Serial.println("°"); }
    else Serial.println(" -");
  }
  Serial.print("Total connected: "); Serial.print(total);
  Serial.print(" / "); Serial.println(NUM_CH);
}

void markList(String csv, bool value) {
  int start = 0;
  int n = 0;
  while (start < (int)csv.length()) {
    int comma = csv.indexOf(',', start);
    if (comma == -1) comma = csv.length();
    String tok = csv.substring(start, comma);
    tok.trim();
    // Validate token is purely numeric — toInt() returns 0 for garbage,
    // which would silently (un)mark channel 0 on a typo like "mark x".
    bool numeric = tok.length() > 0;
    for (unsigned int i = 0; i < tok.length(); i++) {
      if (!isDigit(tok[i])) { numeric = false; break; }
    }
    if (numeric) {
      int ch = tok.toInt();
      if (ch >= 0 && ch < NUM_CH) {
        connected[ch] = value;
        if (value) {
          currentAngles[ch] = DEFAULT_ANGLE;
          pwm.setPWM(ch, 0, angleToPulse(DEFAULT_ANGLE));
        } else {
          releaseChannel(ch);
        }
        n++;
      }
    }
    start = comma + 1;
  }
  Serial.print(value ? "✅ marked " : "✖️ unmarked ");
  Serial.print(n); Serial.println(" channel(s)");
}

// =========================================================================
// LIVE CURRENT READOUT
// =========================================================================

void showCurrent() {
  if (!inaOk) { Serial.println("❌ INA219 not detected"); return; }
  float current = ina.getCurrent_mA();
  float busV    = ina.getBusVoltage_V();
  float shuntV  = ina.getShuntVoltage_mV();
  float power   = ina.getPower_mW();

  Serial.print("Current: "); Serial.print(current, 1); Serial.println(" mA");
  Serial.print("Bus V:   "); Serial.print(busV, 2);    Serial.println(" V");
  Serial.print("Shunt V: "); Serial.print(shuntV, 2);  Serial.println(" mV");
  Serial.print("Power:   "); Serial.print(power, 1);   Serial.println(" mW");
}

// =========================================================================
// PERSISTENCE
// =========================================================================

void saveAll() {
  prefs.begin("autodetect", false);
  prefs.putBytes("conn",   connected,     sizeof(connected));
  prefs.putBytes("angles", currentAngles, sizeof(currentAngles));
  prefs.putFloat("thresh", thresholdMa);
  prefs.end();
  Serial.println("💾 Map + angles + threshold saved to NVS");
}

void loadAll() {
  prefs.begin("autodetect", true);
  size_t lc = prefs.getBytesLength("conn");
  size_t la = prefs.getBytesLength("angles");
  if (lc == sizeof(connected) && la == sizeof(currentAngles)) {
    prefs.getBytes("conn",   connected,     sizeof(connected));
    prefs.getBytes("angles", currentAngles, sizeof(currentAngles));
    Serial.println("📂 Map + angles loaded from NVS");
  } else {
    for (int ch = 0; ch < NUM_CH; ch++) {
      connected[ch] = false;
      currentAngles[ch] = DEFAULT_ANGLE;
    }
    Serial.println("ℹ️ No saved map — defaults applied");
  }
  thresholdMa = prefs.getFloat("thresh", DEFAULT_THRESHOLD_MA);
  Serial.print("Threshold: "); Serial.print(thresholdMa, 1); Serial.println(" mA");
  prefs.end();
}

// =========================================================================
// COMMAND HANDLER
// =========================================================================

void printHelp() {
  Serial.println();
  Serial.println("=== PCA9685 Auto-Detect (INA219) ===");
  Serial.println("Detection:");
  Serial.println("  auto             - automatic scan via current sensing (no human needed)");
  Serial.println("  scan             - interactive wiggle scan (you confirm y/n)");
  Serial.println("  setthresh <mA>   - tune detection threshold (default 40 mA)");
  Serial.println("  current          - show live INA219 readings (mA, V, mW)");
  Serial.println();
  Serial.println("Manual marking:");
  Serial.println("  mark <list>      - e.g. 'mark 0,3,5,7'");
  Serial.println("  unmark <list>");
  Serial.println("  wiggle <ch>      - wiggle one channel by eye");
  Serial.println("  wiggleall        - wiggle all channels marked connected");
  Serial.println();
  Serial.println("Movement:");
  Serial.println("  set <ch> <ang>   - move one channel (updates tracked angle)");
  Serial.println("  home             - all connected channels to 90°");
  Serial.println("  release          - cut PWM on all channels (servos limp)");
  Serial.println();
  Serial.println("Inspection / persistence:");
  Serial.println("  show / list      - print map + current angles");
  Serial.println("  save / load      - persist to NVS");
  Serial.println("  help             - this message");
}

void wiggleAllConnected() {
  int n = 0;
  for (int ch = 0; ch < NUM_CH; ch++) if (connected[ch]) {
    Serial.print("→ ch"); Serial.println(ch);
    wiggleChannel(ch);
    delay(150);
    n++;
  }
  if (n == 0) Serial.println("(no channels marked connected)");
}

void homeAll() {
  int n = 0;
  for (int ch = 0; ch < NUM_CH; ch++) if (connected[ch]) {
    writeChannel(ch, DEFAULT_ANGLE);
    n++;
  }
  Serial.print("Homed "); Serial.print(n); Serial.println(" channel(s) to 90°");
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "help")      { printHelp();          return; }
  if (cmd == "auto")      { autoScan();           return; }
  if (cmd == "scan")      { interactiveScan();    return; }
  if (cmd == "current")   { showCurrent();        return; }
  if (cmd == "wiggleall") { wiggleAllConnected(); return; }
  if (cmd == "home")      { homeAll();            return; }
  if (cmd == "release")   { releaseAll(); Serial.println("All released"); return; }
  if (cmd == "save")      { saveAll();            return; }
  if (cmd == "load")      { loadAll();            return; }
  if (cmd == "show" || cmd == "list") { showMap(); return; }

  if (cmd.startsWith("setthresh ")) {
    float t = cmd.substring(10).toFloat();
    if (t < 5 || t > 1000) { Serial.println("❌ Range 5-1000 mA"); return; }
    thresholdMa = t;
    Serial.print("Threshold set to "); Serial.print(thresholdMa, 1); Serial.println(" mA");
    return;
  }

  if (cmd.startsWith("mark "))   { markList(cmd.substring(5),  true);  return; }
  if (cmd.startsWith("unmark ")) { markList(cmd.substring(7),  false); return; }

  if (cmd.startsWith("wiggle ")) {
    int ch = cmd.substring(7).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    wiggleChannel(ch);
    return;
  }

  if (cmd.startsWith("set ")) {
    int sp = cmd.indexOf(' ', 4);
    if (sp == -1) { Serial.println("❌ Use: set <ch> <ang>"); return; }
    int ch  = cmd.substring(4, sp).toInt();
    int ang = cmd.substring(sp + 1).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    if (ang < 0 || ang > 180)   { Serial.println("❌ Angle 0-180");  return; }
    writeChannel(ch, ang);
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" → "); Serial.print(ang); Serial.println("°");
    return;
  }

  Serial.print("❌ Unknown: "); Serial.println(cmd);
  Serial.println("Type 'help' for commands.");
}

// =========================================================================
// SETUP / LOOP
// =========================================================================

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println();
  Serial.println("=== PCA9685 Auto-Detect (INA219 current sensing) ===");

  // PCA9685
  pcaOk = detectI2C(PCA_ADDR);
  if (!pcaOk) {
    Serial.println("❌ PCA9685 not found at 0x40. Check wiring (SDA=21, SCL=22) and power, then reset.");
    return;
  }
  Serial.println("✅ PCA9685 @ 0x40");
  pwm.begin();
  pwm.setPWMFreq(50);
  delay(10);

  // INA219
  inaOk = ina.begin();
  if (!inaOk) {
    Serial.println("⚠️ INA219 not found at 0x41 — auto-scan disabled.");
    Serial.println("   You can still use 'scan' (interactive), 'mark', and movement commands.");
  } else {
    Serial.println("✅ INA219 @ 0x41");
    ina.setCalibration_32V_2A();   // matches MG996R peak draw
  }

  loadAll();

  // Energize previously-marked channels at their last-known angles.
  for (int ch = 0; ch < NUM_CH; ch++) {
    if (connected[ch]) pwm.setPWM(ch, 0, angleToPulse(currentAngles[ch]));
    else               releaseChannel(ch);
  }

  showMap();
  Serial.println();
  if (inaOk) {
    Serial.println("Type 'auto' to run automatic detection, or 'help' for all commands.");
  } else {
    Serial.println("Type 'help' for commands.");
  }
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    if (!pcaOk) {
      // Don't silently swallow commands when the driver board is absent.
      Serial.println("❌ PCA9685 missing — fix wiring/power and press RESET.");
    } else {
      handleCommand(inputString);
    }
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
