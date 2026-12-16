/* Lower a class to an allocation function. Install methods before evaluating
 * fields, even when a field refers to a method declared later in the source. */
#include "parse_private.h"

static Node *class_node(Node *at, int kind, const char *text) {
  Node *n = source_node(at->source, kind, at->start);
  n->text = text;
  return n;
}

static Node *class_binding(Node *name, Node *value) {
  Node *vars = class_node(name, N_VARIABLES, NULL);
  vars->flags = F_CONST;
  vars->items = class_node(name, N_BIND, NULL);
  vars->items->a = name;
  vars->items->b = value;
  return vars;
}

/* Evaluate a computed name once while defining the class. All instances
 * close over that key, even when the key expression has side effects. */
static Node *class_key(Node *member) {
  char *name = source_alloc(member->source->arena, 48);
  snprintf(name, 48, "[[ClassKey%zu]]", member->start);
  return class_node(member, N_NAME, name);
}

/* A class expression has a synthetic function scope. Its computed names
 * still suspend in the enclosing generator, so pass them as arguments. */
typedef struct {
  Node *params, *last_param, *args, *last_arg;
} ClassInputs;

static Node *class_key_binding(Node *member, ClassInputs *inputs) {
  Node *value = member->d;
  if (frontend_javascript_source(member->source)) {
    /* Convert once, even for a field on a class that is never instantiated. */
    value = class_node(member, N_UNARY, "[[ToPropertyKey]]");
    value->a = member->d;
  }
  if (!inputs) {
    return class_binding(class_key(member), value);
  }
  Node *param = class_node(member, N_PARAM, NULL);
  param->a = class_key(member);
  param->annotation = class_node(member, N_TYPE_NAME, "any");
  parse_append(&inputs->params, &inputs->last_param, param);
  parse_append(&inputs->args, &inputs->last_arg, value);
  return NULL;
}

/* A suspended key must not postpone evaluation of the superclass. Pass the
 * constructor and its validated prototype together as the first argument. */
static Node *heritage_part(Node *base, int index) {
  Node *part = class_node(base, N_INDEX, NULL);
  part->a = class_node(base, N_NAME, "[[Heritage]]");
  part->b = class_node(base, N_NUMBER, NULL);
  part->b->number = index;
  return part;
}

static Node *class_initializer(Node *member, Node *value) {
  Node *statement = class_node(member, N_EXPR, NULL);
  Node *assign = statement->a = class_node(member, N_BINARY, "=");
  if (member->flags & F_METHOD_NAME) {
    assign->flags |= F_METHOD_INSTALL;
  } else if (!member->d && !(member->flags & F_OPTIONAL)) {
    /* A field initializer belongs to this declaration even if another field
     * or accessor is subsequently declared under the same name. */
    assign->annotation = member->annotation;
  }
  assign->a = class_node(member, member->d ? N_INDEX : N_GET, member->text);
  if (member->d) {
    assign->a->b = class_key(member);
  }
  assign->a->a = class_node(member, N_NAME, "this");
  assign->b = value;
  return statement;
}

/* The host supplies the arguments of HTML lifecycle callbacks. Preserve
 * explicit annotations and contextually type only standard parameters. */
static void element_parameters(Node *member, Node *parameter) {
  for (int i = 0; parameter; i++, parameter = parameter->next) {
    if (parameter->annotation || parameter->b) {
      continue;
    }
    if (!strcmp(member->text, "attributeChangedCallback") && i < 4) {
      Node *type = class_node(parameter, N_TYPE_NAME, "string");
      if (i) {
        Node *nullable = class_node(parameter, N_TYPE_UNION, NULL);
        nullable->a = type;
        nullable->b = class_node(parameter, N_TYPE_NAME, "null");
        type = nullable;
      }
      parameter->annotation = type;
    } else if (!strcmp(member->text, "formDisabledCallback") && !i) {
      parameter->annotation = class_node(parameter, N_TYPE_NAME, "boolean");
    } else if ((!strcmp(member->text, "formAssociatedCallback") && !i) ||
               (!strcmp(member->text, "adoptedCallback") && i < 2) ||
               (!strcmp(member->text, "formStateRestoreCallback") && i < 2)) {
      parameter->annotation = class_node(parameter, N_TYPE_NAME, "any");
    }
  }
}

/* Define a single descriptor for a getter/setter pair. The closures use the
 * same instance binding as ordinary methods and field initializers. */
static Node *accessor_definition(Node *member) {
  Node *expr = class_node(member, N_EXPR, NULL);
  Node *call = expr->a = class_node(member, N_CALL, NULL);
  call->a = class_node(member, N_GET, "defineProperty");
  call->a->a = class_node(member, N_NAME, "Object");
  call->items = class_node(member, N_NAME, "this");
  Node *key = call->items->next =
      member->d ? class_key(member) : class_node(member, N_STRING, member->text);
  key->text_length = strlen(key->text);
  member->c = key->next = class_node(member, N_OBJECT, NULL);
  Node *config = member->c->items = class_node(member, N_PROPERTY, "configurable");
  config->a = class_node(member, N_BOOL, NULL);
  config->a->number = 1;
  return expr;
}

/* A paired setter parameter and a static getter property both use the
 * inferred result type of the getter. */
static Node *getter_type(Node *method) {
  if (method->annotation) {
    return method->annotation;
  }
  Node *index = class_node(method, N_TYPE_INDEX, NULL);
  index->a = class_node(method, N_TYPE_OBJECT, NULL);
  Node *prop = index->a->items = class_node(method, N_PROPERTY, "value");
  prop->b = method;
  prop->c = class_node(method, N_OBJECT, NULL);
  index->b = class_node(method, N_TYPE_LITERAL, prop->text);
  index->b->flags = TOK_STRING;
  return index;
}

static void class_accessor(Node *member, const char *kind, Node *method) {
  int setter = !strcmp(kind, "set");
  Node *part = class_node(member, N_PROPERTY, kind);
  part->a = method;
  part->next = member->c->items;
  member->c->items = part;
  if (setter) {
    member->flags &= ~F_READONLY;
    member->annotation = method->items ? method->items->annotation : NULL;
  } else {
    member->b = method;
    if (!member->annotation) {
      member->flags |= F_READONLY;
    }
  }
}

static void pair_accessor_types(Node *member, int is_static) {
  /* A rejected async getter has a Promise result, not an accessor type. */
  if (!member->c || (member->b && (member->b->flags & F_ASYNC))) {
    return;
  }
  /* An annotated setter contextually types an unannotated getter, in
   * either declaration order. The getter still owns its read type. */
  if (member->annotation) {
    if (member->b && !member->b->annotation) {
      member->b->annotation = member->annotation;
    }
    return;
  }
  if (!member->b) {
    if (!frontend_javascript_source(member->source)) {
      member->flags |= F_OMITTED;
    }
    return;
  }
  for (Node *part = member->c->items; part; part = part->next) {
    if (!strcmp(part->text, "set")) {
      if (part->a->items) {
        part->a->items->annotation = getter_type(member->b);
      }
      member->flags &= ~F_READONLY;
    }
  }
  if (is_static) {
    member->annotation = getter_type(member->b);
  }
}

/* Computed accessors retain separate runtime descriptors. Once both keys
 * resolve to the same literal or unique symbol, share their contextual type. */
void parse_pair_computed_accessors(Node *getter, Node *setter) {
  getter->flags &= ~F_READONLY;
  if (setter->annotation) {
    if (!getter->b->annotation) {
      getter->b->annotation = setter->annotation;
    }
    return;
  }
  for (Node *part = setter->c->items; part; part = part->next) {
    if (!strcmp(part->text, "set") && part->a->items) {
      setter->annotation = part->a->items->annotation = getter_type(getter->b);
      setter->flags &= ~F_OMITTED;
    }
  }
}

static void target_parameter(Node *factory, Node *name) {
  Node **end = &factory->items;
  while (*end) {
    end = &(*end)->next;
  }
  Node *target = *end = class_node(factory, N_PARAM, NULL);
  target->flags = F_OPTIONAL;
  target->a = class_node(factory, N_NAME, "[[NewTarget]]");
  target->annotation = class_node(factory, N_TYPE_NAME, "Function");
  target->b = class_node(name, N_NAME, name->text);
}

static int member_prefix(Lexer *l, const char *word) {
  Lexer look = *l;
  if (!token_take(&look, word)) {
    return 0;
  }
  if (look.token.kind != TOK_NAME && look.token.kind != TOK_STRING &&
      look.token.kind != TOK_NUMBER && look.token.kind != TOK_BIGINT &&
      !token_is(&look, "[") && !token_is(&look, "#") && !token_is(&look, "*") &&
      (strcmp(word, "static") || !token_is(&look, "{"))) {
    return 0;
  }
  if (look.token.line_break_before && strcmp(word, "static")) {
    return 0;
  }
  *l = look;
  return 1;
}

typedef struct {
  int flags, is_static, access, declare, exported, override;
  size_t start, async_start, access_start, declare_start, abstract_start,
      readonly_start, export_start;
} ClassModifiers;

static ClassModifiers class_modifiers(Parser *p) {
  Lexer *l = &p->lex;
  ClassModifiers m = {.start = l->token.start};
  Lexer block = *l;
  int static_prefix = 0, prefixes = 0, invalid_access = 0;
  for (;;) {
    if (member_prefix(&block, "static")) {
      static_prefix = 1;
    } else if (!(member_prefix(&block, "public") ||
                 member_prefix(&block, "protected") ||
                 member_prefix(&block, "private") ||
                 member_prefix(&block, "readonly") ||
                 member_prefix(&block, "declare") ||
                 member_prefix(&block, "abstract") || member_prefix(&block, "async") ||
                 member_prefix(&block, "export"))) {
      break;
    }
    prefixes++;
  }
  if (static_prefix && token_is(&block, "{")) {
    if (prefixes > 1) {
      source_diagnostic(l->source, m.start, "TS1184: Modifiers cannot appear here.");
    }
    *l = block;
    m.is_static = 1;
    return m;
  }
  for (;;) {
    const char *word = l->token.text;
    size_t at = l->token.start;
    int repeated = 0;
    if (member_prefix(l, "public") || member_prefix(l, "protected") ||
        member_prefix(l, "private")) {
      /* Keep parsing the prefix for the member shape, but diagnose only
       * the first invalid accessibility modifier in this declaration. */
      if (!invalid_access) {
        if (m.access) {
          source_diagnostic(l->source, at,
                            "TS1028: Accessibility modifier already seen.");
        } else if (m.flags & F_ABSTRACT) {
          source_diagnostic(
              l->source, at,
              !strcmp(word, "private")
                  ? "TS1243: 'private' modifier cannot be used with 'abstract' "
                    "modifier."
                  : "TS1029: Accessibility modifier must precede 'abstract' modifier.");
        } else if (m.is_static || (m.flags & F_READONLY)) {
          source_diagnostic(l->source, at,
                            "TS1029: '%s' modifier must precede '%s' modifier.", word,
                            m.is_static ? "static" : "readonly");
        }
        invalid_access =
            m.access || m.is_static || (m.flags & (F_ABSTRACT | F_READONLY));
      }
      m.access = 1;
      m.access_start = at;
      m.flags |= !strcmp(word, "private")     ? F_PRIVATE
                 : !strcmp(word, "protected") ? F_PROTECTED
                                              : 0;
    } else if (!frontend_javascript_source(l->source) && member_prefix(l, "override")) {
      repeated = m.override;
      m.override = 1;
    } else if (member_prefix(l, "export")) {
      repeated = m.exported;
      m.exported = 1;
      m.export_start = at;
    } else if (member_prefix(l, "static")) {
      if (m.flags & F_ASYNC) {
        source_diagnostic(l->source, at,
                          "TS1029: 'static' modifier must precede 'async' modifier.");
      }
      if (m.flags & F_ABSTRACT) {
        source_diagnostic(
            l->source, at,
            "TS1243: 'static' modifier cannot be used with 'abstract' modifier.");
      }
      if (m.is_static && !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, at,
                                 "TS1434: Unexpected keyword or identifier.");
        p->syntax_error = 1;
      } else {
        repeated = m.is_static;
      }
      m.is_static = 1;
    } else {
      int flag = member_prefix(l, "readonly")   ? F_READONLY
                 : member_prefix(l, "declare")  ? F_AMBIENT
                 : member_prefix(l, "abstract") ? F_ABSTRACT
                 : member_prefix(l, "async")    ? F_ASYNC
                                                : 0;
      if (!flag) {
        break;
      }
      repeated = m.flags & flag;
      if (flag == F_READONLY) {
        m.readonly_start = at;
      } else if (flag == F_AMBIENT) {
        m.declare = 1;
        m.declare_start = at;
      } else if (flag == F_ABSTRACT) {
        m.abstract_start = at;
      }
      if (flag == F_ABSTRACT && (m.is_static || (m.flags & (F_PRIVATE | F_ASYNC)))) {
        source_diagnostic(l->source, m.flags & F_ASYNC ? m.async_start : at,
                          "TS1243: Modifier cannot be used with 'abstract' modifier.");
      } else if (flag == F_ASYNC) {
        m.async_start = at;
        if (m.flags & F_ABSTRACT) {
          source_diagnostic(
              l->source, at,
              "TS1243: 'async' modifier cannot be used with 'abstract' modifier.");
        }
      }
      m.flags |= flag;
    }
    if (repeated) {
      source_diagnostic(l->source, at, "TS1030: '%s' modifier already seen.", word);
    }
  }
  if (p->ambient) {
    m.flags |= F_AMBIENT;
  }
  return m;
}

/* Keep private names outside the ordinary property table. JavaScript uses
 * a class-local table keyed by receiver. Typed methods with a fixed receiver
 * can also use a constructor-local binding. */
typedef struct PrivateSlot {
  const char *name;
  Node *member, *binding, *uses;
  int shared, is_static, is_method, order;
  struct PrivateSlot *visited_from;
  struct PrivateSlot *next;
} PrivateSlot;

static PrivateSlot *private_slot(Parser *p, const char *name) {
  for (PrivateSlot *slot = p->private_slots; slot; slot = slot->next) {
    if (!strcmp(slot->name, name)) {
      return slot;
    }
  }
  PrivateSlot *slot = source_alloc(p->lex.source->arena, sizeof *slot);
  slot->name = name;
  slot->next = p->private_slots;
  p->private_slots = slot;
  return slot;
}

/* Find an existing declaration without adding an enclosing placeholder. */
static PrivateSlot *private_find_slot(PrivateSlot *slots, const char *name) {
  for (PrivateSlot *slot = slots; slot; slot = slot->next) {
    if (!strcmp(slot->name, name)) {
      return slot;
    }
  }
  return NULL;
}

/* A repeated private name reports both declarations. Static and instance
 * elements cannot share the name; two methods duplicate as functions. */
static void private_duplicate(Node *first, Node *second, int static_diff,
                              int two_methods) {
  const char *message =
      static_diff   ? "TS2804: Duplicate identifier. Static and instance elements "
                      "cannot share the same private name."
      : two_methods ? "TS2393: Duplicate function implementation."
                    : "TS2300: Duplicate identifier.";
  if (frontend_javascript_source(second->source)) {
    source_syntax_error(second->source, second->name_start, "%s", message);
  }
  source_diagnostic(first->source, first->name_start, "%s", message);
  source_diagnostic(second->source, second->name_start, "%s", message);
}

static int class_accessor_kind(Node *member, const char *kind) {
  for (Node *part = member->c->items; part; part = part->next) {
    if (!strcmp(part->text, kind)) {
      return 1;
    }
  }
  return 0;
}

static Node *private_use(Parser *p, const char *name, Node *receiver, int presence,
                         size_t name_start) {
  Node *access = class_node(receiver, N_GET, name);
  access->a = receiver;
  access->name_start = name_start;
  if (!p->class_depth) {
    if (frontend_javascript_source(receiver->source)) {
      source_syntax_error(receiver->source, name_start,
                          "private field outside its declaring class");
    }
    access->flags = F_PRIVATE;
    return access;
  }
  PrivateSlot *slot = private_slot(p, name);
  Node *use = class_node(receiver, N_EMPTY, NULL);
  use->a = access;
  use->number = presence;
  use->next = slot->uses;
  slot->uses = use;
  if (presence || receiver->kind != N_NAME || strcmp(receiver->text, "this")) {
    slot->shared = 1;
  }
  return access;
}

static Node *class_call(Node *at, const char *map, const char *method, Node *arg) {
  Node *call = class_node(at, N_CALL, NULL);
  call->a = class_node(at, N_GET, method);
  call->a->a = class_node(at, N_NAME, map);
  call->items = arg;
  return call;
}

