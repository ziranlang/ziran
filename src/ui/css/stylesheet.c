#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

#include "internal.h"

typedef struct {
  const char *path;
  const char *s;
  int i;
  int line;
  char media[256];
} CP;

typedef struct {
  char selector[CSS_MAX_SELECTOR];
  char decls[CSS_MAX_DECLS];
  int decl_len;
  int order;
  int has_custom_properties;
  char media[256];
} Rule;

static Rule *rules;
static int nrules, rule_capacity;
static int viewport_width = 1000, viewport_height = 760;

static void css_die(CP *p, const char *fmt, ...) {
  va_list ap;

  va_start(ap, fmt);
#ifdef __ANDROID__
  char message[1024];
  vsnprintf(message, sizeof message, fmt, ap);
  __android_log_print(ANDROID_LOG_ERROR, "Ziran CSS", "%s:%d: %s", p ? p->path : "css",
                      p ? p->line : 1, message);
#else
  fprintf(stderr, "%s:%d: ", p ? p->path : "css", p ? p->line : 1);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
#endif
  va_end(ap);
  exit(1);
}

static void copy_selector(CP *p, char *to, const char *from) {
  size_t n = strlen(from);
  if (n >= CSS_MAX_SELECTOR) {
    css_die(p, "selector too long");
  }
  memcpy(to, from, n + 1);
}

static void cadv(CP *p) {
  if (p->s[p->i] == '\n') {
    p->line++;
  }
  p->i++;
}

static void cskip(CP *p) {
  for (;;) {
    char c = p->s[p->i];
    if (!c) {
      return;
    }
    if (isspace((unsigned char)c)) {
      cadv(p);
      continue;
    }
    if (c == '/' && p->s[p->i + 1] == '*') {
      cadv(p);
      cadv(p);
      while (p->s[p->i] && !(p->s[p->i] == '*' && p->s[p->i + 1] == '/')) {
        cadv(p);
      }
      if (p->s[p->i]) {
        cadv(p);
        cadv(p);
      }
      continue;
    }
    return;
  }
}

static int read_chunk(CP *p, char *buf, int cap, int *kind) {
  int n = 0;
  int depth = 0;

  cskip(p);
  for (;;) {
    char c = p->s[p->i];
    if (!c) {
      *kind = 0;
      buf[n] = 0;
      return n;
    }
    if (c == '/' && p->s[p->i + 1] == '*') {
      /* Preserve the token boundary for the declaration reader. Selector
       * comments are removed separately, without inventing a combinator. */
      if (n + 4 >= cap) {
        css_die(p, "declaration too long");
      }
      memcpy(buf + n, "/**/", 4);
      n += 4;
      cadv(p);
      cadv(p);
      while (p->s[p->i] && !(p->s[p->i] == '*' && p->s[p->i + 1] == '/')) {
        cadv(p);
      }
      if (p->s[p->i]) {
        cadv(p);
        cadv(p);
      }
      continue;
    }
    if (depth == 0 && (c == ';' || c == '{' || c == '}')) {
      *kind = c;
      cadv(p);
      buf[n] = 0;
      return n;
    }
    if (c == '"' || c == '\'') {
      char q = c;
      if (n >= cap - 1) {
        css_die(p, "declaration too long");
      }
      buf[n++] = c;
      cadv(p);
      while (p->s[p->i] && p->s[p->i] != q) {
        if (n >= cap - 1) {
          css_die(p, "declaration too long");
        }
        buf[n++] = p->s[p->i];
        if (p->s[p->i] == '\\' && p->s[p->i + 1]) {
          cadv(p);
          if (n >= cap - 1) {
            css_die(p, "declaration too long");
          }
          buf[n++] = p->s[p->i];
        }
        cadv(p);
      }
      if (!p->s[p->i]) {
        css_die(p, "unterminated string");
      }
      if (n >= cap - 1) {
        css_die(p, "declaration too long");
      }
      buf[n++] = q;
      cadv(p);
      continue;
    }
    if (c == '(') {
      depth++;
    } else if (c == ')' && depth > 0) {
      depth--;
    }
    if (n >= cap - 1) {
      css_die(p, "declaration too long");
    }
    buf[n++] = c;
    cadv(p);
  }
}

