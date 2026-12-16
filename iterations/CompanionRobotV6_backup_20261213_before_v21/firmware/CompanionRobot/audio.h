#pragma once
// Single owner of the I2S peripheral. One FreeRTOS task writes a 10 ms block every period
// (playback data, generated tones or digital silence - the amplifier never starves) and reads
// the microphone block that the same clock produced.
// Half duplex by design: microphone samples are dropped while anything is playing and for
// MIC_COOLDOWN_MS afterwards, so the robot never hears itself.
#include <Arduino.h>

namespace audio {

struct Note {
  uint16_t hz;     // 0 = rest
  uint16_t ms;
};

struct Stats {
  uint32_t blocks;
  uint32_t partialWrites;   // write() returned fewer bytes than asked (handled by retrying)
  uint32_t writeTimeouts;
  uint32_t shortReads;
  uint32_t underruns;       // stream playback ran dry before the end was signalled
  uint32_t micDropped;      // mic ring full
  uint32_t maxLoopUs;
};

bool begin();
bool ok();
const char* error();

// ---- playback (any task) ----
void playNotes(const Note* notes, int n);          // notes must stay valid (static) while playing
void playClip(const uint8_t* ulaw8k, size_t len);  // G.711 mu-law, 8 kHz mono (offline phrases)
void playPcm(const int16_t* pcm, size_t samples);  // 16 kHz mono, buffer must stay valid while playing
void stopPlayback();
bool isPlaying();
uint8_t outputLevel();                             // 0..255 envelope, drives the speaking mouth

// streamed playback (voice replies). Producer: voice task.
void streamBegin(uint32_t prebufferBytes);
size_t streamWrite(const uint8_t* pcm16, size_t bytes, uint32_t timeoutMs);
void streamEnd();                                  // no more data: play out what is buffered
bool streamActive();

// ---- microphone (one consumer) ----
void micStart();                                   // clears the ring, starts capture when allowed
void micStop();
bool micCapturing();                               // false while playing / in cooldown
size_t micRead(int16_t* dst, size_t samples, uint32_t timeoutMs);
uint16_t micLevelRms();                            // last 10 ms block, 16-bit scale

// ---- settings / diagnostics ----
void setVolume(uint8_t pct);                       // clamped to AUDIO_VOLUME_MAX
uint8_t volume();
Stats stats();
void slotLevels(uint32_t& rmsSlot0, uint32_t& rmsSlot1);   // raw 32-bit slot RMS (>>16) for "mic test"

// pure helper, host-tested
int16_t ulawDecode(uint8_t u);

}  // namespace audio
