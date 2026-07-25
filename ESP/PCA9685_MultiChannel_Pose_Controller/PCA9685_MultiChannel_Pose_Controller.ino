// PCA9685_MultiChannel_Pose_Controller
// Move all 16 channels at once to named, predefined poses.
// Edit the poses[] array to define your own. Use -1 for "don't change this channel".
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

const int NUM_CH    = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000. Calibrate per servo.
const int SERVO_MIN = 102;   // ≈ 500 µs → 0°
const int SERVO_MAX = 491;   // ≈ 2400 µs → 180°

int currentAngles[NUM_CH];

struct Pose {
  const char* name;
  int16_t angles[NUM_CH];  // 0–180 = move there, -1 = leave channel alone
                           // (int16 because int8_t cannot hold 180)
};

const Pose poses[] = {
  {"home", { 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90, 90}},
  {"zero", {  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0}},
  {"max",  {180,180,180,180,180,180,180,180,180,180,180,180,180,180,180,180}},
  {"wave", {180,  0,180,  0,180,  0,180,  0, -1, -1, -1, -1, -1, -1, -1, -1}},
};
const int numPoses = sizeof(poses) / sizeof(poses[0]);

String inputString = "";
bool stringComplete = false;

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void moveChannel(int ch, int angle) {
  if (ch < 0 || ch >= NUM_CH) return;
  if (angle < 0 || angle > 180) return;
  pwm.setPWM(ch, 0, angleToPulse(angle));
  currentAngles[ch] = angle;
}

void applyPose(const Pose& p) {
  Serial.print("→ Applying pose: ");
  Serial.println(p.name);
  for (int i = 0; i < NUM_CH; i++) {
    if (p.angles[i] >= 0 && p.angles[i] <= 180) {
      moveChannel(i, p.angles[i]);
    }
  }
}

void listPoses() {
  Serial.println("Available poses:");
  for (int i = 0; i < numPoses; i++) {
    Serial.print("  - ");
    Serial.println(poses[i].name);
  }
}

void printCurrent() {
  Serial.println("Current angles:");
  for (int i = 0; i < NUM_CH; i++) {
    Serial.print("  ch");
    if (i < 10) Serial.print(' ');
    Serial.print(i);
    Serial.print(": ");
    Serial.println(currentAngles[i]);
  }
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("pose ")) {
    String name = cmd.substring(5);
    name.trim();
    for (int i = 0; i < numPoses; i++) {
      if (name == poses[i].name) {
        applyPose(poses[i]);
        return;
      }
    }
    Serial.print("❌ Unknown pose: ");
    Serial.println(name);
    return;
  }

  if (cmd.startsWith("set ")) {
    int sp1 = cmd.indexOf(' ', 4);
    if (sp1 == -1) { Serial.println("❌ Use: set <ch> <angle>"); return; }
    int ch    = cmd.substring(4, sp1).toInt();
    int angle = cmd.substring(sp1 + 1).toInt();
    if (ch < 0 || ch >= NUM_CH)   { Serial.println("❌ Channel 0-15"); return; }
    if (angle < 0 || angle > 180) { Serial.println("❌ Angle 0-180");  return; }
    moveChannel(ch, angle);
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" → "); Serial.println(angle);
    return;
  }

  if (cmd == "list") { listPoses(); return; }
  if (cmd == "show") { printCurrent(); return; }
  if (cmd == "help") {
    Serial.println("Commands:");
    Serial.println("  pose <name>     - apply a named pose");
    Serial.println("  set <ch> <ang>  - set one channel");
    Serial.println("  list            - list available poses");
    Serial.println("  show            - print current angles");
    return;
  }

  Serial.print("❌ Unknown command: ");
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

  Serial.println("=== PCA9685 Multi-Channel Pose Controller ===");
  Serial.println("All 16 channels initialised to 90°");
  Serial.println("Type 'help' for commands");
  listPoses();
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
