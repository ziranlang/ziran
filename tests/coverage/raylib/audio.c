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
  printf("GetMusicTimePlayed %d %d\n", scaled(GetMusicTimePlayed(music)),
         scaled(GetMusicTimePlayed(file)));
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
  FileRemove("sound-probe.wav");
  CloseAudioDevice();
  printf("CloseAudioDevice %d\n", IsAudioDeviceReady());
  printf("IsAudioDeviceReady %d %d %d\n", before, ready, IsAudioDeviceReady());
  return 0;
}
