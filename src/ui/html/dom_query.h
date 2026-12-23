/* The selectors of querySelector, matches and closest. They are read with the tokenizer
 * of the style sheets and matched on the live tree. */

typedef struct Selector Selector;

typedef enum {
  SELECT_TAG,
  SELECT_ID,
  SELECT_CLASS,
  SELECT_ATTRIBUTE,
  SELECT_STATE,
  SELECT_NTH,
  SELECT_ANY,
  SELECT_NOT,
  SELECT_HAS,
  SELECT_BARE,   /* an element without a namespace */
  SELECT_ANCHOR, /* the element of which :has() asks */
  SELECT_PSEUDO_ELEMENT
} SelectKind;

typedef struct SelectorPart {
  SelectKind kind;
  char *name, *value;
  char operator;   /* of an attribute: 0 for any value */
  int fold;        /* whether an attribute's value ignores case; -1 asks its name */
  int a, b;        /* an + b */
  Selector *among; /* the argument of :is(), :not(), :has() and `of` */
  struct SelectorPart *next;
} SelectorPart;

typedef struct SelectorCompound {
  SelectorPart *parts;
  char combinator; /* between this and the one on its left: ' ', '>', '+' or '~' */
  struct SelectorCompound *left;
} SelectorCompound;

struct Selector {
  SelectorCompound *last;
  struct Selector *next;
};

typedef struct {
  const char *at;
  CssLexeme token;
  void *memory; /* everything that was read, linked by the first word of each piece */
  int depth, in_has;
} SelectorReader;

static void *selector_memory(SelectorReader *reader, size_t size) {
  void **piece = calloc(1, sizeof(void *) * 2 + size);
  if (!piece) {
    zx_error("out of memory");
  }
  *piece = reader->memory;
  reader->memory = piece;
  return piece + 2;
}

static void selector_free(SelectorReader *reader) {
  while (reader->memory) {
    void **piece = reader->memory;
    reader->memory = *piece;
    free(piece);
  }
}

static char *selector_text(SelectorReader *reader, const char *text) {
  return strcpy(selector_memory(reader, strlen(text) + 1), text);
}

static void selector_advance(SelectorReader *reader) {
  css_token_next(&reader->at, &reader->token);
}

static int selector_space(SelectorReader *reader) {
  int space = 0;
  while (reader->token.kind == CSS_TOKEN_WHITESPACE) {
    space = 1;
    selector_advance(reader);
  }
  return space;
}

static int selector_sign(const SelectorReader *reader, char sign) {
  return reader->token.kind == CSS_TOKEN_DELIM && reader->token.text[0] == sign &&
         !reader->token.text[1];
}

static int selector_word(const SelectorReader *reader, CssTokenKind kind) {
  return reader->token.kind == kind && !reader->token.truncated;
}

static SelectorPart *selector_part(SelectorReader *reader, SelectKind kind,
                                   const char *name) {
  SelectorPart *part = selector_memory(reader, sizeof *part);
  part->kind = kind;
  part->name = selector_text(reader, name);
  return part;
}

/* The namespace before a name can be any or none: a query has no names for others.
 * Returns whether it is none. */
static int selector_namespace(SelectorReader *reader) {
  const char *after = reader->at;
  CssLexeme following;
  css_token_next(&after, &following);
  int any = selector_sign(reader, '*') && following.kind == CSS_TOKEN_DELIM &&
            !strcmp(following.text, "|");
  if (any) {
    css_token_next(&after, &following);
    if (following.kind == CSS_TOKEN_IDENT || following.text[0] == '*') {
      selector_advance(reader);
      selector_advance(reader);
    }
  } else if (selector_sign(reader, '|')) {
    selector_advance(reader);
    return 1;
  }
  return 0;
}

/* What closes a bracket. The end of the text closes all that are open. */
static int selector_closed(const SelectorReader *reader, int end) {
  return (int)reader->token.kind == end || !reader->token.kind;
}

