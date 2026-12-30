#include "internal.h"
#include "syntax.h"
#include "supports.h"
#include "tree_selectors.h"
#include <math.h>
#include <stdint.h>
#include <strings.h>

enum {
  SINGLE_SELECTOR = 1,
  FORGIVING = 2,
  RELATIVE = 4,
  IN_HAS = 8,
  COMPOUND_ONLY = 16
};

static int supported_selector(const char *, unsigned, int);
static int parse_selector(const char *s, Compound *c, int *count);
static int next_part(const char **cursor, char part[CSS_MAX_SELECTOR]);
static int match_at(const CssNode *node, const Compound *c, int i, const CssNode *scope,
                    int *spec);
static uint32_t name_hash(const char *text, size_t length, int fold);

static int has_class(const char *classes, const char *want, size_t length) {
  const char *s = classes;

  if (!s) {
    return 0;
  }
  while (*s) {
    const char *a;
    size_t n;
    while (isspace((unsigned char)*s)) {
      s++;
    }
    a = s;
    while (*s && !isspace((unsigned char)*s)) {
      s++;
    }
    n = (size_t)(s - a);
    if (length == n && !memcmp(a, want, n)) {
      return 1;
    }
  }
  return 0;
}

unsigned css_pseudo(const char *name, size_t length) {
  static const struct {
    const char *name;
    unsigned bit;
  } pseudos[] = {{"hover", CSS_HOVER},
                 {"active", CSS_ACTIVE},
                 {"focus", CSS_FOCUS},
                 {"focus-visible", CSS_FOCUS_VISIBLE},
                 {"disabled", CSS_DISABLED},
                 {"enabled", CSS_ENABLED},
                 {"checked", CSS_CHECKED},
                 {"focus-within", CSS_FOCUS_WITHIN},
                 {"indeterminate", CSS_INDETERMINATE},
                 {"-ziran-listed", CSS_LISTED},
                 {"-ziran-marked", CSS_MARKED}};

  for (size_t i = 0; i < sizeof pseudos / sizeof *pseudos; i++) {
    if (strlen(pseudos[i].name) == length &&
        !strncasecmp(name, pseudos[i].name, length)) {
      return pseudos[i].bit;
    }
  }
  return 0;
}

int css_functional_pseudo(const char *name, size_t length) {
  static const char *const names[] = {"first-child", "last-child", "only-child",
                                      "empty",       "nth-child",  "is",
                                      "not",         "has"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (strlen(names[i]) == length && !strncasecmp(name, names[i], length)) {
      return 1;
    }
  }
  return css_tree_pseudo_known(name, length);
}

static int delimiter(char c) {
  return !c || c == '.' || c == '#' || c == ':' || c == '(' || c == '[';
}

/* Attribute values stay opaque; punctuation and whitespace inside quotes are
 * never selector delimiters. Match the standard operators and ASCII i flag. */
static int match_attribute(const CssNode *node, const char **cursor) {
  const char *q = *cursor;
  char name[128], value[256];
  size_t n = 0;
  while (isspace((unsigned char)*q)) {
    q++;
  }
  while (isalnum((unsigned char)*q) || *q == '-' || *q == '_') {
    if (n + 1 >= sizeof name) {
      return 0;
    }
    name[n++] = *q++;
  }
  if (!n) {
    return 0;
  }
  name[n] = 0;
  const char *actual = css_node_attribute(node, name);
  while (isspace((unsigned char)*q)) {
    q++;
  }
  if (*q == ']') {
    *cursor = q + 1;
    return actual != NULL;
  }
  char op = *q++;
  if (op != '=' && (!(op == '~' || op == '|' || op == '^' || op == '$' || op == '*') ||
                    *q++ != '=')) {
    return 0;
  }
  while (isspace((unsigned char)*q)) {
    q++;
  }
  char quote = (*q == '\'' || *q == '"') ? *q++ : 0;
  n = 0;
  while (*q && (quote ? *q != quote : !isspace((unsigned char)*q) && *q != ']')) {
    if (*q == '\\' && q[1]) {
      q++;
    }
    if (n + 1 >= sizeof value) {
      return 0;
    }
    value[n++] = *q++;
  }
  if (quote && *q++ != quote) {
    return 0;
  }
  value[n] = 0;
  while (isspace((unsigned char)*q)) {
    q++;
  }
  int insensitive = !strcasecmp(name, "type");
  if (*q == 'i' || *q == 'I' || *q == 's' || *q == 'S') {
    insensitive = *q == 'i' || *q == 'I';
    q++;
    while (isspace((unsigned char)*q)) {
      q++;
    }
  }
  if (*q != ']') {
    return 0;
  }
  *cursor = q + 1;
  if (!actual) {
    return 0;
  }
  if (op == '~') {
    /* Selectors 4 includes only whole words separated by CSS whitespace. */
    const char *spaces = " \t\n\r\f";
    if (!n || strpbrk(value, spaces)) {
      return 0;
    }
    while (*actual) {
      actual += strspn(actual, spaces);
      size_t word = strcspn(actual, spaces);
      if (word == n &&
          !(insensitive ? strncasecmp(actual, value, n) : memcmp(actual, value, n))) {
        return 1;
      }
      actual += word;
    }
    return 0;
  }
  /* Empty strings are valid for exact and dash matches only. */
  if (!n && op != '=' && op != '|') {
    return 0;
  }
  if (op == '*') {
    if (!insensitive) {
      return strstr(actual, value) != NULL;
    }
    for (; *actual; actual++) {
      if (!strncasecmp(actual, value, n)) {
        return 1;
      }
    }
    return 0;
  }
  if (op == '$') {
    size_t length = strlen(actual);
    if (length < n) {
      return 0;
    }
    actual += length - n;
  }
  /* Each remaining operator has just one possible start position. */
  if (insensitive ? strncasecmp(actual, value, n) : strncmp(actual, value, n)) {
    return 0;
  }
  return op == '^' || !actual[n] || (op == '|' && actual[n] == '-');
}

/* Read one balanced argument of a functional pseudo-class. */
static const char *functional_argument(const char *cursor, char *out, size_t cap) {
  int depth = 0;
  char quote = 0;
  const char *start = cursor;
  while (*cursor) {
    if (*cursor == '\\' && cursor[1]) {
      cursor += 2;
      continue;
    }
    if (quote) {
      if (*cursor == quote) {
        quote = 0;
      }
    } else if (*cursor == '\'' || *cursor == '"') {
      quote = *cursor;
    } else if (*cursor == '(') {
      depth++;
    } else if (*cursor == ')') {
      if (!depth) {
        break;
      }
      depth--;
    }
    cursor++;
  }
  if (*cursor != ')' || quote) {
    return NULL;
  }
  size_t length = (size_t)(cursor - start);
  if (length >= cap) {
    return NULL;
  }
  memcpy(out, start, length);
  out[length] = 0;
  return cursor + 1;
}

/* Specificity of one selector list item: ids, then classes and pseudo-classes
 * and attributes, then types, the same order browsers compare. */
static int selector_specificity(const char *selector);

static int list_specificity(const char *arguments) {
  const char *cursor = arguments;
  char part[CSS_MAX_SELECTOR];
  int maximum = 0;
  while (*cursor && next_part(&cursor, part)) {
    if (!supported_selector(part, 0, 2)) {
      continue;
    }
    int value = selector_specificity(part);
    if (value > maximum) {
      maximum = value;
    }
  }
  return maximum;
}

static int selector_specificity(const char *selector) {
  Compound compounds[CSS_MAX_COMPOUND];
  int count = 0, score = 0;
  if (!parse_selector(selector, compounds, &count)) {
    return 0;
  }
  for (int i = 0; i < count; i++) {
    const char *q = compounds[i].text;
    if (*q == '*') {
      q++;
    } else if (!delimiter(*q)) {
      score++;
      while (!delimiter(*q)) {
        q++;
      }
    }
    while (*q) {
      int kind = *q++;
      if (kind == '[') {
        char quote = 0;
        while (*q && (quote || *q != ']')) {
          if (*q == '\\' && q[1]) {
            q += 2;
            continue;
          }
          if (quote) {
            if (*q == quote) {
              quote = 0;
            }
          } else if (*q == '\'' || *q == '"') {
            quote = *q;
          }
          q++;
        }
        if (*q) {
          q++;
        }
        score += 10;
        continue;
      }
      if (kind == ':' && *q == ':') {
        score++;
        break;
      }
      const char *name = q;
      while (!delimiter(*q)) {
        q++;
      }
      size_t length = (size_t)(q - name);
      if (!length) {
        return score;
      }
      if (*q == '(') {
        char args[CSS_MAX_SELECTOR];
        const char *after = functional_argument(q + 1, args, sizeof args);
        if (!after) {
          return 0;
        }
        q = after;
        if (kind == ':' && length == 5 && !strncmp(name, "where", length)) {
          continue;
        }
        if (kind == ':' && ((length == 2 && !strncmp(name, "is", length)) ||
                            (length == 3 && !strncmp(name, "not", length)))) {
          score += list_specificity(args);
          continue;
        }
      }
      score += kind == '#' ? 100 : 10;
    }
  }
  return score;
}

