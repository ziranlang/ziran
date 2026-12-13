#include "../zx/opcodes.h"
#include "compiler.h"
#include <ctype.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *const bodies[] = {
    NULL,
#define ZX_INSTRUCTION(name, number, count, ...) [number] = #__VA_ARGS__,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
};

static int string_matches(const ZxProgram *p, uint32_t index, const char *s, size_t n) {
  if (index >= p->string_count) {
    return 0;
  }
  const ZxHeap *text = p->strings[index].heap;
  if (n != text->length) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (text->text[i] != (unsigned char)s[i]) {
      return 0;
    }
  }
  return 1;
}

static int string_is(const ZxProgram *p, uint32_t index, const char *s) {
  return string_matches(p, index, s, strlen(s));
}

static int uses_element(const ZxProgram *p, const char *tag) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    const ZxInstruction **defs = calloc(f->registers ? f->registers : 1, sizeof *defs);
    if (!defs) {
      zx_error("out of memory");
    }
    int found = 0;
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      const uint32_t *a = op->args;
      if (op->op == ZX_OP_CALL && op->count == 5 && a[1] < f->registers &&
          a[2] < f->registers) {
        const ZxInstruction *callee = defs[a[1]], *name = defs[a[2]];
        if (callee && name && callee->op == ZX_OP_BUILTIN && callee->args[1] == 4 &&
            name->op == ZX_OP_STRING && string_is(p, name->args[1], tag)) {
          found = 1;
          break;
        }
      }
      if (op->count && a[0] < f->registers) {
        defs[a[0]] = op;
      }
    }
    free(defs);
    if (found) {
      return 1;
    }
  }
  return 0;
}

/* A C literal may be stored with its terminating zero in __c_init or
   lowered directly to a ZX string at a call site. A computed element can
   assemble the tag, props and children in different functions of one unit. */
static int c_string_is(const ZxProgram *p, uint32_t index, const char *text) {
  size_t n = strlen(text);
  return string_matches(p, index, text, n) || string_matches(p, index, text, n + 1);
}

static unsigned c_element_features(const ZxProgram *p) {
  typedef struct {
    unsigned char c, svg, image, three, tag, props, children;
  } Elements;

  Elements *units = calloc(p->module_count ? p->module_count : 1, sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    uint32_t init = p->modules[i].init;
    units[i].c =
        init < p->function_count && string_is(p, p->functions[init].name, "__c_init");
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    if (f->module >= p->module_count || !units[f->module].c) {
      continue;
    }
    Elements *unit = &units[f->module];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      if (op->op == ZX_OP_STRING) {
        uint32_t index = op->args[1];
        unit->svg |= c_string_is(p, index, "svg");
        unit->image |= c_string_is(p, index, "img");
        unit->three |= c_string_is(p, index, "threeCanvas");
        unit->tag |= c_string_is(p, index, "tag");
        unit->props |= c_string_is(p, index, "props");
        unit->children |= c_string_is(p, index, "children");
      }
    }
  }
  unsigned flags = 0;
  for (uint32_t i = 0; i < p->module_count; i++) {
    Elements unit = units[i];
    if (unit.tag && (unit.svg || (unit.props && unit.children))) {
      flags |= COMPILER_UI_SVG;
    }
    if (unit.tag && unit.image) {
      flags |= COMPILER_UI_IMAGES;
    }
    if (unit.tag && unit.three) {
      flags |= COMPILER_UI_3D | COMPILER_UI_IMAGES;
    }
  }
  free(units);
  return flags;
}

int compiler_uses_native(const ZxProgram *p, const char *name) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *function = &p->functions[i];
    for (uint32_t j = 0; j < function->length; j++) {
      if (function->code[j].op == ZX_OP_NATIVE &&
          (!name || string_is(p, function->code[j].args[1], name))) {
        return 1;
      }
    }
  }
  return 0;
}

