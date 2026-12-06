// nfc.h - RC522 (MFRC522) reader over SPI.
// Reads the card's UID AND tries to read what is stored INSIDE the card:
//   * NTAG / Ultralight stickers: memory pages 4..43 (no password needed)
//   * MIFARE Classic 1K cards   : sectors 1-2, tried with the 3 common factory keys
// If the card holds an NDEF text/URI (what phones write with "NFC Tools"), we decode it.
// Otherwise we show any readable letters, or say "empty" / "locked".
#pragma once
#include <SPI.h>
#include <MFRC522.h>
#include <functional>
#include <vector>
#include "config.h"

struct CardInfo {
  String uid;      // "04A1B2C3"
  String type;     // "MIFARE 1KB", "MIFARE Ultralight or Ultralight C", ...
  String text;     // what we found inside ("" = nothing readable)
  String status;   // "text found" / "raw letters" / "empty" / "locked" / "incomplete" / "not read"
  bool complete() const { return status != "incomplete"; }
};

class NfcReader {
 public:
  bool begin() {
    SPI.begin(RC522_SCK_PIN, RC522_MISO_PIN, RC522_MOSI_PIN, RC522_SS_PIN);
    rc_.PCD_Init();          // includes the chip's own ~50 ms start-up wait (needed, not a program delay)
    byte v = rc_.PCD_ReadRegister(MFRC522::VersionReg);
    if (v == 0x00 || v == 0xFF) return false;   // no answer = wiring problem
    firmware_ = "0x" + String(v, HEX);          // 0x91 / 0x92 = genuine, 0x88 / 0xB2 = clone (fine)
    rc_.PCD_SetAntennaGain(MFRC522::RxGain_max);
    return true;
  }
  String firmware() const { return firmware_; }

  // Function called while waiting for a card (beeps + network keep running). No delay() anywhere.
  void setIdle(std::function<void()> f) { idle_ = f; }


  // Fast: UID only. "" if nothing within timeout. A card is reported once until it leaves the field.
  // timeoutMs = 0 -> just one quick look, returns at once.
  String readUid(uint16_t timeoutMs = 0) {
    CardInfo c;
    return readCard(c, timeoutMs, false) ? c.uid : "";
  }

  // Full read: UID + type + (if deep) what is stored inside.
  bool readCard(CardInfo& c, uint16_t timeoutMs, bool deep) {
    uint32_t start = millis();
    do {
      bool due = millis() - lastPoll_ >= 15;           // ask the reader at most every 15 ms
      if (due) lastPoll_ = millis();
      if (due && rc_.PICC_IsNewCardPresent() && rc_.PICC_ReadCardSerial()) {
        c = CardInfo();
        c.uid = uidHex();
        MFRC522::PICC_Type t = rc_.PICC_GetType(rc_.uid.sak);
        c.type = String(rc_.PICC_GetTypeName(t));
        c.status = "not read";
        if (deep) readContent(c, t);
        rc_.PICC_HaltA();
        rc_.PCD_StopCrypto1();
        return true;
      }
      if (idle_) idle_();
    } while (millis() - start < timeoutMs);
    return false;
  }

  // Write a short text (NDEF text record) onto a card or sticker. Returns "" on success, else the reason.
  String writeText(const String& text, uint16_t timeoutMs) {
    uint32_t start = millis();
    while (!(rc_.PICC_IsNewCardPresent() && rc_.PICC_ReadCardSerial())) {
      if (millis() - start > timeoutMs) return "no card tapped";
      if (idle_) idle_();
    }
    MFRC522::PICC_Type t = rc_.PICC_GetType(rc_.uid.sak);
    String err = writeSelected(text, t);
    rc_.PICC_HaltA();
    rc_.PCD_StopCrypto1();
    return err;
  }

  // DIRECT WRITE: wait for a card, write <text> into it, read it back to check.
  // expectUid set -> only that card is written; another card calls onWrong(uid) and is ignored.
  // Returns "" on success, else the reason. gotUid = the card that was written.
  String writeWhenTapped(const String& text, const String& expectUid, uint32_t timeoutMs, String& gotUid,
                         std::function<void(const String&)> onWrong) {
    uint32_t start = millis();
    gotUid = "";
    while (millis() - start < timeoutMs) {
      bool due = millis() - lastPoll_ >= 15;
      if (due) lastPoll_ = millis();
      if (due && rc_.PICC_IsNewCardPresent() && rc_.PICC_ReadCardSerial()) {
        String uid = uidHex();
        if (expectUid.length() && uid != expectUid) {
          rc_.PICC_HaltA();
          rc_.PCD_StopCrypto1();
          if (onWrong) onWrong(uid);
          continue;
        }
        gotUid = uid;
        MFRC522::PICC_Type t = rc_.PICC_GetType(rc_.uid.sak);
        String err = writeSelected(text, t);
        if (!err.length()) {                           // read it back: is the text really inside now?
          CardInfo c;
          readContent(c, t);
          if (c.text != text.substring(0, 36))
            err = "check failed, read back: " + (c.text.length() ? c.text : c.status);
        }
        rc_.PICC_HaltA();
        rc_.PCD_StopCrypto1();
        return err;
      }
      if (idle_) idle_();
    }
    return "no card tapped";
  }

