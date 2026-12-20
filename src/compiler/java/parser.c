/* Java declarations and expressions use the common class and expression
 * lowering. The intermediate syntax lives only in the compiler arena. */
#include "parser.h"
#include "../parser.h"
#include "../../platform/files.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "assignment.h"

typedef struct JavaModule JavaModule;

typedef struct Deferred {
  struct Deferred *next;
  Lexer start, end;
  struct Name *nested;
} Deferred;

typedef struct Name {
  struct Name *next;
  const char *name, *type;
  int is_static;
  const char *parameter, *overload, *thrown;
  struct Name *functional, *members, *parameters, *arguments;
  const char *base;
  int constructors, is_interface, is_final, is_record, is_method;
  struct Name *arities;
  int lazy, steps;
  struct Name *components, *permitted, *nested, *outer, *captures;
  const char *simple;
  Deferred *deferred;
  struct Name *annotations;
  int is_annotation, retained, inherited;
  const char *container;
} Name;

typedef struct Reference {
  struct Reference *next;
  Token token;
  int runtime;
} Reference;

typedef struct {
  Lexer l;
  Frontend *frontend;
  Source *normalized;
  Token last;
  char *buffer;
  size_t length, capacity, consumed;
  const char *owner, *entry, *result, *package;
  Name *members, *locals, *declared_types, *type_parameters;
  Reference *references;
  Name *imports, *static_imports, *patterns, *qualified;
  int abstract, is_final, is_native, in_switch, in_constructor, char_sequences;
  int synchronized, monitors, auto_closeable, threads, worker;
  Name *descriptor, *literals, *annotations;
  int class_objects, redirect, exception_types, services, finalization, in_main,
      weak_refs;
  JavaModule *module, *modules;
  const char *lambda_throws;
  Source *original;
  size_t *offsets;
  unsigned numeric;
  unsigned serial;
  unsigned depth;
} Java;

static void error(Java *j, const char *message) {
  source_error(j->l.source, j->l.token.start, "Java: %s near '%s'", message,
               j->l.token.text);
}

static const char *format(Java *j, const char *pattern, ...) {
  va_list args, copy;
  va_start(args, pattern);
  va_copy(copy, args);
  int length = vsnprintf(NULL, 0, pattern, args);
  va_end(args);
  if (length < 0) {
    error(j, "cannot format Java declaration");
  }
  char *result = source_alloc(j->l.source->arena, (size_t)length + 1);
  vsnprintf(result, (size_t)length + 1, pattern, copy);
  va_end(copy);
  return result;
}