static Node *private_reader(Node *member, const char *map, const char *reader) {
  Node *fn = class_node(member, N_FUNCTION, reader);
  Node *param = fn->items = class_node(member, N_PARAM, NULL);
  param->a = class_node(member, N_NAME, "receiver");
  param->annotation = class_node(member, N_TYPE_NAME, "any");
  fn->a = class_node(member, N_BLOCK, NULL);
  Node *box = fn->a->items = class_binding(
      class_node(member, N_NAME, "slot"),
      class_call(member, map, "get", class_node(member, N_NAME, "receiver")));
  Node *test = box->next = class_node(member, N_IF, NULL);
  test->a = class_node(member, N_UNARY, "!");
  test->a->a = class_node(member, N_NAME, "slot");
  test->b = class_node(member, N_THROW, NULL);
  test->b->a = class_node(member, N_CALL, NULL);
  test->b->a->a = class_node(member, N_NAME, "TypeError");
  test->next = class_node(member, N_RETURN, NULL);
  test->next->a = class_node(member, N_NAME, "slot");
  fn->annotation = class_node(member, N_TYPE_NAME, "any");
  return fn;
}

/* Field initializers run in source order. Methods are already installed,
 * while parameter properties are assigned by the constructor body. Only
 * look through code that executes as part of this initialization. */
static void class_field_reads(Node *expr, Node *members, Node *owner, Node *initializer,
                              unsigned depth) {
  if (depth > 512) {
    return;
  }
  for (; expr; expr = expr->next) {
    if (expr->kind == N_FUNCTION || expr->declaring_class) {
      continue;
    }
    const char *key =
        expr->kind == N_GET && expr->text && expr->text[0] != '#'       ? expr->text
        : expr->kind == N_INDEX && expr->b && expr->b->kind == N_STRING ? expr->b->text
                                                                        : NULL;
    if (key && expr->a && expr->a->kind == N_NAME &&
        (!strcmp(expr->a->text, "this") ||
         (owner && owner->text && !strcmp(expr->a->text, owner->text)))) {
      for (Node *field = members; field; field = field->next) {
        if (!field->text || strcmp(field->text, key)) {
          continue;
        }
        if (expr->kind == N_GET && !(field->flags & (F_METHOD_NAME | F_OPTIONAL)) &&
            !field->c && !field->d &&
            (field == initializer || field->start > expr->start ||
             (field->flags & F_PARAMETER_PROPERTY))) {
          source_diagnostic(
              expr->source, expr->name_start ? expr->name_start : expr->start,
              "TS2729: Property '%s' is used before its initialization.", expr->text);
        }
        if (field == initializer && !field->annotation) {
          source_diagnostic(
              field->source, field->name_start,
              "TS7022: '%s' is referenced in its own initializer and needs a type.",
              field->text);
        }
        break;
      }
    }
    class_field_reads(expr->a, members, owner, initializer, depth + 1);
    class_field_reads(expr->b, members, owner, initializer, depth + 1);
    class_field_reads(expr->c, members, owner, initializer, depth + 1);
    class_field_reads(expr->d, members, owner, initializer, depth + 1);
    class_field_reads(expr->items, members, owner, initializer, depth + 1);
  }
}

/* A private field is initialized in declaration order. Any access from an
 * earlier field initializer or static block reports the use; bodies of
 * functions and arrows run later and never report. */
static void private_scan_reads(Parser *p, PrivateSlot *slots, Node *expr, int is_static,
                               int position) {
  for (; expr; expr = expr->next) {
    if (!expr || expr->kind == N_FUNCTION) {
      continue;
    }
    if (expr->kind == N_GET && expr->text && expr->text[0] == '#') {
      PrivateSlot *slot = private_find_slot(slots, expr->text);
      if (slot && slot->member && !slot->is_method && !slot->member->c &&
          !slot->is_static == !is_static && slot->order > position) {
        int presence = 0;
        for (Node *use = slot->uses; use; use = use->next) {
          if (use->a == expr && use->number) {
            presence = 1;
            break;
          }
        }
        if (!presence) {
          source_diagnostic(expr->source, expr->name_start,
                            "TS2729: Property '%s' is used before its initialization.",
                            expr->text);
        }
      }
    }
    private_scan_reads(p, slots, expr->a, is_static, position);
    private_scan_reads(p, slots, expr->b, is_static, position);
    private_scan_reads(p, slots, expr->c, is_static, position);
    private_scan_reads(p, slots, expr->d, is_static, position);
    private_scan_reads(p, slots, expr->items, is_static, position);
  }
}

/* Follow direct field aliases until an annotation, a concrete initializer,
 * or a previously visited slot supplies a boundary for inference. */
static void private_field_cycles(PrivateSlot *slots) {
  for (PrivateSlot *first = slots; first; first = first->next) {
    PrivateSlot *slot = first;
    while (slot && !slot->visited_from) {
      slot->visited_from = first;
      Node *member = slot->member;
      Node *init = member ? member->b : NULL;
      if (!init || member->annotation || init->kind != N_GET || !init->text ||
          init->text[0] != '#' || init->a->kind != N_NAME ||
          strcmp(init->a->text, "this")) {
        slot = NULL;
        break;
      }
      slot = private_find_slot(slots, init->text);
      if (slot && slot->is_static != first->is_static) {
        slot = NULL;
      }
    }
    if (slot && slot->visited_from == first) {
      PrivateSlot *start = slot;
      do {
        Node *field = slot->member;
        source_diagnostic(
            field->source, field->name_start,
            "TS7022: '%s' is referenced in its own initializer and needs a type.",
            field->text);
        slot = private_find_slot(slots, field->b->text);
      } while (slot != start);
    }
  }
}

static void private_before_init(Parser *p, PrivateSlot *slots, Node *list,
                                int is_static) {
  int position = 0;
  for (Node *entry = list; entry; entry = entry->next, position++) {
    if (entry->kind == N_VARIABLES && entry->items && entry->items->a &&
        entry->items->a->text && entry->items->a->text[0] == '#') {
      PrivateSlot *slot = private_find_slot(slots, entry->items->a->text);
      if (slot && !slot->is_static == !is_static) {
        slot->order = position;
      }
    }
  }
  position = 0;
  for (Node *entry = list; entry; entry = entry->next, position++) {
    if (entry->kind == N_VARIABLES && entry->items) {
      private_scan_reads(p, slots, entry->items->b, is_static, position);
    } else if (entry->kind == N_BLOCK) {
      private_scan_reads(p, slots, entry->items, is_static, position);
    } else {
      private_scan_reads(p, slots, entry->a, is_static, position);
    }
  }
}

/* Accesses parsed inside static members and static initializers. A 'this'
 * receiver in those trees is the class itself, not an instance. */
static Node *private_static_accesses(Node *node, Node *tail) {
  if (!node) {
    return tail;
  }
  if (node->kind == N_GET && node->text && node->text[0] == '#') {
    Node *item = class_node(node, N_EMPTY, NULL);
    item->a = node;
    item->next = tail;
    tail = item;
  }
  tail = private_static_accesses(node->a, tail);
  tail = private_static_accesses(node->b, tail);
  tail = private_static_accesses(node->c, tail);
  tail = private_static_accesses(node->d, tail);
  tail = private_static_accesses(node->items, tail);
  tail = private_static_accesses(node->next, tail);
  return tail;
}

static int private_use_static(Node *access, Node *static_uses) {
  for (Node *item = static_uses; item; item = item->next) {
    if (item->a == access) {
      return 1;
    }
  }
  return 0;
}

/* Preserve the call signature when a shared slot is lowered to a map read.
 * Copy the parameter nodes so signature checking never binds the method body. */
static Node *private_call_signature(Node *fn) {
  Node *signature = class_node(fn, N_TYPE_FUNCTION, NULL), *tail = NULL;
  signature->type_parameters = fn->type_parameters;
  signature->a = getter_type(fn);
  for (Node *param = fn->items; param; param = param->next) {
    Node *copy = class_node(param, N_PARAM, NULL);
    copy->a = param->a;
    copy->flags = param->flags | (param->b ? F_OPTIONAL : 0);
    copy->annotation =
        param->annotation ? param->annotation : class_node(param, N_TYPE_NAME, "any");
    parse_append(&signature->items, &tail, copy);
  }
  return signature;
}

static void private_finish(Parser *p, PrivateSlot *slots, Node **keys, Node **last,
                           int js_class, Node *name, Node *static_uses) {
  for (PrivateSlot *slot = slots; slot; slot = slot->next) {
    Node *member = slot->member;
    if (!member) {
      if (p->class_depth > 1) {
        PrivateSlot *outer = private_slot(p, slot->name);
        Node *tail = slot->uses;
        while (tail->next) {
          tail = tail->next;
        }
        tail->next = outer->uses;
        outer->uses = slot->uses;
        outer->shared = 1;
        continue;
      }
      if (js_class) {
        source_syntax_error(slot->uses->source, slot->uses->a->name_start,
                            "TS2339: undeclared private member %s", slot->name);
      }
      /* Resolve the receiver before distinguishing an inaccessible name
       * from an undeclared one. Keep all uses for independent diagnostics. */
      for (Node *use = slot->uses; use; use = use->next) {
        use->a->flags |= F_PRIVATE | F_CLASS;
      }
      continue;
    }
    if (!js_class) {
      int write_only = member->c && !class_accessor_kind(member, "get");
      if (write_only && !member->annotation) {
        source_diagnostic(member->source, member->name_start,
                          "TS7032: Property lacks a type annotation and its set "
                          "accessor lacks a parameter type annotation.");
      }
      for (Node *use = slot->uses; use; use = use->next) {
        Node *access = use->a;
        if (!js_class && !use->number) {
          Node *receiver = access->a;
          int use_static = private_use_static(access, static_uses);
          if (receiver && receiver->kind == N_NAME && receiver->text &&
              !strcmp(receiver->text, "this") && slot->is_static != use_static) {
            source_diagnostic(access->source, access->name_start,
                              slot->is_static
                                  ? "TS2339: Property '%s' does not exist on type '%s'."
                                  : "TS2339: Property '%s' does not exist on type "
                                    "'typeof %s'.",
                              slot->name, name ? name->text : "");
          } else if (!slot->is_static && receiver && name && receiver->kind == N_NAME &&
                     receiver->text && !strcmp(receiver->text, name->text)) {
            source_diagnostic(
                access->source, access->name_start,
                "TS2339: Property '%s' does not exist on type 'typeof %s'.", slot->name,
                name->text);
          }
        }
        if (slot->is_method && (access->flags & (F_PRIVATE_WRITE | F_PRIVATE_UPDATE))) {
          source_diagnostic(access->source, access->name_start,
                            "TS2803: Cannot assign to private method '%s'. Private "
                            "methods are not writable.",
                            slot->name);
        }
        if (write_only && !use->number && !(access->flags & F_PRIVATE_WRITE)) {
          source_diagnostic(access->source, access->start,
                            "TS2806: Private accessor was defined without a getter.");
        }
        access->flags &= ~(F_PRIVATE_WRITE | F_PRIVATE_UPDATE);
      }
    }
    if (!js_class && !slot->shared) {
      int plain = 1;
      for (Node *use = slot->uses; use; use = use->next) {
        Node *receiver = use->a->a;
        if (receiver && receiver->kind == N_NAME && receiver->text &&
            !strcmp(receiver->text, "this") &&
            slot->is_static != private_use_static(use->a, static_uses)) {
          /* The receiver survives so the checker resolves the type. */
          plain = 0;
          break;
        }
      }
      if (plain) {
        for (Node *use = slot->uses; use; use = use->next) {
          use->a->kind = N_NAME;
          use->a->declaring_class = member->declaring_class;
          use->a->a = NULL;
        }
        continue;
      }
    }
    char *map = source_alloc(member->source->arena, 48);
    char *reader = source_alloc(member->source->arena, 48);
    const char *storage = !strncmp(slot->name, "#[[", 3) ? "Backing" : "Private";
    snprintf(map, 48, "[[%s%zu]]", storage, member->start);
    snprintf(reader, 48, "[[%sRead%zu]]", storage, member->start);
    Node *create = class_node(member, N_CALL, NULL);
    create->flags = F_CONSTRUCT;
    create->a = class_node(member, N_NAME, "WeakMap");
    parse_append(keys, last, class_binding(class_node(member, N_NAME, map), create));
    parse_append(keys, last, private_reader(member, map, reader));
    Node *box = class_node(member, N_OBJECT, NULL);
    if (member->c) {
      /* The private descriptor is installed on the per-instance box. A
       * decorator replacement must receive the branded instance instead. */
      for (Node *part = member->c->items; part; part = part->next) {
        if (part->a->kind != N_FUNCTION &&
            (!strcmp(part->text, "get") || !strcmp(part->text, "set"))) {
          Node *bind = class_node(part, N_CALL, NULL);
          bind->a = class_node(part, N_GET, "bind");
          bind->a->a = part->a;
          bind->items = class_node(part, N_NAME, "this");
          part->a = bind;
        }
      }
      Node *define = class_call(member, "Object", "defineProperty", box);
      box->next = class_node(member, N_STRING, "value");
      box->next->text_length = 5;
      box->next->next = member->c;
      box = define;
    } else {
      box->items = class_node(member, N_PROPERTY, "value");
      box->items->a = member->b ? member->b : class_node(member, N_UNDEFINED, NULL);
      if (member->annotation && member->b) {
        Node *checked = class_node(member, N_CAST, "satisfies");
        checked->annotation = member->annotation;
        checked->a = member->b;
        box->items->a = checked;
      }
    }
    Node *init = slot->binding;
    init->kind = N_EXPR;
    init->flags = 0;
    init->items = NULL;
    init->a = class_call(member, map, "set", class_node(member, N_NAME, "this"));
    init->a->items->next = box;
    Node *annotation = member->annotation;
    if (!js_class && !annotation && member->b && member->b->kind == N_FUNCTION) {
      annotation =
          member->c ? getter_type(member->b) : private_call_signature(member->b);
    }
    for (Node *use = slot->uses; use; use = use->next) {
      Node *access = use->a, *receiver = access->a;
      if (use->number) {
        access->kind = N_CALL;
        access->text = NULL;
        access->a = class_node(member, N_GET, "has");
        access->a->a = class_node(member, N_NAME, map);
        if (js_class) {
          Node *checked = class_node(receiver, N_UNARY, "[[PrivateBrandReceiver]]");
          checked->a = receiver;
          receiver = checked;
        }
        access->items = receiver;
        continue;
      }
      if (js_class) {
        /* Keep the source receiver in a for optional chains and method calls.
         * Data slots use b for their reader. Like super, accessors use c to
         * look up a descriptor separately from its this binding. */
        access->flags |= F_PRIVATE_RECEIVER;
        if (slot->is_method) {
          access->flags |= F_READONLY;
        }
        access->text = "value";
        Node *lookup = class_node(access, N_NAME, reader);
        if (member->c) {
          access->c = lookup;
        } else {
          access->b = lookup;
        }
        continue;
      }
      Node *read = class_node(access, N_CALL, NULL);
      /* Keep the original receiver in the optional chain. A short circuit
       * skips both the brand check and the following slot access. */
      read->flags = F_PRIVATE_RECEIVER | (access->flags & F_OPTIONAL);
      read->name_start = access->name_start;
      read->declaring_class = member->declaring_class;
      read->text = slot->name;
      access->flags &= ~F_OPTIONAL;
      read->a = class_node(access, N_NAME, reader);
      read->items = receiver;
      access->a = read;
      access->text = "value";
      if (annotation || member->b || (member->flags & F_READONLY)) {
        Node *typed = access->a = class_node(access, N_CAST, "as");
        typed->a = read;
        typed->annotation = class_node(access, N_TYPE_OBJECT, NULL);
        Node *field = typed->annotation->items =
            class_node(access, N_PROPERTY, "value");
        field->flags = member->flags & F_READONLY;
        if (!annotation && member->b) {
          /* As with a public field, infer once from the initializer. */
          field->flags |= F_PRIVATE_RECEIVER;
          field->b = member->b;
        } else {
          field->annotation =
              annotation ? annotation : class_node(member, N_TYPE_NAME, "any");
        }
      }
    }
  }
}

static Node *class_prototype(Node *name) {
  Node *prototype = class_node(name, N_GET, "prototype");
  prototype->a = class_node(name, N_NAME, name->text);
  return prototype;
}

static void class_method_receiver(Node *method) {
  Node *first = method->items ? method->items->a : NULL;
  if (first && first->kind == N_NAME && !strcmp(first->text, "this")) {
    return;
  }
  Node *receiver = class_node(method, N_PARAM, NULL);
  receiver->a = class_node(method, N_NAME, "this");
  receiver->annotation = class_node(method, N_TYPE_NAME, "any");
  receiver->next = method->items;
  method->items = receiver;
}

/* Give methods and accessors a dynamic receiver. Static arrow fields keep
 * the lexical receiver of the initializer. Preserve an explicit this type. */
static void static_method_receiver(Node *method, Node *name) {
  if (!method || method->kind != N_FUNCTION) {
    return;
  }
  Node *first = method->items ? method->items->a : NULL;
  if (first && first->kind == N_NAME && !strcmp(first->text, "this")) {
    return;
  }
  class_method_receiver(method);
  method->items->annotation = class_node(method, N_TYPE_QUERY, name->text);
}

