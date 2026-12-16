#pragma once
#define WIFI_POWER_8_5dBm 34
#include "Arduino.h"
enum wl_status_t { WL_IDLE_STATUS=0, WL_CONNECTED=3 };
enum WiFiMode_t { WIFI_STA=1 };
typedef int arduino_event_id_t;
enum { ARDUINO_EVENT_WIFI_STA_GOT_IP=1, ARDUINO_EVENT_WIFI_STA_DISCONNECTED=2 };
struct arduino_event_info_t { struct { uint8_t reason; } wifi_sta_disconnected; };
class WiFiClient { public: bool connect(IPAddress,uint16_t,int){return false;} void stop(){} void setNoDelay(bool){} size_t write(const uint8_t*,size_t n){return n;}
  int available(){return 0;} int read(uint8_t*,size_t){return 0;} bool connected(){return false;} };
struct WiFiClass { void persistent(bool){} void mode(int){} void setSleep(bool){} void setAutoReconnect(bool){} void setHostname(const char*){}
  void onEvent(void(*)(arduino_event_id_t,arduino_event_info_t)){} void begin(const char*,const char*){} void setTxPower(int){} void disconnect(bool=false){}
  wl_status_t status(){return WL_IDLE_STATUS;} IPAddress localIP(){return IPAddress();} int RSSI(){return -50;} String SSID(){return "x";}
  IPAddress broadcastIP(){return IPAddress();} bool hostByName(const char*,IPAddress&){return false;} };
extern WiFiClass WiFi;
