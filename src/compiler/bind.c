#include "frontend.h"
#include <string.h>

static void bind_node(Frontend *, SourceModule *, Scope *, Node *);

#include "bind_literal.h"

static void declare_global(Frontend *f, SourceModule *m, Symbol *s) {
  s->module = m;
  if (m->index >= 0) {
    s->slot = f->runtime->program.modules[m->index].slots++;
  }
}

/* A standalone JavaScript module can replace a writable global without
 * changing the compiler's intrinsic table. Keep those cells outside module
 * scope so imports and lexical declarations continue to shadow them. */
static Scope *script_globals(Frontend *f, SourceModule *m) {
  if (m->scope->parent == f->builtins) {
    m->scope->parent = frontend_scope(f, f->builtins, m->tree);
  }
  return m->scope->parent;
}

static void writable_global(Frontend *f, SourceModule *m, Scope *scope, Node *target) {
  /* A modified namespace must subsequently use live property lookups,
   * including through closures compiled before the mutation. */
  int member = target->kind == N_GET || target->kind == N_INDEX;
  if (member) {
    target = target->a;
    if (target->kind != N_NAME ||
        (strcmp(target->text, "Math") && strcmp(target->text, "JSON"))) {
      return;
    }
  }
  if (target->kind != N_NAME || m->script || !frontend_javascript(m)) {
    return;
  }
  Symbol *original = frontend_find(scope, target->text, 0);
  if (!original || original->scope != f->builtins) {
    return;
  }
  Node *value = source_node(target->source, N_NAME, target->start);
  value->text = target->text;
  value->symbol = original;
  value->scope = f->builtins;
  if (frontend_builtin(value) < 0 && !member) {
    return;
  }
  Node *decl = source_node(target->source, N_BIND, target->start);
  decl->b = value;
  decl->scope = script_globals(f, m);
  Symbol *cell = frontend_declare(f, decl->scope, target->text, decl, 0);
  cell->type = frontend_primitive(f, TYPE_ANY);
  declare_global(f, m, cell);
}

/* Functions bound before a write (or a script declaration) must read the
 * same global cell as the code which runs after it. */
static void resolve_globals(Node *n, Scope *globals) {
  if (!n) {
    return;
  }
  if (n->kind == N_NAME && (!n->symbol || n->symbol->scope == globals->parent)) {
    Symbol *cell = frontend_find(globals, n->text, 0);
    if (cell && cell->scope == globals) {
      n->symbol = cell;
    }
  }
  resolve_globals(n->a, globals);
  resolve_globals(n->b, globals);
  resolve_globals(n->c, globals);
  resolve_globals(n->d, globals);
  for (Node *item = n->items; item; item = item->next) {
    resolve_globals(item, globals);
  }
}

/* Indirect eval calls can pass through a const binding or a property of a
 * const object. Record the available script bodies on the original eval
 * value, leaving the actual property lookup and call intact at run time. */
static Node *eval_reference(Node *target) {
  Node *value = NULL;
  if (target->kind == N_BINARY && !strcmp(target->text, ",")) {
    /* The comma operator strips the reference, making eval indirect. */
    value = target->b;
  } else {
    Node *name = target;
    const char *key = NULL;
    if (target->kind == N_GET ||
        (target->kind == N_INDEX && target->b->kind == N_STRING &&
         target->b->text_length == strlen(target->b->text))) {
      name = target->a;
      key = target->kind == N_GET ? target->text : target->b->text;
    }
    if (name->kind != N_NAME || !name->symbol) {
      return NULL;
    }
    Node *decl = name->symbol->declaration;
    if (!decl || decl->kind != N_BIND || !(decl->flags & F_CONST) || !decl->b) {
      return NULL;
    }
    if (!key) {
      value = decl->b;
    } else if (decl->b->kind == N_OBJECT) {
      for (Node *prop = decl->b->items; prop; prop = prop->next) {
        if (!(prop->flags & F_SPREAD) && !prop->b && !strcmp(prop->text, key)) {
          value = prop->a;
        }
      }
    }
  }
  if (!value || value->kind != N_NAME) {
    return NULL;
  }
  Symbol *s = frontend_resolve(value->symbol);
  return s && s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "eval") ? value
                                                                               : NULL;
}

/* Fold only string literals, with no coercion or execution of guest code. */
static int script_text(Node *n, char *out, size_t *offset) {
  if (n->kind == N_BINARY && !strcmp(n->text, "+")) {
    return script_text(n->a, out, offset) && script_text(n->b, out, offset);
  }
  if (n->kind != N_STRING || n->text_length >= SIZE_MAX - *offset) {
    return 0;
  }
  if (out) {
    memcpy(out + *offset, n->text, n->text_length);
  }
  *offset += n->text_length;
  return 1;
}

static Node *constant_script(Node *arg) {
  size_t length = 0;
  if (!arg || !script_text(arg, NULL, &length)) {
    return NULL;
  }
  Node *literal = source_node(arg->source, N_STRING, arg->start);
  char *text = source_alloc(arg->source->arena, length + 1);
  script_text(arg, text, &literal->text_length);
  literal->text = text;
  return literal;
}

static Node *literal_target(Node *, Node **);
static int literal_member(Node *, const char *);

static void bind_indirect_eval(Frontend *f, SourceModule *m, Node *call) {
  Node *target = eval_reference(call->a);
  int isolated = 0;
  if (!target && literal_member(call->a, "evaluate")) {
    Node *creation = literal_target(call->a->a, NULL);
    if (creation && creation->kind == N_CALL && (creation->flags & F_CONSTRUCT) &&
        creation->a->kind == N_NAME) {
      Symbol *s = frontend_resolve(creation->a->symbol);
      if (s && s->builtin == -2 && !strcmp(s->name, "ShadowRealm")) {
        target = creation->a;
        isolated = 1;
      }
    }
  }
  Node *literal = target ? constant_script(call->items) : NULL;
  if (!literal) {
    return;
  }
  size_t length = literal->text_length;
  const char *text = literal->text;
  for (Node *body = target->items; body; body = body->next) {
    if (body->text_length == length && !memcmp(body->text, text, length)) {
      return;
    }
  }
  Node *body = source_node(call->source, N_CALL, call->start);
  body->a = source_node(call->source, N_NAME, call->start);
  body->a->text = "eval";
  body->items = literal;
  body->text = text;
  body->text_length = length;
  Scope *globals = isolated ? f->builtins : script_globals(f, m);
  body->scope = globals;
  if (!bind_literal_call(f, m, globals, body, isolated)) {
    source_error(call->source, call->start, "cannot compile indirect eval source");
  }
  body->next = target->items;
  target->items = body;
  if (isolated) {
    return;
  }
  /* Reuse the literal binder's duplicate declaration and hoisting rules,
   * but publish var/function declarations in the script environment. Each
   * script retains its own lexical bindings and declaration order. */
  for (Symbol *s = body->a->scope->symbols; s; s = s->next) {
    if (s->is_type ||
        (s->declaration->kind != N_FUNCTION && !(s->declaration->flags & F_VAR))) {
      continue;
    }
    Symbol *cell = frontend_find(globals, s->name, 0);
    if (!cell || cell->scope != globals) {
      cell = frontend_declare(f, globals, s->name, s->declaration, 0);
      declare_global(f, m, cell);
      cell->type = frontend_primitive(f, TYPE_ANY);
      cell->lexical_ready = f->runtime->program.modules[m->index].slots++;
    }
    s->module = m;
    s->slot = cell->slot;
    s->lexical_ready = cell->lexical_ready;
  }
}

/* Follow declaration initializers and forwarding calls, including super(). Limit
 * the walk because var initializers can form cycles. An arbitrary binding
 * called GeneratorFunction never by itself identifies an intrinsic. */
