#ifndef ZIRAN_ZX_STRING_API_H
#define ZIRAN_ZX_STRING_API_H

/* The frontend and dynamic property reads agree on supported String methods.
 * The second parameter type repeats for a variadic signature. */
typedef struct {
  const char *name;
  size_t required, maximum;
  int first, second, result, optional;
} ZxStringMethod;

enum {
  ZX_REPLACEMENT = 100,
  ZX_LOCALES,
  ZX_PATTERN,
  ZX_MATCH_RESULT,
  ZX_MATCH_ITERATOR
};

static const ZxStringMethod zx_string_api[] = {
    {"at", 1, 1, ZX_NUMBER, 0, ZX_STRING, 1},
    {"charAt", 1, 1, ZX_NUMBER, 0, ZX_STRING, 0},
    {"charCodeAt", 1, 1, ZX_NUMBER, 0, ZX_NUMBER, 0},
    {"codePointAt", 1, 1, ZX_NUMBER, 0, ZX_NUMBER, 1},
    {"concat", 0, SIZE_MAX, ZX_STRING, ZX_STRING, ZX_STRING, 0},
    {"endsWith", 1, 2, ZX_STRING, ZX_NUMBER, ZX_BOOLEAN, 0},
    {"fixed", 0, 0, 0, 0, ZX_STRING, 0},
    {"includes", 1, 2, ZX_STRING, ZX_NUMBER, ZX_BOOLEAN, 0},
    {"indexOf", 1, 2, ZX_STRING, ZX_NUMBER, ZX_NUMBER, 0},
    {"isWellFormed", 0, 0, 0, 0, ZX_BOOLEAN, 0},
    {"lastIndexOf", 1, 2, ZX_STRING, ZX_NUMBER, ZX_NUMBER, 0},
    {"match", 1, 1, ZX_PATTERN, 0, ZX_MATCH_RESULT, 0},
    {"matchAll", 1, 1, ZX_PATTERN, 0, ZX_MATCH_ITERATOR, 0},
    {"search", 1, 1, ZX_PATTERN, 0, ZX_NUMBER, 0},
    {"normalize", 0, 1, ZX_STRING, 0, ZX_STRING, 0},
    {"localeCompare", 1, 3, ZX_STRING, ZX_LOCALES, ZX_NUMBER, 0},
    {"padEnd", 1, 2, ZX_NUMBER, ZX_STRING, ZX_STRING, 0},
    {"padStart", 1, 2, ZX_NUMBER, ZX_STRING, ZX_STRING, 0},
    {"repeat", 1, 1, ZX_NUMBER, 0, ZX_STRING, 0},
    {"replace", 2, 2, ZX_PATTERN, ZX_REPLACEMENT, ZX_STRING, 0},
    {"replaceAll", 2, 2, ZX_PATTERN, ZX_REPLACEMENT, ZX_STRING, 0},
    {"slice", 0, 2, ZX_NUMBER, ZX_NUMBER, ZX_STRING, 0},
    {"split", 1, 2, ZX_PATTERN, ZX_NUMBER, ZX_ARRAY, 0},
    {"startsWith", 1, 2, ZX_STRING, ZX_NUMBER, ZX_BOOLEAN, 0},
    {"substr", 1, 2, ZX_NUMBER, ZX_NUMBER, ZX_STRING, 0},
    {"substring", 1, 2, ZX_NUMBER, ZX_NUMBER, ZX_STRING, 0},
    {"toLocaleLowerCase", 0, 1, ZX_LOCALES, 0, ZX_STRING, 0},
    {"toLocaleUpperCase", 0, 1, ZX_LOCALES, 0, ZX_STRING, 0},
    {"toLowerCase", 0, 0, 0, 0, ZX_STRING, 0},
    {"toString", 0, 0, 0, 0, ZX_STRING, 0},
    {"toUpperCase", 0, 0, 0, 0, ZX_STRING, 0},
    {"toWellFormed", 0, 0, 0, 0, ZX_STRING, 0},
    {"trim", 0, 0, 0, 0, ZX_STRING, 0},
    {"trimEnd", 0, 0, 0, 0, ZX_STRING, 0},
    {"trimStart", 0, 0, 0, 0, ZX_STRING, 0},
    {"valueOf", 0, 0, 0, 0, ZX_STRING, 0}};

#endif
