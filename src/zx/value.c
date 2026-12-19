#include "runtime.h"
#include "closure.h"
#ifdef ZIRAN_POSIX_RUNNER
#include "execution_profile.h"
#include "trace_compiler.h"
#ifdef ZX_TRACE_LLVM
_Thread_local ZxLoopCompiler *zx_loop_compiler;
#endif
_Thread_local ZxExecutionProfile *zx_execution_profile;
_Thread_local ZxHeapProfile *zx_heap_profile;
#endif
#include "heap.h"
#include "i32.h"
#include "memory.h"
#include "small_heap.h"
#include "json.h"
#include "lua_ops.h"
#include "lua_scalar.h"
#include "packed_leaf.h"
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Noreturn void zx_error(const char *fmt, ...) {
  char message[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(message, sizeof message, fmt, ap);
  va_end(ap);
  zx_raise_message(message);
  zx_report_error(message);
  exit(1);
}

static void *allocate(size_t n) {
  void *p = calloc(n ? n : 1, 1);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static bool fixed_items(int type) {
  return type == ZX_FUNCTION || type == ZX_CELL || type == ZX_USERDATA;
}

/* A record stores its keys in a second span of the same allocation. */
static size_t item_width(int type) {
  return type == ZX_OBJECT ? 2 * sizeof(ZxValue) : sizeof(ZxValue);
}

static ZxValue allocate_heap(ZxRuntime *r, int type, size_t n, bool fill_string) {
  const bool string = type == ZX_STRING;
  /* Small literals (including JSX elements and their props) normally never
     grow. Keep up to eight value slots next to their header until they do. */
  const bool fixed = fixed_items(type) || (type == ZX_ARRAY && n <= 8) ||
                     (type == ZX_OBJECT && n && n <= 4);
  size_t header = type == ZX_FUNCTION ? sizeof(ZxClosureHeap)
                  : fixed             ? sizeof(FixedHeap)
                                      : sizeof(ZxHeap);
  size_t width = string ? sizeof(uint16_t) : item_width(type);
  if (n > (SIZE_MAX - header) / width - string) {
    zx_error("heap allocation size overflow");
  }
  size_t bytes = (n + string) * width;
  ZxHeap *h;
  if (string && fill_string) {
    /* The caller writes every unit. Avoid clearing the whole buffer first. */
    if (r->spare_string && r->spare_string->capacity == n) {
      h = r->spare_string;
      r->spare_string = NULL;
      memset(h, 0, header);
    } else {
      h = zx_heap_block(r, header + bytes, header);
    }
    ((uint16_t *)(h + 1))[n] = 0;
  } else {
    size_t size = header + (string || fixed ? bytes : 0);
    h = zx_heap_block(r, size, size);
  }
  h->next = r->heap;
  r->heap = h;
  r->heap_count++;
  h->type = type;
  h->length = h->capacity = n;
  r->allocation_bytes += header + bytes;
  if (string) {
    h->text = (uint16_t *)(h + 1);
  } else if (fixed) {
    h->items =
        type == ZX_FUNCTION ? ((ZxClosureHeap *)h)->items : ((FixedHeap *)h)->items;
  } else if (bytes) {
    h->items = allocate(bytes);
  }
  if (type == ZX_OBJECT && n) {
    h->keys = h->items + n;
  }
  return (ZxValue){type, .heap = h};
}

static ZxValue heap(ZxRuntime *r, int type, size_t n) {
  return allocate_heap(r, type, n, false);
}

/* A bounded, weak index of large immutable Lua strings. A sample selects
 * a candidate only. Check every byte before sharing an existing allocation.
 * Rebuild on collection so transient data neither displaces long-lived strings
 * nor keeps any object alive. */
static bool intern_length(size_t n) {
  return n >= 4096 && n <= 4 * 1024 * 1024;
}

static unsigned byte_slot(const char *bytes, const uint16_t *text, size_t length) {
  uint32_t hash = (uint32_t)length;
  for (size_t i = 0; i < 8; i++) {
    size_t at = (length - 1) * i / 7;
    unsigned c = bytes ? (unsigned char)bytes[at] : text[at];
    hash = (hash ^ c) * 16777619u;
  }
  return hash >> 26;
}

static int short_bytes_equal(ZxHeap *known, int builtin, const char *bytes, size_t n) {
  if (!known || known->builtin != builtin || known->length != n) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (known->text[i] != (unsigned char)bytes[i]) {
      return 0;
    }
  }
  return 1;
}

ZxValue zx_lua_string(ZxRuntime *r, const char *bytes, size_t length) {
  ZxHeap **slot = NULL;
  if (length <= ZX_SHORT_TEXT_LIMIT) {
    slot = zx_short_text_slot(r, bytes, NULL, length);
    ZxHeap *known = *slot;
    if (short_bytes_equal(known, ZX_HEAP_BYTES, bytes, length)) {
      return (ZxValue){ZX_STRING, .heap = known};
    }
  } else if (intern_length(length)) {
    ZxHeap *known = r->interned_bytes[byte_slot(bytes, NULL, length)];
    if (known && known->length == length) {
      ZxValue value = {ZX_STRING, .heap = known};
      const char *view = zx_byte_view(r, value);
      if (view && !memcmp(view, bytes, length)) {
        return value;
      }
    }
  }
  ZxValue value = allocate_heap(r, ZX_STRING, length, true);
  uint16_t *restrict out = value.heap->text;
  size_t i = 0;
  for (; length - i >= 16; i += 16) {
    unsigned char block[16];
    memcpy(block, bytes + i, sizeof block);
    for (size_t j = 0; j < 16; j++) {
      out[i + j] = block[j];
    }
  }
  for (; i < length; i++) {
    out[i] = (unsigned char)bytes[i];
  }
  value.heap->builtin = ZX_HEAP_BYTES;
  if (slot) {
    *slot = value.heap;
  }
  return value;
}

ZxValue zx_heap_value(ZxRuntime *r, int type, size_t n) {
  return heap(r, type, n);
}

void zx_object_clear_index(ZxHeap *object) {
  free(object->data);
  object->data = NULL;
}

static bool inline_values(const ZxHeap *h) {
  return (h->type == ZX_ARRAY || h->type == ZX_OBJECT || h->type == ZX_TABLE) &&
         h->items == ((const FixedHeap *)h)->items;
}

static void release(ZxRuntime *r, ZxHeap *h) {
  if (h->type == ZX_STRING) {
    free(h->byte_view);
    /* Retain at most one large payload between collections. Its entire
       contents are overwritten before reuse, including the string header. */
    if (r && h->capacity >= 65536 && h->capacity <= 1048576 &&
        (!r->spare_string || h->capacity > r->spare_string->capacity)) {
      zx_heap_drop(r->spare_string);
      r->spare_string = h;
      return;
    }
  } else if (h->type == ZX_FUNCTION && h->builtin == ZX_HEAP_CLOSURE) {
    free(((ZxClosureHeap *)h)->scalar_cache);
  } else if (h->type == ZX_TABLE) {
    zx_table_release(h);
  } else if (h->type == ZX_USERDATA) {
    if (h->userdata_class->finalize && h->data) {
      h->userdata_class->finalize(h->data);
    }
  } else if (h->type == ZX_OBJECT) {
    zx_object_clear_index(h);
  }
  if (h->type != ZX_STRING && h->capacity && !fixed_items(h->type) &&
      !inline_values(h)) {
    free(h->items);
  }
  zx_heap_drop(h);
}

ZxValue zx_void(void) {
  return (ZxValue){0};
}

ZxValue zx_null(void) {
  return (ZxValue){ZX_NULL, .number = 0};
}

ZxValue zx_number(double n) {
  return (ZxValue){ZX_NUMBER, .number = n};
}

ZxValue zx_number_bits(uint64_t bits) {
  return zx_literal_number(bits);
}

ZxValue zx_boolean(int n) {
  return (ZxValue){ZX_BOOLEAN, .number = !!n};
}

/* Python length and search results count Unicode code points. JavaScript
   keeps UTF-16 offsets. An isolated surrogate counts as one point. */
static size_t codepoint_count(const ZxHeap *s, size_t length) {
  size_t count = length;
  for (size_t i = 1; i < length; ++i) {
    if ((s->text[i] & 0xfc00) == 0xdc00 && (s->text[i - 1] & 0xfc00) == 0xd800) {
      --count;
    }
  }
  return count;
}

size_t zx_codepoints(ZxHeap *s) {
  if (s->codepoints || s->length <= 1 || s->builtin == ZX_HEAP_BYTES) {
    return s->codepoints ? s->codepoints : s->length;
  }
  s->codepoints = codepoint_count(s, s->length);
  return s->codepoints;
}

ZxValue zx_string(ZxRuntime *r, const uint16_t *p, size_t n) {
  ZxValue v = heap(r, ZX_STRING, n);
  if (n) {
    memcpy(v.heap->text, p, n * 2);
  }
  return v;
}

static size_t decode_utf8(const char *s, size_t n, uint16_t *p) {
  size_t used = 0;
  for (size_t i = 0; i < n;) {
    unsigned c = (unsigned char)s[i++];
    if (c >= 0x80) {
      unsigned lead = c, count = c >= 0xc2 && c <= 0xdf   ? 1
                                 : c >= 0xe0 && c <= 0xef ? 2
                                 : c >= 0xf0 && c <= 0xf4 ? 3
                                                          : 0;
      c &= count == 1 ? 31 : count == 2 ? 15 : 7;
      unsigned j = 0;
      for (; j < count && i < n; j++) {
        unsigned b = (unsigned char)s[i];
        if (b < 0x80 || b > 0xbf ||
            (j == 0 && ((lead == 0xe0 && b < 0xa0) || (lead == 0xed && b >= 0xa0) ||
                        (lead == 0xf0 && b < 0x90) || (lead == 0xf4 && b >= 0x90)))) {
          break;
        }
        c = (c << 6) | (b & 63);
        i++;
      }
      if (!count || j != count) {
        c = 0xfffd;
      }
    }
    if (!p) {
      used += 1 + (c > 0xffff);
    } else if (c > 0xffff) {
      c -= 0x10000;
      p[used++] = 0xd800 | (c >> 10);
      p[used++] = 0xdc00 | (c & 1023);
    } else {
      p[used++] = (uint16_t)c;
    }
  }
  return used;
}

/* Only immutable results may use this weak index. Keep zx_string available
   to callers that fill or repair a new buffer after allocation. */
static ZxValue string_span(ZxRuntime *r, const uint16_t *text, size_t length) {
  if (length > ZX_SHORT_TEXT_LIMIT) {
    return zx_string(r, text, length);
  }
  ZxHeap **slot = zx_short_text_slot(r, NULL, text, length);
  ZxHeap *known = *slot;
  if (known && !known->builtin && known->length == length &&
      (!length || !memcmp(known->text, text, length * sizeof *text))) {
    return (ZxValue){ZX_STRING, .heap = known};
  }
  ZxValue v = zx_string(r, text, length);
  *slot = v.heap;
  return v;
}

ZxValue zx_utf8_bytes(ZxRuntime *r, const char *s, size_t n) {
  /* Count only the multibyte suffix so long translations need no scratch copy. */
  size_t prefix = 0;
  while (prefix < n && (unsigned char)s[prefix] < 128) {
    prefix++;
  }
  // Native calls and JSX repeatedly construct the same short property names.
  // This index is weak. Always compare the full input, including embedded NULs.
  ZxHeap **slot = NULL;
  if (prefix == n && n <= ZX_SHORT_TEXT_LIMIT) {
    slot = zx_short_text_slot(r, s, NULL, n);
    ZxHeap *known = *slot;
    if (short_bytes_equal(known, 0, s, n)) {
      return (ZxValue){ZX_STRING, .heap = known};
    }
  }
  size_t length = prefix;
  if (prefix < n) {
    length += decode_utf8(s + prefix, n - prefix, NULL);
  }
  ZxValue v = heap(r, ZX_STRING, length);
  for (size_t i = 0; i < prefix; i++) {
    v.heap->text[i] = (unsigned char)s[i];
  }
  if (prefix < n) {
    decode_utf8(s + prefix, n - prefix, v.heap->text + prefix);
  } else if (slot) {
    *slot = v.heap;
  }
  return v;
}

ZxValue zx_utf8(ZxRuntime *r, const char *s) {
  return zx_utf8_bytes(r, s, strlen(s));
}

#include "bigint.h"
#include "errors.h"
#include "symbols.h"

static int proxy_object(ZxValue);
static ZxValue ordinary_primitive(ZxRuntime *, ZxValue, int);
static double property_number(ZxRuntime *, ZxValue);
static _Noreturn void property_error(ZxRuntime *, const char *);
static _Noreturn void numeric_range_error(ZxRuntime *, const char *);
static ZxValue temporal_namespace(ZxRuntime *);
static ZxValue temporal_unbound(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue temporal_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue temporal_field(ZxRuntime *, ZxValue, ZxValue);
static ZxValue temporal_construct(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static int temporal_kind(ZxValue);
static ZxValue temporal_string(ZxRuntime *, ZxValue, ZxValue);

_Noreturn void zx_throw_error(ZxRuntime *r, int constructor, const char *message) {
  ZxValue text = zx_utf8(r, message);
  zx_throw(r, error_new(r, constructor, &text, 1));
}

ZxValue zx_text(ZxRuntime *r, ZxValue v) {
  if (v.type == ZX_USERDATA && temporal_kind(v) >= 0) {
    return temporal_string(r, v, zx_void());
  }
  char buf[128];
  if (big_data(v)) {
    return big_text(r, big_data(v), 10);
  }
  if (v.type == ZX_STRING) {
    return v;
  }
  if (v.type == ZX_NUMBER) {
    zx_format_number(v.number, buf, sizeof buf);
    return zx_utf8(r, buf);
  }
  if (v.type == ZX_BOOLEAN) {
    return zx_utf8(r, v.number ? "true" : "false");
  }
  if (v.type == ZX_NULL) {
    return zx_utf8(r, "null");
  }
  if (v.type == ZX_VOID) {
    return zx_utf8(r, "undefined");
  }
  if (error_kind(v)) {
    return error_text(r, v);
  }
  if (proxy_object(v)) {
    return zx_text(r, ordinary_primitive(r, v, 1));
  }
  property_error(r, "cannot convert value to a string");
  return zx_void();
}

size_t zx_encode_utf8(const ZxHeap *string, char *s) {
  if (string->builtin == ZX_HEAP_BYTES) {
    const uint16_t *restrict text = string->text;
    const size_t length = string->length;
    size_t i = 0;
    for (; length - i >= 16; i += 16) {
      unsigned char block[16];
      for (size_t j = 0; j < 16; j++) {
        block[j] = (unsigned char)text[i + j];
      }
      memcpy(s + i, block, sizeof block);
    }
    for (; i < length; i++) {
      s[i] = (char)text[i];
    }
    s[length] = 0;
    return string->length;
  }
  size_t at = 0;
  for (size_t i = 0; i < string->length; i++) {
    unsigned c = string->text[i];
    if (c >= 0xd800 && c <= 0xdbff && i + 1 < string->length &&
        string->text[i + 1] >= 0xdc00 && string->text[i + 1] <= 0xdfff) {
      c = 0x10000 + ((c - 0xd800) << 10) + (string->text[++i] - 0xdc00);
    } else if (c >= 0xd800 && c <= 0xdfff) {
      c = 0xfffd;
    }
    if (c < 0x80) {
      s[at++] = (char)c;
    } else if (c < 0x800) {
      s[at++] = 0xc0 | (c >> 6);
      s[at++] = 0x80 | (c & 63);
    } else if (c < 0x10000) {
      s[at++] = 0xe0 | (c >> 12);
      s[at++] = 0x80 | ((c >> 6) & 63);
      s[at++] = 0x80 | (c & 63);
    } else {
      s[at++] = 0xf0 | (c >> 18);
      s[at++] = 0x80 | ((c >> 12) & 63);
      s[at++] = 0x80 | ((c >> 6) & 63);
      s[at++] = 0x80 | (c & 63);
    }
  }
  s[at] = 0;
  return at;
}

const char *zx_byte_view(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_STRING || value.heap->builtin != ZX_HEAP_BYTES) {
    return NULL;
  }
  ZxHeap *h = value.heap;
  if (!h->byte_view) {
    h->byte_view = zx_to_utf8_bytes(r, value, NULL);
    r->allocation_bytes += h->length + 1;
  }
  return h->byte_view;
}

char *zx_to_utf8_bytes(ZxRuntime *r, ZxValue v, size_t *length) {
  v = zx_text(r, v);
  size_t width = v.heap->builtin == ZX_HEAP_BYTES ? 1 : 3;
  if (v.heap->length > (SIZE_MAX - 1) / width) {
    zx_error("string conversion size overflow");
  }
  char *text = malloc(v.heap->length * width + 1);
  if (!text) {
    zx_error("out of memory");
  }
  size_t used = zx_encode_utf8(v.heap, text);
  if (length) {
    *length = used;
  }
  return text;
}

char *zx_to_utf8(ZxRuntime *r, ZxValue v) {
  return zx_to_utf8_bytes(r, v, NULL);
}

ZxValue zx_array(ZxRuntime *r, const ZxValue *p, size_t n) {
  ZxValue v = heap(r, ZX_ARRAY, n);
  if (n) {
    memcpy(v.heap->items, p, n * sizeof *p);
  }
  return v;
}

ZxValue zx_object(ZxRuntime *r, const ZxValue *keys, const ZxValue *items, size_t n) {
  ZxValue v = heap(r, ZX_OBJECT, n);
  if (n) {
    memcpy(v.heap->keys, keys, n * sizeof *keys);
    memcpy(v.heap->items, items, n * sizeof *items);
  }
  return v;
}

ZxValue zx_cell(ZxRuntime *r, ZxValue item) {
  ZxValue v = heap(r, ZX_CELL, 1);
  v.heap->items[0] = item;
  return v;
}

/* Installs the scalar or packed-leaf cache for a closure whose function has
   just decoded; closures made before the decode ran against types=NULL and
   code=NULL, so both analyzers declined. */
static void attach_closure_cache(ZxRuntime *r, ZxValue fn) {
  if (((ZxClosureHeap *)fn.heap)->scalar_cache) {
    return;
  }
  const ZxFunction *f = &r->program.functions[fn.heap->function];
  ZxScalarFields fields = {0};
  if (zx_scalar_function(f, &fields)) {
    ((ZxClosureHeap *)fn.heap)->scalar_cache = allocate(sizeof(ZxScalarCache));
    ((ZxScalarCache *)((ZxClosureHeap *)fn.heap)->scalar_cache)->fields = fields;
    r->allocation_bytes += sizeof(ZxScalarCache);
  } else if (!f->native && f->arity == 1) {
    ZxPackedLeaf leaf;
    if (zx_analyze_pack(&r->program, f, &leaf)) {
      size_t size = sizeof leaf;
      ((ZxClosureHeap *)fn.heap)->scalar_cache = memcpy(allocate(size), &leaf, size);
      r->allocation_bytes += size;
    }
  }
}

ZxValue zx_closure(ZxRuntime *r, uint32_t fn, const ZxValue *captures, size_t n) {
  if (fn >= r->program.function_count || n != r->program.functions[fn].captures) {
    zx_error("invalid function reference");
  }
  ZxValue v = heap(r, ZX_FUNCTION, n);
  v.heap->function = fn;
  v.heap->builtin = -1;
  attach_closure_cache(r, v);
  if (n) {
    memcpy(v.heap->items, captures, n * sizeof *captures);
  }
  return v;
}

static double round_half_up(double x) {
  if (!isfinite(x)) {
    return x;
  }
  double r = floor(x);
  if (x - r >= 0.5) {
    r += 1;
  }
  return r == 0 && signbit(x) ? -0.0 : r;
}

static double sign_of(double x) {
  return isnan(x) || x == 0 ? x : x > 0 ? 1 : -1;
}

static uint32_t uint32(double);
static double signed32(uint32_t);

/* Math and typed arrays share the same binary16 conversion. */
#include "float16.h"

static ZxValue zx_math(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (id == 10 || id == 11) {
    int minimum = id == 10;
    double result = minimum ? INFINITY : -INFINITY;
    /* Even after a NaN, later arguments can have observable conversions. */
    for (size_t i = 0; i < n; i++) {
      double x = property_number(r, args[i]);
      if (isnan(x) || (minimum ? x < result : x > result) ||
          (x == 0 && result == 0 && (minimum ? signbit(x) : !signbit(x)))) {
        result = x;
      }
    }
    return zx_number(result);
  }
  if (id == ZX_BUILTIN_HYPOT) {
    double sum = 0;
    int infinite = 0, missing = 0;
    for (size_t i = 0; i < n; i++) {
      double x = property_number(r, args[i]);
      infinite |= isinf(x);
      missing |= isnan(x);
      sum = hypot(sum, x);
    }
    return zx_number(infinite ? INFINITY : missing ? NAN : sum);
  }
  double x = n ? property_number(r, args[0]) : NAN;
  double y = ZX_BUILTIN_MATH_BINARY(id) && n > 1 ? property_number(r, args[1]) : NAN;
  switch (id) {
  case 5:
    return zx_number(floor(x));
  case 6:
    return zx_number(ceil(x));
  case 7:
    return zx_number(trunc(x));
  case 8:
    return zx_number(fabs(x));
  case 9:
    return zx_number(sqrt(x));
  case ZX_BUILTIN_SIN:
    return zx_number(sin(x));
  case ZX_BUILTIN_COS:
    return zx_number(cos(x));
  case ZX_BUILTIN_ACOSH:
    return zx_number(acosh(x));
  case ZX_BUILTIN_ASINH:
    return zx_number(asinh(x));
  case ZX_BUILTIN_ATANH:
    return zx_number(atanh(x));
  case ZX_BUILTIN_CLZ32: {
    uint32_t bits = uint32(x);
    unsigned count = 32;
    while (bits) {
      count--;
      bits >>= 1;
    }
    return zx_number(count);
  }
  case ZX_BUILTIN_COSH:
    return zx_number(cosh(x));
  case ZX_BUILTIN_EXPM1:
    return zx_number(expm1(x));
  case ZX_BUILTIN_FROUND:
    return zx_number((float)x);
  case ZX_BUILTIN_F16ROUND:
    return zx_number(decode_half(encode_half(x)));
  case ZX_BUILTIN_LOG1P:
    return zx_number(log1p(x));
  case ZX_BUILTIN_SINH:
    return zx_number(sinh(x));
  case ZX_BUILTIN_TANH:
    return zx_number(tanh(x));
  case ZX_BUILTIN_IMUL:
    return zx_number(signed32(uint32(x) * uint32(y)));
  case ZX_BUILTIN_TAN:
    return zx_number(tan(x));
  case ZX_BUILTIN_ASIN:
    return zx_number(asin(x));
  case ZX_BUILTIN_ACOS:
    return zx_number(acos(x));
  case ZX_BUILTIN_ATAN:
    return zx_number(atan(x));
  case ZX_BUILTIN_ATAN2:
    return zx_number(atan2(x, y));
  case ZX_BUILTIN_POW:
    return zx_number(isnan(y) || ((x == 1 || x == -1) && isinf(y)) ? NAN : pow(x, y));
  case ZX_BUILTIN_EXP:
    return zx_number(exp(x));
  case ZX_BUILTIN_LOG:
    return zx_number(log(x));
  case ZX_BUILTIN_LOG2:
    return zx_number(log2(x));
  case ZX_BUILTIN_LOG10:
    return zx_number(log10(x));
  case ZX_BUILTIN_ROUND:
    return zx_number(round_half_up(x));
  case ZX_BUILTIN_SIGN:
    return zx_number(sign_of(x));
  default: {
    double root = cbrt(x), whole = round(root);
    return zx_number(isfinite(x) && whole * whole * whole == x ? whole : root);
  }
  }
}

void zx_local_time(double seconds, struct tm *local) {
  if (!isfinite(seconds) || fabs(seconds) > 8640000000000.0) {
    zx_error("localTime requires a valid epoch timestamp in seconds");
  }
  if (sizeof(time_t) < 8 && (seconds < -2147483648.0 || seconds >= 2147483648.0)) {
    zx_error("timestamp is outside the platform local-time range");
  }
  time_t whole = (time_t)floor(seconds);
#ifdef ZX_PORTABLE
  struct tm *converted = localtime(&whole);
  if (!converted) {
    zx_error("cannot convert local time");
  }
  *local = *converted;
#elif defined(_WIN32)
  if (localtime_s(local, &whole)) {
    zx_error("cannot convert local time");
  }
#else
  if (!localtime_r(&whole, local)) {
    zx_error("cannot convert local time");
  }
#endif
}

static long local_offset(double seconds, const struct tm *local) {
#if defined(_WIN32) || defined(ZX_PORTABLE)
  time_t whole = (time_t)floor(seconds);
#ifdef ZX_PORTABLE
  struct tm *converted = gmtime(&whole);
  if (!converted) {
    zx_error("cannot convert UTC time");
  }
  struct tm utc = *converted;
#else
  struct tm utc;
  if (gmtime_s(&utc, &whole)) {
    zx_error("cannot convert UTC time");
  }
#endif
  int days = local->tm_year == utc.tm_year  ? local->tm_yday - utc.tm_yday
             : local->tm_year > utc.tm_year ? 1
                                            : -1;
  return days * 86400L + (local->tm_hour - utc.tm_hour) * 3600L +
         (local->tm_min - utc.tm_min) * 60L + local->tm_sec - utc.tm_sec;
#else
  (void)seconds;
  return local->tm_gmtoff;
#endif
}

ZxValue zx_builtin(ZxRuntime *r, unsigned id) {
  if (id >= ZX_BUILTIN_COUNT || id == 23 || id == 24) {
    zx_error("invalid builtin");
  }
  if (r->builtins[id].type == ZX_FUNCTION) {
    return r->builtins[id];
  }
  ZxValue v = heap(r, ZX_FUNCTION, 0);
  v.heap->builtin = (int)id;
  return r->builtins[id] = v;
}

enum { ZX_VALUE_SERVICE = ZX_BUILTIN_COUNT + 1 };

static ZxValue service_binding(ZxRuntime *r, ZxValue name, int builtin) {
  if (name.type != ZX_STRING) {
    zx_error("service requires a name");
  }
  ZxValue v = heap(r, ZX_FUNCTION, 1);
  v.heap->builtin = builtin;
  v.heap->items[0] = name;
  return v;
}

ZxValue zx_service(ZxRuntime *r, ZxValue name) {
  return service_binding(r, name, ZX_BUILTIN_COUNT);
}

ZxValue zx_value_service(ZxRuntime *r, ZxValue name) {
  return service_binding(r, name, ZX_VALUE_SERVICE);
}

int zx_truth(ZxValue v) {
  if (big_data(v)) {
    return big_data(v)->n != 0;
  }
  if (v.type == ZX_VOID || v.type == ZX_NULL) {
    return 0;
  }
  if (v.type == ZX_NUMBER || v.type == ZX_BOOLEAN) {
    return v.number != 0 && !isnan(v.number);
  }
  if (v.type == ZX_STRING) {
    return v.heap->length != 0;
  }
  return 1;
}

static inline bool same_string(const ZxHeap *a, const ZxHeap *b) {
  return a == b || (a->length == b->length &&
                    !memcmp(a->text, b->text, a->length * sizeof *a->text));
}

static int equal(ZxValue a, ZxValue b) {
  if (a.type != b.type) {
    return 0;
  }
  if (a.type == ZX_VOID || a.type == ZX_NULL) {
    return 1;
  }
  if (a.type == ZX_NUMBER || a.type == ZX_BOOLEAN) {
    return a.number == b.number;
  }
  if (a.type == ZX_STRING) {
    return same_string(a.heap, b.heap);
  }
  if (big_data(a)) {
    return big_data(b) && !big_compare(big_data(a), big_data(b));
  }
  return a.heap == b.heap;
}

/* An absent slot is distinguishable from a stored undefined only inside the
 * array. Indexed reads and iteration expose ordinary undefined. */
static ZxValue array_hole(void) {
  return (ZxValue){ZX_VOID, .number = 1};
}

static bool is_hole(ZxValue value) {
  return value.type == ZX_VOID && value.number == 1;
}

static ZxValue array_item(const ZxHeap *array, size_t i) {
  ZxValue item = array->items[i];
  return is_hole(item) ? zx_void() : item;
}

static bool array_key(ZxValue key, size_t *index) {
  if (key.type == ZX_NUMBER && key.number >= 0 && key.number < UINT32_MAX &&
      floor(key.number) == key.number) {
    *index = (size_t)key.number;
    return true;
  }
  if (key.type != ZX_STRING || !key.heap->length ||
      (key.heap->length > 1 && key.heap->text[0] == '0')) {
    return false;
  }
  size_t value = 0;
  for (size_t i = 0; i < key.heap->length; i++) {
    unsigned digit = key.heap->text[i] - '0';
    if (digit > 9 || value > (UINT32_MAX - 1 - digit) / 10) {
      return false;
    }
    value = value * 10 + digit;
  }
  *index = value;
  return true;
}

static int named(ZxValue v, const char *s) {
  if (v.type != ZX_STRING || strlen(s) != v.heap->length) {
    return 0;
  }
  for (size_t i = 0; i < v.heap->length; i++) {
    if (v.heap->text[i] != (unsigned char)s[i]) {
      return 0;
    }
  }
  return 1;
}

enum { OBJECT_INDEX_MIN = 16 };

/* Each occupied slot refers to the first matching key in insertion order. */
typedef struct {
  size_t capacity;
  ZxValue descriptors, prototype, boxed;
  ZxHeap *iterator_state;
  int iterator_kind, fixed;
  size_t slots[];
} ObjectIndex;

static size_t *object_index_slot(const ZxHeap *object, ObjectIndex *index,
                                 ZxValue key) {
  size_t mask = index->capacity - 1;
  size_t at = zx_property_hash(key.heap) & mask;
  while (index->slots[at] &&
         !same_string(object->keys[index->slots[at] - 1].heap, key.heap)) {
    at = (at + 1) & mask;
  }
  return &index->slots[at];
}

static ObjectIndex *rebuild_object_index(ZxRuntime *r, ZxHeap *object, size_t needed) {
  size_t capacity = OBJECT_INDEX_MIN * 2;
  size_t limit = (SIZE_MAX - sizeof(ObjectIndex)) / sizeof(size_t);
  while (needed > capacity / 2) {
    if (capacity > limit / 2) {
      zx_error("object index size overflow");
    }
    capacity *= 2;
  }
  size_t bytes = sizeof(ObjectIndex) + capacity * sizeof(size_t);
  ObjectIndex *index = allocate(bytes);
  if (object->data) {
    *index = *(ObjectIndex *)object->data;
  }
  index->capacity = capacity;
  for (size_t i = 0; i < object->length; i++) {
    ZxValue key = object->keys[i];
    if (key.type == ZX_STRING) {
      size_t *slot = object_index_slot(object, index, key);
      if (!*slot) {
        *slot = i + 1;
      }
    }
  }
  free(object->data);
  object->data = index;
  r->allocation_bytes += bytes;
  return index;
}

static size_t indexed_object_key(ZxRuntime *r, ZxHeap *object, ZxValue key,
                                 size_t **insertion) {
  ObjectIndex *index = object->data;
  if (!index) {
    index = rebuild_object_index(r, object, object->length + (insertion != NULL));
  }
  size_t *slot = object_index_slot(object, index, key);
  if (*slot) {
    return *slot - 1;
  }
  if (insertion) {
    if (object->length >= index->capacity / 2) {
      index = rebuild_object_index(r, object, object->length + 1);
      slot = object_index_slot(object, index, key);
    }
    *insertion = slot;
  }
  return object->length;
}

static inline size_t object_key(ZxRuntime *r, ZxHeap *object, ZxValue key,
                                size_t **insertion) {
  if ((object->data || object->length >= OBJECT_INDEX_MIN) && key.type == ZX_STRING) {
    return indexed_object_key(r, object, key, insertion);
  }
  /* Most small record accesses reuse a literal key. Keep the exact comparison
   * for computed strings and preserve the first matching field. */
  if (key.type == ZX_STRING) {
    for (size_t i = 0; i < object->length; i++) {
      const ZxValue *field = &object->keys[i];
      if (field->type == ZX_STRING && same_string(field->heap, key.heap)) {
        return i;
      }
    }
    return object->length;
  }
  for (size_t i = 0; i < object->length; i++) {
    if (equal(object->keys[i], key)) {
      return i;
    }
  }
  return object->length;
}

void zx_reserve_values(ZxRuntime *r, ZxHeap *heap, size_t needed) {
  size_t old = heap->capacity;
  if (needed <= old) {
    return;
  }
  size_t width = item_width(heap->type), limit = SIZE_MAX / width;
  if (needed > limit) {
    zx_error("collection size overflow");
  }
  size_t capacity = old ? old * 2 : (heap->type == ZX_OBJECT ? 1 : 4);
  if (capacity < needed || capacity > limit) {
    capacity = needed;
  }
  bool move = old && inline_values(heap);
  ZxValue *items = realloc(old && !move ? heap->items : NULL, capacity * width);
  if (!items) {
    zx_error("out of memory");
  }
  if (move) {
    memcpy(items, heap->items, heap->length * sizeof *items);
  }
  if (heap->type == ZX_OBJECT) {
    if (heap->length) {
      memmove(items + capacity, move ? heap->keys : items + old,
              heap->length * sizeof *items);
    }
    heap->keys = items + capacity;
  } else if (heap->type == ZX_TABLE) {
    size_t initialized = move ? heap->length : old;
    memset(items + initialized, 0, (capacity - initialized) * width);
  }
  heap->items = items;
  heap->capacity = capacity;
  r->allocation_bytes += (move ? capacity : capacity - old) * width;
}

#include "string_api.h"

/* An expression typed as any obtains its member with GET before CALL. Keep
 * the actual receiver here so these calls use the normal ZX method dispatch. */
static ZxValue call_sequence_method(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                    size_t);

static ZxValue bound_sequence_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  return call_sequence_method(r, fn, fn.heap->items[0], args, n);
}

/* A borrowed prototype method keeps its intrinsic even when .call supplies
 * a receiver belonging to a different class. */
static ZxValue sequence_member(ZxRuntime *r, int kind, ZxValue receiver, ZxValue key) {
  ZxValue capture[] = {receiver, key, zx_number(kind)};
  return zx_native_closure(r, bound_sequence_call, capture, 3);
}

static const char *const array_method_names[] = {
    "keys",     "values",        "entries", "at",       "slice",      "includes",
    "indexOf",  "lastIndexOf",   "find",    "findLast", "findIndex",  "findLastIndex",
    "every",    "some",          "filter",  "forEach",  "map",        "flatMap",
    "reduce",   "reduceRight",   "flat",    "concat",   "with",       "toReversed",
    "toSorted", "toSpliced",     "pop",     "shift",    "push",       "unshift",
    "splice",   "reverse",       "sort",    "fill",     "copyWithin", "join",
    "toString", "toLocaleString"};

static int sequence_method_name(int type, ZxValue key) {
  if (type == ZX_NUMBER) {
    return named(key, "toString") || named(key, "valueOf") ||
           named(key, "toLocaleString") || named(key, "toFixed") ||
           named(key, "toPrecision") || named(key, "toExponential");
  }
  if (type == ZX_STRING) {
    for (size_t i = 0; i < sizeof zx_string_api / sizeof *zx_string_api; i++) {
      if (named(key, zx_string_api[i].name)) {
        return 1;
      }
    }
  } else if (type == ZX_ARRAY) {
    for (size_t i = 0; i < sizeof array_method_names / sizeof *array_method_names;
         i++) {
      if (named(key, array_method_names[i])) {
        return 1;
      }
    }
  }
  return 0;
}

enum { ZX_NULL_PROTOTYPE = 2, ZX_TEMPLATE_ARRAY = 3, ZX_JSON_RAW = 4 };

static bool template_array(ZxValue v) {
  return v.type == ZX_ARRAY && v.heap->builtin == ZX_TEMPLATE_ARRAY;
}

static ZxValue array_from_constructor(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue iterator_from(ZxRuntime *, ZxValue);
static int iterator_instance(ZxRuntime *, ZxValue);
static ZxValue iterator_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                 size_t);
static ZxValue iterator_constructor(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue iterator_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue iterator_intrinsic(ZxRuntime *, ZxValue, ZxValue);
static void math_namespace(ZxRuntime *, ZxValue);

#include "properties.h"
static bool typed_number_element(ZxValue, ZxValue, ZxValue *, bool);
static int is_array_object(ZxRuntime *, ZxValue);
static ZxValue proxy_new(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue proxy_intrinsic(ZxRuntime *);
static ZxValue intl_namespace(ZxRuntime *);
static ZxValue regexp_builtin(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue regexp_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue regexp_fields(ZxValue);
static ZxValue regexp_construct(ZxRuntime *, const ZxValue *, size_t);
static ZxValue uri_builtin(ZxRuntime *, int, ZxValue);
static ZxValue proxy_own_keys(ZxRuntime *, ZxValue, int, int);

static ZxValue function_member(ZxRuntime *, ZxValue, ZxValue);
static ZxValue zx_method_intrinsic(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                   size_t);

static int string_intrinsic(ZxRuntime *r, ZxValue method, ZxValue name) {
  return native_function_is(r, method, bound_sequence_call) &&
         method.heap->length == 3 && method.heap->items[2].type == ZX_NUMBER &&
         method.heap->items[2].number == ZX_STRING &&
         equal(method.heap->items[1], name);
}

/* Keep the receiver through the entire static inheritance chain. The holder
 * supplies the descriptor, while a getter observes the original receiver. */
static ZxValue function_get_as(ZxRuntime *r, ZxValue v, ZxValue key, ZxValue receiver) {
  while (v.type == ZX_FUNCTION) {
    if (is_proxy(v)) {
      ZxValue args[] = {v, key, receiver};
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_GET, args, 3);
    }
    ZxValue fields = function_fields(r, v, 0);
    if (own_field(r, fields, key)) {
      return property_state(r, fields, key).flags & PROP_ACCESSOR
                 ? read_record_as(r, fields, key, receiver)
                 : raw_field(r, fields, key);
    }
    ZxValue own = function_member(r, v, key);
    if (own.type != ZX_VOID) {
      return own;
    }
    v = object_prototype(r, v);
  }
  if (v.type == ZX_OBJECT) {
    return read_record_as(r, v, key, receiver);
  }
  return proxy_object(v) ? zx_get(r, v, key) : zx_void();
}

/* Materialize the shared intrinsic on first access, even when a method is
 * read before Array.prototype itself. Deleted methods stay deleted. */
static void ensure_array_member(ZxRuntime *r, ZxValue key) {
  if (known_prototype(r, "Array").type == ZX_VOID &&
      (sequence_method_name(ZX_ARRAY, key) || named(key, "constructor") ||
       (zx_is_symbol(key) && equal(key, well_known_key(r, "iterator"))))) {
    intrinsic_prototype(r, zx_utf8(r, "Array"));
  }
}

static ZxValue array_get_as(ZxRuntime *r, ZxValue array, ZxValue key,
                            ZxValue receiver) {
  size_t index;
  if (array_key(key, &index)) {
    return array_read_index(r, array, index, receiver);
  }
  if (key.type == ZX_NUMBER) {
    key = property_key(r, key);
  }
  if (named(key, "length")) {
    return zx_number(array_length(r, array));
  }
  ensure_array_member(r, key);
  while (array.type == ZX_ARRAY) {
    ZxValue fields = array_fields(r, array, 0);
    if (own_field(r, fields, key)) {
      return read_record_as(r, fields, key, receiver);
    }
    array = array_parent(r, array);
  }
  if (array.type == ZX_OBJECT) {
    return read_record_as(r, array, key, receiver);
  }
  if (array.type == ZX_VOID) {
    return object_member(r, receiver, key);
  }
  if (array.type == ZX_NULL) {
    return zx_void();
  }
  if (is_proxy(array)) {
    ZxValue params[] = {array, key, receiver};
    return proxy_reflect(r, ZX_BUILTIN_REFLECT_GET, params, 3);
  }
  return zx_get(r, array, key);
}

ZxValue zx_get(ZxRuntime *r, ZxValue v, ZxValue key) {
  if (v.type == ZX_OBJECT) {
    return read_record(r, v, property_key(r, key));
  }
  if (v.type == ZX_FUNCTION) {
    return function_get_as(r, v, property_key(r, key), v);
  }
  if (v.type == ZX_ARRAY) {
    if (key.type != ZX_NUMBER && key.type != ZX_STRING && !zx_is_symbol(key)) {
      key = property_key(r, key);
    }
    return array_get_as(r, v, key, v);
  }
  if (v.type == ZX_STRING && named(key, "length")) {
    return zx_number((double)v.heap->length);
  }
  if (v.type == ZX_STRING && key.type == ZX_STRING &&
      sequence_method_name(v.type, key)) {
    ZxValue prototype = known_prototype(r, "String");
    if (prototype.type != ZX_VOID) {
      ZxValue method = read_record_as(r, prototype, key, v);
      if (!string_intrinsic(r, method, key)) {
        return method;
      }
    }
    return sequence_member(r, v.type, v, key);
  }
  if (v.type == ZX_STRING) {
    size_t i;
    if (array_key(key, &i)) {
      return i < v.heap->length ? string_span(r, v.heap->text + i, 1) : zx_void();
    }
  }
  if (v.type == ZX_BOOLEAN || v.type == ZX_STRING || v.type == ZX_NUMBER) {
    return read_record_as(r, object_prototype(r, v), property_key(r, key), v);
  }
  if (zx_is_promise(v)) {
    ZxValue fields = v.heap->items[0];
    ZxValue proto = fields.type == ZX_OBJECT ? fields : object_prototype(r, v);
    return proto.type == ZX_OBJECT ? read_record_as(r, proto, property_key(r, key), v)
                                   : zx_void();
  }
  if (v.type == ZX_USERDATA) {
    ZxValue element;
    if (key.type == ZX_NUMBER && typed_number_element(v, key, &element, false)) {
      return element;
    }
    if (buffer_or_data_view(v)) {
      return buffer_get_as(r, v, property_key(r, key), v);
    }
    if (typed_array_object(v)) {
      return zx_userdata_get(r, v, property_key(r, key));
    }
    /* Collection indexes are ordinary property names, just as in zx_set. */
    if (key.type == ZX_NUMBER && zx_collection_kind(v)) {
      key = property_key(r, key);
    }
    ZxValue fields = property_storage(r, v, 0);
    if (own_field(r, fields, key)) {
      return read_record_as(r, fields, key, v);
    }
    ZxValue proto = v.heap->items[1];
    if (zx_is_symbol(v) || big_data(v)) {
      return read_record_as(r, object_prototype(r, v), property_key(r, key), v);
    }
    if (proto.type == ZX_OBJECT && zx_has(r, proto, key)) {
      return read_record_as(r, proto, key, v);
    }
    return zx_userdata_get(r, v, key);
  }
  if (v.type == ZX_TABLE) {
    return zx_table_read(r, v, key);
  }
  property_error(r, "property access requires an object");
}

void zx_set(ZxRuntime *r, ZxValue v, ZxValue key, ZxValue value) {
  if (v.type == ZX_OBJECT) {
    key = property_key(r, key);
    if (key.type != ZX_STRING && !zx_is_symbol(key)) {
      property_error(r, "property assignment requires an object");
    }
    ObjectIndex *info = v.heap->data;
    if (!named(key, "__proto__")) {
      if (!info && r->prototypes.type == ZX_VOID) {
        put_field(r, v, key, value);
        return;
      }
      /* An index alone does not change the attributes of an existing field.
         Only additions need to check extensibility and inherited setters. */
      if (!info || info->descriptors.type == ZX_VOID) {
        size_t index = object_key(r, v.heap, key, NULL);
        if (index < v.heap->length) {
          v.heap->items[index] = value;
          return;
        }
      }
    }
    if (!record_write(r, v, key, value, v)) {
      property_error(r, "cannot assign property");
    }
    return;
  }
  if (v.type == ZX_USERDATA && key.type == ZX_NUMBER && value.type == ZX_NUMBER &&
      typed_number_element(v, key, &value, true)) {
    return;
  }
  if ((v.type == ZX_FUNCTION && !is_proxy(v)) || zx_is_promise(v) ||
      buffer_or_data_view(v) || zx_collection_kind(v)) {
    if (!record_write(r, v, property_key(r, key), value, v)) {
      property_error(r, "cannot assign property");
    }
    return;
  }
  if (v.type == ZX_BOOLEAN || v.type == ZX_NUMBER || v.type == ZX_STRING ||
      zx_is_symbol(v) || big_data(v)) {
    key = property_key(r, key);
    size_t index;
    if ((v.type == ZX_STRING && (named(key, "length") ||
                                 (array_key(key, &index) && index < v.heap->length))) ||
        !record_write(r, object_prototype(r, v), key, value, v)) {
      property_error(r, "cannot assign primitive property");
    }
    return;
  }
  if (v.type == ZX_FUNCTION && is_proxy(v)) {
    ZxValue args[] = {v, key, value};
    if (!zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_SET, args, 3))) {
      property_error(r, "proxy rejected assignment");
    }
    return;
  }
  if (v.type == ZX_USERDATA && v.heap->builtin == ZX_USERDATA_ACCESSOR) {
    ZxValue args[] = {v, key, value};
    zx_call(r, v.heap->items[0], args, 3);
    return;
  }
  if (v.type == ZX_TABLE) {
    zx_table_write(r, v, key, value);
    return;
  }
  if (v.type == ZX_ARRAY) {
    if (!array_write(r, v, key, value)) {
      property_error(r, "cannot assign array property");
    }
    return;
  }
  property_error(r, "property assignment requires an object");
}

int zx_has(ZxRuntime *r, ZxValue v, ZxValue key) {
  if (is_proxy(v)) {
    ZxValue args[] = {v, key};
    return zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_HAS, args, 2));
  }
  if (v.type == ZX_FUNCTION) {
    key = property_key(r, key);
    if (own_field(r, function_fields(r, v, 0), key) ||
        function_member(r, v, key).type != ZX_VOID) {
      return 1;
    }
    ZxValue parent = object_prototype(r, v);
    return proxy_object(parent) && zx_has(r, parent, key);
  }
  if (v.type == ZX_OBJECT) {
    key = property_key(r, key);
    for (;;) {
      if (object_key(r, v.heap, key, NULL) < v.heap->length) {
        return 1;
      }
      ZxValue parent = record_parent(r, v);
      if (parent.type == ZX_NULL ||
          (parent.type == ZX_VOID && v.heap->builtin == ZX_NULL_PROTOTYPE)) {
        return 0;
      }
      if (parent.type == ZX_VOID) {
        return named(key, "constructor") || object_method_name(key);
      }
      if (parent.type != ZX_OBJECT) {
        return zx_has(r, parent, key);
      }
      v = parent;
    }
  }
  if (v.type == ZX_ARRAY) {
    if (named(key, "length")) {
      return 1;
    }
    size_t index;
    if (array_key(key, &index)) {
      if (array_own_index(r, v, index)) {
        return 1;
      }
      ZxValue parent = array_parent(r, v);
      return proxy_object(parent) && zx_has(r, parent, key);
    }
    ensure_array_member(r, key);
    if (own_field(r, array_fields(r, v, 0), key)) {
      return 1;
    }
    ZxValue parent = array_parent(r, v);
    return parent.type == ZX_VOID ? named(key, "constructor") || object_method_name(key)
                                  : proxy_object(parent) && zx_has(r, parent, key);
  }
  if (v.type == ZX_USERDATA) {
    ZxValue name = property_key(r, key);
    if (own_field(r, property_storage(r, v, 0), name)) {
      return 1;
    }
    if (numeric_record_property(v, name)) {
      ZxValue parent = object_prototype(r, v);
      return proxy_object(parent) && zx_has(r, parent, name);
    }
  }
  if (v.type == ZX_USERDATA || v.type == ZX_TABLE) {
    return zx_get(r, v, key).type != ZX_VOID;
  }
  property_error(r, "right operand of in must be an object");
}

