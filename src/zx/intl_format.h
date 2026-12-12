/* ICU reports overlapping fields (for example a grouping separator inside
 * the integer) and independent source spans for each endpoint of a range. */
typedef struct {
  const char *type;
  int source;
  int width;
} IntlField;

static const char *intl_field_name(int category, int field, UChar first) {
  static const char *const numeric[] = {
      "integer",           "fraction",         "decimal",   "exponentSeparator",
      "exponentMinusSign", "exponentInteger",  "group",     "currency",
      "percentSign",       "permilleSign",     "minusSign", "unit",
      "compact",           "approximatelySign"};
  if (category == UFIELD_CATEGORY_NUMBER) {
    if (field == UNUM_SIGN_FIELD && first == '+') {
      return "plusSign";
    }
    if (field == UNUM_INTEGER_FIELD && first == 0x221e) {
      return "infinity";
    }
    if (field == UNUM_INTEGER_FIELD && first == 'N') {
      return "nan";
    }
    if (field >= 0 && (size_t)field < sizeof numeric / sizeof *numeric) {
      return numeric[field];
    }
  }
  if (category == UFIELD_CATEGORY_LIST && field == ULISTFMT_ELEMENT_FIELD) {
    return "element";
  }
  if (category == UFIELD_CATEGORY_DATE) {
    switch (field) {
    case UDAT_YEAR_FIELD:
    case UDAT_EXTENDED_YEAR_FIELD:
      return "year";
    case UDAT_MONTH_FIELD:
    case UDAT_STANDALONE_MONTH_FIELD:
      return "month";
    case UDAT_DATE_FIELD:
      return "day";
    case UDAT_ERA_FIELD:
      return "era";
    case UDAT_DAY_OF_WEEK_FIELD:
    case UDAT_STANDALONE_DAY_FIELD:
      return "weekday";
    case UDAT_HOUR_OF_DAY1_FIELD:
    case UDAT_HOUR_OF_DAY0_FIELD:
    case UDAT_HOUR1_FIELD:
    case UDAT_HOUR0_FIELD:
      return "hour";
    case UDAT_MINUTE_FIELD:
      return "minute";
    case UDAT_SECOND_FIELD:
      return "second";
    case UDAT_FRACTIONAL_SECOND_FIELD:
      return "fractionalSecond";
    case UDAT_AM_PM_FIELD:
    case UDAT_FLEXIBLE_DAY_PERIOD_FIELD:
      return "dayPeriod";
    case UDAT_TIMEZONE_FIELD:
    case UDAT_TIMEZONE_GENERIC_FIELD:
    case UDAT_TIMEZONE_RFC_FIELD:
      return "timeZoneName";
    }
  }
  return NULL;
}

static ZxValue intl_formatted(ZxRuntime *r, const UFormattedValue *formatted, int parts,
                              int range, const char *unit, UErrorCode *error) {
  if (U_FAILURE(*error)) {
    return zx_void();
  }
  int32_t length = 0;
  const UChar *text = ICU(ufmtval_getString)(formatted, &length, error);
  if (U_FAILURE(*error)) {
    return zx_void();
  }
  if (!parts) {
    return zx_string(r, text, length);
  }
  IntlField *fields = allocate((size_t)length * sizeof *fields);
  UConstrainedFieldPosition *pos = ICU(ucfpos_open)(error);
  while (U_SUCCESS(*error) && ICU(ufmtval_nextPosition)(formatted, pos, error)) {
    int32_t start = 0, end = 0;
    ICU(ucfpos_getIndexes)(pos, &start, &end, error);
    if (start < 0 || end > length || start >= end) {
      continue;
    }
    int category = ICU(ucfpos_getCategory)(pos, error),
        field = ICU(ucfpos_getField)(pos, error);
    const char *type = intl_field_name(category, field, text[start]);
    for (int32_t i = start; i < end; i++) {
      if (category == UFIELD_CATEGORY_NUMBER_RANGE_SPAN ||
          category == UFIELD_CATEGORY_DATE_INTERVAL_SPAN) {
        fields[i].source = field + 1;
      }
      if (type && (!fields[i].type || fields[i].width > end - start)) {
        fields[i].type = type;
        fields[i].width = end - start;
      }
    }
  }
  ICU(ucfpos_close)(pos);
  ZxValue result = zx_array(r, NULL, 0);
  for (int32_t start = 0; start < length;) {
    int32_t end = start + 1;
    while (end < length && fields[start].source == fields[end].source &&
           fields[start].type == fields[end].type) {
      end++;
    }
    ZxValue part = zx_object(r, NULL, NULL, 0);
    intl_put(r, part, "type",
             zx_utf8(r, fields[start].type ? fields[start].type : "literal"));
    intl_put(r, part, "value", zx_string(r, text + start, end - start));
    if (range) {
      intl_put(r, part, "source",
               zx_utf8(r, fields[start].source == 1   ? "startRange"
                          : fields[start].source == 2 ? "endRange"
                                                      : "shared"));
    }
    if (unit && fields[start].type) {
      intl_put(r, part, "unit", zx_utf8(r, unit));
    }
    zx_set(r, result, zx_number(result.heap->length), part);
    start = end;
  }
  free(fields);
  return result;
}

