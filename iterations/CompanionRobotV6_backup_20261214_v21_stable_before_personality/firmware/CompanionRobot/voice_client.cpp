#include "voice_client.h"
#include "config.h"
#include "audio.h"
#include "netclient.h"
#include "sounds.h"
#include "eventlog.h"
#include <math.h>

namespace voice {

static volatile Phase g_phase = IDLE;
static volatile Result g_result = VR_NONE;
static volatile bool g_cancel = false;
static volatile bool g_busy = false;
static volatile bool g_reachable = false;
static TaskHandle_t g_task = nullptr;
static char g_transcript[200] = "";
static char g_sayText[300] = "";
static bool g_sayMode = false;
static uint32_t g_turns = 0;

static const int FRAME = 320;                 // 20 ms
static int16_t g_frame[FRAME];
static const int PREROLL_FRAMES = 15;         // 300 ms kept from before speech onset
static int16_t g_preroll[PREROLL_FRAMES][FRAME];

int Vad::feed(float rms, int frameMs) {
  float startT = fmaxf(noise * VAD_START_RATIO, noise + VAD_START_MIN_DELTA);
  float stopT = fmaxf(noise * 1.6f, noise + VAD_START_MIN_DELTA * 0.5f);
  if (!speaking) {
    if (rms > startT) {
      loudMs += frameMs;
      if (loudMs >= 100) {
        speaking = true;
        speechMs = loudMs;
        quietMs = 0;
        return 1;
      }
    } else {
      loudMs = 0;
      noise = noise * 0.98f + rms * 0.02f;     // follow slow changes of the room
    }
    return 0;
  }
  speechMs += frameMs;
  if (rms < stopT) quietMs += frameMs;
  else quietMs = 0;
  return quietMs >= VAD_END_SILENCE_MS ? 3 : 2;
}

static float rmsOf(const int16_t* s, int n) {
  double e = 0;
  for (int i = 0; i < n; i++) e += (double)s[i] * s[i];
  return (float)sqrt(e / n);
}

static void waitPlaybackDone(uint32_t maxMs) {
  uint32_t t0 = millis();
  while (audio::isPlaying() && millis() - t0 < maxMs && !g_cancel) vTaskDelay(pdMS_TO_TICKS(20));
}

static bool readFrame(uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < FRAME) {
    size_t r = audio::micRead(g_frame + got, FRAME - got, 50);
    got += r;
    if (g_cancel || millis() - t0 > timeoutMs) return false;
  }
  return true;
}

// Plays the streamed reply. Returns true if the stream ended cleanly.
static bool playReply(net::Exchange& ex) {
  static uint8_t buf[2048];
  g_phase = SPEAKING;
  audio::streamBegin(VOICE_PREBUFFER_BYTES);
  uint32_t start = millis();
  bool clean = false;
  for (;;) {
    if (g_cancel) break;
    int r = ex.readBody(buf, sizeof(buf), VOICE_STALL_MS);
    if (r == 0) { clean = true; break; }
    if (r < 0) {
      LOGE("VOICE", "reply stream stalled or was cut");
      break;
    }
    size_t off = 0;
    while (off < (size_t)r && !g_cancel) {
      off += audio::streamWrite(buf + off, r - off, 200);
      if (!audio::streamActive()) break;      // playback was stopped by someone else
    }
    if (millis() - start > 120000) break;
  }
  audio::streamEnd();
  waitPlaybackDone(15000);
  return clean;
}

static Result doSay() {
  if (!net::connected()) return VR_OFFLINE;
  g_phase = CONNECTING;
  if (!net::resolveServer(false)) return VR_OFFLINE;
  char path[400] = "/api/v1/debug/say?text=";
  size_t o = strlen(path);
  for (const char* p = g_sayText; *p && o + 4 < sizeof(path); p++) {   // URL-encode
    uint8_t c = (uint8_t)*p;
    if (isalnum(c) || c == '.' || c == ',' || c == '!' || c == '?' || c == '-') path[o++] = (char)c;
    else o += snprintf(path + o, sizeof(path) - o, "%%%02X", c);
  }
  path[o] = 0;
  net::Exchange ex;
  if (!ex.openGet(path)) { net::forgetServer(); return VR_BACKEND_ERROR; }
  g_phase = THINKING;
  if (!ex.readHead(30000) || ex.status() != 200) {
    LOGE("VOICE", "say failed, HTTP %d", ex.status());
    ex.close();
    return VR_BACKEND_ERROR;
  }
  bool ok = playReply(ex);
  ex.close();
  return g_cancel ? VR_CANCELLED : (ok ? VR_OK : VR_BACKEND_ERROR);
}