void zx_object_delete(ZxRuntime *r, ZxValue v, ZxValue key) {
  if (v.type != ZX_OBJECT) {
    property_error(r, "property deletion requires an object");
  }
  ZxHeap *object = v.heap;
  size_t index = object_key(r, object, key, NULL);
  if (index == object->length) {
    return;
  }
  size_t bytes = (--object->length - index) * sizeof(ZxValue);
  memmove(object->keys + index, object->keys + index + 1, bytes);
  memmove(object->items + index, object->items + index + 1, bytes);
  /* Moving dense slots invalidates the index, but descriptor and prototype
   * metadata survive an index rebuild. */
  ObjectIndex *info = object->data;
  if (info) {
    if (info->descriptors.type == ZX_OBJECT) {
      zx_object_delete(r, info->descriptors, key);
    }
    rebuild_object_index(r, object, object->length);
  }
}

static uint32_t uint32(double value) {
  return zx_to_uint32(value);
}

static double signed32(uint32_t value) {
  return zx_i32_signed(value);
}

static ZxValue binary_other(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  if (op == 6 || op == 7) {
    return zx_boolean(op == 6 ? equal(a, b) : !equal(a, b));
  }
  /* ToPrimitive is observable. Perform it left-to-right and keep the
   * first result alive across the second conversion. */
  if (proxy_object(a) || proxy_object(b)) {
    int hint = op == 0 ? -1 : 0;
    int numeric = (op >= 1 && op <= 5) || (op >= 12 && op <= 17);
    a = ordinary_primitive(r, a, hint);
    if (numeric && !big_data(a)) {
      a = zx_number(property_number(r, a));
    }
    ZxRoots roots = {r->roots, &a, 1};
    r->roots = &roots;
    b = ordinary_primitive(r, b, hint);
    if (numeric && !big_data(b)) {
      b = zx_number(property_number(r, b));
    }
    r->roots = roots.parent;
  }
  if (op == 0 && (a.type == ZX_STRING || b.type == ZX_STRING)) {
    a = zx_text(r, a);
    b = zx_text(r, b);
    ZxValue v = heap(r, ZX_STRING, a.heap->length + b.heap->length);
    memcpy(v.heap->text, a.heap->text, a.heap->length * 2);
    memcpy(v.heap->text + a.heap->length, b.heap->text, b.heap->length * 2);
    return v;
  }
  if (big_data(a) || big_data(b)) {
    return big_binary(r, op, a, b);
  }
  if (a.type == ZX_STRING && b.type == ZX_STRING && op >= 8 && op <= 11) {
    size_t n = a.heap->length < b.heap->length ? a.heap->length : b.heap->length;
    int c = 0;
    for (size_t i = 0; i < n; i++) {
      if (a.heap->text[i] != b.heap->text[i]) {
        c = a.heap->text[i] < b.heap->text[i] ? -1 : 1;
        break;
      }
    }
    if (!c) {
      c = a.heap->length < b.heap->length ? -1 : a.heap->length > b.heap->length;
    }
    return zx_boolean(op == 8 ? c < 0 : op == 9 ? c <= 0 : op == 10 ? c > 0 : c >= 0);
  }
  a = zx_number(property_number(r, a));
  b = zx_number(property_number(r, b));
  return zx_binary(r, op, a, b);
}

