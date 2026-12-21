#include <assert.h>
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>
static int observe_wait(pthread_cond_t *, pthread_mutex_t *);
#define pthread_cond_wait observe_wait
#ifndef AUDIO_NATIVE_SOURCE
#define AUDIO_NATIVE_SOURCE "../../modules/audio/native.c"
#endif
#include AUDIO_NATIVE_SOURCE
#undef pthread_cond_wait

static sem_t parked;
static int writes;
static int measuring, nonzero, parks, returns;
static struct timespec next_write;

static int observe_wait(pthread_cond_t *condition, pthread_mutex_t *lock) {
  if (measuring) {
    __atomic_add_fetch(&parks, 1, __ATOMIC_SEQ_CST);
    int result = pthread_cond_wait(condition, lock);
    __atomic_add_fetch(&returns, 1, __ATOMIC_SEQ_CST);
    return result;
  }
  assert(sem_post(&parked) == 0);
  return pthread_cond_wait(condition, lock);
}

/* No decoder/device is used: this test plays real in-memory PCM through the
   production mixer; fail if it tries to open a decoder or emits idle silence. */
AudioStream *audio_stream_open(FilesReader *reader) {
  (void)reader;
  abort();
}

void audio_stream_close(AudioStream *stream) {
  assert(!stream);
}

int audio_stream_seek(AudioStream *stream, size_t frame) {
  (void)stream;
  (void)frame;
  abort();
}

size_t audio_stream_read(AudioStream *stream, float *output, size_t frames) {
  (void)stream;
  (void)output;
  (void)frames;
  abort();
}

int audio_stream_failed(const AudioStream *stream) {
  (void)stream;
  abort();
}

int pa_simple_write(pa_simple *stream, const void *data, size_t bytes, int *error) {
  (void)stream;
  (void)error;
  assert(bytes == BLOCK_FRAMES * AUDIO_CHANNELS * sizeof(float));
  const float *samples = data;
  if (measuring) {
    __atomic_add_fetch(&writes, 1, __ATOMIC_SEQ_CST);
    if (samples[0] != 0 || samples[1] != 0) {
      __atomic_add_fetch(&nonzero, 1, __ATOMIC_SEQ_CST);
    }
    /* 480 frames at 48 kHz. This is host pacing, not a sound device. */
    next_write.tv_nsec += 10000000;
    if (next_write.tv_nsec >= 1000000000) {
      next_write.tv_sec++;
      next_write.tv_nsec -= 1000000000;
    }
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_write, NULL) ==
           EINTR) {
    }
    return 0;
  }
  assert(samples[0] == 0.25f && samples[1] == -0.5f);
  for (size_t i = 2; i < bytes / sizeof(float); i++) {
    assert(samples[i] == 0);
  }
  writes++;
  return 0;
}

const char *pa_strerror(int error) {
  (void)error;
  abort();
}

static void wait_parked(Audio *audio) {
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += 2;
  assert(sem_timedwait(&parked, &until) == 0);
  /* Acquiring the lock proves pthread_cond_wait released it. */
  pthread_mutex_lock(&audio->lock);
}

static void check_mixer_thread(void) {
  float samples[] = {0.25f, -0.5f};
  Sound sound = {.pcm = {.samples = samples, .frames = 1}};
  Part part = {.sound = &sound, .frames = 1};
  Voice voice = {.paused = 1,
                 .queue = 1,
                 .parts = &part,
                 .part_count = 1,
                 .rate = 1,
                 .volume = 1,
                 .left_gain = 1,
                 .right_gain = 1,
                 .filter_volume = 1,
                 .max_volume = 4};
  Audio audio = {.voices = &voice, .master_volume = 1};
  pthread_mutex_init(&audio.lock, NULL);
  pthread_cond_init(&audio.wake, NULL);
  sem_init(&parked, 0, 0);
  pthread_t worker;
  assert(pthread_create(&worker, NULL, mixer, &audio) == 0);
  wait_parked(&audio);
  assert(writes == 0 && voice.position == 0 && voice.paused);
  voice.paused = 0;
  pthread_cond_signal(&audio.wake);
  pthread_mutex_unlock(&audio.lock);
  wait_parked(&audio);
  assert(writes == 1 && voice.part == voice.part_count);
  /* Appending more data to a retained drained queue wakes it normally. */
  voice.part = 0;
  voice.position = 0;
  pthread_cond_signal(&audio.wake);
  pthread_mutex_unlock(&audio.lock);
  wait_parked(&audio);
  assert(writes == 2 && voice.part == voice.part_count);
  audio.closing = 1;
  pthread_cond_signal(&audio.wake);
  pthread_mutex_unlock(&audio.lock);
  assert(pthread_join(worker, NULL) == 0);
  sem_destroy(&parked);
  pthread_cond_destroy(&audio.wake);
  pthread_mutex_destroy(&audio.lock);
}

