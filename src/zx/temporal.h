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
  T_ZONE_ID,
  T_RELATIVE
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
static IsoTime temporal_bag(ZxRuntime *, int, ZxValue, ZxValue, const IsoTime *, int *);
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

/* A date-time starts one nanosecond after the first midnight of the range. */
static void temporal_limit(ZxRuntime *r, int kind, const IsoTime *t) {
  if (kind == T_DATETIME && !t->time && iso_day(t->date) == -100000001) {
    temporal_range(r, "date-time outside the Temporal range");
  }
}

static ZxValue temporal_create(ZxRuntime *r, int kind, const void *source) {
  if (kind != T_DURATION) {
    temporal_limit(r, kind, source);
  }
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
  int source = temporal_kind(calendar);
  if (calendar.type == ZX_VOID ||
      (allow_date && (source == T_DATE || source == T_DATETIME || source == T_ZONED ||
                      source == T_YEAR_MONTH || source == T_MONTH_DAY))) {
    return;
  }
  char text[512];
  const char *s = temporal_ascii(r, calendar, text, sizeof text);
  if (iso_identifier(s, "iso8601")) {
    return;
  }
  if (!allow_date) {
    temporal_range(r, "only the ISO 8601 calendar is supported");
  }
  size_t n = strcspn(s, "["), digits = strspn(s, "0123456789");
  int kind = T_TIME;
  if ((n == 5 && s[2] == '-') || !strncmp(s, "--", 2) || (n == 4 && digits == 4)) {
    kind = T_MONTH_DAY;
  } else if ((n == 7 && s[4] == '-') ||
             (n == 6 && digits == 6 &&
              (s[4] == '0' ? s[5] != '0' : s[4] == '1' && s[5] <= '2'))) {
    kind = T_YEAR_MONTH;
  } else if (digits >= 8 || (digits == 4 && s[4] == '-') || *s == '+' || *s == '-') {
    kind = T_DATE;
  }
  iso_parse(r, s, kind, zx_void());
}

static int temporal_reject(ZxRuntime *r, ZxValue options) {
  ZxValue overflow = temporal_string_option(r, options, "overflow");
  if (overflow.type == ZX_VOID || named(overflow, "constrain")) {
    return 0;
  }
  if (!named(overflow, "reject")) {
    temporal_range(r, "invalid overflow option");
  }
  return 1;
}

/* ISO bag fields are constrained by default. Constructors always reject
 * overflow, and month/day must be positive even in constrain mode. */
static int temporal_component(ZxRuntime *r, ZxValue v, int min, int max, int reject) {
  double x = trunc(property_number(r, v));
  if (!isfinite(x) || (min && x < min) || (reject && (x < min || x > max))) {
    temporal_range(r, "Temporal component out of range");
  }
  return x < min ? min : x > max ? max : (int)x;
}

/* A field converts to a finite integer when it is read. Date fields other
 * than the year are positive. */
static double temporal_truncated(ZxRuntime *r, ZxValue v, int positive) {
  double x = trunc(property_number(r, v));
  if (!isfinite(x) || (positive && x < 1)) {
    temporal_range(r, "Temporal component out of range");
  }
  return x;
}

static int64_t temporal_clock(ZxRuntime *r, const ZxValue *args, size_t n, int reject,
                              int64_t initial) {
  int64_t time = 0;
  for (size_t i = 0; i < 6; i++) {
    int64_t scale = temporal_sizes[i + 4];
    int field = i < n && args[i].type != ZX_VOID
                    ? temporal_component(r, args[i], 0, temporal_limits[i] - 1, reject)
                    : (int)(initial / scale % temporal_limits[i]);
    time += field * scale;
  }
  return time;
}

static ZxValue temporal_number_field(ZxRuntime *r, ZxValue bag, const char *key,
                                     int positive) {
  ZxValue value = read_field(r, bag, key);
  return value.type == ZX_VOID ? value
                               : zx_number(temporal_truncated(r, value, positive));
}

/* PrepareCalendarFields reads and converts each property in lexicographic
 * order. Resolve required fields before constraining the calendar values. */
