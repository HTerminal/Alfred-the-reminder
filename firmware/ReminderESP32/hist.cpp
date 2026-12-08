// Remote buttons, counters and the 15-day history (see hist.h).
// The log lives in RAM (8 bytes an entry) and is mirrored to /hist.bin: a new entry is
// appended, and the file is rewritten only when old entries are dropped.
#include "hist.h"
#include <LittleFS.h>
#include <time.h>

Btn     g_btns[MAX_BTNS];
int     g_btnCount = 0;
Counter g_counters[MAX_COUNTERS];
int     g_counterCount = 0;

struct HRec { uint32_t ts; uint16_t id; uint8_t type; uint8_t pad; };
#define HIST_MAX   2000
#define HIST_PATH  "/hist.bin"
#define CLOCK_OK   1000000000UL          // time() below this = clock not set yet
static HRec *recs = nullptr;
static int   nrec = 0;

// ------------------------------ buttons / counters config ------------------------------
static bool cleanMac(const char *in, char *out) {          // any "A1:B2-.." form -> 12 lower-case hex digits
  int n = 0;
  for (; *in; in++) {
    if (!isxdigit((unsigned char)*in)) continue;
    if (n >= 12) return false;
    out[n++] = (char)tolower((unsigned char)*in);
  }
  out[n] = 0;
  return n == 12;
}

void btns_to_json(JsonArray a) {
  for (int i = 0; i < g_btnCount; i++) {
    JsonObject o = a.add<JsonObject>();
    o["name"] = g_btns[i].name; o["mac"] = g_btns[i].mac;
  }
}

void btns_from_json(JsonVariant v) {
  if (!v.is<JsonArray>()) return;
  g_btnCount = 0;
  for (JsonObject o : v.as<JsonArray>()) {
    if (g_btnCount >= MAX_BTNS) break;
    Btn &b = g_btns[g_btnCount];
    // a row with a bad MAC is kept (as an unusable button) so reminder -> button numbers don't shift
    if (!cleanMac(o["mac"] | "", b.mac)) b.mac[0] = 0;
    strncpy(b.name, o["name"] | "Button", sizeof(b.name) - 1); b.name[sizeof(b.name) - 1] = 0;
    g_btnCount++;
  }
}

void counters_to_json(JsonArray a) {
  for (int i = 0; i < g_counterCount; i++) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = g_counters[i].id; o["name"] = g_counters[i].name; o["btn"] = g_counters[i].btn;
  }
}

void counters_from_json(JsonVariant v) {
  if (!v.is<JsonArray>()) return;
  g_counterCount = 0;
  for (JsonObject o : v.as<JsonArray>()) {
    if (g_counterCount >= MAX_COUNTERS) break;
    Counter &c = g_counters[g_counterCount++];
    c.id = (uint16_t)(o["id"] | 0);
    int b = o["btn"] | 0; c.btn = (uint8_t)(b < 0 || b > MAX_BTNS ? 0 : b);
    strncpy(c.name, o["name"] | "Counter", sizeof(c.name) - 1); c.name[sizeof(c.name) - 1] = 0;
  }
}

int btn_find(const char *mac) {
  for (int i = 0; i < g_btnCount; i++) if (g_btns[i].mac[0] && !strcasecmp(g_btns[i].mac, mac)) return i;
  return -1;
}

// recently heard presses, so the web page can offer "Add" for a button that was just pressed
static struct { char mac[13]; uint32_t at; } heard[6];
void btn_heard(const char *mac) {
  int slot = 0;
  for (int i = 0; i < 6; i++) {
    if (!strcmp(heard[i].mac, mac)) { slot = i; break; }
    if (heard[i].at < heard[slot].at) slot = i;            // else reuse the oldest
  }
  strncpy(heard[slot].mac, mac, 12); heard[slot].mac[12] = 0;
  heard[slot].at = millis() | 1;
}

