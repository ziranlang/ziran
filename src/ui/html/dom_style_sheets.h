/* The style sheets of a page as objects: the rules of its style elements, what a script
 * changes in them, and the sheets that a script makes. The cascade reads the text of a
 * sheet, which a change makes anew. */

enum {
  SHEET_NODE,   /* the element that the sheet belongs to, or null */
  SHEET_RULES,  /* its CSSRuleList, once somebody asked for it */
  SHEET_MEDIA,  /* its MediaList */
  SHEET_SOURCE, /* the text that the rules were read from */
  SHEET_TEXT,   /* the text of the rules as they are now, or nothing if not known */
  SHEET_DISABLED,
  SHEET_BUILT,  /* whether a script made it */
  SHEET_HREF,   /* the address of an imported sheet */
  SHEET_IMPORT, /* and its rule */
  SHEET_PARTS
};

enum { MEDIA_OWNER, MEDIA_TEXT, MEDIA_PARTS };

enum {
  RULE_KIND,
  RULE_HEAD,  /* the selector, or what follows the @name */
  RULE_BODY,  /* its own declarations */
  RULE_RULES, /* the CSSRuleList of the rules in it */
  RULE_MEDIA,
  RULE_PARENT,
  RULE_SHEET,
  RULE_STYLE,
  RULE_FACTS,  /* the parts of the head that are members of their own */
  RULE_LOADED, /* the sheet of @import */
  RULE_PARTS
};

enum {
  HAS_STYLE = 1,
  HAS_RULES = 2,
  HAS_MEDIA = 4,
  STATEMENT = 8,  /* ends with a semicolon */
  NESTABLE = 16,  /* can be inside the rule of a selector */
  ONLY_OUTER = 32 /* cannot be inside another rule */
};

enum { KIND_STYLE, KIND_NESTED, KIND_FRAME, KIND_AT };

static const struct {
  const char *keyword;
  int class_number, number, has;
  const char *fields; /* the names of what isn't a property */
} rule_kinds[] = {
    [KIND_STYLE] = {"", STYLE_RULE, 1, HAS_STYLE | HAS_RULES, NULL},
    [KIND_NESTED] = {"", NESTED_RULE, 0, HAS_STYLE, NULL},
    [KIND_FRAME] = {"", FRAME_RULE, 8, HAS_STYLE, NULL},
    [KIND_AT] = {"media", MEDIA_RULE, 4, HAS_RULES | HAS_MEDIA | NESTABLE, NULL},
    {"supports", SUPPORTS_RULE, 12, HAS_RULES | NESTABLE, NULL},
    {"container", CONTAINER_RULE, 0, HAS_RULES | NESTABLE, NULL},
    {"layer", LAYER_RULE, 0, HAS_RULES | NESTABLE, NULL},
    {"scope", SCOPE_RULE, 0, HAS_RULES | NESTABLE, NULL},
    {"starting-style", STARTING_RULE, 0, HAS_RULES | NESTABLE, NULL},
    {"layer", LAYER_NAMES, 0, STATEMENT, NULL},
    {"import", IMPORT_RULE, 3, STATEMENT | HAS_MEDIA | ONLY_OUTER, NULL},
    {"namespace", NAMESPACE_RULE, 10, STATEMENT | ONLY_OUTER, NULL},
    {"font-face", FONT_FACE_RULE, 5, HAS_STYLE,
     "font-family src font-weight font-style font-stretch unicode-range font-variant "
     "font-feature-settings font-display ascent-override descent-override "
     "line-gap-override size-adjust"},
    {"page", PAGE_RULE, 6, HAS_STYLE, NULL},
    {"keyframes", KEYFRAMES_RULE, 7, HAS_RULES, NULL},
    {"-webkit-keyframes", KEYFRAMES_RULE, 7, HAS_RULES, NULL},
    {"property", PROPERTY_RULE, 0, 0, "syntax inherits initial-value"},
    {"counter-style", COUNTER_RULE, 11, 0,
     "system symbols additive-symbols negative prefix suffix range pad speak-as "
     "fallback"},
    {"font-palette-values", PALETTE_RULE, 0, 0,
     "font-family base-palette override-colors"},
    {"view-transition", TRANSITION_RULE, 0, 0, "navigation types"},
    {"position-try", POSITION_RULE, 0, HAS_STYLE, NULL},
    {"font-feature-values", FEATURE_RULE, 14, 0, NULL}};

/* Where rules are read. */
enum { IN_SHEET, IN_GROUP, IN_STYLE, IN_KEYFRAMES };

static ZxValue sheet_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue rule_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue media_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static int rule_kind(ZxValue rule) {
  return (int)list_state(rule)[RULE_KIND].number;
}

static int is_rule(ZxValue value) {
  return list_class(value) > CSS_SHEET;
}

static ZxValue sheet_part(ZxRuntime *r, int type, ZxNative access, const ZxValue *state,
                          size_t count) {
  return zx_userdata(r, &list_classes[type], NULL,
                     zx_native_closure(r, access, state, count));
}

static ZxValue rule_list(ZxRuntime *r) {
  return list_new(r, RULE_LIST, NULL, FOUND, zx_void(), zx_void(),
                  zx_array(r, NULL, 0));
}

static ZxValue media_list(ZxRuntime *r, ZxValue owner, ZxValue text) {
  ZxValue state[] = {owner, text};
  return sheet_part(r, MEDIA_LIST, media_access, state, MEDIA_PARTS);
}

/* Reading rules. */

/* `U+25-FF, U+400-4FF` for the ranges of characters in TEXT. */
static void character_ranges(const char *text, char value[CSS_VALUE]) {
  ComputedText out = {value, CSS_VALUE, 0};
  *value = 0;
  for (const char *at = text; *at; at += strcspn(at, "uU")) {
    if ((*at | 32) != 'u' || at[1] != '+') {
      at += *at != 0;
      continue;
    }
    char range[64];
    char *end;
    at += 2;
    size_t digits = strspn(at, "0123456789abcdefABCDEF"),
           open = strspn(at + digits, "?");
    unsigned long from = strtoul(at, &end, 16), to = from;
    if (open) {
      to = ((from + 1) << 4 * open) - 1;
      from <<= 4 * open;
    } else if (*end == '-') {
      to = strtoul(end + 1, &end, 16);
    }
    at = end + open;
    snprintf(range, sizeof range, from == to ? "%sU+%lX" : "%sU+%lX-%lX",
             out.length ? ", " : "", from, to);
    computed_put(&out, range);
  }
}

/* The declarations of a rule whose names aren't those of properties. */
static void read_fields(Declarations *list, const char *text, const char *fields) {
  CssDeclaration entry;
  while (css_declaration(&text, &entry)) {
    char value[CSS_VALUE];
    for (char *c = entry.name; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
    if (token_in(fields, entry.name)) {
      /* Names that a page chose keep their letters, like those of containers. */
      const char *like = token_in("symbols additive-symbols negative prefix suffix pad "
                                  "speak-as fallback",
                                  entry.name)
                             ? "container-name"
                             : entry.name;
      css_normal(like, entry.value, strlen(entry.value), value);
      if (!strcmp(entry.name, "unicode-range")) {
        character_ranges(entry.value, value);
      }
      declaration_remove(list, entry.name);
      declaration_add(list, entry.name, value, 0);
    }
  }
}

/* The size of a printed page is no property. */
static void read_page(Declarations *list, int kind, const char *text) {
  if (rule_kinds[kind].class_number == PAGE_RULE) {
    read_fields(list, text, "size page-orientation");
  }
}

static void rule_declarations(ZxRuntime *r, ZxValue rule, Declarations *list) {
  char *text = zx_to_utf8(r, list_state(rule)[RULE_BODY]);
  const char *fields = rule_kinds[rule_kind(rule)].fields;
  if (fields) {
    read_fields(list, text, fields);
  } else {
    read_page(list, rule_kind(rule), text);
    declarations_read(list, text);
  }
  free(text);
}

/* The declarations of LIST, in the order of the names in ORDER if there are some. */
static ZxValue fields_text(ZxRuntime *r, Declarations *list, const char *order) {
  RenderedText out = {0};
  for (size_t i = 0; order ? *order != 0 : i < list->count; i++) {
    char name[64];
    size_t length = order ? strcspn(order, " ") : 0;
    snprintf(name, sizeof name, "%.*s", (int)length, order ? order : "");
    const Declaration *d = order ? declaration_named(list, name) : &list->items[i];
    order = order ? order + length + (order[length] == ' ') : NULL;
    if (d) {
      text_put(&out, out.length ? " " : "");
      text_put(&out, d->name);
      text_put(&out, ": ");
      text_put(&out, d->value);
      text_put(&out, ";");
    }
  }
  return text_done(r, &out);
}

/* The declarations of a new rule in the form that it keeps. */
static ZxValue body_text(ZxRuntime *r, int kind, const char *body) {
  Declarations list = {0};
  const char *fields = rule_kinds[kind].fields;
  ZxValue text;
  if (fields) {
    read_fields(&list, body, fields);
    text = fields_text(r, &list,
                       rule_kinds[kind].class_number == FONT_FACE_RULE ? NULL : fields);
  } else {
    read_page(&list, kind, body);
    declarations_read(&list, body);
    for (size_t i = list.count; kind == KIND_FRAME && i-- > 0;) {
      if (list.items[i].important) {
        declaration_remove(&list, list.items[i].name);
      }
    }
    text = declarations_text(r, &list);
  }
  declarations_free(&list);
  return text;
}

static int selector_fits(const char *text, int nested) {
  char *whole = nested ? nested_selector("x", text) : NULL;
  SelectorReader reader = {.at = whole ? whole : text};
  selector_advance(&reader);
  int fits = selector_list(&reader, 0, 0, CSS_TOKEN_EOF) != NULL;
  selector_free(&reader);
  free(whole);
  return fits;
}

static ZxValue rule_new(ZxRuntime *r, int kind, ZxValue head, ZxValue body,
                        ZxValue parent, ZxValue sheet) {
  int has = rule_kinds[kind].has;
  ZxValue state[RULE_PARTS] = {[RULE_KIND] = zx_number(kind),
                               [RULE_HEAD] = head,
                               [RULE_BODY] = body,
                               [RULE_RULES] =
                                   has & HAS_RULES ? rule_list(r) : zx_void(),
                               [RULE_PARENT] = parent,
                               [RULE_SHEET] = sheet,
                               [RULE_FACTS] = zx_array(r, NULL, 0)};
  ZxValue rule =
      sheet_part(r, rule_kinds[kind].class_number, rule_access, state, RULE_PARTS);
  if (has & HAS_MEDIA) {
    list_state(rule)[RULE_MEDIA] = media_list(r, rule, head);
  }
  return rule;
}

static ZxValue rule_items(ZxValue rule) {
  return list_state(list_state(rule)[RULE_RULES])[LIST_ITEMS];
}

static void read_rules(ZxRuntime *r, ZxValue items, char *css, int inside,
                       ZxValue parent, ZxValue sheet);

/* `url(x)`, `url("x")` or a string at AT, which moves behind it. */
static int address_word(const char **at, char address[512]) {
  CssLexeme token;
  next_word(at, &token);
  snprintf(address, 512, "%s", token.text);
  if (token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(token.text, "url")) {
    next_word(at, &token);
    snprintf(address, 512, "%s", token.text);
    if (token.kind == CSS_TOKEN_STRING) {
      next_word(at, &token);
      return token.kind == ')';
    }
    return 0;
  }
  return token.kind == CSS_TOKEN_STRING || token.kind == CSS_TOKEN_URL;
}

/* What is between the brackets of a function that begins before AT. */
static ZxValue brackets_text(ZxRuntime *r, const char **at) {
  const char *start = *at;
  CssLexeme token;
  for (int depth = 1; depth;) {
    css_token_next(at, &token);
    depth += token.kind == '(' || token.kind == CSS_TOKEN_FUNCTION;
    depth -= token.kind == ')' || !token.kind;
  }
  return zx_utf8_bytes(r, start, (size_t)(token.start - start));
}

static ZxValue import_rule(ZxRuntime *r, int kind, const char *text, ZxValue sheet) {
  char address[512];
  RenderedText head = {0};
  ZxValue layer = zx_null(), supports = zx_null();
  if (!address_word(&text, address)) {
    return zx_void();
  }
  text_put(&head, "url(");
  text_quoted(&head, address);
  text_put(&head, ")");
  for (;;) {
    const char *after = text;
    CssLexeme token;
    next_word(&after, &token);
    int named = !strcasecmp(token.text, "layer"),
        function = token.kind == CSS_TOKEN_FUNCTION;
    if (named && layer.type == ZX_NULL && (function || token.kind == CSS_TOKEN_IDENT)) {
      layer = function ? brackets_text(r, &after) : zx_utf8(r, "");
    } else if (function && !strcasecmp(token.text, "supports")) {
      supports = brackets_text(r, &after);
    } else {
      break;
    }
    text_put(&head, " ");
    text_add(&head, token.start, (size_t)(after - token.start));
    text = after;
  }
  ZxValue rule =
      rule_new(r, kind, text_done(r, &head), zx_utf8(r, ""), zx_null(), sheet);
  ZxValue facts = list_state(rule)[RULE_FACTS];
  push(r, facts, zx_utf8(r, address));
  push(r, facts, layer);
  push(r, facts, supports);
  list_state(list_state(rule)[RULE_MEDIA])[MEDIA_TEXT] = media_form(r, text);
  return rule;
}

static ZxValue namespace_rule(ZxRuntime *r, int kind, const char *text, ZxValue sheet) {
  char address[512], prefix[64] = "";
  const char *after = text;
  CssLexeme token;
  RenderedText head = {0};
  next_word(&after, &token);
  if (token.kind == CSS_TOKEN_IDENT) {
    snprintf(prefix, sizeof prefix, "%.63s", token.text);
    text_put(&head, prefix);
    text_put(&head, " ");
    text = after;
  }
  if (!address_word(&text, address)) {
    free(head.bytes);
    return zx_void();
  }
  text_put(&head, "url(");
  text_quoted(&head, address);
  text_put(&head, ")");
  ZxValue rule =
      rule_new(r, kind, text_done(r, &head), zx_utf8(r, ""), zx_null(), sheet);
  push(r, list_state(rule)[RULE_FACTS], zx_utf8(r, address));
  push(r, list_state(rule)[RULE_FACTS], zx_utf8(r, prefix));
  return rule;
}

/* A name that a rule defines, as text and as a word of CSS. */
static int name_form(RenderedText *out, const char *text, char name[64]) {
  CssLexeme token, end;
  next_word(&text, &token);
  next_word(&text, &end);
  if (end.kind || (token.kind != CSS_TOKEN_IDENT && token.kind != CSS_TOKEN_STRING) ||
      (token.kind == CSS_TOKEN_IDENT &&
       token_in("none initial inherit unset revert revert-layer default",
                token.text))) {
    return 0;
  }
  snprintf(name, 64, "%.63s", token.text);
  for (const char *c = name; *c; c++) {
    int plain = isalnum((unsigned char)*c) || strchr("-_", *c) || *c & 0x80;
    text_put(out, plain ? "" : "\\");
    rendered_byte(out, *c);
  }
  return 1;
}

/* `(.a) to (.b)` after @scope. */
static int scope_form(ZxRuntime *r, RenderedText *out, const char *text,
                      ZxValue bounds[2]) {
  CssLexeme token;
  next_word(&text, &token);
  for (int i = 0; i < 2; i++) {
    if (i && token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "to")) {
      text_put(out, out->length ? " to " : "to ");
      next_word(&text, &token);
    } else if (i || token.kind != '(') {
      continue;
    }
    if (token.kind != '(') {
      return 0;
    }
    char *inner = zx_to_utf8(r, brackets_text(r, &text));
    RenderedText selector = {0};
    int fits = selector_fits(inner, 0);
    selector_form(&selector, inner, 0);
    text_put(out, "(");
    text_add(out, selector.bytes, selector.length);
    text_put(out, ")");
    bounds[i] = text_done(r, &selector);
    free(inner);
    if (!fits) {
      return 0;
    }
    next_word(&text, &token);
  }
  return !token.kind;
}

