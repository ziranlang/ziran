/* Standalone fixed-point oracle and component timing. The neighboring test
 * supplies the scalar post-liveness classifier and a deterministic generator. */
#define main classifier_test
#include "live-input-differential.c"
#undef main

typedef struct {
  uint32_t *live;
  size_t width;
  uint32_t (*edge)[2];
} Lower;

static void live_edges(const Lower *l, uint32_t last, uint32_t *x, uint32_t *y) {
  *x = l->edge[last][0];
  *y = l->edge[last][1];
}

#define zx_error(message) abort()
#include "liveness-candidate.h"

typedef void Solver(Lower *, uint32_t, const uint32_t *, const uint32_t *);

/* Original reverse sweep. Keep the transfer independent of the candidates. */
static void sweep(Lower *l, uint32_t count, const uint32_t *end,
                  const uint32_t *defined) {
  int changed;
  do {
    changed = 0;
    for (uint32_t b = count; b > 0; b--) {
      const uint32_t *first = l->live + l->edge[end[b]][0] * l->width;
      const uint32_t *second = l->live + l->edge[end[b]][1] * l->width;
      for (size_t w = 0; w < l->width; w++) {
        size_t at = b * l->width + w;
        uint32_t incoming = (first[w] | second[w]) & ~defined[at];
        if (incoming & ~l->live[at]) {
          l->live[at] |= incoming;
          changed = 1;
        }
      }
    }
  } while (changed);
}

/* A changing row can invalidate an already visited predecessor only across
 * a backward edge. Bound another sweep by the highest such predecessor. */
static void bounded(Lower *l, uint32_t count, const uint32_t *end,
                    const uint32_t *defined) {
  uint32_t restart = count;
  while (restart) {
    uint32_t high = 0, low = UINT32_MAX;
    uint32_t b = restart;
    restart = 0;
    for (; b; b--) {
      uint32_t x, y;
      live_edges(l, end[b], &x, &y);
      if (live_merge(l, defined, b, x, y) && b >= low) {
        restart = high;
      }
      if ((x && x < b) || (y && y < b)) {
        if (!high) {
          high = b;
        }
        if (x && x < low) {
          low = x;
        }
        if (y && y < low) {
          low = y;
        }
      }
    }
  }
}

static Solver *solvers[] = {sweep, bounded, live_fixed_point};
static const char *names[] = {"sweep", "bounded", "worklist"};
static volatile uint32_t observed;

