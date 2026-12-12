#include "date_methods.h"

#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_PORTABLE) &&            \
    defined(__has_include)
#if __has_include(<unicode/udat.h>)
#include <dlfcn.h>
#include <unicode/udat.h>
#define ZX_ICU_ZONE 1
#define DATE_SYMBOL_TEXT(x) #x
#define DATE_SYMBOL(x) DATE_SYMBOL_TEXT(x)

/* Use the host timezone database's localized long name at the instant in
 * question. ICU renames its C entry points with the library ABI version. */
static void date_long_zone(double time, char *out, size_t size) {
  void *library = dlopen("libicui18n.so." U_ICU_VERSION_SHORT, RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    zx_error("cannot load ICU time zone data");
  }
  __typeof__(udat_open) *open_date = dlsym(library, DATE_SYMBOL(udat_open));
  __typeof__(udat_format) *format_date = dlsym(library, DATE_SYMBOL(udat_format));
  __typeof__(udat_close) *close_date = dlsym(library, DATE_SYMBOL(udat_close));
  if (!open_date || !format_date || !close_date) {
    dlclose(library);
    zx_error("missing ICU date operations");
  }
  UErrorCode error = U_ZERO_ERROR;
  const UChar pattern[] = {'z', 'z', 'z', 'z'};
  UChar name[128];
  UDateFormat *format =
      open_date(UDAT_PATTERN, UDAT_PATTERN, "en_US", NULL, 0, pattern, 4, &error);
  int length =
      U_SUCCESS(error) ? format_date(format, time, name, 128, NULL, &error) : 0;
  if (format) {
    close_date(format);
  }
  dlclose(library);
  if (U_FAILURE(error) || length < 1 || (size_t)length >= size) {
    zx_error("invalid ICU time zone name");
  }
  for (int i = 0; i < length; i++) {
    out[i] = (char)name[i];
  }
  out[length] = 0;
}

#undef DATE_SYMBOL
#undef DATE_SYMBOL_TEXT
#endif
#endif

/* ECMAScript time values are integral milliseconds relative to 1970-01-01.
 * Keep UTC calendar arithmetic independent of time_t and the process zone. */
static const ZxClass date_class = {"Date", free, NULL};

static double date_clip(double time) {
  return fabs(time) <= 8640000000000000.0 ? trunc(time) + 0.0 : NAN;
}