static void selector_comments(char *text) {
  char *out = text, quote = 0;
  for (char *p = text; *p; p++) {
    if (*p == '\\' && p[1]) {
      *out++ = *p++;
      *out++ = *p;
      continue;
    }
    if (quote) {
      if (*p == quote) {
        quote = 0;
      }
      *out++ = *p;
      continue;
    }
    if (*p == '\'' || *p == '"') {
      quote = *p;
    }
    if (!quote && !strncmp(p, "/**/", 4)) {
      p += 3;
      continue;
    }
    *out++ = *p;
  }
  *out = 0;
}

static int add_rule(CP *p, const char *selector) {
  char buf[CSS_MAX_SELECTOR];

  copy_selector(p, buf, selector);
  {
    char *s = trim(buf);
    if (!*s) {
      css_die(p, "empty selector");
    }
    if (strchr(s, '@')) {
      css_die(p, "unsupported at-rule in selector");
    }
    int brackets = 0;
    char quote = 0;
    for (const char *q = s; *q; q++) {
      if (*q == '\\' && q[1]) {
        q++;
        continue;
      }
      if (quote) {
        if (*q == quote) {
          quote = 0;
        }
        continue;
      }
      if (*q == '\'' || *q == '"') {
        quote = *q;
        continue;
      }
      if (*q == '[') {
        brackets++;
      } else if (*q == ']') {
        brackets--;
      }
      if (brackets) {
        continue;
      }
      if (*q == ':') {
        if (q[1] == ':') {
          const char *name = q + 2, *end = name;
          while (isalnum((unsigned char)*end) || *end == '-') {
            end++;
          }
          size_t length = (size_t)(end - name);
          if (!((length == 8 && !strncmp(name, "backdrop", 8)) ||
                (length == 9 && !strncmp(name, "selection", 9)))) {
            css_die(p, "unsupported pseudo-element in '%s'", s);
          }
          q = end - 1;
          continue;
        }
        const char *name = q + 1, *end = name;
        while (isalnum((unsigned char)*end) || *end == '-') {
          end++;
        }
        if (!css_pseudo(name, (size_t)(end - name)) &&
            !((end - name) == 4 && !strncmp(name, "root", 4)) &&
            !((end - name) == 5 && !strncmp(name, "where", 5))) {
          css_die(p, "unsupported pseudo-class in '%s'", s);
        }
      }
    }
  }
  if (nrules == rule_capacity) {
    if (rule_capacity > INT_MAX / 2) {
      css_die(p, "too many CSS rules");
    }
    int capacity = rule_capacity ? rule_capacity + rule_capacity / 2 : 64;
    if ((size_t)capacity > SIZE_MAX / sizeof *rules) {
      css_die(p, "too many CSS rules");
    }
    Rule *expanded = realloc(rules, (size_t)capacity * sizeof *rules);
    if (!expanded) {
      css_die(p, "cannot allocate CSS rules");
    }
    rules = expanded;
    rule_capacity = capacity;
  }
  int index = nrules++;
  Rule *r = &rules[index];
  memset(r, 0, sizeof *r);
  r->order = index;
  snprintf(r->media, sizeof r->media, "%s", p->media);
  copy_selector(p, r->selector, trim(buf));
  return index;
}

static void append_decl(CP *p, Rule *r, const char *decl) {
  char buf[CSS_MAX_DECLS];
  char *s;

  snprintf(buf, sizeof buf, "%s", decl);
  s = trim(buf);
  if (!*s) {
    return;
  }
  if (*s == '@') {
    css_die(p, "unsupported at-rule");
  }
  if (r->decl_len && r->decl_len < CSS_MAX_DECLS - 1) {
    r->decls[r->decl_len++] = ';';
  }
  if (r->decl_len + (int)strlen(s) >= CSS_MAX_DECLS) {
    css_die(p, "rule too large");
  }
  strcpy(r->decls + r->decl_len, s);
  r->decl_len += (int)strlen(s);
}

