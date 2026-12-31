#ifndef ZIRAN_ZX_WASM_MODULE_H
#define ZIRAN_ZX_WASM_MODULE_H
/* Bytes, signatures and imports of the module being written. */
#include "forms.h"
#include "engine.h"
#include "translate.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  unsigned char *data;
  size_t used, size;
  int failed;
} Bytes;

static void put(Bytes *b, const void *from, size_t n) {
  if (b->failed || !n) {
    return;
  }
  if (n > UINT32_MAX - b->used) {
    b->failed = 1;
    return;
  }
  if (b->used + n > b->size) {
    size_t size = b->size ? b->size : 256;
    while (size < b->used + n) {
      size = size > UINT32_MAX / 2 ? UINT32_MAX : size * 2;
    }
    unsigned char *data = realloc(b->data, size);
    if (!data) {
      b->failed = 1;
      return;
    }
    b->data = data;
    b->size = size;
  }
  memcpy(b->data + b->used, from, n);
  b->used += n;
}

static void byte(Bytes *b, unsigned value) {
  unsigned char c = (unsigned char)value;
  put(b, &c, 1);
}

static void u32(Bytes *b, uint32_t value) {
  do {
    byte(b, (value & 127) | (value > 127 ? 128 : 0));
    value >>= 7;
  } while (value);
}

static void s64(Bytes *b, int64_t value) {
  for (;;) {
    unsigned low = (unsigned)(value & 127);
    /* Shift the sign in without relying on a signed right shift. */
    value = value < 0 ? ~(~value >> 7) : value >> 7;
    int last = (value == 0 && !(low & 64)) || (value == -1 && (low & 64));
    byte(b, last ? low : low | 128);
    if (last) {
      return;
    }
  }
}

/* A signature is its parameter count, parameters and result. */
typedef struct {
  unsigned char count, types[70], result;
} Signature;

/* Imports are numbered from zero, functions of the module above this bit. */
enum { LOCAL_FUNCTION = 1 << 30 };

/* Asyncify's globals: 0 while running, 1 while the stack unwinds, 2 while it
   is built again. */
enum { STATE, STATE_DATA };

typedef struct {
  size_t at;
  uint32_t function;
} Fixup;

typedef struct {
  Bytes code;
  Fixup *fixups;
  uint32_t fixup_count, fixup_size, signature, linked_size;
} Body;

typedef struct {
  ZxRuntime *r;
  Signature *signatures;
  uint32_t signature_count, signature_size;

  struct {
    uint32_t pointer, signature;
  } *imports;

  uint32_t import_count, import_size;
  int linear_memory;
#ifdef ZX_WASM_TYPED_MODULE
  uint32_t *roots, root_count;
#endif
  /* Typed functions of this module, in the order of their bodies. */
  uint32_t *typed, *typed_index, typed_count, typed_size;
  /* Where each GET and SET with a constant key found its field, see fields.h. */
  uint32_t *places, place_count;
  int failed;
} Module;

static int grow(void **data, uint32_t used, uint32_t *size, size_t item) {
  if (used < *size) {
    return 1;
  }
  uint32_t next = *size ? *size * 2 : 16;
  void *grown = realloc(*data, next * item);
  if (!grown) {
    return 0;
  }
  *data = grown;
  *size = next;
  return 1;
}

static uint32_t signature(Module *m, const Signature *s) {
  for (uint32_t i = 0; i < m->signature_count; i++) {
    const Signature *other = m->signatures + i;
    if (other->count == s->count && other->result == s->result &&
        !memcmp(other->types, s->types, s->count)) {
      return i;
    }
  }
  if (!grow((void **)&m->signatures, m->signature_count, &m->signature_size,
            sizeof *m->signatures)) {
    m->failed = 1;
    return 0;
  }
  m->signatures[m->signature_count] = *s;
  return m->signature_count++;
}

/* TYPES spells the parameters and, after a colon, the result. */
static Signature spelled(const char *types) {
  Signature s = {0};
  s.result = EMPTY;
  int result = 0;
  for (; *types; types++) {
    if (*types == ':') {
      result = 1;
      continue;
    }
    unsigned char type = *types == 'd'   ? F64
                         : *types == 'f' ? F32
                         : *types == 'l' ? I64
                                         : I32;
    if (result) {
      s.result = type;
    } else {
      s.types[s.count++] = type;
    }
  }
  return s;
}

static uint32_t import_type(Module *m, uint32_t pointer, uint32_t type) {
  for (uint32_t i = 0; i < m->import_count; i++) {
    if (m->imports[i].pointer == pointer) {
      if (m->imports[i].signature != type) {
        m->failed = 1;
      }
      return i;
    }
  }
  if (!grow((void **)&m->imports, m->import_count, &m->import_size,
            sizeof *m->imports)) {
    m->failed = 1;
    return 0;
  }
  m->imports[m->import_count].pointer = pointer;
  m->imports[m->import_count].signature = type;
  return m->import_count++;
}

static uint32_t import(Module *m, uint32_t pointer, const char *types) {
  Signature s = spelled(types);
  return import_type(m, pointer, signature(m, &s));
}

#ifdef ZX_WASM_TYPED_MODULE
#define FUNCTION(name) helper_id(#name)
#else
#define FUNCTION(name) ((uint32_t)(uintptr_t)(name))
#endif

#endif
