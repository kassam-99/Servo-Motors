// ServoWeb_ESP32
// Web dashboard for a 16-channel PCA9685 servo board, running on ESP32.
// Open the served page in any browser, or drive it from servo_cli.py.
//
// FILES IN THIS PROJECT (all in the ServoWeb/ folder):
//   ServoWeb_ESP32.ino   ← this firmware (HTML/CSS embedded as PROGMEM below)
//   index.html           ← editable source for the dashboard UI
//   style.css            ← editable source for styles
//   servo_cli.py         ← Python CLI for headless control
//                          (also: `python servo_cli.py update-assets`
//                           re-injects edited HTML/CSS into this .ino)
//
// HARDWARE:
//   Board: ESP32 dev board. Serial log: 115200 baud.
//   PCA9685 @ 0x40, SDA=GPIO 21, SCL=GPIO 22
//   (optional) INA219 @ 0x41 — shows live current/voltage in the dashboard
//   Servo power → PCA9685 V+ screw terminal (external 5–6 V supply, common GND)
//
// LIBRARIES (Library Manager):
//   - Adafruit PWM Servo Driver Library
//   - Adafruit INA219 (optional)
//   - WiFi, WebServer (built into ESP32 Arduino core)
//
// NETWORK SETUP:
//   By default this runs as a WiFi Access Point so you don't need to
//   configure anything — connect your phone/laptop to "ServoWeb" SSID
//   (password "servo1234") then browse to http://192.168.4.1
//
//   To use your home WiFi instead, set USE_AP_MODE = false and fill in
//   WIFI_SSID / WIFI_PASS below. The ESP32's IP will be printed on Serial.
//
// API ENDPOINTS:
//   GET /                       → dashboard HTML
//   GET /style.css              → dashboard CSS
//   GET /api/status             → JSON with all channels + INA readings
//   GET /api/move?ch=N&angle=A  → move channel N to angle A (0-180)
//   GET /api/release?ch=N       → release channel N (omit ch for all)
//   GET /api/home               → all connected channels to 90°
//   GET /api/connect?ch=N&v=1   → mark channel N as connected (v=0 unmark)

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <Adafruit_INA219.h>

// ===== NETWORK CONFIG =====
const bool USE_AP_MODE = true;
const char* AP_SSID    = "ServoWeb";
const char* AP_PASS    = "servo1234";   // min 8 chars for WPA2
const char* WIFI_SSID  = "YOUR_SSID";   // only used if USE_AP_MODE = false
const char* WIFI_PASS  = "YOUR_PASS";

// ===== HARDWARE CONFIG =====
const uint8_t PCA_ADDR  = 0x40;  // PCA9685 default address
const uint8_t INA_ADDR  = 0x41;  // INA219 with A0 jumper soldered

const int   NUM_CH      = 16;
// Safe pulse range for SG90/MG996R-class servos: ~500–2400 µs.
// PCA9685 tick math at 50 Hz: ticks = µs × 4096 / 20000.
const int   SERVO_MIN   = 102;   // ≈ 500 µs → 0°
const int   SERVO_MAX   = 491;   // ≈ 2400 µs → 180°
const int   DEFAULT_ANG = 90;

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(PCA_ADDR);
Adafruit_INA219         ina(INA_ADDR);
WebServer               server(80);

bool inaOk = false;
int  currentAngles[NUM_CH];
bool connected[NUM_CH];

// ===== HELPERS =====
int angleToPulse(int a) { return map(a, 0, 180, SERVO_MIN, SERVO_MAX); }

void writeChannel(int ch, int angle) {
  pwm.setPWM(ch, 0, angleToPulse(angle));
  currentAngles[ch] = angle;
}

void releaseChannel(int ch) { pwm.setPWM(ch, 0, 0); }

void sendJsonOk()  { server.send(200, "application/json", "{\"ok\":true}"); }
void sendJsonErr(const char* msg) {
  String body = "{\"error\":\"";
  body += msg;
  body += "\"}";
  server.send(400, "application/json", body);
}

void addCors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
}

// Strictly parse a non-negative integer query arg. String::toInt() returns 0
// for garbage, so "?ch=abc" would otherwise be treated as channel 0.
bool intArg(const char* name, int& out) {
  if (!server.hasArg(name)) return false;
  String v = server.arg(name);
  if (v.length() == 0 || v.length() > 5) return false;
  for (unsigned int i = 0; i < v.length(); i++) {
    if (!isDigit(v[i])) return false;
  }
  out = v.toInt();
  return true;
}

// =========================================================================
// HTML / CSS PROGMEM (regenerate with `python servo_cli.py update-assets`)
// =========================================================================

