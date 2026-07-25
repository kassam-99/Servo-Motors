// Servo_Manual_testing
// Purpose : Move one servo to any angle typed in the Serial Monitor (0–180).
// Board   : Arduino Uno (or any AVR board supported by the Servo library)
// Wiring  : Servo signal → pin 7, servo V+ → external 5 V supply, grounds common.
// Library : Servo (bundled with the Arduino IDE)
// Serial  : 115200 baud, line ending "Newline". Type an angle, press Enter.

#include <Servo.h>  // Include the Servo library to control servo motors

const int SERVO_PIN = 7;  // Servo signal pin

Servo myservo;  // Create a servo object
int currentAngle = 90;  // Start with servo at 90° (center)

String inputString = "";     // String to store user input from Serial Monitor
bool stringComplete = false; // Flag indicating whether user finished typing input

void setup() {
  Serial.begin(115200);       // Start serial communication at 115200 baud
  myservo.attach(SERVO_PIN);  // Attach servo signal wire (Servo lib uses Timer1, so any digital pin works)
  myservo.write(currentAngle); // Move servo to initial position (90°)

  // Print instructions for the user
  Serial.println("=== Servo Manual Tester ===");
  Serial.println("Servo is attached to pin 7.");
  Serial.println("Enter an angle between 0 and 180, then press Enter.");
  Serial.println("Example: 45");
}

void loop() {
  // When a complete string has been entered in the Serial Monitor
  if (stringComplete) {
    inputString.trim();  // Remove any extra whitespace or line endings
    int angle = inputString.toInt();  // Convert input string to integer

    // toInt() returns 0 on parse failure, so "abc" would silently move the
    // servo to 0°. Only accept 0 when the user actually typed "0".
    bool numeric = (angle != 0 || inputString == "0");

    // Check if the input is a valid servo angle
    if (numeric && angle >= 0 && angle <= 180) {
      currentAngle = angle;           // Update angle variable
      myservo.write(currentAngle);    // Move the servo
      Serial.print("✅ Servo moved to angle: ");
      Serial.println(currentAngle);   // Confirm movement
    } else {
      // Invalid input handling
      Serial.println("❌ Invalid angle. Please enter a number from 0 to 180.");
    }

    // Clear the input buffer and reset completion flag
    inputString = "";
    stringComplete = false;
  }
}

// This function is called automatically when new serial data is received
void serialEvent() {
  while (Serial.available()) {
    char inChar = (char)Serial.read();  // Read each character

    // Check if the user pressed Enter (newline character)
    if (inChar == '\n') {
      stringComplete = true;  // Full command received
    } else if (inputString.length() < 16) {
      inputString += inChar;  // Append character to input string (capped to prevent runaway growth)
    }
  }
}

/*
==========================================
🔧 USAGE EXAMPLE (in Arduino Serial Monitor)
==========================================

1. Upload this code to your Arduino board.

2. Open Serial Monitor:
   - Set Baud Rate to 115200
   - Set Line Ending to “Newline”

3. Type a number between 0 and 180 and press Enter.
   Example:
     0     → Servo goes to 0°
     90    → Servo goes to 90° (center)
     180   → Servo goes to 180°

⚠️ NOTES:
- Make sure the servo is powered correctly.
- The Servo library uses Timer1 to generate the pulse, so any digital pin works.
- Servo power should ideally come from an external source if it draws high current.

*/
