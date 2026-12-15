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

/* Web images can store UTF-8 strings and unsigned LEB128 instruction
 * records. The other fields, including lengths and offsets, stay fixed. */
#define COMPACT_RECORD UINT32_C(0x80000000)

static uint32_t variable(Reader *r) {
  uint32_t value = 0;
  for (unsigned shift = 0; shift <= 28; shift += 7) {
    if (r->at >= r->length) {
      zx_error("truncated ZX integer");
    }
    unsigned b = r->data[r->at++];
    if (shift == 28 && b > 15) {
      zx_error("invalid ZX integer");
    }
    value |= (uint32_t)(b & 127) << shift;
    if (b < 128) {
      return value;
    }
  }
  zx_error("invalid ZX integer");
}

static uint32_t count(Reader *r) {
  uint32_t n = word(r);
  if (n > r->length - r->at) {
    zx_error("invalid ZX image count");
  }
  return n;
}

static uint32_t str(Reader *r, ZxProgram *p) {
  uint32_t n = word(r);
  if (n >= p->string_count) {
    zx_error("invalid string reference");
  }
  return n;
}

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
  if (size >= 4 && !memcmp(bytes, "ZX03", 4)) {
    load03(r, &in, layout, bindings);
    return;
  }
  if (!zx_image_has_magic(bytes, size)) {
    zx_error("not a current ZX image");
  }
  in.at = 4;
  if (word(&in) != ZX_IMAGE_VERSION) {
    zx_error("unsupported ZX version");
  }
  ZxProgram *p = &r->program;
  p->string_count = count(&in);
  p->strings = alloc(p->string_count, sizeof *p->strings);
  for (uint32_t i = 0; i < p->string_count; i++) {
    uint32_t n = word(&in);
    if (n & COMPACT_RECORD) {
      n &= ~COMPACT_RECORD;
      if (n > in.length - in.at) {
        zx_error("truncated string");
      }
      p->strings[i] = zx_utf8_bytes(r, (const char *)in.data + in.at, n);
      in.at += n;
      continue;
    }
    if (n > (in.length - in.at) / 2) {
      zx_error("truncated string");
    }
    uint16_t *units = alloc(n, 2);
    for (uint32_t j = 0; j < n; j++) {
      units[j] = in.data[in.at] | ((uint16_t)in.data[in.at + 1] << 8);
      in.at += 2;
    }
    p->strings[i] = zx_string(r, units, n);
    free(units);
  }
  if (layout) {
    layout->modules = in.at;
  }
  uint32_t modules = count(&in);
  p->modules = alloc(modules, sizeof *p->modules);
  p->module_count = modules;
  if (layout) {
    layout->module_offsets = alloc(modules, sizeof(size_t));
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    if (layout) {
      layout->module_offsets[m] = in.at;
    }
    ZxModule *module = &p->modules[m];
    module->id = str(&in, p);
    module->init = word(&in);
    module->slots = word(&in);
    module->globals = alloc(module->slots, sizeof *module->globals);
    module->export_count = count(&in);
    module->exports = alloc(module->export_count, sizeof *module->exports);
    for (uint32_t i = 0; i < module->export_count; i++) {
      ZxExport *e = &module->exports[i];
      e->name = str(&in, p);
      e->slot = word(&in);
      e->signature = str(&in, p);
      uint32_t type = word(&in);
      if ((type > ZX_NULL && type != 255) || e->slot >= module->slots) {
        zx_error("invalid export interface");
      }
      e->type = (unsigned char)type;
    }
  }
  if (layout) {
    layout->functions = in.at;
  }
  uint32_t functions = count(&in);
  p->functions = alloc(functions, sizeof *p->functions);
  p->function_count = functions;
  if (layout) {
    layout->function_offsets = alloc(functions, sizeof(size_t));
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (layout) {
      layout->function_offsets[i] = in.at;
    }
    ZxFunction *f = &p->functions[i];
    f->name = str(&in, p);
    f->module = word(&in);
    f->arity = count(&in);
    f->parameters = alloc(f->arity, 1);
    for (uint32_t j = 0; j < f->arity; j++) {
      uint32_t t = word(&in);
      if (t > ZX_NULL && t != 255) {
        zx_error("invalid parameter type");
      }
      f->parameters[j] = (unsigned char)t;
    }
    uint32_t result = word(&in);
    if (result > ZX_NULL && result != 255 && result != ZX_RESULT_LUA &&
        result != ZX_RESULT_ASYNC) {
      zx_error("invalid return type");
    }
    f->result = (unsigned char)result;
    /* Frame sizes describe runtime memory, not serialized elements. Native
     * metadata keeps full frames while replacing code with a small stub. */
    f->captures = word(&in);
    f->locals = word(&in);
    f->registers = word(&in);
    uint32_t record = word(&in);
    uint32_t length = record & ~COMPACT_RECORD;
    int compact = (record & COMPACT_RECORD) != 0;
    if (f->module >= p->module_count || f->locals < f->arity || !length) {
      zx_error("invalid function header");
    }
    size_t remaining = 0;
    if (compact) {
      remaining = count(&in);
      if (remaining < length || length > in.length - in.at - remaining) {
        zx_error("invalid compact ZX function");
      }
    }
    f->code = alloc(length, sizeof *f->code);
    f->length = length;
    for (uint32_t j = 0; j < f->length; j++) {
      ZxInstruction *op = &f->code[j];
      op->op = compact ? variable(&in) : word(&in);
      if (!op->op || op->op == ZX_OP_DIRECT ||
          op->op >= sizeof zx_operand_counts / sizeof *zx_operand_counts) {
        zx_error("unknown ZX instruction");
      }
      int operands_required = zx_operand_counts[op->op];
      if (compact) {
        op->count = operands_required > 0 ? (uint32_t)operands_required : variable(&in);
        if (op->count > remaining) {
          zx_error("invalid compact ZX operand count");
        }
        remaining -= op->count;
      } else {
        op->count = count(&in);
      }
      if (!operands_required ||
          (operands_required > 0 ? op->count != (uint32_t)operands_required
                                 : op->count < (uint32_t)-operands_required) ||
          (op->op == ZX_OP_OBJECT && !(op->count & 1))) {
        zx_error("invalid instruction operands");
      }
      op->args = alloc(op->count, 4);
      for (uint32_t k = 0; k < op->count; k++) {
        op->args[k] = compact ? variable(&in) : word(&in);
      }
      if (op->op == ZX_OP_LUA_DEBUG_INFO) {
        if (j || f->result != ZX_RESULT_LUA || op->count - 2 >= f->captures) {
          zx_error("invalid Lua function debug metadata");
        }
        for (uint32_t k = 2; k < op->count; k++) {
          if (op->args[k] >= p->string_count) {
            zx_error("invalid Lua upvalue name");
          }
        }
      }
      if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
        if ((op->count & 1) || f->result != ZX_RESULT_LUA) {
          zx_error("invalid Lua debug scope");
        }
        for (uint32_t k = 2; k < op->count; k += 2) {
          uint32_t slot = op->args[k + 1];
          if (op->args[k] >= p->string_count ||
              (slot >> 1) >= ((slot & 1) ? f->locals : f->registers)) {
            zx_error("invalid Lua debug local");
          }
        }
      }
      if (op->op == ZX_OP_NATIVE) {
        uint32_t id = op->args[1];
        if (id >= p->string_count) {
          zx_error("invalid native reference");
        }
        ZxHeap *name = p->strings[id].heap;
        if (!zx_native_name(name->text, name->length)) {
          zx_error("invalid native name");
        }
      }
      if (op->op == ZX_OP_SERVICE || op->op == ZX_OP_VALUE_SERVICE) {
        uint32_t id = op->args[1];
        if (id >= p->string_count) {
          zx_error("invalid service reference");
        }
        ZxHeap *name = p->strings[id].heap;
        if (!name->length || name->length > 63) {
          zx_error("invalid service name");
        }
        for (size_t k = 0; k < name->length; k++) {
          unsigned c = name->text[k];
          if (!((c >= 'a' && c <= 'z') ||
                (k && ((c >= '0' && c <= '9') || c == '-')))) {
            zx_error("invalid service name");
          }
        }
      }
      if (bindings && (op->op == ZX_OP_NATIVE || op->op == ZX_OP_BUILTIN ||
                       op->op == ZX_OP_SERVICE || op->op == ZX_OP_VALUE_SERVICE)) {
        bindings->visit(bindings->host, r, op->op, op->args[1]);
      }
      if (op->op == ZX_OP_JUMP && op->args[0] >= f->length) {
        zx_error("invalid jump");
      }
      if (op->op == ZX_OP_BRANCH && op->args[1] >= f->length) {
        zx_error("invalid branch");
      }
    }
    if (remaining) {
      zx_error("invalid compact ZX operand count");
    }
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    if (p->modules[m].init >= p->function_count) {
      zx_error("invalid module initializer");
    }
  }
  if (layout) {
    layout->entries = in.at;
  }
  p->root = word(&in);
  p->entry = (int32_t)word(&in);
  p->view = (int32_t)word(&in);
  if (layout) {
    layout->resources = in.at;
  }
  uint32_t resources = count(&in);
  p->resources = alloc(resources, sizeof *p->resources);
  p->resource_count = resources;
  if (layout) {
    layout->resource_payloads = alloc(resources, sizeof(size_t));
    layout->end = size;
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    ZxResource *resource = &p->resources[i];
    uint32_t length = count(&in);
    if (!length || memchr(in.data + in.at, 0, length)) {
      zx_error("invalid resource MIME type");
    }
    int slash = 0;
    for (uint32_t j = 0; j < length; j++) {
      unsigned char c = in.data[in.at + j];
      if (c == '/' && j && j + 1 < length && !slash) {
        slash = 1;
      } else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                   c == '+' || c == '-')) {
        zx_error("invalid resource MIME type");
      }
    }
    if (!slash) {
      zx_error("invalid resource MIME type");
    }
    resource->mime = alloc((size_t)length + 1, 1);
    memcpy(resource->mime, in.data + in.at, length);
    in.at += length;
    resource->length = count(&in);
    if (layout) {
      layout->resource_payloads[i] = in.at;
    }
    resource->bytes = alloc(resource->length, 1);
    memcpy(resource->bytes, in.data + in.at, resource->length);
    in.at += resource->length;
  }
  if (p->root >= p->module_count || p->entry < -1 || p->view < -1 ||
      (p->entry >= 0 && (uint32_t)p->entry >= p->modules[p->root].slots) ||
      (p->view >= 0 && (uint32_t)p->view >= p->modules[p->root].slots) ||
      in.at != in.length) {
    zx_error("invalid program entry");
  }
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
