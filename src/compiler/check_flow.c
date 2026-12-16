#include "check.h"
#include "parser.h"
#include <string.h>

/* Only source variable declarations can evolve. Synthetic temporaries for
 * computed property names may also hold an empty array literal. */
Node *check_evolving_literal(Node *name) {
  Node *decl =
      name && name->kind == N_NAME && name->symbol ? name->symbol->declaration : NULL;
  return decl && decl->kind == N_BIND && decl->end && !decl->annotation &&
                 decl->a->kind == N_NAME && decl->b && decl->b->kind == N_ARRAY &&
                 !decl->b->items && !decl->b->b
             ? decl->b
             : NULL;
}

static int same(Node *a, Node *b) {
  if (a == b) {
    return 1;
  }
  if (!a || !b) {
    return 0;
  }
  /* A non-null assertion changes the read type, not the flow location. */
  if (a->kind == N_NON_NULL) {
    return same(a->a, b);
  }
  if (b->kind == N_NON_NULL) {
    return same(a, b->a);
  }
  if (a->kind != b->kind) {
    /* obj.key and obj["key"] denote the same flow location. */
    if (a->kind == N_INDEX && b->kind == N_GET) {
      return same(b, a);
    }
    return a->kind == N_GET && b->kind == N_INDEX && b->b->kind == N_STRING &&
           strlen(a->text) == b->b->text_length && !strcmp(a->text, b->b->text) &&
           same(a->a, b->a);
  }
  if (a->kind == N_NAME) {
    return a->symbol && b->symbol &&
           frontend_resolve(a->symbol) == frontend_resolve(b->symbol);
  }
  if (a->kind == N_GET) {
    return !strcmp(a->text, b->text) && same(a->a, b->a);
  }
  if (a->kind == N_INDEX && a->b->kind == N_NUMBER && b->b->kind == N_NUMBER) {
    return a->b->number == b->b->number && same(a->a, b->a);
  }
  if (a->kind == N_INDEX && a->b->kind == N_NAME && b->b->kind == N_NAME) {
    return a->b->symbol && same(a->b, b->b) && same(a->a, b->a);
  }
  if (a->kind == N_INDEX && a->b->kind == N_STRING && b->b->kind == N_STRING) {
    return a->b->text_length == b->b->text_length &&
           !memcmp(a->b->text, b->b->text, a->b->text_length) && same(a->a, b->a);
  }
  return 0;
}

/* An if or conditional may deliberately guard a callable that the true
 * branch then uses. Compare bound references, including member receivers,
 * so shadowed names and unrelated properties do not hide an unused test. */
static int branch_uses(Node *n, Node *reference) {
  if (!n || n->kind >= N_TYPE_NAME || n->kind == N_TYPE || n->kind == N_INTERFACE) {
    return 0;
  }
  if (same(n, reference)) {
    return 1;
  }
  for (Node *item = n->items; item; item = item->next) {
    if (branch_uses(item, reference)) {
      return 1;
    }
  }
  return branch_uses(n->a, reference) || branch_uses(n->b, reference) ||
         branch_uses(n->c, reference) || branch_uses(n->d, reference);
}

void check_callable_condition(Node *branch, Type *test) {
  Node *condition = branch->a;
  if (test->kind == ZX_FUNCTION &&
      (condition->kind == N_NAME || condition->kind == N_GET) &&
      !branch_uses(branch->b, condition)) {
    source_diagnostic(
        branch->source, branch->name_start,
        "TS2774: This condition is always true since this function is always defined.");
  }
}

/* A closure can keep a local's narrowing after its last assignment. Track
 * writes by bound symbol, including destructuring and compound updates. */
typedef struct FlowWrite {
  Symbol *symbol;
  size_t last;
  struct FlowWrite *next;
} FlowWrite;

static Scope *enclosing_function(Scope *scope) {
  while (scope && (!scope->owner || scope->owner->kind != N_FUNCTION)) {
    scope = scope->parent;
  }
  return scope;
}

static void record_write(Check *c, Node *target) {
  target = frontend_reference(target);
  if (!target) {
    return;
  }
  if (target->kind == N_ARRAY || target->kind == N_OBJECT) {
    for (Node *b = target->items; b; b = b->next) {
      if (b->kind == N_BIND) {
        record_write(c, b->a);
      }
    }
    return;
  }
  Symbol *s = target->kind == N_NAME ? target->symbol : NULL;
  Node *decl = s ? s->declaration : NULL;
  if (!decl || (decl->kind != N_PARAM && decl->kind != N_TRY &&
                (decl->kind != N_BIND || (decl->flags & (F_CONST | F_VAR))))) {
    return;
  }
  /* A nested writer can run at any time after its creation. */
  FlowWrite *write = source_alloc(&c->frontend->arena, sizeof *write);
  *write = (FlowWrite){s,
                       enclosing_function(s->scope) == enclosing_function(target->scope)
                           ? target->start
                           : SIZE_MAX,
                       c->writes};
  c->writes = write;
}

/* Function bodies are checked after their enclosing statements. Record
 * the member declarations now so a returned function already exposes the
 * properties assigned in its body. A merged namespace can declare the
 * type of a property even after an earlier assignment to that property. */
static void collect_function_member(Check *c, Node *owner, Node *target, Node *value) {
  Symbol *symbol =
      owner && owner->kind == N_NAME ? frontend_resolve(owner->symbol) : NULL;
  Node *decl = symbol ? symbol->declaration : NULL;
  Node *fn = decl && decl->kind == N_BIND && !decl->annotation ? decl->b : decl;
  if (!fn || fn->kind != N_FUNCTION || (fn->flags & (F_CLASS | F_AMBIENT)) ||
      decl->source != target->source) {
    return;
  }
  FunctionMember *member = source_alloc(&c->frontend->arena, sizeof *member);
  *member = (FunctionMember){fn, target, value, c->function_members};
  c->function_members = member;
}

