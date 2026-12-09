// =====================================================================
//  AlfredButton  -  battery "done" / counter button for Alfred (ESP32-C3)
//
//  Press the button -> the chip wakes from deep sleep, broadcasts ONE
//  "pressed" packet over ESP-NOW to Alfred, and goes straight back to
//  deep sleep (microamps). Alfred knows each button by its MAC address:
//  add it on the web page (Automation -> Buttons -> Search, then press
//  the button), then use it as a reminder's "Done button" or in a counter.
//
//    * Button : GPIO4 (= the "D2" pad on a Seeed XIAO ESP32-C3)
//               ACTIVE-HIGH -> wire the button between D2 and 3V3.
//               The internal pull-down holds it LOW when idle.
//
//  Why GPIO4: on the ESP32-C3 only GPIO0-GPIO5 can wake the chip from
//  deep sleep. Any of GPIO2/3/4/5 works - change WAKE_GPIO below.
//
//  Flashing: after a power-on (or reset) the board stays awake for
//  COLD_AWAKE_MS so USB stays connected and it can be re-flashed. Once it
//  is asleep, hold BOOT while plugging in USB to flash it again.
//
//  BOOT-button test mode (USE_BOOT_BUTTON 1, the default for now): the
//  on-board BOOT button (GPIO9, pressed = LOW) is the button, so no wiring
//  is needed. GPIO9 cannot wake the chip from deep sleep, so in this mode
//  the board stays AWAKE and must be powered from USB - not for batteries.
//  Set USE_BOOT_BUTTON to 0 for the wired, deep-sleeping battery button.
//
//  ESP32-C3-MINI-1 boards: flash_alfred_button.bat COM9 esp32c3:CDCOnBoot=cdc
//  Flash with:  esp32:esp32:XIAO_ESP32C3      (firmware\flash_alfred_button.bat COM9)
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_sleep.h>
#include <esp_random.h>
#include <driver/gpio.h>

#define USE_BOOT_BUTTON 1             // 1 = use the on-board BOOT button, stay awake (USB power)
#define BOOT_GPIO      9              // BOOT button on every ESP32-C3 board, ACTIVE-LOW
#define WAKE_GPIO      4              // deep-sleep-wake capable pin, ACTIVE-HIGH
#define BUTTON_MAGIC   0xA1F4ED01UL   // must match BUTTON_MAGIC in the display's config.h
#define SEND_ROUNDS    2              // times the packet is sent across all channels
#define COLD_AWAKE_MS  15000          // after power-on: stay awake this long (time to re-flash)
#define RELEASE_MAX_MS 3000           // wait at most this long for the finger to lift before sleeping

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint8_t  cmd;      // 2 = pressed
  uint32_t nonce;    // random per press: Alfred uses it to ignore the repeated copies
} button_msg_t;

static uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static bool radioBegin() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != ESP_OK) { Serial.println("[button] ESP-NOW init FAILED"); return false; }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BROADCAST, 6);
  peer.channel = 0; peer.encrypt = false;
  esp_now_add_peer(&peer);
  return true;
}

static void radioEnd() {
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);                 // radio fully off before sleeping
}

// Alfred sits on whatever channel the home Wi-Fi uses, so send on all of them.
static void sendPress() {
  button_msg_t msg = { BUTTON_MAGIC, 2, esp_random() };
  for (int r = 0; r < SEND_ROUNDS; r++) {
    for (int ch = 1; ch <= 13; ch++) {
      esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
      delay(4);
      esp_now_send(BROADCAST, (const uint8_t *)&msg, sizeof(msg));
      delay(4);
    }
  }
}

static void deepSleep() {
  pinMode(WAKE_GPIO, INPUT_PULLDOWN);                 // idle LOW; a press pulls it HIGH
  // A wake on a HIGH level would fire again at once if the button is still held,
  // counting one press several times - so wait for the finger to lift first.
  uint32_t t0 = millis();
  while (digitalRead(WAKE_GPIO) == HIGH && millis() - t0 < RELEASE_MAX_MS) delay(10);
  delay(40);                                          // let contact bounce settle
  gpio_pulldown_en((gpio_num_t)WAKE_GPIO);            // keep the pull-down alive through deep sleep
  gpio_pullup_dis((gpio_num_t)WAKE_GPIO);
  esp_deep_sleep_enable_gpio_wakeup(1ULL << WAKE_GPIO, ESP_GPIO_WAKEUP_GPIO_HIGH);
  esp_deep_sleep_start();                             // never returns; the chip resets on wake
}

void setup() {
#if USE_BOOT_BUTTON
  Serial.begin(115200);
  delay(400);
  pinMode(BOOT_GPIO, INPUT_PULLUP);
  bool ok = radioBegin();
  Serial.println();
  Serial.println("[button] AlfredButton - BOOT-button mode (always awake)");
  Serial.print("[button] MAC address: ");
  Serial.println(WiFi.macAddress());
  Serial.println("[button] On Alfred's web page: Automation -> Buttons -> Search, then press BOOT.");
  bool bootDown = false;
  for (;;) {
    bool down = digitalRead(BOOT_GPIO) == LOW;
    if (down && !bootDown) {
      Serial.println("[button] pressed -> sending");
      if (ok) sendPress();
    }
    bootDown = down;
    delay(30);                                        // also debounces the contact
  }
#endif
  bool pressed = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;

  if (pressed) {                                      // the normal, battery path: send and sleep
    if (radioBegin()) { sendPress(); radioEnd(); }
    deepSleep();
  }

  // Power-on / reset: show the MAC (to add the button by hand) and stay awake for flashing.
  Serial.begin(115200);
  delay(400);
  WiFi.mode(WIFI_STA);
  Serial.println();
  Serial.println("[button] AlfredButton - power-on");
  Serial.print("[button] MAC address: ");
  Serial.println(WiFi.macAddress());
  Serial.println("[button] On Alfred's web page: Automation -> Buttons -> Search, then press the button.");
  WiFi.mode(WIFI_OFF);

  // A press during this window is sent too, so the button can be added right after flashing.
  pinMode(WAKE_GPIO, INPUT_PULLDOWN);
  uint32_t t0 = millis();
  bool wasDown = false;
  while (millis() - t0 < COLD_AWAKE_MS) {
    bool down = digitalRead(WAKE_GPIO) == HIGH;
    if (down && !wasDown) {
      Serial.println("[button] pressed -> sending");
      if (radioBegin()) { sendPress(); radioEnd(); }
    }
    wasDown = down;
    delay(20);
  }
  Serial.println("[button] deep sleeping now - press the button to wake");
  Serial.flush();
  deepSleep();
}

void loop() {
  // never runs: setup() handles the press and deep-sleeps; a wake restarts setup().
}
