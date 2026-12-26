#ifndef ZIRAN_ANDROID_INPUT_TIMING_H
#define ZIRAN_ANDROID_INPUT_TIMING_H

/* Diagnostic only. Normal builds contain no clocks, logging or identity work. */
#ifndef ZIRAN_ANDROID_INPUT_TIMING
#define ZIRAN_ANDROID_INPUT_TIMING 0
#endif

#if ZIRAN_ANDROID_INPUT_TIMING
#include <android/log.h>
#include <inttypes.h>
#include <stdint.h>
#include <time.h>

/* Owned by the checked runtime thread. A captured frame gets a fresh ID even
 * when two captures read the same published scene. GPU queue IDs travel beside
 * their immutable GpuScene, under the existing queue lock. */
typedef struct {
  uint64_t event, event_ms, received_ms, before, after, dispatch_start, cpu_start;
  uint64_t published_event, published_ns, next_frame;
} AndroidInputTiming;

static inline uint64_t android_input_now(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

/* Keep the CPU interval inside the elapsed interval. The two clocks have
 * different origins, so only a duration leaves the runtime thread. */
static inline uint64_t android_input_cpu(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) != 0) {
    return UINT64_MAX;
  }
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static inline void android_input_begin(AndroidInputTiming *timing, uint64_t event,
                                       uint64_t event_ms, uint64_t received_ms,
                                       uint64_t before, uint64_t after) {
  timing->event = event;
  timing->event_ms = event_ms;
  timing->received_ms = received_ms;
  timing->before = before;
  timing->after = after;
  timing->dispatch_start = android_input_now();
  timing->cpu_start = android_input_cpu();
}

static inline void android_input_end(AndroidInputTiming *timing) {
  uint64_t cpu = android_input_cpu();
  uint64_t end = android_input_now();
  uint64_t event = timing->event;
  timing->event = 0;
  /* Log after the dispatch interval; record no coordinates, text or app data. */
  __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                      "ZX_INPUT\t1\tinput\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64
                      "\t%" PRIu64 "\t%" PRIu64,
                      event, timing->event_ms, timing->received_ms, timing->before,
                      timing->after);
  __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                      "ZX_INPUT\t1\tdispatch\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64,
                      event, timing->dispatch_start, end);
  if (cpu != UINT64_MAX && cpu >= timing->cpu_start) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                        "ZX_INPUT\t1\tcpu\t%" PRIu64 "\t%" PRIu64, event,
                        cpu - timing->cpu_start);
  }
}

static inline void android_input_publish(AndroidInputTiming *timing) {
  timing->published_event = timing->event;
  timing->published_ns = timing->event ? android_input_now() : 0;
}

static inline uint64_t android_input_capture(AndroidInputTiming *timing) {
  if (!timing->published_event) {
    return 0;
  }
  uint64_t frame = ++timing->next_frame;
  __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                      "ZX_INPUT\t1\tscene\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64, frame,
                      timing->published_event, timing->published_ns);
  return frame;
}

static inline void android_input_submit(uint64_t frame, uint64_t stamp) {
  if (frame) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                        "ZX_INPUT\t1\tsubmit\t%" PRIu64 "\t%" PRIu64, frame, stamp);
  }
}

static inline void android_input_drop(uint64_t frame, uint64_t stamp) {
  if (frame) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                        "ZX_INPUT\t1\tdrop\t%" PRIu64 "\t%" PRIu64, frame, stamp);
  }
}

static inline void android_input_swap(uint64_t frame, uint64_t start, uint64_t end,
                                      int status) {
  if (frame) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_INPUT",
                        "ZX_INPUT\t1\tswap\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%d",
                        frame, start, end, status);
  }
}

#else
#define android_input_begin(...) ((void)0)
#define android_input_end(...) ((void)0)
#define android_input_publish(...) ((void)0)
#define android_input_capture(...) 0
#define android_input_submit(...) ((void)0)
#define android_input_drop(...) ((void)0)
#define android_input_swap(...) ((void)0)
#endif
#endif