ZxValue zx_binary(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  return zx_eval_binary(r, op, a, b);
}

ZxValue zx_binary_special(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  if (op == 19 || op == 20) {
    int same = loose_equal(r, a, b);
    return zx_boolean(op == 19 ? same : !same);
  }
  if (op == 18) {
    return zx_boolean(zx_has(r, b, a));
  }
  if (a.type != ZX_NUMBER || b.type != ZX_NUMBER) {
    return binary_other(r, op, a, b);
  }
  double x = a.number, y = b.number;
  switch (op) {
  case 4:
    return zx_number(zx_number_remainder(x, y));
  case 5:
    return zx_number(isinf(y) && fabs(x) == 1 ? NAN : pow(x, y));
  case 12:
  case 13:
  case 14:
  case 15:
  case 16:
  case 17:
    return zx_number(zx_bitwise_number(op, x, y));
  default:
    zx_error("invalid binary operation");
  }
}

ZxValue zx_unary(ZxRuntime *r, unsigned op, ZxValue v) {
  if (op == 0) {
    return zx_boolean(!zx_truth(v));
  }
  v = ordinary_primitive(r, v, 0);
  if (big_data(v)) {
    if (op == 1) {
      BigInt *result = big_copy(big_data(v));
      result->negative ^= 1;
      return big_value(r, result);
    }
    if (op == 3) {
      return big_binary(r, 14, v, zx_bigint_i64(r, -1));
    }
    property_error(r, "invalid unary operator on BigInt");
  }
  if (v.type != ZX_NUMBER) {
    v = zx_number(property_number(r, v));
  }
  if (op == 3) {
    return zx_number(signed32(~uint32(v.number)));
  }
  return zx_number(op == 1 ? -v.number : v.number);
}

ZxValue zx_builtin_number(ZxRuntime *, const ZxValue *, size_t);
static ZxValue shadow_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue shadow_constructor(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue shadow_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue shadow_construct(ZxRuntime *, ZxValue);
static ZxValue shadow_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);
static ZxValue shadow_invoke(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);
static ZxValue shadow_intrinsic(ZxRuntime *);
static ZxValue shadow_link(ZxRuntime *, ZxValue, ZxValue);
#include "function_members.h"
ZxValue zx_parse_number(ZxValue, int, uint32_t);
ZxValue zx_radix_string(ZxRuntime *, double, double);
ZxValue zx_number_string(ZxRuntime *, double, double, int, int);

