# Servo Motors — Arduino Uno & ESP32 Servo Toolbox

A collection of small, self-contained Arduino sketches for testing, calibrating and
controlling hobby servos (SG90, MG996R and similar) — from a single servo on an Uno
pin up to 32 servos on chained PCA9685 boards, with optional current-sensing
auto-detection (INA219), lead-through teaching (ADS1115 + potentiometers) and a
WiFi web dashboard for the ESP32. Every sketch is interactive over the Serial
Monitor at **115200 baud** (line ending: *Newline*), and every sketch lives in its
own folder so it opens and compiles directly in the Arduino IDE.

## Sketches

| Sketch | Board | Description |
|---|---|---|
| `Arduino uno 3/Simple_Code` | Arduino Uno | Minimal one-servo tester: `a` = 0°, `d` = 180°, `r` = 90° |
| `Arduino uno 3/Servo_Manual_testing` | Arduino Uno | Type any angle 0–180 to move a servo on pin 7 |
| `Arduino uno 3/Servo_Manual_testing_dynamic_pins` | Arduino Uno | Pick the servo pin at runtime (`pin 13`), then type angles |
| `Arduino uno 3/Servo_PCA9685_Manual_testing_dynamic_pins` | Arduino Uno | Drive any PCA9685 channel: `ch 3`, then type angles |
| `ESP/Servo_pins_test_sg90` | ESP32 | Automated boot-time sweep of up to 6 servos on direct GPIOs |
| `ESP/Servo_pins_Manual_controller_sg90` | ESP32 | Attach a servo to any safe GPIO at runtime (`p13`) and jog it |
| `ESP/Servo_PCA9685_Manual_testing_dynamic_pins_sg90` | ESP32 | PCA9685 channel tester tuned for SG90 micro servos |
| `ESP/Servo_PCA9685_Manual_testing_dynamic_pins_mg996r` | ESP32 | PCA9685 channel tester tuned for MG996R high-torque servos |
| `ESP/PCA9685_All_Channels_Healthcheck` | ESP32 | Bring-up diagnostic: sequential sweep, wave test, I2C scan |
| `ESP/PCA9685_Dual_Board_Chain` | ESP32 | 32 servos on two chained PCA9685 boards (0x40 + 0x41) |
| `ESP/PCA9685_Detect_Connected` | ESP32 | Interactive wiggle scan to map which channels have servos; persists to NVS |
| `ESP/PCA9685_AutoDetect_INA219` | ESP32 | Fully automatic servo detection by current draw (INA219) |
| `ESP/PCA9685_Calibration_Wizard` | ESP32 | Find true per-channel min/max pulse values; dump paste-ready C arrays |
| `ESP/PCA9685_PerChannel_Config` | ESP32 | Per-channel pulse calibration, angle limits and direction inversion |
| `ESP/PCA9685_Smooth_Motion` | ESP32 | Non-blocking speed-controlled interpolation (deg/s) on all 16 channels |
| `ESP/PCA9685_MultiChannel_Pose_Controller` | ESP32 | Named full-body poses (`pose home`, `pose wave`, …) |
| `ESP/PCA9685_Pose_Recorder_Playback` | ESP32 | Jog, record and replay pose sequences; persists to NVS |
| `ESP/PCA9685_TeachByHand_ADS1115` | ESP32 | Lead-through teaching: move the arm by hand, record, replay |
| `ESP/ServoWeb` | ESP32 | WiFi web dashboard + JSON API + Python CLI for 16 PCA9685 channels |

## Hardware

- Arduino Uno (for the `Arduino uno 3/` sketches) or an ESP32 dev board (for `ESP/`)
- SG90 micro servos and/or MG996R high-torque servos
- PCA9685 16-channel PWM driver board (two boards for `PCA9685_Dual_Board_Chain`*)
- Optional: INA219 current sensor breakout (`PCA9685_AutoDetect_INA219`, `ServoWeb`)
- Optional: ADS1115 16-bit ADC breakout(s) + 10 kΩ potentiometers (`PCA9685_TeachByHand_ADS1115`)
- External 5–6 V servo supply (2 A+ for MG996R). **Never** power servos from the
  board's 5 V/3V3 pin.

\* `ESP/PCA9685_Dual_Board_Chain` drives 32 servos across two boards (0x40 + 0x41).

### Parts

