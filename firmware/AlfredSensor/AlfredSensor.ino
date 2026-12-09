// =====================================================================
//  AlfredSensor  -  room temperature / humidity sensor for Alfred
//  Board : ESP-01S (ESP8266) on the usual "ESP-01S DHT11" module
//          (DHT11 data on GPIO2).
//
//  Every SEND_EVERY_MS it reads the DHT11 and sends the reading over
//  ESP-NOW. Alfred picks it up by itself (web page: Automation -> Room
//  sensors). No Wi-Fi password is stored here, and there is no pairing.
//
//  Over-the-air update: on Alfred's web page you paste the address of a
//  new AlfredSensor .bin on your own server and press Update. Alfred sends
//  this sensor your Wi-Fi name, password and that address (encrypted with
//  ALFRED_KEY); the sensor joins Wi-Fi, downloads the file, flashes itself
//  and reports progress back. Nothing is kept afterwards.
//
//  Build:  FQBN esp8266:esp8266:generic   (1 MB flash, default layout)
//  Flash:  the first time by serial, with the ESP-01S in programming mode
//          (GPIO0 held LOW at power-up). After that: over the air.
//  No library needed: the DHT11 is read directly below.
// =====================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266httpUpdate.h>
#include <espnow.h>
#include <bearssl/bearssl_hmac.h>
extern "C" {
#include <user_interface.h>
}

#define SENSOR_FW      110            // this sketch's version x100 (1.10) - shown on Alfred's page
#define DHT_PIN        2              // DHT11 data pin on the ESP-01S DHT11 module
#define SENSOR_MAGIC   0xA1F45E01UL   // must match SENSOR_MAGIC in the display's config.h
#define ALFRED_KEY     "alfred-change-this-key"   // must match ALFRED_KEY in the display's config.h
#define SEND_EVERY_MS  30000UL
#define TEMP_OFFSET_C  0.0f           // add/subtract to trim the reading if needed
// Battery use: seconds of deep sleep between readings instead of staying on (0 = stay on).
// Needs GPIO16 wired to RST on the ESP-01S, or it never wakes up. An update started on
// Alfred's page is then picked up at the sensor's next reading.
#define SLEEP_SECONDS  0

// ---- messages (see firmware/ReminderESP32/espnow.cpp) ----
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; int16_t t10; uint16_t h10; uint32_t seq; uint16_t fw; } sensor_msg_t;   // cmd 3
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; uint8_t channel; } ack_msg_t;                                          // cmd 4
typedef struct __attribute__((packed)) { uint32_t magic; uint8_t cmd; uint8_t phase; uint8_t pct; int16_t err; uint16_t fw; } status_msg_t;  // cmd 6
#define NO_READING ((int16_t)-32768)   // sent as the temperature when the DHT11 does not answer
enum { OTA_JOINING = 1, OTA_DOWNLOADING = 2, OTA_DONE = 3, OTA_FAILED = 4 };

static uint8_t  BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t  alfredMac[6];
static bool     alfredKnown = false;
static uint8_t  channel = 0;          // Alfred's Wi-Fi channel once it has answered (0 = not known)
static uint8_t  missed = 0;           // readings in a row that Alfred did not answer
static uint32_t seq = 0;
static volatile bool ackSeen = false;
static volatile bool otaPending = false;
static uint8_t  otaPkt[250];
static volatile int otaLen = 0;

// ---- DHT11, read directly ----
// Wait while the pin stays at `level`; returns how long that took in microseconds,
// or 0 if it lasted longer than `timeoutUs` (= no sensor / a broken frame).
static uint32_t ICACHE_RAM_ATTR pulse(uint8_t level, uint32_t timeoutUs) {
  uint32_t t0 = micros();
  while (digitalRead(DHT_PIN) == level) {
    if (micros() - t0 > timeoutUs) return 0;
  }
  uint32_t d = micros() - t0;
  return d ? d : 1;
}

static bool readDHT11(float *tempC, float *hum) {
  uint8_t d[5] = {0, 0, 0, 0, 0};

  pinMode(DHT_PIN, OUTPUT);
  digitalWrite(DHT_PIN, LOW);
  delay(20);                                  // start signal: hold the line low for 18 ms or more
  pinMode(DHT_PIN, INPUT_PULLUP);
  delayMicroseconds(40);

  noInterrupts();
  bool ok = pulse(LOW, 200) && pulse(HIGH, 200);          // sensor's answer: ~80 us low, ~80 us high
  for (int i = 0; ok && i < 40; i++) {
    uint32_t lo = pulse(LOW, 150);                        // ~50 us gap before every bit
    uint32_t hi = pulse(HIGH, 150);                       // ~27 us = 0, ~70 us = 1
    if (!lo || !hi) { ok = false; break; }
    d[i / 8] <<= 1;
    if (hi > lo) d[i / 8] |= 1;                           // longer than the gap = a 1
  }
  interrupts();

  if (!ok) return false;
  if ((uint8_t)(d[0] + d[1] + d[2] + d[3]) != d[4]) return false;   // checksum
  *hum   = d[0] + d[1] / 10.0f;
  *tempC = d[2] + (d[3] & 0x7F) / 10.0f;
  if (d[3] & 0x80) *tempC = -*tempC;
  return true;
}

