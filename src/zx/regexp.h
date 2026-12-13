/* RegExp operates on UTF-16 offsets. In ordinary mode even a lone surrogate
 * is a matchable code unit. Only u and v request Unicode code points. */
#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_PORTABLE) &&            \
    defined(__has_include)
#if __has_include(<pcre2.h>)
#define ZX_PCRE16 1
#define PCRE2_CODE_UNIT_WIDTH 16
#include <pcre2.h>
#include <dlfcn.h>
#include <pthread.h>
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
      if (!literal && pair_at(p, n, i)) {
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

/* The flag accessors are own, configurable, non-enumerable properties.
 * Accessing a flag on RegExp.prototype itself produces undefined. */
static ZxValue regexp_flag(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)r;
  (void)fn;
  (void)args;
  (void)n;
  return zx_void();
}

static void initialize_regexp_prototype(ZxRuntime *r, ZxValue prototype) {
  for (size_t i = 0; i < sizeof regexp_properties / sizeof *regexp_properties; i++) {
    ZxValue name = zx_utf8(r, regexp_properties[i]);
    put_field(r, prototype, name, zx_void());
    PropertyState state = {.flags = PROP_ACCESSOR | PROP_CONFIG,
                           .get = zx_native_closure(r, regexp_flag, NULL, 0)};
    save_state(r, prototype, name, state);
  }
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
static const char regexp_letters[] = "dgimsuvy";

enum {
  RX_INDICES = 1,
  RX_GLOBAL = 2,
  RX_IGNORE = 4,
  RX_MULTI = 8,
  RX_DOT = 16,
  RX_UNICODE = 32,
  RX_SETS = 64,
  RX_STICKY = 128
};

typedef struct {
  pcre2_code *code;
  pcre2_match_data *match;
  ZxValue source, flags, last, properties;
  unsigned mode;
  uint32_t captures, names, entry_size;
  PCRE2_SPTR table;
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
  mark(re->last);
  mark(re->properties);
}

static const ZxClass regexp_class = {"RegExp", regexp_free, regexp_mark};

static void regexp_error(ZxRuntime *r, const char *message) {
  ZxValue msg = zx_utf8(r, message);
  zx_throw(r, error_new(r, ZX_BUILTIN_SYNTAX_ERROR, &msg, 1));
}

/* Translate Unicode category aliases only inside an unescaped property
 * escape. Retain the source text for .source and constructor cloning. */
static ZxValue regexp_pattern(ZxRuntime *r, ZxValue source, unsigned mode) {
  const uint16_t *text = source.heap->text;
  size_t n = source.heap->length, start = 0;
  ZxValue copy = zx_void();
  Replacement out = {0};
  int bracket = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned c = text[i];
    if (c == '[') {
      bracket = 1;
    }
    if (c == ']') {
      bracket = 0;
    }
    if (!bracket && c == '(' && i + 1 < n) {
      if (text[i + 1] == '*') {
        regexp_error(r, "invalid regular expression group");
      }
      if (text[i + 1] == '?' && i + 2 < n &&
          (text[i + 2] > 127 || !strchr(":=!<ims-", text[i + 2]))) {
        regexp_error(r, "invalid regular expression group");
      }
    }
    if (c != '\\' || ++i >= n) {
      continue;
    }
    c = text[i];
#ifdef ZX_INTL_CATEGORY
    if ((mode & (RX_UNICODE | RX_SETS)) && (c == 'p' || c == 'P') && i + 1 < n &&
        text[i + 1] == '{') {
      size_t j = i + 2, used = 0;
      char name[96];
      while (j < n && text[j] && text[j] < 128 && text[j] != '}' &&
             used + 1 < sizeof name) {
        name[used++] = (char)text[j++];
      }
      if (j == n || text[j] != '}') {
        continue;
      }
      name[used] = 0;
      const char *alias = intl_category(name);
      if (!alias || !strcmp(alias, name)) {
        continue;
      }
      if (copy.type == ZX_VOID) {
        copy = allocate_heap(r, ZX_STRING, n, true);
        out.text = copy.heap->text;
      }
      emit_units(&out, text + start, i + 2 - start);
      for (size_t k = 0; alias[k]; k++) {
        out.text[out.length++] = (unsigned char)alias[k];
      }
      start = j;
      i = j;
    }
#else
    (void)mode;
#endif
  }
  if (copy.type == ZX_VOID) {
    return source;
  }
  emit_units(&out, text + start, n - start);
  copy.heap->length = out.length;
  out.text[out.length] = 0;
  return copy;
}