/* Writes what follows the name of an @rule. Returns whether it fits the rule. */
static int head_form(ZxRuntime *r, int kind, RenderedText *out, const char *text,
                     ZxValue facts) {
  char name[64];
  ZxValue bounds[2] = {zx_null(), zx_null()};
  int fits = 1;
  switch (rule_kinds[kind].class_number) {
  case CONTAINER_RULE:
    return container_form(out, text);
  case LAYER_RULE: {
    int names = layer_form(out, text);
    return names == 0 || names == 1;
  }
  case LAYER_NAMES:
    return layer_form(out, text) > 0;
  case SCOPE_RULE:
    fits = scope_form(r, out, text, bounds);
    push(r, facts, bounds[0]);
    push(r, facts, bounds[1]);
    return fits;
  case PAGE_RULE:
    selector_form(out, text, 0);
    return 1;
  case KEYFRAMES_RULE:
  case PROPERTY_RULE:
  case COUNTER_RULE:
  case PALETTE_RULE:
  case POSITION_RULE:
    if (!name_form(out, text, name)) {
      return 0;
    }
    push(r, facts, zx_utf8(r, name));
    return rule_kinds[kind].class_number == KEYFRAMES_RULE ||
           (rule_kinds[kind].class_number == COUNTER_RULE
                ? !token_in("decimal disc square circle disclosure-open "
                            "disclosure-closed",
                            name)
                : !strncmp(name, "--", 2));
  default:
    plain_form(out, text);
    return 1;
  }
}

/* The rule that NAME begins. BODY is what its brackets hold, if it has any. */
static ZxValue read_rule_object(ZxRuntime *r, const char *name, char *body, int inside,
                                ZxValue parent, ZxValue sheet) {
  int kind = inside == IN_KEYFRAMES ? KIND_FRAME : KIND_STYLE;
  RenderedText out = {0};
  ZxValue facts = zx_array(r, NULL, 0);
  if (*name == '@') {
    char keyword[32];
    size_t length = strspn(name + 1, "abcdefghijklmnopqrstuvwxyz-"
                                     "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    int kinds = sizeof rule_kinds / sizeof *rule_kinds;
    snprintf(keyword, sizeof keyword, "%.*s", (int)fmin(length, 31), name + 1);
    for (kind = KIND_AT; kind < kinds; kind++) {
      if (!strcasecmp(rule_kinds[kind].keyword, keyword) &&
          !(rule_kinds[kind].has & STATEMENT) == (body != NULL)) {
        break;
      }
    }
    if (kind == kinds || inside == IN_KEYFRAMES ||
        (inside == IN_STYLE && !(rule_kinds[kind].has & NESTABLE)) ||
        (inside && rule_kinds[kind].has & ONLY_OUTER)) {
      return zx_void();
    }
    name += length + 1;
    if (rule_kinds[kind].class_number == IMPORT_RULE) {
      return import_rule(r, kind, name, sheet);
    }
    if (rule_kinds[kind].class_number == NAMESPACE_RULE) {
      return namespace_rule(r, kind, name, sheet);
    }
  }
  int fits = kind == KIND_STYLE   ? body && selector_fits(name, inside == IN_STYLE)
             : kind == KIND_FRAME ? body && keyframe_form(&out, name)
             : kind == KIND_AT    ? 1
                                  : head_form(r, kind, &out, name, facts);
  if (!fits) {
    free(out.bytes);
    return zx_void();
  }
  if (kind == KIND_STYLE) {
    selector_form(&out, name, inside == IN_STYLE);
  }
  ZxValue head = kind == KIND_AT ? media_form(r, name) : text_done(r, &out);
  int has = rule_kinds[kind].has;
  ZxValue text =
      has & (HAS_RULES | STATEMENT) ? zx_utf8(r, "") : body_text(r, kind, body);
  if (rule_kinds[kind].class_number == PROPERTY_RULE) {
    char *own = zx_to_utf8(r, text);
    int whole = strstr(own, "syntax: ") && strstr(own, "inherits: ") &&
                (strstr(own, "syntax: \"*\"") || strstr(own, "initial-value: "));
    free(own);
    if (!whole) {
      return zx_void();
    }
  }
  ZxValue rule = rule_new(r, kind, head, text, parent, sheet);
  list_state(rule)[RULE_FACTS] = facts;
  if (has & HAS_RULES) {
    int within = rule_kinds[kind].class_number == KEYFRAMES_RULE ? IN_KEYFRAMES
                 : kind == KIND_STYLE || inside == IN_STYLE      ? IN_STYLE
                                                                 : IN_GROUP;
    read_rules(r, rule_items(rule), body, within, rule, sheet);
  }
  return rule;
}

/* Declarations before, between and after the rules inside another one. */
static void read_run(ZxRuntime *r, ZxValue items, const char *start, const char *end,
                     ZxValue parent, ZxValue sheet) {
  char *run = strndup(start, (size_t)(end - start));
  if (!run) {
    zx_error("out of memory");
  }
  ZxValue text = body_text(r, KIND_NESTED, run);
  free(run);
  if (!text.heap->length) {
    return;
  }
  if (rule_kind(parent) == KIND_STYLE && !items.heap->length) {
    list_state(parent)[RULE_BODY] = text;
  } else {
    push(r, items, rule_new(r, KIND_NESTED, zx_utf8(r, ""), text, parent, sheet));
  }
}

/* Reads the rules in CSS, which it cuts to pieces, to the end of ITEMS. */
static void read_rules(ZxRuntime *r, ZxValue items, char *css, int inside,
                       ZxValue parent, ZxValue sheet) {
  const char *cursor = css;
  char *start = css, *run = css;
  CssLexeme token;
  for (;;) {
    css_token_next(&cursor, &token);
    int statement = token.kind == ';' || !token.kind;
    if (!statement && token.kind != '{') {
      continue;
    }
    char *name = start;
    for (;;) {
      const char *end;
      name += strspn(name, " \t\r\n\f");
      if (!strncmp(name, "/*", 2)) {
        end = strstr(name + 2, "*/");
        name = end ? (char *)end + 2 : name + strlen(name);
      } else if (!strncmp(name, "<!--", 4) || !strncmp(name, "-->", 3)) {
        name += *name == '<' ? 4 : 3;
      } else {
        break;
      }
    }
    if (inside == IN_STYLE && statement && *name != '@') {
      start = (char *)cursor;
      if (!token.kind) {
        read_run(r, items, run, token.start, parent, sheet);
        return;
      }
      continue;
    }
    if (inside == IN_STYLE && name > run) {
      read_run(r, items, run, name, parent, sheet);
    }
    char *end = statement ? NULL : block_end((char *)cursor);
    int last = statement ? !token.kind : !*end;
    if (*name && name <= token.start) {
      *(char *)token.start = 0;
      if (end) {
        *end = 0;
      }
      ZxValue rule =
          read_rule_object(r, name, end ? (char *)cursor : NULL, inside, parent, sheet);
      if (rule.type != ZX_VOID) {
        push(r, items, rule);
      }
    }
    if (last) {
      return;
    }
    start = run = end ? end + 1 : (char *)cursor;
    cursor = start;
  }
}

/* Writing them. */

static void rule_text(ZxRuntime *r, RenderedText *out, ZxValue rule) {
  const ZxValue *state = list_state(rule);
  int kind = rule_kind(rule), has = rule_kinds[kind].has;
  char *head = zx_to_utf8(r, state[RULE_HEAD]), *body = zx_to_utf8(r, state[RULE_BODY]);
  if (kind == KIND_NESTED) {
    text_put(out, body);
    free(head);
    free(body);
    return;
  }
  if (*rule_kinds[kind].keyword) {
    text_put(out, "@");
    text_put(out, rule_kinds[kind].keyword);
    text_put(out, *head || kind == KIND_AT ? " " : "");
  }
  if (kind != KIND_AT) {
    text_put(out, head);
  }
  if (has & HAS_MEDIA) {
    char *media = zx_to_utf8(r, list_state(state[RULE_MEDIA])[MEDIA_TEXT]);
    text_put(out, kind != KIND_AT && *media ? " " : "");
    text_put(out, media);
    free(media);
  }
  ZxValue items = has & HAS_RULES ? rule_items(rule) : zx_void();
  if (has & STATEMENT) {
    text_put(out, ";");
  } else if (items.type == ZX_VOID || (kind == KIND_STYLE && !items.heap->length)) {
    text_put(out, " { ");
    text_put(out, body);
    text_put(out, *body ? " }" : "}");
  } else {
    int frames = rule_kinds[kind].class_number == KEYFRAMES_RULE;
    text_put(out, frames ? " { \n" : " {\n");
    if (*body) {
      text_put(out, "  ");
      text_put(out, body);
      text_put(out, "\n");
    }
    for (size_t i = 0; i < items.heap->length; i++) {
      text_put(out, "  ");
      rule_text(r, out, items.heap->items[i]);
      text_put(out, "\n");
    }
    text_put(out, "}");
  }
  free(head);
  free(body);
}

static ZxValue sheet_new(ZxRuntime *r, ZxValue node, ZxValue source) {
  ZxValue state[SHEET_PARTS] = {[SHEET_NODE] = node,
                                [SHEET_SOURCE] = source,
                                [SHEET_TEXT] = source,
                                [SHEET_DISABLED] = zx_boolean(0),
                                [SHEET_BUILT] = zx_boolean(node.type == ZX_NULL)};
  ZxValue sheet = sheet_part(r, CSS_SHEET, sheet_access, state, SHEET_PARTS);
  list_state(sheet)[SHEET_MEDIA] = media_list(r, sheet, zx_void());
  return sheet;
}

/* The CSSRuleList of a sheet. */
static ZxValue sheet_rules(ZxRuntime *r, ZxValue sheet) {
  ZxValue *state = list_state(sheet);
  if (state[SHEET_RULES].type == ZX_VOID) {
    state[SHEET_RULES] = rule_list(r);
    char *css = zx_to_utf8(r, state[SHEET_SOURCE]);
    read_rules(r, list_state(state[SHEET_RULES])[LIST_ITEMS], css, IN_SHEET, zx_null(),
               sheet);
    free(css);
  }
  return state[SHEET_RULES];
}

static char *sheet_css(ZxRuntime *, ZxValue, Node *);

/* The rules of what a sheet imports, inside of the layer and conditions of each import,
 * or NULL. */
static char *imported_css(ZxRuntime *r, ZxValue sheet, Node *root) {
  ZxValue *state = list_state(sheet);
  if (state[SHEET_RULES].type == ZX_VOID) {
    return NULL; /* Loading imports makes the rules. */
  }
  ZxValue items = list_state(state[SHEET_RULES])[LIST_ITEMS];
  RenderedText out = {0};
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue *rule = list_state(items.heap->items[i]);
    if (list_class(items.heap->items[i]) != IMPORT_RULE ||
        list_class(rule[RULE_LOADED]) != CSS_SHEET) {
      continue;
    }
    ZxValue media = list_state(rule[RULE_MEDIA])[MEDIA_TEXT];
    char *query = media.type == ZX_STRING ? zx_to_utf8(r, media) : NULL;
    int applies = !query || !*query || media_matches(r, root, query);
    free(query);
    char *css = applies ? sheet_css(r, rule[RULE_LOADED], root) : NULL;
    if (!css) {
      continue;
    }
    const char *const before[] = {"@layer ", "@supports ("}, *const after[] = {" {\n",
                                                                               ") {\n"};
    int open = 0;
    for (int k = 0; k < 2; k++) { /* The facts: href, layerName, supportsText. */
      ZxValue fact = rule[RULE_FACTS].heap->items[k + 1];
      if (fact.type == ZX_STRING) {
        char *text = zx_to_utf8(r, fact);
        text_put(&out, before[k]);
        text_put(&out, text);
        text_put(&out, after[k]);
        free(text);
        open++;
      }
    }
    text_put(&out, css);
    text_put(&out, open == 2 ? "}}\n" : open ? "}\n" : "\n");
    free(css);
  }
  return out.bytes;
}

