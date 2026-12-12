/* Temporal is a language intrinsic. Native programs, the interpreter and the
 * DOM window all use the same per-runtime constructors and prototypes. */
enum {
  T_DATE,
  T_TIME,
  T_DATETIME,
  T_MONTH_DAY,
  T_YEAR_MONTH,
  T_INSTANT,
  T_ZONED,
  T_DURATION,
  T_ZONE_ID
};

static const ZxClass temporal_classes[] = {
    {"Temporal.PlainDate", free, NULL},      {"Temporal.PlainTime", free, NULL},
    {"Temporal.PlainDateTime", free, NULL},  {"Temporal.PlainMonthDay", free, NULL},
    {"Temporal.PlainYearMonth", free, NULL}, {"Temporal.Instant", free, NULL},
    {"Temporal.ZonedDateTime", free, NULL},  {"Temporal.Duration", free, NULL}};
static const char *const temporal_clock_fields[] = {
    "hour", "minute", "second", "millisecond", "microsecond", "nanosecond"};
static const int temporal_limits[] = {24, 60, 60, 1000, 1000, 1000};

#include "temporal_iso.h"
static IsoTime temporal_from_iso(ZxRuntime *, int, ZxValue);
#include "temporal_duration.h"

static int temporal_kind(ZxValue value) {
  if (value.type == ZX_USERDATA) {
    for (int i = 0; i < T_ZONE_ID; i++) {
      if (value.heap->userdata_class == &temporal_classes[i]) {
        return i;
      }
    }
  }
  return -1;
}

static ZxValue temporal_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue temporal_create(ZxRuntime *r, int kind, const void *source) {
  size_t bytes = kind == T_DURATION ? sizeof(TemporalDuration) : sizeof(IsoTime);
  void *data = allocate(bytes);
  memcpy(data, source, bytes);
  return zx_userdata(r, &temporal_classes[kind], data,
                     zx_native_closure(r, temporal_access, NULL, 0));
}

static ZxValue temporal_from_milliseconds(ZxRuntime *r, int64_t ms) {
  // Date.toTemporalInstant can be the first Temporal operation in a program.
  temporal_namespace(r);
  int64_t days = ms / 86400000;
  IsoTime t = {.date = iso_date(r, days), .utc = 1};
  iso_shift(r, &t, (ms % 86400000) * 1000000);
  return temporal_create(r, T_INSTANT, &t);
}

static void temporal_calendar(ZxRuntime *r, ZxValue calendar, int allow_date) {
  if (calendar.type == ZX_VOID || named(calendar, "iso8601")) {
    return;
  }
  if (!allow_date) {
    temporal_range(r, "only the ISO 8601 calendar is supported");
  }
  char text[512];
  const char *s = temporal_ascii(r, calendar, text, sizeof text);
  size_t n = strcspn(s, "[");
  int kind = n == 5 ? T_MONTH_DAY : n == 7 ? T_YEAR_MONTH : T_DATE;
  iso_parse(r, s, kind);
}

static int64_t temporal_clock(ZxRuntime *r, const ZxValue *args, size_t n) {
  int64_t time = 0;
  for (size_t i = 0; i < n && i < 6; i++) {
    if (args[i].type != ZX_VOID) {
      time +=
          temporal_int(r, args[i], 0, temporal_limits[i] - 1) * temporal_sizes[i + 4];
    }
  }
  return time;
}

