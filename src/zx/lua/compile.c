/* Runtime compilation for load, loadstring, dofile and loadfile. Programs
   that call them link the Lua lexer, parser and lowering; this file bridges
   the compiler-side frontend onto a running runtime: it appends the new
   functions and strings to the program and hands back a closure that the
   interpreter runs. Syntax errors return nil plus Lua's "name:line: message
   near 'token'" text instead of stopping the program. */
#include "../../compiler/lua/lua.h"
#include "../../compiler/packages.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Runtime chunks use the running module system, not build-time packages. */
char *package_resolve(Frontend *frontend, const char *import, PackageImport kind) {
  (void)frontend;
  (void)import;
  (void)kind;
  return NULL;
}

char *package_find_root(Arena *arena, const char *directory) {
  (void)arena;
  (void)directory;
  return NULL;
}

/* One compile runs at a time; the frontend reports failures by longjmp. */
static struct {
  jmp_buf failure;
  char *message;
  uint32_t *table;
  size_t capacity;
} compile;

struct Allocation {
  Allocation *next;
  size_t used, capacity;
  unsigned char data[];
};

void *source_alloc(Arena *arena, size_t size) {
  size_t align = _Alignof(max_align_t);
  if (size > SIZE_MAX - align - sizeof(Allocation)) {
    zx_error("source size overflow");
  }
  size = (size + align - 1) & ~(align - 1);
  Allocation *block = arena->allocations;
  if (!block || size > block->capacity - block->used) {
    size_t capacity = size > 65536 ? size : 65536;
    block = calloc(1, sizeof *block + capacity);
    if (!block) {
      zx_error("out of memory");
    }
    block->capacity = capacity;
    block->next = arena->allocations;
    arena->allocations = block;
  }
  void *result = block->data + block->used;
  block->used += size;
  return result;
}

char *source_text(Arena *arena, const char *text, size_t length) {
  char *volatile copy = source_alloc(arena, length + 1);
  memcpy(copy, text, length);
  copy[length] = 0;
  return copy;
}

void source_free(Arena *arena) {
  while (arena->allocations) {
    Allocation *block = arena->allocations;
    arena->allocations = block->next;
    free(block);
  }
}

_Noreturn void source_error(Source *s, size_t at, const char *format, ...) {
  size_t line = 1;
  for (size_t i = 0; i < at && i < s->length; i++) {
    if (s->text[i] == '\n') {
      line++;
    }
  }
  char detail[512];
  va_list args;
  va_start(args, format);
  vsnprintf(detail, sizeof detail, format, args);
  va_end(args);
  char message[1024];
  snprintf(message, sizeof message, "%s:%zu: %s", s->path, line, detail);
  free(compile.message);
  compile.message = strdup(message);
  longjmp(compile.failure, 1);
}

static void *grow(void *data, size_t count, size_t width) {
  if (count > SIZE_MAX / width) {
    zx_error("source size overflow");
  }
  void *p = realloc(data, count ? count * width : width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint64_t string_hash(const uint16_t *units, size_t length) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < length; i++) {
    h = (h ^ units[i]) * 1099511628211ULL;
  }
  return h;
}

/* The string table starts empty on every compile; it interns into the
   running program the same way the compiler driver does at build time. */
uint32_t frontend_units(Frontend *f, const uint16_t *units, size_t length) {
  ZxProgram *p = &f->runtime->program;
  if (p->string_count >= compile.capacity / 2) {
    /* The first insertion also interns the running image, which can already
       contain thousands of strings. Always leave room for an empty bucket. */
    size_t capacity = compile.capacity ? compile.capacity : 256;
    while (p->string_count >= capacity / 2) {
      if (capacity > SIZE_MAX / 2) {
        zx_error("string table size overflow");
      }
      capacity *= 2;
    }
    uint32_t *table = calloc(capacity, sizeof *table);
    if (!table) {
      zx_error("out of memory");
    }
    for (uint32_t i = 0; i < p->string_count; i++) {
      ZxHeap *text = p->strings[i].heap;
      size_t at = string_hash(text->text, text->length) & (capacity - 1);
      while (table[at]) {
        at = (at + 1) & (capacity - 1);
      }
      table[at] = i + 1;
    }
    free(compile.table);
    compile.table = table;
    compile.capacity = capacity;
  }
  size_t at = string_hash(units, length) & (compile.capacity - 1);
  while (compile.table[at]) {
    uint32_t i = compile.table[at] - 1;
    ZxHeap *text = p->strings[i].heap;
    if (text->length == length && !memcmp(text->text, units, length * 2)) {
      return i;
    }
    at = (at + 1) & (compile.capacity - 1);
  }
  uint32_t i = p->string_count++;
  p->strings = grow(p->strings, p->string_count, sizeof *p->strings);
  p->strings[i] = zx_string(f->runtime, units, length);
  compile.table[at] = i + 1;
  return i;
}

