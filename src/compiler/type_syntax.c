#include "parser.h"
#include "frontend.h"
#include "parse_private.h"
#include <string.h>

void parse_append(Node **head, Node **tail, Node *node) {
  if (!node) {
    return;
  }
  if (*tail) {
    (*tail)->next = node;
  } else {
    *head = node;
  }
  while (node->next) {
    node = node->next;
  }
  *tail = node;
}

/* TypeScript sources are always strict, so future reserved words cannot bind
 * names. Property names and member accesses use parse_name directly. */
int parse_keyword(Lexer *lexer) {
  static const char *const words[] = {
      "break",      "case",    "catch", "class",    "const", "continue", "debugger",
      "default",    "delete",  "do",    "else",     "enum",  "export",   "extends",
      "false",      "finally", "for",   "function", "if",    "import",   "in",
      "instanceof", "new",     "null",  "return",   "super", "switch",   "this",
      "throw",      "true",    "try",   "typeof",   "var",   "void",     "while",
      "with",       NULL};
  for (size_t i = 0; words[i]; i++) {
    if (token_is(lexer, words[i])) {
      return 1;
    }
  }
  return 0;
}

static const char *const strict_names[] = {
    "implements", "interface", "let",    "package", "private",
    "protected",  "public",    "static", "yield",   NULL};

/* TypeScript checks strict identifiers at both binding and reference sites.
 * Keep parsing after a reserved word so a later statement can be checked. */
void parse_strict_identifier(Parser *p) {
  Lexer *l = &p->lex;
  if (frontend_javascript_source(l->source) || l->token.kind != TOK_NAME) {
    return;
  }
  for (size_t i = 0; strict_names[i]; i++) {
    if (token_is(l, strict_names[i])) {
      if (p->class_depth) {
        source_diagnostic(l->source, l->token.start,
                          "TS1213: Identifier expected. '%s' is reserved in strict "
                          "mode within a class.",
                          strict_names[i]);
      } else {
        Node *id = source_node(l->source, N_NAME, l->token.start);
        id->text = strict_names[i];
        id->next = p->strict_identifiers;
        p->strict_identifiers = id;
      }
      return;
    }
  }
}

void parse_binding_name(Parser *p) {
  if (p->lex.token.kind != TOK_NAME) {
    return;
  }
  if (frontend_javascript_source(p->lex.source)) {
    if (p->module && token_is(&p->lex, "await")) {
      source_error(p->lex.source, p->lex.token.start,
                   "TS1262: 'await' cannot be used as a binding name in a module.");
    }
    /* Reserved keywords never bind names, in sloppy code too. */
    const char *raw =
        source_text(p->lex.source->arena, p->lex.source->text + p->lex.token.start,
                    p->lex.token.end - p->lex.token.start);
    if (parse_keyword(&p->lex)) {
      source_error(p->lex.source, p->lex.token.start,
                   "TS1389: '%s' is not allowed as a variable declaration name.", raw);
    }
    /* Module code and directive-strict script code reject the remaining
     * reserved names. Sloppy script code keeps the Annex B exceptions. */
    if (!p->strict) {
      return;
    }
    for (size_t i = 0; strict_names[i]; i++) {
      if (token_is(&p->lex, strict_names[i])) {
        if (p->module) {
          source_error(p->lex.source, p->lex.token.start,
                       "TS1214: Identifier expected. '%s' is a reserved word in strict "
                       "mode. Modules are automatically in strict mode.",
                       raw);
        }
        source_error(p->lex.source, p->lex.token.start,
                     "TS1212: Identifier expected. '%s' is a reserved word in "
                     "strict mode.",
                     raw);
      }
    }
    if (token_is(&p->lex, "eval") || token_is(&p->lex, "arguments")) {
      if (p->module) {
        source_error(p->lex.source, p->lex.token.start,
                     "TS1215: Invalid use of '%s'. Modules are automatically in "
                     "strict mode.",
                     raw);
      }
      source_error(p->lex.source, p->lex.token.start,
                   "TS1100: Invalid use of '%s' in strict mode.", raw);
    }
    return;
  }
  if ((p->async_body || p->static_block) && token_is(&p->lex, "await")) {
    source_diagnostic(p->lex.source, p->lex.token.start,
                      "TS1359: Identifier expected. 'await' is a reserved word here.");
  }
  parse_strict_identifier(p);
  /* Class static blocks own their 'arguments' binding, unlike function
   * bodies; the reference compiler accepts the identifier there. */
  if ((token_is(&p->lex, "eval") || token_is(&p->lex, "arguments")) &&
      !p->static_block) {
    source_diagnostic(p->lex.source, p->lex.token.start,
                      p->class_depth
                          ? "TS1210: Invalid use of '%s' in strict mode within a class."
                          : "TS1100: Invalid use of '%s' in strict mode.",
                      p->lex.token.text);
  }
}

const char *parse_name(Parser *p) {
  if (p->lex.token.kind != TOK_NAME && p->lex.token.kind != TOK_STRING &&
      p->lex.token.kind != TOK_NUMBER) {
    source_syntax_error(p->lex.source, p->lex.token.start,
                        "TS1003: Identifier expected.");
  }
  const char *name = p->lex.token.text;
  lex_next(&p->lex);
  return name;
}

/* A numeric key has the same spelling as a runtime property lookup, regardless
 * of the source radix, decimal point or exponent notation. */
static const char *numeric_property_name(Lexer *l, double value) {
  char *name = source_alloc(l->source->arena, 48);
  zx_format_number(value, name, 48);
  return name;
}

/* BigInt property names use decimal spelling, including values beyond the
 * safe integer range. Convert radix-prefixed keys without passing through a
 * floating-point representation. The lexer already stripped separators. */
const char *parse_property_name(Parser *p) {
  Lexer *l = &p->lex;
  if (l->token.kind == TOK_NUMBER) {
    const char *name = numeric_property_name(l, l->token.number);
    lex_next(l);
    return name;
  }
  if (token_is(l, "#")) {
    size_t hash_at = l->token.start;
    token_take(l, "#");
    const char *key = private_identifier(p, hash_at);
    if (key) {
      source_diagnostic(
          l->source, hash_at,
          "TS18016: Private identifiers are not allowed outside class bodies.");
    }
    return key ? key : "?";
  }
  if (l->token.kind != TOK_BIGINT) {
    return parse_name(p);
  }
  const char *text = l->token.text;
  lex_next(l);
  if (text[0] != '0' || !text[1]) {
    return text;
  }
  int prefix = text[1] | 32;
  unsigned base = prefix == 'x' ? 16 : prefix == 'o' ? 8 : 2;
  size_t size = strlen(text) * 2 + 1;
  char *digits = source_alloc(l->source->arena, size);
  size_t start = size - 2;
  digits[start] = '0';
  for (const char *s = text + 2; *s; s++) {
    unsigned carry = *s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10;
    for (size_t i = size - 1; i > start;) {
      carry += (digits[--i] - '0') * base;
      digits[i] = '0' + carry % 10;
      carry /= 10;
    }
    while (carry) {
      digits[--start] = '0' + carry % 10;
      carry /= 10;
    }
  }
  return digits + start;
}

/* Keep a computed key as an expression for evaluation and index typing. A
 * literal or qualified name also has a stable spelling for member lookup. */