// === HTML_START ===
const char INDEX_HTML[] PROGMEM = R"HTMLRAW(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>ServoWeb Dashboard</title>
  <link rel="stylesheet" href="/style.css">
</head>
<body>
  <header>
    <div class="title-block">
      <h1>ServoWeb</h1>
      <span class="subtitle">PCA9685 dashboard</span>
    </div>
    <div class="status-bar">
      <span id="status-ina" class="status-pill">INA219: —</span>
      <span id="status-current" class="status-pill">— mA</span>
      <span id="status-voltage" class="status-pill">— V</span>
      <span id="status-conn" class="status-pill">connecting…</span>
    </div>
  </header>

  <section class="master-controls">
    <button id="btn-home-all">Home All (90°)</button>
    <button id="btn-release-all" class="danger">Release All</button>
    <button id="btn-refresh">Refresh</button>
    <button id="btn-pose-zero" class="ghost">Pose: Zero</button>
    <button id="btn-pose-max"  class="ghost">Pose: Max</button>
  </section>

  <main id="channels"></main>

  <template id="ch-card-template">
    <div class="channel-card">
      <div class="ch-header">
        <span class="ch-num"></span>
        <label class="conn-toggle">
          <input type="checkbox" class="conn-checkbox">
          <span>connected</span>
        </label>
      </div>
      <div class="ch-angle">
        <span class="angle-value">90</span><span class="angle-unit">°</span>
      </div>
      <input type="range" min="0" max="180" value="90" class="ch-slider">
      <div class="ch-actions">
        <button class="btn-home small">Home</button>
        <button class="btn-release small ghost">Release</button>
      </div>
    </div>
  </template>

  <footer>
    <span>Tip: drag a channel's slider to move it. Click "connected" to mark a wired servo.</span>
  </footer>

  <script>
    const NUM_CH = 16;
    const userIsDragging = new Set();
    let lastError = null;

    function buildChannels() {
      const container = document.getElementById('channels');
      const tpl = document.getElementById('ch-card-template');
      for (let i = 0; i < NUM_CH; i++) {
        const node = tpl.content.cloneNode(true);
        const card = node.querySelector('.channel-card');
        card.dataset.ch = i;
        card.querySelector('.ch-num').textContent = `Ch ${i}`;
        container.appendChild(node);
      }
      attachHandlers();
    }

    function attachHandlers() {
      document.querySelectorAll('.channel-card').forEach(card => {
        const ch       = parseInt(card.dataset.ch);
        const slider   = card.querySelector('.ch-slider');
        const valueEl  = card.querySelector('.angle-value');
        const connCb   = card.querySelector('.conn-checkbox');
        const releaseB = card.querySelector('.btn-release');
        const homeB    = card.querySelector('.btn-home');

        let dragTimer;
        slider.addEventListener('input', () => {
          valueEl.textContent = slider.value;
          clearTimeout(dragTimer);
          dragTimer = setTimeout(() => sendMove(ch, slider.value), 40);
        });
        slider.addEventListener('pointerdown', () => userIsDragging.add(ch));
        slider.addEventListener('pointerup',   () => setTimeout(() => userIsDragging.delete(ch), 200));
        slider.addEventListener('pointercancel', () => userIsDragging.delete(ch));

        connCb.addEventListener('change', () => sendConnect(ch, connCb.checked));
        releaseB.addEventListener('click', () => sendRelease(ch));
        homeB.addEventListener('click', () => {
          slider.value = 90;
          valueEl.textContent = '90';
          sendMove(ch, 90);
        });
      });

      document.getElementById('btn-home-all').addEventListener('click', sendHomeAll);
      document.getElementById('btn-release-all').addEventListener('click', sendReleaseAll);
      document.getElementById('btn-refresh').addEventListener('click', refreshStatus);
      document.getElementById('btn-pose-zero').addEventListener('click', () => applyPoseAll(0));
      document.getElementById('btn-pose-max').addEventListener('click',  () => applyPoseAll(180));
    }

    function setStatus(text, cls) {
      const pill = document.getElementById('status-conn');
      pill.textContent = text;
      pill.className = 'status-pill ' + cls;
    }

    async function refreshStatus() {
      try {
        const r = await fetch('/api/status', { cache: 'no-store' });
        if (!r.ok) throw new Error('HTTP ' + r.status);
        const data = await r.json();
        setStatus('online', 'ok');

        if (data.ina_present) {
          document.getElementById('status-ina').textContent     = 'INA219 ✓';
          document.getElementById('status-current').textContent = data.current_mA.toFixed(1) + ' mA';
          document.getElementById('status-voltage').textContent = data.voltage_V.toFixed(2) + ' V';
        } else {
          document.getElementById('status-ina').textContent     = 'INA219 —';
          document.getElementById('status-current').textContent = '— mA';
          document.getElementById('status-voltage').textContent = '— V';
        }

        data.channels.forEach(c => {
          const card = document.querySelector(`.channel-card[data-ch="${c.ch}"]`);
          if (!card) return;
          const slider  = card.querySelector('.ch-slider');
          const valueEl = card.querySelector('.angle-value');
          const connCb  = card.querySelector('.conn-checkbox');

          if (!userIsDragging.has(c.ch)) {
            slider.value = c.angle;
            valueEl.textContent = c.angle;
          }
          connCb.checked = c.connected;
          card.classList.toggle('connected', c.connected);
        });
      } catch (e) {
        setStatus('offline', 'err');
        if (lastError !== e.message) {
          console.warn('status fetch failed:', e);
          lastError = e.message;
        }
      }
    }

    async function sendMove(ch, angle)  { await fetch(`/api/move?ch=${ch}&angle=${angle}`); }
    async function sendRelease(ch)      { await fetch(`/api/release?ch=${ch}`); refreshStatus(); }
    async function sendReleaseAll()     { await fetch(`/api/release`); refreshStatus(); }
    async function sendHomeAll()        { await fetch(`/api/home`); refreshStatus(); }
    async function sendConnect(ch, v)   { await fetch(`/api/connect?ch=${ch}&v=${v ? 1 : 0}`); refreshStatus(); }

    async function applyPoseAll(angle) {
      const r = await fetch('/api/status'); const data = await r.json();
      for (const c of data.channels) {
        if (c.connected) await fetch(`/api/move?ch=${c.ch}&angle=${angle}`);
      }
      refreshStatus();
    }

    buildChannels();
    refreshStatus();
    setInterval(refreshStatus, 1500);
  </script>
