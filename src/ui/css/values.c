#include "grid_values.h"
#include "border.h"
#include "corner.h"
#include "background.h"
#include "font.h"
#include "outline.h"
#include "shadow_values.h"
#include "text_decoration.h"
#include "gradient.h"
#include "internal.h"
#include "motion.h"
#include "numeric.h"
#include "logical.h"
#include "color.h"
#include "supports.h"
#include <strings.h>
#include <math.h>

/* Length values resolve against the declaration list being applied. The list
 * pre-scan fixes the element font size first, so em lengths are order
 * independent the way a browser computes them. The engine is single threaded
 * per UI, so the two statics below do not need locking. */
static double em_base = 16;
static int root_font = 16;

void css_root_font_size(int px) {
  if (px >= 1 && px <= 255) {
    root_font = px;
  }
}

static double em_reference(const Style *style, const Style *parent) {
  if ((style->flags & STYLE_SIZE) && style->size) {
    return style->size;
  }
  if (parent && (parent->flags & STYLE_SIZE) && parent->size) {
    return parent->size;
  }
  return 16;
}

/* A resolved length: absolute pixels, or a bare percentage kept symbolic so
 * layout can size it against the containing block. Mixed percentage
 * expressions stay unsupported and their declaration is dropped. */
typedef struct {
  int mode;
  double value;
} CssLength;

static int numeric_length(const char *text, CssLength *out) {
  const CssNumericContext context = {em_base, root_font, css_viewport_extent(0),
                                     css_viewport_extent(1)};
  CssNumeric numeric;
  if (!css_numeric_read(text, &context, &numeric)) {
    return 0;
  }
  if (numeric.unit == CSS_NUM_PX ||
      (numeric.unit == CSS_NUM_NUMBER && numeric.value == 0)) {
    out->mode = STYLE_PX;
  } else if (numeric.unit == CSS_NUM_PERCENT) {
    out->mode = STYLE_PERCENT;
  } else {
    return 0;
  }
  out->value = numeric.value;
  return 1;
}

static int parse_math(const char **cursor, CssLength *out);
static int skip_comma(const char **cursor);
static int parse_math_function(const char *value, CssLength *out);

typedef struct {
  const char *start;
  size_t length;
} CssToken;

static int split_value_tokens(char *buffer, CssToken *tokens, int max);
static int token_text(const CssToken *token, char *out, int cap);
static int token_is(const CssToken *token, const char *text);

static int grid_alignment(unsigned char *out, const char *value);

static int read_number_token(const char **cursor, double *out) {
  const char *s = *cursor;
  char *end;
  double value = ascii_strtod(s, &end);
  if (end == s || !isfinite(value)) {
    return 0;
  }
  *cursor = end;
  *out = value;
  return 1;
}

static int length_unit(const char *name, double amount, CssLength *out) {
  if (!strcasecmp(name, "px")) {
    out->mode = STYLE_PX;
    out->value = amount;
  } else if (!strcasecmp(name, "em")) {
    out->mode = STYLE_PX;
    out->value = amount * em_base;
  } else if (!strcasecmp(name, "rem")) {
    out->mode = STYLE_PX;
    out->value = amount * root_font;
  } else if (!strcasecmp(name, "vw") || !strcasecmp(name, "vh") ||
             !strcasecmp(name, "vmin") || !strcasecmp(name, "vmax")) {
    int vertical = strcasecmp(name, "vw") != 0;
    int extent = css_viewport_extent(vertical);
    if (!strcasecmp(name, "vmin")) {
      extent = css_viewport_extent(0) < css_viewport_extent(1) ? css_viewport_extent(0)
                                                               : css_viewport_extent(1);
    } else if (!strcasecmp(name, "vmax")) {
      extent = css_viewport_extent(0) > css_viewport_extent(1) ? css_viewport_extent(0)
                                                               : css_viewport_extent(1);
    }
    out->mode = STYLE_PX;
    out->value = amount * extent / 100.0;
  } else if (!strcasecmp(name, "cm")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 2.54;
  } else if (!strcasecmp(name, "mm")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 25.4;
  } else if (!strcasecmp(name, "q")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 101.6;
  } else if (!strcasecmp(name, "in")) {
    out->mode = STYLE_PX;
    out->value = amount * 96;
  } else if (!strcasecmp(name, "pt")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 72.0;
  } else if (!strcasecmp(name, "pc")) {
    out->mode = STYLE_PX;
    out->value = amount * 16;
  } else if (!strcasecmp(name, "%")) {
    out->mode = STYLE_PERCENT;
    out->value = amount;
  } else {
    return 0;
  }
  return 1;
}

static void skip_spaces(const char **cursor) {
  while (isspace((unsigned char)**cursor)) {
    (*cursor)++;
  }
}

static int read_term(const char **cursor, CssLength *out) {
  CssLength left;
  double number;
  skip_spaces(cursor);
  /* Math functions nest: calc(min(10px, 1em) + 2px) is a single term. */
  if (!strncasecmp(*cursor, "calc(", 5) || !strncasecmp(*cursor, "min(", 4) ||
      !strncasecmp(*cursor, "max(", 4) || !strncasecmp(*cursor, "clamp(", 6)) {
    const char *start = *cursor;
    const char *stop = strchr(start, '(');
    const char *scan = stop;
    int depth = 1;
    while (*scan && depth) {
      scan++;
      if (*scan == '(') {
        depth++;
      } else if (*scan == ')') {
        depth--;
      }
    }
    if (depth || !*scan) {
      return 0;
    }
    char inner[512];
    size_t n = (size_t)(scan - start + 1);
    if (n >= sizeof inner) {
      return 0;
    }
    memcpy(inner, start, n);
    inner[n] = 0;
    if (!parse_math_function(inner, out)) {
      return 0;
    }
    *cursor = scan + 1;
    return 1;
  }
  if (**cursor == '(') {
    (*cursor)++;
    if (!parse_math(cursor, &left)) {
      return 0;
    }
    skip_spaces(cursor);
    if (**cursor != ')') {
      return 0;
    }
    (*cursor)++;
    *out = left;
    return 1;
  }
  if (!read_number_token(cursor, &number)) {
    return 0;
  }
  skip_spaces(cursor);
  const char *start = *cursor;
  while (isalnum((unsigned char)**cursor) || **cursor == '%') {
    (*cursor)++;
  }
  size_t n = (size_t)(*cursor - start);
  if (!n) {
    /* Unitless numbers keep working as pixels: JSX inline styles feed plain
     * numbers such as width={320} into the same parser. */
    out->mode = STYLE_PX;
    out->value = number;
    return 1;
  }
  char unit[8];
  if (n >= sizeof unit) {
    return 0;
  }
  memcpy(unit, start, n);
  unit[n] = 0;
  return length_unit(unit, number, out);
}

static int combine_terms(CssLength *left, const CssLength *right, char op) {
  if (left->mode != right->mode) {
    return 0;
  }
  if (op == '+') {
    left->value += right->value;
  } else if (op == '-') {
    left->value -= right->value;
  } else {
    return 0;
  }
  return 1;
}

static int read_factor(const char **cursor, CssLength *out) {
  CssLength left;
  if (!read_term(cursor, &left)) {
    return 0;
  }
  for (;;) {
    const char *look = *cursor;
    skip_spaces(&look);
    if (*look != '*' && *look != '/') {
      break;
    }
    const char *next = look + 1;
    CssLength right;
    if (!read_term(&next, &right) || right.mode != STYLE_PX ||
        (look[0] == '/' && right.value == 0)) {
      return 0;
    }
    if (left.mode == STYLE_PX) {
      left.value = look[0] == '*' ? left.value * right.value : left.value / right.value;
    } else {
      double factor = look[0] == '*' ? right.value : 1 / right.value;
      left.value *= factor;
    }
    *cursor = next;
  }
  *out = left;
  return 1;
}

/* calc() argument: a CSS sum of terms. Percentages and pixels never mix, so
 * mixed sums are rejected and the whole declaration is dropped. */
static int parse_math(const char **cursor, CssLength *out) {
  CssLength left;
  if (!read_factor(cursor, &left)) {
    return 0;
  }
  for (;;) {
    const char *look = *cursor;
    skip_spaces(&look);
    if (*look != '+' && *look != '-') {
      break;
    }
    const char *next = look + 1;
    CssLength right;
    if (!read_factor(&next, &right) || !combine_terms(&left, &right, *look)) {
      return 0;
    }
    *cursor = next;
  }
  *out = left;
  return 1;
}

/* min(), max() and clamp(): every argument must resolve to the same mode. */
static int parse_extremum(const char **cursor, CssLength *out, char kind) {
  CssLength result;
  int count = 0;
  for (;;) {
    CssLength part;
    if (!parse_math(cursor, &part)) {
      return 0;
    }
    if (!count) {
      result = part;
    } else if (part.mode != result.mode) {
      return 0;
    } else if (kind == 'n'   ? part.value < result.value
               : kind == 'x' ? part.value > result.value
                             : 0) {
      result = part;
    }
    count++;
    skip_spaces(cursor);
    if (**cursor == ',') {
      (*cursor)++;
      continue;
    }
    break;
  }
  *out = result;
  return 1;
}

/* clamp(min, preferred, max) evaluates as max(min, min(preferred, max)). */
static int parse_clamp(const char **cursor, CssLength *out) {
  CssLength parts[3];
  for (int i = 0; i < 3; i++) {
    if (i && !skip_comma(cursor)) {
      return 0;
    }
    if (!parse_math(cursor, &parts[i]) || (i && parts[i].mode != parts[0].mode)) {
      return 0;
    }
  }
  CssLength middle = parts[1];
  if (middle.value > parts[2].value) {
    middle = parts[2];
  }
  if (parts[0].value > middle.value) {
    middle = parts[0];
  }
  *out = middle;
  return 1;
}

static int skip_comma(const char **cursor) {
  skip_spaces(cursor);
  if (**cursor != ',') {
    return 0;
  }
  (*cursor)++;
  return 1;
}