/* The parsed list between the parentheses of :is(), :where() and :not(). A page tries
 * the same few lists at almost every element, so each is parsed once. */
typedef struct Choice {
  struct Choice *next;
  int count;
  Compound compounds[];
} Choice;

typedef struct Choices {
  struct Choices *next;
  uint32_t hash;
  int supported;   /* the list as a whole, which :not() needs */
  int specificity; /* of its most specific selector, matched or not */
  Choice *first;   /* the selectors that are supported by themselves */
  char text[];
} Choices;

enum { CHOICE_BUCKETS = 128, CHOICES_KEPT = 1024 };

static Choices *choice_lists[CHOICE_BUCKETS];
static int choices_kept, choices_used;

static void *choice_memory(size_t size) {
  void *memory = calloc(1, size);
  if (!memory) {
    fputs("css: cannot allocate a selector list\n", stderr);
    exit(1);
  }
  return memory;
}

static void choices_free(Choices *list) {
  while (list->first) {
    Choice *next = list->first->next;
    free(list->first);
    list->first = next;
  }
  free(list);
}

static const Choices *choices_of(const char *text) {
  size_t length = strlen(text);
  uint32_t hash = name_hash(text, length, 0);
  Choices **bucket = &choice_lists[hash % CHOICE_BUCKETS];
  for (Choices *list = *bucket; list; list = list->next) {
    if (list->hash == hash && !strcmp(list->text, text)) {
      return list;
    }
  }
  Choices *list = choice_memory(sizeof *list + length + 1);
  memcpy(list->text, text, length + 1);
  list->hash = hash;
  list->supported = supported_selector(text, 0, 2);
  Choice **last = &list->first;
  const char *cursor = text;
  char part[CSS_MAX_SELECTOR];
  while (*cursor && next_part(&cursor, part)) {
    Compound compounds[CSS_MAX_COMPOUND];
    int count = 0;
    if (!supported_selector(part, 0, 2) || !parse_selector(part, compounds, &count)) {
      continue;
    }
    int value = selector_specificity(part);
    if (value > list->specificity) {
      list->specificity = value;
    }
    size_t bytes = (size_t)count * sizeof *compounds;
    Choice *choice = choice_memory(sizeof *choice + bytes);
    choice->count = count;
    memcpy(choice->compounds, compounds, bytes);
    *last = choice;
    last = &choice->next;
  }
  list->next = *bucket;
  *bucket = list;
  choices_kept++;
  return list;
}

/* Scripts can ask for any number of selectors. Lists go only when no match uses one. */
static void choices_done(void) {
  if (--choices_used || choices_kept <= CHOICES_KEPT) {
    return;
  }
  for (int i = 0; i < CHOICE_BUCKETS; i++) {
    while (choice_lists[i]) {
      Choices *next = choice_lists[i]->next;
      choices_free(choice_lists[i]);
      choice_lists[i] = next;
    }
  }
  choices_kept = 0;
}

/* :is() and :where() share list matching; :not() negates it. The node keeps
 * its pseudo-element request out of the argument match. */
static int match_choices(const Choices *list, const CssNode *node,
                         const CssNode *scope) {
  CssNode origin = *node;
  origin.pseudo_element = NULL;
  const CssNode *subject = node->pseudo_element ? &origin : node;
  for (const Choice *choice = list->first; choice; choice = choice->next) {
    if (match_at(subject, choice->compounds, choice->count - 1,
                 scope == node ? subject : scope, NULL)) {
      return 1;
    }
  }
  return 0;
}

/* Tries the list at NODE and tells its specificity, or returns -1 when it is not valid
 * as a whole. */
static int match_list_argument(const char *args, const CssNode *node,
                               const CssNode *scope, int *specificity) {
  choices_used++;
  const Choices *list = choices_of(args);
  int matched = match_choices(list, node, scope);
  *specificity = list->specificity;
  int result = list->supported ? matched : matched ? 1 : -1;
  choices_done();
  return result;
}

/* Evaluate the relative selector with the subject as its :scope. Look beyond
 * a following sibling for chains such as :has(+ section > .selected). */
static int relative_match(const CssNode *node, const char *args) {
  if (!supported_selector(args, 0, RELATIVE | IN_HAS)) {
    return 0;
  }
  char part[CSS_MAX_SELECTOR], selector[CSS_MAX_SELECTOR + 8];
  while (*args && next_part(&args, part)) {
    const char *start = trim(part);
    int sibling = *start == '+' || *start == '~';
    const CssNode *first = sibling ? node->next_sibling : node->first_child;
    if (!first) {
      continue;
    }
    const CssNode *boundary = first->parent;
    const CssNode *anchor = sibling ? first->previous_sibling : boundary;
    /* The relative list has already been split. Parse this arm only once,
     * including the scope prefix in the usual selector length limit. */
    int length = snprintf(selector, sizeof selector, ":scope %s", start);
    Compound compounds[CSS_MAX_COMPOUND];
    int count;
    if (length < 0 || length >= CSS_MAX_SELECTOR ||
        !parse_selector(selector, compounds, &count)) {
      continue;
    }
    /* For .class subjects most descendants fail the first token. Check it
     * before parsing the rest of the compound or walking to :scope. */
    const char *subject = compounds[count - 1].text;
    size_t required = 0;
    if (*subject == '.') {
      while (!delimiter(subject[1 + required])) {
        required++;
      }
    }
    for (const CssNode *item = first; item;) {
      if ((!required || has_class(item->classes, subject + 1, required)) &&
          match_at(item, compounds, count - 1, anchor, NULL)) {
        return 1;
      }
      if (item->first_child) {
        item = item->first_child;
        continue;
      }
      while (item && item != boundary && !item->next_sibling) {
        item = item->parent;
      }
      item = !item || item == boundary ? NULL : item->next_sibling;
    }
  }
  return 0;
}

/* A node's style depends on :has() only through the results of the loaded
 * conditions at elements that selectors can test: itself, its ancestors and
 * their previous siblings. Style keys record those results. */
typedef struct {
  char *args;
  CssFilter anchor;
  uint16_t required_name;
} Relation;

static Relation *relations;
static int nrelations, relation_capacity;

/* Within a tree pass each condition is evaluated once per element. Matching
 * and style keys read the same result. */
typedef struct {
  const CssNode *node;
  uint64_t pass;
  int relation, matched;
} RelationResult;

static RelationResult relation_results[2048];
static uint64_t relation_pass;
static int relation_memo;
static const CssNames *relation_names;
static int has_name(const CssNames *names, uint16_t name);

/* Scoped to one tree pass. A missing bit proves absence. A collision or a
 * complex relative list always gets the ordinary selector walk. */
void css_relation_names(const CssNames *names) {
  relation_names = names;
}

void css_relation_pass(int active) {
  relation_names = NULL;
  relation_pass++;
  relation_memo = active;
}

static int find_relation(const char *args) {
  for (int i = 0; i < nrelations; i++) {
    if (!strcmp(relations[i].args, args)) {
      return i;
    }
  }
  return -1;
}

static int relation_value(const CssNode *node, int relation) {
  const Relation *condition = &relations[relation];
  if (relation_names && condition->required_name &&
      !has_name(relation_names, condition->required_name)) {
    return 0;
  }
  const char *args = condition->args;
  if (!relation_memo || node->pseudo_element) {
    return relative_match(node, args);
  }
  uintptr_t address = (uintptr_t)node;
  RelationResult *saved =
      &relation_results[((address >> 3) ^ (address >> 11) ^ (uintptr_t)relation * 31) %
                        (sizeof relation_results / sizeof *relation_results)];
  if (saved->node != node || saved->pass != relation_pass ||
      saved->relation != relation) {
    int matched = relative_match(node, args);
    *saved = (RelationResult){node, relation_pass, relation, matched};
  }
  return saved->matched;
}