/* PCRE2's duplicate-name option is broader than JavaScript. Check that
 * every pair of same-name captures is separated by an alternative in a
 * common enclosing group. A bar in a nested group does not qualify. */
static int disjoint_capture_names(ZxValue pattern) {
  typedef struct {
    size_t start, length, depth;
    int separated;
  } Capture;

  const uint16_t *s = pattern.heap->text;
  size_t n = pattern.heap->length, count = 0, depth = 0;
  int in_class = 0, duplicate = 0;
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
      names[count++] = (Capture){start, end - start, depth, 0};
    }
    depth++;
  }
  free(names);
  return duplicate;
}

static ZxValue regexp_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue regexp_new(ZxRuntime *r, ZxValue pattern, ZxValue flags) {
  Regexp *original = zx_userdata_data(pattern, &regexp_class);
  if (original) {
    pattern = original->source;
    if (flags.type == ZX_VOID) {
      flags = original->flags;
    }
  }
  pattern = pattern.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, pattern);
  flags = flags.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, flags);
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
  ZxValue compiled = regexp_pattern(r, pattern, mode);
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
      disjoint_capture_names(compiled)) {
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
  RX(pattern_info)(code, PCRE2_INFO_NAMECOUNT, &re->names);
  RX(pattern_info)(code, PCRE2_INFO_NAMEENTRYSIZE, &re->entry_size);
  RX(pattern_info)(code, PCRE2_INFO_NAMETABLE, &re->table);
  re->source = regexp_escape(r, pattern, 1);
  re->flags = zx_utf8(r, ordered);
  re->last = zx_number(0);
  re->properties = zx_object(r, NULL, NULL, 0);
  return zx_userdata(r, &regexp_class, re,
                     zx_native_closure(r, regexp_access, NULL, 0));
}

static size_t regexp_start(ZxRuntime *r, Regexp *re) {
  ZxValue value = ordinary_primitive(r, re->last, 0);
  double x = trunc(zx_builtin_number(r, &value, 1).number);
  return !(x > 0) ? 0 : x > UINT32_MAX ? UINT32_MAX : (size_t)x;
}

static size_t regexp_advance(Regexp *re, ZxValue input, size_t index) {
  return index + ((re->mode & (RX_UNICODE | RX_SETS)) &&
                          pair_at(input.heap->text, input.heap->length, index)
                      ? 2
                      : 1);
}

