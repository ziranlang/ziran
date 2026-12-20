#include "dump.h"
#include "library.h"
#include "../../compiler/codegen/compiler.h"
#include "../opcodes.h"
#include <stdlib.h>
#include <string.h>

/* Standalone Lua chunks wrap ZX images. They contain one module and the
   prototype tree, with no live environments, services or resources. */
static const char binary_header[] = "\033ZXL1";

typedef struct {
  ZxRuntime *r;
  const ZxProgram *source;
  ZxProgram chunk;
  uint32_t *functions;
  uint32_t *strings;
  uint32_t module;
} Dump;

static void *allocate(void *memory, size_t count, size_t stride) {
  if (count > SIZE_MAX / stride) {
    zx_error("binary chunk is too large");
  }
  void *next = realloc(memory, count ? count * stride : stride);
  if (!next) {
    zx_error("out of memory");
  }
  return next;
}

static uint32_t *new_map(uint32_t count) {
  uint32_t *map = allocate(NULL, count, sizeof *map);
  for (uint32_t i = 0; i < count; i++) {
    map[i] = UINT32_MAX;
  }
  return map;
}

static int string_ref(Dump *dump, uint32_t *ref) {
  if (*ref >= dump->source->string_count) {
    return 0;
  }
  if (dump->strings[*ref] == UINT32_MAX) {
    uint32_t index = dump->chunk.string_count++;
    dump->strings[*ref] = index;
    dump->chunk.strings[index] = dump->source->strings[*ref];
  }
  *ref = dump->strings[*ref];
  return 1;
}

static int native_ref(const ZxProgram *p, uint32_t ref) {
  static const char *const names[] = {"lua.open",     "lua.load",   "lua.loadstring",
                                      "lua.loadfile", "lua.dofile", "lua.require"};
  if (ref >= p->string_count) {
    return 0;
  }
  const ZxHeap *text = p->strings[ref].heap;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    const char *name = names[i];
    if (text->length != strlen(name)) {
      continue;
    }
    size_t j = 0;
    while (j < text->length && text->text[j] == (unsigned char)name[j]) {
      j++;
    }
    if (j == text->length) {
      return 1;
    }
  }
  return 0;
}

static int enqueue(Dump *dump, uint32_t index) {
  if (index >= dump->source->function_count) {
    return 0;
  }
  /* Resident images decode a body the first time its function runs, and a
     dump reaches functions no caller has run yet. Decode on demand: only an
     undecoded resident body carries a body pointer — dynamically compiled
     and binary-loaded functions own materialized code and none, so decoding
     them through the resident reader would read past the image. */
  if (dump->source->functions[index].body) {
    zx_lazy_function(dump->r, index);
  }
  const ZxFunction *fn = &dump->source->functions[index];
  if (fn->module != dump->module || fn->result != ZX_RESULT_PACK) {
    return 0;
  }
  if (dump->functions[index] == UINT32_MAX) {
    uint32_t next = dump->chunk.function_count++;
    dump->functions[index] = next;
    dump->chunk.functions[next] = *fn;
    dump->chunk.functions[next].module = index;
    dump->chunk.functions[next].code = NULL;
  }
  return 1;
}

/* Resolve all index-bearing operands and admit the compiler's Lua instruction
   set. A binary string may come from anywhere, including outside this runtime. */