static Node *literal_target(Node *n, Node **callee) {
  for (int depth = 0; n && depth < 64; depth++) {
    if (n->kind == N_NAME && n->symbol && n->symbol->declaration) {
      Node *decl = n->symbol->declaration;
      if (decl->kind == N_BIND) {
        n = decl->b;
        continue;
      }
      if (decl->kind == N_FUNCTION && decl->symbol == n->symbol) {
        n = decl;
      }
    }
    Node *factory = n->kind == N_FUNCTION ? n : parse_class_factory(n);
    if (factory && factory->kind == N_FUNCTION && factory->d) {
      n = factory->d;
      if (callee) {
        *callee = n;
      }
      continue;
    }
    return n;
  }
  return NULL;
}

static int literal_member(Node *n, const char *name) {
  return n && ((n->kind == N_GET && !strcmp(n->text, name)) ||
               (n->kind == N_INDEX && n->b->kind == N_STRING &&
                n->b->text_length == strlen(name) && !strcmp(n->b->text, name)));
}

static Symbol *dynamic_binding(SourceModule *m, Node *target) {
  Node *value = literal_target(target, NULL);
  if (!literal_member(value, "constructor")) {
    return NULL;
  }
  Symbol *s = value->symbol;
  return s && s->scope == m->scope->parent && s->declaration &&
                 s->declaration->kind == N_GET &&
                 (s->declaration->flags & (F_GENERATOR | F_ASYNC))
             ? s
             : NULL;
}

static Symbol *constructor_binding(Frontend *f, SourceModule *m, Node *at,
                                   unsigned flags) {
  int async = flags & F_ASYNC;
  const char *name = flags & F_CONSTRUCT      ? "[[Function]]"
                     : !(flags & F_GENERATOR) ? "[[AsyncFunction]]"
                     : async                  ? "[[AsyncGeneratorFunction]]"
                                              : "[[GeneratorFunction]]";
  Scope *globals = script_globals(f, m);
  Symbol *s = frontend_find(globals, name, 0);
  if (!s) {
    Node *ctor = source_node(at->source, N_GET, at->start);
    ctor->text = flags & F_CONSTRUCT      ? "Function"
                 : !(flags & F_GENERATOR) ? "AsyncFunction"
                 : async                  ? "AsyncGeneratorFunction"
                                          : "GeneratorFunction";
    ctor->flags = flags;
    s = frontend_declare(f, globals, name, ctor, 0);
    declare_global(f, m, s);
    s->type = frontend_primitive(f, TYPE_ANY);
  }
  return s;
}

static void bind_dynamic_constructor(Frontend *f, SourceModule *m, Node *member) {
  Node *target = literal_target(member->a, NULL);
  if (literal_member(target, "prototype")) {
    /* A constructor reached again through its prototype has the same identity. */
    member->symbol = dynamic_binding(m, target->a);
    return;
  }
  if (target && target->kind == N_CALL &&
      frontend_builtin(target->a) == ZX_BUILTIN_GET_PROTOTYPE_OF && target->items) {
    target = literal_target(target->items, NULL);
  }
  if (!target || target->kind != N_FUNCTION ||
      !(target->flags & (F_GENERATOR | F_ASYNC))) {
    return;
  }
  unsigned flags = target->flags & (F_GENERATOR | F_ASYNC);
  /* Generator creation is synchronous. The resume body carries its async bit. */
  if (flags & F_GENERATOR) {
    flags |= target->a->flags & F_ASYNC;
  }
  member->symbol = constructor_binding(f, m, member, flags);
}

static void bind_constructor_candidate(Frontend *f, SourceModule *m, Node *call,
                                       Node *candidate) {
  Node *callee = call->a;
  Node *target = literal_target(candidate, &callee);
  int ordinary = target && target->kind == N_NAME && target->symbol &&
                 target->symbol->builtin == FRONTEND_WINDOW_CONSTRUCTOR &&
                 !strcmp(target->text, "Function") && callee->kind == N_NAME;
  Symbol *binding = ordinary ? NULL : dynamic_binding(m, target);
  if (!ordinary && !binding) {
    return;
  }
  Node *entry = source_node(call->source, N_CALL, call->start);
  Node *body = NULL;
  for (Node *arg = call->items; arg; arg = arg->next) {
    Node *literal = constant_script(arg);
    if (!literal) {
      return;
    }
    parse_append(&entry->items, &body, literal);
  }
  if (ordinary) {
    /* Reuse direct Function parsing, including its global lexical scope.
     * Only replace the invocation if it still calls the intrinsic. */
    Node *source = source_node(call->source, N_CALL, call->start);
    source->a = target;
    source->items = entry->items;
    if (!bind_literal_call(f, m, f->builtins, source, 0)) {
      return;
    }
    entry->a = source;
    binding = constructor_binding(f, m, call, F_CONSTRUCT);
    callee->d = source_node(callee->source, N_NAME, callee->start);
    callee->d->text = binding->name;
    callee->d->symbol = binding;
  } else {
    entry->a = literal_script(entry, body, binding->declaration->flags);
    if (entry->a) {
      bind_node(f, m, m->scope->parent, entry->a);
    } else {
      entry->a = source_node(call->source, N_CALL, call->start);
      literal_syntax_error(f, m, entry->a);
    }
  }
  Node *ctor = binding->declaration;
  entry->next = ctor->items;
  ctor->items = entry;
}

static void bind_constructor_source(Frontend *f, SourceModule *m, Node *call) {
  Node *callee = call->a;
  Symbol *s = callee->kind == N_NAME ? callee->symbol : NULL;
  Node *loop = s && s->scope ? s->scope->owner : NULL;
  if (loop && loop->kind == N_FOR_OF && loop->a->kind == N_VARIABLES &&
      loop->a->items == s->declaration && s->declaration->a->kind == N_NAME) {
    /* Compile each known intrinsic in a literal list. Iteration, lookup and
     * invocation still use the actual values, including any overrides. */
    Node *values = literal_target(loop->b, NULL);
    if (values && values->kind == N_ARRAY) {
      for (Node *item = values->items; item; item = item->next) {
        bind_constructor_candidate(f, m, call, item);
      }
    }
    return;
  }
  bind_constructor_candidate(f, m, call, callee);
}

static Node *bound_name(Node *pattern, const char *name) {
  if (pattern->kind == N_NAME) {
    return !strcmp(pattern->text, name) ? pattern : NULL;
  }
  for (Node *item = pattern->items; item; item = item->next) {
    Node *found = item->a ? bound_name(item->a, name) : NULL;
    if (found) {
      return found;
    }
  }
  return NULL;
}

static void duplicate_values(Node *first, Node *second) {
  source_diagnostic(first->source, first->name_start ? first->name_start : first->start,
                    "TS2300: Duplicate identifier '%s'.", first->text);
  source_diagnostic(second->source,
                    second->name_start ? second->name_start : second->start,
                    "TS2300: Duplicate identifier '%s'.", second->text);
}

