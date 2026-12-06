// TEST 0 - Is the board alive? Blinks the blue LED and lists Wi-Fi networks it can see.
// Expect: blue LED blinking + your hotspot name in the Serial Monitor (115200 baud).
#include <WiFi.h>
#define LED_PIN 2   // the small blue LED on the DevKit

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(LED_PIN, OUTPUT);
  Serial.println("\nHello from Team 11's ESP32!");
  Serial.printf("Chip: %s rev %d, %d cores, %d MHz, flash %d MB\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getChipCores(), ESP.getCpuFreqMHz(),
                ESP.getFlashChipSize() / (1024 * 1024));
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  Serial.printf("Wi-Fi networks I can see (2.4 GHz only): %d\n", n);
  for (int i = 0; i < n; i++)
    Serial.printf("  %2d. %-28s signal %d dBm\n", i + 1, WiFi.SSID(i).c_str(), WiFi.RSSI(i));
  Serial.println("Your hotspot not in the list? Set its band to 2.4 GHz.");
}

void loop() {
  digitalWrite(LED_PIN, !digitalRead(LED_PIN));
  delay(500);
}
