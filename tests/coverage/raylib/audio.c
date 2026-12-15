#define _POSIX_C_SOURCE 200809L
/* Compare real device and playback state. Keep the mixer muted so the suite
 * can play independent voices without producing audible test tones. */
#include "releases.h"
#include <math.h>
#include <stdio.h>

static int scaled(float x) {
  return (int)round(x * 1000);
}

static void sound_cases(void) {
  Wave wave = {24000, 24000, 16, 1, MemAlloc(24000 * sizeof(short))};
  if (!wave.data) {
    return;
  }
  for (int i = 0; i < 24000; i++) {
    ((short *)wave.data)[i] = (i % 128 - 64) * 128;
  }
  Sound a = LoadSoundFromWave(wave);
  printf("LoadSoundFromWave %d %d %d %d\n", IsSoundValid(a),
         a.frameCount == a.stream.sampleRate, a.stream.channels, a.stream.sampleSize);
  if (!ExportWave(wave, "sound-probe.wav")) {
    UnloadWave(wave);
    UnloadSound(a);
    return;
  }
  Sound file = LoadSound("sound-probe.wav");
  printf("LoadSound %d %d %d\n", IsSoundValid(file), file.frameCount == a.frameCount,
         file.stream.buffer != a.stream.buffer);
  UnloadWave(wave);
  Sound alias = LoadSoundAlias(a);
  printf("LoadSoundAlias %d %d %d\n", IsSoundValid(alias),
         alias.frameCount == a.frameCount, alias.stream.buffer != a.stream.buffer);
  Sound malformed = a;
  malformed.stream.channels = 0;
  printf("IsSoundValid %d %d %d\n", IsSoundValid(a), IsSoundValid((Sound){0}),
         IsSoundValid(malformed));
  int idle = IsSoundPlaying(a);
  PlaySound(a);
  printf("PlaySound %d %d\n", idle, IsSoundPlaying(a));
  printf("IsSoundPlaying %d %d\n", IsSoundPlaying(a), IsSoundPlaying(alias));
  PlaySound(alias);
  PauseSound(a);
  printf("PauseSound %d %d\n", IsSoundPlaying(a), IsSoundPlaying(alias));
  ResumeSound(a);
  printf("ResumeSound %d %d\n", IsSoundPlaying(a), IsSoundPlaying(alias));
  float patch[] = {0.25f, -0.25f, -0.5f, 0.5f};
  UpdateSound(a, patch, 2);
  printf("UpdateSound %d %d\n", IsSoundPlaying(a), IsSoundPlaying(alias));
  PlaySound(a);
  StopSound(alias);
  printf("StopSound %d %d\n", IsSoundPlaying(a), IsSoundPlaying(alias));
  watch(alias.stream.buffer);
  UnloadSoundAlias(alias);
  printf("UnloadSoundAlias %d %d\n", release_mask(), IsSoundPlaying(a));
  StopSound(a);
  watch(a.stream.buffer);
  UnloadSound(a);
  printf("UnloadSound %d\n", release_mask());
  UnloadSound(file);
}

