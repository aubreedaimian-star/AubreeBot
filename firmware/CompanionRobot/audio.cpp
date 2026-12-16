#include "audio.h"
#include "config.h"
#include "pins.h"
#include "eventlog.h"
#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <math.h>

namespace audio {

static I2SClass g_i2s;
static bool g_ok = false;
static const char* g_err = "not started";

enum Src : uint8_t { SRC_NONE, SRC_NOTES, SRC_CLIP, SRC_PCM, SRC_STREAM };

static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
// --- source description (written by API callers, read by the audio task under g_mux) ---
static volatile Src g_src = SRC_NONE;
static const Note* g_notes = nullptr;
static int g_noteCount = 0, g_noteIdx = 0;
static uint32_t g_noteSamplesLeft = 0;
static float g_phase = 0;
static const uint8_t* g_clip = nullptr;
static size_t g_clipLen = 0, g_clipPos = 0;
static int16_t g_clipPrev = 0;
static const int16_t* g_pcm = nullptr;
static size_t g_pcmLen = 0, g_pcmPos = 0;
static volatile uint32_t g_generation = 0;     // bumps on every new source / stop

// --- streaming ---
static StreamBufferHandle_t g_playRing = nullptr;
static volatile bool g_streamPriming = false, g_streamEnded = false;
static volatile uint32_t g_prebuffer = 0;
static bool g_carryValid = false;
static uint8_t g_carry = 0;

// --- microphone ---
static StreamBufferHandle_t g_micRing = nullptr;
static volatile bool g_micOn = false;
static volatile uint32_t g_lastPlayEnd = 0;
static volatile uint16_t g_micRms = 0;
static volatile uint32_t g_slot0 = 0, g_slot1 = 0;

static volatile uint8_t g_volume = AUDIO_VOLUME_DEFAULT;
static volatile uint8_t g_level = 0;
static Stats g_stats = {};

static const size_t FRAMES = AUDIO_BLOCK_FRAMES;
static int32_t g_tx[FRAMES * 2];
static int32_t g_rx[FRAMES * 2];
static int16_t g_mono[FRAMES];

int16_t ulawDecode(uint8_t u) {
  u = ~u;
  int sign = u & 0x80;
  int exponent = (u >> 4) & 0x07;
  int mantissa = u & 0x0F;
  int sample = ((mantissa << 3) + 0x84) << exponent;
  sample -= 0x84;
  return (int16_t)(sign ? -sample : sample);
}

// ---------------------------------------------------------------- source rendering
// Fills g_mono with FRAMES samples. Returns false when there was nothing to play (silence).
static bool render() {
  portENTER_CRITICAL(&g_mux);
  Src src = g_src;
  portEXIT_CRITICAL(&g_mux);

  switch (src) {
    case SRC_NONE:
      memset(g_mono, 0, sizeof(g_mono));
      return false;

    case SRC_NOTES: {
      for (size_t i = 0; i < FRAMES; i++) {
        while (g_noteSamplesLeft == 0) {
          if (g_noteIdx >= g_noteCount) {
            memset(g_mono + i, 0, (FRAMES - i) * sizeof(int16_t));
            portENTER_CRITICAL(&g_mux);
            g_src = SRC_NONE;
            portEXIT_CRITICAL(&g_mux);
            g_lastPlayEnd = millis();
            return true;
          }
          g_noteSamplesLeft = (uint32_t)g_notes[g_noteIdx].ms * AUDIO_RATE / 1000;
          g_noteIdx++;
        }
        const Note& n = g_notes[g_noteIdx - 1];
        int16_t s = 0;
        if (n.hz) {
          // soft attack/release (5 ms) to avoid clicks
          uint32_t total = (uint32_t)n.ms * AUDIO_RATE / 1000;
          uint32_t pos = total - g_noteSamplesLeft;
          float env = 1.0f;
          const uint32_t ramp = AUDIO_RATE / 200;
          if (pos < ramp) env = (float)pos / ramp;
          else if (g_noteSamplesLeft < ramp) env = (float)g_noteSamplesLeft / ramp;
          s = (int16_t)(sinf(g_phase) * 12000.0f * env);
          g_phase += 2.0f * (float)M_PI * n.hz / AUDIO_RATE;
          if (g_phase > 2.0f * (float)M_PI) g_phase -= 2.0f * (float)M_PI;
        }
        g_mono[i] = s;
        g_noteSamplesLeft--;
      }
      return true;
    }

    case SRC_CLIP: {   // 8 kHz mu-law -> 16 kHz by linear interpolation
      for (size_t i = 0; i < FRAMES; i += 2) {
        if (g_clipPos >= g_clipLen) {
          memset(g_mono + i, 0, (FRAMES - i) * sizeof(int16_t));
          portENTER_CRITICAL(&g_mux);
          g_src = SRC_NONE;
          portEXIT_CRITICAL(&g_mux);
          g_lastPlayEnd = millis();
          return true;
        }
        int16_t cur = ulawDecode(g_clip[g_clipPos++]);
        g_mono[i] = (int16_t)(((int32_t)g_clipPrev + cur) / 2);
        g_mono[i + 1] = cur;
        g_clipPrev = cur;
      }
      return true;
    }

    case SRC_PCM: {
      size_t n = g_pcmLen - g_pcmPos;
      if (n > FRAMES) n = FRAMES;
      memcpy(g_mono, g_pcm + g_pcmPos, n * sizeof(int16_t));
      if (n < FRAMES) memset(g_mono + n, 0, (FRAMES - n) * sizeof(int16_t));
      g_pcmPos += n;
      if (g_pcmPos >= g_pcmLen) {
        portENTER_CRITICAL(&g_mux);
        g_src = SRC_NONE;
        portEXIT_CRITICAL(&g_mux);
        g_lastPlayEnd = millis();
      }
      return true;
    }

    case SRC_STREAM: {
      size_t avail = xStreamBufferBytesAvailable(g_playRing);
      if (g_streamPriming) {
        if (avail < g_prebuffer && !g_streamEnded) {
          memset(g_mono, 0, sizeof(g_mono));
          return false;
        }
        g_streamPriming = false;
      }
      uint8_t* dst = (uint8_t*)g_mono;
      size_t want = sizeof(g_mono), got = 0;
      if (g_carryValid) {
        dst[got++] = g_carry;
        g_carryValid = false;
      }
      got += xStreamBufferReceive(g_playRing, dst + got, want - got, 0);
      if (got & 1) {                      // keep the odd byte for the next block
        g_carry = dst[got - 1];
        g_carryValid = true;
        got--;
      }
      if (got < want) {
        memset(dst + got, 0, want - got);
        if (g_streamEnded && xStreamBufferIsEmpty(g_playRing)) {
          portENTER_CRITICAL(&g_mux);
          g_src = SRC_NONE;
          portEXIT_CRITICAL(&g_mux);
          g_lastPlayEnd = millis();
        } else if (!g_streamEnded) {
          g_stats.underruns++;
          g_streamPriming = true;         // rebuild a small cushion instead of stuttering sample by sample
          g_prebuffer = 3200;
        }
      }
      return true;
    }
  }
  return false;
}

static void audioTask(void*) {
  for (;;) {
    uint32_t t0 = micros();
    bool active = render();

    // ---- mono -> 32-bit stereo with volume (same sample on both slots) ----
    // Power protection (brownouts seen on USB power, 2026-12-11):
    //  * gain ramps up over AUDIO_RAMP_MS after silence, so the amplifier's current rises gently;
    //  * a soft limiter compresses peaks above AUDIO_LIMIT_KNEE 4:1 - speech stays loud, peaks shrink.
    static int32_t rampQ = 0;                       // 0..1024
    const int32_t rampStep = (int32_t)(1024L * FRAMES * 1000L / ((long)AUDIO_RATE * (long)AUDIO_RAMP_MS)) + 1;
    if (active) rampQ = rampQ + rampStep > 1024 ? 1024 : rampQ + rampStep;
    else rampQ = 0;
    int32_t vol = g_volume;
    int32_t peak = 0;
    for (size_t i = 0; i < FRAMES; i++) {
      int32_t s = (int32_t)g_mono[i] * vol / 100;
      s = s * rampQ / 1024;
      if (s > AUDIO_LIMIT_KNEE) s = AUDIO_LIMIT_KNEE + (s - AUDIO_LIMIT_KNEE) / 4;
      else if (s < -AUDIO_LIMIT_KNEE) s = -AUDIO_LIMIT_KNEE + (s + AUDIO_LIMIT_KNEE) / 4;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      int32_t a = s < 0 ? -s : s;
      if (a > peak) peak = a;
      g_tx[2 * i] = s << 16;
      g_tx[2 * i + 1] = s << 16;
    }
    uint8_t lv = (uint8_t)(peak >> 7);
    g_level = lv > g_level ? lv : (uint8_t)(g_level * 7 / 8);

    // ---- write the whole block, handling partial writes ----
    const uint8_t* p = (const uint8_t*)g_tx;
    size_t left = sizeof(g_tx);
    int tries = 0;
    while (left > 0) {
      size_t w = g_i2s.write(p, left);
      if (w < left) g_stats.partialWrites += (w > 0);
      p += w;
      left -= w;
      if (left && ++tries > 20) {
        g_stats.writeTimeouts++;
        break;
      }
      if (left && w == 0) vTaskDelay(1);
    }

    // ---- read the block the same clock produced ----
    size_t r = g_i2s.readBytes((char*)g_rx, sizeof(g_rx));
    if (r < sizeof(g_rx)) {
      g_stats.shortReads++;
      if (r == 0) {
        g_stats.blocks++;
        continue;
      }
    }
    size_t frames = r / 8;
    uint64_t e0 = 0, e1 = 0, e = 0;
    for (size_t i = 0; i < frames; i++) {
      int32_t s0 = g_rx[2 * i] >> 16, s1 = g_rx[2 * i + 1] >> 16;
      e0 += (int64_t)s0 * s0;
      e1 += (int64_t)s1 * s1;
      int32_t v = g_rx[2 * i + MIC_SLOT] >> MIC_SHIFT;
      if (v > 32767) v = 32767;
      if (v < -32768) v = -32768;
      g_mono[i] = (int16_t)v;
      e += (int64_t)v * v;
    }
    if (frames) {
      g_slot0 = (uint32_t)sqrt((double)e0 / frames);
      g_slot1 = (uint32_t)sqrt((double)e1 / frames);
      g_micRms = (uint16_t)sqrt((double)e / frames);
    }
    bool capture = g_micOn && !active && g_src == SRC_NONE && (millis() - g_lastPlayEnd) > MIC_COOLDOWN_MS;
    if (capture && frames) {
      size_t bytes = frames * sizeof(int16_t);
      if (xStreamBufferSend(g_micRing, g_mono, bytes, 0) < bytes) g_stats.micDropped++;
    }
    g_stats.blocks++;
    uint32_t dt = micros() - t0;
    if (dt > g_stats.maxLoopUs && g_stats.blocks > 10) g_stats.maxLoopUs = dt;
  }
}

bool begin() {
  g_playRing = xStreamBufferCreate(AUDIO_PLAY_RING_BYTES, 1);
  g_micRing = xStreamBufferCreate(AUDIO_MIC_RING_BYTES, 2);
  if (!g_playRing || !g_micRing) {
    g_err = "out of memory for audio rings";
    LOGE("AUDIO", "%s", g_err);
    return false;
  }
  // BCLK, WS, DOUT (amp), DIN (mic). Verified wiring: 8, 7, 9, 3.
  g_i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN);
  g_i2s.setTimeout(50);
  if (!g_i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO)) {
    g_err = "I2S begin failed";
    LOGE("AUDIO", "%s", g_err);
    return false;
  }
  // higher priority than loop(), pinned away from the Wi-Fi core
  if (xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 5, nullptr, 1) != pdPASS) {
    g_err = "audio task not created";
    LOGE("AUDIO", "%s", g_err);
    return false;
  }
  g_ok = true;
  g_err = "ok";
  LOGI("AUDIO", "I2S 16 kHz 32-bit stereo, BCLK=%d WS=%d DOUT=%d DIN=%d", PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN);
  return true;
}