#include "typed_array.h"
#include "atomics.h"
static ZxValue reflection_builtin(ZxRuntime *, int, const ZxValue *, size_t);
static void reflect_namespace(ZxRuntime *, ZxValue);
static ZxValue object_builtin(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue builtin_call(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue mapping_builtin(ZxRuntime *, const ZxValue *, size_t);
static void disposal_prototype(ZxRuntime *, int, ZxValue);
static ZxValue json_stringify_options(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static ZxValue json_raw(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue json_is_raw(ZxRuntime *, ZxValue, const ZxValue *, size_t);
#include "date.h"

/* Intrinsics belong to a runtime. GetPrototypeOf and constructor.prototype
 * must share identities, including when a constructor is read repeatedly. */
static ZxValue intrinsic_prototype(ZxRuntime *r, ZxValue key) {
  if (r->prototypes.type == ZX_VOID) {
    r->prototypes = zx_object(r, NULL, NULL, 0);
  }
  ZxValue prototype = raw_field(r, r->prototypes, key);
  if (prototype.type == ZX_VOID) {
    if (named(key, "PromiseConstructor")) {
      intrinsic_prototype(r, zx_utf8(r, "Promise"));
      return raw_field(r, r->prototypes, key);
    }
    if (named(key, "ProxyConstructor")) {
      return proxy_intrinsic(r);
    }
    if (named(key, "ShadowRealmConstructor")) {
      return shadow_intrinsic(r);
    }
    ZxValue ctor = zx_void();
    prototype = named(key, "Function")
                    ? zx_native_closure(r, function_prototype_call, &ctor, 1)
                : named(key, "Array") ? zx_array(r, NULL, 0)
                                      : zx_object(r, NULL, NULL, 0);
    for (size_t i = 0; i < sizeof error_names / sizeof *error_names; i++) {
      if (named(key, error_names[i])) {
        error_field(r, prototype, "name", key);
        error_field(r, prototype, "message", zx_utf8(r, ""));
        if (i) {
          object_info(r, prototype)->prototype =
              intrinsic_prototype(r, zx_utf8(r, "Error"));
        }
      }
    }
    put_field(r, r->prototypes, key, prototype);
    if (named(key, "Math") || named(key, "JSON") || named(key, "Reflect")) {
      ZxValue tag = well_known_key(r, "toStringTag");
      put_field(r, prototype, tag, key);
      save_state(r, prototype, tag, (PropertyState){.flags = PROP_CONFIG});
    }
    if (named(key, "Math")) {
      math_namespace(r, prototype);
    } else if (named(key, "Reflect")) {
      reflect_namespace(r, prototype);
    } else if (named(key, "JSON")) {
      builtin_field(r, prototype, "rawJSON", zx_native_closure(r, json_raw, NULL, 0),
                    PROP_WRITE | PROP_CONFIG);
      builtin_field(r, prototype, "isRawJSON",
                    zx_native_closure(r, json_is_raw, NULL, 0),
                    PROP_WRITE | PROP_CONFIG);
      builtin_field(r, prototype, "parse", zx_builtin(r, 15), PROP_WRITE | PROP_CONFIG);
      builtin_field(r, prototype, "stringify", zx_builtin(r, 16),
                    PROP_WRITE | PROP_CONFIG);
    } else if (named(key, "Iterator") || named(key, "IteratorConstructor")) {
      prototype = iterator_intrinsic(r, key, prototype);
    } else if (named(key, "DisposableStack") || named(key, "AsyncDisposableStack")) {
      initialize_prototype(r, key, prototype);
      disposal_prototype(r, named(key, "AsyncDisposableStack"), prototype);
    } else {
      initialize_prototype(r, key, prototype);
    }
  }
  return prototype;
}

ZxValue zx_function_constructor(ZxRuntime *r) {
  return intrinsic_prototype(r, zx_utf8(r, "Function")).heap->items[0];
}

#include "disposal.h"

static ZxValue object_prototype(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_VOID || value.type == ZX_NULL) {
    property_error(r, "cannot convert null or undefined to object");
  }
  if (value.type == ZX_USERDATA && value.heap->items[1].type != ZX_VOID) {
    return value.heap->items[1];
  }
  if (value.type == ZX_FUNCTION || value.type == ZX_ARRAY) {
    ZxValue parent = explicit_parent(r, value);
    if (parent.type != ZX_VOID) {
      return parent;
    }
  }
  if (value.type == ZX_FUNCTION && async_function(r, value)) {
    return intrinsic_prototype(r, zx_utf8(r, "AsyncFunction"));
  }
  if (value.type == ZX_FUNCTION && ZX_ERROR_CONSTRUCTOR(value.heap->builtin) &&
      value.heap->builtin != ZX_BUILTIN_ERROR) {
    return zx_builtin(r, ZX_BUILTIN_ERROR);
  }
  if (value.type == ZX_ARRAY && equal(value, known_prototype(r, "Array"))) {
    return intrinsic_prototype(r, zx_utf8(r, "Object"));
  }
  if (value.type == ZX_OBJECT && parent_record(value).type != ZX_VOID) {
    return parent_record(value);
  }
  if (value.type == ZX_OBJECT && value.heap->builtin == ZX_NULL_PROTOTYPE) {
    return zx_null();
  }
  if (error_kind(value)) {
    return intrinsic_prototype(
        r, zx_utf8(r, error_names[error_kind(value) - ZX_BUILTIN_ERROR]));
  }
  if (r->prototypes.type == ZX_OBJECT && value.type == ZX_OBJECT) {
    for (size_t i = 0; i < r->prototypes.heap->length; i++) {
      if (equal(r->prototypes.heap->items[i], value)) {
        for (size_t j = 1; j < sizeof error_names / sizeof *error_names; j++) {
          if (named(r->prototypes.heap->keys[i], error_names[j])) {
            return intrinsic_prototype(r, zx_utf8(r, "Error"));
          }
        }
        return named(r->prototypes.heap->keys[i], "Object")
                   ? zx_null()
                   : intrinsic_prototype(r, zx_utf8(r, "Object"));
      }
    }
  }
  NumericView *view = as_view(value);
  if (view) {
    return intrinsic_prototype(r, zx_utf8(r, zx_view_names[view->kind]));
  }
  const char *name = value.type == ZX_USERDATA   ? value.heap->userdata_class->name
                     : value.type == ZX_NUMBER   ? "Number"
                     : value.type == ZX_STRING   ? "String"
                     : value.type == ZX_BOOLEAN  ? "Boolean"
                     : value.type == ZX_FUNCTION ? "Function"
                     : value.type == ZX_ARRAY    ? "Array"
                                                 : "Object";
  return intrinsic_prototype(r, zx_utf8(r, name));
}

static ZxValue array_from(ZxRuntime *, const ZxValue *, size_t);
static ZxValue collection_builtin(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue collection_iterator(ZxRuntime *, ZxValue, ZxValue);

static ZxValue read_jsx_binding(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  (void)args;
  (void)n;
  ZxValue *state = fn.heap->items;
  if (state[2].type != ZX_VOID) {
    /* A closed dialog or hidden branch can delay the first read for many
       renders. Discard the old value and read its current dependencies. */
    bool current = state[2].number == r->jsx_generation;
    ZxValue initial = state[1];
    state[1] = state[2] = zx_void();
    if (current) {
      return initial;
    }
  }
  return zx_call(r, state[0], NULL, 0);
}

static ZxValue string_raw(ZxRuntime *, const ZxValue *, size_t);
static ZxValue create_realm(ZxRuntime *);
#ifndef ZX_NO_ASYNC
static ZxValue import_call(ZxRuntime *, const ZxValue *, size_t);
#endif

static ZxValue builtin_call(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (id == ZX_BUILTIN_MAPPING) {
    return mapping_builtin(r, args, n);
  }
  /* Neutral value machinery for compatibility modules. Each entry wraps one
     engine primitive; language rules stay in the module. */
  if (id >= ZX_BUILTIN_TABLE_NEW && id < ZX_BUILTIN_COUNT) {
    switch (id) {
    case ZX_BUILTIN_TABLE_NEW:
      if (n != 2 || args[0].type != ZX_NUMBER || args[1].type != ZX_NUMBER ||
          args[0].number < 0 || args[1].number < 0) {
        zx_error("table construction requires two sizes");
      }
      return zx_table(r, (size_t)args[0].number, (size_t)args[1].number);
    case ZX_BUILTIN_TABLE_GET:
      if (n != 2 || args[0].type != ZX_TABLE) {
        zx_error("raw table access requires a table");
      }
      return zx_table_get(args[0], args[1]);
    case ZX_BUILTIN_TABLE_SET:
      if (n != 3 || args[0].type != ZX_TABLE) {
        zx_error("raw table access requires a table");
      }
      zx_table_set(r, args[0], args[1], args[2]);
      return zx_void();
    case ZX_BUILTIN_TABLE_LENGTH:
      if (!n || args[0].type != ZX_TABLE) {
        zx_error("table length requires a table");
      }
      return zx_number((double)zx_table_length(args[0]));
    case ZX_BUILTIN_TABLE_META:
      if (!n || args[0].type != ZX_TABLE) {
        zx_error("table metatables require a table");
      }
      return zx_table_metatable(args[0]);
    case ZX_BUILTIN_TABLE_SET_META:
      if (n != 2 || args[0].type != ZX_TABLE) {
        zx_error("table metatables require a table");
      }
      zx_table_set_metatable(args[0], args[1]);
      return zx_void();
    case ZX_BUILTIN_VALUE_META:
      return n ? zx_lua_metatable(r, args[0]) : zx_void();
    case ZX_BUILTIN_VALUE_SET_META:
      if (n != 2) {
        zx_error("setmetatable requires a value and a metatable");
      }
      zx_lua_set_metatable(r, args[0], args[1]);
      return zx_void();
    case ZX_BUILTIN_SAME_VALUE:
      return zx_number(n == 2 && zx_lua_raw_equal(args[0], args[1]));
    case ZX_BUILTIN_IS_PACK:
      return zx_number(n && zx_lua_is_pack(args[0]));
    case ZX_BUILTIN_MAKE_PACK: {
      if (!n || args[0].type != ZX_ARRAY) {
        zx_error("a result pack requires an array");
      }
      if (zx_lua_is_pack(args[0]) || !args[0].heap->length) {
        return args[0].heap->length ? args[0] : zx_lua_pack(r, NULL, 0);
      }
      return zx_lua_pack(r, args[0].heap->items, args[0].heap->length);
    }
    case ZX_BUILTIN_AS_BYTES:
      return n ? zx_lua_bytes(r, args[0]) : zx_void();
    case ZX_BUILTIN_AS_LITERAL_BYTES:
      return n ? zx_lua_literal_bytes(r, args[0]) : zx_void();
    case ZX_BUILTIN_AS_TEXT:
      return n ? zx_lua_text(r, args[0]) : zx_void();
    case ZX_BUILTIN_BYTES_OF: {
      if (!n || args[0].type != ZX_ARRAY) {
        zx_error("a byte string requires an array of byte values");
      }
      size_t length = args[0].heap->length;
      ZxValue result = zx_heap_value(r, ZX_STRING, length);
      for (size_t i = 0; i < length; i++) {
        ZxValue unit = args[0].heap->items[i];
        if (unit.type != ZX_NUMBER || unit.number < 0 || unit.number > 255 ||
            trunc(unit.number) != unit.number) {
          zx_error("byte strings take integers from 0 through 255");
        }
        result.heap->text[i] = (uint16_t)(unsigned char)unit.number;
      }
      result.heap->builtin = ZX_HEAP_BYTES;
      return result;
    }
    case ZX_BUILTIN_TAIL_REQUEST: {
      if (n != 2 || args[1].type != ZX_ARRAY) {
        zx_error("a tail request requires a function and an argument array");
      }
      ZxValue request = zx_heap_value(r, ZX_ARRAY, args[1].heap->length + 1);
      request.heap->items[0] = args[0];
      memcpy(request.heap->items + 1, args[1].heap->items,
             args[1].heap->length * sizeof *request.heap->items);
      request.heap->builtin = ZX_HEAP_TAIL;
      return request;
    }
    case ZX_BUILTIN_INVOKE_VALUES:
      if (n != 2 || args[1].type != ZX_ARRAY) {
        zx_error("a dynamic call requires a function and an argument array");
      }
      return zx_call_values(r, args[0], args[1].heap->items, args[1].heap->length);
    case ZX_BUILTIN_VALUE_ID: {
      int identified = n && (args[0].type == ZX_TABLE || args[0].type == ZX_FUNCTION ||
                             args[0].type == ZX_USERDATA ||
                             args[0].type == ZX_PROMISE || args[0].type == ZX_CELL);
      return zx_number(identified ? (double)((uint64_t)(uintptr_t)args[0].heap >> 4)
                                  : 0.0);
    }
    case ZX_BUILTIN_IS_CLOSURE:
      return zx_number(n && args[0].type == ZX_FUNCTION &&
                       args[0].heap->builtin == ZX_HEAP_CLOSURE);
    case ZX_BUILTIN_CALL_WITH_RECEIVER:
      if (n != 3 || args[2].type != ZX_ARRAY) {
        zx_error("a receiver call requires a function, a receiver and arguments");
      }
      if (args[0].type == ZX_FUNCTION && args[0].heap->builtin == ZX_HEAP_NATIVE &&
#ifndef ZX_NO_ASYNC
          !native_function_is(r, args[0], promise_method)
#else
          1
#endif
      ) {
        /* Lua natives take the receiver as their first argument, and their
           argument checks report it as self. Prototype methods below keep
           the receiver separate. */
        ZxHeap *rest = args[2].heap;
        size_t count = rest->length + 1;
        ZxScratch scratch;
        ZxValue *merged = zx_scratch_begin(r, &scratch, count);
        merged[0] = args[1];
        if (rest->length) {
          memcpy(merged + 1, rest->items, rest->length * sizeof *merged);
        }
        ZxValue result = zx_native_method_call(r, args[0], merged, count);
        zx_scratch_end(r, &scratch);
        return result;
      }
      return zx_call_receiver(r, args[0], args[1], args[2].heap->items,
                              args[2].heap->length);
    case ZX_BUILTIN_PARAMETER_TYPE: {
      if (n != 2 || args[0].type != ZX_FUNCTION ||
          args[0].heap->builtin != ZX_HEAP_CLOSURE || args[1].type != ZX_NUMBER) {
        return zx_number(0);
      }
      const ZxFunction *f = &r->program.functions[args[0].heap->function];
      size_t index = (size_t)args[1].number;
      if (args[1].number < 0 || index >= f->arity) {
        return zx_number(-1);
      }
      return zx_number(f->parameters[index]);
    }
    case ZX_BUILTIN_VALUE_TYPE:
      return zx_number(n ? (double)args[0].type : 0.0);
    case ZX_BUILTIN_TABLE_ENTRY: {
      if (n != 2 || args[0].type != ZX_TABLE) {
        zx_error("table iteration requires a table");
      }
      ZxValue key = args[1], value;
      if (!zx_table_next(args[0], &key, &value)) {
        return zx_void();
      }
      ZxValue pair = zx_array(r, (ZxValue[]){key, value}, 2);
      return pair;
    }
    case ZX_BUILTIN_IS_BYTES:
      return zx_number(n && args[0].type == ZX_STRING &&
                       args[0].heap->builtin == ZX_HEAP_BYTES);
    case ZX_BUILTIN_FUNCTION_FIELD: {
      if (n != 2 || args[0].type != ZX_FUNCTION || args[1].type != ZX_STRING) {
        return zx_void();
      }
      ZxValue fields;
      if (args[0].heap->builtin == ZX_HEAP_NATIVE &&
          args[0].heap->function_properties) {
        fields = *args[0].heap->function_properties;
      } else if (args[0].heap->builtin == ZX_HEAP_CLOSURE && args[0].heap->data) {
        fields = (ZxValue){ZX_OBJECT, .heap = args[0].heap->data};
      } else {
        return zx_void();
      }
      if (fields.type != ZX_OBJECT) {
        return zx_void();
      }
      ZxValue text = zx_lua_text(r, args[1]);
      for (size_t i = 0; i < fields.heap->length; i++) {
        if (zx_lua_raw_equal(fields.heap->keys[i], text) &&
            zx_enumerable(r, fields, text)) {
          return zx_get(r, args[0], text);
        }
      }
      return zx_void();
    }
    case ZX_BUILTIN_USERDATA_STATE:
      return n && args[0].type == ZX_USERDATA &&
                     args[0].heap->items[0].type == ZX_OBJECT
                 ? args[0].heap->items[0]
                 : zx_void();
    case ZX_BUILTIN_IS_ACCESSOR:
      return zx_number(n && args[0].type == ZX_USERDATA &&
                       args[0].heap->builtin == ZX_USERDATA_ACCESSOR);
    case ZX_BUILTIN_SEQUENCE_LENGTH: {
      size_t length;
      if (!n || !zx_lua_sequence_length(args[0], &length)) {
        return zx_void();
      }
      return zx_number((double)length);
    }
    case ZX_BUILTIN_USERDATA_CLASS:
      return n && args[0].type == ZX_USERDATA
                 ? zx_utf8(r, args[0].heap->userdata_class->name)
                 : zx_void();
    default:
      zx_error("invalid value builtin");
    }
  }
  if (id == ZX_BUILTIN_STRING_RAW) {
    return string_raw(r, args, n);
  }
  if (id == ZX_BUILTIN_TEMPLATE_OBJECT) {
    if (n != 2 || args[0].type != ZX_ARRAY || args[1].type != ZX_ARRAY ||
        args[0].heap->length != args[1].heap->length) {
      zx_error("invalid template literal arrays");
    }
    zx_set(r, args[0], zx_utf8(r, "raw"), args[1]);
    args[0].heap->builtin = args[1].heap->builtin = ZX_TEMPLATE_ARRAY;
    return args[0];
  }
  if (id == ZX_BUILTIN_REGEXP || id == ZX_BUILTIN_REGEXP_ESCAPE) {
    return regexp_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_ATOMICS) {
    return atomics_namespace(r);
  }
#ifndef ZX_NO_ASYNC
  if (id == ZX_BUILTIN_DYNAMIC_IMPORT) {
    return import_call(r, args, n);
  }
#endif
  if (id == ZX_BUILTIN_CREATE_REALM) {
    return create_realm(r);
  }
  if (id == ZX_BUILTIN_TEMPORAL) {
    return temporal_namespace(r);
  }
  if (id == ZX_BUILTIN_INTL) {
    return intl_namespace(r);
  }
  if (id == ZX_BUILTIN_PROXY || id == ZX_BUILTIN_REVOCABLE) {
    return proxy_new(r, id, args, n);
  }
  if (id >= ZX_BUILTIN_OBJECT && id <= ZX_BUILTIN_REFLECT_CONSTRUCT) {
    return reflection_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_FOR_IN_KEYS ||
      (id >= ZX_BUILTIN_OBJECT_VALUES && id <= ZX_BUILTIN_OBJECT_ASSIGN)) {
    return object_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_ITERATOR_FROM) {
    return iterator_from(r, n ? args[0] : zx_void());
  }
  if (id == ZX_BUILTIN_IS_ITERATOR) {
    return zx_boolean(n && iterator_instance(r, args[0]));
  }
  if (id == ZX_BUILTIN_JSX_BINDING) {
    if (n != 2 || args[0].type != ZX_FUNCTION) {
      zx_error("invalid JSX binding");
    }
    ZxValue state[] = {args[0], args[1], zx_number(r->jsx_generation)};
    return zx_native_closure(r, read_jsx_binding, state, 3);
  }
  if (id >= ZX_BUILTIN_SYMBOL && id <= ZX_BUILTIN_WELL_KNOWN_SYMBOL) {
    return symbol_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_OBJECT_SYMBOLS) {
    if (n && is_proxy(args[0])) {
      return proxy_own_keys(r, args[0], 1, 1);
    }
    return own_symbols(r, n ? symbol_storage(r, args[0]) : zx_void());
  }
  if (ZX_ERROR_CONSTRUCTOR(id)) {
    return error_new(r, id, args, n);
  }
  if (id == ZX_BUILTIN_IS_ERROR) {
    int kind = n ? error_kind(args[0]) : 0;
    int target =
        n > 1 && args[1].type == ZX_FUNCTION ? args[1].heap->builtin : ZX_BUILTIN_ERROR;
    return zx_boolean(kind && (target == ZX_BUILTIN_ERROR || kind == target));
  }
  if (id == ZX_BUILTIN_PRIVATE_RECEIVER) {
    if (n != 1) {
      zx_error("private initialization requires a receiver");
    }
    if (args[0].type == ZX_USERDATA) {
      const char *name = args[0].heap->userdata_class->name;
      if (name && (!strcmp(name, "Window") || !strcmp(name, "Location"))) {
        ZxValue keys[] = {zx_utf8(r, "name"), zx_utf8(r, "message")};
        ZxValue values[] = {zx_utf8(r, "TypeError"),
                            zx_utf8(r, "host object cannot hold private elements")};
        zx_throw(r, zx_object(r, keys, values, 2));
      }
    }
    return zx_void();
  }
  if (id >= ZX_BUILTIN_DATE && id <= ZX_BUILTIN_DATE_STRING) {
    return date_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_GET_PROTOTYPE_OF) {
    ZxValue target = n ? args[0] : zx_void();
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "cannot get the prototype of null or undefined");
    }
    if (is_proxy(target)) {
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_PROTOTYPE, args, n);
    }
    return object_prototype(r, target);
  }
  if (id == ZX_BUILTIN_PROTOTYPE && n == 3 && named(args[0], "ShadowRealm")) {
    return shadow_link(r, args[1], args[2]);
  }
  if (id == ZX_BUILTIN_PROTOTYPE && (n == 2 || n == 3) &&
      named(args[0], "PropertyKey")) {
    if (n == 3 && (args[2].type == ZX_NULL || args[2].type == ZX_VOID)) {
      property_error(r, "cannot convert null or undefined to object");
    }
    return property_key(r, args[1]);
  }
  if (id == ZX_BUILTIN_PROTOTYPE && n == 2 && named(args[0], "ClassPrototype")) {
    if (args[1].type == ZX_NULL) {
      return args[1];
    }
    if (!is_constructor(r, args[1])) {
      property_error(r, "class extends value is not a constructor");
    }
    ZxValue prototype = zx_get(r, args[1], zx_utf8(r, "prototype"));
    if (prototype.type != ZX_NULL && !proxy_object(prototype)) {
      property_error(r, "class extends value has an invalid prototype");
    }
    return prototype;
  }
  if (id == ZX_BUILTIN_PROTOTYPE && n == 1 && args[0].type == ZX_STRING) {
    return intrinsic_prototype(r, args[0]);
  }
  if (id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_MAP_GROUP_BY) {
    return collection_builtin(r, id, args, n);
  }
  if (id == ZX_BUILTIN_ARRAY && n == 1 && args[0].type == ZX_NUMBER) {
    size_t length = checked_array_length(r, args[0]);
    if (length > 1048576) {
      ZxValue result = zx_array(r, NULL, 0);
      resize_array(r, result, length);
      return result;
    }
    ZxValue result = heap(r, ZX_ARRAY, length);
    for (size_t i = 0; i < length; i++) {
      result.heap->items[i] = array_hole();
    }
    return result;
  }
  if (id == ZX_BUILTIN_ARRAY_OF || id == ZX_BUILTIN_ARRAY) {
    return zx_array(r, args, n);
  }
  if (id == ZX_BUILTIN_ARRAY_FROM) {
    return array_from(r, args, n);
  }
  if (id == ZX_BUILTIN_PROTECT) {
    if (n != 1 || args[0].type != ZX_FUNCTION) {
      zx_error("protected call requires a function");
    }
    ZxValue pair[2];
    pair[0] = zx_boolean(zx_protected_call(r, args[0], NULL, 0, &pair[1]));
    return zx_array(r, pair, 2);
  }
#ifndef ZX_NO_ASYNC
  if (id == ZX_BUILTIN_ASYNC_GET || id == ZX_BUILTIN_ASYNC_RUN ||
      id == ZX_BUILTIN_DELAY || id == ZX_BUILTIN_ARRAY_FROM_ASYNC ||
      (id >= ZX_BUILTIN_PROMISE && id <= ZX_BUILTIN_TASK_PROMISE) ||
      (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_TRY)) {
    return zx_promise_builtin(r, id, args, n);
  }
#endif
  if (id == ZX_BUILTIN_NUMERIC_ARRAY) {
    return numeric_constructor(r, args, n);
  }
  if (id == ZX_BUILTIN_C_TERMINATE) {
    if (n != 2 || args[0].type != ZX_NUMBER || args[1].type != ZX_NUMBER ||
        !(args[0].number >= INT_MIN && args[0].number <= INT_MAX)) {
      zx_error("C termination requires an exit status and mode");
    }
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__) || defined(ZX_PORTABLE)
    zx_error("C process termination requires a command-line host");
#else
    if (args[1].number == 2) {
      abort();
    }
    if (args[1].number == 1) {
      _Exit((int)args[0].number);
    }
    exit((int)args[0].number);
#endif
  }
  if (id == ZX_BUILTIN_C_ENVIRONMENT || id == ZX_BUILTIN_C_SYSTEM) {
    if (n != 1 || (args[0].type != ZX_STRING &&
                   !(id == ZX_BUILTIN_C_SYSTEM && args[0].type == ZX_NULL))) {
      zx_error("invalid C environment or command argument");
    }
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__) || defined(ZX_PORTABLE)
    if (id == ZX_BUILTIN_C_ENVIRONMENT) {
      return zx_void();
    }
    return zx_number(args[0].type == ZX_NULL ? 0 : -1);
#else
    char *text = args[0].type == ZX_STRING ? zx_to_utf8(r, args[0]) : NULL;
    ZxValue result;
    if (id == ZX_BUILTIN_C_ENVIRONMENT) {
      const char *value = getenv(text);
      result = value ? zx_utf8(r, value) : zx_void();
    } else {
      fflush(stdout);
      result = zx_number(system(text));
    }
    free(text);
    return result;
#endif
  }
  if (id == ZX_BUILTIN_C_CLOCK) {
    clock_t ticks = clock();
    return zx_number(
        ticks == (clock_t)-1 ? -1 : floor((double)ticks * 1e6 / CLOCKS_PER_SEC));
  }
  if (id == ZX_BUILTIN_C_STREAM) {
    if (n != 2 || args[0].type != ZX_NUMBER || args[1].type != ZX_NUMBER) {
      zx_error("C standard streams require a stream and byte");
    }
    double stream = args[0].number, value = args[1].number;
    if (stream == 0) {
      return zx_number(getchar());
    }
    if (stream != 1 && stream != 2) {
      zx_error("invalid C standard stream");
    }
    FILE *file = stream == 1 ? stdout : stderr;
    if (value == -1) {
      return zx_number(stream == 1 && r->write ? 0 : fflush(file));
    }
    if (!(value >= 0 && value <= 255 && value == floor(value))) {
      zx_error("invalid C stream byte");
    }
    unsigned char byte = (unsigned char)value;
    if (stream == 1 && r->write) {
      r->write(r->host, (const char *)&byte, 1);
      return zx_number(byte);
    }
    return zx_number(fputc(byte, file));
  }
  if (id == 0) {
    for (size_t i = 0; i < n; i++) {
      size_t length;
      char *s = zx_to_utf8_bytes(r, args[i], &length);
      if (i) {
        if (r->write) {
          r->write(r->host, " ", 1);
        } else {
          putchar(' ');
        }
      }
      if (r->write) {
        r->write(r->host, s, length);
      } else {
        fwrite(s, 1, length, stdout);
      }
      free(s);
    }
    if (r->write) {
      r->write(r->host, "\n", 1);
    } else {
      putchar('\n');
    }
    return zx_void();
  }
  if (id == 1) {
    if (n != 1) {
      zx_error("signal needs one argument");
    }
    ZxValue key = zx_utf8(r, "value");
    return zx_object(r, &key, args, 1);
  }
  if (id >= ZX_BUILTIN_ENCODE_URI && id <= ZX_BUILTIN_DECODE_COMPONENT) {
    return uri_builtin(r, id, n ? args[0] : zx_void());
  }
  if (id == ZX_BUILTIN_BOOLEAN) {
    return zx_boolean(n && zx_truth(args[0]));
  }
  if (id == ZX_BUILTIN_GLOBAL_NAN || id == ZX_BUILTIN_GLOBAL_FINITE) {
    double x = n ? property_number(r, args[0]) : NAN;
    return zx_boolean(id == ZX_BUILTIN_GLOBAL_NAN ? isnan(x) : isfinite(x));
  }
  if (id == ZX_BUILTIN_DISPOSABLE_STACK || id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK) {
    property_error(r, "disposable stack constructor requires new");
  }
  if (id == ZX_BUILTIN_FUNCTION_WRAP) {
    if (n != 4 || args[0].type != ZX_FUNCTION ||
        args[0].heap->builtin != ZX_HEAP_CLOSURE || args[3].type != ZX_NUMBER ||
        r->program.functions[args[0].heap->function].arity <
            (unsigned)(zx_truth(args[1]) + zx_truth(args[2]))) {
      zx_error("invalid function metadata");
    }
    return zx_native_closure(r, call_wrapped_function, args, n);
  }
  if (id == ZX_BUILTIN_BOXED_IS) {
    if (n != 2 || args[0].type != ZX_OBJECT || !args[0].heap->data) {
      return zx_boolean(0);
    }
    ObjectIndex *info = args[0].heap->data;
    int kind = args[1].number == 2                   ? ZX_STRING
               : args[1].number == ZX_BUILTIN_NUMBER ? ZX_NUMBER
                                                     : ZX_BOOLEAN;
    return zx_boolean(info->boxed.type == kind);
  }
  if (id == 2) {
    if (!n) {
      return zx_utf8(r, "");
    }
    ZxValue value = ordinary_primitive(r, args[0], 1);
    /* String() is an explicit text boundary. Dynamic calls retain byte
       strings; text conversion decodes their UTF-8 with replacement. */
    return zx_is_symbol(value) ? symbol_text(r, value)
                               : zx_lua_text(r, zx_text(r, value));
  }
  if (id == ZX_BUILTIN_BIGINT) {
    ZxValue value = n ? ordinary_primitive(r, args[0], 0) : zx_void();
    if (value.type == ZX_NUMBER &&
        (!isfinite(value.number) || trunc(value.number) != value.number)) {
      numeric_range_error(r, "BigInt requires an integer");
    }
    if (value.type == ZX_NULL || value.type == ZX_VOID || zx_is_symbol(value)) {
      property_error(r, "cannot convert value to BigInt");
    }
    return big_convert(r, value);
  }
  if (id == ZX_BUILTIN_BIGINT_AS_INT_N || id == ZX_BUILTIN_BIGINT_AS_UINT_N) {
    double width = n ? trunc(property_number(r, args[0])) : 0;
    if (width < 0 || width > 9007199254740991.0) {
      numeric_range_error(r, "invalid BigInt width");
    }
    ZxValue value = property_bigint(r, n > 1 ? args[1] : zx_void());
    return big_truncate(r, zx_number(width), value, id == ZX_BUILTIN_BIGINT_AS_INT_N);
  }
  if (id == ZX_BUILTIN_NUMBER) {
    ZxValue value = n ? ordinary_primitive(r, args[0], 0) : zx_number(0);
    const BigInt *integer = big_data(value);
    if (integer) {
      return zx_number(big_number(integer));
    }
    return zx_number(property_number(r, value));
  }
  if (id >= ZX_BUILTIN_IS_FINITE && id <= ZX_BUILTIN_IS_SAFE_INTEGER) {
    if (!n || args[0].type != ZX_NUMBER) {
      return zx_boolean(0);
    }
    double value = args[0].number;
    if (id == ZX_BUILTIN_IS_NAN) {
      return zx_boolean(isnan(value));
    }
    if (id == ZX_BUILTIN_IS_FINITE) {
      return zx_boolean(isfinite(value));
    }
    return zx_boolean(
        isfinite(value) && trunc(value) == value &&
        (id == ZX_BUILTIN_IS_INTEGER || fabs(value) <= 9007199254740991.0));
  }
  if (id == ZX_BUILTIN_PARSE_INT || id == ZX_BUILTIN_PARSE_FLOAT) {
    if (!n) {
      return zx_number(NAN);
    }
    ZxValue text = zx_text(r, args[0]);
    ZxRoots roots = {r->roots, &text, 1};
    r->roots = &roots;
    uint32_t radix =
        id == ZX_BUILTIN_PARSE_INT && n > 1 ? uint32(property_number(r, args[1])) : 0;
    r->roots = roots.parent;
    return zx_parse_number(text, id == ZX_BUILTIN_PARSE_INT, radix);
  }
  if (id == ZX_BUILTIN_RANDOM) {
    uint64_t bits;
    if (!r->random_bytes ||
        !r->random_bytes(r->host, (unsigned char *)&bits, sizeof bits)) {
      zx_error("random source is unavailable");
    }
    return zx_number((double)(bits >> 11) * 0x1p-53);
  }
  if (id == 3) {
    if (n) {
      zx_error("today takes no arguments");
    }
    return zx_number(floor((r->now ? r->now(r->host) : (double)time(NULL)) / 86400));
  }
  if (id == 4) {
    if (n != 3) {
      zx_error("invalid JSX call");
    }
    ZxValue keys[3] = {zx_utf8(r, "tag"), zx_utf8(r, "props"), zx_utf8(r, "children")};
    return zx_object(r, keys, args, 3);
  }
  if ((id >= 5 && id <= 11) || id == ZX_BUILTIN_SIN || id == ZX_BUILTIN_COS ||
      (id >= ZX_BUILTIN_TAN && id <= ZX_BUILTIN_HYPOT) ||
      (id >= ZX_BUILTIN_ACOSH && id <= ZX_BUILTIN_IMUL)) {
    return zx_math(r, id, args, n);
  }
  if (id == 12 || id == 13) {
    if (n != 3 || args[0].type != ZX_STRING || args[1].type != ZX_STRING ||
        (args[2].type != ZX_STRING && args[2].type != ZX_NUMBER)) {
      zx_error("data access requires a namespace, key and scalar value");
    }
    if (args[2].type == ZX_NUMBER &&
        (!isfinite(args[2].number) || args[2].number < INT_MIN ||
         args[2].number > INT_MAX || trunc(args[2].number) != args[2].number)) {
      zx_error("stored number must be a signed 32-bit integer");
    }
    if ((id == 12 && !r->read_data) || (id == 13 && !r->write_data)) {
      zx_error("data host is unavailable");
    }
    char *ns = zx_to_utf8(r, args[0]), *key = zx_to_utf8(r, args[1]);
    ZxValue result = zx_void();
    if (id == 12) {
      result = r->read_data(r, ns, key, args[2]);
      if (result.type != args[2].type) {
        zx_error("data host returned the wrong type");
      }
      if (result.type == ZX_NUMBER &&
          (!isfinite(result.number) || result.number < INT_MIN ||
           result.number > INT_MAX || trunc(result.number) != result.number)) {
        zx_error("stored number must be a signed 32-bit integer");
      }
    } else {
      r->write_data(r, ns, key, args[2]);
    }
    free(ns);
    free(key);
    return result;
  }
  if (id == 14) {
    if (n != 1 || args[0].type != ZX_STRING) {
      zx_error("invalid stylesheet");
    }
    if (r->styles.type == ZX_VOID) {
      r->styles = zx_array(r, NULL, 0);
    }
    zx_set(r, r->styles, zx_number((double)r->styles.heap->length), args[0]);
    return zx_void();
  }
  if (id == 15) {
    ZxValue input = zx_text(r, n ? args[0] : zx_void());
    return n > 1 && args[1].type == ZX_FUNCTION
               ? zx_json_parse_reviver(r, input, args[1])
               : zx_json_parse(r, input, 0);
  }
  if (id == 17) {
    if (n != 1) {
      zx_error("JSON parsing requires one argument");
    }
    return zx_json_parse(r, args[0], 1);
  }
  if (id == 16) {
    return json_stringify_options(r, n ? args[0] : zx_void(),
                                  n > 1 ? args[1] : zx_void(),
                                  n > 2 ? args[2] : zx_void());
  }
  if (id == 18) {
    if (r->now) {
      return zx_number(floor(r->now(r->host) * 1000));
    }
    struct timespec time;
#ifdef ZX_PORTABLE
    if (timespec_get(&time, TIME_UTC) != TIME_UTC) {
#else
    if (clock_gettime(CLOCK_REALTIME, &time)) {
#endif
      zx_error("cannot read the clock");
    }
    return zx_number((double)time.tv_sec * 1000 + time.tv_nsec / 1000000);
  }

  if (id == 19) {
    if (n != 1) {
      zx_error("typeof requires one value");
    }
    if (big_data(args[0])) {
      return zx_utf8(r, "bigint");
    }
    if (zx_is_symbol(args[0])) {
      return zx_utf8(r, "symbol");
    }
    if (args[0].type == ZX_USERDATA || args[0].type == ZX_TABLE ||
        args[0].type == ZX_PROMISE) {
      return zx_utf8(r, "object");
    }
    static const char *names[] = {"undefined", "number", "boolean",  "string",
                                  "object",    "object", "function", "object"};
    if (args[0].type > ZX_NULL) {
      zx_error("invalid typeof value");
    }
    return zx_utf8(r, names[args[0].type]);
  }
  if (id == 20) {
    ZxValue item = n ? args[0] : zx_void();
    return zx_boolean(is_array_object(r, item));
  }
  if (id == 21) {
    if (n != 1) {
      zx_error("Object.keys requires one argument");
    }
    if (is_proxy(args[0])) {
      return proxy_own_keys(r, args[0], 0, 0);
    }
    return args[0].type == ZX_OBJECT ? zx_object_keys(r, args[0])
                                     : object_builtin(r, id, args, n);
  }
  if (id == 22 || id == ZX_BUILTIN_FROM_CODE_POINT) {
    if (n > SIZE_MAX / 2) {
      zx_error("string size overflow");
    }
    ZxValue result = allocate_heap(r, ZX_STRING, id == 22 ? n : 2 * n, true);
    ZxRoots roots = {r->roots, &result, 1};
    r->roots = &roots;
    uint16_t *out = result.heap->text;
    for (size_t i = 0; i < n; i++) {
      double code = property_number(r, args[i]);
      if (id == ZX_BUILTIN_FROM_CODE_POINT &&
          !(code >= 0 && code <= 0x10ffff && trunc(code) == code)) {
        ZxValue message = zx_utf8(r, "invalid Unicode code point");
        zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
      }
      if (id == 22) {
        double wrapped = isfinite(code) ? fmod(trunc(code), 65536) : 0;
        *out++ = (uint16_t)(wrapped < 0 ? wrapped + 65536 : wrapped);
      } else if (code <= 0xffff) {
        *out++ = (uint16_t)code;
      } else {
        uint32_t offset = (uint32_t)code - 0x10000;
        *out++ = 0xd800 + (offset >> 10);
        *out++ = 0xdc00 + (offset & 0x3ff);
      }
    }
    result.heap->length = (size_t)(out - result.heap->text);
    *out = 0;
    r->roots = roots.parent;
    return result;
  }
  if (id == 25) {
    if (n != 1 || args[0].type != ZX_NUMBER) {
      zx_error("localTime requires a valid epoch timestamp in seconds");
    }
    struct tm local;
    zx_local_time(args[0].number, &local);
    const char *names[] = {"year",   "month",  "day",   "hour",
                           "minute", "second", "offset"};
    ZxValue keys[7],
        values[7] = {zx_number(local.tm_year + 1900),
                     zx_number(local.tm_mon + 1),
                     zx_number(local.tm_mday),
                     zx_number(local.tm_hour),
                     zx_number(local.tm_min),
                     zx_number(local.tm_sec),
                     zx_number(-(double)local_offset(args[0].number, &local) / 60)};
    for (int i = 0; i < 7; i++) {
      keys[i] = zx_utf8(r, names[i]);
    }
    return zx_object(r, keys, values, 7);
  }
  if (id == 26) {
    if (n) {
      zx_error("randomId takes no arguments");
    }
    unsigned char bytes[16];
    if (!r->random_bytes || !r->random_bytes(r->host, bytes, sizeof bytes)) {
      zx_error("random source is unavailable");
    }
    const char *digits = "0123456789abcdef";
    char result[33];
    for (int i = 0; i < 16; i++) {
      result[i * 2] = digits[bytes[i] >> 4];
      result[i * 2 + 1] = digits[bytes[i] & 15];
    }
    result[32] = 0;
    return zx_utf8(r, result);
  }
  if (id == 27) {
    if (n) {
      zx_error("viewport takes no arguments");
    }
    if (!r->viewport) {
      zx_error("viewport host is unavailable");
    }
    return r->viewport(r);
  }
  if (id == 28) {
    if (n != 1 || args[0].type != ZX_STRING) {
      zx_error("bounds requires an element ID");
    }
    if (!r->bounds) {
      zx_error("bounds host is unavailable");
    }
    char *id = zx_to_utf8(r, args[0]);
    ZxValue box = r->bounds(r, id);
    free(id);
    return box;
  }
  if (id == ZX_BUILTIN_DROPPED) {
    if (n) {
      zx_error("droppedFiles takes no arguments");
    }
    return r->dropped ? r->dropped(r) : zx_array(r, NULL, 0);
  }
  if (id == ZX_BUILTIN_REQUEST_CLOSE || id == ZX_BUILTIN_CLOSE) {
    if (n) {
      zx_error("window close takes no arguments");
    }
    return zx_boolean(r->window_close && r->window_close(r, id == ZX_BUILTIN_CLOSE));
  }
  if (id == ZX_BUILTIN_MONITOR_BOUNDS) {
    if (n) {
      zx_error("monitorBounds takes no arguments");
    }
    return r->monitor_bounds ? r->monitor_bounds(r) : zx_void();
  }
  if (id == ZX_BUILTIN_WINDOW_BOUNDS) {
    if (n != 4) {
      zx_error("setWindowBounds requires x, y, width and height");
    }
    for (size_t i = 0; i < n; i++) {
      if (args[i].type != ZX_NUMBER || !isfinite(args[i].number) ||
          args[i].number != trunc(args[i].number) || args[i].number < -32768 ||
          args[i].number > (i < 2 ? 32767 : 65535) || (i >= 2 && args[i].number <= 0)) {
        zx_error("setWindowBounds requires valid integer desktop bounds");
      }
    }
    return zx_boolean(r->window_bounds &&
                      r->window_bounds(r, (int)args[0].number, (int)args[1].number,
                                       (int)args[2].number, (int)args[3].number));
  }
  if (id == ZX_BUILTIN_FOCUS) {
    if (n < 1 || n > 2 || args[0].type != ZX_STRING ||
        (n == 2 && args[1].type != ZX_NUMBER)) {
      zx_error("focus requires an element ID and optional caret");
    }
    if (!r->focus) {
      zx_error("focus host is unavailable");
    }
    char *id = zx_to_utf8(r, args[0]);
    r->focus(r, id, n == 2 ? (int)args[1].number : 0, n == 2);
    free(id);
    return zx_void();
  }
  if (id == ZX_BUILTIN_UI_CAPABILITIES) {
    if (n) {
      zx_error("uiCapabilities takes no arguments");
    }
    ZxValue keys[] = {zx_utf8(r, "bounds"), zx_utf8(r, "viewport"),
                      zx_utf8(r, "focus")};
    ZxValue values[] = {zx_boolean(r->bounds != NULL), zx_boolean(r->viewport != NULL),
                        zx_boolean(r->focus != NULL)};
    return zx_object(r, keys, values, 3);
  }
  if (id == ZX_BUILTIN_DOCUMENT) {
    /* A DOM host replaces this binding when attached. Host-free programs
     * must be able to test for a document before touching document APIs. */
    return zx_void();
  }
  if (id == ZX_BUILTIN_QUERY_SELECTOR || id == ZX_BUILTIN_ELEMENT_BY_ID ||
      id == ZX_BUILTIN_DOM_PARSER || id == ZX_BUILTIN_PARSE_HTML_UNSAFE) {
    zx_error("document access requires a DOM host");
  }
  if (id == ZX_BUILTIN_HOST_LOCALE) {
    if (n) {
      zx_error("hostLocale takes no arguments");
    }
    const char *locale = r->locale;
    if (!locale) {
      static const char *const names[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
      for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        const char *value = getenv(names[i]);
        if (value && *value) {
          locale = value;
          break;
        }
      }
    }
    return zx_utf8(r, locale ? locale : "");
  }
  zx_error("unknown host function %d", id);
}

