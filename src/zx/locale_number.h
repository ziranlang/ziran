/* Decimal NumberFormat for the supported Latin-digit locales. Work on the
 * shortest decimal spelling, so e.g. 1.005 rounds to 1.01 at two places. */
typedef struct {
  const char *group, *decimal;
  int min_group, secondary, minimum, maximum, grouping;
} DecimalFormat;

static DecimalFormat decimal_format(ZxRuntime *r, const ZxValue *args, size_t n) {
  DecimalFormat format = {",", ".", 4, 3, 0, 3, 1};
  ZxValue locale = n ? args[0] : zx_void();
  if (locale.type == ZX_ARRAY) {
    locale = locale.heap->length ? locale.heap->items[0] : zx_void();
  }
  if (locale.type == ZX_VOID) {
    locale = builtin_call(r, ZX_BUILTIN_HOST_LOCALE, NULL, 0);
  }
  if (locale.type != ZX_STRING) {
    zx_error("invalid number locale");
  }
  char tag[64];
  size_t i = 0;
  for (; i < locale.heap->length && i < sizeof tag - 1; i++) {
    uint16_t c = locale.heap->text[i];
    if (c == '.' || c == '@') {
      break;
    }
    if (c > 127 || !c) {
      zx_error("invalid number locale");
    }
    tag[i] = c == '_' ? '-' : c >= 'A' && c <= 'Z' ? (char)(c + 32) : (char)c;
  }
  tag[i] = 0;
  if (!strcmp(tag, "hi") || !strcmp(tag, "hi-in") || !strcmp(tag, "en-in")) {
    format.secondary = 2;
  } else if (!strcmp(tag, "de") || !strcmp(tag, "de-de") || !strcmp(tag, "pt") ||
             !strcmp(tag, "pt-br") || !strcmp(tag, "es-py") || !strcmp(tag, "it") ||
             !strcmp(tag, "it-it") || !strcmp(tag, "es") || !strcmp(tag, "es-es")) {
    format.decimal = ",";
    format.group = ".";
    if (!strcmp(tag, "es") || !strcmp(tag, "es-es")) {
      format.min_group = 5;
    }
  } else if (!strcmp(tag, "fr") || !strcmp(tag, "fr-fr")) {
    format.decimal = ",";
    format.group = "\xe2\x80\xaf";
  } else if (strcmp(tag, "en") && strcmp(tag, "en-us") && strcmp(tag, "en-gb") &&
             strcmp(tag, "en-ca") && strcmp(tag, "ja") && strcmp(tag, "ja-jp") &&
             strcmp(tag, "zh") && strcmp(tag, "zh-cn") && strcmp(tag, "es-mx") &&
             !((!n || args[0].type == ZX_VOID || args[0].type == ZX_ARRAY) &&
               (!*tag || !strcmp(tag, "c") || !strcmp(tag, "posix")))) {
    zx_error("unsupported decimal number locale %s", tag);
  }
  if (n < 2 || args[1].type == ZX_VOID) {
    return format;
  }
  if (args[1].type != ZX_OBJECT) {
    zx_error("expected number format options");
  }
  int explicit_max = 0;
  for (size_t k = 0; k < args[1].heap->length; k++) {
    ZxValue key = args[1].heap->keys[k], value = args[1].heap->items[k];
    if (value.type == ZX_VOID || (named(key, "style") && named(value, "decimal"))) {
      continue;
    }
    if (named(key, "useGrouping") && value.type == ZX_BOOLEAN) {
      format.grouping = zx_truth(value);
      format.min_group = 4;
      continue;
    }
    if (named(key, "maximumFractionDigits") || named(key, "minimumFractionDigits")) {
      if (value.type != ZX_NUMBER || !(value.number >= 0 && value.number <= 100)) {
        zx_error("invalid fraction digit count");
      }
      if (named(key, "maximumFractionDigits")) {
        explicit_max = 1;
        format.maximum = (int)value.number;
      } else {
        format.minimum = (int)value.number;
      }
      continue;
    }
    zx_error("unsupported number format option");
  }
  if (format.minimum > format.maximum) {
    if (explicit_max) {
      zx_error("minimumFractionDigits exceeds maximumFractionDigits");
    }
    format.maximum = format.minimum;
  }
  return format;
}

