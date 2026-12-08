// Automation / IoT: WiZ bulbs over the local network.
//
// WiZ lights listen on UDP 38899 for small JSON messages:
//   {"method":"setPilot","params":{"state":true}}   -> {"method":"setPilot","result":{"success":true}}
//   {"method":"getPilot","params":{}}               -> {"method":"getPilot","result":{"mac":"..","state":true,..}}
// A broadcast getPilot is answered by every bulb, which is how the scan finds them.
// UDP can drop, so each command is sent a few times until the bulb acknowledges it.
#include "iot.h"
#include "schedule.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <time.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>

Bulb g_bulbs[MAX_BULBS];
int  g_bulbCount = 0;
char g_wizKey[33] = "";

struct BulbRt {
  uint8_t  tries;        // sends left for the queued command (0 = nothing queued)
  bool     on;           // the queued command
  uint32_t next;         // millis() of the next send
  uint32_t queuedAt;     // give up if it can't go out for a while (Wi-Fi down)
  bool     revertSet;    // a "switch back" is scheduled
  bool     revertOn;
  uint32_t revertAt;
  int8_t   state;        // last reported state: -1 unknown, 0 off, 1 on
  uint32_t seen;         // millis() of the last answer (0 = never)
  BulbLook look;         // colour / brightness that goes with a queued "on"
  uint8_t  rDim; uint16_t rTemp; uint32_t rRgb; bool rIsRgb;   // what the bulb last reported
  int16_t  err;          // error code of the last refused command (0 = none; -32602 unsigned, -32605 bad signature)
};
static BulbRt  rt[MAX_BULBS];
static WiFiUDP udp;
static bool    udpUp = false;
static uint32_t lastSweep = 0;

static const char GET_PILOT[] = "{\"method\":\"getPilot\",\"params\":{}}";
#define SEND_TRIES     4
#define SEND_GAP_MS    350
#define SEND_GIVEUP_MS 90000UL
#define SWEEP_MS       300000UL      // re-find the bulbs every 5 min (their IPs can change)

// ------------------------------ config ------------------------------
void bulbs_to_json(JsonArray a) {
  for (int i = 0; i < g_bulbCount; i++) {
    JsonObject o = a.add<JsonObject>();
    o["name"] = g_bulbs[i].name; o["ip"] = g_bulbs[i].ip; o["mac"] = g_bulbs[i].mac;
  }
}

void bulbs_from_json(JsonVariant v) {
  if (!v.is<JsonArray>()) return;
  char oldIp[MAX_BULBS][16]; int oldCount = g_bulbCount;
  for (int i = 0; i < oldCount; i++) strcpy(oldIp[i], g_bulbs[i].ip);
  g_bulbCount = 0;
  for (JsonObject o : v.as<JsonArray>()) {
    if (g_bulbCount >= MAX_BULBS) break;
    IPAddress ip;
    if (!ip.fromString(o["ip"] | "")) continue;            // skip rows without a usable address
    Bulb &b = g_bulbs[g_bulbCount++];
    strncpy(b.name, o["name"] | "Bulb", sizeof(b.name) - 1); b.name[sizeof(b.name) - 1] = 0;
    strncpy(b.ip,   o["ip"]   | "",     sizeof(b.ip)   - 1); b.ip[sizeof(b.ip) - 1]     = 0;
    strncpy(b.mac,  o["mac"]  | "",     sizeof(b.mac)  - 1); b.mac[sizeof(b.mac) - 1]   = 0;
  }
  bool same = oldCount == g_bulbCount;                     // an unchanged list keeps its running timers
  for (int i = 0; same && i < g_bulbCount; i++) same = !strcmp(oldIp[i], g_bulbs[i].ip);
  if (same) return;
  memset(rt, 0, sizeof(rt));                               // indexes changed: drop queued work
  for (int i = 0; i < MAX_BULBS; i++) rt[i].state = -1;
  lastSweep = 0;
}

// ------------------------------ transport ------------------------------
static bool netUp() {
  if (WiFi.status() != WL_CONNECTED) {
    if (udpUp) { udp.stop(); udpUp = false; }              // reopen the socket after a reconnect
    return false;
  }
  if (!udpUp) udpUp = udp.begin(WIZ_PORT);
  return udpUp;
}

static IPAddress broadcastIp() {
  IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask(), b;
  for (int k = 0; k < 4; k++) b[k] = ip[k] | (uint8_t)~mask[k];
  return b;
}

static bool onLan(const IPAddress &a) {
  IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
  for (int k = 0; k < 4; k++) if ((a[k] & mask[k]) != (ip[k] & mask[k])) return false;
  return true;
}

static void sendTo(const IPAddress &ip, const char *msg) {
  if (!udp.beginPacket(ip, WIZ_PORT)) return;
  udp.write((const uint8_t *)msg, strlen(msg));
  udp.endPacket();
}

// g_wizKey (32 hex digits) -> 16 raw bytes; false when no usable key is set
static bool keyBytes(uint8_t *out) {
  if (strlen(g_wizKey) != 32) return false;
  for (int i = 0; i < 16; i++) {
    char h[3] = { g_wizKey[i * 2], g_wizKey[i * 2 + 1], 0 }, *end;
    out[i] = (uint8_t)strtoul(h, &end, 16);
    if (*end) return false;
  }
  return true;
}