void btn_heard_json(JsonArray out) {
  for (int i = 0; i < 6; i++) {
    if (!heard[i].at || millis() - heard[i].at > 120000UL) continue;
    JsonObject o = out.add<JsonObject>();
    o["mac"] = heard[i].mac; o["ago"] = (millis() - heard[i].at) / 1000; o["known"] = btn_find(heard[i].mac) >= 0;
  }
}

// ------------------------------ history ------------------------------
static void rewrite() {
  File f = LittleFS.open(HIST_PATH, "w");
  if (!f) return;
  f.write((const uint8_t *)recs, (size_t)nrec * sizeof(HRec));
  f.close();
}

static bool dropOld(uint32_t now) {                         // true if anything was removed
  if (now < CLOCK_OK) return false;
  uint32_t cut = now - (uint32_t)HIST_DAYS * 86400UL;
  int k = 0;
  while (k < nrec && recs[k].ts < cut) k++;
  if (!k) return false;
  memmove(recs, recs + k, (size_t)(nrec - k) * sizeof(HRec));
  nrec -= k;
  return true;
}

void hist_begin() {
  nrec = 0;
  if (!recs) recs = (HRec *)malloc(HIST_MAX * sizeof(HRec));
  if (!recs) { Serial.println("[hist] no memory"); return; }
  File f = LittleFS.open(HIST_PATH, "r");
  if (f) {
    size_t sz = f.size(), cap = HIST_MAX * sizeof(HRec);
    size_t skip = sz > cap ? sz - cap : 0;                  // an over-long file: keep the newest part
    skip -= skip % sizeof(HRec);
    f.seek(skip);
    int rd = f.read((uint8_t *)recs, cap);
    nrec = rd > 0 ? rd / (int)sizeof(HRec) : 0;
    f.close();
  }
  if (dropOld((uint32_t)time(nullptr))) rewrite();
  Serial.printf("[hist] %d entries\n", nrec);
}

void hist_add(uint16_t id, uint8_t type) {
  uint32_t now = (uint32_t)time(nullptr);
  if (!recs || !id || now < CLOCK_OK) return;
  bool rw = false;
  // an extra day of slack, so the file is rewritten about once a day and not on every entry
  if (nrec && recs[0].ts + (uint32_t)(HIST_DAYS + 1) * 86400UL < now) rw = dropOld(now);
  if (nrec >= HIST_MAX) {                                   // full: drop the oldest quarter
    int k = HIST_MAX / 4;
    memmove(recs, recs + k, (size_t)(nrec - k) * sizeof(HRec));
    nrec -= k; rw = true;
  }
  HRec r = { now, id, type, 0 };
  recs[nrec++] = r;
  if (rw) { rewrite(); return; }
  File f = LittleFS.open(HIST_PATH, "a");
  if (f) { f.write((const uint8_t *)&r, sizeof(r)); f.close(); }
}

uint32_t hist_last(uint16_t id, uint8_t type) {
  for (int i = nrec - 1; i >= 0; i--) if (recs[i].id == id && recs[i].type == type) return recs[i].ts;
  return 0;
}

int hist_count_since(uint16_t id, uint8_t type, uint32_t since) {
  int n = 0;
  for (int i = nrec - 1; i >= 0; i--) if (recs[i].id == id && recs[i].type == type && recs[i].ts >= since) n++;
  return n;
}

uint32_t hist_today_start() {
  time_t now = time(nullptr);
  struct tm t; localtime_r(&now, &t);
  t.tm_hour = t.tm_min = t.tm_sec = 0;
  return (uint32_t)mktime(&t);
}

void hist_json(uint16_t id, JsonArray out, int max) {
  uint32_t cut = (uint32_t)time(nullptr);
  cut = cut > CLOCK_OK ? cut - (uint32_t)HIST_DAYS * 86400UL : 0;
  for (int i = nrec - 1; i >= 0 && max > 0; i--) {
    if (recs[i].id != id || recs[i].ts < cut) continue;
    JsonArray e = out.add<JsonArray>();
    e.add(recs[i].ts); e.add(recs[i].type);
    max--;
  }
}
