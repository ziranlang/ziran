#include "type_views.h"
#include "type_records.h"
#include <stdlib.h>
#include <string.h>

#define TYPE_RECORD_TAG_MASK 0xffffu

static uint32_t function_properties(ZxProgram *p, uint32_t at) {
  uint32_t flags_at = at + 3 + p->descriptors[at + 1];
  uint32_t flags = p->descriptors[flags_at];
  return flags & ZX_TYPE_FN_PROPERTIES
             ? p->descriptors[flags_at + 1 + !!(flags & ZX_TYPE_FN_PARAM_FLAGS)]
             : UINT32_MAX;
}

/* One named record in the collected set: the entry offset it was captured
 * from, its interned name and its tag (an interface or a type alias).
 * NAMED edges register names without records, which only the TypeScript
 * and Python views alias to unknown. */
typedef struct {
  char *name;
  uint32_t at;
  uint32_t tag;
} NamedRecord;

typedef struct {
  ZxRuntime *runtime;
  ZxProgram *p;
  unsigned char *seen; /* by word offset */
  NamedRecord *records;
  char *refs; /* NAMED-referenced names, NUL-joined */
  size_t refs_length, refs_capacity;
  uint32_t count, capacity;
  int callable, any, literal, protocol; /* Python stub import needs */
} Views;

