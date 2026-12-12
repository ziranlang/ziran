#ifndef ZIRAN_TIME_H
#define ZIRAN_TIME_H
#include <ziran_value.h>
#include <math.h>
#include <stdio.h>

typedef long clock_t;
typedef long time_t;
#define CLOCKS_PER_SEC 1000000L

struct tm {
  int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};

double __zxv_c_clock(void);

static inline clock_t clock(void) {
  return (clock_t)__zxv_c_clock();
}

static inline time_t time(time_t *out) {
  time_t now = (time_t)floor(zxv_now() / 1000.0);
  if (out) {
    *out = now;
  }
  return now;
}

static inline double difftime(time_t later, time_t earlier) {
  return (double)later - (double)earlier;
}

/* Count Gregorian days relative to 1970-01-01. Floor division also handles
 * instants before the epoch and years before 1 CE. */
static inline long __year_start(long year) {
  long n = year - 1;
  return n * 365 + (long)floor(n / 4.0) - (long)floor(n / 100.0) +
         (long)floor(n / 400.0) - 719162;
}

static inline int __month_length(long year, int month) {
  static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return lengths[month] +
         (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static inline struct tm *gmtime(const time_t *timer) {
  static struct tm result;
  long days = (long)floor(*timer / 86400.0);
  long year = 1970 + (long)floor(days / 365.2425);
  if (year < INT_MIN + 1900L || year > INT_MAX + 1900L) {
    return NULL;
  }
  while (__year_start(year) > days) {
    year--;
  }
  while (__year_start(year + 1) <= days) {
    year++;
  }
  int seconds = (int)(*timer - days * 86400L);
  result.tm_hour = seconds / 3600;
  result.tm_min = seconds / 60 % 60;
  result.tm_sec = seconds % 60;
  result.tm_year = year - 1900;
  result.tm_wday = ((days + 4) % 7 + 7) % 7;
  int day = days - __year_start(year), month = 0;
  result.tm_yday = day;
  while (day >= __month_length(year, month)) {
    day -= __month_length(year, month);
    month++;
  }
  result.tm_mon = month;
  result.tm_mday = day + 1;
  result.tm_isdst = 0;
  return &result;
}

static inline int __local_offset(time_t seconds) {
  zx_value local = zxv_local_time(seconds);
  return (int)zxv_as_number(zxv_get(local, __zxv_literal_string("offset"))) * 60;
}

static inline struct tm *localtime(const time_t *timer) {
  time_t local = *timer - __local_offset(*timer);
  struct tm *result = gmtime(&local);
  if (result) {
    result->tm_isdst = -1;
  }
  return result;
}

static inline time_t mktime(struct tm *t) {
  long years = (long)floor(t->tm_mon / 12.0);
  long year = t->tm_year + 1900L + years;
  long days = __year_start(year) + t->tm_mday - 1;
  for (int i = 0; i < t->tm_mon - 12 * years; i++) {
    days += __month_length(year, i);
  }
  time_t wall = days * 86400L + t->tm_hour * 3600L + t->tm_min * 60L + t->tm_sec;
  time_t utc = wall + __local_offset(wall);
  utc = wall + __local_offset(utc);
  struct tm *normalized = localtime(&utc);
  if (!normalized) {
    return -1;
  }
  *t = *normalized;
  return utc;
}

static inline int __time_field(char *buf, int spec, const struct tm *t) {
  static const char *days[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                               "Thursday", "Friday", "Saturday"};
  static const char *months[] = {"January",   "February", "March",    "April",
                                 "May",       "June",     "July",     "August",
                                 "September", "October",  "November", "December"};
  int year = t->tm_year + 1900, hour = t->tm_hour % 12;
  if (!hour) {
    hour = 12;
  }
  if (spec == 'a' || spec == 'A' || spec == 'b' || spec == 'B' || spec == 'h') {
    int day = spec == 'a' || spec == 'A';
    if (day ? (unsigned)t->tm_wday >= 7 : (unsigned)t->tm_mon >= 12) {
      return -1;
    }
    const char *name = day ? days[t->tm_wday] : months[t->tm_mon];
    int n = spec == 'A' || spec == 'B' ? strlen(name) : 3;
    memcpy(buf, name, n);
    buf[n] = 0;
    return n;
  }
  switch (spec) {
  case '%':
  case 'n':
  case 't':
    buf[0] = spec == 'n' ? '\n' : spec == 't' ? '\t' : '%';
    buf[1] = 0;
    return 1;
  case 'C':
    return snprintf(buf, 64, "%02d", year / 100);
  case 'Y':
    return snprintf(buf, 64, "%04d", year);
  case 'y':
    return snprintf(buf, 64, "%02d", year % 100);
  case 'j':
    return snprintf(buf, 64, "%03d", t->tm_yday + 1);
  case 'm':
    return snprintf(buf, 64, "%02d", t->tm_mon + 1);
  case 'e':
    return snprintf(buf, 64, "%2d", t->tm_mday);
  case 'd':
    return snprintf(buf, 64, "%02d", t->tm_mday);
  case 'H':
    return snprintf(buf, 64, "%02d", t->tm_hour);
  case 'I':
    return snprintf(buf, 64, "%02d", hour);
  case 'M':
    return snprintf(buf, 64, "%02d", t->tm_min);
  case 'S':
    return snprintf(buf, 64, "%02d", t->tm_sec);
  case 'p':
    return snprintf(buf, 64, "%s", t->tm_hour < 12 ? "AM" : "PM");
  case 'w':
    return snprintf(buf, 64, "%d", t->tm_wday);
  case 'u':
    return snprintf(buf, 64, "%d", t->tm_wday ? t->tm_wday : 7);
  case 'U':
    return snprintf(buf, 64, "%02d", (t->tm_yday + 7 - t->tm_wday) / 7);
  case 'W':
    return snprintf(buf, 64, "%02d", (t->tm_yday + 7 - (t->tm_wday + 6) % 7) / 7);
  case 'D':
  case 'x':
    return snprintf(buf, 64, "%02d/%02d/%02d", t->tm_mon + 1, t->tm_mday, year % 100);
  case 'F':
    return snprintf(buf, 64, "%04d-%02d-%02d", year, t->tm_mon + 1, t->tm_mday);
  case 'R':
    return snprintf(buf, 64, "%02d:%02d", t->tm_hour, t->tm_min);
  case 'r':
    return snprintf(buf, 64, "%02d:%02d:%02d %s", hour, t->tm_min, t->tm_sec,
                    t->tm_hour < 12 ? "AM" : "PM");
  case 'T':
  case 'X':
    return snprintf(buf, 64, "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
  case 'c': {
    char day[64], month[64];
    if (__time_field(day, 'a', t) < 0 || __time_field(month, 'b', t) < 0) {
      return -1;
    }
    return snprintf(buf, 64, "%s %s %2d %02d:%02d:%02d %04d", day, month, t->tm_mday,
                    t->tm_hour, t->tm_min, t->tm_sec, year);
  }
  case 'z':
  case 'Z':
    return 0;
  }
  return -1;
}

#define __time_format(name, unit)                                                      \
  static inline size_t name(unit *out, size_t capacity, const unit *fmt,               \
                            const struct tm *t) {                                      \
    size_t n = 0;                                                                      \
    while (*fmt) {                                                                     \
      if (n >= capacity)                                                               \
        return 0;                                                                      \
      if (*fmt != '%') {                                                               \
        out[n++] = *fmt++;                                                             \
        continue;                                                                      \
      }                                                                                \
      fmt++;                                                                           \
      if (*fmt == 'E' || *fmt == 'O')                                                  \
        fmt++;                                                                         \
      char text[64];                                                                   \
      int length = __time_field(text, *fmt++, t);                                      \
      if (length < 0 || length >= 64 || (size_t)length >= capacity - n)                \
        return 0;                                                                      \
      for (int i = 0; i < length; i++)                                                 \
        out[n++] = text[i];                                                            \
    }                                                                                  \
    if (n >= capacity)                                                                 \
      return 0;                                                                        \
    out[n] = 0;                                                                        \
    return n;                                                                          \
  }

__time_format(strftime, char) __time_format(wcsftime, wchar_t)
#undef __time_format

    static inline char *asctime(const struct tm *t) {
  static char buf[64];
  return strftime(buf, sizeof buf, "%c\n", t) ? buf : NULL;
}

static inline char *ctime(const time_t *timer) {
  struct tm *t = localtime(timer);
  return t ? asctime(t) : NULL;
}
#endif
