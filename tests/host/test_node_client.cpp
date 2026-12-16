// Host tests for the heater node client's pure helpers (HTTP + /status JSON parsing).
#include <cstdio>
#include <cstring>
#include "node_logic.h"
using namespace nodelogic;
static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

// exactly what firmware/HeaterNode statusJson() produces
static const char* OK_JSON =
  "{\"node\":\"heater-node\",\"uptime_s\":123,\"radiator\":{\"valid\":true,\"temp_c\":31.4,\"humidity_pct\":42.0,\"sensor_present\":true,\"age_s\":2},"
  "\"press\":{\"count\":1,\"busy\":false,\"allowed\":false,\"lockout_remaining_s\":540,\"since_last_s\":60},"
  "\"verify\":{\"verdict\":\"watching\",\"baseline_c\":29.0,\"max_rise_c\":2.4,\"needs_rise_c\":2.0,\"window_s\":1200,\"note\":\"inferred\"}}";
static const char* NULL_JSON =
  "{\"node\":\"heater-node\",\"uptime_s\":5,\"radiator\":{\"valid\":false,\"temp_c\":null,\"humidity_pct\":null,\"sensor_present\":false,\"age_s\":null},"
  "\"press\":{\"count\":0,\"busy\":true,\"allowed\":true,\"lockout_remaining_s\":0,\"since_last_s\":null},"
  "\"verify\":{\"verdict\":\"none\",\"baseline_c\":null,\"max_rise_c\":0.0,\"needs_rise_c\":2.0,\"window_s\":1200,\"note\":\"x\"}}";

int main() {
  Snap s;
  CHECK(parseStatus(OK_JSON, s));
  CHECK(s.parsed && s.radiatorValid);
  CHECK(s.tempC > 31.39f && s.tempC < 31.41f);
  CHECK(s.humidity > 41.9f && s.humidity < 42.1f);
  CHECK(!s.pressBusy && !s.pressAllowed && s.lockoutS == 540);
  CHECK(strcmp(s.verdict, "watching") == 0);
  CHECK(s.maxRiseC > 2.39f && s.maxRiseC < 2.41f);

  CHECK(parseStatus(NULL_JSON, s));                      // null temperature must never become 0 C
  CHECK(!s.radiatorValid);
  CHECK(s.pressBusy && s.pressAllowed && s.lockoutS == 0);
  CHECK(strcmp(s.verdict, "none") == 0);

  CHECK(!parseStatus("{}", s) && !s.parsed);
  CHECK(!parseStatus("not json", s));
  CHECK(!parseStatus(nullptr, s));
  CHECK(!parseStatus("{\"radiator\":{\"valid\":true,\"temp_c\":30.0}", s));   // truncated: no press/verify -> not parsed

  const char* r200 = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n{\"a\":1}";
  CHECK(httpStatusCode(r200) == 200);
  CHECK(strcmp(httpBody(r200), "{\"a\":1}") == 0);
  CHECK(httpStatusCode("HTTP/1.1 202 Accepted\r\n\r\n") == 202);
  CHECK(httpStatusCode("HTTP/1.1 409 Conflict\r\n\r\n") == 409);
  CHECK(httpStatusCode("HTTP/1.1 401 Unauthorized\r\n\r\n") == 401);
  CHECK(httpStatusCode("garbage") == -1 && httpStatusCode(nullptr) == -1 && httpStatusCode("") == -1);
  CHECK(httpBody("HTTP/1.1 200 OK\r\nX: y") == nullptr);

  printf("node client logic: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
