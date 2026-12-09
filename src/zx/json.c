/* JSON operates on runtime values; it has no platform or application state. */
#include "json.h"
#include "../numeric_text.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  ZxRuntime *runtime;
  const uint16_t *text;
  size_t at, length;
  const char *error;
} Parser;

static void *memory(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static void skip(Parser *p) {
  while (p->at < p->length && (p->text[p->at] == ' ' || p->text[p->at] == '\n' ||
                               p->text[p->at] == '\r' || p->text[p->at] == '\t')) {
    p->at++;
  }
}

static int take(Parser *p, unsigned c) {
  if (p->at < p->length && p->text[p->at] == c) {
    p->at++;
    return 1;
  }
  return 0;
}

static ZxValue fail(Parser *p, const char *message) {
  if (!p->error) {
    p->error = message;
  }
  return zx_void();
}

static ZxValue string(Parser *p) {
  if (!take(p, '"')) {
    return fail(p, "expected string");
  }
  uint16_t *text = memory((p->length - p->at + 1) * sizeof *text);
  size_t n = 0;
  while (p->at < p->length) {
    unsigned c = p->text[p->at++];
    if (c == '"') {
      ZxValue result = zx_string(p->runtime, text, n);
      free(text);
      return result;
    }
    if (c < 32) {
      fail(p, "unescaped control character");
      break;
    }
    if (c == '\\') {
      if (p->at == p->length) {
        break;
      }
      c = p->text[p->at++];
      if (c == 'b') {
        c = '\b';
      } else if (c == 'f') {
        c = '\f';
      } else if (c == 'n') {
        c = '\n';
      } else if (c == 'r') {
        c = '\r';
      } else if (c == 't') {
        c = '\t';
      } else if (c == 'u') {
        c = 0;
        for (int i = 0; i < 4; i++) {
          if (p->at == p->length) {
            fail(p, "incomplete Unicode escape");
            break;
          }
          unsigned h = p->text[p->at++];
          if (h >= '0' && h <= '9') {
            h -= '0';
          } else if (h >= 'a' && h <= 'f') {
            h -= 'a' - 10;
          } else if (h >= 'A' && h <= 'F') {
            h -= 'A' - 10;
          } else {
            fail(p, "invalid Unicode escape");
            break;
          }
          c = c * 16 + h;
        }
        if (p->error) {
          break;
        }
      } else if (c != '"' && c != '\\' && c != '/') {
        fail(p, "invalid string escape");
        break;
      }
    }
    text[n++] = (uint16_t)c;
  }
  free(text);
  return fail(p, "unterminated string");
}

static int digit(Parser *p) {
  return p->at < p->length && p->text[p->at] >= '0' && p->text[p->at] <= '9';
}

static ZxValue number(Parser *p) {
  size_t start = p->at;
  take(p, '-');
  if (!take(p, '0')) {
    if (!digit(p)) {
      return fail(p, "expected number");
    }
    while (digit(p)) {
      p->at++;
    }
  }
  if (take(p, '.')) {
    if (!digit(p)) {
      return fail(p, "expected fractional digit");
    }
    while (digit(p)) {
      p->at++;
    }
  }
  if (take(p, 'e') || take(p, 'E')) {
    if (!take(p, '+')) {
      take(p, '-');
    }
    if (!digit(p)) {
      return fail(p, "expected exponent digit");
    }
    while (digit(p)) {
      p->at++;
    }
  }
  size_t n = p->at - start;
  char *ascii = memory(n + 1);
  for (size_t i = 0; i < n; i++) {
    ascii[i] = (char)p->text[start + i];
  }
  ascii[n] = 0;
  double value = ascii_strtod(ascii, NULL);
  free(ascii);
  return zx_number(value);
}

static int literal(Parser *p, const char *word) {
  size_t n = strlen(word);
  if (n > p->length - p->at) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (p->text[p->at + i] != (unsigned char)word[i]) {
      return 0;
    }
  }
  p->at += n;
  return 1;
}