<table>
  <tr>
    <td align="center" valign="top" width="33%"><img src="docs/components/esp32.jpg" width="250" alt="ESP32 dev board"><br><b>ESP32 dev board</b><br>All <code>ESP/</code> sketches</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/arduino_uno.jpg" width="250" alt="Arduino Uno R3"><br><b>Arduino Uno</b><br>All <code>Arduino uno 3/</code> sketches</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/pca9685.jpg" width="250" alt="Adafruit 16-channel PCA9685 servo driver"><br><b>PCA9685 board</b><br>16 servo channels over I2C</td>
  </tr>
  <tr>
    <td align="center" valign="top" width="33%"><img src="docs/components/sg90.jpg" width="250" alt="Tower Pro SG90 micro servo"><br><b>SG90 servo</b><br>Micro servo</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/servo_standard.jpg" width="250" alt="Standard-size servo (SERV-05-ST)"><br><b>Standard-size servo</b><br>Same size class as the MG996R</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/battery_holder.jpg" width="250" alt="AA battery holder"><br><b>Battery holder</b><br>Separate servo supply for small servos. For the MG996R use 5–6 V with 2 A or more</td>
  </tr>
  <tr>
    <td align="center" valign="top" width="33%"><img src="docs/components/ina219.jpg" width="250" alt="Adafruit INA219 current sensor"><br><b>INA219</b><br>Measures the servo current (<code>PCA9685_AutoDetect_INA219</code>, <code>ServoWeb</code>)</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/ads1115.jpg" width="250" alt="ADS1115 breakout board"><br><b>ADS1115</b><br>Reads the joint potentiometers (<code>PCA9685_TeachByHand_ADS1115</code>)</td>
    <td align="center" valign="top" width="33%"><img src="docs/components/potentiometer.jpg" width="250" alt="10k potentiometer"><br><b>10 kΩ potentiometer</b><br>One per joint for teaching by hand</td>
  </tr>
</table>

The photos show the type of part, not this exact build. Credits: [docs/CREDITS.md](docs/CREDITS.md).

## Wiring

Pin assignments below are taken directly from the sketch constants.

### Arduino Uno

| Signal | Uno pin | Used by |
|---|---|---|
| Servo signal | 7 | `Simple_Code`, `Servo_Manual_testing` |
| Servo signal (selectable) | 2–13, A0–A5 (14–19) | `Servo_Manual_testing_dynamic_pins` |
| PCA9685 SDA | A4 | `Servo_PCA9685_Manual_testing_dynamic_pins` |
| PCA9685 SCL | A5 | `Servo_PCA9685_Manual_testing_dynamic_pins` |

**Wiring picture**

![Single servo on Arduino Uno](docs/wiring_uno_direct.png)

**Schematic**

![Single servo on Arduino Uno, schematic](docs/schematic_uno_direct.svg)

### ESP32

| Signal | ESP32 GPIO | Used by |
|---|---|---|
| I2C SDA (PCA9685 / INA219 / ADS1115) | 21 | all `PCA9685_*` sketches, `ServoWeb` |
| I2C SCL (PCA9685 / INA219 / ADS1115) | 22 | all `PCA9685_*` sketches, `ServoWeb` |
| Direct servo signals (sweep test) | 13, 18, 14, 27, 26, 25 | `Servo_pins_test_sg90` |
| Direct servo signal (selectable) | 4, 13, 14, 16–19, 21–23, 25–27, 32, 33 | `Servo_pins_Manual_controller_sg90` |

#### Servos directly on GPIOs

**Wiring picture**

![Direct-GPIO servos on ESP32](docs/wiring_esp32_direct.png)

**Schematic**

![Direct-GPIO servos on ESP32, schematic](docs/schematic_esp32_direct.svg)

#### Servos on a PCA9685 board

**Wiring picture**

![PCA9685 to ESP32 standard wiring](docs/wiring_esp32_pca9685.png)

**Schematic**

![PCA9685 to ESP32 standard wiring, schematic](docs/schematic_esp32_pca9685.svg)

### I2C addresses

| Device | Address | Notes |
|---|---|---|
| PCA9685 (board 0) | 0x40 | default, all address jumpers open |
| PCA9685 (board 1) | 0x41 | solder the A0 jumper (`PCA9685_Dual_Board_Chain`) |
| INA219 | 0x41 | solder the A0 jumper; wired in series with the PCA9685 V+ supply |
| ADS1115 | 0x48–0x4B | ADDR pin → GND / VDD / SDA / SCL |