static SelectorPart *selector_attribute(SelectorReader *reader) {
  selector_advance(reader);
  selector_space(reader);
  selector_namespace(reader);
  if (!selector_word(reader, CSS_TOKEN_IDENT)) {
    return NULL;
  }
  SelectorPart *part = selector_part(reader, SELECT_ATTRIBUTE, reader->token.text);
  selector_advance(reader);
  selector_space(reader);
  if (!selector_closed(reader, ']')) {
    if (reader->token.kind != CSS_TOKEN_DELIM ||
        !strchr("=~|^$*", reader->token.text[0])) {
      return NULL;
    }
    part->operator= reader->token.text[0];
    if (part->operator!= '=') {
      selector_advance(reader);
      if (!selector_sign(reader, '=')) {
        return NULL;
      }
    }
    selector_advance(reader);
    selector_space(reader);
    if (!selector_word(reader, CSS_TOKEN_IDENT) &&
        !selector_word(reader, CSS_TOKEN_STRING)) {
      return NULL;
    }
    part->value = selector_text(reader, reader->token.text);
    part->fold = -1;
    selector_advance(reader);
    selector_space(reader);
    if (reader->token.kind == CSS_TOKEN_IDENT &&
        (!strcasecmp(reader->token.text, "i") ||
         !strcasecmp(reader->token.text, "s"))) {
      part->fold = tolower((unsigned char)reader->token.text[0]) == 'i';
      selector_advance(reader);
      selector_space(reader);
    }
  }
  if (!selector_closed(reader, ']')) {
    return NULL;
  }
  selector_advance(reader);
  return part;
}

static Selector *selector_list(SelectorReader *reader, int relative, int forgiving,
                               int end);

/* The text up to the closing bracket, or up to `of` if AMONG says so. */
static char *selector_argument(SelectorReader *reader, int among) {
  selector_space(reader);
  const char *begin = reader->token.start;
  int depth = 0;
  while (reader->token.kind && (depth || reader->token.kind != ')') &&
         !(among && reader->token.kind == CSS_TOKEN_IDENT &&
           !strcasecmp(reader->token.text, "of"))) {
    depth += (reader->token.kind == '(' || reader->token.kind == CSS_TOKEN_FUNCTION) -
             (reader->token.kind == ')');
    selector_advance(reader);
  }
  size_t length = (size_t)(reader->token.start - begin);
  while (length && strchr(" \t\n\r\f", begin[length - 1])) {
    length--;
  }
  char *text = selector_memory(reader, length + 1);
  memcpy(text, begin, length);
  return text;
}

static SelectorPart *selector_function(SelectorReader *reader) {
  const char *name = reader->token.text;
  SelectKind kind = token_in("is where matches -webkit-any", name) ? SELECT_ANY
                    : !strcmp(name, "not")                         ? SELECT_NOT
                    : !strcmp(name, "has")                         ? SELECT_HAS
                    : token_in("nth-child nth-last-child nth-of-type "
                               "nth-last-of-type",
                               name)
                        ? SELECT_NTH
                    : token_in("lang dir state host host-context", name) ? SELECT_STATE
                                                                         : SELECT_TAG;
  if (kind == SELECT_TAG || (kind == SELECT_HAS && reader->in_has)) {
    return NULL;
  }
  reader->in_has += kind == SELECT_HAS;
  SelectorPart *part = selector_part(reader, kind, name);
  selector_advance(reader);
  if (kind == SELECT_STATE) {
    part->value = selector_argument(reader, 0);
    if (!*part->value || !selector_closed(reader, ')')) {
      return NULL;
    }
  } else if (kind == SELECT_NTH) {
    if (!css_nth_parse(selector_argument(reader, !strstr(part->name, "of-type")),
                       &part->a, &part->b)) {
      return NULL;
    }
    if (reader->token.kind == CSS_TOKEN_IDENT) {
      selector_advance(reader);
      part->among = selector_list(reader, 0, 0, ')');
      if (!part->among) {
        return NULL;
      }
    }
  } else {
    part->among = selector_list(reader, kind == SELECT_HAS,
                                token_in("is where", part->name), ')');
    if (!part->among && !token_in("is where", part->name)) {
      return NULL;
    }
  }
  if (!selector_closed(reader, ')')) {
    return NULL;
  }
  reader->in_has -= kind == SELECT_HAS;
  selector_advance(reader);
  return part;
}

/* A part of an element with an argument, such as `::part(name)`. */
static SelectorPart *selector_element_function(SelectorReader *reader) {
  if (!token_in("cue highlight part picker slotted view-transition-group "
                "view-transition-image-pair view-transition-new view-transition-old",
                reader->token.text)) {
    return NULL;
  }
  char *name = selector_text(reader, reader->token.text);
  selector_advance(reader);
  char *argument = selector_argument(reader, 0);
  if (!*argument || !selector_closed(reader, ')')) {
    return NULL;
  }
  size_t size = strlen(name) + strlen(argument) + 3;
  char *whole = selector_memory(reader, size);
  snprintf(whole, size, "%s(%s)", name, argument);
  selector_advance(reader);
  return selector_part(reader, SELECT_PSEUDO_ELEMENT, whole);
}

