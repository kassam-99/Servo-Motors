// PCA9685_TeachByHand_ADS1115
// Lead-through (kinesthetic) teaching for hobby servos that don't have feedback.
//
// IDEA:
//   1. Mount a 10kΩ pot on each joint shaft, geared/coupled 1:1 with the servo horn.
//   2. ADS1115 16-bit ADCs read each pot via I2C (shared bus with PCA9685).
//   3. `teach` releases PCA9685 PWM → servos go limp → you move the arm by hand.
//   4. ESP32 reads pot voltages → maps to angles → records keyframes on `rec`.
//   5. `play` re-engages PWM and replays frames (with a soft ramp to the first one).
//
// WIRING:
//
//                      +5V                +3.3V
//                       │                   │
//   ┌──────────┐        │     ┌────────────┴────────────┐
//   │ PCA9685  │   V+ ──┘     │       Pot (10kΩ)        │
//   │  0x40    │              │  end ──┬── wiper ── end │
//   │ SDA  SCL │              └────┬───┴─────┬─────┬────┘
//   └──┬────┬──┘                  GND       A0   3.3V
//      │    │                                │
//      │    │     ┌──────────┐              │
//      │    └─────┤ ADS1115  │── A0 ────────┘
//      └──────────┤ 0x48     │── A1 ──── pot 1 wiper
//                 │ ADDR=GND │── A2 ──── pot 2 wiper
//                 └──────────┘── A3 ──── pot 3 wiper
//
//   Up to 4 ADS1115 boards on one I2C bus:
//     ADDR pin → GND → 0x48
//     ADDR pin → VDD → 0x49
//     ADDR pin → SDA → 0x4A
//     ADDR pin → SCL → 0x4B
//
//   ALL grounds (ESP32, PCA9685 logic, ADS1115, pot supply, servo PSU) MUST be common.
//
// LIBRARIES:
//   - Adafruit PWM Servo Driver Library
//   - Adafruit ADS1X15
//   - Preferences (built-in to ESP32 Arduino core)
//
// BOARD: ESP32 dev board.  SERIAL: 115200 baud, line ending "Newline".
//
// CALIBRATION (do once per joint, then `calsave`):
//   teach                        ← arm goes limp
//   <move joint J to its minAngle position>
//   cal J <minAngle>             ← captures pot's raw value at that angle
//   <move joint J to its maxAngle position>
//   cal J <maxAngle>
//   <repeat for each joint>
//   calsave

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Adafruit_ADS1X15.h>
#include <Preferences.h>

// =========================================================================
// HARDWARE CONFIG — edit this block to match your arm
// =========================================================================

const int NUM_JOINTS = 6;

struct JointConfig {
  uint8_t  pcaChannel;   // PCA9685 output channel (0-15)
  uint8_t  adsAddr;      // ADS1115 I2C address (0x48..0x4B)
  uint8_t  adsChannel;   // ADS1115 input (0-3)
  uint8_t  minAngle;     // mechanical minimum for this joint
  uint8_t  maxAngle;     // mechanical maximum for this joint
  bool     invert;       // true if pot reads "backwards" relative to servo
};

JointConfig joints[NUM_JOINTS] = {
  // pcaCh, adsAddr, adsCh, minA, maxA, invert
  { 0,     0x48,    0,     0,    180,  false },  // joint 0: base
  { 1,     0x48,    1,     0,    180,  false },  // joint 1: shoulder
  { 2,     0x48,    2,    30,    150,  false },  // joint 2: elbow (limited)
  { 3,     0x48,    3,     0,    180,  false },  // joint 3: wrist roll
  { 4,     0x49,    0,     0,    180,  false },  // joint 4: wrist pitch
  { 5,     0x49,    1,     0,    180,  false },  // joint 5: gripper
};

// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN = 102;   // PCA9685 pulse for 0°   (≈ 500 µs)
const int SERVO_MAX = 491;   // PCA9685 pulse for 180° (≈ 2400 µs)

// =========================================================================
// STATE
// =========================================================================

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver();
Preferences prefs;

const uint8_t adsAddrs[4] = {0x48, 0x49, 0x4A, 0x4B};
Adafruit_ADS1115 adsBoards[4];
bool adsBoardOk[4] = {false, false, false, false};

