/* RegExp operates on UTF-16 offsets. In ordinary mode even a lone surrogate
 * is a matchable code unit. Only u and v request Unicode code points. */
#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_PORTABLE) &&            \
    defined(__has_include)
#if __has_include(<pcre2.h>)
#define ZX_PCRE16 1
#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>
#include <ctype.h>
#include <dlfcn.h>
#include <pthread.h>
#ifdef ZX_INTL_CATEGORY
#include <unicode/uset.h>
#endif
#endif
#endif

static ZxValue regexp_escape(ZxRuntime *r, ZxValue input, int literal) {
  if (input.type != ZX_STRING) {
    property_error(r, "RegExp.escape requires a string");
  }
  const uint16_t *p = input.heap->text;
  size_t n = input.heap->length;
  if (literal && !n) {
    return zx_utf8(r, "(?:)");
  }
  ZxValue result = zx_void();
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? result.heap->text : NULL, 0};
    int bracket = 0;
    for (size_t i = 0; i < n; i++) {
      unsigned c = p[i];
      if (literal && c == '\\' && i + 1 < n) {
        emit_units(&out, p + i, 2);
        i++;
        continue;
      }
      if (c == '[') {
        bracket = 1;
      }
      if (c == ']') {
        bracket = 0;
      }
      int control = c == '\n'   ? 'n'
                    : c == '\r' ? 'r'
                    : literal   ? 0
                    : c == '\t' ? 't'
                    : c == '\v' ? 'v'
                    : c == '\f' ? 'f'
                                : 0;
      if (control || (literal ? c == '/' && !bracket
                              : c && c < 128 && strchr("^$\\.*+?()[]{}|/", c))) {
        uint16_t pair[] = {'\\', control ? (unsigned)control : c};
        emit_units(&out, pair, 2);
        continue;
      }
      if (!literal && zx_text_pair_at(p, n, i)) {
        emit_units(&out, p + i, 2);
        i++;
        continue;
      }
      int punctuator = !literal && c < 128 &&
                       ((i == 0 && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                    (c >= '0' && c <= '9'))) ||
                        (c && strchr(",-=<>#&!%:;@~'`\" ", c)));
      if (punctuator || c == 0x2028 || c == 0x2029 ||
          (!literal && (string_space(c) || (c >= 0xd800 && c <= 0xdfff)))) {
        int hex = c <= 0xff;
        uint16_t escape[6] = {'\\', hex ? 'x' : 'u'};
        int digits = hex ? 2 : 4;
        for (int j = 0; j < digits; j++) {
          escape[2 + j] = "0123456789abcdef"[(c >> (4 * (digits - j - 1))) & 15];
        }
        emit_units(&out, escape, 2 + digits);
      } else {
        emit_units(&out, p + i, 1);
      }
    }
    if (!pass) {
      result = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  return result;
}

static const char *const regexp_properties[] = {"hasIndices",  "global", "ignoreCase",
                                                "multiline",   "dotAll", "unicode",
                                                "unicodeSets", "sticky"};

static const char regexp_letters[] = "dgimsuvy";
static ZxValue regexp_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue regexp_method(ZxRuntime *r, ZxValue proto, ZxValue operation,
                             const char *name, int arity) {
  ZxValue captured[] = {proto, operation};
  ZxValue fn = zx_native_closure(r, regexp_call, captured, 2);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name", zx_utf8(r, name), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(arity), PROP_CONFIG);
  return fn;
}

