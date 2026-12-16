// Flat JSON field extraction used by the REST API. Deliberately tiny: the API only receives
// flat objects such as {"hour":7,"minute":30} or {"expression":"happy"}.
#include "web_server.h"

namespace web {

static int findValue(const String& body, const char* key) {
  String k = String("\"") + key + "\"";
  int i = body.indexOf(k);
  if (i < 0) return -1;
  i += k.length();
  while (i < (int)body.length() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\n' || body[i] == '\r')) i++;
  if (i >= (int)body.length() || body[i] != ':') return -1;
  i++;
  while (i < (int)body.length() && (body[i] == ' ' || body[i] == '\t' || body[i] == '\n' || body[i] == '\r')) i++;
  return i < (int)body.length() ? i : -1;
}

bool jsonString(const String& body, const char* key, String& out) {
  int i = findValue(body, key);
  if (i < 0 || body[i] != '"') return false;
  out = "";
  for (i++; i < (int)body.length(); i++) {
    char c = body[i];
    if (c == '\\' && i + 1 < (int)body.length()) {
      out += body[++i];
      continue;
    }
    if (c == '"') return true;
    out += c;
    if (out.length() > 200) return false;
  }
  return false;
}

bool jsonNumber(const String& body, const char* key, double& out) {
  int i = findValue(body, key);
  if (i < 0) return false;
  if (body[i] == '"') i++;                    // accept "7" as well
  const char* s = body.c_str() + i;
  char* end = nullptr;
  out = strtod(s, &end);
  return end != s;
}

bool jsonBool(const String& body, const char* key, bool& out) {
  int i = findValue(body, key);
  if (i < 0) return false;
  if (body.substring(i, i + 4) == "true") { out = true; return true; }
  if (body.substring(i, i + 5) == "false") { out = false; return true; }
  if (body[i] == '1' || body[i] == '0') { out = body[i] == '1'; return true; }
  return false;
}

}  // namespace web