static int parse_math_function(const char *value, CssLength *out) {
  const char *cursor = value;
  if (!strncasecmp(cursor, "calc(", 5)) {
    cursor += 5;
    if (!parse_math(&cursor, out)) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "min(", 4)) {
    cursor += 4;
    if (!parse_extremum(&cursor, out, 'n')) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "max(", 4)) {
    cursor += 4;
    if (!parse_extremum(&cursor, out, 'x')) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "clamp(", 6)) {
    cursor += 6;
    if (!parse_clamp(&cursor, out)) {
      return 0;
    }
  } else {
    return 0;
  }
  skip_spaces(&cursor);
  return *cursor == ')' && !cursor[1];
}

static int overflow_mode(const char *value) {
  if (!strcasecmp(value, "visible") || !strcasecmp(value, "initial") ||
      !strcasecmp(value, "unset")) {
    return OVERFLOW_VISIBLE;
  }
  if (!strcasecmp(value, "clip")) {
    return OVERFLOW_CLIP;
  }
  if (!strcasecmp(value, "inherit")) {
    return OVERFLOW_INHERIT;
  }
  if (!strcasecmp(value, "hidden")) {
    return OVERFLOW_HIDDEN;
  }
  if (!strcasecmp(value, "auto")) {
    return OVERFLOW_AUTO;
  }
  if (!strcasecmp(value, "scroll")) {
    return OVERFLOW_SCROLL;
  }
  return -1;
}

static int overflow_parse(Style *style, const char *property, const char *value) {
  char *text = strdup(value), *save = NULL;
  if (!text) {
    fputs("css: cannot allocate overflow value\n", stderr);
    exit(1);
  }
  char *first = strtok_r(text, " \t\r\n", &save),
       *second = strtok_r(NULL, " \t\r\n", &save);
  int x = first ? overflow_mode(first) : -1, y = second ? overflow_mode(second) : x;
  int valid = x >= 0 && y >= 0 && !strtok_r(NULL, " \t\r\n", &save);
  if (second && (strcasecmp(property, "overflow") || x == OVERFLOW_INHERIT ||
                 y == OVERFLOW_INHERIT || !strcasecmp(first, "initial") ||
                 !strcasecmp(first, "unset") || !strcasecmp(second, "initial") ||
                 !strcasecmp(second, "unset"))) {
    valid = 0;
  }
  if (valid) {
    if (strcasecmp(property, "overflow-y")) {
      style->overflow_x = x;
    }
    if (strcasecmp(property, "overflow-x")) {
      style->overflow_y = y;
    }
  }
  free(text);
  return valid;
}

typedef struct {
  char name[64];
  char value[512];
} Var;

typedef struct {
  int index;
  int added;
  char value[512];
} VarChange;

static Var vars[CSS_MAX_VARS];
static int nvars;
static VarChange *changes;
static int nchanges, change_capacity;

void css_variables_reset(void) {
  nvars = 0;
  nchanges = 0;
}

int css_variables_mark(void) {
  return nchanges;
}

void css_variables_rewind(int mark) {
  while (nchanges > mark) {
    const VarChange *change = &changes[--nchanges];
    if (change->added) {
      nvars = change->index;
    } else {
      memcpy(vars[change->index].value, change->value, sizeof change->value);
    }
  }
}

static void record_change(int index, int added) {
  if (nchanges == change_capacity) {
    int capacity = change_capacity ? change_capacity * 2 : 64;
    VarChange *grown = realloc(changes, (size_t)capacity * sizeof *grown);
    if (!grown) {
      fputs("css: cannot allocate variable scopes\n", stderr);
      exit(1);
    }
    changes = grown;
    change_capacity = capacity;
  }
  VarChange *change = &changes[nchanges++];
  change->index = index;
  change->added = added;
  if (!added) {
    memcpy(change->value, vars[index].value, sizeof change->value);
  }
}

void css_variable(const char *name, const char *value) {
  int at = -1;
  for (int i = 0; i < nvars; i++) {
    if (!strcmp(vars[i].name, name)) {
      at = i;
      break;
    }
  }
  if (at < 0) {
    if (nvars == CSS_MAX_VARS) {
      fputs("css: too many variables\n", stderr);
      exit(1);
    }
    at = nvars;
    record_change(at, 1);
    nvars++;
  } else {
    record_change(at, 0);
  }
  snprintf(vars[at].name, sizeof vars[at].name, "%s", name);
  snprintf(vars[at].value, sizeof vars[at].value, "%s", value);
}

static int find_var(const char *name) {
  for (int i = nvars - 1; i >= 0; i--) {
    if (strcmp(vars[i].name, name) == 0) {
      return i;
    }
  }
  return -1;
}

static int resolve_vars(const char *value, char *out, size_t cap, int depth);

typedef struct CustomDefinition {
  struct CustomDefinition *next;
  char name[64], type[48], value[512];
  int inherits, function;
  char parameters[512];
} CustomDefinition;

static CustomDefinition *definitions;

void css_definitions_reset(void) {
  while (definitions) {
    CustomDefinition *next = definitions->next;
    free(definitions);
    definitions = next;
  }
}

static CustomDefinition *definition(const char *name, int function) {
  for (CustomDefinition *d = definitions; d; d = d->next) {
    if (d->function == function && !strcmp(d->name, name)) {
      return d;
    }
  }
  return NULL;
}

/* Never interpret an author-provided type as an internal grammar program. */
static int supported_type(const char *type) {
  static const char *const types[] = {"*",
                                      "<number>",
                                      "<integer>",
                                      "<angle>",
                                      "<length>",
                                      "<length-percentage>",
                                      "<percentage>",
                                      "<time>",
                                      "<color>",
                                      "<image>",
                                      "<resolution>",
                                      "<custom-ident>",
                                      "<string>"};
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    if (!strcmp(type, types[i])) {
      return 1;
    }
  }
  return 0;
}

static int conforms(const char *value, const char *type) {
  return !strcmp(type, "*") || (supported_type(type) && css_value_matches(value, type));
}

void css_define(char *header, const char *descriptors, int function) {
  CustomDefinition d = {.function = function, .inherits = -1};
  const char *rest = header;
  if (!css_ident_read(&rest, d.name, sizeof d.name) || strncmp(d.name, "--", 2) ||
      !d.name[2]) {
    return;
  }
  if (function) {
    if (*rest != '(') {
      return;
    }
    const char *end = css_component_end(++rest, ")");
    if (!*end || end - rest >= (int)sizeof d.parameters) {
      return;
    }
    memcpy(d.parameters, rest, (size_t)(end - rest));
    rest = end + 1;
    while (isspace((unsigned char)*rest)) {
      rest++;
    }
    if (*rest) {
      if (strncasecmp(rest, "returns", 7) || !isspace((unsigned char)rest[7])) {
        return;
      }
      rest += 7;
      while (isspace((unsigned char)*rest)) {
        rest++;
      }
      if (!supported_type(rest)) {
        return;
      }
      strcpy(d.type, rest);
    } else {
      strcpy(d.type, "*");
    }
  } else if (*rest) {
    return;
  }
  CssDeclaration desc;
  while (css_declaration(&descriptors, &desc)) {
    if (desc.important) {
      continue;
    }
    if (!strcasecmp(desc.name, function ? "result" : "initial-value")) {
      strcpy(d.value, desc.value);
    } else if (!function && !strcasecmp(desc.name, "inherits")) {
      if (!strcasecmp(desc.value, "true")) {
        d.inherits = 1;
      }
      if (!strcasecmp(desc.value, "false")) {
        d.inherits = 0;
      }
    } else if (!function && !strcasecmp(desc.name, "syntax")) {
      const char *p = desc.value;
      CssLexeme t;
      css_token_next(&p, &t);
      if (t.kind == CSS_TOKEN_STRING && !*p && supported_type(t.text)) {
        strcpy(d.type, t.text);
      }
    }
  }
  if (!*d.value || (!function && (d.inherits < 0 || !conforms(d.value, d.type)))) {
    return;
  }
  CustomDefinition *entry = definition(d.name, function);
  if (!entry) {
    entry = malloc(sizeof *entry);
    if (!entry) {
      return;
    }
    d.next = definitions;
    definitions = entry;
  } else {
    d.next = entry->next;
  }
  *entry = d;
}

void css_registered_initials(int root) {
  for (CustomDefinition *d = definitions; d; d = d->next) {
    if (!d->function && (root || !d->inherits)) {
      css_variable(d->name, d->value);
    }
  }
}

void css_cascade_variable(const char *name, const char *value) {
  CustomDefinition *d = definition(name, 0);
  if (d && !strstr(value, "var(") && !conforms(value, d->type)) {
    if (!d->inherits || !strcasecmp(value, "initial")) {
      css_variable(name, d->value);
    }
    return;
  }
  css_variable(name, value);
}

const char *css_variable_at(const char *name, int mark) {
  int index = find_var(name);
  if (index < 0) {
    return NULL;
  }
  const char *value = vars[index].value;
  for (int i = nchanges - 1; i >= mark; i--) {
    if (changes[i].index == index) {
      value = changes[i].added ? NULL : changes[i].value;
    }
  }
  return value;
}

static char *split_argument(char **list, const char *delimiter) {
  if (!*list) {
    return NULL;
  }
  char *part = *list;
  char *end = (char *)css_component_end(part, delimiter);
  *list = *end ? end + 1 : NULL;
  *end = 0;
  return trim(part);
}

static int evaluate_function(const CustomDefinition *d, char *arguments,
                             char result[512], int depth) {
  char parameters[512];
  strcpy(parameters, d->parameters);
  char *params = trim(parameters), *args = trim(arguments);
  if (!*args) {
    args = NULL;
  }
  if (!*params) {
    params = NULL;
  }
  while (params) {
    char *parameter = split_argument(&params, ",");
    const char *tail = parameter;
    char name[64];
    if (!css_ident_read(&tail, name, sizeof name) || strncmp(name, "--", 2) ||
        !name[2]) {
      return 0;
    }
    char *initial = (char *)tail;
    char *type = split_argument(&initial, ":");
    char *arg = args ? split_argument(&args, ",") : initial;
    if (!arg || !*arg) {
      return 0;
    }
    char expanded[512];
    if (!resolve_vars(arg, expanded, sizeof expanded, depth + 1) ||
        (*type && !conforms(expanded, type))) {
      return 0;
    }
    css_variable(name, expanded);
  }
  if (args) {
    return 0;
  }
  return resolve_vars(d->value, result, 512, depth + 1) && conforms(result, d->type);
}

