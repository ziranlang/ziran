/* The declarations of a style attribute or a rule: values in the form that a program
 * reads, shorthands taken apart into their longhands and put together again. */
#include "dom_css_names.h"

enum { CSS_VALUE = 512, MAX_PARTS = 19 };

/* A longhand, or a shorthand that isn't taken apart. PENDING is the shorthand that
 * gives the longhand its value once the variables in it, all that VALUE says, are
 * known. */
typedef struct {
  char *name, *value;
  const Shorthand *pending, *whole; /* WHOLE is a shorthand that NAME is */
  int important;
} Declaration;

typedef struct {
  Declaration *items;
  size_t count, room;
} Declarations;

/* A part of a value between spaces, or a comma or slash on its own. */
typedef struct {
  const char *at;
  size_t length;
} Piece;

static const Shorthand *shorthand_named(const char *name) {
  for (size_t i = 0; i < sizeof shorthands / sizeof *shorthands; i++) {
    if (!strcmp(shorthands[i].name, name)) {
      return &shorthands[i];
    }
  }
  return NULL;
}

/* The initial value of a longhand, or NULL for a name that is none. */
static const char *find_initial(const char *name, char value[64]) {
  size_t length = strlen(name);
  for (const char *at = css_initial; *at; at += strcspn(at, ";") + 1) {
    if (!strncmp(at, name, length) && at[length] == ':') {
      at += length + 1;
      snprintf(value, 64, "%.*s", (int)strcspn(at, ";"), at);
      return value;
    }
  }
  return NULL;
}

/* The answers to the last questions about properties. */
typedef struct {
  char name[56], initial[64];
  int known, inherits;
} Property;

static int style_inherits(const char *);

static const Property *property_facts(const char *name) {
  static _Thread_local Property *properties; /* 512 by hash, then one for the rest */
  if (!properties && !(properties = calloc(513, sizeof *properties))) {
    zx_error("out of memory");
  }
  unsigned hash = 0;
  size_t length = strlen(name);
  for (size_t i = 0; i < length; i++) {
    hash = hash * 31 + (unsigned char)name[i];
  }
  Property *p = length < sizeof p->name ? &properties[(hash ^ hash >> 9) % 512]
                                        : &properties[512];
  if (p == &properties[512] || strcmp(p->name, name) || !*p->name) {
    snprintf(p->name, sizeof p->name, "%s", name);
    p->known = find_initial(name, p->initial) != NULL;
    p->inherits = style_inherits(name);
  }
  return p;
}

static const char *initial_value(const char *name, char value[64]) {
  const Property *p = property_facts(name);
  return p->known ? strcpy(value, p->initial) : NULL;
}

static int custom_name(const char *name) {
  return name[0] == '-' && name[1] == '-' && name[2];
}

static char *css_copy(const char *text) {
  char *copy = strdup(text);
  if (!copy) {
    zx_error("out of memory");
  }
  return copy;
}

static void declarations_free(Declarations *list) {
  for (size_t i = 0; i < list->count; i++) {
    free(list->items[i].name);
    free(list->items[i].value);
  }
  free(list->items);
  *list = (Declarations){0};
}

static Declaration *declaration_named(const Declarations *list, const char *name) {
  for (size_t i = 0; i < list->count; i++) {
    if (!strcmp(list->items[i].name, name)) {
      return &list->items[i];
    }
  }
  return NULL;
}

static int declaration_remove(Declarations *list, const char *name) {
  Declaration *old = declaration_named(list, name);
  if (!old) {
    return 0;
  }
  free(old->name);
  free(old->value);
  size_t after = list->count - (size_t)(old - list->items) - 1;
  memmove(old, old + 1, after * sizeof *old);
  list->count--;
  return 1;
}

static void declaration_add(Declarations *list, const char *name, const char *value,
                            int important) {
  if (list->count == list->room) {
    size_t room = list->room ? list->room * 2 : 8;
    Declaration *items = realloc(list->items, room * sizeof *items);
    if (!items) {
      zx_error("out of memory");
    }
    list->items = items;
    list->room = room;
  }
  list->items[list->count++] = (Declaration){css_copy(name), css_copy(value), NULL,
                                             shorthand_named(name), important};
}

/* The value of a property in its normal form. */

