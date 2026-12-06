/*
  SmartLabNode_30pin.ino - Smart IoT Lab Asset Node (Team 11)
  BOARD: ESP32 DevKit V1, 30 pins (15 per side) - the board that PASSED ESP32_PowerTest.
  NO-KEYPAD VERSION: parts = ESP32 + RC522 + OLED + buzzer.
  Wiring = SmartLab_Circuit_Diagrams.pdf / SmartLab_Wiring_Manual_Rev4.pdf (W1-W15).

  WIRING (USB pointing down). 8 wires on the 3V3 row, RC522 SCK on the other row (D26):
    D23 -> RC522 MOSI        D22 -> OLED SCL         D21 -> OLED SDA
    D19 -> RC522 MISO        D26 -> RC522 SCK        D5  -> RC522 SDA (chip select)
    D2  -> buzzer +          GND -> GND rail         3V3 -> +3.3 V rail
    +3.3 V rail -> RC522 3.3V, RC522 RST, OLED VCC.  GND rail -> RC522 GND, OLED GND, buzzer -.
    VIN is NOT used. NEVER give the RC522 5 V.

  NEW CARD (not in the database yet):
    tap it -> the node READS WHAT IS INSIDE the card (stored text, e.g. "Kishore Kumar S|BL.EN.U4CSE23232")
           -> OLED shows it + "Tap again = ADD"
    lift and tap again within 8 s -> added as a student (name = text on the card), long beep

  ONE VISIT:
    1. Tap your ID card            -> tiny blip, OLED "HI KISHORE"
    2. Scan each item's NFC tag    -> short beep for each good scan
         item is IN LAB            -> it is BORROWED by you
         item is already with you  -> it is RETURNED
    3. Tap your ID card AGAIN      -> ONE LONG BEEP, visit saved + sent to laptop
       (or wait 30 s with no scan  -> visit ends by itself)

  Wrong tag (unknown / scanned twice / with someone else / limit full)
    -> pi-pi-pi, the reason on the OLED, NOT counted.

  Serial Monitor commands (type help):
    card             tap a card -> UID, type and what is stored inside
    write <text>     tap a card -> store that text in it (e.g. write Kishore Kumar S|BL.EN.U4CSE23232)
    regcard <name>   then tap a card -> saved as a student
    regtag <type>    then tap a tag  -> saved as an item ("<type> #1", "#2", ...)

  BLANK TAGS + WRITING FROM THE DASHBOARD:
    a tag with nothing inside can be added too: tap it, tap again -> "Unnamed tag #1".
    On the dashboard type any text (Instruments -> pencil, or "Write to card") and press Write.
    Within ~2 s the OLED shows "WRITE TO CARD <text> - tap the card now": tap it once ->
    the text is written, read back to check, long beep "WRITTEN". (30 s to tap, else cancelled.)

  NO delay() IN THIS PROGRAM (only a 1 ms breather for Wi-Fi): messages stay on the OLED for a moment, but the reader keeps
  listening the whole time - the next card can be tapped right away. Beeps play in the background.

  Libraries: MFRC522 (GithubCommunity), Adafruit SSD1306 (+GFX, BusIO), PubSubClient, ArduinoJson 7.
  Board: "ESP32 Dev Module".  Serial Monitor: 115200 baud, "Newline".
*/
#include <Wire.h>
#include <ArduinoJson.h>
#include <vector>
#include <esp_system.h>   // esp_reset_reason(): detect brownout restarts
#include "config.h"
#include "hardware.h"
#include "display.h"
#include "nfc.h"
#include "store.h"
#include "net.h"

#define DEFAULT_QUOTA 5   // max items one student may hold (for cards added with regcard)

// ------------------------------------------------------------------ objects
Oled oled;
NfcReader nfc;
Buzzer buzzer(BUZZER_PIN, BUZZER_ACTIVE_LOW);
Store store;
Net net;

uint32_t bootId = 0;
uint32_t txnCounter = 0;
uint32_t lastSync = 0, lastFlush = 0, lastIdleDraw = 0;
uint32_t lastJobPoll = 0;
uint32_t dataVer = 0;        // laptop's "lists changed" number: when it changes, download fresh names
uint32_t holdUntil = 0;      // a message stays on the OLED until this time (then the idle screen comes back)
bool idleShown = false;      // idle screen is on the OLED right now
bool wifiWasUp = false;
bool nfcOk = false;
String consoleLine;

// ------------------------------------------------------------------ forward declarations
void idleScreen();
void tick();
void hold(uint32_t ms);
bool holding();
String waitSecondTap(uint32_t ms);
void session(const CardInfo& c);
void offerAdd(const CardInfo& c);
bool parseStudent(const String& text, String& name, String& reg);
bool isRegNo(const String& tok);
bool addItem(const String& uid, const String& type);
void offerAddItem(const CardInfo& c);
void removeMember(const String& uid);
void removeTag(const String& uid);
void sendDelete(const char* kind, const String& uid);
void printCard(const CardInfo& c);
bool addStudent(const String& uid, const String& name, const String& reg);
void showTagInfo(Tag& t);
void runVisit(const Member& m);
String checkTag(const String& uid, const Member& m, const std::vector<String>& borrowed,
                const std::vector<String>& returned, bool& isBorrow);