bool ok() { return g_ok; }
const char* error() { return g_err; }

static void setSource(Src s) {
  portENTER_CRITICAL(&g_mux);
  g_src = s;
  g_generation++;
  portEXIT_CRITICAL(&g_mux);
}

void playNotes(const Note* notes, int n) {
  if (!g_ok || !notes || n <= 0) return;
  portENTER_CRITICAL(&g_mux);
  g_src = SRC_NONE;
  g_notes = notes;
  g_noteCount = n;
  g_noteIdx = 0;
  g_noteSamplesLeft = 0;
  g_phase = 0;
  portEXIT_CRITICAL(&g_mux);
  setSource(SRC_NOTES);
}

void playClip(const uint8_t* ulaw, size_t len) {
  if (!g_ok || !ulaw || !len) return;
  portENTER_CRITICAL(&g_mux);
  g_src = SRC_NONE;
  g_clip = ulaw;
  g_clipLen = len;
  g_clipPos = 0;
  g_clipPrev = 0;
  portEXIT_CRITICAL(&g_mux);
  setSource(SRC_CLIP);
}

void playPcm(const int16_t* pcm, size_t samples) {
  if (!g_ok || !pcm || !samples) return;
  portENTER_CRITICAL(&g_mux);
  g_src = SRC_NONE;
  g_pcm = pcm;
  g_pcmLen = samples;
  g_pcmPos = 0;
  portEXIT_CRITICAL(&g_mux);
  setSource(SRC_PCM);
}

