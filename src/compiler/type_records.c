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
#include "c99/c99.h"
#include <stdlib.h>
#include <string.h>

#define TYPE_RECORD_MAX_DEPTH 128
#define TYPE_RECORD_TAG_MASK 0xffffu

/* Capture map: descriptor entries dedupe by their exact word sequence.
 * A builder marks its position, emits one entry's words, and interns from
 * the mark; nested children intern the same way and restore the mark, so a
 * parent's half-built sequence never mixes with a child's words. */
struct TypeRecorder {
  ZxRuntime *runtime;
  ZxProgram *p;
  SourceModule *module;
  Frontend *f;
  uint32_t *offsets;
  uint32_t *lens;
  uint32_t entries, entries_capacity;
  uint32_t count_base; /* entries merged from imported images before capture */
  uint32_t *slots; /* descriptor ordinal + 1, 0 = empty */
  uint32_t slot_count;
  uint32_t *pending;
  uint32_t pending_count, pending_capacity;
  /* Declared public types (zxv_type_source text): named shapes by name,
     with state 1 while being captured and 2 once interned, plus declared
     function signatures keyed by export name. */
  char **decl_names;
  uint32_t *decl_offsets;
  unsigned char *decl_state;
  uint32_t decl_count, decl_capacity;
  char **sig_names;
  uint32_t *sig_offsets;
  uint32_t sig_count, sig_capacity;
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
  uint32_t properties = UINT32_MAX;
  if (t->properties) {
    Type record = {.kind = ZX_OBJECT, .properties = t->properties};
    properties = object_record(r, f, &record, seen, depth);
  }
  uint32_t flags = t->takes_arguments ? 2u : 0u;
  if (properties != UINT32_MAX) {
    flags |= ZX_TYPE_FN_PROPERTIES;
  }
  emit(r, flags);
  if (properties != UINT32_MAX) {
    emit(r, properties);
  }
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
    if (!t->next) {
      return function_record(r, f, t, seen, depth);
    }
    /* Overloads become a union of their signatures. Call-signature
     * members retain their attached property shapes. */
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
  r->runtime = runtime;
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
    /* A signature with optional parameters carries one extra word of
       per-parameter optional bits behind its flags. */
    next =
        at + 4 + p->descriptors[at + 1] +
        ((p->descriptors[at + 3 + p->descriptors[at + 1]] & ZX_TYPE_FN_PARAM_FLAGS)
             ? 1
             : 0) +
        ((p->descriptors[at + 3 + p->descriptors[at + 1]] & ZX_TYPE_FN_PROPERTIES) ? 1
                                                                                   : 0);
    break;
  case ZX_TYPE_UNION:
    next = at + 2 + p->descriptors[at + 1];
    break;
  case ZX_TYPE_ALIAS:
  case ZX_TYPE_LITERAL:
    next = at + 3;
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
static void walk_string_refs(ZxProgram *p, uint32_t start, void *ctx,
                             void (*visit)(void *, uint32_t)) {
  uint32_t at = start;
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
    } else if (tag == ZX_TYPE_ALIAS) {
      visit(ctx, at + 1);
    } else if (tag == ZX_TYPE_LITERAL) {
      visit(ctx, at + 2);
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

/* One walk over the whole table, recording every word position that carries
   a string index so the linker can keep and rebase them. Rebuilt from
   scratch before linking: capture-time and import-time recording would miss
   whichever table words were appended after their own pass. */
void type_records_refresh_string_refs(ZxProgram *p) {
  free(p->descriptor_strings);
  p->descriptor_strings = NULL;
  p->descriptor_string_count = 0;
  if (!p->descriptor_words) {
    return;
  }
  walk_string_refs(p, 0, p, record_ref);
}

/* The descriptor offsets of every named type the declared text captured
   (interfaces and type aliases), deduplicated, as a malloc'd array the
   caller frees. The views treat these as extra roots so a declared public
   type prints even when no export references it. */
uint32_t *type_records_declared(TypeRecorder *r, uint32_t *count) {
  uint32_t *offsets = NULL, n = 0, capacity = 0;
  for (uint32_t i = 0; i < r->decl_count; i++) {
    if (r->decl_state[i] != 2) {
      continue;
    }
    int duplicate = 0;
    for (uint32_t k = 0; k < n; k++) {
      if (offsets[k] == r->decl_offsets[i]) {
        duplicate = 1;
        break;
      }
    }
    if (duplicate) {
      continue;
    }
    if (n == capacity) {
      capacity = capacity ? capacity * 2 : 8;
      offsets = grow(offsets, capacity, sizeof *offsets);
    }
    offsets[n++] = r->decl_offsets[i];
  }
  *count = n;
  return offsets;
}

void type_records_finish(TypeRecorder *r) {
  if (!r) {
    return;
  }
  r->p->descriptor_count = r->count_base + r->entries;
  free(r->offsets);
  free(r->lens);
  free(r->slots);
  free(r->pending);
  /* The declaration and signature names are arena-owned; only the index
     arrays are heap copies. */
  free(r->decl_names);
  free(r->decl_offsets);
  free(r->decl_state);
  free(r->sig_names);
  free(r->sig_offsets);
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

/* ---------- declared public types: zxv_type_source text ---------- */

/* C modules declare their public types beside their exports: the text reads
   exactly like the TypeScript views it replaces (interfaces with extends,
   type aliases, unions with string literals, function signatures), and this
   parser captures it into the same descriptor vocabulary. Nothing here is
   stored as TypeScript: the image carries structured records only. */

typedef struct {
  TypeRecorder *r;
  Frontend *f;
  const char *p;
} DeclParser;

static void decl_skip(DeclParser *d) {
  for (;;) {
    while (*d->p == ' ' || *d->p == '\t' || *d->p == '\n' || *d->p == '\r') {
      d->p++;
    }
    if (d->p[0] == '/' && d->p[1] == '/') {
      while (*d->p && *d->p != '\n') {
        d->p++;
      }
      continue;
    }
    if (d->p[0] == '/' && d->p[1] == '*') {
      d->p += 2;
      while (*d->p && !(d->p[0] == '*' && d->p[1] == '/')) {
        d->p++;
      }
      if (*d->p) {
        d->p += 2;
      }
      continue;
    }
    return;
  }
}

static int decl_word(DeclParser *d, const char **begin, size_t *length) {
  decl_skip(d);
  const char *start = d->p;
  while ((*d->p >= 'a' && *d->p <= 'z') || (*d->p >= 'A' && *d->p <= 'Z') ||
         (*d->p >= '0' && *d->p <= '9') || *d->p == '_' || *d->p == '$') {
    d->p++;
  }
  *begin = start;
  *length = (size_t)(d->p - start);
  return *length != 0;
}

static int decl_accept(DeclParser *d, const char *word) {
  const char *begin;
  size_t length;
  const char *save = d->p;
  if (!decl_word(d, &begin, &length) || strlen(word) != length ||
      strncmp(begin, word, length)) {
    d->p = save;
    return 0;
  }
  return 1;
}

static void decl_expect(DeclParser *d, char c) {
  decl_skip(d);
  if (*d->p != c) {
    zx_error("declared type text expected '%c' near \"%.16s\"", c, d->p);
  }
  d->p++;
}

/* A string literal with escapes; the decoded text is arena-owned. */
static const char *decl_string(DeclParser *d) {
  decl_skip(d);
  if (*d->p != '"' && *d->p != '\'') {
    return NULL;
  }
  char quote = *d->p++;
  const char *start = d->p;
  while (*d->p && *d->p != quote) {
    d->p += *d->p == '\\' ? 2 : 1;
  }
  if (!*d->p) {
    zx_error("declared type text ends inside a string literal");
  }
  size_t length = (size_t)(d->p++ - start);
  const char *raw = source_text(&d->f->arena, start, length);
  char *out = raw;
  for (const char *c = raw; *c; c++) {
    if (c[0] == '\\' && c[1]) {
      c++;
      switch (*c) {
      case 'n': *out++ = '\n'; break;
      case 't': *out++ = '\t'; break;
      case 'r': *out++ = '\r'; break;
      default: *out++ = *c; break;
      }
      continue;
    }
    *out++ = *c;
  }
  *out = 0;
  return raw;
}

static char *decl_text(TypeRecorder *r, uint32_t index) {
  return zx_to_utf8(r->runtime, r->p->strings[index]);
}

static uint32_t decl_literal(DeclParser *d, uint32_t kind, const char *text) {
  uint32_t mark = d->r->pending_count;
  emit(d->r, ZX_TYPE_LITERAL);
  emit(d->r, kind);
  emit(d->r, frontend_name(d->f, text));
  return intern_at(d->r, mark);
}

static uint32_t decl_alias(TypeRecorder *r, const char *name, uint32_t target) {
  uint32_t mark = r->pending_count;
  emit(r, ZX_TYPE_ALIAS);
  emit(r, frontend_name(r->f, name));
  emit(r, target);
  return intern_at(r, mark);
}

static int32_t decl_find(TypeRecorder *r, const char *name) {
  for (uint32_t i = 0; i < r->decl_count; i++) {
    if (!strcmp(r->decl_names[i], name)) {
      return (int32_t)i;
    }
  }
  return -1;
}

/* Marks a name as being captured before its shape is interned, so a
   recursive reference inside the shape reads as a NAMED edge. */
static void decl_mark(DeclParser *d, const char *name) {
  TypeRecorder *r = d->r;
  int32_t i = decl_find(r, name);
  if (i < 0) {
    if (r->decl_count == r->decl_capacity) {
      r->decl_capacity = r->decl_capacity ? r->decl_capacity * 2 : 8;
      r->decl_names = grow(r->decl_names, r->decl_capacity, sizeof *r->decl_names);
      r->decl_offsets =
          grow(r->decl_offsets, r->decl_capacity, sizeof *r->decl_offsets);
      r->decl_state = grow(r->decl_state, r->decl_capacity, sizeof *r->decl_state);
    }
    i = (int32_t)r->decl_count++;
    r->decl_names[i] = source_text(&d->f->arena, name, strlen(name));
    r->decl_state[i] = 0;
  }
  r->decl_state[i] = 1;
}

static void decl_register(DeclParser *d, const char *name, uint32_t offset) {
  TypeRecorder *r = d->r;
  int32_t i = decl_find(r, name);
  if (i < 0) {
    if (r->decl_count == r->decl_capacity) {
      r->decl_capacity = r->decl_capacity ? r->decl_capacity * 2 : 8;
      r->decl_names = grow(r->decl_names, r->decl_capacity, sizeof *r->decl_names);
      r->decl_offsets =
          grow(r->decl_offsets, r->decl_capacity, sizeof *r->decl_offsets);
      r->decl_state = grow(r->decl_state, r->decl_capacity, sizeof *r->decl_state);
    }
    i = (int32_t)r->decl_count++;
    r->decl_names[i] = source_text(&d->f->arena, name, strlen(name));
    r->decl_state[i] = 0;
  }
  r->decl_offsets[i] = offset;
  r->decl_state[i] = 2;
}

/* A declared shape by name, or a NAMED edge when the shape is still being
   captured (a recursive reference) or was never declared here. */
static uint32_t decl_named(DeclParser *d, const char *name) {
  int32_t i = decl_find(d->r, name);
  if (i >= 0 && d->r->decl_state[i] == 2) {
    return d->r->decl_offsets[i];
  }
  return named(d->r, d->f, name);
}

static uint32_t decl_record(DeclParser *d, const char *name, const char **fields,
                            uint32_t *types, const unsigned char *optional,
                            size_t count) {
  TypeRecorder *r = d->r;
  uint32_t mark = r->pending_count;
  emit(r, ZX_TYPE_OBJECT);
  emit(r, name ? frontend_name(d->f, name) : UINT32_MAX);
  emit(r, (uint32_t)count);
  for (size_t i = 0; i < count; i++) {
    emit(r, frontend_name(d->f, fields[i]));
    emit(r, types[i]);
    emit(r, optional ? optional[i] : 0);
  }
  return intern_at(r, mark);
}

static uint32_t decl_signature(DeclParser *d, uint32_t *params, size_t count,
                               uint32_t result, uint32_t optional_mask,
                               int variadic) {
  uint32_t mark = d->r->pending_count;
  emit(d->r, ZX_TYPE_FUNCTION);
  emit(d->r, (uint32_t)count);
  for (size_t i = 0; i < count; i++) {
    emit(d->r, params[i]);
  }
  emit(d->r, result);
  /* The flags word: bit 4 announces the per-parameter optional bits right
     behind it; bit 1 is the packed rest (C varargs). */
  emit(d->r, (optional_mask ? ZX_TYPE_FN_PARAM_FLAGS : 0u) |
                 (variadic ? 2u : 0u));
  if (optional_mask) {
    emit(d->r, optional_mask);
  }
  return intern_at(d->r, mark);
}

static void decl_sign(DeclParser *d, const char *name, uint32_t offset) {
  TypeRecorder *r = d->r;
  for (uint32_t i = 0; i < r->sig_count; i++) {
    if (!strcmp(r->sig_names[i], name)) {
      r->sig_offsets[i] = offset;
      return;
    }
  }
  if (r->sig_count == r->sig_capacity) {
    r->sig_capacity = r->sig_capacity ? r->sig_capacity * 2 : 8;
    r->sig_names = grow(r->sig_names, r->sig_capacity, sizeof *r->sig_names);
    r->sig_offsets = grow(r->sig_offsets, r->sig_capacity, sizeof *r->sig_offsets);
  }
  r->sig_names[r->sig_count] = source_text(&d->f->arena, name, strlen(name));
  r->sig_offsets[r->sig_count++] = offset;
}

/* The descriptor offset of one field of a captured object record. */
static uint32_t decl_field_of(TypeRecorder *r, uint32_t at, const char *name) {
  ZxProgram *p = r->p;
  if (at >= p->descriptor_words ||
      (p->descriptors[at] & TYPE_RECORD_TAG_MASK) != ZX_TYPE_OBJECT) {
    return UINT32_MAX;
  }
  uint32_t count = p->descriptors[at + 2];
  for (uint32_t k = 0; k < count; k++) {
    char *text = decl_text(r, p->descriptors[at + 3 + 3 * k]);
    int match = !strcmp(text, name);
    free(text);
    if (match) {
      return p->descriptors[at + 3 + 3 * k + 1];
    }
  }
  return UINT32_MAX;
}

/* Skips a balanced generic argument list starting at '<'. */
static void decl_generics(DeclParser *d) {
  if (*d->p != '<') {
    return;
  }
  int depth = 0;
  do {
    if (*d->p == '<') {
      depth++;
    }
    if (*d->p == '>') {
      depth--;
    }
    d->p++;
  } while (*d->p && depth);
}

static uint32_t decl_type(DeclParser *d);
static uint32_t decl_union(DeclParser *d);

/* One parameter: "[...][readonly] name[?]: Type". */
static uint32_t decl_param(DeclParser *d, uint32_t *optional) {
  decl_skip(d);
  if (d->p[0] == '.' && d->p[1] == '.' && d->p[2] == '.') {
    d->p += 3;
  }
  if (decl_accept(d, "readonly")) {
    decl_skip(d);
  }
  const char *begin;
  size_t length;
  if (!decl_word(d, &begin, &length)) {
    zx_error("declared type text expected a parameter name near \"%.16s\"", d->p);
  }
  decl_skip(d);
  if (*d->p == '?') {
    *optional = 1;
    d->p++;
  }
  decl_expect(d, ':');
  return decl_union(d);
}

/* A parameter list, shared by function types, methods and signatures.
   Optional parameters pack into a mask the descriptor carries beside the
   flags word. */
static size_t decl_params(DeclParser *d, uint32_t *params, size_t max,
                          uint32_t *optional_mask) {
  size_t count = 0;
  decl_skip(d);
  if (*d->p == ')') {
    return 0;
  }
  for (;;) {
    if (count == max) {
      zx_error("declared type text has too many parameters");
    }
    uint32_t optional = 0;
    params[count] = decl_param(d, &optional);
    if (optional) {
      *optional_mask |= 1u << count;
    }
    count++;
    decl_skip(d);
    if (*d->p == ',') {
      d->p++;
      continue;
    }
    return count;
  }
}

/* A member list: fields, methods and indexer declarations, appended at
   the caller's count so inherited fields survive. */
static void decl_members(DeclParser *d, const char ***fields, uint32_t **types,
                         unsigned char **optional, size_t *capacity, size_t *count) {
  for (;;) {
    decl_skip(d);
    if (*d->p == '}' || !*d->p) {
      return;
    }
    if (*count == *capacity) {
      *capacity = *capacity ? *capacity * 2 : 8;
      *fields = (const char **)grow((void *)*fields, *capacity, sizeof **fields);
      *types = grow(*types, *capacity, sizeof **types);
      *optional = grow(*optional, *capacity, sizeof **optional);
    }
    if (*d->p == '[') {
      /* An indexer has no descriptor vocabulary in this pass; keep the
         honest unknown as an extra optional property. */
      const char *open = d->p;
      while (*d->p && *d->p != ']') {
        d->p++;
      }
      if (*d->p) {
        d->p++;
      }
      (*fields)[*count] = source_text(&d->f->arena, open, (size_t)(d->p - open));
      decl_expect(d, ':');
      (*types)[*count] = decl_union(d);
      (*optional)[*count] = 1;
      (*count)++;
      decl_skip(d);
      if (*d->p == ';') {
        d->p++;
      }
      continue;
    }
    /* The readonly bit rides the member word (bit 1) beside the optional
       bit, and the view printers render it again. */
    int member_readonly = decl_accept(d, "readonly");
    if (member_readonly) {
      decl_skip(d);
    }
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected a member name near \"%.16s\"", d->p);
    }
    char *name = source_text(&d->f->arena, begin, length);
    decl_skip(d);
    if (*d->p == '(') {
      /* A method reads as a function-typed property. */
      d->p++;
      uint32_t params[64];
      uint32_t optional_mask = 0;
      size_t params_count = decl_params(d, params, 64, &optional_mask);
      decl_expect(d, ')');
      decl_expect(d, ':');
      (*types)[*count] = decl_signature(d, params, params_count,
                                        decl_union(d), optional_mask, 0);
      (*fields)[*count] = name;
      (*optional)[*count] = member_readonly ? 3 : 0;
      (*count)++;
      decl_skip(d);
      if (*d->p == ';') {
        d->p++;
      }
      continue;
    }
    int optional_member = 0;
    if (*d->p == '?') {
      optional_member = 1;
      d->p++;
    } else if (*d->p == '!') {
      d->p++;
    }
    decl_expect(d, ':');
    (*types)[*count] = decl_union(d);
    (*fields)[*count] = name;
    (*optional)[*count] =
        (unsigned char)(optional_member | (member_readonly ? 2 : 0));
    (*count)++;
    decl_skip(d);
    if (*d->p == ';') {
      d->p++;
    } else if (*d->p == ',') {
      d->p++;
    }
  }
}

static uint32_t decl_primary(DeclParser *d);

static uint32_t decl_type(DeclParser *d) {
  uint32_t at = decl_primary(d);
  for (;;) {
    decl_skip(d);
    if (d->p[0] == '[') {
      d->p++;
      decl_skip(d);
      if (*d->p == ']') {
        d->p++;
        uint32_t mark = d->r->pending_count;
        emit(d->r, ZX_TYPE_ARRAY);
        emit(d->r, at);
        at = intern_at(d->r, mark);
        continue;
      }
      /* An indexed access: resolve the member at capture, so the record
         carries the resolved type in every consumer language. */
      const char *text = decl_string(d);
      if (!text) {
        const char *begin;
        size_t length;
        if (!decl_word(d, &begin, &length)) {
          zx_error("declared type text expected ']' near \"%.16s\"", d->p);
        }
        text = source_text(&d->f->arena, begin, length);
      }
      decl_expect(d, ']');
      at = decl_field_of(d->r, at, text);
      if (at == UINT32_MAX) {
        zx_error("declared type text has no member '%s' to index", text);
      }
      continue;
    }
    return at;
  }
}

static uint32_t decl_union(DeclParser *d) {
  uint32_t members[64];
  size_t count = 0;
  /* A leading bar is declaration style, not an empty member. */
  decl_skip(d);
  if (d->p[0] == '|' && d->p[1] != '|') {
    d->p++;
  }
  members[count++] = decl_type(d);
  for (;;) {
    decl_skip(d);
    if (!(d->p[0] == '|' && d->p[1] != '|')) {
      break;
    }
    d->p++;
    if (count == 64) {
      zx_error("declared type text has too many union members");
    }
    members[count++] = decl_type(d);
  }
  if (count == 1) {
    return members[0];
  }
  uint32_t mark = d->r->pending_count;
  emit(d->r, ZX_TYPE_UNION);
  emit(d->r, (uint32_t)count);
  for (size_t i = 0; i < count; i++) {
    emit(d->r, members[i]);
  }
  return intern_at(d->r, mark);
}

static uint32_t decl_primary(DeclParser *d) {
  decl_skip(d);
  if (*d->p == '(') {
    /* Either a parenthesized type or a function signature: find the
       matching ')' and read what follows it. */
    const char *save = d->p;
    int depth = 0;
    const char *scan = d->p;
    for (;;) {
      if (*scan == '(') {
        depth++;
      } else if (*scan == ')') {
        depth--;
        if (!depth) {
          break;
        }
      } else if (!*scan) {
        zx_error("declared type text ends inside parentheses");
      }
      scan++;
    }
    scan++;
    decl_skip(d);
    while (*scan == ' ' || *scan == '\n' || *scan == '\t' || *scan == '\r') {
      scan++;
    }
    if (scan[0] == '=' && scan[1] == '>') {
      d->p = save + 1;
      uint32_t params[64];
      uint32_t optional_mask = 0;
      size_t count = decl_params(d, params, 64, &optional_mask);
      decl_expect(d, ')');
      decl_expect(d, '=');
      decl_expect(d, '>');
      /* The arrow's return type extends as far as TypeScript's: a `|`
         after it belongs to the return union, not the enclosing one. */
      return decl_signature(d, params, count, decl_union(d), optional_mask, 0);
    }
    /* A parenthesized type. */
    d->p = save + 1;
    uint32_t at = decl_union(d);
    decl_expect(d, ')');
    return at;
  }
  if (*d->p == '{') {
    d->p++;
    const char **fields = NULL;
    uint32_t *types = NULL;
    unsigned char *optional = NULL;
    size_t capacity = 0, count = 0;
    decl_members(d, &fields, &types, &optional, &capacity, &count);
    decl_expect(d, '}');
    uint32_t at = decl_record(d, NULL, fields, types, optional, count);
    free((void *)fields);
    free(types);
    free(optional);
    return at;
  }
  const char *text = decl_string(d);
  if (text) {
    return decl_literal(d, 3, text);
  }
  decl_skip(d);
  if ((*d->p >= '0' && *d->p <= '9') ||
      (d->p[0] == '-' && d->p[1] >= '0' && d->p[1] <= '9')) {
    const char *start = d->p;
    d->p += *d->p == '-' ? 1 : 0;
    while ((*d->p >= '0' && *d->p <= '9') || *d->p == '.' || *d->p == 'e' ||
           *d->p == 'E' || *d->p == 'x' || *d->p == 'X' || *d->p == 'b' ||
           (*d->p >= 'a' && *d->p <= 'f') || (*d->p >= 'A' && *d->p <= 'F')) {
      d->p++;
    }
    text = source_text(&d->f->arena, start, (size_t)(d->p - start));
    return decl_literal(d, 1, text);
  }
  const char *begin;
  size_t length;
  if (!decl_word(d, &begin, &length)) {
    zx_error("declared type text expected a type near \"%.16s\"", d->p);
  }
  text = source_text(&d->f->arena, begin, length);
  if (!strcmp(text, "string")) return scalar(d->r, 3);
  if (!strcmp(text, "number")) return scalar(d->r, 1);
  if (!strcmp(text, "boolean")) return scalar(d->r, 2);
  if (!strcmp(text, "void")) return scalar(d->r, 0);
  /* Declared undefined keeps its own kind so nullable unions render
     faithfully; void stays the absent result. */
  if (!strcmp(text, "undefined")) return scalar(d->r, ZX_TYPE_UNDEFINED);
  /* A declared unknown reads as unknown; the opaque scalar (13) stays the
     honest dynamic boundary inference records. */
  if (!strcmp(text, "unknown")) return scalar(d->r, ZX_TYPE_TOP);
  if (!strcmp(text, "null")) return scalar(d->r, 7);
  if (!strcmp(text, "Uint8Array") || !strcmp(text, "ArrayBuffer") ||
      !strcmp(text, "Buffer"))
    return scalar(d->r, ZX_TYPE_BYTES);
  if (!strcmp(text, "true") || !strcmp(text, "false")) {
    return decl_literal(d, 2, text);
  }
  if (!strcmp(text, "any") || !strcmp(text, "never") ||
      !strcmp(text, "object") || !strcmp(text, "symbol") || !strcmp(text, "bigint"))
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  if (*d->p == '<') {
    /* A generic application. Promise and Array resolve here; every other
       application keeps the honest unknown until its pass. */
    const char *args_begin = d->p + 1;
    decl_generics(d);
    const char *args_end = d->p - 1;
    if (!strcmp(text, "Promise")) {
      return scalar(d->r, 11);
    }
    if (!strcmp(text, "Array")) {
      DeclParser inner = *d;
      inner.p = args_begin;
      uint32_t element = decl_type(&inner);
      uint32_t mark = d->r->pending_count;
      emit(d->r, ZX_TYPE_ARRAY);
      emit(d->r, element);
      return intern_at(d->r, mark);
    }
    (void)args_end;
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  return decl_named(d, text);
}

/* The fields of a declared base interface, flattened into the derived
   shape: the descriptor records the resolved structure, which stays
   assignable in every consumer language. */
static void decl_extends(DeclParser *d, const char ***fields, uint32_t **types,
                         unsigned char **optional, size_t *capacity, size_t *count) {
  for (;;) {
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected a base interface near \"%.16s\"", d->p);
    }
    char *base = source_text(&d->f->arena, begin, length);
    decl_generics(d);
    int32_t i = decl_find(d->r, base);
    if (i < 0 || d->r->decl_state[i] != 2) {
      zx_error("declared type text extends '%s' before its declaration", base);
    }
    uint32_t at = d->r->decl_offsets[i];
    ZxProgram *p = d->r->p;
    if ((p->descriptors[at] & TYPE_RECORD_TAG_MASK) != ZX_TYPE_OBJECT) {
      zx_error("declared type text extends non-interface '%s'", base);
    }
    uint32_t base_count = p->descriptors[at + 2];
    while (*count + base_count > *capacity) {
      *capacity = *capacity ? *capacity * 2 : 8;
      *fields = (const char **)grow((void *)*fields, *capacity, sizeof **fields);
      *types = grow(*types, *capacity, sizeof **types);
      *optional = grow(*optional, *capacity, sizeof **optional);
    }
    for (uint32_t k = 0; k < base_count; k++) {
      char *text = decl_text(d->r, p->descriptors[at + 3 + 3 * k]);
      (*fields)[*count] = source_text(&d->f->arena, text, strlen(text));
      free(text);
      (*types)[*count] = p->descriptors[at + 3 + 3 * k + 1];
      (*optional)[*count] = (unsigned char)(p->descriptors[at + 3 + 3 * k + 2] & 1);
      (*count)++;
    }
    decl_skip(d);
    if (*d->p == ',') {
      d->p++;
      continue;
    }
    return;
  }
}

