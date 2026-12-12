/* JSON operates on runtime values; it has no platform or application state. */
#include "json.h"
#include "../numeric_text.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { JSON_DEPTH_LIMIT = 512, JSON_LOCAL_FRAMES = 16 };

static const char json_depth_error[] = "JSON nesting exceeds 512";

typedef struct {
  ZxRuntime *runtime;
  const uint16_t *text;
  size_t at, length;
  const char *error;
  ZxValue keys[64];
  ZxValue pending_keys[64], pending_values[64];
  size_t pending_count;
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

static ZxValue unescaped_string(Parser *p, size_t start, size_t length, int key) {
  const uint16_t *text = p->text + start;
  if (!key || length > 32) {
    return zx_string(p->runtime, text, length);
  }
  unsigned hash = 2166136261u;
  for (size_t i = 0; i < length; i++) {
    hash = (hash ^ text[i]) * 16777619u;
  }
  ZxValue *slot = &p->keys[hash % (sizeof p->keys / sizeof p->keys[0])];
  if (slot->type == ZX_STRING && slot->heap->length == length &&
      !memcmp(slot->heap->text, text, length * sizeof *text)) {
    return *slot;
  }
  return *slot = zx_string(p->runtime, text, length);
}

static ZxValue string(Parser *p, int key) {
  if (!take(p, '"')) {
    return fail(p, "expected string");
  }
  size_t start = p->at;
  while (p->at < p->length) {
    unsigned c = p->text[p->at];
    if (c == '"') {
      size_t length = p->at++ - start;
      return unescaped_string(p, start, length, key);
    }
    if (c == '\\' || c < 32) {
      break;
    }
    p->at++;
  }
  size_t n = p->at - start;
  uint16_t local[128];
  uint16_t *text = local;
  size_t capacity = sizeof local / sizeof local[0];
  if (n >= capacity) {
    capacity = n + 1;
    text = memory(capacity * sizeof *text);
  }
  memcpy(text, p->text + start, n * sizeof *text);
  while (p->at < p->length) {
    unsigned c = p->text[p->at++];
    if (c == '"') {
      ZxValue result = zx_string(p->runtime, text, n);
      if (text != local) {
        free(text);
      }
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
    if (n == capacity) {
      capacity *= 2;
      uint16_t *grown = memory(capacity * sizeof *grown);
      memcpy(grown, text, n * sizeof *grown);
      if (text != local) {
        free(text);
      }
      text = grown;
    }
    text[n++] = (uint16_t)c;
  }
  if (text != local) {
    free(text);
  }
  return fail(p, "unterminated string");
}

static int digit(Parser *p) {
  return p->at < p->length && p->text[p->at] >= '0' && p->text[p->at] <= '9';
}

static ZxValue number(Parser *p) {
  size_t start = p->at;
  int negative = take(p, '-');
  size_t integer_start = p->at;
  if (!take(p, '0')) {
    if (!digit(p)) {
      return fail(p, "expected number");
    }
    while (digit(p)) {
      p->at++;
    }
  }
  size_t integer_end = p->at;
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
  if (p->at == integer_end && integer_end - integer_start <= 15) {
    uint64_t magnitude = 0;
    for (size_t i = integer_start; i < integer_end; i++) {
      magnitude = magnitude * 10 + p->text[i] - '0';
    }
    double result = (double)magnitude;
    return zx_number(negative ? -result : result);
  }
  size_t n = p->at - start;
  char local[128];
  char *ascii = n < sizeof local ? local : memory(n + 1);
  for (size_t i = 0; i < n; i++) {
    ascii[i] = (char)p->text[start + i];
  }
  ascii[n] = 0;
  double value = ascii_strtod(ascii, NULL);
  if (ascii != local) {
    free(ascii);
  }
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

typedef struct {
  ZxValue container, key;
  size_t start;
  int object;
} ParseFrame;

static void read_key(Parser *p, ParseFrame *frame) {
  skip(p);
  frame->key = string(p, 1);
  skip(p);
  if (!take(p, ':')) {
    fail(p, "expected colon");
  }
}

static ZxValue flush_object(Parser *p, size_t start) {
  ZxValue result = zx_object(p->runtime, p->pending_keys + start,
                             p->pending_values + start, p->pending_count - start);
  p->pending_count = start;
  return result;
}

static void add_member(Parser *p, ParseFrame *frame, ZxValue item) {
  ZxValue key = frame->key;
  if (frame->container.type == ZX_VOID) {
    size_t at = frame->start;
    for (; at < p->pending_count; at++) {
      ZxHeap *prior = p->pending_keys[at].heap;
      if (prior == key.heap ||
          (prior->length == key.heap->length &&
           !memcmp(prior->text, key.heap->text, prior->length * sizeof *prior->text))) {
        p->pending_values[at] = item;
        return;
      }
    }
    if (at < sizeof p->pending_keys / sizeof p->pending_keys[0]) {
      p->pending_keys[at] = key;
      p->pending_values[at] = item;
      p->pending_count++;
      return;
    }
    frame->container = flush_object(p, frame->start);
  }
  zx_set(p->runtime, frame->container, key, item);
}

static ZxValue atom(Parser *p, unsigned c) {
  if (c == '"') {
    return string(p, 0);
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
  return fail(p, "unexpected token");
}

static ZxValue parse_value(Parser *p) {
  ParseFrame local[JSON_LOCAL_FRAMES], *frames = local;
  size_t depth = 0;
  ZxValue result = zx_void();
  while (!p->error) {
    skip(p);
    if (p->at == p->length) {
      result = fail(p, "expected value");
      break;
    }
    if (depth > JSON_DEPTH_LIMIT) {
      result = fail(p, json_depth_error);
      break;
    }
    unsigned c = p->text[p->at];
    if (c == '{' || c == '[') {
      int object = c == '{';
      p->at++;
      skip(p);
      if (take(p, object ? '}' : ']')) {
        result = object ? zx_object(p->runtime, NULL, NULL, 0)
                        : zx_array(p->runtime, NULL, 0);
      } else {
        if (frames == local && depth == JSON_LOCAL_FRAMES) {
          frames = memory((JSON_DEPTH_LIMIT + 1) * sizeof *frames);
          memcpy(frames, local, sizeof local);
        }
        ZxValue container = object ? zx_void() : zx_array(p->runtime, NULL, 0);
        ParseFrame *frame = &frames[depth++];
        *frame = (ParseFrame){container, zx_void(), p->pending_count, object};
        if (object) {
          read_key(p, frame);
        }
        continue;
      }
    } else {
      result = atom(p, c);
      if (p->error) {
        break;
      }
    }
    while (depth) {
      ParseFrame *frame = &frames[depth - 1];
      if (frame->object) {
        add_member(p, frame, result);
      } else {
        ZxValue array = frame->container;
        zx_set(p->runtime, array, zx_number((double)array.heap->length), result);
      }
      skip(p);
      if (!take(p, frame->object ? '}' : ']')) {
        if (!take(p, ',')) {
          fail(p, "expected comma or closing delimiter");
        } else if (frame->object) {
          read_key(p, frame);
        }
        break;
      }
      result = frame->container.type == ZX_VOID ? flush_object(p, frame->start)
                                                : frame->container;
      depth--;
    }
    if (!depth) {
      break;
    }
  }
  if (frames != local) {
    free(frames);
  }
  return p->error ? zx_void() : result;
}

ZxValue zx_json_parse(ZxRuntime *r, ZxValue input, int safe) {
  if (input.type != ZX_STRING) {
    zx_error("JSON parsing requires a string");
  }
  Parser p = {.runtime = r, .text = input.heap->text, .length = input.heap->length};
  ZxValue result = parse_value(&p);
  skip(&p);
  if (!p.error && p.at != p.length) {
    fail(&p, "unexpected trailing input");
  }
  if (!safe) {
    if (p.error) {
      char error[160];
      snprintf(error, sizeof error, "invalid JSON at %zu: %s", p.at, p.error);
      ZxValue message = zx_utf8(r, error);
      zx_throw(r, zx_call(r, zx_builtin(r, ZX_BUILTIN_SYNTAX_ERROR), &message, 1));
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
} Writer;

static void reserve(Writer *w, size_t extra) {
  if (extra > SIZE_MAX / sizeof *w->text - w->length) {
    zx_error("JSON size overflow");
  }
  size_t needed = w->length + extra;
  if (needed > w->capacity) {
    size_t capacity = w->capacity ? w->capacity * 2 : 256;
    if (capacity < needed || capacity > SIZE_MAX / sizeof *w->text) {
      capacity = needed;
    }
    uint16_t *grown = realloc(w->text, capacity * sizeof *w->text);
    if (!grown) {
      zx_error("out of memory");
    }
    w->text = grown;
    w->capacity = capacity;
  }
}

static void put(Writer *w, unsigned c) {
  if (w->length == w->capacity) {
    reserve(w, 1);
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
  const uint16_t *text = value.heap->text;
  size_t length = value.heap->length;
  put(w, '"');
  /* Copy while scanning. Nested JSON otherwise issues a separate memcpy for
   * every short run between escaped quotes. */
  reserve(w, length);
  for (size_t i = 0; i < length; i++) {
    unsigned c = text[i];
    if (c >= 32 && c != '"' && c != '\\') {
      if (c < 0xd800 || c > 0xdfff) {
        w->text[w->length++] = (uint16_t)c;
        continue;
      }
      if (c <= 0xdbff && i + 1 < length && text[i + 1] >= 0xdc00 &&
          text[i + 1] <= 0xdfff) {
        w->text[w->length++] = (uint16_t)c;
        w->text[w->length++] = text[++i];
        continue;
      }
    }
    /* Even a six-unit escape must leave room for the remaining input. */
    if (w->capacity - w->length < length - i + 5) {
      reserve(w, length - i + 5);
    }
    switch (c) {
    case '"':
    case '\\':
      put(w, '\\');
      put(w, c);
      break;
    case '\b':
      ascii(w, "\\b");
      break;
    case '\f':
      ascii(w, "\\f");
      break;
    case '\n':
      ascii(w, "\\n");
      break;
    case '\r':
      ascii(w, "\\r");
      break;
    case '\t':
      ascii(w, "\\t");
      break;
    default:
      ascii(w, "\\u");
      for (int shift = 12; shift >= 0; shift -= 4) {
        put(w, hex[(c >> shift) & 15]);
      }
    }
  }
  put(w, '"');
}

static uint32_t numeric_key(ZxValue key) {
  if (key.type != ZX_STRING || !key.heap->length || key.heap->length > 10 ||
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
  size_t first = 0;
  while (first < n && numeric_key(value.heap->keys[first]) == UINT32_MAX) {
    first++;
  }
  if (first == n) {
    return NULL;
  }
  Property *p = memory(n * sizeof *p);
  for (size_t i = 0; i < n; i++) {
    p[i] = (Property){i, i < first ? UINT32_MAX : numeric_key(value.heap->keys[i])};
  }
  qsort(p, n, sizeof *p, order);
  return p;
}

ZxValue zx_object_keys(ZxRuntime *r, ZxValue value) {
  return zx_object_names(r, value, 0);
}

ZxValue zx_object_names(ZxRuntime *r, ZxValue value, int include_hidden) {
  if (value.type == ZX_ARRAY) {
    ZxValue result = zx_array(r, NULL, 0);
    for (size_t i = 0; i < value.heap->length; i++) {
      ZxValue index = zx_number((double)i);
      if (zx_has(r, value, index)) {
        zx_set(r, result, zx_number(result.heap->length), zx_text(r, index));
      }
    }
    return result;
  }
  if (value.type != ZX_OBJECT) {
    zx_error("Object.keys requires a record object or array");
  }
  Property *p = properties(value);
  ZxValue result = zx_array(r, NULL, 0);
  for (size_t i = 0; i < value.heap->length; i++) {
    ZxValue key = value.heap->keys[p ? p[i].index : i];
    if (key.type == ZX_STRING && (include_hidden || zx_enumerable(r, value, key))) {
      zx_set(r, result, zx_number(result.heap->length), key);
    }
  }
  free(p);
  return result;
}

typedef struct {
  ZxHeap *heap;
  ZxValue keys;
  size_t next;
  int object, separated;
} WriteFrame;

static int write_scalar(Writer *w, ZxValue value) {
  if (value.type == ZX_STRING) {
    quoted(w, value);
  } else if (value.type == ZX_NUMBER && isfinite(value.number)) {
    char number[128];
    zx_format_number(value.number, number, sizeof number);
    ascii(w, number);
  } else if (value.type == ZX_BOOLEAN) {
    ascii(w, value.number ? "true" : "false");
  } else if (value.type != ZX_ARRAY && value.type != ZX_OBJECT) {
    ascii(w, "null");
  } else {
    return 0;
  }
  return 1;
}

static int write_next(ZxRuntime *r, Writer *w, WriteFrame *frame, ZxValue *value) {
  while (frame->next <
         (frame->object ? frame->keys.heap->length : frame->heap->length)) {
    size_t index = frame->next++;
    ZxValue key = frame->object ? frame->keys.heap->items[index] : zx_void();
    ZxValue item = frame->object ? zx_get(r, (ZxValue){ZX_OBJECT, 0, frame->heap}, key)
                                 : frame->heap->items[index];
    if (zx_is_symbol(item)) {
      item = zx_void();
    }
    if (frame->object && (item.type == ZX_VOID || item.type == ZX_FUNCTION)) {
      continue;
    }
    if (frame->separated) {
      put(w, ',');
    }
    frame->separated = 1;
    if (frame->object) {
      quoted(w, key);
      put(w, ':');
    }
    *value = item;
    return 1;
  }
  return 0;
}

static const char *write_value(ZxRuntime *r, Writer *w, ZxValue value) {
  ZxValue live[2 * (JSON_DEPTH_LIMIT + 1)];
  ZxRoots roots = {r->roots, live, 0};
  r->roots = &roots;
  WriteFrame local[JSON_LOCAL_FRAMES], *frames = local;
  size_t depth = 0;
  const char *error = NULL;
  do {
    if (!write_scalar(w, value)) {
      if (depth > JSON_DEPTH_LIMIT) {
        error = json_depth_error;
        break;
      }
      for (size_t i = 0; i < depth; i++) {
        if (frames[i].heap == value.heap) {
          error = "cyclic JSON value";
          break;
        }
      }
      if (error) {
        break;
      }
      if (frames == local && depth == JSON_LOCAL_FRAMES) {
        frames = memory((JSON_DEPTH_LIMIT + 1) * sizeof *frames);
        memcpy(frames, local, sizeof local);
      }
      int object = value.type == ZX_OBJECT;
      ZxValue keys = object ? zx_object_keys(r, value) : zx_void();
      live[depth * 2] = value;
      live[depth * 2 + 1] = keys;
      frames[depth++] = (WriteFrame){value.heap, keys, 0, object, 0};
      roots.count = 2 * depth;
      put(w, object ? '{' : '[');
    }
    while (depth && !write_next(r, w, &frames[depth - 1], &value)) {
      WriteFrame *frame = &frames[--depth];
      put(w, frame->object ? '}' : ']');
      roots.count = 2 * depth;
    }
  } while (depth);
  r->roots = roots.parent;
  if (frames != local) {
    free(frames);
  }
  return error;
}

ZxValue zx_json_stringify(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_VOID || value.type == ZX_FUNCTION) {
    return zx_void();
  }
  Writer w = {0};
  const char *error = write_value(r, &w, value);
  if (error) {
    free(w.text);
    zx_error("%s", error);
  }
  ZxValue result = zx_string(r, w.text, w.length);
  free(w.text);
  return result;
}