static ZxStackChunk *stack_chunk(size_t count) {
  size_t capacity = count > 128 ? count : 128;
  if (capacity > (SIZE_MAX - sizeof(ZxStackChunk)) / sizeof(ZxValue)) {
    zx_error("out of memory");
  }
  ZxStackChunk *chunk = allocate(sizeof(ZxStackChunk) + capacity * sizeof(ZxValue));
  chunk->capacity = capacity;
  return chunk;
}

static ZxValue *stack_take(ZxRuntime *r, size_t count) {
  ZxStackChunk *chunk = r->stack;
  if (chunk->capacity - chunk->used < count) {
    if (!chunk->next || chunk->next->capacity < count) {
      size_t growth = chunk->capacity < 2048 ? chunk->capacity * 2 : 4096;
      ZxStackChunk *fresh = stack_chunk(count > growth ? count : growth);
      /* Later chunks are inactive. Replace an undersized spare so a series
         of gradually larger calls does not retain every earlier buffer. */
      if (chunk->next) {
        fresh->next = chunk->next->next;
        free(chunk->next);
      }
      chunk->next = fresh;
    }
    chunk = chunk->next;
    chunk->used = 0;
    r->stack = chunk;
  }
  ZxValue *values = &chunk->values[chunk->used];
  chunk->used += count;
  memset(values, 0, count * sizeof *values);
  return values;
}