static void decl_declaration(DeclParser *d) {
  decl_skip(d);
  if (decl_accept(d, "export")) {
    decl_skip(d);
  }
  if (decl_accept(d, "declare")) {
    decl_skip(d);
  }
  if (decl_accept(d, "interface")) {
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected an interface name");
    }
    char *name = source_text(&d->f->arena, begin, length);
    decl_generics(d);
    decl_skip(d);
    const char **fields = NULL;
    uint32_t *types = NULL;
    unsigned char *optional = NULL;
    size_t capacity = 0, count = 0;
    if (decl_accept(d, "extends")) {
      decl_extends(d, &fields, &types, &optional, &capacity, &count);
    }
    decl_expect(d, '{');
    decl_members(d, &fields, &types, &optional, &capacity, &count);
    decl_expect(d, '}');
    /* A derived member replaces the same-named inherited one. */
    for (size_t i = 0; i < count; i++) {
      for (size_t k = 0; k < i; k++) {
        if (!strcmp(fields[k], fields[i])) {
          memmove((void *)(fields + k), fields + k + 1,
                  (count - k - 1) * sizeof *fields);
          memmove(types + k, types + k + 1, (count - k - 1) * sizeof *types);
          memmove(optional + k, optional + k + 1, (count - k - 1) * sizeof *optional);
          count--;
          i--;
          break;
        }
      }
    }
    decl_mark(d, name);
    uint32_t at = decl_record(d, name, fields, types, optional, count);
    free((void *)fields);
    free(types);
    free(optional);
    decl_register(d, name, at);
    return;
  }
  if (decl_accept(d, "type")) {
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected an alias name");
    }
    char *name = source_text(&d->f->arena, begin, length);
    decl_generics(d);
    decl_expect(d, '=');
    decl_mark(d, name);
    uint32_t target = decl_union(d);
    decl_skip(d);
    if (*d->p == ';') {
      d->p++;
    }
    uint32_t at = decl_alias(d->r, name, target);
    decl_register(d, name, at);
    return;
  }
  if (decl_accept(d, "function")) {
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected a function name");
    }
    char *name = source_text(&d->f->arena, begin, length);
    decl_expect(d, '(');
    uint32_t params[64];
    uint32_t optional_mask = 0;
    size_t count = decl_params(d, params, 64, &optional_mask);
    decl_expect(d, ')');
    decl_expect(d, ':');
    uint32_t result = decl_union(d);
    decl_skip(d);
    if (*d->p == ';') {
      d->p++;
    }
    decl_sign(d, name,
              decl_signature(d, params, count, result, optional_mask, 0));
    return;
  }
  if (decl_accept(d, "const")) {
    /* A C module publishes a typed constant beside its export: the named
       record replaces what inference captured for the export. */
    const char *begin;
    size_t length;
    if (!decl_word(d, &begin, &length)) {
      zx_error("declared type text expected a constant name");
    }
    char *name = source_text(&d->f->arena, begin, length);
    decl_skip(d);
    decl_expect(d, ':');
    decl_sign(d, name, decl_union(d));
    decl_skip(d);
    if (*d->p == ';') {
      d->p++;
    }
    return;
  }
  zx_error("declared type text expected interface, type or function near \"%.16s\"",
           d->p);
}

