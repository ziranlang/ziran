/* A ZX program executes Java on one thread. Each successful monitor entry
 * pushes the actual reference, including reentrant entries. finally unwinds
 * the stack on return, break and exceptions. */
static const char monitors[] =
    "const $javaLocks: unknown[] = []; "
    "function $holdsLock(value: unknown): boolean { "
    "  if (value == null) throw new Error('NullPointerException'); "
    "  for (let i = $javaLocks.length - 1; i >= 0; i--) "
    "    if ($javaLocks[i] === value) return true; "
    "  return false; "
    "} "
    "function $enter(value: unknown) { "
    "  if (value == null) throw new Error('NullPointerException'); "
    "  $javaLocks.push(value); "
    "} "
    "function $notify(value: unknown) { "
    "  if (!$holdsLock(value)) throw new Error('IllegalMonitorStateException'); "
    "} ";

static void synchronized_body(Java *j, const char *receiver) {
  j->monitors = 1;
  write_word(j, "{ $enter(");
  if (receiver) {
    write_word(j, receiver);
  } else {
    expect(j, "(");
    expression(j, NULL);
    expect(j, ")");
  }
  write_word(j, "); try");
  block_with_parameters(j, receiver ? j->locals : NULL);
  write_word(j, "finally { $javaLocks.pop(); } }");
}

/* Each resource gets its own try, so a failure during construction still
 * closes every earlier resource in reverse order. Save existing variables in
 * a temporary: close must use the value obtained on entry. */
static void resource_block(Java *j) {
  Name *scope = j->locals;
  Name *resources = NULL;
  write_word(j, "{");
  do {
    take(j, "final");
    const char *key;
    write_word(j, "const");
    if (after(j, ")") || after(j, ";")) {
      key = format(j, "$resource%u", ++j->serial);
      write_word(j, key);
      write_word(j, "=");
      expression(j, NULL);
    } else {
      const char *kind = type(j);
      key = identifier(j);
      write_word(j, key);
      if (strcmp(kind, "var")) {
        annotation(j, kind);
      }
      expect(j, "=");
      write_word(j, "=");
      expression(j, kind);
      declare(j, &j->locals, key, kind, 0);
    }
    declare(j, &resources, key, NULL, 0);
    write_word(j, "; try {");
  } while (take(j, ";") && !token_is(&j->l, ")"));
  expect(j, ")");
  block(j);
  for (Name *r = resources; r; r = r->next) {
    write_word(
        j, format(j, "} finally { if (%s != null) %s.close(); }", r->name, r->name));
  }
  write_word(j, "}");
  j->locals = scope;
}

/* Type patterns select the first matching rule. Evaluate the selector once,
 * then bind its value separately in each arm before testing the guard. */
static int pattern_switch(Java *j, int as_expression) {
  Lexer look = j->l;
  if (!token_take(&look, "(")) {
    return 0;
  }
  int depth = 1;
  while (depth && look.token.kind != TOK_END) {
    if (token_is(&look, "(")) {
      depth++;
    }
    if (token_is(&look, ")")) {
      depth--;
    }
    lex_next(&look);
  }
  if (!token_take(&look, "{") || !token_take(&look, "case") ||
      look.token.kind != TOK_NAME) {
    return 0;
  }
  lex_next(&look);
  if (look.token.kind != TOK_NAME) {
    return 0;
  }
  Name *scope = j->locals;
  const char *selector = format(j, "$selected%u", ++j->serial);
  write_word(j, format(j, "{ const %s = ", selector));
  expect(j, "(");
  expression(j, NULL);
  expect(j, ")");
  expect(j, "{");
  write_word(
      j,
      format(
          j,
          "; if (%s == null) throw new Error('NullPointerException'); switch(true) {",
          selector));
  int has_default = 0;
  while (!take(j, "}")) {
    if (take(j, "case")) {
      const char *kind = type(j), *key = identifier(j);
      declare(j, &j->locals, key, kind, 0);
      write_word(j, format(j,
                           "case ((value: unknown) => { if (!(%s)) return false; const "
                           "%s = value as %s; return ",
                           type_test(j, kind), key, mapped_type(j, kind)));
      if (take(j, "when")) {
        expression(j, NULL);
      } else {
        write_word(j, "true");
      }
      write_word(j, format(j, "; })(%s): { const %s = %s as %s;", selector, key,
                           selector, mapped_type(j, kind)));
    } else {
      expect(j, "default");
      has_default = 1;
      write_word(j, "default: {");
    }
    expect(j, "->");
    if (!as_expression) {
      statement(j);
      write_word(j, "break;");
    } else if (token_is(&j->l, "{")) {
      j->in_switch++;
      block(j);
      j->in_switch--;
    } else {
      write_word(j, "return");
      expression(j, NULL);
      expect(j, ";");
      write_word(j, ";");
    }
    write_word(j, "}");
    j->locals = scope;
  }
  if (!has_default) {
    error(j, "pattern switch needs a default");
  }
  write_word(j, "} }");
  return 1;
}
