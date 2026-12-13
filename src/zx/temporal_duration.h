/* Duration balances the time fields only. Retain the calendar components for
 * serialization and for totals relative to a particular ISO calendar date. */
typedef struct {
  double fields[10];
} TemporalDuration;

static const char *const duration_fields[] = {
    "years",   "months",  "weeks",        "days",         "hours",
    "minutes", "seconds", "milliseconds", "microseconds", "nanoseconds"};
static const int64_t temporal_sizes[] = {
    0, 0, 7 * NS_DAY, NS_DAY, NS_HOUR, NS_MINUTE, NS_SECOND, 1000000, 1000, 1};

static int temporal_unit(ZxRuntime *r, ZxValue name) {
  char text[32];
  temporal_ascii(r, name, text, sizeof text);
  size_t n = strlen(text);
  for (int i = 0; i < 10; i++) {
    const char *plural = duration_fields[i];
    if (!strcmp(plural, text) ||
        (strlen(plural) == n + 1 && !strncmp(plural, text, n))) {
      return i;
    }
  }
  temporal_range(r, "unknown Temporal unit");
}

static int temporal_required_unit(ZxRuntime *r, ZxValue options, const char *key) {
  ZxValue name = options.type == ZX_STRING ? options : temporal_option(r, options, key);
  if (options.type != ZX_VOID && name.type == ZX_VOID) {
    temporal_range(r, "missing required Temporal unit");
  }
  return temporal_unit(r, name);
}

static int duration_sign(const TemporalDuration *d) {
  for (int i = 0; i < 10; i++) {
    if (d->fields[i]) {
      return d->fields[i] < 0 ? -1 : 1;
    }
  }
  return 0;
}

/* Construct the integer first. Converting each contribution to a double
 * separately would round twice for large durations with subsecond fields. */
static ZxValue duration_ns(ZxRuntime *r, const TemporalDuration *d, int first) {
  ZxValue total = zx_bigint_i64(r, 0);
  for (int i = first; i < 10; i++) {
    if (!d->fields[i]) {
      continue;
    }
    ZxValue amount = big_convert(r, zx_number(d->fields[i]));
    ZxValue scale = zx_bigint_i64(r, temporal_sizes[i]);
    total = big_binary(r, 0, total, big_binary(r, 2, amount, scale));
  }
  return total;
}

static void duration_validate(ZxRuntime *r, const TemporalDuration *d) {
  int sign = duration_sign(d);
  for (int i = 0; i < 10; i++) {
    double x = d->fields[i];
    if (!isfinite(x) || x != trunc(x) || x * sign < 0 ||
        (i < 3 && fabs(x) >= 4294967296.0)) {
      temporal_range(r, "invalid Temporal duration component");
    }
  }
  // The exclusive upper bound is 2^53 seconds, including subsecond fields.
  ZxValue limit =
      big_binary(r, 2, zx_bigint_i64(r, INT64_C(1) << 53), zx_bigint_i64(r, NS_SECOND));
  if (big_magnitude(big_data(duration_ns(r, d, 3)), big_data(limit)) >= 0) {
    temporal_range(r, "duration exceeds the supported time range");
  }
}

static TemporalDuration duration_parse(ZxRuntime *r, const char *p) {
  TemporalDuration d = {0};
  int sign = *p == '-' ? -1 : 1;
  if (*p == '-' || *p == '+') {
    p++;
  }
  if (*p != 'P' && *p != 'p') {
    temporal_range(r, "expected an ISO duration");
  }
  p++;
  int time = 0, last = -1;
  while (*p) {
    if (!time && (*p == 'T' || *p == 't')) {
      time = 1;
      p++;
    }
    if (*p < '0' || *p > '9') {
      temporal_range(r, "invalid ISO duration");
    }
    double value = 0;
    do {
      value = value * 10 + (*p++ - '0');
    } while (*p >= '0' && *p <= '9');
    int fractional = *p == '.' || *p == ',';
    int64_t fraction = iso_fraction(r, &p);
    const char *letters = time ? "HMS" : "YMWD";
    const char *unit =
        *p ? strchr(letters, *p >= 'a' && *p <= 'z' ? *p - 'a' + 'A' : *p) : NULL;
    if (!unit || (fractional && (!time || p[1]))) {
      temporal_range(r, "invalid duration unit");
    }
    int index = (int)(unit - letters) + (time ? 4 : 0);
    if (index <= last) {
      temporal_range(r, "duration fields out of order");
    }
    d.fields[index] = value ? sign * value : 0;
    int64_t nanos = fraction * (temporal_sizes[index] / NS_SECOND);
    for (int i = index + 1; nanos && i < 10; i++) {
      d.fields[i] = sign * (nanos / temporal_sizes[i]);
      nanos %= temporal_sizes[i];
    }
    last = index;
    p++;
  }
  if (last < 0) {
    temporal_range(r, "empty ISO duration");
  }
  duration_validate(r, &d);
  return d;
}

