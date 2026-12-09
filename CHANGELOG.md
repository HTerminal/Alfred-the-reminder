# Changelog

All notable changes to **Alfred — the reminder** are documented here.
This project adheres to [Semantic Versioning](https://semver.org/).

## [2.0.1] — 2026-12-09

### Changed
- **No more stand-in temperature.** With the temperature source on *Automatic* or a
  named room sensor, the display now shows **NA** when that sensor is not live
  (silent for 5 minutes, or its DHT11 is not answering). Before, it quietly fell
  back to the thermometer inside Alfred. Pick *Board sensor* to show that one.
- `AlfredButton`: `USE_BOOT_BUTTON` mode uses the on-board BOOT button (GPIO9) and
  stays awake, for trying a button on USB power without wiring.

## [2.0.0] — 2026-12-09

### Added
- **Two home-screen pages.** The two home layouts are now page 1 and page 2. Show
  one of them, or both in turn with a time per page that you set.
- **Many room sensors.** Up to 8 ESP-01S sensors are listed on the Automation tab
  with a name, firmware version and live reading. Up to 4 can be put on the
  display, each as its own movable line; the rest are only watched on the web page.
- **Sensor update over the air.** Paste the address of a new `AlfredSensor` `.bin`
  on your own server and press Update. Alfred sends the sensor the Wi-Fi details
  and the address over ESP-NOW (encrypted with `ALFRED_KEY`); the sensor downloads
  and flashes the file itself, and the page shows the progress.
- **Live web page.** Sensor readings, counters, "done" times and update progress
  refresh by themselves every few seconds; no reload needed.
- `AlfredSensor` 1.10: stays on Alfred's Wi-Fi channel after Alfred answers, reports
  its version, is still listed when its DHT11 does not answer, and has an optional
  deep-sleep mode (`SLEEP_SECONDS`, needs GPIO16 wired to RST).

### Changed
- **Screen designer rebuilt.** Each screen has a list of its items with a switch
  per item. An item that is off is no longer drawn in the preview, and
  *Hide everything* clears a page so you can build it up from nothing.
- Sensors running the 1.9.0 sketch are still shown, but cannot be updated over the
  air until they are flashed once by serial with the new sketch.

## [1.9.0] — 2026-12-09

### Added
- **Room temperature sensor.** A new `firmware/AlfredSensor` sketch for an
  ESP-01S with a DHT11 broadcasts temperature and humidity over ESP-NOW every
  30 seconds. Alfred picks it up by itself and shows it on the display in place
  of the warm board sensor, with the humidity after it. The Automation tab has
  a *Room sensor* card listing the sensors heard, a choice of source
  (automatic, board only, or one sensor) and a humidity switch. If a sensor is
  silent for 5 minutes the display goes back to the board sensor.

## [1.8.0] — 2026-12-09

### Added
- **Remote buttons.** A small battery ESP32-C3 running the new
  `firmware/AlfredButton` sketch wakes from deep sleep on a press, sends one
  ESP-NOW packet and sleeps again. Add buttons on the Automation tab: press
  *Search* and then the button, or type its MAC address. Up to 8.
- **Done button for a reminder.** Pick a button in the reminder editor; pressing
  it records when the task was done (and dismisses the reminder if it is
  ringing). The time shows on the display under the next reminder.
- **Last done / last alarm on the display** — a small grey line under the next
  reminder: "Done 8:05 AM" when it has a button that was pressed, otherwise
  "Last 8:00 AM", the time its alarm last went off. It is a new element in the
  screen designer, so it can be moved, resized, recoloured or hidden.
- **Counters** — a new kind of entry on the Reminders tab with no alarm: it
  counts presses of its button (for example how many times the baby peed).
  Shows today's count, the last press, and a "+1 now" button on the page.
- **History.** Every alarm, done press and count is kept for 15 days. The
  reminder editor and the counter sheet list it day by day.

## [1.7.0] — 2026-12-08

### Added
- **Bulb colour and brightness.** Each bulb on the Automation tab has a colour
  picker, a warm-to-cool white slider and a brightness slider that act on the
  bulb straight away, and show what the bulb currently reports.
- **Reminders choose how the light comes on**: as it was, white (warm to cool)
  or a colour, plus a brightness.

## [1.6.1] — 2026-12-08

### Fixed
- **WiZ bulbs on newer firmware (1.38+) ignored On / Off.** These bulbs answer
  status requests but refuse unsigned commands. The Automation tab now has a
  **Signing key** field (the home's `udp_signing_key` from the WiZ app); with a
  key set, commands are signed (HMAC-SHA256). A refused command is now shown on
  the bulb's row instead of failing silently.

## [1.6.0] — 2026-12-08

### Added
- **Smart bulbs (WiZ).** A new **Automation** tab on the web page finds WiZ
  bulbs on the Wi-Fi (*Scan*), or takes one by IP address, with On / Off buttons
  to check each one and a name for it. Up to 16 bulbs.
- **Reminders can switch bulbs.** The reminder editor has a *Smart bulbs*
  section: turn the chosen bulbs on or off when the reminder fires, and switch
  them back after a set number of minutes (0 = leave them). The editor's *Test*
  switches them at once and back after 10 seconds.
- Bulbs are driven directly over the local network (UDP 38899, no cloud); each
  command is repeated until the bulb acknowledges it, and a bulb whose address
  changes is followed by its MAC. In the "sync then off" Wi-Fi mode the device
  reconnects briefly to send the command.

## [1.5.1] — 2026-12-04

### Fixed
- **Text set to a size other than a built-in font (14/16/20/24/28/36/48) did not
  appear on the device.** LVGL refuses to draw scaled (zoomed) widgets unless
  `LV_COLOR_SCREEN_TRANSP` is enabled in `lv_conf.h`; it is now on, so any pixel
  size from the screen designer is drawn.

## [1.5.0] — 2026-12-04

### Added
- **Temperature on the home screen**, read from the board's own sensor (the
  QMI8658 IMU's thermometer, falling back to the ESP32's). It is a movable,
  resizable, hideable element in the screen designer. The Display tab has a
  °C / °F switch and a correction value, with a "calibrate from a real
  thermometer" button — the board has no room sensor and runs a few degrees warm.
- **Volume per reminder** (slider in the reminder editor) and a **doorbell
  volume** slider. Around 75 is the codec's normal level; the old fixed setting
  of 90 was a +19 dB boost, which is why loud recordings distorted.

## [1.4.0] — 2026-12-04

### Added
- **Free sizes in the screen designer.** Text and images take any pixel size
  (type a number, 8–240) instead of a fixed list, so times and names can be far
  bigger than 48 px. Sizes that are not a built-in font face are drawn by scaling
  the nearest face.
- **Any audio file can be uploaded.** The web page converts it to the device's
  format (16 kHz mono WAV) in the browser before upload.

### Changed
- **A reminder with its own sound plays only that sound** — the chime no longer
  plays first. Reminders without a sound still play the chime.
- LVGL now allocates from the system heap (`LV_MEM_CUSTOM 1`) instead of a fixed
  48 KB pool, which the scaled text needs.

### Fixed
- **Stereo or 44.1/48 kHz WAV files played wrongly** (slow and distorted): the
  player assumed 16 kHz mono. It now reads the file's real format, mixes stereo
  down and resamples.

## [1.3.0] — 2026-12-04

### Added
- **Test button per reminder.** The reminder editor's **Test** shows that exact
  reminder on the device straight away — with its own sound, alert style and
  wait / display-time settings — without saving first.
- **Resizable images.** The event image on the home screen (48–160 px) and the
  alert image (96–196 px) can be resized in the screen designer.
- **Alert screen designer.** The designer has a *Home screen / Alert screen*
  switch: move, resize or hide the alert's top label, image, time and name.
- **Text colours.** Every text element has a colour picker.
- **Editable label.** The home screen's "UP NEXT" text can be changed.

### Changed
- Uploaded home-screen icons are now loaded into RAM once (needed for resizing)
  instead of being re-read from flash.

## [1.2.0] — 2026-12-04

### Added
- **Screen designer** on the web page's Display tab: a live copy of the device's
  240x280 home screen. **Drag** the current time, date, "UP NEXT" label, event
  image, event time and event name anywhere; tap one to change its **text size**
  (14 / 16 / 20 / 24 / 28 / 36 / 48) or **hide** it. Each theme keeps its own
  layout, with a reset-to-default button.
- The current time and the event time can now be sized independently in **both**
  themes, and the event image can be shown or hidden in either.
- Montserrat 24 and 36 fonts enabled (`lv_conf.h`) for the new size choices.

### Changed
- The home screen is now drawn from a saved layout table instead of fixed
  positions. Default layouts match the previous two themes, except the faint
  divider line in *Clock first* is gone and the event name is centred.

## [1.1.2] — 2026-12-04

### Added
- **Per-reminder display time.** With *Wait for my tap* off, each reminder has
  its own *Show on the display for* setting (10 s to 5 min).

### Changed
- **Next event first theme:** the event time is now as big as the main clock
  (48 px digits with a small AM/PM), above the icon and name.
- **Doorbell on/off is now a plain switch** on the Display tab, with a second
  switch for its sound, instead of a three-way selector.

## [1.1.1] — 2026-12-04

### Added
- **"Forever" for repeating reminders.** *Repeat until* can now be set to
  *Forever (day & night)* instead of a time — the reminder keeps repeating right
  round the clock, every day, with no end time.

## [1.1.0] — 2026-12-04

### Added
- **Repeating reminders.** A reminder can now repeat every 15 / 30 min, every
  1 / 2 / 3 / 4 / 6 hours, or any custom number of minutes, from its start time
  until a chosen "repeat until" time. The home screen's "up next" and the sleep
  logic both follow the repeats.
- **Alert style per reminder** — *Keep ringing* (as before), *Ring once* (chime +
  sound one time, then quiet) or *Silent* (screen only, no sound).
- **"Wait for my tap" per reminder** — on: the reminder stays on screen until you
  tap the device; off: it leaves the screen by itself after the auto-hide time
  (default 30 s, adjustable).
- **Home screen themes** — *Clock first* (big time, small next event — the
  original) and *Next event first* (the next reminder fills the screen, with a
  small clock along the bottom).
- **Doorbell mode** — *Ring + show*, *Silent (show only)* or *Off* (presses are
  ignored completely).

### Changed
- **The web page is now a mobile app-style UI**: bottom tab bar (Reminders /
  Display / Power / Media / Device), reminder cards that open a slide-up editor,
  a floating add button, toggles and segmented controls, and a save bar that
  appears when there are unsaved changes.

## [1.0.1] — 2026-07-14

Bug-fix release. Fixes found from a real serial log off the device.

### Fixed
- **Device reported "not plugged in" while plugged in.** Power detection used
  `(bool)Serial`, which is only true while a host *has the serial port open*
  (DTR) — so closing the serial monitor, or using a plain wall charger, read as
  "on battery" and the device would sleep or park Wi-Fi. Now uses the USB
  Serial/JTAG `isPlugged()` signal, which tracks real USB bus power.
- **Phantom taps from sensor noise.** The tap threshold could be set (0.05 g)
  *below the IMU's own noise floor* (idle jerk reads 0.05–0.18 g; a real finger
  tap is ~0.9 g), so noise registered as a tap every 600 ms — silently dismissing
  alerts, spuriously starting wake-up mode, and flooding the serial log. A 0.20 g
  floor is now enforced on config load, on web save, and in the IMU itself.
