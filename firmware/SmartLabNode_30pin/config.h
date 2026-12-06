// config.h - ALL settings for the Smart Lab node live here.
// If something behaves "the opposite way" (buzzer silent / always on), change it HERE.
#pragma once
#include <Arduino.h>

// ------------------------------------------------------------------
// 1. WI-FI + LAB SERVER   (change these before uploading!)
// ------------------------------------------------------------------
#define WIFI_SSID      "SmartLab-Hotspot"   // laptop hotspot name (2.4 GHz)
#define WIFI_PASS      "CHANGE_ME"          // hotspot password: set your own before uploading
#define SERVER_HOST    "192.168.137.1"      // laptop IP (Windows Mobile Hotspot is always this)
#define SERVER_PORT    5000                 // Flask server port
#define MQTT_HOST      "192.168.137.1"      // Mosquitto broker (same laptop)
#define MQTT_PORT      1883
#define NODE_ID        "lab-node-01"
#define TOPIC_STOCK    "smartlab/inventory/stock"
#define TOPIC_ALERTS   "smartlab/inventory/alerts"

// ------------------------------------------------------------------
// 2. PINS  for the ESP32 DevKit V1, 30-pin board (GPIO number = the number after "D")
//    8 wires sit on the 3V3 row: D23 D22 TX0 RX0 D21 D19 D18 D5 TX2 RX2 D4 D2 D15 GND 3V3
//    RC522 SCK moved to D26 on the OTHER row: VIN GND D13 D12 D14 D27 D26 D25 D33 D32 D35 D34 VN VP EN
//    (D18 is no longer used)
//    (TX0, RX0, TX2, RX2, D4, D15 and the whole other side are NOT used)
// ------------------------------------------------------------------
#define I2C_SDA_PIN     21   // D21  -> OLED SDA
#define I2C_SCL_PIN     22   // D22  -> OLED SCL

// RC522 RFID reader (SPI). Its RST pin goes to the 3.3V rail (no GPIO needed).
// The SAME reader reads the student ID card AND the small tags stuck on each item.
#define RC522_SS_PIN    5    // D5   -> RC522 "SDA" pin (SPI chip select)
#define RC522_SCK_PIN   26   // D26  -> RC522 SCK   (moved from D18)
#define RC522_MOSI_PIN  23   // D23  -> RC522 MOSI
#define RC522_MISO_PIN  19   // D19  -> RC522 MISO

#define BUZZER_PIN      2    // D2  (the board's blue LED also lights while it beeps)

// ------------------------------------------------------------------
// 3. MODULE BEHAVIOUR
// ------------------------------------------------------------------
#define BUZZER_ACTIVE_LOW  false   // 3-pin buzzer boards are often active-LOW -> true
#define OLED_I2C_ADDRESS   0x3C    // some screens are 0x3D

// Wi-Fi transmit power. This board passed the full-power test, so 15 dBm (good range, smaller
// current bursts than full 19.5 dBm). Weak signal far from the hotspot -> WIFI_POWER_19_5dBm.
// Restarts with "Brownout detector was triggered" -> WIFI_POWER_11dBm.
#define WIFI_TX_POWER      WIFI_POWER_15dBm

// ------------------------------------------------------------------
// 4. BEEPS (milliseconds)
// ------------------------------------------------------------------
#define BEEP_ITEM_MS     90       // short beep: one item tag scanned OK
#define BEEP_DONE_MS     1200     // long beep: all items scanned, visit complete
#define BEEP_ERROR_MS    60       // 3 very fast beeps = wrong / unknown tag

// ------------------------------------------------------------------
// 5. TIMINGS (milliseconds)
// ------------------------------------------------------------------
#define SCAN_TIMEOUT_MS      30000UL    // visit ends by itself if nothing is scanned for this long
#define SYNC_EVERY_MS        300000UL   // re-download members/tags every 5 minutes
#define QUEUE_FLUSH_EVERY_MS 15000UL    // try sending saved offline records every 15 s
