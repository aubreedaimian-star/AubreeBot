// Heater press node: a DIY "SwitchBot" for a wall timer, with closed-loop verification.
//  - SG90 servo presses the BOOST button once (never retries by itself)
//  - DHT22 next to the radiator checks the heater really warmed the air up
//  - Small HTTP API for the companion robot; serial commands for set-up
// Board: ESP32S3 Dev Module, USB CDC On Boot = Enabled. No extra libraries needed.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <esp_system.h>
#include "node_config.h"
#include "node_logic.h"
#include "thermal.h"
#include <esp_timer.h>
#include <time.h>
static thermal::Monitor monitor;
#include <Preferences.h>
#include "secrets.h"
#ifndef WIFI_SSID2
#define WIFI_SSID2 ""
#endif
#ifndef WIFI_PASSWORD2
#define WIFI_PASSWORD2 ""
#endif

using namespace nodelogic;

static WebServer server(80);

// ------------------------------------------------------------------ DHT22 / AM2302 (bit-banged, one wire, no library)
// The 3-pin module has its own pull-up. Air temperature next to the radiator; slower than a surface probe.
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

static int32_t waitFor(int level, uint32_t timeoutUs) {      // us until the pin reaches `level`, -1 on timeout
  uint32_t t0 = micros();
  while (digitalRead(PIN_DHT) != level) { if (micros() - t0 > timeoutUs) return -1; }
  return (int32_t)(micros() - t0);
}
static bool dhtReadRaw(uint8_t d[5]) {
  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  delay(2);                                                    // start signal: low for >1 ms
  bool ok = true;
  portENTER_CRITICAL(&g_mux);
  pinMode(PIN_DHT, INPUT_PULLUP);
  delayMicroseconds(30);
  if (waitFor(LOW, 120) < 0 || waitFor(HIGH, 120) < 0 || waitFor(LOW, 120) < 0) ok = false;   // sensor answer
  for (int i = 0; ok && i < 40; i++) {
    if (waitFor(HIGH, 100) < 0) { ok = false; break; }         // end of the 50 us low part
    int32_t hi = waitFor(LOW, 120);                            // high part: ~27 us = 0, ~70 us = 1
    if (hi < 0) { ok = false; break; }
    d[i / 8] = (uint8_t)((d[i / 8] << 1) | (hi > 45 ? 1 : 0));
  }
  portEXIT_CRITICAL(&g_mux);
  pinMode(PIN_DHT, INPUT_PULLUP);
  return ok;
}

static bool g_tValid = false;
static float g_tC = NAN, g_rh = NAN;
static uint32_t g_tAt = 0, g_lastTempTry = 0;
static uint32_t g_badReads = 0, g_okReads = 0;
static bool g_sensorPresent = false;                           // true once a frame with a good checksum was read

static void tempUpdate(uint32_t now) {
  if (g_lastTempTry && now - g_lastTempTry < TEMP_INTERVAL_MS) return;
  g_lastTempTry = now;
  uint8_t d[5] = {0, 0, 0, 0, 0};
  float t, h;
  if (dhtReadRaw(d) && decodeDht22(d, t, h)) {
    if(!monitor.sample(now,t,g_tC)) {g_tValid=false; return;}
    g_rh=h; g_tValid=true; g_tAt=now; ++g_okReads; g_sensorPresent=true;
  } else {
    g_badReads++;
    if (g_badReads > 3 && g_okReads == 0) g_sensorPresent = false;
  }
}
static bool tempFresh(uint32_t now) { return g_tValid && (now - g_tAt) < TEMP_STALE_MS; }

// ------------------------------------------------------------------ servo (LEDC, attached only while moving)
enum ServoPhase : uint8_t { S_IDLE, S_TO_PRESS, S_HOLD, S_TO_REST, S_SETTLE };
static ServoPhase g_phase = S_IDLE;
static int g_angle = SERVO_REST_DEG;
static uint32_t g_phaseAt = 0, g_stepAt = 0;
static bool g_attached = false;
static uint32_t g_pressCount = 0;

static void servoWrite(int deg) {
  g_angle = clampAngle(deg, SERVO_MIN_DEG, SERVO_MAX_DEG);
  ledcWrite(PIN_SERVO, usToDuty(angleToUs(g_angle, SERVO_US_AT_0DEG, SERVO_US_AT_180DEG), 14, 50));
}
static void servoAttach() { if (!g_attached) { g_attached = ledcAttach(PIN_SERVO, 50, 14); } }
static void servoDetach() { if (g_attached) { ledcDetach(PIN_SERVO); pinMode(PIN_SERVO, INPUT); g_attached = false; } }

