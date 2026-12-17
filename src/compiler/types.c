#include "check.h"
#include "zx/date_methods.h"
#include <ctype.h>
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

Type *frontend_primitive(Frontend *f, int kind) {
  Type *t = source_alloc(&f->arena, sizeof *t);
  t->kind = kind;
  return t;
}

Type *frontend_undefined(Frontend *f) {
  Type *t = frontend_primitive(f, ZX_VOID);
  t->name = "undefined";
  return t;
}

/* An empty structural type can hold a primitive. Check the resolved members
 * too, since interface merging can add properties to an empty declaration. */
int frontend_empty_structure(Type *t) {
  if (!t || t->kind != ZX_OBJECT || t->properties || t->element || t->number_index ||
      t->symbol_index) {
    return 0;
  }
  Node *shape = t->syntax;
  if (shape && shape->kind == N_INTERFACE && !shape->a) {
    shape = shape->annotation;
  }
  return shape && (shape->kind == N_TYPE_OBJECT || shape->kind == N_OBJECT) &&
         !shape->items && !shape->a && !(shape->flags & F_ENUM);
}

int frontend_kind(Type *t) {
  if (!t) {
    return TYPE_UNKNOWN;
  }
  if (t->kind == TYPE_ELEMENT) {
    return ZX_OBJECT;
  }
  /* Iterable is a protocol. Its runtime value can be an array, a string
   * or an object providing an iterator, so it has no single ZX tag. */
  if (t->kind == ZX_OBJECT && t->name && !strcmp(t->name, "Iterable") && t->result) {
    return TYPE_UNKNOWN;
  }
  if (t->kind == TYPE_UNION) {
    int a = frontend_kind(t->element), b = frontend_kind(t->result);
    return a == b ? a : TYPE_UNKNOWN;
  }
  if (t->kind == TYPE_LITERAL) {
    return t->element->kind;
  }
  return t->kind > ZX_NULL ? TYPE_UNKNOWN : t->kind;
}

/* A method that an interface declares on top of an array type is called
 * as a property of the value. Built-in methods keep their own path. */
int frontend_declared_method(Frontend *f, Scope *scope, Type *receiver,
                             const char *name) {
  if (!receiver || frontend_kind(receiver) != ZX_ARRAY) {
    return 0;
  }
  Type *member = check_property(f, receiver, name);
  if (!member) {
    /* Typed arrays have their own prototype and receiver-preserving methods;
     * an Array interface extension does not augment those views. */
    if (receiver->numeric_view) {
      return 0;
    }
    /* The intrinsic path owns the standard Array overloads. Global
     * extensions add names alongside those existing methods. */
    if (frontend_array_method(name) || !strcmp(name, "join") ||
        !strcmp(name, "toString") || !strcmp(name, "toLocaleString")) {
      return 0;
    }
    member = frontend_primitive_member(f, scope, receiver, name);
  }
  return member && frontend_kind(member) == ZX_FUNCTION;
}

/* Explicit symbol methods use the well-known symbol as the property key. */
int frontend_has_instance_method(Type *t) {
  if (!t) {
    return 0;
  }
  if (t->constructor && t->syntax && t->syntax->kind == N_FUNCTION &&
      (t->syntax->flags & F_NULL_BASE)) {
    /* A constructor returning Object.create(C.prototype) uses the inherited
     * Function.prototype[Symbol.hasInstance] instead of a per-instance brand. */
    return 1;
  }
  if (t->kind == TYPE_UNION) {
    return frontend_has_instance_method(t->element) &&
           frontend_has_instance_method(t->result);
  }
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    return frontend_has_instance_method(t->element);
  }
  for (Symbol *p = t->properties; p; p = p->next) {
    if (!strcmp(p->name, "[Symbol.hasInstance]") && !p->optional && p->type &&
        (p->type->kind == ZX_FUNCTION || p->type->kind == TYPE_ANY)) {
      return 1;
    }
  }
  return 0;
}

/* The type of a string, number or boolean literal node. */
Type *frontend_literal(Frontend *f, Node *n, int kind) {
  Type *t = frontend_primitive(f, TYPE_LITERAL);
  t->element = frontend_primitive(f, kind);
  if (kind == ZX_STRING) {
    t->name = n->text;
  } else if (kind == ZX_BOOLEAN) {
    t->name = n->number ? "true" : "false";
  } else {
    char name[64];
    snprintf(name, sizeof name, "%.17g", n->number);
    t->name = source_text(&f->arena, name, strlen(name));
  }
  return t;
}

static Symbol *property(Frontend *, Type *, const char *, Type *, int);

Type *frontend_promise(Frontend *f, Type *element) {
  Type *t = frontend_primitive(f, TYPE_PROMISE);
  t->element = element ? element : frontend_primitive(f, TYPE_UNKNOWN);
  Type *reaction = frontend_primitive(f, TYPE_ANY);
  reaction->name = "WebIDL";
  property(f, t, "then", reaction, 0);
  property(f, t, "catch", reaction, 0);
  property(f, t, "finally", reaction, 0);
  return t;
}

static Type *array(Frontend *f, Type *element) {
  Type *t = frontend_primitive(f, ZX_ARRAY);
  t->element = element;
  return t;
}

Type *frontend_template_strings(Frontend *f) {
  Type *text = frontend_primitive(f, ZX_STRING);
  Type *parts = array(f, text), *raw = array(f, text);
  parts->readonly_array = raw->readonly_array = 1;
  property(f, parts, "raw", raw, 0);
  return parts;
}

int frontend_readonly_array(Type *t) {
  if (!t) {
    return 0;
  }
  if (t->kind == TYPE_UNION) {
    return frontend_readonly_array(t->element) || frontend_readonly_array(t->result);
  }
  return (t->kind == ZX_ARRAY || t->number_index) && t->readonly_array;
}

Type *frontend_element(Frontend *f, Type *t) {
  if (!t) {
    return NULL;
  }
  if (t->kind == TYPE_UNION) {
    Type *a = frontend_element(f, t->element), *b = frontend_element(f, t->result);
    return a && b ? frontend_union(f, a, b) : NULL;
  }
  return t->kind == ZX_ARRAY ? t->element : NULL;
}

/* A literal index into a tuple has that member's type; others the element's. */
Type *frontend_tuple_member(Frontend *f, Type *t, Node *index) {
  if (t && frontend_kind(t) == ZX_ARRAY && index && index->kind == N_NUMBER &&
      index->number >= 0 && index->number < 4096 &&
      index->number == (double)(size_t)index->number) {
    return frontend_index_type(f, t, (size_t)index->number);
  }
  return frontend_element(f, t);
}

Type *frontend_index_type(Frontend *f, Type *t, size_t index) {
  if (t && t->kind == TYPE_UNION) {
    Type *a = frontend_index_type(f, t->element, index);
    Type *b = frontend_index_type(f, t->result, index);
    return a && b ? frontend_union(f, a, b) : NULL;
  }
  if (t && t->kind == ZX_ARRAY && t->properties) {
    char key[32];
    snprintf(key, sizeof key, "%zu", index);
    for (Symbol *p = t->properties; p; p = p->next) {
      if (!strcmp(p->name, key)) {
        return p->type;
      }
    }
  }
  if (t && t->kind == ZX_ARRAY && t->rest && t->result) {
    return t->result;
  }
  if (t && t->syntax && t->syntax->kind == N_TYPE_TUPLE) {
    return frontend_undefined(f);
  }
  return frontend_element(f, t);
}

static Symbol *property(Frontend *f, Type *object, const char *name, Type *type,
                        int optional) {
  Symbol *s = source_alloc(&f->arena, sizeof *s);
  s->name = name;
  s->type = type;
  s->optional = optional;
  s->next = object->properties;
  object->properties = s;
  return s;
}

static void own_property(Frontend *f, Type *object, const char *name, Type *type,
                         int optional) {
  for (Symbol **s = &object->properties; *s; s = &(*s)->next) {
    if (!strcmp((*s)->name, name)) {
      *s = (*s)->next;
      break;
    }
  }
  property(f, object, name, type, optional);
}

static void check_property_pair(Symbol *p, Symbol *q) {
  Node *here = p->declaration, *prior = q->declaration;
  int differences = here->flags ^ prior->flags;
  /* Getter-only access is read-only by inference, not by modifier. */
  if (prior->c || here->c) {
    differences &= ~F_READONLY;
  }
  if (differences & (F_OPTIONAL | F_READONLY | F_PRIVATE | F_PROTECTED)) {
    source_diagnostic(prior->source, prior->name_start,
                      "TS2687: All declarations of '%s' must have identical modifiers.",
                      p->name);
    source_diagnostic(here->source, here->name_start,
                      "TS2687: All declarations of '%s' must have identical modifiers.",
                      p->name);
  }
  if ((differences & F_OPTIONAL) || p->type->kind != q->type->kind ||
      !check_assignable(p->type, q->type, 0) ||
      !check_assignable(q->type, p->type, 0)) {
    source_diagnostic(
        here->source, here->name_start,
        (here->flags & F_PARAMETER_PROPERTY)
            ? "TS2403: Subsequent variable declarations must have the same type."
            : "TS2717: Subsequent property declarations must have the same type.");
  }
}

/* An override can make a protected member public. A private member has
 * one declaring class and can never be redeclared in a subclass. */
static int incompatible_access(Node *base, Node *derived) {
  return base && derived &&
         (((base->flags | derived->flags) & F_PRIVATE) ||
          ((derived->flags & F_PROTECTED) && !(base->flags & F_PROTECTED)));
}

/* Method signatures repeated under one name in the same declaration are
 * overloads. Calls try them in source order. */
static int append_overload(Type *object, Node *members, Node *member, Type *signature) {
  if (signature->kind != ZX_FUNCTION || !member->annotation ||
      member->annotation->kind != N_TYPE_FUNCTION) {
    return 0;
  }
  Symbol *first = object->properties;
  while (first && strcmp(first->name, member->text)) {
    first = first->next;
  }
  if (!first || !first->type || first->type->kind != ZX_FUNCTION) {
    return 0;
  }
  for (Node *earlier = members; earlier && earlier != member; earlier = earlier->next) {
    if (earlier == first->declaration) {
      if (first->optional != !!(member->flags & F_OPTIONAL)) {
        source_diagnostic(
            member->source, member->start,
            "TS2386: Overload signatures must all be optional or required.");
      }
      Type *tail = first->type;
      while (tail->next) {
        tail = tail->next;
      }
      tail->next = signature;
      return 1;
    }
  }
  return 0;
}

static Type *temporal_interface(Frontend *, const char *);

static Type *date_type(Frontend *f) {
  Type *t = frontend_primitive(f, ZX_OBJECT);
  t->name = "Date";
  for (size_t i = 0; i < sizeof date_methods / sizeof *date_methods; i++) {
    const DateMethod *method = &date_methods[i];
    Type *fn = frontend_primitive(f, ZX_FUNCTION);
    fn->receiver = t;
    fn->required = method->required;
    fn->arity = method->arity;
    fn->result = !strcmp(method->name, "toTemporalInstant")
                     ? temporal_interface(f, "Temporal.Instant")
                     : frontend_primitive(f, method->result);
    if (fn->arity) {
      fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
      for (size_t j = 0; j < fn->arity; j++) {
        Type *parameter = frontend_primitive(
            f, method->result == ZX_NUMBER ? ZX_NUMBER : TYPE_UNKNOWN);
        if (!strncmp(method->name, "toLocale", 8)) {
          parameter =
              j ? frontend_primitive(f, ZX_OBJECT) : frontend_locales_argument(f);
        }
        fn->parameters[j] = j >= fn->required
                                ? frontend_union(f, parameter, frontend_undefined(f))
                                : parameter;
      }
    }
    property(f, t, method->name, fn, 0);
  }
  return t;
}

Type *frontend_awaited(Frontend *f, Type *t) {
  if (t->kind == TYPE_PROMISE) {
    return frontend_awaited(f, t->element);
  }
  if (t->kind == TYPE_UNION) {
    return frontend_union(f, frontend_awaited(f, t->element),
                          frontend_awaited(f, t->result));
  }
  return t;
}

static Type *promise_item(Frontend *f, Type *value, int settled) {
  Type *item = frontend_awaited(f, value);
  if (!settled) {
    return item;
  }
  Type *record = frontend_primitive(f, ZX_OBJECT);
  property(f, record, "status", frontend_primitive(f, ZX_STRING), 0);
  property(f, record, "value", item, 1);
  property(f, record, "reason", frontend_primitive(f, TYPE_ANY), 1);
  return record;
}

/* Promise.all and allSettled preserve each position of a fixed tuple or
 * array literal. General iterables have only a common element type. */
static Type *promise_tuple(Frontend *f, Scope *scope, Node *arg, Type *input,
                           int settled) {
  int literal = arg->kind == N_ARRAY && !arg->b;
  if (!literal &&
      (!input->syntax || input->syntax->kind != N_TYPE_TUPLE || input->rest)) {
    return NULL;
  }
  Node *items = literal ? arg->items : input->syntax->items;
  for (Node *item = items; item; item = item->next) {
    if (literal && (item->flags & F_SPREAD)) {
      return NULL;
    }
  }
  Node *tuple = source_node(arg->source, N_TYPE_TUPLE, arg->start);
  Node **tail = &tuple->items;
  for (Node *item = items; item; item = item->next) {
    Type *type = literal ? frontend_infer(f, scope, item) : item->type;
    *tail = source_node(arg->source, N_TYPE_NAME, item->start);
    (*tail)->type = promise_item(f, type, settled);
    tail = &(*tail)->next;
  }
  return frontend_type(f, scope, tuple);
}

static Type *library_function(Frontend *, Type *, int, Type *, Type *, Type *);

Type *frontend_iterator(Frontend *f, Type *item) {
  Type *result = frontend_primitive(f, ZX_OBJECT);
  property(f, result, "done", frontend_primitive(f, ZX_BOOLEAN), 0);
  property(f, result, "value", frontend_union(f, item, frontend_undefined(f)), 0);
  Type *next = library_function(f, result, 0, NULL, NULL, NULL);
  Type *iterator = frontend_primitive(f, ZX_OBJECT);
  iterator->name = "ArrayIterator";
  iterator->result = item;
  property(f, iterator, "next", next, 0);
  Type *number = frontend_primitive(f, ZX_NUMBER),
       *boolean = frontend_primitive(f, ZX_BOOLEAN),
       *unknown = frontend_primitive(f, TYPE_UNKNOWN);
  Type *callback = library_function(f, unknown, 2, item, number, NULL);
  Type *reduce = library_function(f, item, 3, item, item, number);
  Type *limit = library_function(f, iterator, 1, number, NULL, NULL);
  property(f, iterator, "take", limit, 0);
  property(f, iterator, "drop", limit, 0);
  property(f, iterator, "toArray",
           library_function(f, array(f, item), 0, NULL, NULL, NULL), 0);
  property(f, iterator, "some", library_function(f, boolean, 1, callback, NULL, NULL),
           0);
  property(f, iterator, "every", library_function(f, boolean, 1, callback, NULL, NULL),
           0);
  property(f, iterator, "find",
           library_function(f, frontend_union(f, item, frontend_undefined(f)), 1,
                            callback, NULL, NULL),
           0);
  property(f, iterator, "forEach",
           library_function(f, frontend_primitive(f, ZX_VOID), 1, callback, NULL, NULL),
           0);
  property(f, iterator, "reduce", library_function(f, item, 1, reduce, item, NULL), 0);
  property(f, iterator, "filter",
           library_function(f, iterator, 1, callback, NULL, NULL), 0);
  property(f, iterator, "map", library_function(f, iterator, 1, callback, NULL, NULL),
           0);
  property(f, iterator, "flatMap",
           library_function(f, iterator, 1, callback, NULL, NULL), 0);
  return iterator;
}

#include "collection_types.h"

/* The iterator protocol has separate types for yielded, returned and sent values.
 * Async iterations await the result record, not each property of the record. */
static Type *iterator_record(Frontend *f, Type *value, int done) {
  Type *record = frontend_primitive(f, ZX_OBJECT);
  Type *flag = frontend_primitive(f, TYPE_LITERAL);
  flag->element = frontend_primitive(f, ZX_BOOLEAN);
  flag->name = done ? "true" : "false";
  property(f, record, "done", flag, !done);
  property(f, record, "value", value, 0);
  return record;
}

static Type *iteration_protocol(Frontend *f, Scope *scope, Node *use, int async,
                                int generator, Node *args) {
  Type *any = frontend_primitive(f, TYPE_ANY);
  if ((!generator && !args) ||
      (args && args->next && args->next->next && args->next->next->next)) {
    source_error(use->source, use->start, "TS2707: invalid iterator type arguments");
  }
  Type *item =
      args ? frontend_type(f, scope, args) : frontend_primitive(f, TYPE_UNKNOWN);
  Node *second = args ? args->next : NULL;
  Type *end = second ? frontend_type(f, scope, second) : any;
  Type *sent = second && second->next ? frontend_type(f, scope, second->next) : any;
  Type *result =
      frontend_union(f, iterator_record(f, item, 0), iterator_record(f, end, 1));
  if (async) {
    result = frontend_promise(f, result);
    end = frontend_union(f, end, frontend_promise(f, end));
  }
  Type *object = frontend_primitive(f, ZX_OBJECT);
  object->name = async ? (generator ? "AsyncGenerator" : "AsyncIterator")
                       : (generator ? "Generator" : "Iterator");
  object->result = item;
  property(f, object, "next", library_function(f, result, 0, sent, NULL, NULL), 0);
  property(f, object, "return", library_function(f, result, generator, end, NULL, NULL),
           !generator);
  property(f, object, "throw", library_function(f, result, generator, any, NULL, NULL),
           !generator);
  return object;
}

static Type *generator_callable(Frontend *f, Scope *scope, Node *use, int async,
                                int constructor) {
  if (use->items) {
    source_error(use->source, use->start,
                 "TS2315: generator function type is not generic");
  }
  Type *result = constructor ? generator_callable(f, scope, use, async, 0)
                             : iteration_protocol(f, scope, use, async, 1, NULL);
  Type *fn = library_function(f, result, 0,
                              frontend_primitive(f, constructor ? ZX_STRING : TYPE_ANY),
                              NULL, NULL);
  fn->rest = fn->constructor = fn->callable_constructor = 1;
  property(f, fn, "length", frontend_primitive(f, ZX_NUMBER), 0);
  property(f, fn, "name", frontend_primitive(f, ZX_STRING), 0);
  property(f, fn, "prototype", result, 0);
  return fn;
}

static Type *untyped_function(Frontend *f) {
  Type *any = frontend_primitive(f, TYPE_ANY);
  Type *fn = library_function(f, any, 0, any, NULL, NULL);
  fn->name = "Function";
  fn->rest = 1;
  return fn;
}

Type *frontend_arguments(Frontend *f) {
  Type *object = frontend_primitive(f, ZX_OBJECT);
  object->number_index = frontend_primitive(f, TYPE_ANY);
  property(f, object, "length", frontend_primitive(f, ZX_NUMBER), 0);
  property(f, object, "callee", untyped_function(f), 0);
  return object;
}

Type *frontend_bound_function(Frontend *f, Type *fn, size_t bound) {
  Type *result = frontend_primitive(f, ZX_FUNCTION);
  *result = *fn;
  result->receiver = NULL;
  size_t fixed = fn->arity - !!fn->rest;
  if (bound > fixed) {
    bound = fixed;
  }
  if (bound) {
    result->parameters += bound;
  }
  result->arity -= bound;
  result->required = bound >= fn->required ? 0 : fn->required - bound;
  return result;
}

static Type *instantiate_inferred_result(Frontend *, Scope *, Type *);

Type *frontend_function_member(Frontend *f, Type *fn, const char *name) {
  if (!strcmp(name, "name")) {
    return frontend_primitive(f, ZX_STRING);
  }
  if (!strcmp(name, "length")) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  /* A class prototype exposes the instance members, including their
   * parameter and return types when a method is replaced. */
  if (!strcmp(name, "prototype") && fn->constructor && fn->result && fn->syntax &&
      fn->syntax->kind == N_FUNCTION && (fn->syntax->flags & F_CLASS)) {
    if (fn->syntax->type_parameters) {
      /* The prototype is shared by every instantiation of a generic class. */
      Scope *local = frontend_scope(f, fn->syntax->scope, fn->syntax);
      for (Node *p = fn->syntax->type_parameters; p; p = p->next) {
        frontend_declare(f, local, p->text, p, 1)->type =
            frontend_primitive(f, TYPE_ANY);
      }
      return instantiate_inferred_result(f, local, fn->result);
    }
    return fn->result;
  }
  if (!strcmp(name, "prototype") || !strcmp(name, "arguments")) {
    return frontend_primitive(f, TYPE_ANY);
  }
  if (!strcmp(name, "caller")) {
    return untyped_function(f);
  }
  if (!strcmp(name, "toString")) {
    return library_function(f, frontend_primitive(f, ZX_STRING), 0, NULL, NULL, NULL);
  }
  int apply = !strcmp(name, "apply"), bind = !strcmp(name, "bind");
  if (!apply && !bind && strcmp(name, "call")) {
    return frontend_object_member(f, fn, name);
  }
  Type *receiver = fn->receiver               ? fn->receiver
                   : fn->constructor && !bind ? fn->result
                                              : frontend_primitive(f, TYPE_UNKNOWN);
  Type *result = fn->constructor ? frontend_primitive(f, ZX_VOID) : fn->result;
  if (apply) {
    Type *element = NULL;
    for (size_t i = 0; i < fn->arity; i++) {
      element = frontend_union(f, element, fn->parameters[i]);
    }
    Type *list = fn->name && !strcmp(fn->name, "Function")
                     ? frontend_primitive(f, TYPE_ANY)
                     : array(f, element ? element : frontend_primitive(f, TYPE_NEVER));
    return library_function(f, result, fn->required ? 2 : 1, receiver, list, NULL);
  }
  Type *method = frontend_primitive(f, ZX_FUNCTION);
  method->arity = fn->arity + 1;
  method->required = bind ? 1 : fn->required + 1;
  method->rest = fn->rest;
  method->takes_arguments = 1;
  method->implicit_receiver = 1;
  method->parameters =
      source_alloc(&f->arena, method->arity * sizeof *method->parameters);
  method->parameters[0] = receiver;
  for (size_t i = 0; i < fn->arity; i++) {
    method->parameters[i + 1] = fn->parameters[i];
  }
  method->result = bind ? frontend_bound_function(f, fn, 0) : result;
  return method;
}

static Type *accessor_function(Frontend *f, Type *receiver, Type *argument,
                               Type *result) {
  Type *fn = library_function(f, result, argument != NULL, argument, NULL, NULL);
  fn->receiver = receiver;
  return fn;
}

static Type *accessor_declaration(Frontend *f, Scope *scope, Node *use, int optional) {
  if (!use->items || !use->items->next || use->items->next->next) {
    source_error(use->source, use->start,
                 "TS2314: accessor type requires receiver and value types");
  }
  Type *object = frontend_primitive(f, ZX_OBJECT);
  Type *receiver = frontend_type(f, scope, use->items),
       *value = frontend_type(f, scope, use->items->next);
  property(f, object, "get", accessor_function(f, receiver, NULL, value), optional);
  property(f, object, "set",
           accessor_function(f, receiver, value, frontend_primitive(f, ZX_VOID)),
           optional);
  if (optional) {
    property(f, object, "init", accessor_function(f, receiver, value, value), 1);
  }
  return object;
}

static Type *array_like_declaration(Frontend *f, Scope *scope, Node *use, int concat) {
  if (!use->items || use->items->next) {
    source_error(use->source, use->start,
                 "TS2314: array-like type requires one type argument");
  }
  Type *object = frontend_primitive(f, ZX_OBJECT),
       *number = frontend_primitive(f, ZX_NUMBER);
  object->number_index = frontend_type(f, scope, use->items);
  object->readonly_array = 1;
  object->name = use->text;
  property(f, object, "length", number, 0);
  if (concat) {
    Type *string = frontend_primitive(f, ZX_STRING);
    property(f, object, "join", library_function(f, string, 0, string, NULL, NULL), 0);
    property(
        f, object, "slice",
        library_function(f, array(f, object->number_index), 0, number, number, NULL),
        0);
  }
  return object;
}

Type *frontend_proxy_handler(Frontend *f, Type *target) {
  Type *record = frontend_primitive(f, ZX_OBJECT),
       *any = frontend_primitive(f, TYPE_ANY);
  Type *key = frontend_union(f, frontend_primitive(f, ZX_STRING),
                             frontend_primitive(f, TYPE_SYMBOL));
  Type *boolean = frontend_primitive(f, ZX_BOOLEAN), *args = array(f, any);

  static const struct {
    const char *name;
    int count, property, predicate;
  } methods[] = {{"apply", 3, 0, 0},
                 {"construct", 3, 0, 0},
                 {"defineProperty", 3, 1, 1},
                 {"deleteProperty", 2, 1, 1},
                 {"get", 3, 1, 0},
                 {"getOwnPropertyDescriptor", 2, 1, 0},
                 {"getPrototypeOf", 1, 0, 0},
                 {"has", 2, 1, 1},
                 {"isExtensible", 1, 0, 1},
                 {"ownKeys", 1, 0, 0},
                 {"preventExtensions", 1, 0, 1},
                 {"set", 4, 1, 1},
                 {"setPrototypeOf", 2, 0, 1}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    const char *name = methods[i].name;
    Type *fn = frontend_primitive(f, ZX_FUNCTION);
    fn->arity = fn->required = methods[i].count;
    fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
    fn->parameters[0] = target;
    for (size_t j = 1; j < fn->arity; j++) {
      fn->parameters[j] = any;
    }
    if (methods[i].property) {
      fn->parameters[1] = key;
    }
    if (!strcmp(name, "apply")) {
      fn->parameters[2] = args;
    }
    if (!strcmp(name, "construct")) {
      fn->parameters[1] = args;
    }
    fn->result = methods[i].predicate       ? boolean
                 : !strcmp(name, "ownKeys") ? array(f, key)
                                            : any;
    property(f, record, name, fn, 1);
  }
  return record;
}

static Type *descriptor_type(Frontend *f, Type *value) {
  Type *t = frontend_primitive(f, ZX_OBJECT),
       *boolean = frontend_primitive(f, ZX_BOOLEAN);
  property(f, t, "enumerable", boolean, 1);
  property(f, t, "configurable", boolean, 1);
  property(f, t, "writable", boolean, 1);
  property(f, t, "value", value, 1);
  property(f, t, "get", library_function(f, value, 0, NULL, NULL, NULL), 1);
  property(f, t, "set",
           library_function(f, frontend_primitive(f, ZX_VOID), 1, value, NULL, NULL),
           1);
  return t;
}

Type *frontend_object_member(Frontend *f, Type *receiver, const char *name) {
  Type *result = NULL, *arg = NULL;
  if (!strcmp(name, "constructor")) {
    return untyped_function(f);
  }
  if (!strcmp(name, "valueOf")) {
    result = receiver;
  } else if (!strcmp(name, "toString") || !strcmp(name, "toLocaleString")) {
    result = frontend_primitive(f, ZX_STRING);
  } else if (!strcmp(name, "hasOwnProperty") || !strcmp(name, "propertyIsEnumerable") ||
             !strcmp(name, "isPrototypeOf")) {
    result = frontend_primitive(f, ZX_BOOLEAN);
    arg = !strcmp(name, "isPrototypeOf")
              ? frontend_primitive(f, TYPE_NON_PRIMITIVE)
              : frontend_union(f,
                               frontend_union(f, frontend_primitive(f, ZX_STRING),
                                              frontend_primitive(f, ZX_NUMBER)),
                               frontend_primitive(f, TYPE_SYMBOL));
  } else {
    return NULL;
  }
  Type *fn = library_function(f, result, arg != NULL, arg, NULL, NULL);
  property(f, fn, "call",
           library_function(f, result, 1 + (arg != NULL),
                            frontend_primitive(f, TYPE_UNKNOWN), arg, NULL),
           0);
  return fn;
}

static Type *instantiate_alias(Frontend *, Scope *, Symbol *, Node *);

/* Primitive values see the members of their global wrapper interface. A
 * module-local declaration with the same spelling does not augment it. */
Type *frontend_primitive_member(Frontend *f, Scope *scope, Type *receiver,
                                const char *name) {
  while (receiver && receiver->syntax && receiver->syntax->kind == N_TYPE_PARAMETER &&
         receiver->element) {
    receiver = receiver->element;
  }
  int kind = frontend_kind(receiver);
  if (receiver && receiver->kind == ZX_OBJECT && receiver->name) {
    if (!strcmp(receiver->name, "Number")) {
      kind = ZX_NUMBER;
    } else if (!strcmp(receiver->name, "String")) {
      kind = ZX_STRING;
    } else if (!strcmp(receiver->name, "Boolean")) {
      kind = ZX_BOOLEAN;
    }
  }
  const char *wrapper = receiver && receiver->kind == TYPE_SYMBOL ? "Symbol"
                        : kind == ZX_NUMBER                       ? "Number"
                        : kind == ZX_BOOLEAN                      ? "Boolean"
                        : kind == ZX_STRING                       ? "String"
                        : kind == ZX_ARRAY
                            ? receiver->readonly_array ? "ReadonlyArray" : "Array"
                            : NULL;
  if (!wrapper) {
    return NULL;
  }
  Symbol *symbol = frontend_find(scope, wrapper, 1);
  if (symbol && symbol->scope != f->library && symbol->scope != f->builtins &&
      !symbol->scope->owner && !symbol->scope->external_module && !symbol->checking &&
      symbol->declaration && symbol->declaration->kind == N_INTERFACE &&
      !(symbol->declaration->flags & (F_NAMESPACE | F_EXPORT))) {
    Type *box;
    if (kind == ZX_ARRAY && symbol->declaration->type_parameters) {
      Node *use = source_node(symbol->declaration->source, N_TYPE_NAME,
                              symbol->declaration->start);
      use->text = wrapper;
      use->items = source_node(use->source, N_TYPE_NAME, use->start);
      use->items->type = frontend_element(f, receiver);
      box = instantiate_alias(f, scope, symbol, use);
    } else {
      box = frontend_symbol_type(f, symbol);
    }
    for (Symbol *member = box ? box->properties : NULL; member; member = member->next) {
      if (!strcmp(member->name, name)) {
        return check_property(f, box, name);
      }
    }
  }
  if (kind == ZX_STRING) {
    const ZxStringMethod *method = frontend_string_method(name);
    /* Method references and indexed reads need the same arity and result
     * as direct calls. Keep optional arguments distinct from missing ones. */
    if (method) {
      Type *args[3] = {NULL, NULL, NULL};
      int rest = method->maximum == SIZE_MAX;
      size_t count = rest ? 1 : method->maximum;
      for (size_t i = 0; i < count; i++) {
        int parameter = i ? method->second : method->first;
        if (parameter == ZX_PATTERN) {
          args[i] =
              frontend_union(f, frontend_primitive(f, ZX_STRING), frontend_regexp(f));
        } else if (parameter == ZX_REPLACEMENT) {
          Type *text = frontend_primitive(f, ZX_STRING);
          Type *callback =
              library_function(f, text, 1, text, frontend_primitive(f, TYPE_ANY), NULL);
          callback->rest = 1;
          args[i] = frontend_union(f, text, callback);
        } else if (parameter == ZX_LOCALES) {
          args[i] =
              i == 2 ? frontend_primitive(f, ZX_OBJECT) : frontend_locales_argument(f);
        } else {
          args[i] = frontend_primitive(f, parameter);
        }
        if (!rest && i >= method->required) {
          args[i] = frontend_union(f, args[i], frontend_undefined(f));
        }
      }
      Type *fn = library_function(f, frontend_string_result(f, method),
                                  method->required, args[0], args[1], args[2]);
      fn->rest = rest;
      return fn;
    }
  }
  if (kind == ZX_NUMBER &&
      (!strcmp(name, "toString") || !strcmp(name, "toFixed") ||
       !strcmp(name, "toPrecision") || !strcmp(name, "toExponential"))) {
    Type *digits =
        frontend_union(f, frontend_primitive(f, ZX_NUMBER), frontend_undefined(f));
    return library_function(f, frontend_primitive(f, ZX_STRING), 0, digits, NULL, NULL);
  }
  return frontend_object_member(f, frontend_primitive(f, kind), name);
}

#define ZX_ERROR_NAME(id, name) #name,
static const char *const error_names[] = {ZX_ERROR_CLASSES(ZX_ERROR_NAME)};
#undef ZX_ERROR_NAME

Type *frontend_error_options(Frontend *f) {
  Type *options = frontend_primitive(f, ZX_OBJECT);
  options->name = "ErrorOptions";
  property(f, options, "cause", frontend_primitive(f, TYPE_UNKNOWN), 1);
  return options;
}

