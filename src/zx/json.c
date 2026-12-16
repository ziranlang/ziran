/* JSON operates on runtime values; it has no platform or application state. */
#include "json.h"
#include "../numeric_text.h"
#include "heap.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__x86_64__) && defined(__SSE2__) &&                                        \
    (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)
#include <emmintrin.h>
#define JSON_SSE2 1

/* The source and any destination must fit eight units. Commit only the
 * prefix before the first special unit, overwriting any speculative copy.
 * Parsing accepts raw surrogates. Writing must check their pairing. */
static inline unsigned plain_prefix(const uint16_t *src, uint16_t *dst, int writing) {
  __m128i words = _mm_loadu_si128((const __m128i *)src);
  if (dst) {
    _mm_storeu_si128((__m128i *)dst, words);
  }
  /* Shifting unsigned lanes by five maps just U+0000..001F to zero. */
  __m128i quotes = words, slashes = words, controls = words;
  __asm__("pcmpeqw %[quote], %[q]\n\t"
          "pcmpeqw %[slash], %[s]\n\t"
          "psrlw $5, %[c]\n\t"
          "pcmpeqw %[zero], %[c]\n\t"
          "por %[s], %[q]\n\t"
          "por %[c], %[q]"
          : [q] "+&x"(quotes), [s] "+&x"(slashes), [c] "+&x"(controls)
          : [quote] "x"(_mm_set1_epi16('"')), [slash] "x"(_mm_set1_epi16('\\')),
            [zero] "x"(_mm_setzero_si128()));
  if (writing) {
    __m128i surrogates =
        _mm_cmpeq_epi16(_mm_srli_epi16(words, 11), _mm_set1_epi16(0xd800 >> 11));
    quotes = _mm_or_si128(quotes, surrogates);
  }
  unsigned mask = _mm_movemask_epi8(quotes);
  return mask ? (unsigned)__builtin_ctz(mask) / 2 : 8;
}
#endif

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
  int track_source;
  ZxValue record;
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

static unsigned unicode_escape(Parser *p) {
  /* A zero entry marks an invalid digit. Decode in order so errors
   * still report the first invalid or missing unit. */
  static const unsigned char hex[] = {
      ['0'] = 1,  ['1'] = 2,  ['2'] = 3,  ['3'] = 4,  ['4'] = 5,  ['5'] = 6,
      ['6'] = 7,  ['7'] = 8,  ['8'] = 9,  ['9'] = 10, ['a'] = 11, ['b'] = 12,
      ['c'] = 13, ['d'] = 14, ['e'] = 15, ['f'] = 16, ['A'] = 11, ['B'] = 12,
      ['C'] = 13, ['D'] = 14, ['E'] = 15, ['F'] = 16};
  unsigned c = 0;
  size_t count = p->length - p->at;
  if (count > 4) {
    count = 4;
  }
  for (size_t i = 0; i < count; i++) {
    unsigned h = p->text[p->at + i];
    if (h >= sizeof hex || !hex[h]) {
      p->at += i + 1;
      fail(p, "invalid Unicode escape");
      return 0;
    }
    c = c * 16 + hex[h] - 1;
  }
  p->at += count;
  if (count < 4) {
    fail(p, "incomplete Unicode escape");
  }
  return c;
}