static void *grow(void *data, size_t count, size_t width) {
  void *p = realloc(data, count * width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static char *view_text(Views *v, uint32_t index) {
  return zx_to_utf8(v->runtime, v->p->strings[index]);
}

static void note_ref(Views *v, uint32_t index) {
  char *name = view_text(v, index);
  size_t length = strlen(name);
  if (v->refs_length + length + 1 > v->refs_capacity) {
    v->refs_capacity = v->refs_length + length + 1;
    v->refs = grow(v->refs, v->refs_capacity, 1);
  }
  memcpy(v->refs + v->refs_length, name, length + 1);
  v->refs_length += length + 1;
  free(name);
}

static NamedRecord *find_record(Views *v, const char *name) {
  for (uint32_t i = 0; i < v->count; i++) {
    if (!strcmp(v->records[i].name, name)) {
      return &v->records[i];
    }
  }
  return NULL;
}

static int dangling(Views *v, const char *name) {
  if (!v->refs) {
    return 0;
  }
  for (size_t at = 0; at < v->refs_length; at += strlen(v->refs + at) + 1) {
    if (!strcmp(v->refs + at, name)) {
      return !find_record(v, name);
    }
  }
  return 0;
}

static void collect(Views *v, uint32_t at, int nested) {
  ZxProgram *p = v->p;
  if (at >= p->descriptor_words || v->seen[at]) {
    return;
  }
  v->seen[at] = 1;
  switch (p->descriptors[at] & TYPE_RECORD_TAG_MASK) {
  case ZX_TYPE_SCALAR: {
    uint32_t kind = p->descriptors[at + 1];
    /* The Python stub reads every kind outside its primitive set as Any. */
    v->any |= kind > 3 && kind != 7 && kind != 12;
    return;
  }
  case ZX_TYPE_ARRAY:
    collect(v, p->descriptors[at + 1], 1);
    return;
  case ZX_TYPE_OBJECT: {
    uint32_t name = p->descriptors[at + 1];
    if (name != UINT32_MAX) {
      char *text = view_text(v, name);
      if (!find_record(v, text)) {
        if (v->count == v->capacity) {
          v->capacity = v->capacity ? v->capacity * 2 : 8;
          v->records = grow(v->records, v->capacity, sizeof *v->records);
        }
        v->records[v->count++] = (NamedRecord){text, at, ZX_TYPE_OBJECT};
      } else {
        free(text);
      }
    }
    v->any = 1;
    for (uint32_t k = 0, count = p->descriptors[at + 2]; k < count; k++) {
      collect(v, p->descriptors[at + 3 + 3 * k + 1], 1);
    }
    return;
  }
  case ZX_TYPE_ALIAS: {
    uint32_t name = p->descriptors[at + 1];
    if (name != UINT32_MAX && name < p->string_count) {
      char *text = view_text(v, name);
      if (!find_record(v, text)) {
        if (v->count == v->capacity) {
          v->capacity = v->capacity ? v->capacity * 2 : 8;
          v->records = grow(v->records, v->capacity, sizeof *v->records);
        }
        v->records[v->count++] = (NamedRecord){text, at, ZX_TYPE_ALIAS};
      } else {
        free(text);
      }
    }
    collect(v, p->descriptors[at + 2], nested);
    return;
  }
  case ZX_TYPE_LITERAL:
    v->literal = 1;
    return;
  case ZX_TYPE_FUNCTION: {
    v->callable |= nested;
    for (uint32_t k = 0, count = p->descriptors[at + 1]; k <= count; k++) {
      collect(v, p->descriptors[at + 2 + k], 1);
    }
    uint32_t properties = function_properties(p, at);
    if (properties != UINT32_MAX) {
      v->protocol = 1;
      collect(v, properties, 1);
    }
    return;
  }
  case ZX_TYPE_UNION:
    for (uint32_t k = 0, count = p->descriptors[at + 1]; k < count; k++) {
      collect(v, p->descriptors[at + 2 + k], nested);
    }
    return;
  case ZX_TYPE_NAMED:
    note_ref(v, p->descriptors[at + 1]);
    v->any = 1;
    return;
  default:
    v->any = 1;
  }
}

/* Collects the named records reachable from the root module's typed
 * exports, plus any extra roots the caller passes (a C module's declared
 * public types, which print even when no export references them).
 * Returns 0 for a program without descriptors. */
static int view_start(Views *v, ZxRuntime *runtime, const uint32_t *roots,
                      uint32_t root_count) {
  ZxProgram *p = &runtime->program;
  *v = (Views){.runtime = runtime, .p = p};
  if (!p->descriptor_words || p->root >= p->module_count) {
    return 0;
  }
  ZxModule *m = &p->modules[p->root];
  int typed = 0;
  for (uint32_t i = 0; i < m->export_count; i++) {
    typed |= m->exports[i].descriptor != UINT32_MAX;
  }
  if (!typed && !root_count) {
    return 0;
  }
  v->seen = calloc(p->descriptor_words, 1);
  if (!v->seen) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < m->export_count; i++) {
    if (m->exports[i].descriptor != UINT32_MAX) {
      collect(v, m->exports[i].descriptor, 0);
    }
  }
  for (uint32_t i = 0; i < root_count; i++) {
    collect(v, roots[i], 0);
  }
  return 1;
}

static void view_finish(Views *v) {
  for (uint32_t i = 0; i < v->count; i++) {
    free(v->records[i].name);
  }
  free(v->records);
  free(v->refs);
  free(v->seen);
}

/* ---------- TypeScript ---------- */

static void ts_type(Views *v, uint32_t at, FILE *out);

/* A member named `new` with a function type renders as the construct
   signature TypeScript requires for newable values. */
static void ts_construct(Views *v, uint32_t at, FILE *out) {
  ZxProgram *p = v->p;
  uint32_t count = p->descriptors[at + 1];
  uint32_t flags = p->descriptors[at + 3 + count];
  uint32_t pflags = (flags & ZX_TYPE_FN_PARAM_FLAGS)
                        ? p->descriptors[at + 4 + count]
                        : 0;
  fputc('(', out);
  for (uint32_t k = 0; k < count; k++) {
    if (k) {
      fputs(", ", out);
    }
    fprintf(out, "arg%u%s: ", k, pflags & (1u << k) ? "?" : "");
    ts_type(v, p->descriptors[at + 2 + k], out);
  }
  if (flags & 2) {
    if (count) {
      fputs(", ", out);
    }
    fputs("...args: any[]", out);
  }
  fputs("): ", out);
  ts_type(v, p->descriptors[at + 2 + count], out);
}

static void ts_type(Views *v, uint32_t at, FILE *out) {
  ZxProgram *p = v->p;
  if (at >= p->descriptor_words) {
    fputs("unknown", out);
    return;
  }
  switch (p->descriptors[at] & TYPE_RECORD_TAG_MASK) {
  case ZX_TYPE_SCALAR:
    switch (p->descriptors[at + 1]) {
    case 0: fputs("void", out); break;
    case 1: fputs("number", out); break;
    case 2: fputs("boolean", out); break;
    case 3: fputs("string", out); break;
    case 7: fputs("null", out); break;
    case 11: fputs("Promise<unknown>", out); break;
    case 12: fputs("Uint8Array", out); break;
    case ZX_TYPE_UNDEFINED: fputs("undefined", out); break;
    case ZX_TYPE_TOP: fputs("unknown", out); break;
    default:
      /* The opaque scalar: a dynamic value crossing the boundary. The
         editor view reads it as any, matching the in-memory contract. */
      fputs("any", out);
    }
    return;
  case ZX_TYPE_ARRAY: {
    uint32_t element = p->descriptors[at + 1];
    int paren = element < p->descriptor_words &&
                (p->descriptors[element] & TYPE_RECORD_TAG_MASK) == ZX_TYPE_UNION;
    if (paren) {
      fputc('(', out);
    }
    ts_type(v, element, out);
    if (paren) {
      fputc(')', out);
    }
    fputs("[]", out);
    return;
  }
  case ZX_TYPE_OBJECT: {
    uint32_t name = p->descriptors[at + 1];
    if (name != UINT32_MAX) {
      char *text = view_text(v, name);
      fputs(find_record(v, text) ? text : "unknown", out);
      free(text);
      return;
    }
    fputs("{ ", out);
    for (uint32_t k = 0, count = p->descriptors[at + 2], at2 = at + 3; k < count;
         k++, at2 += 3) {
      if (k) {
        fputs("; ", out);
      }
      char *field = view_text(v, p->descriptors[at2]);
      uint32_t member = p->descriptors[at2 + 1];
      int construct = !strcmp(field, "new") &&
                      member < p->descriptor_words &&
                      (p->descriptors[member] & TYPE_RECORD_TAG_MASK) ==
                          ZX_TYPE_FUNCTION;
      int indexer = field[0] == '[';
      if (!indexer && (p->descriptors[at2 + 2] & 2)) {
        fputs("readonly ", out);
      }
      fputs(field, out);
      free(field);
      if (construct) {
        /* A member named `new` with a function type renders as the
           construct signature TypeScript expects for newable values. */
        ts_construct(v, member, out);
        continue;
      }
      fputs(indexer ? ": " : p->descriptors[at2 + 2] & 1 ? "?: " : ": ", out);
      ts_type(v, member, out);
    }
    fputs(" }", out);
    return;
  }
  case ZX_TYPE_FUNCTION: {
    uint32_t count = p->descriptors[at + 1];
    uint32_t flags = p->descriptors[at + 3 + count];
    uint32_t pflags = (flags & ZX_TYPE_FN_PARAM_FLAGS)
                          ? p->descriptors[at + 4 + count]
                          : 0;
    uint32_t properties = function_properties(p, at);
    if (properties != UINT32_MAX) {
      fputc('(', out);
    }
    fputc('(', out);
    for (uint32_t k = 0; k < count; k++) {
      if (k) {
        fputs(", ", out);
      }
      fprintf(out, "arg%u%s: ", k, pflags & (1u << 1u * k) ? "?" : "");
      ts_type(v, p->descriptors[at + 2 + k], out);
    }
    if (flags & 2) {
      /* The packed-arguments bit: the callable accepts any count. */
      if (count) {
        fputs(", ", out);
      }
      fputs("...args: any[]", out);
    }
    fputs(") => ", out);
    ts_type(v, p->descriptors[at + 2 + count], out);
    if (properties != UINT32_MAX) {
      fputs(") & ", out);
      ts_type(v, properties, out);
    }
    return;
  }
  case ZX_TYPE_UNION:
    for (uint32_t k = 0, count = p->descriptors[at + 1], at2 = at + 2; k < count;
         k++, at2++) {
      if (k) {
        fputs(" | ", out);
      }
      uint32_t member = p->descriptors[at2];
      int fn_member = member < p->descriptor_words &&
                      (p->descriptors[member] & TYPE_RECORD_TAG_MASK) ==
                          ZX_TYPE_FUNCTION;
      if (fn_member) {
        /* A function-typed union member needs its own parentheses, or the
           trailing members read as its return type. */
        fputc('(', out);
        ts_type(v, member, out);
        fputc(')', out);
      } else {
        ts_type(v, member, out);
      }
    }
    return;
  case ZX_TYPE_NAMED: {
    char *text = view_text(v, p->descriptors[at + 1]);
    fputs(find_record(v, text) ? text : "unknown", out);
    free(text);
    return;
  }
  case ZX_TYPE_ALIAS: {
    char *text = view_text(v, p->descriptors[at + 1]);
    fputs(text, out);
    free(text);
    return;
  }
  case ZX_TYPE_LITERAL: {
    char *text = view_text(v, p->descriptors[at + 2]);
    if (p->descriptors[at + 1] == 3) {
      fputc('"', out);
      fputs(text, out);
      fputc('"', out);
    } else {
      fputs(text, out);
    }
    free(text);
    return;
  }
  default:
    fputs("unknown", out);
  }
}

/* A JS reserved word cannot carry an export declaration; the editor view
   aliases it through a valid binding name. */
static int reserved_word(const char *name) {
  static const char *words[] = {
      "await",      "break",     "case",      "catch",    "class",   "const",
      "continue",   "debugger",  "default",   "delete",   "do",      "else",
      "enum",       "export",    "extends",   "false",    "finally", "for",
      "function",   "if",        "import",    "in",       "instanceof", "new",
      "null",       "return",    "super",     "switch",   "this",    "throw",
      "true",       "try",       "typeof",    "var",      "void",    "while",
      "with",       "yield",     "let",       "static",   "implements", "interface",
      "package",    "private",   "protected", "public",   NULL};
  for (int k = 0; words[k]; k++) {
    if (!strcmp(name, words[k])) {
      return 1;
    }
  }
  return 0;
}

void type_views_ts(ZxRuntime *runtime, FILE *out) {
  type_views_ts_roots(runtime, out, NULL, 0);
}

void type_views_ts_roots(ZxRuntime *runtime, FILE *out, const uint32_t *roots,
                         uint32_t root_count) {
  Views v;
  if (!view_start(&v, runtime, roots, root_count)) {
    return;
  }
  ZxProgram *p = v.p;
  ZxModule *m = &p->modules[p->root];
  fputs("// Generated from the ZX01 image descriptor table.\n", out);
  for (uint32_t i = 0; i < v.count; i++) {
    if (v.records[i].tag == ZX_TYPE_ALIAS) {
      fprintf(out, "export type %s = ", v.records[i].name);
      ts_type(&v, p->descriptors[v.records[i].at + 2], out);
      fputs(";\n", out);
      continue;
    }
    fprintf(out, "export interface %s {\n", v.records[i].name);
    uint32_t at = v.records[i].at;
    for (uint32_t k = 0, count = p->descriptors[at + 2], at2 = at + 3; k < count;
         k++, at2 += 3) {
      char *field = view_text(&v, p->descriptors[at2]);
      uint32_t member = p->descriptors[at2 + 1];
      int construct = !strcmp(field, "new") &&
                      member < p->descriptor_words &&
                      (p->descriptors[member] & TYPE_RECORD_TAG_MASK) ==
                          ZX_TYPE_FUNCTION;
      int indexer = field[0] == '[';
      fprintf(out, "  ");
      if (construct) {
        /* A member named `new` with a function type renders as the
           construct signature TypeScript expects for newable values. */
        fprintf(out, "new ");
        ts_construct(&v, member, out);
      } else {
        fprintf(out, "%s%s%s", p->descriptors[at2 + 2] & 2 ? "readonly " : "",
                field, indexer ? "" : p->descriptors[at2 + 2] & 1 ? "?" : "");
        fputs(": ", out);
        ts_type(&v, member, out);
      }
      free(field);
      fputs(";\n", out);
    }
    fputs("}\n", out);
  }
  size_t at = 0;
  while (v.refs && at < v.refs_length) {
    size_t length = strlen(v.refs + at);
    if (dangling(&v, v.refs + at)) {
      fprintf(out, "export type %.*s = unknown;\n", (int)length, v.refs + at);
    }
    at += length + 1;
  }
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    if (e->descriptor == UINT32_MAX || e->descriptor >= p->descriptor_words) {
      continue;
    }
    char *name = view_text(&v, e->name);
    int reserved = reserved_word(name);
    if ((p->descriptors[e->descriptor] & TYPE_RECORD_TAG_MASK) == ZX_TYPE_FUNCTION &&
        function_properties(p, e->descriptor) == UINT32_MAX) {
      uint32_t at = e->descriptor, count = p->descriptors[at + 1];
      uint32_t flags = p->descriptors[at + 3 + count];
      int packed = flags & 2;
      uint32_t pflags = (flags & ZX_TYPE_FN_PARAM_FLAGS)
                            ? p->descriptors[at + 4 + count]
                            : 0;
      if (reserved) {
        fprintf(out, "declare const _kw_%s: (", name);
      } else {
        fprintf(out, "export declare function %s(", name);
      }
      for (uint32_t k = 0; k < count; k++) {
        if (k) {
          fputs(", ", out);
        }
        fprintf(out, "arg%u%s: ", k, pflags & (1u << k) ? "?" : "");
        ts_type(&v, p->descriptors[at + 2 + k], out);
      }
      if (packed) {
        /* The packed-arguments bit: the callable accepts any count. */
        if (count) {
          fputs(", ", out);
        }
        fputs("...args: any[]", out);
      }
      fputs(reserved ? ") => " : "): ", out);
      ts_type(&v, p->descriptors[at + 2 + count], out);
      if (reserved) {
        fprintf(out, ";\nexport { _kw_%s as %s };\n", name, name);
      } else {
        fputs(";\n", out);
      }
    } else if (reserved) {
      fprintf(out, "declare const _kw_%s: ", name);
      ts_type(&v, e->descriptor, out);
      fprintf(out, ";\nexport { _kw_%s as %s };\n", name, name);
    } else {
      fprintf(out, "export declare const %s: ", name);
      ts_type(&v, e->descriptor, out);
      fputs(";\n", out);
    }
    free(name);
  }
  view_finish(&v);
}

