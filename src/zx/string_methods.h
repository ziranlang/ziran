/* String operations use UTF-16 code units, as the TS frontend does. */
#include "unicode_upper.h"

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

static ZxValue string_upper(ZxRuntime *r, ZxValue value) {
  size_t length = value.heap->length;
  if (length > SIZE_MAX / (3 * sizeof(uint16_t))) {
    zx_error("string size overflow");
  }
  uint16_t *units = allocate((length * 3 + 1) * sizeof *units);
  size_t used = 0;
  for (size_t i = 0; i < length; i++) {
    uint32_t point = value.heap->text[i];
    if (point >= 0xd800 && point <= 0xdbff && i + 1 < length &&
        value.heap->text[i + 1] >= 0xdc00 && value.heap->text[i + 1] <= 0xdfff) {
      point = 0x10000 + ((point - 0xd800) << 10) + value.heap->text[++i] - 0xdc00;
    }
    size_t low = 0, high = sizeof unicode_upper / sizeof *unicode_upper;
    while (low < high) {
      size_t mid = low + (high - low) / 2;
      if (unicode_upper[mid].point < point) {
        low = mid + 1;
      } else {
        high = mid;
      }
    }
    if (low < sizeof unicode_upper / sizeof *unicode_upper &&
        unicode_upper[low].point == point) {
      for (size_t at = 0; at < unicode_upper[low].length; at++) {
        units[used++] = unicode_upper[low].units[at];
      }
    } else if (point > 0xffff) {
      units[used++] = 0xd800 + ((point - 0x10000) >> 10);
      units[used++] = 0xdc00 + ((point - 0x10000) & 0x3ff);
    } else {
      units[used++] = (uint16_t)point;
    }
  }
  ZxValue result = zx_string(r, units, used);
  free(units);
  return result;
}

static int zx_string_method(ZxRuntime *r, ZxValue value, ZxValue name,
                            const ZxValue *args, size_t n, ZxValue *result) {
  size_t length = value.heap->length;
  const uint16_t *text = value.heap->text;
  if (named(name, "toUpperCase") && !n) {
    *result = string_upper(r, value);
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
