// PCA9685_Pose_Recorder_Playback
// Purpose : Jog channels with `set <ch> <angle>`, capture each pose with
//           `rec [delayMs]`, then `play` to replay the sequence. `save`
//           persists to NVS so the sequence survives a reboot.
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

const int NUM_CH       = 16;
const int MAX_FRAMES   = 32;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN    = 102;    // ≈ 500 µs → 0°
const int SERVO_MAX    = 491;    // ≈ 2400 µs → 180°
const long MAX_DELAY_MS = 60000; // upper clamp for user-entered frame delays

int currentAngles[NUM_CH];

struct Frame {
  uint8_t  angles[NUM_CH];
  uint16_t delayMs;     // delay AFTER this frame, before the next
};

Frame sequence[MAX_FRAMES];
int frameCount = 0;

String inputString = "";
bool stringComplete = false;

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void writeAll(uint8_t angles[NUM_CH]) {
  for (int i = 0; i < NUM_CH; i++) {
    pwm.setPWM(i, 0, angleToPulse(angles[i]));
    currentAngles[i] = angles[i];
  }
}

void recordFrame(uint16_t delayMs) {
  if (frameCount >= MAX_FRAMES) {
    Serial.print("❌ Sequence full (max ");
    Serial.print(MAX_FRAMES);
    Serial.println(" frames)");
    return;
  }
  for (int i = 0; i < NUM_CH; i++) {
    sequence[frameCount].angles[i] = currentAngles[i];
  }
  sequence[frameCount].delayMs = delayMs;
  frameCount++;
  Serial.print("✅ Recorded frame ");
  Serial.print(frameCount);
  Serial.print(" (delay ");
  Serial.print(delayMs);
  Serial.println(" ms)");
}

void playSequence() {
  if (frameCount == 0) {
    Serial.println("❌ No frames recorded");
    return;
  }
  Serial.print("▶️ Playing ");
  Serial.print(frameCount);
  Serial.println(" frames");
  for (int f = 0; f < frameCount; f++) {
    Serial.print("  frame ");
    Serial.println(f + 1);
    writeAll(sequence[f].angles);
    delay(sequence[f].delayMs);
  }
  Serial.println("✅ Playback done");
}

void clearSequence() {
  frameCount = 0;
  Serial.println("Sequence cleared");
}

void saveSequence() {
  prefs.begin("poseseq", false);
  prefs.putInt("count", frameCount);
  if (frameCount > 0) {
    prefs.putBytes("frames", sequence, sizeof(Frame) * frameCount);
  }
  prefs.end();
  Serial.print("💾 Saved ");
  Serial.print(frameCount);
  Serial.println(" frames to NVS");
}

void loadSequence() {
  prefs.begin("poseseq", true);
  frameCount = prefs.getInt("count", 0);
  if (frameCount > MAX_FRAMES) frameCount = MAX_FRAMES;
  if (frameCount > 0) {
    prefs.getBytes("frames", sequence, sizeof(Frame) * frameCount);
  }
  prefs.end();
  Serial.print("📂 Loaded ");
  Serial.print(frameCount);
  Serial.println(" frames from NVS");
}

void listFrames() {
  Serial.print("Sequence ("); Serial.print(frameCount); Serial.println(" frames):");
  for (int f = 0; f < frameCount; f++) {
    Serial.print("  "); Serial.print(f + 1); Serial.print(": [");
    for (int i = 0; i < NUM_CH; i++) {
      Serial.print(sequence[f].angles[i]);
      if (i < NUM_CH - 1) Serial.print(',');
    }
    Serial.print("] delay=");
    Serial.print(sequence[f].delayMs);
    Serial.println("ms");
  }
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("set ")) {
    int sp1 = cmd.indexOf(' ', 4);
    if (sp1 == -1) { Serial.println("❌ Use: set <ch> <ang>"); return; }
    int ch    = cmd.substring(4, sp1).toInt();
    int angle = cmd.substring(sp1 + 1).toInt();
    if (ch < 0 || ch >= NUM_CH)   { Serial.println("❌ Channel 0-15"); return; }
    if (angle < 0 || angle > 180) { Serial.println("❌ Angle 0-180");  return; }
    pwm.setPWM(ch, 0, angleToPulse(angle));
    currentAngles[ch] = angle;
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" → "); Serial.println(angle);
    return;
  }

  if (cmd == "rec" || cmd.startsWith("rec ")) {
    long delayMs = 500;
    // Clamp: toInt() returns 0 for garbage and negatives would wrap when
    // stored in the uint16_t frame field (e.g. "rec -5" → 65531 ms).
    if (cmd.length() > 3) delayMs = constrain(cmd.substring(4).toInt(), 0L, MAX_DELAY_MS);
    recordFrame((uint16_t)delayMs);
    return;
  }

  if (cmd == "play")  { playSequence(); return; }
  if (cmd == "clear") { clearSequence(); return; }
  if (cmd == "save")  { saveSequence(); return; }
  if (cmd == "load")  { loadSequence(); return; }
  if (cmd == "list")  { listFrames(); return; }

  if (cmd == "show") {
    Serial.print("Current: [");
    for (int i = 0; i < NUM_CH; i++) {
      Serial.print(currentAngles[i]);
      if (i < NUM_CH - 1) Serial.print(',');
    }
    Serial.println("]");
    return;
  }

  if (cmd == "help") {
    Serial.println("Workflow: jog with 'set', capture pose with 'rec', then 'play'.");
    Serial.println("Commands:");
    Serial.println("  set <ch> <ang>   - move one channel (jog)");
    Serial.println("  rec [delayMs]    - capture current pose as a frame (default 500ms)");
    Serial.println("  play             - play recorded sequence");
    Serial.println("  clear            - empty the in-memory sequence");
    Serial.println("  save             - save sequence to NVS (survives reboot)");
    Serial.println("  load             - reload sequence from NVS");
    Serial.println("  list             - print all frames");
    Serial.println("  show             - print current angles");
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

  for (int i = 0; i < NUM_CH; i++) {
    currentAngles[i] = 90;
    pwm.setPWM(i, 0, angleToPulse(90));
  }

  Serial.println("=== PCA9685 Pose Recorder / Playback ===");
  Serial.println("All channels at 90°. Type 'help' for commands.");
  loadSequence();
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