</body>
</html>
)HTMLRAW";
// === HTML_END ===

// === CSS_START ===
const char STYLE_CSS[] PROGMEM = R"CSSRAW(
:root {
  --bg:           #0f1419;
  --bg-card:      #1a2332;
  --bg-card-hi:   #1f2a3d;
  --border:       #2a3548;
  --border-hi:    #3a475e;
  --text:         #d8dee9;
  --text-dim:     #7c8597;
  --accent:       #00d9c0;
  --accent-hi:    #00f5da;
  --danger:       #e74c3c;
  --warning:      #f39c12;
  --ok:           #27ae60;
  --shadow:       0 2px 8px rgba(0,0,0,0.3);
}

* { box-sizing: border-box; margin: 0; padding: 0; }

html, body {
  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', 'Inter', 'Helvetica Neue', sans-serif;
  background: var(--bg);
  color: var(--text);
  min-height: 100vh;
  font-size: 14px;
  line-height: 1.4;
}

body {
  padding: 20px;
  max-width: 1400px;
  margin: 0 auto;
}

/* ===== Header ===== */
header {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 16px;
  margin-bottom: 20px;
  padding-bottom: 16px;
  border-bottom: 1px solid var(--border);
}

.title-block {
  display: flex;
  align-items: baseline;
  gap: 10px;
}

.title-block h1 {
  font-size: 1.5rem;
  font-weight: 600;
  color: var(--accent);
  letter-spacing: -0.02em;
}

.title-block .subtitle {
  color: var(--text-dim);
  font-size: 0.85rem;
}

.status-bar {
  display: flex;
  gap: 8px;
  flex-wrap: wrap;
}

.status-pill {
  padding: 4px 10px;
  background: var(--bg-card);
  border-radius: 12px;
  border: 1px solid var(--border);
  font-size: 0.75rem;
  color: var(--text-dim);
  font-variant-numeric: tabular-nums;
}

.status-pill.ok  { color: var(--ok);     border-color: rgba(39,174,96,0.4); }
.status-pill.err { color: var(--danger); border-color: rgba(231,76,60,0.4); }

/* ===== Master controls ===== */
.master-controls {
  display: flex;
  gap: 8px;
  margin-bottom: 20px;
  flex-wrap: wrap;
}

button {
  background: var(--bg-card);
  color: var(--text);
  border: 1px solid var(--border);
  padding: 8px 14px;
  border-radius: 6px;
  cursor: pointer;
  font-size: 0.85rem;
  font-weight: 500;
  transition: all 0.15s ease;
  font-family: inherit;
}

button:hover {
  background: var(--bg-card-hi);
  border-color: var(--accent);
  color: var(--accent);
}

button:active { transform: translateY(1px); }