/* ---------- C ---------- */

static const char *c_type(uint32_t at, ZxProgram *p) {
  if (at >= p->descriptor_words) {
    return "void *";
  }
  uint32_t tag = p->descriptors[at] & TYPE_RECORD_TAG_MASK;
  if (tag == ZX_TYPE_ALIAS) {
    return c_type(p->descriptors[at + 2], p);
  }
  if (tag == ZX_TYPE_LITERAL) {
    return p->descriptors[at + 1] == 1 ? "double" : "const char *";
  }
  if (tag != ZX_TYPE_SCALAR) {
    return "void *";
  }
  switch (p->descriptors[at + 1]) {
  case 0: return "void";
  case 1: return "double";
  case 2: return "int";
  case 3: return "const char *";
  default: return "void *";
  }
}

void type_views_header(ZxRuntime *runtime, FILE *out) {
  Views v;
  if (!view_start(&v, runtime, NULL, 0)) {
    return;
  }
  ZxProgram *p = v.p;
  ZxModule *m = &p->modules[p->root];
  fputs("/* Generated from the ZX01 image descriptor table. Numbers pass as\n"
        "   double, booleans as int and strings as const char *; every other\n"
        "   shape crosses as an opaque handle through the runtime's value\n"
        "   API. */\n#include <stdint.h>\n\n", out);
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    if (e->descriptor == UINT32_MAX || e->descriptor >= p->descriptor_words) {
      continue;
    }
    char *name = view_text(&v, e->name);
    fputs("/* ", out);
    type_records_print(runtime, e->descriptor, out);
    fprintf(out, " */\nextern %s %s(", c_type(e->descriptor, p), name);
    if ((p->descriptors[e->descriptor] & TYPE_RECORD_TAG_MASK) == ZX_TYPE_FUNCTION) {
      uint32_t at = e->descriptor, count = p->descriptors[at + 1];
      uint32_t flags_at = at + 3 + count;
      int packed = flags_at < p->descriptor_words &&
                   (p->descriptors[flags_at] & 2) != 0;
      for (uint32_t k = 0; k < count; k++) {
        if (k) {
          fputs(", ", out);
        }
        fprintf(out, "%s arg%u", c_type(p->descriptors[at + 2 + k], p), k);
      }
      if (packed) {
        /* The packed-arguments bit: the callable accepts any count. */
        fputs(count ? ", ..." : "...", out);
      } else if (!count) {
        fputs("void", out);
      }
    } else {
      fputs("void", out);
    }
    fputs(");\n", out);
    free(name);
  }
  view_finish(&v);
}