static TemporalDuration duration_fields_from(ZxRuntime *r, ZxValue value,
                                             TemporalDuration d) {
  if (!proxy_object(value)) {
    property_error(r, "expected a duration property bag");
  }
  /* ToTemporalPartialDurationRecord gets properties in alphabetical order. */
  static const int order[] = {3, 4, 8, 7, 5, 1, 9, 6, 2, 0};
  int supplied = 0;
  for (int j = 0; j < 10; j++) {
    int i = order[j];
    ZxValue v = read_field(r, value, duration_fields[i]);
    if (v.type != ZX_VOID) {
      d.fields[i] = property_number(r, v) + 0.0;
      supplied = 1;
    }
  }
  if (!supplied) {
    property_error(r, "duration fields are required");
  }
  duration_validate(r, &d);
  return d;
}

static TemporalDuration duration_from(ZxRuntime *r, ZxValue value) {
  if (temporal_kind(value) == T_DURATION) {
    return *(TemporalDuration *)value.heap->data;
  }
  if (value.type == ZX_STRING) {
    char text[512];
    return duration_parse(r, temporal_ascii(r, value, text, sizeof text));
  }
  return duration_fields_from(r, value, (TemporalDuration){0});
}

static int duration_largest(const TemporalDuration *d) {
  for (int i = 0; i < 9; i++) {
    if (d->fields[i]) {
      return i;
    }
  }
  return 9;
}

/* Split the exact total before converting the largest field to Number. This
 * keeps the remainder exact even when the quotient is greater than 2^53. */
static TemporalDuration duration_balance(ZxRuntime *r, ZxValue ns, int largest) {
  TemporalDuration result = {0};
  ZxValue unit = zx_bigint_i64(r, temporal_sizes[largest]);
  ZxValue whole = big_binary(r, 3, ns, unit);
  char *decimal = big_digits(big_data(whole), 10);
  result.fields[largest] = strtod(decimal, NULL);
  free(decimal);
  int64_t rem = (int64_t)big_low64(big_data(big_binary(r, 4, ns, unit)));
  for (int i = largest + 1; i < 10; i++) {
    result.fields[i] = (double)(rem / temporal_sizes[i]);
    rem %= temporal_sizes[i];
  }
  return result;
}

static TemporalDuration duration_add(ZxRuntime *r, const TemporalDuration *a,
                                     const TemporalDuration *b, int subtract) {
  int largest = duration_largest(a), other = duration_largest(b);
  if (other < largest) {
    largest = other;
  }
  if (largest < 3) {
    temporal_range(r, "cannot add calendar durations without a relative date");
  }
  ZxValue ns =
      big_binary(r, subtract ? 1 : 0, duration_ns(r, a, 3), duration_ns(r, b, 3));
  TemporalDuration d = duration_balance(r, ns, largest);
  duration_validate(r, &d);
  return d;
}

/* Round a signed duration away from or toward zero. Wall-clock rounding
 * uses the same tie rules on a nonnegative count from midnight. */
static int temporal_round_up(ZxRuntime *r, ZxValue mode, int negative, int odd,
                             int64_t remainder, int64_t step) {
  if (named(mode, "ceil")) {
    return !negative;
  }
  if (named(mode, "floor")) {
    return negative;
  }
  if (named(mode, "expand")) {
    return 1;
  }
  if (named(mode, "trunc")) {
    return 0;
  }
  int tie;
  if (named(mode, "halfExpand")) {
    tie = 1;
  } else if (named(mode, "halfTrunc")) {
    tie = 0;
  } else if (named(mode, "halfCeil")) {
    tie = !negative;
  } else if (named(mode, "halfFloor")) {
    tie = negative;
  } else if (named(mode, "halfEven")) {
    tie = odd;
  } else {
    temporal_range(r, "invalid roundingMode");
  }
  return remainder > step - remainder || (remainder == step - remainder && tie);
}

static ZxValue duration_round_ns(ZxRuntime *r, ZxValue ns, int64_t step, ZxValue mode) {
  ZxValue size = zx_bigint_i64(r, step);
  int64_t rem = (int64_t)big_low64(big_data(big_binary(r, 4, ns, size)));
  int odd = big_low64(big_data(big_binary(r, 3, ns, size))) & 1;
  int up = temporal_round_up(r, mode, rem < 0, odd, llabs(rem), step);
  int64_t delta = (up && rem ? (rem < 0 ? -step : step) : 0) - rem;
  return delta ? big_binary(r, 0, ns, zx_bigint_i64(r, delta)) : ns;
}

