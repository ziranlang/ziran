#include "zx/atomic_ops.h"

/* Select the Number or BigInt overload from the input view. Waiting and
 * notification only admit signed 32 and 64 bit elements. */
static Type *atomic_signature(Frontend *f, int op, int kind) {
  Type *number = frontend_primitive(f, ZX_NUMBER),
       *boolean = frontend_primitive(f, ZX_BOOLEAN);
  if (op == ZX_ATOM_LOCK_FREE) {
    return library_function(f, boolean, 1, number, NULL, NULL);
  }
  if (op == ZX_ATOM_PAUSE) {
    return library_function(f, frontend_primitive(f, ZX_VOID), 0, number, NULL, NULL);
  }
  int wait = op == ZX_ATOM_WAIT || op == ZX_ATOM_ASYNC;
  int notify = op == ZX_ATOM_NOTIFY;
  Type *item =
      kind == ZX_TA_BIG_I64 || kind == ZX_TA_BIG_U64 ? frontend_bigint(f) : number;
  Type *views = NULL;
  for (int k = ZX_TA_I8; k < ZX_TA_COUNT; k++) {
    if (!atomic_integer_view(k) ||
        ((wait || notify) && k != ZX_TA_I32 && k != ZX_TA_BIG_I64)) {
      continue;
    }
    if (kind && kind != k) {
      continue;
    }
    views = frontend_union(f, views, frontend_view_type(f, k));
  }
  if (!views) {
    views = frontend_primitive(f, TYPE_NEVER);
  }
  if (!kind) {
    item = frontend_union(f, item, frontend_bigint(f));
  }
  Type *result = notify ? number : item;
  if (wait) {
    Type *text = frontend_primitive(f, ZX_STRING);
    if (op == ZX_ATOM_ASYNC) {
      result = frontend_primitive(f, ZX_OBJECT);
      property(f, result, "async", boolean, 0);
      property(f, result, "value", frontend_union(f, text, frontend_promise(f, text)),
               0);
    } else {
      result = text;
    }
  }
  Type *fn = frontend_primitive(f, ZX_FUNCTION);
  fn->arity = op == ZX_ATOM_LOAD ? 2 : (wait || op == ZX_ATOM_COMPARE) ? 4 : 3;
  fn->required = fn->arity - (wait || notify);
  fn->result = result;
  fn->parameters = source_alloc(&f->arena, 4 * sizeof(Type *));
  fn->parameters[0] = views;
  fn->parameters[1] = number;
  Type *optional = frontend_union(f, number, frontend_undefined(f));
  fn->parameters[2] = notify ? optional : item;
  fn->parameters[3] = wait ? optional : item;
  return fn;
}

static Type *atomics_namespace(Frontend *f) {
  Type *ns = frontend_primitive(f, ZX_OBJECT);
  ns->name = "Atomics";
  for (int i = 0; i < ZX_ATOM_COUNT; i++) {
    property(f, ns, atomic_names[i], atomic_signature(f, i, 0), 0);
  }
  return ns;
}

Type *frontend_atomic_overload(Frontend *f, Scope *scope, Node *call, Type *receiver) {
  if (!receiver->name || strcmp(receiver->name, "Atomics") || !call->items) {
    return NULL;
  }
  for (int i = 0; i < ZX_ATOM_LOCK_FREE; i++) {
    if (!strcmp(call->a->text, atomic_names[i])) {
      return atomic_signature(f, i,
                              frontend_infer(f, scope, call->items)->numeric_view);
    }
  }
  return NULL;
}