/* A state such as `:checked`, or a part of an element such as `::before`. */
static SelectorPart *selector_pseudo(SelectorReader *reader) {
  selector_advance(reader);
  int element = reader->token.kind == ':';
  if (element) {
    selector_advance(reader);
  }
  for (char *c = reader->token.text; *c && (reader->token.kind == CSS_TOKEN_IDENT ||
                                            reader->token.kind == CSS_TOKEN_FUNCTION);
       c++) {
    *c = (char)html_ascii_lower((unsigned char)*c);
  }
  if (selector_word(reader, CSS_TOKEN_FUNCTION)) {
    return element ? selector_element_function(reader) : selector_function(reader);
  }
  if (!selector_word(reader, CSS_TOKEN_IDENT)) {
    return NULL;
  }
  const char *name = reader->token.text;
  element |= token_in("before after first-letter first-line", name);
  if (element ? !token_in("before after first-letter first-line marker placeholder "
                          "selection backdrop file-selector-button cue "
                          "details-content",
                          name) &&
                    strncmp(name, "-webkit-", 8)
              : !token_in("root scope empty first-child last-child only-child "
                          "first-of-type last-of-type only-of-type hover active focus "
                          "focus-within focus-visible target visited link any-link "
                          "enabled disabled checked indeterminate default required "
                          "optional valid invalid user-valid user-invalid in-range "
                          "out-of-range placeholder-shown read-only read-write defined "
                          "fullscreen modal popover-open open autofill host playing "
                          "paused picture-in-picture",
                          name)) {
    return NULL;
  }
  SelectorPart *part =
      selector_part(reader, element ? SELECT_PSEUDO_ELEMENT : SELECT_STATE, name);
  selector_advance(reader);
  return part;
}

static SelectorCompound *selector_compound(SelectorReader *reader) {
  SelectorCompound *compound = selector_memory(reader, sizeof *compound);
  SelectorPart **end = &compound->parts;
  if (selector_namespace(reader)) {
    *end = selector_part(reader, SELECT_BARE, "");
    end = &(*end)->next;
  }
  if (selector_word(reader, CSS_TOKEN_IDENT) || selector_sign(reader, '*')) {
    *end = selector_part(reader, SELECT_TAG, reader->token.text);
    end = &(*end)->next;
    selector_advance(reader);
  }
  for (;;) {
    SelectorPart *part = NULL;
    if (reader->token.kind == CSS_TOKEN_HASH) {
      if (!reader->token.hash_id || reader->token.truncated) {
        return NULL;
      }
      part = selector_part(reader, SELECT_ID, reader->token.text);
      selector_advance(reader);
    } else if (selector_sign(reader, '.')) {
      selector_advance(reader);
      if (!selector_word(reader, CSS_TOKEN_IDENT)) {
        return NULL;
      }
      part = selector_part(reader, SELECT_CLASS, reader->token.text);
      selector_advance(reader);
    } else if (reader->token.kind == '[') {
      part = selector_attribute(reader);
    } else if (reader->token.kind == ':') {
      part = selector_pseudo(reader);
    } else {
      return compound->parts ? compound : NULL;
    }
    if (!part) {
      return NULL;
    }
    *end = part;
    end = &part->next;
  }
}

/* The combinator at the reader, or 0. SPACE tells whether white space came before. */
static char selector_combinator(SelectorReader *reader, int space, int end) {
  if (selector_sign(reader, '>') || selector_sign(reader, '+') ||
      selector_sign(reader, '~')) {
    char sign = reader->token.text[0];
    selector_advance(reader);
    selector_space(reader);
    return sign;
  }
  return space && reader->token.kind != ',' && !selector_closed(reader, end) ? ' ' : 0;
}

static SelectorCompound *selector_complex(SelectorReader *reader, int relative,
                                          int end) {
  SelectorCompound *left = NULL;
  char combinator = 0;
  if (relative) {
    left = selector_memory(reader, sizeof *left);
    left->parts = selector_part(reader, SELECT_ANCHOR, "");
    combinator = selector_combinator(reader, 1, end);
  }
  do {
    SelectorCompound *compound = selector_compound(reader);
    if (!compound) {
      return NULL;
    }
    compound->left = left;
    compound->combinator = combinator;
    left = compound;
    int space = selector_space(reader);
    combinator = selector_combinator(reader, space, end);
  } while (combinator);
  return left;
}

