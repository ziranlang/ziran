/* Emit WebAssembly from completed bodies and symbolic calls. The result
 * depends on import order and types, never on the current engine addresses. */
#ifndef ZIRAN_ZX_WASM_WRITER_H
#define ZIRAN_ZX_WASM_WRITER_H
#include "module.h"
#include <stdio.h>

static void section(Bytes *out, unsigned id, Bytes *content) {
  byte(out, id);
  u32(out, (uint32_t)content->used);
  put(out, content->data, content->used);
  out->failed |= content->failed;
  free(content->data);
  *content = (Bytes){0};
}

static void name(Bytes *b, const char *text) {
  u32(b, (uint32_t)strlen(text));
  put(b, text, strlen(text));
}

static uint32_t u32_size(uint32_t value) {
  uint32_t size = 1;
  while (value >= 128) {
    value >>= 7;
    size++;
  }
  return size;
}

static uint32_t linked_target(const Fixup *f, uint32_t base) {
  return f->function < LOCAL_FUNCTION ? f->function
                                      : base + (f->function - LOCAL_FUNCTION);
}

static void assemble(Module *m, Body *bodies, uint32_t body_count, uint32_t requests,
                     uint32_t first, Bytes *out) {
  if (m->failed || requests > body_count || first > UINT32_MAX - requests ||
      m->import_count >= LOCAL_FUNCTION || body_count > UINT32_MAX - m->import_count) {
    out->failed = 1;
    return;
  }
  uint32_t base = m->import_count + requests;
  uint64_t code_size = u32_size(body_count);
  /* Calls leave a gap after the opcode. Check all gaps and targets before
     emitting any bytes, including references to later typed functions. */
  for (uint32_t i = 0; i < body_count; i++) {
    Body *body = bodies + i;
    if (body->signature >= m->signature_count || body->code.failed ||
        !body->code.used || body->code.used > UINT32_MAX - code_size ||
        (body->fixup_count && !body->fixups)) {
      out->failed = 1;
      return;
    }
    uint64_t size = body->code.used;
    size_t previous = 0;
    for (uint32_t k = 0; k < body->fixup_count; k++) {
      const Fixup *f = body->fixups + k;
      if (f->at <= previous || f->at >= body->code.used ||
          body->code.data[f->at - 1] != 0x10 ||
          (f->function < LOCAL_FUNCTION
               ? f->function >= m->import_count
               : f->function - LOCAL_FUNCTION >= body_count - requests)) {
        out->failed = 1;
        return;
      }
      size += u32_size(linked_target(f, base));
      previous = f->at;
    }
    code_size += size + u32_size((uint32_t)size);
    if (code_size > UINT32_MAX) {
      out->failed = 1;
      return;
    }
    body->linked_size = (uint32_t)size;
  }
  static const unsigned char header[] = {0, 'a', 's', 'm', 1, 0, 0, 0};
  Bytes b = {0};
  put(out, header, sizeof header);
  u32(&b, m->signature_count);
  for (uint32_t i = 0; i < m->signature_count; i++) {
    const Signature *s = m->signatures + i;
    byte(&b, 0x60);
    u32(&b, s->count);
    put(&b, s->types, s->count);
    byte(&b, s->result != EMPTY);
    if (s->result != EMPTY) {
      byte(&b, s->result);
    }
  }
  section(out, 1, &b);
#ifdef ZX_WASM_TYPED_MODULE
  u32(&b, m->import_count + m->linear_memory);
  if (m->linear_memory) {
    name(&b, "zx.typed.v1");
    name(&b, "memory");
    byte(&b, 2);
    byte(&b, 0);
    u32(&b, 0);
  }
  for (uint32_t i = 0; i < m->import_count; i++) {
    name(&b, "zx.typed.v1");
    name(&b, helpers[m->imports[i].pointer]);
    byte(&b, 0);
    u32(&b, m->imports[i].signature);
  }
#else
  u32(&b, m->import_count + 2 + (ZX_WASM_SUSPENDS ? 2 : 0));
  if (ZX_WASM_SUSPENDS) {
    for (uint32_t i = STATE; i <= STATE_DATA; i++) {
      name(&b, "a");
      name(&b, i == STATE ? "s" : "d");
      byte(&b, 3);
      byte(&b, I32);
      byte(&b, 1);
    }
  }
  name(&b, "e");
  name(&b, "m");
  byte(&b, 2);
  byte(&b, 0);
  u32(&b, 1);
  name(&b, "e");
  name(&b, "t");
  byte(&b, 1);
  byte(&b, 0x70);
  byte(&b, 0);
  u32(&b, 0);
  for (uint32_t i = 0; i < m->import_count; i++) {
    char text[12];
    snprintf(text, sizeof text, "%u", (unsigned)i);
    name(&b, "f");
    name(&b, text);
    byte(&b, 0);
    u32(&b, m->imports[i].signature);
  }
#endif
  section(out, 2, &b);
  u32(&b, body_count);
  for (uint32_t i = 0; i < body_count; i++) {
    u32(&b, bodies[i].signature);
  }
  section(out, 3, &b);
#ifdef ZX_WASM_TYPED_MODULE
  u32(&b, m->root_count);
  for (uint32_t i = 0; i < m->root_count; i++) {
    char entry[16] = "run";
    if (i) {
      snprintf(entry, sizeof entry, "run%u", (unsigned)i);
    }
    name(&b, entry);
    byte(&b, 0);
    u32(&b, m->import_count + m->roots[i]);
  }
  section(out, 7, &b);
#else
  /* The bodies for the engine come first and fill the table. */
  u32(&b, 1);
  byte(&b, 0);
  byte(&b, 0x41);
  s64(&b, (int32_t)first);
  byte(&b, 0x0b);
  u32(&b, requests);
  for (uint32_t i = 0; i < requests; i++) {
    u32(&b, m->import_count + i);
  }
  section(out, 9, &b);
#endif
  /* The validation pass measured each relocated body. Emit directly to the
     final module without a temporary buffer per function or code section. */
  byte(out, 10);
  u32(out, (uint32_t)code_size);
  if (out->failed || code_size > UINT32_MAX - out->used) {
    out->failed = 1;
    return;
  }
  size_t end = out->used + (size_t)code_size;
  if (end > out->size) {
    unsigned char *data = realloc(out->data, end);
    if (!data) {
      out->failed = 1;
      return;
    }
    out->data = data;
    out->size = end;
  }
  u32(out, body_count);
  for (uint32_t i = 0; i < body_count; i++) {
    const Body *body = bodies + i;
    u32(out, body->linked_size);
    size_t from = 0;
    for (uint32_t k = 0; k < body->fixup_count; k++) {
      const Fixup *f = body->fixups + k;
      put(out, body->code.data + from, f->at - from);
      from = f->at;
      u32(out, linked_target(f, base));
    }
    put(out, body->code.data + from, body->code.used - from);
  }
}

#endif
