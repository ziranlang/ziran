/* Checking a function body before its first call must refuse exactly the damaged
 * images that a full check refuses, and no thread may get past a refusal. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

enum { THREADS = 4, ROUNDS = 200 };

typedef struct {
  ZxRuntime *runtime;
  const unsigned char *bytes;
  size_t size;
  uint32_t index;
} Work;

static void load_full(void *state) {
  Work *w = state;
  zx_load(w->runtime, w->bytes, w->size);
}

static void load_resident(void *state) {
  Work *w = state;
  zx_load_resident(w->runtime, w->bytes, w->size, NULL);
}

static void ready(void *state) {
  Work *w = state;
  zx_ready_function(w->runtime, w->index);
}

static int full(const unsigned char *bytes, size_t size) {
  ZxRuntime r = {0};
  Work w = {&r, bytes, size, 0};
  int accepted = zx_protected_image_decode(&r, load_full, &w);
  zx_dispose(&r);
  return accepted;
}

/* 1 accepted, 0 refused while loading, -1 refused by a function's first call. */
static int resident(const unsigned char *bytes, size_t size) {
  ZxRuntime r = {0};
  Work w = {&r, bytes, size, 0};
  int result = zx_protected_image_decode(&r, load_resident, &w);
  for (uint32_t i = 0; result == 1 && i < r.program.function_count; i++) {
    ZxFunction *f = &r.program.functions[i];
    w.index = i;
    if (zx_protected_image_decode(&r, ready, &w)) {
      assert(!f->body && f->code);
      continue;
    }
    /* A refused function stays unchecked, so that every call is refused. */
    assert(f->body && !f->code);
    assert(!zx_protected_image_decode(&r, ready, &w));
    assert(f->body && !f->code);
    result = -1;
  }
  zx_dispose(&r);
  return result;
}

static void damage(unsigned char *bytes, size_t size, size_t begin, size_t end) {
  static const unsigned char flips[] = {1, 0x40, 0x80, 0xff};
  size_t accepted = 0, loading = 0, calling = 0, differ = 0;
  for (size_t at = begin; at < end; at++) {
    for (size_t k = 0; k < sizeof flips; k++) {
      bytes[at] ^= flips[k];
      int whole = full(bytes, size), lazy = resident(bytes, size);
      if (whole != (lazy == 1)) {
        differ++;
        fprintf(stderr, "byte %zu ^ %02x: full check %s, first calls %s\n", at,
                flips[k], whole ? "accepts" : "refuses",
                lazy == 1 ? "accept" : "refuse");
      }
      accepted += lazy == 1;
      loading += lazy == 0;
      calling += lazy == -1;
      bytes[at] ^= flips[k];
    }
  }
  printf("%zu damaged images: %zu refused while loading, %zu at a first call, "
         "%zu accepted by both\n",
         (end - begin) * sizeof flips, loading, calling, accepted);
  assert(!differ);
  if (begin == 0 && end == size) {
    assert(calling);
  }
}

static pthread_barrier_t start;

/* Make every first call, each thread beginning at another function. */
static void *call(void *state) {
  Work w = *(Work *)state;
  ZxProgram *p = &w.runtime->program;
  uint32_t first = w.index;
  size_t refused = 0;
  pthread_barrier_wait(&start);
  for (uint32_t i = 0; i < p->function_count; i++) {
    w.index = (first + i) % p->function_count;
    if (zx_protected_image_decode(w.runtime, ready, &w)) {
      const ZxFunction *f = &p->functions[w.index];
      assert(!__atomic_load_n(&f->body, __ATOMIC_ACQUIRE) && f->code);
    } else {
      refused++;
    }
  }
  return (void *)refused;
}

/* All threads pass or none does, whether or not they call the same function. */
static void threads(const unsigned char *bytes, size_t size, int valid) {
  size_t refused = 0;
  pthread_barrier_init(&start, NULL, THREADS);
  for (int round = 0; round < ROUNDS; round++) {
    ZxRuntime r = {0};
    zx_load_resident(&r, bytes, size, NULL);
    /* Decoding must leave an earlier guest exception intact, even on refusal. */
    r.thrown = zx_number(42);
    pthread_t thread[THREADS];
    Work work[THREADS];
    size_t each[THREADS];
    for (uint32_t t = 0; t < THREADS; t++) {
      work[t] = (Work){&r, bytes, size, round % 2 ? t : 0};
      assert(!pthread_create(&thread[t], NULL, call, &work[t]));
    }
    for (int t = 0; t < THREADS; t++) {
      void *result;
      pthread_join(thread[t], &result);
      each[t] = (size_t)result;
      assert(each[t] == each[0]);
    }
    assert(r.thrown.type == ZX_NUMBER && r.thrown.number == 42);
    refused += each[0];
    zx_dispose(&r);
  }
  assert(valid ? !refused : refused >= ROUNDS);
  printf("%d threads, %d rounds: %zu refused functions\n", THREADS, ROUNDS, refused);
}

int main(int argc, char **argv) {
  assert(argc == 3 || (argc == 5 && !strcmp(argv[1], "damage")));
  FILE *in = fopen(argv[2], "rb");
  assert(in && !fseek(in, 0, SEEK_END));
  size_t size = (size_t)ftell(in);
  assert(!fseek(in, 0, SEEK_SET));
  /* An exact allocation, so that a sanitizer sees any read past the image. */
  unsigned char *bytes = malloc(size);
  assert(bytes && fread(bytes, 1, size, in) == size && !fclose(in));
  if (!strcmp(argv[1], "damage")) {
    assert(full(bytes, size) && resident(bytes, size) == 1);
    size_t begin = argc == 5 ? strtoul(argv[3], NULL, 10) : 0;
    size_t end = argc == 5 ? strtoul(argv[4], NULL, 10) : size;
    assert(begin < end && end <= size);
    damage(bytes, size, begin, end);
  } else {
    threads(bytes, size, !strcmp(argv[1], "threads"));
  }
  free(bytes);
  return 0;
}