static void initialize_regexp_prototype(ZxRuntime *r, ZxValue prototype) {
  for (int i = 0; i < 10; i++) {
    const char *key = i < 8 ? regexp_properties[i] : i == 8 ? "source" : "flags";
    char name[32];
    snprintf(name, sizeof name, "get %s", key);
    ZxValue getter = regexp_method(r, prototype, zx_number(i), name, 0);
    ZxValue property = zx_utf8(r, key);
    put_field(r, prototype, property, zx_void());
    save_state(r, prototype, property,
               (PropertyState){.flags = PROP_ACCESSOR | PROP_CONFIG, .get = getter});
  }

  static const struct {
    const char *key;
    int length, symbol;
  } methods[] = {{"exec", 1, 0},   {"test", 1, 0},     {"toString", 0, 0},
                 {"match", 1, 1},  {"matchAll", 1, 1}, {"replace", 2, 1},
                 {"search", 1, 1}, {"split", 2, 1}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    const char *key = methods[i].key;
    char name[32];
    snprintf(name, sizeof name, methods[i].symbol ? "[Symbol.%s]" : "%s", key);
    ZxValue operation = zx_utf8(r, key);
    ZxValue property = methods[i].symbol ? well_known_key(r, key) : operation;
    put_field(r, prototype, property,
              regexp_method(r, prototype, operation, name, methods[i].length));
    save_state(r, prototype, property,
               (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
  }
}

static double regexp_length(ZxRuntime *r, ZxValue value) {
  return fmin(9007199254740991., fmax(0, trunc(property_number(r, value))));
}

#ifdef ZX_PCRE16
static pthread_once_t regexp_once = PTHREAD_ONCE_INIT;
static void *regexp_library;

static void regexp_load(void) {
  regexp_library = dlopen("libpcre2-16.so.0", RTLD_NOW | RTLD_LOCAL);
}

static void *regexp_lookup(const char *name) {
  pthread_once(&regexp_once, regexp_load);
  void *symbol = regexp_library ? dlsym(regexp_library, name) : NULL;
  if (!symbol) {
    zx_error("missing PCRE2-16 operation %s", name);
  }
  return symbol;
}

#define RX(name) ((__typeof__(&pcre2_##name##_16))regexp_lookup("pcre2_" #name "_16"))

enum {
  RX_INDICES = 1,
  RX_GLOBAL = 2,
  RX_IGNORE = 4,
  RX_MULTI = 8,
  RX_DOT = 16,
  RX_UNICODE = 32,
  RX_SETS = 64,
  RX_STICKY = 128,
  RX_CALLOUT = 256,
  RX_PREFIX = 512
};

typedef struct {
  pcre2_code *code;
  pcre2_match_data *match;
  ZxValue pattern, source, flags, properties, group_names, parents;
  unsigned mode;
  uint32_t captures;
} Regexp;

static void regexp_free(void *p) {
  Regexp *re = p;
  RX(match_data_free)(re->match);
  RX(code_free)(re->code);
  free(re);
}

static void regexp_mark(void *p, void (*mark)(ZxValue)) {
  Regexp *re = p;
  mark(re->source);
  mark(re->flags);
  mark(re->pattern);
  mark(re->properties);
  mark(re->group_names);
  mark(re->parents);
}

static const ZxClass regexp_class = {"RegExp", regexp_free, regexp_mark};

static ZxValue regexp_fields(ZxValue target) {
  Regexp *re = zx_userdata_data(target, &regexp_class);
  return re ? re->properties : zx_void();
}

static void regexp_error(ZxRuntime *r, const char *message) {
  ZxValue msg = zx_utf8(r, message);
  zx_throw(r, error_new(r, ZX_BUILTIN_SYNTAX_ERROR, &msg, 1));
}

static void regexp_emit(Replacement *out, const char *s) {
  while (*s) {
    uint16_t unit = (unsigned char)*s++;
    emit_units(out, &unit, 1);
  }
}

/* Decode a single Unicode escape. Identifier escapes permit the braced form
 * even without the u flag, unlike ordinary pattern characters. */
static size_t regexp_escape_point(const uint16_t *s, size_t n, unsigned *point) {
  if (n < 3 || s[0] != '\\' || s[1] != 'u') {
    return 0;
  }
  int braced = s[2] == '{';
  size_t i = braced ? 3 : 2;
  unsigned value = 0;
  for (; i < n && (braced ? s[i] != '}' : i < 6); i++) {
    unsigned c = s[i];
    if (c >= '0' && c <= '9') {
      c -= '0';
    } else if ((c | 32) >= 'a' && (c | 32) <= 'f') {
      c = (c | 32) - 'a' + 10;
    } else {
      return 0;
    }
    value = value * 16 + c;
    if (value > 0x10ffff) {
      return 0;
    }
  }
  if (braced ? i == n || i == 3 : i != 6) {
    return 0;
  }
  *point = value;
  return i + braced;
}

#ifdef ZX_INTL_CATEGORY
#define RX_STRING_INNER(s) #s
#define RX_STRING(s) RX_STRING_INNER(s)
#define RX_ICU(name) ((__typeof__(&name))intl_lookup(RX_STRING(name)))
#endif

/* PCRE group names have a different grammar and a length bound. Intern the
 * ECMAScript identifiers and give definitions and references the same alias. */
static size_t regexp_group_name(ZxRuntime *r, const uint16_t *s, size_t n,
                                ZxValue names, Replacement *out) {
  size_t end = 0;
  while (end < n && s[end] != '>') {
    end++;
  }
  if (!end || end == n) {
    regexp_error(r, "invalid capture name");
  }
  ZxValue name = allocate_heap(r, ZX_STRING, end, true);
  size_t length = 0;
  for (size_t i = 0; i < end;) {
    unsigned c = s[i];
    if (c == '\\') {
      size_t width = regexp_escape_point(s + i, end - i, &c);
      if (!width) {
        regexp_error(r, "invalid capture name escape");
      }
      i += width;
    } else {
      i++;
    }
    if (c > 0xffff) {
      c -= 0x10000;
      name.heap->text[length++] = 0xd800 + (c >> 10);
      c = 0xdc00 + (c & 1023);
    }
    name.heap->text[length++] = c;
  }
  name.heap->length = length;
  name.heap->text[length] = 0;
  for (size_t i = 0; i < length;) {
    int first = !i;
    unsigned c = zx_text_next_point(name.heap->text, length, &i);
    int valid = c == '$' || c == '_' || (!first && (c == 0x200c || c == 0x200d));
#ifdef ZX_INTL_CATEGORY
    valid |= RX_ICU(u_hasBinaryProperty)(c, first ? UCHAR_ID_START : UCHAR_ID_CONTINUE);
#else
    if (c >= 128 && !valid) {
      property_error(r, "Unicode capture identifiers require ICU");
    }
    valid |= (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (!first && c >= '0' && c <= '9');
#endif
    if (!valid) {
      regexp_error(r, "invalid capture name");
    }
  }
  size_t index = object_key(r, names.heap, name, NULL);
  if (index == names.heap->length) {
    put_field(r, names, name, zx_number(index));
  }
  char alias[32];
  snprintf(alias, sizeof alias, "J%zu>", index);
  regexp_emit(out, alias);
  return end + 1;
}

/* Use the ECMAScript WhiteSpace and LineTerminator sets. The complement is
 * expanded as ranges when it is a term inside another character class. */
static void regexp_space(Replacement *out, int negative, int bracket, unsigned mode) {
  const char *spaces = "\\x09-\\x0d\\x20\\xa0\\u1680\\u2000-"
                       "\\u200a\\u2028\\u2029\\u202f\\u205f\\u3000\\ufeff";
  if (!bracket || (mode & RX_SETS)) {
    regexp_emit(out, negative ? "[^" : "[");
    regexp_emit(out, spaces);
    regexp_emit(out, "]");
  } else if (!negative) {
    regexp_emit(out, spaces);
  } else {
    regexp_emit(out, "\\x00-\\x08\\x0e-\\x1f\\x21-\\x9f\\xa1-\\u167f\\u1681-\\u1fff"
                     "\\u200b-\\u2027\\u202a-\\u202e\\u2030-\\u205e\\u2060-\\u2fff"
                     "\\u3001-\\ufefe\\uff00-");
    regexp_emit(out, mode & RX_UNICODE ? "\\u{10ffff}" : "\\uffff");
  }
}

/* A v-mode string disjunction denotes a finite set. Fold each element
 * before intersection or subtraction, then try longer alternatives first. */
static ZxValue regexp_strings(ZxRuntime *r, const uint16_t *s, size_t n, size_t *at,
                              unsigned mode) {
  ZxValue set = zx_object(r, NULL, NULL, 0);
  size_t i = *at + 3;
  for (;;) {
    size_t start = i;
    while (i < n && s[i] != '}' && s[i] != '|') {
      if (s[i] == '\\' && i + 1 < n) {
        unsigned value;
        size_t width = regexp_escape_point(s + i, n - i, &value);
        i += width ? width : 2;
      } else {
        i++;
      }
    }
    if (i == n) {
      regexp_error(r, "unterminated class string disjunction");
    }
    ZxValue word = allocate_heap(r, ZX_STRING, i - start, true);
    size_t length = 0, points = 0;
    for (size_t pos = start; pos < i;) {
      unsigned c;
      size_t width = regexp_escape_point(s + pos, i - pos, &c);
      if (width) {
        pos += width;
      } else {
        if (s[pos] == '\\') {
          pos++;
        }
        c = zx_text_next_point(s, i, &pos);
      }
      if (mode & RX_IGNORE) {
#ifdef ZX_INTL_CATEGORY
        c = RX_ICU(u_foldCase)(c, U_FOLD_CASE_DEFAULT);
#else
        if (c >= 128) {
          property_error(r, "Unicode case folding in string sets requires ICU");
        }
        c = zx_text_simple_lower(c);
#endif
      }
      if (c > 0xffff) {
        c -= 0x10000;
        word.heap->text[length++] = 0xd800 + (c >> 10);
        c = 0xdc00 + (c & 1023);
      }
      word.heap->text[length++] = c;
      points++;
    }
    word.heap->length = length;
    word.heap->text[length] = 0;
    put_field(r, set, word, zx_number(points));
    if (s[i++] == '}') {
      *at = i;
      return set;
    }
  }
}

static int regexp_q_start(const uint16_t *s, size_t n, size_t i) {
  return i + 2 < n && s[i] == '\\' && s[i + 1] == 'q' && s[i + 2] == '{';
}

static size_t regexp_string_set(ZxRuntime *r, Replacement *out, const uint16_t *s,
                                size_t n, size_t i, unsigned mode, int whole) {
  ZxValue set = regexp_strings(r, s, n, &i, mode);
  while (whole && i + 1 < n && (s[i] == '&' || s[i] == '-') && s[i + 1] == s[i] &&
         regexp_q_start(s, n, i + 2)) {
    int intersect = s[i] == '&';
    i += 2;
    ZxValue right = regexp_strings(r, s, n, &i, mode);
    for (size_t j = 0; j < set.heap->length; j++) {
      if (own_field(r, right, set.heap->keys[j]) != intersect) {
        set.heap->items[j] = zx_void();
      }
    }
  }
  if (whole && (i == n || s[i] != ']')) {
    return 0;
  }
  regexp_emit(out, whole ? "(?:" : "[");
  size_t count = 0;
  for (;;) {
    size_t best = set.heap->length;
    for (size_t j = 0; j < set.heap->length; j++) {
      if (set.heap->items[j].type == ZX_NUMBER &&
          (best == set.heap->length ||
           set.heap->items[j].number > set.heap->items[best].number)) {
        best = j;
      }
    }
    if (best == set.heap->length) {
      break;
    }
    if (!whole && set.heap->items[best].number != 1) {
      regexp_error(r, "expected a single code point in class expression");
    }
    set.heap->items[best] = zx_void();
    if (whole && count) {
      regexp_emit(out, "|");
    }
    count++;
    ZxValue word = set.heap->keys[best];
    for (size_t pos = 0; pos < word.heap->length;) {
      unsigned point = zx_text_next_point(word.heap->text, word.heap->length, &pos);
      char escape[16];
      snprintf(escape, sizeof escape, "\\u{%x}", point);
      regexp_emit(out, escape);
    }
  }
  if (!count && whole) {
    regexp_emit(out, "(?!)");
  }
  regexp_emit(out, whole ? ")" : "]");
  return i + whole;
}

/* PCRE2 in UTF-16 mode cannot encode an isolated surrogate. The matcher
 * sees a well-formed string of the same length. A callout compares the
 * original code unit so neither a pair nor an actual U+FFFD can match it. */
static size_t regexp_surrogate(Replacement *out, const uint16_t *s, size_t n,
                               unsigned *mode, int bracket) {
  unsigned point = s[0];
  size_t width = point == '\\' ? regexp_escape_point(s, n, &point) : 1;
  if (!width || (point != 0xfffd && (point < 0xd800 || point > 0xdfff))) {
    return 0;
  }
  if (point >= 0xd800 && point < 0xdc00 && width < n) {
    unsigned low = s[width];
    size_t second = low == '\\' ? regexp_escape_point(s + width, n - width, &low) : 1;
    /* Only consecutive literal code units or two fixed-width Unicode
     * escapes form one atom. Braced escapes are separate code points. */
    if (second == width && (width == 1 || width == 6) && low >= 0xdc00 &&
        low <= 0xdfff) {
      uint16_t pair[] = {point, low};
      emit_units(out, pair, 2);
      return width + second;
    }
  }
  if (bracket) {
    return 0;
  }
  char atom[40];
  snprintf(atom, sizeof atom, "(?:(?C'%u')\\ufffd)", point);
  regexp_emit(out, atom);
  *mode |= RX_CALLOUT;
  return width;
}

/* Translate only tokens outside of escaped text. The original pattern is
 * preserved separately for .source and for cloning with different flags. */
/* Length of a complete {n}, {n,} or {n,m} quantifier starting at s[i], or 0. */
static size_t regexp_braces(const uint16_t *s, size_t n, size_t i) {
  size_t j = i + 1, digits = 0;
  while (j < n && s[j] >= '0' && s[j] <= '9') {
    j++;
    digits++;
  }
  if (!digits) {
    return 0;
  }
  if (j < n && s[j] == ',') {
    j++;
    while (j < n && s[j] >= '0' && s[j] <= '9') {
      j++;
    }
  }
  return j < n && s[j] == '}' ? j + 1 - i : 0;
}

/* A consuming atom cannot repeat more often than a ZX string can hold.
 * Compare the bounds as decimal digits before lowering this to a failed
 * match, since neither the JS grammar nor the input is limited to uint64. */
static int regexp_exceeds_string(ZxRuntime *r, const uint16_t *s, size_t lo,
                                 size_t end) {
  size_t comma = lo, minimum = 0;
  while (comma < end && s[comma] != ',') {
    if (minimum <= ZX_STRING_LIMIT) {
      minimum = minimum * 10 + s[comma] - '0';
    }
    comma++;
  }
  if (minimum <= ZX_STRING_LIMIT) {
    return 0;
  }
  if (comma + 1 < end) {
    size_t hi = comma + 1;
    while (s[lo] == '0') {
      lo++;
    }
    while (s[hi] == '0') {
      hi++;
    }
    if (comma - lo == end - hi) {
      while (lo < comma && s[lo] == s[hi]) {
        lo++;
        hi++;
      }
    }
    if (comma - lo > end - hi ||
        (comma - lo == end - hi && lo < comma && s[lo] > s[hi])) {
      regexp_error(r, "invalid quantifier bounds");
    }
  }
  return 1;
}

/* (?add-remove:...) takes each of i, m and s at most once overall and needs
 * at least one flag. */
static size_t regexp_modifiers(ZxRuntime *r, const uint16_t *s, size_t n, size_t i,
                               unsigned *mode) {
  unsigned seen = 0;
  int removing = 0;
  for (; i < n && s[i] != ':'; i++) {
    if (s[i] == '-' && !removing) {
      removing = 1;
      continue;
    }
    unsigned bit = s[i] == 'i'   ? RX_IGNORE
                   : s[i] == 'm' ? RX_MULTI
                   : s[i] == 's' ? RX_DOT
                                 : 0;
    if (!bit || (seen & bit)) {
      regexp_error(r, "invalid regular expression modifiers");
    }
    seen |= bit;
    *mode = removing ? *mode & ~bit : *mode | bit;
  }
  if (i == n || !seen) {
    regexp_error(r, "invalid regular expression modifiers");
  }
  return i + 1;
}

/* Only long s and the Kelvin sign fold into the ASCII word set. PCRE's
 * Unicode properties include many more letters, and its default \w only
 * includes ASCII. Use the same set on both sides of a word boundary. */
static void regexp_word(Replacement *out, unsigned c, int bracket, unsigned mode) {
  const char *word = "A-Za-z0-9_\\u017f\\u212a";
  if (c == 'b' || c == 'B') {
    const char *left[] = {"(?<=[", "(?<!["};
    regexp_emit(out, "(?:");
    for (int i = 0; i < 2; i++) {
      if (i) {
        regexp_emit(out, "|");
      }
      regexp_emit(out, left[i]);
      regexp_emit(out, word);
      regexp_emit(out, (i == (c == 'b')) ? "])(?=[" : "])(?![");
      regexp_emit(out, word);
      regexp_emit(out, "])");
    }
    regexp_emit(out, ")");
  } else if (bracket && !(mode & RX_SETS)) {
    regexp_emit(out, c == 'w' ? word
                              : "\\x00-\\x2f\\x3a-\\x40\\x5b-\\x5e\\x60\\x7b-"
                                "\\u017e\\u0180-\\u2129\\u212b-\\u{10ffff}");
  } else {
    regexp_emit(out, c == 'w' ? "[" : "[^");
    regexp_emit(out, word);
    regexp_emit(out, "]");
  }
}

#ifdef ZX_INTL_CATEGORY
/* In u mode, complement the property *before* taking its simple case
 * closure. PCRE applies negation last, which is the v-mode rule. */
static void regexp_fold_complement(Replacement *out, const char *alias, int bracket) {
  int32_t mask = RX_ICU(u_getPropertyValueEnum)(UCHAR_GENERAL_CATEGORY_MASK, alias);
  UErrorCode error = U_ZERO_ERROR;
  USet *set = RX_ICU(uset_openEmpty)();
  if (!set) {
    zx_error("cannot allocate Unicode set");
  }
  RX_ICU(uset_applyIntPropertyValue)(set, UCHAR_GENERAL_CATEGORY_MASK, mask, &error);
  RX_ICU(uset_complement)(set);
  RX_ICU(uset_closeOver)(set, USET_SIMPLE_CASE_INSENSITIVE);
  if (!bracket) {
    regexp_emit(out, "[");
  }
  int32_t count = RX_ICU(uset_getRangeCount)(set);
  for (int32_t j = 0; j < count; j++) {
    UChar32 first, last;
    RX_ICU(uset_getItem)(set, j, &first, &last, NULL, 0, &error);
    if (U_FAILURE(error)) {
      break;
    }
    char range[40];
    if (first == last) {
      snprintf(range, sizeof range, "\\u{%x}", (unsigned)first);
    } else {
      snprintf(range, sizeof range, "\\u{%x}-\\u{%x}", (unsigned)first, (unsigned)last);
    }
    regexp_emit(out, range);
  }
  RX_ICU(uset_close)(set);
  if (U_FAILURE(error)) {
    zx_error("cannot fold Unicode property");
  }
  if (!bracket) {
    regexp_emit(out, "]");
  }
}
#endif

/* Reject extensions accepted by PCRE, including its assertions and octal
 * escapes. Decimal references may refer to captures later in the pattern. */
static void regexp_validate_escape(ZxRuntime *r, const uint16_t *s, size_t n, size_t i,
                                   int bracket, unsigned mode, size_t *reference) {
  unsigned c = s[i - 1], point;
  if (c && c < 128 && strchr("^$\\.*+?()[]{}|/bfnrtvdDsSwW", c)) {
    return;
  }
  if ((c == 'B' && !bracket) || (c == '-' && bracket) ||
      (c && c < 128 && bracket && (mode & RX_SETS) && strchr("&!#%,:;<=>@`~", c))) {
    return;
  }
  if (c == '0' && (i == n || s[i] < '0' || s[i] > '9')) {
    return;
  }
  if (!bracket && c >= '1' && c <= '9') {
    size_t index = c - '0';
    while (i < n && s[i] >= '0' && s[i] <= '9' && index <= n) {
      index = index * 10 + s[i++] - '0';
    }
    if (index > *reference) {
      *reference = index;
    }
    return;
  }
  if (c == 'u' && regexp_escape_point(s + i - 2, n - i + 2, &point)) {
    return;
  }
  if (c == 'x' && i + 1 < n && s[i] < 128 && s[i + 1] < 128 && isxdigit(s[i]) &&
      isxdigit(s[i + 1])) {
    return;
  }
  if (c == 'c' && i < n && (s[i] | 32) >= 'a' && (s[i] | 32) <= 'z') {
    return;
  }
  if (i < n && (((c == 'p' || c == 'P') && s[i] == '{') ||
                (!bracket && c == 'k' && s[i] == '<'))) {
    return;
  }
  regexp_error(r, "invalid Unicode regular expression escape");
}

static ZxValue regexp_pattern(ZxRuntime *r, ZxValue source, unsigned *mode_out,
                              ZxValue names, uint32_t *options) {
  const uint16_t *s = source.heap->text;
  size_t n = source.heap->length, groups = 0;
  for (size_t i = 0; i < n; i++) {
    groups += s[i] == '(';
  }
  uint16_t *stack =
      groups ? allocate_heap(r, ZX_STRING, groups, true).heap->text : NULL;
  const int unicode = *mode_out & (RX_UNICODE | RX_SETS);

  enum { ASSERTION = 1024 };

  ZxValue copy = zx_void();
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? copy.heap->text : NULL, 0};
    unsigned mode = *mode_out;
    size_t depth = 0, captures = 0, reference = 0, class_start = 0;
    int bracket = 0;
    for (size_t i = 0; i < n;) {
      size_t start = i;
      unsigned c = s[i++];
      if (unicode && (c == '\\' || c >= 0xd800)) {
        size_t width = regexp_surrogate(&out, s + start, n - start, mode_out, bracket);
        if (width) {
          i = start + width;
          continue;
        }
      }
      if ((mode & RX_SETS) && !bracket && c == '[' && regexp_q_start(s, n, i)) {
        size_t after = regexp_string_set(r, &out, s, n, i, mode, 1);
        if (after) {
          i = after;
          continue;
        }
      }
      if ((mode & RX_SETS) && bracket && regexp_q_start(s, n, start)) {
        i = regexp_string_set(r, &out, s, n, start, mode, 0);
        continue;
      }
      if (c == '[' && (!bracket || (mode & RX_SETS))) {
        bracket++;
        class_start = i + (i < n && s[i] == '^');
      } else if (c == ']') {
        if (!bracket && unicode) {
          regexp_error(r, "unmatched closing bracket");
        }
        if (bracket) {
          bracket--;
        }
      }
      if (!bracket && c == '.' && !(mode & RX_DOT)) {
        regexp_emit(&out, "[^\\n\\r\\u2028\\u2029]");
        continue;
      }
      if (!bracket && (mode & RX_MULTI) && (c == '^' || c == '$')) {
        regexp_emit(&out, c == '^' ? "(?:\\A|(?<=[\\n\\r\\u2028\\u2029]))"
                                   : "(?:\\z|(?=[\\n\\r\\u2028\\u2029]))");
        continue;
      }
      if (!bracket && c == ')' && depth) {
        unsigned frame = stack[--depth];
        mode = frame & ~ASSERTION;
        if ((frame & ASSERTION) && i < n &&
            (s[i] == '*' || s[i] == '+' || s[i] == '?' ||
             (s[i] == '{' && regexp_braces(s, n, i)))) {
          regexp_error(r, "invalid quantified assertion");
        }
      }
      if (!bracket && (c == '+' || c == '*' || c == '?') && i < n && s[i] == '+') {
        regexp_error(r, "invalid possessive quantifier");
      }
      if (!bracket && c == '(' && i < n) {
        if (s[i] == '*' || (s[i] == '?' && i + 1 < n &&
                            (s[i + 1] > 127 || !strchr(":=!<ims-", s[i + 1])))) {
          regexp_error(r, "invalid regular expression group");
        }
        int assertion =
            s[i] == '?' && i + 1 < n &&
            ((unicode && (s[i + 1] == '=' || s[i + 1] == '!')) ||
             (s[i + 1] == '<' && i + 2 < n && (s[i + 2] == '=' || s[i + 2] == '!')));
        stack[depth++] = mode | (assertion ? ASSERTION : 0);
        captures += s[i] != '?';
        if (s[i] == '?' && i + 1 < n && s[i + 1] < 128 && s[i + 1] &&
            strchr("ims-", s[i + 1])) {
          i = regexp_modifiers(r, s, n, i + 1, &mode);
          emit_units(&out, s + start, i - start);
          continue;
        }
        if (i + 2 < n && s[i] == '?' && s[i + 1] == '<') {
          if (s[i + 2] != '!' && s[i + 2] != '=') {
            captures++;
            regexp_emit(&out, "(?<");
            i += 2;
            i += regexp_group_name(r, s + i, n - i, names, &out);
            continue;
          }
          /* PCRE requires a known-width backreference in a lookbehind. */
          if (i + 4 < n && s[i + 3] == '\\' && s[i + 4] >= '1' && s[i + 4] <= '9') {
            *options &= ~PCRE2_MATCH_UNSET_BACKREF;
          }
        }
      }
      if (!bracket && (c == '{' || c == '}')) {
        size_t quantifier = c == '{' ? regexp_braces(s, n, start) : 0;
        if (!quantifier && unicode) {
          regexp_error(r, "lone quantifier brackets");
        }
        if (quantifier) {
          size_t end = start + quantifier;
          if (end < n && s[end] == '+') {
            regexp_error(r, "invalid possessive quantifier");
          }
          if (start && s[start - 1] != ')' && s[start - 1] != '>' &&
              !(mode & RX_SETS) && !reference &&
              regexp_exceeds_string(r, s, i, end - 1)) {
            regexp_emit(&out, "{0}(?!)");
            i = end + (end < n && s[end] == '?');
          } else {
            emit_units(&out, s + start, quantifier);
            i = end;
          }
          continue;
        }
      }
      if (c == '\\' && i == n) {
        regexp_error(r, "trailing backslash");
      }
      if (c != '\\') {
        emit_units(&out, s + start, 1);
        continue;
      }
      c = s[i++];
      if (unicode) {
        regexp_validate_escape(r, s, n, i, bracket, mode, &reference);
        if (bracket && (mode & RX_UNICODE) && c < 128 && strchr("dDsSwW", c) &&
            ((i + 1 < n && s[i] == '-' && s[i + 1] != ']') ||
             (start > class_start + 1 && s[start - 1] == '-' &&
              s[start - 2] != '\\'))) {
          regexp_error(r, "invalid character class range");
        }
        if ((mode & RX_IGNORE) &&
            (c == 'w' || c == 'W' || (!bracket && (c == 'b' || c == 'B')))) {
          regexp_word(&out, c, bracket, mode);
          continue;
        }
      }
      if (c == 'v') {
        regexp_emit(&out, "\\x0b");
        continue;
      }
      if (!bracket && c == 'k' && i < n && s[i] == '<') {
        regexp_emit(&out, "\\k<");
        i++;
        i += regexp_group_name(r, s + i, n - i, names, &out);
        continue;
      }
      if (c == 's' || c == 'S') {
        regexp_space(&out, c == 'S', bracket, mode);
        continue;
      }
      if ((mode & (RX_UNICODE | RX_SETS)) && (c == 'p' || c == 'P') && i < n &&
          s[i] == '{') {
        size_t j = i + 1, used = 0;
        char name[96];
        while (j < n && s[j] && s[j] < 128 && s[j] != '}' && used + 1 < sizeof name) {
          name[used++] = (char)s[j++];
        }
        if (j < n && s[j] == '}') {
          name[used] = 0;
          if ((mode & RX_SETS) && (mode & RX_IGNORE) && !strcmp(name, "ASCII")) {
            /* A literal range receives simple case closure before negation
             * and set operations, unlike PCRE's binary property test. */
            regexp_emit(&out, c == 'p' ? "[\\x00-\\x7f]" : "[^\\x00-\\x7f]");
            i = j + 1;
            continue;
          }
#ifdef ZX_INTL_CATEGORY
          const char *alias = intl_category(name);
          if (alias && c == 'P' && (mode & RX_IGNORE) && (mode & RX_UNICODE)) {
            regexp_fold_complement(&out, alias, bracket);
            i = j + 1;
            continue;
          }
          if (alias) {
            emit_units(&out, s + start, 3);
            regexp_emit(&out, alias);
            regexp_emit(&out, "}");
            i = j + 1;
            continue;
          }
#endif
        }
      }
      /* A braced escape keeps its braces, which are not quantifier brackets. */
      if ((mode & (RX_UNICODE | RX_SETS)) && (c == 'p' || c == 'P' || c == 'u') &&
          i < n && s[i] == '{') {
        size_t close = i;
        while (close < n && s[close] != '}') {
          close++;
        }
        if (close < n) {
          emit_units(&out, s + start, close + 1 - start);
          i = close + 1;
          continue;
        }
      }
      emit_units(&out, s + start, 2);
    }
    if (reference > captures) {
      regexp_error(r, "invalid decimal backreference");
    }
    if (!pass) {
      copy = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  return copy;
}

/* PCRE2's duplicate-name option is broader than JavaScript. Check that
 * every pair of same-name captures is separated by an alternative in a
 * common enclosing group. A bar in a nested group does not qualify. */
static int disjoint_capture_names(ZxRuntime *r, ZxValue *compiled, unsigned *mode) {
  ZxValue pattern = *compiled;

  typedef struct {
    size_t start, length, depth, number;
    int separated;
  } Capture;

  const uint16_t *s = pattern.heap->text;
  size_t n = pattern.heap->length, count = 0, depth = 0;
  int in_class = 0, duplicate = 0;
  size_t number = 0;
  Capture *names = NULL;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '\\') {
      i++;
      continue;
    }
    if (in_class) {
      in_class = s[i] != ']';
      continue;
    }
    if (s[i] == '[') {
      in_class = 1;
      continue;
    }
    if (s[i] == ')' || s[i] == '|') {
      if (s[i] == ')' && depth) {
        depth--;
      }
      for (size_t j = 0; j < count; j++) {
        if (depth < names[j].depth) {
          names[j].depth = depth;
          names[j].separated = 0;
        }
        if (depth == names[j].depth && s[i] == '|') {
          names[j].separated = 1;
        }
      }
      continue;
    }
    if (s[i] != '(') {
      continue;
    }
    if (i + 3 < n && s[i + 1] == '?' && s[i + 2] == '<' && s[i + 3] != '=' &&
        s[i + 3] != '!') {
      size_t start = i + 3, end = start;
      while (end < n && s[end] != '>') {
        end++;
      }
      for (size_t j = 0; j < count; j++) {
        if (names[j].length == end - start &&
            !memcmp(s + names[j].start, s + start, (end - start) * sizeof *s)) {
          if (!names[j].separated) {
            free(names);
            return 0;
          }
          duplicate = 1;
        }
      }
      if (!(count % 16)) {
        Capture *more = realloc(names, (count + 16) * sizeof *names);
        if (!more) {
          free(names);
          zx_error("cannot allocate capture names");
        }
        names = more;
      }
      names[count++] = (Capture){start, end - start, depth, ++number, 0};
    } else if (i + 1 == n || s[i + 1] != '?') {
      number++;
    }
    depth++;
  }
  /* PCRE takes the first set capture with a given name, even if it
   * belongs to an earlier repetition. Dispatch to the current capture. */
  for (int pass = 0; duplicate && pass < 2; pass++) {
    Replacement out = {pass ? compiled->heap->text : NULL, 0};
    for (size_t i = 0; i < n;) {
      size_t start = i++;
      if (s[start] == '\\' && i < n) {
        if (s[i] == 'k' && i + 1 < n && s[i + 1] == '<') {
          size_t key = i + 2, end = key, matches = 0;
          while (end < n && s[end] != '>') {
            end++;
          }
          for (size_t j = 0; j < count; j++) {
            if (names[j].length == end - key &&
                !memcmp(s + names[j].start, s + key, (end - key) * sizeof *s)) {
              char arm[64];
              snprintf(arm, sizeof arm, "%s(?C'R%zu')\\g{%zu}",
                       matches++ ? "|" : "(?:", names[j].number, names[j].number);
              regexp_emit(&out, arm);
            }
          }
          if (matches) {
            *mode |= RX_CALLOUT;
            regexp_emit(&out, ")");
            i = end + 1;
            continue;
          }
        }
        i++;
      }
      emit_units(&out, s + start, i - start);
    }
    if (!pass) {
      *compiled = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  free(names);
  return duplicate;
}

/* PCRE keeps captures from earlier repetitions, and permits a final empty
 * iteration. Track the consuming parent of each capture and reject empty
 * iterations of optional capturing groups while backtracking is still possible.
 * Lookarounds start a separate span, since their captures can lie outside it. */
static ZxValue regexp_repetitions(ZxRuntime *r, ZxValue source, unsigned *mode,
                                  ZxValue parents) {
  typedef struct {
    size_t open;
    uint32_t outer, capture;
  } Frame;

  const uint16_t *s = source.heap->text;
  size_t n = source.heap->length, groups = 0, depth = 0, guards = 0;
  for (size_t i = 0; i < n; i++) {
    groups += s[i] == '(';
  }
  if (!groups) {
    return source;
  }
  Frame *stack = allocate(groups * sizeof *stack);
  unsigned char *wrap = allocate(n);
  uint32_t parent = 0, capture = 0;
  int bracket = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '\\') {
      i++;
    } else if (s[i] == '[' && (!bracket || (*mode & RX_SETS))) {
      bracket++;
    } else if (bracket) {
      bracket -= s[i] == ']';
    } else if (s[i] == '(') {
      Frame *frame = &stack[depth++];
      *frame = (Frame){i, parent, 0};
      if (i + 1 == n || s[i + 1] != '?' ||
          (i + 3 < n && s[i + 2] == '<' && s[i + 3] != '=' && s[i + 3] != '!')) {
        frame->capture = ++capture;
        put_array_index(r, parents, capture, zx_number(parent));
        parent = capture;
      } else if (i + 2 < n && (s[i + 2] == '=' || s[i + 2] == '!' || s[i + 2] == '<')) {
        parent = 0;
      }
    } else if (s[i] == ')' && depth) {
      Frame frame = stack[--depth];
      parent = frame.outer;
      if (frame.capture && i + 1 < n &&
          (s[i + 1] == '*' || s[i + 1] == '?' ||
           (i + 3 < n && s[i + 1] == '{' && s[i + 2] == '0' && s[i + 3] == ','))) {
        wrap[frame.open] = wrap[i] = 1;
        guards++;
      }
    }
  }
  free(stack);
  ZxValue result = source;
  if (guards) {
    *mode |= RX_CALLOUT;
    const char open[] = "(?:", close[] = "(?C1))";
    const size_t width = sizeof open + sizeof close - 2;
    if (guards > (ZX_STRING_LIMIT - n) / width) {
      free(wrap);
      regexp_error(r, "regular expression is too long");
    }
    result = allocate_heap(r, ZX_STRING, n + guards * width, true);
    Replacement out = {result.heap->text, 0};
    for (size_t i = 0; i < n; i++) {
      if (wrap[i] && s[i] == '(') {
        regexp_emit(&out, open);
      }
      emit_units(&out, s + i, 1);
      if (wrap[i] && s[i] == ')') {
        regexp_emit(&out, close);
      }
    }
  }
  free(wrap);
  return result;
}

/* A leading lookbehind that captures a greedy run can be matched forwards
 * from the run boundary. Advance its end lazily to examine candidate match
 * positions in order. The left boundary prevents backtracking into a shorter
 * capture at the same position. \K keeps the run outside the overall span. */
static ZxValue regexp_leading_run(ZxRuntime *r, ZxValue source, unsigned *mode) {
  const uint16_t *s = source.heap->text;
  size_t n = source.heap->length, start = 5, end = start;
  if (n < 9 || s[0] != '(' || s[1] != '?' || s[2] != '<' || s[3] != '=' ||
      s[4] != '(') {
    return source;
  }
  if (s[start] == '[') {
    int depth = 1;
    for (end++; end < n && depth; end++) {
      if (s[end] == '\\') {
        end++;
      } else if (s[end] == '[' && (*mode & RX_SETS)) {
        depth++;
      } else if (s[end] == ']') {
        depth--;
      }
    }
  } else if (s[start] == '\\' && s[start + 1] && s[start + 1] < 128 &&
             strchr("dDwWsS", s[start + 1])) {
    end += 2;
  } else if (s[start] >= 128 || (s[start] && !strchr("^$\\*+?()[]{}|", s[start]))) {
    end += zx_text_pair_at(s, n, start) ? 2 : 1;
  }
  if (end == start || end + 2 >= n || (s[end] != '+' && s[end] != '*') ||
      s[end + 1] != ')' || s[end + 2] != ')') {
    return source;
  }
  *mode |= RX_PREFIX | RX_CALLOUT;
  ZxValue result = zx_void();
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? result.heap->text : NULL, 0};
    regexp_emit(&out, "(?<!");
    emit_units(&out, s + start, end - start);
    regexp_emit(&out, ")(");
    emit_units(&out, s + start, end - start + 1);
    regexp_emit(&out, "?)\\K(?C2)");
    emit_units(&out, s + end + 3, n - end - 3);
    if (!pass) {
      result = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  return result;
}

static ZxValue regexp_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue regexp_new(ZxRuntime *r, ZxValue pattern, ZxValue flags) {
  unsigned mode = 0;
  for (size_t i = 0; i < flags.heap->length; i++) {
    unsigned c = flags.heap->text[i];
    const char *f = c && c < 128 ? strchr(regexp_letters, c) : NULL;
    if (!f || (mode & (1u << (f - regexp_letters)))) {
      regexp_error(r, "invalid regular expression flags");
    }
    mode |= 1u << (f - regexp_letters);
  }
  if ((mode & RX_UNICODE) && (mode & RX_SETS)) {
    regexp_error(r, "u and v cannot be combined");
  }
  char ordered[9] = {0};
  size_t count = 0;
  for (int i = 0; i < 8; i++) {
    if (mode & (1u << i)) {
      ordered[count++] = regexp_letters[i];
    }
  }
  uint32_t options = PCRE2_ALT_BSUX | PCRE2_ALLOW_EMPTY_CLASS |
                     PCRE2_MATCH_UNSET_BACKREF | PCRE2_DOLLAR_ENDONLY |
                     PCRE2_NEVER_BACKSLASH_C;
  if (mode & RX_IGNORE) {
    options |= PCRE2_CASELESS;
  }
  if (mode & RX_MULTI) {
    options |= PCRE2_MULTILINE | PCRE2_ALT_CIRCUMFLEX;
  }
  if (mode & RX_DOT) {
    options |= PCRE2_DOTALL;
  }
  if (mode & (RX_UNICODE | RX_SETS)) {
    options |= PCRE2_UTF;
  }
#ifdef PCRE2_ALT_EXTENDED_CLASS
  if (mode & RX_SETS) {
    options |= PCRE2_ALT_EXTENDED_CLASS;
  }
#endif
  ZxValue names = zx_object(r, NULL, NULL, 0);
  ZxValue compiled = regexp_pattern(r, pattern, &mode, names, &options);
  compiled = regexp_leading_run(r, compiled, &mode);
  ZxValue parents = zx_array(r, NULL, 0);
  compiled = regexp_repetitions(r, compiled, &mode, parents);
  int error;
  PCRE2_SIZE at;
  pcre2_compile_context *context = RX(compile_context_create)(NULL);
  if (!context) {
    zx_error("cannot allocate regexp context");
  }
  RX(set_newline)(context, PCRE2_NEWLINE_ANY);
  uint32_t extra = (mode & (RX_UNICODE | RX_SETS)) ? PCRE2_EXTRA_ALT_BSUX
                                                   : PCRE2_EXTRA_BAD_ESCAPE_IS_LITERAL;
  RX(set_compile_extra_options)(context, extra);
  pcre2_code *code = RX(compile)(compiled.heap->text, compiled.heap->length, options,
                                 &error, &at, context);
  if (!code && error == PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME &&
      disjoint_capture_names(r, &compiled, &mode)) {
    code = RX(compile)(compiled.heap->text, compiled.heap->length,
                       options | PCRE2_DUPNAMES, &error, &at, context);
  }
  RX(compile_context_free)(context);
  if (!code) {
    uint16_t diagnostic[256];
    int size = RX(get_error_message)(error, diagnostic, 256);
    if (size < 0) {
      regexp_error(r, "invalid regular expression");
    }
    ZxValue msg = zx_string(r, diagnostic, size);
    zx_throw(r, error_new(r, ZX_BUILTIN_SYNTAX_ERROR, &msg, 1));
  }
  Regexp *re = allocate(sizeof *re);
  re->code = code;
  re->mode = mode;
  re->match = RX(match_data_create_from_pattern)(code, NULL);
  if (!re->match) {
    regexp_free(re);
    zx_error("cannot allocate regular expression match");
  }
  RX(pattern_info)(code, PCRE2_INFO_CAPTURECOUNT, &re->captures);
  re->parents = parents;
  /* PCRE reports names in lexical order. Keep the public keys in capture
   * order, including when a reference precedes its named group. */
  uint32_t named_count;
  RX(pattern_info)(code, PCRE2_INFO_NAMECOUNT, &named_count);
  if (named_count) {
    uint32_t width;
    PCRE2_SPTR table;
    RX(pattern_info)(code, PCRE2_INFO_NAMEENTRYSIZE, &width);
    RX(pattern_info)(code, PCRE2_INFO_NAMETABLE, &table);
    re->group_names = heap(r, ZX_ARRAY, re->captures + 1);
    for (uint32_t i = 0; i < named_count; i++) {
      PCRE2_SPTR entry = table + i * width;
      size_t index = 0;
      for (size_t j = 2; j < width && entry[j]; j++) {
        index = index * 10 + entry[j] - '0';
      }
      if (index >= names.heap->length) {
        regexp_free(re);
        regexp_error(r, "invalid regular expression capture name");
      }
      re->group_names.heap->items[entry[0]] = names.heap->keys[index];
    }
  }
  re->pattern = pattern;
  re->source = regexp_escape(r, pattern, 1);
  re->flags = zx_utf8(r, ordered);
  re->properties = zx_object(r, NULL, NULL, 0);
  object_info(r, re->properties)->prototype =
      intrinsic_prototype(r, zx_utf8(r, "RegExp"));
  builtin_field(r, re->properties, "lastIndex", zx_number(0), PROP_WRITE);
  return zx_userdata(r, &regexp_class, re,
                     zx_native_closure(r, regexp_access, NULL, 0));
}

typedef struct {
  ZxValue input;
  size_t start;
  int sticky;
  Regexp *re;
} RegexpSubject;

static int regexp_check(pcre2_callout_block *block, void *data) {
  RegexpSubject *subject = data;
  if (block->callout_number == 1) {
    size_t offset = block->capture_last * 2;
    return block->offset_vector[offset] == block->offset_vector[offset + 1];
  }
  size_t at = block->current_position;
  if (block->callout_number == 2) {
    return at < subject->start || (subject->sticky && at != subject->start);
  }
  int reference = block->callout_string_length && block->callout_string[0] == 'R';
  unsigned unit = 0;
  for (size_t i = reference; i < block->callout_string_length; i++) {
    unit = unit * 10 + block->callout_string[i] - '0';
  }
  if (reference) {
    if (unit > subject->re->captures || subject->re->group_names.type != ZX_ARRAY) {
      return 1;
    }
    ZxValue *names = subject->re->group_names.heap->items;
    PCRE2_SIZE *pairs = block->offset_vector;
    for (uint32_t i = 1; i < block->capture_top; i++) {
      if (i != unit && equal(names[i], names[unit]) && pairs[2 * i] != PCRE2_UNSET &&
          (unit >= block->capture_top || pairs[2 * unit] == PCRE2_UNSET ||
           pairs[2 * i + 1] > pairs[2 * unit + 1])) {
        return 1;
      }
    }
    return 0;
  }
  return at >= subject->input.heap->length || subject->input.heap->text[at] != unit;
}

static PCRE2_SIZE *regexp_find(ZxRuntime *r, Regexp *re, ZxValue input, size_t start) {
  if (start > input.heap->length) {
    return NULL;
  }
  if (start && (re->mode & (RX_UNICODE | RX_SETS)) &&
      zx_text_pair_at(input.heap->text, input.heap->length, start - 1)) {
    start--;
  }
  RegexpSubject subject = {input, start, re->mode & RX_STICKY, re};
  pcre2_match_context *context = NULL;
  if (re->mode & RX_CALLOUT) {
    context = RX(match_context_create)(NULL);
    if (!context) {
      zx_error("cannot allocate regular expression match context");
    }
    RX(set_callout)(context, regexp_check, &subject);
  }
  if (re->mode & (RX_UNICODE | RX_SETS)) {
    input = well_formed(r, input, 1);
  }
  int prefix = re->mode & RX_PREFIX;
  int found =
      RX(match)(re->code, input.heap->text, input.heap->length, prefix ? 0 : start,
                subject.sticky && !prefix ? PCRE2_ANCHORED : 0, re->match, context);
  if (context) {
    RX(match_context_free)(context);
  }
  if (found == PCRE2_ERROR_NOMATCH) {
    return NULL;
  }
  if (found < 0) {
    zx_error("regular expression match failed (%d)", found);
  }
  PCRE2_SIZE *pairs = RX(get_ovector_pointer)(re->match);
  for (size_t i = 1; i <= re->captures && i < re->parents.heap->length; i++) {
    size_t parent = (size_t)re->parents.heap->items[i].number;
    if (parent && parent < i &&
        (pairs[i * 2] < pairs[parent * 2] ||
         pairs[i * 2 + 1] > pairs[parent * 2 + 1])) {
      pairs[i * 2] = pairs[i * 2 + 1] = PCRE2_UNSET;
    }
  }
  return pairs;
}

static ZxValue regexp_captures(ZxRuntime *r, Regexp *re, ZxValue input,
                               PCRE2_SIZE *pairs, int indices) {
  ZxValue result = heap(r, ZX_ARRAY, re->captures + 1);
  for (uint32_t i = 0; i <= re->captures; i++) {
    size_t start = pairs[2 * i], end = pairs[2 * i + 1];
    if (start == PCRE2_UNSET) {
      continue;
    }
    if (indices) {
      ZxValue span[] = {zx_number(start), zx_number(end)};
      result.heap->items[i] = zx_array(r, span, 2);
    } else {
      result.heap->items[i] = zx_string(r, input.heap->text + start, end - start);
    }
  }
  ZxValue meta = zx_object(r, NULL, NULL, 0), groups = zx_void();
  result.heap->data = meta.heap;
  if (re->group_names.type == ZX_ARRAY) {
    groups = zx_object(r, NULL, NULL, 0);
    groups.heap->builtin = ZX_NULL_PROTOTYPE;
    for (uint32_t i = 1; i <= re->captures; i++) {
      ZxValue key = re->group_names.heap->items[i];
      if (key.type != ZX_STRING) {
        continue;
      }
      ZxValue capture = result.heap->items[i];
      if (capture.type != ZX_VOID || !own_field(r, groups, key)) {
        put_field(r, groups, key, capture);
      }
    }
  }
  put_field(r, meta, zx_utf8(r, "groups"), groups);
  if (!indices) {
    put_field(r, meta, zx_utf8(r, "index"), zx_number(pairs[0]));
    put_field(r, meta, zx_utf8(r, "input"), input);
    if (re->mode & RX_INDICES) {
      put_field(r, meta, zx_utf8(r, "indices"),
                regexp_captures(r, re, input, pairs, 1));
    }
  }
  return result;
}

static ZxValue regexp_exec(ZxRuntime *r, ZxValue pattern, ZxValue input) {
  Regexp *re = zx_userdata_data(pattern, &regexp_class);
  if (!re) {
    property_error(r, "RegExp.exec requires a regular expression");
  }
  int stateful = re->mode & (RX_GLOBAL | RX_STICKY);
  double last = regexp_length(r, read_field(r, pattern, "lastIndex"));
  size_t start = stateful ? (size_t)fmin(last, UINT32_MAX) : 0;
  PCRE2_SIZE *pairs = regexp_find(r, re, input, start);
  if (stateful) {
    zx_set(r, pattern, zx_utf8(r, "lastIndex"), zx_number(pairs ? pairs[1] : 0));
  }
  return pairs ? regexp_captures(r, re, input, pairs, 0) : zx_null();
}

static ZxValue regexp_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  ZxValue fields = regexp_fields(args[0]), key = property_key(r, args[1]);
  if (n == 3) {
    if (!record_write(r, fields, key, args[2], args[0])) {
      property_error(r, "cannot assign RegExp property");
    }
    return zx_void();
  }
  ZxValue value = read_record_as(r, fields, key, args[0]);
  if (native_function_is(r, value, regexp_call)) {
    ZxValue capture[] = {args[0], value.heap->items[1]};
    ZxValue bound = zx_native_closure(r, regexp_call, capture, 2);
    bound.heap->data = value.heap->data;
    return bound;
  }
  return value;
}

