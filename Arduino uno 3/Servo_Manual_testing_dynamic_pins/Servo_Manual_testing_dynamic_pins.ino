// Servo_Manual_testing_dynamic_pins
// Purpose : Test a servo on any Uno pin without re-flashing — pick the pin
//           at runtime ("pin 13"), then type angles (0–180).
// Board   : Arduino Uno (pins 2–13 and A0–A5 = 14–19; 0/1 reserved for Serial)
// Wiring  : Servo signal → chosen pin, servo V+ → external 5 V supply, grounds common.
// Library : Servo (bundled with the Arduino IDE)
// Serial  : 115200 baud, line ending "Newline". Commands: "pin <n>", "<angle>".

#include <Servo.h>  // Include the Servo library to control servo motors

const int MIN_PIN = 2;   // Lowest usable pin (0/1 are Serial TX/RX)
const int MAX_PIN = 19;  // Highest usable pin (A5 = 19)

Servo myservo;          // Create a servo object
int currentAngle = 90;  // Default angle to use when servo is first attached
int currentPin = -1;    // No pin selected initially

String inputString = "";     // String to store input from Serial
bool stringComplete = false; // Flag to track if a full command is received

void setup() {
  Serial.begin(115200);  // Start serial communication at 115200 baud
  // Print instructions for the user
  Serial.println("=== Servo Manual Tester ===");
  Serial.println("Type: pin <number> to attach servo (e.g., pin 13)");
  Serial.println("Then enter angle (0–180) to rotate the servo");
}

void loop() {
  // Run when a full string is received
  if (stringComplete) {
    inputString.trim();  // Remove whitespace from both ends of the input

    // Handle pin change command
    if (inputString.startsWith("pin")) {
      int spaceIndex = inputString.indexOf(' ');
      if (spaceIndex != -1) {
        int pin = inputString.substring(spaceIndex + 1).toInt();  // Extract pin number
        // Uno digital pins 2–13 + analog A0–A5 (14–19). Pins 0/1 are TX/RX and would break Serial.
        if (pin >= MIN_PIN && pin <= MAX_PIN) {
          if (myservo.attached()) {
            myservo.detach();  // Detach previous pin
          }
          currentPin = pin;
          myservo.attach(currentPin);       // Attach servo to the selected pin
          myservo.write(currentAngle);      // Move servo to current angle
          Serial.print("✅ Servo attached to pin ");
          Serial.println(currentPin);
        } else {
          Serial.println("❌ Invalid pin. Use 2–19 (avoid 0/1 = Serial TX/RX).");
        }
      } else {
        Serial.println("❌ Usage: pin <number>  (e.g., pin 13)");
      }
    }

    // Handle angle input
    else {
      if (currentPin == -1) {
        Serial.println("⚠️ No pin selected. Use: pin <number>");
      } else {
        int angle = inputString.toInt();  // Convert input to integer
        // toInt() returns 0 on parse failure — only accept 0 if "0" was typed,
        // otherwise garbage like "abc" would silently move the servo to 0°.
        bool numeric = (angle != 0 || inputString == "0");
        if (numeric && angle >= 0 && angle <= 180) {
          currentAngle = angle;
          myservo.write(currentAngle);    // Move the servo to desired angle
          Serial.print("↪️ Servo moved to: ");
          Serial.println(currentAngle);
        } else {
          Serial.println("❌ Invalid angle. Enter a value between 0 and 180.");
        }
      }
    }

    // Clear the input and reset the flag
    inputString = "";
    stringComplete = false;
  }
}

// This function is triggered automatically when Serial data is available
void serialEvent() {
  while (Serial.available()) {
    char inChar = (char)Serial.read();  // Read incoming character
    if (inChar == '\n') {
      stringComplete = true;  // Command finished when newline is received
    } else if (inputString.length() < 16) {
      inputString += inChar;  // Append (capped to prevent runaway growth on missing newline)
    }
  }
}


/*
============================================
🔧 USAGE EXAMPLE (in Arduino Serial Monitor)
============================================

1. Upload the code to your Arduino board.

2. Open Serial Monitor:
   - Set baud rate to **115200**
   - Set line ending to **"Newline"**

3. First, attach a servo to a pin:
   Example:
     pin 13
     Servo attached to pin 13

4. Then, send angle values to move the servo:
   Examples:
     0     → Servo moves to 0°
     90    → Servo moves to 90°
     180   → Servo moves to 180°

NOTE:
- You can change the pin anytime by typing: `pin <new_pin_number>`
- Servo library uses Timer1, so any digital pin (2–19) works — hardware PWM not required.
- Avoid pins 0 and 1 (TX/RX) — attaching the servo there breaks Serial.
- Use an external power source for high-torque servos.

*/
