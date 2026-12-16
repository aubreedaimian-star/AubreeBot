#include "web_server.h"
#include "config.h"
#include "dashboard_html.h"
#include "robot_state.h"
#include "display.h"
#include "environment.h"
#include "alarm.h"
#include "switchbot.h"
#include "settings.h"
#include "proximity.h"
#include "heater_node.h"
#include "motor.h"
#include "audio.h"
#include "voice_client.h"
#include "netclient.h"
#include "diagnostics.h"
#include "eventlog.h"
#include "insight.h"
#include "wakelog.h"
#include "pet_html.h"
#include "pet_icon.h"
#include "app_icons.h"
#include <esp_random.h>
#include <WebServer.h>

namespace web {

static WebServer server(80);
static bool g_pwOk = false;

bool passwordConfigured() { return g_pwOk; }

// ---------------------------------------------------------------- helpers
static bool authRead() {
  if (!g_pwOk) return true;                         // read-only mode without a password
  if (server.authenticate(WEB_USER, WEB_PASSWORD)) return true;
  if(server.header("X-Aubree")=="app") {
    server.send(401,"application/json","{}");
    return false;
  }
  server.requestAuthentication(BASIC_AUTH, "Companion Robot");
  return false;
}

static bool authWrite() {
  if (!g_pwOk) {
    server.send(403, "application/json",
                "{\"success\":false,\"message\":\"WEB_PASSWORD (min 8 chars) is not set in secrets.h: control is disabled\"}");
    return false;
  }
  if (server.authenticate(WEB_USER, WEB_PASSWORD)) return true;
  if(server.header("X-Aubree")=="app") {
    server.send(401,"application/json","{}");
    return false;
  }
  server.requestAuthentication(BASIC_AUTH, "Companion Robot");
  return false;
}

static String body() { return server.hasArg("plain") ? server.arg("plain") : String(); }

// value from JSON body or from a form / query argument
static bool argNum(const char* key, double& v) {
  if (jsonNumber(body(), key, v)) return true;
  if (server.hasArg(key)) { v = server.arg(key).toFloat(); return true; }
  return false;
}
static bool argStr(const char* key, String& v) {
  if (jsonString(body(), key, v)) return true;
  if (server.hasArg(key)) { v = server.arg(key); return true; }
  return false;
}
static bool argBool(const char* key, bool& v) {
  if (jsonBool(body(), key, v)) return true;
  if (server.hasArg(key)) { String s = server.arg(key); v = s == "1" || s == "true" || s == "on"; return true; }
  return false;
}

static void esc(String& out, const char* s) {
  for (; s && *s; s++) {
    if (*s == '"' || *s == '\\') out += '\\';
    if ((uint8_t)*s >= 0x20) out += *s;
  }
}

static void reply(bool ok, const String& msg, int code = -1, const String& extra = String()) {
  String j = "{\"success\":";
  j += ok ? "true" : "false";
  j += ",\"message\":\"";
  esc(j, msg.c_str());
  j += "\"";
  if (extra.length()) { j += ","; j += extra; }
  j += "}";
  server.send(code > 0 ? code : (ok ? 200 : 400), "application/json", j);
}

static String fmtTime(time_t t) {
  if (!t) return "";
  struct tm tmv;
  localtime_r(&t, &tmv);
  char b[24];
  strftime(b, sizeof(b), "%a %H:%M", &tmv);
  return b;
}

static String envJson() {
  env::Reading r = env::read();
  String j = "{\"valid\":";
  j += r.valid ? "true" : "false";
  j += ",\"raw_c\":" + (isfinite(r.rawC)?String(r.rawC,2):String("null"));
  j += ",\"temperature_offset\":" + String(r.offsetC,2);
  j += ",\"calibrated\":";
  j += r.calibrated?"true":"false";
  if (!isnan(r.tempC)) { j += ",\"temperature\":"; j += String(r.tempC, 2); }
  else j += ",\"temperature\":null";
  if (!isnan(r.humidity)) { j += ",\"humidity\":"; j += String(r.humidity, 1); }
  else j += ",\"humidity\":null";
  j += ",\"age_s\":";
  j += r.ageMs == UINT32_MAX ? -1 : (long)(r.ageMs / 1000);
  j += ",\"sensor_present\":";
  j += env::sensorPresent() ? "true" : "false";
  j += ",\"error\":\"";
  esc(j, env::lastError());
  j += "\"}";
  return j;
}

static String alarmJson() {
  const Settings& s = settings::get();
  String j = "{\"enabled\":";
  j += s.alarmOn ? "true" : "false";
  j += ",\"catch_me\":";
  j += s.catchMe?"true":"false";
  j += ",\"locked\":";
  j += alarm_clock::locked()?"true":"false";
  j += ",\"snoozes\":" + String(alarm_clock::snoozeCount());
  j += ",\"snoozes_left\":" + String(alarm_clock::snoozesLeft());
  j += ",\"hour\":" + String(s.alarmHour) + ",\"minute\":" + String(s.alarmMin);
  j += ",\"ringing\":";
  j += alarm_clock::ringing() ? "true" : "false";
  j += ",\"snoozed\":";
  j += alarm_clock::snoozed() ? "true" : "false";
  j += ",\"snooze_minutes\":" + String(s.catchMe?5:s.snoozeMin);
  j += ",\"next\":\"" + fmtTime(alarm_clock::nextOccurrence()) + "\"";
  j += ",\"time_valid\":";
  j += net::timeValid() ? "true" : "false";
  j += ",\"preheat_note\":\"";
  esc(j, alarm_clock::lastPreheatNote());
  j += "\"}";
  return j;
}

static String botJson() {
  bot::Status b = bot::status();
  const Settings& s = settings::get();
  String j = "{\"mac\":\"";
  esc(j, s.botMac);
  j += "\",\"ble_ready\":";
  j += b.bleReady ? "true" : "false";
  j += ",\"busy\":";
  j += b.busy ? "true" : "false";
  j += ",\"activity\":\"";
  esc(j, b.activity);
  j += "\",\"press_state\":\"";
  j += bot::stateName(b.press);
  j += "\",\"acknowledged\":";
  j += b.acknowledged ? "true" : "false";
  j += ",\"response_code\":" + String(b.responseCode);
  j += ",\"response\":\"";
  esc(j, bot::responseText(b.responseCode));
  j += "\",\"detail\":\"";
  esc(j, b.detail);
  j += "\",\"heater_state\":\"unknown\",\"scan\":[";
  for (int i = 0; i < b.scanCount; i++) {
    if (i) j += ",";
    j += "{\"mac\":\"" + String(b.hits[i].mac) + "\",\"rssi\":" + String(b.hits[i].rssi) + ",\"battery\":" +
         String(b.hits[i].battery) + ",\"is_bot\":" + (b.hits[i].isBot ? "true" : "false") + "}";
  }
  j += "]}";
  return j;
}

static String heatingJson() {
  const Settings& s = settings::get();
  String j = "{\"control_enabled\":";
  j += s.heatControl ? "true" : "false";
  j += ",\"auto_preheat\":";
  j += s.autoHeat ? "true" : "false";
  j += ",\"target_temperature\":" + String(s.targetTemp, 1);
  j += ",\"preheat_minutes\":" + String(s.preheatMin);
  j += ",\"presses_today\":" + String(heater::pressesToday());
  j += ",\"max_per_day\":" + String(HEAT_MAX_PRESSES_DAY);
  j += ",\"cooldown_s\":" + String(heater::cooldownLeftMs() / 1000);
  heater::Decision d = heater::check("status");
  j += ",\"press_allowed_now\":";
  j += d.allowed ? "true" : "false";
  j += ",\"press_blocked_reason\":\"";
  if (!d.allowed) esc(j, d.reason);
  j += "\"}";
  return j;
}

static String num(float v, int d) { return isnan(v) ? String("null") : String(v, d); }

// What the robot has worked out from the sensor. Every heater field is inference from the
// room temperature, never a measured heater state.
static String insightJson() {
  insight::Status st = insight::status();
  String j = "{\"comfort\":\"" + String(insight::comfortName(st.comfort)) + "\"";
  j += ",\"humidity_class\":\"" + String(insight::humidName(st.humid)) + "\"";
  j += ",\"comfort_score\":" + String(st.comfortScore);
  j += ",\"trend_c_per_hour\":" + num(st.trendPerHour, 2);
  j += ",\"heater_check\":{\"verdict\":\"" + String(insight::heatName(st.heat)) + "\"";
  j += ",\"start_c\":" + num(st.heatStartC, 1) + ",\"rise_c\":" + num(st.heatRiseC, 1);
  j += ",\"elapsed_s\":" + String(st.heatElapsedS) + ",\"timer_ended\":";
  j += st.heatTimerEnded ? "true" : "false";
  j += ",\"basis\":\"inferred from room temperature\"}";
  j += ",\"bond\":" + String(st.bond) + "}";
  return j;
}

static String wakelogJson() {
  String j = "{\"mornings\":[";
  for (int i = 0; i < wakelog::count(); i++) {
    wakelog::Morning m = wakelog::get(i);
    if (i) j += ",";
    j += "{\"ring_epoch\":" + String(m.ringEpoch) + ",\"ring\":\"" + fmtTime((time_t)m.ringEpoch) + "\",\"minutes_to_up\":";
    j += m.minutesToUp == 0xFFFF ? String("null") : String(m.minutesToUp);
    j += ",\"snoozes\":" + String(m.snoozes) + ",\"preheated\":";
    j += m.preheated ? "true" : "false";
    j += ",\"scheduled_epoch\":" + (m.scheduled?String(m.scheduled):String("null"));
    j += ",\"first_touch_epoch\":" + (m.firstTouch?String(m.firstTouch):String("null"));
    j += ",\"confirmed_epoch\":" + (m.confirmed?String(m.confirmed):String("null"));
    j += ",\"response_s\":" + (m.confirmed>=m.ringEpoch?String(m.confirmed-m.ringEpoch):String("null"));
    j += ",\"humidity\":" + (m.scheduled && m.humidityX10!=INT16_MIN?String(m.humidityX10/10.f,1):String("null"));
    j += ",\"end_method\":\""; esc(j,m.method);
    j += "\",\"preheat_result\":\""; esc(j,m.result); j+="\"";
    j += ",\"temp_ring\":" + (m.tempRingX10 == INT16_MIN ? String("null") : String(m.tempRingX10 / 10.0f, 1));
    j += ",\"temp_up\":" + (m.tempUpX10 == INT16_MIN ? String("null") : String(m.tempUpX10 / 10.0f, 1)) + "}";
  }
  j += "]}";
  return j;
}

// ---------------------------------------------------------------- handlers
static String nodeJson() {
  node::Status n = node::status();
  String j = "{\"configured\":";
  j += n.configured ? "true" : "false";
  j += ",\"reachable\":";
  j += n.reachable ? "true" : "false";
  j += ",\"age_s\":" + (n.ageMs == 0xFFFFFFFFu ? String("null") : String(n.ageMs / 1000));
  j += ",\"radiator_valid\":";
  j += n.reachable && n.snap.radiatorValid ? "true" : "false";
  j += ",\"radiator_c\":" + (n.reachable && n.snap.radiatorValid ? String(n.snap.tempC, 1) : String("null"));
  j += ",\"verdict\":\"" + String(n.snap.verdict) + "\",\"max_rise_c\":" + String(n.snap.maxRiseC, 1);
  j += ",\"press_allowed\":";
  j += n.reachable && n.snap.pressAllowed ? "true" : "false";
  j += node::extraJson(n);
  j += ",\"last_press_http\":" + String(n.lastPressHttp);
  j += ",\"detail\":\"" + String(n.detail) + "\"}";
  return j;
}

static String proximityJson() {
  String j = "{\"available\":";
  j += proximity::available() ? "true" : "false";
  j += ",\"mode\":\""+String(motor::stay()?"stay":motor::exploring()?"explore":"manual")+"\"";
  j += ",\"floor_mode\":";
  j += proximity::floorMode()?"true":"false";
  j += ",\"autonomous_ready\":";
  j += proximity::autonomousReady() && !motor::stay()?"true":"false";
  j += ",\"fresh\":";
  j += proximity::fresh() ? "true" : "false";
  j += ",\"distance_mm\":";
  int d = proximity::distanceMm();
  j += d < 0 ? String("null") : String(d);
  j += ",\"present\":";
  j += proximity::present() ? "true" : "false";
  j += ",\"obstacle\":";
  j += proximity::obstacleAhead() ? "true" : "false";
  const char* why = motor::stay() ? "Stay active - choose Manual" : proximity::manualBlock();
  j += ",\"motion_allowed\":";
  j += why ? "false" : "true";
  j += ",\"motion_reason\":\"";
  if (why) esc(j, why);
  j += "\",\"last_hazard\":\"";
  if (proximity::lastHazard()) esc(j, proximity::lastHazard());
  j += "\",\"floor_mm\":";
  j += proximity::floorMm() ? String(proximity::floorMm()) : String("null");
  j += ",\"edge_guard\":";
  j += proximity::edgeEnabled() ? "true" : "false";
  j += ",\"obstacle_guard\":";
  j += proximity::obstacleEnabled() ? "true" : "false";
  j += ",\"margin_mm\":";
  j += "null,\"min_mm\":" + String(proximity::minMm()) + ",\"max_mm\":" + String(proximity::maxMm());
  j += ",\"calibrating\":";
  j += proximity::sampling() ? "true" : "false";
  j += ",\"can_unlock\":";
  j += proximity::canUnlock() ? "true" : "false";
  j += ",\"greet_on\":";
  j += settings::get().greetOn ? "true" : "false";
  j += ",\"wake_confirm\":";
  j += settings::get().wakeConfirm ? "true" : "false";
  j += ",\"model\":\"VL53L0X\",\"obstacle_stop_mm\":";
  j += String(proximity::minMm()-1) + ",\"drop_stop_mm\":" + String(proximity::maxMm()+1);
  j += "}";
  return j;
}

static void hStatus() {
  if (!authRead()) return;
  audio::Stats as = audio::stats();
  String j = "{\"robot\":\"" ROBOT_NAME "\",\"firmware\":\"" FW_VERSION "\"";
  j += ",\"state\":\"" + String(robot::stateName(robot::state())) + "\"";
  j += ",\"expression\":\"" + String(display::exprName(display::expr())) + "\"";
  j += ",\"uptime_s\":" + String(millis() / 1000);
  j += ",\"free_heap\":" + String(ESP.getFreeHeap());
  j += ",\"reset_reason\":\"" + String(diag::resetReason()) + "\"";
  j += ",\"time_valid\":";
  j += net::timeValid() ? "true" : "false";
  j += ",\"local_time\":\"" + fmtTime(time(nullptr)) + "\"";
  j += ",\"hotspot\":{\"ready\":";
  j += net::hotspotReady() ? "true" : "false";
  j += ",\"ssid\":\"" ROBOT_AP_SSID "\",\"ip\":\"" ROBOT_AP_IP "\"}";
  j += ",\"wifi\":{\"connected\":";
  j += net::connected() ? "true" : "false";
  j += ",\"ip\":\"" + WiFi.localIP().toString() + "\",\"rssi\":" + String(net::connected() ? WiFi.RSSI() : 0) + "}";
  j += ",\"voice\":{\"phase\":\"" + String(voice::phaseName(voice::phase())) + "\",\"backend_reachable\":";
  j += voice::backendReachable() ? "true" : "false";
  j += ",\"backend\":\"" + String(net::serverString()) + "\",\"turns\":" + String(voice::turns()) + "}";
  j += ",\"motor\":\"" + String(motor::currentName()) + "\"";
  j += String(",\"motor_invert\":{\"a\":") + (settings::get().invertA ? "true" : "false") +
       ",\"b\":" + (settings::get().invertB ? "true" : "false") + "}";
  j += ",\"audio\":{\"ok\":";
  j += audio::ok() ? "true" : "false";
  j += ",\"volume\":" + String(audio::volume()) + ",\"underruns\":" + String(as.underruns) +
       ",\"partial_writes\":" + String(as.partialWrites) + "}";
  j += ",\"display_ok\":";
  j += display::ok() ? "true" : "false";
  j += ",\"environment\":" + envJson();
  j += ",\"alarm\":" + alarmJson();
  j += ",\"heating\":" + heatingJson();
  j += ",\"proximity\":" + proximityJson();
  j += ",\"node\":" + nodeJson();
  j += ",\"bot\":" + botJson();
  j += ",\"insight\":" + insightJson();
  j += "}";
  server.send(200, "application/json", j);
}

static void hEnvironment() {
  if (!authRead()) return;
  server.send(200, "application/json", envJson());
}

static void hHistory() {
  if (!authRead()) return;
  static float t[ENV_HISTORY_POINTS], h[ENV_HISTORY_POINTS];
  static uint32_t age[ENV_HISTORY_POINTS];
  int n = env::history(t, h, age, ENV_HISTORY_POINTS);
  String j = "{\"interval_s\":60,\"points\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"age_s\":" + String(age[i]) + ",\"t\":" + String(t[i], 2) + ",\"h\":" + String(h[i], 1) + "}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

static void hEvents() {
  if (!authRead()) return;
  String j;
  eventlog::toJson(j);
  server.send(200, "application/json", j);
}

static void hAlarmGet() {
  if (!authRead()) return;
  server.send(200, "application/json", alarmJson());
}

static void hAlarmSet() {
  if (!authWrite()) return;
  if (alarm_clock::locked()) return reply(false,"Catch Me: hold the physical pad for 2 seconds",409);
  double h, m;
  if (!argNum("hour", h) || !argNum("minute", m) || h < 0 || h > 23 || m < 0 || m > 59 || h != (int)h || m != (int)m)
    return reply(false, "hour (0-23) and minute (0-59) are required");
  alarm_clock::set((uint8_t)h, (uint8_t)m);
  char msg[64];
  snprintf(msg, sizeof(msg), "Alarm saved for %02d:%02d", (int)h, (int)m);
  String extra = String("\"alarm\":") + alarmJson();
  if (!net::timeValid()) {
    strlcat(msg, " (warning: clock not synced yet)", sizeof(msg));
  }
  reply(true, msg, 200, extra);
}

static void hAlarmCancel() {
  if (!authWrite()) return;
  if (alarm_clock::locked()) return reply(false,"Catch Me: hold the physical pad for 2 seconds",409);
  alarm_clock::cancel();
  reply(true, "Daily alarm cancelled");
}

static void hAlarmSnooze() {
  if (!authWrite()) return;
  if (alarm_clock::locked()) return reply(false,"Catch Me: hold the physical pad for 2 seconds",409);
  double m = settings::get().snoozeMin;
  argNum("minutes", m);
  if (m < 1 || m > 30) return reply(false, "minutes must be 1-30");
  if (!alarm_clock::ringing()) return reply(false, "The alarm is not ringing, nothing to snooze");
  if (!alarm_clock::snooze((uint8_t)m))
    return reply(false, "No snoozes left (limit " + String(ALARM_MAX_SNOOZES) + "). The alarm keeps ringing.", 409);
  reply(true, "Snoozed for " + String((int)m) + " minutes, " + String(alarm_clock::snoozesLeft()) + " snooze(s) left");
}

static void hAlarmStop() {
  if (!authWrite()) return;
  if (alarm_clock::locked()) return reply(false,"Catch Me: hold the physical pad for 2 seconds",409);
  bool was = alarm_clock::ringing() || alarm_clock::snoozed();
  alarm_clock::stopRinging();
  reply(true, was ? "Alarm stopped" : "Alarm was not ringing");
}

static void hAlarmTest() {
  if (!authWrite()) return;
  if (alarm_clock::locked()) return reply(false,"Catch Me: hold the physical pad for 2 seconds",409);
  alarm_clock::startTest();
  reply(true, "Test alarm ringing");
}

static void hFloor() {
  if (!authWrite()) return;
  String action;
  if (!argStr("action", action)) return reply(false, "action required");
  if (action=="floor_mode" || action=="verify_floor") {
    bool enabled;
    if (server.header("X-Aubree")!="app" || !argBool("enabled",enabled) || alarm_clock::ringing())
      return reply(false,"Check floor controls",409);
    if (action=="floor_mode") proximity::setFloorMode(enabled);
    else if (!proximity::verifyFloor(enabled)) return reply(false,"Check floor and guards first",409);
    return reply(true,"Floor policy updated");
  }
  if (action=="edge_guard" || action=="obstacle_guard") {
    bool enabled=false, confirmed=false;
    if(server.header("X-Aubree")!="app" || !argBool("enabled",enabled))
      return reply(false,"Use the guard switches",400);
    if(!enabled && !proximity::floorMode()) return reply(false,"Floor mode required",409);
    if(!enabled && (!argBool("confirm_ground",confirmed) || !confirmed))
      return reply(false,"Confirm level ground",409);
    proximity::setGuard(action=="edge_guard",enabled);
    return reply(true,enabled?"Protection enabled":"Manual driving only. Stay on level ground.");
  }
  if (action == "calibrate") {
    if (!proximity::calibrate()) return reply(false, "Need a stationary robot and a valid floor reading", 409);
    return reply(true, "Sampling surface. Keep still.", 202);
  }
  if (action == "unlock") {
    if (!proximity::unlock()) return reply(false, "Check the floor and wait for stable readings", 409);
    return reply(true, "Motion unlocked. No movement requested.");
  }
  reply(false, "Unknown floor action");
}

// A delayed prepare cannot power the wheels. Only a timely pulse can.
static void hDrive() {
  if (!authWrite()) return;
  if(server.header("X-Aubree")!="app") return reply(false,"Use the robot controller",403);
  String action,dir;
  argStr("action",action);
  double val=0;
  argNum("ticket",val);
  uint32_t id=(val>=1 && val<=4294967295.0)?uint32_t(val):0;
  if(action=="release"){motor::release(id);return reply(true,"Released");}
  if(action=="mode"){
    String mode;
    if(!argStr("mode",mode) || (mode!="stay" && mode!="manual" && mode!="explore"))
      return reply(false,"Unknown mode");
    if(alarm_clock::ringing() && mode!="stay") return reply(false,"Alarm active",409);
    motor::stop("mode change");
    motor::setStay(mode=="stay");
    return reply(true,mode=="explore"?"Ready for explore pulses":mode);
  }
  if(motor::stay() || alarm_clock::ringing()) return reply(false,"Stay or alarm active",409);
  if(action=="prepare" || action=="pulse") robot::remoteWake();
  bool idle=robot::state()==robot::IDLE;
  if(!idle && robot::state()!=robot::HAPPY) {
    motor::release(id);
    return reply(false,"Wake Aubree and wait for idle",409);
  }
  if(action=="prepare"){
    argStr("direction",dir);
    bool explore=dir=="explore", ground=false;
    argBool("ground",ground);
    int a=1,b=1;
    if(dir=="backward" && ground && proximity::floorMode()) a=b=-1;
    else if(dir=="left") a=-1;
    else if(dir=="right") b=-1;
    else if(dir!="forward" && !explore) return reply(false,"Reverse requires ground mode",409);
    if(!explore) {
      const char* why=proximity::manualBlock();
      if(why) return reply(false,why,409);
    }
    if(explore && !idle) return reply(false,"Wait for idle",409);
    id=esp_random()|1U;
    if(!motor::prepare(id,a,b,explore)) return reply(false,"Busy or wheels locked",409);
    return reply(true,"Ready",200,String("\"ticket\":")+String(id));
  }
  double seq=0;
  if(action!="pulse" || !argNum("seq",seq) || !(seq>=1 && seq<=10000)) return reply(false,"Invalid pulse");
  if(argStr("direction",dir) && dir!="explore") {
    int a=1,b=1;
    if(dir=="left") a=-1;
    else if(dir=="right") b=-1;
    else if(dir=="backward" && proximity::floorMode()) a=b=-1;
    else if(dir!="forward") {motor::release(id);return reply(false,"Direction blocked",409);}
    if(!motor::steer(id,a,b)) return reply(false,"Drive expired",409);
  }
  if(!motor::pulse(id,uint32_t(seq),idle)) return reply(false,"Drive ended. Check surface and connection.",409);
  reply(true,motor::currentName());
}

static void hMotor() {
  if (!authWrite()) return;
  String dir;
  double ms = 600;
  if (!argStr("direction", dir)) return reply(false, "direction is required");
  argNum("duration_ms", ms);
  if (ms < 0) return reply(false, "duration_ms must be positive");
  String err;
  if (!robot::move(dir.c_str(), (uint32_t)ms, err)) return reply(false, err);
  reply(true, "Moving " + dir + " for at most " + String(min<uint32_t>((uint32_t)ms, MOTOR_MAX_RUN_MS)) + " ms");
}

static void hStop() {
  if (!authWrite()) return;
  robot::emergencyStop("web");
  reply(true, "Everything stopped");
}

static void hExpression() {
  if (!authWrite()) return;
  String e, err;
  if (!argStr("expression", e)) return reply(false, "expression is required");
  if (!robot::setExpression(e.c_str(), err)) return reply(false, err);
  reply(true, "Showing " + e);
}

static void hBotPress() {
  if (!authWrite()) return;
  String src = "web";
  argStr("source", src);
  heater::Decision d = heater::press(src=="reheat-confirm" ? "reheat-confirm" : src=="voice"?"voice":"web");
  String extra = String("\"state\":\"") + (d.allowed ? "REQUESTED" : "REFUSED") + "\",\"heater_state\":\"unknown\"";
  extra += ",\"transport\":\""+String(node::configured()?"node":"ble")+"\"";
  reply(d.allowed, d.reason, d.allowed ? 202 : 409, extra);
}

static void hBotStatus() {
  if (!authRead()) return;
  server.send(200, "application/json", botJson());
}

static void hBotScan() {
  if (!authWrite()) return;
  if (!bot::requestScan()) return reply(false, "Bluetooth is busy");
  reply(true, "Scanning for 5 s, refresh /api/bot/status", 202);
}

static void hBotMac() {
  if (!authWrite()) return;
  String m;
  char norm[18];
  if (!argStr("mac", m) || !bot::normalizeMac(m.c_str(), norm)) return reply(false, "mac like C1:23:45:67:89:AB required");
  strlcpy(settings::get().botMac, norm, sizeof(settings::get().botMac));
  settings::save();
  reply(true, String("Bot MAC saved: ") + norm);
}

static void hSettings() {
  if (!authWrite()) return;
  Settings s = settings::get();
  double v;
  bool b;
  String changed;
  if (argBool("catch_me",b)) {
    if (alarm_clock::ringing() || alarm_clock::snoozed()) return reply(false,"Alarm active",409);
    s.catchMe=b; changed+="catch_me ";
  }
  if (argNum("temperature_offset",v)) {
    if (!(v>=-5 && v<=5)) return reply(false,"Offset must be within ±5 C");
    s.offsetC=v; s.calibrated=true; changed+="temperature_offset ";
  }
  if (argNum("volume", v)) {
    if (alarm_clock::locked()) return reply(false,"Alarm active",409);
    if (v < 0 || v > AUDIO_VOLUME_MAX) return reply(false, "volume must be 0-" + String(AUDIO_VOLUME_MAX));
    s.volume = (uint8_t)v;

    changed += "volume ";
  }
  if (argNum("target_temperature", v)) {
    if (v < 10 || v > 26) return reply(false, "target_temperature must be 10-26 C");
    s.targetTemp = (float)v;
    changed += "target ";
  }
  if (argNum("preheat_minutes", v)) {
    if (v < 5 || v > 180) return reply(false, "preheat_minutes must be 5-180");
    s.preheatMin = (uint16_t)v;
    changed += "preheat ";
  }
  if (argNum("snooze_minutes", v)) {
    if (v < 1 || v > 30) return reply(false, "snooze_minutes must be 1-30");
    s.snoozeMin = (uint8_t)v;
    changed += "snooze ";
  }
  if (argBool("auto_heat", b)) { s.autoHeat = b; changed += "auto_heat "; }
  if (argBool("heat_control", b)) { s.heatControl = b; changed += "heat_control "; }
  if (argBool("greet_on", b)) { s.greetOn = b; changed += "greet_on "; }
  if (argBool("wake_confirm", b)) { s.wakeConfirm = b; changed += "wake_confirm "; }
  bool ia = s.invertA, ib = s.invertB;
  if (argBool("invert_a", b)) { ia = b; changed += "invert_a "; }
  if (argBool("invert_b", b)) { ib = b; changed += "invert_b "; }
  if (ia != s.invertA || ib != s.invertB) {
    s.invertA = ia;
    s.invertB = ib;
    motor::setInvert(ia, ib);
  }
  if (!changed.length()) return reply(false, "no known setting in request");
  if (settings::get().volume!=s.volume) audio::setVolume(s.volume);
  settings::get()=s;
  settings::save();
  LOGI("WEB", "settings changed: %s", changed.c_str());
  reply(true, "Saved: " + changed);
}

static void hSleep() {
  if (!authWrite()) return;
  if (alarm_clock::ringing()) return reply(false,"Alarm active",409);
  robot::sleep();
  reply(true, "Going to sleep");
}

static void hWake() {
  if (!authWrite()) return;
  if (alarm_clock::ringing()) return reply(false,"Alarm active",409);
  robot::wake();
  reply(true, "Awake");
}

static void hSay() {   // speak text through the backend TTS (online only)
  if (!authWrite()) return;
  String t;
  if (!argStr("text", t) || !t.length()) return reply(false, "text required");
  if (alarm_clock::ringing()) return reply(false,"Alarm active",409);
  if (!voice::say(t.c_str())) return reply(false, "voice is busy");
  reply(true, "Speaking", 202);
}

static void hDay() {
  if (!authRead()) return;
  static int16_t t[144];
  static uint8_t h[144];
  int n = insight::dayHistory(t, h, 144);
  String j;
  j.reserve(n * 22 + 40);
  j = "{\"interval_s\":600,\"points\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"t\":" + String(t[i] / 10.0f, 1) + ",\"h\":" + String(h[i]) + "}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

static void hPet() {
  if (!authWrite()) return;
  robot::petFromApp();
  reply(true, "Purr.");
}

static const char PET_MANIFEST[] PROGMEM =
    "{\"name\":\"Companion\",\"short_name\":\"Companion\",\"start_url\":\"/pet\",\"display\":\"standalone\","
    "\"background_color\":\"#f7e9c6\",\"theme_color\":\"#f7e9c6\","
    "\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"180x180\",\"type\":\"image/png\"}]}";

static void hRoot() {
  server.sendHeader("Cache-Control","no-store");
  server.sendHeader("X-Frame-Options","DENY");
  server.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML);
}

void begin() {
  g_pwOk = strlen(WEB_PASSWORD) >= 8;
  if (!g_pwOk) LOGE("WEB", "WEB_PASSWORD shorter than 8 characters: dashboard is READ-ONLY");
  const char* hk[] = {"Authorization","X-Aubree"};
  server.collectHeaders(hk, 2);
  server.on("/", HTTP_GET, hRoot);
  server.on("/aubree-180.png", HTTP_GET, [](){server.send_P(200,"image/png",(const char*)ICON180,sizeof(ICON180));});
  server.on("/aubree-192.png", HTTP_GET, [](){server.send_P(200,"image/png",(const char*)ICON192,sizeof(ICON192));});
  server.on("/aubree-512.png", HTTP_GET, [](){server.send_P(200,"image/png",(const char*)ICON512,sizeof(ICON512));});
  server.on("/aubree.webmanifest",HTTP_GET,[](){
    server.send(200,"application/manifest+json",R"MAN({"name":"Aubree Robot","short_name":"Aubree","id":"/","start_url":"/","scope":"/","display":"standalone","display_override":["fullscreen","standalone"],"theme_color":"#faf6e9","background_color":"#faf6e9","icons":[{"src":"/aubree-192.png","sizes":"192x192","type":"image/png","purpose":"any"},{"src":"/aubree-512.png","sizes":"512x512","type":"image/png","purpose":"any maskable"}]})MAN");
  });
  server.on("/api/node/mode",HTTP_POST,[](){
    if(!authWrite()) return;
    String mode;
    if(!argStr("mode",mode) || !node::requestMode(mode.c_str())) return reply(false,"Mode unavailable",409);
    reply(true,"Mode requested",202);
  });
  server.on("/api/drive",HTTP_POST,hDrive);
  server.on("/api/status", HTTP_GET, hStatus);
  // pet app (phone home screen): page, manifest and icon are public static assets, data stays behind auth
  server.on("/pet", HTTP_GET, []() { if (authRead()) server.send_P(200, "text/html; charset=utf-8", PET_HTML); });
  server.on("/manifest.json", HTTP_GET, []() { server.send_P(200, "application/manifest+json", PET_MANIFEST); });
  server.on("/icon.png", HTTP_GET, []() { server.send_P(200, "image/png", (const char*)PET_ICON_PNG, sizeof(PET_ICON_PNG)); });
  server.on("/api/day", HTTP_GET, hDay);
  server.on("/api/pet", HTTP_POST, hPet);
  server.on("/api/environment", HTTP_GET, hEnvironment);
  server.on("/api/wakelog", HTTP_GET, []() { if (authRead()) server.send(200, "application/json", wakelogJson()); });
  server.on("/api/insight", HTTP_GET, []() { if (authRead()) server.send(200, "application/json", insightJson()); });
  server.on("/api/history", HTTP_GET, hHistory);
  server.on("/api/events", HTTP_GET, hEvents);
  server.on("/api/alarm", HTTP_GET, hAlarmGet);
  server.on("/api/alarm", HTTP_POST, hAlarmSet);
  server.on("/api/alarm/cancel", HTTP_POST, hAlarmCancel);
  server.on("/api/alarm/snooze", HTTP_POST, hAlarmSnooze);
  server.on("/api/alarm/stop", HTTP_POST, hAlarmStop);
  server.on("/api/alarm/test", HTTP_POST, hAlarmTest);
  server.on("/api/floor", HTTP_POST, hFloor);
  server.on("/api/motor", HTTP_POST, hMotor);
  server.on("/api/stop", HTTP_POST, hStop);
  server.on("/api/expression", HTTP_POST, hExpression);
  server.on("/api/bot/press", HTTP_POST, hBotPress);
  server.on("/api/bot/status", HTTP_GET, hBotStatus);
  server.on("/api/bot/scan", HTTP_POST, hBotScan);
  server.on("/api/bot/mac", HTTP_POST, hBotMac);
  server.on("/api/settings", HTTP_POST, hSettings);
  server.on("/api/sleep", HTTP_POST, hSleep);
  server.on("/api/wake", HTTP_POST, hWake);
  server.on("/api/say", HTTP_POST, hSay);
  server.onNotFound([]() { server.send(404, "application/json", "{\"success\":false,\"message\":\"not found\"}"); });
  server.begin();
  LOGI("WEB", "dashboard on port 80, user \"%s\"", WEB_USER);
}

void update() {
  if(motor::exploring() && robot::state()!=robot::IDLE) motor::stop("left idle");
  server.handleClient();
}

}  // namespace web