#undef RX_ICU
#undef RX_STRING
#undef RX_STRING_INNER
#undef RX
#else
static ZxValue regexp_fields(ZxValue target) {
  (void)target;
  return zx_void();
}

static ZxValue regexp_new(ZxRuntime *r, ZxValue pattern, ZxValue flags) {
  (void)pattern;
  (void)flags;
  property_error(r, "native regular expressions require PCRE2-16 on Linux");
  return zx_void();
}

static ZxValue regexp_exec(ZxRuntime *r, ZxValue pattern, ZxValue input) {
  (void)pattern;
  (void)input;
  property_error(r, "RegExp.exec requires a regular expression");
  return zx_void();
}
#endif

/* IsRegExp performs an observable symbol lookup even on real matchers. */
static int regexp_like(ZxRuntime *r, ZxValue value) {
  if (!proxy_object(value)) {
    return 0;
  }
  ZxValue match = zx_get(r, value, well_known_key(r, "match"));
  return match.type == ZX_VOID ? regexp_fields(value).type == ZX_OBJECT
                               : zx_truth(match);
}

static ZxValue regexp_create(ZxRuntime *r, ZxValue input, ZxValue flags, int called) {
  int like = regexp_like(r, input);
  if (called && like && flags.type == ZX_VOID &&
      equal(read_field(r, input, "constructor"), zx_builtin(r, ZX_BUILTIN_REGEXP))) {
    return input;
  }
  ZxValue values[] = {input, flags};
  ZxRoots roots = {r->roots, values, 2};
  r->roots = &roots;
#ifdef ZX_PCRE16
  Regexp *original = zx_userdata_data(input, &regexp_class);
  if (original) {
    values[0] = original->pattern;
    if (flags.type == ZX_VOID) {
      values[1] = original->flags;
    }
    like = 0;
  }
#endif
  if (like) {
    values[0] = read_field(r, input, "source");
    if (flags.type == ZX_VOID) {
      values[1] = read_field(r, input, "flags");
    }
  }
  for (int i = 0; i < 2; i++) {
    values[i] = values[i].type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, values[i]);
  }
  ZxValue result = regexp_new(r, values[0], values[1]);
  r->roots = roots.parent;
  return result;
}

