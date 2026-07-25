// PCA9685_Dual_Board_Chain
// Drive 32 servos using two PCA9685 boards on the same I2C bus.
//
// Wiring:
//   Both boards share SDA (GPIO 21) and SCL (GPIO 22).
//   Board 0 → keep all address jumpers OPEN → I2C address 0x40 (default).
//   Board 1 → SOLDER the A0 jumper closed   → I2C address 0x41.
//   Daisy-chain V+, GND, SDA, SCL between the boards.
//
// Channel mapping (global → board, local):
//   global 0..15  → board 0, local 0..15
//   global 16..31 → board 1, local 0..15
//
// Board   : ESP32 dev board
// Library : Adafruit PWM Servo Driver Library
// Serial  : 115200 baud, line ending "Newline". Type 'help' for commands.

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

const uint8_t PCA_ADDR_0 = 0x40;  // board 0: all address jumpers open
const uint8_t PCA_ADDR_1 = 0x41;  // board 1: A0 jumper soldered closed

Adafruit_PWMServoDriver pwm0(PCA_ADDR_0);
Adafruit_PWMServoDriver pwm1(PCA_ADDR_1);

const int CH_PER_BOARD = 16;
const int TOTAL_CH     = 32;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN    = 102;   // ≈ 500 µs → 0°
const int SERVO_MAX    = 491;   // ≈ 2400 µs → 180°

bool board0Ok = false;
bool board1Ok = false;
int  currentAngles[TOTAL_CH];

String inputString = "";
bool stringComplete = false;

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

bool checkBoard(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

// Route a global channel (0-31) to the right board + local channel.
void writeGlobal(int globalCh, int angle) {
  if (globalCh < 0 || globalCh >= TOTAL_CH) return;
  if (angle < 0 || angle > 180) return;

  int pulse = angleToPulse(angle);
  if (globalCh < CH_PER_BOARD) {
    if (board0Ok) pwm0.setPWM(globalCh, 0, pulse);
  } else {
    if (board1Ok) pwm1.setPWM(globalCh - CH_PER_BOARD, 0, pulse);
  }
  currentAngles[globalCh] = angle;
}

void parkAll() {
  for (int i = 0; i < TOTAL_CH; i++) writeGlobal(i, 90);
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd.startsWith("set ")) {
    int sp1 = cmd.indexOf(' ', 4);
    if (sp1 == -1) { Serial.println("❌ Use: set <ch 0-31> <ang>"); return; }
    int ch  = cmd.substring(4, sp1).toInt();
    int ang = cmd.substring(sp1 + 1).toInt();
    if (ch < 0 || ch >= TOTAL_CH) { Serial.println("❌ Channel 0-31"); return; }
    if (ang < 0 || ang > 180)     { Serial.println("❌ Angle 0-180");  return; }
    // Don't claim success if the board that owns this channel is missing.
    bool boardOk = (ch < CH_PER_BOARD) ? board0Ok : board1Ok;
    if (!boardOk) {
      Serial.print("❌ Board "); Serial.print(ch / CH_PER_BOARD);
      Serial.println(" is missing — channel not moved. Run 'scan' to check.");
      return;
    }
    writeGlobal(ch, ang);
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" (board "); Serial.print(ch / CH_PER_BOARD);
    Serial.print(", local "); Serial.print(ch % CH_PER_BOARD);
    Serial.print(") → "); Serial.println(ang);
    return;
  }

  if (cmd == "park") { parkAll(); Serial.println("all 32 parked at 90°"); return; }

  if (cmd == "show") {
    for (int i = 0; i < TOTAL_CH; i++) {
      Serial.print("ch"); if (i < 10) Serial.print(' '); Serial.print(i);
      Serial.print(": "); Serial.println(currentAngles[i]);
    }
    return;
  }

  if (cmd == "scan") {
    Serial.print("Board 0 (0x40): "); Serial.println(checkBoard(PCA_ADDR_0) ? "OK" : "MISSING");
    Serial.print("Board 1 (0x41): "); Serial.println(checkBoard(PCA_ADDR_1) ? "OK" : "MISSING");
    return;
  }

  if (cmd == "help") {
    Serial.println("Two PCA9685 boards (0x40 + 0x41) → 32 channels.");
    Serial.println("Commands:");
    Serial.println("  set <ch> <ang>  - move global channel 0-31");
    Serial.println("  park            - all 32 channels to 90°");
    Serial.println("  show            - print angles for all 32 channels");
    Serial.println("  scan            - check both boards on I2C");
    return;
  }

  Serial.print("❌ Unknown: ");
  Serial.println(cmd);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println("=== PCA9685 Dual-Board Chain (32 channels) ===");

  board0Ok = checkBoard(PCA_ADDR_0);
  board1Ok = checkBoard(PCA_ADDR_1);
  Serial.print("Board 0 (0x40): "); Serial.println(board0Ok ? "✅ OK" : "❌ MISSING");
  Serial.print("Board 1 (0x41): "); Serial.println(board1Ok ? "✅ OK" : "❌ MISSING");

  if (!board0Ok && !board1Ok) {
    Serial.println("No PCA9685 boards detected. Check wiring (SDA=21, SCL=22) and power, then reset.");
    return;
  }

  if (board0Ok) { pwm0.begin(); pwm0.setPWMFreq(50); }
  if (board1Ok) { pwm1.begin(); pwm1.setPWMFreq(50); }
  delay(10);

  parkAll();
  Serial.println("All available channels at 90°. Type 'help' for commands.");
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    if (!board0Ok && !board1Ok) {
      // Don't silently swallow commands when no driver board is present.
      Serial.println("❌ No PCA9685 boards — fix wiring/power and press RESET.");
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