static IsoTime temporal_from_iso(ZxRuntime *r, int kind, ZxValue value) {
  int source = temporal_kind(value);
  if (source == kind) {
    return *(IsoTime *)value.heap->data;
  }
  if (source == T_ZONED && kind == T_INSTANT) {
    return iso_utc(r, *(IsoTime *)value.heap->data);
  }
  if (value.type == ZX_STRING) {
    char text[1024];
    return iso_parse(r, temporal_ascii(r, value, text, sizeof text), kind);
  }
  if (kind == T_INSTANT || (value.type != ZX_OBJECT && source < 0)) {
    property_error(r, "expected an ISO string or Temporal property bag");
  }
  IsoTime t = {.date = {1972, 1, 1}};
  if (kind != T_TIME) {
    temporal_calendar(r, read_field(r, value, "calendar"), 1);
    ZxValue year = read_field(r, value, "year"), month = read_field(r, value, "month"),
            code = read_field(r, value, "monthCode"), day = read_field(r, value, "day");
    if (kind != T_MONTH_DAY && year.type == ZX_VOID) {
      property_error(r, "year is required");
    }
    if (kind != T_YEAR_MONTH && day.type == ZX_VOID) {
      property_error(r, "day is required");
    }
    if (year.type != ZX_VOID) {
      t.date.year = temporal_int(r, year, -271821, 275760);
    }
    if (month.type != ZX_VOID) {
      t.date.month = temporal_int(r, month, 1, 12);
    } else if (code.type == ZX_VOID) {
      property_error(r, "month or monthCode is required");
    }
    if (code.type != ZX_VOID) {
      char buffer[8];
      const char *p = temporal_ascii(r, code, buffer, sizeof buffer);
      if (*p++ != 'M') {
        temporal_range(r, "invalid ISO month code");
      }
      int m = date_digits(&p, 2);
      if (*p || m < 1 || m > 12 || (month.type != ZX_VOID && m != t.date.month)) {
        temporal_range(r, "invalid ISO month code");
      }
      t.date.month = m;
    }
    if (kind != T_YEAR_MONTH) {
      t.date.day = temporal_int(r, day, 1, 31);
    }
    iso_validate(r, t.date);
    if (kind == T_MONTH_DAY) {
      t.date.year = 1972;
    }
  }
  if (kind == T_TIME || kind == T_DATETIME || kind == T_ZONED) {
    ZxValue clock[6];
    int supplied = 0;
    for (int i = 0; i < 6; i++) {
      clock[i] = read_field(r, value, temporal_clock_fields[i]);
      supplied |= clock[i].type != ZX_VOID;
    }
    if (!supplied && kind == T_TIME) {
      property_error(r, "time fields are required");
    }
    t.time = temporal_clock(r, clock, 6);
  }
  if (kind == T_ZONED) {
    iso_set_zone(r, &t, read_field(r, value, "timeZone"));
    iso_utc(r, t);
  }
  return t;
}

static ZxValue temporal_arg(const ZxValue *args, size_t n, size_t i) {
  return i < n ? args[i] : zx_void();
}

static ZxValue temporal_construct(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  int kind = (int)fn.heap->items[0].number;
  if (kind == T_DURATION) {
    TemporalDuration d = {0};
    for (size_t i = 0; i < n && i < 10; i++) {
      if (args[i].type != ZX_VOID) {
        d.fields[i] = zx_builtin_number(r, &args[i], 1).number + 0.0;
      }
    }
    duration_validate(r, &d);
    return temporal_create(r, kind, &d);
  }
  IsoTime t = {.date = {1972, 1, 1}};
  if (kind == T_INSTANT || kind == T_ZONED) {
    t = iso_instant(r, temporal_arg(args, n, 0));
    if (kind == T_ZONED) {
      temporal_calendar(r, temporal_arg(args, n, 2), 0);
      iso_set_zone(r, &t, temporal_arg(args, n, 1));
      iso_shift(r, &t, t.offset * NS_MINUTE);
    }
  } else if (kind == T_TIME) {
    t.time = temporal_clock(r, args, n);
  } else {
    int md = kind == T_MONTH_DAY, ym = kind == T_YEAR_MONTH;
    if (n < (md || ym ? 2U : 3U)) {
      property_error(r, "missing date fields");
    }
    ZxValue reference = temporal_arg(args, n, 3);
    if (!md || reference.type != ZX_VOID) {
      t.date.year = temporal_int(r, md ? reference : args[0], -271821, 275760);
    }
    t.date.month = temporal_int(r, args[md ? 0 : 1], 1, 12);
    if (!ym || reference.type != ZX_VOID) {
      t.date.day = temporal_int(r, ym ? reference : args[md ? 1 : 2], 1, 31);
    }
    iso_validate(r, t.date);
    if (kind == T_DATETIME) {
      t.time = temporal_clock(r, args + 3, n - 3);
    }
    temporal_calendar(r,
                      temporal_arg(args, n,
                                   kind == T_DATETIME ? 9
                                   : md || ym         ? 2
                                                      : 3),
                      0);
  }
  return temporal_create(r, kind, &t);
}

