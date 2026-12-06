// store.h - the node's own small memory (LittleFS flash files).
//   /cache.json   members + item tags copied from the lab server (works when Wi-Fi is down)
//   /queue.jsonl  records waiting to be sent to the server (one JSON per line)
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <functional>
#include <vector>

struct Member {          // one student ID card
  String uid, name;
  int quota = 5;         // max items this student may hold at once
  int out = 0;           // items this student holds right now
};

struct Tag {             // one NFC sticker = one physical item
  String uid;            // sticker UID, e.g. "04A1B2C3D4E5F6"
  String name;           // e.g. "Arduino Uno #2" (max 21 chars for the OLED)
  String type;           // e.g. "Arduino Uno"
  bool inLab = true;     // true = in the box, false = borrowed
  String holder;         // card UID of who has it ("" when in lab)
};

class Store {
 public:
  std::vector<Member> members;
  std::vector<Tag> tags;

  bool begin() {
    if (!LittleFS.begin(true)) return false;   // true = format on first use
    load();
    return true;
  }

  // ---------------- cache ----------------
  void load() {
    File f = LittleFS.open("/cache.json", "r");
    if (!f) return;
    JsonDocument d;
    DeserializationError e = deserializeJson(d, f);
    f.close();
    if (!e) fromJson(d);
  }

  bool fromJson(JsonDocument& d) {
    if (!d["members"].is<JsonArray>() || !d["tags"].is<JsonArray>()) return false;
    members.clear();
    tags.clear();
    for (JsonObject m : d["members"].as<JsonArray>()) {
      Member x;
      x.uid = m["uid"].as<String>();
      x.name = m["name"].as<String>();
      x.quota = m["quota"] | 5;
      x.out = m["out"] | 0;
      members.push_back(x);
    }
    for (JsonObject t : d["tags"].as<JsonArray>()) {
      Tag x;
      x.uid = t["uid"].as<String>();
      x.name = t["name"].as<String>();
      x.type = t["type"].as<String>();
      x.inLab = t["in"] | true;
      x.holder = t["holder"] | "";
      tags.push_back(x);
    }
    return true;
  }

  void save() {
    JsonDocument d;
    JsonArray ma = d["members"].to<JsonArray>();
    for (auto& m : members) {
      JsonObject o = ma.add<JsonObject>();
      o["uid"] = m.uid;
      o["name"] = m.name;
      o["quota"] = m.quota;
      o["out"] = m.out;
    }
    JsonArray ta = d["tags"].to<JsonArray>();
    for (auto& t : tags) {
      JsonObject o = ta.add<JsonObject>();
      o["uid"] = t.uid;
      o["name"] = t.name;
      o["type"] = t.type;
      o["in"] = t.inLab;
      o["holder"] = t.holder;
    }
    File f = LittleFS.open("/cache.json", "w");
    if (!f) return;
    serializeJson(d, f);
    f.close();
  }

  Member* member(const String& uid) {
    for (auto& m : members)
      if (m.uid == uid) return &m;
    return nullptr;
  }
  Tag* tag(const String& uid) {
    for (auto& t : tags)
      if (t.uid == uid) return &t;
    return nullptr;
  }
  int inLabCount() {
    int n = 0;
    for (auto& t : tags) n += t.inLab ? 1 : 0;
    return n;
  }
  String nameOf(const String& cardUid) {
    Member* m = member(cardUid);
    return m ? m->name : cardUid;
  }

  // Update the node right away after a visit (the server confirms later).
  void applyLocal(const String& cardUid, const std::vector<String>& tagUids, bool borrow) {
    for (auto& u : tagUids) {
      Tag* t = tag(u);
      if (!t) continue;
      t->inLab = !borrow;
      t->holder = borrow ? cardUid : "";
    }
    Member* m = member(cardUid);
    if (m) m->out = max(0, m->out + (borrow ? 1 : -1) * (int)tagUids.size());
    save();
  }

  // Server's answer after a transaction: the true numbers.
  void updateFromServer(JsonDocument& r) {
    JsonObject mem = r["member"];
    if (!mem.isNull()) {
      Member* m = member(mem["uid"].as<String>());
      if (m) m->out = mem["out"] | m->out;
    }
    for (JsonObject o : r["tags"].as<JsonArray>()) {
      Tag* t = tag(o["uid"].as<String>());
      if (!t) continue;
      t->inLab = o["in"] | t->inLab;
      t->holder = o["holder"] | "";
    }
    save();
  }

  // ---------------- offline queue ----------------
  void enqueue(const String& line) {
    File f = LittleFS.open("/queue.jsonl", "a");
    if (!f) return;
    f.println(line);
    f.close();
  }

  int queued() {
    File f = LittleFS.open("/queue.jsonl", "r");
    if (!f) return 0;
    int n = 0;
    while (f.available()) {
      String l = f.readStringUntil('\n');
      if (l.length() > 2) n++;
    }
    f.close();
    return n;
  }

  // Send saved records in order. Stops at the first failure and keeps the rest.
  int flush(std::function<bool(const String&)> send) {
    if (!LittleFS.exists("/queue.jsonl")) return 0;
    File f = LittleFS.open("/queue.jsonl", "r");
    std::vector<String> lines;
    while (f.available()) {
      String l = f.readStringUntil('\n');
      l.trim();
      if (l.length() > 2) lines.push_back(l);
    }
    f.close();
    size_t sent = 0;
    while (sent < lines.size() && send(lines[sent])) sent++;
    if (sent == lines.size()) {
      LittleFS.remove("/queue.jsonl");
    } else if (sent > 0) {
      File w = LittleFS.open("/queue.jsonl", "w");
      for (size_t i = sent; i < lines.size(); i++) w.println(lines[i]);
      w.close();
    }
    return sent;
  }
};
