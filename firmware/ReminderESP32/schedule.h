#pragma once
#include <lvgl.h>
#include <ArduinoJson.h>

// Runtime, web-editable schedule (loaded from /config.json, else built-in default).
#define MAX_REM 24

struct Rem {
  uint16_t id;           // stable number for the history log (0 = not given yet; see ids_fix)
  uint8_t  btn;          // "done" button: 1 + index into g_btns (hist.h), 0 = none
  uint8_t  hour, minute;
  char     name[32];
  char     sound[44];    // "/sounds/x.wav" or "" (chime only)
  char     icon[32];     // icon key: built-in name, or uploaded "<file>.bin" (needs room for the full name)
  uint32_t accent;       // 0xRRGGBB
  uint16_t repeatMin;    // 0 = once a day; else repeat every N minutes from hour:minute ...
  int16_t  until;        // ... up to this minute-of-day (-1 = end of the day, 23:59; -2 = forever, round the clock)
  uint8_t  snd;          // AlertSound: 0 = ring until dismissed, 1 = ring once, 2 = silent (display only)
  uint8_t  wait;         // 1 = stay on screen until tapped; 0 = hide by itself after showSecs
  uint16_t showSecs;     // wait=0: seconds the reminder stays on the display (0 = g_autoHideSecs)
  uint8_t  vol;          // playback volume for this reminder, 0..100 (see audio_set_volume)
  uint16_t bulbMask;     // smart bulbs this reminder switches (bit i = g_bulbs[i], see iot.h)
  uint8_t  bulbAct;      // 0 = leave the bulbs alone, 1 = turn them on, 2 = turn them off
  uint16_t bulbMin;      // switch them back after this many minutes (0 = leave them)
  uint8_t  bulbMode;     // turning on: 0 = as the bulb was, 1 = white (bulbTemp), 2 = colour (bulbRGB)
  uint32_t bulbRGB;      // 0xRRGGBB
  uint16_t bulbTemp;     // kelvin, 2200..6500
  uint8_t  bulbDim;      // brightness 10..100 %, 0 = as the bulb was
};
enum AlertSound { SND_LOOP, SND_ONCE, SND_SILENT };

extern Rem   g_schedule[MAX_REM];
extern int   g_scheduleCount;
extern float g_tapThreshold;   // accel jerk (g) to count as a tap; lower = lighter tap

// Web-configurable daily POWER schedule: time windows that each pick a display/sleep mode.
#define MAX_PWIN 12
struct PowerWin { uint16_t start; uint16_t end; uint8_t mode; };  // minutes-of-day [start,end); mode = PowerMode
extern PowerWin g_power[MAX_PWIN];
extern int      g_powerCount;
extern int      g_ringSecs;      // doorbell/ring duration in seconds
extern int      g_battDispOff;   // force Display-Off at/below this battery % (0 = disabled)
extern int      g_battDeepSleep; // force Deep-Sleep (light sleep) at/below this % (0 = disabled)
extern int      g_wifiMode;      // 0 = WiFi always on; 1 = sync time at boot then disconnect (keep ESP-NOW)
extern int      g_wakeupMode;    // 1 = silent "Awake?" prompt; tap shifts the day's reminders to wake time

extern int      g_theme;         // home screen: 0 = big clock + small "up next"; 1 = big "up next" + small clock
extern int      g_pageSecs;      // 0 = only the page picked by g_theme; else switch between the two pages every N seconds
extern char     g_otaUrl[128];   // last sensor-update address used on the web page
// Room sensors the user has named / put on the display. A sensor on the display uses one
// of the SENS_SLOTS movable "Sensor" items of the screen designer.
#define MAX_SENSCFG 8
#define SENS_SLOTS  4
struct SensCfg { char name[16]; char mac[13]; uint8_t disp; };   // disp: 0 = web page only, 1..SENS_SLOTS = display item
extern SensCfg  g_sens[MAX_SENSCFG];
extern int      g_sensCount;
void sens_to_json(JsonArray a);
void sens_from_json(JsonVariant v);
extern int      g_doorbellMode;  // 0 = ring + show; 1 = show only (silent); 2 = doorbell off entirely
extern int      g_volume;        // doorbell / default volume, 0..100
extern float    g_tempOffset;    // added to the board sensor's reading (deg C) to approximate room temperature
extern char     g_tempSensor[13]; // temperature source: "" = a room sensor when one is heard, else the board; "board"; or a sensor's MAC
extern int      g_showHum;       // 1 = add the room sensor's humidity after the temperature
extern int      g_tempUnit;      // 0 = Celsius, 1 = Fahrenheit
extern int      g_autoHideSecs;  // reminders with wait=0 leave the screen after this many seconds

// Reminder <-> JSON (shared by /config.json and the web API). Accent is handled by the caller.
void rem_from_json(Rem &r, JsonObject o);
void rem_to_json(const Rem &r, JsonObject o);

// Recurrence maths. `effStart` is the reminder's (possibly wake-shifted) first minute-of-day.
bool rem_occurs(const Rem &r, int effStart, int minuteOfDay);        // does it fire at that minute?
int  rem_next_delta(const Rem &r, int effStart, int nowMin);          // minutes to its next firing (1..1440)

// Home-screen layout (g_layout in ui.h) <-> JSON: [[ [x,y,size,show] x6 ] x2 themes]
void layout_to_json(JsonArray a);
void layout_from_json(JsonVariant v);   // missing / malformed entries keep their current value

int power_mode_now(int minutesOfDay);   // PowerMode active at that minute-of-day (PWR_ON if uncovered)

void ids_fix();            // give every reminder and counter its own non-zero id
void schedule_load();      // /config.json -> g_schedule (falls back to defaults)
bool schedule_save();      // g_schedule -> /config.json

const void *icon_big(const char *key);    // built-in dsc, or "L:/images/x.bin" path
const void *icon_home(const char *key);
uint32_t    icon_accent(const char *key);
const char *icon_keys();    // comma-separated list for the web UI