static void stream_cases(void) {
  SetAudioStreamBufferSizeDefault(4096);
  AudioStream stream = LoadAudioStream(48000, 32, 2);
  printf("LoadAudioStream %d %d %d %d\n", IsAudioStreamValid(stream), stream.sampleRate,
         stream.sampleSize, stream.channels);
  AudioStream bad = stream;
  bad.sampleSize = 0;
  printf("IsAudioStreamValid %d %d %d\n", IsAudioStreamValid(stream),
         IsAudioStreamValid((AudioStream){0}), IsAudioStreamValid(bad));
  int idle = IsAudioStreamPlaying(stream);
  PlayAudioStream(stream);
  printf("PlayAudioStream %d %d\n", idle, IsAudioStreamPlaying(stream));
  PauseAudioStream(stream);
  printf("PauseAudioStream %d\n", IsAudioStreamPlaying(stream));
  float *samples = MemAlloc(4097 * 2 * sizeof(float));
  if (!samples) {
    UnloadAudioStream(stream);
    return;
  }
  for (int i = 0; i < 4097; i++) {
    samples[2 * i] = ((int)(i % 63) - 31) / 64.0f;
    samples[2 * i + 1] = -samples[2 * i];
  }
  int empty = IsAudioStreamProcessed(stream);
  UpdateAudioStream(stream, samples, 4097);
  UpdateAudioStream(stream, samples, 4096);
  printf("SetAudioStreamBufferSizeDefault %d\n", IsAudioStreamProcessed(stream));
  int single = IsAudioStreamProcessed(stream);
  UpdateAudioStream(stream, samples, 2048);
  printf("UpdateAudioStream %d %d\n", single, IsAudioStreamProcessed(stream));
  printf("IsAudioStreamProcessed %d %d %d\n", empty, single,
         IsAudioStreamProcessed(stream));
  MemFree(samples);
  ResumeAudioStream(stream);
  printf("ResumeAudioStream %d\n", IsAudioStreamPlaying(stream));
  printf("IsAudioStreamPlaying %d %d\n", idle, IsAudioStreamPlaying(stream));
  StopAudioStream(stream);
  printf("StopAudioStream %d %d\n", IsAudioStreamPlaying(stream),
         IsAudioStreamProcessed(stream));
  watch(stream.buffer);
  UnloadAudioStream(stream);
  printf("UnloadAudioStream %d\n", release_mask());
  SetAudioStreamBufferSizeDefault(0);
}

static void music_cases(void) {
  SetAudioStreamBufferSizeDefault(4096);
  int length = 0;
  unsigned char *bytes = LoadFileData("sound-probe.wav", &length);
  Music music = LoadMusicStreamFromMemory(".wav", bytes, length);
  Music file = LoadMusicStream("sound-probe.wav");
  printf("LoadMusicStreamFromMemory %d %d %d %d %d %d\n", IsMusicValid(music),
         music.frameCount, music.stream.sampleRate, music.stream.sampleSize,
         music.stream.channels, music.looping);
  printf("LoadMusicStream %d %d %d\n", IsMusicValid(file),
         file.frameCount == music.frameCount, file.ctxData != music.ctxData);
  printf("IsMusicValid %d %d\n", IsMusicValid(music), IsMusicValid((Music){0}));
  printf("GetMusicTimeLength %d %d\n", scaled(GetMusicTimeLength(music)),
         scaled(GetMusicTimeLength(file)));
  int start = scaled(GetMusicTimePlayed(music));
  SeekMusicStream(music, 0.25f);
  printf("SeekMusicStream %d %d\n", start, scaled(GetMusicTimePlayed(music)));
  SeekMusicStream(music, 0.625f);
  int at625 = scaled(GetMusicTimePlayed(music));
  music.looping = false;
  SeekMusicStream(music, GetMusicTimeLength(music));
  int atEnd = scaled(GetMusicTimePlayed(music));
  SeekMusicStream(music, 1.125f);
  printf("GetMusicTimePlayed %d %d %d %d\n", at625, scaled(GetMusicTimePlayed(file)),
         atEnd, scaled(GetMusicTimePlayed(music)));
  StopMusicStream(music);
  int stopped = IsMusicStreamPlaying(file);
  PlayMusicStream(file);
  printf("PlayMusicStream %d %d\n", stopped, IsMusicStreamPlaying(file));
  PauseMusicStream(file);
  printf("PauseMusicStream %d\n", IsMusicStreamPlaying(file));
  int available = IsAudioStreamProcessed(file.stream);
  UpdateMusicStream(file);
  printf("UpdateMusicStream %d %d\n", available, IsAudioStreamProcessed(file.stream));
  ResumeMusicStream(file);
  printf("ResumeMusicStream %d\n", IsMusicStreamPlaying(file));
  printf("IsMusicStreamPlaying %d %d\n", IsMusicStreamPlaying(file),
         IsMusicStreamPlaying(music));
  StopMusicStream(file);
  printf("StopMusicStream %d %d\n", IsMusicStreamPlaying(file),
         scaled(GetMusicTimePlayed(file)));
  watch(file.ctxData);
  watch(file.stream.buffer);
  UnloadMusicStream(file);
  printf("UnloadMusicStream %d\n", release_mask());
  UnloadMusicStream(music);
  UnloadFileData(bytes);
  SetAudioStreamBufferSizeDefault(0);
}