void errorScreen(const String& title, const String& l1 = "", const String& l2 = "");
void onWifiChange();
String firstName(const String& full);
bool syncNow();
void flushQueue();
bool sendRecord(const String& line);
void recordTransaction(const Member& m, bool borrow, const std::vector<String>& tags);
void logEvent(const char* type, const String& detail, const String& uid, bool alert);
void publishStock();
void handleConsole();
void runCommand(String cmd);
void reportTag(const CardInfo& c);
void pollWriteJob();
void runWriteJob(JsonDocument& job);
String waitForTap(uint32_t ms);

// ================================================================== SETUP
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== Smart Lab Node (" NODE_ID ") - no keypad version ===");
  Serial.println("Board: ESP32 DevKit V1 (30-pin)  RC522 SS D5 / SCK D26 / MOSI D23 / MISO D19  OLED D21/D22  buzzer D2");
  bootId = esp_random();

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
  buzzer.begin();

  if (!oled.begin()) Serial.println("[OLED] not found - check wiring / address");
  oled.show("SMART LAB NODE", "Starting up...");
  if (!store.begin()) Serial.println("[STORE] LittleFS failed");

  oled.show("SMART LAB NODE", "Starting RFID...");
  nfcOk = nfc.begin();
  nfc.setIdle(tick);          // while waiting for a card: beeps + network keep running
  Serial.println(nfcOk ? "[NFC] RC522 found, version " + nfc.firmware()
                       : String("[NFC] RC522 NOT found"));

  // Power check: was the last restart caused by a voltage drop (brownout)?
  bool brownout = esp_reset_reason() == ESP_RST_BROWNOUT;
  if (brownout) {
    Serial.println("[POWER] last restart was a BROWNOUT (voltage dropped).");
    Serial.println("[POWER] use a short thick USB cable / 5V 2A charger, add 100-470uF across 3V3-GND.");
    Serial.println("[POWER] Wi-Fi starts at LOW power this time.");
    oled.show("POWER DIP", "Weak USB power -", "use short cable", "Wi-Fi: low power");
    delay(1500);
  }
  delay(300);                 // let the RC522 settle before the Wi-Fi radio starts (spreads the current)
  net.begin(brownout);        // Wi-Fi joins in the background; the node works offline until then
  Serial.println("[WIFI] joining " WIFI_SSID " in the background - the node already works from its saved cache");
  lastSync = lastFlush = millis();
  Serial.printf("[STORE] %d members, %d item tags in cache, %d records waiting\n",
                (int)store.members.size(), (int)store.tags.size(), store.queued());
  Serial.println("Type 'help' in the Serial Monitor for commands.");
  buzzer.beep(2, 50, 80);
  idleScreen();
}

// ================================================================== LOOP
void loop() {
  handleConsole();             // Serial commands only here (never in the middle of a visit)
  net.loop(true);              // idle: MQTT may reconnect
  buzzer.update();
  onWifiChange();
  net.keepTrying();
  vTaskDelay(1);               // 1 ms breather so Wi-Fi + system tasks always get CPU time (not felt)

  if (!nfcOk) {   // can't work without the reader: show why, keep accepting commands
    if (millis() - lastIdleDraw > 3000) {
      lastIdleDraw = millis();
      oled.show("RFID NOT FOUND", "Check RC522 wiring", "(SPI + 3.3V),", "then press EN");
    }
    return;
  }

  if (net.wifiUp() && millis() - lastFlush > QUEUE_FLUSH_EVERY_MS) {
    lastFlush = millis();
    flushQueue();
  }
  if (net.wifiUp() && millis() - lastSync > SYNC_EVERY_MS) {
    lastSync = millis();
    syncNow();
  }

  pollWriteJob();                        // dashboard wants text written into a card?

  CardInfo card;
  if (nfc.readCard(card, 0, true)) {     // one quick look; true = also read what is inside the card
    printCard(card);
    session(card);                       // may leave a message on the OLED (hold)
    idleShown = false;
  } else if (!holding() && (!idleShown || millis() - lastIdleDraw > 5000)) {
    idleScreen();                        // back to idle / refresh the status line
  }
}

// Wi-Fi came up (or dropped): send waiting records + download fresh lists right away
void onWifiChange() {
  bool up = net.wifiUp();
  if (up && !wifiWasUp) {
    Serial.println("[WIFI] connected, IP " + WiFi.localIP().toString());
    net.resetBackoff();
    flushQueue();
    syncNow();
    lastSync = lastFlush = millis();
    idleShown = false;
  } else if (!up && wifiWasUp) {
    Serial.println("[WIFI] lost - working offline, records are saved and sent later");
    idleShown = false;
  }
  wifiWasUp = up;
}

// ================================================================== SCREENS + HELPERS
// Things that must keep running while the node waits for a card (no Serial commands here).
void tick() {
  buzzer.update();
  net.loop(false);
  vTaskDelay(1);               // 1 ms breather for Wi-Fi + system tasks
}

void hold(uint32_t ms) { holdUntil = millis() + ms; }
bool holding() { return (int32_t)(millis() - holdUntil) < 0; }

