/* Java declarations and expressions use the common class and expression
 * lowering. The intermediate syntax lives only in the compiler arena. */
#include "parser.h"
#include <glob.h>
#include <string.h>
#include <sys/stat.h>

typedef struct Name {
  struct Name *next;
  const char *name, *type;
  int is_static;
} Name;

typedef struct Reference {
  struct Reference *next;
  Token token;
} Reference;

typedef struct {
  Lexer l;
  Frontend *frontend;
  Source *normalized;
  Token last;
  char *buffer;
  size_t length, capacity, consumed;
  const char *owner, *entry, *result, *package;
  Name *members, *locals, *declared_types;
  Reference *references;
  unsigned depth;
} Java;

static void error(Java *j, const char *message) {
  source_error(j->l.source, j->l.token.start, "Java: %s near '%s'", message,
               j->l.token.text);
}

static void append(Java *j, const char *text, size_t n) {
  if (j->normalized && n && *text != ' ' && *text != '\n') {
    Arena *arena = j->l.source->arena;
    size_t origin = text == j->last.text ? j->last.start : j->l.token.start;
    SourcePosition *prev = arena->positions;
    if (!prev || prev->generated != j->normalized || prev->origin != origin) {
      SourcePosition *position = source_alloc(arena, sizeof *position);
      *position = (SourcePosition){prev, j->normalized, j->l.source, j->length, origin};
      arena->positions = position;
    }
  }
  if (n >= SIZE_MAX - j->length) {
    zx_error("Java source too large");
  }
  if (j->length + n + 1 > j->capacity) {
    size_t needed = j->length + n + 1;
    j->capacity = needed > SIZE_MAX / 2 ? needed : needed * 2;
    char *p = source_alloc(j->l.source->arena, j->capacity);
    if (j->length) {
      memcpy(p, j->buffer, j->length);
    }
    j->buffer = p;
  }
  memcpy(j->buffer + j->length, text, n);
  j->length += n;
  j->buffer[j->length] = 0;
}

static void write_word(Java *j, const char *word) {
  append(j, word, strlen(word));
  append(j, " ", 1);
}

static void next(Java *j) {
  j->last = j->l.token;
  lex_next(&j->l);
  /* Preserve source lines through removed modifiers, comments and imports. */
  while (j->consumed < j->l.token.start) {
    if (j->l.source->text[j->consumed++] == '\n') {
      append(j, "\n", 1);
    }
  }
}

static int take(Java *j, const char *word) {
  if (!token_is(&j->l, word)) {
    return 0;
  }
  next(j);
  return 1;
}

static void expect(Java *j, const char *word) {
  if (!take(j, word)) {
    source_error(j->l.source, j->l.token.start, "Java: expected '%s'", word);
  }
}

static const char *identifier(Java *j) {
  if (j->l.token.kind != TOK_NAME) {
    error(j, "expected an identifier");
  }
  const char *name = j->l.token.text;
  next(j);
  return name;
}

static int after(Java *j, const char *token) {
  Lexer look = j->l;
  lex_next(&look);
  return token_is(&look, token);
}

static Name *lookup(Name *names, const char *key) {
  for (; names; names = names->next) {
    if (!strcmp(names->name, key)) {
      return names;
    }
  }
  return NULL;
}

static void declare(Java *j, Name **names, const char *name, const char *type,
                    int is_static) {
  Name *n = source_alloc(j->l.source->arena, sizeof *n);
  *n = (Name){*names, name, type, is_static};
  *names = n;
}

/* A named package describes its directory below the source root. */
static char *source_import(Java *j, const char *name, size_t at) {
  Source *source = j->l.source;
  const char *slash = strrchr(source->path, '/');
  if (!slash || (j->package && !strchr(name, '.'))) {
    return NULL;
  }
  size_t root = (size_t)(slash - source->path) + 1;
  if (j->package) {
    size_t length = strlen(j->package);
    if (root < length + 2 || source->path[root - length - 2] != '/') {
      return NULL;
    }
    root -= length + 1;
    for (size_t i = 0; i < length; i++) {
      if (source->path[root + i] != (j->package[i] == '.' ? '/' : j->package[i])) {
        return NULL;
      }
    }
  }
  size_t n = strlen(name);
  char *file = source_alloc(source->arena, root + n + sizeof(".java"));
  memcpy(file, source->path, root);
  for (size_t i = 0; i < n; i++) {
    file[root + i] = name[i] == '.' ? '/' : name[i];
  }
  strcpy(file + root + n, ".java");
  struct stat status;
  if (stat(file, &status) || !S_ISREG(status.st_mode)) {
    return NULL;
  }
  Source candidate = {.path = file, .arena = source->arena};
  candidate.text = frontend_read_source(j->frontend, file, &candidate.length);
  Lexer header = {.source = &candidate};
  lex_next(&header);
  if (!strchr(name, '.')) {
    if (token_is(&header, "package")) {
      source_error(source, at, "Java: expected an unnamed package in %s", file);
    }
    return file;
  }
  if (!token_take(&header, "package")) {
    source_error(source, at, "Java: %s has no package declaration", file);
  }
  for (const char *part = name, *dot; (dot = strchr(part, '.')); part = dot + 1) {
    size_t length = (size_t)(dot - part);
    if (header.token.kind != TOK_NAME || strlen(header.token.text) != length ||
        strncmp(header.token.text, part, length)) {
      source_error(source, at, "Java: package in %s does not match %s", file, name);
    }
    lex_next(&header);
    if (!token_take(&header, strchr(dot + 1, '.') ? "." : ";")) {
      source_error(source, at, "Java: package in %s does not match %s", file, name);
    }
  }
  return file;
}

