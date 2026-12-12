/* ISO calendar values used by HTML time elements. Duration totals without
 * relativeTo have fixed-length days and cannot include calendar units. */
static int duration_seconds(const char *p, double *seconds, int *calendar) {
  int sign = *p == '-' ? -1 : 1;
  if (*p == '-' || *p == '+') {
    p++;
  }
  if (*p != 'P' && *p != 'p') {
    return 0;
  }
  int time = 0, any = 0, last = -1;
  double total = 0;
  p++;
  while (*p) {
    if (!time && (*p == 'T' || *p == 't')) {
      time = 1;
      if (!*++p) {
        return 0;
      }
    }
    if (!isdigit((unsigned char)*p)) {
      return 0;
    }
    double value = 0;
    do {
      value = value * 10 + (*p++ - '0');
    } while (isdigit((unsigned char)*p));
    int fractional = *p == '.' || *p == ',';
    if (fractional) {
      unsigned digits = 0, scale = 1, fraction = 0;
      p++;
      while (isdigit((unsigned char)*p)) {
        if (++digits > 9) {
          return 0;
        }
        scale *= 10;
        fraction = fraction * 10 + (unsigned)(*p++ - '0');
      }
      if (!digits || !time) {
        return 0;
      }
      value += (double)fraction / scale;
    }
    const char *units = time ? "HMS" : "YMWD";
    const char *unit = *p ? strchr(units, toupper((unsigned char)*p)) : NULL;
    if (!unit || (fractional && p[1])) {
      return 0;
    }
    int index = (int)(unit - units) + (time ? 4 : 0);
    if (index <= last || (index < 3 && value >= 4294967296.0)) {
      return 0;
    }
    if (index < 3 && value != 0) {
      *calendar = 1;
    }
    static const double factors[] = {0, 0, 0, 86400, 3600, 60, 1};
    total += value * factors[index];
    last = index;
    any = 1;
    p++;
  }
  *seconds = sign * total;
  return any && total < 9007199254740992.0;
}

static ZxValue duration_total(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue unit = count ? args[0] : zx_void();
  if (unit.type == ZX_OBJECT) {
    unit = field(r, unit, "unit");
  }
  if (unit.type != ZX_STRING) {
    dom_exception(r, "TypeError", "a duration unit is required");
  }
  if (zx_truth(fn.heap->items[1])) {
    dom_exception(r, "RangeError", "calendar units require a relative date");
  }
  const char *units[] = {"day",         "hour",        "minute",    "second",
                         "millisecond", "microsecond", "nanosecond"};
  const double factors[] = {86400, 3600, 60, 1, 1e-3, 1e-6, 1e-9};
  char name[64];
  member_name(unit, name);
  size_t n = strlen(name);
  if (n && name[n - 1] == 's') {
    name[n - 1] = 0;
  }
  for (size_t i = 0; i < sizeof units / sizeof *units; i++) {
    if (!strcmp(name, units[i])) {
      return zx_number(fn.heap->items[0].number / factors[i]);
    }
  }
  dom_exception(r, "RangeError", "expected a fixed duration unit");
  return zx_void();
}

static ZxValue temporal_from(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  if (!count || args[0].type != ZX_STRING) {
    dom_exception(r, "TypeError", "expected an ISO string");
  }
  char *text = zx_to_utf8(r, args[0]);
  int kind = (int)fn.heap->items[0].number;
  ZxValue result = zx_object(r, NULL, NULL, 0);
  int valid = 0;
  if (!kind) {
    double seconds = 0;
    int calendar = 0;
    valid = duration_seconds(text, &seconds, &calendar);
    ZxValue captures[] = {zx_number(seconds), zx_boolean(calendar)};
    put(r, result, "total", zx_native_closure(r, duration_total, captures, 2));
  } else if (kind == 1) {
    const char *p = !strncmp(text, "--", 2) ? text + 2 : text;
    /* ISO month-days use a leap year for the reference date. */
    char iso[11] = "1972-";
    if (strlen(p) == 5) {
      memcpy(iso + 5, p, 6);
      valid = calendar_value(iso, "date");
    } else if (p == text && calendar_value(text, "date")) {
      p = strchr(p, '-') + 1;
      valid = 1;
    }
    if (valid) {
      put(r, result, "day", zx_number(two_digits(p + 3)));
      char code[] = {'M', p[0], p[1], 0};
      put(r, result, "monthCode", zx_utf8(r, code));
    }
  } else if (strlen(text) == 7 && calendar_value(text, "month")) {
    int year = (int)strtol(text, NULL, 10), month = two_digits(text + 5);
    put(r, result, "year", zx_number(year));
    put(r, result, "month", zx_number(month));
    put(r, result, "daysInMonth", zx_number(iso_month_days((unsigned)year, month)));
    valid = 1;
  }
  free(text);
  if (!valid) {
    dom_exception(r, "RangeError", "invalid ISO value");
  }
  return result;
}

static ZxValue temporal_instant(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  struct timespec now;
  if (clock_gettime(CLOCK_REALTIME, &now)) {
    zx_error("cannot read the UTC clock");
  }
  /* Keep both components integral until the BigInt is constructed. A
   * double cannot represent individual nanoseconds at current Unix dates. */
  const int64_t billion = INT64_C(1000000000);
  int64_t seconds = (int64_t)now.tv_sec;
  if (seconds < INT64_MIN / billion || seconds > (INT64_MAX - now.tv_nsec) / billion) {
    dom_exception(r, "RangeError",
                  "system clock is outside the supported instant range");
  }
  ZxValue instant = zx_object(r, NULL, NULL, 0);
  put(r, instant, "epochNanoseconds",
      zx_bigint_i64(r, seconds * billion + now.tv_nsec));
  put(r, instant, "epochMilliseconds",
      zx_number((double)(seconds * 1000 + now.tv_nsec / 1000000)));
  return instant;
}

static void temporal_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue temporal = zx_object(r, NULL, NULL, 0);
  const char *names[] = {"Duration", "PlainMonthDay", "PlainYearMonth"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue methods = zx_object(r, NULL, NULL, 0), kind = zx_number(i);
    put(r, methods, "from", zx_native_closure(r, temporal_from, &kind, 1));
    put(r, temporal, names[i], methods);
  }
  ZxValue now = zx_object(r, NULL, NULL, 0);
  put(r, now, "instant", zx_native_closure(r, temporal_instant, NULL, 0));
  put(r, temporal, "Now", now);
  put(r, fields, "Temporal", temporal);
}
