/* Keep source order for repeated annotations. Meta-annotations describe how
 * uses are attached to class objects, including the generated container. */
static void read_annotation(Java *j, Name ***tail) {
  expect(j, "@");
  const char *key = identifier(j);
  while (take(j, ".")) {
    key = identifier(j);
  }
  declare(j, *tail, key, NULL, 0);
  Name *a = **tail;
  *tail = &a->next;
  if (!take(j, "(")) {
    return;
  }
  unsigned depth = 1;
  while (depth) {
    if (j->l.token.kind == TOK_END) {
      error(j, "unterminated annotation");
    }
    if (token_is(&j->l, "(")) {
      depth++;
    }
    if (token_is(&j->l, ")")) {
      depth--;
    }
    if (j->l.token.kind == TOK_NAME) {
      if (!strcmp(key, "Target")) {
        declare(j, &a->members, j->l.token.text, NULL, 0);
      }
      if (strcmp(j->l.token.text, "class")) {
        a->type = j->l.token.text;
      }
    }
    if (j->l.token.kind == TOK_NUMBER) {
      a->type = j->l.token.text;
    }
    next(j);
  }
}

static void annotation_interface(Java *j) {
  expect(j, "interface");
  const char *key = identifier(j);
  declare(j, &j->declared_types, key, NULL, 0);
  Name *d = j->declared_types;
  d->annotations = j->annotations;
  d->is_annotation = 1;
  Name *retention = lookup(d->annotations, "Retention");
  d->retained = retention && retention->type && !strcmp(retention->type, "RUNTIME");
  d->inherited = lookup(d->annotations, "Inherited") != NULL;
  Name *repeatable = lookup(d->annotations, "Repeatable");
  if (repeatable) {
    d->container = repeatable->type;
  }
  expect(j, "{");
  while (!take(j, "}")) {
    if (take(j, ";")) {
      continue;
    }
    modifiers(j);
    const char *kind = type(j), *element = identifier(j);
    expect(j, "(");
    expect(j, ")");
    declare(j, &d->members, element, kind, 0);
    if (take(j, "default")) {
      if (j->l.token.kind == TOK_NUMBER) {
        d->members->base = j->l.token.text;
      }
      while (!token_is(&j->l, ";")) {
        if (j->l.token.kind == TOK_END || token_is(&j->l, "}")) {
          error(j, "missing annotation default");
        }
        if (token_is(&j->l, "{")) {
          skip_body(j);
        } else {
          next(j);
        }
      }
    }
    expect(j, ";");
  }
}

static void check_class_annotations(Java *j, Name *d) {
  for (Name *a = d->annotations; a; a = a->next) {
    Name *type = lookup(j->declared_types, a->name);
    if (!type || !type->is_annotation) {
      continue;
    }
    Name *target = lookup(type->annotations, "Target");
    if (target && !lookup(target->members, "TYPE") &&
        !lookup(target->members, "TYPE_USE")) {
      error(j, "annotation is not applicable to a type");
    }
    if (lookup(a->next, a->name) && !type->container) {
      error(j, "duplicate non-repeatable annotation");
    }
    Name *value = lookup(type->members, "value");
    if (!a->type && value) {
      a->type = value->base;
    }
    if (!a->type && value) {
      error(j, "missing annotation element value");
    }
  }
}
