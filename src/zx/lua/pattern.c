#include "library.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Lua 5.1 patterns: character classes, sets, quantifiers, anchors, captures,
   position captures, back references, %b balances and %f frontiers. */

enum {
  MAX_CAPTURES = 32,
  MAX_DEPTH = 200,
  CAPTURE_UNFINISHED = -1,
  CAPTURE_POSITION = -2
};

typedef struct {
  const char *source_start, *source_end, *pattern_end;
  int depth, level;

  struct {
    const char *start;
    ptrdiff_t length;
  } capture[MAX_CAPTURES];
} Match;

static const char *match(Match *m, const char *s, const char *p);

static int check_capture(Match *m, int l) {
  l -= '1';
  if (l < 0 || l >= m->level || m->capture[l].length == CAPTURE_UNFINISHED) {
    zx_error("invalid capture index");
  }
  return l;
}

static int capture_to_close(Match *m) {
  int level = m->level;
  for (level--; level >= 0; level--) {
    if (m->capture[level].length == CAPTURE_UNFINISHED) {
      return level;
    }
  }
  zx_error("invalid pattern capture");
}

static const char *class_end(Match *m, const char *p) {
  if (*p++ == '%') {
    if (p >= m->pattern_end) {
      zx_error("malformed pattern (ends with '%%')");
    }
    return p + 1;
  }
  if (p[-1] == '[') {
    if (*p == '^') {
      p++;
    }
    do {
      if (p >= m->pattern_end) {
        zx_error("malformed pattern (missing ']')");
      }
      if (*(p++) == '%' && p < m->pattern_end) {
        p++;
      }
    } while (*p != ']');
    return p + 1;
  }
  return p;
}

static int single_class(int c, int class_letter) {
  int result;
  switch (tolower(class_letter)) {
  case 'a':
    result = isalpha(c);
    break;
  case 'c':
    result = iscntrl(c);
    break;
  case 'd':
    result = isdigit(c);
    break;
  case 'l':
    result = islower(c);
    break;
  case 'p':
    result = ispunct(c);
    break;
  case 's':
    result = isspace(c);
    break;
  case 'u':
    result = isupper(c);
    break;
  case 'w':
    result = isalnum(c);
    break;
  case 'x':
    result = isxdigit(c);
    break;
  case 'z':
    result = c == 0;
    break;
  default:
    return class_letter == c;
  }
  if (isupper(class_letter)) {
    result = !result;
  }
  return result != 0;
}

static int match_set(int c, const char *p, const char *end) {
  int negate = 1;
  if (*(p + 1) == '^') {
    negate = 0;
    p++;
  }
  while (++p < end) {
    if (*p == '%') {
      p++;
      if (single_class(c, (unsigned char)*p)) {
        return negate;
      }
    } else if (*(p + 1) == '-' && p + 2 < end) {
      p += 2;
      if ((unsigned char)*(p - 2) <= c && c <= (unsigned char)*p) {
        return negate;
      }
    } else if ((unsigned char)*p == c) {
      return negate;
    }
  }
  return !negate;
}

static int single_match(Match *m, const char *s, const char *p, const char *ep) {
  if (s >= m->source_end) {
    return 0;
  }
  int c = (unsigned char)*s;
  switch (*p) {
  case '.':
    return 1;
  case '%':
    return single_class(c, (unsigned char)*(p + 1));
  case '[':
    return match_set(c, p, ep - 1);
  default:
    return (unsigned char)*p == c;
  }
}

static const char *match_balance(Match *m, const char *s, const char *p) {
  if (p + 1 >= m->pattern_end) {
    zx_error("malformed pattern (missing arguments to '%%b')");
  }
  if (s >= m->source_end || *s != *p) {
    return NULL;
  }
  int open = *p, close = *(p + 1), count = 1;
  while (++s < m->source_end) {
    if (*s == close) {
      if (--count == 0) {
        return s + 1;
      }
    } else if (*s == open) {
      count++;
    }
  }
  return NULL;
}

static const char *max_expand(Match *m, const char *s, const char *p, const char *ep) {
  ptrdiff_t i = 0;
  while (single_match(m, s + i, p, ep)) {
    i++;
  }
  while (i >= 0) {
    const char *result = match(m, s + i, ep + 1);
    if (result) {
      return result;
    }
    i--;
  }
  return NULL;
}

static const char *min_expand(Match *m, const char *s, const char *p, const char *ep) {
  for (;;) {
    const char *result = match(m, s, ep + 1);
    if (result) {
      return result;
    }
    if (single_match(m, s, p, ep)) {
      s++;
    } else {
      return NULL;
    }
  }
}

static const char *start_capture(Match *m, const char *s, const char *p, int what) {
  if (m->level >= MAX_CAPTURES) {
    zx_error("too many captures");
  }
  m->capture[m->level].start = s;
  m->capture[m->level].length = what;
  m->level++;
  const char *result = match(m, s, p);
  if (!result) {
    m->level--;
  }
  return result;
}

