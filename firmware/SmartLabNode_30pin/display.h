// display.h - 0.96" 128x64 OLED (SSD1306) on the I2C bus.
// Layout: white title bar + up to 4 lines of text (21 characters each).
#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"

class Oled {
 public:
  bool begin() {
    ok_ = dev_.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS);
    if (ok_) {
      dev_.setTextSize(1);
      dev_.setTextWrap(false);
      dev_.clearDisplay();
      dev_.display();
    }
    return ok_;
  }
  bool ok() const { return ok_; }

  void show(const String& title, const String& l1 = "", const String& l2 = "",
            const String& l3 = "", const String& l4 = "") {
    Serial.printf("[OLED] %s | %s | %s | %s | %s\n", title.c_str(), l1.c_str(), l2.c_str(),
                  l3.c_str(), l4.c_str());
    if (!ok_) return;
    dev_.clearDisplay();
    dev_.fillRect(0, 0, 128, 11, SSD1306_WHITE);
    dev_.setTextColor(SSD1306_BLACK);
    dev_.setCursor(2, 2);
    dev_.print(title.substring(0, 21));
    dev_.setTextColor(SSD1306_WHITE);
    const String* lines[4] = {&l1, &l2, &l3, &l4};
    for (int i = 0; i < 4; i++) {
      dev_.setCursor(0, 15 + i * 12);
      dev_.print(lines[i]->substring(0, 21));
    }
    dev_.display();
  }

 private:
  Adafruit_SSD1306 dev_{128, 64, &Wire, -1};
  bool ok_ = false;
};
