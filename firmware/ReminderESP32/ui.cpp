// =====================================================================
//  ui.cpp  ·  world-class dark UI for the daily-reminder display
//  Pure-black background, minimal typography, food icon per reminder.
//  Home : big clock + date + a clean "UP NEXT" row
//  Alert: full-screen icon on black with a pulsing accent frame
// =====================================================================
#include "ui.h"
#include "config.h"
#include <Arduino.h>
#include <LittleFS.h>

// ---- LVGL filesystem driver: lets lv_img load "L:/images/x.bin" from LittleFS ----
static void *fs_open(lv_fs_drv_t *, const char *path, lv_fs_mode_t) {
  File *f = new File(LittleFS.open(path, "r"));
  if (!f || !*f) { delete f; return nullptr; }
  return f;
}
static lv_fs_res_t fs_close(lv_fs_drv_t *, void *fp) { File *f = (File *)fp; f->close(); delete f; return LV_FS_RES_OK; }
static lv_fs_res_t fs_read(lv_fs_drv_t *, void *fp, void *buf, uint32_t btr, uint32_t *br) {
  *br = ((File *)fp)->read((uint8_t *)buf, btr); return LV_FS_RES_OK;
}
static lv_fs_res_t fs_seek(lv_fs_drv_t *, void *fp, uint32_t pos, lv_fs_whence_t w) {
  File *f = (File *)fp;
  uint32_t base = (w == LV_FS_SEEK_CUR) ? f->position() : (w == LV_FS_SEEK_END) ? f->size() : 0;
  f->seek(base + pos); return LV_FS_RES_OK;
}
static lv_fs_res_t fs_tell(lv_fs_drv_t *, void *fp, uint32_t *pos) { *pos = ((File *)fp)->position(); return LV_FS_RES_OK; }

static lv_fs_drv_t fsdrv;
void ui_fs_init() {
  lv_fs_drv_init(&fsdrv);
  fsdrv.letter = 'L';
  fsdrv.open_cb = fs_open; fsdrv.close_cb = fs_close;
  fsdrv.read_cb = fs_read; fsdrv.seek_cb = fs_seek; fsdrv.tell_cb = fs_tell;
  lv_fs_drv_register(&fsdrv);
}

// ---- home widgets ----
static lv_obj_t *lbl_temp, *lbl_last, *lbl_sens[UI_SENS];
static bool s_sensOn[UI_SENS];        // that sensor line has something to show
static lv_obj_t *lbl_clock, *lbl_ampm, *lbl_date, *lbl_status, *lbl_missed, *lbl_batt, *lbl_sleep, *divider;
static lv_obj_t *next_icon, *lbl_next_hdr, *lbl_next_time, *lbl_next_ampm, *lbl_next_name;

// ---- alert widgets ----
static lv_obj_t *alert_layer, *alert_pill, *alert_icon, *alert_time, *alert_name;
static lv_timer_t *flash_timer;
static uint32_t   flash_accent;
static int        flash_ticks;

// The alert hero image is loaded fully into RAM (like the built-in icons) so it
// never has to be re-read from LittleFS while the audio task is streaming a WAV
// off the same flash. The buffer is allocated ONCE at boot (clean heap) and
// reused every alert — a per-alert malloc of ~76KB fails once WiFi/web/audio
// have fragmented the heap, which silently fell back to the (blank) file path.
//
// The home-screen icon gets the same treatment (its own small buffer): LVGL can
// only zoom an image that is fully in RAM, and the designer lets it be resized.
struct RamImg { uint8_t *buf; size_t cap; lv_img_dsc_t dsc; };
static RamImg s_alertImg, s_homeImg;

#define COL_BG     0x000000      // pure black
#define COL_TEXT   0xFFFFFF
#define COL_DIM    0x6E7686      // muted grey
#define COL_LINE   0x18181C      // hairline
#define COL_ACCENT 0x5AC8FA      // soft blue accent for the clock's AM/PM