/* Measure the stereo signal before the muted device. A square wave with
 * 128-frame half periods has long flat sections, even after resampling. */
typedef struct Levels {
  int left, right, pitch;
} Levels;

#ifdef RAYLIB_REFERENCE
#include <errno.h>
#include <semaphore.h>
#include <time.h>

enum { CAPTURE_FRAMES = 8192 };

static sem_t capture_ready;
static float signal[2 * CAPTURE_FRAMES];
static int captured;

static void receive(void *data, unsigned frames) {
  float *in = data;
  for (unsigned i = 0; i < frames && captured < CAPTURE_FRAMES; i++) {
    float l = in[2 * i], r = in[2 * i + 1];
    if (!captured && fabs(l) + fabs(r) < 0.025) {
      continue;
    }
    signal[2 * captured] = l;
    signal[2 * captured + 1] = r;
    captured++;
    if (captured == CAPTURE_FRAMES) {
      sem_post(&capture_ready);
    }
  }
}

static void start_capture(void) {
  if (sem_init(&capture_ready, 0, 0)) {
    perror("Audio capture semaphore");
    abort();
  }
  captured = 0;
  AttachAudioMixedProcessor(receive);
}

static void wait_for_capture(void) {
  /* Wait for the mixer to fill the observation buffer. Device startup and
   * callback scheduling can exceed one buffer duration under build load. */
  struct timespec deadline;
  if (clock_gettime(CLOCK_REALTIME, &deadline)) {
    abort();
  }
  deadline.tv_sec += 3;
  int status;
  do {
    status = sem_timedwait(&capture_ready, &deadline);
  } while (status && errno == EINTR);
  if (status) {
    perror("Waiting for reference audio");
    abort();
  }
}

static Levels measure(AudioStream stream, unsigned deviceRate) {
  (void)stream;
  wait_for_capture();
  DetachAudioMixedProcessor(receive);
  sem_destroy(&capture_ready);
  int first = -1, last = -1, edges = 0, side = 0, n = 0;
  double left = 0, right = 0;
  for (int i = 0; i < captured; i++) {
    float x = signal[2 * i] + signal[2 * i + 1];
    if ((side >= 0 && x < -0.025) || (side <= 0 && x > 0.025)) {
      side = x > 0 ? 1 : -1;
      if (edges == 1) {
        first = i;
      }
      last = i;
      edges++;
    }
    if (edges >= 2 && i - last >= 12 && i - last < 20 && fabs(x) > 0.025) {
      left += fabs(signal[2 * i]);
      right += fabs(signal[2 * i + 1]);
      n++;
    }
  }
  if (edges < 10 || !n) {
    fprintf(stderr, "No steady reference audio signal\n");
    abort();
  }
  return (Levels){
      (int)round(left * 200 / n), (int)round(right * 200 / n),
      (int)round((edges - 2) * 128.0 * deviceRate * 100 / ((last - first) * 48000.0))};
}
#else
/* Read the actual output voice. The service applies its volume before the
 * two channel gains and controls resampling with a separate rate. */
