#pragma once
// SwitchBot Bot over BLE (no hub). All radio work happens in a dedicated worker task;
// callers only queue a request and read a status snapshot.
//
// Protocol (OpenWonderLabs SwitchBotAPI-BLE, devicetypes/bot.md):
//   service  cba20d00-224d-11e6-9fb8-0002a5d5c51b
//   write    cba20002-224d-11e6-9fb8-0002a5d5c51b   press = 57 01 00
//   notify   cba20003-224d-11e6-9fb8-0002a5d5c51b   byte0 0x01 = OK
//   password-protected Bot: 57 11 <crc32(password), 4 bytes big endian> 00
//
// Honesty rules: a successful BLE write is NOT a physical press, a Bot acknowledgement is NOT
// a warm room. The heater's real state is never known: final state is PHYSICAL_STATE_UNKNOWN.
#include <Arduino.h>

namespace bot {

enum PressState { PS_NONE, REQUESTED, BLE_CONNECTED, COMMAND_SENT, BOT_ACKNOWLEDGED, PHYSICAL_STATE_UNKNOWN, FAILED };

struct ScanHit {
  char mac[18];
  int rssi;
  int battery;        // -1 unknown
  bool isBot;         // device type 'H' (0x48)
  bool switchMode;    // advertised mode bit (true = on/off mode, false = press mode)
};

struct Status {
  bool bleReady;
  bool busy;
  const char* activity;       // "idle", "scanning", "connecting", "pressing", ...
  PressState press;           // progress of the LAST press request
  bool acknowledged;          // Bot answered 0x01
  int responseCode;           // byte0 of the Bot response, -1 none
  char detail[64];
  uint32_t lastPressMs;       // millis() of last request
  int scanCount;
  ScanHit hits[8];
};

void begin();
bool requestScan();
bool requestConnectTest();              // connect, discover the service, disconnect (no press)
bool requestPress(const char* source);  // low level - use heater:: for policy checks
void requestDisconnect();
Status status();
const char* stateName(PressState s);
const char* responseText(int code);

// pure helpers, host-tested
size_t buildPress(uint8_t* out, const char* password);
uint32_t crc32(const uint8_t* d, size_t n);
bool normalizeMac(const char* in, char out[18]);

}  // namespace bot

// ---------------------------------------------------------------------------
//  Heating policy on top of the Bot. Every press from any source goes through here.
// ---------------------------------------------------------------------------
namespace heater {
struct Decision {
  bool allowed;
  const char* reason;
};
Decision check(const char* source);     // policy only, no side effects
Decision press(const char* source);     // check + queue the BLE press
uint32_t pressesToday();
uint32_t cooldownLeftMs();
}
