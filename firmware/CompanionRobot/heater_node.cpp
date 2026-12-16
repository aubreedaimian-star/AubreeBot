#include "heater_node.h"
#include "config.h"
#include "eventlog.h"
#include "netclient.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <freertos/semphr.h>

#ifndef HOST_TEST
namespace node {

static SemaphoreHandle_t g_mtx = nullptr;
static Status g_st;                       // guarded by g_mtx
static bool g_pressQueued = false;        // guarded by g_mtx
static char g_pressSource[24] = "";
static char g_mode[12]="";
static uint32_t g_queuedAt=0;
static IPAddress g_ip;
static bool g_ipKnown = false;
static uint32_t g_lastOkMs = 0;
static uint32_t g_lastPollMs = 0;

bool configured() { return NODE_HOST[0] != 0 && strlen(NODE_TOKEN) >= 12; }

static void setDetail(const char* d) {
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  strlcpy(g_st.detail, d, sizeof(g_st.detail));
  xSemaphoreGive(g_mtx);
}

static bool resolve() {
  if (g_ipKnown) return true;
  String host = NODE_HOST;
  IPAddress ip;
  if (ip.fromString(host.c_str())) { g_ip = ip; g_ipKnown = true; return true; }
  if (host.endsWith(".local")) {
    host = host.substring(0, host.length() - 6);
    ip = MDNS.queryHost(host.c_str(), 2000);
    if ((uint32_t)ip != 0) { g_ip = ip; g_ipKnown = true; return true; }
    return false;
  }
  if (WiFi.hostByName(host.c_str(), ip)) { g_ip = ip; g_ipKnown = true; return true; }
  return false;
}

// One short HTTP/1.1 request. Returns the HTTP status, or -1 on any network problem. body gets the response body.
static int httpCall(const char* method, const char* path, char* body, size_t cap) {
  WiFiClient c;
  if (!c.connect(g_ip, 80, NODE_CONNECT_MS)) { g_ipKnown = false; return -1; }   // re-resolve next time
  c.setNoDelay(true);
  char req[384];
  int n = snprintf(req, sizeof(req),
                   "%s %s HTTP/1.1\r\nHost: heater-node\r\nX-Device-Token: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
                   method, path, NODE_TOKEN);
  if (n <= 0 || n >= (int)sizeof(req) || c.write((const uint8_t*)req, n) != (size_t)n) { c.stop(); return -1; }
  static char buf[2200];
  size_t len = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < NODE_READ_MS && len < sizeof(buf) - 1) {
    int a = c.available();
    if (a > 0) {
      int r = c.read((uint8_t*)buf + len, (size_t)a < sizeof(buf) - 1 - len ? a : sizeof(buf) - 1 - len);
      if (r > 0) len += r;
      continue;
    }
    if (!c.connected()) break;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  c.stop();
  buf[len] = 0;
  int code = nodelogic::httpStatusCode(buf);
  const char* b = nodelogic::httpBody(buf);
  if (body && cap) strlcpy(body, b ? b : "", cap);
  return code;
}

static void pollStatus() {
  static char body[1900];
  int code = httpCall("GET", "/status", body, sizeof(body));
  nodelogic::Snap sn;
  if (code == 200 && nodelogic::parseStatus(body, sn)) {
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_st.snap = sn;
    g_lastOkMs = millis() ? millis() : 1;
    strlcpy(g_st.detail, "ok", sizeof(g_st.detail));
    xSemaphoreGive(g_mtx);
  } else if (code == 401) {
    setDetail("node rejected the token (NODE_TOKEN differs)");
  } else if (code == 503) {
    setDetail("node has no NODE_TOKEN set");
  } else {
    setDetail(code < 0 ? "node not reachable" : "unexpected answer from node");
  }
}

static void doPress() {
  char src[24];
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  strlcpy(src, g_pressSource, sizeof(src));
  xSemaphoreGive(g_mtx);
  char body[160];
  char path[90];
  snprintf(path,sizeof(path),"/press?id=%lu&auto=%d&confirm=%d",
           (unsigned long)(esp_random()|1u),!strcmp(src,"auto-preheat"),!strcmp(src,"reheat-confirm"));
  int code = httpCall("POST", path, body, sizeof(body)); // never retry
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_st.lastPressHttp = code;
  if (code == 202) g_st.lastAcceptedMs = millis() ? millis() : 1;
  g_pressQueued = false;
  xSemaphoreGive(g_mtx);
  if (code == 202) LOGI("NODE", "press accepted by the node (%s)", src);
  else if (code == 409) LOGI("NODE", "press refused by the node (lockout or busy)");
  else LOGE("NODE", "press request failed (HTTP %d)", code);
  g_lastPollMs = millis()-NODE_POLL_MS;
}

static void worker(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(100));
    bool ready=configured() && net::connected() && resolve();
    char mode[12];
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    bool want=g_pressQueued;
    strlcpy(mode,g_mode,sizeof(mode));
    g_mode[0]=0;
    if((want || mode[0]) && (!ready || millis()-g_queuedAt>3000)) {
      strlcpy(g_st.detail,"expired or disconnected; command discarded",sizeof(g_st.detail));
      if(want) g_st.lastPressHttp=-1;
      g_pressQueued=want=false; mode[0]=0;
    }
    xSemaphoreGive(g_mtx);
    if(!ready){vTaskDelay(pdMS_TO_TICKS(500));continue;}
    if (want) doPress();
    if(mode[0]) {
      char path[48],body[80];
      snprintf(path,sizeof(path),"/mode?mode=%s",mode);
      if(httpCall("POST",path,body,sizeof(body))!=200) LOGE("NODE","mode change failed");
      g_lastPollMs=millis()-NODE_POLL_MS;
    }
    if (millis() - g_lastPollMs >= NODE_POLL_MS) { g_lastPollMs = millis(); pollStatus(); }
  }
}

