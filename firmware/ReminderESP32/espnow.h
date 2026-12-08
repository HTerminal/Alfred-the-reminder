#pragma once
#include <stdint.h>

// ESP-NOW receiver for the doorbell button. WiFi (STA) must be started first.
bool espnow_begin();
bool espnow_ring_pending();   // true once when a valid "ring" broadcast arrives
bool espnow_button_pending(uint8_t mac[6]);   // true once per press of a remote button; fills in its MAC
