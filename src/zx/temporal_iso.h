/* ISO calendar arithmetic. Splitting an instant at midnight keeps both parts
 * exact even at the limits of the Temporal epoch range. All local-date math
 * is independent of the machine's clock, time_t width and process time zone. */
#define NS_SECOND INT64_C(1000000000)
#define NS_MINUTE (60 * NS_SECOND)
#define NS_HOUR (60 * NS_MINUTE)
#define NS_DAY (24 * NS_HOUR)

typedef struct {
  int year, month, day;
} IsoDate;

typedef struct {
  IsoDate date;
  int64_t time;
  int offset, utc;
} IsoTime;

static _Noreturn void temporal_range(ZxRuntime *r, const char *message) {
  ZxValue text = zx_utf8(r, message);
  zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &text, 1));
}

static const char *temporal_ascii(ZxRuntime *r, ZxValue value, char *text,
                                  size_t capacity) {
  if (value.type != ZX_STRING) {
    property_error(r, "Temporal requires a string");
  }
  if (value.heap->length >= capacity) {
    temporal_range(r, "Temporal input too long");
  }
  for (size_t i = 0; i < value.heap->length; i++) {
    unsigned c = value.heap->text[i];
    if (!c || c > 127) {
      temporal_range(r, "invalid ISO character");
    }
    text[i] = (char)c;
  }
  text[value.heap->length] = 0;
  return text;
}

static ZxValue temporal_option(ZxRuntime *r, ZxValue options, const char *key) {
  if (options.type == ZX_VOID) {
    return zx_void();
  }
  if (options.type != ZX_OBJECT && options.type != ZX_FUNCTION &&
      options.type != ZX_USERDATA) {
    property_error(r, "expected a Temporal options object");
  }
  return read_field(r, options, key);
}

static int temporal_int(ZxRuntime *r, ZxValue value, int min, int max) {
  double n = trunc(zx_builtin_number(r, &value, 1).number);
  if (!(n >= min && n <= max)) {
    temporal_range(r, "Temporal component out of range");
  }
  return (int)n;
}

static int iso_identifier(const char *text, const char *lower) {
  while (*text && *lower) {
    char c = *text++;
    if ((c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c) != *lower++) {
      return 0;
    }
  }
  return !*text && !*lower;
}

static int iso_leap(int year) {
  return !(year % 4) && (year % 100 || !(year % 400));
}

static int iso_days(int year, int month) {
  static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month >= 1 && month <= 12 ? lengths[month - 1] + (month == 2 && iso_leap(year))
                                   : 0;
}

static int iso_january(int year) {
  int before = year - 1;
  return 365 * (year - 1970) + (int)floor(before / 4.0) - (int)floor(before / 100.0) +
         (int)floor(before / 400.0) - 477;
}

static int iso_day(IsoDate date) {
  int days = iso_january(date.year) + date.day - 1;
  for (int i = 1; i < date.month; i++) {
    days += iso_days(date.year, i);
  }
  return days;
}

static IsoDate iso_date(ZxRuntime *r, int64_t days) {
  if (days < -100000001 || days > 100000000) {
    temporal_range(r, "Temporal date outside the ISO range");
  }
  int y = 1970 + (int)floor((double)days / 365.2425);
  while (iso_january(y) > days) {
    y--;
  }
  while (iso_january(y + 1) <= days) {
    y++;
  }
  int day = (int)days - iso_january(y) + 1, month = 1;
  while (day > iso_days(y, month)) {
    day -= iso_days(y, month++);
  }
  return (IsoDate){y, month, day};
}

static void iso_validate(ZxRuntime *r, IsoDate date) {
  if (date.year < -271821 || date.year > 275760 || date.day < 1 ||
      date.day > iso_days(date.year, date.month) || iso_day(date) < -100000001 ||
      iso_day(date) > 100000000) {
    temporal_range(r, "invalid ISO date");
  }
}

static void iso_shift(ZxRuntime *r, IsoTime *t, int64_t delta) {
  int64_t time = t->time + delta;
  int64_t days = time / NS_DAY - (time % NS_DAY < 0);
  t->date = iso_date(r, iso_day(t->date) + days);
  t->time = time - days * NS_DAY;
}

