#include "../elements.h"
#include "emit.h"
#include "../zx/heap.h"
#include "../zx/opcodes.h"
#include "../zx/ops01.h"
#include "frontend.h"
#include "resource_mime.h"
#include "python/guards.h"
#include "parser.h"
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
  Location *next, *bucket_next;
  Symbol *ready; /* Shared by the declaration and closures that can run early. */
  int pending;   /* Initialization does not yet dominate subsequent accesses. */
};

typedef struct {
  Location *first, *last, **buckets;
  size_t count, capacity;
} Locations;

typedef struct Loop Loop;

struct Loop {
  Loop *parent;
  Words breaks, continues;
  const char *label;
  int tries, is_switch, label_only;
};
typedef struct Function Function;

struct Function {
  CodeBuffer code;
  Frontend *frontend;
  SourceModule *module;
  Function *parent;
  Node *function; /* The source function or method this frame lowers. */
  uint32_t index, registers, locals, ncaptures;
  Locations bindings, captures;
  Loop *loop;
  Symbol *generator;
  int tries, finishing, lua_tables;
  Node *pending; /* First parameter whose default has not been evaluated. */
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
  return append_instruction(&f->code, output(f), op, args, count, 0, 0);
}

#define EMIT(f, op, ...)                                                               \
  emit_words(f, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                 \
             sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t temporary(Function *f, uint32_t op, const uint32_t *args,
                          size_t count) {
  uint32_t reg = f->registers++;
  append_instruction(&f->code, output(f), op, args, count, 1, reg);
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
static void statement_list(Function *, Node *, int);

/* try/catch/finally protocol arrays: [tag, value, mark]. */
#define ZX_TRY_MARK_NUMBER 2052674642.0 /* 0x7A595452 */

static uint32_t protocol(Function *f, int tag, uint32_t value) {
  uint32_t items[3] = {number(f, tag), value, number(f, ZX_TRY_MARK_NUMBER)};
  return temporary(f, ZX_OP_ARRAY, items, 3);
}

static int chain_member(Node *n) {
  return n && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL ||
               n->kind == N_NON_NULL || n->kind == N_CAST);
}

static Node *chain_base(Node *n) {
  return n->kind == N_CALL && (n->flags & F_PRIVATE_RECEIVER) ? n->items : n->a;
}

static int chain_optional(Node *n) {
  for (; chain_member(n); n = chain_base(n)) {
    if (n->flags & F_OPTIONAL) {
      return 1;
    }
  }
  return 0;
}

typedef struct {
  uint32_t out;
  Words jumps;
  Node *deletion;
} Chain;

/* Jumps to the chain end when base is null or undefined. */
static void chain_guard(Function *f, uint32_t base, Chain *chain) {
  uint32_t null = TEMP(f, NULL), a = TEMP(f, BINARY, 6, base, null);
  uint32_t first = EMIT(f, BRANCH, a, 0);
  /* Fallthrough: base is null. */
  EMIT(f, MOVE, chain->out, chain->deletion ? TEMP(f, BOOLEAN, 1) : undefined(f));
  push(&chain->jumps, EMIT(f, JUMP, 0));
  output(f)->code[first].args[1] = output(f)->length;
  /* Base is not null; check undefined. */
  uint32_t absent = undefined(f), b = TEMP(f, BINARY, 6, base, absent);
  uint32_t second = EMIT(f, BRANCH, b, 0);
  /* Fallthrough: base is undefined. */
  EMIT(f, MOVE, chain->out, chain->deletion ? TEMP(f, BOOLEAN, 1) : undefined(f));
  push(&chain->jumps, EMIT(f, JUMP, 0));
  output(f)->code[second].args[1] = output(f)->length;
}

/* A nullable array loses its single ZX tag. A method read through a union,
 * computed key or optional call still needs the original array as `this`. */
static int receiver_method_owner(Type *owner) {
  if (owner->kind == TYPE_UNION) {
    return receiver_method_owner(owner->element) ||
           receiver_method_owner(owner->result);
  }
  return owner->kind == ZX_ARRAY || owner->kind == TYPE_PROMISE ||
         zx_buffer_or_data_view(owner->numeric_view);
}

/* Generic alternatives retain their own signature until call inference. */
static int method_receiver(Type *method) {
  if (method->kind == TYPE_UNION) {
    return method_receiver(method->element) || method_receiver(method->result);
  }
  return method->receiver || method->implicit_receiver || method->kind == TYPE_ANY;
}

/* A dynamic JavaScript property can be a host method or a function using
 * `this`, even when its inferred type has no receiver. Evaluate the object
 * and key once, then the arguments, keeping `this` out of the argument list. */
static int needs_receiver(Function *f, Node *call) {
  if (frontend_javascript(f->module)) {
    return 1;
  }
  Type *method = frontend_infer(f->frontend, call->scope, call->a);
  Type *owner = frontend_infer(f->frontend, call->scope, call->a->a);
  method = frontend_call_signatures(f->frontend, call, method);
  return method_receiver(method) || receiver_method_owner(owner);
}

/* SuperProperty retains the method's receiver independently of the object
 * where lookup begins. Evaluate the key expression before GetSuperBase,
 * and leave its conversion to a property key until after that lookup. */
static uint32_t super_base(Function *f, Node *member) {
  uint32_t home = expression(f, member->c);
  uint32_t prototype = TEMP(f, BUILTIN, ZX_BUILTIN_GET_PROTOTYPE_OF);
  return TEMP(f, CALL, prototype, home);
}

static uint32_t constructor_value(Function *f, Symbol *ctor, uint32_t value) {
  if (ctor && ctor->declaration && ctor->declaration->kind == N_GET &&
      (ctor->declaration->flags & (F_GENERATOR | F_ASYNC | F_CONSTRUCT))) {
    /* Keep overrides observable. Only the intrinsic constructor itself is
     * provided by the module's compiled factory. */
    uint32_t pair = TEMP(f, GLOBAL_GET, ctor->module->index, ctor->slot);
    uint32_t original = TEMP(f, GET, pair, number(f, 0));
    uint32_t intrinsic = TEMP(f, BINARY, 6, original, value);
    uint32_t changed = EMIT(f, BRANCH, intrinsic, 0);
    EMIT(f, MOVE, value, TEMP(f, GET, pair, number(f, 1)));
    output(f)->code[changed].args[1] = output(f)->length;
  }
  return value;
}

static Node *private_lookup(Node *member) {
  return member->kind == N_GET && (member->flags & F_PRIVATE_RECEIVER)
             ? (member->c ? member->c : member->b)
             : NULL;
}

/* A read of a member or element whose type comes from a declaration is a
 * typed value: the checker proved the shape, so the read is followed by an
 * unbox of the declared type, and a value that violates the declaration
 * fails cleanly at run time. Inferred types (index signatures, record
 * value types, optional members) stay dynamic: TypeScript reports those
 * without undefined even when the read misses. */
static int signature_kind(Type *type);

static uint32_t declared_read(Function *f, Node *member, uint32_t value) {
  if (frontend_javascript(f->module) || (member->flags & F_OPTIONAL)) {
    return value;
  }
  Type *type = NULL;
  int optional = 0;
  if (member->kind == N_GET) {
    if (member->symbol && member->symbol->declaration &&
        member->symbol->declaration->annotation && member->symbol->type) {
      type = member->symbol->type;
      optional = member->symbol->optional;
    }
    if (!type && member->text) {
      /* A plain interface read resolves through the receiver's declared
         shape: the field list carries each member's declaration. */
      Type *shape = member->a ? member->a->type : NULL;
      if (shape && shape->kind == ZX_OBJECT && shape->properties) {
        for (Symbol *field = shape->properties; field; field = field->next) {
          if (!strcmp(field->name, member->text)) {
            if (field->declaration && field->declaration->annotation && field->type) {
              type = field->type;
              optional = field->optional;
            }
            break;
          }
        }
      }
    }
  } else if (member->kind == N_INDEX) {
    /* An indexed read on a declared array stays dynamic: TypeScript's
       noUncheckedIndexedAccess is off, so the element type lies about
       out-of-range reads, which return undefined. */
    return value;
  }
  /* Optionality lives on the field's symbol, not on its type; a declared
     optional read may legally miss, so it stays dynamic. */
  if (!type || type->optional || optional) {
    return value;
  }
  int kind = signature_kind(type);
  if (kind == ZX_NUMBER) {
    return TEMP(f, TYPED_UNBOX, ZX01_F64, value);
  }
  return kind == ZX_BOOLEAN ? TEMP(f, TYPED_UNBOX, ZX01_BOOL, value) : value;
}

/* Lua values can reach a different module through an untyped argument. In a
   mixed graph test the actual receiver before any property-key coercion. */
static uint32_t value_kind_is(Function *f, uint32_t value, int kind) {
  uint32_t type = TEMP(f, BUILTIN, ZX_BUILTIN_VALUE_TYPE);
  uint32_t actual = TEMP(f, CALL, type, value);
  return TEMP(f, BINARY, binary_id("==="), actual, number(f, kind));
}

static uint32_t table_index(Function *f, uint32_t key) {
  uint32_t index = TEMP(f, MOVE, key);
  uint32_t numeric = value_kind_is(f, key, ZX_NUMBER);
  uint32_t other = EMIT(f, BRANCH, numeric, 0);
  EMIT(f, MOVE, index, TEMP(f, BINARY, binary_id("+"), key, number(f, 1)));
  uint32_t done = EMIT(f, JUMP, 0);
  output(f)->code[other].args[1] = output(f)->length;
  uint32_t bytes = TEMP(f, BUILTIN, ZX_BUILTIN_AS_BYTES);
  EMIT(f, MOVE, index, TEMP(f, CALL, bytes, key));
  output(f)->code[done].args[0] = output(f)->length;
  return index;
}

static uint32_t property_read(Function *f, uint32_t object, uint32_t key, int has) {
  uint32_t ordinary = 0, done = 0, result = 0;
  if (f->lua_tables) {
    uint32_t table = value_kind_is(f, object, ZX_TABLE);
    ordinary = EMIT(f, BRANCH, table, 0);
    uint32_t index = table_index(f, key);
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_TABLE_GET);
    uint32_t value = TEMP(f, CALL, get, object, index);
    /* Only a missing field exposes the sequence border. An explicit zero or
       false is still an own property. */
    uint32_t missing = TEMP(f, BINARY, binary_id("==="), value, undefined(f));
    uint32_t present = EMIT(f, BRANCH, missing, 0);
    uint32_t length = TEMP(f, BINARY, binary_id("==="), key, string(f, "length"));
    uint32_t skip = EMIT(f, BRANCH, length, 0);
    uint32_t border = TEMP(f, BUILTIN, ZX_BUILTIN_TABLE_LENGTH);
    EMIT(f, MOVE, value, TEMP(f, CALL, border, object));
    output(f)->code[present].args[1] = output(f)->length;
    output(f)->code[skip].args[1] = output(f)->length;
    result = has ? TEMP(f, BINARY, binary_id("!=="), value, undefined(f))
                 : TEMP(f, CALL, TEMP(f, BUILTIN, ZX_BUILTIN_AS_TEXT), value);
    done = EMIT(f, JUMP, 0);
    output(f)->code[ordinary].args[1] = output(f)->length;
  }
  uint32_t value =
      has ? TEMP(f, BINARY, binary_id("in"), key, object) : TEMP(f, GET, object, key);
  if (!f->lua_tables) {
    return value;
  }
  EMIT(f, MOVE, result, value);
  output(f)->code[done].args[0] = output(f)->length;
  return result;
}

static void property_write(Function *f, uint32_t object, uint32_t key, uint32_t value) {
  if (!f->lua_tables) {
    EMIT(f, SET, object, key, value);
    return;
  }
  uint32_t table = value_kind_is(f, object, ZX_TABLE);
  uint32_t ordinary = EMIT(f, BRANCH, table, 0);
  uint32_t index = table_index(f, key);
  uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_TABLE_SET);
  TEMP(f, CALL, set, object, index, value);
  uint32_t done = EMIT(f, JUMP, 0);
  output(f)->code[ordinary].args[1] = output(f)->length;
  EMIT(f, SET, object, key, value);
  output(f)->code[done].args[0] = output(f)->length;
}

static uint32_t member_read(Function *f, Node *member, uint32_t receiver) {
  uint32_t key =
      member->kind == N_GET ? string(f, member->text) : expression(f, member->b);
  Node *lookup = private_lookup(member);
  uint32_t base = lookup ? TEMP(f, CALL, expression(f, lookup), receiver) : receiver;
  if (member->c) {
    if (!lookup) {
      base = super_base(f, member);
    }
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_GET);
    return TEMP(f, CALL, get, base, key, receiver);
  }
  uint32_t value = property_read(f, base, key, 0);
  return constructor_value(f, member->symbol, declared_read(f, member, value));
}

static uint32_t call_member(Function *f, Node *call, uint32_t receiver, Chain *chain) {
  uint32_t target = member_read(f, call->a, receiver);
  if (chain && (call->flags & F_OPTIONAL)) {
    chain_guard(f, target, chain);
  }
  Node list = {.kind = N_ARRAY,
               .items = call->items,
               .source = call->source,
               .start = call->start,
               .scope = call->scope};
  uint32_t values = expression(f, &list);
  uint32_t apply = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_APPLY);
  return TEMP(f, CALL, apply, target, receiver, values);
}

static uint32_t chain_call(Function *, Node *, Chain *);

/* The function id a call can target directly: a plain identifier reading a
   capture-free function declaration that no write in the module tree can
   rebind, in this module, outside an optional chain. Zero when none. */
static uint32_t direct_callee(Function *f, Symbol *resolved, int method, int spreads,
                              int optional) {
  if (method || spreads || optional || !resolved || resolved->written) {
    return 0;
  }
  if (resolved->module && resolved->module != f->module) {
    return 0;
  }
  return resolved->declaration && resolved->declaration->direct_ready
             ? resolved->declaration->function_index
             : 0;
}

/* The linked graph accepts a direct call only when every declared parameter's
   argument carries a provable value type and the operand count matches the
   signature exactly. A typed unbox proves numbers and booleans, and stops
   cleanly when a caller violates the declared contract. Other declared kinds
   have no proving operation, so such sites stay dynamic calls. */
static int direct_arguments(Function *f, Type *fn, Words *args, uint32_t direct) {
  if (!direct || fn->rest || fn->takes_arguments || args->count - 1 != fn->arity) {
    return 0;
  }
  /* Every parameter needs a proving operation before any argument is
     wrapped; a callee whose signature types a parameter as anything other
     than number or boolean takes no matching typed signature and the call
     stays dynamic (boxed arguments). */
  for (size_t k = 0; k < fn->arity; k++) {
    Type *parameter = fn->parameters[k];
    if (parameter->optional) {
      continue;
    }
    int kind = signature_kind(parameter);
    if (kind != ZX_NUMBER && kind != ZX_BOOLEAN) {
      return 0;
    }
  }
  for (size_t k = 0; k < fn->arity; k++) {
    Type *parameter = fn->parameters[k];
    if (parameter->optional) {
      continue;
    }
    int kind = signature_kind(parameter);
    if (kind == ZX_NUMBER) {
      args->data[k + 1] = TEMP(f, TYPED_UNBOX, ZX01_F64, args->data[k + 1]);
    } else {
      args->data[k + 1] = TEMP(f, TYPED_UNBOX, ZX01_BOOL, args->data[k + 1]);
    }
  }
  return 1;
}

static uint32_t chain_expr(Function *f, Node *n, Chain *chain) {
  if (n->kind == N_NON_NULL || n->kind == N_CAST) {
    return chain_expr(f, n->a, chain);
  }
  if (n->kind == N_CALL && !(n->flags & F_PRIVATE_RECEIVER)) {
    return chain_call(f, n, chain);
  }
  /* Preserve intrinsic and namespace lookup on the ordinary prefix. Only
   * optional links need to share the chain's exit jumps. */
  Node *receiver = chain_base(n);
  uint32_t base = chain_optional(receiver) ? chain_expr(f, receiver, chain)
                                           : expression(f, receiver);
  if (n->flags & F_OPTIONAL) {
    chain_guard(f, base, chain);
  }
  if (n->kind == N_CALL) {
    return TEMP(f, CALL, expression(f, n->a), base);
  }
  if (n == chain->deletion) {
    if (n->c) {
      expression(f, n->b);
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
      EMIT(f, THROW, TEMP(f, CALL, error, string(f, "Cannot delete super property")));
      return undefined(f);
    }
    uint32_t key = n->kind == N_GET ? string(f, n->text) : expression(f, n->b);
    /* Box primitives for property deletion. Object(null) and Object(undefined)
     * allocate a fresh object, so keep those invalid bases for the TypeError. */
    uint32_t present = TEMP(f, BINARY, 20, base, TEMP(f, NULL));
    uint32_t skip = EMIT(f, BRANCH, present, 0);
    uint32_t box = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT);
    EMIT(f, MOVE, base, TEMP(f, CALL, box, base));
    output(f)->code[skip].args[1] = output(f)->length;
    return TEMP(f, CALL, TEMP(f, BUILTIN, ZX_BUILTIN_DELETE), base, key);
  }
  if (n->kind == N_GET) {
    double constant;
    if (!(n->flags & F_OPTIONAL) && frontend_math_constant(n, &constant)) {
      return number(f, constant);
    }
  }
  return member_read(f, n, base);
}

/* Numbers, strings and arrays call their built-in methods by name. A method
 * that an interface declares on an array type is a property of the value. */
static int builtin_method(Function *f, Node *call) {
  /* Named built-in calls look up the method on the receiver itself. Keep
   * the separate lookup base for super and private calls, even in defaults. */
  if (call->a->c || private_lookup(call->a)) {
    return 0;
  }
  Type *receiver = frontend_infer(f->frontend, call->scope, call->a->a);
  int kind = frontend_kind(receiver);
  return (kind == ZX_NUMBER || kind == ZX_STRING || kind == ZX_ARRAY) &&
         !frontend_declared_method(f->frontend, call->scope, receiver, call->a->text);
}