static PCRE2_SIZE *regexp_find(Regexp *re, ZxValue input, size_t start) {
  if (start > input.heap->length) {
    return NULL;
  }
  if (start && (re->mode & (RX_UNICODE | RX_SETS)) &&
      pair_at(input.heap->text, input.heap->length, start - 1)) {
    start--;
  }
  int found = RX(match)(re->code, input.heap->text, input.heap->length, start,
                        (re->mode & RX_STICKY) ? PCRE2_ANCHORED : 0, re->match, NULL);
  if (found == PCRE2_ERROR_NOMATCH) {
    return NULL;
  }
  if (found < 0) {
    zx_error("regular expression match failed (%d)", found);
  }
  return RX(get_ovector_pointer)(re->match);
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
  if (re->names) {
    groups = zx_object(r, NULL, NULL, 0);
    groups.heap->builtin = ZX_NULL_PROTOTYPE;
    for (uint32_t i = 0; i < re->names; i++) {
      PCRE2_SPTR entry = re->table + i * re->entry_size;
      size_t n = 1;
      while (n < re->entry_size && entry[n]) {
        n++;
      }
      ZxValue key = zx_string(r, entry + 1, n - 1),
              capture = result.heap->items[entry[0]];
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

static ZxValue regexp_exec(ZxRuntime *r, Regexp *re, ZxValue input, int test) {
  int stateful = re->mode & (RX_GLOBAL | RX_STICKY);
  PCRE2_SIZE *pairs = regexp_find(re, input, stateful ? regexp_start(r, re) : 0);
  if (stateful) {
    re->last = zx_number(pairs ? pairs[1] : 0);
  }
  if (test) {
    return zx_boolean(pairs != NULL);
  }
  return pairs ? regexp_captures(r, re, input, pairs, 0) : zx_null();
}

static ZxValue regexp_string(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);

static ZxValue regexp_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  Regexp *re = zx_userdata_data(fn.heap->items[0], &regexp_class);
  ZxValue name = fn.heap->items[1];
  if (named(name, "replace")) {
    ZxValue result;
    regexp_replace(r, zx_text(r, n ? args[0] : zx_void()), fn.heap->items[0],
                   n > 1 ? args[1] : zx_void(), 0, &result);
    return result;
  }
  if (named(name, "match") || named(name, "matchAll") || named(name, "search")) {
    return regexp_string(r, zx_text(r, n ? args[0] : zx_void()), name, fn.heap->items,
                         1);
  }
  if (named(name, "toString")) {
    ZxValue slash = zx_utf8(r, "/"), parts[] = {re->source, slash, re->flags};
    return string_concat(r, slash, parts, 3);
  }
  return regexp_exec(r, re, zx_text(r, n ? args[0] : zx_void()), named(name, "test"));
}

static ZxValue regexp_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  Regexp *re = zx_userdata_data(args[0], &regexp_class);
  ZxValue name = args[1];
  if (n == 3) {
    if (named(name, "lastIndex")) {
      re->last = args[2];
      return zx_void();
    }
    if (named(name, "source") || named(name, "flags")) {
      property_error(r, "read-only RegExp property");
    }
    for (int i = 0; i < 8; ++i) {
      if (named(name, regexp_properties[i])) {
        property_error(r, "read-only RegExp property");
      }
    }
    put_field(r, re->properties, name, args[2]);
    return zx_void();
  }
  if (own_field(r, re->properties, name)) {
    return raw_field(r, re->properties, name);
  }
  if (named(name, "lastIndex")) {
    return re->last;
  }
  if (named(name, "source")) {
    return re->source;
  }
  if (named(name, "flags")) {
    return re->flags;
  }
  for (int i = 0; i < 8; i++) {
    if (named(name, regexp_properties[i])) {
      return zx_boolean(re->mode & (1u << i));
    }
  }
  if (zx_is_symbol(name)) {
    static const char *const methods[] = {"match", "matchAll", "search", "replace"};
    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
      ZxValue key = zx_utf8(r, methods[i]);
      if (equal(name, raw_field(r, r->well_known_symbols, key))) {
        ZxValue captures[] = {args[0], key};
        return zx_native_closure(r, regexp_call, captures, 2);
      }
    }
  }
  if (named(name, "exec") || named(name, "test") || named(name, "toString")) {
    return zx_native_closure(r, regexp_call, args, 2);
  }
  return zx_void();
}

static ZxValue regexp_next(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue *state = fn.heap->items, input = state[1];
  Regexp *re = zx_userdata_data(state[0], &regexp_class);
  if (state[2].type == ZX_VOID) {
    return iterator_step(r, 1, zx_void());
  }
  PCRE2_SIZE *pairs = regexp_find(re, input, (size_t)state[2].number);
  if (!pairs) {
    state[2] = zx_void();
    return iterator_step(r, 1, zx_void());
  }
  state[2] =
      zx_number(pairs[1] == pairs[0] ? regexp_advance(re, input, pairs[1]) : pairs[1]);
  return iterator_step(r, 0, regexp_captures(r, re, input, pairs, 0));
}