static Type *error_type(Frontend *f, int id) {
  Type *type = frontend_primitive(f, ZX_OBJECT),
       *string = frontend_primitive(f, ZX_STRING);
  type->name = error_names[id - ZX_BUILTIN_ERROR];
  property(f, type, "name", string, 0);
  property(f, type, "message", string, 0);
  property(f, type, "stack", string, 1);
  property(f, type, "cause", frontend_primitive(f, TYPE_UNKNOWN), 1);
  property(f, type, "toString", library_function(f, string, 0, NULL, NULL, NULL), 0);
  if (id == ZX_BUILTIN_AGGREGATE_ERROR) {
    property(f, type, "errors", array(f, frontend_primitive(f, TYPE_ANY)), 0);
  }
  if (id == ZX_BUILTIN_SUPPRESSED_ERROR) {
    property(f, type, "error", frontend_primitive(f, TYPE_ANY), 0);
    property(f, type, "suppressed", frontend_primitive(f, TYPE_ANY), 0);
  }
  return type;
}

static const char *const symbol_keys[] = {"asyncDispose",
                                          "asyncIterator",
                                          "dispose",
                                          "hasInstance",
                                          "isConcatSpreadable",
                                          "iterator",
                                          "match",
                                          "matchAll",
                                          "metadata",
                                          "replace",
                                          "search",
                                          "species",
                                          "split",
                                          "toPrimitive",
                                          "toStringTag",
                                          "unscopables",
                                          NULL};

static int symbol_key_name(const char *name) {
  for (size_t i = 0; symbol_keys[i]; i++) {
    if (!strcmp(name, symbol_keys[i])) {
      return 1;
    }
  }
  return 0;
}

static int symbol_key_access(Node *key) {
  if (!key || key->kind != N_GET) {
    return 0;
  }
  Type *receiver = key->a->type;
  return frontend_builtin(key) == ZX_BUILTIN_WELL_KNOWN_SYMBOL ||
         (receiver && receiver->library_name &&
          !strcmp(receiver->library_name, "SymbolConstructor") &&
          symbol_key_name(key->text));
}

/* Use the same member spelling as parse_member_name, after resolving the
 * constructor. A local object called Symbol does not define intrinsic keys. */
const char *frontend_symbol_key(Frontend *f, Node *key) {
  if (!symbol_key_access(key)) {
    return NULL;
  }
  size_t length = sizeof "[Symbol.]" + strlen(key->text);
  char *name = source_alloc(&f->arena, length);
  snprintf(name, length, "[Symbol.%s]", key->text);
  return name;
}

/* A string index cannot answer a symbol lookup, even when its spelling
 * happens to coincide with the compiler's display name for that symbol. */
Type *frontend_symbol_member(Frontend *f, Type *object, const char *name) {
  if (!name || !object) {
    return NULL;
  }
  if (object->kind == TYPE_UNION) {
    Type *left = frontend_symbol_member(f, object->element, name);
    Type *right = frontend_symbol_member(f, object->result, name);
    return left && right ? check_union(f, left, right) : NULL;
  }
  for (Symbol *p = object->properties; p; p = p->next) {
    if (strcmp(p->name, name)) {
      continue;
    }
    Node *decl = p->declaration;
    if (decl && !symbol_key_access(decl->d) && !symbol_key_access(decl->b)) {
      continue;
    }
    return p->optional ? check_union(f, p->type, frontend_undefined(f)) : p->type;
  }
  return NULL;
}

int frontend_disposal_key(Node *key) {
  if (!symbol_key_access(key)) {
    return -1;
  }
  return !strcmp(key->text, "dispose")        ? 0
         : !strcmp(key->text, "asyncDispose") ? 1
                                              : -1;
}

int frontend_stack_type(Type *type) {
  if (!type || !type->library_name) {
    return -1;
  }
  return !strcmp(type->library_name, "DisposableStack")        ? 0
         : !strcmp(type->library_name, "AsyncDisposableStack") ? 1
                                                               : -1;
}

Type *frontend_disposable(Frontend *f, int async, int stack) {
  Type *type = frontend_primitive(f, ZX_OBJECT),
       *nothing = frontend_primitive(f, ZX_VOID);
  type->library_name = stack ? (async ? "AsyncDisposableStack" : "DisposableStack")
                             : (async ? "AsyncDisposable" : "Disposable");
  Type *result = async ? frontend_promise(f, nothing) : nothing;
  Type *dispose = library_function(f, result, 0, NULL, NULL, NULL);
  type->disposal[async] = dispose;
  if (!stack) {
    return type;
  }
  Type *unknown = frontend_primitive(f, TYPE_UNKNOWN);
  Type *completion = async ? frontend_union(f, nothing, result) : nothing;
  Type *cleanup = library_function(f, completion, 0, NULL, NULL, NULL);
  Type *adopt = library_function(f, completion, 1, unknown, NULL, NULL);
  Type *resource =
      frontend_union(f, frontend_primitive(f, ZX_NULL), frontend_undefined(f));
  resource = frontend_union(f, resource, frontend_disposable(f, 0, 0));
  if (async) {
    resource = frontend_union(f, resource, frontend_disposable(f, 1, 0));
  }
  property(f, type, async ? "disposeAsync" : "dispose", dispose, 0);
  property(f, type, "disposed", frontend_primitive(f, ZX_BOOLEAN), 0);
  property(f, type, "move", library_function(f, type, 0, NULL, NULL, NULL), 0);
  property(f, type, "defer", library_function(f, nothing, 1, cleanup, NULL, NULL), 0);
  property(f, type, "adopt", library_function(f, unknown, 2, unknown, adopt, NULL), 0);
  property(f, type, "use", library_function(f, resource, 1, resource, NULL, NULL), 0);
  return type;
}

static Type *symbol_type(Frontend *f) {
  Type *symbol = frontend_primitive(f, TYPE_SYMBOL),
       *string = frontend_primitive(f, ZX_STRING);
  property(f, symbol, "description", frontend_union(f, string, frontend_undefined(f)),
           0);
  property(f, symbol, "toString", library_function(f, string, 0, NULL, NULL, NULL), 0);
  property(f, symbol, "valueOf", library_function(f, symbol, 0, NULL, NULL, NULL), 0);
  return symbol;
}

/* Symbol.prototype and the capitalized type describe the wrapper. Its
 * valueOf returns the primitive, so assignability only goes one way. */
static Type *boxed_symbol(Frontend *f) {
  Type *object = frontend_primitive(f, ZX_OBJECT);
  object->library_name = "Symbol";
  object->properties = symbol_type(f)->properties;
  return object;
}

Type *frontend_bigint(Frontend *f) {
  if (f->bigint) {
    return f->bigint;
  }
  Type *t = f->bigint = frontend_primitive(f, TYPE_BIGINT);
  Type *string = frontend_primitive(f, ZX_STRING),
       *number = frontend_primitive(f, ZX_NUMBER);
  property(f, t, "valueOf", library_function(f, t, 0, NULL, NULL, NULL), 0);
  property(f, t, "toString", library_function(f, string, 0, number, NULL, NULL), 0);
  property(f, t, "toLocaleString",
           library_function(f, string, 0, frontend_locales_argument(f),
                            frontend_primitive(f, ZX_OBJECT), NULL),
           0);
  return t;
}

/* Model callbacks independently. A void resolver can be called with no
 * argument and a rejection may carry an arbitrary reason. */
static Type *promise_callback(Frontend *f, Type *value, int reject) {
  Type *fn = frontend_primitive(f, ZX_FUNCTION);
  fn->arity = 1;
  fn->required = !reject && value->kind != ZX_VOID;
  fn->parameters = source_alloc(&f->arena, sizeof *fn->parameters);
  fn->parameters[0] = reject ? frontend_primitive(f, TYPE_ANY)
                             : frontend_union(f, value, frontend_promise(f, value));
  fn->result = frontend_primitive(f, ZX_VOID);
  return fn;
}

Type *frontend_promise_executor(Frontend *f, Type *value) {
  Type *fn = frontend_primitive(f, ZX_FUNCTION);
  fn->required = fn->arity = 2;
  fn->parameters = source_alloc(&f->arena, 2 * sizeof *fn->parameters);
  fn->parameters[0] = promise_callback(f, value, 0);
  fn->parameters[1] = promise_callback(f, value, 1);
  fn->result = frontend_primitive(f, ZX_VOID);
  return fn;
}

Type *frontend_resolvers(Frontend *f, Type *value) {
  Type *pair = frontend_primitive(f, ZX_OBJECT);
  property(f, pair, "promise", frontend_promise(f, value), 0);
  property(f, pair, "resolve", promise_callback(f, value, 0), 0);
  property(f, pair, "reject", promise_callback(f, value, 1), 0);
  return pair;
}

static int view_kind(const char *name) {
  for (int i = ZX_TA_BUFFER; i < ZX_TA_COUNT; i++) {
    if (!strcmp(name, zx_view_names[i])) {
      return i;
    }
  }
  return 0;
}

int frontend_view_call(Node *callee, int *op) {
  Node *owner = callee->kind == N_GET ? callee->a : callee;
  if (owner->kind != N_NAME) {
    return 0;
  }
  Symbol *s = frontend_resolve(owner->symbol);
  int kind = s && s->builtin == -2 ? view_kind(s->name) : 0;
  if (!kind) {
    return 0;
  }
  if (callee == owner) {
    *op = ZX_TA_NEW;
  } else if (kind == ZX_TA_U8 && !strcmp(callee->text, "fromHex")) {
    *op = ZX_TA_FROM_HEX;
  } else if (kind == ZX_TA_U8 && !strcmp(callee->text, "fromBase64")) {
    *op = ZX_TA_FROM_BASE64;
  } else if (kind == ZX_TA_BUFFER && !strcmp(callee->text, "isView")) {
    *op = ZX_TA_IS_VIEW;
  } else if (zx_buffer_kind(kind)) {
    return 0;
  } else if (kind != ZX_TA_DATA_VIEW && !strcmp(callee->text, "of")) {
    *op = ZX_TA_OF;
  } else if (kind != ZX_TA_DATA_VIEW && !strcmp(callee->text, "from")) {
    *op = ZX_TA_FROM;
  } else {
    return 0;
  }
  return kind;
}

static Type *regexp_array(Frontend *f, const char *name) {
  Type *number = frontend_primitive(f, ZX_NUMBER),
       *string = frontend_primitive(f, ZX_STRING);
  int indices = !strcmp(name, "RegExpIndicesArray");
  Type *item = indices ? array(f, number) : string;
  Type *result = array(f, item);
  result->name = name;
  Type *groups = frontend_primitive(f, ZX_OBJECT);
  groups->element = item;
  property(f, result, "groups", frontend_union(f, groups, frontend_undefined(f)), 1);
  if (!indices) {
    int optional = !strcmp(name, "RegExpMatchArray");
    property(f, result, "input",
             optional ? frontend_union(f, string, frontend_undefined(f)) : string,
             optional);
    property(f, result, "index",
             optional ? frontend_union(f, number, frontend_undefined(f)) : number,
             optional);
    property(
        f, result, "indices",
        frontend_union(f, regexp_array(f, "RegExpIndicesArray"), frontend_undefined(f)),
        1);
  }
  return result;
}

Type *frontend_regexp(Frontend *f) {
  Type *re = frontend_primitive(f, ZX_OBJECT),
       *string = frontend_primitive(f, ZX_STRING),
       *boolean = frontend_primitive(f, ZX_BOOLEAN);
  re->name = "RegExp";
  static const char *const flags[] = {"hasIndices",  "global", "ignoreCase",
                                      "multiline",   "dotAll", "unicode",
                                      "unicodeSets", "sticky", NULL};
  for (int i = 0; flags[i]; i++) {
    property(f, re, flags[i], boolean, 0);
  }
  property(f, re, "lastIndex", frontend_primitive(f, ZX_NUMBER), 0);
  property(f, re, "source", string, 0);
  property(f, re, "flags", string, 0);
  property(f, re, "exec",
           library_function(f,
                            frontend_union(f, regexp_array(f, "RegExpExecArray"),
                                           frontend_primitive(f, ZX_NULL)),
                            1, string, NULL, NULL),
           0);
  property(f, re, "test", library_function(f, boolean, 1, string, NULL, NULL), 0);
  property(f, re, "toString", library_function(f, string, 0, NULL, NULL, NULL), 0);
  return re;
}

Type *frontend_buffer_options(Frontend *f) {
  Type *t = frontend_primitive(f, ZX_OBJECT);
  property(f, t, "maxByteLength", frontend_primitive(f, ZX_NUMBER), 1);
  return frontend_union(f, t, frontend_undefined(f));
}

Type *frontend_view_type(Frontend *f, int kind) {
  return frontend_backed_view(f, kind, NULL);
}

Type *frontend_backed_view(Frontend *f, int kind, Type *buffer) {
  Type *number = frontend_primitive(f, ZX_NUMBER);
  Type *t =
      zx_buffer_kind(kind) || kind == ZX_TA_DATA_VIEW
          ? frontend_primitive(f, ZX_OBJECT)
          : array(f, kind == ZX_TA_BIG_I64 || kind == ZX_TA_BIG_U64 ? frontend_bigint(f)
                                                                    : number);
  t->numeric_view = kind;
  t->name = zx_view_names[kind];
  property(f, t, "byteLength", number, 0);
  if (zx_buffer_kind(kind)) {
    int shared = kind == ZX_TA_SHARED_BUFFER;
    Type *boolean = frontend_primitive(f, ZX_BOOLEAN);
    property(f, t, "maxByteLength", number, 0);
    property(f, t, shared ? "growable" : "resizable", boolean, 0);
    property(f, t, shared ? "grow" : "resize",
             library_function(f, frontend_primitive(f, ZX_VOID), 1, number, NULL, NULL),
             0);
    property(f, t, "slice", library_function(f, t, 0, number, number, NULL), 0);
    if (!shared) {
      property(f, t, "detached", boolean, 0);
      Type *transfer = library_function(f, t, 0, number, NULL, NULL);
      property(f, t, "transfer", transfer, 0);
      property(f, t, "transferToFixedLength", transfer, 0);
    }
  } else {
    property(f, t, "buffer",
             buffer && zx_buffer_kind(buffer->numeric_view)
                 ? buffer
                 : frontend_view_type(f, ZX_TA_BUFFER),
             0);
    property(f, t, "byteOffset", number, 0);
    if (kind == ZX_TA_DATA_VIEW) {
      /* Use the pinned Microsoft signatures for numeric accessors. */
      Node usage = {.text = "DataView"};
      Type *declaration = frontend_library_type(f, f->library, &usage);
      for (Symbol *p = declaration->properties; p; p = p->next) {
        if (p->type->kind == ZX_FUNCTION) {
          property(f, t, p->name, p->type, 0);
        }
      }
    } else {
      property(f, t, "BYTES_PER_ELEMENT", number, 0);
    }
  }
  return t;
}

/* Byte codecs use the upstream Uint8Array declarations, including the
 * literal option unions and the decoder's read/written result. */
Type *frontend_byte_codec(Frontend *f, Node *use, const char *name) {
  if (strcmp(name, "toHex") && strcmp(name, "setFromHex") && strcmp(name, "toBase64") &&
      strcmp(name, "setFromBase64")) {
    return NULL;
  }
  Node usage = {.source = use->source, .start = use->start, .text = "Uint8Array"};
  Type *declaration = frontend_library_type(f, use->scope, &usage);
  for (Symbol *p = declaration ? declaration->properties : NULL; p; p = p->next) {
    if (!strcmp(p->name, name)) {
      return p->type;
    }
  }
  source_error(use->source, use->start, "missing Uint8Array declaration for %s", name);
}

static Type *core_type(Frontend *f, const char *name, Type *argument) {
  if (!strcmp(name, "Element")) {
    return frontend_primitive(f, TYPE_ELEMENT);
  }
  Type *t = frontend_primitive(f, ZX_OBJECT);
  if (!strcmp(name, "Signal")) {
    property(f, t, "value", argument ? argument : frontend_primitive(f, TYPE_UNKNOWN),
             0);
  } else if (!strcmp(name, "Resource")) {
    property(f, t, "__ziranResource", frontend_primitive(f, ZX_NUMBER), 0);
    property(f, t, "mime", frontend_primitive(f, ZX_STRING), 0);
  } else if (!strcmp(name, "ImageHandle")) {
    property(f, t, "__ziranImage", frontend_primitive(f, ZX_NUMBER), 0);
    property(f, t, "mime", frontend_primitive(f, ZX_STRING), 0);
  } else if (!strcmp(name, "PinchEvent")) {
    const char *numbers[] = {"clientX", "clientY", "scale", "deltaX", "deltaY"};
    for (size_t i = 0; i < 5; i++) {
      property(f, t, numbers[i], frontend_primitive(f, ZX_NUMBER), 0);
    }
    property(f, t, "phase", frontend_primitive(f, ZX_STRING), 0);
  } else if (!strcmp(name, "SelectionEvent")) {
    property(f, t, "anchor", frontend_primitive(f, ZX_NUMBER), 0);
    property(f, t, "caret", frontend_primitive(f, ZX_NUMBER), 0);
  } else {
    static const char *numbers[] = {"clientX", "clientY", "button", "detail", NULL};
    static const char *booleans[] = {"shiftKey", "ctrlKey", "altKey", NULL};
    int numeric_count = !strcmp(name, "KeyEvent")     ? 0
                        : !strcmp(name, "WheelEvent") ? 2
                                                      : 4;
    for (int i = 0; i < numeric_count; i++) {
      property(f, t, numbers[i], frontend_primitive(f, ZX_NUMBER), 0);
    }
    for (int i = 0; booleans[i]; i++) {
      property(f, t, booleans[i], frontend_primitive(f, ZX_BOOLEAN), 0);
    }
    if (!strcmp(name, "WheelEvent")) {
      const char *deltas[] = {"deltaX", "deltaY", "deltaZ", "deltaMode"};
      for (int i = 0; i < 4; i++) {
        property(f, t, deltas[i], frontend_primitive(f, ZX_NUMBER), 0);
      }
    }
    if (!strcmp(name, "PointerEvent")) {
      property(f, t, "pointerType", frontend_primitive(f, ZX_STRING), 0);
    }
    if (!strcmp(name, "KeyEvent")) {
      property(f, t, "key", frontend_primitive(f, ZX_STRING), 0);
      property(f, t, "refresh", frontend_primitive(f, ZX_BOOLEAN), 1);
    }
  }
  return t;
}

static Type *function_result(Frontend *f, Scope *scope, Type *t, Node *parameters,
                             Node *result) {
  if (result->kind != N_TYPE_PREDICATE) {
    /* A function type has no value body to bind its parameter names. They
     * are nevertheless in scope for typeof in the return annotation. */
    if (result->kind == N_TYPE_QUERY) {
      Scope *signature = frontend_scope(f, scope, NULL);
      size_t index = 0;
      for (Node *p = parameters; p && index < t->arity; p = p->next, index++) {
        if (p->a && p->a->kind == N_NAME) {
          frontend_declare(f, signature, p->a->text, p, 0)->type = t->parameters[index];
        }
      }
      scope = signature;
    }
    return frontend_type(f, scope, result);
  }
  size_t i = 0;
  for (Node *p = parameters; p; p = p->next, i++) {
    if (p->a->kind == N_NAME && !strcmp(p->a->text, result->text)) {
      t->predicate_parameter = i;
      t->assertion = !!(result->flags & F_ASSERTS);
      t->predicate = result->a ? frontend_type(f, scope, result->a) : NULL;
      return frontend_primitive(f, t->assertion ? ZX_VOID : ZX_BOOLEAN);
    }
  }
  source_error(result->source, result->start, "unknown predicate parameter %s",
               result->text);
}

Node *frontend_copy_type_syntax(Arena *arena, Node *source) {
  if (!source) {
    return NULL;
  }
  Node *copy = source_alloc(arena, sizeof *copy);
  *copy = *source;
  copy->type = NULL;
  copy->a = frontend_copy_type_syntax(arena, source->a);
  copy->b = frontend_copy_type_syntax(arena, source->b);
  copy->c = frontend_copy_type_syntax(arena, source->c);
  copy->d = frontend_copy_type_syntax(arena, source->d);
  copy->items = frontend_copy_type_syntax(arena, source->items);
  copy->annotation = frontend_copy_type_syntax(arena, source->annotation);
  copy->next = frontend_copy_type_syntax(arena, source->next);
  return copy;
}

static Node *copy_type_syntax(Frontend *f, Node *source) {
  return frontend_copy_type_syntax(&f->arena, source);
}

static Type *mapped_value(Frontend *f, Scope *scope, Node *prop, Type *key) {
  Scope *local = frontend_scope(f, scope, prop);
  frontend_declare(f, local, prop->text, prop, 1)->type = key;
  return frontend_type(f, local, copy_type_syntax(f, prop->annotation));
}

/* Distinct enum members can denote one property key. Instantiate the
 * mapped value once with their union, including inside Extract and arrays. */
static Type *mapped_key_group(Frontend *f, Type *keys, const char *name) {
  if (keys->kind == TYPE_UNION) {
    return frontend_union(f, mapped_key_group(f, keys->element, name),
                          mapped_key_group(f, keys->result, name));
  }
  return keys->kind == TYPE_LITERAL && !strcmp(keys->name, name) ? keys : NULL;
}

/* Resolve a template key once every placeholder has a concrete spelling. */
static Type *mapped_template_key(Frontend *f, Type *key) {
  if (!key->syntax || key->syntax->kind != N_TYPE_TEMPLATE) {
    return key;
  }
  size_t length = 0;
  for (Node *span = key->syntax->items; span; span = span->next) {
    if (span->a && (!span->type || span->type->kind != TYPE_LITERAL)) {
      return key;
    }
    length += span->text_length + (span->a ? strlen(span->type->name) : 0);
  }
  char *text = source_alloc(&f->arena, length + 1), *end = text;
  for (Node *span = key->syntax->items; span; span = span->next) {
    memcpy(end, span->text, span->text_length);
    end += span->text_length;
    if (span->a) {
      size_t size = strlen(span->type->name);
      memcpy(end, span->type->name, size);
      end += size;
    }
  }
  *end = 0;
  return frontend_literal(f, &(Node){.text = text}, ZX_STRING);
}

static void mapped_member(Frontend *f, Type *object, Node *prop, Type *key, Type *value,
                          int optional) {
  if (key->kind == TYPE_NEVER) {
    return;
  }
  if (key->kind == TYPE_UNION) {
    mapped_member(f, object, prop, key->element, value, optional);
    mapped_member(f, object, prop, key->result, value, optional);
    return;
  }
  key = mapped_template_key(f, key);
  if (key->kind == TYPE_LITERAL &&
      (key->element->kind == ZX_STRING || key->element->kind == ZX_NUMBER)) {
    for (Symbol *p = prop->d ? object->properties : NULL; p; p = p->next) {
      if (!strcmp(p->name, key->name)) {
        p->type = frontend_union(f, p->type, value);
        p->optional &= optional;
        return;
      }
    }
    property(f, object, key->name, value, optional)->numeric_key =
        key->element->kind == ZX_NUMBER;
  } else if (key->kind == ZX_STRING) {
    object->element = frontend_union(f, object->element, value);
  } else if (key->kind == ZX_NUMBER) {
    object->number_index = frontend_union(f, object->number_index, value);
  } else if (key->kind == TYPE_SYMBOL) {
    object->symbol_index = frontend_union(f, object->symbol_index, value);
  } else {
    source_error(prop->source, prop->start, "TS2322: invalid mapped property key");
  }
}

static void map_type_keys(Frontend *f, Scope *scope, Type *object, Node *prop,
                          Type *key, Type *keys) {
  if (key->syntax && key->syntax->kind == N_TYPE_PARAMETER && key->element &&
      (key->element->kind == ZX_STRING || key->element->kind == ZX_NUMBER ||
       key->element->kind == TYPE_SYMBOL)) {
    prop->type = mapped_value(f, scope, prop, key);
    object->syntax = prop;
    mapped_member(f, object, prop, key->element, prop->type,
                  !!(prop->flags & F_OPTIONAL));
    return;
  }
  if (key->kind == TYPE_UNION && key->syntax && key->syntax->kind == N_TYPE_KEYOF) {
    /* Open mappings have no enumerable set of members yet. Check the
     * expression with the dependent key, then expand on instantiation. */
    prop->type = mapped_value(f, scope, prop, key);
    object->syntax = prop;
    if (prop->d) {
      Scope *local = frontend_scope(f, scope, prop);
      frontend_declare(f, local, prop->text, prop, 1)->type = key;
      frontend_type(f, local, copy_type_syntax(f, prop->d));
    }
    return;
  }
  if (key->kind == TYPE_UNION) {
    map_type_keys(f, scope, object, prop, key->element, keys);
    map_type_keys(f, scope, object, prop, key->result, keys);
    return;
  }
  if (key->kind == TYPE_NEVER) {
    return;
  }
  if (key->kind == TYPE_LITERAL && key->result && !prop->d) {
    for (Symbol *prior = object->properties; prior; prior = prior->next) {
      if (!strcmp(prior->name, key->name)) {
        return;
      }
    }
    Type *group = mapped_key_group(f, keys, key->name);
    property(f, object, key->name, mapped_value(f, scope, prop, group),
             !!(prop->flags & F_OPTIONAL));
    return;
  }
  /* Remapping changes the emitted name only. T[P] is evaluated with the
   * original key, including when several names map to one property. */
  Scope *local = frontend_scope(f, scope, prop);
  frontend_declare(f, local, prop->text, prop, 1)->type = key;
  Type *name = prop->d ? frontend_type(f, local, copy_type_syntax(f, prop->d)) : key;
  if (name->kind == TYPE_NEVER) {
    return;
  }
  int optional = !!(prop->flags & F_OPTIONAL);
  if (key->kind == TYPE_LITERAL && prop->a->kind == N_TYPE_KEYOF &&
      !(prop->flags & (F_OPTIONAL | F_DEFINITE))) {
    for (Symbol *p = prop->a->a->type->properties; p; p = p->next) {
      if (!strcmp(p->name, key->name)) {
        optional = p->optional;
        break;
      }
    }
  }
  Type *value = frontend_type(f, local, copy_type_syntax(f, prop->annotation));
  mapped_member(f, object, prop, name, value, optional);
}

// Assignability alone can discard optional fields contributed by the other
// operand, as in Omit<T, "group"> & {group?: U}.
static int covers_members(Type *base, Type *other) {
  if (base == other || base->kind != ZX_OBJECT || other->kind != ZX_OBJECT) {
    return 1;
  }
  if ((other->element && (!base->element || (base->readonly_string_index &&
                                             !other->readonly_string_index))) ||
      (other->number_index &&
       (!base->number_index ||
        (base->readonly_number_index && !other->readonly_number_index))) ||
      (other->symbol_index &&
       (!base->symbol_index ||
        (base->readonly_symbol_index && !other->readonly_symbol_index)))) {
    return 0;
  }
  for (Symbol *p = other->properties; p; p = p->next) {
    int writable = !p->declaration || !(p->declaration->flags & F_READONLY);
    if (p->optional || writable) {
      Symbol *q = base->properties;
      while (q && strcmp(p->name, q->name)) {
        q = q->next;
      }
      /* A writable constituent makes the intersection writable even if the
       * more specific type already supplies the entire property shape. */
      if ((!q && p->optional) ||
          (q && q->declaration && (q->declaration->flags & F_READONLY) && writable)) {
        return 0;
      }
    }
  }
  return 1;
}

static int decoratable_type(Type *t) {
  return t->kind == ZX_FUNCTION || t->kind == ZX_ARRAY || t->kind == ZX_STRING ||
         t->kind == ZX_NUMBER || t->kind == ZX_BOOLEAN;
}

static Type *intersect_types(Frontend *f, Type *a, Type *b, unsigned depth) {
  if (depth > 64) {
    return frontend_primitive(f, TYPE_NEVER);
  }
  /* Callable intersections expose overloads in declaration order. Never
   * append to an alias's own signature list: it may be used independently. */
  if (a->kind == ZX_FUNCTION && b->kind == ZX_FUNCTION && a != b) {
    Type *head = NULL, **tail = &head;
    Type *parts[] = {a, b};
    for (size_t i = 0; i < 2; i++) {
      Type *signature = parts[i];
      if (signature->next && signature->syntax &&
          signature->syntax->kind == N_FUNCTION && signature->syntax->c) {
        signature = signature->next;
      }
      for (; signature; signature = signature->next) {
        Type *copy = frontend_primitive(f, ZX_FUNCTION);
        *copy = *signature;
        copy->next = NULL;
        *tail = copy;
        tail = &copy->next;
      }
    }
    return head;
  }
  /* Distributing a type parameter's constraint loses its identity. */
  if (a->syntax && a->syntax->kind == N_TYPE_PARAMETER && check_assignable(a, b, 0)) {
    return a;
  }
  if (b->syntax && b->syntax->kind == N_TYPE_PARAMETER && check_assignable(b, a, 0)) {
    return b;
  }
  /* Intersect a parameter's union constraint with a primitive without
   * erasing the parameter itself. T & number still flows back to T. */
  for (int side = 0; side < 2; side++) {
    Type *parameter = side ? b : a, *other = side ? a : b;
    if (parameter->syntax && parameter->syntax->kind == N_TYPE_PARAMETER &&
        parameter->element && parameter->element->kind == TYPE_UNION &&
        (other->kind == ZX_STRING || other->kind == ZX_NUMBER ||
         other->kind == ZX_BOOLEAN || other->kind == TYPE_LITERAL ||
         other->kind == ZX_VOID || other->kind == ZX_NULL)) {
      Type *bound = intersect_types(f, parameter->element, other, depth + 1);
      if (bound->kind == TYPE_NEVER) {
        return bound;
      }
      Type *refined = frontend_primitive(f, parameter->kind);
      *refined = *parameter;
      refined->element = bound;
      return refined;
    }
  }
  if (a->syntax && a->syntax->kind == N_TYPE_PARAMETER && a->element && b->syntax &&
      b->syntax->kind == N_TYPE_PARAMETER && b->element &&
      ((a->element->kind == ZX_OBJECT && b->element->kind == ZX_OBJECT) ||
       a->element->kind == TYPE_UNION || b->element->kind == TYPE_UNION)) {
    return intersect_types(f, a->element, b->element, depth + 1);
  }
  if (a->kind == TYPE_UNION || b->kind == TYPE_UNION) {
    if (a->kind != TYPE_UNION) {
      return intersect_types(f, b, a, depth + 1);
    }
    Type *left = intersect_types(f, a->element, b, depth + 1);
    Type *right = intersect_types(f, a->result, b, depth + 1);
    return left->kind == TYPE_NEVER    ? right
           : right->kind == TYPE_NEVER ? left
                                       : frontend_union(f, left, right);
  }
  /* Preserve the runtime kind, including call signatures and overloads,
   * when the other operand adds named properties. */
  if (a->kind == ZX_OBJECT && decoratable_type(b)) {
    return intersect_types(f, b, a, depth + 1);
  }
  int decorated = b->kind == ZX_OBJECT && decoratable_type(a);
  if (!decorated) {
    if (check_assignable(a, b, 0) && covers_members(a, b)) {
      return a;
    }
    if (check_assignable(b, a, 0) && covers_members(b, a)) {
      return b;
    }
    /* An indexed read of A[] & B[] must satisfy both element types. */
    if (a->kind == ZX_ARRAY && b->kind == ZX_ARRAY && !a->numeric_view &&
        !b->numeric_view && !a->properties && !b->properties && a->element &&
        b->element) {
      Type *both = array(f, intersect_types(f, a->element, b->element, depth + 1));
      both->readonly_array = a->readonly_array && b->readonly_array;
      return both;
    }
    if (a->kind != ZX_OBJECT || b->kind != ZX_OBJECT) {
      return frontend_primitive(f, TYPE_NEVER);
    }
  }
  Type *out = frontend_primitive(f, a->kind);
  if (decorated) {
    *out = *a;
    out->properties = NULL;
  }
  if (!decorated) {
    out->element = a->element && b->element
                       ? intersect_types(f, a->element, b->element, depth + 1)
                   : a->element ? a->element
                                : b->element;
  }
  out->readonly_string_index =
      (a->readonly_string_index && (!b->element || b->readonly_string_index)) ||
      (!a->element && b->readonly_string_index);
  out->readonly_number_index =
      (a->readonly_number_index && (!b->number_index || b->readonly_number_index)) ||
      (!a->number_index && b->readonly_number_index);
  out->readonly_symbol_index =
      (a->readonly_symbol_index && (!b->symbol_index || b->readonly_symbol_index)) ||
      (!a->symbol_index && b->readonly_symbol_index);
  out->number_index =
      a->number_index && b->number_index
          ? intersect_types(f, a->number_index, b->number_index, depth + 1)
      : a->number_index ? a->number_index
                        : b->number_index;
  out->symbol_index =
      a->symbol_index && b->symbol_index
          ? intersect_types(f, a->symbol_index, b->symbol_index, depth + 1)
      : a->symbol_index ? a->symbol_index
                        : b->symbol_index;
  for (Symbol *p = a->properties; p; p = p->next) {
    property(f, out, p->name, p->type, p->optional)->declaration = p->declaration;
  }
  for (Symbol *p = b->properties; p; p = p->next) {
    Symbol *q = out->properties;
    while (q && strcmp(p->name, q->name)) {
      q = q->next;
    }
    if (q) {
      /* Mutually exclusive discriminants make the whole intersection
       * impossible. Other conflicts only make that field unwritable. */
      int discriminant =
          !p->optional && !q->optional &&
          (p->type->kind == TYPE_LITERAL || q->type->kind == TYPE_LITERAL);
      q->type = intersect_types(f, p->type, q->type, depth + 1);
      if (discriminant && q->type->kind == TYPE_NEVER) {
        return q->type;
      }
      q->optional &= p->optional;
      if (!p->declaration || !(p->declaration->flags & F_READONLY)) {
        q->declaration = p->declaration;
      }
    } else {
      property(f, out, p->name, p->type, p->optional)->declaration = p->declaration;
    }
  }
  return out;
}