static void pattern(Frontend *f, SourceModule *m, Scope *scope, Node *p, Node *decl,
                    int global) {
  if (!p) {
    return;
  }
  p->scope = scope;
  if (p->kind == N_NAME) {
    Symbol *existing = frontend_find(scope, p->text, 0);
    if (existing && existing->scope == scope) {
      if (existing->declaration == decl && p->symbol == existing) {
        p->symbol = existing;
        return;
      }
      /* Ambient namespaces add members to an existing namespace or enum.
       * Both declarations refer to one value with the combined shape. */
      Node *previous = existing->declaration;
      if (previous != decl && previous->kind == N_BIND && decl->kind == N_BIND &&
          (previous->flags & decl->flags & F_AMBIENT) && previous->annotation &&
          decl->annotation && previous->annotation->kind == N_TYPE_OBJECT &&
          decl->annotation->kind == N_TYPE_OBJECT &&
          (previous->annotation->flags & (F_NAMESPACE | F_ENUM)) &&
          (decl->annotation->flags & F_NAMESPACE)) {
        Node **tail = &previous->annotation->items;
        while (*tail && *tail != decl->annotation->items) {
          tail = &(*tail)->next;
        }
        *tail = decl->annotation->items;
        p->symbol = existing;
        return;
      }
      if (decl->kind == N_PARAM && existing->declaration->kind == N_PARAM &&
          !frontend_javascript_source(p->source)) {
        /* Keep body lookup on the first parameter. Each redeclaration still
         * needs its own type and diagnostic, including destructured names. */
        Node *first = bound_name(existing->declaration->a, p->text);
        if (first && first != p) {
          duplicate_values(first, p);
          p->symbol =
              frontend_declare(f, frontend_scope(f, scope, NULL), p->text, decl, 0);
          return;
        }
      }
      if (existing->declaration == decl && decl->kind == N_BIND &&
          !(decl->flags & F_VAR) && !frontend_javascript_source(p->source)) {
        /* For a repeated destructuring name, report each identifier rather
         * than the start of the enclosing pattern. */
        Node *first = bound_name(decl->a, p->text);
        if (first && first != p) {
          source_diagnostic(p->source, first->start,
                            "TS2451: Cannot redeclare block-scoped variable '%s'.",
                            p->text);
          source_diagnostic(p->source, p->start,
                            "TS2451: Cannot redeclare block-scoped variable '%s'.",
                            p->text);
          p->symbol = existing;
          return;
        }
      }
      if ((decl->flags & F_VAR) && ((existing->declaration->flags & F_VAR) ||
                                    existing->declaration->kind == N_PARAM)) {
        existing->declaration->flags |= decl->flags & F_EXPORT;
        p->symbol = existing;
        return;
      }
      if (existing->declaration->flags & F_VAR) {
        if (decl->kind == N_BIND && parse_class_factory(decl->b) &&
            !frontend_javascript_source(p->source)) {
          duplicate_values(bound_name(existing->declaration->a, p->text), p);
          /* Hoisting visits the var first. Keep name lookup on the first
           * source declaration, including references from the class body. */
          if (decl->start < existing->declaration->start) {
            existing->declaration = decl;
            p->symbol = existing;
          } else {
            p->symbol =
                frontend_declare(f, frontend_scope(f, scope, NULL), p->text, decl, 0);
          }
          return;
        }
        source_error(p->source, p->start,
                     "TS2451: cannot redeclare block-scoped variable %s", p->text);
      }
      /* A namespace and a class with one name merge into the class value. */
      Node *before = existing->declaration;
      int class_new = decl->kind == N_BIND && decl->b && (decl->b->flags & F_CLASS);
      int class_old =
          before->kind == N_BIND && before->b && (before->b->flags & F_CLASS);
      if ((class_new && (before->flags & F_NAMESPACE)) ||
          (class_old && (decl->flags & F_NAMESPACE))) {
        if (class_new) {
          existing->declaration = decl;
          decl->flags |= before->flags & F_EXPORT;
        }
        p->symbol = existing;
        return;
      }
    }
    Symbol *s = frontend_declare(f, scope, p->text, decl, 0);
    p->symbol = s;
    if (global) {
      declare_global(f, m, s);
    }
  } else {
    for (Node *b = p->items; b; b = b->next) {
      if (b->kind != N_EMPTY) {
        pattern(f, m, scope, b->a, decl, global);
      }
    }
  }
}

/* Collect only statement children. Function bodies, including functions in
 * initializers, start their own variable scope. Initializers stay in place. */
static void hoist_variables(Frontend *f, SourceModule *m, Scope *scope, Node *n,
                            int global) {
  if (!n) {
    return;
  }
  switch (n->kind) {
  case N_VARIABLES:
    if (n->flags & F_VAR) {
      for (Node *b = n->items; b; b = b->next) {
        b->flags |= n->flags;
        pattern(f, m, scope, b->a, b, global);
      }
    }
    break;
  case N_BLOCK:
    for (Node *item = n->items; item; item = item->next) {
      hoist_variables(f, m, scope, item, global);
    }
    break;
  case N_IF:
    hoist_variables(f, m, scope, n->b, global);
    hoist_variables(f, m, scope, n->c, global);
    break;
  case N_SWITCH:
  case N_DO:
  case N_WHILE:
    hoist_variables(f, m, scope, n->b, global);
    break;
  case N_TRY:
    hoist_variables(f, m, scope, n->a, global);
    hoist_variables(f, m, scope, n->c, global);
    hoist_variables(f, m, scope, n->d, global);
    break;
  case N_FOR:
  case N_FOR_IN:
  case N_FOR_OF:
    hoist_variables(f, m, scope, n->a, global);
    hoist_variables(f, m, scope, n->d, global);
    break;
  default:
    break;
  }
}

/* A var cannot cross an intervening lexical declaration. A simple catch
 * parameter is special: its initializer writes to the catch binding. */
static void bind_var_pattern(Scope *scope, Node *p) {
  if (p->kind == N_NAME) {
    Symbol *visible = frontend_find(scope, p->text, 0);
    if (visible != p->symbol) {
      Node *decl = visible ? visible->declaration : NULL;
      Node *owner = visible && visible->scope ? visible->scope->owner : NULL;
      if (owner &&
          (owner->kind == N_FOR_OF || owner->kind == N_FOR_IN ||
           owner->kind == N_FOR) &&
          decl && decl->kind == N_BIND && !(decl->flags & F_VAR) &&
          !frontend_javascript_source(p->source)) {
        source_diagnostic(p->source, p->start,
                          "TS2481: Cannot initialize outer scoped variable '%s' in the "
                          "same scope as a block scoped declaration.",
                          p->text);
        return;
      }
      if (!decl || decl->kind != N_TRY || decl->b->kind != N_NAME) {
        source_error(p->source, p->start,
                     "TS2451: cannot redeclare block-scoped variable %s", p->text);
      }
      p->symbol = visible;
    }
    return;
  }
  for (Node *b = p->items; b; b = b->next) {
    if (b->kind != N_EMPTY) {
      bind_var_pattern(scope, b->a);
    }
  }
}

/* An enum lowers to an IIFE whose last statement returns the object cast to
 * its declared shape. A same-name namespace merges with that value. */
static int is_enum_binding(Node *decl) {
  if (decl->kind != N_BIND || !decl->b || decl->b->kind != N_CALL || !decl->b->a ||
      decl->b->a->kind != N_FUNCTION || !decl->b->a->a ||
      decl->b->a->a->kind != N_BLOCK) {
    return 0;
  }
  Node *last = decl->b->a->a->items;
  if (!last) {
    return 0;
  }
  while (last->next) {
    last = last->next;
  }
  return last->kind == N_RETURN && last->a && last->a->kind == N_CAST &&
         last->a->annotation && last->a->annotation->kind == N_TYPE_OBJECT;
}

static Node *namespace_assign(Node *target, Node *value) {
  Node *call = source_node(target->source, N_CALL, target->start);
  call->a = source_node(target->source, N_GET, target->start);
  call->a->text = "assign";
  call->a->a = source_node(target->source, N_NAME, target->start);
  call->a->a->text = "Object";
  call->items = target;
  target->next = value;
  return call;
}

/* Each argument owns its next link and is bound in its own scope. */
static Node *namespace_receiver(Node *path) {
  Node *copy = source_node(path->source, path->kind, path->start);
  copy->text = path->text;
  if (path->a) {
    copy->a = namespace_receiver(path->a);
  }
  return copy;
}

/* Reopening a namespace must preserve the identity of its exported enums
 * and nested namespaces. Merge each shared export before the new body
 * reads it, while leaving private bindings in their own lexical scopes. */