static IsoTime temporal_bag(ZxRuntime *r, int kind, ZxValue value, ZxValue options,
                            const IsoTime *base, int *zoned) {
  if (!proxy_object(value) || (base && temporal_kind(value) >= 0)) {
    property_error(r, "expected a Temporal property bag");
  }
  IsoTime t = base ? *base : (IsoTime){.date = {1972, 1, 1}};
  int supplied = 0;
  if (base) {
    if (read_field(r, value, "calendar").type != ZX_VOID ||
        read_field(r, value, "timeZone").type != ZX_VOID) {
      property_error(r, "calendar and timeZone cannot be replaced by with");
    }
  } else if (kind != T_TIME) {
    temporal_calendar(r, read_field(r, value, "calendar"), 1);
  }
  int date = kind != T_TIME;
  int time =
      kind == T_TIME || kind == T_DATETIME || kind == T_ZONED || kind == T_RELATIVE;
  int zone = kind == T_ZONED || kind == T_RELATIVE;
  ZxValue day = date && kind != T_YEAR_MONTH ? temporal_number_field(r, value, "day", 1)
                                             : zx_void();
  ZxValue clock[6];
  if (time) {
    const int order[] = {0, 4, 3, 1};
    for (int i = 0; i < 4; i++) {
      int slot = order[i];
      clock[slot] = temporal_number_field(r, value, temporal_clock_fields[slot], 0);
    }
  }
  ZxValue month = date ? temporal_number_field(r, value, "month", 1) : zx_void();
  ZxValue code = date ? read_field(r, value, "monthCode") : zx_void();
  int code_month = 0, leap = 0;
  if (code.type != ZX_VOID) {
    char buffer[8];
    const char *p =
        temporal_ascii(r, ordinary_primitive(r, code, 1), buffer, sizeof buffer);
    size_t length = strlen(p);
    leap = length == 4 && p[3] == 'L';
    if (p[0] != 'M' || length < 3 || p[1] < '0' || p[1] > '9' || p[2] < '0' ||
        p[2] > '9' || (length != 3 && !leap) || (!leap && !strcmp(p, "M00"))) {
      temporal_range(r, "invalid month code");
    }
    code_month = (p[1] - '0') * 10 + p[2] - '0';
  }
  if (time) {
    clock[5] = temporal_number_field(r, value, "nanosecond", 0);
  }
  ZxValue offset = zone ? read_field(r, value, "offset") : zx_void();
  int64_t offset_ns = 0;
  if (offset.type != ZX_VOID) {
    char text[40];
    const char *p =
        temporal_ascii(r, ordinary_primitive(r, offset, 1), text, sizeof text);
    offset_ns = iso_offset_ns(r, &p, 1);
    if (*p) {
      temporal_range(r, "invalid offset");
    }
    supplied = 1;
  }
  if (time) {
    clock[2] = temporal_number_field(r, value, "second", 0);
  }
  if (zone && !base) {
    ZxValue id = read_field(r, value, "timeZone");
    if (kind == T_RELATIVE) {
      *zoned = id.type != ZX_VOID;
      kind = *zoned ? T_ZONED : T_DATE;
    }
    if (kind == T_ZONED) {
      iso_set_zone(r, &t, id);
    }
  }
  ZxValue year = date ? temporal_number_field(r, value, "year", 0) : zx_void();
  ZxValue mode = kind == T_ZONED ? temporal_zone_options(r, options) : zx_void();
  int reject = temporal_reject(r, options);
  if (date) {
    supplied |= day.type != ZX_VOID || month.type != ZX_VOID || code.type != ZX_VOID ||
                year.type != ZX_VOID;
    double d = day.number, m = month.number, y = year.number;
    if (!base) {
      if (year.type == ZX_VOID && kind != T_MONTH_DAY) {
        property_error(r, "year is required");
      }
      if (month.type == ZX_VOID && code.type == ZX_VOID) {
        property_error(r, "month or monthCode is required");
      }
      if (day.type == ZX_VOID && kind != T_YEAR_MONTH) {
        property_error(r, "day is required");
      }
    }
    if (year.type != ZX_VOID) {
      if (y < -271821 || y > 275760) {
        temporal_range(r, "Temporal component out of range");
      }
      t.date.year = (int)y;
    }
    if (code.type != ZX_VOID) {
      if (leap || code_month < 1 || code_month > 12 ||
          (month.type != ZX_VOID && m != code_month)) {
        temporal_range(r, "invalid ISO month code");
      }
      t.date.month = code_month;
    } else if (month.type != ZX_VOID) {
      if (reject && m > 12) {
        temporal_range(r, "Temporal component out of range");
      }
      t.date.month = m > 12 ? 12 : (int)m;
    }
    int last = iso_days(t.date.year, t.date.month);
    if (kind == T_YEAR_MONTH) {
      t.date.day = 1;
    } else if (day.type != ZX_VOID) {
      if (reject && d > last) {
        temporal_range(r, "Temporal component out of range");
      }
      t.date.day = d > last ? last : (int)d;
    } else if (!reject && t.date.day > last) {
      t.date.day = last;
    }
    if (kind == T_YEAR_MONTH) {
      iso_validate_month(r, t.date);
    } else {
      iso_validate(r, t.date);
    }
    if (kind == T_MONTH_DAY) {
      t.date.year = 1972;
    }
  }
  if (time && kind != T_DATE) {
    for (int i = 0; i < 6; i++) {
      supplied |= clock[i].type != ZX_VOID;
    }
    t.time = temporal_clock(r, clock, 6, reject, t.time);
  }
  if (kind == T_ZONED) {
    if (offset.type != ZX_VOID) {
      iso_resolve_offset(r, &t, offset_ns,
                         base && mode.type == ZX_VOID ? zx_utf8(r, "prefer") : mode);
    }
    iso_utc(r, t);
  }
  if (!supplied) {
    property_error(r, "Temporal fields are required");
  }
  return t;
}

