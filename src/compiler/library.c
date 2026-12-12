#include "frontend.h"
#include "parser.h"
#include <string.h>

/* Declaration data only. A name in this table never creates a runtime value.
   Parse a referenced declaration once per compilation, in a scope isolated
   from user-defined names. Keep the syntax tree while resolving its members
   so recursive interfaces share the same Type. */
static const struct {
  const char *name;
  int units;
  const char *text;
} declarations[] = {

#include "library.inc"
};

static Type *plural_units(Frontend *f, Node *usage, Type *units) {
  if (units->kind == TYPE_UNION) {
    return frontend_union(f, plural_units(f, usage, units->element),
                          plural_units(f, usage, units->result));
  }
  static const char *const names[] = {
      "year",   "month",  "week",        "day",         "hour",
      "minute", "second", "millisecond", "microsecond", "nanosecond"};
  if (units->kind == TYPE_LITERAL && units->element->kind == ZX_STRING) {
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
      if (!strcmp(units->name, names[i])) {
        Type *plural = frontend_primitive(f, TYPE_LITERAL);
        plural->element = units->element;
        size_t size = strlen(names[i]) + 2;
        char *name = source_alloc(&f->arena, size);
        snprintf(name, size, "%ss", names[i]);
        plural->name = name;
        return plural;
      }
    }
  }
  source_error(usage->source, usage->start,
               "TS2344: expected a Temporal date or time unit");
}

Type *frontend_library_type(Frontend *f, Scope *scope, Node *usage) {
  const char *name = usage->text;
  if (!f->library) {
    f->library = frontend_scope(f, NULL, NULL);
  }
  if (!strncmp(name, "__lib.", 6) && scope != f->library &&
      (!scope || scope->parent != f->library)) {
    return NULL;
  }
  Symbol *cached = frontend_find(f->library, name, 1);
  if (cached) {
    if (usage->items) {
      source_error(usage->source, usage->start, "TS2315: type %s is not generic", name);
    }
    return frontend_type(f, f->library, cached->declaration);
  }
  for (size_t i = 0; i < sizeof declarations / sizeof *declarations; i++) {
    if (strcmp(name, declarations[i].name)) {
      continue;
    }
    Scope *environment = f->library;
    if (declarations[i].units) {
      if (!usage->items || usage->items->next) {
        source_error(usage->source, usage->start,
                     "TS2314: %s requires one type argument", name);
      }
      Type *units = frontend_type(f, scope, usage->items);
      environment = frontend_scope(f, f->library, NULL);
      frontend_declare(f, environment, "Units", usage, 1)->type = units;
      frontend_declare(f, environment, "PluralUnits", usage, 1)->type =
          plural_units(f, usage, units);
    } else if (usage->items) {
      source_error(usage->source, usage->start, "TS2315: type %s is not generic", name);
    }
    Source *source = source_alloc(&f->arena, sizeof *source);
    source->arena = &f->arena;
    source->path = declarations[i].name;
    source->text = declarations[i].text;
    source->length = strlen(source->text);
    Parser parser = {.lex = {.source = source}};
    lex_next(&parser.lex);
    Node *syntax = parse_type(&parser);
    if (parser.lex.token.kind != TOK_END) {
      source_error(source, parser.lex.token.start, "invalid library declaration");
    }
    if (environment == f->library) {
      frontend_declare(f, environment, name, syntax, 1);
    }
    Type *type = frontend_type(f, environment, syntax);
    if (environment == f->library && type->kind == ZX_OBJECT &&
        strncmp(name, "__lib.", 6)) {
      type->library_name = declarations[i].name;
    }
    return type;
  }
  return NULL;
}