static Levels measure(AudioStream stream, unsigned deviceRate) {
  (void)deviceRate;
  if (!stream.buffer || !stream.buffer->voice) {
    return (Levels){-1, -1, -1};
  }
  zx_value state = zx_audio_request(zr_audio_id("voiceInfo", stream.buffer->voice));
  zx_value volume = zx_get(state, "volume"), l = zx_get(state, "leftGain"),
           r = zx_get(state, "rightGain"), pitch = zx_get(state, "rate");
  if (!zxv_is_number(volume) || !zxv_is_number(l) || !zxv_is_number(r) ||
      !zxv_is_number(pitch)) {
    return (Levels){-1, -1, -1};
  }
  return (Levels){(int)round(zxv_as_number(volume) * zxv_as_number(l) * 100),
                  (int)round(zxv_as_number(volume) * zxv_as_number(r) * 100),
                  (int)round(zxv_as_number(pitch) * 100)};
}
#endif

/* Compare the resulting channel levels and rates to hundredths. The first
 * pair varies volume at the center, then pan is clamped to each extreme.
 * The two final rates measure changes on both sides of normal speed. */
static void print_controls(const char *kind, Levels *v) {
  printf("Set%sVolume %d %d %d %d\n", kind, v[0].left, v[0].right, v[1].left,
         v[1].right);
  printf("Set%sPan %d %d %d %d %d %d\n", kind, v[1].left, v[1].right, v[2].left,
         v[2].right, v[3].left, v[3].right);
  printf("Set%sPitch %d %d %d\n", kind, v[1].pitch, v[2].pitch, v[3].pitch);
}

static void levels(void) {
  const int frames = 8192;
  float *samples = MemAlloc(frames * 2 * sizeof(float));
  if (!samples) {
    abort();
  }
  for (int i = 0; i < frames; i++) {
    samples[2 * i] = samples[2 * i + 1] = (i / 128) % 2 ? 0.5f : -0.5f;
  }
  Wave wave = {frames, 48000, 32, 2, samples};
  Sound sound = LoadSoundFromWave(wave);
  SetAudioStreamBufferSizeDefault(frames);
  AudioStream stream = LoadAudioStream(48000, 32, 2);
  if (!ExportWave(wave, "levels.wav")) {
    abort();
  }
  Music music = LoadMusicStream("levels.wav");
  if (!IsSoundValid(sound) || !IsAudioStreamValid(stream) || !IsMusicValid(music)) {
    abort();
  }
  Levels soundValues[4], streamValues[4], musicValues[4];
  for (int i = 0; i < 4; i++) {
    float volume = i == 0 ? 0.25f : 0.75f;
    float pan = i < 2 ? 0 : (i == 2 ? -1.25f : 1.25f);
    float pitch = i < 2 ? 1.0f : (i == 2 ? 2.0f : 0.75f);
    SetSoundVolume(sound, volume);
    SetSoundPan(sound, pan);
    SetSoundPitch(sound, pitch);
#ifdef RAYLIB_REFERENCE
    start_capture();
#endif
    PlaySound(sound);
    soundValues[i] = measure(sound.stream, sound.stream.sampleRate);
    StopSound(sound);
    PlayAudioStream(stream);
    PauseAudioStream(stream);
    UpdateAudioStream(stream, samples, frames);
    SetAudioStreamVolume(stream, volume);
    SetAudioStreamPan(stream, pan);
    SetAudioStreamPitch(stream, pitch);
#ifdef RAYLIB_REFERENCE
    start_capture();
#endif
    ResumeAudioStream(stream);
    streamValues[i] = measure(stream, sound.stream.sampleRate);
    StopAudioStream(stream);
    PlayMusicStream(music);
    PauseMusicStream(music);
    UpdateMusicStream(music);
    SetMusicVolume(music, volume);
    SetMusicPan(music, pan);
    SetMusicPitch(music, pitch);
#ifdef RAYLIB_REFERENCE
    start_capture();
#endif
    ResumeMusicStream(music);
    musicValues[i] = measure(music.stream, sound.stream.sampleRate);
    StopMusicStream(music);
  }
  print_controls("Sound", soundValues);
  print_controls("AudioStream", streamValues);
  print_controls("Music", musicValues);
  UnloadSound(sound);
  UnloadAudioStream(stream);
  UnloadMusicStream(music);
  FileRemove("levels.wav");
  MemFree(samples);
  SetAudioStreamBufferSizeDefault(0);
}

