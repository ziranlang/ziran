#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "driver.h"
#include "type_records.h"
#include "type_views.h"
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
  if (type == ZX_RESULT_PACK) {
    return "variadic";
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
static void module_identity(Driver *d, uint32_t index, uint32_t first,
                            const uint32_t *next, uint32_t *seen) {
  ZxProgram *p = &d->runtime->program;
  char *id = zx_to_utf8(d->runtime, p->strings[p->modules[index].id]);
  const char *suffix = strrchr(id, '.');
  int source = suffix && (!strcmp(suffix, ".ts") || !strcmp(suffix, ".tsx") ||
                          !strcmp(suffix, ".lua") || !strcmp(suffix, ".c") ||
                          !strcmp(suffix, ".js") || !strcmp(suffix, ".jsx") ||
                          !strcmp(suffix, ".java") || !strcmp(suffix, ".py"));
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

  fputs(", \"nativeBindings\": [", stdout);
  int separator = 0;
  for (uint32_t id = first; id; id = next[id - 1]) {
    const ZxFunction *function = &p->functions[id - 1];
    for (uint32_t j = 0; j < function->length; j++) {
      const ZxInstruction *op = &function->code[j];
      if (op->op != ZX_OP_NATIVE || seen[op->args[1]] == index + 1) {
        continue;
      }
      seen[op->args[1]] = index + 1;
      fputs(separator++ ? ", " : "", stdout);
      string(d, stdout, p->strings[op->args[1]], 1);
    }
  }
  fputc(']', stdout);
}

static void image_details(Driver *d, const ZxImageLayout *layout) {
  ZxProgram *p = &d->runtime->program;
  const char *names[] = {"Header",    "Literals, signatures and imports",
                         "Modules",   "Functions",
                         "Resources", "Entry and locations"};
  size_t positions[] = {0,
                        ZX_IMAGE_HEADER_SIZE,
                        layout->modules,
                        layout->functions,
                        layout->resources,
                        layout->entries,
                        layout->end};
  printf(",\n  \"sha256\": \"%s\", \"blocks\": %u, \"values\": %u", layout->digest,
         layout->blocks, layout->values);
  printf(",\n  \"format\": \"%s\", \"version\": %u, \"strings\": %u", ZX_IMAGE_MAGIC,
         layout->version ? layout->version : ZX_IMAGE_VERSION, p->string_count);
  if (p->descriptor_count) {
    printf(",\n  \"descriptors\": {\"count\": %u, \"words\": %u}", p->descriptor_count,
           p->descriptor_words);
  }
  fputs(",\n  \"sections\": [", stdout);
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

#include "inspect_graph.h"

/* Wire opcode numbers are fixed; consumers map them to names from
 * instructions.def (tools/zx-opcodes.py derives the same numbering). One
 * histogram per module, so frontend-compiled and native package modules
 * can be measured separately. */
static void op_histogram(const ZxProgram *p) {
  fputs(",\n  \"ops\": [", stdout);
  int separator = 0;
  for (uint32_t m = 0; m < p->module_count; m++) {
    unsigned long long counts[256] = {0}, total = 0;
    for (uint32_t i = 0; i < p->function_count; i++) {
      if (p->functions[i].module != m) {
        continue;
      }
      for (uint32_t j = 0; j < p->functions[i].length; j++) {
        counts[p->functions[i].code[j].op]++;
        total++;
      }
    }
    if (!total) {
      continue;
    }
    printf("%s\n    {\"module\": %u, \"count\": %llu", separator++ ? "," : "", m,
           total);
    for (int value = 0; value < 256; value++) {
      if (counts[value]) {
        printf(", \"%d\": %llu", value, counts[value]);
      }
    }
    fputc('}', stdout);
  }
  fputs("\n  ]", stdout);
}

void driver_inspect(Driver *d, const ZxImageLayout *layout, const unsigned char *graph,
                    int ops) {
  ZxProgram *p = &d->runtime->program;
  /* One-based links keep declaration order. Stamp each binding once per
     module, then reuse the table for the program-wide service list. */
  uint32_t *first = calloc(p->module_count, sizeof *first);
  uint32_t *next = calloc(p->function_count, sizeof *next);
  uint32_t *seen = calloc(p->string_count, sizeof *seen);
  if ((!first && p->module_count) || (!next && p->function_count) ||
      (!seen && p->string_count)) {
    zx_error("out of memory");
  }
  for (uint32_t i = p->function_count; i; i--) {
    uint32_t owner = p->functions[i - 1].module;
    next[i - 1] = first[owner];
    first[owner] = i;
  }
  fputs("{\n  \"modules\": [", stdout);
  for (uint32_t i = 0; i < p->module_count; i++) {
    ZxModule *m = &p->modules[i];
    fputs(i ? ",\n    {\"id\": " : "\n    {\"id\": ", stdout);
    string(d, stdout, p->strings[m->id], 1);
    module_identity(d, i, first[i], next, seen);
    if (layout) {
      printf(", \"init\": %u, \"slots\": %u", m->init, m->slots);
      record_range(layout->module_offsets, i, p->module_count, layout->functions);
    }
    fputs(", \"exports\": [", stdout);
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      fputs(j ? ", {\"name\": " : "{\"name\": ", stdout);
      string(d, stdout, p->strings[e->name], 1);
      printf(", \"slot\": %u, \"kind\": \"%s\"", e->slot, type_name(e->type));
      if (e->descriptor != UINT32_MAX) {
        printf(", \"descriptor\": %u, \"type\": \"", e->descriptor);
        /* Rendered type text carries quotes (string literal unions); escape
           them so the inspection stays valid JSON. open_memstream does not
           exist on Windows, so that build formats through a temporary file,
           exactly like the module's declared types. */
        char *text = NULL;
        size_t length = 0;
#ifndef _WIN32
        FILE *memo = open_memstream(&text, &length);
        if (!memo) {
          zx_error("cannot stage the rendered export type");
        }
        type_records_print(d->runtime, e->descriptor, memo);
        fclose(memo);
#else
        FILE *memo = tmpfile();
        if (!memo) {
          zx_error("cannot stage the rendered export type");
        }
        type_records_print(d->runtime, e->descriptor, memo);
        long size = ftell(memo);
        if (size < 0) {
          zx_error("cannot size the rendered export type");
        }
        fseek(memo, 0, SEEK_SET);
        text = malloc((size_t)size + 1);
        if (!text) {
          zx_error("cannot store the rendered export type");
        }
        length = fread(text, 1, (size_t)size, memo);
        text[length] = 0;
        fclose(memo);
#endif
        for (size_t i = 0; i < length; i++) {
          if (text[i] == '"' || text[i] == '\\') {
            fputc('\\', stdout);
          }
          fputc(text[i], stdout);
        }
        free(text);
        fputc('"', stdout);
      }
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
      if (seen[op->args[1]] == UINT32_MAX) {
        continue;
      }
      seen[op->args[1]] = UINT32_MAX;
      if (separator++) {
        fputs(", ", stdout);
      }
      string(d, stdout, p->strings[op->args[1]], 1);
    }
  }
  fputc(']', stdout);
  if (ops) {
    op_histogram(p);
  }
  free(first);
  free(next);
  free(seen);
  if (layout) {
    image_details(d, layout);
  }
  if (graph) {
    inspect_graph(d, layout, graph);
  }
  puts("\n}");
  if (fflush(stdout) || ferror(stdout)) {
    zx_error("cannot write inspection");
  }
}

/* A built image ships its public types as views generated from the
   descriptor table: TypeScript for editors, a C header, Lua annotations
   and a Python stub. Untyped programs declare nothing. */
void driver_declarations(Driver *d, const char *image) {
  if (!d->runtime->program.descriptor_words) {
    return;
  }
  static const char *const suffixes[] = {".d.ts", ".h", ".lua", ".pyi"};
  void (*const writers[])(ZxRuntime *, FILE *) = {type_views_ts, type_views_header,
                                                  type_views_lua, type_views_python};
  for (size_t i = 0; i < sizeof suffixes / sizeof *suffixes; i++) {
    char *file = source_alloc(&d->arena, strlen(image) + strlen(suffixes[i]) + 1);
    strcpy(file, image);
    strcat(file, suffixes[i]);
    FILE *out = host_fopen(file, "wb");
    if (!out) {
      zx_error("cannot write %s", file);
    }
    writers[i](d->runtime, out);
    if (fclose(out)) {
      zx_error("cannot finish %s", file);
    }
  }
}