/* ---------- Lua ---------- */

void type_views_lua(ZxRuntime *runtime, FILE *out) {
  Views v;
  if (!view_start(&v, runtime, NULL, 0)) {
    return;
  }
  ZxProgram *p = v.p;
  ZxModule *m = &p->modules[p->root];
  fputs("-- Generated from the ZX01 image descriptor table.\n", out);
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    if (e->descriptor == UINT32_MAX || e->descriptor >= p->descriptor_words) {
      continue;
    }
    char *name = view_text(&v, e->name);
    fprintf(out, "-- %s: ", name);
    free(name);
    type_records_print(runtime, e->descriptor, out);
    fputc('\n', out);
  }
  view_finish(&v);
}

/* ---------- Python ---------- */

static void py_type(Views *v, uint32_t at, FILE *out) {
  ZxProgram *p = v->p;
  if (at >= p->descriptor_words) {
    fputs("Any", out);
    return;
  }
  switch (p->descriptors[at] & TYPE_RECORD_TAG_MASK) {
  case ZX_TYPE_SCALAR:
    switch (p->descriptors[at + 1]) {
    case 1: fputs("float", out); break;
    case 2: fputs("bool", out); break;
    case 3: fputs("str", out); break;
    case 0:
    case 7: fputs("None", out); break;
    case 12: fputs("bytes", out); break;
    default: fputs("Any", out);
    }
    return;
  case ZX_TYPE_ARRAY:
    fputs("list[", out);
    py_type(v, p->descriptors[at + 1], out);
    fputc(']', out);
    return;
  case ZX_TYPE_OBJECT: {
    uint32_t name = p->descriptors[at + 1];
    if (name != UINT32_MAX) {
      char *text = view_text(v, name);
      fputs(find_record(v, text) ? text : "Any", out);
      free(text);
      return;
    }
    fputs("dict[str, Any]", out);
    return;
  }
  case ZX_TYPE_FUNCTION: {
    if (function_properties(p, at) != UINT32_MAX) {
      fprintf(out, "_Callable%u", at);
      return;
    }
    uint32_t count = p->descriptors[at + 1];
    uint32_t flags_at = at + 3 + count;
    fputs("Callable[[", out);
    for (uint32_t k = 0; k < count; k++) {
      if (k) {
        fputs(", ", out);
      }
      py_type(v, p->descriptors[at + 2 + k], out);
    }
    if (flags_at < p->descriptor_words && (p->descriptors[flags_at] & 2)) {
      /* The packed-arguments bit: the callable accepts any count. */
      fputs("..., ", out);
    }
    fputs("], ", out);
    py_type(v, p->descriptors[at + 2 + count], out);
    fputc(']', out);
    return;
  }
  case ZX_TYPE_UNION:
    for (uint32_t k = 0, count = p->descriptors[at + 1], at2 = at + 2; k < count;
         k++, at2++) {
      if (k) {
        fputs(" | ", out);
      }
      py_type(v, p->descriptors[at2], out);
    }
    return;
  case ZX_TYPE_NAMED: {
    char *text = view_text(v, p->descriptors[at + 1]);
    fputs(find_record(v, text) ? text : "Any", out);
    free(text);
    return;
  }
  case ZX_TYPE_ALIAS: {
    char *text = view_text(v, p->descriptors[at + 1]);
    fputs(find_record(v, text) ? text : "Any", out);
    free(text);
    return;
  }
  case ZX_TYPE_LITERAL: {
    char *text = view_text(v, p->descriptors[at + 2]);
    fputs("Literal[", out);
    if (p->descriptors[at + 1] == 3) {
      fputc('"', out);
      fputs(text, out);
      fputc('"', out);
    } else if (p->descriptors[at + 1] == 2) {
      /* Python spells its booleans capitalized. */
      fputs(strcmp(text, "false") == 0 ? "False" : "True", out);
    } else {
      fputs(text, out);
    }
    fputc(']', out);
    free(text);
    return;
  }
  default:
    fputs("Any", out);
  }
}