/* A write in a branch or loop cannot be treated as final until the whole
 * statement has completed. Statement nodes need not carry an end offset, so
 * compute the last enclosed source position during the same traversal. */
static size_t collect_writes(Check *c, Node *n) {
  if (!n || n->kind >= N_TYPE_NAME || n->kind == N_TYPE || n->kind == N_INTERFACE) {
    return 0;
  }
  FlowWrite *base = c->writes;
  if (n->kind == N_BINARY && !strcmp(n->text, "=") && n->a->kind == N_GET) {
    collect_function_member(c, n->a->a, n->a, n->b);
  } else if (n->kind == N_EXPR && (n->flags & F_NAMESPACE)) {
    Node *owner = n->a->items;
    Node *init = owner ? owner->next : NULL;
    Node *fn = init && init->kind == N_CALL ? init->a : NULL;
    Node *body = fn && fn->kind == N_FUNCTION ? fn->a : NULL;
    for (Node *item = body ? body->items : NULL; item; item = item->next) {
      if (item->kind == N_VARIABLES && (item->flags & F_EXPORT)) {
        for (Node *b = item->items; b; b = b->next) {
          if (b->a->kind == N_NAME) {
            collect_function_member(c, owner, b->a, b);
          }
        }
      }
    }
  }
  if ((n->kind == N_BINARY && parse_assignment_operator(n->text)) ||
      ((n->kind == N_UNARY || n->kind == N_POSTFIX) &&
       (!strcmp(n->text, "++") || !strcmp(n->text, "--")))) {
    record_write(c, n->a);
  }
  size_t last = n->start;
  Node *children[] = {n->a, n->b, n->c, n->d};
  for (size_t i = 0; i < 4; i++) {
    size_t pos = collect_writes(c, children[i]);
    if (pos > last) {
      last = pos;
    }
  }
  for (Node *item = n->items; item; item = item->next) {
    size_t pos = collect_writes(c, item);
    if (pos > last) {
      last = pos;
    }
  }
  if (n->kind == N_EXPR || n->kind == N_VARIABLES || n->kind == N_IF ||
      n->kind == N_SWITCH || n->kind == N_TRY || n->kind == N_WHILE ||
      n->kind == N_DO || n->kind == N_FOR || n->kind == N_FOR_IN ||
      n->kind == N_FOR_OF) {
    for (FlowWrite *w = c->writes; w != base; w = w->next) {
      if (w->last < last && w->symbol->declaration->start < n->start) {
        w->last = last;
      }
    }
  }
  return last;
}

void check_prepare_flow(Check *c, Node *tree) {
  c->execution = c->scope;
  collect_writes(c, tree);
}

/* The parser gives a named function expression a private self binding by
 * wrapping its declaration and a return in a synthetic call. */
static Node *named_expression(Node *wrapper) {
  Node *body = wrapper && wrapper->kind == N_FUNCTION ? wrapper->a : NULL;
  Node *fn = body && body->kind == N_BLOCK ? body->items : NULL;
  return fn && fn->kind == N_FUNCTION && fn->start == wrapper->start && fn->next &&
                 fn->next->kind == N_RETURN && fn->next->start == fn->start
             ? fn
             : NULL;
}

Node *check_invoked_function(Node *callee) {
  Node *fn = callee->kind == N_CALL ? named_expression(callee->a) : callee;
  return fn && fn->kind == N_FUNCTION &&
                 (fn->flags & (F_ORDINARY_FUNCTION | F_ARROW)) &&
                 !(fn->flags & (F_GENERATOR | F_ASYNC | F_CLASS))
             ? fn
             : NULL;
}

void check_enter_function(Check *child, Node *fn) {
  child->scope = fn->scope;
  if ((child->invocation && fn == child->invocation->function) ||
      named_expression(fn)) {
    return;
  }
  child->execution = fn->scope;
  if (fn->symbol && fn->symbol->declaration == fn &&
      named_expression(fn->symbol->scope->owner) != fn) {
    /* A hoisted declaration can be called before any surrounding guard. */
    child->flow = NULL;
  }
}

static int stable_since(Check *c, Symbol *s, size_t position) {
  Node *decl = s->declaration;
  if (decl->kind != N_PARAM && decl->kind != N_TRY &&
      (decl->kind != N_BIND || (decl->flags & (F_VAR | F_EXPORT)) ||
       (!s->scope->owner && !s->scope->external_module))) {
    return 0;
  }
  for (FlowWrite *w = c->writes; w; w = w->next) {
    if (w->symbol == s && w->last >= position) {
      return 0;
    }
  }
  return 1;
}

int check_unwritten_local(Check *c, Symbol *s) {
  return stable_since(c, s, 0);
}

static int visible(Check *c, Narrow *v) {
  if (v->execution == c->execution) {
    return 1;
  }
  Node *name = v->expression;
  Symbol *s = name->kind == N_NAME ? name->symbol : NULL;
  Node *decl = s ? s->declaration : NULL;
  if (!decl) {
    return 0;
  }
  if (decl->kind == N_BIND && (decl->flags & F_CONST)) {
    return 1;
  }
  Node *fn = c->execution ? c->execution->owner : NULL;
  return fn && !(fn->flags & F_CLASS) && stable_since(c, s, fn->start);
}

void check_remember(Check *c, Node *n, Type *t) {
  if (!n || !t) {
    return;
  }
  Narrow *value = source_alloc(&c->frontend->arena, sizeof *value);
  *value = (Narrow){n, t, c->flow, check_assigned(c, n), 0, c->execution};
  c->flow = value;
}

