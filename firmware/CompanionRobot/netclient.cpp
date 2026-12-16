#include "netclient.h"
#include "config.h"
#include "eventlog.h"
#include <WiFiUdp.h>
#include <ESPmDNS.h>

// Optional second network (e.g. home + classroom). Old secrets.h files without it still compile.
#ifndef WIFI_SSID2
#define WIFI_SSID2 ""
#endif
#ifndef WIFI_PASSWORD2
#define WIFI_PASSWORD2 ""
#endif

#define SERVER_CONNECT_TIMEOUT_MS 4000
#define WIFI_RECONNECT_MIN_MS     2000
#define WIFI_RECONNECT_MAX_MS     30000

namespace net {

// ============================================================================
//  Wi-Fi supervision
// ============================================================================
static volatile bool     g_connected = false;
static uint32_t          g_lastAttempt = 0;
static uint32_t          g_backoff = WIFI_RECONNECT_MIN_MS;
static volatile uint8_t  g_lastReason = 0;
static volatile bool     g_gotIpEvent = false;
static volatile bool     g_discEvent = false;
static bool              g_noCredentials = false;
static bool              g_mdnsStarted = false;
static bool g_apStarted = false;
static uint32_t g_lastAPAttempt = 0;
static bool apConfigured() {
  const size_t len = strlen(ROBOT_AP_PASSWORD);
  return len >= 12 && len <= 63 && strlen(WEB_PASSWORD) >= 8;
}
bool hotspotReady() {
#if defined(ARDUINO_ARCH_ESP32)
  return g_apStarted && (WiFi.getMode() & WIFI_AP) && WiFi.softAPIP().toString() == ROBOT_AP_IP;
#else
  return false;
#endif
}
static void startHotspot() {
#if defined(ARDUINO_ARCH_ESP32)
  g_lastAPAttempt = millis();
  g_apStarted = false;
  if (!apConfigured()) {
    LOGE("AP", "hotspot off: check AP key and dashboard password");
    return;
  }
  IPAddress local;
  if (!local.fromString(ROBOT_AP_IP) ||
      !WiFi.softAP(ROBOT_AP_SSID, ROBOT_AP_PASSWORD, 1, false, 4) ||
      !WiFi.softAPConfig(local, local, IPAddress(255,255,255,0), IPAddress(192,168,4,10))) {
    WiFi.softAPdisconnect(true);
    LOGE("AP", "hotspot unavailable; retry in 30 seconds");
    return;
  }
  g_apStarted = true;
  LOGI("AP", "%s local dashboard http://%s/", ROBOT_AP_SSID, ROBOT_AP_IP);
#endif
}

// Known networks, tried in turn until one connects.
struct Net { const char* ssid; const char* pass; };
static const Net kNets[] = { {WIFI_SSID, WIFI_PASSWORD}, {WIFI_SSID2, WIFI_PASSWORD2} };
static int  g_netCount = 0;
static int  g_netIdx = 0;
static int  g_failsOnNet = 0;
#define WIFI_TRIES_PER_NET 2

static void beginCurrent() {
  WiFi.begin(kNets[g_netIdx].ssid, kNets[g_netIdx].pass);
  // Lower TX power: cuts the radio's current peaks, which together with the speaker browned out the
  // board on a laptop USB port (2026-12-11). Fine indoors near the access point; raise if RSSI < -75 dBm.
  WiFi.setTxPower(WIFI_TX_POWER);
  Serial.printf("[WIFI] connecting to \"%s\" ...\n", kNets[g_netIdx].ssid);
}

static void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      g_connected = true;
      g_gotIpEvent = true;
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      g_connected = false;
      g_discEvent = true;
      g_lastReason = info.wifi_sta_disconnected.reason;
      break;
    default:
      break;
  }
}

