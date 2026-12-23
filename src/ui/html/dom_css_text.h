/* The parts of a style sheet in the words of a browser: selectors, media queries and
 * the names of its rules. */

static void text_add(RenderedText *out, const char *text, size_t length) {
  for (size_t i = 0; i < length; i++) {
    rendered_byte(out, text[i]);
  }
}

static void text_put(RenderedText *out, const char *text) {
  text_add(out, text, strlen(text));
}

static void text_lower(RenderedText *out, const char *text, size_t length) {
  for (size_t i = 0; i < length; i++) {
    rendered_byte(out, (char)tolower((unsigned char)text[i]));
  }
}

static void text_token(RenderedText *out, const CssLexeme *token) {
  text_add(out, token->start, token->length);
}

/* TEXT in quotes. */
static void text_quoted(RenderedText *out, const char *text) {
  rendered_byte(out, '"');
  for (; *text; text++) {
    if (*text == '"' || *text == '\\') {
      rendered_byte(out, '\\');
    }
    rendered_byte(out, *text);
  }
  rendered_byte(out, '"');
}

/* What was put together, which ends with this. */
static ZxValue text_done(ZxRuntime *r, RenderedText *out) {
  ZxValue text = zx_utf8_bytes(r, out->bytes ? out->bytes : "", out->length);
  free(out->bytes);
  *out = (RenderedText){0};
  return text;
}

static int token_sign(const CssLexeme *token, const char *signs) {
  return token->kind == CSS_TOKEN_DELIM && token->length == 1 &&
         strchr(signs, *token->start) != NULL;
}

/* Reads the next token that isn't a space. Returns whether there was one before it. */
static int next_word(const char **at, CssLexeme *token) {
  int space = 0;
  for (;;) {
    css_token_next(at, token);
    if (token->kind != CSS_TOKEN_WHITESPACE) {
      return space;
    }
    space = 1;
  }
}

/* The a·n+b of `:nth-child()`, after its bracket. Leaves TOKEN at what follows. */
static void nth_form(RenderedText *out, const char **at, CssLexeme *token) {
  char text[64] = "";
  size_t length = 0;
  while (token->kind && token->kind != ')' &&
         !(token->kind == CSS_TOKEN_IDENT && !strcasecmp(token->text, "of"))) {
    for (size_t i = 0; i < token->length && length + 1 < sizeof text; i++) {
      text[length++] = (char)tolower((unsigned char)token->start[i]);
    }
    next_word(at, token);
  }
  text[length] = 0;
  text_put(out, !strcmp(text, "odd")    ? "2n+1"
                : !strcmp(text, "even") ? "2n"
                                        : text + (*text == '+'));
}

static void attribute_form(RenderedText *out, const char **at, CssLexeme *token) {
  int named = 0;
  rendered_byte(out, '[');
  for (next_word(at, token); token->kind && token->kind != ']'; next_word(at, token)) {
    if (token->kind == CSS_TOKEN_STRING ||
        (token->kind == CSS_TOKEN_IDENT && named == 1)) {
      text_quoted(out, token->text);
      named = 2;
    } else if (token->kind == CSS_TOKEN_IDENT) {
      text_put(out, named ? " " : "");
      text_lower(out, token->start, token->length);
    } else {
      text_token(out, token);
      named = *token->start == '=' ? 1 : named;
    }
  }
  rendered_byte(out, ']');
}

/* Whether the selector at AT names the rule around it before its next comma. */
static int names_outer(const char *at) {
  CssLexeme token;
  for (int depth = 0;;) {
    css_token_next(&at, &token);
    depth += token.kind == '(' || token.kind == CSS_TOKEN_FUNCTION ? 1
             : token.kind == ')'                                   ? -1
                                                                   : 0;
    if (!token.kind || (token.kind == ',' && !depth)) {
      return 0;
    }
    if (token_sign(&token, "&")) {
      return 1;
    }
  }
}