static int intl_digits(ZxRuntime *r, ZxValue options, const char *name, int initial,
                       int maximum) {
  ZxValue value = intl_option(r, options, name);
  if (value.type == ZX_VOID) {
    return initial;
  }
  if (value.type != ZX_NUMBER || !(value.number >= 0 && value.number <= maximum)) {
    intl_check(r, U_ILLEGAL_ARGUMENT_ERROR);
  }
  return (int)value.number;
}

static ZxValue intl_number(ZxRuntime *r, const char *locale, ZxValue options,
                           const ZxValue *args, size_t n, int parts, int range,
                           UErrorCode *error) {
  char spec[512] = "rounding-mode-half-up";
  ZxValue style = intl_option(r, options, "style"),
          grouping = intl_option(r, options, "useGrouping"),
          notation = intl_option(r, options, "notation");
  int percent = named(style, "percent"), currency = named(style, "currency");
  if (percent) {
    strcat(spec, " percent scale/100");
  }
  if (currency) {
    ZxValue code = intl_option(r, options, "currency");
    if (code.type != ZX_STRING || code.heap->length != 3) {
      property_error(r, "expected an ISO currency code");
    }
    char *name = zx_to_utf8(r, code);
    strcat(spec, " currency/");
    strcat(spec, name);
    free(name);
    if (intl_option_is(r, options, "currencyDisplay", "code")) {
      strcat(spec, " unit-width-iso-code");
    } else if (intl_option_is(r, options, "currencyDisplay", "name")) {
      strcat(spec, " unit-width-full-name");
    }
  }
  if (grouping.type == ZX_BOOLEAN && !zx_truth(grouping)) {
    strcat(spec, " group-off");
  }
  if (named(grouping, "min2")) {
    strcat(spec, " group-min2");
  }
  if (named(notation, "compact")) {
    strcat(spec, intl_option_is(r, options, "compactDisplay", "long")
                     ? " compact-long"
                     : " compact-short");
  }
  if (named(notation, "scientific")) {
    strcat(spec, " scientific");
  }
  if (named(notation, "engineering")) {
    strcat(spec, " engineering");
  }
  int min = intl_digits(r, options, "minimumFractionDigits", -1, 100),
      max = intl_digits(r, options, "maximumFractionDigits", -1, 100);
  if (min >= 0 || max >= 0 || (!currency && !named(notation, "compact"))) {
    if (min < 0) {
      min = 0;
    }
    if (max < 0) {
      max = percent ? min : min > 3 ? min : 3;
    }
    if (max < min) {
      intl_check(r, U_ILLEGAL_ARGUMENT_ERROR);
    }
    if (!max) {
      strcat(spec, " precision-integer");
    } else {
      strcat(spec, " .");
      for (int i = 0; i < max; i++) {
        strcat(spec, i < min ? "0" : "#");
      }
    }
  }
  UChar skeleton[512];
  int length = (int)strlen(spec);
  for (int i = 0; i < length; i++) {
    skeleton[i] = (unsigned char)spec[i];
  }
  ZxValue out = zx_void();
  if (range) {
    UNumberRangeFormatter *fmt =
        ICU(unumrf_openForSkeletonWithCollapseAndIdentityFallback)(
            skeleton, length, UNUM_RANGE_COLLAPSE_AUTO,
            UNUM_IDENTITY_FALLBACK_APPROXIMATELY, locale, NULL, error);
    UFormattedNumberRange *result = ICU(unumrf_openResult)(error);
    if (n < 2) {
      *error = U_ILLEGAL_ARGUMENT_ERROR;
    }
    if (U_SUCCESS(*error)) {
      if (big_data(args[0]) || big_data(args[1])) {
        char *a = zx_to_utf8(r, args[0]), *b = zx_to_utf8(r, args[1]);
        ICU(unumrf_formatDecimalRange)(fmt, a, -1, b, -1, result, error);
        free(a);
        free(b);
      } else {
        ICU(unumrf_formatDoubleRange)(fmt, args[0].number, args[1].number, result,
                                      error);
      }
    }
    out = intl_formatted(r, ICU(unumrf_resultAsValue)(result, error), parts, 1, NULL,
                         error);
    ICU(unumrf_closeResult)(result);
    ICU(unumrf_close)(fmt);
  } else {
    UNumberFormatter *fmt =
        ICU(unumf_openForSkeletonAndLocale)(skeleton, length, locale, error);
    UFormattedNumber *result = ICU(unumf_openResult)(error);
    if (n && big_data(args[0])) {
      char *value = zx_to_utf8(r, args[0]);
      ICU(unumf_formatDecimal)(fmt, value, -1, result, error);
      free(value);
    } else {
      ICU(unumf_formatDouble)(fmt, n ? zx_builtin_number(r, args, 1).number : NAN,
                              result, error);
    }
    out = intl_formatted(r, ICU(unumf_resultAsValue)(result, error), parts, 0, NULL,
                         error);
    ICU(unumf_closeResult)(result);
    ICU(unumf_close)(fmt);
  }
  return out;
}

