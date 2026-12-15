#ifndef ZIRAN_PYTHON_GUARDS_H
#define ZIRAN_PYTHON_GUARDS_H
#include "../source.h"
#include "../../zx/guard_ids.h"
#include <string.h>

/* The Python parser owns these private declarations. User identifiers have
   distinct bindings ($v_...). Never infer semantics from a function name in
   a linked image or from an identically named JavaScript function. */
static int python_private_function(const SourceModule *module, const Symbol *symbol) {
  if (!symbol || !symbol->declaration || symbol->declaration->kind != N_FUNCTION ||
      symbol->module != module || !module->path || symbol->name[0] != '$') {
    return 0;
  }
  size_t len = strlen(module->path);
  return len >= 3 && !strcmp(module->path + len - 3, ".py");
}

/* Both compiler bindings must be private. A rebound consumer or range, a
   starred call or a call through an alias keeps its original evaluation. */
static int python_range_guard(const SourceModule *module, const Symbol *outer,
                              const Node *inner) {
  if (!inner || inner->next || inner->kind != N_CALL || !inner->items ||
      (inner->flags & (F_SPREAD | F_CONSTRUCT)) || inner->a->kind != N_NAME ||
      !python_private_function(module, outer)) {
    return 0;
  }
  const Symbol *range = frontend_resolve(inner->a->symbol);
  if (!python_private_function(module, range) || strcmp(range->name, "$range")) {
    return 0;
  }
  unsigned count = 0;
  for (const Node *arg = inner->items; arg; arg = arg->next) {
    if ((arg->flags & F_SPREAD) || ++count > 3) {
      return 0;
    }
  }
  if (!strcmp(outer->name, "$list")) {
    return ZX_GUARD_RANGE_LIST;
  }
  return !strcmp(outer->name, "$sum") ? ZX_GUARD_RANGE_SUM : 0;
}

/* Walk only calls to the same private dispatcher with literal names and
   no further arguments. The outermost operation may return a list. */
static unsigned python_text_chain(const SourceModule *module, const Symbol *method,
                                  Node *call, Node **names) {
  if (!python_private_function(module, method) || strcmp(method->name, "$method")) {
    return 0;
  }
  unsigned count = 0;
  while (count < ZX_TEXT_CHAIN_LIMIT && call->kind == N_CALL &&
         !(call->flags & (F_CONSTRUCT | F_SPREAD)) && call->a->kind == N_NAME &&
         frontend_resolve(call->a->symbol) == method && call->items) {
    Node *name = call->items->next;
    if (!name || name->next || name->kind != N_STRING || name->text_length != 5 ||
        (memcmp(name->text, "strip", 5) && memcmp(name->text, "lower", 5) &&
         memcmp(name->text, "upper", 5) && (count || memcmp(name->text, "split", 5)))) {
      break;
    }
    names[count++] = name;
    call = call->items;
  }
  return count;
}

static int python_guard(const SourceModule *module, const Symbol *symbol,
                        const Node *first, size_t count) {
  if (!python_private_function(module, symbol)) {
    return -1;
  }
  if (count == 3 && !strcmp(symbol->name, "$sum")) {
    return ZX_GUARD_SUM;
  }
  if (count == 2 && !strcmp(symbol->name, "$min")) {
    return ZX_GUARD_MIN;
  }
  if (count == 2 && !strcmp(symbol->name, "$max")) {
    return ZX_GUARD_MAX;
  }
  if (count == 2 && !strcmp(symbol->name, "$str")) {
    return ZX_GUARD_TEXT;
  }
  if (count == 2 && !strcmp(symbol->name, "$int")) {
    return ZX_GUARD_INT;
  }
  if (count == 2 && !strcmp(symbol->name, "$float")) {
    return ZX_GUARD_FLOAT;
  }
  if (count == 2 && !strcmp(symbol->name, "$abs")) {
    return ZX_GUARD_ABS;
  }
  if (count == 2 && !strcmp(symbol->name, "$len")) {
    return ZX_GUARD_LENGTH;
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
  if (count >= 3 && !strcmp(symbol->name, "$method") && first && first->next &&
      first->next->kind == N_STRING) {
    const Node *name = first->next;
    if (count == 4 && name->text_length == 6 && !memcmp(name->text, "append", 6)) {
      return ZX_GUARD_APPEND;
    }
    if ((count == 4 || count == 5) && name->text_length == 3 &&
        !memcmp(name->text, "get", 3)) {
      return count == 4 ? ZX_GUARD_MAP_GET : ZX_GUARD_MAP_GET_DEFAULT;
    }
    return ZX_GUARD_MEMBER;
  }
  if (count != 4 || !first || first->kind != N_STRING) {
    return -1;
  }
  int compare = !strcmp(symbol->name, "$compare");
  if (!compare && strcmp(symbol->name, "$binary")) {
    return -1;
  }
  if (!compare) {
    static const char *const bits[] = {"&", "|", "^", "<<", ">>"};
    for (unsigned i = 0; i < sizeof bits / sizeof *bits; ++i) {
      if (first->text_length == strlen(bits[i]) &&
          !memcmp(first->text, bits[i], first->text_length)) {
        return ZX_GUARD_BIT_AND + i;
      }
    }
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