- **Firmware could not be uploaded, boot hung, and Wi-Fi stayed offline.** All
  one root cause: the Wi-Fi setup portal was *blocking*, freezing `setup()` for
  minutes with the SoftAP up — so the main loop never ran, USB went unresponsive
  (uploads failed), and if setup was never completed the device stayed offline
  forever. **The portal is now non-blocking**: the clock, reminders, doorbell and
  USB all stay alive while it waits to be set up.
- **Buffer overrun** in the boot-summary builder: `p += snprintf(...)` could push
  the offset past the buffer (snprintf returns what it *would* have written),
  underflowing the remaining length into a huge value.
- **Flat battery could report 100%** — unsigned underflow in the percentage maths.

### Changed
- The device now says **“Hotspot is LIVE — Alfred-Setup”** on screen while the
  setup portal is up, with the two steps to follow; the status line reads
  `setup: Alfred-Setup` instead of a misleading `offline`.
- The Wi-Fi setup page is branded **“Alfred - the reminder”** (was “WiFiManager”).
- Serial boot banner reduced to a single line.
- `build_upload.bat` retries once automatically and gives real recovery steps.

## [1.0.0] — 2026-07-14

First public release. A set-and-forget daily reminder appliance for the
Waveshare ESP32-C6-LCD-1.69, plus a companion wireless doorbell button.

