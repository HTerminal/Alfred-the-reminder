#pragma once
#include <lvgl.h>

// Build the home screen + the (hidden) full-screen alert overlay.
void ui_init();

void ui_set_theme(int theme);   // show home page 0 or 1 (page 1 / page 2 of the screen designer)

// Screen layouts. Every element can be moved, resized, recoloured and hidden from
// the web page's screen designer; the defaults give the built-in looks.
//   g_layout[0] = home page 1 (default: clock first)   g_layout[1] = home page 2 (default: next event first)
//   g_layout[2] = the full-screen alert (uses EL_HDR = top label, EL_ICON, EL_ETIME, EL_ENAME)
//   x = horizontal CENTRE of the element (0..240), y = its top edge (0..280)
//   size = text height in px (any value 8..240), or the image's width in px
//   color = 0xRRGGBB text colour (unused for images; alert time uses the reminder's accent)
enum { EL_CLOCK, EL_DATE, EL_HDR, EL_ICON, EL_ETIME, EL_ENAME, EL_TEMP, EL_LAST, EL_S1, EL_S2, EL_S3, EL_S4, EL_COUNT };
#define UI_SENS 4               // EL_S1..EL_S4: one line each for a room sensor put on the display
enum { LAYOUT_HOME0, LAYOUT_HOME1, LAYOUT_ALERT, LAYOUT_COUNT };
struct UiElem { int16_t x, y; uint8_t size, show; uint32_t color; };
extern UiElem g_layout[LAYOUT_COUNT][EL_COUNT];
extern char   g_hdrText[20];    // the home screen's small label above the next event ("UP NEXT")
void ui_layout_defaults();      // reset every screen to its built-in layout
void ui_apply_layout();         // re-place everything from g_layout (current theme)

void ui_fs_init();   // register the LittleFS driver with LVGL (drive 'L')

// Home screen updaters. `icon` may be a built-in lv_img_dsc_t* OR a path string
// like "L:/images/x.bin" (lv_img_set_src accepts either).
void ui_update_clock(const char *hhmm, const char *ampm, const char *date);
void ui_update_next(const void *icon, const char *timestr, const char *name);
void ui_update_temp(const char *text);     // temperature readout, e.g. "24.5°C" ("" = none yet)
void ui_update_sensor(int slot, const char *text);   // room sensor line 0..UI_SENS-1 ("" = nothing to show)
void ui_update_last(const char *text);     // small grey line under the next event: "Done 8:05 AM" / "Last 8:00 AM" ("" = none)
void ui_toast(const char *title, const char *text, uint32_t ms);   // brief full-screen note (button press feedback)
void ui_update_status(const char *text);   // small line (e.g. "syncing time…")
void ui_update_missed(int count);          // small "N missed" indicator (0 = hide)
void ui_update_battery(int pct);           // small battery gauge, top-right near the IP (<0 = hide)
void ui_update_sleep_badge(bool configured, bool onUsb);  // top-left "Zz" + USB status (when sleep is set)
void ui_boot_summary(const char *text);    // full-screen config summary at power-on
void ui_boot_summary_hide();
void ui_wifi_setup(bool show, const char *ap);  // full-screen "hotspot is live, join <ap>" (idempotent)
void ui_sleep_notice(const char *wakeText);  // "Going to sleep" + next wake, shown before deep sleep
void ui_hide_sleep_notice();
void ui_wake_prompt(bool show);            // silent full-screen "Awake? tap to start" (wake-up mode)

// Full-screen alert (reminder or doorbell). `pill` = the small top label.
void ui_show_alert(const void *icon, const char *pill,
                   const char *timestr, const char *name, uint32_t accent);
void ui_hide_alert();
bool ui_alert_active();
void ui_icon_wiggle(bool on);   // rock the alert icon side-to-side (doorbell)