void zx_stack_dispose(ZxStackChunk *chunk) {
  while (chunk) {
    ZxStackChunk *next = chunk->next;
    free(chunk);
    chunk = next;
  }
}

static void ensure_stack(ZxRuntime *r, size_t count) {
  if (!r->stack) {
    if (!r->stack_base) {
      r->stack_base = stack_chunk(count);
    }
    r->stack = r->stack_base;
    r->stack->used = 0;
  }
}

ZxValue *zx_stack_values(ZxRuntime *r, size_t count) {
  ensure_stack(r, count);
  return stack_take(r, count);
}

ZxFrame zx_frame(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t n) {
  ZxFunction *f = &r->program.functions[closure.heap->function];
  if (f->body) {
    /* Resident image: this function's body decodes on first call. */
    zx_lazy_function(r, closure.heap->function);
  }
  return zx_native_frame(r, closure, args, n, f->registers);
}

ZxFrame zx_native_frame(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t n,
                        uint32_t registers) {
  ZxFunction *f = &r->program.functions[closure.heap->function];
  if (n < f->arity) {
    zx_error("function argument count mismatch");
  }
  if (++r->depth > 512) {
    zx_error("stack overflow (function call depth exceeded)");
  }
  ensure_stack(r, (size_t)registers + f->locals);
  zx_raise_runtime(r);
  ZxFrame frame = {.parent = r->frame,
                   .closure = closure,
                   .nregisters = registers,
                   .nlocals = f->locals,
                   .stack = r->stack,
                   .stack_used = r->stack->used};
  frame.registers = stack_take(r, (size_t)registers + f->locals);
  frame.locals = frame.registers + registers;
  if (f->arity) {
    memcpy(frame.locals, args, f->arity * sizeof *args);
  }
  for (size_t i = 0; i < f->arity; i++) {
    if (f->parameters[i] != 255 && args[i].type != f->parameters[i] &&
        !(f->parameters[i] == ZX_OBJECT && args[i].type == ZX_USERDATA)) {
      zx_error("function argument type mismatch");
    }
  }
  zx_debug_enter(r, &frame, f);
  return frame;
}

ZxValue zx_return(ZxRuntime *r, ZxFrame *f, ZxValue v) {
  zx_leave_frame(r, f);
  return v;
}

ZxValue *zx_register(ZxFrame *f, uint32_t i) {
  return zx_frame_register(f, i);
}

void zx_clear_registers(ZxFrame *frame, uint32_t first, uint32_t count) {
  if (first > frame->nregisters || count > frame->nregisters - first) {
    zx_error("bad register");
  }
  memset(frame->registers + first, 0, count * sizeof(ZxValue));
}

ZxValue zx_local_cell(ZxRuntime *r, ZxFrame *frame, uint32_t index) {
  ZxValue *slot = zx_frame_local_slot(frame, index);
  if (slot->type != ZX_BOXED_LOCAL) {
    *slot = zx_cell(r, *slot);
    slot->type = ZX_BOXED_LOCAL;
  }
  return (ZxValue){ZX_CELL, .heap = slot->heap};
}

ZxValue zx_capture_cell(ZxValue closure, uint32_t index) {
  if (index >= closure.heap->length) {
    zx_error("bad capture");
  }
  return closure.heap->items[index];
}

void zx_local_new(ZxRuntime *r, ZxFrame *frame, uint32_t index, ZxValue value) {
  (void)r;
  *zx_frame_local_slot(frame, index) = value;
}

ZxValue *zx_local(ZxFrame *f, uint32_t i) {
  return zx_frame_local(f, i);
}

ZxValue *zx_capture(ZxFrame *f, uint32_t i) {
  return zx_frame_capture(f, i);
}

ZxValue *zx_global(ZxRuntime *r, uint32_t m, uint32_t i) {
  return zx_module_slot(r, m, i);
}

/* A direct target has no environment. Keep one private closure per target so
   recursive calls and callbacks see a normal, permanently rooted frame owner.
   Runtime-created functions cannot introduce direct edges into the image. */
ZxValue zx_direct_closure(ZxRuntime *r, uint32_t id) {
  if (!r->direct_functions.heap) {
    r->direct_functions = heap(r, ZX_ARRAY, r->program.function_count);
  }
  if (id >= r->direct_functions.heap->length) {
    zx_error("invalid direct call");
  }
  ZxValue *fn = &r->direct_functions.heap->items[id];
  if (!fn->heap) {
    *fn = zx_closure(r, id, NULL, 0);
  }
  return *fn;
}

ZxValue zx_call_direct(ZxRuntime *r, uint32_t id, const ZxValue *args, size_t n) {
  zx_heap_safepoint(r);
  /* A direct call returns everything the callee returned: linear wrappers
     pass Lua result packs through, and typed call edges only see scalars. */
  return zx_call_values(r, zx_direct_closure(r, id), args, n);
}

ZxValue zx_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue result = zx_call_values(r, fn, args, n);
  if (result.type == ZX_ARRAY && result.heap->builtin == ZX_HEAP_PACK) {
    result = result.heap->length ? result.heap->items[0] : zx_void();
  }
  /* Byte strings are values, including when returned to a non-Lua caller.
     Decoding here destroys arbitrary binary data before the next consumer
     can inspect it. Text decoding belongs at an explicit text boundary. */
  return result;
}

static ZxValue run_closure(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n,
                           ZxFunction *f) {
  if (f->body) {
    /* Resident image: this function's body decodes on first call. */
    zx_lazy_function(r, fn.heap->function);
    if (!f->body) {
      attach_closure_cache(r, fn);
    }
  }
  if (f->native) {
    return f->native(r, fn, args, n);
  }
  if (f->result != ZX_RESULT_PACK && ((ZxClosureHeap *)fn.heap)->scalar_cache) {
    ZxValue result;
    if (zx_run_pack(r, fn, args, n, ((ZxClosureHeap *)fn.heap)->scalar_cache,
                    &result)) {
#ifdef ZIRAN_POSIX_RUNNER
      ZxModuleTrace *trace = zx_module_trace(r);
      if (trace && trace->active && !trace->dropped) {
        trace->spans[trace->active].tier = "packed";
      }
#endif
      return result;
    }
  }
#ifndef ZIRAN_NATIVE
  return zx_interpret(r, fn, args, n);
#else
  /* Installed applications load as portable images. A parent compiled ahead
     of time still interprets such a child; its own functions stay compiled. */
  if (r->interpreted) {
    return zx_interpret(r, fn, args, n);
  }
  zx_error("missing compiled function");
#endif
}

static ZxValue call_closure(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  uint32_t index = fn.heap->function;
  ZxFunction *f = &r->program.functions[index];
#ifdef ZIRAN_POSIX_RUNNER
  if (zx_execution_profile) {
    zx_count_entry(r, index, f->native != NULL);
    ZxModuleSpan *span = zx_module_enter(r, index, f->native ? "aot" : "interpreted");
    ZxValue result = run_closure(r, fn, args, n, f);
    zx_module_leave(span);
    return result;
  }
#endif
  return run_closure(r, fn, args, n, f);
}

/* Calls a closure body directly, bypassing the promise gate in
   zx_call_values; async task bodies start here. */
ZxValue zx_closure_body_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return call_closure(r, fn, args, n);
}

ZxValue zx_call_values(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  if (fn.type != ZX_FUNCTION) {
    property_error(r, "value is not callable");
  }
  /* Intrinsics have a dense ID range. Service handles follow that range,
     while closures and native functions have negative IDs. */
  if ((unsigned)fn.heap->builtin < ZX_BUILTIN_COUNT) {
    return builtin_call(r, fn.heap->builtin, args, n);
  }
#ifndef ZX_NO_ASYNC
  /* A direct async call runs until its first await before returning. */
  if (fn.heap->builtin == ZX_HEAP_CLOSURE &&
      r->program.functions[fn.heap->function].result == ZX_RESULT_ASYNC) {
    return zx_async_start(r, fn, args, n);
  }
#else
  /* Web builds admit no async functions, so this byte never appears; fail
     loudly if it ever does instead of calling the closure without a task. */
  if (fn.heap->builtin == ZX_HEAP_CLOSURE &&
      r->program.functions[fn.heap->function].result == ZX_RESULT_ASYNC) {
    zx_error("async functions are not available in this build");
  }
#endif
  if (fn.heap->builtin == ZX_VALUE_SERVICE) {
    if (n != 1) {
      zx_error("value service requires one request");
    }
    return r->call_value_service ? r->call_value_service(r, fn.heap->items[0], args[0])
                                 : zx_void();
  }
  if (fn.heap->builtin == ZX_BUILTIN_COUNT) {
    if (n != 1 || args[0].type != ZX_STRING) {
      zx_error("service requires one string request");
    }
    ZxValue result =
        r->call_service ? r->call_service(r, fn.heap->items[0], args[0]) : zx_void();
#ifndef ZX_PORTABLE
    if (result.type == ZX_VOID && !r->explicit_services) {
      result = zx_apps_service(r, fn.heap->items[0], args[0]);
    }
#endif
    if (result.type != ZX_STRING && result.type != ZX_VOID) {
      zx_error("service returned a non-string response");
    }
    return result;
  }
  if (fn.heap->builtin == ZX_HEAP_NATIVE) {
    return zx_native_call(r, fn, args, n);
  }
  return zx_call_sync_closure(r, fn, args, n);
}