/* Static and instance methods share the same non-enumerable descriptor. */
static Node *class_method_definition(Node *member, Node *method) {
  if (method->kind == N_FUNCTION) {
    class_method_receiver(method);
  }
  Node *call = class_call(member, "Object", "defineProperty",
                          class_node(member, N_NAME, "this"));
  Node *key = call->items->next =
      member->d ? class_key(member) : class_node(member, N_STRING, member->text);
  key->text_length = strlen(key->text);
  Node *descriptor = key->next = class_node(member, N_OBJECT, NULL);
  Node *value = descriptor->items = class_node(member, N_PROPERTY, "value");
  value->a = method;
  Node *write = value->next = class_node(member, N_PROPERTY, "writable");
  write->a = class_node(member, N_BOOL, NULL);
  write->a->number = 1;
  Node *config = write->next = class_node(member, N_PROPERTY, "configurable");
  config->a = class_node(member, N_BOOL, NULL);
  config->a->number = 1;
  return call;
}

/* Install JavaScript methods once on the class prototype.
 * Ordinary method calls and accessors receive their own dynamic this. */
static Node *class_prototype_body(Node *name, Node *base, Node *shape, Node *methods,
                                  Node *type_parameters) {
  Node *body = class_node(name, N_BLOCK, NULL), *tail = NULL;
  parse_append(&body->items, &tail,
               class_binding(class_node(name, N_NAME, "this"), class_prototype(name)));
  if (base) {
    Node *link = class_node(name, N_EXPR, NULL);
    link->a =
        class_call(name, "Object", "setPrototypeOf", class_node(name, N_NAME, "this"));
    link->a->items->next = base->kind == N_NULL
                               ? class_node(base, N_NULL, NULL)
                               : class_node(base, N_NAME, "[[BasePrototype]]");
    parse_append(&body->items, &tail, link);
  }
  for (Node *member = shape->items; member; member = member->next) {
    if (member->c) {
      for (Node *part = member->c->items; part; part = part->next) {
        if (part->a->kind == N_FUNCTION) {
          class_method_receiver(part->a);
        }
      }
    } else if (member->b && member->b->kind == N_FUNCTION &&
               !(member->b->flags & F_ARROW)) {
      for (Node *step = methods; step; step = step->next) {
        Node *assignment = step->a;
        if (assignment->kind != N_BINARY || assignment->b != member->b) {
          continue;
        }
        step->a = class_method_definition(member, member->b);
        if (!frontend_javascript_source(name->source) && shape->text) {
          Node *instance = class_node(name, N_TYPE_NAME, shape->text);
          Node *end = NULL;
          for (Node *param = type_parameters; param; param = param->next) {
            parse_append(&instance->items, &end,
                         class_node(param, N_TYPE_NAME, param->text));
          }
          member->b->items->annotation = instance;
        }
        break;
      }
    }
  }
  if (methods) {
    parse_append(&body->items, &tail, methods);
  }
  return body;
}

static Node *class_throw(Node *at, const char *error) {
  Node *statement = class_node(at, N_THROW, NULL);
  statement->a = class_node(at, N_CALL, NULL);
  statement->a->a = class_node(at, N_NAME, error);
  return statement;
}

static Node *class_guard(Node *at, Node *condition, const char *error) {
  Node *guard = class_node(at, N_IF, NULL);
  guard->a = condition;
  guard->b = class_throw(at, error);
  return guard;
}

/* A TypeScript instance is a plain record with no prototype link, so
 * instanceof asks a hidden per-class brand, like a shared #private name. The
 * receiver joins it once allocated; a derived chain brands every level. */
static Node *class_brand_add(Node *at, const char *brand) {
  Node *add = class_node(at, N_EXPR, NULL);
  add->a = class_call(at, brand, "add", class_node(at, N_NAME, "this"));
  return add;
}

static void class_brand(Node *name, const char *brand, Node **keys, Node **last) {
  Node *create = class_node(name, N_CALL, NULL);
  create->flags = F_CONSTRUCT;
  create->a = class_node(name, N_NAME, "WeakSet");
  parse_append(keys, last, class_binding(class_node(name, N_NAME, brand), create));
  Node *test = class_node(name, N_FUNCTION, NULL);
  test->flags = F_ARROW;
  test->items = class_node(name, N_PARAM, NULL);
  test->items->a = class_node(name, N_NAME, "value");
  test->items->annotation = class_node(name, N_TYPE_NAME, "any");
  test->annotation = class_node(name, N_TYPE_NAME, "boolean");
  test->a = class_node(name, N_BLOCK, NULL);
  test->a->items = class_node(name, N_RETURN, NULL);
  test->a->items->a = class_call(name, brand, "has", class_node(name, N_NAME, "value"));
  Node *define = class_node(name, N_EXPR, NULL);
  define->a = class_call(name, "Object", "defineProperty",
                         class_node(name, N_NAME, name->text));
  Node *key = define->a->items->next = class_node(name, N_STRING, "@@hasInstance");
  key->text_length = strlen(key->text);
  Node *descriptor = key->next = class_node(name, N_OBJECT, NULL);
  descriptor->items = class_node(name, N_PROPERTY, "value");
  descriptor->items->a = test;
  parse_append(keys, last, define);
}

#include "parse_decorator.h"

static Node *base_parameters(Node *factory) {
  Node *param = class_node(factory, N_PARAM, NULL);
  param->a = class_node(factory, N_NAME, "[[BaseArguments]]");
  param->flags = F_REST;
  param->annotation = class_node(factory, N_TYPE_ARRAY, NULL);
  param->annotation->a = class_node(factory, N_TYPE_NAME, "any");
  return param;
}

/* Error constructors that take an optional message and options. */
static int error_constructor(const char *name) {
  return !strcmp(name, "Error") || !strcmp(name, "EvalError") ||
         !strcmp(name, "RangeError") || !strcmp(name, "ReferenceError") ||
         !strcmp(name, "SyntaxError") || !strcmp(name, "TypeError") ||
         !strcmp(name, "URIError");
}

/* A default Error subclass constructor forwards both optional arguments. */
static void error_base_parameters(Node *factory, Node *base, Node **arguments) {
  static const char *const types[] = {"string", "ErrorOptions"};
  Node *param_tail = NULL, *arg_tail = NULL;
  for (size_t index = 0; index < 2; index++) {
    char *argument = source_alloc(base->source->arena, 48);
    snprintf(argument, 48, "[[BaseArgument%zu]]", index);
    Node *param = class_node(base, N_PARAM, NULL);
    param->a = class_node(base, N_NAME, argument);
    param->annotation = class_node(base, N_TYPE_NAME, types[index]);
    param->flags = F_OPTIONAL;
    parse_append(&factory->items, &param_tail, param);
    parse_append(arguments, &arg_tail, class_node(base, N_NAME, argument));
  }
}

/* A derived constructor may initialize this inside an expression or finally
 * block. Run the base allocation and field initializers at that exact call.
 * The constructor's return completion is handled after its finally blocks. */
static void derived_constructor(Node *factory, Node *receiver, Node *constructor,
                                Node *initializers, Node **tail) {
  Node **items = &factory->a->items;
  Node *variable = class_binding(class_node(factory, N_NAME, "this"), NULL);
  variable->flags = 0;
  variable->items->annotation = class_node(factory, N_TYPE_NAME, "any");
  parse_append(items, tail, variable);
  Node *super = class_node(factory, N_FUNCTION, NULL);
  super->flags = F_ARROW;
  /* Literal Function and GeneratorFunction sources come from the arguments
   * to super(), even when the derived constructor takes different ones. */
  super->d = receiver->a->items;
  super->items = base_parameters(factory);
  super->a = class_node(factory, N_BLOCK, NULL);
  Node *end = NULL;
  Node **steps = &super->a->items;
  parse_append(steps, &end,
               class_binding(class_node(factory, N_NAME, "[[Instance]]"), receiver));
  parse_append(
      steps, &end,
      class_guard(factory, class_node(factory, N_NAME, "this"), "ReferenceError"));
  Node *init = class_node(factory, N_EXPR, NULL);
  init->a = class_node(factory, N_BINARY, "=");
  init->a->a = class_node(factory, N_NAME, "this");
  init->a->b = class_node(factory, N_NAME, "[[Instance]]");
  parse_append(steps, &end, init);
  if (initializers) {
    parse_append(steps, &end, initializers);
  }
  Node *result = class_node(factory, N_RETURN, NULL);
  result->a = class_node(factory, N_NAME, "this");
  parse_append(steps, &end, result);
  parse_append(items, tail, class_binding(class_node(factory, N_NAME, "super"), super));
  Node *invoke = class_node(factory, N_CALL, NULL);
  invoke->a = class_node(factory, N_FUNCTION, NULL);
  invoke->a->flags = F_ARROW;
  invoke->a->a = constructor;
  const char *returned = "[[ConstructorResult]]";
  parse_append(items, tail,
               class_binding(class_node(factory, N_NAME, returned), invoke));
  Node *branch = class_node(factory, N_IF, NULL);
  branch->a = class_node(factory, N_BINARY, "!==");
  branch->a->a = class_node(factory, N_NAME, returned);
  branch->a->b = class_node(factory, N_UNDEFINED, NULL);
  branch->b = class_node(factory, N_BLOCK, NULL);
  Node *primitive = class_node(factory, N_BINARY, "!==");
  primitive->a = class_node(factory, N_CALL, NULL);
  primitive->a->a = class_node(factory, N_NAME, "Object");
  primitive->a->items = class_node(factory, N_NAME, returned);
  primitive->b = class_node(factory, N_NAME, returned);
  Node *check = branch->b->items = class_guard(factory, primitive, "TypeError");
  check->next = class_node(factory, N_RETURN, NULL);
  check->next->a = class_node(factory, N_NAME, returned);
  parse_append(items, tail, branch);
  Node *missing = class_node(factory, N_UNARY, "!");
  missing->a = class_node(factory, N_NAME, "this");
  parse_append(items, tail, class_guard(factory, missing, "ReferenceError"));
}

/* At the end of a signature group, the missing implementation is reported
 * on the final signature. A different method body instead gets a name
 * mismatch, after implicit return types on the earlier signatures. */
static void class_missing_implementation(Node *signatures, Node *next_method) {
  Node *last = signatures;
  int constructor = !strcmp(signatures->text, "constructor");
  for (Node *sig = signatures; sig; sig = sig->next) {
    if (!constructor && !sig->annotation->a) {
      source_diagnostic(sig->source, sig->start,
                        "TS7010: '%s' lacks a return-type annotation and implicitly "
                        "has an 'any' return type.",
                        sig->text);
    }
    last = sig;
  }
  if (next_method && !constructor) {
    source_diagnostic(next_method->source, next_method->start,
                      "TS2389: Function implementation name must be '%s'.",
                      signatures->text);
  } else if (last->d) {
    last->flags |= F_MISSING_IMPLEMENTATION;
  } else {
    source_diagnostic(last->source, last->start,
                      constructor ? "TS2390: Constructor implementation is missing."
                                  : "TS2391: Function implementation is missing or not "
                                    "immediately following the declaration.");
  }
}

typedef struct ClassMethodSignature ClassMethodSignature;

struct ClassMethodSignature {
  Node *member;
  int group, implementation, is_static;
  ClassMethodSignature *next;
};

static void class_preserve_signatures(Node *signatures, ClassMethodSignature *metadata,
                                      Node *shape, Node *statics, Node **last_instance,
                                      Node **last_static) {
  for (Node *sig = signatures; sig;) {
    Node *next = sig->next;
    sig->next = NULL;
    if (strcmp(sig->text, "constructor")) {
      sig->flags |= F_TYPE_ONLY;
      if (!sig->annotation->a) {
        sig->annotation->a = class_node(sig, N_TYPE_NAME, "any");
        sig->annotation->a->flags |= F_OMITTED;
      }
      int is_static = 0;
      for (ClassMethodSignature *entry = metadata; entry; entry = entry->next) {
        if (entry->member == sig) {
          is_static = entry->is_static;
          break;
        }
      }
      parse_append(is_static ? &statics->items : &shape->items,
                   is_static ? last_static : last_instance, sig);
    }
    sig = next;
  }
}

static void class_overload_modifiers(ClassMethodSignature *signatures) {
  for (ClassMethodSignature *sig = signatures; sig; sig = sig->next) {
    ClassMethodSignature *access = NULL;
    for (ClassMethodSignature *part = signatures; part; part = part->next) {
      if (strcmp(part->member->text, sig->member->text)) {
        continue;
      }
      if (part->is_static == sig->is_static && part->group == sig->group &&
          (!access || part->implementation)) {
        access = part;
      }
    }
    Node *member = sig->member;
    unsigned visibility = F_PRIVATE | F_PROTECTED;
    if (access &&
        (access->member->flags & visibility) != (member->flags & visibility)) {
      source_diagnostic(member->source, member->start,
                        "TS2385: Overload signatures must all be public, "
                        "private or protected.");
    }
  }
}

/* Abstract overloads have no implementation requirement, but their modifier
 * must agree with the implementation, or with the first signature when no
 * implementation exists. Keep these declarations after parser recovery so
 * later members still receive their own diagnostics. */
static void class_abstract_overloads(ClassMethodSignature *signatures) {
  for (ClassMethodSignature *first = signatures; first; first = first->next) {
    Node *member = first->member;
    int seen = 0;
    for (ClassMethodSignature *previous = signatures; previous != first;
         previous = previous->next) {
      if (!strcmp(previous->member->text, member->text) &&
          previous->is_static == first->is_static) {
        seen = 1;
        break;
      }
    }
    if (seen) {
      continue;
    }
    int abstract = 0, expected = !!(member->flags & F_ABSTRACT);
    for (ClassMethodSignature *sig = first; sig; sig = sig->next) {
      Node *part = sig->member;
      if (strcmp(part->text, member->text) || sig->is_static != first->is_static) {
        continue;
      }
      abstract |= !!(part->flags & F_ABSTRACT);
      if (sig->implementation) {
        expected = !!(part->flags & F_ABSTRACT);
      }
    }
    if (!abstract) {
      continue;
    }
    ClassMethodSignature *last = NULL;
    for (ClassMethodSignature *sig = first; sig; sig = sig->next) {
      Node *part = sig->member;
      if (strcmp(part->text, member->text) || sig->is_static != first->is_static) {
        continue;
      }
      if (!!(part->flags & F_ABSTRACT) != expected) {
        source_diagnostic(
            part->source, part->start,
            "TS2512: Overload signatures must all be abstract or non-abstract.");
      }
      if (last && last->group != sig->group) {
        source_diagnostic(
            last->member->source, last->member->start,
            "TS2516: All declarations of an abstract method must be consecutive.");
      }
      last = sig;
    }
  }
}

/* A computed key is evaluated outside the generic member's type scope.
 * Diagnose references to the containing type's own parameters here, even
 * for erased interface keys, and recover with an error type. */
static void computed_key_types(Node *key, Node *parameters, unsigned depth) {
  if (!key || !parameters || key->kind == N_FUNCTION || depth > 512) {
    return;
  }
  if (key->kind == N_TYPE_NAME) {
    for (Node *p = parameters; p; p = p->next) {
      if (!strcmp(key->text, p->text)) {
        source_diagnostic(key->source, key->start,
                          "TS2467: A computed property name cannot reference a type "
                          "parameter from its containing type.");
        key->text = "any";
        break;
      }
    }
  }
  computed_key_types(key->a, parameters, depth + 1);
  computed_key_types(key->b, parameters, depth + 1);
  computed_key_types(key->c, parameters, depth + 1);
  for (Node *type = key->annotation; type; type = type->next) {
    computed_key_types(type, parameters, depth + 1);
  }
  for (Node *item = key->items; item; item = item->next) {
    computed_key_types(item, parameters, depth + 1);
  }
}

/* Check the original constructor before lowering extracts its super call.
 * A nested function has its own execution time. Its body cannot initialize
 * the enclosing receiver, even when the function is an arrow. */
typedef struct {
  int called, initialized, uses_base_member, forward_target, computed_key, null_base;
  Node *base_type, *base;
} ConstructorFlow;

