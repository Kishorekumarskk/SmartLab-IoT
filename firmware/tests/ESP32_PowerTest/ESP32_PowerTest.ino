/*
  ESP32_PowerTest - SmartLab power test (separate sketch, does NOT touch SmartLabNode)

  What it does, step by step:
    Stage 1  CPU only, Wi-Fi OFF              (smallest current)
    Stage 2  RC522 check on pins 5/26/23/19   (says "not connected" if the ESP32 is alone)
    Stage 3  Wi-Fi radio ON at  8.5 dBm + scan
    Stage 4  Wi-Fi scan at     11   dBm
    Stage 5  Wi-Fi scan at     15   dBm
    Stage 6  Wi-Fi scan at     19.5 dBm       (full power = biggest current bursts)
    Stage 7  Join the hotspot at 11 dBm and stay connected for 30 s

  If the power is too weak, the ESP32 resets in the middle of a stage.
  The sketch REMEMBERS which stage it was in, and after the restart it prints:
     ">>> LAST RUN CRASHED IN STAGE x"   -> that stage needs more current than your power gives.

  How to use:
    1. Upload (hold BOOT at "Connecting...").
    2. Serial Monitor 115200, press EN once.
    3. Wait about 1 minute. Read the RESULT at the end (or the crash message after a restart).
    Test it twice: ESP32 ALONE (out of the perfboard), then ESP32 ON the perfboard.

  No extra libraries needed. Board: "ESP32 Dev Module".
*/

#include <WiFi.h>
#include <esp_system.h>

// ---- your hotspot (only used in stage 7) ----
#define TEST_SSID "SmartLab-Hotspot"
#define TEST_PASS "smartlab123"

// ---- RC522 pins (same as SmartLabNode) ----
const uint8_t RC_SS = 5, RC_SCK = 26, RC_MOSI = 23, RC_MISO = 19;
const uint8_t LED_PIN = 2;   // blue LED on the ESP32 (on the perfboard this is also the buzzer)

// Survives a reset (not a power-off): remembers the stage we were in.
RTC_NOINIT_ATTR uint32_t savedMagic;
RTC_NOINIT_ATTR uint32_t savedStage;
const uint32_t MAGIC = 0x5A17AB01;

const char* STAGE_NAMES[] = {
  "", "CPU only, Wi-Fi OFF", "RC522 check", "Wi-Fi scan 8.5 dBm", "Wi-Fi scan 11 dBm",
  "Wi-Fi scan 15 dBm", "Wi-Fi scan 19.5 dBm (full power)", "Join hotspot + stay 30 s", "ALL DONE"
};

const char* resetText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "power on (USB plugged in)";
    case ESP_RST_EXT:      return "EN button";
    case ESP_RST_SW:       return "software restart";
    case ESP_RST_PANIC:    return "CRASH in the program";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog (program froze)";
    case ESP_RST_BROWNOUT: return "BROWNOUT (voltage dropped too low)";
    default:               return "other";
  }
}

void stage(uint32_t s) {
  savedMagic = MAGIC;
  savedStage = s;
  Serial.printf("\n[STAGE %u] %s ...\n", (unsigned)s, STAGE_NAMES[s]);
  Serial.flush();                       // make sure the line is out before a possible reset
  for (uint32_t i = 0; i < s && s < 8; i++) {   // blink the stage number
    digitalWrite(LED_PIN, HIGH); delay(80);
    digitalWrite(LED_PIN, LOW);  delay(120);
  }
}

void ok(const char* extra = "") {
  Serial.printf("[STAGE %u] OK %s\n", (unsigned)savedStage, extra);
  Serial.flush();
}

// ---------- RC522: ask its version number (slow bit-banged SPI) ----------
uint8_t rcXfer(uint8_t out) {
  uint8_t in = 0;
  for (int b = 7; b >= 0; b--) {
    digitalWrite(RC_MOSI, (out >> b) & 1);
    delayMicroseconds(3);
    digitalWrite(RC_SCK, HIGH);
    delayMicroseconds(3);
    in = (in << 1) | (digitalRead(RC_MISO) & 1);
    digitalWrite(RC_SCK, LOW);
  }
  return in;
}