void type_records_source(TypeRecorder *r, Frontend *f, SourceModule *m,
                         const char *text) {
  r->f = f;
  r->module = m;
  DeclParser d = {r, f, text};
  for (;;) {
    decl_skip(&d);
    if (!*d.p) {
      return;
    }
    decl_declaration(&d);
  }
}

/* ---------- declared public types: C declarations ---------- */

/* A module marks itself with zxv_declared_public() and spells its public
   surface in ordinary C: typed prototypes and extern const declarations
   for the exports, typedef struct records with function-pointer members,
   enums whose enumerators name string literals, unions over
   callback-or-nothing, and annotated typedefs as value aliases. The
   scalars are C's own types (double is number, bool is boolean, char
   pointers are strings, void is void, bare zx_value is any); the line
   annotations cover what C has no word for: optional members, arrays,
   index signatures, undefined alternatives, and declared scalar aliases.
   Roles consume annotations in source order, so a one-line prototype maps
   its result before its parameters. */

typedef struct {
  TypeRecorder *r;
  Frontend *f;
  SourceModule *m;
  C99 *c;
  DeclParser shim; /* the decl_* emitters only touch shim.r and shim.f */
  const char **done; /* names this mapper itself already captured */
  size_t done_count, done_capacity;
  size_t depth_guard;
} CDecl;