static void combine_selector(CP *p, const char *parent, const char *child, char *out,
                             int cap) {
  char ps[CSS_MAX_SELECTOR];
  char cs[CSS_MAX_SELECTOR];
  char *parents[16];
  char *children[16];
  int np = 0, nc = 0;
  char *save;
  size_t used = 0;

  copy_selector(p, ps, parent);
  copy_selector(p, cs, child);
  for (char *t = strtok_r(ps, ",", &save); t && np < 16;
       t = strtok_r(NULL, ",", &save)) {
    parents[np++] = trim(t);
  }
  save = NULL;
  for (char *t = strtok_r(cs, ",", &save); t && nc < 16;
       t = strtok_r(NULL, ",", &save)) {
    children[nc++] = trim(t);
  }
  if (!np) {
    css_die(p, "empty parent selector");
  }
  if (!nc) {
    css_die(p, "empty nested selector");
  }

  out[0] = 0;
  for (int i = 0; i < np; i++) {
    for (int j = 0; j < nc; j++) {
      char part[CSS_MAX_SELECTOR];
      const char *c = children[j];
      if (strchr(c, '&')) {
        size_t k = 0;
        for (const char *q = c; *q; q++) {
          if (*q == '&') {
            size_t n = strlen(parents[i]);
            if (k + n >= sizeof part) {
              css_die(p, "selector too long");
            }
            memcpy(part + k, parents[i], n);
            k += n;
          } else {
            if (k + 1 >= sizeof part) {
              css_die(p, "selector too long");
            }
            part[k++] = *q;
          }
        }
        part[k] = 0;
      } else {
        size_t a = strlen(parents[i]), b = strlen(c);
        if (a + b + 2 > sizeof part) {
          css_die(p, "selector too long");
        }
        memcpy(part, parents[i], a);
        part[a] = ' ';
        memcpy(part + a + 1, c, b + 1);
      }
      if (used) {
        if (used + 2 >= (size_t)cap) {
          css_die(p, "selector too long");
        }
        out[used++] = ',';
        out[used++] = ' ';
      }
      if (used + strlen(part) >= (size_t)cap) {
        css_die(p, "selector too long");
      }
      strcpy(out + used, part);
      used += strlen(part);
    }
  }
}

static void parse_block(CP *p, const char *selector);

static int custom_property(const CssDeclaration *declaration) {
  return declaration->name[0] == '-' && declaration->name[1] == '-';
}

static int has_custom_properties(const char *text) {
  CssDeclaration declaration;
  while (css_declaration(&text, &declaration)) {
    if (custom_property(&declaration)) {
      return 1;
    }
  }
  return 0;
}

static void parse_sheet(CP *p, int nested) {
  for (;;) {
    char sel[CSS_MAX_SELECTOR];
    int kind;
    char *s;

    read_chunk(p, sel, sizeof sel, &kind);
    selector_comments(sel);

    if (kind == 0) {
      if (nested) {
        css_die(p, "unterminated media rule");
      }
      return;
    }
    s = trim(sel);
    if (kind == '}' && !*s && nested) {
      return;
    }
    if (!*s) {
      if (kind == ';') {
        continue;
      }
      css_die(p, "unexpected '%c'", kind);
    }
    if (kind != '{') {
      css_die(p, "expected '{' after selector");
    }
    if (*s == '@') {
      if (strncmp(s, "@media ", 7) || *p->media) {
        css_die(p, "unsupported at-rule or nested media condition");
      }
      const char *query = s + 7;
      if (strlen(query) >= sizeof p->media ||
          css_media_matches(query, viewport_width, viewport_height) < 0) {
        css_die(p, "unsupported media condition: %s", query);
      }
      strcpy(p->media, query);
      parse_sheet(p, 1);
      p->media[0] = 0;
      continue;
    }
    parse_block(p, s);
  }
}