void parse_member_name(Parser *p, Node *member) {
  Lexer *l = &p->lex;
  member->name_start = l->token.start;
  if (!token_take(l, "[")) {
    member->text = parse_property_name(p);
    return;
  }
  Lexer look = *l;
  lex_next(&look);
  Lexer after = look;
  int optional_parameter = 0;
  if (token_take(&after, "?")) {
    optional_parameter =
        token_is(&after, "]") || token_is(&after, ":") || token_is(&after, ",");
  }
  if (l->token.kind == TOK_NAME && token_is(&look, "in")) {
    member->text = parse_name(p);
    member->flags |= F_MAPPED;
    token_expect(l, "in");
    member->a = parse_type(p);
    if (token_take(l, "as")) {
      member->d = parse_type(p);
    }
  } else if (token_is(l, "]") || token_is(l, "...") ||
             (l->token.kind == TOK_NAME &&
              (token_is(&look, ":") || token_is(&look, ",") || optional_parameter ||
               (look.token.kind == TOK_NAME &&
                (token_is(l, "public") || token_is(l, "private") ||
                 token_is(l, "protected")))))) {
    /* Consume the whole parameter list so independent grammar and implicit
     * any errors do not turn into a spurious missing closing bracket. */
    size_t first = token_is(l, "]") ? member->name_start : l->token.start;
    int count = 0;
    member->text = "[]";
    while (!token_is(l, "]")) {
      size_t at = l->token.start;
      int rest = token_take(l, "...");
      int modified = (token_is(l, "public") || token_is(l, "private") ||
                      token_is(l, "protected")) &&
                     look.token.kind == TOK_NAME;
      if (modified) {
        source_diagnostic(l->source, at,
                          "TS2369: A parameter property is only allowed in a "
                          "constructor implementation.");
        lex_next(l);
      }
      size_t name_at = l->token.start;
      const char *name = parse_name(p);
      size_t optional = l->token.start;
      int question = token_take(l, "?");
      Node *type = NULL;
      if (token_take(l, ":")) {
        type = parse_type(p);
      } else {
        source_diagnostic(
            l->source, at,
            rest ? "TS7019: Rest parameter '%s' implicitly has an 'any[]' type."
                 : "TS7006: Parameter '%s' implicitly has an 'any' type.",
            name);
        type = source_node(l->source, N_TYPE_NAME, at);
        type->text = "any";
      }
      if (!count++) {
        member->a = type;
        member->a->name_start = at;
        if (rest) {
          source_diagnostic(l->source, at,
                            "TS1017: An index signature cannot have a rest parameter.");
        } else if (modified) {
          source_diagnostic(l->source, name_at,
                            "TS1018: An index signature parameter cannot have an "
                            "accessibility modifier.");
        } else if (question) {
          source_diagnostic(
              l->source, optional,
              "TS1019: An index signature parameter cannot have a question mark.");
        }
        if (rest || modified || question) {
          member->flags |= F_INVALID_INDEX_PARAMETER;
        }
      }
      if (!token_take(l, ",")) {
        break;
      }
    }
    if (count != 1) {
      source_diagnostic(l->source, first,
                        "TS1096: An index signature must have exactly one parameter.");
      member->flags |= F_INVALID_INDEX_PARAMETER;
      if (!count) {
        member->a = source_node(l->source, N_TYPE_NAME, first);
        member->a->text = "any";
      }
    }
  } else {
    p->computed_name++;
    Node *key = member->d = parse_expression(p, 2);
    p->computed_name--;
    if (key->kind == N_STRING) {
      member->d = NULL;
      member->text = key->text;
    } else if (key->kind == N_NUMBER) {
      member->d = NULL;
      member->text = numeric_property_name(l, key->number);
    } else if (key->kind == N_NAME || (key->kind == N_GET && key->a->kind == N_NAME)) {
      const char *base = key->kind == N_NAME ? "" : key->a->text;
      size_t length = strlen(base) + strlen(key->text) + 4;
      char *name = source_alloc(l->source->arena, length);
      snprintf(name, length, "[%s%s%s]", base, *base ? "." : "", key->text);
      member->text = name;
    } else {
      char *name = source_alloc(l->source->arena, 48);
      snprintf(name, 48, "[[Computed%zu]]", member->start);
      member->text = name;
    }
  }
  token_expect(l, "]");
}

/* Check the source signature before adding synthetic receivers or pairing
 * descriptors. JavaScript arity errors must also stop dynamic compilation. */
void parse_check_accessor(Node *fn, size_t name_start, int setter) {
  int signature = fn->kind == N_TYPE_FUNCTION;
  Node *param = fn->items;
  int javascript = frontend_javascript_source(fn->source);
  void (*report)(Source *, size_t, const char *, ...) =
      javascript ? source_syntax_error : source_diagnostic;
  if (fn->type_parameters) {
    report(fn->source, name_start, "TS1094: An accessor cannot have type parameters.");
    if (signature) {
      fn->a = source_node(fn->source, N_TYPE_NAME, name_start);
      fn->a->text = "any";
    }
  } else if (!setter && param) {
    report(fn->source, name_start, "TS1054: A 'get' accessor cannot have parameters.");
  } else if (setter) {
    if (!param || param->next) {
      report(fn->source, name_start,
             "TS1049: A 'set' accessor must have exactly one parameter.");
    } else if (param->flags & F_REST) {
      report(fn->source, param->start,
             "TS1053: A 'set' accessor cannot have rest parameter.");
    } else if (javascript && param->b) {
      /* A default value is legal in a JavaScript setter. */
      return;
    } else if (param->b) {
      report(fn->source, name_start,
             "TS1052: A 'set' accessor parameter cannot have an initializer.");
      if (signature) {
        report(fn->source, param->start,
               "TS2371: A parameter initializer is only allowed in an implementation.");
      }
    } else if (param->flags & F_OPTIONAL) {
      report(fn->source, param->name_start,
             "TS1051: A 'set' accessor cannot have an optional parameter.");
    } else if (signature ? fn->a : fn->annotation) {
      report(fn->source, name_start,
             "TS1095: A 'set' accessor cannot have a return type annotation.");
    }
  }
}

/* Accessors are one property, even when other members separate the two
 * declarations. Keep their signatures until both read and write types are
 * known. A method actually named get or set is still an ordinary method. */
static int accessor_signature(Parser *p, Node *object, Node *prop, int setter) {
  Lexer *l = &p->lex;
  prop->start = prop->name_start;
  Node *fn = source_node(l->source, N_TYPE_FUNCTION, prop->start);
  fn->type_parameters = parse_type_parameters(p);
  fn->items = parse_parameters(p, 1);
  if (token_take(l, ":")) {
    fn->a = parse_type(p);
  }
  parse_check_accessor(fn, prop->start, setter);
  for (Node *prior = object->items; prior; prior = prior->next) {
    if (!strcmp(prior->text, prop->text) && (prior->b || prior->c) &&
        !(setter ? prior->c : prior->b)) {
      if (setter) {
        prior->c = fn;
      } else {
        prior->b = fn;
      }
      return 1;
    }
  }
  if (setter) {
    prop->c = fn;
  } else {
    prop->b = fn;
  }
  return 0;
}

