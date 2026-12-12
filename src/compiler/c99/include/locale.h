#ifndef ZIRAN_LOCALE_H
#define ZIRAN_LOCALE_H
#include <string.h>
#include <limits.h>
#define LC_ALL 0
#define LC_COLLATE 1
#define LC_CTYPE 2
#define LC_MONETARY 3
#define LC_NUMERIC 4
#define LC_TIME 5

struct lconv {
  char *decimal_point, *thousands_sep, *grouping;
  char *int_curr_symbol, *currency_symbol, *mon_decimal_point;
  char *mon_thousands_sep, *mon_grouping, *positive_sign, *negative_sign;
  char int_frac_digits, frac_digits, p_cs_precedes, p_sep_by_space;
  char n_cs_precedes, n_sep_by_space, p_sign_posn, n_sign_posn;
  char int_p_cs_precedes, int_p_sep_by_space, int_n_cs_precedes, int_n_sep_by_space;
  char int_p_sign_posn, int_n_sign_posn;
};

/* The portable implementation has a single C locale. */
static inline char *setlocale(int category, const char *name) {
  if (category < LC_ALL || category > LC_TIME || (name && *name && strcmp(name, "C"))) {
    return NULL;
  }
  return "C";
}

static inline struct lconv *localeconv(void) {
  static struct lconv format = {
      ".",      "",       "",       "",       "",       "",       "",       "",
      "",       "",       CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX,
      CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX, CHAR_MAX};
  return &format;
}
#endif