static void emit_import(Java *j, const char *simple, const char *target) {
  size_t length = strlen(target);
  int types = length >= 5 && !strcmp(target + length - 5, ".d.ts");
  write_word(j, types ? "import type {" : "import {");
  write_word(j, simple);
  write_word(j, "} from");
  append(j, "\"", 1);
  for (const char *s = target; *s; ++s) {
    if (*s == '\\' || *s == '"') {
      append(j, "\\", 1);
    }
    append(j, s, 1);
  }
  write_word(j, "\";");
}

/* Defer lookup until all top-level types in this compilation unit are known.
 * Only a name used as a type or static qualifier can pull in a sibling file. */
static void reference(Java *j) {
  Token token = j->l.token;
  if (!j->normalized || lookup(j->declared_types, token.text) ||
      token_is(&j->l, "int") || token_is(&j->l, "float") || token_is(&j->l, "double") ||
      token_is(&j->l, "boolean") || token_is(&j->l, "void") ||
      token_is(&j->l, "this") || token_is(&j->l, "super")) {
    return;
  }
  for (Reference *r = j->references; r; r = r->next) {
    if (!strcmp(r->token.text, token.text)) {
      return;
    }
  }
  Reference *r = source_alloc(j->l.source->arena, sizeof *r);
  *r = (Reference){j->references, token};
  j->references = r;
}

static void package_imports(Java *j) {
  for (Reference *r = j->references; r; r = r->next) {
    const char *simple = r->token.text, *name = simple;
    if (lookup(j->declared_types, simple)) {
      continue;
    }
    if (j->package) {
      size_t n = strlen(j->package) + strlen(simple) + 2;
      char *qualified = source_alloc(j->l.source->arena, n);
      snprintf(qualified, n, "%s.%s", j->package, simple);
      name = qualified;
    }
    const char *file = source_import(j, name, r->token.start);
    if (file) {
      j->l.token.start = r->token.start;
      emit_import(j, simple, file);
    }
  }
}

/* A module owns the list of Java imports its public entry implements. */
static void binding(Java *j, const char *name, const char *simple, size_t at) {
  const char *root = j->frontend->compiler_root;
  char *pattern = source_alloc(j->l.source->arena, strlen(root) + 32);
  sprintf(pattern, "%s/modules/*/java.bindings", root);
  glob_t files = {0};
  char *target = source_import(j, name, at);
  if (!glob(pattern, 0, NULL, &files)) {
    for (size_t i = 0; i < files.gl_pathc; i++) {
      const char *path = files.gl_pathv[i];
      FILE *file = fopen(path, "r");
      if (!file) {
        zx_error("cannot open Java binding table %s", path);
      }
      char qualified[512], entry[256];
      while (fscanf(file, "%511s %255s", qualified, entry) == 2) {
        if (strcmp(name, qualified)) {
          continue;
        }
        if (target) {
          source_error(j->l.source, at, "Java: ambiguous import %s", name);
        }
        size_t n = (size_t)(strrchr(path, '/') + 1 - path);
        target = source_alloc(j->l.source->arena, n + strlen(entry) + 1);
        memcpy(target, path, n);
        strcpy(target + n, entry);
      }
      fclose(file);
    }
  }
  globfree(&files);
  if (!target) {
    source_error(j->l.source, at, "Java: unsupported import %s", name);
  }
  emit_import(j, simple, target);
}

