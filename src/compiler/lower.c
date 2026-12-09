#include "../elements.h"
#include "../zx/heap.h"
#include "../zx/opcodes.h"
#include "frontend.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint32_t *data;
  size_t count, capacity;
} Words;
typedef struct Location Location;

struct Location {
  Symbol *symbol;
  uint32_t slot;
  Location *next;
};
typedef struct Loop Loop;

struct Loop {
  Loop *parent;
  Words breaks, continues;
};
typedef struct Function Function;

struct Function {
  Frontend *frontend;
  SourceModule *module;
  Function *parent;
  uint32_t index, registers, locals, ncaptures;
  Location *bindings, *captures;
  Loop *loop;
};

static ZxFunction *output(Function *f) {
  return &f->frontend->runtime->program.functions[f->index];
}

static void *resize(void *p, size_t count, size_t size) {
  if (count > SIZE_MAX / size) {
    zx_error("source size overflow");
  }
  p = realloc(p, count * size);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static void push(Words *v, uint32_t x) {
  if (v->count == v->capacity) {
    v->capacity = v->capacity ? v->capacity * 2 : 8;
    v->data = resize(v->data, v->capacity, sizeof *v->data);
  }
  v->data[v->count++] = x;
}

static uint32_t emit_words(Function *f, uint32_t op, const uint32_t *args,
                           size_t count) {
  ZxFunction *fn = output(f);
  uint32_t index = fn->length++;
  fn->code = resize(fn->code, fn->length, sizeof *fn->code);
  ZxInstruction *instruction = &fn->code[index];
  *instruction = (ZxInstruction){op, count, NULL};
  instruction->args = resize(NULL, count, sizeof *args);
  memcpy(instruction->args, args, count * sizeof *args);
  return index;
}

#define EMIT(f, op, ...)                                                               \
  emit_words(f, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                 \
             sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t temporary(Function *f, uint32_t op, const uint32_t *args,
                          size_t count) {
  uint32_t reg = f->registers++;
  uint32_t *all = malloc((count + 1) * sizeof *all);
  if (!all) {
    zx_error("out of memory");
  }
  all[0] = reg;
  if (count) {
    memcpy(all + 1, args, count * sizeof *all);
  }
  emit_words(f, op, all, count + 1);
  free(all);
  return reg;
}

#define TEMP(f, op, ...)                                                               \
  temporary(f, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                  \
            sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t undefined(Function *f) {
  return TEMP(f, UNDEFINED);
}

static uint32_t number(Function *f, double n) {
  uint64_t bits;
  memcpy(&bits, &n, 8);
  return TEMP(f, NUMBER, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t string(Function *f, const char *s) {
  return TEMP(f, STRING, frontend_name(f->frontend, s));
}

static uint32_t expression(Function *, Node *);
static void statement(Function *, Node *, int);
static void block(Function *, Node *, int);

static void start(Function *f, Frontend *frontend, SourceModule *module,
                  Function *parent, const char *name, size_t at) {
  *f = (Function){.frontend = frontend, .module = module, .parent = parent};
  ZxProgram *p = &frontend->runtime->program;
  f->index = p->function_count++;
  p->functions = resize(p->functions, p->function_count, sizeof *p->functions);
  ZxFunction *fn = output(f);
  uint32_t line = 1;
  for (size_t i = 0; i < at && i < module->source.length; i++) {
    line += module->source.text[i] == '\n';
  }
  *fn = (ZxFunction){.name = frontend_name(frontend, name),
                     .module = module->index,
                     .source_line = line};
}

static void finish(Function *f) {
  uint32_t value = undefined(f);
  EMIT(f, RETURN, value);
  ZxFunction *fn = output(f);
  fn->registers = f->registers;
  fn->locals = f->locals;
  fn->captures = f->ncaptures;
}

static uint32_t local(Function *f, Symbol *symbol) {
  symbol = frontend_resolve(symbol);
  for (Location *l = f->bindings; l; l = l->next) {
    if (l->symbol == symbol) {
      return l->slot;
    }
  }
  Location *l = source_alloc(&f->frontend->arena, sizeof *l);
  *l = (Location){symbol, f->locals++, f->bindings};
  f->bindings = l;
  return l->slot;
}

typedef struct {
  int kind;
  uint32_t module, slot;
} Place;

static Place location(Function *f, Symbol *symbol, Node *node) {
  symbol = frontend_resolve(symbol);
  if (!symbol) {
    source_error(node->source, node->start, "unresolved binding");
  }
  if (symbol->module) {
    return (Place){.kind = 0, .module = symbol->module->index, .slot = symbol->slot};
  }
  for (Location *l = f->bindings; l; l = l->next) {
    if (l->symbol == symbol) {
      return (Place){.kind = 1, .slot = l->slot};
    }
  }
  for (Location *l = f->captures; l; l = l->next) {
    if (l->symbol == symbol) {
      return (Place){.kind = 2, .slot = l->slot};
    }
  }
  if (!f->parent) {
    source_error(node->source, node->start, "unsupported binding %s", symbol->name);
  }
  Place parent = location(f->parent, symbol, node);
  if (!parent.kind) {
    return parent;
  }
  Location *l = source_alloc(&f->frontend->arena, sizeof *l);
  *l = (Location){symbol, f->ncaptures++, f->captures};
  f->captures = l;
  return (Place){.kind = 2, .slot = l->slot};
}

static uint32_t read_symbol(Function *f, Symbol *s, Node *n) {
  Place l = location(f, s, n);
  if (!l.kind) {
    return TEMP(f, GLOBAL_GET, l.module, l.slot);
  }
  return temporary(f, l.kind == 1 ? ZX_OP_LOCAL_GET : ZX_OP_CAPTURE_GET, &l.slot, 1);
}

static void write_symbol(Function *f, Symbol *s, uint32_t value, Node *n) {
  Place l = location(f, s, n);
  if (!l.kind) {
    EMIT(f, GLOBAL_SET, l.module, l.slot, value);
  } else {
    uint32_t args[] = {l.slot, value};
    emit_words(f, l.kind == 1 ? ZX_OP_LOCAL_SET : ZX_OP_CAPTURE_SET, args, 2);
  }
}

static uint32_t capture_cell(Function *f, Symbol *s, Node *n) {
  Place l = location(f, s, n);
  if (!l.kind) {
    source_error(n->source, n->start, "global bindings do not need captures");
  }
  return temporary(f, l.kind == 1 ? ZX_OP_CELL_LOCAL : ZX_OP_CELL_CAPTURE, &l.slot, 1);
}

static uint32_t close_child(Function *f, Function *child, Node *node) {
  Words captures = {0};
  push(&captures, child->index);
  for (uint32_t i = 0; i < child->ncaptures; i++) {
    for (Location *l = child->captures; l; l = l->next) {
      if (l->slot == i) {
        push(&captures, capture_cell(f, l->symbol, node));
        break;
      }
    }
  }
  uint32_t value = temporary(f, ZX_OP_CLOSURE, captures.data, captures.count);
  free(captures.data);
  return value;
}

static uint32_t thunk(Function *f, Node *node) {
  Function child;
  start(&child, f->frontend, f->module, f, "<binding>", node->start);
  output(&child)->result =
      frontend_kind(frontend_infer(f->frontend, node->scope, node));
  uint32_t value = expression(&child, node);
  EMIT(&child, RETURN, value);
  finish(&child);
  return close_child(f, &child, node);
}

static void bind_pattern(Function *f, Node *p, uint32_t value, int global) {
  if (p->kind == N_NAME) {
    if (!global) {
      local(f, p->symbol);
    }
    write_symbol(f, p->symbol, value, p);
    return;
  }
  size_t i = 0;
  for (Node *b = p->items; b; b = b->next, i++) {
    if (b->kind != N_EMPTY) {
      uint32_t key = p->kind == N_ARRAY ? number(f, i) : string(f, b->text),
               item = TEMP(f, GET, value, key);
      if (b->b) {
        uint32_t absent = undefined(f), condition = TEMP(f, BINARY, 6, item, absent),
                 skip = EMIT(f, BRANCH, condition, 0);
        uint32_t initial = expression(f, b->b);
        EMIT(f, MOVE, item, initial);
        output(f)->code[skip].args[1] = output(f)->length;
      }
      bind_pattern(f, b->a, item, global);
    }
  }
}

static uint32_t closure(Function *f, Node *node, const char *name) {
  Function child;
  start(&child, f->frontend, f->module, f, name ? name : "<lambda>", node->start);
  Type *type = frontend_infer(f->frontend, node->scope, node);
  uint32_t arity = 0;
  for (Node *p = node->items; p; p = p->next) {
    if (p->a->kind == N_NAME) {
      local(&child, p->a->symbol);
    } else {
      child.locals++;
    }
    arity++;
  }
  ZxFunction *fn = output(&child);
  fn->arity = arity;
  fn->parameters = resize(NULL, arity ? arity : 1, 1);
  fn->result = frontend_kind(type->result);
  size_t i = 0;
  for (Node *p = node->items; p; p = p->next, i++) {
    output(&child)->parameters[i] =
        p->flags & F_OPTIONAL ? 255 : frontend_kind(type->parameters[i]);
    uint32_t value = TEMP(&child, LOCAL_GET, i);
    if (p->b) {
      uint32_t absent = undefined(&child),
               condition = TEMP(&child, BINARY, 6, value, absent),
               skip = EMIT(&child, BRANCH, condition, 0);
      value = expression(&child, p->b);
      EMIT(&child, LOCAL_SET, i, value);
      output(&child)->code[skip].args[1] = output(&child)->length;
      value = TEMP(&child, LOCAL_GET, i);
    }
    if (p->a->kind != N_NAME) {
      bind_pattern(&child, p->a, value, 0);
    }
  }
  if (node->a->kind == N_BLOCK) {
    block(&child, node->a, 0);
  } else {
    uint32_t value = expression(&child, node->a);
    EMIT(&child, RETURN, value);
  }
  finish(&child);
  return close_child(f, &child, node);
}

static int binary_id(const char *op) {
  static const char *const ops[] = {
      "+",  "-", "*",  "/", "%", "**", "===", "!==", "<",
      "<=", ">", ">=", "&", "|", "^",  "<<",  ">>",  ">>>"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    if (!strcmp(op, ops[i])) {
      return i;
    }
  }
  return -1;
}

typedef struct {
  Symbol *symbol;
  Node *node;
  uint32_t object, key;
} Reference;

static Reference reference(Function *f, Node *n) {
  if (n->kind == N_CAST) {
    return reference(f, n->a);
  }
  Reference ref = {.node = n};
  if (n->kind == N_NAME) {
    ref.symbol = n->symbol;
    return ref;
  }
  if (n->kind == N_GET || n->kind == N_INDEX) {
    if (n->kind == N_GET && !strcmp(n->text, "length") &&
        frontend_kind(frontend_infer(f->frontend, n->scope, n->a)) == ZX_ARRAY) {
      source_error(n->source, n->start, "assigning array length is unsupported");
    }
    ref.object = expression(f, n->a);
    ref.key = n->kind == N_GET ? string(f, n->text) : expression(f, n->b);
    return ref;
  }
  source_error(n->source, n->start, "unsupported assignment target");
}

static uint32_t read_reference(Function *f, Reference r) {
  return r.symbol ? read_symbol(f, r.symbol, r.node) : TEMP(f, GET, r.object, r.key);
}

static void write_reference(Function *f, Reference r, uint32_t value) {
  if (r.symbol) {
    write_symbol(f, r.symbol, value, r.node);
  } else {
    EMIT(f, SET, r.object, r.key, value);
  }
}

static int intrinsic_tag(const char *tag) {
  if (!strcmp(tag, "window")) {
    return 1;
  }
  static const char *const tags[] = {
#define X(name, ...) #name,
      ELEMENTS(X)
#undef X
          NULL};
  for (size_t i = 0; tags[i]; i++) {
    if (!strcmp(tags[i], tag) && strcmp(tag, "each")) {
      return 1;
    }
  }
  return 0;
}

static uint32_t jsx(Function *f, Node *n) {
  int intrinsic = n->text[0] >= 'a' && n->text[0] <= 'z';
  if (intrinsic && !intrinsic_tag(n->text)) {
    source_error(n->source, n->start, "unsupported JSX element %s", n->text);
  }
  Words props = {0}, children = {0};
  for (Node *p = n->items; p; p = p->next) {
    const char *key = !strcmp(p->text, "htmlFor") ? "for" : p->text;
    if (intrinsic && !strncmp(key, "on", 2)) {
      static const char *const events[] = {"onClick",
                                           "onKeyDown",
                                           "onInput",
                                           "onChange",
                                           "onCancel",
                                           "onDismiss",
                                           "onSelectionChange",
                                           "onPointerDown",
                                           "onPointerMove",
                                           "onPointerUp",
                                           "onPointerCancel",
                                           "onPointerEnter",
                                           "onPointerLeave",
                                           "onFrame",
                                           "onWheel",
                                           "onContextMenu",
                                           NULL};
      int valid = 0;
      for (size_t i = 0; events[i]; i++) {
        if (!strcmp(events[i], key)) {
          valid = 1;
        }
      }
      if (!valid) {
        source_error(p->source, p->start, "unsupported UI event %s", key);
      }
      if (!strcmp(key, "onFrame") && !strcmp(n->text, "window")) {
        source_error(p->source, p->start, "onFrame requires a rendered element");
      }
      if (!strcmp(key, "onChange") && strcmp(n->text, "select")) {
        int supported = 0;
        if (!strcmp(n->text, "input")) {
          for (Node *a = n->items; a; a = a->next) {
            if (!strcmp(a->text, "type") && a->a->kind == N_STRING &&
                (!strcmp(a->a->text, "checkbox") || !strcmp(a->a->text, "radio") ||
                 !strcmp(a->a->text, "range"))) {
              supported = 1;
            }
          }
        }
        if (!supported) {
          source_error(p->source, p->start,
                       "onChange is supported on checkbox, radio, range and select "
                       "controls; use onInput for text editing");
        }
      }
      if (!strcmp(key, "onDismiss")) {
        int popover = 0;
        for (Node *a = n->items; a; a = a->next) {
          if (!strcmp(a->text, "popover")) {
            popover = 1;
          }
        }
        if (!popover) {
          source_error(p->source, p->start, "onDismiss requires a controlled popover");
        }
      }
      if (!strcmp(key, "onCancel") && strcmp(n->text, "dialog")) {
        source_error(p->source, p->start, "onCancel is supported on dialog controls");
      }
    }
    push(&props, frontend_name(f->frontend, key));
    uint32_t value = intrinsic && strncmp(key, "on", 2) && (p->flags & F_THUNK)
                         ? thunk(f, p->a)
                         : expression(f, p->a);
    push(&props, value);
  }
  for (Node *c = n->a; c; c = c->next) {
    uint32_t value = c->kind == N_JSX_EXPR ? thunk(f, c->a) : expression(f, c);
    push(&children, value);
  }
  uint32_t kids = temporary(f, ZX_OP_ARRAY, children.data, children.count);
  free(children.data);
  uint32_t result;
  if (!intrinsic) {
    Symbol *s = frontend_find(n->scope, n->text, 0);
    if (!s) {
      source_error(n->source, n->start, "unknown JSX component %s", n->text);
    }
    push(&props, frontend_name(f->frontend, "children"));
    push(&props, kids);
    uint32_t fn = read_symbol(f, s, n);
    Type *type = frontend_symbol_type(f->frontend, s);
    if (type->arity) {
      uint32_t object = temporary(f, ZX_OP_OBJECT, props.data, props.count);
      result = TEMP(f, CALL, fn, object);
    } else {
      result = TEMP(f, CALL, fn);
    }
  } else {
    uint32_t fn = TEMP(f, BUILTIN, 4), tag = string(f, n->text),
             object = temporary(f, ZX_OP_OBJECT, props.data, props.count);
    result = TEMP(f, CALL, fn, tag, object, kids);
  }
  free(props.data);
  return result;
}

static uint32_t native_binding(Function *f, Node *n) {
  Node *name = n->items;
  int valid = name && name->kind == N_STRING && !name->next;
  uint16_t units[128];
  if (valid) {
    valid = name->text_length <= 127;
    for (size_t i = 0; valid && i < name->text_length; i++) {
      units[i] = (unsigned char)name->text[i];
    }
    valid = valid && zx_native_name(units, name->text_length);
  }
  if (!valid) {
    source_error(n->source, n->start,
                 "native requires a literal dotted name such as "
                 "\"love.graphics.rectangle\"");
  }
  return TEMP(f, NATIVE, frontend_string(f->frontend, name->text, name->text_length));
}

static uint32_t expression(Function *f, Node *n) {
  if (!n) {
    return undefined(f);
  }
  int built = frontend_builtin(n);
  if (built == ZX_BUILTIN_COUNT || built == ZX_BUILTIN_VALUE_SERVICE_BINDING) {
    source_error(n->source, n->start, "call service directly with a literal name");
  }
  if (built == ZX_BUILTIN_NATIVE_BINDING) {
    source_error(n->source, n->start, "call native directly with a literal name");
  }
  if (built >= 0) {
    return TEMP(f, BUILTIN, built);
  }
  switch (n->kind) {
  case N_UNDEFINED:
    return undefined(f);
  case N_NUMBER:
    return number(f, n->number);
  case N_STRING:
    return TEMP(f, STRING, frontend_string(f->frontend, n->text, n->text_length));
  case N_BOOL:
    return TEMP(f, BOOLEAN, (uint32_t)n->number);
  case N_NULL:
    return TEMP(f, NULL);
  case N_NON_NULL:
  case N_CAST:
    return expression(f, n->a);
  case N_NAME: {
    Symbol *s = frontend_resolve(n->symbol);
    if (s && s->builtin == -3) {
      return number(f, !strcmp(s->name, "NaN") ? NAN : INFINITY);
    }
    return read_symbol(f, n->symbol, n);
  }
  case N_FUNCTION:
    return closure(f, n, NULL);
  case N_ARRAY:
  case N_OBJECT: {
    Words args = {0};
    for (Node *item = n->items; item; item = item->next) {
      if (n->kind == N_OBJECT) {
        push(&args, frontend_name(f->frontend, item->text));
      }
      uint32_t value = expression(f, n->kind == N_OBJECT ? item->a : item);
      push(&args, value);
    }
    uint32_t result = temporary(f, n->kind == N_ARRAY ? ZX_OP_ARRAY : ZX_OP_OBJECT,
                                args.data, args.count);
    free(args.data);
    return result;
  }
  case N_GET:
  case N_INDEX: {
    double constant;
    if (frontend_math_constant(n, &constant)) {
      return number(f, constant);
    }
    uint32_t object = expression(f, n->a),
             key = n->kind == N_GET ? string(f, n->text) : expression(f, n->b);
    return TEMP(f, GET, object, key);
  }
  case N_CALL: {
    int id = frontend_builtin(n->a);
    if (id == ZX_BUILTIN_NATIVE_BINDING) {
      return native_binding(f, n);
    }
    if (id == ZX_BUILTIN_COUNT || id == ZX_BUILTIN_VALUE_SERVICE_BINDING) {
      Node *name = n->items;
      int valid = name && name->kind == N_STRING && !name->next && name->text_length &&
                  name->text_length <= 63 && name->text[0] >= 'a' &&
                  name->text[0] <= 'z';
      for (size_t i = 1; valid && i < name->text_length; i++) {
        if (!(name->text[i] >= 'a' && name->text[i] <= 'z') &&
            !(name->text[i] >= '0' && name->text[i] <= '9') && name->text[i] != '-') {
          valid = 0;
        }
      }
      if (!valid) {
        source_error(n->source, n->start,
                     "service requires a literal name (lowercase letters, "
                     "digits and hyphens)");
      }
      uint32_t key = frontend_string(f->frontend, name->text, name->text_length);
      return id == ZX_BUILTIN_COUNT ? TEMP(f, SERVICE, key)
                                    : TEMP(f, VALUE_SERVICE, key);
    }
    Words args = {0};
    int method = 0;
    if (id < 0 && n->a->kind == N_GET) {
      int kind = frontend_kind(frontend_infer(f->frontend, n->scope, n->a->a));
      method = kind == ZX_NUMBER || kind == ZX_STRING || kind == ZX_ARRAY;
    }
    uint32_t callee = expression(f, method ? n->a->a : n->a);
    push(&args, callee);
    if (method) {
      push(&args, frontend_name(f->frontend, n->a->text));
    }
    for (Node *a = n->items; a; a = a->next) {
      uint32_t value = expression(f, a);
      push(&args, value);
    }
    if (id < 0 && !method) {
      Type *fn = frontend_infer(f->frontend, n->scope, n->a);
      for (size_t i = args.count - 1; i < fn->arity; i++) {
        push(&args, undefined(f));
      }
    }
    uint32_t result =
        temporary(f, method ? ZX_OP_METHOD : ZX_OP_CALL, args.data, args.count);
    free(args.data);
    return result;
  }
  case N_BINARY: {
    const char *op = n->text;
    size_t length = strlen(op);
    int assignment =
        !strcmp(op, "=") || (length > 1 && op[length - 1] == '=' && strcmp(op, "===") &&
                             strcmp(op, "!==") && strcmp(op, "<=") &&
                             strcmp(op, ">=") && strcmp(op, "==") && strcmp(op, "!="));
    if (assignment) {
      Reference ref = reference(f, n->a);
      uint32_t left = strcmp(op, "=") ? read_reference(f, ref) : 0,
               right = expression(f, n->b), value = right;
      if (strcmp(op, "=")) {
        char operator[8];
        memcpy(operator, op, length - 1);
        operator[length - 1] = 0;
        int id = binary_id(operator);
        if (id < 0) {
          source_error(n->source, n->start, "unsupported assignment operator");
        }
        value = TEMP(f, BINARY, id, left, right);
      }
      write_reference(f, ref, value);
      return value;
    }
    if (!strcmp(op, "&&") || !strcmp(op, "||") || !strcmp(op, "??")) {
      uint32_t left = expression(f, n->a), out = TEMP(f, MOVE, left), test = left;
      if (!strcmp(op, "||")) {
        test = TEMP(f, UNARY, 0, left);
      }
      if (!strcmp(op, "??")) {
        uint32_t null = TEMP(f, NULL), absent = undefined(f),
                 a = TEMP(f, BINARY, 6, left, null),
                 b = TEMP(f, BINARY, 6, left, absent);
        test = TEMP(f, MOVE, a);
        uint32_t skip = EMIT(f, BRANCH, a, 0), done = EMIT(f, JUMP, 0);
        output(f)->code[skip].args[1] = output(f)->length;
        EMIT(f, MOVE, test, b);
        output(f)->code[done].args[0] = output(f)->length;
      }
      uint32_t skip = EMIT(f, BRANCH, test, 0), right = expression(f, n->b);
      EMIT(f, MOVE, out, right);
      output(f)->code[skip].args[1] = output(f)->length;
      return out;
    }
    int id = binary_id(op);
    if (id < 0) {
      source_error(n->source, n->start,
                   "unsupported operator %s; use strict equality and explicit "
                   "numeric operations",
                   op);
    }
    uint32_t a = expression(f, n->a), b = expression(f, n->b);
    return TEMP(f, BINARY, id, a, b);
  }
  case N_UNARY:
  case N_POSTFIX: {
    if (!strcmp(n->text, "++") || !strcmp(n->text, "--")) {
      Reference ref = reference(f, n->a);
      uint32_t before = read_reference(f, ref), one = number(f, 1),
               next = TEMP(f, BINARY, !strcmp(n->text, "++") ? 0 : 1, before, one);
      write_reference(f, ref, next);
      return n->kind == N_POSTFIX ? before : next;
    }
    uint32_t value = expression(f, n->a);
    if (!strcmp(n->text, "typeof")) {
      uint32_t fn = TEMP(f, BUILTIN, 19);
      return TEMP(f, CALL, fn, value);
    }
    int id = !strcmp(n->text, "!")   ? 0
             : !strcmp(n->text, "-") ? 1
             : !strcmp(n->text, "+") ? 2
                                     : 3;
    return TEMP(f, UNARY, id, value);
  }
  case N_CONDITIONAL: {
    uint32_t test = expression(f, n->a), skip = EMIT(f, BRANCH, test, 0),
             out = f->registers++, a = expression(f, n->b);
    EMIT(f, MOVE, out, a);
    uint32_t done = EMIT(f, JUMP, 0);
    output(f)->code[skip].args[1] = output(f)->length;
    uint32_t b = expression(f, n->c);
    EMIT(f, MOVE, out, b);
    output(f)->code[done].args[0] = output(f)->length;
    return out;
  }
  case N_JSX:
    return jsx(f, n);
  default:
    source_error(n->source, n->start, "unsupported expression in lowering");
  }
}

static void allocate_pattern(Function *f, Node *n, int renew) {
  if (n->kind == N_NAME) {
    uint32_t slot = local(f, n->symbol),
             value = renew ? TEMP(f, LOCAL_GET, slot) : undefined(f);
    EMIT(f, LOCAL_NEW, slot, value);
  } else {
    for (Node *b = n->items; b; b = b->next) {
      if (b->kind != N_EMPTY) {
        allocate_pattern(f, b->a, renew);
      }
    }
  }
}

static void block(Function *f, Node *node, int global) {
  if (!global) {
    for (Node *n = node->items; n; n = n->next) {
      if (n->kind == N_FUNCTION) {
        uint32_t slot = local(f, n->symbol), value = undefined(f);
        EMIT(f, LOCAL_NEW, slot, value);
      }
      if (n->kind == N_VARIABLES) {
        for (Node *b = n->items; b; b = b->next) {
          allocate_pattern(f, b->a, 0);
        }
      }
    }
  }
  for (Node *n = node->items; n; n = n->next) {
    if (n->kind == N_FUNCTION) {
      uint32_t value = closure(f, n, n->text ? n->text : "<default>");
      write_symbol(f, n->symbol, value, n);
    }
  }
  for (Node *n = node->items; n; n = n->next) {
    if (n->kind != N_FUNCTION) {
      statement(f, n, global);
    }
  }
}

static void patch_loop(Function *f, Loop *loop, uint32_t step) {
  for (size_t i = 0; i < loop->breaks.count; i++) {
    output(f)->code[loop->breaks.data[i]].args[0] = output(f)->length;
  }
  for (size_t i = 0; i < loop->continues.count; i++) {
    output(f)->code[loop->continues.data[i]].args[0] = step;
  }
  free(loop->breaks.data);
  free(loop->continues.data);
  f->loop = loop->parent;
}

static void resource_import(Function *f, Node *n) {
  if (!n->a) {
    return;
  }
  const char *file = n->a->text, *extension = strrchr(file, '.');
  if (!extension) {
    return;
  }
  int text = !strcmp(extension, ".txt"), css = !strcmp(extension, ".css"),
      resource = !strcmp(extension, ".png") || !strcmp(extension, ".webp") ||
                 !strcmp(extension, ".avif") || !strcmp(extension, ".opus") ||
                 !strcmp(extension, ".wav") || !strcmp(extension, ".bin");
  if (!text && !css && !resource) {
    return;
  }
  SourceAsset *asset = f->frontend->assets;
  for (; asset; asset = asset->next) {
    if (!strcmp(asset->path, file)) {
      break;
    }
  }
  if (asset) {
    if (!css) {
      write_symbol(f, n->items->a->symbol,
                   resource ? TEMP(f, RESOURCE, asset->index)
                            : TEMP(f, STRING, asset->index),
                   n);
    }
    return;
  }
  asset = source_alloc(&f->frontend->arena, sizeof *asset);
  asset->path = file;
  asset->next = f->frontend->assets;
  f->frontend->assets = asset;
  FILE *in = fopen(file, "rb");
  if (!in) {
    source_error(n->source, n->start, "cannot read resource %s", file);
  }
  if (fseek(in, 0, SEEK_END) || ftell(in) < 0) {
    zx_error("cannot size resource");
  }
  long size = ftell(in);
  rewind(in);
  unsigned char *bytes = malloc(size ? size : 1);
  if (!bytes || fread(bytes, 1, size, in) != (size_t)size || fclose(in)) {
    zx_error("cannot read resource");
  }
  uint32_t value;
  if (resource) {
    ZxProgram *p = &f->frontend->runtime->program;
    uint32_t index = p->resource_count++;
    p->resources = resize(p->resources, p->resource_count, sizeof *p->resources);
    int app_image = extension - file >= 3 && !memcmp(extension - 3, ".zx", 3);
    const char *mime = !strcmp(extension, ".png")    ? "image/png"
                       : !strcmp(extension, ".webp") ? "image/webp"
                       : !strcmp(extension, ".avif") ? "image/avif"
                       : !strcmp(extension, ".opus") ? "audio/ogg"
                       : !strcmp(extension, ".wav")  ? "audio/wav"
                       : app_image                   ? "application/vnd.ziran.zx"
                                                     : "application/octet-stream";
    p->resources[index] =
        (ZxResource){.mime = strdup(mime), .bytes = bytes, .length = size};
    asset->index = index;
    value = TEMP(f, RESOURCE, index);
  } else {
    uint32_t index = frontend_string(f->frontend, (const char *)bytes, size);
    free(bytes);
    asset->index = index;
    value = TEMP(f, STRING, index);
  }
  if (css) {
    uint32_t fn = TEMP(f, BUILTIN, 14);
    TEMP(f, CALL, fn, value);
  } else {
    write_symbol(f, n->items->a->symbol, value, n);
  }
}

static void statement(Function *f, Node *n, int global) {
  if (!n) {
    return;
  }
  switch (n->kind) {
  case N_BLOCK:
    block(f, n, 0);
    return;
  case N_VARIABLES:
    for (Node *b = n->items; b; b = b->next) {
      uint32_t value = expression(f, b->b);
      bind_pattern(f, b->a, value, global);
    }
    return;
  case N_EXPR:
    expression(f, n->a);
    return;
  case N_RETURN: {
    uint32_t value = expression(f, n->a);
    EMIT(f, RETURN, value);
    return;
  }
  case N_IF: {
    uint32_t test = expression(f, n->a), skip = EMIT(f, BRANCH, test, 0);
    statement(f, n->b, 0);
    if (n->c) {
      uint32_t done = EMIT(f, JUMP, 0);
      output(f)->code[skip].args[1] = output(f)->length;
      statement(f, n->c, 0);
      output(f)->code[done].args[0] = output(f)->length;
    } else {
      output(f)->code[skip].args[1] = output(f)->length;
    }
    return;
  }
  case N_WHILE:
  case N_FOR: {
    Loop loop = {.parent = f->loop};
    f->loop = &loop;
    if (n->kind == N_FOR && n->a) {
      if (n->a->kind == N_VARIABLES) {
        for (Node *b = n->a->items; b; b = b->next) {
          allocate_pattern(f, b->a, 0);
        }
        statement(f, n->a, 0);
      } else {
        expression(f, n->a);
      }
    }
    uint32_t start = output(f)->length, skip = UINT32_MAX;
    Node *test = n->kind == N_FOR ? n->b : n->a;
    if (test) {
      uint32_t value = expression(f, test);
      skip = EMIT(f, BRANCH, value, 0);
    }
    statement(f, n->kind == N_FOR ? n->d : n->b, 0);
    uint32_t step = start;
    if (n->kind == N_FOR) {
      step = output(f)->length;
      if (n->a && n->a->kind == N_VARIABLES) {
        for (Node *b = n->a->items; b; b = b->next) {
          allocate_pattern(f, b->a, 1);
        }
      }
      if (n->c) {
        expression(f, n->c);
      }
    }
    EMIT(f, JUMP, start);
    if (skip != UINT32_MAX) {
      output(f)->code[skip].args[1] = output(f)->length;
    }
    patch_loop(f, &loop, step);
    return;
  }
  case N_BREAK:
  case N_CONTINUE:
    if (!f->loop) {
      source_error(n->source, n->start, "loop control requires a loop");
    }
    push(n->kind == N_BREAK ? &f->loop->breaks : &f->loop->continues, EMIT(f, JUMP, 0));
    return;
  case N_EXPORT:
    if (n->flags & F_DEFAULT) {
      uint32_t value = expression(f, n->a);
      write_symbol(f, n->symbol, value, n);
    }
    return;
  case N_IMPORT:
    resource_import(f, n);
    return;
  case N_TYPE:
  case N_INTERFACE:
  case N_EMPTY:
    return;
  default:
    source_error(n->source, n->start, "unsupported statement in lowering");
  }
}

void frontend_lower(Frontend *frontend, SourceModule *module) {
  Function f;
  start(&f, frontend, module, NULL, "<init>", 0);
  frontend->runtime->program.modules[module->index].init = f.index;
  block(&f, module->tree, 1);
  finish(&f);
}
