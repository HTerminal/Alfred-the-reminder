// ESP-NOW receiver: listens for the doorbell button's broadcast "ring".
// Shares the radio with WiFi STA (uses the current channel).
#include "espnow.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

typedef struct __attribute__((packed)) {
  uint32_t magic;   // must equal DOORBELL_MAGIC
  uint8_t  cmd;     // 1 = ring
} doorbell_msg_t;

static volatile bool ringFlag = false;

// Remote button (firmware/AlfredButton): one press = the same packet sent on every Wi-Fi
// channel, so it can be heard several times. `nonce` is random per press and tells the
// copies apart from a new press.
typedef struct __attribute__((packed)) {
  uint32_t magic;   // must equal BUTTON_MAGIC
  uint8_t  cmd;     // 2 = pressed
  uint32_t nonce;
} button_msg_t;

typedef struct __attribute__((packed)) {
  uint32_t magic;   // must equal SENSOR_MAGIC
  uint8_t  cmd;     // 3 = reading
  int16_t  t10;     // temperature, 0.1 C
  uint16_t h10;     // relative humidity, 0.1 %
  uint32_t seq;
} sensor_msg_t;
static SensorReading sens[MAX_SENSORS];

static void onSensor(const uint8_t *mac, const sensor_msg_t *s) {
  int slot = 0;
  for (int i = 0; i < MAX_SENSORS; i++) {
    if (sens[i].at && !memcmp(sens[i].mac, mac, 6)) { slot = i; break; }
    if (sens[i].at < sens[slot].at) slot = i;               // else reuse the oldest / an empty one
  }
  memcpy(sens[slot].mac, mac, 6);
  sens[slot].t10 = s->t10; sens[slot].h10 = s->h10; sens[slot].at = millis() | 1;
}

#define BTN_Q 4
static uint8_t  qMac[BTN_Q][6];
static volatile uint8_t qHead = 0, qTail = 0;
static struct { uint8_t mac[6]; uint32_t nonce; uint32_t at; } seen[BTN_Q];
static uint8_t  seenNext = 0;

static void onButton(const uint8_t *mac, uint32_t nonce) {
  uint32_t now = millis();
  for (int i = 0; i < BTN_Q; i++)
    if (seen[i].at && now - seen[i].at < 4000 && seen[i].nonce == nonce && !memcmp(seen[i].mac, mac, 6)) return;   // a copy
  memcpy(seen[seenNext].mac, mac, 6); seen[seenNext].nonce = nonce; seen[seenNext].at = now | 1;
  seenNext = (seenNext + 1) % BTN_Q;
  uint8_t nx = (qHead + 1) % BTN_Q;
  if (nx == qTail) return;                                  // queue full: drop
  memcpy(qMac[qHead], mac, 6);
  qHead = nx;
}

// ESP32 Arduino core 3.x recv-callback signature
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len >= (int)sizeof(sensor_msg_t)) {
    const sensor_msg_t *s = (const sensor_msg_t *)data;
    if (s->magic == SENSOR_MAGIC && s->cmd == 3) { onSensor(info->src_addr, s); return; }
  }
  if (len >= (int)sizeof(button_msg_t)) {
    const button_msg_t *b = (const button_msg_t *)data;
    if (b->magic == BUTTON_MAGIC && b->cmd == 2) { onButton(info->src_addr, b->nonce); return; }
  }
  if (len >= (int)sizeof(doorbell_msg_t)) {
    const doorbell_msg_t *m = (const doorbell_msg_t *)data;
    if (m->magic == DOORBELL_MAGIC && m->cmd == 1) ringFlag = true;
  }
}

bool espnow_begin() {
  if (esp_now_init() != ESP_OK) {
    Serial.println("[espnow] init failed");
    return false;
  }
  esp_now_register_recv_cb(onRecv);
  Serial.print("[espnow] ready, MAC ");
  Serial.println(WiFi.macAddress());
  return true;
}

int espnow_sensors(SensorReading *out, int max) {
  int n = 0;
  for (int i = 0; i < MAX_SENSORS && n < max; i++) if (sens[i].at) out[n++] = sens[i];
  return n;
}

bool espnow_sensor_pick(const char *mac12, SensorReading *out) {
  int best = -1; uint32_t now = millis();
  for (int i = 0; i < MAX_SENSORS; i++) {
    if (!sens[i].at || now - sens[i].at > SENSOR_FRESH_MS) continue;
    if (mac12 && mac12[0]) {
      char m[13];
      snprintf(m, sizeof(m), "%02x%02x%02x%02x%02x%02x", sens[i].mac[0], sens[i].mac[1], sens[i].mac[2], sens[i].mac[3], sens[i].mac[4], sens[i].mac[5]);
      if (strcasecmp(m, mac12)) continue;
    }
    if (best < 0 || now - sens[i].at < now - sens[best].at) best = i;
  }
  if (best < 0) return false;
  *out = sens[best];
  return true;
}

bool espnow_button_pending(uint8_t mac[6]) {
  if (qTail == qHead) return false;
  memcpy(mac, qMac[qTail], 6);
  qTail = (qTail + 1) % BTN_Q;
  return true;
}

bool espnow_ring_pending() {
  if (ringFlag) { ringFlag = false; return true; }
  return false;
}