static uint32_t chain_call(Function *f, Node *original, Chain *chain) {
  Node unwrapped = *original;
  unwrapped.a = frontend_reference(original->a);
  Node *n = &unwrapped;
  int id = frontend_builtin(n->a);
  if (id >= 0 && !chain_optional(n->a)) {
    /* A statically bound intrinsic is present. Remove this guard before
     * ordinary call lowering so it cannot re-enter the same chain. */
    Node call = *n;
    call.flags &= ~F_OPTIONAL;
    return expression(f, &call);
  }
  int method = n->a->kind == N_GET && builtin_method(f, n);
  int spreads = 0;
  for (Node *a = n->items; a; a = a->next) {
    if (a->flags & F_SPREAD) {
      spreads = 1;
    }
  }
  /* A plain identifier calling a capture-free function declaration that no
     write can rebind targets the emitted function directly: the runtime
     calls it by id, skipping the binding read and dynamic dispatch. */
  uint32_t direct = direct_callee(f, n->a->kind == N_NAME ? n->a->symbol : NULL, method,
                                  spreads, (n->flags & F_OPTIONAL) || chain != NULL);
  uint32_t receiver;
  if (n->a->kind == N_GET || n->a->kind == N_INDEX) {
    Node *base_node = n->a->a;
    receiver = chain_member(base_node) ? chain_expr(f, base_node, chain)
                                       : expression(f, base_node);
    if (n->a->flags & F_OPTIONAL) {
      chain_guard(f, receiver, chain);
    }
    if ((!method || (n->flags & F_OPTIONAL)) && needs_receiver(f, n)) {
      return call_member(f, n, receiver, chain);
    }
    /* A typed callback can omit `this` and still be absent. Resolve it once,
     * before evaluating any arguments (including spreads), and guard the
     * function value independently of the optional receiver. */
    if (!method) {
      receiver = member_read(f, n->a, receiver);
      if (n->flags & F_OPTIONAL) {
        chain_guard(f, receiver, chain);
      }
    }
  } else {
    receiver = direct               ? direct
               : chain_member(n->a) ? chain_expr(f, n->a, chain)
                                    : expression(f, n->a);
    if (n->flags & F_OPTIONAL) {
      chain_guard(f, receiver, chain);
    }
  }
  if (spreads) {
    Words pairs = {0};
    for (Node *a = n->items; a; a = a->next) {
      if (a->flags & F_SPREAD) {
        push(&pairs, expression(f, a->a));
        push(&pairs, TEMP(f, BOOLEAN, 1));
      } else {
        push(&pairs, expression(f, a));
        push(&pairs, TEMP(f, BOOLEAN, 0));
      }
    }
    uint32_t result;
    if (method) {
      Words all = {0};
      push(&all, receiver);
      push(&all, frontend_name(f->frontend, n->a->text));
      for (size_t i = 0; i < pairs.count; i++) {
        push(&all, pairs.data[i]);
      }
      result = temporary(f, ZX_OP_METHOD_SPREAD, all.data, all.count);
      free(all.data);
    } else {
      Words all = {0};
      push(&all, receiver);
      for (size_t i = 0; i < pairs.count; i++) {
        push(&all, pairs.data[i]);
      }
      result = temporary(f, ZX_OP_CALL_SPREAD, all.data, all.count);
      free(all.data);
    }
    free(pairs.data);
    return result;
  }
  Words args = {0};
  if (method) {
    push(&args, receiver);
    push(&args, frontend_name(f->frontend, n->a->text));
  } else {
    push(&args, receiver);
  }
  for (Node *a = n->items; a; a = a->next) {
    push(&args, expression(f, a));
  }
  if (!method && (n->a->kind == N_GET || n->a->kind == N_INDEX)) {
    Type *fn_type = frontend_infer(f->frontend, n->scope, n->a);
    size_t fixed =
        fn_type->takes_arguments ? 0 : fn_type->arity - (fn_type->rest ? 1 : 0);
    for (size_t i = args.count - 1; i < fixed; i++) {
      push(&args, undefined(f));
    }
  }
  uint32_t result = temporary(f,
                              direct   ? ZX_OP_DIRECT
                              : method ? ZX_OP_METHOD
                                       : ZX_OP_CALL,
                              args.data, args.count);
  free(args.data);
  return result;
}

typedef enum {
  BIND_LOCAL,
  BIND_CAPTURE,
  BIND_EXISTING,
  BIND_LEXICAL,
  BIND_ASSIGN
} BindMode;

static void bind_pattern(Function *, Node *, uint32_t, BindMode);
static void allocate_pattern(Function *, Node *, int);
static uint32_t named_value(Function *, Node *, const char *);
static uint32_t property_key(Function *, uint32_t);
static uint32_t unresolved_name(Function *, Node *);
static uint32_t closure(Function *, Node *, const char *);
static void start(Function *, Frontend *, SourceModule *, Function *, const char *,
                  size_t);
static void finish(Function *);
static uint32_t close_child(Function *, Function *, Node *);

/* Compiles a zero-argument closure for a try body, catcher or finisher. */
static uint32_t try_thunk(Function *f, Node *body, const char *name, Node *param,
                          int finishing) {
  Function child;
  start(&child, f->frontend, f->module, f, name, body->start);
  child.tries = f->tries + 1;
  child.loop = f->loop;
  child.finishing = finishing;
  child.locals = param ? 1 : 0;
  ZxFunction *fn = output(&child);
  fn->arity = param ? 1 : 0;
  fn->parameters = resize(NULL, 1, 1);
  fn->parameters[0] = 255;
  if (param) {
    uint32_t value = TEMP(&child, LOCAL_GET, 0);
    if (param->kind != N_NAME && frontend_javascript(f->module)) {
      allocate_pattern(&child, param, 0);
    }
    bind_pattern(&child, param, value, BIND_LOCAL);
  }
  if (body == f->module->tree) {
    /* The module's declarations and disposal stack are already initialized. */
    statement_list(&child, body->items->next, 1);
  } else {
    block(&child, body, 0);
  }
  finish(&child);
  return close_child(f, &child, body);
}

/* Preserve a pending exception across an inline finally block. A normal
 * finally completion rethrows it, an abrupt one replaces it. */
static uint32_t pending_exception(Function *f, Node *body) {
  Function child;
  start(&child, f->frontend, f->module, f, "<pending exception>", body->start);
  child.locals = 1;
  ZxFunction *fn = output(&child);
  fn->arity = 1;
  fn->parameters = resize(NULL, 1, 1);
  fn->parameters[0] = 255;
  uint32_t error = TEMP(&child, LOCAL_GET, 0);
  EMIT(&child, RETURN, protocol(&child, 1, error));
  finish(&child);
  return close_child(f, &child, body);
}

/* A switch handles break but passes continue through to its enclosing loop.
 * Propagate transfers out of a try thunk until we reach the target function. */
static Loop *control_target(Function *f, int is_break, const char *label) {
  Loop *target = f->loop;
  while (target &&
         ((target->label_only && !label) || (target->is_switch && !is_break) ||
          (label && (!target->label || strcmp(label, target->label))))) {
    target = target->parent;
  }
  return target;
}

static void transfer(Function *f, Loop *target, int is_break) {
  if (f->tries > target->tries) {
    /* A try thunk must distinguish the destination of a labeled break or
     * continue from a transfer to the innermost enclosing loop. */
    uint32_t marker =
        protocol(f, is_break ? 3 : 4, string(f, target->label ? target->label : ""));
    EMIT(f, RETURN, marker);
  } else {
    push(is_break ? &target->breaks : &target->continues, EMIT(f, JUMP, 0));
  }
}

static void try_dispatch(Function *f, uint32_t tag, uint32_t value) {
  uint32_t c = TEMP(f, BINARY, 6, tag, number(f, 1)), skip = EMIT(f, BRANCH, c, 0);
  EMIT(f, THROW, value);
  output(f)->code[skip].args[1] = output(f)->length;
  c = TEMP(f, BINARY, 6, tag, number(f, 2));
  skip = EMIT(f, BRANCH, c, 0);
  EMIT(f, RETURN, f->tries > 0 ? protocol(f, 2, value) : value);
  output(f)->code[skip].args[1] = output(f)->length;
  for (int action = 3; action <= 4; action++) {
    c = TEMP(f, BINARY, 6, tag, number(f, action));
    skip = EMIT(f, BRANCH, c, 0);
    Loop *nearest = control_target(f, action == 3, NULL);
    for (Loop *target = f->loop; target; target = target->parent) {
      if ((!target->label && target != nearest) || (target->is_switch && action != 3)) {
        continue;
      }
      uint32_t match =
          TEMP(f, BINARY, 6, value, string(f, target->label ? target->label : ""));
      uint32_t next = EMIT(f, BRANCH, match, 0);
      transfer(f, target, action == 3);
      output(f)->code[next].args[1] = output(f)->length;
    }
    output(f)->code[skip].args[1] = output(f)->length;
  }
}

/* Lowering visits nested bodies and hoisted declarations out of source order.
   Index each complete block once, then scan at most one partial block per
   function. Keep offsets local to the module, including in import cycles. */
static uint32_t function_line(Frontend *frontend, SourceModule *module, size_t at) {
  enum { STRIDE = 256 };

  const Source *src = &module->source;
  if (at > src->length) {
    at = src->length;
  }
  size_t block = at / STRIDE;
  if (block && !module->line_blocks) {
    size_t count = src->length / STRIDE;
    module->line_blocks = source_alloc(&frontend->arena, count * sizeof(uint32_t));
  }
  uint32_t line = 1;
  size_t first = block;
  while (first && !module->line_blocks[first - 1]) {
    first--;
  }
  if (first) {
    line = module->line_blocks[first - 1];
  }
  size_t pos = first * STRIDE;
  while (first < block) {
    for (size_t end = pos + STRIDE; pos < end; ++pos) {
      line += src->text[pos] == '\n';
    }
    module->line_blocks[first++] = line;
  }
  while (pos < at) {
    line += src->text[pos++] == '\n';
  }
  return line;
}

static void start(Function *f, Frontend *frontend, SourceModule *module,
                  Function *parent, const char *name, size_t at) {
  *f = (Function){.frontend = frontend, .module = module, .parent = parent};
  ZxProgram *p = &frontend->runtime->program;
  if (parent) {
    f->lua_tables = parent->lua_tables;
  } else {
    for (SourceModule *m = frontend->modules; m; m = m->next) {
      if (m->lua) {
        f->lua_tables = 1;
        break;
      }
    }
  }
  f->index = p->function_count++;
  p->functions = resize(p->functions, p->function_count, sizeof *p->functions);
  ZxFunction *fn = output(f);
  *fn = (ZxFunction){.name = frontend_name(frontend, name),
                     .module = module->index,
                     .source_line = function_line(frontend, module, at)};
}

static void finish(Function *f) {
  uint32_t value = undefined(f);
  EMIT(f, RETURN, value);
  ZxFunction *fn = output(f);
  fn->registers = f->registers;
  fn->locals = f->locals;
  fn->captures = f->ncaptures;
}

/* Use resolved symbol identity, including for anonymous temporaries. Keep
   the insertion chain in slot order so closures can emit captures once. */
static size_t location_bucket(Locations *list, Symbol *symbol) {
  uintptr_t key = (uintptr_t)symbol >> 3;
  return (key ^ (key >> 11) ^ (key >> 19)) & (list->capacity - 1);
}

static Location *find_location(Locations *list, Symbol *symbol) {
  Location *l =
      list->buckets ? list->buckets[location_bucket(list, symbol)] : list->first;
  for (; l; l = list->buckets ? l->bucket_next : l->next) {
    if (l->symbol == symbol) {
      return l;
    }
  }
  return NULL;
}

static void index_location(Locations *list, Location *l) {
  size_t i = location_bucket(list, l->symbol);
  l->bucket_next = list->buckets[i];
  list->buckets[i] = l;
}

static Location *add_location(Function *f, Locations *list, Symbol *symbol,
                              uint32_t slot) {
  Location *l = source_alloc(&f->frontend->arena, sizeof *l);
  l->symbol = symbol;
  l->slot = slot;
  if (list->last) {
    list->last->next = l;
  } else {
    list->first = l;
  }
  list->last = l;
  size_t count = ++list->count;
  if (count >= 16 && count > list->capacity) {
    if (count > SIZE_MAX / 2 / sizeof *list->buckets) {
      zx_error("source size overflow");
    }
    list->capacity = list->capacity ? 2 * list->capacity : 32;
    list->buckets =
        source_alloc(&f->frontend->arena, list->capacity * sizeof *list->buckets);
    for (Location *item = list->first; item; item = item->next) {
      index_location(list, item);
    }
  } else if (list->buckets) {
    index_location(list, l);
  }
  return l;
}

static Location *local_binding(Function *f, Symbol *symbol) {
  symbol = frontend_resolve(symbol);
  Location *l = find_location(&f->bindings, symbol);
  return l ? l : add_location(f, &f->bindings, symbol, f->locals++);
}

static uint32_t local(Function *f, Symbol *symbol) {
  return local_binding(f, symbol)->slot;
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
  Location *l = find_location(&f->bindings, symbol);
  if (l) {
    return (Place){.kind = 1, .slot = l->slot};
  }
  l = find_location(&f->captures, symbol);
  if (l) {
    return (Place){.kind = 2, .slot = l->slot};
  }
  if (!f->parent) {
    source_error(node->source, node->start, "unsupported binding %s", symbol->name);
  }
  Place parent = location(f->parent, symbol, node);
  if (!parent.kind) {
    return parent;
  }
  l = add_location(f, &f->captures, symbol, f->ncaptures++);
  return (Place){.kind = 2, .slot = l->slot};
}

/* A closure compiled before a declaration can be called on either side of
 * it. Capture an initially undefined flag alongside the binding. Outside
 * loops and switches, create the flag only on a potentially early access. */
static Symbol *lexical_flag(Function *f, Symbol *s, int initializing) {
  if (!s || s->module || !s->declaration || !frontend_javascript(f->module) ||
      (s->declaration->kind != N_BIND && s->declaration->kind != N_TRY) ||
      (s->declaration->flags & F_VAR)) {
    return NULL;
  }
  for (; f; f = f->parent) {
    Location *l = find_location(&f->bindings, s);
    if (l) {
      if (!l->pending) {
        return NULL;
      }
      if (initializing) {
        /* A switch case can skip the declaration. Check the owner's control
         * flow even when a destructuring try body performs the write. */
        l->pending = f->loop && f->loop->is_switch;
      } else if (!l->ready) {
        l->ready = source_alloc(&f->frontend->arena, sizeof *l->ready);
        local(f, l->ready);
      }
      return l->ready;
    }
  }
  return NULL;
}

static uint32_t load_symbol(Function *f, Symbol *s, Node *n) {
  Place l = location(f, s, n);
  if (!l.kind) {
    return TEMP(f, GLOBAL_GET, l.module, l.slot);
  }
  return temporary(f, l.kind == 1 ? ZX_OP_LOCAL_GET : ZX_OP_CAPTURE_GET, &l.slot, 1);
}

static void check_lexical(Function *f, Symbol *symbol, Node *use) {
  Symbol *s = frontend_resolve(symbol);
  if (!s) {
    return;
  }
  if (frontend_javascript(f->module)) {
    for (Node *p = f->pending; p; p = p->next) {
      if (p->a->kind == N_NAME && frontend_resolve(p->a->symbol) == s) {
        uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
        EMIT(f, THROW,
             TEMP(f, CALL, error,
                  string(f, "Cannot access binding before initialization")));
        return;
      }
    }
  }
  uint32_t ready;
  if (s->lexical_ready) {
    ready = TEMP(f, GLOBAL_GET, s->module->index, s->lexical_ready);
  } else {
    Symbol *flag = lexical_flag(f, s, 0);
    if (!flag) {
      return;
    }
    ready = load_symbol(f, flag, use);
  }
  uint32_t fail = EMIT(f, BRANCH, ready, 0);
  uint32_t valid = EMIT(f, JUMP, 0);
  output(f)->code[fail].args[1] = output(f)->length;
  uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
  EMIT(f, THROW,
       TEMP(f, CALL, error, string(f, "Cannot access binding before initialization")));
  output(f)->code[valid].args[0] = output(f)->length;
}

static uint32_t read_symbol(Function *f, Symbol *s, Node *n) {
  if (s && s->builtin == FRONTEND_GLOBAL_CONSTANT) {
    return !strcmp(s->name, "undefined")
               ? undefined(f)
               : number(f, !strcmp(s->name, "NaN") ? NAN : INFINITY);
  }
  check_lexical(f, s, n);
  return load_symbol(f, s, n);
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
  for (Location *l = child->captures.first; l; l = l->next) {
    push(&captures, capture_cell(f, l->symbol, node));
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

/* An object pattern that reads no property still rejects null and undefined. */
static void require_object_coercible(Function *f, uint32_t value) {
  uint32_t nonnull = TEMP(f, BINARY, binary_id("!=="), value, TEMP(f, NULL));
  uint32_t missing = EMIT(f, BRANCH, nonnull, 0);
  uint32_t absent = TEMP(f, BINARY, binary_id("==="), value, undefined(f));
  uint32_t valid = EMIT(f, BRANCH, absent, 0);
  output(f)->code[missing].args[1] = output(f)->length;
  uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
  EMIT(f, THROW,
       TEMP(f, CALL, error, string(f, "Cannot destructure null or undefined")));
  output(f)->code[valid].args[1] = output(f)->length;
}

/* Copy only enumerable own properties, including symbols. Check exclusions
 * before reading the value so a destructured getter is not invoked twice. */
static uint32_t object_rest(Function *f, Node *pattern, uint32_t value,
                            const uint32_t *computed) {
  uint32_t result = temporary(f, ZX_OP_OBJECT, NULL, 0);
  /* Object(null) and Object(undefined) would silently produce empty objects. */
  require_object_coercible(f, value);
  uint32_t box = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT);
  uint32_t source = TEMP(f, CALL, box, value);
  uint32_t own = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_KEYS);
  uint32_t keys = TEMP(f, CALL, own, source);
  uint32_t length = TEMP(f, GET, keys, string(f, "length"));
  uint32_t index = number(f, 0), one = number(f, 1), yes = TEMP(f, BOOLEAN, 1);
  uint32_t describe = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DESCRIPTOR);
  uint32_t define = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DEFINE);
  uint32_t top = output(f)->length;
  uint32_t more = TEMP(f, BINARY, binary_id("<"), index, length);
  uint32_t done = EMIT(f, BRANCH, more, 0);
  uint32_t key = TEMP(f, GET, keys, index);
  Words skip = {0};
  size_t entry = 0;
  for (Node *b = pattern->items; b && !(b->flags & F_REST); b = b->next, entry++) {
    uint32_t name = b->c ? computed[entry] : string(f, b->text);
    uint32_t different = TEMP(f, BINARY, binary_id("!=="), key, name);
    push(&skip, EMIT(f, BRANCH, different, 0));
  }
  uint32_t descriptor = TEMP(f, CALL, describe, source, key);
  push(&skip, EMIT(f, BRANCH, descriptor, 0));
  uint32_t enumerable = TEMP(f, GET, descriptor, string(f, "enumerable"));
  push(&skip, EMIT(f, BRANCH, enumerable, 0));
  uint32_t item = TEMP(f, GET, source, key);
  uint32_t data = TEMP(f, OBJECT, frontend_name(f->frontend, "value"), item,
                       frontend_name(f->frontend, "enumerable"), yes,
                       frontend_name(f->frontend, "writable"), yes,
                       frontend_name(f->frontend, "configurable"), yes);
  TEMP(f, CALL, define, result, key, data);
  for (size_t i = 0; i < skip.count; i++) {
    output(f)->code[skip.data[i]].args[1] = output(f)->length;
  }
  free(skip.data);
  uint32_t next = TEMP(f, BINARY, binary_id("+"), index, one);
  EMIT(f, MOVE, index, next);
  EMIT(f, JUMP, top);
  output(f)->code[done].args[1] = output(f)->length;
  return result;
}