static double date_make(const double fields[7], int utc) {
  double v[7];
  for (int i = 0; i < 7; i++) {
    if (!isfinite(fields[i])) {
      return NAN;
    }
    v[i] = trunc(fields[i]);
  }
  double year = v[0] + floor(v[1] / 12);
  int month = (int)fmod(v[1], 12);
  if (month < 0) {
    month += 12;
  }
  static const int start[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  double before = year - 1;
  double days = 365 * (year - 1970) + floor(before / 4) - floor(before / 100) +
                floor(before / 400) - 477;
  days += start[month] + v[2] - 1;
  if (month >= 2 && !fmod(year, 4) && (fmod(year, 100) || !fmod(year, 400))) {
    days++;
  }
  double time = (((days * 24 + v[3]) * 60 + v[4]) * 60 + v[5]) * 1000 + v[6];
  if (utc || !isfinite(time) || fabs(time) > 8640000086400000.0) {
    return date_clip(time);
  }
  /* Interpret the normalized wall clock as local, including DST gaps and folds. */
  time_t seconds = (time_t)floor(time / 1000);
  struct tm *normalized = gmtime(&seconds);
  if (!normalized) {
    return NAN;
  }
  struct tm local = *normalized;
  local.tm_isdst = -1;
  return date_clip((double)mktime(&local) * 1000 + (time - floor(time / 1000) * 1000));
}

static int date_digits(const char **p, int count) {
  int value = 0;
  while (count--) {
    if (**p < '0' || **p > '9') {
      return -1;
    }
    value = value * 10 + *(*p)++ - '0';
  }
  return value;
}

/* ISO calendar dates without a time denote UTC. A time without an offset
 * denotes a local wall clock. Fractional seconds truncate at milliseconds. */
static double date_parse_iso(const char *p) {
  int extended = *p == '-' || *p == '+';
  int negative = *p == '-';
  p += extended;
  int year = date_digits(&p, extended ? 6 : 4);
  if (year < 0 || (negative && !year)) {
    return NAN;
  }
  double v[7] = {negative ? -year : year, 0, 1};
  if (*p == '-') {
    p++;
    v[1] = date_digits(&p, 2) - 1;
    if (v[1] < 0 || v[1] > 11) {
      return NAN;
    }
    if (*p == '-') {
      p++;
      v[2] = date_digits(&p, 2);
      if (v[2] < 1 || v[2] > 31) {
        return NAN;
      }
    }
  }
  if (!*p) {
    return date_make(v, 1);
  }
  if (*p != 'T' && *p != 't' && *p != ' ') {
    return NAN;
  }
  p++;
  v[3] = date_digits(&p, 2);
  if (v[3] < 0 || v[3] > 24 || *p++ != ':') {
    return NAN;
  }
  v[4] = date_digits(&p, 2);
  if (v[4] < 0 || v[4] > 59) {
    return NAN;
  }
  if (*p == ':') {
    p++;
    v[5] = date_digits(&p, 2);
    if (v[5] < 0 || v[5] > 59) {
      return NAN;
    }
    if (*p == '.') {
      p++;
      if (*p < '0' || *p > '9') {
        return NAN;
      }
      int scale = 100;
      while (*p >= '0' && *p <= '9') {
        v[6] += (*p++ - '0') * scale;
        scale /= 10;
      }
    }
  }
  if (v[3] == 24 && (v[4] || v[5] || v[6])) {
    return NAN;
  }
  if (!*p) {
    return date_make(v, 0);
  }
  if (*p == 'Z' || *p == 'z') {
    p++;
  } else if (*p == '+' || *p == '-') {
    int sign = *p++ == '+' ? 1 : -1;
    int hour = date_digits(&p, 2);
    if (*p == ':') {
      p++;
    }
    int minute = date_digits(&p, 2);
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
      return NAN;
    }
    v[4] -= sign * (60 * hour + minute);
  } else {
    return NAN;
  }
  return *p ? NAN : date_make(v, 1);
}

static int date_split(double time, int utc, struct tm *parts, double v[7]) {
  if (!isfinite(time)) {
    return 0;
  }
  double seconds = floor(time / 1000);
  if (utc) {
    time_t stamp = (time_t)seconds;
    struct tm *tmp = gmtime(&stamp);
    if (!tmp) {
      return 0;
    }
    *parts = *tmp;
  } else {
    zx_local_time(seconds, parts);
  }
  v[0] = parts->tm_year + 1900;
  v[1] = parts->tm_mon;
  v[2] = parts->tm_mday;
  v[3] = parts->tm_hour;
  v[4] = parts->tm_min;
  v[5] = parts->tm_sec;
  v[6] = time - seconds * 1000;
  return 1;
}

