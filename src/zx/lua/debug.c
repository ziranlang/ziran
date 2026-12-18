#include "library.h"
#include "../opcodes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ZxValue zx_lua_compile(ZxRuntime *, const char *, size_t, const char *, const char **);

static ZxFunction *lua_function(ZxRuntime *r, ZxValue fn) {
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_CLOSURE) {
    ZxFunction *function = &r->program.functions[fn.heap->function];
    if (function->result == ZX_RESULT_PACK) {
      return function;
    }
  }
  return NULL;
}

/* Resident images decode a function's body the first time it runs, and the
   metadata readers below need that body's debug info. Decode on demand —
   a no-op for bodies already decoded or for eager loads. */
static ZxFunction *decoded_function(ZxRuntime *r, ZxValue fn) {
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_CLOSURE) {
    zx_lazy_function(r, fn.heap->function);
  }
  return lua_function(r, fn);
}

static const uint32_t *function_info(const ZxFunction *function) {
  return function ? function->debug_info : NULL;
}

/* Levels count Lua-source frames: the runtime's bridge frames fold into
   the call they carry, so level 1 is the function running at TOP. */
static ZxFrame *lua_frame(ZxRuntime *r, ZxFrame *top, long long level) {
  if (level < 1 || level > UINT32_MAX) {
    return NULL;
  }
  return zx_lua_frame_above(r, top, (unsigned)(level - 1));
}

static ZxValue debug_thread(ZxRuntime *r, const ZxValue *args, size_t n, size_t *offset,
                            ZxFrame **frame) {
  ZxValue thread = lua_argument(args, n, 0);
  if (lua_debug_thread_frame(r, thread, frame)) {
    *offset = 1;
    return thread;
  }
  *offset = 0;
  *frame = r->frame;
  return lua_debug_current_thread(r);
}

static char *function_source(ZxRuntime *r, ZxFunction *fn) {
  return zx_to_utf8(r, r->program.strings[r->program.modules[fn->module].id]);
}

static ZxValue short_source(ZxRuntime *r, const char *module) {
  /* Lua 5.1 reserves 60 bytes including the trailing NUL. */
  size_t length = strlen(module);
  if (length < 60) {
    return lua_text(r, module);
  }
  char short_name[60];
  snprintf(short_name, sizeof short_name, "...%s", module + length - 56);
  return lua_text(r, short_name);
}

static ZxValue lua_traceback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t n) {
  (void)self;
  size_t offset;
  ZxFrame *frame;
  debug_thread(r, args, n, &offset, &frame);
  ZxValue message = lua_argument(args, n, offset);
  if (!lua_is_nil(message) && message.type != ZX_STRING && message.type != ZX_NUMBER) {
    return message;
  }
  long long level =
      lua_optional_integer(args, n, offset + 1, offset ? 0 : 1, "traceback");
  size_t length = 0;
  char *text = lua_is_nil(message)
                   ? NULL
                   : zx_to_utf8_bytes(r, zx_lua_tostring(r, message), &length);
  size_t capacity = length + 128;
  char *out = malloc(capacity);
  if (!out) {
    free(text);
    zx_error("out of memory");
  }
  if (text) {
    memcpy(out, text, length);
    out[length++] = '\n';
    free(text);
  }
  length += (size_t)snprintf(out + length, capacity - length, "stack traceback:");
  if (level == 0 && !offset) {
    length += (size_t)snprintf(out + length, capacity - length,
                               "\n\t[C]: in function 'traceback'");
  }
  long long start = level;
  if (offset && start < UINT32_MAX) {
    start++;
  } else if (!offset && start == 0) {
    start = 1;
  }
  for (frame = lua_frame(r, frame, start); frame;
       frame = zx_lua_frame_above(r, frame->parent, 0)) {
    ZxFunction *fn = lua_function(r, frame->closure);
    if (!fn || !frame->line) {
      continue;
    }
    char *module = function_source(r, fn);
    char *name = zx_to_utf8(r, r->program.strings[fn->name]);
    size_t needed = strlen(module) + strlen(name) + 64;
    if (length + needed >= capacity) {
      capacity = (length + needed) * 2;
      char *grown = realloc(out, capacity);
      if (!grown) {
        free(out);
        free(module);
        free(name);
        zx_error("out of memory");
      }
      out = grown;
    }
    length += (size_t)snprintf(out + length, capacity - length, "\n\t%s:%u: in %s",
                               module, frame->line, name);
    free(module);
    free(name);
  }
  ZxValue result = zx_lua_string(r, out, length);
  free(out);
  return result;
}