struct JointCal { int16_t rawAtMin; int16_t rawAtMax; };
JointCal cal[NUM_JOINTS];

const int SMOOTH_SAMPLES = 8;
int16_t adcBuf[NUM_JOINTS][SMOOTH_SAMPLES];
int     adcIdx = 0;

const int MAX_FRAMES = 32;
struct Frame { uint8_t angles[NUM_JOINTS]; uint16_t delayMs; };
Frame sequence[MAX_FRAMES];
int   frameCount = 0;

bool servosEngaged = false;
unsigned long lastSample = 0;

String inputString = "";
bool stringComplete = false;

// =========================================================================
// HELPERS
// =========================================================================

int boardIdxForAddr(uint8_t addr) {
  for (int i = 0; i < 4; i++) if (adsAddrs[i] == addr) return i;
  return -1;
}

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

int16_t readJointRaw(int j) {
  int idx = boardIdxForAddr(joints[j].adsAddr);
  if (idx == -1 || !adsBoardOk[idx]) return 0;
  return adsBoards[idx].readADC_SingleEnded(joints[j].adsChannel);
}

int16_t smoothedRaw(int j) {
  long sum = 0;
  for (int i = 0; i < SMOOTH_SAMPLES; i++) sum += adcBuf[j][i];
  return sum / SMOOTH_SAMPLES;
}

int rawToAngle(int j, int16_t raw) {
  // Guard against missing calibration (would divide by zero in map()).
  if (cal[j].rawAtMin == cal[j].rawAtMax) return joints[j].minAngle;

  int a = map(raw, cal[j].rawAtMin, cal[j].rawAtMax,
              joints[j].minAngle, joints[j].maxAngle);
  if (joints[j].invert) {
    a = joints[j].maxAngle - (a - joints[j].minAngle);
  }
  return constrain(a, joints[j].minAngle, joints[j].maxAngle);
}

void sampleAllJoints() {
  for (int j = 0; j < NUM_JOINTS; j++) {
    adcBuf[j][adcIdx] = readJointRaw(j);
  }
  adcIdx = (adcIdx + 1) % SMOOTH_SAMPLES;
}

void writeServo(int j, int angle) {
  pwm.setPWM(joints[j].pcaChannel, 0, angleToPulse(angle));
}

void releaseAll() {
  for (int j = 0; j < NUM_JOINTS; j++) {
    pwm.setPWM(joints[j].pcaChannel, 0, 0);  // 0 = no PWM = servo limp
  }
  servosEngaged = false;
}

// =========================================================================
// TEACH / HOLD
// =========================================================================

void teachMode() {
  releaseAll();
  Serial.println("✋ TEACH mode: servos released. Move the arm by hand.");
  Serial.println("   'rec [delayMs]' to capture a pose, 'hold' to lock at current pose,");
  Serial.println("   'play' to re-engage and replay sequence.");
}

void holdAtCurrent() {
  Serial.println("🔒 Engaging servos at current pot positions...");
  for (int j = 0; j < NUM_JOINTS; j++) {
    int a = rawToAngle(j, smoothedRaw(j));
    writeServo(j, a);
  }
  servosEngaged = true;
}

// =========================================================================
// CALIBRATION
// =========================================================================

void calMark(int j, int angle) {
  if (angle != joints[j].minAngle && angle != joints[j].maxAngle) {
    Serial.print("⚠️ For joint "); Serial.print(j);
    Serial.print(", angle must be either ");
    Serial.print(joints[j].minAngle);
    Serial.print(" or ");
    Serial.println(joints[j].maxAngle);
    return;
  }

  int16_t raw = smoothedRaw(j);
  if (angle == joints[j].minAngle) {
    cal[j].rawAtMin = raw;
    Serial.print("✅ joint "); Serial.print(j);
    Serial.print(" rawAtMin = "); Serial.println(raw);
  } else {
    cal[j].rawAtMax = raw;
    Serial.print("✅ joint "); Serial.print(j);
    Serial.print(" rawAtMax = "); Serial.println(raw);
  }
}

