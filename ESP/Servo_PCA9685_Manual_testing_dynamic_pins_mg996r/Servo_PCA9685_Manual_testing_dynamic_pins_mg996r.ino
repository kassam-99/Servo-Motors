// Servo_PCA9685_Manual_testing_dynamic_pins_mg996r
// Purpose : Drive MG996R high-torque servos on any PCA9685 channel from the
//           Serial Monitor — select a channel ("ch 3"), then type angles (0–180).
// Board   : ESP32 dev board
// Wiring  : PCA9685 SDA → GPIO 21, SCL → GPIO 22, VCC → 3V3, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V, 2 A+ supply).
// Library : Adafruit PWM Servo Driver Library
// Serial  : 115200 baud, line ending "Newline". Commands: "ch <n>", "<angle>".

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address (all jumpers open)

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);

int currentAngle = 90;              // Default angle
int currentChannel = -1;            // PCA9685 channel selected (0 to 15)

// MG996R is a STANDARD 180° servo (not 270°). Safe pulse range: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000. Calibrate if needed.
const int SERVO_MIN = 102;  // ≈ 500 µs → 0°
const int SERVO_MAX = 491;  // ≈ 2400 µs → 180°

String inputString = "";     
bool stringComplete = false;

// Converts angle (0–180) to PCA9685 pulse length
int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);  // ESP32 default SDA/SCL pins

  // Verify the PCA9685 is actually on the bus before using it.
  Wire.beginTransmission(PCA_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("❌ PCA9685 not found at 0x40. Check wiring (SDA=21, SCL=22) and power, then reset.");
    while (true) delay(1000);  // Halt — nothing works without the driver board
  }

  pwm.begin();
  pwm.setPWMFreq(50);  // 50 Hz for servos
  delay(10);

  Serial.println("=== PCA9685 MG996R High-Torque Servo Tester ===");
  Serial.println("Type: ch <number> to select servo channel (0-15), e.g. ch 3");
  Serial.println("Then enter angle (0–180) to move the MG996R servo");
  Serial.println("Current angle defaults to 90° on attach");
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    inputString.trim();

    if (inputString.startsWith("ch")) {
      int spaceIndex = inputString.indexOf(' ');
      if (spaceIndex != -1) {
        int ch = inputString.substring(spaceIndex + 1).toInt();
        if (ch >= 0 && ch <= 15) {
          currentChannel = ch;
          pwm.setPWM(currentChannel, 0, angleToPulse(currentAngle));
          Serial.print("✅ Channel set to ");
          Serial.println(currentChannel);
        } else {
          Serial.println("❌ Invalid channel. Use 0-15.");
        }
      } else {
        Serial.println("❌ Usage: ch <number>  (e.g., ch 3)");
      }
    } else {
      if (currentChannel == -1) {
        Serial.println("⚠️ No channel selected. Use: ch <number>");
      } else {
        int angle = inputString.toInt();
        // toInt() returns 0 on parse failure — only accept 0 if "0" was typed.
        bool numeric = (angle != 0 || inputString == "0");
        if (numeric && angle >= 0 && angle <= 180) {
          currentAngle = angle;
          pwm.setPWM(currentChannel, 0, angleToPulse(currentAngle));
          Serial.print("↪️ Channel ");
          Serial.print(currentChannel);
          Serial.print(" moved to angle: ");
          Serial.println(currentAngle);
        } else {
          Serial.println("❌ Invalid angle. Enter 0–180.");
        }
      }
    }

    inputString = "";
    stringComplete = false;
  }
}

void serialEvent() {
  while (Serial.available()) {
    char inChar = (char)Serial.read();
    if (inChar == '\n') {
      stringComplete = true;
    } else if (inputString.length() < 16) {
      inputString += inChar;  // Capped to prevent runaway growth on missing newline
    }
  }
}

/*
============================================
🔧 USAGE EXAMPLE (in Arduino Serial Monitor)
============================================

1. Upload to ESP32.

2. Open Serial Monitor (baud 115200, line ending: Newline).

3. Select a PCA9685 channel (0–15) with:
   ch 0
   ch 15

4. Then type angles 0–180 to move MG996R:
   0
   90
   180

Notes:
- PCA9685 connected to ESP32 I2C pins SDA=21, SCL=22.
- Channels 0–15 correspond to servo outputs on PCA9685.
- Ensure **5V 2A+ power supply** for MG996R (don’t power from ESP32).
- MG996R is a standard 180° servo — never send pulses for >180° or you risk
  stripping gears / burning the motor against its mechanical stops.
- You may need to fine-tune SERVO_MIN/SERVO_MAX for exact 0°/180°.
*/
