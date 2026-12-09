// ESP-NOW link: doorbell button, remote buttons and room sensors (see espnow.h).
// Shares the radio with WiFi STA (uses the current channel).
#include "espnow.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>
#include <mbedtls/md.h>

// ------------------------------ doorbell ------------------------------
typedef struct __attribute__((packed)) {
  uint32_t magic;   // must equal DOORBELL_MAGIC
  uint8_t  cmd;     // 1 = ring
} doorbell_msg_t;

static volatile bool ringFlag = false;

// ------------------------------ remote buttons ------------------------------
// One press = the same packet sent on every Wi-Fi channel, so it can be heard several
// times. `nonce` is random per press and tells the copies apart from a new press.
typedef struct __attribute__((packed)) {
  uint32_t magic;   // must equal BUTTON_MAGIC
  uint8_t  cmd;     // 2 = pressed
  uint32_t nonce;
} button_msg_t;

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

// ------------------------------ room sensors ------------------------------
//  sensor -> Alfred   cmd 3  reading   {t10, h10, seq, fw}      (old sketches: no fw)
//  Alfred -> sensor   cmd 4  ack       {channel}                "I heard you, I am on this channel"
//  Alfred -> sensor   cmd 5  update    nonce[8] tag[8] cipher   (Wi-Fi name, password, URL)
//  sensor -> Alfred   cmd 6  status    {phase, pct, err, fw}    progress of the update
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; int16_t t10; uint16_t h10; uint32_t seq; uint16_t fw; } sensor_msg_t;
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; uint8_t channel; } ack_msg_t;
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; uint8_t phase; uint8_t pct; int16_t err; uint16_t fw; } status_msg_t;
#define SENSOR_MSG_MIN 13                 // a reading without the fw field

struct Slot {
  SensorReading r;
  bool     peered;
  uint8_t  otaTries;                      // update command: sends left
  uint16_t fw0;                           // version it had when the update was started
  uint32_t otaNext;
};
static Slot slots[MAX_SENSORS];
static char otaUrl[128];

static int slotFor(const uint8_t *mac, bool create) {
  int pick = 0;
  for (int i = 0; i < MAX_SENSORS; i++) {
    if (slots[i].r.at && !memcmp(slots[i].r.mac, mac, 6)) return i;
    if (slots[i].r.at < slots[pick].r.at) pick = i;        // an empty slot, else the longest silent one
  }
  if (!create) return -1;
  memset(&slots[pick], 0, sizeof(Slot));
  memcpy(slots[pick].r.mac, mac, 6);
  return pick;
}

static void ensurePeer(Slot &sl) {
  if (sl.peered) return;
  if (!esp_now_is_peer_exist(sl.r.mac)) {
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, sl.r.mac, 6);
    p.channel = 0;                                         // 0 = whatever channel the radio is on
    p.ifidx = WIFI_IF_STA;
    p.encrypt = false;
    esp_now_add_peer(&p);
  }
  sl.peered = true;
}

static void onSensor(const uint8_t *mac, const uint8_t *data, int len) {
  const sensor_msg_t *s = (const sensor_msg_t *)data;
  Slot &sl = slots[slotFor(mac, true)];
  uint32_t now = millis();
  sl.r.t10 = s->t10; sl.r.h10 = s->h10; sl.r.at = now | 1;
  if (len >= (int)sizeof(sensor_msg_t)) sl.r.fw = s->fw;
  // Readings again after an update went quiet (its progress can be lost when the sensor
  // joined an access point on another channel): the version tells how it ended.
  if ((sl.r.otaPhase == OTA_JOINING || sl.r.otaPhase == OTA_DOWNLOADING) && now - sl.r.otaAt > 8000) {
    bool changed = sl.r.fw && sl.r.fw != sl.fw0;
    sl.r.otaPhase = changed ? OTA_DONE : OTA_FAILED;
    sl.r.otaPct = changed ? 100 : sl.r.otaPct;
    sl.r.otaErr = changed ? 0 : -101;
    sl.r.otaAt = now | 1;
  }
  // Answer at once, while the sensor is still listening on this channel.
  ensurePeer(sl);
  ack_msg_t a = { SENSOR_MAGIC, 4, (uint8_t)WiFi.channel() };
  esp_now_send(sl.r.mac, (const uint8_t *)&a, sizeof(a));
}

static void onStatus(const uint8_t *mac, const status_msg_t *s) {
  int i = slotFor(mac, false);
  if (i < 0) return;
  Slot &sl = slots[i];
  sl.r.otaPhase = s->phase; sl.r.otaPct = s->pct; sl.r.otaErr = s->err; sl.r.otaAt = millis() | 1;
  if (s->fw) sl.r.fw = s->fw;
  sl.otaTries = 0;                                         // it has the command: stop repeating it
}

// ESP32 Arduino core 3.x recv-callback signature
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len < 5) return;
  uint32_t magic; memcpy(&magic, data, 4);
  uint8_t cmd = data[4];
  if (magic == SENSOR_MAGIC) {
    if (cmd == 3 && len >= SENSOR_MSG_MIN) onSensor(info->src_addr, data, len);
    else if (cmd == 6 && len >= (int)sizeof(status_msg_t)) onStatus(info->src_addr, (const status_msg_t *)data);
  } else if (magic == BUTTON_MAGIC) {
    if (cmd == 2 && len >= (int)sizeof(button_msg_t)) onButton(info->src_addr, ((const button_msg_t *)data)->nonce);
  } else if (magic == DOORBELL_MAGIC) {
    if (cmd == 1) ringFlag = true;
  }
}

