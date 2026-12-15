/* Android's ConstantValue fields are Java compile-time constants, not host
 * calls. Keep their declared Java type for promotion, overloads and casts. */
#include "android_constants.h"

static const char *android_name(size_t index) {
  size_t offset = android_constants[index], width = sizeof android_constant_text[0];
  return android_constant_text[offset / width] + offset % width;
}

static size_t android_lower_bound(const char *name) {
  size_t low = 0, high = sizeof android_constants / sizeof *android_constants;
  while (low < high) {
    size_t middle = low + (high - low) / 2;
    if (strcmp(android_name(middle), name) < 0) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  return low;
}

static int android_class(Java *j, const char *name) {
  const char *prefix = format(j, "%s#", name);
  size_t index = android_lower_bound(prefix);
  return index < sizeof android_constants / sizeof *android_constants &&
         !strncmp(android_name(index), prefix, strlen(prefix));
}

static const char *android_field(Java *j, const char *owner, const char *field) {
  const char *key = format(j, "%s#%s", owner, field);
  size_t index = android_lower_bound(key);
  return index < sizeof android_constants / sizeof *android_constants &&
                 !strcmp(android_name(index), key)
             ? android_name(index) + strlen(key) + 1
             : NULL;
}

static const char *android_expression(Java *j) {
  if (j->l.token.kind != TOK_NAME || lookup(j->locals, j->l.token.text) ||
      lookup(j->members, j->l.token.text)) {
    return NULL;
  }
  const char *first = j->l.token.text;
  Name *import = lookup(j->declared_types, first);
  const char *owner = import ? import->type : first;
  const char *constant = NULL;
  Lexer look = j->l;
  lex_next(&look);
  size_t end = look.token.start;
  Name *static_import = lookup(j->static_imports, first);
  if (static_import) {
    Name *type = lookup(j->declared_types, static_import->type);
    if (type) {
      constant = android_field(j, type->type, first);
    }
  }
  while (!constant && token_take(&look, ".") && look.token.kind == TOK_NAME) {
    const char *field = look.token.text;
    constant = android_field(j, owner, field);
    if (!constant && !import) {
      for (Name *package = j->imports; package; package = package->next) {
        const char *candidate =
            android_field(j, format(j, "%s.%s", package->name, owner), field);
        if (candidate) {
          if (constant) {
            error(j, "ambiguous Android constant import");
          }
          constant = candidate;
        }
      }
    }
    owner = format(j, "%s.%s", owner, field);
    lex_next(&look);
    end = look.token.start;
  }
  if (!constant) {
    return NULL;
  }
  while (j->l.token.start < end) {
    next(j);
  }
  write_word(j, "(");
  /* The declared type is immediately followed by the Java literal. */
  write_word(j, constant + strlen(constant) + 1);
  write_word(j, ")");
  return constant;
}
