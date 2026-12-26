/* Diagnostic link-time wrapping only. No pointers or heap contents in reports. */
#include "../../../../src/compiler/core/source.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SLOTS = 8192 };

typedef struct {
  Arena *arena;
  uintptr_t caller;
  uint64_t calls, requested, rounded;
  int state;
} Entry;

typedef struct {
  uintptr_t caller;
  uint64_t calls, requested, rounded;
} Saved;

typedef struct {
  void *next;
  size_t used, capacity;
} Prefix;

static Entry entries[SLOTS];
static Saved largest[SLOTS];
static uint64_t largest_used, largest_capacity, largest_chunks, largest_count;
static uint64_t releases, total_calls;
static int failed;
extern char __executable_start;
void *__real_source_alloc(Arena *, size_t);
void __real_source_free(Arena *);

void *__wrap_source_alloc(Arena *arena, size_t size) {
  uintptr_t caller =
      (uintptr_t)__builtin_return_address(0) - (uintptr_t)&__executable_start;
  void *result = __real_source_alloc(arena, size);
  total_calls++;
  size_t index = ((uintptr_t)arena / 16 + caller * 2654435761u) % SLOTS;
  size_t available = SLOTS;
  for (size_t i = 0; i < SLOTS; i++) {
    size_t slot = (index + i) % SLOTS;
    Entry *entry = entries + slot;
    if (entry->state == 1 && entry->arena == arena && entry->caller == caller) {
      available = slot;
      break;
    }
    if (entry->state != 1 && available == SLOTS) {
      available = slot;
    }
    if (entry->state == 0) {
      break;
    }
  }
  if (available == SLOTS) {
    failed = 1;
    return result;
  }
  Entry *entry = entries + available;
  if (entry->state != 1) {
    *entry = (Entry){.arena = arena, .caller = caller, .state = 1};
  }
  entry->calls++;
  entry->requested += size;
  size_t align = _Alignof(max_align_t);
  entry->rounded += (size + align - 1) & ~(align - 1);
  return result;
}

void __wrap_source_free(Arena *arena) {
  releases++;
  uint64_t used = 0, capacity = 0, chunks = 0;
  void *allocation = arena->allocations;
  while (allocation && chunks < 32768) {
    Prefix prefix;
    memcpy(&prefix, allocation, sizeof prefix);
    if (prefix.used > prefix.capacity || prefix.capacity > (1u << 30)) {
      failed = 1;
      break;
    }
    used += prefix.used;
    capacity += prefix.capacity;
    chunks++;
    allocation = prefix.next;
  }
  if (allocation || used > (1u << 30) || releases > 8192) {
    failed = 1;
  }
  int save = used > largest_used;
  if (save) {
    largest_used = used;
    largest_capacity = capacity;
    largest_chunks = chunks;
    largest_count = 0;
  }
  for (size_t i = 0; i < SLOTS; i++) {
    Entry *entry = entries + i;
    if (entry->state == 1 && entry->arena == arena) {
      if (save) {
        largest[largest_count++] =
            (Saved){entry->caller, entry->calls, entry->requested, entry->rounded};
      }
      entry->state = 2;
    }
  }
  __real_source_free(arena);
}

__attribute__((destructor)) static void report(void) {
  const char *path = getenv("ZIRAN_ALLOCATION_REPORT");
  if (!path) {
    return;
  }
  FILE *out = fopen(path, "wx");
  if (!out) {
    abort();
  }
  fprintf(out,
          "{\"valid\":%s,\"free_calls\":%" PRIu64 ",\"wrapped_calls\":%" PRIu64
          ",\"fixed_meter_bytes\":%zu,"
          "\"largest_used\":%" PRIu64 ",\"largest_capacity\":%" PRIu64
          ",\"largest_chunks\":%" PRIu64 ",\"sizes\":{\"node\":%zu,"
          "\"type\":%zu,\"symbol\":%zu},\"callers\":[",
          failed ? "false" : "true", releases, total_calls,
          sizeof entries + sizeof largest, largest_used, largest_capacity,
          largest_chunks, sizeof(Node), sizeof(Type), sizeof(Symbol));
  for (uint64_t i = 0; i < largest_count; i++) {
    Saved *entry = largest + i;
    fprintf(out, "%s[%" PRIuPTR ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "]", i ? "," : "",
            entry->caller, entry->calls, entry->requested, entry->rounded);
  }
  fputs("]}\n", out);
  if (fclose(out)) {
    abort();
  }
}