// ---- ESP-NOW ----
static void onRecv(uint8_t *mac, uint8_t *data, uint8_t len) {
  if (len < 5) return;
  uint32_t magic; memcpy(&magic, data, 4);
  if (magic != SENSOR_MAGIC) return;
  if (data[4] == 4 && len >= sizeof(ack_msg_t)) {                  // "I heard you, I am on this channel"
    memcpy(alfredMac, mac, 6); alfredKnown = true;
    channel = ((ack_msg_t *)data)->channel;
    ackSeen = true;
  } else if (data[4] == 5 && len > 21 && !otaPending) {            // update command (checked in loop)
    memcpy(otaPkt, data, len); otaLen = len;
    memcpy(alfredMac, mac, 6); alfredKnown = true;
    otaPending = true;
  }
}

static void sendTo(const uint8_t *mac, const void *m, int len) {
  esp_now_send((uint8_t *)mac, (uint8_t *)m, len);
}

static bool waitAck(uint32_t ms) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) { if (ackSeen) return true; delay(2); }
  return ackSeen;
}

// Send a reading. Once Alfred has answered we stay on its channel (so its commands reach
// us); until then, or when it stops answering, try every channel in turn.
static void sendReading(const sensor_msg_t &m) {
  ackSeen = false;
  if (channel && missed < 3) {
    wifi_set_channel(channel);
    for (int i = 0; i < 3 && !ackSeen; i++) { sendTo(BROADCAST, &m, sizeof(m)); waitAck(120); }
    if (ackSeen) { missed = 0; return; }
    missed++;
    return;
  }
  for (int ch = 1; ch <= 13 && !ackSeen; ch++) {
    wifi_set_channel(ch);
    delay(3);
    sendTo(BROADCAST, &m, sizeof(m));
    waitAck(90);
  }
  if (ackSeen) { missed = 0; wifi_set_channel(channel); }
  else         { channel = 0; }                // Alfred not found (or an older Alfred that never answers)
}

static void sendStatus(uint8_t phase, uint8_t pct, int16_t err, int repeat) {
  if (!alfredKnown) return;
  status_msg_t s = { SENSOR_MAGIC, 6, phase, pct, err, SENSOR_FW };
  for (int i = 0; i < repeat; i++) { sendTo(alfredMac, &s, sizeof(s)); delay(15); }
}

// ---- over-the-air update ----
// HMAC-SHA256(ALFRED_KEY, a || b)
static void hmac2(const uint8_t *a, size_t al, const uint8_t *b, size_t bl, uint8_t out[32]) {
  br_hmac_key_context kc;
  br_hmac_context ctx;
  br_hmac_key_init(&kc, &br_sha256_vtable, ALFRED_KEY, strlen(ALFRED_KEY));
  br_hmac_init(&ctx, &kc, 0);
  br_hmac_update(&ctx, a, al);
  if (bl) br_hmac_update(&ctx, b, bl);
  br_hmac_out(&ctx, out);
}

// [magic 4][cmd 1][nonce 8][tag 8][cipher n] -> ssid, password, url. false = not from our Alfred.
static bool openUpdate(const uint8_t *pkt, int len, char *plain) {
  const uint8_t *nonce = pkt + 5, *tag = pkt + 13, *ct = pkt + 21;
  int n = len - 21;
  uint8_t in[10], h[32];
  in[0] = 'M'; memcpy(in + 1, nonce, 8);
  hmac2(in, 9, ct, n, h);
  uint8_t diff = 0;
  for (int i = 0; i < 8; i++) diff |= h[i] ^ tag[i];
  if (diff) return false;
  in[0] = 'E';
  for (int i = 0; i < n; i++) {
    if (i % 32 == 0) { in[9] = (uint8_t)(i / 32); hmac2(in, 10, nullptr, 0, h); }
    plain[i] = ct[i] ^ h[i % 32];
  }
  plain[n] = 0;
  return true;
}

static uint8_t lastPct = 255;
static void onProgress(int done, int total) {
  uint8_t pct = total > 0 ? (uint8_t)((uint64_t)done * 100 / total) : 0;
  if (pct == lastPct || (pct % 4 && pct != 100)) return;
  lastPct = pct;
  sendStatus(OTA_DOWNLOADING, pct, 0, 1);
}

