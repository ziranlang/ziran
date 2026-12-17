#include "date_methods.h"
#include "../../modules/time/gregorian.h"
#include "../../modules/time/zone.h"

static ZxValue first_locale(ZxRuntime *r, ZxValue locale);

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

/* Split UTC seconds into calendar fields without the host's time_t range. */
static void date_utc_parts(double seconds, struct tm *parts) {
  double days = floor(seconds / 86400), year;
  int clock = (int)(seconds - days * 86400), month, day;
  ziran_civil_from_days(days, &year, &month, &day);
  memset(parts, 0, sizeof *parts);
  parts->tm_year = (int)(year - 1900);
  parts->tm_mon = month - 1;
  parts->tm_mday = day;
  parts->tm_hour = clock / 3600;
  parts->tm_min = clock / 60 % 60;
  parts->tm_sec = clock % 60;
  parts->tm_wday = ziran_days_weekday(days);
  parts->tm_yday = (int)(days - ziran_days_from_civil(year, 1, 1));
}

/* The host zone database supplies only the offset at an instant. */
static double date_zone_offset(void *context, double utc) {
  (void)context;
  struct tm local;
  zx_local_time(utc, &local);
  return (double)local_offset(utc, &local);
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
  double days = ziran_days_from_civil(year, month + 1, v[2]);
  /* MakeTime rounds each term in milliseconds. Only MakeDate combines it
   * with the day count, which matters for large cancelling components. */
  double clock = v[3] * 3600000 + v[4] * 60000 + v[5] * 1000 + v[6];
  double time = days * 86400000 + clock;
  if (utc || !isfinite(time) || fabs(time) > 8640000086400000.0) {
    return date_clip(time);
  }
  /* A repeated wall time takes its earlier instant; a skipped one moves
   * forward by the gap, as UTC(t) requires. */
  double seconds = floor(time / 1000);
  double instant = ziran_zone_compatible(seconds, date_zone_offset, NULL);
  return date_clip(instant * 1000 + (time - seconds * 1000));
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

static const char *const date_weekdays[] = {"Sun", "Mon", "Tue", "Wed",
                                            "Thu", "Fri", "Sat"};
static const char *const date_months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

static int date_token(const char **p, const char *const *tokens, int count) {
  for (int i = 0; i < count; i++) {
    if (!strncmp(*p, tokens[i], 3)) {
      *p += 3;
      return i;
    }
  }
  return -1;
}

/* Date.parse must also accept the two English forms produced by toString
 * and toUTCString. The numeric GMT offset identifies the instant even in a
 * local clock fold. The parenthesized display name is only a label. */
static double date_parse(const char *p) {
  if (*p == '-' || *p == '+' || (*p >= '0' && *p <= '9')) {
    return date_parse_iso(p);
  }
  if (date_token(&p, date_weekdays, 7) < 0) {
    return NAN;
  }
  int utc = *p == ',';
  p += utc;
  if (*p++ != ' ') {
    return NAN;
  }
  int first = utc ? date_digits(&p, 2) : date_token(&p, date_months, 12);
  if (first < 0 || *p++ != ' ') {
    return NAN;
  }
  int month = utc ? date_token(&p, date_months, 12) : first;
  int day = utc ? first : date_digits(&p, 2);
  if (month < 0 || day < 1 || day > 31 || *p++ != ' ') {
    return NAN;
  }
  int negative = *p == '-';
  p += negative;
  int digits = 0;
  while (digits < 6 && p[digits] >= '0' && p[digits] <= '9') {
    digits++;
  }
  int year = date_digits(&p, digits);
  if (digits < 4 || *p++ != ' ') {
    return NAN;
  }
  int hour = date_digits(&p, 2);
  if (hour < 0 || hour > 23 || *p++ != ':') {
    return NAN;
  }
  int minute = date_digits(&p, 2);
  if (minute < 0 || minute > 59 || *p++ != ':') {
    return NAN;
  }
  int second = date_digits(&p, 2);
  if (second < 0 || second > 59 || strncmp(p, " GMT", 4)) {
    return NAN;
  }
  p += 4;
  if (!utc) {
    if (*p != '+' && *p != '-') {
      return NAN;
    }
    int sign = *p++ == '+' ? 1 : -1;
    int hours = date_digits(&p, 2);
    int minutes = date_digits(&p, 2);
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59) {
      return NAN;
    }
    minute -= sign * (hours * 60 + minutes);
    if (!strncmp(p, " (", 2) && p[strlen(p) - 1] == ')') {
      p += strlen(p);
    }
  }
  double fields[] = {negative ? -year : year, month, day, hour, minute, second, 0};
  return *p ? NAN : date_make(fields, 1);
}