/* Callers have already established a synchronous closure. */
ZxValue zx_call_sync_closure(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  /* A Lua `return f(...)` returns a tail-call request. A request that a
     Lua closure returned has already left its frame, so following it here
     keeps the C stack flat however long the chain is: every link reuses
     the same frame slot. A request that a bridge closure built still
     belongs to the Lua frame whose call is running — that frame returns
     the request itself, and the level above follows it. */
  ZxValue request = call_closure(r, fn, args, n);
  if (request.type != ZX_ARRAY || request.heap->builtin != ZX_HEAP_TAIL) {
    return request;
  }
  if (fn.heap->builtin != ZX_HEAP_CLOSURE ||
      r->program.functions[fn.heap->function].result != ZX_RESULT_PACK) {
    return request;
  }
  ZxRoots roots = {r->roots, &request, 1};
  r->roots = &roots;
  do {
    fn = request.heap->items[0];
    args = request.heap->items + 1;
    n = request.heap->length - 1;
    if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_CLOSURE ||
        r->program.functions[fn.heap->function].result != ZX_RESULT_PACK) {
      request = zx_lua_call(r, ZX_LUA_KEEP, fn, args, n);
      break;
    }
    request = call_closure(r, fn, args, n);
  } while (request.type == ZX_ARRAY && request.heap->builtin == ZX_HEAP_TAIL);
  r->roots = roots.parent;
  return request;
}

static long integer(ZxRuntime *r, ZxValue v) {
  v = zx_number(property_number(r, v));
  if (isnan(v.number)) {
    return 0;
  }
  if (v.number >= (double)LONG_MAX) {
    return LONG_MAX;
  }
  if (v.number <= (double)LONG_MIN) {
    return LONG_MIN;
  }
  return (long)v.number;
}

#include "string_methods.h"
#include "uri.h"

/* Each join converts each member once. Circular references contribute an
 * empty field, while nested arrays use their own comma separator. */
typedef struct JoinPath {
  const ZxHeap *array;
  const struct JoinPath *parent;
} JoinPath;

static size_t array_like_length(ZxRuntime *, ZxValue);
static ZxValue array_like_item(ZxRuntime *, ZxValue, size_t);

static int array_intrinsic(ZxRuntime *r, ZxValue method, ZxValue name) {
  return native_function_is(r, method, bound_sequence_call) &&
         method.heap->items[2].number == ZX_ARRAY && equal(method.heap->items[1], name);
}