static void info_set(ZxRuntime *r, ZxValue info, const char *key, ZxValue value) {
  zx_table_set(r, info, lua_text(r, key), value);
}

static void source_info(ZxRuntime *r, ZxValue info, ZxFunction *fn) {
  if (!fn) {
    info_set(r, info, "source", lua_text(r, "=[C]"));
    info_set(r, info, "short_src", lua_text(r, "[C]"));
    info_set(r, info, "what", lua_text(r, "C"));
    info_set(r, info, "linedefined", zx_number(-1));
    info_set(r, info, "lastlinedefined", zx_number(-1));
    return;
  }
  const uint32_t *debug = function_info(fn);
  uint32_t first = debug ? debug[0] : fn->source_line;
  uint32_t last = debug ? debug[1] : first;
  char *module = function_source(r, fn);
  size_t length = strlen(module);
  char *source = malloc(length + 2);
  if (!source) {
    free(module);
    zx_error("out of memory");
  }
  source[0] = '@';
  memcpy(source + 1, module, length + 1);
  info_set(r, info, "source", lua_text(r, source));
  free(source);
  info_set(r, info, "short_src", short_source(r, module));
  free(module);
  int main_chunk = debug ? !first
                         : (uint32_t)(fn - r->program.functions) ==
                               r->program.modules[fn->module].init;
  info_set(r, info, "what", lua_text(r, main_chunk ? "main" : "Lua"));
  info_set(r, info, "linedefined", zx_number(first));
  info_set(r, info, "lastlinedefined", zx_number(last));
}

static ZxValue active_lines(ZxRuntime *r, ZxFunction *fn) {
  ZxValue lines = zx_table(r, 0, 8);
  for (uint32_t i = 0; i < fn->length; i++) {
    const ZxInstruction *instruction = &fn->code[i];
    if (instruction->op == ZX_OP_LINE && instruction->args[0]) {
      zx_table_set(r, lines, zx_number(instruction->args[0]), zx_boolean(1));
    }
  }
  return lines;
}

static ZxValue lua_getinfo(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  size_t offset;
  ZxFrame *top;
  debug_thread(r, args, n, &offset, &top);
  ZxValue fn = lua_argument(args, n, offset);
  ZxFrame *frame = NULL;
  if (fn.type != ZX_FUNCTION) {
    double number;
    if (!zx_lua_tonumber(fn, &number)) {
      lua_type_error(offset, "getinfo", "function or level", fn);
    }
    long long level = lua_check_integer(args, n, offset, "getinfo");
    if (!level && !offset) {
      fn = self;
    } else {
      if (level < 0 || level > UINT32_MAX) {
        return zx_void();
      }
      frame = lua_frame(r, top, offset ? level + 1 : level);
      if (!frame) {
        return zx_void();
      }
      fn = frame->closure;
    }
  }
  char *options = lua_optional_bytes(r, args, n, offset + 1, "flnSu", NULL, "getinfo");
  const int source = strchr(options, 'S') != NULL;
  const int current = strchr(options, 'l') != NULL;
  const int upvalues = strchr(options, 'u') != NULL;
  const int name = strchr(options, 'n') != NULL;
  const int closure = strchr(options, 'f') != NULL;
  const int lines = strchr(options, 'L') != NULL;
  int invalid = options[strspn(options, "flnSuL")] != 0;
  free(options);
  if (invalid) {
    lua_argument_error(offset + 1, "getinfo", "invalid option");
  }
  ZxValue info = zx_table(r, 0, 8);
  ZxRoots roots = {r->roots, &info, 1};
  r->roots = &roots;
  ZxFunction *function = decoded_function(r, fn);
  if (closure) {
    info_set(r, info, "func", fn);
  }
  if (source) {
    source_info(r, info, function);
  }
  if (current) {
    info_set(r, info, "currentline",
             zx_number(frame && frame->line ? (double)frame->line : -1));
  }
  if (name) {
    info_set(r, info, "namewhat", lua_text(r, ""));
  }
  if (upvalues) {
    info_set(r, info, "nups",
             zx_number(function && function->captures ? function->captures - 1 : 0));
  }
  if (lines && function) {
    info_set(r, info, "activelines", active_lines(r, function));
  }
  r->roots = roots.parent;
  return info;
}

