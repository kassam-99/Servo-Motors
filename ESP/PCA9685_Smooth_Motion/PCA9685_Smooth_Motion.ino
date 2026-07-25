// PCA9685_Smooth_Motion
// Non-blocking, speed-controlled motion. Each channel interpolates from
// current → target at a given degrees-per-second rate. Many channels can
// be moving simultaneously; loop() keeps them all updated.
//
// Board   : ESP32 dev board
// Wiring  : PCA9685 SDA → GPIO 21, SCL → GPIO 22, VCC → 3V3, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V supply).
// Library : Adafruit PWM Servo Driver Library
// Serial  : 115200 baud, line ending "Newline". Type 'help' for commands.

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);

const int   NUM_CH        = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int   SERVO_MIN     = 102;     // ≈ 500 µs → 0°
const int   SERVO_MAX     = 491;     // ≈ 2400 µs → 180°
const float DEFAULT_SPEED = 90.0f;   // deg/s
// Update interpolation at the servo frame rate (50 Hz). Updating faster
// than this just floods the I2C bus — the PCA9685 only outputs a new
// pulse every 20 ms anyway.
const unsigned long UPDATE_MS = 20;

struct ChannelState {
  float current;       // current angle (float for smooth interpolation)
  float target;
  float degPerSec;
  bool  active;        // true while moving toward target
};

ChannelState channels[NUM_CH];
unsigned long lastUpdate = 0;

String inputString = "";
bool stringComplete = false;

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void writeChannel(int ch, float angle) {
  pwm.setPWM(ch, 0, angleToPulse((int)round(angle)));
}

void moveTo(int ch, int target, float speed) {
  if (ch < 0 || ch >= NUM_CH) return;
  channels[ch].target    = constrain(target, 0, 180);
  channels[ch].degPerSec = max(1.0f, speed);
  channels[ch].active    = true;
}

void stopChannel(int ch) {
  if (ch < 0 || ch >= NUM_CH) return;
  channels[ch].target = channels[ch].current;
  channels[ch].active = false;
}

void updateMotion() {
  unsigned long now = millis();
  if (now - lastUpdate < UPDATE_MS) return;
  float dt = (now - lastUpdate) / 1000.0f;
  lastUpdate = now;

  for (int i = 0; i < NUM_CH; i++) {
    if (!channels[i].active) continue;

    float diff    = channels[i].target - channels[i].current;
    float maxStep = channels[i].degPerSec * dt;

    if (fabs(diff) <= maxStep) {
      channels[i].current = channels[i].target;
      channels[i].active  = false;
    } else {
      channels[i].current += (diff > 0) ? maxStep : -maxStep;
    }
    writeChannel(i, channels[i].current);
  }
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  // move <ch> <angle> [speed]
  if (cmd.startsWith("move ")) {
    int sp1 = cmd.indexOf(' ', 5);
    if (sp1 == -1) { Serial.println("❌ Use: move <ch> <angle> [speed]"); return; }
    int sp2 = cmd.indexOf(' ', sp1 + 1);

    int   ch    = cmd.substring(5, sp1).toInt();
    int   angle;
    float speed = DEFAULT_SPEED;
    if (sp2 == -1) {
      angle = cmd.substring(sp1 + 1).toInt();
    } else {
      angle = cmd.substring(sp1 + 1, sp2).toInt();
      speed = cmd.substring(sp2 + 1).toFloat();
    }

    if (ch < 0 || ch >= NUM_CH)   { Serial.println("❌ Channel 0-15"); return; }
    if (angle < 0 || angle > 180) { Serial.println("❌ Angle 0-180");  return; }

    moveTo(ch, angle, speed);
    Serial.print("→ ch"); Serial.print(ch);
    Serial.print(" moving to "); Serial.print(angle);
    Serial.print("° at "); Serial.print(speed);
    Serial.println(" deg/s");
    return;
  }

  // NOTE: must be checked BEFORE the "stop <ch>" prefix match — otherwise
  // "stop all" would parse "all" with toInt() → 0 and only stop channel 0.
  if (cmd == "stopall" || cmd == "stop all") {
    for (int i = 0; i < NUM_CH; i++) stopChannel(i);
    Serial.println("all stopped");
    return;
  }

  if (cmd.startsWith("stop ")) {
    int ch = cmd.substring(5).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    stopChannel(ch);
    Serial.print("stopped ch"); Serial.println(ch);
    return;
  }

  if (cmd == "home") {
    for (int i = 0; i < NUM_CH; i++) moveTo(i, 90, DEFAULT_SPEED);
    Serial.println("homing all channels to 90°");
    return;
  }

  if (cmd == "show") {
    for (int i = 0; i < NUM_CH; i++) {
      Serial.print("ch"); if (i < 10) Serial.print(' '); Serial.print(i);
      Serial.print(": cur="); Serial.print(channels[i].current, 1);
      Serial.print(" tgt=");  Serial.print(channels[i].target, 1);
      if (channels[i].active) Serial.print(" (moving)");
      Serial.println();
    }
    return;
  }

  if (cmd == "help") {
    Serial.println("Commands:");
    Serial.println("  move <ch> <ang> [speed]  - smooth move (default 90 deg/s)");
    Serial.println("  stop <ch>                - freeze a channel at current position");
    Serial.println("  stopall                  - freeze all channels");
    Serial.println("  home                     - smooth move all channels to 90°");
    Serial.println("  show                     - print state of all channels");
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
    channels[i].current   = 90.0f;
    channels[i].target    = 90.0f;
    channels[i].degPerSec = DEFAULT_SPEED;
    channels[i].active    = false;
    writeChannel(i, 90.0f);
  }
  lastUpdate = millis();

  Serial.println("=== PCA9685 Smooth Motion Controller ===");
  Serial.println("All 16 channels at 90°. Default speed: 90 deg/s.");
  Serial.println("Type 'help' for commands.");
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  updateMotion();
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