/* The text that the cascade reads for a sheet, or nothing if it doesn't apply. */
static char *sheet_css(ZxRuntime *r, ZxValue sheet, Node *root) {
  ZxValue *state = list_state(sheet);
  Node *node = zx_userdata_data(state[SHEET_NODE], &node_class);
  ZxValue media = list_state(state[SHEET_MEDIA])[MEDIA_TEXT];
  char *query = media.type == ZX_STRING ? zx_to_utf8(r, media) : NULL;
  int applies = !(node ? node->sheet_disabled : zx_truth(state[SHEET_DISABLED])) &&
                media_matches(r, root,
                              query  ? query
                              : node ? attribute(node, "media")
                                     : NULL);
  free(query);
  if (!applies) {
    return NULL;
  }
  char *imported = imported_css(r, sheet, root);
  if (state[SHEET_TEXT].type == ZX_VOID) {
    ZxValue items = list_state(sheet_rules(r, sheet))[LIST_ITEMS];
    RenderedText out = {0};
    for (size_t i = 0; i < items.heap->length; i++) {
      rule_text(r, &out, items.heap->items[i]);
      text_put(&out, "\n");
    }
    state[SHEET_TEXT] = text_done(r, &out);
  }
  char *own = zx_to_utf8(r, state[SHEET_TEXT]);
  if (!imported) {
    return own;
  }
  imported = realloc(imported, strlen(imported) + strlen(own) + 1);
  if (!imported) {
    zx_error("out of memory");
  }
  strcat(imported, own);
  free(own);
  return imported;
}

/* The sheet of a style or link element in a page, or null. */
static ZxValue sheet_of(ZxRuntime *r, Node *node) {
  const char *type = attribute(node, "type");
  int linked = element_in(node, "link");
  int has = in_page(node) && (!type || !*type || !strcasecmp(type, "text/css")) &&
            (linked ? node->linked_css.type == ZX_STRING : style_element(node));
  ZxValue source = !has ? zx_null() : linked ? node->linked_css : text_content(r, node);
  if (node->sheet.type == ZX_USERDATA) {
    ZxValue *state = list_state(node->sheet);
    if (has && zx_same_value(state[SHEET_SOURCE], source)) {
      return node->sheet;
    }
    state[SHEET_NODE] = zx_null();
    node->sheet = zx_void();
  }
  if (has) {
    node->sheet = sheet_new(r, node->self, source);
  }
  return has ? node->sheet : zx_null();
}

/* The element that a sheet still belongs to. */
static Node *sheet_owner(ZxRuntime *r, ZxValue sheet) {
  Node *node = zx_userdata_data(list_state(sheet)[SHEET_NODE], &node_class);
  return node && sheet_of(r, node).heap == sheet.heap ? node : NULL;
}

/* The sheets of the elements in a document or a shadow tree. */
static ZxValue tree_sheets(ZxRuntime *r, Node *root) {
  ZxValue sheets = zx_array(r, NULL, 0);
  for (Node *n = first(root); n; n = following(root, n)) {
    ZxValue sheet =
        (style_element(n) || element_in(n, "link")) ? sheet_of(r, n) : zx_null();
    if (sheet.type == ZX_USERDATA) {
      push(r, sheets, sheet);
    }
  }
  return sheets;
}

/* The list `adoptedStyleSheets` of a document or a shadow root. */
static ZxValue adopted_sheets(ZxRuntime *r, Node *root) {
  if (root->adopted.type != ZX_ARRAY) {
    root->adopted = zx_array(r, NULL, 0);
  }
  return root->adopted;
}

static void adopt_sheets(ZxRuntime *r, Node *root, ZxValue given) {
  static const char *const wrong[] = {
      "The provided value cannot be converted to a sequence.",
      "Failed to convert value to 'CSSStyleSheet'.",
      "Can't adopt non-constructed stylesheets."};
  int problem = given.type == ZX_ARRAY ? -1 : 0;
  for (size_t i = 0; problem < 0 && i < given.heap->length; i++) {
    ZxValue sheet = given.heap->items[i];
    problem = list_class(sheet) != CSS_SHEET             ? 1
              : zx_truth(list_state(sheet)[SHEET_BUILT]) ? -1
                                                         : 2;
  }
  if (problem >= 0) {
    char message[192];
    snprintf(message, sizeof message,
             "Failed to set the 'adoptedStyleSheets' property on '%s': %s",
             root->html.type == HTML_DOCUMENT ? "Document" : "ShadowRoot",
             wrong[problem]);
    dom_exception(r, problem == 2 ? "NotAllowedError" : "TypeError", message);
  }
  ZxValue own = adopted_sheets(r, root);
  if (own.heap == given.heap) {
    return;
  }
  own.heap->length = 0;
  for (size_t i = 0; i < given.heap->length; i++) {
    push(r, own, given.heap->items[i]);
  }
}

/* Lists of media. */

static ZxValue media_text(ZxRuntime *r, ZxValue media) {
  ZxValue *state = list_state(media);
  if (state[MEDIA_TEXT].type == ZX_STRING) {
    return state[MEDIA_TEXT];
  }
  Node *node = sheet_owner(r, state[MEDIA_OWNER]);
  const char *text = node ? attribute(node, "media") : NULL;
  return media_form(r, text ? text : "");
}

static ZxValue media_items(ZxRuntime *r, ZxValue media) {
  char *text = zx_to_utf8(r, media_text(r, media));
  ZxValue items = media_queries(r, text);
  free(text);
  return items;
}

/* The rules of a sheet aren't those of its text any more. */
static void sheet_changed(ZxValue sheet) {
  if (sheet.type == ZX_USERDATA) {
    list_state(sheet)[SHEET_TEXT] = zx_void();
  }
}

static void write_media(ZxRuntime *r, ZxValue media, ZxValue text) {
  ZxValue *state = list_state(media);
  char *given = zx_to_utf8(r, text.type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, text));
  state[MEDIA_TEXT] = media_form(r, given);
  free(given);
  if (is_rule(state[MEDIA_OWNER])) {
    sheet_changed(list_state(state[MEDIA_OWNER])[RULE_SHEET]);
  }
}

static ZxValue media_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  char name[64] = "";
  double index = args[1].type == ZX_NUMBER ? args[1].number : -1;
  if (args[1].type != ZX_NUMBER) {
    member_name(args[1], name);
    index = named_index(name);
  }
  if (count == 3) {
    if (!strcmp(name, "mediaText")) {
      write_media(r, args[0], args[2]);
    } else if (index < 0 && strcmp(name, "length")) {
      write_own(r, &args[0].heap->items[2], args[1], args[2]);
    }
    return zx_void();
  }
  if (!strcmp(name, "mediaText")) {
    return media_text(r, args[0]);
  }
  if (index < 0 && strcmp(name, "length")) {
    return zx_void();
  }
  ZxValue items = media_items(r, args[0]);
  return index < 0                            ? zx_number((double)items.heap->length)
         : index < (double)items.heap->length ? items.heap->items[(size_t)index]
                                              : zx_void();
}

