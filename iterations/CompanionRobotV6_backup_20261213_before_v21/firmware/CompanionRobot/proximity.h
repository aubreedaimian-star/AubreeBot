#pragma once
// Laser distance sensor (VL53L0X, I2C 0x29, shared bus with the OLED and the SHT3X).
// Uses: someone walks up to the robot -> greeting; a deliberate forward drive stops before an obstacle;
// optional "I got up" confirmation for the alarm.
// NOT a cliff / edge sensor, and NOT a substitute for supervision: it sees one narrow beam, and misses
// soft, black, thin or glass objects. The robot still makes no autonomous long moves.
#include <Arduino.h>

namespace proximity {

void begin();                       // probes 0x29; failure is logged, the robot keeps running
void update(uint32_t now);          // call from loop(); never blocks (polls the "result ready" flag)
void guard(uint32_t now);           // stops a deliberate forward drive when something is too close

bool available();                   // sensor initialised and answered at least once
bool fresh();                       // newest reading is recent
int  distanceMm();                  // filtered distance; -1 = no data; >= PROX_FAR_MM means nothing in range
bool present();                     // debounced: somebody is close
bool obstacleAhead();               // fresh readings say something is within PROX_OBSTACLE_MM
bool consumeArrived();              // true once per arrival
bool consumeObstacleStop();         // true once after guard() stopped the motors

void wakeBegin();                   // alarm started ringing: start watching for somebody walking up
void wakeEnd();
bool wakeConfirmed();

void printTo(Print& p);
uint32_t readCount();
uint32_t errorCount();
}
