#include "schedule.h"
#include "config.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "src/images/images.h"
#include "ui.h"
#include "iot.h"
#include "hist.h"

Rem   g_schedule[MAX_REM];
int   g_scheduleCount = 0;
float g_tapThreshold  = 0.45f;   // lighter default (was a hard 0.9)

PowerWin g_power[MAX_PWIN];       // daily power/sleep windows (empty = always on)
int      g_powerCount = 0;
int      g_ringSecs   = 10;       // doorbell/ring duration (seconds)
int      g_battDispOff   = 10;    // low-battery: force Display-Off at/below this % (0 = off)
int      g_battDeepSleep = 0;     // low-battery: force Deep-Sleep at/below this % (0 = off)
int      g_wifiMode      = 0;     // 0 = always on; 1 = sync-then-off (keep ESP-NOW)
int      g_wakeupMode    = 0;     // 1 = wake-up mode (silent "Awake?" prompt, shifts reminders on tap)
int      g_theme         = 0;     // 0 = clock-first home screen; 1 = next-reminder-first
int      g_pageSecs      = 0;     // 0 = one page; else seconds per page
char     g_otaUrl[128]   = "";
SensCfg  g_sens[MAX_SENSCFG];
int      g_sensCount     = 0;
int      g_doorbellMode  = 0;     // 0 = ring + show; 1 = silent (show only); 2 = off
int      g_autoHideSecs  = 30;    // auto-hide time for reminders that don't wait for a tap
int      g_volume        = CHIME_VOLUME;   // doorbell / default volume
float    g_tempOffset    = 0.0f;  // calibration: room temperature minus the board sensor's reading
int      g_tempUnit      = 0;     // 0 = C, 1 = F
char     g_tempSensor[13] = "";   // "" = automatic, "board", or a room sensor's MAC
int      g_showHum       = 1;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void sens_to_json(JsonArray a) {
  for (int i = 0; i < g_sensCount; i++) {
    JsonObject o = a.add<JsonObject>();
    o["name"] = g_sens[i].name; o["mac"] = g_sens[i].mac; o["disp"] = g_sens[i].disp;
  }
}

void sens_from_json(JsonVariant v) {
  if (!v.is<JsonArray>()) return;
  g_sensCount = 0;
  for (JsonObject o : v.as<JsonArray>()) {
    if (g_sensCount >= MAX_SENSCFG) break;
    const char *mac = o["mac"] | "";
    if (strlen(mac) != 12) continue;
    SensCfg &s = g_sens[g_sensCount++];
    strncpy(s.name, o["name"] | "", sizeof(s.name) - 1); s.name[sizeof(s.name) - 1] = 0;
    strncpy(s.mac, mac, sizeof(s.mac) - 1); s.mac[sizeof(s.mac) - 1] = 0;
    s.disp = (uint8_t)clampi(o["disp"] | 0, 0, SENS_SLOTS);
  }
}

void layout_to_json(JsonArray a) {
  for (int t = 0; t < LAYOUT_COUNT; t++) {
    JsonArray th = a.add<JsonArray>();
    for (int i = 0; i < EL_COUNT; i++) {
      const UiElem &u = g_layout[t][i];
      JsonArray e = th.add<JsonArray>();
      e.add(u.x); e.add(u.y); e.add(u.size); e.add(u.show); e.add(u.color);
    }
  }
}

void layout_from_json(JsonVariant v) {
  if (!v.is<JsonArray>()) return;
  for (int t = 0; t < LAYOUT_COUNT; t++) for (int i = 0; i < EL_COUNT; i++) {
    JsonVariant e = v[t][i];
    if (!e.is<JsonArray>() || e.size() < 4) continue;      // older configs: fewer screens / no colour
    UiElem &u = g_layout[t][i];
    u.x = (int16_t)clampi(e[0] | (int)u.x, 0, LCD_W);
    u.y = (int16_t)clampi(e[1] | (int)u.y, 0, LCD_H - 8);
    u.size = (uint8_t)clampi(e[2] | (int)u.size, 8, 240);
    u.show = (e[3] | 1) ? 1 : 0;
    if (e.size() >= 5) u.color = (uint32_t)(e[4] | (long)u.color) & 0xFFFFFF;
  }
}