// Wait for the SAME card to be lifted and tapped again (used for "Tap again = ADD").
String waitSecondTap(uint32_t ms) {
  uint32_t start = millis();
  String again;
  while (!again.length() && millis() - start < ms) again = nfc.readUid(50);
  return again;
}

void idleScreen() {
  lastIdleDraw = millis();
  idleShown = true;
  String status = String("WiFi:") + (net.wifiUp() ? "OK" : "--") + " Srv:" +
                  (net.serverOk() ? "OK" : "--") + " Q:" + String(store.queued());
  String stock = "In lab: " + String(store.inLabCount()) + "/" + String(store.tags.size());
  oled.show("SMART LAB", "", "  Tap your ID card", stock, status);
}

// Error message: shown for 1.5 s, but the reader keeps listening (no freeze).
void errorScreen(const String& title, const String& l1, const String& l2) {
  oled.show(title, l1, l2);
  buzzer.error();
  hold(1500);
}

String firstName(const String& full) {
  String f = full;
  int sp = f.indexOf(' ');
  if (sp > 0) f = f.substring(0, sp);
  f.toUpperCase();
  return f;
}

// ================================================================== ONE VISIT
void session(const CardInfo& c) {
  const String& uid = c.uid;
  bool known = store.tag(uid) || store.member(uid);
  if (!c.complete() && !known) {                 // unknown + half-read card: decide NOTHING from it
    errorScreen("HOLD CARD STILL", "Card moved too fast.", "Tap again, hold 1 s");
    return;
  }
  String pName, pReg;
  bool trusted = c.status == "text found";       // full, proper text read from the card
  bool looksStudent = trusted && parseStudent(c.text, pName, pReg);
  bool hasRealName = looksStudent && pName != pReg;

  // 1. An item tag tapped on the idle screen? Just show what it is.
  Tag* tp = store.tag(uid);
  if (tp && looksStudent) {                      // a student card saved as an item by mistake -> fix it
    Serial.println("[FIX] " + uid + " holds a register number -> removing it from the items list");
    removeTag(uid);
    tp = nullptr;
  }
  if (tp) {
    reportTag(c);                                // dashboard shows what is inside the tag right now
    showTagInfo(*tp);
    return;
  }

  // 2. Must be a student ID card.
  Member* mp = store.member(uid);
  if (mp && trusted && !looksStudent) {           // an instrument saved as a student by mistake -> fix it
    Serial.println("[FIX] " + uid + " was saved as a student but holds '" + c.text + "' -> treating it as an item");
    removeMember(uid);
    mp = nullptr;
  }
  if (mp && hasRealName && mp->name != pName) {  // name was saved wrongly before -> correct it (node + server)
    Serial.println("[FIX] name corrected: '" + mp->name + "' -> '" + pName + "'");
    mp->name = pName;
    store.save();
    JsonDocument d;
    d["kind"] = "member";
    d["uid"] = uid;
    d["name"] = pName;
    d["reg"] = pReg;
    d["quota"] = mp->quota;
    String line;
    serializeJson(d, line);
    if (!sendRecord(line)) store.enqueue(line);
  }
  if (!mp && net.wifiUp()) {           // maybe registered on the dashboard just now
    oled.show("CHECKING CARD...", "Asking lab server");
    syncNow();
    mp = store.member(uid);
    tp = store.tag(uid);
    if (tp) {
      showTagInfo(*tp);
      return;
    }
  }
  if (!mp) {
    logEvent("UNKNOWN_CARD", "Card/tag " + uid + " is not registered (inside: " +
             (c.text.length() ? c.text : c.status) + ")", uid, true);
    if (looksStudent) offerAdd(c);                 // reg number + name inside -> student
    else offerAddItem(c);                          // stored name -> that instrument; blank -> "Unnamed tag"
    return;
  }
  Member m = *mp;   // copy: safe even if the cache changes later
  buzzer.hello();
  runVisit(m);
}

void showTagInfo(Tag& t) {
  buzzer.hello();
  Serial.println("[ITEM] " + t.name + " (" + t.type + ") -> " + (t.inLab ? String("IN LAB") : "BORROWED by " + store.nameOf(t.holder)));
  if (t.inLab) oled.show("INSTRUMENT", t.name, "Type: " + t.type, "Status: IN LAB");
  else oled.show("INSTRUMENT", t.name, "Status: BORROWED", "By: " + firstName(store.nameOf(t.holder)));
  hold(2500);
}

// Returns "" when the tag is fine (isBorrow tells which way), otherwise a short reason.
String checkTag(const String& uid, const Member& m, const std::vector<String>& borrowed,
                const std::vector<String>& returned, bool& isBorrow) {
  for (auto& g : borrowed)
    if (g == uid) return "Already scanned";
  for (auto& g : returned)
    if (g == uid) return "Already scanned";
  if (store.member(uid)) return "Other ID card";
  Tag* t = store.tag(uid);
  if (!t) return "Unknown tag";
  if (t->inLab) {                                   // in the lab -> borrow it
    int holding = m.out + (int)borrowed.size() - (int)returned.size();
    if (holding >= m.quota) return "Limit full (" + String(m.quota) + ")";
    isBorrow = true;
    return "";
  }
  if (t->holder == m.uid) {                         // already with me -> return it
    isBorrow = false;
    return "";
  }
  return "With " + firstName(store.nameOf(t->holder));
}