static uint64_t cpu_ns(void) {
  struct timespec t;
  assert(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t));
  return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static void exercise(uint32_t n, uint32_t regs, unsigned pattern, unsigned graph,
                     unsigned bits, unsigned iterations) {
  size_t width = (regs + 31) / 32, cells = (n + 1) * width;
  uint32_t(*edges)[2] = calloc(n + 1, sizeof *edges);
  uint32_t *end = calloc(n + 1, sizeof *end);
  uint32_t *data = calloc(4 * (cells + 1) + 6 * (regs + 1), sizeof *data);
  assert(data && edges && end);
  uint32_t *use = data, *defs = use + cells, *expected = defs + cells;
  uint32_t *live = expected + cells, *last = live + cells, *named = last + regs;
  uint32_t *spill = named + regs, *flow = spill + regs, *got = flow + regs,
           *out = got + regs;
  for (uint32_t b = 1; b <= n; b++) {
    end[b] = n + 1 - b;
    uint32_t *edge = edges[end[b]];
    edge[0] = b < n ? b + 1 : 0;
    if (pattern == 0) {
      edge[0] = graph & 3;
      edge[1] = (graph >> 2) & 3;
      graph >>= 4;
    } else if (pattern == 1) {
      edge[0] = random_word() % (n + 1);
      edge[1] = random_word() % (n + 1);
    } else if (pattern == 2) {
      edge[1] = b + 4 <= n && b % 3 == 1 ? b + 4 : 0;
    } else if (pattern == 3) {
      edge[1] = b % 16 == 0 ? b - 13 : 0;
    } else if (pattern == 4) {
      edge[1] = b == n ? 1 : 0;
    } else if (pattern == 5) {
      edge[0] = b > 1 ? b - 1 : 0;
      edge[1] = edge[0];
    } else if (pattern == 6) {
      edge[1] = b == n / 2 && b > 2 ? b - 2 : 0;
    }
    for (size_t w = 0; w < width; w++) {
      size_t at = b * width + w;
      if (!pattern) {
        use[at] = bits & 1;
        defs[at] = (bits >> 1) & 1;
        bits >>= 2;
      } else if (pattern == 1) {
        use[at] = random_word() & random_word();
        defs[at] = random_word() & random_word();
      } else {
        use[at] = w == b % width ? 1u << (b % 32) : 0;
        defs[at] = w == (b + 1) % width ? 1u << ((b + 3) % 32) : 0;
      }
      if (w + 1 == width && regs % 32) {
        use[at] &= (1u << (regs % 32)) - 1;
        defs[at] &= (1u << (regs % 32)) - 1;
      }
    }
  }
  for (uint32_t i = 0; i < regs; i++) {
    for (uint32_t b = 1; b <= n; b++) {
      if (defs[b * width + i / 32] & (1u << (i % 32))) {
        last[i] = b;
      }
    }
    named[i] = i % 7 == 3;
  }
  Lower l = {live, width, edges};
  for (unsigned mode = 0; mode < 3; mode++) {
    memcpy(live, use, cells * sizeof *live);
    solvers[mode](&l, n, end, defs);
    memset(out, 0, regs * sizeof *out);
    for (uint32_t i = 0; i < regs; i++) {
      got[i] = i % 11 == 4 ? UINT32_MAX : i;
    }
    reference(regs, n, width, live, defs, last, named, got, out);
    if (!mode) {
      memcpy(expected, live, cells * sizeof *live);
      memcpy(spill, got, regs * sizeof *got);
      memcpy(flow, out, regs * sizeof *out);
    } else {
      assert(!memcmp(expected, live, cells * sizeof *live));
      assert(!memcmp(spill, got, regs * sizeof *got));
      assert(!memcmp(flow, out, regs * sizeof *out));
    }
  }
  for (unsigned round = 0; iterations && round < 9; round++) {
    for (unsigned order = 0; order < 3; order++) {
      unsigned mode = (round + order) % 3;
      uint64_t start = cpu_ns();
      for (unsigned i = 0; i < iterations; i++) {
        memcpy(live, use, cells * sizeof *live);
        solvers[mode](&l, n, end, defs);
        observed ^= live[(i % n + 1) * width];
      }
      printf("{\"pattern\":%u,\"blocks\":%u,\"regs\":%u,\"round\":%u,\"mode\":\"%s\","
             "\"iterations\":%u,\"cpu_ns\":%llu}\n",
             pattern, n, regs, round, names[mode], iterations,
             (unsigned long long)(cpu_ns() - start));
    }
  }
  free(data);
  free(edges);
  free(end);
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "time")) {
    for (unsigned pattern = 2; pattern <= 6; pattern++) {
      exercise(8, 31, pattern, 0, 0, 10000);
      exercise(64, 129, pattern, 0, 0, 1000);
      exercise(256, 1024, pattern, 0, 0, 50);
    }
    return 0;
  }
  for (unsigned graph = 0; graph < 4096; graph++) {
    for (unsigned bits = 0; bits < 64; bits++) {
      exercise(3, 1, 0, graph, bits, 0);
    }
  }
  for (unsigned i = 0; i < 20000; i++) {
    exercise(random_word() % 80, random_word() % 258, 1 + i % 6, 0, 0, 0);
  }
  puts(
      "PASS 262144 exhaustive and 20000 generated CFGs, all live rows, flow and spill");
  return 0;
}