Servo power goes to the PCA9685 **V+ screw terminal** from the external supply.
All grounds (board, PCA9685 logic, sensors, servo supply) must be common.

#### Two PCA9685 boards

**Wiring picture**

![Dual PCA9685 chain](docs/wiring_dual_chain.png)

**Schematic**

![Dual PCA9685 chain, schematic](docs/schematic_dual_chain.svg)

#### INA219 current sensing

**Wiring picture**

![PCA9685 with INA219 current sensing](docs/wiring_ina219.png)

**Schematic**

![PCA9685 with INA219 current sensing, schematic](docs/schematic_ina219.svg)

#### Teaching by hand with ADS1115 boards

**Wiring picture**

![Joint potentiometers on two ADS1115 boards](docs/wiring_teach_ads1115.png)

**Schematic**

![Joint potentiometers on two ADS1115 boards, schematic](docs/schematic_teach_ads1115.svg)

### Servo pulse range

All PCA9685 sketches use a safe SG90/MG996R pulse range of **≈500–2400 µs**,
expressed in PCA9685 ticks at 50 Hz (`ticks = µs × 4096 / 20000`):
`SERVO_MIN = 102`, `SERVO_MAX = 491`. If your servo does not quite reach 0°/180°,
run `PCA9685_Calibration_Wizard` and paste its output into your sketch rather than
guessing larger numbers — over-driving a servo past its mechanical stop strips
gears and overheats the motor.

## Required libraries

Install from the Arduino IDE Library Manager using these exact names:

| Library Manager name | Needed by |
|---|---|
| **Adafruit PWM Servo Driver Library** | all `PCA9685_*` sketches, `ServoWeb` |
| **Adafruit INA219** | `PCA9685_AutoDetect_INA219`, `ServoWeb` |
| **Adafruit ADS1X15** | `PCA9685_TeachByHand_ADS1115` |
| **ESP32Servo** | `Servo_pins_test_sg90`, `Servo_pins_Manual_controller_sg90` |

`Servo` (Uno sketches) is bundled with the Arduino IDE. `Wire`, `WiFi`,
`WebServer` and `Preferences` are built into the ESP32 Arduino core.
The Adafruit libraries pull in **Adafruit BusIO** automatically.

## Usage

Open the Serial Monitor at **115200 baud** with line ending set to **Newline**.

| Sketch | Commands |
|---|---|
| `Simple_Code` | `a` (0°), `d` (180°), `r` (90°) |
| `Servo_Manual_testing` | `<angle 0–180>` |
| `Servo_Manual_testing_dynamic_pins` | `pin <2–19>`, `<angle>` |
| `Servo_PCA9685_Manual_testing_dynamic_pins` (+ sg90/mg996r variants) | `ch <0–15>`, `<angle>` |
| `Servo_pins_test_sg90` | none — sweeps automatically at boot |
| `Servo_pins_Manual_controller_sg90` | `pXX` (attach GPIO), `a`, `d`, `r`, `<angle>` |
| `PCA9685_All_Channels_Healthcheck` | `seq`, `wave`, `ch <n>`, `park`, `release`, `scan` (any key within 3 s of boot skips the auto-sweep) |
| `PCA9685_Detect_Connected` | `scan`, `mark <list>`, `unmark <list>`, `wiggle <ch>`, `wiggleall`, `set <ch> <ang>`, `home`, `release`, `show`, `save`, `load`, `help` |
| `PCA9685_AutoDetect_INA219` | all of the above plus `auto`, `setthresh <mA>`, `current` |
| `PCA9685_Calibration_Wizard` | `ch <n>`, `+`/`-`, `++`/`--`, `p <0–4095>`, `setmin`, `setmax`, `min`, `max`, `save`, `load`, `dump`, `help` |
| `PCA9685_PerChannel_Config` | `set <ch> <ang>`, `config`, `show`, `help` (edit `cfg[]` in the sketch) |
| `PCA9685_Smooth_Motion` | `move <ch> <ang> [deg/s]`, `stop <ch>`, `stopall`, `home`, `show`, `help` |
| `PCA9685_MultiChannel_Pose_Controller` | `pose <name>`, `set <ch> <ang>`, `list`, `show`, `help` |
| `PCA9685_Pose_Recorder_Playback` | `set <ch> <ang>`, `rec [delayMs]`, `play`, `list`, `clear`, `save`, `load`, `show`, `help` |
| `PCA9685_TeachByHand_ADS1115` | `teach`, `hold`, `cal <j> <angle>`, `calshow`, `calsave`, `calload`, `rec [delayMs]`, `play [rampMs]`, `list`, `clear`, `save`, `load`, `status`, `help` |
| `PCA9685_Dual_Board_Chain` | `set <0–31> <ang>`, `park`, `show`, `scan`, `help` |