// press bookkeeping + verification
static bool g_everPressed = false, g_baseValid = false;
static uint32_t g_lastPress = 0;
static float g_base = NAN, g_maxRise = 0;
static Verdict g_verdict = V_NONE;

// Use the same two station profiles as the 6.2 gateway. Never reconnect by replaying commands.
static uint8_t profileIndex=0;
static bool online=false, mdnsUp=false, paired=false;
static uint32_t attemptedAt=0, mdnsAt=0, pairedAt=0;
static IPAddress localAddress;

static void joinNetwork(uint32_t now) {
  attemptedAt=now;
  const char* ssid=profileIndex?WIFI_SSID2:WIFI_SSID;
  if(!ssid[0]) return;
  WiFi.begin(ssid,profileIndex?WIFI_PASSWORD2:WIFI_PASSWORD);
  Serial.printf("[WIFI] joining profile %u\n",unsigned(profileIndex+1));
}

static void networkUpdate(uint32_t now) {
  bool up=WiFi.status()==WL_CONNECTED && uint32_t(WiFi.localIP())!=0;
  bool changed=online && (!up || WiFi.localIP()!=localAddress);
  if(changed){
    if(mdnsUp) MDNS.end();
    mdnsUp=online=paired=false;
    attemptedAt=now;
    Serial.println("[WIFI] lost or reassigned address");
    if(!up){ joinNetwork(now);return; }
  }
  if(!up){
    if(now-attemptedAt>=15000){
      WiFi.disconnect(false);
      profileIndex=nextProfile(profileIndex,WIFI_SSID[0],WIFI_SSID2[0]);
      joinNetwork(now);
    }
    return;
  }
  if(!online){
    online=true;localAddress=WiFi.localIP();
    pairedAt=now;
    mdnsAt=now-5000;
    Serial.printf("[WIFI] profile %u, IP %s\n",unsigned(profileIndex+1),localAddress.toString().c_str());
  }
  if(!mdnsUp && now-mdnsAt>=5000){
    mdnsAt=now;
    if(MDNS.begin("heater-node")){
      mdnsUp=MDNS.addService("http","tcp",80);
      if(!mdnsUp) MDNS.end();
      else Serial.println("[WIFI] heater-node.local ready");
    }
  }
  // Both networks may be available while the robot is only on one of them.
  if(WIFI_SSID[0] && WIFI_SSID2[0] && strcmp(WIFI_SSID,WIFI_SSID2)!=0 &&
     now-pairedAt>=90000 && g_verdict!=V_WATCHING){
    if(mdnsUp) MDNS.end();
    online=mdnsUp=paired=false;
    WiFi.disconnect(false);
    profileIndex^=1;
    joinNetwork(now);
  }
}