static const char *end_capture(Match *m, const char *s, const char *p) {
  int l = capture_to_close(m);
  m->capture[l].length = s - m->capture[l].start;
  const char *result = match(m, s, p);
  if (!result) {
    m->capture[l].length = CAPTURE_UNFINISHED;
  }
  return result;
}

static const char *match_capture(Match *m, const char *s, int l) {
  l = check_capture(m, l);
  size_t length = (size_t)m->capture[l].length;
  if ((size_t)(m->source_end - s) >= length &&
      !memcmp(m->capture[l].start, s, length)) {
    return s + length;
  }
  return NULL;
}

static const char *match(Match *m, const char *s, const char *p) {
  if (++m->depth > MAX_DEPTH) {
    zx_error("pattern too complex");
  }
  const char *result = NULL;
  for (;;) {
    if (p == m->pattern_end) {
      result = s;
      break;
    }
    if (*p == '(') {
      result = *(p + 1) == ')' ? start_capture(m, s, p + 2, CAPTURE_POSITION)
                               : start_capture(m, s, p + 1, CAPTURE_UNFINISHED);
      break;
    }
    if (*p == ')') {
      result = end_capture(m, s, p + 1);
      break;
    }
    if (*p == '$' && p + 1 == m->pattern_end) {
      result = s == m->source_end ? s : NULL;
      break;
    }
    if (*p == '%' && *(p + 1) == 'b') {
      s = match_balance(m, s, p + 2);
      if (s) {
        p += 4;
        continue;
      }
      result = NULL;
      break;
    }
    if (*p == '%' && *(p + 1) == 'f') {
      p += 2;
      if (*p != '[') {
        zx_error("missing '[' after '%%f' in pattern");
      }
      const char *ep = class_end(m, p);
      int previous = s == m->source_start ? 0 : (unsigned char)*(s - 1);
      int current = s < m->source_end ? (unsigned char)*s : 0;
      if (!match_set(previous, p, ep - 1) && match_set(current, p, ep - 1)) {
        p = ep;
        continue;
      }
      result = NULL;
      break;
    }
    if (*p == '%' && isdigit((unsigned char)*(p + 1))) {
      s = match_capture(m, s, (unsigned char)*(p + 1));
      if (s) {
        p += 2;
        continue;
      }
      result = NULL;
      break;
    }
    const char *ep = class_end(m, p);
    int matched = single_match(m, s, p, ep);
    char quantifier = ep < m->pattern_end ? *ep : 0;
    if (quantifier == '?') {
      if (matched) {
        result = match(m, s + 1, ep + 1);
        if (result) {
          break;
        }
      }
      p = ep + 1;
      continue;
    }
    if (quantifier == '*') {
      result = max_expand(m, s, p, ep);
      break;
    }
    if (quantifier == '+') {
      result = matched ? max_expand(m, s + 1, p, ep) : NULL;
      break;
    }
    if (quantifier == '-') {
      result = min_expand(m, s, p, ep);
      break;
    }
    if (!matched) {
      result = NULL;
      break;
    }
    s++;
    p = ep;
  }
  m->depth--;
  return result;
}

static ZxValue capture_value(ZxRuntime *r, Match *m, int i, const char *s,
                             const char *e) {
  if (i >= m->level) {
    if (i == 0) {
      return zx_lua_string(r, s, (size_t)(e - s));
    }
    zx_error("invalid capture index");
  }
  ptrdiff_t length = m->capture[i].length;
  if (length == CAPTURE_UNFINISHED) {
    zx_error("unfinished capture");
  }
  if (length == CAPTURE_POSITION) {
    return zx_number((double)(m->capture[i].start - m->source_start + 1));
  }
  return zx_lua_string(r, m->capture[i].start, (size_t)length);
}

static size_t captures(ZxRuntime *r, Match *m, const char *s, const char *e,
                       ZxValue *out, int whole_if_none) {
  size_t count = m->level == 0 && whole_if_none ? 1 : (size_t)m->level;
  for (size_t i = 0; i < count; i++) {
    out[i] = capture_value(r, m, (int)i, s, e);
  }
  return count;
}

static int special(const char *p, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (strchr("^$*+?.([%-", p[i])) {
      return 1;
    }
  }
  return 0;
}

static size_t start_index(long long init, size_t length) {
  if (init < 0) {
    init = (long long)length + init + 1;
  }
  if (init < 1) {
    init = 1;
  }
  return (size_t)init - 1;
}