static void constructor_flow(Node *n, ConstructorFlow *flow, int nested,
                             unsigned depth) {
  if (!n || depth > 512) {
    return;
  }
  if (n->kind == N_FUNCTION) {
    if (!(n->flags & F_CLASS)) {
      int outer_key = flow->computed_key;
      flow->computed_key = 0;
      int outer_null = flow->null_base;
      flow->null_base &= !!(n->flags & F_ARROW);
      constructor_flow(n->a, flow, 1, depth + 1);
      flow->null_base = outer_null;
      flow->computed_key = outer_key;
    }
    return;
  }
  if (n->kind == N_CALL && n->a && n->a->kind == N_NAME &&
      !strcmp(n->a->text, "super")) {
    for (Node *arg = n->items; arg; arg = arg->next) {
      constructor_flow(arg, flow, nested, depth + 1);
    }
    if (nested) {
      source_diagnostic(
          n->source, n->start,
          flow->computed_key
              ? "TS2466: 'super' cannot be referenced in a computed property name."
              : "TS2337: Super calls are not permitted outside constructors or "
                "in nested functions inside constructors.");
      n->a->flags |= F_INVALID_SUPER;
    } else if (flow->null_base) {
      n->a->flags |= F_INVALID_SUPER;
      source_diagnostic(n->source, n->start,
                        "TS17005: A constructor cannot contain a 'super' call when its "
                        "class extends 'null'.");
    } else {
      /* A second super() is well typed. Evaluate the base constructor and
       * its arguments before rejecting the attempt to reinitialize this. */
      if (flow->initialized && flow->base) {
        Node *invoke = class_node(n, N_CALL, NULL);
        invoke->flags = F_CONSTRUCT;
        invoke->a = class_node(n, N_NAME, flow->base->text);
        invoke->a->annotation = flow->base->annotation;
        invoke->items = n->items;
        if (flow->forward_target) {
          Node **end = &invoke->items;
          while (*end) {
            end = &(*end)->next;
          }
          *end = class_node(n, N_NAME, "[[NewTarget]]");
        }
        Node *fn = class_node(n, N_FUNCTION, NULL);
        fn->flags = F_ARROW;
        fn->annotation = class_node(n, N_TYPE_NAME, "void");
        fn->a = class_node(n, N_BLOCK, NULL);
        Node *statement = fn->a->items = class_node(n, N_EXPR, NULL);
        statement->a = invoke;
        statement->next = class_node(n, N_THROW, NULL);
        statement->next->a = class_node(n, N_CALL, NULL);
        statement->next->a->a = class_node(n, N_NAME, "ReferenceError");
        n->a = fn;
        n->items = NULL;
      }
      flow->called = flow->initialized = 1;
    }
    return;
  }
  if (flow->null_base && !nested && n->kind == N_RETURN && !n->a) {
    n->kind = N_THROW;
    n->a = class_throw(n, "ReferenceError")->a;
    return;
  }
  if (n->kind == N_NAME) {
    if (flow->null_base && n->text && !strcmp(n->text, "this")) {
      /* The receiver stays uninitialized, even when the constructor can
       * otherwise return a valid object. Fail only on the executed path. */
      n->kind = N_CALL;
      n->a = class_node(n, N_FUNCTION, NULL);
      n->a->flags = F_ARROW;
      n->a->annotation = flow->base_type;
      n->a->a = class_node(n, N_BLOCK, NULL);
      n->a->a->items = class_throw(n, "ReferenceError");
      return;
    }
    if (n->text && !strcmp(n->text, "super")) {
      flow->uses_base_member = 1;
    }
    if (!nested && !flow->initialized && n->text) {
      if (!strcmp(n->text, "this")) {
        source_diagnostic(n->source, n->start,
                          "TS17009: 'super' must be called before accessing 'this' in "
                          "the constructor of a derived class.");
      } else if (!strcmp(n->text, "super")) {
        n->flags |= F_INVALID_SUPER;
        n->annotation = flow->base_type;
        source_diagnostic(n->source, n->start,
                          "TS17011: 'super' must be called before accessing a property "
                          "of 'super' in the constructor of a derived class.");
      }
    }
    return;
  }
  constructor_flow(n->a, flow, nested, depth + 1);
  if (n->kind == N_IF || n->kind == N_CONDITIONAL) {
    ConstructorFlow other = *flow;
    constructor_flow(n->b, flow, nested, depth + 1);
    constructor_flow(n->c, &other, nested, depth + 1);
    flow->called |= other.called;
    flow->uses_base_member |= other.uses_base_member;
    flow->initialized &= other.initialized;
    return;
  }
  int outer_key = flow->computed_key;
  if (n->kind == N_PROPERTY) {
    flow->computed_key = 1;
  }
  constructor_flow(n->b, flow, nested, depth + 1);
  flow->computed_key = outer_key;
  constructor_flow(n->c, flow, nested, depth + 1);
  constructor_flow(n->d, flow, nested, depth + 1);
  for (Node *item = n->items; item; item = item->next) {
    constructor_flow(item, flow, nested, depth + 1);
  }
}

/* Only a block containing one statement can be unwrapped without moving
 * unrelated operations across the base constructor. */
static Node *single_super_call(Node *node) {
  while (node && node->kind == N_BLOCK && node->items && !node->items->next) {
    node = node->items;
  }
  if (node && node->kind == N_EXPR) {
    node = node->a;
  }
  return node && node->kind == N_CALL && node->a->kind == N_NAME &&
                 !strcmp(node->a->text, "super")
             ? node
             : NULL;
}

/* Leave the next clause or body for the enclosing declaration. */
static int heritage_end(Lexer *l) {
  return token_is(l, "{") || token_is(l, "implements") || token_is(l, "extends");
}

static int heritage_comma(Lexer *l) {
  size_t comma = l->token.start;
  if (!token_take(l, ",")) {
    return 0;
  }
  if (!heritage_end(l)) {
    return 1;
  }
  source_diagnostic(l->source, comma, "TS1009: Trailing comma not allowed.");
  return 0;
}

static int heritage_clause(Lexer *l, const char *keyword) {
  size_t end = l->token.end;
  if (!token_take(l, keyword)) {
    return 0;
  }
  if (!heritage_end(l)) {
    return 1;
  }
  source_diagnostic(l->source, end, "TS1097: '%s' list cannot be empty.", keyword);
  return 0;
}

static Node *inherited_parameter(Node *base, Node *param, size_t index,
                                 size_t signature) {
  Node *copy = class_node(param, N_PARAM, NULL);
  copy->flags = param->flags & (F_OPTIONAL | F_REST);
  Node *type = copy->annotation = class_node(base, N_TYPE_INHERITED_PARAMETER, NULL);
  type->a = base;
  type->number = (double)index;
  if (signature) {
    type->b = class_node(base, N_NUMBER, NULL);
    type->b->number = (double)signature;
  }
  if (copy->flags & F_REST) {
    copy->annotation = class_node(param, N_TYPE_ARRAY, NULL);
    copy->annotation->a = type;
  }
  return copy;
}

/* Native component libraries export host objects with extend(initializer).
 * A local value, including a later declaration, uses the ordinary constructor
 * protocol. A host library can also be imported by a relative path. */
static int imported_class_adapter(Parser *p, Node *base) {
  while (base->kind == N_GET) {
    base = base->a;
  }
  if (base->kind != N_NAME || !p->module_body) {
    return 0;
  }
  for (Node *item = p->module_body->items; item; item = item->next) {
    if (item->kind != N_IMPORT || !item->text || (item->flags & F_TYPE_ONLY)) {
      continue;
    }
    for (Node *binding = item->items; binding; binding = binding->next) {
      if (!(binding->flags & F_TYPE_ONLY) && binding->a && binding->a->text &&
          !strcmp(binding->a->text, base->text)) {
        return 1;
      }
    }
  }
  return 0;
}

/* An unannotated field can acquire its type from writes to this in the
 * constructor or a static block. Inspect source assignments before private
 * names become slot reads and before method installations are synthesized. */
static void class_field_assignments(Node *list, Node *members, PrivateSlot *slots,
                                    int is_static, int conditional, unsigned depth) {
  if (depth > 512) {
    return;
  }
  for (Node *n = list; n; n = n->next) {
    if (n->kind == N_FUNCTION) {
      continue;
    }
    if (n->kind == N_BINARY && !strcmp(n->text, "=") && n->a->kind == N_GET &&
        n->a->a->kind == N_NAME && !strcmp(n->a->a->text, "this") &&
        n->b->kind != N_NULL && n->b->kind != N_UNDEFINED) {
      const char *key = n->a->text;
      Node *field = members;
      if (key[0] == '#') {
        PrivateSlot *slot = private_find_slot(slots, key);
        field = slot && slot->is_static == is_static ? slot->member : NULL;
      } else {
        while (field && strcmp(field->text, key)) {
          field = field->next;
        }
      }
      if (field && field->annotation && (field->annotation->flags & F_OMITTED)) {
        Node *type = field->annotation;
        /* Keep the same annotation node for private bindings created earlier. */
        if (type->kind == N_TYPE_NAME) {
          if (n->b->kind == N_GET && n->b->a->kind == N_NAME &&
              !strcmp(n->b->a->text, "this") && !strcmp(n->b->text, key)) {
            source_diagnostic(
                field->source, field->name_start,
                "TS7022: '%s' is referenced in its own initializer and needs a type.",
                field->text);
            type->flags &= ~F_OMITTED;
          } else {
            type->text = NULL;
            type->kind = conditional ? N_TYPE_UNION : N_TYPE_INITIALIZER;
            if (conditional) {
              type->a = class_node(n->b, N_TYPE_INITIALIZER, NULL);
              type->a->a = n->b;
              type->b = class_node(n, N_TYPE_NAME, "undefined");
            } else {
              type->a = n->b;
            }
          }
        } else {
          Node *prior = class_node(type, type->kind, NULL);
          *prior = *type;
          type->kind = N_TYPE_UNION;
          type->a = prior;
          type->b = class_node(n->b, N_TYPE_INITIALIZER, NULL);
          type->b->a = n->b;
        }
      }
    }
    int branch = conditional || n->kind == N_IF || n->kind == N_CONDITIONAL ||
                 n->kind == N_WHILE || n->kind == N_FOR || n->kind == N_FOR_OF ||
                 n->kind == N_FOR_IN || n->kind == N_SWITCH;
    class_field_assignments(n->a, members, slots, is_static, conditional, depth + 1);
    class_field_assignments(n->b, members, slots, is_static, branch, depth + 1);
    class_field_assignments(n->c, members, slots, is_static, branch, depth + 1);
    class_field_assignments(n->d, members, slots, is_static, branch, depth + 1);
    class_field_assignments(n->items, members, slots, is_static, branch, depth + 1);
  }
}

/* A parameter property declares an instance member even in an erroneous
 * overload. Only the implementation contributes a runtime initializer. */
static Node *parameter_property(Node *param, Node *shape, Node **last, int signature) {
  if (!(param->flags & F_PARAMETER_PROPERTY)) {
    return NULL;
  }
  if (param->a->kind != N_NAME) {
    source_diagnostic(
        param->source, param->start,
        "TS1187: A parameter property may not be declared using a binding pattern.");
    return NULL;
  }
  Node *field = class_node(param, N_PROPERTY, param->a->text);
  field->name_start = param->a->start;
  unsigned modifiers = F_READONLY | F_PRIVATE | F_PROTECTED;
  field->flags = param->flags & (modifiers | F_OPTIONAL | F_PARAMETER_PROPERTY);
  field->annotation = param->annotation;
  if (signature) {
    field->flags |= F_AMBIENT;
  }
  for (Node *prior = shape->items; prior; prior = prior->next) {
    if (strcmp(prior->text, field->text)) {
      continue;
    }
    source_diagnostic(prior->source, prior->name_start,
                      "TS2300: Duplicate identifier '%s'.", prior->text);
    source_diagnostic(field->source, field->name_start,
                      "TS2300: Duplicate identifier '%s'.", field->text);
    break;
  }
  parse_append(&shape->items, last, field);
  return field;
}

static Node *class_implements_type(Parser *p) {
  Node *name = parse_heritage_type(p);
  Lexer *l = &p->lex;
  if (token_is(l, "?.")) {
    source_diagnostic(l->source, name->start,
                      "TS2500: A class can only implement an identifier/qualified-name "
                      "with optional type arguments.");
    while (token_take(l, "?.") || token_take(l, ".")) {
      parse_name(p);
    }
    name->kind = N_TYPE_OBJECT;
    name->text = NULL;
  }
  return name;
}

static const char *class_base_name(Node *base) {
  if (base->kind != N_GET) {
    return base->text;
  }
  const char *left = class_base_name(base->a);
  if (!left) {
    return NULL;
  }
  size_t length = strlen(left) + strlen(base->text) + 2;
  char *name = source_alloc(base->source->arena, length);
  snprintf(name, length, "%s.%s", left, base->text);
  return name;
}

