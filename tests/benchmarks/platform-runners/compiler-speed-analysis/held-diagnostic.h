/* Benchmark-only aggregate counters. One row per node kind, reused each round. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef struct {
  uint64_t visits, actions, eligible, mutated, type, loose, nullable, symbol, result,
      member, signature, parameter, requests;
} HeldCounts;

typedef struct {
  HeldCounts rows[N_TYPE_NAME], *row;
  unsigned eligible, mutated;
  size_t block_bytes, result_bytes, slots, padding;
  uint64_t start;
} HeldMeter;

_Static_assert(N_RETURN == 9 && N_NAME == 21, "review diagnostic slot accounting");

static uint64_t held_cpu(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t)) {
    abort();
  }
  return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static void held_begin(HeldMeter *meter) {
  memset(meter->rows, 0, sizeof meter->rows);
  meter->start = held_cpu();
}

static void held_finish(HeldMeter *meter, int round, int changed) {
  uint64_t elapsed = held_cpu() - meter->start;
  fprintf(stderr,
          "HELD_ROUND {\"round\":%d,\"changed\":%d,\"cpu_ns\":%" PRIu64
          ",\"kinds\":%d,\"meter_bytes\":%zu,\"block_bytes\":%zu,\"result_bytes\":%zu,"
          "\"slots\":%zu,\"padding\":%zu,\"rows\":[",
          round, changed, elapsed, N_TYPE_NAME, sizeof *meter, meter->block_bytes,
          meter->result_bytes, meter->slots, meter->padding);
  int comma = 0;
  for (int i = 0; i < N_TYPE_NAME; i++) {
    HeldCounts *r = &meter->rows[i];
    if (r->visits) {
      fprintf(stderr,
              "%s[%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
              ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
              ",%" PRIu64 ",%" PRIu64 "]",
              comma ? "," : "", i, r->visits, r->actions, r->eligible, r->mutated,
              r->type, r->loose, r->nullable, r->symbol, r->result, r->member,
              r->signature, r->parameter, r->requests);
      comma = 1;
    }
  }
  fputs("]}\n", stderr);
}

#define HELD_EVENT(field)                                                              \
  do {                                                                                 \
    h->meter.row->field++;                                                             \
    h->meter.mutated = 1;                                                              \
  } while (0)