// Only declaration evaluation ends the temporal dead zone. The document
// host owns lexical cells for scripts, standalone cycles use a ZX flag.
static void initialize_lexical(Function *f, Symbol *s, Node *node, uint32_t value) {
  ZxModule *out = &f->frontend->runtime->program.modules[f->module->index];
  if (f->module->script) {
    s->script_initializer = out->slots++;
    EMIT(f, GLOBAL_SET, f->module->index, s->script_initializer, value);
  } else {
    write_symbol(f, s, value, node);
    if (s->lexical_ready) {
      EMIT(f, GLOBAL_SET, f->module->index, s->lexical_ready, TEMP(f, BOOLEAN, 1));
    }
  }
}

/* Both GetIterator and IteratorNext require an object before any of its
 * properties may be read. Object(x) preserves exactly the object values. */
static void iterator_object(Function *f, uint32_t value) {
  uint32_t box = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT);
  uint32_t invalid =
      TEMP(f, BINARY, binary_id("!=="), value, TEMP(f, CALL, box, value));
  uint32_t valid = EMIT(f, BRANCH, invalid, 0);
  uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
  EMIT(f, THROW,
       TEMP(f, CALL, error, string(f, "Iterator method must return an object")));
  output(f)->code[valid].args[1] = output(f)->length;
}

/* Iterator methods receive the iterator as this and no positional args. */
static uint32_t iterator_call(Function *f, uint32_t iterator, uint32_t method,
                              int async) {
  uint32_t apply = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_APPLY);
  uint32_t args = temporary(f, ZX_OP_ARRAY, NULL, 0);
  uint32_t result = TEMP(f, CALL, apply, method, iterator, args);
  if (async) {
    result = TEMP(f, AWAIT, result);
  }
  iterator_object(f, result);
  return result;
}

typedef struct {
  Symbol *symbol;
  Node *node, *private_reader;
  uint32_t object, key, receiver;
} Reference;

static Reference reference(Function *, Node *);
static void write_reference(Function *, Reference, uint32_t);

static const char *binding_name(Node *target) {
  return target && target->kind == N_NAME ? target->text : NULL;
}

/* An array pattern caches the iterator and its next method. The first slot
 * is undefined once done, including while IteratorStepValue runs. A failed
 * step never closes its own iterator, but a failed assignment must. */
static uint32_t pattern_iterator(Function *f, uint32_t value) {
  uint32_t symbol = TEMP(f, BUILTIN, ZX_BUILTIN_WELL_KNOWN_SYMBOL);
  uint32_t key = TEMP(f, CALL, symbol, string(f, "iterator"));
  uint32_t iterator = iterator_call(f, value, TEMP(f, GET, value, key), 0);
  uint32_t next = TEMP(f, GET, iterator, string(f, "next"));
  return TEMP(f, ARRAY, iterator, next);
}

static uint32_t pattern_step(Function *f, uint32_t record, int rest, int elision) {
  uint32_t item = rest ? temporary(f, ZX_OP_ARRAY, NULL, 0) : undefined(f);
  uint32_t slot = number(f, 0), iterator = TEMP(f, GET, record, slot);
  uint32_t exhausted = EMIT(f, BRANCH, iterator, 0);
  EMIT(f, SET, record, slot, undefined(f));
  uint32_t next = TEMP(f, GET, record, number(f, 1));
  uint32_t top = output(f)->length;
  uint32_t result = iterator_call(f, iterator, next, 0);
  uint32_t done = TEMP(f, GET, result, string(f, "done"));
  uint32_t end = EMIT(f, BRANCH, TEMP(f, UNARY, 0, done), 0);
  if (rest) {
    /* A rest element consumes the same iterator, without re-reading next
     * or asking the iterator for a second Symbol.iterator method. */
    uint32_t value = TEMP(f, GET, result, string(f, "value"));
    uint32_t index = TEMP(f, GET, item, string(f, "length"));
    uint32_t yes = TEMP(f, BOOLEAN, 1);
    uint32_t data = TEMP(f, OBJECT, frontend_name(f->frontend, "value"), value,
                         frontend_name(f->frontend, "enumerable"), yes,
                         frontend_name(f->frontend, "writable"), yes,
                         frontend_name(f->frontend, "configurable"), yes);
    TEMP(f, CALL, TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DEFINE), item, index, data);
    EMIT(f, JUMP, top);
  } else {
    if (!elision) {
      EMIT(f, MOVE, item, TEMP(f, GET, result, string(f, "value")));
    }
    EMIT(f, SET, record, slot, iterator);
  }
  output(f)->code[end].args[1] = output(f)->length;
  output(f)->code[exhausted].args[1] = output(f)->length;
  return item;
}

static void pattern_close(Function *f, uint32_t record) {
  uint32_t slot = number(f, 0), iterator = TEMP(f, GET, record, slot);
  uint32_t exhausted = EMIT(f, BRANCH, iterator, 0);
  EMIT(f, SET, record, slot, undefined(f));
  uint32_t close = TEMP(f, GET, iterator, string(f, "return"));
  uint32_t present = TEMP(f, BINARY, binary_id("!="), close, TEMP(f, NULL));
  uint32_t skip = EMIT(f, BRANCH, present, 0);
  iterator_call(f, iterator, close, 0);
  output(f)->code[skip].args[1] = output(f)->length;
  output(f)->code[exhausted].args[1] = output(f)->length;
}

static void bind_items(Function *, Node *, uint32_t, BindMode);

/* The try body writes through captures. Reserve slots for parameter and
 * catch patterns, keeping any cells already captured at block entry. */
static void pattern_locals(Function *f, Node *p) {
  if (p->kind == N_NAME) {
    local(f, p->symbol);
    return;
  }
  for (Node *b = p->items; b; b = b->next) {
    if (b->kind != N_EMPTY) {
      pattern_locals(f, b->a);
    }
  }
}

/* Protect reference evaluation, defaults, nested bindings and PutValue.
 * The close operation must not replace an exception already in flight. */
static void bind_array(Function *f, Node *p, uint32_t value, BindMode mode) {
  uint32_t record = pattern_iterator(f, value);
  int protect = 0;
  for (Node *b = p->items; b; b = b->next) {
    if (b->kind != N_EMPTY && (mode == BIND_ASSIGN || b->b || b->a->kind != N_NAME)) {
      protect = 1;
      break;
    }
  }
  if (!protect) {
    bind_items(f, p, record, mode);
    pattern_close(f, record);
    return;
  }
  if (mode == BIND_LOCAL) {
    pattern_locals(f, p);
    mode = BIND_CAPTURE;
  }
  Symbol *saved = source_alloc(&f->frontend->arena, sizeof *saved);
  EMIT(f, LOCAL_NEW, local(f, saved), record);
  Function child;
  start(&child, f->frontend, f->module, f, "<array pattern>", p->start);
  child.pending = f->pending;
  bind_items(&child, p, read_symbol(&child, saved, p), mode);
  finish(&child);
  uint32_t body = close_child(f, &child, p);
  uint32_t catcher = pending_exception(f, p);
  uint32_t result = TEMP(f, TRY, body, catcher, undefined(f));
  uint32_t tag = TEMP(f, GET, result, number(f, 0));
  start(&child, f->frontend, f->module, f, "<pattern close>", p->start);
  pattern_close(&child, read_symbol(&child, saved, p));
  finish(&child);
  uint32_t close = close_child(f, &child, p);
  uint32_t normal = EMIT(f, BRANCH, tag, 0);
  TEMP(f, TRY, close, catcher, undefined(f));
  EMIT(f, THROW, TEMP(f, GET, result, number(f, 1)));
  output(f)->code[normal].args[1] = output(f)->length;
  TEMP(f, CALL, close);
}

static void bind_pattern(Function *f, Node *p, uint32_t value, BindMode mode) {
  if (p->kind == N_NAME) {
    if (mode == BIND_ASSIGN) {
      write_reference(f, reference(f, p), value);
      return;
    }
    if (!p->symbol && mode == BIND_EXISTING && frontend_javascript(f->module)) {
      unresolved_name(f, p);
      return;
    }
    if (mode == BIND_LEXICAL) {
      initialize_lexical(f, p->symbol, p, value);
      return;
    }
    if (mode == BIND_LOCAL) {
      local(f, p->symbol);
    } else if (mode == BIND_EXISTING) {
      check_lexical(f, p->symbol, p);
    }
    write_symbol(f, p->symbol, value, p);
    if (mode == BIND_LOCAL || mode == BIND_CAPTURE) {
      Symbol *flag = lexical_flag(f, frontend_resolve(p->symbol), 1);
      if (flag) {
        write_symbol(f, flag, TEMP(f, BOOLEAN, 1), p);
      }
    }
    return;
  }
  if (p->kind == N_ARRAY && frontend_javascript(f->module)) {
    bind_array(f, p, value, mode);
    return;
  }
  if (p->kind == N_OBJECT && (!p->items || frontend_javascript(f->module))) {
    require_object_coercible(f, value);
  }
  bind_items(f, p, value, mode);
}

static void bind_items(Function *f, Node *p, uint32_t value, BindMode mode) {
  /* Pull the prefix in order, interleaving its defaults with iterator steps.
   * Only the remaining elements are materialized into the fresh rest array. */
  Node *last = p->items;
  while (last && last->next) {
    last = last->next;
  }
  /* JavaScript reads every array pattern through the iterator its value
   * provides. Typed sources index the array unless a rest element collects
   * the remaining items. */
  int protocol = p->kind == N_ARRAY && frontend_javascript(f->module);
  int iterate = !protocol && p->kind == N_ARRAY && last && (last->flags & F_REST);
  uint32_t iterator = 0, next = 0, active = 0;
  if (iterate) {
    uint32_t from = TEMP(f, BUILTIN, ZX_BUILTIN_ITERATOR_FROM);
    iterator = TEMP(f, CALL, from, value);
    next = TEMP(f, GET, iterator, string(f, "next"));
    active = TEMP(f, BOOLEAN, 1);
  }
  /* A rest element leaves out the converted computed keys before it. */
  size_t entries = 0;
  for (Node *b = p->items; b; b = b->next) {
    entries++;
  }
  uint32_t *computed = resize(NULL, entries ? entries : 1, sizeof *computed);
  size_t i = 0;
  for (Node *b = p->items; b; b = b->next, i++) {
    // A computed key is converted once, before its target is resolved.
    if (b->c) {
      computed[i] = property_key(f, expression(f, b->c));
    }
    // Resolve a property target once, before reading its source or default.
    int member = b->a && (b->a->kind == N_GET || b->a->kind == N_INDEX);
    Reference destination = {0};
    if (member) {
      destination = reference(f, b->a);
    }
    uint32_t item;
    if (protocol) {
      item = pattern_step(f, value, b->flags & F_REST, b->kind == N_EMPTY);
    } else if (iterate) {
      item = b->flags & F_REST ? temporary(f, ZX_OP_ARRAY, NULL, 0) : undefined(f);
      uint32_t exhausted = EMIT(f, BRANCH, active, 0);
      if (b->flags & F_REST) {
        uint32_t from = TEMP(f, BUILTIN, ZX_BUILTIN_ARRAY_FROM);
        uint32_t remaining = TEMP(f, CALL, from, iterator);
        EMIT(f, MOVE, item, remaining);
        EMIT(f, MOVE, active, TEMP(f, BOOLEAN, 0));
      } else {
        uint32_t record = iterator_call(f, iterator, next, 0);
        uint32_t done = TEMP(f, GET, record, string(f, "done"));
        uint32_t more = TEMP(f, UNARY, 0, done);
        EMIT(f, MOVE, active, more);
        if (b->kind != N_EMPTY) {
          uint32_t skip = EMIT(f, BRANCH, active, 0);
          uint32_t current = TEMP(f, GET, record, string(f, "value"));
          EMIT(f, MOVE, item, current);
          output(f)->code[skip].args[1] = output(f)->length;
        }
      }
      output(f)->code[exhausted].args[1] = output(f)->length;
    } else if (b->kind == N_EMPTY) {
      continue;
    } else if (b->flags & F_REST) {
      item = object_rest(f, p, value, computed);
    } else {
      uint32_t key = p->kind == N_ARRAY ? number(f, i)
                     : b->c             ? computed[i]
                                        : string(f, b->text);
      item = property_read(f, value, key, 0);
    }
    if (b->kind == N_EMPTY) {
      continue;
    }
    if (b->b) {
      uint32_t absent = undefined(f), condition = TEMP(f, BINARY, 6, item, absent),
               skip = EMIT(f, BRANCH, condition, 0);
      uint32_t initial = named_value(f, b->b, binding_name(b->a));
      EMIT(f, MOVE, item, initial);
      output(f)->code[skip].args[1] = output(f)->length;
    }
    if (member) {
      write_reference(f, destination, item);
    } else {
      bind_pattern(f, b->a, item, mode);
    }
  }
  free(computed);
}

/* The existing lambda marker records that a function has no [[Construct]]. */
static const char *lambda_name(Function *f, const char *name) {
  size_t size = strlen(name) + sizeof "<lambda>";
  char *marked = source_alloc(&f->frontend->arena, size);
  snprintf(marked, size, "<lambda>%s", name);
  return marked;
}

/* An anonymous JavaScript function takes the name of the binding or property
 * it initializes. An arrow or method keeps the lambda marker that leaves it
 * without a prototype, followed by that name. Bindings the compiler made for
 * itself, written in double brackets, name nothing. */
static uint32_t named_value(Function *f, Node *value, const char *name) {
  if (!value || !name || !strncmp(name, "[[", 2) || !frontend_javascript(f->module) ||
      value->kind != N_FUNCTION || (value->flags & F_CLASS)) {
    return expression(f, value);
  }
  if (value->text && !(value->flags & F_ARROW)) {
    /* A named expression keeps its own binding name. */
    return closure(f, value, value->text);
  }
  if (value->text) {
    return expression(f, value);
  }
  if (value->flags & (F_CONSTRUCT | F_GENERATOR)) {
    return closure(f, value, name);
  }
  return closure(f, value, lambda_name(f, name));
}

/* A generator captures its own function identity. Its public binding may be
 * reassigned, and the prototype is looked up afresh on each invocation. */
static uint32_t generator_function(Function *f, Symbol *self, uint32_t fn, Node *node) {
  uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
  const char *family =
      node->a->flags & F_ASYNC ? "AsyncGeneratorFunction" : "GeneratorFunction";
  uint32_t parent = TEMP(f, CALL, get, string(f, family));
  uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_SET_PROTOTYPE);
  TEMP(f, CALL, set, fn, parent);
  uint32_t create = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_CREATE);
  uint32_t base = TEMP(f, CALL, get, string(f, self->name));
  uint32_t prototype = TEMP(f, CALL, create, base);
  uint32_t desc = TEMP(f, OBJECT, frontend_name(f->frontend, "value"), prototype,
                       frontend_name(f->frontend, "writable"), TEMP(f, BOOLEAN, 1));
  uint32_t define = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DEFINE);
  TEMP(f, CALL, define, fn, string(f, "prototype"), desc);
  write_symbol(f, self, fn, node);
  return fn;
}

static uint32_t generator_instance(Function *f, Node *at, uint32_t instance) {
  uint32_t self = read_symbol(f, f->generator, at);
  uint32_t prototype = TEMP(f, GET, self, string(f, "prototype"));
  uint32_t box = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT);
  uint32_t primitive =
      TEMP(f, BINARY, binary_id("!=="), TEMP(f, CALL, box, prototype), prototype);
  uint32_t ready = EMIT(f, BRANCH, primitive, 0);
  uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
  EMIT(f, MOVE, prototype, TEMP(f, CALL, get, string(f, f->generator->name)));
  output(f)->code[ready].args[1] = output(f)->length;
  uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_SET_PROTOTYPE);
  return TEMP(f, CALL, set, instance, prototype);
}

/* Structural types can be implemented by values with different ZX tags.
 * In particular, a tuple and an object can supply the same indexed fields. */
static int signature_kind(Type *type) {
  if (type && type->kind == TYPE_UNION) {
    int a = signature_kind(type->element), b = signature_kind(type->result);
    return a == b ? a : TYPE_UNKNOWN;
  }
  if (type && type->kind == ZX_OBJECT && type->properties && !type->library_name &&
      !type->element && !type->symbol_index) {
    for (Symbol *field = type->properties; field; field = field->next) {
      if (!field->optional && strcmp(field->name, "length") &&
          strcmp(field->name, "toString") &&
          !frontend_numeric_member_name(field->name)) {
        return ZX_OBJECT;
      }
    }
    return TYPE_UNKNOWN;
  }
  return frontend_empty_structure(type) ? TYPE_UNKNOWN : frontend_kind(type);
}

/* A declared TypeScript number or boolean result is a typed f64 or bool. A
 * returned value of another type fails where it leaves the function, as a
 * typed parameter does where it enters. An inferred result stays dynamic:
 * TypeScript infers boolean for `record[key]` that may be undefined. */
static unsigned result_kind(Function *f, Node *node, Type *type) {
  if (node->flags & F_ASYNC) {
    return ZX_RESULT_ASYNC;
  }
  int kind = signature_kind(type->result);
  if (frontend_javascript(f->module) || (node->flags & (F_GENERATOR | F_CLASS)) ||
      !node->annotation) {
    return kind;
  }
  return kind == ZX_NUMBER    ? ZX01_TYPED_TAG | ZX01_F64
         : kind == ZX_BOOLEAN ? ZX01_TYPED_TAG | ZX01_BOOL
                              : kind;
}

