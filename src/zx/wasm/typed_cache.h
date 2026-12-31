/* One bounded, host-local snapshot of the preceding typed group. Bodies are
   stored before linking. A call names a ZX function or an ABI helper, never
   the previous module's function index. The driver checks the outer digest. */
#ifndef ZIRAN_ZX_WASM_TYPED_CACHE_H
#define ZIRAN_ZX_WASM_TYPED_CACHE_H
#include "zx/sha256.h"

/* Callee implementations never enter the caller. Only the direct target's
   parameter and return types affect argument conversion and result storage. */
static int body_key(const ZxProgram *p, uint32_t id, char key[65]) {
  const ZxFunction *f = p->functions + id;
  if (!f->types || !f->code || !f->length || f->debug_scope || f->arity > 64) {
    return 0;
  }
  ZxSha256 hash = zx_sha256_begin();
  uint32_t fields[] = {id,           f->arity,  f->locals,       f->registers,
                       f->length,    f->result, !!f->code_lines, !!f->parameters,
                       ZX_CALL_DEPTH};
  zx_sha256_update(&hash, fields, sizeof fields);
  zx_sha256_update(&hash, f->types, (size_t)f->arity + 1 + f->length);
  if (f->parameters) {
    zx_sha256_update(&hash, f->parameters, f->arity);
  }
  if (f->code_lines) {
    zx_sha256_update(&hash, f->code_lines, (size_t)f->length * sizeof *f->code_lines);
  }
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    uint32_t header[] = {op->op, op->count};
    zx_sha256_update(&hash, header, sizeof header);
    zx_sha256_update(&hash, op->args, (size_t)op->count * sizeof *op->args);
    if (op->op == ZX_OP_GLOBAL_GET || op->op == ZX_OP_GLOBAL_SET) {
      const uint32_t *at = op->args + (op->op == ZX_OP_GLOBAL_GET);
      const ZxModule *module = p->modules + at[0];
      if (!module->types || module->types[at[1]] == ZX01_DYN) {
        return 0;
      }
      zx_sha256_update(&hash, module->types + at[1], 1);
    } else if (op->op == ZX_OP_DIRECT) {
      const ZxFunction *callee = p->functions + op->args[1];
      if (!callee->types || callee->arity > 64) {
        return 0;
      }
      zx_sha256_update(&hash, &callee->arity, sizeof callee->arity);
      zx_sha256_update(&hash, callee->types, (size_t)callee->arity + 1);
    }
  }
  zx_sha256_finish(hash, key);
  return 1;
}

/* A snapshot stores the signatures of the helpers actually imported. Replay
   them in call order, so edits may add or remove imports before a cache hit. */
typedef struct {
  const unsigned char **records;
  Signature imports[sizeof helpers / sizeof *helpers];
  unsigned char present[sizeof helpers / sizeof *helpers];
} PreviousBodies;

static uint32_t cached_word(const unsigned char *at) {
  uint32_t word;
  memcpy(&word, at, sizeof word);
  return word;
}

static void index_bodies(PreviousBodies *old, const ZxWasmTypedCache *cache,
                         uint32_t functions) {
  const unsigned char *at = cache->previous;
  size_t left = cache->previous_size;
  if (!at || left < 4) {
    return;
  }
  uint32_t imports = cached_word(at);
  at += 4;
  left -= 4;
  if (imports > sizeof old->present) {
    return;
  }
  for (uint32_t i = 0; i < imports; i++) {
    if (left < 3 || at[0] >= sizeof old->present || old->present[at[0]] ||
        at[1] > sizeof old->imports[0].types || left < 3u + at[1]) {
      return;
    }
    Signature *s = old->imports + at[0];
    old->present[at[0]] = 1;
    s->count = at[1];
    s->result = at[2];
    memcpy(s->types, at + 3, s->count);
    left -= 3u + s->count;
    at += 3u + s->count;
  }
  old->records = calloc(functions, sizeof *old->records);
  if (!old->records) {
    return;
  }
  while (left) {
    if (left < 76) {
      break;
    }
    uint32_t id = cached_word(at), size = cached_word(at + 4), n = cached_word(at + 8);
    if (!size || size > left - 76 || n > (left - 76 - size) / 8) {
      break;
    }
    if (id < functions) {
      old->records[id] = at;
    }
    size_t length = 76 + (size_t)size + (size_t)n * 8;
    at += length;
    left -= length;
  }
  if (left) {
    free(old->records);
    old->records = NULL;
  }
}