static IsoTime iso_utc(ZxRuntime *r, IsoTime t) {
  iso_shift(r, &t, -t.offset * NS_MINUTE);
  int day = iso_day(t.date);
  if (day < -100000000 || (day == 100000000 && t.time)) {
    temporal_range(r, "instant outside the Temporal range");
  }
  t.offset = 0;
  t.utc = 1;
  return t;
}

static ZxValue iso_epoch(ZxRuntime *r, IsoTime t) {
  t = iso_utc(r, t);
  ZxValue days = zx_bigint_i64(r, iso_day(t.date));
  return big_binary(r, 0, big_binary(r, 2, days, zx_bigint_i64(r, NS_DAY)),
                    zx_bigint_i64(r, t.time));
}

static IsoTime iso_instant(ZxRuntime *r, ZxValue ns) {
  if (!big_data(ns)) {
    property_error(r, "epoch nanoseconds require a BigInt");
  }
  if (big_data(ns)->n > 3) {
    temporal_range(r, "instant outside the Temporal range");
  }
  ZxValue unit = zx_bigint_i64(r, NS_DAY);
  const BigInt *days = big_data(big_binary(r, 3, ns, unit));
  if (days->n > 1 || (days->n && days->words[0] > 100000000)) {
    temporal_range(r, "instant outside the Temporal range");
  }
  int64_t rem = (int64_t)big_low64(big_data(big_binary(r, 4, ns, unit)));
  IsoTime t = {.date = iso_date(r, (int64_t)big_low64(days)), .utc = 1};
  iso_shift(r, &t, rem);
  return iso_utc(r, t);
}

static int64_t iso_fraction(ZxRuntime *, const char **);

/* An offset in a timestamp can include fractional seconds. A fixed-offset
 * zone identifier, in contrast, has at most minute precision. */
static int64_t iso_offset_ns(ZxRuntime *r, const char **text, int allow_seconds) {
  const char *p = *text;
  if (*p != '+' && *p != '-') {
    temporal_range(r, "expected a numeric time zone");
  }
  int sign = *p++ == '-' ? -1 : 1;
  int h = date_digits(&p, 2), m = 0;
  int separated = *p == ':';
  int64_t subminute = 0;
  if (separated || (*p >= '0' && *p <= '9')) {
    p += separated;
    m = date_digits(&p, 2);
    if (allow_seconds && (separated ? *p == ':' : *p >= '0' && *p <= '9')) {
      p += separated;
      int second = date_digits(&p, 2);
      if (second < 0 || second > 59) {
        temporal_range(r, "invalid offset seconds");
      }
      subminute = second * NS_SECOND + iso_fraction(r, &p);
    }
  }
  if (h < 0 || h > 23 || m < 0 || m > 59) {
    temporal_range(r, "invalid time zone offset");
  }
  *text = p;
  return sign * (h * NS_HOUR + m * NS_MINUTE + subminute);
}

static void iso_zone(ZxRuntime *r, IsoTime *t, const char *id) {
  t->utc = iso_identifier(id, "utc") || iso_identifier(id, "etc/utc");
  if (t->utc) {
    t->offset = 0;
    return;
  }
  if (*id != '+' && *id != '-') {
    temporal_range(r, "Temporal supports UTC and numeric offsets");
  }
  t->offset = (int)(iso_offset_ns(r, &id, 0) / NS_MINUTE);
  if (*id) {
    temporal_range(r, "invalid time zone");
  }
}

static void iso_offset_text(char *s, int offset) {
  snprintf(s, 16, "%c%02d:%02d", offset < 0 ? '-' : '+', abs(offset) / 60,
           abs(offset) % 60);
}

static int64_t iso_fraction(ZxRuntime *r, const char **p) {
  int64_t fraction = 0;
  if (**p == '.' || **p == ',') {
    (*p)++;
    int digits = 0;
    while (**p >= '0' && **p <= '9') {
      if (++digits > 9) {
        temporal_range(r, "more than nine fractional digits");
      }
      fraction = fraction * 10 + *(*p)++ - '0';
    }
    if (!digits) {
      temporal_range(r, "missing fractional digits");
    }
    while (digits++ < 9) {
      fraction *= 10;
    }
  }
  return fraction;
}

