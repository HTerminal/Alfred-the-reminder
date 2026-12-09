#pragma once
#include <stdint.h>

// ESP-NOW link: the doorbell button, the remote "done"/counter buttons and the room
// sensors. WiFi (STA) must be started first.
bool espnow_begin();
void espnow_loop();           // call every loop: sends queued sensor-update commands
bool espnow_ring_pending();   // true once when a valid "ring" broadcast arrives
bool espnow_button_pending(uint8_t mac[6]);   // true once per press of a remote button; fills in its MAC

// Room sensors (firmware/AlfredSensor: ESP-01S + DHT11) send a reading every 30 s.
// Alfred answers each one with its Wi-Fi channel, so the sensor can stay on that channel
// and hear commands - which is how an over-the-air update is started from the web page.
#define MAX_SENSORS      8
#define SENSOR_FRESH_MS  300000UL          // a reading older than 5 min is not shown
#define SENSOR_NO_READING (-32768)         // t10 when the sensor is alive but its DHT11 does not answer
enum { OTA_NONE = 0, OTA_JOINING = 1, OTA_DOWNLOADING = 2, OTA_DONE = 3, OTA_FAILED = 4, OTA_SENDING = 9 };
struct SensorReading {
  uint8_t  mac[6];
  int16_t  t10;        // temperature, 0.1 C
  uint16_t h10;        // relative humidity, 0.1 %
  uint32_t at;         // millis() of the last reading
  uint16_t fw;         // sensor firmware version x100 (0 = an old sketch that does not say)
  uint8_t  otaPhase;   // OTA_* : progress of an update started from the web page
  uint8_t  otaPct;
  int16_t  otaErr;
  uint32_t otaAt;      // millis() of the last update news
};
int  espnow_sensors(SensorReading *out, int max);                // every sensor heard since boot
bool espnow_sensor_pick(const char *mac12, SensorReading *out);  // "" = the freshest one, else that MAC; false if none fresh

// Tell a sensor to update itself from `url` (a .bin on your own server). It is sent the
// Wi-Fi name and password Alfred uses, encrypted with ALFRED_KEY. false = sensor not
// known, Alfred not on Wi-Fi, or the URL is too long.
bool espnow_ota_start(const char *mac12, const char *url);
