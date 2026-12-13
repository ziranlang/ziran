#ifndef ZIRAN_MODULE_BENCHMARK_SAMPLING_H
#define ZIRAN_MODULE_BENCHMARK_SAMPLING_H

#include <zx.h>

/* The ZX clock counts whole milliseconds. A sample repeats its step until
 * that granularity is a small share of the measured time. Edit workloads end
 * each sample on an odd count so successive samples leave alternating states. */
enum { WARMUP = 3, SAMPLES = 20, SAMPLE_MS = 40 };

#endif