static unsigned ui_features(const ZxProgram *p, unsigned depth) {
  unsigned flags = c_element_features(p);
  if (uses_element(p, "img") || compiler_uses_native(p, "cui.view")) {
    flags |= COMPILER_UI_IMAGES;
  }
  /* Native providers can also construct SVG outside the linked guest image. */
  if (uses_element(p, "svg") || compiler_uses_native(p, NULL)) {
    flags |= COMPILER_UI_SVG;
  }
  if (uses_element(p, "threeCanvas") || compiler_uses_native(p, "three.Canvas")) {
    flags |= COMPILER_UI_3D | COMPILER_UI_IMAGES;
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    if (!strncmp(resource->mime, "image/", 6)) {
      flags |= COMPILER_UI_IMAGES;
    }
    if (!strcmp(resource->mime, "image/avif")) {
      flags |= COMPILER_UI_AVIF;
    }
    if (!strcmp(resource->mime, "application/vnd.ziran.zx")) {
      if (depth >= 8 || resource->length > 16u * 1024u * 1024u) {
        zx_error("embedded ZX image exceeds build limits");
      }
      ZxRuntime child = {0};
      zx_load(&child, resource->bytes, resource->length);
      flags |= ui_features(&child.program, depth + 1);
      zx_dispose(&child);
    }
  }
  return flags;
}

unsigned compiler_ui_features(const ZxProgram *p) {
  return p->view >= 0 ? ui_features(p, 0) : 0;
}

typedef struct {
  uint32_t *slots;
  uint32_t count;
} Registers;

/* The collector sees every value in a frame slot. Move only scalars and
   strings already owned by the program into C locals, including in code that
   runs userdata callbacks or observes Lua weak references and finalizers. */
static int local_result(const ZxInstruction *op) {
  switch (op->op) {
  case ZX_OP_UNDEFINED:
  case ZX_OP_NUMBER:
  case ZX_OP_BOOLEAN:
  case ZX_OP_STRING:
  case ZX_OP_NULL:
  case ZX_OP_LUA_COMPARE:
  case ZX_OP_LUA_TEST:
  case ZX_OP_LUA_FOR_NUMBER:
    return 1;
  case ZX_OP_UNARY:
    /* Negating or inverting a BigInt allocates the result. Logical not and
       unary plus always produce a boolean or a number. */
    return op->args[1] == 0 || op->args[1] == 2;
  case ZX_OP_BINARY:
    /* Arithmetic on BigInt operands allocates, as concatenation does. Only
       comparisons, `in` and the unsigned shift are certain to be scalar. */
    return (op->args[1] >= 6 && op->args[1] <= 11) || op->args[1] >= 17;
  case ZX_OP_LOCAL_SET:
  case ZX_OP_GLOBAL_SET:
  case ZX_OP_CAPTURE_SET:
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_RETURN:
  case ZX_OP_SET:
  case ZX_OP_LOCAL_NEW:
  case ZX_OP_LUA_SET_INDEX:
  case ZX_OP_LINE:
  case ZX_OP_LUA_DEBUG_INFO:
  case ZX_OP_LUA_DEBUG_SCOPE:
  case ZX_OP_CLEAR:
    return -1;
  default:
    return 0;
  }
}

static Registers register_slots(const ZxFunction *f) {
  size_t size = f->registers ? f->registers : 1;
  unsigned char *uses = calloc(size, 1);
  uint32_t *slots = calloc(size, sizeof *slots);
  if (!uses || !slots) {
    zx_error("out of memory");
  }

  enum { LOCAL = 1, FRAME = 2 };

  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    uint32_t first = op->args[0];
    if (op->op == ZX_OP_CLEAR) {
      uint32_t count = op->args[1];
      if (first > f->registers || count > f->registers - first) {
        zx_error("bad register");
      }
      memset(uses + first, FRAME, count);
      continue;
    }
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      for (uint32_t j = 3; j < op->count; j += 2) {
        uint32_t slot = op->args[j];
        if (!(slot & 1)) {
          uses[slot >> 1] = FRAME;
        }
      }
    }
    int local = local_result(op);
    if (local >= 0) {
      if (first >= f->registers) {
        zx_error("bad native register reference");
      }
      if (!local || !uses[first]) {
        uses[first] = local ? LOCAL : FRAME;
      }
    }
  }
  Registers registers = {slots, 0};
  for (uint32_t i = 0; i < f->registers; i++) {
    slots[i] = uses[i] == LOCAL ? UINT32_MAX : registers.count++;
  }
  free(uses);
  return registers;
}

