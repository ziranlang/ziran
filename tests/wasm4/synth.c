#include "../../modules/wasm4/synth.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  W4Voice voices[4] = {{0}};
  float samples[1600] = {0};
  w4_voice_set(&voices[2], 440, 1, 100, TONE_TRIANGLE | TONE_PAN_LEFT);
  w4_voices_mix(voices, samples, 800);
  for (unsigned i = 0; i < 800; i++) {
    double phase = fmod((i / 4) * 440.0 / 12000, 1);
    assert(fabs(samples[2 * i] - .25 * (4 * fabs(phase - .5) - 1)) < 1e-6);
    assert(samples[2 * i + 1] == 0);
  }
  assert(voices[2].at == 200 && voices[2].sub == 0);
  memset(samples, 0, sizeof samples);
  w4_voices_mix(voices, samples, 800);
  for (unsigned i = 0; i < 1600; i++) {
    assert(samples[i] == 0);
  }
  w4_voice_set(&voices[0], 220, 2, 50, TONE_PULSE1);
  w4_voice_set(&voices[2], 330, 2, 25, TONE_TRIANGLE);
  w4_voices_mix(voices, samples, 7);
  W4Voice other = voices[0];
  w4_voice_set(&voices[2], 880, 2, 100, TONE_TRIANGLE | TONE_PAN_RIGHT);
  assert(voices[2].at == 0 && voices[2].phase == 0 && voices[2].sub == 0);
  assert(memcmp(&voices[0], &other, sizeof other) == 0);
  memset(samples, 0, sizeof samples);
  voices[0] = (W4Voice){0};
  w4_voices_mix(voices, samples, 4);
  for (unsigned i = 0; i < 4; i++) {
    assert(samples[2 * i] == 0 && samples[2 * i + 1] == .25f);
  }
  w4_voice_set(&voices[2], 440, 0, 100, TONE_TRIANGLE);
  memset(samples, 0, sizeof samples);
  w4_voices_mix(voices, samples, 800);
  for (unsigned i = 0; i < 1600; i++) {
    assert(samples[i] == 0);
  }
  puts("PASS: 12 kHz waveform, 4x hold, pan, duration and channel replacement");
}