static double elapsed_ms(struct timespec start, struct timespec end) {
  return (end.tv_sec - start.tv_sec) * 1000.0 +
         (end.tv_nsec - start.tv_nsec) / 1000000.0;
}

#ifdef AUDIO_BENCHMARK
static void measure_mixer(const char *scenario) {
  float samples[] = {0.25f, -0.5f};
  Sound sound = {.pcm = {.samples = samples, .frames = 1}};
  Part part = {.sound = &sound, .frames = 1};
  Voice voice = {.queue = 1,
                 .parts = &part,
                 .part_count = 1,
                 .loop = 1,
                 .rate = 1,
                 .volume = 1,
                 .left_gain = 1,
                 .right_gain = 1,
                 .filter_volume = 1,
                 .max_volume = 4};
  if (!strcmp(scenario, "paused")) {
    voice.paused = 1;
  }
  if (!strcmp(scenario, "drained")) {
    voice.part_count = 0;
  }
  Audio audio = {.voices = &voice, .master_volume = 1};
  pthread_mutex_init(&audio.lock, NULL);
  pthread_cond_init(&audio.wake, NULL);
  measuring = 1;
  writes = nonzero = parks = returns = 0;
  /* Hold the runtime lock until the worker's CPU clock has been sampled. */
  pthread_mutex_lock(&audio.lock);
  pthread_t worker;
  assert(pthread_create(&worker, NULL, mixer, &audio) == 0);
  clockid_t cpu_clock;
  assert(pthread_getcpuclockid(worker, &cpu_clock) == 0);
  struct timespec cpu_before, cpu_after, wall_before, wall_after;
  clock_gettime(cpu_clock, &cpu_before);
  clock_gettime(CLOCK_MONOTONIC, &wall_before);
  next_write = wall_before;
  struct timespec until = wall_before;
  until.tv_nsec += 500000000;
  if (until.tv_nsec >= 1000000000) {
    until.tv_sec++;
    until.tv_nsec -= 1000000000;
  }
  pthread_mutex_unlock(&audio.lock);
  while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == EINTR) {
  }
  clock_gettime(cpu_clock, &cpu_after);
  clock_gettime(CLOCK_MONOTONIC, &wall_after);
  int blocks = __atomic_load_n(&writes, __ATOMIC_SEQ_CST);
  int audible = __atomic_load_n(&nonzero, __ATOMIC_SEQ_CST);
  int waits_count = __atomic_load_n(&parks, __ATOMIC_SEQ_CST);
  int wakes = __atomic_load_n(&returns, __ATOMIC_SEQ_CST);
  pthread_mutex_lock(&audio.lock);
  audio.closing = 1;
  pthread_cond_signal(&audio.wake);
  pthread_mutex_unlock(&audio.lock);
  assert(pthread_join(worker, NULL) == 0);
  pthread_cond_destroy(&audio.wake);
  pthread_mutex_destroy(&audio.lock);
  measuring = 0;
#ifdef AUDIO_BASELINE
  const char *version = "baseline";
#else
  const char *version = "fixed";
  if (strcmp(scenario, "active")) {
    assert(blocks == 0 && waits_count == 1 && wakes == 0);
  }
#endif
  if (!strcmp(scenario, "active")) {
    assert(blocks >= 40 && audible == blocks);
  }
  printf("{\"component\":\"mixer\",\"version\":\"%s\",\"scenario\":\"%s\","
         "\"wall_ms\":%.6f,\"thread_cpu_ms\":%.6f,\"blocks\":%d,\"nonzero_blocks\":%d,"
         "\"condition_waits\":%d,\"condition_returns\":%d,\"paced_sink_wakeups\":%d}\n",
         version, scenario, elapsed_ms(wall_before, wall_after),
         elapsed_ms(cpu_before, cpu_after), blocks, audible, waits_count, wakes,
         blocks);
}
#endif