static uint32_t closure(Function *f, Node *node, const char *name) {
  Function child;
  /* Generators get a prototype explicitly in generator_function, but like
   * methods they have no [[Construct]], even after a prototype change. */
  if (name && (node->flags & F_GENERATOR) && frontend_javascript(f->module)) {
    name = lambda_name(f, name);
  }
  start(&child, f->frontend, f->module, f, name ? name : "<lambda>", node->start);
  child.function = node;
  Type *type = frontend_infer(f->frontend, node->scope, node);
  if ((node->flags & F_GENERATOR) && frontend_javascript(f->module)) {
    child.generator = source_alloc(&f->frontend->arena, sizeof *child.generator);
    child.generator->name = node->a->flags & F_ASYNC ? "AsyncGenerator" : "Generator";
    uint32_t slot = local(f, child.generator);
    EMIT(f, LOCAL_NEW, slot, undefined(f));
  }
  uint32_t arity = 0;
  for (Node *p = node->items; p; p = p->next) {
    if (p->a->kind == N_NAME) {
      local(&child, p->a->symbol);
    } else {
      child.locals++;
    }
    arity++;
  }
  /* An unobserved arguments object need never exist. The wrapper copies the
     rest suffix directly to the final formal parameter, including for methods. */
  int direct_rest = type->rest && !type->takes_arguments;
  if (type->takes_arguments) {
    local(&child, frontend_find(node->scope, "arguments", 0));
    arity++;
  }
  ZxFunction *fn = output(&child);
  fn->arity = arity;
  fn->parameters = resize(NULL, arity ? arity : 1, 1);
  fn->result = result_kind(f, node, type);
  Node *allocation = parse_class_receiver(node);
  if (allocation) {
    allocate_pattern(&child, allocation->items->a, 0);
    statement(&child, allocation, 0);
  }
  size_t i = 0;
  for (Node *p = node->items; p; p = p->next, i++) {
    Type *parameter =
        type->receiver && !i ? type->receiver : type->parameters[i - !!type->receiver];
    output(&child)->parameters[i] =
        frontend_javascript(f->module) || (p->flags & (F_OPTIONAL | F_REST)) ||
                (!i && type->receiver)
            ? 255
        : parameter->numeric_view ? ZX_OBJECT
                                  : signature_kind(parameter);
    uint32_t value = TEMP(&child, LOCAL_GET, i);
    if ((p->flags & F_REST) && !direct_rest) {
      /* The wrapper places the original argument list in its final slot.
       * Keep it intact for explicit uses of arguments in the same function. */
      uint32_t supplied =
          type->takes_arguments ? TEMP(&child, LOCAL_GET, arity - 1) : value;
      uint32_t from = TEMP(&child, BUILTIN, ZX_BUILTIN_ARRAY_FROM);
      value = TEMP(&child, CALL, from, supplied);
      size_t fixed = i - !!type->receiver;
      if (fixed) {
        value = TEMP(&child, METHOD, value, frontend_name(f->frontend, "slice"),
                     number(&child, fixed));
      }
      EMIT(&child, LOCAL_SET, i, value);
    }
    if (p->b) {
      uint32_t absent = undefined(&child),
               condition = TEMP(&child, BINARY, 6, value, absent),
               skip = EMIT(&child, BRANCH, condition, 0);
      /* JavaScript module construction supplies new.target via Reflect.construct.
       * Reject ordinary calls before evaluating user parameter defaults. */
      if (!i && type->receiver && (node->flags & F_CLASS) &&
          frontend_javascript(f->module) && !f->module->script) {
        uint32_t error = TEMP(&child, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
        EMIT(&child, THROW,
             TEMP(&child, CALL, error,
                  string(&child, "Class constructor requires new")));
        output(&child)->code[skip].args[1] = output(&child)->length;
        continue;
      }
      child.pending = p;
      value = named_value(&child, p->b, binding_name(p->a));
      child.pending = NULL;
      EMIT(&child, LOCAL_SET, i, value);
      output(&child)->code[skip].args[1] = output(&child)->length;
      value = TEMP(&child, LOCAL_GET, i);
    }
    if (p->a->kind != N_NAME) {
      bind_pattern(&child, p->a, value, BIND_LOCAL);
    }
  }
  if (type->takes_arguments || type->rest) {
    output(&child)->parameters[arity - 1] = direct_rest ? ZX_ARRAY : ZX_OBJECT;
  }
  if (node->a->kind == N_BLOCK) {
    /* Allocate each hoisted cell before creating any nested closures. A
     * redeclared parameter already owns a cell in the parameter list. */
    for (Symbol *s = node->scope->symbols; s; s = s->next) {
      if (!s->is_type && !s->module && (s->declaration->flags & F_VAR)) {
        uint32_t slot = local(&child, s), value = undefined(&child);
        EMIT(&child, LOCAL_NEW, slot, value);
      }
    }
    Node body = *node->a;
    if (allocation) {
      body.items = allocation->next;
    }
    block(&child, &body, 0);
  } else {
    uint32_t value = expression(&child, node->a);
    EMIT(&child, RETURN, value);
  }
  finish(&child);
  uint32_t raw = close_child(f, &child, node);
  /* A capture-free definition can be called directly by id: the runtime
     rebuilds its closure from the function table alone. Async and generator
     bodies carry a special result or wrapper the direct path would skip, and
     JavaScript argument counts are not checked, so only typed source with an
     exact call shape qualifies. */
  node->function_index = child.index;
  node->direct_ready = child.ncaptures == 0 &&
                       !(node->flags & (F_ASYNC | F_GENERATOR)) &&
                       !frontend_javascript(f->module);
  /* In JavaScript a callee can flow through a variable without a static
   * signature. TypeScript methods with optional parameters can also be
   * called indirectly, including via the iterator protocol. */
  if (!type->receiver && !type->takes_arguments && !type->rest &&
      (!type->arity ||
       (!frontend_javascript(f->module) && type->required == type->arity))) {
    return child.generator ? generator_function(f, child.generator, raw, node) : raw;
  }
  size_t length = 0;
  for (Node *p = type->receiver ? node->items->next : node->items;
       p && !p->b && !(p->flags & F_REST); p = p->next) {
    length++;
  }
  uint32_t wrapper = TEMP(f, BUILTIN, ZX_BUILTIN_FUNCTION_WRAP),
           receiver = number(f, (node->flags & F_NEW_TARGET) && type->receiver
                                    ? 2
                                    : !!type->receiver),
           arguments = number(f, direct_rest ? ZX_WRAP_REST
                                             : type->takes_arguments || type->rest),
           size = number(f, length);
  uint32_t wrapped = TEMP(f, CALL, wrapper, raw, receiver, arguments, size);
  if ((node->flags & F_CLASS) && frontend_javascript(f->module)) {
    /* Class constructors retain their original, non-writable prototype. */
    uint32_t key = string(f, "prototype");
    uint32_t proto = TEMP(f, GET, wrapped, key);
    uint32_t desc = TEMP(f, OBJECT, frontend_name(f->frontend, "value"), proto,
                         frontend_name(f->frontend, "writable"), TEMP(f, BOOLEAN, 0));
    uint32_t define = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DEFINE);
    TEMP(f, CALL, define, wrapped, key, desc);
  }
  return child.generator ? generator_function(f, child.generator, wrapped, node)
                         : wrapped;
}

/* Typed source constructs with a plain call, and its factories need not be
 * constructors. JavaScript calls a constructor it imports from typed source,
 * by name or through the module namespace, the same way. */
static int typed_import(Node *callee) {
  Node *owner = callee->kind == N_GET ? callee->a : callee;
  if (owner->kind != N_NAME || !owner->symbol) {
    return 0;
  }
  Symbol *symbol = frontend_resolve(owner->symbol);
  if (callee->kind == N_GET) {
    /* A namespace import is an object of aliases for the module's exports. */
    Node *exports = symbol->declaration ? symbol->declaration->b : NULL;
    symbol = NULL;
    if (exports && exports->kind == N_OBJECT) {
      for (Node *member = exports->items; member && !symbol; member = member->next) {
        if (member->kind == N_PROPERTY && member->a && member->a->kind == N_NAME &&
            member->a->symbol && !strncmp(member->a->text, "[[Namespace", 11) &&
            !strcmp(member->text, callee->text)) {
          symbol = frontend_resolve(member->a->symbol);
        }
      }
    }
    if (!symbol) {
      return 0;
    }
  }
  return symbol->module && !frontend_javascript_source(&symbol->module->source);
}

static Reference reference(Function *f, Node *n) {
  if (n->kind == N_CAST) {
    return reference(f, n->a);
  }
  if (chain_optional(n)) {
    source_error(n->source, n->start,
                 "TS2779: optional chaining cannot be an assignment target");
  }
  Reference ref = {.node = n};
  if (n->kind == N_NAME) {
    /* JavaScript reports a name it cannot resolve when the reference is used. */
    if (!n->symbol && !frontend_javascript(f->module)) {
      source_error(n->source, n->start, "TS2304: unknown binding %s", n->text);
    }
    ref.symbol = n->symbol;
    return ref;
  }
  if (n->kind == N_GET || n->kind == N_INDEX) {
    ref.object = expression(f, n->a);
    ref.private_reader = private_lookup(n);
    ref.key = n->kind == N_GET ? string(f, n->text) : expression(f, n->b);
    if (n->c) {
      ref.receiver = ref.object;
      if (!ref.private_reader) {
        ref.object = super_base(f, n);
      }
    }
    return ref;
  }
  source_error(n->source, n->start, "unsupported assignment target");
}

/* Computed binding and definition keys must not consult descriptor fields
 * inherited from Object.prototype while converting the original value. */
static uint32_t property_key(Function *f, uint32_t key) {
  uint32_t convert = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
  return TEMP(f, CALL, convert, string(f, "PropertyKey"), key);
}

static uint32_t unresolved_name(Function *f, Node *n) {
  uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
  EMIT(f, THROW, TEMP(f, CALL, error, string(f, n->text)));
  return undefined(f);
}

/* Evaluate the receiver once. A simple private write checks the brand after
 * the RHS, while a compound assignment needs the slot for its initial read. */
static void private_reference(Function *f, Reference *ref) {
  if (ref->private_reader) {
    ref->object = TEMP(f, CALL, expression(f, ref->private_reader), ref->object);
    ref->private_reader = NULL;
  }
}

static uint32_t read_reference(Function *f, Reference *ref) {
  private_reference(f, ref);
  if (ref->node->kind == N_NAME && !ref->symbol) {
    return unresolved_name(f, ref->node);
  }
  if (frontend_javascript(f->module) && ref->node->kind == N_INDEX &&
      ref->node->b->kind != N_NUMBER && ref->node->b->kind != N_STRING) {
    /* GetValue rejects null bases before coercion and caches the key for
     * PutValue. Simple assignments defer conversion until after the RHS. */
    uint32_t convert = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
    ref->key = TEMP(f, CALL, convert, string(f, "PropertyKey"), ref->key, ref->object);
  }
  Reference r = *ref;
  if (r.node->c) {
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_GET);
    return TEMP(f, CALL, get, r.object, r.key, r.receiver);
  }
  return r.symbol ? read_symbol(f, r.symbol, r.node)
                  : property_read(f, r.object, r.key, 0);
}

/* Strictness follows the parser's per-source rule: modules are strict and
 * plain scripts become strict through a top-level directive prologue. Writes
 * to a function expression's immutable self binding use the same rule. */
static int strict_javascript(SourceModule *module) {
  if (!frontend_javascript(module)) {
    return 0;
  }
  size_t length = strlen(module->source.path);
  if (length >= 4 && !strcmp(module->source.path + length - 4, ".mjs")) {
    return 1;
  }
  Lexer look = {.source = &module->source};
  lex_next(&look);
  while (look.token.kind == TOK_STRING) {
    if (look.token.text && !strcmp(look.token.text, "use strict")) {
      return 1;
    }
    lex_next(&look);
    if (look.token.kind == TOK_STRING || token_take(&look, ";")) {
      continue;
    }
    break;
  }
  return 0;
}

/* Nested functions and compiler-generated thunks inherit strict code. */
static int strict_context(Function *f) {
  SourceModule *module = f->module;
  for (; f; f = f->parent) {
    if (f->function && (f->function->flags & F_STRICT_BODY)) {
      return 1;
    }
  }
  return strict_javascript(module);
}

static void write_reference(Function *f, Reference r, uint32_t value) {
  private_reference(f, &r);
  if (r.node->kind == N_NAME && !r.symbol) {
    unresolved_name(f, r.node);
    return;
  }
  if (r.symbol) {
    /* PutValue runs after RHS evaluation, even for a non-writable global. */
    if (r.symbol->builtin == FRONTEND_GLOBAL_CONSTANT &&
        frontend_javascript(f->module)) {
      if (strict_context(f)) {
        uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
        EMIT(f, THROW,
             TEMP(f, CALL, error, string(f, "Assignment to read-only global")));
      }
      return;
    }
    if (r.symbol->alias && frontend_javascript(f->module)) {
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
      EMIT(f, THROW,
           TEMP(f, CALL, error, string(f, "Assignment to an import binding")));
      return;
    }
    check_lexical(f, r.symbol, r.node);
    Symbol *target = frontend_resolve(r.symbol);
    Node *declared = target ? target->declaration : NULL;
    if (frontend_javascript(f->module) && declared && declared->kind == N_BIND &&
        (declared->flags & F_CONST)) {
      /* Only the private name of a function expression ignores sloppy writes.
       * Ordinary const bindings throw regardless of their initial value. */
      if (declared->text && !strcmp(declared->text, "[[FunctionName]]") &&
          !strict_context(f)) {
        return;
      }
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
      EMIT(f, THROW,
           TEMP(f, CALL, error, string(f, "Assignment to constant variable")));
      return;
    }
    write_symbol(f, r.symbol, value, r.node);
  } else if (private_lookup(r.node) && (r.node->flags & F_READONLY)) {
    uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
    EMIT(f, THROW, TEMP(f, CALL, error, string(f, "Cannot assign to private method")));
  } else if (r.node->c) {
    uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_SET);
    uint32_t ok = TEMP(f, CALL, set, r.object, r.key, value, r.receiver);
    uint32_t failed = TEMP(f, UNARY, 0, ok);
    uint32_t skip = EMIT(f, BRANCH, failed, 0);
    uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
    const char *message = private_lookup(r.node) ? "Cannot set private accessor"
                                                 : "Cannot set super property";
    EMIT(f, THROW, TEMP(f, CALL, error, string(f, message)));
    output(f)->code[skip].args[1] = output(f)->length;
  } else {
    property_write(f, r.object, r.key, value);
  }
}

static int intrinsic_tag(const char *tag, int svg) {
  if (!svg && !strcmp(tag, "window")) {
    return 1;
  }

  static const struct {
    const char *name;
    int kind;
  } tags[] = {

#define X(name, kind, ...) {#name, kind},
      ELEMENTS(X)
#undef X
  };
  for (size_t i = 0; i < sizeof tags / sizeof *tags; i++) {
    if (!strcmp(tags[i].name, tag) && strcmp(tag, "each")) {
      return !svg || tags[i].kind == ELEM_SVG || tags[i].kind == ELEM_SHAPE;
    }
  }
  return 0;
}

/* An expression that renders an element can depend on the mounted host
 * (refs, sibling lookups, layout). Run it inside the render pass. */
static int renders_elements(Type *type) {
  if (!type) {
    return 0;
  }
  if (type->kind == TYPE_UNION) {
    return renders_elements(type->element) || renders_elements(type->result);
  }
  if (type->kind == ZX_ARRAY) {
    return renders_elements(type->element);
  }
  return type->kind == TYPE_ELEMENT;
}

/* Evaluate each JSX expression in source order. The first render consumes the
 * initial result and subsequent updates can still re-evaluate the binding. */
static uint32_t jsx_binding(Function *f, Node *node) {
  uint32_t fn = thunk(f, node);
  if (renders_elements(node->type)) {
    return fn;
  }
  uint32_t initial = TEMP(f, CALL, fn);
  uint32_t bind = TEMP(f, BUILTIN, ZX_BUILTIN_JSX_BINDING);
  return TEMP(f, CALL, bind, fn, initial);
}