static void reference(FILE *out, const ZxProgram *p, const ZxFunction *f,
                      const Registers *registers, char kind, uint32_t value) {
  if (value >= (kind == 'R' ? f->registers : p->string_count)) {
    zx_error("bad native %s reference", kind == 'R' ? "register" : "string");
  }
  if (kind == 'S') {
    fprintf(out, "r->program.strings[%u]", value);
  } else if (registers->slots[value] == UINT32_MAX) {
    fprintf(out, "v%u", value);
  } else {
    fprintf(out, "frame.registers[%u]", registers->slots[value]);
  }
}

static const char *spaces(const char *text) {
  while (isspace((unsigned char)*text)) {
    text++;
  }
  return text;
}

static const char *operand(const char *text, unsigned long *index) {
  if (*text != 'a') {
    return NULL;
  }
  text = spaces(text + 1);
  if (*text != '[') {
    return NULL;
  }
  text = spaces(text + 1);
  if (*text < '0' || *text > '9') {
    return NULL;
  }
  char *end;
  *index = strtoul(text, &end, 10);
  text = spaces(end);
  return *text == ']' ? text + 1 : NULL;
}

typedef struct {
  char name[32], read;
  unsigned first, step, count;
} Arguments;

static const char *arguments(Arguments *list, const char *text, unsigned count) {
  int length = 0;
  if (sscanf(text, "ZX_VALUES ( %31[a-zA-Z_] , %c , %u , %u )%n", list->name,
             &list->read, &list->first, &list->step, &length) != 4 ||
      !length || !list->step || (list->read != 'R' && list->read != 'S')) {
    zx_error("invalid native value list");
  }
  list->count = count > list->first ? 1 + (count - 1 - list->first) / list->step : 0;
  text = spaces(text + length);
  if (*text != ';') {
    zx_error("invalid native value list statement");
  }
  return spaces(text + 1);
}

/* The literal constructors only copy their inputs. A contiguous frame span
   can be copied directly. Calls still need private argument snapshots since
   they can re-enter the caller or expose its frame through debug hooks. */
static int literal_span(const ZxFunction *f, const Registers *registers,
                        const ZxInstruction *op, const Arguments *list) {
  if (list->read != 'R' ||
      (op->op != ZX_OP_CLOSURE && op->op != ZX_OP_ARRAY && op->op != ZX_OP_OBJECT)) {
    return 0;
  }
  uint32_t first = 0;
  for (unsigned i = 0; i < list->count; i++) {
    uint32_t reg = op->args[list->first + i * list->step];
    if (reg >= f->registers || !registers->slots ||
        registers->slots[reg] == UINT32_MAX) {
      return 0;
    }
    if (!i) {
      first = registers->slots[reg];
    } else if (registers->slots[reg] != first + i) {
      return 0;
    }
  }
  return 1;
}

static void emit_arguments(FILE *out, const ZxProgram *p, const ZxFunction *f,
                           const Registers *registers, const ZxInstruction *op,
                           const Arguments *list) {
  if (!list->count) {
    return;
  }
  if (literal_span(f, registers, op, list)) {
    fprintf(out, "    const ZxValue *%s = &", list->name);
    reference(out, p, f, registers, 'R', op->args[list->first]);
    fputs(";\n", out);
    return;
  }
  int keys = op->op == ZX_OP_OBJECT && list->read == 'S';
  /* TinyCC cannot infer an array bound from some aggregate expressions
   * with indexed struct operands. The instruction gives us the exact size. */
  fprintf(out, "    %s %s[%u] = {", keys ? "static const uint32_t" : "ZxValue",
          list->name, list->count);
  for (unsigned i = 0; i < list->count; i++) {
    if (i) {
      fputs(i % 4 ? ", " : ",\n        ", out);
    }
    uint32_t value = op->args[list->first + i * list->step];
    if (keys) {
      if (value >= p->string_count) {
        zx_error("bad native string reference");
      }
      fprintf(out, "%u", value);
    } else {
      reference(out, p, f, registers, list->read, value);
    }
  }
  fputs("};\n", out);
}