static Node *parse_class_impl(Parser *p, int declaration, int abstract,
                              Node **allocation) {
  Lexer *l = &p->lex;
  Node *factory = make(p, N_FUNCTION);
  if (allocation) {
    *allocation = factory;
  }
  Node *evaluation = NULL, *last_evaluation = NULL;
  ClassDecorator *decorators = class_decorators(p, &evaluation, &last_evaluation);
  token_expect(l, "class");
  Node *name = NULL;
  if (declaration == 1 || (l->token.kind == TOK_NAME && !token_is(l, "extends"))) {
    if (p->strict || (p->static_block && token_is(l, "await"))) {
      parse_binding_name(p);
    }
    if (predefined_type_name(l)) {
      if (parse_keyword(l)) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: '{' expected.");
        p->syntax_error = 1;
      } else {
        source_diagnostic(l->source, l->token.start,
                          "TS2414: Class name cannot be '%s'.", l->token.text);
      }
    }
    name = make(p, N_NAME);
    name->text = parse_name(p);
  }
  factory->type_parameters = parse_type_parameters(p);
  Node *base = NULL, *parent = NULL, *base_arguments = NULL;
  Node *inline_base = NULL, *before_super = NULL, *super_branch = NULL;
  int js_class = frontend_javascript_source(l->source) && !web_script(l->source);
  int deferred_super = 0, constructor_uses_base_member = 0;
  Node *interfaces = NULL, *last_interface = NULL;
  if (!js_class && heritage_clause(l, "implements")) {
    do {
      parse_append(&interfaces, &last_interface, class_implements_type(p));
    } while (heritage_comma(l));
    if (token_is(l, "extends")) {
      source_diagnostic(l->source, l->token.start,
                        "TS1173: 'extends' clause must precede 'implements' clause.");
    }
  }
  Lexer look = *l;
  int object_base = 0;
  if (!js_class && token_take(&look, "extends") && token_is(&look, "{")) {
    unsigned braces = 0;
    do {
      if (token_is(&look, "{")) {
        braces++;
      } else if (token_is(&look, "}")) {
        braces--;
      }
      lex_next(&look);
    } while (braces && look.token.kind != TOK_END);
    object_base = token_is(&look, "{");
  }
  if ((js_class || object_base) ? token_take(l, "extends")
                                : heritage_clause(l, "extends")) {
    if (!js_class && token_is(l, "void")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
    }
    if (object_base ||
        (!js_class && (token_is(l, "[") || token_is(l, "true") ||
                       token_is(l, "false") || l->token.kind == TOK_NUMBER ||
                       l->token.kind == TOK_STRING || l->token.kind == TOK_BIGINT))) {
      Node *invalid = parse_expression(p, 15);
      source_diagnostic(l->source, invalid->start,
                        "TS2507: Type is not a constructor function type.");
    } else if (token_is(l, "null")) {
      base = make(p, N_NULL);
      lex_next(l);
    } else if (js_class &&
               (l->token.kind == TOK_NUMBER || l->token.kind == TOK_STRING ||
                l->token.kind == TOK_BIGINT || token_is(l, "true") ||
                token_is(l, "false"))) {
      base = parse_expression(p, 15);
    } else if (js_class && token_is(l, "function")) {
      base = function(p, 0, 0);
    } else if (token_is(l, "class")) {
      inline_base = parse_class_impl(p, 0, 0, &parent);
      char *key = source_alloc(l->source->arena, 48);
      snprintf(key, 48, "[[Base%zu]]", factory->start);
      base = class_node(factory, N_NAME, key);
    } else if (!js_class && !p->ambient && !token_is(l, "void")) {
      /* The extends expression may be a factory call, optional chain or
       * parenthesized expression. Type arguments without a following call
       * belong to the selected constructor, not to its factory. */
      base = parse_expression(p, 16);
      if (base->kind == N_GET && base->name_start) {
        base->start = base->name_start;
      }
      check_yield_result(p, base);
    } else if (token_take(l, "(")) {
      base = parse_expression(p, 1);
      token_expect(l, ")");
      check_yield_result(p, base);
    } else {
      base = make(p, N_NAME);
      base->text = parse_name(p);
    }
    while (base && token_take(l, ".")) {
      Node *member = make(p, N_GET);
      member->a = base;
      member->text = parse_name(p);
      base = member;
    }
  }
  if (base && base->kind == N_NAME) {
    for (Node *local = p->local_classes; local; local = local->next) {
      if (!strcmp(local->text, base->text)) {
        parent = local->a;
        break;
      }
    }
  }
  /* A parent that forwards an unknown argument list has no source-level
   * parameters to copy. Capture its constructor and inherit its signatures. */
  if (parent && !inline_base && parent->annotation && parent->annotation->c &&
      (parent->annotation->c->flags & F_FORWARD_CONSTRUCTOR)) {
    parent = NULL;
  }
  if (base && token_take(l, "<")) {
    Node *tail = NULL;
    do {
      parse_append(&base->annotation, &tail, parse_type(p));
    } while (token_take(l, ","));
    token_expect(l, ">");
  }
  if (!js_class && name && base && base->kind == N_NAME &&
      !strcmp(name->text, base->text)) {
    source_diagnostic(
        l->source, name->start,
        "TS2506: '%s' is referenced directly or indirectly in its own base expression.",
        name->text);
    base = NULL;
    parent = NULL;
  }
  /* Imported Java classes have ordinary constructors. Only host component
   * bases use the extend(initializer) convention. */
  const char *extension = strrchr(l->source->path, '.');
  int java_base = base && extension && !strcmp(extension, ".java");
  int null_base = !js_class && base && base->kind == N_NULL;
  int source_base =
      parent || java_base ||
      (!js_class && base && base->kind == N_NAME && !strcmp(base->text, "Object"));
  int element =
      base && base->text &&
      (!strcmp(base->text, "HTMLElement") || !strcmp(base->text, "HTMLButtonElement"));
  /* A TypeScript Error subclass constructs the native error and installs its
   * own members on it, as a source base does, instead of a host adapter. */
  int error_base = base && !source_base && !js_class && base->kind == N_NAME &&
                   error_constructor(base->text);
  /* Capture the value before any computed keys or static initializers.
   * Its constructor type, rather than a same-named type, determines the
   * inherited members and the implicit constructor signature. */
  int value_base = base && !source_base && !js_class && !null_base && !error_base &&
                   !element && !p->ambient && !web_script(l->source) &&
                   !imported_class_adapter(p, base);
  if (value_base) {
    char *key = source_alloc(l->source->arena, 48);
    snprintf(key, 48, "[[Base%zu]]", factory->start);
    inline_base = base;
    base = class_node(inline_base, N_NAME, key);
    base->annotation = inline_base->annotation;
    inline_base->annotation = NULL;
    source_base = 1;
  }
  Node *shape = make(p, N_TYPE_OBJECT), *properties = NULL;
  shape->name_start = name ? name->start : factory->start;
  shape->text = name ? name->text : NULL;
  shape->flags |= F_CLASS | (abstract ? F_ABSTRACT : 0) | (p->ambient ? F_AMBIENT : 0);
  /* Keep only the first clause of each kind for name resolution. */
  if (!js_class && base && heritage_comma(l)) {
    source_diagnostic(l->source, l->token.start,
                      "TS1174: Classes can only extend a single class.");
    do {
      parse_heritage_type(p);
    } while (heritage_comma(l));
  }
  while (!js_class && (token_is(l, "implements") || token_is(l, "extends"))) {
    int extends = token_is(l, "extends");
    int keep = !extends && !interfaces;
    if (!keep) {
      source_diagnostic(l->source, l->token.start,
                        extends ? "TS1172: 'extends' clause already seen."
                                : "TS1175: 'implements' clause already seen.");
    }
    if (!heritage_clause(l, extends ? "extends" : "implements")) {
      continue;
    }
    do {
      Node *type = extends ? parse_heritage_type(p) : class_implements_type(p);
      if (keep) {
        parse_append(&interfaces, &last_interface, type);
      }
    } while (heritage_comma(l));
  }
  shape->d = interfaces;
  if (value_base) {
    shape->c = class_node(base, N_TYPE_INITIALIZER, base->text);
    shape->c->flags = F_CONSTRUCT;
    shape->c->declaring_class = shape;
    shape->c->a = class_node(base, N_TYPE_QUERY, base->text);
    shape->c->a->flags = F_CONSTRUCT;
    shape->c->a->items = base->annotation;
  } else if (inline_base) {
    shape->c = parent->annotation;
  } else if (source_base || error_base || (p->ambient && base && !null_base)) {
    shape->c = class_node(base, N_TYPE_NAME, base->text);
    if (p->ambient && base->kind == N_GET) {
      shape->c->text = class_base_name(base);
      shape->c->flags |= F_CONSTRUCT;
    }
    shape->c->items = base->annotation;
    if (parent && base->annotation && !js_class) {
      /* The heritage type retains all source arguments for diagnostics.
       * Only forward a complete specialization to generated super calls. */
      Node *param = parent->type_parameters, *arg = base->annotation;
      while (param && arg) {
        param = param->next;
        arg = arg->next;
      }
      while (param && param->a) {
        param = param->next;
      }
      if (param || arg) {
        base->annotation = NULL;
      }
    }
  }
  int dynamic_base = (js_class || null_base) && base;
  if (dynamic_base && !inline_base && base->kind != N_NULL) {
    /* Evaluate heritage once, before any computed names or static fields. */
    char *key = source_alloc(l->source->arena, 48);
    snprintf(key, 48, "[[Base%zu]]", factory->start);
    inline_base = base;
    base = class_node(factory, N_NAME, key);
  }
  Node *outer_home = p->home, *instance_home = class_node(factory, N_NAME, NULL);
  Node *static_home = class_node(shape, N_NAME, NULL);
  if (!js_class && (parent || value_base) && base && base->kind == N_NAME) {
    static_home->annotation = class_node(base, N_TYPE_QUERY, "super");
  }
  Node *static_body = make(p, N_BLOCK), *static_tail = NULL;
  Node *methods = NULL, *last_method = NULL, *fields = NULL, *last_field = NULL;
  ClassInputs inputs = {0};
  ClassInputs *outer_keys = (!declaration || js_class) && p->generator &&
                                    frontend_javascript_source(l->source)
                                ? &inputs
                                : NULL;
  Node *constructor = NULL, *keys = NULL, *last_key = NULL;
  size_t constructor_start = 0;
  /* Decorate static methods, instance methods, static fields, then instance fields. */
  Node *decorations[4] = {0}, *last_decoration[4] = {0};
  Node *invalid_super = NULL;
  Node *decorated_accessors = NULL;
  Node *definitions = NULL, *last_definition = NULL;
  Node *overloads = NULL, *last_overload = NULL;
  int overload_static = 0;
  ClassMethodSignature *signatures = NULL, **signature_tail = &signatures;
  const char *previous_member = NULL;
  int member_group = 0, previous_static = 0;
  int outer_derived = p->derived, outer_namespace = p->namespace_body;
  PrivateSlot *outer_slots = p->private_slots;
  p->private_slots = NULL;
  int outer_this = p->this_type_context, outer_enum = p->enum_initializer;
  p->this_type_context = THIS_TYPE_NORMAL;
  p->enum_initializer = 0;
  p->class_depth++;
  p->derived = base != NULL;
  p->namespace_body = 0;
  int private_fields = 0;
  Node *private_methods = NULL, *last_private_method = NULL;
  Node *statics = make(p, N_OBJECT), *last_static = NULL;
  token_expect(l, "{");
  while (!token_take(l, "}")) {
    if (l->token.kind == TOK_END) {
      source_syntax_error(l->source, l->token.start, "TS1005: '}' expected.");
    }
    p->home = outer_home;
    if (token_take(l, ";")) {
      continue;
    }
    if (!js_class && (token_is(l, ",") || token_is(l, "]") || token_is(l, ")"))) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1068: Unexpected token. A constructor, method, "
                               "accessor, or property was expected.");
      p->syntax_error = 1;
      lex_next(l);
      continue;
    }
    /* A declaration starts a statement in the surrounding scope. Do not
     * consume it as a field or lose a valid method named class/var/etc. */
    if (!js_class && (token_is(l, "var") || token_is(l, "function") ||
                      token_is(l, "class") || token_is(l, "enum"))) {
      Lexer look = *l;
      lex_next(&look);
      if (look.token.kind == TOK_NAME && !look.token.line_break_before) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1068: Unexpected token. A constructor, method, "
                                 "accessor, or property was expected.");
        p->syntax_error = 1;
        break;
      }
    }
    if (!js_class && token_is(l, "@")) {
      Lexer look = *l;
      lex_next(&look);
      if (look.token.kind == TOK_NAME) {
        lex_next(&look);
        if (token_take(&look, "static") && token_is(&look, "{")) {
          source_diagnostic(l->source, l->token.start,
                            "TS1206: Decorators are not valid here.");
          lex_next(l);
          lex_next(l);
        }
      }
    }
    /* Member decorators are evaluated in the surrounding class context. */
    p->derived = outer_derived;
    ClassDecorator *element_decorators = class_decorators(p, &keys, &last_key);
    p->derived = base != NULL;
    ClassModifiers modifiers = class_modifiers(p);
    int is_static = modifiers.is_static;
    if (is_static && token_is(l, "{")) {
      if (element_decorators) {
        source_error(l->source, l->token.start, "cannot decorate a static block");
      }
      if ((!dynamic_base && base && !source_base && !error_base) || p->ambient) {
        source_error(l->source, l->token.start,
                     "expected a source class for a static block");
      }
      if (js_class || !frontend_javascript_source(l->source)) {
        p->home = static_home;
      }
      int outer_static_block = p->static_block;
      unsigned outer_loops = p->loop_depth, outer_switch = p->switch_depth;
      p->static_block = 1;
      p->loop_depth = p->switch_depth = 0;
      p->jump_depth++;
      Node *block = parse_statement(p);
      p->jump_depth--;
      p->static_block = outer_static_block;
      p->loop_depth = outer_loops;
      p->switch_depth = outer_switch;
      if (js_class) {
        /* Each static block is a distinct var scope with lexical this. */
        Node *run = class_node(block, N_EXPR, NULL);
        run->a = class_node(block, N_CALL, NULL);
        Node *scope = run->a->a = class_node(block, N_FUNCTION, NULL);
        scope->flags = F_ARROW;
        scope->a = block;
        block = run;
      }
      parse_append(&static_body->items, &static_tail, block);
      continue;
    }
    Node *member = make(p, N_PROPERTY);
    member->flags = modifiers.flags;
    int readonly = !!(member->flags & F_READONLY);
    size_t generator_start = l->token.start;
    int generator = token_take(l, "*");
    const char *accessor = member_prefix(l, "get")   ? "get"
                           : member_prefix(l, "set") ? "set"
                                                     : NULL;
    size_t member_start = l->token.start;
    /* A private auto-accessor uses the same per-instance storage as a
     * private field. Its get/set operations are lexical and unobservable. */
    Lexer auto_accessor = *l;
    int automatic = member_prefix(&auto_accessor, "accessor");
    if (automatic) {
      *l = auto_accessor;
      member->start = member_start = l->token.start;
    }
    int computed = token_is(l, "[");
    int identifier_name = l->token.kind == TOK_NAME;
    int constructor_name = token_is(l, "constructor");
    size_t hash_at = l->token.start;
    int private_name_token = token_take(l, "#");
    if (private_name_token) {
      const char *key = private_identifier(p, hash_at);
      if (!key) {
        /* A lone '#' drops this member; resynchronize before the next one. */
        if (!token_is(l, ";") && !token_is(l, "}") && l->token.kind != TOK_END &&
            !l->token.line_break_before) {
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
          p->syntax_error = 1;
        }
        continue;
      }
      member->name_start = hash_at;
      member->text = key;
      if (modifiers.access) {
        source_diagnostic(l->source, modifiers.access_start,
                          "TS18010: An accessibility modifier cannot be used with a "
                          "private identifier.");
      }
      if (modifiers.declare && !token_is(l, "(") && !token_is(l, "<")) {
        source_diagnostic(
            l->source, modifiers.declare_start,
            "TS18019: 'declare' modifier cannot be used with a private identifier.");
      }
      if (member->flags & F_ABSTRACT) {
        source_diagnostic(
            l->source, modifiers.abstract_start,
            "TS18019: 'abstract' modifier cannot be used with a private identifier.");
      }
      if (!strcmp(key, "#constructor")) {
        if (js_class) {
          source_syntax_error(l->source, hash_at,
                              "TS18012: '#constructor' is a reserved word.");
        }
        source_diagnostic(l->source, hash_at,
                          "TS18012: '#constructor' is a reserved word.");
      }
    } else {
      parse_member_name(p, member);
      computed_key_types(member->d, factory->type_parameters, 0);
      check_yield_result(p, member->d);
    }
    int index_signature = member->a && !strcmp(member->text, "[]");
    if (index_signature && is_static) {
      member->start = modifiers.start;
    }
    if (index_signature && modifiers.access) {
      source_diagnostic(
          l->source, modifiers.access_start,
          "TS1071: An accessibility modifier cannot appear on an index signature.");
    }
    if (modifiers.exported) {
      source_diagnostic(
          l->source, modifiers.export_start,
          index_signature
              ? "TS1071: 'export' modifier cannot appear on an index signature."
              : "TS1031: 'export' modifier cannot appear on class elements of this "
                "kind.");
    }
    if (token_take(l, "?")) {
      member->flags |= F_OPTIONAL;
    } else if (token_is(l, "!")) {
      if (is_static || (member->flags & F_AMBIENT) || p->ambient) {
        source_diagnostic(l->source, l->token.start,
                          "TS1255: A definite assignment assertion is not permitted in "
                          "this context.");
      }
      lex_next(l);
      member->flags |= F_DEFINITE;
      if (!token_is(l, ":")) {
        source_error(
            l->source, member->start,
            "TS1264: A definite assignment assertion requires a type annotation.");
      }
    }
    Node *missing_signatures = NULL;
    if (overloads && strcmp(overloads->text, member->text)) {
      missing_signatures = overloads;
      overloads = last_overload = NULL;
    }
    if (overloads && overload_static != is_static) {
      source_diagnostic(member->source, member->start,
                        is_static ? "TS2388: Function overload must not be static."
                                  : "TS2387: Function overload must be static.");
    }
    if (!previous_member || strcmp(previous_member, member->text) ||
        previous_static != is_static) {
      member_group++;
    }
    previous_member = member->text;
    previous_static = is_static;
    Node **members = is_static ? &statics->items : &shape->items;
    Node **last = is_static ? &last_static : &properties;
    int paired = 0;
    for (Node *item = *members; item; item = item->next) {
      if (!strcmp(item->text, member->text)) {
        /* A computed property read may invoke a getter. Evaluate each key
         * separately and check collisions after resolving its type. */
        if (item->d && member->d && member->d->kind == N_GET &&
            member->d->a->kind == N_NAME && strcmp(member->d->a->text, "Symbol")) {
          continue;
        }
        /* Define public JS accessors in source order. A later getter can
         * replace a getter, preserve a setter or supersede a data property. */
        if (accessor && item->c && (!js_class || private_name_token)) {
          /* A computed variable name is evaluated for each declaration. Two
           * occurrences need not select the same accessor at run time. */
          if (item->d && member->d && member->d->kind == N_NAME) {
            continue;
          }
          if (!private_name_token && class_accessor_kind(item, accessor)) {
            source_diagnostic(l->source, item->name_start,
                              "TS2300: Duplicate identifier '%s'.", item->text);
            source_diagnostic(l->source, member_start,
                              "TS2300: Duplicate identifier '%s'.", member->text);
            continue;
          }
          member = item;
          paired = 1;
          break;
        }
        if (!js_class && !private_name_token && (accessor || item->c)) {
          /* A field and an accessor both declare the same property. Keep
           * checking each declaration, including the field initializer. */
          source_diagnostic(l->source, item->name_start,
                            "TS2300: Duplicate identifier '%s'.", item->text);
          source_diagnostic(l->source, member_start,
                            "TS2300: Duplicate identifier '%s'.", member->text);
          continue;
        }
        if (frontend_javascript_source(l->source) && !private_name_token) {
          /* Public fields and methods are defined in source order. */
          continue;
        }
        if (!strcmp(item->text, "[]") && !item->d && !member->d) {
          /* Index signatures coexist; their duplicates are a type check. */
          continue;
        }
        if (item->annotation && item->annotation->kind == N_TYPE_FUNCTION && !item->b &&
            !item->c) {
          /* A preserved or abstract signature is not an implementation. */
          continue;
        }
        Node *item_method =
            item->b && item->b->kind == N_FUNCTION && !(item->b->flags & F_ARROW)
                ? item->b
            : item->a && item->a->kind == N_FUNCTION && !(item->a->flags & F_ARROW)
                ? item->a
                : NULL;
        if (item_method && !item->c && !accessor && strcmp(item->text, "constructor") &&
            (token_is(l, "(") || token_is(l, "<"))) {
          source_diagnostic(l->source, item->name_start,
                            "TS2393: Duplicate function implementation.");
          source_diagnostic(l->source, member_start,
                            "TS2393: Duplicate function implementation.");
          continue;
        }
        source_diagnostic(l->source, item->name_start,
                          "TS2300: Duplicate identifier '%s'.", item->text);
        source_diagnostic(l->source, member_start, "TS2300: Duplicate identifier '%s'.",
                          member->text);
      }
    }
    if (js_class || !frontend_javascript_source(l->source)) {
      p->home = is_static ? static_home : instance_home;
    } else {
      p->home = NULL;
    }
    int is_method = token_is(l, "(") || token_is(l, "<");
    if (!is_method && constructor_name && !accessor && !automatic) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: '(' expected.");
      p->syntax_error = 1;
    }
    if (is_method) {
      member->flags |= F_METHOD_NAME;
    }
    if ((member->flags & F_ABSTRACT) && !abstract) {
      source_diagnostic(
          l->source, modifiers.abstract_start,
          is_method
              ? "TS1244: Abstract methods can only appear within an abstract class."
              : "TS1253: Abstract properties can only appear within an abstract "
                "class.");
    }
    if (is_method && modifiers.declare) {
      source_diagnostic(
          l->source, modifiers.declare_start,
          "TS1031: 'declare' modifier cannot appear on class elements of this kind.");
    }
    if ((member->flags & F_ASYNC) && (accessor || !is_method)) {
      source_diagnostic(l->source, modifiers.async_start,
                        "TS1042: 'async' modifier cannot be used here.");
    }
    if (automatic && readonly) {
      source_diagnostic(
          l->source, member_start,
          "TS1243: 'accessor' modifier cannot be used with 'readonly' modifier.");
    }
    if (missing_signatures && !is_method) {
      class_missing_implementation(missing_signatures, NULL);
      class_preserve_signatures(missing_signatures, signatures, shape, statics,
                                &properties, &last_static);
    }
    if (!js_class && !is_method && member->d && member->d->kind != N_NAME &&
        member->d->kind != N_GET && member->d->kind != N_INDEX) {
      source_diagnostic(
          member->source, member->name_start,
          "TS1166: A computed property name in a class property declaration "
          "must have a simple literal type or a unique symbol type.");
    }
    if (automatic && is_method) {
      source_error(l->source, member->start, "an auto-accessor must be a field");
    }
    if (is_method) {
      if (readonly) {
        source_diagnostic(
            l->source, modifiers.readonly_start,
            "TS1024: 'readonly' modifier can only appear on a property declaration or "
            "index signature.");
      }
      Node *method = class_node(member, N_FUNCTION, NULL);
      method->flags |= member->flags & (F_ASYNC | F_METHOD_NAME);
      Lexer type_start = *l;
      method->type_parameters = parse_type_parameters(p);
      int is_constructor = !accessor && !computed && !(js_class && is_static) &&
                           !strcmp(member->text, "constructor");
      if (is_constructor) {
        shape->flags |= member->flags & (F_PRIVATE | F_PROTECTED);
      }
      if (is_constructor && token_take(&type_start, "<")) {
        source_diagnostic(
            l->source, type_start.token.start,
            "TS1092: Type parameters cannot appear on a constructor declaration.");
      }
      if (is_constructor && (member->flags & F_ABSTRACT)) {
        source_diagnostic(l->source, modifiers.start,
                          "TS1242: 'abstract' modifier cannot appear here.");
      }
      if (element_decorators && is_constructor && !js_class) {
        source_diagnostic(l->source, element_decorators->start,
                          "TS1206: Decorators are not valid here.");
      }
      if (js_class && element_decorators &&
          (is_constructor || private_name_token || accessor)) {
        source_error(l->source, member->start, "unsupported decorated class member");
      }
      if (is_constructor && is_static) {
        source_diagnostic(
            l->source, modifiers.start,
            "TS1089: 'static' modifier cannot appear on a constructor declaration.");
      }
      if (is_constructor && generator) {
        if (js_class) {
          source_syntax_error(l->source, member->name_start,
                              "TS1368: Class constructor may not be a generator.");
        }
        source_diagnostic(l->source, member->name_start,
                          "TS1368: Class constructor may not be a generator.");
        p->syntax_error = 1;
      }
      method->items = is_constructor ? parse_constructor_parameters(p)
                                     : function_parameters(p, method, generator);
      if (!js_class && token_is(l, "?")) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1144: '{' or ';' expected.");
        p->syntax_error = 1;
        lex_next(l);
        if (token_is(l, ":")) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1068: Unexpected token. A constructor, method, "
                                   "accessor, or property was expected.");
        }
      }
      if (element) {
        element_parameters(member, method->items);
      }
      if (token_take(l, ":")) {
        method->annotation = parse_type(p);
      }
      if (accessor) {
        if (!computed && !is_static && !strcmp(member->text, "constructor")) {
          if (js_class) {
            source_syntax_error(l->source, member_start,
                                "A class constructor cannot be an accessor.");
          }
          source_diagnostic(l->source, member_start,
                            "TS1341: Class constructor may not be an accessor.");
        }
        parse_check_accessor(method, member_start, !strcmp(accessor, "set"));
        if (!strcmp(accessor, "set")) {
          method->annotation = NULL;
        }
      } else if (is_constructor && method->annotation) {
        source_diagnostic(
            l->source, method->annotation->start,
            "TS1093: Type annotation cannot appear on a constructor declaration.");
        method->annotation = NULL;
      }
      if (missing_signatures) {
        class_missing_implementation(
            missing_signatures,
            token_is(l, "{") && !is_constructor && !accessor ? member : NULL);
        class_preserve_signatures(missing_signatures, signatures, shape, statics,
                                  &properties, &last_static);
      }
      if (!accessor && !is_constructor) {
        ClassMethodSignature *sig = source_alloc(l->source->arena, sizeof *sig);
        sig->member = member;
        sig->group = member_group;
        sig->implementation = token_is(l, "{");
        sig->is_static = is_static;
        *signature_tail = sig;
        signature_tail = &sig->next;
      }
      if (!token_is(l, "{")) {
        parse_semicolon(p);
        if (generator) {
          source_diagnostic(
              l->source, generator_start,
              p->ambient || (member->flags & F_AMBIENT)
                  ? "TS1221: Generators are not allowed in an ambient context."
                  : "TS1222: An overload signature cannot be declared as a generator.");
        }
        signature_parameters(method->items, 0);
        if (is_constructor) {
          for (Node *param = method->items; param; param = param->next) {
            parameter_property(param, shape, &properties, 1);
          }
        }
        method->kind = N_TYPE_FUNCTION;
        method->a = method->annotation;
        method->annotation = NULL;
        member->annotation = method;
        if (!(member->flags & (F_AMBIENT | F_ABSTRACT))) {
          parse_append(&overloads, &last_overload, member);
          overload_static = is_static;
          continue;
        }
        if (is_constructor) {
          factory->items = method->items;
          continue;
        }
        if (overloads && (member->flags & F_ABSTRACT)) {
          class_preserve_signatures(overloads, signatures, shape, statics, &properties,
                                    &last_static);
          overloads = last_overload = NULL;
        }
        if (modifiers.declare && !p->ambient) {
          if (!private_name_token && !accessor && !method->a) {
            source_diagnostic(
                l->source, member->start,
                "TS7010: '%s' lacks a return-type annotation and implicitly has "
                "an 'any' return type.",
                member->text);
          }
          /* This method declaration was already rejected at 'declare'. */
          continue;
        }
        if (accessor) {
          if (!strcmp(accessor, "get") && !method->a) {
            source_diagnostic(l->source, member->name_start,
                              "TS7033: Property lacks a type annotation and its get "
                              "accessor lacks a return-type annotation.");
          }
          Node *type = !strcmp(accessor, "get") ? method->a
                       : method->items          ? method->items->annotation
                                                : NULL;
          if (type || !paired) {
            member->annotation = type ? type : class_node(member, N_TYPE_NAME, "any");
          }
          member->c = class_node(member, N_EMPTY, NULL);
          if (!paired) {
            parse_append(members, last, member);
          }
          continue;
        }
        /* An earlier instance field can have a definite-assignment error.
         * Leave that ordering to check_class_fields. An initial abstract
         * signature must still be checked before parsing later overloads. */
        if (!method->a && !(p->ambient && (member->flags & F_PRIVATE)) &&
            (p->ambient || is_static || (member->flags & F_AMBIENT) ||
             ((member->flags & F_ABSTRACT) && !shape->items))) {
          source_diagnostic(
              l->source, member->start,
              "TS7010: '%s' lacks a return-type annotation and implicitly has "
              "an 'any' return type.",
              member->text);
        }
        if (!method->a) {
          /* Check implicit return types with the other members in declaration
           * order, after earlier fields have been checked for initialization. */
          method->a = class_node(member, N_TYPE_NAME, "any");
          method->a->flags |= F_OMITTED;
        }
        parse_append(members, last, member);
        continue;
      }
      if ((member->flags & (F_AMBIENT | F_ABSTRACT)) &&
          (!modifiers.declare || (!is_constructor && !accessor))) {
        source_diagnostic(
            l->source,
            (member->flags & F_AMBIENT) ? l->token.start
            : is_constructor            ? modifiers.start
            : accessor                  ? member_start
                                        : member->start,
            is_constructor && (member->flags & F_ABSTRACT)
                ? "TS1242: 'abstract' modifier cannot appear here."
            : accessor && (member->flags & F_ABSTRACT)
                ? "TS1318: An abstract accessor cannot have an implementation."
            : member->flags & F_ABSTRACT
                ? "TS1245: An abstract method cannot have an implementation."
                : "TS1183: An implementation cannot be declared in ambient contexts.");
      }
      if (p->ambient && accessor && !strcmp(accessor, "set") && !paired &&
          (!method->items || !method->items->annotation)) {
        /* The ambient class has no executable factory to check later. */
        source_diagnostic(l->source, member_start,
                          "TS7032: Setter '%s' implicitly has an 'any' type.",
                          member->text);
        signature_parameters(method->items, 0);
      }
      if (is_constructor && !frontend_javascript_source(l->source)) {
        for (Node *param = method->items; param; param = param->next) {
          if (!param->annotation && !param->b && param->a->kind == N_NAME &&
              !(param->flags & F_REST)) {
            source_diagnostic(l->source, param->start,
                              "TS7006: Parameter '%s' implicitly has an 'any' type.",
                              param->a->text);
            /* A constructor may be inlined into a derived class. Carry its
             * implicit type into the generated factory and report it once. */
            param->annotation = source_node(param->source, N_TYPE_NAME, param->start);
            param->annotation->text = "any";
          }
        }
      }
      if (overloads) {
        for (Node *sig = overloads; sig; sig = sig->next) {
          if (!is_constructor && !sig->annotation->a) {
            source_diagnostic(
                l->source, sig->start,
                "TS7010: '%s' lacks a return-type annotation and implicitly "
                "has an 'any' return type.",
                sig->text);
            sig->annotation->a = class_node(sig, N_TYPE_NAME, "any");
          }
        }
        method->c = overloads;
        overloads = last_overload = NULL;
      }
      Node *outer = p->constructor;
      p->constructor = is_constructor ? factory : NULL;
      method->a = function_body(p, method, generator, 0);
      p->constructor = outer;
      if (accessor && !strcmp(accessor, "get") &&
          !frontend_javascript_source(l->source)) {
        method->flags |= F_GETTER;
        method->name_start = member_start;
      }
      if (generator) {
        generator_body(method);
      }
      Node *replacement = NULL;
      if (accessor && element_decorators) {
        int phase = !is_static;
        replacement = class_node(member, N_BIND, NULL);
        replacement->next = decorated_accessors;
        decorated_accessors = replacement;
        replacement->b = apply_decorators(
            element_decorators, member, !strcmp(accessor, "get") ? "getter" : "setter",
            is_static, method, &decorations[phase], &last_decoration[phase]);
      }
      if (private_name_token && accessor && !p->ambient) {
        PrivateSlot *slot = private_slot(p, member->text);
        if (slot->member && (!slot->member->c || slot->is_static != is_static ||
                             class_accessor_kind(slot->member, accessor))) {
          private_duplicate(slot->member, member, slot->is_static != is_static, 0);
          continue;
        }
        if (!slot->member) {
          slot->member = member;
          slot->is_static = is_static;
          slot->shared = 1;
          private_fields |= !is_static;
          member->c = class_node(member, N_OBJECT, NULL);
          slot->binding = class_node(member, N_EMPTY, NULL);
          if (is_static) {
            parse_append(&static_body->items, &static_tail, slot->binding);
          } else if (js_class) {
            parse_append(&private_methods, &last_private_method, slot->binding);
          } else {
            parse_append(&methods, &last_method, slot->binding);
          }
        }
        class_accessor(slot->member, accessor, method);
        if (replacement) {
          replacement->a = slot->member->c->items;
        }
        continue;
      }
      if (accessor) {
        if (!paired) {
          if (member->d) {
            parse_append(&keys, &last_key, class_key_binding(member, outer_keys));
          }
          Node *definition = accessor_definition(member);
          if (is_static && decorators) {
            parse_append(&definitions, &last_definition, definition);
          } else if (is_static) {
            parse_append(&static_body->items, &static_tail, definition);
          } else {
            parse_append(&methods, &last_method, definition);
          }
          parse_append(members, last, member);
        }
        class_accessor(member, accessor, method);
        if (replacement) {
          replacement->a = member->c->items;
        }
        if (js_class && is_static) {
          class_method_receiver(method);
        }
        continue;
      }
      if (is_constructor) {
        if (constructor) {
          if (js_class) {
            source_syntax_error(l->source, member_start,
                                "A class may only have one constructor.");
          }
          source_diagnostic(l->source, constructor_start,
                            "TS2392: Multiple constructor implementations are not "
                            "allowed.");
          source_diagnostic(
              l->source, member->start,
              "TS2392: Multiple constructor implementations are not allowed.");
          continue;
        }
        if (dynamic_base) {
          if (null_base) {
            /* A null heritage has no base constructor. It may return an
             * object explicitly, and TypeScript does not require super(). */
            ConstructorFlow flow = {
                .initialized = 1, .null_base = 1, .base_type = shape};
            for (Node *param = method->items; param; param = param->next) {
              constructor_flow(param->b, &flow, 0, 0);
            }
            constructor_flow(method->a, &flow, 0, 0);
          }
          deferred_super = !null_base;
        } else if (base) {
          /* A source base receives the super arguments. Host adapters own
           * construction and require a leading, argument-free super(). */
          int check_receiver = !java_base && !frontend_javascript_source(l->source);
          ConstructorFlow flow = {
              .base_type = shape->c,
              .base = source_base && base->kind == N_NAME ? base : NULL,
              .forward_target = parent && (parent->flags & F_NEW_TARGET)};
          if (check_receiver) {
            for (Node *param = method->items; param; param = param->next) {
              constructor_flow(param->b, &flow, 0, 0);
            }
            constructor_flow(method->a, &flow, 0, 0);
            constructor_uses_base_member = flow.uses_base_member;
            if (!flow.called) {
              source_diagnostic(l->source, member_start,
                                "TS2377: Constructors for derived classes must contain "
                                "a 'super' call.");
            }
          }
          Node **slot = &method->a->items;
          Node *call = NULL, *binding = NULL;
          while (*slot) {
            Node *stmt = *slot;
            if (stmt->kind == N_EXPR && (call = single_super_call(stmt))) {
              break;
            }
            if (!check_receiver || !(source_base || error_base)) {
              break;
            }
            if ((call = single_super_call(stmt))) {
              break;
            }
            if (stmt->kind == N_VARIABLES && stmt->items && !stmt->items->next &&
                (call = single_super_call(stmt->items->b))) {
              binding = stmt;
              break;
            }
            Node *branch = stmt->kind == N_EXPR ? stmt->a : stmt;
            if ((branch->kind == N_IF || branch->kind == N_CONDITIONAL) &&
                single_super_call(branch->b) && single_super_call(branch->c)) {
              super_branch = branch;
              call = single_super_call(branch->b);
              break;
            }
            slot = &(*slot)->next;
          }
          if (call && (source_base || error_base || (!method->items && !call->items))) {
            /* Keep local declarations and side effects in source order. The
             * base arguments can refer to bindings in this prefix. */
            base_arguments = call->items;
            Node *after = (*slot)->next;
            if (binding) {
              /* The initialized receiver is the runtime result of a super
               * expression. Its public TypeScript type is void. */
              Node *value = class_node(call, N_CAST, "as");
              value->annotation = class_node(call, N_TYPE_NAME, "void");
              value->a = class_node(call, N_NAME, "this");
              binding->items->b = value;
              after = binding;
            }
            *slot = NULL;
            before_super = method->a->items;
            method->a->items = after;
          } else if (!java_base && !(check_receiver && !flow.called)) {
            /* Finish collecting the class's declaration diagnostics before
             * rejecting a super call we cannot lower. */
            invalid_super = member;
          }
          /* A Java constructor without an explicit invocation calls super(). */
        }
        if (!constructor) {
          constructor_start = member_start;
        }
        constructor = method->a;
        factory->items = method->items;
        factory->c = method->c; /* Public overloads of the lowered constructor. */
        for (Node *param = method->items; param; param = param->next) {
          Node *field = parameter_property(param, shape, &properties, 0);
          if (!field) {
            continue;
          }
          field->b = class_node(param, N_NAME, field->text);
          Node *init = class_initializer(field, field->b);
          init->flags |= F_PARAMETER_PROPERTY;
          parse_append(&fields, &last_field, init);
        }
        continue;
      }
      member->b = method;
    } else {
      if (accessor || generator) {
        source_syntax_error(l->source, l->token.start, "TS1005: '(' expected.");
      }
      if (!computed && !strcmp(member->text, "constructor")) {
        source_error(l->source, member->start,
                     "TS18006: Classes may not have a field named 'constructor'.");
      }
      if (token_take(l, ":")) {
        member->annotation = parse_type(p);
      }
      if (token_take(l, "=")) {
        if (member->flags & (F_AMBIENT | F_DEFINITE)) {
          source_diagnostic(
              l->source, member->flags & F_AMBIENT ? l->token.start : member->start,
              member->flags & F_DEFINITE
                  ? "TS1263: An initialized property cannot have a definite assignment "
                    "assertion."
                  : "TS1039: Initializers are not allowed in ambient contexts.");
        }
        if (member->flags & F_ABSTRACT) {
          source_diagnostic(l->source, member->name_start,
                            "TS1267: Property cannot have an initializer because it is "
                            "marked abstract.");
        }
        int yield_scope = p->yield_scope;
        int outer_static = p->static_block;
        p->yield_scope = YIELD_FIELD;
        p->static_block = 0;
        member->b = parse_expression(p, 2);
        p->static_block = outer_static;
        p->yield_scope = yield_scope;
      } else if (js_class) {
        member->b = class_node(member, N_UNDEFINED, NULL);
      } else if (!member->annotation && !frontend_javascript_source(l->source)) {
        /* Resolve implicit types after the member list is complete. An
         * accessor may supply a type to an earlier field of the same name. */
        member->annotation = class_node(member, N_TYPE_NAME, "any");
        member->annotation->flags |= F_OMITTED;
      }
      /* An unmatched list delimiter ends a malformed field. Preserve
       * subsequent member starts and let the class body recover on its own. */
      if (!js_class && (token_is(l, ",") || token_is(l, "]") || token_is(l, ")"))) {
        if (identifier_name && !member->b && member->annotation &&
            (member->annotation->flags & F_OMITTED)) {
          source_syntax_diagnostic(l->source, member->name_start,
                                   "TS1434: Unexpected keyword or identifier.");
          p->syntax_error = 1;
        } else {
          parse_expected(p, ";");
          lex_next(l);
        }
        continue;
      }
      if (!js_class && !index_signature && member->annotation && !member->b &&
          !l->token.line_break_before && !token_is(l, ";") && !token_is(l, "}") &&
          l->token.kind != TOK_END) {
        if (token_is(l, "(")) {
          source_syntax_diagnostic(
              l->source, l->token.start,
              "TS1441: Cannot start a function call in a type annotation.");
          p->syntax_error = 1;
          lex_next(l);
          if (token_is(l, ")")) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1068: Unexpected token. A constructor, method, "
                                     "accessor, or property was expected.");
          }
          call_arguments(p, make(p, N_CALL));
        } else {
          source_syntax_error(l->source, l->token.start,
                              "TS1442: Expected '=' for property initializer.");
        }
      }
      parse_semicolon(p);
      /* An initializer can absorb the next computed key as an index and
       * call. The following block then belongs to the enclosing statement
       * list. Leave its braces for that parser to recover independently. */
      if (!js_class && member->b && token_is(l, "{")) {
        if (l->token.line_break_before) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1068: Unexpected token. A constructor, method, "
                                   "accessor, or property was expected.");
          p->syntax_error = 1;
        }
        break;
      }
    }
    if (member->d && !(member->flags & (F_AMBIENT | F_ABSTRACT))) {
      parse_append(&keys, &last_key, class_key_binding(member, outer_keys));
    }
    if (element_decorators && (!automatic || js_class)) {
      if (js_class && (automatic || private_name_token)) {
        source_error(l->source, member->start, "unsupported decorated class field");
      }
      if (is_method) {
        class_method_receiver(member->b);
      } else if (!member->b) {
        member->b = class_node(member, N_UNDEFINED, NULL);
      }
      int phase = (is_method ? 0 : 2) + !is_static;
      member->b = apply_decorators(element_decorators, member,
                                   is_method ? "method" : "field", is_static, member->b,
                                   &decorations[phase], &last_decoration[phase]);
    }
    if (automatic && (!private_name_token || element_decorators)) {
      Node *definition = auto_accessor_definition(
          p, member, is_static, is_static ? &static_body->items : &fields,
          is_static ? &static_tail : &last_field, element_decorators,
          &decorations[!is_static], &last_decoration[!is_static]);
      if (private_name_token) {
        PrivateSlot *slot = private_slot(p, member->text);
        if (slot->member) {
          private_duplicate(slot->member, member, slot->is_static != is_static, 0);
          continue;
        }
        private_fields |= !is_static;
        slot->member = member;
        slot->is_static = is_static;
        slot->shared = 1;
        slot->binding = class_node(member, N_EMPTY, NULL);
        parse_append(is_static ? &static_body->items : &methods,
                     is_static ? &static_tail : &last_method, slot->binding);
        continue;
      }
      if (js_class) {
        class_definition_target(definition, is_static);
        parse_append(&definitions, &last_definition, definition);
      } else {
        parse_append(is_static ? &static_body->items : &methods,
                     is_static ? &static_tail : &last_method, definition);
      }
      parse_append(members, last, member);
      continue;
    }
    if (private_name_token && !p->ambient) {
      private_fields |= !is_static;
      Node *binding =
          class_binding(class_node(member, N_NAME, member->text), member->b);
      PrivateSlot *slot = private_slot(p, member->text);
      if (slot->member) {
        private_duplicate(slot->member, member, slot->is_static != is_static,
                          slot->is_method && is_method);
        continue;
      }
      slot->member = member;
      slot->binding = binding;
      slot->is_static = is_static;
      slot->is_method = is_method;
      binding->flags = readonly && member->b ? F_CONST : 0;
      binding->items->annotation = member->annotation;
      if (is_static) {
        parse_append(&static_body->items, &static_tail, binding);
      } else if (js_class && is_method) {
        parse_append(&private_methods, &last_private_method, binding);
      } else if (is_method) {
        parse_append(&methods, &last_method, binding);
      } else {
        parse_append(&fields, &last_field, binding);
      }
      continue;
    }
    if (js_class && is_method && (decorators || element_decorators)) {
      Node *definition = class_node(member, N_EXPR, NULL);
      definition->a = class_method_definition(member, member->b);
      class_definition_target(definition, is_static);
      parse_append(&definitions, &last_definition, definition);
    } else if (is_static && !index_signature) {
      member->a = member->b;
      member->b = NULL;
      if (member->a && (dynamic_base || !base || source_base || error_base)) {
        Node *init = class_initializer(member, member->a);
        if (js_class && is_method) {
          init->a = class_method_definition(member, member->a);
        }
        parse_append(&static_body->items, &static_tail, init);
      }
    } else if (member->b) {
      Node *init = class_initializer(member, member->b);
      if (is_method) {
        parse_append(&methods, &last_method, init);
      } else {
        parse_append(&fields, &last_field, init);
      }
    }
    parse_append(members, last, member);
  }
  p->home = outer_home;
  if (overloads) {
    class_missing_implementation(overloads, NULL);
    class_preserve_signatures(overloads, signatures, shape, statics, &properties,
                              &last_static);
  }
  class_overload_modifiers(signatures);
  class_abstract_overloads(signatures);
  if (!js_class) {
    class_field_assignments(constructor, shape->items, p->private_slots, 0, 0, 0);
    for (Node *block = static_body->items; block; block = block->next) {
      if (block->kind == N_BLOCK) {
        class_field_assignments(block->items, statics->items, p->private_slots, 1, 0,
                                0);
      }
    }
    for (PrivateSlot *slot = p->private_slots; slot; slot = slot->next) {
      Node *field = slot->member;
      if (field && field->annotation && field->annotation->kind == N_TYPE_NAME &&
          (field->annotation->flags & F_OMITTED) && strncmp(slot->name, "#[[", 3)) {
        source_diagnostic(l->source, field->name_start,
                          "TS7008: Member '%s' implicitly has an 'any' type.",
                          field->text);
      }
    }
  }
  for (int is_static = 0; is_static < 2; is_static++) {
    for (Node *member = is_static ? statics->items : shape->items; member;
         member = member->next) {
      if (member->flags & (F_PRIVATE | F_PROTECTED)) {
        member->declaring_class = shape;
      }
      if (!js_class && member->annotation && member->annotation->kind == N_TYPE_NAME &&
          (member->annotation->flags & F_OMITTED)) {
        Node *owner = member;
        for (Node *other = is_static ? statics->items : shape->items; other;
             other = other->next) {
          if (!strcmp(member->text, other->text) &&
              (other->c || other->start < owner->start)) {
            owner = other;
            if (other->c) {
              break;
            }
          }
        }
        if (owner == member) {
          source_diagnostic(l->source, member->name_start,
                            "TS7008: Member '%s' implicitly has an 'any' type.",
                            member->text);
        }
      }
      pair_accessor_types(member, is_static);
    }
  }
  if (invalid_super) {
    source_error(
        l->source, invalid_super->start,
        "expected a compatible top-level super() call in the derived constructor");
  }
  PrivateSlot *slots = p->private_slots;
  p->private_slots = outer_slots;
  if (!p->ambient) {
    if (!js_class) {
      for (Node *field = shape->items; field; field = field->next) {
        class_field_reads(field->b, shape->items, NULL, field, 0);
      }
      for (Node *field = statics->items; field; field = field->next) {
        class_field_reads(field->a, statics->items, name, field, 0);
      }
      for (Node *block = static_body->items; block; block = block->next) {
        if (block->kind == N_BLOCK) {
          class_field_reads(block->items, statics->items, name, NULL, 0);
        }
      }
      /* Keep lexical private declarations separate from public properties.
       * They never become ordinary keys or affect runtime field storage. */
      for (PrivateSlot *slot = slots; slot; slot = slot->next) {
        if (slot->member) {
          Node *key = class_node(slot->member, N_NAME, slot->name);
          key->declaring_class = strncmp(slot->name, "#[[", 3) ? shape : NULL;
          key->flags = slot->is_static ? F_CONSTRUCT : 0;
          Node *member = slot->member;
          member->declaring_class = shape;
          pair_accessor_types(member, slot->is_static);
          if (!slot->is_static && !member->b && !member->c &&
              !(member->flags & (F_DEFINITE | F_OPTIONAL | F_AMBIENT | F_ABSTRACT))) {
            key->annotation = member->annotation;
          }
          key->next = shape->b;
          shape->b = key;
        }
      }
    }
    /* Pair the original accessor signatures before installing the runtime
     * replacements in their descriptors, in either declaration order. */
    for (Node *r = decorated_accessors; r; r = r->next) {
      if (r->a) {
        Node *method = r->a->a;
        if (!js_class) {
          class_method_receiver(method);
        }
        r->a->a = r->b;
      }
    }
    if (!js_class && slots) {
      private_field_cycles(slots);
      private_before_init(p, slots, fields, 0);
      private_before_init(p, slots, static_body->items, 1);
    }
    Node *static_uses = NULL;
    if (!js_class && slots) {
      static_uses = private_static_accesses(statics->items, NULL);
      static_uses = private_static_accesses(static_body->items, static_uses);
      static_uses = private_static_accesses(decorations[0], static_uses);
    }
    private_finish(p, slots, &keys, &last_key, js_class, name, static_uses);
    /* A superclass can return an already branded object. Private methods
     * and accessor pairs are installed before the first field initializer. */
    if (js_class && base && private_methods) {
      const char *brand = "[[PrivateMethods]]";
      Node *create = class_node(factory, N_CALL, NULL);
      create->flags = F_CONSTRUCT;
      create->a = class_node(factory, N_NAME, "WeakSet");
      parse_append(&keys, &last_key,
                   class_binding(class_node(factory, N_NAME, brand), create));
      Node *has =
          class_call(factory, brand, "has", class_node(factory, N_NAME, "this"));
      Node *guard = class_guard(factory, has, "TypeError");
      Node *add = guard->next = class_node(factory, N_EXPR, NULL);
      add->a = class_call(factory, brand, "add", class_node(factory, N_NAME, "this"));
      add->next = private_methods;
      private_methods = guard;
    }
  }
  p->class_depth--;
  p->this_type_context = outer_this;
  p->enum_initializer = outer_enum;
  p->derived = outer_derived;
  p->namespace_body = outer_namespace;
  if (p->ambient) {
    if (!name) {
      source_syntax_error(l->source, factory->start, "TS1003: Identifier expected.");
    }
    Node *instance = class_node(name, N_TYPE, name->text);
    instance->annotation = shape;
    instance->type_parameters = factory->type_parameters;
    instance->flags = F_AMBIENT | F_TEMPLATE;
    statics->kind = N_TYPE_OBJECT;
    statics->declaring_class = shape;
    Node *construct = statics->a = class_node(name, N_TYPE_FUNCTION, NULL);
    construct->flags = F_CONSTRUCT | (shape->flags & F_ABSTRACT);
    construct->type_parameters = factory->type_parameters;
    construct->items = factory->items;
    construct->a = class_node(name, N_TYPE_NAME, name->text);
    Node **argument = &construct->a->items;
    for (Node *param = factory->type_parameters; param; param = param->next) {
      *argument = class_node(param, N_TYPE_NAME, param->text);
      argument = &(*argument)->next;
    }
    Node *binding = ambient_binding(name, statics);
    binding->next = instance;
    if (declaration) {
      factory->flags |= F_CLASS;
      factory->annotation = shape;
      Node *local = class_node(name, N_NAME, name->text);
      local->a = factory;
      local->next = p->local_classes;
      p->local_classes = local;
    }
    return binding;
  }
  /* A field is evaluated on the new instance, but its free names belong to
   * the class definition. Parameter properties intentionally read arguments. */
  for (Node *init = fields; init; init = init->next) {
    if (!(init->flags & F_PARAMETER_PROPERTY)) {
      init->declaring_class = factory;
    }
  }
  Node *body = factory->a = class_node(factory, N_BLOCK, NULL), *tail = NULL;
  parse_append(&body->items, &tail, before_super);
  Node *value = factory;
  /* A source class already has an allocation function. Imported component
   * bases and HTML elements supply their own extend adapter instead. */
  int adapter = base && !source_base && !dynamic_base && !error_base;
  char *brand = NULL;
  if (!js_class && !adapter && !null_base) {
    brand = source_alloc(l->source->arena, 48);
    snprintf(brand, 48, "[[Brand%zu]]", factory->start);
  }
  if (dynamic_base && !constructor && !null_base) {
    factory->items = base_parameters(factory);
  }
  if ((js_class || null_base || declaration == OPTIONAL_DECLARATION_NAME) && !name) {
    char *key = source_alloc(l->source->arena, 48);
    snprintf(key, 48, "[[Class%zu]]", factory->start);
    name = class_node(factory, N_NAME, key);
  }
  Node *decorated = NULL;
  if (!js_class) {
    for (int phase = 0; phase < 4; phase++) {
      parse_append(&keys, &last_key, decorations[phase]);
    }
  }
  if (js_class) {
    factory->text = name->text;
    if (base && base->kind != N_NULL) {
      /* Check [[Construct]] and get the prototype once, before any computed
       * names run. A computed base may evaluate to null, like extends null. */
      Node *prototype;
      if (inputs.args && inline_base) {
        Node *argument = class_node(base, N_UNARY, "[[ClassHeritage]]");
        argument->a = inline_base;
        argument->next = inputs.args;
        inputs.args = argument;
        Node *param = class_node(base, N_PARAM, NULL);
        param->a = class_node(base, N_NAME, "[[Heritage]]");
        param->annotation = class_node(base, N_TYPE_NAME, "any");
        param->next = inputs.params;
        inputs.params = param;
        inline_base = heritage_part(base, 0);
        prototype = heritage_part(base, 1);
      } else {
        prototype = class_node(base, N_UNARY, "[[ClassPrototype]]");
        prototype->a = class_node(base, N_NAME, base->text);
      }
      Node *heritage =
          class_binding(class_node(base, N_NAME, "[[BasePrototype]]"), prototype);
      heritage->next = keys;
      keys = heritage;
      if (!last_key) {
        last_key = heritage;
      }
      Node *link = class_node(name, N_EXPR, NULL);
      link->a = class_call(name, "Object", "setPrototypeOf",
                           class_node(name, N_NAME, name->text));
      link->a->items->next = class_node(base, N_NAME, base->text);
      Node *derived = class_node(base, N_IF, NULL);
      derived->a = class_node(base, N_BINARY, "!==");
      derived->a->a = class_node(base, N_NAME, base->text);
      derived->a->b = class_node(base, N_NULL, NULL);
      derived->b = link;
      parse_append(&keys, &last_key, derived);
    }
    if (instance_home->text) {
      parse_append(&keys, &last_key,
                   class_binding(instance_home, class_prototype(name)));
    }
    if (static_home->text) {
      parse_append(&keys, &last_key,
                   class_binding(static_home, class_node(name, N_NAME, name->text)));
    }
    for (int phase = 0; phase < 4; phase++) {
      parse_append(&keys, &last_key, decorations[phase]);
    }
    if (base || methods) {
      parse_append(&keys, &last_key,
                   class_prototype_body(name, base, shape, methods, NULL));
    }
    /* Public methods are shared. Only private elements are installed on
     * each receiver before its field initializers run. */
    methods = private_methods;
    last_method = last_private_method;
    if (definitions) {
      /* Class decorators see descriptors before static fields run. */
      Node *block = class_node(name, N_BLOCK, NULL);
      block->items = class_binding(class_node(name, N_NAME, "this"),
                                   class_node(name, N_NAME, name->text));
      block->items->next = definitions;
      parse_append(&keys, &last_key, block);
    }
    if (decorators) {
      decorated =
          apply_decorators(decorators, name, "class", 0,
                           class_node(name, N_NAME, name->text), &keys, &last_key);
    }
  }
  if (!js_class && parent && !java_base && !constructor) {
    Node *param_tail = NULL, *arg_tail = NULL;
    size_t index = 0;
    for (Node *param = parent->items; param; param = param->next, index++) {
      if (param->a->kind == N_NAME && !strcmp(param->a->text, "[[NewTarget]]")) {
        break;
      }
      /* A default derived constructor forwards the original argument, even
       * when the base constructor itself uses a destructuring pattern. */
      char *argument = source_alloc(l->source->arena, 48);
      snprintf(argument, 48, "[[BaseArgument%zu]]", index);
      Node *copy = inherited_parameter(base, param, index, 0);
      copy->a = class_node(param, N_NAME, argument);
      Node *forward = class_node(param, N_NAME, argument);
      if (copy->flags & F_REST) {
        Node *spread = class_node(param, N_EMPTY, NULL);
        spread->flags = F_SPREAD;
        spread->a = forward;
        forward = spread;
      }
      parse_append(&factory->items, &param_tail, copy);
      parse_append(&base_arguments, &arg_tail, forward);
    }
    /* Each inherited public signature returns the derived instance. Resolve
     * its parameter types through the base's actual type arguments. */
    Node *last = NULL;
    size_t signature = 0;
    for (Node *part = parent->c; part; part = part->next) {
      Node *member = class_node(part, N_PROPERTY, part->text);
      Node *sig = member->annotation = class_node(part, N_TYPE_FUNCTION, NULL);
      Node *end = NULL;
      signature++;
      index = 0;
      for (Node *param = part->annotation->items; param; param = param->next) {
        Node *copy = inherited_parameter(base, param, index++, signature);
        copy->a = param->a;
        parse_append(&sig->items, &end, copy);
      }
      parse_append(&factory->c, &last, member);
    }
  }
  if (value_base && !constructor) {
    factory->items = base_parameters(factory);
    base_arguments = class_node(base, N_EMPTY, NULL);
    base_arguments->flags = F_SPREAD;
    base_arguments->a = class_node(base, N_NAME, "[[BaseArguments]]");
    shape->c->flags |= F_FORWARD_CONSTRUCTOR;
  }
  if (error_base && !constructor) {
    error_base_parameters(factory, base, &base_arguments);
  }
  if (!js_class && parent && (parent->flags & F_NEW_TARGET)) {
    factory->flags |= F_NEW_TARGET;
    Node **end = &base_arguments;
    for (Node *param = parent->items; param && param->next; param = param->next) {
      if (!*end) {
        *end = class_node(base, N_UNDEFINED, NULL);
      }
      end = &(*end)->next;
    }
    if (*end) {
      source_error(l->source, base->start, "TS2554: too many base arguments");
    }
    *end = class_node(base, N_NAME, "[[NewTarget]]");
  }
  if (js_class) {
    /* Reflect.construct passes the original new.target through every
     * super() call. A missing target identifies an ordinary call. */
    factory->flags |= F_NEW_TARGET;
    Node *target = class_node(factory, N_PARAM, NULL);
    target->a = class_node(factory, N_NAME, "[[NewTarget]]");
    target->annotation = class_node(factory, N_TYPE_NAME, "any");
    target->b = class_node(name, N_NAME, name->text);
    target->next = factory->items;
    factory->items = target;
  } else if (factory->flags & F_NEW_TARGET) {
    if (!name || adapter) {
      source_error(l->source, factory->start,
                   "new.target requires a named source class");
    }
    target_parameter(factory, name);
  }
  if (declaration == 1 && !adapter) {
    Node *local = class_node(name, N_NAME, name->text);
    local->a = factory;
    local->next = p->local_classes;
    p->local_classes = local;
  }
  if (adapter) {
    /* extend(initializer) passes the host instance as a positional argument.
     * A TypeScript `this` parameter would be erased from the argument list. */
    factory->items = class_node(base, N_PARAM, NULL);
    factory->items->a = class_node(base, N_NAME, "[[HostInstance]]");
    factory->items->annotation = class_node(base, N_TYPE_NAME, "any");
    parse_append(&body->items, &tail,
                 class_binding(class_node(base, N_NAME, "this"),
                               class_node(base, N_NAME, "[[HostInstance]]")));
    value = class_node(base, N_CALL, NULL);
    value->a = class_node(base, N_GET, "extend");
    value->a->a = base;
    value->items = factory;
    /* A host adapter has no return annotation on its initializer. Preserve
     * the implemented types on the call so their names still resolve. */
    value->d = interfaces;
    if (element) {
      value->flags |= F_CLASS;
      value->annotation = class_node(base, N_TYPE_NAME, "any");
    }
    /* Static initializers run once when the adapter creates the class. */
    if (statics->items) {
      factory->next = statics;
    }
  } else {
    factory->flags |= F_CLASS;
    factory->annotation = shape;
    Node *receiver = class_node(factory, N_CAST, "as");
    receiver->annotation = shape;
    if (null_base) {
      /* Keep source returns in the class scope. A null superclass can never
       * allocate this, so executing the implicit allocation always throws,
       * before any field initialization can take effect. */
      factory->flags |= F_NULL_BASE;
      Node *prototype =
          class_prototype_body(name, base, shape, methods, factory->type_parameters);
      prototype->type_parameters = factory->type_parameters;
      prototype->flags |= F_NULL_BASE;
      parse_append(&keys, &last_key, prototype);
      methods = NULL;
      if (constructor) {
        parse_append(&body->items, &tail, constructor);
      }
      receiver->a = class_node(base, N_CALL, NULL);
      Node *fail = receiver->a->a = class_node(base, N_FUNCTION, NULL);
      fail->flags = F_ARROW;
      fail->a = class_node(base, N_BLOCK, NULL);
      fail->a->items = class_throw(base, constructor ? "ReferenceError" : "TypeError");
      constructor = NULL;
    } else if (dynamic_base) {
      Node *target = class_node(base, base->kind, base->text);
      /* Keep the actual forwarded callee for literal Function sources.
       * Heritage and the class's public prototype retain the original base. */
      if (!constructor && target->kind == N_NAME) {
        factory->d = target;
      }
      receiver->a = class_call(factory, "Reflect", "construct", target);
      target->next = class_node(factory, N_NAME, "[[BaseArguments]]");
      target->next->next = class_node(factory, N_NAME, "[[NewTarget]]");
    } else if (base) {
      /* A base constructor can explicitly return another receiver. Initialize
       * private state against that result, including host-owned objects. */
      receiver->a = class_node(base, N_CALL, NULL);
      receiver->a->flags = F_CONSTRUCT;
      receiver->a->declaring_class = shape;
      if (!constructor && parent && parent->c && !java_base) {
        receiver->a->flags |= F_FORWARD_CONSTRUCTOR;
      }
      receiver->a->a = base;
      receiver->a->items = base_arguments;
      if (super_branch) {
        Node *other = single_super_call(super_branch->c);
        Node *choice = class_node(super_branch, N_CONDITIONAL, NULL);
        choice->a = super_branch->a;
        choice->b = receiver->a;
        choice->c = class_node(other, N_CALL, NULL);
        choice->c->flags = F_CONSTRUCT;
        choice->c->a = class_node(base, N_NAME, base->text);
        choice->c->a->annotation = base->annotation;
        choice->c->items = other->items;
        if (parent && (parent->flags & F_NEW_TARGET)) {
          Node **end = &choice->c->items;
          while (*end) {
            end = &(*end)->next;
          }
          *end = class_node(base, N_NAME, "[[NewTarget]]");
        }
        receiver->a = choice;
      }
    } else if (js_class) {
      Node *target = class_node(factory, N_NAME, "[[NewTarget]]");
      receiver->a = class_call(factory, "Object", "create", class_prototype(target));
    } else {
      receiver->a = class_node(factory, N_OBJECT, NULL);
    }
    if (deferred_super) {
      if (methods) {
        last_method->next = fields;
      }
      derived_constructor(factory, receiver, constructor, methods ? methods : fields,
                          &tail);
      constructor = fields = methods = NULL;
    } else {
      parse_append(&body->items, &tail,
                   class_binding(class_node(factory, N_NAME, "this"), receiver));
      if (brand) {
        parse_append(&body->items, &tail, class_brand_add(factory, brand));
      }
    }
  }
  if (!js_class && source_base && (methods || constructor_uses_base_member)) {
    /* Save the base methods before installing overrides on this instance. */
    Node *snapshot = class_node(base, N_OBJECT, NULL);
    Node *spread = snapshot->items = class_node(base, N_PROPERTY, NULL);
    spread->flags |= F_SPREAD;
    spread->a = class_node(base, N_NAME, "this");
    Node *cast = class_node(base, N_CAST, "as");
    cast->annotation = shape->c;
    cast->a = snapshot;
    parse_append(&body->items, &tail,
                 class_binding(class_node(base, N_NAME, "super"), cast));
  }
  if (private_fields && base && !deferred_super && !null_base) {
    Node *check = class_node(factory, N_EXPR, NULL);
    check->flags = F_PRIVATE_RECEIVER;
    check->a = class_node(factory, N_NAME, "this");
    parse_append(&body->items, &tail, check);
  }
  if (methods) {
    parse_append(&body->items, &tail, methods);
  }
  if (fields) {
    parse_append(&body->items, &tail, fields);
  }
  if (constructor) {
    parse_append(&body->items, &tail, constructor);
  }
  if (!adapter) {
    Node *result = class_node(factory, N_RETURN, NULL);
    result->a = class_node(factory, N_NAME, "this");
    parse_append(&body->items, &tail, result);
  }
  if (!name && (brand || keys || static_body->items)) {
    char *key = source_alloc(l->source->arena, 48);
    snprintf(key, 48, "[[Class%zu]]", factory->start);
    name = class_node(factory, N_NAME, key);
  }
  if (!name) {
    return value;
  }
  if (brand) {
    class_brand(name, brand, &keys, &last_key);
  }
  Node *binding = class_binding(name, value);
  if (declaration && !js_class && frontend_javascript_source(l->source)) {
    binding->flags &= ~F_CONST;
  }
  binding->next = keys;
  if (statics->items) {
    factory->b = statics;
    if (!frontend_javascript_source(l->source)) {
      for (Node *member = statics->items; member; member = member->next) {
        if (member->c) {
          for (Node *part = member->c->items; part; part = part->next) {
            static_method_receiver(part->a, name);
          }
        } else if (member->flags & F_METHOD_NAME) {
          static_method_receiver(member->a, name);
        }
      }
    }
  }
  if ((parent || value_base) && !js_class && base && base->kind == N_NAME) {
    /* Static lookup follows the live base constructor. Install the link
     * before running initializers, which can read inherited values. */
    Node *link = class_node(name, N_EXPR, NULL);
    link->a = class_call(name, "Object", "setPrototypeOf",
                         class_node(name, N_NAME, name->text));
    link->a->items->next = class_node(base, N_NAME, base->text);
    link->next = static_body->items;
    static_body->items = link;
    if (static_home->text) {
      Node *super = class_binding(class_node(base, N_NAME, "super"),
                                  class_node(base, N_NAME, base->text));
      Node *home = class_binding(static_home, class_node(name, N_NAME, name->text));
      home->next = link->next;
      super->next = home;
      link->next = super;
    }
  }
  if (static_body->items) {
    static_body->type_parameters = factory->type_parameters;
    static_body->declaring_class = shape;
    Node *receiver = class_binding(
        class_node(name, N_NAME, "this"),
        class_node(name, N_NAME, decorated ? decorated->text : name->text));
    receiver->next = static_body->items;
    static_body->items = receiver;
    (last_key ? last_key : binding)->next = static_body;
  }
  if (inline_base) {
    if (value_base && inline_base->kind == N_NAME) {
      inline_base->declaring_class = shape;
    }
    Node *init = class_binding(class_node(base, N_NAME, base->text), inline_base);
    init->next = binding;
    binding = init;
  }
  if (js_class) {
    /* The key expression is already in the executable binding list. Its
     * JavaScript value undergoes ToPropertyKey at runtime, independently of
     * the restrictions on computed names in a TypeScript type. */
    for (Node *member = shape->items; member; member = member->next) {
      member->d = NULL;
    }
  }
  if (declaration && !js_class) {
    return binding;
  }
  Node *expression =
      scoped_expression(binding, decorated ? decorated->text : name->text);
  expression->a->items = inputs.params;
  expression->items = inputs.args;
  if (js_class) {
    expression->a->flags |= F_ARROW;
    expression->a->a->flags |= F_CLASS;
    if (evaluation) {
      const char *result = "[[DecoratedClass]]";
      last_evaluation->next =
          class_binding(class_node(name, N_NAME, result), expression);
      expression = scoped_expression(evaluation, result);
      expression->a->flags |= F_ARROW;
    }
    /* Class code closes over an immutable inner binding, while assignment
     * to the name declared outside the class replaces only the outer one. */
    if (declaration) {
      Node *outer = class_binding(class_node(name, N_NAME, name->text), expression);
      outer->flags &= ~F_CONST;
      return outer;
    }
  }
  return expression;
}