static int relocate(Dump *dump, const ZxFunction *fn, ZxInstruction *op,
                    uint32_t module, uint32_t base, int encoding) {
  uint32_t *a = op->args;
  switch (op->op) {
  case ZX_OP_UNDEFINED:
  case ZX_OP_NULL:
  case ZX_OP_NUMBER:
  case ZX_OP_BOOLEAN:
  case ZX_OP_MOVE:
  case ZX_OP_LOCAL_GET:
  case ZX_OP_LOCAL_SET:
  case ZX_OP_LOCAL_NEW:
  case ZX_OP_CELL_LOCAL:
  case ZX_OP_CELL_CAPTURE:
  case ZX_OP_CAPTURE_GET:
  case ZX_OP_CAPTURE_SET:
  case ZX_OP_BINARY:
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_CALL:
  case ZX_OP_RETURN:
  case ZX_OP_ARGUMENT:
  case ZX_OP_VARARGS:
  case ZX_OP_LINE:
  case ZX_OP_CLEAR:
    return 1;
  case ZX_OP_GLOBAL_GET:
  case ZX_OP_GLOBAL_SET: {
    size_t which = op->op == ZX_OP_GLOBAL_GET ? 1 : 0;
    if (a[which] == dump->module) {
      if (a[which + 1] >= dump->source->modules[dump->module].slots) {
        return 0;
      }
      a[which] = encoding ? 0 : module;
      return 1;
    }
    /* Lua functions reach the bridge entries through the library module's
       globals. The dump gives that module its own ordinary image module;
       loading maps it back to absolute module zero. */
    uint32_t library = encoding ? 0 : 1;
    if (a[which] != (encoding ? 0 : 1) ||
        a[which + 1] >= dump->source->modules[library].slots) {
      return 0;
    }
    if (encoding) {
      a[which] = 1;
    } else {
      a[which] = 0;
    }
    return 1;
  }
  case ZX_OP_CLOSURE:
    if (a[1] >= dump->source->function_count || dump->source->functions + a[1] <= fn ||
        op->count - 2 != dump->source->functions[a[1]].captures ||
        (encoding && !enqueue(dump, a[1]))) {
      return 0;
    }
    a[1] = encoding ? dump->functions[a[1]] : a[1] + base;
    return 1;
  case ZX_OP_NATIVE:
    return native_ref(dump->source, a[1]) && string_ref(dump, &a[1]);
  case ZX_OP_STRING:
    return string_ref(dump, &a[1]);
  default:
    return 0;
  }
}

/* Relocates the string ids in a function's debug records and copies both
   records into the dump chunk with dump-owned storage. */
static int copy_debug(Dump *dump, ZxFunction *to, const ZxFunction *from) {
  if (from->debug_info) {
    to->debug_info = allocate(NULL, from->debug_info_count, sizeof *to->debug_info);
    memcpy(to->debug_info, from->debug_info,
           from->debug_info_count * sizeof *to->debug_info);
    for (uint32_t i = 2; i < to->debug_info_count; i++) {
      if (!string_ref(dump, &to->debug_info[i])) {
        return 0;
      }
    }
  }
  if (from->debug_scope) {
    to->debug_scope = allocate(NULL, from->debug_scope_len, sizeof *to->debug_scope);
    memcpy(to->debug_scope, from->debug_scope,
           from->debug_scope_len * sizeof *to->debug_scope);
    for (uint32_t k = 2; k + 1 < to->debug_scope_len; k += 2) {
      if (!string_ref(dump, &to->debug_scope[k])) {
        return 0;
      }
    }
  }
  return 1;
}

static int copy_code(Dump *dump, ZxFunction *to, const ZxFunction *from) {
  to->code = calloc(from->length, sizeof *to->code);
  if (!to->code) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < from->length; i++) {
    ZxInstruction op = from->code[i];
    op.args = allocate(NULL, op.count, sizeof *op.args);
    memcpy(op.args, from->code[i].args, op.count * sizeof *op.args);
    to->code[i] = op;
    if (!relocate(dump, from, &to->code[i], 0, 0, 1) || !copy_debug(dump, to, from)) {
      return 0;
    }
  }
  return 1;
}

