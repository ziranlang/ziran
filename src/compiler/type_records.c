/* Language-neutral public type descriptors for typed exports.
 *
 * One capture pass mirrors the TypeScript declaration walk in interface.c
 * over the same frontend Type* trees, so both agree on what is public. The
 * output is a flat word table on the ZX program: interned descriptors the
 * image can carry beside each export in any consumer language. Capture
 * never fails a build; a type the vocabulary cannot express becomes
 * UNKNOWN and the TypeScript text stays the accept/reject gate. */
#include "type_records.h"
#include "frontend.h"
#include <stdlib.h>
#include <string.h>

#define TYPE_RECORD_MAX_DEPTH 128
#define TYPE_RECORD_TAG_MASK 0xffffu

/* Capture map: descriptor entries dedupe by their exact word sequence.
 * A builder marks its position, emits one entry's words, and interns from
 * the mark; nested children intern the same way and restore the mark, so a
 * parent's half-built sequence never mixes with a child's words. */
struct TypeRecorder {
  ZxProgram *p;
  SourceModule *module;
  uint32_t *offsets;
  uint32_t *lens;
  uint32_t entries, entries_capacity;
  uint32_t count_base; /* entries merged from imported images before capture */
  uint32_t *slots; /* descriptor ordinal + 1, 0 = empty */
  uint32_t slot_count;
  uint32_t *pending;
  uint32_t pending_count, pending_capacity;
};

static void *grow(void *data, size_t count, size_t width) {
  if (count > SIZE_MAX / width) {
    zx_error("source size overflow");
  }
  void *p = realloc(data, count * width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static void emit(TypeRecorder *r, uint32_t word) {
  if (r->pending_count == r->pending_capacity) {
    r->pending_capacity = r->pending_capacity ? r->pending_capacity * 2 : 16;
    r->pending = grow(r->pending, r->pending_capacity, sizeof *r->pending);
  }
  r->pending[r->pending_count++] = word;
}

static uint32_t words_hash(const uint32_t *w, uint32_t n) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < n; i++) {
    h ^= w[i];
    h *= 16777619u;
  }
  return h;
}

static void rehash(TypeRecorder *r) {
  free(r->slots);
  r->slot_count *= 2;
  r->slots = calloc(r->slot_count, sizeof *r->slots);
  if (!r->slots) {
    zx_error("out of memory");
  }
  for (uint32_t ord = 0; ord < r->entries; ord++) {
    uint32_t at = words_hash(r->p->descriptors + r->offsets[ord], r->lens[ord]) &
                  (r->slot_count - 1);
    while (r->slots[at]) {
      at = (at + 1) & (r->slot_count - 1);
    }
    r->slots[at] = ord + 1;
  }
}

/* Interns pending[mark..] as one entry and restores the mark, whether the
 * sequence was already present or appended. */
static uint32_t intern_at(TypeRecorder *r, uint32_t mark) {
  ZxProgram *p = r->p;
  uint32_t n = r->pending_count - mark;
  uint32_t *seq = r->pending + mark;
  uint32_t at = words_hash(seq, n) & (r->slot_count - 1);
  while (r->slots[at]) {
    uint32_t ord = r->slots[at] - 1;
    if (r->lens[ord] == n &&
        !memcmp(p->descriptors + r->offsets[ord], seq, n * sizeof *seq)) {
      r->pending_count = mark;
      return r->offsets[ord];
    }
    at = (at + 1) & (r->slot_count - 1);
  }
  if (r->entries == r->entries_capacity) {
    r->entries_capacity = r->entries_capacity ? r->entries_capacity * 2 : 64;
    r->offsets = grow(r->offsets, r->entries_capacity, sizeof *r->offsets);
    r->lens = grow(r->lens, r->entries_capacity, sizeof *r->lens);
  }
  if (p->descriptor_words + n < p->descriptor_words) {
    zx_error("too many type descriptors");
  }
  p->descriptors = grow(p->descriptors, p->descriptor_words + n, sizeof *p->descriptors);
  memcpy(p->descriptors + p->descriptor_words, seq, n * sizeof *seq);
  uint32_t offset = p->descriptor_words;
  p->descriptor_words += n;
  r->offsets[r->entries] = offset;
  r->lens[r->entries] = n;
  r->slots[at] = ++r->entries;
  r->pending_count = mark;
  if (r->entries * 2 > r->slot_count) {
    rehash(r);
  }
  return offset;
}

