#ifndef ZIRAN_NUMERIC_TEXT_H
#define ZIRAN_NUMERIC_TEXT_H
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef ZX_PORTABLE
/* The C host keeps LC_NUMERIC in the initial C locale. C99 has no
   per-thread locale and a library must not mutate the process locale. */
typedef int NumericLocale;

static inline NumericLocale numeric_locale_enter(void) {
  return 0;
}

static inline void numeric_locale_leave(NumericLocale locale) {
  (void)locale;
}
#elif defined(_WIN32)
#include <string.h>

typedef struct {
  char *previous;
  int mode;
} NumericLocale;

/* The C runtime changes only the calling thread's display locale here.
   msvcrt.dll has no per-thread locale and returns -1, so its runners switch
   the process locale instead, and only when LC_NUMERIC is not already "C". */
static inline NumericLocale numeric_locale_enter(void) {
  int mode = _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
  const char *current = setlocale(LC_NUMERIC, NULL);
  if (mode < 0 && current && !strcmp(current, "C")) {
    return (NumericLocale){NULL, mode};
  }
  char *previous = current ? strdup(current) : NULL;
  if (!previous || !setlocale(LC_NUMERIC, "C")) {
    fputs("ziran: cannot select numeric locale\n", stderr);
    exit(EXIT_FAILURE);
  }
  return (NumericLocale){previous, mode};
}

static inline void numeric_locale_leave(NumericLocale locale) {
  if (locale.previous) {
    setlocale(LC_NUMERIC, locale.previous);
    free(locale.previous);
  }
  if (locale.mode >= 0) {
    _configthreadlocale(locale.mode);
  }
}
#else
typedef struct {
  locale_t selected, previous;
} NumericLocale;

/* Source and protocol numbers use a decimal point in every display locale. */
static inline NumericLocale numeric_locale_enter(void) {
  locale_t selected = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
  if (!selected) {
    fputs("ziran: cannot create numeric locale\n", stderr);
    exit(EXIT_FAILURE);
  }
  locale_t previous = uselocale(selected);
  if (!previous) {
    freelocale(selected);
    fputs("ziran: cannot select numeric locale\n", stderr);
    exit(EXIT_FAILURE);
  }
  return (NumericLocale){selected, previous};
}

static inline void numeric_locale_leave(NumericLocale locale) {
  uselocale(locale.previous);
  freelocale(locale.selected);
}
#endif

static inline double ascii_strtod(const char *s, char **end) {
  NumericLocale locale = numeric_locale_enter();
  double value = strtod(s, end);
  numeric_locale_leave(locale);
  return value;
}

static inline float ascii_strtof(const char *s, char **end) {
  NumericLocale locale = numeric_locale_enter();
  float value = strtof(s, end);
  numeric_locale_leave(locale);
  return value;
}

static inline long double ascii_strtold(const char *s, char **end) {
  NumericLocale locale = numeric_locale_enter();
  long double value = strtold(s, end);
  numeric_locale_leave(locale);
  return value;
}

static inline void ascii_shortest_double(double value, char *text, size_t capacity) {
  NumericLocale locale = numeric_locale_enter();
  for (int precision = 1; precision <= 17; precision++) {
    snprintf(text, capacity, "%.*g", precision, value);
    if (strtod(text, NULL) == value) {
      break;
    }
  }
  numeric_locale_leave(locale);
}

#endif