// ---- screen layouts ----
//  Tables of movable elements (see UiElem in ui.h). The defaults reproduce the
//  built-in looks; the web "screen designer" lets the user drag every element,
//  resize text and images, recolour and hide things.
//    [0] home, clock-first : big clock on top, small "UP NEXT" row underneath
//    [1] home, next-first  : big event time + icon, small clock along the bottom
//    [2] alert             : top label, big image, time, name
static const UiElem LAYOUT_DEFAULT[LAYOUT_COUNT][EL_COUNT] = {
  //  (then four room-sensor lines, hidden until a sensor is put on the display)
  //  clock                      date                       label                      image                 event time                 event name                  temperature                    last done / last alarm
  { {108,  40, 48, 1, COL_TEXT}, {120, 100, 16, 1, COL_DIM}, { 56, 150, 14, 1, COL_DIM}, { 64, 166, 104, 1, 0}, {172, 190, 20, 1, COL_TEXT}, {180, 220, 16, 1, COL_DIM},  {120, 122, 16, 1, COL_ACCENT}, {180, 246, 14, 1, COL_DIM}, {120, 124, 14, 0, COL_ACCENT}, {120, 142, 14, 0, COL_ACCENT}, {120, 160, 14, 0, COL_ACCENT}, {120, 178, 14, 0, COL_ACCENT} },
  { { 72, 252, 20, 1, COL_TEXT}, {168, 256, 14, 1, COL_DIM}, {120,  40, 14, 1, COL_DIM}, {120, 112, 104, 1, 0}, {108,  56, 48, 1, COL_TEXT}, {120, 222, 20, 1, COL_TEXT}, { 40,  44, 14, 1, COL_ACCENT}, {120, 242, 14, 1, COL_DIM}, {120, 124, 14, 0, COL_ACCENT}, {120, 142, 14, 0, COL_ACCENT}, {120, 160, 14, 0, COL_ACCENT}, {120, 178, 14, 0, COL_ACCENT} },
  { {  0,   0, 14, 0, 0},        {  0,   0, 14, 0, 0},       {120,   4, 14, 1, COL_DIM}, {120,  28, 196, 1, 0}, {120, 226, 20, 1, COL_TEXT}, {120, 252, 16, 1, COL_TEXT}, {  0,   0, 14, 0, 0},            {  0,   0, 14, 0, 0}, {0, 0, 14, 0, 0}, {0, 0, 14, 0, 0}, {0, 0, 14, 0, 0}, {0, 0, 14, 0, 0} },
};
UiElem g_layout[LAYOUT_COUNT][EL_COUNT];
char   g_hdrText[20] = "UP NEXT";
static int  s_theme    = 0;
static bool s_nextIcon = true;      // the "up next" reminder has an icon to show

void ui_layout_defaults() { memcpy(g_layout, LAYOUT_DEFAULT, sizeof(g_layout)); }

// ---- text at ANY pixel size ----
// Only a handful of Montserrat faces are compiled in. An exact match is drawn as it
// is; any other size is drawn with the next face up and scaled down (stays crisp),
// or with the 48 px face scaled up for sizes beyond it (LVGL transform zoom).
struct Face { uint8_t px; const lv_font_t *f; };
static const Face FACES[] = {
  {14, &lv_font_montserrat_14}, {16, &lv_font_montserrat_16}, {20, &lv_font_montserrat_20},
#if LV_FONT_MONTSERRAT_24
  {24, &lv_font_montserrat_24},
#endif
  {28, &lv_font_montserrat_28},
#if LV_FONT_MONTSERRAT_36
  {36, &lv_font_montserrat_36},
#endif
  {48, &lv_font_montserrat_48},
};
static const int NFACES = sizeof(FACES) / sizeof(FACES[0]);

// largest built-in face at or below px (no scaling) — used for the small AM/PM
static const lv_font_t *font_px(int px) {
  const lv_font_t *f = FACES[0].f;
  for (int i = 0; i < NFACES; i++) if (FACES[i].px <= px) f = FACES[i].f;
  return f;
}

// face + zoom (256 = 1:1) that together give text `px` high
static const lv_font_t *font_zoom(int px, int *zoom) {
  if (px < 8) px = 8;
  const Face *f = &FACES[NFACES - 1];
  for (int i = 0; i < NFACES; i++) if (FACES[i].px >= px) { f = &FACES[i]; break; }
  *zoom = px * 256 / f->px;
  return f->f;
}

