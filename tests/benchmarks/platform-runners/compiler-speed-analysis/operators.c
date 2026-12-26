/* Differential oracle for the shared TypeScript and JavaScript expression parser. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int parse_assignment_operator(const char *);
int parse_precedence(const char *);

static const char *const levels[][17] = {
    [1] = {","},
    [2] = {"=", "+=", "-=", "*=", "**=", "/=", "%=", "&=", "|=", "^=", "&&=", "||=",
           "?"
           "?=",
           "<<=", ">>=", ">>>="},
    [3] = {"?"},
    [4] = {"??", "||"},
    [5] = {"&&"},
    [6] = {"|"},
    [7] = {"^"},
    [8] = {"&"},
    [9] = {"===", "!==", "==", "!="},
    [10] = {"<", ">", "<=", ">=", "in", "instanceof"},
    [11] = {"<<", ">>", ">>>"},
    [12] = {"+", "-"},
    [13] = {"*", "/", "%"},
    [14] = {"**"},
};

static unsigned count;

static void check(const char *token) {
  int expected = 0;
  for (size_t level = 1; level < sizeof levels / sizeof *levels; level++) {
    for (size_t i = 0; levels[level][i]; i++) {
      if (!strcmp(token, levels[level][i])) {
        expected = (int)level;
      }
    }
  }
  if (parse_precedence(token) != expected ||
      parse_assignment_operator(token) != (expected == 2)) {
    fprintf(stderr, "unexpected classification for '%s'\n", token);
    exit(1);
  }
  count++;
}

static void visit(char *token, size_t length) {
  token[length] = 0;
  check(token);
  if (length < 5) {
    for (const char *p = "=<>+-*/%&|^?!,ix"; *p; p++) {
      token[length] = *p;
      visit(token, length + 1);
    }
  }
}

int main(void) {
  char token[6];
  visit(token, 0);
  check("in");
  check("instanceof");
  check("instanceofx");
  printf("%u operator checks passed\n", count);
  return 0;
}
