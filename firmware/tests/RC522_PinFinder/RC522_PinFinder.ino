/*
  RC522_PinFinder - SmartLab test sketch
  Finds which ESP32 pins your RC522 is REALLY connected to.

  How to use:
    1. Upload this sketch (same board settings as SmartLabNode).
    2. Open Serial Monitor at 115200 baud.
    3. Press EN on the ESP32. Wait 10-30 seconds.
    4. It prints the 4 pins it found, OR tells you it found nothing.

  It does NOT write anything to the reader. It only asks the chip for its
  version number (register 0x37). A real RC522 answers 0x91 / 0x92,
  clones answer 0x88 / 0xB2 / 0x12 / 0x18 etc. No answer = 0x00 or 0xFF.
*/

#include <Arduino.h>

// Pins to try. 21/22 are the OLED and 2 is the buzzer, so they are left out.
// 6-11 are used by the ESP32's own flash chip and must never be touched.
const uint8_t OUT_PINS[] = {4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 23, 25, 26, 27, 32, 33};
// MISO is input only, so it may also be one of the input-only pins.
const uint8_t IN_PINS[]  = {4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 23, 25, 26, 27, 32, 33, 34, 35, 36, 39};
const int N_OUT = sizeof(OUT_PINS);
const int N_IN  = sizeof(IN_PINS);

void releaseAll() {
  for (int i = 0; i < N_OUT; i++) pinMode(OUT_PINS[i], INPUT_PULLUP);
  for (int i = 0; i < N_IN; i++)  if (IN_PINS[i] >= 34) pinMode(IN_PINS[i], INPUT);
}

// Slow bit-banged SPI, mode 0, MSB first. Slow on purpose = works even with long wires.
uint8_t xfer(uint8_t sck, uint8_t mosi, uint8_t miso, uint8_t out) {
  uint8_t in = 0;
  for (int b = 7; b >= 0; b--) {
    digitalWrite(mosi, (out >> b) & 1);
    delayMicroseconds(3);
    digitalWrite(sck, HIGH);
    delayMicroseconds(3);
    in = (in << 1) | (digitalRead(miso) & 1);
    digitalWrite(sck, LOW);
  }
  return in;
}

uint8_t readVersion(uint8_t ss, uint8_t sck, uint8_t mosi, uint8_t miso) {
  pinMode(ss, OUTPUT);   digitalWrite(ss, HIGH);
  pinMode(sck, OUTPUT);  digitalWrite(sck, LOW);
  pinMode(mosi, OUTPUT); digitalWrite(mosi, LOW);
  // GPIO 34-39 have no internal pull-up (asking for one floods the log with errors)
  pinMode(miso, miso >= 34 ? INPUT : INPUT_PULLUP);
  delayMicroseconds(20);
  digitalWrite(ss, LOW);
  delayMicroseconds(5);
  xfer(sck, mosi, miso, (0x37 << 1) | 0x80);   // "read VersionReg"
  uint8_t v = xfer(sck, mosi, miso, 0x00);
  digitalWrite(ss, HIGH);
  return v;
}

bool looksReal(uint8_t v) { return v != 0x00 && v != 0xFF; }

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("==== RC522 PIN FINDER ====");
  releaseAll();
  delay(100);   // pull-ups also lift RST if it was wired to a GPIO by mistake

  // Quick test of the pins the SmartLab code expects first.
  uint8_t v = readVersion(5, 26, 23, 19);
  releaseAll();
  Serial.printf("Expected pins (SS=5 SCK=26 MOSI=23 MISO=19): version = 0x%02X\n", v);
  if (looksReal(v)) {
    Serial.println("RC522 answers on the expected pins! Wiring is fine.");
    Serial.println("If SmartLabNode still says NOT FOUND, re-heat the joints: the contact is loose.");
    return;
  }

  Serial.println("No answer on the expected pins. Searching every combination...");
  int found = 0;
  uint32_t t0 = millis();
  for (int a = 0; a < N_OUT; a++)            // SS
    for (int b = 0; b < N_OUT; b++) {        // SCK
      if (b == a) continue;
      for (int c = 0; c < N_OUT; c++) {      // MOSI
        if (c == a || c == b) continue;
        for (int d = 0; d < N_IN; d++) {     // MISO
          uint8_t ss = OUT_PINS[a], sck = OUT_PINS[b], mosi = OUT_PINS[c], miso = IN_PINS[d];
          if (miso == ss || miso == sck || miso == mosi) continue;
          uint8_t v1 = readVersion(ss, sck, mosi, miso);
          releaseAll();
          if (!looksReal(v1)) continue;
          // Ask 3 more times: a floating pin gives random values, a real chip gives the same one
          bool same = true;
          for (int k = 0; k < 3 && same; k++) {
            if (readVersion(ss, sck, mosi, miso) != v1) same = false;
            releaseAll();
          }
          if (!same) continue;
          found++;
          Serial.println();
          Serial.printf(">>> FOUND RC522 (version 0x%02X)\n", v1);
          Serial.printf("    RC522 SDA  -> GPIO %d\n", ss);
          Serial.printf("    RC522 SCK  -> GPIO %d\n", sck);
          Serial.printf("    RC522 MOSI -> GPIO %d\n", mosi);
          Serial.printf("    RC522 MISO -> GPIO %d\n", miso);
          Serial.println("    Put these 4 numbers in config.h (RC522_SS/SCK/MOSI/MISO_PIN).");
          if (found >= 3) goto done;
        }
      }
      yield();
    }
done:
  Serial.printf("\nSearch took %lu s.\n", (millis() - t0) / 1000);
  if (found == 0) {
    Serial.println("NOTHING FOUND on any pins.");
    Serial.println("So this is NOT a code problem. Check with a multimeter:");
    Serial.println("  - RC522 3.3V pin to GND = about 3.3 V?");
    Serial.println("  - RC522 GND really joined to ESP32 GND?");
    Serial.println("  - RC522 RST joined to 3.3V (not floating, not GND)?");
    Serial.println("  - header pins soldered ON the RC522 board itself?");
    Serial.println("  - no solder blob joining two neighbour pins?");
  } else if (found > 1) {
    Serial.println("More than one match: use the FIRST one, and check two of those wires may be touching.");
  }
}

void loop() {}