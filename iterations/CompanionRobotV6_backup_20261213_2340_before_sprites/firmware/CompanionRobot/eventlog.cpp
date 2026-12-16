#include "eventlog.h"
#include <stdarg.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace eventlog {

struct Entry {
  uint32_t t;
  bool err;
  char tag[8];
  char msg[88];
};

static const int N = 32;
static Entry g_ring[N];
static int g_head = 0, g_count = 0;
static uint32_t g_errors = 0;
static SemaphoreHandle_t g_mtx = nullptr;

void begin() {
  if (!g_mtx) g_mtx = xSemaphoreCreateMutex();
}

static void vadd(bool err, const char* tag, const char* fmt, va_list ap) {
  char msg[160];
  vsnprintf(msg, sizeof(msg), fmt, ap);
  Serial.printf("[%s]%s %s\n", tag, err ? " ERROR:" : "", msg);
  if (!g_mtx) return;
  if (xSemaphoreTake(g_mtx, pdMS_TO_TICKS(20)) != pdTRUE) return;
  Entry& e = g_ring[g_head];
  e.t = millis() / 1000;
  e.err = err;
  strlcpy(e.tag, tag, sizeof(e.tag));
  strlcpy(e.msg, msg, sizeof(e.msg));
  g_head = (g_head + 1) % N;
  if (g_count < N) g_count++;
  if (err) g_errors++;
  xSemaphoreGive(g_mtx);
}

void add(const char* tag, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vadd(false, tag, fmt, ap);
  va_end(ap);
}

void error(const char* tag, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vadd(true, tag, fmt, ap);
  va_end(ap);
}

static void jsonEscape(String& out, const char* s) {
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if ((uint8_t)c < 0x20) out += ' ';
    else out += c;
  }
}

void toJson(String& out) {
  out = "[";
  if (g_mtx && xSemaphoreTake(g_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
    for (int i = 0; i < g_count; i++) {
      const Entry& e = g_ring[(g_head - g_count + i + N) % N];
      if (i) out += ',';
      out += "{\"t\":";
      out += e.t;
      out += ",\"e\":";
      out += e.err ? "true" : "false";
      out += ",\"tag\":\"";
      jsonEscape(out, e.tag);
      out += "\",\"msg\":\"";
      jsonEscape(out, e.msg);
      out += "\"}";
    }
    xSemaphoreGive(g_mtx);
  }
  out += "]";
}

uint32_t errorCount() { return g_errors; }

}  // namespace eventlog