static ZxValue regexp_string(ZxRuntime *r, ZxValue input, ZxValue name,
                             const ZxValue *args, size_t n) {
  int all = named(name, "matchAll");
  ZxValue pattern = n ? args[0] : zx_void();
  Regexp *re = zx_userdata_data(pattern, &regexp_class);
  if (!re) {
    pattern = regexp_new(r, pattern, all ? zx_utf8(r, "g") : zx_void());
    re = zx_userdata_data(pattern, &regexp_class);
  }
  if (all) {
    if (!(re->mode & RX_GLOBAL)) {
      property_error(r, "matchAll requires a global regular expression");
    }
    ZxValue captures[] = {pattern, input, zx_number(regexp_start(r, re))};
    ZxValue key = zx_utf8(r, "next"),
            next = zx_native_closure(r, regexp_next, captures, 3);
    ZxValue iterator = zx_object(r, &key, &next, 1);
    iterator.heap->builtin = ZX_ARRAY_ITERATOR;
    return iterator;
  }
  if (named(name, "search")) {
    PCRE2_SIZE *pairs = regexp_find(re, input, 0);
    return zx_number(pairs ? (double)pairs[0] : -1);
  }
  if (!(re->mode & RX_GLOBAL)) {
    return regexp_exec(r, re, input, 0);
  }
  ZxValue result = zx_array(r, NULL, 0);
  re->last = zx_number(0);
  for (size_t at = 0; at <= input.heap->length;) {
    PCRE2_SIZE *pairs = regexp_find(re, input, at);
    if (!pairs) {
      break;
    }
    zx_set(r, result, zx_number(result.heap->length),
           zx_string(r, input.heap->text + pairs[0], pairs[1] - pairs[0]));
    at = pairs[0] == pairs[1] ? regexp_advance(re, input, pairs[1]) : pairs[1];
  }
  return result.heap->length ? result : zx_null();
}

/* Snapshot all matches before invoking guest code. A callback may execute
 * the same RegExp again, replacing its match vector and lastIndex. */