/* Substitute functions at token boundaries. Quoted text, URLs and nested
 * commas remain opaque. Failure invalidates only the consuming declaration. */
static int resolve_vars(const char *value, char *out, size_t cap, int depth) {
  if (depth > 16) {
    return 0;
  }
  if (!strchr(value, '(')) {
    if (strlen(value) >= cap) {
      return 0;
    }
    strcpy(out, value);
    return 1;
  }
  size_t used = 0;
  const char *cursor = value;
  while (*cursor) {
    CssLexeme token;
    css_token_next(&cursor, &token);
    if (token.kind != CSS_TOKEN_FUNCTION) {
      continue;
    }
    int variable = !strcasecmp(token.text, "var");
    if (!variable && strncmp(token.text, "--", 2)) {
      continue;
    }
    const char *end = css_component_end(cursor, ")");
    if (!*end || end - cursor >= 512 || token.truncated) {
      return 0;
    }
    size_t prefix = (size_t)(token.start - value);
    if (prefix >= cap - used) {
      return 0;
    }
    memcpy(out + used, value, prefix);
    used += prefix;
    char args[512], result[512];
    memcpy(args, cursor, (size_t)(end - cursor));
    args[end - cursor] = 0;
    if (variable) {
      char *rest = args;
      char *name = split_argument(&rest, ",");
      if (strncmp(name, "--", 2) || !name[2]) {
        return 0;
      }
      int index = find_var(name);
      const char *source = index < 0 ? (rest ? trim(rest) : NULL) : vars[index].value;
      if (!source || !resolve_vars(source, result, sizeof result, depth + 1)) {
        return 0;
      }
    } else {
      const CustomDefinition *d = definition(token.text, 1);
      if (!d) {
        return 0;
      }
      int mark = css_variables_mark();
      int ok = evaluate_function(d, args, result, depth);
      css_variables_rewind(mark);
      if (!ok) {
        return 0;
      }
    }
    size_t n = strlen(result);
    if (n >= cap - used) {
      return 0;
    }
    memcpy(out + used, result, n);
    used += n;
    value = cursor = end + 1;
  }
  if (strlen(value) >= cap - used) {
    return 0;
  }
  strcpy(out + used, value);
  return 1;
}

static int parse_length(const char *s, int *mode, int *value, int allow_auto,
                        int allow_percent) {
  char buf[256];
  char *q;

  snprintf(buf, sizeof buf, "%s", s);
  q = trim(buf);
  if (strcasecmp(q, "auto") == 0) {
    if (!allow_auto) {
      return 0;
    }
    *mode = STYLE_AUTO;
    *value = 0;
    return 1;
  }
  CssLength length;
  const char *cursor = q;
  /* A bare sum like "10px + 5px" is invalid CSS; math functions only. */
  if (strchr(cursor, '(')) {
    if (!numeric_length(cursor, &length)) {
      return 0;
    }
  } else {
    if (!read_term(&cursor, &length)) {
      return 0;
    }
    skip_spaces(&cursor);
    if (*cursor) {
      return 0;
    }
  }
  if (!isfinite(length.value) || length.value <= -32768.5 || length.value >= 32767.5) {
    return 0;
  }
  if (length.mode == STYLE_PERCENT) {
    if (!allow_percent) {
      return 0;
    }
    *mode = STYLE_PERCENT;
    *value = (int)(length.value < 0 ? length.value - 0.5 : length.value + 0.5);
    return *value >= -32768 && *value <= 32767;
  }
  *mode = STYLE_PX;
  *value = (int)(length.value < 0 ? length.value - 0.5 : length.value + 0.5);
  return *value >= -32768 && *value <= 32767;
}

int css_parse_length(const char *s, int *mode, int *value, int allow_auto,
                     int allow_percent) {
  return parse_length(s, mode, value, allow_auto, allow_percent);
}

/* Fractional lengths for line-height and letter-spacing: absolute units give
 * pixels, a percentage keeps its number for the caller to interpret. */
int css_parse_length_float(const char *s, int *mode, double *value, int allow_auto,
                           int allow_percent) {
  char buf[256];
  snprintf(buf, sizeof buf, "%s", s);
  char *q = trim(buf);
  if (strcasecmp(q, "auto") == 0) {
    if (!allow_auto) {
      return 0;
    }
    *mode = STYLE_AUTO;
    *value = 0;
    return 1;
  }
  CssLength length;
  const char *cursor = q;
  if (strchr(cursor, '(')) {
    if (!numeric_length(cursor, &length)) {
      return 0;
    }
  } else {
    if (!read_term(&cursor, &length)) {
      return 0;
    }
    skip_spaces(&cursor);
    if (*cursor) {
      return 0;
    }
  }
  if (!isfinite(length.value)) {
    return 0;
  }
  if (length.mode == STYLE_PERCENT && !allow_percent) {
    return 0;
  }
  if (length.value < -32768 || length.value > 32767) {
    return 0;
  }
  *mode = length.mode;
  *value = length.value;
  return 1;
}

static int flex_factor(const char *token, float *out) {
  char *end;
  float n = ascii_strtof(token, &end);
  if (end == token || *end || !isfinite(n) || n < 0) {
    return 0;
  }
  *out = n;
  return 1;
}

static int flex_basis(const char *token, int *mode, int *basis) {
  if (!strcasecmp(token, "content")) {
    *mode = STYLE_CONTENT;
    *basis = 0;
    return 1;
  }
  return parse_length(token, mode, basis, 1, 1) && *basis >= 0;
}

