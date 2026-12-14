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
  size_t at, end;
  int syntax;
  unsigned long code;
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
    const unsigned char *text = (const unsigned char *)s->text;
    unsigned char ch = text[i];
    if (ch == '\r' || ch == '\n') {
      if (ch != '\n' || !i || text[i - 1] != '\r') {
        line++;
      }
      column = 1;
    } else if (ch == 0xe2 && i + 2 < s->length && text[i + 1] == 0x80 &&
               (text[i + 2] == 0xa8 || text[i + 2] == 0xa9)) {
      line++;
      column = 1;
      i += 2;
    } else if ((ch & 0xc0) != 0x80) {
      /* Offsets in the parser are bytes. TypeScript reports UTF-16 columns. */
      column += ch >= 0xf0 ? 2 : 1;
    }
  }
  fprintf(stderr, "%s:%zu:%zu: ", s->path, line, column);
}

static void record_diagnostic(Source *s, size_t at, size_t end, int syntax,
                              const char *format, va_list input) {
  va_list args;
  va_copy(args, input);
  int length = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (length < 0) {
    source_error(s, at, "cannot format source diagnostic");
  }
  Arena *arena = s->arena;
  SourceDiagnostic *item = source_alloc(arena, sizeof *item + (size_t)length + 1);
  item->source = s;
  item->at = at;
  item->end = end > at ? end : at;
  item->syntax = syntax;
  va_copy(args, input);
  vsnprintf(item->message, (size_t)length + 1, format, args);
  va_end(args);
  if (!strncmp(item->message, "TS", 2)) {
    item->code = strtoul(item->message + 2, NULL, 10);
  }
  /* Checking a class or a forward reference can visit later declarations
   * first. Keep a reverse list so sequential diagnostics prepend cheaply. */
  SourceDiagnostic **slot = &arena->diagnostics;
  while (*slot && (*slot)->source == s && (*slot)->at >= at) {
    SourceDiagnostic *p = *slot;
    if (p->at == at) {
      /* A failed scan can also leave the parser expecting a token at the
       * same offset. Preserve the first syntax error at that position. */
      if (syntax && p->syntax) {
        return;
      }
      if (p->end == item->end && !strcmp(p->message, item->message)) {
        p->syntax |= syntax;
        return;
      }
      if (p->end < item->end || (p->end == item->end && p->code < item->code)) {
        break;
      }
    }
    slot = &p->next;
  }
  item->next = *slot;
  *slot = item;
  arena->diagnostic_count++;
}

void source_diagnostic(Source *s, size_t at, const char *format, ...) {
  va_list args;
  va_start(args, format);
  record_diagnostic(s, at, at, 0, format, args);
  va_end(args);
}

/* Two nested expressions can start at the same token. TypeScript orders
 * the shorter span first and de-duplicates only identical spans. */
void source_range_diagnostic(Source *s, size_t at, size_t end, const char *format,
                             ...) {
  va_list args;
  va_start(args, format);
  record_diagnostic(s, at, end, 0, format, args);
  va_end(args);
}

void source_syntax_diagnostic(Source *s, size_t at, const char *format, ...) {
  /* A constant eval or Function body must raise its own SyntaxError, even
   * when the scanner can recover and read the rest of the outer file. */
  if (s->arena->script_syntax) {
    longjmp(*s->arena->script_syntax, 1);
  }
  va_list args;
  va_start(args, format);
  record_diagnostic(s, at, at, 1, format, args);
  va_end(args);
}

static void print_diagnostics(Arena *arena) {
  SourceDiagnostic *ordered = NULL;
  while (arena && arena->diagnostics) {
    SourceDiagnostic *item = arena->diagnostics;
    arena->diagnostics = item->next;
    item->next = ordered;
    ordered = item;
  }
  /* A malformed source has no reliable semantic result. Preserve all its
   * parser errors, and keep diagnostics for other files independent. */
  Source *source = NULL;
  int malformed = 0;
  for (SourceDiagnostic *p = ordered; p; p = p->next) {
    if (source != p->source) {
      source = p->source;
      malformed = 0;
      for (SourceDiagnostic *q = ordered; q && !malformed; q = q->next) {
        malformed = q->source == source && q->syntax;
      }
    }
    if (!p->syntax && malformed) {
      continue;
    }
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

static _Noreturn void fatal_diagnostic(Source *s, size_t at, int syntax,
                                       const char *format, va_list args) {
  /* Only a parser diagnostic inside a constant script belongs to the runtime
   * call. Unsupported compiler operations and binding failures remain fatal. */
  if (s->arena && s->arena->script_syntax &&
      (syntax || (!strncmp(format, "TS1", 3) && strspn(format + 3, "0123456789") == 3 &&
                  format[6] == ':'))) {
    longjmp(*s->arena->script_syntax, 1);
  }
  if (s->arena && s->arena->diagnostics && !strncmp(format, "TS", 2)) {
    record_diagnostic(s, at, at, syntax, format, args);
    print_diagnostics(s->arena);
  } else {
    print_diagnostics(s->arena);
    print_position(s, at);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
  }
  exit(1);
}

_Noreturn void source_error(Source *s, size_t at, const char *format, ...) {
  va_list args;
  va_start(args, format);
  fatal_diagnostic(s, at, 0, format, args);
}

_Noreturn void source_syntax_error(Source *s, size_t at, const char *format, ...) {
  va_list args;
  va_start(args, format);
  fatal_diagnostic(s, at, 1, format, args);
}

Node *source_node(Source *s, int kind, size_t start) {
  Node *n = source_alloc(s->arena, sizeof *n);
  n->kind = kind;
  n->source = s;
  n->start = start;
  return n;
}
