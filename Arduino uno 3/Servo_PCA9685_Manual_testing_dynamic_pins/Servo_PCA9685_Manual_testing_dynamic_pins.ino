// Servo_PCA9685_Manual_testing_dynamic_pins
// Purpose : Drive any of the 16 PCA9685 channels from the Serial Monitor —
//           select a channel ("ch 3"), then type angles (0–180).
// Board   : Arduino Uno
// Wiring  : PCA9685 SDA → A4, SCL → A5, VCC → 5 V, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V supply).
// Library : Adafruit PWM Servo Driver Library
// Serial  : 115200 baud, line ending "Newline". Commands: "ch <n>", "<angle>".

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address (all jumpers open)

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);

int currentAngle = 90;
int currentChannel = -1;  // PCA9685 channel selected (0 to 15)

// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
// Adjust (carefully) if your servo doesn't fully reach 0° or 180°.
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
  Wire.begin();  // Arduino Uno uses default pins A4(SDA), A5(SCL)

  // Verify the PCA9685 is actually on the bus before using it.
  Wire.beginTransmission(PCA_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("❌ PCA9685 not found at 0x40. Check wiring (SDA=A4, SCL=A5) and power, then reset.");
    while (true) delay(1000);  // Halt — nothing works without the driver board
  }

  pwm.begin();
  pwm.setPWMFreq(50);  // 50 Hz for servos
  delay(10);

  Serial.println("=== PCA9685 Servo Manual Tester ===");
  Serial.println("Type: ch <number> to select servo channel (0-15), e.g. ch 3");
  Serial.println("Then enter angle (0–180) to move the servo");
  Serial.println("Current angle defaults to 90° on attach");
}

void loop() {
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