static ZxValue value(Parser *p, unsigned depth) {
  skip(p);
  if (p->at == p->length) {
    return fail(p, "expected value");
  }
  if (depth > 512) {
    return fail(p, "JSON nesting exceeds 512");
  }
  unsigned c = p->text[p->at];
  if (c == '"') {
    return string(p);
  }
  if (c == '-' || (c >= '0' && c <= '9')) {
    return number(p);
  }
  if (literal(p, "true")) {
    return zx_boolean(1);
  }
  if (literal(p, "false")) {
    return zx_boolean(0);
  }
  if (literal(p, "null")) {
    return zx_null();
  }
  int object = c == '{';
  if (!object && c != '[') {
    return fail(p, "unexpected token");
  }
  p->at++;
  ZxValue result =
      object ? zx_object(p->runtime, NULL, NULL, 0) : zx_array(p->runtime, NULL, 0);
  skip(p);
  if (take(p, object ? '}' : ']')) {
    return result;
  }
  for (;;) {
    ZxValue key = zx_number((double)result.heap->length);
    if (object) {
      key = string(p);
      skip(p);
      if (!take(p, ':')) {
        return fail(p, "expected colon");
      }
    }
    if (p->error) {
      return zx_void();
    }
    ZxValue item = value(p, depth + 1);
    if (p->error) {
      return zx_void();
    }
    zx_set(p->runtime, result, key, item);
    skip(p);
    if (take(p, object ? '}' : ']')) {
      return result;
    }
    if (!take(p, ',')) {
      return fail(p, "expected comma or closing delimiter");
    }
    skip(p);
  }
}

ZxValue zx_json_parse(ZxRuntime *r, ZxValue input, int safe) {
  if (input.type != ZX_STRING) {
    zx_error("JSON parsing requires a string");
  }
  Parser p = {r, input.heap->text, 0, input.heap->length, NULL};
  ZxValue result = value(&p, 0);
  skip(&p);
  if (!p.error && p.at != p.length) {
    fail(&p, "unexpected trailing input");
  }
  if (!safe) {
    if (p.error) {
      zx_error("invalid JSON at %zu: %s", p.at, p.error);
    }
    return result;
  }
  ZxValue keys[] = {zx_utf8(r, "ok"), zx_utf8(r, "value"), zx_utf8(r, "error")};
  char error[128] = {0};
  if (p.error) {
    snprintf(error, sizeof error, "%s at %zu", p.error, p.at);
  }
  ZxValue values[] = {zx_boolean(!p.error), p.error ? zx_void() : result,
                      zx_utf8(r, error)};
  return zx_object(r, keys, values, 3);
}

typedef struct {
  uint16_t *text;
  size_t length, capacity;
  ZxHeap *ancestors[513];
} Writer;

static void put(Writer *w, unsigned c) {
  if (w->length == w->capacity) {
    size_t capacity = w->capacity ? w->capacity * 2 : 256;
    if (capacity < w->capacity || capacity > SIZE_MAX / sizeof *w->text) {
      zx_error("JSON size overflow");
    }
    uint16_t *grown = realloc(w->text, capacity * sizeof *w->text);
    if (!grown) {
      zx_error("out of memory");
    }
    w->text = grown;
    w->capacity = capacity;
  }
  w->text[w->length++] = (uint16_t)c;
}

static void ascii(Writer *w, const char *text) {
  while (*text) {
    put(w, (unsigned char)*text++);
  }
}

static void quoted(Writer *w, ZxValue value) {
  static const char hex[] = "0123456789abcdef";
  put(w, '"');
  for (size_t i = 0; i < value.heap->length; i++) {
    unsigned c = value.heap->text[i];
    if (c == '"' || c == '\\') {
      put(w, '\\');
      put(w, c);
    } else if (c == '\b') {
      ascii(w, "\\b");
    } else if (c == '\f') {
      ascii(w, "\\f");
    } else if (c == '\n') {
      ascii(w, "\\n");
    } else if (c == '\r') {
      ascii(w, "\\r");
    } else if (c == '\t') {
      ascii(w, "\\t");
    } else if (c < 32 || (c >= 0xd800 && c <= 0xdfff &&
                          !(c <= 0xdbff && i + 1 < value.heap->length &&
                            value.heap->text[i + 1] >= 0xdc00 &&
                            value.heap->text[i + 1] <= 0xdfff) &&
                          !(c >= 0xdc00 && i && value.heap->text[i - 1] >= 0xd800 &&
                            value.heap->text[i - 1] <= 0xdbff))) {
      ascii(w, "\\u");
      for (int shift = 12; shift >= 0; shift -= 4) {
        put(w, hex[(c >> shift) & 15]);
      }
    } else {
      put(w, c);
    }
  }
  put(w, '"');
}