/* A list that ends before END. In a forgiving list, what cannot be read is left out. */
static Selector *selector_list(SelectorReader *reader, int relative, int forgiving,
                               int end) {
  Selector *list = NULL, **tail = &list;
  if (reader->depth > 32) {
    return NULL;
  }
  reader->depth++;
  for (;;) {
    selector_space(reader);
    SelectorCompound *last = selector_complex(reader, relative, end);
    int complete = last && (reader->token.kind == ',' || selector_closed(reader, end));
    if (!complete && !forgiving) {
      list = NULL;
      break;
    }
    for (int depth = 0;
         !complete && reader->token.kind &&
         (depth || (reader->token.kind != ',' && (int)reader->token.kind != end));
         selector_advance(reader)) {
      int open = reader->token.kind == '(' || reader->token.kind == '[' ||
                 reader->token.kind == CSS_TOKEN_FUNCTION;
      depth += open - (reader->token.kind == ')' || reader->token.kind == ']');
    }
    if (complete) {
      *tail = selector_memory(reader, sizeof **tail);
      (*tail)->last = last;
      tail = &(*tail)->next;
    }
    if (reader->token.kind != ',') {
      break;
    }
    selector_advance(reader);
  }
  reader->depth--;
  return list;
}

/* What a selector is matched against besides the element. */
typedef struct {
  ZxRuntime *runtime;
  Node *scope, *anchor;
  const char *pseudo; /* the part of the element that a style sheet is asked for */
} Matching;

static const char *dom_namespace(Node *);
static ZxValue found_list(ZxRuntime *, ZxValue);
static int list_matches(const Matching *, Node *, const Selector *);

static Node *sibling_element(Node *node, int back) {
  do {
    node = back ? node->previous : next(node);
  } while (node && node->html.type != HTML_ELEMENT);
  return node;
}

/* Whether the page's names of tags and attributes ignore case for NODE. */
static int folds_names(const Node *node) {
  return !node->xml && node->html.ns == HTML_NS_HTML;
}

static int same_tag(const Node *node, const char *name) {
  return !(!node->xml ? strcasecmp(node->html.name, name)
                      : strcmp(node->html.name, name));
}

static int nth_matches(const Matching *matching, Node *node, const SelectorPart *part) {
  int back = strstr(part->name, "last") != NULL, type = strstr(part->name, "type") != 0;
  if (part->among && !list_matches(matching, node, part->among)) {
    return 0;
  }
  int64_t index = 1;
  for (Node *n = sibling_element(node, !back); n; n = sibling_element(n, !back)) {
    index += type          ? !strcmp(n->html.name, node->html.name)
             : part->among ? list_matches(matching, n, part->among)
                           : 1;
  }
  index -= part->b;
  return part->a ? index % part->a == 0 && index / part->a >= 0 : !index;
}

static int attribute_value_matches(const SelectorPart *part, const char *actual,
                                   int fold) {
  size_t size = strlen(part->value), length = strlen(actual);
  if (part->operator!= '=' &&(!size || size > length)) {
    return 0;
  }
  const char *space = " \t\r\n\f";
  switch (part->operator) {
  case '=':
    return length == size &&
           !(fold ? strcasecmp(actual, part->value) : strcmp(actual, part->value));
  case '$':
    actual += length - size;
    break;
  case '|':
    if (actual[size] && actual[size] != '-') {
      return 0;
    }
    break;
  case '*':
    for (; strlen(actual) >= size; actual++) {
      if (!(fold ? strncasecmp(actual, part->value, size)
                 : strncmp(actual, part->value, size))) {
        return 1;
      }
    }
    return 0;
  case '~':
    while (*(actual += strspn(actual, space))) {
      size_t word = strcspn(actual, space);
      if (word == size && !(fold ? strncasecmp(actual, part->value, size)
                                 : strncmp(actual, part->value, size))) {
        return 1;
      }
      actual += word;
    }
    return 0;
  default:
    break;
  }
  return !(fold ? strncasecmp(actual, part->value, size)
                : strncmp(actual, part->value, size));
}

