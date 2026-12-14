#include "dump.h"
#include "library.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lua_string_patterns(ZxRuntime *, ZxValue string_table);

static void range(long long *start, long long *end, size_t length) {
  long long n = (long long)length;
  if (*start < 0) {
    *start = n + *start + 1;
  }
  if (*end < 0) {
    *end = n + *end + 1;
  }
  if (*start < 1) {
    *start = 1;
  }
  if (*end > n) {
    *end = n;
  }
}

static ZxValue lua_len(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue bytes = lua_check_byte_string(r, args, n, 0, "len");
  return zx_number((double)bytes.heap->length);
}

static ZxValue byte_buffer(ZxRuntime *r, size_t length) {
  ZxValue result = zx_heap_value(r, ZX_STRING, length);
  result.heap->builtin = ZX_HEAP_BYTES;
  return result;
}

static ZxValue lua_sub(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue bytes = lua_check_byte_string(r, args, n, 0, "sub");
  size_t length = bytes.heap->length;
  long long start = lua_optional_integer(args, n, 1, 1, "sub");
  long long end = lua_optional_integer(args, n, 2, -1, "sub");
  range(&start, &end, length);
  if (start > end) {
    return zx_lua_string(r, "", 0);
  }
  size_t count = (size_t)(end - start + 1);
  if (count == length) {
    return bytes;
  }
  /* Single-byte tokens are common in parsers. The weak cache is cleared on
     collection, and a hit must be the exact byte in Lua string form. */
  if (count == 1) {
    uint16_t byte = bytes.heap->text[start - 1];
    size_t slots = sizeof r->short_ascii / sizeof *r->short_ascii;
    ZxHeap **slot = &r->short_ascii[byte % slots];
    ZxHeap *known = *slot;
    if (known && known->builtin == ZX_HEAP_BYTES && known->length == 1 &&
        known->text[0] == byte) {
      return (ZxValue){ZX_STRING, 0, known};
    }
    ZxValue result = byte_buffer(r, 1);
    result.heap->text[0] = byte;
    *slot = result.heap;
    return result;
  }
  ZxValue result = byte_buffer(r, count);
  memcpy(result.heap->text, bytes.heap->text + (start - 1), count * sizeof(uint16_t));
  return result;
}

static ZxValue lua_upper_lower(ZxRuntime *r, const ZxValue *args, size_t n, int upper,
                               const char *name) {
  ZxHeap *source = lua_check_byte_string(r, args, n, 0, name).heap;
  ZxValue result = byte_buffer(r, source->length);
  for (size_t i = 0; i < source->length; i++) {
    unsigned char c = source->text[i];
    result.heap->text[i] = upper ? toupper(c) : tolower(c);
  }
  return result;
}

static ZxValue lua_upper(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return lua_upper_lower(r, args, n, 1, "upper");
}

static ZxValue lua_lower(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return lua_upper_lower(r, args, n, 0, "lower");
}

static ZxValue lua_rep(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue bytes = lua_check_byte_string(r, args, n, 0, "rep");
  long long count = lua_check_integer(args, n, 1, "rep");
  ZxHeap *separator = lua_is_nil(lua_argument(args, n, 2))
                          ? NULL
                          : lua_check_byte_string(r, args, n, 2, "rep").heap;
  size_t length = bytes.heap->length, gap = separator ? separator->length : 0;
  if (count <= 0) {
    return zx_lua_string(r, "", 0);
  }
  if (count == 1 || (!length && !gap)) {
    return bytes;
  }
  const size_t limit = (size_t)1 << 30;
  if (length > limit || gap > limit ||
      (unsigned long long)(count - 1) > (limit - length) / (length + gap)) {
    zx_error("resulting string too large");
  }
  size_t total = length + (size_t)(count - 1) * (length + gap);
  ZxValue result = byte_buffer(r, total);
  uint16_t *out = result.heap->text;
  memcpy(out, bytes.heap->text, length * sizeof *out);
  if (gap) {
    memcpy(out + length, separator->text, gap * sizeof *out);
  }
  /* Double the initialized prefix, omitting the final separator. */
  for (size_t used = length + gap; used < total;) {
    size_t chunk = used < total - used ? used : total - used;
    memcpy(out + used, out, chunk * sizeof *out);
    used += chunk;
  }
  return result;
}

static ZxValue lua_reverse(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxHeap *source = lua_check_byte_string(r, args, n, 0, "reverse").heap;
  ZxValue result = byte_buffer(r, source->length);
  for (size_t i = 0; i < source->length; i++) {
    result.heap->text[i] = source->text[source->length - 1 - i];
  }
  return result;
}

static ZxValue lua_byte(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue bytes = lua_check_byte_string(r, args, n, 0, "byte");
  size_t length = bytes.heap->length;
  long long start = lua_optional_integer(args, n, 1, 1, "byte");
  long long end = lua_optional_integer(args, n, 2, start, "byte");
  range(&start, &end, length);
  if (start > end) {
    return zx_lua_pack(r, NULL, 0);
  }
  if (start == end) {
    return zx_number(bytes.heap->text[start - 1]);
  }
  size_t count = (size_t)(end - start + 1);
  ZxValue result = lua_result_pack(r, count);
  for (size_t i = 0; i < count; i++) {
    result.heap->items[i] = zx_number(bytes.heap->text[(size_t)(start - 1) + i]);
  }
  return result;
}