// History entries are filed under an id, so a reminder keeps its history when the list is
// reordered or another one is deleted. New items arrive with id 0 and get the next free one.
void ids_fix() {
  uint16_t mx = 0;
  for (int i = 0; i < g_scheduleCount; i++) if (g_schedule[i].id > mx) mx = g_schedule[i].id;
  for (int i = 0; i < g_counterCount; i++)  if (g_counters[i].id > mx) mx = g_counters[i].id;
  for (int i = 0; i < g_scheduleCount; i++) {
    bool bad = g_schedule[i].id == 0;
    for (int j = 0; j < i && !bad; j++) bad = g_schedule[j].id == g_schedule[i].id;
    if (bad) g_schedule[i].id = ++mx;
  }
  for (int i = 0; i < g_counterCount; i++) {
    bool bad = g_counters[i].id == 0;
    for (int j = 0; j < g_scheduleCount && !bad; j++) bad = g_schedule[j].id == g_counters[i].id;
    for (int j = 0; j < i && !bad; j++) bad = g_counters[j].id == g_counters[i].id;
    if (bad) g_counters[i].id = ++mx;
  }
}

void rem_from_json(Rem &r, JsonObject o) {
  r.id  = (uint16_t)clampi(o["id"] | 0, 0, 65535);
  r.btn = (uint8_t)clampi(o["btn"] | 0, 0, MAX_BTNS);
  r.hour = clampi(o["h"] | 0, 0, 23); r.minute = clampi(o["m"] | 0, 0, 59);
  strncpy(r.name,  o["name"]  | "",     sizeof(r.name)  - 1); r.name[sizeof(r.name) - 1]   = 0;
  strncpy(r.sound, o["sound"] | "",     sizeof(r.sound) - 1); r.sound[sizeof(r.sound) - 1] = 0;
  strncpy(r.icon,  o["icon"]  | "milk", sizeof(r.icon)  - 1); r.icon[sizeof(r.icon) - 1]   = 0;
  r.repeatMin = (uint16_t)clampi(o["rep"] | 0, 0, 1440);
  int u = o["until"] | -1;
  r.until = (u == -2) ? -2 : (u < 0 || u > 1439) ? -1 : (int16_t)u;   // -2 = forever, -1 = end of day
  r.snd  = (uint8_t)clampi(o["snd"] | 0, 0, 2);
  r.wait = (o["wait"] | 1) ? 1 : 0;
  r.showSecs = (uint16_t)clampi(o["secs"] | 0, 0, 300);
  r.vol = (uint8_t)clampi(o["vol"] | g_volume, 0, 100);
  r.bulbMask = (uint16_t)clampi(o["bulbs"] | 0, 0, 0xFFFF);
  r.bulbAct  = (uint8_t)clampi(o["bact"] | 0, 0, 2);
  r.bulbMin  = (uint16_t)clampi(o["bmin"] | 0, 0, 1440);
  r.bulbMode = (uint8_t)clampi(o["bmode"] | 0, 0, 2);
  r.bulbRGB  = (uint32_t)(o["bcol"] | 0xFFB446L) & 0xFFFFFF;
  r.bulbTemp = (uint16_t)clampi(o["btemp"] | 2700, 2200, 6500);
  r.bulbDim  = (uint8_t)clampi(o["bdim"] | 0, 0, 100);
}

void rem_to_json(const Rem &r, JsonObject o) {
  o["id"] = r.id; o["btn"] = r.btn;
  o["h"] = r.hour; o["m"] = r.minute;
  o["name"] = r.name; o["sound"] = r.sound; o["icon"] = r.icon;
  o["rep"] = r.repeatMin; o["until"] = r.until; o["snd"] = r.snd; o["wait"] = r.wait; o["secs"] = r.showSecs; o["vol"] = r.vol;
  o["bulbs"] = r.bulbMask; o["bact"] = r.bulbAct; o["bmin"] = r.bulbMin;
  o["bmode"] = r.bulbMode; o["bcol"] = r.bulbRGB; o["btemp"] = r.bulbTemp; o["bdim"] = r.bulbDim;
}

// How long after its start time a repeating reminder keeps repeating (minutes).
static int rem_span(const Rem &r) {
  if (!r.repeatMin) return 0;
  if (r.until == -2) return 1439;               // forever: keeps repeating right round the clock
  int s = r.hour * 60 + r.minute;
  int u = r.until < 0 ? 1439 : r.until;
  return (u - s + 1440) % 1440;                 // an "until" before the start wraps past midnight
}