static int64_t iso_clock(ZxRuntime *r, const char **text) {
  const char *p = *text;
  int h = date_digits(&p, 2), m = 0, s = 0;
  int separators = *p == ':', seconds = 0;
  if (separators || (*p >= '0' && *p <= '9')) {
    p += separators;
    m = date_digits(&p, 2);
    if (separators ? *p == ':' : *p >= '0' && *p <= '9') {
      p += separators;
      s = date_digits(&p, 2);
      seconds = 1;
    }
  }
  if (!seconds && (*p == '.' || *p == ',')) {
    temporal_range(r, "expected seconds");
  }
  if (h < 0 || h > 23 || m < 0 || m > 59 || s < 0 || s > 60) {
    temporal_range(r, "invalid ISO time");
  }
  if (s == 60) {
    s = 59;
  }
  int64_t ns = iso_fraction(r, &p);
  *text = p;
  return h * NS_HOUR + m * NS_MINUTE + s * NS_SECOND + ns;
}

/* UTC and fixed-offset zones have one possible offset at every wall time.
 * Only "use" lets a conflicting timestamp offset determine the instant. */
static void iso_resolve_offset(ZxRuntime *r, IsoTime *t, int64_t ns, ZxValue mode) {
  int64_t delta = t->offset * NS_MINUTE - ns;
  if (named(mode, "use")) {
    iso_shift(r, t, delta);
  } else if (!named(mode, "ignore") && !named(mode, "prefer")) {
    if (mode.type != ZX_VOID && !named(mode, "reject")) {
      temporal_range(r, "invalid offset option");
    }
    if (delta) {
      temporal_range(r, "time zone offset mismatch");
    }
  }
}