static void reopen_exports(Node *prior, Node *body, Node *receiver) {
  /* Keep both the public declarations and their runtime receiver until
   * the two namespace scopes have been created. */
  body->flags |= F_NAMESPACE;
  body->d = source_node(body->source, N_GET, body->start);
  body->d->a = namespace_receiver(receiver);
  body->d->b = prior;
  for (Node *item = body->items; item; item = item->next) {
    if (item->kind != N_VARIABLES || !(item->flags & F_EXPORT) || !item->items ||
        !item->items->a || item->items->a->kind != N_NAME) {
      continue;
    }
    Node *binding = item->items;
    for (Node *old = prior->items; old; old = old->next) {
      if (old->kind != N_VARIABLES || !(old->flags & F_EXPORT) || !old->items ||
          !old->items->a || old->items->a->kind != N_NAME ||
          strcmp(old->items->a->text, binding->a->text)) {
        continue;
      }
      if ((old->flags & F_NAMESPACE) && parse_class_factory(binding->b)) {
        source_diagnostic(old->source, old->items->a->start,
                          "TS2434: A namespace declaration cannot be located prior to "
                          "a class or function with which it is merged.");
      }
      if (((binding->flags & F_VAR) && parse_class_factory(old->items->b)) ||
          ((old->items->flags & F_VAR) && parse_class_factory(binding->b))) {
        duplicate_values(old->items->a, binding->a);
      }
      int nested = old->flags & item->flags & F_NAMESPACE;
      /* Duplicate class exports are diagnosed when their qualified type
       * declarations enter the same scope. Only runtime containers merge. */
      if (!nested && !(is_enum_binding(old->items) && is_enum_binding(binding))) {
        continue;
      }
      Node *target = source_node(binding->source, N_GET, binding->start);
      target->text = binding->a->text;
      target->a = namespace_receiver(receiver);
      if (nested) {
        reopen_exports(old->items->b->a->a, binding->b->a->a, target);
      }
      binding->b = namespace_assign(target, binding->b);
      break;
    }
  }
}

/* A reopened namespace adds own properties to the existing value. Keep
 * a separate function scope for private declarations in each body. */
static void merge_namespace(Scope *scope, Node *list, Node *n) {
  Node *binding = n->items;
  Symbol *previous = frontend_find(scope, binding->a->text, 0);
  if (!previous || previous->scope != scope) {
    return;
  }
  Node *decl = previous->declaration;
  if (decl->kind != N_FUNCTION && !(decl->flags & F_NAMESPACE) &&
      !(decl->kind == N_BIND && decl->b && (decl->b->flags & F_CLASS)) &&
      !is_enum_binding(decl)) {
    return;
  }
  /* Namespace value exports and own class statics occupy the same space.
   * Private locals, type-only exports and instance members do not collide. */
  Node *factory = decl->kind == N_BIND ? parse_class_factory(decl->b) : NULL;
  if (factory && factory->b) {
    for (Node *item = binding->b->a->a->items; item; item = item->next) {
      if (!(item->flags & F_EXPORT)) {
        continue;
      }
      Node *value = item->kind == N_VARIABLES  ? item->items
                    : item->kind == N_FUNCTION ? item
                                               : NULL;
      for (; value; value = value == item ? NULL : value->next) {
        Node *name = value->kind == N_BIND ? value->a : value;
        for (Node *field = factory->b->items; name->text && field;
             field = field->next) {
          if (field->text && !strcmp(field->text, name->text)) {
            duplicate_values(field, name);
          }
        }
      }
    }
  }
  if (decl->flags & F_NAMESPACE) {
    Node *receiver = source_node(n->source, N_NAME, n->start);
    receiver->text = binding->a->text;
    Node *body = binding->b->a->a;
    reopen_exports(decl->b->a->a, body, receiver);
    /* Reopenings are lowered to Object.assign calls as we walk the block.
     * Each earlier factory contributes its own set of public declarations. */
    for (Node *prior = list; prior != n; prior = prior->next) {
      if (prior->kind != N_EXPR || !(prior->flags & F_NAMESPACE)) {
        continue;
      }
      Node *target = prior->a->items;
      if (!target || target->kind != N_NAME || strcmp(target->text, receiver->text)) {
        continue;
      }
      Node *call = target->next;
      if (!call || call->kind != N_CALL || !call->a || call->a->kind != N_FUNCTION) {
        continue;
      }
      Node *link = source_node(n->source, N_GET, n->start);
      link->a = namespace_receiver(receiver);
      link->b = call->a->a;
      link->next = body->d;
      body->d = link;
    }
  }
  decl->flags |= n->flags & F_EXPORT;
  n->kind = N_EXPR;
  n->items = NULL;
  n->a = namespace_assign(binding->a, binding->b);
}

static void predeclare(Frontend *f, SourceModule *m, Scope *scope, Node *list,
                       int global) {
  for (Node *n = list; n; n = n->next) {
    n->scope = scope;
    if (n->kind == N_VARIABLES && (n->flags & F_NAMESPACE)) {
      merge_namespace(scope, list, n);
    }
    if (n->kind == N_VARIABLES && !(n->flags & F_VAR)) {
      Node *single = n->items;
      if (single && !single->next && single->kind == N_BIND &&
          is_enum_binding(single)) {
        Symbol *previous = frontend_find(scope, single->a->text, 0);
        Node *decl =
            previous && previous->scope == scope ? previous->declaration : NULL;
        if (decl && decl->kind == N_BIND && (decl->flags & F_NAMESPACE) &&
            !(decl->b && (decl->b->flags & F_CLASS))) {
          /* An enum reopened after its namespace assigns the members onto
           * the shared value. The checker takes the merged properties. */
          decl->flags |= n->flags & F_EXPORT;
          n->kind = N_EXPR;
          n->items = NULL;
          n->flags |= F_NAMESPACE;
          Node *call = n->a = source_node(n->source, N_CALL, n->start);
          call->a = source_node(n->source, N_GET, n->start);
          call->a->text = "assign";
          call->a->a = source_node(n->source, N_NAME, n->start);
          call->a->a->text = "Object";
          call->items = single->a;
          call->items->next = single->b;
          continue;
        }
      }
      for (Node *b = n->items; b; b = b->next) {
        b->scope = scope;
        b->flags |= n->flags;
        pattern(f, m, scope, b->a, b, global);
        Node *factory = parse_class_factory(b->b);
        if (factory && b->a->kind == N_NAME) {
          Node *instance = source_node(n->source, N_TYPE, n->start);
          instance->text = b->a->text;
          instance->annotation = factory->annotation;
          instance->type_parameters = factory->type_parameters;
          instance->d = b->d;
          instance->flags = n->flags;
          /* F_TEMPLATE marks a class instance type declaration, so a same-name
           * interface merges with the class instead of duplicating it. */
          instance->flags |= F_TEMPLATE;
          Symbol *type = frontend_declare(f, scope, instance->text, instance, 1);
          /* Retain the name of the class shape for recursive signatures. */
          if (instance->annotation && (instance->annotation->flags & F_CLASS)) {
            instance->annotation->symbol = type;
          }
        }
      }
    } else if (n->kind == N_FUNCTION) {
      const char *name = n->text ? n->text : "default";
      /* FunctionDeclarationInstantiation selects the last declaration and
       * shares its cell with var and parameter declarations of the same name.
       * Module and block declarations remain lexical. */
      Symbol *existing = frontend_find(scope, name, 0);
      if (frontend_javascript(m) && scope->owner && scope->owner->kind == N_FUNCTION &&
          existing && existing->scope == scope &&
          (existing->declaration->kind == N_FUNCTION ||
           existing->declaration->kind == N_PARAM ||
           (existing->declaration->flags & F_VAR))) {
        n->symbol = existing;
        existing->declaration = n;
        continue;
      }
      if (!frontend_javascript(m) && existing && existing->scope == scope &&
          existing->declaration->kind == N_FUNCTION && existing->declaration != n) {
        Node *first = existing->declaration;
        source_diagnostic(first->source, first->name_start,
                          "TS2393: Duplicate function implementation.");
        source_diagnostic(n->source, n->name_start,
                          "TS2393: Duplicate function implementation.");
        n->symbol = frontend_declare(f, frontend_scope(f, scope, NULL), name, n, 0);
        continue;
      }
      if (!frontend_javascript(m) && existing && existing->scope == scope &&
          existing->declaration->kind == N_BIND &&
          (existing->declaration->flags & F_VAR)) {
        duplicate_values(bound_name(existing->declaration->a, name), n);
        n->symbol = frontend_declare(f, frontend_scope(f, scope, NULL), name, n, 0);
        continue;
      }
      Symbol *s = frontend_declare(f, scope, name, n, 0);
      n->symbol = s;
      if (global) {
        declare_global(f, m, s);
      }
      if ((n->flags & F_DEFAULT) && strcmp(name, "default")) {
        Symbol *alias = frontend_declare(f, scope, "default", n, 0);
        alias->alias = s;
      }
    } else if (n->kind == N_EMPTY && (n->flags & F_FUNCTION_SIGNATURE) && n->a) {
      Node *binding = n->a;
      binding->scope = scope;
      pattern(f, m, scope, binding->a, binding, global);
      n->symbol = binding->a->symbol;
    } else if (n->kind == N_EMPTY && (n->flags & F_NAMESPACE)) {
      Symbol *previous = frontend_find(scope, n->text, SYMBOL_NAMESPACE);
      if (!previous || previous->scope != scope) {
        frontend_declare(f, scope, n->text, n, SYMBOL_NAMESPACE);
      }
    } else if (n->kind == N_TYPE || n->kind == N_INTERFACE) {
      if (!n->symbol) {
        n->symbol = frontend_declare(f, scope, n->text, n, 1);
      }
    } else if (global && n->kind == N_EXPORT && (n->flags & F_DEFAULT)) {
      Symbol *s = frontend_declare(f, scope, "default", n, 0);
      declare_global(f, m, s);
      n->symbol = s;
    }
  }
}