static int attribute_matches(const Node *node, const SelectorPart *part) {
  int html = folds_names(node);
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    if (html ? strcasecmp(a->name, part->name) : strcmp(a->name, part->name)) {
      continue;
    }
    /* HTML lists the attributes whose values ignore case. */
    int fold = part->fold >= 0
                   ? part->fold
                   : html && token_in("accept accept-charset align alink axis bgcolor "
                                      "charset checked clear codetype color compact "
                                      "declare defer dir direction disabled enctype "
                                      "face frame hreflang http-equiv lang language "
                                      "link media method multiple nohref noresize "
                                      "noshade nowrap readonly rel rev rules scope "
                                      "scrolling selected shape target text type "
                                      "valign valuetype vlink",
                                      a->name);
    return !part->operator|| attribute_value_matches(part, a->value, fold);
  }
  return 0;
}

/* Whether an element below NODE, or beside and after it, has NODE as its anchor. */
static int has_matches(const Matching *matching, Node *node, const Selector *list) {
  Matching inner = {matching->runtime, matching->scope, node, NULL};
  for (; list; list = list->next) {
    const SelectorCompound *lead = list->last;
    while (lead->left->left) {
      lead = lead->left;
    }
    Selector one = {list->last, NULL};
    if (lead->combinator == '>' || lead->combinator == ' ') {
      for (Node *n = first(node); n; n = following(node, n)) {
        if (n->html.type == HTML_ELEMENT && list_matches(&inner, n, &one)) {
          return 1;
        }
      }
      continue;
    }
    for (Node *beside = sibling_element(node, 0); beside;
         beside = sibling_element(beside, 0)) {
      for (Node *n = beside; n; n = following(beside, n)) {
        if (n->html.type == HTML_ELEMENT && list_matches(&inner, n, &one)) {
          return 1;
        }
      }
      if (lead->combinator == '+') {
        break;
      }
    }
  }
  return 0;
}

static int part_matches(const Matching *matching, Node *node,
                        const SelectorPart *part) {
  if (part->kind == SELECT_ANCHOR) {
    return node == matching->anchor;
  }
  if (node->html.type != HTML_ELEMENT) {
    return 0;
  }
  switch (part->kind) {
  case SELECT_TAG:
    return !strcmp(part->name, "*") || same_tag(node, part->name);
  case SELECT_ID: {
    const char *id = attribute(node, "id");
    return id && !strcmp(id, part->name);
  }
  case SELECT_CLASS:
    return token_in(attribute(node, "class"), part->name);
  case SELECT_ATTRIBUTE:
    return attribute_matches(node, part);
  case SELECT_BARE:
    return !dom_namespace(node);
  case SELECT_STATE:
    if (!strcmp(part->name, "scope")) {
      return node == matching->scope || (matching->scope->html.type == HTML_DOCUMENT &&
                                         parent(node) == matching->scope);
    }
    return state_matches(matching->runtime, node, part->name, part->value);
  case SELECT_NTH:
    return nth_matches(matching, node, part);
  case SELECT_ANY:
    return list_matches(matching, node, part->among);
  case SELECT_NOT:
    return !list_matches(matching, node, part->among);
  case SELECT_HAS:
    return has_matches(matching, node, part->among);
  case SELECT_PSEUDO_ELEMENT:
    return matching->pseudo && !strcmp(part->name, matching->pseudo);
  default:
    return 0;
  }
}

static int compound_matches(const Matching *matching, Node *node,
                            const SelectorCompound *compound) {
  for (const SelectorPart *part = compound->parts; part; part = part->next) {
    if (!part_matches(matching, node, part)) {
      return 0;
    }
  }
  const SelectorCompound *left = compound->left;
  if (!left) {
    return 1;
  }
  int beside = compound->combinator == '+' || compound->combinator == '~';
  while ((node = beside ? sibling_element(node, 1) : parent(node))) {
    if (compound_matches(matching, node, left)) {
      return 1;
    }
    if (compound->combinator == '>' || compound->combinator == '+') {
      break;
    }
  }
  return 0;
}

static int list_matches(const Matching *matching, Node *node, const Selector *list) {
  for (; list; list = list->next) {
    if (compound_matches(matching, node, list->last)) {
      return 1;
    }
  }
  return 0;
}

