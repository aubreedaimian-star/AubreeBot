#pragma once
#include "Wire.h"
#define SSD1306_WHITE 1
#define SSD1306_BLACK 0
#define SSD1306_SWITCHCAPVCC 2
class Adafruit_SSD1306 { public: Adafruit_SSD1306(int,int,TwoWire*,int){} bool begin(int,uint8_t,bool,bool){return true;}
  void drawPixel(int,int,int){} uint8_t* getBuffer(){ static uint8_t b[1024]; return b; } void clearDisplay(){} void display(){} void fillRect(int,int,int,int,int){} void drawRect(int,int,int,int,int){} void fillCircle(int,int,int,int){} void drawCircle(int,int,int,int){}
  void fillTriangle(int,int,int,int,int,int,int){} void drawLine(int,int,int,int,int){} void fillRoundRect(int,int,int,int,int,int){}
  void setTextColor(int){} void setTextSize(int){} void setCursor(int,int){} void print(const char*){} };