int css_relation_words(void) {
  return (nrelations + 63) / 64;
}

uint64_t css_relation_word(const CssNode *node, int word) {
  CssNodeFilter filter;
  css_filter_node(node, &filter);
  filter.pseudo = 0;
  uint64_t result = 0;
  for (int i = word * 64; i < nrelations && i < (word + 1) * 64; i++) {
    if (css_filter_allows(&relations[i].anchor, &filter) && relation_value(node, i)) {
      result |= UINT64_C(1) << (i % 64);
    }
  }
  return result;
}

static int match_compound(const CssNode *node, const Compound *c, const CssNode *scope,
                          int *spec) {
  const char *q = c->text;
  int score = 0, pseudo = 0;
  if (*q == '*') {
    q++;
  } else if (!delimiter(*q)) {
    const char *start = q;
    while (!delimiter(*q)) {
      q++;
    }
    size_t n = (size_t)(q - start);
    if (!node->tag || strlen(node->tag) != n || strncasecmp(node->tag, start, n)) {
      return 0;
    }
    score++;
  }
  while (*q) {
    if (q[0] == ':' && q[1] == ':') {
      q += 2;
      const char *name =
          !strcasecmp(q, "-webkit-input-placeholder") ? "placeholder" : q;
      if (!node->pseudo_element || strcasecmp(name, node->pseudo_element)) {
        return 0;
      }
      pseudo = 1;
      score++;
      q += strlen(q);
      continue;
    }
    if (*q == '[') {
      q++;
      if (!match_attribute(node, &q)) {
        return 0;
      }
      score += 10;
      continue;
    }
    char type = *q++;
    const char *start = q;
    while (!delimiter(*q)) {
      q++;
    }
    size_t n = (size_t)(q - start);
    if (!n) {
      return 0;
    }
    if (type == ':' && n == 5 && !strncmp(start, "where", 5) && *q == '(') {
      char choices[CSS_MAX_SELECTOR];
      const char *after = functional_argument(q + 1, choices, sizeof choices);
      if (!after) {
        return 0;
      }
      q = after;
      int ignored_spec = 0;
      if (match_list_argument(choices, node, scope, &ignored_spec) <= 0) {
        return 0;
      }
      continue; /* :where() always has zero specificity. */
    }
    if (type == ':') {
      if (n == 4 && !strncmp(start, "root", 4)) {
        if (node->parent) {
          return 0;
        }
      } else if (n == 5 && !strncmp(start, "scope", 5)) {
        if (node != scope) {
          return 0;
        }
      } else if (css_tree_pseudo_known(start, n)) {
        char args[CSS_MAX_SELECTOR];
        const char *argument = NULL;
        if (*q == '(') {
          const char *after = functional_argument(q + 1, args, sizeof args);
          if (!after) {
            return 0;
          }
          q = after;
          argument = args;
        }
        if (!css_tree_pseudo_match(node, start, n, argument)) {
          return 0;
        }
      } else if (n == 3 && !strncasecmp(start, "has", 3) && *q == '(') {
        char args[CSS_MAX_SELECTOR];
        q = functional_argument(q + 1, args, sizeof args);
        if (!q) {
          return 0;
        }
        int relation = find_relation(args);
        if (!(relation < 0 ? relative_match(node, args)
                           : relation_value(node, relation))) {
          return 0;
        }
        score += list_specificity(args);
        continue;
      } else if ((n == 2 && !strncmp(start, "is", 2)) && *q == '(') {
        char args[CSS_MAX_SELECTOR];
        const char *after = functional_argument(q + 1, args, sizeof args);
        if (!after) {
          return 0;
        }
        q = after;
        int arg_spec = 0;
        if (match_list_argument(args, node, scope, &arg_spec) <= 0) {
          return 0;
        }
        score += arg_spec;
        continue;
      } else if ((n == 3 && !strncmp(start, "not", 3)) && *q == '(') {
        char args[CSS_MAX_SELECTOR];
        const char *after = functional_argument(q + 1, args, sizeof args);
        if (!after) {
          return 0;
        }
        q = after;
        /* Specificity counts the most specific argument, matched or not. */
        int arg_spec = 0;
        if (match_list_argument(args, node, scope, &arg_spec)) {
          return 0;
        }
        score += arg_spec;
        continue;
      } else {
        unsigned bit = css_pseudo(start, n);
        if (!bit || !(node->state & bit)) {
          return 0;
        }
      }
      score += 10;
    } else if (type == '.') {
      if (n >= 96 || !has_class(node->classes, start, n)) {
        return 0;
      }
      score += 10;
    } else if (type == '#') {
      if (!node->id || strlen(node->id) != n || strncmp(node->id, start, n)) {
        return 0;
      }
      score += 100;
    } else {
      return 0;
    }
  }
  if (!!node->pseudo_element != pseudo) {
    return 0;
  }
  if (spec) {
    *spec = score;
  }
  return 1;
}

static int parse_selector(const char *s, Compound *c, int *count) {
  int nc = 0;
  int child = 0;

  while (*s) {
    const char *a;
    size_t n;
    while (isspace((unsigned char)*s)) {
      s++;
    }
    if (!*s) {
      break;
    }
    a = s;
    int depth = 0, brackets = 0;
    char quote = 0;
    while (*s) {
      if (*s == '\\' && s[1]) {
        s += 2;
        continue;
      }
      if (quote) {
        if (*s == quote) {
          quote = 0;
        }
        s++;
        continue;
      }
      if (*s == '\'' || *s == '"') {
        quote = *s++;
        continue;
      }
      if (!depth && !brackets &&
          (isspace((unsigned char)*s) || *s == '>' || *s == '+' || *s == '~' ||
           (s[0] == '|' && s[1] == '|'))) {
        break;
      }
      if (*s == '(') {
        depth++;
      } else if (*s == ')') {
        depth--;
      }
      if (*s == '[') {
        brackets++;
      } else if (*s == ']') {
        brackets--;
      }
      if (depth < 0 || brackets < 0) {
        return 0;
      }
      s++;
    }
    if (depth || brackets || quote) {
      return 0;
    }
    n = (size_t)(s - a);
    if (!n) {
      return 0;
    }
    if (nc >= CSS_MAX_COMPOUND) {
      return 0;
    }
    if (n >= sizeof c[nc].text) {
      return 0;
    }
    memcpy(c[nc].text, a, n);
    c[nc].text[n] = 0;
    c[nc].child = nc ? child : 0;
    child = 0;
    nc++;
    while (isspace((unsigned char)*s)) {
      s++;
    }
    if (*s == '|' && s[1] == '|') {
      child = 4;
      s += 2;
    } else if (*s == '>' || *s == '+' || *s == '~') {
      child = *s == '>' ? 1 : *s == '+' ? 2 : 3;
      s++;
    }
  }
  *count = nc;
  return nc > 0 && !child;
}

static int supported_selector(const char *, unsigned, int);

static const char *supported_argument(const char *s, char *out, size_t capacity) {
  const char *begin = s;
  unsigned depth = 1;
  CssLexeme token;
  while (depth) {
    css_token_next(&s, &token);
    if (!token.kind || token.truncated || token.kind == CSS_TOKEN_BAD_STRING ||
        token.kind == CSS_TOKEN_BAD_URL) {
      return NULL;
    }
    if (token.kind == '(' || token.kind == CSS_TOKEN_FUNCTION) {
      if (++depth > 32) {
        return NULL;
      }
    } else if (token.kind == ')') {
      depth--;
    }
  }
  size_t length = (size_t)(token.start - begin);
  if (length >= capacity) {
    return NULL;
  }
  memcpy(out, begin, length);
  out[length] = 0;
  return s;
}

static int supported_ident(const char **cursor) {
  char name[512];
  return css_ident_read(cursor, name, sizeof name);
}