static int parse_flex(Style *style, const char *value) {
  char buf[512];
  CssToken tokens[4];
  char text[4][128];
  if (strlen(value) >= sizeof buf) {
    return 0;
  }
  strcpy(buf, value);
  int count = split_value_tokens(buf, tokens, 4);
  if (count < 1 || count > 3) {
    return 0;
  }
  for (int i = 0; i < count; i++) {
    if (!token_text(&tokens[i], text[i], sizeof text[i])) {
      return 0;
    }
  }
  float grow = 1, shrink = 1;
  int mode = STYLE_PX, basis = 0;
  if (count == 1 && strcasecmp(text[0], "none") == 0) {
    grow = 0;
    shrink = 0;
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(text[0], "auto") == 0) {
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(text[0], "initial") == 0) {
    grow = 0;
    mode = STYLE_AUTO;
  } else if (count == 1) {
    if (!flex_factor(text[0], &grow) && !flex_basis(text[0], &mode, &basis)) {
      return 0;
    }
  } else if (count == 2) {
    if (flex_factor(text[0], &grow)) {
      if (!flex_factor(text[1], &shrink) && !flex_basis(text[1], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(text[0], &mode, &basis) || !flex_factor(text[1], &grow)) {
      return 0;
    }
  } else {
    if (flex_factor(text[0], &grow)) {
      if (!flex_factor(text[1], &shrink) || !flex_basis(text[2], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(text[0], &mode, &basis) || !flex_factor(text[1], &grow) ||
               !flex_factor(text[2], &shrink)) {
      return 0;
    }
  }
  style->grow = grow;
  style->shrink = shrink;
  style->basis_mode = (unsigned char)mode;
  style->basis = (short)basis;
  style->flags |= STYLE_GROW | STYLE_SHRINK;
  return 1;
}

/* Split on whitespace outside parentheses and quotes so rgb(10 20 30) or
 * calc(2px + 1px) stays a single token. */
static int split_value_tokens(char *buffer, CssToken *tokens, int max) {
  int count = 0;
  int depth = 0;
  char quote = 0;
  const char *start = NULL;
  for (const char *s = buffer;; s++) {
    int boundary = !*s || (!quote && !depth && isspace((unsigned char)*s));
    if (!boundary) {
      if (!start) {
        start = s;
      }
      if (!quote && *s == '(') {
        depth++;
      } else if (!quote && *s == ')') {
        depth--;
      } else if (!quote && (*s == '\'' || *s == '"')) {
        quote = *s;
      } else if (quote && *s == quote) {
        quote = 0;
      }
      continue;
    }
    if (start) {
      if (count == max) {
        return 0;
      }
      tokens[count].start = start;
      tokens[count].length = (size_t)(s - start);
      count++;
      start = NULL;
    }
    if (!*s) {
      break;
    }
  }
  return count;
}

static int token_text(const CssToken *token, char *out, int cap) {
  if ((int)token->length >= cap) {
    return 0;
  }
  memcpy(out, token->start, token->length);
  out[token->length] = 0;
  return 1;
}

static int token_is(const CssToken *token, const char *text) {
  return strlen(text) == token->length &&
         !strncasecmp(token->start, text, token->length);
}

static int split_box(const char *value, int out[4]) {
  char buf[512];
  CssToken tokens[5];
  int n;

  snprintf(buf, sizeof buf, "%s", value);
  n = split_value_tokens(buf, tokens, 5);
  if (n < 1 || n > 4) {
    return 0;
  }
  {
    int vals[4];
    for (int i = 0; i < n; i++) {
      char token[128];
      int mode, v;
      if (!token_text(&tokens[i], token, sizeof token) ||
          !parse_length(token, &mode, &v, 0, 0) || mode != STYLE_PX) {
        return 0;
      }
      vals[i] = v;
    }
    if (n == 1) {
      out[0] = out[1] = out[2] = out[3] = vals[0];
    } else if (n == 2) {
      out[0] = out[2] = vals[0];
      out[1] = out[3] = vals[1];
    } else if (n == 3) {
      out[0] = vals[0];
      out[1] = out[3] = vals[1];
      out[2] = vals[2];
    } else {
      for (int i = 0; i < 4; i++) {
        out[i] = vals[i];
      }
    }
  }
  return 1;
}

static void inherit_fields(Style *style, const Style *from, unsigned flags) {
  style->flags = (style->flags & ~flags) | (from->flags & flags);
}

/* Properties a browser inherits. Only these respond to `unset` by taking the
 * parent value; everything else resets to its initial value. */
static int property_inherits(const char *p) {
  return !strcasecmp(p, "color") || !strcasecmp(p, "font-size") ||
         !strcasecmp(p, "font-family") || !strcasecmp(p, "font-weight") ||
         !strcasecmp(p, "font-style") || !strcasecmp(p, "line-height") ||
         !strcasecmp(p, "letter-spacing") || !strcasecmp(p, "text-align") ||
         !strcasecmp(p, "white-space") || !strcasecmp(p, "text-overflow") ||
         !strcasecmp(p, "cursor") || !strcasecmp(p, "pointer-events") ||
         !strcasecmp(p, "visibility") || !strcasecmp(p, "text-transform");
}

static int inherit_property(const char *p, Style *style, const Style *parent) {
  static const Style initial;
  const Style *from = parent ? parent : &initial;
  if (!strcasecmp(p, "width") || !strcasecmp(p, "height")) {
    if (!strcasecmp(p, "width")) {
      style->width = from->width;
      style->width_mode = from->width_mode;
      inherit_fields(style, from, STYLE_WIDTH);
    } else {
      style->height = from->height;
      style->height_mode = from->height_mode;
      inherit_fields(style, from, STYLE_HEIGHT);
    }
  } else if (!strcasecmp(p, "min-width")) {
    style->min_width = from->min_width;
    style->min_width_mode = from->min_width_mode;
    inherit_fields(style, from, STYLE_MIN_WIDTH);
  } else if (!strcasecmp(p, "max-width")) {
    style->max_width = from->max_width;
    style->max_width_mode = from->max_width_mode;
    inherit_fields(style, from, STYLE_MAX_WIDTH);
  } else if (!strcasecmp(p, "min-height")) {
    style->min_height = from->min_height;
    inherit_fields(style, from, STYLE_MIN_HEIGHT);
  } else if (!strcasecmp(p, "max-height")) {
    style->max_height = from->max_height;
    inherit_fields(style, from, STYLE_MAX_HEIGHT);
  } else if (!strcasecmp(p, "margin") || !strcasecmp(p, "padding")) {
    if (!strcasecmp(p, "margin")) {
      memcpy(style->margin, from->margin, sizeof style->margin);
      style->flags |= STYLE_MARGIN;
    } else {
      memcpy(style->padding, from->padding, sizeof style->padding);
      style->flags |= STYLE_PADDING;
    }
  } else if (!strncasecmp(p, "margin-", 7) || !strncasecmp(p, "padding-", 8)) {
    int padding = !strncasecmp(p, "padding-", 8);
    const char *side = p + (padding ? 8 : 7);
    int index = !strcasecmp(side, "top")      ? 0
                : !strcasecmp(side, "right")  ? 1
                : !strcasecmp(side, "bottom") ? 2
                : !strcasecmp(side, "left")   ? 3
                                              : -1;
    if (index < 0) {
      return 0;
    }
    if (padding) {
      style->padding[index] = from->padding[index];
      style->flags |= STYLE_PADDING;
    } else {
      style->margin[index] = from->margin[index];
      style->flags |= STYLE_MARGIN;
    }
  } else if (!strcasecmp(p, "color")) {
    inherit_fields(style, from, STYLE_COLOR);
    style->color = from->color;
  } else if (!strcasecmp(p, "background") || !strcasecmp(p, "background-color")) {
    style->bg = (from->flags & STYLE_BG) ? from->bg : STYLE_TRANSPARENT;
    style->flags |= STYLE_BG;
  } else if (!strcasecmp(p, "border-color")) {
    inherit_fields(style, from, STYLE_BORDER_COLOR);
    style->border_color = from->border_color;
  } else if (!strcasecmp(p, "font-size")) {
    inherit_fields(style, from, STYLE_SIZE);
    style->size = from->size;
  } else if (!strcasecmp(p, "font-family")) {
    inherit_fields(style, from, STYLE_FONT);
    style->font = from->font;
  } else if (!strcasecmp(p, "font-weight")) {
    inherit_fields(style, from, STYLE_WEIGHT);
    style->weight = from->weight;
  } else if (!strcasecmp(p, "font-style")) {
    inherit_fields(style, from, STYLE_ITALIC);
    style->italic = from->italic;
  } else if (!strcasecmp(p, "line-height")) {
    inherit_fields(style, from, STYLE_LINE_HEIGHT);
    style->line_height = from->line_height;
    style->line_height_relative = from->line_height_relative;
  } else if (!strcasecmp(p, "letter-spacing")) {
    inherit_fields(style, from, STYLE_LETTER_SPACING);
    style->letter_spacing = from->letter_spacing;
  } else if (!strcasecmp(p, "text-align")) {
    inherit_fields(style, from, STYLE_TEXT_ALIGN);
    style->text_align = from->text_align;
  } else if (!strcasecmp(p, "white-space")) {
    style->white_space = from->white_space;
  } else if (!strcasecmp(p, "text-overflow")) {
    style->text_overflow = from->text_overflow;
  } else if (!strcasecmp(p, "cursor")) {
    inherit_fields(style, from, STYLE_CURSOR);
    style->cursor = from->cursor;
  } else if (!strcasecmp(p, "visibility")) {
    style->visibility = from->visibility;
  } else if (!strcasecmp(p, "text-transform")) {
    style->text_transform = from->text_transform;
  } else if (!strcasecmp(p, "pointer-events")) {
    style->pointer_events = from->pointer_events;
  } else if (!strcasecmp(p, "opacity")) {
    style->opacity = from->opacity_set ? from->opacity : 1;
    style->opacity_set = 1;
  } else {
    return 0;
  }
  return 1;
}

/* `initial`, `unset` and `revert`: inherited properties take the parent
 * value, everything else resets to the initial style. Layout fields reset to
 * the zero style, which is how this engine expresses "auto" or "none". */
static int reset_property(const char *p, const char *v, Style *style,
                          const Style *parent) {
  static const Style initial;
  if (!strcasecmp(v, "unset") && property_inherits(p)) {
    return inherit_property(p, style, parent);
  }
  if (!strcasecmp(p, "width") || !strcasecmp(p, "height")) {
    unsigned flag = p[0] == 'w' ? STYLE_WIDTH : STYLE_HEIGHT;
    style->flags &= ~flag;
    if (p[0] == 'w') {
      style->width = 0;
      style->width_mode = STYLE_AUTO;
    } else {
      style->height = 0;
      style->height_mode = STYLE_AUTO;
    }
    return 1;
  }
  if (!strcasecmp(p, "min-width") || !strcasecmp(p, "max-width") ||
      !strcasecmp(p, "min-height") || !strcasecmp(p, "max-height")) {
    unsigned flag = !strcasecmp(p, "min-width")    ? STYLE_MIN_WIDTH
                    : !strcasecmp(p, "max-width")  ? STYLE_MAX_WIDTH
                    : !strcasecmp(p, "min-height") ? STYLE_MIN_HEIGHT
                                                   : STYLE_MAX_HEIGHT;
    style->flags &= ~flag;
    return 1;
  }
  if (!strcasecmp(p, "margin") || !strcasecmp(p, "padding")) {
    style->flags &=
        ~(unsigned)(!strcasecmp(p, "margin") ? STYLE_MARGIN : STYLE_PADDING);
    return 1;
  }
  if (!strcasecmp(p, "margin-top") || !strcasecmp(p, "margin-right") ||
      !strcasecmp(p, "margin-bottom") || !strcasecmp(p, "margin-left")) {
    int idx = !strcasecmp(p, "margin-top")      ? 0
              : !strcasecmp(p, "margin-right")  ? 1
              : !strcasecmp(p, "margin-bottom") ? 2
                                                : 3;
    style->flags &= ~(unsigned)STYLE_MARGIN;
    style->margin[idx] = 0;
    return 1;
  }
  if (!strcasecmp(p, "padding-top") || !strcasecmp(p, "padding-right") ||
      !strcasecmp(p, "padding-bottom") || !strcasecmp(p, "padding-left")) {
    int idx = !strcasecmp(p, "padding-top")      ? 0
              : !strcasecmp(p, "padding-right")  ? 1
              : !strcasecmp(p, "padding-bottom") ? 2
                                                 : 3;
    style->flags &= ~(unsigned)STYLE_PADDING;
    style->padding[idx] = 0;
    return 1;
  }
  if (!strcasecmp(p, "gap") || !strcasecmp(p, "row-gap") ||
      !strcasecmp(p, "column-gap")) {
    style->gap = 0;
    style->row_gap = 0;
    style->column_gap = 0;
    style->flags &= ~(unsigned)STYLE_GAP;
    return 1;
  }
  if (!strcasecmp(p, "display")) {
    style->display = STYLE_DISPLAY_DEFAULT;
    style->flags &= ~(unsigned)STYLE_DISPLAY;
    return 1;
  }
  if (!strcasecmp(p, "flex-grow") || !strcasecmp(p, "flex-shrink")) {
    style->grow = 0;
    style->shrink = 0;
    style->flags &= ~(unsigned)(STYLE_GROW | STYLE_SHRINK);
    return 1;
  }
  if (!strcasecmp(p, "flex-basis") || !strcasecmp(p, "flex") ||
      !strcasecmp(p, "flex-direction") || !strcasecmp(p, "flex-wrap") ||
      !strcasecmp(p, "flex-flow")) {
    style->wrap = FLEX_WRAP_NOWRAP;
  }
  if (!strcasecmp(p, "flex-basis") || !strcasecmp(p, "flex") ||
      !strcasecmp(p, "flex-direction")) {
    style->basis = 0;
    style->basis_mode = STYLE_AUTO;
    style->grow = 0;
    style->shrink = 0;
    style->direction = FLEX_ROW;
    style->flags &= ~(unsigned)(STYLE_GROW | STYLE_SHRINK | STYLE_DIRECTION);
    return 1;
  }
  if (!strcasecmp(p, "border-radius") || !strcasecmp(p, "border-width")) {
    style->radius = 0;
    style->border = 0;
    style->flags &= ~(unsigned)(STYLE_RADIUS | STYLE_BORDER);
    style->edge_width_set = 0;
    return 1;
  }
  if (!strcasecmp(p, "border")) {
    style->border = 0;
    style->edge_width_set = style->edge_color_set = 0;
    style->flags |= STYLE_BORDER;
    return 1;
  }
  if (!strcasecmp(p, "outline")) {
    style->outline = 0;
    style->flags |= STYLE_OUTLINE;
    return 1;
  }
  if (!strcasecmp(p, "outline-offset")) {
    style->outline_offset = 0;
    style->flags &= ~(unsigned)STYLE_OUTLINE_OFFSET;
    return 1;
  }
  if (!strcasecmp(p, "box-shadow")) {
    memset(&style->shadows, 0, sizeof style->shadows);
    style->flags |= STYLE_SHADOW;
    return 1;
  }
  if (!strcasecmp(p, "text-transform")) {
    style->text_transform = TEXT_TRANSFORM_NONE;
    return 1;
  }
  if (!strcasecmp(p, "visibility")) {
    style->visibility = VISIBILITY_VISIBLE;
    return 1;
  }
  if (!strcasecmp(p, "text-decoration")) {
    style->decoration = 0;
    style->decoration_set = 1;
    style->decoration_color = 0;
    return 1;
  }
  if (!strcasecmp(p, "accent-color")) {
    style->accent = 0;
    style->flags &= ~(unsigned)STYLE_ACCENT;
    return 1;
  }
  return inherit_property(p, style, &initial);
}

/* Grid alignment shares the flex align scale; grid defaults to stretch. */
static int grid_alignment(unsigned char *out, const char *value) {
  if (!strcasecmp(value, "stretch") || !strcasecmp(value, "normal")) {
    *out = ALIGN_STRETCH;
  } else if (!strcasecmp(value, "start") || !strcasecmp(value, "flex-start")) {
    *out = ALIGN_START;
  } else if (!strcasecmp(value, "center")) {
    *out = ALIGN_CENTER;
  } else if (!strcasecmp(value, "end") || !strcasecmp(value, "flex-end")) {
    *out = ALIGN_END;
  } else {
    return 0;
  }
  return 1;
}

static int apply_prop(const char *prop, const char *value, Style *style,
                      const Style *parent, const char *source, const char *scope) {
  char pbuf[64];
  char vbuf[512];
  char *p;
  char *v;

  snprintf(pbuf, sizeof pbuf, "%s", prop);
  p = trim(pbuf);
  if (p[0] == '-' && p[1] == '-') {
    return 1;
  }
  if (!resolve_vars(value, vbuf, sizeof vbuf, 0)) {
    return 0;
  }
  v = trim(vbuf);

  CssNumericContext image_context = {style->size > 0              ? style->size
                                     : parent && parent->size > 0 ? parent->size
                                                                  : 16,
                                     16, css_viewport_extent(0),
                                     css_viewport_extent(1)};
  int decoration_result = css_text_decoration_declaration(p, v, style, parent);
  if (decoration_result) {
    return decoration_result > 0;
  }
  int outline_result = css_outline_declaration(p, v, style, parent, &image_context);
  if (outline_result) {
    return outline_result > 0;
  }
  int shadow_result = css_shadow_declaration(p, v, style, parent, &image_context);
  if (shadow_result) {
    return shadow_result > 0;
  }
  int font_result = css_font_declaration(p, v, style, parent, &image_context,
                                         source && !strcmp(source, "supports"));
  if (font_result) {
    return font_result > 0;
  }
  int background_result = css_background_declaration(
      p, v, style, parent, &image_context, source && !strcmp(source, "supports"));
  if (background_result) {
    return background_result > 0;
  }
  int image_result = css_gradient_declaration(p, v, style, parent, &image_context,
                                              source && !strcmp(source, "supports"));
  if (image_result) {
    return image_result > 0;
  }

  int grid_result = css_grid_declaration(p, v, style, parent, &image_context,
                                         source && !strcmp(source, "supports"));
  if (grid_result) {
    return grid_result > 0;
  }

  int corner_result = css_corner_declaration(p, v, style, parent, &image_context);
  if (corner_result) {
    return corner_result > 0;
  }

  int border_result = css_border_declaration(p, v, style, parent, &image_context);
  if (border_result) {
    return border_result > 0;
  }

  Style writing = *style;
  int writing_result = css_writing_value(p, v, parent, &writing);
  if (writing_result) {
    /* The pre-pass resolves the final axes before mapping any declaration. */
    return writing_result > 0;
  }
  CssLogicalExpansion logical;
  int logical_result = css_logical_expand(p, v, style, &logical);
  if (logical_result) {
    if (logical_result < 0) {
      return 0;
    }
    Style mapped_parent;
    if (parent && !strcasecmp(v, "inherit")) {
      /* The physical height constraints currently accept absolute lengths. */
      if (!!parent->writing_mode != !!style->writing_mode &&
          ((!strcmp(logical.properties[0], "min-height") &&
            parent->min_width_mode == STYLE_PERCENT) ||
           (!strcmp(logical.properties[0], "max-height") &&
            parent->max_width_mode == STYLE_PERCENT))) {
        return 0;
      }
      css_logical_parent(parent, style, &mapped_parent);
      parent = &mapped_parent;
    }
    Style before = *style;
    for (unsigned i = 0; i < logical.count; i++) {
      if (!apply_prop(logical.properties[i], logical.values[i], style, parent, source,
                      scope)) {
        *style = before;
        return 0;
      }
    }
    return 1;
  }

  if ((p[0] == 'a' || p[0] == 'A' || p[0] == 't' || p[0] == 'T') &&
      css_motion_declaration(p, v, scope, &style->motion)) {
    return 1;
  }

  if ((!strcasecmp(v, "inherit") && inherit_property(p, style, parent)) ||
      ((!strcasecmp(v, "initial") || !strcasecmp(v, "unset") ||
        !strcasecmp(v, "revert")) &&
       reset_property(p, v, style, parent))) {
    return 1;
  }
  static const char *const edges[] = {"border-top", "border-right", "border-bottom",
                                      "border-left"};
  for (int side = 0; side < 4; side++) {
    size_t length = strlen(edges[side]);
    if (strncasecmp(p, edges[side], length)) {
      continue;
    }
    const char *suffix = p + length;
    if (*suffix && strcasecmp(suffix, "-width") && strcasecmp(suffix, "-color")) {
      continue;
    }
    unsigned bit = 1u << side;
    if (!strcasecmp(v, "initial") || !strcasecmp(v, "unset")) {
      if (strcasecmp(suffix, "-color")) {
        style->edge_width[side] = 0;
        style->edge_width_set |= bit;
      }
      if (strcasecmp(suffix, "-width")) {
        style->edge_color_set &= ~bit;
      }
      return 1;
    }
    if (!strcasecmp(v, "inherit")) {
      if (strcasecmp(suffix, "-color")) {
        style->edge_width[side] =
            parent ? (parent->edge_width_set & bit ? parent->edge_width[side]
                                                   : parent->border)
                   : 0;
        style->edge_width_set |= bit;
      }
      if (strcasecmp(suffix, "-width")) {
        style->edge_color[side] =
            parent ? (parent->edge_color_set & bit ? parent->edge_color[side]
                                                   : parent->border_color)
                   : 0;
        style->edge_color_set |= bit;
      }
      return 1;
    }
    Style edge = {0};
    const char *property = !*suffix                        ? "border"
                           : !strcasecmp(suffix, "-width") ? "border-width"
                                                           : "border-color";
    if (!apply_prop(property, v, &edge, parent, source, scope)) {
      return 0;
    }
    if (strcasecmp(suffix, "-color")) {
      style->edge_width[side] = edge.border;
      style->edge_width_set |= bit;
    }
    if (strcasecmp(suffix, "-width")) {
      if (edge.flags & STYLE_BORDER_COLOR) {
        style->edge_color[side] = edge.border_color;
        style->edge_color_set |= bit;
      } else {
        style->edge_color_set &= ~bit;
      }
    }
    return 1;
  }
  if (strcasecmp(p, "opacity") == 0) {
    double opacity;
    if (!strcasecmp(v, "inherit")) {
      opacity = parent && parent->opacity_set ? parent->opacity : 1;
    } else if (!strcasecmp(v, "initial") || !strcasecmp(v, "unset")) {
      opacity = 1;
    } else {
      char *end;
      opacity = ascii_strtod(v, &end);
      if (end == v || !isfinite(opacity)) {
        goto bad;
      }
      if (*end == '%') {
        opacity /= 100;
        end++;
      }
      if (*end) {
        goto bad;
      }
    }
    style->opacity = opacity < 0 ? 0 : opacity > 1 ? 1 : (float)opacity;
    style->opacity_set = 1;
  } else if (strcasecmp(p, "margin") == 0) {
    int vals[4];
    if (!split_box(v, vals)) {
      goto bad;
    }
    for (int i = 0; i < 4; i++) {
      style->margin[i] = (short)vals[i];
    }
    style->flags |= STYLE_MARGIN;
  } else if (strcasecmp(p, "padding") == 0) {
    int vals[4];
    if (!split_box(v, vals)) {
      goto bad;
    }
    for (int i = 0; i < 4; i++) {
      if (vals[i] < 0) {
        goto bad;
      }
      style->padding[i] = (short)vals[i];
    }
    style->flags |= STYLE_PADDING;
  } else if (strcasecmp(p, "margin-top") == 0 || strcasecmp(p, "margin-right") == 0 ||
             strcasecmp(p, "margin-bottom") == 0 || strcasecmp(p, "margin-left") == 0) {
    int mode, n;
    int idx = p[7] == 't' ? 0 : p[7] == 'r' ? 1 : p[7] == 'b' ? 2 : 3;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
      goto bad;
    }
    style->margin[idx] = (short)n;
    style->flags |= STYLE_MARGIN;
  } else if (strcasecmp(p, "padding-top") == 0 || strcasecmp(p, "padding-right") == 0 ||
             strcasecmp(p, "padding-bottom") == 0 ||
             strcasecmp(p, "padding-left") == 0) {
    int mode, n;
    int idx = p[8] == 't' ? 0 : p[8] == 'r' ? 1 : p[8] == 'b' ? 2 : 3;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0) {
      goto bad;
    }
    style->padding[idx] = (short)n;
    style->flags |= STYLE_PADDING;
  } else if (strcasecmp(p, "width") == 0 || strcasecmp(p, "height") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 1, 1)) {
      goto bad;
    }
    if (p[0] == 'w') {
      style->width_mode = (unsigned char)mode;
      style->width = (short)n;
      style->flags |= STYLE_WIDTH;
    } else {
      style->height_mode = (unsigned char)mode;
      style->height = (short)n;
      style->flags |= STYLE_HEIGHT;
    }
  } else if (strcasecmp(p, "background") == 0 ||
             strcasecmp(p, "background-color") == 0) {
    u32 c;
    unsigned alpha;
    if (strcasecmp(v, "none") == 0) {
      style->bg = STYLE_TRANSPARENT;
      style->flags |= STYLE_BG;
    } else {
      if (!css_color(v, style, parent, &c, &alpha)) {
        goto bad;
      }
      style->bg = style_background_color(c, alpha);
      style->flags |= STYLE_BG;
    }
    if (!strcasecmp(p, "background")) {
      style->background_gradient = NULL;
    }
  } else if (strcasecmp(p, "color") == 0) {
    u32 c;
    unsigned alpha;
    /* Text colors render as opaque RGB; alpha-carrying values are not
     * supported and their declaration is dropped. */
    if (!css_color(v, NULL, parent, &c, &alpha) || alpha != 255) {
      goto bad;
    }
    style->color = c;
    style->flags |= STYLE_COLOR;
  } else if (strcasecmp(p, "font-size") == 0) {
    /* em and percentages in font-size resolve against the parent size, not
     * the element's final font size; the list base returns afterwards. */
    int mode = 0, n = 0;
    double saved = em_base;
    double parent_base =
        parent && (parent->flags & STYLE_SIZE) && parent->size ? parent->size : 16;
    em_base = parent_base;
    int ok = parse_length(v, &mode, &n, 0, 1) && mode != STYLE_AUTO;
    double resolved = n;
    if (mode == STYLE_PERCENT) {
      resolved = parent_base * n / 100.0;
    }
    em_base = saved;
    if (!ok || resolved < 1 || resolved > 255) {
      goto bad;
    }
    style->size = (unsigned char)(resolved + 0.5);
    style->flags |= STYLE_SIZE;
  } else if (strcasecmp(p, "font-family") == 0) {
    if (!css_supports_font_family(v)) {
      goto bad;
    }
    if (!source || strcmp(source, "supports")) {
      css_font_family(style, v);
    }
  } else if (strcasecmp(p, "font-weight") == 0) {
    if (strcmp(v, "bold") == 0) {
      style->weight = 70;
      style->flags |= STYLE_WEIGHT;
    } else if (strcmp(v, "normal") == 0) {
      style->weight = 40;
      style->flags |= STYLE_WEIGHT;
    } else {
      char *end;
      long n = strtol(v, &end, 10);
      if (*end || n < 100 || n > 900) {
        goto bad;
      }
      style->weight = n / 10;
      style->flags |= STYLE_WEIGHT;
    }
  } else if (strcasecmp(p, "font-style") == 0) {
    if (strcmp(v, "italic") == 0 || strcmp(v, "oblique") == 0) {
      style->italic = 1;
      style->flags |= STYLE_ITALIC;
    } else if (strcmp(v, "normal") == 0) {
      style->italic = 0;
      style->flags |= STYLE_ITALIC;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "display") == 0) {
    if (strcasecmp(v, "block") == 0) {
      style->display = STYLE_DISPLAY_BLOCK;
    } else if (strcasecmp(v, "flex") == 0) {
      style->display = STYLE_DISPLAY_FLEX;
    } else if (strcasecmp(v, "none") == 0) {
      style->display = STYLE_DISPLAY_NONE;
    } else if (strcasecmp(v, "grid") == 0) {
      style->display = STYLE_DISPLAY_GRID;
    } else {
      goto bad;
    }
    style->flags |= STYLE_DISPLAY;
  } else if (strcasecmp(p, "flex-direction") == 0) {
    if (strcasecmp(v, "row") == 0) {
      style->direction = FLEX_ROW;
    } else if (strcasecmp(v, "column") == 0) {
      style->direction = FLEX_COLUMN;
    } else if (strcasecmp(v, "row-reverse") == 0) {
      style->direction = FLEX_ROW_REVERSE;
    } else if (strcasecmp(v, "column-reverse") == 0) {
      style->direction = FLEX_COLUMN_REVERSE;
    } else {
      goto bad;
    }
    style->flags |= STYLE_DIRECTION;
  } else if (strcasecmp(p, "flex-wrap") == 0) {
    if (strcasecmp(v, "nowrap") == 0 || strcasecmp(v, "initial") == 0) {
      style->wrap = FLEX_WRAP_NOWRAP;
    } else if (strcasecmp(v, "wrap") == 0) {
      style->wrap = FLEX_WRAP_WRAP;
    } else if (strcasecmp(v, "wrap-reverse") == 0) {
      style->wrap = FLEX_WRAP_REVERSE;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "flex-flow") == 0) {
    /* flex-flow = <flex-direction> || <flex-wrap>, in either order. */
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    int seen_direction = 0, seen_wrap = 0;
    if (count < 1 || count > 2) {
      goto bad;
    }
    for (int i = 0; i < count; i++) {
      char token[64];
      if (!token_text(&tokens[i], token, sizeof token)) {
        goto bad;
      }
      const char *directions[] = {"row", "column", "row-reverse", "column-reverse"};
      int matched = 0;
      for (int d = 0; d < 4; d++) {
        if (!strcasecmp(token, directions[d])) {
          style->direction = d == 0   ? FLEX_ROW
                             : d == 1 ? FLEX_COLUMN
                             : d == 2 ? FLEX_ROW_REVERSE
                                      : FLEX_COLUMN_REVERSE;
          style->flags |= STYLE_DIRECTION;
          seen_direction = 1;
          matched = 1;
          break;
        }
      }
      if (matched) {
        continue;
      }
      if (!strcasecmp(token, "nowrap") || !strcasecmp(token, "wrap") ||
          !strcasecmp(token, "wrap-reverse")) {
        if (seen_wrap) {
          goto bad;
        }
        Style saved = *style;
        if (!apply_prop("flex-wrap", token, style, parent, source, scope)) {
          *style = saved;
          goto bad;
        }
        seen_wrap = 1;
        continue;
      }
      goto bad;
    }
    (void)seen_direction;
  } else if (strcasecmp(p, "justify-content") == 0) {
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) {
      style->justify = JUSTIFY_START;
    } else if (strcasecmp(v, "center") == 0) {
      style->justify = JUSTIFY_CENTER;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->justify = JUSTIFY_END;
    } else if (strcasecmp(v, "space-between") == 0) {
      style->justify = JUSTIFY_SPACE_BETWEEN;
    } else if (strcasecmp(v, "space-around") == 0) {
      style->justify = JUSTIFY_SPACE_AROUND;
    } else if (strcasecmp(v, "space-evenly") == 0) {
      style->justify = JUSTIFY_SPACE_EVENLY;
    } else {
      goto bad;
    }
    style->flags |= STYLE_JUSTIFY;
  } else if (strcasecmp(p, "align-items") == 0) {
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) {
      style->align = ALIGN_START;
    } else if (strcasecmp(v, "center") == 0) {
      style->align = ALIGN_CENTER;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->align = ALIGN_END;
    } else if (strcasecmp(v, "stretch") == 0) {
      style->align = ALIGN_STRETCH;
    } else {
      goto bad;
    }
    style->flags |= STYLE_ALIGN;
  } else if (strcasecmp(p, "align-content") == 0) {
    /* Reuses the justify distribution values; zero stays the start default. */
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0 ||
        strcasecmp(v, "normal") == 0 || strcasecmp(v, "initial") == 0) {
      style->align_content = JUSTIFY_START;
    } else if (strcasecmp(v, "center") == 0) {
      style->align_content = JUSTIFY_CENTER;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->align_content = JUSTIFY_END;
    } else if (strcasecmp(v, "space-between") == 0) {
      style->align_content = JUSTIFY_SPACE_BETWEEN;
    } else if (strcasecmp(v, "space-around") == 0) {
      style->align_content = JUSTIFY_SPACE_AROUND;
    } else if (strcasecmp(v, "space-evenly") == 0) {
      style->align_content = JUSTIFY_SPACE_EVENLY;
    } else if (strcasecmp(v, "stretch") == 0) {
      style->align_content = JUSTIFY_START;
    } else {
      goto bad;
    }
    return 1;
  } else if (strcasecmp(p, "align-self") == 0) {
    if (strcasecmp(v, "auto") == 0 || strcasecmp(v, "initial") == 0) {
      style->align_self = ALIGN_SELF_AUTO;
      return 1;
    }
    Style saved = *style;
    if (apply_prop("align-items", v, style, parent, source, scope)) {
      style->align_self = style->align;
      style->align = saved.align;
      style->flags = saved.flags;
      return 1;
    }
    *style = saved;
    goto bad;
  } else if (strcasecmp(p, "order") == 0) {
    char *end;
    long n = strtol(v, &end, 10);
    if (*end || !isfinite((double)n) || n < -32768 || n > 32767) {
      goto bad;
    }
    style->order = (short)n;
  } else if (strcasecmp(p, "gap") == 0 || strcasecmp(p, "row-gap") == 0 ||
             strcasecmp(p, "column-gap") == 0) {
    int modes[2], vals[2];
    int sides = strcasecmp(p, "gap") == 0 ? 2 : 1;
    if (sides == 2) {
      char buf[512];
      CssToken tokens[3];
      snprintf(buf, sizeof buf, "%s", v);
      int count = split_value_tokens(buf, tokens, 3);
      if (count > 2) {
        goto bad;
      }
      for (int i = 0; i < count; i++) {
        char token[128];
        if (!token_text(&tokens[i], token, sizeof token) ||
            !parse_length(token, &modes[i], &vals[i], 1, 1)) {
          goto bad;
        }
      }
      if (count == 1) {
        modes[1] = modes[0];
        vals[1] = vals[0];
      }
    } else {
      if (!parse_length(v, &modes[0], &vals[0], 1, 1)) {
        goto bad;
      }
      modes[1] = modes[0];
      vals[1] = vals[0];
    }
    /* Only pixel gaps resolve in this engine's layout; percentages stay
     * unsupported and drop the declaration. */
    for (int i = 0; i < 2; i++) {
      if (modes[i] != STYLE_PX) {
        goto bad;
      }
    }
    if (sides == 1 && !strcasecmp(p, "row-gap")) {
      style->row_gap = (short)vals[0];
    } else if (sides == 1) {
      style->column_gap = (short)vals[0];
    } else {
      style->row_gap = (short)vals[0];
      style->column_gap = (short)vals[1];
    }
    style->gap = (short)vals[0];
    style->flags |= STYLE_GAP;
  } else if (strcasecmp(p, "min-width") == 0 || strcasecmp(p, "max-width") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 1) || n < 0) {
      goto bad;
    }
    if (p[1] == 'i') {
      style->min_width = (short)n;
      style->min_width_mode = (unsigned char)mode;
      style->flags |= STYLE_MIN_WIDTH;
    } else {
      style->max_width = (short)n;
      style->max_width_mode = (unsigned char)mode;
      style->flags |= STYLE_MAX_WIDTH;
    }
  } else if (!strcasecmp(p, "min-height") || !strcasecmp(p, "max-height")) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || n < 0) {
      goto bad;
    }
    if (p[1] == 'i') {
      style->min_height = (short)n;
      style->flags |= STYLE_MIN_HEIGHT;
    } else {
      style->max_height = (short)n;
      style->flags |= STYLE_MAX_HEIGHT;
    }
  } else if (!strcasecmp(p, "box-shadow")) {
    if (!css_shadows(v, &style->shadows, style, parent)) {
      goto bad;
    }
    style->flags |= STYLE_SHADOW;
  } else if (!strcasecmp(p, "accent-color")) {
    u32 color;
    unsigned alpha;
    /* Accent colors render as opaque RGB; alpha-carrying values are not
     * supported and their declaration is dropped. */
    if (!css_color(v, style, parent, &color, &alpha) || alpha != 255) {
      goto bad;
    }
    style->accent = color;
    style->flags |= STYLE_ACCENT;
  } else if (!strcasecmp(p, "overflow") || !strcasecmp(p, "overflow-x") ||
             !strcasecmp(p, "overflow-y")) {
    if (!overflow_parse(style, p, v)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "pointer-events")) {
    if (!strcasecmp(v, "auto") || !strcasecmp(v, "initial")) {
      style->pointer_events = 0;
    } else if (!strcasecmp(v, "none")) {
      style->pointer_events = 1;
    } else if (!strcasecmp(v, "inherit") || !strcasecmp(v, "unset")) {
      style->pointer_events = 2;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "cursor") == 0) {
    if (!strcmp(v, "auto") || !strcmp(v, "default")) {
      style->cursor = CURSOR_AUTO;
    } else if (!strcmp(v, "pointer")) {
      style->cursor = CURSOR_POINTER;
    } else if (!strcmp(v, "text")) {
      style->cursor = CURSOR_TEXT;
    } else if (!strcmp(v, "col-resize") || !strcmp(v, "ew-resize")) {
      style->cursor = CURSOR_COL_RESIZE;
    } else if (!strcmp(v, "none")) {
      style->cursor = CURSOR_NONE;
    } else if (!strcmp(v, "not-allowed")) {
      style->cursor = CURSOR_NOT_ALLOWED;
    } else {
      goto bad;
    }
    style->flags |= STYLE_CURSOR;
  } else if (strcasecmp(p, "flex-grow") == 0 || strcasecmp(p, "flex-shrink") == 0) {
    char *end;
    float n = ascii_strtof(v, &end);
    while (isspace((unsigned char)*end)) {
      end++;
    }
    if (end == v || *end || !isfinite(n) || n < 0) {
      goto bad;
    }
    if (p[5] == 'g') {
      style->grow = n;
      style->flags |= STYLE_GROW;
    } else {
      style->shrink = n;
      style->flags |= STYLE_SHRINK;
    }
  } else if (strcasecmp(p, "flex-basis") == 0) {
    int mode, n;
    if (!flex_basis(v, &mode, &n)) {
      goto bad;
    }
    style->basis_mode = (unsigned char)mode;
    style->basis = (short)n;
  } else if (strcasecmp(p, "flex") == 0) {
    if (!parse_flex(style, v)) {
      goto bad;
    }
  } else if (strcasecmp(p, "outline-offset") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
      goto bad;
    }
    style->outline_offset = (short)n;
    style->flags |= STYLE_OUTLINE_OFFSET;
  } else if (strcasecmp(p, "outline") == 0) {
    if (!strcmp(v, "none")) {
      style->outline = 0;
      style->flags |= STYLE_OUTLINE;
      return 1;
    }
    char value[512];
    snprintf(value, sizeof value, "%s", v);
    CssToken tokens[16];
    int count = split_value_tokens(value, tokens, 16);
    int width = -1;
    u32 color = 0;
    int has_color = 0;
    for (int i = 0; i < count; i++) {
      char part[128];
      int mode, n;
      if (!token_text(&tokens[i], part, sizeof part)) {
        goto bad;
      }
      if (token_is(&tokens[i], "solid")) {
        continue;
      }
      if (parse_length(part, &mode, &n, 0, 0) && mode == STYLE_PX && n >= 0 &&
          n <= 255) {
        width = n;
      } else {
        unsigned alpha;
        if (!css_color(part, style, parent, &color, &alpha) || alpha != 255) {
          goto bad;
        }
        has_color = 1;
      }
    }
    if (width < 0 || !has_color) {
      goto bad;
    }
    style->outline = (short)width;
    style->outline_color = color;
    style->flags |= STYLE_OUTLINE;
  } else if (strcasecmp(p, "appearance") == 0) {
    if (!strcmp(v, "auto")) {
      style->native_appearance = STYLE_NATIVE_AUTO;
    } else if (!strcmp(v, "none")) {
      style->native_appearance = STYLE_NATIVE_NONE;
    } else if (!strcmp(v, "-ziran-primary-button")) {
      style->native_appearance = STYLE_NATIVE_PRIMARY;
    } else if (!strcmp(v, "-ziran-flat-button")) {
      style->native_appearance = STYLE_NATIVE_FLAT;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "border-radius") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255) {
      goto bad;
    }
    style->radius = (unsigned char)n;
    style->flags |= STYLE_RADIUS;
  } else if (strcasecmp(p, "border-width") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255) {
      goto bad;
    }
    style->border = (unsigned char)n;
    style->flags |= STYLE_BORDER;
    style->edge_width_set = 0;
  } else if (strcasecmp(p, "border-color") == 0) {
    u32 c;
    unsigned alpha;
    /* Border colors render as opaque RGB; alpha-carrying values are not
     * supported and their declaration is dropped. */
    if (!css_color(v, style, parent, &c, &alpha) || alpha != 255) {
      goto bad;
    }
    style->border_color = c;
    style->flags |= STYLE_BORDER_COLOR;
    style->edge_color_set = 0;
  } else if (strcasecmp(p, "border") == 0) {
    char bbuf[512];
    CssToken tokens[8];
    int n;
    if (strcasecmp(v, "none") == 0) {
      style->edge_width_set = style->edge_color_set = 0;
      style->border = 0;
      style->flags |= STYLE_BORDER;
      return 1;
    }
    snprintf(bbuf, sizeof bbuf, "%s", v);
    n = split_value_tokens(bbuf, tokens, 8);
    for (int i = 0; i < n; i++) {
      int mode, w;
      u32 c;
      unsigned alpha;
      char tok[128];
      if (!token_text(&tokens[i], tok, sizeof tok)) {
        goto bad;
      }
      if (token_is(&tokens[i], "solid")) {
        continue;
      }
      if (parse_length(tok, &mode, &w, 0, 0) && mode == STYLE_PX) {
        if (w < 0 || w > 255) {
          goto bad;
        }
        style->border = (unsigned char)w;
        style->flags |= STYLE_BORDER;
      } else if (css_color(tok, style, parent, &c, &alpha) && alpha == 255) {
        style->border_color = c;
        style->flags |= STYLE_BORDER_COLOR;
      } else {
        goto bad;
      }
    }
    style->edge_width_set = style->edge_color_set = 0;
  } else if (strcasecmp(p, "box-sizing") == 0) {
    if (strcasecmp(v, "border-box") != 0) {
      goto bad;
    }
  } else if (strcasecmp(p, "position") == 0) {
    if (!strcasecmp(v, "static")) {
      style->position = POSITION_STATIC;
    } else if (!strcasecmp(v, "relative")) {
      style->position = POSITION_RELATIVE;
    } else if (!strcasecmp(v, "absolute")) {
      style->position = POSITION_ABSOLUTE;
    } else if (!strcasecmp(v, "fixed")) {
      style->position = POSITION_FIXED;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "top") || !strcasecmp(p, "right") ||
             !strcasecmp(p, "bottom") || !strcasecmp(p, "left")) {
    int side = !strcasecmp(p, "top")      ? 0
               : !strcasecmp(p, "right")  ? 1
               : !strcasecmp(p, "bottom") ? 2
                                          : 3;
    int mode, n;
    if (!parse_length(v, &mode, &n, 1, 1)) {
      goto bad;
    }
    style->inset[side] = (short)n;
    style->inset_mode[side] = (unsigned char)mode;
  } else if (!strcasecmp(p, "inset")) {
    int vals[4], modes[4];
    char buf[512];
    CssToken tokens[5];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 5);
    if (count < 1 || count > 4) {
      goto bad;
    }
    for (int i = 0; i < count; i++) {
      char token[128];
      if (!token_text(&tokens[i], token, sizeof token) ||
          !parse_length(token, &modes[i], &vals[i], 1, 1)) {
        goto bad;
      }
    }
    int order[4];
    if (count == 1) {
      order[0] = order[1] = order[2] = order[3] = 0;
    } else if (count == 2) {
      order[0] = order[2] = 0;
      order[1] = order[3] = 1;
    } else if (count == 3) {
      order[0] = 0;
      order[1] = order[3] = 1;
      order[2] = 2;
    } else {
      order[0] = 0;
      order[1] = 1;
      order[2] = 2;
      order[3] = 3;
    }
    for (int side = 0; side < 4; side++) {
      style->inset[side] = (short)vals[order[side]];
      style->inset_mode[side] = (unsigned char)modes[order[side]];
    }
  } else if (!strcasecmp(p, "z-index")) {
    if (!strcasecmp(v, "auto")) {
      style->z_index = 0;
      style->z_index_set = 0;
      return 1;
    }
    char *end;
    long n = strtol(v, &end, 10);
    if (*end || !isfinite((double)n) || n < -32768 || n > 32767) {
      goto bad;
    }
    style->z_index = (short)n;
    style->z_index_set = 1;
  } else if (!strcasecmp(p, "text-transform")) {
    if (!strcasecmp(v, "none") || !strcasecmp(v, "initial") ||
        !strcasecmp(v, "unset")) {
      style->text_transform = TEXT_TRANSFORM_NONE;
    } else if (!strcasecmp(v, "uppercase")) {
      style->text_transform = TEXT_TRANSFORM_UPPERCASE;
    } else if (!strcasecmp(v, "lowercase")) {
      style->text_transform = TEXT_TRANSFORM_LOWERCASE;
    } else if (!strcasecmp(v, "capitalize")) {
      style->text_transform = TEXT_TRANSFORM_CAPITALIZE;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "visibility")) {
    if (!strcasecmp(v, "visible") || !strcasecmp(v, "initial")) {
      style->visibility = VISIBILITY_VISIBLE;
    } else if (!strcasecmp(v, "hidden")) {
      style->visibility = VISIBILITY_HIDDEN;
    } else if (!strcasecmp(v, "unset")) {
      /* visibility inherits; unset takes the parent value. */
      style->visibility = parent ? parent->visibility : VISIBILITY_VISIBLE;
    } else if (!strcasecmp(v, "inherit")) {
      style->visibility = parent ? parent->visibility : VISIBILITY_VISIBLE;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "text-decoration")) {
    /* Supported lines: underline and line-through, with an optional color. */
    char buf[512];
    CssToken tokens[8];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 8);
    unsigned char decoration = 0;
    u32 color = 0;
    int has_color = 0;
    for (int i = 0; i < count; i++) {
      char token[64];
      if (!token_text(&tokens[i], token, sizeof token)) {
        goto bad;
      }
      if (!strcasecmp(token, "none") || !strcasecmp(token, "solid") ||
          !strcasecmp(token, "currentcolor")) {
        continue;
      }
      if (!strcasecmp(token, "underline")) {
        decoration |= DECORATION_UNDERLINE;
        continue;
      }
      if (!strcasecmp(token, "line-through")) {
        decoration |= DECORATION_LINE_THROUGH;
        continue;
      }
      unsigned alpha;
      if (css_color(token, style, parent, &color, &alpha) && alpha == 255) {
        has_color = 1;
        continue;
      }
      goto bad;
    }
    if (strcasecmp(v, "none") != 0 || has_color) {
      style->decoration = decoration;
      style->decoration_set = 1;
      if (has_color) {
        style->decoration_color = color;
      }
    } else {
      style->decoration = 0;
      style->decoration_set = 1;
    }
  } else if (!strcasecmp(p, "grid-template-columns") ||
             !strcasecmp(p, "grid-template-rows")) {
    const struct CssGridTracks *tracks = css_grid_intern(v, &image_context);
    if (!tracks) {
      goto bad;
    }
    if (strcasecmp(p, "grid-template-columns") == 0) {
      style->grid_columns = tracks;
    } else {
      style->grid_rows = tracks;
    }
  } else if (!strcasecmp(p, "grid-column") || !strcasecmp(p, "grid-row")) {
    /* <start> / <end>: 1-based line numbers; a plain number spans one cell. */
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    short *lines =
        strcasecmp(p, "grid-column") == 0 ? style->grid_column : style->grid_row;
    if (count == 1) {
      char token[64];
      if (!token_text(&tokens[0], token, sizeof token)) {
        goto bad;
      }
      char *end;
      long value = strtol(token, &end, 10);
      if (*end || value < 1 || value > 1000) {
        goto bad;
      }
      lines[0] = (short)value;
      lines[1] = 0;
    } else if (count == 3 && token_is(&tokens[1], "/")) {
      char start_text[64], end_text[64];
      if (!token_text(&tokens[0], start_text, sizeof start_text) ||
          !token_text(&tokens[2], end_text, sizeof end_text)) {
        goto bad;
      }
      char *end;
      long start = strtol(start_text, &end, 10);
      if (*end || start < 1 || start > 1000) {
        goto bad;
      }
      long span = 1;
      if (!strcasecmp(end_text, "span")) {
        goto bad;
      }
      long stop = strtol(end_text, &end, 10);
      if (*end || stop < start || stop > 1001) {
        goto bad;
      }
      span = stop - start;
      lines[0] = (short)start;
      lines[1] = (short)span;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "justify-items")) {
    if (grid_alignment(&style->justify_items, v)) {
      return 1;
    }
    goto bad;
  } else if (!strcasecmp(p, "justify-self")) {
    unsigned char value;
    if (!grid_alignment(&value, v)) {
      goto bad;
    }
    style->justify_self = value;
    return 1;
  } else if (!strcasecmp(p, "place-items")) {
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    if (count < 1 || count > 2) {
      goto bad;
    }
    char align_text[64], justify_text[64];
    if (!token_text(&tokens[0], align_text, sizeof align_text)) {
      goto bad;
    }
    if (count == 2) {
      if (!token_text(&tokens[1], justify_text, sizeof justify_text)) {
        goto bad;
      }
    } else {
      snprintf(justify_text, sizeof justify_text, "%s", align_text);
    }
    unsigned char value;
    if (!grid_alignment(&value, justify_text)) {
      goto bad;
    }
    Style saved = *style;
    if (!apply_prop("align-items", align_text, style, parent, source, scope)) {
      *style = saved;
      goto bad;
    }
    style->justify_items = value + 1;
    return 1;
  } else {
    return css_text_property(p, v, style);
  }
  return 1;