static int temporal_compare(IsoTime a, IsoTime b) {
  int days = iso_day(a.date) - iso_day(b.date);
  if (days) {
    return days < 0 ? -1 : 1;
  }
  return (a.time > b.time) - (a.time < b.time);
}

static ZxValue temporal_static(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  int kind = (int)fn.heap->items[0].number;
  ZxValue method = fn.heap->items[1], first = temporal_arg(args, n, 0);
  if (named(method, "@@hasInstance")) {
    return zx_boolean(temporal_kind(first) == kind);
  }
  if (named(method, "fromEpochNanoseconds")) {
    IsoTime t = iso_instant(r, first);
    return temporal_create(r, T_INSTANT, &t);
  }
  if (named(method, "fromEpochMilliseconds")) {
    if (first.type != ZX_NUMBER || !isfinite(first.number) ||
        trunc(first.number) != first.number ||
        fabs(first.number) > 8640000000000000.0) {
      temporal_range(r, "invalid epoch milliseconds");
    }
    return temporal_from_milliseconds(r, (int64_t)first.number);
  }
  if (kind == T_DURATION) {
    TemporalDuration d = {0};
    if (temporal_kind(first) == kind) {
      d = *(TemporalDuration *)first.heap->data;
    } else if (first.type == ZX_STRING) {
      char text[512];
      d = duration_parse(r, temporal_ascii(r, first, text, sizeof text));
    } else {
      if (first.type != ZX_OBJECT) {
        property_error(r, "expected a duration");
      }
      int supplied = 0;
      for (int i = 0; i < 10; i++) {
        ZxValue v = read_field(r, first, duration_fields[i]);
        if (v.type != ZX_VOID) {
          d.fields[i] = zx_builtin_number(r, &v, 1).number + 0.0;
          supplied = 1;
        }
      }
      if (!supplied) {
        property_error(r, "duration fields are required");
      }
      duration_validate(r, &d);
    }
    return temporal_create(r, kind, &d);
  }
  IsoTime a = temporal_from_iso(r, kind, first);
  if (named(method, "compare")) {
    IsoTime b = temporal_from_iso(r, kind, temporal_arg(args, n, 1));
    if (kind == T_ZONED) {
      a = iso_utc(r, a);
      b = iso_utc(r, b);
    }
    return zx_number(temporal_compare(a, b));
  }
  return temporal_create(r, kind, &a);
}

/* RoundTemporalInstant uses the positive rounding mode even before 1970.
 * For halfEven, instants count units from the epoch and wall clocks count
 * from local midnight. The day count matters for an odd number of steps. */