void begin() {
  g_mtx = xSemaphoreCreateMutex();
  g_st = Status();
  strlcpy(g_st.detail, "not polled yet", sizeof(g_st.detail));
  if (!configured()) {
    LOGI("NODE", "no NODE_HOST/NODE_TOKEN in secrets.h: heater presses use the SwitchBot BLE Bot");
    return;
  }
  xTaskCreatePinnedToCore(worker, "node", 6144, nullptr, 1, nullptr, 0);
  LOGI("NODE", "heater node client started (host from secrets.h)");
}

bool requestPress(const char* source) {
  if (!configured()) return false;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  bool ok = !g_pressQueued && !g_mode[0] && net::connected();
  if(ok) g_queuedAt=millis();
  if (ok) { g_pressQueued = true; g_st.lastPressHttp = 0; strlcpy(g_pressSource, source ? source : "?", sizeof(g_pressSource)); }
  xSemaphoreGive(g_mtx);
  return ok;
}

Status status() {
  Status s;
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  s = g_st;
  s.pressPending = g_pressQueued;
  uint32_t ok = g_lastOkMs;
  xSemaphoreGive(g_mtx);
  s.configured = configured();
  s.ageMs = ok ? millis() - ok : 0xFFFFFFFFu;
  s.reachable = ok && s.ageMs <= NODE_STALE_MS && net::connected();
  if(!s.reachable || s.snap.sensorAge+s.ageMs/1000>=29) {
    s.snap.radiatorValid=s.snap.pressAllowed=false;
    strlcpy(s.snap.state,s.reachable?"NO_DATA":"OFFLINE",sizeof(s.snap.state));
    strlcpy(s.snap.trend,"unknown",sizeof(s.snap.trend));
    s.snap.rate=NAN;
  }
  return s;
}

bool requestMode(const char* mode) {
  if(!mode || (strcmp(mode,"robot") && strcmp(mode,"manual") && strcmp(mode,"local"))) return false;
  if(!status().reachable) return false;
  xSemaphoreTake(g_mtx,portMAX_DELAY);
  bool ok=!g_pressQueued && !g_mode[0];
  if(ok) {strlcpy(g_mode,mode,sizeof(g_mode)); g_queuedAt=millis();}
  xSemaphoreGive(g_mtx);
  return ok;
}

static String number(float v){return isfinite(v)?String(v,2):String("null");}
String extraJson(const Status& n) {
  const auto& s=n.snap;
  String j=",\"state\":\""+String(n.pressPending?"REQUESTED":s.state)+"\",\"mode\":\""+s.mode+"\"";
  j+=",\"trend\":\""+String(s.trend)+"\",\"rate_c_min\":"+number(s.rate);
  j+=",\"peak_c\":"+number(s.peak)+",\"baseline_c\":"+number(s.baseline);
  j+=",\"rise_c\":"+number(s.radiatorValid?s.tempC-s.baseline:NAN);
  j+=",\"drop_c\":"+number(s.radiatorValid?s.peak-s.tempC:NAN);
  j+=",\"press_count\":"+String(s.pressCount)+",\"press_epoch\":"+(s.pressEpoch?String(s.pressEpoch):String("null"));
  j+=",\"press_pending\":"+String(n.pressPending?"true":"false");
  return j;
}

uint32_t lastAcceptedMs() {
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  uint32_t v = g_st.lastAcceptedMs;
  xSemaphoreGive(g_mtx);
  return v;
}

void printTo(Print& p) {
  if (!configured()) { p.println("[NODE] not configured (NODE_HOST/NODE_TOKEN missing in secrets.h): the BLE Bot is used"); return; }
  Status s = status();
  p.printf("[NODE] reachable=%d age=%s pending=%d lastPressHttp=%d detail=%s\n", s.reachable,
           s.ageMs == 0xFFFFFFFFu ? "never" : String(s.ageMs / 1000).c_str(), s.pressPending, s.lastPressHttp, s.detail);
  if (s.snap.parsed) {
    p.printf("[NODE] radiator %s%.1f C | press allowed=%d busy=%d lockout=%lus | verdict=%s (max rise %.1f C)\n",
             s.snap.radiatorValid ? "" : "NO DATA ", s.snap.tempC, s.snap.pressAllowed, s.snap.pressBusy,
             (unsigned long)s.snap.lockoutS, s.snap.verdict, s.snap.maxRiseC);
  }
}

}  // namespace node
#endif  // HOST_TEST