static Voice *pcm_voice(int id, Sound *sound, int queue, int loop) {
  Voice *voice = calloc(1, sizeof *voice);
  assert(voice);
  *voice = (Voice){.id = id,
                   .queue = queue,
                   .loop = loop,
                   .part_count = 1,
                   .rate = 1,
                   .volume = 1,
                   .left_gain = 1,
                   .right_gain = 1,
                   .filter_volume = 1,
                   .max_volume = 4};
  voice->parts = malloc(sizeof *voice->parts);
  assert(voice->parts);
  *voice->parts = (Part){.sound = sound, .frames = 1};
  sound->users++;
  return voice;
}

static void check_queue_retention(void) {
  float cue[] = {0.25f, -0.5f}, music[] = {0.125f, -0.125f};
  Sound queued_sound = {.pcm = {.samples = cue, .frames = 1}};
  Sound music_sound = {.pcm = {.samples = music, .frames = 1}};
  Voice *queue = pcm_voice(42, &queued_sound, 1, 0);
  Voice *loop = pcm_voice(43, &music_sound, 0, 1);
  queue->next = loop;
  Audio audio = {.voices = queue, .master_volume = 1};
  float block[BLOCK_FRAMES * AUDIO_CHANNELS];
  mix_block(&audio, block);
  assert(block[0] == 0.375f && block[1] == -0.625f);
  assert(queue->part == queue->part_count && queue->base == 1);
  mix_block(&audio, block);
  /* Before the fix, this second block frees queue despite simultaneous music. */
  assert(find(&audio, 42) && *find(&audio, 42) == queue);
  assert(queue->position == 0 && queued_sound.users == 1);
  assert(block[0] == music[0] && block[1] == music[1]);
  /* Refill the retained part slot, as queue's prune-and-append path does. */
  queue->part = 0;
  mix_block(&audio, block);
  assert(block[0] == 0.375f && block[1] == -0.625f);
  assert(find(&audio, 42) && queue->base == 2 && queue->position == 0);
  mix_block(&audio, block);
  assert(find(&audio, 42) && queued_sound.users == 1);
  finish(find(&audio, 42));
  assert(!find(&audio, 42) && queued_sound.users == 0 && audio.voices == loop);
  /* Ordinary nonqueue EOF still cleans up, while looping music continues. */
  Voice *oneshot = pcm_voice(44, &queued_sound, 0, 0);
  oneshot->next = audio.voices;
  audio.voices = oneshot;
  mix_block(&audio, block);
  assert(!find(&audio, 44) && queued_sound.users == 0 && audio.voices == loop);
  finish(&audio.voices);
  assert(!audio.voices && music_sound.users == 0);
  puts("PASS queue survives simultaneous music, refills PCM and explicit stop; "
       "nonqueue EOF cleans up");
}

int main(void) {
#ifdef AUDIO_QUEUE_ONLY
  check_queue_retention();
#elif defined(AUDIO_BENCHMARK)
  measure_mixer("paused");
  measure_mixer("drained");
  measure_mixer("active");
#else
#ifndef AUDIO_BASELINE
  Audio audio = {0};
  Voice paused = {.paused = 1, .part_count = 1};
  Voice queued = {.queue = 1, .part_count = 2, .part = 2};
  Voice active = {.part_count = 1};
  assert(!audio_work_pending(&audio));
  audio.voices = &paused;
  paused.next = &queued;
  assert(!audio_work_pending(&audio));
  double position = paused.position;
  paused.paused = 0;
  assert(audio_work_pending(&audio) && paused.position == position);
  paused.paused = 1;
  queued.part_count++;
  assert(audio_work_pending(&audio));
  queued.part_count--;
  queued.next = &active;
  assert(audio_work_pending(&audio));
  queued.next = NULL;
  audio.processing = 1;
  assert(audio_work_pending(&audio));
#endif
  check_mixer_thread();
  check_queue_retention();
  puts("PASS mixer paused/drained/active/processing, worker wait/resume and PCM "
       "integrity");
#endif
}
