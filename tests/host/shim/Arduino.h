// Minimal host stand-in for the Arduino-ESP32 API: enough to compile the firmware with g++
// for syntax checking and to unit-test the hardware-independent logic.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <math.h>
#include <unistd.h>      // ESP32 Arduino.h pulls this in too (defines R_OK, W_OK, ...)
#include <sys/time.h>
#include <time.h>
#include <cctype>
#include <string>
#include <algorithm>
#include <functional>
#include <ctime>
#include <sys/time.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
inline void configTzTime(const char*, const char*, const char* = nullptr, const char* = nullptr) {}
using std::min; using std::max;
#define PROGMEM
#define memcpy_P memcpy
#define PGM_P const char*
#define F(x) x
#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define constrain(x,a,b) ((x)<(a)?(a):((x)>(b)?(b):(x)))
inline size_t strlcpy(char* d, const char* s, size_t n){size_t l=strlen(s); if(n){size_t c=l<n-1?l:n-1; memcpy(d,s,c); d[c]=0;} return l;}
inline size_t strlcat(char* d, const char* s, size_t n){size_t l=strlen(d); return l+strlcpy(d+l,s,n>l?n-l:0);}
uint32_t millis(); uint32_t micros(); void delay(uint32_t);
bool ledcAttach(int,uint32_t,uint8_t); bool ledcWrite(int,uint32_t); bool ledcDetach(int); extern uint32_t g_ledc_duty[64];
void pinMode(int,int); int digitalRead(int); void digitalWrite(int,int);
inline uint32_t esp_random(){return (uint32_t)rand();}
class String {
 public:
  std::string s;
  String() {}
  bool reserve(unsigned n) { s.reserve(n); return true; }
  String(const char* c): s(c?c:"") {}
  String(const std::string& x): s(x) {}
  String(char c): s(1,c) {}
  String(int v){s=std::to_string(v);} String(unsigned v){s=std::to_string(v);} String(long v){s=std::to_string(v);}
  String(unsigned long v){s=std::to_string(v);} String(long long v){s=std::to_string(v);} String(unsigned long long v){s=std::to_string(v);}
  String(float v, int d=2){char b[32]; snprintf(b,32,"%.*f",d,v); s=b;} String(double v, int d=2){char b[32]; snprintf(b,32,"%.*f",d,v); s=b;}
  unsigned length() const {return s.size();}
  const char* c_str() const {return s.c_str();}
  char operator[](unsigned i) const {return i<s.size()?s[i]:0;}
  char& operator[](unsigned i) {return s[i];}
  String& operator+=(const String& o){s+=o.s; return *this;} String& operator+=(const char* o){s+=o; return *this;}
  String& operator+=(char c){s+=c; return *this;} String& operator+=(int v){s+=std::to_string(v); return *this;}
  String& operator+=(unsigned v){s+=std::to_string(v); return *this;} String& operator+=(long v){s+=std::to_string(v); return *this;}
  String& operator+=(unsigned long v){s+=std::to_string(v); return *this;}
  bool operator==(const String& o) const {return s==o.s;} bool operator==(const char* o) const {return s==o;}
  bool operator!=(const String& o) const {return s!=o.s;}
  int indexOf(const String& x, unsigned from=0) const {auto p=s.find(x.s,from); return p==std::string::npos?-1:(int)p;}
  int indexOf(char c) const {auto p=s.find(c); return p==std::string::npos?-1:(int)p;}
  String substring(unsigned a) const {return a>=s.size()?String():String(s.substr(a));}
  String substring(unsigned a, unsigned b) const {if(a>=s.size())return String(); if(b>s.size())b=s.size(); return String(s.substr(a,b>a?b-a:0));}
  long toInt() const {return atol(s.c_str());} float toFloat() const {return (float)atof(s.c_str());}
  void trim(){size_t a=s.find_first_not_of(" \t\r\n"); size_t b=s.find_last_not_of(" \t\r\n"); s=a==std::string::npos?"":s.substr(a,b-a+1);}
  void toLowerCase(){for(auto& c:s)c=(char)tolower((unsigned char)c);}
  bool startsWith(const String& p) const {return s.rfind(p.s,0)==0;}
  bool endsWith(const String& p) const {return s.size()>=p.s.size() && s.compare(s.size()-p.s.size(),p.s.size(),p.s)==0;}
};
inline String operator+(const String& a, const String& b){String r=a; r+=b; return r;}
inline String operator+(const String& a, const char* b){String r=a; r+=b; return r;}
inline String operator+(const char* a, const String& b){String r(a); r+=b; return r;}
inline String operator+(const String& a, char b){String r=a; r+=b; return r;}
class Print {
 public:
  virtual ~Print(){}
  virtual size_t write(uint8_t c){putchar(c); return 1;}
  size_t printf(const char* f, ...) __attribute__((format(printf,2,3))) {va_list a; va_start(a,f); int n=vprintf(f,a); va_end(a); return n;}
  size_t print(const char* s){return fputs(s,stdout);} size_t print(const String& s){return print(s.c_str());}
  size_t print(int v){return printf("%d",v);}
  size_t println(const char* s=""){return printf("%s\n",s);} size_t println(const String& s){return println(s.c_str());}
  template<class T> size_t println(const T& v){print(v); return println();}
};
class IPAddress { public: operator uint32_t() const { return 0; } IPAddress(){} IPAddress(int,int,int,int){} String toString() const {return "0.0.0.0";} bool fromString(const char*){return true;} };
template<> inline size_t Print::println<IPAddress>(const IPAddress& v){return println(v.toString());}
class HWSerial : public Print { public: void begin(int){} int available(){return 0;} int read(){return -1;} operator bool(){return true;} };
extern HWSerial Serial;
struct EspClass { uint32_t getFreeHeap(){return 200000;} uint32_t getMinFreeHeap(){return 150000;} uint32_t getMaxAllocHeap(){return 100000;}
  uint64_t getEfuseMac(){return 0x123456789abcULL;} uint32_t getFlashChipSize(){return 4u<<20;} uint32_t getSketchSize(){return 1u<<20;} uint32_t getFreeSketchSpace(){return 2u<<20;} };
extern EspClass ESP;
