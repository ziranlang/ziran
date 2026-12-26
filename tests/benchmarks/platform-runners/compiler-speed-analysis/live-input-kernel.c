/* Component-only experiment; does not measure a source-to-ZX compile. */
#define main differential_main
#include "live-input-differential.c"
#undef main

typedef void (*Classifier)(uint32_t, uint32_t, size_t, const uint32_t *,
                           const uint32_t *, const uint32_t *, const uint32_t *,
                           uint32_t *, uint32_t *);
static Classifier volatile selected;
static volatile uint32_t observed;

static uint64_t cpu_time(void) {
  struct timespec t;
  assert(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t));
  return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static void measure(const char *name, uint32_t registers, uint32_t blocks,
                    unsigned sparse, unsigned iterations, int *comma) {
  size_t width = (registers + 31) / 32, cells = (blocks + 1) * width;
  uint32_t *live = calloc(cells, sizeof *live), *defs = calloc(cells, sizeof *defs);
  uint32_t *last = calloc(registers, sizeof *last);
  uint32_t *named = calloc(registers, sizeof *named);
  uint32_t *spill = calloc(registers, sizeof *spill);
  uint32_t *flow = calloc(registers, sizeof *flow);
  assert(live && defs && last && named && spill && flow);
  for (size_t i = 0; i < cells; ++i) {
    live[i] = random_word();
    defs[i] = random_word();
    for (unsigned j = 0; j < sparse; ++j) {
      live[i] &= random_word();
      defs[i] &= random_word();
    }
  }
  for (uint32_t i = 0; i < registers; ++i) {
    last[i] = random_word() % (blocks + 1);
    named[i] = i % 7 == 0;
  }
  for (unsigned pair = 0; pair < 16; ++pair) {
    for (unsigned order = 0; order < 2; ++order) {
      unsigned optimized = order ^ (pair & 1);
      selected = optimized ? classify_inputs : reference;
      uint64_t start = cpu_time();
      for (unsigned iteration = 0; iteration < iterations; ++iteration) {
        memset(flow, 0, registers * sizeof *flow);
        for (uint32_t i = 0; i < registers; ++i) {
          spill[i] = i % 5 ? 0 : UINT32_MAX;
        }
        selected(registers, blocks, width, live, defs, last, named, spill, flow);
      }
      uint64_t elapsed = cpu_time() - start;
      for (uint32_t i = 0; i < registers; ++i) {
        observed ^= spill[i] ^ flow[i];
      }
      printf("%s{\"case\":\"%s\",\"registers\":%u,\"blocks\":%u,"
             "\"pair\":%u,\"optimized\":%u,\"iterations\":%u,\"cpu_ns\":%llu}",
             *comma ? ",\n" : "", name, registers, blocks, pair, optimized, iterations,
             (unsigned long long)elapsed);
      *comma = 1;
    }
  }
  free(live);
  free(defs);
  free(last);
  free(named);
  free(spill);
  free(flow);
}

int main(void) {
  int comma = 0;
  puts("[");
  measure("tiny", 32, 4, 1, 2000, &comma);
  measure("dense", 1024, 512, 0, 20, &comma);
  measure("sparse", 8192, 4096, 7, 2, &comma);
  puts("\n]");
  return 0;
}