uint32_t frontend_string(Frontend *f, const char *s, size_t length) {
  uint16_t *units = malloc((length + 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  size_t n = 0;
  for (size_t i = 0; i < length;) {
    uint32_t code = (unsigned char)s[i++];
    if (code >= 128) {
      unsigned count = (code & 224) == 192   ? 1
                       : (code & 240) == 224 ? 2
                       : (code & 248) == 240 ? 3
                                             : 0;
      code &= count == 1 ? 31 : count == 2 ? 15 : 7;
      if (!count || length - i < count) {
        free(units);
        zx_error("invalid UTF-8 in source");
      }
      for (unsigned j = 0; j < count; j++) {
        unsigned char byte = s[i++];
        if ((byte & 192) != 128) {
          free(units);
          zx_error("invalid UTF-8 in source");
        }
        code = (code << 6) | (byte & 63);
      }
    }
    if (code > 0x10ffff) {
      free(units);
      zx_error("invalid Unicode in source");
    }
    if (code > 0xffff) {
      code -= 0x10000;
      units[n++] = 0xd800 + (code >> 10);
      units[n++] = 0xdc00 + (code & 1023);
    } else {
      units[n++] = code;
    }
  }
  uint32_t index = frontend_units(f, units, n);
  free(units);
  return index;
}

uint32_t frontend_name(Frontend *f, const char *s) {
  return frontend_string(f, s, strlen(s));
}

SourceModule *frontend_load_path(Frontend *f, const char *path, int runtime) {
  (void)f;
  (void)path;
  (void)runtime;
  /* Compiled programs resolve require through the running module system.
     There is no compiler here to load further source files, so parsing
     falls back to a plain call to the global require. */
  return NULL;
}

/* Lua's chunkid: @file keeps the path, =name keeps the rest, anything else
   becomes [string "..."] built from the first line of the source. */
static char *chunkid(Arena *arena, const char *name, const char *source,
                     size_t length) {
  char buffer[160];
  if (name && (name[0] == '=' || name[0] == '@')) {
    return source_text(arena, name + 1, strlen(name + 1));
  }
  size_t keep = 64;
  if (name) {
    keep = strlen(name);
    if (keep > 120) {
      keep = 120;
    }
    snprintf(buffer, sizeof buffer, "[string \"%.*s\"]", (int)keep, name);
  } else {
    size_t line = 0;
    while (line < length && line < keep && source[line] != '\n') {
      line++;
    }
    snprintf(buffer, sizeof buffer, "[string \"%.*s\"]", (int)line, source);
  }
  return source_text(arena, buffer, strlen(buffer));
}

/* Keep the arena and module in the caller. Objects modified after setjmp
   would have indeterminate values here after a parser or lowering failure. */
static int compile_chunk(Frontend *f, SourceModule *m) {
  if (setjmp(compile.failure)) {
    return 0;
  }
  ZxProgram *p = &f->runtime->program;
  m->lua = lua_parse(f, m);
  m->index = p->module_count++;
  p->modules = grow(p->modules, p->module_count, sizeof *p->modules);
  memset(&p->modules[m->index], 0, sizeof *p->modules);
  p->modules[m->index].id = frontend_name(f, m->source.path);
  lua_lower(f, m, 1);
  return 1;
}

/* Compiles SOURCE into the running program and returns the chunk closure.
   On a syntax error this returns void and sets PROBLEM to Lua's message. */
ZxValue zx_lua_compile(ZxRuntime *r, const char *text, size_t length, const char *name,
                       const char **problem) {
  *problem = NULL;
  free(compile.message);
  free(compile.table);
  compile.message = NULL;
  compile.table = NULL;
  compile.capacity = 0;
  Frontend f = {.runtime = r};
  SourceModule m;
  memset(&m, 0, sizeof m);
  char *display = chunkid(&f.arena, name, text, length);
  char path[512];
  snprintf(path, sizeof path, "/ziran-runtime/%s", display);
  m.path = source_text(&f.arena, path, strlen(path));
  m.source.path = display;
  m.source.text = source_text(&f.arena, text, length);
  m.source.length = length;
  m.source.arena = &f.arena;
  f.modules = &m;
  f.entry_dir = source_text(&f.arena, "/ziran-runtime", strlen("/ziran-runtime"));
  ZxProgram *p = &r->program;
  uint32_t functions = p->function_count, modules = p->module_count,
           strings = p->string_count;
  if (!compile_chunk(&f, &m)) {
    /* Lowering can also reject a chunk (e.g. a missing goto label). Do not
       expose a half-built module with unallocated globals to the collector. */
    while (p->function_count > functions) {
      ZxFunction *fn = &p->functions[--p->function_count];
      for (uint32_t i = 0; i < fn->length; i++) {
        free(fn->code[i].args);
      }
      free(fn->code);
      free(fn->parameters);
    }
    p->module_count = modules;
    p->string_count = strings;
    *problem = compile.message ? compile.message : "syntax error";
    source_free(&f.arena);
    free(compile.table);
    compile.table = NULL;
    compile.capacity = 0;
    return zx_void();
  }
  ZxModule *module = &p->modules[m.index];
  module->globals = calloc(module->slots ? module->slots : 1, sizeof *module->globals);
  if (!module->globals) {
    zx_error("out of memory");
  }
  /* Runtime functions have no compiled code, so the interpreter must run
     them even in ahead-of-time builds; compiled functions keep their code. */
  r->interpreted = 1;
  /* The chunk fills this cell with its environment at startup; setfenv
     on the returned closure writes it. */
  ZxValue env = zx_cell(r, zx_void());
  ZxValue closure = zx_closure(r, module->init, &env, 1);
  source_free(&f.arena);
  free(compile.table);
  compile.table = NULL;
  compile.capacity = 0;
  return closure;
}