static ZxValue media_change(ZxRuntime *r, ZxValue media, const char *name,
                            const ZxValue *args, size_t count) {
  if (!strcmp(name, "toString")) {
    return media_text(r, media);
  }
  if (!strcmp(name, "values")) {
    return zx_list_iterator(r, media, 0, 1);
  }
  need_arguments(r, "MediaList", name, count, 1);
  if (!strcmp(name, "item")) {
    ZxValue found = zx_get(r, media, zx_number(collection_index(r, args[0])));
    return found.type == ZX_VOID ? zx_null() : found;
  }
  char *text = zx_to_utf8(r, zx_text(r, args[0]));
  ZxValue one = media_form(r, text), items = media_items(r, media),
          kept = zx_array(r, NULL, 0);
  for (size_t i = 0; i < items.heap->length; i++) {
    if (!zx_same_value(items.heap->items[i], one)) {
      push(r, kept, items.heap->items[i]);
    }
  }
  if (!strcmp(name, "appendMedium")) {
    push(r, kept, one);
  } else if (kept.heap->length == items.heap->length) {
    char why[336];
    snprintf(why, sizeof why, "Failed to delete '%.300s'.", text);
    free(text);
    failed(r, "NotFoundError", "MediaList", name, why);
  }
  free(text);
  write_media(r, media, join_texts(r, kept));
  return zx_void();
}

/* Changing the rules of a sheet or of a rule. */

static _Noreturn void refused_rule(ZxRuntime *r, const char *type, const char *name,
                                   const char *error, const char *format,
                                   const char *text) {
  char why[384];
  snprintf(why, sizeof why, format, text);
  failed(r, error, type, name, why);
}

static void need_index(ZxRuntime *r, const char *type, const char *name, double index,
                       size_t most) {
  char why[160];
  if (index <= (double)most && !(!strcmp(name, "deleteRule") && index == most)) {
    return;
  }
  if (!strcmp(type, "CSSStyleSheet")) {
    snprintf(why, sizeof why,
             "The index provided (%.0f) is larger than the maximum index (%.0f).",
             index, (double)most - (strcmp(name, "deleteRule") ? 0 : 1));
  } else {
    snprintf(why, sizeof why,
             strcmp(name, "deleteRule")
                 ? "the index %.0f must be less than or equal to the length of the "
                   "rule list."
                 : "the index %.0f is greated than the length of the rule list.",
             index);
  }
  failed(r, "IndexSizeError", type, name, why);
}

static int inside_style(ZxValue rule) {
  for (; is_rule(rule); rule = list_state(rule)[RULE_PARENT]) {
    if (rule_kind(rule) == KIND_STYLE) {
      return 1;
    }
  }
  return 0;
}

static void insert_item(ZxRuntime *r, ZxValue items, size_t index, ZxValue item) {
  push(r, items, item);
  ZxValue *all = items.heap->items;
  memmove(all + index + 1, all + index, (items.heap->length - 1 - index) * sizeof *all);
  all[index] = item;
}

/* `insertRule(TEXT, INDEX)` of a sheet, or of the rule OWNER. */
static double insert_rule(ZxRuntime *r, const char *type, ZxValue sheet, ZxValue owner,
                          ZxValue items, ZxValue given, double index) {
  static const char *const name = "insertRule";
  int grouped = is_rule(owner);
  need_index(r, type, name, index, items.heap->length);
  char *text = zx_to_utf8(r, zx_text(r, given));
  char *css = css_copy(text);
  ZxValue found = zx_array(r, NULL, 0);
  read_rules(r, found, css,
             !grouped              ? IN_SHEET
             : inside_style(owner) ? IN_STYLE
                                   : IN_GROUP,
             owner, sheet);
  free(css);
  const char *shown = text + strspn(text, " \t\r\n\f");
  int import = !strncasecmp(shown, "@import", 7);
  if (import && grouped) {
    refused_rule(r, type, name, "HierarchyRequestError",
                 "'@import' rules cannot be inserted inside a group rule.%s", "");
  }
  if (import && zx_truth(list_state(sheet)[SHEET_BUILT])) {
    refused_rule(r, type, name, "SyntaxError",
                 "Can't insert @import rules into a constructed stylesheet.%s", "");
  }
  if (found.heap->length != 1) {
    refused_rule(r, type, name, "SyntaxError",
                 grouped ? "the rule '%.300s' is invalid and cannot be parsed."
                         : "Failed to parse the rule '%.300s'.",
                 text);
  }
  free(text);
  ZxValue rule = found.heap->items[0];
  /* Imports go before the other rules. */
  for (size_t i = 0; i < items.heap->length; i++) {
    int kind = rule_kinds[rule_kind(items.heap->items[i])].class_number;
    if (import ? i < index && kind != IMPORT_RULE && kind != LAYER_NAMES
               : i >= index && kind == IMPORT_RULE &&
                     rule_kinds[rule_kind(rule)].class_number != LAYER_NAMES) {
      refused_rule(r, type, name, "HierarchyRequestError",
                   "Failed to insert the rule.%s", "");
    }
  }
  insert_item(r, items, (size_t)index, rule);
  sheet_changed(sheet);
  return index;
}

/* A rule that is taken away belongs to nothing. */
static void delete_rule(ZxValue sheet, ZxValue items, size_t index) {
  ZxValue *state = list_state(items.heap->items[index]);
  state[RULE_SHEET] = state[RULE_PARENT] = zx_null();
  remove_index(items, index);
  sheet_changed(sheet);
}

/* Reads the rules of a sheet anew, without imports. */
static void replace_rules(ZxRuntime *r, ZxValue sheet, ZxValue given) {
  ZxValue *state = list_state(sheet);
  state[SHEET_SOURCE] = zx_text(r, given);
  ZxValue known = state[SHEET_RULES];
  state[SHEET_RULES] = zx_void();
  ZxValue items = list_state(sheet_rules(r, sheet))[LIST_ITEMS];
  if (known.type != ZX_VOID) { /* The list that a program has shows the new rules. */
    list_state(known)[LIST_ITEMS] = items;
    state = list_state(sheet);
    state[SHEET_RULES] = known;
  }
  while (items.heap->length &&
         rule_kinds[rule_kind(items.heap->items[0])].class_number == IMPORT_RULE) {
    remove_index(items, 0);
  }
  sheet_changed(sheet);
}

static ZxValue sheet_method(ZxRuntime *r, ZxValue sheet, const char *name,
                            const ZxValue *args, size_t count) {
  static const char *const type = "CSSStyleSheet";
  int replace = !strcmp(name, "replace");
  if (replace || !strcmp(name, "replaceSync")) {
    need_arguments(r, type, name, count, 1);
    if (!zx_truth(list_state(sheet)[SHEET_BUILT])) {
      char why[128];
      snprintf(why, sizeof why, "Can't call %.32s on non-constructed CSSStyleSheets.",
               name);
      failed(r, "NotAllowedError", type, name, why);
    }
    replace_rules(r, sheet, args[0]);
    return replace ? zx_promise_resolve(r, zx_promise_new(r), sheet) : zx_void();
  }
  ZxValue items = list_state(sheet_rules(r, sheet))[LIST_ITEMS];
  if (!strcmp(name, "addRule")) {
    RenderedText out = {0};
    for (size_t i = 0; i < 2; i++) {
      char *part = zx_to_utf8(r, zx_text(r, i < count ? args[i] : zx_void()));
      text_put(&out, part);
      text_put(&out, i ? "}" : "{");
      free(part);
    }
    insert_rule(r, type, sheet, zx_null(), items, text_done(r, &out),
                count > 2 ? collection_index(r, args[2]) : (double)items.heap->length);
    return zx_number(-1);
  }
  if (!strcmp(name, "insertRule")) {
    need_arguments(r, type, name, count, 1);
    return zx_number(insert_rule(r, type, sheet, zx_null(), items, args[0],
                                 count > 1 ? collection_index(r, args[1]) : 0));
  }
  need_arguments(r, type, name, count, !strcmp(name, "deleteRule"));
  double index = count ? collection_index(r, args[0]) : 0;
  need_index(r, type, "deleteRule", index, items.heap->length);
  delete_rule(sheet, items, (size_t)index);
  return zx_void();
}

/* The place of the frame with this selector, the last one if there are several. */
static double frame_index(ZxRuntime *r, ZxValue items, ZxValue given) {
  char *text = zx_to_utf8(r, zx_text(r, given));
  RenderedText out = {0};
  int fits = keyframe_form(&out, text);
  ZxValue wanted = text_done(r, &out);
  double found = -1;
  free(text);
  for (size_t i = 0; fits && i < items.heap->length; i++) {
    if (zx_same_value(list_state(items.heap->items[i])[RULE_HEAD], wanted)) {
      found = (double)i;
    }
  }
  return found;
}

static ZxValue frames_method(ZxRuntime *r, ZxValue rule, const char *name,
                             const ZxValue *args, size_t count) {
  ZxValue items = rule_items(rule), sheet = list_state(rule)[RULE_SHEET];
  if (!strcmp(name, "values")) {
    return zx_list_iterator(r, rule, 0, 1);
  }
  need_arguments(r, "CSSKeyframesRule", name, count, 1);
  if (!strcmp(name, "appendRule")) {
    char *css = zx_to_utf8(r, zx_text(r, args[0]));
    ZxValue found = zx_array(r, NULL, 0);
    read_rules(r, found, css, IN_KEYFRAMES, rule, sheet);
    free(css);
    if (found.heap->length) {
      push(r, items, found.heap->items[0]);
      sheet_changed(sheet);
    }
    return zx_void();
  }
  double index = frame_index(r, items, args[0]);
  if (!strcmp(name, "findRule")) {
    return index < 0 ? zx_null() : items.heap->items[(size_t)index];
  }
  if (index >= 0) {
    delete_rule(sheet, items, (size_t)index);
  }
  return zx_void();
}

/* The methods of sheets, rules and lists of media. */
static ZxValue sheets_method(ZxRuntime *r, ZxValue object, const char *name,
                             const ZxValue *args, size_t count) {
  int type = list_class(object);
  if (type == MEDIA_LIST) {
    return media_change(r, object, name, args, count);
  }
  if (type == CSS_SHEET) {
    return sheet_method(r, object, name, args, count);
  }
  if (type == KEYFRAMES_RULE) {
    return frames_method(r, object, name, args, count);
  }
  const char *class_name = type == STYLE_RULE ? "CSSStyleRule" : "CSSGroupingRule";
  need_arguments(r, class_name, name, count, 1);
  ZxValue items = rule_items(object), sheet = list_state(object)[RULE_SHEET];
  if (!strcmp(name, "insertRule")) {
    return zx_number(insert_rule(r, class_name, sheet, object, items, args[0],
                                 count > 1 ? collection_index(r, args[1]) : 0));
  }
  double index = collection_index(r, args[0]);
  need_index(r, class_name, name, index, items.heap->length);
  delete_rule(sheet, items, (size_t)index);
  return zx_void();
}

/* Members. */

static ZxValue sheet_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  ZxValue sheet = args[0], *state = list_state(sheet);
  char name[64];
  member_name(args[1], name);
  if (count == 3) {
    if (!strcmp(name, "disabled")) {
      Node *node = sheet_owner(r, sheet);
      state[SHEET_DISABLED] = zx_boolean(zx_truth(args[2]));
      if (node) {
        node->sheet_disabled = zx_truth(args[2]);
      }
    } else if (!strcmp(name, "media")) {
      write_media(r, state[SHEET_MEDIA], args[2]);
    } else if (!token_in("cssRules href ownerNode ownerRule parentStyleSheet rules "
                         "title type",
                         name)) {
      write_own(r, &sheet.heap->items[2], args[1], args[2]);
    }
    return zx_void();
  }
  if (token_in("cssRules rules", name)) {
    return sheet_rules(r, sheet);
  }
  if (!strcmp(name, "media")) {
    return state[SHEET_MEDIA];
  }
  if (!strcmp(name, "type")) {
    return zx_utf8(r, "text/css");
  }
  if (token_in("ownerRule parentStyleSheet", name)) {
    ZxValue rule = state[SHEET_IMPORT];
    return rule.type == ZX_VOID         ? zx_null()
           : !strcmp(name, "ownerRule") ? rule
                                        : list_state(rule)[RULE_SHEET];
  }
  if (!token_in("disabled href ownerNode title", name)) {
    return zx_void();
  }
  Node *node = sheet_owner(r, sheet);
  if (!strcmp(name, "disabled")) {
    return node ? zx_boolean(node->sheet_disabled) : state[SHEET_DISABLED];
  }
  if (!strcmp(name, "href")) {
    return state[SHEET_HREF].type == ZX_STRING ? state[SHEET_HREF]
           : node && element_in(node, "link")  ? link_part(r, node, "href")
                                               : zx_null();
  }
  if (!strcmp(name, "title")) {
    const char *title = node ? attribute(node, "title") : NULL;
    return title && *title ? zx_utf8(r, title) : zx_null();
  }
  return node ? node->self : zx_null();
}