static ZxValue regexp_construct(ZxRuntime *r, const ZxValue *args, size_t n) {
  return regexp_create(r, n ? args[0] : zx_void(), n > 1 ? args[1] : zx_void(), 0);
}

static ZxValue regexp_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ZxValue input = n ? args[0] : zx_void();
  if (id == ZX_BUILTIN_REGEXP_ESCAPE) {
    return regexp_escape(r, input, 0);
  }
  return regexp_create(r, input, n > 1 ? args[1] : zx_void(), 1);
}

static ZxValue regexp_getter(ZxRuntime *r, ZxValue receiver, int property) {
  if (property == 9) {
    char flags[9] = {0};
    size_t count = 0;
    for (int i = 0; i < 8; i++) {
      if (zx_truth(read_field(r, receiver, regexp_properties[i]))) {
        flags[count++] = regexp_letters[i];
      }
    }
    return zx_utf8(r, flags);
  }
#ifdef ZX_PCRE16
  Regexp *re = zx_userdata_data(receiver, &regexp_class);
  if (re) {
    return property == 8 ? re->source : zx_boolean(re->mode & (1u << property));
  }
#endif
  if (!equal(receiver, known_prototype(r, "RegExp"))) {
    property_error(r, "incompatible RegExp getter receiver");
  }
  return property == 8 ? zx_utf8(r, "(?:)") : zx_void();
}