static void temporal_round(ZxRuntime *r, int kind, IsoTime *t, int64_t step,
                           ZxValue mode, int nearest) {
  if (mode.type == ZX_VOID) {
    mode = zx_utf8(r, nearest ? "halfExpand" : "trunc");
  }
  int64_t lower = t->time / step, rem = t->time % step;
  int up;
  if (named(mode, "ceil") || named(mode, "expand")) {
    up = 1;
  } else if (named(mode, "floor") || named(mode, "trunc")) {
    up = 0;
  } else {
    int tie;
    if (named(mode, "halfExpand") || named(mode, "halfCeil")) {
      tie = 1;
    } else if (named(mode, "halfTrunc") || named(mode, "halfFloor")) {
      tie = 0;
    } else if (named(mode, "halfEven")) {
      int days = kind == T_INSTANT ? iso_day(t->date) : 0;
      tie = (lower + (NS_DAY / step % 2) * days) & 1;
    } else {
      temporal_range(r, "invalid roundingMode");
    }
    up = 2 * rem > step || (2 * rem == step && tie);
  }
  if (!rem) {
    return;
  }
  int64_t delta = (up ? step : 0) - rem;
  if (kind == T_TIME) {
    t->time = (t->time + delta) % NS_DAY;
  } else {
    iso_shift(r, t, delta);
  }
  if (kind == T_ZONED || kind == T_INSTANT) {
    iso_utc(r, *t);
  }
}

static ZxValue temporal_string(ZxRuntime *r, ZxValue value, ZxValue options) {
  int kind = temporal_kind(value);
  if (kind == T_DURATION) {
    return duration_string(r, value.heap->data);
  }
  IsoTime t = *(IsoTime *)value.heap->data;
  int digits = -1, minute = 0, explicit_zone = 0;
  if (kind == T_TIME || kind == T_DATETIME || kind == T_ZONED || kind == T_INSTANT) {
    ZxValue unit = temporal_option(r, options, "smallestUnit"),
            fraction = temporal_option(r, options, "fractionalSecondDigits");
    int64_t step = 1;
    if (unit.type != ZX_VOID) {
      int index = temporal_unit(r, unit);
      if (index < 5) {
        temporal_range(r, "invalid smallestUnit for toString");
      }
      minute = index == 5;
      digits = (index - 6) * 3;
      step = temporal_sizes[index];
    } else if (fraction.type != ZX_VOID && !named(fraction, "auto")) {
      digits = temporal_int(r, fraction, 0, 9);
      for (int i = digits; i < 9; i++) {
        step *= 10;
      }
    }
    temporal_round(r, kind, &t, step, temporal_option(r, options, "roundingMode"), 0);
    if (kind == T_INSTANT) {
      ZxValue zone = temporal_option(r, options, "timeZone");
      if (zone.type != ZX_VOID) {
        iso_set_zone(r, &t, zone);
        iso_shift(r, &t, t.offset * NS_MINUTE);
        explicit_zone = 1;
      }
    }
  }
  char out[112] = {0};
  size_t len = 0;
  if (kind != T_TIME) {
    if (kind != T_MONTH_DAY) {
      int y = t.date.year;
      len = snprintf(out, sizeof out, y < 0 || y > 9999 ? "%+07d-" : "%04d-", y);
    }
    len += snprintf(out + len, sizeof out - len, "%02d", t.date.month);
    if (kind != T_YEAR_MONTH) {
      len += snprintf(out + len, sizeof out - len, "-%02d", t.date.day);
    }
    if (kind == T_DATE || kind == T_YEAR_MONTH || kind == T_MONTH_DAY) {
      return zx_utf8(r, out);
    }
    out[len++] = 'T';
  }
  len += snprintf(out + len, sizeof out - len, "%02d:%02d", (int)(t.time / NS_HOUR),
                  (int)(t.time / NS_MINUTE % 60));
  if (!minute) {
    char tail[16];
    temporal_fraction_text(tail, (int)(t.time % NS_SECOND), digits);
    len += snprintf(out + len, sizeof out - len, ":%02d%s",
                    (int)(t.time / NS_SECOND % 60), tail);
  }
  if (kind == T_INSTANT) {
    if (explicit_zone) {
      iso_offset_text(out + len, t.offset);
    } else {
      strcpy(out + len, "Z");
    }
  }
  if (kind == T_ZONED) {
    char offset[16];
    iso_offset_text(offset, t.offset);
    if (!named(temporal_option(r, options, "offset"), "never")) {
      len += snprintf(out + len, sizeof out - len, "%s", offset);
    }
    ZxValue name = temporal_option(r, options, "timeZoneName");
    if (!named(name, "never")) {
      snprintf(out + len, sizeof out - len, "[%s%s]",
               named(name, "critical") ? "!" : "", t.utc ? "UTC" : offset);
    }
  }
  return zx_utf8(r, out);
}

