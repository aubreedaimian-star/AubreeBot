#include "../../firmware/HeaterNode/node_logic.h"
#include <stdio.h>
#include "../../firmware/HeaterNode/thermal.h"
#include <string.h>
using namespace nodelogic;
static int fails = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void sp(uint8_t* b, int16_t raw) { memset(b, 0, 9); b[0] = raw & 0xFF; b[1] = (raw >> 8) & 0xFF; b[2] = 0x4B; b[3] = 0x46; b[4] = 0x7F; b[5] = 0xFF; b[6] = 0x0C; b[7] = 0x10; b[8] = crc8(b, 8); }
int main() {
  uint8_t b[9]; float t = 0;
  // datasheet example: 0x0191 = 25.0625 C
  sp(b, 0x0191); CHECK(decodeScratchpad(b, t) && fabsf(t - 25.0625f) < 1e-4);
  sp(b, (int16_t)0xFF5E); CHECK(decodeScratchpad(b, t) && fabsf(t - (-10.125f)) < 1e-4);
  sp(b, 0x0550); CHECK(!decodeScratchpad(b, t));               // 85.0 power-on value rejected
  sp(b, 0x0191); b[8] ^= 1; CHECK(!decodeScratchpad(b, t));    // bad CRC rejected
  uint8_t zeros[9] = {0}; CHECK(crc8(zeros, 8) == 0);
  // DHT22 frames: 65.2 %RH, 35.1 C ; negative temperature -10.1 C
  { uint8_t f[5] = {0x02, 0x8C, 0x01, 0x5F, 0}; f[4] = f[0] + f[1] + f[2] + f[3]; float h = 0;
    CHECK(decodeDht22(f, t, h) && fabsf(t - 35.1f) < 1e-3 && fabsf(h - 65.2f) < 1e-3);
    f[4] ^= 1; CHECK(!decodeDht22(f, t, h));                                    // bad checksum rejected
    uint8_t n[5] = {0x01, 0x90, 0x80, 0x65, 0}; n[4] = n[0] + n[1] + n[2] + n[3];
    CHECK(decodeDht22(n, t, h) && fabsf(t - (-10.1f)) < 1e-3);
    uint8_t z[5] = {0xFF, 0xFF, 0x00, 0x00, 0}; z[4] = z[0] + z[1] + z[2] + z[3];
    CHECK(!decodeDht22(z, t, h)); }                                              // 6553 %RH is impossible
  // servo maths
  CHECK(angleToUs(0, 500, 2500) == 500 && angleToUs(180, 500, 2500) == 2500 && angleToUs(90, 500, 2500) == 1500 && angleToUs(135, 500, 2500) == 2000);
  CHECK(angleToUs(-5, 500, 2500) == 500 && angleToUs(400, 500, 2500) == 2500);
  CHECK(usToDuty(1500, 14, 50) == 1228);
  CHECK(clampAngle(10, 30, 150) == 30 && clampAngle(200, 30, 150) == 150 && clampAngle(90, 30, 150) == 90);
  // lockout
  uint32_t w;
  CHECK(pressAllowed(false, 1000, 0, 600000, w) && w == 0);
  CHECK(!pressAllowed(true, 100000, 50000, 600000, w) && w == 550000);
  CHECK(pressAllowed(true, 650000, 50000, 600000, w));
  CHECK(!pressAllowed(true, 100000, 100050, 600000, w) && w == 600000);   // press stamped slightly after a stale 'now': must still be locked, not 'allowed'
  CHECK(!pressAllowed(true, 5, 0xFFFFFF00u, 600000, w));       // millis wrap-around still locked
  // verdicts
  float mx = 0;
  CHECK(evaluate(false, true, 20, true, 20, 0, 3, 900000, mx) == V_NONE);
  CHECK(evaluate(true, false, 0, true, 30, 1000, 3, 900000, mx) == V_NO_DATA);
  mx = 0; CHECK(evaluate(true, true, 20, true, 21, 60000, 3, 900000, mx) == V_WATCHING);
  CHECK(evaluate(true, true, 20, true, 24, 300000, 3, 900000, mx) == V_CONFIRMED);
  CHECK(evaluate(true, true, 20, true, 21, 400000, 3, 900000, mx) == V_CONFIRMED);   // stays confirmed after the peak
  mx = 0; CHECK(evaluate(true, true, 20, true, 20.5f, 900000, 3, 900000, mx) == V_NO_RISE);
  mx = 0; CHECK(evaluate(true, true, 20, false, 0, 900000, 3, 900000, mx) == V_NO_DATA);   // sensor lost: no guess
  thermal::Monitor m;
  CHECK(!m.sample(0,20,t) && !m.sample(3000,20,t));
  CHECK(m.sample(6000,75,t) && t==20);
  for(int i=3;i<=63;i++) m.sample(i*3000,20+i*0.025f,t);
  CHECK(m.trend==thermal::Monitor::WARMING && m.rate>0.3f);
  for(int i=64;i<=145;i++) m.sample(i*3000,22,t);
  CHECK(m.trend==thermal::Monitor::STABLE);
  for(int i=146;i<=230;i++) m.sample(i*3000,22-(i-146)*0.025f,t);
  CHECK(m.trend==thermal::Monitor::COOLING && m.rate< -0.3f);
  CHECK(thermal::needsReview(V_CONFIRMED,m.trend,1.5f,VERIFY_WINDOW_MS));
  CHECK(!thermal::needsReview(V_NO_RISE,m.trend,1.5f,VERIFY_WINDOW_MS));
  CHECK(!thermal::needsReview(V_CONFIRMED,m.trend,0.9f,VERIFY_WINDOW_MS));
  CHECK(!m.sample(800000,20,t) && m.trend==thermal::Monitor::UNKNOWN);
  CHECK(thermal::permit(0,true,false,false));
  CHECK(!thermal::permit(0,true,true,true));
  CHECK(!thermal::permit(1,true,false,false));
  CHECK(!thermal::permit(2,false,false,false));
  CHECK(thermal::permit(2,false,true,true));
  CHECK(!readyForPress(true,true,true,true,true));
  CHECK(!readyForPress(false,true,true,false,true));
  CHECK(!readyForPress(true,true,true,false,false));
  CHECK(evaluate(true,true,20,true,22,VERIFY_WINDOW_MS,VERIFY_RISE_C,VERIFY_WINDOW_MS,mx)==V_CONFIRMED);
  printf("node tests: %d passed, %d failed\n", total - fails, fails);
  return fails != 0;
}