static ZxValue decimal_number(ZxRuntime *r, double number,
                              const DecimalFormat *format) {
  if (isnan(number)) {
    return zx_utf8(r, "NaN");
  }
  if (isinf(number)) {
    return zx_utf8(r, signbit(number) ? "-∞" : "∞");
  }
  char raw[64];
  zx_format_number(fabs(number), raw, sizeof raw);

  /* 309 integer digits, one carry digit, and up to 100 fraction digits. */
  enum { POINT = 310 };

  char digits[POINT + 101] = {0};
  int position = (int)strcspn(raw, ".e");
  const char *exponent = strchr(raw, 'e');
  if (exponent) {
    position += atoi(exponent + 1);
  }
  int at = POINT - position;
  for (const char *p = raw; *p && *p != 'e'; p++) {
    if (*p != '.') {
      if (at < (int)sizeof digits) {
        digits[at] = *p - '0';
      }
      at++;
    }
  }
  int end = POINT + format->maximum;
  if (digits[end] >= 5) {
    for (int k = end - 1; k >= 0 && ++digits[k] == 10; k--) {
      digits[k] = 0;
    }
  }
  while (end > POINT + format->minimum && !digits[end - 1]) {
    end--;
  }
  int first = 0;
  while (first < POINT - 1 && !digits[first]) {
    first++;
  }
  char result[1024];
  size_t used = 0;
  if (signbit(number)) {
    result[used++] = '-';
  }
  for (int k = first; k < end; k++) {
    int remaining = POINT - k;
    if (!remaining) {
      result[used++] = *format->decimal;
    } else if (format->grouping && k != first && remaining >= 3 &&
               POINT - first >= format->min_group &&
               (remaining - 3) % format->secondary == 0) {
      size_t length = strlen(format->group);
      memcpy(result + used, format->group, length);
      used += length;
    }
    result[used++] = (char)('0' + digits[k]);
  }
  return zx_utf8_bytes(r, result, used);
}

static ZxValue localized_text(ZxRuntime *r, ZxValue value, const DecimalFormat *format,
                              const JoinPath *parent) {
  if (big_data(value)) {
    char *digits = big_digits(big_data(value), 10);
    size_t sign = digits[0] == '-', length = strlen(digits) - sign;
    if (length > (SIZE_MAX - 104) / 4) {
      free(digits);
      zx_error("formatted integer is too long");
    }
    char *text = allocate(length * 4 + 104);
    size_t used = 0;
    if (sign) {
      text[used++] = '-';
    }
    for (size_t i = 0; i < length; i++) {
      size_t left = length - i;
      if (format->grouping && i && length >= (size_t)format->min_group && left >= 3 &&
          (left - 3) % format->secondary == 0) {
        size_t width = strlen(format->group);
        memcpy(text + used, format->group, width);
        used += width;
      }
      text[used++] = digits[sign + i];
    }
    if (format->minimum) {
      text[used++] = *format->decimal;
      memset(text + used, '0', format->minimum);
      used += format->minimum;
    }
    ZxValue result = zx_utf8_bytes(r, text, used);
    free(digits);
    free(text);
    return result;
  }
  if (value.type == ZX_NUMBER) {
    return decimal_number(r, value.number, format);
  }
  if (value.type != ZX_ARRAY && !as_view(value)) {
    return value.type == ZX_OBJECT ? zx_utf8(r, "[object Object]") : zx_text(r, value);
  }
  unsigned depth = 0;
  for (const JoinPath *p = parent; p; p = p->parent) {
    if (p->array == value.heap) {
      return zx_utf8(r, "");
    }
    if (++depth > 256) {
      zx_error("array nesting too deep to localize");
    }
  }
  JoinPath path = {value.heap, parent};
  size_t length = sequence_length(value);
  ZxValue parts = heap(r, ZX_ARRAY, length);
  for (size_t i = 0; i < length; i++) {
    ZxValue item = sequence_item(value, i);
    if (item.type != ZX_NULL && item.type != ZX_VOID) {
      parts.heap->items[i] = localized_text(r, item, format, &path);
    }
  }
  return array_join(r, parts, zx_void(), NULL);
}