static Node *parse_class(Parser *p, int declaration, int abstract) {
  return parse_class_impl(p, declaration, abstract, NULL);
}

/* A capture precedes the declaration, but exports and decorators belong to
 * the declared class itself. */
static Node *class_declaration_binding(Node *statement) {
  Node *binding = statement->kind == N_VARIABLES ? statement->items : NULL;
  return binding && binding->a && binding->a->kind == N_NAME &&
                 !strncmp(binding->a->text, "[[Base", 6) && statement->next
             ? statement->next
             : statement;
}

/* Apply a class decorator once, keeping the original constructor when the
 * decorator returns void. The checker validates replacements before lowering. */
static Node *decorate_class(Node *statement, ClassDecorator *d) {
  Node *decorator = d->at;
  Node *binding = class_declaration_binding(statement);
  Node *name = binding->items->a;
  Node *call = class_node(decorator, N_CALL, NULL);
  call->flags = F_DECORATOR;
  call->a = decorator;
  call->items = class_node(name, N_NAME, name->text);
  if (decorator_parameters(d, name, "class", call->items) < 0) {
    return statement;
  }
  Node *context = call->items->next = class_node(decorator, N_CAST, "as");
  context->a = decorator_context(name, "class", 0);
  context->annotation = class_node(name, N_TYPE_NAME, "ClassDecoratorContext");
  char *temp = source_alloc(name->source->arena, 48);
  snprintf(temp, 48, "[[Decoration%zu]]", d->start);
  Node *result = class_binding(class_node(name, N_NAME, temp), call);
  Node *test = result->next = class_node(name, N_IF, NULL);
  test->a = class_node(name, N_BINARY, "!==");
  test->a->a = class_node(name, N_NAME, temp);
  test->a->b = class_node(name, N_UNDEFINED, NULL);
  test->b = class_node(name, N_EXPR, NULL);
  Node *assign = test->b->a = class_node(name, N_BINARY, "=");
  assign->a = class_node(name, N_NAME, name->text);
  assign->b = class_node(name, N_CAST, "as");
  assign->b->annotation = class_node(name, N_TYPE_QUERY, name->text);
  assign->b->a = class_node(name, N_NAME, temp);
  binding->flags &= ~F_CONST;
  test->next = binding->next;
  binding->next = result;
  return statement;
}

/* Both declarations and expressions apply the innermost decorator first.
 * The insertion point is immediately after the class's own binding. */
static Node *decorated_class(Parser *p, ClassDecorator *list, int expression, int flags,
                             int abstract) {
  int optional = expression || (flags & F_DEFAULT);
  Node *statement = parse_class(p, optional ? OPTIONAL_DECLARATION_NAME : 1, abstract);
  Node *binding = class_declaration_binding(statement);
  binding->flags |= flags;
  ClassDecorator *source_order = NULL;
  while (list) {
    ClassDecorator *next = list->next;
    list->next = source_order;
    source_order = list;
    list = next;
  }
  for (ClassDecorator *d = source_order; d; d = d->next) {
    decorate_class(statement, d);
  }
  return expression ? scoped_expression(statement, binding->items->a->text) : statement;
}