void begin() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);           // lower latency, avoids audio underruns
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(HOSTNAME);
  WiFi.onEvent(onWifiEvent);
  // softAP enables the AP interface alongside the station, even without upstream Wi-Fi.
  startHotspot();
  WiFi.setTxPower(WIFI_TX_POWER);
  g_netCount = (strlen(WIFI_SSID2) > 0) ? 2 : 1;
  if (strlen(WIFI_SSID) == 0) {
    LOGE("WIFI", "WIFI_SSID is empty: copy secrets.example.h to secrets.h. Running offline.");
    g_noCredentials = true;
    return;
  }
  g_netIdx = 0;
  beginCurrent();
  g_lastAttempt = millis();
}

void loop() {
  if (g_gotIpEvent) {
    g_gotIpEvent = false;
    g_backoff = WIFI_RECONNECT_MIN_MS;
    g_failsOnNet = 0;
    LOGI("WIFI", "connected ssid=%s ip=%s rssi=%d dBm", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
    Serial.print("Dashboard IP: ");
    Serial.println(WiFi.localIP());
    if (!g_mdnsStarted && MDNS.begin(HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      g_mdnsStarted = true;
    }
    if (g_mdnsStarted) Serial.printf("Dashboard name: http://%s.local\n", HOSTNAME);
  }
  if (g_discEvent) {
    g_discEvent = false;
    LOGE("WIFI", "disconnected (reason %u)", (unsigned)g_lastReason);
  }
  if (apConfigured() && millis() - g_lastAPAttempt >= 30000) {
    g_lastAPAttempt = millis();
    if (!hotspotReady()) startHotspot();
  }
  if (g_noCredentials) return;
  if (!g_connected && millis() - g_lastAttempt >= g_backoff) {
    g_lastAttempt = millis();
    WiFi.disconnect(false);
    if (g_netCount > 1 && ++g_failsOnNet >= WIFI_TRIES_PER_NET) {   // give the other network a turn
      g_failsOnNet = 0;
      g_netIdx = (g_netIdx + 1) % g_netCount;
      g_backoff = WIFI_RECONNECT_MIN_MS;
    }
    beginCurrent();
    g_backoff = min<uint32_t>(g_backoff * 2, WIFI_RECONNECT_MAX_MS);
  }
}

bool connected() { return g_connected && WiFi.status() == WL_CONNECTED; }

bool waitConnected(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (!connected() && millis() - t0 < timeoutMs) delay(50);   // loop() runs in the main task
  return connected();
}

void forceReconnect() {
  g_connected = false;
  g_backoff = WIFI_RECONNECT_MIN_MS;
  g_lastAttempt = 0;
}

void printStatus() {
  if (hotspotReady()) Serial.printf("[AP] %s http://%s/\n", ROBOT_AP_SSID, ROBOT_AP_IP);
  if (connected()) {
    Serial.printf("[WIFI] connected ssid=%s ip=%s rssi=%d dBm\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(),
                  WiFi.RSSI());
  } else {
    Serial.printf("[WIFI] NOT connected (status=%d, last reason=%u)\n", (int)WiFi.status(), (unsigned)g_lastReason);
  }
}

// ============================================================================
//  Backend discovery
// ============================================================================
static IPAddress g_srvIp;
static uint16_t  g_srvPort = 0;
static char      g_srvStr[40] = "";

static bool discover(IPAddress& ip, uint16_t& port) {
  WiFiUDP udp;
  if (!udp.begin(0)) return false;
  for (int attempt = 0; attempt < 3; attempt++) {
    IPAddress targets[2] = {WiFi.broadcastIP(), IPAddress(255, 255, 255, 255)};
    for (int t = 0; t < 2; t++) {
      udp.beginPacket(targets[t], DISCOVERY_PORT);
      udp.print("VC_DISCOVER_V1");
      udp.endPacket();
    }
    uint32_t t0 = millis();
    while (millis() - t0 < 1200) {
      int n = udp.parsePacket();
      if (n > 0) {
        char buf[64];
        int r = udp.read((uint8_t*)buf, sizeof(buf) - 1);
        if (r > 0) {
          buf[r] = 0;
          if (!strncmp(buf, "VC_HERE_V1 ", 11)) {
            port = (uint16_t)atoi(buf + 11);
            ip = udp.remoteIP();
            udp.stop();
            return port != 0;
          }
        }
      }
      delay(10);
    }
  }
  udp.stop();
  return false;
}

bool resolveServer(bool forceDiscovery) {
  if (!connected()) return false;
  if (g_srvPort != 0 && !forceDiscovery) return true;

  if (strlen(BACKEND_HOST) > 0) {
    IPAddress ip;
    if (!ip.fromString(BACKEND_HOST)) {
      // allow host names too
      if (!WiFi.hostByName(BACKEND_HOST, ip)) {
        Serial.printf("[NET] cannot resolve BACKEND_HOST \"%s\"\n", BACKEND_HOST);
        return false;
      }
    }
    g_srvIp = ip;
    g_srvPort = BACKEND_PORT;
  } else {
    Serial.println("[NET] discovering backend via UDP broadcast ...");
    IPAddress ip;
    uint16_t port;
    if (!discover(ip, port)) {
      Serial.println("[NET] discovery failed (set BACKEND_HOST in secrets.h, check Windows firewall)");
      return false;
    }
    g_srvIp = ip;
    g_srvPort = port;
  }
  snprintf(g_srvStr, sizeof(g_srvStr), "%s:%u", g_srvIp.toString().c_str(), (unsigned)g_srvPort);
  Serial.printf("[NET] backend = %s\n", g_srvStr);
  return true;
}

bool serverKnown() { return g_srvPort != 0; }
const char* serverString() { return g_srvStr; }
bool hasCredentials() { return !g_noCredentials; }

// ============================================================================
//  Time (NTP, UK time zone)
// ============================================================================
void timeBegin() { configTzTime(TZ_UK, "pool.ntp.org", "time.google.com"); }
bool timeValid() { return time(nullptr) > 1700000000; }
void setManualTime(time_t epoch) {
  struct timeval tv = {epoch, 0};
  settimeofday(&tv, nullptr);
  setenv("TZ", TZ_UK, 1);
  tzset();
}

void forgetServer() {
  g_srvPort = 0;
  g_srvStr[0] = 0;
}

// ============================================================================
//  Exchange (chunked upload + dechunked download)
// ============================================================================
static const size_t SEND_CHUNK_BYTES = 3200;   // 100 ms of audio per HTTP chunk
static const size_t HDR_RESERVE = 10;          // room for "XXXX\r\n" in front of the payload
static uint8_t      g_sendBuf[HDR_RESERVE + SEND_CHUNK_BYTES + 2];

Exchange::Exchange() {
  _status = 0;
  _chunked = false;
  _contentLength = -1;
  _bodyRead = 0;
  _chunkLeft = 0;
  _needCrlf = false;
  _done = false;
  _rate = 0;
  _transcript[0] = 0;
  _sendLen = 0;
}

bool Exchange::connectedNow() { return _cli.connected(); }

bool Exchange::beginRequest(const char* method, const char* path, bool chunkedBody) {
  _status = 0;
  _chunked = false;
  _contentLength = -1;
  _bodyRead = 0;
  _chunkLeft = 0;
  _needCrlf = false;
  _done = false;
  _rate = 0;
  _transcript[0] = 0;
  _sendLen = 0;
  if (!connected() || !serverKnown()) return false;
  _cli.stop();
  if (!_cli.connect(g_srvIp, g_srvPort, SERVER_CONNECT_TIMEOUT_MS)) {
    Serial.printf("[NET] connect to %s failed\n", g_srvStr);
    return false;
  }
  _cli.setNoDelay(true);

  char hdr[512];
  int n = snprintf(hdr, sizeof(hdr),
                   "%s %s HTTP/1.1\r\n"
                   "Host: %s\r\n"
                   "User-Agent: companion-robot/" FW_VERSION "\r\n"
                   "Accept: application/octet-stream\r\n"
                   "X-Device-Id: companion-%012llx\r\n"
                   "X-Robot-Port: 80\r\n"
                   "X-Sample-Rate: %d\r\n"
                   "X-Audio-Format: pcm_s16le;channels=1\r\n",
                   method, path, g_srvStr, (unsigned long long)ESP.getEfuseMac(), AUDIO_RATE);
  if (strlen(DEVICE_TOKEN) > 0) n += snprintf(hdr + n, sizeof(hdr) - n, "X-Device-Token: %s\r\n", DEVICE_TOKEN);
  if (chunkedBody) {
    n += snprintf(hdr + n, sizeof(hdr) - n, "Content-Type: application/octet-stream\r\nTransfer-Encoding: chunked\r\n");
  }
  n += snprintf(hdr + n, sizeof(hdr) - n, "Connection: close\r\n\r\n");
  if (n <= 0 || n >= (int)sizeof(hdr)) return false;
  return writeAll((const uint8_t*)hdr, n, 3000);
}

bool Exchange::openPost(const char* path) { return beginRequest("POST", path, true); }
bool Exchange::openGet(const char* path) { return beginRequest("GET", path, false); }

bool Exchange::writeAll(const uint8_t* p, size_t n, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (n > 0) {
    size_t w = _cli.write(p, n);
    if (w > 0) {
      p += w;
      n -= w;
      continue;
    }
    if (!_cli.connected() || millis() - t0 > timeoutMs) return false;
    delay(2);
  }
  return true;
}

bool Exchange::flushChunk() {
  if (_sendLen == 0) return true;
  char h[HDR_RESERVE];
  int hn = snprintf(h, sizeof(h), "%X\r\n", (unsigned)_sendLen);
  uint8_t* start = g_sendBuf + HDR_RESERVE - hn;
  memcpy(start, h, hn);
  g_sendBuf[HDR_RESERVE + _sendLen] = '\r';
  g_sendBuf[HDR_RESERVE + _sendLen + 1] = '\n';
  size_t total = hn + _sendLen + 2;
  _sendLen = 0;
  return writeAll(start, total, 3000);
}

bool Exchange::sendAudio(const int16_t* pcm, size_t samples) {
  const uint8_t* p = (const uint8_t*)pcm;
  size_t n = samples * sizeof(int16_t);
  while (n > 0) {
    size_t room = SEND_CHUNK_BYTES - _sendLen;
    size_t c = n < room ? n : room;
    memcpy(g_sendBuf + HDR_RESERVE + _sendLen, p, c);
    _sendLen += c;
    p += c;
    n -= c;
    if (_sendLen == SEND_CHUNK_BYTES && !flushChunk()) return false;
  }
  return true;
}

bool Exchange::finishUpload() {
  if (!flushChunk()) return false;
  static const char last[] = "0\r\n\r\n";
  return writeAll((const uint8_t*)last, sizeof(last) - 1, 3000);
}

int Exchange::readRaw(uint8_t* buf, size_t n, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  for (;;) {
    int av = _cli.available();
    if (av > 0) {
      int r = _cli.read(buf, (size_t)av < n ? (size_t)av : n);
      if (r > 0) return r;
    }
    if (!_cli.connected() && _cli.available() == 0) return 0;  // peer closed
    if (millis() - t0 > timeoutMs) return -1;
    delay(1);
  }
}

// returns line length (without CRLF), -1 timeout, -2 closed
int Exchange::readLine(char* dst, size_t cap, uint32_t timeoutMs) {
  size_t len = 0;
  uint32_t t0 = millis();
  for (;;) {
    uint8_t c;
    uint32_t left = timeoutMs > (millis() - t0) ? timeoutMs - (millis() - t0) : 0;
    int r = readRaw(&c, 1, left);
    if (r < 0) return -1;
    if (r == 0) return -2;
    if (c == '\n') {
      if (len && dst[len - 1] == '\r') len--;
      dst[len] = 0;
      return (int)len;
    }
    if (len + 1 < cap) dst[len++] = (char)c;   // over-long lines are consumed but truncated
  }
}

static void urlDecode(const char* in, char* out, size_t cap) {
  size_t o = 0;
  for (size_t i = 0; in[i] && o + 1 < cap; i++) {
    if (in[i] == '%' && isxdigit((unsigned char)in[i + 1]) && isxdigit((unsigned char)in[i + 2])) {
      char h[3] = {in[i + 1], in[i + 2], 0};
      out[o++] = (char)strtol(h, nullptr, 16);
      i += 2;
    } else if (in[i] == '+') {
      out[o++] = ' ';
    } else {
      out[o++] = in[i];
    }
  }
  out[o] = 0;
}

bool Exchange::readHead(uint32_t timeoutMs) {
  char line[256];
  uint32_t t0 = millis();
  auto left = [&]() -> uint32_t { uint32_t e = millis() - t0; return e < timeoutMs ? timeoutMs - e : 0; };

  int n = readLine(line, sizeof(line), left());
  if (n < 0) {
    Serial.println(n == -1 ? "[NET] timeout waiting for response" : "[NET] connection closed before response");
    return false;
  }
  if (strncmp(line, "HTTP/1.", 7) != 0 || n < 12) {
    Serial.printf("[NET] bad status line: %s\n", line);
    return false;
  }
  _status = atoi(line + 9);

  for (;;) {
    n = readLine(line, sizeof(line), left());
    if (n < 0) return false;
    if (n == 0) break;   // end of headers
    char* colon = strchr(line, ':');
    if (!colon) continue;
    *colon = 0;
    char* val = colon + 1;
    while (*val == ' ') val++;
    if (!strcasecmp(line, "content-length")) _contentLength = atol(val);
    else if (!strcasecmp(line, "transfer-encoding") && strcasestr(val, "chunked")) _chunked = true;
    else if (!strcasecmp(line, "x-sample-rate")) _rate = atoi(val);
    else if (!strcasecmp(line, "x-transcript")) urlDecode(val, _transcript, sizeof(_transcript));
  }
  if (!_chunked && _contentLength == 0) _done = true;
  if (_status == 204 || _status == 304) _done = true;
  return true;
}

int Exchange::readBody(uint8_t* buf, size_t maxLen, uint32_t timeoutMs) {
  if (_done) return 0;

  if (_chunked) {
    if (_chunkLeft == 0) {
      char line[40];
      if (_needCrlf) {
        int r = readLine(line, sizeof(line), timeoutMs);   // CRLF after previous chunk data
        if (r < 0) return -1;
        _needCrlf = false;
      }
      int r = readLine(line, sizeof(line), timeoutMs);
      if (r < 0) return -1;
      char* semi = strchr(line, ';');
      if (semi) *semi = 0;
      long sz = strtol(line, nullptr, 16);
      if (sz < 0) return -1;
      if (sz == 0) {
        _done = true;     // zero-size chunk = clean end of stream
        return 0;
      }
      _chunkLeft = (size_t)sz;
    }
    size_t want = maxLen < _chunkLeft ? maxLen : _chunkLeft;
    int r = readRaw(buf, want, timeoutMs);
    if (r <= 0) return -1;     // closed or timed out in the middle of a chunk => truncated stream
    _chunkLeft -= r;
    if (_chunkLeft == 0) _needCrlf = true;
    return r;
  }

  size_t want = maxLen;
  if (_contentLength >= 0) {
    long remain = _contentLength - _bodyRead;
    if (remain <= 0) {
      _done = true;
      return 0;
    }
    if ((long)want > remain) want = remain;
  }
  int r = readRaw(buf, want, timeoutMs);
  if (r < 0) return -1;
  if (r == 0) {
    _done = true;
    return (_contentLength >= 0 && _bodyRead < _contentLength) ? -1 : 0;
  }
  _bodyRead += r;
  return r;
}

void Exchange::close() { _cli.stop(); }

// ============================================================================
//  Simple GET
// ============================================================================
int httpGet(const char* path, char* out, size_t outLen, uint32_t timeoutMs) {
  static Exchange ex;
  if (out && outLen) out[0] = 0;
  if (!ex.openGet(path)) return -1;
  if (!ex.readHead(timeoutMs)) {
    ex.close();
    return -1;
  }
  int status = ex.status();
  if (out && outLen > 1) {
    size_t got = 0;
    while (got + 1 < outLen) {
      int r = ex.readBody((uint8_t*)out + got, outLen - 1 - got, 1500);
      if (r <= 0) break;
      got += r;
    }
    out[got] = 0;
  }
  ex.close();
  return status;
}

}  // namespace net
