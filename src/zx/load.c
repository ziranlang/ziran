#include "heap.h"
#include "image.h"
#include "opcodes.h"
#include "runtime.h"
#ifdef _WIN32
#include "../platform/windows/host.h"
#endif
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const unsigned char *data;
  size_t length, at;
} Reader;

static void *alloc(size_t n, size_t width) {
  if (width && n > SIZE_MAX / width) {
    zx_error("image size overflow");
  }
  void *p = calloc(n ? n : 1, width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint32_t word(Reader *r) {
  if (r->length - r->at < 4) {
    zx_error("truncated ZX image");
  }
  const unsigned char *p = r->data + r->at;
  r->at += 4;
  return zx_image_word(p);
}

#include "read03.h"

void zx_load(ZxRuntime *r, const unsigned char *bytes, size_t size) {
  zx_load_image(r, bytes, size, NULL, NULL);
}

void zx_load_with_layout(ZxRuntime *r, const unsigned char *bytes, size_t size,
                         ZxImageLayout *layout) {
  zx_load_image(r, bytes, size, layout, NULL);
}

void zx_load_image(ZxRuntime *r, const unsigned char *bytes, size_t size,
                   ZxImageLayout *layout, const ZxImageBindings *bindings) {
  if (r->heap || r->program.modules) {
    zx_error("runtime already has a program");
  }
  Reader in = {bytes, size, 0};
  if (layout) {
    *layout = (ZxImageLayout){0};
  }
  if (!zx_image_has_magic(bytes, size)) {
    zx_error("expected a ZX01 image, rebuild from source");
  }
  load03(r, &in, layout, bindings);
}

void zx_load_file(ZxRuntime *r, const char *path) {
#ifdef _WIN32
  size_t length;
  const void *bytes = zx_windows_map_file(path, &length);
  if (!bytes) {
    zx_error("cannot open %s", path);
  }
  zx_load(r, bytes, length);
  UnmapViewOfFile(bytes);
#else
  FILE *f = fopen(path, "rb");
  if (!f) {
    zx_error("cannot open %s", path);
  }
  if (fseek(f, 0, SEEK_END) || ftell(f) < 0) {
    zx_error("cannot read %s", path);
  }
  long n = ftell(f);
  if (fseek(f, 0, SEEK_SET)) {
    zx_error("cannot read %s", path);
  }
  unsigned char *bytes = alloc((size_t)n, 1);
  if (fread(bytes, 1, (size_t)n, f) != (size_t)n || fclose(f)) {
    zx_error("cannot read %s", path);
  }
  zx_load(r, bytes, (size_t)n);
  free(bytes);
#endif
}

int zx_image_is_library(const ZxRuntime *r) {
  const ZxProgram *p = &r->program;
  const ZxModule *root = &p->modules[p->root];
  if (p->entry >= 0 || p->view >= 0 || !root->export_count) {
    return 0;
  }
  const ZxExport *item = root->exports;
  if (root->export_count != 1 || !equal03(p->strings[item->name], "default")) {
    return 1;
  }
  /* A script can reserve a default result slot even when it returns nothing.
   * Only an assignment publishes that slot as a library value. */
  const ZxFunction *init = &p->functions[root->init];
  for (uint32_t i = 0; i < init->length; i++) {
    const ZxInstruction *op = &init->code[i];
    if (op->op == ZX_OP_GLOBAL_SET && op->args[0] == p->root &&
        op->args[1] == item->slot) {
      return 1;
    }
  }
  return 0;
}

void zx_initialize(ZxRuntime *r) {
  if (r->initialized) {
    return;
  }
  r->initialized = 1;
  /* Initializers can append modules (runtime loading compiles new chunks
   * into the running program), so only the modules present now initialize
   * here; appended chunks run through their own closures instead. */
  uint32_t count = r->program.module_count;
  for (uint32_t i = 0; i < count; i++) {
    /* Lua chunks fill their single environment cell at startup; other
       frontends declare no captures and run without one. */
    ZxValue captures[1];
    uint32_t arity = 0;
    if (r->program.functions[r->program.modules[i].init].captures == 1) {
      captures[0] = zx_cell(r, zx_void());
      arity = 1;
    }
    ZxValue fn = zx_closure(r, r->program.modules[i].init, captures, arity);
    zx_call(r, fn, NULL, 0);
  }
}

ZxValue zx_export(ZxRuntime *r, const char *module_id, const char *name) {
  zx_initialize(r);
  for (uint32_t i = 0; i < r->program.module_count; i++) {
    ZxModule *m = &r->program.modules[i];
    char *id = zx_to_utf8(r, r->program.strings[m->id]);
    int match = !strcmp(id, module_id);
    free(id);
    if (!match) {
      continue;
    }
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      char *export_name = zx_to_utf8(r, r->program.strings[e->name]);
      match = !strcmp(export_name, name);
      free(export_name);
      if (match) {
        return *zx_global(r, i, e->slot);
      }
    }
    zx_error("module %s has no export %s", module_id, name);
  }
  zx_error("module not found: %s", module_id);
}

ZxValue zx_start(ZxRuntime *r) {
  zx_initialize(r);
  ZxProgram *p = &r->program;
  if (p->entry >= 0) {
    r->root = zx_call(r, *zx_global(r, p->root, (uint32_t)p->entry), NULL, 0);
  } else if (p->view >= 0) {
    r->root = *zx_global(r, p->root, (uint32_t)p->view);
    if (r->root.type == ZX_FUNCTION) {
      r->root = zx_call(r, r->root, NULL, 0);
    }
  }
  return r->root;
}