static void parse_block(CP *p, const char *selector) {
  // A nested block can move the rule array while its parent is still open.
  int rule = add_rule(p, selector);

  for (;;) {
    char chunk[CSS_MAX_DECLS];
    int kind;

    read_chunk(p, chunk, sizeof chunk, &kind);

    if (kind == 0) {
      css_die(p, "unterminated rule");
    }
    if (kind == ';' || kind == '}') {
      append_decl(p, &rules[rule], chunk);
      if (kind == '}') {
        rules[rule].has_custom_properties = has_custom_properties(rules[rule].decls);
        return;
      }
      continue;
    }
    {
      char combined[CSS_MAX_SELECTOR * 2];
      selector_comments(chunk);
      combine_selector(p, selector, chunk, combined, sizeof combined);
      parse_block(p, combined);
    }
  }
}

void css_reset(void) {
  free(rules);
  rules = NULL;
  nrules = 0;
  rule_capacity = 0;
  css_cache_clear();
  css_variables_reset();
}

void css_add_text(const char *text) {
  css_cache_clear();
  CP p = {.path = "embedded stylesheet", .s = text, .line = 1};
  parse_sheet(&p, 0);
}

void css_add_file(const char *path) {
  css_cache_clear();
  FILE *f = fopen(path, "rb");
  char *buf;
  CP p;

  if (!f) {
    perror(path);
    exit(1);
  }
  buf = malloc(CSS_MAX_FILE + 1);
  if (!buf) {
    fprintf(stderr, "%s: out of memory\n", path);
    exit(1);
  }
  {
    size_t n = fread(buf, 1, CSS_MAX_FILE, f);
    if (ferror(f) || n == CSS_MAX_FILE) {
      fprintf(stderr, "%s: CSS file too large\n", path);
      fclose(f);
      free(buf);
      exit(1);
    }
    fclose(f);
    buf[n] = 0;
  }
  memset(&p, 0, sizeof p);
  p.path = path;
  p.s = buf;
  p.line = 1;
  parse_sheet(&p, 0);
  free(buf);
}

void css_viewport(int width, int height) {
  if (width == viewport_width && height == viewport_height) {
    return;
  }
  viewport_width = width;
  viewport_height = height;
  css_cache_clear();
}

static int active_rule(const Rule *rule) {
  return !*rule->media ||
         css_media_matches(rule->media, viewport_width, viewport_height) > 0;
}

static void variables(const char *text, int important) {
  if (!text) {
    return;
  }
  if (important && !strchr(text, '!')) {
    return;
  }
  CssDeclaration decl;
  while (css_declaration(&text, &decl)) {
    if (decl.important == important && custom_property(&decl)) {
      css_variable(decl.name, decl.value);
    }
  }
}

static void collect_vars(void) {
  css_variables_reset();
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < nrules; i++) {
      if (!rules[i].has_custom_properties || strcmp(rules[i].selector, ":root") ||
          !active_rule(&rules[i])) {
        continue;
      }
      variables(rules[i].decls, important);
    }
  }
}

typedef struct {
  int rule;
  int spec;
  int order;
} Match;

static int matching(const CssNode *node, Match *matches, int custom_properties_only) {
  int nm = 0;

  for (int i = 0; i < nrules; i++) {
    int spec = 0;
    if ((custom_properties_only && !rules[i].has_custom_properties) ||
        !active_rule(&rules[i]) || !css_match(rules[i].selector, node, &spec)) {
      continue;
    }
    if (nm >= CSS_MAX_MATCH) {
      fprintf(stderr, "css: too many matching rules\n");
      exit(1);
    }
    matches[nm].rule = i;
    matches[nm].spec = spec;
    matches[nm].order = rules[i].order;
    nm++;
  }
  for (int i = 1; i < nm; i++) {
    Match m = matches[i];
    int j = i - 1;
    while (j >= 0 && (matches[j].spec > m.spec ||
                      (matches[j].spec == m.spec && matches[j].order > m.order))) {
      matches[j + 1] = matches[j];
      j--;
    }
    matches[j + 1] = m;
  }
  return nm;
}

