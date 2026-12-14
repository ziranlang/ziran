/* The lexer already decoded the identifier, including any Unicode escapes.
 * Only an adjacent name forms a private identifier after consuming '#'. */
static const char *private_identifier(Parser *p, size_t at) {
  if (p->lex.token.kind != TOK_NAME || p->lex.token.start != at + 1) {
    source_syntax_diagnostic(p->lex.source, at, "TS1127: Invalid character.");
    p->syntax_error = 1;
    return NULL;
  }
  const char *text = parse_name(p);
  size_t size = strlen(text) + 1;
  char *key = source_alloc(p->lex.source->arena, size + 1);
  key[0] = '#';
  memcpy(key + 1, text, size);
  return key;
}
