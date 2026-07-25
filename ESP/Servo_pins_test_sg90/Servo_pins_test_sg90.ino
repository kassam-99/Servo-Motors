// Servo_pins_test_sg90
// Purpose : Automated sweep test of up to 6 SG90s wired directly to ESP32
//           GPIOs — each servo sweeps 0→180→0 in turn, once, at boot.
// Board   : ESP32 dev board
// Wiring  : Servo signals → GPIOs 13, 18, 14, 27, 26, 25 (edit servoPins[]).
//           Servo V+ → external 5 V supply, grounds common with the ESP32.
// Library : ESP32Servo
// Serial  : 115200 baud (log output only — no commands).

#include <ESP32Servo.h>  // Include library to control servos with ESP32

const int SWEEP_STEP_DEG = 30;   // degrees per sweep step
const int SWEEP_STEP_MS  = 500;  // pause per step so the servo can arrive

// List of GPIO pins connected to each servo.
// Avoiding strapping pins (0, 2, 5, 12, 15) and input-only pins (34–39).
const int servoPins[] = {13, 18, 14, 27, 26, 25};

// Calculate number of servos based on array size
const int numServos = sizeof(servoPins) / sizeof(servoPins[0]);

// Create a Servo object for each pin
Servo servos[numServos];

void setup() {
  Serial.begin(115200);  // Start Serial communication
  delay(1000);           // Wait for serial to initialize

  Serial.println("=== Starting Servo Pin Test ===");

  // Attach each servo to its corresponding pin
  for (int i = 0; i < numServos; i++) {
    servos[i].attach(servoPins[i]);  // Attach the servo to the specified GPIO pin
    Serial.print("✅ Attached servo to GPIO ");
    Serial.println(servoPins[i]);
    delay(300);  // Brief delay to stabilize before moving to the next
  }

  // Begin automated sweeping test
  testServoPins();
}

void loop() {
  // Empty loop – all action is in setup()
}

// Function to test each servo by sweeping it back and forth
void testServoPins() {
  for (int i = 0; i < numServos; i++) {
    Serial.print("🔁 Testing GPIO ");
    Serial.println(servoPins[i]);

    // Sweep from 0° to 180°
    for (int angle = 0; angle <= 180; angle += SWEEP_STEP_DEG) {
      servos[i].write(angle);                  // Set servo to angle
      Serial.print(" -> Angle: ");
      Serial.println(angle);
      delay(SWEEP_STEP_MS);                    // Wait for servo to reach position
    }

    // Sweep back from 180° to 0°
    for (int angle = 180; angle >= 0; angle -= SWEEP_STEP_DEG) {
      servos[i].write(angle);
      Serial.print(" <- Angle: ");
      Serial.println(angle);
      delay(SWEEP_STEP_MS);
    }

    Serial.println("✅ Done with this pin.\n");
    delay(1000);  // Wait before testing next servo
  }
}
