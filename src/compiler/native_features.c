/* Linked-program requirements shared by the driver and native host generator. */
#include "native_emit.h"
#include "../zx/opcodes.h"
#include <stdlib.h>
#include <string.h>

static int string_matches(const ZxProgram *p, uint32_t index, const char *s, size_t n) {
  if (index >= p->string_count) {
    return 0;
  }
  const ZxHeap *text = p->strings[index].heap;
  if (n != text->length) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (text->text[i] != (unsigned char)s[i]) {
      return 0;
    }
  }
  return 1;
}

static int string_is(const ZxProgram *p, uint32_t index, const char *s) {
  return string_matches(p, index, s, strlen(s));
}

static int uses_element(const ZxProgram *p, const char *tag) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    const ZxInstruction **defs = calloc(f->registers ? f->registers : 1, sizeof *defs);
    if (!defs) {
      zx_error("out of memory");
    }
    int found = 0;
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      const uint32_t *a = op->args;
      if (op->op == ZX_OP_CALL && op->count == 5 && a[1] < f->registers &&
          a[2] < f->registers) {
        const ZxInstruction *callee = defs[a[1]], *name = defs[a[2]];
        if (callee && name && callee->op == ZX_OP_BUILTIN && callee->args[1] == 4 &&
            name->op == ZX_OP_STRING && string_is(p, name->args[1], tag)) {
          found = 1;
          break;
        }
      }
      if (op->count && a[0] < f->registers) {
        defs[a[0]] = op;
      }
    }
    free(defs);
    if (found) {
      return 1;
    }
  }
  return 0;
}

/* A C literal may be stored with its terminating zero in __c_init or
   lowered directly to a ZX string at a call site. A computed element can
   assemble the tag, props and children in different functions of one unit. */
static int c_string_is(const ZxProgram *p, uint32_t index, const char *text) {
  size_t n = strlen(text);
  return string_matches(p, index, text, n) || string_matches(p, index, text, n + 1);
}

typedef struct {
  unsigned char c, svg, image, three, tag, props, children;
} CElementUnit;

static void record_c_element_key(const ZxProgram *p, CElementUnit *unit,
                                 uint32_t index) {
  unit->tag |= c_string_is(p, index, "tag");
  unit->props |= c_string_is(p, index, "props");
  unit->children |= c_string_is(p, index, "children");
}

static void merge_c_element_unit(CElementUnit *dst, CElementUnit src) {
  dst->svg |= src.svg;
  dst->image |= src.image;
  dst->three |= src.three;
  dst->tag |= src.tag;
  dst->props |= src.props;
  dst->children |= src.children;
}

static unsigned c_element_features(const ZxProgram *p) {
  CElementUnit *units = calloc(p->module_count ? p->module_count : 1, sizeof *units);
  CElementUnit *functions =
      calloc(p->function_count ? p->function_count : 1, sizeof *functions);
  if (!units || !functions) {
    free(units);
    free(functions);
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    uint32_t init = p->modules[i].init;
    units[i].c =
        init < p->function_count && string_is(p, p->functions[init].name, "__c_init");
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    if (f->module >= p->module_count || !units[f->module].c) {
      continue;
    }
    CElementUnit *fn = &functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      if (op->op == ZX_OP_STRING && op->count >= 2) {
        uint32_t index = op->args[1];
        fn->svg |= c_string_is(p, index, "svg");
        fn->image |= c_string_is(p, index, "img");
        fn->three |= c_string_is(p, index, "threeCanvas");
        record_c_element_key(p, fn, index);
      } else if (op->op == ZX_OP_OBJECT) {
        for (uint32_t k = 1; k + 1 < op->count; k += 2) {
          record_c_element_key(p, fn, op->args[k]);
        }
      }
    }
    merge_c_element_unit(&units[f->module], *fn);
  }
  /* Identical C helper functions (such as static inline element builders) can
     be deduplicated across C modules by the linker; retain their element keys
     for every C module that references them. */
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    if (f->module >= p->module_count || !units[f->module].c) {
      continue;
    }
    CElementUnit *unit = &units[f->module];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      if ((op->op == ZX_OP_CLOSURE || op->op == ZX_OP_DIRECT) && op->count >= 2 &&
          op->args[1] < p->function_count) {
        merge_c_element_unit(unit, functions[op->args[1]]);
      }
    }
  }
  unsigned flags = 0;
  for (uint32_t i = 0; i < p->module_count; i++) {
    CElementUnit unit = units[i];
    if (unit.tag && (unit.svg || (unit.props && unit.children))) {
      flags |= COMPILER_UI_SVG;
    }
    if (unit.tag && unit.image) {
      flags |= COMPILER_UI_IMAGES;
    }
    if (unit.tag && unit.three) {
      flags |= COMPILER_UI_3D | COMPILER_UI_IMAGES;
    }
  }
  free(functions);
  free(units);
  return flags;
}

int compiler_uses_native(const ZxProgram *p, const char *name) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *function = &p->functions[i];
    for (uint32_t j = 0; j < function->length; j++) {
      if (function->code[j].op == ZX_OP_NATIVE &&
          (!name || string_is(p, function->code[j].args[1], name))) {
        return 1;
      }
    }
  }
  return 0;
}

static int uses_assets(const ZxProgram *p) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      if ((op->op == ZX_OP_SERVICE || op->op == ZX_OP_VALUE_SERVICE) &&
          string_is(p, op->args[1], "assets")) {
        return 1;
      }
    }
  }
  return 0;
}

static unsigned ui_features(const ZxProgram *p, unsigned depth) {
  unsigned flags = c_element_features(p);
  /* The assets provider appends resources after linking, so their MIME types
     cannot be enumerated here. Include its supported image decoders for UI
     consumers, including C callers of the same service. Explicit AVIF decoding
     also permits images without a statically imported AVIF resource. */
  if (uses_assets(p) || compiler_uses_native(p, "avif.decode")) {
    flags |= COMPILER_UI_IMAGES | COMPILER_UI_AVIF;
  }
  if (uses_element(p, "img") || compiler_uses_native(p, "cui.view")) {
    flags |= COMPILER_UI_IMAGES;
  }
  /* Native providers can also construct SVG outside the linked guest image. */
  if (uses_element(p, "svg") || compiler_uses_native(p, NULL)) {
    flags |= COMPILER_UI_SVG;
  }
  if (uses_element(p, "threeCanvas") || compiler_uses_native(p, "three.Canvas")) {
    flags |= COMPILER_UI_3D | COMPILER_UI_IMAGES;
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    if (!strncmp(resource->mime, "image/", 6)) {
      flags |= COMPILER_UI_IMAGES;
    }
    if (!strcmp(resource->mime, "image/avif")) {
      flags |= COMPILER_UI_AVIF;
    }
    if (!strcmp(resource->mime, "application/vnd.ziran.zx")) {
      if (depth >= 8 || resource->length > 16u * 1024u * 1024u) {
        zx_error("embedded ZX image exceeds build limits");
      }
      ZxRuntime child = {0};
      zx_load(&child, resource->bytes, resource->length);
      flags |= ui_features(&child.program, depth + 1);
      zx_dispose(&child);
    }
  }
  return flags;
}

unsigned compiler_ui_features(const ZxProgram *p) {
  return p->view >= 0 ? ui_features(p, 0) : 0;
}