  // Write to the card that is selected right now. "" = OK, else the reason.
  String writeSelected(const String& text, MFRC522::PICC_Type t) {
    std::vector<byte> d = ndefTextBytes(text.substring(0, 36));
    String err = "";
    if (t == MFRC522::PICC_TYPE_MIFARE_UL) {
      while (d.size() % 4) d.push_back(0);
      for (size_t i = 0; i < d.size() && err == ""; i += 4)
        if (rc_.MIFARE_Ultralight_Write(4 + i / 4, &d[i], 4) != MFRC522::STATUS_OK) err = "write failed (page " + String(4 + i / 4) + ")";
    } else if (t == MFRC522::PICC_TYPE_MIFARE_1K || t == MFRC522::PICC_TYPE_MIFARE_4K ||
               t == MFRC522::PICC_TYPE_MIFARE_MINI) {
      while (d.size() < 48) d.push_back(0);
      // 1st try: key A (blank cards from the shop: key A = FFFFFFFFFFFF can write).
      err = writeClassic(d, false);
      if (err.length()) {
        // Cards formatted by a phone app (NFC Tools etc.) are READ-ONLY with key A
        // (key A = D3F7D3F7D3F7); writing needs key B (usually FFFFFFFFFFFF). Try key B.
        Serial.println("[NFC] key A can't write here (" + err + ") - trying key B");
        reselect();
        String errB = writeClassic(d, true);
        if (!errB.length()) err = "";
        else err = "card is write-protected (A: " + err + ", B: " + errB + ")";
      }
    } else {
      err = "this card type can't be written here";
    }
    return err;
  }

 private:
  MFRC522 rc_{RC522_SS_PIN, MFRC522::UNUSED_PIN};   // RST wired to 3.3V -> soft reset
  String firmware_;
  std::function<void()> idle_;
  uint32_t lastPoll_ = 0;

  String uidHex() {
    String out;
    for (byte i = 0; i < rc_.uid.size; i++) {
      if (rc_.uid.uidByte[i] < 0x10) out += "0";
      out += String(rc_.uid.uidByte[i], HEX);
    }
    out.toUpperCase();
    return out;
  }

  // ---------------------------------------------------------------- reading memory
  void readContent(CardInfo& c, MFRC522::PICC_Type t) {
    std::vector<byte> data;
    bool locked = false;
    if (t == MFRC522::PICC_TYPE_MIFARE_UL) {
      for (byte page = 4; page < 44; page += 4) {          // 16 bytes per read
        byte buf[18];
        byte size = sizeof(buf);
        if (rc_.MIFARE_Read(page, buf, &size) != MFRC522::STATUS_OK) {
          if (page == 4) {                  // not even the first page arrived = sticker moved away
            c.status = "incomplete";        // (before: wrongly reported as "empty")
            c.text = "";
            return;
          }
          break;                            // end of a small tag's memory
        }
        data.insert(data.end(), buf, buf + 16);
        if (hasTerminator(data)) break;
      }
    } else if (t == MFRC522::PICC_TYPE_MIFARE_1K || t == MFRC522::PICC_TYPE_MIFARE_4K ||
               t == MFRC522::PICC_TYPE_MIFARE_MINI) {
      for (byte sector = 1; sector <= 2; sector++) {
        if (!authSector(sector)) {
          locked = true;
          break;
        }
        for (byte b = 0; b < 3; b++) {
          byte buf[18];
          byte size = sizeof(buf);
          if (rc_.MIFARE_Read(sector * 4 + b, buf, &size) != MFRC522::STATUS_OK) {
            c.status = "incomplete";        // card moved away in the middle of reading
            c.text = "";
            return;
          }
          data.insert(data.end(), buf, buf + 16);
        }
        if (hasTerminator(data)) break;
      }
    } else {
      c.status = "type not supported";
      return;
    }

    bool cut = false;
    c.text = parseNdef(data, cut);
    if (cut) {                              // the stored text did not fully arrive -> don't trust it
      c.status = "incomplete";
      c.text = "";
      return;
    }
    if (c.text.length()) c.status = "text found";
    else {
      c.text = printable(data);
      if (c.text.length()) c.status = "raw letters";
      else c.status = (locked && data.empty()) ? "locked" : "empty";
    }
  }