/* Reads the selector TEXT for the method NAME of NODE. The caller frees the reader. */
static Selector *read_selector(ZxRuntime *r, Node *node, const char *name,
                               const char *text, SelectorReader *reader) {
  *reader = (SelectorReader){.at = text};
  selector_advance(reader);
  Selector *list = selector_list(reader, 0, 0, CSS_TOKEN_EOF);
  if (!list) {
    selector_free(reader);
    char message[512];
    snprintf(message, sizeof message,
             *text ? "Failed to execute '%s' on '%s': '%.300s' is not a valid selector."
                   : "Failed to execute '%s' on '%s': The provided selector is empty.",
             name,
             node->html.type == HTML_DOCUMENT            ? "Document"
             : node->html.type == HTML_DOCUMENT_FRAGMENT ? "DocumentFragment"
                                                         : "Element",
             text);
    dom_exception(r, "SyntaxError", message);
  }
  return list;
}

/* The weight of a selector: ids count more than classes, and these more than tags. */
static int selector_weight(const SelectorCompound *compound) {
  int weight = 0;
  for (; compound; compound = compound->left) {
    for (const SelectorPart *part = compound->parts; part; part = part->next) {
      int among = 0;
      for (const Selector *one = part->among; one; one = one->next) {
        int own = selector_weight(one->last);
        among = own > among ? own : among;
      }
      weight += part->kind == SELECT_ID ? 1 << 20
                : part->kind == SELECT_CLASS || part->kind == SELECT_ATTRIBUTE ||
                        part->kind == SELECT_STATE || part->kind == SELECT_NTH
                    ? 1 << 10
                : part->kind == SELECT_PSEUDO_ELEMENT ||
                        (part->kind == SELECT_TAG && strcmp(part->name, "*"))
                    ? 1
                    : 0;
      weight += strcmp(part->name, "where") ? among : 0;
    }
  }
  return weight;
}

/* The weight of the heaviest selector in the prelude TEXT of a style rule that matches
 * NODE, or its part PSEUDO; or -1. */
static int rule_weight(ZxRuntime *r, Node *node, const char *pseudo, const char *text) {
  SelectorReader reader = {.at = text};
  selector_advance(&reader);
  Selector *list = selector_list(&reader, 0, 0, CSS_TOKEN_EOF);
  Matching matching = {r, tree_root(node), NULL, pseudo};
  int best = -1;
  for (; list; list = list->next) {
    int part = 0;
    for (const SelectorPart *p = list->last->parts; p; p = p->next) {
      part |= p->kind == SELECT_PSEUDO_ELEMENT;
    }
    if (part == (pseudo != NULL) && compound_matches(&matching, node, list->last)) {
      int weight = selector_weight(list->last);
      best = weight > best ? weight : best;
    }
  }
  selector_free(&reader);
  return best;
}

static int has_id(Node *node, const char *id) {
  const char *value = node->html.type == HTML_ELEMENT ? attribute(node, "id") : NULL;
  return value && *value && !strcmp(value, id);
}

/* The first element below ROOT with this id or, unless BY_ID, tag; or null. */
static ZxValue find_element(Node *root, const char *name, int by_id) {
  for (Node *node = first(root); node; node = following(root, node)) {
    if (by_id ? has_id(node, name)
              : node->html.type == HTML_ELEMENT && same_tag(node, name)) {
      return node->self;
    }
  }
  return zx_null();
}

/* querySelector, or with ALL querySelectorAll. */
static ZxValue query(ZxRuntime *r, Node *root, const char *text, int all) {
  SelectorReader reader;
  Selector *list =
      read_selector(r, root, all ? "querySelectorAll" : "querySelector", text, &reader);
  Matching matching = {r, root, NULL, NULL};
  ZxValue result = all ? zx_array(r, NULL, 0) : zx_null();
  for (Node *node = first(root); node; node = following(root, node)) {
    if (node->html.type == HTML_ELEMENT && list_matches(&matching, node, list)) {
      if (!all) {
        result = node->self;
        break;
      }
      push(r, result, node->self);
    }
  }
  selector_free(&reader);
  return all ? found_list(r, result) : result;
}

/* closest, or without UP matches. */
static Node *closest(ZxRuntime *r, Node *node, const char *text, int up) {
  SelectorReader reader;
  Selector *list = read_selector(r, node, up ? "closest" : "matches", text, &reader);
  Matching matching = {r, node, NULL, NULL};
  while (node &&
         (node->html.type != HTML_ELEMENT || !list_matches(&matching, node, list))) {
    node = up ? parent(node) : NULL;
  }
  selector_free(&reader);
  return node;
}