static void node_variables(const CssNode *node) {
  Match matches[CSS_MAX_MATCH];
  /* Repeat selector matching across ancestors only for inherited custom properties. */
  int count = matching(node, matches, 1);
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      variables(rules[matches[i].rule].decls, important);
    }
    if (!node->pseudo_element) {
      variables(node->inline_style, important);
    }
  }
}

static void scoped_variables(const CssNode *node) {
  const CssNode *path[128];
  int count = 0;
  while (node) {
    if (count == 128) {
      css_die(NULL, "CSS ancestry too deep");
    }
    path[count++] = node;
    node = node->parent;
  }
  while (count) {
    node_variables(path[--count]);
  }
}

static void overflow_compute(Style *style, unsigned char x, unsigned char y) {
  if (style->overflow_x == OVERFLOW_INHERIT) {
    style->overflow_x = x;
  }
  if (style->overflow_y == OVERFLOW_INHERIT) {
    style->overflow_y = y;
  }
  x = style->overflow_x;
  y = style->overflow_y;
  if (y != OVERFLOW_VISIBLE && y != OVERFLOW_CLIP) {
    if (x == OVERFLOW_VISIBLE) {
      style->overflow_x = OVERFLOW_AUTO;
    }
    if (x == OVERFLOW_CLIP) {
      style->overflow_x = OVERFLOW_HIDDEN;
    }
  }
  if (x != OVERFLOW_VISIBLE && x != OVERFLOW_CLIP) {
    if (y == OVERFLOW_VISIBLE) {
      style->overflow_y = OVERFLOW_AUTO;
    }
    if (y == OVERFLOW_CLIP) {
      style->overflow_y = OVERFLOW_HIDDEN;
    }
  }
}

void css_compute(const CssNode *node, Style *style) {
  if (css_cache_get(node, style)) {
    return;
  }
  collect_vars();
  if (node->pseudo_element) {
    CssNode origin = *node;
    origin.pseudo_element = NULL;
    scoped_variables(&origin);
    node_variables(node);
  } else {
    scoped_variables(node);
  }
  memset(style, 0, sizeof *style);
  style->pointer_events = 2;
  const Style *parent = node->pseudo_element ? node->computed
                        : node->parent       ? node->parent->computed
                                             : NULL;
  if (parent) {
    style->flags =
        parent->flags & (STYLE_LINE_HEIGHT | STYLE_LETTER_SPACING | STYLE_TEXT_ALIGN);
    style->line_height = parent->line_height;
    style->line_height_relative = parent->line_height_relative;
    style->letter_spacing = parent->letter_spacing;
    style->text_align = parent->text_align;
  }
  Match matches[CSS_MAX_MATCH];
  int count = matching(node, matches, 0);
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      css_declarations(rules[matches[i].rule].decls, style,
                       rules[matches[i].rule].selector, important);
    }
    if (!node->pseudo_element && node->inline_style) {
      css_declarations(node->inline_style, style, "inline style", important);
    }
  }
  if (style->pointer_events == 2) {
    style->pointer_events = parent ? parent->pointer_events : 0;
  }
  overflow_compute(style, parent ? parent->overflow_x : 0,
                   parent ? parent->overflow_y : 0);
  css_cache_put(style);
}

void css_apply_inline(const char *text, Style *style) {
  collect_vars();
  for (int important = 0; important <= 1; important++) {
    variables(text, important);
  }
  unsigned char inherited = style->pointer_events, x = style->overflow_x,
                y = style->overflow_y;
  for (int important = 0; important <= 1; important++) {
    css_declarations(text, style, "inline style", important);
  }
  if (style->pointer_events == 2) {
    style->pointer_events = inherited;
  }
  overflow_compute(style, x, y);
}
