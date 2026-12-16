#include "switchbot.h"
#include "config.h"
#include "settings.h"
#include "eventlog.h"
#include "netclient.h"

// ============================================================================
//  Pure helpers (also compiled by the host tests)
// ============================================================================
namespace bot {

uint32_t crc32(const uint8_t* d, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

size_t buildPress(uint8_t* out, const char* password) {
  if (!password || !password[0]) {
    out[0] = 0x57;
    out[1] = 0x01;
    out[2] = 0x00;
    return 3;
  }
  uint32_t c = crc32((const uint8_t*)password, strlen(password));
  out[0] = 0x57;
  out[1] = 0x11;
  out[2] = (uint8_t)(c >> 24);
  out[3] = (uint8_t)(c >> 16);
  out[4] = (uint8_t)(c >> 8);
  out[5] = (uint8_t)c;
  out[6] = 0x00;
  return 7;
}

bool normalizeMac(const char* in, char out[18]) {
  int hex = 0;
  char buf[13];
  for (const char* p = in; *p; p++) {
    if (isxdigit((unsigned char)*p)) {
      if (hex >= 12) return false;
      buf[hex++] = (char)tolower((unsigned char)*p);
    } else if (*p != ':' && *p != '-' && *p != ' ') {
      return false;
    }
  }
  if (hex != 12) return false;
  for (int i = 0; i < 6; i++) {
    out[i * 3] = buf[i * 2];
    out[i * 3 + 1] = buf[i * 2 + 1];
    out[i * 3 + 2] = i < 5 ? ':' : 0;
  }
  return true;
}

const char* stateName(PressState s) {
  static const char* n[] = {"NONE", "REQUESTED", "BLE_CONNECTED", "COMMAND_SENT", "BOT_ACKNOWLEDGED",
                            "PHYSICAL_STATE_UNKNOWN", "FAILED"};
  return (unsigned)s < 7 ? n[s] : "?";
}

const char* responseText(int code) {
  switch (code) {
    case -1: return "no response";
    case 0x01: return "OK";
    case 0x02: return "error while executing";
    case 0x03: return "busy";
    case 0x04: return "protocol version incompatible";
    case 0x05: return "command not supported";
    case 0x06: return "low battery";
    case 0x07: return "device is encrypted (password needed)";
    case 0x08: return "device is unencrypted (remove BOT_PASSWORD)";
    case 0x09: return "wrong password";
    case 0x0A: return "encryption method not supported";
    default: return "unknown code";
  }
}

}  // namespace bot

#ifndef HOST_TEST
#include "heater_node.h"
#include <Preferences.h>
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

namespace bot {

static const char* SVC_UUID = "cba20d00-224d-11e6-9fb8-0002a5d5c51b";
static const char* TX_UUID = "cba20002-224d-11e6-9fb8-0002a5d5c51b";   // we write here
static const char* RX_UUID = "cba20003-224d-11e6-9fb8-0002a5d5c51b";   // Bot notifies here

enum Cmd : uint8_t { C_SCAN, C_CONNECT, C_PRESS, C_DISCONNECT };

static QueueHandle_t g_q = nullptr;
static SemaphoreHandle_t g_mtx = nullptr;
static Status g_st = {};
static bool g_bleInit = false;
static BLEClient* g_client = nullptr;
static BLERemoteCharacteristic* g_tx = nullptr;
static volatile int g_resp = -1;
static volatile bool g_gotResp = false;
static uint32_t g_connectedAt = 0;

// target found during the scan (kept so connect() uses the right address type)
static BLEAdvertisedDevice* g_target = nullptr;
static char g_targetMac[18] = "";

static void setActivity(const char* a) {
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.activity = a;
  xSemaphoreGive(g_mtx);
}

static void setPress(PressState s, const char* detail = nullptr) {
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.press = s;
  if (detail) strlcpy(g_st.detail, detail, sizeof(g_st.detail));
  xSemaphoreGive(g_mtx);
  LOGI("BOT", "press state -> %s%s%s", stateName(s), detail ? ": " : "", detail ? detail : "");
}

static bool isSwitchBotAdv(BLEAdvertisedDevice& d, ScanHit& hit) {
  int n = d.getServiceDataCount();
  for (int i = 0; i < n; i++) {
    BLEUUID u = d.getServiceDataUUID(i);
    if (u.equals(BLEUUID((uint16_t)0x0d00)) || u.equals(BLEUUID((uint16_t)0xfd3d))) {
      String sd = d.getServiceData(i);
      if (sd.length() < 1) return false;
      uint8_t type = (uint8_t)sd[0] & 0x7F;
      hit.isBot = type == 0x48;                       // 'H' = WoHand (Bot)
      hit.switchMode = sd.length() > 1 && ((uint8_t)sd[1] & 0x80);
      hit.battery = sd.length() > 2 ? ((uint8_t)sd[2] & 0x7F) : -1;
      return true;
    }
  }
  return false;
}

class ScanCb : public BLEAdvertisedDeviceCallbacks {
 public:
  bool stopOnTarget = false;
  void onResult(BLEAdvertisedDevice d) override {
    ScanHit hit = {};
    if (!isSwitchBotAdv(d, hit)) return;
    normalizeMac(d.getAddress().toString().c_str(), hit.mac);
    hit.rssi = d.getRSSI();
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    bool known = false;
    for (int i = 0; i < g_st.scanCount; i++) known |= strcmp(g_st.hits[i].mac, hit.mac) == 0;
    if (!known && g_st.scanCount < 8) g_st.hits[g_st.scanCount++] = hit;
    xSemaphoreGive(g_mtx);
    if (g_targetMac[0] && strcmp(hit.mac, g_targetMac) == 0) {
      delete g_target;
      g_target = new BLEAdvertisedDevice(d);
      if (stopOnTarget) BLEDevice::getScan()->stop();
    }
  }
};
static ScanCb g_scanCb;

static bool ensureBle() {
  if (g_bleInit) return true;
  if (!BLEDevice::init(BLE_DEVICE_NAME)) {
    LOGE("BOT", "BLE init failed (memory?)");
    return false;
  }
  BLEScan* s = BLEDevice::getScan();
  s->setAdvertisedDeviceCallbacks(&g_scanCb, false, true);
  s->setActiveScan(true);
  s->setInterval(100);
  s->setWindow(90);
  g_bleInit = true;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.bleReady = true;
  xSemaphoreGive(g_mtx);
  LOGI("BOT", "BLE stack started, free heap %u", (unsigned)ESP.getFreeHeap());
  return true;
}

static void scan(bool forTarget) {
  setActivity(forTarget ? "searching bot" : "scanning");
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.scanCount = 0;
  xSemaphoreGive(g_mtx);
  g_scanCb.stopOnTarget = forTarget;
  BLEScan* s = BLEDevice::getScan();
  s->start(BOT_SCAN_SECONDS, false);
  s->clearResults();
}

static void onNotify(BLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  if (len >= 1) {
    g_resp = data[0];
    g_gotResp = true;
  }
}

static void disconnectNow() {
  if (g_client && g_client->isConnected()) g_client->disconnect();
  g_tx = nullptr;
}

static bool connectBot(char* why, size_t whyLen) {
  if (g_client && g_client->isConnected() && g_tx) return true;
  const Settings& st = settings::get();
  if (!st.botMac[0] || !normalizeMac(st.botMac, g_targetMac)) {
    strlcpy(why, "no valid Bot MAC saved (use 'bot scan' then 'bot save <mac>')", whyLen);
    return false;
  }
  delete g_target;
  g_target = nullptr;
  scan(true);
  if (!g_target) {
    snprintf(why, whyLen, "Bot %s not seen in %d s scan", g_targetMac, BOT_SCAN_SECONDS);
    return false;
  }
  setActivity("connecting");
  if (!g_client) g_client = BLEDevice::createClient();
  if (!g_client->connect(g_target)) {
    strlcpy(why, "BLE connect failed", whyLen);
    return false;
  }
  BLERemoteService* svc = g_client->getService(SVC_UUID);
  if (!svc) {
    strlcpy(why, "SwitchBot service not found", whyLen);
    disconnectNow();
    return false;
  }
  g_tx = svc->getCharacteristic(TX_UUID);
  BLERemoteCharacteristic* rx = svc->getCharacteristic(RX_UUID);
  if (!g_tx) {
    strlcpy(why, "write characteristic not found", whyLen);
    disconnectNow();
    return false;
  }
  if (rx && rx->canNotify()) rx->registerForNotify(onNotify);
  else LOGI("BOT", "notify characteristic missing: acknowledgement will not be available");
  g_connectedAt = millis();
  return true;
}

static void doPress() {
  char why[64] = "";
  setActivity("pressing");
  if (!connectBot(why, sizeof(why))) {
    setPress(FAILED, why);
    return;
  }
  setPress(BLE_CONNECTED);
  uint8_t cmd[8];
  size_t n = buildPress(cmd, BOT_PASSWORD);
  g_gotResp = false;
  g_resp = -1;
  if (!g_tx->writeValue(cmd, n, true)) {
    setPress(FAILED, "BLE write failed");
    disconnectNow();
    return;
  }
  setPress(COMMAND_SENT);
  uint32_t t0 = millis();
  while (!g_gotResp && millis() - t0 < BOT_RESPONSE_TIMEOUT_MS) vTaskDelay(pdMS_TO_TICKS(20));
  int code = g_gotResp ? g_resp : -1;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.responseCode = code;
  g_st.acknowledged = code == 0x01;
  xSemaphoreGive(g_mtx);
  if (code == 0x01) {
    setPress(BOT_ACKNOWLEDGED, "Bot reported OK");
    // the Bot moved its arm; whether the heater accepted the press is unknown
    setPress(PHYSICAL_STATE_UNKNOWN, "Bot OK; heater state not measurable");
  } else if (code == -1) {
    setPress(PHYSICAL_STATE_UNKNOWN, "command written, no acknowledgement");
  } else {
    char d[64];
    snprintf(d, sizeof(d), "Bot code 0x%02X: %s", code, responseText(code));
    setPress(FAILED, d);
  }
  disconnectNow();          // never retry automatically: a second press may change the heater timer
}

static void worker(void*) {
  for (;;) {
    Cmd c;
    if (xQueueReceive(g_q, &c, pdMS_TO_TICKS(1000)) != pdTRUE) {
      // drop an idle "bot connect" test connection after 30 s
      if (g_client && g_client->isConnected() && millis() - g_connectedAt > 30000) {
        disconnectNow();
        LOGI("BOT", "idle connection closed");
      }
      continue;
    }
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_st.busy = true;
    xSemaphoreGive(g_mtx);
    if (ensureBle()) {
      switch (c) {
        case C_SCAN: {
          g_targetMac[0] = 0;
          scan(false);
          Status s = status();
          LOGI("BOT", "scan done: %d SwitchBot device(s)", s.scanCount);
          for (int i = 0; i < s.scanCount; i++)
            Serial.printf("[BOT]   %s rssi=%d battery=%d%% %s %s\n", s.hits[i].mac, s.hits[i].rssi, s.hits[i].battery,
                          s.hits[i].isBot ? "Bot" : "other SwitchBot device",
                          s.hits[i].isBot ? (s.hits[i].switchMode ? "(switch mode)" : "(press mode)") : "");
          break;
        }
        case C_CONNECT: {
          char why[64] = "";
          if (connectBot(why, sizeof(why))) LOGI("BOT", "connected, service + characteristics found");
          else LOGE("BOT", "connect test failed: %s", why);
          break;
        }
        case C_PRESS: doPress(); break;
        case C_DISCONNECT: disconnectNow(); LOGI("BOT", "disconnected"); break;
      }
    } else if (c == C_PRESS) {
      setPress(FAILED, "BLE unavailable");
    }
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_st.busy = false;
    g_st.activity = "idle";
    xSemaphoreGive(g_mtx);
  }
}

void begin() {
  g_mtx = xSemaphoreCreateMutex();
  g_q = xQueueCreate(4, sizeof(Cmd));
  g_st.activity = "idle (BLE starts on first use)";
  g_st.responseCode = -1;
  // BLE stack is started lazily by the worker: saves ~100 KB RAM until the Bot is used
  xTaskCreatePinnedToCore(worker, "ble", 6144, nullptr, 2, nullptr, 0);
}

static bool queue(Cmd c) {
  if (!g_q) return false;
  Status s = status();
  if (s.busy || uxQueueMessagesWaiting(g_q) > 0) return false;
  return xQueueSend(g_q, &c, 0) == pdTRUE;
}

bool requestScan() { return queue(C_SCAN); }
bool requestConnectTest() { return queue(C_CONNECT); }
void requestDisconnect() { queue(C_DISCONNECT); }

bool requestPress(const char* source) {
  if (!queue(C_PRESS)) return false;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.press = REQUESTED;
  g_st.acknowledged = false;
  g_st.responseCode = -1;
  snprintf(g_st.detail, sizeof(g_st.detail), "requested by %s", source);
  g_st.lastPressMs = millis();
  xSemaphoreGive(g_mtx);
  LOGI("BOT", "press requested by %s", source);
  return true;
}

Status status() {
  Status s;
  if (!g_mtx) {
    memset(&s, 0, sizeof(s));
    s.activity = "not started";
    s.responseCode = -1;
    return s;
  }
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  s = g_st;
  xSemaphoreGive(g_mtx);
  return s;
}

}  // namespace bot

// ============================================================================
//  Heating policy
// ============================================================================
namespace heater {

static uint32_t g_lastPress = 0;
static bool g_everPressed = false;
static uint32_t g_today = 0;
static int g_dayKey = -1;
static Preferences policy;
static bool policyLoaded=false, policyOK=false;

static void loadPolicy(){
  if(policyLoaded) return;
  policyLoaded=true;
  policyOK=policy.begin("heatpolicy",false);
  if(!policyOK) return;
  uint32_t saved=policy.getUInt("budget",0);
  if(saved){
    g_today=saved&255u;
    g_dayKey=int(saved>>8)-1;
    // Reboot must not clear an active lock. Without trusted time restart the wait.
    time_t last=(time_t)policy.getUInt("at",0);
    time_t now=time(nullptr);
    if(!last || !net::timeValid() || now<last || now-last<HEAT_PRESS_COOLDOWN_MS/1000) {
      g_everPressed=true; g_lastPress=millis();
    }
  }
}

static void rollDay() {
  loadPolicy();
  if (!net::timeValid()) return;
  time_t t = time(nullptr);
  struct tm tmv;
  localtime_r(&t, &tmv);
  int key = tmv.tm_year * 400 + tmv.tm_yday;
  if(g_dayKey<0) {g_dayKey=key;return;}
  if (key > g_dayKey) {
    g_dayKey = key;
    g_today = 0;
  }
}

uint32_t pressesToday() {
  rollDay();
  return g_today;
}

uint32_t cooldownLeftMs() {
  loadPolicy();
  if (!g_everPressed) return 0;
  uint32_t e = millis() - g_lastPress;
  return e >= HEAT_PRESS_COOLDOWN_MS ? 0 : HEAT_PRESS_COOLDOWN_MS - e;
}

Decision check(const char* source) {
  loadPolicy();
  if(!policyOK) return {false,"cannot persist heating limits"};
  bool automatic=source && !strcmp(source,"auto-preheat");
  const Settings& st = settings::get();
  if (!st.heatControl) return {false, "heating control is disabled (enable it on the dashboard or 'heat control on')"};
  if (node::configured()) {                // the Wi-Fi heater node is the press mechanism
    if (cooldownLeftMs() > 0) return {false, "cooldown: the timer was pressed less than 10 minutes ago"};
    if (pressesToday() >= HEAT_MAX_PRESSES_DAY) return {false, "daily press limit reached"};
    node::Status n = node::status();
    if (!n.reachable) return {false, "heater node not reachable (no recent answer) - not pressing blind"};
    if (n.pressPending) return {false, "a press to the heater node is already in progress"};
    if(!n.snap.radiatorValid) return {false,"fresh DHT22 reading required"};
    if(automatic && strcmp(n.snap.mode,"robot")) return {false,"robot control not enabled on node"};
    if(!strcmp(n.snap.state,"REHEAT_NEEDED") && (!source || (strcmp(source,"reheat-confirm") && strcmp(source,"status"))))
      return {false,"confirm heater timer is off before reheating"};
    if (!n.snap.pressAllowed) return {false, "heater node refuses: its own lockout or the servo is busy"};
    return {true, "ok"};
  }
  char mac[18];
  if(automatic) return {false,"preheating requires a verifiable heater node"};
  if (!st.botMac[0] || !bot::normalizeMac(st.botMac, mac)) return {false, "no SwitchBot MAC saved"};
  if (cooldownLeftMs() > 0) return {false, "cooldown: the Bot was pressed less than 10 minutes ago"};
  if (pressesToday() >= HEAT_MAX_PRESSES_DAY) return {false, "daily press limit reached"};
  bot::Status s = bot::status();
  if (s.busy) return {false, "Bluetooth is busy"};
  return {true, "ok"};
}

Decision press(const char* source) {
  Decision d = check(source);
  if (!d.allowed) {
    LOGI("HEAT", "press from %s refused: %s", source, d.reason);
    return d;
  }
  // Reserve before enqueueing. Unknown delivery still consumes a request.
  rollDay();
  uint32_t budget=(uint32_t(g_dayKey+1)<<8)|(g_today+1);
  policyOK=policy.putUInt("at",net::timeValid()?uint32_t(time(nullptr)):0)==4 &&
           policy.putUInt("budget",budget)==4;
  if(!policyOK) return {false,"cannot save request budget"};
  g_lastPress=millis(); g_everPressed=true; ++g_today;
  if(node::configured()){
    if(!node::requestPress(source)) return {false,"node busy or disconnected"};
    return {true,"request queued; wait for acceptance and DHT22 verification"};
  }
  if (!bot::requestPress(source)) return {false, "Bluetooth is busy"};
  return {true, "press requested; heater state cannot be confirmed"};
}

}  // namespace heater
#endif  // HOST_TEST