static void set_shown(lv_obj_t *o, bool on) {
  if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// set a label's text only when it changed (a zoomed label is costly to redraw every second)
static void set_text(lv_obj_t *l, const char *t) {
  if (strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

// keep the zoom pivot on the label's top-centre, so it grows/shrinks around its anchor
static void pivot_top_centre(lv_obj_t *l, int w) {
  if (lv_obj_get_style_transform_pivot_x(l, 0) != w / 2) lv_obj_set_style_transform_pivot_x(l, w / 2, 0);
  if (lv_obj_get_style_transform_pivot_y(l, 0) != 0)     lv_obj_set_style_transform_pivot_y(l, 0, 0);
}

// font, colour, zoom and visibility — only needed when the layout changes
static void style_text(lv_obj_t *l, const UiElem &e) {
  int z; const lv_font_t *f = font_zoom(e.size, &z);
  set_shown(l, e.show);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(e.color), 0);
  lv_obj_set_style_transform_zoom(l, z, 0);
}

// position a single-line label: centred on e.x, top at e.y (cheap; safe to call every update)
static void pos_label(lv_obj_t *l, const UiElem &e) {
  lv_obj_align(l, LV_ALIGN_TOP_MID, e.x - LCD_W / 2, e.y);
  lv_obj_update_layout(l);                               // make the label's width current
  pivot_top_centre(l, lv_obj_get_width(l));
}

static void place_label(lv_obj_t *l, const UiElem &e) { style_text(l, e); pos_label(l, e); }

// A time = big digits centred on e.x, with a small AM/PM hanging off their right edge.
static const lv_font_t *ampm_font(const UiElem &e) { return font_px(e.size >= 72 ? 28 : e.size >= 36 ? 20 : 14); }
static void pos_time(lv_obj_t *digits, lv_obj_t *ampm, const UiElem &e) {
  int z; font_zoom(e.size, &z);
  pos_label(digits, e);
  int sw = lv_obj_get_width(digits) * z / 256, sh = lv_obj_get_height(digits) * z / 256;   // size as drawn
  bool big = e.size >= 36;
  lv_obj_align(ampm, LV_ALIGN_TOP_LEFT, e.x + sw / 2 + (big ? 6 : 4),
               e.y + sh - lv_font_get_line_height(ampm_font(e)) - (big ? e.size / 5 : e.size / 12));
}
static void place_time(lv_obj_t *digits, lv_obj_t *ampm, const UiElem &e) {
  style_text(digits, e);
  set_shown(ampm, e.show);
  lv_obj_set_style_text_font(ampm, ampm_font(e), 0);
  pos_time(digits, ampm, e);
}

// An image drawn e.size px wide (zoomed from its native size), centred on e.x with
// its visible top edge at e.y. The object box stays `native` px, so shift it to suit.
static void place_img(lv_obj_t *img, const UiElem &e, int native) {
  int sz = e.size < 16 ? native : e.size;
  lv_img_set_zoom(img, (uint16_t)(sz * 256 / native));
  lv_obj_align(img, LV_ALIGN_TOP_MID, e.x - LCD_W / 2, e.y + (sz - native) / 2);
}

// A wrapped, centred text block: as wide as fits symmetrically around e.x, at most
// `maxLines` lines (and never past the bottom of the panel), then "...".
// The box is laid out in the face's own pixels and then zoomed, so divide by the zoom.
static void place_block(lv_obj_t *l, const UiElem &e, int maxLines) {
  int z; const lv_font_t *f = font_zoom(e.size, &z);
  int half = e.x < LCD_W - e.x ? e.x : LCD_W - e.x;
  int avail = 2 * half - 8; if (avail < 48) avail = 48;
  int w  = avail * 256 / z;
  int lh = lv_font_get_line_height(f);
  int drawn = lh * z / 256; if (drawn < 1) drawn = 1;
  int room = (LCD_H - e.y) / drawn;
  if (maxLines > room) maxLines = room < 1 ? 1 : room;
  style_text(l, e);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_set_size(l, w, maxLines * lh);
  lv_obj_align(l, LV_ALIGN_TOP_MID, e.x - LCD_W / 2, e.y);
  pivot_top_centre(l, w);
}

void ui_apply_layout() {
  const UiElem *L = g_layout[s_theme];
  lv_obj_add_flag(divider, LV_OBJ_FLAG_HIDDEN);          // fixed hairline doesn't suit a movable layout
  place_time(lbl_clock, lbl_ampm, L[EL_CLOCK]);
  place_label(lbl_date, L[EL_DATE]);
  place_label(lbl_temp, L[EL_TEMP]);
  place_label(lbl_last, L[EL_LAST]);
  for (int k = 0; k < UI_SENS; k++) {
    place_label(lbl_sens[k], L[EL_S1 + k]);
    set_shown(lbl_sens[k], L[EL_S1 + k].show && s_sensOn[k]);
  }
  lv_label_set_text(lbl_next_hdr, g_hdrText);
  place_label(lbl_next_hdr, L[EL_HDR]);
  set_shown(next_icon, L[EL_ICON].show && s_nextIcon);
  place_img(next_icon, L[EL_ICON], 104);
  place_time(lbl_next_time, lbl_next_ampm, L[EL_ETIME]);
  // long names: up to 3 lines (1 in the next-first theme, where the clock sits right below)
  place_block(lbl_next_name, L[EL_ENAME], s_theme == 1 ? 1 : 3);
}

void ui_set_theme(int theme) {
  s_theme = theme == 1 ? 1 : 0;
  ui_apply_layout();                 // also re-applies after the layout was edited on the web
}

static void flash_cb(lv_timer_t *t) {
  flash_ticks++;
  if (flash_ticks > (FLASH_SECONDS * 1000 / 400)) {     // settle after FLASH_SECONDS
    lv_obj_set_style_border_width(alert_layer, 2, 0);
    lv_obj_set_style_border_opa(alert_layer, LV_OPA_COVER, 0);
    lv_timer_pause(t);
    return;
  }
  bool on = (flash_ticks & 1) == 0;
  lv_obj_set_style_border_width(alert_layer, on ? 3 : 1, 0);   // thin pulse
  lv_obj_set_style_border_opa(alert_layer, on ? LV_OPA_COVER : LV_OPA_40, 0);
}

// ---------------------------------------------------------------------
void ui_init() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  // ---- clock ----
  lbl_clock = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_clock, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(lbl_clock, lv_color_hex(COL_TEXT), 0);
  lv_label_set_text(lbl_clock, "--:--");
  lv_obj_align(lbl_clock, LV_ALIGN_TOP_MID, -12, 40);

  lbl_ampm = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_ampm, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(lbl_ampm, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(lbl_ampm, "");
  lv_obj_align_to(lbl_ampm, lbl_clock, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -9);

  // ---- date ----
  lbl_date = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_date, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(lbl_date, lv_color_hex(COL_DIM), 0);
  lv_label_set_text(lbl_date, "");
  lv_obj_align(lbl_date, LV_ALIGN_TOP_MID, 0, 100);

  // ---- hairline divider ----
  divider = lv_obj_create(scr);
  lv_obj_set_size(divider, 196, 2);
  lv_obj_align(divider, LV_ALIGN_TOP_MID, 0, 140);
  lv_obj_set_style_bg_color(divider, lv_color_hex(COL_LINE), 0);
  lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(divider, 0, 0);
  lv_obj_set_style_radius(divider, 0, 0);
  lv_obj_clear_flag(divider, LV_OBJ_FLAG_SCROLLABLE);

  // ---- "UP NEXT" header ----
  lbl_next_hdr = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_next_hdr, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_next_hdr, lv_color_hex(COL_DIM), 0);
  lv_obj_set_style_text_letter_space(lbl_next_hdr, 3, 0);
  lv_label_set_text(lbl_next_hdr, "UP NEXT");
  lv_obj_align(lbl_next_hdr, LV_ALIGN_TOP_LEFT, 16, 150);

  // ---- next-reminder row: big native 104px icon + time + name ----
  next_icon = lv_img_create(scr);
  lv_obj_align(next_icon, LV_ALIGN_TOP_LEFT, 12, 166);   // native 104px, no zoom/clip

  lbl_next_time = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_next_time, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(lbl_next_time, lv_color_hex(COL_TEXT), 0);
  lv_label_set_text(lbl_next_time, "--:--");
  lv_obj_align(lbl_next_time, LV_ALIGN_TOP_LEFT, 128, 190);

  lbl_next_ampm = lv_label_create(scr);        // AM/PM beside the big event time (next-first theme only)
  lv_obj_set_style_text_font(lbl_next_ampm, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(lbl_next_ampm, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(lbl_next_ampm, "");

  lbl_next_name = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_next_name, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(lbl_next_name, lv_color_hex(COL_DIM), 0);
  lv_label_set_long_mode(lbl_next_name, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(lbl_next_name, 104);
  lv_label_set_text(lbl_next_name, "");
  lv_obj_align(lbl_next_name, LV_ALIGN_TOP_LEFT, 128, 220);

  // ---- status (tiny, top-right) ----
  lbl_status = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_status, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(lbl_status, "");
  lv_obj_align(lbl_status, LV_ALIGN_TOP_MID, 0, 6);   // shows the web IP once connected

  // ---- sleep badge (top-left corner): "Zzz" + USB/battery status, shown when sleep is configured ----
  lbl_sleep = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_sleep, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_sleep, lv_color_hex(COL_DIM), 0);
  lv_label_set_text(lbl_sleep, "");
  lv_obj_align(lbl_sleep, LV_ALIGN_TOP_LEFT, 6, 4);

  // ---- temperature (board sensor; placed by the layout) ----
  lbl_temp = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_temp, &lv_font_montserrat_16, 0);
  lv_label_set_text(lbl_temp, "");

  // ---- "Done 8:05 AM" / "Last 8:00 AM" under the next event (placed by the layout) ----
  lbl_last = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_last, &lv_font_montserrat_14, 0);
  lv_label_set_text(lbl_last, "");

  // ---- room sensor lines (placed by the layout) ----
  for (int k = 0; k < UI_SENS; k++) {
    lbl_sens[k] = lv_label_create(scr);
    lv_obj_set_style_text_font(lbl_sens[k], &lv_font_montserrat_14, 0);
    lv_label_set_text(lbl_sens[k], "");
  }

  // ---- "N missed" indicator (tiny, top-right under the battery) ----
  lbl_missed = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_missed, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_missed, lv_color_hex(0xFF6B6B), 0);
  lv_label_set_text(lbl_missed, "");
  lv_obj_align(lbl_missed, LV_ALIGN_TOP_RIGHT, -8, 26);

  // ---- battery gauge (tiny, top-right, next to the IP) ----
  lbl_batt = lv_label_create(scr);
  lv_obj_set_style_text_font(lbl_batt, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl_batt, lv_color_hex(COL_DIM), 0);
  lv_label_set_text(lbl_batt, "");
  lv_obj_align(lbl_batt, LV_ALIGN_TOP_RIGHT, -8, 8);

  ui_layout_defaults();     // schedule_load() may overwrite this with the saved layout
  ui_apply_layout();

  // =================== full-screen alert overlay ===================
  alert_layer = lv_obj_create(lv_layer_top());
  lv_obj_set_size(alert_layer, LCD_W, LCD_H);
  lv_obj_align(alert_layer, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(alert_layer, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(alert_layer, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(alert_layer, 2, 0);   // thin
  lv_obj_set_style_border_color(alert_layer, lv_color_hex(COL_ACCENT), 0);
  lv_obj_set_style_radius(alert_layer, 34, 0);   // rounded to match the curved panel
  lv_obj_set_style_pad_all(alert_layer, 0, 0);
  lv_obj_clear_flag(alert_layer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(alert_layer, LV_OBJ_FLAG_HIDDEN);

  alert_pill = lv_label_create(alert_layer);
  lv_obj_set_style_text_font(alert_pill, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(alert_pill, lv_color_hex(COL_DIM), 0);
  lv_obj_set_style_text_letter_space(alert_pill, 4, 0);
  lv_label_set_text(alert_pill, "REMINDER");
  lv_obj_align(alert_pill, LV_ALIGN_TOP_MID, 0, 4);

  alert_icon = lv_img_create(alert_layer);
  lv_obj_align(alert_icon, LV_ALIGN_TOP_MID, 0, 22);   // big native 196px

  alert_time = lv_label_create(alert_layer);
  lv_obj_set_style_text_font(alert_time, &lv_font_montserrat_20, 0);   // smaller
  lv_obj_set_style_text_color(alert_time, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(alert_time, "");
  lv_obj_align(alert_time, LV_ALIGN_TOP_MID, 0, 226);

  alert_name = lv_label_create(alert_layer);
  lv_obj_set_style_text_font(alert_name, &lv_font_montserrat_16, 0);   // smaller
  lv_obj_set_style_text_color(alert_name, lv_color_hex(COL_TEXT), 0);
  lv_label_set_long_mode(alert_name, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(alert_name, 228);
  lv_obj_set_style_text_align(alert_name, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(alert_name, "");
  lv_obj_align(alert_name, LV_ALIGN_TOP_MID, 0, 252);

  flash_timer = lv_timer_create(flash_cb, 400, NULL);
  lv_timer_pause(flash_timer);

  // Pre-allocate the alert-image buffer now, while the heap is still clean.
  s_alertImg.cap = 196 * 196 * 2 + 8;           // largest 196px RGB565 hero + header
  s_alertImg.buf = (uint8_t *)malloc(s_alertImg.cap);
  s_homeImg.cap  = 104 * 104 * 2 + 8;           // 104px home icon
  s_homeImg.buf  = (uint8_t *)malloc(s_homeImg.cap);
  Serial.printf("[ui] img buffers: alert %s, home %s (free heap %u)\n",
                s_alertImg.buf ? "OK" : "FAILED", s_homeImg.buf ? "OK" : "FAILED", (unsigned)ESP.getFreeHeap());
}

// ---------------------------------------------------------------------
void ui_update_clock(const char *hhmm, const char *ampm, const char *date) {
  set_text(lbl_clock, hhmm);
  set_text(lbl_ampm, ampm);
  set_text(lbl_date, date);
  pos_time(lbl_clock, lbl_ampm, g_layout[s_theme][EL_CLOCK]);     // digit width changed -> re-hang AM/PM
  pos_label(lbl_date, g_layout[s_theme][EL_DATE]);
}

// If `icon` is an "L:/..." file path, read the whole .bin into the given RAM buffer
// and return an in-memory descriptor (the same code path the built-in icons use).
// Falls back to the original pointer on any error.
static const void *img_to_ram(RamImg &r, const void *icon) {
  if (!icon || lv_img_src_get_type(icon) != LV_IMG_SRC_FILE) return icon;   // built-in dsc -> use as-is
  const char *p = (const char *)icon;
  if (!r.buf) { Serial.println("[ui] no img buffer -> file fallback"); return icon; }
  File f = LittleFS.open(p + 2, "r");                // skip the "L:" prefix
  if (!f) { Serial.printf("[ui] img open FAIL %s\n", p + 2); return icon; }
  size_t sz = f.size();
  if (sz < 5 || sz > r.cap) { Serial.printf("[ui] img bad size %u\n", (unsigned)sz); f.close(); return icon; }
  size_t rd = f.read(r.buf, sz);                     // read straight into the pre-allocated buffer
  f.close();
  if (rd != sz) { Serial.printf("[ui] img short read %u/%u\n", (unsigned)rd, (unsigned)sz); return icon; }
  uint32_t h = r.buf[0] | (r.buf[1] << 8) | (r.buf[2] << 16) | ((uint32_t)r.buf[3] << 24);
  memset(&r.dsc, 0, sizeof(r.dsc));
  r.dsc.header.cf = h & 0x1F;
  r.dsc.header.w  = (h >> 10) & 0x7FF;
  r.dsc.header.h  = (h >> 21) & 0x7FF;
  r.dsc.data      = r.buf + 4;
  r.dsc.data_size = sz - 4;
  return &r.dsc;
}

void ui_update_next(const void *icon, const char *timestr, const char *name) {
  // Called every second: only touch the image when the reminder's icon actually changes
  // (a file icon is read into RAM once, so it can be zoomed and never re-read from flash).
  static const void *lastDsc = nullptr;
  static char lastPath[80] = "";
  s_nextIcon = icon != nullptr;                       // text-only reminders have no icon
  if (s_nextIcon) {
    if (lv_img_src_get_type(icon) == LV_IMG_SRC_FILE) {
      if (strcmp((const char *)icon, lastPath) != 0) {
        strncpy(lastPath, (const char *)icon, sizeof(lastPath) - 1); lastPath[sizeof(lastPath) - 1] = 0;
        lastDsc = nullptr;
        lv_img_set_src(next_icon, img_to_ram(s_homeImg, icon));
      }
    } else if (icon != lastDsc) {
      lastDsc = icon; lastPath[0] = 0;
      lv_img_set_src(next_icon, icon);
    }
  }
  set_shown(next_icon, s_nextIcon && g_layout[s_theme][EL_ICON].show);
  // "10:30 AM" -> digits "10:30" + small "AM", the same way the main clock is drawn
  char t[16]; strncpy(t, timestr, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
  char *sp = strchr(t, ' ');
  if (sp) *sp = 0;
  set_text(lbl_next_time, t);
  set_text(lbl_next_ampm, sp ? sp + 1 : "");
  pos_time(lbl_next_time, lbl_next_ampm, g_layout[s_theme][EL_ETIME]);
  static char lastName[40] = "\x01";               // the label itself gets "..." edits, so keep our own copy
  if (strcmp(lastName, name) != 0) {
    strncpy(lastName, name, sizeof(lastName) - 1); lastName[sizeof(lastName) - 1] = 0;
    lv_label_set_text(lbl_next_name, name);
  }
}

void ui_update_temp(const char *text) {
  set_text(lbl_temp, text);
  pos_label(lbl_temp, g_layout[s_theme][EL_TEMP]);    // width changed -> keep it centred
}

void ui_update_sensor(int slot, const char *text) {
  if (slot < 0 || slot >= UI_SENS) return;
  const UiElem &e = g_layout[s_theme][EL_S1 + slot];
  s_sensOn[slot] = text && text[0];
  set_text(lbl_sens[slot], text ? text : "");
  set_shown(lbl_sens[slot], e.show && s_sensOn[slot]);
  pos_label(lbl_sens[slot], e);
}

void ui_update_last(const char *text) {
  set_text(lbl_last, text);
  pos_label(lbl_last, g_layout[s_theme][EL_LAST]);
}

// ---- toast: a brief full-screen note, e.g. after a remote button press ----
static lv_obj_t   *toast_box = nullptr;
static lv_timer_t *toast_timer = nullptr;
static void toast_cb(lv_timer_t *t) {
  if (toast_box) { lv_obj_del(toast_box); toast_box = nullptr; }
  lv_timer_del(t); toast_timer = nullptr;
}
void ui_toast(const char *title, const char *text, uint32_t ms) {
  if (toast_timer) { lv_timer_del(toast_timer); toast_timer = nullptr; }
  if (toast_box)   { lv_obj_del(toast_box); toast_box = nullptr; }
  toast_box = lv_obj_create(lv_layer_top());
  lv_obj_set_size(toast_box, LCD_W, LCD_H);
  lv_obj_align(toast_box, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(toast_box, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(toast_box, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(toast_box, 0, 0);
  lv_obj_set_style_radius(toast_box, 0, 0);
  lv_obj_clear_flag(toast_box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *a = lv_label_create(toast_box);
  lv_obj_set_style_text_font(a, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(a, lv_color_hex(COL_DIM), 0);
  lv_obj_set_style_text_align(a, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(a, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(a, LCD_W - 40);
  lv_label_set_text(a, title);
  lv_obj_align(a, LV_ALIGN_CENTER, 0, -36);
  lv_obj_t *b = lv_label_create(toast_box);
  lv_obj_set_style_text_font(b, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(b, lv_color_hex(COL_TEXT), 0);
  lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(b, LCD_W - 24);
  lv_label_set_text(b, text);
  lv_obj_align(b, LV_ALIGN_CENTER, 0, 24);
  lv_obj_move_foreground(toast_box);
  toast_timer = lv_timer_create(toast_cb, ms, nullptr);
}

void ui_update_status(const char *text) {
  lv_label_set_text(lbl_status, text);
}

void ui_update_missed(int count) {
  if (count > 0) lv_label_set_text_fmt(lbl_missed, "%d missed", count);
  else           lv_label_set_text(lbl_missed, "");
}

// Top-left badge: shows when the user has any sleep/power-saving configured, plus the
// live USB status. On USB (grey) sleep is suppressed; on battery (amber) it's armed.
void ui_update_sleep_badge(bool configured, bool onUsb) {
  if (!configured) { lv_label_set_text(lbl_sleep, ""); return; }
  if (onUsb) {
    lv_obj_set_style_text_color(lbl_sleep, lv_color_hex(COL_DIM), 0);       // USB -> no sleep
    lv_label_set_text(lbl_sleep, "Zz\n" LV_SYMBOL_USB);                     // icon on the next line
  } else {
    lv_obj_set_style_text_color(lbl_sleep, lv_color_hex(0xF2C14E), 0);      // battery -> sleep armed
    lv_label_set_text(lbl_sleep, "Zz\n" LV_SYMBOL_BATTERY_2);
  }
}

// ---- boot summary overlay: shown for a few seconds at power-on ----
static lv_obj_t *boot_overlay = nullptr;
void ui_boot_summary(const char *text) {
  if (boot_overlay) return;
  boot_overlay = lv_obj_create(lv_layer_top());
  lv_obj_set_size(boot_overlay, LCD_W, LCD_H);
  lv_obj_align(boot_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(boot_overlay, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(boot_overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(boot_overlay, 0, 0);
  lv_obj_set_style_radius(boot_overlay, 0, 0);
  lv_obj_set_style_pad_all(boot_overlay, 12, 0);
  lv_obj_clear_flag(boot_overlay, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *l = lv_label_create(boot_overlay);
  lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(COL_TEXT), 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, LCD_W - 24);
  lv_label_set_text(l, text);
  lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_move_foreground(boot_overlay);
}
void ui_boot_summary_hide() {
  if (boot_overlay) { lv_obj_del(boot_overlay); boot_overlay = nullptr; }
}

// ---- Wi-Fi setup overlay: up for as long as the setup hotspot is live ----
//  Tells the user, on the device itself, that the hotspot is on air and exactly
//  what to do: join it from a phone, then choose the home network. Idempotent —
//  safe to call every loop; it only builds/destroys the overlay on a change.
static lv_obj_t *wifi_overlay = nullptr;
void ui_wifi_setup(bool show, const char *ap) {
  if (!show) {
    if (wifi_overlay) { lv_obj_del(wifi_overlay); wifi_overlay = nullptr; }
    return;
  }
  if (wifi_overlay) return;                       // already showing — don't rebuild

  wifi_overlay = lv_obj_create(lv_layer_top());
  lv_obj_set_size(wifi_overlay, LCD_W, LCD_H);
  lv_obj_align(wifi_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(wifi_overlay, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(wifi_overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(wifi_overlay, 0, 0);
  lv_obj_set_style_radius(wifi_overlay, 0, 0);
  lv_obj_set_style_pad_all(wifi_overlay, 10, 0);
  lv_obj_clear_flag(wifi_overlay, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *hdr = lv_label_create(wifi_overlay);            // "Wi-Fi setup"
  lv_obj_set_style_text_font(hdr, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(hdr, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(hdr, LV_SYMBOL_WIFI "  Wi-Fi setup");
  lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 2);

  lv_obj_t *live = lv_label_create(wifi_overlay);           // hotspot is on air + its name
  lv_obj_set_style_text_font(live, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(live, lv_color_hex(COL_TEXT), 0);
  lv_label_set_long_mode(live, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(live, LCD_W - 20);
  lv_obj_set_style_text_align(live, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text_fmt(live, "Hotspot is LIVE\n\n%s", ap);
  lv_obj_align(live, LV_ALIGN_CENTER, 0, -12);

  lv_obj_t *steps = lv_label_create(wifi_overlay);          // what to actually do
  lv_obj_set_style_text_font(steps, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(steps, lv_color_hex(COL_DIM), 0);
  lv_label_set_long_mode(steps, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(steps, LCD_W - 20);
  lv_obj_set_style_text_align(steps, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(steps, "1. Join this Wi-Fi\n    from your phone\n2. Then pick your\n    home Wi-Fi");
  lv_obj_align(steps, LV_ALIGN_BOTTOM_MID, 0, -6);

  lv_obj_move_foreground(wifi_overlay);
}

// ---- "going to sleep" notice, shown for a few seconds before deep sleep ----
static lv_obj_t *sleep_overlay = nullptr;
void ui_sleep_notice(const char *wakeText) {
  if (sleep_overlay) ui_hide_sleep_notice();
  sleep_overlay = lv_obj_create(lv_layer_top());
  lv_obj_set_size(sleep_overlay, LCD_W, LCD_H);
  lv_obj_align(sleep_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(sleep_overlay, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(sleep_overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(sleep_overlay, 0, 0);
  lv_obj_clear_flag(sleep_overlay, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *icon = lv_label_create(sleep_overlay);
  lv_obj_set_style_text_font(icon, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(icon, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_text(icon, "Zz");
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -55);

  lv_obj_t *t1 = lv_label_create(sleep_overlay);
  lv_obj_set_style_text_font(t1, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(t1, lv_color_hex(COL_TEXT), 0);
  lv_label_set_text(t1, "Going to sleep");
  lv_obj_align(t1, LV_ALIGN_CENTER, 0, 5);

  lv_obj_t *t2 = lv_label_create(sleep_overlay);
  lv_obj_set_style_text_font(t2, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(t2, lv_color_hex(COL_ACCENT), 0);
  lv_label_set_long_mode(t2, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(t2, LCD_W - 20);
  lv_obj_set_style_text_align(t2, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(t2, wakeText);
  lv_obj_align(t2, LV_ALIGN_CENTER, 0, 45);

  lv_obj_move_foreground(sleep_overlay);
}
void ui_hide_sleep_notice() {
  if (sleep_overlay) { lv_obj_del(sleep_overlay); sleep_overlay = nullptr; }
}

// ---- wake-up mode prompt: silent "Awake?" screen until the user taps ----
static lv_obj_t *wake_overlay = nullptr;
void ui_wake_prompt(bool show) {
  if (!show) { if (wake_overlay) { lv_obj_del(wake_overlay); wake_overlay = nullptr; } return; }
  if (wake_overlay) return;
  wake_overlay = lv_obj_create(lv_layer_top());
  lv_obj_set_size(wake_overlay, LCD_W, LCD_H);
  lv_obj_align(wake_overlay, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(wake_overlay, lv_color_hex(COL_BG), 0);
  lv_obj_set_style_bg_opa(wake_overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(wake_overlay, 0, 0);
  lv_obj_clear_flag(wake_overlay, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *ic = lv_label_create(wake_overlay);
  lv_obj_set_style_text_font(ic, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(ic, lv_color_hex(0xF2C14E), 0);
  lv_label_set_text(ic, LV_SYMBOL_EYE_OPEN);
  lv_obj_align(ic, LV_ALIGN_CENTER, 0, -55);

  lv_obj_t *t1 = lv_label_create(wake_overlay);
  lv_obj_set_style_text_font(t1, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(t1, lv_color_hex(COL_TEXT), 0);
  lv_label_set_text(t1, "Awake?");
  lv_obj_align(t1, LV_ALIGN_CENTER, 0, 0);

  lv_obj_t *t2 = lv_label_create(wake_overlay);
  lv_obj_set_style_text_font(t2, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(t2, lv_color_hex(COL_DIM), 0);
  lv_label_set_long_mode(t2, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(t2, LCD_W - 24);
  lv_obj_set_style_text_align(t2, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(t2, "Tap the screen to start your day");
  lv_obj_align(t2, LV_ALIGN_CENTER, 0, 45);
  lv_obj_move_foreground(wake_overlay);
}

void ui_update_battery(int pct) {
  if (pct < 0) { lv_label_set_text(lbl_batt, ""); return; }
  const char *sym = pct >= 90 ? LV_SYMBOL_BATTERY_FULL
                  : pct >= 60 ? LV_SYMBOL_BATTERY_3
                  : pct >= 35 ? LV_SYMBOL_BATTERY_2
                  : pct >= 12 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
  uint32_t col = pct >= 35 ? COL_DIM : (pct >= 12 ? 0xF2C14E : 0xFF6B6B);
  lv_obj_set_style_text_color(lbl_batt, lv_color_hex(col), 0);
  lv_label_set_text_fmt(lbl_batt, "%s %d%%", sym, pct);
}

// rock the alert icon left/right like a ringing bell
static void wiggle_exec(void *obj, int32_t v) {
  lv_img_set_angle((lv_obj_t *)obj, v);      // v in 0.1-degree units
}

void ui_icon_wiggle(bool on) {
  if (on) {
    lv_img_set_pivot(alert_icon, 98, 98);    // centre of the 196px icon
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, alert_icon);
    lv_anim_set_exec_cb(&a, wiggle_exec);
    lv_anim_set_values(&a, -160, 160);       // +/-16 degrees
    lv_anim_set_time(&a, 120);
    lv_anim_set_playback_time(&a, 120);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
  } else {
    lv_anim_del(alert_icon, wiggle_exec);
    lv_img_set_angle(alert_icon, 0);
  }
}

// ---------------------------------------------------------------------
void ui_show_alert(const void *icon, const char *pill,
                   const char *timestr, const char *name, uint32_t accent) {
  flash_accent = accent;
  lv_label_set_text(alert_pill, pill);

  if (icon) {
    // ---- with image: big icon on top, smaller text below ----
    //      (positions, sizes and visibility come from the designer's alert layout)
    const UiElem *A = g_layout[LAYOUT_ALERT];
    icon = img_to_ram(s_alertImg, icon);             // load file images into RAM first
    lv_img_set_src(alert_icon, icon);
    set_shown(alert_icon, A[EL_ICON].show);
    place_img(alert_icon, A[EL_ICON], 196);
    place_label(alert_pill, A[EL_HDR]);
    place_label(alert_time, A[EL_ETIME]);            // colour is overridden with the accent below
    place_block(alert_name, A[EL_ENAME], 3);
  } else {
    // ---- no image: fill the freed space with large, easy-to-read text ----
    lv_obj_add_flag(alert_icon, LV_OBJ_FLAG_HIDDEN);
    set_shown(alert_pill, true); set_shown(alert_time, true); set_shown(alert_name, true);
    lv_obj_set_style_transform_zoom(alert_pill, 256, 0);
    lv_obj_set_style_transform_zoom(alert_time, 256, 0);
    lv_obj_set_style_transform_zoom(alert_name, 256, 0);
    lv_obj_set_style_text_font(alert_pill, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(alert_pill, lv_color_hex(COL_DIM), 0);
    lv_obj_align(alert_pill, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_text_color(alert_name, lv_color_hex(COL_TEXT), 0);
    lv_label_set_long_mode(alert_name, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(alert_name, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(alert_time, &lv_font_montserrat_28, 0);
    lv_obj_align(alert_time, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_set_style_text_font(alert_name, &lv_font_montserrat_28, 0);
    lv_obj_set_width(alert_name, 232);
    lv_obj_align(alert_name, LV_ALIGN_CENTER, 0, 20);
  }

  lv_label_set_text(alert_time, timestr);
  lv_label_set_text(alert_name, name);
  if (icon) {                                      // text widths changed -> re-centre the zoom pivots
    pos_label(alert_pill, g_layout[LAYOUT_ALERT][EL_HDR]);
    pos_label(alert_time, g_layout[LAYOUT_ALERT][EL_ETIME]);
  }
  lv_obj_set_style_text_color(alert_time, lv_color_hex(accent ? accent : COL_ACCENT), 0);
  lv_obj_set_style_border_color(alert_layer, lv_color_hex(accent ? accent : COL_ACCENT), 0);
  lv_obj_clear_flag(alert_layer, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(alert_layer);
  flash_ticks = 0;
  lv_timer_resume(flash_timer);
}

void ui_hide_alert() {
  ui_icon_wiggle(false);                  // stop the bell wiggle + reset angle
  lv_obj_add_flag(alert_layer, LV_OBJ_FLAG_HIDDEN);
  lv_timer_pause(flash_timer);
}

bool ui_alert_active() {
  return !lv_obj_has_flag(alert_layer, LV_OBJ_FLAG_HIDDEN);
}
