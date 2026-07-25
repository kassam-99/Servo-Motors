// PCA9685_All_Channels_Healthcheck
// Bring-up / diagnostic tool. Detects the PCA9685, then runs:
//   - sequential sweep (channel-by-channel) on boot
//   - on-demand wave test, single-channel sweep, I2C scan, park, release.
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

const int NUM_CH       = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN    = 102;  // ≈ 500 µs → 0°
const int SERVO_MAX    = 491;  // ≈ 2400 µs → 180°
const int SWEEP_DELAY  = 30;   // ms between angle steps
const int SWEEP_STEP   = 5;    // degrees per step

bool i2cOk = false;

String inputString = "";
bool stringComplete = false;

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

bool checkI2C(uint8_t addr = 0x40) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

void sweepChannel(int ch) {
  Serial.print("→ Sweeping ch"); Serial.print(ch); Serial.print(" ... ");
  unsigned long t0 = millis();
  for (int a = 0; a <= 180; a += SWEEP_STEP) {
    pwm.setPWM(ch, 0, angleToPulse(a));
    delay(SWEEP_DELAY);
  }
  for (int a = 180; a >= 0; a -= SWEEP_STEP) {
    pwm.setPWM(ch, 0, angleToPulse(a));
    delay(SWEEP_DELAY);
  }
  pwm.setPWM(ch, 0, angleToPulse(90));
  Serial.print("done (");
  Serial.print(millis() - t0);
  Serial.println(" ms)");
}

void sequentialTest() {
  Serial.println("\n=== Sequential sweep (one channel at a time) ===");
  for (int ch = 0; ch < NUM_CH; ch++) {
    sweepChannel(ch);
    delay(300);
  }
  Serial.println("=== Sequential test complete ===\n");
}

void waveTest() {
  Serial.println("\n=== Wave test (sinusoidal, all channels, ~6s) ===");
  unsigned long start = millis();
  while (millis() - start < 6000) {
    float t = (millis() - start) / 1000.0f;
    for (int ch = 0; ch < NUM_CH; ch++) {
      float phase = ch * (PI / 8);
      int angle = 90 + (int)(70 * sin(2 * PI * 0.5 * t + phase));
      pwm.setPWM(ch, 0, angleToPulse(angle));
    }
    delay(20);
  }
  for (int ch = 0; ch < NUM_CH; ch++) pwm.setPWM(ch, 0, angleToPulse(90));
  Serial.println("=== Wave test complete ===\n");
}

void parkAll() {
  for (int i = 0; i < NUM_CH; i++) pwm.setPWM(i, 0, angleToPulse(90));
  Serial.println("All channels parked at 90°");
}

void releaseAll() {
  // setPWM(ch, 0, 0) tells the chip to hold output low → no PWM → servo limp.
  for (int i = 0; i < NUM_CH; i++) pwm.setPWM(i, 0, 0);
  Serial.println("All channels released (no PWM, servos limp)");
}

void scanI2C() {
  Serial.println("\nI2C scan:");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.print("  device at 0x");
      if (a < 16) Serial.print('0');
      Serial.println(a, HEX);
      found++;
    }
  }
  Serial.print("Total: ");
  Serial.println(found);
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "seq")     { sequentialTest(); return; }
  if (cmd == "wave")    { waveTest();       return; }
  if (cmd == "park")    { parkAll();        return; }
  if (cmd == "release") { releaseAll();     return; }
  if (cmd == "scan")    { scanI2C();        return; }

  if (cmd.startsWith("ch ")) {
    int ch = cmd.substring(3).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    sweepChannel(ch);
    return;
  }

  if (cmd == "help") {
    Serial.println("Commands:");
    Serial.println("  seq       - sweep each channel 0-15 in turn");
    Serial.println("  wave      - sinusoidal wave on all channels for 6s");
    Serial.println("  ch <n>    - sweep a single channel");
    Serial.println("  park      - all channels to 90°");
    Serial.println("  release   - cut PWM (servos go limp)");
    Serial.println("  scan      - scan I2C bus for devices");
    return;
  }

  Serial.print("❌ Unknown: ");
  Serial.println(cmd);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println("=== PCA9685 All-Channels Healthcheck ===");

  i2cOk = checkI2C(PCA_ADDR);
  if (!i2cOk) {
    Serial.println("❌ No PCA9685 detected at 0x40. Check wiring (SDA=21, SCL=22) and power, then reset.");
    scanI2C();
    return;
  }
  Serial.println("✅ PCA9685 detected at 0x40");

  pwm.begin();
  pwm.setPWMFreq(50);
  delay(10);
  parkAll();

  Serial.println("Press any key within 3 seconds to skip auto-sweep...");
  unsigned long waitStart = millis();
  bool skip = false;
  while (millis() - waitStart < 3000) {
    if (Serial.available()) {
      while (Serial.available()) Serial.read();   // drain the trigger char(s)
      skip = true;
      break;
    }
    delay(50);
  }
  if (skip) {
    Serial.println("Skipped. Type 'help' for commands.");
  } else {
    Serial.println("Auto-running sequential sweep ...");
    sequentialTest();
  }
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    if (!i2cOk) {
      // Don't silently swallow commands when the driver board is absent.
      Serial.println("❌ PCA9685 missing — fix wiring/power and press RESET.");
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