static IsoTime temporal_convert(ZxRuntime *r, int kind, ZxValue value,
                                ZxValue options) {
  int source = temporal_kind(value);
  /* The overflow option is validated even when the input needs no
   * constraining. */
  if (source == kind) {
    if (kind == T_ZONED) {
      temporal_zone_options(r, options);
    }
    temporal_reject(r, options);
    return *(IsoTime *)value.heap->data;
  }
  if (source == T_ZONED && kind == T_INSTANT) {
    return iso_utc(r, *(IsoTime *)value.heap->data);
  }
  if (((source == T_ZONED || source == T_DATETIME) &&
       (kind == T_TIME || kind == T_DATE || kind == T_DATETIME)) ||
      (source == T_DATE && kind == T_DATETIME)) {
    temporal_reject(r, options);
    IsoTime t = *(IsoTime *)value.heap->data;
    t.utc = t.offset = 0;
    if (kind == T_DATE) {
      t.time = 0;
    } else if (kind == T_TIME) {
      t.date = (IsoDate){1972, 1, 1};
    }
    return t;
  }
  if (value.type == ZX_STRING) {
    char text[1024];
    IsoTime t =
        iso_parse(r, temporal_ascii(r, value, text, sizeof text), kind, options);
    temporal_reject(r, options);
    temporal_limit(r, kind, &t);
    return t;
  }
  if (kind == T_INSTANT) {
    /* An instant has no fields. Any other object converts to a string. */
    ZxValue text = proxy_object(value) ? ordinary_primitive(r, value, 1) : value;
    if (text.type != ZX_STRING) {
      property_error(r, "expected an instant or ISO string");
    }
    return temporal_convert(r, kind, text, options);
  }
  IsoTime t = temporal_bag(r, kind, value, options, NULL, NULL);
  temporal_limit(r, kind, &t);
  return t;
}

static IsoTime temporal_from_iso(ZxRuntime *r, int kind, ZxValue value) {
  return temporal_convert(r, kind, value, zx_void());
}

static ZxValue temporal_arg(const ZxValue *args, size_t n, size_t i) {
  return i < n ? args[i] : zx_void();
}

static ZxValue temporal_construct(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "Temporal constructor requires new");
}

static ZxValue temporal_new(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  int kind = (int)fn.heap->items[0].number;
  if (kind == T_DURATION) {
    TemporalDuration d = {0};
    for (size_t i = 0; i < n && i < 10; i++) {
      if (args[i].type != ZX_VOID) {
        d.fields[i] = property_number(r, args[i]) + 0.0;
      }
    }
    duration_validate(r, &d);
    return temporal_create(r, kind, &d);
  }
  IsoTime t = {.date = {1972, 1, 1}};
  if (kind == T_INSTANT || kind == T_ZONED) {
    t = iso_instant(r, temporal_arg(args, n, 0));
    if (kind == T_ZONED) {
      ZxValue zone = temporal_arg(args, n, 1);
      if (zone.type != ZX_STRING) {
        property_error(r, "time zone identifier must be a string");
      }
      temporal_calendar(r, temporal_arg(args, n, 2), 0);
      char id[512];
      iso_zone(r, &t, temporal_ascii(r, zone, id, sizeof id));
      iso_shift(r, &t, t.offset * NS_MINUTE);
    }
  } else if (kind == T_TIME) {
    t.time = temporal_clock(r, args, n, 1, 0);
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
    if (ym) {
      iso_validate_month(r, t.date);
    } else {
      iso_validate(r, t.date);
    }
    if (kind == T_DATETIME) {
      t.time = temporal_clock(r, args + 3, n - 3, 1, 0);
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
    double ms = property_number(r, first);
    if (!isfinite(ms) || trunc(ms) != ms || fabs(ms) > 8640000000000000.0) {
      temporal_range(r, "invalid epoch milliseconds");
    }
    return temporal_from_milliseconds(r, (int64_t)ms);
  }
  if (kind == T_DURATION) {
    TemporalDuration d = duration_from(r, first);
    if (named(method, "compare")) {
      TemporalDuration other = duration_from(r, temporal_arg(args, n, 1));
      return zx_number(duration_compare(r, &d, &other, temporal_arg(args, n, 2)));
    }
    return temporal_create(r, kind, &d);
  }
  ZxValue options =
      named(method, "from") && kind != T_INSTANT ? temporal_arg(args, n, 1) : zx_void();
  IsoTime a = temporal_convert(r, kind, first, options);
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
  int days = kind == T_INSTANT ? iso_day(t->date) : 0;
  int odd = (lower + (NS_DAY / step % 2) * days) & 1;
  int up = temporal_round_up(r, mode, 0, odd, rem, step);
  if (!rem) {
    return;
  }
  int64_t delta = (up ? step : 0) - rem;
  if (kind == T_TIME) {
    t->time = (t->time + delta) % NS_DAY;
  } else {
    iso_shift(r, t, delta);
  }
  temporal_limit(r, kind, t);
  if (kind == T_ZONED || kind == T_INSTANT) {
    iso_utc(r, *t);
  }
}

/* fractionalSecondDigits is "auto" or a number that floors to 0 through 9.
 * It is validated even when smallestUnit decides the precision. */
static int temporal_fraction_digits(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_VOID) {
    return -1;
  }
  if (value.type != ZX_NUMBER) {
    if (zx_is_symbol(value)) {
      property_error(r, "cannot convert a symbol to a string");
    }
    if (!named(value, "auto")) {
      temporal_range(r, "invalid fractionalSecondDigits");
    }
    return -1;
  }
  double digits = floor(value.number);
  if (!(digits >= 0 && digits <= 9)) {
    temporal_range(r, "fractionalSecondDigits out of range");
  }
  return (int)digits;
}