bool rem_occurs(const Rem &r, int effStart, int minuteOfDay) {
  int rel = (minuteOfDay - effStart + 1440) % 1440;
  if (!r.repeatMin) return rel == 0;
  return rel <= rem_span(r) && (rel % r.repeatMin) == 0;
}

int rem_next_delta(const Rem &r, int effStart, int nowMin) {
  int rel = (nowMin - effStart + 1440) % 1440;
  if (r.repeatMin) {
    int nxt = (rel / r.repeatMin + 1) * r.repeatMin;      // next repeat strictly after now
    if (nxt <= rem_span(r) && nxt < 1440) return nxt - rel;
  }
  return 1440 - rel;                                      // back round to the start time
}

static bool pw_contains(const PowerWin &w, int m) {
  if (w.start == w.end) return false;
  if (w.start < w.end)  return m >= w.start && m < w.end;
  return m >= w.start || m < w.end;      // window wraps past midnight
}
int power_mode_now(int m) {
  for (int i = 0; i < g_powerCount; i++) if (pw_contains(g_power[i], m)) return g_power[i].mode;
  return PWR_ON;                          // uncovered hours stay on
}

struct IconEntry { const char *key; const lv_img_dsc_t *big; const lv_img_dsc_t *home; uint32_t accent; };
static const IconEntry ICONS[] = {
  {"almonds",      &img_almonds_eat,  &img_almonds_eat_h,  0xD9A066},
  {"almonds_soak", &img_almonds_soak, &img_almonds_soak_h, 0x5AC8FA},
  {"milk",         &img_milk,         &img_milk_h,         0x8AB4F8},
  {"breakfast",    &img_breakfast,    &img_breakfast_h,    0xF2C14E},
  {"salad",        &img_salad,        &img_salad_h,        0x6FCF6F},
  {"lunch",        &img_lunch,        &img_lunch_h,        0xF2994A},
  {"chaat",        &img_chaat,        &img_chaat_h,        0xE0A458},
  {"coconut",      &img_coconut,      &img_coconut_h,      0x2FD6B0},
  {"dinner",       &img_dinner,       &img_dinner_h,       0xC77DFF},
  {"doorbell",     &img_doorbell,     &img_doorbell_h,     0xFF5A5A},
};
static const int NICONS = sizeof(ICONS) / sizeof(ICONS[0]);

uint32_t icon_accent(const char *key) {
  for (int i = 0; i < NICONS; i++) if (!strcmp(ICONS[i].key, key)) return ICONS[i].accent;
  return 0x8AB4F8;
}

const void *icon_big(const char *key) {
  if (!key || !key[0]) return nullptr;       // "" -> no image, big text-only alert
  if (strchr(key, '.')) {                    // uploaded image -> canonical "L:/images/<base>.bin"
    static char p[80], base[64];             // rebuild from the base so a truncated ".bi" still resolves
    strncpy(base, key, sizeof(base) - 1); base[sizeof(base) - 1] = 0;
    char *dot = strrchr(base, '.'); if (dot) *dot = 0;
    snprintf(p, sizeof(p), "L:/images/%s.bin", base); return p;
  }
  for (int i = 0; i < NICONS; i++) if (!strcmp(ICONS[i].key, key)) return ICONS[i].big;
  return ICONS[0].big;
}
const void *icon_home(const char *key) {
  if (!key || !key[0]) return nullptr;       // "" -> no icon on the home "up next" row
  if (strchr(key, '.')) {                    // "myimg.bin" -> "L:/images/myimg_h.bin"
    static char p[80], base[64];
    strncpy(base, key, sizeof(base) - 1); base[sizeof(base) - 1] = 0;
    char *dot = strrchr(base, '.'); if (dot) *dot = 0;
    snprintf(p, sizeof(p), "L:/images/%s_h.bin", base); return p;
  }
  for (int i = 0; i < NICONS; i++) if (!strcmp(ICONS[i].key, key)) return ICONS[i].home;
  return ICONS[0].home;
}
const char *icon_keys() {
  static char buf[192]; buf[0] = 0;
  for (int i = 0; i < NICONS; i++) { strcat(buf, ICONS[i].key); if (i < NICONS - 1) strcat(buf, ","); }
  return buf;
}

