#pragma once
// Online voice conversation, running in its own task so the main loop (touch, motors, web,
// display) never waits for the network.
//   INMP441 -> VAD -> chunked HTTP upload -> backend (ASR + GPT + tools + TTS)
//   -> streamed 16 kHz PCM -> I2S playback
// The backend executes robot tools by calling this robot's REST API, so tool results are real.
#include <Arduino.h>

namespace voice {

enum Phase { IDLE, CONNECTING, LISTENING, UPLOADING, THINKING, SPEAKING };
enum Result { VR_NONE, VR_OK, VR_NO_SPEECH, VR_OFFLINE, VR_BACKEND_ERROR, VR_CANCELLED, VR_BUSY };

void begin();
bool startConversation();               // false if a turn is already running
bool say(const char* text);             // TTS only via backend /api/v1/debug/say (online)
void cancel();                          // stops recording / playback as soon as possible
Phase phase();
Result takeResult();                    // returns and clears the last finished turn's result
const char* lastTranscript();
const char* phaseName(Phase p);
const char* resultName(Result r);
uint32_t turns();
bool backendReachable();                // last /health probe
bool probeBackend();                    // blocking GET /health (call from serial/diagnostics only)

// VAD core, host-tested
struct Vad {
  float noise = 0;
  int loudMs = 0, quietMs = 0, speechMs = 0;
  bool speaking = false;
  void calibrate(float rms) { noise = noise == 0 ? rms : noise * 0.9f + rms * 0.1f; }
  // returns: 0 waiting, 1 speech started this frame, 2 speech continuing, 3 speech ended
  int feed(float rms, int frameMs);
};

}  // namespace voice