// Signed form (firmware 1.38+): params gain "sigTs" (unix seconds, so the clock must be
// right) and the message carries hmac = base64(HMAC-SHA256(key, compact params JSON)).
static void sendState(const IPAddress &ip, bool on, const BulbLook *lk) {
  char params[128], msg[300];
  int n = snprintf(params, sizeof(params), "{\"state\":%s", on ? "true" : "false");
  if (on && lk) {                                          // colour / white / brightness ride along with "on"
    if (lk->mode == 2 && (lk->rgb & 0xFFFFFF))
      n += snprintf(params + n, sizeof(params) - n, ",\"r\":%u,\"g\":%u,\"b\":%u",
                    (unsigned)((lk->rgb >> 16) & 255), (unsigned)((lk->rgb >> 8) & 255), (unsigned)(lk->rgb & 255));
    else if (lk->mode == 1)
      n += snprintf(params + n, sizeof(params) - n, ",\"temp\":%u", (unsigned)constrain(lk->temp, 2200, 6500));
    if (lk->dim) n += snprintf(params + n, sizeof(params) - n, ",\"dimming\":%u", (unsigned)constrain(lk->dim, 10, 100));
  }
  uint8_t key[16];
  if (!keyBytes(key)) {
    snprintf(msg, sizeof(msg), "{\"method\":\"setPilot\",\"params\":%s}}", params);
    sendTo(ip, msg);
    return;
  }
  snprintf(params + n, sizeof(params) - n, ",\"sigTs\":%lu}", (unsigned long)time(nullptr));
  uint8_t dig[32]; unsigned char b64[48]; size_t bn = 0;
  if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, sizeof(key),
                      (const unsigned char *)params, strlen(params), dig)) return;
  if (mbedtls_base64_encode(b64, sizeof(b64) - 1, &bn, dig, sizeof(dig))) return;
  b64[bn] = 0;
  snprintf(msg, sizeof(msg), "{\"method\":\"setPilot\",\"env\":\"pro\",\"params\":%s,\"hmac\":\"%s\"}", params, (const char *)b64);
  sendTo(ip, msg);
}

// Read every waiting answer. Keeps each saved bulb's state / address fresh; when `found`
// is given (a scan) every bulb that answers with a MAC is also listed there.
static void pump(JsonArray *found) {
  bool changed = false;
  while (udp.parsePacket() > 0) {
    char buf[384];
    int len = udp.read((uint8_t *)buf, sizeof(buf) - 1);
    if (len <= 0) continue;
    buf[len] = 0;
    String from = udp.remoteIP().toString();
    JsonDocument d;
    if (deserializeJson(d, buf)) continue;
    JsonObject res = d["result"];
    JsonObject er  = d["error"];
    if (!er.isNull()) {                                    // the bulb refused a command: stop retrying, tell the page why
      for (int i = 0; i < g_bulbCount; i++) if (from == g_bulbs[i].ip) {
        rt[i].err = (int16_t)(er["code"] | -1); rt[i].tries = 0; rt[i].seen = millis();
        Serial.printf("[iot] %s refused: %d %s\n", g_bulbs[i].name, (int)rt[i].err, (const char *)(er["message"] | ""));
      }
      continue;
    }
    if (res.isNull()) continue;                            // not an answer (e.g. a bulb's own broadcast)
    const char *mac = res["mac"] | "";
    const char *method = d["method"] | "";

    int idx = -1;
    if (mac[0]) for (int i = 0; i < g_bulbCount; i++) if (!strcasecmp(g_bulbs[i].mac, mac)) { idx = i; break; }
    if (idx < 0) for (int i = 0; i < g_bulbCount; i++) if (from == g_bulbs[i].ip) { idx = i; break; }
    if (idx >= 0) {
      Bulb &b = g_bulbs[idx]; BulbRt &r = rt[idx];
      r.seen = millis();
      if (res["state"].is<bool>()) r.state = res["state"].as<bool>() ? 1 : 0;
      if (res["dimming"].is<int>()) r.rDim = (uint8_t)res["dimming"].as<int>();
      if (res["temp"].is<int>()) { r.rTemp = (uint16_t)res["temp"].as<int>(); r.rIsRgb = false; }
      else if (res["r"].is<int>()) {
        r.rRgb = ((uint32_t)(res["r"] | 0) << 16) | ((uint32_t)(res["g"] | 0) << 8) | (uint32_t)(res["b"] | 0);
        r.rIsRgb = true;
      }
      if (!strcmp(method, "setPilot") && (res["success"] | false)) { r.tries = 0; r.err = 0; r.state = r.on ? 1 : 0; }
      if (mac[0] && !b.mac[0]) { strncpy(b.mac, mac, sizeof(b.mac) - 1); b.mac[sizeof(b.mac) - 1] = 0; changed = true; }
      if (mac[0] && from != b.ip) {                        // same bulb, new address from the router
        strncpy(b.ip, from.c_str(), sizeof(b.ip) - 1); b.ip[sizeof(b.ip) - 1] = 0; changed = true;
        Serial.printf("[iot] %s moved to %s\n", b.name, b.ip);
      }
    }
    if (found && mac[0]) {
      bool dup = false;
      for (JsonObject o : *found) if (!strcasecmp(o["mac"] | "", mac)) { dup = true; break; }
      if (!dup) {
        JsonObject o = found->add<JsonObject>();
        o["ip"] = from; o["mac"] = mac;
        if (res["state"].is<bool>()) o["on"] = res["state"].as<bool>();
      }
    }
  }
  if (changed) schedule_save();                            // remember the learned MAC / new address
}