void runVisit(const Member& m) {
  std::vector<String> borrowed, returned;
  String lastLine = "";
  uint32_t lastAct = millis();
  bool redraw = true;
  holdUntil = millis();

  while (true) {
    if (redraw && !holding()) {          // an error message stays 1.5 s, scanning continues meanwhile
      oled.show("HI " + firstName(m.name), "Scan item tags now", lastLine,
                "Taken " + String(borrowed.size()) + "  Back " + String(returned.size()),
                "Tap ID again = DONE");
      redraw = false;
    }
    tick();

    CardInfo c;
    if (nfc.readCard(c, 0, true)) {
      holdUntil = millis();              // a new tap replaces any message at once
      const String& uid = c.uid;
      lastAct = millis();
      if (uid == m.uid) break;                       // same ID card again = finish
      printCard(c);
      if (!c.complete() && !store.tag(uid) && !store.member(uid)) {   // unknown + half-read -> don't guess
        errorScreen("HOLD IT STILL", "Read incomplete.", "Tap again, hold 1 s");
        redraw = true;
        continue;
      }
      String n2, r2;
      if (!store.tag(uid) && !store.member(uid)) {   // never seen before
        if (c.status == "text found" && parseStudent(c.text, n2, r2)) {
          errorScreen("WRONG TAG", "That's an ID card", firstName(n2));
          redraw = true;
          continue;
        }
        if (c.status == "text found") addItem(uid, c.text);   // instrument with a proper stored name -> add now
      }

      bool isBorrow = true;
      String why = checkTag(uid, m, borrowed, returned, isBorrow);
      if (why.length()) {
        if (why == "Unknown tag") logEvent("UNKNOWN_TAG", "Tag " + uid + " is not registered", uid, false);
        errorScreen("WRONG TAG", why, store.tag(uid) ? store.tag(uid)->name : "");
      } else {
        (isBorrow ? borrowed : returned).push_back(uid);
        lastLine = String(isBorrow ? "+ " : "- ") + store.tag(uid)->name;
        buzzer.itemOk();                             // short beep for EVERY good scan
        Serial.printf("[SCAN] %s %s (%s)\n", isBorrow ? "BORROW" : "RETURN", uid.c_str(),
                      store.tag(uid)->name.c_str());
      }
      redraw = true;
    }

    if (millis() - lastAct > SCAN_TIMEOUT_MS) {
      Serial.println("[VISIT] no scan for a while - finishing");
      break;
    }
  }

  if (borrowed.empty() && returned.empty()) {
    oled.show("NOTHING SCANNED", "No changes saved.", "", "Bye " + firstName(m.name));
    buzzer.beep(2, 200, 150);
    hold(2000);
    return;
  }

  if (borrowed.size()) recordTransaction(m, true, borrowed);
  if (returned.size()) recordTransaction(m, false, returned);

  oled.show("ALL DONE  :)", "Borrowed: " + String(borrowed.size()), "Returned: " + String(returned.size()),
            "Saved for " + firstName(m.name), "Thank you!");
  buzzer.done();                                     // ONE LONG BEEP = visit finished
  publishStock();
  hold(2500);                                        // next student can already tap
}

// ================================================================== READ / WRITE WHAT IS INSIDE A TAG
// Every 2 s on the idle screen: ask the laptop (1) did names / stock change on the dashboard?
// -> download fresh lists right away, so the OLED shows new names within ~2 s, and
// (2) is text waiting to be written into a card?
void pollWriteJob() {
  if (!net.wifiUp() || holding() || millis() - lastJobPoll < 2000) return;
  lastJobPoll = millis();
  String body;
  if (net.get("/api/node/job?node=" NODE_ID, body) != 200) return;
  JsonDocument job;
  if (deserializeJson(job, body)) return;
  uint32_t ver = job["ver"].as<uint32_t>();
  if (ver && ver != dataVer && syncNow()) {          // something changed on the laptop
    dataVer = ver;
    Serial.println("[SYNC] dashboard changes received");
    idleShown = false;
  }
  if (!job["id"].is<int>()) return;                  // no text waiting to be written
  runWriteJob(job);
  idleShown = false;
}

// Show the text, wait (max 30 s) for the card, write it, read it back, tell the laptop.
void runWriteJob(JsonDocument& job) {
  String text = job["text"] | "";
  String want = job["uid"] | "";
  String label = job["label"] | "";
  Serial.println("[WRITE] dashboard asks to write \"" + text + "\" into " + (want.length() ? label + " (" + want + ")" : String("the next card")));
  oled.show("WRITE TO CARD", text.substring(0, 21), text.substring(21, 36),
            want.length() ? "Tap: " + label.substring(0, 15) : "Tap any card now", "(30 s)");
  buzzer.beep(2, 60, 80);
  String got;
  String err = nfc.writeWhenTapped(text, want, 30000, got, [&](const String& other) {
    oled.show("WRONG CARD", other, "Tap this one:", label.substring(0, 21), want);
    buzzer.error();
  });
  JsonDocument r;
  r["id"] = job["id"];
  r["ok"] = err.length() == 0;
  r["error"] = err;
  r["uid"] = got;
  String body, resp;
  serializeJson(r, body);
  net.post("/api/node/job", body, resp);
  if (!err.length()) {
    Serial.println("[WRITE] OK: \"" + text + "\" is now inside " + got);
    oled.show("WRITTEN  :)", text.substring(0, 21), text.substring(21, 36), "Card " + got, "checked by read-back");
    buzzer.done();
  } else {
    Serial.println("[WRITE] FAILED: " + err);
    oled.show("WRITE FAILED", err.substring(0, 21), err.substring(21, 42), "Try again from", "the dashboard");
    buzzer.error();
  }
  hold(3000);
}