/* `new CSSStyleSheet({media, disabled})` */
static ZxValue new_sheet(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  ZxValue sheet = sheet_new(r, zx_null(), zx_utf8(r, ""));
  ZxValue options = count ? args[0] : zx_void();
  if (options.type == ZX_OBJECT) {
    ZxValue media = field(r, options, "media");
    list_state(sheet)[SHEET_DISABLED] =
        zx_boolean(zx_truth(field(r, options, "disabled")));
    if (list_class(media) == MEDIA_LIST) {
      media = media_text(r, media);
    }
    write_media(r, list_state(sheet)[SHEET_MEDIA],
                media.type == ZX_VOID ? zx_null() : media);
  }
  return sheet;
}

/* The value that a rule gives one of its own names, or nothing. */
static ZxValue rule_field(ZxRuntime *r, ZxValue rule, const char *name) {
  Declarations list = {0};
  char key[128];
  property_name(name, key);
  rule_declarations(r, rule, &list);
  const Declaration *d = declaration_named(&list, key);
  ZxValue value = d ? zx_utf8(r, d->value) : zx_utf8(r, "");
  if (d && !strcmp(key, "syntax") && d->value[0] == '"') {
    value = zx_utf8_bytes(r, d->value + 1, strlen(d->value) - 2);
  } else if (!strcmp(key, "inherits")) {
    value = zx_boolean(d && !strcmp(d->value, "true"));
  } else if (!d && !strcmp(key, "initial-value")) {
    value = zx_null();
  }
  declarations_free(&list);
  return value;
}

/* The members that some rules have besides those of all. The number is that of the
 * fact, or says what else it is. */
enum {
  THE_HEAD = -1,
  THE_FIELD = -2,
  THE_NAMES = -3,
  THE_LENGTH = -4,
  THE_NULL = -5,
  THE_WORDS = -6,
  THE_SHEET = -7
};

static const struct {
  int class_number;
  const char *names;
  int fact;
} rule_members[] = {{STYLE_RULE, "selectorText", THE_HEAD},
                    {PAGE_RULE, "selectorText", THE_HEAD},
                    {FRAME_RULE, "keyText", THE_HEAD},
                    {SUPPORTS_RULE, "conditionText", THE_HEAD},
                    {CONTAINER_RULE, "conditionText", THE_HEAD},
                    {LAYER_RULE, "name", THE_HEAD},
                    {LAYER_NAMES, "nameList", THE_NAMES},
                    {SCOPE_RULE, "start", 0},
                    {SCOPE_RULE, "end", 1},
                    {IMPORT_RULE, "href", 0},
                    {IMPORT_RULE, "layerName", 1},
                    {IMPORT_RULE, "supportsText", 2},
                    {IMPORT_RULE, "styleSheet", THE_SHEET},
                    {NAMESPACE_RULE, "namespaceURI", 0},
                    {NAMESPACE_RULE, "prefix", 1},
                    {KEYFRAMES_RULE, "name", 0},
                    {KEYFRAMES_RULE, "length", THE_LENGTH},
                    {PROPERTY_RULE, "name", 0},
                    {PROPERTY_RULE, "syntax inherits initialValue", THE_FIELD},
                    {COUNTER_RULE, "name", 0},
                    {COUNTER_RULE,
                     "system symbols additiveSymbols negative prefix suffix range pad "
                     "speakAs fallback",
                     THE_FIELD},
                    {PALETTE_RULE, "name", 0},
                    {PALETTE_RULE, "fontFamily basePalette overrideColors", THE_FIELD},
                    {FEATURE_RULE, "fontFamily", THE_HEAD},
                    {TRANSITION_RULE, "navigation", THE_FIELD},
                    {TRANSITION_RULE, "types", THE_WORDS},
                    {POSITION_RULE, "name", 0}};

static ZxValue rule_member(ZxRuntime *r, ZxValue rule, const char *name) {
  const ZxValue *state = list_state(rule);
  int type = list_class(rule), fact = INT_MIN;
  for (size_t i = 0; i < sizeof rule_members / sizeof *rule_members; i++) {
    if (rule_members[i].class_number == type && token_in(rule_members[i].names, name)) {
      fact = rule_members[i].fact;
    }
  }
  if (fact >= 0) {
    return state[RULE_FACTS].heap->items[fact];
  }
  if (fact == THE_HEAD) {
    return state[RULE_HEAD];
  }
  if (fact == THE_FIELD) {
    return rule_field(r, rule, name);
  }
  if (fact == THE_LENGTH) {
    return zx_number((double)rule_items(rule).heap->length);
  }
  if (fact == THE_SHEET && list_class(state[RULE_LOADED]) == CSS_SHEET) {
    return state[RULE_LOADED];
  }
  if (fact == THE_NULL || fact == THE_SHEET) {
    return zx_null();
  }
  if (fact == THE_WORDS) {
    char *text = zx_to_utf8(r, rule_field(r, rule, name));
    ZxValue words = zx_array(r, NULL, 0);
    for (char *at = strtok(text, " \t\n"); at; at = strtok(NULL, " \t\n")) {
      push(r, words, zx_utf8(r, at));
    }
    free(text);
    return frozen_list(r, words);
  }
  if (fact == THE_NAMES) {
    char *text = zx_to_utf8(r, state[RULE_HEAD]);
    ZxValue names = zx_array(r, NULL, 0);
    for (const char *at = text; *at; at += strspn(at, ", ")) {
      size_t length = strcspn(at, ",");
      push(r, names, zx_utf8_bytes(r, at, length));
      at += length;
    }
    free(text);
    return names;
  }
  if (type == CONTAINER_RULE && token_in("containerName containerQuery", name)) {
    char *text = zx_to_utf8(r, state[RULE_HEAD]);
    size_t length = strcspn(text, " (");
    length = text[length] == '(' || !strncmp(text, "not ", 4) ? 0 : length;
    ZxValue part = !strcmp(name, "containerName")
                       ? zx_utf8_bytes(r, text, length)
                       : zx_utf8(r, text + length + (text[length] == ' '));
    free(text);
    return part;
  }
  return zx_void();
}

static void write_rule(ZxRuntime *r, ZxValue rule, const char *name, ZxValue key,
                       ZxValue value) {
  ZxValue *state = list_state(rule);
  int kind = rule_kind(rule), has = rule_kinds[kind].has;
  if (!strcmp(name, "style") && has & HAS_STYLE) {
    put(r, zx_get(r, rule, key), "cssText", value);
  } else if (!strcmp(name, "media") && has & HAS_MEDIA) {
    write_media(r, state[RULE_MEDIA], value);
  } else if (rule_member(r, rule, name).type == ZX_VOID) {
    if (!token_in("cssText cssRules parentRule parentStyleSheet type", name)) {
      write_own(r, &rule.heap->items[2], key, value);
    }
  } else if (token_in("selectorText keyText name", name)) {
    char *text = zx_to_utf8(r, zx_text(r, value)), word[64];
    RenderedText out = {0};
    int nested = inside_style(state[RULE_PARENT]);
    int fits = kind == KIND_STYLE   ? selector_fits(text, nested)
               : kind == KIND_FRAME ? keyframe_form(&out, text)
               : !strcmp(name, "name")
                   ? list_class(rule) == KEYFRAMES_RULE && name_form(&out, text, word)
                   : 1;
    if (fits && !strcmp(name, "selectorText")) {
      selector_form(&out, text, nested);
    } else if (fits && !strcmp(name, "name")) {
      state[RULE_FACTS].heap->items[0] = zx_utf8(r, word);
    }
    free(text);
    ZxValue head = text_done(r, &out);
    if (fits) {
      state[RULE_HEAD] = head;
      sheet_changed(state[RULE_SHEET]);
    }
  }
}

static ZxValue rule_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue rule = args[0], *state = list_state(rule);
  int kind = rule_kind(rule), has = rule_kinds[kind].has;
  char name[64] = "";
  double index = args[1].type == ZX_NUMBER ? args[1].number : -1;
  if (args[1].type != ZX_NUMBER) {
    member_name(args[1], name);
    index = named_index(name);
  }
  if (count == 3) {
    write_rule(r, rule, name, args[1], args[2]);
    return zx_void();
  }
  if (!strcmp(name, "type")) {
    return zx_number(rule_kinds[kind].number);
  }
  if (!strcmp(name, "cssText")) {
    RenderedText out = {0};
    rule_text(r, &out, rule);
    return text_done(r, &out);
  }
  if (token_in("parentRule parentStyleSheet", name)) {
    return state[strcmp(name, "parentRule") ? RULE_SHEET : RULE_PARENT];
  }
  if (!strcmp(name, "cssRules") && has & HAS_RULES) {
    return state[RULE_RULES];
  }
  if (!strcmp(name, "style") && has & HAS_STYLE) {
    if (state[RULE_STYLE].type == ZX_VOID) {
      state[RULE_STYLE] = style_object(r, rule, 0, zx_void());
    }
    return state[RULE_STYLE];
  }
  if (has & HAS_MEDIA && !strcmp(name, "media")) {
    return state[RULE_MEDIA];
  }
  if (kind == KIND_AT && !strcmp(name, "conditionText")) {
    return media_text(r, state[RULE_MEDIA]);
  }
  if (list_class(rule) == KEYFRAMES_RULE && index >= 0) {
    ZxValue items = rule_items(rule);
    return index < (double)items.heap->length ? items.heap->items[(size_t)index]
                                              : zx_void();
  }
  return rule_member(r, rule, name);
}

/* What a style object of a rule has changed. */
static void store_rule(ZxValue rule, ZxValue text) {
  list_state(rule)[RULE_BODY] = text;
  sheet_changed(list_state(rule)[RULE_SHEET]);
}

/* Whether the member KEY of a sheet or rule cannot be written. */
static int sheet_fixed(ZxRuntime *r, ZxValue object, ZxValue key) {
  char name[64];
  member_name(key, name);
  if (list_class(object) == CSS_SHEET) {
    return token_in(
        "cssRules href ownerNode ownerRule parentStyleSheet rules title type", name);
  }
  if (!is_rule(object)) {
    return 0;
  }
  if (token_in("cssRules parentRule parentStyleSheet type", name)) {
    return 1;
  }
  int own = token_in("selectorText keyText", name) ||
            (list_class(object) == KEYFRAMES_RULE && !strcmp(name, "name"));
  return !own && rule_member(r, object, name).type != ZX_VOID;
}

/* `NAME in object` for sheets, rules and lists of media, and writing to them. */
static int sheets_operation(ZxRuntime *r, int operation, const ZxValue *args,
                            size_t count, ZxValue *result) {
  if (operation == ZX_OPERATION_SET && args[1].type == ZX_STRING &&
      sheet_fixed(r, args[0], args[1])) {
    *result = zx_boolean(0);
    return 1;
  }
  if (operation != ZX_OPERATION_HAS || count < 2 || args[1].type != ZX_STRING) {
    return 0;
  }
  ZxValue value = zx_get(r, args[0], args[1]);
  *result = zx_boolean(value.type != ZX_VOID || list_member(r, args[0], args[1]));
  return 1;
}