static ZxValue local_value(ZxRuntime *r, const ZxValue *args, size_t n, int set) {
  const char *name = set ? "setlocal" : "getlocal";
  size_t offset;
  ZxFrame *top;
  debug_thread(r, args, n, &offset, &top);
  long long level = lua_check_integer(args, n, offset, name);
  long long index = lua_check_integer(args, n, offset + 1, name);
  if (set && n < offset + 3) {
    lua_argument_error(offset + 2, name, "value expected");
  }
  ZxFrame *frame = level < 0 || level > UINT32_MAX
                       ? NULL
                       : lua_frame(r, top, offset ? level + 1 : level);
  if (!frame && (level != 0 || offset)) {
    lua_argument_error(offset, name, "level out of range");
  }
  if (!frame || frame->debug_count < 2 || index < 1 ||
      (unsigned long long)index > (frame->debug_count - 2) / 2) {
    return zx_void();
  }
  const uint32_t *entry = frame->debug_scope + (size_t)index * 2;
  uint32_t slot = entry[1] >> 1;
  ZxValue *cell = entry[1] & 1 ? zx_local(frame, slot) : zx_register(frame, slot);
  ZxValue label = r->program.strings[entry[0]];
  if (set) {
    *cell = args[offset + 2];
    return label;
  }
  ZxValue result[] = {label, *cell};
  return lua_values(r, result, 2);
}

static ZxValue lua_getlocal(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return local_value(r, args, n, 0);
}

static ZxValue lua_setlocal(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return local_value(r, args, n, 1);
}

static ZxValue upvalue(ZxRuntime *r, const ZxValue *args, size_t n, int set) {
  const char *name = set ? "setupvalue" : "getupvalue";
  ZxValue fn = lua_argument(args, n, 0);
  if (fn.type != ZX_FUNCTION) {
    lua_type_error(0, name, "function", fn);
  }
  long long index = lua_check_integer(args, n, 1, name);
  if (set && n < 3) {
    lua_argument_error(2, name, "value expected");
  }
  ZxFunction *decoded = decoded_function(r, fn);
  const uint32_t *info = function_info(decoded);
  if (!info || index < 1 || (unsigned long long)index > decoded->debug_info_count - 2 ||
      (unsigned long long)index >= fn.heap->length) {
    return zx_lua_pack(r, NULL, 0);
  }
  ZxValue cell = zx_capture_cell(fn, (uint32_t)index - 1);
  if (cell.type != ZX_CELL) {
    return zx_lua_pack(r, NULL, 0);
  }
  ZxValue label = r->program.strings[info[index + 1]];
  if (set) {
    cell.heap->items[0] = args[2];
    return label;
  }
  ZxValue result[] = {label, cell.heap->items[0]};
  return lua_values(r, result, 2);
}

static ZxValue lua_getupvalue(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  return upvalue(r, args, n, 0);
}

static ZxValue lua_setupvalue(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  return upvalue(r, args, n, 1);
}

static ZxValue weak_keys(ZxRuntime *r, const char *name, int create) {
  ZxValue registry = zx_lua_registry(r);
  ZxValue table = zx_table_get_text(r, registry, name);
  if (table.type == ZX_TABLE || !create) {
    return table;
  }
  table = zx_table(r, 0, 4);
  info_set(r, registry, name, table);
  ZxValue metatable = zx_table(r, 0, 1);
  info_set(r, metatable, "__mode", lua_text(r, "k"));
  zx_table_set_metatable(table, metatable);
  return table;
}

static ZxValue lua_getfenv_debug(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "getfenv", "value expected");
  }
  ZxValue target = args[0];
  if (lua_function(r, target)) {
    ZxValue *env = lua_env_cell(target);
    return env && !lua_is_nil(*env) ? *env : zx_lua_globals(r);
  }
  if (target.type != ZX_FUNCTION && target.type != ZX_USERDATA) {
    return zx_void();
  }
  ZxValue environments = weak_keys(r, "debug_environments", 0);
  ZxValue env =
      environments.type == ZX_TABLE ? zx_table_get(environments, target) : zx_void();
  return env.type == ZX_TABLE ? env : zx_lua_globals(r);
}