bad:
  (void)source;
  return 0;
}

int css_supports_declaration(const char *name, const char *value) {
  char text[CSS_MAX_DECLS];
  if (!name || !value || strlen(name) >= sizeof((CssDeclaration *)0)->name ||
      strlen(value) >= sizeof((CssDeclaration *)0)->value) {
    return 0;
  }
  int variable;
  if (!css_supports_value_valid(value, &variable)) {
    return 0;
  }
  snprintf(text, sizeof text, "%s:%s", name, value);
  const char *cursor = text;
  CssDeclaration declaration, extra;
  if (!css_declaration(&cursor, &declaration) || css_declaration(&cursor, &extra) ||
      strcasecmp(declaration.name, name)) {
    return 0;
  }
  if (name[0] == '-' && name[1] == '-' && name[2]) {
    return 1;
  }
  Style style = {0};
  double saved = em_base;
  em_base = 16;
  /* A syntactically valid var() is checked after substitution at computed-value
   * time. Query the property's initial value without resolving any variables. */
  if (css_property_grammar(name, variable ? "initial" : declaration.value)) {
    em_base = saved;
    return 1;
  }
  int result = apply_prop(name, variable ? "initial" : declaration.value, &style, NULL,
                          "supports", NULL);
  em_base = saved;
  return result;
}