static int identifier(unsigned char c) {
  return isalnum(c) || c == '_';
}

static const char *emit_list_operand(FILE *out, const Arguments *lists, size_t count,
                                     const char *text) {
  int is_count = !strncmp(text, "ZX_COUNT", 8) && *spaces(text + 8) == '(';
  const char *name = is_count ? spaces(spaces(text + 8) + 1) : text;
  for (size_t i = 0; i < count; i++) {
    const Arguments *list = &lists[i];
    size_t length = strlen(list->name);
    if (strncmp(name, list->name, length) || identifier((unsigned char)name[length])) {
      continue;
    }
    const char *end = name + length;
    if (is_count) {
      end = spaces(end);
      if (*end != ')') {
        zx_error("invalid native value count");
      }
      fprintf(out, "%u", list->count);
      return end + 1;
    }
    fputs(list->count ? list->name : "NULL", out);
    return end;
  }
  return NULL;
}

static const char *emit_quoted(FILE *out, const char *text) {
  char quote = *text;
  fputc(*text++, out);
  while (*text && *text != quote) {
    if (*text == '\\') {
      fputc(*text++, out);
    }
    if (*text) {
      fputc(*text++, out);
    }
  }
  if (*text) {
    fputc(*text++, out);
  }
  return text;
}

/* Use the same operand parser and checked register mapping as instructions.def.
   The generated helpers take pointers so that reads, writes and calls share
   the target ABI's value copies. */
static const char *native_body(const ZxInstruction *op) {
  switch (op->op) {
  case ZX_OP_LOCAL_GET:
    return "zx_load_local(&frame, &R(a[0]), a[1]);";
  case ZX_OP_LOCAL_SET:
    return "zx_store_local(&frame, a[0], &R(a[1]));";
  case ZX_OP_LOCAL_NEW:
    return "zx_init_local(&frame, a[0], &R(a[1]));";
  case ZX_OP_GLOBAL_GET:
    return "zx_load_global(r, &R(a[0]), a[1], a[2]);";
  case ZX_OP_GLOBAL_SET:
    return "zx_store_global(r, a[0], a[1], &R(a[2]));";
  case ZX_OP_CAPTURE_GET:
    return "zx_load_capture(&frame, &R(a[0]), a[1]);";
  case ZX_OP_BUILTIN:
    return "zx_load_builtin(r, &R(a[0]), a[1]);";
  case ZX_OP_CELL_LOCAL:
    return "zx_load_local_cell(r, &frame, &R(a[0]), a[1]);";
  case ZX_OP_CLOSURE:
    return op->count == 2 ? "zx_load_closure(r, &R(a[0]), a[1]);" : bodies[op->op];
  case ZX_OP_GET:
    return "zx_load_property(r, &R(a[0]), &R(a[1]), &R(a[2]));";
  case ZX_OP_SET:
    return "zx_store_property(r, &R(a[0]), &R(a[1]), &R(a[2]));";
  case ZX_OP_CALL:
    switch (op->count) {
    case 2:
      return "zx_invoke0(r, &R(a[0]), &R(a[1]));";
    case 3:
      return "zx_invoke1(r, &R(a[0]), &R(a[1]), &R(a[2]));";
    case 4:
      return "zx_invoke2(r, &R(a[0]), &R(a[1]), &R(a[2]), &R(a[3]));";
    case 5:
      return "zx_invoke3(r, &R(a[0]), &R(a[1]), &R(a[2]), &R(a[3]), &R(a[4]));";
    }
    return "{ ZX_VALUES(values, R, 2, 1); "
           "zx_invoke_into(r, &R(a[0]), &R(a[1]), values, ZX_COUNT(values)); }";
  case ZX_OP_OBJECT:
    return "{ ZX_VALUES(keys, S, 1, 2); ZX_VALUES(values, R, 2, 2); "
           "R(a[0]) = zx_record_literal(r, keys, values, ZX_COUNT(values)); }";
  default:
    return bodies[op->op];
  }
}

