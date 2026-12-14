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

static const char *type_name(unsigned char type) {
  static const char *const names[] = {"void",  "number", "boolean",  "string",
                                      "array", "object", "function", "null"};
  if (type <= ZX_NULL) {
    return names[type];
  }
  if (type == ZX_RESULT_LUA) {
    return "lua";
  }
  if (type == ZX_RESULT_ASYNC) {
    return "async";
  }
  return "dynamic";
}

static void record_range(const size_t *offsets, uint32_t i, uint32_t count,
                         size_t end) {
  size_t next = i + 1 < count ? offsets[i + 1] : end;
  printf(", \"offset\": %zu, \"size\": %zu", offsets[i], next - offsets[i]);
}

/* Linker IDs and declaration signatures are retained for frontend consumers.
 * Inspection identities describe ZX modules independently of those frontends. */
static void module_identity(Driver *d, uint32_t index) {
  ZxProgram *p = &d->runtime->program;
  char *id = zx_to_utf8(d->runtime, p->strings[p->modules[index].id]);
  const char *suffix = strrchr(id, '.');
  int source = suffix && (!strcmp(suffix, ".ts") || !strcmp(suffix, ".tsx") ||
                          !strcmp(suffix, ".lua") || !strcmp(suffix, ".c"));
  size_t length = source ? (size_t)(suffix - id) : strlen(id);
  char *identity = source_alloc(&d->arena, length + 4);
  memcpy(identity, id, length);
  strcpy(identity + length, source ? ".zx" : "");
  fputs(", \"identity\": ", stdout);
  string(d, stdout, zx_utf8(d->runtime, identity), 1);
  if (suffix && !strcmp(suffix, ".c")) {
    fputs(", \"cSource\": ", stdout);
    string(d, stdout, p->strings[p->modules[index].id], 1);
  }
  free(id);

  unsigned char *seen = calloc(p->string_count ? p->string_count : 1, 1);
  if (!seen) {
    zx_error("out of memory");
  }
  fputs(", \"nativeBindings\": [", stdout);
  int separator = 0;
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *function = &p->functions[i];
    if (function->module != index) {
      continue;
    }
    for (uint32_t j = 0; j < function->length; j++) {
      const ZxInstruction *op = &function->code[j];
      if (op->op != ZX_OP_NATIVE || seen[op->args[1]]) {
        continue;
      }
      seen[op->args[1]] = 1;
      fputs(separator++ ? ", " : "", stdout);
      string(d, stdout, p->strings[op->args[1]], 1);
    }
  }
  fputc(']', stdout);
  free(seen);
}

static void image_details(Driver *d, const ZxImageLayout *layout) {
  ZxProgram *p = &d->runtime->program;
  const char *names[] = {"Header",    "Strings",      "Modules",
                         "Functions", "Entry points", "Resources"};
  size_t positions[] = {0,
                        ZX_IMAGE_HEADER_SIZE,
                        layout->modules,
                        layout->functions,
                        layout->entries,
                        layout->resources,
                        layout->end};
  if (layout->revision == 3) {
    names[1] = "Literals, signatures and imports";
    names[4] = "Resources";
    names[5] = "Entry and locations";
    positions[1] = 16;
    positions[4] = layout->resources;
    positions[5] = layout->entries;
    printf(",\n  \"sha256\": \"%s\", \"blocks\": %u, \"values\": %u", layout->digest,
           layout->blocks, layout->values);
  }
  printf(
      ",\n  \"format\": \"%s\", \"version\": %u, \"strings\": %u,\n  \"sections\": [",
      layout->revision == 3 ? "ZX03" : ZX_IMAGE_MAGIC,
      layout->revision == 3 ? 3 : ZX_IMAGE_VERSION, p->string_count);
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    printf("%s{\"name\": \"%s\", \"offset\": %zu, \"size\": %zu}", i ? ", " : "",
           names[i], positions[i], positions[i + 1] - positions[i]);
  }
  fputs("],\n  \"functionTable\": [", stdout);
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *f = &p->functions[i];
    printf("%s\n    {\"name\": ", i ? "," : "");
    string(d, stdout, p->strings[f->name], 1);
    printf(", \"module\": %u, \"parameters\": [", f->module);
    for (uint32_t j = 0; j < f->arity; j++) {
      printf("%s\"%s\"", j ? ", " : "", type_name(f->parameters[j]));
    }
    printf(
        "], \"result\": \"%s\", \"captures\": %u, \"locals\": %u, \"registers\": %u, "
        "\"instructions\": %u",
        type_name(f->result), f->captures, f->locals, f->registers, f->length);
    record_range(layout->function_offsets, i, p->function_count, positions[4]);
    fputc('}', stdout);
  }
  fputs("\n  ],\n  \"resources\": [", stdout);
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    /* The loader limits MIME types to the ZX ASCII token alphabet. */
    printf("%s{\"mime\": \"%s\", \"offset\": %zu, \"size\": %zu}", i ? ", " : "",
           resource->mime, layout->resource_payloads[i], resource->length);
  }
  fputc(']', stdout);
}

void driver_inspect(Driver *d, const ZxImageLayout *layout) {
  ZxProgram *p = &d->runtime->program;
  fputs("{\n  \"modules\": [", stdout);
  for (uint32_t i = 0; i < p->module_count; i++) {
    ZxModule *m = &p->modules[i];
    fputs(i ? ",\n    {\"id\": " : "\n    {\"id\": ", stdout);
    string(d, stdout, p->strings[m->id], 1);
    module_identity(d, i);
    if (layout) {
      printf(", \"init\": %u, \"slots\": %u", m->init, m->slots);
      record_range(layout->module_offsets, i, p->module_count, layout->functions);
    }
    fputs(", \"exports\": [", stdout);
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      fputs(j ? ", {\"name\": " : "{\"name\": ", stdout);
      string(d, stdout, p->strings[e->name], 1);
      fputs(", \"type\": ", stdout);
      string(d, stdout, p->strings[e->signature], 1);
      printf(", \"slot\": %u, \"kind\": \"%s\"", e->slot, type_name(e->type));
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
  fputc(']', stdout);
  if (layout) {
    image_details(d, layout);
  }
  puts("\n}");
}

void driver_declarations(Driver *d, const char *image, const char *types,
                         size_t types_size) {
  char *file = source_alloc(&d->arena, strlen(image) + 6);
  strcpy(file, image);
  strcat(file, ".d.ts");
  FILE *out = host_fopen(file, "wb");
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