static void finish_accessor(Node *prop) {
  Node *getter = prop->b, *setter = prop->c;
  Node *param = setter ? setter->items : NULL;
  prop->annotation = getter && getter->a ? getter->a : param ? param->annotation : NULL;
  if (!setter) {
    prop->flags |= F_READONLY;
  }
  if (!prop->annotation) {
    source_diagnostic(prop->source, setter ? setter->start : getter->start,
                      setter ? "TS7032: Property '%s' lacks a setter parameter type."
                             : "TS7033: Property '%s' lacks a getter return type.",
                      prop->text);
    if (param && !param->b && !getter) {
      source_diagnostic(prop->source, param->start,
                        "TS7006: Parameter implicitly has an 'any' type.");
    }
    prop->annotation = source_node(prop->source, N_TYPE_NAME, prop->start);
    prop->annotation->text = "any";
  }
}

static Node *signature(Parser *p, int constructor, const char *separator,
                       Node *member) {
  Lexer *l = &p->lex;
  Node *fn = source_node(l->source, N_TYPE_FUNCTION, l->token.start);
  fn->flags = constructor ? F_CONSTRUCT : 0;
  if (constructor) {
    token_expect(l, "new");
  }
  fn->type_parameters = parse_type_parameters(p);
  fn->items = parse_parameters(p, 1);
  signature_parameters(fn->items, !constructor);
  if (member && token_is(l, "?")) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
    p->syntax_error = 1;
    lex_next(l);
    if (token_is(l, ":")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1131: Property or signature expected.");
    }
  }
  if (!strcmp(separator, ":") && !token_is(l, ":") &&
      (token_is(l, ";") || token_is(l, ",") || token_is(l, "}"))) {
    if (member) {
      source_diagnostic(
          l->source, member->start,
          "TS7010: '%s' lacks a return-type annotation and implicitly has an "
          "'any' return type.",
          member->text);
    } else {
      source_diagnostic(
          l->source, fn->start,
          constructor
              ? "TS7013: Construct signature implicitly has an 'any' return type."
              : "TS7020: Call signature implicitly has an 'any' return type.");
    }
    fn->a = source_node(l->source, N_TYPE_NAME, fn->start);
    fn->a->text = "any";
    return fn;
  }
  token_expect(l, separator);
  fn->a = parse_type(p);
  return fn;
}

/* In a type list, consume only the first angle of >>, >= or >>= and
 * leave the rest of the token for the enclosing type or initializer. */
static int split_type_close(Lexer *l) {
  if (l->token.text[0] != '>' || !l->token.text[1]) {
    return 0;
  }
  l->token.text++;
  l->token.start++;
  return 1;
}

Node *parse_type_parameters(Parser *p) {
  Lexer *l = &p->lex;
  size_t start = l->token.start;
  if (!token_take(l, "<")) {
    return NULL;
  }
  if (token_take(l, ">")) {
    source_diagnostic(l->source, start, "TS1098: Type parameter list cannot be empty.");
    return NULL;
  }
  Node *head = NULL, *tail = NULL;
  do {
    Node *param = source_node(l->source, N_TYPE_PARAMETER, l->token.start);
    if (token_take(l, "const")) {
      param->flags |= F_CONST;
      param->name_start = l->token.start;
    }
    param->text = parse_name(p);
    if (token_take(l, "extends")) {
      param->annotation = parse_type(p);
    }
    if (token_take(l, "=")) {
      param->a = parse_type(p);
    }
    parse_append(&head, &tail, param);
  } while (token_take(l, ",") && l->token.text[0] != '>');
  if (!split_type_close(l)) {
    token_expect(l, ">");
  }
  return head;
}

static Node *template_type(Parser *p) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  Node *n = source_node(s, N_TYPE_TEMPLATE, l->token.start), *tail = NULL;
  for (;;) {
    size_t start = l->at, at = start;
    while (at < s->length && s->text[at] != '`' &&
           !(s->text[at] == '$' && at + 1 < s->length && s->text[at + 1] == '{')) {
      if (s->text[at] == '\\' && at + 1 < s->length) {
        at++;
      }
      at++;
    }
    if (at == s->length) {
      source_error(s, start, "unterminated template literal type");
    }
    Node *span = source_node(s, N_STRING, start);
    span->text = source_unescape(s, start, at, &span->text_length);
    parse_append(&n->items, &tail, span);
    if (s->text[at] == '`') {
      l->at = at + 1;
      lex_next(l);
      return n;
    }
    l->at = at + 2;
    lex_next(l);
    span->a = parse_type(p);
    if (!token_is(l, "}")) {
      source_error(s, l->token.start,
                   "expected end of template literal type placeholder");
    }
  }
}

static Node *type_suffix(Parser *p, Node *n) {
  Lexer *l = &p->lex;
  while (token_is(l, "[")) {
    if (l->token.line_break_before) {
      break;
    }
    lex_next(l);
    Node *index = source_node(l->source, N_TYPE_ARRAY, n->start);
    index->a = n;
    if (!token_take(l, "]")) {
      index->kind = N_TYPE_INDEX;
      index->b = parse_type(p);
      token_expect(l, "]");
    }
    n = index;
  }
  return n;
}

/* JSDoc nullable syntax is an error in a TypeScript annotation. Keep its
 * null union for binding and assignment checks after the diagnostic. */
static Node *nullable_type(Node *value) {
  Node *result = source_node(value->source, N_TYPE_UNION, value->start);
  result->a = value;
  result->b = source_node(value->source, N_TYPE_NAME, value->start);
  result->b->text = "null";
  return result;
}