/* A read can return any selected property. A write must work for every
 * possible selection, so it uses their intersection. */
Type *frontend_write_index(Frontend *f, Type *object, Type *key) {
  if (key->kind == TYPE_UNION && !(key->syntax && key->syntax->kind == N_TYPE_KEYOF)) {
    Type *left = frontend_write_index(f, object, key->element);
    Type *right = frontend_write_index(f, object, key->result);
    return left && right ? intersect_types(f, left, right, 0) : NULL;
  }
  return check_index(f, object, key);
}

static Type *property_key_union(Frontend *f) {
  Type *keys = frontend_union(f, frontend_primitive(f, ZX_STRING),
                              frontend_primitive(f, ZX_NUMBER));
  return frontend_union(f, keys, frontend_primitive(f, TYPE_SYMBOL));
}

static void augment_wrapper(Frontend *, Type *, const char *);

/* Represent a symbolic set of keys by its operand. The keys shared by a
 * union form an intersection, and the keys of an intersection form a union.
 * Keep both spellings equivalent without expanding PropertyKey itself. */
static Type *combined_keys(Frontend *f, Node *n, Type *left, Type *right) {
  if (left->kind != TYPE_UNION || right->kind != TYPE_UNION || !left->syntax ||
      left->syntax->kind != N_TYPE_KEYOF || !right->syntax ||
      right->syntax->kind != N_TYPE_KEYOF) {
    return NULL;
  }
  Node *operand = source_node(
      n->source, n->kind == N_TYPE_UNION ? N_TYPE_INTERSECTION : N_TYPE_UNION,
      n->start);
  operand->a = left->syntax->a;
  operand->b = right->syntax->a;
  Type *domain =
      frontend_primitive(f, operand->kind == N_TYPE_UNION ? TYPE_UNION : TYPE_UNKNOWN);
  domain->syntax = operand;
  domain->element = operand->a->type;
  domain->result = operand->b->type;
  operand->type = domain;
  Type *keys = property_key_union(f);
  keys->syntax = source_node(n->source, N_TYPE_KEYOF, n->start);
  keys->syntax->a = operand;
  return keys;
}

static Type *type_keys(Frontend *f, Type *object, Node *syntax, unsigned depth) {
  if (!object || depth > 64) {
    return frontend_primitive(f, TYPE_NEVER);
  }
  if (object->kind == TYPE_UNION) {
    Type *left = type_keys(f, object->element, syntax, depth + 1);
    Type *right = type_keys(f, object->result, syntax, depth + 1);
    if (left->syntax == syntax && right->syntax == syntax) {
      return left;
    }
    return intersect_types(f, left, right, 0);
  }
  if (object->kind == TYPE_UNKNOWN && object->syntax &&
      object->syntax->kind == N_TYPE_INTERSECTION) {
    Type *keys = property_key_union(f);
    keys->syntax = syntax;
    return keys;
  }
  int generic = object->syntax && object->syntax->kind == N_TYPE_PARAMETER;
  if (generic && object->element &&
      (object->element->kind == ZX_OBJECT || object->element->kind == ZX_ARRAY ||
       object->element->kind == ZX_FUNCTION)) {
    return type_keys(f, object->element, syntax, depth + 1);
  }
  if (generic || object->kind == TYPE_INDEXED || object->kind == TYPE_ANY ||
      object->kind == TYPE_NEVER) {
    Type *keys = property_key_union(f);
    /* The upper bound of an unresolved key is PropertyKey. Preserve the
     * operand so an arbitrary key cannot be assigned to keyof T. */
    if (generic || object->kind == TYPE_INDEXED) {
      keys->syntax = syntax;
    }
    return keys;
  }
  if (object->kind == TYPE_UNKNOWN || object->kind == TYPE_NON_PRIMITIVE ||
      object->kind == ZX_VOID || object->kind == ZX_NULL) {
    return frontend_primitive(f, TYPE_NEVER);
  }
  Type *keys = NULL;
  if (object->kind == ZX_ARRAY) {
    keys = frontend_union(f, frontend_primitive(f, ZX_NUMBER),
                          frontend_literal(f, &(Node){.text = "length"}, ZX_STRING));
  } else if (object->kind == ZX_OBJECT || object->kind == ZX_FUNCTION) {
    if (object->element) {
      keys = frontend_union(f, frontend_primitive(f, ZX_STRING),
                            frontend_primitive(f, ZX_NUMBER));
    } else if (object->number_index) {
      keys = frontend_primitive(f, ZX_NUMBER);
    }
    if (object->symbol_index) {
      keys = frontend_union(f, keys, frontend_primitive(f, TYPE_SYMBOL));
    }
  } else if (object->kind == TYPE_LITERAL) {
    return type_keys(f, object->element, syntax, depth + 1);
  } else {
    /* Use the same public members for a primitive as for its wrapper. */
    const char *wrapper = object->kind == ZX_STRING   ? "String"
                          : object->kind == ZX_NUMBER ? "Number"
                                                      : NULL;
    if (wrapper) {
      Type *shape = frontend_primitive(f, ZX_OBJECT);
      augment_wrapper(f, shape, wrapper);
      return type_keys(f, shape, syntax, depth + 1);
    }
    keys = frontend_literal(f, &(Node){.text = "valueOf"}, ZX_STRING);
    if (object->kind != ZX_BOOLEAN) {
      keys = frontend_union(
          f, keys, frontend_literal(f, &(Node){.text = "toString"}, ZX_STRING));
    }
  }
  Type *indexes = keys;
  for (Symbol *member = object->properties; member; member = member->next) {
    if (member->declaration &&
        (member->declaration->flags & (F_PRIVATE | F_PROTECTED))) {
      continue;
    }
    Node *decl = member->declaration;
    int numeric = member->numeric_key ||
                  (decl && decl->kind == N_PROPERTY &&
                   ((decl->d && decl->d->kind == N_NUMBER) ||
                    (decl->source && decl->name_start < decl->source->length &&
                     isdigit((unsigned char)decl->source->text[decl->name_start]))));
    Type *key = frontend_primitive(f, TYPE_LITERAL);
    key->name = member->name;
    key->element = frontend_primitive(f, numeric ? ZX_NUMBER : ZX_STRING);
    key->syntax = syntax;
    if (!indexes || !check_assignable(key, indexes, 0)) {
      keys = frontend_union(f, keys, key);
    }
  }
  return keys ? keys : frontend_primitive(f, TYPE_NEVER);
}

#include "generic_types.h"
#include "utility_types.h"
#include "member_types.h"

static void set_index_type(Type *object, Type *key, Type *value, int readonly) {
  if (key->kind == TYPE_UNION) {
    set_index_type(object, key->element, value, readonly);
    set_index_type(object, key->result, value, readonly);
  } else if (key->kind == TYPE_SYMBOL) {
    object->symbol_index = value;
    object->readonly_symbol_index = readonly;
  } else if (key->kind == ZX_NUMBER) {
    object->number_index = value;
    object->readonly_number_index = readonly;
  } else {
    object->element = value;
    object->readonly_string_index = readonly;
  }
}

/* Record<K, V> has required properties for finite keys and index
 * signatures only for open key domains. Preserve both in mixed unions. */
static void record_keys(Frontend *f, Type *object, Type *key, Type *value) {
  if (key->kind == TYPE_UNION) {
    record_keys(f, object, key->element, value);
    record_keys(f, object, key->result, value);
  } else if (key->kind == TYPE_LITERAL &&
             (key->element->kind == ZX_STRING || key->element->kind == ZX_NUMBER)) {
    property(f, object, key->name, value, 0);
  } else if (key->kind != TYPE_NEVER) {
    set_index_type(object, key, value, 0);
  }
}

/* A class field being initialized has no completed property symbol yet.
 * Use the declaring receiver to distinguish a self-read from a read of
 * the same key on another instance. The parser reports the cycle. */
static Type *infer_field(Frontend *f, Scope *scope, Node *owner, Node *field,
                         Node *init) {
  if ((owner->flags & F_CLASS) && init && init->kind == N_GET &&
      init->a->kind == N_NAME && init->a->symbol && field->text &&
      !strcmp(init->text, field->text)) {
    Node *decl = init->a->symbol->declaration;
    Node *receiver = decl && decl->kind == N_BIND ? decl->b : NULL;
    if (receiver && (receiver == owner ||
                     (receiver->kind == N_CAST && receiver->annotation == owner &&
                      !strcmp(init->a->text, "this")))) {
      return frontend_primitive(f, TYPE_ANY);
    }
  }
  return frontend_infer(f, scope, init);
}

/* Follow declaration identities before instantiating a generic base. A
 * cyclic heritage chain otherwise expands fresh argument lists forever. */
static Node *class_parent_shape(Node *shape) {
  Node *base = shape ? shape->c : NULL;
  if (!base || !shape->symbol || !base->text ||
      (base->kind != N_TYPE_NAME && base->kind != N_TYPE_INITIALIZER)) {
    return NULL;
  }
  Symbol *value = frontend_find(shape->symbol->scope, base->text, 0);
  Node *decl = value ? value->declaration : NULL;
  if (base->kind == N_TYPE_INITIALIZER && decl && decl->kind == N_BIND) {
    Node *captured = decl->b;
    if (captured && captured->kind == N_GET && captured->a->kind == N_NAME) {
      size_t length = strlen(captured->a->text) + strlen(captured->text) + 2;
      char *qualified = source_alloc(shape->source->arena, length);
      snprintf(qualified, length, "%s.%s", captured->a->text, captured->text);
      Symbol *type = frontend_find(shape->symbol->scope, qualified, 1);
      Node *member = type ? type->declaration : NULL;
      if (member && member->annotation && (member->annotation->flags & F_CLASS)) {
        return member->annotation;
      }
    }
    value = captured && captured->kind == N_NAME ? captured->symbol : NULL;
    decl = value ? value->declaration : NULL;
  }
  Node *factory = decl && decl->kind == N_BIND ? decl->b : NULL;
  return factory && factory->kind == N_FUNCTION && (factory->flags & F_CLASS)
             ? factory->annotation
             : NULL;
}

static int circular_heritage(Node *shape) {
  Node *slow = shape, *fast = shape;
  do {
    slow = class_parent_shape(slow);
    fast = class_parent_shape(class_parent_shape(fast));
  } while (slow && fast && slow != fast);
  if (!slow || slow != shape) {
    return 0;
  }
  do {
    source_diagnostic(
        slow->source, slow->name_start,
        "TS2506: '%s' is referenced directly or indirectly in its own base expression.",
        slow->text);
    slow = class_parent_shape(slow);
  } while (slow != shape);
  return 1;
}

static Node *class_member_named(Node *shape, const char *name) {
  for (Node *prop = shape ? shape->items : NULL; prop; prop = prop->next) {
    if (prop->text && !strcmp(prop->text, name)) {
      return prop;
    }
  }
  return NULL;
}

/* A bare value identifier cannot implicitly read a class property. Distinguish
 * a missing receiver from an undeclared variable in TypeScript diagnostics. */
static int missing_receiver(Scope *scope, const char *name) {
  for (; scope; scope = scope->parent) {
    Node *owner = scope->owner;
    if (!owner || owner->kind != N_FUNCTION) {
      continue;
    }
    if (owner->flags & F_CLASS) {
      if (class_member_named(owner->annotation, name)) {
        return 2663;
      }
      return class_member_named(owner->b, name) ? 2662 : 0;
    }
    if (owner->flags & F_ORDINARY_FUNCTION) {
      break;
    }
  }
  return 0;
}

static Type *pattern_type(Frontend *, Node *, const char *, Type *);

/* Use ZX's Unicode conversion for the intrinsic string mappings. Like
 * JavaScript, Capitalize and Uncapitalize alter just the first UTF-16 unit. */
char *frontend_map_string(const char *mapping, const char *text) {
  ZxRuntime runtime = {0};
  ZxValue input = zx_utf8(&runtime, text);
  int upper = !strcmp(mapping, "Uppercase") || !strcmp(mapping, "Capitalize");
  int first = !strcmp(mapping, "Capitalize") || !strcmp(mapping, "Uncapitalize");
  ZxValue part = first && input.heap->length > 1
                     ? zx_string(&runtime, input.heap->text, 1)
                     : input;
  ZxValue result =
      zx_method(&runtime, part,
                zx_utf8(&runtime, upper ? "toUpperCase" : "toLowerCase"), NULL, 0);
  if (first && input.heap->length > 1) {
    ZxValue tail = zx_string(&runtime, input.heap->text + 1, input.heap->length - 1);
    result = zx_binary(&runtime, 0, result, tail);
  }
  char *mapped = zx_to_utf8(&runtime, result);
  zx_dispose(&runtime);
  return mapped;
}

static Type *string_mapping(Frontend *f, Node *n, Type *input) {
  if (input->kind == TYPE_UNION) {
    return frontend_union(f, string_mapping(f, n, input->element),
                          string_mapping(f, n, input->result));
  }
  if (input->kind == TYPE_LITERAL && input->element->kind == ZX_STRING) {
    char *mapped = frontend_map_string(n->text, input->name);
    const char *text = source_text(&f->arena, mapped, strlen(mapped));
    free(mapped);
    return frontend_literal(f, &(Node){.text = text}, ZX_STRING);
  }
  if (input->kind == TYPE_NEVER) {
    return input;
  }
  Type *mapped = frontend_primitive(f, ZX_STRING);
  mapped->syntax = n;
  mapped->element = input;
  return mapped;
}

static int signature_type_name(Scope *scope, const char *name) {
  if (frontend_find(scope, name, 1) || view_kind(name)) {
    return 1;
  }
  static const char *const builtins[] = {"string",    "number",   "boolean",
                                         "symbol",    "object",   "any",
                                         "unknown",   "bigint",   "never",
                                         "undefined", "Array",    "ReadonlyArray",
                                         "Promise",   "Function", "Object",
                                         "String",    "Number",   "Boolean",
                                         "BigInt",    "Symbol",   "SymbolConstructor",
                                         "Date",      "RegExp",   "Map",
                                         "Set",       "Error",    "Iterator",
                                         "Iterable",  "Record",   "Partial",
                                         "Required",  "Pick",     "Omit",
                                         "Readonly",  NULL};
  for (size_t i = 0; builtins[i]; i++) {
    if (!strcmp(name, builtins[i])) {
      return 1;
    }
  }
  return 0;
}

/* A class and its polymorphic this have the same shape. Track which
 * declarations depend on the receiver, including aliases of this. */
static int this_annotation(Node *type) {
  return type && type->kind == N_TYPE_NAME && !strcmp(type->text, "this");
}

static int receiver_value(Node *, unsigned *);

/* An inferred return follows the receiver only if every return does. */
static int receiver_returns(Node *n, unsigned *budget) {
  if (!n || n->kind == N_FUNCTION) {
    return 0;
  }
  if (!*budget) {
    return -1;
  }
  --*budget;
  if (n->kind == N_RETURN) {
    return receiver_value(n->a, budget) ? 1 : -1;
  }
  int found = 0;
  Node *child[] = {n->a, n->b, n->c, n->d};
  for (size_t i = 0; i < 4; i++) {
    int result = receiver_returns(child[i], budget);
    if (result < 0) {
      return -1;
    }
    found |= result;
  }
  for (Node *item = n->items; item; item = item->next) {
    int result = receiver_returns(item, budget);
    if (result < 0) {
      return -1;
    }
    found |= result;
  }
  return found;
}

static int receiver_member(Node *field, int call, unsigned *budget) {
  if (!field || field->kind != N_PROPERTY) {
    return 0;
  }
  if (!call) {
    return field->annotation ? this_annotation(field->annotation)
                             : receiver_value(field->b, budget);
  }
  Node *fn = field->b;
  if (!fn || fn->kind != N_FUNCTION) {
    return field->annotation && field->annotation->kind == N_TYPE_FUNCTION &&
           this_annotation(field->annotation->a);
  }
  if (fn->annotation) {
    return this_annotation(fn->annotation);
  }
  return receiver_returns(fn->a, budget) > 0;
}

static int receiver_value(Node *expr, unsigned *budget) {
  if (!expr || !*budget) {
    return 0;
  }
  --*budget;
  if (expr->kind == N_CAST) {
    return this_annotation(expr->annotation);
  }
  if (expr->kind == N_CONDITIONAL) {
    return receiver_value(expr->b, budget) && receiver_value(expr->c, budget);
  }
  if (expr->kind == N_NAME) {
    if (expr->text && !strcmp(expr->text, "this")) {
      return 1;
    }
    Node *decl = expr->symbol ? expr->symbol->declaration : NULL;
    if (!decl || (decl->kind != N_BIND && decl->kind != N_PARAM)) {
      return 0;
    }
    return decl->annotation ? this_annotation(decl->annotation)
                            : decl->kind == N_BIND && receiver_value(decl->b, budget);
  }
  int call = expr->kind == N_CALL && !(expr->flags & F_CONSTRUCT);
  Node *access = call ? expr->a : expr;
  const char *name = access->kind == N_GET ? access->text
                     : access->kind == N_INDEX && access->b->kind == N_STRING
                         ? access->b->text
                         : NULL;
  if (!name || !access->a->type || !receiver_value(access->a, budget)) {
    return 0;
  }
  for (Symbol *p = access->a->type->properties; p; p = p->next) {
    if (!strcmp(name, p->name)) {
      return receiver_member(p->declaration, call, budget);
    }
  }
  return 0;
}

int check_receiver_value(Node *expr) {
  unsigned budget = 512;
  return receiver_value(expr, &budget);
}

/* A class-like value can have several construct signatures. Heritage selects
 * by the number of type arguments before any super call supplies values.
 * Keep the whole selected overload set for a forwarding constructor. */
static Type *heritage_signatures(Frontend *f, Scope *scope, Node *query, Type *value) {
  Node name = {.kind = N_NAME,
               .source = query->source,
               .start = query->start,
               .text = query->text,
               .annotation = query->items};
  Node call = {.kind = N_CALL,
               .flags = F_CONSTRUCT,
               .source = query->source,
               .start = query->start,
               .a = &name};
  Type *first = NULL, **tail = &first;
  for (Type *sig = value; sig; sig = sig->next) {
    if (!sig->constructor) {
      continue;
    }
    int generic = sig->syntax && sig->syntax->type_parameters;
    if (generic ? !explicit_arity(sig, query->items) : query->items != NULL) {
      continue;
    }
    Type *match = generic ? instantiate_signature(f, scope, &call, sig, NULL, NULL,
                                                  CALL_ARGUMENTS)
                          : sig;
    if (match->kind != ZX_FUNCTION) {
      return match;
    }
    if (first && (!check_assignable(match->result, first->result, 0) ||
                  !check_assignable(first->result, match->result, 0))) {
      source_diagnostic(
          query->source, query->start,
          "TS2510: Base constructors must all have the same return type.");
    }
    Type *copy = frontend_primitive(f, ZX_FUNCTION);
    *copy = *match;
    copy->next = NULL;
    *tail = copy;
    tail = &copy->next;
  }
  if (!first) {
    source_diagnostic(
        query->source, query->start,
        "TS2508: No base constructor has the specified number of type arguments.");
    for (Node *arg = query->items; arg; arg = arg->next) {
      frontend_type(f, scope, arg);
    }
    return frontend_primitive(f, TYPE_ANY);
  }
  return first;
}