static void path(Java *j, int imported) {
  size_t at = j->l.token.start;
  const char *simple = identifier(j);
  char *name = source_text(j->l.source->arena, simple, strlen(simple));
  while (take(j, ".")) {
    simple = identifier(j);
    size_t n = strlen(name) + strlen(simple) + 2;
    if (n > 512) {
      error(j, "qualified name too long");
    }
    char *joined = source_alloc(j->l.source->arena, n);
    snprintf(joined, n, "%s.%s", name, simple);
    name = joined;
  }
  if (imported) {
    if (!strchr(name, '.')) {
      source_error(j->l.source, at, "Java: expected a qualified import");
    }
    binding(j, name, simple, at);
    declare(j, &j->declared_types, simple, name, 0);
  } else {
    j->package = name;
  }
  expect(j, ";");
}

static const char *type(Java *j) {
  if (token_is(&j->l, "long") || token_is(&j->l, "short") || token_is(&j->l, "byte") ||
      token_is(&j->l, "char")) {
    error(j, "unsupported primitive");
  }
  reference(j);
  const char *name = identifier(j);
  if (token_is(&j->l, "<")) {
    error(j, "generic types are unsupported");
  }
  if (take(j, "[")) {
    expect(j, "]");
    size_t n = strlen(name) + 3;
    char *array = source_alloc(j->l.source->arena, n);
    snprintf(array, n, "%s[]", name);
    return array;
  }
  return name;
}

static void annotation(Java *j, const char *name) {
  write_word(j, ":");
  size_t n = strcspn(name, "[");
  const char *base = source_text(j->l.source->arena, name, n);
  if (!strcmp(base, "float") || !strcmp(base, "double") || !strcmp(base, "int")) {
    base = "number";
  }
  if (!strcmp(base, "String")) {
    base = "string";
  }
  write_word(j, base);
  if (name[n]) {
    write_word(j, "[]");
  }
}

static const char *initial(const char *name) {
  if (!strcmp(name, "boolean")) {
    return "false";
  }
  if (!strcmp(name, "int") || !strcmp(name, "float") || !strcmp(name, "double")) {
    return "0";
  }
  return "null";
}

static int modifiers(Java *j) {
  int is_static = 0;
  for (;;) {
    if (take(j, "static")) {
      is_static = 1;
    } else if (take(j, "@")) {
      expect(j, "Override");
    } else if (!take(j, "public") && !take(j, "private") && !take(j, "protected") &&
               !take(j, "final")) {
      return is_static;
    }
  }
}

static void expression(Java *j, const char *target);

static void arguments(Java *j) {
  expect(j, "(");
  write_word(j, "(");
  if (!token_is(&j->l, ")")) {
    for (;;) {
      expression(j, NULL);
      if (!take(j, ",")) {
        break;
      }
      write_word(j, ",");
    }
  }
  expect(j, ")");
  write_word(j, ")");
}

static void expression(Java *j, const char *target) {
  if (++j->depth > 160) {
    error(j, "expression nesting too deep");
  }
  int narrow = target && !strcmp(target, "int"),
      single = target && !strcmp(target, "float");
  if (single) {
    write_word(j, "Math.fround(");
  }
  if (narrow) {
    write_word(j, "((");
  }
  int member = 0, any = 0;
  while (j->l.token.kind != TOK_END && !token_is(&j->l, ";") && !token_is(&j->l, ",") &&
         !token_is(&j->l, ")") && !token_is(&j->l, "]") && !token_is(&j->l, "}")) {
    Token t = j->l.token;
    any = 1;
    if (token_is(&j->l, "(")) {
      arguments(j);
    } else if (take(j, "[")) {
      write_word(j, "[");
      expression(j, NULL);
      expect(j, "]");
      write_word(j, "]");
    } else if (take(j, "new")) {
      reference(j);
      const char *name = identifier(j);
      if (take(j, "[")) {
        write_word(j, "new Array(");
        expression(j, "int");
        expect(j, "]");
        write_word(j, ").fill(");
        write_word(j, initial(name));
        write_word(j, ")");
      } else {
        write_word(j, "new");
        write_word(j, !strcmp(name, "RuntimeException") || !strcmp(name, "Exception")
                          ? "Error"
                          : name);
        arguments(j);
      }
    } else if (!member && take(j, "System")) {
      expect(j, ".");
      expect(j, "out");
      expect(j, ".");
      expect(j, "println");
      write_word(j, "$println");
      arguments(j);
    } else if (t.kind == TOK_NUMBER) {
      next(j);
      if (j->l.token.start == t.end && (take(j, "f") || take(j, "F"))) {
        write_word(j, "Math.fround(");
        write_word(j, t.text);
        write_word(j, ")");
      } else {
        write_word(j, t.text);
      }
    } else if (t.kind == TOK_STRING) {
      if (j->l.source->text[t.start] != '"') {
        error(j, "character literals are unsupported");
      }
      append(j, j->l.source->text + t.start, t.end - t.start);
      next(j);
    } else {
      if (t.kind == TOK_NAME && !member) {
        Name *m = lookup(j->members, t.text);
        Name *local = lookup(j->locals, t.text);
        if (!m && !local && after(j, ".")) {
          reference(j);
        }
        if (m && !local) {
          write_word(j, m->is_static ? j->owner : "this");
          write_word(j, ".");
        }
      } else if (t.kind == TOK_BIGINT || token_is(&j->l, "{") ||
                 token_is(&j->l, "=>") || token_is(&j->l, "->") ||
                 token_is(&j->l, "?.") || token_is(&j->l, "::")) {
        error(j, "unsupported expression");
      }
      write_word(j, token_is(&j->l, "==")   ? "==="
                    : token_is(&j->l, "!=") ? "!=="
                                            : t.text);
      next(j);
    }
    member = t.kind == TOK_OPERATOR && !strcmp(t.text, ".");
  }
  if (!any) {
    error(j, "expected an expression");
  }
  if (narrow) {
    write_word(j, ") | 0)");
  }
  if (single) {
    write_word(j, ")");
  }
  j->depth--;
}