static uint32_t scalar(TypeRecorder *r, uint32_t kind) {
  uint32_t mark = r->pending_count;
  emit(r, ZX_TYPE_SCALAR);
  emit(r, kind);
  return intern_at(r, mark);
}

/* The public name of a declaration, mirroring the declaration walk's
 * recursive_name: the node's own text when it is an exported declaration
 * of this module, otherwise the exported type symbol that declares it. */
static const char *named_of(Frontend *f, SourceModule *m, Node *decl) {
  if (!decl) {
    return NULL;
  }
  if (decl->source == &m->source && (decl->flags & F_EXPORT)) {
    return decl->text;
  }
  Scope *scopes[] = {m->scope, m->type_exports};
  for (size_t i = 0; i < 2; i++) {
    for (Symbol *s = scopes[i] ? scopes[i]->symbols : NULL; s; s = s->next) {
      /* C exports can publish types from a separate declaration source. */
      if (s->is_type && (i || (s->declaration->flags & F_EXPORT)) &&
          frontend_resolve(s)->declaration == decl) {
        return s->name;
      }
    }
  }
  return decl->text;
}

static uint32_t named(TypeRecorder *r, Frontend *f, const char *name) {
  if (!name) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  uint32_t mark = r->pending_count;
  emit(r, ZX_TYPE_NAMED);
  emit(r, frontend_name(f, name));
  return intern_at(r, mark);
}

static int seen_contains(Type **seen, size_t depth, Type *t) {
  for (size_t i = 0; i < depth; i++) {
    if (seen[i] == t) {
      return 1;
    }
  }
  return 0;
}

static uint32_t describe(TypeRecorder *, Frontend *, Type *, Type **seen, size_t depth);

static uint32_t object_record(TypeRecorder *r, Frontend *f, Type *t, Type **seen,
                              size_t depth) {
  uint32_t mark = r->pending_count;
  /* A string indexer has no record vocabulary yet; keep the honest unknown. */
  if (t->element) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  uint32_t count = 0;
  for (Symbol *p = t->properties; p; p = p->next) {
    count++;
  }
  int has_name = t->syntax &&
                 (t->syntax->kind == N_INTERFACE || t->syntax->kind == N_TYPE) &&
                 !t->syntax->type_parameters;
  emit(r, ZX_TYPE_OBJECT);
  if (has_name) {
    const char *name = named_of(f, r->module, t->syntax);
    emit(r, name ? frontend_name(f, name) : UINT32_MAX);
  } else {
    emit(r, UINT32_MAX);
  }
  emit(r, count);
  for (Symbol *p = t->properties; p; p = p->next) {
    emit(r, frontend_name(f, p->name));
    emit(r, describe(r, f, p->type, seen, depth));
    emit(r, p->optional ? 1u : 0u);
  }
  return intern_at(r, mark);
}

static uint32_t function_record(TypeRecorder *r, Frontend *f, Type *t, Type **seen,
                                size_t depth) {
  uint32_t mark = r->pending_count;
  emit(r, ZX_TYPE_FUNCTION);
  emit(r, (uint32_t)t->arity);
  for (size_t i = 0; i < t->arity; i++) {
    if (t->rest && i + 1 == t->arity) {
      /* A rest parameter reads as an array of its element type. */
      uint32_t element = describe(r, f, t->parameters[i], seen, depth);
      uint32_t at = r->pending_count;
      emit(r, ZX_TYPE_ARRAY);
      emit(r, element);
      emit(r, intern_at(r, at));
    } else {
      emit(r, describe(r, f, t->parameters[i], seen, depth));
    }
  }
  if (t->predicate || t->assertion) {
    emit(r, scalar(r, ZX_BOOLEAN));
  } else {
    emit(r, describe(r, f, t->result, seen, depth));
  }
  emit(r, t->takes_arguments ? 2u : 0u); /* flags: async stays reserved; bit 1 packs the arguments. */
  return intern_at(r, mark);
}