static IsoTime iso_parse(ZxRuntime *r, const char *p, int kind, ZxValue offset_mode) {
  IsoTime t = {.date = {1972, 1, 1}};
  size_t leading = strspn(p, "0123456789");
  int date_prefix =
      *p == '+' || *p == '-' || leading >= 8 || (leading == 4 && p[4] == '-');
  int time_only = kind == T_TIME && !date_prefix;
  // An unprefixed time must not also be a valid month-day or year-month.
  if (time_only && (leading == 4 || leading == 6)) {
    const char *digits = p;
    int first = date_digits(&digits, 2), second = date_digits(&digits, 2);
    int month = leading == 6 ? date_digits(&digits, 2) : 0;
    if ((leading == 4 && second > 0 && second <= iso_days(1972, first)) ||
        (month >= 1 && month <= 12)) {
      temporal_range(r, "ambiguous ISO time, use a T prefix");
    }
  }
  int month_day = kind == T_MONTH_DAY && (!strncmp(p, "--", 2) || leading == 2 ||
                                          (leading == 4 && p[4] != '-'));
  if (month_day) {
    if (!strncmp(p, "--", 2)) {
      p += 2;
    }
    t.date.month = date_digits(&p, 2);
    if (*p == '-') {
      p++;
    }
    t.date.day = date_digits(&p, 2);
  } else if (!time_only) {
    int sign = *p == '-' ? -1 : 1;
    int extended = *p == '+' || *p == '-';
    p += extended;
    int year = date_digits(&p, extended ? 6 : 4);
    if (year < 0 || (sign < 0 && !year)) {
      temporal_range(r, "invalid ISO year");
    }
    t.date.year = year * sign;
    int separators = *p == '-';
    p += separators;
    t.date.month = date_digits(&p, 2);
    if (kind != T_YEAR_MONTH || *p == '-' || (*p >= '0' && *p <= '9')) {
      if (separators && *p++ != '-') {
        temporal_range(r, "invalid ISO date separator");
      }
      t.date.day = date_digits(&p, 2);
    }
  }
  iso_validate(r, t.date);
  int has_time = *p == 'T' || *p == 't' || (!time_only && *p == ' ');
  if (has_time) {
    p++;
  }
  if (has_time || time_only) {
    t.time = iso_clock(r, &p);
  } else if (kind == T_TIME || kind == T_INSTANT) {
    temporal_range(r, "missing ISO time");
  }
  int has_offset = *p == '+' || *p == '-' || *p == 'Z' || *p == 'z';
  if (has_offset && !has_time && !time_only) {
    temporal_range(r, "offset without time");
  }
  int64_t offset_ns = 0;
  int exact_utc = *p == 'Z' || *p == 'z';
  if (exact_utc) {
    if (kind != T_INSTANT && kind != T_ZONED && kind != T_ZONE_ID) {
      temporal_range(r, "unexpected UTC designator");
    }
    p++;
    t.utc = 1;
  } else if (has_offset) {
    offset_ns = iso_offset_ns(r, &p, 1);
    t.offset = (int)(offset_ns / NS_MINUTE);
  }
  int zone = 0, calendar = 0, critical_calendar = 0;
  while (*p == '[') {
    const char *start = ++p, *end = strchr(start, ']');
    int critical = *start == '!';
    if (critical) {
      start++;
    }
    if (!end || end <= start || end - start > 255) {
      temporal_range(r, "invalid ISO annotation");
    }
    char part[256];
    memcpy(part, start, (size_t)(end - start));
    part[end - start] = 0;
    if (!strchr(part, '=')) {
      if (zone++) {
        temporal_range(r, "duplicate time zone");
      }
      if (kind == T_ZONE_ID || kind == T_ZONED) {
        iso_zone(r, &t, part);
        if (kind == T_ZONED && exact_utc) {
          iso_shift(r, &t, t.offset * NS_MINUTE);
        } else if (kind == T_ZONED && has_offset) {
          iso_resolve_offset(r, &t, offset_ns, offset_mode);
        }
      }
    } else if (!strncmp(part, "u-ca=", 5)) {
      if (!part[5] || (calendar && (critical_calendar || critical))) {
        temporal_range(r, "invalid calendar annotation");
      }
      if (!calendar && kind != T_INSTANT && kind != T_TIME && kind != T_ZONE_ID &&
          !iso_identifier(part + 5, "iso8601")) {
        temporal_range(r, "only the ISO 8601 calendar is supported");
      }
      calendar = 1;
      critical_calendar = critical;
    } else if (critical || part[0] == '=' || !strchr(part, '=')[1]) {
      temporal_range(r, "invalid or unsupported ISO annotation");
    }
    p = end + 1;
  }
  if (*p || (kind == T_INSTANT && !has_offset) || (kind == T_ZONED && !zone) ||
      (kind == T_ZONE_ID && !zone && !has_offset)) {
    temporal_range(r, "invalid ISO string");
  }
  if (kind == T_ZONE_ID && !zone && offset_ns % NS_MINUTE) {
    temporal_range(r, "sub-minute precision in a fixed-offset zone");
  }
  if (kind == T_ZONED) {
    iso_utc(r, t);
  }
  if (kind == T_INSTANT) {
    t.offset = 0;
    iso_shift(r, &t, -offset_ns);
    t = iso_utc(r, t);
  }
  if (kind == T_MONTH_DAY) {
    t.date.year = 1972;
  }
  if (kind == T_YEAR_MONTH) {
    t.date.day = 1;
  }
  if (kind == T_TIME) {
    t.date = (IsoDate){1972, 1, 1};
  }
  if (kind == T_DATE || kind == T_MONTH_DAY || kind == T_YEAR_MONTH) {
    t.time = 0;
  }
  if (kind != T_ZONED && kind != T_ZONE_ID) {
    t.offset = 0;
  }
  return t;
}

static void iso_set_zone(ZxRuntime *r, IsoTime *t, ZxValue zone) {
  if (temporal_kind(zone) == T_ZONED) {
    const IsoTime *source = zone.heap->data;
    t->offset = source->offset;
    t->utc = source->utc;
    return;
  }
  char text[512];
  const char *p = temporal_ascii(r, zone, text, sizeof text);
  if ((*p >= '0' && *p <= '9') || strchr(text, '[')) {
    IsoTime parsed = iso_parse(r, p, T_ZONE_ID, zx_void());
    t->offset = parsed.offset;
    t->utc = parsed.utc;
  } else {
    iso_zone(r, t, p);
  }
}