// Tell the laptop what is inside a tag right now (shown on the dashboard). Not queued when offline.
void reportTag(const CardInfo& c) {
  if (!c.complete()) return;
  JsonDocument d;
  d["kind"] = "tag";
  d["uid"] = c.uid;
  d["text"] = c.text;
  d["status"] = c.status;
  String line;
  serializeJson(d, line);
  sendRecord(line);
}

// ================================================================== NEW CARD -> ADD STUDENT
void printCard(const CardInfo& c) {
  Serial.println("[CARD] UID " + c.uid + " | " + c.type);
  Serial.println("[CARD] inside: " + (c.text.length() ? "\"" + c.text + "\" (" + c.status + ")" : c.status));
}

// Register number = one word, 8-24 characters, at least 4 digits, 2 letters and a dot, no spaces.
// e.g. BL.EN.U4CSE23042 .  "ESP-32" (2 digits) and "SN12345678" (no dot) are NOT register numbers.
bool isRegNo(const String& tok) {
  if (tok.length() < 8 || tok.length() > 24) return false;
  int digits = 0, letters = 0;
  for (size_t i = 0; i < tok.length(); i++) {
    char ch = tok[i];
    if (isDigit(ch)) digits++;
    else if (isAlpha(ch)) letters++;
    else if (ch != '.' && ch != '/' && ch != '_') return false;   // no '-': "REGNO-Name" is split instead
  }
  return digits >= 4 && letters >= 2 && tok.indexOf('.') > 0;   // Amrita style: BL.EN.U4CSE23042
}

// Student card text = register number + name, in any order, any separator:
//   "BL.EN.U4CSE23042 - Pranav Achudha S"   "Kishore Kumar S|BL.EN.U4CSE23232"   "BL.EN.U4CSE23049-Jishwanth"
// Any card with a register number is a student card. No name on it -> the reg no is used as the name.
bool parseStudent(const String& text, String& name, String& reg) {
  name = "";
  reg = "";
  String t = text;
  t.replace("|", " ");
  t.replace(",", " ");
  t.replace(";", " ");
  t.replace(":", " ");
  t.replace(" - ", " ");
  t.trim();
  String rest;
  int i = 0;
  while (i < (int)t.length()) {
    int sp = t.indexOf(' ', i);
    if (sp < 0) sp = t.length();
    String tok = t.substring(i, sp);
    if (tok.length() && !reg.length() && !isRegNo(tok)) {   // reg no + name glued: "BL.EN.U4CSE23049-Jishwanth"
      int a = tok.indexOf('-'), z = tok.lastIndexOf('-');
      if (a > 0 && isRegNo(tok.substring(0, a))) {
        reg = tok.substring(0, a);
        tok = tok.substring(a + 1);
      } else if (z > 0 && z < (int)tok.length() - 1 && isRegNo(tok.substring(z + 1))) {   // "Jishwanth-BL.EN..."
        reg = tok.substring(z + 1);
        tok = tok.substring(0, z);
      }
    }
    if (tok.length()) {
      if (!reg.length() && isRegNo(tok)) reg = tok;
      else if (tok != "-") rest += (rest.length() ? " " : "") + tok;
    }
    i = sp + 1;
  }
  int letters = 0;
  for (size_t k = 0; k < rest.length(); k++) letters += isAlpha(rest[k]) ? 1 : 0;
  if (!reg.length()) {          // no register number -> not a student card
    name = "";
    return false;
  }
  name = (letters >= 2 ? rest : reg).substring(0, 24);   // only a reg no on the card -> use it as the name
  return true;
}

void sendDelete(const char* kind, const String& uid) {
  JsonDocument d;
  d["kind"] = kind;
  d["uid"] = uid;
  String line;
  serializeJson(d, line);
  if (!sendRecord(line)) store.enqueue(line);
}

void removeMember(const String& uid) {
  for (size_t i = 0; i < store.members.size(); i++)
    if (store.members[i].uid == uid) {
      store.members.erase(store.members.begin() + i);
      break;
    }
  store.save();
  sendDelete("delmember", uid);
}

void removeTag(const String& uid) {
  for (size_t i = 0; i < store.tags.size(); i++)
    if (store.tags[i].uid == uid) {
      store.tags.erase(store.tags.begin() + i);
      break;
    }
  store.save();
  sendDelete("delitem", uid);
}