static void temporal_fraction_text(char *out, int ns, int digits) {
  *out = 0;
  if (digits == 0 || (digits < 0 && !ns)) {
    return;
  }
  snprintf(out, 16, ".%09d", ns);
  if (digits >= 0) {
    out[digits + 1] = 0;
  } else {
    size_t end = strlen(out);
    while (end && out[end - 1] == '0') {
      out[--end] = 0;
    }
  }
}

static ZxValue duration_string(ZxRuntime *r, const TemporalDuration *d, int digits,
                               int64_t step, ZxValue mode) {
  TemporalDuration balanced;
  if (step > 1) {
    int largest = duration_largest(d);
    if (largest < 3) {
      largest = 3;
    }
    if (largest > 6) {
      largest = 6;
    }
    ZxValue rounded = duration_round_ns(r, duration_ns(r, d, 3), step, mode);
    balanced = duration_balance(r, rounded, largest);
    for (int i = 0; i < 3; i++) {
      balanced.fields[i] = d->fields[i];
    }
    duration_validate(r, &balanced);
    d = &balanced;
  }
  int sign = duration_sign(d);
  int show_seconds = !sign || digits >= 0 || d->fields[6] || d->fields[7] ||
                     d->fields[8] || d->fields[9];
  char text[192];
  size_t used = snprintf(text, sizeof text, "%sP", sign < 0 ? "-" : "");
  const char *units = "YMWDHM";
  for (int i = 0; i < 6; i++) {
    if (i == 4 && (d->fields[4] || d->fields[5] || show_seconds)) {
      text[used++] = 'T';
      text[used] = 0;
    }
    if (d->fields[i]) {
      used += snprintf(text + used, sizeof text - used, "%.0f%c", fabs(d->fields[i]),
                       units[i]);
    }
  }
  if (show_seconds) {
    ZxValue ns = duration_ns(r, d, 6), billion = zx_bigint_i64(r, NS_SECOND);
    int64_t seconds = (int64_t)big_low64(big_data(big_binary(r, 3, ns, billion)));
    int fraction = (int)big_low64(big_data(big_binary(r, 4, ns, billion)));
    char tail[16];
    temporal_fraction_text(tail, abs(fraction), digits);
    snprintf(text + used, sizeof text - used, "%lld%sS", (long long)(sign * seconds),
             tail);
  }
  return zx_utf8(r, text);
}

static IsoDate iso_add_months(ZxRuntime *r, IsoDate start, int64_t months) {
  int64_t index = start.year * 12 + start.month - 1 + months;
  int64_t year = index / 12 - (index % 12 < 0);
  if (year < -271821 || year > 275760) {
    temporal_range(r, "duration outside the date range");
  }
  int month = (int)(index - year * 12 + 1), last = iso_days((int)year, month);
  IsoDate date = {(int)year, month, start.day < last ? start.day : last};
  iso_validate(r, date);
  return date;
}

typedef struct {
  IsoTime start;
  int present, zoned;
} DurationRelative;

static DurationRelative duration_relative(ZxRuntime *r, ZxValue options) {
  DurationRelative result = {.start = {.date = {1970, 1, 1}}};
  ZxValue value = temporal_option(r, options, "relativeTo");
  if (value.type == ZX_VOID) {
    return result;
  }
  result.present = 1;
  int kind = temporal_kind(value);
  if (value.type == ZX_STRING) {
    char text[1024];
    const char *p = strchr(temporal_ascii(r, value, text, sizeof text), '[');
    result.zoned = p && p[strcspn(p, "=]")] == ']';
    result.start = iso_parse(r, text, result.zoned ? T_ZONED : T_DATE, zx_void());
  } else if (kind == T_ZONED || kind == T_DATE || kind == T_DATETIME) {
    result.zoned = kind == T_ZONED;
    result.start = temporal_from_iso(r, result.zoned ? T_ZONED : T_DATE, value);
  } else {
    result.start = temporal_bag(r, T_RELATIVE, value, zx_void(), NULL, &result.zoned);
  }
  return result;
}

static ZxValue duration_day_ns(ZxRuntime *r, int days) {
  return big_binary(r, 2, zx_bigint_i64(r, days), zx_bigint_i64(r, NS_DAY));
}

/* Resolve calendar units against the original date. Keep the time part as
 * integer nanoseconds so the last tick at either epoch limit stays exact. */