static Node *type_atom(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = source_node(l->source, N_TYPE_NAME, l->token.start);
  if (token_take(l, "*")) {
    source_diagnostic(
        l->source, n->start,
        "TS8020: JSDoc types can only be used inside documentation comments.");
    n->text = "any";
    return type_suffix(p, n);
  }
  if (token_is(l, "?") || token_is(l, "!")) {
    int nullable = token_is(l, "?");
    lex_next(l);
    if (l->token.kind == TOK_END || token_is(l, ";") || token_is(l, "=") ||
        token_is(l, ",") || token_is(l, ")") || token_is(l, ">")) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1110: Type expected.");
      p->syntax_error = 1;
      n->text = "any";
      return n;
    }
    source_diagnostic(
        l->source, n->start,
        "TS17020: '%c' at the start of a type is not valid TypeScript syntax.",
        nullable ? '?' : '!');
    Node *type = type_atom(p);
    return nullable ? nullable_type(type) : type;
  }
  if (token_is(l, "`")) {
    return template_type(p);
  }
  if (token_take(l, "infer")) {
    n->kind = N_TYPE_INFER;
    n->name_start = l->token.start;
    n->text = parse_name(p);
    if (token_take(l, "extends")) {
      n->annotation = type_atom(p);
    }
    return n;
  }
  if (token_is(l, "unique")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_take(&look, "symbol")) {
      *l = look;
      n->text = "unique symbol";
      return type_suffix(p, n);
    }
  }
  if (token_take(l, "typeof")) {
    n->kind = N_TYPE_QUERY;
    /* Keep the keyword position for diagnostics on the whole return type. */
    n->name_start = n->start;
    n->start = l->token.start;
    if (l->token.kind != TOK_NAME) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1003: Identifier expected.");
      p->syntax_error = 1;
      n->kind = N_TYPE_NAME;
      n->text = "any";
      /* A parenthesized list after a missing query name begins an arrow.
       * Consume other expression targets up to their declaration boundary. */
      if (token_is(l, "(")) {
        parse_parameters(p, 1);
        if (token_take(l, ":")) {
          parse_type(p);
        }
        if (!token_take(l, "=>")) {
          parse_expected(p, "=>");
        } else {
          parse_expression(p, 2);
        }
      } else if (l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
                 token_is(l, "[") || token_is(l, "{") || token_is(l, "/")) {
        parse_expression(p, 2);
      }
      return n;
    }
    n->text = parse_name(p);
    while (token_take(l, ".")) {
      Node *member = source_node(l->source, N_TYPE_QUERY, l->token.start);
      member->text = parse_name(p);
      member->a = n;
      n = member;
    }
    if (!l->token.line_break_before && token_take(l, "<")) {
      Node *tail = NULL;
      do {
        parse_append(&n->items, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
    }
    return type_suffix(p, n);
  }
  if (token_is(l, "abstract")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, "new")) {
      *l = look;
      Node *fn = signature(p, 1, "=>", NULL);
      fn->flags |= F_ABSTRACT;
      return fn;
    }
  }
  if (token_is(l, "new")) {
    return signature(p, 1, "=>", NULL);
  }
  if (token_is(l, "<")) {
    return signature(p, 0, "=>", NULL);
  }
  if (token_take(l, "keyof")) {
    n->kind = N_TYPE_KEYOF;
    n->a = type_atom(p);
    return n;
  }
  if (token_take(l, "readonly")) {
    Node *value = type_atom(p);
    if (value->kind != N_TYPE_ARRAY && value->kind != N_TYPE_TUPLE) {
      source_error(l->source, value->start,
                   "TS1354: readonly requires an array or tuple");
    }
    value->flags |= F_READONLY;
    return value;
  }
  if (token_take(l, "{")) {
    n->kind = N_TYPE_OBJECT;
    /* Interface members have a polymorphic receiver. Nested type literals
     * introduce their own member lists, while mapped types are lexical. */
    int outer_this = p->this_type_context;
    Lexer key = *l;
    token_take(&key, "readonly");
    int mapped = token_take(&key, "[") && key.token.kind == TOK_NAME;
    if (mapped) {
      lex_next(&key);
      mapped = token_is(&key, "in");
    }
    if (!mapped) {
      p->this_type_context =
          outer_this == THIS_TYPE_INTERFACE ? THIS_TYPE_NORMAL : THIS_TYPE_INVALID;
    }
    Node *tail = NULL, *last_call = NULL;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated object type");
      }
      Lexer look = *l;
      lex_next(&look);
      if (token_is(l, "return") &&
          (look.token.kind == TOK_NAME || look.token.kind == TOK_NUMBER ||
           look.token.kind == TOK_STRING) &&
          !look.token.line_break_before) {
        /* An apparent object return type has consumed the opening brace
         * of a function body. Resume at the first statement. */
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1131: Property or signature expected.");
        p->syntax_error = 1;
        while (!token_is(l, "}") && l->token.kind != TOK_END) {
          parse_statement(p);
        }
        if (token_is(l, "}")) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1128: Declaration or statement expected.");
          lex_next(l);
        }
        break;
      }
      Token modifier = l->token;
      int modified = (token_is(l, "public") || token_is(l, "protected") ||
                      token_is(l, "private") || token_is(l, "static")) &&
                     !look.token.line_break_before &&
                     (look.token.kind == TOK_NAME || look.token.kind == TOK_STRING ||
                      look.token.kind == TOK_NUMBER || token_is(&look, "["));
      if (modified) {
        *l = look;
        lex_next(&look);
      }
      int readonly = token_is(l, "readonly") && !token_is(&look, ":") &&
                     !token_is(&look, "?") && !token_is(&look, "(");
      if (readonly) {
        *l = look;
        lex_next(&look);
      }
      Node *prop = source_node(l->source, N_PROPERTY, l->token.start);
      if (readonly) {
        prop->flags |= F_READONLY;
      }
      int construct =
          token_is(l, "new") && (token_is(&look, "(") || token_is(&look, "<"));
      if (construct || token_is(l, "(") || token_is(l, "<")) {
        parse_append(&n->a, &last_call, signature(p, construct, ":", NULL));
        if (!token_take(l, ",")) {
          parse_semicolon(p);
        }
        continue;
      }
      int setter = token_is(l, "set");
      int accessor = (setter || token_is(l, "get")) && !look.token.line_break_before &&
                     (look.token.kind == TOK_NAME || look.token.kind == TOK_STRING ||
                      look.token.kind == TOK_NUMBER || token_is(&look, "["));
      if (accessor) {
        *l = look;
      }
      parse_member_name(p, prop);
      if (modified) {
        source_diagnostic(
            l->source, modifier.start,
            prop->a && !strcmp(prop->text, "[]")
                ? "TS1071: '%s' modifier cannot appear on an index signature."
                : "TS1070: '%s' modifier cannot appear on a type member.",
            modifier.text);
      }
      /* Merging an interface into a class does not introduce a field that
       * the constructor is responsible for initializing. */
      prop->flags |= F_TYPE_ONLY;
      if (prop->d && (prop->d->kind == N_CALL || prop->d->kind == N_BINARY)) {
        source_diagnostic(prop->source, prop->name_start,
                          "TS1169: A computed property name in an interface must refer "
                          "to a literal type or a unique symbol type.");
      }
      if ((prop->flags & F_MAPPED) && (token_is(l, "+") || token_is(l, "-"))) {
        int add = token_is(l, "+");
        lex_next(l);
        token_expect(l, "?");
        prop->flags |= add ? F_OPTIONAL : F_DEFINITE;
      } else if (token_take(l, "?")) {
        prop->flags |= F_OPTIONAL;
      }
      if (accessor) {
        if (accessor_signature(p, n, prop, setter)) {
          if (!token_take(l, ",")) {
            parse_semicolon(p);
          }
          continue;
        }
      } else if (token_is(l, "(") || token_is(l, "<")) {
        prop->flags |= F_METHOD_NAME;
        prop->annotation = signature(p, 0, ":", prop);
        prop->annotation->flags |= F_METHOD_NAME;
      } else if (!token_is(l, ":") &&
                 (token_is(l, ";") || token_is(l, ",") || token_is(l, "}") ||
                  l->token.line_break_before)) {
        if (!strcmp(prop->text, "[]")) {
          prop->flags |= F_MISSING_INDEX_TYPE;
        } else {
          Node *prior = n->items;
          while (prior && strcmp(prior->text, prop->text)) {
            prior = prior->next;
          }
          if (!prior) {
            source_diagnostic(l->source, prop->start,
                              "TS7008: Member '%s' implicitly has an 'any' type.",
                              prop->text);
          }
        }
        prop->annotation = source_node(l->source, N_TYPE_NAME, prop->start);
        prop->annotation->text = "any";
      } else {
        token_expect(l, ":");
        prop->annotation = parse_assertion_type(p);
        if (token_is(l, "is") && !l->token.line_break_before) {
          parse_expected(p, ";");
          lex_next(l);
          if (l->token.kind == TOK_NAME) {
            parse_type(p);
          }
          token_take(l, ";");
          if (token_is(l, "}")) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1128: Declaration or statement expected.");
          }
        }
      }
      /* Duplicate data properties in a single type declaration are errors.
       * Repeated method signatures are overloads, checked as a group. */
      if (strcmp(prop->text, "[]") && !(prop->flags & F_MAPPED)) {
        for (Node *prior = n->items; prior; prior = prior->next) {
          if (strcmp(prior->text, prop->text) ||
              (prior->flags & prop->flags & F_METHOD_NAME)) {
            continue;
          }
          source_diagnostic(l->source, prior->start,
                            "TS2300: Duplicate identifier '%s'.", prop->text);
          source_diagnostic(l->source, prop->start,
                            "TS2300: Duplicate identifier '%s'.", prop->text);
          break;
        }
      }
      parse_append(&n->items, &tail, prop);
      if (!token_take(l, ",")) {
        parse_semicolon(p);
      }
    }
    p->this_type_context = outer_this;
    for (Node *prop = n->items; prop; prop = prop->next) {
      if (prop->b || prop->c) {
        finish_accessor(prop);
      }
    }
  } else if (token_take(l, "[")) {
    n->kind = N_TYPE_TUPLE;
    Node *tail = NULL;
    if (!token_is(l, "]")) {
      int optional = 0;
      do {
        if (l->token.kind == TOK_END) {
          source_error(l->source, l->token.start, "TS1005: ']' expected.");
        }
        if (token_is(l, ",")) {
          source_error(l->source, l->token.start, "TS1110: Type expected.");
        }
        size_t start = l->token.start;
        int spread = token_take(l, "...");
        Lexer look = *l;
        int named = look.token.kind == TOK_NAME;
        lex_next(&look);
        int question = token_take(&look, "?");
        named = named && token_is(&look, ":");
        if (named) {
          *l = look;
          lex_next(l);
        }
        Node *item = parse_type(p);
        int maybe = named ? question : token_take(l, "?");
        /* Spreads of tuple types and variadic type parameters need not be
         * unbounded rest elements. Resolve those constraints with the type. */
        if (maybe && spread) {
          if (named) {
            source_diagnostic(
                l->source, start,
                "TS5085: A tuple member cannot be both optional and rest.");
          } else {
            source_diagnostic(l->source, start,
                              "TS2574: A rest element type must be an array type.");
            source_diagnostic(
                l->source, item->start,
                "TS17019: '?' at the end of a type is not valid TypeScript syntax.");
          }
        } else if (optional && !maybe && !spread) {
          source_diagnostic(
              l->source, start,
              "TS1257: A required element cannot follow an optional element.");
        }
        if (spread || maybe) {
          Node *wrapper = source_node(l->source, N_TYPE_TUPLE_ITEM, start);
          wrapper->flags = spread ? F_REST : F_OPTIONAL;
          wrapper->a = item;
          item = wrapper;
        }
        optional |= maybe && !spread;
        parse_append(&n->items, &tail, item);
      } while (token_take(l, ",") && !token_is(l, "]"));
    }
    token_expect(l, "]");
  } else if (token_is(l, "(")) {
    Lexer look = *l;
    lex_next(&look);
    int function = token_is(&look, ")") || token_is(&look, "...");
    if (look.token.kind == TOK_NAME) {
      int modifier = token_is(&look, "public") || token_is(&look, "private") ||
                     token_is(&look, "protected") || token_is(&look, "readonly");
      lex_next(&look);
      if (token_is(&look, ")")) {
        lex_next(&look);
        function = token_is(&look, "=>");
      } else {
        function = token_is(&look, ":") || token_is(&look, "?") ||
                   token_is(&look, ",") || (modifier && look.token.kind == TOK_NAME);
      }
    }
    if (function) {
      n->kind = N_TYPE_FUNCTION;
      n->items = parse_parameters(p, 1);
      signature_parameters(n->items, 1);
      token_expect(l, "=>");
      n->a = parse_type(p);
    } else {
      token_expect(l, "(");
      n = parse_type(p);
      token_expect(l, ")");
    }
  } else if (token_take(l, "-")) {
    if (l->token.kind != TOK_NUMBER) {
      source_error(l->source, l->token.start, "TS1110: Type expected.");
    }
    char *number = source_alloc(l->source->arena, 48);
    n->kind = N_TYPE_LITERAL;
    n->number = -l->token.number;
    snprintf(number, 48, "%.17g", n->number);
    n->text = number;
    n->flags = TOK_NUMBER;
    lex_next(l);
  } else if (l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
             token_is(l, "true") || token_is(l, "false")) {
    n->kind = N_TYPE_LITERAL;
    n->text = l->token.text;
    n->number = l->token.number;
    n->flags = l->token.kind;
    lex_next(l);
  } else if (token_is(l, "import")) {
    lex_next(l);
    token_expect(l, "(");
    if (l->token.kind != TOK_STRING) {
      source_error(l->source, l->token.start, "expected a type import path");
    }
    const char *module = parse_name(p);
    token_expect(l, ")");
    token_expect(l, ".");
    const char *name = parse_name(p);
    if (!strcmp(module, "ziran")) {
      /* Published ZX signatures are parsed without a module import list. */
      n->text = name;
      n->flags |= F_TYPE_ONLY;
    } else {
      Node *request = source_node(l->source, N_IMPORT, n->start);
      request->text = module;
      request->flags = F_TYPE_ONLY;
      Node *binding = request->items = source_node(l->source, N_BIND, n->start);
      binding->text = name;
      binding->a = source_node(l->source, N_NAME, n->start);
      char *alias = source_alloc(l->source->arena, 48);
      snprintf(alias, 48, "[[TypeImport%zu]]", n->start);
      binding->a->text = n->text = alias;
      request->next = p->synthetic_imports;
      p->synthetic_imports = request;
    }
  } else {
    parse_strict_identifier(p);
    n->text = parse_name(p);
    if (!strcmp(n->text, "void") && token_is(l, ".")) {
      source_syntax_error(l->source, l->token.start, "TS1005: ';' expected.");
    }
    if (!strcmp(n->text, "this") && p->this_type_context == THIS_TYPE_INVALID) {
      source_diagnostic(
          n->source, n->start,
          "TS2526: A 'this' type is available only in a non-static member "
          "of a class or interface.");
      /* Stop the checker from resolving this invalid reference against an
       * enclosing class after nested functions have been lowered. */
      n->text = "any";
      return type_suffix(p, n);
    }
    /* The polymorphic this type is a keyword, not a qualified type name. */
    while (strcmp(n->text, "this") && token_is(l, ".")) {
      size_t dot_end = l->token.end;
      lex_next(l);
      if (token_is(l, "<")) {
        source_diagnostic(
            l->source, dot_end - 1,
            "TS8020: JSDoc types can only be used inside documentation comments.");
        break;
      }
      if (l->token.line_break_before &&
          (token_is(l, "namespace") || token_is(l, "class") ||
           token_is(l, "interface") || token_is(l, "function"))) {
        source_syntax_error(l->source, dot_end, "TS1003: Identifier expected.");
      }
      if (l->token.kind != TOK_NAME) {
        source_error(l->source, l->token.start, "expected a qualified type name");
      }
      const char *right = parse_name(p);
      size_t length = strlen(n->text) + strlen(right) + 2;
      char *name = source_alloc(l->source->arena, length);
      snprintf(name, length, "%s.%s", n->text, right);
      n->text = name;
    }
    if (!strcmp(n->text, "JSX.Element")) {
      n->text = "Element";
    }
  }
  if (n->kind == N_TYPE_NAME && !l->token.line_break_before && token_take(l, "<")) {
    Node *tail = NULL;
    do {
      if (l->token.kind == TOK_END) {
        source_syntax_error(l->source, l->token.start, "TS1005: '>' expected.");
      }
      parse_append(&n->items, &tail, parse_type(p));
    } while (token_take(l, ","));
    if (!split_type_close(l)) {
      if (l->token.invalid_before && !token_is(l, ">")) {
        /* Leave the next valid token for the surrounding declaration. */
        p->syntax_error = 1;
      } else {
        token_expect(l, ">");
      }
    }
  }
  return type_suffix(p, n);
}

