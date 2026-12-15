#ifndef ZIRAN_PYTHON_GUARDS_H
#define ZIRAN_PYTHON_GUARDS_H
#include "../source.h"
#include "../../zx/guard_ids.h"
#include <string.h>

/* The Python parser owns these private declarations. User identifiers have
   distinct bindings ($v_...). Never infer semantics from a function name in
   a linked image or from an identically named JavaScript function. */
static int python_guard(const SourceModule *module, const Symbol *symbol,
                        const Node *first, size_t count) {
  if (!symbol || !symbol->declaration || symbol->declaration->kind != N_FUNCTION ||
      symbol->module != module || !module->path || symbol->name[0] != '$') {
    return -1;
  }
  size_t len = strlen(module->path);
  if (len < 3 || strcmp(module->path + len - 3, ".py")) {
    return -1;
  }
  if (count == 2 && !strcmp(symbol->name, "$bool")) {
    return ZX_GUARD_TRUTH;
  }
  if (count == 3 && !strcmp(symbol->name, "$get")) {
    return ZX_GUARD_INDEX;
  }
  if (count == 8 && !strcmp(symbol->name, "$bind")) {
    return ZX_GUARD_POSITIONAL;
  }
  if (count == 4 && !strcmp(symbol->name, "$put")) {
    return ZX_GUARD_STORE;
  }
  if (count == 4 && !strcmp(symbol->name, "$method") && first && first->next &&
      first->next->kind == N_STRING && first->next->text_length == 6 &&
      !memcmp(first->next->text, "append", 6)) {
    return ZX_GUARD_APPEND;
  }
  if (count != 4 || !first || first->kind != N_STRING) {
    return -1;
  }
  int compare = !strcmp(symbol->name, "$compare");
  if (!compare && strcmp(symbol->name, "$binary")) {
    return -1;
  }
  static const char *const operators[] = {"+",  "-",  "*", "/",  "//", "%",
                                          "==", "!=", "<", "<=", ">",  ">="};
  for (int i = compare ? ZX_GUARD_EQ : 0; i < (compare ? ZX_GUARD_TRUTH : ZX_GUARD_EQ);
       i++) {
    if (first->text_length == strlen(operators[i]) &&
        !memcmp(first->text, operators[i], first->text_length)) {
      return i;
    }
  }
  return -1;
}
#endif