static ZxValue find_or_match(ZxRuntime *r, const ZxValue *args, size_t n, int find,
                             int first, const char *name) {
  /* Search reads immutable strings without entering Lua. A repeated search
     at a new offset can reuse the byte view of the entire subject. */
  ZxValue subject = lua_check_byte_string(r, args, n, 0, name);
  /* Converting a numeric pattern can call Lua while subject is borrowed. */
  ZxRoots roots = {r->roots, &subject, 1};
  r->roots = &roots;
  ZxValue pattern_value = lua_check_byte_string(r, args, n, 1, name);
  r->roots = roots.parent;
  size_t length = subject.heap->length, pattern_length = pattern_value.heap->length;
  const char *s = zx_byte_view(r, subject);
  const char *p = zx_byte_view(r, pattern_value);
  size_t init = start_index(lua_optional_integer(args, n, 2, 1, name), length);
  ZxValue result = zx_void();
  if (init > length) {
    return result;
  }
  if (find && (zx_lua_truth(lua_argument(args, n, 3)) || !special(p, pattern_length))) {
    const char *found = NULL;
    if (pattern_length == 0) {
      found = s + init;
    } else if (pattern_length == 1) {
      found = memchr(s + init, (unsigned char)*p, length - init);
    } else {
      for (size_t i = init; i + pattern_length <= length; i++) {
        if (!memcmp(s + i, p, pattern_length)) {
          found = s + i;
          break;
        }
      }
    }
    if (found) {
      if (first) {
        return zx_number((double)(found - s) + 1);
      }
      ZxValue positions[] = {
          zx_number((double)(found - s) + 1),
          zx_number((double)(found - s + (ptrdiff_t)pattern_length))};
      result = zx_lua_pack(r, positions, 2);
    }
    return result;
  }
  Match m = {
      .source_start = s, .source_end = s + length, .pattern_end = p + pattern_length};
  const char *pattern = p;
  int anchor = *pattern == '^';
  if (anchor) {
    pattern++;
  }
  const char *cursor = s + init;
  do {
    m.level = 0;
    m.depth = 0;
    const char *end = match(&m, cursor, pattern);
    if (end) {
      ZxValue values[MAX_CAPTURES + 2];
      size_t count = 0;
      if (find) {
        /* A malformed capture still has to raise its usual error. */
        if (first && !m.level) {
          return zx_number((double)(cursor - s) + 1);
        }
        values[count++] = zx_number((double)(cursor - s) + 1);
        values[count++] = zx_number((double)(end - s));
        count += captures(r, &m, cursor, end, values + count, 0);
      } else {
        count = captures(r, &m, cursor, end, values, 1);
      }
      result = lua_values(r, values, count);
      break;
    }
  } while (cursor++ < m.source_end && !anchor);
  return result;
}

static ZxValue lua_find(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return find_or_match(r, args, n, 1, 0, "find");
}

static ZxValue find_first(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n >= 4 && args[0].type == ZX_STRING && args[0].heap->builtin == ZX_HEAP_BYTES &&
      args[1].type == ZX_STRING && args[1].heap->builtin == ZX_HEAP_BYTES &&
      args[1].heap->length == 1 && args[2].type == ZX_NUMBER && args[2].number == 1 &&
      zx_lua_truth(args[3])) {
    size_t length = args[0].heap->length;
    const uint16_t *text = args[0].heap->text;
    uint16_t byte = args[1].heap->text[0];
    for (size_t i = 0; i < length; ++i) {
      if (text[i] == byte) {
        return zx_number((double)i + 1);
      }
    }
    return zx_void();
  }
  return find_or_match(r, args, n, 1, 1, "find");
}

static ZxValue lua_match(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return find_or_match(r, args, n, 0, 0, "match");
}

static ZxValue gmatch_step(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue subject = self.heap->items[0], pattern = self.heap->items[1];
  size_t position = (size_t)self.heap->items[2].number;
  size_t length, pattern_length;
  char *s = zx_to_utf8_bytes(r, subject, &length);
  char *p = zx_to_utf8_bytes(r, pattern, &pattern_length);
  Match m = {
      .source_start = s, .source_end = s + length, .pattern_end = p + pattern_length};
  ZxValue result = zx_void();
  for (const char *cursor = s + position; cursor <= m.source_end; cursor++) {
    m.level = 0;
    m.depth = 0;
    const char *end = match(&m, cursor, p);
    if (end) {
      size_t next = (size_t)(end - s);
      if (end == cursor) {
        next++;
      }
      self.heap->items[2] = zx_number((double)next);
      ZxValue values[MAX_CAPTURES];
      size_t count = captures(r, &m, cursor, end, values, 1);
      result = lua_values(r, values, count);
      break;
    }
  }
  if (result.type == ZX_VOID) {
    self.heap->items[2] = zx_number((double)length + 1);
  }
  free(s);
  free(p);
  return result;
}