static uint32_t numeric_key(ZxValue key) {
  if (!key.heap->length || key.heap->length > 10 ||
      (key.heap->length > 1 && key.heap->text[0] == '0')) {
    return UINT32_MAX;
  }
  uint64_t number = 0;
  for (size_t i = 0; i < key.heap->length; i++) {
    unsigned c = key.heap->text[i];
    if (c < '0' || c > '9') {
      return UINT32_MAX;
    }
    number = number * 10 + c - '0';
  }
  return number < UINT32_MAX ? (uint32_t)number : UINT32_MAX;
}

typedef struct {
  size_t index;
  uint32_t number;
} Property;

static int order(const void *left, const void *right) {
  const Property *a = left, *b = right;
  if (a->number != b->number) {
    return a->number < b->number ? -1 : 1;
  }
  return a->index < b->index ? -1 : a->index > b->index;
}

static Property *properties(ZxValue value) {
  size_t n = value.heap->length;
  Property *p = memory(n * sizeof *p);
  for (size_t i = 0; i < n; i++) {
    p[i] = (Property){i, numeric_key(value.heap->keys[i])};
  }
  qsort(p, n, sizeof *p, order);
  return p;
}

ZxValue zx_object_keys(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_OBJECT) {
    zx_error("Object.keys requires a record object");
  }
  Property *p = properties(value);
  ZxValue result = zx_array(r, NULL, 0);
  for (size_t i = 0; i < value.heap->length; i++) {
    zx_set(r, result, zx_number((double)i), value.heap->keys[p[i].index]);
  }
  free(p);
  return result;
}

static void write_value(ZxRuntime *r, Writer *w, ZxValue value, unsigned depth) {
  if (value.type == ZX_STRING) {
    quoted(w, value);
  } else if (value.type == ZX_NUMBER && isfinite(value.number)) {
    ZxValue s = zx_text(r, value);
    for (size_t i = 0; i < s.heap->length; i++) {
      put(w, s.heap->text[i]);
    }
  } else if (value.type == ZX_BOOLEAN) {
    ascii(w, value.number ? "true" : "false");
  } else if (value.type != ZX_ARRAY && value.type != ZX_OBJECT) {
    ascii(w, "null");
  } else {
    if (depth > 512) {
      zx_error("JSON nesting exceeds 512");
    }
    for (unsigned i = 0; i < depth; i++) {
      if (w->ancestors[i] == value.heap) {
        zx_error("cyclic JSON value");
      }
    }
    w->ancestors[depth] = value.heap;
    int object = value.type == ZX_OBJECT, separator = 0;
    Property *p = object ? properties(value) : NULL;
    put(w, object ? '{' : '[');
    for (size_t i = 0; i < value.heap->length; i++) {
      size_t index = object ? p[i].index : i;
      ZxValue item = value.heap->items[index];
      if (object && (item.type == ZX_VOID || item.type == ZX_FUNCTION)) {
        continue;
      }
      if (separator++) {
        put(w, ',');
      }
      if (object) {
        quoted(w, value.heap->keys[index]);
        put(w, ':');
      }
      write_value(r, w, item, depth + 1);
    }
    put(w, object ? '}' : ']');
    free(p);
  }
}

ZxValue zx_json_stringify(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_VOID || value.type == ZX_FUNCTION) {
    return zx_void();
  }
  Writer w = {0};
  write_value(r, &w, value, 0);
  ZxValue result = zx_string(r, w.text, w.length);
  free(w.text);
  return result;
}