static ZxValue lua_setfenv_debug(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t n) {
  (void)self;
  ZxValue target = lua_argument(args, n, 0);
  ZxValue environment = lua_check_table(args, n, 1, "setfenv");
  if (lua_function(r, target)) {
    ZxValue *env = lua_env_cell(target);
    if (env) {
      *env = environment;
      return target;
    }
  } else if (target.type == ZX_FUNCTION || target.type == ZX_USERDATA) {
    zx_table_set(r, weak_keys(r, "debug_environments", 1), target, environment);
    return target;
  }
  zx_error("'setfenv' cannot change environment of given object");
}

static ZxValue lua_getmetatable_debug(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                      size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "getmetatable", "value expected");
  }
  return zx_lua_metatable(r, args[0]);
}

static ZxValue lua_setmetatable_debug(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                      size_t n) {
  (void)self;
  ZxValue value = lua_argument(args, n, 0);
  ZxValue metatable = lua_argument(args, n, 1);
  if (n < 2 || (!lua_is_nil(metatable) && metatable.type != ZX_TABLE)) {
    lua_type_error(1, "setmetatable", "nil or table", metatable);
  }
  zx_lua_set_metatable(r, value, lua_is_nil(metatable) ? zx_void() : metatable);
  return zx_boolean(1);
}

static ZxValue lua_getregistry(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t n) {
  (void)self;
  (void)args;
  (void)n;
  return zx_lua_registry(r);
}

enum { HOOK_CALL = 1, HOOK_RETURN = 2, HOOK_LINE = 4 };

enum { HOOK_FUNCTION = 1, HOOK_MASK, HOOK_COUNT, HOOK_REMAINING };

static ZxValue hook_key(ZxValue thread) {
  return thread.type == ZX_USERDATA ? thread : zx_number(0);
}

static ZxValue hook_state(ZxRuntime *r, ZxValue thread) {
  ZxValue hooks = weak_keys(r, "debug_hooks", 0);
  return hooks.type == ZX_TABLE ? zx_table_get(hooks, hook_key(thread)) : zx_void();
}

static ZxValue hook_field(ZxValue state, int field) {
  return state.type == ZX_TABLE ? zx_table_get(state, zx_number(field)) : zx_void();
}

static unsigned hook_mask(ZxValue state) {
  double mask = hook_field(state, HOOK_MASK).number;
  return mask >= 0 && mask <= (HOOK_CALL | HOOK_RETURN | HOOK_LINE) ? (unsigned)mask
                                                                    : 0;
}

static void run_hook(ZxRuntime *r, ZxValue state, ZxValue fn, const char *event,
                     uint32_t line) {
  ZxValue args[] = {lua_text(r, event), line ? zx_number(line) : zx_void()};
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  r->lua_debug_running = 1;
  ZxValue result;
  int ok = zx_protected_call(r, fn, args, 2, &result);
  r->lua_debug_running = 0;
  r->roots = roots.parent;
  if (!ok) {
    zx_throw(r, result);
  }
}

static void debug_event(ZxRuntime *r, unsigned event, uint32_t line) {
  if (r->lua_debug_running) {
    return;
  }
  ZxValue thread = lua_debug_current_thread(r);
  ZxValue state = hook_state(r, thread);
  ZxValue fn = hook_field(state, HOOK_FUNCTION);
  if (fn.type != ZX_FUNCTION) {
    return;
  }
  if (event == ZX_LUA_DEBUG_STEP || event == ZX_LUA_DEBUG_LINE) {
    double remaining = hook_field(state, HOOK_REMAINING).number;
    if (remaining > 0) {
      double next =
          remaining == 1 ? hook_field(state, HOOK_COUNT).number : remaining - 1;
      zx_table_set(r, state, zx_number(HOOK_REMAINING), zx_number(next));
      if (remaining == 1) {
        run_hook(r, state, fn, "count", 0);
      }
    }
  }
  state = hook_state(r, thread);
  fn = hook_field(state, HOOK_FUNCTION);
  unsigned mask = hook_mask(state);
  if (fn.type != ZX_FUNCTION) {
    return;
  }
  if (event == ZX_LUA_DEBUG_LINE && (mask & HOOK_LINE)) {
    run_hook(r, state, fn, "line", line);
  } else if (event == ZX_LUA_DEBUG_CALL && (mask & HOOK_CALL)) {
    run_hook(r, state, fn, "call", 0);
  } else if (event == ZX_LUA_DEBUG_RETURN && (mask & HOOK_RETURN)) {
    run_hook(r, state, fn, "return", 0);
  }
}

