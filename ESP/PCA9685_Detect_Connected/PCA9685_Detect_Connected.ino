// PCA9685_Detect_Connected
// Identify which PCA9685 channels actually have a servo wired up, and
// track the "assumed current angle" for each (default 90° on boot).
//
// IMPORTANT: the PCA9685 has NO electrical feedback. It always outputs PWM
// regardless of what's connected. So real auto-detection requires extra
// hardware (current sensor). What this sketch does instead:
//
//   * Interactive wiggle scan — wiggles each channel; you confirm visually
//     and reply y/n in the Serial Monitor. Builds the connected map.
//   * Manual mark — if you already know which channels are wired:
//       mark 0,3,5,7
//   * Tracks assumed current angle per channel (starts at 90°, updates on
//     any 'set'/'home' command).
//   * Persists the connected map + last angles to NVS so it survives reboot.
//
// Board   : ESP32 dev board
// Wiring  : PCA9685 SDA → GPIO 21, SCL → GPIO 22, VCC → 3V3, GND → GND.
//           Servo power → PCA9685 V+ screw terminal (external 5–6 V supply).
// Library : Adafruit PWM Servo Driver Library (Preferences is built into the
//           ESP32 Arduino core)
// Serial  : 115200 baud, line ending "Newline". Type 'help' for commands.

#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Preferences.h>

const uint8_t PCA_ADDR = 0x40;  // Default PCA9685 I2C address

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);
Preferences prefs;

const int NUM_CH    = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int SERVO_MIN = 102;   // ≈ 500 µs → 0°
const int SERVO_MAX = 491;   // ≈ 2400 µs → 180°
const int DEFAULT_ANGLE = 90;

bool pcaOk = false;
bool connected[NUM_CH];
int  currentAngles[NUM_CH];

String inputString = "";
bool stringComplete = false;

// =========================================================================
// HELPERS
// =========================================================================

int angleToPulse(int angle) {
  return map(angle, 0, 180, SERVO_MIN, SERVO_MAX);
}

void writeChannel(int ch, int angle) {
  pwm.setPWM(ch, 0, angleToPulse(angle));
  currentAngles[ch] = angle;
}

void releaseChannel(int ch) {
  pwm.setPWM(ch, 0, 0);   // 0 = no PWM = servo limp
}

bool detectPCA9685(uint8_t addr = 0x40) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

// Read one full line from Serial, blocking. Used during interactive scan.
String readLineBlocking() {
  String s = "";
  while (true) {
    if (Serial.available()) {
      char c = (char)Serial.read();
      if (c == '\n') break;
      if (c != '\r') s += c;
    }
    delay(5);
  }
  s.trim();
  s.toLowerCase();
  return s;
}

// =========================================================================
// WIGGLE / SCAN
// =========================================================================

// Wiggle one channel back and forth around 90°, then return to its previous angle.
void wiggleChannel(int ch) {
  int original = currentAngles[ch];
  for (int rep = 0; rep < 3; rep++) {
    pwm.setPWM(ch, 0, angleToPulse(75));
    delay(180);
    pwm.setPWM(ch, 0, angleToPulse(105));
    delay(180);
  }
  pwm.setPWM(ch, 0, angleToPulse(original));
  currentAngles[ch] = original;
}

void interactiveScan() {
  Serial.println();
  Serial.println("=== Interactive scan ===");
  Serial.println("Each channel will wiggle for ~1s. Type:");
  Serial.println("   y = servo moved   →   marked CONNECTED");
  Serial.println("   n = nothing moved →   marked not connected");
  Serial.println("   s = skip this channel (don't change current mark)");
  Serial.println("   q = quit scan");
  Serial.println();

  for (int ch = 0; ch < NUM_CH; ch++) {
    Serial.print(">>> Wiggling ch");
    Serial.print(ch);
    Serial.println(" ...");
    wiggleChannel(ch);

    Serial.print("    Did ch");
    Serial.print(ch);
    Serial.print(" move? [y/n/s/q]: ");
    String resp = readLineBlocking();
    Serial.println(resp);

    if (resp == "q") {
      Serial.println("Scan aborted.");
      break;
    } else if (resp == "y") {
      connected[ch] = true;
      currentAngles[ch] = DEFAULT_ANGLE;
      pwm.setPWM(ch, 0, angleToPulse(DEFAULT_ANGLE));
      Serial.print("    ch"); Serial.print(ch);
      Serial.println(" → CONNECTED, parked at 90°");
    } else if (resp == "n") {
      connected[ch] = false;
      releaseChannel(ch);
      Serial.print("    ch"); Serial.print(ch);
      Serial.println(" → not connected, PWM released");
    } else {
      Serial.print("    ch"); Serial.print(ch);
      Serial.println(" → unchanged");
    }
  }
  Serial.println();
  Serial.println("=== Scan complete ===");
  showMap();
}