static void block(Frontend *f, SourceModule *m, Scope *scope, Node *node, int global) {
  node->scope = scope;
  if (global || (scope->owner && scope->owner->kind == N_FUNCTION)) {
    hoist_variables(f, m, scope, node, global);
  }
  predeclare(f, m, scope, node->items, global);
  /* Type-only namespaces have no earlier factory to reopen. Bring the
   * enclosing scope's qualified exports into each nested namespace one
   * component at a time, keeping private declarations local. */
  if ((node->flags & F_NAMESPACE) && node->a && scope->parent) {
    const char *name = node->a->text;
    size_t length = strlen(name);
    for (Symbol *s = scope->parent->symbols; s; s = s->next) {
      if (s->is_type != 1 || !s->declaration ||
          !(s->declaration->flags & F_NAMESPACE) || strncmp(s->name, name, length) ||
          s->name[length] != '.') {
        continue;
      }
      const char *member = s->name + length + 1;
      Symbol *local = frontend_find(scope, member, 1);
      if (!local || local->scope != scope) {
        frontend_declare(f, scope, member, s->declaration, 1)->alias =
            frontend_resolve(s);
      }
    }
  }
  while ((node->flags & F_NAMESPACE) && node->d) {
    Node *receiver = node->d->a, *body = node->d->b;
    node->d = node->d->next;
    if (!body || !body->scope) {
      continue;
    }
    Scope *prior = body->scope;
    /* The namespace factory returns exactly its public value bindings.
     * Resolve an unqualified use to the live member, including writes from
     * nested functions. A local declaration takes lexical precedence. */
    Node *exports = body->items;
    while (exports && exports->next) {
      exports = exports->next;
    }
    if (exports && exports->kind == N_RETURN && exports->a &&
        exports->a->kind == N_OBJECT) {
      bind_node(f, m, scope->parent, receiver);
      for (Node *field = exports->a->items; field; field = field->next) {
        if (!field->text) {
          continue;
        }
        Symbol *local = frontend_find(scope, field->text, 0);
        if (local && local->scope == scope) {
          continue;
        }
        Node *member = source_node(field->source, N_GET, field->start);
        member->flags = F_NAMESPACE;
        member->text = field->text;
        member->a = receiver;
        frontend_declare(f, scope, member->text, member, 0);
      }
    }
    for (Symbol *s = prior->symbols; s; s = s->next) {
      if (s->is_type != 1 || !s->declaration || !(s->declaration->flags & F_EXPORT)) {
        continue;
      }
      Symbol *local = frontend_find(scope, s->name, 1);
      if (!local || local->scope != scope) {
        frontend_declare(f, scope, s->name, s->declaration, 1)->alias =
            frontend_resolve(s);
      }
    }
  }
  for (Node *n = node->items; n; n = n->next) {
    bind_node(f, m, scope, n);
  }
}

/* Defaults execute left to right. A nested function closes over the same
 * bindings but does not read them until it is called. */
static void check_default_reference(Node *target, Node *value, unsigned depth) {
  if (!value || depth > 512 || value->kind == N_FUNCTION) {
    return;
  }
  if (value->kind == N_NAME && value->symbol) {
    Node *decl = value->symbol->declaration;
    if (!decl || (decl->kind != N_PARAM && decl->kind != N_BIND) ||
        (decl->flags & F_VAR) || !decl->a) {
      return;
    }
    /* A later declaration in an enclosing function is not in the default's
     * temporal dead zone. It may be initialized by the time of the call. */
    if (value->symbol->scope != target->scope) {
      return;
    }
    Node *name = bound_name(decl->a, value->text);
    if (!name || name->source != target->source || name->start < target->start) {
      return;
    }
    int self = bound_name(target, value->text) == name;
    int contextual_any = decl->kind == N_BIND && decl->b && decl->b->kind == N_CAST &&
                         decl->b->annotation &&
                         decl->b->annotation->kind == N_TYPE_NAME &&
                         !strcmp(decl->b->annotation->text, "any");
    /* Simple parameter defaults are checked together for cycles below. */
    int parameter_default = decl->kind == N_PARAM && decl->b && decl->a->kind == N_NAME;
    if (self && !parameter_default && !decl->annotation && !contextual_any) {
      source_diagnostic(name->source, name->start,
                        "TS7022: '%s' implicitly has type 'any' because it references "
                        "itself in its initializer.",
                        name->text);
    }
    if (decl->kind == N_PARAM) {
      source_diagnostic(value->source, value->start,
                        self ? "TS2372: Parameter '%s' cannot reference itself."
                             : "TS2373: Parameter initializer cannot reference "
                               "identifier '%s' declared after it.",
                        name->text);
    } else {
      source_diagnostic(
          value->source, value->start,
          "TS2448: Block-scoped variable '%s' used before its declaration.",
          name->text);
    }
    return;
  }
  check_default_reference(target, value->a, depth + 1);
  check_default_reference(target, value->b, depth + 1);
  check_default_reference(target, value->c, depth + 1);
  for (Node *item = value->items; item; item = item->next) {
    check_default_reference(target, item, depth + 1);
  }
}

/* Defaults are bound before the body is declared. A later inference pass
 * must not pick up body locals for names that were unresolved at that point.
 * An outer binding, including one captured by a closure, is already fixed. */
static void default_scope_references(Frontend *f, Scope *scope, Node *value, int nested,
                                     unsigned depth) {
  if (!value || depth > 512) {
    return;
  }
  if (value->kind == N_NAME && !value->symbol) {
    Symbol *local = frontend_find(scope, value->text, 0);
    Node *decl = local && local->scope == scope ? local->declaration : NULL;
    if (decl && decl->kind == N_FUNCTION && !nested) {
      source_diagnostic(value->source, value->start,
                        "TS2373: Parameter initializer cannot reference identifier "
                        "'%s' declared after it.",
                        value->text);
    } else if (decl && decl->kind == N_BIND && decl->start > value->start &&
               strcmp(value->text, "this") && strcmp(value->text, "super")) {
      source_diagnostic(value->source, value->start, "TS2304: Cannot find name '%s'.",
                        value->text);
      /* Preserve the failed lookup through checking without introducing a
       * declaration into either the parameter or the body scope. */
      value->symbol = frontend_declare(f, frontend_scope(f, scope->parent, NULL),
                                       value->text, value, 0);
      value->symbol->type = frontend_primitive(f, TYPE_ANY);
    }
    return;
  }
  nested |= value->kind == N_FUNCTION;
  default_scope_references(f, scope, value->a, nested, depth + 1);
  default_scope_references(f, scope, value->b, nested, depth + 1);
  default_scope_references(f, scope, value->c, nested, depth + 1);
  default_scope_references(f, scope, value->d, nested, depth + 1);
  for (Node *part = value->items; part; part = part->next) {
    default_scope_references(f, scope, part, nested, depth + 1);
  }
}

