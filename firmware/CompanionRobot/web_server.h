#pragma once
// HTTP dashboard + REST API on port 80. Trusted LAN only (plain HTTP + Basic auth).
// User "companion", password WEB_PASSWORD (>= 8 chars). Without a valid password only
// read-only GET endpoints are served and every control endpoint answers 403.
#include <Arduino.h>

namespace web {
void begin();
void update();                 // call from loop()
bool passwordConfigured();

// tiny flat-JSON helpers (host tested)
bool jsonString(const String& body, const char* key, String& out);
bool jsonNumber(const String& body, const char* key, double& out);
bool jsonBool(const String& body, const char* key, bool& out);
}
