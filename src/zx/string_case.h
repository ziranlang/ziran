/* Frontend locale parsing and ZX storage adaptation. Unicode mappings and
 * contextual casing belong to the shared text core. */
#include "../../modules/text/case.h"

enum {
  CASE_DEFAULT = ZX_TEXT_CASE_DEFAULT,
  CASE_TURKIC = ZX_TEXT_CASE_TURKIC,
  CASE_LITHUANIAN = ZX_TEXT_CASE_LITHUANIAN
};

static int case_language(ZxValue locale) {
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
  size_t used = zx_text_case_utf16(text, length, units, upper, language);
  ZxValue result = string_span(r, units, used);
  free(units);
  return result;
}
