// Servo_pins_Manual_controller_sg90
// Purpose : Manual single-servo control on any safe ESP32 GPIO — attach at
//           runtime ("p13"), then use shortcuts or numeric angles.
// Board   : ESP32 dev board
// Wiring  : Servo signal → chosen GPIO (see safePins[] below).
//           Servo V+ → external 5 V supply, grounds common with the ESP32.
// Library : ESP32Servo
// Serial  : 115200 baud, line ending "Newline".
//           Commands: pXX (attach GPIO), a = 0°, d = 180°, r = 90°, N = angle.
// Note    : readStringUntil() blocks up to 1 s if a line arrives without '\n';
//           with the Serial Monitor set to "Newline" it returns immediately.

#include <ESP32Servo.h>  // Include the ESP32Servo library for ESP32 PWM control

Servo myservo;              // Create a servo object
int currentAngle = 90;      // Default angle to start from
int currentPin = -1;        // No pin attached initially

// Safe output GPIOs on ESP32: avoids input-only pins (34–39),
// SPI flash pins (6–11), and strapping pins (0, 2, 5, 12, 15).
const int safePins[] = {4, 13, 14, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33};
const int numSafePins = sizeof(safePins) / sizeof(safePins[0]);

bool isSafePin(int pin) {
  for (int i = 0; i < numSafePins; i++) {
    if (safePins[i] == pin) return true;
  }
  return false;
}

void moveServo(int angle) {
  currentAngle = angle;
  myservo.write(currentAngle);
  Serial.print("↪️ Moved to angle: ");
  Serial.println(currentAngle);
}

void setup() {
  Serial.begin(115200);     // Start Serial communication

  // Print user instructions
  Serial.println("=== ESP32 Servo Manual Controller ===");
  Serial.println("Commands:");
  Serial.println("  pXX  = attach servo to GPIO XX (e.g., p13)");
  Serial.println("  a    = move to 0°");
  Serial.println("  d    = move to 180°");
  Serial.println("  r    = reset to 90°");
  Serial.println("  N    = move to angle N (0–180)");
  Serial.println("Safe GPIOs: 4, 13, 14, 16-19, 21-23, 25-27, 32, 33");
}

void loop() {
  if (!Serial.available()) return;

  String command = Serial.readStringUntil('\n');
  command.trim();
  if (command.length() == 0) return;

  // --- Pin attach: pXX ---
  if (command.startsWith("p") && command.length() > 1) {
    int newPin = command.substring(1).toInt();

    if (!isSafePin(newPin)) {
      Serial.println("❌ Invalid pin. Safe GPIOs: 4, 13, 14, 16-19, 21-23, 25-27, 32, 33");
      return;
    }

    if (currentPin != -1) {
      myservo.detach();
      delay(100);
    }
    myservo.attach(newPin);
    currentPin = newPin;
    myservo.write(currentAngle);
    Serial.print("✅ Attached to GPIO ");
    Serial.print(newPin);
    Serial.print(" at ");
    Serial.print(currentAngle);
    Serial.println("°");
    return;
  }

  // --- All angle commands require an attached pin ---
  if (currentPin == -1) {
    Serial.println("⚠️ No pin attached. Use 'pXX' to attach a GPIO pin first.");
    return;
  }

  // --- Shortcut commands ---
  if (command == "a") { moveServo(0);   return; }
  if (command == "d") { moveServo(180); return; }
  if (command == "r") { moveServo(90);  return; }

  // --- Numeric angle ---
  int angle = command.toInt();
  // toInt() returns 0 on parse failure; check that "0" was actually typed.
  if (angle == 0 && command != "0") {
    Serial.print("❌ Unknown command: ");
    Serial.println(command);
    return;
  }
  if (angle < 0 || angle > 180) {
    Serial.println("❌ Angle out of range (0–180).");
    return;
  }
  moveServo(angle);
}