static void operation(FILE *out, const ZxProgram *p, const ZxFunction *f,
                      const Registers *registers, const ZxInstruction *op) {
  const char *text = native_body(op);
  Arguments lists[2];
  size_t count = 0;
  int block = 0;
  if (*text == '{') {
    text = spaces(text + 1);
    while (!strncmp(text, "ZX_VALUES", 9)) {
      if (count == sizeof lists / sizeof *lists) {
        zx_error("too many native value lists");
      }
      text = arguments(&lists[count], text, op->count);
      block |= lists[count++].count != 0;
    }
  }
  if (block) {
    fputs("  {\n", out);
    for (size_t i = 0; i < count; i++) {
      emit_arguments(out, p, f, registers, op, &lists[i]);
    }
  }
  fputs(block ? "    " : "  ", out);
  const char *statement = text;
  while (*text && *text != '}') {
    if (*text == '"' || *text == '\'') {
      text = emit_quoted(out, text);
      continue;
    }
    if (text == statement || !identifier((unsigned char)text[-1])) {
      const char *list = count ? emit_list_operand(out, lists, count, text) : NULL;
      if (list) {
        text = list;
        continue;
      }
      int ref = (*text == 'R' || *text == 'S') && *spaces(text + 1) == '(';
      const char *arg = ref ? spaces(spaces(text + 1) + 1) : text;
      unsigned long index;
      const char *end = operand(arg, &index);
      if (end && (!ref || *(end = spaces(end)) == ')')) {
        if (index >= op->count) {
          zx_error("invalid native instruction operand");
        }
        uint32_t value = op->args[index];
        if (ref) {
          reference(out, p, f, registers, *text, value);
        } else {
          fprintf(out, "%u", value);
        }
        text = end + ref;
        continue;
      }
    }
    if (!isspace((unsigned char)*text) || (*spaces(text) && *spaces(text) != '}')) {
      fputc(*text, out);
    }
    text++;
  }
  fputs(block ? "\n  }\n" : "\n", out);
}

/* Shared allocating helpers check before loading their operands. Variadic
   operations still need a check here before building their argument arrays. */
static int needs_safepoint(const ZxInstruction *op) {
  switch (op->op) {
  case ZX_OP_BINARY:
    return op->args[1] == 0 || op->args[1] == 19 || op->args[1] == 20;
  case ZX_OP_CALL:
    return op->count > 5;
  case ZX_OP_CLOSURE:
    return op->count > 2;
  case ZX_OP_ARRAY:
  case ZX_OP_OBJECT:
  case ZX_OP_METHOD:
  case ZX_OP_RESOURCE:
  case ZX_OP_SERVICE:
  case ZX_OP_NATIVE:
  case ZX_OP_LUA_INDEX:
  case ZX_OP_LUA_SET_INDEX:
  case ZX_OP_LUA_ARITH:
  case ZX_OP_LUA_UNARY:
  case ZX_OP_LUA_COMPARE:
  case ZX_OP_LUA_CALL:
  case ZX_OP_LUA_METHOD:
  case ZX_OP_LUA_TABLE:
  case ZX_OP_LUA_VALUES:
  case ZX_OP_VARARGS:
  case ZX_OP_LUA_CONCAT:
  case ZX_OP_LUA_STRING:
  case ZX_OP_LUA_TAILCALL:
  case ZX_OP_VALUE_SERVICE:
    return 1;
  default:
    return 0;
  }
}

static void function_name(FILE *out, const ZxProgram *p, uint32_t index) {
  const ZxHeap *name = p->strings[p->functions[index].name].heap;
  fputs("fn_", out);
  int separator = 0;
  size_t emitted = 0;
  for (size_t i = 0; i < name->length && emitted < 64; i++) {
    uint16_t unit = name->text[i];
    if (unit < 128 && identifier((unsigned char)unit)) {
      if (separator) {
        fputc('_', out);
        separator = 0;
      }
      fputc(unit, out);
      emitted++;
    } else if (emitted) {
      separator = 1;
    }
  }
  if (!emitted) {
    fputs("anonymous", out);
  }
  fprintf(out, "_%u", index);
}

