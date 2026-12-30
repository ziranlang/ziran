#include "grid.h"
#include "font.h"
#include "gradient.h"
#include "page.h"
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
#include "motion.h"
#include "numeric.h"
#include "logical.h"
#include "color.h"
#include "supports.h"
#include "syntax.h"
#include "tree_selectors.h"
#include "../../platform/compat.h"
#include <math.h>

typedef struct Layer {
  struct Layer *parent, *next;
  int order, depth;
  char name[CSS_MAX_SELECTOR];
} Layer;

static Layer *layers;

typedef struct Alias {
  struct Alias *next;
  int selector;
  char name[64], value[CSS_MAX_SELECTOR];
} Alias;

static Alias *aliases;

typedef struct MediaCondition {
  struct MediaCondition *next;
  const struct MediaCondition *parent;
  unsigned depth;
  int supports, supported, container, scoped, conditional;
  const struct MediaCondition *previous_branch;
  CssSelector *from, *to;
  char query[CSS_MAX_SELECTOR];
} MediaCondition;

static MediaCondition *media_conditions;
static int viewport_width = 1000, viewport_height = 760;

static int supports_test(const char *, const char *, void *);

static int conditional_test(const char *name, const char *value, void *context) {
  char query[CSS_MAX_SELECTOR + 3];
  int n = snprintf(query, sizeof query, "(%s)", value);
  if (n < 0 || (size_t)n >= sizeof query) {
    return 0;
  }
  if (!strcmp(name, "media()")) {
    return css_media_matches(query, viewport_width, viewport_height);
  }
  if (!strcmp(name, "supports()")) {
    return css_supports_matches(query, supports_test, context);
  }
  return 0;
}

/* Re-evaluate the entire chain at the current viewport. The first matching
 * branch wins even if multiple sibling conditions are true. */
static int branch_selected(const MediaCondition *condition) {
  for (const MediaCondition *branch = condition; branch;
       branch = branch->previous_branch) {
    int matches =
        !*branch->query || css_supports_matches(branch->query, conditional_test, NULL);
    if (matches != (branch == condition)) {
      return 0;
    }
  }
  return 1;
}

static int media_active(const MediaCondition *condition) {
  for (; condition; condition = condition->parent) {
    if (condition->scoped || condition->container) {
      continue;
    }
    if (condition->conditional) {
      if (!branch_selected(condition)) {
        return 0;
      }
      continue;
    }
    if (!(condition->supports
              ? condition->supported
              : css_media_matches(condition->query, viewport_width, viewport_height))) {
      return 0;
    }
  }
  return 1;
}

static CssResolve resolve_resource;
static CssFontFace register_font;
static int page;

void css_resources(CssResolve resolve, CssFontFace font) {
  resolve_resource = resolve;
  register_font = font;
}

typedef struct CP {
  const struct CP *importer;
  const char *path;
  const char *s;
  const char *scope;
  int i;
  int line;
  const MediaCondition *media;
  Layer *layer;
} CP;

typedef struct {
  char selector[CSS_MAX_SELECTOR];
  CssProperty *decls;
  int order, next_structural;
  Layer *layer;
  int has_custom_properties, has_container, has_important, has_font;
  unsigned ancestor_states;
  const MediaCondition *media;
  char scope[64];
  CssFilter filter;
  CssSelector *compiled;
  uint64_t relative_tags, parent_classes;
} Rule;

/* Only retain ordinary properties that an active sheet actually queries.
 * Custom property queries already use the variable stack. */
typedef struct StyleFeature {
  struct StyleFeature *next;
  size_t index;
  char name[64];
} StyleFeature;

static StyleFeature *style_features;
static size_t style_feature_count;

/* Keep page-break declarations in their original grammar through var()
 * substitution. Only the validated value enters the shared break-* cascade. */
static const char *style_name(const char *name) {
  if ((*name == 'p' || *name == 'P') && (!strcasecmp(name, "page-break-before") ||
                                         !strcasecmp(name, "page-break-after") ||
                                         !strcasecmp(name, "page-break-inside"))) {
    return name + 5;
  }
  return css_property_name(name);
}

static const char *break_value(const char *name, const char *value) {
  return !strcasecmp(value, "always") && !strncasecmp(name, "page-break-", 11) ? "page"
                                                                               : value;
}

static StyleFeature *style_feature(const char *name) {
  name = style_name(name);
  for (StyleFeature *f = style_features; f; f = f->next) {
    if (!strcasecmp(f->name, name)) {
      return f;
    }
  }
  return NULL;
}

typedef struct {
  char *key;
  size_t length, capacity;
  uint64_t ancestry;
  int mark, end_mark, containment;
  char names[512];
  char (*values)[512];
  size_t value_capacity;
} Scope;

enum { CSS_MAX_DEPTH = 128 };

static Rule *rules;
static int nrules, rule_capacity;

/* Index each alternative of a selector by one required feature of the
 * rightmost compound. A collision adds candidates, never drops one. The
 * regular selector matcher remains authoritative, including for :is() and
 * selectors without a positive class, ID or tag requirement. */
typedef struct {
  uint64_t any, classes[64], tags[32], ids[32];
  uint64_t stateful, variables;
} RuleIndex;

static RuleIndex *rule_index;

static unsigned first_bit(uint64_t bits) {
  return (unsigned)__builtin_ctzll(bits);
}

static void index_rule(int index, const CssFilter *filter) {
  RuleIndex *block = &rule_index[index / 64];
  uint64_t bit = UINT64_C(1) << (index % 64);
  if (filter->count < 0) {
    block->any |= bit;
  }
  for (int i = 0; i < filter->count; i++) {
    const CssFilterPart *part = &filter->parts[i];
    if (part->has_id) {
      block->ids[part->id % 32] |= bit;
    } else if (part->classes) {
      block->classes[first_bit(part->classes)] |= bit;
    } else if (part->has_tag) {
      block->tags[part->tag % 32] |= bit;
    } else {
      block->any |= bit;
    }
  }
}

static uint64_t candidates(const RuleIndex *block, const CssNodeFilter *node) {
  uint64_t result = block->any;
  if (node->has_tag) {
    result |= block->tags[node->tag % 32];
  }
  if (node->has_id) {
    result |= block->ids[node->id % 32];
  }
  for (uint64_t bits = node->classes; bits; bits &= bits - 1) {
    result |= block->classes[first_bit(bits)];
  }
  return result;
}

static Scope scopes[CSS_MAX_DEPTH + 1];
static int nscopes, root_mark = -1;
static unsigned observed_states, relative_states;
static int has_transition_rules;
static int structural_head, needs_sibling_info;
static int document_first = -1;
static uint64_t relative_tags;
static char *node_key;
static size_t node_key_length, node_key_capacity;

typedef struct {
  double position;
  CssProperty *decls;
} KeyframeSource;

typedef struct Keyframes {
  struct Keyframes *next;
  char name[CSS_MAX_SELECTOR], scope[64];
  const MediaCondition *media;
  size_t count;
  KeyframeSource *frames;
} Keyframes;

static Keyframes *keyframes;
static CssAnimationFrames **computed_frames;
static size_t computed_count, computed_capacity;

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

/* Like a browser, the sheet drops a rule it cannot use and keeps the rest.
 * A sheet is parsed again when the document styles change, so each dropped
 * rule is reported once. */
static uint64_t warned[256];
static size_t nwarned;

static void css_skip(CP *p, const char *fmt, ...) {
  char message[512];
  int n = snprintf(message, sizeof message, "%s:%d: ", p->path, p->line);
  if (n < 0 || (size_t)n >= sizeof message) {
    n = 0;
  }
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(message + n, sizeof message - (size_t)n, fmt, ap);
  va_end(ap);
  uint64_t hash = UINT64_C(1469598103934665603);
  for (const unsigned char *c = (const unsigned char *)message; *c; c++) {
    hash = (hash ^ *c) * UINT64_C(1099511628211);
  }
  for (size_t i = 0; i < nwarned; i++) {
    if (warned[i] == hash) {
      return;
    }
  }
  if (nwarned < sizeof warned / sizeof *warned) {
    warned[nwarned++] = hash;
  }
#ifdef __ANDROID__
  __android_log_print(ANDROID_LOG_WARN, "Ziran CSS", "%s; skipped", message);
#else
  fprintf(stderr, "%s; skipped\n", message);
#endif
}

static int at_keyword(const char *text) {
  return (int)strcspn(text, " \t\r\n\f({;");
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

static void skip_comment(CP *p) {
  cadv(p);
  cadv(p);
  while (p->s[p->i] && !(p->s[p->i] == '*' && p->s[p->i + 1] == '/')) {
    cadv(p);
  }
  if (p->s[p->i]) {
    cadv(p);
    cadv(p);
  }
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
      skip_comment(p);
      continue;
    }
    return;
  }
}

/* Consume the rest of a dropped rule after its '{', nested blocks included. As in
 * read_chunk, a brace in parentheses belongs to the value. */
