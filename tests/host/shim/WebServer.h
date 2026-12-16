#pragma once
#include "WiFi.h"
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
enum HTTPAuthMethod { BASIC_AUTH };
class WebServer { public: WebServer(int){} void on(const char*,HTTPMethod,std::function<void()>){} void onNotFound(std::function<void()>){} void begin(){} void handleClient(){}
  bool authenticate(const char*,const char*){return true;} void requestAuthentication(HTTPAuthMethod=BASIC_AUTH,const char* =nullptr,const String& =String()){}
  void collectHeaders(const char**,size_t){} bool hasArg(const String&){return false;} String arg(const String&){return String();}
  void send(int,const char* =nullptr,const String& =String()){} void send_P(int,const char*,const char*){} void send_P(int,const char*,const char*,size_t){} void sendHeader(const String&,const String&,bool=false){} };
