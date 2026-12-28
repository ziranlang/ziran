/* Exercise the actual linear memory implementation, including collision chains
   that cross the end of its open-addressed reference table. */
#include "../../src/zx/memory.h"
#include <assert.h>
#include <time.h>

static ZxValue number(double n) {
  return (ZxValue){ZX_NUMBER, .number = n};
}

static void collisions(void) {
  ZxMemory m = {0};
  uint32_t base = zx_memory_alloc(&m, 1024);
  uint32_t first = base;
  while (((first * UINT32_C(2654435761)) & 63) != 63) {
    first++;
  }
  for (unsigned i = 0; i < 10; i++) {
    zx_memory_store_value(&m, first + i * 64, number(i + 1));
  }
  zx_memory_drop_refs(&m, first, first + 4);
  zx_memory_drop_refs(&m, first + 256, first + 260);
  assert(m.ref_count == 8);
  for (unsigned i = 0; i < 10; i++) {
    assert(zx_memory_load_value(&m, first + i * 64).number ==
           (i == 0 || i == 4 ? 0 : i + 1));
  }
  zx_memory_free(&m, base);
  assert(!m.ref_count);
  zx_memory_dispose(&m);
}

static void allocation_sizes(void) {
  ZxMemory m = {0};
  uint32_t empty = zx_memory_alloc(&m, 0);
  assert(empty && zx_memory_word(&m, empty - 4) == 0);
  uint32_t a = zx_memory_zeroed(&m, 7, 11);
  uint32_t b = zx_memory_alloc(&m, 82);
  assert(a && b && zx_memory_word(&m, a - 4) == 77);
  assert(zx_memory_resize(&m, a, 100) == a);
  assert(zx_memory_word(&m, a - 4) == 100);
  assert(zx_memory_resize(&m, a, 9) == a);
  assert(!zx_memory_resize(&m, a, UINT32_MAX));
  assert(zx_memory_word(&m, a - 4) == 9);
  uint32_t moved = zx_memory_resize(&m, a, 129);
  assert(moved && moved != a && zx_memory_word(&m, moved - 4) == 129);
  assert(zx_memory_alloc(&m, 95) == a);
  assert(zx_memory_word(&m, a - 4) == 95 && zx_memory_word(&m, b - 4) == 82);
  zx_memory_dispose(&m);
}

static void reuse(void) {
  ZxMemory m = {0};
  uint32_t keep = zx_memory_alloc(&m, 65536);
  for (unsigned i = 0; i < 8192; i++) {
    zx_memory_store_value(&m, keep + i * 8, number(i + 1));
  }
  clock_t started = clock();
  for (unsigned i = 0; i < 10000; i++) {
    uint32_t a = zx_memory_alloc(&m, 32);
    zx_memory_store_value(&m, a, number(1));
    zx_memory_store_value(&m, a + 8, number(2));
    zx_memory_free(&m, a);
    assert(m.ref_count == 8192);
  }
  printf("10000 small frees with 8192 live references: %.3f ms\n",
         (clock() - started) * 1000.0 / CLOCKS_PER_SEC);
  for (unsigned i = 0; i < 8192; i++) {
    assert(zx_memory_load_value(&m, keep + i * 8).number == i + 1);
  }
  zx_memory_free(&m, keep);
  assert(!m.ref_count);
  zx_memory_dispose(&m);
}

/* End-of-memory ranges, unaligned stores and overlapping copies follow the
   same marker and memmove semantics as anywhere else, and no read may cross
   the end of the linear memory array. Stale source entries from copies live
   until the collector runs, so mark() separates live from stale. */
static void noop_mark(ZxValue value) {
  (void)value;
}

static void boundary(void) {
  ZxMemory m = {0};
  uint32_t block = zx_memory_alloc(&m, 64);
  /* Unaligned stores and an overlapping copy. */
  zx_memory_store_value(&m, block + 3, number(41));
  zx_memory_store_value(&m, block + 61, number(42));
  zx_memory_copy(&m, block + 2, block, 16);
  assert(zx_memory_load_value(&m, block + 5).number == 41);
  assert(zx_memory_load_value(&m, block + 61).number == 42);
  assert(m.ref_count == 3);
  zx_memory_mark(&m, noop_mark);
  assert(m.ref_count == 2);
  zx_memory_drop_refs(&m, block, block + 64);
  assert(!m.ref_count);
  /* Drop a range that ends exactly at the end of linear memory. */
  uint32_t last = m.size - 4096;
  zx_memory_store_value(&m, last, number(43));
  assert(zx_memory_load_value(&m, last).number == 43);
  zx_memory_drop_refs(&m, last, m.size);
  assert(!m.ref_count);
  /* The same for a copy whose range ends at the end of linear memory. */
  zx_memory_store_value(&m, last, number(44));
  assert(m.ref_count == 1);
  zx_memory_copy(&m, block, last, 4096);
  assert(zx_memory_load_value(&m, block).number == 44);
  assert(m.ref_count == 2);
  zx_memory_mark(&m, noop_mark);
  /* memmove leaves the source bytes, so both markers stay live. */
  assert(m.ref_count == 2);
  zx_memory_drop_refs(&m, block, block + 64);
  assert(m.ref_count == 1);
  zx_memory_drop_refs(&m, last, m.size);
  assert(!m.ref_count);
  zx_memory_dispose(&m);
}

/* A request that cannot fit fails and leaves the memory as it was. */
static void limits(void) {
  ZxMemory m = {0};
  uint32_t block = zx_memory_alloc(&m, 64);
  assert(block);
  zx_memory_store_value(&m, block, number(45));
  uint32_t size = m.size, top = m.top;
  assert(!zx_memory_alloc(&m, UINT32_MAX));
  assert(!zx_memory_resize(&m, block, UINT32_MAX));
  assert(!zx_memory_grow(&m, ZX_MEMORY_LIMIT + 1));
  assert(m.size == size && m.top == top);
  assert(zx_memory_load_value(&m, block).number == 45);
  /* Everything up to the end is addressable and an empty range is too. */
  zx_memory_check(&m, m.size - 1, 1);
  zx_memory_check(&m, 0, m.size);
  zx_memory_dispose(&m);
}

int main(void) {
  collisions();
  limits();
  boundary();
  allocation_sizes();
  reuse();
  return 0;
}