ZxValue lua_dump(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue value = lua_argument(args, n, 0);
  if (value.type != ZX_FUNCTION) {
    lua_type_error(0, "dump", "function", value);
  }
  ZxProgram *p = &r->program;
  uint32_t index = value.heap->function;
  if (value.heap->builtin != ZX_HEAP_CLOSURE || index >= p->function_count ||
      p->functions[index].result != ZX_RESULT_PACK ||
      p->functions[index].captures != 1) {
    zx_error("unable to dump given function");
  }
  if (p->function_count > UINT32_MAX - 2) {
    zx_error("binary chunk is too large");
  }
  uint32_t module = p->functions[index].module;
  /* Module zero is the dumped Lua module; module one describes only the
     host-library globals its code may reference. */
  ZxModule image_modules[] = {p->modules[module], p->modules[0]};
  image_modules[0].globals = NULL;
  image_modules[0].export_count = 0;
  image_modules[0].exports = NULL;
  image_modules[1].globals = NULL;
  image_modules[1].exports =
      allocate(NULL, p->modules[0].export_count, sizeof *image_modules[1].exports);
  memcpy(image_modules[1].exports, p->modules[0].exports,
         p->modules[0].export_count * sizeof *image_modules[1].exports);
  for (uint32_t i = 0; i < p->modules[0].export_count; i++) {
    image_modules[1].exports[i].name = p->modules[0].exports[i].name;
    image_modules[1].exports[i].descriptor = UINT32_MAX;
  }
  Dump dump = {.r = r,
               .source = p,
               .chunk = {.modules = image_modules,
                         .module_count = 2,
                         .entry = -1,
                         .view = -1,
                         .root = 0},
               .module = module,
               .functions = new_map(p->function_count),
               .strings = new_map(p->string_count)};
  dump.chunk.functions = allocate(NULL, p->function_count + 2, sizeof *p->functions);
  dump.chunk.strings = allocate(NULL, p->string_count, sizeof *p->strings);
  int ok = string_ref(&dump, &image_modules[0].id) &&
           string_ref(&dump, &image_modules[1].id) && enqueue(&dump, index);
  for (uint32_t i = 0; ok && i < image_modules[1].export_count; i++) {
    ok = string_ref(&dump, &image_modules[1].exports[i].name);
  }
  uint32_t done = 0;
  for (; ok && done < dump.chunk.function_count; done++) {
    ZxFunction *fn = &dump.chunk.functions[done];
    /* Each queued prototype initially borrows the original's metadata. */
    uint32_t original = fn->module;
    fn->module = 0;
    ok = string_ref(&dump, &fn->name) && copy_code(&dump, fn, &p->functions[original]);
  }
  /* A module initializer has no arguments or return value. Give it one real
     captured-local closure value so graph reachability keeps the dumped
     prototype without manufacturing a caller that violates Lua capture
     layout. The loader discards this initializer after decoding. */
  uint32_t zero = 0, two = 2;
  uint32_t cell_args[] = {0, 0};
  uint32_t closure_args[] = {1, zero, 0};
  uint32_t result_args[] = {two};
  ZxInstruction init[] = {{ZX_OP_CELL_LOCAL, 2, cell_args},
                          {ZX_OP_CLOSURE, 3, closure_args},
                          {ZX_OP_UNDEFINED, 1, result_args},
                          {ZX_OP_RETURN, 1, result_args}};
  /* The host-library module needs its own ordinary initializer. It does not
     need to retain the Lua prototype; the dumped module's initializer does. */
  uint32_t library_args[] = {zero};
  ZxInstruction library_init[] = {{ZX_OP_UNDEFINED, 1, library_args},
                                  {ZX_OP_RETURN, 1, library_args}};
  uint32_t library_init_index = dump.chunk.function_count++;
  image_modules[1].init = library_init_index;
  dump.chunk.functions[library_init_index] = (ZxFunction){.name = image_modules[1].id,
                                                          .module = 1,
                                                          .registers = 1,
                                                          .length = 2,
                                                          .code = library_init};
  uint32_t init_index = dump.chunk.function_count++;
  image_modules[0].init = init_index;
  dump.chunk.functions[init_index] = (ZxFunction){.name = image_modules[0].id,
                                                  .registers = 3,
                                                  .locals = 1,
                                                  .length = 4,
                                                  .code = init};
  CompilerImage image =
      ok ? zx_encode_graph(&dump.chunk, NULL, zx_void()) : (CompilerImage){0};
  for (uint32_t i = 0; i < done; i++) {
    ZxFunction *fn = &dump.chunk.functions[i];
    for (uint32_t j = 0; fn->code && j < fn->length; j++) {
      free(fn->code[j].args);
    }
    free(fn->code);
    free(fn->debug_info);
    free(fn->debug_scope);
  }
  free(dump.chunk.functions);
  free(dump.chunk.strings);
  free(image_modules[1].exports);
  free(dump.functions);
  free(dump.strings);
  if (!ok) {
    zx_error("unable to dump given function");
  }
  size_t header = sizeof binary_header - 1;
  char *bytes = allocate(NULL, header + image.length, 1);
  memcpy(bytes, binary_header, header);
  memcpy(bytes + header, image.data, image.length);
  ZxValue result = zx_lua_string(r, bytes, header + image.length);
  free(bytes);
  free(image.data);
  return result;
}