int check_assigned(Check *c, Node *n) {
  for (Narrow *v = c->flow; v; v = v->next) {
    if (same(v->expression, n)) {
      return visible(c, v) && v->assigned;
    }
  }
  return 0;
}

static void prove_assigned(Check *c, Node *n, Type *t) {
  if (n && t) {
    check_remember(c, n, t);
    c->flow->assigned = 1;
  }
}

void check_assign(Check *c, Node *n, Type *t) {
  if (n && t) {
    /* A write ends an unknown binding's guard. Only a binding without
     * a declared type evolves to the assigned value. */
    Symbol *s = n->kind == N_NAME ? n->symbol : NULL;
    if (s && s->type && s->type->kind == TYPE_UNKNOWN && !s->type->syntax &&
        s->declaration &&
        (s->declaration->annotation || s->declaration->kind == N_TRY)) {
      t = s->type;
    }
    prove_assigned(c, n, t);
    c->flow->written = 1;
  }
}

Type *check_known(Check *c, Node *n) {
  for (Narrow *v = c->flow; v; v = v->next) {
    if (same(v->expression, n)) {
      return visible(c, v) ? v->type : NULL;
    }
    /* Replacing a receiver or key invalidates its descendants. A guard on
     * the same receiver leaves the earlier property facts intact. */
    if (v->written) {
      for (Node *p = n; p && (p->kind == N_GET || p->kind == N_INDEX); p = p->a) {
        if (p->kind == N_INDEX && p->b->kind == N_NAME && same(v->expression, p->b)) {
          return NULL;
        }
        if (same(v->expression, p->a)) {
          /* Extending an evolving array preserves previously known slots. */
          if (v->type->kind == ZX_ARRAY && v->type->syntax &&
              v->type->syntax->kind == N_ARRAY &&
              v->type->element->kind != TYPE_NEVER) {
            continue;
          }
          return NULL;
        }
      }
    }
  }
  return NULL;
}

/* Joining a guard with an unrestricted path restores the original top
 * type. A type parameter with an unknown bound still has its own identity. */
Type *check_flow_union(Frontend *f, Type *a, Type *b) {
  if (a->kind == TYPE_ANY || b->kind == TYPE_ANY) {
    return a->kind == TYPE_ANY ? a : b;
  }
  if (a->kind == TYPE_UNKNOWN && !a->syntax) {
    return a;
  }
  if (b->kind == TYPE_UNKNOWN && !b->syntax) {
    return b;
  }
  return check_union(f, a, b);
}

/* A conditional write may invalidate a property that was narrowed on entry
 * even when the other arm has no write to the receiver. Keep both outcomes. */
void check_join_writes(Check *c, Narrow *base, Check *left, Check *right) {
  for (int pass = 0; pass < 2; pass++) {
    Check *branch = pass ? right : left;
    for (Narrow *v = branch->flow; v && v != base; v = v->next) {
      Node *name = v->expression;
      if (!v->written) {
        continue;
      }
      Narrow *seen = c->flow;
      while (seen && seen != base && !same(seen->expression, name)) {
        seen = seen->next;
      }
      if (seen && seen != base) {
        seen->written = 1;
        continue;
      }
      Type *a = check_known(left, name), *b = check_known(right, name);
      if (name->kind == N_NAME && name->symbol && (!a || !b)) {
        Node *decl = name->symbol->declaration;
        if (!decl || (decl->kind != N_PARAM && (decl->kind != N_BIND || !decl->b))) {
          continue;
        }
        Type *original = frontend_symbol_type(c->frontend, name->symbol);
        a = a ? a : original;
        b = b ? b : original;
      }
      if (a && b) {
        check_remember(c, name, check_flow_union(c->frontend, a, b));
        c->flow->written = 1;
        c->flow->assigned = check_assigned(left, name) && check_assigned(right, name);
      }
    }
  }
}

/* The non-nullish part of unknown is {}, which also accepts primitive
 * values. A strict comparison with just one nullish value keeps the other. */
static Type *non_nullish_unknown(Frontend *f, Node *value) {
  Type *present = frontend_primitive(f, ZX_OBJECT);
  present->syntax = source_node(value->source, N_TYPE_OBJECT, value->start);
  return present;
}

static Type *select_kind(Frontend *f, Type *t, int kind, int match) {
  if (!t) {
    return NULL;
  }
  if (t->kind == TYPE_UNION) {
    return check_union(f, select_kind(f, t->element, kind, match),
                       select_kind(f, t->result, kind, match));
  }
  int actual = frontend_kind(t);
  if (t->kind == TYPE_ANY) {
    return t;
  }
  if (match && kind == ZX_OBJECT && t->kind == TYPE_UNKNOWN && !t->syntax) {
    return check_union(f, frontend_primitive(f, TYPE_NON_PRIMITIVE),
                       frontend_primitive(f, ZX_NULL));
  }
  if (frontend_empty_structure(t) && kind != ZX_NULL && kind != ZX_VOID) {
    return match ? frontend_primitive(f, kind == ZX_OBJECT ? TYPE_NON_PRIMITIVE : kind)
                 : t;
  }
  if (t->kind == TYPE_UNKNOWN || t->kind == TYPE_INDEXED) {
    if (match && kind == ZX_VOID) {
      return frontend_undefined(f);
    }
    return match ? frontend_primitive(f, kind) : t;
  }
  int fits = actual == kind || t->kind == kind;
  if (kind == TYPE_NON_PRIMITIVE || kind == ZX_OBJECT) {
    fits = actual == ZX_OBJECT || actual == ZX_ARRAY || t->kind == TYPE_NON_PRIMITIVE ||
           (kind == TYPE_NON_PRIMITIVE ? actual == ZX_FUNCTION : actual == ZX_NULL);
  }
  return fits == match ? t : NULL;
}