static ZxValue date_string(ZxRuntime *r, double time, const char *method,
                           const ZxValue *args, size_t n) {
  int iso = !strcmp(method, "toISOString") || !strcmp(method, "toJSON");
  int gmt = !strcmp(method, "toUTCString");
  int locale = !strncmp(method, "toLocale", 8);
  int utc = iso || gmt;
  if (locale && n > 1 && args[1].type == ZX_OBJECT) {
    ZxValue zone = zx_get(r, args[1], zx_utf8(r, "timeZone"));
    if (zone.type != ZX_VOID) {
      if (!named(zone, "UTC") && !named(zone, "GMT") && !named(zone, "Etc/UTC")) {
        zx_error("unsupported time zone");
      }
      utc = 1;
    }
  }
  struct tm t;
  double v[7];
  if (!date_split(time, utc, &t, v)) {
    if (!strcmp(method, "toJSON")) {
      return zx_null();
    }
    if (iso) {
      zx_error("Invalid time value");
    }
    return zx_utf8(r, "Invalid Date");
  }
  char out[256], year[24], day[64], clock[128];
  int y = (int)v[0];
  snprintf(year, sizeof year,
           iso && (y < 0 || y > 9999) ? "%+07d"
           : y < 0                    ? "%05d"
                                      : "%04d",
           y);
  static const char *const weekdays[] = {"Sun", "Mon", "Tue", "Wed",
                                         "Thu", "Fri", "Sat"};
  static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (iso) {
    snprintf(out, sizeof out, "%s-%02d-%02dT%02d:%02d:%02d.%03dZ", year, t.tm_mon + 1,
             t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, (int)v[6]);
  } else if (gmt) {
    snprintf(out, sizeof out, "%s, %02d %s %s %02d:%02d:%02d GMT", weekdays[t.tm_wday],
             t.tm_mday, months[t.tm_mon], year, t.tm_hour, t.tm_min, t.tm_sec);
  } else {
    if (locale) {
      int us = !n || args[0].type == ZX_VOID || named(args[0], "en-US") ||
               named(args[0], "en");
      if (us) {
        snprintf(day, sizeof day, "%d/%d/%d", t.tm_mon + 1, t.tm_mday, y);
        snprintf(clock, sizeof clock, "%d:%02d:%02d %s", (t.tm_hour + 11) % 12 + 1,
                 t.tm_min, t.tm_sec, t.tm_hour < 12 ? "AM" : "PM");
      } else if (named(args[0], "en-GB")) {
        snprintf(day, sizeof day, "%02d/%02d/%s", t.tm_mday, t.tm_mon + 1, year);
        snprintf(clock, sizeof clock, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
      } else {
        zx_error("unsupported date locale");
      }
    } else {
      snprintf(day, sizeof day, "%s %s %02d %s", weekdays[t.tm_wday], months[t.tm_mon],
               t.tm_mday, year);
      long offset = local_offset(floor(time / 1000), &t) / 60;
      char zone[64] = {0};
#ifdef ZX_ICU_ZONE
      date_long_zone(time, zone, sizeof zone);
#else
      strftime(zone, sizeof zone, "%Z", &t);
#endif
      const char *label = !strcmp(zone, "UTC") || !strcmp(zone, "GMT")
                              ? "Coordinated Universal Time"
                              : zone;
      snprintf(clock, sizeof clock, "%02d:%02d:%02d GMT%c%02ld%02ld (%s)", t.tm_hour,
               t.tm_min, t.tm_sec, offset < 0 ? '-' : '+', labs(offset) / 60,
               labs(offset) % 60, label);
    }
    if (strstr(method, "DateString")) {
      return zx_utf8(r, day);
    }
    if (strstr(method, "TimeString")) {
      return zx_utf8(r, clock);
    }
    snprintf(out, sizeof out, "%s%s%s", day, locale ? ", " : " ", clock);
  }
  return zx_utf8(r, out);
}

/* Every Date instant is an integral count of milliseconds. Multiplication
 * in BigInt preserves the full Date range, including dates outside int64
 * nanoseconds. Capture the time at conversion, independently of later setters. */
static const ZxClass instant_class = {"Temporal.Instant", free, NULL};

static ZxValue instant_string(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  double value = fn.heap->items[0].number;
  ZxValue iso = date_string(r, value, "toISOString", NULL, 0);
  size_t n = iso.heap->length - 1;
  while (n && iso.heap->text[n - 1] == '0') {
    n--;
  }
  if (n && iso.heap->text[n - 1] == '.') {
    n--;
  }
  return zx_binary(r, 0, zx_string(r, iso.heap->text, n), zx_utf8(r, "Z"));
}

static ZxValue instant_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  if (count != 2) {
    zx_error("Instant is immutable");
  }
  double value = *(double *)zx_userdata_data(args[0], &instant_class);
  if (named(args[1], "epochMilliseconds")) {
    return zx_number(value);
  }
  if (named(args[1], "epochNanoseconds")) {
    ZxValue ms = zx_bigint_i64(r, (int64_t)value);
    return big_binary(r, 2, ms, zx_bigint_i64(r, 1000000));
  }
  if (named(args[1], "toString") || named(args[1], "toJSON")) {
    ZxValue ms = zx_number(value);
    return zx_native_closure(r, instant_string, &ms, 1);
  }
  return zx_void();
}