button.danger { color: var(--danger); border-color: rgba(231,76,60,0.3); }
button.danger:hover {
  background: rgba(231,76,60,0.1);
  border-color: var(--danger);
  color: var(--danger);
}

button.ghost {
  background: transparent;
  color: var(--text-dim);
}
button.ghost:hover { background: var(--bg-card); }

button.small {
  padding: 5px 10px;
  font-size: 0.75rem;
}

/* ===== Channel grid ===== */
main#channels {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(220px, 1fr));
  gap: 12px;
  margin-bottom: 24px;
}

.channel-card {
  background: var(--bg-card);
  border: 1px solid var(--border);
  border-radius: 10px;
  padding: 14px;
  display: flex;
  flex-direction: column;
  gap: 12px;
  transition: border-color 0.2s ease, box-shadow 0.2s ease;
  position: relative;
}

.channel-card:hover {
  border-color: var(--border-hi);
}

.channel-card.connected {
  border-color: rgba(0,217,192,0.35);
  box-shadow: 0 0 0 1px rgba(0,217,192,0.1) inset;
}

.channel-card.connected::before {
  content: '';
  position: absolute;
  top: 10px; right: 10px;
  width: 6px; height: 6px;
  background: var(--accent);
  border-radius: 50%;
  box-shadow: 0 0 8px var(--accent);
}

.ch-header {
  display: flex;
  justify-content: space-between;
  align-items: center;
}

.ch-num {
  font-weight: 600;
  font-size: 0.95rem;
  color: var(--text);
}

.channel-card.connected .ch-num { color: var(--accent); }

.conn-toggle {
  display: flex;
  align-items: center;
  gap: 5px;
  font-size: 0.7rem;
  color: var(--text-dim);
  cursor: pointer;
  user-select: none;
}

.conn-checkbox {
  cursor: pointer;
  accent-color: var(--accent);
}

.ch-angle {
  font-size: 1.6rem;
  font-weight: 300;
  text-align: center;
  color: var(--text);
  font-variant-numeric: tabular-nums;
}

.angle-unit {
  font-size: 0.9rem;
  color: var(--text-dim);
  margin-left: 1px;
}

/* ===== Range slider ===== */
.ch-slider {
  width: 100%;
  -webkit-appearance: none;
  appearance: none;
  height: 6px;
  background: var(--bg);
  border-radius: 3px;
  outline: none;
  border: 1px solid var(--border);
  cursor: pointer;
}

.ch-slider::-webkit-slider-thumb {
  -webkit-appearance: none;
  appearance: none;
  width: 18px;
  height: 18px;
  background: var(--accent);
  border-radius: 50%;
  cursor: grab;
  border: 2px solid var(--bg);
  transition: background 0.15s, transform 0.1s;
}

.ch-slider::-webkit-slider-thumb:hover    { background: var(--accent-hi); transform: scale(1.1); }
.ch-slider::-webkit-slider-thumb:active   { cursor: grabbing; transform: scale(1.15); }

.ch-slider::-moz-range-thumb {
  width: 18px;
  height: 18px;
  background: var(--accent);
  border-radius: 50%;
  cursor: grab;
  border: 2px solid var(--bg);
}

.ch-actions {
  display: flex;
  gap: 6px;
}
.ch-actions button { flex: 1; }

/* ===== Footer ===== */
footer {
  text-align: center;
  color: var(--text-dim);
  font-size: 0.75rem;
  padding-top: 16px;
  border-top: 1px solid var(--border);
}

/* ===== Responsive ===== */
@media (max-width: 700px) {
  body { padding: 12px; }
  header { flex-direction: column; align-items: flex-start; }
  .title-block h1 { font-size: 1.25rem; }
  main#channels { grid-template-columns: repeat(2, 1fr); gap: 8px; }
  .channel-card { padding: 10px; gap: 8px; }
  .ch-angle { font-size: 1.3rem; }
}

@media (max-width: 380px) {
  main#channels { grid-template-columns: 1fr; }
}
)CSSRAW";
// === CSS_END ===

// =========================================================================
// HTTP HANDLERS
// =========================================================================

void handleRoot()  { addCors(); server.send_P(200, "text/html",  INDEX_HTML); }
void handleStyle() { addCors(); server.send_P(200, "text/css",   STYLE_CSS); }

void handleStatus() {
  String json = "{\"channels\":[";
  for (int i = 0; i < NUM_CH; i++) {
    json += "{\"ch\":";       json += i;
    json += ",\"angle\":";    json += currentAngles[i];
    json += ",\"connected\":";json += (connected[i] ? "true" : "false");
    json += "}";
    if (i < NUM_CH - 1) json += ",";
  }
  json += "],\"ina_present\":";
  json += (inaOk ? "true" : "false");
  if (inaOk) {
    json += ",\"current_mA\":"; json += String(ina.getCurrent_mA(), 1);
    json += ",\"voltage_V\":";  json += String(ina.getBusVoltage_V(), 2);
  }
  json += "}";
  addCors();
  server.send(200, "application/json", json);
}