/* An additional extends keyword starts a second heritage clause. It does
 * not introduce a conditional type at this level. */
Node *parse_heritage_type(Parser *p) {
  return type_atom(p);
}

static Node *intersection(Parser *p) {
  Node *left = type_atom(p);
  while (token_take(&p->lex, "&")) {
    Node *both = source_node(p->lex.source, N_TYPE_INTERSECTION, left->start);
    both->a = left;
    both->b = type_atom(p);
    left = both;
  }
  return left;
}

static Node *type_expression(Parser *p, int allow_predicate) {
  if (token_is(&p->lex, ")") || token_is(&p->lex, ",")) {
    source_syntax_error(p->lex.source, p->lex.token.start, "TS1110: Type expected.");
  }
  Lexer *l = &p->lex;
  if (allow_predicate && token_is(l, "asserts")) {
    Lexer look = *l;
    lex_next(&look);
    if (look.token.kind == TOK_NAME) {
      Node *n = source_node(l->source, N_TYPE_PREDICATE, l->token.start);
      *l = look;
      n->text = parse_name(p);
      n->flags = F_ASSERTS;
      if (token_take(l, "is")) {
        n->a = parse_type(p);
      }
      return n;
    }
  }
  // TypeScript permits a leading separator for readable multiline unions.
  token_take(l, "|");
  Node *n = intersection(p);
  if (allow_predicate && !l->token.line_break_before && token_take(l, "is")) {
    if (n->kind != N_TYPE_NAME || n->items) {
      source_error(l->source, n->start, "expected a predicate parameter name");
    }
    n->kind = N_TYPE_PREDICATE;
    n->a = type_expression(p, 0);
    return n;
  }
  while (token_take(l, "|")) {
    Node *un = source_node(l->source, N_TYPE_UNION, n->start);
    un->a = n;
    un->b = intersection(p);
    n = un;
  }
  if (token_take(l, "extends")) {
    Node *test = source_node(l->source, N_TYPE_CONDITIONAL, n->start);
    test->a = n;
    test->b = parse_type(p);
    token_expect(l, "?");
    test->c = parse_type(p);
    token_expect(l, ":");
    test->d = parse_type(p);
    return test;
  }
  return n;
}