int lua_binary_chunk(const char *text, size_t length) {
  return length && (unsigned char)text[0] == (unsigned char)binary_header[0];
}

ZxValue lua_load_binary(ZxRuntime *r, const char *text, size_t length,
                        const char **problem) {
  size_t header = sizeof binary_header - 1;
  ZxRuntime decoded = {0};
  char message[128];
  if (length < header || memcmp(text, binary_header, header) ||
      !zx_protected_load(&decoded, (const unsigned char *)text + header,
                         length - header, message, sizeof message)) {
    zx_dispose(&decoded);
    *problem = "bad header or malformed Lua binary chunk";
    return zx_void();
  }
  ZxProgram *p = &r->program, *chunk = &decoded.program;
  uint32_t strings = p->string_count, functions = p->function_count,
           module = p->module_count;
  int ok = chunk->module_count == 2 && !chunk->resource_count && chunk->entry == -1 &&
           chunk->view == -1 && chunk->function_count >= 3 &&
           chunk->modules[1].init == chunk->function_count - 2 &&
           chunk->modules[0].init == chunk->function_count - 1 &&
           !chunk->modules[0].export_count && chunk->functions[0].captures == 1 &&
           chunk->string_count <= UINT32_MAX - strings &&
           chunk->function_count <= UINT32_MAX - functions && module < UINT32_MAX;
  if (ok) {
    zx_dispose_function(&chunk->functions[--chunk->function_count]);
    zx_dispose_function(&chunk->functions[--chunk->function_count]);
  }
  Dump dump = {.source = chunk, .strings = new_map(chunk->string_count)};
  for (uint32_t i = 0; i < chunk->string_count; i++) {
    dump.strings[i] = strings + i;
  }
  for (uint32_t i = 0; ok && i < chunk->function_count; i++) {
    ZxFunction *fn = &chunk->functions[i];
    ok = fn->result == ZX_RESULT_PACK && fn->captures && string_ref(&dump, &fn->name);
    for (uint32_t j = 0; ok && j < fn->length; j++) {
      ok = relocate(&dump, fn, &fn->code[j], module, functions, 0);
    }
    fn->module = module;
  }
  free(dump.strings);
  if (!ok) {
    zx_dispose(&decoded);
    *problem = "invalid Lua binary chunk";
    return zx_void();
  }
  if (chunk->string_count) {
    p->strings =
        allocate(p->strings, strings + chunk->string_count, sizeof *p->strings);
  }
  for (uint32_t i = 0; i < chunk->string_count; i++) {
    const ZxHeap *s = chunk->strings[i].heap;
    p->strings[p->string_count++] = zx_string(r, s->text, s->length);
  }
  p->functions =
      allocate(p->functions, functions + chunk->function_count, sizeof *p->functions);
  memcpy(p->functions + functions, chunk->functions,
         chunk->function_count * sizeof *p->functions);
  p->function_count += chunk->function_count;
  chunk->function_count = 0;
  p->modules = allocate(p->modules, module + 1, sizeof *p->modules);
  ZxModule moved = chunk->modules[0];
  moved.id += strings;
  moved.init = functions;
  moved.globals = allocate(NULL, moved.slots, sizeof *moved.globals);
  /* The dumped initializer never runs. Unwritten slots must still be void
     before the module becomes visible to the collector. */
  memset(moved.globals, 0, moved.slots * sizeof *moved.globals);
  moved.exports = NULL;
  moved.types = NULL;
  p->modules[p->module_count++] = moved;
  chunk->modules[0].globals = NULL;
  zx_dispose(&decoded);
  r->interpreted = 1;
  ZxValue environment = zx_cell(r, zx_lua_globals(r));
  return zx_closure(r, functions, &environment, 1);
}
