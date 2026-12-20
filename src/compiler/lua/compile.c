/* Runtime compilation for load, loadstring, dofile and loadfile. Programs
   that call them link the Lua lexer, parser and lowering; this file bridges
   the compiler-side frontend onto a running runtime: it appends the new
   functions and strings to the program and hands back a closure that the
   interpreter runs. Syntax errors return nil plus Lua's "name:line: message
   near 'token'" text instead of stopping the program. */
#include "lua.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each VM owns its incremental compiler. The immutable loader registration
   roots its data even if a chunk replaces the public load function. */
typedef struct {
  struct FrontendStringPool pool;
  char *message;
} ChunkCompiler;

static void dispose_compiler(void *data) {
  ChunkCompiler *compiler = data;
  free(compiler->pool.slots);
  free(compiler->message);
  free(compiler);
}

static const ZxClass compiler_class = {"chunk compiler", dispose_compiler, NULL};
static const char loader_name[] = "lua.load";

void zx_lua_register_compiler(ZxRuntime *r, ZxNative loader) {
  ChunkCompiler *compiler = calloc(1, sizeof *compiler);
  if (!compiler) {
    zx_error("out of memory");
  }
  ZxValue state = zx_userdata(r, &compiler_class, compiler, zx_void());
  zx_register_native_with_captures(r, loader_name, loader, &state, 1);
}

static ChunkCompiler *chunk_compiler(ZxRuntime *r) {
  ZxValue loader = zx_native(r, zx_utf8(r, loader_name));
  ChunkCompiler *compiler =
      loader.heap->length == 1
          ? zx_userdata_data(loader.heap->items[0], &compiler_class)
          : NULL;
  if (!compiler) {
    zx_error("invalid chunk compiler registration");
  }
  return compiler;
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
  size_t size = strlen(message) + 1;
  s->arena->script_error = malloc(size);
  if (!s->arena->script_error) {
    zx_error("out of memory");
  }
  memcpy(s->arena->script_error, message, size);
  longjmp(*s->arena->script_syntax, 1);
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

/* Runtime chunks lower against the library module the image already carries:
   every library read compiles to a GLOBAL_GET on that module's exports. The
   compile-time flow loads modules/lua again, but at runtime the module is
   already in the image, so match it by its full entry-name export set and
   hand the frontend the module index and the entry slots. */
static void resolve_library(Frontend *f, SourceModule *m) {
  static const char *const names[] = LUA_LIBRARY_ENTRIES;
  const size_t count = sizeof names / sizeof names[0];
  ZxRuntime *r = f->runtime;
  ZxProgram *p = &r->program;
  SourceModule *library = source_alloc(&f->arena, sizeof *library);
  Symbol *entries = source_alloc(&f->arena, count * sizeof *entries);
  LuaModule *lua = m->lua;
  int slots[LUA_LIB_COUNT];
  for (uint32_t i = 0; i < p->module_count; i++) {
    unsigned char found[LUA_LIB_COUNT] = {0};
    for (size_t k = 0; k < count; k++) {
      slots[k] = -1;
    }
    ZxModule *module = &p->modules[i];
    for (uint32_t j = 0; j < module->export_count; j++) {
      char *name = zx_to_utf8(r, p->strings[module->exports[j].name]);
      for (size_t k = 0; k < count; k++) {
        if (!found[k] && !strcmp(name, names[k])) {
          found[k] = 1;
          slots[k] = (int)module->exports[j].slot;
          break;
        }
      }
      free(name);
    }
    unsigned char complete = 1;
    for (size_t k = 0; k < count; k++) {
      if (!found[k]) {
        complete = 0;
        break;
      }
    }
    if (complete) {
      library->index = (int)i;
      for (size_t k = 0; k < count; k++) {
        entries[k].name = names[k];
        entries[k].slot = slots[k];
      }
      lua->library = library;
      for (size_t k = 0; k < count; k++) {
        lua->entries[k] = &entries[k];
      }
      return;
    }
  }
  zx_error("load requires the ziran/lua library module in the image");
}

/* Keep the arena and module in the caller. Objects modified after setjmp
   would have indeterminate values here after a parser or lowering failure. */
static int compile_chunk(Frontend *f, SourceModule *m) {
  jmp_buf failure;
  f->arena.script_syntax = &failure;
  if (setjmp(failure)) {
    return 0;
  }
  ZxProgram *p = &f->runtime->program;
  m->lua = lua_parse(f, m, NULL);
  resolve_library(f, m);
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
  ChunkCompiler *compiler = chunk_compiler(r);
  free(compiler->message);
  compiler->message = NULL;
  Frontend f = {.runtime = r, .string_pool = &compiler->pool};
  SourceModule m;
  memset(&m, 0, sizeof m);
  char *display = chunkid(&f.arena, name, text, length);
  m.path = display;
  m.source.path = display;
  m.source.text = source_text(&f.arena, text, length);
  m.source.length = length;
  m.source.arena = &f.arena;
  f.modules = &m;
  ZxProgram *p = &r->program;
  uint32_t functions = p->function_count, modules = p->module_count,
           strings = p->string_count;
  if (!compile_chunk(&f, &m)) {
    /* Lowering can also reject a chunk (e.g. a missing goto label). Do not
       expose a half-built module with unallocated globals to the collector. */
    while (p->function_count > functions) {
      zx_dispose_function(&p->functions[--p->function_count]);
    }
    p->module_count = modules;
    *problem = compiler->message = f.arena.script_error;
    source_free(&f.arena);
    if (p->string_count != strings) {
      p->string_count = strings;
      /* A binary append could bring the count back to its rejected value. */
      free(compiler->pool.slots);
      compiler->pool = (struct FrontendStringPool){0};
    }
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
  return closure;
}
