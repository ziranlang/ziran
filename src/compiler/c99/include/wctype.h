#ifndef ZIRAN_WCTYPE_H
#define ZIRAN_WCTYPE_H
#include <__wide.h>
#include <ctype.h>
#include <string.h>

typedef unsigned int wctype_t;
typedef unsigned int wctrans_t;

/* Classification follows the portable C locale. */
static inline int iswalnum(wint_t c) {
  return c < 128 && isalnum((int)c);
}

static inline int iswalpha(wint_t c) {
  return c < 128 && isalpha((int)c);
}

static inline int iswblank(wint_t c) {
  return c < 128 && isblank((int)c);
}

static inline int iswcntrl(wint_t c) {
  return c < 128 && iscntrl((int)c);
}

static inline int iswdigit(wint_t c) {
  return c < 128 && isdigit((int)c);
}

static inline int iswgraph(wint_t c) {
  return c < 128 && isgraph((int)c);
}

static inline int iswlower(wint_t c) {
  return c < 128 && islower((int)c);
}

static inline int iswprint(wint_t c) {
  return c < 128 && isprint((int)c);
}

static inline int iswpunct(wint_t c) {
  return c < 128 && ispunct((int)c);
}

static inline int iswspace(wint_t c) {
  return c < 128 && isspace((int)c);
}

static inline int iswupper(wint_t c) {
  return c < 128 && isupper((int)c);
}

static inline int iswxdigit(wint_t c) {
  return c < 128 && isxdigit((int)c);
}

static inline wctype_t wctype(const char *name) {
  if (!strcmp(name, "alnum")) {
    return 1;
  }
  if (!strcmp(name, "alpha")) {
    return 2;
  }
  if (!strcmp(name, "blank")) {
    return 3;
  }
  if (!strcmp(name, "cntrl")) {
    return 4;
  }
  if (!strcmp(name, "digit")) {
    return 5;
  }
  if (!strcmp(name, "graph")) {
    return 6;
  }
  if (!strcmp(name, "lower")) {
    return 7;
  }
  if (!strcmp(name, "print")) {
    return 8;
  }
  if (!strcmp(name, "punct")) {
    return 9;
  }
  if (!strcmp(name, "space")) {
    return 10;
  }
  if (!strcmp(name, "upper")) {
    return 11;
  }
  if (!strcmp(name, "xdigit")) {
    return 12;
  }
  return 0;
}

static inline int iswctype(wint_t c, wctype_t cls) {
  switch (cls) {
  case 1:
    return iswalnum(c);
  case 2:
    return iswalpha(c);
  case 3:
    return iswblank(c);
  case 4:
    return iswcntrl(c);
  case 5:
    return iswdigit(c);
  case 6:
    return iswgraph(c);
  case 7:
    return iswlower(c);
  case 8:
    return iswprint(c);
  case 9:
    return iswpunct(c);
  case 10:
    return iswspace(c);
  case 11:
    return iswupper(c);
  case 12:
    return iswxdigit(c);
  default:
    return 0;
  }
}

static inline wint_t towlower(wint_t c) {
  return c < 128 ? (wint_t)tolower((int)c) : c;
}

static inline wint_t towupper(wint_t c) {
  return c < 128 ? (wint_t)toupper((int)c) : c;
}

static inline wctrans_t wctrans(const char *name) {
  return !strcmp(name, "tolower") ? 1 : !strcmp(name, "toupper") ? 2 : 0;
}

static inline wint_t towctrans(wint_t c, wctrans_t value) {
  return value == 1 ? towlower(c) : value == 2 ? towupper(c) : c;
}
#endif