static ZxValue duration_relative_ns(ZxRuntime *r, const TemporalDuration *d,
                                    DurationRelative relative, int unit) {
  if (!relative.present) {
    if (unit < 3 || duration_largest(d) < 3) {
      temporal_range(r, "calendar units require relativeTo");
    }
    return duration_ns(r, d, 3);
  }
  IsoTime start = relative.start, end = start;
  int sign = duration_sign(d);
  if (!relative.zoned && sign && unit >= 0 && iso_day(start.date) == -100000001) {
    temporal_range(r, "relative date-time outside the Temporal range");
  }
  end.date =
      iso_add_months(r, start.date, (int64_t)d->fields[0] * 12 + (int64_t)d->fields[1]);
  ZxValue ns = duration_ns(r, d, 2);
  int days = iso_day(end.date) - iso_day(start.date);
  if (days) {
    ns = big_binary(r, 0, ns, duration_day_ns(r, days));
  }
  if (relative.zoned || duration_largest(d) < 3 || (unit >= 0 && unit < 3)) {
    ZxValue day = zx_bigint_i64(r, NS_DAY);
    int64_t whole = (int64_t)big_low64(big_data(big_binary(r, 3, ns, day)));
    int64_t rem = (int64_t)big_low64(big_data(big_binary(r, 4, ns, day)));
    end.date = iso_date(r, iso_day(start.date) + whole);
    iso_shift(r, &end, rem);
    if (relative.zoned) {
      iso_utc(r, end);
      /* A fractional calendar day is measured between adjacent local
       * times, even when the remaining time is zero. */
      if (unit >= 0 && unit <= 3) {
        IsoTime boundary = start;
        boundary.date = iso_date(r, iso_day(start.date) + whole + (sign < 0 ? -1 : 1));
        iso_utc(r, boundary);
      }
    }
  }
  return ns;
}

static int duration_compare(ZxRuntime *r, const TemporalDuration *a,
                            const TemporalDuration *b, ZxValue options) {
  DurationRelative relative = duration_relative(r, options);
  int i = 0;
  while (i < 10 && a->fields[i] == b->fields[i]) {
    i++;
  }
  if (i == 10) {
    return 0;
  }
  /* Time-only differences need no date arithmetic, even when relativeTo
   * is the last nanosecond of the instant range. */
  if (duration_largest(a) > 3 && duration_largest(b) > 3) {
    relative.present = 0;
  }
  if (!relative.present && (duration_largest(a) < 3 || duration_largest(b) < 3)) {
    temporal_range(r, "calendar units require relativeTo");
  }
  int unit = relative.present ? -1 : 3;
  ZxValue left = duration_relative_ns(r, a, relative, unit);
  ZxValue right = duration_relative_ns(r, b, relative, unit);
  return big_compare(big_data(left), big_data(right));
}

/* Splitting an integer into a quotient and a decimal remainder avoids
 * double rounding the division in extended precision. The divisor is at
 * most a week in nanoseconds, so multiplying the remainder by ten fits. */
static double duration_divide(ZxRuntime *r, ZxValue ns, int64_t divisor) {
  ZxValue scale = zx_bigint_i64(r, divisor);
  ZxValue quotient = big_binary(r, 3, ns, scale);
  int64_t remainder = llabs((int64_t)big_low64(big_data(big_binary(r, 4, ns, scale))));
  char *whole = big_digits(big_data(quotient), 10);
  char text[128];
  size_t used =
      snprintf(text, sizeof text, "%s%s.",
               big_data(ns)->negative && !big_data(quotient)->n ? "-" : "", whole);
  free(whole);
  while (remainder && used + 1 < sizeof text) {
    remainder *= 10;
    text[used++] = '0' + remainder / divisor;
    remainder %= divisor;
  }
  text[used] = 0;
  return strtod(text, NULL);
}

static ZxValue duration_total(ZxRuntime *r, const TemporalDuration *d,
                              ZxValue options) {
  DurationRelative relative =
      duration_relative(r, options.type == ZX_STRING ? zx_void() : options);
  int unit = temporal_required_unit(r, options, "unit");
  ZxValue nanos = duration_relative_ns(r, d, relative, unit);
  if (unit >= 2) {
    return zx_number(duration_divide(r, nanos, temporal_sizes[unit]));
  }
  IsoDate start = relative.start.date;
  char *decimal = big_digits(big_data(nanos), 10);
  long double ns = strtold(decimal, NULL);
  free(decimal);
  int sign = duration_sign(d);
  if (!sign) {
    return zx_number(0);
  }
  IsoDate destination = iso_date(r, iso_day(start) + (int64_t)(ns / NS_DAY));
  int step = unit == 0 ? 12 : 1;
  int whole =
      ((destination.year - start.year) * 12 + destination.month - start.month) / step;
  int anchor = iso_day(iso_add_months(r, start, whole * step)) - iso_day(start);
  if (sign * (ns - (long double)anchor * NS_DAY) < 0) {
    whole -= sign;
    anchor = iso_day(iso_add_months(r, start, whole * step)) - iso_day(start);
  }
  if (ns == (long double)anchor * NS_DAY) {
    return zx_number(whole);
  }
  int next = iso_day(iso_add_months(r, start, (whole + sign) * step)) - iso_day(start);
  long double remainder = ns - (long double)anchor * NS_DAY;
  return zx_number(
      (double)(whole + remainder / ((long double)abs(next - anchor) * NS_DAY)));
}