static ZxValue temporal_difference(ZxRuntime *r, int kind, IsoTime a, IsoTime b,
                                   ZxValue options) {
  int largest = kind == T_INSTANT ? 6 : 4;
  ZxValue unit = temporal_option(r, options, "largestUnit");
  if (unit.type != ZX_VOID && !named(unit, "auto")) {
    largest = temporal_unit(r, unit);
  }
  if (largest < 4 || temporal_option(r, options, "smallestUnit").type != ZX_VOID ||
      temporal_option(r, options, "roundingIncrement").type != ZX_VOID) {
    temporal_range(r, "expected an exact time difference in hours or smaller units");
  }
  a = iso_utc(r, a);
  b = iso_utc(r, b);
  int64_t seconds = (int64_t)(iso_day(a.date) - iso_day(b.date)) * 86400 +
                    (a.time - b.time) / NS_SECOND;
  int64_t nanos = (a.time - b.time) % NS_SECOND;
  if (seconds > 0 && nanos < 0) {
    seconds--;
    nanos += NS_SECOND;
  }
  if (seconds < 0 && nanos > 0) {
    seconds++;
    nanos -= NS_SECOND;
  }
  TemporalDuration d = {0};
  for (int i = largest; i <= 6; i++) {
    int64_t length = temporal_sizes[i] / NS_SECOND;
    d.fields[i] = (double)(seconds / length);
    seconds %= length;
  }
  for (int i = largest > 7 ? largest : 7; i <= 9; i++) {
    d.fields[i] = (double)(nanos / temporal_sizes[i]) +
                  (double)seconds * (NS_SECOND / temporal_sizes[i]);
    seconds = 0;
    nanos %= temporal_sizes[i];
  }
  return temporal_create(r, T_DURATION, &d);
}

static ZxValue temporal_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue self = fn.heap->items[0], name = fn.heap->items[1];
  int kind = temporal_kind(self);
  if (kind < 0) {
    property_error(r, "incompatible Temporal receiver");
  }
  ZxValue arg = temporal_arg(args, n, 0);
  if (named(name, "toString") || named(name, "toJSON")) {
    return temporal_string(r, self, named(name, "toJSON") ? zx_void() : arg);
  }
  if (kind == T_DURATION) {
    return duration_total(r, self.heap->data, arg);
  }
  IsoTime t = *(IsoTime *)self.heap->data;
  if (named(name, "equals")) {
    IsoTime b = temporal_from_iso(r, kind, arg);
    return zx_boolean(!temporal_compare(t, b) &&
                      (kind != T_ZONED || (t.offset == b.offset && t.utc == b.utc)));
  }
  if (named(name, "since") || named(name, "until")) {
    IsoTime b = temporal_from_iso(r, kind, arg);
    int since = named(name, "since");
    return temporal_difference(r, kind, since ? t : b, since ? b : t,
                               temporal_arg(args, n, 1));
  }
  if (named(name, "round")) {
    int direct = arg.type == ZX_STRING;
    int unit = temporal_unit(r, direct ? arg : temporal_option(r, arg, "smallestUnit"));
    if (unit < 3 || (unit == 3 && (kind == T_TIME || kind == T_INSTANT))) {
      temporal_range(r, "invalid rounding unit");
    }
    ZxValue value = direct ? zx_void() : temporal_option(r, arg, "roundingIncrement");
    int max = kind == T_INSTANT ? (int)fmin(1000000000, NS_DAY / temporal_sizes[unit])
              : unit == 3       ? 1
                                : temporal_limits[unit - 4];
    int increment = value.type == ZX_VOID ? 1 : temporal_int(r, value, 1, max);
    if ((kind == T_INSTANT ? (NS_DAY / temporal_sizes[unit]) % increment
                           : max % increment || (max > 1 && increment == max))) {
      temporal_range(r, "invalid rounding increment");
    }
    temporal_round(r, kind, &t, increment * temporal_sizes[unit],
                   direct ? zx_void() : temporal_option(r, arg, "roundingMode"), 1);
  } else if (named(name, "startOfDay")) {
    t.time = 0;
    iso_utc(r, t);
  } else if (named(name, "toInstant")) {
    kind = T_INSTANT;
    t = iso_utc(r, t);
  } else if (named(name, "withTimeZone") || named(name, "toZonedDateTimeISO")) {
    t = iso_utc(r, t);
    iso_set_zone(r, &t, arg);
    iso_shift(r, &t, t.offset * NS_MINUTE);
    kind = T_ZONED;
  } else {
    t.utc = t.offset = 0;
    if (named(name, "toPlainDate")) {
      kind = T_DATE;
      t.time = 0;
    } else if (named(name, "toPlainTime")) {
      kind = T_TIME;
      t.date = (IsoDate){1972, 1, 1};
    } else {
      kind = T_DATETIME;
    }
  }
  return temporal_create(r, kind, &t);
}

