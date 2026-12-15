# Alfred — the reminder 🍽️⏰

A **set‑and‑forget daily reminder appliance** on the **[Waveshare ESP32‑C6‑LCD‑1.69](https://www.waveshare.com/esp32-c6-lcd-1.69.htm)**
(240×280 IPS). It shows a clock and your next reminder, and at each scheduled time it
throws up a **full‑screen food image + label**, plays a **chime then a voice prompt**,
and rings until you **tap it** to dismiss (no touchscreen — it uses the onboard motion
sensor). Everything is configured from a **built‑in web page that works like a phone
app** — reminders, sounds, icons, a drag‑and‑drop **screen designer**, a day/night
**sleep schedule**, and a **wake‑up mode**. It doubles as a **wireless doorbell**
display over ESP‑NOW, and can switch **WiZ smart bulbs** when a reminder fires.

The clock **sets itself from the internet** (NTP) and is backed by an onboard **RTC**,
so it never drifts and survives power cuts — and keeps working with **no Wi‑Fi at all**.

![device screens](docs/img/hero.png)

---

## ✨ Features

- **Reminders, once or repeating** — full‑screen image + name with a sound. Once a day, or every N minutes until a set time or forever.
- **Your choice of alert** — keep ringing, ring once, or silent; wait for a tap or leave the screen by itself; its own volume per reminder.
- **No touchscreen needed** — tap anywhere on the device; the **QMI8658 IMU** detects the tap (adjustable sensitivity).
- **App‑style web page** — bottom tabs, cards and a Save bar; made for a phone, fine on a laptop. Nothing to reflash.
- **Screen designer** — a live copy of the device screen: drag the clock, date, image, event and temperature anywhere, set any size and colour, or hide them from a simple list. Two home pages (shown alone or in turn) plus the alert screen.
- **Any audio file** — upload MP3/WAV/M4A/OGG; the browser converts it to the device's format.
- **Temperature on screen** — from the board's sensor with a one‑tap calibration, or real room temperature and humidity from a wireless **ESP‑01S + DHT11** sensor. See [Room sensor](#-room-sensor-esp01s--dht11).
- **Self‑setting clock** — NTP over Wi‑Fi + onboard **PCF85063 RTC** backup. Boots and runs from the RTC even with no Wi‑Fi.
- **Wireless doorbell** — a separate battery button broadcasts a “ring” over **ESP‑NOW**; the display shows a wiggling bell + a doorbell sound.
- **Sleep schedule** — per‑time‑of‑day windows: **On / Display‑off / Deep‑sleep** to save battery.
- **Wake‑up mode** — a silent “Awake?” screen; tap it and the whole day’s reminders shift to line up from your wake time (gaps preserved).
- **Battery aware** — on‑screen battery gauge, low‑battery auto power‑saving, and a **USB = always full power** rule.
- **Smart bulbs** — reminders can switch **Philips WiZ** bulbs on or off, in a chosen colour and brightness, and switch them back after a delay. Local network only, no cloud. See [Smart bulbs (WiZ)](#-smart-bulbs-wiz).
- **Done buttons, counters & history** — a battery ESP32 button marks a reminder as done (the time shows on the display) or just counts presses; 15 days of history on the web page. See [Buttons, counters & history](#-buttons-counters--history).
- **Ring log** — last 100 doorbell rings with date & time, viewable on the web page.
- **Boot summary** — a 3‑second recap of your plan on power‑up.

## 📸 Screenshots

| Home | Reminder alert | Doorbell | Wake‑up | Going to sleep |
|---|---|---|---|---|
| ![](docs/img/home.png) | ![](docs/img/alert.png) | ![](docs/img/doorbell.png) | ![](docs/img/awake.png) | ![](docs/img/sleeping.png) |

**Web page** (laid out like a phone app):

| Reminders | Reminder editor | Screen designer | Automation |
|---|---|---|---|
| <img src="docs/img/web-reminders.jpg" width="200"> | <img src="docs/img/web-editor.jpg" width="200"> | <img src="docs/img/web-designer.jpg" width="200"> | <img src="docs/img/web-automation.jpg" width="200"> |

---

## ⚡ Quick install (no tools)

**Flash from your browser** 👉 **[open the Web Flasher](https://hterminal.github.io/Alfred-the-reminder/)**
(Chrome/Edge on desktop): pick a release, plug the board in via USB‑C, pick the port,
and flash — nothing to download.

Prefer a desktop app? Grab the latest **[Release](https://github.com/hterminal/Alfred-the-reminder/releases)** and use the
**one‑click flasher** — `esptool` is bundled, nothing to install:

| OS | Download | Run |
|----|----------|-----|
| Windows | `ReminderESP32-flasher-windows.zip` | double‑click **flash‑windows.bat** |
| macOS | `ReminderESP32-flasher-macos.zip` | double‑click **flash‑mac.command** (right‑click → Open the first time) |
| Linux | `ReminderESP32-flasher-linux.zip` | run **./flash‑linux.sh** |

Plug the board in via USB‑C, run the flasher, then open the **IP shown on the device
screen** to configure it. The binaries are built automatically by
[GitHub Actions](.github/workflows/build.yml) — every version tag (`v*`) publishes a Release.

---

## 🧰 Hardware

| Part | Notes |
|---|---|
| **[Waveshare ESP32‑C6‑LCD‑1.69](https://www.waveshare.com/esp32-c6-lcd-1.69.htm)** | the main display. ST7789V2 240×280, ES8311 audio codec + speaker, PCF85063 RTC, QMI8658 IMU, 16 MB flash, Li‑Po connector. — [product page](https://www.waveshare.com/esp32-c6-lcd-1.69.htm) · [wiki/docs](https://www.waveshare.com/wiki/ESP32-C6-LCD-1.69) |
| **A second ESP (optional)** | the wireless doorbell button — a **Seeed XIAO ESP32‑C3** (recommended) or any ESP32/ESP32‑C3 + a push‑button. |
| Li‑Po battery (optional) | for cordless use. See **Power & battery** below — the board has a firmware power‑latch. |

**Key pins on the display board** (already set in `config.h`, taken from the board schematic):

```
LCD ST7789 : CLK 1  MOSI 2  DC 3  RST 4  CS 5  BL 6      (SPI, active-high backlight)
I2C bus    : SDA 8  SCL 7   -> RTC 0x51, ES8311 0x18, IMU 0x6B
I2S audio  : MCLK 19  BCLK 20  WS 22  DOUT 23  DIN 21
Battery    : ADC GPIO0 (reads 1/3 of pack), EN GPIO15 (power-latch, held HIGH by firmware)
Buttons    : BOOT 9   PWR 18
```

---

## 🚀 Build & flash

### Libraries

| Library | Version | Source |
|---|---|---|
| **esp32 board core** | ≥ 3.0 (tested 3.3.10) | *esp32 by Espressif* |
| **lvgl** | **8.3.11** (exact) | by kisvegabor |
| **GFX Library for Arduino** | latest (tested 1.6.6) | by moononournation |
| **SensorLib** | latest | QMI8658 IMU (tap) |
| **ArduinoJson** | 7.x | web config |
| **WiFiManager** | 2.0.17 | by tzapu — phone Wi‑Fi setup portal |

`Wire`, `WiFi`, `WebServer`, `ESP_I2S`, `esp_now` are built into the ESP32 core. The
ES8311 codec driver is **bundled** in `firmware/ReminderESP32/src/es8311/` (no install).

### Windows — one‑liners (recommended)

Everything is scripted with `.bat` files in `firmware/`:

```bat
setup.bat            :: ONE-TIME on a new PC — installs the core + all libraries + lv_conf.h
build_upload.bat     :: compile + flash the display board on COM8
build_upload.bat COM5:: ...on a specific port
build_only.bat       :: just compile (no flashing)
list_ports.bat       :: show which COM port the board is on
flash_button.bat COM9:: flash the doorbell-button firmware onto the SECOND ESP
```

> The scripts fall back to `arduino-cli` on your PATH if the bundled `arduino-cli.exe`
> isn’t present, so install [arduino‑cli](https://arduino.github.io/arduino-cli/) once
> if you’re on a fresh machine.

### The FQBN (important)

```
esp32:esp32:esp32c6:PartitionScheme=custom,CDCOnBoot=cdc,FlashSize=16M
```

- **`FlashSize=16M`** — this board has 16 MB flash; omit it and the bootloader is built for 4 MB → boot loop.
- **`PartitionScheme=custom`** — uses `partitions.csv` (3 MB app + ~13 MB LittleFS for sounds/images).
- **`CDCOnBoot=cdc`** — Serial logs come out the USB‑C port.

### lv_conf.h

`setup.bat` copies the bundled `firmware/lv_conf.h` into your Arduino `libraries/` folder.
It sets `LV_COLOR_DEPTH 16`, `LV_COLOR_16_SWAP 0`, and enables Montserrat fonts 14/16/20/24/28/36/48, and turns on `LV_COLOR_SCREEN_TRANSP` (needed for free‑size text).

---

## ⚙️ First run & configuring

1. Flash it — `build_upload.bat COM8`. **No Wi‑Fi credentials are stored in the
   firmware**, so nothing private ever ships in a build or release. (Timezone
   defaults to India `IST‑5:30` in `config.h`.)
2. **Set up Wi‑Fi from your phone (one time).** On first boot the device raises its
   own hotspot and the screen says **“Hotspot is LIVE — `Alfred-Setup`”** with the
   two steps. On your phone, join the **`Alfred-Setup`** Wi‑Fi; a captive portal
   opens automatically → pick your home network and enter its password. The
   credentials are saved on the device.
   (Powered by [tzapu/WiFiManager](https://github.com/tzapu/WiFiManager).)
   The portal is **non‑blocking** — the clock, reminders, doorbell and USB all keep
   working while it waits, so the device never freezes and you can always reflash it.
   *If you skip setup it simply runs offline from the RTC — reminders still fire.*
3. Once connected the screen shows a **3‑second plan summary**, then the clock, and
   the **IP address** appears at the top (or `offline` if Wi‑Fi isn’t set up).
4. Open that **IP in a browser** → the config page.
5. Moving to a new network later? Use **Reset Wi‑Fi** on the config page — it forgets
   the saved network and reopens the `Alfred-Setup` hotspot.

### The web page

The page is laid out like a phone app, with six tabs along the bottom. Changes are kept in the page until you press **Save**.

- **Reminders** — a card per reminder; tap one to edit it, **+** to add. **Test** in the editor shows that reminder on the device immediately. Each has a time, name, sound and icon, plus:
  - **Repeat** — once a day, or every 15/30 min, 1/2/3/4/6 hours or a custom number of minutes, until a time you choose — or **Forever** (day & night).
  - **Alert** — *Keep ringing* (10 s on / 10 s off until dismissed), *Ring once*, or *Silent* (screen only).
  - **Wait for my tap** — stay on screen until you tap the device, or leave the display by itself after a time you pick (10 s – 5 min).
  - **Volume** — per reminder. Around 75 is normal level; higher boosts the sound and can distort loud recordings.
  - **Smart bulbs** — turn chosen bulbs on or off with the reminder (see below).
  - **Done button** and **History** — see [Buttons, counters & history](#-buttons-counters--history). The same tab also lists your **Counters**.
- **Display** — home screen pages (page 1, page 2, or both in turn every few seconds), a **screen designer** for the home and alert screens (a live copy of the device screen: drag any element to move it, tap it to resize, recolour or hide it; images can be resized too), doorbell on/off switch, doorbell sound switch, doorbell volume and how long the door screen stays on, temperature unit and calibration, Wake‑up mode. Text can be any pixel size, not only the built‑in font sizes.
- **Power** — sleep schedule windows (**On / Display‑off / Deep‑sleep**; uncovered hours stay On), low‑battery thresholds, Wi‑Fi mode.
- **Media** — upload any audio file and PNG/JPG icons straight from the browser (both are converted to the device's format in‑browser). Delete with the × buttons.
- **Automation** — add and control Philips WiZ smart bulbs, and add remote buttons. See [Smart bulbs (WiZ)](#-smart-bulbs-wiz) and [Buttons, counters & history](#-buttons-counters--history).
- **Device** — tap sensitivity (with a live “tap force” readout), *Test alert*, *Deep sleep test*, *Reboot*, *Reset Wi‑Fi* (reopens the phone setup portal), and the log of the last 100 doorbell rings.

Everything is saved to `/config.json` on the device — **no reflashing to change settings.**

### Wake‑up mode

Turn it on and the screen shows a **silent “Awake?”** prompt (no sound) until you **tap**
the device. On tap, the first reminder fires immediately and the **whole day’s reminders
shift** so they line up from your wake moment — **keeping the gaps you configured**
(e.g. if breakfast was 2 h 30 after almonds, it still is). It re‑arms every morning.
Turn it off to go back to your fixed clock times.

---

## 💡 Smart bulbs (WiZ)

Alfred can switch **Philips WiZ** bulbs (the box says *WiZ Connected*) when a reminder
fires — for example a warm light at wake‑up that turns itself off 15 minutes later.
It talks to the bulbs directly over your Wi‑Fi (UDP port 38899); no cloud, no account,
and the WiZ app, Alexa and Google keep working alongside. WiZ smart plugs use the same
protocol. **Philips Hue is a different system and is not supported.**

### 1. Prepare the bulb (WiZ app)

1. Set the bulb up in the WiZ app as usual, on the **same Wi‑Fi network** as Alfred.
2. In the WiZ app's settings, turn on **Allow local communication** (under Security).
3. Bulbs on newer firmware (1.38 and later) also refuse commands that are not signed.
   Either set the app's Security option to **allow all controls**, or use a signing
   key (step 4 below). Until one of these is done the bulb shows up in a scan but
   does not react, and its row says **Refused**.

### 2. Add the bulb (Automation tab)

1. Open the Alfred web page and go to the **Automation** tab.
2. Press **Scan for WiZ bulbs**, then **Add** on each bulb found. If the scan finds
   nothing, type the bulb's IP address (from your router or the WiZ app) and press **Add**.
3. Use **On / Off** to check it is the right bulb, give it a name, and press **Save**.
   Up to 16 bulbs. If the router later gives a bulb a new address, Alfred follows it.
4. *Only if a bulb says Refused:* paste your home's `udp_signing_key` (32 characters,
   from the WiZ app's local‑integration export) into **Signing key** and press Save.
   Signed commands need the device clock to be right, so Wi‑Fi time sync must have run.

Each bulb row also has a **colour picker**, a **white (warm → cool)** slider and a
**brightness** slider. They act on the bulb straight away and show what it reports.

### 3. Use it in a reminder

Open a reminder on the **Reminders** tab and find **Smart bulbs**:

| Setting | What it does |
|---|---|
| **Leave alone / Turn on / Turn off** | what happens to the bulbs when the reminder fires |
| Bulb chips | tap the bulbs this reminder should switch |
| **Light** (Turn on only) | *As it was*, *White* (warm → cool) or a *Colour* |
| **Brightness** (Turn on only) | 10–100 %, or 0 to leave it as it was |
| **… again after N minutes** | switch back after this long; 0 leaves the bulbs that way |

**Test** in the editor switches the bulbs immediately and, if a switch‑back is set,
back again after 10 seconds, so you don't have to wait.

### Good to know

- Alfred needs Wi‑Fi to reach a bulb. In the *“sync then off”* Wi‑Fi mode it reconnects
  briefly when a reminder fires, so the bulb reacts a few seconds late.
- In the scheduled *Deep sleep* power mode the switch‑back can be up to a minute late.
- Saving a changed bulb list cancels a switch‑back that is still counting down.
- Other brands (e.g. Qubo plugs) are not supported — they have no documented local control.

---

## 🔘 Buttons, counters & history

A **button** is a second small ESP32 (an ESP32‑C3 is ideal) on a battery. It sleeps
until pressed, sends Alfred one ESP‑NOW packet, and sleeps again. Alfred tells
buttons apart by their MAC address, so you can have several (up to 8).

### Build a button

- Firmware: `firmware/AlfredButton/AlfredButton.ino`. Flash it with
  `flash_alfred_button.bat COM9` (same board options as the doorbell button).
- Wire a push‑button between **GPIO4** (the **D2** pad on a XIAO ESP32‑C3) and **3V3**.
  On the C3 only GPIO0–5 can wake deep sleep; change `WAKE_GPIO` to use another of them.
- After power‑on it stays awake 15 seconds (so it can be re‑flashed) and prints its
  MAC address on the serial port. After that it deep‑sleeps; to flash it again, hold
  **BOOT** while plugging in USB.

### Add it to Alfred

On the web page: **Automation → Buttons → Search for a button**, then press the
button. It appears in the list — press **Add**, give it a name, **Save**. You can
also type the MAC address by hand.

### Use it

- **Done button** — in a reminder's editor choose the button under *Done button*.
  When you press it Alfred records the time, dismisses that reminder if it is
  ringing, and shows a short note on the display. One button can serve several
  reminders: the press goes to the one ringing now, else the one that rang last.
- **On the display** — under the next reminder a small grey line shows
  **Done 8:05 AM** (the last press), or **Last 8:00 AM** (the last time its alarm
  went off) when it has no button or it was never pressed. It is an element in the
  screen designer, so you can move, resize, recolour or hide it.
- **Counters** — on the Reminders tab, **+ Add counter**. A counter has no alarm; it
  only counts presses of its button (for example how many times the baby peed).
  The card shows today's count and the last press; **+1 now** counts from the page.
- **History** — every alarm, done press and count is kept for **15 days**. Open a
  reminder or a counter to see it day by day.

Like the doorbell, a press is only heard while Alfred's radio is awake — not during
the scheduled *Deep sleep* power mode.

---

## 🌡️ Room sensor (ESP‑01S + DHT11)

The board's own sensor reads the warm circuit board, not the room. A cheap
**ESP‑01S on a DHT11 module** gives Alfred the real room temperature and humidity.
You can run up to 8 of them.

- Firmware: `firmware/AlfredSensor/AlfredSensor.ino` (DHT11 data on **GPIO2**, as on
  the usual ESP‑01S DHT11 board; no library needed). A ready-built copy is in
  `docs/sensor/`.
- The first time, build and flash by serial with arduino‑cli (ESP8266 core, the
  ESP‑01S in programming mode):
  ```bat
  arduino-cli compile --fqbn esp8266:esp8266:generic firmware\AlfredSensor
  arduino-cli upload  --fqbn esp8266:esp8266:generic -p COM8 firmware\AlfredSensor
  ```
- To flash several, run `firmwarelash_alfred_sensor.bat COM8`: it compiles once, then
  flashes one ESP‑01S after another — plug in the next and press a key.
- Plug the ESP‑01S into the DHT11 board and power it (5 V, or one Li‑ion cell). It
  sends a reading over ESP‑NOW every 30 seconds — no Wi‑Fi password, no pairing.
- On the web page, **Automation → Room sensors** lists every sensor heard, live.
  Give each a name. Switch on **On the display** (up to 4) to get a movable line
  for it in the screen designer; the others are only watched on the web page.
- The display's *Temperature* item uses a room sensor automatically (or pick one,
  or the board sensor). A sensor that is silent for 5 minutes shows `--`.

### Updating sensors over the air

1. Build the new sketch and put the `.bin` on a web server your Wi‑Fi can reach,
   at a plain `http://` address.
2. On **Automation → Sensor update**, paste that address and press **Update this
   sensor** (or **Update every sensor**).
3. Alfred sends the sensor your Wi‑Fi name, password and the address over ESP‑NOW.
   The sensor joins Wi‑Fi, downloads and flashes the file, and restarts. Progress
   shows in the sensor list.

That message is encrypted and signed with `ALFRED_KEY`. **Change the key** in both
`firmware/ReminderESP32/config.h` and `AlfredSensor.ino` (same text in both) — the
default in this repository is public.

For battery use, set `SLEEP_SECONDS` in the sketch; the ESP‑01S then needs GPIO16
wired to RST to wake up, and picks up an update at its next reading.

---

### Home Assistant as well

`firmware/AlfredSensorHA` is an [ESPHome](https://esphome.io) version of the same sensor: it
reports to Home Assistant over Wi-Fi **and** to Alfred over ESP-NOW. Copy
`secrets.example.yaml` to `secrets.yaml`, fill it in, then run `esphome compile room-sensor.yaml`.
After flashing, join the **Room Sensor Setup** network once to choose your Wi-Fi. Use the same
access point as Alfred, because both must be on the same channel. Update it with ESPHome, not
from Alfred's page.

## 🔔 Doorbell system (ESP‑NOW)

A **second ESP** acts as a wireless doorbell button. When pressed it broadcasts a tiny
`{magic, "ring"}` packet over **ESP‑NOW on every Wi‑Fi channel** (no pairing, no router,
no MQTT). The display listens and, on receiving it, shows a **wiggling bell** + plays the
ring sound for the configured duration, then returns to the clock.

**Button firmware:** `firmware/DoorbellButton/DoorbellButton.ino`

- Default board: **Seeed XIAO ESP32‑C3**. Wire a push‑button between the **D2 pad (GPIO4)** and **3V3** (active‑HIGH). GPIO4 is one of the C3’s deep‑sleep‑capable pins.
- It **deep‑sleeps** between presses and wakes on the button (µA‑level) — after ringing it waits a few seconds, prints “going to sleep”, then sleeps again.
- Flash it:
  ```bat
  flash_button.bat COM9              :: XIAO ESP32-C3 (default)
  flash_button.bat COM9 esp32c3      :: a generic C3
  flash_button.bat COM9 esp32        :: a classic ESP32
  ```

> ⚠️ **C3 deep‑sleep only wakes from GPIO0–5.** The board’s BOOT button (GPIO9) can’t wake
> deep sleep, which is why the wake button lives on **GPIO4 (D2)**. If you want *both* an
> external button **and** BOOT to wake it, that needs light sleep instead — ask.

The magic value must match on both sides (`DOORBELL_MAGIC` in `config.h` / the button sketch).

---

## 🔋 Power & battery

Read straight off the board schematic — these are the non‑obvious bits:

- **GPIO15 (BAT_EN) is a soft power‑latch.** On battery the board is only powered while
  the firmware holds GPIO15 **HIGH** — it drives it HIGH first thing at boot. On USB the
  board is powered regardless (VBUS feeds the system rail).
- **On‑screen battery gauge** — GPIO0 reads ⅓ of the pack voltage; the % shows top‑right.
- **USB = always full power.** Whenever it’s plugged in, the display stays on and Wi‑Fi
  stays connected — the sleep schedule and power‑saving apply **only on battery**.
- **“Deep sleep” on battery is actually light sleep.** True deep sleep on the ESP32‑C6
  would drop GPIO15 and power the board off (it can’t hold a high‑power‑domain pin across
  deep sleep). So the scheduled “Deep sleep” mode uses **light sleep** — it keeps the
  latch alive, blanks the screen, and still wakes for reminders.
- The **“Deep sleep now (test)”** web button does a real `esp_deep_sleep_start()` and wakes
  itself after 20 s — useful for measuring current **on USB** (on battery it powers off).

---

## 🎵 Sounds & 🖼️ images

- **Default WAVs** live in `firmware/data/sounds/` (16 kHz mono 16‑bit, made with `ffmpeg`).
  Reminders fall back to a generated chime if a WAV is missing, so voice prompts are optional.
- The **easy way** to load sounds/icons is the **web page uploaders** — they write into the
  device’s LittleFS filesystem, no reflashing.
- **Icons:** the browser converts any PNG/JPG into the on‑device format (196 px alert +
  104 px preview, RGB565) with a transparent‑background composite on black. Built‑in food
  icons are C arrays under `firmware/ReminderESP32/src/images/`.
- Cropped, transparent product icons are in `firmware/assets/png/1_*.png` if you want to
  upload nicer photos.

---

## 🗂️ Project layout

```
reinderesp/
├─ README.md                     ← you are here
├─ docs/img/                     ← the screenshots above
└─ firmware/
   ├─ ReminderESP32/             ← the DISPLAY firmware (the main sketch)
   │  ├─ ReminderESP32.ino       ← main loop: LVGL, Wi-Fi/NTP, scheduler, power
   │  ├─ config.h                ← timezone, pins, feature toggles (no Wi-Fi password — set from phone)
   │  ├─ ui.*  schedule.*  audio.*  imu.*  rtc.*  espnow.*  webconfig.*  ringlog.*  iot.*  hist.*
   │  ├─ partitions.csv          ← 16 MB layout (3 MB app + LittleFS)
   │  └─ src/es8311/  src/images/
   ├─ DoorbellButton/            ← the wireless doorbell BUTTON firmware (2nd ESP)
   ├─ AlfredSensor/              ← the ESP-01S + DHT11 room sensor firmware
   ├─ AlfredButton/              ← the battery "done" / counter BUTTON firmware
   ├─ data/sounds/               ← default reminder/ring WAVs (LittleFS)
   ├─ assets/                    ← icon-generation scripts + source PNGs
   ├─ *.bat                      ← setup / build / flash helpers (Windows)
   └─ lv_conf.h                  ← the LVGL config used for this project
```

---

## 🛟 Troubleshooting

| Symptom | Fix |
|---|---|
| Boot loop / `partition exceeds flash chip size` | make sure the FQBN has **`FlashSize=16M`** |
| Colours look swapped | flip `LV_COLOR_16_SWAP` in `lv_conf.h` |
| Everything upside‑down | `LCD_ROTATION` (0/2) in `config.h` |
| Screen blank | pins wrong — this repo’s `config.h` matches the C6‑LCD‑1.69 |
| No sound | check the I2S pins in `config.h`; reminders still work with the built‑in chime |
| I2C scan finds nothing | put the right SDA/SCL first in `I2C_CANDIDATES` (`config.h`) |
| Clock stuck `--:--`, shows `offline` | Wi‑Fi not set up / wrong password — join **`Alfred-Setup`** from a phone to (re)configure, or use *Reset Wi‑Fi*; the RTC still keeps time once seeded |
| WiZ bulb found by Scan but won't switch (row says *Refused*) | newer bulb firmware wants signed commands — allow all controls in the WiZ app's Security settings, or enter the signing key on the Automation tab |
| WiZ bulb not found by Scan | check it is on the same Wi‑Fi and *Allow local communication* is on in the WiZ app; or add it by IP |
| Web page unreachable | in Wi‑Fi *“sync then off”* mode the page is only up ~60 s after boot / a Save — press **Reboot** |
| Board won’t stay on from battery | the firmware must be flashed (it holds the GPIO15 power‑latch) — on USB it always runs |
| Uploaded image blank on the alert screen | filenames longer than the icon field truncate — keep icon names short; the firmware rebuilds `<base>.bin` |

Watch the serial log at **115200** baud for `[i2c]`, `[pwr]`, `[wifi]`, `[cfg]`, `[deepsleep]` lines.

---

## Credits

Built for the Waveshare **ESP32‑C6‑LCD‑1.69**. Uses [LVGL](https://lvgl.io),
[Arduino_GFX](https://github.com/moononournation/Arduino_GFX), SensorLib, ArduinoJson,
[WiFiManager](https://github.com/tzapu/WiFiManager) (by tzapu), and Waveshare’s ES8311
driver. Pins verified against the board schematic and the `78/xiaozhi-esp32` board config.

> _AI was used as an assistant while designing and building this project._