static void append(Java *j, const char *text, size_t n) {
  if (j->normalized && n && *text != ' ' && *text != '\n') {
    Arena *arena = j->l.source->arena;
    size_t origin = text == j->last.text ? j->last.start : j->l.token.start;
    if (j->offsets) {
      origin = j->offsets[origin];
    }
    SourcePosition *prev = arena->positions;
    if (!prev || prev->generated != j->normalized || prev->origin != origin) {
      SourcePosition *position = source_alloc(arena, sizeof *position);
      *position = (SourcePosition){prev, j->normalized, j->original, j->length, origin};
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
  *n = (Name){.next = *names, .name = name, .type = type, .is_static = is_static};
  *names = n;
}

static void wrap(Java *j, size_t start, const char *prefix, const char *suffix);
#include "android_sdk.h"
#include "module_info.h"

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
  HostFileInfo status;
  if (host_stat(file, 1, &status) || status.kind != HOST_FILE) {
    const char *external = module_source(j, name);
    if (!external) {
      return NULL;
    }
    file = source_text(source->arena, external, strlen(external));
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

static void emit_import(Java *j, const char *simple, const char *target, int runtime) {
  size_t length = strlen(target);
  int types = !runtime || (length >= 5 && !strcmp(target + length - 5, ".d.ts"));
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
 * A signature needs the sibling declaration without embedding that version of
 * the class in a separately compiled client. A value use in either order
 * upgrades the import so constructors and static members remain executable. */
static void reference(Java *j, int runtime) {
  Token token = j->l.token;
  if (!j->normalized || lookup(j->declared_types, token.text) ||
      token_is(&j->l, "int") || token_is(&j->l, "float") || token_is(&j->l, "double") ||
      token_is(&j->l, "boolean") || token_is(&j->l, "void") ||
      token_is(&j->l, "this") || token_is(&j->l, "super")) {
    return;
  }
  for (Reference *r = j->references; r; r = r->next) {
    if (!strcmp(r->token.text, token.text)) {
      r->runtime |= runtime;
      return;
    }
  }
  Reference *r = source_alloc(j->l.source->arena, sizeof *r);
  *r = (Reference){j->references, token, runtime};
  j->references = r;
}

/* A qualified source name may be followed by a field or method selector.
 * Only consume a package prefix if a matching Java source unit exists. */
static void qualify(Java *j) {
  if (j->l.token.kind == TOK_NAME) {
    Name *owner = lookup(j->declared_types, j->l.token.text);
    if (owner && owner->nested && after(j, ".")) {
      Lexer look = j->l;
      lex_next(&look);
      lex_next(&look);
      Name *part = lookup(owner->nested, look.token.text);
      if (part) {
        next(j);
        next(j);
        j->l.token.text = part->type;
        return;
      }
    }
    if (j->descriptor) {
      Name *part = lookup(j->descriptor->nested, j->l.token.text);
      if (part && !lookup(j->locals, part->name) && !lookup(j->members, part->name)) {
        j->l.token.text = part->type;
        return;
      }
    }
  }
  if (!j->normalized || j->l.token.kind != TOK_NAME || !after(j, ".") ||
      lookup(j->locals, j->l.token.text) || lookup(j->members, j->l.token.text) ||
      lookup(j->declared_types, j->l.token.text) || token_is(&j->l, "this") ||
      token_is(&j->l, "super") || token_is(&j->l, "System")) {
    return;
  }
  Lexer look = j->l;
  const char *qualified = look.token.text;
  lex_next(&look);
  while (token_take(&look, ".") && look.token.kind == TOK_NAME) {
    const char *simple = look.token.text;
    qualified = format(j, "%s.%s", qualified, simple);
    if (strlen(qualified) > 512) {
      error(j, "qualified name too long");
    }
    const char *file = source_import(j, qualified, j->l.token.start);
    if (file) {
      Name *known = lookup(j->declared_types, simple);
      if (known && (!known->type || strcmp(known->type, qualified))) {
        error(j, "ambiguous qualified source name");
      }
      if (!known) {
        declare(j, &j->qualified, simple, file, 0);
        declare(j, &j->declared_types, simple, qualified, 0);
      }
      while (j->l.token.start < look.token.start) {
        next(j);
      }
      return;
    }
    lex_next(&look);
  }
}

static void package_imports(Java *j) {
  for (Name *name = j->qualified; name; name = name->next) {
    emit_import(j, name->name, name->type, 1);
  }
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
    if (!file) {
      for (Name *scope = j->imports; scope; scope = scope->next) {
        const char *candidate =
            source_import(j, format(j, "%s.%s", scope->name, simple), r->token.start);
        if (candidate) {
          if (file && strcmp(file, candidate)) {
            source_error(j->l.source, r->token.start, "Java: ambiguous import %s",
                         simple);
          }
          file = candidate;
        }
      }
    }
    if (file) {
      j->l.token.start = r->token.start;
      emit_import(j, simple, file, r->runtime);
    }
  }
}

/* Both SDK modules and a source directory may explicitly bind an imported
 * Java name to an entry. A local table can name a separately built ZX
 * library. Ambiguity with another binding or a source unit is an error. */
static const char *binding_table(Java *j, const char *path, const char *name, size_t at,
                                 const char *target) {
  FILE *file = host_fopen(path, "rb");
  if (!file) {
    if (errno != ENOENT && errno != ENOTDIR) {
      zx_error("cannot open Java binding table %s", path);
    }
    return target;
  }
  char qualified[512], entry[256];
  while (fscanf(file, "%511s %255s", qualified, entry) == 2) {
    if (strcmp(name, qualified)) {
      continue;
    }
    if (target) {
      fclose(file);
      source_error(j->l.source, at, "Java: ambiguous import %s", name);
    }
    size_t n = (size_t)(strrchr(path, '/') + 1 - path);
    target = format(j, "%s%s", source_text(j->l.source->arena, path, n), entry);
  }
  int failed = ferror(file);
  if (fclose(file) || failed) {
    zx_error("cannot read Java binding table %s", path);
  }
  return target;
}

static void binding(Java *j, const char *name, const char *simple, size_t at) {
  const char *directory = format(j, "%s/modules", j->frontend->compiler_root);
  const char *target = source_import(j, name, at);
  const char *source = j->l.source->path, *slash = strrchr(source, '/');
  const char *local =
      slash ? format(j, "%s/java.bindings",
                     source_text(j->l.source->arena, source, slash - source))
            : NULL;
  if (local) {
    target = binding_table(j, local, name, at, target);
  }
  char **names = NULL;
  int count = host_list(directory, &names);
  if (count < 0) {
    zx_error("cannot list Java binding modules %s: %s", directory, strerror(errno));
  }
  for (int i = 0; i < count; i++) {
    if (names[i][0] != '.') {
      const char *table = format(j, "%s/%s/java.bindings", directory, names[i]);
      if (!local || strcmp(table, local)) {
        target = binding_table(j, table, name, at, target);
      }
    }
    free(names[i]);
  }
  free(names);
  if (!target) {
    if (android_class(j, name)) {
      return;
    }
    source_error(j->l.source, at, "Java: unsupported import %s", name);
  }
  emit_import(j, simple, target, 1);
}

static void path(Java *j, int imported) {
  int is_static = imported && take(j, "static");
  size_t at = j->l.token.start;
  const char *simple = identifier(j);
  char *name = source_text(j->l.source->arena, simple, strlen(simple));
  while (take(j, ".")) {
    if (imported && !is_static && take(j, "*")) {
      declare(j, &j->imports, name, NULL, 0);
      expect(j, ";");
      return;
    }
    if (is_static && (token_is(&j->l, "*") || after(j, ";"))) {
      if (take(j, "*")) {
        const char *file = source_import(j, name, at);
        if (!file && android_class(j, name)) {
          const char *prefix = format(j, "%s#", name);
          size_t length = strlen(prefix);
          for (size_t index = android_lower_bound(prefix);
               index < sizeof android_constants / sizeof *android_constants &&
               !strncmp(android_name(index), prefix, length);
               index++) {
            declare(j, &j->static_imports, android_name(index) + length, simple, 1);
          }
          break;
        }
        if (!file) {
          error(j, "static wildcard import requires a source class");
        }
        Source unit = {.path = file, .arena = j->l.source->arena};
        unit.text = frontend_read_source(j->frontend, file, &unit.length);
        Lexer l = {.source = &unit, .java_literals = 1};
        int depth = 0;
        lex_next(&l);
        while (l.token.kind != TOK_END) {
          if (token_is(&l, "{")) {
            depth++;
          }
          if (token_is(&l, "}")) {
            depth--;
          }
          if (depth == 1 && token_take(&l, "static")) {
            while (token_take(&l, "public") || token_take(&l, "final")) {
            }
            if (l.token.kind == TOK_NAME) {
              lex_next(&l);
              if (l.token.kind == TOK_NAME) {
                declare(j, &j->static_imports, l.token.text, simple, 1);
              }
            }
            continue;
          }
          lex_next(&l);
        }
      } else {
        declare(j, &j->static_imports, identifier(j), simple, 1);
      }
      break;
    }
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
    if (!is_static && (!strcmp(name, "java.util.ServiceLoader") ||
                       !strcmp(name, "java.lang.ref.WeakReference") ||
                       !strcmp(name, "java.lang.CharSequence") ||
                       !strcmp(name, "java.io.PrintStream") ||
                       !strcmp(name, "java.io.ByteArrayOutputStream"))) {
      expect(j, ";");
      return;
    }
    binding(j, name, simple, at);
    declare(j, &j->declared_types, simple, name, 0);
  } else {
    j->package = name;
  }
  expect(j, ";");
}

static int integral(const char *name);

static const char *mapped_type(Java *j, const char *base) {
  if ((!strcmp(base, "Exception") || !strcmp(base, "RuntimeException")) &&
      !lookup(j->declared_types, base)) {
    j->exception_types = 1;
  }
  if (!strcmp(base, "Thread") && !lookup(j->declared_types, base)) {
    j->threads = 1;
    return "$JavaThread";
  }
  if (!strcmp(base, "double") || !strcmp(base, "float") || integral(base)) {
    return "number";
  }
  if (!strcmp(base, "Object") && !lookup(j->declared_types, base)) {
    return "unknown";
  }
  if ((!strcmp(base, "Class") || !strncmp(base, "Class<", 6)) &&
      !lookup(j->declared_types, "Class")) {
    return "$JavaClass";
  }
  if (!strcmp(base, "String")) {
    return "string";
  }
  if (!strcmp(base, "CharSequence") && !lookup(j->declared_types, base)) {
    j->char_sequences = 1;
    return "$JavaCharSequence";
  }
  if (!strcmp(base, "Integer") && !lookup(j->declared_types, base)) {
    return "Number";
  }
  Name *descriptor = lookup(j->declared_types, base);
  if (descriptor && descriptor->parameters) {
    const char *raw = base;
    for (Name *param = descriptor->parameters; param; param = param->next) {
      raw = format(j, "%s%cany", raw, raw == base ? '<' : ',');
    }
    return format(j, "%s>", raw);
  }
  return base;
}

/* Unbounded parameters and explicit, non-nested type arguments are handled
 * by the shared checker. They do not allocate runtime type descriptors. */
static const char *parameterized(Java *j, const char *name, int declaration) {
  if (!take(j, "<")) {
    return name;
  }
  if (!declaration && take(j, ">")) {
    return name;
  }
  const char *prefix = name;
  do {
    if (!declaration) {
      reference(j, 0);
    }
    const char *arg;
    if (!declaration && take(j, "?")) {
      arg = take(j, "extends") ? identifier(j) : "Object";
      if (take(j, "super")) {
        arg = identifier(j);
      }
    } else {
      arg = identifier(j);
    }
    if (declaration) {
      declare(j, &j->type_parameters, arg, NULL, 0);
      if (take(j, "extends")) {
        const char *bound = identifier(j);
        j->type_parameters->type = bound;
        arg = format(j, "%s extends %s", arg, mapped_type(j, bound));
        while (take(j, "&")) {
          arg = format(j, "%s & %s", arg, identifier(j));
        }
      }
    } else {
      arg = mapped_type(j, arg);
    }
    size_t size = strlen(prefix) + strlen(arg) + 3;
    char *next_name = source_alloc(j->l.source->arena, size);
    snprintf(next_name, size, "%s%c%s%s", prefix, prefix == name ? '<' : ',', arg,
             token_is(&j->l, ">") ? ">" : "");
    prefix = next_name;
  } while (take(j, ","));
  expect(j, ">");
  return prefix;
}

static const char *type(Java *j) {
  if (token_is(&j->l, "long")) {
    error(j, "unsupported primitive");
  }
  qualify(j);
  reference(j, 0);
  const char *name = parameterized(j, identifier(j), 0);
  while (take(j, "[")) {
    expect(j, "]");
    name = format(j, "%s[]", name);
  }
  return name;
}

static void annotation(Java *j, const char *name) {
  write_word(j, ":");
  size_t n = strcspn(name, "[");
  const char *base = source_text(j->l.source->arena, name, n);
  write_word(j, mapped_type(j, base));
  if (name[n]) {
    write_word(j, name + n);
  }
}

static const char *initial(const char *name) {
  if (!strcmp(name, "boolean")) {
    return "false";
  }
  if (integral(name) || !strcmp(name, "float") || !strcmp(name, "double")) {
    return "0";
  }
  return "null";
}

static int modifiers(Java *j);
static void skip_body(Java *j);
#include "annotations.h"

static int modifiers(Java *j) {
  j->annotations = NULL;
  Name **tail = &j->annotations;
  j->abstract = j->is_final = j->is_native = j->synchronized = 0;
  int is_static = 0;
  for (;;) {
    if (take(j, "static")) {
      is_static = 1;
    } else if (take(j, "abstract")) {
      j->abstract = 1;
    } else if (take(j, "final")) {
      j->is_final = 1;
    } else if (take(j, "synchronized")) {
      j->synchronized = 1;
    } else if (take(j, "native")) {
      j->is_native = 1;
    } else if (token_is(&j->l, "@") && !after(j, "interface")) {
      read_annotation(j, &tail);
    } else if (token_is(&j->l, "non") && after(j, "-")) {
      next(j);
      expect(j, "-");
      expect(j, "sealed");
    } else if (!take(j, "public") && !take(j, "private") && !take(j, "protected") &&
               !take(j, "strictfp") && !take(j, "transient") && !take(j, "volatile") &&
               !take(j, "sealed")) {
      return is_static;
    }
  }
}

static void expression(Java *j, const char *target);
static void block(Java *j);

static int argument_list(Java *j, const char *first) {
  int count = 0;
  expect(j, "(");
  write_word(j, "(");
  if (first) {
    write_word(j, first);
    if (!token_is(&j->l, ")")) {
      write_word(j, ",");
    }
  }
  if (!token_is(&j->l, ")")) {
    for (;;) {
      count++;
      expression(j, NULL);
      if (!take(j, ",")) {
        break;
      }
      write_word(j, ",");
    }
  }
  expect(j, ")");
  write_word(j, ")");
  return count;
}

static void arguments(Java *j) {
  argument_list(j, NULL);
}

/* Keep Java literal rules local to this frontend. A character occupies a
 * single UTF-16 code unit and participates in numeric expressions. */
static void character(Java *j, Token token) {
  const unsigned char *bytes = (const unsigned char *)token.text;
  size_t n = token.text_length;
  if (!n || n > 3 || (n == 1 && bytes[0] >= 128) ||
      (n == 2 && (bytes[0] & 0xe0) != 0xc0) || (n == 3 && (bytes[0] & 0xf0) != 0xe0)) {
    error(j, "expected one UTF-16 character");
  }
  unsigned code = n == 1 ? bytes[0] : bytes[0] & (n == 2 ? 31 : 15);
  for (size_t i = 1; i < n; i++) {
    if ((bytes[i] & 0xc0) != 0x80) {
      error(j, "invalid character literal");
    }
    code = (code << 6) | (bytes[i] & 63);
  }
  char number[16];
  snprintf(number, sizeof number, "%u", code);
  write_word(j, number);
}

static const char *number_literal(Java *j, Token t) {
  const char *text = t.text;
  int decimal = text[0] != '0' || !text[1] || !strchr("xXbB", text[1]);
  next(j);
  int suffix = decimal && j->l.token.start == t.end;
  int single = suffix && (take(j, "f") || take(j, "F"));
  int floating = single || (suffix && (take(j, "d") || take(j, "D"))) ||
                 (decimal && strpbrk(text, ".eE"));
  if (single) {
    j->numeric |= 1;
    write_word(j, "$javaF32(");
  }
  if (decimal && !floating && text[0] == '0' && text[1]) {
    const char *digits = text + 1;
    while (*digits == '_') {
      digits++;
    }
    if (!*digits || digits[strspn(digits, "01234567_")]) {
      source_error(j->l.source, t.start, "Java: invalid octal literal");
    }
    append(j, "0o", 2);
    write_word(j, digits);
  } else {
    write_word(j, text);
  }
  if (single) {
    write_word(j, ")");
  }
  return single ? "float" : floating ? "double" : "int";
}

static const char *class_object(Java *j, const char *name);

static int reified_array(Java *j, const char *element) {
  return j->class_objects ||
         (!integral(element) && strcmp(element, "float") && strcmp(element, "double") &&
          strcmp(element, "boolean") && !strchr(element, '['));
}

static void array_initializer(Java *j, const char *element) {
  int reified = reified_array(j, element);
  if (reified) {
    /* An Object[] can mix unrelated values and arrays of different ranks.
     * Use the declared element type instead of inferring it from the first item. */
    int object = !strcmp(element, "Object") && !lookup(j->declared_types, element);
    write_word(j, format(j, object ? "$javaArray<unknown>(%s," : "$javaArray(%s,",
                         class_object(j, format(j, "%s[]", element))));
  }
  expect(j, "{");
  write_word(j, "[");
  while (!token_is(&j->l, "}")) {
    expression(j, element);
    if (!take(j, ",")) {
      break;
    }
    write_word(j, ",");
  }
  expect(j, "}");
  write_word(j, "]");
  if (reified) {
    write_word(j, ")");
  }
}

/* Insert a numeric conversion only after both operands are known. Keep the
 * generated offsets of the original operands valid for diagnostic mapping. */
static void wrap(Java *j, size_t start, const char *prefix, const char *suffix) {
  size_t n = strlen(prefix), end = j->length;
  Source *normalized = j->normalized;
  j->normalized = NULL;
  append(j, prefix, n);
  j->normalized = normalized;
  memmove(j->buffer + start + n, j->buffer + start, end - start);
  memcpy(j->buffer + start, prefix, n);
  for (SourcePosition *p = j->l.source->arena->positions;
       p && p->generated == normalized && p->offset >= start; p = p->previous) {
    p->offset += n;
  }
  write_word(j, suffix);
}

static int integral(const char *name) {
  return !strcmp(name, "int") || !strcmp(name, "byte") || !strcmp(name, "short") ||
         !strcmp(name, "char");
}

static void convert(Java *j, size_t start, const char *target, const char *from) {
  if (target &&
      ((!strcmp(from, "boolean") &&
        (integral(target) || !strcmp(target, "double") || !strcmp(target, "float"))) ||
       (!strcmp(target, "boolean") &&
        (integral(from) || !strcmp(from, "double") || !strcmp(from, "float"))))) {
    error(j, "forbidden boolean conversion");
  }
  if (target && !strcmp(from, "Integer") && !lookup(j->declared_types, from) &&
      (integral(target) || !strcmp(target, "double") || !strcmp(target, "float"))) {
    wrap(j, start, "Number(", ")");
    from = "int";
  }
  if (!target || (!strcmp(target, from) && strcmp(target, "int"))) {
    return;
  }
  if (!strcmp(target, "Integer") && !lookup(j->declared_types, target) &&
      integral(from)) {
    wrap(j, start, "new Number(", ")");
  } else if (!strcmp(target, "float")) {
    j->numeric |= 1;
    wrap(j, start, "$javaF32(", ")");
  } else if (integral(target)) {
    if (!strcmp(from, "double") || !strcmp(from, "float")) {
      j->numeric |= 2;
      wrap(j, start, "$javaI32(", ")");
    }
    if (!strcmp(target, "byte")) {
      wrap(j, start, "((", ") << 24 >> 24)");
    } else if (!strcmp(target, "short")) {
      wrap(j, start, "((", ") << 16 >> 16)");
    } else if (!strcmp(target, "char")) {
      wrap(j, start, "((", ") & 65535)");
    } else {
      wrap(j, start, "((", ") | 0)");
    }
  }
}

static const char *operation(Java *j, int minimum);

/* A closing delimiter on its own line participates in the common indent.
 * Strip incidental whitespace before interpreting the Java escapes. */
static void text_block(Java *j, Token token) {
  const char *p = token.text, *end = p + token.text_length;
  while (p < end && strchr(" \t\f", *p)) {
    p++;
  }
  if (p == end || !strchr("\r\n", *p)) {
    error(j, "expected a line break after the text block opener");
  }
  if (*p++ == '\r' && p < end && *p == '\n') {
    p++;
  }
  size_t indent = SIZE_MAX;
  const char *first = p;
  for (;;) {
    const char *line = p;
    while (p < end && strchr(" \t\f", *p)) {
      p++;
    }
    if ((p == end || !strchr("\r\n", *p)) && (size_t)(p - line) < indent) {
      indent = p - line;
    }
    while (p < end && !strchr("\r\n", *p)) {
      p++;
    }
    if (p == end) {
      break;
    }
    if (*p++ == '\r' && p < end && *p == '\n') {
      p++;
    }
  }
  append(j, "\"", 1);
  p = first;
  while (p < end) {
    const char *line = p;
    while (p < end && !strchr("\r\n", *p)) {
      p++;
    }
    const char *last = p;
    while (last > line && strchr(" \t\f", last[-1])) {
      last--;
    }
    int continued = 0;
    for (const char *q =
             line + (indent < (size_t)(last - line) ? indent : (size_t)(last - line));
         q < last; q++) {
      if (*q == '\\') {
        if (++q == last) {
          continued = 1;
          break;
        }
        if (*q == 's') {
          append(j, " ", 1);
        } else {
          append(j, q - 1, 2);
        }
      } else {
        if (*q == '"') {
          append(j, "\\", 1);
        }
        append(j, q, 1);
      }
    }
    if (p < end) {
      if (!continued) {
        append(j, "\\n", 2);
      }
      if (*p++ == '\r' && p < end && *p == '\n') {
        p++;
      }
    }
  }
  write_word(j, "\"");
}

static void switch_body(Java *j, int as_expression);

static Name *resolve_method(Java *j, Name *method, const char *argument) {
  for (Name *m = method; m; m = lookup(m->next, method->name)) {
    if (argument && m->parameter && !strcmp(argument, m->parameter)) {
      return m;
    }
  }
  if (argument) {
    Name *base = lookup(j->declared_types, argument);
    for (unsigned depth = 0; base && base->base && depth < 160; depth++) {
      for (Name *m = method; m; m = lookup(m->next, method->name)) {
        if (m->parameter && !strcmp(m->parameter, base->base)) {
          return m;
        }
      }
      base = lookup(j->declared_types, base->base);
    }
    for (Name *m = method; m; m = lookup(m->next, method->name)) {
      if (m->parameter &&
          ((!strcmp(argument, "int") && !strcmp(m->parameter, "Integer")) ||
           (!strcmp(argument, "Integer") && !strcmp(m->parameter, "int")))) {
        return m;
      }
    }
    if (!strcmp(argument, "String")) {
      for (Name *m = method; m; m = lookup(m->next, method->name)) {
        if (m->parameter && !strcmp(m->parameter, "CharSequence")) {
          return m;
        }
      }
    }
    for (Name *m = method; m; m = lookup(m->next, method->name)) {
      if (m->parameter && !strcmp(m->parameter, "Object")) {
        return m;
      }
    }
  }
  error(j, "no applicable single-argument overload");
  return NULL;
}

static const char *overloaded_call(Java *j, Name *method) {
  expect(j, "(");
  size_t start = j->length;
  write_word(j, "(");
  size_t value = j->length;
  const char *argument = operation(j, 2);
  Name *resolved = resolve_method(j, method, argument);
  convert(j, value, resolved->parameter, argument);
  expect(j, ")");
  wrap(j, start, resolved->overload, ")");
  return resolved->type;
}

static const char *class_marker(Java *j, const char *name, int declaration);

static const char *type_test(Java *j, const char *name) {
  if (!strcmp(name, "String")) {
    return "typeof value === 'string'";
  }
  if (!strcmp(name, "boolean")) {
    return "typeof value === 'boolean'";
  }
  if (!strcmp(name, "Object")) {
    return "value != null";
  }
  if (!strcmp(name, "CharSequence") && !lookup(j->declared_types, name)) {
    return format(j,
                  "typeof value === 'string' || (typeof value === 'object' && value "
                  "!== null && %s in value)",
                  class_marker(j, name, 0));
  }
  const char *base = source_text(j->l.source->arena, name, strcspn(name, "<"));
  return format(j, "typeof value === 'object' && value !== null && %s in value",
                class_marker(j, base, 0));
}

#include "class_objects.h"
#include "finalization.h"

static void class_declaration(Java *j, Name *nested, int local, const char *anonymous,
                              int arity);

static const char *static_owner(Java *j) {
  return j->descriptor->is_interface ? format(j, "$static$%s", j->owner) : j->owner;
}

static const char *operand(Java *j) {
  size_t primary_start = j->length;
  int type_qualifier = 0;
  qualify(j);
  Token t = j->l.token;
  const char *kind = "";
  const char *android_type = android_expression(j);
  if (android_type) {
    kind = android_type;
  } else if (token_is(&j->l, "ServiceLoader") &&
             !lookup(j->declared_types, "ServiceLoader") && after(j, ".")) {
    service_loader(j);
  } else if (literal_ahead(j)) {
    reference(j, 1);
    const char *name = type(j);
    expect(j, ".");
    expect(j, "class");
    write_word(j, class_object(j, name));
    kind = "Class";
  } else if (token_is(&j->l, "Class") && !lookup(j->declared_types, "Class") &&
             after(j, ".")) {
    next(j);
    expect(j, ".");
    expect(j, "forName");
    write_word(j, "$forName");
    arguments(j);
    kind = "Class";
  } else if (token_is(&j->l, "(")) {
    Lexer look = j->l;
    lex_next(&look);
    const char *cast = look.token.text;
    if (look.token.kind == TOK_NAME && !lookup(j->locals, cast) &&
        (lookup(j->declared_types, cast) || !strcmp(cast, "String") ||
         !strcmp(cast, "Object") || !strcmp(cast, "boolean") ||
         (!strcmp(cast, "CharSequence") && !lookup(j->declared_types, cast)))) {
      lex_next(&look);
      if (token_is(&look, ")") || token_is(&look, "<")) {
        next(j);
        cast = type(j);
        expect(j, ")");
        size_t start = j->length;
        operation(j, 14);
        const char *prefix =
            format(j,
                   "((value: unknown) => { if (value !== null && !(%s)) throw new "
                   "Error('ClassCastException'); return value as %s; })(",
                   type_test(j, cast), mapped_type(j, cast));
        wrap(j, start, prefix, ")");
        return cast;
      }
    }
    if (look.token.kind == TOK_NAME &&
        (integral(cast) || !strcmp(cast, "float") || !strcmp(cast, "double"))) {
      next(j);
      next(j);
      expect(j, ")");
      size_t start = j->length;
      const char *from = operation(j, 14);
      convert(j, start, cast, from);
      return cast;
    }
    next(j);
    write_word(j, "(");
    kind = operation(j, 2);
    expect(j, ")");
    write_word(j, ")");
  } else if (token_is(&j->l, "-") || token_is(&j->l, "+") || token_is(&j->l, "!") ||
             token_is(&j->l, "~") || token_is(&j->l, "++") || token_is(&j->l, "--")) {
    size_t start = j->length;
    write_word(j, t.text);
    next(j);
    kind = operation(j, 14);
    if (!strcmp(t.text, "-") && integral(kind)) {
      wrap(j, start, "((", ") | 0)");
      return "int";
    }
    return !strcmp(t.text, "!") ? "boolean" : kind;
  } else if (take(j, "switch")) {
    write_word(j, "(() => {");
    switch_body(j, 1);
    write_word(j, "})()");
  } else if (take(j, "new")) {
    qualify(j);
    reference(j, 1);
    const char *name = parameterized(j, identifier(j), 0);
    if ((!strcmp(name, "PrintStream") || !strcmp(name, "ByteArrayOutputStream")) &&
        !lookup(j->declared_types, name)) {
      j->redirect = 1;
      write_word(j, "new");
      write_word(j, name);
      arguments(j);
      kind = name;
    } else if (!strcmp(name, "Thread") && !lookup(j->declared_types, name) &&
               take(j, "(")) {
      j->threads = 1;
      expect(j, "(");
      expect(j, ")");
      expect(j, "->");
      int worker = j->worker;
      j->worker = 1;
      write_word(j, "new $JavaThread((function* ()");
      if (token_is(&j->l, "{")) {
        block(j);
      } else {
        write_word(j, "{");
        expression(j, NULL);
        write_word(j, "; }");
      }
      write_word(j, ")())");
      j->worker = worker;
      expect(j, ")");
      kind = "Thread";
    } else if (take(j, "[")) {
      kind = format(j, "%s[]", name);
      if (take(j, "]")) {
        array_initializer(j, name);
      } else {
        if (reified_array(j, name)) {
          write_word(j, format(j, "$javaArray(%s,", class_object(j, kind)));
        }
        write_word(
            j, format(j,
                      "((length: number) => { if (length < 0) throw new "
                      "Error('NegativeArraySizeException'); const result: %s[] = []; "
                      "result.length = length; return result.fill(%s); })(",
                      mapped_type(j, name),
                      !strcmp(initial(name), "null") ? "null as any" : initial(name)));
        expression(j, "int");
        expect(j, "]");
        write_word(j, ")");
        if (reified_array(j, name)) {
          write_word(j, ")");
        }
      }
    } else {
      Name *created = lookup(j->declared_types, name);
      size_t args = j->length;
      int arity = argument_list(j, created && created->outer ? "this" : NULL);
      if (take(j, "{")) {
        // An anonymous constructor forwards the evaluated argument list to
        // the superclass. Its lexical environment captures surrounding locals.
        const char *arguments_text =
            source_text(j->l.source->arena, j->buffer + args, j->length - args);
        j->length = args;
        write_word(j, "new (");
        class_declaration(j, NULL, 1, name, arity);
        write_word(j, ")");
        write_word(j, arguments_text);
      } else {
        const char *ctor =
            !strcmp(name, "RuntimeException") || !strcmp(name, "Exception") ? "Error"
                                                                            : name;
        wrap(j, args, format(j, "new %s", ctor), "");
        if (created && created->lazy) {
          wrap(j, args, format(j, "(() => { %s.$initialize(); return ", ctor),
               "; })()");
        }
      }
      if (j->finalization && created) {
        wrap(j, args, "$register(", ")");
      }
      if (!strcmp(name, "WeakReference") && !created) {
        j->weak_refs = 1;
      }
      kind = name;
    }
  } else if (token_is(&j->l, "Thread") && !lookup(j->declared_types, "Thread") &&
             !lookup(j->locals, "Thread")) {
    next(j);
    expect(j, ".");
    if (take(j, "holdsLock")) {
      j->monitors = 1;
      write_word(j, "$holdsLock");
      arguments(j);
      kind = "boolean";
    } else {
      j->threads = 1;
      if (take(j, "currentThread")) {
        expect(j, "(");
        expect(j, ")");
        write_word(j, "$current");
        kind = "Thread";
      } else if (take(j, "interrupted")) {
        write_word(j, "$interrupted");
        arguments(j);
        kind = "boolean";
      } else if (take(j, "yield")) {
        expect(j, "(");
        expect(j, ")");
        write_word(j, j->worker ? "yield" : "$schedule(false)");
        kind = "void";
      } else if (take(j, "sleep")) {
        expect(j, "(");
        if (j->l.token.kind != TOK_NUMBER || strcmp(j->l.token.text, "0")) {
          error(j, "only zero-duration sleeps are supported");
        }
        next(j);
        expect(j, ")");
        write_word(j, j->worker ? "{ $checkInterrupt(); yield; }"
                                : "{ $checkInterrupt(); $schedule(false); }");
        kind = "void";
      } else {
        error(j, "unsupported Thread method");
      }
    }
  } else if (take(j, "System")) {
    expect(j, ".");
    if (take(j, "gc")) {
      collect_garbage(j);
    } else if (take(j, "runFinalization")) {
      write_word(j, "$runFinalization");
      arguments(j);
    } else if (take(j, "setOut")) {
      j->redirect = 1;
      write_word(j, "$setOut");
      arguments(j);
    } else {
      expect(j, "out");
      if (!j->redirect && take(j, ".")) {
        expect(j, "println");
        write_word(j, "$println");
        arguments(j);
      } else {
        j->redirect = 1;
        write_word(j, "$out");
        kind = "PrintStream";
      }
    }
  } else if (t.kind == TOK_NUMBER) {
    kind = number_literal(j, t);
  } else if (t.kind == TOK_STRING) {
    if (j->l.source->text[t.start] == '\'') {
      character(j, t);
      kind = "char";
    } else {
      if (t.end - t.start >= 6 && !memcmp(j->l.source->text + t.start, "\"\"\"", 3)) {
        text_block(j, t);
      } else {
        append(j, j->l.source->text + t.start, t.end - t.start);
      }
      kind = "String";
    }
    next(j);
  } else if (t.kind == TOK_NAME) {
    Name *n = lookup(j->locals, t.text);
    if (!n && (n = lookup(j->members, t.text))) {
      write_word(j, n->is_static ? static_owner(j) : "this");
      write_word(j, ".");
    }
    if (!n && j->descriptor->outer &&
        (n = lookup(j->descriptor->outer->members, t.text))) {
      write_word(j, n->is_static ? j->descriptor->outer->name : "this.$outer");
      write_word(j, ".");
    }
    if (n) {
      kind = n->type;
    } else if (token_is(&j->l, "true") || token_is(&j->l, "false")) {
      kind = "boolean";
    } else if (token_is(&j->l, "this") || token_is(&j->l, j->owner)) {
      kind = j->owner;
    } else if ((n = lookup(j->static_imports, t.text))) {
      write_word(j, n->type);
      write_word(j, ".");
      n = NULL;
    } else if (after(j, ".")) {
      reference(j, 1);
      kind = t.text;
    }
    const char *name = identifier(j);
    if (n && n->overload) {
      kind = overloaded_call(j, n);
    } else {
      Name *owner = !n ? lookup(j->declared_types, name) : NULL;
      type_qualifier = owner && token_is(&j->l, ".");
      if (owner && owner->lazy && owner != j->descriptor && token_is(&j->l, ".")) {
        Lexer look = j->l;
        lex_next(&look);
        Name *m = lookup(owner->members, look.token.text);
        write_word(j, m && m->is_final && !m->is_method
                          ? name
                          : format(j, "(() => { %s.$initialize(); return %s; })()",
                                   name, name));
      } else if (owner && owner->is_interface && token_is(&j->l, ".")) {
        write_word(j, format(j, "$static$%s", name));
      } else {
        write_word(j, n && n->base && !token_is(&j->l, "(") ? n->base : name);
      }
    }
  } else {
    error(j, "expected an expression");
  }
  for (;;) {
    if (token_is(&j->l, "(")) {
      arguments(j);
    } else if (take(j, "[")) {
      write_word(j, "[");
      int local_array = t.kind == TOK_NAME && lookup(j->locals, t.text) &&
                        strchr(kind, '[') &&
                        !strcmp(lookup(j->locals, t.text)->type, kind);
      if (local_array) {
        write_word(
            j,
            "((length: number, index: number) => { if (index < 0 || index >= length) "
            "throw new Error(\"Array index out of bounds\"); return index; })(");
        write_word(j, t.text);
        write_word(j, ".length,");
      }
      expression(j, "int");
      if (local_array) {
        write_word(j, ")");
      }
      expect(j, "]");
      write_word(j, "]");
      kind = strchr(kind, '[') ? source_text(j->l.source->arena, kind, strlen(kind) - 2)
                               : "";
    } else if (take(j, ".")) {
      const char *name = identifier(j);
      /* A module export reached through a type name is not an Object method.
       * Subsequent members operate on the value returned by that export. */
      int instance = !type_qualifier;
      type_qualifier = 0;
      if (instance && !strcmp(name, "getClass") && take(j, "(")) {
        expect(j, ")");
        class_object(j, "String");
        wrap(j, primary_start, "$getClass(", ")");
        kind = "Class";
        continue;
      }
      if (!strcmp(name, "this") && j->descriptor->outer &&
          !strcmp(kind, j->descriptor->outer->name)) {
        j->length = primary_start;
        write_word(j, "this.$outer");
        continue;
      }
      if (!strcmp(name, "new")) {
        Name *enclosing = lookup(j->declared_types, kind);
        const char *simple = identifier(j);
        Name *part = enclosing ? lookup(enclosing->nested, simple) : NULL;
        if (!part || part->is_static) {
          error(j, "expected an inner class");
        }
        kind = part->type;
        wrap(j, primary_start, format(j, "new %s(", kind), "");
        expect(j, "(");
        if (!token_is(&j->l, ")")) {
          do {
            write_word(j, ",");
            expression(j, NULL);
          } while (take(j, ","));
        }
        expect(j, ")");
        write_word(j, ")");
        continue;
      }
      if (instance && !strcmp(name, "wait") && take(j, "(")) {
        expect(j, ")");
        j->threads = 1;
        wrap(j, primary_start, "{ $suspend(",
             j->worker ? "); yield; $resume(); }" : "); $resume(); }");
        kind = "void";
        continue;
      }
      if (instance && (!strcmp(name, "notify") || !strcmp(name, "notifyAll")) &&
          take(j, "(")) {
        expect(j, ")");
        j->monitors = 1;
        wrap(j, primary_start, "$notify(",
             !strcmp(name, "notifyAll") ? ",true)" : ",false)");
        kind = "void";
        continue;
      }
      /* Java String and CharSequence expose UTF-16 units. The shared string
       * core supplies storage; these bounds and dispatch rules are Java's. */
      int string = !strcmp(kind, "String") && !lookup(j->declared_types, kind);
      int sequence = !strcmp(kind, "CharSequence") && !lookup(j->declared_types, kind);
      if (instance && (string || sequence) && !strcmp(name, "length") && take(j, "(")) {
        expect(j, ")");
        if (sequence) {
          wrap(j, primary_start,
               "((value: $JavaCharSequence) => typeof value === 'string' ? "
               "value.length : value.length())(",
               ")");
          j->char_sequences = 1;
        } else {
          write_word(j, ".length");
        }
        kind = "int";
        continue;
      }
      if (instance && (string || sequence) && !strcmp(name, "charAt") && take(j, "(")) {
        wrap(j, primary_start,
             sequence ? "((value: $JavaCharSequence, index: number) => { "
                        "if (typeof value !== 'string') return value.charAt(index); "
                        "if (index < 0 || index >= value.length) throw new "
                        "Error('StringIndexOutOfBoundsException'); "
                        "return value.charCodeAt(index); })("
                      : "((value: string, index: number) => { "
                        "if (index < 0 || index >= value.length) throw new "
                        "Error('StringIndexOutOfBoundsException'); "
                        "return value.charCodeAt(index); })(",
             "");
        write_word(j, ",");
        expression(j, "int");
        expect(j, ")");
        write_word(j, ")");
        if (sequence) {
          j->char_sequences = 1;
        }
        kind = "char";
        continue;
      }
      if (instance && (string || sequence) && !strcmp(name, "toString") &&
          take(j, "(")) {
        expect(j, ")");
        wrap(j, primary_start,
             "((value: $JavaCharSequence) => typeof value === 'string' ? "
             "value : value.toString())(",
             ")");
        j->char_sequences = 1;
        kind = "String";
        continue;
      }
      if (instance && (string || sequence) && !strcmp(name, "subSequence") &&
          take(j, "(")) {
        wrap(j, primary_start,
             "((value: $JavaCharSequence, start: number, end: number): "
             "$JavaCharSequence => { "
             "if (typeof value !== 'string') return value.subSequence(start, end); "
             "if (start < 0 || end < start || end > value.length) throw new "
             "Error('StringIndexOutOfBoundsException'); "
             "return value.substring(start, end); })(",
             "");
        write_word(j, ",");
        expression(j, "int");
        expect(j, ",");
        write_word(j, ",");
        expression(j, "int");
        expect(j, ")");
        write_word(j, ")");
        j->char_sequences = 1;
        kind = "CharSequence";
        continue;
      }
      Name *owner = lookup(j->declared_types, kind);
      Name *field = !strcmp(kind, j->owner) ? lookup(j->members, name)
                    : owner                 ? lookup(owner->members, name)
                                            : NULL;
      kind = field                                          ? field->type
             : strchr(kind, '[') && !strcmp(name, "length") ? "int"
                                                            : "";
      write_word(j, ".");
      if (field && field->overload) {
        kind = overloaded_call(j, field);
      } else {
        write_word(j,
                   field && field->base && !token_is(&j->l, "(") ? field->base : name);
      }
    } else {
      if (token_is(&j->l, "++") || token_is(&j->l, "--")) {
        write_word(j, j->l.token.text);
        next(j);
      }
      return kind;
    }
  }
}

/* Source classes are constructed as ZX records. A qualified marker is
 * inherited with the base record and cannot collide with a Java identifier.
 * The tested expression must run exactly once, including for null. */
static const char *class_marker(Java *j, const char *name, int declaration) {
  Name *import = declaration ? NULL : lookup(j->declared_types, name);
  const char *package = j->package;
  if (import && import->type) {
    package = NULL;
    name = import->type;
  }
  size_t length = strlen(name) + (package ? strlen(package) : 0) + 20;
  char *marker = source_alloc(j->l.source->arena, length);
  snprintf(marker, length, "\"[[java:%s%s%s]]\"", package ? package : "",
           package ? "." : "", name);
  return marker;
}

/* Use the common parser's precedence. Java promotes narrow integer operands
 * to int and rounds a numeric result before its enclosing operation. */
/* The shared type syntax has already normalized String and boxed Integer.
 * Substitute the actual argument of a single-parameter source declaration. */
static const char *substitute(Java *j, Name *descriptor, const char *target,
                              const char *parameter) {
  if (!parameter || !descriptor->parameters || descriptor->parameters->next ||
      strcmp(parameter, descriptor->parameters->name)) {
    return parameter;
  }
  const char *open = strchr(target, '<');
  if (!open) {
    return descriptor->parameters->type ? descriptor->parameters->type : "Object";
  }
  const char *actual =
      source_text(j->l.source->arena, open + 1, strcspn(open + 1, ">"));
  return !strcmp(actual, "string")   ? "String"
         : !strcmp(actual, "Number") ? "Integer"
                                     : actual;
}

static Name *functional_method(Java *j, const char *target) {
  const char *raw = source_text(j->l.source->arena, target, strcspn(target, "<"));
  Name *descriptor = lookup(j->declared_types, raw);
  if (!descriptor || !descriptor->functional) {
    return NULL;
  }
  Name *method = source_alloc(j->l.source->arena, sizeof *method);
  *method = *descriptor->functional;
  method->parameter = substitute(j, descriptor, target, method->parameter);
  Name **tail = &method->arguments;
  for (Name *arg = descriptor->functional->arguments; arg; arg = arg->next) {
    Name *copy = source_alloc(j->l.source->arena, sizeof *copy);
    *copy = *arg;
    copy->type = substitute(j, descriptor, target, arg->type);
    copy->next = NULL;
    *tail = copy;
    tail = &copy->next;
  }
  method->type = substitute(j, descriptor, target, method->type);
  method->thrown = substitute(j, descriptor, target, method->thrown);
  return method;
}

static const char *record_pattern(Java *j, const char *left, const char *tested,
                                  const char *test) {
  Name *record = lookup(j->declared_types, tested);
  if (!record || !record->is_record) {
    error(j, "expected a record pattern");
  }
  const char *target =
      !strncmp(left, tested, strlen(tested)) && left[strlen(tested)] == '<' ? left
                                                                            : tested;
  const char *prefix = format(
      j, "((value: unknown) => { if (!(%s)) return false; const record = value as %s;",
      test, mapped_type(j, target));
  for (Name *c = record->components; c; c = c->next) {
    expect(j, "var");
    const char *binding = identifier(j);
    const char *kind = substitute(j, record, target, c->type);
    declare(j, &j->patterns, binding, kind, 0);
    declare(j, &j->locals, binding, kind, 0);
    prefix = format(j, "%s %s = record.%s();", prefix, binding, c->name);
    if (c->next) {
      expect(j, ",");
    }
  }
  expect(j, ")");
  return format(j, "%s return true; })(", prefix);
}

static const char *operation(Java *j, int minimum) {
  if (++j->depth > 160) {
    error(j, "expression nesting too deep");
  }
  size_t start = j->length;
  Name *array = NULL;
  if (j->l.token.kind == TOK_NAME && after(j, "[")) {
    array = lookup(j->locals, j->l.token.text);
  }
  const char *left = operand(j);
  int checked = array && strchr(array->type, '[') && token_is(&j->l, "=") &&
                !strcmp(j->last.text, "]") && !integral(left) &&
                strcmp(left, "double") && strcmp(left, "float") &&
                strcmp(left, "boolean");
  for (;;) {
    const char *op = j->l.token.text;
    int level = j->l.token.kind == TOK_OPERATOR || token_is(&j->l, "instanceof")
                    ? parse_precedence(op)
                    : 0;
    if (level < minimum) {
      break;
    }
    if (take(j, "instanceof")) {
      const char *tested = type(j);
      const char *test = type_test(j, tested);
      const char *prefix = format(j, "((value: unknown) => %s)(", test);
      if (take(j, "(")) {
        prefix = record_pattern(j, left, tested, test);
      } else if (j->l.token.kind == TOK_NAME) {
        const char *binding = identifier(j);
        declare(j, &j->patterns, binding, tested, 0);
        declare(j, &j->locals, binding, tested, 0);
        prefix = format(j,
                        "((value: unknown) => { if (!(%s)) return false; %s = value as "
                        "%s; return true; })(",
                        test, binding, mapped_type(j, tested));
      }
      wrap(j, start, prefix, ")");
      left = "boolean";
      continue;
    }
    if (take(j, "?")) {
      write_word(j, "?");
      const char *yes = operation(j, 2);
      expect(j, ":");
      write_word(j, ":");
      const char *no = operation(j, 3);
      left = !strcmp(yes, no) ? yes : "";
      continue;
    }
    size_t operator_at = j->length;
    write_word(j, !strcmp(op, "==") ? "===" : !strcmp(op, "!=") ? "!==" : op);
    next(j);
    size_t rhs = j->length;
    const char *right = operation(j, level == 2 ? level : level + 1);
    if (level == 2) {
      if (!strcmp(op, "=")) {
        convert(j, rhs, left, right);
        if (checked) {
          class_object(j, array->type);
          wrap(j, rhs, format(j, "$checkedStore(%s,", array->name), ")");
        }
      }
    } else if (level == 4 || level == 5 || level == 9 || level == 10) {
      left = "boolean";
    } else if (level >= 6 && level <= 8 && !strcmp(left, "boolean") &&
               !strcmp(right, "boolean")) {
      /* Eager boolean operators must evaluate both operands, in order. */
      wrap(j, rhs, "Number(", ")");
      j->buffer[operator_at] = ')';
      j->buffer[operator_at + 1] = *op;
      wrap(j, start, "((Number(", ") !== 0)");
    } else if (level == 11 || (integral(left) && integral(right))) {
      if (!strcmp(op, "/") || !strcmp(op, "%")) {
        wrap(j, rhs,
             "((divisor: number) => { if (divisor === 0) throw new "
             "Error('ArithmeticException'); return divisor; })(",
             ")");
      }
      if (!strcmp(op, "*")) {
        j->buffer[operator_at] = ',';
        j->numeric |= 4;
        wrap(j, start, "$javaMul32(", ")");
      } else if (level >= 12 || !strcmp(op, ">>>")) {
        wrap(j, start, "((", ") | 0)");
      }
      left = "int";
    } else if (!strcmp(op, "+") &&
               (!strcmp(left, "String") || !strcmp(right, "String"))) {
      left = "String";
    } else if (*left && *right &&
               (!strcmp(left, "double") || !strcmp(right, "double"))) {
      left = "double";
    } else if (*left && *right && (!strcmp(left, "float") || !strcmp(right, "float"))) {
      j->numeric |= 1;
      wrap(j, start, "$javaF32(", ")");
      left = "float";
    } else {
      left = "";
    }
  }
  j->depth--;
  return left;
}

static void expression(Java *j, const char *target) {
  Lexer look = j->l;
  int parenthesized = token_take(&look, "(");
  if (parenthesized) {
    unsigned depth = 1;
    while (depth && look.token.kind != TOK_END) {
      if (token_is(&look, "(")) {
        depth++;
      }
      if (token_is(&look, ")")) {
        depth--;
      }
      lex_next(&look);
    }
    parenthesized = !depth && token_is(&look, "->");
  }
  if (target && j->l.token.kind == TOK_NAME && after(j, ":")) {
    Name *method = functional_method(j, target);
    if (!method) {
      error(j, "method reference requires a functional interface");
    }
    if (!lookup(j->locals, j->l.token.text)) {
      reference(j, 1);
    }
    const char *receiver = identifier(j);
    expect(j, ":");
    expect(j, ":");
    const char *member = identifier(j);
    Name *bound = lookup(j->locals, receiver);
    if (bound) {
      write_word(j, "(($receiver");
      annotation(j, bound->type);
      write_word(j, ") => { if ($receiver == null) throw new "
                    "Error('NullPointerException'); return");
    }
    write_word(j, "({");
    write_word(j, method->name);
    write_word(j, ": (");
    if (method->parameter) {
      write_word(j, "$argument");
      annotation(j, method->parameter);
    }
    write_word(j, ") =>");
    if (!strcmp(member, "new")) {
      write_word(j, "new");
      write_word(j, receiver);
    } else {
      write_word(j, bound ? "$receiver" : receiver);
      write_word(j, ".");
      write_word(j, member);
    }
    write_word(j, method->parameter ? "($argument) })" : "() })");
    if (bound) {
      write_word(j, "; })(");
      write_word(j, bound->base ? bound->base : receiver);
      write_word(j, ")");
    }
    return;
  }
  if (target && (parenthesized || (j->l.token.kind == TOK_NAME && after(j, "->")))) {
    Name *method = functional_method(j, target);
    if (!method) {
      error(j, "expected a single-method interface declared in this source");
    }
    Name *scope = j->locals;
    if (parenthesized) {
      expect(j, "(");
    }
    write_word(j, "({");
    write_word(j, method->name);
    write_word(j, ": (");
    Name *argument = method->arguments;
    int count = 0;
    if (!parenthesized || !token_is(&j->l, ")")) {
      do {
        if (!argument) {
          error(j, "lambda parameter count mismatch");
        }
        Lexer look = j->l;
        lex_next(&look);
        const char *parameter;
        if (j->l.token.kind == TOK_NAME &&
            (token_is(&look, ",") || token_is(&look, ")") || token_is(&look, "->"))) {
          parameter = identifier(j);
        } else {
          take(j, "final");
          const char *declared = type(j);
          if (strcmp(declared, argument->type)) {
            error(j, "lambda parameter type mismatch");
          }
          parameter = identifier(j);
        }
        if (lookup(j->locals, parameter) != lookup(scope, parameter)) {
          error(j, "duplicate lambda parameter");
        }
        declare(j, &j->locals, parameter, argument->type, 0);
        if (count++) {
          write_word(j, ",");
        }
        write_word(j, parameter);
        annotation(j, argument->type);
        argument = argument->next;
      } while (parenthesized && take(j, ","));
    }
    if (argument) {
      error(j, "missing lambda parameter");
    }
    if (parenthesized) {
      expect(j, ")");
    }
    expect(j, "->");
    write_word(j, ")");
    if (token_is(&j->l, "{")) {
      annotation(j, method->type);
    }
    write_word(j, "=>");
    if (token_is(&j->l, "{")) {
      const char *result = j->result, *thrown = j->lambda_throws;
      j->result = method->type;
      j->lambda_throws = method->thrown ? method->thrown : "";
      block(j);
      j->lambda_throws = thrown;
      j->result = result;
    } else {
      expression(j, method->type);
    }
    write_word(j, "})");
    j->locals = scope;
    return;
  }
  if (target && strchr(target, '[') && token_is(&j->l, "{")) {
    array_initializer(j, source_text(j->l.source->arena, target, strlen(target) - 2));
    return;
  }
  size_t start = j->length;
  const char *from = operation(j, 2);
  convert(j, start, target, from);
}

static void statement(Java *j);

static int enhanced_for(Java *j) {
  Lexer look = j->l;
  token_take(&look, "final");
  if (look.token.kind != TOK_NAME) {
    return 0;
  }
  lex_next(&look);
  if (look.token.kind != TOK_NAME) {
    return 0;
  }
  lex_next(&look);
  return token_is(&look, ":");
}

static void block_with_parameters(Java *j, Name *parameters);
#include "threads.h"
#include "statements.h"

static void switch_body(Java *j, int as_expression) {
  if (pattern_switch(j, as_expression)) {
    return;
  }
  int has_default = 0;
  Name *scope = j->locals;
  write_word(j, "switch");
  arguments(j);
  expect(j, "{");
  write_word(j, "{");
  while (!take(j, "}")) {
    if (take(j, "case")) {
      write_word(j, "case");
      if (token_is(&j->l, "-") || token_is(&j->l, "+")) {
        write_word(j, j->l.token.text);
        next(j);
      }
      Token label = j->l.token;
      if (label.kind == TOK_NUMBER) {
        number_literal(j, label);
      } else if (label.kind == TOK_STRING) {
        if (j->l.source->text[label.start] == '\'') {
          character(j, label);
        } else {
          append(j, j->l.source->text + label.start, label.end - label.start);
        }
        next(j);
      } else {
        error(j, "expected a literal switch label");
      }
    } else if (take(j, "default")) {
      has_default = 1;
      write_word(j, "default");
    } else if (!as_expression) {
      statement(j);
      continue;
    } else {
      error(j, "expected a switch expression arm");
    }
    int arrow = take(j, "->");
    if (!arrow) {
      expect(j, ":");
    }
    write_word(j, ":");
    if (as_expression && token_is(&j->l, "{")) {
      j->in_switch++;
      block(j);
      j->in_switch--;
    } else if (!as_expression && arrow) {
      statement(j);
      write_word(j, "break;");
    } else if (as_expression) {
      if (!arrow) {
        expect(j, "yield");
      }
      write_word(j, "return");
      expression(j, NULL);
      expect(j, ";");
      write_word(j, ";");
    }
  }
  if (as_expression && !has_default) {
    error(j, "switch expression requires a default arm");
  }
  write_word(j, "}");
  j->locals = scope;
}

static void statement_body(Java *j) {
  if (take(j, "synchronized")) {
    synchronized_body(j, NULL);
    return;
  }
  if (take(j, "assert")) {
    // Java launchers disable assertions by default. Parse and check both
    // operands while keeping their side effects out of ordinary execution.
    write_word(j, "if (false) { if (!(");
    expression(j, NULL);
    write_word(j, ")) throw new Error(");
    if (take(j, ":")) {
      write_word(j, "String(");
      expression(j, NULL);
      write_word(j, ")");
    }
    expect(j, ";");
    write_word(j, "); }");
    return;
  }
  if (take(j, ";")) {
    write_word(j, "{}");
    return;
  }
  if (j->l.token.kind == TOK_NAME && after(j, ":")) {
    write_word(j, identifier(j));
    expect(j, ":");
    write_word(j, ":");
    statement(j);
    return;
  }
  if (token_is(&j->l, "break") || token_is(&j->l, "continue")) {
    write_word(j, identifier(j));
    if (!token_is(&j->l, ";")) {
      write_word(j, identifier(j));
    }
    expect(j, ";");
    write_word(j, ";");
    return;
  }
  if (take(j, "switch")) {
    switch_body(j, 0);
    return;
  }
  if (take(j, "do")) {
    write_word(j, "do");
    statement(j);
    expect(j, "while");
    write_word(j, "while");
    arguments(j);
    expect(j, ";");
    write_word(j, ";");
    return;
  }
  if (take(j, "for")) {
    Name *scope = j->locals;
    expect(j, "(");
    write_word(j, "for (");
    if (enhanced_for(j)) {
      take(j, "final");
      const char *kind = type(j), *key = identifier(j);
      expect(j, ":");
      write_word(j, "let");
      write_word(j, key);
      write_word(j, "of");
      expression(j, NULL);
      expect(j, ")");
      write_word(j, ")");
      declare(j, &j->locals, key, kind, 0);
      statement(j);
      j->locals = scope;
      return;
    }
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
  if (take(j, "return") || (j->in_switch && take(j, "yield"))) {
    write_word(j, "return");
    if (token_is(&j->l, ";") && j->in_constructor) {
      write_word(j, "this");
    }
    if (!token_is(&j->l, ";")) {
      expression(j, j->result);
    }
  } else if (take(j, "throw")) {
    if (j->lambda_throws && token_is(&j->l, "new") && after(j, "Exception") &&
        strcmp(j->lambda_throws, "Exception") &&
        strcmp(j->lambda_throws, "Throwable")) {
      error(j, "unhandled checked exception in lambda");
    }
    write_word(j, "throw");
    expression(j, NULL);
  } else if (take(j, "try")) {
    if (take(j, "(")) {
      size_t at = j->length;
      resource_block(j);
      if (!token_is(&j->l, "catch") && !token_is(&j->l, "finally")) {
        return;
      }
      wrap(j, at, "try ", "");
    } else {
      write_word(j, "try");
      block(j);
    }
    if (!take(j, "catch")) {
      expect(j, "finally");
      write_word(j, "finally");
      block(j);
      return;
    }
    expect(j, "(");
    const char *caught = identifier(j);
    const char *variable = identifier(j);
    write_word(j, format(j, "catch (%s) {", variable));
    if (strcmp(caught, "Exception") && strcmp(caught, "RuntimeException")) {
      if (strcmp(caught, "UnsatisfiedLinkError") &&
          strcmp(caught, "ReflectiveOperationException") &&
          strcmp(caught, "InterruptedException") &&
          strcmp(caught, "IllegalThreadStateException") &&
          strcmp(caught, "IllegalMonitorStateException") &&
          strcmp(caught, "ArithmeticException") &&
          strcmp(caught, "ArrayStoreException") &&
          strcmp(caught, "ClassNotFoundException") &&
          strcmp(caught, "ClassCastException") &&
          strcmp(caught, "NullPointerException") &&
          strcmp(caught, "NegativeArraySizeException")) {
        error(j, "unsupported exception type");
      }
      if (!strcmp(caught, "ReflectiveOperationException")) {
        write_word(j,
                   format(j,
                          "if ((%s as Error).message !== 'IllegalAccessException' && "
                          "(%s as Error).message !== 'NoSuchFieldException') throw %s;",
                          variable, variable, variable));
      } else {
        write_word(j, format(j, "if ((%s as Error).message !== '%s') throw %s;",
                             variable, caught, variable));
      }
    }
    expect(j, ")");
    block(j);
    write_word(j, "}");
    if (take(j, "finally")) {
      write_word(j, "finally");
      block(j);
    }
    return;
  } else {
    modifiers(j);
    if (token_is(&j->l, "class") || token_is(&j->l, "interface")) {
      class_declaration(j, NULL, 1, NULL, 0);
      return;
    }
    qualify(j);
    Lexer look = j->l;
    lex_next(&look);
    if (token_take(&look, "<")) {
      while (look.token.kind == TOK_NAME || token_is(&look, "?")) {
        lex_next(&look);
        if (token_take(&look, "extends") || token_take(&look, "super")) {
          lex_next(&look);
        }
        if (!token_take(&look, ",")) {
          break;
        }
      }
      if (!token_take(&look, ">")) {
        look.token.kind = TOK_END;
      }
    }
    int local = j->l.token.kind == TOK_NAME && !token_is(&j->l, "new") &&
                (look.token.kind == TOK_NAME ||
                 (token_take(&look, "[") && token_is(&look, "]")));
    if (local) {
      const char *kind = type(j);
      int inferred = !strcmp(kind, "var");
      write_word(j, "let");
      for (;;) {
        const char *name = identifier(j);
        declare(j, &j->locals, name, kind, 0);
        if (lookup(j->declared_types, name)) {
          j->locals->base = format(j, "$local%u", ++j->serial);
        }
        write_word(j, j->locals->base ? j->locals->base : name);
        if (!inferred) {
          annotation(j, kind);
          if (token_is(&j->l, "=") && after(j, "null") && !integral(kind) &&
              strcmp(kind, "boolean") && strcmp(kind, "float") &&
              strcmp(kind, "double")) {
            write_word(j, "| null");
          }
        }
        if (take(j, "=")) {
          write_word(j, "=");
          expression(j, kind);
        } else if (inferred) {
          error(j, "var requires an initializer");
        }
        if (inferred || !take(j, ",")) {
          break;
        }
        write_word(j, ",");
      }
    } else if (j->l.token.kind == TOK_NAME && (after(j, "=") || after(j, "/="))) {
      const char *name = identifier(j);
      Name *n = lookup(j->locals, name);
      if (!n && (n = lookup(j->members, name))) {
        write_word(j, n->is_static ? static_owner(j) : "this");
        write_word(j, ".");
      }
      write_word(j, n && n->base ? n->base : name);
      if (take(j, "/=")) {
        if (n && integral(n->type)) {
          write_word(j, "= ((");
          if (n == lookup(j->members, name)) {
            write_word(j, n->is_static ? static_owner(j) : "this");
            write_word(j, ".");
          }
          write_word(j, name);
          write_word(j, "/ (");
          expression(j, NULL);
          write_word(j, ")) | 0)");
        } else {
          write_word(j, "/=");
          expression(j, NULL);
        }
      } else {
        expect(j, "=");
        write_word(j, "=");
        expression(j, n ? n->type : NULL);
      }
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

static void block_statement(Java *j) {
  size_t start = j->length;
  Name *patterns = j->patterns;
  statement(j);
  while (j->patterns != patterns) {
    Name *pattern = j->patterns;
    wrap(j, start,
         format(j, "let %s = null as unknown as %s; ", pattern->name,
                mapped_type(j, pattern->type)),
         "");
    j->patterns = pattern->next;
  }
}

static void block_with_parameters(Java *j, Name *parameters) {
  if (++j->depth > 160) {
    error(j, "block nesting too deep");
  }
  Name *scope = j->locals;
  Name *types = j->declared_types;
  expect(j, "{");
  write_word(j, "{");
  for (Name *p = parameters; p; p = p->next) {
    if (!strcmp(p->type, "float")) {
      write_word(j, p->name);
      j->numeric |= 1;
      write_word(j, "= $javaF32(");
      write_word(j, p->name);
      write_word(j, ");");
    }
  }
  while (!take(j, "}")) {
    int abrupt = token_is(&j->l, "return") || token_is(&j->l, "throw") ||
                 token_is(&j->l, "continue") || token_is(&j->l, "break");
    block_statement(j);
    if (abrupt && !token_is(&j->l, "}")) {
      error(j, "unreachable statement");
    }
  }
  write_word(j, "}");
  j->locals = scope;
  j->declared_types = types;
  j->depth--;
}

static void block(Java *j) {
  block_with_parameters(j, NULL);
}

/* Keep each functional parameter in declaration order for lambda inference. */
static Name *functional_parameters(Java scan) {
  scan.normalized = NULL;
  scan.buffer = NULL;
  scan.capacity = scan.length = 0;
  Name *head = NULL, **tail = &head;
  if (!take(&scan, "(") || token_is(&scan.l, ")")) {
    return NULL;
  }
  do {
    take(&scan, "final");
    const char *kind = type(&scan);
    if (take(&scan, "...")) {
      kind = format(&scan, "%s[]", kind);
    }
    const char *key = identifier(&scan);
    Name *arg = source_alloc(scan.l.source->arena, sizeof *arg);
    arg->name = key;
    arg->type = kind;
    *tail = arg;
    tail = &arg->next;
  } while (take(&scan, ","));
  expect(&scan, ")");
  return head;
}

static const char *single_parameter(Java scan) {
  scan.normalized = NULL;
  scan.buffer = NULL;
  scan.capacity = scan.length = 0;
  if (!take(&scan, "(") || token_is(&scan.l, ")")) {
    return NULL;
  }
  take(&scan, "final");
  const char *parameter = type(&scan);
  if (token_is(&scan.l, "...")) {
    return NULL;
  }
  identifier(&scan);
  if (scan.descriptor && !scan.descriptor->is_interface) {
    Name *generic = lookup(scan.type_parameters, parameter);
    if (generic) {
      parameter = generic->type ? generic->type : "Object";
    }
  }
  return token_is(&scan.l, ")") && !strpbrk(parameter, "[<") ? parameter : NULL;
}

static const char *overload_name(Java *j, Name *method) {
  size_t size = strlen(method->name) + strlen(method->parameter) + 4;
  char *name = source_alloc(j->l.source->arena, size);
  snprintf(name, size, "%s$$%s", method->name, method->parameter);
  return name;
}

/* Java member lookup is independent of declaration order. Collect names
 * before parsing initializers and method bodies, respecting nested blocks. */
static void skip_body(Java *j) {
  expect(j, "{");
  int depth = 1;
  while (depth) {
    if (j->l.token.kind == TOK_END) {
      error(j, "unterminated block");
    }
    if (token_is(&j->l, "{")) {
      depth++;
    }
    if (token_is(&j->l, "}")) {
      depth--;
    }
    next(j);
  }
}

#include "records.h"

/* Distinct arities can share one allocation function without inspecting
 * erased runtime argument types. Initializers run once before the chosen body. */
static int constructor_arity(Java scan) {
  scan.normalized = NULL;
  scan.buffer = NULL;
  scan.length = scan.capacity = 0;
  expect(&scan, "(");
  int count = 0;
  while (!token_is(&scan.l, ")")) {
    take(&scan, "final");
    type(&scan);
    if (take(&scan, "...")) {
      return -1;
    }
    identifier(&scan);
    count++;
    if (!take(&scan, ",")) {
      break;
    }
  }
  return count;
}

static void dispatch_constructors(Java *j) {
  if (j->descriptor->base || j->descriptor->outer || j->descriptor->is_record) {
    error(j, "overloaded constructors require an ordinary base class");
  }
  write_word(j, "constructor(...$args: any[]) {");
  for (Name *a = j->descriptor->arities; a; a = a->next) {
    if (lookup(a->next, a->name) || *a->name == '-') {
      error(j, "constructors require distinct fixed arities");
    }
    write_word(j,
               format(j, "if ($args.length === %s) { this.$init%s(", a->name, a->name));
    for (int i = 0; i < atoi(a->name); i++) {
      write_word(j, format(j, "%s$args[%d]", i ? "," : "", i));
    }
    write_word(j, "); return this; }");
  }
  write_word(j, "throw new Error('NoSuchMethodError'); }");
}

static void class_names(Java *j) {
  Java scan = *j;
  scan.normalized = NULL;
  scan.buffer = NULL;
  scan.capacity = scan.length = 0;
  Deferred **tail = &j->descriptor->deferred;
  while (!token_is(&scan.l, "}")) {
    if (take(&scan, ";")) {
      continue;
    }
    Lexer start = scan.l;
    int is_static = modifiers(&scan);
    if (token_is(&scan.l, "class") || token_is(&scan.l, "interface")) {
      is_static |= token_is(&scan.l, "interface") || j->descriptor->is_interface;
      next(&scan);
      const char *key = identifier(&scan);
      const char *binary_name = format(j, "%s$%s", j->owner, key);
      declare(j, &j->descriptor->nested, key, binary_name, is_static);
      declare(j, &j->declared_types, binary_name, NULL, is_static);
      Name *nested = j->declared_types;
      nested->simple = key;
      if (!is_static) {
        nested->outer = j->descriptor;
      }
      while (!token_is(&scan.l, "{")) {
        if (scan.l.token.kind == TOK_END) {
          error(&scan, "missing nested class body");
        }
        next(&scan);
      }
      skip_body(&scan);
      *tail = source_alloc(j->l.source->arena, sizeof **tail);
      **tail = (Deferred){.start = start, .end = scan.l, .nested = nested};
      tail = &(*tail)->next;
      continue;
    }
    if (token_is(&scan.l, "{")) {
      if (is_static) {
        j->descriptor->lazy = 1;
      }
      skip_body(&scan);
      continue;
    }
    scan.type_parameters = j->type_parameters;
    parameterized(&scan, "", 1);
    if (j->descriptor->is_record && token_is(&scan.l, j->owner) && after(&scan, "{")) {
      next(&scan);
      skip_body(&scan);
      j->descriptor->constructors++;
      continue;
    }
    int constructor = token_is(&scan.l, j->descriptor->simple) && after(&scan, "(");
    if (constructor) {
      j->descriptor->constructors++;
    }
    const char *kind = constructor ? "void" : type(&scan);
    const char *name = identifier(&scan);
    if (constructor) {
      declare(j, &j->descriptor->arities, format(j, "%d", constructor_arity(scan)),
              NULL, 0);
    }
    if (j->descriptor->is_interface && !token_is(&scan.l, "(")) {
      is_static = 1;
    }
    if (!constructor) {
      Name *previous = lookup(j->members, name);
      declare(j, &j->members, name, kind, is_static);
      Name *method = j->members;
      method->is_method = token_is(&scan.l, "(");
      method->parameter = single_parameter(scan);
      if (j->descriptor->is_interface && method->is_method) {
        method->arguments = functional_parameters(scan);
      }
      method->is_final = scan.is_final;
      if (previous) {
        for (Name *p = previous; p; p = lookup(p->next, name)) {
          if (!p->parameter || !method->parameter ||
              !strcmp(p->parameter, method->parameter) ||
              p->is_static != method->is_static) {
            error(&scan, "overloads require distinct single parameter types");
          }
          p->overload = overload_name(j, p);
        }
        method->overload = overload_name(j, method);
      }
    }
    int braces = 0;
    while (scan.l.token.kind != TOK_END) {
      if (!braces && !constructor && token_is(&scan.l, "throws")) {
        Lexer look = scan.l;
        lex_next(&look);
        j->members->thrown = look.token.text;
      }
      if (take(&scan, "{")) {
        braces++;
      } else if (take(&scan, "}")) {
        if (!braces) {
          error(&scan, "expected ';' or method body");
        }
        if (!--braces && !token_is(&scan.l, ";")) {
          break;
        }
      } else if (!braces && take(&scan, ";")) {
        break;
      } else {
        next(&scan);
      }
    }
    if (j->descriptor->is_interface && is_static) {
      *tail = source_alloc(j->l.source->arena, sizeof **tail);
      **tail = (Deferred){.start = start, .end = scan.l};
      tail = &(*tail)->next;
    }
  }
}

static void member(Java *j, int interface) {
  if (take(j, ";")) {
    return;
  }
  int is_static = modifiers(j) || (j->descriptor->is_interface && !interface);
  if (is_static) {
    write_word(j, "static");
  }
  if (token_is(&j->l, "{")) {
    if (!is_static) {
      write_word(j, format(j, "'[[initializer:%u]]' = (() =>", ++j->serial));
    } else {
      write_word(j, format(j, "$step%d()", j->descriptor->steps++));
    }
    block(j);
    if (!is_static) {
      write_word(j, ")();");
    }
    return;
  }
  if (j->descriptor->is_record && token_is(&j->l, j->owner) && after(j, "{")) {
    next(j);
    canonical_constructor(j, 1);
    return;
  }
  int abstract = j->abstract && !interface;
  int native = j->is_native;
  int synchronized = j->synchronized;
  if (abstract) {
    write_word(j, "abstract");
  }
  Name *scope = j->type_parameters;
  const char *generics = parameterized(j, "", 1);
  int constructor = token_is(&j->l, j->descriptor->simple) && after(j, "(");
  const char *kind = constructor ? "void" : type(j);
  const char *name = identifier(j);
  Name *method = constructor ? NULL : lookup(j->members, name);
  if (method && method->overload) {
    name = resolve_method(j, method, single_parameter(*j))->overload;
  }
  if (constructor && j->descriptor->constructors > 1) {
    write_word(j, format(j, "$init%d", constructor_arity(*j)));
  } else {
    write_word(j, constructor ? "constructor" : name);
  }
  if (*generics && !constructor) {
    write_word(j, generics);
  }
  if (!take(j, "(")) {
    annotation(j, kind);

    write_word(j, "=");
    if (take(j, "=")) {
      int delay = is_static && j->descriptor->lazy && !method->is_final;
      if (delay) {
        write_word(j, format(j, "%s as any; static $step%d() { %s.%s =", initial(kind),
                             j->descriptor->steps++, j->owner, name));
      }
      expression(j, kind);
      if (delay) {
        write_word(j, "; }");
      }
    } else {
      write_word(j, initial(kind));
      if (!strcmp(initial(kind), "null")) {
        write_word(j, "as unknown as");
        size_t end = strcspn(kind, "[");
        write_word(j, mapped_type(j, source_text(j->l.source->arena, kind, end)));
        write_word(j, kind + end);
      }
    }
    expect(j, ";");
    write_word(j, ";");
    return;
  }
  int enclosing_main = j->in_main;
  j->in_main = is_static && !strcmp(name, "main");
  j->result = kind;
  j->locals = j->descriptor->captures;
  write_word(j, "(");
  if (constructor && j->descriptor->outer) {
    write_word(j, format(j, "$enclosing: %s", j->descriptor->outer->name));
    if (!token_is(&j->l, ")")) {
      write_word(j, ",");
    }
  }
  if (!token_is(&j->l, ")")) {
    for (;;) {
      take(j, "final");
      const char *parameter = type(j);
      if (take(j, "...")) {
        write_word(j, "...");
        parameter = format(j, "%s[]", parameter);
      }
      const char *key = identifier(j);
      if (constructor && *generics) {
        for (Name *v = j->type_parameters; v != scope; v = v->next) {
          if (!strcmp(v->name, parameter)) {
            parameter = v->type ? v->type : "Object";
          }
        }
      }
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
  if (take(j, "throws")) {
    do {
      reference(j, 0);
      identifier(j);
    } while (take(j, ","));
  }
  if (native) {
    expect(j, ";");
    write_word(j, "{ throw new Error('UnsatisfiedLinkError'); }");
  } else if (synchronized) {
    synchronized_body(j, is_static ? j->owner : "this");
  } else if (interface || abstract) {
    expect(j, ";");
    write_word(j, ";");
  } else {
    j->in_constructor = constructor;
    if (constructor && j->descriptor->outer) {
      write_word(j, "{ this.$outer = $enclosing;");
    }
    if (j->descriptor->lazy && (is_static || constructor)) {
      write_word(j, format(j, "{ %s.$initialize();", j->owner));
    }
    block_with_parameters(j, constructor ? NULL : j->locals);
    if (j->descriptor->lazy && (is_static || constructor)) {
      write_word(j, "}");
    }
    if (constructor && j->descriptor->outer) {
      write_word(j, "}");
    }
    j->in_constructor = 0;
  }
  if (is_static && !strcmp(name, "main")) {
    if (j->entry || strcmp(kind, "void") || !j->locals || j->locals->next ||
        strcmp(j->locals->type, "String[]")) {
      error(j, "expected one static void main(String[] args)");
    }
    j->entry = j->owner;
  }
  j->in_main = enclosing_main;
  j->locals = NULL;
  j->type_parameters = scope;
}

/* Unicode escapes precede tokenization, even inside comments. Only an
 * eligible backslash starts an escape. Map translated bytes back to their
 * spelling when the shared checker reports a source location. */
static void unicode_input(Java *j) {
  Source *original = j->original;
  const char *text = original->text;
  if (!strstr(text, "\\u")) {
    return;
  }
  size_t size = original->length;
  char *bytes = source_alloc(original->arena, size + 1);
  size_t *offsets = source_alloc(original->arena, (size + 1) * sizeof *offsets);
  size_t n = 0, slashes = 0;
  int escaped = 0;
  for (size_t i = 0; i < size;) {
    size_t at = i;
    unsigned c = (unsigned char)text[i++];
    if (c == '\\' && i < size && text[i] == 'u' && (escaped || !(slashes % 2))) {
      while (i < size && text[i] == 'u') {
        i++;
      }
      c = 0;
      for (int k = 0; k < 4; k++) {
        if (i == size || !text[i] || !strchr("0123456789abcdefABCDEF", text[i])) {
          source_error(original, at, "Java: invalid Unicode escape");
        }
        unsigned d = (unsigned char)text[i++];
        c = 16 * c + (d <= '9' ? d - '0' : (d | 32) - 'a' + 10);
      }
      if (c >= 2048) {
        offsets[n] = at;
        bytes[n++] = (char)(224 | (c >> 12));
        offsets[n] = at;
        bytes[n++] = (char)(128 | ((c >> 6) & 63));
      } else if (c >= 128) {
        offsets[n] = at;
        bytes[n++] = (char)(192 | (c >> 6));
      }
      escaped = 1;
    } else {
      escaped = 0;
    }
    slashes = c == '\\' ? slashes + 1 : 0;
    offsets[n] = at;
    bytes[n++] = (char)(escaped && c >= 128 ? 128 | (c & 63) : c);
  }
  offsets[n] = size;
  bytes[n] = 0;
  Source *input = source_alloc(original->arena, sizeof *input);
  *input = (Source){original->path, bytes, n, original->arena};
  j->l.source = input;
  j->offsets = offsets;
}

/* Member types are emitted with Java binary names outside the enclosing
 * declaration. Parse them after their owner's full member list is known.
 * Local and anonymous classes stay inside the block that captures their locals. */
static void class_declaration(Java *j, Name *nested, int local, const char *anonymous,
                              int arity) {
  if (++j->depth > 160) {
    error(j, "class nesting too deep");
  }
  Java scope = *j;
  int interface = !anonymous && take(j, "interface");
  int record = !anonymous && !interface && take(j, "record");
  int enumeration = !anonymous && !interface && !record && take(j, "enum");
  if (!anonymous && !interface && !record && !enumeration) {
    expect(j, "class");
  }
  if (!local) {
    write_word(j, "export");
  }
  write_word(j, interface                   ? "interface"
                : !anonymous && j->abstract ? "abstract class"
                                            : "class");
  const char *simple =
      anonymous ? format(j, "$anonymous%u", ++j->serial) : identifier(j);
  j->owner = nested ? nested->name : simple;
  if (!nested) {
    declare(j, &j->declared_types, j->owner, NULL, 0);
  }
  j->descriptor = nested ? nested : j->declared_types;
  j->descriptor->simple = simple;
  if (!anonymous) {
    j->descriptor->annotations = j->annotations;
    check_class_annotations(j, j->descriptor);
  }
  if (local) {
    j->descriptor->captures = scope.locals;
  }
  j->locals = NULL;
  j->descriptor->is_interface = interface;
  j->descriptor->is_final = j->is_final || record || enumeration;
  j->descriptor->is_record = record;
  j->members = NULL;
  j->type_parameters = NULL;
  if (!anonymous) {
    write_word(j, parameterized(j, j->owner, 1));
  } else {
    Name *base = lookup(j->declared_types, anonymous);
    if (!base || !base->is_interface) {
      write_word(j, "extends");
      write_word(j, anonymous);
      j->descriptor->base = anonymous;
    } else if (arity) {
      error(j, "anonymous interface implementation has no superclass arguments");
    }
  }
  j->descriptor->parameters = j->type_parameters;
  if (record) {
    record_header(j);
  }
  if (!anonymous && take(j, "extends")) {
    write_word(j, "extends");
    do {
      reference(j, !interface);
      const char *base = type(j);
      Name *parent = lookup(j->declared_types, base);
      if (parent && parent->is_final) {
        error(j, "cannot extend final class");
      }
      if (parent && parent->permitted && !lookup(parent->permitted, j->owner)) {
        error(j, "subtype not permitted");
      }
      j->descriptor->base = base;
      write_word(j, base);
      if (!interface || !take(j, ",")) {
        break;
      }
      write_word(j, ",");
    } while (1);
  }
  Name *interfaces = NULL;
  if (anonymous && !j->descriptor->base) {
    declare(j, &interfaces, anonymous, NULL, 0);
  }
  if (!anonymous && take(j, "implements")) {
    write_word(j, "implements");
    do {
      const char *implemented = type(j);
      if (!strcmp(implemented, "AutoCloseable") &&
          !lookup(j->declared_types, implemented)) {
        j->auto_closeable = 1;
      }
      Name *parent = lookup(j->declared_types, implemented);
      if (parent && parent->permitted && !lookup(parent->permitted, j->owner)) {
        error(j, "implementor not permitted");
      }
      if (!strcmp(implemented, "CharSequence") && !parent) {
        j->char_sequences = 1;
        write_word(j, "$JavaSequence");
      } else {
        write_word(j, implemented);
      }
      declare(j, &interfaces,
              source_text(j->original->arena, implemented, strcspn(implemented, "<")),
              NULL, 0);
      if (token_is(&j->l, ",")) {
        write_word(j, ",");
      }
    } while (take(j, ","));
  }
  if (!anonymous && take(j, "permits")) {
    do {
      reference(j, 0);
      declare(j, &j->descriptor->permitted, identifier(j), NULL, 0);
    } while (take(j, ","));
  }
  if (!anonymous) {
    expect(j, "{");
  }
  write_word(j, "{");
  if (anonymous && j->descriptor->base) {
    write_word(j, "constructor(");
    for (int i = 0; i < arity; i++) {
      write_word(j, format(j, "%s$a%d: any", i ? "," : "", i));
    }
    write_word(j, ") { super(");
    for (int i = 0; i < arity; i++) {
      write_word(j, format(j, "%s$a%d", i ? "," : "", i));
    }
    write_word(j, "); }");
  }
  if (enumeration) {
    enum_constants(j);
  }
  class_names(j);
  if (j->descriptor->constructors > 1) {
    dispatch_constructors(j);
  }
  if (record) {
    record_members(j);
  }
  j->descriptor->members = j->members;
  if (j->descriptor->lazy) {
    write_word(
        j,
        format(j, "'[[initialize:%s]]' = (() => { %s.$initialize(); return true; })();",
               j->owner, j->owner));
  }
  if (!interface) {
    for (Name *n = interfaces; n; n = n->next) {
      write_word(j, class_marker(j, n->name, 0));
      write_word(j, "= true;");
    }
    if (j->class_objects) {
      /* Reflection metadata is internal. Its recursive descriptor shape is not
       * part of the instance contract a separately compiled client consumes. */
      write_word(j, format(j, "$javaClass?: unknown = %s;", class_object(j, j->owner)));
    }
    write_word(j, class_marker(j, j->owner, 1));
    write_word(j, "= true;");
  }
  if (interface) {
    for (Name *m = j->members; m; m = m->next) {
      if (m->is_static) {
        continue;
      }
      if (j->descriptor->functional) {
        j->descriptor->functional = NULL;
        break;
      }
      j->descriptor->functional = m;
    }
  }
  if (j->descriptor->outer) {
    write_word(j, format(j, "$outer: %s;", j->descriptor->outer->name));
    if (!j->descriptor->constructors) {
      write_word(j, format(j, "constructor(o: %s) { this.$outer = o; }",
                           j->descriptor->outer->name));
    }
  }
  Deferred *part = j->descriptor->deferred;
  while (!take(j, "}")) {
    if (part && part->start.token.start == j->l.token.start) {
      j->l = part->end;
      j->consumed = j->l.token.start;
      part = part->next;
    } else {
      member(j, interface);
    }
  }
  if (j->descriptor->lazy) {
    write_word(j, format(j,
                         "static $state = 0; static $initialize(): void { if "
                         "(%s.$state === 3) throw new Error('NoClassDefFoundError'); "
                         "if (%s.$state === 0) { %s.$state = 1; try {",
                         j->owner, j->owner, j->owner));
    for (int i = 0; i < j->descriptor->steps; i++) {
      write_word(j, format(j, "%s.$step%d();", j->owner, i));
    }
    write_word(j, format(j, "%s.$state = 2; } catch(e) { %s.$state = 3; throw e; } } }",
                         j->owner, j->owner));
  }
  write_word(j, "}");
  Lexer end = j->l;
  int companion = 0;
  for (part = j->descriptor->deferred; part; part = part->next) {
    if (part->nested) {
      continue;
    }
    if (!companion++) {
      write_word(j, format(j, "class $static$%s {", j->owner));
    }
    j->l = part->start;
    j->consumed = j->l.token.start;
    member(j, 0);
  }
  if (companion) {
    write_word(j, format(j, "} %sconst %s = $static$%s;", local ? "" : "export ",
                         j->owner, j->owner));
  }
  for (part = j->descriptor->deferred; part; part = part->next) {
    if (!part->nested) {
      continue;
    }
    j->l = part->start;
    j->consumed = j->l.token.start;
    modifiers(j);
    class_declaration(j, part->nested, local, NULL, 0);
  }
  j->l = end;
  j->consumed = end.token.start;
  j->owner = scope.owner;
  j->descriptor = scope.descriptor;
  j->members = scope.members;
  j->locals = scope.locals;
  j->type_parameters = scope.type_parameters;
  j->result = scope.result;
  j->in_constructor = scope.in_constructor;
  if (anonymous) {
    j->declared_types = scope.declared_types;
  }
  j->depth--;
}

Node *java_parse(Frontend *frontend, Source *source) {
  Source *normalized = source_alloc(source->arena, sizeof *normalized);
  Java j = {.l = {.source = source, .java_literals = 1},
            .frontend = frontend,
            .original = source,
            .normalized = normalized};
  unicode_input(&j);
  next(&j);
  inspect_selectors(&j);
  write_word(&j, "import { print as $println } from \"ziran\";");
  if (take(&j, "package")) {
    path(&j, 0);
  }
  module_graph(&j);
  while (take(&j, "import")) {
    path(&j, 1);
  }
  if (j.l.token.kind == TOK_END) {
    error(&j, "expected class or interface");
  }
  while (j.l.token.kind != TOK_END) {
    modifiers(&j);
    if (take(&j, ";")) {
      continue;
    }
    if (take(&j, "@")) {
      annotation_interface(&j);
      if (j.class_objects) {
        class_object(&j, j.declared_types->name);
      }
      continue;
    }
    class_declaration(&j, NULL, 0, NULL, 0);
  }
  if (j.entry) {
    write_word(&j, "export function main() {");
    write_word(&j, j.entry);
    write_word(&j, j.threads ? ".main([]); $finishThreads(); }" : ".main([]); }");
  }
  package_imports(&j);
  if (j.numeric) {
    const char *root = frontend->compiler_root;
    if (!root || !*root) {
      error(&j, "numeric conversions require the compiler root");
    }
    const char *names[] = {"java_f32 as $javaF32", "java_i32 as $javaI32",
                           "java_mul32 as $javaMul32"};
    for (unsigned i = 0; i < 3; i++) {
      if (j.numeric & (1u << i)) {
        wrap(&j, 0,
             format(&j, "import { %s } from \"%s/src/compiler/java/numeric.c\"; ",
                    names[i], root),
             "");
      }
    }
  }
  emit_class_objects(&j);
  if (j.finalization) {
    finalization_roots(&j);
  }
  if (j.weak_refs) {
    wrap(&j, 0, weak_references, "");
  }
  if (j.services) {
    wrap(&j, 0, service_support, "");
  }
  if (j.exception_types) {
    wrap(&j, 0, "type Exception = Error; type RuntimeException = Error; ", "");
  }
  if (j.redirect) {
    wrap(&j, 0, output_support, "");
  }
  if (j.threads) {
    wrap(&j, 0, thread_support, "");
  } else if (j.monitors) {
    wrap(&j, 0, monitors, "");
  }
  if (j.char_sequences) {
    wrap(&j, 0,
         "export interface $JavaSequence { length(): number; charAt(index: number): "
         "number; "
         "subSequence(start: number, end: number): $JavaCharSequence; toString(): "
         "string; } "
         "export type $JavaCharSequence = string | $JavaSequence; ",
         "");
  }
  if (j.auto_closeable) {
    wrap(&j, 0, "interface AutoCloseable { close(): void; } ", "");
  }
  *normalized = (Source){source->path, j.buffer, j.length, source->arena};
  Node *root = source_parse(normalized, 0);
  java_assignments(root);
  return root;
}
