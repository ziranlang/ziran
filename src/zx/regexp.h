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
  RX_STICKY = 128
};

typedef struct {
  pcre2_code *code;
  pcre2_match_data *match;
  ZxValue pattern, source, flags, properties;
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
  mark(re->pattern);
  mark(re->properties);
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

static ZxValue regexp_exec(ZxRuntime *r, ZxValue pattern, ZxValue input) {
  Regexp *re = zx_userdata_data(pattern, &regexp_class);
  if (!re) {
    property_error(r, "RegExp.exec requires a regular expression");
  }
  int stateful = re->mode & (RX_GLOBAL | RX_STICKY);
  double last = regexp_length(r, read_field(r, pattern, "lastIndex"));
  size_t start = stateful ? (size_t)fmin(last, UINT32_MAX) : 0;
  PCRE2_SIZE *pairs = regexp_find(re, input, start);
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
    return zx_native_closure(r, regexp_call, capture, 2);
  }
  return value;
}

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
  } else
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
         (unicode && pair_at(input.heap->text, input.heap->length, index) ? 2 : 1);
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
    ZxValue key = zx_utf8(r, "next"),
            next = zx_native_closure(r, regexp_next, state, 4);
    result = zx_object(r, &key, &next, 1);
    result.heap->builtin = ZX_ARRAY_ITERATOR;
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

static int regexp_replace(ZxRuntime *r, ZxValue input, ZxValue pattern,
                          ZxValue replacement, int all, ZxValue *result) {
  (void)all;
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
  *result = string_concat(r, zx_utf8(r, ""), parts.heap->items, parts.heap->length);
  r->roots = roots.parent;
  return 1;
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
      regexp_replace(r, input, pattern, live[3], 0, &result);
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
