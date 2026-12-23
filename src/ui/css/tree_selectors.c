#include "tree_selectors.h"
#include "syntax.h"
#include <ctype.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

static const char *space(const char *s) {
  while (isspace((unsigned char)*s)) {
    s++;
  }
  return s;
}

static int named(const char *name, size_t length, const char *want) {
  return strlen(want) == length && !strncasecmp(name, want, length);
}

const char *css_node_attribute(const CssNode *node, const char *name) {
  for (size_t i = 0; i < node->attribute_count; i++) {
    if (!strcasecmp(name, node->attributes[i].name)) {
      return node->attributes[i].value;
    }
  }
  if (!strcasecmp(name, "id") && node->id && *node->id) {
    return node->id;
  }
  if (!strcasecmp(name, "class") && node->classes && *node->classes) {
    return node->classes;
  }
  return NULL;
}

/* Bounded CSS An+B grammar. A sign belongs to its coefficient; whitespace
 * around the offset sign is allowed. Never accept a prefix of an argument. */
static int integer(const char **cursor, int *value) {
  const char *s = *cursor;
  if (!isdigit((unsigned char)*s)) {
    return 0;
  }
  int n = 0;
  do {
    int digit = *s++ - '0';
    if (n > (2147483647 - digit) / 10) {
      return 0;
    }
    n = n * 10 + digit;
  } while (isdigit((unsigned char)*s));
  *value = n;
  *cursor = s;
  return 1;
}

int css_nth_parse(const char *text, int *a, int *b) {
  const char *s = space(text);
  if (!strncasecmp(s, "odd", 3) && !*space(s + 3)) {
    *a = 2;
    *b = 1;
    return 1;
  }
  if (!strncasecmp(s, "even", 4) && !*space(s + 4)) {
    *a = 2;
    *b = 0;
    return 1;
  }
  int sign = 1, number = 1;
  if (*s == '+' || *s == '-') {
    sign = *s++ == '-' ? -1 : 1;
  }
  int digits = isdigit((unsigned char)*s);
  if (digits && !integer(&s, &number)) {
    return 0;
  }
  int coefficient = 0, offset = 0;
  if (*s == 'n' || *s == 'N') {
    coefficient = sign * number;
    s = space(s + 1);
    if (*s) {
      if (*s != '+' && *s != '-') {
        return 0;
      }
      sign = *s++ == '-' ? -1 : 1;
      s = space(s);
      if (!integer(&s, &offset)) {
        return 0;
      }
      offset *= sign;
    }
  } else if (digits) {
    offset = sign * number;
  } else {
    return 0;
  }
  if (*space(s)) {
    return 0;
  }
  *a = coefficient;
  *b = offset;
  return 1;
}

static int nth(const char *argument, int index) {
  int a, b;
  if (index < 1 || !css_nth_parse(argument, &a, &b)) {
    return 0;
  }
  int64_t delta = (int64_t)index - b;
  return a ? delta % a == 0 && delta / a >= 0 : delta == 0;
}

int css_text_is_empty(const char *text) {
  for (const char *s = text; s && *s; s++) {
    if (!isspace((unsigned char)*s)) {
      return 0;
    }
  }
  return 1;
}

static const char *const plain[] = {"first-child",   "last-child",   "only-child",
                                    "first-of-type", "last-of-type", "only-of-type",
                                    "empty"};
static const char *const functional[] = {
    "nth-child", "nth-last-child", "nth-of-type", "nth-last-of-type", "lang", "dir"};

unsigned css_tree_flag(const char *name, size_t length) {
  for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) {
    if (named(name, length, plain[i])) {
      return 1u << i;
    }
  }
  return 0;
}

/* Matching and computed-style keys must agree, including during the first
 * tree pass when sibling counts are still unknown. Bits follow plain[]. */
unsigned css_tree_flags(const CssNode *node, unsigned mask) {
  unsigned flags =
      (node->child_index == 0) |
      ((node->child_count > 0 && node->child_index == node->child_count - 1) << 1) |
      ((node->child_count == 1) << 2) | ((node->type_index == 0) << 3) |
      ((node->type_count > 0 && node->type_index == node->type_count - 1) << 4) |
      ((node->type_count == 1) << 5);
  if ((mask & (1u << 6)) && !node->child_elements && css_text_is_empty(node->text)) {
    flags |= 1u << 6;
  }
  return flags & mask;
}

int css_tree_pseudo_known(const char *name, size_t length) {
  if (css_tree_flag(name, length)) {
    return 1;
  }
  for (size_t i = 0; i < sizeof functional / sizeof *functional; i++) {
    if (named(name, length, functional[i])) {
      return 1;
    }
  }
  return 0;
}