static double intl_millis(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_VOID) {
    return builtin_call(r, 18, NULL, 0).number;
  }
  double *time = zx_userdata_data(value, &date_class);
  return time ? *time : zx_builtin_number(r, &value, 1).number;
}

static ZxValue intl_date(ZxRuntime *r, const char *locale, ZxValue options,
                         const ZxValue *args, size_t n, int parts, int range,
                         UErrorCode *error) {
  UChar skeleton[80];
  int length = 0;
  static const char *const fields[] = {"weekday", "era",    "year",
                                       "month",   "day",    "hour",
                                       "minute",  "second", "timeZoneName"};
  const char *symbols = "EGyMdjmsz";
  for (int i = 0; i < 9; i++) {
    ZxValue option = intl_option(r, options, fields[i]);
    if (option.type == ZX_VOID) {
      continue;
    }
    int count = named(option, "long")      ? 4
                : named(option, "short")   ? 3
                : named(option, "narrow")  ? 5
                : named(option, "2-digit") ? 2
                                           : 1;
    UChar symbol = symbols[i];
    if (i == 5) {
      ZxValue hour12 = intl_option(r, options, "hour12");
      if (hour12.type != ZX_VOID) {
        symbol = zx_truth(hour12) ? 'h' : 'H';
      }
    }
    for (int j = 0; j < count; j++) {
      skeleton[length++] = symbol;
    }
  }
  if (!length) {
    skeleton[0] = 'y';
    skeleton[1] = 'M';
    skeleton[2] = 'd';
    length = 3;
  }
  ZxValue zone = intl_option(r, options, "timeZone");
  double a = intl_millis(r, n ? args[0] : zx_void()),
         b = range && n > 1 ? intl_millis(r, args[1]) : a;
  if (!isfinite(a) || !isfinite(b)) {
    *error = U_ILLEGAL_ARGUMENT_ERROR;
  }
  UDateIntervalFormat *fmt = ICU(udtitvfmt_open)(
      locale, skeleton, length, zone.type == ZX_STRING ? zone.heap->text : NULL,
      zone.type == ZX_STRING ? (int32_t)zone.heap->length : 0, error);
  UFormattedDateInterval *result = ICU(udtitvfmt_openResult)(error);
  if (U_SUCCESS(*error)) {
    ICU(udtitvfmt_formatToResult)(fmt, a, b, result, error);
  }
  /* CLDR 48, common/main/en_GB.xml, Gregorian intervalFormats. Earlier
   * releases inherited compact numeric date intervals from en_001. Apply
   * the British interval literal only between distinct date endpoint spans,
   * preserving shared date fields, localized digits and collapsed ranges. */
  int british = U_ICU_VERSION_MAJOR_NUM < 78 && range && !strcmp(locale, "en_GB");
  for (int i = 0; i < length; i++) {
    if (!strchr("EGyMd", skeleton[i])) {
      british = 0;
    }
  }
  ZxValue out = intl_formatted(r, ICU(udtitvfmt_resultAsValue)(result, error),
                               parts || british, range, NULL, error);
  if (british && out.type == ZX_ARRAY) {
    ZxValue text = zx_utf8(r, "");
    for (size_t i = 0; i < out.heap->length; i++) {
      ZxValue part = out.heap->items[i];
      if (i > 0 && i + 1 < out.heap->length &&
          named(read_field(r, part, "type"), "literal") &&
          named(read_field(r, part, "source"), "shared") &&
          named(read_field(r, out.heap->items[i - 1], "source"), "startRange") &&
          named(read_field(r, out.heap->items[i + 1], "source"), "endRange")) {
        static const uint16_t separator[] = {0x2009, 0x2013, 0x2009};
        intl_put(r, part, "value", zx_string(r, separator, 3));
      }
      if (!parts) {
        text = zx_binary(r, 0, text, read_field(r, part, "value"));
      }
    }
    if (!parts) {
      out = text;
    }
  }
  ICU(udtitvfmt_closeResult)(result);
  ICU(udtitvfmt_close)(fmt);
  return out;
}