static int css_blank(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static int css_wide(const char *value) {
  return !strcasecmp(value, "inherit") || !strcasecmp(value, "initial") ||
         !strcasecmp(value, "unset") || !strcasecmp(value, "revert") ||
         !strcasecmp(value, "revert-layer");
}

/* Whether names in the value of this property are the program's own. */
static int own_words(const char *name) {
  return token_in("anchor-name anchor-scope animation-name container-name "
                  "counter-increment counter-reset counter-set font-family "
                  "font-palette grid-column-end grid-column-start grid-row-end "
                  "grid-row-start grid-template-areas grid-template-columns "
                  "grid-template-rows list-style-type position-anchor quotes "
                  "scroll-timeline-name timeline-scope transition-property "
                  "view-timeline-name view-transition-class view-transition-name "
                  "will-change content",
                  name);
}

static const char *closing(const char *open, const char *end) {
  int depth = 0;
  char quote = 0;
  for (const char *p = open; p < end; p++) {
    if (*p == '\\' && p + 1 < end) {
      p++;
    } else if (quote) {
      quote = *p == quote ? 0 : quote;
    } else if (*p == '"' || *p == '\'') {
      quote = *p;
    } else if (*p == '(') {
      depth++;
    } else if (*p == ')' && !--depth) {
      return p;
    }
  }
  return end;
}

/* Writes a character as UTF-8. */
static size_t letter_bytes(unsigned code, char bytes[8]) {
  if (!code || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) {
    code = 0xFFFD;
  }
  size_t length = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
  static const unsigned char marks[] = {0, 0, 0xC0, 0xE0, 0xF0};
  for (size_t i = length; i-- > 0; code >>= 6) {
    bytes[i] = (char)(i ? 0x80 | (code & 0x3F) : marks[length] | code);
  }
  return length;
}

static const char *normal_string(ComputedText *out, const char *at, const char *end,
                                 int family) {
  char quote = *at++;
  const char *start = at;
  char letter[8];
  int word = at < end && (isalpha((unsigned char)*at) || *at == '_');
  for (; at < end && *at != quote; at++) {
    word &= isalnum((unsigned char)*at) || *at == '_' || *at == '-';
    at += *at == '\\' && at + 1 < end;
  }
  if (family && word) {
    computed_append(out, start, (size_t)(at - start));
    return at + (at < end);
  }
  computed_put(out, "\"");
  for (const char *p = start; p < at; p++) {
    if (*p == '\\' && p + 1 < at && isxdigit((unsigned char)p[1])) {
      unsigned code = 0;
      int digits = 0;
      for (; digits < 6 && p + 1 < at && isxdigit((unsigned char)p[1]); digits++) {
        char c = *++p;
        code =
            code * 16 + (unsigned)(isdigit((unsigned char)c) ? c - '0' : (c | 32) - 87);
      }
      p += p + 1 < at && css_blank(p[1]);
      size_t length = letter_bytes(code, letter);
      computed_append(out, letter, length);
    } else if (*p == '\\' && p + 1 < at) {
      int needs = p[1] == '"' || p[1] == '\\';
      computed_append(out, needs ? p : p + 1, needs ? 2 : 1);
      p++;
    } else {
      computed_append(out, *p == '"' ? "\\\"" : p, *p == '"' ? 2 : 1);
    }
  }
  computed_put(out, "\"");
  return at + (at < end);
}

static int css_number_starts(const char *at, const char *end) {
  at += at < end && (*at == '+' || *at == '-');
  at += at < end && *at == '.';
  return at < end && isdigit((unsigned char)*at);
}

static void lower_append(ComputedText *out, const char *at, size_t length) {
  for (size_t i = 0; i < length; i++) {
    char c = (char)tolower((unsigned char)at[i]);
    computed_append(out, &c, 1);
  }
}

/* The unit that a bare 0 gets among the arguments of this function. */
static const char *zero_of(const char *function) {
  return token_in("translate translatex translatey translatez translate3d "
                  "perspective blur inset circle ellipse polygon drop-shadow",
                  function)
             ? "px"
         : token_in("rotate rotatex rotatey rotatez skew skewx skewy hue-rotate",
                    function)
             ? "deg"
             : "";
}

static void normal_text(ComputedText *out, const char *at, const char *end,
                        const char *zero, int own);
static void normal_shadows(char *, size_t);

static const char *normal_function(ComputedText *out, const char *at, size_t length,
                                   const char *end, int own) {
  static const char *const spelled[] = {
      "translateX", "translateY", "translateZ", "scaleX", "scaleY", "scaleZ",
      "rotateX",    "rotateY",    "rotateZ",    "skewX",  "skewY"};
  const char *open = at + length, *close = closing(open, end);
  char name[64] = "", color[64];
  if (length < sizeof name) {
    memcpy(name, at, length);
    name[length] = 0;
  }
  for (char *c = name; *c && !custom_name(name); c++) {
    *c = (char)tolower((unsigned char)*c);
  }
  const char *after = close + (close < end);
  if (token_in("rgb rgba hsl hsla hwb", name) &&
      computed_color_token(at, (size_t)(after - at), color, sizeof color)) {
    computed_put(out, color);
    return after;
  }
  const char *zero = zero_of(name);
  for (size_t i = 0; i < sizeof spelled / sizeof *spelled; i++) {
    if (!strcasecmp(spelled[i], name)) {
      strcpy(name, spelled[i]);
    }
  }
  computed_put(out, name);
  computed_put(out, "(");
  const char *inside = open + 1;
  if (!strcmp(name, "url")) {
    while (inside < close && css_blank(*inside)) {
      inside++;
    }
    const char *last = close;
    while (last > inside && css_blank(last[-1])) {
      last--;
    }
    if (inside < last && (*inside == '"' || *inside == '\'')) {
      normal_string(out, inside, last, 0);
    } else {
      computed_put(out, "\"");
      computed_append(out, inside, (size_t)(last - inside));
      computed_put(out, "\"");
    }
  } else if (!strcmp(name, "drop-shadow")) {
    char shadow[CSS_VALUE] = "";
    ComputedText text = {shadow, sizeof shadow, 0};
    normal_text(&text, inside, close, zero, own);
    normal_shadows(shadow, sizeof shadow);
    computed_put(out, shadow);
  } else {
    normal_text(out, inside, close, zero, own || !strcmp(name, "var"));
    if (!strcmp(name, "steps") && computed_ends_with(out->text, ", end")) {
      out->length -= 5;
      out->text[out->length] = 0;
    }
  }
  computed_put(out, ")");
  return after;
}

/* Writes the text of a value: one space between its parts, words in small letters
 * unless they are the program's OWN, and ZERO as the unit of a bare 0. */
static void normal_text(ComputedText *out, const char *at, const char *end,
                        const char *zero, int own) {
  int gap = 0;
  while (at < end) {
    char c = *at;
    if (css_blank(c)) {
      gap = 1;
      at++;
      continue;
    }
    if (c == ',' || c == '/' || c == '*') {
      computed_put(out, c == ',' ? "," : c == '/' ? " /" : " *");
      gap = 1;
      at++;
      continue;
    }
    if (gap && out->length && out->text[out->length - 1] != '(') {
      computed_put(out, " ");
    }
    gap = 0;
    if (c == '"' || c == '\'') {
      at = normal_string(out, at, end, own == 2);
      continue;
    }
    const char *start = at;
    while (at < end && !css_blank(*at) && !strchr(",/*()\"'", *at)) {
      at += *at == '\\' && at + 1 < end ? 2 : 1;
    }
    size_t length = (size_t)(at - start);
    char color[64], *unit;
    if (at < end && *at == '(') {
      at = normal_function(out, start, length, end, own);
    } else if (!length) {
      computed_append(out, at++, 1);
    } else if (css_number_starts(start, at)) {
      double number = ascii_strtod(start, &unit);
      char text[48];
      computed_number(text, sizeof text, number == 0 ? 0 : number);
      computed_put(out, text);
      if (unit < at) {
        lower_append(out, unit, (size_t)(at - unit));
      } else if (number == 0) {
        computed_put(out, zero);
      }
    } else if (c == '#' && computed_color_token(start, length, color, sizeof color)) {
      computed_put(out, color);
    } else if (own) {
      computed_append(out, start, length);
    } else {
      lower_append(out, start, length);
    }
  }
}

/* Each shadow as the color, the lengths and `inset`. */
static void normal_shadows(char *value, size_t size) {
  char text[CSS_VALUE], rest[CSS_VALUE] = "", color[128] = "";
  ComputedText out = {text, sizeof text, 0}, lengths = {rest, sizeof rest, 0};
  int inset = 0;
  text[0] = 0;
  size_t at = 0, length;
  do {
    length = computed_token(value, &at);
    if (!length || value[at] == ',') {
      if (*color) {
        computed_put(&out, color);
      }
      computed_put(&out, *color && lengths.length ? " " : "");
      computed_put(&out, rest);
      computed_put(&out, inset ? " inset" : "");
      computed_put(&out, length ? ", " : "");
      *color = *rest = 0;
      lengths.length = 0;
      inset = 0;
    } else if (computed_token_is(value + at, length, "inset")) {
      inset = 1;
    } else if (!css_number_starts(value + at, value + at + length) &&
               strncmp(value + at, "calc", 4)) {
      snprintf(color, sizeof color, "%.*s", (int)length, value + at);
    } else {
      computed_put(&lengths, lengths.length ? " " : "");
      computed_append(&lengths, value + at, length);
    }
    at += length;
  } while (length);
  snprintf(value, size, "%s", text);
}

static size_t css_pieces(const char *text, Piece *pieces, size_t room) {
  const char *end = text + strlen(text);
  size_t count = 0;
  while (count < room) {
    while (css_blank(*text)) {
      text++;
    }
    if (!*text) {
      break;
    }
    const char *start = text;
    if (*text == ',' || *text == '/') {
      text++;
    } else {
      while (*text && !css_blank(*text) && *text != ',' && *text != '/') {
        if (*text == '(') {
          text = closing(text, end);
        } else if (*text == '"' || *text == '\'') {
          char quote = *text++;
          while (*text && *text != quote) {
            text += *text == '\\' && text[1] ? 2 : 1;
          }
        } else if (*text == '\\' && text[1]) {
          text++;
        }
        text += *text != 0;
      }
    }
    pieces[count++] = (Piece){start, (size_t)(text - start)};
  }
  return count;
}

static int piece_is(Piece piece, const char *word) {
  return computed_token_is(piece.at, piece.length, word);
}

/* A position of one word or length gets its second part. */
static void normal_position(char *value, size_t size) {
  Piece pieces[2];
  if (css_pieces(value, pieces, 2) != 1 || css_wide(value) ||
      !strncmp(value, "var(", 4)) {
    return;
  }
  int vertical = token_in("top bottom", value);
  char text[CSS_VALUE];
  snprintf(text, sizeof text, "%s%s%s", vertical ? "center " : "", value,
           vertical ? "" : " center");
  snprintf(value, size, "%s", text);
}

/* Each counter with its number. */
static void normal_counters(char value[CSS_VALUE], const char *number) {
  Piece pieces[32];
  char text[CSS_VALUE] = "";
  ComputedText out = {text, sizeof text, 0};
  size_t count = css_pieces(value, pieces, 32);
  if (!count || css_wide(value) || piece_is(pieces[0], "none") || strchr(value, '(')) {
    return;
  }
  for (size_t i = 0; i < count; i++) {
    int counts = css_number_starts(pieces[i].at, pieces[i].at + pieces[i].length),
        next =
            i + 1 < count && css_number_starts(pieces[i + 1].at,
                                               pieces[i + 1].at + pieces[i + 1].length);
    computed_put(&out, i ? " " : "");
    computed_append(&out, pieces[i].at, pieces[i].length);
    computed_put(&out, counts || next ? "" : number);
  }
  strcpy(value, text);
}

/* Properties of one length or a few, and what else they take. */
static const struct {
  const char *names, *words;
  int percent, negative, count; /* PERCENT is 2 without lengths, -1 without numbers */
} lengths[] = {
    {"margin-top margin-right margin-bottom margin-left margin-block-start "
     "margin-block-end margin-inline-start margin-inline-end top right bottom left "
     "inset-block-start inset-block-end inset-inline-start inset-inline-end",
     "auto", 1, 1, 1},
    {"padding-top padding-right padding-bottom padding-left padding-block-start "
     "padding-block-end padding-inline-start padding-inline-end shape-margin",
     "", 1, 0, 1},
    {"width height min-width min-height inline-size block-size min-inline-size "
     "min-block-size",
     "auto min-content max-content fit-content stretch -webkit-fill-available "
     "-webkit-fit-content",
     1, 0, 1},
    {"max-width max-height max-inline-size max-block-size",
     "none min-content max-content fit-content stretch -webkit-fill-available "
     "-webkit-fit-content",
     1, 0, 1},
    {"border-top-width border-right-width border-bottom-width border-left-width "
     "border-block-start-width border-block-end-width border-inline-start-width "
     "border-inline-end-width outline-width column-rule-width row-rule-width",
     "thin medium thick", 0, 0, 1},
    {"border-top-left-radius border-top-right-radius border-bottom-left-radius "
     "border-bottom-right-radius border-start-start-radius border-start-end-radius "
     "border-end-start-radius border-end-end-radius",
     "", 1, 0, 2},
    {"font-size",
     "xx-small x-small small medium large x-large xx-large xxx-large smaller larger "
     "math",
     1, 0, 1},
    {"letter-spacing word-spacing", "normal", 1, 1, 1},
    {"text-indent", "hanging each-line", 1, 1, 3},
    {"column-gap row-gap", "normal", 1, 0, 1},
    {"flex-basis",
     "auto content min-content max-content fit-content stretch -webkit-fill-available",
     1, 0, 1},
    {"column-width column-height", "auto", 0, 0, 1},
    {"text-decoration-thickness", "auto from-font", 1, 1, 1},
    {"text-underline-offset", "auto", 1, 1, 1},
    {"outline-offset scroll-margin-top scroll-margin-right scroll-margin-bottom "
     "scroll-margin-left",
     "", 0, 1, 1},
    {"scroll-padding-top scroll-padding-right scroll-padding-bottom "
     "scroll-padding-left",
     "auto", 1, 0, 1},
    {"perspective", "none", 0, 0, 1},
    {"-webkit-border-horizontal-spacing -webkit-border-vertical-spacing", "", 0, 0, 1},
    {"transform-origin", "left center right top bottom", 1, 1, 3},
    {"object-position perspective-origin", "left center right top bottom", 1, 1, 4},
    {"font-stretch",
     "normal ultra-condensed extra-condensed condensed semi-condensed semi-expanded "
     "expanded extra-expanded ultra-expanded",
     2, 0, 1},
    {"touch-action",
     "auto none manipulation pan-x pan-y pan-left pan-right pan-up pan-down pinch-zoom",
     -1, 0, 3},
    {"outline-style", "auto none dotted dashed solid double groove ridge inset outset",
     -1, 0, 1}};

static int length_piece(Piece piece, int percent, int negative) {
  static const char *const units =
      "px em rem ex rex ch rch cap rcap ic ric lh rlh vw vh vi vb vmin vmax svw svh "
      "svi "
      "svb svmin svmax lvw lvh lvi lvb lvmin lvmax dvw dvh dvi dvb dvmin dvmax cqw cqh "
      "cqi cqb cqmin cqmax cm mm q in pt pc";
  char text[CSS_VALUE], *unit;
  if (piece.length >= sizeof text || percent < 0) {
    return 0;
  }
  snprintf(text, sizeof text, "%.*s", (int)piece.length, piece.at);
  if (!css_number_starts(text, text + piece.length)) {
    static const char *const functions[] = {"calc(", "min(", "max(", "clamp(", "env("};
    for (size_t i = 0; i < sizeof functions / sizeof *functions; i++) {
      if (!strncasecmp(text, functions[i], strlen(functions[i])) &&
          text[piece.length - 1] == ')') {
        return 1;
      }
    }
    return 0;
  }
  double number = ascii_strtod(text, &unit);
  for (char *c = unit; *c; c++) {
    *c = (char)tolower((unsigned char)*c);
  }
  return (number >= 0 || negative) &&
         (*unit ? (percent && !strcmp(unit, "%")) ||
                      (percent < 2 && token_in(units, unit))
                : number == 0);
}

/* The entry with this number in a list; the last ones start again from the first. */
static void list_entry(const char *value, size_t number, char entry[CSS_VALUE]) {
  Piece pieces[64];
  size_t count = css_pieces(value, pieces, 64), entries = 1, at = 0;
  for (size_t i = 0; i < count; i++) {
    entries += piece_is(pieces[i], ",");
  }
  number %= entries;
  for (size_t i = 0; number && i < count; i++) {
    at = piece_is(pieces[i], ",") && number-- ? i + 1 : at;
  }
  size_t end = at;
  while (end < count && !piece_is(pieces[end], ",")) {
    end++;
  }
  *entry = 0;
  if (end > at) {
    snprintf(entry, CSS_VALUE, "%.*s",
             (int)(pieces[end - 1].at + pieces[end - 1].length - pieces[at].at),
             pieces[at].at);
  }
}

static size_t list_length(const char *value) {
  Piece pieces[64];
  size_t count = css_pieces(value, pieces, 64), entries = 1;
  for (size_t i = 0; i < count; i++) {
    entries += piece_is(pieces[i], ",");
  }
  return entries;
}

/* Whether VALUE is a number, a name and `span`, in any order. */
static int grid_line(const char *value) {
  Piece pieces[4];
  size_t count = css_pieces(value, pieces, 4);
  int numbers = 0, names = 0, spans = 0;
  for (size_t i = 0; i < count; i++) {
    char *end = NULL;
    long number = strtol(pieces[i].at, &end, 10);
    int whole = end == pieces[i].at + pieces[i].length && number;
    int name = !whole && !css_number_starts(pieces[i].at, value + strlen(value)) &&
               (isalpha((unsigned char)*pieces[i].at) || strchr("_-\\", *pieces[i].at));
    numbers += whole;
    spans += name && piece_is(pieces[i], "span");
    names += name && !piece_is(pieces[i], "span");
    if (!whole && !name) {
      return 0;
    }
  }
  return numbers < 2 && names < 2 && spans < 2 && numbers + names;
}

/* Whether a list of columns or rows has only sizes, names and functions. */
static int grid_tracks(const char *name, const char *value) {
  static const char *const functions[] = {"repeat(", "minmax(", "fit-content("};
  Piece pieces[64];
  int named = 0;
  if (!token_in("grid-template-columns grid-template-rows grid-auto-columns "
                "grid-auto-rows",
                name)) {
    return 0;
  }
  size_t count = css_pieces(value, pieces, 64);
  for (size_t i = 0; i < count; i++) {
    Piece p = pieces[i];
    char *end;
    int known = named || *p.at == '[' || length_piece(p, 1, 0) || piece_is(p, "auto") ||
                piece_is(p, "min-content") || piece_is(p, "max-content") ||
                (count == 1 && piece_is(p, "none"));
    for (size_t k = 0; k < sizeof functions / sizeof *functions; k++) {
      known |= !strncmp(p.at, functions[k], strlen(functions[k]));
    }
    if (*p.at == '[' || named) {
      named = p.at[p.length - 1] != ']';
    } else if (!known && css_number_starts(p.at, p.at + p.length)) {
      ascii_strtod(p.at, &end);
      known = end + 2 == p.at + p.length && !strncmp(end, "fr", 2);
    }
    if (!known) {
      return 0;
    }
  }
  return count > 0;
}

/* Whether a longhand takes a value in its normal form. */
static int css_accepts(const char *name, const char *value) {
  if (!strcmp(name, "-webkit-mask-position-x")) {
    name = "background-position-x";
  } else if (!strcmp(name, "-webkit-mask-position-y")) {
    name = "background-position-y";
  }
  Piece pieces[5];
  size_t row = 0, rows = sizeof lengths / sizeof *lengths;
  while (row < rows && !token_in(lengths[row].names, name)) {
    row++;
  }
  if (css_wide(value) || (!strncmp(name, "grid-", 5) && grid_tracks(name, value)) ||
      (!strcmp(name, "animation-duration") && !strcmp(value, "auto")) ||
      (!strcmp(name, "font-style") && !strncmp(value, "oblique ", 8) &&
       computed_ends_with(value, "deg")) ||
      (token_in("grid-row-start grid-row-end grid-column-start grid-column-end",
                name) &&
       grid_line(value))) {
    return 1;
  }
  if (token_in("background-position-x background-position-y background-size "
               "background-repeat background-attachment background-origin "
               "background-clip",
               name) &&
      list_length(value) > 1) {
    char entry[CSS_VALUE];
    for (size_t i = 0; i < list_length(value); i++) {
      list_entry(value, i, entry);
      if (!css_accepts(name, entry)) {
        return 0;
      }
    }
    return 1;
  }
  size_t count = row < rows ? css_pieces(value, pieces, 5) : 0;
  int fits = count && count <= (size_t)lengths[row].count;
  for (size_t i = 0; fits && i < count; i++) {
    char word[64];
    snprintf(word, sizeof word, "%.*s", (int)pieces[i].length, pieces[i].at);
    fits = token_in(lengths[row].words, word) ||
           length_piece(pieces[i], lengths[row].percent, lengths[row].negative);
  }
  return fits || (row == rows && css_supports_declaration(name, value));
}

static int takes_lengths(const char *name) {
  for (size_t i = 0; i < sizeof lengths / sizeof *lengths; i++) {
    if (token_in(lengths[i].names, name)) {
      return 1;
    }
  }
  return token_in("background-position-x background-position-y background-size "
                  "box-shadow text-shadow mask-position mask-size "
                  "scroll-snap-coordinate -webkit-text-stroke-width grid-auto-columns "
                  "grid-auto-rows grid-template-columns grid-template-rows translate "
                  "offset-distance",
                  name);
}

static void css_normal(const char *name, const char *text, size_t length,
                       char value[CSS_VALUE]) {
  const char *end = text + length;
  while (text < end && css_blank(*text)) {
    text++;
  }
  while (end > text && css_blank(end[-1])) {
    end--;
  }
  ComputedText out = {value, CSS_VALUE, 0};
  *value = 0;
  if (custom_name(name)) {
    computed_append(&out, text, (size_t)(end - text));
    return;
  }
  const char *zero = takes_lengths(name) ? "px" : "";
  int own = !strcmp(name, "font-family") ? 2 : own_words(name);
  normal_text(&out, text, end, zero, own);
  if (token_in("box-shadow text-shadow", name)) {
    normal_shadows(value, CSS_VALUE);
  } else if (token_in("object-position perspective-origin transform-origin", name)) {
    normal_position(value, CSS_VALUE);
  } else if (!strcmp(name, "opacity") && computed_ends_with(value, "%")) {
    computed_number(value, CSS_VALUE, ascii_strtod(value, NULL) / 100);
  } else if (token_in("counter-reset counter-set counter-increment", name)) {
    normal_counters(value, strcmp(name, "counter-increment") ? " 0" : " 1");
  } else if (!strcmp(name, "background-size") &&
             css_number_starts(value, value + out.length) && !strchr(value, ' ') &&
             !strchr(value, ',')) {
    computed_put(&out, " auto");
  }
}

/* Taking a shorthand apart. */

static void put_part(Declarations *out, const char *name, const char *text,
                     size_t length, int important) {
  char value[CSS_VALUE];
  css_normal(name, text, length, value);
  declaration_add(out, name, value, important);
}

static void put_text(Declarations *out, const char *name, const char *text,
                     int important) {
  put_part(out, name, text, strlen(text), important);
}

static void put_initial(Declarations *out, const char *name, int important) {
  char value[64];
  initial_value(name, value);
  declaration_add(out, name, value, important);
}

/* The longhands of a shorthand, one after the other. */
static size_t part_names(const Shorthand *shorthand, char names[MAX_PARTS][64]) {
  size_t count = 0;
  for (const char *at = shorthand->parts; *at && count < MAX_PARTS;) {
    size_t length = strcspn(at, " ");
    snprintf(names[count++], 64, "%.*s", (int)length, at);
    at += length + (at[length] == ' ');
  }
  return count;
}

static int piece_supports(const char *name, Piece piece) {
  char text[CSS_VALUE];
  if (piece.length >= sizeof text) {
    return 0;
  }
  css_normal(name, piece.at, piece.length, text);
  return css_accepts(name, text);
}

static int is_initial(const char *name, const char *value) {
  char initial[64];
  return initial_value(name, initial) && !strcmp(initial, value);
}

/* Gives each piece to the first longhand that takes it. */
static int split_any(const Shorthand *shorthand, const Piece *pieces, size_t count,
                     char names[MAX_PARTS][64], size_t parts, Piece *found) {
  int backwards = !strcmp(shorthand->name, "list-style");
  for (size_t i = 0; i < count; i++) {
    size_t to = parts;
    for (size_t k = 0; k < parts && to == parts; k++) {
      size_t j = backwards ? parts - 1 - k : k;
      if (!found[j].at && piece_supports(names[j], pieces[i])) {
        to = j;
      }
    }
    if (to == parts) {
      return 0;
    }
    found[to] = pieces[i];
  }
  return 1;
}

/* What an omitted grid line is: the name that the line before it has, or auto. */
static Piece other_line(Piece line) {
  int name = line.length && !css_number_starts(line.at, line.at + line.length) &&
             !memchr(line.at, ' ', line.length) && !piece_is(line, "auto");
  return name ? line : (Piece){"auto", 4};
}

static int split_lines(const char *value, char names[MAX_PARTS][64], size_t parts,
                       Declarations *out, int important) {
  Piece lines[4] = {{0}};
  size_t count = 0;
  for (const char *at = value; count < parts; at++) {
    size_t length = strcspn(at, "/");
    lines[count++] = (Piece){at, length};
    at += length;
    if (!*at) {
      break;
    }
  }
  for (size_t i = 0; i < count; i++) {
    while (lines[i].length && css_blank(*lines[i].at)) {
      lines[i].at++;
      lines[i].length--;
    }
    while (lines[i].length && css_blank(lines[i].at[lines[i].length - 1])) {
      lines[i].length--;
    }
  }
  for (size_t i = count; i < parts; i++) {
    lines[i] = other_line(lines[parts == 4 && i == 3 ? 1 : 0]);
  }
  for (size_t i = 0; i < parts; i++) {
    put_part(out, names[i], lines[i].at, lines[i].length, important);
  }
  return 1;
}

static int split_radius(const Piece *pieces, size_t count, char names[MAX_PARTS][64],
                        Declarations *out, int important) {
  size_t slash = 0;
  while (slash < count && !piece_is(pieces[slash], "/")) {
    slash++;
  }
  size_t second = slash < count ? count - slash - 1 : 0;
  if (!slash || slash > 4 || second > 4 || (slash < count && !second)) {
    return 0;
  }
  for (size_t i = 0; i < 4; i++) {
    size_t a = i < slash ? i : i == 3 && slash > 1 ? 1 : 0;
    size_t b = i < second ? i : i == 3 && second > 1 ? 1 : 0;
    char one[CSS_VALUE], two[CSS_VALUE], both[CSS_VALUE * 2 + 1];
    css_normal(names[i], pieces[a].at, pieces[a].length, one);
    Piece other = second ? pieces[slash + 1 + b] : pieces[a];
    css_normal(names[i], other.at, other.length, two);
    snprintf(both, sizeof both, "%s %s", one, two);
    declaration_add(out, names[i], strcmp(one, two) ? both : one, important);
  }
  return 1;
}

static int split_flex(const Piece *pieces, size_t count, Declarations *out,
                      int important) {
  Piece grow = {"1", 1}, shrink = {"1", 1}, basis = {"0%", 2};
  int numbers = 0, based = 0;
  if (count == 1 && piece_is(pieces[0], "none")) {
    grow = shrink = (Piece){"0", 1};
    basis = (Piece){"auto", 4};
    count = 0;
  }
  for (size_t i = 0; i < count; i++) {
    if (numbers < 2 && piece_supports("flex-grow", pieces[i])) {
      *(numbers++ ? &shrink : &grow) = pieces[i];
    } else if (!based++) {
      basis = pieces[i];
    }
  }
  put_part(out, "flex-grow", grow.at, grow.length, important);
  put_part(out, "flex-shrink", shrink.at, shrink.length, important);
  put_part(out, "flex-basis", basis.at, basis.length, important);
  return 1;
}

/* Splits a position into the parts for x and y. */
static void split_position(const Piece *pieces, size_t count, char x[128],
                           char y[128]) {
#define TEXT(I) (int)pieces[I].length, pieces[I].at
  if (count == 1) {
    int vertical = piece_is(pieces[0], "top") || piece_is(pieces[0], "bottom");
    snprintf(vertical ? y : x, 128, "%.*s", TEXT(0));
    strcpy(vertical ? x : y, "center");
  } else if (count == 2) {
    int turned = piece_is(pieces[0], "top") || piece_is(pieces[0], "bottom") ||
                 piece_is(pieces[1], "left") || piece_is(pieces[1], "right");
    snprintf(turned ? y : x, 128, "%.*s", TEXT(0));
    snprintf(turned ? x : y, 128, "%.*s", TEXT(1));
  } else {
    size_t first = css_number_starts(pieces[1].at, pieces[1].at + pieces[1].length) + 1;
    int turned = piece_is(pieces[0], "top") || piece_is(pieces[0], "bottom");
    for (size_t from = 0; from < count; from = first, first = count) {
      snprintf((from != 0) != turned ? y : x, 128, "%.*s",
               (int)(pieces[first - 1].at + pieces[first - 1].length - pieces[from].at),
               pieces[from].at);
    }
  }
#undef TEXT
}

static void add_layer(char *all, const char *text) {
  size_t used = strlen(all);
  snprintf(all + used, CSS_VALUE - used, "%s%s", used ? ", " : "", text);
}

static int split_background(const Piece *pieces, size_t count,
                            char names[MAX_PARTS][64], Declarations *out,
                            int important) {
  enum { IMAGE, X, Y, SIZE, REPEAT, ATTACHMENT, ORIGIN, CLIP, COLOR, PARTS };

  char all[PARTS][CSS_VALUE] = {{0}};
  for (size_t at = 0; at <= count; at++) {
    size_t end = at;
    while (end < count && !piece_is(pieces[end], ",")) {
      end++;
    }
    char layer[PARTS][128];
    for (int k = 0; k < PARTS; k++) {
      initial_value(names[k], layer[k]);
    }
    Piece place[4];
    int given[PARTS] = {0};
    size_t placed = 0, boxes = 0, repeats = 0, sizes = 0;
    int after_slash = 0;
    for (size_t i = at; i < end; i++) {
      char text[CSS_VALUE], *to = NULL;
      css_normal("background-image", pieces[i].at, pieces[i].length, text);
      if (strlen(text) >= 128 || at == end) {
        return 0;
      }
      if (piece_is(pieces[i], "/")) {
        after_slash = 1;
        continue;
      }
      if (after_slash && sizes < 2 && piece_supports("background-size", pieces[i])) {
        to = layer[SIZE];
        if (sizes++) {
          strncat(to, " ", 127 - strlen(to));
          strncat(to, text, 127 - strlen(to));
          continue;
        }
      } else if (piece_supports("background-image", pieces[i])) {
        to = layer[IMAGE];
      } else if (piece_supports("background-repeat", pieces[i])) {
        to = layer[REPEAT];
        if (repeats++) {
          strncat(to, " ", 127 - strlen(to));
          strncat(to, text, 127 - strlen(to));
          continue;
        }
      } else if (piece_supports("background-attachment", pieces[i])) {
        to = layer[ATTACHMENT];
      } else if (piece_supports("background-origin", pieces[i])) {
        if (!boxes++) {
          strcpy(layer[ORIGIN], text);
        }
        to = layer[CLIP];
      } else if (end == count && piece_supports("background-color", pieces[i])) {
        to = layer[COLOR];
      } else if (placed < 4) {
        place[placed++] = pieces[i];
        continue;
      } else {
        return 0;
      }
      strcpy(to, text);
      given[(to - layer[0]) / 128] = 1;
      given[ORIGIN] |= given[CLIP];
    }
    if (placed) {
      split_position(place, placed, layer[X], layer[Y]);
    }
    for (int k = 0; k < PARTS && at == 0 && end == count; k++) {
      if (!given[k] && !(placed && (k == X || k == Y))) {
        strcpy(layer[k], "initial"); /* as browsers write what isn't there */
      }
    }
    for (int k = 0; k < PARTS; k++) {
      char text[CSS_VALUE];
      css_normal(names[k], layer[k], strlen(layer[k]), text);
      if (k == COLOR) {
        strcpy(all[k], text);
      } else {
        add_layer(all[k], text);
      }
    }
    at = end;
  }
  for (int k = 0; k < PARTS; k++) {
    declaration_add(out, names[k], all[k], important);
  }
  return 1;
}

static int split_font(const char *value, const Piece *pieces, size_t count,
                      char names[MAX_PARTS][64], size_t parts, Declarations *out,
                      int important) {
  static const char *const leading[] = {"font-style", "font-variant-caps",
                                        "font-weight", "font-stretch"};
  Piece found[4] = {{0}}, line = {0};
  size_t i = 0;
  for (; i < count && !piece_supports("font-size", pieces[i]); i++) {
    int fits = piece_is(pieces[i], "normal");
    for (int k = 0; k < 4 && !fits; k++) {
      if (!found[k].at && piece_supports(leading[k], pieces[i])) {
        found[k] = pieces[i];
        fits = 1;
      }
    }
    if (!fits) {
      return 0;
    }
  }
  if (i + 1 >= count) {
    return 0; /* a font of the system */
  }
  Piece size = pieces[i++];
  if (piece_is(pieces[i], "/") && i + 2 < count) {
    line = pieces[i + 1];
    i += 2;
  }
  for (size_t k = 0; k < parts; k++) {
    Piece part = {0};
    for (int m = 0; m < 4; m++) {
      if (!strcmp(names[k], leading[m])) {
        part = found[m];
      }
    }
    part = !strcmp(names[k], "font-size")     ? size
           : !strcmp(names[k], "line-height") ? line
           : !strcmp(names[k], "font-family")
               ? (Piece){pieces[i].at, strlen(value) - (size_t)(pieces[i].at - value)}
               : part;
    if (part.at) {
      put_part(out, names[k], part.at, part.length, important);
    } else {
      put_initial(out, names[k], important);
    }
  }
  return 1;
}

static int split_layers(const Shorthand *shorthand, const Piece *pieces, size_t count,
                        char names[MAX_PARTS][64], size_t parts, Declarations *out,
                        int important) {
  char all[MAX_PARTS][CSS_VALUE] = {{0}};
  for (size_t at = 0; at <= count; at++) {
    size_t end = at;
    while (end < count && !piece_is(pieces[end], ",")) {
      end++;
    }
    Piece found[MAX_PARTS] = {{0}};
    size_t tried = !strcmp(shorthand->name, "animation") ? 8 : parts;
    if (at == end ||
        !split_any(shorthand, pieces + at, end - at, names, tried, found)) {
      return 0;
    }
    for (size_t k = 0; k < parts; k++) {
      char text[CSS_VALUE];
      if (found[k].at) {
        css_normal(names[k], found[k].at, found[k].length, text);
      } else {
        initial_value(names[k], text);
      }
      add_layer(all[k], !strcmp(names[k], "animation-duration") && !found[k].at ? "auto"
                                                                                : text);
    }
    at = end;
  }
  for (size_t k = 0; k < parts; k++) {
    declaration_add(out, names[k], all[k], important);
  }
  return 1;
}

/* border-image: source slice / width / outset repeat */
static int split_border_image(const char *value, const Piece *pieces, size_t count,
                              char names[MAX_PARTS][64], Declarations *out,
                              int important) {
  char text[5][CSS_VALUE] = {{0}};
  int part = 1;
  for (size_t i = 0; i < count; i++) {
    int number = css_number_starts(pieces[i].at, pieces[i].at + pieces[i].length);
    if (piece_is(pieces[i], "/")) {
      if (++part > 3) {
        return 0;
      }
      continue;
    }
    int to = number || piece_is(pieces[i], "fill") || piece_is(pieces[i], "auto") ? part
             : piece_supports("border-image-repeat", pieces[i])                   ? 4
             : piece_supports("border-image-source", pieces[i])                   ? 0
                                                                                  : -1;
    if (to < 0) {
      return 0;
    }
    size_t used = strlen(text[to]);
    snprintf(text[to] + used, CSS_VALUE - used, "%s%.*s", used ? " " : "",
             (int)pieces[i].length, pieces[i].at);
  }
  (void)value;
  for (int k = 0; k < 5; k++) {
    if (*text[k]) {
      put_text(out, names[k], text[k], important);
    } else {
      put_initial(out, names[k], important);
    }
  }
  return 1;
}

static const struct {
  const char *name, *collapse, *wrap;
} spaces[] = {
    {"normal", "collapse", "wrap"},          {"nowrap", "collapse", "nowrap"},
    {"pre", "preserve", "nowrap"},           {"pre-wrap", "preserve", "wrap"},
    {"pre-line", "preserve-breaks", "wrap"}, {"break-spaces", "break-spaces", "wrap"}};

#include "dom_style_groups.h"

/* Puts the longhands of a shorthand into OUT. Returns 0 if the shorthand can't be taken
 * apart. */
static int split_shorthand(const Shorthand *shorthand, const char *value,
                           Declarations *out, int important) {
  char names[MAX_PARTS][64];
  size_t parts = part_names(shorthand, names);
  Piece pieces[64], found[MAX_PARTS] = {{0}};
  if (strstr(value, "var(")) {
    for (size_t i = 0; i < parts; i++) {
      declaration_add(out, names[i], value, important);
      out->items[out->count - 1].pending = shorthand;
    }
    return 1;
  }
  size_t count = css_pieces(value, pieces, 64);
  char word[16] = "";
  if (count == 1 && pieces[0].length < sizeof word) {
    snprintf(word, sizeof word, "%.*s", (int)pieces[0].length, pieces[0].at);
  }
  if (css_wide(word)) {
    for (size_t i = 0; i < parts; i++) {
      put_text(out, names[i], word, important);
    }
    return 1;
  }
  switch (shorthand->kind) {
  case SHORT_GROUP:
    return split_group(shorthand->name, value, pieces, count, names, parts, out,
                       important);
  case SHORT_BREAK:
    if (!token_in("auto avoid", word) &&
        (!strcmp(names[0], "break-inside") || !token_in("always left right", word))) {
      return 0;
    }
    put_text(out, names[0], !strcmp(word, "always") ? "page" : word, important);
    return 1;
  case SHORT_SIDES:
  case SHORT_PAIR:
    if (!count || count > parts) {
      return 0;
    }
    for (size_t i = 0; i < parts; i++) {
      size_t from = i < count ? i : i == 3 && count > 1 ? 1 : 0;
      put_part(out, names[i], pieces[from].at, pieces[from].length, important);
    }
    return 1;
  case SHORT_ANY:
    if (!split_any(shorthand, pieces, count, names, parts, found)) {
      return 0;
    }
    for (size_t i = 0; i < parts; i++) {
      if (found[i].at) {
        put_part(out, names[i], found[i].at, found[i].length, important);
      } else {
        put_initial(out, names[i], important);
      }
    }
    return 1;
  case SHORT_BORDER: {
    char some[MAX_PARTS][64];
    size_t sides = parts == 6 ? 2 : 4;
    strcpy(some[0], "border-top-width");
    strcpy(some[1], "border-top-style");
    strcpy(some[2], "border-top-color");
    if (!split_any(shorthand, pieces, count, some, 3, found)) {
      return 0;
    }
    for (size_t i = 0; i < parts; i++) {
      Piece part = i < sides * 3 ? found[i / sides] : (Piece){0};
      if (part.at) {
        put_part(out, names[i], part.at, part.length, important);
      } else {
        put_initial(out, names[i], important);
      }
    }
    return 1;
  }
  case SHORT_BORDER_IMAGE:
    return split_border_image(value, pieces, count, names, out, important);
  case SHORT_LAYERS:
    return split_layers(shorthand, pieces, count, names, parts, out, important);
  case SHORT_LINES:
    return split_lines(value, names, parts, out, important);
  case SHORT_RADIUS:
    return split_radius(pieces, count, names, out, important);
  case SHORT_FLEX:
    return split_flex(pieces, count, out, important);
  case SHORT_BACKGROUND:
    return split_background(pieces, count, names, out, important);
  case SHORT_POSITION: {
    char x[128] = "", y[128] = "";
    if (!count || count > 4 || strchr(value, ',')) {
      return 0;
    }
    split_position(pieces, count, x, y);
    put_text(out, names[0], x, important);
    put_text(out, names[1], y, important);
    return 1;
  }
  case SHORT_FONT:
    return split_font(value, pieces, count, names, parts, out, important);
  case SHORT_SPACE:
    for (size_t i = 0; i < sizeof spaces / sizeof *spaces; i++) {
      if (!strcasecmp(word, spaces[i].name)) {
        put_text(out, names[0], spaces[i].collapse, important);
        put_text(out, names[1], spaces[i].wrap, important);
        return 1;
      }
    }
    return 0;
  }
  return 0;
}

/* The name that a property has today. */
static const char *plain_property(const char *key) {
  static const char *const old[][2] = {{"grid-gap", "gap"},
                                       {"grid-row-gap", "row-gap"},
                                       {"grid-column-gap", "column-gap"},
                                       {"word-wrap", "overflow-wrap"}};
  char value[64];
  for (size_t i = 0; i < sizeof old / sizeof *old; i++) {
    if (!strcmp(key, old[i][0])) {
      return old[i][1];
    }
  }
  return !strncmp(key, "-webkit-", 8) && !initial_value(key, value) &&
                 (shorthand_named(key + 8) || initial_value(key + 8, value))
             ? key + 8
             : key;
}

/* Adds NAME: TEXT to OUT, as longhands where possible. Returns 0 if it isn't valid. */
static int declare(Declarations *out, const char *name, const char *text,
                   int important) {
  name = plain_property(name);
  const Shorthand *shorthand = custom_name(name) ? NULL : shorthand_named(name);
  size_t before = out->count;
  if (shorthand) {
    int fits = split_shorthand(shorthand, text, out, important);
    for (size_t i = before; i < out->count && fits; i++) {
      const Declaration *d = &out->items[i];
      fits =
          d->pending || is_initial(d->name, d->value) || css_accepts(d->name, d->value);
    }
    if (fits) {
      return 1;
    }
    while (out->count > before) {
      declaration_remove(out, out->items[out->count - 1].name);
    }
    if (!css_supports_declaration(name, text)) {
      return 0;
    }
  }
  char value[CSS_VALUE];
  css_normal(name, text, strlen(text), value);
  if (!shorthand && !custom_name(name) && !strstr(value, "var(") &&
      !css_accepts(name, value)) {
    return 0;
  }
  declaration_add(out, name, value, important);
  return 1;
}

/* Reads the declarations of a style attribute or a rule. A later one replaces an
 * earlier one unless only that is important. */
static void declarations_read(Declarations *list, const char *text) {
  CssDeclaration entry;
  while (text && css_declaration(&text, &entry)) {
    Declarations some = {0};
    for (char *c = entry.name; *c && !custom_name(entry.name); c++) {
      *c = (char)tolower((unsigned char)*c);
    }
    declare(&some, entry.name, entry.value, entry.important);
    for (size_t i = 0; i < some.count; i++) {
      const Declaration *d = &some.items[i], *old = declaration_named(list, d->name);
      if (old && old->important > d->important) {
        continue;
      }
      declaration_remove(list, d->name);
      declaration_add(list, d->name, d->value, d->important);
      list->items[list->count - 1].pending = d->pending;
    }
    declarations_free(&some);
  }
}

/* Putting a shorthand together. */

static void join_sides(ComputedText *out, const char *const *v) {
  int left = strcmp(v[1], v[3]) != 0, bottom = left || strcmp(v[0], v[2]) != 0,
      right = bottom || strcmp(v[0], v[1]) != 0;
  const int shown[] = {1, right, bottom, left};
  for (int i = 0; i < 4; i++) {
    if (shown[i]) {
      computed_put(out, i ? " " : "");
      computed_put(out, v[i]);
    }
  }
}

static int join_radius(ComputedText *out, const char *const *v) {
  char one[4][64], two[4][64];
  const char *across[4], *down[4];
  int same = 1;
  for (int i = 0; i < 4; i++) {
    const char *space = strchr(v[i], ' ');
    if (strlen(v[i]) >= 64 || strchr(v[i], '(')) {
      return 0;
    }
    snprintf(one[i], 64, "%.*s", (int)strcspn(v[i], " "), v[i]);
    snprintf(two[i], 64, "%s", space ? space + 1 : one[i]);
    across[i] = one[i];
    down[i] = two[i];
    same &= !space;
  }
  join_sides(out, across);
  if (!same) {
    computed_put(out, " / ");
    join_sides(out, down);
  }
  return 1;
}

static void join_word(ComputedText *out, const char *text) {
  computed_put(out, out->length && out->text[out->length - 1] != ' ' ? " " : "");
  computed_put(out, text);
}

static int join_layers(ComputedText *out, const Shorthand *shorthand,
                       char names[MAX_PARTS][64], size_t parts, const char *const *v,
                       int full) {
  int animation = !strcmp(shorthand->name, "animation");
  size_t shown = animation ? 8 : parts;
  size_t layers = list_length(v[animation ? 7 : 4]), plain = 0;
  for (size_t k = 0; animation && full && k < parts; k++) {
    plain += is_initial(names[k], v[k]) || (!k && !strcmp(v[k], "auto"));
  }
  if (plain == parts) {
    computed_put(out, "none");
    return 1;
  }
  for (size_t at = 0; at < layers; at++) {
    size_t before = out->length + (at ? 2 : 0);
    computed_put(out, at ? ", " : "");
    char property[CSS_VALUE], entry[CSS_VALUE], delay[CSS_VALUE] = "0s";
    if (!animation) {
      list_entry(v[4], at, property);
      list_entry(v[3], at, delay);
      if (strcmp(property, "all")) {
        join_word(out, property);
      }
    }
    for (size_t k = 0; k < (animation ? shown : 4); k++) {
      size_t from = animation ? k : (size_t[]){1, 2, 3, 0}[k];
      list_entry(v[from], at, entry);
      if (animation || !is_initial(names[from], entry) ||
          (from == 1 && strcmp(delay, "0s"))) {
        join_word(out, entry);
      }
    }
    if (out->length == before) {
      computed_put(out, "all");
    }
  }
  return 1;
}

static int unset(const char *name, const char *value) {
  return !strcmp(value, "initial") || is_initial(name, value);
}

static int join_background(ComputedText *out, char names[MAX_PARTS][64],
                           const char *const *v, int full) {
  size_t layers = list_length(v[0]);
  for (size_t at = 0; at < layers; at++) {
    char part[9][CSS_VALUE];
    int last = at + 1 == layers;
    for (int k = 0; k < 9; k++) {
      if (k == 8) {
        snprintf(part[k], CSS_VALUE, "%s", last ? v[k] : "");
      } else {
        list_entry(v[k], at, part[k]);
      }
    }
    computed_put(out, at ? ", " : "");
    size_t before = out->length;
    int position = full || !unset(names[1], part[1]) || !unset(names[2], part[2]);
    int sized = full || !unset(names[3], part[3]);
    int placed = sized || position;
    if (full && last) {
      join_word(out, part[8]);
    }
    if (full || !unset(names[0], part[0])) {
      join_word(out, part[0]);
    }
    for (int k = 4; full && k < 6; k++) {
      join_word(out, part[k]);
    }
    if (placed) {
      join_word(out, part[1]);
      join_word(out, part[2]);
      if (sized) {
        join_word(out, "/ ");
        computed_put(out, part[3]);
      }
    }
    for (int k = 4; !full && k < 6; k++) {
      if (!unset(names[k], part[k])) {
        join_word(out, part[k]);
      }
    }
    if (full || !unset(names[6], part[6]) || !unset(names[7], part[7])) {
      join_word(out, part[6]);
      if (strcmp(part[6], part[7])) {
        join_word(out, part[7]);
      }
    }
    if (!full && last && !unset(names[8], part[8])) {
      join_word(out, part[8]);
    }
    if (out->length == before) {
      computed_put(out, "none");
    }
  }
  return 1;
}

static int join_font(ComputedText *out, char names[MAX_PARTS][64], size_t parts,
                     const char *const *v, int full) {
  for (size_t k = 0; k < parts; k++) {
    int leading =
        token_in("font-style font-variant-caps font-weight font-stretch", names[k]);
    if (!leading) {
      if (!token_in("font-size line-height font-family", names[k]) &&
          !is_initial(names[k], v[k])) {
        return 0;
      }
    } else if (strcmp(v[k], "normal") && strcmp(v[k], "100%") &&
               !(!strcmp(names[k], "font-weight") && !strcmp(v[k], "400"))) {
      static const char *const widths[][2] = {
          {"50%", "ultra-condensed"},  {"62.5%", "extra-condensed"},
          {"75%", "condensed"},        {"87.5%", "semi-condensed"},
          {"112.5%", "semi-expanded"}, {"125%", "expanded"},
          {"150%", "extra-expanded"},  {"200%", "ultra-expanded"}};
      const char *word = v[k];
      for (size_t i = 0; i < 8; i++) {
        word = !strcmp(word, widths[i][0]) ? widths[i][1] : word;
      }
      join_word(out, word);
    }
  }
  (void)full;
  join_word(out, v[10]);
  if (strcmp(v[11], "normal")) {
    computed_put(out, " / ");
    computed_put(out, v[11]);
  }
  join_word(out, v[12]);
  return 1;
}

static int join_lines(ComputedText *out, const char *const *v, size_t parts) {
  size_t shown = parts;
  while (shown > 1) {
    Piece other = other_line((Piece){v[parts == 4 && shown == 4 ? 1 : 0],
                                     strlen(v[parts == 4 && shown == 4 ? 1 : 0])});
    if (!piece_is(other, v[shown - 1])) {
      break;
    }
    shown--;
  }
  for (size_t i = 0; i < shown; i++) {
    computed_put(out, i ? " / " : "");
    computed_put(out, v[i]);
  }
  return 1;
}

/* Joins the parts that aren't initial, or with FULL all of them. */
static int join_any(ComputedText *out, const Shorthand *shorthand,
                    char names[MAX_PARTS][64], size_t parts, const char *const *v,
                    int full) {
  for (size_t i = 0; i < parts; i++) {
    int first = !i && full && token_in("flex-flow list-style", shorthand->name);
    if (first || (full && token_in("flex-flow list-style outline", shorthand->name)) ||
        (full && !strncmp(shorthand->name, "border", 6)) ||
        (full && !strcmp(shorthand->name, "column-rule") && strcmp(v[i], "none")) ||
        !is_initial(names[i], v[i])) {
      join_word(out, v[i]);
    }
  }
  if (!out->length) {
    computed_put(out, token_in("outline text-decoration text-emphasis", shorthand->name)
                          ? "none"
                      : !strcmp(shorthand->name, "text-wrap")    ? "wrap"
                      : !strcmp(shorthand->name, "flex-flow")    ? "row"
                      : !strcmp(shorthand->name, "columns")      ? "auto"
                      : !strcmp(shorthand->name, "font-variant") ? "normal"
                      : !strcmp(shorthand->name, "list-style")   ? "outside"
                                                                 : "");
  }
  return out->length != 0;
}

/* The text of a shorthand from the values V of its longhands: what a program would
 * write, or with FULL what a computed style says. Returns 0 if there is none. */
static int join_shorthand(const Shorthand *shorthand, const char *const *v, int full,
                          char *text, size_t size) {
  char names[MAX_PARTS][64];
  size_t parts = part_names(shorthand, names);
  ComputedText out = {text, size, 0};
  size_t wide = 0, same = 0;
  *text = 0;
  for (size_t i = 0; i < parts; i++) {
    if (!*v[i] || strstr(v[i], "var(")) {
      return 0;
    }
    wide += (size_t)css_wide(v[i]);
    same += !strcmp(v[i], v[0]);
  }
  if (wide && (shorthand->kind != SHORT_BACKGROUND || same == parts)) {
    computed_put(&out, v[0]);
    return same == parts;
  }
  switch (shorthand->kind) {
  case SHORT_GROUP:
    return join_group(&out, shorthand->name, names, parts, v, same);
  case SHORT_BREAK:
    if (!token_in("auto avoid left right page", v[0])) {
      return 0;
    }
    computed_put(&out, !strcmp(v[0], "page") ? "always" : v[0]);
    return 1;
  case SHORT_SIDES:
    join_sides(&out, v);
    return 1;
  case SHORT_PAIR:
    computed_put(&out, v[0]);
    if (same < 2) {
      join_word(&out, v[1]);
    }
    return 1;
  case SHORT_ANY:
    return join_any(&out, shorthand, names, parts, v, full);
  case SHORT_BORDER: {
    const char *some[3];
    size_t sides = parts == 6 ? 2 : 4;
    for (size_t k = 0; k < 3; k++) {
      some[k] = v[k * sides];
      for (size_t i = 1; i < sides; i++) {
        if (strcmp(v[k * sides + i], some[k])) {
          return 0;
        }
      }
    }
    for (size_t i = sides * 3; i < parts; i++) {
      if (!is_initial(names[i], v[i])) {
        return 0;
      }
    }
    strcpy(names[1], "border-top-style");
    strcpy(names[2], "border-top-color");
    return join_any(&out, shorthand, names, 3, some, full);
  }
  case SHORT_BORDER_IMAGE:
    if (is_initial(names[0], v[0])) {
      computed_put(&out, "none");
      for (size_t i = 1; i < parts; i++) {
        if (!is_initial(names[i], v[i])) {
          return 0;
        }
      }
      return 1;
    }
    for (size_t i = 0; i < parts; i++) {
      computed_put(&out, !i ? "" : i == 1 || i == 4 ? " " : " / ");
      computed_put(&out, v[i]);
    }
    return 1;
  case SHORT_LAYERS:
    return join_layers(&out, shorthand, names, parts, v, full);
  case SHORT_LINES:
    return join_lines(&out, v, parts);
  case SHORT_RADIUS:
    return join_radius(&out, v);
  case SHORT_FLEX:
  case SHORT_POSITION:
    for (size_t i = 0; i < parts; i++) {
      join_word(&out, v[i]);
    }
    return 1;
  case SHORT_BACKGROUND:
    return join_background(&out, names, v, full);
  case SHORT_FONT:
    return join_font(&out, names, parts, v, full);
  case SHORT_SPACE:
    for (size_t i = 0; i < sizeof spaces / sizeof *spaces; i++) {
      if (!strcmp(v[0], spaces[i].collapse) && !strcmp(v[1], spaces[i].wrap)) {
        computed_put(&out, spaces[i].name);
        return 1;
      }
    }
    return 0;
  }
  return 0;
}

/* A shorthand from the longhands in LIST. Returns 0 if it can't be written. */
static int declared_shorthand(const Declarations *list, const Shorthand *shorthand,
                              char *text, size_t size, int *important) {
  char names[MAX_PARTS][64];
  const char *v[MAX_PARTS];
  size_t parts = part_names(shorthand, names), pending = 0;
  for (size_t i = 0; i < parts; i++) {
    const Declaration *d = declaration_named(list, names[i]);
    if (!d || (i && d->important != *important)) {
      return 0;
    }
    *important = d->important;
    v[i] = d->value;
    pending += d->pending != NULL;
    if (d->pending && (d->pending != shorthand || strcmp(v[i], v[0]))) {
      return 0;
    }
  }
  if (pending) {
    snprintf(text, size, "%s", v[0]);
    return pending == parts;
  }
  return join_shorthand(shorthand, v, 0, text, size);
}

/* The text of a style attribute with these declarations. */
static ZxValue declarations_text(ZxRuntime *r, const Declarations *list) {
  ZxValue result = zx_utf8(r, "");
  char *done = calloc(list->count + 1, 1), text[CSS_VALUE * 2],
       line[CSS_VALUE * 2 + 96];
  if (!done) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < list->count; i++) {
    const Declaration *d = &list->items[i];
    if (done[i]) {
      continue;
    }
    const char *name = d->name, *value = d->pending ? "" : d->value;
    int important = d->important, all = 0;
    for (size_t k = 0; k < sizeof shorthands / sizeof *shorthands; k++) {
      if (shorthands[k].kind != SHORT_BREAK && token_in(shorthands[k].parts, d->name) &&
          declared_shorthand(list, &shorthands[k], text, sizeof text, &all)) {
        name = shorthands[k].name;
        value = text;
        for (size_t m = i; m < list->count; m++) {
          done[m] |= (char)token_in(shorthands[k].parts, list->items[m].name);
        }
        break;
      }
    }
    snprintf(line, sizeof line, "%s%s: %s%s;", result.heap->length ? " " : "", name,
             value, important ? " !important" : "");
    result = zx_join_strings(r, result, zx_utf8(r, line));
  }
  free(done);
  return result;
}