static int supported_attribute(const char **cursor) {
  const char *s = *cursor;
  CssLexeme token;
  do {
    css_token_next(&s, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind == CSS_TOKEN_DELIM && !strcmp(token.text, "*")) {
    css_token_next(&s, &token);
    if (token.kind != CSS_TOKEN_DELIM || strcmp(token.text, "|")) {
      return 0;
    }
  }
  if (token.kind == CSS_TOKEN_DELIM && !strcmp(token.text, "|")) {
    css_token_next(&s, &token);
  }
  if (token.kind != CSS_TOKEN_IDENT || token.truncated) {
    return 0;
  }
  do {
    css_token_next(&s, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind == ']') {
    *cursor = s;
    return 1;
  }
  if (token.kind != CSS_TOKEN_DELIM || !strchr("=~|^$*", token.text[0]) ||
      token.text[1]) {
    return 0;
  }
  if (token.text[0] != '=') {
    css_token_next(&s, &token);
    if (token.kind != CSS_TOKEN_DELIM || strcmp(token.text, "=")) {
      return 0;
    }
  }
  do {
    css_token_next(&s, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if ((token.kind != CSS_TOKEN_IDENT && token.kind != CSS_TOKEN_STRING) ||
      token.truncated) {
    return 0;
  }
  do {
    css_token_next(&s, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind == CSS_TOKEN_IDENT &&
      (!strcasecmp(token.text, "i") || !strcasecmp(token.text, "s"))) {
    do {
      css_token_next(&s, &token);
    } while (token.kind == CSS_TOKEN_WHITESPACE);
  }
  if (token.kind != ']') {
    return 0;
  }
  *cursor = s;
  return 1;
}

static int transition_selector(const char *s) {
  int name = 0;
  if (*s == '*') {
    s++;
    name = 1;
  } else if (*s != '.') {
    name = supported_ident(&s);
  }
  while (*s == '.') {
    s++;
    if (!supported_ident(&s)) {
      return 0;
    }
    name = 1;
  }
  return name && !*s;
}

static int pseudo_element(const char *name, const char *args, unsigned depth,
                          int flags) {
  if (!(flags & SINGLE_SELECTOR)) {
    return 0;
  }
  if (!args) {
    return css_value_matches(
        name,
        "after|before|first-letter|first-line|backdrop|marker|column|selection|"
        "placeholder|-webkit-input-placeholder|"
        "spelling-error|grammar-error|target-text|search-text|view-transition|cue|cue-"
        "region|"
        "details-content|file-selector-button|picker-icon|checkmark|clear-icon|color-"
        "swatch|"
        "field-component|field-content|field-separator|reveal-icon|interest-button|"
        "scroll-marker|scroll-marker-group|slider-fill|slider-thumb|slider-track|step-"
        "control|step-down|step-up");
  }
  if (!strcasecmp(name, "cue") || !strcasecmp(name, "cue-region") ||
      !strcasecmp(name, "slotted")) {
    return supported_selector(args, depth + 1, COMPOUND_ONLY);
  }
  if (!strcasecmp(name, "highlight")) {
    return !strcmp(args, "*") || css_value_matches(args, "<custom-ident>");
  }
  if (!strcasecmp(name, "part")) {
    return css_value_matches(args, "<ident>+");
  }
  if (!strcasecmp(name, "picker")) {
    return css_value_matches(args, "select");
  }
  if (!strcasecmp(name, "nth-fragment")) {
    return css_value_matches(args, "<anb>");
  }
  if (!strcasecmp(name, "scroll-button")) {
    return css_value_matches(
        args,
        "up|down|left|right|block-start|block-end|inline-start|inline-end|next|prev");
  }
  return css_value_matches(
             name, "view-transition-group|view-transition-group-children|view-"
                   "transition-image-pair|view-transition-new|view-transition-old") &&
         transition_selector(args);
}

static int simple_state(const char *name) {
  return css_value_matches(name, "root|scope|any-link|link|visited|local-link|target|"
                                 "target-before|target-after|target-current|"
                                 "blank|default|defined|autofill|read-only|read-write|"
                                 "in-range|out-of-range|optional|required|"
                                 "valid|invalid|user-valid|user-invalid|unchecked|"
                                 "placeholder-shown|high-value|low-value|optimal-value|"
                                 "modal|fullscreen|open|popover-open|picture-in-"
                                 "picture|xr-overlay|active-view-transition|"
                                 "host|has-slotted|heading|first-of-page|last-of-page|"
                                 "start-of-page|current|past|future|"
                                 "playing|paused|seeking|buffering|stalled|muted|"
                                 "volume-locked|animated-image|navigation-source|"
                                 "interest-source|interest-target|overscroll-closed|"
                                 "overscroll-open|snapped|snapped-block|"
                                 "snapped-inline|snapped-x|snapped-y");
}

static int supported_compound(const char *text, unsigned depth, int flags) {
  const char *s = text;
  int parts = 0;
  if (*s == '*' && s[1] == '|') {
    s += 2;
  } else if (*s == '|') {
    s++;
  }
  if (*s == '*') {
    s++;
    parts++;
  } else if (s != text || (*s != '#' && *s != '.' && *s != ':' && *s != '[')) {
    if (!supported_ident(&s)) {
      return 0;
    }
    parts++;
  }
  while (*s) {
    int kind = *s++;
    parts++;
    if (kind == '[') {
      if (!supported_attribute(&s)) {
        return 0;
      }
      continue;
    }
    if (kind == '#' || kind == '.') {
      if (!supported_ident(&s)) {
        return 0;
      }
      continue;
    }
    if (kind != ':') {
      return 0;
    }
    int element = *s == ':';
    s += element;
    char name[128], arguments[CSS_MAX_SELECTOR];
    if (!css_ident_read(&s, name, sizeof name)) {
      return 0;
    }
    size_t n = strlen(name);
    char *args = NULL;
    if (*s == '(') {
      s = supported_argument(s + 1, arguments, sizeof arguments);
      if (!s) {
        return 0;
      }
      args = trim(arguments);
      if (!*args) {
        return 0;
      }
    }
    if (element || !strcasecmp(name, "before") || !strcasecmp(name, "after") ||
        !strcasecmp(name, "first-line") || !strcasecmp(name, "first-letter")) {
      return !*s && pseudo_element(name, args, depth, flags);
    }
    if (!args) {
      if (!css_pseudo(name, n) && !css_tree_pseudo_valid(name, n, NULL) &&
          !simple_state(name)) {
        return 0;
      }
      continue;
    }
    int nested = flags & (FORGIVING | IN_HAS);
    if (!strcasecmp(name, "is") || !strcasecmp(name, "where") ||
        !strcasecmp(name, "matches") || !strcasecmp(name, "not")) {
      if (!(flags & FORGIVING && strcasecmp(name, "not")) &&
          !supported_selector(args, depth + 1, nested)) {
        return 0;
      }
    } else if (!strcasecmp(name, "has")) {
      if ((flags & IN_HAS) || !supported_selector(args, depth + 1, RELATIVE | IN_HAS)) {
        return 0;
      }
    } else if (!strcasecmp(name, "host") || !strcasecmp(name, "host-context") ||
               !strcasecmp(name, "current")) {
      if (!supported_selector(args, depth + 1, nested | COMPOUND_ONLY)) {
        return 0;
      }
    } else if (!strcasecmp(name, "link-to")) {
      if (!css_value_matches(args, "<navigation-location>")) {
        return 0;
      }
    } else if (!strcasecmp(name, "heading")) {
      if (!css_value_matches(args, "<positive>#")) {
        return 0;
      }
    } else if (!strcasecmp(name, "active-view-transition-type") ||
               !strcasecmp(name, "state")) {
      if (!css_value_matches(args, !strcasecmp(name, "state") ? "<ident>"
                                                              : "<custom-ident>#")) {
        return 0;
      }
    } else if (!strcasecmp(name, "nth-col") || !strcasecmp(name, "nth-last-col") ||
               !strcasecmp(name, "nth-of-page")) {
      int a, b;
      if (!css_nth_parse(args, &a, &b)) {
        return 0;
      }
    } else if (!css_tree_pseudo_valid(name, n, args)) {
      return 0;
    }
  }
  return parts > 0;
}

static int supported_selector(const char *text, unsigned depth, int pseudo) {
  if (depth >= 32 || !*text || strlen(text) >= CSS_MAX_SELECTOR || strchr(text, '\\')) {
    return 0;
  }
  const char *cursor = text;
  char part[CSS_MAX_SELECTOR];
  int count = 0;
  while (*cursor) {
    if (!next_part(&cursor, part)) {
      return 0;
    }
    char *trimmed = trim(part);
    if ((pseudo & RELATIVE) && *trimmed && strchr(">+~", *trimmed)) {
      trimmed = trim(trimmed + 1);
    }
    if (trimmed != part) {
      memmove(part, trimmed, strlen(trimmed) + 1);
    }
    Compound compounds[CSS_MAX_COMPOUND];
    int n;
    size_t length = strlen(part);
    if (!length || strchr(">+~", part[0]) || strchr(">+~", part[length - 1]) ||
        !parse_selector(part, compounds, &n) || ((pseudo & COMPOUND_ONLY) && n != 1)) {
      return 0;
    }
    for (int i = 0; i < n; i++) {
      if (!supported_compound(compounds[i].text, depth,
                              i + 1 == n ? pseudo : pseudo & ~SINGLE_SELECTOR)) {
        return 0;
      }
    }
    /* The native combinator parser supports descendants and children. Reject
     * repeated child combinators that its tolerant splitter would collapse. */
    int nesting = 0, child = 0;
    char quote = 0;
    for (const char *s = part; *s; s++) {
      if (quote) {
        if (*s == quote) {
          quote = 0;
        }
      } else if (*s == '\'' || *s == '"') {
        quote = *s;
      } else if (*s == '(' || *s == '[') {
        nesting++;
      } else if (*s == ')' || *s == ']') {
        nesting--;
      } else if (!nesting && !isspace((unsigned char)*s)) {
        if (strchr(">+~", *s) && child) {
          return 0;
        }
        child = strchr(">+~", *s) != NULL;
      }
    }
    count++;
    if ((pseudo & (SINGLE_SELECTOR | COMPOUND_ONLY)) && count > 1) {
      return 0; /* selector() takes one complex selector, not a selector list. */
    }
  }
  size_t length = strlen(text);
  while (length && isspace((unsigned char)text[length - 1])) {
    length--;
  }
  return count && length && text[length - 1] != ',';
}

int css_selector_supported(const char *text) {
  return text && supported_selector(text, 0, 1);
}

static int match_at(const CssNode *node, const Compound *c, int i, const CssNode *scope,
                    int *spec) {
  int own = 0;

  if (!match_compound(node, &c[i], scope, &own)) {
    return 0;
  }
  if (i && c[i].child == 4) {
    return 0; /* Column matching requires table layout. */
  }
  if (i == 0) {
    if (spec) {
      *spec += own;
    }
    return 1;
  }
  if (c[i].child == 2 || c[i].child == 3) {
    for (const CssNode *p = node->previous_sibling; p; p = p->previous_sibling) {
      int trial = spec ? *spec : 0;
      if (match_at(p, c, i - 1, scope, &trial)) {
        if (spec) {
          *spec = trial + own;
        }
        return 1;
      }
      if (c[i].child == 2) {
        break;
      }
    }
    return 0;
  }
  if (c[i].child == 1) {
    if (node->parent && match_at(node->parent, c, i - 1, scope, spec)) {
      if (spec) {
        *spec += own;
      }
      return 1;
    }
    return 0;
  }
  for (const CssNode *p = node->parent; p; p = p->parent) {
    int trial = spec ? *spec : 0;
    if (match_at(p, c, i - 1, scope, &trial)) {
      if (spec) {
        *spec = trial + own;
      }
      return 1;
    }
  }
  return 0;
}

static int next_part(const char **cursor, char part[CSS_MAX_SELECTOR]) {
  const char *selector = *cursor, *start = selector;
  int depth = 0, brackets = 0;
  char quote = 0;
  while (*selector && (*selector != ',' || depth || brackets || quote)) {
    if (*selector == '\\' && selector[1]) {
      selector += 2;
      continue;
    }
    if (quote) {
      if (*selector == quote) {
        quote = 0;
      }
      selector++;
      continue;
    }
    if (*selector == '\'' || *selector == '"') {
      quote = *selector++;
      continue;
    }
    if (*selector == '(') {
      depth++;
    } else if (*selector == ')') {
      depth--;
    }
    if (*selector == '[') {
      brackets++;
    } else if (*selector == ']') {
      brackets--;
    }
    selector++;
  }
  size_t length = (size_t)(selector - start);
  if (*selector == ',') {
    selector++;
  }
  *cursor = selector;
  if (length >= CSS_MAX_SELECTOR) {
    return 0;
  }
  memcpy(part, start, length);
  part[length] = 0;
  return 1;
}

int css_match_scoped(const char *selector, const CssNode *node, const CssNode *scope,
                     int *best_spec) {
  int matched = 0, best = 0;
  while (*selector) {
    char part[CSS_MAX_SELECTOR];
    if (!next_part(&selector, part)) {
      return 0;
    }
    Compound c[CSS_MAX_COMPOUND];
    int nc = 0, spec = 0;
    if (parse_selector(trim(part), c, &nc) && match_at(node, c, nc - 1, scope, &spec)) {
      matched = 1;
      if (spec > best) {
        best = spec;
      }
    }
  }
  if (matched && best_spec) {
    *best_spec = best;
  }
  return matched;
}

int css_match(const char *selector, const CssNode *node, int *best_spec) {
  return css_match_scoped(selector, node, NULL, best_spec);
}

static unsigned compound_states(const char *text) {
  unsigned states = 0;
  for (const char *q = text; *q; q++) {
    if (q[0] != ':' || q[1] == ':') {
      if (q[0] == ':') {
        q++;
      }
      continue;
    }
    const char *name = q + 1, *end = name;
    while (isalnum((unsigned char)*end) || *end == '-') {
      end++;
    }
    states |= css_pseudo(name, (size_t)(end - name));
    q = end - 1;
  }
  return states;
}

/* A state outside a selector-list argument belongs to the element itself.
 * Only an argument with a combinator can observe a different element, e.g.
 * :is(.menu:hover .item), as opposed to .item:not([disabled]):hover. */
static unsigned nested_states(const char *text) {
  unsigned states = 0;
  for (const char *q = text; (q = strchr(q, ':')); q++) {
    if (strncmp(q, ":where(", 7) && strncmp(q, ":is(", 4) && strncmp(q, ":not(", 5)) {
      continue;
    }
    char args[CSS_MAX_SELECTOR];
    const char *end = functional_argument(strchr(q, '(') + 1, args, sizeof args);
    if (!end) {
      return compound_states(text);
    }
    if (strpbrk(args, " \t\r\n\f>+~") || strstr(args, "||")) {
      states |= compound_states(args);
    }
    q = end - 1;
  }
  return states;
}

unsigned css_observed_states(const char *selector, int custom_properties) {
  unsigned states = 0;
  while (*selector) {
    char text[CSS_MAX_SELECTOR];
    Compound c[CSS_MAX_COMPOUND];
    int nc = 0;
    if (!next_part(&selector, text)) {
      return ~0u;
    }
    if (!parse_selector(trim(text), c, &nc)) {
      continue;
    }
    for (int i = 0; i < nc; i++) {
      states |= i < nc - 1 || custom_properties ? compound_states(c[i].text)
                                                : nested_states(c[i].text);
    }
  }
  return states;
}

static uint32_t name_hash(const char *text, size_t length, int fold) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)text[i];
    hash = (hash ^ (fold ? (unsigned char)tolower(c) : c)) * 16777619u;
  }
  return hash;
}

static uint64_t class_bits(const char *name, size_t length) {
  /* A false positive on a structural selector can restyle an entire subtree.
   * Check both ends of the hash before asking the selector matcher. */
  uint32_t hash = name_hash(name, length, 0);
  return (UINT64_C(1) << (hash % 64)) | (UINT64_C(1) << (hash >> 26));
}

static const char *skip_attribute(const char *q) {
  char quote = 0;
  for (q++; *q && (quote || *q != ']'); q++) {
    if (*q == '\\' && q[1]) {
      q++;
    } else if (quote) {
      quote = *q == quote ? 0 : quote;
    } else if (*q == '\'' || *q == '"') {
      quote = *q;
    }
  }
  return *q ? q + 1 : NULL;
}

/* Collect what an element needs at least. Every part of a compound applies,
 * so parts this filter cannot judge are left to the selector matcher. */
static void filter_compound(const char *q, CssFilterPart *part) {
  memset(part, 0, sizeof *part);
  part->pseudo = -1;
  int pseudo = 0;
  if (*q == '*') {
    q++;
  } else if (!delimiter(*q)) {
    const char *start = q;
    while (!delimiter(*q)) {
      if ((unsigned char)*q >= 0x80) {
        return;
      }
      q++;
    }
    part->has_tag = 1;
    part->tag = name_hash(start, (size_t)(q - start), 1);
  }
  while (*q) {
    if (q[0] == ':' && q[1] == ':') {
      pseudo = 1;
      q += strlen(q);
      continue;
    }
    if (*q == '[') {
      q = skip_attribute(q);
      if (!q) {
        return;
      }
      continue;
    }
    char type = *q++;
    const char *start = q;
    while (!delimiter(*q)) {
      q++;
    }
    size_t n = (size_t)(q - start);
    if (!n || (type != '.' && type != '#' && type != ':')) {
      return;
    }
    if (*q == '(') {
      char choice[CSS_MAX_SELECTOR];
      q = type == ':' ? functional_argument(q + 1, choice, sizeof choice) : NULL;
      if (!q) {
        return;
      }
      /* :where(.menu) needs the class as much as .menu does. */
      if (((n == 5 && !strncmp(start, "where", n)) ||
           (n == 2 && !strncmp(start, "is", n))) &&
          !strpbrk(choice, " \t\r\n\f>+~,|\\")) {
        CssFilterPart inner;
        filter_compound(choice, &inner);
        part->classes |= inner.classes;
        if (inner.has_tag && !part->has_tag) {
          part->has_tag = 1;
          part->tag = inner.tag;
        }
        if (inner.has_id && !part->has_id) {
          part->has_id = 1;
          part->id = inner.id;
        }
      }
      continue;
    }
    if (type == '.') {
      if (n >= 96) {
        return;
      }
      part->classes |= class_bits(start, n);
    } else if (type == '#') {
      part->has_id = 1;
      part->id = name_hash(start, n, 0);
    }
  }
  part->pseudo = (signed char)pseudo;
}

enum { ANCESTOR_NAMES = 4 };

struct CssSelector {
  CssSelector *next;
  CssFilterPart target;
  /* Names that some ancestor must have; zero ends the list. */
  uint16_t ancestors[ANCESTOR_NAMES];
  /* Whether siblings or children decide, and if only one :has() does, a name
   * that this condition cannot hold without; zero when there is none. */
  unsigned char structural;
  uint16_t looks_for;
  int count;
  Compound compounds[];
};

static uint16_t ancestor_name(char type, const char *name, size_t length) {
  uint32_t hash = name_hash(name, length, type == ' ') * 31 + (unsigned char)type;
  return (uint16_t)(1 + (hash ^ hash >> 9 ^ hash >> 18) % CSS_NAME_BITS);
}

static void ancestor_add(CssNames *out, char type, const char *name, size_t length) {
  unsigned bit = ancestor_name(type, name, length) - 1u;
  out->bits[bit / 64] |= UINT64_C(1) << (bit % 64);
}

void css_names_add(const CssNode *node, CssNames *out) {
  if (node->tag) {
    ancestor_add(out, ' ', node->tag, strlen(node->tag));
  }
  if (node->id) {
    ancestor_add(out, '#', node->id, strlen(node->id));
  }
  for (const char *s = node->classes; s && *s;) {
    while (isspace((unsigned char)*s)) {
      s++;
    }
    const char *start = s;
    while (*s && !isspace((unsigned char)*s)) {
      s++;
    }
    if (s > start) {
      ancestor_add(out, '.', start, (size_t)(s - start));
    }
  }
}

static int has_name(const CssNames *names, uint16_t name) {
  return names->bits[(name - 1u) / 64] >> ((name - 1u) % 64) & 1;
}

/* The names a compound needs on its element. Functional parts may choose among
 * several, so only a :where() or :is() with one plain choice counts. */
static int compound_names(const char *q, uint16_t *names, int count) {
  if (*q == '*') {
    q++;
  } else if (!delimiter(*q)) {
    const char *start = q;
    while (!delimiter(*q)) {
      q++;
    }
    if (count < ANCESTOR_NAMES) {
      names[count++] = ancestor_name(' ', start, (size_t)(q - start));
    }
  }
  while (q && *q && count < ANCESTOR_NAMES) {
    if (*q == '[') {
      q = skip_attribute(q);
      continue;
    }
    if (q[0] == ':' && q[1] == ':') {
      break;
    }
    char type = *q++;
    const char *start = q;
    while (!delimiter(*q)) {
      q++;
    }
    size_t n = (size_t)(q - start);
    if (*q == '(') {
      char choice[CSS_MAX_SELECTOR];
      q = functional_argument(q + 1, choice, sizeof choice);
      if (((n == 5 && !strncmp(start, "where", n)) ||
           (n == 2 && !strncmp(start, "is", n))) &&
          !strpbrk(choice, " \t\r\n\f>+~,|\\")) {
        count = compound_names(choice, names, count);
      }
    } else if (n && (type == '.' || type == '#')) {
      names[count++] = ancestor_name(type, start, n);
    }
  }
  return count;
}

static void require_ancestors(CssSelector *selector) {
  int count = 0;
  for (int i = selector->count - 2; i >= 0 && count < ANCESTOR_NAMES; i--) {
    int combinator = selector->compounds[i + 1].child;
    if ((combinator == 0 || combinator == 1) &&
        !strchr(selector->compounds[i].text, '\\')) {
      count = compound_names(selector->compounds[i].text, selector->ancestors, count);
    }
  }
}

static int ancestors_allow(const CssSelector *selector, CssAncestors *ancestors) {
  /* Most rules fail the target filter or need no named ancestor. Only clear
   * the 1 KiB bitset and walk the path once a surviving rule needs it. */
  if (selector->ancestors[0] && ancestors->pending) {
    memset(&ancestors->names, 0, sizeof ancestors->names);
    for (const CssNode *p = ancestors->pending->parent; p; p = p->parent) {
      css_names_add(p, &ancestors->names);
    }
    ancestors->pending = NULL;
  }
  for (int i = 0; i < ANCESTOR_NAMES && selector->ancestors[i]; i++) {
    if (!has_name(&ancestors->names, selector->ancestors[i])) {
      return 0;
    }
  }
  return 1;
}

/* Find what makes a selector depend on siblings or children. */
static void find_structure(CssSelector *selector) {
  static const char *const positions[] = {"first-", "last-", "only-", "nth-", "empty"};
  int found = 0;
  selector->looks_for = 0;
  for (int i = 0; i < selector->count; i++) {
    const Compound *part = &selector->compounds[i];
    found += part->child == 2 || part->child == 3;
    for (const char *q = part->text; *q; q++) {
      if (*q == '+' || *q == '~') {
        found++;
      }
      if (*q != ':') {
        continue;
      }
      for (size_t j = 0; j < sizeof positions / sizeof *positions; j++) {
        found += !strncasecmp(q + 1, positions[j], strlen(positions[j]));
      }
      if (strncasecmp(q, ":has(", 5)) {
        continue;
      }
      char args[CSS_MAX_SELECTOR];
      const char *end = functional_argument(q + 5, args, sizeof args);
      uint16_t names[ANCESTOR_NAMES] = {0};
      found++;
      if (end && !strpbrk(args, " \t\r\n\f>+~,|\\:")) {
        compound_names(args, names, 0);
        q = end - 1;
      }
      selector->looks_for = names[0];
    }
  }
  selector->structural = found != 0;
  if (found != 1) {
    selector->looks_for = 0;
  }
}

/* A rule like .actions > :not(:first-child) has no useful target filter.
 * Only reject parents missing class bits required by every alternative. */
uint64_t css_selector_parent_classes(const CssSelector *selector) {
  uint64_t required = selector ? UINT64_MAX : 0;
  for (; selector && required; selector = selector->next) {
    int last = selector->count - 1;
    if (last < 1 || selector->compounds[last].child != 1) {
      return 0;
    }
    CssFilterPart parent;
    filter_compound(selector->compounds[last - 1].text, &parent);
    required &= parent.classes;
  }
  return required;
}

/* For tag:has(...) and its descendants, a matching path must contain that
 * tag with a child or following sibling. Collisions only cost extra matches.
 * Keep unrestricted matching if any alternative lacks this anchor. */
uint64_t css_selector_path_tags(const CssSelector *selector) {
  uint64_t tags = 0;
  for (; selector; selector = selector->next) {
    const Compound *parts = selector->compounds;
    if (selector->count > 1 && parts[1].child >= 2) {
      return UINT64_MAX;
    }
    CssFilterPart first;
    filter_compound(parts[0].text, &first);
    const char *q = parts[0].text;
    while (!delimiter(*q)) {
      q++;
    }
    if (!first.has_tag || strncasecmp(q, ":has(", 5)) {
      return UINT64_MAX;
    }
    tags |= UINT64_C(1) << (first.tag % 64);
  }
  return tags ? tags : UINT64_MAX;
}

uint64_t css_node_path_tags(const CssNode *node) {
  uint64_t tags = 0;
  for (; node; node = node->parent) {
    if (node->tag && (node->first_child || node->next_sibling)) {
      tags |= UINT64_C(1) << (name_hash(node->tag, strlen(node->tag), 1) % 64);
    }
  }
  return tags;
}

void css_selector_free(CssSelector *selector) {
  while (selector) {
    CssSelector *next = selector->next;
    free(selector);
    selector = next;
  }
}

static uint32_t selector_ids[512];
static unsigned char selector_attributes[512];
static int observe_all_ids, observe_all_attributes;
static unsigned pointer_states, position_flags;

/* Keep the complete class filter. Sharing one hash bit with a focused control
 * must not normally invalidate the computed styles of an entire app. */
static struct {
  uint64_t required;
  unsigned states;
} class_states[64][8];

static int indexed_positions, full_sibling_chain;
static CssFilter sibling_targets;

/* A sibling selector can only look left from its right-hand compound.
 * Keep the whole chain for ~, chained combinators or nested selectors. */
static void observe_siblings(const Compound *part) {
  if (strchr(part->text, '(') && strpbrk(part->text, "+~")) {
    sibling_targets.count = -1;
    full_sibling_chain = 1;
  }
  if (part->child != 2 && part->child != 3) {
    return;
  }
  if (part->child == 3 || part[-1].child == 2 || part[-1].child == 3) {
    full_sibling_chain = 1;
  }
  if (sibling_targets.count == CSS_FILTER_PARTS) {
    sibling_targets.count = -1;
  } else if (sibling_targets.count >= 0) {
    CssFilterPart *target = &sibling_targets.parts[sibling_targets.count++];
    filter_compound(part->text, target);
    /* Pseudo-elements also resolve variables on their origin. */
    target->pseudo = -1;
  }
}

size_t css_sibling_limit(const CssNode *node) {
  if (!node->previous_sibling || !sibling_targets.count) {
    return 0;
  }
  if (sibling_targets.count > 0) {
    CssNodeFilter filter;
    css_filter_node(node, &filter);
    if (!css_filter_allows(&sibling_targets, &filter)) {
      return 0;
    }
  }
  return full_sibling_chain ? SIZE_MAX : 1;
}

unsigned char css_cache_position(const CssNode *node) {
  return position_flags ? css_tree_flags(node, position_flags) : 0;
}

int css_indexed_positions(void) {
  return indexed_positions;
}

/* A focus change on the root should not invalidate every descendant's
 * cached style if only specific controls use :focus-within. Index each
 * compound by its first required bit, then check all required bits.
 * Functional selectors can test another element, so keep their states on
 * every node, as well as any state that has no required class. */
static void observe_pointer_states(const Compound *compound) {
  unsigned states = compound->states & (CSS_HOVER | CSS_ACTIVE | CSS_FOCUS |
                                        CSS_FOCUS_VISIBLE | CSS_FOCUS_WITHIN);
  if (!states) {
    return;
  }
  CssFilterPart part;
  filter_compound(compound->text, &part);
  if (!part.classes || strchr(compound->text, '(')) {
    pointer_states |= states;
  } else {
    unsigned slot = __builtin_ctzll(part.classes);
    for (size_t i = 0; i < 8; i++) {
      if (!class_states[slot][i].required ||
          class_states[slot][i].required == part.classes) {
        class_states[slot][i].required = part.classes;
        class_states[slot][i].states |= states;
        return;
      }
    }
    /* A full bucket may overestimate dependencies but must never lose one. */
    pointer_states |= states;
  }
}

unsigned css_cache_state(const CssNode *node) {
  unsigned mask =
      CSS_HOVER | CSS_ACTIVE | CSS_FOCUS | CSS_FOCUS_VISIBLE | CSS_FOCUS_WITHIN;
  unsigned observed = ~mask | pointer_states;
  if (node->state & ~observed) {
    CssNodeFilter filter;
    css_filter_node(node, &filter);
    for (uint64_t bits = filter.classes; bits; bits &= bits - 1) {
      unsigned slot = __builtin_ctzll(bits);
      for (size_t i = 0; i < 8; i++) {
        uint64_t required = class_states[slot][i].required;
        if (!required) {
          break;
        }
        if ((filter.classes & required) == required) {
          observed |= class_states[slot][i].states;
        }
      }
    }
  }
  return node->state & observed;
}

void css_selector_observations_clear(void) {
  pointer_states = position_flags = 0;
  indexed_positions = full_sibling_chain = sibling_targets.count = 0;
  memset(class_states, 0, sizeof class_states);
  memset(selector_ids, 0, sizeof selector_ids);
  memset(selector_attributes, 0, sizeof selector_attributes);
  observe_all_ids = observe_all_attributes = 0;
  for (int i = 0; i < nrelations; i++) {
    free(relations[i].args);
  }
  free(relations);
  relations = NULL;
  nrelations = relation_capacity = 0;
  relation_pass++;
}

/* An unrelated ID in the style key splits the cache for the whole subtree.
 * Check two more parts of the hash within the same bucket. Collisions can
 * still retain an extra ID, but can never hide one that a selector reads. */
static uint32_t id_bits(uint32_t hash) {
  return (UINT32_C(1) << (hash >> 27)) | (UINT32_C(1) << ((hash >> 16) & 31));
}

static void observe_id(const char *id, size_t length) {
  uint32_t hash = name_hash(id, length, 0);
  selector_ids[hash % 512] |= id_bits(hash);
}

int css_selector_observes_id(const char *id) {
  if (!id || observe_all_ids) {
    return id != NULL;
  }
  uint32_t hash = name_hash(id, strlen(id), 0);
  uint32_t bits = id_bits(hash);
  return (selector_ids[hash % 512] & bits) == bits;
}

static int ascii_name(const char *name, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if ((unsigned char)name[i] >= 0x80) {
      return 0;
    }
  }
  return 1;
}

int css_selector_observes_attribute(const char *name) {
  if (!name) {
    return 1;
  }
  size_t length = strlen(name);
  return observe_all_attributes || !ascii_name(name, length) ||
         !strcmp(name, "data-ziran-scope") || !strcmp(name, "dir") ||
         !strcmp(name, "type") || selector_attributes[name_hash(name, length, 1) % 512];
}

/* The anchor is the compound that carries :has(). Only its simple selectors
 * before :has() narrow it; anything unclear leaves it unrestricted. */
static void add_relation(const char *compound, size_t length, const char *args) {
  CssFilter anchor = {0};
  char prefix[CSS_MAX_SELECTOR];
  anchor.count = -1;
  if (length && length < sizeof prefix && !memchr(compound, '\\', length)) {
    memcpy(prefix, compound, length);
    prefix[length] = 0;
    filter_compound(prefix, &anchor.parts[0]);
    anchor.parts[0].pseudo = -1;
    anchor.count = 1;
  }
  int existing = find_relation(args);
  if (existing >= 0) {
    Relation *relation = &relations[existing];
    /* The same condition in another compound may sit on other elements. */
    if (relation->anchor.count >= 0 && anchor.count >= 0) {
      const CssFilterPart *part = &anchor.parts[0];
      for (int i = 0; i < relation->anchor.count; i++) {
        const CssFilterPart *known = &relation->anchor.parts[i];
        if (known->has_tag == part->has_tag && known->has_id == part->has_id &&
            (!part->has_tag || known->tag == part->tag) &&
            (!part->has_id || known->id == part->id) &&
            known->classes == part->classes) {
          return;
        }
      }
      if (relation->anchor.count < CSS_FILTER_PARTS) {
        relation->anchor.parts[relation->anchor.count++] = *part;
        return;
      }
    }
    relation->anchor.count = -1;
    return;
  }
  if (nrelations == relation_capacity) {
    int capacity = relation_capacity ? relation_capacity * 2 : 16;
    Relation *grown = realloc(relations, (size_t)capacity * sizeof *grown);
    if (!grown) {
      fputs("css: cannot allocate relational selectors\n", stderr);
      exit(1);
    }
    relations = grown;
    relation_capacity = capacity;
  }
  char *copy = malloc(strlen(args) + 1);
  if (!copy) {
    fputs("css: cannot allocate relational selectors\n", stderr);
    exit(1);
  }
  strcpy(copy, args);
  uint16_t names[ANCESTOR_NAMES] = {0};
  if (!strpbrk(args, " \t\r\n\f>+~,|\\:")) {
    compound_names(args, names, 0);
  }
  relations[nrelations++] = (Relation){copy, anchor, names[0]};
}

static void observe_relations(const char *selector) {
  const char *starts[CSS_MAX_COMPOUND];
  int depth = 0, brackets = 0;
  char quote = 0;
  starts[0] = selector;
  for (const char *p = selector; *p; p++) {
    if (*p == '\\' && p[1]) {
      p++;
    } else if (quote) {
      quote = *p == quote ? 0 : quote;
    } else if (*p == '\'' || *p == '"') {
      quote = *p;
    } else if (*p == '[') {
      brackets++;
    } else if (*p == ']') {
      brackets -= brackets > 0;
    } else if (brackets) {
      continue;
    } else if (*p == '(') {
      if (depth + 1 < CSS_MAX_COMPOUND) {
        starts[++depth] = p + 1;
      }
    } else if (*p == ')') {
      depth -= depth > 0;
    } else if (*p == ',' || *p == '>' || *p == '+' || *p == '~' ||
               isspace((unsigned char)*p)) {
      starts[depth] = p + 1;
    } else if (*p == ':' && !strncasecmp(p, ":has(", 5)) {
      char args[CSS_MAX_SELECTOR];
      if (functional_argument(p + 5, args, sizeof args)) {
        add_relation(starts[depth], (size_t)(p - starts[depth]), args);
      }
    }
  }
}

static void observe_selector(const char *selector) {
  observe_relations(selector);
  if (strstr(selector, ":lang(") || strstr(selector, ":dir(")) {
    observe_all_attributes = 1;
  }
  if (strchr(selector, '\\')) {
    pointer_states = position_flags = ~0u;
    indexed_positions = 1;
    if (strpbrk(selector, "+~")) {
      sibling_targets.count = -1;
      full_sibling_chain = 1;
    }
    observe_all_ids = observe_all_attributes = 1;
    return;
  }
  for (const char *p = selector; *p; p++) {
    if (*p == ':') {
      const char *name = p + 1, *end = name;
      while (isalpha((unsigned char)*end) || *end == '-') {
        end++;
      }
      position_flags |= css_tree_flag(name, (size_t)(end - name));
      indexed_positions |= !strncasecmp(name, "nth-", 4);
    } else if (*p == '#') {
      const char *from = p + 1, *end = from;
      while (!delimiter(*end)) {
        if (*end == ',' || *end == ')' || *end == '>' || isspace((unsigned char)*end)) {
          observe_id(from, (size_t)(end - from));
        }
        end++;
      }
      observe_id(from, (size_t)(end - from));
    } else if (*p == '[') {
      const char *from = p + 1;
      while (isspace((unsigned char)*from)) {
        from++;
      }
      const char *end = from;
      while (isalnum((unsigned char)*end) || *end == '-' || *end == '_') {
        end++;
      }
      size_t length = (size_t)(end - from);
      observe_all_ids |= length == 2 && !strncasecmp(from, "id", 2);
      if (*end && (unsigned char)*end >= 0x80) {
        observe_all_attributes = 1;
      }
      if (!ascii_name(from, length)) {
        observe_all_attributes = 1;
      }
      selector_attributes[name_hash(from, length, 1) % 512] = 1;
    }
  }
}

CssSelector *css_selector_compile(const char *selector, CssFilter *filter) {
  observe_selector(selector);
  CssSelector *compiled = NULL;
  memset(filter, 0, sizeof *filter);
  while (*selector) {
    char text[CSS_MAX_SELECTOR];
    Compound c[CSS_MAX_COMPOUND];
    int nc = 0;
    if (!next_part(&selector, text)) {
      css_selector_free(compiled);
      filter->count = 0;
      return NULL;
    }
    if (parse_selector(trim(text), c, &nc)) {
      size_t bytes = (size_t)nc * sizeof *c;
      CssSelector *part = malloc(sizeof *part + bytes);
      if (!part) {
        fputs("css: cannot allocate compiled selector\n", stderr);
        exit(1);
      }
      part->next = compiled;
      part->count = nc;
      for (int i = 0; i < nc; i++) {
        c[i].states = compound_states(c[i].text);
        c[i].nested_states = c[i].states ? nested_states(c[i].text) : 0;
        observe_pointer_states(&c[i]);
        observe_siblings(&c[i]);
      }
      memcpy(part->compounds, c, bytes);
      filter_compound(c[nc - 1].text, &part->target);
      memset(part->ancestors, 0, sizeof part->ancestors);
      require_ancestors(part);
      find_structure(part);
      compiled = part;
      if (filter->count == CSS_FILTER_PARTS) {
        filter->count = -1;
      } else if (filter->count >= 0) {
        filter->parts[filter->count++] = part->target;
      }
    }
  }
  return compiled;
}

int css_selector_affects_descendants(const CssSelector *selector, const CssNode *node,
                                     unsigned changed, int custom_properties) {
  CssNode next = *node;
  next.state ^= changed;
  for (; selector; selector = selector->next) {
    for (int i = 0; i < selector->count; i++) {
      const Compound *part = &selector->compounds[i];
      /* :where() can contain a selector that reads state from an ancestor. */
      if (part->nested_states & changed) {
        return 1;
      }
      if (!(part->states & changed) ||
          (i == selector->count - 1 && !custom_properties)) {
        continue;
      }
      /* For a scoped rule the descendant may resolve a different scope root.
       * A compound can observe only whether this element is that root. */
      if (match_compound(node, part, NULL, NULL) !=
              match_compound(&next, part, NULL, NULL) ||
          match_compound(node, part, node, NULL) !=
              match_compound(&next, part, &next, NULL)) {
        return 1;
      }
    }
  }
  return 0;
}

static int part_allows(const CssFilterPart *part, const CssNodeFilter *node) {
  return (!part->has_tag || (node->has_tag && part->tag == node->tag)) &&
         (!part->has_id || (node->has_id && part->id == node->id)) &&
         (part->classes & node->classes) == part->classes &&
         (part->pseudo < 0 || part->pseudo == node->pseudo);
}

int css_selector_match(const CssSelector *selector, const CssNode *node,
                       const CssNode *scope, int *best_spec) {
  int matched = 0, best = 0;
  for (; selector; selector = selector->next) {
    int spec = 0;
    if (match_at(node, selector->compounds, selector->count - 1, scope, &spec)) {
      matched = 1;
      if (spec > best) {
        best = spec;
      }
    }
  }
  if (matched && best_spec) {
    *best_spec = best;
  }
  return matched;
}

/* The same answer as css_selector_match, with the alternatives left out that
 * the element or its ancestors rule out by their names. */
int css_selector_match_filtered(const CssSelector *selector, const CssNode *node,
                                const CssNode *scope, const CssNodeFilter *filter,
                                CssAncestors *ancestors, int *best_spec) {
  int matched = 0, best = 0;
  for (; selector; selector = selector->next) {
    int spec = 0;
    if (part_allows(&selector->target, filter) &&
        ancestors_allow(selector, ancestors) &&
        match_at(node, selector->compounds, selector->count - 1, scope, &spec)) {
      matched = 1;
      if (spec > best) {
        best = spec;
      }
    }
  }
  if (matched && best_spec) {
    *best_spec = best;
  }
  return matched;
}

/* Whether a finished tree can change what this selector says about an element that
 * was matched while the tree was being built. `names` holds those of every
 * element: a :has() that looks for another one was and stays false. */
int css_selector_structural_target(const CssSelector *selector,
                                   const CssNodeFilter *filter, CssAncestors *ancestors,
                                   const CssNames *names) {
  for (; selector; selector = selector->next) {
    if (selector->structural &&
        (!selector->looks_for || has_name(names, selector->looks_for)) &&
        part_allows(&selector->target, filter) &&
        ancestors_allow(selector, ancestors)) {
      return 1;
    }
  }
  return 0;
}

void css_filter_node(const CssNode *node, CssNodeFilter *out) {
  out->has_tag = node->tag != NULL;
  out->tag = node->tag ? name_hash(node->tag, strlen(node->tag), 1) : 0;
  out->id = node->id ? name_hash(node->id, strlen(node->id), 0) : 0;
  out->has_id = node->id != NULL;
  out->classes = 0;
  out->pseudo = node->pseudo_element != NULL;
  for (const char *s = node->classes; s && *s;) {
    while (isspace((unsigned char)*s)) {
      s++;
    }
    const char *start = s;
    while (*s && !isspace((unsigned char)*s)) {
      s++;
    }
    if (s > start) {
      out->classes |= class_bits(start, (size_t)(s - start));
    }
  }
}

int css_filter_allows(const CssFilter *filter, const CssNodeFilter *node) {
  if (filter->count < 0) {
    return 1;
  }
  for (int i = 0; i < filter->count; i++) {
    if (part_allows(&filter->parts[i], node)) {
      return 1;
    }
  }
  return 0;
}