/* Keep the type parameter's identity while narrowing its constraint. */
static Type *refine_bound(Frontend *f, Type *type, Type *bound) {
  if (!bound || type->element == bound) {
    return bound ? type : NULL;
  }
  Type *copy = frontend_primitive(f, type->kind);
  *copy = *type;
  copy->element = bound;
  return copy;
}

static int union_bound(Type *type) {
  return type->syntax && type->syntax->kind == N_TYPE_PARAMETER && type->element &&
         type->element->kind == TYPE_UNION;
}

static Type *exclude_type(Frontend *f, Type *before, Type *excluded) {
  if (union_bound(before)) {
    return refine_bound(f, before, exclude_type(f, before->element, excluded));
  }
  if (before->kind == TYPE_UNION) {
    return check_union(f, exclude_type(f, before->element, excluded),
                       exclude_type(f, before->result, excluded));
  }
  return before->kind != TYPE_ANY && check_assignable(before, excluded, 0) ? NULL
                                                                           : before;
}

static void predicate(Check *c, Node *n, Type *type, int truth) {
  Type *before = check_known(c, n);
  if (!before) {
    /* The error type for an unassigned argument is local to that read.
     * Test the predicate against the binding's declared type. */
    before = n->kind == N_NAME && n->symbol && (n->flags & F_UNASSIGNED_READ)
                 ? frontend_symbol_type(c->frontend, n->symbol)
                 : frontend_infer(c->frontend, c->scope, n);
  }
  if (!truth) {
    if (n->kind == N_NAME && (n->flags & F_UNASSIGNED_READ)) {
      return;
    }
    if (before->kind == TYPE_UNION || union_bound(before)) {
      Type *rest = exclude_type(c->frontend, before, type);
      check_remember(c, n, rest ? rest : frontend_primitive(c->frontend, TYPE_NEVER));
    }
    return;
  }
  /* The global Object and Function interfaces add no information to any.
   * More specific predicates, including an empty object type, still narrow. */
  if (before->kind == TYPE_ANY && type->name &&
      ((type->kind == ZX_OBJECT && !strcmp(type->name, "Object")) ||
       (type->kind == ZX_FUNCTION && !strcmp(type->name, "Function")))) {
    return;
  }
  if (before->kind == ZX_OBJECT && type->kind == ZX_OBJECT &&
      check_assignable(before, type, 0)) {
    type = before;
  } else if (before->kind == ZX_OBJECT && type->kind == ZX_OBJECT &&
             !check_assignable(type, before, 0)) {
    Type *combined = frontend_primitive(c->frontend, ZX_OBJECT);
    combined->element = type->element ? type->element : before->element;
    for (int pass = 0; pass < 2; pass++) {
      for (Symbol *p = (pass ? before : type)->properties; p; p = p->next) {
        Symbol *found = combined->properties;
        while (found && strcmp(found->name, p->name)) {
          found = found->next;
        }
        if (found) {
          continue;
        }
        Symbol *copy = source_alloc(&c->frontend->arena, sizeof *copy);
        *copy = *p;
        copy->next = combined->properties;
        combined->properties = copy;
      }
    }
    type = combined;
  }
  prove_assigned(c, n, type);
}

static void narrow_call(Check *c, Node *n, int assertion, int truth) {
  if (n->kind != N_CALL || !n->items) {
    return;
  }
  Type *type = frontend_infer(c->frontend, c->scope, n->a);
  if (type->kind == ZX_FUNCTION && type->syntax && type->syntax->type_parameters) {
    type = frontend_instantiate_call(c->frontend, c->scope, n, type, NULL);
  }
  if (type->kind != ZX_FUNCTION || type->assertion != assertion ||
      (!type->predicate && !assertion)) {
    return;
  }
  Node *argument = n->items;
  for (size_t i = 0; argument && i < type->predicate_parameter; i++) {
    argument = argument->next;
  }
  if (argument && type->predicate) {
    predicate(c, argument, type->predicate, truth);
  } else if (argument) {
    check_narrow(c, argument, 1);
  }
}

void check_assertion(Check *c, Node *n) {
  narrow_call(c, n, 1, 1);
}

// Short-circuit alternatives meet at the continuation of a compound guard.
// Retain only types allowed on either path, starting from the same outer flow.
void check_join_flow(Check *c, Check *left, Check *right) {
  Narrow *base = c->flow, *merged = NULL;
  for (int pass = 0; pass < 2; pass++) {
    for (Narrow *v = (pass ? right : left)->flow; v && v != base; v = v->next) {
      Narrow *seen = merged;
      while (seen && !same(seen->expression, v->expression)) {
        seen = seen->next;
      }
      if (seen) {
        continue;
      }
      Type *a = check_known(left, v->expression),
           *b = check_known(right, v->expression);
      if ((!a || !b) && v->expression->kind == N_NAME) {
        Symbol *symbol = v->expression->symbol;
        Node *declaration = symbol ? symbol->declaration : NULL;
        if ((v->expression->flags & F_UNASSIGNED_READ) ||
            (check_tracks_assignment(declaration) && declaration->kind == N_BIND &&
             (!declaration->b || v->expression->start < declaration->start))) {
          continue;
        }
      }
      if (!a) {
        a = frontend_infer(c->frontend, c->scope, v->expression);
      }
      if (!b) {
        b = frontend_infer(c->frontend, c->scope, v->expression);
      }
      Narrow *value = source_alloc(&c->frontend->arena, sizeof *value);
      *value = (Narrow){v->expression,
                        check_flow_union(c->frontend, a, b),
                        merged,
                        check_assigned(left, v->expression) &&
                            check_assigned(right, v->expression),
                        v->written,
                        c->execution};
      merged = value;
    }
  }
  for (Narrow *v = merged; v; v = v->next) {
    check_remember(c, v->expression, v->type);
    c->flow->assigned = v->assigned;
    c->flow->written = v->written;
  }
}