static void cdecl_fail(CDecl *d, const char *what) {
  zx_error("declared public type %s in %s", what,
           d->m && d->m->path ? d->m->path : "module");
}

/* Attaches one annotation of the given name to a source line, consuming
   it so a second member or parameter sharing the line cannot reuse it. */
static int cdecl_annotation(CDecl *d, size_t line, const char *name) {
  for (CAnnotation *a = d->c->annotations; a; a = a->next) {
    if (!a->used && a->line == line && !strcmp(a->name, name)) {
      a->used = 1;
      return 1;
    }
  }
  return 0;
}

/* The declared public name a ZX_NAME annotation on this line carries,
   consuming it: the field renames to what the C spelling could not be. */
static const char *cdecl_annotation_name(CDecl *d, size_t line) {
  for (CAnnotation *a = d->c->annotations; a; a = a->next) {
    if (!a->used && a->line == line && !strcmp(a->name, "ZX_NAME")) {
      a->used = 1;
      return a->value;
    }
  }
  return NULL;
}

/* The declared scalar kind an annotation on this line records, -1 when
   none: C's own types already carry number, boolean, string and void, so
   the annotations only cover what C has no word for. */
static int cdecl_scalar_kind(CDecl *d, size_t line) {
  /* Same table and order as the alias pre-pass in type_records_c99. */
  if (cdecl_annotation(d, line, "ZX_NUMBER")) {
    return 1;
  }
  if (cdecl_annotation(d, line, "ZX_STRING")) {
    return 3;
  }
  if (cdecl_annotation(d, line, "ZX_BOOLEAN")) {
    return 2;
  }
  if (cdecl_annotation(d, line, "ZX_UNDEFINED")) {
    return (int)ZX_TYPE_UNDEFINED;
  }
  if (cdecl_annotation(d, line, "ZX_NULL")) {
    return 7; /* the null scalar kind, beside number and boolean */
  }
  if (cdecl_annotation(d, line, "ZX_VOID")) {
    return 0; /* void spelled as a member or alternative, not a return */
  }
  if (cdecl_annotation(d, line, "ZX_ANY")) {
    return (int)ZX_TYPE_UNKNOWN;
  }
  if (cdecl_annotation(d, line, "ZX_UNKNOWN")) {
    return (int)ZX_TYPE_TOP;
  }
  if (cdecl_annotation(d, line, "ZX_BYTES")) {
    return (int)ZX_TYPE_BYTES; /* the runtime bytes type; C has no word for it */
  }
  return -1;
}

