/* One private Wasm instance per graph. Expose views of verified data to JS,
 * without writing a second image or copying resource and instruction bytes. */
#include "zx/heap.h"
#include "zx/image.h"
#include <stdlib.h>

__attribute__((import_module("zx"), import_name("error"))) void
reader_error(const char *message);

void zx_raise_message(const char *message) {
  reader_error(message);
  __builtin_trap();
}

void zx_report_error(const char *message) {
  reader_error(message);
}

/* The browser reads each instruction as [opcode, arity, operand address]. */
_Static_assert(sizeof(ZxInstruction) == 12 && offsetof(ZxInstruction, args) == 8,
               "the web reader requires wasm32 instruction views");

const uint32_t *read_graph(const unsigned char *bytes, size_t size) {
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  const ZxProgram *p = &runtime.program;
  uint64_t count = 8 + 2ull * p->string_count + 6ull * p->module_count +
                   11ull * p->function_count + 4ull * p->resource_count;
  for (uint32_t i = 0; i < p->module_count; i++) {
    count += 3ull * p->modules[i].export_count;
  }
  count += 1 + 4ull * p->parent_count;
  for (uint32_t i = 0; i < p->parent_count; i++) {
    count += p->parents[i].name_count;
  }
  uint32_t *views = count <= SIZE_MAX / 4 ? malloc(count * 4) : NULL;
  if (!views) {
    zx_error("cannot allocate browser graph views");
  }
  uint32_t *at = views;
  *at++ = p->root;
  *at++ = p->entry;
  *at++ = p->view;
  *at++ = p->string_count;
  *at++ = p->module_count;
  *at++ = p->function_count;
  *at++ = p->resource_count;
  for (uint32_t i = 0; i < p->string_count; i++) {
    const ZxHeap *s = p->strings[i].heap;
    *at++ = (uintptr_t)s->text;
    *at++ = s->length;
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    const ZxModule *m = &p->modules[i];
    *at++ = m->id;
    *at++ = m->source;
    *at++ = m->init;
    *at++ = m->slots;
    *at++ = (uintptr_t)m->types; /* Zero when every slot is dyn. */
    *at++ = m->export_count;
    for (uint32_t j = 0; j < m->export_count; j++) {
      const ZxExport *e = &m->exports[j];
      *at++ = e->name;
      *at++ = e->slot;
      *at++ = e->type;
    }
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    *at++ = f->name;
    *at++ = f->module;
    *at++ = f->arity;
    *at++ = (uintptr_t)f->parameters;
    *at++ = f->result;
    *at++ = f->captures;
    *at++ = f->locals;
    *at++ = f->registers;
    *at++ = f->length;
    /* Use the address of the instruction array, not an entry point. */
    *at++ = (uintptr_t)f->code;
    *at++ = (uintptr_t)f->code_lines; /* Zero without known source lines. */
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *r = &p->resources[i];
    *at++ = (uintptr_t)r->mime;
    *at++ = strlen(r->mime);
    *at++ = (uintptr_t)r->bytes;
    *at++ = r->length;
  }
  *at++ = p->parent_count;
  for (uint32_t i = 0; i < p->parent_count; i++) {
    const ZxImageParent *parent = &p->parents[i];
    *at++ = parent->kind;
    *at++ = parent->initializer;
    *at++ = parent->base;
    *at++ = parent->name_count;
    for (uint32_t j = 0; j < parent->name_count; j++) {
      *at++ = parent->names[j];
    }
  }
  *at++ = zx_image_is_library(&runtime);
  return views;
}