static int date_split(double time, int utc, struct tm *parts, double v[7]) {
  if (!isfinite(time)) {
    return 0;
  }
  double seconds = floor(time / 1000);
  if (utc) {
    date_utc_parts(seconds, parts);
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
  int iso = !strcmp(method, "toISOString");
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
    if (iso) {
      numeric_range_error(r, "Invalid time value");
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
  if (iso) {
    snprintf(out, sizeof out, "%s-%02d-%02dT%02d:%02d:%02d.%03dZ", year, t.tm_mon + 1,
             t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, (int)v[6]);
  } else if (gmt) {
    snprintf(out, sizeof out, "%s, %02d %s %s %02d:%02d:%02d GMT",
             date_weekdays[t.tm_wday], t.tm_mday, date_months[t.tm_mon], year,
             t.tm_hour, t.tm_min, t.tm_sec);
  } else {
    if (locale) {
      ZxValue tag = n ? first_locale(r, args[0]) : zx_void();
      int us = tag.type == ZX_VOID || named(tag, "en-US") || named(tag, "en");
      if (us) {
        snprintf(day, sizeof day, "%d/%d/%d", t.tm_mon + 1, t.tm_mday, y);
        snprintf(clock, sizeof clock, "%d:%02d:%02d %s", (t.tm_hour + 11) % 12 + 1,
                 t.tm_min, t.tm_sec, t.tm_hour < 12 ? "AM" : "PM");
      } else if (named(tag, "en-GB") || named(tag, "de-DE") || named(tag, "de")) {
        if (named(tag, "en-GB")) {
          snprintf(day, sizeof day, "%02d/%02d/%s", t.tm_mday, t.tm_mon + 1, year);
        } else {
          snprintf(day, sizeof day, "%d.%d.%d", t.tm_mday, t.tm_mon + 1, y);
        }
        snprintf(clock, sizeof clock, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
      } else {
        zx_error("unsupported date locale");
      }
    } else {
      snprintf(day, sizeof day, "%s %s %02d %s", date_weekdays[t.tm_wday],
               date_months[t.tm_mon], t.tm_mday, year);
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

static ZxValue temporal_from_milliseconds(ZxRuntime *, int64_t);

/* Unlike the other Date methods, toJSON and Symbol.toPrimitive are generic.
 * Both look up conversion methods on the actual receiver. */
static ZxValue date_json(ZxRuntime *r, ZxValue receiver) {
  if (receiver.type == ZX_NULL || receiver.type == ZX_VOID) {
    property_error(r, "missing Date.toJSON receiver");
  }
  ZxValue obj = reflection_builtin(r, ZX_BUILTIN_OBJECT, &receiver, 1);
  ZxValue live[] = {obj, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue value = ordinary_primitive(r, obj, 0), result = zx_null();
  if (value.type != ZX_NUMBER || isfinite(value.number)) {
    live[1] = zx_get(r, obj, zx_utf8(r, "toISOString"));
    if (live[1].type != ZX_FUNCTION) {
      property_error(r, "toISOString is not callable");
    }
    result = invoke_with_receiver(r, live[1], obj, NULL, 0);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue date_dispatch(ZxRuntime *r, ZxValue receiver, ZxValue operation,
                             const ZxValue *args, size_t n) {
  if (zx_is_symbol(operation)) {
    if (!proxy_object(receiver)) {
      property_error(r, "expected an object for Date conversion");
    }
    ZxValue hint = n ? args[0] : zx_void();
    int string_first = named(hint, "string") || named(hint, "default");
    if (!string_first && !named(hint, "number")) {
      property_error(r, "invalid Date conversion hint");
    }
    return primitive_from_methods(r, receiver, string_first);
  }
  const DateMethod *method = &date_methods[(int)operation.number];
  const char *name = method->name;
  if (!strcmp(name, "toJSON")) {
    return date_json(r, receiver);
  }
  double *time = zx_userdata_data(receiver, &date_class);
  if (!time) {
    property_error(r, "expected a Date receiver");
  }
  if (method->result == ZX_STRING) {
    return date_string(r, *time, name, args, n);
  }
  if (!strcmp(name, "toTemporalInstant")) {
    if (!isfinite(*time)) {
      ZxValue message = zx_utf8(r, "invalid Date for Temporal.Instant");
      zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
    }
    return temporal_from_milliseconds(r, (int64_t)*time);
  }
  if (!strcmp(name, "valueOf") || !strcmp(name, "getTime")) {
    return zx_number(*time);
  }
  if (!strcmp(name, "setTime")) {
    double value = n ? property_number(r, args[0]) : NAN;
    return zx_number(*time = date_clip(value));
  }
  int set = name[0] == 's';
  int utc = !strncmp(name + 3, "UTC", 3);
  const char *part = name + (utc ? 6 : 3);
  /* Snapshot before ToNumber. A conversion may change the stored date even
   * when an invalid original time makes this setter return NaN. */
  double original = *time, converted[4];
  size_t count = n < (size_t)method->arity ? n : (size_t)method->arity;
  for (size_t i = 0; i < count; i++) {
    converted[i] = property_number(r, args[i]);
  }
  struct tm t;
  double v[7];
  if (!date_split(original, utc, &t, v)) {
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
  if (!count) {
    return zx_number(*time = NAN);
  }
  for (size_t i = 0; i < count; i++) {
    v[index + i] = converted[i];
  }
  return zx_number(*time = date_make(v, utc));
}

static ZxValue date_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return date_dispatch(r, zx_void(), fn.heap->items[0], args, n);
}

static ZxValue date_function(ZxRuntime *r, ZxValue operation, const char *name,
                             int length) {
  ZxValue fn = zx_native_closure(r, date_method, &operation, 1);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name", zx_utf8(r, name), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(length), PROP_CONFIG);
  return fn;
}

static void initialize_date_prototype(ZxRuntime *r, ZxValue proto) {
  for (size_t i = 0; i < sizeof date_methods / sizeof *date_methods; i++) {
    const DateMethod *method = &date_methods[i];
    int length = !strncmp(method->name, "toLocale", 8) ? 0 : method->arity;
    ZxValue fn = date_function(r, zx_number(i), method->name, length);
    builtin_field(r, proto, method->name, fn, PROP_WRITE | PROP_CONFIG);
  }
  ZxValue symbol = well_known_key(r, "toPrimitive");
  put_field(r, proto, symbol, date_function(r, symbol, "[Symbol.toPrimitive]", 1));
  save_state(r, proto, symbol, (PropertyState){.flags = PROP_CONFIG});
}

static ZxValue date_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue fields = property_storage(r, args[0], count == 3);
  ZxValue key = property_key(r, args[1]);
  if (count == 3) {
    if (!record_write(r, fields, key, args[2], args[0])) {
      property_error(r, "cannot assign Date property");
    }
    return zx_void();
  }
  if (fields.type == ZX_VOID) {
    fields = intrinsic_prototype(r, zx_utf8(r, "Date"));
  }
  return read_record_as(r, fields, key, args[0]);
}

static ZxValue date_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t count) {
  double time = NAN;
  if (id == ZX_BUILTIN_DATE_STRING || (!count && id == ZX_BUILTIN_DATE)) {
    time = builtin_call(r, 18, NULL, 0).number;
    if (id == ZX_BUILTIN_DATE_STRING) {
      return date_string(r, time, "toString", NULL, 0);
    }
  } else if (id == ZX_BUILTIN_DATE_PARSE || (count == 1 && id == ZX_BUILTIN_DATE)) {
    ZxValue value = count ? args[0] : zx_void();
    double *original = zx_userdata_data(value, &date_class);
    if (id == ZX_BUILTIN_DATE && original) {
      time = *original;
    } else {
      value = id == ZX_BUILTIN_DATE_PARSE ? zx_text(r, value)
                                          : ordinary_primitive(r, value, -1);
      if (value.type == ZX_STRING) {
        size_t length;
        char *text = zx_to_utf8_bytes(r, value, &length);
        time = memchr(text, 0, length) ? NAN : date_parse(text);
        free(text);
      } else {
        time = date_clip(property_number(r, value));
      }
    }
  } else if (count) {
    double v[7] = {0, 0, 1};
    for (size_t i = 0; i < count && i < 7; i++) {
      v[i] = trunc(property_number(r, args[i]));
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
  ZxValue fields = zx_void();
  return zx_userdata(r, &date_class, data,
                     zx_native_closure(r, date_access, &fields, 1));
}