uint8_t rcVersion() {
  pinMode(RC_SS, OUTPUT);   digitalWrite(RC_SS, HIGH);
  pinMode(RC_SCK, OUTPUT);  digitalWrite(RC_SCK, LOW);
  pinMode(RC_MOSI, OUTPUT); digitalWrite(RC_MOSI, LOW);
  pinMode(RC_MISO, INPUT_PULLUP);
  delay(5);
  digitalWrite(RC_SS, LOW);
  delayMicroseconds(5);
  rcXfer((0x37 << 1) | 0x80);
  uint8_t v = rcXfer(0x00);
  digitalWrite(RC_SS, HIGH);
  return v;
}

// ---------- Wi-Fi scan at one power level ----------
void scanAt(wifi_power_t p) {
  WiFi.setTxPower(p);
  uint32_t t0 = millis();
  int n = WiFi.scanNetworks();
  bool seen = false;
  for (int i = 0; i < n; i++)
    if (WiFi.SSID(i) == TEST_SSID) seen = true;
  char msg[96];
  snprintf(msg, sizeof msg, "(%d networks in %lu ms, %s %s)", n, (unsigned long)(millis() - t0),
           TEST_SSID, seen ? "SEEN" : "not seen");
  WiFi.scanDelete();
  ok(msg);
  delay(1000);
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  Serial.begin(115200);
  delay(1500);

  esp_reset_reason_t why = esp_reset_reason();
  Serial.println("\n\n========== ESP32 POWER TEST ==========");
  Serial.printf("This start was caused by: %s\n", resetText(why));

  if (savedMagic == MAGIC && savedStage >= 1 && savedStage <= 7 && why != ESP_RST_POWERON) {
    Serial.println();
    Serial.printf(">>> LAST RUN CRASHED IN STAGE %u: %s\n", (unsigned)savedStage, STAGE_NAMES[savedStage]);
    if (why == ESP_RST_BROWNOUT) {
      Serial.println(">>> Reason: BROWNOUT -> your power supply can't give enough current for that stage.");
      if (savedStage <= 2) Serial.println(">>> Fails even WITHOUT Wi-Fi -> likely a SHORT on the board. Unplug and check 3V3-GND!");
      else Serial.println(">>> Fails at Wi-Fi -> use a short thick cable / 5V 2A charger / 100-470uF capacitor 3V3-GND.");
    }
    Serial.println(">>> Fix that, then press EN to test again.");
    savedMagic = 0;                      // show the message once, then stop here
    Serial.println("\n(test stopped - press EN to run it again)");
    return;
  }
  savedMagic = 0;

  // Stage 1: nothing but the CPU
  stage(1);
  WiFi.mode(WIFI_OFF);
  delay(3000);
  ok();

  // Stage 2: RC522
  stage(2);
  uint8_t v = rcVersion();
  if (v == 0x00 || v == 0xFF) ok("(RC522 NOT connected / not answering - normal if the ESP32 is alone)");
  else {
    char m[48];
    snprintf(m, sizeof m, "(RC522 found, version 0x%02X)", v);
    ok(m);
  }
  delay(500);

  // Stages 3-6: Wi-Fi radio, rising power
  WiFi.persistent(false);
  stage(3); WiFi.mode(WIFI_STA); delay(200); scanAt(WIFI_POWER_8_5dBm);
  stage(4); scanAt(WIFI_POWER_11dBm);
  stage(5); scanAt(WIFI_POWER_15dBm);
  stage(6); scanAt(WIFI_POWER_19_5dBm);

  // Stage 7: join the hotspot and hold the connection
  stage(7);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.begin(TEST_SSID, TEST_PASS);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  if (WiFi.status() != WL_CONNECTED) {
    ok("(hotspot not joined - is it ON? Power test still PASSED up to here)");
  } else {
    Serial.printf("  connected, IP %s, signal %d dBm - holding 30 s...\n",
                  WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
    for (int i = 0; i < 30; i++) {
      delay(1000);
      if (WiFi.status() != WL_CONNECTED) { Serial.println("  connection dropped!"); break; }
    }
    ok("(stayed connected)");
  }

  stage(8);
  savedMagic = 0;
  Serial.println("\n========== RESULT ==========");
  Serial.println("ALL STAGES PASSED - this power supply is strong enough.");
  Serial.println("If SmartLabNode still resets on the perfboard, test again WITH the perfboard attached.");
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last > 10000) {
    last = millis();
    Serial.printf("[ALIVE] %lu s, Wi-Fi %s\n", millis() / 1000,
                  WiFi.status() == WL_CONNECTED ? "connected" : "off/not connected");
  }
}
