/* Additional MSVCRT calls in the same translation unit as windows-cases.c. */
#include <ctype.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>

/* Parentheses bypass function-like MinGW macros. Each bit records one input,
 * from NUL through DEL, in groups of 16. Ignore differences in true values. */
#define CLASSIFY(fn)                                                                   \
  do {                                                                                 \
    printf("%s", #fn);                                                                 \
    for (int base = 0; base < 128; base += 16) {                                       \
      unsigned mask = 0;                                                               \
      for (int i = 0; i < 16; i++) {                                                   \
        if ((fn)(base + i)) {                                                          \
          mask |= 1u << i;                                                             \
        }                                                                              \
      }                                                                                \
      printf(" %04x", mask);                                                           \
    }                                                                                  \
    printf("\n");                                                                      \
  } while (0)

#define MAP_CASE(fn)                                                                   \
  printf("%s %d %d %d %d %d\n", #fn, (int)(fn)('A'), (int)(fn)('z'), (int)(fn)('['),   \
         (int)(fn)('0'), (int)(fn)('!'))

static void characters(void) {
  CLASSIFY(isalnum);
  CLASSIFY(isalpha);
  CLASSIFY(iscntrl);
  CLASSIFY(isdigit);
  CLASSIFY(isgraph);
  CLASSIFY(islower);
  CLASSIFY(isprint);
  CLASSIFY(ispunct);
  CLASSIFY(isspace);
  CLASSIFY(isupper);
  CLASSIFY(isxdigit);
  CLASSIFY(iswalnum);
  CLASSIFY(iswalpha);
  CLASSIFY(iswcntrl);
  CLASSIFY(iswdigit);
  CLASSIFY(iswgraph);
  CLASSIFY(iswlower);
  CLASSIFY(iswprint);
  CLASSIFY(iswpunct);
  CLASSIFY(iswspace);
  CLASSIFY(iswupper);
  CLASSIFY(iswxdigit);
  MAP_CASE(tolower);
  MAP_CASE(toupper);
  MAP_CASE(towlower);
  MAP_CASE(towupper);
}

#undef CLASSIFY
#undef MAP_CASE

static int index_of(const wchar_t *base, const wchar_t *hit) {
  return hit ? (int)(hit - base) : -1;
}

static void wide_output(const char *name, wchar_t *d, wchar_t *result) {
  printf("%s %d %d %d %d %d %d %d %d %d\n", name, index_of(d, result), (int)d[0],
         (int)d[1], (int)d[2], (int)d[3], (int)d[4], (int)d[5], (int)d[6], (int)d[7]);
}

static void wide_strings(void) {
  wchar_t s[] = {937, 'b', 937, 'b', 20013, 0, 'x', 0};
  wchar_t pair[] = {'b', 20013, 0};
  printf("wcslen %d %d\n", (int)wcslen(s), (int)wcslen(L""));
  printf("wcschr %d %d %d\n", index_of(s, wcschr(s, 937)), index_of(s, wcschr(s, 0)),
         index_of(s, wcschr(s, 'x')));
  printf("wcsrchr %d %d %d\n", index_of(s, wcsrchr(s, 937)), index_of(s, wcsrchr(s, 0)),
         index_of(s, wcsrchr(s, 'x')));
  printf("wcsstr %d %d %d\n", index_of(s, wcsstr(s, pair)), index_of(s, wcsstr(s, L"")),
         index_of(s, wcsstr(s, L"bb")));
  printf("wcspbrk %d %d\n", index_of(s, wcspbrk(s, pair)),
         index_of(s, wcspbrk(s, L"x")));
  printf("wcsspn %d %d\n", (int)wcsspn(s, s + 2), (int)wcsspn(s, pair));
  printf("wcscspn %d %d\n", (int)wcscspn(s, pair), (int)wcscspn(s, L"x"));
  printf("wcscmp %d %d %d\n", sign_of(wcscmp(s, pair)), sign_of(wcscmp(s + 3, pair)),
         sign_of(wcscmp(s, s + 2)));
  printf("wcsncmp %d %d %d\n", sign_of(wcsncmp(s, s + 2, 2)),
         sign_of(wcsncmp(s, s + 2, 3)), sign_of(wcsncmp(s, L"", 0)));
  wchar_t a[] = L"ABCDEFG", b[] = L"ABCDEFG";
  wchar_t c[] = L"AB\0DEFG", d[] = L"AB\0DEFG";
  wide_output("wcscpy", a, wcscpy(a + 1, pair));
  wide_output("wcsncpy", b, wcsncpy(b + 1, pair, 5));
  wide_output("wcscat", c, wcscat(c, pair));
  wide_output("wcsncat", d, wcsncat(d, s, 3));
}

static void conversions(void) {
  char s[] = "  -0x2a!", u[] = "0759", f[] = " -3.125e1z";
  char *end;
  long n = strtol(s, &end, 0);
  printf("strtol %ld %d %ld\n", n, position(s, end), strtol("10101", NULL, 2));
  unsigned long m = strtoul(u, &end, 0);
  printf("strtoul %lu %d %lu\n", m, position(u, end), strtoul("ff", NULL, 16));
  double x = strtod(f, &end);
  printf("strtod %ld %d %ld\n", scaled(x), position(f, end),
         scaled(strtod(".75", NULL)));
  wchar_t ws[] = L"  -0x2a!", wu[] = L"0759", wf[] = L" -3.125e1z";
  wchar_t *wend;
  n = wcstol(ws, &wend, 0);
  printf("wcstol %ld %d %ld\n", n, index_of(ws, wend), wcstol(L"10101", NULL, 2));
  m = wcstoul(wu, &wend, 0);
  printf("wcstoul %lu %d %lu\n", m, index_of(wu, wend), wcstoul(L"ff", NULL, 16));
  x = wcstod(wf, &wend);
  printf("wcstod %ld %d %ld\n", scaled(x), index_of(wf, wend),
         scaled(wcstod(L".75", NULL)));
  printf("atoi %d %d %d\n", atoi(" -214!"), atoi("+007"), atoi("xyz"));
  printf("atol %ld %ld %ld\n", atol(" +1234567!"), atol("-009"), atol("xyz"));
  printf("atof %ld %ld %ld\n", scaled(atof(f)), scaled(atof("+.25")),
         scaled(atof("abc")));
  wchar_t w[5] = {1, 2, 3, 4, 5};
  char b[] = "ABCDE";
  int count = mbtowc(w, "Z", 1);
  printf("mbtowc %d %d %d\n", count, (int)w[0], mbtowc(NULL, "", 1));
  printf("mblen %d %d\n", mblen("A", 1), mblen("", 1));
  count = wctomb(b, 'z');
  printf("wctomb %d %d %d\n", count, b[0], b[1]);
  count = (int)mbstowcs(w, "abc", 2);
  printf("mbstowcs %d %d %d %d\n", count, (int)w[0], (int)w[1], (int)w[2]);
  count = (int)wcstombs(b, L"xyz", 5);
  printf("wcstombs %d %d %d %d %d %d\n", count, b[0], b[1], b[2], b[3], b[4]);
}

/* Compare rounded millionths over small, finite domains. */
static long micro(double x) {
  return (long)floor(x * 1000000 + 0.5);
}

#define UNARY(fn, a, b, c)                                                             \
  printf("%s %ld %ld %ld\n", #fn, micro(fn(a)), micro(fn(b)), micro(fn(c)))
#define BINARY(fn, a, b, c, d)                                                         \
  printf("%s %ld %ld\n", #fn, micro(fn(a, b)), micro(fn(c, d)))

static void arithmetic(void) {
  UNARY(sin, -1.25, 0, 0.5);
  UNARY(cos, -1.25, 0, 0.5);
  UNARY(tan, -0.75, 0, 0.5);
  UNARY(asin, -0.5, 0, 0.75);
  UNARY(acos, -0.5, 0, 0.75);
  UNARY(atan, -2, 0, 0.5);
  UNARY(sinh, -1.25, 0, 0.5);
  UNARY(cosh, -1.25, 0, 0.5);
  UNARY(tanh, -1.25, 0, 0.5);
  UNARY(exp, -1.25, 0, 0.5);
  UNARY(log, 0.25, 1, 3);
  UNARY(log10, 0.25, 1, 100);
  UNARY(sqrt, 0, 2, 6.25);
  UNARY(fabs, -2.125, 0, 3.5);
  UNARY(floor, -2.125, 0, 3.5);
  UNARY(ceil, -2.125, 0, 3.5);
  BINARY(atan2, 1, -1, -1, -1);
  BINARY(fmod, -5.5, 2, 5.5, -2);
  BINARY(pow, 2, -3, -3, 3);
  UNARY(sinf, -1.25, 0, 0.5);
  UNARY(cosf, -1.25, 0, 0.5);
  UNARY(tanf, -0.75, 0, 0.5);
  UNARY(asinf, -0.5, 0, 0.75);
  UNARY(acosf, -0.5, 0, 0.75);
  UNARY(atanf, -2, 0, 0.5);
  UNARY(sinhf, -1.25, 0, 0.5);
  UNARY(coshf, -1.25, 0, 0.5);
  UNARY(expf, -1.25, 0, 0.5);
  UNARY(logf, 0.25, 1, 3);
  UNARY(log10f, 0.25, 1, 100);
  UNARY(sqrtf, 0, 2, 6.25);
  UNARY(floorf, -2.125, 0, 3.5);
  UNARY(ceilf, -2.125, 0, 3.5);
  BINARY(atan2f, 1, -1, -1, -1);
  BINARY(fmodf, -5.5, 2, 5.5, -2);
  BINARY(powf, 2, -3, -3, 3);
  BINARY(ldexp, 0.75, 4, -3, -2);
  int exponent;
  double fraction = frexp(-13.5, &exponent);
  printf("frexp %ld %d\n", micro(fraction), exponent);
  double whole;
  fraction = modf(-3.125, &whole);
  printf("modf %ld %ld\n", micro(fraction), micro(whole));
  float integral;
  float remainder = modff(5.625f, &integral);
  printf("modff %ld %ld\n", micro(remainder), micro(integral));
  printf("abs %d %d %d\n", abs(-123), abs(0), abs(77));
  printf("labs %ld %ld %ld\n", labs(-1234567), labs(0), labs(77));
  div_t q = div(-29, 6);
  ldiv_t r = ldiv(73, -9);
  printf("div %d %d\n", q.quot, q.rem);
  printf("ldiv %ld %ld\n", r.quot, r.rem);
}

#undef UNARY
#undef BINARY

static int order_int(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}

static void ordering(void) {
  int a[] = {7, -5, 7, 0, 2};
  qsort(a, 5, sizeof(int), order_int);
  printf("qsort %d %d %d %d %d\n", a[0], a[1], a[2], a[3], a[4]);
  int sorted[] = {-7, -1, 4, 9, 12};
  int hit = 9, miss = 8;
  int *p = bsearch(&hit, sorted, 5, sizeof(int), order_int);
  printf("bsearch %d %d\n", p ? (int)(p - sorted) : -1,
         bsearch(&miss, sorted, 5, sizeof(int), order_int) == NULL);
}

static void collation(void) {
  printf("strcoll %d %d %d\n", sign_of(strcoll("A", "a")),
         sign_of(strcoll("abc", "abc")), sign_of(strcoll("abc", "ab")));
  printf("wcscoll %d %d %d\n", sign_of(wcscoll(L"A", L"a")),
         sign_of(wcscoll(L"abc", L"abc")), sign_of(wcscoll(L"abc", L"ab")));
  char a[] = "ABCDE";
  wchar_t b[] = L"ABCDE";
  int n = (int)strxfrm(a, "Z:a", 5);
  printf("strxfrm %d %d %d %d %d\n", n, a[0], a[1], a[2], a[3]);
  n = (int)wcsxfrm(b, L"Z:a", 5);
  printf("wcsxfrm %d %d %d %d %d\n", n, (int)b[0], (int)b[1], (int)b[2], (int)b[3]);
  char list[] = ",first,,next:3";
  char *first = strtok(list, ",");
  char *second = strtok(NULL, ",:");
  char *last = strtok(NULL, ":");
  printf("strtok %d %d %d %d %d %d\n", position(list, first), position(list, second),
         position(list, last), list[6], list[12], strtok(NULL, ":") == NULL);
}
