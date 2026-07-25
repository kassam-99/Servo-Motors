// Simple_Code
// Purpose : Minimal single-servo tester — three fixed positions via one-key commands.
// Board   : Arduino Uno (or any AVR board supported by the Servo library)
// Wiring  : Servo signal → pin 7, servo V+ → external 5 V supply, grounds common.
// Library : Servo (bundled with the Arduino IDE)
// Serial  : 115200 baud. Commands: 'a' = 0°, 'd' = 180°, 'r' = 90°.

#include <Servo.h>  // Include Servo library for controlling servo motors

const int SERVO_PIN = 7;   // Servo signal pin

Servo myservo;             // Create a Servo object
int currentAngle = 90;     // Start the servo at 90° (neutral position)

void setup() {
  Serial.begin(115200);    // Start serial communication at 115200 baud rate
  myservo.attach(SERVO_PIN); // Attach servo signal wire (Servo lib uses Timer1, so any digital pin works)
  myservo.write(currentAngle);  // Move the servo to 90° at startup

  // Print usage instructions to the Serial Monitor
  Serial.println("=== Servo Manual Tester ===");
  Serial.println("Servo auto-reset to 90° on startup");
  Serial.println("Use 'a' = 0°, 'd' = 180°, 'r' = reset to 90°");
}

void loop() {
  // Wait for input from the Serial Monitor
  if (Serial.available()) {
    char input = Serial.read();  // Read one character from serial input

    // Match input character and update angle accordingly.
    // Ignore anything that isn't a command (line endings, stray characters)
    // so a trailing '\n' doesn't produce a duplicate "Set to:" message.
    if (input == 'a') {
      currentAngle = 0;          // Move to 0°
    } else if (input == 'd') {
      currentAngle = 180;        // Move to 180°
    } else if (input == 'r') {
      currentAngle = 90;         // Reset to 90°
    } else {
      return;                    // Not a command — skip servo write and feedback
    }

    // Send the new angle to the servo
    myservo.write(currentAngle);

    // Print feedback to the Serial Monitor
    Serial.print("Set to: ");
    Serial.println(currentAngle);
  }
}