// =========================================================================
// MAP DISPLAY / MARK / UNMARK
// =========================================================================

void showMap() {
  Serial.println();
  Serial.println("Channel | Connected | Current Angle");
  Serial.println("--------+-----------+--------------");
  int total = 0;
  for (int ch = 0; ch < NUM_CH; ch++) {
    Serial.print("   ");
    if (ch < 10) Serial.print(' ');
    Serial.print(ch);
    Serial.print("   |    ");
    if (connected[ch]) {
      Serial.print("YES");
      total++;
    } else {
      Serial.print(" no");
    }
    Serial.print("    |   ");
    if (connected[ch]) {
      Serial.print(currentAngles[ch]);
      Serial.println("°");
    } else {
      Serial.println(" -");
    }
  }
  Serial.print("Total connected: ");
  Serial.print(total);
  Serial.print(" / ");
  Serial.println(NUM_CH);
}

void markList(String csv, bool value) {
  int start = 0;
  int marked = 0;
  while (start < (int)csv.length()) {
    int comma = csv.indexOf(',', start);
    if (comma == -1) comma = csv.length();
    String tok = csv.substring(start, comma);
    tok.trim();
    // Validate token is purely numeric — toInt() returns 0 for garbage,
    // which would silently (un)mark channel 0 on a typo like "mark x".
    bool numeric = tok.length() > 0;
    for (unsigned int i = 0; i < tok.length(); i++) {
      if (!isDigit(tok[i])) { numeric = false; break; }
    }
    if (numeric) {
      int ch = tok.toInt();
      if (ch >= 0 && ch < NUM_CH) {
        connected[ch] = value;
        if (value) {
          currentAngles[ch] = DEFAULT_ANGLE;
          pwm.setPWM(ch, 0, angleToPulse(DEFAULT_ANGLE));
        } else {
          releaseChannel(ch);
        }
        marked++;
      }
    }
    start = comma + 1;
  }
  Serial.print(value ? "✅ marked " : "✖️ unmarked ");
  Serial.print(marked);
  Serial.println(" channel(s)");
}

// =========================================================================
// PERSISTENCE
// =========================================================================

void saveMap() {
  prefs.begin("detect", false);
  prefs.putBytes("conn",   connected,     sizeof(connected));
  prefs.putBytes("angles", currentAngles, sizeof(currentAngles));
  prefs.end();
  Serial.println("💾 Map + angles saved to NVS");
}

void loadMap() {
  prefs.begin("detect", true);
  size_t lc = prefs.getBytesLength("conn");
  size_t la = prefs.getBytesLength("angles");
  if (lc == sizeof(connected) && la == sizeof(currentAngles)) {
    prefs.getBytes("conn",   connected,     sizeof(connected));
    prefs.getBytes("angles", currentAngles, sizeof(currentAngles));
    Serial.println("📂 Map + angles loaded from NVS");
  } else {
    for (int ch = 0; ch < NUM_CH; ch++) {
      connected[ch] = false;
      currentAngles[ch] = DEFAULT_ANGLE;
    }
    Serial.println("ℹ️ No saved map — all channels start as 'not connected', angle=90°");
  }
  prefs.end();
}

// =========================================================================
// QUICK TESTS
// =========================================================================

void wiggleAllConnected() {
  int cnt = 0;
  for (int ch = 0; ch < NUM_CH; ch++) {
    if (!connected[ch]) continue;
    Serial.print("→ wiggling ch"); Serial.println(ch);
    wiggleChannel(ch);
    delay(200);
    cnt++;
  }
  if (cnt == 0) Serial.println("(no channels marked connected)");
  else { Serial.print("Done — wiggled "); Serial.print(cnt); Serial.println(" channel(s)"); }
}

void homeAll() {
  int cnt = 0;
  for (int ch = 0; ch < NUM_CH; ch++) {
    if (!connected[ch]) continue;
    writeChannel(ch, DEFAULT_ANGLE);
    cnt++;
  }
  Serial.print("Homed "); Serial.print(cnt); Serial.println(" channel(s) to 90°");
}

void releaseAll() {
  for (int ch = 0; ch < NUM_CH; ch++) releaseChannel(ch);
  Serial.println("All channels released (no PWM)");
}