/* Measure the actual float stereo blocks after source conversion and each
 * ordered processor chain. The reference mixer runs on a separate thread. */
static int observed, left_sample, right_sample;

static void generate_samples(void *data, unsigned frames) {
  short *samples = data;
  for (unsigned i = 0; i < frames; i++) {
    samples[2 * i] = 8192;
    samples[2 * i + 1] = -16384;
  }
}

static void offset_samples(void *data, unsigned frames) {
  float *samples = data;
  for (unsigned i = 0; i < frames * 2; i++) {
    samples[i] += 0.125f;
  }
}

static void halve_samples(void *data, unsigned frames) {
  float *samples = data;
  for (unsigned i = 0; i < frames * 2; i++) {
    samples[i] *= 0.5f;
  }
}

static void observe_samples(void *data, unsigned frames) {
  float *samples = data;
  if (!observed && frames) {
    left_sample = scaled(samples[2 * frames - 2]);
    right_sample = scaled(samples[2 * frames - 1]);
    observed = 1;
#ifdef RAYLIB_REFERENCE
    sem_post(&capture_ready);
#endif
  }
}

static void sample_chain(AudioStream stream, const char *name) {
  observed = 0;
#ifdef RAYLIB_REFERENCE
  if (sem_init(&capture_ready, 0, 0)) {
    abort();
  }
#endif
  AttachAudioStreamProcessor(stream, observe_samples);
  PlayAudioStream(stream);
#ifdef RAYLIB_REFERENCE
  wait_for_capture();
#endif
  StopAudioStream(stream);
  DetachAudioStreamProcessor(stream, observe_samples);
#ifdef RAYLIB_REFERENCE
  sem_destroy(&capture_ready);
#endif
  if (!observed) {
    abort();
  }
  printf("%s %d %d\n", name, left_sample, right_sample);
}

static void callback_cases(void) {
  SetAudioStreamBufferSizeDefault(1024);
  AudioStream stream = LoadAudioStream(48000, 16, 2);
  if (!IsAudioStreamValid(stream)) {
    abort();
  }
  SetAudioStreamCallback(stream, generate_samples);
  sample_chain(stream, "SetAudioStreamCallback");
  AttachAudioStreamProcessor(stream, offset_samples);
  AttachAudioStreamProcessor(stream, halve_samples);
  AttachAudioStreamProcessor(stream, offset_samples);
  sample_chain(stream, "AttachAudioStreamProcessor");
  DetachAudioStreamProcessor(stream, offset_samples);
  sample_chain(stream, "DetachAudioStreamProcessor");
  DetachAudioStreamProcessor(stream, halve_samples);
  SetAudioStreamCallback(stream, NULL);
  UnloadAudioStream(stream);
  SetAudioStreamBufferSizeDefault(0);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  int before = IsAudioDeviceReady();
  InitAudioDevice();
  int ready = IsAudioDeviceReady();
  printf("InitAudioDevice %d %d\n", before, ready);
  if (!ready) {
    return 1;
  }
  float initial = GetMasterVolume();
  SetMasterVolume(0.375f);
  printf("SetMasterVolume %d %d\n", scaled(initial), scaled(GetMasterVolume()));
  SetMasterVolume(0.0f);
  printf("GetMasterVolume %d\n", scaled(GetMasterVolume()));
  sound_cases();
  stream_cases();
  music_cases();
  levels();
  callback_cases();
  FileRemove("sound-probe.wav");
  CloseAudioDevice();
  printf("CloseAudioDevice %d\n", IsAudioDeviceReady());
  printf("IsAudioDeviceReady %d %d %d\n", before, ready, IsAudioDeviceReady());
  return 0;
}