void calDump() {
  Serial.println("Joint | minA→raw  | maxA→raw  | currentRaw → angle°");
  for (int j = 0; j < NUM_JOINTS; j++) {
    int16_t r = smoothedRaw(j);
    Serial.print("  "); Serial.print(j);
    Serial.print("   |  "); Serial.print(joints[j].minAngle);
    Serial.print("→");     Serial.print(cal[j].rawAtMin);
    Serial.print("  |  "); Serial.print(joints[j].maxAngle);
    Serial.print("→");     Serial.print(cal[j].rawAtMax);
    Serial.print("  |  "); Serial.print(r);
    Serial.print(" → ");   Serial.print(rawToAngle(j, r));
    Serial.println("°");
  }
}

void calSave() {
  prefs.begin("teachrec", false);
  prefs.putBytes("cal", cal, sizeof(cal));
  prefs.end();
  Serial.println("💾 Calibration saved to NVS");
}

void calLoad() {
  prefs.begin("teachrec", true);
  size_t len = prefs.getBytesLength("cal");
  if (len == sizeof(cal)) {
    prefs.getBytes("cal", cal, sizeof(cal));
    Serial.println("📂 Calibration loaded from NVS");
  } else {
    for (int j = 0; j < NUM_JOINTS; j++) {
      cal[j].rawAtMin = 0;
      cal[j].rawAtMax = 0;  // marks "uncalibrated"
    }
    Serial.println("ℹ️ No saved calibration — calibrate before recording.");
  }
  prefs.end();
}

// =========================================================================
// SEQUENCE (record / play / persist)
// =========================================================================

void recordFrame(uint16_t delayMs) {
  if (frameCount >= MAX_FRAMES) {
    Serial.print("❌ Sequence full (max "); Serial.print(MAX_FRAMES); Serial.println(")");
    return;
  }
  // Refuse to record if any joint is uncalibrated — otherwise we'd capture
  // bogus angles (rawToAngle returns minAngle when rawAtMin == rawAtMax).
  for (int j = 0; j < NUM_JOINTS; j++) {
    if (cal[j].rawAtMin == cal[j].rawAtMax) {
      Serial.print("❌ Joint "); Serial.print(j);
      Serial.println(" is uncalibrated. Calibrate all joints first ('cal' + 'calsave'), then retry.");
      return;
    }
  }
  for (int j = 0; j < NUM_JOINTS; j++) {
    sequence[frameCount].angles[j] = rawToAngle(j, smoothedRaw(j));
  }
  sequence[frameCount].delayMs = delayMs;
  Serial.print("✅ Frame "); Serial.print(frameCount + 1);
  Serial.print(" captured: [");
  for (int j = 0; j < NUM_JOINTS; j++) {
    Serial.print(sequence[frameCount].angles[j]);
    if (j < NUM_JOINTS - 1) Serial.print(',');
  }
  Serial.print("] delay="); Serial.print(delayMs); Serial.println("ms");
  frameCount++;
}

void clearSequence() {
  frameCount = 0;
  Serial.println("Sequence cleared (NVS untouched until 'save')");
}

void saveSequence() {
  prefs.begin("teachrec", false);
  prefs.putInt("frameCnt", frameCount);
  if (frameCount > 0) {
    prefs.putBytes("frames", sequence, sizeof(Frame) * frameCount);
  }
  prefs.end();
  Serial.print("💾 Saved "); Serial.print(frameCount); Serial.println(" frames");
}

void loadSequence() {
  prefs.begin("teachrec", true);
  frameCount = prefs.getInt("frameCnt", 0);
  if (frameCount > MAX_FRAMES) frameCount = MAX_FRAMES;
  if (frameCount > 0) {
    prefs.getBytes("frames", sequence, sizeof(Frame) * frameCount);
  }
  prefs.end();
  Serial.print("📂 Loaded "); Serial.print(frameCount); Serial.println(" frames");
}

void listFrames() {
  Serial.print("Sequence ("); Serial.print(frameCount); Serial.println(" frames):");
  for (int f = 0; f < frameCount; f++) {
    Serial.print("  "); Serial.print(f + 1); Serial.print(": [");
    for (int j = 0; j < NUM_JOINTS; j++) {
      Serial.print(sequence[f].angles[j]);
      if (j < NUM_JOINTS - 1) Serial.print(',');
    }
    Serial.print("] delay="); Serial.print(sequence[f].delayMs); Serial.println("ms");
  }
}