static uint32_t jsx(Function *f, Node *n) {
  const char *tag_name = n->text;
  int preserve = frontend_jsx_runtime(f->frontend) != NULL;
  int fragment = !tag_name[0];
  int intrinsic = !n->b && (fragment || (n->text[0] >= 'a' && n->text[0] <= 'z'));
  int svg = !strncmp(tag_name, "svg:", 4);
  if (svg) {
    tag_name += 4;
  }
  // The browser owns custom elements, MathML and the full SVG vocabulary
  // in an HTML document. Keep JSX validation for authored application views.
  if (!preserve && intrinsic && !fragment && !intrinsic_tag(tag_name, svg) &&
      !frontend_html_document(n->source->path)) {
    source_error(n->source, n->start, "unsupported JSX element %s", n->text);
  }
  uint32_t member = n->b ? expression(f, n->b) : 0;
  Words props = {0}, children = {0};
  int spreads = 0;
  for (Node *p = n->items; p; p = p->next) {
    if (p->flags & F_SPREAD) {
      spreads = 1;
      break;
    }
  }
  int object_op = spreads ? ZX_OP_SPREAD_OBJECT : ZX_OP_OBJECT;
  if (!preserve && spreads && !intrinsic && !n->a) {
    /* Explicit children take precedence. Without nested content the spread
     * may itself supply children, so initialize the default first. */
    push(&props, TEMP(f, BOOLEAN, 0));
    push(&props, string(f, "children"));
    push(&props, temporary(f, ZX_OP_ARRAY, NULL, 0));
  }
  for (Node *p = n->items; p; p = p->next) {
    if (p->flags & F_SPREAD) {
      push(&props, TEMP(f, BOOLEAN, 1));
      push(&props, expression(f, p->a));
      push(&props, undefined(f));
      continue;
    }
    const char *key = !preserve && !strcmp(p->text, "htmlFor") ? "for" : p->text;
    if (!preserve && intrinsic && frontend_jsx_event(p)) {
      static const char *const events[] = {"onClick",
                                           "onKeyDown",
                                           "onInput",
                                           "onChange",
                                           "onCancel",
                                           "onDismiss",
                                           "onSelectionChange",
                                           "onBlur",
                                           "onPointerDown",
                                           "onPointerMove",
                                           "onPointerUp",
                                           "onPointerCancel",
                                           "onPointerEnter",
                                           "onPointerLeave",
                                           "onFrame",
                                           "onCloseRequest",
                                           "onPinch",
                                           "onWheel",
                                           "onContextMenu",
                                           "onSubmit",
                                           "onDocumentKeyDown",
                                           "onClickOutside",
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
      if (!strcmp(key, "onCloseRequest") && strcmp(n->text, "window")) {
        source_error(p->source, p->start, "onCloseRequest requires a window");
      }
      if (!strcmp(key, "onFrame") && !strcmp(n->text, "window")) {
        source_error(p->source, p->start, "onFrame requires a rendered element");
      }
      if (!strcmp(key, "onChange") && strcmp(n->text, "select") &&
          !(frontend_jsx_text_control(n) && frontend_jsx_form_event(f->frontend))) {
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
      if (!strcmp(key, "onSubmit") && strcmp(n->text, "form")) {
        source_error(p->source, p->start, "onSubmit requires a form");
      }
      if (!strcmp(key, "onCancel") && strcmp(n->text, "dialog")) {
        source_error(p->source, p->start, "onCancel is supported on dialog controls");
      }
    }
    if (spreads) {
      push(&props, TEMP(f, BOOLEAN, 0));
      push(&props, string(f, key));
    } else {
      push(&props, frontend_name(f->frontend, key));
    }
    uint32_t value = !preserve && intrinsic && strcmp(key, "ref") &&
                             !frontend_jsx_event(p) && (p->flags & F_THUNK)
                         ? jsx_binding(f, p->a)
                         : expression(f, p->a);
    push(&props, value);
  }
  for (Node *c = n->a; c; c = c->next) {
    Node *item = c->kind == N_JSX_EXPR ? c->a : c;
    uint32_t value = (n->flags & F_THUNK)                 ? thunk(f, item)
                     : !preserve && c->kind == N_JSX_EXPR ? jsx_binding(f, item)
                                                          : expression(f, item);
    push(&children, value);
  }
  uint32_t kids = temporary(f, ZX_OP_ARRAY, children.data, children.count);
  free(children.data);
  if (fragment) {
    return kids;
  }
  uint32_t result;
  if (preserve) {
    /* Store components as values. The renderer owns child evaluation, keys,
     * lifetimes and event delivery, including JSX kept in an inactive branch. */
    uint32_t tag = intrinsic ? string(f, tag_name)
                   : n->b    ? member
                             : read_symbol(f, frontend_find(n->scope, n->text, 0), n);
    uint32_t object = temporary(f, object_op, props.data, props.count);
    result = TEMP(f, CALL, TEMP(f, BUILTIN, 4), tag, object, kids);
  } else if (!intrinsic) {
    Symbol *s = n->b ? NULL : frontend_find(n->scope, n->text, 0);
    if (!n->b && !s) {
      source_error(n->source, n->start, "unknown JSX component %s", n->text);
    }
    if (spreads && n->a) {
      push(&props, TEMP(f, BOOLEAN, 0));
      push(&props, string(f, "children"));
      push(&props, kids);
    } else if (!spreads) {
      push(&props, frontend_name(f->frontend, "children"));
      push(&props, kids);
    }
    uint32_t fn = n->b ? member : read_symbol(f, s, n);
    Type *type = n->b ? n->b->type : frontend_symbol_type(f->frontend, s);
    if (type->arity) {
      uint32_t object = temporary(f, object_op, props.data, props.count);
      result = TEMP(f, CALL, fn, object);
    } else {
      result = TEMP(f, CALL, fn);
    }
  } else {
    uint32_t fn = TEMP(f, BUILTIN, 4), tag = string(f, tag_name),
             object = temporary(f, object_op, props.data, props.count);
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

/* Large literal lookup tables otherwise consume a register and an unrolled
 * native assignment per element. The ZX string pool carries 16-bit units
 * directly. Construct a fresh, mutable array each time the expression runs. */
static uint32_t integer_array(Function *f, Node *items, size_t count) {
  uint16_t *units = resize(NULL, count, sizeof *units);
  size_t at = 0;
  for (Node *item = items; item; item = item->next) {
    units[at++] = (uint16_t)item->number;
  }
  uint32_t data = TEMP(f, STRING, frontend_units(f->frontend, units, count));
  free(units);
  uint32_t result = temporary(f, ZX_OP_ARRAY, NULL, 0);
  uint32_t index = number(f, 0), end = number(f, count), one = number(f, 1);
  uint32_t top = output(f)->length;
  uint32_t more = TEMP(f, BINARY, 8, index, end);
  uint32_t done = EMIT(f, BRANCH, more, 0);
  uint32_t value =
      TEMP(f, METHOD, data, frontend_name(f->frontend, "charCodeAt"), index);
  EMIT(f, SET, result, index, value);
  uint32_t next = TEMP(f, BINARY, 0, index, one);
  EMIT(f, MOVE, index, next);
  EMIT(f, JUMP, top);
  output(f)->code[done].args[1] = output(f)->length;
  return result;
}

static void numeric_operand(Function *f, uint32_t value, uint32_t *unit) {
  /* JavaScript variables and properties can change numeric kind between
   * updates. Dispatch on the value just read, including for postfix. */
  uint32_t kind = TEMP(f, CALL, TEMP(f, BUILTIN, 19), value);
  uint32_t bigint = TEMP(f, BINARY, 6, kind, string(f, "bigint"));
  uint32_t numeric = EMIT(f, BRANCH, bigint, 0);
  if (unit) {
    uint32_t big = TEMP(f, BUILTIN, ZX_BUILTIN_BIGINT);
    EMIT(f, MOVE, *unit, TEMP(f, CALL, big, *unit));
  }
  uint32_t ready = EMIT(f, JUMP, 0);
  output(f)->code[numeric].args[1] = output(f)->length;
  uint32_t convert = TEMP(f, BUILTIN, ZX_BUILTIN_NUMBER);
  EMIT(f, MOVE, value, TEMP(f, CALL, convert, value));
  output(f)->code[ready].args[0] = output(f)->length;
}

/* Select a precompiled parameter/body pair by argument count and string
 * values, then create a fresh closure and prototype on each call. */
static uint32_t compiled_constructor(Function *f, Node *ctor) {
  Function child;
  start(&child, f->frontend, f->module, f, ctor->text, ctor->start);
  child.locals = 2;
  ZxFunction *fn = output(&child);
  fn->arity = 2;
  fn->parameters = resize(NULL, 2, 1);
  fn->parameters[0] = TYPE_UNKNOWN;
  fn->parameters[1] = ZX_OBJECT;
  uint32_t target = TEMP(&child, LOCAL_GET, 0);
  uint32_t args = TEMP(&child, LOCAL_GET, 1);
  uint32_t length = TEMP(&child, GET, args, string(&child, "length"));
  for (Node *entry = ctor->items; entry; entry = entry->next) {
    size_t count = 0;
    for (Node *arg = entry->items; arg; arg = arg->next) {
      count++;
    }
    Words skip = {0};
    uint32_t same = TEMP(&child, BINARY, 6, length, number(&child, count));
    push(&skip, EMIT(&child, BRANCH, same, 0));
    size_t index = 0;
    for (Node *arg = entry->items; arg; arg = arg->next) {
      uint32_t actual = TEMP(&child, GET, args, number(&child, index++));
      same = TEMP(&child, BINARY, 6, actual, expression(&child, arg));
      push(&skip, EMIT(&child, BRANCH, same, 0));
    }
    /* A rejected constant body throws when the constructor is called. */
    uint32_t result = entry->a->kind == N_CALL ? expression(&child, entry->a)
                                               : closure(&child, entry->a, "anonymous");
    uint32_t direct = EMIT(&child, BRANCH, target, 0);
    uint32_t proto = TEMP(&child, GET, target, string(&child, "prototype"));
    uint32_t box = TEMP(&child, BUILTIN, ZX_BUILTIN_OBJECT);
    uint32_t object = TEMP(&child, BINARY, 6, proto, TEMP(&child, CALL, box, proto));
    uint32_t primitive = EMIT(&child, BRANCH, object, 0);
    uint32_t set = TEMP(&child, BUILTIN, ZX_BUILTIN_OBJECT_SET_PROTOTYPE);
    TEMP(&child, CALL, set, result, proto);
    output(&child)->code[primitive].args[1] = output(&child)->length;
    output(&child)->code[direct].args[1] = output(&child)->length;
    EMIT(&child, RETURN, result);
    for (size_t i = 0; i < skip.count; i++) {
      output(&child)->code[skip.data[i]].args[1] = output(&child)->length;
    }
    free(skip.data);
  }
  uint32_t error = TEMP(&child, BUILTIN, ZX_BUILTIN_EVAL_ERROR);
  EMIT(&child, THROW,
       TEMP(&child, CALL, error,
            string(&child, "Function source was not known at compile time")));
  finish(&child);
  uint32_t raw = close_child(f, &child, ctor);
  uint32_t wrap = TEMP(f, BUILTIN, ZX_BUILTIN_FUNCTION_WRAP);
  uint32_t constructor =
      TEMP(f, CALL, wrap, raw, number(f, 2), number(f, 1), number(f, 1));
  uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
  uint32_t proto = TEMP(f, CALL, get, string(f, ctor->text));
  uint32_t original = TEMP(f, GET, proto, string(f, "constructor"));
  if (!(ctor->flags & F_CONSTRUCT)) {
    /* These constructors inherit from Function, not Function.prototype. */
    uint32_t base = TEMP(f, CALL, get, string(f, "Function"));
    uint32_t parent = TEMP(f, GET, base, string(f, "constructor"));
    uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_SET_PROTOTYPE);
    TEMP(f, CALL, set, constructor, parent);
  }
  uint32_t desc = TEMP(f, OBJECT, frontend_name(f->frontend, "value"), proto,
                       frontend_name(f->frontend, "writable"), TEMP(f, BOOLEAN, 0));
  uint32_t define = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_DEFINE);
  TEMP(f, CALL, define, constructor, string(f, "prototype"), desc);
  return TEMP(f, ARRAY, original, constructor);
}

/* A standalone image has no host evaluator. An indirect eval value calls
 * the compiled script for its source argument, in the global environment.
 * Evaluating the callee normally preserves ordinary property replacement. */
static uint32_t indirect_eval(Function *f, Node *n, int isolated) {
  Function child;
  start(&child, f->frontend, f->module, f, "eval", n->start);
  child.locals = isolated ? 2 : 1;
  ZxFunction *fn = output(&child);
  fn->arity = child.locals;
  fn->parameters = resize(NULL, fn->arity, 1);
  memset(fn->parameters, TYPE_UNKNOWN, fn->arity);
  uint32_t source = TEMP(&child, LOCAL_GET, 0);
  for (Node *body = n->items; body; body = body->next) {
    uint32_t literal = TEMP(
        &child, STRING, frontend_string(f->frontend, body->text, body->text_length));
    uint32_t match = TEMP(&child, BINARY, binary_id("==="), source, literal);
    uint32_t next = EMIT(&child, BRANCH, match, 0);
    for (Symbol *s = body->a->scope->symbols; s; s = s->next) {
      if (s->lexical_ready) {
        EMIT(&child, GLOBAL_SET, s->module->index, s->lexical_ready,
             TEMP(&child, BOOLEAN, 1));
      }
    }
    uint32_t result;
    if (isolated) {
      uint32_t thunk = expression(&child, body->a);
      result = TEMP(&child, CALL, thunk, TEMP(&child, LOCAL_GET, 1));
    } else {
      result = expression(&child, body);
    }
    EMIT(&child, RETURN, result);
    output(&child)->code[next].args[1] = output(&child)->length;
  }
  uint32_t kind = TEMP(&child, CALL, TEMP(&child, BUILTIN, 19), source);
  uint32_t is_text =
      TEMP(&child, BINARY, binary_id("==="), kind, string(&child, "string"));
  uint32_t other = EMIT(&child, BRANCH, is_text, 0);
  uint32_t error = TEMP(&child, BUILTIN, ZX_BUILTIN_EVAL_ERROR);
  EMIT(&child, THROW,
       TEMP(&child, CALL, error,
            string(&child, "Script source was not known at compile time")));
  output(&child)->code[other].args[1] = output(&child)->length;
  EMIT(&child, RETURN, source);
  finish(&child);
  return close_child(f, &child, n);
}

static int replaceable_static_method(Node *member, int id) {
  if (member->kind != N_GET) {
    return 0;
  }
  return (id >= 0 && id != ZX_BUILTIN_PROTOTYPE &&
          frontend_builtin(member->a) == ZX_BUILTIN_OBJECT) ||
         id == ZX_BUILTIN_REVOCABLE ||
         (id >= ZX_BUILTIN_PROMISE_RESOLVE &&
          id <= ZX_BUILTIN_PROMISE_WITH_RESOLVERS) ||
         (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_TRY);
}

static uint32_t expression(Function *f, Node *n) {
  if (!n) {
    return undefined(f);
  }
  int built = frontend_builtin(n);
  /* Constructor values must match Promise.prototype.constructor in both
   * languages. Only direct typed construction uses the implicit-new builtin. */
  if (built == ZX_BUILTIN_PROMISE) {
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
    return TEMP(f, CALL, get, string(f, "PromiseConstructor"));
  }
  if (built == ZX_BUILTIN_PROXY) {
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
    return TEMP(f, CALL, get, string(f, "ProxyConstructor"));
  }
  if (replaceable_static_method(n, built) && frontend_javascript(f->module)) {
    return member_read(f, n, expression(f, n->a));
  }
  if (built == ZX_BUILTIN_DATE && frontend_javascript(f->module) &&
      !f->module->script) {
    /* A first-class Date must supply the real constructor and prototype
     * to bind and Reflect.construct. Direct calls retain the clock builtin. */
    uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
    uint32_t proto = TEMP(f, CALL, get, string(f, "Date"));
    return TEMP(f, GET, proto, string(f, "constructor"));
  }
  if (built == ZX_BUILTIN_WELL_KNOWN_SYMBOL) {
    uint32_t get = TEMP(f, BUILTIN, built), key = string(f, n->text);
    return TEMP(f, CALL, get, key);
  }
  if (built == ZX_BUILTIN_PROTOTYPE) {
    uint32_t get = TEMP(f, BUILTIN, built), key = string(f, n->a->text);
    return TEMP(f, CALL, get, key);
  }
  if (built == ZX_BUILTIN_COUNT || built == ZX_BUILTIN_VALUE_SERVICE_BINDING) {
    source_error(n->source, n->start, "call service directly with a literal name");
  }
  if (built == ZX_BUILTIN_NATIVE_BINDING) {
    source_error(n->source, n->start, "call native directly with a literal name");
  }
  if (built >= 0) {
    return TEMP(f, BUILTIN, built);
  }
  Node *deletion = n->kind == N_UNARY && !strcmp(n->text, "delete") ? n->a : NULL;
  deletion = frontend_reference(deletion);
  if (deletion && deletion->kind != N_GET && deletion->kind != N_INDEX) {
    if (deletion->kind == N_NAME) {
      return TEMP(f, BOOLEAN, !deletion->symbol);
    }
    /* Non-references still perform their evaluation, including any throw. */
    expression(f, deletion);
    return TEMP(f, BOOLEAN, 1);
  }
  if (deletion || ((n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL) &&
                   chain_optional(n))) {
    Chain chain = {.out = f->registers++, .deletion = deletion};
    uint32_t value = chain_expr(f, deletion ? deletion : n, &chain);
    EMIT(f, MOVE, chain.out, value);
    for (size_t i = 0; i < chain.jumps.count; i++) {
      output(f)->code[chain.jumps.data[i]].args[0] = output(f)->length;
    }
    free(chain.jumps.data);
    return chain.out;
  }
  switch (n->kind) {
  case N_UNDEFINED:
    return undefined(f);
  case N_NUMBER:
    return number(f, n->number);
  case N_REGEXP: {
    uint32_t fn = TEMP(f, BUILTIN, ZX_BUILTIN_REGEXP);
    uint32_t pattern =
        TEMP(f, STRING, frontend_string(f->frontend, n->text, n->text_length));
    uint32_t flags = expression(f, n->a);
    /* Literals create a fresh RegExp through the intrinsic constructor. */
    uint32_t values = TEMP(f, ARRAY, pattern, flags);
    uint32_t construct = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_CONSTRUCT);
    return TEMP(f, CALL, construct, fn, values);
  }
  case N_BIGINT: {
    uint32_t fn = TEMP(f, BUILTIN, ZX_BUILTIN_BIGINT);
    return TEMP(f, CALL, fn, string(f, n->text));
  }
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
    if (s && ((s->builtin == -2 &&
               (!strcmp(s->name, "Math") || !strcmp(s->name, "JSON") ||
                !strcmp(s->name, "Iterator") || !strcmp(s->name, "ShadowRealm"))) ||
              (s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "Reflect")))) {
      /* Shared named intrinsics also back constructor.prototype references. */
      uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
      return TEMP(f, CALL, get,
                  string(f, !strcmp(s->name, "Iterator")      ? "IteratorConstructor"
                            : !strcmp(s->name, "ShadowRealm") ? "ShadowRealmConstructor"
                                                              : s->name));
    }
    int view_op;
    if (s &&
        ((s->builtin == -2 &&
          (frontend_view_call(n, &view_op) || !strcmp(s->name, "Promise"))) ||
         (s->builtin == FRONTEND_WINDOW_CONSTRUCTOR && !strcmp(s->name, "Function") &&
          frontend_javascript(f->module) && !f->module->script))) {
      uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
      uint32_t proto = TEMP(f, CALL, get, string(f, s->name));
      uint32_t value = TEMP(f, GET, proto, string(f, "constructor"));
      return n->d ? constructor_value(f, n->d->symbol, value) : value;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Atomics")) {
      uint32_t ns = TEMP(f, BUILTIN, ZX_BUILTIN_ATOMICS);
      return TEMP(f, CALL, ns);
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Intl")) {
      uint32_t ns = TEMP(f, BUILTIN, ZX_BUILTIN_INTL);
      return TEMP(f, CALL, ns);
    }
    if (s && s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "eval") &&
        frontend_javascript(f->module) && !f->module->script) {
      return indirect_eval(f, n, 0);
    }
    if (s && s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "Temporal")) {
      uint32_t ns = TEMP(f, BUILTIN, ZX_BUILTIN_TEMPORAL);
      return TEMP(f, CALL, ns);
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "document")) {
      uint32_t document = TEMP(f, BUILTIN, ZX_BUILTIN_DOCUMENT);
      return TEMP(f, CALL, document);
    }
    if (s && (s->builtin == FRONTEND_WINDOW_MEMBER ||
              s->builtin == FRONTEND_WINDOW_CONSTRUCTOR)) {
      uint32_t document = TEMP(f, BUILTIN, ZX_BUILTIN_DOCUMENT);
      uint32_t active = TEMP(f, CALL, document);
      uint32_t window = TEMP(f, GET, active, string(f, "defaultView"));
      return TEMP(f, GET, window, string(f, s->name));
    }
    if (!s && frontend_javascript(f->module) && strcmp(n->text, "super")) {
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
      EMIT(f, THROW, TEMP(f, CALL, error, string(f, n->text)));
      return undefined(f);
    }
    uint32_t value = read_symbol(f, n->symbol, n);
    return n->d ? constructor_value(f, n->d->symbol, value) : value;
  }
  case N_FUNCTION:
    /* Anonymous ordinary functions have an empty name and a prototype.
     * Arrows and concise methods use the non-constructible lambda form. */
    return closure(f, n,
                   n->flags & F_CLASS       ? (n->text ? n->text : "")
                   : n->flags & F_CONSTRUCT ? ""
                                            : NULL);
  case N_ARRAY:
  case N_OBJECT: {
    if (n->kind == N_OBJECT && n->symbol && n->symbol->namespace_module) {
      SourceModule *target = n->symbol->namespace_module;
      uint32_t module = target->index, slot = target->namespace_slot;
      if (target->deferred) {
        uint32_t evaluate = TEMP(f, GLOBAL_GET, module, target->evaluator);
        uint32_t completion = TEMP(f, CALL, evaluate);
        if (frontend_javascript(target)) {
          TEMP(f, AWAIT, completion);
        }
      }
      uint32_t cached = TEMP(f, GLOBAL_GET, module, slot);
      uint32_t missing = TEMP(f, BINARY, 6, cached, undefined(f));
      uint32_t skip = EMIT(f, BRANCH, missing, 0);
      Node object = *n;
      object.symbol = NULL;
      uint32_t value = expression(f, &object);
      EMIT(f, GLOBAL_SET, module, slot, value);
      EMIT(f, MOVE, cached, value);
      output(f)->code[skip].args[1] = output(f)->length;
      return cached;
    }
    if (n->kind == N_OBJECT && n->b) {
      /* A literal __proto__: initializer only accepts objects and null.
       * Computed names and shorthand properties use ordinary definitions. */
      uint32_t object = expression(f, n->a), proto = expression(f, n->b);
      uint32_t kind = TEMP(f, CALL, TEMP(f, BUILTIN, 19), proto);
      uint32_t is_object = TEMP(f, BINARY, 6, kind, string(f, "object"));
      uint32_t is_function = TEMP(f, BINARY, 6, kind, string(f, "function"));
      uint32_t check_function = EMIT(f, BRANCH, is_object, 0);
      uint32_t accepted = EMIT(f, JUMP, 0);
      output(f)->code[check_function].args[1] = output(f)->length;
      uint32_t skip = EMIT(f, BRANCH, is_function, 0);
      output(f)->code[accepted].args[0] = output(f)->length;
      uint32_t set = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT_SET_PROTOTYPE);
      TEMP(f, CALL, set, object, proto);
      output(f)->code[skip].args[1] = output(f)->length;
      return object;
    }
    if (n->kind == N_ARRAY && n->b) {
      /* Each template site has one immutable value per module instance. */
      uint32_t module = f->module->index;
      uint32_t slot = f->frontend->runtime->program.modules[module].slots++;
      uint32_t cached = TEMP(f, GLOBAL_GET, module, slot);
      uint32_t missing = TEMP(f, BINARY, 6, cached, undefined(f));
      uint32_t skip = EMIT(f, BRANCH, missing, 0);
      uint32_t cooked = expression(f, n->a), raw = expression(f, n->b);
      uint32_t create = TEMP(f, BUILTIN, ZX_BUILTIN_TEMPLATE_OBJECT);
      uint32_t object = TEMP(f, CALL, create, cooked, raw);
      EMIT(f, GLOBAL_SET, module, slot, object);
      EMIT(f, MOVE, cached, object);
      output(f)->code[skip].args[1] = output(f)->length;
      return cached;
    }
    int spreads = 0, integers = n->kind == N_ARRAY;
    size_t count = 0;
    for (Node *item = n->items; item; item = item->next) {
      if ((item->flags & (F_SPREAD | F_OMITTED)) || (n->kind == N_OBJECT && item->b)) {
        spreads = 1;
      }
      if (item->kind != N_NUMBER || signbit(item->number) ||
          !(item->number <= UINT16_MAX) || item->number != (uint16_t)item->number) {
        integers = 0;
      }
      count++;
    }
    if (!spreads && integers && count >= 512) {
      return integer_array(f, n->items, count);
    }
    if (spreads && n->kind == N_ARRAY) {
      Words entries = {0};
      for (Node *item = n->items; item; item = item->next) {
        if (item->flags & F_SPREAD) {
          push(&entries, expression(f, item->a));
          push(&entries, TEMP(f, BOOLEAN, 1));
        } else {
          push(&entries, expression(f, item));
          push(&entries, item->flags & F_OMITTED ? undefined(f) : TEMP(f, BOOLEAN, 0));
        }
      }
      uint32_t result = temporary(f, ZX_OP_SPREAD_ARRAY, entries.data, entries.count);
      free(entries.data);
      return result;
    }
    if (spreads && n->kind == N_OBJECT) {
      Words entries = {0};
      for (Node *item = n->items; item; item = item->next) {
        if (item->flags & F_SPREAD) {
          push(&entries, TEMP(f, BOOLEAN, 1));
          // Null and undefined contribute no properties. Reuse the nullish
          // coalescing path so the spread expression is evaluated once.
          Node empty = {.kind = N_OBJECT, .source = item->source, .start = item->start};
          Node source = {.kind = N_BINARY,
                         .source = item->source,
                         .start = item->start,
                         .text = "??",
                         .a = item->a,
                         .b = &empty};
          push(&entries, expression(f, item->flags & F_OPTIONAL ? &source : item->a));
          push(&entries, undefined(f));
        } else {
          push(&entries, TEMP(f, BOOLEAN, 0));
          push(&entries, item->b ? expression(f, item->b) : string(f, item->text));
          push(&entries, named_value(f, item->a, item->b ? NULL : item->text));
        }
      }
      uint32_t result = temporary(f, ZX_OP_SPREAD_OBJECT, entries.data, entries.count);
      free(entries.data);
      return result;
    }
    Words args = {0};
    for (Node *item = n->items; item; item = item->next) {
      uint32_t value = n->kind == N_OBJECT ? named_value(f, item->a, item->text)
                                           : expression(f, item);
      if (n->kind == N_OBJECT) {
        uint32_t key = frontend_name(f->frontend, item->text);
        /* A later initializer replaces the value in the first key's slot.
         * Keep every initializer's side effects and the original key order. */
        size_t i = 0;
        while (i < args.count && args.data[i] != key) {
          i += 2;
        }
        if (i < args.count) {
          args.data[i + 1] = value;
          continue;
        }
        push(&args, key);
      }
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
    return member_read(f, n, expression(f, n->a));
  }
  case N_AWAIT: {
    uint32_t value = expression(f, n->a);
    return TEMP(f, AWAIT, value);
  }
  case N_CALL: {
    Node unwrapped = *n;
    unwrapped.a = frontend_reference(n->a);
    n = &unwrapped;
    int op;
    int js_construct = (n->flags & F_CONSTRUCT) && frontend_javascript(f->module);
    int view = frontend_view_call(n->a, &op);
    /* Ordinary calls must reach the constructor's [[Call]] entry, which
     * rejects a missing newTarget before converting the arguments. */
    if (view && (!js_construct || op == ZX_TA_NEW) &&
        (op != ZX_TA_NEW || !zx_buffer_or_data_view(view) ||
         (n->flags & F_CONSTRUCT))) {
      Words values = {0};
      push(&values, TEMP(f, BUILTIN, ZX_BUILTIN_NUMERIC_ARRAY));
      push(&values, number(f, view));
      push(&values, number(f, op));
      for (Node *a = n->items; a; a = a->next) {
        push(&values, expression(f, a));
      }
      uint32_t result = temporary(f, ZX_OP_CALL, values.data, values.count);
      free(values.data);
      return result;
    }
    int id = frontend_builtin(n->a);
    Symbol *callee_symbol =
        n->a->kind == N_NAME ? frontend_resolve(n->a->symbol) : NULL;
    if (callee_symbol && callee_symbol->builtin == FRONTEND_WINDOW_MEMBER &&
        !strcmp(callee_symbol->name, "import")) {
      Node *specifier = n->items;
      if (!specifier || (specifier->next && specifier->next->next)) {
        source_error(n->source, n->start,
                     "import() requires a specifier and optional options");
      }
      uint32_t load = TEMP(f, BUILTIN, ZX_BUILTIN_DYNAMIC_IMPORT);
      /* The linker can renumber modules when it removes dead dependencies. */
      uint32_t referrer =
          f->module->script || !frontend_javascript(f->module)
              ? number(f, f->module->index)
              : TEMP(f, STRING,
                     f->frontend->runtime->program.modules[f->module->index].id);
      uint32_t path = expression(f, specifier);
      uint32_t options =
          specifier->next ? expression(f, specifier->next) : undefined(f);
      return TEMP(f, CALL, load, referrer, path, options);
    }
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
    if (replaceable_static_method(n->a, id) && frontend_javascript(f->module) &&
        !(n->flags & F_CONSTRUCT)) {
      return call_member(f, n, expression(f, n->a->a), NULL);
    }
    int method = id < 0 && n->a->kind == N_GET && builtin_method(f, n);
    if (id < 0 && !method && !(n->flags & F_CONSTRUCT) &&
        (n->a->kind == N_GET || n->a->kind == N_INDEX) && needs_receiver(f, n)) {
      return call_member(f, n, expression(f, n->a->a), NULL);
    }
    /* JavaScript new must check the evaluated target, including known builtins.
     * Date uses the runtime clock. DOMParser uses a host factory. */
    int construct_builtin =
        js_construct && id >= 0 && id != ZX_BUILTIN_DATE && id != ZX_BUILTIN_DOM_PARSER;
    /* Temporal constructors require [[Construct]] in typed code too, even
     * when the constructor is reached through a local alias. */
    Type *ctor = (n->flags & F_CONSTRUCT) && id < 0
                     ? frontend_infer(f->frontend, n->scope, n->a)
                     : NULL;
    if ((n->flags & F_CONSTRUCT) &&
        (construct_builtin ||
         (ctor && ctor->constructor && ctor->library_name &&
          !strncmp(ctor->library_name, "Temporal.", 9)) ||
         id == ZX_BUILTIN_REGEXP || id == ZX_BUILTIN_PROXY ||
         (id >= ZX_BUILTIN_ENCODE_URI && id <= ZX_BUILTIN_DECODE_COMPONENT) ||
         (id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_FINALIZATION_REGISTRY) ||
         id == ZX_BUILTIN_DISPOSABLE_STACK || id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK ||
         (id < 0 &&
          ((callee_symbol && callee_symbol->builtin == FRONTEND_WINDOW_CONSTRUCTOR) ||
           (js_construct && !typed_import(n->a) &&
            (!f->module->script || !ctor->constructor)))))) {
      /* Read a replaceable static method before the argument list. A getter
       * or replacement constructor must be observed exactly once. */
      uint32_t target =
          construct_builtin && n->a->kind == N_GET && id != ZX_BUILTIN_PROTOTYPE
              ? member_read(f, n->a, expression(f, n->a->a))
              : expression(f, n->a);
      Node list = {.kind = N_ARRAY,
                   .items = n->items,
                   .source = n->source,
                   .start = n->start,
                   .scope = n->scope};
      uint32_t values = expression(f, &list);
      uint32_t construct = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_CONSTRUCT);
      uint32_t instance = TEMP(f, CALL, construct, target, values);
      if (callee_symbol && callee_symbol->builtin == -2 &&
          !strcmp(callee_symbol->name, "ShadowRealm") && n->a->items) {
        /* Keep the script table private, separate from user arguments and
         * ordinary instance properties, even with a spread argument. */
        uint32_t link = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
        uint32_t scripts = indirect_eval(f, n->a, 1);
        return TEMP(f, CALL, link, string(f, "ShadowRealm"), instance, scripts);
      }
      return instance;
    }
    int spreads = 0;
    for (Node *a = n->items; a; a = a->next) {
      if (a->flags & F_SPREAD) {
        spreads = 1;
      }
    }
    if (spreads) {
      if (id >= 0 && id != 10 && id != 11 && id != ZX_BUILTIN_HYPOT) {
        source_error(n->source, n->start,
                     "spread arguments are unsupported for builtin calls");
      }
      uint32_t callee = expression(f, method ? n->a->a : n->a);
      Words pairs = {0};
      for (Node *a = n->items; a; a = a->next) {
        if (a->flags & F_SPREAD) {
          push(&pairs, expression(f, a->a));
          push(&pairs, TEMP(f, BOOLEAN, 1));
        } else {
          push(&pairs, expression(f, a));
          push(&pairs, TEMP(f, BOOLEAN, 0));
        }
      }
      uint32_t result;
      if (method) {
        Words all = {0};
        push(&all, callee);
        push(&all, frontend_name(f->frontend, n->a->text));
        for (size_t i = 0; i < pairs.count; i++) {
          push(&all, pairs.data[i]);
        }
        result = temporary(f, ZX_OP_METHOD_SPREAD, all.data, all.count);
        free(all.data);
      } else {
        Words all = {0};
        push(&all, callee);
        for (size_t i = 0; i < pairs.count; i++) {
          push(&all, pairs.data[i]);
        }
        result = temporary(f, ZX_OP_CALL_SPREAD, all.data, all.count);
        free(all.data);
      }
      free(pairs.data);
      return result;
    }
    uint32_t callee;
    if (id == ZX_BUILTIN_DATE) {
      callee =
          TEMP(f, BUILTIN,
               (n->flags & F_CONSTRUCT) ? ZX_BUILTIN_DATE : ZX_BUILTIN_DATE_STRING);
    } else if (id == ZX_BUILTIN_PROMISE && !frontend_javascript(f->module)) {
      callee = TEMP(f, BUILTIN, ZX_BUILTIN_PROMISE);
    } else {
      callee = expression(f, method ? n->a->a : n->a);
    }
    /* A plain identifier calling a capture-free function declaration that no
       write in the module can rebind calls the emitted function by id. */
    uint32_t direct =
        direct_callee(f, callee_symbol, method, spreads, n->flags & F_OPTIONAL);
    push(&args, direct ? direct : callee);
    if (method) {
      push(&args, frontend_name(f->frontend, n->a->text));
    }
    for (Node *a = n->items; a; a = a->next) {
      uint32_t value = expression(f, a);
      push(&args, value);
    }
    Type *fn = NULL;
    if (id < 0 && !method &&
        !(n->a->kind == N_GET && n->a->a->type && n->a->a->type->name &&
          (!strcmp(n->a->a->type->name, "Date") ||
           !strcmp(n->a->a->type->name, "ArrayIterator")))) {
      fn = frontend_infer(f->frontend, n->scope, n->a);
      size_t fixed = fn->takes_arguments ? 0 : fn->arity - (fn->rest ? 1 : 0);
      for (size_t i = args.count - 1; i < fixed; i++) {
        push(&args, undefined(f));
      }
      /* A direct call must match the declared signature exactly; a site the
         linked graph cannot prove stays a dynamic call. */
      if (direct && !direct_arguments(f, fn, &args, direct)) {
        args.data[0] = callee;
        direct = 0;
      }
    } else if (direct) {
      args.data[0] = callee;
      direct = 0;
    }
    int guard =
        !method ? python_guard(f->module, callee_symbol, n->items, args.count) : -1;
    if (guard >= 0) {
      push(&args, 0);
      memmove(args.data + 1, args.data, (args.count - 1) * sizeof *args.data);
      args.data[0] = guard;
    }
    uint32_t result = temporary(f,
                                direct       ? ZX_OP_DIRECT
                                : guard >= 0 ? ZX_OP_GUARDED
                                : method     ? ZX_OP_METHOD
                                             : ZX_OP_CALL,
                                args.data, args.count);
    free(args.data);
    if ((n->flags & F_CONSTRUCT) &&
        (id == ZX_BUILTIN_BOOLEAN || id == ZX_BUILTIN_NUMBER || id == 2)) {
      uint32_t box = TEMP(f, BUILTIN, ZX_BUILTIN_OBJECT);
      return TEMP(f, CALL, box, result);
    }
    return result;
  }
  case N_BINARY: {
    const char *op = n->text;
    if (n->flags & F_TEMPLATE) {
      /* Template substitutions use ToString, whereas + first requests the
       * default primitive hint. The prefix is always a primitive string. */
      uint32_t prefix = expression(f, n->a);
      uint32_t value = expression(f, n->b);
      return TEMP(f, METHOD, prefix, frontend_name(f->frontend, "concat"), value);
    }
    if (!strcmp(op, ",")) {
      expression(f, n->a);
      return expression(f, n->b);
    }
    if (!strcmp(op, "instanceof")) {
      /* Host constructors provide an identity check for their native receivers. */
      uint32_t value = expression(f, n->a);
      int id = frontend_builtin(n->b);
      Symbol *owner = n->b->kind == N_NAME ? frontend_resolve(n->b->symbol) : NULL;
      int disposable =
          id == ZX_BUILTIN_DISPOSABLE_STACK || id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK;
      if (owner && owner->builtin == -2 && !strcmp(owner->name, "Iterator")) {
        uint32_t check = TEMP(f, BUILTIN, ZX_BUILTIN_IS_ITERATOR);
        return TEMP(f, CALL, check, value);
      }
      if (id == ZX_BUILTIN_BOOLEAN || id == ZX_BUILTIN_NUMBER || id == 2) {
        uint32_t check = TEMP(f, BUILTIN, ZX_BUILTIN_BOXED_IS);
        return TEMP(f, CALL, check, value, number(f, id));
      }
      if (ZX_ERROR_CONSTRUCTOR(id)) {
        uint32_t check = TEMP(f, BUILTIN, ZX_BUILTIN_IS_ERROR),
                 target = TEMP(f, BUILTIN, id);
        return TEMP(f, CALL, check, value, target);
      }
      /* JavaScript subclasses need the full prototype chain via @@hasInstance. */
      if (!frontend_javascript(f->module) &&
          ((id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_FINALIZATION_REGISTRY) ||
           id == ZX_BUILTIN_ARRAY || id == ZX_BUILTIN_DATE || id == ZX_BUILTIN_REGEXP ||
           disposable || id == ZX_BUILTIN_PROMISE)) {
        uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_GET_PROTOTYPE_OF);
        uint32_t expected = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
        uint32_t proto = TEMP(f, CALL, get, value);
        uint32_t target = TEMP(f, CALL, expected, string(f, n->b->text));
        return TEMP(f, BINARY, 6, proto, target);
      }
      uint32_t constructor = expression(f, n->b);
      int view_op;
      if (frontend_javascript(f->module) || frontend_has_instance_method(n->b->type) ||
          (owner && frontend_view_call(n->b, &view_op))) {
        /* InstanceofOperator invokes the actual symbol method with the
         * right operand as this, then coerces its result to boolean. */
        uint32_t symbol = TEMP(f, BUILTIN, ZX_BUILTIN_WELL_KNOWN_SYMBOL);
        uint32_t key = TEMP(f, CALL, symbol, string(f, "hasInstance"));
        uint32_t test = TEMP(f, GET, constructor, key);
        uint32_t missing = TEMP(f, BINARY, binary_id("=="), test, TEMP(f, NULL));
        uint32_t present = EMIT(f, BRANCH, missing, 0);
        uint32_t kind = TEMP(f, CALL, TEMP(f, BUILTIN, 19), constructor);
        uint32_t callable =
            TEMP(f, BINARY, binary_id("==="), kind, string(f, "function"));
        uint32_t invalid = TEMP(f, UNARY, 0, callable);
        uint32_t valid = EMIT(f, BRANCH, invalid, 0);
        uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
        EMIT(f, THROW,
             TEMP(f, CALL, error,
                  string(f, "Right operand of instanceof is not callable")));
        output(f)->code[valid].args[1] = output(f)->length;
        uint32_t intrinsic = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
        uint32_t proto = TEMP(f, CALL, intrinsic, string(f, "Function"));
        EMIT(f, MOVE, test, TEMP(f, GET, proto, key));
        output(f)->code[present].args[1] = output(f)->length;
        uint32_t apply = TEMP(f, BUILTIN, ZX_BUILTIN_REFLECT_APPLY);
        uint32_t arguments = TEMP(f, ARRAY, value);
        uint32_t result = TEMP(f, CALL, apply, test, constructor, arguments);
        return TEMP(f, UNARY, 0, TEMP(f, UNARY, 0, result));
      }
      uint32_t check = TEMP(f, GET, constructor, string(f, "@@hasInstance"));
      return TEMP(f, CALL, check, value);
    }
    size_t length = strlen(op);
    int assignment = parse_assignment_operator(op);
    if (assignment && (n->a->kind == N_ARRAY || n->a->kind == N_OBJECT)) {
      uint32_t value = expression(f, n->b);
      bind_pattern(f, n->a, value,
                   frontend_javascript(f->module) ? BIND_ASSIGN : BIND_EXISTING);
      return value;
    }
    if (!strncmp(op, "&&", 2) || !strncmp(op, "||", 2) || !strncmp(op, "??", 2)) {
      Reference ref = {0};
      if (assignment) {
        ref = reference(f, n->a);
      }
      uint32_t left = assignment ? read_reference(f, &ref) : expression(f, n->a),
               out = TEMP(f, MOVE, left), test = left;
      if (op[0] == '|') {
        test = TEMP(f, UNARY, 0, left);
      }
      if (op[0] == '?') {
        uint32_t null = TEMP(f, NULL), absent = undefined(f),
                 a = TEMP(f, BINARY, 6, left, null),
                 b = TEMP(f, BINARY, 6, left, absent);
        test = TEMP(f, MOVE, a);
        uint32_t skip = EMIT(f, BRANCH, a, 0), done = EMIT(f, JUMP, 0);
        output(f)->code[skip].args[1] = output(f)->length;
        EMIT(f, MOVE, test, b);
        output(f)->code[done].args[0] = output(f)->length;
      }
      uint32_t skip = EMIT(f, BRANCH, test, 0);
      uint32_t right = assignment && ref.symbol
                           ? named_value(f, n->b, binding_name(ref.node))
                           : expression(f, n->b);
      if (assignment) {
        write_reference(f, ref, right);
      }
      EMIT(f, MOVE, out, right);
      output(f)->code[skip].args[1] = output(f)->length;
      return out;
    }
    if (assignment) {
      Reference ref = reference(f, n->a);
      uint32_t left = strcmp(op, "=") ? read_reference(f, &ref) : 0,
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
    int id = binary_id(op);
    if (id < 0) {
      source_error(n->source, n->start,
                   "unsupported operator %s; use strict equality and explicit "
                   "numeric operations",
                   op);
    }
    uint32_t a = expression(f, n->a), b = expression(f, n->b);
    if (!strcmp(op, "in")) {
      return property_read(f, b, a, 1);
    }
    return TEMP(f, BINARY, id, a, b);
  }
  case N_UNARY:
  case N_POSTFIX: {
    if (n->kind == N_UNARY && n->a->kind == N_NUMBER &&
        (!strcmp(n->text, "-") || !strcmp(n->text, "+"))) {
      return number(f, n->text[0] == '-' ? -n->a->number : n->a->number);
    }
    if (!strcmp(n->text, "++") || !strcmp(n->text, "--")) {
      Reference ref = reference(f, n->a);
      uint32_t before = read_reference(f, &ref), one = number(f, 1);
      if (frontend_javascript(f->module)) {
        numeric_operand(f, before, &one);
      } else if (n->a->type && n->a->type->kind == TYPE_BIGINT) {
        uint32_t fn = TEMP(f, BUILTIN, ZX_BUILTIN_BIGINT);
        one = TEMP(f, CALL, fn, one);
      }
      uint32_t next = TEMP(f, BINARY, !strcmp(n->text, "++") ? 0 : 1, before, one);
      write_reference(f, ref, next);
      return n->kind == N_POSTFIX ? before : next;
    }
    if (!strcmp(n->text, "typeof") && n->a->kind == N_NAME &&
        frontend_javascript(f->module)) {
      Symbol *s = n->a->symbol;
      if (!s) {
        return string(f, "undefined");
      }
      /* Before execution a script's global names are still unresolvable. */
      if (s->lexical_ready && s->scope == f->module->scope->parent) {
        uint32_t value = TEMP(f, GLOBAL_GET, s->module->index, s->slot);
        return TEMP(f, CALL, TEMP(f, BUILTIN, 19), value);
      }
    }
    uint32_t value = expression(f, n->a);
    if (!strcmp(n->text, "[[PrivateBrandReceiver]]")) {
      require_object_coercible(f, value);
      uint32_t tag = TEMP(f, CALL, TEMP(f, BUILTIN, 19), value);
      uint32_t object = TEMP(f, BINARY, binary_id("==="), tag, string(f, "object"));
      uint32_t function = TEMP(f, BINARY, binary_id("==="), tag, string(f, "function"));
      uint32_t valid = TEMP(f, BINARY, binary_id("|"), object, function);
      uint32_t invalid = EMIT(f, BRANCH, valid, 0);
      uint32_t done = EMIT(f, JUMP, 0);
      output(f)->code[invalid].args[1] = output(f)->length;
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
      EMIT(f, THROW,
           TEMP(f, CALL, error, string(f, "Private brand receiver must be an object")));
      output(f)->code[done].args[0] = output(f)->length;
      return value;
    }
    if (!strcmp(n->text, "[[GeneratorExecutingError]]")) {
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_TYPE_ERROR);
      return TEMP(f, CALL, error, string(f, "Generator is already executing"));
    }
    if (!strcmp(n->text, "[[DerivedThis]]")) {
      uint32_t missing = TEMP(f, BINARY, 6, value, undefined(f));
      uint32_t ready = EMIT(f, BRANCH, missing, 0);
      uint32_t error = TEMP(f, BUILTIN, ZX_BUILTIN_REFERENCE_ERROR);
      EMIT(f, THROW, TEMP(f, CALL, error, string(f, "Must call super before this")));
      output(f)->code[ready].args[1] = output(f)->length;
      return value;
    }
    if (!strcmp(n->text, "[[PatternIterator]]")) {
      return pattern_iterator(f, value);
    }
    if (!strcmp(n->text, "[[PatternStep]]")) {
      return pattern_step(f, value, n->flags & F_REST, n->flags & F_OMITTED);
    }
    if (!strcmp(n->text, "[[PatternClose]]")) {
      pattern_close(f, value);
      return undefined(f);
    }
    if (!strcmp(n->text, "[[PatternObjectRest]]")) {
      Words keys = {0};
      for (Node *key = n->items; key; key = key->next) {
        push(&keys, key->c ? expression(f, key->c) : 0);
      }
      uint32_t rest = object_rest(f, n, value, keys.data);
      free(keys.data);
      return rest;
    }
    if (!strcmp(n->text, "[[RequireObjectCoercible]]")) {
      require_object_coercible(f, value);
      return value;
    }
    if (!strcmp(n->text, "[[ToPropertyKey]]")) {
      return property_key(f, value);
    }
    int heritage = !strcmp(n->text, "[[ClassHeritage]]");
    if (heritage || !strcmp(n->text, "[[ClassPrototype]]")) {
      uint32_t get = TEMP(f, BUILTIN, ZX_BUILTIN_PROTOTYPE);
      uint32_t prototype = TEMP(f, CALL, get, string(f, "ClassPrototype"), value);
      return heritage ? TEMP(f, ARRAY, value, prototype) : prototype;
    }
    if (!strcmp(n->text, "void")) {
      return undefined(f);
    }
    if (!strcmp(n->text, "typeof")) {
      uint32_t fn = TEMP(f, BUILTIN, 19);
      return TEMP(f, CALL, fn, value);
    }
    if (!strcmp(n->text, "+") || !strcmp(n->text, "-") || !strcmp(n->text, "~")) {
      Type *operand = n->a->type;
      if (!frontend_javascript(f->module) && operand && operand->kind != TYPE_BIGINT &&
          frontend_kind(operand) != ZX_NUMBER) {
        uint32_t convert = TEMP(f, BUILTIN, ZX_BUILTIN_NUMBER);
        value = TEMP(f, CALL, convert, value);
      }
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
    Location *binding = local_binding(f, n->symbol);
    uint32_t value = renew ? TEMP(f, LOCAL_GET, binding->slot) : undefined(f);
    EMIT(f, LOCAL_NEW, binding->slot, value);
    if (!renew && frontend_javascript(f->module) && n->text[0] != '#' &&
        strncmp(n->text, "[[", 2)) {
      binding->pending = 1;
      /* Re-entered blocks need a fresh flag before creating any closures.
       * Elsewhere a fresh frame already provides an undefined local. */
      if (f->loop) {
        Symbol *flag = lexical_flag(f, binding->symbol, 0);
        if (flag) {
          EMIT(f, LOCAL_NEW, local(f, flag), value);
        }
      }
    }
  } else {
    for (Node *b = n->items; b; b = b->next) {
      if (b->kind != N_EMPTY) {
        allocate_pattern(f, b->a, renew);
      }
    }
  }
}