Node *parse_type(Parser *p) {
  return type_expression(p, 1);
}

/* In a declaration the annotation ends before a default or a separator.
 * In contrast, a tuple slot, conditional type or assertion expression may
 * legitimately be followed by a question mark. */
Node *parse_binding_type(Parser *p, int parameter) {
  Lexer *l = &p->lex;
  Node *type = type_expression(p, 0);
  if (!l->token.line_break_before && token_is(l, "is")) {
    parse_expected(p, ",");
    lex_next(l);
    if (l->token.kind == TOK_NAME) {
      parse_expected(p, ",");
      parse_type(p);
    }
  }
  if (type->kind == N_TYPE_QUERY && l->token.kind == TOK_NAME &&
      !l->token.line_break_before) {
    parse_expected(p, ",");
    parse_name(p);
    if (token_is(l, "(")) {
      parse_expected(p, ",");
      parse_parameters(p, 1);
      if (!token_take(l, "=>")) {
        parse_expected(p, "=>");
      }
      if (token_is(l, "{")) {
        parse_statement(p);
      }
    }
  }
  if (!l->token.line_break_before && (token_is(l, "?") || token_is(l, "!"))) {
    int nullable = token_is(l, "?");
    source_diagnostic(
        l->source, type->start,
        "TS17019: '%c' at the end of a type is not valid TypeScript syntax.",
        nullable ? '?' : '!');
    lex_next(l);
    return nullable ? nullable_type(type) : type;
  }
  if (type->kind != N_TYPE_NAME || strcmp(type->text, "function") ||
      !token_is(l, "(") || l->token.line_break_before) {
    return type;
  }
  /* A JSDoc function type leaves a parenthesized expression where a comma
   * should separate declarations. Recover the list using parameter grammar
   * so nested types and the following declaration remain synchronized. */
  source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
  p->syntax_error = 1;
  Lexer first = *l;
  lex_next(&first);
  int empty = token_is(&first, ")");
  int construct = token_take(&first, "new") && token_is(&first, ":");
  if (construct) {
    source_syntax_diagnostic(l->source, first.token.start,
                             "TS1109: Expression expected.");
  }
  Node *params = parse_parameters(p, 1);
  int arrow = !construct && (empty || (params && params->annotation));
  if (token_is(l, ":")) {
    if (!arrow) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
    }
    lex_next(l);
    size_t start = l->token.start;
    int is_void = token_is(l, "void");
    parse_type(p);
    if (arrow) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: '=>' expected.");
    } else if (parameter && token_is(l, ")")) {
      if (is_void) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1109: Expression expected.");
      } else {
        source_syntax_diagnostic(l->source, start,
                                 "TS1434: Unexpected keyword or identifier.");
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1128: Declaration or statement expected.");
      }
    }
  } else if (construct) {
    /* The colon after new ends the expression. The inner closing token is
     * unmatched, as is a second closing token in parameter position. */
    source_syntax_diagnostic(l->source, l->previous_end - 1, "TS1005: ';' expected.");
    if (parameter && token_is(l, ")")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1128: Declaration or statement expected.");
    }
  } else if (empty) {
    source_syntax_diagnostic(l->source, first.token.start,
                             "TS1109: Expression expected.");
  } else if (parameter && token_is(l, ")")) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
  }
  return type;
}

/* Predicates are return annotations, never the asserted type. A nested
 * function type can still have a predicate in its own return position. */
Node *parse_assertion_type(Parser *p) {
  return type_expression(p, 0);
}

