/* Case conversion examines the original text. In particular, a final sigma
 * depends on letters on both sides even when case-ignorable marks intervene. */
#include "unicode_upper.h"
#include "unicode_lower.h"

static int pair_at(const uint16_t *text, size_t length, size_t at) {
  return at + 1 < length && text[at] >= 0xd800 && text[at] <= 0xdbff &&
         text[at + 1] >= 0xdc00 && text[at + 1] <= 0xdfff;
}

static uint32_t next_point(const uint16_t *text, size_t length, size_t *at) {
  uint32_t first = text[*at];
  if (pair_at(text, length, *at)) {
    *at += 2;
    return 0x10000 + ((first - 0xd800) << 10) + text[*at - 1] - 0xdc00;
  }
  (*at)++;
  return first;
}

static int case_property(const CaseRange *ranges, size_t count, uint32_t point) {
  size_t low = 0;
  while (low < count) {
    size_t mid = low + (count - low) / 2;
    if (ranges[mid].last < point) {
      low = mid + 1;
    } else if (ranges[mid].first > point) {
      count = mid;
    } else {
      return 1;
    }
  }
  return 0;
}

#define CASE_HAS(prop, point)                                                          \
  case_property(unicode_##prop, sizeof unicode_##prop / sizeof *unicode_##prop, point)

static int following_cased(const uint16_t *text, size_t length, size_t at) {
  while (at < length) {
    uint32_t point = next_point(text, length, &at);
    if (!CASE_HAS(case_ignorable, point)) {
      return CASE_HAS(cased, point);
    }
  }
  return 0;
}

/* A base letter or a class-230 combining mark ends both dot contexts. */
static uint32_t following_above(const uint16_t *text, size_t length, size_t at) {
  while (at < length) {
    uint32_t point = next_point(text, length, &at);
    if (CASE_HAS(above, point)) {
      return point;
    }
    if (!CASE_HAS(nonzero, point)) {
      break;
    }
  }
  return 0;
}

static uint32_t simple_lower(uint32_t point) {
  size_t low = 0, high = sizeof unicode_lower / sizeof *unicode_lower;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (unicode_lower[mid].last < point) {
      low = mid + 1;
    } else if (unicode_lower[mid].first > point) {
      high = mid;
    } else {
      return (point - unicode_lower[mid].first) % unicode_lower[mid].step
                 ? point
                 : point + unicode_lower[mid].delta;
    }
  }
  return point;
}

static size_t write_case(uint16_t *out, uint32_t point, int upper) {
  if (upper) {
    size_t low = 0, high = sizeof unicode_upper / sizeof *unicode_upper;
    while (low < high) {
      size_t mid = low + (high - low) / 2;
      if (unicode_upper[mid].point < point) {
        low = mid + 1;
      } else if (unicode_upper[mid].point > point) {
        high = mid;
      } else {
        size_t n = unicode_upper[mid].length;
        memcpy(out, unicode_upper[mid].units, n * sizeof *out);
        return n;
      }
    }
  } else {
    point = simple_lower(point);
  }
  if (point > 0xffff) {
    out[0] = 0xd800 + ((point - 0x10000) >> 10);
    out[1] = 0xdc00 + ((point - 0x10000) & 0x3ff);
    return 2;
  }
  out[0] = (uint16_t)point;
  return 1;
}

enum { CASE_DEFAULT, CASE_TURKIC, CASE_LITHUANIAN };

static int case_language(ZxValue locale) {
  if (locale.type == ZX_ARRAY) {
    locale = locale.heap->length ? locale.heap->items[0] : zx_void();
  }
  if (locale.type == ZX_VOID) {
    return CASE_DEFAULT;
  }
  if (locale.type != ZX_STRING || locale.heap->length < 2) {
    zx_error("invalid locale for case conversion");
  }
  const uint16_t *text = locale.heap->text;
  if (locale.heap->length > 2 && text[2] != '-') {
    return CASE_DEFAULT;
  }
  unsigned first = text[0] | 32, second = text[1] | 32;
  if ((first == 't' && second == 'r') || (first == 'a' && second == 'z')) {
    return CASE_TURKIC;
  }
  return first == 'l' && second == 't' ? CASE_LITHUANIAN : CASE_DEFAULT;
}