/* A default can depend on the inferred type of another parameter. Merely
 * capturing a later parameter is legal. A call to a function-valued default
 * does depend on its inferred return expressions, independently of when
 * its body will execute. Only declarations on the cycle need a diagnostic. */
typedef struct DefaultInference {
  Node *param, *function;
  struct DefaultInference *next, *caller;
  int active, complete;
} DefaultInference;

static void default_inference(DefaultInference *, DefaultInference *,
                              DefaultInference *, unsigned);

static DefaultInference *default_dependency(DefaultInference *list, Node *value) {
  if (!value || value->kind != N_NAME || !value->symbol ||
      !value->symbol->declaration || value->symbol->declaration->kind != N_PARAM) {
    return NULL;
  }
  for (DefaultInference *d = list; d; d = d->next) {
    if (d->param == value->symbol->declaration) {
      return d;
    }
  }
  return NULL;
}

static void default_dependencies(DefaultInference *list, DefaultInference *current,
                                 Node *value, int returns, unsigned depth) {
  if (!value || depth > 512 || value->kind == N_FUNCTION) {
    return;
  }
  /* Assertions and void have a known type independent of the operand. */
  if ((value->kind == N_CAST && value->text && !strcmp(value->text, "as") &&
       !(value->annotation && value->annotation->kind == N_TYPE_NAME &&
         !strcmp(value->annotation->text, "const"))) ||
      (value->kind == N_UNARY && !strcmp(value->text, "void"))) {
    return;
  }
  if (value->kind == N_RETURN) {
    returns = 0;
  }
  if (!returns && value->kind == N_NAME) {
    DefaultInference *next = default_dependency(list, value);
    if (next && !next->function) {
      default_inference(list, next, current, depth + 1);
    }
    return;
  }
  if (!returns && value->kind == N_CALL) {
    DefaultInference *callee = default_dependency(list, value->a);
    /* Each alias consumes a link. Stop on a cycle of non-callable defaults. */
    for (DefaultInference *step = list; callee && !callee->function && step;
         step = step->next) {
      callee = default_dependency(list, callee->param->b);
    }
    if (callee && callee->function) {
      default_inference(list, callee, current, depth + 1);
    }
  }
  default_dependencies(list, current, value->a, returns, depth + 1);
  default_dependencies(list, current, value->b, returns, depth + 1);
  default_dependencies(list, current, value->c, returns, depth + 1);
  default_dependencies(list, current, value->d, returns, depth + 1);
  for (Node *part = value->items; part; part = part->next) {
    default_dependencies(list, current, part, returns, depth + 1);
  }
}

static void default_inference(DefaultInference *list, DefaultInference *d,
                              DefaultInference *caller, unsigned depth) {
  if (d->complete || depth > 512) {
    return;
  }
  if (d->active) {
    /* A block containing only recursive returns can infer never. An
     * expression-bodied arrow still needs the type of its expression. */
    if (caller == d && d->function && d->function->a->kind == N_BLOCK) {
      return;
    }
    for (DefaultInference *part = caller; part; part = part->caller) {
      Node *fn = part->function;
      if (fn) {
        source_diagnostic(
            fn->source, fn->text ? fn->name_start : fn->start,
            fn->text ? "TS7023: '%s' implicitly has return type 'any' because it is "
                       "referenced in its own return expression."
                     : "TS7024: Function implicitly has return type 'any' because it "
                       "is referenced in its own return expression.",
            fn->text);
      } else {
        Node *name = part->param->a;
        source_diagnostic(name->source, name->start,
                          "TS7022: '%s' implicitly has type 'any' because it "
                          "references itself in its initializer.",
                          name->text);
      }
      if (part == d) {
        break;
      }
    }
    return;
  }
  d->active = 1;
  d->caller = caller;
  Node *value = d->function ? d->function->a : d->param->b;
  default_dependencies(list, d, value, d->function && value->kind == N_BLOCK,
                       depth + 1);
  d->active = 0;
  d->complete = 1;
}

static void check_parameter_defaults(Frontend *f, Scope *scope, Node *params) {
  DefaultInference *list = NULL;
  for (Node *p = params; p; p = p->next) {
    if (!p->b) {
      continue;
    }
    default_scope_references(f, scope, p->b, 0, 0);
    if (p->annotation || p->a->kind != N_NAME) {
      continue;
    }
    Node *value = p->b;
    /* A named function expression is wrapped in a scope for its own name. */
    if (value->kind == N_CALL && value->name_start && value->a &&
        value->a->kind == N_FUNCTION && value->a->a && value->a->a->kind == N_BLOCK &&
        value->a->a->items && value->a->a->items->kind == N_FUNCTION) {
      value = value->a->a->items;
    }
    Node *fn = value->kind == N_FUNCTION ? value : NULL;
    if (fn && (fn->annotation || !fn->a)) {
      continue;
    }
    DefaultInference *d = source_alloc(&f->arena, sizeof *d);
    d->param = p;
    d->function = fn;
    d->next = list;
    list = d;
  }
  for (DefaultInference *d = list; d; d = d->next) {
    default_inference(list, d, NULL, 0);
  }
}

/* A computed key or default initializer is evaluated in the declaration's
 * lexical scope, after all the pattern's names have been declared. */
static void bind_defaults(Frontend *f, SourceModule *m, Scope *scope, Node *target) {
  if (target->kind == N_NAME) {
    return;
  }
  for (Node *item = target->items; item; item = item->next) {
    if (item->kind != N_EMPTY) {
      bind_node(f, m, scope, item->c);
      bind_node(f, m, scope, item->b);
      if (item->b && !frontend_javascript(m)) {
        check_default_reference(item->a, item->b, 0);
      }
      bind_defaults(f, m, scope, item->a);
    }
  }
}

static void declare_export(Frontend *f, Scope *scope, Node *n, Node *e, Symbol *s) {
  if (strcmp(e->a->text, s->name)) {
    e->symbol = frontend_declare(f, scope, e->a->text, n, s->is_type);
    e->symbol->alias = s;
  } else {
    e->symbol = s;
    s->declaration->flags |= F_EXPORT;
  }
}

// Publish local declarations before traversing import edges. Slots are
// allocated in dependency order once the entire local scope is known.
void frontend_declare_javascript(Frontend *f, SourceModule *m) {
  hoist_variables(f, m, m->scope, m->tree, 1);
  predeclare(f, m, m->scope, m->tree->items, 1);
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind != N_EXPORT || (n->flags & (F_TYPE_ONLY | F_DEFAULT))) {
      continue;
    }
    for (Node *e = n->items; e; e = e->next) {
      Symbol *s = frontend_find(m->scope, e->text, 0);
      if (s && s->scope == m->scope) {
        declare_export(f, m->scope, n, e, s);
      }
    }
  }
  /* Export clauses name each binding once. Type-only re-exports carry their
   * module specifier in text and bind against the source module instead. */
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind != N_EXPORT || (n->flags & (F_TYPE_ONLY | F_DEFAULT)) || n->text) {
      continue;
    }
    for (Node *e = n->items; e; e = e->next) {
      const char *name = e->a && e->a->text ? e->a->text : e->text;
      if (!name) {
        continue;
      }
      int duplicate = 0;
      for (Node *p = e->next; p && !duplicate; p = p->next) {
        const char *other = p->a && p->a->text ? p->a->text : p->text;
        duplicate = other && !strcmp(other, name);
      }
      for (Node *c = m->tree->items; c != n && !duplicate; c = c->next) {
        if (c->kind != N_EXPORT || (c->flags & (F_TYPE_ONLY | F_DEFAULT)) || c->text) {
          continue;
        }
        for (Node *p = c->items; p; p = p->next) {
          const char *other = p->a && p->a->text ? p->a->text : p->text;
          if (other && !strcmp(other, name)) {
            duplicate = 1;
            break;
          }
        }
      }
      if (duplicate) {
        source_error(e->source, e->start, "TS2300: Duplicate identifier '%s'.", name);
      }
    }
  }
}