static ZxValue temporal_field(ZxRuntime *r, ZxValue self, ZxValue key) {
  int kind = temporal_kind(self);
  if (kind < 0) {
    property_error(r, "incompatible Temporal getter receiver");
  }
  if (kind == T_DURATION) {
    TemporalDuration *d = self.heap->data;
    for (int i = 0; i < 10; i++) {
      if (named(key, duration_fields[i])) {
        return zx_number(d->fields[i]);
      }
    }
    if (named(key, "blank")) {
      return zx_boolean(!duration_sign(d));
    }
    return zx_number(duration_sign(d));
  }
  IsoTime t = *(IsoTime *)self.heap->data;
  IsoDate date = t.date;
  if (named(key, "calendarId")) {
    return zx_utf8(r, "iso8601");
  }
  if (named(key, "year")) {
    return zx_number(date.year);
  }
  if (named(key, "month")) {
    return zx_number(date.month);
  }
  if (named(key, "day")) {
    return zx_number(date.day);
  }
  if (named(key, "monthCode")) {
    char code[16];
    snprintf(code, sizeof code, "M%02d", date.month);
    return zx_utf8(r, code);
  }
  if (named(key, "dayOfYear")) {
    return zx_number(iso_day(date) - iso_january(date.year) + 1);
  }
  if (named(key, "dayOfWeek")) {
    return zx_number(((iso_day(date) + 3) % 7 + 7) % 7 + 1);
  }
  if (named(key, "daysInWeek")) {
    return zx_number(7);
  }
  if (named(key, "daysInMonth")) {
    return zx_number(iso_days(date.year, date.month));
  }
  if (named(key, "monthsInYear")) {
    return zx_number(12);
  }
  if (named(key, "inLeapYear")) {
    return zx_boolean(iso_leap(date.year));
  }
  if (named(key, "daysInYear")) {
    return zx_number(365 + iso_leap(date.year));
  }
  if (named(key, "hoursInDay")) {
    return zx_number(24);
  }
  for (int i = 0; i < 6; i++) {
    if (named(key, temporal_clock_fields[i])) {
      return zx_number(t.time / temporal_sizes[i + 4] % temporal_limits[i]);
    }
  }
  if (named(key, "offsetNanoseconds")) {
    return zx_number(t.offset * NS_MINUTE);
  }
  if (named(key, "timeZoneId") || named(key, "offset")) {
    if (named(key, "timeZoneId") && t.utc) {
      return zx_utf8(r, "UTC");
    }
    char offset[16];
    iso_offset_text(offset, t.offset);
    return zx_utf8(r, offset);
  }
  if (named(key, "epochNanoseconds")) {
    return iso_epoch(r, t);
  }
  if (named(key, "epochMilliseconds")) {
    t = iso_utc(r, t);
    return zx_number((int64_t)iso_day(t.date) * 86400000 + t.time / 1000000);
  }
  return zx_void();
}