// Soft-ramp from current physical position → first recorded frame, then play
// remaining frames as instant jumps with their dwell delays.
// This avoids slamming the arm when servos re-engage from a limp state.
void playSequence(uint16_t firstFrameRampMs) {
  if (frameCount == 0) { Serial.println("❌ No frames recorded"); return; }

  Serial.print("▶️ Playing "); Serial.print(frameCount);
  Serial.println(" frames");

  // Snapshot current physical position from pots (arm may be anywhere right now).
  int currentAngles[NUM_JOINTS];
  for (int j = 0; j < NUM_JOINTS; j++) {
    currentAngles[j] = rawToAngle(j, smoothedRaw(j));
  }

  // Engage servos at the current physical position so they don't snap.
  for (int j = 0; j < NUM_JOINTS; j++) writeServo(j, currentAngles[j]);
  servosEngaged = true;
  delay(50);

  // Ramp current → frame 0 over firstFrameRampMs.
  Serial.print("  ramping to frame 1 over ");
  Serial.print(firstFrameRampMs);
  Serial.println(" ms ...");
  unsigned long start = millis();
  while (millis() - start < firstFrameRampMs) {
    float t = (float)(millis() - start) / firstFrameRampMs;
    for (int j = 0; j < NUM_JOINTS; j++) {
      int delta = (int)sequence[0].angles[j] - currentAngles[j];
      int a = currentAngles[j] + (int)round(delta * t);
      writeServo(j, a);
    }
    delay(20);
  }
  for (int j = 0; j < NUM_JOINTS; j++) writeServo(j, sequence[0].angles[j]);
  delay(sequence[0].delayMs);

  // Remaining frames: instant transitions + dwell.
  for (int f = 1; f < frameCount; f++) {
    Serial.print("  frame "); Serial.println(f + 1);
    for (int j = 0; j < NUM_JOINTS; j++) writeServo(j, sequence[f].angles[j]);
    delay(sequence[f].delayMs);
  }
  Serial.println("✅ Playback done");
}

// =========================================================================
// STATUS / HELP
// =========================================================================

void status() {
  Serial.println("Joint | rawSmoothed | angle°");
  for (int j = 0; j < NUM_JOINTS; j++) {
    int16_t raw = smoothedRaw(j);
    Serial.print("  "); Serial.print(j);
    Serial.print("   |    "); Serial.print(raw);
    Serial.print("    |   "); Serial.println(rawToAngle(j, raw));
  }
  Serial.print("Servos: ");
  Serial.println(servosEngaged ? "ENGAGED" : "RELEASED (teach mode)");
  Serial.print("Frames recorded: "); Serial.println(frameCount);
}

void printHelp() {
  Serial.println();
  Serial.println("=== Lead-Through Teaching ===");
  Serial.println("Workflow:");
  Serial.println("  Calibrate (once per joint):");
  Serial.println("    teach                       servos go limp");
  Serial.println("    <move joint J to minAngle>");
  Serial.println("    cal J <minAngle>");
  Serial.println("    <move joint J to maxAngle>");
  Serial.println("    cal J <maxAngle>");
  Serial.println("    calsave");
  Serial.println();
  Serial.println("  Record:");
  Serial.println("    teach");
  Serial.println("    <move arm to pose>");
  Serial.println("    rec [delayMs]");
  Serial.println("    ... (repeat)");
  Serial.println("    save");
  Serial.println();
  Serial.println("  Replay:");
  Serial.println("    play [rampMs]               (default 1500ms first-frame ramp)");
  Serial.println();
  Serial.println("Commands:");
  Serial.println("  status                  - joint readings + state");
  Serial.println("  teach                   - release PWM (servos limp)");
  Serial.println("  hold                    - re-engage servos at current pot positions");
  Serial.println("  cal <j> <angle>         - mark current pot reading as <angle> for joint <j>");
  Serial.println("  calshow                 - print calibration table");
  Serial.println("  calsave / calload       - persist / reload calibration");
  Serial.println("  rec [delayMs]           - capture current pose (default 600ms)");
  Serial.println("  play [rampMs]           - playback with soft ramp to frame 1");
  Serial.println("  clear                   - empty in-memory sequence");
  Serial.println("  save / load             - persist / reload sequence");
  Serial.println("  list                    - print all frames");
  Serial.println("  help                    - this help");
  Serial.println();
}