static ZxValue temporal_string(ZxRuntime *r, ZxValue value, ZxValue options) {
  int kind = temporal_kind(value);
  IsoTime t = {0};
  if (kind != T_DURATION) {
    t = *(IsoTime *)value.heap->data;
  }
  int digits = -1, minute = 0, explicit_zone = 0;
  ZxValue calendar = kind == T_TIME || kind == T_INSTANT || kind == T_DURATION
                         ? zx_void()
                         : temporal_option(r, options, "calendarName");
  int show_calendar = named(calendar, "always") || named(calendar, "critical");
  if (!show_calendar && calendar.type != ZX_VOID && !named(calendar, "auto") &&
      !named(calendar, "never")) {
    temporal_range(r, "invalid calendarName");
  }
  if (kind == T_TIME || kind == T_DATETIME || kind == T_ZONED || kind == T_INSTANT ||
      kind == T_DURATION) {
    int precision = temporal_fraction_digits(
        r, temporal_option(r, options, "fractionalSecondDigits"));
    ZxValue mode = temporal_option(r, options, "roundingMode");
    ZxValue unit = temporal_option(r, options, "smallestUnit");
    int64_t step = 1;
    if (unit.type != ZX_VOID) {
      int index = temporal_unit(r, unit);
      if (index < 5 || (index == 5 && kind == T_DURATION)) {
        temporal_range(r, "invalid smallestUnit for toString");
      }
      minute = index == 5;
      digits = (index - 6) * 3;
      step = temporal_sizes[index];
    } else if (precision >= 0) {
      digits = precision;
      for (int i = digits; i < 9; i++) {
        step *= 10;
      }
    }
    if (kind == T_DURATION) {
      return duration_string(r, value.heap->data, digits, step,
                             mode.type == ZX_VOID ? zx_utf8(r, "trunc") : mode);
    }
    temporal_round(r, kind, &t, step, mode, 0);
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
  const char *suffix = !show_calendar                ? ""
                       : named(calendar, "critical") ? "[!u-ca=iso8601]"
                                                     : "[u-ca=iso8601]";
  if (kind != T_TIME) {
    if (kind != T_MONTH_DAY || show_calendar) {
      int y = t.date.year;
      len = snprintf(out, sizeof out, y < 0 || y > 9999 ? "%+07d-" : "%04d-", y);
    }
    len += snprintf(out + len, sizeof out - len, "%02d", t.date.month);
    if (kind != T_YEAR_MONTH || show_calendar) {
      len += snprintf(out + len, sizeof out - len, "-%02d", t.date.day);
    }
    if (kind == T_DATE || kind == T_YEAR_MONTH || kind == T_MONTH_DAY) {
      snprintf(out + len, sizeof out - len, "%s", suffix);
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
    ZxValue display = temporal_option(r, options, "offset");
    if (display.type == ZX_VOID || named(display, "auto")) {
      len += snprintf(out + len, sizeof out - len, "%s", offset);
    } else if (!named(display, "never")) {
      temporal_range(r, "invalid offset display option");
    }
    ZxValue name = temporal_option(r, options, "timeZoneName");
    if (name.type == ZX_VOID || named(name, "auto") || named(name, "critical")) {
      len += snprintf(out + len, sizeof out - len, "[%s%s]",
                      named(name, "critical") ? "!" : "", t.utc ? "UTC" : offset);
    } else if (!named(name, "never")) {
      temporal_range(r, "invalid timeZoneName");
    }
  }
  if (show_calendar) {
    snprintf(out + len, sizeof out - len, "%s", suffix);
  }
  return zx_utf8(r, out);
}

/* Whole calendar months are applied before weeks and days. Only the clock
 * remainder crosses midnight, so even the largest valid instants fit. */
static IsoTime temporal_add(ZxRuntime *r, int kind, IsoTime t,
                            const TemporalDuration *d, int subtract, ZxValue options) {
  int sign = subtract ? -1 : 1;
  if (kind == T_YEAR_MONTH) {
    for (int i = 2; i < 10; i++) {
      if (d->fields[i]) {
        temporal_range(r, "year-month arithmetic requires years or months");
      }
    }
  }
  if (kind == T_INSTANT && duration_largest(d) < 4) {
    temporal_range(r, "instant arithmetic requires time units");
  }
  ZxValue ns = duration_ns(r, d, 4);
  ZxValue day = zx_bigint_i64(r, NS_DAY);
  int64_t rem = sign * (int64_t)big_low64(big_data(big_binary(r, 4, ns, day)));
  if (kind == T_TIME) {
    t.time = (t.time + NS_DAY + rem) % NS_DAY;
    return t;
  }
  int64_t days = sign * ((int64_t)big_low64(big_data(big_binary(r, 3, ns, day))) +
                         (int64_t)d->fields[2] * 7 + (int64_t)d->fields[3]);
  int64_t months = sign * ((int64_t)d->fields[0] * 12 + (int64_t)d->fields[1]);
  int reject = kind != T_INSTANT && temporal_reject(r, options);
  if (kind == T_YEAR_MONTH) {
    t.date.day = duration_sign(d) * sign < 0 ? iso_days(t.date.year, t.date.month) : 1;
  }
  IsoDate anchor = iso_add_months(r, t.date, months);
  if (reject && kind != T_YEAR_MONTH && anchor.day != t.date.day) {
    temporal_range(r, "day outside destination month");
  }
  if (kind != T_DATE && kind != T_YEAR_MONTH) {
    t.time += rem;
    if (t.time < 0) {
      days--;
      t.time += NS_DAY;
    } else if (t.time >= NS_DAY) {
      days++;
      t.time -= NS_DAY;
    }
  }
  t.date = iso_date(r, iso_day(anchor) + days);
  if (kind == T_YEAR_MONTH) {
    t.date.day = 1;
  }
  if (kind == T_INSTANT || kind == T_ZONED) {
    iso_utc(r, t);
  }
  return t;
}

static int64_t temporal_round_step(ZxRuntime *r, int unit, ZxValue increment) {
  int n = increment.type == ZX_VOID ? 1 : temporal_int(r, increment, 1, 1000000000);
  if (unit < 3 || (unit == 3 && n > INT64_MAX / NS_DAY) ||
      (unit > 3 && (n >= temporal_limits[unit - 4] || temporal_limits[unit - 4] % n))) {
    temporal_range(r, "invalid rounding increment");
  }
  return n * temporal_sizes[unit];
}

static ZxValue temporal_difference(ZxRuntime *r, int kind, IsoTime start, IsoTime end,
                                   ZxValue options, int since) {
  int smallest = kind == T_DATE ? 3 : kind == T_YEAR_MONTH ? 1 : 9;
  int largest = kind == T_INSTANT                      ? 6
                : kind == T_YEAR_MONTH                 ? 0
                : kind == T_DATE || kind == T_DATETIME ? 3
                                                       : 4;
  ZxValue unit = temporal_option(r, options, "largestUnit");
  ZxValue increment = temporal_option(r, options, "roundingIncrement");
  ZxValue mode = temporal_option(r, options, "roundingMode");
  ZxValue small = temporal_option(r, options, "smallestUnit");
  if (small.type != ZX_VOID) {
    smallest = temporal_unit(r, small);
  }
  if (unit.type != ZX_VOID && !named(unit, "auto")) {
    largest = temporal_unit(r, unit);
  } else if (largest > smallest) {
    largest = smallest;
  }
  if (largest > smallest || ((kind == T_INSTANT || kind == T_TIME) && largest < 4) ||
      (kind == T_DATE && smallest > 3) || (kind == T_YEAR_MONTH && smallest > 1)) {
    temporal_range(r, "invalid difference units");
  }
  if (kind == T_ZONED) {
    if (largest < 4 && (start.offset != end.offset || start.utc != end.utc)) {
      temporal_range(r, "calendar differences require the same time zone");
    }
    if (largest >= 4) {
      start = iso_utc(r, start);
      end = iso_utc(r, end);
    }
  }
  if (kind == T_YEAR_MONTH) {
    start.date.day = end.date.day = 1;
  }
  int months = 0;
  if (largest < 2) {
    months = (end.date.year - start.date.year) * 12 + end.date.month - start.date.month;
    IsoTime anchor = start;
    anchor.date = iso_add_months(r, start.date, months);
    int direction = temporal_compare(end, start);
    if (temporal_compare(anchor, end) * direction > 0) {
      months -= direction;
      anchor.date = iso_add_months(r, start.date, months);
    }
    start = anchor;
  }
  int days = iso_day(end.date) - iso_day(start.date);
  ZxValue ns = big_binary(
      r, 0, big_binary(r, 2, zx_bigint_i64(r, days), zx_bigint_i64(r, NS_DAY)),
      zx_bigint_i64(r, end.time - start.time));
  // Calendar anchors are relative to the receiver. Round the remaining
  // time in the result's direction so ceil/floor also work for since().
  if (since) {
    months = -months;
    ns = big_binary(r, 1, zx_bigint_i64(r, 0), ns);
  }
  if (smallest >= 3) {
    int64_t step = temporal_round_step(r, smallest, increment);
    ns = duration_round_ns(r, ns, step,
                           mode.type == ZX_VOID ? zx_utf8(r, "trunc") : mode);
  } else if (smallest == 2 && increment.type == ZX_VOID && mode.type == ZX_VOID) {
    ns = duration_round_ns(r, ns, 7 * NS_DAY, zx_utf8(r, "trunc"));
  } else if (smallest <= 1 && increment.type == ZX_VOID && mode.type == ZX_VOID) {
    if (smallest == 0) {
      months = months / 12 * 12;
    }
    ns = zx_bigint_i64(r, 0);
  } else {
    temporal_range(r, "unsupported calendar rounding");
  }
  TemporalDuration d = duration_balance(r, ns, largest < 2 ? 3 : largest);
  if (largest == 0) {
    d.fields[0] = months / 12;
    months %= 12;
  }
  d.fields[1] = months;
  return temporal_create(r, T_DURATION, &d);
}

static ZxValue temporal_duration_method(ZxRuntime *r, const TemporalDuration *d,
                                        ZxValue name, ZxValue arg) {
  if (named(name, "total")) {
    return duration_total(r, d, arg);
  }
  TemporalDuration result = *d;
  if (named(name, "with")) {
    result = duration_fields_from(r, arg, result);
  } else if (named(name, "abs") || named(name, "negated")) {
    for (int i = 0; i < 10; i++) {
      result.fields[i] = named(name, "abs") ? fabs(d->fields[i]) : -d->fields[i] + 0.0;
    }
  } else if (named(name, "round")) {
    int direct = arg.type == ZX_STRING;
    if (arg.type == ZX_VOID) {
      property_error(r, "rounding options are required");
    }
    ZxValue options = direct ? zx_void() : arg;
    ZxValue large = temporal_string_option(r, options, "largestUnit");
    DurationRelative relative = duration_relative(r, options);
    ZxValue increment = temporal_option(r, options, "roundingIncrement");
    ZxValue mode = temporal_string_option(r, options, "roundingMode");
    ZxValue small = direct ? arg : temporal_string_option(r, options, "smallestUnit");
    if (small.type == ZX_VOID && large.type == ZX_VOID) {
      temporal_range(r, "a rounding unit is required");
    }
    int smallest = small.type == ZX_VOID ? 9 : temporal_unit(r, small);
    int largest = duration_largest(d);
    if (large.type != ZX_VOID && !named(large, "auto")) {
      largest = temporal_unit(r, large);
    } else if (smallest < largest) {
      largest = smallest;
    }
    if (largest > smallest) {
      temporal_range(r, "invalid rounding units");
    }
    ZxValue ns = duration_relative_ns(r, d, relative, largest);
    if (mode.type == ZX_VOID) {
      mode = zx_utf8(r, "halfExpand");
    }
    int64_t step = temporal_round_step(r, smallest, increment);
    ns = duration_round_ns(r, ns, step, mode);
    if (largest < 2) {
      /* Find the last whole month from the original anchor. Adding each
       * month in turn would drift for dates at the end of the month. */
      IsoDate start = relative.start.date;
      int64_t days =
          (int64_t)big_low64(big_data(big_binary(r, 3, ns, zx_bigint_i64(r, NS_DAY))));
      IsoDate end = iso_date(r, iso_day(start) + days);
      int months = (end.year - start.year) * 12 + end.month - start.month;
      int anchor = iso_day(iso_add_months(r, start, months)) - iso_day(start);
      if ((anchor - days) * duration_sign(d) > 0) {
        months -= duration_sign(d);
        anchor = iso_day(iso_add_months(r, start, months)) - iso_day(start);
      }
      ns = big_binary(r, 1, ns, duration_day_ns(r, anchor));
      result = duration_balance(r, ns, 3);
      if (!largest) {
        result.fields[0] = months / 12;
        months %= 12;
      }
      result.fields[1] = months;
    } else {
      result = duration_balance(r, ns, largest);
    }
    duration_validate(r, &result);
  } else {
    TemporalDuration other = duration_from(r, arg);
    result = duration_add(r, d, &other, named(name, "subtract"));
  }
  return temporal_create(r, T_DURATION, &result);
}

static ZxValue temporal_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue self = fn.heap->items[0], name = fn.heap->items[1];
  int kind = temporal_kind(self);
  if (kind < 0) {
    property_error(r, "incompatible Temporal receiver");
  }
  ZxValue arg = temporal_arg(args, n, 0);
  if (named(name, "toString") || named(name, "toJSON") ||
      named(name, "toLocaleString")) {
    return temporal_string(r, self, named(name, "toString") ? arg : zx_void());
  }
  if (named(name, "valueOf")) {
    property_error(r, "cannot convert a Temporal value to a number");
  }
  if (kind == T_DURATION) {
    return temporal_duration_method(r, self.heap->data, name, arg);
  }
  IsoTime t = *(IsoTime *)self.heap->data;
  if (named(name, "equals")) {
    IsoTime b = temporal_from_iso(r, kind, arg);
    return zx_boolean(!temporal_compare(t, b) &&
                      (kind != T_ZONED || (t.offset == b.offset && t.utc == b.utc)));
  }
  if (named(name, "since") || named(name, "until")) {
    IsoTime b = temporal_from_iso(r, kind, arg);
    return temporal_difference(r, kind, t, b, temporal_arg(args, n, 1),
                               named(name, "since"));
  }
  if (named(name, "add") || named(name, "subtract")) {
    TemporalDuration d = duration_from(r, arg);
    t = temporal_add(r, kind, t, &d, named(name, "subtract"), temporal_arg(args, n, 1));
  } else if (named(name, "with")) {
    t = temporal_bag(r, kind, arg, temporal_arg(args, n, 1), &t, NULL);
  } else if (named(name, "withCalendar")) {
    if (arg.type == ZX_VOID) {
      property_error(r, "calendar is required");
    }
    temporal_calendar(r, arg, 1);
  } else if (named(name, "withPlainTime") ||
             (named(name, "toPlainDateTime") && kind == T_DATE)) {
    t.time = arg.type == ZX_VOID ? 0 : temporal_from_iso(r, T_TIME, arg).time;
    if (kind == T_ZONED) {
      iso_utc(r, t);
    } else {
      kind = T_DATETIME;
    }
  } else if (named(name, "toZonedDateTime")) {
    ZxValue zone = arg;
    if (kind == T_DATE && proxy_object(arg) && temporal_kind(arg) != T_ZONED) {
      zone = read_field(r, arg, "timeZone");
      ZxValue clock = read_field(r, arg, "plainTime");
      if (clock.type != ZX_VOID) {
        t.time = temporal_from_iso(r, T_TIME, clock).time;
      }
    }
    iso_set_zone(r, &t, zone);
    if (kind == T_DATETIME) {
      temporal_disambiguation(r, temporal_arg(args, n, 1));
    }
    iso_utc(r, t);
    kind = T_ZONED;
  } else if (named(name, "getTimeZoneTransition")) {
    ZxValue direction =
        arg.type == ZX_STRING ? arg : temporal_option(r, arg, "direction");
    if (arg.type == ZX_VOID || zx_is_symbol(direction)) {
      property_error(r, "transition direction is required");
    }
    if (!named(direction, "next") && !named(direction, "previous")) {
      temporal_range(r, "invalid transition direction");
    }
    // Neither UTC nor fixed offsets have transitions.
    return zx_null();
  } else if (named(name, "toPlainYearMonth")) {
    t.date.day = 1;
    kind = T_YEAR_MONTH;
  } else if (named(name, "toPlainMonthDay")) {
    t.date.year = 1972;
    kind = T_MONTH_DAY;
  } else if (named(name, "toPlainDate") &&
             (kind == T_MONTH_DAY || kind == T_YEAR_MONTH)) {
    if (!proxy_object(arg)) {
      property_error(r, "expected date fields");
    }
    const char *key = kind == T_MONTH_DAY ? "year" : "day";
    ZxValue field = read_field(r, arg, key);
    if (field.type == ZX_VOID) {
      property_error(r, "missing date field");
    }
    if (kind == T_MONTH_DAY) {
      t.date.year = temporal_int(r, field, -271821, 275760);
    } else {
      t.date.day = temporal_component(r, field, 1, 31, 0);
    }
    int last = iso_days(t.date.year, t.date.month);
    if (t.date.day > last) {
      t.date.day = last;
    }
    iso_validate(r, t.date);
    kind = T_DATE;
  } else if (named(name, "round")) {
    int direct = arg.type == ZX_STRING;
    int unit = temporal_required_unit(r, arg, "smallestUnit");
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
    if (kind == T_ZONED && unit == 3) {
      iso_day_boundaries(r, t);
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
  if (named(key, "era") || named(key, "eraYear")) {
    // ISO 8601 uses signed years and has no calendar eras.
    return zx_void();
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
  if (named(key, "yearOfWeek") || named(key, "weekOfYear")) {
    // The Thursday of an ISO week is always in its week-numbering year.
    int day = iso_day(date);
    int thursday = day + 3 - ((day + 3) % 7 + 7) % 7;
    int year = date.year;
    if (thursday < iso_january(year)) {
      year--;
    } else if (thursday >= iso_january(year + 1)) {
      year++;
    }
    return zx_number(named(key, "yearOfWeek") ? year
                                              : (thursday - iso_january(year)) / 7 + 1);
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
    iso_day_boundaries(r, t);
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

/* This runtime represents the system zone by its UTC offset at the time of
 * the clock read. Use the same host conversion as Date and preserve the
 * fractional second from that single reading. */
static ZxValue temporal_now(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  int kind = (int)fn.heap->items[0].number;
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
  if (kind == T_INSTANT) {
    return temporal_create(r, kind, &t);
  }
  ZxValue zone = temporal_arg(args, n, 0);
  if (kind == T_ZONE_ID || zone.type == ZX_VOID) {
    struct tm local;
    zx_local_time(stamp.tv_sec, &local);
    t.offset = (int)(local_offset(stamp.tv_sec, &local) / 60);
    t.utc = !t.offset;
  } else {
    iso_set_zone(r, &t, zone);
  }
  if (kind == T_ZONE_ID) {
    char offset[16];
    iso_offset_text(offset, t.offset);
    return zx_utf8(r, t.utc ? "UTC" : offset);
  }
  iso_shift(r, &t, t.offset * NS_MINUTE);
  if (kind != T_ZONED) {
    t.utc = t.offset = 0;
    if (kind == T_DATE) {
      t.time = 0;
    }
    if (kind == T_TIME) {
      t.date = (IsoDate){1972, 1, 1};
    }
  }
  return temporal_create(r, kind, &t);
}

static void temporal_put(ZxRuntime *r, ZxValue object, const char *name,
                         ZxValue value) {
  ZxValue key = zx_utf8(r, name);
  put_field(r, object, key, value);
  save_state(r, object, key, (PropertyState){.flags = PROP_CONFIG | PROP_WRITE});
}

static void temporal_tag(ZxRuntime *r, ZxValue object, const char *tag) {
  ZxValue key = well_known_key(r, "toStringTag");
  put_field(r, object, key, zx_utf8(r, tag));
  save_state(r, object, key, (PropertyState){.flags = PROP_CONFIG});
}

static ZxValue temporal_namespace(ZxRuntime *r) {
  if (r->temporal.type != ZX_VOID) {
    return r->temporal;
  }
  r->temporal = zx_object(r, NULL, NULL, 0);
  temporal_tag(r, r->temporal, "Temporal");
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
    temporal_tag(r, proto, name);
    const char *statics[] = {"@@hasInstance", "from", "compare", "fromEpochNanoseconds",
                             "fromEpochMilliseconds"};
    int count = kind == T_INSTANT ? 5 : kind == T_MONTH_DAY ? 2 : 3;
    for (int j = 0; j < count; j++) {
      ZxValue captures[] = {zx_number(kind), zx_utf8(r, statics[j])};
      temporal_put(r, fields, statics[j],
                   zx_native_closure(r, temporal_static, captures, 2));
    }
    temporal_properties(r, proto, kind, 0, "toString toJSON toLocaleString valueOf");
    if (kind == T_DURATION) {
      temporal_properties(r, proto, kind, 1,
                          "years months weeks days hours minutes seconds milliseconds "
                          "microseconds nanoseconds blank sign");
      temporal_properties(r, proto, kind, 0,
                          "total abs negated with add subtract round");
      continue;
    }
    temporal_properties(r, proto, kind, 0, "equals");
    if (kind != T_MONTH_DAY) {
      temporal_properties(r, proto, kind, 0, "add subtract since until");
    }
    if (kind != T_INSTANT) {
      temporal_properties(r, proto, kind, 0, "with");
    }
    if (kind == T_DATE || kind == T_DATETIME || kind == T_ZONED) {
      temporal_properties(r, proto, kind, 0, "withCalendar");
    }
    if (kind == T_DATE || kind == T_DATETIME) {
      temporal_properties(r, proto, kind, 0, "toZonedDateTime");
    }
    if (kind == T_DATE) {
      temporal_properties(r, proto, kind, 0,
                          "toPlainDateTime toPlainYearMonth toPlainMonthDay");
    }
    if (kind == T_MONTH_DAY || kind == T_YEAR_MONTH) {
      temporal_properties(r, proto, kind, 0, "toPlainDate");
    }
    if (kind != T_TIME && kind != T_INSTANT) {
      temporal_properties(r, proto, kind, 1, "monthCode calendarId");
      if (kind != T_MONTH_DAY) {
        temporal_properties(
            r, proto, kind, 1,
            "year month daysInMonth daysInYear monthsInYear inLeapYear era eraYear");
      }
      if (kind != T_YEAR_MONTH) {
        temporal_properties(r, proto, kind, 1, "day");
      }
      if (kind != T_MONTH_DAY && kind != T_YEAR_MONTH) {
        temporal_properties(r, proto, kind, 1,
                            "dayOfWeek dayOfYear daysInWeek yearOfWeek weekOfYear");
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
      temporal_properties(r, proto, kind, 0, "toPlainDate toPlainTime withPlainTime");
    }
    if (kind == T_INSTANT || kind == T_ZONED) {
      temporal_properties(r, proto, kind, 1, "epochMilliseconds epochNanoseconds");
    }
    if (kind == T_INSTANT) {
      temporal_properties(r, proto, kind, 0, "toZonedDateTimeISO");
    }
    if (kind == T_ZONED) {
      temporal_properties(r, proto, kind, 1,
                          "timeZoneId offset offsetNanoseconds hoursInDay");
      temporal_properties(
          r, proto, kind, 0,
          "withTimeZone startOfDay toInstant toPlainDateTime getTimeZoneTransition");
    }
  }
  ZxValue now = zx_object(r, NULL, NULL, 0);
  temporal_tag(r, now, "Temporal.Now");

  static const struct {
    const char *name;
    int kind;
  } clocks[] = {{"instant", T_INSTANT},           {"timeZoneId", T_ZONE_ID},
                {"plainDateISO", T_DATE},         {"plainTimeISO", T_TIME},
                {"plainDateTimeISO", T_DATETIME}, {"zonedDateTimeISO", T_ZONED}};

  for (size_t i = 0; i < sizeof clocks / sizeof *clocks; i++) {
    ZxValue kind = zx_number(clocks[i].kind);
    temporal_put(r, now, clocks[i].name, zx_native_closure(r, temporal_now, &kind, 1));
  }
  temporal_put(r, r->temporal, "Now", now);
  return r->temporal;
}