static ZxValue temporal_unbound(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* Accessors and methods are installed once, on their actual prototypes.
 * A ZX property read on userdata binds the receiver for subsequent calls. */
static ZxValue temporal_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  (void)fn;
  if (n != 2) {
    property_error(r, "Temporal fields are read-only");
  }
  ZxValue self = args[0], key = args[1], proto = object_prototype(r, self);
  if (!own_field(r, proto, key)) {
    return object_member(r, self, key);
  }
  PropertyState state = property_state(r, proto, key);
  if (state.flags & PROP_ACCESSOR) {
    return native_function_is(r, state.get, temporal_unbound)
               ? temporal_field(r, self, key)
               : read_record(r, proto, key);
  }
  ZxValue original = raw_field(r, proto, key);
  if (!native_function_is(r, original, temporal_unbound)) {
    return original;
  }
  ZxValue captures[] = {self, key};
  return zx_native_closure(r, temporal_method, captures, 2);
}

static ZxValue temporal_unbound(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  ZxValue *slots = fn.heap->items;
  if (fn.heap->function_properties || !n ||
      temporal_kind(args[0]) != (int)slots[0].number) {
    property_error(r, "incompatible Temporal receiver");
  }
  if (zx_truth(slots[2])) {
    return temporal_field(r, args[0], slots[1]);
  }
  ZxValue state[] = {args[0], slots[1]};
  return temporal_method(r, zx_native_closure(r, temporal_method, state, 2), args + 1,
                         n - 1);
}

static void temporal_properties(ZxRuntime *r, ZxValue proto, int kind, int accessor,
                                const char *names) {
  while (*names) {
    size_t length = strcspn(names, " ");
    ZxValue key = zx_utf8_bytes(r, names, length);
    ZxValue state[] = {zx_number(kind), key, zx_boolean(accessor), zx_void()};
    ZxValue call = zx_native_closure(r, temporal_unbound, state, 3);
    ZxValue call_key = zx_utf8(r, "call");
    state[3] = zx_object(r, &call_key, &call, 1);
    ZxValue member = zx_native_closure(r, temporal_unbound, state, 4);
    member.heap->function_properties = member.heap->items + 3;
    put_field(r, proto, key, accessor ? zx_void() : member);
    save_state(
        r, proto, key,
        (PropertyState){.flags = PROP_CONFIG | (accessor ? PROP_ACCESSOR : PROP_WRITE),
                        .get = accessor ? member : zx_void()});
    names += length;
    if (*names) {
      names++;
    }
  }
}

