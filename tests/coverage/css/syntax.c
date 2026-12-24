#include "../../../src/ui/css/syntax.h"
#include <math.h>
#include <stdio.h>
#ifdef _WIN32
#include <stdlib.h>
#include <windows.h>
#include <shellapi.h>
#endif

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

/* On Windows a MinGW main receives argv in the ANSI code page, which turns "é" into
   the one byte 0xE9. Read the argument from the UTF-16 command line instead, so the
   lexer sees the same UTF-8 as on other hosts. */
static const char *argument(char **argv) {
#ifdef _WIN32
  (void)argv;
  int count = 0;
  WCHAR **wide = CommandLineToArgvW(GetCommandLineW(), &count);
  char *text = NULL;
  if (wide && count == 2) {
    int size = WideCharToMultiByte(CP_UTF8, 0, wide[1], -1, NULL, 0, NULL, NULL);
    text = size > 0 ? malloc((size_t)size) : NULL;
    if (text && !WideCharToMultiByte(CP_UTF8, 0, wide[1], -1, text, size, NULL, NULL)) {
      free(text);
      text = NULL;
    }
  }
  LocalFree(wide);
  return text;
#else
  return argv[1];
#endif
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  static const char *names[] = {"ident",      "function",   "at-keyword", "hash",
                                "string",     "bad-string", "url",        "bad-url",
                                "delim",      "number",     "percentage", "dimension",
                                "whitespace", "CDO",        "CDC"};
  const char *cursor = argument(argv);
  if (!cursor) {
    return 2;
  }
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
