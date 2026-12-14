#include "source.h"
#include <stdlib.h>
#include <string.h>

struct Allocation {
  Allocation *next;
  size_t used, capacity;
  max_align_t alignment;
  unsigned char data[];
};

void *source_alloc(Arena *arena, size_t size) {
  size_t align = _Alignof(max_align_t);
  if (size > SIZE_MAX - align - sizeof(Allocation)) {
    zx_error("source size overflow");
  }
  size = (size + align - 1) & ~(align - 1);
  Allocation *p = arena->allocations;
  if (!p || size > p->capacity - p->used) {
    size_t capacity = size > 65536 ? size : 65536;
    p = calloc(1, sizeof *p + capacity);
    if (!p) {
      zx_error("out of memory");
    }
    p->capacity = capacity;
    p->next = arena->allocations;
    arena->allocations = p;
  }
  void *result = p->data + p->used;
  p->used += size;
  return result;
}

char *source_text(Arena *arena, const char *text, size_t length) {
  char *p = source_alloc(arena, length + 1);
  memcpy(p, text, length);
  return p;
}

void source_free(Arena *arena) {
  arena->positions = NULL;
  arena->diagnostics = NULL;
  arena->diagnostic_count = 0;
  while (arena->allocations) {
    Allocation *p = arena->allocations;
    arena->allocations = p->next;
    free(p);
  }
}

typedef struct SourceDiagnostic {
  struct SourceDiagnostic *next;
  Source *source;
  size_t at;
  char message[];
} SourceDiagnostic;

static void print_position(Source *s, size_t at) {
  for (SourcePosition *p = s->arena ? s->arena->positions : NULL; p; p = p->previous) {
    if (p->generated == s && p->offset <= at) {
      s = p->original;
      at = p->origin;
      break;
    }
  }
  size_t line = 1, column = 1;
  for (size_t i = 0; i < at && i < s->length; i++) {
    if (s->text[i] == '\n') {
      line++;
      column = 1;
    } else {
      column++;
    }
  }
  fprintf(stderr, "%s:%zu:%zu: ", s->path, line, column);
}

void source_diagnostic(Source *s, size_t at, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int length = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (length < 0) {
    source_error(s, at, "cannot format source diagnostic");
  }
  Arena *arena = s->arena;
  SourceDiagnostic *item = source_alloc(arena, sizeof *item + (size_t)length + 1);
  item->source = s;
  item->at = at;
  va_start(args, format);
  vsnprintf(item->message, (size_t)length + 1, format, args);
  va_end(args);
  /* Checking a class or a forward reference can visit later declarations
   * first. Keep a reverse list so sequential diagnostics prepend cheaply. */
  SourceDiagnostic **slot = &arena->diagnostics;
  while (*slot && (*slot)->source == s && (*slot)->at > at) {
    slot = &(*slot)->next;
  }
  for (SourceDiagnostic *p = *slot; p && p->source == s && p->at == at; p = p->next) {
    if (!strcmp(p->message, item->message)) {
      return;
    }
  }
  item->next = *slot;
  *slot = item;
  arena->diagnostic_count++;
}

static void print_diagnostics(Arena *arena) {
  SourceDiagnostic *ordered = NULL;
  while (arena && arena->diagnostics) {
    SourceDiagnostic *item = arena->diagnostics;
    arena->diagnostics = item->next;
    item->next = ordered;
    ordered = item;
  }
  for (SourceDiagnostic *p = ordered; p; p = p->next) {
    print_position(p->source, p->at);
    fprintf(stderr, "%s\n", p->message);
  }
}

void source_finish_diagnostics(Arena *arena) {
  if (arena->diagnostics) {
    print_diagnostics(arena);
    exit(1);
  }
}

_Noreturn void source_error(Source *s, size_t at, const char *format, ...) {
  /* Only a parser diagnostic inside a constant script belongs to the runtime
   * call. Unsupported compiler operations and binding failures remain fatal. */
  if (s->arena && s->arena->script_syntax && !strncmp(format, "TS1", 3) &&
      strspn(format + 3, "0123456789") == 3 && format[6] == ':') {
    longjmp(*s->arena->script_syntax, 1);
  }
  print_diagnostics(s->arena);
  print_position(s, at);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  exit(1);
}

Node *source_node(Source *s, int kind, size_t start) {
  Node *n = source_alloc(s->arena, sizeof *n);
  n->kind = kind;
  n->source = s;
  n->start = start;
  return n;
}
