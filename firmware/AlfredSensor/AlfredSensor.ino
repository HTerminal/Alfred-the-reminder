// =====================================================================
//  AlfredSensor  -  room temperature / humidity sensor for Alfred
//  Board : ESP-01S (ESP8266) on the usual "ESP-01S DHT11" module
//          (DHT11 data on GPIO2).
//
//  Every SEND_EVERY_MS it reads the DHT11 and broadcasts the reading over
//  ESP-NOW. Alfred picks it up by itself (web page: Automation -> Room
//  sensor) and shows it on the display instead of its own warm board
//  sensor. No Wi-Fi password, no pairing.
//
//  Build:  FQBN esp8266:esp8266:generic   (1 MB flash)
//  Flash:  the ESP-01S must be in programming mode (GPIO0 held LOW at
//          power-up - the switch / button on the USB programmer).
//  No library needed: the DHT11 is read directly below.
// =====================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <espnow.h>
extern "C" {
#include <user_interface.h>
}

#define DHT_PIN        2              // DHT11 data pin on the ESP-01S DHT11 module
#define SENSOR_MAGIC   0xA1F45E01UL   // must match SENSOR_MAGIC in the display's config.h
#define SEND_EVERY_MS  30000UL
#define TEMP_OFFSET_C  0.0f           // add/subtract to trim the reading if needed

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t  cmd;      // 3 = reading
  int16_t  t10;      // temperature, 0.1 C
  uint16_t h10;      // relative humidity, 0.1 %
  uint32_t seq;      // counts up with every reading
} sensor_msg_t;

static uint8_t  BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint32_t seq = 0;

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

// Alfred sits on whatever channel the home Wi-Fi uses, so send on all of them.
static void broadcast(const sensor_msg_t &m) {
  for (int ch = 1; ch <= 13; ch++) {
    wifi_set_channel(ch);
    delay(4);
    esp_now_send(BROADCAST, (uint8_t *)&m, sizeof(m));
    delay(6);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("[sensor] AlfredSensor (ESP-01S + DHT11)");

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.print("[sensor] MAC address: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != 0) Serial.println("[sensor] ESP-NOW init FAILED");
  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  esp_now_add_peer(BROADCAST, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);

  delay(1500);                                // the DHT11 needs a moment after power-up
}

void loop() {
  static uint32_t last = 0;
  static bool first = true;
  if (!first && millis() - last < SEND_EVERY_MS) { delay(50); return; }
  first = false;
  last = millis();

  float t = 0, h = 0;
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) {        // a DHT11 read can fail now and then: retry
    ok = readDHT11(&t, &h);
    if (!ok) delay(1200);                     // it must rest at least 1 s between reads
  }
  if (!ok) { Serial.println("[sensor] DHT11 read failed (check wiring / pin)"); return; }

  t += TEMP_OFFSET_C;
  sensor_msg_t m = { SENSOR_MAGIC, 3, (int16_t)lroundf(t * 10), (uint16_t)lroundf(h * 10), ++seq };
  broadcast(m);
  Serial.printf("[sensor] %.1f C  %.0f %%  sent (#%lu)\n", t, h, (unsigned long)seq);
}
