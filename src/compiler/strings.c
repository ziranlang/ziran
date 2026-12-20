#include "frontend.h"
#include <stdlib.h>
#include <string.h>

static size_t frontend_string_hash(const uint16_t *units, size_t length) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < length; i++) {
    h = (h ^ units[i]) * 1099511628211ULL;
  }
  return (size_t)h;
}

uint32_t frontend_units(Frontend *f, const uint16_t *units, size_t length) {
  ZxProgram *p = &f->runtime->program;
  struct FrontendStringPool *pool = f->string_pool;
  /* A resident image can already have thousands of entries. A different
     producer can also append a binary chunk or roll back a rejected one.
     Rebuild on a count mismatch before looking up any old position. */
  if (pool->indexed != p->string_count || p->string_count >= pool->capacity / 2) {
    size_t capacity = pool->capacity ? pool->capacity : 256;
    while (p->string_count >= capacity / 2) {
      if (capacity > SIZE_MAX / 2) {
        zx_error("string table size overflow");
      }
      capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof *pool->slots ||
        capacity / 2 > SIZE_MAX / sizeof *p->strings) {
      zx_error("string table size overflow");
    }
    uint32_t *slots = calloc(capacity, sizeof *slots);
    if (!slots) {
      zx_error("out of memory");
    }
    for (uint32_t i = 0; i < p->string_count; i++) {
      ZxHeap *text = p->strings[i].heap;
      size_t at = frontend_string_hash(text->text, text->length) & (capacity - 1);
      while (slots[at]) {
        at = (at + 1) & (capacity - 1);
      }
      slots[at] = i + 1;
    }
    ZxValue *strings = realloc(p->strings, capacity / 2 * sizeof *strings);
    if (!strings) {
      free(slots);
      zx_error("out of memory");
    }
    p->strings = strings;
    free(pool->slots);
    pool->slots = slots;
    pool->capacity = capacity;
    pool->indexed = p->string_count;
  }
  size_t at = frontend_string_hash(units, length) & (pool->capacity - 1);
  while (pool->slots[at]) {
    uint32_t i = pool->slots[at] - 1;
    ZxHeap *text = p->strings[i].heap;
    if (text->length == length &&
        (!length || !memcmp(text->text, units, length * sizeof *units))) {
      return i;
    }
    at = (at + 1) & (pool->capacity - 1);
  }
  if (p->string_count == UINT32_MAX) {
    zx_error("too many strings");
  }
  uint32_t i = p->string_count;
  p->strings[i] = zx_string(f->runtime, units, length);
  p->string_count++;
  pool->indexed = p->string_count;
  pool->slots[at] = i + 1;
  return i;
}

uint32_t frontend_string(Frontend *f, const char *s, size_t length) {
  if (length >= SIZE_MAX / sizeof(uint16_t)) {
    zx_error("source string too large");
  }
  uint16_t *units = malloc((length + 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  size_t n = 0;
  for (size_t i = 0; i < length;) {
    uint32_t code = (unsigned char)s[i++];
    if (code >= 128) {
      unsigned count = (code & 224) == 192   ? 1
                       : (code & 240) == 224 ? 2
                       : (code & 248) == 240 ? 3
                                             : 0;
      code &= count == 1 ? 31 : count == 2 ? 15 : 7;
      if (!count || length - i < count) {
        free(units);
        zx_error("invalid UTF-8 in source");
      }
      for (unsigned j = 0; j < count; j++) {
        unsigned char byte = s[i++];
        if ((byte & 192) != 128) {
          free(units);
          zx_error("invalid UTF-8 in source");
        }
        code = (code << 6) | (byte & 63);
      }
    }
    if (code > 0x10ffff) {
      free(units);
      zx_error("invalid Unicode in source");
    }
    if (code > 0xffff) {
      code -= 0x10000;
      units[n++] = 0xd800 + (code >> 10);
      units[n++] = 0xdc00 + (code & 1023);
    } else {
      units[n++] = code;
    }
  }
  uint32_t index = frontend_units(f, units, n);
  free(units);
  return index;
}

uint32_t frontend_name(Frontend *f, const char *s) {
  return frontend_string(f, s, strlen(s));
}
