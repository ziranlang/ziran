#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "driver.h"
#include <stdlib.h>
#include <string.h>

static void string(Driver *d, FILE *out, ZxValue value, int quote) {
  if (quote) {
    value = zx_json_stringify(d->runtime, value);
  }
  char *text = zx_to_utf8(d->runtime, value);
  fputs(text, out);
  free(text);
}

void driver_inspect(Driver *d) {
  ZxProgram *p = &d->runtime->program;
  fputs("{\n  \"modules\": [", stdout);
  for (uint32_t i = 0; i < p->module_count; i++) {
    ZxModule *m = &p->modules[i];
    fputs(i ? ",\n    {\"id\": " : "\n    {\"id\": ", stdout);
    string(d, stdout, p->strings[m->id], 1);
    fputs(", \"exports\": [", stdout);
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      fputs(j ? ", {\"name\": " : "{\"name\": ", stdout);
      string(d, stdout, p->strings[e->name], 1);
      fputs(", \"type\": ", stdout);
      string(d, stdout, p->strings[e->signature], 1);
      fputc('}', stdout);
    }
    fputs("]}", stdout);
  }
  printf("\n  ],\n  \"functions\": %u,\n  \"entry\": %d,\n  \"view\": %d,\n  \"root\": "
         "%u,\n  "
         "\"services\": [",
         p->function_count, p->entry, p->view, p->root);
  int separator = 0;
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      ZxInstruction *op = &p->functions[i].code[j];
      if (op->op != ZX_OP_SERVICE && op->op != ZX_OP_VALUE_SERVICE) {
        continue;
      }
      int seen = 0;
      for (uint32_t a = 0; a <= i; a++) {
        for (uint32_t b = 0; b < (a == i ? j : p->functions[a].length); b++) {
          ZxInstruction *old = &p->functions[a].code[b];
          if ((old->op == ZX_OP_SERVICE || old->op == ZX_OP_VALUE_SERVICE) &&
              old->args[1] == op->args[1]) {
            seen = 1;
          }
        }
      }
      if (seen) {
        continue;
      }
      if (separator++) {
        fputs(", ", stdout);
      }
      string(d, stdout, p->strings[op->args[1]], 1);
    }
  }
  puts("]\n}");
}

void driver_declarations(Driver *d, const char *image, const char *types,
                         size_t types_size) {
  char *file = source_alloc(&d->arena, strlen(image) + 6);
  strcpy(file, image);
  strcat(file, ".d.ts");
  FILE *out = fopen(file, "wb");
  if (!out) {
    zx_error("cannot write %s", file);
  }
  ZxProgram *p = &d->runtime->program;
  ZxModule *m = &p->modules[p->root];
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    char *name = zx_to_utf8(d->runtime, p->strings[e->name]);
    if (!strcmp(name, "default")) {
      fputs("declare const _default: ", out);
      string(d, out, p->strings[e->signature], 0);
      fputs(";\nexport default _default;\n", out);
    } else {
      fprintf(out, "export declare const %s: ", name);
      string(d, out, p->strings[e->signature], 0);
      fputs(";\n", out);
    }
    free(name);
  }
  if ((types_size && fwrite(types, 1, types_size, out) != types_size) || fclose(out)) {
    zx_error("cannot finish %s", file);
  }
}