/* A declared optional member and an index signature can occur on either
 * side of an `in` guard. A required member excludes the absent branch. */
static Type *select_member(Frontend *f, Type *t, const char *key, int present) {
  if (union_bound(t)) {
    return refine_bound(f, t, select_member(f, t->element, key, present));
  }
  if (t->kind == TYPE_UNION) {
    return check_union(f, select_member(f, t->element, key, present),
                       select_member(f, t->result, key, present));
  }
  if (t->kind == TYPE_ANY || t->kind == TYPE_UNKNOWN) {
    return t;
  }
  for (Symbol *p = t->properties; p; p = p->next) {
    if (!strcmp(p->name, key)) {
      return present || p->optional ? t : NULL;
    }
  }
  return !present || check_property(f, t, key) ? t : NULL;
}

/* When no alternative lists the tested key, an `in` guard intersects the
 * object with Record<key, unknown>. Preserve each alternative and leave
 * the original type shared by other expressions untouched. */
static Type *with_unknown_member(Frontend *f, Type *type, const char *key) {
  if (type->kind == TYPE_UNION) {
    return check_union(f, with_unknown_member(f, type->element, key),
                       with_unknown_member(f, type->result, key));
  }
  if (type->kind != ZX_OBJECT && type->kind != TYPE_NON_PRIMITIVE &&
      type->kind != ZX_ARRAY && type->kind != ZX_FUNCTION) {
    return type;
  }
  Type *copy = frontend_primitive(f, type->kind);
  *copy = *type;
  Symbol *member = source_alloc(&f->arena, sizeof *member);
  member->name = key;
  member->type = frontend_primitive(f, TYPE_UNKNOWN);
  member->next = copy->properties;
  copy->properties = member;
  return copy;
}

/* Source classes relate through their declared base chain, not structurally,
 * the way TypeScript narrows instanceof. */
static int class_derived(Type *t, Node *shape) {
  for (unsigned depth = 0; t && t->kind == ZX_OBJECT && t->syntax &&
                           (t->syntax->flags & F_CLASS) && depth < 64;
       depth++) {
    Node *s = t->syntax;
    if (s == shape || (s->source == shape->source && s->start == shape->start)) {
      return 1;
    }
    t = s->c ? s->c->type : NULL;
  }
  return 0;
}

/* A member derived from the class survives the true branch and a base
 * narrows to the class; the false branch drops the derived members. A
 * generic candidate has no instantiation here, so it leaves members as is. */
static Type *select_instance(Frontend *f, Type *t, Type *instance, Type *candidate,
                             int truth) {
  if (!t) {
    return NULL;
  }
  if (t->kind == TYPE_UNION) {
    return check_union(f, select_instance(f, t->element, instance, candidate, truth),
                       select_instance(f, t->result, instance, candidate, truth));
  }
  /* Keep T itself when T extends the tested class. An unrelated class
   * constraint cannot stand in for the matching member of T | U. */
  Type *bound = t;
  while (bound->syntax && bound->syntax->kind == N_TYPE_PARAMETER && bound->element) {
    bound = bound->element;
  }
  if (class_derived(bound, instance->syntax)) {
    return truth ? t : NULL;
  }
  if (!truth) {
    return t;
  }
  if (bound != t) {
    return select_instance(f, bound, instance, candidate, truth);
  }
  if (t->kind == TYPE_ANY || t->kind == TYPE_UNKNOWN ||
      (t->kind == ZX_OBJECT && t->syntax && (t->syntax->flags & F_CLASS) &&
       class_derived(instance, t->syntax))) {
    return candidate ? candidate : t;
  }
  return NULL;
}

/* Keep a derived callable's extra properties when testing against its base
 * prototype. Signature compatibility alone does not imply those properties. */
static Type *prototype_members(Frontend *f, Type *before, Type *prototype, int truth) {
  if (before->kind == TYPE_UNION) {
    return check_union(f, prototype_members(f, before->element, prototype, truth),
                       prototype_members(f, before->result, prototype, truth));
  }
  int derived = before->kind != TYPE_ANY && check_assignable(before, prototype, 0);
  for (Symbol *p = prototype->properties; derived && p; p = p->next) {
    if (!p->optional && !check_declared_member(before, p->name)) {
      derived = 0;
    }
  }
  return derived == truth ? before : NULL;
}

/* Strict equality keeps just the constituents which can occur on both
 * sides. Use each operand's original type for the opposite side. */
static Type *equal_parts(Frontend *f, Type *value, Type *other) {
  if (value->kind == TYPE_UNION) {
    return check_union(f, equal_parts(f, value->element, other),
                       equal_parts(f, value->result, other));
  }
  return check_equality_overlap(value, other) ? value : NULL;
}

/* A prior null check can leave {} alone or paired with null or undefined. */
static int unknown_operand(Type *type, Type *other) {
  if (type->kind == TYPE_UNKNOWN && !type->syntax) {
    return 1;
  }
  if (other->kind == ZX_VOID || other->kind == ZX_NULL) {
    return 0;
  }
  while (type->kind == TYPE_UNION) {
    if (type->element->kind == ZX_VOID || type->element->kind == ZX_NULL) {
      type = type->result;
    } else if (type->result->kind == ZX_VOID || type->result->kind == ZX_NULL) {
      type = type->element;
    } else {
      return 0;
    }
  }
  return frontend_empty_structure(type);
}

