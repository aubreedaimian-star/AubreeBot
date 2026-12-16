#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>

namespace net {

// ---- Wi-Fi ------------------------------------------------------------------
void begin();                       // station mode + auto-reconnect events
void loop();                        // reconnect supervision with exponential back-off
bool connected(); // upstream station only
bool hotspotReady();
bool waitConnected(uint32_t timeoutMs);
void printStatus();
void forceReconnect();
bool hasCredentials();

// ---- Time --------------------------------------------------------------------
void timeBegin();                   // NTP + TZ "GMT0BST,M3.5.0/1,M10.5.0/2"
bool timeValid();                   // false after a cold boot until NTP or "time UNIX"
void setManualTime(time_t epoch);

// ---- Backend location -------------------------------------------------------
bool resolveServer(bool forceDiscovery);   // BACKEND_HOST if set, otherwise UDP discovery
bool serverKnown();
const char* serverString();                // "ip:port"
void forgetServer();

// Quick GET returning the HTTP status code (or -1). Body copied (truncated) into out.
int httpGet(const char* path, char* out, size_t outLen, uint32_t timeoutMs);

// ---- Streaming HTTP exchange --------------------------------------------------
// Upload: HTTP/1.1 POST with chunked request body (audio streamed while it is recorded).
// Download: reads the (usually chunked) response and hands back de-chunked bytes.
class Exchange {
 public:
  Exchange();
  bool openPost(const char* path);                          // connects and sends request headers
  bool openGet(const char* path);                           // GET, no body (debug)
  bool sendAudio(const int16_t* pcm, size_t samples);       // buffered; flushes ~100 ms per HTTP chunk
  bool finishUpload();                                      // flush + terminating chunk
  bool readHead(uint32_t timeoutMs);                        // status line + headers
  int  readBody(uint8_t* buf, size_t maxLen, uint32_t timeoutMs);  // >0 bytes, 0 = end, -1 = timeout/error
  void close();

  int  status() const { return _status; }
  const char* transcript() const { return _transcript; }    // URL-decoded X-Transcript (UTF-8), may be empty
  int  sampleRate() const { return _rate; }
  bool chunked() const { return _chunked; }
  bool connectedNow();

 private:
  bool writeAll(const uint8_t* p, size_t n, uint32_t timeoutMs);
  bool flushChunk();
  int  readRaw(uint8_t* buf, size_t n, uint32_t timeoutMs);
  int  readLine(char* dst, size_t cap, uint32_t timeoutMs);
  bool beginRequest(const char* method, const char* path, bool chunkedBody);

  WiFiClient _cli;
  int    _status;
  bool   _chunked;
  long   _contentLength;
  long   _bodyRead;
  size_t _chunkLeft;
  bool   _needCrlf;
  bool   _done;
  int    _rate;
  char   _transcript[200];
  size_t _sendLen;
};

}  // namespace net
