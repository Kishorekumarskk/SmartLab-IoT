// TEST 2 - I2C scan + OLED. SDA = D21, SCL = D22.
// Expect in Serial Monitor: a device at 0x3C (OLED). OLED shows text + countdown.
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#define OLED_ADDR 0x3C

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(21, 22);
  Serial.println("Scanning I2C bus...");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  found device at 0x%02X %s\n", a,
                    a == 0x3C || a == 0x3D ? "<- OLED" : "");
      found++;
    }
  }
  Serial.printf("%d device(s) found\n", found);

  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED not found at 0x3C. Try 0x3D, or check wires.");
    return;
  }
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.fillRect(0, 0, 128, 11, SSD1306_WHITE);
  oled.setTextColor(SSD1306_BLACK);
  oled.setCursor(2, 2);
  oled.print("TEAM 11  OLED TEST");
  oled.setTextColor(SSD1306_WHITE);
  const char* lines[] = {"Hello SK!", "Line 2 works", "Line 3 works", "Line 4 works"};
  for (int i = 0; i < 4; i++) { oled.setCursor(0, 15 + i * 12); oled.print(lines[i]); }
  oled.display();
  delay(3000);
  for (int i = 10; i >= 0; i--) {
    oled.clearDisplay();
    oled.setTextSize(3);
    oled.setCursor(48, 20);
    oled.print(i);
    oled.display();
    delay(500);
  }
  oled.setTextSize(1);
  oled.clearDisplay();
  oled.setCursor(0, 0);
  oled.print("OLED OK");
  oled.display();
  Serial.println("If you saw everything, the OLED works.");
}

void loop() {}
