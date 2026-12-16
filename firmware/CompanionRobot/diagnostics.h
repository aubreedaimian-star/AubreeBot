#pragma once
// Hardware diagnostics and the serial command interface. Every test is a non-blocking state
// machine driven from loop(), so motors keep their safety timing while a test runs.
#include <Arduino.h>
#include "touch.h"

namespace diag {
void begin();
void update(uint32_t now);           // runs active tests + reads serial commands
void handleCommand(String line);     // also used by demo / web in the future
const char* resetReason();
bool brownoutAtBoot();
void i2cScan(Print& p);
void printStatus(Print& p);
void printDiagnostics(Print& p);
bool testRunning();
bool consumeTouch(touch::Event e);   // true while "touch test" runs: events are printed, not acted on
}

namespace demo {
void start();                        // "demo full": real modules, real data, honest skips
void startSimple();                  // legacy "demo": short local show
void update(uint32_t now);
bool running();
void abort();
}