static void runUpdate() {
  static char plain[232];
  int len = otaLen;
  if (!openUpdate(otaPkt, len, plain)) { Serial.println("[ota] command not signed with our key - ignored"); otaPending = false; return; }
  const char *ssid = plain;
  const char *pass = ssid + strlen(ssid) + 1;
  const char *url  = pass + strlen(pass) + 1;
  if (url >= plain + len - 21) { otaPending = false; return; }
  Serial.printf("[ota] update from %s\n", url);

  sendStatus(OTA_JOINING, 0, 0, 4);
  if (strncmp(url, "http://", 7) != 0) {                  // https does not fit this chip comfortably
    sendStatus(OTA_FAILED, 0, -102, 6);
    otaPending = false; return;
  }

  WiFi.begin(ssid, pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[ota] could not join Wi-Fi");
    WiFi.disconnect();
    delay(200);
    if (channel) wifi_set_channel(channel);
    sendStatus(OTA_FAILED, 0, -103, 6);
    otaPending = false; return;
  }
  Serial.print("[ota] on Wi-Fi, ");
  Serial.println(WiFi.localIP());
  sendStatus(OTA_DOWNLOADING, 0, 0, 3);

  WiFiClient client;
  ESPhttpUpdate.rebootOnUpdate(false);
  ESPhttpUpdate.onProgress(onProgress);
  ESPhttpUpdate.setClientTimeout(15000);
  lastPct = 255;
  t_httpUpdate_return r = ESPhttpUpdate.update(client, url);
  if (r == HTTP_UPDATE_OK) {
    Serial.println("[ota] done, restarting");
    sendStatus(OTA_DONE, 100, 0, 8);
    delay(200);
    ESP.restart();
  }
  int err = r == HTTP_UPDATE_NO_UPDATES ? -104 : ESPhttpUpdate.getLastError();
  Serial.printf("[ota] failed (%d) %s\n", err, ESPhttpUpdate.getLastErrorString().c_str());
  sendStatus(OTA_FAILED, 0, (int16_t)err, 4);
  WiFi.disconnect();
  delay(200);
  if (channel) wifi_set_channel(channel);
  sendStatus(OTA_FAILED, 0, (int16_t)err, 4);
  memset(plain, 0, sizeof(plain));
  otaPending = false;
}

// ---- deep sleep keeps Alfred's channel in RTC memory ----
struct RtcSave { uint32_t magic; uint32_t seq; uint8_t channel; uint8_t mac[6]; uint8_t pad; };
static void rtcLoad() {
  RtcSave s;
  if (ESP.rtcUserMemoryRead(0, (uint32_t *)&s, sizeof(s)) && s.magic == SENSOR_MAGIC) {
    seq = s.seq; channel = s.channel; memcpy(alfredMac, s.mac, 6); alfredKnown = channel != 0;
  }
}
static void rtcSave() {
  RtcSave s = { SENSOR_MAGIC, seq, channel, {0}, 0 };
  memcpy(s.mac, alfredMac, 6);
  ESP.rtcUserMemoryWrite(0, (uint32_t *)&s, sizeof(s));
}

static void readAndSend() {
  float t = 0, h = 0;
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) {        // a DHT11 read can fail now and then: retry
    ok = readDHT11(&t, &h);
    if (!ok) delay(1200);                     // it must rest at least 1 s between reads
  }
  if (!ok) {                                  // still say hello, so Alfred lists the sensor and can update it
    Serial.println("[sensor] DHT11 read failed (check wiring / pin)");
    sensor_msg_t m = { SENSOR_MAGIC, 3, NO_READING, 0, ++seq, SENSOR_FW };
    sendReading(m);
    return;
  }

  t += TEMP_OFFSET_C;
  sensor_msg_t m = { SENSOR_MAGIC, 3, (int16_t)lroundf(t * 10), (uint16_t)lroundf(h * 10), ++seq, SENSOR_FW };
  sendReading(m);
  Serial.printf("[sensor] %.1f C  %.0f %%  #%lu  %s\n", t, h, (unsigned long)seq,
                ackSeen ? "Alfred answered" : "no answer from Alfred");
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.printf("[sensor] AlfredSensor %d.%02d (ESP-01S + DHT11)\n", SENSOR_FW / 100, SENSOR_FW % 100);

  WiFi.persistent(false);                     // never store Wi-Fi details in flash
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.print("[sensor] MAC address: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != 0) Serial.println("[sensor] ESP-NOW init FAILED");
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(onRecv);
  esp_now_add_peer(BROADCAST, ESP_NOW_ROLE_COMBO, 0, NULL, 0);

  if (SLEEP_SECONDS) rtcLoad();
  delay(1500);                                // the DHT11 needs a moment after power-up
}

void loop() {
  static uint32_t last = 0;
  static bool first = true;

  if (otaPending) runUpdate();

  if (first || millis() - last >= SEND_EVERY_MS) {
    first = false;
    last = millis();
    readAndSend();
    if (SLEEP_SECONDS) {
      uint32_t t0 = millis();                 // give Alfred a moment to send an update command
      while (millis() - t0 < 700 && !otaPending) delay(5);
      if (otaPending) { runUpdate(); }
      rtcSave();
      ESP.deepSleep((uint64_t)SLEEP_SECONDS * 1000000ULL);
    }
  }
  delay(20);
}