void handleMove() {
  int ch, angle;
  if (!intArg("ch", ch) || !intArg("angle", angle)) {
    addCors(); sendJsonErr("missing or non-numeric ch/angle"); return;
  }
  if (ch < 0 || ch >= NUM_CH)   { addCors(); sendJsonErr("ch out of range"); return; }
  if (angle < 0 || angle > 180) { addCors(); sendJsonErr("angle out of range"); return; }

  writeChannel(ch, angle);
  if (!connected[ch]) connected[ch] = true;   // moving implies wired
  addCors(); sendJsonOk();
}

void handleRelease() {
  if (server.hasArg("ch")) {
    int ch;
    if (!intArg("ch", ch) || ch < 0 || ch >= NUM_CH) {
      addCors(); sendJsonErr("ch out of range"); return;
    }
    releaseChannel(ch);
  } else {
    for (int i = 0; i < NUM_CH; i++) releaseChannel(i);
  }
  addCors(); sendJsonOk();
}

void handleHome() {
  for (int i = 0; i < NUM_CH; i++) {
    if (connected[i]) writeChannel(i, DEFAULT_ANG);
  }
  addCors(); sendJsonOk();
}

void handleConnect() {
  int ch, vNum;
  if (!intArg("ch", ch) || !intArg("v", vNum)) {
    addCors(); sendJsonErr("missing or non-numeric ch/v"); return;
  }
  bool v = (vNum != 0);
  if (ch < 0 || ch >= NUM_CH) { addCors(); sendJsonErr("ch out of range"); return; }

  connected[ch] = v;
  if (v) writeChannel(ch, currentAngles[ch]);   // re-engage at last known angle
  else   releaseChannel(ch);
  addCors(); sendJsonOk();
}

void handleNotFound() {
  addCors();
  server.send(404, "application/json", "{\"error\":\"not found\"}");
}

// =========================================================================
// SETUP / LOOP
// =========================================================================

void startWifi() {
  if (USE_AP_MODE) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    delay(200);
    Serial.print("AP started — SSID: \""); Serial.print(AP_SSID);
    Serial.print("\"  PASS: \"");          Serial.print(AP_PASS);
    Serial.println("\"");
    Serial.print("Browse to: http://"); Serial.println(WiFi.softAPIP());
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("Connecting to \""); Serial.print(WIFI_SSID); Serial.print("\"");
    int tries = 0;
    while (WiFi.status() != WL_CONNECTED && tries < 60) {
      delay(500);
      Serial.print(".");
      tries++;
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("✅ Connected. Browse to: http://"); Serial.println(WiFi.localIP());
    } else {
      Serial.println("❌ WiFi connect failed. Falling back to AP mode.");
      WiFi.mode(WIFI_AP);
      WiFi.softAP(AP_SSID, AP_PASS);
      Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Wire.begin(21, 22);

  Serial.println();
  Serial.println("=== ServoWeb (ESP32) ===");

  // PCA9685
  Wire.beginTransmission(PCA_ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("⚠️ PCA9685 not detected at 0x40 — servo commands will silently fail.");
  } else {
    Serial.println("✅ PCA9685 @ 0x40");
  }
  pwm.begin();
  pwm.setPWMFreq(50);

  // INA219 (optional)
  inaOk = ina.begin();
  if (inaOk) {
    ina.setCalibration_32V_2A();
    Serial.println("✅ INA219 @ 0x41");
  } else {
    Serial.println("ℹ️ INA219 not detected (optional)");
  }

  // Initialise tracking arrays + release all channels.
  for (int i = 0; i < NUM_CH; i++) {
    currentAngles[i] = DEFAULT_ANG;
    connected[i]     = false;
    releaseChannel(i);
  }

  // WiFi
  startWifi();

  // Routes
  server.on("/",            HTTP_GET, handleRoot);
  server.on("/style.css",   HTTP_GET, handleStyle);
  server.on("/api/status",  HTTP_GET, handleStatus);
  server.on("/api/move",    HTTP_GET, handleMove);
  server.on("/api/release", HTTP_GET, handleRelease);
  server.on("/api/home",    HTTP_GET, handleHome);
  server.on("/api/connect", HTTP_GET, handleConnect);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("Web server started.");
}

void loop() {
  server.handleClient();
}