static void macStr(const uint8_t *m, char out[13]) {
  snprintf(out, 13, "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

// HMAC-SHA256(ALFRED_KEY, a || b). The same primitive is the cipher and the signature of
// the update command, so both ends only need one well-known function to agree on.
static void hmac2(const uint8_t *a, size_t al, const uint8_t *b, size_t bl, uint8_t out[32]) {
  mbedtls_md_context_t c;
  mbedtls_md_init(&c);
  mbedtls_md_setup(&c, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&c, (const unsigned char *)ALFRED_KEY, strlen(ALFRED_KEY));
  mbedtls_md_hmac_update(&c, a, al);
  if (bl) mbedtls_md_hmac_update(&c, b, bl);
  mbedtls_md_hmac_finish(&c, out);
  mbedtls_md_free(&c);
}

// [magic 4][cmd 1][nonce 8][tag 8][cipher n]   plain = ssid \0 password \0 url \0
//   keystream block i = HMAC(key, 'E' nonce i)      tag = first 8 bytes of HMAC(key, 'M' nonce cipher)
static int buildUpdate(uint8_t *pkt, const char *url) {
  String ssid = WiFi.SSID(), psk = WiFi.psk();
  uint8_t pt[232]; int n = 0;
  if (ssid.length() + psk.length() + strlen(url) + 3 > 229) return 0;
  memcpy(pt + n, ssid.c_str(), ssid.length() + 1); n += ssid.length() + 1;
  memcpy(pt + n, psk.c_str(),  psk.length() + 1);  n += psk.length() + 1;
  memcpy(pt + n, url, strlen(url) + 1);            n += strlen(url) + 1;

  uint32_t magic = SENSOR_MAGIC;
  memcpy(pkt, &magic, 4); pkt[4] = 5;
  uint8_t *nonce = pkt + 5, *tag = pkt + 13, *ct = pkt + 21;
  esp_fill_random(nonce, 8);
  uint8_t in[10], ks[32];
  in[0] = 'E'; memcpy(in + 1, nonce, 8);
  for (int i = 0; i < n; i++) {
    if (i % 32 == 0) { in[9] = (uint8_t)(i / 32); hmac2(in, 10, nullptr, 0, ks); }
    ct[i] = pt[i] ^ ks[i % 32];
  }
  in[0] = 'M';
  hmac2(in, 9, ct, n, ks);
  memcpy(tag, ks, 8);
  memset(pt, 0, sizeof(pt));
  return 21 + n;
}

// ------------------------------ api ------------------------------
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

void espnow_loop() {
  uint32_t now = millis();
  for (int i = 0; i < MAX_SENSORS; i++) {
    Slot &sl = slots[i];
    if (!sl.r.at) continue;
    if (sl.otaTries && (int32_t)(now - sl.otaNext) >= 0) {
      uint8_t pkt[250];
      int n = buildUpdate(pkt, otaUrl);
      ensurePeer(sl);
      if (n) esp_now_send(sl.r.mac, pkt, n);
      sl.otaNext = now + 500;
      if (--sl.otaTries == 0 && sl.r.otaPhase == OTA_SENDING) {     // never answered
        sl.r.otaPhase = OTA_FAILED; sl.r.otaErr = -100; sl.r.otaAt = now | 1;
      }
    }
  }
}

int espnow_sensors(SensorReading *out, int max) {
  int n = 0;
  for (int i = 0; i < MAX_SENSORS && n < max; i++) if (slots[i].r.at) out[n++] = slots[i].r;
  return n;
}

bool espnow_sensor_pick(const char *mac12, SensorReading *out) {
  int best = -1; uint32_t now = millis();
  for (int i = 0; i < MAX_SENSORS; i++) {
    if (!slots[i].r.at || now - slots[i].r.at > SENSOR_FRESH_MS || slots[i].r.t10 == SENSOR_NO_READING) continue;
    if (mac12 && mac12[0]) {
      char m[13]; macStr(slots[i].r.mac, m);
      if (strcasecmp(m, mac12)) continue;
    }
    if (best < 0 || now - slots[i].r.at < now - slots[best].r.at) best = i;
  }
  if (best < 0) return false;
  *out = slots[best].r;
  return true;
}

bool espnow_ota_start(const char *mac12, const char *url) {
  if (!url || strlen(url) < 8 || strlen(url) >= sizeof(otaUrl) || WiFi.status() != WL_CONNECTED) return false;
  uint8_t tmp[250];
  if (!buildUpdate(tmp, url)) return false;                // Wi-Fi name + password + URL too long for one packet
  for (int i = 0; i < MAX_SENSORS; i++) {
    if (!slots[i].r.at) continue;
    char m[13]; macStr(slots[i].r.mac, m);
    if (strcasecmp(m, mac12)) continue;
    strncpy(otaUrl, url, sizeof(otaUrl) - 1); otaUrl[sizeof(otaUrl) - 1] = 0;
    slots[i].fw0 = slots[i].r.fw;
    slots[i].r.otaPhase = OTA_SENDING; slots[i].r.otaPct = 0; slots[i].r.otaErr = 0; slots[i].r.otaAt = millis() | 1;
    slots[i].otaTries = 80;                                // 40 s: a sensor is only reachable right after it sends
    slots[i].otaNext = millis();
    return true;
  }
  return false;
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