// Save a new instrument on the node AND (if reachable) in the laptop database.
bool addItem(const String& uid, const String& typeText) {
  if (store.member(uid) || store.tag(uid)) return false;
  String type = typeText;
  type.trim();
  type = type.substring(0, 17);
  int n = 1;                                   // next number after the highest "<type> #N"
  for (auto& t : store.tags)
    if (t.type == type) {
      int k = t.name.substring(t.name.lastIndexOf('#') + 1).toInt();
      if (k >= n) n = k + 1;
    }
  Tag x;
  x.uid = uid;
  x.type = type;
  x.name = type + " #" + String(n);
  x.inLab = true;
  store.tags.push_back(x);
  store.save();
  JsonDocument d;
  d["uid"] = uid;
  d["type"] = x.type;
  d["name"] = x.name;
  d["kind"] = "item";
  String body;
  serializeJson(d, body);
  bool sent = sendRecord(body);
  if (!sent) store.enqueue(body);
  Serial.printf("[ADD] instrument %s UID %s -> node: saved, server: %s\n", x.name.c_str(), uid.c_str(),
                sent ? "saved" : "queued (sent when Wi-Fi is back)");
  return true;
}

// Unknown instrument tapped on the idle screen: show what it is, tap again to add it to stock.
void offerAddItem(const CardInfo& c) {
  bool named = c.status == "text found" && c.text.length();
  String type = named ? c.text.substring(0, 17) : String("Unnamed tag");
  if (named) oled.show("NEW INSTRUMENT", type, "Not in the list yet", "", "Tap again = ADD");
  else oled.show("NEW TAG (no name)", "Inside: " + c.status, "Add it, then name it", "on the dashboard", "Tap again = ADD");
  buzzer.beep(2, 60, 80);
  Serial.println("[NEW] instrument '" + type + "' not in the list. Lift and tap again within 8 s to add it.");
  String again = waitSecondTap(8000);
  if (again != c.uid) {
    errorScreen("NOT ADDED", again.length() ? "Different card." : "No second tap.", "Nothing changed.");
    return;
  }
  if (addItem(c.uid, type)) {
    reportTag(c);
    oled.show("ITEM ADDED  :)", store.tag(c.uid)->name, "Status: IN LAB", named ? "" : "Name it on dashboard");
    buzzer.done();
    hold(2500);
  }
}

void offerAdd(const CardInfo& c) {
  String name, reg;
  parseStudent(c.text, name, reg);

  String inside = c.text.length() ? c.text : ("(" + c.status + ")");
  oled.show("NEW STUDENT CARD", name.substring(0, 21), reg.substring(0, 21), "", "Tap again = ADD");
  buzzer.beep(2, 60, 80);
  Serial.println("[NEW] student not in database: " + name + " (" + reg + "). Lift and tap again within 8 s to add.");

  String again = waitSecondTap(8000);
  if (again != c.uid) {
    errorScreen("NOT ADDED", again.length() ? "Different card." : "No second tap.", "Nothing changed.");
    return;
  }
  if (addStudent(c.uid, name, reg)) {
    oled.show("ADDED  :)", name, reg, "", "Tap again to start");
    buzzer.done();
    hold(2500);
  }
}

// Save a new student on the node AND (if reachable) in the laptop database.
bool addStudent(const String& uid, const String& name, const String& reg) {
  if (store.member(uid) || store.tag(uid)) {
    Serial.println("  this UID is already registered");
    return false;
  }
  Member x;
  x.uid = uid;
  x.name = name;
  x.quota = DEFAULT_QUOTA;
  store.members.push_back(x);
  store.save();
  JsonDocument d;
  d["uid"] = uid;
  d["name"] = name;
  d["reg"] = reg;
  d["quota"] = DEFAULT_QUOTA;
  d["kind"] = "member";
  String body;
  serializeJson(d, body);
  bool sent = sendRecord(body);
  if (!sent) store.enqueue(body);   // offline -> sent later, BEFORE the next sync
  Serial.printf("[ADD] student %s (%s) UID %s -> node: saved, server: %s\n", name.c_str(), reg.c_str(),
                uid.c_str(), sent ? "saved" : "queued (sent when Wi-Fi is back)");
  return true;
}

// ================================================================== RECORDS + NETWORK
void recordTransaction(const Member& m, bool borrow, const std::vector<String>& tags) {
  store.applyLocal(m.uid, tags, borrow);
  JsonDocument d;
  d["kind"] = "txn";
  d["node"] = NODE_ID;
  d["local_id"] = String(bootId, HEX) + "-" + String(++txnCounter);
  d["uid"] = m.uid;
  d["name"] = m.name;                       // names travel with the visit: the laptop saves anything
  d["type"] = borrow ? "BORROW" : "RETURN"; // it doesn't know yet, so the dashboard never shows bare codes
  d["wanted"] = (int)tags.size();
  JsonArray a = d["tags"].to<JsonArray>();
  JsonArray info = d["items"].to<JsonArray>();
  for (auto& u : tags) {
    a.add(u);
    Tag* t = store.tag(u);
    if (!t) continue;
    JsonObject o = info.add<JsonObject>();
    o["uid"] = u;
    o["name"] = t->name;
    o["type"] = t->type;
  }
  d["status"] = "OK";
  d["boot"] = bootId;
  d["t_ms"] = millis();
  String line;
  serializeJson(d, line);
  Serial.println("[TXN] " + line);
  if (!sendRecord(line)) store.enqueue(line);   // offline? keep it for later
}