Type *frontend_type(Frontend *f, Scope *scope, Node *n) {
  if (!n) {
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  if (n->type) {
    return n->type;
  }
  Type *t = NULL;
  switch (n->kind) {
  case N_TYPE_INTRINSIC:
    /* Compiler-provided aliases use a marker with the same any type as TS. */
    return n->type = frontend_primitive(f, TYPE_ANY);
  case N_TYPE_NAME: {
    const char *name = n->text;
    if (n->flags & F_TYPE_ONLY) {
      if (!frontend_find(f->builtins, name, 1)) {
        source_error(n->source, n->start, "unknown core import %s", name);
      }
      return n->type = core_type(f, name,
                                 n->items ? frontend_type(f, scope, n->items) : NULL);
    }
    if (!strcmp(name, "this")) {
      Symbol *receiver = frontend_find(scope, "this", 1);
      if (receiver && receiver->type) {
        return n->type = receiver->type;
      }
      for (Scope *current = scope; current; current = current->parent) {
        Node *owner = current->owner;
        if (owner && owner->kind == N_INTERFACE && owner->annotation) {
          /* The first call signature is constructed before its enclosing
           * object. Both forms of `this` denote that same receiver. */
          Node *body = owner->annotation;
          if (body->type || (body->a && body->a->type)) {
            return n->type = body->type ? body->type : body->a->type;
          }
        }
        if (owner && owner->annotation &&
            ((owner->kind == N_FUNCTION && (owner->flags & F_CLASS)) ||
             (owner->kind == N_TYPE && (owner->annotation->flags & F_CLASS)))) {
          return n->type = frontend_type(f, current, owner->annotation);
        }
      }
      source_diagnostic(n->source, n->start,
                        "TS2526: A 'this' type is available only in a non-static "
                        "member of a class or interface.");
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    /* A static member sees its own generic parameters, but a class parameter
     * still hides an outer type with the same name. */
    Symbol *binding = frontend_find(scope, name, 1);
    if (!binding && !strncmp(name, "globalThis.", 11)) {
      Scope *global = scope;
      while (global->parent && global->parent != f->builtins) {
        global = global->parent;
      }
      binding =
          frontend_find(global->external_module ? f->builtins : global, name + 11, 1);
    }
    for (Scope *s = scope; s && (!binding || s != binding->scope); s = s->parent) {
      Node *owner = s->owner;
      if (owner && owner->kind == N_BLOCK && !(owner->flags & F_NULL_BASE)) {
        for (Node *param = owner->type_parameters; param; param = param->next) {
          if (!strcmp(name, param->text)) {
            source_diagnostic(
                n->source, n->start,
                "TS2302: Static members cannot reference class type parameters.");
            return n->type = frontend_primitive(f, TYPE_ANY);
          }
        }
      }
    }
    static const char *const primitives[] = {"void", "number", "boolean", "string",
                                             NULL};
    for (int i = 0; primitives[i]; i++) {
      if (!strcmp(name, primitives[i])) {
        return n->type = frontend_primitive(f, i);
      }
    }
    if (!strcmp(name, "TemplateStringsArray")) {
      return n->type = frontend_template_strings(f);
    }
    if (!strcmp(name, "SymbolConstructor") && !frontend_find(scope, name, 1)) {
      Type *symbol = symbol_type(f), *string = frontend_primitive(f, ZX_STRING);
      Type *description = frontend_union(f, string, frontend_primitive(f, ZX_NUMBER));
      Type *ctor = library_function(f, symbol, 0, description, NULL, NULL);
      ctor->library_name = "SymbolConstructor";
      property(f, ctor, "prototype", boxed_symbol(f), 0);
      property(f, ctor, "for", library_function(f, symbol, 1, string, NULL, NULL), 0);
      property(f, ctor, "keyFor",
               library_function(f, frontend_union(f, string, frontend_undefined(f)), 1,
                                symbol, NULL, NULL),
               0);
      for (size_t i = 0; symbol_keys[i]; i++) {
        property(f, ctor, symbol_keys[i], symbol, 0);
      }
      return n->type = ctor;
    }
    if (!strcmp(name, "Symbol")) {
      return n->type = boxed_symbol(f);
    }
    if (!strcmp(name, "unique symbol")) {
      n->type = symbol_type(f);
      n->type->syntax = n;
      return n->type;
    }
    if (!strcmp(name, "symbol")) {
      return n->type = symbol_type(f);
    }
    if (!strcmp(name, "object")) {
      return n->type = frontend_primitive(f, TYPE_NON_PRIMITIVE);
    }
    if (!strcmp(name, "bigint")) {
      return n->type = frontend_bigint(f);
    }
    if (!strcmp(name, "undefined")) {
      return n->type = frontend_undefined(f);
    }
    if (!strcmp(name, "never")) {
      return n->type = frontend_primitive(f, TYPE_NEVER);
    }
    if (!strcmp(name, "null")) {
      return n->type = frontend_primitive(f, ZX_NULL);
    }
    if (!strcmp(name, "any")) {
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    if (!strcmp(name, "unknown") || !strcmp(name, "const")) {
      return n->type = frontend_primitive(f, TYPE_UNKNOWN);
    }
    if (!strcmp(name, "IteratorReturnResult") || !strcmp(name, "IteratorYieldResult")) {
      if (!n->items || n->items->next) {
        source_error(n->source, n->start, "TS2314: expected one iterator result type");
      }
      int done = !strcmp(name, "IteratorReturnResult");
      return n->type = iterator_record(f, frontend_type(f, scope, n->items), done);
    }
    if (!strcmp(name, "ErrorOptions")) {
      return n->type = frontend_error_options(f);
    }
    for (size_t i = 0; i < sizeof error_names / sizeof *error_names; i++) {
      if (!strcmp(name, error_names[i])) {
        return n->type = error_type(f, ZX_BUILTIN_ERROR + (int)i);
      }
    }
    if (collection_id(name)) {
      return n->type = frontend_collection(
                 f, name, n->items ? frontend_type(f, scope, n->items) : NULL,
                 n->items && n->items->next ? frontend_type(f, scope, n->items->next)
                                            : NULL);
    }
    if (!strcmp(name, "PromiseWithResolvers")) {
      return n->type = frontend_resolvers(f, frontend_type(f, scope, n->items));
    }
    if (!strcmp(name, "Date")) {
      return n->type = date_type(f);
    }
    /* A locally declared Promise has its own then signatures. The intrinsic
     * reaction checker only applies to the global promise types. */
    Symbol *s = frontend_resolve(binding);
    if ((!strcmp(name, "Promise") || !strcmp(name, "PromiseLike")) &&
        (!s || s->scope == f->library || s->scope == f->builtins ||
         (!s->scope->owner && s->declaration && s->declaration->kind == N_INTERFACE &&
          !(s->declaration->flags & (F_NAMESPACE | F_EXPORT))))) {
      return n->type = frontend_promise(f, n->items ? frontend_type(f, scope, n->items)
                                                    : NULL);
    }
    if (!strcmp(name, "Array") || !strcmp(name, "ReadonlyArray")) {
      t = array(f, frontend_type(f, scope, n->items));
      t->readonly_array = !strcmp(name, "ReadonlyArray");
      return n->type = t;
    }
    if (!strcmp(name, "ThisType") &&
        (!s || s->scope == f->library || s->scope == f->builtins)) {
      if (!n->items || n->items->next) {
        source_error(n->source, n->start,
                     "TS2314: ThisType requires one type argument.");
      }
      t = frontend_primitive(f, ZX_OBJECT);
      t->receiver = frontend_type(f, scope, n->items);
      return n->type = t;
    }
    if (!strcmp(name, "PropertyKey") &&
        (!s || s->scope == f->library || s->scope == f->builtins)) {
      return n->type = property_key_union(f);
    }
    if (!strcmp(name, "Record") &&
        (!s || s->scope == f->library || s->scope == f->builtins)) {
      if (!n->items || !n->items->next || n->items->next->next) {
        source_diagnostic(n->source, n->start,
                          "TS2314: Record requires 2 type arguments.");
        return n->type = frontend_primitive(f, TYPE_ANY);
      }
      Type *key = frontend_type(f, scope, n->items);
      Type *value = frontend_type(f, scope, n->items->next);
      t = frontend_primitive(f, ZX_OBJECT);
      record_keys(f, t, key, value);
      return n->type = t;
    }
    if (!s && strchr(name, '.')) {
      s = frontend_jsx_alias(f, name);
    }
    if (!s || s->scope == f->library) {
      static const char *const nodes[] = {
          "HTMLElement",       "HTMLDivElement",     "HTMLFormElement",
          "HTMLButtonElement", "HTMLDetailsElement", "HTMLCanvasElement",
          "HTMLInputElement",  "HTMLSelectElement",  "HTMLTextAreaElement",
          "ShadowRoot",        "DocumentFragment",   "WebSocket",
          "URLSearchParams"};
      for (size_t i = 0; i < sizeof nodes / sizeof *nodes; i++) {
        if (!f->exclude_dom && !strcmp(name, nodes[i])) {
          t = frontend_primitive(f, TYPE_ANY);
          t->name = "WebIDL";
          return n->type = t;
        }
      }
      if (!strcmp(name, "Function") || !strcmp(name, "CallableFunction") ||
          !strcmp(name, "IArguments")) {
        if (n->items) {
          source_error(n->source, n->start, "TS2315: type %s is not generic", name);
        }
        return n->type = !strcmp(name, "IArguments") ? frontend_arguments(f)
                                                     : untyped_function(f);
      }
      if (!strcmp(name, "Disposable") || !strcmp(name, "AsyncDisposable") ||
          !strcmp(name, "DisposableStack") || !strcmp(name, "AsyncDisposableStack")) {
        if (n->items) {
          source_error(n->source, n->start, "TS2315: type %s is not generic", name);
        }
        return n->type = frontend_disposable(f, !strncmp(name, "Async", 5),
                                             strstr(name, "Stack") != NULL);
      }
      if (!strcmp(name, "ArrayLike") || !strcmp(name, "ConcatArray")) {
        return n->type =
                   array_like_declaration(f, scope, n, !strcmp(name, "ConcatArray"));
      }
      if (!strcmp(name, "ClassAccessorDecoratorTarget") ||
          !strcmp(name, "ClassAccessorDecoratorResult")) {
        return n->type = accessor_declaration(
                   f, scope, n, !strcmp(name, "ClassAccessorDecoratorResult"));
      }
      int async = !strncmp(name, "Async", 5);
      const char *protocol = async ? name + 5 : name;
      if (!strcmp(protocol, "Iterable")) {
        Type *iterator = iteration_protocol(f, scope, n, async, 0, n->items);
        Type *object = frontend_primitive(f, ZX_OBJECT);
        object->name = name;
        object->result = iterator->result;
        property(f, object, async ? "[Symbol.asyncIterator]" : "[Symbol.iterator]",
                 library_function(f, iterator, 0, NULL, NULL, NULL), 0);
        return n->type = object;
      }
      if (!strcmp(protocol, "Generator") || !strcmp(protocol, "Iterator") ||
          !strcmp(protocol, "IterableIterator")) {
        return n->type = iteration_protocol(f, scope, n, async,
                                            !strcmp(protocol, "Generator"), n->items);
      }
      if (!strcmp(protocol, "GeneratorFunction") ||
          !strcmp(protocol, "GeneratorFunctionConstructor")) {
        return n->type = generator_callable(
                   f, scope, n, async,
                   !strcmp(protocol, "GeneratorFunctionConstructor"));
      }
      if (!strcmp(name, "ArrayIterator")) {
        if (!n->items || n->items->next) {
          source_error(n->source, n->start,
                       "TS2314: ArrayIterator requires one type argument");
        }
        return n->type = frontend_iterator(f, frontend_type(f, scope, n->items));
      }
      if (!strcmp(name, "PropertyDescriptor") ||
          !strcmp(name, "TypedPropertyDescriptor")) {
        int typed = !strcmp(name, "TypedPropertyDescriptor");
        if (typed ? (!n->items || n->items->next) : n->items != NULL) {
          source_error(n->source, n->start,
                       "TS2314: invalid descriptor type arguments");
        }
        return n->type = descriptor_type(f, typed ? frontend_type(f, scope, n->items)
                                                  : frontend_primitive(f, TYPE_ANY));
      }
      if (!strcmp(name, "ProxyHandler")) {
        if (!n->items || n->items->next) {
          source_error(n->source, n->start,
                       "TS2314: ProxyHandler requires one type argument");
        }
        return n->type = frontend_proxy_handler(f, frontend_type(f, scope, n->items));
      }
      if (!strcmp(name, "RegExp") || !strcmp(name, "RegExpMatchArray") ||
          !strcmp(name, "RegExpExecArray") || !strcmp(name, "RegExpIndicesArray")) {
        if (n->items) {
          source_error(n->source, n->start,
                       "TS2315: regular expression type is not generic");
        }
        return n->type =
                   !strcmp(name, "RegExp") ? frontend_regexp(f) : regexp_array(f, name);
      }
      if (!strcmp(name, "ArrayBufferView")) {
        Type *buffer = n->items ? frontend_type(f, scope, n->items)
                                : frontend_view_type(f, ZX_TA_BUFFER);
        if (!zx_buffer_kind(buffer->numeric_view) || (n->items && n->items->next)) {
          source_error(n->source, n->start,
                       "TS2344: invalid ArrayBufferView backing buffer");
        }
        Type *view = frontend_primitive(f, ZX_OBJECT);
        property(f, view, "buffer", buffer, 0);
        property(f, view, "byteOffset", frontend_primitive(f, ZX_NUMBER), 0);
        property(f, view, "byteLength", frontend_primitive(f, ZX_NUMBER), 0);
        return n->type = view;
      }
      int kind = view_kind(name);
      if (kind) {
        if (n->items &&
            (zx_buffer_kind(kind) || n->items->next ||
             !zx_buffer_kind(frontend_type(f, scope, n->items)->numeric_view))) {
          source_error(n->source, n->start,
                       "TS2344: invalid backing buffer type for %s", name);
        }
        return n->type = frontend_backed_view(
                   f, kind, n->items ? frontend_type(f, scope, n->items) : NULL);
      }
      if (!strcmp(name, "Object") || !strcmp(name, "Number") ||
          !strcmp(name, "String") || !strcmp(name, "Boolean")) {
        t = frontend_primitive(f, ZX_OBJECT);
        t->name = name;
        return n->type = t;
      }
      if (!strcmp(name, "Uppercase") || !strcmp(name, "Lowercase") ||
          !strcmp(name, "Capitalize") || !strcmp(name, "Uncapitalize")) {
        if (!n->items || n->items->next) {
          source_diagnostic(n->source, n->start,
                            "TS2314: Generic type '%s' requires 1 type argument.",
                            name);
          return n->type = frontend_primitive(f, TYPE_ANY);
        }
        Type *argument = frontend_type(f, scope, n->items);
        if (!check_assignable(argument, frontend_primitive(f, ZX_STRING), 0)) {
          source_diagnostic(n->source, n->items->start,
                            "TS2344: Type does not satisfy the constraint 'string'.");
        }
        return n->type = string_mapping(f, n, argument);
      }
      t = utility_type(f, scope, n);
      if (t) {
        return n->type = t;
      }
      t = frontend_library_type(f, scope, n);
      if (t) {
        return n->type = t;
      }
      if (frontend_find(scope, name, SYMBOL_NAMESPACE)) {
        source_error(n->source, n->start,
                     "TS2709: Cannot use namespace '%s' as a type.", name);
      }
      if (!f->checking) {
        source_error(n->source, n->start, "TS2304: unknown type %s", name);
      }
      Symbol *value = frontend_find(scope, name, 0);
      const char *dot = strchr(name, '.');
      if (dot) {
        const char *root = source_text(&f->arena, name, dot - name);
        const char *suggestion = frontend_suggest_namespace(scope, root);
        Symbol *space = frontend_find(scope, root, 0);
        if (frontend_find(scope, root, SYMBOL_NAMESPACE) ||
            (space && space->declaration &&
             (space->declaration->flags & F_NAMESPACE))) {
          source_diagnostic(n->source, n->start + (dot - name) + 1,
                            "TS2694: Namespace '%s' has no exported member '%s'.", root,
                            dot + 1);
        } else if ((n->flags & F_CONSTRUCT) && space) {
          source_diagnostic(n->source, n->start,
                            "TS2339: Property '%s' does not exist on type 'typeof %s'.",
                            dot + 1, root);
        } else if (suggestion) {
          source_diagnostic(n->source, n->start,
                            "TS2833: Cannot find namespace '%s'. Did you mean '%s'?",
                            root, suggestion);
        } else {
          source_diagnostic(n->source, n->start, "TS2503: Cannot find namespace '%s'.",
                            root);
        }
      } else if (value && value->declaration && value->scope != f->builtins &&
                 value->declaration->source == n->source) {
        source_diagnostic(
            n->source, n->start,
            "TS2749: '%s' refers to a value, but is being used as a type here.", name);
      } else {
        source_diagnostic(n->source, n->start, "TS2304: unknown type %s", name);
      }
      /* An unknown outer type does not hide errors in its type arguments. */
      for (Node *arg = n->items; arg; arg = arg->next) {
        frontend_type(f, scope, arg);
      }
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    if (s->declaration && s->declaration->type_parameters) {
      return n->type = instantiate_alias(f, scope, s, n);
    }
    if (n->items && s->declaration &&
        (s->declaration->kind == N_TYPE_PARAMETER ||
         s->declaration->kind == N_INTERFACE ||
         (s->declaration->kind == N_TYPE && s->declaration->annotation))) {
      source_diagnostic(n->source, n->start, "TS2315: Type '%s' is not generic.", name);
      for (Node *arg = n->items; arg; arg = arg->next) {
        frontend_type(f, scope, arg);
      }
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    if (s->type && ((s->declaration && (s->declaration->kind == N_TYPE_PARAMETER ||
                                        s->declaration->kind == N_TYPE_INFER ||
                                        (s->declaration->flags & F_MAPPED))) ||
                    (f->library && s->scope->parent == f->library))) {
      return n->type = s->type;
    }
    if (!s->declaration->annotation) {
      return n->type = core_type(f, s->name,
                                 n->items ? frontend_type(f, scope, n->items) : NULL);
    }
    return n->type = frontend_symbol_type(f, s);
  }
  case N_TYPE_BINDING:
    if (!n->annotation) {
      source_diagnostic(n->source, n->start,
                        "TS7031: Binding element '%s' implicitly has an 'any' type.",
                        n->text);
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    t = pattern_type(f, n->a, n->text, frontend_type(f, scope, n->annotation));
    break;
  case N_TYPE_INITIALIZER:
    if (n->flags & F_CONSTRUCT) {
      Symbol *capture = frontend_find(scope, n->text, 0);
      Node *binding = capture ? capture->declaration : NULL;
      Node *expression = binding && binding->kind == N_BIND ? binding->b : NULL;
      Node *at = expression && expression->kind == N_GET ? expression->a : expression;
      if (expression && expression->kind == N_GET && at->kind == N_NAME) {
        Node *parent = class_parent_shape(n->declaring_class);
        if (parent && parent->source == expression->source &&
            expression->start < parent->name_start && at->symbol &&
            at->symbol->scope == capture->scope) {
          source_diagnostic(expression->source, expression->start,
                            "TS2449: Class '%s' used before its declaration.",
                            expression->text);
        }
      }
      if (circular_heritage(n->declaring_class)) {
        t = frontend_primitive(f, ZX_OBJECT);
        break;
      }
      /* A heritage query denotes the instance side of the captured value. */
      t = frontend_type(f, scope, n->a);
      if (t && t->constructor && (n->flags & F_FORWARD_CONSTRUCTOR)) {
        Node call = {.kind = N_CALL,
                     .flags = F_CONSTRUCT,
                     .a = n->a,
                     .source = n->source,
                     .start = n->start};
        t = n->a->type = frontend_call_signatures(f, &call, t);
      }
      if (at && t && t->constructor && t->syntax && t->syntax->type_parameters &&
          !n->a->items) {
        Node use = {.kind = N_TYPE_NAME,
                    .source = at->source,
                    .start = at->start,
                    .text = expression->text ? expression->text : "base"};
        check_type_arity(t->syntax, &use, NULL);
      }
      while (t && t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
        t = t->element;
      }
      t = t && t->constructor && t->result ? t->result
                                           : frontend_primitive(f, TYPE_ANY);
      break;
    }
    /* A hoisted generator binding retains the type of the initializer
     * assigned later by its resume function. */
    t = frontend_infer(f, scope, n->a);
    break;
  case N_TYPE_INHERITED_PARAMETER: {
    /* Resolve the corresponding signature, without selecting an overload
     * for a fictitious call with zero arguments. Index zero is the body. */
    Node call = {.kind = N_CALL,
                 .flags = F_CONSTRUCT | F_FORWARD_CONSTRUCTOR,
                 .a = n->a,
                 .source = n->source,
                 .start = n->start};
    Type *base = frontend_infer(f, scope, n->a);
    for (size_t i = n->b ? (size_t)n->b->number : 0; i && base; i--) {
      base = base->next;
    }
    base = frontend_instantiate_call(f, scope, &call, base, NULL);
    size_t index = (size_t)n->number;
    if (!base || !base->constructor || index >= base->arity) {
      source_error(n->source, n->start, "invalid inherited constructor parameter");
    }
    t = base->parameters[index];
    break;
  }
  case N_TYPE_TEMPLATE:
    t = frontend_primitive(f, ZX_STRING);
    t->syntax = n;
    for (Node *span = n->items; span && span->a; span = span->next) {
      span->type = frontend_type(f, scope, span->a);
    }
    break;
  case N_TYPE_CONDITIONAL: {
    Scope *match = frontend_scope(f, scope, n);
    Type *value = frontend_type(f, scope, n->a);
    Symbol *parameter = n->a->kind == N_TYPE_NAME && !n->a->a && !n->a->items
                            ? frontend_find(scope, n->a->text, 1)
                            : NULL;
    if (parameter && parameter->declaration &&
        parameter->declaration->kind == N_TYPE_PARAMETER &&
        (value->kind == TYPE_UNION || value->kind == TYPE_NEVER)) {
      t = distribute_conditional(f, scope, n, parameter->declaration, value);
      break;
    }
    t = match_constraint(f, match, n->b, value) ? frontend_type(f, match, n->c)
                                                : frontend_type(f, scope, n->d);
    /* Even a parameter constrained to the true branch can be instantiated
     * with never. Defer object assignments until the conditional resolves. */
    if (value->syntax && value->syntax->kind == N_TYPE_PARAMETER &&
        t->kind == ZX_OBJECT && n->c->kind == N_TYPE_OBJECT &&
        n->d->kind == N_TYPE_OBJECT) {
      Type *deferred = frontend_primitive(f, ZX_OBJECT);
      *deferred = *t;
      deferred->conditional = n;
      t = deferred;
    }
    break;
  }
  case N_TYPE_INFER:
    source_error(n->source, n->start,
                 "TS1338: infer requires an extends clause in a conditional type");
  case N_TYPE_QUERY: {
    int array_constructor = 0;
    if (n->a) {
      t = check_property(f, frontend_type(f, scope, n->a), n->text);
      /* Parameter properties may follow a typeof this.member query in source
       * order. Their parameter types are known before the shape is complete. */
      if (!t && !n->a->a && !strcmp(n->a->text, "this") && scope->field_outer) {
        Node *member = class_member_named(scope->owner->annotation, n->text);
        if (member && (member->flags & F_PARAMETER_PROPERTY)) {
          t = frontend_infer(f, scope->parent, member->b);
        }
      }
    } else {
      Symbol *s = frontend_find(scope, n->text, 0);
      for (Scope *outer = scope; !s && outer; outer = outer->parent) {
        if (outer->queries) {
          s = frontend_find(outer->queries, n->text, 0);
        }
      }
      if (s) {
        Node *binding = s->declaration;
        array_constructor =
            (s->builtin == -2 && !strcmp(s->name, "Array")) ||
            ((n->flags & F_CONSTRUCT) && binding && binding->kind == N_BIND &&
             frontend_builtin(binding->b) == ZX_BUILTIN_ARRAY);
        Node value = {.kind = N_NAME,
                      .source = n->source,
                      .start = n->start,
                      .text = n->text,
                      .symbol = s};
        t = frontend_infer(f, scope, &value);
      } else if (!strcmp(n->text, "undefined")) {
        t = frontend_undefined(f);
      }
    }
    if (t && (n->flags & F_CONSTRUCT) && t->constructor && !array_constructor &&
        (!t->syntax || t->syntax->kind != N_FUNCTION) &&
        (t->next || n->items || (t->syntax && t->syntax->type_parameters))) {
      t = heritage_signatures(f, scope, n, t);
    } else if (t && n->items) {
      /* Specialize a type query using the same explicit arguments as a call. */
      Node target = {.kind = N_NAME,
                     .source = n->source,
                     .start = n->start,
                     .text = n->text,
                     .annotation = n->items};
      Node call = {
          .kind = N_CALL, .source = n->source, .start = n->start, .a = &target};
      if (t->kind == TYPE_ANY && (n->flags & F_CONSTRUCT)) {
        for (Node *arg = n->items; arg; arg = arg->next) {
          frontend_type(f, scope, arg);
        }
      } else if (array_constructor && !n->items->next) {
        Type *item = frontend_type(f, scope, n->items);
        Type *result = array(f, item);
        t = library_function(f, result, 0, frontend_primitive(f, ZX_NUMBER), NULL,
                             NULL);
        t->next = library_function(f, result, 0, item, NULL, NULL);
        t->next->rest = 1;
        t->constructor = t->next->constructor = 1;
        t->callable_constructor = t->next->callable_constructor = 1;
        t->implicit_receiver = t->next->implicit_receiver = 0;
      } else if (t->kind == ZX_FUNCTION && t->syntax && t->syntax->type_parameters) {
        t = frontend_instantiate_call(f, scope, &call, t, NULL);
      } else {
        source_diagnostic(
            n->source, n->items->start,
            "TS2635: Type has no signatures accepting these type arguments.");
        for (Node *arg = n->items; arg; arg = arg->next) {
          frontend_type(f, scope, arg);
        }
      }
    }
    if (!t) {
      void (*report)(Source *, size_t, const char *, ...) =
          f->checking ? source_diagnostic : source_error;
      if (n->a) {
        report(n->source, n->start,
               "TS2339: Property '%s' does not exist on this type.", n->text);
      } else if (frontend_find(scope, n->text, SYMBOL_NAMESPACE)) {
        report(n->source, n->start, "TS2708: Cannot use namespace '%s' as a value.",
               n->text);
      } else if (frontend_find(scope, n->text, 1)) {
        report(n->source, n->start,
               "TS2693: '%s' only refers to a type, but is being used as a value here.",
               n->text);
      } else {
        report(n->source, n->start, "TS2304: unknown name %s", n->text);
      }
      t = frontend_primitive(f, TYPE_ANY);
      for (Node *argument = n->items; argument; argument = argument->next) {
        frontend_type(f, scope, argument);
      }
    }
    break;
  }
  case N_TYPE_INTERSECTION: {
    Type *left = frontend_type(f, scope, n->a);
    Type *right = frontend_type(f, scope, n->b);
    t = combined_keys(f, n, left, right);
    if (t) {
      break;
    }
    if (left->syntax && right->syntax && left->syntax->kind == N_TYPE_TEMPLATE &&
        right->syntax->kind == N_TYPE_TEMPLATE && !check_assignable(left, right, 0) &&
        !check_assignable(right, left, 0)) {
      t = frontend_primitive(f, ZX_STRING);
      t->syntax = n;
      t->element = left;
      t->result = right;
      break;
    }
    t = intersect_types(f, left, right, 0);
    if (t->kind == TYPE_NEVER && left->syntax &&
        left->syntax->kind == N_TYPE_PARAMETER && right->syntax &&
        right->syntax->kind == N_TYPE_PARAMETER && left->element && right->element &&
        left->element->kind == TYPE_UNKNOWN && right->element->kind == TYPE_UNKNOWN) {
      t = frontend_primitive(f, TYPE_UNKNOWN);
      t->syntax = n;
    }
    if (t->kind == ZX_OBJECT && (left->conditional || right->conditional ||
                                 left->receiver || right->receiver)) {
      Type *shape = frontend_primitive(f, ZX_OBJECT);
      *shape = *t;
      shape->conditional = left->conditional ? left->conditional : right->conditional;
      shape->receiver = left->receiver ? left->receiver : right->receiver;
      t = shape;
    }
    if (left->syntax && left->syntax->kind == N_TYPE_PARAMETER && right->syntax &&
        right->syntax->kind == N_TYPE_PARAMETER && t != left && t != right &&
        t->kind != TYPE_NEVER && !t->syntax) {
      Type *combined = frontend_primitive(f, t->kind);
      *combined = *t;
      combined->syntax = n;
      t = combined;
    }
    /* Preserve the origin of a merged shape for assignment diagnostics.
     * Reduction may return an existing constituent. Keep it unchanged. */
    if (t != left && t != right && !t->syntax &&
        ((t->kind == ZX_OBJECT && left->kind == ZX_OBJECT &&
          right->kind == ZX_OBJECT) ||
         (t->kind == ZX_ARRAY && t->properties))) {
      t->syntax = n;
    }
    break;
  }
  case N_TYPE_TUPLE_ITEM:
    t = frontend_type(f, scope, n->a);
    if (n->flags & F_REST) {
      while (t->syntax && t->syntax->kind == N_TYPE_PARAMETER && t->element) {
        t = t->element;
      }
      /* A rest infer binding implicitly ranges over arrays, even when
       * checking a generic branch with no concrete candidate yet. */
      if (n->a->kind == N_TYPE_INFER && t->kind == TYPE_UNKNOWN && !t->syntax) {
        break;
      }
      if (t->kind == TYPE_ANY) {
        break;
      }
      if (t->kind != ZX_ARRAY) {
        source_error(n->source, n->start,
                     "TS2574: a rest element must be an array type");
      }
      t = t->element;
    } else {
      t = frontend_union(f, t, frontend_undefined(f));
    }
    break;
  case N_TYPE_KEYOF: {
    Type *object = frontend_type(f, scope, n->a);
    t = type_keys(f, object, n, 0);
    break;
  }
  case N_TYPE_INDEX:
    t = frontend_indexed(f, frontend_type(f, scope, n->a),
                         frontend_type(f, scope, n->b));
    /* The intersection explicitly restricts the key to this operand. */
    if (!t && n->b->kind == N_TYPE_INTERSECTION) {
      Node *key = n->b->a->kind == N_TYPE_KEYOF ? n->b->a : n->b->b;
      if (key->kind == N_TYPE_KEYOF && key->a->type == n->a->type) {
        t = frontend_primitive(f, TYPE_INDEXED);
        t->element = n->a->type;
        t->result = n->b->type;
      }
    }
    if (!t) {
      Type *object = frontend_type(f, scope, n->a);
      if (object->syntax && object->syntax->kind == N_TYPE_TUPLE &&
          n->b->kind == N_TYPE_LITERAL && n->b->flags == TOK_NUMBER) {
        source_diagnostic(n->source, n->b->start,
                          "TS%s: tuple has no element at index %s",
                          n->b->text[0] == '-' ? "2514" : "2493", n->b->text);
        t = frontend_undefined(f);
        break;
      }
      if (frontend_kind(object) == ZX_ARRAY && n->b->kind == N_TYPE_LITERAL) {
        source_diagnostic(n->source, n->b->start,
                          "TS2339: indexed property does not exist");
        t = frontend_undefined(f);
        break;
      }
      if (n->b->kind == N_TYPE_LITERAL && f->checking) {
        source_diagnostic(n->source, n->b->start,
                          "TS2339: Property '%s' does not exist on this type.",
                          n->b->text);
        t = frontend_primitive(f, TYPE_ANY);
        break;
      }
      Type *key = n->b->type;
      if (key->kind == TYPE_UNION && n->b->kind == N_TYPE_UNION) {
        for (int i = 0; i < 2; i++) {
          Type *part = i ? key->result : key->element;
          if (frontend_indexed(f, object, part)) {
            continue;
          }
          if (part->kind == TYPE_LITERAL) {
            source_diagnostic(n->source, n->b->start,
                              "TS2339: Property '%s' does not exist on this type.",
                              part->name);
          } else if (part->kind == ZX_STRING || part->kind == ZX_NUMBER ||
                     part->kind == TYPE_SYMBOL) {
            source_diagnostic(
                n->source, n->b->start,
                "TS2537: Type has no matching index signature for type '%s'.",
                part->kind == ZX_STRING   ? "string"
                : part->kind == ZX_NUMBER ? "number"
                                          : "symbol");
          } else if (part->kind == ZX_BOOLEAN) {
            source_diagnostic(n->source, n->b->start,
                              "TS2538: Type 'false' cannot be used as an index type.");
            source_diagnostic(n->source, n->b->start,
                              "TS2538: Type 'true' cannot be used as an index type.");
          } else {
            source_diagnostic(n->source, n->b->start,
                              "TS2538: Type cannot be used as an index type.");
          }
        }
        t = frontend_primitive(f, TYPE_ANY);
        break;
      }
      int dependent =
          key && key->syntax &&
          (key->syntax->kind == N_TYPE_PARAMETER || key->syntax->kind == N_TYPE_KEYOF);
      if (dependent) {
        source_diagnostic(n->source, n->start,
                          "TS2536: Type cannot be used to index this object.");
      } else if (key && (key->kind == ZX_STRING || key->kind == ZX_NUMBER ||
                         key->kind == TYPE_SYMBOL)) {
        source_diagnostic(n->source, n->b->start,
                          "TS2537: Type has no matching index signature.");
      } else {
        source_diagnostic(n->source, n->b->start,
                          "TS2538: Type cannot be used as an index type.");
      }
      t = frontend_primitive(f, TYPE_ANY);
    }
    break;
  case N_TYPE_ARRAY:
    t = array(f, frontend_type(f, scope, n->a));
    t->readonly_array = !!(n->flags & F_READONLY);
    break;
  case N_TYPE_UNION: {
    Type *left = frontend_type(f, scope, n->a);
    Type *right = frontend_type(f, scope, n->b);
    t = combined_keys(f, n, left, right);
    if (t) {
      break;
    }
    if (left->kind == TYPE_LITERAL && right->syntax &&
        right->syntax->kind == N_TYPE_TEMPLATE && check_assignable(left, right, 0)) {
      t = right;
    } else if (right->kind == TYPE_LITERAL && left->syntax &&
               left->syntax->kind == N_TYPE_TEMPLATE &&
               check_assignable(right, left, 0)) {
      t = left;
    } else {
      t = frontend_union(f, left, right);
    }
    break;
  }
  case N_TYPE_LITERAL:
    if (n->flags == TOK_NUMBER) {
      t = frontend_literal(f, n, ZX_NUMBER);
      break;
    }
    t = frontend_primitive(f, TYPE_LITERAL);
    t->name = n->text;
    t->element = frontend_primitive(f, n->flags == TOK_STRING   ? ZX_STRING
                                       : n->flags == TOK_NUMBER ? ZX_NUMBER
                                                                : ZX_BOOLEAN);
    break;
  case N_TYPE_TUPLE: {
    /* A substituted tuple spread contributes its individual slots. Keep
     * the declaration's syntax intact for the next instantiation. */
    Node *tuple = n;
    Node **tail = NULL;
    int unbounded = 0;
    for (Node *item = n->items; item; item = item->next) {
      Type *spread =
          item->kind == N_TYPE_TUPLE_ITEM && (item->flags & F_REST) && item->a
              ? frontend_type(f, scope, item->a)
              : NULL;
      int flatten = spread && spread->kind == ZX_ARRAY && spread->syntax &&
                    spread->syntax->kind == N_TYPE_TUPLE;
      /* A parameter can later be instantiated with a finite tuple. Only
       * a declared unbounded rest prevents another rest or optional slot. */
      if (spread && !flatten && spread->kind == ZX_ARRAY) {
        Symbol *binding = item->a->kind == N_TYPE_NAME
                              ? frontend_find(scope, item->a->text, 1)
                              : NULL;
        if (!binding || !binding->declaration ||
            binding->declaration->kind != N_TYPE_PARAMETER) {
          if (unbounded) {
            source_diagnostic(
                item->source, item->start,
                "TS1265: A rest element cannot follow another rest element.");
          }
          unbounded = 1;
        }
      } else if (unbounded && item->kind == N_TYPE_TUPLE_ITEM &&
                 (item->flags & F_OPTIONAL)) {
        source_diagnostic(item->source, item->start,
                          "TS1266: An optional element cannot follow a rest element.");
      }
      if (flatten && !tail) {
        tuple = source_node(n->source, N_TYPE_TUPLE, n->start);
        *tuple = *n;
        tail = &tuple->items;
        for (Node *p = n->items; p != item; p = p->next) {
          *tail = source_alloc(&f->arena, sizeof **tail);
          **tail = *p;
          tail = &(*tail)->next;
        }
      }
      if (tail) {
        for (Node *slot = flatten ? spread->syntax->items : item; slot;
             slot = flatten ? slot->next : NULL) {
          *tail = source_alloc(&f->arena, sizeof **tail);
          **tail = *slot;
          tail = &(*tail)->next;
        }
        *tail = NULL;
      }
    }
    Type *element = NULL;
    for (Node *item = tuple->items; item; item = item->next) {
      Type *member = frontend_type(f, scope, item);
      element = element ? frontend_union(f, element, member) : member;
    }
    t = array(f, element ? element : frontend_primitive(f, TYPE_NEVER));
    t->readonly_array = !!(n->flags & F_READONLY);
    t->syntax = tuple;
    size_t i = 0;
    for (Node *item = tuple->items; item; item = item->next) {
      if (item->kind == N_TYPE_TUPLE_ITEM && (item->flags & F_REST)) {
        t->rest = 1;
        t->result = frontend_type(f, scope, item);
      }
      if (item->kind != N_TYPE_TUPLE_ITEM) {
        t->required++;
      }
      t->arity++;
      char key[32];
      snprintf(key, sizeof key, "%zu", i++);
      property(f, t, source_text(&f->arena, key, strlen(key)),
               frontend_type(f, scope, item), 0);
    }
    break;
  }
  case N_TYPE_OBJECT:
    /* A homomorphic mapping preserves the array shape. Tuple positions
     * use literal keys while the variable part has a numeric key. */
    if (n->items && !n->items->next && (n->items->flags & F_MAPPED) && !n->items->d &&
        n->items->a->kind == N_TYPE_KEYOF) {
      Node *prop = n->items;
      Type *input = frontend_type(f, scope, prop->a->a);
      if (input->syntax && input->syntax->kind == N_TYPE_PARAMETER) {
        input = input->element;
      }
      if (input && input->kind == ZX_ARRAY) {
        Type *number = frontend_primitive(f, ZX_NUMBER);
        if (input->syntax && input->syntax->kind == N_TYPE_TUPLE) {
          Node *tuple = source_node(n->source, N_TYPE_TUPLE, n->start);
          Node **tail = &tuple->items;
          size_t position = 0;
          for (Node *item = input->syntax->items; item; item = item->next, position++) {
            int flags = item->kind == N_TYPE_TUPLE_ITEM ? item->flags : 0;
            Type *key = number;
            if (!(flags & F_REST)) {
              char text[32];
              snprintf(text, sizeof text, "%zu", position);
              key = frontend_literal(
                  f, &(Node){.text = source_text(&f->arena, text, strlen(text))},
                  ZX_STRING);
              flags |= prop->flags & F_OPTIONAL;
            }
            Node *slot = source_node(n->source, flags ? N_TYPE_TUPLE_ITEM : N_TYPE_NAME,
                                     item->start);
            slot->flags = flags;
            slot->type = mapped_value(f, scope, prop, key);
            if (flags & F_OPTIONAL) {
              slot->type = frontend_union(f, slot->type, frontend_undefined(f));
            }
            *tail = slot;
            tail = &slot->next;
          }
          t = frontend_type(f, scope, tuple);
        } else {
          t = array(f, mapped_value(f, scope, prop, number));
        }
        t->readonly_array = input->readonly_array || (prop->flags & F_READONLY);
        break;
      }
    }
    t = n->a ? frontend_type(f, scope, n->a) : frontend_primitive(f, ZX_OBJECT);
    n->type = t;
    if (!n->a && !(n->flags & (F_CLASS | F_ENUM))) {
      t->syntax = n;
      if (!n->scope) {
        n->scope = scope;
      }
    }
    if (n->flags & F_ENUM) {
      t->syntax = n;
      t->readonly_array = 1;
    }
    if (n->a && n->a->kind == N_TYPE_FUNCTION) {
      Type *tail = t;
      for (Node *sig = n->a->next; sig; sig = sig->next) {
        tail->next = frontend_type(f, scope, sig);
        tail = tail->next;
      }
    }
    ClassIndexResolution *indexes = NULL;
    if (n->flags & F_CLASS) {
      t->syntax = n;
      indexes = source_alloc(&f->arena, sizeof *indexes);
      *indexes = (ClassIndexResolution){t, NULL, f->class_indexes};
      f->class_indexes = indexes;
      if (n->c) {
        Type *base = frontend_type(f, scope, n->c);
        inherit_class_indexes(t, base);
        /* An interface merged with this class can supply inherited members
         * even when the class body has no corresponding declaration. */
        Symbol *merged = n->text ? frontend_find(scope, n->text, 1) : NULL;
        Node *declaration = merged ? merged->declaration : NULL;
        Type *merged_base =
            declaration && declaration->annotation == n && declaration->a
                ? frontend_type(f, scope, declaration->a)
                : NULL;
        size_t missing = 0;
        int restricted = 0;
        for (Symbol *p = base->properties; p; p = p->next) {
          Node *override = n->items;
          while (override && strcmp(override->text, p->name)) {
            override = override->next;
          }
          if (override) {
            if (!restricted && incompatible_access(p->declaration, override)) {
              source_diagnostic(n->source, n->name_start,
                                "TS2415: Class incorrectly extends its base class. "
                                "Property '%s' has incompatible visibility.",
                                p->name);
              restricted = 1;
            }
            continue;
          }
          Symbol *provided = merged_base ? merged_base->properties : NULL;
          while (provided && strcmp(provided->name, p->name)) {
            provided = provided->next;
          }
          if (!provided && p->declaration && (p->declaration->flags & F_ABSTRACT)) {
            missing++;
          }
          Type *member = p->type;
          unsigned budget = 512;
          if (member == base && receiver_member(p->declaration, 0, &budget)) {
            member = t;
          }
          if (member->kind == ZX_FUNCTION) {
            /* Only an explicit this type tracks the derived receiver. A
             * parameter annotated with the base class keeps that class. */
            Node *body = p->declaration ? p->declaration->b : NULL;
            Node *signature = body && body->kind == N_FUNCTION ? body : member->syntax;
            Node *first = signature ? signature->items : NULL;
            int polymorphic = member->receiver && first && first->annotation &&
                              first->annotation->kind == N_TYPE_NAME &&
                              !strcmp(first->annotation->text, "this");
            int returns_this =
                member->result == base && receiver_member(p->declaration, 1, &budget);
            if (returns_this || polymorphic) {
              member = frontend_primitive(f, ZX_FUNCTION);
              *member = *p->type;
              if (returns_this) {
                member->result = t;
              }
              if (polymorphic) {
                member->receiver = t;
              }
            }
          }
          property(f, t, p->name, member, p->optional)->declaration = p->declaration;
        }
        if (missing && !(n->flags & F_ABSTRACT)) {
          source_diagnostic(
              n->source, n->name_start,
              "TS%d: class does not implement %zu inherited abstract member(s)",
              !n->text       ? 2650
              : missing == 1 ? 2515
              : missing > 5  ? 2655
                             : 2654,
              missing);
        }
      }
    }
    /* Generic class applications copy the member list in declaration order.
     * A private member keeps its original identity across those copies, while
     * its type is resolved separately for each application. */
    Node *origin = NULL;
    Scope *field_scope = scope;
    if (n->declaring_class && n->a && (n->a->flags & F_CONSTRUCT) &&
        n->a->type_parameters) {
      /* Ambient classes have a construct signature but no executable static block. */
      Node *owner = source_node(n->source, N_BLOCK, n->start);
      owner->type_parameters = n->a->type_parameters;
      field_scope = frontend_scope(f, scope, owner);
    }
    if (n->flags & F_CLASS) {
      if (scope->owner && scope->owner->kind == N_FUNCTION &&
          (scope->owner->flags & F_CLASS)) {
        field_scope = frontend_field_scope(f, scope, scope->owner);
      }
      Node *decl = n->symbol ? n->symbol->declaration : scope->owner;
      if (decl && decl->kind == N_TYPE && (decl->flags & F_TEMPLATE) &&
          decl->annotation != n) {
        origin = decl->annotation->items;
      }
    }
    for (Node *prop = n->items; prop;
         prop = prop->next, origin = origin ? origin->next : NULL) {
      if (prop->flags & F_MAPPED) {
        Type *keys = frontend_type(f, scope, prop->a);
        map_type_keys(f, scope, t, prop, keys, keys);
        continue;
      }
      if (prop->d) {
        /* Expressions in type positions do not pass through the value binder. */
        Node *root = prop->d;
        while (root->kind == N_GET) {
          root = root->a;
        }
        if (root->kind == N_NAME && !root->symbol) {
          root->symbol = frontend_find(scope, root->text, 0);
        }
        Type *key = frontend_infer(f, scope, prop->d);
        if (!frontend_property_key(key)) {
          if (prop->d->kind == N_GET &&
              frontend_builtin(prop->d->a) == ZX_BUILTIN_SYMBOL &&
              key->kind == TYPE_UNKNOWN) {
            source_diagnostic(prop->source, prop->d->name_start,
                              "TS2339: property %s does not exist on this type",
                              prop->d->text);
          } else {
            source_diagnostic(prop->source,
                              prop->name_start ? prop->name_start : prop->start,
                              "TS2464: invalid computed property key");
          }
        }
      }
      Scope *annotation_scope =
          (prop->flags & F_PARAMETER_PROPERTY) ? scope : field_scope;
      Type *pt = prop->b && !prop->annotation
                     ? infer_field(f, scope, n, prop, prop->b)
                     : frontend_type(f, annotation_scope, prop->annotation);
      if ((prop->flags & F_PRIVATE_RECEIVER) && !(prop->flags & F_READONLY) &&
          pt->kind == TYPE_LITERAL && prop->b && prop->b->kind != N_CAST) {
        pt = pt->result ? pt->result : pt->element;
      }
      if (!prop->annotation && prop->b && (prop->flags & F_READONLY) &&
          !(prop->flags & F_PARAMETER_PROPERTY)) {
        int kind = prop->b->kind == N_NUMBER   ? ZX_NUMBER
                   : prop->b->kind == N_STRING ? ZX_STRING
                   : prop->b->kind == N_BOOL   ? ZX_BOOLEAN
                                               : -1;
        if (kind >= 0) {
          pt = frontend_literal(f, prop->b, kind);
        }
      }
      /* Method bodies are bound to the original class. Specialize the
       * resulting signature without rebinding that shared body. */
      if ((n->flags & F_CLASS) && prop->b && !prop->annotation && scope->owner &&
          scope->owner->type_parameters && scope != scope->owner->scope) {
        pt = instantiate_inferred_result(f, scope, pt);
      }
      if (prop->c && prop->b && !prop->annotation) {
        pt = pt->result;
      }
      if (prop->c && prop->c->kind == N_TYPE_FUNCTION && prop->c->items &&
          prop->c->items->annotation) {
        frontend_type(f, scope, prop->c->items->annotation);
      }
      if (!(n->flags & F_CLASS) && prop->d && prop->d->type &&
          prop->d->type->kind == TYPE_ANY) {
        /* A dynamic computed name contributes a string index. It cannot
         * declare a particular well-known symbol. */
        t->element = t->element ? frontend_union(f, t->element, pt) : pt;
      }
      if (!strcmp(prop->text, "[]")) {
        Type *index = frontend_type(f, scope, prop->a);
        set_index_type(t, index, pt, !!(prop->flags & F_READONLY));
      } else if (!append_overload(t, n->items, prop, pt)) {
        const char *name = prop->text;
        Type *key = prop->d ? prop->d->type : NULL;
        if (key && key->kind == TYPE_LITERAL && key->element->kind == ZX_STRING) {
          name = key->name;
        }
        Symbol *member = property(f, t, name, pt, !!(prop->flags & F_OPTIONAL));
        member->declaration = origin && (prop->flags & F_PRIVATE) ? origin : prop;
        /* The parser reports the duplicate name. Check the data property's
         * type and modifiers once both declaration types are available. */
        if (prop->annotation && !(prop->flags & F_METHOD_NAME) && !prop->c &&
            !prop->d && !frontend_javascript_source(prop->source)) {
          for (Symbol *prior = member->next; prior; prior = prior->next) {
            Node *other = prior->declaration;
            if (other && other->kind == N_PROPERTY && !other->d &&
                (other->c || !(other->flags & F_METHOD_NAME)) &&
                !strcmp(prior->name, name)) {
              check_property_pair(member, prior);
              /* The first declaration owns the member seen by subsequent
               * reads, including its visibility and optionality. */
              if (n->flags & F_CLASS) {
                t->properties = member->next;
              }
              break;
            }
          }
        }
      }
    }
    if (indexes) {
      finish_class_indexes(f, indexes, n->c ? n->c->type : NULL);
    } else if (!n->a || n->a->kind == N_TYPE_FUNCTION) {
      check_member_indexes(f, n, t, NULL);
    }
    break;
  case N_TYPE_FUNCTION: {
    t = frontend_primitive(f, ZX_FUNCTION);
    if (n->a && n->a->kind == N_TYPE_NAME && !strcmp(n->a->text, "this")) {
      t->syntax = n;
    }
    if (n->type_parameters) {
      n->scope = scope = frontend_scope(f, scope, n);
      t->syntax = n;
      frontend_declare_type_parameters(f, scope, n);
    }
    t->constructor = !!(n->flags & F_CONSTRUCT);
    t->method_signature = !!(n->flags & F_METHOD_NAME);
    t->abstract_constructor = !!(n->flags & F_ABSTRACT);
    n->type = t;
    Node *first = n->items;
    if (first && first->a && first->a->kind == N_NAME &&
        !strcmp(first->a->text, "this")) {
      if (!first->annotation || t->constructor ||
          (first->flags & (F_OPTIONAL | F_REST))) {
        source_error(first->source, first->start, "TS2681: invalid this parameter");
      }
      t->receiver = frontend_type(f, scope, first->annotation);
      first = first->next;
    }
    for (Node *p = first; p; p = p->next) {
      t->arity++;
    }
    t->parameters = source_alloc(&f->arena, t->arity * sizeof *t->parameters);
    size_t i = 0;
    for (Node *p = first; p; p = p->next) {
      if (p->flags & F_SIGNATURE_PARAMETER) {
        if (signature_type_name(scope, p->a->text)) {
          source_diagnostic(
              p->source, p->start,
              "TS7051: Parameter has a name but no type. Did you mean 'arg%zu: %s%s'?",
              i, p->a->text, p->flags & F_REST ? "[]" : "");
        } else {
          source_diagnostic(
              p->source, p->start,
              p->flags & F_REST
                  ? "TS7019: Rest parameter implicitly has an 'any[]' type."
                  : "TS7006: Parameter implicitly has an 'any' type.");
        }
      }
      Type *pt = frontend_type(f, scope, p->annotation);
      /* Preserve the origin of a callback substituted for a whole method
       * parameter. Its variance differs from that of a declared callback
       * whose own inputs mention the enclosing type parameter. */
      if (t->method_signature && pt->kind == ZX_FUNCTION && p->annotation &&
          p->annotation->kind == N_TYPE_NAME) {
        Symbol *binding = frontend_find(scope, p->annotation->text, 1);
        if (binding && binding->declaration &&
            binding->declaration->kind == N_TYPE_PARAMETER) {
          p->annotation->symbol = binding;
          t->syntax = n;
        }
      }
      if (p->flags & F_REST) {
        if (frontend_kind(pt) != ZX_ARRAY && pt->kind != TYPE_UNKNOWN &&
            pt->kind != TYPE_ANY) {
          source_diagnostic(p->source, p->start,
                            "TS2370: rest parameter must be of an array type");
        }
        if (pt->kind == ZX_ARRAY && pt->syntax && pt->syntax->kind == N_TYPE_TUPLE) {
          expand_tuple_parameters(f, t, i, pt);
          break;
        }
        t->rest = 1;
        if (pt->kind == TYPE_UNION && frontend_kind(pt) == ZX_ARRAY) {
          t->syntax = n;
        }
        if (pt->kind == ZX_ARRAY) {
          pt = pt->element ? pt->element : frontend_primitive(f, TYPE_UNKNOWN);
        }
      } else if ((p->flags & F_OPTIONAL) && pt->kind != TYPE_ANY) {
        pt = frontend_union(f, pt, frontend_undefined(f));
      }
      if (!(p->flags & (F_OPTIONAL | F_REST))) {
        t->required = i + 1;
      }
      t->parameters[i++] = pt;
    }
    t->result = function_result(f, scope, t, first, n->a);
    break;
  }
  default:
    source_error(n->source, n->start, "unsupported type syntax");
  }
  return n->type = t;
}

static Type *get_property(Frontend *f, Type *t, const char *name) {
  if (t && t->kind == TYPE_ANY) {
    return t;
  }
  if (!t) {
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  t = frontend_expand_application(f, t);
  if (t->kind == TYPE_UNION) {
    return frontend_union(f, get_property(f, t->element, name),
                          get_property(f, t->result, name));
  }
  /* Return inference runs before expression checking. Read members through
   * the same constraint as check_property instead of treating the constraint
   * itself as a string index signature. */
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    Type *member = check_property(f, t, name);
    return member ? member : frontend_primitive(f, TYPE_UNKNOWN);
  }
  if (t->kind == TYPE_LITERAL) {
    t = t->element;
  }
  if (t->library_name && !strcmp(t->library_name, "globalThis")) {
    return check_property(f, t, name);
  }
  for (Symbol *s = t->properties; s; s = s->next) {
    if (!strcmp(s->name, name)) {
      return check_property(f, t, name);
    }
  }
  if ((t->kind == ZX_STRING || t->kind == ZX_ARRAY) && !strcmp(name, "length")) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  if (t->kind == ZX_FUNCTION) {
    Type *member = frontend_function_member(f, t, name);
    if (member) {
      return member;
    }
  }
  if (t->element && t->kind == ZX_OBJECT) {
    return t->element;
  }
  return frontend_primitive(f, TYPE_UNKNOWN);
}

#include "temporal_types.h"
#include "intl_types.h"
#include "atomic_types.h"

Type *frontend_iteration_element(Frontend *f, Type *source) {
  return frontend_iteration_element_at(f, source, NULL);
}

/* Inference only needs a type. At a use site, distinguish a malformed
 * iterator from a missing iteration protocol. */
Type *frontend_iteration_element_at(Frontend *f, Type *source, Node *at) {
  if (source->kind == TYPE_UNION) {
    Type *a = frontend_iteration_element_at(f, source->element, at),
         *b = frontend_iteration_element_at(f, source->result, at);
    return a && b ? check_union(f, a, b) : NULL;
  }
  if (source->kind == TYPE_ANY || source->kind == ZX_ARRAY ||
      frontend_kind(source) == ZX_STRING) {
    return frontend_from_element(f, source);
  }
  if (source->name && source->result &&
      (!strcmp(source->name, "Iterable") || !strcmp(source->name, "Generator") ||
       !strcmp(source->name, "Iterator") || !strcmp(source->name, "ArrayIterator") ||
       !strcmp(source->name, "Set") || !strcmp(source->name, "Map"))) {
    return source->result;
  }
  Type *method = check_property(f, source, "[Symbol.iterator]");
  if (!method || method->kind != ZX_FUNCTION || !method->result) {
    return method && method->kind == TYPE_ANY ? method : NULL;
  }
  Type *next = check_property(f, method->result, "next");
  if (!next || next->kind != ZX_FUNCTION || !next->result) {
    return next && next->kind == TYPE_ANY ? next : NULL;
  }
  Type *item = check_property(f, next->result, "value");
  if (at) {
    if (!item) {
      source_diagnostic(
          at->source, at->start,
          "TS2490: An iterator's next() result must have a value property.");
      return frontend_primitive(f, TYPE_ANY);
    }
    const char *methods[] = {"return", "throw"};
    for (size_t i = 0; i < 2; i++) {
      Type *member =
          check_without(f, check_property(f, method->result, methods[i]), ZX_VOID);
      if (member && member->kind != ZX_FUNCTION && member->kind != TYPE_ANY) {
        source_diagnostic(at->source, at->start,
                          "TS2767: The '%s' property of an iterator must be a method.",
                          methods[i]);
      }
    }
  }
  return item;
}

Type *frontend_async_iteration_element(Frontend *f, Type *source) {
  if (source->kind == TYPE_UNION) {
    Type *a = frontend_async_iteration_element(f, source->element);
    Type *b = frontend_async_iteration_element(f, source->result);
    return a && b ? check_union(f, a, b) : NULL;
  }
  if (source->name && source->result &&
      (!strcmp(source->name, "AsyncGenerator") ||
       !strcmp(source->name, "AsyncIterable") ||
       !strcmp(source->name, "AsyncIterator"))) {
    return source->result;
  }
  Type *method = check_property(f, source, "[Symbol.asyncIterator]");
  if (method && method->kind == ZX_FUNCTION && method->result) {
    Type *next = check_property(f, method->result, "next");
    if (next && next->kind == ZX_FUNCTION && next->result) {
      return check_property(f, frontend_awaited(f, next->result), "value");
    }
    return NULL;
  }
  Type *item = frontend_iteration_element(f, source);
  return item ? frontend_awaited(f, item) : NULL;
}

/* A computed key can exclude a literal member, a union of names, or
 * every member covered by a broad index type. */
static int rest_excludes(Type *key, const char *name) {
  if (!key) {
    return 0;
  }
  if (key->kind == TYPE_UNION) {
    return rest_excludes(key->element, name) || rest_excludes(key->result, name);
  }
  if (key->kind == TYPE_LITERAL) {
    return !strcmp(key->name, name);
  }
  return key->kind == ZX_STRING || key->kind == TYPE_ANY ||
         (key->kind == ZX_NUMBER && *name && name[strspn(name, "0123456789")] == 0);
}

/* Both eager checking and on-demand symbol inference must see the same
 * residual binding, including the new zero-based indices of a tuple tail. */
Type *frontend_rest_type(Frontend *f, Type *value, Node *pattern, size_t index) {
  if (value->kind == TYPE_UNION) {
    return frontend_union(f, frontend_rest_type(f, value->element, pattern, index),
                          frontend_rest_type(f, value->result, pattern, index));
  }
  if (pattern->kind == N_ARRAY) {
    if (!value->syntax || value->syntax->kind != N_TYPE_TUPLE) {
      Type *item = frontend_iteration_element(f, value);
      Type *rest = array(f, item ? item : frontend_primitive(f, TYPE_UNKNOWN));
      /* Library entry pairs expose their positions as numeric properties
       * without a source tuple. A rest pattern rebases those indices too. */
      if (value->kind == ZX_ARRAY) {
        for (Symbol *p = value->properties; p; p = p->next) {
          if (!isdigit((unsigned char)p->name[0])) {
            continue;
          }
          char *end;
          size_t key = strtoul(p->name, &end, 10);
          if (!*end && key >= index) {
            char name[32];
            snprintf(name, sizeof name, "%zu", key - index);
            property(f, rest, source_text(&f->arena, name, strlen(name)), p->type,
                     p->optional);
          }
        }
      }
      return rest;
    }
    Node *item = value->syntax->items;
    while (item && index &&
           !(item->kind == N_TYPE_TUPLE_ITEM && (item->flags & F_REST))) {
      item = item->next;
      index--;
    }
    Node *suffix = source_node(pattern->source, N_TYPE_TUPLE, pattern->start);
    suffix->items = item;
    return frontend_type(f, pattern->scope, suffix);
  }
  if (value->syntax && value->syntax->kind == N_TYPE_PARAMETER && value->element) {
    if (value->element->kind == TYPE_UNKNOWN ||
        value->element->kind == TYPE_NON_PRIMITIVE) {
      return frontend_primitive(f, ZX_OBJECT);
    }
    return frontend_rest_type(f, value->element, pattern, index);
  }
  if (value->kind == TYPE_ANY || value->kind == TYPE_UNKNOWN) {
    return value;
  }
  Type *rest = frontend_primitive(f, ZX_OBJECT);
  rest->element = value->element;
  rest->number_index = value->number_index;
  rest->symbol_index = value->symbol_index;
  for (Symbol *field = value->properties; field; field = field->next) {
    Type *copied = frontend_spread_member(f, value, field);
    if (!copied) {
      continue;
    }
    Node *b = pattern->items;
    while (b && !(b->flags & F_REST) && (!b->text || strcmp(b->text, field->name)) &&
           !(b->c && rest_excludes(b->c->type, field->name))) {
      b = b->next;
    }
    if (b && (b->flags & F_REST)) {
      property(f, rest, field->name, copied, field->optional);
    }
  }
  return rest;
}

static Node *pattern_binding(Node *pattern, const char *name) {
  if (!pattern) {
    return NULL;
  }
  if (pattern->kind == N_NAME) {
    return !strcmp(pattern->text, name) ? pattern : NULL;
  }
  for (Node *part = pattern->items; part; part = part->next) {
    Node *binding = pattern_binding(part->a, name);
    if (binding) {
      return binding;
    }
  }
  return NULL;
}

static Type *pattern_type(Frontend *f, Node *pattern, const char *name, Type *value) {
  if (pattern->kind == N_NAME) {
    return !strcmp(pattern->text, name) ? value : NULL;
  }
  size_t i = 0;
  for (Node *b = pattern->items; b; b = b->next, i++) {
    if (b->kind != N_EMPTY) {
      Type *part = b->flags & F_REST          ? frontend_rest_type(f, value, pattern, i)
                   : pattern->kind == N_ARRAY ? frontend_index_type(f, value, i)
                   : b->text                  ? get_property(f, value, b->text)
                                              : NULL;
      if (!part) {
        part = frontend_primitive(f, TYPE_UNKNOWN);
      }
      Type *result = pattern_type(f, b->a, name, part);
      if (result) {
        return result;
      }
    }
  }
  return NULL;
}

/* Calls in return expressions can depend on a result still being inferred.
 * Track the active signatures, not spelling, so shadowed names and references
 * to the function value itself do not introduce a cycle. */
typedef struct ReturnInference {
  struct ReturnInference *outer;
  Node *function;
  Node *callee;
  int circular;
} ReturnInference;

/* A named function expression is lowered to a private declaration and
 * a return of that declaration. Its signature is available while the
 * enclosing initializer is still being checked. */
static Node *named_function_expression(Node *init) {
  if (!init || init->kind != N_CALL || !init->name_start ||
      init->a->kind != N_FUNCTION || init->a->a->kind != N_BLOCK) {
    return NULL;
  }
  Node *first = init->a->a->items;
  return first && first->kind == N_FUNCTION && first->name_start == init->name_start
             ? first
             : NULL;
}

static Node *return_callee(Node *target) {
  Node *base = target->kind == N_GET ? target->a : target;
  if (base->kind != N_NAME || !base->symbol) {
    return NULL;
  }
  Node *decl = base->symbol->declaration;
  if (!decl || decl->annotation) {
    return NULL;
  }
  Node *fn = decl->kind == N_BIND ? decl->b : decl;
  if (target != base) {
    /* A class receiver is lowered to a binding cast to its instance shape.
     * Its methods can be in the middle of return type inference. */
    int instance = fn && fn->kind == N_CAST && fn->annotation &&
                   (fn->annotation->flags & F_CLASS) && !strcmp(base->text, "this");
    if (!instance && (!fn || fn->kind != N_OBJECT)) {
      return NULL;
    }
    Node *member = instance ? fn->annotation->items : fn->items;
    while (member && (!member->text || strcmp(member->text, target->text))) {
      member = member->next;
    }
    fn = !member ? NULL : instance ? member->b : member->a;
  }
  if (fn && fn->kind == N_CALL) {
    fn = named_function_expression(fn);
  }
  return fn && fn->kind == N_FUNCTION && !fn->annotation && !fn->c ? fn : NULL;
}

static void check_return_calls(ReturnInference *frame, Node *n, Node *expression) {
  if (!n || n->kind == N_FUNCTION) {
    return;
  }
  if (n->kind == N_CALL) {
    Node *fn = return_callee(n->a);
    /* A named function returning its own call directly contributes no
     * additional type to the union of its other return statements. */
    if (fn && !(n == expression && fn == frame->function && fn->text)) {
      for (ReturnInference *p = frame; p; p = p->outer) {
        if (p->function == fn) {
          for (ReturnInference *q = frame; q != p->outer; q = q->outer) {
            q->circular = 1;
          }
          break;
        }
      }
    }
  }
  check_return_calls(frame, n->a, expression);
  check_return_calls(frame, n->b, expression);
  check_return_calls(frame, n->c, expression);
  check_return_calls(frame, n->d, expression);
  for (Node *item = n->items; item; item = item->next) {
    check_return_calls(frame, item, expression);
  }
}

static Type *infer_return_value(Frontend *f, Scope *scope, Node *value) {
  if (f->checking && value && !frontend_javascript_source(value->source)) {
    ReturnInference *frame = f->inferring_returns;
    check_return_calls(frame, value, value);
    /* A direct recursive return adds no candidate. With no other returns,
     * a named declaration therefore has the result type never. */
    if (frame && frame->function->text && value->kind == N_CALL &&
        value->a->kind == N_NAME && return_callee(value->a) == frame->function) {
      return frontend_primitive(f, TYPE_NEVER);
    }
  }
  return frontend_infer(f, scope, value);
}

static Type *infer_returns(Frontend *f, Scope *scope, Node *n) {
  if (!n || n->kind == N_FUNCTION) {
    return NULL;
  }
  if (n->kind == N_RETURN) {
    return infer_return_value(f, scope, n->a);
  }
  Type *result = NULL;
  Node *children[] = {n->a, n->b, n->c, n->d};
  for (size_t i = 0; i < 4; i++) {
    Type *t = infer_returns(f, scope, children[i]);
    if (t) {
      result = result ? frontend_union(f, result, t) : t;
    }
  }
  for (Node *item = n->items; item; item = item->next) {
    Type *t = infer_returns(f, scope, item);
    if (t) {
      result = result ? frontend_union(f, result, t) : t;
    }
  }
  return result;
}

/* Infer the caller's parameter shape independently of the individual
 * variables bound in the body. A missing annotation on a leaf implies any,
 * but does not erase the required properties and tuple positions around it. */
static Type *binding_parameter(Frontend *f, Scope *scope, Node *pattern) {
  if (pattern->kind == N_NAME) {
    return frontend_primitive(f, TYPE_ANY);
  }
  int array = pattern->kind == N_ARRAY;
  Type *object = array ? NULL : frontend_primitive(f, ZX_OBJECT);
  Node *tuple =
      array ? source_node(pattern->source, N_TYPE_TUPLE, pattern->start) : NULL;
  Node **tail = array ? &tuple->items : NULL;
  Node *last_required = NULL;
  for (Node *b = pattern->items; b; b = b->next) {
    if (!b->b && !(b->flags & F_REST)) {
      last_required = b;
    }
  }
  for (Node *b = pattern->items; b; b = b->next) {
    if (!array && ((b->flags & F_REST) || b->c)) {
      object->element = frontend_primitive(f, TYPE_ANY);
      continue;
    }
    Type *value = b->b   ? frontend_infer(f, scope, b->b)
                  : b->a ? binding_parameter(f, scope, b->a)
                         : frontend_primitive(f, TYPE_ANY);
    if (b->b && value->kind == TYPE_LITERAL) {
      value = value->element;
    }
    if (array) {
      int rest = !!(b->flags & F_REST);
      int optional = !last_required && b->b;
      Node *slot = source_node(
          b->source, rest || optional ? N_TYPE_TUPLE_ITEM : N_TYPE_NAME, b->start);
      slot->flags = rest ? F_REST : optional ? F_OPTIONAL : 0;
      slot->type = b->b ? frontend_union(f, value, frontend_undefined(f)) : value;
      *tail = slot;
      tail = &slot->next;
      if (b == last_required) {
        last_required = NULL;
      }
    } else {
      property(f, object, b->text,
               b->b ? frontend_union(f, value, frontend_undefined(f)) : value, !!b->b);
    }
  }
  return array ? frontend_type(f, scope, tuple) : object;
}

typedef struct ReturnPath {
  const struct ReturnPath *outer;
  Symbol *symbol;
} ReturnPath;

static int return_seen(const ReturnPath *path, Symbol *symbol) {
  for (const ReturnPath *p = path; p; p = p->outer) {
    if (p->symbol == symbol) {
      return 1;
    }
  }
  return 0;
}

/* A function identity can be recursive. It is the use of its result, via a
 * call or ReturnType, that requires its return annotation to be resolved.
 * Object members, arrays and nested signatures defer that resolution. */
static int return_query(Node *type, Scope *scope, Symbol *root, const ReturnPath *path,
                        int result) {
  if (!type) {
    return 0;
  }
  if (type->kind == N_TYPE_UNION || type->kind == N_TYPE_INTERSECTION) {
    return return_query(type->a, scope, root, path, result) ||
           return_query(type->b, scope, root, path, result);
  }
  if (type->kind == N_TYPE_NAME && type->items && type->text &&
      !strcmp(type->text, "ReturnType") && !type->items->next &&
      !frontend_find(scope, type->text, 1)) {
    return return_query(type->items, scope, root, path, 1);
  }
  Symbol *symbol = NULL;
  if (type->kind == N_TYPE_NAME && !type->items) {
    symbol = frontend_find(scope, type->text, 1);
  } else if (type->kind == N_TYPE_QUERY && !type->a) {
    symbol = frontend_find(scope, type->text, 0);
  } else if (type->kind == N_CALL && !(type->flags & F_CONSTRUCT) && type->a &&
             type->a->kind == N_NAME) {
    symbol = type->a->symbol;
    result = 1;
  } else if (type->kind == N_NAME) {
    symbol = type->symbol;
  }
  symbol = frontend_resolve(symbol);
  if (!symbol || !symbol->declaration) {
    return 0;
  }
  if (symbol == root) {
    return result;
  }
  if (return_seen(path, symbol)) {
    return 0;
  }
  ReturnPath next = {path, symbol};
  Node *decl = symbol->declaration;
  if (decl->kind == N_TYPE && !decl->type_parameters &&
      return_query(decl->annotation, symbol->scope, root, &next, result)) {
    /* An alias for the callable itself is already complete by the time
     * ReturnType asks for its result. */
    if (!result) {
      source_diagnostic(decl->source, decl->name_start,
                        "TS2456: Type alias '%s' circularly references itself.",
                        symbol->name);
    }
    return 1;
  }
  if (decl->kind == N_FUNCTION && result && !decl->c) {
    return return_query(decl->annotation, decl->scope, root, &next, 0);
  }
  if (decl->kind == N_BIND && !decl->annotation && decl->a && decl->a->kind == N_NAME &&
      return_query(decl->b, symbol->scope, root, &next, result)) {
    if (!result) {
      source_diagnostic(
          decl->source, decl->a->start,
          "TS7022: '%s' is referenced in its own initializer and needs a type.",
          symbol->name);
    }
    return 1;
  }
  return 0;
}

static int circular_return(Node *fn) {
  if (!fn->annotation || fn->c || !fn->symbol || fn->symbol->declaration != fn ||
      (fn->flags & (F_CLASS | F_CHECKED))) {
    return 0;
  }
  if (!return_query(fn->annotation, fn->scope, fn->symbol, NULL, 0)) {
    return 0;
  }
  source_diagnostic(fn->source,
                    fn->annotation->kind == N_TYPE_QUERY && fn->annotation->name_start
                        ? fn->annotation->name_start
                        : fn->annotation->start,
                    "TS2577: Return type annotation circularly references itself.");
  return 1;
}

static Type *function_type(Frontend *f, Node *n) {
  if (n->type) {
    return n->type;
  }
  Type *t = frontend_primitive(f, ZX_FUNCTION);
  t->constructor = !!(n->flags & F_CLASS);
  t->method_signature = !!(n->flags & F_METHOD_NAME);
  t->abstract_constructor =
      t->constructor && n->annotation && (n->annotation->flags & F_ABSTRACT);
  n->type = t;
  if (t->constructor || n->type_parameters || n->c) {
    t->syntax = n;
  }
  if (n->type_parameters) {
    frontend_declare_type_parameters(f, n->scope, n);
  }
  /* Methods installed on the prototype run outside the allocation function
   * but see the same class type parameters. Their own parameters may shadow them. */
  Scope *outer = n->scope ? n->scope->parent : NULL;
  if (outer && outer->owner && outer->owner->kind == N_BLOCK &&
      (outer->owner->flags & F_NULL_BASE) && outer->owner->type_parameters) {
    frontend_declare_type_parameters(f, outer, outer->owner);
  }
  if (t->constructor && n->b) {
    Node *static_owner = source_node(n->source, N_BLOCK, n->start);
    static_owner->type_parameters = n->type_parameters;
    Scope *static_scope = frontend_scope(f, n->scope->parent, static_owner);
    for (Node *field = n->b->items; field; field = field->next) {
      Type *value = field->annotation
                        ? frontend_type(f, static_scope, field->annotation)
                        : infer_field(f, static_scope, n, field, field->a);
      if (!strcmp(field->text, "[]")) {
        set_index_type(t, frontend_type(f, static_scope, field->a), value,
                       !!(field->flags & F_READONLY));
      } else {
        property(f, t, field->text, value, 0)->declaration = field;
      }
    }
    check_member_indexes(f, n->b, t, NULL);
  }
  Node *shape = t->constructor ? n->annotation : NULL;
  if (shape && shape->c && shape->c->text &&
      (shape->c->kind == N_TYPE_NAME || shape->c->kind == N_TYPE_INITIALIZER)) {
    Symbol *parent = frontend_find(n->scope->parent, shape->c->text, 0);
    Type *base = parent && !parent->checking ? frontend_symbol_type(f, parent) : NULL;
    /* A derived constructor inherits named statics, but a static index
     * signature describes only the class that declares it. */
    int restricted = 0;
    for (Symbol *field = base && base != t ? base->properties : NULL; field;
         field = field->next) {
      Symbol *override = t->properties;
      while (override && strcmp(override->name, field->name)) {
        override = override->next;
      }
      if (!override) {
        property(f, t, field->name, field->type, field->optional)->declaration =
            field->declaration;
      } else if (!restricted &&
                 incompatible_access(field->declaration, override->declaration)) {
        source_diagnostic(shape->source, shape->name_start,
                          "TS2417: Class static side incorrectly extends its base "
                          "class. Property '%s' has incompatible visibility.",
                          field->name);
        restricted = 1;
      }
    }
  }
  Symbol *arguments = frontend_find(n->scope, "arguments", 0);
  t->takes_arguments =
      arguments && arguments->declaration == n && arguments->scope == n->scope;
  Node *first = n->items;
  if (first && first->a->kind == N_NAME &&
      (!strcmp(first->a->text, "this") ||
       ((n->flags & F_NEW_TARGET) &&
        (!(n->flags & F_CLASS) || frontend_javascript_source(n->source)) &&
        !strcmp(first->a->text, "[[NewTarget]]")))) {
    if (n->flags & F_ARROW) {
      source_error(first->source, first->start, "TS2730: invalid this parameter");
    }
    /* Class lowering inserts a receiver at the method token. Only a source
     * this parameter constrains the caller's receiver. */
    t->implicit_receiver =
        first->start == n->start || !strcmp(first->a->text, "[[NewTarget]]");
    first->type = t->receiver = first->annotation
                                    ? frontend_type(f, n->scope, first->annotation)
                                    : frontend_primitive(f, TYPE_ANY);
    first = first->next;
  }
  for (Node *p = first; p; p = p->next) {
    t->arity++;
  }
  t->parameters = source_alloc(&f->arena, t->arity * sizeof *t->parameters);
  size_t i = 0;
  for (Node *p = first; p; p = p->next) {
    Type *pt = p->annotation          ? frontend_type(f, n->scope, p->annotation)
               : p->b                 ? frontend_infer(f, n->scope, p->b)
               : p->a->kind != N_NAME ? binding_parameter(f, n->scope, p->a)
                                      : frontend_primitive(f, TYPE_UNKNOWN);
    /* A call can precede the function body. Infer a tuple-shaped default
     * from its binding pattern when building the initial signature. */
    if (!p->annotation && p->b && p->b->kind == N_ARRAY) {
      pt = check_binding_default(f, n->scope, p->a, p->b, pt);
    }
    if (!p->annotation && p->b && p->b->kind == N_OBJECT && p->a->kind == N_OBJECT &&
        pt->kind == ZX_OBJECT) {
      /* A default on a binding also permits the caller to supply that field. */
      for (Node *b = p->a->items; b; b = b->next) {
        if (b->b && b->text && !check_property(f, pt, b->text)) {
          Type *initial = frontend_infer(f, n->scope, b->b);
          property(f, pt, b->text, frontend_union(f, initial, frontend_undefined(f)),
                   1);
        }
      }
    }
    // A parameter initialized from a plain const literal is mutable, just as
    // if the literal appeared here. Preserve explicit types and const assertions.
    if (!p->annotation && p->b && p->b->kind == N_NAME && pt->kind == TYPE_LITERAL) {
      Symbol *source = frontend_resolve(p->b->symbol);
      Node *binding = source ? source->declaration : NULL;
      if (binding && binding->kind == N_BIND && !binding->annotation && binding->b &&
          (binding->b->kind == N_NUMBER || binding->b->kind == N_STRING ||
           binding->b->kind == N_BOOL)) {
        pt = pt->element;
      }
    }
    if (p->flags & F_REST) {
      if (((n->flags & F_ARROW) && p->name_start && (p->flags & F_OPTIONAL) && !p->b) ||
          (frontend_kind(pt) != ZX_ARRAY && pt->kind != TYPE_UNKNOWN &&
           pt->kind != TYPE_ANY)) {
        source_diagnostic(p->source, p->start,
                          "TS2370: A rest parameter must be of an array type.");
      }
      /* The parameter is an array inside the body and a repeated element
       * in the signature seen by callers. */
      t->rest = 1;
      p->type = frontend_kind(pt) == ZX_ARRAY ? pt : array(f, pt);
      if (pt->kind == TYPE_UNION && frontend_kind(pt) == ZX_ARRAY) {
        t->syntax = n;
        t->parameters[i++] = pt;
        continue;
      }
      if (pt->syntax && pt->syntax->kind == N_TYPE_TUPLE) {
        t->syntax = n;
      }
      t->parameters[i++] =
          p->type->element ? p->type->element : frontend_primitive(f, TYPE_UNKNOWN);
      continue;
    }
    if (!(p->flags & F_OPTIONAL)) {
      t->required = i + 1;
    } else {
      pt = frontend_union(f, pt, frontend_undefined(f));
    }
    t->parameters[i++] = pt;
    p->type = pt;
  }
  if (circular_return(n)) {
    n->annotation->type = frontend_primitive(f, TYPE_ANY);
  }
  t->result = n->annotation ? function_result(f, n->scope, t, first, n->annotation)
                            : frontend_primitive(f, TYPE_UNKNOWN);
  if (n->c) {
    /* The body uses its implementation parameters. Callers see only the
     * declared overloads, including ordinary functions and class methods. */
    Type **tail = &t->next;
    for (Node *part = n->c; part; part = part->next) {
      Node *sig = part->annotation;
      if (t->constructor) {
        sig->flags |= F_CONSTRUCT;
        sig->type_parameters = n->type_parameters;
        sig->a = n->annotation;
      }
      Type *overload = frontend_type(f, n->scope, sig);
      overload->abstract_constructor = t->abstract_constructor;
      *tail = overload;
      tail = &overload->next;
    }
  }
  if (!n->annotation) {
    ReturnInference *parent = f->inferring_returns;
    ReturnInference frame = {.outer = parent && parent->callee == n ? parent : NULL,
                             .function = n};
    f->inferring_returns = &frame;
    Type *result = n->a->kind == N_BLOCK ? infer_returns(f, n->scope, n->a)
                                         : infer_return_value(f, n->scope, n->a);
    f->inferring_returns = parent;
    if (frame.circular) {
      source_diagnostic(
          n->source, n->name_start ? n->name_start : n->start,
          "TS7023: Function implicitly has return type 'any' because it is "
          "referenced in one of its return expressions.");
      result = frontend_primitive(f, TYPE_ANY);
    }
    t->result = result ? result : frontend_primitive(f, ZX_VOID);
    if (n->flags & F_ASYNC) {
      t->result = frontend_promise(f, frontend_awaited(f, t->result));
    }
  }
  Type *overload = t->next;
  for (Node *part = n->c; part && overload;
       part = part->next, overload = overload->next) {
    if (!check_implementation(t, overload)) {
      source_diagnostic(part->source, part->start,
                        "TS2394: This overload signature is not compatible with its "
                        "implementation signature.");
      break;
    }
  }
  return t;
}

/* Enum member literals widen to their whole enum when inferred. Marked
 * member syntax links the resolved union back into each literal type. */
static void link_enum_literals(Frontend *f, Scope *scope, Node *syntax, Type *t) {
  if (!syntax) {
    return;
  }
  if (syntax->kind == N_TYPE_LITERAL) {
    if (syntax->type_parameters) {
      Type *literal = frontend_type(f, scope, syntax);
      if (literal->kind == TYPE_LITERAL && !literal->result) {
        literal->result = t;
      }
    }
    return;
  }
  if (syntax->kind == N_TYPE_UNION) {
    link_enum_literals(f, scope, syntax->a, t);
    link_enum_literals(f, scope, syntax->b, t);
  }
}

/* Only extends edges participate in an interface heritage cycle. A reference
 * inside a member or type argument may legitimately name the current type. */
typedef struct InterfaceVisit {
  Symbol *symbol;
  struct InterfaceVisit *next;
} InterfaceVisit;

static int recursive_base(Frontend *f, Scope *scope, Node *base, Symbol *origin,
                          InterfaceVisit **visited) {
  if (base->kind == N_TYPE_INTERSECTION) {
    return recursive_base(f, scope, base->a, origin, visited) ||
           recursive_base(f, scope, base->b, origin, visited);
  }
  if (base->kind != N_TYPE_NAME) {
    return 0;
  }
  Symbol *s = frontend_resolve(frontend_find(scope, base->text, 1));
  if (s == origin) {
    return 1;
  }
  if (!s || !s->declaration || s->declaration->kind != N_INTERFACE ||
      !s->declaration->a) {
    return 0;
  }
  /* A diamond reaches a shared ancestor through both branches. Visit it
   * once per origin, including when a separate cycle is reachable. */
  for (InterfaceVisit *p = *visited; p; p = p->next) {
    if (p->symbol == s) {
      return 0;
    }
  }
  InterfaceVisit *entry = source_alloc(&f->arena, sizeof *entry);
  entry->symbol = s;
  entry->next = *visited;
  *visited = entry;
  return recursive_base(f, s->scope, s->declaration->a, origin, visited);
}

/* Keep declared overloads first. Appending inherited signatures must never
 * alter the base's chain, which may be shared by unrelated derived types. */
static void inherit_signatures(Frontend *f, Type *type, Type *base) {
  if (type->kind == ZX_OBJECT) {
    Type own = *type;
    *type = *base;
    type->properties = own.properties;
    if (!type->syntax || type->syntax->kind != N_TYPE_FUNCTION) {
      type->syntax = own.syntax;
    }
    type->number_index = own.number_index;
    type->readonly_number_index = own.readonly_number_index;
    type->symbol_index = own.symbol_index;
    type->readonly_symbol_index = own.readonly_symbol_index;
    type->element = own.element;
    type->readonly_string_index = own.readonly_string_index;
    type->next = NULL;
    base = base->next;
  }
  Type *tail = type;
  while (tail->next) {
    tail = tail->next;
  }
  for (; base; base = base->next) {
    tail->next = frontend_primitive(f, ZX_FUNCTION);
    tail = tail->next;
    *tail = *base;
    tail->next = NULL;
  }
}

static int satisfies_member(Frontend *f, Type *from, Type *to) {
  if (from->kind != ZX_FUNCTION || to->kind != ZX_FUNCTION) {
    return check_assignable(from, to, 0);
  }
  for (Type *required = to; required; required = required->next) {
    Type *candidate = from;
    for (; candidate; candidate = candidate->next) {
      if (candidate->constructor != required->constructor) {
        continue;
      }
      /* Each overload is instantiated independently. Leave overload sets
       * nested in the parameters intact for their own structural comparison. */
      Type source = *align_signature(f, candidate, required), target = *required;
      source.next = target.next = NULL;
      if (check_assignable(&source, &target, 0)) {
        break;
      }
    }
    if (!candidate) {
      return 0;
    }
  }
  return 1;
}

static int restricted_member(Symbol *member) {
  return member->declaration &&
         (member->declaration->flags & (F_PRIVATE | F_PROTECTED));
}

/* An explicit member must satisfy every base independently. Without one,
 * two inherited members of the same name must have identical types. */
static void inherit_interface(Frontend *f, Scope *scope, Node *decl, Type *type,
                              Node *clause, Symbol *declared, int checking) {
  if (clause->kind == N_TYPE_INTERSECTION) {
    inherit_interface(f, scope, decl, type, clause->a, declared, checking);
    inherit_interface(f, scope, decl, type, clause->b, declared, checking);
    return;
  }
  Type *base = frontend_type(f, scope, clause);
  if (base == type || base->kind == TYPE_ANY) {
    return;
  }
  if (base->kind == ZX_ARRAY && type->kind == ZX_OBJECT) {
    /* Preserve identity for recursive members and inherit array operations. */
    Symbol *own = type->properties;
    *type = *base;
    type->syntax = decl;
    type->properties = own;
  } else if (base->kind == ZX_FUNCTION) {
    inherit_signatures(f, type, base);
  } else if (base->kind != ZX_OBJECT && base->kind != ZX_ARRAY &&
             base->kind != TYPE_NON_PRIMITIVE && base->kind != TYPE_PROMISE &&
             base->kind != TYPE_ELEMENT) {
    if (checking) {
      source_diagnostic(clause->source, clause->start,
                        "TS2312: An interface can only extend an object type or "
                        "intersection of object types with statically known members.");
    }
    return;
  }
  if (!type->number_index) {
    type->number_index = base->number_index;
    type->readonly_number_index = base->readonly_number_index;
  }
  if (!type->element) {
    type->element = base->element;
    type->readonly_string_index = base->readonly_string_index;
  }
  if (!type->symbol_index) {
    type->symbol_index = base->symbol_index;
    type->readonly_symbol_index = base->readonly_symbol_index;
  }
  if (checking) {
    check_member_indexes(f, decl->annotation, type, base);
  }
  int incompatible =
      checking && base->kind == ZX_OBJECT &&
      ((base->number_index &&
        !check_assignable(type->number_index, base->number_index, 0)) ||
       (base->element && !check_assignable(type->element, base->element, 0)) ||
       (base->symbol_index &&
        !check_assignable(type->symbol_index, base->symbol_index, 0)));
  for (Symbol *p = base->properties; p; p = p->next) {
    Symbol *own = type->properties;
    while (own && strcmp(own->name, p->name)) {
      own = own->next;
    }
    if (!own) {
      property(f, type, p->name, p->type, p->optional)->declaration = p->declaration;
      continue;
    }
    if (!checking) {
      continue;
    }
    Symbol *member = declared;
    while (member && member != own) {
      member = member->next;
    }
    if (member && (decl->annotation->flags & F_CLASS)) {
      /* A merged class shape already includes its superclass. Only members
       * written on this declaration override both inherited definitions. */
      Node *field = decl->annotation->items;
      while (field && field != own->declaration) {
        field = field->next;
      }
      if (!field) {
        member = NULL;
      }
    }
    if (member) {
      incompatible |= (own->optional && !p->optional) || restricted_member(p) ||
                      !satisfies_member(f, own->type, p->type);
    } else if (own->optional != p->optional ||
               (own->declaration != p->declaration &&
                (restricted_member(own) || restricted_member(p))) ||
               !satisfies_member(f, own->type, p->type) ||
               !satisfies_member(f, p->type, own->type)) {
      source_diagnostic(
          decl->source, decl->name_start,
          "TS2320: Interface '%s' inherits conflicting definitions of '%s'.",
          decl->text, p->name);
    }
  }
  if (incompatible) {
    source_diagnostic(decl->source, decl->name_start,
                      "TS2430: Interface '%s' incorrectly extends '%s'.", decl->text,
                      clause->text ? clause->text : "base type");
  }
}

/* A recursive alias must cross a container before referring to itself. */
static int direct_alias(Type *type, Type *pending) {
  return type == pending ||
         (type->kind == TYPE_UNION && (direct_alias(type->element, pending) ||
                                       direct_alias(type->result, pending)));
}

/* Follow the direct dependencies of a circular alias. Array, tuple and
 * object members may recurse legally and end this walk. */
static void report_alias_cycle(Scope *scope, Node *ref, Type *pending) {
  if (ref->kind == N_TYPE_UNION || ref->kind == N_TYPE_INTERSECTION) {
    report_alias_cycle(scope, ref->a, pending);
    report_alias_cycle(scope, ref->b, pending);
  } else if (ref->kind == N_TYPE_NAME) {
    Symbol *s = frontend_resolve(frontend_find(scope, ref->text, 1));
    Node *alias = s ? s->declaration : NULL;
    if (alias && alias->kind == N_TYPE && s->type == pending && !s->checking) {
      source_diagnostic(alias->source, alias->name_start,
                        "TS2456: Type alias '%s' circularly references itself.",
                        s->name);
      s->checking = 1;
      report_alias_cycle(s->scope, alias->annotation, pending);
      s->checking = 0;
    }
  }
}

/* Member lists from separate declarations share a type after merging. A
 * later property must repeat the original modifiers and type. Method
 * overloads are already grouped as a single symbol. */
static void check_merged_members(Type *type) {
  for (Symbol *p = type->properties; p; p = p->next) {
    Node *here = p->declaration;
    if (!here || !p->name) {
      continue;
    }
    for (Symbol *q = p->next; q; q = q->next) {
      Node *prior = q->declaration;
      if (!prior || !q->name || strcmp(q->name, p->name)) {
        continue;
      }
      check_property_pair(p, q);
      break;
    }
  }
}

Type *frontend_symbol_type(Frontend *f, Symbol *s) {
  s = frontend_resolve(s);
  if (!s) {
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  if (s->builtin == FRONTEND_GLOBAL_CONSTANT) {
    return !strcmp(s->name, "undefined") ? frontend_undefined(f)
                                         : frontend_primitive(f, ZX_NUMBER);
  }
  if (s->type) {
    return s->type;
  }
  /* Class expressions with static initializers have a synthetic lexical
   * scope. Its constructor is known before the enclosing call returns. */
  Node *init =
      s->declaration && s->declaration->kind == N_BIND ? s->declaration->b : NULL;
  Node *named = named_function_expression(init);
  if (named && !s->declaration->annotation) {
    return function_type(f, named);
  }
  if (init && init->kind == N_CALL && init->a->kind == N_FUNCTION &&
      init->a->a->kind == N_BLOCK) {
    Node *first = init->a->a->items;
    if (first && first->kind == N_VARIABLES && first->items->b &&
        (first->items->b->flags & F_CLASS) && first->items->a->kind == N_NAME &&
        !strncmp(first->items->a->text, "[[Class", 7)) {
      return function_type(f, first->items->b);
    }
  }
  /* A static method can use typeof its own class before the rest of the
   * constructor signature is filled in. Preserve the shared constructor. */
  if (s->checking && init && init->kind == N_FUNCTION && (init->flags & F_CLASS) &&
      init->type && init->type->constructor) {
    return init->type;
  }
  if (s->checking) {
    Node *decl = s->declaration;
    /* Object members can refer back to the interface being built, including
     * through another interface's array. Keep that object's identity so the
     * element type sees all members once the declaration is complete. */
    if (s->is_type && decl->kind == N_INTERFACE && !decl->type_parameters &&
        decl->annotation && decl->annotation->kind == N_TYPE_OBJECT) {
      Node *body = decl->annotation;
      /* A callable interface uses its first signature as the object itself.
       * Its result can already refer to that partially built signature. */
      if (body->type || (body->a && body->a->type)) {
        return body->type ? body->type : body->a->type;
      }
    }
    if (s->is_type && decl->kind == N_TYPE && !decl->type_parameters) {
      /* Fill the shared cell when the outer annotation has been resolved. */
      return s->type = frontend_primitive(f, TYPE_UNKNOWN);
    }
    /* The function identity is available even when its result is not.
     * A parameter default cycle is diagnosed by the binder. */
    if (decl->kind == N_FUNCTION && decl->type && decl->type->result) {
      return decl->type;
    }
    if (decl->kind == N_PARAM && !decl->annotation && decl->b) {
      return frontend_primitive(f, TYPE_ANY);
    }
    Node *owner = decl->scope ? decl->scope->owner : NULL;
    if (((decl->flags & F_VAR) && !decl->annotation && decl->b) ||
        (owner && (owner->kind == N_FOR_OF || owner->kind == N_FOR_IN) &&
         owner->a->items == decl)) {
      Node *binding = pattern_binding(decl->a, s->name);
      void (*report)(Source *, size_t, const char *, ...) =
          f->checking ? source_diagnostic : source_error;
      report(decl->source, binding ? binding->start : decl->start,
             "TS7022: %s is referenced in its own initializer and needs a type",
             s->name);
      Type *cycle = frontend_primitive(f, TYPE_ANY);
      if (decl->kind == N_BIND && decl->b && decl->a->kind == N_NAME) {
        cycle->syntax = decl;
        s->type = cycle;
      }
      return cycle;
    }
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  s->checking = 1;
  Node *n = s->declaration;
  Type *t = NULL;
  if (s->is_type) {
    Scope *scope = (n->flags & F_NAMESPACE) && n->annotation && n->annotation->scope
                       ? n->annotation->scope
                       : s->scope;
    /* A reopened namespace merges exported interfaces under qualified
     * names. Each member can still name its own interface without a prefix. */
    const char *member = n->kind == N_INTERFACE ? strrchr(s->name, '.') : NULL;
    if (member) {
      scope = frontend_scope(f, scope, n);
      frontend_declare(f, scope, member + 1, n, 1)->alias = s;
    }
    if (n->type_parameters) {
      scope = frontend_scope(f, scope, n);
      frontend_declare_type_parameters(f, scope, n);
    }
    if (n->kind == N_INTERFACE || (n->kind == N_TYPE && (n->flags & F_TEMPLATE))) {
      check_merged_parameters(f, scope, n);
    }
    if (!n->annotation) {
      t = core_type(f, s->name, NULL);
    } else {
      t = declaration_body(f, scope, n, n->type_parameters != NULL);
      if (n->c &&
          (n->kind == N_INTERFACE || (n->kind == N_TYPE && (n->flags & F_TEMPLATE)))) {
        check_merged_members(t);
      }
      if (n->kind == N_INTERFACE && (t->kind != ZX_FUNCTION || !t->syntax)) {
        t->syntax = n;
      } else if (n->kind == N_TYPE && s->type) {
        if (direct_alias(t, s->type)) {
          source_diagnostic(n->source, n->name_start,
                            "TS2456: Type alias '%s' circularly references itself.",
                            s->name);
          report_alias_cycle(scope, n->annotation, s->type);
          t = frontend_primitive(f, TYPE_ANY);
        }
        *s->type = *t;
        n->annotation->type = t = s->type;
        t->syntax = n;
      }
      if (n->kind == N_TYPE && (t->kind == TYPE_UNION || t->kind == TYPE_LITERAL)) {
        link_enum_literals(f, scope, n->annotation, t);
      }
      if (n->a && (n->kind == N_INTERFACE || (n->flags & F_TEMPLATE))) {
        InterfaceVisit *visited = NULL;
        if (recursive_base(f, scope, n->a, s, &visited)) {
          source_diagnostic(
              n->source, n->name_start,
              "TS2310: Type '%s' recursively references itself as a base type.",
              n->text);
        } else {
          GenericExpansion bases = {.previous = f->expansions};
          f->expansions = &bases;
          inherit_interface(f, scope, n, t, n->a, t->properties, 1);
          finish_expansion(f, &bases);
        }
      } else if (n->a) {
        Type *base = frontend_type(f, scope, n->a);
        for (Symbol *p = base == t ? NULL : base->properties; p; p = p->next) {
          property(f, t, p->name, p->type, p->optional)->declaration = p->declaration;
        }
      }
      if (n->kind == N_INTERFACE) {
        t->scope = n->type_parameters ? scope : NULL;
      }
    }
  } else if (n->kind == N_FUNCTION) {
    t = function_type(f, n);
  } else if (n->kind == N_TRY) {
    /* Strict TypeScript requires narrowing an arbitrary thrown value before
     * using its members. JavaScript catch bindings remain dynamic. */
    Node *binding = n->b;
    int unknown =
        binding && binding->kind == N_NAME && !frontend_javascript_source(n->source) &&
        (!binding->annotation ||
         (binding->annotation->text && !strcmp(binding->annotation->text, "unknown")));
    t = frontend_primitive(f, unknown ? TYPE_UNKNOWN : TYPE_ANY);
  } else if (n->kind == N_BIND || n->kind == N_PARAM) {
    Type *whole = n->annotation
                      ? frontend_type(f, n->scope ? n->scope : s->scope, n->annotation)
                  : n->b    ? frontend_infer(f, s->scope, n->b)
                  : n->type ? n->type
                            : frontend_primitive(f, TYPE_UNKNOWN);
    if (n->annotation && n->annotation->kind == N_TYPE_FUNCTION) {
      /* Merged ambient overloads chain further signatures after the first. */
      Type *tail = whole;
      for (Node *sig = n->annotation->next; sig && sig->kind == N_TYPE_FUNCTION;
           sig = sig->next) {
        tail->next = frontend_type(f, n->scope ? n->scope : s->scope, sig);
        tail = tail->next;
      }
    }
    /* A circular initializer can have a concrete expression result, e.g.
     * the last operand of a comma expression. The binding still has any. */
    t = s->type && s->type->syntax == n ? s->type
        : n->a                          ? pattern_type(f, n->a, s->name, whole)
                                        : whole;
  } else if (n->kind == N_EXPORT) {
    t = frontend_infer(f, s->scope, n->a);
  } else if (n->annotation) {
    t = frontend_type(f, s->scope, n->annotation);
  }
  if (!t) {
    t = frontend_primitive(f, TYPE_UNKNOWN);
  }
  s->type = t;
  s->checking = 0;
  return t;
}

static Type *object_fields(Frontend *f, const char *const *names, int kind) {
  Type *t = frontend_primitive(f, ZX_OBJECT);
  for (size_t i = 0; names[i]; i++) {
    property(f, t, names[i], frontend_primitive(f, kind), 0);
  }
  return t;
}

Type *frontend_dom_element(Frontend *f, const char *name) {
  static const char *names[] = {"id", "tagName", "localName", "className", NULL};
  Type *element = object_fields(f, names, ZX_STRING);
  property(f, element, "isConnected", frontend_primitive(f, ZX_BOOLEAN), 0);
  property(f, element, "focus",
           library_function(f, frontend_primitive(f, ZX_VOID), 0, NULL, NULL, NULL), 0);
  if (name && !strcmp(name, "HTMLDetailsElement")) {
    property(f, element, "open", frontend_primitive(f, ZX_BOOLEAN), 0);
    property(f, element, "name", frontend_primitive(f, ZX_STRING), 0);
  }
  return element;
}

/* The host owns DOM nodes and resolves their tag-specific IDL members. Keep
 * the document entry points typed independently of the host node interface. */
void frontend_web_globals(Frontend *f, Scope *scope) {
  static const char *const globals[] = {"window",
                                        "localStorage",
                                        "sessionStorage",
                                        "eval",
                                        "import",
                                        "performance",
                                        "XPathResult",
                                        "WebAssembly",
                                        "Temporal",
                                        "atob",
                                        "btoa",
                                        "fetch",
                                        "HTMLScriptElement",
                                        "Reflect",
                                        "Window",
                                        "Location",
                                        "self",
                                        "globalThis",
                                        "getComputedStyle",
                                        "matchMedia",
                                        "CSS",
                                        "history",
                                        "navigation",
                                        "location",
                                        "scrollX",
                                        "scrollY",
                                        "Node",
                                        "NodeFilter",
                                        "Element",
                                        "AbortSignal",
                                        "innerWidth",
                                        "innerHeight",
                                        "devicePixelRatio",
                                        "crypto",
                                        "scrollTo",
                                        "scrollBy",
                                        "addEventListener",
                                        "removeEventListener",
                                        "dispatchEvent",
                                        "pageYOffset",
                                        "structuredClone",
                                        "isSecureContext",
                                        "crossOriginIsolated",
                                        "origin",
                                        "frames",
                                        "parent",
                                        "top",
                                        "postMessage",
                                        "setTimeout",
                                        "clearTimeout",
                                        "setInterval",
                                        "clearInterval",
                                        "queueMicrotask",
                                        "requestAnimationFrame",
                                        "cancelAnimationFrame",
                                        "customElements",
                                        "HTMLElement",
                                        "HTMLButtonElement",
                                        "HTMLDetailsElement",
                                        "navigator",
                                        "createImageBitmap"};
  static const char *const constructors[] = {"Option",
                                             "Function",
                                             "XMLSerializer",
                                             "ResizeObserver",
                                             "IntersectionObserver",
                                             "MutationObserver",
                                             "AbortController",
                                             "BroadcastChannel",
                                             "Response",
                                             "URL",
                                             "MessageChannel",
                                             "EventSource",
                                             "WebSocket",
                                             "Event",
                                             "KeyboardEvent",
                                             "PointerEvent",
                                             "MouseEvent",
                                             "DragEvent",
                                             "MessageEvent",
                                             "HashChangeEvent",
                                             "PopStateEvent",
                                             "PageRevealEvent",
                                             "PageSwapEvent",
                                             "PageTransitionEvent",
                                             "CommandEvent",
                                             "ToggleEvent",
                                             "StorageEvent",
                                             "TrackEvent",
                                             "CustomEvent",
                                             "SubmitEvent",
                                             "EventTarget",
                                             "CloseWatcher",
                                             "DataTransfer",
                                             "ImageData",
                                             "Worker",
                                             "SharedWorker",
                                             "OfflineAudioContext",
                                             "AudioWorkletNode",
                                             "Path2D",
                                             "CustomElementRegistry",
                                             "Image",
                                             "OffscreenCanvas",
                                             "Sanitizer",
                                             "VTTCue",
                                             "Blob",
                                             "FormData",
                                             "URLSearchParams"};
  static Source source = {"ziran", "", 0, NULL};
  for (int ctor = 0; ctor <= 1; ctor++) {
    const char *const *names = ctor ? constructors : globals;
    size_t count = ctor ? sizeof constructors / sizeof *constructors
                        : sizeof globals / sizeof *globals;
    for (size_t i = 0; i < count; i++) {
      /* These ECMAScript bindings share the Window implementation but are
       * available independently of the host DOM declarations. */
      if (f->exclude_dom && strcmp(names[i], "eval") && strcmp(names[i], "import") &&
          strcmp(names[i], "Temporal") && strcmp(names[i], "Reflect") &&
          strcmp(names[i], "globalThis") && strcmp(names[i], "Function")) {
        continue;
      }
      Node *n = source_node(&(Source){"ziran", "", 0, &f->arena}, N_NAME, 0);
      n->source = &source;
      Symbol *symbol = frontend_declare(f, scope, names[i], n, 0);
      symbol->builtin = ctor ? FRONTEND_WINDOW_CONSTRUCTOR : FRONTEND_WINDOW_MEMBER;
    }
  }
}

static Type *document_type(Frontend *f) {
  Type *document = frontend_primitive(f, ZX_OBJECT);
  Type *node = frontend_primitive(f, TYPE_ANY);
  node->name = "WebIDL";
  property(f, document, "hidden", frontend_primitive(f, ZX_BOOLEAN), 0);
  property(f, document, "location", node, 0);
  property(f, document, "addEventListener", node, 0);
  property(f, document, "removeEventListener", node, 0);
  property(f, document, "dispatchEvent", node, 0);
  property(f, document, "defaultView", node, 0);
  property(f, document, "body", node, 0);
  property(f, document, "documentElement", node, 0);
  property(f, document, "head", node, 0);
  property(f, document, "activeElement", node, 0);
  property(f, document, "all", node, 0);
  property(f, document, "featurePolicy", node, 0);
  property(f, document, "fullscreenEnabled", frontend_primitive(f, ZX_BOOLEAN), 0);
  property(f, document, "fullscreenElement", node, 0);
  property(f, document, "exitFullscreen", node, 0);
  property(f, document, "elementFromPoint", node, 0);
  property(f, document, "cookie", frontend_primitive(f, ZX_STRING), 0);
  property(f, document, "implementation", node, 0);
  property(f, document, "getElementsByTagName", node, 0);
  property(f, document, "createTreeWalker", node, 0);
  property(f, document, "createNodeIterator", node, 0);
  property(f, document, "evaluate", node, 0);
  const char *metadata[] = {"title",        "designMode", "readyState",
                            "characterSet", "charset",    "inputEncoding",
                            "contentType",  "compatMode", "URL",
                            "documentURI",  "baseURI",    "visibilityState"};
  for (size_t i = 0; i < sizeof metadata / sizeof *metadata; i++) {
    property(f, document, metadata[i], frontend_primitive(f, ZX_STRING), 0);
  }
  const char *factories[] = {"createRange", "createDocumentFragment", "open", "close"};
  for (size_t i = 0; i < sizeof factories / sizeof *factories; i++) {
    Type *fn = frontend_primitive(f, ZX_FUNCTION);
    fn->result = !strcmp(factories[i], "close") ? frontend_primitive(f, ZX_VOID) : node;
    property(f, document, factories[i], fn, 0);
  }
  Type *write = frontend_primitive(f, ZX_FUNCTION);
  write->arity = write->rest = 1;
  write->parameters = source_alloc(&f->arena, sizeof *write->parameters);
  write->parameters[0] = frontend_primitive(f, ZX_STRING);
  write->result = frontend_primitive(f, ZX_VOID);
  property(f, document, "write", write, 0);
  property(f, document, "writeln", write, 0);
  const char *methods[] = {"createElement", "createTextNode", "querySelector",
                           "createEvent",   "getElementById", "querySelectorAll"};
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    Type *fn = frontend_primitive(f, ZX_FUNCTION);
    fn->required = 1;
    fn->arity = !strcmp(methods[i], "createElement") ? 2 : 1;
    fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
    fn->parameters[0] = frontend_primitive(f, ZX_STRING);
    if (fn->arity == 2) {
      fn->parameters[1] = node;
    }
    fn->result = !strcmp(methods[i], "querySelectorAll") ? array(f, node) : node;
    property(f, document, methods[i], fn, 0);
  }
  return document;
}

Type *frontend_from_element(Frontend *f, Type *source) {
  if (source->kind == TYPE_UNION) {
    Type *a = frontend_from_element(f, source->element),
         *b = frontend_from_element(f, source->result);
    return a && b ? frontend_union(f, a, b) : NULL;
  }
  if (source->kind == TYPE_ANY) {
    return source;
  }
  if (frontend_kind(source) == ZX_STRING) {
    return frontend_primitive(f, ZX_STRING);
  }
  if (source->kind == ZX_ARRAY) {
    return source->element;
  }
  if (source->kind == ZX_OBJECT && source->name &&
      (!strcmp(source->name, "ArrayIterator") ||
       collection_id(source->name) == ZX_BUILTIN_SET ||
       collection_id(source->name) == ZX_BUILTIN_MAP)) {
    return source->result;
  }
  if (source->kind != ZX_OBJECT ||
      frontend_kind(get_property(f, source, "length")) != ZX_NUMBER) {
    return NULL;
  }
  Type *element = source->element;
  for (Symbol *field = source->properties; field; field = field->next) {
    if (field->name[0] && !field->name[strspn(field->name, "0123456789")]) {
      element = element ? frontend_union(f, element, field->type) : field->type;
    }
  }
  return element ? element : frontend_primitive(f, TYPE_UNKNOWN);
}

static Type *builtin_result(Frontend *f, int id, Node *args, Scope *scope) {
  if (ZX_ERROR_CONSTRUCTOR(id)) {
    return error_type(f, id);
  }
  if (id == ZX_BUILTIN_IS_ERROR) {
    return frontend_primitive(f, ZX_BOOLEAN);
  }
  switch (id) {
  case 0:
  case 13:
  case ZX_BUILTIN_FOCUS:
    return frontend_primitive(f, ZX_VOID);
  case 1:
    return core_type(f, "Signal", args ? frontend_infer(f, scope, args) : NULL);
  case 2:
  case ZX_BUILTIN_ENCODE_URI:
  case ZX_BUILTIN_ENCODE_COMPONENT:
  case ZX_BUILTIN_DECODE_URI:
  case ZX_BUILTIN_DECODE_COMPONENT:
  case 16:
  case 22:
  case ZX_BUILTIN_STRING_RAW:
  case ZX_BUILTIN_FROM_CODE_POINT:
  case 26:
    return frontend_primitive(f, ZX_STRING);
  case 3:
  case 5:
  case 6:
  case 7:
  case 8:
  case 9:
  case ZX_BUILTIN_SIN:
  case ZX_BUILTIN_COS:
  case ZX_BUILTIN_NUMBER:
  case 10:
  case 11:
  case 18:
  case ZX_BUILTIN_TAN:
  case ZX_BUILTIN_ASIN:
  case ZX_BUILTIN_ACOS:
  case ZX_BUILTIN_ATAN:
  case ZX_BUILTIN_ATAN2:
  case ZX_BUILTIN_POW:
  case ZX_BUILTIN_EXP:
  case ZX_BUILTIN_LOG:
  case ZX_BUILTIN_LOG2:
  case ZX_BUILTIN_LOG10:
  case ZX_BUILTIN_ROUND:
  case ZX_BUILTIN_SIGN:
  case ZX_BUILTIN_CBRT:
  case ZX_BUILTIN_HYPOT:
  case ZX_BUILTIN_ACOSH:
  case ZX_BUILTIN_ASINH:
  case ZX_BUILTIN_ATANH:
  case ZX_BUILTIN_CLZ32:
  case ZX_BUILTIN_COSH:
  case ZX_BUILTIN_EXPM1:
  case ZX_BUILTIN_FROUND:
  case ZX_BUILTIN_F16ROUND:
  case ZX_BUILTIN_LOG1P:
  case ZX_BUILTIN_SINH:
  case ZX_BUILTIN_TANH:
  case ZX_BUILTIN_IMUL:
  case ZX_BUILTIN_RANDOM:
  case ZX_BUILTIN_PARSE_FLOAT:
  case ZX_BUILTIN_PARSE_INT:
    return frontend_primitive(f, ZX_NUMBER);
  case 12: {
    Node *initial = args && args->next ? args->next->next : NULL;
    return frontend_infer(f, scope, initial);
  }
  case 15:
  case ZX_BUILTIN_NATIVE_BINDING:
    return frontend_primitive(f, TYPE_ANY);
  case 17: {
    Type *t = frontend_primitive(f, ZX_OBJECT);
    property(f, t, "ok", frontend_primitive(f, ZX_BOOLEAN), 0);
    property(f, t, "value", frontend_primitive(f, TYPE_UNKNOWN), 0);
    property(f, t, "error", frontend_primitive(f, ZX_STRING), 0);
    return t;
  }
  case ZX_BUILTIN_BOOLEAN:
  case ZX_BUILTIN_GLOBAL_NAN:
  case ZX_BUILTIN_GLOBAL_FINITE:
  case ZX_BUILTIN_IS_FINITE:
  case ZX_BUILTIN_IS_INTEGER:
  case ZX_BUILTIN_IS_NAN:
  case ZX_BUILTIN_IS_SAFE_INTEGER:
  case 20:
    return frontend_primitive(f, ZX_BOOLEAN);
  case 21:
    return array(f, frontend_primitive(f, ZX_STRING));
  case ZX_BUILTIN_ARRAY_OF:
    return array(f, args ? frontend_infer(f, scope, args)
                         : frontend_primitive(f, TYPE_UNKNOWN));
  case ZX_BUILTIN_ARRAY_FROM: {
    Type *element = args && args->next ? frontend_infer(f, scope, args->next)->result
                    : args ? frontend_from_element(f, frontend_infer(f, scope, args))
                           : NULL;
    return array(f, element ? element : frontend_primitive(f, TYPE_UNKNOWN));
  }
  case ZX_BUILTIN_MAP:
  case ZX_BUILTIN_SET:
  case ZX_BUILTIN_WEAK_MAP:
  case ZX_BUILTIN_WEAK_SET:
  case ZX_BUILTIN_WEAK_REF:
  case ZX_BUILTIN_FINALIZATION_REGISTRY:
  case ZX_BUILTIN_MAP_GROUP_BY: {
    static const char *const names[] = {
        "Map", "Set", "WeakMap", "WeakSet", "WeakRef", "FinalizationRegistry", "Map"};
    return frontend_collection(f, names[id - ZX_BUILTIN_MAP], NULL, NULL);
  }
  case ZX_BUILTIN_ARRAY:
    return array(f, frontend_primitive(f, TYPE_ANY));
  case ZX_BUILTIN_ARRAY_FROM_ASYNC:
    return frontend_promise(f, array(f, frontend_primitive(f, TYPE_UNKNOWN)));
  case ZX_BUILTIN_DISPOSABLE_STACK:
  case ZX_BUILTIN_ASYNC_DISPOSABLE_STACK:
    return frontend_disposable(f, id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK, 1);
  case ZX_BUILTIN_REGEXP:
    return frontend_regexp(f);
  case ZX_BUILTIN_REGEXP_ESCAPE:
    return frontend_primitive(f, ZX_STRING);
  case ZX_BUILTIN_BIGINT:
  case ZX_BUILTIN_BIGINT_AS_INT_N:
  case ZX_BUILTIN_BIGINT_AS_UINT_N:
    return frontend_bigint(f);
  case ZX_BUILTIN_DATE:
    return date_type(f);
  case ZX_BUILTIN_DATE_PARSE:
  case ZX_BUILTIN_DATE_UTC:
    return frontend_primitive(f, ZX_NUMBER);
  case ZX_BUILTIN_DATE_STRING:
    return frontend_primitive(f, ZX_STRING);
  case ZX_BUILTIN_SYMBOL:
  case ZX_BUILTIN_SYMBOL_FOR:
    return symbol_type(f);
  case ZX_BUILTIN_SYMBOL_KEY_FOR:
    return frontend_union(f, frontend_primitive(f, ZX_STRING), frontend_undefined(f));
  case ZX_BUILTIN_ITERATOR_FROM: {
    Type *source = args ? frontend_infer(f, scope, args) : NULL;
    Type *item = source ? frontend_from_element(f, source) : NULL;
    return frontend_iterator(f, item ? item : frontend_primitive(f, TYPE_UNKNOWN));
  }
  case ZX_BUILTIN_OBJECT: {
    Type *value = args ? frontend_infer(f, scope, args) : NULL;
    if (value && (value->kind == ZX_OBJECT || value->kind == ZX_ARRAY ||
                  value->kind == ZX_FUNCTION)) {
      return value;
    }
    Type *obj = frontend_primitive(f, ZX_OBJECT);
    obj->name = "Object";
    if (value && value->kind != ZX_VOID && value->kind != ZX_NULL) {
      property(f, obj, "valueOf", library_function(f, value, 0, NULL, NULL, NULL), 0);
    }
    return obj;
  }
  case ZX_BUILTIN_OBJECT_CREATE:
  case ZX_BUILTIN_OBJECT_SET_PROTOTYPE:
    return frontend_primitive(f, TYPE_ANY);
  case ZX_BUILTIN_OBJECT_DEFINE:
  case ZX_BUILTIN_OBJECT_DEFINE_MANY:
  case ZX_BUILTIN_OBJECT_FREEZE:
  case ZX_BUILTIN_OBJECT_SEAL:
  case ZX_BUILTIN_OBJECT_PREVENT:
    return args ? frontend_infer(f, scope, args) : frontend_primitive(f, ZX_OBJECT);
  case ZX_BUILTIN_OBJECT_DESCRIPTOR:
  case ZX_BUILTIN_REFLECT_DESCRIPTOR: {
    Type *source = args ? frontend_infer(f, scope, args) : NULL;
    if (source && source->kind == TYPE_ANY) {
      return source;
    }
    Type *desc = descriptor_type(f, frontend_primitive(f, TYPE_ANY));
    return frontend_union(f, desc, frontend_undefined(f));
  }
  case ZX_BUILTIN_OBJECT_DESCRIPTORS: {
    Type *record = frontend_primitive(f, ZX_OBJECT);
    record->element = descriptor_type(f, frontend_primitive(f, TYPE_ANY));
    return record;
  }
  case ZX_BUILTIN_REFLECT_KEYS:
    return array(f,
                 frontend_union(f, frontend_primitive(f, ZX_STRING), symbol_type(f)));
  case ZX_BUILTIN_REFLECT_PROTOTYPE:
  case ZX_BUILTIN_PROXY:
  case ZX_BUILTIN_REVOCABLE: {
    Type *target = args ? frontend_infer(f, scope, args)
                        : frontend_primitive(f, TYPE_NON_PRIMITIVE);
    if (id == ZX_BUILTIN_PROXY) {
      return target;
    }
    Type *result = frontend_primitive(f, ZX_OBJECT);
    property(f, result, "proxy", target, 0);
    property(f, result, "revoke",
             library_function(f, frontend_primitive(f, ZX_VOID), 0, NULL, NULL, NULL),
             0);
    return result;
  }
  case ZX_BUILTIN_REFLECT_CONSTRUCT: {
    Type *ctor = args ? frontend_infer(f, scope, args) : NULL;
    return ctor && ctor->result ? ctor->result : frontend_primitive(f, TYPE_UNKNOWN);
  }
  case ZX_BUILTIN_REFLECT_APPLY:
  case ZX_BUILTIN_REFLECT_GET:
    return frontend_primitive(f, TYPE_ANY);
  case ZX_BUILTIN_OBJECT_EXTENSIBLE:
  case ZX_BUILTIN_OBJECT_FROZEN:
  case ZX_BUILTIN_OBJECT_SEALED:
  case ZX_BUILTIN_REFLECT_DEFINE:
  case ZX_BUILTIN_REFLECT_SET:
  case ZX_BUILTIN_REFLECT_HAS:
  case ZX_BUILTIN_REFLECT_SET_PROTOTYPE:
  case ZX_BUILTIN_REFLECT_DELETE:
  case ZX_BUILTIN_REFLECT_PREVENT:
  case ZX_BUILTIN_REFLECT_EXTENSIBLE:
  case ZX_BUILTIN_OBJECT_IS:
  case ZX_BUILTIN_OBJECT_HAS_OWN:
    return frontend_primitive(f, ZX_BOOLEAN);
  case ZX_BUILTIN_OBJECT_NAMES:
    return array(f, frontend_primitive(f, ZX_STRING));
  case ZX_BUILTIN_OBJECT_VALUES:
  case ZX_BUILTIN_OBJECT_ENTRIES: {
    Type *source = args ? frontend_infer(f, scope, args) : NULL;
    // Enumeration skips missing keys, but an explicitly undefined value
    // is still present and must stay in the item type.
    Type *item =
        source ? (source->present_element ? source->present_element : source->element)
               : NULL;
    if (source && source->kind == ZX_STRING) {
      item = frontend_primitive(f, ZX_STRING);
    }
    if (source && source->kind == ZX_OBJECT) {
      for (Symbol *p = source->properties; p; p = p->next) {
        /* Object.values and entries enumerate only string-named properties. */
        Node *key = p->declaration && p->declaration->kind == N_PROPERTY
                        ? p->declaration->d
                        : NULL;
        if (key && key->type && key->type->kind == TYPE_SYMBOL) {
          continue;
        }
        item = item ? frontend_union(f, item, p->type) : p->type;
      }
    }
    if (!item) {
      item = frontend_primitive(f, TYPE_UNKNOWN);
    }
    if (id == ZX_BUILTIN_OBJECT_VALUES) {
      return array(f, item);
    }
    Type *key = frontend_primitive(f, ZX_STRING),
         *pair = array(f, frontend_union(f, key, item));
    property(f, pair, "0", key, 0);
    property(f, pair, "1", item, 0);
    return array(f, pair);
  }
  case ZX_BUILTIN_OBJECT_FROM_ENTRIES: {
    Type *source = args ? frontend_infer(f, scope, args) : NULL;
    Type *entry = source ? frontend_from_element(f, source) : NULL;
    Type *record = frontend_primitive(f, ZX_OBJECT);
    if (args && args->kind == N_ARRAY) {
      for (Node *pair = args->items; pair; pair = pair->next) {
        if (pair->kind != N_ARRAY || !pair->items || !pair->items->next) {
          continue;
        }
        Type *value = frontend_infer(f, scope, pair->items->next);
        record->element =
            record->element ? frontend_union(f, record->element, value) : value;
      }
    }
    if (!record->element && entry) {
      record->element = frontend_index_type(f, entry, 1);
    }
    if (!record->element) {
      record->element = frontend_primitive(f, TYPE_UNKNOWN);
    }
    return record;
  }
  case ZX_BUILTIN_OBJECT_ASSIGN: {
    Type *record = frontend_primitive(f, ZX_OBJECT);
    for (Node *arg = args; arg; arg = arg->next) {
      Type *source = frontend_infer(f, scope, arg);
      /* Later sources replace earlier keys. Keep only the effective field
       * so another assignment cannot reverse an old override. */
      for (Symbol *p = source->properties; p; p = p->next) {
        Symbol *field = record->properties;
        while (field && strcmp(field->name, p->name)) {
          field = field->next;
        }
        if (!field) {
          property(f, record, p->name, p->type, p->optional);
        } else {
          field->type = p->type;
          field->optional = p->optional;
        }
      }
      if (source->element) {
        record->element = source->element;
      }
    }
    return record;
  }
  case ZX_BUILTIN_OBJECT_GROUP_BY:
    return frontend_primitive(f, ZX_OBJECT);
  case ZX_BUILTIN_OBJECT_SYMBOLS:
    return array(f, symbol_type(f));
  case ZX_BUILTIN_GET_PROTOTYPE_OF:
    return frontend_primitive(f, TYPE_ANY);
  case ZX_BUILTIN_PROMISE_ALL:
  case ZX_BUILTIN_PROMISE_ALL_SETTLED:
  case ZX_BUILTIN_PROMISE_ANY:
  case ZX_BUILTIN_PROMISE_RACE:
  case ZX_BUILTIN_PROMISE_TRY: {
    Type *input = args ? frontend_infer(f, scope, args) : NULL;
    int settled = id == ZX_BUILTIN_PROMISE_ALL_SETTLED;
    int collect = id == ZX_BUILTIN_PROMISE_ALL || settled;
    if (collect && input) {
      Type *tuple = promise_tuple(f, scope, args, input, settled);
      if (tuple) {
        return frontend_promise(f, tuple);
      }
    }
    Type *element =
        input ? (id == ZX_BUILTIN_PROMISE_TRY ? input->result
                                              : frontend_from_element(f, input))
              : NULL;
    element = promise_item(f, element ? element : frontend_primitive(f, TYPE_UNKNOWN),
                           settled);
    if (collect) {
      element = array(f, element);
    }
    return frontend_promise(f, element);
  }
  case ZX_BUILTIN_PROMISE_RESOLVE: {
    Type *value = frontend_infer(f, scope, args);
    return value->kind == TYPE_PROMISE ? value : frontend_promise(f, value);
  }
  case ZX_BUILTIN_PROMISE_REJECT:
    return frontend_promise(f, frontend_primitive(f, TYPE_NEVER));
  case ZX_BUILTIN_PROMISE:
    return frontend_promise(f, NULL);
  case ZX_BUILTIN_PROMISE_WITH_RESOLVERS:
    return frontend_resolvers(f, frontend_primitive(f, TYPE_UNKNOWN));
  case ZX_BUILTIN_DOM_PARSER: {
    Type *parser = frontend_primitive(f, ZX_OBJECT);
    Type *parse = frontend_primitive(f, ZX_FUNCTION);
    parse->arity = parse->required = 2;
    parse->parameters = source_alloc(&f->arena, 2 * sizeof *parse->parameters);
    parse->parameters[0] = parse->parameters[1] = frontend_primitive(f, ZX_STRING);
    parse->result = document_type(f);
    property(f, parser, "parseFromString", parse, 0);
    return parser;
  }
  case ZX_BUILTIN_PARSE_HTML_UNSAFE:
    return document_type(f);
  case ZX_BUILTIN_QUERY_SELECTOR:
  case ZX_BUILTIN_ELEMENT_BY_ID: {
    /* Dynamic WebIDL arguments have the same late-bound node interface as
     * calls through a document reference. Static queries remain nullable. */
    Type *arg = args ? frontend_infer(f, scope, args) : NULL;
    if (arg && arg->kind == TYPE_ANY && arg->name && !strcmp(arg->name, "WebIDL")) {
      return arg;
    }
    Type *element = frontend_dom_element(f, NULL);
    return frontend_union(f, element, frontend_primitive(f, ZX_NULL));
  }
  case ZX_BUILTIN_DROPPED:
    return array(f, frontend_primitive(f, ZX_STRING));
  case 25: {
    static const char *names[] = {"year",   "month",  "day",    "hour",
                                  "minute", "second", "offset", NULL};
    return object_fields(f, names, ZX_NUMBER);
  }
  case 27: {
    static const char *names[] = {"width", "height", NULL};
    return object_fields(f, names, ZX_NUMBER);
  }
  case ZX_BUILTIN_REQUEST_CLOSE:
  case ZX_BUILTIN_CLOSE:
  case ZX_BUILTIN_WINDOW_BOUNDS:
    return frontend_primitive(f, ZX_BOOLEAN);
  case ZX_BUILTIN_MONITOR_BOUNDS:
  case 28: {
    static const char *names[] = {"x", "y", "width", "height", NULL};
    return frontend_union(f, object_fields(f, names, ZX_NUMBER), frontend_undefined(f));
  }
  case ZX_BUILTIN_COUNT:
  case ZX_BUILTIN_VALUE_SERVICE_BINDING: {
    Type *t = frontend_primitive(f, ZX_FUNCTION);
    t->arity = 1;
    t->parameters = source_alloc(&f->arena, sizeof *t->parameters);
    t->parameters[0] =
        frontend_primitive(f, id == ZX_BUILTIN_COUNT ? ZX_STRING : TYPE_UNKNOWN);
    t->result =
        id == ZX_BUILTIN_COUNT
            ? frontend_union(f, frontend_primitive(f, ZX_STRING), frontend_undefined(f))
            : frontend_primitive(f, TYPE_UNKNOWN);
    return t;
  }
  default:
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
}

int frontend_builtin(Node *n) {
  if (!n) {
    return -1;
  }
  if (n->kind == N_NAME) {
    Symbol *s = frontend_resolve(n->symbol);
    if (s && s->builtin == -2 && !strcmp(s->name, "Proxy")) {
      return ZX_BUILTIN_PROXY;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Object")) {
      return ZX_BUILTIN_OBJECT;
    }
    if (s && s->builtin == -2 && collection_id(s->name)) {
      return collection_id(s->name);
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Array")) {
      return ZX_BUILTIN_ARRAY;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Symbol")) {
      return ZX_BUILTIN_SYMBOL;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "BigInt")) {
      return ZX_BUILTIN_BIGINT;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Date")) {
      return ZX_BUILTIN_DATE;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Promise")) {
      return ZX_BUILTIN_PROMISE;
    }
    return s && s->builtin >= 0 ? s->builtin : -1;
  }
  if (n->kind == N_GET && n->a->kind == N_NAME) {
    Symbol *s = frontend_resolve(n->a->symbol);
    if (s && s->builtin == ZX_BUILTIN_REGEXP && !strcmp(n->text, "escape")) {
      return ZX_BUILTIN_REGEXP_ESCAPE;
    }
    if (s && s->builtin == -2 && !strcmp(s->name, "Symbol")) {
      if (symbol_key_name(n->text)) {
        return ZX_BUILTIN_WELL_KNOWN_SYMBOL;
      }
    }
    if (s && !strcmp(n->text, "prototype") &&
        ((s->builtin == -2 &&
          (collection_id(s->name) || view_kind(s->name) || !strcmp(s->name, "Date") ||
           !strcmp(s->name, "Promise") || !strcmp(s->name, "Array") ||
           !strcmp(s->name, "Symbol") || !strcmp(s->name, "BigInt") ||
           !strcmp(s->name, "Object"))) ||
         s->builtin == ZX_BUILTIN_DISPOSABLE_STACK ||
         s->builtin == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK ||
         ZX_ERROR_CONSTRUCTOR(s->builtin) || s->builtin == ZX_BUILTIN_REGEXP ||
         s->builtin == ZX_BUILTIN_NUMBER || s->builtin == ZX_BUILTIN_BOOLEAN ||
         s->builtin == 2 ||
         (s->builtin == FRONTEND_WINDOW_CONSTRUCTOR && !strcmp(s->name, "Function")))) {
      return ZX_BUILTIN_PROTOTYPE;
    }
    if (s && s->builtin == ZX_BUILTIN_ERROR && !strcmp(n->text, "isError")) {
      return ZX_BUILTIN_IS_ERROR;
    }
    if (!s ||
        (s->builtin != -2 && s->builtin != 2 && s->builtin != ZX_BUILTIN_NUMBER &&
         !(s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "Reflect")))) {
      return -1;
    }

    static const struct {
      const char *object, *name;
      int id;
    } methods[] = {
        {"Math", "floor", 5},
        {"Math", "ceil", 6},
        {"Math", "sin", ZX_BUILTIN_SIN},
        {"Math", "cos", ZX_BUILTIN_COS},
        {"Math", "tan", ZX_BUILTIN_TAN},
        {"Math", "asin", ZX_BUILTIN_ASIN},
        {"Math", "acos", ZX_BUILTIN_ACOS},
        {"Math", "atan", ZX_BUILTIN_ATAN},
        {"Math", "atan2", ZX_BUILTIN_ATAN2},
        {"Math", "pow", ZX_BUILTIN_POW},
        {"Math", "exp", ZX_BUILTIN_EXP},
        {"Math", "log", ZX_BUILTIN_LOG},
        {"Math", "log2", ZX_BUILTIN_LOG2},
        {"Math", "log10", ZX_BUILTIN_LOG10},
        {"Math", "round", ZX_BUILTIN_ROUND},
        {"Math", "sign", ZX_BUILTIN_SIGN},
        {"Math", "cbrt", ZX_BUILTIN_CBRT},
        {"Math", "hypot", ZX_BUILTIN_HYPOT},
        {"Math", "acosh", ZX_BUILTIN_ACOSH},
        {"Math", "asinh", ZX_BUILTIN_ASINH},
        {"Math", "atanh", ZX_BUILTIN_ATANH},
        {"Math", "clz32", ZX_BUILTIN_CLZ32},
        {"Math", "cosh", ZX_BUILTIN_COSH},
        {"Math", "expm1", ZX_BUILTIN_EXPM1},
        {"Math", "fround", ZX_BUILTIN_FROUND},
        {"Math", "f16round", ZX_BUILTIN_F16ROUND},
        {"Math", "log1p", ZX_BUILTIN_LOG1P},
        {"Math", "sinh", ZX_BUILTIN_SINH},
        {"Math", "tanh", ZX_BUILTIN_TANH},
        {"Math", "imul", ZX_BUILTIN_IMUL},
        {"Math", "random", ZX_BUILTIN_RANDOM},
        {"Number", "isFinite", ZX_BUILTIN_IS_FINITE},
        {"Number", "isInteger", ZX_BUILTIN_IS_INTEGER},
        {"Number", "isNaN", ZX_BUILTIN_IS_NAN},
        {"Number", "isSafeInteger", ZX_BUILTIN_IS_SAFE_INTEGER},
        {"Number", "parseFloat", ZX_BUILTIN_PARSE_FLOAT},
        {"Number", "parseInt", ZX_BUILTIN_PARSE_INT},
        {"Math", "trunc", 7},
        {"Math", "abs", 8},
        {"Math", "sqrt", 9},
        {"Math", "min", 10},
        {"Math", "max", 11},
        {"JSON", "parse", 15},
        {"JSON", "stringify", 16},
        {"BigInt", "asIntN", ZX_BUILTIN_BIGINT_AS_INT_N},
        {"BigInt", "asUintN", ZX_BUILTIN_BIGINT_AS_UINT_N},
        {"Date", "now", 18},
        {"Map", "groupBy", ZX_BUILTIN_MAP_GROUP_BY},
        {"Array", "fromAsync", ZX_BUILTIN_ARRAY_FROM_ASYNC},
        {"Date", "parse", ZX_BUILTIN_DATE_PARSE},
        {"Date", "UTC", ZX_BUILTIN_DATE_UTC},
        {"Iterator", "from", ZX_BUILTIN_ITERATOR_FROM},
        {"Symbol", "for", ZX_BUILTIN_SYMBOL_FOR},
        {"Symbol", "keyFor", ZX_BUILTIN_SYMBOL_KEY_FOR},
        {"Object", "getOwnPropertySymbols", ZX_BUILTIN_OBJECT_SYMBOLS},
        {"Object", "getPrototypeOf", ZX_BUILTIN_GET_PROTOTYPE_OF},
        {"Promise", "all", ZX_BUILTIN_PROMISE_ALL},
        {"Promise", "allSettled", ZX_BUILTIN_PROMISE_ALL_SETTLED},
        {"Promise", "any", ZX_BUILTIN_PROMISE_ANY},
        {"Promise", "race", ZX_BUILTIN_PROMISE_RACE},
        {"Promise", "try", ZX_BUILTIN_PROMISE_TRY},
        {"Promise", "resolve", ZX_BUILTIN_PROMISE_RESOLVE},
        {"Promise", "reject", ZX_BUILTIN_PROMISE_REJECT},
        {"Promise", "withResolvers", ZX_BUILTIN_PROMISE_WITH_RESOLVERS},
        {"Document", "parseHTMLUnsafe", ZX_BUILTIN_PARSE_HTML_UNSAFE},
        {"document", "querySelector", ZX_BUILTIN_QUERY_SELECTOR},
        {"document", "getElementById", ZX_BUILTIN_ELEMENT_BY_ID},
        {"Array", "isArray", 20},
        {"Array", "from", ZX_BUILTIN_ARRAY_FROM},
        {"Array", "of", ZX_BUILTIN_ARRAY_OF},
        {"Object", "values", ZX_BUILTIN_OBJECT_VALUES},
        {"Object", "getOwnPropertyNames", ZX_BUILTIN_OBJECT_NAMES},
        {"Object", "entries", ZX_BUILTIN_OBJECT_ENTRIES},
        {"Object", "fromEntries", ZX_BUILTIN_OBJECT_FROM_ENTRIES},
        {"Object", "is", ZX_BUILTIN_OBJECT_IS},
        {"Object", "hasOwn", ZX_BUILTIN_OBJECT_HAS_OWN},
        {"Object", "groupBy", ZX_BUILTIN_OBJECT_GROUP_BY},
        {"Object", "assign", ZX_BUILTIN_OBJECT_ASSIGN},
        {"Object", "getOwnPropertyDescriptor", ZX_BUILTIN_OBJECT_DESCRIPTOR},
        {"Object", "getOwnPropertyDescriptors", ZX_BUILTIN_OBJECT_DESCRIPTORS},
        {"Object", "create", ZX_BUILTIN_OBJECT_CREATE},
        {"Object", "defineProperty", ZX_BUILTIN_OBJECT_DEFINE},
        {"Object", "defineProperties", ZX_BUILTIN_OBJECT_DEFINE_MANY},
        {"Object", "freeze", ZX_BUILTIN_OBJECT_FREEZE},
        {"Object", "seal", ZX_BUILTIN_OBJECT_SEAL},
        {"Object", "preventExtensions", ZX_BUILTIN_OBJECT_PREVENT},
        {"Object", "isExtensible", ZX_BUILTIN_OBJECT_EXTENSIBLE},
        {"Object", "isFrozen", ZX_BUILTIN_OBJECT_FROZEN},
        {"Object", "isSealed", ZX_BUILTIN_OBJECT_SEALED},
        {"Object", "setPrototypeOf", ZX_BUILTIN_OBJECT_SET_PROTOTYPE},
        {"Reflect", "get", ZX_BUILTIN_REFLECT_GET},
        {"Reflect", "set", ZX_BUILTIN_REFLECT_SET},
        {"Reflect", "has", ZX_BUILTIN_REFLECT_HAS},
        {"Reflect", "getOwnPropertyDescriptor", ZX_BUILTIN_REFLECT_DESCRIPTOR},
        {"Reflect", "ownKeys", ZX_BUILTIN_REFLECT_KEYS},
        {"Reflect", "defineProperty", ZX_BUILTIN_REFLECT_DEFINE},
        {"Reflect", "deleteProperty", ZX_BUILTIN_REFLECT_DELETE},
        {"Reflect", "getPrototypeOf", ZX_BUILTIN_REFLECT_PROTOTYPE},
        {"Reflect", "setPrototypeOf", ZX_BUILTIN_REFLECT_SET_PROTOTYPE},
        {"Reflect", "isExtensible", ZX_BUILTIN_REFLECT_EXTENSIBLE},
        {"Reflect", "preventExtensions", ZX_BUILTIN_REFLECT_PREVENT},
        {"Reflect", "apply", ZX_BUILTIN_REFLECT_APPLY},
        {"Reflect", "construct", ZX_BUILTIN_REFLECT_CONSTRUCT},
        {"Proxy", "revocable", ZX_BUILTIN_REVOCABLE},
        {"Object", "keys", 21},
        {"String", "fromCodePoint", ZX_BUILTIN_FROM_CODE_POINT},
        {"String", "raw", ZX_BUILTIN_STRING_RAW},
        {"String", "fromCharCode", 22}};

    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
      if (!strcmp(s->name, methods[i].object) && !strcmp(n->text, methods[i].name)) {
        return methods[i].id;
      }
    }
  }
  return -1;
}

int frontend_math_constant(Node *n, double *value) {
  if (n && n->kind == N_GET && !strcmp(n->text, "BYTES_PER_ELEMENT")) {
    Node *owner = n->a;
    if (owner->kind == N_GET && !strcmp(owner->text, "prototype")) {
      owner = owner->a;
    }
    int op;
    int kind = owner->kind == N_NAME ? frontend_view_call(owner, &op) : 0;
    if (kind && !zx_buffer_kind(kind) && kind != ZX_TA_DATA_VIEW) {
      *value = zx_typed_bytes(kind);
      return 1;
    }
  }
  if (!n || n->kind != N_GET || n->a->kind != N_NAME) {
    return 0;
  }
  Symbol *s = frontend_resolve(n->a->symbol);
  if (s && s->builtin == ZX_BUILTIN_NUMBER) {
    static const struct {
      const char *name;
      double value;
    } numbers[] = {
        {"EPSILON", DBL_EPSILON},         {"MAX_SAFE_INTEGER", 9007199254740991.0},
        {"MAX_VALUE", DBL_MAX},           {"MIN_SAFE_INTEGER", -9007199254740991.0},
        {"MIN_VALUE", 0x1p-1074},         {"NaN", NAN},
        {"NEGATIVE_INFINITY", -INFINITY}, {"POSITIVE_INFINITY", INFINITY}};

    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) {
      if (!strcmp(n->text, numbers[i].name)) {
        *value = numbers[i].value;
        return 1;
      }
    }
    return 0;
  }
  if (!s || s->builtin != -2 || strcmp(s->name, "Math")) {
    return 0;
  }

  static const struct {
    const char *name;
    double value;
  } constants[] = {{"PI", 3.141592653589793},       {"E", 2.718281828459045},
                   {"LN2", 0.6931471805599453},     {"LN10", 2.302585092994046},
                   {"LOG2E", 1.4426950408889634},   {"LOG10E", 0.4342944819032518},
                   {"SQRT1_2", 0.7071067811865476}, {"SQRT2", 1.4142135623730951}};

  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    if (!strcmp(n->text, constants[i].name)) {
      *value = constants[i].value;
      return 1;
    }
  }
  return 0;
}

Type *frontend_builtin_function(Frontend *f, Node *n) {
  int id = frontend_builtin(n);
  if (id == 18) { // Date.now can be passed as a zero-argument initializer.
    return library_function(f, frontend_primitive(f, ZX_NUMBER), 0, NULL, NULL, NULL);
  }
  if (id >= ZX_BUILTIN_OBJECT_VALUES && id <= ZX_BUILTIN_OBJECT_ASSIGN) {
    Type *arg = frontend_primitive(f, TYPE_UNKNOWN);
    return library_function(
        f, builtin_result(f, id, NULL, NULL),
        id >= ZX_BUILTIN_OBJECT_IS && id != ZX_BUILTIN_OBJECT_ASSIGN ? 2 : 1, arg, arg,
        NULL);
  }
  if (id == ZX_BUILTIN_IS_ERROR) {
    return library_function(f, frontend_primitive(f, ZX_BOOLEAN), 1,
                            frontend_primitive(f, TYPE_UNKNOWN), NULL, NULL);
  }
  if (id == ZX_BUILTIN_DISPOSABLE_STACK || id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK) {
    Type *fn = library_function(
        f, frontend_disposable(f, id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK, 1), 0, NULL,
        NULL, NULL);
    fn->constructor = 1;
    property(f, fn, "prototype", fn->result, 0);
    return fn;
  }
  if (id == ZX_BUILTIN_WELL_KNOWN_SYMBOL) {
    return symbol_type(f);
  }
  if (id == ZX_BUILTIN_SYMBOL_FOR || id == ZX_BUILTIN_SYMBOL_KEY_FOR ||
      id == ZX_BUILTIN_OBJECT_SYMBOLS) {
    Type *arg =
        id == ZX_BUILTIN_SYMBOL_KEY_FOR
            ? symbol_type(f)
            : frontend_primitive(f, id == ZX_BUILTIN_SYMBOL_FOR ? ZX_STRING : TYPE_ANY);
    return library_function(f, builtin_result(f, id, NULL, NULL), 1, arg, NULL, NULL);
  }
  if (id == ZX_BUILTIN_PROTOTYPE) {
    int ctor = frontend_builtin(n->a);
    if (ctor == ZX_BUILTIN_DISPOSABLE_STACK ||
        ctor == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK) {
      return frontend_disposable(f, ctor == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK, 1);
    }
    if (ctor == ZX_BUILTIN_REGEXP) {
      return frontend_regexp(f);
    }
    if (ctor == ZX_BUILTIN_SYMBOL) {
      return boxed_symbol(f);
    }
    if (ZX_ERROR_CONSTRUCTOR(ctor)) {
      return error_type(f, ctor);
    }
    int kind = view_kind(n->a->text);
    if (kind) {
      return frontend_view_type(f, kind);
    }
    if (!strcmp(n->a->text, "Array")) {
      return array(f, frontend_primitive(f, TYPE_ANY));
    }
    return frontend_primitive(f, ZX_OBJECT);
  }
  int predicate = id >= ZX_BUILTIN_IS_FINITE && id <= ZX_BUILTIN_IS_SAFE_INTEGER;
  int parse = id == ZX_BUILTIN_PARSE_INT || id == ZX_BUILTIN_PARSE_FLOAT;
  if (!ZX_BUILTIN_MATH_UNARY(id) && !ZX_BUILTIN_MATH_BINARY(id) &&
      id != ZX_BUILTIN_RANDOM && !predicate && !parse) {
    return NULL;
  }
  Type *t = frontend_primitive(f, ZX_FUNCTION);
  t->result = frontend_primitive(f, predicate ? ZX_BOOLEAN : ZX_NUMBER);
  if (id == ZX_BUILTIN_RANDOM) {
    return t;
  }
  t->required = ZX_BUILTIN_MATH_BINARY(id) ? 2 : 1;
  t->arity = id == ZX_BUILTIN_PARSE_INT ? 2 : t->required;
  t->parameters = source_alloc(&f->arena, (size_t)t->arity * sizeof *t->parameters);
  t->parameters[0] = frontend_primitive(f, predicate ? TYPE_UNKNOWN
                                           : parse   ? ZX_STRING
                                                     : ZX_NUMBER);
  if (t->arity == 2) {
    t->parameters[1] = id == ZX_BUILTIN_PARSE_INT
                           ? frontend_union(f, t->result, frontend_undefined(f))
                           : t->result;
  }
  return t;
}

/* Both inference and contextual checking use the same signatures. A callback
 * result is inferred only after its parameters have received their types. */
const ArrayMethod *frontend_array_method(const char *name) {
  static const ArrayMethod methods[] = {
      {"keys", 0, 0, ARRAY_INDICES, ARRAY_ITERATOR, 0},
      {"values", 0, 0, ARRAY_INDICES, ARRAY_ITERATOR, 0},
      {"entries", 0, 0, ARRAY_INDICES, ARRAY_ITERATOR, 0},
      {"at", 1, 1, ARRAY_INDICES, ARRAY_OPTIONAL, 0},
      {"slice", 0, 2, ARRAY_INDICES, ARRAY_COPY, 0},
      {"includes", 1, 2, ARRAY_SEARCH, ZX_BOOLEAN, 0},
      {"indexOf", 1, 2, ARRAY_SEARCH, ZX_NUMBER, 0},
      {"lastIndexOf", 1, 2, ARRAY_SEARCH, ZX_NUMBER, 0},
      {"find", 1, 1, ARRAY_VISITOR, ARRAY_OPTIONAL, 0},
      {"findLast", 1, 1, ARRAY_VISITOR, ARRAY_OPTIONAL, 0},
      {"findIndex", 1, 1, ARRAY_VISITOR, ZX_NUMBER, 0},
      {"findLastIndex", 1, 1, ARRAY_VISITOR, ZX_NUMBER, 0},
      {"every", 1, 1, ARRAY_VISITOR, ZX_BOOLEAN, 0},
      {"some", 1, 1, ARRAY_VISITOR, ZX_BOOLEAN, 0},
      {"filter", 1, 1, ARRAY_VISITOR, ARRAY_COPY, 0},
      {"forEach", 1, 1, ARRAY_VISITOR, ZX_VOID, 0},
      {"map", 1, 1, ARRAY_VISITOR, ARRAY_MAPPED, 0},
      {"flatMap", 1, 1, ARRAY_VISITOR, ARRAY_FLAT_MAPPED, 0},
      {"reduce", 1, 2, ARRAY_REDUCER, ARRAY_ACCUMULATOR, 0},
      {"reduceRight", 1, 2, ARRAY_REDUCER, ARRAY_ACCUMULATOR, 0},
      {"flat", 0, 1, ARRAY_INDICES, ARRAY_FLAT, 0},
      {"concat", 0, SIZE_MAX, ARRAY_CONCAT, ARRAY_COPY, 0},
      {"with", 2, 2, ARRAY_REPLACE, ARRAY_COPY, 0},
      {"toReversed", 0, 0, ARRAY_INDICES, ARRAY_COPY, 0},
      {"toSorted", 0, 1, ARRAY_COMPARATOR, ARRAY_COPY, 0},
      {"toSpliced", 1, SIZE_MAX, ARRAY_SPLICE, ARRAY_COPY, 0},
      {"pop", 0, 0, ARRAY_INDICES, ARRAY_OPTIONAL, 1},
      {"shift", 0, 0, ARRAY_INDICES, ARRAY_OPTIONAL, 1},
      {"push", 0, SIZE_MAX, ARRAY_ITEMS, ZX_NUMBER, 1},
      {"unshift", 0, SIZE_MAX, ARRAY_ITEMS, ZX_NUMBER, 1},
      {"splice", 1, SIZE_MAX, ARRAY_SPLICE, ARRAY_COPY, 1},
      {"reverse", 0, 0, ARRAY_INDICES, ARRAY_SELF, 1},
      {"sort", 0, 1, ARRAY_COMPARATOR, ARRAY_SELF, 1},
      {"fill", 1, 3, ARRAY_SEARCH, ARRAY_SELF, 1},
      {"copyWithin", 2, 3, ARRAY_INDICES, ARRAY_SELF, 1}};
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    if (!strcmp(name, methods[i].name)) {
      return &methods[i];
    }
  }
  return NULL;
}

const ZxStringMethod *frontend_string_method(const char *name) {
  for (size_t i = 0; i < sizeof zx_string_api / sizeof *zx_string_api; i++) {
    if (!strcmp(zx_string_api[i].name, name)) {
      return &zx_string_api[i];
    }
  }
  return NULL;
}

Type *frontend_string_result(Frontend *f, const ZxStringMethod *method) {
  if (method->result == ZX_MATCH_RESULT) {
    return frontend_union(f, regexp_array(f, "RegExpMatchArray"),
                          frontend_primitive(f, ZX_NULL));
  }
  if (method->result == ZX_MATCH_ITERATOR) {
    return frontend_iterator(f, regexp_array(f, "RegExpExecArray"));
  }
  Type *result = frontend_primitive(f, method->result);
  if (method->result == ZX_ARRAY) {
    result->element = frontend_primitive(f, ZX_STRING);
  }
  return method->optional ? frontend_union(f, result, frontend_undefined(f)) : result;
}

Type *frontend_array_result(Frontend *f, const ArrayMethod *method, Type *receiver,
                            Type *mapped, Type *accumulator, Node *args) {
  Type *item = frontend_element(f, receiver);
  if (receiver->numeric_view &&
      (method->result == ARRAY_COPY || method->result == ARRAY_MAPPED)) {
    return receiver;
  }
  switch (method->result) {
  case ARRAY_ITERATOR: {
    Type *index = frontend_primitive(f, ZX_NUMBER);
    if (!strcmp(method->name, "keys")) {
      item = index;
    } else if (!strcmp(method->name, "entries")) {
      Type *pair = array(f, frontend_union(f, index, item));
      property(f, pair, "0", index, 0);
      property(f, pair, "1", item, 0);
      item = pair;
    }
    return frontend_iterator(f, item);
  }
  case ARRAY_COPY:
    if (!strcmp(method->name, "filter") && args && args->type) {
      Type *callback = args->type;
      if (callback->predicate && !callback->assertion &&
          !callback->predicate_parameter) {
        if (!check_assignable(callback->predicate, item, 0)) {
          source_error(args->source, args->start,
                       "TS2677: predicate must narrow the element type");
        }
        item = callback->predicate;
      }
    }
    return array(f, item);
  case ARRAY_SELF:
    return receiver;
  case ARRAY_OPTIONAL:
    return frontend_union(f, item, frontend_undefined(f));
  case ARRAY_MAPPED:
    return array(f, mapped);
  case ARRAY_ACCUMULATOR:
    return accumulator;
  case ARRAY_FLAT_MAPPED: {
    Type *element = frontend_element(f, mapped);
    return array(f, element ? element : mapped);
  }
  case ARRAY_FLAT: {
    double depth = args && args->kind == N_NUMBER ? args->number : 1;
    while (depth >= 1) {
      Type *element = frontend_element(f, item);
      if (!element || element == item) {
        break;
      }
      item = element;
      depth--;
    }
    return array(f, item);
  }
  default:
    return frontend_primitive(f, method->result);
  }
}

static Type *infer_part(Frontend *f, Scope *scope, Node *n);

// Generic callbacks can be inferred before checking their bodies. Model an
// optional chain the same way in both passes, adding undefined only once at
// the boundary so subsequent links retain the receiver's actual type.
Type *frontend_infer(Frontend *f, Scope *scope, Node *n) {
  if (n && n->type) {
    return n->type;
  }
  Type *t = infer_part(f, scope, n);
  if (n && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL) &&
      check_optional_descent(n)) {
    t = n->type = check_union(f, t, frontend_undefined(f));
  }
  return t;
}

static Type *infer_receiver(Frontend *f, Scope *scope, Node *link) {
  Type *t = infer_part(f, scope, link->a);
  if (link->flags & F_OPTIONAL) {
    t = check_without(f, check_without(f, t, ZX_NULL), ZX_VOID);
  }
  return t ? t : frontend_primitive(f, TYPE_NEVER);
}

static Type *infer_part(Frontend *f, Scope *scope, Node *n) {
  if (!n) {
    return frontend_primitive(f, ZX_VOID);
  }
  if (n->type) {
    return n->type;
  }
  scope = n->scope ? n->scope : scope;
  Type *t = NULL;
  switch (n->kind) {
  case N_YIELD:
    /* A computed class name retains its original expression for inference
     * even after the generator has lowered the value to a resume slot. */
    t = frontend_primitive(f, TYPE_ANY);
    break;
  case N_EMPTY:
    if (n->flags & F_SPREAD) {
      t = frontend_iteration_element(f, frontend_infer(f, scope, n->a));
      if (t && t->kind == TYPE_LITERAL) {
        t = t->element;
      }
    }
    if (!t) {
      t = frontend_primitive(f, TYPE_UNKNOWN);
    }
    break;
  case N_REGEXP:
    t = frontend_regexp(f);
    break;
  case N_BIGINT:
    t = frontend_bigint(f);
    break;
  case N_NUMBER:
    t = frontend_primitive(f, ZX_NUMBER);
    break;
  case N_STRING:
    t = frontend_primitive(f, ZX_STRING);
    break;
  case N_BOOL:
    t = frontend_primitive(f, ZX_BOOLEAN);
    break;
  case N_NULL:
    t = frontend_primitive(f, ZX_NULL);
    break;
  case N_UNDEFINED:
    t = frontend_undefined(f);
    break;
  case N_NAME: {
    Symbol *s =
        frontend_resolve(n->symbol ? n->symbol : frontend_find(scope, n->text, 0));
    n->symbol = s;
    /* A lexical iteration target shadows outer bindings before the iterable
     * is evaluated. Report both the inference cycle and the actual read. */
    if (s && s->checking && s->scope && s->scope->owner && f->checking &&
        !frontend_javascript_source(n->source)) {
      Node *loop = s->scope->owner;
      Scope *use = scope;
      while (use && use != s->scope &&
             (!use->owner || use->owner->kind != N_FUNCTION)) {
        use = use->parent;
      }
      if (use == s->scope && (loop->kind == N_FOR_IN || loop->kind == N_FOR_OF) &&
          loop->a->items == s->declaration && !(loop->a->flags & F_VAR)) {
        Node *binding = pattern_binding(s->declaration->a, s->name);
        source_diagnostic(
            s->declaration->source, binding ? binding->start : s->declaration->start,
            "TS7022: %s is referenced in its own initializer and needs a type",
            s->name);
        source_diagnostic(
            n->source, n->start,
            "TS2448: Block-scoped variable '%s' used before its declaration.", s->name);
        return n->type = frontend_primitive(f, TYPE_ANY);
      }
    }
    if (!s) {
      if ((n->flags & F_INVALID_SUPER) && !strcmp(n->text, "super")) {
        return n->type = n->annotation ? frontend_type(f, scope, n->annotation)
                                       : frontend_primitive(f, TYPE_ANY);
      }
      /* Inference also runs during lowering, after the diagnostic barrier.
       * An unresolved binding at that point must remain fatal. */
      void (*report)(Source *, size_t, const char *, ...) =
          f->checking ? source_diagnostic : source_error;
      int receiver = missing_receiver(scope, n->text);
      Symbol *type_name = frontend_find(scope, n->text, 1);
      if (n->flags & F_SHORTHAND) {
        report(n->source, n->start,
               "TS18004: No value exists in scope for the shorthand property '%s'. "
               "Either declare one or provide an initializer.",
               n->text);
      } else if (receiver == 2663) {
        report(n->source, n->start,
               "TS2663: Cannot find name '%s'. Did you mean 'this.%s'?", n->text,
               n->text);
      } else if (receiver == 2662) {
        report(n->source, n->start,
               "TS2662: Cannot find name '%s'. Did you mean the static member '%s'?",
               n->text, n->text);
      } else if (!strcmp(n->text, "console") || !strcmp(n->text, "document")) {
        report(n->source, n->start,
               "TS2584: cannot find name '%s' in the selected libraries", n->text);
      } else if (!strcmp(n->text, "module") || !strcmp(n->text, "require") ||
                 !strcmp(n->text, "process") || !strcmp(n->text, "Buffer") ||
                 !strcmp(n->text, "__dirname") || !strcmp(n->text, "__filename")) {
        report(n->source, n->start,
               "TS2591: Cannot find name '%s'. Install the Node.js type definitions.",
               n->text);
      } else if (!strcmp(n->text, "$") || !strcmp(n->text, "jQuery")) {
        report(n->source, n->start,
               "TS2592: Cannot find name '%s'. Install the jQuery type definitions.",
               n->text);
      } else if (!strcmp(n->text, "this")) {
        /* Return inference precedes contextual typing of a function. Leave
         * the unbound receiver diagnostic to the subsequent body check. */
        if (!(n->flags & F_NAMESPACE) && !f->inferring_returns) {
          report(n->source, n->start,
                 "TS2683: this implicitly has type any without an annotation");
        }
      } else if (frontend_find(scope, n->text, SYMBOL_NAMESPACE)) {
        report(n->source, n->start, "TS2708: Cannot use namespace '%s' as a value.",
               n->text);
      } else if (n->declaring_class && type_name && type_name->declaration &&
                 type_name->declaration->kind == N_INTERFACE) {
        report(n->source, n->start,
               "TS2689: Cannot extend an interface '%s'. Did you mean 'implements'?",
               n->text);
      } else if (type_name) {
        report(n->source, n->start,
               "TS2693: '%s' only refers to a type, but is being used as a value here.",
               n->text);
      } else {
        const char *suggestion = frontend_suggest_binding(scope, n->text);
        if (suggestion) {
          report(n->source, n->start,
                 "TS2552: Cannot find name '%s'. Did you mean '%s'?", n->text,
                 suggestion);
        } else {
          report(n->source, n->start, "TS2304: unknown binding %s", n->text);
        }
      }
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    /* A captured superclass needs the construct signature of a builtin,
     * including the boxed instance returned by new String/Number/Boolean. */
    int builtin = n->declaring_class ? frontend_builtin(n) : -1;
    if (builtin == 2 || builtin == ZX_BUILTIN_NUMBER || builtin == ZX_BUILTIN_BOOLEAN ||
        builtin == ZX_BUILTIN_ARRAY || builtin == ZX_BUILTIN_DATE ||
        builtin == ZX_BUILTIN_REGEXP) {
      Node construct = {.kind = N_CALL,
                        .source = n->source,
                        .start = n->start,
                        .flags = F_CONSTRUCT,
                        .a = n};
      Type *instance = frontend_infer(f, scope, &construct);
      Type *argument = frontend_primitive(f, TYPE_UNKNOWN), *flags = NULL;
      if (builtin == ZX_BUILTIN_REGEXP) {
        flags = frontend_primitive(f, ZX_STRING);
        argument = frontend_union(f, instance, flags);
      }
      t = library_function(f, instance, 0, argument, flags, NULL);
      t->constructor = 1;
      t->implicit_receiver = 0;
      t->rest = builtin == ZX_BUILTIN_ARRAY || builtin == ZX_BUILTIN_DATE;
    } else if (s->builtin >= 0) {
      t = frontend_primitive(f, ZX_FUNCTION);
      t->result = builtin_result(f, s->builtin, NULL, scope);
    } else if (s->builtin == -2 && !strcmp(s->name, "Symbol") &&
               frontend_find(scope, "SymbolConstructor", 1)) {
      t = frontend_symbol_type(f, frontend_find(scope, "SymbolConstructor", 1));
    } else if (s->builtin == -2 && !strcmp(s->name, "document")) {
      if (!s->type) {
        s->type = document_type(f);
      }
      t = s->type;
    } else if (s->builtin == -2 && !strcmp(s->name, "Atomics")) {
      if (!s->type) {
        s->type = atomics_namespace(f);
      }
      t = s->type;
    } else if (s->builtin == -2 && !strcmp(s->name, "Intl")) {
      if (!s->type) {
        s->type = intl_namespace(f);
      }
      t = s->type;
    } else if (s->builtin == -2 && !strcmp(s->name, "Object")) {
      t = library_function(f, frontend_primitive(f, ZX_OBJECT), 0,
                           frontend_primitive(f, TYPE_UNKNOWN), NULL, NULL);
    } else if (s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "globalThis")) {
      t = frontend_primitive(f, ZX_OBJECT);
      t->library_name = "globalThis";
      t->name = "typeof globalThis";
      Scope *global = scope;
      while (global->parent && global->parent != f->builtins) {
        global = global->parent;
      }
      t->scope = global->external_module ? f->builtins : global;
    } else if (s->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(s->name, "Temporal")) {
      if (!s->type) {
        s->type = temporal_namespace(f);
      }
      t = s->type;
    } else if (s->builtin == FRONTEND_WINDOW_MEMBER ||
               s->builtin == FRONTEND_WINDOW_CONSTRUCTOR) {
      t = frontend_primitive(f, TYPE_ANY);
      t->name = "WebIDL";
      if (s->builtin == FRONTEND_WINDOW_CONSTRUCTOR) {
        Type *fn = frontend_primitive(f, ZX_FUNCTION);
        fn->constructor = fn->arity = fn->rest = 1;
        fn->parameters = source_alloc(&f->arena, sizeof *fn->parameters);
        fn->parameters[0] = fn->result = t;
        if (!strcmp(s->name, "URL")) {
          property(f, fn, "createObjectURL", t, 0);
          property(f, fn, "revokeObjectURL", t, 0);
        } else if (!strcmp(s->name, "EventSource") || !strcmp(s->name, "WebSocket")) {
          Type *number = frontend_primitive(f, ZX_NUMBER);
          property(f, fn, "CONNECTING", number, 0);
          property(f, fn, "OPEN", number, 0);
          if (!strcmp(s->name, "WebSocket")) {
            property(f, fn, "CLOSING", number, 0);
          }
          property(f, fn, "CLOSED", number, 0);
        }
        t = fn;
      }
    } else {
      t = frontend_symbol_type(f, s);
    }
    break;
  }
  case N_NON_NULL:
    t = check_without(f, check_without(f, frontend_infer(f, scope, n->a), ZX_NULL),
                      ZX_VOID);
    if (!t) {
      t = frontend_primitive(f, TYPE_NEVER);
    }
    break;
  case N_CAST:
    /* A delegated iterator shares its frame slot with the input iterable. */
    if (n->flags & F_GENERATOR) {
      return n->type = frontend_primitive(f, TYPE_ANY);
    }
    t = frontend_type(f, scope, n->annotation);
    if (t->kind == TYPE_UNKNOWN && !t->syntax) {
      t = frontend_infer(f, scope, n->a);
      if (n->annotation->text && !strcmp(n->annotation->text, "const") &&
          (n->a->kind == N_STRING || n->a->kind == N_NUMBER || n->a->kind == N_BOOL)) {
        t = frontend_literal(f, n->a, frontend_kind(t));
      }
    }
    break;
  case N_FUNCTION:
    return function_type(f, n);
  case N_ARRAY: {
    if (n->b) {
      return n->type = frontend_template_strings(f);
    }
    Type *element = n->items ? frontend_infer(f, scope, n->items)
                             : frontend_primitive(f, TYPE_UNKNOWN);
    for (Node *item = n->items ? n->items->next : NULL; item; item = item->next) {
      if (frontend_kind(element) != frontend_kind(frontend_infer(f, scope, item))) {
        element = frontend_union(f, element, frontend_infer(f, scope, item));
      }
    }
    t = array(f, element);
    break;
  }
  case N_OBJECT:
    t = frontend_primitive(f, ZX_OBJECT);
    n->type = t;
    for (Node *p = n->items; p; p = p->next) {
      Type *value = frontend_infer(f, scope, p->a);
      if ((p->flags & F_SPREAD) && p == n->items && !p->next && value->syntax &&
          value->syntax->kind == N_TYPE_PARAMETER) {
        t = value;
        break;
      }
      if (p->flags & F_SPREAD) {
        Type *present = check_without(f, check_without(f, value, ZX_NULL), ZX_VOID);
        if (!present || present->kind == TYPE_UNION ||
            frontend_kind(present) != ZX_OBJECT) {
          t = frontend_primitive(f, TYPE_ANY);
          break;
        }
        for (Symbol *member = present->properties; member; member = member->next) {
          Type *copy = frontend_spread_member(f, present, member);
          if (copy) {
            own_property(f, t, member->name, copy, member->optional);
          }
        }
        continue;
      }
      if (p->b && p->b->kind != N_STRING) {
        Type *key = frontend_infer(f, scope, p->b);
        const char *name = frontend_symbol_key(f, p->b);
        if (name) {
          property(f, t, name, value, 0)->declaration = p;
        }
        int protocol = frontend_disposal_key(p->b);
        if (protocol >= 0) {
          t->disposal[protocol] = value;
        }
        if (name) {
          continue;
        }
        Type **slot = key->kind == TYPE_SYMBOL ? &t->symbol_index : &t->element;
        *slot = *slot ? frontend_union(f, *slot, value) : value;
      } else {
        own_property(f, t, p->text, value, 0);
      }
    }
    break;
  case N_GET: {
    double constant;
    if (frontend_math_constant(n, &constant)) {
      t = frontend_primitive(f, ZX_NUMBER);
      break;
    }
    t = frontend_builtin_function(f, n);
    if (!t) {
      Type *receiver = infer_receiver(f, scope, n);
      t = frontend_primitive_member(f, scope, receiver, n->text);
      if (!t) {
        t = get_property(f, receiver, n->text);
      }
    }
    break;
  }
  case N_INDEX: {
    Type *object = infer_receiver(f, scope, n);
    if (n->b->kind == N_STRING) {
      t = frontend_primitive_member(f, scope, object, n->b->text);
      if (!t) {
        t = get_property(f, object, n->b->text);
      }
    } else if (object->kind == ZX_STRING) {
      t = frontend_primitive(f, ZX_STRING);
    } else if (frontend_kind(object) == ZX_ARRAY) {
      t = frontend_tuple_member(f, object, n->b);
    } else {
      const char *name = frontend_symbol_key(f, n->b);
      Type *index = frontend_symbol_member(f, object, name);
      if (!index) {
        index = check_index(f, object, frontend_infer(f, scope, n->b));
      }
      t = index ? index : frontend_primitive(f, TYPE_UNKNOWN);
    }
    break;
  }
  case N_CALL: {
    int op;
    int view = frontend_view_call(n->a, &op);
    if (view) {
      t = op == ZX_TA_IS_VIEW ? frontend_primitive(f, ZX_BOOLEAN)
                              : frontend_backed_view(
                                    f, view,
                                    op == ZX_TA_NEW && n->items && !zx_buffer_kind(view)
                                        ? frontend_infer(f, scope, n->items)
                                        : NULL);
      break;
    }
    int id = frontend_builtin(n->a);
    if (id >= 0) {
      t = builtin_result(f, id, n->items, scope);
      if ((n->flags & F_CONSTRUCT) &&
          (id == ZX_BUILTIN_BOOLEAN || id == ZX_BUILTIN_NUMBER || id == 2)) {
        Type *box = frontend_primitive(f, ZX_OBJECT);
        box->name = id == ZX_BUILTIN_BOOLEAN  ? "Boolean"
                    : id == ZX_BUILTIN_NUMBER ? "Number"
                                              : "String";
        Type *unbox = library_function(f, t, 0, NULL, NULL, NULL);
        Type *text = frontend_primitive(f, ZX_STRING);
        property(f, box, "valueOf", unbox, 0);
        if (id == ZX_BUILTIN_NUMBER) {
          /* Shared Number prototype methods require the original wrapper. */
          Type *digits = frontend_union(f, t, frontend_undefined(f));
          Type *format = library_function(f, text, 0, digits, NULL, NULL);
          unbox->receiver = format->receiver = box;
          property(f, box, "toString", format, 0);
          property(f, box, "toFixed", format, 0);
          property(f, box, "toPrecision", format, 0);
          property(f, box, "toExponential", format, 0);
        } else {
          property(f, box, "toString", library_function(f, text, 0, NULL, NULL, NULL),
                   0);
        }
        if (id == 2) {
          property(f, box, "length", frontend_primitive(f, ZX_NUMBER), 0);
        }
        t = box;
      }
      if (id == ZX_BUILTIN_DATE && !(n->flags & F_CONSTRUCT)) {
        t = frontend_primitive(f, ZX_STRING);
      }
      if (n->a->annotation) {
        Type *argument = frontend_type(f, scope, n->a->annotation);
        if (id >= ZX_BUILTIN_PROMISE && id <= ZX_BUILTIN_PROMISE_REJECT) {
          t = frontend_promise(f, argument);
        }
        if (id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
          t = frontend_resolvers(f, argument);
        }
        if (id == 1) {
          t = core_type(f, "Signal", argument);
        }
        if (id == 12) {
          t = argument;
        }
      }
      break;
    }
    if (n->a->kind == N_INDEX && n->a->b->kind == N_STRING) {
      const ZxStringMethod *signature = frontend_string_method(n->a->b->text);
      if (signature && frontend_kind(infer_receiver(f, scope, n->a)) == ZX_STRING) {
        t = frontend_string_result(f, signature);
        break;
      }
    }
    if (n->a->kind == N_GET) {
      Type *receiver = infer_receiver(f, scope, n->a);
      const char *method = n->a->text;
      if (frontend_stack_type(receiver) >= 0 && n->items &&
          (!strcmp(method, "use") || !strcmp(method, "adopt"))) {
        t = frontend_infer(f, scope, n->items);
        break;
      }
      Type *atomic = frontend_atomic_overload(f, scope, n, receiver);
      if (atomic) {
        t = atomic->result;
        break;
      }
      if ((frontend_kind(receiver) == ZX_ARRAY ||
           frontend_kind(receiver) == ZX_NUMBER) &&
          !strcmp(method, "toLocaleString")) {
        t = frontend_primitive(f, ZX_STRING);
        break;
      }
      if (frontend_kind(receiver) == ZX_ARRAY &&
          !frontend_declared_method(f, scope, receiver, method)) {
        const ArrayMethod *signature = frontend_array_method(method);
        Type *codec = receiver->numeric_view == ZX_TA_U8
                          ? frontend_byte_codec(f, n, method)
                          : NULL;
        if (codec) {
          t = codec->result;
        } else if (receiver->numeric_view &&
                   (!strcmp(method, "subarray") || !strcmp(method, "valueOf"))) {
          t = receiver;
        } else if (receiver->numeric_view && !strcmp(method, "set")) {
          t = frontend_primitive(f, ZX_VOID);
        } else if (!strcmp(method, "join") || !strcmp(method, "toString")) {
          t = frontend_primitive(f, ZX_STRING);
        } else if (signature) {
          Type *mapped = NULL, *accumulator = frontend_element(f, receiver);
          if (signature->result == ARRAY_MAPPED && n->a->annotation &&
              !receiver->numeric_view) {
            mapped = frontend_type(f, scope, n->a->annotation);
          } else if (signature->result == ARRAY_MAPPED ||
                     signature->result == ARRAY_FLAT_MAPPED ||
                     (!strcmp(method, "filter") && n->items)) {
            if (n->items && n->items->kind == N_FUNCTION && n->items->items) {
              n->items->items->type = accumulator;
              Symbol *s = n->items->items->a->symbol;
              if (s) {
                s->type = accumulator;
              }
            }
            mapped = frontend_infer(f, scope, n->items)->result;
          } else if (signature->result == ARRAY_ACCUMULATOR && n->items &&
                     n->items->next) {
            accumulator = n->a->annotation ? frontend_type(f, scope, n->a->annotation)
                                           : frontend_infer(f, scope, n->items->next);
          }
          t = frontend_array_result(f, signature, receiver, mapped, accumulator,
                                    n->items);
        } else {
          source_error(n->source, n->start, "unsupported array method %s", method);
        }
        break;
      }
      if (frontend_kind(receiver) == ZX_STRING) {
        const ZxStringMethod *signature = frontend_string_method(method);
        if (signature) {
          t = frontend_string_result(f, signature);
          break;
        }
      }
    }
    /* Only a call links return inference across functions. Returning a
     * callback that later calls its enclosing function is not a cycle. */
    ReturnInference *frame = f->inferring_returns;
    Node *saved = frame ? frame->callee : NULL;
    if (frame) {
      frame->callee = return_callee(n->a);
    }
    Type *callee = infer_receiver(f, scope, n);
    if (frame) {
      frame->callee = saved;
    }
    Type *fn = frontend_instantiate_call(f, scope, n, callee, NULL);
    if (fn->constructor && !fn->result && fn->syntax && fn->syntax->annotation) {
      /* While resolving a field such as child = new Tree(), the constructor
       * is known but its result is still being populated. Reuse the class
       * object already cached by frontend_type, so later members are visible. */
      t = frontend_type(f, fn->syntax->scope, fn->syntax->annotation);
    } else {
      t = fn->kind == ZX_FUNCTION ? fn->result
          : fn->kind == TYPE_ANY  ? fn
                                  : frontend_primitive(f, TYPE_UNKNOWN);
    }
    break;
  }
  case N_BINARY: {
    Type *a = frontend_infer(f, scope, n->a), *b = frontend_infer(f, scope, n->b);
    const char *op = n->text;
    if (!strcmp(op, "in") || !strcmp(op, "instanceof") || !strcmp(op, "==") ||
        !strcmp(op, "!=") || !strcmp(op, "===") || !strcmp(op, "!==") ||
        !strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") ||
        !strcmp(op, ">=")) {
      t = frontend_primitive(f, ZX_BOOLEAN);
    } else if (!strncmp(op, "&&", 2) || !strncmp(op, "||", 2) ||
               !strncmp(op, "??", 2)) {
      t = frontend_logical(f, a, b, n);
    } else if (!strcmp(op, "=") || !strcmp(op, ",")) {
      t = b;
    } else if ((!strcmp(op, "+") || !strcmp(op, "+=")) &&
               (frontend_kind(a) == ZX_STRING || frontend_kind(b) == ZX_STRING)) {
      t = frontend_primitive(f, ZX_STRING);
    } else {
      t = a->kind == TYPE_BIGINT && b->kind == TYPE_BIGINT
              ? a
              : frontend_primitive(f, ZX_NUMBER);
    }
    break;
  }
  case N_UNARY:
  case N_POSTFIX:
    if (!strcmp(n->text, "delete")) {
      t = frontend_primitive(f, ZX_BOOLEAN);
      break;
    }
    if (!strcmp(n->text, "void")) {
      t = frontend_undefined(f);
      break;
    }
    if (strcmp(n->text, "!") && strcmp(n->text, "typeof") &&
        frontend_infer(f, scope, n->a)->kind == TYPE_BIGINT) {
      t = frontend_bigint(f);
      break;
    }
    t = frontend_primitive(f, !strcmp(n->text, "!")        ? ZX_BOOLEAN
                              : !strcmp(n->text, "typeof") ? ZX_STRING
                                                           : ZX_NUMBER);
    break;
  case N_AWAIT:
    t = frontend_awaited(f, frontend_infer(f, scope, n->a));
    break;
  case N_CONDITIONAL: {
    Type *yes = frontend_infer(f, scope, n->b), *no = frontend_infer(f, scope, n->c);
    // A bare [] contributes no elements to inference from the other array
    // branch. Preserve both branches for ordinary conditional unions.
    if (n->b->kind == N_ARRAY && !n->b->items && no->kind == ZX_ARRAY) {
      t = no;
    } else if (n->c->kind == N_ARRAY && !n->c->items && yes->kind == ZX_ARRAY) {
      t = yes;
    } else {
      t = frontend_union(f, yes, no);
    }
    break;
  }
  case N_JSX:
    t = frontend_primitive(f, TYPE_ELEMENT);
    break;
  default:
    t = frontend_primitive(f, TYPE_UNKNOWN);
    break;
  }
  return n->type = t;
}
