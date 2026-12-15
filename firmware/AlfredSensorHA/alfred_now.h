// Sends the room reading to Alfred over ESP-NOW from inside an ESPHome firmware (ESP8266).
// Same message as firmware/AlfredSensor, so Alfred needs no change. Alfred must use the same
// Wi-Fi access point: once this board is on Wi-Fi its radio stays on that channel.
#pragma once
#include <ESP8266WiFi.h>
#include <espnow.h>
#include <math.h>
#include "esphome/core/log.h"

namespace alfred {

static const char *const TAG = "alfred";
static const uint32_t SENSOR_MAGIC = 0xA1F45E01UL;      // as in ReminderESP32/espnow.cpp
static const int16_t NO_READING = -32768;               // "the DHT11 is not answering"

// fw is sent as 0: updates come from ESPHome, so Alfred's page must not offer its own.
struct __attribute__((packed)) SensorMsg { uint32_t magic; uint8_t cmd; int16_t t10; uint16_t h10; uint32_t seq; uint16_t fw; };

static uint8_t broadcast_mac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static SensorMsg msg = {SENSOR_MAGIC, 3, NO_READING, 0, 0, 0};
static volatile bool answered = false;
static bool ready = false;

static void on_recv(uint8_t *mac, uint8_t *data, uint8_t len) {
  uint32_t magic;
  if (len < 6) return;
  memcpy(&magic, data, 4);
  if (magic == SENSOR_MAGIC && data[4] == 4) answered = true;   // Alfred: "I heard you"
}

static bool begin() {
  if (ready) return true;
  if (esp_now_init() != 0) { ESP_LOGW(TAG, "ESP-NOW did not start"); return false; }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(on_recv);
  esp_now_add_peer(broadcast_mac, ESP_NOW_ROLE_COMBO, 0, nullptr, 0);
  return ready = true;
}

// A new reading to send (NAN = the DHT11 did not answer).
static void set_reading(float t, float h) {
  bool ok = !std::isnan(t) && !std::isnan(h);
  msg.t10 = ok ? (int16_t) lroundf(t * 10) : NO_READING;
  msg.h10 = ok ? (uint16_t) lroundf(h * 10) : 0;
  msg.seq++;
  answered = false;
}

static void send() {
  if (begin()) esp_now_send(broadcast_mac, (uint8_t *) &msg, sizeof(msg));
}

static void report() {
  ESP_LOGI(TAG, "Reading #%u: %s (channel %d)", (unsigned) msg.seq,
           answered ? "Alfred answered" : "no answer from Alfred", (int) WiFi.channel());
}

}  // namespace alfred