static void rule_constants(ZxRuntime *r, ZxValue object) {
  static const char *const names[] = {NULL,
                                      "STYLE_RULE",
                                      "CHARSET_RULE",
                                      "IMPORT_RULE",
                                      "MEDIA_RULE",
                                      "FONT_FACE_RULE",
                                      "PAGE_RULE",
                                      "KEYFRAMES_RULE",
                                      "KEYFRAME_RULE",
                                      "MARGIN_RULE",
                                      "NAMESPACE_RULE",
                                      "COUNTER_STYLE_RULE",
                                      "SUPPORTS_RULE",
                                      NULL,
                                      "FONT_FEATURE_VALUES_RULE"};
  for (int i = 0; i < (int)(sizeof names / sizeof *names); i++) {
    if (names[i]) {
      define_hidden(r, object, names[i], zx_number(i), 0);
    }
  }
}

/* `matchMedia(query)`: whether the page fits the query, asked anew each time. */

static int node_class_named(const char *);

#include "dom_viewport.h"

static ZxValue query_matches(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue state = fn.heap->items[0];
  return zx_boolean(query_result(r, unwrap(state.heap->items[QUERY_DOCUMENT]), state));
}

/* The old names of listening for changes. */
static ZxValue query_listener(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue given[] = {zx_utf8(r, "change"), count ? args[0] : zx_void()};
  return zx_call(r, fn.heap->items[0], given, 2);
}

static ZxValue match_media(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  need_arguments(r, "Window", "matchMedia", count, 1);
  char *media = zx_to_utf8(r, zx_text(r, args[0]));
  ZxValue query = target_object(r, "MediaQueryList"),
          desc = zx_object(r, NULL, NULL, 0);
  ZxValue text = media_form(r, media);
  ZxValue matches[] = {query, zx_utf8(r, "matches"), desc};
  free(media);
  put(r, query, "media", text);
  ZxValue state = init_query_observer(r, query, fn.heap->items[0], text);
  put(r, desc, "get", zx_native_closure(r, query_matches, &state, 1));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), matches, 3);
  static const char *const names[][2] = {{"addListener", "addEventListener"},
                                         {"removeListener", "removeEventListener"}};
  for (int i = 0; i < 2; i++) {
    ZxValue method = listener_method(r, query, names[i][1]);
    put(r, query, names[i][0], zx_native_closure(r, query_listener, &method, 1));
  }
  link_parent(
      r, query,
      node_prototype(r, unwrap(fn.heap->items[0]), node_class_named("MediaQueryList")));
  return query;
}

/* Transform components use the same matrix representation and operations as
 * DOMMatrix. A component owns a copy of its initializer. */
static Node *active_document(ZxRuntime *);

static const struct {
  const char *name, *fields[4];
  int dimensions[4];
} om_transforms[] = {{"translate", {"x", "y", "z"}, {OM_LENGTH, OM_LENGTH, OM_LENGTH}},
                     {"scale", {"x", "y", "z"}, {0}},
                     {"rotate", {"x", "y", "z", "angle"}, {0, 0, 0, OM_ANGLE}},
                     {"skew", {"ax", "ay"}, {OM_ANGLE, OM_ANGLE}},
                     {"skewX", {"ax"}, {OM_ANGLE}},
                     {"skewY", {"ay"}, {OM_ANGLE}},
                     {"perspective", {"length"}, {OM_LENGTH}},
                     {"matrix", {"matrix"}, {0}}};

static ZxValue om_component_value(ZxRuntime *r, int kind, int slot, ZxValue value) {
  if (kind == OM_MATRIX) {
    geo_state(r, value, GEO_MATRIX);
    return value;
  }
  int dim = om_transforms[kind - OM_TRANSLATE].dimensions[slot];
  if (kind == OM_PERSPECTIVE &&
      (value.type == ZX_STRING || om_kind(r, value) == OM_KEYWORD)) {
    ZxValue text = value.type == ZX_STRING ? value : om_find(r, value)[OM_VALUE];
    char name[64];
    member_name(text, name);
    if (strcasecmp(name, "none")) {
      om_error(r);
    }
    return value;
  }
  if (!dim) {
    value = om_numeric(r, value);
  }
  OmType t = om_type(r, value);
  if (kind == OM_TRANSLATE && slot < 2) {
    om_hint(&t, OM_LENGTH);
  }
  for (int j = 1; j < OM_DIMS; j++) {
    if (t.powers[j] != (j == dim)) {
      om_error(r);
    }
  }
  return value;
}

static void om_matrix_data(ZxRuntime *r, ZxValue matrix, double *m, int flat) {
  ZxValue *s = geo_state(r, matrix, GEO_MATRIX_RO);
  geo_identity(m);
  for (int i = 0; i < (flat ? 6 : 16); i++) {
    int j = flat ? geo_affine[i] : i;
    m[j] = s[GEO_DATA + j].number;
  }
}

static ZxValue om_component(ZxRuntime *r, int kind, const ZxValue *a, size_t n) {
  int flat = 1;
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  if (kind == OM_MATRIX) {
    double m[16];
    om_matrix_data(r, a[0], m, 0);
    flat = zx_truth(geo_state(r, a[0], GEO_MATRIX_RO)[GEO_2D]);
    push(r, list, geo_make(r, active_document(r), GEO_MATRIX, m, flat, NULL));
    ZxValue flag = n > 1 ? geo_member(r, a[1], "is2D") : zx_void();
    if (flag.type != ZX_VOID) {
      flat = zx_truth(flag);
    }
  } else {
    if (kind == OM_ROTATE && n != 1 && n < 4) {
      om_error(r);
    }
    flat = kind == OM_ROTATE                          ? n == 1
           : kind == OM_PERSPECTIVE                   ? 0
           : kind == OM_TRANSLATE || kind == OM_SCALE ? n < 3
                                                      : 1;
    for (int j = 0; j < 4 && om_transforms[kind - OM_TRANSLATE].fields[j]; j++) {
      ZxValue v;
      if (kind == OM_ROTATE && flat) {
        v = j == 3 ? a[0] : zx_number(j == 2);
      } else if ((size_t)j < n && a[j].type != ZX_VOID) {
        v = a[j];
      } else if (j < om_classes[kind].arity) {
        om_error(r);
      } else {
        v = om_unit(r, kind == OM_SCALE,
                    om_transforms[kind - OM_TRANSLATE].dimensions[j]);
      }
      push(r, list, om_component_value(r, kind, j, v));
    }
  }
  ZxValue obj = om_create(r, kind, list, zx_void());
  om_find(r, obj)[OM_FLAT] = zx_boolean(flat);
  r->roots = roots.parent;
  return obj;
}

static int om_flat(ZxRuntime *r, ZxValue *s) {
  if (s[OM_KIND].number != OM_TRANSFORM) {
    return zx_truth(s[OM_FLAT]);
  }
  ZxValue list = s[OM_VALUE];
  for (size_t i = 0; i < list.heap->length; i++) {
    if (!zx_truth(om_require(r, list.heap->items[i], OM_COMPONENT)[OM_FLAT])) {
      return 0;
    }
  }
  return 1;
}

static void om_matrix(ZxRuntime *r, ZxValue *s, double m[16]) {
  int k = (int)s[OM_KIND].number, flat = om_flat(r, s);
  ZxValue list = s[OM_VALUE];
  geo_identity(m);
  if (k == OM_TRANSFORM) {
    for (size_t j = 0; j < list.heap->length; j++) {
      double part[16];
      om_matrix(r, om_require(r, list.heap->items[j], OM_COMPONENT), part);
      geo_product(m, m, part);
    }
    return;
  }
  if (k == OM_MATRIX) {
    om_matrix_data(r, list.heap->items[0], m, flat);
    return;
  }
  double x[4] = {0};
  for (size_t j = 0; j < list.heap->length; j++) {
    if (flat && j == 2 && (k == OM_SCALE || k == OM_TRANSLATE)) {
      continue;
    }
    int dim = om_transforms[k - OM_TRANSLATE].dimensions[j];
    ZxValue v = list.heap->items[j];
    if (k == OM_PERSPECTIVE && (v.type == ZX_STRING || om_kind(r, v) == OM_KEYWORD)) {
      return;
    }
    if (om_kind(r, v) != OM_UNIT) {
      ZxValue unit = zx_utf8(r, om_units[dim].name);
      v = om_sum_in(r, v, &unit, 1, 1);
    }
    x[j] = om_convert(r, v, dim);
  }
  double rad = acos(-1) / 180;
  switch (k) {
  case OM_TRANSLATE:
    geo_translate(m, x[0], x[1], x[2]);
    break;
  case OM_SCALE:
    m[0] = x[0];
    m[5] = x[1];
    m[10] = flat ? 1 : x[2];
    break;
  case OM_ROTATE:
    geo_rotate(m, flat ? 0 : x[0], flat ? 0 : x[1], flat ? 1 : x[2], x[3]);
    break;
  case OM_SKEW:
  case OM_SKEWX:
    m[4] = tan(rad * x[0]);
    m[1] = tan(rad * x[1]);
    break;
  case OM_SKEWY:
    m[1] = tan(rad * x[0]);
    break;
  case OM_PERSPECTIVE:
    m[11] = -1 / fmax(1, x[0]);
    break;
  default:
    om_error(r);
  }
}

static ZxValue om_to_matrix(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue *s = om_require(r, args[1].heap->items[0], (int)args[0].number);
  double m[16];
  om_matrix(r, s, m);
  return geo_make(r, active_document(r), GEO_MATRIX, m, om_flat(r, s), NULL);
}

static ZxValue om_keyword(ZxRuntime *r, ZxValue v, int variable) {
  v = zx_text(r, v);
  if (!v.heap->length || (variable && (v.heap->length < 2 || v.heap->text[0] != '-' ||
                                       v.heap->text[1] != '-'))) {
    om_error(r);
  }
  return v;
}

static ZxValue typed_style_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *a, size_t n) {
  (void)fn;
  (void)a;
  (void)n;
  om_error(r);
}

static ZxValue construct_typed_style(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  int kind = (int)ctor.heap->items[0].number;
  size_t n = args.heap->length;
  const ZxValue *a = args.heap->items;
  if (n < (size_t)om_classes[kind].arity) {
    om_error(r);
  }
  if (kind == OM_UNIT) {
    double x = om_double(r, a[0]);
    return om_unit(r, x, om_unit_id(r, a[1]));
  }
  if (kind == OM_KEYWORD || kind == OM_VARIABLE) {
    ZxValue name = om_keyword(r, a[0], kind == OM_VARIABLE), fallback = zx_null();
    if (kind == OM_VARIABLE && n > 1 && a[1].type != ZX_VOID && a[1].type != ZX_NULL) {
      om_require(r, a[1], OM_UNPARSED);
      fallback = a[1];
    }
    return om_create(r, kind, name, fallback);
  }
  if (kind >= OM_TRANSLATE && kind <= OM_MATRIX) {
    return om_component(r, kind, a, n);
  }
  if (kind >= OM_SUM && kind <= OM_CLAMP) {
    if (kind >= OM_NEGATE) {
      n = om_classes[kind].arity;
    }
    ZxValue list = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &list, 1};
    r->roots = &roots;
    for (size_t i = 0; i < n; i++) {
      push(r, list, om_numeric(r, a[i]));
    }
    ZxValue obj = om_math(r, kind, list);
    r->roots = roots.parent;
    return obj;
  }
  if (kind == OM_UNPARSED || kind == OM_TRANSFORM) {
    if (!webidl_object(a[0]) ||
        zx_get(r, a[0], well_known(r, "iterator")).type != ZX_FUNCTION) {
      om_error(r);
    }
    ZxValue list = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), a, 1);
    ZxRoots roots = {r->roots, &list, 1};
    r->roots = &roots;
    if (kind == OM_TRANSFORM && !list.heap->length) {
      om_error(r);
    }
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue *v = list.heap->items + i;
      if (kind == OM_TRANSFORM) {
        om_require(r, *v, OM_COMPONENT);
      } else if (om_kind(r, *v) != OM_VARIABLE) {
        *v = zx_text(r, *v);
      }
    }
    ZxValue obj = om_list(r, kind, list);
    r->roots = roots.parent;
    return obj;
  }
  om_error(r);
}

