// TEST 4 - RC522 RFID reader (SPI). Tap your ID card AND the item tags; each UID prints.
// Wiring: SDA->D5  SCK->D26  MOSI->D23  MISO->D19  IRQ->nothing  GND->GND  RST->3.3V  3.3V->3.3V
// Tip: write each UID on paper next to the item name - you need them for the dashboard.
#include <SPI.h>
#include <MFRC522.h>

#define SS_PIN 5
#define BUZZER_PIN 2
MFRC522 rfid(SS_PIN, MFRC522::UNUSED_PIN);
int count = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  SPI.begin(26, 19, 23, SS_PIN);   // SCK, MISO, MOSI, SS
  rfid.PCD_Init();
  delay(10);
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  if (v == 0x00 || v == 0xFF) {
    Serial.println("RC522 not found. Check: 3.3V (NOT 5V), GND, and the 4 SPI wires (D5 D26 D23 D19).");
    Serial.println("Also check the 8 header pins are SOLDERED (just pushing them in does not work).");
    while (true) delay(1000);
  }
  Serial.printf("RC522 found! Version 0x%02X - tap a card or tag...\n", v);
  rfid.PCD_SetAntennaGain(MFRC522::RxGain_max);
}

void loop() {
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    delay(50);
    return;
  }
  Serial.printf("#%d  UID = ", ++count);
  for (byte i = 0; i < rfid.uid.size; i++) Serial.printf("%02X", rfid.uid.uidByte[i]);
  Serial.printf("   (%s)\n", rfid.PICC_GetTypeName(rfid.PICC_GetType(rfid.uid.sak)));
  digitalWrite(BUZZER_PIN, HIGH); delay(90); digitalWrite(BUZZER_PIN, LOW);   // "pip"
  rfid.PICC_HaltA();
  delay(800);
}