static void block(Java *j);

static void statement(Java *j);

static void statement_body(Java *j) {
  if (take(j, "for")) {
    Name *scope = j->locals;
    expect(j, "(");
    write_word(j, "for (");
    if (take(j, ";")) {
      write_word(j, ";");
    } else {
      statement(j);
    }
    if (!token_is(&j->l, ";")) {
      expression(j, NULL);
    }
    expect(j, ";");
    write_word(j, ";");
    if (!token_is(&j->l, ")")) {
      expression(j, NULL);
    }
    expect(j, ")");
    write_word(j, ")");
    statement(j);
    j->locals = scope;
    return;
  }

  if (token_is(&j->l, "{")) {
    block(j);
    return;
  }
  if (token_is(&j->l, "if") || token_is(&j->l, "while")) {
    int conditional = token_is(&j->l, "if");
    write_word(j, j->l.token.text);
    next(j);
    arguments(j);
    statement(j);
    if (conditional && take(j, "else")) {
      write_word(j, "else");
      statement(j);
    }
    return;
  }
  if (take(j, "return")) {
    write_word(j, "return");
    if (!token_is(&j->l, ";")) {
      expression(j, j->result);
    }
  } else if (take(j, "throw")) {
    write_word(j, "throw");
    expression(j, NULL);
  } else if (take(j, "try")) {
    write_word(j, "try");
    block(j);
    expect(j, "catch");
    expect(j, "(");
    if (!take(j, "RuntimeException")) {
      expect(j, "Exception");
    }
    write_word(j, "catch (");
    write_word(j, identifier(j));
    write_word(j, ")");
    expect(j, ")");
    block(j);
    if (take(j, "finally")) {
      write_word(j, "finally");
      block(j);
    }
    return;
  } else {
    take(j, "final");
    Lexer look = j->l;
    lex_next(&look);
    int local = j->l.token.kind == TOK_NAME &&
                (look.token.kind == TOK_NAME ||
                 (token_take(&look, "[") && token_is(&look, "]")));
    if (local) {
      const char *kind = type(j), *name = identifier(j);
      declare(j, &j->locals, name, kind, 0);
      write_word(j, "let");
      write_word(j, name);
      annotation(j, kind);
      if (take(j, "=")) {
        write_word(j, "=");
        expression(j, kind);
      }
    } else if (j->l.token.kind == TOK_NAME && after(j, "=")) {
      const char *name = identifier(j);
      Name *n = lookup(j->locals, name);
      if (!n && (n = lookup(j->members, name))) {
        write_word(j, n->is_static ? j->owner : "this");
        write_word(j, ".");
      }
      write_word(j, name);
      expect(j, "=");
      write_word(j, "=");
      expression(j, n ? n->type : NULL);
    } else {
      expression(j, NULL);
    }
  }
  expect(j, ";");
  write_word(j, ";");
}

static void statement(Java *j) {
  if (++j->depth > 160) {
    error(j, "statement nesting too deep");
  }
  statement_body(j);
  j->depth--;
}

static void block(Java *j) {
  if (++j->depth > 160) {
    error(j, "block nesting too deep");
  }
  Name *scope = j->locals;
  expect(j, "{");
  write_word(j, "{");
  while (!take(j, "}")) {
    statement(j);
  }
  write_word(j, "}");
  j->locals = scope;
  j->depth--;
}

