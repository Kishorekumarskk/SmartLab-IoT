# SmartLab: Smart IoT Lab Asset Management System

One NFC tap to borrow or return lab equipment. A student taps their college ID card, taps each item's tag, and taps the ID card again. SmartLab records exactly **who has which unit**, keeps working when Wi-Fi drops, and shows the whole lab live on a web dashboard.

Course project for **23CSE365 Internet of Things**, Team 11, Amrita School of Computing, Amrita Vishwa Vidyapeetham, Bengaluru.

| Team member | Register no. |
| --- | --- |
| Pranav Achudha S | BL.EN.U4CSE23042 |
| Kishore Kumar S | BL.EN.U4CSE23232 |
| Sahith Yeluguri | BL.EN.U4CSE23066 |
| Jishwanth Sai Satwik | BL.EN.U4CSE23049 |

![Architecture](docs/images/fig_architecture.png)

## Features

- **One tag per unit.** Twelve identical ESP32 boards can each be traced to the student who has them.
- **No modes.** The reader node decides borrow or return from each unit's current state.
- **Offline-first.** Every visit is saved to the ESP32's flash (LittleFS) and sent when the server is reachable again; duplicates are ignored.
- **Runs on the lab's own network.** Flask + SQLite on a laptop that also runs the Wi-Fi hotspot. No cloud, no internet needed.
- **Dashboard.** Overview, Live Desk, Inventory, Students, History, Insights, Reader & Cards (write text onto cards), Alerts, Guide and Settings. Refreshes every 2.5 s.
- **Clear feedback.** 0.96" OLED messages and five buzzer sounds (tick, short, long, two medium, three fast).

![Dashboard overview](docs/images/fig_dash_overview.jpg)

## Hardware

| Part | Job |
| --- | --- |
| ESP32 DevKit V1 (30-pin) | Runs the firmware, Wi-Fi |
| RC522 NFC reader, 13.56 MHz | Reads ID cards and tags (SPI) |
| 0.96" OLED, SSD1306 | Shows each step (I2C, 0x3C) |
| Active buzzer | Beeps for OK, done and error |
| 9 × 15 cm perfboard | Holds and joins the parts |

### Wiring (Rev 5)

| ESP32 | Part |
| --- | --- |
| D5 | RC522 SDA (chip select) |
| D26 | RC522 SCK (D18 is not used) |
| D23 | RC522 MOSI |
| D19 | RC522 MISO |
| D21 / D22 | OLED SDA / SCL |
| D2 | Buzzer + |
| 3V3 | +3.3 V rail: RC522 3.3V, RC522 RST, OLED VCC |
| GND | GND rail: RC522, OLED, buzzer − |

VIN is not used. **Never give the RC522 5 V.** RC522 IRQ is not connected. Full diagrams: [`docs/SmartLab_Circuit_Diagrams_Rev5_D26.pdf`](docs/SmartLab_Circuit_Diagrams_Rev5_D26.pdf).

![Perfboard layout](docs/images/fig_board_layout.png)

## Repository layout

```
firmware/SmartLabNode_30pin/   reader node (Arduino sketch)
firmware/tests/                one small sketch per part: T0_Hello, T1_Buzzer, T2_OLED,
                               T4_RFID, RC522_PinFinder, ESP32_PowerTest
server/                        Flask + SQLite server and the web dashboard
enclosure/                     3D-printed box: STL files, generator script, dimensioned drawing
docs/                          project report (PDF + LaTeX), circuit diagrams, images
```

## Setup

### 1. Laptop (once)

1. Turn on the Windows Mobile Hotspot, 2.4 GHz, named `SmartLab-Hotspot`.
2. Double-click `server/setup_and_start.bat`. It installs Flask the first time, creates the database and starts the server.
3. Open the dashboard at <http://localhost:5000> and keep the console window open.

### 2. Reader node

1. Open `firmware/SmartLabNode_30pin/config.h` and set `WIFI_SSID` and `WIFI_PASS` to your hotspot's name and password.
2. In Arduino IDE open `SmartLabNode_30pin.ino`.
3. Install libraries: MFRC522 (GithubCommunity), Adafruit SSD1306 (+ GFX, BusIO), PubSubClient, ArduinoJson 7.
4. Tools → Board → **ESP32 Dev Module**. Upload (hold **BOOT** when "Connecting…" appears).
5. Serial Monitor at 115200. You should see `[NFC] RC522 found` and `[WIFI] connected`. The OLED shows `Tap your ID card` and `WiFi:OK Srv:OK`.

### 3. A visit

Tap ID card → tap each item (in lab = borrow, with you = return) → tap ID card again, or wait 30 s → long beep: saved and sent.

Student cards hold `<register no> - <name>`, written from the dashboard (Reader & Cards → Write to card) or the Serial Monitor (`write BL.EN.U4CSE23232 - Kishore Kumar S`).

## Troubleshooting

| Symptom | Fix |
| --- | --- |
| `RFID NOT FOUND` | Check the 4 SPI wires and RST to 3.3 V; run `tests/RC522_PinFinder` |
| `Brownout detector was triggered` / restarts | Short, thick USB cable; run `tests/ESP32_PowerTest` |
| Upload: `Wrong boot mode` | Hold BOOT during "Connecting…", close the Serial Monitor |
| OLED dark | Run `tests/T2_OLED` (address 0x3C or 0x3D, SDA/SCL swapped?) |
| `WiFi:--` on the OLED | Hotspot on? 2.4 GHz? Name and password match `config.h`? |
| `write failed (block 4)` | Tag formatted elsewhere; the firmware retries with key B |

## Enclosure

`enclosure/stl/SmartLab_Box_Base_and_Lid.stl` prints both parts together (bed ≥ 235 × 235 mm); separate base and lid files (tight / normal / loose fit) and fit-test pieces are alongside. Closed size 170.8 × 110.8 × 53.8 mm, PLA, 0.2 mm layers. Dimensioned drawing: [`enclosure/SmartLab_Box_Drawing.pdf`](enclosure/SmartLab_Box_Drawing.pdf). The box is generated by `enclosure/scripts/make_box.py` (Python, manifold3d, trimesh).

## Report

Full project report in Amrita format: [`docs/SmartLab_IoT_Report_Amrita.pdf`](docs/SmartLab_IoT_Report_Amrita.pdf) (LaTeX source in `docs/SmartLab_IoT_Report_LaTeX.zip`).

## Credits

Fonts: IBM Plex, SIL Open Font License 1.1. Libraries: MFRC522, Adafruit SSD1306/GFX, ArduinoJson, PubSubClient, Flask.
