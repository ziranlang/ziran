#include "../zx/image.h"
#include "../zx/opcodes.h"
#include "compiler.h"
#include <stdlib.h>
#include <string.h>

static void bytes(CompilerImage *out, const void *data, size_t count) {
  if (count > SIZE_MAX - out->length) {
    zx_error("image size overflow");
  }
  size_t length = out->length + count;
  if (length > out->capacity) {
    size_t capacity = length > SIZE_MAX / 2 ? length : length * 2;
    void *next = realloc(out->data, capacity);
    if (!next) {
      zx_error("out of memory");
    }
    out->data = next;
    out->capacity = capacity;
  }
  if (count) {
    memcpy(out->data + out->length, data, count);
  }
  out->length = length;
}

static void word(CompilerImage *out, uint32_t n) {
  unsigned char value[] = {n, n >> 8, n >> 16, n >> 24};
  bytes(out, value, sizeof value);
}

static void size_word(CompilerImage *out, size_t n) {
  if (n > UINT32_MAX) {
    zx_error("image count exceeds format limit");
  }
  word(out, (uint32_t)n);
}

static CompilerImage encode(const ZxProgram *p, int native,
                            const unsigned char *compiled) {
  CompilerImage out = {0};
  bytes(&out, ZX_IMAGE_MAGIC, 4);
  word(&out, ZX_IMAGE_VERSION);
  word(&out, p->string_count);
  for (uint32_t i = 0; i < p->string_count; i++) {
    const ZxHeap *s = p->strings[i].heap;
    size_word(&out, s->length);
    for (size_t j = 0; j < s->length; j++) {
      unsigned char unit[] = {s->text[j], s->text[j] >> 8};
      bytes(&out, unit, 2);
    }
  }
  word(&out, p->module_count);
  for (uint32_t i = 0; i < p->module_count; i++) {
    const ZxModule *m = &p->modules[i];
    word(&out, m->id);
    word(&out, m->init);
    word(&out, m->slots);
    word(&out, m->export_count);
    for (uint32_t j = 0; j < m->export_count; j++) {
      const ZxExport *e = &m->exports[j];
      word(&out, e->name);
      word(&out, e->slot);
      word(&out, e->signature);
      word(&out, e->type);
    }
  }
  word(&out, p->function_count);
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    /* Lua closures can be serialized at runtime by string.dump. Keep their
       portable instructions even when the normal entry point is native C. */
    int native_metadata =
        native && f->result != ZX_RESULT_LUA && (!compiled || compiled[i]);
    word(&out, f->name);
    word(&out, f->module);
    word(&out, f->arity);
    for (uint32_t j = 0; j < f->arity; j++) {
      word(&out, f->parameters[j]);
    }
    word(&out, f->result);
    word(&out, f->captures);
    word(&out, f->locals);
    word(&out, native_metadata && !f->registers ? 1 : f->registers);
    word(&out, native_metadata ? 1 : f->length);
    if (native_metadata) {
      word(&out, ZX_OP_RETURN);
      word(&out, 1);
      word(&out, 0);
    } else {
      for (uint32_t j = 0; j < f->length; j++) {
        const ZxInstruction *op = &f->code[j];
        word(&out, op->op);
        word(&out, op->count);
        for (uint32_t k = 0; k < op->count; k++) {
          word(&out, op->args[k]);
        }
      }
    }
  }
  word(&out, p->root);
  word(&out, (uint32_t)p->entry);
  word(&out, (uint32_t)p->view);
  word(&out, p->resource_count);
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *r = &p->resources[i];
    size_t length = strlen(r->mime);
    size_word(&out, length);
    bytes(&out, r->mime, length);
    size_word(&out, r->length);
    bytes(&out, r->bytes, r->length);
  }
  return out;
}

CompilerImage compiler_image(const ZxProgram *p, int native_metadata) {
  return encode(p, native_metadata, NULL);
}

CompilerImage compiler_native_image(const ZxProgram *p, const unsigned char *compiled) {
  return encode(p, 1, compiled);
}