## ServoWeb (web dashboard)

`ESP/ServoWeb/` contains the firmware, the dashboard UI source and a Python CLI.

**Network** — by default the ESP32 starts its own WiFi access point:

- SSID: `ServoWeb`
- Password: `servo1234` — **change this default before using the project anywhere
  that matters** (edit `AP_PASS` in `ServoWeb.ino`; WPA2 requires ≥ 8 chars)
- Dashboard: `http://192.168.4.1`

To join your home WiFi instead, set `USE_AP_MODE = false` and fill in
`WIFI_SSID` / `WIFI_PASS` (they ship as `YOUR_SSID` / `YOUR_PASS` placeholders).
The assigned IP is printed on the Serial Monitor; if the connection fails the
sketch falls back to AP mode.

**Web UI** — 16 channel cards with sliders, per-channel home/release, master
Home All / Release All / poses, and live INA219 current/voltage if the sensor is
present.

**JSON API**

```
GET /api/status             → all channels + INA219 readings
GET /api/move?ch=N&angle=A  → move channel N to angle A (0–180)
GET /api/release?ch=N       → release channel N (omit ch = release all)
GET /api/home               → all connected channels to 90°
GET /api/connect?ch=N&v=1   → mark channel connected (v=0 to unmark)
```

**servo_cli.py** — Python 3.7+, standard library only:

```
python3 servo_cli.py status                  # table of all channels
python3 servo_cli.py move 3 135              # ch3 → 135°
python3 servo_cli.py release [ch]            # release one or all
python3 servo_cli.py home
python3 servo_cli.py connect 5 / disconnect 5
python3 servo_cli.py pose home|zero|max
python3 servo_cli.py watch [interval_s]      # live status display
python3 servo_cli.py sweep 3 0 180 30 --dwell 0.2
python3 servo_cli.py --host 192.168.1.42 status   # if on your home WiFi
```

**Editing the dashboard** — `index.html` and `style.css` are the editable source
of the UI. The firmware serves copies embedded as PROGMEM strings in
`ServoWeb.ino`; after editing the HTML/CSS run

```
python3 servo_cli.py update-assets
```

to re-inject them into the sketch, then re-upload to the ESP32.

## Photos

Wiring pictures, schematics and part photos are in `docs/`. Photos of the real build go in `docs/photos/`.

<!-- Drop photos of your build into docs/photos/ and uncomment:
![Assembled build](docs/photos/build.jpg)
-->

## Troubleshooting

- **Servo jitters or the board resets** — servos are powered from the
  microcontroller. Use a separate 5–6 V supply into the PCA9685 V+ terminal and
  make sure all grounds are common.
- **Servo buzzes at 0° or 180°** — the pulse range is too wide for your unit.
  Calibrate with `PCA9685_Calibration_Wizard` and reduce `SERVO_MIN` /
  increase-toward-center `SERVO_MAX` accordingly.
- **"PCA9685 not found at 0x40"** — check SDA/SCL wiring (ESP32: 21/22, Uno:
  A4/A5), 3V3/5 V on VCC, and run the `scan` command in
  `PCA9685_All_Channels_Healthcheck` to see what is actually on the bus.
- **Nothing happens when typing commands** — Serial Monitor must be at 115200
  baud with line ending set to *Newline*.
- **MG996R moves weakly or the supply sags** — budget ~1 A stall per MG996R;
  a 5 V/2 A supply handles one or two, not six.
- **ESP32 direct-GPIO servo doesn't move** — use only the safe GPIOs listed in
  the wiring table; input-only pins (34–39) and flash pins (6–11) cannot drive
  servos, and strapping pins (0, 2, 5, 12, 15) can prevent booting.

---

Built by **Kassam Dakhlalah** - Robotics & AI Developer, Dubai UAE. 
Portfolio: **[kassam-dakhlalah.com](https://kassam-dakhlalah.com)** | [CV](https://kassam-dakhlalah.com/assets/Kassam-Dakhlalah-CV.pdf)
