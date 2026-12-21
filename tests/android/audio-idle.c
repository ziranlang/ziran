/* Host unit test of the production sink with controlled asynchronous AAudio. */
#include <assert.h>
#include <errno.h>
#ifndef AUDIO_SINK_SOURCE
#define AUDIO_SINK_SOURCE "../../modules/audio/android_sink.c"
#endif
#include AUDIO_SINK_SOURCE

static aaudio_stream_state_t state = AAUDIO_STREAM_STATE_OPEN;
static int starts, waits, fail_start, fail_wait;
static Sink *testing;

static int32_t create_builder(AAudioStreamBuilder **out) {
  *out = (AAudioStreamBuilder *)1;
  return AAUDIO_OK;
}

static void set_integer(AAudioStreamBuilder *builder, int32_t value) {
  (void)builder;
  (void)value;
}

static void set_data(AAudioStreamBuilder *builder, AAudioStream_dataCallback cb,
                     void *data) {
  (void)builder;
  (void)cb;
  (void)data;
}

static void set_error(AAudioStreamBuilder *builder, AAudioStream_errorCallback cb,
                      void *data) {
  (void)builder;
  (void)cb;
  (void)data;
}

static int32_t open_stream(AAudioStreamBuilder *builder, AAudioStream **out) {
  (void)builder;
  *out = (AAudioStream *)1;
  return AAUDIO_OK;
}

static int32_t start_stream(AAudioStream *stream) {
  (void)stream;
  assert(state == AAUDIO_STREAM_STATE_OPEN || state == AAUDIO_STREAM_STATE_STOPPED);
  starts++;
  state = AAUDIO_STREAM_STATE_STARTED;
  return fail_start ? AAUDIO_ERROR_INTERNAL : AAUDIO_OK;
}

static int32_t finish_stream(AAudioStream *stream) {
  (void)stream;
  return AAUDIO_OK;
}

static int32_t delete_builder(AAudioStreamBuilder *builder) {
  (void)builder;
  return AAUDIO_OK;
}

static const char *result_text(int32_t result) {
  (void)result;
  return "test error";
}
#ifndef AUDIO_BASELINE
static aaudio_stream_state_t get_state(AAudioStream *stream) {
  (void)stream;
  return state;
}

static aaudio_result_t wait_state(AAudioStream *stream, aaudio_stream_state_t input,
                                  aaudio_stream_state_t *next, int64_t timeout) {
  (void)stream;
  assert(timeout > 0 && input == state);
  /* Waiting under this mutex would deadlock the callback returning STOP. */
  assert(pthread_mutex_trylock(&testing->lock) == 0);
  pthread_mutex_unlock(&testing->lock);
  waits++;
  if (fail_wait) {
    return AAUDIO_ERROR_TIMEOUT;
  }
  state = state == AAUDIO_STREAM_STATE_STARTING  ? AAUDIO_STREAM_STATE_STARTED
          : state == AAUDIO_STREAM_STATE_STARTED ? AAUDIO_STREAM_STATE_STOPPING
                                                 : AAUDIO_STREAM_STATE_STOPPED;
  *next = state;
  return AAUDIO_OK;
}
#endif

#if !defined(AUDIO_BASELINE) && !defined(AUDIO_BENCHMARK)
static size_t received;

static void *stream_driver(void *unused) {
  (void)unused;
  float output[480 * AUDIO_CHANNELS];
  for (int turn = 0; turn < 5000; turn++) {
    int result = drain(NULL, testing, output, 480);
    for (size_t i = 0; i < sizeof output / sizeof *output; i++) {
      if (output[i] != 0) {
        assert(output[i] == (received % 2 ? -0.5f : 0.25f));
        received++;
      }
    }
    if (result == AAUDIO_CALLBACK_RESULT_STOP) {
      return NULL;
    }
    struct timespec pacing = {.tv_nsec = 100000};
    nanosleep(&pacing, NULL);
  }
  assert(!"stream driver exceeded its bounded callback budget");
  return NULL;
}

static void check_threaded_stream(void) {
  state = AAUDIO_STREAM_STATE_OPEN;
  fail_start = fail_wait = 0;
  const char *problem;
  assert(sink_open(&testing, &problem));
  float block[480 * AUDIO_CHANNELS];
  for (size_t i = 0; i < sizeof block / sizeof *block; i++) {
    block[i] = i % 2 ? -0.5f : 0.25f;
  }
  assert(sink_write(testing, block, 480 * AUDIO_CHANNELS));
  pthread_t driver;
  assert(pthread_create(&driver, NULL, stream_driver, NULL) == 0);
  /* More than four ring capacities exercises real blocking and wraparound. */
  for (int i = 1; i < 40; i++) {
    assert(sink_write(testing, block, 480 * AUDIO_CHANNELS));
  }
  sink_idle(testing);
  assert(pthread_join(driver, NULL) == 0);
  assert(received == 40 * 480 * AUDIO_CHANNELS);
  assert(testing->queued == 0 && !sink_broken(testing));
  sink_close(testing);
}
#endif