static uint32_t describe(TypeRecorder *r, Frontend *f, Type *t, Type **seen,
                         size_t depth) {
  if (!t) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  t = frontend_expand_application(f, t);
  Node *decl = t->syntax;
  int class_shape =
      decl && decl->kind == N_TYPE_OBJECT && (decl->flags & F_CLASS) && decl->symbol;
  if (class_shape) {
    decl = decl->symbol->declaration;
  }
  int named_decl = decl && (decl->kind == N_INTERFACE || decl->kind == N_TYPE) &&
                   !decl->type_parameters;
  Node *application = t->scope ? t->scope->owner : NULL;
  /* A recursive generic application keeps its name instead of reopening
   * its argument scope; the arguments ride in a later pass. */
  if (depth && application && application->symbol && application->type_parameters &&
      (application->kind == N_INTERFACE || application->kind == N_TYPE)) {
    if (depth == TYPE_RECORD_MAX_DEPTH) {
      return scalar(r, ZX_TYPE_UNKNOWN);
    }
    return named(r, f, named_of(f, r->module, application));
  }
  /* A named recursive edge refers to the exported declaration beside the
   * value; anything else keeps the honest unknown. */
  if (depth && t->kind == ZX_OBJECT && named_decl) {
    for (Symbol *property = t->properties; property; property = property->next) {
      if (seen_contains(seen, depth, property->type)) {
        return named(r, f, named_of(f, r->module, decl));
      }
    }
  }
  if (seen_contains(seen, depth, t)) {
    if (named_decl) {
      return named(r, f, named_of(f, r->module, decl));
    }
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  if (depth == TYPE_RECORD_MAX_DEPTH) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  seen[depth++] = t;
  if (t->library_name || t->kind == TYPE_BIGINT) {
    if (t->library_name && !strcmp(t->library_name, "Uint8Array")) {
      return scalar(r, ZX_TYPE_BYTES);
    }
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  if (t->numeric_view && t->name) {
    /* Byte arrays are byte sequences; other packed views ride in a later
       pass and read as numbers for now. */
    if (!strcmp(t->name, "Uint8Array")) {
      return scalar(r, ZX_TYPE_BYTES);
    }
    return scalar(r, ZX_NUMBER);
  }
  if (t->kind == ZX_OBJECT && t->collection_arguments) {
    return named(r, f, t->name);
  }
  if (t->kind == TYPE_PROMISE) {
    return scalar(r, ZX_PROMISE);
  }
  if (t->kind == TYPE_NEVER || t->kind == TYPE_SYMBOL || t->kind == TYPE_NON_PRIMITIVE ||
      t->kind == TYPE_ANY || t->kind == TYPE_ELEMENT || t->kind == TYPE_LITERAL) {
    return scalar(r, ZX_TYPE_UNKNOWN);
  }
  if (t->kind == TYPE_UNION) {
    /* Arrays of records produce a left-associated union; walk it exactly
     * like the declaration walk, including the cycle stop. */
    size_t count = 1;
    Type *slow = t;
    for (Type *part = t; part->kind == TYPE_UNION;) {
      part = part->element;
      if (++count % 2) {
        slow = slow->element;
      }
      if (slow == part) {
        return scalar(r, ZX_TYPE_UNKNOWN);
      }
    }
    Type *pair[2];
    Type **members = count == 2 ? pair : grow(NULL, count, sizeof *members);
    Type *walk = t;
    for (size_t i = count - 1; i; i--) {
      members[i] = walk->result;
      walk = walk->element;
    }
    members[0] = walk;
    uint32_t mark = r->pending_count;
    emit(r, ZX_TYPE_UNION);
    emit(r, (uint32_t)count);
    for (size_t i = 0; i < count; i++) {
      emit(r, describe(r, f, members[i], seen, depth));
    }
    uint32_t at = intern_at(r, mark);
    if (members != pair) {
      free(members);
    }
    return at;
  }
  if (t->kind == ZX_ARRAY) {
    if (t->syntax && t->syntax->kind == N_TYPE_TUPLE) {
      /* Tuples carry no positional vocabulary yet: their sound reading is
       * an array of the union of the element types. */
      size_t count = 0;
      for (Node *item = t->syntax->items; item; item = item->next) {
        count++;
      }
      if (!count) {
        return scalar(r, ZX_TYPE_UNKNOWN);
      }
      Type **items = grow(NULL, count, sizeof *items);
      size_t i = 0;
      for (Node *item = t->syntax->items; item; item = item->next) {
        items[i++] = item->type;
      }
      uint32_t element;
      if (count == 1) {
        element = describe(r, f, items[0], seen, depth);
      } else {
        uint32_t mark = r->pending_count;
        emit(r, ZX_TYPE_UNION);
        emit(r, (uint32_t)count);
        for (i = 0; i < count; i++) {
          emit(r, describe(r, f, items[i], seen, depth));
        }
        element = intern_at(r, mark);
      }
      free(items);
      uint32_t mark = r->pending_count;
      emit(r, ZX_TYPE_ARRAY);
      emit(r, element);
      return intern_at(r, mark);
    }
    /* Array augmentation fields (`Array<T> & {...}`) have no vocabulary. */
    uint32_t mark = r->pending_count;
    emit(r, ZX_TYPE_ARRAY);
    emit(r, describe(r, f, t->element, seen, depth));
    return intern_at(r, mark);
  }
  if (t->kind == ZX_OBJECT) {
    return object_record(r, f, t, seen, depth);
  }
  if (t->kind == ZX_FUNCTION) {
    Symbol *members = t->properties && t->properties->declaration ? t->properties : NULL;
    if (!t->next && !members) {
      return function_record(r, f, t, seen, depth);
    }
    /* Overloads become a union of their signatures. Call-signature
     * members have no vocabulary in this pass. */
    size_t count = 0;
    for (Type *fn = t; fn; fn = fn->next) {
      count++;
    }
    uint32_t mark = r->pending_count;
    emit(r, ZX_TYPE_UNION);
    emit(r, (uint32_t)count);
    for (Type *fn = t; fn; fn = fn->next) {
      emit(r, function_record(r, f, fn, seen, depth));
    }
    return intern_at(r, mark);
  }
  if (t->kind == ZX_VOID && t->name) {
    return scalar(r, ZX_VOID);
  }
  if (t->kind <= ZX_PROMISE) {
    return scalar(r, (uint32_t)t->kind);
  }
  return scalar(r, ZX_TYPE_UNKNOWN);
}

TypeRecorder *type_records_start(ZxRuntime *runtime) {
  TypeRecorder *r = calloc(1, sizeof *r);
  if (!r) {
    zx_error("out of memory");
  }
  r->p = &runtime->program;
  r->count_base = r->p->descriptor_count;
  r->slot_count = 256;
  r->slots = calloc(r->slot_count, sizeof *r->slots);
  if (!r->slots) {
    zx_error("out of memory");
  }
  return r;
}

/* Entries are self-delimiting by tag, so one sequential walk covers the
   table. Returns the next entry's offset, 0 when the table ends or a
   validated reader would never have produced the shape. */
static uint32_t entry_next(ZxProgram *p, uint32_t at) {
  if (at + 2 > p->descriptor_words) {
    return 0;
  }
  uint32_t next;
  switch (p->descriptors[at] & TYPE_RECORD_TAG_MASK) {
  case ZX_TYPE_OBJECT:
    next = at + 3 + 3 * p->descriptors[at + 2];
    break;
  case ZX_TYPE_NAMED:
  case ZX_TYPE_SCALAR:
  case ZX_TYPE_ARRAY:
    next = at + 2;
    break;
  case ZX_TYPE_FUNCTION:
    next = at + 4 + p->descriptors[at + 1];
    break;
  case ZX_TYPE_UNION:
    next = at + 2 + p->descriptors[at + 1];
    break;
  default:
    return 0;
  }
  return next > at && next <= p->descriptor_words ? next : 0;
}

/* Visits every word position that carries a string index, in table order,
   so the linker can rebase them and imports can remap them without
   parsing descriptors again. UINT32_MAX positions (anonymous records)
   pass through their callers. */
static void walk_string_refs(ZxProgram *p, void *ctx, void (*visit)(void *, uint32_t)) {
  uint32_t at = 0;
  for (;;) {
    if (at + 2 > p->descriptor_words) {
      return;
    }
    uint32_t tag = p->descriptors[at] & TYPE_RECORD_TAG_MASK;
    if (tag == ZX_TYPE_OBJECT) {
      visit(ctx, at + 1);
      for (uint32_t k = 0, count = p->descriptors[at + 2], next = at + 3;
           k < count && next + 3 <= p->descriptor_words; k++, next += 3) {
        visit(ctx, next);
      }
    } else if (tag == ZX_TYPE_NAMED) {
      visit(ctx, at + 1);
    }
    uint32_t next = entry_next(p, at);
    if (!next) {
      return;
    }
    at = next;
  }
}

static void record_ref(void *ctx, uint32_t pos) {
  ZxProgram *p = ctx;
  p->descriptor_strings = grow(p->descriptor_strings, p->descriptor_string_count + 1,
                               sizeof *p->descriptor_strings);
  p->descriptor_strings[p->descriptor_string_count++] = pos;
}

/* One walk over the finished table, recording the word positions that
   carry string indices so the linker can rebase them without parsing
   descriptors again. */
static void record_string_refs(ZxProgram *p) {
  if (!p->descriptor_words) {
    return;
  }
  walk_string_refs(p, p, record_ref);
}

void type_records_finish(TypeRecorder *r) {
  if (!r) {
    return;
  }
  r->p->descriptor_count = r->count_base + r->entries;
  record_string_refs(r->p);
  free(r->offsets);
  free(r->lens);
  free(r->slots);
  free(r->pending);
  free(r);
}

uint32_t type_records_export(TypeRecorder *r, Frontend *f, SourceModule *m, Type *t,
                             Node *node) {
  (void)node;
  r->module = m;
  if (!t) {
    return UINT32_MAX;
  }
  Type *seen[TYPE_RECORD_MAX_DEPTH];
  return describe(r, f, t, seen, 0);
}

/* The dump mirrors the table a reader would walk: every entry is
   self-delimiting by tag, so sequential parsing needs no side table. */
static const char *scalar_name(uint32_t kind) {
  static const char *names[] = {"void",    "number",   "boolean", "string", "array",
                                "object",  "function", "null",    "cell",   "userdata",
                                "table",   "promise",  "bytes",   "unknown"};
  return kind < sizeof names / sizeof *names ? names[kind] : "invalid";
}

/* Descriptor names are identifiers, but the table is untrusted input: JSON
   consumers get escaping at the only free-text positions of a record. */
static void json_text(FILE *out, const char *text) {
  for (const unsigned char *c = (const unsigned char *)text; *c; c++) {
    if (*c == '"' || *c == '\\') {
      fprintf(out, "\\%c", *c);
    } else if (*c < 0x20) {
      fprintf(out, "\\u%04x", *c);
    } else {
      fputc(*c, out);
    }
  }
}

static void print_record(ZxRuntime *runtime, ZxProgram *p, uint32_t at, FILE *out,
                         int depth) {
  if (depth > 32 || at >= p->descriptor_words) {
    fputs("?", out);
    return;
  }
  uint32_t tag = p->descriptors[at] & TYPE_RECORD_TAG_MASK;
  uint32_t left = p->descriptor_words - at;
  char *text;
  switch (tag) {
  case ZX_TYPE_SCALAR:
    if (left < 2) {
      fputs("?", out);
      return;
    }
    fputs(scalar_name(p->descriptors[at + 1]), out);
    return;
  case ZX_TYPE_ARRAY:
    if (left < 2) {
      fputs("?", out);
      return;
    }
    fputc('[', out);
    print_record(runtime, p, p->descriptors[at + 1], out, depth + 1);
    fputc(']', out);
    return;
  case ZX_TYPE_NAMED:
    if (left < 2 || p->descriptors[at + 1] >= p->string_count) {
      fputs("?", out);
      return;
    }
    text = zx_to_utf8(runtime, p->strings[p->descriptors[at + 1]]);
    json_text(out, text);
    free(text);
    return;
  case ZX_TYPE_OBJECT: {
    if (left < 3) {
      fputs("?", out);
      return;
    }
    uint32_t name = p->descriptors[at + 1], count = p->descriptors[at + 2];
    if (name != UINT32_MAX && name < p->string_count) {
      text = zx_to_utf8(runtime, p->strings[name]);
      json_text(out, text);
      free(text);
      fputc(' ', out);
    }
    fputs("{ ", out);
    uint32_t at2 = at + 3;
    for (uint32_t i = 0; i < count && at2 + 3 <= p->descriptor_words; i++) {
      if (i) {
        fputs(", ", out);
      }
      uint32_t field = p->descriptors[at2];
      if (field < p->string_count) {
        text = zx_to_utf8(runtime, p->strings[field]);
        json_text(out, text);
        free(text);
      } else {
        fputs("?", out);
      }
      if (p->descriptors[at2 + 2] & 1) {
        fputs("?: ", out);
      } else {
        fputs(": ", out);
      }
      print_record(runtime, p, p->descriptors[at2 + 1], out, depth + 1);
      at2 += 3;
    }
    fputs(" }", out);
    return;
  }
  case ZX_TYPE_FUNCTION: {
    if (left < 2) {
      fputs("?", out);
      return;
    }
    uint32_t count = p->descriptors[at + 1];
    uint32_t at2 = at + 2;
    fputc('(', out);
    for (uint32_t i = 0; i < count && at2 < p->descriptor_words; i++) {
      if (i) {
        fputs(", ", out);
      }
      uint32_t param = p->descriptors[at2++];
      print_record(runtime, p, param, out, depth + 1);
    }
    if (at + 3 + count < p->descriptor_words &&
        (p->descriptors[at + 3 + count] & 2)) {
      /* The packed-arguments bit: the callable accepts any count. */
      fputs(count ? ", ...args" : "...args", out);
    }
    fputs(") => ", out);
    if (at2 < p->descriptor_words) {
      print_record(runtime, p, p->descriptors[at2++], out, depth + 1);
    }
    return;
  }
  case ZX_TYPE_UNION: {
    if (left < 2) {
      fputs("?", out);
      return;
    }
    uint32_t count = p->descriptors[at + 1], at2 = at + 2;
    for (uint32_t i = 0; i < count && at2 < p->descriptor_words; i++) {
      if (i) {
        fputs(" | ", out);
      }
      print_record(runtime, p, p->descriptors[at2++], out, depth + 1);
    }
    return;
  }
  default:
    fputs("?", out);
  }
}

void type_records_dump(ZxRuntime *runtime, FILE *out) {
  ZxProgram *p = &runtime->program;
  if (!p->descriptors || p->root >= p->module_count) {
    return;
  }
  ZxModule *m = &p->modules[p->root];
  for (uint32_t i = 0; i < m->export_count; i++) {
    ZxExport *e = &m->exports[i];
    if (e->descriptor == UINT32_MAX) {
      continue;
    }
    fprintf(out, "export %s = ", zx_to_utf8(runtime, p->strings[e->name]));
    print_record(runtime, p, e->descriptor, out, 0);
    fputc('\n', out);
  }
}

void type_records_print(ZxRuntime *runtime, uint32_t descriptor, FILE *out) {
  ZxProgram *p = &runtime->program;
  if (descriptor >= p->descriptor_words) {
    fputs("?", out);
    return;
  }
  print_record(runtime, p, descriptor, out, 0);
}

typedef struct {
  ZxProgram *p;
  uint32_t base;
  uint32_t (*resolve)(void *, uint32_t);
  void *ctx;
} MergeRefs;

static void merge_ref(void *ctx, uint32_t pos) {
  MergeRefs *w = ctx;
  uint32_t *word = &w->p->descriptors[w->base + pos];
  *word = w->resolve(w->ctx, *word);
}

void type_records_merge(ZxProgram *p, ZxProgram *q,
                        uint32_t (*resolve)(void *, uint32_t), void *ctx) {
  if (!q->descriptor_words || !q->descriptors) {
    return;
  }
  if (p->descriptor_words > UINT32_MAX - q->descriptor_words) {
    zx_error("too many type descriptors");
  }
  uint32_t base = p->descriptor_words;
  p->descriptors =
      grow(p->descriptors, base + q->descriptor_words, sizeof *p->descriptors);
  memcpy(p->descriptors + base, q->descriptors,
         q->descriptor_words * sizeof *q->descriptors);
  p->descriptor_count += q->descriptor_count;
  p->descriptor_words = base + q->descriptor_words;
  MergeRefs w = {p, base, resolve, ctx};
  walk_string_refs(p, &w, merge_ref);
}

/* ---------- descriptor reading: import-time type binding ---------- */

/* Rebuilds frontend Types from a descriptor table so a binary import binds
   its types from the image itself, in every source language. Two passes:
   named records register first, so a NAMED edge closes a cycle regardless
   of entry order; then every entry reads fully, memoized by offset. */
struct TypeViews {
  Frontend *f;
  ZxRuntime *runtime;
  ZxProgram *p;
  Type **memo; /* by word offset */
  const char **names;
  Type **named;
  uint32_t named_count, named_capacity;
};

static const char *descriptor_text(TypeViews *r, uint32_t index) {
  char *text = zx_to_utf8(r->runtime, r->p->strings[index]);
  char *copy = source_text(&r->f->arena, text, strlen(text));
  free(text);
  return copy;
}

static Type *read_type(TypeViews *r, uint32_t at);

static Symbol *read_properties(TypeViews *r, uint32_t at, uint32_t count) {
  Symbol *first = NULL, **link = &first;
  for (uint32_t k = 0; k < count; k++) {
    uint32_t at2 = at + 3 + 3 * k;
    Symbol *field = source_alloc(&r->f->arena, sizeof *field);
    *field = (Symbol){.name = descriptor_text(r, r->p->descriptors[at2]),
                      .type = read_type(r, r->p->descriptors[at2 + 1]),
                      .optional = (int)(r->p->descriptors[at2 + 2] & 1)};
    *link = field;
    link = &field->next;
  }
  return first;
}

static Type *read_type(TypeViews *r, uint32_t at) {
  ZxProgram *p = r->p;
  if (at >= p->descriptor_words || r->memo[at]) {
    return at < p->descriptor_words ? r->memo[at] : NULL;
  }
  Type *t = NULL;
  switch (p->descriptors[at] & TYPE_RECORD_TAG_MASK) {
  case ZX_TYPE_SCALAR: {
    uint32_t kind = p->descriptors[at + 1];
    if (kind == ZX_TYPE_BYTES) {
      t = frontend_primitive(r->f, ZX_OBJECT);
      t->library_name = "Uint8Array";
    } else if (kind > ZX_PROMISE) {
      /* The opaque scalar is the dynamic boundary: read it as any. */
      t = frontend_primitive(r->f, TYPE_ANY);
    } else {
      t = frontend_primitive(r->f, (int)kind);
    }
    break;
  }
  case ZX_TYPE_ARRAY:
    t = frontend_primitive(r->f, ZX_ARRAY);
    t->element = read_type(r, p->descriptors[at + 1]);
    break;
  case ZX_TYPE_OBJECT: {
    uint32_t name = p->descriptors[at + 1];
    if (name != UINT32_MAX && name < p->string_count) {
      const char *text = descriptor_text(r, name);
      for (uint32_t i = 0; i < r->named_count && !t; i++) {
        if (!strcmp(r->names[i], text)) {
          t = r->named[i];
        }
      }
    }
    if (!t) {
      t = frontend_primitive(r->f, ZX_OBJECT);
    }
    r->memo[at] = t;
    t->properties = read_properties(r, at, p->descriptors[at + 2]);
    break;
  }
  case ZX_TYPE_FUNCTION: {
    uint32_t count = p->descriptors[at + 1];
    uint32_t flags_at = at + 3 + count;
    int packed = flags_at < p->descriptor_words &&
                 (p->descriptors[flags_at] & 2) != 0;
    t = frontend_primitive(r->f, ZX_FUNCTION);
    if (packed) {
      /* The packed-arguments bit: the callable takes raw arguments of any
         count, matching the source-level inference. */
      t->takes_arguments = 1;
      t->arity = 0;
      t->required = 0;
    } else {
      t->arity = count;
      t->required = count;
    }
    t->parameters = source_alloc(&r->f->arena,
                                 (count ? count : 1) * sizeof *t->parameters);
    for (uint32_t k = 0; k < count; k++) {
      t->parameters[k] = read_type(r, p->descriptors[at + 2 + k]);
    }
    t->result = read_type(r, p->descriptors[at + 2 + count]);
    break;
  }
  case ZX_TYPE_UNION: {
    uint32_t count = p->descriptors[at + 1];
    if (!count) {
      t = frontend_primitive(r->f, TYPE_UNKNOWN);
      break;
    }
    Type **members = malloc(count * sizeof *members);
    if (!members) {
      zx_error("out of memory");
    }
    for (uint32_t k = 0; k < count; k++) {
      members[k] = read_type(r, p->descriptors[at + 2 + k]);
    }
    t = members[0];
    for (uint32_t k = 1; k < count; k++) {
      Type *part = frontend_primitive(r->f, TYPE_UNION);
      part->element = t;
      part->result = members[k];
      t = part;
    }
    free(members);
    break;
  }
  case ZX_TYPE_NAMED: {
    const char *name = descriptor_text(r, p->descriptors[at + 1]);
    for (uint32_t i = 0; i < r->named_count && !t; i++) {
      if (!strcmp(r->names[i], name)) {
        t = r->named[i];
      }
    }
    if (!t) {
      t = frontend_primitive(r->f, TYPE_UNKNOWN);
    }
    break;
  }
  default:
    t = frontend_primitive(r->f, TYPE_UNKNOWN);
  }
  r->memo[at] = t;
  return t;
}

TypeViews *type_records_bind(Frontend *f, ZxRuntime *runtime, Scope *type_exports) {
  ZxProgram *p = &runtime->program;
  TypeViews *r = calloc(1, sizeof *r);
  if (!r) {
    zx_error("out of memory");
  }
  *r = (TypeViews){f,
                   runtime,
                   p,
                   calloc(p->descriptor_words ? p->descriptor_words : 1,
                          sizeof *r->memo),
                   malloc((p->descriptor_count ? p->descriptor_count : 1) *
                          sizeof *r->names),
                   malloc((p->descriptor_count ? p->descriptor_count : 1) *
                          sizeof *r->named)};
  if (!r->memo || !r->names || !r->named) {
    zx_error("out of memory");
  }
  /* Pass one registers every named record so NAMED edges resolve before
     their record entry is read; with a scope, importers can name them. */
  for (uint32_t at = 0; at + 2 <= p->descriptor_words;) {
    if ((p->descriptors[at] & TYPE_RECORD_TAG_MASK) == ZX_TYPE_OBJECT) {
      uint32_t name = p->descriptors[at + 1];
      if (name != UINT32_MAX && name < p->string_count) {
        const char *text = descriptor_text(r, name);
        int known = 0;
        for (uint32_t i = 0; i < r->named_count; i++) {
          known |= !strcmp(r->names[i], text);
        }
        if (!known) {
          Source *source = source_alloc(&f->arena, sizeof *source);
          *source = (Source){"", text, strlen(text), &f->arena};
          Node *node = source_node(source, N_INTERFACE, 0);
          node->text = text;
          /* The name resolution reads the declaration's annotation before it
             reads the symbol's type; give the minted interface a body so the
             descriptor-built record stays the type of its name. */
          node->annotation = source_node(source, N_TYPE_OBJECT, 0);
          Type *record = frontend_primitive(f, ZX_OBJECT);
          record->syntax = node;
          r->names[r->named_count] = text;
          r->named[r->named_count++] = record;
          if (type_exports) {
            Symbol *s = frontend_declare(f, type_exports, text, node, 1);
            s->type = record;
          }
        }
      }
    }
    uint32_t next = entry_next(p, at);
    if (!next) {
      break;
    }
    at = next;
  }
  /* Pass two fills every record: named skeletons get their fields here. */
  for (uint32_t at = 0; at + 2 <= p->descriptor_words;) {
    read_type(r, at);
    uint32_t next = entry_next(p, at);
    if (!next) {
      break;
    }
    at = next;
  }
  return r;
}

Type *type_records_bound(TypeViews *r, uint32_t descriptor) {
  if (descriptor == UINT32_MAX || descriptor >= r->p->descriptor_words) {
    return NULL;
  }
  return read_type(r, descriptor);
}

void type_records_unbind(TypeViews *r) {
  free(r->memo);
  free(r->names);
  free(r->named);
  free(r);
}