/* Java member lookup is independent of declaration order. Collect names
 * before parsing initializers and method bodies, respecting nested blocks. */
static void class_names(Java *j) {
  Java scan = *j;
  scan.normalized = NULL;
  scan.buffer = NULL;
  scan.capacity = scan.length = 0;
  while (!token_is(&scan.l, "}")) {
    int is_static = modifiers(&scan);
    int constructor = token_is(&scan.l, j->owner) && after(&scan, "(");
    const char *kind = constructor ? "void" : type(&scan);
    const char *name = identifier(&scan);
    if (lookup(j->members, name)) {
      error(&scan, "duplicate members and source overloads are unsupported");
    }
    declare(j, &j->members, name, kind, is_static);
    int braces = 0;
    while (scan.l.token.kind != TOK_END) {
      if (take(&scan, "{")) {
        braces++;
      } else if (take(&scan, "}")) {
        if (!braces) {
          error(&scan, "expected ';' or method body");
        }
        if (!--braces) {
          break;
        }
      } else if (!braces && take(&scan, ";")) {
        break;
      } else {
        next(&scan);
      }
    }
  }
}

static void member(Java *j, int interface) {
  int is_static = modifiers(j);
  if (is_static) {
    write_word(j, "static");
  }
  int constructor = token_is(&j->l, j->owner) && after(j, "(");
  const char *kind = constructor ? "void" : type(j);
  const char *name = identifier(j);
  write_word(j, constructor ? "constructor" : name);
  if (!take(j, "(")) {
    annotation(j, kind);
    write_word(j, "=");
    if (take(j, "=")) {
      expression(j, kind);
    } else {
      write_word(j, initial(kind));
    }
    expect(j, ";");
    write_word(j, ";");
    return;
  }
  j->result = kind;
  j->locals = NULL;
  write_word(j, "(");
  if (!token_is(&j->l, ")")) {
    for (;;) {
      take(j, "final");
      const char *parameter = type(j), *key = identifier(j);
      declare(j, &j->locals, key, parameter, 0);
      write_word(j, key);
      annotation(j, parameter);
      if (!take(j, ",")) {
        break;
      }
      write_word(j, ",");
    }
  }
  expect(j, ")");
  write_word(j, ")");
  if (!constructor) {
    annotation(j, kind);
  }
  if (interface) {
    expect(j, ";");
    write_word(j, ";");
  } else {
    block(j);
  }
  if (is_static && !strcmp(name, "main")) {
    if (j->entry || strcmp(kind, "void") || !j->locals || j->locals->next ||
        strcmp(j->locals->type, "String[]")) {
      error(j, "expected one static void main(String[] args)");
    }
    j->entry = j->owner;
  }
  j->locals = NULL;
}

Node *java_parse(Frontend *frontend, Source *source) {
  Source *normalized = source_alloc(source->arena, sizeof *normalized);
  Java j = {.l = {.source = source}, .frontend = frontend, .normalized = normalized};
  next(&j);
  write_word(&j, "import { print as $println } from \"ziran\";");
  if (take(&j, "package")) {
    path(&j, 0);
  }
  while (take(&j, "import")) {
    path(&j, 1);
  }
  if (j.l.token.kind == TOK_END) {
    error(&j, "expected class or interface");
  }
  while (j.l.token.kind != TOK_END) {
    modifiers(&j);
    int interface = take(&j, "interface");
    if (!interface) {
      expect(&j, "class");
    }
    write_word(&j, interface ? "export interface" : "export class");
    j.owner = identifier(&j);
    declare(&j, &j.declared_types, j.owner, NULL, 0);
    j.members = NULL;
    write_word(&j, j.owner);
    if (take(&j, "extends")) {
      write_word(&j, "extends");
      reference(&j);
      write_word(&j, identifier(&j));
    }
    if (take(&j, "implements")) {
      write_word(&j, "implements");
      do {
        reference(&j);
        write_word(&j, identifier(&j));
        if (token_is(&j.l, ",")) {
          write_word(&j, ",");
        }
      } while (take(&j, ","));
    }
    expect(&j, "{");
    write_word(&j, "{");
    class_names(&j);
    while (!take(&j, "}")) {
      member(&j, interface);
    }
    write_word(&j, "}");
  }
  if (j.entry) {
    write_word(&j, "export function main() {");
    write_word(&j, j.entry);
    write_word(&j, ".main([]); }");
  }
  package_imports(&j);
  *normalized = (Source){source->path, j.buffer, j.length, source->arena};
  return source_parse(normalized, 0);
}