static ZxValue intl_list(ZxRuntime *r, const char *locale, ZxValue options,
                         ZxValue input, int parts, UErrorCode *error) {
  ZxValue type = intl_option(r, options, "type"),
          style = intl_option(r, options, "style");
  if (input.type != ZX_ARRAY) {
    property_error(r, "ListFormat requires a list of strings");
  }
  size_t count = input.heap->length;
  for (size_t i = 0; i < count; i++) {
    if (input.heap->items[i].type != ZX_STRING) {
      property_error(r, "expected a string");
    }
  }
  const UChar **items = allocate(count * sizeof *items);
  int32_t *lengths = allocate(count * sizeof *lengths);
  for (size_t i = 0; i < count; i++) {
    items[i] = input.heap->items[i].heap->text;
    lengths[i] = input.heap->items[i].heap->length;
  }
  UListFormatter *fmt =
      ICU(ulistfmt_openForType)(locale,
                                named(type, "unit")          ? ULISTFMT_TYPE_UNITS
                                : named(type, "disjunction") ? ULISTFMT_TYPE_OR
                                                             : ULISTFMT_TYPE_AND,
                                named(style, "short")    ? ULISTFMT_WIDTH_SHORT
                                : named(style, "narrow") ? ULISTFMT_WIDTH_NARROW
                                                         : ULISTFMT_WIDTH_WIDE,
                                error);
  UFormattedList *result = ICU(ulistfmt_openResult)(error);
  if (U_SUCCESS(*error)) {
    ICU(ulistfmt_formatStringsToResult)(fmt, items, lengths, count, result, error);
  }
  free(items);
  free(lengths);
  ZxValue out = intl_formatted(r, ICU(ulistfmt_resultAsValue)(result, error), parts, 0,
                               NULL, error);
  ICU(ulistfmt_closeResult)(result);
  ICU(ulistfmt_close)(fmt);
  return out;
}

static ZxValue intl_relative(ZxRuntime *r, const char *locale, ZxValue options,
                             const ZxValue *args, size_t n, int parts,
                             UErrorCode *error) {
  static const char *const units[] = {"year", "quarter", "month",  "week",
                                      "day",  "hour",    "minute", "second"};
  int index = -1;
  if (n >= 2) {
    for (int i = 0; i < 8; i++) {
      char plural[16];
      snprintf(plural, sizeof plural, "%ss", units[i]);
      if (named(args[1], units[i]) || named(args[1], plural)) {
        index = i;
      }
    }
  }
  if (index < 0) {
    *error = U_ILLEGAL_ARGUMENT_ERROR;
    return zx_void();
  }
  ZxValue style = intl_option(r, options, "style");
  URelativeDateTimeFormatter *fmt =
      ICU(ureldatefmt_open)(locale, NULL,
                            named(style, "short")    ? UDAT_STYLE_SHORT
                            : named(style, "narrow") ? UDAT_STYLE_NARROW
                                                     : UDAT_STYLE_LONG,
                            UDISPCTX_CAPITALIZATION_NONE, error);
  UFormattedRelativeDateTime *result = ICU(ureldatefmt_openResult)(error);
  if (U_SUCCESS(*error)) {
    if (intl_option_is(r, options, "numeric", "auto")) {
      ICU(ureldatefmt_formatToResult)(fmt, args[0].number, index, result, error);
    } else {
      ICU(ureldatefmt_formatNumericToResult)(fmt, args[0].number, index, result, error);
    }
  }
  ZxValue out = intl_formatted(r, ICU(ureldatefmt_resultAsValue)(result, error), parts,
                               0, units[index], error);
  ICU(ureldatefmt_closeResult)(result);
  ICU(ureldatefmt_close)(fmt);
  return out;
}