static ZxValue join_elements(ZxRuntime *r, ZxValue array, ZxValue separator,
                             const ZxValue *locale_args, const JoinPath *parent) {
  unsigned depth = 0;
  for (const JoinPath *p = parent; p; p = p->parent) {
    if (p->array == array.heap) {
      return zx_utf8(r, "");
    }
    if (++depth > 256) {
      numeric_range_error(r, "array nesting too deep to join");
    }
  }
  JoinPath path = {array.heap, parent};
  size_t count = array_like_length(r, array);
  if (separator.type == ZX_VOID) {
    separator = zx_utf8(r, ",");
  } else {
    separator = zx_text(r, separator);
  }
  if (!count) {
    return zx_utf8(r, "");
  }
  size_t width = separator.heap->length;
  if (width && (count - 1) > SIZE_MAX / width) {
    numeric_range_error(r, "joined array is too long");
  }
  size_t length = (count - 1) * width;
  ZxValue fields = heap(r, ZX_ARRAY, count);
  ZxValue live[] = {array,     separator,
                    fields,    zx_void(),
                    zx_void(), locale_args ? zx_utf8(r, "toLocaleString") : zx_void()};
  ZxRoots roots = {r->roots, live, 6};
  r->roots = &roots;
  for (size_t i = 0; i < count; i++) {
    ZxValue value = live[3] = array_like_item(r, array, i);
    if (value.type == ZX_NULL || value.type == ZX_VOID) {
      continue;
    }
    ZxValue text;
    if (locale_args) {
      /* Invoke each element's current method and finish ToString before
       * reading the next index. Recurse only for the actual array intrinsic. */
      ZxValue method = live[4] = zx_get(r, value, live[5]);
      if (method.type != ZX_FUNCTION) {
        property_error(r, "toLocaleString must be callable");
      }
      if (value.type == ZX_ARRAY && array_intrinsic(r, method, live[5])) {
        text = join_elements(r, value, separator, locale_args, &path);
      } else {
        live[4] = invoke_with_receiver(r, method, value, locale_args, 2);
        text = zx_text(r, ordinary_primitive(r, live[4], 1));
      }
    } else {
      text = value.type == ZX_ARRAY ? join_elements(r, value, zx_void(), NULL, &path)
                                    : zx_text(r, value);
    }
    if (text.heap->length > SIZE_MAX - length) {
      numeric_range_error(r, "joined array is too long");
    }
    fields.heap->items[i] = text;
    length += text.heap->length;
  }
  ZxValue result = allocate_heap(r, ZX_STRING, length, true);
  uint16_t *cursor = result.heap->text;
  for (size_t i = 0; i < count; i++) {
    if (i && width) {
      memcpy(cursor, separator.heap->text, width * sizeof *cursor);
      cursor += width;
    }
    ZxHeap *field = fields.heap->items[i].heap;
    if (field) {
      memcpy(cursor, field->text, field->length * sizeof *cursor);
      cursor += field->length;
    }
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue array_join(ZxRuntime *r, ZxValue array, ZxValue separator,
                          const ZxValue *locale_args) {
  return join_elements(r, array, separator, locale_args, NULL);
}

static ZxValue array_locale_string(ZxRuntime *r, ZxValue array, const ZxValue *args,
                                   size_t n) {
  ZxValue locale_args[] = {n ? args[0] : zx_void(), n > 1 ? args[1] : zx_void()};
  return array_join(r, array, zx_void(), locale_args);
}

/* String.raw also accepts ordinary calls with an array-like raw property.
 * Coerce in evaluation order, interleaving only available substitutions. */
static ZxValue string_raw(ZxRuntime *r, const ZxValue *args, size_t n) {
  if (!n || args[0].type == ZX_VOID || args[0].type == ZX_NULL) {
    property_error(r, "String.raw requires a template object");
  }
  ZxValue live[] = {zx_get(r, args[0], zx_utf8(r, "raw")), zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (live[0].type == ZX_VOID || live[0].type == ZX_NULL) {
    property_error(r, "missing raw template strings");
  }
  ZxValue length = zx_get(r, live[0], zx_utf8(r, "length"));
  double count = floor(property_number(r, length));
  if (count > UINT32_MAX) {
    numeric_range_error(r, "template is too long");
  }
  for (size_t i = 0; i < count; i++) {
    if (i && i < n) {
      ZxValue sub = args[i];
      if (sub.type == ZX_VOID || sub.type == ZX_NULL) {
        sub = zx_text(r, sub);
      }
      zx_set(r, live[1], zx_number(live[1].heap->length), sub);
    }
    ZxValue part = zx_get(r, live[0], zx_number(i));
    zx_set(r, live[1], zx_number(live[1].heap->length), zx_text(r, part));
  }
  ZxValue result = array_join(r, live[1], zx_utf8(r, ""), NULL);
  r->roots = roots.parent;
  return result;
}

ZxValue zx_call_receiver(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                         const ZxValue *args, size_t n) {
  return invoke_with_receiver(r, fn, receiver, args, n);
}

#include "array_methods.h"
#include "collections.h"
#include "iterators.h"
#include "mapping.h"
#ifndef ZX_NO_ASYNC
#include "promise_methods.h"
#endif
#include "math_namespace.h"
#include "object_ops.h"
#include "json_methods.h"
#include "reflection.h"
#include "realm.h"
#include "shadow_realm.h"
#include "module_import.h"
#include "temporal.h"
#include "intl.h"
#include "regexp.h"
#include "locale_number.h"

static ZxValue big_locale(ZxRuntime *r, ZxValue value, const ZxValue *args, size_t n) {
  DecimalFormat format = decimal_format(r, args, n);
  return localized_bigint(r, value, &format);
}

ZxValue zx_method(ZxRuntime *r, ZxValue v, ZxValue name, const ZxValue *args,
                  size_t n) {
  if (v.type == ZX_STRING && sequence_method_name(ZX_STRING, name)) {
    ZxValue prototype = known_prototype(r, "String");
    if (prototype.type != ZX_VOID) {
      ZxValue method = read_record_as(r, prototype, name, v);
      if (!string_intrinsic(r, method, name)) {
        return invoke_with_receiver(r, method, v, args, n);
      }
    }
  }
  return zx_method_intrinsic(r, v, name, args, n);
}

/* Borrowed intrinsic functions bypass a later replacement of their name. */
static ZxValue zx_method_intrinsic(ZxRuntime *r, ZxValue v, ZxValue name,
                                   const ZxValue *args, size_t n) {
  if (v.type == ZX_STRING &&
      (named(name, "normalize") || named(name, "localeCompare"))) {
    return intl_string(r, v, name, args, n);
  }
  if (v.type == ZX_STRING &&
      (named(name, "match") || named(name, "matchAll") || named(name, "search"))) {
    return regexp_string(r, v, name, args, n);
  }
  if (v.type == ZX_NUMBER) {
    if (named(name, "toLocaleString")) {
      DecimalFormat format = decimal_format(r, args, n);
      return decimal_number(r, v.number, &format);
    }
    if (named(name, "valueOf")) {
      return v;
    }
    int fixed = named(name, "toFixed"), exponential = named(name, "toExponential");
    if (fixed || exponential || named(name, "toPrecision") || named(name, "toString")) {
      int omitted = !n || args[0].type == ZX_VOID;
      double digits = omitted ? 0 : property_number(r, args[0]);
      if (named(name, "toString")) {
        return zx_radix_string(r, v.number, omitted ? 10 : digits);
      }
      if (omitted && !fixed && !exponential) {
        return zx_text(r, v);
      }
      return zx_number_string(r, v.number, digits, fixed,
                              exponential ? (omitted ? -1 : 1) : 0);
    }
  }
  if (as_view(v)) {
    ZxValue member;
    if (view_member(r, v, name, &member)) {
      return invoke_with_receiver(r, member, v, args, n);
    }
    return view_intrinsic(r, v, name, args, n);
  }
  if (v.type == ZX_ARRAY) {
    if (v.heap->data || v.heap->array_prototype || r->prototypes.type == ZX_OBJECT ||
        object_method_name(name)) {
      ZxValue method = zx_get(r, v, name);
      if (!array_intrinsic(r, method, name)) {
        return invoke_with_receiver(r, method, v, args, n);
      }
    }
    return array_method(r, v, name, args, n);
  }
  if (named(name, "toString") && !n) {
    return zx_text(r, v);
  }
  if (object_method_name(name) && !sequence_method_name(v.type, name)) {
    ZxValue method = zx_get(r, v, name);
    if (method.type != ZX_FUNCTION) {
      property_error(r, "object method must be callable");
    }
    return invoke_with_receiver(r, method, v, args, n);
  }
  if (v.type == ZX_STRING) {
    if (named(name, "charAt") && n <= 1) {
      long i = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0;
      return i >= 0 && (size_t)i < v.heap->length ? string_span(r, v.heap->text + i, 1)
                                                  : zx_utf8(r, "");
    }
    if (named(name, "charCodeAt") && n <= 1) {
      long i = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0;
      return zx_number(i >= 0 && (size_t)i < v.heap->length ? v.heap->text[i] : NAN);
    }
    if (named(name, "slice") && n <= 2) {
      long len = (long)v.heap->length,
           a = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0,
           b = n == 2 && args[1].type != ZX_VOID ? integer(r, args[1]) : len;
      if (a < 0) {
        a = len + a;
      }
      if (b < 0) {
        b = len + b;
      }
      if (a < 0) {
        a = 0;
      }
      if (a > len) {
        a = len;
      }
      if (b < a) {
        b = a;
      }
      if (b > len) {
        b = len;
      }
      return string_span(r, v.heap->text + a, (size_t)(b - a));
    }
    if (named(name, "indexOf") || named(name, "includes")) {
      if (named(name, "includes") && n && string_regexp(r, args[0])) {
        property_error(r, "regular expression is not a string search value");
      }
      ZxValue search = zx_text(r, n ? args[0] : zx_void());
      ZxRoots search_roots = {r->roots, &search, 1};
      r->roots = &search_roots;
      long from = n > 1 && args[1].type != ZX_VOID ? integer(r, args[1]) : 0;
      if (from < 0) {
        from = 0;
      }
      if ((size_t)from > v.heap->length) {
        from = (long)v.heap->length;
      }
      size_t found = string_find_units(v.heap, search.heap, (size_t)from);
      r->roots = search_roots.parent;
      if (named(name, "includes")) {
        return zx_boolean(found != SIZE_MAX);
      }
      return zx_number(found == SIZE_MAX ? -1 : (double)found);
    }
    ZxValue result;
    if (zx_string_method(r, v, name, args, n, &result)) {
      return result;
    }
  }
  if (v.type == ZX_OBJECT || v.type == ZX_NUMBER || v.type == ZX_BOOLEAN ||
      v.type == ZX_STRING || v.type == ZX_USERDATA || v.type == ZX_PROMISE ||
      v.type == ZX_FUNCTION) {
    ZxValue method = zx_get(r, v, name);
    if (method.type == ZX_FUNCTION && !sequence_method_name(v.type, name)) {
      return invoke_with_receiver(r, method, v, args, n);
    }
  }
  property_error(r, "unsupported method");
}

/* The trace callback ABI passes only a value. Each collection saves the
   caller's worklist so a host can trace an independent runtime on this thread.
   The last link points to itself, leaving NULL exclusively for white objects. */
static _Thread_local ZxHeap *pending;

static void mark(ZxValue value) {
  if (!zx_is_reference(value)) {
    return;
  }
  ZxHeap *heap = value.heap;
  if (!heap || heap->mark) {
    return;
  }
  heap->mark = pending ? pending : heap;
  if (heap->type != ZX_STRING) {
    pending = heap;
  }
}

static void mark_values(const ZxValue *values, size_t count) {
  for (size_t i = 0; i < count; i++) {
    mark(values[i]);
  }
}

static void trace_pending(ZxRuntime *r, ZxValue *cleanup) {
  ZxHeap *weak = NULL;
  Collection *weak_collections = NULL;
  do {
    while (pending) {
      ZxHeap *heap = pending;
      pending = heap->mark == heap ? NULL : heap->mark;
      if (heap->type == ZX_TABLE) {
        zx_table_mark(heap, mark, &weak);
        continue;
      }
      if (heap->type == ZX_USERDATA && heap->userdata_class->trace) {
        heap->userdata_class->trace(heap->data, mark);
        if (heap->userdata_class->trace == collection_trace) {
          Collection *c = heap->data;
          if (c->kind >= ZX_BUILTIN_WEAK_MAP) {
            c->weak_next = weak_collections;
            weak_collections = c;
          }
        }
      }
      mark_values(heap->items, heap->length);
      if (heap->type == ZX_OBJECT) {
        mark_values(heap->keys, heap->length);
        ObjectIndex *info = heap->data;
        if (info) {
          mark(info->descriptors);
          mark(info->prototype);
          mark(info->boxed);
          if (info->iterator_state) {
            mark((ZxValue){ZX_FUNCTION, .heap = info->iterator_state});
          }
        }
      } else if (heap->type == ZX_FUNCTION) {
        if (heap->builtin == ZX_HEAP_CLOSURE && heap->closure_prototype) {
          mark((ZxValue){ZX_OBJECT, .heap = heap->closure_prototype});
        }
        if (heap->data) {
          mark((ZxValue){ZX_OBJECT, .heap = heap->data});
        }
      } else if (heap->type == ZX_ARRAY) {
        if (heap->array_prototype) {
          mark((ZxValue){ZX_OBJECT, .heap = heap->array_prototype});
        }
        if (heap->data) {
          mark((ZxValue){ZX_OBJECT, .heap = heap->data});
        }
      }
    }
    collection_mark_values(weak_collections, mark);
  } while (pending);
  collection_clear_weak(r, weak_collections, cleanup);
  zx_table_clear_weak(weak);
}

static ZxValue userdata_finalizers(ZxRuntime *r, int closing) {
  ZxValue queue = zx_void();
  if (!r->lua_userdata_finalizer || r->lua_finalizing) {
    return queue;
  }
  for (ZxHeap *h = r->heap; h; h = h->next) {
    if (h->type != ZX_USERDATA || (!closing && h->mark)) {
      continue;
    }
    ZxValue userdata = {ZX_USERDATA, .heap = h};
    ZxValue method = r->lua_userdata_finalizer(r, userdata);
    if (method.type != ZX_FUNCTION) {
      continue;
    }
    if (queue.type == ZX_VOID) {
      queue = zx_array(r, NULL, 0);
    }
    zx_set(r, queue, zx_number((double)queue.heap->length), userdata);
    zx_set(r, queue, zx_number((double)queue.heap->length), method);
  }
  return queue;
}

static void run_userdata_finalizers(ZxRuntime *r, ZxValue queue) {
  if (queue.type == ZX_VOID) {
    return;
  }
  ZxRoots roots = {r->roots, &queue, 1};
  r->roots = &roots;
  r->lua_finalizing = 1;
  for (size_t i = 0; i < queue.heap->length; i += 2) {
    ZxValue ignored;
    if (!zx_protected_call(r, queue.heap->items[i + 1], queue.heap->items + i, 1,
                           &ignored)) {
      fputs("ziran: error in __gc metamethod\n", stderr);
    }
  }
  r->lua_finalizing = 0;
  r->roots = roots.parent;
}

void zx_collect(ZxRuntime *r) {
#ifdef ZIRAN_POSIX_RUNNER
  ZxHeapProfile *profile = zx_heap_profile;
  int measuring = profile && profile->runtime == r;
  uint64_t start = measuring ? zx_profile_now() : 0;
#endif
  ZxHeap *outer = pending;
  pending = NULL;
  mark_values(r->program.strings, r->program.string_count);
  for (uint32_t i = 0; i < r->program.resource_count; i++) {
    mark(r->program.resources[i].value);
  }
  for (uint32_t m = 0; m < r->program.module_count; m++) {
    mark_values(r->program.modules[m].globals, r->program.modules[m].slots);
  }
  mark(r->root);
  mark(r->retained);
  mark(r->styles);
  mark(r->prototypes);
  mark(r->active_realm);
  mark(r->symbol_registry);
  mark(r->well_known_symbols);
  mark(r->intl);
  mark(r->temporal);
  mark(r->atomics);
  mark(r->atomic_waiters);
  mark_values(r->builtins, ZX_BUILTIN_COUNT);
  zx_memory_mark(&r->memory, mark);
  zx_natives_mark(r, mark);
  mark(r->lua);
  mark(r->empty_pack);
  mark(r->direct_functions);
#ifndef ZX_NO_ASYNC
  if (r->async) {
    zx_async_mark(r, mark);
  }
#endif
  for (ZxFrame *f = r->frame; f; f = f->parent) {
    mark(f->closure);
    mark_values(f->locals, f->nlocals);
    mark_values(f->registers, f->nregisters);
  }
  for (ZxRoots *roots = r->roots; roots; roots = roots->parent) {
    mark_values(roots->values, roots->count);
  }
  ZxValue cleanup = zx_void();
  trace_pending(r, &cleanup);
  ZxValue finalizers = userdata_finalizers(r, 0);
  if (finalizers.type != ZX_VOID) {
    mark(finalizers);
    trace_pending(r, &cleanup);
  }
  if (cleanup.heap) {
    cleanup.heap->mark = cleanup.heap;
  }
  pending = outer;
  memset(r->interned_bytes, 0, sizeof r->interned_bytes);
  memset(r->short_ascii, 0, sizeof r->short_ascii);
  /* Keep the allocation budget proportional to live storage. Count each
   * backing buffer once, independently of how many views share its bytes.
   * A fixed ceiling bounds the extra space between collections. */
#ifdef ZIRAN_POSIX_RUNNER
  if (measuring) {
    zx_profile_allocations(profile, r);
  }
#endif
  const size_t limit = 16 * 1024 * 1024;
  size_t allowance = 0;
  ZxHeap **p = &r->heap;
  while (*p) {
    ZxHeap *h = *p;
    if (h->mark) {
      if (allowance < limit) {
        size_t extra = 0;
        if (h->type == ZX_ARRAY) {
          extra = h->length * sizeof(ZxValue) / 4;
        } else if (h->type == ZX_TABLE) {
          extra = zx_table_live_bytes(h) / 4;
        } else if (h->type == ZX_STRING) {
          extra = h->length * sizeof(uint16_t) / 4;
        } else if (h->type == ZX_OBJECT) {
          extra = h->length * item_width(ZX_OBJECT) / 4;
        } else if (h->type == ZX_USERDATA && h->userdata_class == &buffer_class) {
          NumericBuffer *buffer = h->data;
          if (!buffer->detached && !buffer->linear) {
            extra = buffer->size / 2;
          }
        }
        allowance += extra < limit - allowance ? extra : limit - allowance;
      }
      if (h->type == ZX_STRING && h->builtin == ZX_HEAP_BYTES &&
          intern_length(h->length)) {
        r->interned_bytes[byte_slot(NULL, h->text, h->length)] = h;
      }
      h->mark = NULL;
      p = &h->next;
    } else {
      *p = h->next;
      r->heap_count--;
      release(r, h);
    }
  }
  /* Widen the next interval to about four live-heap sizes (plus a fixed
     megabyte floor): pauses stay short because live data dominates the mark
     walk, while the fixed fraction of each interval that is garbage drops,
     cutting both pause count and total pause time. The byte math widens in
     64 bits and clamps before narrowing, so the factor cannot overflow a
     32-bit size_t, and the count term caps at a quarter of the address
     range the same way. */
  uint64_t live_bytes = (uint64_t)r->heap_count * sizeof(ZxHeap) + (uint64_t)allowance;
  uint64_t widened = 1024 * 1024 + 4 * live_bytes;
  r->next_collection_bytes = widened > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)widened;
  uint64_t widened_count =
      (uint64_t)r->heap_count * 4 + 4096 + allowance / sizeof(ZxHeap);
  r->next_collection =
      widened_count > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)widened_count;
  r->allocation_bytes = 0;
#ifdef ZIRAN_POSIX_RUNNER
  if (measuring) {
    uint64_t elapsed = zx_profile_now() - start;
    profile->live = r->heap_count;
    profile->collections++;
    profile->pause += elapsed;
    if (elapsed > profile->max_pause) {
      profile->max_pause = elapsed;
    }
  }
#endif
  ZxRoots cleanup_root = {r->roots, &cleanup, 1};
  r->roots = &cleanup_root;
  run_userdata_finalizers(r, finalizers);
  collection_cleanup(r, cleanup);
  r->roots = cleanup_root.parent;
}

void zx_safepoint(ZxRuntime *r) {
  zx_heap_safepoint(r);
}

void zx_release_operands(ZxFunction *f, uint32_t first, uint32_t end) {
  if (f->packed_operands) {
    return;
  }
  for (uint32_t j = first; j < end; j++) {
    free(f->code[j].args);
  }
}

void zx_dispose_function(ZxFunction *f) {
  zx_release_operands(f, 0, f->length);
  free(f->code);
  free(f->parameters);
  free(f->types);
  free(f->signature);
}

void zx_clear_trace_sites(ZxRuntime *r) {
  for (size_t i = 0; i < sizeof r->trace_sites / sizeof *r->trace_sites; i++) {
#ifdef ZX_TRACE_LLVM
    zx_jit_retire(r, i);
#endif
    free(r->trace_sites[i]);
    r->trace_sites[i] = NULL;
  }
}

void zx_dispose(ZxRuntime *r) {
#ifndef ZX_NO_ASYNC
  zx_async_dispose(r);
#endif
  run_userdata_finalizers(r, userdata_finalizers(r, 1));
  if (r->close_services) {
    r->close_services(r);
  }
  if (r->close_data) {
    r->close_data(r);
  }
#ifndef ZX_PORTABLE
  if (r->apps_host || r->live_app) {
    zx_apps_dispose(r);
  }
#endif
  zx_clear_trace_sites(r);
  for (uint32_t i = 0; i < r->program.function_count; i++) {
    zx_dispose_function(&r->program.functions[i]);
  }
  free(r->program.functions);
  for (uint32_t i = 0; i < r->program.module_count; i++) {
    free(r->program.modules[i].exports);
    free(r->program.modules[i].globals);
    free(r->program.modules[i].types);
  }
  free(r->program.modules);
  free(r->program.descriptors);
  free(r->program.descriptor_strings);
  free(r->lua_string_table);
  free(r->program.strings);
  int mapped = r->program.mapped != NULL;
  for (uint32_t i = 0; i < r->program.resource_count; i++) {
    free(r->program.resources[i].mime);
    if (!mapped) {
      free(r->program.resources[i].bytes);
    }
  }
  free(r->program.resources);
  /* Release the resident image mapping and the retained decode tables. */
  zx_image_release(&r->program);
  ZxHeap *h = r->heap;
  while (h) {
    ZxHeap *next = h->next;
    release(NULL, h);
    h = next;
  }
  zx_memory_dispose(&r->memory);
  zx_heap_drop(r->spare_string);
  free(r->heap_pool);
  zx_natives_dispose(r);
  zx_stack_dispose(r->stack_base);
  memset(r, 0, sizeof *r);
}

/* Protocol arrays carry [tag, value, mark]; 5 means a caught value. */
#define ZX_TRY_MARK 0x7A595452u

#ifdef ZX_NO_ASYNC
/* Web builds admit no await expressions, so this instruction never runs; it
   exists so the opcode table links without the async runtime. */
ZxValue zx_await_unavailable(ZxRuntime *r, ZxValue value) {
  (void)r;
  (void)value;
  zx_error("await needs the native runtime");
}
#endif

/* Spread entries carry a trailing kind. False stores one item, true expands
   an array, and undefined leaves a hole. Object entries additionally
   name their key, which is empty for spread entries. */

/* Lowered TypeScript generators expose next() without an iterator method.
   Spread accepts them as for...of does; other values open as iterables. */
static ZxValue spread_open(ZxRuntime *r, ZxValue value) {
  if (!proxy_object(value)) {
    return iterator_open(r, value, 1);
  }
  ZxRoots roots = {r->roots, &value, 1};
  r->roots = &roots;
  ZxValue open = zx_get(r, value, well_known_key(r, "iterator"));
  if ((open.type != ZX_VOID && open.type != ZX_NULL) ||
      read_field(r, value, "next").type != ZX_FUNCTION) {
    value = iterator_invoke(r, value, open);
  }
  ZxValue result = iterator_direct(r, value);
  r->roots = roots.parent;
  return result;
}

/* Spread expands any iterable. Arrays and strings take the direct path. Any
   other expanded value is first collected through its iterator, which throws
   a TypeError when the value is not iterable. Returns the replacement
   entries, rooted by the caller, or void when no entry needed collecting. */
static ZxValue spread_iterables(ZxRuntime *r, const ZxValue **entries, size_t count) {
  ZxValue copy = zx_void();
  for (size_t i = 0; i + 1 < count; i += 2) {
    const ZxValue *at = *entries;
    if (!zx_truth(at[i + 1]) || at[i].type == ZX_ARRAY || at[i].type == ZX_STRING) {
      continue;
    }
    if (copy.type == ZX_VOID) {
      copy = zx_array(r, at, count);
      *entries = copy.heap->items;
    }
    ZxValue live[] = {copy, zx_void(), zx_array(r, NULL, 0), zx_void()};
    ZxRoots roots = {r->roots, live, 4};
    r->roots = &roots;
    live[1] = spread_open(r, copy.heap->items[i]);
    while (iterator_read(r, live[1], &live[3])) {
      zx_set(r, live[2], zx_number(live[2].heap->length), live[3]);
    }
    copy.heap->items[i] = live[2];
    *entries = copy.heap->items;
    r->roots = roots.parent;
  }
  return copy;
}

static size_t spread_count(ZxRuntime *r, const ZxValue *entries, size_t count) {
  if (count % 2) {
    zx_error("invalid spread operands");
  }
  size_t total = 0;
  for (size_t i = 0; i < count; i += 2) {
    size_t n = 1;
    if (zx_truth(entries[i + 1])) {
      if (entries[i].type == ZX_STRING) {
        const ZxHeap *s = entries[i].heap;
        n = 0;
        for (size_t j = 0; j < s->length; n++) {
          j += zx_text_pair_at(s->text, s->length, j) ? 2 : 1;
        }
      } else if (entries[i].type == ZX_ARRAY) {
        n = entries[i].heap->length;
      } else {
        property_error(r, "spread requires an iterable");
      }
    }
    if (n > SIZE_MAX / sizeof(ZxValue) - total) {
      zx_error("spread size overflow");
    }
    total += n;
  }
  return total;
}

static void spread_into(ZxRuntime *r, ZxValue *out, const ZxValue *entries,
                        size_t count) {
  for (size_t i = 0; i < count; i += 2) {
    if (zx_truth(entries[i + 1]) && entries[i].type == ZX_STRING) {
      const ZxHeap *s = entries[i].heap;
      for (size_t j = 0; j < s->length;) {
        size_t width = zx_text_pair_at(s->text, s->length, j) ? 2 : 1;
        *out++ = string_span(r, s->text + j, width);
        j += width;
      }
    } else if (zx_truth(entries[i + 1])) {
      const ZxHeap *array = entries[i].heap;
      for (size_t j = 0; j < array->length; j++) {
        *out++ = array_item(array, j);
      }
    } else {
      *out++ = entries[i + 1].type == ZX_VOID ? array_hole() : entries[i];
    }
  }
}

ZxValue zx_spread_array(ZxRuntime *r, const ZxValue *entries, size_t count) {
  /* A single array spread already has its final length. This includes the
     fresh argument array a bound C callback receives. Copy by value so the
     array is independent, holes become undefined and pack tags stay private. */
  if (count == 2 && entries[0].type == ZX_ARRAY && zx_truth(entries[1])) {
    const ZxHeap *source = entries[0].heap;
    ZxValue result = heap(r, ZX_ARRAY, source->length);
    for (size_t i = 0; i < source->length; i++) {
      result.heap->items[i] = array_item(source, i);
    }
    return result;
  }
  ZxValue live[] = {spread_iterables(r, &entries, count), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  live[1] = heap(r, ZX_ARRAY, spread_count(r, entries, count));
  spread_into(r, live[1].heap->items, entries, count);
  r->roots = roots.parent;
  return live[1];
}

ZxValue zx_spread_object(ZxRuntime *r, const ZxValue *entries, size_t count) {
  ZxValue out = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &out, 1};
  r->roots = &roots;
  for (size_t i = 0; i + 2 < count; i += 3) {
    /* All entries define own data properties on a fresh literal. Bypass
     * inherited setters, including Object.prototype.__proto__. */
    if (!zx_truth(entries[i])) {
      put_field(r, out, property_key(r, entries[i + 1]), entries[i + 2]);
      continue;
    }
    ZxValue source = entries[i + 1];
    if (source.type == ZX_VOID || source.type == ZX_NULL) {
      continue;
    }
    /* CopyDataProperties snapshots the keys, but each descriptor and value
     * is read in turn. Earlier getters may delete or hide later properties. */
    ZxValue keys = all_keys(r, source);
    ZxRoots spread = {r->roots, &keys, 1};
    r->roots = &spread;
    for (size_t j = 0; j < keys.heap->length; j++) {
      ZxValue key = keys.heap->items[j];
      if (enumerable_own(r, source, key)) {
        size_t index;
        ZxValue lookup =
            as_view(source) && array_key(key, &index) ? zx_number(index) : key;
        put_field(r, out, key, zx_get(r, source, lookup));
      }
    }
    r->roots = spread.parent;
  }
  r->roots = roots.parent;
  return out;
}

static ZxValue invoke_spread(ZxRuntime *r, ZxValue target, const ZxValue *method,
                             const ZxValue *entries, size_t count) {
  ZxValue collected = spread_iterables(r, &entries, count);
  ZxRoots kept = {r->roots, &collected, 1};
  r->roots = &kept;
  size_t n = spread_count(r, entries, count);
  /* Missing closure parameters are the zeroed (void) slots at the end. */
  if (!method && target.type == ZX_FUNCTION &&
      target.heap->builtin == ZX_HEAP_CLOSURE) {
    size_t arity = r->program.functions[target.heap->function].arity;
    if (n < arity) {
      n = arity;
    }
  }
  ZxScratch scratch;
  ZxValue *args = zx_scratch_begin(r, &scratch, n);
  spread_into(r, args, entries, count);
  ZxValue result = method ? zx_method(r, target, *method, args, n)
                          : zx_call_values(r, target, args, n);
  /* The argument vector is rooted above the collected iterables. Unwind
   * in reverse order so callbacks see both and neither outlives this call. */
  zx_scratch_end(r, &scratch);
  r->roots = kept.parent;
  return result;
}

ZxValue zx_call_spread(ZxRuntime *r, ZxValue fn, const ZxValue *entries, size_t count) {
  return invoke_spread(r, fn, NULL, entries, count);
}

ZxValue zx_method_spread(ZxRuntime *r, ZxValue object, ZxValue name,
                         const ZxValue *entries, size_t count) {
  return invoke_spread(r, object, &name, entries, count);
}

/* try/catch/finally. BODY, CATCHER and FINISHER are zero-argument closures;
   the catcher receives the thrown value. The result is a [tag, value, mark]
   protocol array: 0 the body value, 5 the catcher value, 1 an uncaught error
   that already passed through the finisher, and 2 return, 3 break and 4
   continue transfers that cross the try boundary. */

static ZxValue protocol(ZxRuntime *r, int tag, ZxValue value) {
  ZxValue items[3] = {zx_number(tag), value, zx_number((double)ZX_TRY_MARK)};
  return zx_array(r, items, 3);
}

static int transfer(ZxValue array) {
  return array.type == ZX_ARRAY && array.heap->length == 3 &&
         array.heap->items[2].type == ZX_NUMBER &&
         array.heap->items[2].number == (double)ZX_TRY_MARK;
}

ZxValue zx_try_call(ZxRuntime *r, ZxValue body, ZxValue catcher, ZxValue finisher) {
  ZxValue result;
  int ok = zx_protected_call(r, body, NULL, 0, &result);
  if (ok && transfer(result)) {
    /* A return or other transfer from the body passes through after the
       finisher runs. */
    if (finisher.type == ZX_FUNCTION) {
      ZxValue ignored;
      zx_protected_call(r, finisher, NULL, 0, &ignored);
    }
    return result;
  }
  if (ok) {
    if (finisher.type == ZX_FUNCTION) {
      ZxValue ignored;
      zx_protected_call(r, finisher, NULL, 0, &ignored);
    }
    return protocol(r, 0, result);
  }
  if (catcher.type != ZX_FUNCTION) {
    if (finisher.type == ZX_FUNCTION) {
      ZxValue ignored;
      zx_protected_call(r, finisher, NULL, 0, &ignored);
    }
    zx_throw(r, result);
  }
  ZxValue caught;
  int handled = zx_protected_call(r, catcher, &result, 1, &caught);
  if (handled && transfer(caught)) {
    if (finisher.type == ZX_FUNCTION) {
      ZxValue ignored;
      zx_protected_call(r, finisher, NULL, 0, &ignored);
    }
    return caught;
  }
  if (finisher.type == ZX_FUNCTION) {
    ZxValue ignored;
    zx_protected_call(r, finisher, NULL, 0, &ignored);
  }
  if (!handled) {
    zx_throw(r, caught);
  }
  return protocol(r, 5, caught);
}

int zx_try_result(ZxValue array, ZxValue *value) {
  if (!transfer(array)) {
    return -1;
  }
  if (value) {
    *value = array.heap->items[1];
  }
  return (int)array.heap->items[0].number;
}