static ZxValue lua_gmatch(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t length;
  char *s = lua_check_bytes(r, args, n, 0, &length, "gmatch");
  ZxValue subject = zx_lua_string(r, s, length);
  free(s);
  char *p = lua_check_bytes(r, args, n, 1, &length, "gmatch");
  ZxValue pattern = zx_lua_string(r, p, length);
  free(p);
  ZxValue state[] = {subject, pattern, zx_number(0)};
  return zx_native_closure(r, gmatch_step, state, 3);
}

typedef struct {
  char *data;
  size_t length, capacity;
} Buffer;

static void append(Buffer *b, const char *data, size_t length) {
  if (b->length + length > b->capacity) {
    size_t capacity = b->capacity ? b->capacity : 64;
    while (capacity < b->length + length) {
      capacity *= 2;
    }
    b->data = realloc(b->data, capacity);
    if (!b->data) {
      zx_error("out of memory");
    }
    b->capacity = capacity;
  }
  memcpy(b->data + b->length, data, length);
  b->length += length;
}

static void append_value(ZxRuntime *r, Buffer *b, ZxValue value, const char *s,
                         const char *e) {
  if (!zx_lua_truth(value)) {
    append(b, s, (size_t)(e - s));
    return;
  }
  if (value.type != ZX_STRING && value.type != ZX_NUMBER) {
    zx_error("invalid replacement value (a %s)", lua_type_name(value));
  }
  size_t length;
  char *text = zx_to_utf8_bytes(r, zx_lua_bytes(r, zx_lua_tostring(r, value)), &length);
  append(b, text, length);
  free(text);
}

static ZxValue lua_gsub(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t length, pattern_length, replacement_length = 0;
  char *s = lua_check_bytes(r, args, n, 0, &length, "gsub");
  char *p = lua_check_bytes(r, args, n, 1, &pattern_length, "gsub");
  ZxValue replacement = lua_argument(args, n, 2);
  char *text = NULL;
  if (replacement.type == ZX_STRING || replacement.type == ZX_NUMBER) {
    text = lua_check_bytes(r, args, n, 2, &replacement_length, "gsub");
  } else if (replacement.type != ZX_TABLE && replacement.type != ZX_FUNCTION) {
    lua_type_error(2, "gsub", "string/function/table", replacement);
  }
  long long limit = lua_optional_integer(args, n, 3, (long long)length + 1, "gsub");
  const char *pattern = p;
  int anchor = *pattern == '^';
  if (anchor) {
    pattern++;
  }
  Match m = {
      .source_start = s, .source_end = s + length, .pattern_end = p + pattern_length};
  Buffer out = {0};
  const char *cursor = s;
  long long count = 0;
  while (count < limit) {
    m.level = 0;
    m.depth = 0;
    const char *end = match(&m, cursor, pattern);
    if (end) {
      count++;
      if (text) {
        for (size_t i = 0; i < replacement_length; i++) {
          if (text[i] != '%') {
            append(&out, text + i, 1);
            continue;
          }
          i++;
          if (i >= replacement_length) {
            zx_error("invalid use of '%%' in replacement string");
          }
          if (!isdigit((unsigned char)text[i])) {
            append(&out, text + i, 1);
          } else if (text[i] == '0') {
            append(&out, cursor, (size_t)(end - cursor));
          } else {
            ZxValue capture = capture_value(r, &m, text[i] - '1', cursor, end);
            append_value(r, &out, capture, cursor, end);
          }
        }
      } else {
        ZxValue first = capture_value(r, &m, 0, cursor, end);
        ZxValue value;
        if (replacement.type == ZX_TABLE) {
          value = zx_lua_index(r, replacement, first);
        } else {
          ZxValue values[MAX_CAPTURES];
          size_t total = captures(r, &m, cursor, end, values, 1);
          value = zx_lua_call(r, 0, replacement, values, total);
        }
        append_value(r, &out, value, cursor, end);
      }
    }
    if (end && end > cursor) {
      cursor = end;
    } else if (cursor < m.source_end) {
      append(&out, cursor, 1);
      cursor++;
    } else {
      break;
    }
    if (anchor) {
      break;
    }
  }
  append(&out, cursor, (size_t)(m.source_end - cursor));
  ZxValue results[] = {zx_lua_string(r, out.data ? out.data : "", out.length),
                       zx_number((double)count)};
  free(out.data);
  free(s);
  free(p);
  free(text);
  return zx_lua_pack(r, results, 2);
}

static const LuaFunctionEntry pattern_functions[] = {{"find", lua_find},
                                                     {"match", lua_match},
                                                     {"gmatch", lua_gmatch},
                                                     {"gsub", lua_gsub},
                                                     {NULL, NULL}};

void lua_string_patterns(ZxRuntime *r, ZxValue string_table) {
  lua_set_functions(r, string_table, pattern_functions);
  zx_register_first(r, lua_find, find_first);
}