// =========================================================================
// COMMAND HANDLER
// =========================================================================

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "help")    { printHelp();       return; }
  if (cmd == "status")  { status();          return; }
  if (cmd == "teach")   { teachMode();       return; }
  if (cmd == "hold")    { holdAtCurrent();   return; }
  if (cmd == "calshow") { calDump();         return; }
  if (cmd == "calsave") { calSave();         return; }
  if (cmd == "calload") { calLoad();         return; }
  if (cmd == "clear")   { clearSequence();   return; }
  if (cmd == "save")    { saveSequence();    return; }
  if (cmd == "load")    { loadSequence();    return; }
  if (cmd == "list")    { listFrames();      return; }

  if (cmd.startsWith("cal ")) {
    int sp1 = cmd.indexOf(' ', 4);
    if (sp1 == -1) { Serial.println("❌ Use: cal <joint> <angle>"); return; }
    int j   = cmd.substring(4, sp1).toInt();
    int ang = cmd.substring(sp1 + 1).toInt();
    if (j < 0 || j >= NUM_JOINTS) {
      Serial.print("❌ Joint must be 0..");
      Serial.println(NUM_JOINTS - 1);
      return;
    }
    calMark(j, ang);
    return;
  }

  if (cmd == "rec" || cmd.startsWith("rec ")) {
    // Clamp: toInt() returns 0 for garbage and negatives would wrap when
    // stored in uint16_t (e.g. "rec -5" → 65531 ms).
    long d = 600;
    if (cmd.length() > 3) d = constrain(cmd.substring(4).toInt(), 0L, 60000L);
    recordFrame((uint16_t)d);
    return;
  }

  if (cmd == "play" || cmd.startsWith("play ")) {
    long ramp = 1500;
    if (cmd.length() > 4) ramp = constrain(cmd.substring(5).toInt(), 0L, 60000L);
    playSequence((uint16_t)ramp);
    return;
  }

  Serial.print("❌ Unknown command: ");
  Serial.println(cmd);
  Serial.println("Type 'help' for command list.");
}

// =========================================================================
// SETUP / LOOP
// =========================================================================

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println();
  Serial.println("=== PCA9685 Lead-Through Teaching (ADS1115 + Pots) ===");

  // Detect PCA9685.
  Wire.beginTransmission(0x40);
  if (Wire.endTransmission() == 0) {
    pwm.begin();
    pwm.setPWMFreq(50);
    Serial.println("✅ PCA9685 @ 0x40");
  } else {
    Serial.println("❌ PCA9685 not detected at 0x40");
  }

  // Detect each ADS1115 board (only those referenced in joints[] are needed,
  // but we probe all four addresses for diagnostics).
  for (int i = 0; i < 4; i++) {
    adsBoardOk[i] = adsBoards[i].begin(adsAddrs[i]);
    Serial.print("ADS1115 @ 0x");
    Serial.print(adsAddrs[i], HEX);
    Serial.print(": ");
    Serial.println(adsBoardOk[i] ? "✅" : "—");
    if (adsBoardOk[i]) {
      adsBoards[i].setGain(GAIN_ONE);   // ±4.096V — ideal for 3.3V pots
      adsBoards[i].setDataRate(RATE_ADS1115_860SPS);
    }
  }

  // Verify each joint's ADS board is present.
  for (int j = 0; j < NUM_JOINTS; j++) {
    int idx = boardIdxForAddr(joints[j].adsAddr);
    if (idx == -1 || !adsBoardOk[idx]) {
      Serial.print("⚠️ joint "); Serial.print(j);
      Serial.print(" needs ADS1115 @ 0x");
      Serial.print(joints[j].adsAddr, HEX);
      Serial.println(" but it's missing");
    }
  }

  // Prime smoothing buffer.
  for (int j = 0; j < NUM_JOINTS; j++) {
    int16_t r = readJointRaw(j);
    for (int i = 0; i < SMOOTH_SAMPLES; i++) adcBuf[j][i] = r;
  }

  calLoad();
  loadSequence();
  releaseAll();   // start safely in released state

  Serial.println();
  Serial.println("Servos released. Type 'help' for commands.");
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  // Sample all joints at ~30Hz (sufficient for human-speed manipulation).
  unsigned long now = millis();
  if (now - lastSample >= 33) {
    sampleAllJoints();
    lastSample = now;
  }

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