static void source_comment(FILE *out, const ZxProgram *p, const ZxFunction *f) {
  uint32_t line = f->source_line;
  for (uint32_t i = 0; !line && i < f->length; i++) {
    if (f->code[i].op == ZX_OP_LINE || f->code[i].op == ZX_OP_LUA_DEBUG_SCOPE) {
      line = f->code[i].args[0];
    }
  }
  char *file = zx_to_utf8(NULL, p->strings[p->modules[f->module].id]);
  fputs("/* ", out);
  for (const unsigned char *c = (const unsigned char *)file; *c; c++) {
    fputc(*c < 32 || (*c == '*' && c[1] == '/') || (*c == '/' && c[1] == '*') ? '?'
                                                                              : *c,
          out);
  }
  fprintf(out, ":%u */\n", line);
  free(file);
}

static void number_literal(FILE *out, const ZxProgram *p, const ZxFunction *f,
                           const Registers *registers, const uint32_t *args) {
  uint64_t bits = (uint64_t)args[1] | ((uint64_t)args[2] << 32);
  double value = zx_number_bits(bits).number;
  fputs("  ", out);
  reference(out, p, f, registers, 'R', args[0]);
  if (!isfinite(value)) {
    fprintf(out, " = zx_number_bits(UINT64_C(0x%016" PRIx64 "));\n", bits);
    return;
  }
  char number[64];
  zx_format_number(value, number, sizeof number);
  if (value == 0 && signbit(value)) {
    fputs(" = zx_number(-0.0);\n", out);
  } else {
    fprintf(out, " = zx_number(%s%s);\n", number, strpbrk(number, ".e") ? "" : ".0");
  }
}

static void function(FILE *out, const ZxProgram *p, uint32_t index) {
  const ZxFunction *f = &p->functions[index];
  Registers registers = register_slots(f);
  unsigned char *labels = calloc(f->length, 1);
  if (!labels) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (op->op == ZX_OP_JUMP) {
      labels[op->args[0]] = 1;
    }
    if (op->op == ZX_OP_BRANCH) {
      labels[op->args[1]] = 1;
    }
  }
  source_comment(out, p, f);
  /* Expanding C lookup tables and large switches can produce tens of thousands
     of frame accesses in a single function. Bound the optimizer's work on
     those functions without changing the rest of the native translation unit. */
  if (f->length >= 8192) {
    fputs("#if defined(__clang__)\n"
          "__attribute__((optnone, noinline))\n"
          "#elif defined(__GNUC__) && !defined(__TINYC__)\n"
          "__attribute__((optimize(\"O0\"), noinline))\n"
          "#endif\n",
          out);
  }
  fputs("static ZxValue ", out);
  function_name(out, p, index);
  fprintf(out,
          "(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t argc) {\n"
          "  ZX_NATIVE_COUNT(%u);\n"
          "  ZxFrame frame = zx_native_frame(r, closure, args, argc, %u);\n"
          "  r->frame = &frame;\n",
          index, registers.count);
  for (uint32_t i = 0; i < f->registers; i++) {
    if (registers.slots[i] == UINT32_MAX) {
      fprintf(out, "  ZxValue v%u = {0};\n", i);
    }
  }
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (labels[i]) {
      fprintf(out, "L%u:\n", i);
    }
    if (needs_safepoint(op)) {
      fputs("  zx_heap_safepoint(r);\n", out);
    }
    switch (op->op) {
    case ZX_OP_JUMP:
      if (op->args[0] <= i) {
        fputs("  zx_heap_safepoint(r);\n", out);
      }
      fprintf(out, "  goto L%u;\n", op->args[0]);
      break;
    case ZX_OP_BRANCH:
      fputs("  if (!zx_truth(", out);
      reference(out, p, f, &registers, 'R', op->args[0]);
      fputs(")) {\n", out);
      if (op->args[1] <= i) {
        fputs("    zx_heap_safepoint(r);\n", out);
      }
      fprintf(out, "    goto L%u;\n  }\n", op->args[1]);
      break;
    case ZX_OP_CLEAR:
      if (op->args[1]) {
        fprintf(out, "  zx_clear_registers(&frame, %u, %u);\n",
                registers.slots[op->args[0]], op->args[1]);
      }
      break;
    case ZX_OP_LUA_DEBUG_SCOPE:
      fprintf(out, "  {\n    static const uint32_t scope[] = {%u, %u", op->args[0],
              op->args[1]);
      for (uint32_t j = 2; j < op->count; j += 2) {
        uint32_t slot = op->args[j + 1];
        if (!(slot & 1)) {
          slot = registers.slots[slot >> 1] << 1;
        }
        fprintf(out, ", %u, %u", op->args[j], slot);
      }
      fprintf(out, "};\n    zx_debug_scope(r, &frame, scope, %u);\n  }\n", op->count);
      break;
    case ZX_OP_NUMBER:
      number_literal(out, p, f, &registers, op->args);
      break;
    default:
      operation(out, p, f, &registers, op);
      break;
    }
  }
  if (f->code[f->length - 1].op != ZX_OP_RETURN) {
    fputs("  zx_error(\"function has no return\");\n", out);
  }
  fputs("}\n\n", out);
  free(registers.slots);
  free(labels);
}