static void setRem(int i, uint8_t h, uint8_t m, const char *name, const char *sound, const char *icon, uint32_t accent) {
  g_schedule[i].hour = h; g_schedule[i].minute = m; g_schedule[i].accent = accent;
  g_schedule[i].id = (uint16_t)(i + 1); g_schedule[i].btn = 0;
  g_schedule[i].repeatMin = 0; g_schedule[i].until = -1; g_schedule[i].snd = SND_LOOP; g_schedule[i].wait = 1; g_schedule[i].showSecs = 0; g_schedule[i].vol = CHIME_VOLUME;
  g_schedule[i].bulbMask = 0; g_schedule[i].bulbAct = 0; g_schedule[i].bulbMin = 0;
  g_schedule[i].bulbMode = 0; g_schedule[i].bulbRGB = 0xFFB446; g_schedule[i].bulbTemp = 2700; g_schedule[i].bulbDim = 0;
  strncpy(g_schedule[i].name,  name,  sizeof(g_schedule[i].name)  - 1); g_schedule[i].name[sizeof(g_schedule[i].name) - 1]   = 0;
  strncpy(g_schedule[i].sound, sound, sizeof(g_schedule[i].sound) - 1); g_schedule[i].sound[sizeof(g_schedule[i].sound) - 1] = 0;
  strncpy(g_schedule[i].icon,  icon,  sizeof(g_schedule[i].icon)  - 1); g_schedule[i].icon[sizeof(g_schedule[i].icon) - 1]   = 0;
}

static void loadDefaults() {
  g_powerCount = 0;          // always-on by default
  g_ringSecs   = 10;
  g_battDispOff = 10; g_battDeepSleep = 0; g_wifiMode = 0; g_wakeupMode = 0;
  g_theme = 0; g_pageSecs = 0; g_doorbellMode = 0; g_autoHideSecs = 30;
  g_volume = CHIME_VOLUME; g_tempOffset = 0; g_tempUnit = 0;
  ui_layout_defaults();
  g_scheduleCount = 10;
  setRem(0,  8,  0, "Eat soaked almonds",   "/sounds/almonds.wav",   "almonds",      0xD9A066);
  setRem(1,  8, 30, "Milk with protein",    "",                      "milk",         0x8AB4F8);
  setRem(2, 10, 30, "Breakfast",            "/sounds/breakfast.wav", "breakfast",    0xF2C14E);
  setRem(3, 12,  0, "Fruits / Salad",       "",                      "salad",        0x6FCF6F);
  setRem(4, 13, 30, "Lunch",                "/sounds/lunch.wav",     "lunch",        0xF2994A);
  setRem(5, 15,  0, "Channa / Fiber chaat", "",                      "chaat",        0xE0A458);
  setRem(6, 18,  0, "Coconut water",        "",                      "coconut",      0x2FD6B0);
  setRem(7, 19, 40, "Dinner",               "/sounds/dinner.wav",    "dinner",       0xC77DFF);
  setRem(8, 21,  0, "Soak almonds in water","/sounds/soak.wav",      "almonds_soak", 0x5AC8FA);
  setRem(9, 21, 40, "Milk with protein",    "",                      "milk",         0x8AB4F8);
}