/* The file-scope typedef naming a record, enum or value node by CType
   identity: the public name the declaration carries. */
static const char *cdecl_type_name(CDecl *d, CType *t) {
  /* Typedef lookups cannot use node identity alone: each declarator builds
     its own wrapper around the defined type, so match the shared record and
     enumeration cores beneath the wrappers. */
  for (CVar *v = d->c->file_scope->vars; v; v = v->next) {
    if (v->storage != 3 || !v->type) {
      continue;
    }
    if (v->type == t) {
      return v->name;
    }
    if (t->kind == C_RECORD && v->type->kind == C_RECORD &&
        t->record == v->type->record) {
      return v->name;
    }
    if (t->kind == C_ENUM && v->type->kind == C_ENUM &&
        t->enumeration == v->type->enumeration) {
      return v->name;
    }
  }
  return NULL;
}

static int cdecl_done(CDecl *d, const char *name) {
  for (size_t i = 0; i < d->done_count; i++) {
    if (!strcmp(d->done[i], name)) {
      return 1;
    }
  }
  return 0;
}

static void cdecl_done_add(CDecl *d, const char *name) {
  if (d->done_count == d->done_capacity) {
    d->done_capacity = d->done_capacity ? d->done_capacity * 2 : 8;
    d->done = grow(d->done, d->done_capacity, sizeof *d->done);
  }
  d->done[d->done_count++] = name;
}

/* The bracketed field text an indexer member reads as, matching the view
   text the declared sections replace. */
static const char *cdecl_indexer(CDecl *d, const char *name, const char *key) {
  char buffer[160];
  size_t n = strlen(name), k = strlen(key);
  if (n + k + 5 >= sizeof buffer) {
    cdecl_fail(d, "indexer name is too long");
    return "[]";
  }
  size_t at = 0;
  buffer[at++] = '[';
  memcpy(buffer + at, name, n);
  at += n;
  buffer[at++] = ':';
  buffer[at++] = ' ';
  memcpy(buffer + at, key, k);
  at += k;
  buffer[at++] = ']';
  return source_text(&d->f->arena, buffer, at);
}

static uint32_t cdecl_type(CDecl *d, CType *t, size_t line);

/* A function type: the result first (its spelling shares the declaration
   line with the parameters', and token order decides), then parameters
   with their optional mask. C varargs set the packed-rest bit: the view
   prints `...args: any[]` behind the named parameters, and the callable
   reads as accepting extras, which is what a rest callable is. */