static Result doConversation() {
  if (!net::connected()) return VR_OFFLINE;
  g_phase = CONNECTING;
  if (!net::resolveServer(false)) return VR_OFFLINE;

  // ---- listening ----
  g_phase = LISTENING;
  sounds::chirp(sounds::LISTEN);
  waitPlaybackDone(1000);
  audio::micStart();
  uint32_t t0 = millis();
  while (!audio::micCapturing() && millis() - t0 < 1500 && !g_cancel) vTaskDelay(pdMS_TO_TICKS(10));

  Vad vad;
  uint32_t calEnd = millis() + VAD_CALIBRATE_MS;
  while (millis() < calEnd) {
    if (!readFrame(500)) { audio::micStop(); return g_cancel ? VR_CANCELLED : VR_BACKEND_ERROR; }
    vad.calibrate(rmsOf(g_frame, FRAME));
  }

  int preHead = 0, preCount = 0;
  uint32_t waitStart = millis();
  int ev = 0;
  while (ev != 1) {
    if (!readFrame(500)) { audio::micStop(); return g_cancel ? VR_CANCELLED : VR_BACKEND_ERROR; }
    memcpy(g_preroll[preHead], g_frame, sizeof(g_frame));
    preHead = (preHead + 1) % PREROLL_FRAMES;
    if (preCount < PREROLL_FRAMES) preCount++;
    ev = vad.feed(rmsOf(g_frame, FRAME), 20);
    if (ev != 1 && millis() - waitStart > VAD_NO_SPEECH_MS) {
      audio::micStop();
      LOGI("VOICE", "no speech heard (noise floor %.0f)", vad.noise);
      return VR_NO_SPEECH;
    }
  }

  // ---- speech started: open the upload and stream while recording ----
  g_phase = UPLOADING;
  net::Exchange ex;
  if (!ex.openPost("/api/v1/voice/chat")) {
    audio::micStop();
    net::forgetServer();
    return VR_BACKEND_ERROR;
  }
  bool sendOk = true;
  for (int i = 0; i < preCount && sendOk; i++)
    sendOk = ex.sendAudio(g_preroll[(preHead - preCount + i + PREROLL_FRAMES) % PREROLL_FRAMES], FRAME);
  uint32_t recStart = millis();
  while (sendOk) {
    if (!readFrame(500)) break;
    sendOk = ex.sendAudio(g_frame, FRAME);
    if (vad.feed(rmsOf(g_frame, FRAME), 20) == 3) break;
    if (millis() - recStart > VAD_MAX_RECORD_MS) break;
  }
  audio::micStop();
  if (g_cancel) { ex.close(); return VR_CANCELLED; }
  if (!sendOk || !ex.finishUpload()) {
    LOGE("VOICE", "upload failed");
    ex.close();
    net::forgetServer();
    return VR_BACKEND_ERROR;
  }
  sounds::chirp(sounds::LISTEN_DONE);

  // ---- thinking: ASR + LLM + tools + first TTS sentence on the backend ----
  g_phase = THINKING;
  if (!ex.readHead(VOICE_HEADER_TIMEOUT_MS)) {
    ex.close();
    return VR_BACKEND_ERROR;
  }
  strlcpy(g_transcript, ex.transcript(), sizeof(g_transcript));
  if (ex.status() == 204) {
    ex.close();
    return VR_NO_SPEECH;
  }
  if (ex.status() != 200) {
    char body[160] = "";
    int r = ex.readBody((uint8_t*)body, sizeof(body) - 1, 2000);
    if (r > 0) body[r] = 0;
    LOGE("VOICE", "backend HTTP %d %s", ex.status(), body);
    ex.close();
    return VR_BACKEND_ERROR;
  }
  if (g_transcript[0]) LOGI("VOICE", "heard: %s", g_transcript);
  bool ok = playReply(ex);
  ex.close();
  g_turns++;
  return g_cancel ? VR_CANCELLED : (ok ? VR_OK : VR_BACKEND_ERROR);
}

static void voiceTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    g_cancel = false;
    g_transcript[0] = 0;
    Result r = g_sayMode ? doSay() : doConversation();
    g_reachable = (r == VR_OK || r == VR_NO_SPEECH);
    if (r == VR_CANCELLED) audio::stopPlayback();
    g_phase = IDLE;
    g_result = r;
    g_busy = false;
    LOGI("VOICE", "turn finished: %s", resultName(r));
  }
}

void begin() {
  xTaskCreatePinnedToCore(voiceTask, "voice", 8192, nullptr, 3, &g_task, 0);
}

static bool kick(bool sayMode) {
  if (!g_task || g_busy) return false;
  g_busy = true;
  g_sayMode = sayMode;
  g_result = VR_NONE;
  xTaskNotifyGive(g_task);
  return true;
}

bool startConversation() { return kick(false); }

bool say(const char* text) {
  if (g_busy) return false;
  strlcpy(g_sayText, text, sizeof(g_sayText));
  return kick(true);
}

void cancel() {
  if (!g_busy) return;
  g_cancel = true;
  audio::micStop();
  audio::stopPlayback();
}

Phase phase() { return g_phase; }

Result takeResult() {
  Result r = g_result;
  g_result = VR_NONE;
  return r;
}

const char* lastTranscript() { return g_transcript; }
uint32_t turns() { return g_turns; }
bool backendReachable() { return g_reachable; }

bool probeBackend() {
  if (!net::connected() || g_busy) return false;
  if (!net::resolveServer(false)) return false;
  char body[256];
  int st = net::httpGet("/health", body, sizeof(body), 4000);
  g_reachable = st == 200;
  Serial.printf("[VOICE] backend %s /health -> HTTP %d %s\n", net::serverString(), st, st == 200 ? "OK" : "");
  return g_reachable;
}

const char* phaseName(Phase p) {
  static const char* n[] = {"idle", "connecting", "listening", "uploading", "thinking", "speaking"};
  return (unsigned)p < 6 ? n[p] : "?";
}

const char* resultName(Result r) {
  static const char* n[] = {"none", "ok", "no speech", "offline", "backend error", "cancelled", "busy"};
  return (unsigned)r < 7 ? n[r] : "?";
}

}  // namespace voice
