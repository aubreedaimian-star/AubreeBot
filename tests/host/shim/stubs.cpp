#include "Arduino.h"
#include "Wire.h"
#include "WiFi.h"
#include "driver/gpio.h"
#include <chrono>
HWSerial Serial; EspClass ESP; TwoWire Wire; WiFiClass WiFi;
static uint32_t g_fake_ms = 0;
uint32_t millis(){return g_fake_ms;} uint32_t micros(){return g_fake_ms*1000;} void delay(uint32_t ms){g_fake_ms+=ms;}
void host_advance(uint32_t ms){g_fake_ms+=ms;}
static int g_pins[64];
void pinMode(int,int){} int digitalRead(int p){return g_pins[p&63];} void digitalWrite(int p,int v){g_pins[p&63]=v;}
void gpio_set_level(gpio_num_t p,int v){g_pins[p&63]=v;}
uint32_t g_ledc_duty[64]; bool ledcAttach(int,uint32_t,uint8_t){return true;} bool ledcDetach(int){return true;}
bool ledcWrite(int p,uint32_t d){g_ledc_duty[p&63]=d; g_pins[p&63]=d>0; return true;} int gpio_get_level(gpio_num_t p){return g_pins[p&63];}