static int regexp_replace(ZxRuntime *r, ZxValue input, ZxValue pattern,
                          ZxValue replacement, int all, ZxValue *result) {
  Regexp *re = zx_userdata_data(pattern, &regexp_class);
  if (!re) {
    return 0;
  }
  int global = re->mode & RX_GLOBAL;
  if (all && !global) {
    property_error(r, "replaceAll requires a global regular expression");
  }
  int callback = replacement.type == ZX_FUNCTION;
  if (!callback) {
    replacement = zx_text(r, replacement);
  }
  ZxValue live[] = {input,
                    pattern,
                    replacement,
                    zx_array(r, NULL, 0),
                    zx_void(),
                    zx_utf8(r, "index"),
                    zx_utf8(r, "groups")};
  ZxRoots roots = {r->roots, live, 7};
  r->roots = &roots;
  ZxValue matches = live[3];
  if (global) {
    re->last = zx_number(0);
  }
  for (;;) {
    ZxValue exec = raw_field(r, re->properties, zx_utf8(r, "exec"));
    ZxValue match;
    if (exec.type == ZX_FUNCTION) {
      live[4] = invoke_with_receiver(r, exec, pattern, &input, 1);
      if (live[4].type == ZX_NULL) {
        break;
      }
      if (!proxy_object(live[4])) {
        property_error(r, "RegExp exec must return an object or null");
      }
      ZxValue length =
          ordinary_primitive(r, zx_get(r, live[4], zx_utf8(r, "length")), 0);
      double count = trunc(zx_builtin_number(r, &length, 1).number);
      if (count > UINT32_MAX) {
        property_error(r, "too many RegExp captures");
      }
      match = heap(r, ZX_ARRAY, count >= 1 ? (size_t)count : 1);
      zx_set(r, matches, zx_number(matches.heap->length), match);
      for (size_t i = 0; i < match.heap->length; ++i) {
        ZxValue part = zx_get(r, live[4], zx_number(i));
        match.heap->items[i] = i && part.type == ZX_VOID
                                   ? part
                                   : zx_text(r, ordinary_primitive(r, part, 1));
      }
      ZxValue index = ordinary_primitive(r, zx_get(r, live[4], live[5]), 0);
      double at = trunc(zx_builtin_number(r, &index, 1).number);
      ZxValue meta = zx_object(r, NULL, NULL, 0);
      match.heap->data = meta.heap;
      put_field(r, meta, live[5], zx_number(fmin(input.heap->length, fmax(0, at))));
      put_field(r, meta, live[6], zx_get(r, live[4], live[6]));
    } else {
      match = regexp_exec(r, re, input, 0);
      if (match.type != ZX_NULL) {
        zx_set(r, matches, zx_number(matches.heap->length), match);
      }
    }
    if (match.type == ZX_NULL) {
      break;
    }
    if (!global) {
      break;
    }
    if (!match.heap->items[0].heap->length) {
      ZxValue current = ordinary_primitive(r, re->last, 0);
      double last = trunc(zx_builtin_number(r, &current, 1).number);
      last = fmin(9007199254740991., fmax(0, last));
      re->last = zx_number(last >= input.heap->length
                               ? last + 1
                               : regexp_advance(re, input, (size_t)last));
    }
  }
  ZxValue offset = live[5], names = live[6];
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? live[4].heap->text : NULL, 0};
    size_t copied = 0;
    for (size_t i = 0; i < matches.heap->length; i++) {
      ZxValue match = matches.heap->items[i];
      ZxValue index = zx_get(r, match, offset), groups = zx_get(r, match, names);
      size_t at = (size_t)index.number;
      if (at < copied) {
        continue;
      }
      emit_units(&out, input.heap->text + copied, at - copied);
      size_t consumed = match.heap->items[0].heap->length;
      copied = consumed < input.heap->length - at ? at + consumed : input.heap->length;
      if (!callback) {
        substitute(&out, replacement, input, at, copied, match, groups);
        continue;
      }
      if (!pass) {
        size_t count = match.heap->length;
        size_t argc = count + 2 + (groups.type == ZX_OBJECT);
        ZxScratch scratch;
        ZxValue *args = zx_scratch_begin(r, &scratch, argc);
        memcpy(args, match.heap->items, count * sizeof *args);
        args[count] = index;
        args[count + 1] = input;
        if (groups.type == ZX_OBJECT) {
          args[count + 2] = groups;
        }
        ZxValue part = zx_text(r, zx_call(r, replacement, args, argc));
        zx_scratch_end(r, &scratch);
        /* Preserve the full match for measuring offsets in pass two. */
        zx_set(r, match, zx_number(count), part);
      }
      ZxValue part = match.heap->items[match.heap->length - 1];
      emit_units(&out, part.heap->text, part.heap->length);
    }
    emit_units(&out, input.heap->text + copied, input.heap->length - copied);
    if (!pass) {
      live[4] = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  *result = live[4];
  r->roots = roots.parent;
  return 1;
}

#undef RX
#else
static int regexp_replace(ZxRuntime *r, ZxValue input, ZxValue pattern,
                          ZxValue replacement, int all, ZxValue *result) {
  (void)r;
  (void)input;
  (void)pattern;
  (void)replacement;
  (void)all;
  (void)result;
  return 0;
}

static ZxValue regexp_new(ZxRuntime *r, ZxValue pattern, ZxValue flags) {
  (void)pattern;
  (void)flags;
  property_error(r, "native regular expressions require PCRE2-16 on Linux");
  return zx_void();
}

static ZxValue regexp_string(ZxRuntime *r, ZxValue input, ZxValue name,
                             const ZxValue *args, size_t n) {
  (void)input;
  (void)name;
  (void)args;
  (void)n;
  return regexp_new(r, zx_void(), zx_void());
}
#endif
static ZxValue regexp_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ZxValue input = n ? args[0] : zx_void();
  if (id == ZX_BUILTIN_REGEXP_ESCAPE) {
    return regexp_escape(r, input, 0);
  }
  return regexp_new(r, input, n > 1 ? args[1] : zx_void());
}