static void queueCmd(int i, bool on, const BulbLook *look = nullptr) {
  BulbRt &r = rt[i];
  r.err = 0;
  if (look) r.look = *look; else memset(&r.look, 0, sizeof(r.look));
  r.on = on; r.tries = SEND_TRIES; r.next = millis(); r.queuedAt = millis();
}

// ------------------------------ api ------------------------------
bool iot_busy() {
  for (int i = 0; i < g_bulbCount; i++) if (rt[i].tries) return true;
  return false;
}

void iot_trigger(uint16_t mask, bool on, uint32_t revertSecs, const BulbLook *look) {
  for (int i = 0; i < g_bulbCount; i++) {
    if (!(mask & (1u << i))) continue;
    queueCmd(i, on, look);
    rt[i].revertSet = revertSecs > 0;
    rt[i].revertOn  = !on;
    rt[i].revertAt  = millis() + revertSecs * 1000UL;
    Serial.printf("[iot] %s -> %s%s\n", g_bulbs[i].name, on ? "on" : "off", revertSecs ? " (will switch back)" : "");
  }
}

void iot_loop() {
  uint32_t now = millis();
  for (int i = 0; i < g_bulbCount; i++) {                  // timers run even while Wi-Fi is down
    BulbRt &r = rt[i];
    if (r.revertSet && (int32_t)(now - r.revertAt) >= 0) { r.revertSet = false; queueCmd(i, r.revertOn); }
    if (r.tries && now - r.queuedAt > SEND_GIVEUP_MS) {
      r.tries = 0;
      Serial.printf("[iot] %s: gave up, no network\n", g_bulbs[i].name);
    }
  }
  if (!netUp()) return;
  pump(nullptr);
  for (int i = 0; i < g_bulbCount; i++) {
    BulbRt &r = rt[i];
    if (!r.tries || (int32_t)(now - r.next) < 0) continue;
    IPAddress ip;
    if (ip.fromString(g_bulbs[i].ip)) sendState(ip, r.on, &r.look);
    r.tries--; r.next = now + SEND_GAP_MS;
  }
  if (g_bulbCount && (lastSweep == 0 || now - lastSweep > SWEEP_MS)) {
    lastSweep = now ? now : 1;
    sendTo(broadcastIp(), GET_PILOT);                      // answers refresh state + follow moved bulbs
  }
}

bool iot_set_ip(const char *ipStr, bool on, const BulbLook *look) {
  IPAddress ip;
  if (!netUp() || !ip.fromString(ipStr) || !onLan(ip)) return false;
  sendState(ip, on, look);
  for (int i = 0; i < g_bulbCount; i++) if (!strcmp(g_bulbs[i].ip, ipStr)) {
    queueCmd(i, on, look); rt[i].next = millis() + SEND_GAP_MS;  // saved bulb: keep retrying until it acks
    rt[i].revertSet = false;                               // a manual switch cancels a pending switch-back
    return true;
  }
  delay(120); sendState(ip, on, look);                           // not saved yet: just send it twice
  return true;
}

void iot_scan(JsonArray out) {
  if (!netUp()) return;
  IPAddress bc = broadcastIp();
  uint32_t t0 = millis(), lastTx = 0; int sent = 0;
  while (millis() - t0 < 1300) {
    if (sent < 3 && (sent == 0 || millis() - lastTx >= 300)) { sendTo(bc, GET_PILOT); lastTx = millis(); sent++; }
    pump(&out);
    delay(10);
  }
}

void iot_status(JsonArray out) {
  uint32_t t0 = millis();
  if (netUp()) {
    for (int i = 0; i < g_bulbCount; i++) { IPAddress ip; if (ip.fromString(g_bulbs[i].ip)) sendTo(ip, GET_PILOT); }
    while (millis() - t0 < 450) { pump(nullptr); delay(10); }
  }
  for (int i = 0; i < g_bulbCount; i++) {
    JsonObject o = out.add<JsonObject>();
    bool online = rt[i].seen && (int32_t)(rt[i].seen - t0) >= 0;
    o["ip"] = g_bulbs[i].ip;
    o["online"] = online;
    if (rt[i].err) o["err"] = rt[i].err;
    if (online && rt[i].state >= 0) o["on"] = rt[i].state == 1;
    if (online && rt[i].rDim) o["dim"] = rt[i].rDim;
    if (online && rt[i].rIsRgb) o["col"] = rt[i].rRgb; else if (online && rt[i].rTemp) o["temp"] = rt[i].rTemp;
  }
}