static ZxValue string(Parser *p, int key) {
  if (!take(p, '"')) {
    return fail(p, "expected string");
  }
  size_t start = p->at;
  while (p->at < p->length) {
#ifdef JSON_SSE2
    if (p->length - p->at >= 8) {
      unsigned count = plain_prefix(p->text + p->at, NULL, 0);
      p->at += count;
      if (count == 8) {
        continue;
      }
    }
#endif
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
#ifdef JSON_SSE2
    if (p->length - p->at >= 8 && capacity - n >= 8 && p->text[p->at] != '\\') {
      unsigned count = plain_prefix(p->text + p->at, text + n, 0);
      p->at += count;
      n += count;
      if (count == 8) {
        continue;
      }
    }
#endif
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
        c = unicode_escape(p);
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
  ZxValue container, key, children;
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
  zx_json_member(p->runtime, frame->container, key, item);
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

/* The reviver sees the original token, including precision that could not be
 * represented by a double. Retain records only for parses with a reviver. */
static void parse_record(Parser *p, ZxValue value, ZxValue source) {
  ZxValue pair[] = {value, source};
  p->record = zx_array(p->runtime, pair, 2);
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
        if (p->track_source) {
          parse_record(p, result, zx_void());
        }
      } else {
        if (frames == local && depth == JSON_LOCAL_FRAMES) {
          frames = memory((JSON_DEPTH_LIMIT + 1) * sizeof *frames);
          memcpy(frames, local, sizeof local);
        }
        ZxValue container = object ? zx_void() : zx_array(p->runtime, NULL, 0);
        ParseFrame *frame = &frames[depth++];
        ZxValue children =
            p->track_source ? zx_object(p->runtime, NULL, NULL, 0) : zx_void();
        *frame = (ParseFrame){container, zx_void(), children, p->pending_count, object};
        if (object) {
          read_key(p, frame);
        }
        continue;
      }
    } else {
      size_t start = p->at;
      result = atom(p, c);
      if (p->error) {
        break;
      }
      if (p->track_source) {
        parse_record(p, result, zx_string(p->runtime, p->text + start, p->at - start));
      }
    }
    while (depth) {
      ParseFrame *frame = &frames[depth - 1];
      if (p->track_source) {
        ZxValue key = frame->object ? frame->key
                                    : zx_text(p->runtime,
                                              zx_number(frame->container.heap->length));
        zx_json_member(p->runtime, frame->children, key, p->record);
      }
      if (frame->object) {
        add_member(p, frame, result);
      } else {
        ZxValue array = frame->container;
        zx_reserve_values(p->runtime, array.heap, array.heap->length + 1);
        array.heap->items[array.heap->length++] = result;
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
      if (p->track_source) {
        parse_record(p, result, frame->children);
      }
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

static ZxValue parse_json(ZxRuntime *r, ZxValue input, int safe, ZxValue reviver) {
  if (input.type != ZX_STRING) {
    zx_error("JSON parsing requires a string");
  }
  /* Lua strings carry UTF-8 bytes in byte-string heaps. JSON text uses
   * Unicode units; decode once before scanning, as at other text boundaries. */
  const char *bytes = zx_byte_view(r, input);
  if (bytes) {
    input = zx_utf8_bytes(r, bytes, input.heap->length);
  }
  Parser p = {.runtime = r, .text = input.heap->text, .length = input.heap->length};
  p.track_source = reviver.type == ZX_FUNCTION;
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
    return p.track_source ? zx_json_revive(r, result, p.record, reviver) : result;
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

ZxValue zx_json_parse(ZxRuntime *r, ZxValue input, int safe) {
  return parse_json(r, input, safe, zx_void());
}

ZxValue zx_json_parse_reviver(ZxRuntime *r, ZxValue input, ZxValue reviver) {
  return parse_json(r, input, 0, reviver);
}

typedef struct {
  uint16_t *text;
  size_t length, capacity;
  ZxValue gap, replacer;
  void *frames;
} Writer;

static void release_writer(void *data) {
  Writer *w = data;
  free(w->text);
  free(w->frames);
  free(w);
}

/* A getter, toJSON or replacer may throw while storage is live. */
static const ZxClass writer_class = {"JsonWriter", release_writer, NULL};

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
  for (size_t i = 0; i < length;) {
#ifdef JSON_SSE2
    if (length - i >= 8 && (text[i] & 0xf800) != 0xd800) {
      unsigned count = plain_prefix(text + i, w->text + w->length, 1);
      i += count;
      w->length += count;
      if (count == 8) {
        continue;
      }
    }
#endif
    unsigned c = text[i++];
    if (c >= 32 && c != '"' && c != '\\') {
      if (c < 0xd800 || c > 0xdfff) {
        w->text[w->length++] = (uint16_t)c;
        continue;
      }
      if (c <= 0xdbff && i < length && text[i] >= 0xdc00 && text[i] <= 0xdfff) {
        w->text[w->length++] = (uint16_t)c;
        w->text[w->length++] = text[i++];
        continue;
      }
    }
    /* Even a six-unit escape must leave room for the remaining input. */
    if (w->capacity - w->length < length - i + 6) {
      reserve(w, length - i + 6);
    }
    w->text[w->length++] = '\\';
    switch (c) {
    case '"':
    case '\\':
      w->text[w->length++] = (uint16_t)c;
      break;
    case '\b':
      w->text[w->length++] = 'b';
      break;
    case '\f':
      w->text[w->length++] = 'f';
      break;
    case '\n':
      w->text[w->length++] = 'n';
      break;
    case '\r':
      w->text[w->length++] = 'r';
      break;
    case '\t':
      w->text[w->length++] = 't';
      break;
    default:
      w->text[w->length++] = 'u';
      for (int shift = 12; shift >= 0; shift -= 4) {
        w->text[w->length++] = hex[(c >> shift) & 15];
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
        ZxValue key = zx_text(r, index);
        zx_reserve_values(r, result.heap, result.heap->length + 1);
        result.heap->items[result.heap->length++] = key;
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
      zx_reserve_values(r, result.heap, result.heap->length + 1);
      result.heap->items[result.heap->length++] = key;
    }
  }
  free(p);
  return result;
}

typedef struct {
  ZxValue holder, keys;
  size_t next, length;
  int object, separated;
} WriteFrame;

static int write_scalar(Writer *w, ZxValue value) {
  ZxValue raw = zx_json_raw_text(value);
  if (raw.type == ZX_STRING) {
    reserve(w, raw.heap->length);
    memcpy(w->text + w->length, raw.heap->text, raw.heap->length * sizeof *w->text);
    w->length += raw.heap->length;
  } else if (value.type == ZX_STRING) {
    quoted(w, value);
  } else if (value.type == ZX_NUMBER && isfinite(value.number)) {
    char number[128];
    zx_format_number(value.number, number, sizeof number);
    ascii(w, number);
  } else if (value.type == ZX_BOOLEAN) {
    ascii(w, value.number ? "true" : "false");
  } else if (value.type != ZX_ARRAY && value.type != ZX_OBJECT &&
             value.type != ZX_USERDATA) {
    ascii(w, "null");
  } else {
    return 0;
  }
  return 1;
}

static void indent(Writer *w, size_t depth) {
  if (w->gap.type != ZX_STRING || !w->gap.heap->length) {
    return;
  }
  put(w, '\n');
  size_t width = w->gap.heap->length;
  reserve(w, depth * width);
  for (size_t i = 0; i < depth; i++) {
    memcpy(w->text + w->length, w->gap.heap->text, width * sizeof *w->text);
    w->length += width;
  }
}

static int write_next(ZxRuntime *r, Writer *w, WriteFrame *frame, size_t depth,
                      ZxValue *value) {
  while (frame->next < frame->length) {
    size_t index = frame->next++;
    ZxValue key =
        frame->object ? frame->keys.heap->items[index] : zx_text(r, zx_number(index));
    ZxRoots roots = {r->roots, &key, 1};
    r->roots = &roots;
    ZxValue item = zx_get(r, frame->holder, key);
    item = zx_json_property(r, frame->holder, key, item, w->replacer);
    r->roots = roots.parent;
    if (frame->object && item.type == ZX_VOID) {
      continue;
    }
    if (frame->separated) {
      put(w, ',');
    }
    frame->separated = 1;
    indent(w, depth);
    if (frame->object) {
      quoted(w, key);
      put(w, ':');
      if (w->gap.type == ZX_STRING && w->gap.heap->length) {
        put(w, ' ');
      }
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
        if (frames[i].holder.heap == value.heap) {
          error = "cyclic JSON value";
          break;
        }
      }
      if (error) {
        break;
      }
      if (frames == local && depth == JSON_LOCAL_FRAMES) {
        w->frames = frames = memory((JSON_DEPTH_LIMIT + 1) * sizeof *frames);
        memcpy(frames, local, sizeof local);
      }
      live[depth * 2] = value;
      roots.count = 2 * depth + 1;
      size_t length;
      int object = !zx_json_array_length(r, value, &length);
      ZxValue keys = zx_void();
      if (object) {
        keys = w->replacer.type == ZX_ARRAY ? w->replacer
                                            : zx_call(r, zx_builtin(r, 21), &value, 1);
        length = keys.heap->length;
      }
      live[depth * 2 + 1] = keys;
      frames[depth++] = (WriteFrame){value, keys, 0, length, object, 0};
      roots.count = 2 * depth;
      put(w, object ? '{' : '[');
    }
    while (depth && !write_next(r, w, &frames[depth - 1], depth, &value)) {
      WriteFrame *frame = &frames[--depth];
      if (frame->separated) {
        indent(w, depth);
      }
      put(w, frame->object ? '}' : ']');
      roots.count = 2 * depth;
    }
  } while (depth);
  r->roots = roots.parent;
  return error;
}

ZxValue zx_json_write(ZxRuntime *r, ZxValue value, ZxValue replacer, ZxValue gap) {
  ZxValue key = zx_utf8(r, "");
  ZxValue holder = zx_object(r, &key, &value, 1);
  ZxValue live[] = {holder, replacer, gap, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  live[3] = zx_json_property(r, holder, key, value, replacer);
  if (live[3].type == ZX_VOID) {
    r->roots = roots.parent;
    return zx_void();
  }
  Writer *w = memory(sizeof *w);
  *w = (Writer){.gap = gap, .replacer = replacer};
  live[4] = zx_userdata(r, &writer_class, w, zx_void());
  const char *error = write_value(r, w, live[3]);
  ZxValue result = error ? zx_void() : zx_string(r, w->text, w->length);
  free(w->text);
  free(w->frames);
  w->text = NULL;
  w->frames = NULL;
  r->roots = roots.parent;
  if (error) {
    ZxValue message = zx_utf8(r, error);
    zx_throw(r, zx_call(r, zx_builtin(r, ZX_BUILTIN_TYPE_ERROR), &message, 1));
  }
  return result;
}

ZxValue zx_json_stringify(ZxRuntime *r, ZxValue value) {
  return zx_json_write(r, value, zx_void(), zx_void());
}