static Preferences safety;
static bool storageOK=false, savedLock=false;
static const char* modes[]={"robot","manual","local"};
struct Journal {
  uint32_t count=0, epoch=0, ids[8]{};
  uint8_t mode=0, quota=0;
  Verdict verdict=V_NONE;
  bool review=false;
  float base=NAN, peak=NAN, maxRise=0;
} journal;
static uint64_t quotaStart=0;
static bool recovered=false;
static uint32_t epochNow() {time_t t=time(nullptr);return t>1700000000?t:0;}
static bool commitJournal() {
  storageOK=storageOK && safety.putBytes("journal",&journal,sizeof(journal))==sizeof(journal);
  return storageOK;
}
static void refreshQuota() {
  uint64_t now=esp_timer_get_time()/1000;
  if(journal.quota && now-quotaStart>=86400000ULL) {
    journal.quota=0;
    commitJournal();
  }
}
static const char* phaseName(uint32_t now) {
  if(!storageOK) return "UNKNOWN";
  if(g_phase!=S_IDLE) return "REQUESTED";
  if(!tempFresh(now)) return "NO_DATA";
  if(g_verdict==V_WATCHING) return "VERIFYING";
  if(g_verdict==V_NO_DATA) return "NO_DATA";
  if(g_verdict==V_NO_RISE) return "NO_RISE";
  if(journal.review) return "REHEAT_NEEDED";
  if(monitor.trend==thermal::Monitor::COOLING) return "COOLING";
  if(monitor.trend==thermal::Monitor::STABLE) return "STABLE";
  if(g_verdict==V_CONFIRMED) return "HEATING_DETECTED";
  return "IDLE";
}
static bool startPress(const char* source, String& why, uint32_t id, bool automatic, bool confirm) {
  refreshQuota();
  if(!thermal::permit(journal.mode,automatic,confirm,journal.review)) {why="check mode and timer confirmation";return false;}
  if(automatic && (!online || (g_everPressed && millis()-g_lastPress<7200000UL))) {
    why="automatic request blocked: offline or previous timer uncertain"; return false;
  }
  if(journal.quota>=3) {why="24 hour request limit";return false;}
  for(auto old:journal.ids) if(id && old==id) {why="duplicate request";return false;}
  uint32_t now = millis(), wait;
  if (g_phase != S_IDLE) { why = "press already running"; return false; }
  if (!pressAllowed(g_everPressed, now, g_lastPress, PRESS_LOCKOUT_MS, wait)) {
    why = "locked: a second press could change the heater timer; wait " + String(wait / 1000) + " s";
    return false;
  }
  if (!tempFresh(now)) {why="fresh DHT22 baseline required";return false;}
  if (g_verdict==V_WATCHING) {why="verification still in progress";return false;}
  if (!storageOK || savedLock) {why="safety lock unavailable or active";return false;}
  servoAttach();
  if (!g_attached) {why="servo PWM unavailable";return false;}
  if (safety.putBool("locked",true)!=1) {servoDetach();storageOK=false;why="cannot save lock";return false;}
  savedLock=true;
  g_everPressed = true;
  g_lastPress = now;
  g_pressCount++;
  g_baseValid = tempFresh(now);
  g_base = g_baseValid ? g_tC : NAN;
  g_maxRise = 0;
  g_verdict = g_baseValid ? V_WATCHING : V_NO_DATA;
  recovered=false;
  if(!journal.quota++) quotaStart=esp_timer_get_time()/1000;
  journal.ids[journal.count%8]=id;
  journal.count=g_pressCount;
  journal.epoch=epochNow(); journal.verdict=g_verdict;
  journal.review=false; journal.base=journal.peak=g_base; journal.maxRise=0;
  if(!commitJournal()){servoDetach();why="cannot journal request";return false;}
  servoWrite(SERVO_REST_DEG);
  g_phase = S_TO_PRESS;
  g_stepAt = now;
  Serial.printf("[PRESS] #%lu from %s, air baseline %s\n", (unsigned long)g_pressCount, source,
                g_baseValid ? String(g_base, 1).c_str() : "unknown (no data)");
  return true;
}

static void servoUpdate(uint32_t now) {
  if (g_phase == S_IDLE) return;
  if (g_phase == S_SETTLE) {     // keep the signal on long enough for the arm to really get back to rest
    if (now - g_phaseAt >= 500) { g_phase = S_IDLE; servoDetach(); Serial.println("[PRESS] arm back at rest, servo released"); }
    return;
  }
  if (g_phase == S_HOLD) {
    if (now - g_phaseAt >= PRESS_HOLD_MS) { g_phase = S_TO_REST; g_stepAt = now; }
    return;
  }
  if (now - g_stepAt < SERVO_STEP_MS) return;
  g_stepAt = now;
  int target = g_phase == S_TO_PRESS ? SERVO_PRESS_DEG : SERVO_REST_DEG;
  int d = target - g_angle;
  int step = d > SERVO_STEP_DEG ? SERVO_STEP_DEG : d < -SERVO_STEP_DEG ? -SERVO_STEP_DEG : d;
  servoWrite(g_angle + step);
  if (g_angle == target) {
    if (g_phase == S_TO_PRESS) { g_phase = S_HOLD; g_phaseAt = now; }
    else { g_phase = S_SETTLE; g_phaseAt = now; }
  }
}

static void verifyUpdate(uint32_t now) {
  if(!g_everPressed) return;
  if(tempFresh(now) && g_baseValid) {
    if(g_tC>journal.peak) journal.peak=g_tC;
    if(!journal.review && thermal::needsReview(g_verdict,monitor.trend,journal.peak-g_tC,now-g_lastPress)) {
      journal.review=true; commitJournal();
    }
  }
  if(g_verdict!=V_WATCHING) return;
  uint32_t since = (int32_t)(now - g_lastPress) < 0 ? 0 : now - g_lastPress;   // never let a stale 'now' underflow
  Verdict v = evaluate(true, g_baseValid, g_base, tempFresh(now), g_tC, since, VERIFY_RISE_C,
                       VERIFY_WINDOW_MS, g_maxRise);
  if(v!=g_verdict) {
    journal.verdict=g_verdict=v; journal.maxRise=g_maxRise;
    commitJournal();
    Serial.printf("[VERIFY] %s (max rise %.1f C)\n",verdictName(v),g_maxRise);
  }
}