static int regexp_has_flag(ZxValue flags, uint16_t flag) {
  for (size_t i = 0; i < flags.heap->length; i++) {
    if (flags.heap->text[i] == flag) {
      return 1;
    }
  }
  return 0;
}

static int regexp_unicode(ZxValue flags) {
  return regexp_has_flag(flags, 'u') || regexp_has_flag(flags, 'v');
}

/* RegExpExec deliberately gets exec again on each iteration. Guest code may
 * change both the function and the next position between two matches. */
static ZxValue regexp_run(ZxRuntime *r, ZxValue receiver, ZxValue input) {
  ZxValue exec = read_field(r, receiver, "exec");
  if (exec.type != ZX_FUNCTION || (native_function_is(r, exec, regexp_call) &&
                                   named(exec.heap->items[1], "exec"))) {
    return regexp_exec(r, receiver, input);
  }
  ZxRoots roots = {r->roots, &exec, 1};
  r->roots = &roots;
  ZxValue result = invoke_with_receiver(r, exec, receiver, &input, 1);
  r->roots = roots.parent;
  if (result.type != ZX_NULL && !proxy_object(result)) {
    property_error(r, "RegExp exec must return an object or null");
  }
  return result;
}

static size_t regexp_advance(ZxValue input, size_t index, int unicode) {
  return index +
         (unicode && zx_text_pair_at(input.heap->text, input.heap->length, index) ? 2
                                                                                  : 1);
}