  // Try the 3 common factory keys on a MIFARE Classic sector (key A, or key B when keyB = true).
  bool authSector(byte sector, bool keyB = false) {
    static const byte KEYS[3][6] = {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
                                    {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},
                                    {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5}};
    byte trailer = sector * 4 + 3;
    byte cmd = keyB ? MFRC522::PICC_CMD_MF_AUTH_KEY_B : MFRC522::PICC_CMD_MF_AUTH_KEY_A;
    for (int k = 0; k < 3; k++) {
      MFRC522::MIFARE_Key key;
      memcpy(key.keyByte, KEYS[k], 6);
      if (rc_.PCD_Authenticate(cmd, trailer, &key, &rc_.uid) == MFRC522::STATUS_OK)
        return true;
      reselect();   // a failed login puts the card to sleep: wake it up and select it again
    }
    return false;
  }

  // Wake the card up and select it again (after a failed login or a refused write).
  void reselect() {
    rc_.PCD_StopCrypto1();
    byte atqa[2];
    byte sz = sizeof(atqa);
    rc_.PICC_WakeupA(atqa, &sz);
    rc_.PICC_Select(&rc_.uid);
  }

  // Write 48 bytes into blocks 4, 5, 6 (sector 1) of a MIFARE Classic card. "" = OK.
  String writeClassic(std::vector<byte>& d, bool keyB) {
    if (!authSector(1, keyB)) return keyB ? "key B unknown" : "key A unknown";
    for (int b = 0; b < 3; b++)
      if (rc_.MIFARE_Write(4 + b, &d[b * 16], 16) != MFRC522::STATUS_OK)
        return "block " + String(4 + b) + " refused";
    return "";
  }

  static bool hasTerminator(const std::vector<byte>& d) {
    for (byte b : d)
      if (b == 0xFE) return true;
    return false;
  }

  // ---------------------------------------------------------------- NDEF (phone-style text)
  static String parseNdef(const std::vector<byte>& d, bool& cut) {
    cut = false;
    size_t i = 0;
    while (i + 1 < d.size()) {
      byte tlv = d[i];
      if (tlv == 0x00) { i++; continue; }          // padding
      if (tlv == 0xFE) break;                       // end
      size_t len = d[i + 1], hdr = 2;
      if (len == 0xFF && i + 3 < d.size()) { len = (d[i + 2] << 8) | d[i + 3]; hdr = 4; }
      if (tlv != 0x03) { i += hdr + len; continue; }  // not an NDEF message
      size_t s = i + hdr;
      if (s + 3 >= d.size()) { cut = true; return ""; }
      byte h = d[s];
      byte typeLen = d[s + 1];
      size_t p = s + 2, payLen;
      if (h & 0x10) payLen = d[p++];                              // short record
      else { if (p + 4 > d.size()) return ""; payLen = ((size_t)d[p] << 24) | (d[p + 1] << 16) | (d[p + 2] << 8) | d[p + 3]; p += 4; }
      byte idLen = (h & 0x08) ? d[p++] : 0;
      if (p + typeLen + idLen > d.size()) return "";
      char type = typeLen ? (char)d[p] : 0;
      p += typeLen + idLen;
      if (p + payLen > d.size()) { cut = true; return ""; }   // text is longer than what we read
      size_t end = p + payLen;
      if (p >= end) return "";
      String out;
      if (type == 'T') {                                         // text record
        size_t q = p + 1 + (d[p] & 0x3F);                         // skip language code
        for (; q < end; q++) out += (char)d[q];
      } else if (type == 'U') {                                  // web link
        static const char* PRE[] = {"", "http://www.", "https://www.", "http://", "https://"};
        byte code = d[p];
        out = code < 5 ? PRE[code] : "";
        for (size_t q = p + 1; q < end; q++) out += (char)d[q];
      } else {
        out = "(NDEF record type '" + String(type) + "')";
      }
      return out;
    }
    return "";
  }

  // Readable letters found in raw memory (runs of 3+ printable characters).
  static String printable(const std::vector<byte>& d) {
    String out, run;
    for (byte b : d) {
      if (b >= 32 && b < 127) run += (char)b;
      else {
        if (run.length() >= 3) out += (out.length() ? " " : "") + run;
        run = "";
      }
    }
    if (run.length() >= 3) out += (out.length() ? " " : "") + run;
    return out;
  }

  static std::vector<byte> ndefTextBytes(const String& text) {
    std::vector<byte> rec = {0xD1, 0x01, (byte)(text.length() + 3), 'T', 0x02, 'e', 'n'};
    for (size_t i = 0; i < text.length(); i++) rec.push_back((byte)text[i]);
    std::vector<byte> d = {0x03, (byte)rec.size()};
    d.insert(d.end(), rec.begin(), rec.end());
    d.push_back(0xFE);
    return d;
  }
};
