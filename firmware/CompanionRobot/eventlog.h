#pragma once
// Thread-safe event log: printed to Serial and kept in a small RAM ring for the dashboard.
#include <Arduino.h>

namespace eventlog {
void begin();
void add(const char* tag, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void error(const char* tag, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
// JSON array of {"t":uptime_s,"e":bool,"tag":"..","msg":".."}, newest last
void toJson(String& out);
uint32_t errorCount();
}

#define LOGI(tag, ...) eventlog::add(tag, __VA_ARGS__)
#define LOGE(tag, ...) eventlog::error(tag, __VA_ARGS__)
