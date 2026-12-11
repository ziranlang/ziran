#include "../../../src/ui/css/syntax.h"
#include <math.h>
#include <stdio.h>

static void string(const char *text) {
  putchar('"');
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    if (*p == '"' || *p == '\\') {
      putchar('\\');
      putchar(*p);
    } else if (*p < 32) {
      printf("\\u%04x", *p);
    } else {
      putchar(*p);
    }
  }
  putchar('"');
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  static const char *names[] = {"ident",      "function",   "at-keyword", "hash",
                                "string",     "bad-string", "url",        "bad-url",
                                "delim",      "number",     "percentage", "dimension",
                                "whitespace", "CDO",        "CDC"};
  const char *cursor = argv[1];
  putchar('[');
  for (unsigned i = 0; i < 4096; i++) {
    CssLexeme token;
    css_token_next(&cursor, &token);
    if (i) {
      putchar(',');
    }
    fputs("{\"kind\":", stdout);
    char punctuation[] = {(char)token.kind, 0};
    string(token.kind == CSS_TOKEN_EOF    ? "eof"
           : token.kind < CSS_TOKEN_IDENT ? punctuation
                                          : names[token.kind - CSS_TOKEN_IDENT]);
    fputs(",\"text\":", stdout);
    string(token.text);
    fputs(",\"number\":", stdout);
    if (isfinite(token.number)) {
      printf("%.17g", token.number);
    } else {
      fputs("null", stdout);
    }
    printf(",\"integer\":%s,\"hash_id\":%s,\"truncated\":%s}",
           token.integer ? "true" : "false", token.hash_id ? "true" : "false",
           token.truncated ? "true" : "false");
    if (token.kind == CSS_TOKEN_EOF) {
      puts("]");
      return 0;
    }
  }
  return 2;
}
