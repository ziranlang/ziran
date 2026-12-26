#include "../../../modules/python-urllib/uri_reference.h"
#include <stdio.h>

const char *convert(const char *input, int n, int unicode) {
  static char out[1024];
  return ziran_idna(input, n, unicode, out, sizeof out) ? out : NULL;
}

#define REQUIRE(expr)                                                                  \
  do {                                                                                 \
    if (!(expr)) {                                                                     \
      fprintf(stderr, "line %d: %s\n", __LINE__, #expr);                               \
      return 1;                                                                        \
    }                                                                                  \
  } while (0)

int check(void) {
  /* https://www.rfc-editor.org/rfc/rfc3986#section-5.4 */
  const char *cases[][2] = {{"g:h", "g:h"},
                            {"g", "http://a/b/c/g"},
                            {"./g", "http://a/b/c/g"},
                            {"g/", "http://a/b/c/g/"},
                            {"/g", "http://a/g"},
                            {"//g", "http://g"},
                            {"?y", "http://a/b/c/d;p?y"},
                            {"g?y", "http://a/b/c/g?y"},
                            {"#s", "http://a/b/c/d;p?q#s"},
                            {"g#s", "http://a/b/c/g#s"},
                            {"g?y#s", "http://a/b/c/g?y#s"},
                            {";x", "http://a/b/c/;x"},
                            {"g;x", "http://a/b/c/g;x"},
                            {"g;x?y#s", "http://a/b/c/g;x?y#s"},
                            {"", "http://a/b/c/d;p?q"},
                            {".", "http://a/b/c/"},
                            {"./", "http://a/b/c/"},
                            {"..", "http://a/b/"},
                            {"../", "http://a/b/"},
                            {"../g", "http://a/b/g"},
                            {"../..", "http://a/"},
                            {"../../", "http://a/"},
                            {"../../g", "http://a/g"},
                            {"../../../g", "http://a/g"},
                            {"../../../../g", "http://a/g"},
                            {"/./g", "http://a/g"},
                            {"/../g", "http://a/g"},
                            {"g.", "http://a/b/c/g."},
                            {".g", "http://a/b/c/.g"},
                            {"g..", "http://a/b/c/g.."},
                            {"..g", "http://a/b/c/..g"},
                            {"./../g", "http://a/b/g"},
                            {"./g/.", "http://a/b/c/g/"},
                            {"g/./h", "http://a/b/c/g/h"},
                            {"g/../h", "http://a/b/c/h"},
                            {"g;x=1/./y", "http://a/b/c/g;x=1/y"},
                            {"g;x=1/../y", "http://a/b/c/y"},
                            {"g?y/./x", "http://a/b/c/g?y/./x"},
                            {"g?y/../x", "http://a/b/c/g?y/../x"},
                            {"g#s/./x", "http://a/b/c/g#s/./x"},
                            {"g#s/../x", "http://a/b/c/g#s/../x"},
                            {"http:g", "http:g"},
                            {"?", "http://a/b/c/d;p?"},
                            {"#", "http://a/b/c/d;p?q#"},
                            {"//", "http://"},
                            {"g//h", "http://a/b/c/g//h"},
                            {"%2e%2e/x", "http://a/b/c/%2e%2e/x"},
                            {"x:a/../b", "x:/b"}};
  size_t count = sizeof cases / sizeof *cases;
  for (size_t i = 0; i < count; i++) {
    char *got = ziran_uri_resolve("http://a/b/c/d;p?q", cases[i][0]);
    REQUIRE(got && !strcmp(got, cases[i][1]));
    free(got);
  }
  ZiranUri u;
  const char *bad[] = {
      "https://a:65536",
      "https://x..y",
      "https:///a",
      "https://[1::2::3]",
      "https://[::ffff:192.0.2.256]",
      "http://user@@a",
      "http://a/%fg",
      "http://a/a b",
      "http://a/#x#y",
      "ftp://a",
      "https://-a",
      "https://a:1x",
      "https://xn--zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz"};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    REQUIRE(!uri_parse_reference(bad[i], &u, 1));
  }
  REQUIRE(uri_parse_reference("HTTP://[::ffff:192.0.2.1]:65535", &u, 1));
  REQUIRE(uri_parse_reference("https://例え.テスト/a%20b?x#y", &u, 1));
  REQUIRE(uri_parse_reference("foo://[vA.b:c]/", &u, 0));
  REQUIRE(!ziran_uri_resolve("relative", "g"));
  REQUIRE(!ziran_uri_resolve("http://a", "1:2"));
  char small[4];
  REQUIRE(!ziran_idna("host", 4, 0, small, 4));
  REQUIRE(!convert("\xc0\x80", 2, 0));
  printf("RFC 3986 resolution: %zu/%zu; URL and IDNA boundaries passed\n", count,
         count);
  return 0;
}