static void regexp_advance_empty(ZxRuntime *r, ZxValue pattern, ZxValue input,
                                 int unicode) {
  double last = regexp_length(r, read_field(r, pattern, "lastIndex"));
  double next = last >= input.heap->length
                    ? last + 1
                    : regexp_advance(input, (size_t)last, unicode);
  zx_set(r, pattern, zx_utf8(r, "lastIndex"), zx_number(next));
}

static ZxValue regexp_search(ZxRuntime *r, ZxValue pattern, ZxValue input) {
  ZxValue live[] = {read_field(r, pattern, "lastIndex"), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (!same_value(live[0], zx_number(0))) {
    zx_set(r, pattern, zx_utf8(r, "lastIndex"), zx_number(0));
  }
  live[1] = regexp_run(r, pattern, input);
  if (!same_value(read_field(r, pattern, "lastIndex"), live[0])) {
    zx_set(r, pattern, zx_utf8(r, "lastIndex"), live[0]);
  }
  ZxValue result =
      live[1].type == ZX_NULL ? zx_number(-1) : read_field(r, live[1], "index");
  r->roots = roots.parent;
  return result;
}

/* Collect match objects before running replacers. For @@match only the
 * matched strings are returned, and a non-global result is passed through. */
static ZxValue regexp_matches(ZxRuntime *r, ZxValue pattern, ZxValue input,
                              int replace) {
  ZxValue flags = zx_text(r, read_field(r, pattern, "flags"));
  int global = regexp_has_flag(flags, 'g'), unicode = regexp_unicode(flags);
  if (!global && !replace) {
    return regexp_run(r, pattern, input);
  }
  if (global) {
    zx_set(r, pattern, zx_utf8(r, "lastIndex"), zx_number(0));
  }
  ZxValue live[] = {zx_array(r, NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue matches = live[0];
  for (;;) {
    live[1] = regexp_run(r, pattern, input);
    if (live[1].type == ZX_NULL) {
      break;
    }
    ZxValue text = global ? zx_text(r, zx_get(r, live[1], zx_number(0))) : zx_void();
    put_array_index(r, matches, matches.heap->length, replace ? live[1] : text);
    if (!global) {
      break;
    }
    if (!text.heap->length) {
      regexp_advance_empty(r, pattern, input, unicode);
    }
  }
  r->roots = roots.parent;
  return replace || matches.heap->length ? matches : zx_null();
}

static ZxValue regexp_next(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue *state = fn.heap->items;
  if (state[0].type == ZX_VOID) {
    return iterator_step(r, 1, zx_void());
  }
  ZxValue result = regexp_run(r, state[0], state[1]);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  if (result.type == ZX_NULL || !zx_truth(state[2])) {
    state[0] = zx_void();
  } else if (!zx_text(r, zx_get(r, result, zx_number(0))).heap->length) {
    regexp_advance_empty(r, state[0], state[1], zx_truth(state[3]));
  }
  r->roots = roots.parent;
  return result.type == ZX_NULL ? iterator_step(r, 1, zx_void())
                                : iterator_step(r, 0, result);
}

static ZxValue regexp_split(ZxRuntime *r, ZxValue splitter, ZxValue input,
                            ZxValue limit, int unicode) {
  uint32_t maximum =
      limit.type == ZX_VOID ? UINT32_MAX : uint32(property_number(r, limit));
  size_t size = input.heap->length, end = 0, at = 0;
  ZxValue result = zx_array(r, NULL, 0);
  ZxValue live[] = {result, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  while (at < size && result.heap->length < maximum) {
    zx_set(r, splitter, zx_utf8(r, "lastIndex"), zx_number(at));
    live[1] = regexp_run(r, splitter, input);
    size_t next =
        live[1].type == ZX_NULL
            ? end
            : (size_t)fmin(size,
                           regexp_length(r, read_field(r, splitter, "lastIndex")));
    if (next == end) {
      at = regexp_advance(input, at, unicode);
      continue;
    }
    put_array_index(r, result, result.heap->length,
                    zx_string(r, input.heap->text + end, at - end));
    if (result.heap->length == maximum) {
      break;
    }
    double length = regexp_length(r, read_field(r, live[1], "length"));
    for (size_t i = 1; i < length && result.heap->length < maximum; i++) {
      put_array_index(r, result, result.heap->length, zx_get(r, live[1], zx_number(i)));
    }
    at = end = next;
  }
  if (result.heap->length < maximum &&
      (size || regexp_run(r, splitter, input).type == ZX_NULL)) {
    put_array_index(r, result, result.heap->length,
                    zx_string(r, input.heap->text + end, size - end));
  }
  r->roots = roots.parent;
  return result;
}

/* @@split and @@matchAll construct an independent matcher via @@species.
 * Constructor lookup precedes flags coercion, including for empty inputs. */
static ZxValue regexp_copy_method(ZxRuntime *r, ZxValue pattern, ZxValue input,
                                  int split, ZxValue limit) {
  ZxValue live[] = {read_field(r, pattern, "constructor"), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (live[0].type != ZX_VOID) {
    if (!proxy_object(live[0])) {
      property_error(r, "invalid RegExp constructor");
    }
    live[0] = zx_get(r, live[0], well_known_key(r, "species"));
  }
  if (live[0].type == ZX_VOID || live[0].type == ZX_NULL) {
    live[0] = zx_builtin(r, ZX_BUILTIN_REGEXP);
  } else if (live[0].type != ZX_FUNCTION) {
    property_error(r, "invalid RegExp species");
  }
  live[1] = zx_text(r, read_field(r, pattern, "flags"));
  int unicode = regexp_unicode(live[1]);
  if (split && !regexp_has_flag(live[1], 'y')) {
    live[1] = zx_binary(r, 0, live[1], zx_utf8(r, "y"));
  }
  ZxValue params[] = {pattern, live[1]};
  if (equal(live[0], zx_builtin(r, ZX_BUILTIN_REGEXP))) {
    live[2] = regexp_construct(r, params, 2);
  } else {
    live[2] = zx_array(r, params, 2);
    ZxValue call[] = {live[0], live[2]};
    live[2] = reflection_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT, call, 2);
  }
  ZxValue result;
  if (split) {
    result = regexp_split(r, live[2], input, limit, unicode);
  } else {
    double last = regexp_length(r, read_field(r, pattern, "lastIndex"));
    zx_set(r, live[2], zx_utf8(r, "lastIndex"), zx_number(last));
    ZxValue state[] = {live[2], input, zx_boolean(regexp_has_flag(live[1], 'g')),
                       zx_boolean(unicode)};
    result =
        iterator_object(r, ITER_REGEXP, zx_native_closure(r, regexp_next, state, 4));
  }
  r->roots = roots.parent;
  return result;
}

/* Named substitutions are ordinary Gets, including on inherited properties
 * and primitive groups. Cache their strings so each getter runs only once. */
static ZxValue regexp_substitution(ZxRuntime *r, ZxValue replacement, ZxValue input,
                                   size_t at, size_t end, ZxValue captures,
                                   ZxValue groups) {
  if (groups.type == ZX_NULL) {
    property_error(r, "invalid named capture groups");
  }
  ZxValue cached = zx_array(r, NULL, 0), result = zx_void();
  ZxRoots roots = {r->roots, &cached, 1};
  r->roots = &roots;
  const uint16_t *text = replacement.heap->text;
  size_t length = replacement.heap->length;
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? result.heap->text : NULL, 0};
    size_t start = 0, index = 0;
    for (size_t i = 0; i + 1 < length; i++) {
      if (text[i] != '$') {
        continue;
      }
      uint16_t token = text[i + 1];
      if (token == '$') {
        i++;
        continue;
      }
      size_t last = i + 1;
      ZxValue part;
      if (token == '&') {
        part = captures.heap->items[0];
      } else if (token == '<' && groups.type != ZX_VOID) {
        while (last < length && text[last] != '>') {
          last++;
        }
        if (last == length) {
          continue;
        }
        if (!pass) {
          ZxValue key = zx_string(r, text + i + 2, last - i - 2);
          ZxValue group = zx_get(r, groups, key);
          put_array_index(r, cached, index,
                          group.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, group));
        }
        part = cached.heap->items[index++];
      } else {
        continue;
      }
      if (i > start) {
        ZxValue prefix = zx_string(r, text + start, i - start);
        substitute(&out, prefix, input, at, end, captures, zx_void());
      }
      emit_units(&out, part.heap->text, part.heap->length);
      i = last;
      start = i + 1;
    }
    ZxValue tail = start ? zx_string(r, text + start, length - start) : replacement;
    substitute(&out, tail, input, at, end, captures, zx_void());
    if (!pass) {
      result = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue regexp_replace(ZxRuntime *r, ZxValue input, ZxValue pattern,
                              ZxValue replacement) {
  int callback = replacement.type == ZX_FUNCTION;
  if (!callback) {
    replacement = zx_text(r, replacement);
  }
  ZxValue live[] = {replacement, zx_void(), zx_void(), zx_void(), zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  ZxValue matches = live[1] = regexp_matches(r, pattern, input, 1);
  ZxValue parts = live[4];
  size_t copied = 0;
  for (size_t i = 0; i < matches.heap->length; i++) {
    ZxValue match = matches.heap->items[i];
    double length = regexp_length(r, read_field(r, match, "length"));
    if (length > UINT32_MAX) {
      property_error(r, "too many RegExp captures");
    }
    size_t count = length ? (size_t)length : 1;
    ZxValue captures = live[2] = heap(r, ZX_ARRAY, count);
    ZxValue matched = captures.heap->items[0] =
        zx_text(r, zx_get(r, match, zx_number(0)));
    double index = trunc(property_number(r, read_field(r, match, "index")));
    size_t at = (size_t)fmin(input.heap->length, fmax(0, index));
    size_t end =
        at + (matched.heap->length < input.heap->length - at ? matched.heap->length
                                                             : input.heap->length - at);
    for (size_t j = 1; j < count; j++) {
      ZxValue part = zx_get(r, match, zx_number(j));
      captures.heap->items[j] = part.type == ZX_VOID ? part : zx_text(r, part);
    }
    ZxValue groups = live[3] = read_field(r, match, "groups"), part;
    if (callback) {
      put_array_index(r, captures, count++, zx_number(at));
      put_array_index(r, captures, count++, input);
      if (groups.type != ZX_VOID) {
        put_array_index(r, captures, count++, groups);
      }
      part = zx_text(r, invoke_with_receiver(r, replacement, zx_void(),
                                             captures.heap->items, count));
    } else {
      part = regexp_substitution(r, replacement, input, at, end, captures, groups);
    }
    if (at >= copied) {
      put_array_index(r, parts, parts.heap->length,
                      zx_string(r, input.heap->text + copied, at - copied));
      put_array_index(r, parts, parts.heap->length, part);
      copied = end;
    }
  }
  ZxValue tail = zx_string(r, input.heap->text + copied, input.heap->length - copied);
  put_array_index(r, parts, parts.heap->length, tail);
  ZxValue result =
      string_concat(r, zx_utf8(r, ""), parts.heap->items, parts.heap->length);
  r->roots = roots.parent;
  return result;
}

static ZxValue regexp_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue pattern = fn.heap->items[0], name = fn.heap->items[1];
  if (!proxy_object(pattern)) {
    property_error(r, "RegExp method requires an object");
  }
  if (name.type == ZX_NUMBER) {
    return regexp_getter(r, pattern, (int)name.number);
  }
  ZxValue live[] = {pattern, name, zx_void(), n > 1 ? args[1] : zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  ZxValue result;
  if (named(name, "toString")) {
    live[2] = zx_text(r, read_field(r, pattern, "source"));
    live[3] = zx_text(r, read_field(r, pattern, "flags"));
    ZxValue slash = zx_utf8(r, "/"), parts[] = {live[2], slash, live[3]};
    result = string_concat(r, slash, parts, 3);
  } else {
    ZxValue input = live[2] = zx_text(r, n ? args[0] : zx_void());
    if (named(name, "replace")) {
      result = regexp_replace(r, input, pattern, live[3]);
    } else if (named(name, "split") || named(name, "matchAll")) {
      result = regexp_copy_method(r, pattern, input, named(name, "split"), live[3]);
    } else if (named(name, "search")) {
      result = regexp_search(r, pattern, input);
    } else if (named(name, "match")) {
      result = regexp_matches(r, pattern, input, 0);
    } else if (named(name, "test")) {
      result = zx_boolean(regexp_run(r, pattern, input).type != ZX_NULL);
    } else {
      result = regexp_exec(r, pattern, input);
    }
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue regexp_string(ZxRuntime *r, ZxValue input, ZxValue name,
                             const ZxValue *args, size_t n) {
  int all = named(name, "matchAll");
  ZxValue pattern = n ? args[0] : zx_void();
  ZxValue live[] = {pattern, input, name, zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  if (all && regexp_like(r, pattern)) {
    ZxValue flags = read_field(r, pattern, "flags");
    if (flags.type == ZX_NULL || flags.type == ZX_VOID ||
        !regexp_has_flag(zx_text(r, flags), 'g')) {
      property_error(r, "matchAll requires a global regular expression");
    }
  }
  ZxValue key = well_known_key(r, all                    ? "matchAll"
                                  : named(name, "match") ? "match"
                                                         : "search");
  if (proxy_object(pattern)) {
    live[3] = zx_get(r, pattern, key);
  }
  if (live[3].type == ZX_VOID || live[3].type == ZX_NULL) {
    live[0] =
        regexp_new(r, pattern.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, pattern),
                   zx_utf8(r, all ? "g" : ""));
    live[3] = zx_get(r, live[0], key);
  }
  if (live[3].type != ZX_FUNCTION) {
    property_error(r, "non-callable RegExp method");
  }
  ZxValue result = invoke_with_receiver(r, live[3], live[0], &input, 1);
  r->roots = roots.parent;
  return result;
}
