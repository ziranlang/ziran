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

static int duration_sign(const TemporalDuration *d) {
  for (int i = 0; i < 10; i++) {
    if (d->fields[i]) {
      return d->fields[i] < 0 ? -1 : 1;
    }
  }
  return 0;
}

static void duration_validate(ZxRuntime *r, const TemporalDuration *d) {
  int sign = duration_sign(d);
  long double seconds = 0;
  for (int i = 0; i < 10; i++) {
    double x = d->fields[i];
    if (!isfinite(x) || x != trunc(x) || x * sign < 0 ||
        (i < 3 && fabs(x) >= 4294967296.0)) {
      temporal_range(r, "invalid Temporal duration component");
    }
    if (i >= 3) {
      seconds += (long double)x * temporal_sizes[i] / NS_SECOND;
    }
  }
  if (fabsl(seconds) >= 9007199254740992.0L) {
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
    d.fields[index] = sign * value;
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

static ZxValue duration_string(ZxRuntime *r, const TemporalDuration *d) {
  int sign = duration_sign(d);
  if (!sign) {
    return zx_utf8(r, "PT0S");
  }
  char text[192];
  size_t used = snprintf(text, sizeof text, "%sP", sign < 0 ? "-" : "");
  const char *units = "YMWDHM";
  for (int i = 0; i < 6; i++) {
    if (i == 4 && (d->fields[4] || d->fields[5] || d->fields[6] || d->fields[7] ||
                   d->fields[8] || d->fields[9])) {
      text[used++] = 'T';
      text[used] = 0;
    }
    if (d->fields[i]) {
      used += snprintf(text + used, sizeof text - used, "%.0f%c", fabs(d->fields[i]),
                       units[i]);
    }
  }
  if (d->fields[6] || d->fields[7] || d->fields[8] || d->fields[9]) {
    ZxValue ns = duration_ns(r, d, 6), billion = zx_bigint_i64(r, NS_SECOND);
    int64_t seconds = (int64_t)big_low64(big_data(big_binary(r, 3, ns, billion)));
    int fraction = (int)big_low64(big_data(big_binary(r, 4, ns, billion)));
    char tail[16];
    temporal_fraction_text(tail, abs(fraction), -1);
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

static ZxValue duration_total(ZxRuntime *r, const TemporalDuration *d,
                              ZxValue options) {
  int direct = options.type == ZX_STRING;
  int unit = temporal_unit(r, direct ? options : temporal_option(r, options, "unit"));
  ZxValue relative = direct ? zx_void() : temporal_option(r, options, "relativeTo");
  if (relative.type == ZX_VOID &&
      (unit < 3 || d->fields[0] || d->fields[1] || d->fields[2])) {
    temporal_range(r, "calendar units require relativeTo");
  }
  IsoDate start = {1970, 1, 1}, end = start;
  if (relative.type != ZX_VOID) {
    start = temporal_from_iso(r, T_DATE, relative).date;
    end = iso_add_months(r, start, (int64_t)d->fields[0] * 12 + (int64_t)d->fields[1]);
  }
  ZxValue nanos = duration_ns(r, d, 2);
  int days = iso_day(end) - iso_day(start);
  if (days) {
    nanos =
        big_binary(r, 0, nanos,
                   big_binary(r, 2, zx_bigint_i64(r, days), zx_bigint_i64(r, NS_DAY)));
  }
  char *decimal = big_digits(big_data(nanos), 10);
  // A decimal exponent scales seconds and their subdivisions before the
  // single correctly rounded conversion to Number, even above 2^53.
  if (unit >= 6) {
    char scaled[64];
    snprintf(scaled, sizeof scaled, "%se-%d", decimal, 3 * (9 - unit));
    free(decimal);
    return zx_number(strtod(scaled, NULL));
  }
  long double ns = strtold(decimal, NULL);
  free(decimal);
  if (unit >= 2) {
    return zx_number((double)(ns / temporal_sizes[unit]));
  }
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
  int next = iso_day(iso_add_months(r, start, (whole + sign) * step)) - iso_day(start);
  long double remainder = ns - (long double)anchor * NS_DAY;
  return zx_number(
      (double)(whole + remainder / ((long double)abs(next - anchor) * NS_DAY)));
}
