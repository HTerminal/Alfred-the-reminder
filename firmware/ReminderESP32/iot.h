#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Automation / IoT: WiZ smart bulbs (and WiZ plugs) on the same Wi-Fi, driven over the
// local network (UDP 38899, no cloud). Reminders can switch any set of them on or off
// and switch them back after a delay.
#define MAX_BULBS 16           // a reminder picks its bulbs with a 16-bit mask
#define WIZ_PORT  38899

struct Bulb {
  char name[20];
  char ip[16];                 // last known address (follows the bulb by MAC if DHCP moves it)
  char mac[13];                // 12 hex digits, "" until the bulb has answered once
};
// How a bulb should look when it is switched on.
struct BulbLook {
  uint8_t  mode;               // 0 = as it was last, 1 = white (temp), 2 = colour (rgb)
  uint32_t rgb;                // 0xRRGGBB
  uint16_t temp;               // white temperature in kelvin, 2200 (warm) .. 6500 (cool)
  uint8_t  dim;                // brightness 10..100 %, 0 = as it was last
};
extern Bulb g_bulbs[MAX_BULBS];
extern int  g_bulbCount;
// Newer WiZ firmware (1.38+) only obeys *signed* commands unless the WiZ app's security
// setting allows all local control. The key is the home's "udp_signing_key" (32 hex digits)
// from the WiZ app's local-integration export; "" = send unsigned.
extern char g_wizKey[33];

void bulbs_to_json(JsonArray a);        // [{name,ip,mac}]
void bulbs_from_json(JsonVariant v);    // replaces the list (ignored unless it is an array)

void iot_loop();                        // call every loop: sends queued commands, runs the "switch back" timers
bool iot_busy();                        // a command is waiting to go out (keep Wi-Fi up / don't nap)

// A reminder fired: switch every bulb in `mask` on/off now; revertSecs > 0 switches them back afterwards.
// `look` (may be null) sets the colour / brightness the bulbs come on with.
void iot_trigger(uint16_t mask, bool on, uint32_t revertSecs, const BulbLook *look);

bool iot_set_ip(const char *ip, bool on, const BulbLook *look);   // web page controls; false = bad or off-network address
void iot_scan(JsonArray out);               // ~1.3 s broadcast discovery -> [{ip,mac,on}]
void iot_status(JsonArray out);             // ~0.5 s poll of the saved bulbs -> [{ip,online,on,dim,col|temp}]
