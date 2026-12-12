/* String operations use UTF-16 code units, as the TS frontend does. */
#include "string_case.h"

static size_t string_position(const ZxValue *args, size_t n, size_t index,
                              size_t initial, size_t length) {
  if (index >= n || args[index].type == ZX_VOID) {
    return initial;
  }
  long value = integer(args[index]);
  return value < 0 ? 0 : (size_t)value > length ? length : (size_t)value;
}

static int string_space(uint16_t unit) {
  return (unit >= 9 && unit <= 13) || unit == 0x20 || unit == 0xa0 || unit == 0x1680 ||
         (unit >= 0x2000 && unit <= 0x200a) || unit == 0x2028 || unit == 0x2029 ||
         unit == 0x202f || unit == 0x205f || unit == 0x3000 || unit == 0xfeff;
}

/* Limit constructed strings before multiplying a repetition count or allocating
 * a guest-controlled amount of memory. Lengths are UTF-16 code units. */
#define ZX_STRING_LIMIT ((size_t)0x1fffffe8)
#include "string_replace.h"

static ZxValue string_fill(ZxRuntime *r, ZxValue value, ZxValue fill, size_t count,
                           int start) {
  size_t length = value.heap->length, width = fill.heap->length;
  if (!count || !width) {
    return value;
  }
  if (length > ZX_STRING_LIMIT || count > ZX_STRING_LIMIT - length) {
    zx_error("invalid string length");
  }
  ZxValue result = allocate_heap(r, ZX_STRING, length + count, true);
  memcpy(result.heap->text + (start ? count : 0), value.heap->text,
         length * sizeof(uint16_t));
  uint16_t *out = result.heap->text + (start ? 0 : length);
  size_t used = count < width ? count : width;
  memcpy(out, fill.heap->text, used * sizeof *out);
  while (used < count) {
    size_t n = count - used < used ? count - used : used;
    memcpy(out + used, out, n * sizeof *out);
    used += n;
  }
  return result;
}

static ZxValue string_concat(ZxRuntime *r, ZxValue value, const ZxValue *args,
                             size_t count) {
  size_t total = value.heap->length;
  ZxValue parts = heap(r, ZX_ARRAY, count);
  for (size_t i = 0; i < count; i++) {
    ZxValue part = parts.heap->items[i] = zx_text(r, args[i]);
    if (total > ZX_STRING_LIMIT || part.heap->length > ZX_STRING_LIMIT - total) {
      zx_error("invalid string length");
    }
    total += part.heap->length;
  }
  ZxValue result = allocate_heap(r, ZX_STRING, total, true);
  size_t at = 0;
  for (size_t i = 0; i <= count; i++) {
    ZxValue part = i ? parts.heap->items[i - 1] : value;
    memcpy(result.heap->text + at, part.heap->text,
           part.heap->length * sizeof(uint16_t));
    at += part.heap->length;
  }
  return result;
}

static ZxValue well_formed(ZxRuntime *r, ZxValue value, int repair) {
  ZxValue result = value;
  const uint16_t *text = value.heap->text;
  size_t length = value.heap->length;
  for (size_t i = 0; i < length; i++) {
    if (pair_at(text, length, i)) {
      i++;
    } else if (text[i] >= 0xd800 && text[i] <= 0xdfff) {
      if (!repair) {
        return zx_boolean(0);
      }
      if (result.heap == value.heap) {
        result = zx_string(r, text, length);
      }
      result.heap->text[i] = 0xfffd;
    }
  }
  return repair ? result : zx_boolean(1);
}