Node *parse_pattern(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = source_node(l->source, N_NAME, l->token.start);
  if (!token_is(l, "[") && !token_is(l, "{")) {
    if (token_is(l, "#")) {
      size_t hash_at = l->token.start;
      token_take(l, "#");
      const char *key = private_identifier(p, hash_at);
      source_diagnostic(
          l->source, hash_at,
          "TS18016: Private identifiers are not allowed outside class bodies.");
      n->name_start = hash_at;
      n->text = key ? key : "?";
      return n;
    }
    if (l->token.kind != TOK_NAME) {
      source_syntax_error(l->source, l->token.start, "TS1003: Identifier expected.");
    }
    parse_binding_name(p);
    n->text = parse_name(p);
    return n;
  }
  int array = token_is(l, "[");
  const char *end = array ? "]" : "}";
  n->kind = array ? N_ARRAY : N_OBJECT;
  lex_next(l);
  Node *tail = NULL;
  while (!token_take(l, end)) {
    if (array && !frontend_javascript_source(l->source) &&
        (l->token.kind == TOK_NUMBER || l->token.kind == TOK_STRING ||
         parse_keyword(l))) {
      /* A statement keyword or literal cannot start a binding. Recover
       * statements until the matching bracket, keeping the outer delimiter. */
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1181: Array element destructuring pattern expected.");
      p->syntax_error = 1;
      int in_condition = 0;
      while (l->token.kind != TOK_END && !token_is(l, "]") && !token_is(l, ")") &&
             !token_is(l, ";")) {
        if (token_is(l, "for") || token_is(l, "while") || token_is(l, "if") ||
            token_is(l, "switch")) {
          if (in_condition) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1109: Expression expected.");
          }
          lex_next(l);
          if (!token_take(l, "(")) {
            parse_expected(p, "(");
          }
          in_condition = 1;
        } else {
          lex_next(l);
        }
      }
      if (token_is(l, "]")) {
        parse_expected(p, ";");
        lex_next(l);
        if (token_is(l, ")") || token_is(l, "=")) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1128: Declaration or statement expected.");
        }
      }
      return n;
    }
    if (array && token_take(l, ",")) {
      parse_append(&n->items, &tail, source_node(l->source, N_EMPTY, l->token.start));
      continue;
    }
    Node *b = source_node(l->source, N_BIND, l->token.start);
    if (token_take(l, "...")) {
      b->flags |= F_REST;
      b->a = parse_pattern(p);
      if (!array && b->a->kind != N_NAME) {
        source_error(l->source, b->start,
                     "TS2501: A rest element cannot contain a binding pattern.");
      }
      if (token_is(l, "=")) {
        source_error(l->source, l->token.start,
                     "TS1186: A rest element cannot have an initializer.");
      }
      Lexer after = *l;
      if (token_take(&after, ",") && token_is(&after, end) &&
          !frontend_javascript_source(l->source)) {
        source_diagnostic(l->source, l->token.start,
                          "TS1013: A rest parameter or binding pattern may not have a "
                          "trailing comma.");
      } else if (!token_is(l, end)) {
        source_diagnostic(
            l->source, b->a->start,
            "TS2462: A rest element must be last in a destructuring pattern.");
      }
    } else if (array) {
      b->a = parse_pattern(p);
    } else if (token_take(l, "[")) {
      /* A computed key is evaluated when the pattern is bound. */
      b->c = parse_expression(p, 2);
      /* Keep the expression for evaluation, and its stable property name for
       * contextual typing, ambient projections and object rest exclusion. */
      if (b->c->kind == N_STRING) {
        b->text = b->c->text;
      } else if (b->c->kind == N_NUMBER) {
        char key[48];
        zx_format_number(b->c->number, key, sizeof key);
        b->text = source_text(l->source->arena, key, strlen(key));
      }
      token_expect(l, "]");
      token_expect(l, ":");
      b->a = parse_pattern(p);
    } else if (token_is(l, "#")) {
      size_t hash_at = l->token.start;
      token_take(l, "#");
      const char *key = private_identifier(p, hash_at);
      b->name_start = hash_at;
      b->text = key ? key : "?";
      if (token_take(l, ":")) {
        b->a = parse_pattern(p);
      } else {
        /* Private names never bind shorthand; require the explicit colon. */
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ':' expected.");
        p->syntax_error = 1;
        b->a = source_node(l->source, N_NAME, b->start);
        b->a->text = b->text;
      }
    } else {
      int shorthand = l->token.kind == TOK_NAME && !parse_keyword(l);
      b->text = parse_property_name(p);
      if (token_take(l, ":")) {
        int keyword = parse_keyword(l);
        if (keyword) {
          source_syntax_diagnostic(
              l->source, l->token.start,
              "TS1359: Identifier expected. '%s' is a reserved word here.",
              l->token.text);
          p->syntax_error = 1;
        }
        b->a = parse_pattern(p);
        if (keyword) {
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: ':' expected.");
        }
      } else {
        if (p->static_block && !strcmp(b->text, "await") &&
            !frontend_javascript_source(l->source)) {
          source_diagnostic(
              l->source, b->start,
              "TS1359: Identifier expected. 'await' is a reserved word here.");
        }
        if (!shorthand) {
          if (frontend_javascript_source(l->source)) {
            source_syntax_error(l->source, l->token.start, "TS1005: ':' expected.");
          }
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: ':' expected.");
          p->syntax_error = 1;
        }
        b->a = source_node(l->source, N_NAME, b->start);
        b->a->text = b->text;
      }
    }
    if (token_take(l, "=")) {
      b->b = parse_expression(p, 2);
      parse_infer_class_name(b->a, b->b);
    }
    parse_append(&n->items, &tail, b);
    if (!array && !frontend_javascript_source(l->source) && token_is(l, "?")) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
      p->syntax_error = 1;
      lex_next(l);
    }
    if (!token_is(l, end)) {
      token_expect(l, ",");
    }
  }
  return n;
}