/* Resolve the list's final font size first so em lengths resolve the way a
 * browser computes them, independent of declaration order. Important
 * declarations win, then source order. */
static void prepare_em_base(const char *decls, const Style *style,
                            const Style *parent) {
  CssDeclaration scan;
  const char *cursor = decls;
  double reference = em_reference(style, parent), selected = reference;
  int chosen = 0, chosen_important = 0;
  CssNumericContext ctx = {reference, 16, css_viewport_extent(0),
                           css_viewport_extent(1)};
  while (css_declaration(&cursor, &scan)) {
    if ((strcasecmp(scan.name, "font-size") && strcasecmp(scan.name, "font")) ||
        (chosen && chosen_important > scan.important)) {
      continue;
    }
    Style font = *style;
    if (css_font_declaration(scan.name, scan.value, &font, parent, &ctx, 1) > 0) {
      selected = font.size;
      chosen = 1;
      chosen_important = scan.important;
    }
  }
  em_base = selected;
}

void css_writing_declarations(const char *text, Style *style, const Style *parent,
                              int important) {
  CssDeclaration declaration;
  while (css_declaration(&text, &declaration)) {
    if (declaration.important != important ||
        (strcasecmp(declaration.name, "writing-mode") &&
         strcasecmp(declaration.name, "direction"))) {
      continue;
    }
    char value[512];
    if (!resolve_vars(declaration.value, value, sizeof value, 0)) {
      continue;
    }
    css_writing_value(declaration.name, trim(value), parent, style);
  }
}

