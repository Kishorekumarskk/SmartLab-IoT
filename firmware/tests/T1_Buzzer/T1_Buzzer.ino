// TEST 1 - Buzzer on D2 (the board's blue LED also lights while it beeps).
// Expect, every 5 s:  "pip" (item scanned)  ->  "beeeeep" (all done)  ->  "pi-pi-pi" (wrong tag)
#define BUZZER_PIN 2
#define BUZZER_ACTIVE_LOW false   // silent or beeping non-stop? flip this

void buzzOn()  { pinMode(BUZZER_PIN, OUTPUT); digitalWrite(BUZZER_PIN, BUZZER_ACTIVE_LOW ? LOW : HIGH); }
void buzzOff() {
  if (BUZZER_ACTIVE_LOW) pinMode(BUZZER_PIN, INPUT);
  else { pinMode(BUZZER_PIN, OUTPUT); digitalWrite(BUZZER_PIN, LOW); }
}
void beep(int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) { buzzOn(); delay(onMs); buzzOff(); delay(offMs); }
}

void setup() {
  Serial.begin(115200);
  buzzOff();
}

void loop() {
  Serial.println("1) item scanned  : short beep");   beep(1, 90, 900);
  Serial.println("2) all items done: long beep");    beep(1, 1200, 900);
  Serial.println("3) wrong tag     : 3 fast beeps"); beep(3, 60, 60);
  delay(5000);
}