static ZxValue temporal_now(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  struct timespec stamp;
#ifdef ZX_PORTABLE
  if (timespec_get(&stamp, TIME_UTC) != TIME_UTC) {
#else
  if (clock_gettime(CLOCK_REALTIME, &stamp)) {
#endif
    zx_error("cannot read the UTC clock");
  }
  IsoTime t = {.date = iso_date(r, stamp.tv_sec / 86400), .utc = 1};
  iso_shift(r, &t, stamp.tv_sec % 86400 * NS_SECOND + stamp.tv_nsec);
  return temporal_create(r, T_INSTANT, &t);
}

static void temporal_put(ZxRuntime *r, ZxValue object, const char *name,
                         ZxValue value) {
  ZxValue key = zx_utf8(r, name);
  put_field(r, object, key, value);
  save_state(r, object, key, (PropertyState){.flags = PROP_CONFIG | PROP_WRITE});
}

static ZxValue temporal_namespace(ZxRuntime *r) {
  if (r->temporal.type != ZX_VOID) {
    return r->temporal;
  }
  r->temporal = zx_object(r, NULL, NULL, 0);
  for (int kind = 0; kind < T_ZONE_ID; kind++) {
    const char *name = temporal_classes[kind].name;
    ZxValue proto = intrinsic_prototype(r, zx_utf8(r, name));
    ZxValue fields = zx_object(r, NULL, NULL, 0);
    ZxValue state[] = {zx_number(kind), fields};
    ZxValue ctor = zx_native_closure(r, temporal_construct, state, 2);
    ctor.heap->function_properties = ctor.heap->items + 1;
    temporal_put(r, r->temporal, name + strlen("Temporal."), ctor);
    temporal_put(r, fields, "prototype", proto);
    temporal_put(r, fields, "name", zx_utf8(r, name + strlen("Temporal.")));
    temporal_put(r, proto, "constructor", ctor);
    const char *statics[] = {"@@hasInstance", "from", "compare", "fromEpochNanoseconds",
                             "fromEpochMilliseconds"};
    int count = kind == T_INSTANT                           ? 5
                : kind == T_DURATION || kind == T_MONTH_DAY ? 2
                                                            : 3;
    for (int j = 0; j < count; j++) {
      ZxValue captures[] = {zx_number(kind), zx_utf8(r, statics[j])};
      temporal_put(r, fields, statics[j],
                   zx_native_closure(r, temporal_static, captures, 2));
    }
    temporal_properties(r, proto, kind, 0, "toString toJSON");
    if (kind == T_DURATION) {
      temporal_properties(r, proto, kind, 1,
                          "years months weeks days hours minutes seconds milliseconds "
                          "microseconds nanoseconds blank sign");
      temporal_properties(r, proto, kind, 0, "total");
      continue;
    }
    temporal_properties(r, proto, kind, 0, "equals");
    if (kind != T_TIME && kind != T_INSTANT) {
      temporal_properties(r, proto, kind, 1, "monthCode calendarId");
      if (kind != T_MONTH_DAY) {
        temporal_properties(
            r, proto, kind, 1,
            "year month daysInMonth daysInYear monthsInYear inLeapYear");
      }
      if (kind != T_YEAR_MONTH) {
        temporal_properties(r, proto, kind, 1, "day");
      }
      if (kind != T_MONTH_DAY && kind != T_YEAR_MONTH) {
        temporal_properties(r, proto, kind, 1, "dayOfWeek dayOfYear daysInWeek");
      }
    }
    if (kind == T_TIME || kind == T_DATETIME || kind == T_ZONED) {
      temporal_properties(r, proto, kind, 1,
                          "hour minute second millisecond microsecond nanosecond");
    }
    if (kind == T_TIME || kind == T_DATETIME || kind == T_ZONED || kind == T_INSTANT) {
      temporal_properties(r, proto, kind, 0, "round");
    }
    if (kind == T_DATETIME || kind == T_ZONED) {
      temporal_properties(r, proto, kind, 0, "toPlainDate toPlainTime");
    }
    if (kind == T_INSTANT || kind == T_ZONED) {
      temporal_properties(r, proto, kind, 1, "epochMilliseconds epochNanoseconds");
      temporal_properties(r, proto, kind, 0, "since until");
    }
    if (kind == T_INSTANT) {
      temporal_properties(r, proto, kind, 0, "toZonedDateTimeISO");
    }
    if (kind == T_ZONED) {
      temporal_properties(r, proto, kind, 1,
                          "timeZoneId offset offsetNanoseconds hoursInDay");
      temporal_properties(r, proto, kind, 0,
                          "withTimeZone startOfDay toInstant toPlainDateTime");
    }
  }
  ZxValue now = zx_object(r, NULL, NULL, 0);
  temporal_put(r, now, "instant", zx_native_closure(r, temporal_now, NULL, 0));
  temporal_put(r, r->temporal, "Now", now);
  return r->temporal;
}