static int restore_body(Module *m, const PreviousBodies *old, uint32_t id,
                        const char key[65], Body *body) {
  const unsigned char *record = old->records ? old->records[id] : NULL;
  if (!record || memcmp(record + 12, key, 64)) {
    return 0;
  }
  uint32_t size = cached_word(record + 4), count = cached_word(record + 8);
  const unsigned char *code = record + 76, *fix = code + size;
  if (code[size - 1] != 0x0b || count > size) {
    return 0;
  }
  /* Validate every target before changing the new module's import order. */
  uint32_t previous = 0;
  for (uint32_t i = 0; i < count; i++, fix += 8) {
    uint32_t at = cached_word(fix), target = cached_word(fix + 4);
    if (at <= previous || at >= size || code[at - 1] != 0x10) {
      return 0;
    }
    previous = at;
    if (target < LOCAL_FUNCTION) {
      if (target >= sizeof old->present || !old->present[target]) {
        return 0;
      }
    } else if (typed_index(m, target - LOCAL_FUNCTION) == UINT32_MAX) {
      return 0;
    }
  }
  body->fixups = calloc(count, sizeof *body->fixups);
  if (count && !body->fixups) {
    return 0;
  }
  body->fixup_count = body->fixup_size = count;
  put(&body->code, code, size);
  Signature s = typed_signature(m->r->program.functions + id);
  body->signature = signature(m, &s);
  fix = code + size;
  for (uint32_t i = 0; i < count; i++, fix += 8) {
    uint32_t target = cached_word(fix + 4);
    if (target < LOCAL_FUNCTION) {
      m->linear_memory |= target == FUNCTION(zx_memory_base);
      target = import_type(m, target, signature(m, old->imports + target));
    } else {
      target = LOCAL_FUNCTION + typed_index(m, target - LOCAL_FUNCTION);
    }
    body->fixups[i] = (Fixup){cached_word(fix), target};
  }
  return 1;
}

static void save_bodies(const Module *m, const Body *bodies, const char (*keys)[65],
                        ZxWasmTypedCache *cache) {
  Bytes out = {0};
  put(&out, &m->import_count, 4);
  for (uint32_t i = 0; i < m->import_count; i++) {
    const Signature *s = m->signatures + m->imports[i].signature;
    byte(&out, m->imports[i].pointer);
    byte(&out, s->count);
    byte(&out, s->result);
    put(&out, s->types, s->count);
  }
  for (uint32_t i = 0; i < m->typed_count; i++) {
    const Body *b = bodies + i;
    if (out.failed ||
        out.used + 76ull + b->code.used + 8ull * b->fixup_count > cache->limit) {
      free(out.data);
      return;
    }
    uint32_t fields[] = {m->typed[i], (uint32_t)b->code.used, b->fixup_count};
    put(&out, fields, sizeof fields);
    put(&out, keys[i], 64);
    put(&out, b->code.data, b->code.used);
    for (uint32_t j = 0; j < b->fixup_count; j++) {
      uint32_t target = b->fixups[j].function;
      uint32_t pair[] = {(uint32_t)b->fixups[j].at,
                         target < LOCAL_FUNCTION
                             ? m->imports[target].pointer
                             : LOCAL_FUNCTION + m->typed[target - LOCAL_FUNCTION]};
      put(&out, pair, sizeof pair);
    }
  }
  if (out.failed) {
    free(out.data);
    return;
  }
  cache->next = out.data;
  cache->next_size = out.used;
}
#endif