void type_views_python(ZxRuntime *runtime, FILE *out) {
  Views v;
  if (!view_start(&v, runtime, NULL, 0)) {
    return;
  }
  ZxProgram *p = v.p;
  ZxModule *m = &p->modules[p->root];
  fputs("# Generated from the ZX01 image descriptor table.\n", out);
  if (v.count || v.callable || v.any || v.literal || v.protocol) {
    fputs("from typing import ", out);
    int first = 1;
    if (v.callable) {
      fputs("Callable", out);
      first = 0;
    }
    if (v.any) {
      fprintf(out, "%sAny", first ? "" : ", ");
      first = 0;
    }
    if (v.literal) {
      fprintf(out, "%sLiteral", first ? "" : ", ");
      first = 0;
    }
    if (v.count) {
      fprintf(out, "%sTypedDict", first ? "" : ", ");
      first = 0;
    }
    if (v.protocol) {
      fprintf(out, "%sProtocol", first ? "" : ", ");
    }
    fputc('\n', out);
  }
  for (uint32_t i = 0; i < v.count; i++) {
    if (v.records[i].tag == ZX_TYPE_ALIAS) {
      fprintf(out, "\n\n%s = ", v.records[i].name);
      py_type(&v, p->descriptors[v.records[i].at + 2], out);
      continue;
    }
    fprintf(out, "\n\nclass %s(TypedDict):\n", v.records[i].name);
    uint32_t at = v.records[i].at;
    for (uint32_t k = 0, count = p->descriptors[at + 2], at2 = at + 3; k < count;
         k++, at2 += 3) {
      char *field = view_text(&v, p->descriptors[at2]);
      fprintf(out, "    %s: ", field);
      free(field);
      py_type(&v, p->descriptors[at2 + 1], out);
      fputc('\n', out);
    }
  }
  for (uint32_t at = 0; at < p->descriptor_words; at++) {
    if (!v.seen[at] ||
        (p->descriptors[at] & TYPE_RECORD_TAG_MASK) != ZX_TYPE_FUNCTION) {
      continue;
    }
    uint32_t properties = function_properties(p, at);
    if (properties == UINT32_MAX) {
      continue;
    }
    fprintf(out, "\n\nclass _Callable%u(Protocol):\n", at);
    for (uint32_t k = 0, count = p->descriptors[properties + 2]; k < count; k++) {
      uint32_t field_at = properties + 3 + 3 * k;
      char *field = view_text(&v, p->descriptors[field_at]);
      fprintf(out, "    %s: ", field);
      free(field);
      py_type(&v, p->descriptors[field_at + 1], out);
      fputc('\n', out);
    }
    fputs("    def __call__(self", out);
    uint32_t count = p->descriptors[at + 1];
    uint32_t flags = p->descriptors[at + 3 + count];
    uint32_t mask = flags & ZX_TYPE_FN_PARAM_FLAGS ? p->descriptors[at + 4 + count] : 0;
    for (uint32_t k = 0; k < count; k++) {
      fprintf(out, ", arg%u: ", k);
      py_type(&v, p->descriptors[at + 2 + k], out);
      if (k < 32 && (mask & (1u << k))) {
        fputs(" = ...", out);
      }
    }
    if (flags & 2) {
      fputs(", *args: Any", out);
    }
    fputs(") -> ", out);
    py_type(&v, p->descriptors[at + 2 + count], out);
    fputs(": ...\n", out);
  }
  size_t at = 0;
  while (v.refs && at < v.refs_length) {
    size_t length = strlen(v.refs + at);
    if (dangling(&v, v.refs + at)) {
      fprintf(out, "\n\n%.*s: Any = Any\n", (int)length, v.refs + at);
    }
    at += length + 1;
  }
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    if (e->descriptor == UINT32_MAX || e->descriptor >= p->descriptor_words) {
      continue;
    }
    char *name = view_text(&v, e->name);
    if ((p->descriptors[e->descriptor] & TYPE_RECORD_TAG_MASK) == ZX_TYPE_FUNCTION &&
        function_properties(p, e->descriptor) == UINT32_MAX) {
      uint32_t at = e->descriptor, count = p->descriptors[at + 1];
      fprintf(out, "\n\ndef %s(", name);
      for (uint32_t k = 0; k < count; k++) {
        if (k) {
          fputs(", ", out);
        }
        fprintf(out, "arg%u: ", k);
        py_type(&v, p->descriptors[at + 2 + k], out);
      }
      if (at + 3 + count < p->descriptor_words &&
          (p->descriptors[at + 3 + count] & 2)) {
        /* The packed-arguments bit: the callable accepts any count. */
        fputs(count ? ", *args: Any" : "*args: Any", out);
      }
      fputs(") -> ", out);
      py_type(&v, p->descriptors[at + 2 + count], out);
      fputs(": ...\n", out);
    } else {
      fprintf(out, "\n\n%s: ", name);
      py_type(&v, e->descriptor, out);
      fputc('\n', out);
    }
    free(name);
  }
  view_finish(&v);
}