void css_color_declarations(const char *text, Style *style, const Style *parent,
                            int important) {
  CssDeclaration declaration;
  while (css_declaration(&text, &declaration)) {
    if (declaration.important == important && !strcasecmp(declaration.name, "color")) {
      Style before = *style;
      if (!apply_prop(declaration.name, declaration.value, style, parent, "color",
                      NULL)) {
        *style = before;
      }
    }
  }
}

void css_declarations(const char *decls, Style *style, const Style *parent,
                      const char *source, int important, const char *scope) {
  if (important && !strchr(decls, '!')) {
    return;
  }
  prepare_em_base(decls, style, parent);
  CssDeclaration decl;
  while (css_declaration(&decls, &decl)) {
    if (decl.important != important) {
      continue;
    }
    Style before = *style;
    Style candidate = *style;
    Style *target = !strcasecmp(decl.name, "color") ? &candidate : style;
    if (!apply_prop(decl.name, decl.value, target, parent, source, scope)) {
      *style = before;
    } else if (important) {
      style->animation_important |= css_motion_properties(decl.name);
    }
  }
}

uint64_t css_keyframe_declarations(const char *text, Style *style, const Style *parent,
                                   const char *scope) {
  uint64_t mask = 0;
  CssDeclaration decl;
  prepare_em_base(text, style, parent);
  while (css_declaration(&text, &decl)) {
    if (decl.important) {
      continue;
    }
    uint64_t properties = css_motion_properties(decl.name);
    if (!properties && strcasecmp(decl.name, "animation-timing-function")) {
      continue;
    }
    Style before = *style;
    if (apply_prop(decl.name, decl.value, style, parent, "keyframes", scope)) {
      mask |= properties;
    } else {
      *style = before;
    }
  }
  return mask;
}
