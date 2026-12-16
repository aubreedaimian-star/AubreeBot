#pragma once
// Manual floor driving needs a fresh return. Desk and autonomous motion also require a baseline.
// It cannot see outside its narrow footprint or guarantee protection at edges.
#include <Arduino.h>

namespace proximity {

void begin();                       // probes 0x29; failure is logged, the robot keeps running
void update(uint32_t now);          // call from loop(); never blocks (polls the "result ready" flag)
void guard(uint32_t now);           // stops every wheel motion when the ground reading is unsafe

bool available();                   // sensor initialised; check fresh() for a usable sample
bool fresh();                       // newest reading is recent
int  distanceMm();                  // latest valid beam distance or -1
bool present();                     // debounced: somebody is close
bool obstacleAhead();
const char* manualBlock();
const char* motionBlock();
const char* stopMessage();
const char* lastHazard();
int floorMm();
bool edgeEnabled();
bool obstacleEnabled();
void setGuard(bool edge,bool enabled);
int minMm();
int maxMm();
bool sampling();
void setFloorMode(bool floor);
bool floorMode();
bool verifyFloor(bool confirmed);
bool autonomousReady();
bool canUnlock();
bool unlock();
bool calibrate();
uint32_t sampleTime();
bool consumeArrived();              // true once per arrival
bool consumeObstacleStop();         // true once after guard() stopped the motors

void wakeBegin();                   // alarm started ringing: start watching for somebody walking up
void wakeEnd();
bool wakeConfirmed();

void printTo(Print& p);
uint32_t readCount();
uint32_t errorCount();
}