// ------------------------------------------------------------------ HTTP
static bool authed() {
  if (strlen(NODE_TOKEN) < 12) { server.send(503, "application/json", "{\"ok\":false,\"message\":\"NODE_TOKEN not set in secrets.h\"}"); return false; }
  if (server.header("X-Device-Token") != NODE_TOKEN) { server.send(401, "application/json", "{\"ok\":false,\"message\":\"unauthorised\"}"); return false; }
  paired=true;pairedAt=millis();
  return true;
}
static String statusJson() {
  uint32_t now = millis(), wait = 0;
  bool allowed = pressAllowed(g_everPressed, now, g_lastPress, PRESS_LOCKOUT_MS, wait);
  allowed=readyForPress(tempFresh(now),g_phase==S_IDLE,allowed && !savedLock,g_verdict==V_WATCHING,storageOK);
  String j = "{\"node\":\"heater-node\",\"uptime_s\":" + String(now / 1000);
  allowed &= journal.quota<3 && (journal.mode!=2 || journal.review);
  if(savedLock && now-g_lastPress<VERIFY_WINDOW_MS) wait=VERIFY_WINDOW_MS-(now-g_lastPress);
  j += ",\"firmware\":\"0.3\",\"profile\":" + String(profileIndex+1);
  j += ",\"state\":\""+String(phaseName(now))+"\",\"mode\":\""+modes[journal.mode]+"\"";
  j += ",\"trend\":\""+String(tempFresh(now)?monitor.label():"unknown")+"\"";
  j += ",\"rate_c_min\":"+(tempFresh(now)&&isfinite(monitor.rate)?String(monitor.rate,3):String("null"));
  j += ",\"peak_c\":"+(g_baseValid?String(journal.peak,1):String("null"));
  j += ",\"press_epoch\":"+(journal.epoch?String(journal.epoch):String("null"));
  j += ",\"quota_used\":"+String(journal.quota);
  j += ",\"mdns\":" + String(mdnsUp?"true":"false") + ",\"storage_ok\":" + (storageOK?"true":"false");
  j += ",\"last_auth_s\":" + (paired?String((now-pairedAt)/1000):String("null"));
  j += ",\"radiator\":{\"valid\":" + String(tempFresh(now) ? "true" : "false") + ",\"temp_c\":" +
       (tempFresh(now) ? String(g_tC, 1) : String("null")) + ",\"humidity_pct\":" + (tempFresh(now) ? String(g_rh, 1) : String("null")) + ",\"sensor_present\":" + (g_sensorPresent ? "true" : "false") +
       ",\"age_s\":" + (g_tValid ? String((now - g_tAt) / 1000) : String("null")) + "}";
  j += ",\"press\":{\"count\":" + String(g_pressCount) + ",\"busy\":" + (g_phase != S_IDLE ? "true" : "false") +
       ",\"allowed\":" + (allowed && g_phase == S_IDLE ? "true" : "false") + ",\"lockout_remaining_s\":" + String((wait+999) / 1000) +
       ",\"since_last_s\":" + (g_everPressed && !recovered ? String((now - g_lastPress) / 1000) : String("null")) + "}";
  j += ",\"verify\":{\"verdict\":\"" + String(verdictName(g_verdict)) + "\",\"baseline_c\":" +
       (g_baseValid ? String(g_base, 1) : String("null")) + ",\"max_rise_c\":" + String(g_maxRise, 1) +
       ",\"needs_rise_c\":" + String(VERIFY_RISE_C, 1) + ",\"window_s\":" + String(VERIFY_WINDOW_MS / 1000) +
       ",\"note\":\"inferred from radiator temperature; the timer's own LEDs are not read\"}}";
  return j;
}
static void hStatus() { if (authed()) server.send(200, "application/json", statusJson()); }
static void hPress() {
  if (!authed()) return;
  String why;
  uint32_t id=strtoul(server.arg("id").c_str(),nullptr,10);
  if (startPress("http", why,id,server.arg("auto")=="1",server.arg("confirm")=="1")) server.send(202, "application/json", "{\"ok\":true,\"message\":\"press started; check /status for the verdict\"}");
  else server.send(409, "application/json", "{\"ok\":false,\"message\":\"" + why + "\"}");
}
static void hHealth() { server.send(200, "application/json", "{\"ok\":true}"); }   // no data, for discovery only