### Added
- **Daily reminders** — full-screen icon + label at each scheduled time, with a
  chime then your chosen sound, ringing (on/off cycle) until you **tap** the
  device to dismiss (IMU tap detection — no touchscreen needed).
- **Self-setting clock** — syncs from the internet (NTP) at boot and hourly, and
  keeps time across power cuts via the onboard PCF85063 RTC.
- **Wireless doorbell** — a separate battery button (see `firmware/DoorbellButton`)
  deep-sleeps until pressed, then broadcasts a ring over **ESP-NOW**; the display
  shows a door screen + ding-dong + light flash. No pairing, no broker, no cloud.
- **Web config page** (served on the device's IP) — reminders, per-time-of-day
  **sleep schedule** (On / Display-off / Deep-sleep), **wake-up mode**, ring
  duration, low-battery power-saving thresholds, tap sensitivity with a live
  readout, and a ring log. Upload custom **sounds (WAV)** and **icons (PNG/JPG,
  converted in-browser)**. Everything is saved on-device — no reflashing.
- **Wake-up mode** — a silent "Awake?" prompt; tapping it starts your day and
  shifts the whole schedule to line up from your wake time (keeping your gaps).
- **Power & battery** — battery percentage on screen, soft power-latch handling,
  scheduled display-off / low-power sleep windows, and USB = always-full-power.
- **Browser web flasher** — flash the firmware straight from the GitHub Pages
  site over Web Serial; pick a published version or upload a `.bin`, no downloads.
- **One-click desktop flashers** — Windows/macOS/Linux zips with a bundled
  esptool, attached to each release.

### Security / Privacy
- **Wi-Fi is now set up from your phone via a captive portal**
  ([tzapu/WiFiManager](https://github.com/tzapu/WiFiManager)). **No Wi-Fi name or
  password is stored in the firmware**, so nothing private ships in a build or a
  release. On first boot the device opens an **`Alfred-Setup`** hotspot; a new
  **Reset Wi-Fi** button reopens it to switch networks. Credentials are saved
  on-device only.

[2.0.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v2.0.0
[1.9.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.9.0
[1.8.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.8.0
[1.7.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.7.0
[1.6.1]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.6.1
[1.6.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.6.0
[1.5.1]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.5.1
[1.5.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.5.0
[1.4.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.4.0
[1.3.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.3.0
[1.2.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.2.0
[1.1.2]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.1.2
[1.1.1]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.1.1
[1.1.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.1.0
[1.0.1]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.0.1
[1.0.0]: https://github.com/HTerminal/Alfred-the-reminder/releases/tag/v1.0.0