/* Resolve candidate receivers by binding, not by spelling. A call can
 * precede its function declaration, so check the parameter after binding. */
static void bind_import_receiver(Frontend *f, SourceModule *m, Node *call) {
  Node *callee = call->a, *arg = call->items;
  if (!arg) {
    return;
  }
  if (callee->kind == N_NAME && !strcmp(callee->text, "import") &&
      arg->kind == N_NAME && !strcmp(arg->text, "this") && arg->symbol &&
      arg->symbol->declaration && arg->symbol->declaration->kind == N_PARAM) {
    arg->symbol->declaration->flags |= F_IMPORT_RECEIVER;
  }
  if (callee->kind != N_GET ||
      (strcmp(callee->text, "call") && strcmp(callee->text, "apply") &&
       strcmp(callee->text, "bind")) ||
      arg->kind != N_STRING || !frontend_relative_script(arg->text)) {
    return;
  }
  Node *fn = callee->a;
  if (fn->kind == N_NAME && fn->symbol) {
    fn = fn->symbol->declaration;
  }
  if (fn && fn->kind == N_FUNCTION && fn->source == m->tree->source) {
    ReceiverImport *entry = source_alloc(&f->arena, sizeof *entry);
    *entry = (ReceiverImport){fn, arg, m->receiver_imports};
    m->receiver_imports = entry;
  }
}

static void bind_node(Frontend *f, SourceModule *m, Scope *scope, Node *n) {
  if (!n) {
    return;
  }
  if ((n->kind == N_EXPR || n->kind == N_VARIABLES) && n->declaring_class) {
    scope = frontend_field_scope(f, scope, n);
  }
  n->scope = scope;
  switch (n->kind) {
  case N_BLOCK:
    block(f, m, frontend_scope(f, scope, n), n, 0);
    return;
  case N_TYPE:
  case N_INTERFACE:
  case N_IMPORT:
    return;
  case N_FUNCTION: {
    if (n->flags & F_CLASS) {
      /* Recovered overload declarations have no emitted key binding, but
       * their computed names still resolve in the class's enclosing scope. */
      for (int i = 0; i < 2; i++) {
        Node *members = i ? n->b : n->annotation;
        for (Node *member = members ? members->items : NULL; member;
             member = member->next) {
          if (member->flags & F_TYPE_ONLY) {
            bind_node(f, m, scope, member->d);
          }
        }
      }
    }
    Scope *child = frontend_scope(f, scope, n);
    n->scope = child;
    Node *receiver = parse_class_receiver(n);
    if (receiver) {
      Node *binding = receiver->items;
      binding->scope = child;
      binding->flags |= receiver->flags;
      pattern(f, m, child, binding->a, binding, 0);
    }
    for (Node *p = n->items; p; p = p->next) {
      if ((m->tree->flags & F_WEB_SCRIPT) && !p->annotation) {
        p->annotation = source_node(p->source, N_TYPE_NAME, p->start);
        p->annotation->text = "any";
      }
      p->scope = child;
      pattern(f, m, child, p->a, p, 0);
    }
    for (Node *p = n->items; p; p = p->next) {
      bind_defaults(f, m, child, p->a);
      bind_node(f, m, child, p->b);
      if (p->b && !frontend_javascript(m)) {
        check_default_reference(p->a, p->b, 0);
      }
    }
    if (n->a->kind == N_BLOCK) {
      block(f, m, child, n->a, 0);
    } else {
      bind_node(f, m, child, n->a);
    }
    if (!frontend_javascript(m)) {
      check_parameter_defaults(f, child, n->items);
    }
    return;
  }
  case N_VARIABLES:
    for (Node *b = n->items; b; b = b->next) {
      if (n->flags & F_VAR) {
        b->scope = scope;
        bind_var_pattern(scope, b->a);
      }
      bind_defaults(f, m, scope, b->a);
      bind_node(f, m, scope, b->b);
    }
    return;
  case N_TRY: {
    bind_node(f, m, scope, n->a);
    if (n->c) {
      Scope *child = frontend_scope(f, scope, n->c);
      if (n->b) {
        n->b->scope = child;
        pattern(f, m, child, n->b, n, 0);
        bind_defaults(f, m, child, n->b);
      }
      block(f, m, child, n->c, 0);
    }
    bind_node(f, m, scope, n->d);
    return;
  }
  case N_FOR_OF:
  case N_FOR_IN:
  case N_FOR: {
    Scope *child = frontend_scope(f, scope, n);
    n->scope = child;
    if (n->a && n->a->kind == N_VARIABLES) {
      predeclare(f, m, child, n->a, 0);
    }
    bind_node(f, m, child, n->a);
    bind_node(f, m, child, n->b);
    bind_node(f, m, child, n->c);
    bind_node(f, m, child, n->d);
    return;
  }
  case N_EXPORT:
    if (n->flags & F_TYPE_ONLY) {
      return;
    }
    if (n->flags & F_DEFAULT) {
      bind_node(f, m, scope, n->a);
    } else {
      for (Node *e = n->items; e; e = e->next) {
        if (e->symbol) {
          continue;
        }
        Symbol *s = frontend_find(scope, e->text, 0);
        if (!s) {
          s = frontend_find(scope, e->text, 1);
        }
        if ((n->flags & F_AMBIENT) && !frontend_javascript_source(&m->source) &&
            (!s || s->scope != scope)) {
          if (s) {
            source_diagnostic(e->source, e->start,
                              "TS2661: Cannot export '%s'. Only local declarations can "
                              "be exported from a module.",
                              e->text);
          } else if (e->a && !strcmp(e->text, e->a->text)) {
            source_diagnostic(e->source, e->start,
                              "TS2303: Circular definition of import alias '%s'.",
                              e->text);
          } else {
            source_diagnostic(e->source, e->start, "TS2304: Cannot find name '%s'.",
                              e->text);
          }
          continue;
        }
        if (!s) {
          source_error(e->source, e->start, "unknown export %s", e->text);
        } else if (s->scope != scope && frontend_javascript_source(&m->source)) {
          source_error(
              e->source, e->start,
              "TS1199: '%s' refers to a global; only local declarations can be "
              "exported from a module.",
              e->text);
        }
        declare_export(f, scope, n, e, s);
      }
    }
    return;
  case N_GET:
    if (m->script && !strcmp(n->text, "meta") && n->a->kind == N_NAME &&
        !strcmp(n->a->text, "import")) {
      n->kind = N_NAME;
      n->text = "[[import.meta]]";
      n->a = NULL;
      bind_node(f, m, scope, n);
      return;
    }
    break;
  case N_BINARY:
    if (parse_assignment_operator(n->text)) {
      writable_global(f, m, scope, n->a);
    }
    break;
  case N_POSTFIX:
  case N_UNARY:
    if (!strcmp(n->text, "++") || !strcmp(n->text, "--") ||
        (!strcmp(n->text, "delete") &&
         (n->a->kind == N_GET || n->a->kind == N_INDEX))) {
      writable_global(f, m, scope, n->a);
    }
    break;
  case N_CALL:
    if (n->a->kind == N_NAME && !strcmp(n->a->text, "eval") && n->items &&
        n->items->kind == N_BINARY && !n->items->next && frontend_javascript(m) &&
        !m->script &&
        frontend_find(scope, "eval", 0) == frontend_find(f->builtins, "eval", 0)) {
      Node *source = constant_script(n->items);
      if (source) {
        n->items = source;
      }
    }
    if (bind_literal_call(f, m, scope, n, 0)) {
      return;
    }
    if (m->script && n->a->kind == N_NAME) {
      frontend_script_call(f, m, n);
    }
    break;
  case N_JSX:
    bind_node(f, m, scope, n->b);
    for (Node *child = n->a; child; child = child->next) {
      bind_node(f, m, scope, child);
    }
    for (Node *prop = n->items; prop; prop = prop->next) {
      bind_node(f, m, scope, prop);
    }
    return;
  case N_NAME:
    if (!strcmp(n->text, "[[DisposableStack]]") ||
        !strcmp(n->text, "[[AsyncDisposableStack]]")) {
      /* A local binding cannot shadow the intrinsic used by a declaration. */
      const char *name = !strcmp(n->text, "[[DisposableStack]]")
                             ? "DisposableStack"
                             : "AsyncDisposableStack";
      n->symbol = frontend_find(f->builtins, name, 0);
      return;
    }
    n->symbol = frontend_find(scope, n->text, 0);
    if (n->symbol && n->symbol->declaration && n->symbol->declaration->kind == N_GET &&
        (n->symbol->declaration->flags & F_NAMESPACE)) {
      Node *receiver = n->symbol->declaration->a;
      n->kind = N_GET;
      n->name_start = n->start;
      n->symbol = NULL;
      n->a = namespace_receiver(receiver);
      for (Node *part = n->a; part; part = part->a, receiver = receiver->a) {
        part->symbol = receiver->symbol;
        part->scope = scope;
        part->start = n->start;
      }
      return;
    }
    if (!strcmp(n->text, "this")) {
      // Arrows retain the nearest ordinary function's hidden receiver.
      for (Scope *owner = scope; owner; owner = owner->parent) {
        if (n->symbol && owner == n->symbol->scope) {
          break;
        }
        Node *fn = owner->owner;
        if (fn && fn->kind == N_FUNCTION && !(fn->flags & F_ARROW)) {
          /* A typed ordinary function can receive its this type from its
           * context. Keep the implicit parameter distinct from source text. */
          if (!frontend_javascript(m) &&
              (!(fn->flags & F_ORDINARY_FUNCTION) || (fn->flags & F_NEW_TARGET))) {
            break;
          }
          if (fn->flags & F_NEW_TARGET) {
            source_error(n->source, n->start, "cannot combine this and new.target");
          }
          Node *param = source_node(n->source, N_PARAM, n->start);
          param->scope = owner;
          param->a = source_node(n->source, N_NAME, n->start);
          param->a->text = "this";
          if (frontend_javascript(m)) {
            param->annotation = source_node(n->source, N_TYPE_NAME, n->start);
            param->annotation->text = "any";
          } else {
            param->start = fn->start;
          }
          param->next = fn->items;
          fn->items = param;
          pattern(f, m, owner, param->a, param, 0);
          n->symbol = param->a->symbol;
          break;
        }
      }
      // ES modules have no top-level receiver. For a website the host
      // distinguishes module scripts from classic scripts at link time.
      if (!n->symbol && !m->script && frontend_javascript(m)) {
        n->kind = N_UNDEFINED;
        return;
      }
    }
    if (!strcmp(n->text, "arguments")) {
      for (Scope *owner = scope; owner; owner = owner->parent) {
        if (n->symbol && owner == n->symbol->scope) {
          break;
        }
        if (owner->owner && owner->owner->kind == N_FUNCTION &&
            !(owner->owner->flags & F_ARROW)) {
          n->symbol = frontend_declare(f, owner, "arguments", owner->owner, 0);
          n->symbol->type = frontend_arguments(f);
          break;
        }
      }
    }
    if (!n->symbol && frontend_javascript(m) && !m->script &&
        strcmp(n->text, "super")) {
      /* A missing name fails at GetValue, which may be skipped or caught. */
      n->type = frontend_primitive(f, TYPE_ANY);
    }
    if (m->script && !n->symbol) {
      // A free name can be declared by another classic script in this
      // document. Its slot is resolved in the document's global environment.
      Symbol *ref = frontend_declare(f, m->scope, n->text, n, 0);
      ref->module = m;
      ref->slot = f->runtime->program.modules[m->index].slots++;
      ref->type = frontend_primitive(f, TYPE_ANY);
      n->symbol = ref;
    }
    if ((m->tree->flags & F_WEB_SCRIPT) && (!n->symbol || n->symbol->builtin != -1)) {
      if (!strcmp(n->text, "[[HostGlobal]]")) {
        n->symbol = frontend_find(m->scope, "globalThis", 0);
        return;
      }
      /* Script handler assignments update the live realm. Normal lexical
       * declarations (including shadowed Web APIs) retain their bindings. */
      static const char *const names[] = {"document",
                                          "close",
                                          "onmessage",
                                          "onmessageerror",
                                          "onerror",
                                          "onconnect",
                                          "onpageshow",
                                          "onpagehide",
                                          "onload",
                                          "onunload",
                                          "opener",
                                          "addEventListener",
                                          "removeEventListener",
                                          "dispatchEvent",
                                          "importScripts",
                                          "import.meta",
                                          "[[ImportSync]]",
                                          "[[ModuleExports]]",
                                          "name",
                                          "Error",
                                          "registerProcessor",
                                          "AudioWorkletProcessor",
                                          "sampleRate",
                                          "currentTime",
                                          "currentFrame"};
      int property = n->symbol && n->symbol->builtin == FRONTEND_WINDOW_MEMBER;
      for (size_t i = 0; !property && i < sizeof names / sizeof *names; i++) {
        property = !strcmp(names[i], n->text);
      }
      if (property) {
        n->kind = N_GET;
        n->symbol = NULL;
        n->a = source_node(n->source, N_NAME, n->start);
        n->a->text = "[[GlobalObject]]";
        n->a->scope = scope;
        n->a->symbol = frontend_find(scope, n->a->text, 0);
      }
    }
    return;
  default:
    break;
  }
  bind_node(f, m, scope, n->a);
  bind_node(f, m, scope, n->b);
  bind_node(f, m, scope, n->c);
  bind_node(f, m, scope, n->d);
  for (Node *item = n->items; item; item = item->next) {
    bind_node(f, m, scope, item);
  }
  if (frontend_javascript(m) && !m->script) {
    if (literal_member(n, "constructor")) {
      bind_dynamic_constructor(f, m, n);
    } else if (n->kind == N_CALL) {
      bind_import_receiver(f, m, n);
      bind_indirect_eval(f, m, n);
      bind_constructor_source(f, m, n);
    }
  }
}