static void skip_block(CP *p) {
  int depth = 1, parentheses = 0;
  while (p->s[p->i]) {
    char c = p->s[p->i];
    if (c == '/' && p->s[p->i + 1] == '*') {
      skip_comment(p);
      continue;
    }
    if (c == '"' || c == '\'') {
      /* A string without its closing quote ends with its line. */
      cadv(p);
      while (p->s[p->i] && p->s[p->i] != c && p->s[p->i] != '\n') {
        if (p->s[p->i] == '\\' && p->s[p->i + 1]) {
          cadv(p);
        }
        cadv(p);
      }
      if (p->s[p->i]) {
        cadv(p);
      }
      continue;
    }
    if (c == '\\' && p->s[p->i + 1]) {
      cadv(p);
    } else if (c == '(') {
      parentheses++;
    } else if (c == ')' && parentheses) {
      parentheses--;
    } else if (parentheses) {
      /* Part of a value. */
    } else if (c == '{') {
      depth++;
    } else if (c == '}' && !--depth) {
      cadv(p);
      return;
    }
    cadv(p);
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
      skip_comment(p);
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

static int forgiving_argument(const char *selector, const char *position) {
  const char *ends[CSS_MAX_COMPOUND];
  int count = 0;
  char quote = 0;
  int brackets = 0;
  for (const char *q = selector; q < position; q++) {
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
    }
    if (*q == ']') {
      brackets--;
    }
    if (brackets) {
      continue;
    }
    if (*q == '(') {
      if (count == CSS_MAX_COMPOUND) {
        return 0;
      }
      int forgiving = (q - selector >= 3 && !strncasecmp(q - 3, ":is", 3)) ||
                      (q - selector >= 6 && !strncasecmp(q - 6, ":where", 6));
      ends[count++] = forgiving ? q : NULL;
    } else if (*q == ')' && count) {
      count--;
    }
  }
  for (int i = 0; i < count; i++) {
    if (ends[i]) {
      return 1;
    }
  }
  return 0;
}

/* Returns -1 for a rule the sheet drops; the caller skips its block. */
static int add_rule(CP *p, const char *selector) {
  char buf[CSS_MAX_SELECTOR];

  copy_selector(p, buf, selector);
  {
    char *s = trim(buf);
    if (!*s) {
      css_die(p, "empty selector");
    }
    int brackets = 0;
    char quote = 0;
    /* On the web, an unknown pseudo-class invalidates its selector, not the
     * whole sheet. Let the selector compiler reject it during matching. */
    for (const char *q = s; !resolve_resource && *q; q++) {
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
      if (*q == '@') {
        css_skip(p, "unsupported at-rule in selector '%s'", s);
        return -1;
      }
      if (*q == ':') {
        if (q[1] == ':') {
          const char *name = q + 2, *end = name;
          while (isalnum((unsigned char)*end) || *end == '-') {
            end++;
          }
          size_t length = (size_t)(end - name);
          if (!((length == 6 && !strncmp(name, "before", 6)) ||
                (length == 5 && !strncmp(name, "after", 5)) ||
                (length == 8 && !strncmp(name, "backdrop", 8)) ||
                (length == 9 && !strncmp(name, "selection", 9)) ||
                (length == 11 && !strncasecmp(name, "placeholder", 11)) ||
                /* Selectors 4 keeps every such name valid, so the rest of its list
                 * still applies. An unknown one matches nothing. */
                (length > 8 && !strncasecmp(name, "-webkit-", 8) && *end != '('))) {
            if (!forgiving_argument(s, q)) {
              css_skip(p, "unsupported pseudo-element in '%s'", s);
              return -1;
            }
          }
          q = end - 1;
          continue;
        }
        const char *name = q + 1, *end = name;
        while (isalnum((unsigned char)*end) || *end == '-') {
          end++;
        }
        if (!css_pseudo(name, (size_t)(end - name)) &&
            !css_functional_pseudo(name, (size_t)(end - name)) &&
            !((end - name) == 4 && !strncmp(name, "root", 4)) &&
            !((end - name) == 5 && !strncmp(name, "where", 5)) &&
            !((end - name) == 5 && !strncmp(name, "scope", 5))) {
          if (!forgiving_argument(s, q)) {
            css_skip(p, "unsupported pseudo-class in '%s'", s);
            return -1;
          }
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
    size_t blocks = ((size_t)capacity + 63) / 64;
    size_t old_blocks = ((size_t)rule_capacity + 63) / 64;
    RuleIndex *grown = realloc(rule_index, blocks * sizeof *grown);
    if (!grown) {
      css_die(p, "cannot allocate CSS rule index");
    }
    rule_index = grown;
    memset(grown + old_blocks, 0, (blocks - old_blocks) * sizeof *grown);
    rule_capacity = capacity;
  }
  int index = nrules++;
  Rule *r = &rules[index];
  memset(r, 0, sizeof *r);
  r->order = index;
  r->layer = p->layer;
  r->media = p->media;
  if (p->scope) {
    snprintf(r->scope, sizeof r->scope, "%s", p->scope);
  }
  copy_selector(p, r->selector, trim(buf));
  r->compiled = css_selector_compile(r->selector, &r->filter);
  index_rule(index, &r->filter);
  int structural = 0, relative = 0;
  for (const char *q = r->selector; *q; q++) {
    if (!strncasecmp(q, ":has(", 5)) {
      structural = relative = 1;
      r->relative_tags = css_selector_path_tags(r->compiled);
      relative_tags |= r->relative_tags;
    }
    if (*q == ':' &&
        (!strncasecmp(q + 1, "first-", 6) || !strncasecmp(q + 1, "last-", 5) ||
         !strncasecmp(q + 1, "only-", 5) || !strncasecmp(q + 1, "nth-", 4) ||
         !strncasecmp(q + 1, "empty", 5))) {
      structural = 1;
    }
  }
  if (strchr(r->selector, '+') || strchr(r->selector, '~')) {
    needs_sibling_info = structural = relative = 1;
  }
  if (relative) {
    /* A static :has() and a sibling rule for :focus-visible do not depend
       on hover or press. Include states inside selector arguments and on
       the final compound. Scope boundaries can have their own selectors. */
    relative_states |= css_observed_states(r->selector, 1);
    for (const MediaCondition *condition = p->media; condition;
         condition = condition->parent) {
      if (condition->scoped || condition->container) {
        relative_states = ~0u;
        break;
      }
    }
  }
  if (structural) {
    r->parent_classes = css_selector_parent_classes(r->compiled);
    r->next_structural = structural_head;
    structural_head = index + 1;
  }
  return index;
}

static void append_decl(CP *p, char *decls, size_t *used, char *chunk) {
  char *s = trim(chunk);
  if (!*s) {
    return;
  }
  if (*s == '@') {
    css_skip(p, "unsupported at-rule '%.*s'", at_keyword(s), s);
    return;
  }
  size_t length = strlen(s);
  if (*used + !!*used + length >= CSS_MAX_DECLS) {
    css_die(p, "rule too large");
  }
  if (*used) {
    decls[(*used)++] = ';';
  }
  memcpy(decls + *used, s, length + 1);
  *used += length;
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

static int custom_property(const CssProperty *property) {
  return property->name[0] == '-' && property->name[1] == '-';
}

static CssProperty *parse_declarations(const char *text) {
  CssProperty *first = NULL, **tail = &first;
  CssDeclaration decl;
  while (text && css_declaration(&text, &decl)) {
    const char *canonical = css_property_name(decl.name);
    size_t name = strlen(canonical) + 1, value = strlen(decl.value) + 1;
    CssProperty *property = malloc(sizeof *property + name + value);
    if (!property) {
      css_die(NULL, "cannot allocate CSS declaration");
    }
    property->next = NULL;
    property->important = decl.important;
    memcpy(property->name, canonical, name);
    memcpy(property->name + name, decl.value, value);
    property->value = property->name + name;
    *tail = property;
    tail = &property->next;
  }
  return first;
}

static void free_declarations(CssProperty *property) {
  while (property) {
    CssProperty *next = property->next;
    free(property);
    property = next;
  }
}

static void finish_rule(int index, const char *text) {
  Rule *rule = &rules[index];
  rule->decls = parse_declarations(text);
  for (const CssProperty *decl = rule->decls; decl; decl = decl->next) {
    if (!strncasecmp(decl->name, "transition", 10) &&
        (!decl->name[10] || decl->name[10] == '-')) {
      has_transition_rules = 1;
    }
    rule->has_custom_properties |= custom_property(decl);
    rule->has_container |= !strncasecmp(decl->name, "container", 9);
    rule->has_important |= decl->important;
    rule->has_font |=
        !strncasecmp(decl->name, "font", 4) || !strcasecmp(decl->name, "all");
  }
  rule->ancestor_states =
      css_observed_states(rule->selector, rule->has_custom_properties);
  observed_states |= rule->ancestor_states;
  RuleIndex *block = &rule_index[index / 64];
  uint64_t bit = UINT64_C(1) << (index % 64);
  if (rule->ancestor_states) {
    block->stateful |= bit;
  }
  if (rule->has_custom_properties || rule->has_container) {
    block->variables |= bit;
  }
}

static double keyframe_position(CP *p, const char *selector) {
  if (!strcasecmp(selector, "from")) {
    return 0;
  }
  if (!strcasecmp(selector, "to")) {
    return 1;
  }
  char *end;
  double percent = ascii_strtod(selector, &end);
  if (end == selector || strcmp(end, "%") || !isfinite(percent) || percent < 0 ||
      percent > 100) {
    css_die(p, "invalid keyframe position: %s", selector);
  }
  return percent / 100;
}

static void parse_keyframes(CP *p, char *name) {
  size_t length = strlen(name);
  if (length >= 2 && (*name == '\'' || *name == '"') && name[length - 1] == *name) {
    name[length - 1] = 0;
    name++;
  } else if (!*name || !strcasecmp(name, "none") || strpbrk(name, " \t\r\n,()")) {
    css_die(p, "invalid keyframe name");
  }
  Keyframes *group = calloc(1, sizeof *group);
  if (!group) {
    css_die(p, "cannot allocate keyframes");
  }
  snprintf(group->name, sizeof group->name, "%s", name);
  snprintf(group->scope, sizeof group->scope, "%s", p->scope ? p->scope : "");
  group->media = p->media;
  for (;;) {
    char selector[CSS_MAX_SELECTOR];
    int kind;
    read_chunk(p, selector, sizeof selector, &kind);
    selector_comments(selector);
    if (kind == '}' && !*trim(selector)) {
      break;
    }
    if (kind != '{') {
      css_die(p, "expected keyframe selector");
    }
    char decls[CSS_MAX_DECLS] = {0};
    size_t total = 0;
    do {
      char chunk[CSS_MAX_DECLS];
      read_chunk(p, chunk, sizeof chunk, &kind);
      if (kind != ';' && kind != '}') {
        css_die(p, "invalid keyframe declaration block");
      }
      size_t n = strlen(chunk);
      if (n + 1 >= sizeof decls - total) {
        css_die(p, "keyframe declaration block too large");
      }
      memcpy(decls + total, chunk, n);
      total += n;
      decls[total++] = ';';
      decls[total] = 0;
    } while (kind != '}');
    for (char *part = selector; part;) {
      char *next = strchr(part, ',');
      if (next) {
        *next++ = 0;
      }
      if (group->count >= CSS_MAX_DECLS) {
        css_die(p, "too many keyframe selectors");
      }
      KeyframeSource *frames =
          realloc(group->frames, (group->count + 1) * sizeof *frames);
      if (!frames) {
        css_die(p, "cannot allocate keyframe selector");
      }
      group->frames = frames;
      double position = keyframe_position(p, trim(part));
      CssProperty *source = parse_declarations(decls);
      size_t at = group->count++;
      while (at && group->frames[at - 1].position > position) {
        group->frames[at] = group->frames[at - 1];
        at--;
      }
      group->frames[at] = (KeyframeSource){position, source};
      part = next;
    }
  }
  group->next = keyframes;
  keyframes = group;
}

static int supports_test(const char *name, const char *value, void *context) {
  (void)context;
  return !strcmp(name, "selector()") ? css_selector_supported(value)
                                     : css_supports_declaration(name, value);
}

static Layer *layer_path(CP *p, char *path) {
  Layer *parent = p->layer;
  do {
    char *dot = strchr(path, '.');
    if (dot) {
      *dot = 0;
    }
    char *name = trim(path);
    const char *end = name;
    char decoded[CSS_MAX_SELECTOR] = {0};
    if ((*name || dot) && (!css_ident_read(&end, decoded, sizeof decoded) || *end)) {
      css_die(p, "invalid layer name");
    }
    Layer *found = NULL;
    for (Layer *l = layers; l; l = l->next) {
      if (*decoded && l->parent == parent && !strcmp(l->name, decoded)) {
        found = l;
        break;
      }
    }
    if (!found) {
      found = calloc(1, sizeof *found);
      if (!found) {
        css_die(p, "cannot allocate cascade layer");
      }
      strcpy(found->name, decoded);
      found->parent = parent;
      found->depth = parent ? parent->depth + 1 : 1;
      found->order = layers ? layers->order + 1 : 1;
      found->next = layers;
      layers = found;
    }
    parent = found;
    path = dot ? dot + 1 : NULL;
  } while (path);
  return parent;
}

/* Order siblings at the first differing layer. Direct declarations in a
 * parent belong to its implicit final layer, including the sheet itself. */
static int layer_compare(const Layer *a, const Layer *b) {
  if (a == b) {
    return 0;
  }
  if (!a || !b) {
    return a ? -1 : 1;
  }
  while (a->depth > b->depth) {
    a = a->parent;
  }
  if (a == b) {
    return -1;
  }
  while (b->depth > a->depth) {
    b = b->parent;
  }
  if (a == b) {
    return 1;
  }
  while (a->parent != b->parent) {
    a = a->parent;
    b = b->parent;
  }
  return a->order - b->order;
}

static void define_alias(CP *p, char *text, int selector) {
  const char *rest = text;
  if (selector && *rest++ != ':') {
    return;
  }
  char name[64];
  if (!css_ident_read(&rest, name, sizeof name) || strncmp(name, "--", 2) || !name[2] ||
      !isspace((unsigned char)*rest)) {
    return;
  }
  while (isspace((unsigned char)*rest)) {
    rest++;
  }
  if (!*rest) {
    return;
  }
  Alias *entry = calloc(1, sizeof *entry);
  if (!entry) {
    css_die(p, "cannot allocate CSS alias");
  }
  strcpy(entry->name, name);
  strcpy(entry->value, rest);
  entry->selector = selector;
  entry->next = aliases;
  aliases = entry;
}

/* Expand at token boundaries only. :is() preserves selector-list grouping. */
static void expand_aliases(CP *p, char *text, int selector) {
  if (!aliases) {
    return;
  }
  for (unsigned i = 0; i < 64; i++) {
    const char *cursor = text;
    CssLexeme token;
    int changed = 0;
    while (*cursor) {
      css_token_next(&cursor, &token);
      if ((int)token.kind != (selector ? ':' : '(')) {
        continue;
      }
      const char *rest = cursor;
      if (!selector) {
        while (isspace((unsigned char)*rest)) {
          rest++;
        }
      }
      char name[64];
      if (!css_ident_read(&rest, name, sizeof name) || strncmp(name, "--", 2)) {
        continue;
      }
      if (!selector) {
        while (isspace((unsigned char)*rest)) {
          rest++;
        }
        if (*rest++ != ')') {
          continue;
        }
      }
      Alias *entry = aliases;
      while (entry && (entry->selector != selector || strcmp(entry->name, name))) {
        entry = entry->next;
      }
      if (!entry) {
        continue;
      }
      char expanded[CSS_MAX_SELECTOR];
      int length =
          snprintf(expanded, sizeof expanded, "%.*s%s(%s)%s", (int)(token.start - text),
                   text, selector ? ":is" : "", entry->value, rest);
      if (length < 0 || (size_t)length >= sizeof expanded) {
        css_die(p, "CSS alias expansion too large");
      }
      strcpy(text, expanded);
      changed = 1;
      break;
    }
    if (!changed) {
      return;
    }
  }
  css_die(p, "recursive CSS alias");
}

static CssSelector *scope_selector(CP *p, char **query) {
  char *start = *query;
  if (*start != '(') {
    css_die(p, "expected scope boundary");
  }
  char *end = (char *)css_component_end(++start, ")");
  if (!*end) {
    css_die(p, "unterminated scope boundary");
  }
  *end = 0;
  *query = trim(end + 1);
  CssFilter filter;
  CssSelector *selector = css_selector_compile(trim(start), &filter);
  if (!selector) {
    css_die(p, "invalid scope boundary");
  }
  return selector;
}

static void next_token(const char **cursor, CssLexeme *t) {
  do {
    css_token_next(cursor, t);
  } while (t->kind == CSS_TOKEN_WHITESPACE);
}

static int resource_url(const char **cursor, CssLexeme *url) {
  next_token(cursor, url);
  if (url->kind == CSS_TOKEN_FUNCTION && !strcasecmp(url->text, "url")) {
    next_token(cursor, url);
    CssLexeme end;
    next_token(cursor, &end);
    if (url->kind != CSS_TOKEN_STRING || end.kind != ')') {
      return 0;
    }
  }
  return (url->kind == CSS_TOKEN_STRING || url->kind == CSS_TOKEN_URL) &&
         !url->truncated && *url->text;
}

static void font_face(CP *p, const char *descriptors) {
  if (!register_font || !resolve_resource) {
    return;
  }
  CssDeclaration d;
  char families[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  int count = 0;
  CssResource font = {0};
  while (css_declaration(&descriptors, &d)) {
    if (!strcasecmp(d.name, "font-family")) {
      count = css_font_families(d.value, families);
    } else if (!strcasecmp(d.name, "src")) {
      const char *src = d.value;
      CssLexeme url;
      if (resource_url(&src, &url)) {
        resolve_resource(p->path, url.text, &font);
      }
    }
  }
  if (count == 1 && font.mime && !strncmp(font.mime, "font/", 5)) {
    register_font(families[0], &font);
  }
}

static void definition_block(CP *p, char *header, int function) {
  char descriptors[CSS_MAX_DECLS] = {0};
  size_t used = 0;
  int kind;
  do {
    char chunk[CSS_MAX_DECLS];
    read_chunk(p, chunk, sizeof chunk, &kind);
    size_t n = strlen(chunk);
    if ((kind != ';' && kind != '}') || used + n + 2 > sizeof descriptors) {
      css_die(p, "invalid descriptor block");
    }
    memcpy(descriptors + used, chunk, n);
    used += n;
    descriptors[used++] = ';';
  } while (kind != '}');
  if (media_active(p->media)) {
    if (header) {
      css_define(header, descriptors, function);
    } else {
      font_face(p, descriptors);
    }
  }
}

static int at_rule(const char *text, const char *keyword) {
  size_t n = strlen(keyword);
  return !strncasecmp(text, keyword, n) &&
         (!text[n] || text[n] == '(' || isspace((unsigned char)text[n]));
}

static void watch_style_features(CP *p, const char *query) {
  while (*query) {
    CssLexeme fn;
    css_token_next(&query, &fn);
    if (fn.kind != CSS_TOKEN_FUNCTION || strcasecmp(fn.text, "style")) {
      continue;
    }
    CssLexeme prop;
    do {
      css_token_next(&query, &prop);
    } while (prop.kind == CSS_TOKEN_WHITESPACE);
    if (prop.kind != CSS_TOKEN_IDENT || prop.truncated || strlen(prop.text) >= 64 ||
        !strncmp(prop.text, "--", 2) || style_feature(prop.text)) {
      continue;
    }
    StyleFeature *f = calloc(1, sizeof *f);
    if (!f) {
      css_die(p, "cannot allocate style query");
    }
    strcpy(f->name, style_name(prop.text));
    f->index = style_feature_count++;
    f->next = style_features;
    style_features = f;
  }
}

static void parse_sheet(CP *p, int nested);

static MediaCondition *new_condition(CP *p, const char *query) {
  if (p->media && p->media->depth >= 32) {
    css_die(p, "conditional rule too deeply nested");
  }
  MediaCondition *condition = calloc(1, sizeof *condition);
  if (!condition) {
    css_die(p, "cannot allocate conditional rule");
  }
  copy_selector(p, condition->query, query);
  condition->parent = p->media;
  condition->depth = p->media ? p->media->depth + 1 : 1;
  condition->next = media_conditions;
  media_conditions = condition;
  return condition;
}

static int query_block(const char *at) {
  return at_rule(at, "@media") || at_rule(at, "@supports");
}

static void parse_query_block(CP *p, char *at, const char *selector) {
  int supports = at_rule(at, "@supports");
  MediaCondition *condition = new_condition(p, trim(at + (supports ? 9 : 6)));
  if (supports) {
    condition->supports = 1;
    condition->supported = css_supports_matches(condition->query, supports_test, NULL);
  } else {
    expand_aliases(p, condition->query, 0);
  }
  p->media = condition;
  if (selector) {
    parse_block(p, selector);
  } else {
    parse_sheet(p, 1);
  }
  p->media = condition->parent;
}

static void import_sheet(CP *p, const char *cursor) {
  CssLexeme url;
  CssResource sheet;
  if (!resource_url(&cursor, &url) || !resolve_resource(p->path, url.text, &sheet) ||
      strcmp(sheet.mime, "text/css")) {
    css_die(p, "cannot resolve stylesheet import");
  }
  int depth = 0;
  for (const CP *parent = p; parent; parent = parent->importer) {
    if (!strcmp(parent->path, sheet.path)) {
      return;
    }
    if (++depth > 32) {
      css_die(p, "stylesheet import nesting too deep");
    }
  }
  CP child = {.path = sheet.path,
              .importer = p,
              .line = 1,
              .scope = p->scope,
              .media = p->media,
              .layer = p->layer};
  while (isspace((unsigned char)*cursor)) {
    cursor++;
  }
  if (*cursor) {
    child.media = new_condition(p, cursor);
  }
  char *text = strndup((const char *)sheet.bytes, sheet.length);
  if (!text) {
    css_die(p, "cannot allocate imported stylesheet");
  }
  child.s = text;
  parse_sheet(&child, 0);
  free(text);
}

static void parse_sheet(CP *p, int nested) {
  MediaCondition *chain = NULL;
  for (;;) {
    char sel[CSS_MAX_SELECTOR];
    int kind;
    char *s;

    read_chunk(p, sel, sizeof sel, &kind);
    selector_comments(sel);

    if (kind == 0) {
      if (nested) {
        css_die(p, "unterminated conditional rule");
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
    int otherwise = at_rule(s, "@else");
    if (!otherwise) {
      chain = NULL;
    }
    if (resolve_resource && kind == ';' && !nested && at_rule(s, "@import")) {
      import_sheet(p, s + 7);
      continue;
    }
    if (kind == ';' && at_rule(s, "@layer")) {
      char *list = trim(s + 6), *save = NULL;
      for (char *part = strtok_r(list, ",", &save); part;
           part = strtok_r(NULL, ",", &save)) {
        layer_path(p, part);
      }
      continue;
    }
    if (kind == ';' &&
        (at_rule(s, "@custom-media") || at_rule(s, "@custom-selector"))) {
      int selector = at_rule(s, "@custom-selector");
      define_alias(p, trim(s + (selector ? 16 : 13)), selector);
      continue;
    }
    /* An unknown statement at-rule ends at ';', or at the end of its block. */
    if (kind != '{' && *s == '@' && (kind == ';' || nested)) {
      if (!at_rule(s, "@charset")) {
        css_skip(p, "unsupported at-rule '%.*s'", at_keyword(s), s);
      }
      if (kind == '}') {
        return;
      }
      continue;
    }
    if (kind != '{') {
      css_die(p, "expected '{' after selector");
    }
    if (*s == '@') {
      const char *frames =
          !strncasecmp(s, "@-webkit-", 9) ? "@-webkit-keyframes" : "@keyframes";
      size_t length = strlen(frames);
      if (!strncasecmp(s, frames, length) && isspace((unsigned char)s[length])) {
        parse_keyframes(p, trim(s + length));
        continue;
      }
      if (at_rule(s, "@layer")) {
        Layer *outer = p->layer;
        p->layer = layer_path(p, trim(s + 6));
        if (p->layer->depth > 32) {
          css_die(p, "layers too deeply nested");
        }
        parse_sheet(p, 1);
        p->layer = outer;
        continue;
      }
      if (resolve_resource && at_rule(s, "@font-face")) {
        definition_block(p, NULL, 0);
        continue;
      }
      if (at_rule(s, "@property") || at_rule(s, "@function")) {
        definition_block(p, trim(s + 9), at_rule(s, "@function"));
        continue;
      }
      if (query_block(s)) {
        parse_query_block(p, s, NULL);
        continue;
      }
      int scoped = at_rule(s, "@scope"), container = at_rule(s, "@container");
      int conditional = otherwise || at_rule(s, "@when");
      if (!scoped && !container && !conditional) {
        css_skip(p, "unsupported at-rule '%.*s'", at_keyword(s), s);
        skip_block(p);
        continue;
      }
      char *query = trim(s + (container ? 10 : conditional ? 5 : 6));
      if (conditional &&
          ((otherwise && (!chain || !*chain->query)) ||
           !css_at_rule_prelude(otherwise ? "else" : "when", query, 1))) {
        css_die(p, "invalid conditional branch");
      }
      MediaCondition *condition = new_condition(p, query);
      if (conditional) {
        condition->conditional = 1;
        condition->previous_branch = chain;
        chain = condition;
      }
      condition->container = container;
      if (container) {
        watch_style_features(p, query);
      }
      condition->scoped = scoped;
      if (scoped) {
        if (*query == '(') {
          condition->from = scope_selector(p, &query);
        }
        if (at_rule(query, "to")) {
          query = trim(query + 2);
          condition->to = scope_selector(p, &query);
        }
        if (*query) {
          css_die(p, "invalid scope boundaries");
        }
      }
      p->media = condition;
      parse_sheet(p, 1);
      p->media = condition->parent;
      continue;
    }
    expand_aliases(p, sel, 1);
    parse_block(p, trim(sel));
  }
}

static void parse_block(CP *p, const char *selector) {
  // A nested block can move the rule array while its parent is still open.
  int rule = add_rule(p, selector);
  if (rule < 0) {
    skip_block(p);
    return;
  }
  char decls[CSS_MAX_DECLS] = {0};
  size_t used = 0;

  for (;;) {
    char chunk[CSS_MAX_DECLS];
    int kind;

    read_chunk(p, chunk, sizeof chunk, &kind);

    if (kind == 0) {
      css_die(p, "unterminated rule");
    }
    if (kind == ';' || kind == '}') {
      append_decl(p, decls, &used, chunk);
      if (used && rule < 0) {
        rule = add_rule(p, selector);
      }
      if (kind == '}') {
        if (rule >= 0) {
          finish_rule(rule, decls);
        }
        return;
      }
      continue;
    }
    {
      char combined[CSS_MAX_SELECTOR * 2];
      selector_comments(chunk);
      char *at = trim(chunk);
      if (*at == '@' && !query_block(at)) {
        css_skip(p, "unsupported nested at-rule '%.*s'", at_keyword(at), at);
        skip_block(p);
        continue;
      }
      /* Declarations following a nested block cascade after that block, even
       * when both apply to precisely the same element. */
      if (rule >= 0) {
        finish_rule(rule, decls);
        rule = -1;
        used = 0;
        decls[0] = 0;
      }
      if (*at == '@') {
        parse_query_block(p, at, selector);
      } else {
        combine_selector(p, selector, at, combined, sizeof combined);
        parse_block(p, combined);
      }
    }
  }
}

unsigned css_ancestor_states(void) {
  return observed_states;
}

/* Rules that need sibling counts or child presence re-style after the whole
 * element tree exists. */
int css_sibling_info_needed(void) {
  return needs_sibling_info;
}

int css_tree_info_needed(void) {
  return structural_head != 0;
}

unsigned css_relative_states(void) {
  return relative_states;
}

/* The filter only excludes impossible targets. Include pseudo-elements
 * painted by apply_style on behalf of this node. */
int css_structural_target(const CssNode *node, const CssNames *names) {
  CssNodeFilter target;
  css_filter_node(node, &target);
  uint64_t path = relative_tags ? css_node_path_tags(node) : 0;
  uint64_t parent_classes = 0;
  const CssNode *parent = node->parent;
  CssAncestors ancestors;
  ancestors.pending = node;
  for (int n = structural_head; n; n = rules[n - 1].next_structural) {
    const Rule *rule = &rules[n - 1];
    if (rule->relative_tags && rule->relative_tags != UINT64_MAX &&
        !(rule->relative_tags & path)) {
      continue;
    }
    if (rule->parent_classes) {
      if (parent) {
        CssNodeFilter filter;
        css_filter_node(parent, &filter);
        parent_classes = filter.classes;
        parent = NULL;
      }
      if ((parent_classes & rule->parent_classes) != rule->parent_classes) {
        continue;
      }
    }
    for (target.pseudo = 0; target.pseudo <= 1; target.pseudo++) {
      if (css_selector_structural_target(rule->compiled, &target, &ancestors, names)) {
        return 1;
      }
    }
  }
  return 0;
}

static unsigned long revision;

unsigned long css_revision(void) {
  return revision;
}

static void rules_changed(void) {
  revision++;
  css_cache_clear();
  css_variables_reset();
  nscopes = 0;
  root_mark = -1;
}

void css_reset(void) {
  page = 0;
  css_resources(NULL, NULL);
  for (int i = 0; i < nrules; i++) {
    css_selector_free(rules[i].compiled);
    free_declarations(rules[i].decls);
  }
  free(rules);
  free(rule_index);
  rule_index = NULL;
  rules = NULL;
  nrules = 0;
  rule_capacity = 0;
  observed_states = relative_states = 0;
  structural_head = needs_sibling_info = 0;
  document_first = -1;
  relative_tags = 0;
  css_selector_observations_clear();
  has_transition_rules = 0;
  rules_changed();
  while (keyframes) {
    Keyframes *next = keyframes->next;
    for (size_t i = 0; i < keyframes->count; i++) {
      free_declarations(keyframes->frames[i].decls);
    }
    free(keyframes->frames);
    free(keyframes);
    keyframes = next;
  }
  for (size_t i = 0; i < computed_count; i++) {
    free(computed_frames[i]);
  }
  free(computed_frames);
  computed_frames = NULL;
  computed_count = computed_capacity = 0;
  css_motion_reset();
  css_gradient_reset();
  css_grid_reset();
  css_definitions_reset();
  while (layers) {
    Layer *next = layers->next;
    free(layers);
    layers = next;
  }
  while (aliases) {
    Alias *next = aliases->next;
    free(aliases);
    aliases = next;
  }
  while (style_features) {
    StyleFeature *next = style_features->next;
    free(style_features);
    style_features = next;
  }
  style_feature_count = 0;
  for (size_t i = 0; i < sizeof scopes / sizeof *scopes; i++) {
    free(scopes[i].values);
    scopes[i].values = NULL;
    scopes[i].value_capacity = 0;
  }
  while (media_conditions) {
    css_selector_free(media_conditions->from);
    css_selector_free(media_conditions->to);
    MediaCondition *next = media_conditions->next;
    free(media_conditions);
    media_conditions = next;
  }
}

int css_has_transition_rules(void) {
  return has_transition_rules;
}

void css_add_text(const char *text) {
  css_add_scoped_text(text, NULL);
}

int css_is_page(void) {
  return page;
}

void css_page(void) {
  page = 1;
  css_add_text("@layer -ziran {" CSS_PAGE "}");
}

void css_document_text(const char *text) {
  if (document_first >= 0) {
    for (int i = document_first; i < nrules; i++) {
      css_selector_free(rules[i].compiled);
      free_declarations(rules[i].decls);
      uint64_t *words = (uint64_t *)&rule_index[i / 64];
      uint64_t keep = ~(UINT64_C(1) << (i % 64));
      for (size_t w = 0; w < sizeof(RuleIndex) / sizeof(uint64_t); w++) {
        words[w] &= keep;
      }
    }
    while (structural_head > document_first) {
      structural_head = rules[structural_head - 1].next_structural;
    }
    nrules = document_first;
    document_first = -1;
  }
  rules_changed();
  if (text && *text) {
    document_first = nrules;
    css_add_text(text);
  }
}

void css_add_scoped_text(const char *text, const char *scope) {
  rules_changed();
  CP p = {.path = "embedded stylesheet", .s = text, .scope = scope, .line = 1};
  if (scope && (!*scope || strlen(scope) >= sizeof rules[0].scope)) {
    css_die(&p, "invalid stylesheet scope");
  }
  parse_sheet(&p, 0);
}

void css_add_file(const char *path) {
  rules_changed();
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

int css_viewport_extent(int vertical) {
  return vertical ? viewport_height : viewport_width;
}

int css_media_feature(const char *name, const char *value) {
  if (!css_media_configure(name, value)) {
    return 0;
  }
  rules_changed();
  return 1;
}

void css_viewport(int width, int height) {
  if (width == viewport_width && height == viewport_height) {
    return;
  }
  viewport_width = width;
  viewport_height = height;
  rules_changed();
}

static int active_rule(const Rule *rule) {
  return media_active(rule->media);
}

int css_state_affects_descendants(const CssNode *node, unsigned changed) {
  if (!(changed & observed_states)) {
    return 0;
  }
  for (int base = 0; base < nrules; base += 64) {
    uint64_t remaining = rule_index[base / 64].stateful;
    for (; remaining; remaining &= remaining - 1) {
      const Rule *rule = &rules[base + first_bit(remaining)];
      if ((rule->ancestor_states & changed) && active_rule(rule) &&
          css_selector_affects_descendants(rule->compiled, node, changed,
                                           rule->has_custom_properties)) {
        return 1;
      }
    }
  }
  return 0;
}

static void variables(const CssProperty *decl, int important) {
  for (; decl; decl = decl->next) {
    if (decl->important == important && custom_property(decl)) {
      css_cascade_variable(decl->name, decl->value);
    }
  }
}

typedef struct {
  int rule, spec, proximity, important_rule;
} Match;

static int compare_matches(const Match *a, const Match *b) {
  int order = layer_compare(rules[a->rule].layer, rules[b->rule].layer);
  if (order) {
    return order;
  }
  if (a->spec != b->spec) {
    return a->spec - b->spec;
  }
  if (a->proximity != b->proximity) {
    return b->proximity - a->proximity;
  }
  return rules[a->rule].order - rules[b->rule].order;
}

static void order_matches(Match *matches, int count) {
  for (int i = 1; i < count; i++) {
    Match item = matches[i];
    int j = i;
    while (j && compare_matches(matches + j - 1, &item) > 0) {
      matches[j] = matches[j - 1];
      j--;
    }
    matches[j] = item;
  }
  /* Important declarations reverse the layers, retaining specificity,
   * scoping proximity and source order inside each layer. */
  int dest = 0;
  for (int end = count; end;) {
    int start = end - 1;
    Layer *layer = rules[matches[start].rule].layer;
    while (start && rules[matches[start - 1].rule].layer == layer) {
      start--;
    }
    for (int i = start; i < end; i++) {
      matches[dest++].important_rule = matches[i].rule;
    }
    end = start;
  }
}

static Rule *matched_rule(const Match *matches, int i, int important) {
  return &rules[important ? matches[i].important_rule : matches[i].rule];
}

static void collect_vars(void) {
  css_variables_reset();
  css_registered_initials(1);
  Match matches[CSS_MAX_MATCH];
  int count = 0;
  for (int i = 0; i < nrules; i++) {
    if (*rules[i].scope || !rules[i].has_custom_properties ||
        strcmp(rules[i].selector, ":root") || !active_rule(&rules[i])) {
      continue;
    }
    const MediaCondition *condition = rules[i].media;
    while (condition && !condition->container && !condition->scoped) {
      condition = condition->parent;
    }
    if (condition) {
      continue;
    }
    if (count == CSS_MAX_MATCH) {
      css_die(NULL, "too many root rules");
    }
    matches[count++] = (Match){.rule = i};
  }
  order_matches(matches, count);
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      variables(matched_rule(matches, i, important)->decls, important);
    }
  }
}

static int container_named(const char *names, const char *wanted) {
  if (!*wanted) {
    return 1;
  }
  while (*names) {
    CssLexeme t;
    css_token_next(&names, &t);
    if (t.kind == CSS_TOKEN_IDENT && !strcmp(t.text, wanted)) {
      return 1;
    }
  }
  return 0;
}

static int container_query(const CssNode *node, const char *query) {
  char name[64] = {0};
  const char *start = query;
  if (css_ident_read(&query, name, sizeof name)) {
    if (!strcasecmp(name, "not") || *query == '(') {
      query = start;
      name[0] = 0;
    } else if (!isspace((unsigned char)*query)) {
      return 0;
    }
  }
  while (isspace((unsigned char)*query)) {
    query++;
  }
  int style_query = !strncasecmp(query, "style(", 6);
  int index = nscopes - 2;
  for (const CssNode *ancestor = node->parent; ancestor && index >= 0;
       ancestor = ancestor->parent, index--) {
    const Scope *scope = scopes + index;
    if (!container_named(scope->names, name)) {
      continue;
    }
    if (style_query) {
      const char *end = css_component_end(query + 6, ")");
      if (!*end || end[1]) {
        return 0;
      }
      char content[512];
      size_t n = (size_t)(end - (query + 6));
      memcpy(content, query + 6, n);
      content[n] = 0;
      char *property = trim(content), *value = strchr(property, ':');
      if (value) {
        *value++ = 0;
      }
      property = trim(property);
      if (strncmp(property, "--", 2)) {
        StyleFeature *f = style_feature(property);
        if (!f || f->index >= scope->value_capacity || !scope->values[f->index][0]) {
          return 0;
        }
        const char *actual = scope->values[f->index];
        if (!value) {
          return 1;
        }
        value = trim(value);
        if (!css_supports_declaration(property, value)) {
          return 0;
        }
        CssNumeric a, b;
        const Style *computed = ancestor->computed;
        CssNumericContext ctx = {computed && computed->size ? computed->size : 16, 16,
                                 viewport_width, viewport_height, 0};
        if (css_numeric_read(actual, &ctx, &a) && css_numeric_read(value, &ctx, &b)) {
          return a.unit == b.unit && fabs(a.value - b.value) < 1e-8;
        }
        return !strcmp(actual, break_value(property, value));
      }
      const char *actual = css_variable_at(property, scope->end_mark);
      return actual && (!value || !strcmp(actual, trim(value)));
    }
    const Style *style = ancestor->computed;
    if (!scope->containment || !style) {
      continue;
    }
    int width = style->width_mode == STYLE_PX ? style->width : -1;
    int height = style->height_mode == STYLE_PX ? style->height : -1;
    if (scope->containment == 1) {
      if (style->writing_mode) {
        width = -1;
      } else {
        height = -1;
      }
    }
    return css_container_size_matches(query, width, height, style->writing_mode != 0);
  }
  return 0;
}

static int container_list(const CssNode *node, const char *queries) {
  while (*queries) {
    const char *end = css_component_end(queries, ",");
    char part[CSS_MAX_SELECTOR];
    memcpy(part, queries, (size_t)(end - queries));
    part[end - queries] = 0;
    if (container_query(node, trim(part))) {
      return 1;
    }
    queries = end + !!*end;
  }
  return 0;
}

static int rule_context(const MediaCondition *condition, const CssNode *node,
                        const CssNode **scope, int *proximity) {
  if (!condition) {
    return 1;
  }
  if (!rule_context(condition->parent, node, scope, proximity)) {
    return 0;
  }
  if (condition->container) {
    return container_list(node, condition->query);
  }
  if (!condition->scoped) {
    return 1;
  }
  int distance = 0;
  for (const CssNode *root = node; root; root = root->parent, distance++) {
    if (condition->from ? css_selector_match(condition->from, root, *scope, NULL)
                        : root == *scope || !root->parent) {
      if (condition->to) {
        for (const CssNode *p = node; p != root; p = p->parent) {
          if (css_selector_match(condition->to, p, root, NULL)) {
            return 0;
          }
        }
      }
      *scope = root;
      *proximity = distance;
      return 1;
    }
    if (root == *scope) {
      break;
    }
  }
  return 0;
}

static const CssNode *scope_root(const CssNode *node, const char *scope) {
  for (const CssNode *p = node; p; p = p->parent) {
    for (size_t i = 0; i < p->attribute_count; i++) {
      if (!strcmp(p->attributes[i].name, "data-ziran-scope") &&
          !strcmp(p->attributes[i].value, scope)) {
        return p;
      }
    }
  }
  return NULL;
}

static int matching(const CssNode *node, Match *matches, int custom_properties_only) {
  int nm = 0;
  CssNodeFilter filter;
  css_filter_node(node, &filter);
  CssAncestors ancestors;
  ancestors.pending = node;

  for (int base = 0; base < nrules; base += 64) {
    const RuleIndex *block = &rule_index[base / 64];
    if (custom_properties_only && !block->variables) {
      continue;
    }
    uint64_t remaining = candidates(block, &filter);
    if (custom_properties_only) {
      remaining &= block->variables;
    }
    for (; remaining; remaining &= remaining - 1) {
      int i = base + (int)first_bit(remaining);
      int spec = 0;
      Rule *rule = &rules[i];
      if (!css_filter_allows(&rule->filter, &filter) || !active_rule(rule)) {
        continue;
      }
      const CssNode *scope = *rule->scope ? scope_root(node, rule->scope) : NULL;
      int proximity = INT_MAX;
      if ((*rule->scope && !scope) ||
          !rule_context(rule->media, node, &scope, &proximity) ||
          !css_selector_match_filtered(rule->compiled, node, scope, &filter, &ancestors,
                                       &spec)) {
        continue;
      }
      if (nm >= CSS_MAX_MATCH) {
        fprintf(stderr, "css: too many matching rules\n");
        exit(1);
      }
      matches[nm].rule = i;
      matches[nm].spec = spec;
      matches[nm].proximity = proximity;
      nm++;
    }
  }
  order_matches(matches, nm);
  return nm;
}

static void container_declarations(Scope *scope, const CssProperty *decl,
                                   int important) {
  for (; decl; decl = decl->next) {
    if (decl->important != important || strncasecmp(decl->name, "container", 9) ||
        !css_property_grammar(decl->name, decl->value)) {
      continue;
    }
    char value[sizeof((CssDeclaration *)0)->value];
    strcpy(value, decl->value);
    char *names = NULL, *type = NULL;
    if (!strcasecmp(decl->name, "container")) {
      names = value;
      char *slash = strchr(names, '/');
      if (slash) {
        *slash = 0;
        type = trim(slash + 1);
      } else {
        type = "normal";
      }
    } else if (!strcasecmp(decl->name, "container-name")) {
      names = value;
    } else if (!strcasecmp(decl->name, "container-type")) {
      type = value;
    }
    if (names) {
      strcpy(scope->names, !strcasecmp(trim(names), "none") ? "" : trim(names));
    }
    if (type) {
      scope->containment = (!strncasecmp(type, "inline-size", 11)) ? 1
                           : (!strncasecmp(type, "size", 4))       ? 2
                                                                   : 0;
    }
  }
}

/* Cascade after collecting variables, so later custom property definitions
 * participate in substitution. Accumulate only queried declarations. */
static void cascade_style_features(Scope *scope, const CssProperty *inline_style,
                                   const Match *matches, int count) {
  if (scope->value_capacity < style_feature_count) {
    void *values = realloc(scope->values, style_feature_count * sizeof *scope->values);
    if (!values) {
      css_die(NULL, "cannot allocate style values");
    }
    scope->values = values;
    scope->value_capacity = style_feature_count;
  }
  const Scope *parent = scope > scopes ? scope - 1 : NULL;
  for (StyleFeature *f = style_features; f; f = f->next) {
    char *out = scope->values[f->index];
    const char *inherited = parent ? parent->values[f->index] : "";
    const char *unset = css_property_inherits(f->name) ? inherited : "";
    strcpy(out, unset);
    for (int important = 0; important <= 1; important++) {
      const Layer *layer = NULL;
      char before[512];
      for (int i = 0; i <= count; i++) {
        const Rule *rule = i < count ? matched_rule(matches, i, important) : NULL;
        const CssProperty *decl = rule ? rule->decls : inline_style;
        if (!i || !rule || layer != rule->layer) {
          strcpy(before, out);
          layer = rule ? rule->layer : NULL;
        }
        for (; decl; decl = decl->next) {
          if (decl->important != important ||
              (strcasecmp(style_name(decl->name), f->name) &&
               (strcasecmp(decl->name, "all") || !strcasecmp(f->name, "direction") ||
                !strcasecmp(f->name, "unicode-bidi")))) {
            continue;
          }
          char value[512];
          if (!css_specified_value(decl->name, decl->value, value)) {
            continue;
          }
          if (!strcasecmp(value, "revert-layer")) {
            strcpy(out, before);
          } else if (!strcasecmp(value, "initial")) {
            out[0] = 0;
          } else if (!strcasecmp(value, "inherit")) {
            strcpy(out, inherited);
          } else if (!strcasecmp(value, "unset") || !strcasecmp(value, "revert")) {
            strcpy(out, unset);
          } else {
            strcpy(out, break_value(decl->name, value));
          }
        }
      }
    }
  }
}

static void own_variables(const CssProperty *inline_style, const Match *matches,
                          int count) {
  Scope *scope = &scopes[nscopes - 1];
  scope->names[0] = 0;
  scope->containment = 0;
  css_registered_initials(0);
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      Rule *rule = matched_rule(matches, i, important);
      if (rule->has_custom_properties) {
        variables(rule->decls, important);
      }
      if (rule->has_container) {
        container_declarations(scope, rule->decls, important);
      }
    }
    if (inline_style) {
      variables(inline_style, important);
      container_declarations(scope, inline_style, important);
    }
  }
  if (style_features) {
    cascade_style_features(scope, inline_style, matches, count);
  }
  scope->end_mark = css_variables_mark();
}

static void node_variables(const CssNode *node) {
  Match matches[CSS_MAX_MATCH];
  int count = matching(node, matches, !style_features);
  CssProperty *inline_style = parse_declarations(node->inline_style);
  own_variables(inline_style, matches, count);
  free_declarations(inline_style);
}

static void key_append(const void *data, size_t length) {
  if (length > node_key_capacity - node_key_length) {
    size_t capacity = node_key_capacity ? node_key_capacity : 1024;
    while (length > capacity - node_key_length) {
      capacity *= 2;
    }
    char *grown = realloc(node_key, capacity);
    if (!grown) {
      css_die(NULL, "cannot allocate CSS variable scope");
    }
    node_key = grown;
    node_key_capacity = capacity;
  }
  memcpy(node_key + node_key_length, data, length);
  node_key_length += length;
}

static void key_text(const char *text) {
  size_t length = text ? strlen(text) : SIZE_MAX;
  key_append(&length, sizeof length);
  if (text) {
    key_append(text, length);
  }
}

static void append_node_key(const CssNode *node) {
  /* A scope must not survive a change in what :has() sees from here. */
  for (int i = 0; i < css_relation_words(); i++) {
    uint64_t related = css_relation_word(node, i);
    key_append(&related, sizeof related);
  }
  key_append(&node->state, sizeof node->state);
  key_text(node->tag);
  key_text(node->id);
  key_text(node->classes);
  key_text(node->inline_style);
  key_text(node->pseudo_element);
  key_append(&node->child_index, sizeof node->child_index);
  key_append(&node->child_count, sizeof node->child_count);
  key_append(&node->child_elements, sizeof node->child_elements);
  key_append(&node->type_index, sizeof node->type_index);
  key_append(&node->type_count, sizeof node->type_count);
  unsigned char empty_text = css_text_is_empty(node->text);
  key_append(&empty_text, sizeof empty_text);
  key_append(&node->attribute_count, sizeof node->attribute_count);
  for (size_t i = 0; i < node->attribute_count; i++) {
    key_text(node->attributes[i].name);
    key_text(node->attributes[i].value);
  }
}

static void build_node_key(const CssNode *node) {
  node_key_length = 0;
  append_node_key(node);
  size_t limit = css_sibling_limit(node);
  for (const CssNode *p = node->previous_sibling; p && limit;
       p = p->previous_sibling, limit--) {
    append_node_key(p);
  }
}

static void root_scope(void) {
  if (root_mark < 0) {
    collect_vars();
    root_mark = css_variables_mark();
  }
}

static void leave_scopes(int depth) {
  if (depth < nscopes) {
    css_variables_rewind(scopes[depth].mark);
    nscopes = depth;
  }
  if (!nscopes) {
    css_variables_rewind(root_mark);
  }
}

static void enter_scope(void) {
  Scope *scope = &scopes[nscopes++];
  if (node_key_length > scope->capacity) {
    char *grown = realloc(scope->key, node_key_length);
    if (!grown) {
      css_die(NULL, "cannot allocate CSS variable scope");
    }
    scope->key = grown;
    scope->capacity = node_key_length;
  }
  memcpy(scope->key, node_key, node_key_length);
  scope->length = node_key_length;
  scope->mark = css_variables_mark();
}

static int scoped_variables(const CssNode **path, int count, Match *own,
                            const CssProperty *inline_style) {
  root_scope();
  int depth = 0;
  while (depth < nscopes && depth < count - 1) {
    const CssNode *ancestor = path[count - 1 - depth];
    /* The computed cache already verified the selector inputs and path.
     * Siblings with different styles still share their parent scope. Avoid
     * serializing every ancestor and its inline theme again on each miss. */
    uint64_t identity = css_cache_identity(ancestor);
    if (identity && scopes[depth].ancestry == identity) {
      depth++;
      continue;
    }
    build_node_key(ancestor);
    if (scopes[depth].length != node_key_length ||
        memcmp(scopes[depth].key, node_key, node_key_length)) {
      break;
    }
    scopes[depth].ancestry = identity;
    depth++;
  }
  leave_scopes(depth);
  for (; depth < count; depth++) {
    const CssNode *node = path[count - 1 - depth];
    build_node_key(node);
    enter_scope();
    /* The leaf is being computed. Its previous identity cannot certify it. */
    scopes[depth].ancestry = depth == count - 1 ? 0 : css_cache_identity(node);
    if (depth == count - 1) {
      int own_count = matching(node, own, 0);
      own_variables(inline_style, own, own_count);
      return own_count;
    }
    node_variables(node);
  }
  return 0;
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

static const Keyframes *find_keyframes(const CssAnimation *animation) {
  const Keyframes *global = NULL;
  for (const Keyframes *group = keyframes; group; group = group->next) {
    if (strcmp(group->name, animation->name) || !media_active(group->media)) {
      continue;
    }
    if (!strcmp(group->scope, animation->scope)) {
      return group;
    }
    if (!*group->scope && !global) {
      global = group;
    }
  }
  return global;
}

/* Children inherit the line height of a percentage, not the percentage. */
static void settle_line_height(Style *style, float text_size) {
  if (style->line_height_relative == LINE_HEIGHT_PERCENT) {
    style->line_height *= text_size;
    style->line_height_relative = 0;
  }
}

static const CssAnimationFrames *
resolve_keyframes(const CssMotionSpec *spec, const Style *parent, float text_size) {
  const CssAnimationFrames *next = NULL;
  for (size_t i = css_motion_animations(spec); i > 0; i--) {
    CssAnimation animation = css_motion_animation(spec, i - 1);
    const Keyframes *group = animation.name ? find_keyframes(&animation) : NULL;
    if (!group || !group->count) {
      continue;
    }
    CssAnimationFrames *computed =
        calloc(1, sizeof *computed + group->count * sizeof *computed->frames);
    if (!computed) {
      css_die(NULL, "cannot allocate computed keyframes");
    }
    computed->index = i - 1;
    computed->definition = group;
    for (size_t j = 0; j < group->count; j++) {
      const KeyframeSource *source = &group->frames[j];
      if (!computed->count ||
          computed->frames[computed->count - 1].position != source->position) {
        computed->frames[computed->count++].position = source->position;
      }
      CssKeyframe *frame = &computed->frames[computed->count - 1];
      frame->properties |=
          css_keyframe_declarations(source->decls, &frame->style, parent, group->scope);
      settle_line_height(&frame->style, (frame->style.flags & STYLE_SIZE)
                                            ? frame->style.size
                                            : text_size);
      frame->custom_easing =
          css_motion_keyframe_easing(frame->style.motion, &frame->easing);
    }
    computed->next = next;
    size_t j = 0;
    for (; j < computed_count; j++) {
      const CssAnimationFrames *old = computed_frames[j];
      if (old->definition == group && old->index == computed->index &&
          old->next == next && old->count == computed->count &&
          !memcmp(old->frames, computed->frames,
                  computed->count * sizeof *computed->frames)) {
        free(computed);
        next = old;
        break;
      }
    }
    if (j == computed_count) {
      if (computed_count == computed_capacity) {
        computed_capacity = computed_capacity ? computed_capacity * 2 : 16;
        CssAnimationFrames **items =
            realloc(computed_frames, computed_capacity * sizeof *items);
        if (!items) {
          css_die(NULL, "cannot allocate computed keyframe cache");
        }
        computed_frames = items;
      }
      computed_frames[computed_count++] = computed;
      next = computed;
    }
  }
  return next;
}

/* The default padding of a text field also stands for the 2px frame that a browser
 * draws as its border. A border of the page's own, none included, replaces that
 * frame on its sides, so only the browser's padding is left there: 1px 2px in an
 * input, 2px in a textarea. The other sides keep FRAMED, the default of both. */
static void field_padding(const CssNode *node, Style *style) {
  enum { FRAMED = 4 };

  const unsigned own = (style->flags & STYLE_BORDER)
                           ? 15
                           : style->edge_width_set | style->border_css.style_set;
  if (style->html || (style->flags & STYLE_PADDING) || !own) {
    return;
  }
  int block = 2, inline_ = 2;
  if (!strcmp(node->tag, "input")) {
    static const char *const unframed[] = {"checkbox", "radio",  "range",
                                           "submit",   "button", "reset",
                                           "image",    "color",  "file"};
    const char *type = css_node_attribute(node, "type");
    for (size_t i = 0; type && i < sizeof unframed / sizeof *unframed; i++) {
      if (!strcasecmp(type, unframed[i])) {
        return;
      }
    }
    block = 1;
  } else if (strcmp(node->tag, "textarea")) {
    return;
  }
  for (int side = 0; side < 4; side++) {
    style->padding[side] = !(own & (1u << side)) ? FRAMED : side & 1 ? inline_ : block;
  }
  style->flags |= STYLE_PADDING;
}

static void image_hints(const CssNode *node, Style *style) {
  for (size_t i = 0; i < node->attribute_count; i++) {
    const CssAttribute *a = &node->attributes[i];
    int width = !strcmp(a->name, "width");
    if (!width && strcmp(a->name, "height")) {
      continue;
    }
    char *end;
    long value = strtol(a->value, &end, 10);
    if (end == a->value || value < 0 || value > 32767 || (*end && strcmp(end, "%"))) {
      continue;
    }
    int mode = *end ? STYLE_PERCENT : STYLE_PX;
    if (width) {
      style->width = value;
      style->width_mode = mode;
      style->flags |= STYLE_WIDTH;
    } else {
      style->height = value;
      style->height_mode = mode;
      style->flags |= STYLE_HEIGHT;
    }
  }
  if (style->width_mode == STYLE_PX && style->height_mode == STYLE_PX &&
      style->height) {
    style->aspect_ratio = (float)style->width / style->height;
  }
}

/* An em is the final font size of an element, from whichever rule it comes. Find that
 * before anything else. In a page, monospace text is 13 pixels high where other text is
 * 16, unless its size is fixed or its family names another font first. */
static double settle_font(const Match *matches, int count,
                          const CssProperty *inline_style, const Style *style,
                          const Style *parent) {
  Style font = *style;
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      const Rule *rule = matched_rule(matches, i, important);
      if (rule->has_font && (!important || rule->has_important)) {
        css_font_size_declarations(rule->decls, &font, parent, important);
      }
    }
    css_font_size_declarations(inline_style, &font, parent, important);
  }
  double size = css_font_reference(&font, parent);
  int outer = parent && parent->monospace;
  if (page && !font.size_fixed && font.monospace != outer) {
    size = font.monospace ? size * 13 / 16 : size * 16 / 13;
  }
  return size;
}

void css_compute(const CssNode *node, Style *style) {
  if (css_cache_get(node, style)) {
    return;
  }
  const CssNode *path[CSS_MAX_DEPTH + 1];
  int depth = 0, limit = CSS_MAX_DEPTH;
  CssNode origin;
  const CssNode *ancestor = node;
  if (node->pseudo_element) {
    origin = *node;
    origin.pseudo_element = NULL;
    path[depth++] = node;
    ancestor = &origin;
    limit++;
  }
  for (; ancestor; ancestor = ancestor->parent) {
    if (depth == limit) {
      css_die(NULL, "CSS ancestry too deep");
    }
    path[depth++] = ancestor;
  }
  Match matches[CSS_MAX_MATCH];
  CssProperty *inline_style =
      node->pseudo_element ? NULL : parse_declarations(node->inline_style);
  int count = scoped_variables(path, depth, matches, inline_style);
  memset(style, 0, sizeof *style);
  style->pointer_events = 2;
  style->user_select = USER_SELECT_INHERIT;
  const Style *parent = node->pseudo_element ? node->computed
                        : node->parent       ? node->parent->computed
                                             : NULL;
  /* In a window an element without a font of its own takes it from the layout around
   * it. Its declarations still refer to that font. */
  Style heir;
  if (parent && !resolve_resource) {
    heir = *parent;
    heir.size = parent->text_size ? parent->text_size : 16;
    heir.font = parent->text_font;
    heir.weight = parent->text_weight ? parent->text_weight : 40;
    heir.italic = parent->text_italic;
    heir.flags |= STYLE_SIZE | STYLE_FONT | STYLE_WEIGHT | STYLE_ITALIC;
  }
  if (parent) {
    unsigned inherited =
        STYLE_LINE_HEIGHT | STYLE_LETTER_SPACING | STYLE_TEXT_ALIGN | STYLE_COLOR;
    if (!node->pseudo_element && node->tag &&
        (!strcmp(node->tag, "input") || !strcmp(node->tag, "textarea") ||
         !strcmp(node->tag, "select"))) {
      inherited &= ~(unsigned)STYLE_TEXT_ALIGN;
    }
    /* The body of a window has no box, so its font starts in the boxes in it. */
    if (resolve_resource || (!node->pseudo_element && node->parent &&
                             node->parent->tag && !strcmp(node->parent->tag, "body"))) {
      inherited |= STYLE_FONT | STYLE_WEIGHT | STYLE_ITALIC;
      if (resolve_resource || !node->font_size) {
        inherited |= STYLE_SIZE;
      }
      style->font = parent->font;
      style->weight = parent->weight;
      style->italic = parent->italic;
      style->size = parent->size;
    }
    style->flags = parent->flags & inherited;
    style->line_height = parent->line_height;
    style->line_height_relative = parent->line_height_relative;
    style->size_fixed = parent->size_fixed;
    style->monospace = parent->monospace;
    style->letter_spacing = parent->letter_spacing;
    style->word_spacing = parent->word_spacing;
    style->border_collapse = parent->border_collapse;
    style->text_paint = parent->text_paint;
    style->fill = parent->fill;
    style->fill_set = parent->fill_set & 3;
    style->text_align = (inherited & STYLE_TEXT_ALIGN) ? parent->text_align : 0;
    style->white_space = parent->white_space;
    style->overflow_wrap = parent->overflow_wrap;
    style->word_break = parent->word_break;
    style->balanced = parent->balanced;
    style->color = parent->color;
    style->visibility = parent->visibility;
    style->color_scheme = parent->color_scheme;
    style->text_transform = parent->text_transform;
    style->list_type = parent->list_type;
    style->list_position = parent->list_position;
    style->writing_mode = parent->writing_mode;
    style->text_direction = parent->text_direction;
  }
  const float own_size = node->pseudo_element ? 0 : node->font_size;
  if (parent && !resolve_resource) {
    parent = &heir;
    style->text_size = own_size ? own_size : heir.size;
  }
  /* HTML user-agent list and box-sizing defaults precede the author cascade. */
  if (node->tag && !node->pseudo_element) {
    if (!strcmp(node->tag, "button") || !strcmp(node->tag, "select") ||
        !strcmp(node->tag, "table") || !strcmp(node->tag, "hr")) {
      style->box_sizing = BOX_SIZING_BORDER;
    }
    if (!strcmp(node->tag, "b") || !strcmp(node->tag, "strong")) {
      /* font-weight: bolder */
      int weight = parent && (parent->flags & STYLE_WEIGHT) ? parent->weight : 40;
      style->weight = weight < 35 ? 40 : weight < 55 ? 70 : 90;
      style->flags |= STYLE_WEIGHT;
    }
    const char *direction = css_node_attribute(node, "dir");
    const int follows = css_direction_auto(node);
    if (follows) {
      style->text_direction = node->text_rtl;
    } else if (direction &&
               (!strcasecmp(direction, "rtl") || !strcasecmp(direction, "ltr"))) {
      style->text_direction = !strcasecmp(direction, "rtl");
    }
    if (!strcmp(node->tag, "bdo")) {
      style->unicode_bidi = UNICODE_BIDI_ISOLATE_OVERRIDE;
    } else if (follows && (!strcmp(node->tag, "input") || !strcmp(node->tag, "pre") ||
                           !strcmp(node->tag, "textarea"))) {
      style->unicode_bidi = UNICODE_BIDI_PLAINTEXT;
    } else if (follows || direction) {
      style->unicode_bidi = UNICODE_BIDI_ISOLATE;
    }
    if (!strcmp(node->tag, "ol")) {
      style->list_type = LIST_DECIMAL;
    } else if (!strcmp(node->tag, "ul")) {
      int nesting = 0;
      for (const CssNode *p = node->parent; p; p = p->parent) {
        if (p->tag && (!strcmp(p->tag, "ul") || !strcmp(p->tag, "ol"))) {
          nesting++;
        }
      }
      style->list_type = nesting == 0   ? LIST_DISC
                         : nesting == 1 ? LIST_CIRCLE
                                        : LIST_SQUARE;
    } else if (!strcmp(node->tag, "summary")) {
      style->list_type = LIST_DISCLOSURE_CLOSED;
      style->list_position = LIST_INSIDE;
    }
  }
  if (resolve_resource && node->tag && !node->pseudo_element &&
      (!strcmp(node->tag, "img") || !strcmp(node->tag, "svg"))) {
    image_hints(node, style);
  }
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      const Rule *rule = matched_rule(matches, i, important);
      if (!important || rule->has_important) {
        css_writing_declarations(rule->decls, style, parent, important);
        css_color_declarations(rule->decls, style, parent, important);
      }
    }
    if (inline_style) {
      css_writing_declarations(inline_style, style, parent, important);
      css_color_declarations(inline_style, style, parent, important);
    }
  }
  if (node->tag && !node->pseudo_element &&
      (!strcmp(node->tag, "ol") || !strcmp(node->tag, "ul") ||
       !strcmp(node->tag, "menu") || !strcmp(node->tag, "dir"))) {
    /* The markers of the items stand here. */
    style->padding[style->text_direction ? 1 : 3] = 40;
    style->flags |= STYLE_PADDING;
  }
  const double em = settle_font(matches, count, inline_style, style, parent);
  css_em_settle(em);
  for (int important = 0; important <= 1; important++) {
    for (int i = 0; i < count; i++) {
      const Rule *rule = matched_rule(matches, i, important);
      if (!important || rule->has_important) {
        css_declarations(rule->decls, style, parent, rule->selector, important,
                         rule->scope);
      }
    }
    if (inline_style) {
      css_declarations(inline_style, style, parent, "inline style", important, NULL);
    }
  }
  css_em_settle(0);
  if (page && style->monospace != (parent && parent->monospace)) {
    style->size = (float)em;
    style->flags |= STYLE_SIZE;
  }
  free_declarations(inline_style);
  style->html = resolve_resource != NULL;
  if (node->tag && !node->pseudo_element) {
    field_padding(node, style);
  }
  if (style->html &&
      (style->position == POSITION_ABSOLUTE || style->position == POSITION_FIXED) &&
      !(style->flags & STYLE_DISPLAY)) {
    style->display = STYLE_DISPLAY_BLOCK;
    style->flags |= STYLE_DISPLAY;
  }
  if (style->pointer_events == 2) {
    style->pointer_events = parent ? parent->pointer_events : 0;
  }
  if (style->user_select == USER_SELECT_INHERIT) {
    /* What is inside a contained selection is ordinary text. */
    int outer = parent ? parent->user_select : USER_SELECT_NONE;
    style->user_select = outer == USER_SELECT_CONTAIN ? USER_SELECT_TEXT : outer;
  }
  overflow_compute(style, parent ? parent->overflow_x : 0,
                   parent ? parent->overflow_y : 0);
  style->text_size = (style->flags & STYLE_SIZE) && style->size ? style->size
                     : own_size                                 ? own_size
                     : parent && parent->text_size              ? parent->text_size
                                                                : 16;
  style->text_font = (style->flags & STYLE_FONT) ? style->font
                     : parent                    ? parent->text_font
                                                 : 0;
  style->text_weight = (style->flags & STYLE_WEIGHT)   ? style->weight
                       : parent && parent->text_weight ? parent->text_weight
                                                       : 40;
  style->text_italic = (style->flags & STYLE_ITALIC) ? style->italic
                       : parent                      ? parent->text_italic
                                                     : 0;
  settle_line_height(style, style->text_size);
  if (style->motion) {
    style->animation_frames =
        resolve_keyframes(style->motion, parent, style->text_size);
  }
  /* rem lengths follow the root element font size. */
  if (!node->parent && !node->pseudo_element && (style->flags & STYLE_SIZE) &&
      style->size) {
    css_root_font_size(style->size);
  }
  css_cache_put(style);
}

void css_apply_inline(const char *text, Style *style) {
  CssProperty *decls = parse_declarations(text);
  root_scope();
  leave_scopes(0);
  for (int important = 0; important <= 1; important++) {
    variables(decls, important);
  }
  unsigned char select = style->user_select;
  unsigned char inherited = style->pointer_events, x = style->overflow_x,
                y = style->overflow_y;
  for (int important = 0; important <= 1; important++) {
    css_writing_declarations(decls, style, NULL, important);
    css_color_declarations(decls, style, NULL, important);
  }
  for (int important = 0; important <= 1; important++) {
    css_declarations(decls, style, NULL, "inline style", important, NULL);
  }
  free_declarations(decls);
  if (style->pointer_events == 2) {
    style->pointer_events = inherited;
  }
  if (style->user_select == USER_SELECT_INHERIT) {
    style->user_select = select;
  }
  overflow_compute(style, x, y);
}