static int zx_string_method(ZxRuntime *r, ZxValue value, ZxValue name,
                            const ZxValue *args, size_t n, ZxValue *result) {
  size_t length = value.heap->length;
  const uint16_t *text = value.heap->text;
  int upper = named(name, "toUpperCase") || named(name, "toLocaleUpperCase");
  if (upper || named(name, "toLowerCase") || named(name, "toLocaleLowerCase")) {
    int localized =
        named(name, "toLocaleLowerCase") || named(name, "toLocaleUpperCase");
    *result = string_case(r, value, upper,
                          localized && n ? case_language(args[0]) : CASE_DEFAULT);
    return 1;
  }
  if (named(name, "valueOf")) {
    *result = value;
    return 1;
  }
  if (named(name, "at") || named(name, "codePointAt")) {
    int relative = named(name, "at");
    long index = n && args[0].type != ZX_VOID ? integer(args[0]) : 0;
    if (relative && index < 0 && length <= LONG_MAX) {
      index += (long)length;
    }
    size_t at = (size_t)index;
    *result = index < 0 || at >= length ? zx_void()
              : relative                ? zx_string(r, text + at, 1)
                                        : zx_number(next_point(text, length, &at));
    return 1;
  }
  if (named(name, "isWellFormed") || named(name, "toWellFormed")) {
    *result = well_formed(r, value, named(name, "toWellFormed"));
    return 1;
  }
  if (named(name, "concat")) {
    *result = string_concat(r, value, args, n);
    return 1;
  }
  if (named(name, "lastIndexOf") && n && args[0].type == ZX_STRING) {
    size_t width = args[0].heap->length;
    size_t from = n < 2 || args[1].type == ZX_VOID || isnan(args[1].number)
                      ? length
                      : string_position(args, n, 1, length, length);
    *result = zx_number(-1);
    if (width <= length) {
      size_t at = from > length - width ? length - width : from;
      for (;;) {
        if (!memcmp(text + at, args[0].heap->text, width * sizeof *text)) {
          *result = zx_number((double)at);
          break;
        }
        if (!at--) {
          break;
        }
      }
    }
    return 1;
  }
  if (named(name, "repeat")) {
    long count = n && args[0].type != ZX_VOID ? integer(args[0]) : 0;
    if (count < 0 || (n && isinf(args[0].number)) ||
        (length && (size_t)count > ZX_STRING_LIMIT / length)) {
      zx_error("invalid repetition count");
    }
    *result = string_fill(r, zx_utf8(r, ""), value, length * (size_t)count, 0);
    return 1;
  }
  if (named(name, "padStart") || named(name, "padEnd")) {
    long width = n && args[0].type != ZX_VOID ? integer(args[0]) : 0;
    ZxValue fill =
        n < 2 || args[1].type == ZX_VOID ? zx_utf8(r, " ") : zx_text(r, args[1]);
    *result = width <= 0 || (size_t)width <= length
                  ? value
                  : string_fill(r, value, fill, (size_t)width - length,
                                named(name, "padStart"));
    return 1;
  }
  if ((named(name, "replace") || named(name, "replaceAll")) && n == 2 &&
      args[0].type == ZX_USERDATA &&
      regexp_replace(r, value, args[0], args[1], named(name, "replaceAll"), result)) {
    return 1;
  }
  if ((named(name, "replace") || named(name, "replaceAll")) && n == 2 &&
      args[0].type == ZX_STRING) {
    ZxValue replacement = args[1].type == ZX_FUNCTION
                              ? args[1]
                              : zx_text(r, ordinary_primitive(r, args[1], 1));
    *result = string_replace(r, value, args[0], replacement, named(name, "replaceAll"));
    return 1;
  }
  if ((named(name, "trim") || named(name, "trimStart") || named(name, "trimEnd")) &&
      !n) {
    size_t start = 0, end = length;
    if (!named(name, "trimEnd")) {
      while (start < end && string_space(text[start])) {
        start++;
      }
    }
    if (!named(name, "trimStart")) {
      while (end > start && string_space(text[end - 1])) {
        end--;
      }
    }
    *result = zx_string(r, text + start, end - start);
    return 1;
  }
  if (named(name, "substring") && n <= 2) {
    size_t start = string_position(args, n, 0, 0, length);
    size_t end = string_position(args, n, 1, length, length);
    if (start > end) {
      size_t swap = start;
      start = end;
      end = swap;
    }
    *result = zx_string(r, text + start, end - start);
    return 1;
  }
  if ((named(name, "startsWith") || named(name, "endsWith")) && n >= 1 && n <= 2 &&
      args[0].type == ZX_STRING) {
    size_t count = args[0].heap->length;
    int end = named(name, "endsWith");
    size_t position = string_position(args, n, 1, end ? length : 0, length);
    int fits = end ? count <= position : count <= length - position;
    size_t offset = end && fits ? position - count : position;
    *result = zx_boolean(
        fits && !memcmp(text + offset, args[0].heap->text, count * sizeof *text));
    return 1;
  }
  if (named(name, "split") && n <= 2) {
    uint32_t limit = UINT32_MAX;
    if (n == 2 && args[1].type != ZX_VOID) {
      double number = args[1].number;
      limit =
          !isfinite(number) ? 0 : (uint32_t)(int64_t)fmod(trunc(number), 4294967296.0);
    }
    *result = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, result, 1};
    r->roots = &roots;
    if (limit && (!n || args[0].type == ZX_VOID)) {
      zx_set(r, *result, zx_number(0), value);
    } else if (limit && args[0].type == ZX_STRING) {
      size_t separator = args[0].heap->length;
      size_t start = 0, index = 0;
      if (!separator) {
        for (size_t at = 0; at < length && index < limit; at++) {
          ZxValue part = zx_string(r, text + at, 1);
          zx_set(r, *result, zx_number((double)index++), part);
        }
      } else {
        for (size_t at = 0; at <= length && separator <= length - at; at++) {
          if (!memcmp(text + at, args[0].heap->text, separator * sizeof *text)) {
            ZxValue part = zx_string(r, text + start, at - start);
            zx_set(r, *result, zx_number((double)index++), part);
            start = at + separator;
            at = start - 1;
            if (index == limit) {
              break;
            }
          }
        }
        if (index < limit) {
          ZxValue part = zx_string(r, text + start, length - start);
          zx_set(r, *result, zx_number((double)index), part);
        }
      }
    } else if (limit) {
      zx_error("split requires a string separator");
    }
    r->roots = roots.parent;
    return 1;
  }
  return 0;
}