static void image_literal(FILE *out, const CompilerImage *image) {
  /* A string is one C constant; byte initializers build millions of AST nodes.
     Fixed-width octal escapes preserve every byte without encoding or locale
     assumptions. The explicit array size excludes the string's terminator. */
  fprintf(out, "static const unsigned char image[%zu] =\n", image->length);
  for (size_t offset = 0; offset < image->length;) {
    char line[256 * 4 + 3];
    size_t n = image->length - offset;
    if (n > 256) {
      n = 256;
    }
    line[0] = '"';
    for (size_t i = 0; i < n; i++) {
      unsigned char byte = image->data[offset + i];
      line[1 + i * 4] = '\\';
      line[2 + i * 4] = '0' + (byte >> 6);
      line[3 + i * 4] = '0' + ((byte >> 3) & 7);
      line[4 + i * 4] = '0' + (byte & 7);
    }
    line[1 + n * 4] = '"';
    line[2 + n * 4] = '\n';
    fwrite(line, 1, n * 4 + 3, out);
    offset += n;
  }
  fputs(";\n", out);
}

static int uses_scalar_data(const ZxProgram *p) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *function = &p->functions[i];
    for (uint32_t j = 0; j < function->length; j++) {
      const ZxInstruction *op = &function->code[j];
      if (op->op == ZX_OP_BUILTIN && (op->args[1] == 12 || op->args[1] == 13)) {
        return 1;
      }
    }
  }
  return 0;
}

