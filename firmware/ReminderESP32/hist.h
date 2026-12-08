#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Remote buttons, counters and the 15-day history.
//
//  * A BUTTON is a small battery ESP (firmware/AlfredButton) that wakes on a press and
//    broadcasts one ESP-NOW packet. It is known by its MAC address.
//  * A reminder can have a "done" button: pressing it records when the task was done.
//  * A COUNTER has no alarm at all: it only counts presses of its button
//    (e.g. how many times the baby peed today).
//  * Every alarm, "done" press and count is kept for HIST_DAYS days.
#define MAX_BTNS     8
#define MAX_COUNTERS 8
#define HIST_DAYS    15

enum { H_FIRED = 0, H_DONE = 1, H_COUNT = 2 };

struct Btn     { char name[20]; char mac[13]; };                // mac = 12 lower-case hex digits
struct Counter { uint16_t id; char name[24]; uint8_t btn; };    // btn = 1 + index into g_btns, 0 = none
extern Btn     g_btns[MAX_BTNS];
extern int     g_btnCount;
extern Counter g_counters[MAX_COUNTERS];
extern int     g_counterCount;

void btns_to_json(JsonArray a);
void btns_from_json(JsonVariant v);          // ignored unless it is an array
void counters_to_json(JsonArray a);          // config form: {id,name,btn}
void counters_from_json(JsonVariant v);

int  btn_find(const char *mac);              // index into g_btns, or -1
void btn_heard(const char *mac);             // note a press (also from buttons not added yet -> "search")
void btn_heard_json(JsonArray out);          // [{mac, ago (s), known}] for the last 2 minutes

void     hist_begin();                                   // load /hist.bin, drop entries older than HIST_DAYS
void     hist_add(uint16_t id, uint8_t type);            // record "now" (ignored until the clock is set)
uint32_t hist_last(uint16_t id, uint8_t type);           // epoch of the newest entry, 0 = none
int      hist_count_since(uint16_t id, uint8_t type, uint32_t since);
uint32_t hist_today_start();                             // epoch of local midnight
void     hist_json(uint16_t id, JsonArray out, int max); // newest first: [[epoch, type], ...]
