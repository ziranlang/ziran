#ifndef ZIRAN_BINDING_NAME_H
#define ZIRAN_BINDING_NAME_H

#include <string.h>

/* Reserved words may be exported by name but cannot be const identifiers
 * in a TypeScript module. Default exports are handled by each writer. */
static int binding_needs_alias(const char *name) {
  static const char *const words[] = {
      "arguments",  "await",     "break",    "case",       "catch",  "class",
      "const",      "continue",  "debugger", "delete",     "do",     "else",
      "enum",       "eval",      "export",   "extends",    "false",  "finally",
      "for",        "function",  "if",       "implements", "import", "in",
      "instanceof", "interface", "let",      "new",        "null",   "package",
      "private",    "protected", "public",   "return",     "static", "super",
      "switch",     "this",      "throw",    "true",       "try",    "typeof",
      "var",        "void",      "while",    "with",       "yield"};
  for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
    if (!strcmp(words[i], name)) {
      return 1;
    }
  }
  return 0;
}
#endif