static ZxValue lua_gethook(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t offset;
  ZxFrame *frame;
  ZxValue state = hook_state(r, debug_thread(r, args, n, &offset, &frame));
  unsigned mask = hook_mask(state);
  char flags[4];
  size_t length = 0;
  if (mask & HOOK_CALL) {
    flags[length++] = 'c';
  }
  if (mask & HOOK_RETURN) {
    flags[length++] = 'r';
  }
  if (mask & HOOK_LINE) {
    flags[length++] = 'l';
  }
  ZxValue result[] = {hook_field(state, HOOK_FUNCTION), zx_lua_string(r, flags, length),
                      zx_number(hook_field(state, HOOK_COUNT).number)};
  return lua_values(r, result, 3);
}

static ZxValue lua_sethook(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t offset;
  ZxFrame *frame;
  ZxValue thread = debug_thread(r, args, n, &offset, &frame);
  ZxValue fn = lua_argument(args, n, offset);
  if (lua_is_nil(fn)) {
    ZxValue hooks = weak_keys(r, "debug_hooks", 0);
    if (hooks.type == ZX_TABLE) {
      zx_table_set(r, hooks, hook_key(thread), zx_void());
      ZxValue key = zx_void(), value;
      if (!zx_table_next(hooks, &key, &value)) {
        r->lua_debug_event = NULL;
      }
    }
    return zx_lua_pack(r, NULL, 0);
  }
  if (fn.type != ZX_FUNCTION) {
    lua_type_error(offset, "sethook", "function", fn);
  }
  long long count = lua_optional_integer(args, n, offset + 2, 0, "sethook");
  char *flags = lua_check_bytes(r, args, n, offset + 1, NULL, "sethook");
  unsigned mask = (strchr(flags, 'c') ? HOOK_CALL : 0) |
                  (strchr(flags, 'r') ? HOOK_RETURN : 0) |
                  (strchr(flags, 'l') ? HOOK_LINE : 0);
  free(flags);
  ZxValue hooks = weak_keys(r, "debug_hooks", 1);
  ZxValue state = zx_table(r, 4, 0);
  zx_table_set(r, hooks, hook_key(thread), state);
  zx_table_set(r, state, zx_number(HOOK_FUNCTION), fn);
  zx_table_set(r, state, zx_number(HOOK_MASK), zx_number(mask));
  zx_table_set(r, state, zx_number(HOOK_COUNT), zx_number(count));
  zx_table_set(r, state, zx_number(HOOK_REMAINING), zx_number(count));
  r->lua_debug_event = debug_event;
  return zx_lua_pack(r, NULL, 0);
}

static ZxValue lua_debug_prompt(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  (void)self;
  (void)args;
  (void)n;
  char line[250];
  for (;;) {
    fputs("lua_debug> ", stderr);
    fflush(stderr);
    if (!fgets(line, sizeof line, stdin) || !strcmp(line, "cont\n")) {
      break;
    }
    const char *problem;
    ZxValue fn = zx_lua_compile(r, line, strlen(line), "=(debug command)", &problem);
    if (problem) {
      fprintf(stderr, "%s\n", problem);
      continue;
    }
    ZxValue result;
    if (!zx_protected_call(r, fn, NULL, 0, &result)) {
      char *message = zx_to_utf8(r, zx_lua_tostring(r, result));
      fprintf(stderr, "%s\n", message);
      free(message);
    }
  }
  return zx_lua_pack(r, NULL, 0);
}

static const LuaFunctionEntry guest_debug_functions[] = {
    {"traceback", lua_traceback}, {"getinfo", lua_getinfo}, {NULL, NULL}};

static const LuaFunctionEntry debug_functions[] = {
    {"debug", lua_debug_prompt},
    {"getfenv", lua_getfenv_debug},
    {"gethook", lua_gethook},
    {"getlocal", lua_getlocal},
    {"getmetatable", lua_getmetatable_debug},
    {"getregistry", lua_getregistry},
    {"getupvalue", lua_getupvalue},
    {"setfenv", lua_setfenv_debug},
    {"sethook", lua_sethook},
    {"setlocal", lua_setlocal},
    {"setmetatable", lua_setmetatable_debug},
    {"setupvalue", lua_setupvalue},
    {NULL, NULL}};

void lua_open_debug(ZxRuntime *r, ZxValue globals, int guest) {
  ZxValue table = lua_library(r, globals, "debug", guest_debug_functions);
  if (!guest) {
    lua_set_functions(r, table, debug_functions);
  }
}