void stopPlayback() {
  bool was = g_src != SRC_NONE;
  setSource(SRC_NONE);
  g_streamEnded = true;
  if (was) g_lastPlayEnd = millis();
}

bool isPlaying() { return g_src != SRC_NONE; }
uint8_t outputLevel() { return g_level; }

void streamBegin(uint32_t prebufferBytes) {
  if (!g_ok) return;
  setSource(SRC_NONE);
  vTaskDelay(pdMS_TO_TICKS(15));             // let the audio task finish the current block
  xStreamBufferReset(g_playRing);
  g_carryValid = false;
  g_prebuffer = prebufferBytes;
  g_streamEnded = false;
  g_streamPriming = true;
  setSource(SRC_STREAM);
}

size_t streamWrite(const uint8_t* pcm16, size_t bytes, uint32_t timeoutMs) {
  if (!g_ok || g_src != SRC_STREAM) return 0;
  return xStreamBufferSend(g_playRing, pcm16, bytes, pdMS_TO_TICKS(timeoutMs));
}

void streamEnd() { g_streamEnded = true; }
bool streamActive() { return g_src == SRC_STREAM; }

void micStart() {
  g_micOn = false;
  vTaskDelay(pdMS_TO_TICKS(15));
  xStreamBufferReset(g_micRing);
  g_micOn = true;
}

void micStop() { g_micOn = false; }

bool micCapturing() { return g_micOn && g_src == SRC_NONE && (millis() - g_lastPlayEnd) > MIC_COOLDOWN_MS; }

size_t micRead(int16_t* dst, size_t samples, uint32_t timeoutMs) {
  if (!g_ok) return 0;
  size_t got = xStreamBufferReceive(g_micRing, dst, samples * sizeof(int16_t), pdMS_TO_TICKS(timeoutMs));
  return got / sizeof(int16_t);
}

uint16_t micLevelRms() { return g_micRms; }

void setVolume(uint8_t pct) { g_volume = pct > AUDIO_VOLUME_MAX ? AUDIO_VOLUME_MAX : pct; }
uint8_t volume() { return g_volume; }
Stats stats() { return g_stats; }

void slotLevels(uint32_t& a, uint32_t& b) {
  a = g_slot0;
  b = g_slot1;
}

}  // namespace audio
