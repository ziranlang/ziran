/* The neutral pattern operations: offsets per group, reasons and callouts. */
#include <stdio.h>
#include <zx.h>

enum { CASELESS = 1, POINTS = 2, LATEST = 4 };

static void show(const char *pattern, int options, Value text, double start, int how) {
  Value compiled = zxv_pattern_compile(zx(pattern), options);
  printf("%s /%d @%d,%d:", pattern, options, (int)start, how);
  if (zxv_is_string(compiled)) {
    printf(" refused\n");
    return;
  }
  Value found = zxv_pattern_match(compiled, text, start, how);
  if (zxv_same(found, zx_null())) {
    printf(" null\n");
    return;
  }
  for (int i = 0; i < zx_length(found); i++) {
    printf(" %d", (int)zx_number(zx_get(found, i)));
  }
  printf("\n");
}

static Value units(const unsigned short *text, unsigned count) {
  return zxv_units_from(text, count);
}

static Value attempt_start(Value compiled, Value none) {
  static const unsigned short pair[] = {0xd83d, 0xde00};
  (void)none;
  return zxv_pattern_match(compiled, units(pair, 2), 1, 0);
}

int main(void) {
  show("b+", 0, zx("abbbc"), 0, 0);
  show("b+", 0, zx("abbbc"), 2, 0);
  show("b+", 0, zx("abbbc"), 0, 1);
  show("b+", 0, zx("abbbc"), 1, 1);
  show("b*", 0, zx("ab"), 2, 0);
  show("b*", 0, zx("ab"), 3, 0);
  show("b", 0, zx("abab"), 2, 2);
  show("(\\d{4})-(\\d\\d)", 0, zx("on 2026-12"), 0, 0);
  show("(a)|(b)", 0, zx("b"), 0, 0);
  show("a.c", 0, zx("a\nc abc"), 0, 0);
  show("^b|c$", 0, zx("a\nb c\n"), 0, 0);
  show("c\\z", 0, zx("c\n"), 0, 0);
  show("\\Aa", 0, zx("ba"), 1, 0);
  show("a{,2}b", 0, zx("aaab"), 0, 0);
  show("a{x}", 0, zx("a{x}"), 0, 0);
  show("[]a]+", 0, zx("x]a]"), 0, 0);
  show("[^\\s\\d-]+", 0, zx("1 -ab"), 0, 0);
  show("\\bfoo\\b", 0, zx("food foo"), 0, 0);
  show("(?<=\\$)\\d+(?!\\d|%)", 0, zx("5 $42"), 0, 0);
  show("(?r)STRASSE", CASELESS, zx("strasse"), 0, 0);
  show("(?r)\\x{c9}[\\x{3b1}-\\x{3c9}]k", CASELESS, zx("éΣK éΣK"), 0, 0);
  show("(?ir:ab)c", 0, zx("ABC ABc"), 0, 0);
  show("(?r)(?-i:a)[b-c]", CASELESS, zx("AB aB"), 0, 0);
  show("(?i:[^b]\\x{e9})", POINTS, zx("bé cÉ"), 0, 0);
  show("(a)(?(1)\\1)", 0, zx("abaa"), 0, 0);
  show("(a)?b(?:(?(1)\\1))c", 0, zx("bc"), 0, 0);
  show("(?:(a)|b)*", LATEST, zx("a"), 0, 0);
  show("(?:(\\w)(?C1))*!", LATEST, zx("ab!"), 1, 0);
  show("(?<!\\d)(\\d+?)\\K(?C2)px", 0, zx("x120px"), 2, 2);
  show("(?<!\\d)(\\d+?)\\K(?C2)px", 0, zx("x120px"), 4, 3);
  show("(?:(a)|(b))(?:(?C'G1,2')(?(1)\\1)|(?C'G2,1')(?(2)\\2))", LATEST, zx("abb"), 0,
       0);
  static const unsigned short mixed[] = {0xd83d, 'a', 0xfffd, 0xd83d, 0xde00, 0xde00};
  Value text = units(mixed, 6);
  show("(?C'U55357-55357')\\x{fffd}", POINTS, text, 0, 0);
  show("(?C'U65533-65533')\\x{fffd}", POINTS, text, 0, 0);
  show("(?C'U56320-57343')\\x{fffd}", POINTS, text, 0, 0);
  show("\\x{1f600}", POINTS, text, 0, 0);
  show("\\x{fffd}", POINTS, text, 1, 0);
  show("[\\x{f000}-\\x{ffff}]", POINTS, text, 0, 0);
  show("[^a]+", POINTS, text, 0, 0);
  show("\\x{d83d}", 0, text, 1, 0);
  show("\\p{Lu}+", POINTS, zx("abÄÖ"), 0, 0);
  /* What does not compile, for every runner. */
  show("(a", 0, text, 0, 0);
  show("a)", 0, text, 0, 0);
  show("*a", 0, text, 0, 0);
  show("[b-a]", 0, text, 0, 0);
  show("[a", 0, text, 0, 0);
  show("(a)(?(2)\\2)", 0, text, 0, 0);
  show("a\\", 0, text, 0, 0);
  show("\\C", 0, text, 0, 0);
  show("\\x{10000}", 0, text, 0, 0);
  Value pattern = zxv_pattern_compile(zx("."), POINTS);
  Value caught = zxv_protect(zxv_bind(attempt_start, pattern));
  printf("inside a pair: %s\n", zx_truth(zx_get(caught, 0)) ? "matched" : "error");
  return 0;
}