static ZxValue om_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  int id = (int)args[0].number, kind = id / 8, slot = id % 8;
  ZxValue *a = args[1].heap->items, *s = om_require(r, a[0], kind);
  int write = args[1].heap->length > 1;
  if (kind == OM_UNIT) {
    if (slot) {
      return zx_utf8(r, om_units[(int)s[OM_EXTRA].number].name);
    }
    if (write) {
      s[OM_VALUE] = zx_number(om_double(r, a[1]));
    }
    return s[OM_VALUE];
  }
  if (kind == OM_MATH) {
    return zx_utf8(r, om_ops[(int)s[OM_KIND].number - OM_SUM]);
  }
  if (kind >= OM_SUM && kind <= OM_MAX) {
    return s[OM_EXTRA];
  }
  if (kind >= OM_NEGATE && kind <= OM_CLAMP) {
    return s[OM_VALUE].heap->items[slot];
  }
  if (kind == OM_KEYWORD || kind == OM_VARIABLE) {
    if (slot) {
      return s[OM_EXTRA];
    }
    if (write) {
      s[OM_VALUE] = om_keyword(r, a[1], kind == OM_VARIABLE);
    }
    return s[OM_VALUE];
  }
  if (kind == OM_COMPONENT || kind == OM_TRANSFORM) {
    if (write && s[OM_KIND].number <= OM_ROTATE) {
      s[OM_FLAT] = zx_boolean(zx_truth(a[1]));
    }
    return zx_boolean(om_flat(r, s));
  }
  if (kind == OM_READONLY) {
    char key[64];
    return zx_number(style_names(r, s[OM_VALUE], 0, key));
  }
  if (write) {
    s[OM_VALUE].heap->items[slot] = om_component_value(r, kind, slot, a[1]);
  }
  return s[OM_VALUE].heap->items[slot];
}

static ZxValue om_join(ZxRuntime *r, ZxValue s, const char *text) {
  return zx_join_strings(r, s, zx_utf8(r, text));
}

static ZxValue om_serialize(ZxRuntime *r, ZxValue v, int nested, int depth) {
  if (depth > 128) {
    dom_exception(r, "RangeError", "CSS expression is too deep");
  }
  ZxValue *s = om_find(r, v);
  if (!s) {
    return zx_text(r, v);
  }
  int k = (int)s[OM_KIND].number;
  ZxValue data = s[OM_VALUE];
  char buf[96];
  if (k == OM_UNIT) {
    int u = (int)s[OM_EXTRA].number;
    snprintf(buf, sizeof buf, "%.6g%s", data.number ? data.number : 0,
             u == OM_NUMBER    ? ""
             : u == OM_PERCENT ? "%"
                               : om_units[u].name);
    return zx_utf8(r, buf);
  }
  if (k == OM_IMAGE || k == OM_STYLE) {
    return data;
  }
  if (k == OM_KEYWORD) {
    char name[64];
    member_name(data, name);
    for (char *c = name; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
    if (token_in("auto none initial inherit unset revert revert-layer normal block "
                 "inline flex grid contents inline-block hidden visible absolute "
                 "relative fixed static sticky",
                 name)) {
      return zx_utf8(r, name);
    }
    return escape_css(r, zx_void(), &data, 1);
  }
  if (k == OM_VARIABLE) {
    ZxValue text = zx_join_strings(r, zx_utf8(r, "var("), data);
    if (s[OM_EXTRA].type != ZX_NULL) {
      text = zx_join_strings(r, om_join(r, text, ","),
                             om_serialize(r, s[OM_EXTRA], 0, depth + 1));
    }
    return om_join(r, text, ")");
  }
  int flat = om_flat(r, s);
  if (k == OM_MATRIX) {
    double m[16];
    om_matrix(r, s, m);
    return geo_string(r, m, flat);
  }
  const char *prefix = "", *sep = ", ", *suffix = ")";
  size_t start = 0, end = data.heap->length;
  if (k == OM_TRANSFORM || k == OM_UNPARSED) {
    sep = k == OM_TRANSFORM ? " " : "";
    suffix = "";
  } else if (k >= OM_TRANSLATE && k <= OM_PERSPECTIVE) {
    snprintf(buf, sizeof buf, "%s%s(", om_transforms[k - OM_TRANSLATE].name,
             !flat && k <= OM_ROTATE ? "3d" : "");
    prefix = buf;
    if (k == OM_SKEW && om_kind(r, data.heap->items[1]) == OM_UNIT &&
        !om_find(r, data.heap->items[1])[OM_VALUE].number) {
      end = 1;
    }
    if (flat && k == OM_ROTATE) {
      start = 3;
    } else if (flat && (k == OM_TRANSLATE || k == OM_SCALE)) {
      end = 2;
    }
  } else if (k == OM_MIN || k == OM_MAX || k == OM_CLAMP) {
    snprintf(buf, sizeof buf, "%s(", om_ops[k - OM_SUM]);
    prefix = buf;
  } else {
    prefix = nested ? "(" : "calc(";
    sep = k == OM_PRODUCT ? " * " : " + ";
  }
  ZxValue text = zx_utf8(r, prefix);
  ZxRoots roots = {r->roots, &text, 1};
  r->roots = &roots;
  if (k == OM_NEGATE || k == OM_INVERT) {
    text = om_join(r, text, k == OM_NEGATE ? "-" : "1 / ");
  }
  for (size_t i = start; i < end; i++) {
    ZxValue item = data.heap->items[i];
    const char *delim = sep;
    if (i > start && ((k == OM_PRODUCT && om_kind(r, item) == OM_INVERT) ||
                      (k == OM_SUM && om_kind(r, item) == OM_NEGATE))) {
      delim = k == OM_SUM ? " - " : " / ";
      item = om_find(r, item)[OM_VALUE].heap->items[0];
    }
    if (i > start) {
      text = om_join(r, text, delim);
    }
    text = zx_join_strings(
        r, text, om_serialize(r, item, k >= OM_SUM && k <= OM_CLAMP, depth + 1));
  }
  text = om_join(r, text, suffix);
  r->roots = roots.parent;
  return text;
}

static ZxValue om_string(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0];
  om_require(r, self, (int)args[0].number);
  return om_serialize(r, self, 0, 0);
}

static ZxValue om_walk(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items, result = zx_void();
  char name[64];
  member_name(args[0], name);
  int k = om_kind(r, a[0]);
  if (k != OM_UNPARSED && k != OM_TRANSFORM && k != OM_ARRAY) {
    om_error(r);
  }
  list_walk(r, a[0], name, a + 1, args[1].heap->length - 1, &result);
  return result;
}

static void om_method(ZxRuntime *r, ZxValue proto, const char *name, ZxNative fn,
                      ZxValue id, int arity) {
  define_with(r, proto, zx_utf8(r, name),
              property_of(r, receiver_function(r, fn, id, name, arity), 1, 1));
}

static void om_iterable(ZxRuntime *r, ZxValue proto, ZxNative fn, int map) {
  const char *names[] = {"entries", "keys", "values", "forEach"};
  for (int i = 0; i < 4; i++) {
    om_method(r, proto, names[i], fn, zx_utf8(r, names[i]), i == 3);
  }
  define_with(r, proto, well_known(r, "iterator"),
              property_of(r, field(r, proto, map ? "entries" : "values"), 1, 0));
}

/* Parse an individual declaration value. The CSS declaration parser is the
 * authority on which values belong to the requested property. */
static ZxValue om_parse_transform(ZxRuntime *r, const char *p) {
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  while (*(p = om_space(p))) {
    const char *open = strchr(p, '(');
    if (!open) {
      om_error(r);
    }
    size_t len = (size_t)(open - p);
    int k = OM_TRANSLATE;
    for (; k <= OM_MATRIX; k++) {
      const char *name = om_transforms[k - OM_TRANSLATE].name;
      size_t size = strlen(name);
      if ((len == size || (len == size + 2 && !strncasecmp(p + size, "3d", 2))) &&
          !strncasecmp(p, name, size)) {
        break;
      }
    }
    if (k > OM_MATRIX) {
      om_error(r);
    }
    p = open + 1;
    ZxValue args[16] = {0};
    ZxRoots operands = {r->roots, args, 16};
    r->roots = &operands;
    size_t n = 0;
    for (;;) {
      if (n == 16) {
        om_error(r);
      }
      args[n++] = om_atom(r, &p, 0);
      p = om_space(p);
      if (*p != ',') {
        break;
      }
      p++;
    }
    if (*p != ')') {
      om_error(r);
    }
    p++;
    if (k == OM_MATRIX) {
      if (n != 6 && n != 16) {
        om_error(r);
      }
      double m[16];
      geo_identity(m);
      for (size_t j = 0; j < n; j++) {
        m[n == 6 ? geo_affine[j] : (int)j] = om_convert(r, args[j], OM_NUMBER);
      }
      args[0] = geo_make(r, active_document(r), GEO_MATRIX, m, n == 6, NULL);
      n = 1;
    }
    if (k == OM_SKEW && n == 1) {
      args[1] = om_unit(r, 0, OM_ANGLE);
      n++;
    }
    if (k == OM_SCALE && n == 1) {
      args[1] = args[0];
      n++;
    }
    if (k == OM_TRANSLATE && n == 1) {
      args[1] = om_unit(r, 0, OM_LENGTH);
      n++;
    }
    if (n < (size_t)om_classes[k].arity) {
      om_error(r);
    }
    push(r, list, om_component(r, k, args, n));
    r->roots = operands.parent;
  }
  ZxValue out = om_list(r, OM_TRANSFORM, list);
  r->roots = roots.parent;
  return out;
}

/* Retain var() references as mutable segments rather than flattening the
 * declaration to a single string. Nested fallbacks have their own lists. */
static ZxValue om_unparsed(ZxRuntime *r, const char *p, const char *end, int depth) {
  if (depth > 64) {
    om_error(r);
  }
  ZxValue segments = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &segments, 1};
  r->roots = &roots;
  const char *start = p;
  while (p < end) {
    if (*p == '\\') {
      p += p + 1 < end ? 2 : 1;
      continue;
    }
    if (*p == '"' || *p == '\'') {
      char quote = *p++;
      while (p < end && *p != quote) {
        p += *p == '\\' && p + 1 < end ? 2 : 1;
      }
      if (p < end) {
        p++;
      }
      continue;
    }
    if (end - p < 4 || strncasecmp(p, "var(", 4)) {
      p++;
      continue;
    }
    const char *close = closing(p + 3, end);
    if (close == end) {
      om_error(r);
    }
    if (p > start) {
      push(r, segments, zx_utf8_bytes(r, start, p - start));
    }
    const char *name = om_space(p + 4),
               *comma = memchr(name, ',', (size_t)(close - name)),
               *last = comma ? comma : close;
    while (last > name && css_blank(last[-1])) {
      last--;
    }
    ZxValue fallback = comma ? om_unparsed(r, comma + 1, close, depth + 1) : zx_null();
    ZxValue key = om_keyword(r, zx_utf8_bytes(r, name, last - name), 1);
    push(r, segments, om_create(r, OM_VARIABLE, key, fallback));
    p = start = close + 1;
  }
  if (start < end) {
    push(r, segments, zx_utf8_bytes(r, start, end - start));
  }
  ZxValue out = om_list(r, OM_UNPARSED, segments);
  r->roots = roots.parent;
  return out;
}