static void pseudo_form(RenderedText *out, const char **at, CssLexeme *token) {
  static const char *const parts = "before after first-line first-letter";
  text_put(out, ":");
  css_token_next(at, token);
  if (token->kind == ':') {
    text_put(out, ":");
    css_token_next(at, token);
  } else if (token->kind == CSS_TOKEN_IDENT && token->length < 16) {
    char name[16];
    snprintf(name, sizeof name, "%.*s", (int)token->length, token->start);
    for (char *c = name; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
    text_put(out, token_in(parts, name) ? ":" : "");
  }
  text_lower(out, token->start, token->length);
}

/* The selector TEXT, inside another rule if NESTED. */
static void selector_form(RenderedText *out, const char *text, int nested) {
  const char *at = text;
  CssLexeme token;
  int depth = 0, start = 1, space = 0;
  if (nested && !names_outer(at)) {
    text_put(out, "& ");
  }
  for (;;) {
    space |= next_word(&at, &token);
    if (!token.kind) {
      return;
    }
    if (token_sign(&token, ">+~")) {
      if (out->length && out->bytes[out->length - 1] != ' ') {
        rendered_byte(out, ' ');
      }
      text_token(out, &token);
      rendered_byte(out, ' ');
      start = 1;
      space = 0;
      continue;
    }
    if (token.kind == ',') {
      text_put(out, ", ");
      if (nested && !depth && !names_outer(at)) {
        text_put(out, "& ");
      }
      start = 1;
      space = 0;
      continue;
    }
    if (space && !start && token.kind != ')') {
      rendered_byte(out, ' ');
    }
    start = space = 0;
    if (token.kind == ')') {
      depth--;
      rendered_byte(out, ')');
    } else if (token.kind == '[') {
      attribute_form(out, &at, &token);
    } else if (token.kind == ':') {
      pseudo_form(out, &at, &token);
      if (token.kind == CSS_TOKEN_FUNCTION) {
        depth++;
        start = 1;
        if (!strncasecmp(token.start, "nth-", 4)) {
          next_word(&at, &token);
          nth_form(out, &at, &token);
          if (token.kind == ')') {
            rendered_byte(out, ')');
            depth--;
            start = 0;
          } else if (token.kind) {
            text_put(out, " of ");
          }
        }
      }
    } else if (token_sign(&token, ".")) {
      rendered_byte(out, '.');
      css_token_next(&at, &token);
      text_token(out, &token);
    } else if (token_sign(&token, "*")) {
      /* `*` says nothing before a class, and `*|` nothing before a tag. */
      if (*at == '|' && at[1] != '=') {
        at++;
      } else if (!*at || !strchr(".#[:", *at)) {
        rendered_byte(out, '*');
      }
    } else if (token.kind == CSS_TOKEN_IDENT) {
      text_lower(out, token.start, token.length);
    } else {
      text_token(out, &token);
    }
  }
}

/* Conditions of @media and @container. */

typedef struct {
  const char *at;
  CssLexeme token;
  RenderedText *out;
} QueryReader;

static int query_condition(QueryReader *, int);

static int query_word(const QueryReader *q, const char *words) {
  return q->token.kind == CSS_TOKEN_IDENT && token_in(words, q->token.text);
}

static void query_next(QueryReader *q) {
  next_word(&q->at, &q->token);
  if (q->token.kind == CSS_TOKEN_IDENT) {
    for (char *c = q->token.text; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
  }
}

/* What is asked, as `width >= 600px`, up to its closing bracket. */
static int query_feature(QueryReader *q) {
  int depth = 0, some = 0, wide = 0;
  for (; q->token.kind && (depth || q->token.kind != ')'); some = 1) {
    int sign = token_sign(&q->token, "<>=/"), math = token_sign(&q->token, "+-*");
    if (sign || math) {
      text_put(q->out, " ");
      text_token(q->out, &q->token);
      if (sign && *q->at == '=') {
        rendered_byte(q->out, *q->at++);
      }
      text_put(q->out, " ");
      wide = 1;
    } else {
      int word = token_in("ident number", q->token.kind == CSS_TOKEN_IDENT ? "ident"
                                          : q->token.kind >= CSS_TOKEN_NUMBER &&
                                                  q->token.kind <= CSS_TOKEN_DIMENSION
                                              ? "number"
                                              : "");
      text_put(q->out, some && word && !wide ? " " : "");
      (q->token.kind == CSS_TOKEN_STRING || !strncmp(q->token.start, "--", 2)
           ? text_add
           : text_lower)(q->out, q->token.start, q->token.length);
      text_put(q->out, q->token.kind == ':' || q->token.kind == ',' ? " " : "");
      depth += q->token.kind == '(' || q->token.kind == CSS_TOKEN_FUNCTION;
      depth -= q->token.kind == ')';
      wide =
          strchr(":,(", *q->token.start) != NULL || q->token.kind == CSS_TOKEN_FUNCTION;
    }
    query_next(q);
  }
  return some;
}

static int query_brackets(QueryReader *q) {
  int function = q->token.kind == CSS_TOKEN_FUNCTION;
  if (!function && q->token.kind != '(') {
    return 0;
  }
  text_lower(q->out, q->token.start, q->token.length);
  query_next(q);
  int fits = !function && (q->token.kind == '(' || query_word(q, "not"))
                 ? query_condition(q, 1)
                 : query_feature(q);
  if (!fits || (q->token.kind && q->token.kind != ')')) {
    return 0;
  }
  rendered_byte(q->out, ')');
  query_next(q);
  return 1;
}

/* Conditions in brackets, joined by `and`, or by `or` if MAY_OR. */
static int query_condition(QueryReader *q, int may_or) {
  if (query_word(q, "not")) {
    text_put(q->out, "not ");
    query_next(q);
    return query_brackets(q);
  }
  char joint[4] = "";
  for (;;) {
    if (!query_brackets(q)) {
      return 0;
    }
    if (!query_word(q, *joint ? joint : may_or ? "and or" : "and")) {
      return 1;
    }
    strcpy(joint, query_word(q, "or") ? "or" : "and");
    text_put(q->out, " ");
    text_put(q->out, joint);
    text_put(q->out, " ");
    query_next(q);
  }
}

static int query_media(QueryReader *q) {
  CssLexeme after;
  const char *at = q->at;
  next_word(&at, &after);
  int bracket = after.kind == '(' || after.kind == CSS_TOKEN_FUNCTION;
  if (q->token.kind == '(' || q->token.kind == CSS_TOKEN_FUNCTION ||
      (query_word(q, "not") && bracket)) {
    return query_condition(q, 1) && !q->token.kind;
  }
  int bare = !query_word(q, "not only");
  if (!bare) {
    text_put(q->out, q->token.text);
    text_put(q->out, " ");
    query_next(q);
  }
  if (q->token.kind != CSS_TOKEN_IDENT || query_word(q, "not only and or layer")) {
    return 0;
  }
  int all = bare && query_word(q, "all"), and = 0;
  char type[64];
  snprintf(type, sizeof type, "%.63s", q->token.text);
  query_next(q);
  and = query_word(q, "and");
  if (!all || !and) {
    text_put(q->out, type);
    text_put(q->out, and? " and " : "");
  }
  if (and) {
    query_next(q);
    if (!query_condition(q, 0)) {
      return 0;
    }
  }
  return !q->token.kind;
}

/* The queries in TEXT as an array, each as a browser writes it. */
static ZxValue media_queries(ZxRuntime *r, const char *text) {
  ZxValue queries = zx_array(r, NULL, 0);
  const char *start = text;
  CssLexeme token;
  int depth = 0, some = 0;
  for (const char *at = text;;) {
    css_token_next(&at, &token);
    some |= token.kind && token.kind != CSS_TOKEN_WHITESPACE;
    depth += token.kind == '(' || token.kind == CSS_TOKEN_FUNCTION ? 1
             : token.kind == ')'                                   ? -1
                                                                   : 0;
    if (token.kind && (token.kind != ',' || depth > 0)) {
      continue;
    }
    if (some || token.kind) {
      RenderedText out = {0};
      char *one = strndup(start, (size_t)(token.start - start));
      if (!one) {
        zx_error("out of memory");
      }
      QueryReader q = {.at = one, .out = &out};
      query_next(&q);
      int fits = query_media(&q);
      free(one);
      ZxValue query = text_done(r, &out);
      push(r, queries, fits ? query : zx_utf8(r, "not all"));
    }
    if (!token.kind) {
      return queries;
    }
    start = at;
    depth = 0;
  }
}

static ZxValue join_texts(ZxRuntime *r, ZxValue texts) {
  RenderedText out = {0};
  for (size_t i = 0; i < texts.heap->length; i++) {
    char *text = zx_to_utf8(r, texts.heap->items[i]);
    text_put(&out, i ? ", " : "");
    text_put(&out, text);
    free(text);
  }
  return text_done(r, &out);
}

static ZxValue media_form(ZxRuntime *r, const char *text) {
  return join_texts(r, media_queries(r, text));
}

/* A condition of @container, with the name of the container if it has one. */
static int container_form(RenderedText *out, const char *text) {
  QueryReader q = {.at = text, .out = out};
  query_next(&q);
  if (q.token.kind == CSS_TOKEN_IDENT && !query_word(&q, "not")) {
    text_token(out, &q.token);
    query_next(&q);
    if (!q.token.kind) {
      return 1;
    }
    rendered_byte(out, ' ');
  }
  return query_condition(&q, 1) && !q.token.kind;
}

/* TEXT without spaces at its ends and with single ones in it. */
static void plain_form(RenderedText *out, const char *text) {
  const char *at = text;
  CssLexeme token;
  int space = 0;
  for (;;) {
    space |= next_word(&at, &token);
    if (!token.kind) {
      return;
    }
    if (space && out->length) {
      rendered_byte(out, ' ');
    }
    space = 0;
    text_token(out, &token);
  }
}

/* The names of cascade layers. */
static int layer_form(RenderedText *out, const char *text) {
  const char *at = text;
  CssLexeme token;
  int count = 0, wanted = 1;
  for (;;) {
    int space = next_word(&at, &token);
    if (!token.kind) {
      return wanted && count ? -1 : count;
    }
    if (wanted && token.kind == CSS_TOKEN_IDENT) {
      text_put(out, count && wanted == 1 ? ", " : "");
      text_token(out, &token);
      count += wanted == 1;
      wanted = 0;
    } else if (!wanted && !space && token_sign(&token, ".")) {
      rendered_byte(out, '.');
      wanted = 2;
    } else if (!wanted && token.kind == ',') {
      wanted = 1;
    } else {
      return -1;
    }
  }
}

/* The places of a rule in @keyframes. */
static int keyframe_form(RenderedText *out, const char *text) {
  const char *at = text;
  CssLexeme token;
  for (int count = 0;; count++) {
    char place[32];
    next_word(&at, &token);
    int word = token.kind == CSS_TOKEN_IDENT;
    if (word && !strcasecmp(token.text, "from")) {
      strcpy(place, "0%");
    } else if (word && !strcasecmp(token.text, "to")) {
      strcpy(place, "100%");
    } else if (token.kind == CSS_TOKEN_PERCENTAGE && token.number >= 0 &&
               token.number <= 100) {
      ascii_snprintf(place, sizeof place, "%.6g%%", token.number);
    } else {
      return 0;
    }
    text_put(out, count ? ", " : "");
    text_put(out, place);
    next_word(&at, &token);
    if (token.kind != ',') {
      return !token.kind;
    }
  }
}