/* A server declaration may expose typeof a helper without importing its
 * implementation. Keep these lexical bindings out of the module's ZX slots.
 * A subsequent runtime import binds the ordinary module scope independently. */
void frontend_bind_queries(Frontend *f, SourceModule *m) {
  Scope *scope = m->scope->queries;
  hoist_variables(f, m, scope, m->tree, 0);
  predeclare(f, m, scope, m->tree->items, 0);
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind == N_FUNCTION || n->kind == N_VARIABLES) {
      bind_node(f, m, scope, n);
    }
  }
}

void frontend_bind(Frontend *f, SourceModule *m) {
  ZxModule *module = &f->runtime->program.modules[m->index];
  for (Symbol *s = m->scope->symbols; s; s = s->next) {
    if (s->module == m && s->slot < 0 && !s->is_type) {
      s->slot = module->slots++;
    }
  }
  if (frontend_javascript(m)) {
    for (Node *n = m->tree->items; n; n = n->next) {
      bind_node(f, m, m->scope, n);
    }
    bind_node(f, m, m->scope, m->tree->d);
    if (m->scope->parent && m->scope->parent->owner == m->tree) {
      Scope *globals = m->scope->parent;
      resolve_globals(m->tree, globals);
      /* Compiled constructor bodies also see globals introduced later by
       * indirect eval. They hang off intrinsic symbols, outside the tree. */
      for (Symbol *s = globals->symbols; s; s = s->next) {
        Node *decl = s->declaration;
        if (decl->kind == N_GET &&
            (decl->flags & (F_GENERATOR | F_ASYNC | F_CONSTRUCT))) {
          resolve_globals(decl, globals);
        }
      }
    }
  } else {
    block(f, m, m->scope, m->tree, 1);
  }
}