// =========================================================================
// COMMAND HANDLER
// =========================================================================

void printHelp() {
  Serial.println();
  Serial.println("=== PCA9685 Connected-Servo Detector ===");
  Serial.println("Detection commands:");
  Serial.println("  scan              - interactive wiggle scan (you confirm y/n per channel)");
  Serial.println("  mark <list>       - mark channels as connected, e.g. 'mark 0,3,5,7'");
  Serial.println("  unmark <list>     - mark channels as not connected");
  Serial.println("  wiggle <ch>       - wiggle a single channel (verify by eye)");
  Serial.println("  wiggleall         - wiggle every channel marked connected");
  Serial.println();
  Serial.println("Movement commands (only affect angle tracking when used on connected ch):");
  Serial.println("  set <ch> <ang>    - move one channel to <ang> (0-180), updates current angle");
  Serial.println("  home              - send all connected channels to 90°");
  Serial.println("  release           - cut PWM on all channels (servos go limp)");
  Serial.println();
  Serial.println("Inspection / persistence:");
  Serial.println("  show / list       - print connected map + current angles");
  Serial.println("  save              - persist map + angles to NVS");
  Serial.println("  load              - reload map + angles from NVS");
  Serial.println("  help              - this message");
}

void handleCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  if (cmd == "help")      { printHelp();           return; }
  if (cmd == "scan")      { interactiveScan();     return; }
  if (cmd == "wiggleall") { wiggleAllConnected();  return; }
  if (cmd == "home")      { homeAll();             return; }
  if (cmd == "release")   { releaseAll();          return; }
  if (cmd == "save")      { saveMap();             return; }
  if (cmd == "load")      { loadMap();             return; }
  if (cmd == "show" || cmd == "list") { showMap(); return; }

  if (cmd.startsWith("mark ")) {
    markList(cmd.substring(5), true);
    return;
  }
  if (cmd.startsWith("unmark ")) {
    markList(cmd.substring(7), false);
    return;
  }

  if (cmd.startsWith("wiggle ")) {
    int ch = cmd.substring(7).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    Serial.print("Wiggling ch"); Serial.println(ch);
    wiggleChannel(ch);
    return;
  }

  if (cmd.startsWith("set ")) {
    int sp = cmd.indexOf(' ', 4);
    if (sp == -1) { Serial.println("❌ Use: set <ch> <ang>"); return; }
    int ch  = cmd.substring(4, sp).toInt();
    int ang = cmd.substring(sp + 1).toInt();
    if (ch < 0 || ch >= NUM_CH) { Serial.println("❌ Channel 0-15"); return; }
    if (ang < 0 || ang > 180)   { Serial.println("❌ Angle 0-180");  return; }
    if (!connected[ch]) {
      Serial.print("⚠️ ch"); Serial.print(ch);
      Serial.println(" not marked connected — sending PWM anyway. Use 'mark "
                     + String(ch) + "' to remember it.");
    }
    writeChannel(ch, ang);
    Serial.print("ch"); Serial.print(ch);
    Serial.print(" → "); Serial.print(ang); Serial.println("°");
    return;
  }

  Serial.print("❌ Unknown: ");
  Serial.println(cmd);
  Serial.println("Type 'help' for command list.");
}

// =========================================================================
// SETUP / LOOP
// =========================================================================

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println();
  Serial.println("=== PCA9685 Connected-Servo Detector ===");

  pcaOk = detectPCA9685(PCA_ADDR);
  if (!pcaOk) {
    Serial.println("❌ PCA9685 not found at 0x40. Check wiring (SDA=21, SCL=22) and power, then reset.");
    return;
  }
  Serial.println("✅ PCA9685 detected at 0x40");

  pwm.begin();
  pwm.setPWMFreq(50);
  delay(10);

  loadMap();

  // Initialise: drive all marked-connected channels to their last-known angle
  // (defaulting to 90° if first boot). Unmarked channels stay released.
  for (int ch = 0; ch < NUM_CH; ch++) {
    if (connected[ch]) {
      pwm.setPWM(ch, 0, angleToPulse(currentAngles[ch]));
    } else {
      releaseChannel(ch);
    }
  }

  showMap();
  Serial.println();
  Serial.println("Type 'scan' to detect connected servos, or 'mark 0,3,5' if you know already.");
  Serial.println("Type 'help' for full command list.");
}

void loop() {
  serialEvent();  // ESP32 core does not auto-call serialEvent(); poll it here
  if (stringComplete) {
    if (!pcaOk) {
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