/* Strict equality can identify a primitive value, including an enum
 * member or unique symbol. Reference identity establishes only object
 * because two views of the same value need not expose the same members. */
static Type *unknown_equal(Frontend *f, Node *operand) {
  Type *other = operand->type;
  /* Reducing an intersection can return one of its constituents. */
  Node *decl =
      operand->kind == N_NAME && operand->symbol ? operand->symbol->declaration : NULL;
  if ((decl && decl->annotation && decl->annotation->kind == N_TYPE_INTERSECTION) ||
      (other->syntax && (other->syntax->kind == N_TYPE_INTERSECTION ||
                         other->syntax->kind == N_TYPE_PARAMETER))) {
    return NULL;
  }
  switch (other->kind) {
  case TYPE_LITERAL:
  case ZX_STRING:
  case ZX_NUMBER:
  case ZX_BOOLEAN:
  case TYPE_BIGINT:
  case TYPE_SYMBOL:
  case ZX_VOID:
  case ZX_NULL:
    return other;
  case ZX_OBJECT:
  case ZX_FUNCTION:
  case ZX_ARRAY:
  case TYPE_ELEMENT:
  case TYPE_PROMISE:
  case TYPE_NON_PRIMITIVE:
    return frontend_primitive(f, TYPE_NON_PRIMITIVE);
  default:
    return NULL;
  }
}