static ZxValue lua_char(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue result = byte_buffer(r, n);
  for (size_t i = 0; i < n; i++) {
    long long c = lua_check_integer(args, n, i, "char");
    if (c < 0 || c > 255) {
      lua_argument_error(i, "char", "invalid value");
    }
    result.heap->text[i] = (uint16_t)c;
  }
  return result;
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

static void quoted(Buffer *b, const char *s, size_t length) {
  append(b, "\"", 1);
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"' || c == '\\' || c == '\n') {
      append(b, "\\", 1);
      append(b, (const char *)&s[i], 1);
    } else if (c == '\r') {
      append(b, "\\r", 2);
    } else if (c == 0) {
      append(b, "\\000", 4);
    } else {
      append(b, (const char *)&s[i], 1);
    }
  }
  append(b, "\"", 1);
}

static ZxValue lua_format(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t length;
  char *format = lua_check_bytes(r, args, n, 0, &length, "format");
  Buffer out = {0};
  size_t argument = 1;
  for (size_t i = 0; i < length; i++) {
    if (format[i] != '%') {
      append(&out, format + i, 1);
      continue;
    }
    if (++i >= length) {
      zx_error("invalid option '%%' to 'format'");
    }
    if (format[i] == '%') {
      append(&out, "%", 1);
      continue;
    }
    char spec[32] = "%";
    size_t at = 1;
    while (i < length && strchr("-+ #0", format[i]) && at < 6) {
      spec[at++] = format[i++];
    }
    for (int digits = 0; i < length && isdigit((unsigned char)format[i]) && digits < 2;
         digits++) {
      spec[at++] = format[i++];
    }
    if (i < length && format[i] == '.') {
      spec[at++] = format[i++];
      for (int digits = 0;
           i < length && isdigit((unsigned char)format[i]) && digits < 2; digits++) {
        spec[at++] = format[i++];
      }
    }
    if (i >= length || isdigit((unsigned char)format[i])) {
      zx_error("invalid format (width or precision too long)");
    }
    char conversion = format[i];
    char text[512];
    switch (conversion) {
    case 'c':
      spec[at++] = 'c';
      spec[at] = 0;
      snprintf(text, sizeof text, spec,
               (int)lua_check_integer(args, n, argument++, "format"));
      append(&out, text, 1);
      break;
    case 'd':
    case 'i':
      spec[at++] = 'l';
      spec[at++] = 'l';
      spec[at++] = 'd';
      spec[at] = 0;
      snprintf(text, sizeof text, spec,
               lua_check_integer(args, n, argument++, "format"));
      append(&out, text, strlen(text));
      break;
    case 'o':
    case 'u':
    case 'x':
    case 'X':
      spec[at++] = 'l';
      spec[at++] = 'l';
      spec[at++] = conversion;
      spec[at] = 0;
      snprintf(text, sizeof text, spec,
               (unsigned long long)lua_check_integer(args, n, argument++, "format"));
      append(&out, text, strlen(text));
      break;
    case 'e':
    case 'E':
    case 'f':
    case 'g':
    case 'G':
    case 'a':
    case 'A':
      spec[at++] = conversion;
      spec[at] = 0;
      snprintf(text, sizeof text, spec,
               lua_check_number(args, n, argument++, "format"));
      append(&out, text, strlen(text));
      break;
    case 'q': {
      size_t value_length;
      char *value = lua_check_bytes(r, args, n, argument++, &value_length, "format");
      quoted(&out, value, value_length);
      free(value);
      break;
    }
    case 's': {
      ZxValue value = zx_lua_tostring(r, lua_argument(args, n, argument));
      if (argument >= n) {
        lua_argument_error(argument, "format", "no value");
      }
      argument++;
      size_t value_length;
      char *bytes = zx_to_utf8_bytes(r, zx_lua_bytes(r, value), &value_length);
      if (at == 1) {
        append(&out, bytes, value_length);
      } else {
        spec[at++] = 's';
        spec[at] = 0;
        char *formatted = malloc(value_length + 512);
        if (!formatted) {
          zx_error("out of memory");
        }
        int written = snprintf(formatted, value_length + 512, spec, bytes);
        append(&out, formatted, written > 0 ? (size_t)written : 0);
        free(formatted);
      }
      free(bytes);
      break;
    }
    default:
      zx_error("invalid option '%%%c' to 'format'", conversion);
    }
  }
  ZxValue result = zx_lua_string(r, out.data ? out.data : "", out.length);
  free(out.data);
  free(format);
  return result;
}

static const LuaFunctionEntry string_functions[] = {
    {"byte", lua_byte}, {"char", lua_char},
    {"dump", lua_dump}, {"format", lua_format},
    {"len", lua_len},   {"lower", lua_lower},
    {"rep", lua_rep},   {"reverse", lua_reverse},
    {"sub", lua_sub},   {"upper", lua_upper},
    {NULL, NULL}};

void lua_open_string(ZxRuntime *r, ZxValue globals) {
  r->lua_byte = lua_byte;
  r->lua_sub = lua_sub;
  ZxValue table = lua_library(r, globals, "string", string_functions);
  lua_string_patterns(r, table);
  ZxValue metatable = zx_table(r, 0, 2);
  zx_table_set(r, metatable, lua_text(r, "__index"), table);
  zx_table_set(r, zx_lua_registry(r), lua_text(r, "string_metatable"), metatable);
}