static void block_declarations(Function *f, Node *node, int global) {
  if (!global) {
    for (Node *n = node->items; n; n = n->next) {
      if (n->kind == N_FUNCTION && !n->symbol->module && n->symbol->declaration == n) {
        uint32_t slot = local(f, n->symbol), value = undefined(f);
        EMIT(f, LOCAL_NEW, slot, value);
      }
      if (n->kind == N_VARIABLES && !(n->flags & F_VAR)) {
        for (Node *b = n->items; b; b = b->next) {
          allocate_pattern(f, b->a, 0);
        }
      }
    }
  }
  for (Node *n = node->items; n; n = n->next) {
    if (n->kind == N_FUNCTION && n->symbol->declaration == n) {
      uint32_t value = closure(f, n, n->text ? n->text : "<default>");
      write_symbol(f, n->symbol, value, n);
    }
  }
}

static void statement_list(Function *f, Node *first, int global) {
  for (Node *n = first; n; n = n->next) {
    if (n->kind != N_FUNCTION) {
      statement(f, n, global);
    }
  }
}

static void block_statements(Function *f, Node *node, int global) {
  if (global && node->d && frontend_javascript(f->module)) {
    /* Run module-level using cleanup after all module statements, without
     * introducing a local scope around exported bindings. */
    statement(f, node->items, 1);
    Node guard = *node->d;
    guard.a = node;
    statement(f, &guard, 1);
    return;
  }
  statement_list(f, node->items, global);
}