static ZxValue date_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  double *time = zx_userdata_data(fn.heap->items[0], &date_class);
  const DateMethod *method = &date_methods[(int)fn.heap->items[1].number];
  const char *name = method->name;
  if (method->result == ZX_STRING) {
    return date_string(r, *time, name, args, n);
  }
  if (!strcmp(name, "toTemporalInstant")) {
    if (!isfinite(*time)) {
      zx_error("invalid Date for Temporal.Instant");
    }
    double *value = allocate(sizeof *value);
    *value = *time;
    return zx_userdata(r, &instant_class, value,
                       zx_native_closure(r, instant_access, NULL, 0));
  }
  if (!strcmp(name, "valueOf") || !strcmp(name, "getTime")) {
    return zx_number(*time);
  }
  if (!strcmp(name, "setTime")) {
    return zx_number(
        *time = date_clip(n && args[0].type == ZX_NUMBER ? args[0].number : NAN));
  }
  int set = name[0] == 's';
  int utc = !strncmp(name + 3, "UTC", 3);
  const char *part = name + (utc ? 6 : 3);
  struct tm t;
  double v[7];
  if (!date_split(*time, utc, &t, v)) {
    if (!set || strcmp(part, "FullYear")) {
      return zx_number(NAN);
    }
    date_split(0, 1, &t, v);
  }
  if (!strcmp(part, "Day")) {
    return zx_number(t.tm_wday);
  }
  if (!strcmp(part, "TimezoneOffset")) {
    return zx_number(-local_offset(floor(*time / 1000), &t) / 60);
  }
  static const char *const fields[] = {"FullYear", "Month",   "Date",        "Hours",
                                       "Minutes",  "Seconds", "Milliseconds"};
  size_t index = 0;
  while (index < 7 && strcmp(part, fields[index])) {
    index++;
  }
  if (index == 7) {
    zx_error("unknown Date component");
  }
  if (!set) {
    return zx_number(v[index]);
  }
  while (n > 1 && args[n - 1].type == ZX_VOID) {
    n--;
  }
  if (!n) {
    return zx_number(*time = NAN);
  }
  for (size_t i = 0; i < n && i < (size_t)method->arity; i++) {
    v[index + i] = args[i].type == ZX_NUMBER ? args[i].number : NAN;
  }
  return zx_number(*time = date_make(v, utc));
}

static ZxValue date_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  if (count == 2) {
    for (size_t i = 0; i < sizeof date_methods / sizeof *date_methods; i++) {
      if (named(args[1], date_methods[i].name)) {
        ZxValue capture[] = {args[0], zx_number(i)};
        return zx_native_closure(r, date_method, capture, 2);
      }
    }
  }
  return zx_void();
}

static ZxValue date_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t count) {
  double time = NAN;
  if (id == ZX_BUILTIN_DATE_STRING || (!count && id == ZX_BUILTIN_DATE)) {
    time = builtin_call(r, 18, NULL, 0).number;
    if (id == ZX_BUILTIN_DATE_STRING) {
      return date_string(r, time, "toString", NULL, 0);
    }
  } else if (id == ZX_BUILTIN_DATE_PARSE ||
             (count == 1 && id == ZX_BUILTIN_DATE && args[0].type == ZX_STRING)) {
    if (count && args[0].type == ZX_STRING) {
      char *text = zx_to_utf8(r, args[0]);
      time = date_parse_iso(text);
      free(text);
    }
  } else if (count == 1 && id == ZX_BUILTIN_DATE) {
    double *original = zx_userdata_data(args[0], &date_class);
    time = original                    ? *original
           : args[0].type == ZX_NUMBER ? date_clip(args[0].number)
                                       : NAN;
  } else if (count) {
    double v[7] = {0, 0, 1};
    for (size_t i = 0; i < count && i < 7; i++) {
      v[i] = args[i].type == ZX_NUMBER ? trunc(args[i].number) : NAN;
    }
    if (v[0] >= 0 && v[0] <= 99) {
      v[0] += 1900;
    }
    time = date_make(v, id == ZX_BUILTIN_DATE_UTC);
  }
  if (id != ZX_BUILTIN_DATE) {
    return zx_number(time);
  }
  double *data = allocate(sizeof *data);
  *data = time;
  return zx_userdata(r, &date_class, data, zx_native_closure(r, date_access, NULL, 0));
}
