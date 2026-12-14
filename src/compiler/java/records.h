/* Components have a storage slot and a separately callable accessor. Keep
 * storage names distinct so that ordinary Java field and method syntax can
 * refer to the same component. */
static void record_header(Java *j) {
  Name **tail = &j->descriptor->components;
  expect(j, "(");
  while (!token_is(&j->l, ")")) {
    const char *kind = type(j), *name = identifier(j);
    if (lookup(j->descriptor->components, name)) {
      error(j, "duplicate component");
    }
    declare(j, tail, name, kind, 0);
    (*tail)->base = format(j, "$component$%s", name);
    tail = &(*tail)->next;
    if (!take(j, ",")) {
      break;
    }
  }
  expect(j, ")");
}

static void canonical_constructor(Java *j, int compact) {
  Name *scope = j->locals;
  write_word(j, "constructor(");
  for (Name *c = j->descriptor->components; c; c = c->next) {
    write_word(j, c->name);
    annotation(j, c->type);
    if (c->next) {
      write_word(j, ",");
    }
    declare(j, &j->locals, c->name, c->type, 0);
  }
  write_word(j, ") {");
  if (compact) {
    block(j);
  }
  for (Name *c = j->descriptor->components; c; c = c->next) {
    write_word(j, format(j, "this.%s = %s;", c->base, c->name));
  }
  write_word(j, "}");
  j->locals = scope;
}

static void record_members(Java *j) {
  for (Name *c = j->descriptor->components; c; c = c->next) {
    write_word(j, c->base);
    annotation(j, c->type);
    write_word(j, ";");
    if (!lookup(j->members, c->name)) {
      write_word(j, c->name);
      write_word(j, "()");
      annotation(j, c->type);
      write_word(j, format(j, "{ return this.%s; }", c->base));
    }
    declare(j, &j->members, c->name, c->type, 0);
    j->members->base = c->base;
  }
  if (!j->descriptor->constructors) {
    canonical_constructor(j, 0);
  }
}

/* Each enum constant is a distinct instance, allocated once. A fresh array
 * from values() protects declaration order from writes by callers. */
static void enum_constants(Java *j) {
  unsigned ordinal = 0;
  Name *constants = NULL, **tail = &constants;
  while (j->l.token.kind == TOK_NAME) {
    const char *key = identifier(j);
    declare(j, tail, key, j->owner, 1);
    tail = &(*tail)->next;
    declare(j, &j->members, key, j->owner, 1);
    write_word(
        j, format(j, "static %s = new %s(%u, '%s');", key, j->owner, ordinal++, key));
    if (!take(j, ",")) {
      break;
    }
  }
  if (!token_is(&j->l, "}")) {
    expect(j, ";");
  }
  write_word(j, "$ordinal: number; $name: string; constructor(i: number, n: string) { "
                "this.$ordinal = i; this.$name = n; } ordinal(): number { return "
                "this.$ordinal; } name(): string { return this.$name; }");
  write_word(j, format(j, "static values(): %s[] { return $javaArray(%s, [", j->owner,
                       class_object(j, format(j, "%s[]", j->owner))));
  for (Name *n = constants; n; n = n->next) {
    write_word(j, format(j, "%s.%s,", j->owner, n->name));
  }
  write_word(j, "]); }");
}