void schedule_load() {
  File f = LittleFS.open("/config.json", "r");
  if (!f) { loadDefaults(); Serial.println("[cfg] no config.json -> defaults"); return; }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc["reminders"].is<JsonArray>()) { loadDefaults(); return; }

  g_volume     = clampi(doc["volume"] | CHIME_VOLUME, 0, 100);   // before the reminders: it is their default
  g_tempOffset = doc["tempOfs"] | 0.0f;
  g_tempUnit   = (doc["tempUnit"] | 0) ? 1 : 0;
  strncpy(g_tempSensor, doc["tempSensor"] | "", sizeof(g_tempSensor) - 1); g_tempSensor[sizeof(g_tempSensor) - 1] = 0;
  g_showHum    = (doc["showHum"] | 1) ? 1 : 0;
  g_pageSecs   = clampi(doc["pageSecs"] | 0, 0, 3600);
  sens_from_json(doc["sens"]);
  strncpy(g_otaUrl, doc["otaUrl"] | "", sizeof(g_otaUrl) - 1); g_otaUrl[sizeof(g_otaUrl) - 1] = 0;
  bulbs_from_json(doc["bulbs"]);
  strncpy(g_wizKey, doc["wizKey"] | "", sizeof(g_wizKey) - 1); g_wizKey[sizeof(g_wizKey) - 1] = 0;

  g_scheduleCount = 0;
  for (JsonObject o : doc["reminders"].as<JsonArray>()) {
    if (g_scheduleCount >= MAX_REM) break;
    Rem &r = g_schedule[g_scheduleCount++];
    rem_from_json(r, o);
    const char *ac = o["accent"] | "8AB4F8";
    r.accent = strtoul(ac, nullptr, 16);
  }
  g_tapThreshold = doc["tapG"] | 0.45f;
  if (g_tapThreshold < TAP_MIN_G) g_tapThreshold = TAP_MIN_G;   // below this, IMU noise = phantom taps

  g_powerCount = 0;                                  // power/sleep windows
  for (JsonObject o : doc["power"].as<JsonArray>()) {
    if (g_powerCount >= MAX_PWIN) break;
    PowerWin &w = g_power[g_powerCount++];
    w.start = o["s"] | 0; w.end = o["e"] | 0; w.mode = o["m"] | 0;
  }
  g_ringSecs = doc["ringSecs"] | 10;
  g_battDispOff   = doc["battOff"]  | 10;
  g_battDeepSleep = doc["battDeep"] | 0;
  g_wifiMode      = doc["wifiMode"] | 0;
  g_wakeupMode    = doc["wakeMode"] | 0;
  g_theme         = clampi(doc["theme"]    | 0, 0, 1);
  g_doorbellMode  = clampi(doc["doorbell"] | 0, 0, 2);
  g_autoHideSecs  = clampi(doc["autoSecs"] | 30, 5, 300);
  ui_layout_defaults();
  layout_from_json(doc["layout"]);
  strncpy(g_hdrText, doc["hdr"] | "UP NEXT", sizeof(g_hdrText) - 1); g_hdrText[sizeof(g_hdrText) - 1] = 0;

  btns_from_json(doc["btns"]);
  counters_from_json(doc["counters"]);

  if (g_scheduleCount == 0) loadDefaults();
  ids_fix();
  Serial.printf("[cfg] loaded %d reminders, %d power windows, ring=%ds, tapG=%.2f\n",
                g_scheduleCount, g_powerCount, g_ringSecs, g_tapThreshold);
}

bool schedule_save() {
  JsonDocument doc;
  JsonArray arr = doc["reminders"].to<JsonArray>();
  for (int i = 0; i < g_scheduleCount; i++) {
    JsonObject o = arr.add<JsonObject>();
    rem_to_json(g_schedule[i], o);
    char hex[8]; snprintf(hex, sizeof(hex), "%06X", (unsigned)(g_schedule[i].accent & 0xFFFFFF));
    o["accent"] = hex;
  }
  doc["tapG"] = g_tapThreshold;

  JsonArray pw = doc["power"].to<JsonArray>();
  for (int i = 0; i < g_powerCount; i++) {
    JsonObject o = pw.add<JsonObject>();
    o["s"] = g_power[i].start; o["e"] = g_power[i].end; o["m"] = g_power[i].mode;
  }
  doc["ringSecs"] = g_ringSecs;
  doc["battOff"]  = g_battDispOff;
  doc["battDeep"] = g_battDeepSleep;
  doc["wifiMode"] = g_wifiMode;
  doc["wakeMode"] = g_wakeupMode;
  doc["theme"]    = g_theme;
  doc["doorbell"] = g_doorbellMode;
  doc["autoSecs"] = g_autoHideSecs;
  layout_to_json(doc["layout"].to<JsonArray>());
  doc["hdr"] = g_hdrText;
  doc["volume"] = g_volume; doc["tempOfs"] = g_tempOffset; doc["tempUnit"] = g_tempUnit;
  bulbs_to_json(doc["bulbs"].to<JsonArray>());
  doc["wizKey"] = g_wizKey;
  doc["tempSensor"] = g_tempSensor; doc["showHum"] = g_showHum;
  doc["pageSecs"] = g_pageSecs; doc["otaUrl"] = g_otaUrl;
  sens_to_json(doc["sens"].to<JsonArray>());
  btns_to_json(doc["btns"].to<JsonArray>());
  counters_to_json(doc["counters"].to<JsonArray>());

  File f = LittleFS.open("/config.json", "w");
  if (!f) return false;
  serializeJson(doc, f);
  f.close();
  Serial.println("[cfg] saved config.json");
  return true;
}
