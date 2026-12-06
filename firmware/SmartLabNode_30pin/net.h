// net.h - Wi-Fi, REST calls to the lab server, MQTT messages.
// Everything here is "best effort": if the network is down the node keeps working.
#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include "config.h"

// Wi-Fi transmit power. Full power (19.5 dBm) pulls ~400-500 mA bursts that can reset the
// ESP32 ("Brownout detector was triggered") on a weak USB cable. 11 dBm easily reaches a
// hotspot in the same room. If Wi-Fi is weak, try WIFI_POWER_15dBm.
#ifndef WIFI_TX_POWER
#define WIFI_TX_POWER WIFI_POWER_11dBm
#endif

class Net {
 public:
  // lowPower = true after a brownout restart: the radio uses even less current.
  void begin(bool lowPower = false) {
    txPower_ = lowPower ? WIFI_POWER_8_5dBm : WIFI_TX_POWER;
    WiFi.persistent(false);      // don't keep old Wi-Fi details in flash
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(txPower_);   // smaller current bursts -> no brownout resets on weak USB power
    WiFi.setSleep(false);        // Windows hotspots often drop sleeping devices
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    WiFi.setTxPower(txPower_);   // set again: some core versions reset it inside begin()
    lastBegin_ = millis();
    mqtt_.setServer(MQTT_HOST, MQTT_PORT);
    mqtt_.setBufferSize(1024);
    mqtt_.setSocketTimeout(2);   // was 15 s: a missing broker froze the node
  }

  bool wifiUp() { return WiFi.status() == WL_CONNECTED; }

  // Not connected for 15 s -> say WHY in the Serial Monitor and start a fresh connection try.
  // Hotspot missing -> wait 30 s between tries (each try is a burst of radio current).
  void keepTrying() {
    uint32_t wait = WiFi.status() == WL_NO_SSID_AVAIL ? 30000UL : 15000UL;
    if (wifiUp() || millis() - lastBegin_ < wait) return;
    Serial.printf("[WIFI] not connected to %s: %s - trying again\n", WIFI_SSID, reason());
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    WiFi.setTxPower(txPower_);
    lastBegin_ = millis();
  }
  const char* reason() {
    switch (WiFi.status()) {
      case WL_NO_SSID_AVAIL:  return "hotspot NOT FOUND (is it On? 2.4 GHz? name exactly the same?)";
      case WL_CONNECT_FAILED: return "connection REFUSED (password wrong?)";
      case WL_CONNECTION_LOST: return "connection lost";
      case WL_DISCONNECTED:   return "no answer from the hotspot";
      case WL_IDLE_STATUS:    return "still trying";
      default:                return "unknown state";
    }
  }
  bool serverOk() const { return serverOk_; }
  bool mqttUp() { return mqtt_.connected(); }

  // Call often. allowConnect = true only on the idle screen (a reconnect try can take ~2 s).
  void loop(bool allowConnect = false) {
    if (!wifiUp()) return;
    if (allowConnect && !mqtt_.connected() && millis() - lastMqttTry_ > 30000UL) {
      lastMqttTry_ = millis();
      if (mqtt_.connect(NODE_ID)) Serial.println("[MQTT] connected");
    }
    mqtt_.loop();
  }

  // Returns the HTTP status code (or a negative number if the server can't be reached).
  int get(const String& path, String& body) { return request("GET", path, "", body); }
  int post(const String& path, const String& json, String& body) {
    return request("POST", path, json, body);
  }

  // After the laptop could not be reached, new requests are skipped for 10 s (they go to the
  // offline queue at once) instead of every tap waiting for a timeout.
  void resetBackoff() { failedAt_ = 0; }

  bool publish(const char* topic, const String& payload) {
    if (!mqtt_.connected()) return false;
    return mqtt_.publish(topic, payload.c_str());
  }

 private:
  int request(const char* method, const String& path, const String& json, String& body) {
    if (!wifiUp()) {
      serverOk_ = false;
      return -100;
    }
    if (failedAt_ && millis() - failedAt_ < 10000UL) return -102;   // laptop was unreachable just now
    HTTPClient http;
    String url = String("http://") + SERVER_HOST + ":" + SERVER_PORT + path;
    http.setConnectTimeout(1500);
    http.setTimeout(3000);
    if (!http.begin(url)) {
      serverOk_ = false;
      return -101;
    }
    int code;
    if (strcmp(method, "POST") == 0) {
      http.addHeader("Content-Type", "application/json");
      code = http.POST(json);
    } else {
      code = http.GET();
    }
    body = code > 0 ? http.getString() : "";
    http.end();
    serverOk_ = code > 0 && code < 500;
    failedAt_ = code > 0 ? 0 : (millis() | 1);
    return code;
  }

  WiFiClient wifiClient_;
  PubSubClient mqtt_{wifiClient_};
  uint32_t lastMqttTry_ = 0;
  uint32_t failedAt_ = 0;
  uint32_t lastBegin_ = 0;
  wifi_power_t txPower_ = WIFI_TX_POWER;
  bool serverOk_ = false;
};