static ZxValue string_case(ZxRuntime *r, ZxValue value, int upper, int language) {
  size_t length = value.heap->length;
  if (length > (SIZE_MAX / sizeof(uint16_t) - 1) / 3) {
    zx_error("string size overflow");
  }
  const uint16_t *text = value.heap->text;
  /* Default ASCII mappings have fixed width and no contextual rules.
     Share short results and fill longer results in their final storage. */
  if (language == CASE_DEFAULT && value.heap->builtin != ZX_HEAP_BYTES) {
    unsigned first = upper ? 'a' : 'A';
    size_t i = 0, change = length;
    while (i < length && text[i] < 128) {
      if (text[i] - first < 26 && change == length) {
        change = i;
      }
      ++i;
    }
    if (i == length) {
      if (change == length) {
        return value;
      }
      if (length <= ZX_SHORT_TEXT_LIMIT) {
        uint16_t mapped[ZX_SHORT_TEXT_LIMIT];
        for (i = 0; i < length; ++i) {
          mapped[i] = text[i] - first < 26 ? text[i] ^ 32 : text[i];
        }
        return string_span(r, mapped, length);
      }
      ZxValue result = heap(r, ZX_STRING, length);
      memcpy(result.heap->text, text, change * sizeof *text);
      for (i = change; i < length; ++i) {
        result.heap->text[i] = text[i] - first < 26 ? text[i] ^ 32 : text[i];
      }
      return result;
    }
  }
  uint16_t *units = allocate((length * 3 + 1) * sizeof *units);
  size_t used = 0;
  int preceded_by_cased = 0;
  uint32_t base = 0;
  for (size_t i = 0; i < length;) {
    uint32_t point = next_point(text, length, &i);
    if (!upper && point == 0x3a3 && preceded_by_cased &&
        !following_cased(text, length, i)) {
      units[used++] = 0x3c2;
    } else if (language == CASE_TURKIC && upper && point == 'i') {
      units[used++] = 0x130;
    } else if (language == CASE_TURKIC && !upper && point == 'I' &&
               following_above(text, length, i) != 0x307) {
      units[used++] = 0x131;
    } else if (point == 0x307 && ((language == CASE_TURKIC && !upper && base == 'I') ||
                                  (language == CASE_LITHUANIAN && upper &&
                                   CASE_HAS(soft_dotted, base)))) {
      /* The uppercase or lowercase form already supplies the dot. */
    } else if (!upper && point == 0x130) {
      units[used++] = 'i';
      if (language != CASE_TURKIC) {
        units[used++] = 0x307;
      }
    } else if (language == CASE_LITHUANIAN && !upper &&
               (point == 0xcc || point == 0xcd || point == 0x128)) {
      units[used++] = 'i';
      units[used++] = 0x307;
      units[used++] = point == 0xcc ? 0x300 : point == 0xcd ? 0x301 : 0x303;
    } else {
      used += write_case(units + used, point, upper);
      if (language == CASE_LITHUANIAN && !upper &&
          (point == 'I' || point == 'J' || point == 0x12e) &&
          following_above(text, length, i)) {
        units[used++] = 0x307;
      }
    }
    if (!upper && !CASE_HAS(case_ignorable, point)) {
      preceded_by_cased = CASE_HAS(cased, point);
    }
    if (language != CASE_DEFAULT &&
        (!CASE_HAS(nonzero, point) || CASE_HAS(above, point))) {
      base = point;
    }
  }
  ZxValue result = string_span(r, units, used);
  free(units);
  return result;
}

#undef CASE_HAS