void check_narrow(Check *c, Node *n, int truth) {
  if (!n) {
    return;
  }
  Frontend *f = c->frontend;
  if (n->kind == N_UNARY && !strcmp(n->text, "!")) {
    check_narrow(c, n->a, !truth);
    return;
  }
  if (n->kind == N_BINARY) {
    const char *op = n->text;
    if (!strcmp(op, "=") && n->b->kind == N_NAME && n->b->type) {
      /* The result of an assignment has its right operand's value. */
      Type *selected = frontend_logical_left(f, n->b->type, truth ? "||" : "&&");
      check_remember(c, n->b, selected ? selected : frontend_primitive(f, TYPE_NEVER));
      return;
    }
    if ((!strcmp(op, "&&") && truth) || (!strcmp(op, "||") && !truth)) {
      check_narrow(c, n->a, truth);
      check_narrow(c, n->b, truth);
      return;
    }
    if (!strcmp(op, "&&") || !strcmp(op, "||")) {
      Check left = *c, right = *c;
      // Each satisfying alternative is sufficient. Rechecking the left side
      // in both polarities would expand a long guard chain exponentially.
      check_narrow(&left, n->a, truth);
      check_narrow(&right, n->b, truth);
      check_join_flow(c, &left, &right);
      return;
    }
    if (truth && !strcmp(op, "instanceof") && n->b->kind == N_NAME) {
      Symbol *ctor = frontend_resolve(n->b->symbol);
      if (ctor && ctor->builtin == FRONTEND_WINDOW_MEMBER &&
          !strcmp(ctor->name, "HTMLDetailsElement")) {
        prove_assigned(c, n->a, frontend_dom_element(f, ctor->name));
        return;
      }
    }
    if (!strcmp(op, "instanceof")) {
      if (!truth && n->a->kind == N_NAME && (n->a->flags & F_UNASSIGNED_READ)) {
        /* The uninitialized value can fail the test regardless of the
         * declared union. No constituent has been ruled out on this path. */
        return;
      }
      int builtin = frontend_builtin(n->b);
      if (builtin == ZX_BUILTIN_ARRAY || builtin == ZX_BUILTIN_OBJECT) {
        Type *before = check_known(c, n->a);
        if (!before && n->a->kind == N_NAME && (n->a->flags & F_UNASSIGNED_READ)) {
          before = frontend_symbol_type(f, n->a->symbol);
        }
        if (!before) {
          before = frontend_infer(f, c->scope, n->a);
        }
        if (before->kind == TYPE_UNION) {
          Type *after = select_kind(
              f, before, builtin == ZX_BUILTIN_ARRAY ? ZX_ARRAY : TYPE_NON_PRIMITIVE,
              truth);
          if (truth) {
            prove_assigned(c, n->a, after);
          } else {
            check_remember(c, n->a, after);
          }
        } else if (truth && builtin == ZX_BUILTIN_ARRAY &&
                   (before->kind == TYPE_ANY || before->kind == TYPE_UNKNOWN)) {
          Type *after = frontend_primitive(f, ZX_ARRAY);
          after->element = frontend_primitive(f, TYPE_ANY);
          prove_assigned(c, n->a, after);
        }
        return;
      }
      if (truth && builtin >= 0) {
        Type *before = check_known(c, n->a);
        if (!before) {
          before = frontend_infer(f, c->scope, n->a);
        }
        if (before->kind == TYPE_ANY || before->kind == TYPE_UNKNOWN) {
          /* Built-in constructors carry their instance shape in call
           * inference, including Date methods and Error properties. */
          Node call = {.kind = N_CALL,
                       .a = n->b,
                       .flags = F_CONSTRUCT,
                       .source = n->source,
                       .start = n->start};
          Type *instance = frontend_infer(f, c->scope, &call);
          if (instance->kind == ZX_OBJECT) {
            prove_assigned(c, n->a, instance);
          }
          return;
        }
      }
      Type *ctor = n->b->kind == N_NAME && (n->b->flags & F_UNASSIGNED_READ)
                       ? frontend_symbol_type(f, n->b->symbol)
                       : frontend_infer(f, c->scope, n->b);
      if (ctor && !ctor->constructor && check_declared_member(ctor, "prototype")) {
        Type *prototype = check_property(f, ctor, "prototype");
        if (prototype && prototype->kind != TYPE_ANY) {
          Type *before = check_known(c, n->a);
          if (!before) {
            before = n->a->kind == N_NAME && (n->a->flags & F_UNASSIGNED_READ)
                         ? frontend_symbol_type(f, n->a->symbol)
                         : frontend_infer(f, c->scope, n->a);
          }
          Type *after = prototype_members(f, before, prototype, truth);
          if (truth) {
            prove_assigned(c, n->a, after ? after : prototype);
          } else if (before->kind == TYPE_UNION) {
            check_remember(c, n->a, after ? after : frontend_primitive(f, TYPE_NEVER));
          }
          return;
        }
      }
      Type *instance =
          ctor && ctor->kind == ZX_FUNCTION && ctor->constructor ? ctor->result : NULL;
      if (instance && instance->kind == ZX_OBJECT && instance->syntax &&
          (instance->syntax->flags & F_CLASS)) {
        Type *candidate =
            ctor->syntax && ctor->syntax->type_parameters ? NULL : instance;
        Type *before = check_known(c, n->a);
        if (!before && n->a->kind == N_NAME && (n->a->flags & F_UNASSIGNED_READ)) {
          before = frontend_symbol_type(f, n->a->symbol);
        }
        if (!before) {
          before = frontend_infer(f, c->scope, n->a);
        }
        Type *after = select_instance(f, before, instance, candidate, truth);
        if (!after && truth && candidate) {
          after = !check_assignable(candidate, before, 0) &&
                          check_assignable(before, candidate, 0)
                      ? before
                      : candidate;
        }
        check_remember(c, n->a, after);
        if (after && truth) {
          c->flow->assigned = 1;
        }
      }
      return;
    }
    if (!strcmp(op, "in") && n->a->type && n->a->type->kind == TYPE_LITERAL &&
        n->a->type->element->kind == ZX_STRING) {
      Type *before = check_known(c, n->b);
      if (!before) {
        before = n->b->type;
      }
      if (before) {
        const char *key = n->a->type->name;
        Type *selected = select_member(f, before, key, truth);
        if (!selected && truth) {
          selected = with_unknown_member(f, before, key);
        }
        if (selected != before) {
          check_remember(c, n->b, selected);
        }
      }
      return;
    }
    int loose = !strcmp(op, "==") || !strcmp(op, "!=");
    if (loose || !strcmp(op, "===") || !strcmp(op, "!==")) {
      int equal = truth == (op[0] == '=');
      if (equal && !loose && n->a->kind == N_NAME && n->b->kind == N_NAME &&
          n->a->type && n->b->type && n->a->type->kind == ZX_OBJECT &&
          n->b->type->kind == ZX_OBJECT &&
          !check_equality_overlap(n->a->type, n->b->type)) {
        Type *never = frontend_primitive(f, TYPE_NEVER);
        check_remember(c, n->a, never);
        check_remember(c, n->b, never);
        return;
      }
      // An optional access produces undefined for a nullish receiver. If
      // strict equality rules that out, the receiver was present on this path.
      if (equal && !loose) {
        for (int side = 0; side < 2; side++) {
          Node *member = side ? n->a : n->b;
          Node *operand = side ? n->b : n->a;
          Type *other = operand->type;
          if (other && member->type &&
              (member->kind == N_NAME || member->kind == N_GET ||
               member->kind == N_INDEX) &&
              unknown_operand(member->type, other)) {
            check_remember(c, member, unknown_equal(f, operand));
          } else if (other && member->kind == N_NAME && member->type &&
                     member->type->kind == TYPE_UNION && operand->kind == N_NAME &&
                     other->kind != TYPE_ANY && other->kind != TYPE_UNKNOWN) {
            Type *selected = equal_parts(f, member->type, other);
            if (!selected) {
              selected = frontend_primitive(f, TYPE_NEVER);
            }
            if (check_assignable(frontend_undefined(f), other, 0)) {
              check_remember(c, member, selected);
            } else {
              prove_assigned(c, member, selected);
            }
          }
          if (other && (member->kind == N_GET || member->kind == N_INDEX) &&
              (member->flags & F_OPTIONAL) &&
              !check_assignable(frontend_undefined(f), other, 0)) {
            check_narrow(c, member->a, 1);
          }
        }
      }
      Node *value = n->a, *literal = n->b;
      if (value->kind == N_NULL || value->kind == N_UNDEFINED ||
          value->kind == N_STRING || value->kind == N_NUMBER || value->kind == N_BOOL) {
        Node *swap = value;
        value = literal;
        literal = swap;
      }
      Type *type = check_known(c, value);
      if (!type) {
        type = frontend_infer(f, c->scope, value);
      }
      if (value->kind == N_UNARY && !strcmp(value->text, "typeof") &&
          literal->kind == N_STRING) {
        int kind = !strcmp(literal->text, "string")      ? ZX_STRING
                   : !strcmp(literal->text, "number")    ? ZX_NUMBER
                   : !strcmp(literal->text, "boolean")   ? ZX_BOOLEAN
                   : !strcmp(literal->text, "undefined") ? ZX_VOID
                   : !strcmp(literal->text, "function")  ? ZX_FUNCTION
                   : !strcmp(literal->text, "symbol")    ? TYPE_SYMBOL
                   : !strcmp(literal->text, "bigint")    ? TYPE_BIGINT
                                                         : ZX_OBJECT;
        value = value->a;
        type = check_known(c, value);
        if (!type && value->kind == N_NAME && (value->flags & F_UNASSIGNED_READ)) {
          /* The branch that admits undefined cannot establish assignment.
           * On the other path narrow the declaration, not the recovery type. */
          if (equal == (kind == ZX_VOID)) {
            return;
          }
          type = frontend_symbol_type(f, value->symbol);
        }
        if (!type) {
          type = frontend_infer(f, c->scope, value);
        }
        if (type->kind == TYPE_ANY && !equal) {
          return;
        }
        Type *selected = select_kind(f, type, kind, equal);
        if (equal && (kind == ZX_STRING || kind == ZX_NUMBER || kind == ZX_BOOLEAN) &&
            (type->kind == TYPE_ANY || (!selected && type->kind == ZX_OBJECT))) {
          Type *primitive = frontend_primitive(f, kind);
          if (check_assignable(primitive, type, 0)) {
            selected = primitive;
          }
        }
        prove_assigned(c, value,
                       selected ? selected : frontend_primitive(f, TYPE_NEVER));
        return;
      }
      if (loose && literal->kind != N_NULL && literal->kind != N_UNDEFINED) {
        return;
      }
      if (literal->kind == N_NULL || literal->kind == N_UNDEFINED) {
        if (!equal && (loose || literal->kind == N_UNDEFINED) &&
            (value->kind == N_GET || value->kind == N_INDEX) &&
            (value->flags & F_OPTIONAL)) {
          check_narrow(c, value->a, 1);
        }
        int defined = !equal ? loose || literal->kind == N_UNDEFINED
                             : !loose && literal->kind == N_NULL;
        if (value->kind == N_NAME && (value->flags & F_UNASSIGNED_READ)) {
          if (!defined) {
            return;
          }
          type = frontend_symbol_type(f, value->symbol);
        }
        if (!equal && type->kind == TYPE_UNKNOWN && !type->syntax) {
          Type *present = non_nullish_unknown(f, value);
          if (!loose) {
            Type *other = literal->kind == N_NULL ? frontend_undefined(f)
                                                  : frontend_primitive(f, ZX_NULL);
            present = check_union(f, present, other);
          }
          check_remember(c, value, present);
          return;
        }
        if (loose) {
          Type *result =
              equal ? check_union(f, select_kind(f, type, ZX_NULL, 1),
                                  select_kind(f, type, ZX_VOID, 1))
                    : check_without(f, check_without(f, type, ZX_NULL), ZX_VOID);
          if (defined) {
            prove_assigned(c, value, result);
          } else {
            check_remember(c, value, result);
          }
          return;
        }
        int kind = literal->kind == N_NULL ? ZX_NULL : ZX_VOID;
        if (value->kind == N_GET || value->kind == N_INDEX) {
          check_discriminant(c, value, literal->type, equal);
        }
        Type *bound = union_bound(type) ? type->element : type;
        Type *result =
            equal ? select_kind(f, bound, kind, 1) : check_without(f, bound, kind);
        if (!equal && bound != type) {
          result = refine_bound(f, type, result);
        }
        if (defined) {
          prove_assigned(c, value, result ? result : frontend_primitive(f, TYPE_NEVER));
        } else {
          check_remember(c, value, result);
        }
        return;
      }
      /* A matching literal rules out undefined. Its complement (including
       * a switch default) can still be reached before the first write. */
      if (!equal && value->kind == N_NAME && (value->flags & F_UNASSIGNED_READ)) {
        return;
      }
      check_discriminant(c, value, literal->type, equal);
    }
  }
  if (n->kind == N_CALL && n->items && frontend_builtin(n->a) == 20) {
    Type *before = check_known(c, n->items);
    if (!before) {
      before = frontend_infer(f, c->scope, n->items);
    }
    Type *array = select_kind(f, before, ZX_ARRAY, truth);
    if (array && array->kind == ZX_ARRAY && !array->element) {
      array->element = frontend_primitive(f, TYPE_ANY);
    }
    check_remember(c, n->items, array);
    return;
  }
  /* Reaching a truthy continuation proves that an earlier optional
   * receiver was present, even if the final dot or index is ordinary. */
  if (truth && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL)) {
    for (Node *link = n->a;
         link && (link->kind == N_GET || link->kind == N_INDEX || link->kind == N_CALL);
         link = link->a) {
      if (link->flags & F_OPTIONAL) {
        check_narrow(c, link->a, 1);
        break;
      }
    }
  }
  if (n->kind == N_CALL) {
    narrow_call(c, n, 0, truth);
    return;
  }
  if (truth && (n->kind == N_NAME || n->kind == N_GET || n->kind == N_INDEX)) {
    if ((n->kind == N_GET || n->kind == N_INDEX) && (n->flags & F_OPTIONAL)) {
      check_narrow(c, n->a, 1);
    }
    Type *t = check_known(c, n);
    if (!t) {
      t = frontend_infer(f, c->scope, n);
    }
    Type *bound = union_bound(t) ? t->element : t;
    Type *selected = t->kind == TYPE_UNKNOWN && !t->syntax
                         ? non_nullish_unknown(f, n)
                         : check_without(f, check_without(f, bound, ZX_VOID), ZX_NULL);
    prove_assigned(c, n, t == bound ? selected : refine_bound(f, t, selected));
  }
  if ((n->kind == N_NAME || n->kind == N_GET || n->kind == N_INDEX) &&
      frontend_kind(n->type) == ZX_BOOLEAN) {
    Type *base = frontend_primitive(f, ZX_BOOLEAN),
         *literal = frontend_primitive(f, TYPE_LITERAL);
    literal->element = base;
    literal->name = "true";
    check_discriminant(c, n, literal, truth);
  } else if (n->kind == N_GET || n->kind == N_INDEX) {
    check_truthy_tag(c, n, truth);
  }
}
