#pragma once
#include <stdint.h>

// ESP-NOW receiver for the doorbell button. WiFi (STA) must be started first.
bool espnow_begin();
bool espnow_ring_pending();   // true once when a valid "ring" broadcast arrives

// Room sensors (firmware/AlfredSensor: ESP-01S + DHT11) broadcast a reading every 30 s.
#define MAX_SENSORS      4
#define SENSOR_FRESH_MS  300000UL          // a reading older than 5 min is not used
struct SensorReading { uint8_t mac[6]; int16_t t10; uint16_t h10; uint32_t at; };   // 0.1 C, 0.1 %RH, millis()
int  espnow_sensors(SensorReading *out, int max);                // every sensor heard since boot
bool espnow_sensor_pick(const char *mac12, SensorReading *out);  // "" = the freshest one, else that MAC; false if none fresh
bool espnow_button_pending(uint8_t mac[6]);   // true once per press of a remote button; fills in its MAC