void logEvent(const char* type, const String& detail, const String& uid, bool alert) {
  Serial.printf("[EVENT] %s %s\n", type, detail.c_str());
  JsonDocument d;
  d["kind"] = "event";
  d["node"] = NODE_ID;
  d["type"] = type;
  d["detail"] = detail;
  d["uid"] = uid;
  d["boot"] = bootId;
  d["t_ms"] = millis();
  String line;
  serializeJson(d, line);
  if (alert) {
    JsonDocument a;
    a["node"] = NODE_ID;
    a["type"] = type;
    a["detail"] = detail;
    a["card_uid"] = uid;
    String payload;
    serializeJson(a, payload);
    net.publish(TOPIC_ALERTS, payload);
  }
  if (!sendRecord(line)) store.enqueue(line);
}

// POST one saved record. true = delivered (or rejected for good), false = try later.
bool sendRecord(const String& line) {
  JsonDocument d;
  if (deserializeJson(d, line)) return true;   // broken line: drop it
  uint32_t boot = d["boot"].as<uint32_t>();   // NOT "| 0": that converts to int and breaks big numbers
  uint32_t tms = d["t_ms"].as<uint32_t>();
  d["age_s"] = (boot == bootId) ? (long)((millis() - tms) / 1000) : -1;
  String body, resp;
  serializeJson(d, body);
  bool isTxn = d["kind"] == "txn";
  const char* path = isTxn ? "/api/node/transaction"
                   : d["kind"] == "member" ? "/api/members"
                   : d["kind"] == "item"   ? "/api/items"
                   : d["kind"] == "delmember" ? "/api/members/delete"
                   : d["kind"] == "delitem"   ? "/api/items/delete"
                   : d["kind"] == "tag"       ? "/api/node/tag" : "/api/node/event";
  int code = net.post(path, body, resp);
  if (code == 200 && isTxn) {
    JsonDocument r;
    if (!deserializeJson(r, resp)) store.updateFromServer(r);
  }
  if (code >= 400 && code < 500) Serial.printf("[NET] server rejected record (%d): %s\n", code, resp.c_str());
  return code > 0 && code < 500;
}

void flushQueue() {
  int n = store.flush(sendRecord);
  if (n > 0) Serial.printf("[QUEUE] sent %d saved record(s)\n", n);
}

bool syncNow() {
  if (store.queued() > 0) flushQueue();
  if (store.queued() > 0) {           // something still not delivered: keep the local lists for now
    Serial.println("[SYNC] skipped - records still waiting to be sent");
    return false;
  }
  String body;
  int code = net.get("/api/node/sync?node=" NODE_ID, body);
  if (code != 200) {
    Serial.printf("[SYNC] failed (%d)\n", code);
    return false;
  }
  JsonDocument d;
  if (deserializeJson(d, body) || !store.fromJson(d)) {
    Serial.println("[SYNC] bad data from server");
    return false;
  }
  store.save();
  lastSync = millis();
  Serial.printf("[SYNC] %d members, %d item tags\n", (int)store.members.size(), (int)store.tags.size());
  return true;
}

// Live stock per item type -> MQTT
void publishStock() {
  JsonDocument d;
  d["node"] = NODE_ID;
  JsonObject s = d["stock"].to<JsonObject>();
  for (auto& t : store.tags) {
    JsonObject o = s[t.type].is<JsonObject>() ? s[t.type].as<JsonObject>() : s[t.type].to<JsonObject>();
    o["total"] = (o["total"] | 0) + 1;
    o["in_lab"] = (o["in_lab"] | 0) + (t.inLab ? 1 : 0);
  }
  String payload;
  serializeJson(d, payload);
  net.publish(TOPIC_STOCK, payload);
}

// ================================================================== SERIAL CONSOLE
void handleConsole() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      consoleLine.trim();
      if (consoleLine.length()) runCommand(consoleLine);
      consoleLine = "";
    } else if (consoleLine.length() < 60) {
      consoleLine += c;
    }
  }
}

String waitForTap(uint32_t ms) {
  String uid;
  uint32_t start = millis();
  while (!uid.length() && millis() - start < ms) uid = nfc.readUid(500);
  return uid;
}

