#pragma once
// Pure helpers for talking to the heater node (no hardware, unit tested on a PC):
// minimal HTTP response parsing and extraction of the few numbers the robot needs from the node's /status JSON.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace nodelogic {

struct Snap {
  bool parsed = false;
  bool radiatorValid = false;     // node has a fresh DHT22 reading
  float tempC = 0, humidity = 0;
  bool pressBusy = false;         // servo is moving
  bool pressAllowed = false;      // node's own lockout lets a press through
  uint32_t lockoutS = 0;
  char verdict[16] = "";          // none / watching / confirmed / no_rise / no_data
  float maxRiseC = 0;
};

inline int httpStatusCode(const char* resp) {
  if (!resp || strncmp(resp, "HTTP/1.", 7) != 0) return -1;
  const char* sp = strchr(resp, ' ');
  return sp ? atoi(sp + 1) : -1;
}

inline const char* httpBody(const char* resp) {
  const char* p = resp ? strstr(resp, "\r\n\r\n") : nullptr;
  return p ? p + 4 : nullptr;
}

// find  "key":  inside [from, to) and return a pointer to the value text, or nullptr
inline const char* findKey(const char* from, const char* to, const char* key) {
  char pat[40];
  size_t n = strlen(key);
  if (n + 4 > sizeof(pat)) return nullptr;
  pat[0] = '"'; memcpy(pat + 1, key, n); pat[n + 1] = '"'; pat[n + 2] = ':'; pat[n + 3] = 0;
  const char* p = strstr(from, pat);
  if (!p || (to && p >= to)) return nullptr;
  p += n + 3;
  while (*p == ' ') p++;
  return p;
}

// start of the object body after  "name":{   and its end (first '}', the node's objects are flat)
inline bool section(const char* json, const char* name, const char*& begin, const char*& end) {
  char pat[40];
  size_t n = strlen(name);
  if (n + 5 > sizeof(pat)) return false;
  pat[0] = '"'; memcpy(pat + 1, name, n); pat[n + 1] = '"'; pat[n + 2] = ':'; pat[n + 3] = '{'; pat[n + 4] = 0;
  const char* p = strstr(json, pat);
  if (!p) return false;
  begin = p + n + 4;
  end = strchr(begin, '}');
  return end != nullptr;
}

// numeric value; "null" or missing -> false
inline bool numAt(const char* b, const char* e, const char* key, float& out) {
  const char* v = findKey(b, e, key);
  if (!v || strncmp(v, "null", 4) == 0) return false;
  char* endp = nullptr;
  out = strtof(v, &endp);
  return endp != v;
}

inline bool boolAt(const char* b, const char* e, const char* key, bool& out) {
  const char* v = findKey(b, e, key);
  if (!v) return false;
  if (strncmp(v, "true", 4) == 0) { out = true; return true; }
  if (strncmp(v, "false", 5) == 0) { out = false; return true; }
  return false;
}

inline bool parseStatus(const char* json, Snap& s) {
  s = Snap();
  if (!json) return false;
  const char *b, *e;
  if (!section(json, "radiator", b, e)) return false;
  boolAt(b, e, "valid", s.radiatorValid);
  float v;
  if (s.radiatorValid) {
    if (numAt(b, e, "temp_c", v)) s.tempC = v; else s.radiatorValid = false;
    if (numAt(b, e, "humidity_pct", v)) s.humidity = v;
  }
  if (!section(json, "press", b, e)) return false;
  boolAt(b, e, "busy", s.pressBusy);
  boolAt(b, e, "allowed", s.pressAllowed);
  if (numAt(b, e, "lockout_remaining_s", v) && v >= 0) s.lockoutS = (uint32_t)v;
  if (!section(json, "verify", b, e)) return false;
  const char* vd = findKey(b, e, "verdict");
  if (vd && *vd == '"') {
    vd++;
    size_t i = 0;
    while (*vd && *vd != '"' && i < sizeof(s.verdict) - 1) s.verdict[i++] = *vd++;
    s.verdict[i] = 0;
  }
  if (numAt(b, e, "max_rise_c", v)) s.maxRiseC = v;
  s.parsed = true;
  return true;
}

}  // namespace nodelogic