static uint32_t cdecl_function(CDecl *d, CType *t, size_t result_line) {
  /* A use of a declared function-type typedef reads as its alias, the
     way a record use reads as the record's typedef name. */
  const char *alias = cdecl_type_name(d, t);
  if (alias && cdecl_done(d, alias)) {
    return named(d->r, d->f, alias);
  }
  if (t->param_count > 63) {
    cdecl_fail(d, "has too many parameters");
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  uint32_t result = cdecl_type(d, t->base, result_line);
  /* Each ZX_ARRAY on the declaration line adds one nesting level, so
     `ZX_ARRAY ZX_ARRAY double` reads number[][]. */
  while (cdecl_annotation(d, result_line, "ZX_ARRAY")) {
    uint32_t mark = d->r->pending_count;
    emit(d->r, ZX_TYPE_ARRAY);
    emit(d->r, result);
    result = intern_at(d->r, mark);
  }
  uint32_t params[64];
  uint32_t optional_mask = 0;
  for (size_t i = 0; i < t->param_count; i++) {
    size_t pline = t->param_lines ? t->param_lines[i] : 0;
    params[i] = cdecl_type(d, t->params[i], pline);
    /* ZX_ARRAY on the parameter's line reads the parameter as an array of
       its declared element type, one nesting level per instance. */
    while (cdecl_annotation(d, pline, "ZX_ARRAY")) {
      uint32_t mark = d->r->pending_count;
      emit(d->r, ZX_TYPE_ARRAY);
      emit(d->r, params[i]);
      params[i] = intern_at(d->r, mark);
    }
    if (cdecl_annotation(d, pline, "ZX_OPTIONAL")) {
      optional_mask |= 1u << i;
    }
  }
  return decl_signature(&d->shim, params, (uint32_t)t->param_count, result,
                        optional_mask, t->variadic);
}

/* An enum reads as a union of its enumerators' string literals, each
   stripped of the enum-name prefix the C spelling carries. The caller
   resolves the name: the typedef registrar passes the typedef's own name. */
static uint32_t cdecl_enum(CDecl *d, CType *t, const char *name) {
  if (name && cdecl_done(d, name)) {
    return named(d->r, d->f, name);
  }
  if (t->enumeration && t->enumeration->count > 64) {
    cdecl_fail(d, "enum has too many enumerators");
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  uint32_t members[64];
  size_t count = 0;
  /* The parser prepends enumerators, so collect first and emit in source
     order. */
  for (CEnumerator *it = t->enumeration ? t->enumeration->members : NULL; it;
       it = it->next) {
    const char *lit = it->name;
    if (name) {
      size_t n = strlen(name);
      if (!strncmp(it->name, name, n) && it->name[n] == '_') {
        lit = it->name + n + 1;
      }
    }
    const char *declared = cdecl_annotation_name(d, it->line);
    if (declared) {
      lit = declared;
    }
    members[count++] = decl_literal(&d->shim, 3, lit);
  }
  {
    size_t lo = 0, hi = count ? count - 1 : 0;
    while (lo < hi) {
      uint32_t swap = members[lo];
      members[lo] = members[hi];
      members[hi] = swap;
      lo++;
      hi--;
    }
  }
  uint32_t mark = d->r->pending_count;
  emit(d->r, ZX_TYPE_UNION);
  emit(d->r, (uint32_t)count);
  for (size_t k = 0; k < count; k++) {
    emit(d->r, members[k]);
  }
  uint32_t at = intern_at(d->r, mark);
  if (!name) {
    return at;
  }
  cdecl_done_add(d, name);
  decl_mark(&d->shim, name);
  uint32_t alias = decl_alias(d->r, name, at);
  decl_register(&d->shim, name, alias);
  return named(d->r, d->f, name);
}

/* A union reads as a union of its member types; a named union registers
   under its typedef as an alias, the shape the views print. */
static uint32_t cdecl_union(CDecl *d, CType *t, const char *name) {
  if (name && cdecl_done(d, name)) {
    return named(d->r, d->f, name);
  }
  size_t alternatives = 0;
  for (CMember *memb = t->record ? t->record->members : NULL; memb;
       memb = memb->next) {
    alternatives++;
  }
  if (alternatives > 64) {
    cdecl_fail(d, "union has too many alternatives");
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  uint32_t members[64];
  size_t count = 0;
  for (CMember *memb = t->record ? t->record->members : NULL; memb;
       memb = memb->next) {
    members[count++] = cdecl_type(d, memb->type, memb->line);
  }
  uint32_t mark = d->r->pending_count;
  emit(d->r, ZX_TYPE_UNION);
  emit(d->r, (uint32_t)count);
  for (size_t k = 0; k < count; k++) {
    emit(d->r, members[k]);
  }
  uint32_t at = intern_at(d->r, mark);
  if (!name) {
    return at;
  }
  cdecl_done_add(d, name);
  decl_mark(&d->shim, name);
  uint32_t alias = decl_alias(d->r, name, at);
  decl_register(&d->shim, name, alias);
  return named(d->r, d->f, name);
}

/* A struct reads as a named object record; members carry the annotations
   recorded on their lines. An anonymous struct stays inline, unnamed. The
   caller resolves the name: a typedef's own name, else the struct tag. */
static uint32_t cdecl_record(CDecl *d, CType *t, const char *name) {
  CRecord *rec = t->record;
  if (!name && rec && rec->tag && !rec->is_union &&
      strncmp(rec->tag, "<anonymous.", 11)) {
    name = rec->tag;
  }
  if (name && cdecl_done(d, name)) {
    return named(d->r, d->f, name);
  }
  if (rec && rec->is_union) {
    return cdecl_union(d, t, name);
  }
  if (!rec || !rec->complete) {
    cdecl_fail(d, name ? name : "anonymous struct is incomplete");
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  if (name) {
    cdecl_done_add(d, name);
    decl_mark(&d->shim, name);
  }
  const char **fields = NULL;
  uint32_t *types = NULL;
  unsigned char *optional = NULL;
  size_t capacity = 0, count = 0;
  for (CMember *memb = rec->members; memb; memb = memb->next) {
    if (count == capacity) {
      capacity = capacity ? capacity * 2 : 8;
      fields = (const char **)grow((void *)fields, capacity, sizeof *fields);
      types = grow(types, capacity, sizeof *types);
      optional = grow(optional, capacity, sizeof *optional);
    }
    size_t line = memb->line;
    const char *field = memb->name;
    const char *key = NULL;
    if (cdecl_annotation(d, line, "ZX_STRING_INDEX")) {
      key = "string";
    } else if (cdecl_annotation(d, line, "ZX_NUMBER_INDEX")) {
      key = "number";
    }
    unsigned char opt =
        (unsigned char)(cdecl_annotation(d, line, "ZX_OPTIONAL") |
                        2 * cdecl_annotation(d, line, "ZX_READONLY"));
    uint32_t mt = cdecl_type(d, memb->type, line);
    while (cdecl_annotation(d, line, "ZX_ARRAY")) {
      uint32_t mark = d->r->pending_count;
      emit(d->r, ZX_TYPE_ARRAY);
      emit(d->r, mt);
      mt = intern_at(d->r, mark);
    }
    /* Boolean-literal members: C has no literal types, so ZX_TRUE and
       ZX_FALSE name the literal the way the one-enumerator enum names a
       string literal. */
    if (cdecl_annotation(d, line, "ZX_TRUE")) {
      mt = decl_literal(&d->shim, 2, "true");
    } else if (cdecl_annotation(d, line, "ZX_FALSE")) {
      mt = decl_literal(&d->shim, 2, "false");
    }
    if (key) {
      field = cdecl_indexer(d, memb->name, key);
      opt = 1;
    } else {
      /* A member whose C name differs from the declared public name
         (a C reserved word) renames through ZX_NAME. */
      const char *declared = cdecl_annotation_name(d, line);
      if (declared) {
        field = declared;
      }
    }
    fields[count] = field;
    types[count] = mt;
    optional[count] = opt;
    count++;
  }
  uint32_t at = decl_record(&d->shim, name, fields, types, optional, count);
  free((void *)fields);
  free(types);
  free(optional);
  if (name) {
    decl_register(&d->shim, name, at);
    return named(d->r, d->f, name);
  }
  return at;
}

static uint32_t cdecl_type(CDecl *d, CType *t, size_t line) {
  if (!t || d->depth_guard >= TYPE_RECORD_MAX_DEPTH) {
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
  switch (t->kind) {
  case C_VALUE: {
    int kind = cdecl_scalar_kind(d, line);
    return scalar(d->r, kind < 0 ? (int)ZX_TYPE_UNKNOWN : kind);
  }
  case C_BOOL:
    return scalar(d->r, 2);
  case C_CHAR:
  case C_SCHAR:
  case C_UCHAR:
  case C_SHORT:
  case C_USHORT:
  case C_INT:
  case C_UINT:
  case C_LONG:
  case C_ULONG:
  case C_LLONG:
  case C_ULLONG:
  case C_FLOAT:
  case C_DOUBLE:
    return scalar(d->r, 1);
  case C_VOID:
    return scalar(d->r, 0);
  case C_ENUM:
    return cdecl_enum(d, t, cdecl_type_name(d, t));
  case C_RECORD:
    return cdecl_record(d, t, cdecl_type_name(d, t));
  case C_ARRAY: {
    if (t->base && t->base->kind == C_CHAR) {
      return scalar(d->r, 3); /* a C character buffer reads as text */
    }
    d->depth_guard++;
    uint32_t element = cdecl_type(d, t->base, line);
    d->depth_guard--;
    uint32_t mark = d->r->pending_count;
    emit(d->r, ZX_TYPE_ARRAY);
    emit(d->r, element);
    return intern_at(d->r, mark);
  }
  case C_POINTER: {
    CType *base = t->base;
    if (base && base->kind == C_CHAR) {
      return scalar(d->r, 3); /* a C string reads as text */
    }
    if (base && base->kind == C_FUNCTION) {
      d->depth_guard++;
      uint32_t fn = cdecl_function(d, base, line);
      d->depth_guard--;
      return fn;
    }
    return scalar(d->r, ZX_TYPE_UNKNOWN); /* an opaque pointer stays dynamic */
  }
  case C_FUNCTION: {
    d->depth_guard++;
    uint32_t fn = cdecl_function(d, t, line);
    d->depth_guard--;
    return fn;
  }
  default:
    return scalar(d->r, ZX_TYPE_UNKNOWN);
  }
}

void type_records_c99(TypeRecorder *r, Frontend *f, SourceModule *m, C99 *c) {
  if (!c || !c->declared_public || !c->exports || !c->file_scope) {
    return;
  }
  r->f = f;
  r->module = m;
  CDecl d;
  memset(&d, 0, sizeof d);
  d.r = r;
  d.f = f;
  d.m = m;
  d.c = c;
  d.shim.r = r;
  d.shim.f = f;
  /* Named typedefs register in source order, the order the views print:
     annotated scalars first, then enums, unions, records, and typedefs of
     already-named types. The file keeps declarations newest-first, so walk
     the collected list backward. */
  static const struct {
    const char *name;
    uint32_t kind;
  } scalar_annotations[] = {{"ZX_NUMBER", 1},
                            {"ZX_STRING", 3},
                            {"ZX_BOOLEAN", 2},
                            {"ZX_UNDEFINED", ZX_TYPE_UNDEFINED},
                            {"ZX_NULL", 7},
                            {"ZX_ANY", ZX_TYPE_UNKNOWN},
                            {"ZX_UNKNOWN", ZX_TYPE_TOP}};
  size_t typedef_count = 0;
  for (CVar *v = c->file_scope->vars; v; v = v->next) {
    /* Tokens of this compile carry a NULL file: the scope holds this
       unit's own declarations (and its headers'). Named imports arrive
       with their own path, which must not become roots here. */
    if (v->storage == 3 && v->name && v->type &&
        (!v->file || (c->file && !strcmp(v->file, c->file)))) {
      typedef_count++;
    }
  }
  CVar **typedefs =
      grow(NULL, typedef_count ? typedef_count : 1, sizeof *typedefs);
  size_t at = 0;
  for (CVar *v = c->file_scope->vars; v; v = v->next) {
    if (v->storage == 3 && v->name && v->type &&
        (!v->file || (c->file && !strcmp(v->file, c->file)))) {
      typedefs[at++] = v;
    }
  }
  /* Cores already named, to chain typedefs of typedefs onto them. */
  typedef struct {
    const void *key; /* the shared node, record, or enumeration pointer */
    const char *name;
    unsigned char scalar; /* the entry is a scalar alias */
  } CoreName;
  /* Each typedef registers up to three keys: its node plus its record or
     enumeration core. */
  CoreName *cores =
      grow(NULL, typedef_count ? typedef_count * 3 + 1 : 1, sizeof *cores);
  size_t core_count = 0;
  for (size_t i = typedef_count; i-- > 0;) {
    CVar *v = typedefs[i];
    const char *name = v->name;
    if (cdecl_done(&d, name)) {
      continue;
    }
    int found = -1;
    for (size_t s = 0; s < sizeof scalar_annotations / sizeof *scalar_annotations;
         s++) {
      if (cdecl_annotation(&d, v->line, scalar_annotations[s].name)) {
        found = (int)s;
        break;
      }
    }
    uint32_t target;
    unsigned char scalar_alias = 0;
    /* The shape a node, record, or enumeration already names makes this
       typedef an alias onto that name: the shape prints once, under its
       first name. Struct, union, and enumeration aliases land here too,
       not only plain typedef chains. */
    const void *keys[3] = {v->type, NULL, NULL};
    size_t key_count = 1;
    if (v->type->kind == C_RECORD && v->type->record) {
      keys[key_count++] = v->type->record;
    }
    if (v->type->kind == C_ENUM && v->type->enumeration) {
      keys[key_count++] = v->type->enumeration;
    }
    const char *existing = NULL;
    unsigned char existing_scalar = 0;
    for (size_t k = 0; k < key_count && !existing; k++) {
      for (size_t e = 0; e < core_count; e++) {
        if (cores[e].key == keys[k] && (!cores[e].scalar || v->type->kind == C_VALUE)) {
          existing = cores[e].name;
          existing_scalar = cores[e].scalar;
          break;
        }
      }
    }
    if (found >= 0) {
      target = scalar(d.r, scalar_annotations[found].kind);
      scalar_alias = 1;
      cdecl_done_add(&d, name);
      decl_mark(&d.shim, name);
      uint32_t alias = decl_alias(d.r, name, target);
      decl_register(&d.shim, name, alias);
    } else if (existing) {
      /* A typedef of another typedef: alias onto the earlier name. */
      cdecl_done_add(&d, name);
      decl_mark(&d.shim, name);
      uint32_t alias = decl_alias(d.r, name, named(d.r, d.f, existing));
      decl_register(&d.shim, name, alias);
      scalar_alias = existing_scalar;
    } else if (v->type->kind == C_ENUM) {
      target = cdecl_enum(&d, v->type, name);
    } else if (v->type->kind == C_RECORD) {
      if (v->type->record && v->type->record->is_union) {
        target = cdecl_union(&d, v->type, name);
      } else {
        target = cdecl_record(&d, v->type, name);
      }
    } else if (v->type->kind == C_FUNCTION ||
               (v->type->kind == C_POINTER && v->type->base &&
                v->type->base->kind == C_FUNCTION)) {
      /* A function-type typedef registers under its own name so signatures
         the views name as aliases keep their alias. */
      uint32_t fn = cdecl_function(&d, v->type->kind == C_FUNCTION
                                           ? v->type
                                           : v->type->base,
                                   v->line);
      cdecl_done_add(&d, name);
      decl_mark(&d.shim, name);
      uint32_t alias = decl_alias(d.r, name, fn);
      decl_register(&d.shim, name, alias);
    } else {
      /* Nothing earlier names this shape and it carries none itself: the
         alias would dangle, so leave the name to plain inference. */
      continue;
    }
    /* Remember what this typedef named so later typedefs chain onto it. */
    const void *reg_keys[3] = {v->type, NULL, NULL};
    size_t reg_count = 1;
    if (v->type->kind == C_RECORD && v->type->record) {
      reg_keys[reg_count++] = v->type->record;
    }
    if (v->type->kind == C_ENUM && v->type->enumeration) {
      reg_keys[reg_count++] = v->type->enumeration;
    }
    for (size_t k = 0; k < reg_count; k++) {
      cores[core_count].key = reg_keys[k];
      cores[core_count].name = name;
      cores[core_count].scalar = scalar_alias;
      core_count++;
    }
  }
  free(typedefs);
  free(cores);
  for (CExport *e = c->exports; e; e = e->next) {
    /* The export's own file-scope declaration carries its declared type;
       an export bound to a bare expression keeps what inference reached.
       The bound expression's first identifier names the function that
       serves the export, so a same-name internal helper never hijacks
       the view: a different function leaves the export to inference. */
    CVar *bound = NULL;
    if (e->call && e->call->args && e->call->args->next &&
        e->call->args->next->kind == CX_CALL && e->call->args->next->args &&
        e->call->args->next->args->kind == CX_NAME) {
      const char *impl = e->call->args->next->args->text;
      for (CVar *v = c->file_scope->vars; v; v = v->next) {
        if (v->name && !strcmp(v->name, impl)) {
          bound = v;
          break;
        }
      }
    }
    CVar *var = NULL;
    for (CVar *v = c->file_scope->vars; v; v = v->next) {
      if (v->is_global && v->name && !strcmp(v->name, e->name) &&
          (!v->file || (c->file && !strcmp(v->file, c->file)))) {
        var = v;
        break;
      }
    }
    if (!var || !var->type) {
      continue;
    }
    if (bound && bound != var && var->type->kind == C_FUNCTION &&
        var->storage == 1) {
      continue; /* a static body of the same name is an internal helper */
    }
    CType *t = var->type;
    if (t->kind == C_VALUE) {
      int kind = cdecl_scalar_kind(&d, var->line);
      if (kind < 0) {
        continue; /* bare zx_value, no declared kind: inference keeps it */
      }
      uint32_t at = scalar(d.r, (uint32_t)kind);
      /* ZX_ARRAY on the declaration line reads the constant as an array
         of its declared element type, one nesting level per instance. */
      while (cdecl_annotation(&d, var->line, "ZX_ARRAY")) {
        uint32_t mark = d.r->pending_count;
        emit(d.r, ZX_TYPE_ARRAY);
        emit(d.r, at);
        at = intern_at(d.r, mark);
      }
      decl_sign(&d.shim, e->name, at);
      continue;
    }
    decl_sign(&d.shim, e->name, cdecl_type(&d, t, var->line));
  }
  free(d.done);
  /* One walk consumes each annotation once (two members may share a line),
     but the annotations belong to the C99 parse, not to this walk: clear
     the flags so a second walk of the same unit sees them all again. */
  for (CAnnotation *a = c->annotations; a; a = a->next) {
    a->used = 0;
  }
}

uint32_t type_records_signature(TypeRecorder *r, const char *name) {
  for (uint32_t i = 0; i < r->sig_count; i++) {
    if (!strcmp(r->sig_names[i], name)) {
      return r->sig_offsets[i];
    }
  }
  return UINT32_MAX;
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
    uint32_t flags_at = at + 3 + count;
    uint32_t flags = flags_at < p->descriptor_words ? p->descriptors[flags_at] : 0;
    if (flags & ZX_TYPE_FN_PROPERTIES) {
      fputc('(', out);
    }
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
    if (flags & ZX_TYPE_FN_PROPERTIES) {
      uint32_t property_at = flags_at + 1 + !!(flags & ZX_TYPE_FN_PARAM_FLAGS);
      fputs(") & ", out);
      print_record(runtime, p, p->descriptors[property_at], out, depth + 1);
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
  case ZX_TYPE_ALIAS:
    if (left < 3 || p->descriptors[at + 1] >= p->string_count) {
      fputs("?", out);
      return;
    }
    text = zx_to_utf8(runtime, p->strings[p->descriptors[at + 1]]);
    json_text(out, text);
    free(text);
    return;
  case ZX_TYPE_LITERAL: {
    if (left < 3 || p->descriptors[at + 2] >= p->string_count) {
      fputs("?", out);
      return;
    }
    text = zx_to_utf8(runtime, p->strings[p->descriptors[at + 2]]);
    if (p->descriptors[at + 1] == 3) {
      fputc('"', out);
      json_text(out, text);
      fputc('"', out);
    } else if (p->descriptors[at + 1] == 2) {
      fputs(text, out);
    } else {
      fputs(text, out);
    }
    free(text);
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
  uint32_t (*resolve)(void *, uint32_t);
  void *ctx;
} MergeRefs;

static void merge_ref(void *ctx, uint32_t pos) {
  MergeRefs *w = ctx;
  uint32_t *word = &w->p->descriptors[pos];
  if (*word != UINT32_MAX) {
    *word = w->resolve(w->ctx, *word);
  }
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
  /* Child offsets are local to the imported table, just like export roots.
     Rebase only appended records; string names, counts and flags are not edges. */
  for (uint32_t at = base; base && at < p->descriptor_words;) {
    uint32_t next = entry_next(p, at);
    uint32_t *record = p->descriptors + at;
    switch (record[0] & TYPE_RECORD_TAG_MASK) {
    case ZX_TYPE_ARRAY:
      record[1] += base;
      break;
    case ZX_TYPE_OBJECT:
      for (uint32_t i = 0; i < record[2]; i++) {
        record[4 + i * 3] += base;
      }
      break;
    case ZX_TYPE_FUNCTION:
      for (uint32_t i = 0; i <= record[1]; i++) {
        record[2 + i] += base;
      }
      if (record[3 + record[1]] & ZX_TYPE_FN_PROPERTIES) {
        uint32_t flags = record[3 + record[1]];
        record[4 + record[1] + !!(flags & ZX_TYPE_FN_PARAM_FLAGS)] += base;
      }
      break;
    case ZX_TYPE_UNION:
      for (uint32_t i = 0; i < record[1]; i++) {
        record[2 + i] += base;
      }
      break;
    case ZX_TYPE_ALIAS:
      record[2] += base;
      break;
    }
    if (!next) {
      break;
    }
    at = next;
  }
  MergeRefs w = {p, resolve, ctx};
  /* Only the appended input words carry input-table indices; rebasing the
     host's own entries through the input's string map would corrupt them. */
  walk_string_refs(p, base, &w, merge_ref);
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
  /* Aliases register in pass one and take their target's type after the
     full read, when the target entry is filled. */
  Symbol **alias_syms;
  uint32_t *alias_at;
  uint32_t alias_count, alias_capacity;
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
    } else if (kind == ZX_TYPE_UNDEFINED) {
      t = frontend_primitive(r->f, ZX_VOID);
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
    uint32_t flags = flags_at < p->descriptor_words ? p->descriptors[flags_at] : 0;
    int packed = (flags & 2) != 0;
    /* Bit 4 announces a word of per-parameter optional bits right after
       the flags; optionals trail, so the first set bit ends the required
       prefix. Readers that predate the bit skip it. */
    uint32_t pflags = (flags & ZX_TYPE_FN_PARAM_FLAGS) &&
                              flags_at + 1 < p->descriptor_words
                          ? p->descriptors[flags_at + 1]
                          : 0;
    t = frontend_primitive(r->f, ZX_FUNCTION);
    if (packed) {
      /* The packed-arguments bit: the callable takes raw arguments of any
         count, matching the source-level inference. */
      t->takes_arguments = 1;
      t->arity = 0;
      t->required = 0;
    } else {
      t->arity = count;
      uint32_t required = count;
      for (uint32_t k = 0; k < count; k++) {
        if (pflags & (1u << k)) {
          required = k;
          break;
        }
      }
      t->required = required;
    }
    t->parameters = source_alloc(&r->f->arena,
                                 (count ? count : 1) * sizeof *t->parameters);
    for (uint32_t k = 0; k < count; k++) {
      t->parameters[k] = read_type(r, p->descriptors[at + 2 + k]);
    }
    t->result = read_type(r, p->descriptors[at + 2 + count]);
    if (flags & ZX_TYPE_FN_PROPERTIES) {
      uint32_t property_at = flags_at + 1 + !!(flags & ZX_TYPE_FN_PARAM_FLAGS);
      Type *properties = read_type(r, p->descriptors[property_at]);
      t->properties = properties->properties;
    }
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
  case ZX_TYPE_ALIAS: {
    /* The target precedes the alias; NAMED edges hold the registered
       placeholder, so the target's shape is copied into it in place. */
    Type *target = read_type(r, p->descriptors[at + 2]);
    const char *name = descriptor_text(r, p->descriptors[at + 1]);
    Type *placeholder = NULL;
    for (uint32_t i = 0; i < r->named_count && !placeholder; i++) {
      if (!strcmp(r->names[i], name)) {
        placeholder = r->named[i];
      }
    }
    if (placeholder && placeholder != target) {
      *placeholder = *target;
      t = placeholder;
    } else {
      t = target;
    }
    break;
  }
  case ZX_TYPE_LITERAL: {
    /* A literal keeps its value so narrowing and comparisons stay exact. */
    uint32_t kind = p->descriptors[at + 1];
    const char *text = descriptor_text(r, p->descriptors[at + 2]);
    t = frontend_primitive(r->f, TYPE_LITERAL);
    t->element = frontend_primitive(r->f, kind == 3   ? ZX_STRING
                                    : kind == 2 ? ZX_BOOLEAN
                                                : ZX_NUMBER);
    t->name = text;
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
    uint32_t tag = p->descriptors[at] & TYPE_RECORD_TAG_MASK;
    if (tag == ZX_TYPE_OBJECT || tag == ZX_TYPE_ALIAS) {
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
          Node *node =
              source_node(source, tag == ZX_TYPE_ALIAS ? N_TYPE : N_INTERFACE, 0);
          node->text = text;
          if (tag == ZX_TYPE_ALIAS) {
            /* The alias registers a placeholder so NAMED edges to the name
               resolve; it takes its target's shape once the table is read. */
            Type *record = frontend_primitive(f, TYPE_UNKNOWN);
            r->names[r->named_count] = text;
            r->named[r->named_count++] = record;
            if (r->alias_count == r->alias_capacity) {
              r->alias_capacity = r->alias_capacity ? r->alias_capacity * 2 : 8;
              r->alias_syms =
                  grow(r->alias_syms, r->alias_capacity, sizeof *r->alias_syms);
              r->alias_at = grow(r->alias_at, r->alias_capacity, sizeof *r->alias_at);
            }
            r->alias_syms[r->alias_count] =
                type_exports ? frontend_declare(f, type_exports, text, node, 1) : NULL;
            if (r->alias_syms[r->alias_count]) {
              r->alias_syms[r->alias_count]->type = record;
            }
            r->alias_at[r->alias_count++] = at;
          } else {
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
  for (uint32_t i = 0; i < r->alias_count; i++) {
    if (r->alias_syms[i]) {
      r->alias_syms[i]->type = read_type(r, r->alias_at[i]);
    }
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
  free(r->alias_syms);
  free(r->alias_at);
  free(r);
}