static ZxValue om_reify(ZxRuntime *r, const char *key, const char *p) {
  if (custom_name(key) || strstr(p, "var(")) {
    return om_unparsed(r, p, p + strlen(p), 0);
  }
  if (!strcmp(key, "transform") && strchr(p, '(')) {
    return om_parse_transform(r, p);
  }
  if (!strncasecmp(p, "url(", 4)) {
    return om_create(r, OM_IMAGE, zx_utf8(r, p), zx_void());
  }
  if (css_number_starts(p, p + strlen(p)) || !strncasecmp(p, "calc(", 5) ||
      !strncasecmp(p, "min(", 4) || !strncasecmp(p, "max(", 4) ||
      !strncasecmp(p, "clamp(", 6)) {
    const char *end = p;
    ZxValue value = om_atom(r, &end, 0);
    if (!*om_space(end)) {
      return value;
    }
  }
  return om_create(r, strpbrk(p, " (,#") ? OM_STYLE : OM_KEYWORD, zx_utf8(r, p),
                   zx_void());
}

static void om_key(ZxRuntime *r, ZxValue value, char key[64]) {
  member_name(zx_text(r, value), key);
  if (!custom_name(key)) {
    for (char *c = key; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
  }
  if (!known_property(key)) {
    om_error(r);
  }
}

static int om_repeated(const char *key) {
  return token_in(
      "animation-duration animation-delay animation-name animation-timing-function "
      "animation-iteration-count animation-direction animation-fill-mode "
      "animation-play-state transition-property transition-duration transition-delay "
      "transition-timing-function background-image background-position background-size "
      "background-repeat box-shadow text-shadow font-family",
      key);
}

static ZxValue om_values(ZxRuntime *r, const char *key, ZxValue text, int all) {
  char buf[CSS_VALUE];
  om_text(r, text, buf);
  ZxValue list = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  size_t n = !*buf ? 0 : om_repeated(key) ? list_length(buf) : 1;
  for (size_t i = 0; i < n; i++) {
    char item[CSS_VALUE];
    if (n > 1) {
      list_entry(buf, i, item);
    }
    push(r, list, om_reify(r, key, n > 1 ? item : buf));
    if (!all) {
      break;
    }
  }
  r->roots = roots.parent;
  return all ? list : n ? list.heap->items[0] : zx_void();
}

static void om_validate(ZxRuntime *r, const char *key, ZxValue text) {
  char buf[CSS_VALUE];
  om_text(r, text, buf);
  Declarations decl = {0};
  int ok = *buf && declare(&decl, key, buf, 0);
  declarations_free(&decl);
  if (!ok) {
    om_error(r);
  }
}

static ZxValue om_parse_style(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  if (args[1].heap->length < 3) {
    om_error(r);
  }
  ZxValue *a = args[1].heap->items;
  char key[64];
  om_key(r, a[1], key);
  ZxValue text = zx_text(r, a[2]);
  om_validate(r, key, text);
  return om_values(r, key, text, zx_truth(args[0]));
}

/* Cache each live map alongside the element's inline declaration. Reads
 * always reify the current declarations, including edits via cssText. */
static ZxValue om_element_map(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue owner = args[1].heap->items[0];
  if (list_class(owner) == STYLE_RULE) {
    ZxValue *slot =
        list_state(zx_get(r, owner, zx_utf8(r, "style"))) + STYLE_INLINE_MAP;
    if (slot->type == ZX_VOID) {
      *slot = om_create(r, OM_MAP, zx_get(r, owner, zx_utf8(r, "style")), zx_void());
    }
    return *slot;
  }
  Node *node = zx_userdata_data(owner, &node_class);
  if (!node || node->html.type != HTML_ELEMENT) {
    om_error(r);
  }
  if (node->style.type == ZX_VOID) {
    node->style = style_object(r, node->self, 0, zx_void());
  }
  int computed = zx_truth(args[0]);
  ZxValue *slot =
      list_state(node->style) + (computed ? STYLE_COMPUTED_MAP : STYLE_INLINE_MAP);
  if (slot->type == ZX_VOID) {
    ZxValue style = computed ? style_object(r, node->self, 1, zx_void()) : node->style;
    *slot = om_create(r, computed ? OM_READONLY : OM_MAP, style, zx_void());
  }
  return *slot;
}

static ZxValue om_map_walk(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue style = om_require(r, a[0], OM_READONLY)[OM_VALUE];
  char op[64], key[64];
  member_name(args[0], op);
  ZxValue items = zx_array(r, NULL, 0), result = zx_void();
  ZxRoots roots = {r->roots, &items, 1};
  r->roots = &roots;
  size_t n = style_names(r, style, 0, key);
  for (size_t i = 0; i < n; i++) {
    if (i) {
      style_names(r, style, i, key);
    }
    ZxValue pair[] = {zx_utf8(r, key), om_values(r, key, read_style(r, style, key), 1)};
    push(r, items,
         !strcmp(op, "keys")     ? pair[0]
         : !strcmp(op, "values") ? pair[1]
                                 : zx_array(r, pair, 2));
  }
  if (!strcmp(op, "forEach")) {
    if (args[1].heap->length < 2 || a[1].type != ZX_FUNCTION) {
      om_error(r);
    }
    for (size_t i = 0; i < n; i++) {
      ZxValue *pair = items.heap->items[i].heap->items;
      ZxValue given[] = {pair[1], pair[0], a[0]};
      zx_call_this(r, a[1], args[1].heap->length > 2 ? a[2] : zx_void(), given, 3);
    }
  } else {
    result = zx_list_iterator(r, items, 0, 1);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue om_map_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  char op[64], key[64];
  member_name(args[0], op);
  int read = token_in("has get getAll", op);
  ZxValue style = om_require(r, a[0], read ? OM_READONLY : OM_MAP)[OM_VALUE];
  if (!strcmp(op, "clear")) {
    Declarations empty = {0};
    store_style(r, style, &empty);
    return zx_void();
  }
  if (!n) {
    om_error(r);
  }
  om_key(r, a[1], key);
  if (read) {
    ZxValue text = read_style(r, style, key);
    if (!strcmp(op, "has")) {
      return zx_boolean(text.heap->length != 0);
    }
    return om_values(r, key, text, !strcmp(op, "getAll"));
  }
  if (!strcmp(op, "delete")) {
    write_style(r, style, key, zx_utf8(r, ""), 0);
    return zx_void();
  }
  int append = !strcmp(op, "append");
  if (n < 2 || ((append || n > 2) && !om_repeated(key))) {
    om_error(r);
  }
  ZxValue text = append ? read_style(r, style, key) : zx_utf8(r, "");
  ZxRoots roots = {r->roots, &text, 1};
  r->roots = &roots;
  for (size_t i = 2; i <= n; i++) {
    if (om_find(r, a[i])) {
      om_require(r, a[i], OM_STYLE);
    }
    ZxValue item = zx_text(r, a[i]);
    if (text.heap->length) {
      text = om_join(r, text, ", ");
    }
    text = zx_join_strings(r, text, item);
  }
  om_validate(r, key, text);
  write_style(r, style, key, text, 0);
  r->roots = roots.parent;
  return zx_void();
}

static void typed_style_globals(ZxRuntime *r, Node *doc, ZxValue fields, ZxValue css) {
  ZxValue element = node_prototype(r, doc, node_class_named("Element"));
  om_accessor(r, element, "attributeStyleMap", om_element_map, 0, 0);
  om_method(r, element, "computedStyleMap", om_element_map, zx_boolean(1), 0);
  om_accessor(r, node_prototype(r, doc, node_class_named("CSSStyleRule")), "styleMap",
              om_element_map, 0, 0);
  define_with(r, css, well_known(r, "toStringTag"),
              property_of(r, zx_utf8(r, "CSS"), 0, 0));
  for (size_t i = 0; i < OM_UNITS; i++) {
    const char *u = om_units[i].name, *name = !strcmp(u, "q")     ? "Q"
                                              : !strcmp(u, "hz")  ? "Hz"
                                              : !strcmp(u, "khz") ? "kHz"
                                                                  : u;
    om_method(r, css, name, om_factory, zx_number(i), 1);
  }
  for (int k = 0; k < OM_COUNT; k++) {
    const char *name = om_classes[k].name;
    int parent = om_classes[k].parent;
    ZxValue id = zx_number(k), ctor = zx_native_closure(r, typed_style_ctor, &id, 1);
    put(r, fields, name, ctor);
    give_prototype(r, ctor, zx_utf8(r, name));
    define_hidden(r, ctor, "length", zx_number(om_classes[k].arity), 0);
    ZxValue proto = field(r, ctor, "prototype");
    if (parent >= 0) {
      link_parent(r, proto, class_prototype(r, fields, om_classes[parent].name));
      ZxValue pair[] = {ctor, field(r, fields, om_classes[parent].name)};
      zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
    }
    if (k == OM_READONLY) {
      om_accessor(r, proto, "size", om_property, k * 8, 0);
      om_iterable(r, proto, om_map_walk, 1);
      const char *ops[] = {"get", "getAll", "has"};
      for (int j = 0; j < 3; j++) {
        om_method(r, proto, ops[j], om_map_method, zx_utf8(r, ops[j]), 1);
      }
    }
    if (k == OM_MAP) {
      const char *ops[] = {"set", "append", "delete", "clear"};
      for (int j = 0; j < 4; j++) {
        om_method(r, proto, ops[j], om_map_method, zx_utf8(r, ops[j]), j != 3);
      }
    }
    if (k == OM_STYLE) {
      om_method(r, ctor, "parse", om_parse_style, zx_boolean(0), 2);
      om_method(r, ctor, "parseAll", om_parse_style, zx_boolean(1), 2);
    }
    if (k == OM_STYLE || k == OM_COMPONENT) {
      om_method(r, proto, "toString", om_string, id, 0);
    }
    if (k == OM_NUMERIC) {
      const char *ops[] = {"add", "sub",    "mul", "div",   "min",
                           "max", "equals", "to",  "toSum", "type"};
      for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
        om_method(r, proto, ops[i], om_arithmetic, zx_utf8(r, ops[i]),
                  !strcmp(ops[i], "to"));
      }
      om_method(r, ctor, "parse", om_parse_number, id, 1);
    }
    if (k == OM_UNIT || k == OM_KEYWORD || k == OM_VARIABLE) {
      om_accessor(r, proto, k == OM_VARIABLE ? "variable" : "value", om_property, k * 8,
                  1);
      if (k != OM_KEYWORD) {
        om_accessor(r, proto, k == OM_UNIT ? "unit" : "fallback", om_property,
                    k * 8 + 1, 0);
      }
    }
    if (k == OM_MATH) {
      om_accessor(r, proto, "operator", om_property, k * 8, 0);
    }
    if (k >= OM_SUM && k <= OM_INVERT) {
      om_accessor(r, proto, k <= OM_MAX ? "values" : "value", om_property, k * 8, 0);
    }
    if (k == OM_CLAMP) {
      const char *parts[] = {"lower", "value", "upper"};
      for (int i = 0; i < 3; i++) {
        om_accessor(r, proto, parts[i], om_property, k * 8 + i, 0);
      }
    }
    if (k == OM_ARRAY || k == OM_UNPARSED || k == OM_TRANSFORM) {
      om_iterable(r, proto, om_walk, 0);
    }
    if (k == OM_TRANSFORM || k == OM_COMPONENT) {
      om_accessor(r, proto, "is2D", om_property, k * 8, k == OM_COMPONENT);
      om_method(r, proto, "toMatrix", om_to_matrix, id, 0);
    }
    if (k >= OM_TRANSLATE && k <= OM_MATRIX) {
      for (int i = 0; i < 4 && om_transforms[k - OM_TRANSLATE].fields[i]; i++) {
        om_accessor(r, proto, om_transforms[k - OM_TRANSLATE].fields[i], om_property,
                    k * 8 + i, 1);
      }
    }
  }
}