// ------------------------------------------------------------------ serial set-up commands
static void serialCmd(String c) {
  c.trim();
  if (c == "help") Serial.println("help | status | press | confirm-off | angle <deg> (manual bench mode only) | rest | release");
  else if (c == "status") Serial.println(statusJson());
  else if (c=="press" || c=="confirm-off") { String w; if (!startPress("serial", w,0,false,c=="confirm-off")) Serial.println("[PRESS] refused: " + w); }
  else if (c.startsWith("angle ")) {
    if (g_phase != S_IDLE || savedLock || !storageOK || journal.mode!=1) { Serial.println("manual bench mode required; check lock"); return; }
    int a = c.substring(6).toInt();
    servoAttach(); servoWrite(a);
    Serial.printf("[SERVO] %d deg (limits %d..%d). Use \"release\" when done. Not counted as a press.\n", g_angle, SERVO_MIN_DEG, SERVO_MAX_DEG);
  } else if (c == "rest") { if (g_phase == S_IDLE) { servoAttach(); servoWrite(SERVO_REST_DEG); Serial.println("[SERVO] rest"); } }
  else if (c == "release") { if (g_phase == S_IDLE) { servoDetach(); Serial.println("[SERVO] released"); } }
  else if (c.length()) Serial.println("unknown command, try: help");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\n=== heater-node v0.3 === reset reason %d\n", (int)esp_reset_reason());
  pinMode(PIN_SERVO, INPUT);                       // servo released at boot: it must not twitch on power-up
  storageOK=safety.begin("heatguard",false);
  if(storageOK && !safety.isKey("locked")) storageOK=safety.putBool("locked",false)==1;
  savedLock=storageOK && safety.getBool("locked",true);
  if(storageOK && safety.isKey("journal")) {
    storageOK=safety.getBytes("journal",&journal,sizeof(journal))==sizeof(journal)
              && journal.mode<3 && journal.verdict<=V_NO_DATA;
    if(!storageOK) journal=Journal();
  }
  if(savedLock || journal.count) {
    recovered=g_everPressed=true; g_lastPress=millis();
    g_pressCount=journal.count; g_base=journal.base; g_baseValid=isfinite(g_base);
    g_maxRise=journal.maxRise;
    g_verdict=journal.verdict==V_WATCHING || !journal.count ? V_NO_DATA : journal.verdict;
    Serial.println("[PRESS] restored journal; no replay");
  }
  if(!storageOK) Serial.println("[PRESS] safety storage unavailable; disabled");
  WiFi.persistent(false);
  WiFi.setHostname("heater-node");
  WiFi.mode(WIFI_STA);
  configTime(0,0,"pool.ntp.org");
  WiFi.setAutoReconnect(false);
  profileIndex=WIFI_SSID[0]?0:1;
  joinNetwork(millis());
  static const char* keys[] = {"X-Device-Token"};
  server.collectHeaders(keys, 1);
  server.on("/health", HTTP_GET, hHealth);
  server.on("/status", HTTP_GET, hStatus);
  server.on("/press", HTTP_POST, hPress);
  server.on("/mode",HTTP_POST,[](){
    if(!authed()) return;
    for(unsigned i=0;i<3;i++) if(server.arg("mode")==modes[i]) {
      journal.mode=i;
      if(commitJournal()) server.send(200,"application/json","{\"ok\":true}");
      else server.send(503,"application/json","{\"ok\":false}");
      return;
    }
    server.send(400,"application/json","{\"ok\":false}");
  });
  server.on("/history",HTTP_GET,[](){
    if(!authed()) return;
    String j="["; uint32_t now=millis();
    for(unsigned i=monitor.size;i>0;--i) {
      const auto& s=monitor.ago(i-1);
      if(i!=monitor.size) j+=",";
      j+="{\"age_s\":"+String((now-s.at)/1000)+",\"temp_c\":"+String(s.c,1)+"}";
    }
    server.send(200,"application/json",j+"]");
  });
  server.onNotFound([]() { server.send(404, "application/json", "{\"ok\":false,\"message\":\"not found\"}"); });
  server.begin();
  Serial.println("[NODE] ready. Type help. Set the servo angles before the first real press.");
}

void loop() {
  static String line;
  uint32_t now=millis();
  servoUpdate(now);
  // Never hold the button while a slow HTTP client or Wi-Fi reconnect blocks.
  if(g_phase!=S_IDLE){delay(2);return;}
  tempUpdate(now);
  verifyUpdate(now);
  refreshQuota();
  if(savedLock && storageOK && now-g_lastPress>=VERIFY_WINDOW_MS){
    storageOK=safety.putBool("locked",false)==1;
    if(storageOK) savedLock=false;
  }
  networkUpdate(millis());
  if(online) server.handleClient();
  if(g_phase!=S_IDLE) return;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { serialCmd(line); line = ""; if(g_phase!=S_IDLE) break; }
    else if (line.length() < 60) line += ch;
  }
  delay(2);
}