/* RFC 4647 extended filtering, with the wildcard matching complete subtags. */
static int language_matches(const char *language, const char *range) {
  if (!*language && *range) {
    return 0;
  }
  const char *r = range, *l = language;
  int first = 1;
  while (*r) {
    const char *end = strchr(r, '-');
    size_t n = end ? (size_t)(end - r) : strlen(r);
    if (n == 1 && *r == '*') {
      if (first) {
        while (*l && *l != '-') {
          l++;
        }
        if (*l) {
          l++;
        }
      }
    } else {
      for (;;) {
        const char *le = strchr(l, '-');
        size_t ln = le ? (size_t)(le - l) : strlen(l);
        if (ln == n && !strncasecmp(l, r, n)) {
          l += ln;
          if (*l) {
            l++;
          }
          break;
        }
        if (first || !ln || ln == 1 || !le) {
          return 0;
        }
        l = le + 1;
      }
    }
    first = 0;
    if (!end) {
      return 1;
    }
    r = end + 1;
  }
  return !*language;
}

static int language_list(const char *argument, const char *language, int *matched) {
  const char *s = argument;
  int count = 0;
  *matched = 0;
  for (;;) {
    CssLexeme token;
    do {
      css_token_next(&s, &token);
    } while (token.kind == CSS_TOKEN_WHITESPACE);
    if (token.truncated ||
        (token.kind != CSS_TOKEN_IDENT && token.kind != CSS_TOKEN_STRING)) {
      return 0;
    }
    for (const char *p = token.text; *p; p++) {
      if (!isalnum((unsigned char)*p) && *p != '-' && *p != '*') {
        return 0;
      }
    }
    if (language && language_matches(language, token.text)) {
      *matched = 1;
    }
    count++;
    do {
      css_token_next(&s, &token);
    } while (token.kind == CSS_TOKEN_WHITESPACE);
    if (token.kind == CSS_TOKEN_EOF) {
      return count > 0;
    }
    if (token.kind != ',') {
      return 0;
    }
  }
}

int css_tree_pseudo_valid(const char *name, size_t length, const char *argument) {
  if (css_tree_flag(name, length)) {
    return argument == NULL;
  }
  if (!argument) {
    return 0;
  }
  for (size_t i = 0; i < 4; i++) {
    if (named(name, length, functional[i])) {
      int a, b;
      return css_nth_parse(argument, &a, &b);
    }
  }
  if (named(name, length, "lang")) {
    int ignored;
    return language_list(argument, NULL, &ignored);
  }
  if (named(name, length, "dir")) {
    const char *s = space(argument);
    return (!strncasecmp(s, "ltr", 3) || !strncasecmp(s, "rtl", 3)) && !*space(s + 3);
  }
  return 0;
}

static int one_direction(const char *value) {
  return value && (!strcasecmp(value, "ltr") || !strcasecmp(value, "rtl"));
}

int css_direction_auto(const CssNode *node) {
  const char *value = css_node_attribute(node, "dir");
  return (value && !strcasecmp(value, "auto")) ||
         (node->tag && !strcmp(node->tag, "bdi") && !one_direction(value));
}

int css_tree_pseudo_match(const CssNode *node, const char *name, size_t length,
                          const char *argument) {
  if (!css_tree_pseudo_valid(name, length, argument)) {
    return 0;
  }
  unsigned flag = css_tree_flag(name, length);
  if (flag) {
    return css_tree_flags(node, flag) != 0;
  }
  if (named(name, length, "nth-child")) {
    return nth(argument, node->child_index + 1);
  }
  if (named(name, length, "nth-last-child")) {
    return nth(argument, node->child_count - node->child_index);
  }
  if (named(name, length, "nth-of-type")) {
    return nth(argument, node->type_index + 1);
  }
  if (named(name, length, "nth-last-of-type")) {
    return nth(argument, node->type_count - node->type_index);
  }
  if (named(name, length, "lang")) {
    for (const CssNode *p = node; p; p = p->parent) {
      const char *language = css_node_attribute(p, "lang");
      if (!language) {
        language = css_node_attribute(p, "xml:lang");
      }
      if (language) {
        int matched;
        return language_list(argument, language, &matched) && matched;
      }
    }
    return 0;
  }
  if (named(name, length, "dir")) {
    const char *direction = "ltr";
    for (const CssNode *p = node; p; p = p->parent) {
      if (css_direction_auto(p)) {
        direction = p->text_rtl ? "rtl" : "ltr";
        break;
      }
      const char *value = css_node_attribute(p, "dir");
      if (one_direction(value)) {
        direction = value;
        break;
      }
    }
    return !strncasecmp(space(argument), direction, 3);
  }
  return 0;
}