static Node *parameters(Parser *p, int allow_rest, int constructor) {
  Lexer *l = &p->lex;
  token_expect(l, "(");
  Node *head = NULL, *tail = NULL;
  int optional = 0;
  while (!token_take(l, ")")) {
    if (token_is(l, ",") ||
        (!frontend_javascript_source(l->source) && token_is(l, ":"))) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1138: Parameter declaration expected.");
      p->syntax_error = 1;
      lex_next(l);
      continue;
    }
    Node *n = source_node(l->source, N_PARAM, l->token.start);
    int rest = 0;
    if (token_is(l, "...")) {
      if (!allow_rest) {
        source_error(l->source, l->token.start, "rest parameters are unsupported");
      }
      lex_next(l);
      rest = 1;
    }
    if (token_is(l, "@")) {
      while (token_take(l, "@")) {
        parse_expression(p, 2);
      }
      if (token_is(l, "this")) {
        source_syntax_diagnostic(l->source, n->start,
                                 "TS1433: Neither decorators nor modifiers may be "
                                 "applied to 'this' parameters.");
        p->syntax_error = 1;
      } else {
        source_diagnostic(l->source, n->start,
                          "TS1206: Decorators are not valid here.");
      }
    }
    if (rest) {
      n->flags |= F_REST;
    }
    if (!frontend_javascript_source(l->source)) {
      if (rest && parse_keyword(l)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1359: Identifier expected. '%s' is a reserved word "
                                 "that cannot be used here.",
                                 l->token.text);
        p->syntax_error = 1;
        if (token_is(l, "while") || token_is(l, "for") || token_is(l, "if") ||
            token_is(l, "switch")) {
          lex_next(l);
          if (!token_is(l, "(")) {
            parse_expected(p, "(");
          }
          continue;
        }
      }
      if (token_is(l, "async") || token_is(l, "public") || token_is(l, "private") ||
          token_is(l, "protected") || token_is(l, "readonly")) {
        Lexer after = *l;
        lex_next(&after);
        if (token_is(&after, "this")) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1433: Neither decorators nor modifiers may be "
                                   "applied to 'this' parameters.");
          p->syntax_error = 1;
          *l = after;
        }
      }
      int visibility = 0, override = 0;
      while (token_is(l, "public") || token_is(l, "private") ||
             token_is(l, "override") || token_is(l, "protected") ||
             token_is(l, "readonly")) {
        Lexer after = *l;
        lex_next(&after);
        /* A modifier followed by punctuation is itself the parameter name. */
        if (after.token.kind != TOK_NAME && !token_is(&after, "[") &&
            !token_is(&after, "{") && !token_is(&after, "...")) {
          break;
        }
        if (!constructor) {
          source_diagnostic(l->source, l->token.start,
                            "TS2369: A parameter property is only allowed in a "
                            "constructor implementation.");
        } else if (token_is(l, "override")) {
          if (override) {
            source_diagnostic(l->source, l->token.start,
                              "TS1030: 'override' modifier already seen.");
          } else if (n->flags & F_READONLY) {
            source_diagnostic(
                l->source, l->token.start,
                "TS1029: 'override' modifier must precede 'readonly' modifier.");
          }
          override = 1;
          n->flags |= F_PARAMETER_PROPERTY;
        } else if (token_is(l, "readonly")) {
          if (n->flags & F_READONLY) {
            source_diagnostic(l->source, l->token.start,
                              "TS1030: 'readonly' modifier already seen.");
          }
          n->flags |= F_PARAMETER_PROPERTY | F_READONLY;
        } else {
          if (visibility > 1) {
            *l = after;
            continue;
          }
          if (visibility) {
            source_diagnostic(l->source, l->token.start,
                              "TS1028: Accessibility modifier already seen.");
          } else if (override) {
            source_diagnostic(l->source, l->token.start,
                              "TS1029: '%s' modifier must precede 'override' modifier.",
                              l->token.text);
          } else if (n->flags & F_READONLY) {
            source_diagnostic(l->source, l->token.start,
                              "TS1029: '%s' modifier must precede 'readonly' modifier.",
                              l->token.text);
          }
          visibility++;
          n->flags |= F_PARAMETER_PROPERTY;
          if (token_is(l, "private")) {
            n->flags |= F_PRIVATE;
          } else if (token_is(l, "protected")) {
            n->flags |= F_PROTECTED;
          }
        }
        *l = after;
      }
      if ((n->flags & F_PARAMETER_PROPERTY) && token_take(l, "...")) {
        source_diagnostic(
            l->source, n->start,
            "TS1317: A parameter property cannot be declared using a rest parameter.");
        n->flags |= F_REST;
        rest = 1;
      }
    }
    if (token_is(l, "#")) {
      size_t hash_at = l->token.start;
      token_take(l, "#");
      const char *key = private_identifier(p, hash_at);
      source_diagnostic(l->source, hash_at,
                        "TS18009: Private identifiers cannot be used as parameters.");
      n->a = source_node(l->source, N_NAME, hash_at);
      n->a->name_start = hash_at;
      n->a->text = key ? key : "?";
    } else {
      n->a = parse_pattern(p);
    }
    int receiver = n->a->kind == N_NAME && !strcmp(n->a->text, "this") &&
                   !frontend_javascript_source(l->source);
    if (token_is(l, "?")) {
      if (receiver) {
        parse_expected(p, ",");
      }
      n->name_start = l->token.start;
      lex_next(l);
      if (rest) {
        source_diagnostic(l->source, n->name_start,
                          "TS1047: A rest parameter cannot be optional.");
      }
      n->flags |= F_OPTIONAL;
    }
    if (token_take(l, ":")) {
      int outer_this = p->this_type_context;
      if (constructor) {
        p->this_type_context = THIS_TYPE_INVALID;
      }
      n->annotation = parse_binding_type(p, 1);
      p->this_type_context = outer_this;
    }
    if (receiver && token_is(l, "=")) {
      /* A this parameter ends after its type. Treat a default as a
       * misplaced binding and recover up to the parameter delimiter. */
      parse_expected(p, ",");
      lex_next(l);
      if (parse_keyword(l)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1359: Identifier expected. '%s' is a reserved word "
                                 "that cannot be used here.",
                                 l->token.text);
      } else if (l->token.kind != TOK_NAME) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1003: Identifier expected.");
      }
      if (!token_is(l, ")") && !token_is(l, ",")) {
        token_take(l, "new");
        if (l->token.kind == TOK_NAME) {
          parse_name(p);
        } else {
          parse_expression(p, 2);
        }
        if (token_is(l, "(")) {
          parse_expected(p, ",");
          lex_next(l);
          if (token_is(l, ")")) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1109: Expression expected.");
          } else {
            parse_expression(p, 1);
          }
          if (token_take(l, ")") && token_is(l, ")")) {
            parse_expected(p, ";");
            Lexer result = *l;
            lex_next(&result);
            if (token_is(&result, ":")) {
              source_syntax_diagnostic(l->source, result.token.start,
                                       "TS1128: Declaration or statement expected.");
              lex_next(&result);
              if (result.token.kind == TOK_NAME) {
                source_syntax_diagnostic(l->source, result.token.start,
                                         "TS1434: Unexpected keyword or identifier.");
              }
            }
          }
        }
      }
    } else if (token_take(l, "=")) {
      if (n->flags & F_OPTIONAL) {
        source_diagnostic(
            l->source, n->start,
            "TS1015: Parameter cannot have question mark and initializer.");
      }
      if (rest) {
        source_diagnostic(l->source, n->a->start,
                          "TS1048: A rest parameter cannot have an initializer.");
      }
      n->b = parse_expression(p, 2);
      n->flags |= F_OPTIONAL;
    }
    if (!(n->flags & F_OPTIONAL) && !rest && optional) {
      source_diagnostic(l->source, n->start,
                        "TS1016: A required parameter cannot follow an optional "
                        "parameter.");
    }
    optional |= !!(n->flags & F_OPTIONAL) && !n->b;
    parse_append(&head, &tail, n);
    if (!token_is(l, ")")) {
      size_t comma = l->token.start;
      if (!frontend_javascript_source(l->source) && token_is(l, "=>")) {
        /* The parameter list is still open. Recover a misplaced arrow as
         * a list separator and synchronize at the next closing delimiter. */
        parse_expected(p, ",");
        lex_next(l);
        while (l->token.kind != TOK_END && !token_is(l, ")")) {
          if (token_is(l, ";")) {
            parse_expected(p, ",");
            lex_next(l);
            break;
          }
          if (!token_take(l, ",")) {
            parse_expression(p, 2);
          }
        }
        if (!token_take(l, ")")) {
          source_syntax_error(l->source, l->token.start, "TS1005: ')' expected.");
        }
        break;
      }
      if (!frontend_javascript_source(l->source) && token_is(l, "{")) {
        source_syntax_diagnostic(l->source, comma, "TS1005: ',' expected.");
        p->syntax_error = 1;
        continue;
      }
      token_expect(l, ",");
      if (rest && (!token_is(l, ")") || !p->ambient)) {
        source_diagnostic(
            l->source, token_is(l, ")") ? comma : n->start,
            token_is(l, ")")
                ? "TS1013: A rest parameter or binding pattern may not have a trailing "
                  "comma."
                : "TS1014: A rest parameter must be last in a parameter list.");
      }
    }
  }
  return head;
}

Node *parse_parameters(Parser *p, int allow_rest) {
  return parameters(p, allow_rest, 0);
}

Node *parse_constructor_parameters(Parser *p) {
  return parameters(p, 1, 1);
}

Node *compiler_parse_type(Source *s) {
  Parser p = {.lex = {.source = s}};
  lex_next(&p.lex);
  Node *n = parse_type(&p);
  if (p.lex.token.kind != TOK_END) {
    source_error(s, p.lex.token.start, "invalid public type");
  }
  return n;
}