void compiler_emit_native(FILE *out, const ZxProgram *p, int functions_only,
                          const unsigned char *compiled) {
  fputs("#include \"zx/native_ops.h\"\n#include <stdio.h>\n\n", out);
  if (compiled) {
    /* Counts from a partial build would report every bytecode function as
       unobserved, so a profile can only come from a fully compiled build. */
    fputs("#ifdef ZIRAN_NATIVE_COUNTS\n"
          "#error \"native counts require a build without a native profile\"\n"
          "#endif\n\n",
          out);
  }
  compiler_emit_native_counts(out, p);
  if (uses_scalar_data(p)) {
    fputs("#define ZIRAN_SCALAR_DATA 1\n", out);
  }
  if (!functions_only && p->view >= 0) {
    fputs("#include <string.h>\n\n", out);
  }
  if (!functions_only && p->view < 0) {
    fputs("#include <unistd.h>\n\n", out);
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (!compiled || compiled[i]) {
      function(out, p, i);
    }
  }
  fputs("void zx_native_bind(ZxRuntime *r) {\n", out);
  fputs("#ifdef ZIRAN_NATIVE_COUNTS\n"
        "  zx_native_counts_prepare();\n"
        "#endif\n",
        out);
  for (uint32_t i = 0; i < p->function_count; i++) {
    fprintf(out, "  r->program.functions[%u].native = ", i);
    if (!compiled || compiled[i]) {
      function_name(out, p, i);
    } else {
      fputs("zx_interpret", out);
    }
    fputs(";\n", out);
  }
  fputs("}\n\n", out);
  unsigned features = compiler_ui_features(p);
  if (features & COMPILER_UI_3D) {
    fputs("#define ZIRAN_UI_3D 1\n", out);
  }
  if (functions_only) {
    return;
  }
  CompilerImage image = compiler_native_image(p, compiled);
  image_literal(out, &image);
  free(image.data);
  if (p->view >= 0) {
    fputs("int zx_ui_run(ZxRuntime *);\nvoid zx_data_prepare(ZxRuntime *);\n", out);
  }
  if (features & COMPILER_UI_IMAGES) {
    fputs("void x11_images_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_SVG) {
    fputs("void x11_svg_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_3D) {
    fputs("void x11_scene3d_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_AVIF) {
    fputs("void x11_avif_prepare(void);\n", out);
  }
  fputs("\nstatic void zx_stdout_write(void *host, const char *text, size_t length) {\n"
        "  (void)host;\n"
        "  fwrite(text, 1, length, stdout);\n"
        "}\n\n",
        out);
  if (p->view >= 0) {
    fputs("static void zx_stderr_write(void *host, const char *text, size_t length) {\n"
          "  (void)host;\n"
          "  fwrite(text, 1, length, stderr);\n"
          "}\n\n",
          out);
  }
  fputs("void zx_host_prepare(ZxRuntime *);\n\n", out);
  if (p->view >= 0) {
    fputs(
        "int main(int argc, char **argv) {\n"
        "  int request = argc == 3 && !strcmp(argv[1], \"--installed-app-request\");\n",
        out);
  } else {
    fputs("int main(void) {\n", out);
  }
  fputs("  ZxRuntime r = {0};\n"
        "  zx_load(&r, image, sizeof image);\n"
        "  zx_host_prepare(&r);\n"
        "  r.write = zx_stdout_write;\n"
        "#ifdef ZIRAN_PREPARE_SERVICES\n"
        "  ZIRAN_PREPARE_SERVICES(&r, NULL);\n"
        "#endif\n"
        "  zx_native_bind(&r);\n",
        out);
  if (p->view >= 0) {
    fputs("  if (!zx_apps_prepare_ui(&r, request ? argv[0] : NULL, request ? argv[2] : "
          "NULL)) {\n"
          "    zx_error(\"could not activate the current installed application\");\n"
          "  }\n"
          "  zx_data_prepare(&r);\n"
          "  if (request) {\n"
          "    r.write = zx_stderr_write;\n"
          "    zx_initialize(&r);\n"
          "    int result = zx_apps_run_request(&r);\n"
          "    zx_dispose(&r);\n"
          "    return result;\n"
          "  }\n",
          out);
  }
  if (features & COMPILER_UI_IMAGES) {
    fputs("  x11_images_prepare();\n", out);
  }
  if (features & COMPILER_UI_SVG) {
    fputs("  x11_svg_prepare();\n", out);
  }
  if (features & COMPILER_UI_3D) {
    fputs("  x11_scene3d_prepare();\n", out);
  }
  if (features & COMPILER_UI_AVIF) {
    fputs("  x11_avif_prepare();\n", out);
  }
  fputs("  zx_start(&r);\n", out);
  if (p->view >= 0) {
    fputs("  zx_ui_run(&r);\n", out);
  } else {
    /* Same scheduling as the ZX runner: async work started by the program,
       including an async main, runs before the process exits. */
    fputs("  while (zx_async_pending(&r)) {\n"
          "    if (!zx_async_pump(&r)) {\n"
          "      usleep(20000);\n"
          "    }\n"
          "  }\n",
          out);
  }
  fputs("  zx_dispose(&r);\n  return 0;\n}\n", out);
  if (ferror(out)) {
    zx_error("cannot write native C output");
  }
}