void runCommand(String line) {
  Serial.println("> " + line);
  String cmd = line, arg;
  int sp = line.indexOf(' ');
  if (sp > 0) {
    cmd = line.substring(0, sp);
    arg = line.substring(sp + 1);
    arg.trim();
  }
  cmd.toLowerCase();

  if (cmd == "help") {
    Serial.println("  status          Wi-Fi, server, MQTT, cache, queue, RFID");
    Serial.println("  card            tap a card/tag within 10 s -> UID, type, what is inside");
    Serial.println("  write <text>    tap a card within 10 s -> store <text> inside it");
    Serial.println("                  e.g.  write Kishore Kumar S|BL.EN.U4CSE23232");
    Serial.println("  regcard <name>  tap a card within 10 s -> save it as a student");
    Serial.println("  regtag <type>   tap a tag within 10 s  -> save it as an item");
    Serial.println("  tags            list every item tag");
    Serial.println("  members         list every student card");
    Serial.println("  sync            send waiting records + download fresh lists");
    Serial.println("  beep            play the project sounds");
    Serial.println("  forget          tap a card/tag -> delete it (node + laptop)");
    Serial.println("  clearlocal      wipe the node's saved students/items/queue (start fresh)");
  } else if (cmd == "status") {
    Serial.printf("  Wi-Fi: %s  IP: %s\n", net.wifiUp() ? "connected" : net.reason(), WiFi.localIP().toString().c_str());
    Serial.printf("  Hotspot: %s  signal: %d dBm\n", WIFI_SSID, net.wifiUp() ? (int)WiFi.RSSI() : 0);
    Serial.printf("  Server: %s  MQTT: %s\n", net.serverOk() ? "OK" : "not reached", net.mqttUp() ? "OK" : "not connected");
    Serial.printf("  Cache: %d members, %d tags (%d in lab).  Waiting records: %d\n",
                  (int)store.members.size(), (int)store.tags.size(), store.inLabCount(), store.queued());
    Serial.printf("  RFID: %s\n", nfcOk ? nfc.firmware().c_str() : "NOT found");
  } else if (cmd == "card") {
    Serial.println("  tap a card or tag...");
    CardInfo c;
    if (!nfc.readCard(c, 10000, true)) { Serial.println("  nothing tapped"); return; }
    printCard(c);
    String uid = c.uid;
    if (Member* m = store.member(uid)) Serial.println("  -> ID card of " + m->name);
    else if (Tag* t = store.tag(uid)) Serial.println("  -> item tag: " + t->name + (t->inLab ? " (in lab)" : " (borrowed)"));
    else Serial.println("  -> NOT registered (use regcard / regtag, or the dashboard)");
  } else if (cmd == "write") {
    if (!arg.length()) { Serial.println("  use: write Kishore Kumar S|BL.EN.U4CSE23232   (max 36 letters)"); return; }
    oled.show("WRITE TO CARD", arg.substring(0, 21), arg.substring(21, 36), "Hold card on reader");
    Serial.println("  hold the card on the reader...");
    String err = nfc.writeText(arg, 10000);
    if (err.length()) { Serial.println("  FAILED: " + err); buzzer.error(); }
    else {
      Serial.println("  written. Lift it and type 'card' to read it back.");
      buzzer.itemOk();
    }
    hold(800);
  } else if (cmd == "regcard" || cmd == "regtag") {
    if (!arg.length()) { Serial.println("  use: regcard Kishore Kumar S   or   regtag Arduino Uno"); return; }
    oled.show(cmd == "regcard" ? "ADD STUDENT CARD" : "ADD ITEM TAG", arg, "", "Tap it now...");
    Serial.println("  tap it on the reader...");
    String uid = waitForTap(10000);
    if (!uid.length()) { Serial.println("  nothing tapped"); idleScreen(); return; }
    if (store.member(uid) || store.tag(uid)) { Serial.println("  this UID is already registered"); idleScreen(); return; }
    if (cmd == "regcard") {
      String name, reg;
      if (!parseStudent(arg, name, reg)) { Serial.println("  need register number + name, e.g. regcard BL.EN.U4CSE23042 - Pranav Achudha S"); idleScreen(); return; }
      addStudent(uid, name, reg);
    } else {
      addItem(uid, arg);
    }
    store.save();
    buzzer.itemOk();
    idleScreen();
  } else if (cmd == "tags") {
    for (auto& t : store.tags)
      Serial.printf("  %-16s %-21s %s\n", t.uid.c_str(), t.name.c_str(),
                    t.inLab ? "IN LAB" : ("OUT -> " + store.nameOf(t.holder)).c_str());
    if (store.tags.empty()) Serial.println("  no tags yet");
  } else if (cmd == "members") {
    for (auto& m : store.members)
      Serial.printf("  %-16s %-24s holds %d / %d\n", m.uid.c_str(), m.name.c_str(), m.out, m.quota);
    if (store.members.empty()) Serial.println("  no members yet");
  } else if (cmd == "sync") {
    net.resetBackoff();
    flushQueue();
    Serial.println(syncNow() ? "  synced" : "  sync failed (server running? same Wi-Fi?)");
  } else if (cmd == "forget") {
    Serial.println("  tap the card or tag to delete (node + laptop database)...");
    String uid = waitForTap(10000);
    if (!uid.length()) { Serial.println("  nothing tapped"); return; }
    if (store.member(uid)) { removeMember(uid); Serial.println("  student card deleted"); }
    else if (store.tag(uid)) { removeTag(uid); Serial.println("  item deleted"); }
    else Serial.println("  not registered anyway");
    idleScreen();
  } else if (cmd == "clearlocal") {
    store.members.clear();
    store.tags.clear();
    store.save();
    LittleFS.remove("/queue.jsonl");
    Serial.println("  node memory cleared (students, items, waiting records). The laptop database is untouched.");
    idleScreen();
  } else if (cmd == "beep") {
    Serial.println("  playing: item scanned, all done, wrong tag");   // one after another, in the background
    buzzer.beep(1, BEEP_ITEM_MS);
    uint32_t t0 = millis();
    while (millis() - t0 < 700) tick();
    buzzer.done();
    while (buzzer.busy()) tick();
    t0 = millis();
    while (millis() - t0 < 400) tick();
    buzzer.error();
  } else {
    Serial.println("  unknown command - type help");
  }
}