static void block(Function *f, Node *node, int global) {
  block_declarations(f, node, global);
  block_statements(f, node, global);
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
  /* An embedded HTML stylesheet has a literal body in place of a path. */
  if (n->b) {
    uint32_t value = expression(f, n->b);
    uint32_t fn = TEMP(f, BUILTIN, 14);
    TEMP(f, CALL, fn, value);
    return;
  }
  if (!n->a) {
    return;
  }
  const char *file = n->a->text, *extension = strrchr(file, '.');
  int text = (n->flags & F_IMPORT_TEXT) || (extension && !strcmp(extension, ".txt"));
  int css = !text && extension && !strcmp(extension, ".css");
  const char *mime = text ? NULL : binary_resource_mime(file);
  int resource = mime != NULL;
  if (!text && !css && !resource) {
    return;
  }
  SourceAsset *asset = f->frontend->assets;
  for (; asset; asset = asset->next) {
    if (asset->stylesheet == css && !strcmp(asset->path, file)) {
      break;
    }
  }
  if (asset) {
    if (!css) {
      uint32_t value =
          resource ? TEMP(f, RESOURCE, asset->index) : TEMP(f, STRING, asset->index);
      if (n->flags & F_IMPORT_URL) {
        value = TEMP(f, GET, value, string(f, "url"));
      }
      write_symbol(f, n->items->a->symbol, value, n);
    }
    return;
  }
  asset = source_alloc(&f->frontend->arena, sizeof *asset);
  asset->path = file;
  asset->stylesheet = css;
  asset->next = f->frontend->assets;
  f->frontend->assets = asset;
  FILE *in = frontend_open(f->frontend, file);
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
    p->resources[index] =
        (ZxResource){.mime = strdup(mime), .bytes = bytes, .length = size};
    asset->index = index;
    value = TEMP(f, RESOURCE, index);
    if (n->flags & F_IMPORT_URL) {
      value = TEMP(f, GET, value, string(f, "url"));
    }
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

static uint32_t iterator_step(Function *f, Node *n, uint32_t iterator,
                              uint32_t method) {
  /* The compiler's generator closures have an explicit optional resume slot. */
  Type *source = n->b->type;
  if (!frontend_javascript(f->module) && source && source->name &&
      (!strcmp(source->name, "Generator") || !strcmp(source->name, "AsyncGenerator"))) {
    uint32_t record = TEMP(f, CALL, method, undefined(f));
    return n->flags & F_ASYNC ? TEMP(f, AWAIT, record) : record;
  }
  return iterator_call(f, iterator, method, n->flags & F_ASYNC);
}

/* Keep IteratorStep outside the close region. Once value was retrieved,
 * a failure in binding or in the loop body must also run IteratorClose.
 * One protected loop, rather than a closure per iteration, keeps continue
 * and normal exhaustion on the direct branch path. */
static uint32_t iterator_loop(Function *f, Node *n, Symbol *iter, Symbol *active,
                              Symbol *sync) {
  Function child;
  start(&child, f->frontend, f->module, f, "<for of>", n->start);
  child.tries = f->tries + 1;
  Loop loop = {.parent = f->loop, .label = n->text, .tries = child.tries};
  child.loop = &loop;
  uint32_t iterator = read_symbol(&child, iter, n);
  uint32_t next = TEMP(&child, GET, iterator, string(&child, "next"));
  uint32_t step = output(&child)->length;
  write_symbol(&child, active, TEMP(&child, BOOLEAN, 0), n);
  /* Keep the original next method and close region. A successful pull has
     consumed exactly one item. On a miss only IteratorStep may advance. */
  uint32_t pull = 0, ready = 0;
  if (!(n->flags & F_ASYNC)) {
    pull = TEMP(&child, GUARDED, ZX_GUARD_ITER_VALUE, next, iterator);
    uint32_t missing = TEMP(&child, BINARY, binary_id("==="), pull, undefined(&child));
    ready = EMIT(&child, BRANCH, missing, 0);
  }
  uint32_t record = iterator_step(&child, n, iterator, next);
  uint32_t done = TEMP(&child, GET, record, string(&child, "done"));
  uint32_t more = TEMP(&child, UNARY, 0, done);
  uint32_t exhausted = EMIT(&child, BRANCH, more, 0);
  uint32_t item = TEMP(&child, GET, record, string(&child, "value"));
  if (ready) {
    EMIT(&child, MOVE, pull, item);
    output(&child)->code[ready].args[1] = output(&child)->length;
    item = pull;
  }
  if (sync) {
    uint32_t skip = EMIT(&child, BRANCH, read_symbol(&child, sync, n), 0);
    EMIT(&child, MOVE, item, TEMP(&child, AWAIT, item));
    output(&child)->code[skip].args[1] = output(&child)->length;
  }
  write_symbol(&child, active, TEMP(&child, BOOLEAN, 1), n);
  Node *pattern = n->a->items->a;
  if (!(n->a->flags & F_VAR)) {
    allocate_pattern(&child, pattern, 0);
  }
  bind_pattern(&child, pattern, item,
               (n->a->flags & F_VAR) ? BIND_EXISTING : BIND_LOCAL);
  statement(&child, n->d, 0);
  EMIT(&child, JUMP, step);
  output(&child)->code[exhausted].args[1] = output(&child)->length;
  patch_loop(&child, &loop, step);
  finish(&child);
  return close_child(f, &child, n);
}

static uint32_t iterator_close(Function *f, Node *n, Symbol *iter) {
  Function child;
  start(&child, f->frontend, f->module, f, "<iterator close>", n->start);
  uint32_t iterator = read_symbol(&child, iter, n);
  uint32_t close = TEMP(&child, GET, iterator, string(&child, "return"));
  uint32_t present = TEMP(&child, BINARY, binary_id("!="), close, TEMP(&child, NULL));
  uint32_t skip = EMIT(&child, BRANCH, present, 0);
  iterator_step(&child, n, iterator, close);
  output(&child)->code[skip].args[1] = output(&child)->length;
  finish(&child);
  return close_child(f, &child, n);
}

static void for_of_iterator(Function *f, Node *n, uint32_t iterator, Symbol *sync) {
  Symbol *iter = source_alloc(&f->frontend->arena, sizeof *iter);
  Symbol *active = source_alloc(&f->frontend->arena, sizeof *active);
  EMIT(f, LOCAL_NEW, local(f, iter), iterator);
  EMIT(f, LOCAL_NEW, local(f, active), TEMP(f, BOOLEAN, 0));
  uint32_t body = iterator_loop(f, n, iter, active, sync);
  uint32_t catcher = pending_exception(f, n);
  uint32_t result = TEMP(f, TRY, body, catcher, undefined(f));
  uint32_t tag = TEMP(f, GET, result, number(f, 0));
  uint32_t value = TEMP(f, GET, result, number(f, 1));
  uint32_t skip = EMIT(f, BRANCH, read_symbol(f, active, n), 0);
  uint32_t close = iterator_close(f, n, iter);
  /* Preserve the original throw if return or its getter throws too. For
   * other completions any close error supersedes the pending transfer. */
  uint32_t throwing = TEMP(f, BINARY, binary_id("==="), tag, number(f, 1));
  uint32_t normal = EMIT(f, BRANCH, throwing, 0);
  TEMP(f, TRY, close, catcher, undefined(f));
  EMIT(f, THROW, value);
  output(f)->code[normal].args[1] = output(f)->length;
  TEMP(f, CALL, close);
  output(f)->code[skip].args[1] = output(f)->length;
  try_dispatch(f, tag, value);
}

static void statement(Function *f, Node *n, int global) {
  if (!n) {
    return;
  }
  switch (n->kind) {
  case N_BLOCK:
    if (n->text) {
      Loop label = {.parent = f->loop,
                    .label = n->text,
                    .tries = f->tries,
                    .is_switch = 1,
                    .label_only = 1};
      f->loop = &label;
      block(f, n, 0);
      patch_loop(f, &label, 0);
    } else {
      block(f, n, 0);
    }
    return;
  case N_VARIABLES:
    if (n->flags & F_AMBIENT) {
      return;
    }
    for (Node *b = n->items; b; b = b->next) {
      if ((n->flags & F_VAR) && !b->b) {
        continue;
      }
      uint32_t value = named_value(f, b->b, binding_name(b->a));
      BindMode mode = global || (n->flags & F_VAR) ? BIND_EXISTING : BIND_LOCAL;
      if (global && (f->module->script || f->module->cycle) && !(n->flags & F_VAR)) {
        mode = BIND_LEXICAL;
      }
      bind_pattern(f, b->a, value, mode);
    }
    return;
  case N_EXPR: {
    uint32_t value = expression(f, n->a);
    if (n->flags & F_GENERATOR) {
      iterator_object(f, value);
    }
    if (n->flags & F_PRIVATE_RECEIVER) {
      uint32_t ensure = TEMP(f, BUILTIN, ZX_BUILTIN_PRIVATE_RECEIVER);
      TEMP(f, CALL, ensure, value);
    }
    return;
  }
  case N_RETURN: {
    uint32_t value = expression(f, n->a);
    if (f->generator) {
      value = generator_instance(f, n, value);
    }
    if (f->tries > 0) {
      if (f->finishing) {
        source_error(n->source, n->start, "return inside finally is unsupported");
      }
      value = protocol(f, 2, value);
    }
    EMIT(f, RETURN, value);
    return;
  }
  case N_THROW: {
    uint32_t value = expression(f, n->a);
    EMIT(f, THROW, value);
    return;
  }
  case N_TRY: {
    uint32_t result;
    if (n->d && frontend_javascript(f->module)) {
      /* The ZX finisher callback discards its result. Run finally in the
       * enclosing function instead, after protecting both try and catch. */
      Node inner = *n;
      inner.d = inner.next = NULL;
      Node protected = {
          .kind = N_BLOCK, .source = n->source, .start = n->start, .items = &inner};
      uint32_t body = try_thunk(f, n->c ? &protected : n->a, "<try>", NULL, 0);
      uint32_t catcher = pending_exception(f, n);
      result = TEMP(f, TRY, body, catcher, undefined(f));
      block(f, n->d, 0);
    } else {
      uint32_t body = try_thunk(f, n->a, "<try>", NULL, 0),
               catcher = n->c ? try_thunk(f, n->c, "<catch>", n->b, 0) : undefined(f),
               finisher =
                   n->d ? try_thunk(f, n->d, "<finally>", NULL, 1) : undefined(f);
      result = TEMP(f, TRY, body, catcher, finisher);
    }
    uint32_t tag = TEMP(f, GET, result, number(f, 0)),
             value = TEMP(f, GET, result, number(f, 1));
    try_dispatch(f, tag, value);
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
  case N_SWITCH: {
    uint32_t subject = expression(f, n->a);
    Loop scope = {
        .parent = f->loop, .label = n->text, .tries = f->tries, .is_switch = 1};
    f->loop = &scope;
    block_declarations(f, n->b, 0);
    /* Evaluate tests only until the first match, even if default appears
     * earlier. Emit bodies in source order so falling through skips tests. */
    Words matches = {0};
    for (Node *item = n->b->items; item; item = item->next) {
      if (item->kind == N_CASE && item->a) {
        uint32_t test = expression(f, item->a);
        uint32_t different = TEMP(f, BINARY, 7, subject, test);
        push(&matches, EMIT(f, BRANCH, different, 0));
      }
    }
    uint32_t unmatched = EMIT(f, JUMP, 0);
    size_t label = 0;
    int has_default = 0;
    for (Node *item = n->b->items; item; item = item->next) {
      if (item->kind == N_CASE) {
        if (item->a) {
          output(f)->code[matches.data[label++]].args[1] = output(f)->length;
        } else {
          output(f)->code[unmatched].args[0] = output(f)->length;
          has_default = 1;
        }
      } else if (item->kind != N_FUNCTION) {
        statement(f, item, 0);
      }
    }
    if (!has_default) {
      output(f)->code[unmatched].args[0] = output(f)->length;
    }
    free(matches.data);
    patch_loop(f, &scope, output(f)->length);
    return;
  }
  case N_FOR_OF:
  case N_FOR_IN: {
    Loop loop = {.parent = f->loop, .label = n->text, .tries = f->tries};
    f->loop = &loop;
    Node *pattern = n->a->items->a;
    /* A closure in the iterable expression keeps the uninitialized head
     * binding, separate from every iteration's initialized binding. */
    if (frontend_javascript(f->module) && !(n->a->flags & F_VAR)) {
      allocate_pattern(f, pattern, 0);
    }
    uint32_t collection = expression(f, n->b);
    uint32_t next_key = 0;
    if (n->kind == N_FOR_IN) {
      uint32_t keys = TEMP(f, BUILTIN, ZX_BUILTIN_FOR_IN_KEYS);
      collection = TEMP(f, CALL, keys, collection, TEMP(f, BOOLEAN, 1));
      next_key = TEMP(f, GET, collection, string(f, "next"));
    }
    Type *source =
        n->kind == N_FOR_OF ? frontend_infer(f->frontend, n->scope, n->b) : NULL;
    int kind = source ? frontend_kind(source) : ZX_ARRAY;
    if (kind != ZX_ARRAY && kind != ZX_STRING) {
      /* Pull lazily so changes made by the loop body affect the next step.
       * Only an early exit calls return(), never normal exhaustion. */
      /* Lowered generators already expose next and return as closures. Passing
       * them through Iterator.from would drop the explicit resume argument. */
      uint32_t iterator = collection;
      Symbol *sync = NULL;
      if ((n->flags & F_ASYNC) && source->name && !strcmp(source->name, "Generator")) {
        sync = source_alloc(&f->frontend->arena, sizeof *sync);
        EMIT(f, LOCAL_NEW, local(f, sync), TEMP(f, BOOLEAN, 1));
      } else if ((n->flags & F_ASYNC) &&
                 (!source->name || strcmp(source->name, "AsyncGenerator"))) {
        uint32_t symbol = TEMP(f, BUILTIN, ZX_BUILTIN_WELL_KNOWN_SYMBOL);
        uint32_t key = TEMP(f, CALL, symbol, string(f, "asyncIterator"));
        uint32_t method = TEMP(f, GET, collection, key);
        uint32_t missing = TEMP(f, BINARY, binary_id("=="), method, TEMP(f, NULL));
        sync = source_alloc(&f->frontend->arena, sizeof *sync);
        EMIT(f, LOCAL_NEW, local(f, sync), missing);
        uint32_t async = EMIT(f, BRANCH, missing, 0);
        uint32_t from = TEMP(f, BUILTIN, ZX_BUILTIN_ITERATOR_FROM);
        iterator = TEMP(f, CALL, from, collection);
        uint32_t ready = EMIT(f, JUMP, 0);
        output(f)->code[async].args[1] = output(f)->length;
        EMIT(f, MOVE, iterator, iterator_call(f, collection, method, 0));
        output(f)->code[ready].args[0] = output(f)->length;
      } else if (!(n->flags & F_ASYNC) &&
                 (!source->name || strcmp(source->name, "Generator"))) {
        uint32_t from = TEMP(f, BUILTIN, ZX_BUILTIN_ITERATOR_FROM);
        iterator = TEMP(f, CALL, from, collection);
      }
      f->loop = loop.parent;
      for_of_iterator(f, n, iterator, sync);
      return;
    }
    uint32_t index = number(f, 0), one = number(f, 1);
    uint32_t length_name = string(f, "length"), start = output(f)->length;
    uint32_t more, record = 0;
    if (n->kind == N_FOR_IN) {
      record = iterator_call(f, collection, next_key, 0);
      uint32_t done = TEMP(f, GET, record, string(f, "done"));
      more = TEMP(f, UNARY, 0, done);
    } else {
      /* Re-read the length each time, including after mutation in the body. */
      uint32_t length = property_read(f, collection, length_name, 0);
      more = TEMP(f, BINARY, binary_id("<"), index, length);
    }
    uint32_t skip = EMIT(f, BRANCH, more, 0);
    uint32_t item = n->kind == N_FOR_IN ? TEMP(f, GET, record, string(f, "value"))
                                        : property_read(f, collection, index, 0);
    if (n->kind == N_FOR_OF && frontend_kind(n->b->type) == ZX_STRING) {
      /* A string iterator consumes a valid UTF-16 surrogate pair as one
       * value, but yields lone surrogates unchanged. */
      uint32_t code = frontend_name(f->frontend, "charCodeAt");
      uint32_t unit = TEMP(f, METHOD, collection, code, index);
      uint32_t lower = TEMP(f, BINARY, binary_id(">="), unit, number(f, 0xd800));
      uint32_t outside = EMIT(f, BRANCH, lower, 0);
      uint32_t upper = TEMP(f, BINARY, binary_id("<"), unit, number(f, 0xdc00));
      uint32_t not_high = EMIT(f, BRANCH, upper, 0);
      uint32_t next = TEMP(f, BINARY, 0, index, one);
      unit = TEMP(f, METHOD, collection, code, next);
      lower = TEMP(f, BINARY, binary_id(">="), unit, number(f, 0xdc00));
      uint32_t too_low = EMIT(f, BRANCH, lower, 0);
      upper = TEMP(f, BINARY, binary_id("<"), unit, number(f, 0xe000));
      uint32_t too_high = EMIT(f, BRANCH, upper, 0);
      uint32_t second = property_read(f, collection, next, 0);
      uint32_t pair = TEMP(f, BINARY, 0, item, second);
      EMIT(f, MOVE, item, pair);
      EMIT(f, MOVE, index, next);
      output(f)->code[outside].args[1] = output(f)->length;
      output(f)->code[not_high].args[1] = output(f)->length;
      output(f)->code[too_low].args[1] = output(f)->length;
      output(f)->code[too_high].args[1] = output(f)->length;
    }
    if (n->flags & F_ASYNC) {
      item = TEMP(f, AWAIT, item);
    }
    if (!(n->a->flags & F_VAR)) {
      allocate_pattern(f, pattern, 0);
    }
    bind_pattern(f, pattern, item, (n->a->flags & F_VAR) ? BIND_EXISTING : BIND_LOCAL);
    statement(f, n->d, 0);
    uint32_t step = output(f)->length;
    uint32_t next = TEMP(f, BINARY, 0, index, one);
    EMIT(f, MOVE, index, next);
    EMIT(f, JUMP, start);
    output(f)->code[skip].args[1] = output(f)->length;
    patch_loop(f, &loop, step);
    return;
  }
  case N_DO:
  case N_WHILE:
  case N_FOR: {
    Loop loop = {.parent = f->loop, .label = n->text, .tries = f->tries};
    f->loop = &loop;
    if (n->kind == N_FOR && n->a) {
      if (n->a->kind == N_VARIABLES) {
        if (!(n->a->flags & F_VAR)) {
          for (Node *b = n->a->items; b; b = b->next) {
            allocate_pattern(f, b->a, 0);
          }
        }
        statement(f, n->a, 0);
        /* The first iteration gets a copy too. Closures created by the
         * initializer keep the original lexical bindings. */
        if (!(n->a->flags & (F_VAR | F_CONST))) {
          for (Node *b = n->a->items; b; b = b->next) {
            allocate_pattern(f, b->a, 1);
          }
        }
      } else {
        expression(f, n->a);
      }
    }
    uint32_t start = output(f)->length, skip = UINT32_MAX;
    Node *test = n->kind == N_FOR ? n->b : n->a;
    if (test && n->kind != N_DO) {
      uint32_t value = expression(f, test);
      skip = EMIT(f, BRANCH, value, 0);
    }
    statement(f, n->kind == N_FOR ? n->d : n->b, 0);
    uint32_t step = start;
    if (n->kind == N_DO) {
      step = output(f)->length;
      uint32_t value = expression(f, test);
      skip = EMIT(f, BRANCH, value, 0);
    } else if (n->kind == N_FOR) {
      step = output(f)->length;
      if (n->a && n->a->kind == N_VARIABLES && !(n->a->flags & F_VAR)) {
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
  case N_CONTINUE: {
    Loop *target = control_target(f, n->kind == N_BREAK, n->text);
    if (!target) {
      source_error(n->source, n->start, "no enclosing target for control statement");
    }
    if (f->tries > target->tries && f->finishing) {
      source_error(n->source, n->start,
                   "break and continue inside finally are unsupported");
    }
    transfer(f, target, n->kind == N_BREAK);
    return;
  }
  case N_EXPORT:
    if (n->flags & F_DEFAULT) {
      uint32_t value = expression(f, n->a);
      n->flags |= F_CONST;
      initialize_lexical(f, n->symbol, n, value);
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

/* Cache the complete evaluation result. If a dependency throws, every later
 * importer must see the very same exception, including thrown null/undefined. */
static uint32_t module_evaluator(Frontend *frontend, SourceModule *module,
                                 uint32_t body) {
  Function catcher;
  start(&catcher, frontend, module, NULL, "<module error>", 0);
  catcher.locals = 1;
  ZxFunction *fn = output(&catcher);
  fn->arity = 1;
  fn->parameters = resize(NULL, 1, 1);
  fn->parameters[0] = TYPE_UNKNOWN;
  uint32_t error = TEMP(&catcher, LOCAL_GET, 0);
  uint32_t thrown = protocol(&catcher, 5, error);
  EMIT(&catcher, RETURN, thrown);
  finish(&catcher);

  Function eval;
  start(&eval, frontend, module, NULL, "<evaluate>", 0);
  uint32_t slot = frontend->runtime->program.modules[module->index].slots++;
  SourceModule *cycle = module->cycle;
  if (cycle) {
    uint32_t error = TEMP(&eval, GLOBAL_GET, cycle->index, cycle->failure_slot);
    uint32_t clear = EMIT(&eval, BRANCH, error, 0);
    uint32_t reason = TEMP(&eval, GET, error, number(&eval, 1));
    EMIT(&eval, THROW, reason);
    output(&eval)->code[clear].args[1] = output(&eval)->length;
  }
  uint32_t result = TEMP(&eval, GLOBAL_GET, module->index, slot);
  uint32_t first = EMIT(&eval, BRANCH, result, 0);
  uint32_t cached = EMIT(&eval, JUMP, 0);
  output(&eval)->code[first].args[1] = output(&eval)->length;
  if (cycle) {
    // A back edge sees an in-progress evaluation and returns immediately.
    uint32_t running = protocol(&eval, 0, undefined(&eval));
    EMIT(&eval, GLOBAL_SET, module->index, slot, running);
  }
  uint32_t run = TEMP(&eval, CLOSURE, body);
  uint32_t fail = TEMP(&eval, CLOSURE, catcher.index);
  uint32_t outcome = TEMP(&eval, TRY, run, fail, undefined(&eval));
  EMIT(&eval, GLOBAL_SET, module->index, slot, outcome);
  EMIT(&eval, MOVE, result, outcome);
  output(&eval)->code[cached].args[0] = output(&eval)->length;
  uint32_t failed = TEMP(&eval, GET, result, number(&eval, 0));
  uint32_t success = EMIT(&eval, BRANCH, failed, 0);
  if (cycle) {
    EMIT(&eval, GLOBAL_SET, cycle->index, cycle->failure_slot, result);
  }
  uint32_t reason = TEMP(&eval, GET, result, number(&eval, 1));
  EMIT(&eval, THROW, reason);
  output(&eval)->code[success].args[1] = output(&eval)->length;
  finish(&eval);
  return eval.index;
}

// Scripts use ordinary ZX globals and closures. A module body runs on first
// evaluation, after its dependencies. Classic script tags run at each use.
static void lower_script(Function *init, SourceModule *module) {
  Frontend *frontend = init->frontend;
  ZxModule *m = &frontend->runtime->program.modules[module->index];
  if (!module->classic) {
    block_declarations(init, module->tree, 1);
  }
  Function body;
  start(&body, frontend, module, NULL, "<script>", 0);
  int async = module->deferred && frontend_javascript(module);
  if (async && !module->cycle) {
    /* Publish this task before the first dependency or top-level await.
     * Concurrent imports share both the pending job and its eventual error. */
    output(&body)->result = ZX_RESULT_ASYNC;
    uint32_t slot = m->slots++;
    uint32_t pending = TEMP(&body, GLOBAL_GET, module->index, slot);
    uint32_t first = EMIT(&body, BRANCH, pending, 0);
    EMIT(&body, RETURN, pending);
    output(&body)->code[first].args[1] = output(&body)->length;
    uint32_t current = TEMP(&body, BUILTIN, ZX_BUILTIN_TASK_PROMISE);
    EMIT(&body, GLOBAL_SET, module->index, slot, TEMP(&body, CALL, current));
  }
  for (ModuleImport *edge = module->imports; edge; edge = edge->next) {
    SourceModule *dep = edge->target;
    if (!dep->script && !dep->deferred) {
      continue;
    }
    uint32_t evaluate = TEMP(&body, GLOBAL_GET, dep->index, dep->evaluator);
    uint32_t completion = TEMP(&body, CALL, evaluate);
    if (async) {
      TEMP(&body, AWAIT, completion);
    }
  }
  if (module->classic) {
    block_declarations(&body, module->tree, 1);
  }
  block_statements(&body, module->tree, 1);
  finish(&body);
  uint32_t evaluator = body.index;
  if (!module->classic && module->script_entry != SCRIPT_HANDLER &&
      (!async || module->cycle)) {
    evaluator = module_evaluator(frontend, module, body.index);
    if (async) {
      /* Cycles retain the back-edge guard and shared failure record. */
      frontend->runtime->program.functions[evaluator].result = ZX_RESULT_ASYNC;
    }
  }
  uint32_t closure = TEMP(init, CLOSURE, evaluator);
  EMIT(init, GLOBAL_SET, module->index, module->evaluator, closure);
  if (module->script_entry || module->linked_target) {
    m->exports = resize(m->exports, m->export_count + 1, sizeof *m->exports);
    m->exports[m->export_count++] =
        (ZxExport){frontend_name(frontend, "[[evaluate]]"), module->evaluator,
                   ZX_FUNCTION, UINT32_MAX};
  }
}

/* A direct call targets one emitted function by id. The callee must keep the
   same binding for the program's whole run, so the module tree is scanned
   once for writes to every binding before lowering. */
static void mark_written(Symbol *symbol) {
  if (symbol) {
    symbol->written = 1;
  }
}

/* Every name reachable inside a write target loses direct-call eligibility,
   including names a pattern reads on the way to its targets. */
static void mark_written_names(Node *node) {
  if (!node) {
    return;
  }
  if (node->kind == N_NAME) {
    mark_written(node->symbol);
    return;
  }
  mark_written_names(node->a);
  mark_written_names(node->b);
  mark_written_names(node->c);
  mark_written_names(node->d);
  for (Node *item = node->items; item; item = item->next) {
    mark_written_names(item);
  }
}

static void mark_writes(Node *node) {
  if (!node) {
    return;
  }
  if (node->kind == N_BINARY && parse_assignment_operator(node->text)) {
    /* A member or index write rebinds no binding; only a bare name or a
       destructuring pattern on the left side can. */
    if (node->a && (node->a->kind == N_NAME || node->a->kind == N_ARRAY ||
                    node->a->kind == N_OBJECT)) {
      mark_written_names(node->a);
    }
  } else if ((node->kind == N_UNARY || node->kind == N_POSTFIX) &&
             (!strcmp(node->text, "++") || !strcmp(node->text, "--")) && node->a &&
             node->a->kind == N_NAME) {
    mark_written(node->a->symbol);
  } else if ((node->kind == N_FOR_OF || node->kind == N_FOR_IN) && node->a &&
             node->a->kind == N_VARIABLES && (node->a->flags & F_VAR) &&
             node->a->items) {
    /* An existing binding as the loop target is written every iteration. */
    mark_written_names(node->a->items->a);
  }
  mark_writes(node->a);
  mark_writes(node->b);
  mark_writes(node->c);
  mark_writes(node->d);
  for (Node *item = node->items; item; item = item->next) {
    mark_writes(item);
  }
}

void frontend_lower(Frontend *frontend, SourceModule *module) {
  Function f;
  mark_writes(module->tree);
  start(&f, frontend, module, NULL, "<init>", 0);
  frontend->runtime->program.modules[module->index].init = f.index;
  Scope *globals = module->scope->parent;
  if (globals && globals->owner == module->tree) {
    for (Symbol *s = globals->symbols; s; s = s->next) {
      Node *decl = s->declaration;
      if (decl->kind == N_BIND && decl->b && decl->b->scope == frontend->builtins) {
        write_symbol(&f, s, expression(&f, decl->b), decl);
      } else if (decl->kind == N_GET &&
                 (decl->flags & (F_GENERATOR | F_ASYNC | F_CONSTRUCT))) {
        write_symbol(&f, s, compiled_constructor(&f, decl), decl);
      }
    }
  }
  if (module->script || module->deferred) {
    lower_script(&f, module);
  } else if (module->cycle) {
    // Standalone ZX executes initializers in image order. Instantiate every
    // function in the component before the first member's top-level code.
    if (module->cycle == module) {
      for (SourceModule *m = frontend->modules; m; m = m->next) {
        if (m->cycle == module) {
          f.module = m;
          block_declarations(&f, m->tree, 1);
        }
      }
      f.module = module;
    }
    block_statements(&f, module->tree, 1);
  } else {
    block(&f, module->tree, 1);
  }
  finish(&f);
}
