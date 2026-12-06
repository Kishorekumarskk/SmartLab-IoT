// hardware.h - buzzer driver (the project has no keypad in this version).
// NON-BLOCKING: beep() only starts the sound, update() (called all the time from the main loop)
// switches it on/off at the right moments. The node keeps reading cards while it beeps.
#pragma once
#include <Arduino.h>
#include "config.h"

// ------------------------------------------------------------------ BUZZER
class Buzzer {
 public:
  Buzzer(uint8_t pin, bool activeLow) : pin_(pin), activeLow_(activeLow) {}
  void begin() { off(); }

  // Start a pattern: <times> beeps of <onMs>, with <offMs> silence in between.
  // A new sound replaces the one that is still playing.
  void beep(int times = 1, uint32_t onMs = 100, uint32_t offMs = 100) {
    left_ = times;
    onMs_ = onMs;
    offMs_ = offMs;
    sounding_ = true;
    on();
    next_ = millis() + onMs;
    active_ = left_ > 0;
    if (!active_) off();
  }

  // Call as often as possible (main loop / while waiting for a card).
  void update() {
    if (!active_ || (int32_t)(millis() - next_) < 0) return;
    if (sounding_) {
      off();
      sounding_ = false;
      if (--left_ <= 0) {
        active_ = false;
        return;
      }
      next_ = millis() + offMs_;
    } else {
      on();
      sounding_ = true;
      next_ = millis() + onMs_;
    }
  }
  bool busy() const { return active_; }

  // The 4 sounds of the project
  void itemOk() { beep(1, BEEP_ITEM_MS); }                     // "pip"      one tag scanned
  void done() { beep(1, BEEP_DONE_MS); }                       // "beeeeep"  visit finished
  void error() { beep(3, BEEP_ERROR_MS, 60); }                 // "pi-pi-pi" wrong tag
  void hello() { beep(1, 40); }                                // card accepted

 private:
  void on() {
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, activeLow_ ? LOW : HIGH);
  }
  void off() {
    if (activeLow_) {
      pinMode(pin_, INPUT);   // floating = OFF for active-LOW boards
    } else {
      pinMode(pin_, OUTPUT);
      digitalWrite(pin_, LOW);
    }
  }

  uint8_t pin_;
  bool activeLow_;
  bool active_ = false, sounding_ = false;
  int left_ = 0;
  uint32_t onMs_ = 0, offMs_ = 0, next_ = 0;
};