#ifdef AUDIO_BENCHMARK
static void measure_callbacks(int played) {
  state = AAUDIO_STREAM_STATE_OPEN;
  const char *problem;
  assert(sink_open(&testing, &problem));
  float block[480 * AUDIO_CHANNELS], output[480 * AUDIO_CHANNELS];
  for (size_t i = 0; i < sizeof block / sizeof *block; i++) {
    block[i] = i % 2 ? -0.5f : 0.25f;
  }
  if (played) {
    assert(sink_write(testing, block, 480 * AUDIO_CHANNELS));
#ifndef AUDIO_BASELINE
    sink_idle(testing);
#endif
  }
  int callbacks = 0, sample_buffers = 0;
  double cpu_ms = 0;
  struct timespec deadline, wall_before, wall_after;
  clock_gettime(CLOCK_MONOTONIC, &wall_before);
  deadline = wall_before;
  /* Controlled driver model: 50 opportunities at 10 ms, not Android metrics. */
  for (int i = 0; i < 50; i++) {
    if (state == AAUDIO_STREAM_STATE_STARTED) {
      struct timespec before, after;
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &before);
      int result = drain(NULL, testing, output, 480);
      clock_gettime(CLOCK_THREAD_CPUTIME_ID, &after);
      cpu_ms += (after.tv_sec - before.tv_sec) * 1000.0 +
                (after.tv_nsec - before.tv_nsec) / 1000000.0;
      callbacks++;
      if (output[0] != 0) {
        assert(memcmp(block, output, sizeof block) == 0);
        sample_buffers++;
      }
      if (result == AAUDIO_CALLBACK_RESULT_STOP) {
        state = AAUDIO_STREAM_STATE_STOPPED;
      }
    }
    deadline.tv_nsec += 10000000;
    if (deadline.tv_nsec >= 1000000000) {
      deadline.tv_sec++;
      deadline.tv_nsec -= 1000000000;
    }
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL) == EINTR) {
    }
  }
  clock_gettime(CLOCK_MONOTONIC, &wall_after);
#ifdef AUDIO_BASELINE
  const char *version = "baseline";
  assert(callbacks == 50);
#else
  const char *version = "fixed";
  assert(callbacks == (played ? 2 : 0));
#endif
  assert(sample_buffers == played);
  printf("{\"component\":\"controlled_aaudio\",\"version\":\"%s\",\"scenario\":\"%s\","
         "\"wall_ms\":%.6f,\"callback_cpu_ms\":%.6f,\"callback_opportunities\":50,"
         "\"callbacks\":%d,\"sample_buffers\":%d}\n",
         version, played ? "post_play_idle" : "opened_idle",
         (wall_after.tv_sec - wall_before.tv_sec) * 1000.0 +
             (wall_after.tv_nsec - wall_before.tv_nsec) / 1000000.0,
         cpu_ms, callbacks, sample_buffers);
  sink_close(testing);
}
#endif

int main(void) {
  aaudio.library = (void *)1;
  aaudio.create = create_builder;
  aaudio.rate = aaudio.channels = aaudio.format = aaudio.performance = set_integer;
  aaudio.data = set_data;
  aaudio.error = set_error;
  aaudio.open = open_stream;
  aaudio.start = start_stream;
  aaudio.stop = aaudio.close = finish_stream;
  aaudio.delete_builder = delete_builder;
  aaudio.text = result_text;
#ifndef AUDIO_BASELINE
  aaudio.state = get_state;
  aaudio.wait = wait_state;
#endif
#ifdef AUDIO_BENCHMARK
  measure_callbacks(0);
  measure_callbacks(1);
  return 0;
#endif
  const char *problem;
  assert(sink_open(&testing, &problem));
  assert(starts == 0); /* Pre-fix failure: opening alone starts callbacks. */
#ifndef AUDIO_BASELINE
  float block[] = {0.25f, -0.5f, 0.75f, -1.0f}, output[4];
  assert(sink_write(testing, block, 4) && starts == 1);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
  assert(memcmp(block, output, sizeof block) == 0);
  /* Starvation during requested playback keeps callbacks alive. */
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
  for (int i = 0; i < 4; i++) {
    assert(output[i] == 0);
  }
  assert(sink_write(testing, block, 4));
  sink_idle(testing);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
  assert(memcmp(block, output, sizeof block) == 0);
  /* Resume before STOP cancels idle without a redundant start. */
  assert(sink_write(testing, block, 4) && starts == 1);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
  sink_idle(testing);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_STOP);
  /* The callback chose STOP; Android still reports STARTED. */
  assert(sink_write(testing, block, 4) && starts == 2 && waits == 2);
  assert(testing->queued == 4);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
  assert(memcmp(block, output, sizeof block) == 0);
  for (int i = 0; i < 100; i++) {
    sink_idle(testing);
    assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_STOP);
    state = i % 2 ? AAUDIO_STREAM_STATE_STOPPING : AAUDIO_STREAM_STATE_STOPPED;
    assert(sink_write(testing, block, 4));
    assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_CONTINUE);
    assert(memcmp(block, output, sizeof block) == 0);
  }
  sink_idle(testing);
  assert(drain(NULL, testing, output, 2) == AAUDIO_CALLBACK_RESULT_STOP);
  fail_wait = 1;
  assert(!sink_write(testing, block, 4) && sink_broken(testing));
  sink_close(testing);
  fail_wait = 0;
  state = AAUDIO_STREAM_STATE_OPEN;
  assert(sink_open(&testing, &problem));
  fail_start = 1;
  assert(!sink_write(testing, block, 4) && sink_broken(testing));
#endif
  sink_close(testing);
#if !defined(AUDIO_BASELINE) && !defined(AUDIO_BENCHMARK)
  check_threaded_stream();
#endif
  puts("PASS Android audio idle, drain, restart race and errors");
}
