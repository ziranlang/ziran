#include "../packages.h"
#include "lua.h"
#include "../../zx/lua_ops.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include "platform/windows/host.h"
#endif

enum { LUA_COMPARE_BASE = 10, LUA_UNARY_PRIORITY = 8 };

typedef struct BlockScope BlockScope;

struct BlockScope {
  BlockScope *parent;
  LuaFunction *function;
  LuaVar *vars;
};

typedef struct {
  LuaLexer lex;
  Frontend *frontend;
  SourceModule *module;
  Arena *arena;
  LuaFunction *function;
  BlockScope *scope;
  LuaModule *result;
} Parser;

static LuaNode *expression(Parser *);
static LuaNode *block(Parser *);
static LuaFunction *function_body(Parser *, size_t start, int method, const char *name);

static void *alloc(Parser *p, size_t size) {
  return source_alloc(p->arena, size);
}

static LuaNode *node(Parser *p, int kind, size_t start) {
  LuaNode *n = alloc(p, sizeof *n);
  n->kind = kind;
  n->start = start;
  return n;
}

static int check(Parser *p, int kind) {
  return p->lex.token.kind == kind;
}

static void next(Parser *p) {
  lua_lex_next(&p->lex);
}

static int accept(Parser *p, int kind) {
  if (check(p, kind)) {
    next(p);
    return 1;
  }
  return 0;
}

static _Noreturn void error_expected(Parser *p, int kind) {
  if (check(p, LUA_TOKEN_NAME)) {
    source_error(p->lex.source, p->lex.token.start, "%s expected near '%s'",
                 lua_token_name(kind), p->lex.token.text);
  }
  source_error(p->lex.source, p->lex.token.start, "%s expected near %s",
               lua_token_name(kind), lua_token_name(p->lex.token.kind));
}

static void expect(Parser *p, int kind) {
  if (!accept(p, kind)) {
    error_expected(p, kind);
  }
}

static size_t line_of(Parser *p, size_t offset) {
  size_t line = 1;
  for (size_t i = 0; i < offset && i < p->lex.source->length; i++) {
    line += p->lex.source->text[i] == '\n';
  }
  return line;
}

static void expect_match(Parser *p, int kind, int opener, size_t start) {
  if (!accept(p, kind)) {
    source_error(p->lex.source, p->lex.token.start,
                 "%s expected (to close %s at line %zu) near %s", lua_token_name(kind),
                 lua_token_name(opener), line_of(p, start),
                 lua_token_name(p->lex.token.kind));
  }
}

static const char *name(Parser *p) {
  if (!check(p, LUA_TOKEN_NAME)) {
    error_expected(p, LUA_TOKEN_NAME);
  }
  const char *text = p->lex.token.text;
  next(p);
  return text;
}

/* Scopes */

static void open_scope(Parser *p, BlockScope *scope) {
  *scope = (BlockScope){.parent = p->scope, .function = p->function};
  p->scope = scope;
}

static void close_scope(Parser *p) {
  p->scope = p->scope->parent;
}

static LuaVar *new_var(Parser *p, const char *text) {
  LuaVar *var = alloc(p, sizeof *var);
  var->name = text;
  var->function = p->function;
  return var;
}

static void activate(Parser *p, LuaVar *var) {
  var->scope_next = p->scope->vars;
  p->scope->vars = var;
}

static int upvalue_index(Parser *p, LuaFunction *function, LuaVar *var) {
  int index = 0;
  LuaUpvalue **tail = &function->upvalues;
  for (LuaUpvalue *u = function->upvalues; u; u = u->next, index++) {
    if (u->var == var) {
      return index;
    }
    tail = &u->next;
  }
  LuaUpvalue *u = alloc(p, sizeof *u);
  u->var = var;
  if (function->parent == var->function) {
    u->from_parent_local = 1;
  } else {
    u->parent_index = upvalue_index(p, function->parent, var);
  }
  *tail = u;
  function->nupvalues++;
  return index;
}

static LuaNode *resolve(Parser *p, const char *text, size_t start) {
  for (BlockScope *scope = p->scope; scope; scope = scope->parent) {
    for (LuaVar *var = scope->vars; var; var = var->scope_next) {
      if (strcmp(var->name, text)) {
        continue;
      }
      if (var->function == p->function) {
        LuaNode *n = node(p, LUA_LOCAL, start);
        n->var = var;
        return n;
      }
      var->captured = 1;
      LuaNode *n = node(p, LUA_UPVALUE, start);
      n->var = var;
      n->upvalue = upvalue_index(p, p->function, var);
      return n;
    }
  }
  LuaNode *n = node(p, LUA_GLOBAL, start);
  n->text = text;
  n->length = strlen(text);
  p->function->uses_globals = 1;
  LuaModule *m = p->result;
  for (size_t i = 0; i < m->global_count; i++) {
    if (!strcmp(m->globals[i], text)) {
      return n;
    }
  }
  if (m->global_count == m->global_capacity) {
    m->global_capacity = m->global_capacity ? m->global_capacity * 2 : 16;
    m->globals = realloc(m->globals, m->global_capacity * sizeof *m->globals);
    if (!m->globals) {
      zx_error("out of memory");
    }
  }
  m->globals[m->global_count++] = text;
  return n;
}

/* Modules */

static char *existing_file(Parser *p, const char *candidate) {
#ifdef _WIN32
  char *resolved = zx_windows_canonical_path(candidate);
#else
  char *resolved = realpath(candidate, NULL);
#endif
  struct stat status;
  if (!resolved || stat(resolved, &status) || !S_ISREG(status.st_mode)) {
    free(resolved);
    return NULL;
  }
  char *path = source_text(p->arena, resolved, strlen(resolved));
  free(resolved);
  return path;
}

static int has_extension(const char *text) {
  const char *slash = strrchr(text, '/');
  const char *dot = strrchr(text, '.');
  return dot && (!slash || dot > slash) && strlen(dot) <= 5 && dot[1] != '.' &&
         (!strcmp(dot, ".lua") || !strcmp(dot, ".ts") || !strcmp(dot, ".tsx") ||
          !strcmp(dot, ".zx") || !strcmp(dot, ".c") || !strcmp(dot, ".css"));
}

static char *search(Parser *p, const char *base) {
  static const char *const suffixes[] = {".lua",      "/init.lua", ".ts", ".tsx",
                                         "/index.ts", ".zx",       ".c",  NULL};
  size_t length = strlen(base);
  char *candidate = alloc(p, length + 16);
  if (has_extension(base)) {
    return existing_file(p, base);
  }
  for (int i = 0; suffixes[i]; i++) {
    memcpy(candidate, base, length);
    strcpy(candidate + length, suffixes[i]);
    char *found = existing_file(p, candidate);
    if (found) {
      return found;
    }
  }
  return NULL;
}

static SourceModule *require_module(Parser *p, const char *text, size_t start) {
  char *found = NULL;
  if (!strncmp(text, "ziran/", 6) || !strncmp(text, "waozi/", 6) ||
      !strncmp(text, "waozi-apps/", 11) || !strncmp(text, "kryon/", 6)) {
    found = package_resolve(p->frontend, text, PACKAGE_SOURCE);
  } else if (text[0] == '.' && (text[1] == '/' || (text[1] == '.' && text[2] == '/'))) {
    const char *slash = strrchr(p->module->path, '/');
    size_t dir = (size_t)(slash - p->module->path) + 1;
    char *base = alloc(p, dir + strlen(text) + 1);
    memcpy(base, p->module->path, dir);
    strcpy(base + dir, text);
    found = search(p, base);
  } else {
    char *relative = source_text(p->arena, text, strlen(text));
    if (!has_extension(relative)) {
      for (char *c = relative; *c; c++) {
        if (*c == '.') {
          *c = '/';
        }
      }
    }
    const char *roots[] = {p->frontend->entry_dir, NULL, NULL};
    char *modules = NULL;
    const char *sdk_root = getenv("ZIRAN_ROOT");
    if (sdk_root && *sdk_root && !package_find_root(p->arena, p->frontend->entry_dir)) {
      modules = alloc(p, strlen(sdk_root) + strlen(relative) * 2 + 16);
      sprintf(modules, "%s/modules/%s", sdk_root, relative);
      roots[1] = modules;
    }
    for (int i = 0; !found && i < 2 && roots[i]; i++) {
      char *base = alloc(p, strlen(roots[i]) + strlen(relative) * 2 + 4);
      if (i == 0) {
        sprintf(base, "%s/%s", roots[i], relative);
        found = search(p, base);
      } else {
        /* modules/crypto/sha256.ts for "crypto.sha256", or the module's own
           entry such as modules/love/love.ts for "love". */
        found = search(p, roots[i]);
        if (!found) {
          const char *leaf = strrchr(relative, '/');
          sprintf(base, "%s/%s", roots[i], leaf ? leaf + 1 : relative);
          found = search(p, base);
        }
      }
    }
  }
  (void)start;
  if (!found) {
    return NULL;
  }
  SourceModule *module = frontend_load_path(p->frontend, found, 1);
  LuaRequire *r = alloc(p, sizeof *r);
  r->name = text;
  r->module = module;
  r->next = p->result->dependencies;
  p->result->dependencies = r;
  return module;
}

/* Expressions */

static LuaNode *table_constructor(Parser *p) {
  size_t start = p->lex.token.start;
  expect(p, '{');
  LuaNode *table = node(p, LUA_TABLE, start);
  LuaNode **tail = &table->list;
  while (!check(p, '}')) {
    LuaNode *field;
    size_t at = p->lex.token.start;
    if (check(p, LUA_TOKEN_NAME) && lua_lex_peek(&p->lex) == '=') {
      field = node(p, LUA_PAIR, at);
      LuaNode *key = node(p, LUA_STRING, at);
      key->text = name(p);
      key->length = strlen(key->text);
      next(p);
      field->a = key;
      field->b = expression(p);
    } else if (accept(p, '[')) {
      field = node(p, LUA_PAIR, at);
      field->a = expression(p);
      expect(p, ']');
      expect(p, '=');
      field->b = expression(p);
    } else {
      field = node(p, LUA_ITEM, at);
      field->a = expression(p);
    }
    *tail = field;
    tail = &field->next;
    if (!accept(p, ',') && !accept(p, ';')) {
      break;
    }
  }
  expect_match(p, '}', '{', start);
  return table;
}

static LuaNode *expression_list(Parser *p) {
  LuaNode *first = expression(p), *last = first;
  while (accept(p, ',')) {
    last->next = expression(p);
    last = last->next;
  }
  return first;
}

static LuaNode *call_arguments(Parser *p) {
  size_t start = p->lex.token.start;
  if (check(p, LUA_TOKEN_STRING)) {
    LuaNode *n = node(p, LUA_STRING, start);
    n->text = p->lex.token.text;
    n->length = p->lex.token.length;
    next(p);
    return n;
  }
  if (check(p, '{')) {
    return table_constructor(p);
  }
  expect(p, '(');
  if (accept(p, ')')) {
    return NULL;
  }
  LuaNode *list = expression_list(p);
  expect_match(p, ')', '(', start);
  return list;
}

static LuaNode *primary_expression(Parser *p) {
  size_t start = p->lex.token.start;
  if (check(p, LUA_TOKEN_NAME)) {
    const char *text = name(p);
    return resolve(p, text, start);
  }
  if (accept(p, '(')) {
    LuaNode *n = node(p, LUA_PAREN, start);
    n->a = expression(p);
    expect_match(p, ')', '(', start);
    return n;
  }
  source_error(p->lex.source, start, "unexpected symbol near %s",
               lua_token_name(p->lex.token.kind));
}

static LuaNode *suffixed_expression(Parser *p) {
  LuaNode *e = primary_expression(p);
  for (;;) {
    size_t start = p->lex.token.start;
    switch (p->lex.token.kind) {
    case '.': {
      next(p);
      LuaNode *n = node(p, LUA_INDEX, start);
      LuaNode *key = node(p, LUA_STRING, p->lex.token.start);
      key->text = name(p);
      key->length = strlen(key->text);
      n->a = e;
      n->b = key;
      e = n;
      break;
    }
    case '[': {
      next(p);
      LuaNode *n = node(p, LUA_INDEX, start);
      n->a = e;
      n->b = expression(p);
      expect(p, ']');
      e = n;
      break;
    }
    case ':': {
      next(p);
      LuaNode *n = node(p, LUA_METHOD, start);
      n->a = e;
      n->text = name(p);
      n->length = strlen(n->text);
      n->list = call_arguments(p);
      e = n;
      break;
    }
    case '(':
    case '{':
    case LUA_TOKEN_STRING: {
      LuaNode *n = node(p, LUA_CALL, start);
      n->a = e;
      n->list = call_arguments(p);
      if (e->kind == LUA_GLOBAL && !strcmp(e->text, "require") && n->list &&
          n->list->kind == LUA_STRING && !n->list->next) {
        n->module = require_module(p, n->list->text, n->list->start);
        if (n->module) {
          n->kind = LUA_REQUIRE;
        }
      }
      e = n;
      break;
    }
    default:
      return e;
    }
  }
}

static LuaNode *simple_expression(Parser *p) {
  size_t start = p->lex.token.start;
  LuaNode *n;
  switch (p->lex.token.kind) {
  case LUA_TOKEN_NUMBER:
    n = node(p, LUA_NUMBER, start);
    n->number = p->lex.token.number;
    next(p);
    return n;
  case LUA_TOKEN_STRING:
    n = node(p, LUA_STRING, start);
    n->text = p->lex.token.text;
    n->length = p->lex.token.length;
    next(p);
    return n;
  case LUA_TOKEN_NIL:
    next(p);
    return node(p, LUA_NIL, start);
  case LUA_TOKEN_TRUE:
    next(p);
    return node(p, LUA_TRUE, start);
  case LUA_TOKEN_FALSE:
    next(p);
    return node(p, LUA_FALSE, start);
  case LUA_TOKEN_DOTS:
    if (!p->function->vararg) {
      source_error(p->lex.source, start, "cannot use '...' outside a vararg function");
    }
    next(p);
    return node(p, LUA_VARARG, start);
  case '{':
    return table_constructor(p);
  case LUA_TOKEN_FUNCTION:
    next(p);
    n = node(p, LUA_FUNCTION, start);
    n->function = function_body(p, start, 0, "anonymous");
    return n;
  default:
    return suffixed_expression(p);
  }
}

static int unary_operator(int kind) {
  switch (kind) {
  case LUA_TOKEN_NOT:
    return ZX_LUA_NOT;
  case '-':
    return ZX_LUA_UNM;
  case '#':
    return ZX_LUA_LEN;
  default:
    return -1;
  }
}

typedef struct {
  int kind, op, left, right;
} BinaryOperator;

static const BinaryOperator binary_operators[] = {
    {'+', ZX_LUA_ADD, 6, 6},
    {'-', ZX_LUA_SUB, 6, 6},
    {'*', ZX_LUA_MUL, 7, 7},
    {'/', ZX_LUA_DIV, 7, 7},
    {'%', ZX_LUA_MOD, 7, 7},
    {'^', ZX_LUA_POW, 10, 9},
    {LUA_TOKEN_CONCAT, LUA_OP_CONCAT, 5, 4},
    {LUA_TOKEN_EQ, LUA_COMPARE_BASE + ZX_LUA_EQ, 3, 3},
    {LUA_TOKEN_NE, LUA_COMPARE_BASE + ZX_LUA_NE, 3, 3},
    {'<', LUA_COMPARE_BASE + ZX_LUA_LT, 3, 3},
    {LUA_TOKEN_LE, LUA_COMPARE_BASE + ZX_LUA_LE, 3, 3},
    {'>', LUA_COMPARE_BASE + ZX_LUA_GT, 3, 3},
    {LUA_TOKEN_GE, LUA_COMPARE_BASE + ZX_LUA_GE, 3, 3},
    {LUA_TOKEN_AND, -1, 2, 2},
    {LUA_TOKEN_OR, -2, 1, 1},
};

static const BinaryOperator *binary_operator(int kind) {
  for (size_t i = 0; i < sizeof binary_operators / sizeof *binary_operators; i++) {
    if (binary_operators[i].kind == kind) {
      return &binary_operators[i];
    }
  }
  return NULL;
}

static LuaNode *subexpression(Parser *p, int limit) {
  LuaNode *left;
  size_t start = p->lex.token.start;
  int unary = unary_operator(p->lex.token.kind);
  if (unary >= 0) {
    next(p);
    LuaNode *operand = subexpression(p, LUA_UNARY_PRIORITY);
    if (unary == ZX_LUA_UNM && operand->kind == LUA_NUMBER) {
      operand->number = -operand->number;
      operand->start = start;
      left = operand;
    } else {
      left = node(p, LUA_UNARY, start);
      left->op = unary;
      left->a = operand;
    }
  } else {
    left = simple_expression(p);
  }
  for (;;) {
    const BinaryOperator *op = binary_operator(p->lex.token.kind);
    if (!op || op->left <= limit) {
      return left;
    }
    size_t at = p->lex.token.start;
    next(p);
    LuaNode *right = subexpression(p, op->right);
    LuaNode *n;
    if (op->op == -1 || op->op == -2) {
      n = node(p, op->op == -1 ? LUA_AND : LUA_OR, at);
    } else {
      n = node(p, LUA_BINARY, at);
      n->op = op->op;
    }
    n->a = left;
    n->b = right;
    left = n;
  }
}

static LuaNode *expression(Parser *p) {
  return subexpression(p, 0);
}

/* Functions */

static LuaFunction *function_body(Parser *p, size_t start, int method,
                                  const char *text) {
  LuaFunction *function = alloc(p, sizeof *function);
  function->parent = p->function;
  function->name = text;
  function->start = start;
  LuaFunction *outer = p->function;
  p->function = function;
  BlockScope scope;
  open_scope(p, &scope);
  LuaVar **tail = &function->params;
  if (method) {
    LuaVar *self = new_var(p, "self");
    *tail = self;
    tail = &self->next;
    function->nparams++;
  }
  expect(p, '(');
  if (!check(p, ')')) {
    do {
      if (accept(p, LUA_TOKEN_DOTS)) {
        function->vararg = 1;
        break;
      }
      LuaVar *var = new_var(p, name(p));
      *tail = var;
      tail = &var->next;
      function->nparams++;
    } while (accept(p, ','));
  }
  expect(p, ')');
  for (LuaVar *var = function->params; var; var = var->next) {
    activate(p, var);
  }
  function->body = block(p);
  function->end = p->lex.token.start;
  expect_match(p, LUA_TOKEN_END_KEYWORD, LUA_TOKEN_FUNCTION, start);
  close_scope(p);
  p->function = outer;
  return function;
}

/* Statements */

static int block_follows(Parser *p, int until) {
  switch (p->lex.token.kind) {
  case LUA_TOKEN_ELSE:
  case LUA_TOKEN_ELSEIF:
  case LUA_TOKEN_END_KEYWORD:
  case LUA_TOKEN_END:
    return 1;
  case LUA_TOKEN_UNTIL:
    return until;
  default:
    return 0;
  }
}

static LuaNode *statement(Parser *p);

static LuaNode *statements(Parser *p) {
  LuaNode *first = NULL, **tail = &first;
  while (!block_follows(p, 1)) {
    if (check(p, LUA_TOKEN_RETURN)) {
      size_t start = p->lex.token.start;
      next(p);
      LuaNode *n = node(p, LUA_RETURN, start);
      if (!block_follows(p, 1) && !check(p, ';')) {
        n->list = expression_list(p);
      }
      accept(p, ';');
      if (!block_follows(p, 1)) {
        source_error(p->lex.source, p->lex.token.start, "'end' expected near %s",
                     lua_token_name(p->lex.token.kind));
      }
      *tail = n;
      return first;
    }
    LuaNode *n = statement(p);
    if (n) {
      *tail = n;
      tail = &n->next;
    }
  }
  return first;
}

static LuaNode *block(Parser *p) {
  BlockScope scope;
  open_scope(p, &scope);
  LuaNode *list = statements(p);
  close_scope(p);
  return list;
}

static LuaNode *block_node(Parser *p, size_t start) {
  LuaNode *n = node(p, LUA_DO, start);
  n->a = block(p);
  return n;
}

static LuaNode *if_statement(Parser *p, size_t start) {
  LuaNode *n = node(p, LUA_IF, start);
  n->a = expression(p);
  expect(p, LUA_TOKEN_THEN);
  n->b = block_node(p, start);
  if (check(p, LUA_TOKEN_ELSEIF)) {
    size_t at = p->lex.token.start;
    next(p);
    n->c = if_statement(p, at);
    return n;
  }
  if (accept(p, LUA_TOKEN_ELSE)) {
    n->c = block_node(p, p->lex.token.start);
  }
  expect_match(p, LUA_TOKEN_END_KEYWORD, LUA_TOKEN_IF, start);
  return n;
}

static LuaNode *for_statement(Parser *p, size_t start) {
  BlockScope scope;
  open_scope(p, &scope);
  const char *first = name(p);
  LuaNode *n;
  if (accept(p, '=')) {
    n = node(p, LUA_NUMERIC_FOR, start);
    n->a = expression(p);
    expect(p, ',');
    n->b = expression(p);
    if (accept(p, ',')) {
      n->c = expression(p);
    }
    n->vars = new_var(p, first);
  } else {
    n = node(p, LUA_GENERIC_FOR, start);
    LuaVar *vars = new_var(p, first), *last = vars;
    while (accept(p, ',')) {
      last->next = new_var(p, name(p));
      last = last->next;
    }
    expect(p, LUA_TOKEN_IN);
    n->list = expression_list(p);
    n->vars = vars;
  }
  expect(p, LUA_TOKEN_DO);
  for (LuaVar *var = n->vars; var; var = var->next) {
    activate(p, var);
  }
  n->d = block_node(p, start);
  expect_match(p, LUA_TOKEN_END_KEYWORD, LUA_TOKEN_FOR, start);
  close_scope(p);
  return n;
}

static LuaNode *function_statement(Parser *p, size_t start) {
  size_t at = p->lex.token.start;
  const char *first = name(p);
  LuaNode *target = resolve(p, first, at);
  char *full = source_text(p->arena, first, strlen(first));
  int method = 0;
  while (check(p, '.') || check(p, ':')) {
    method = check(p, ':');
    next(p);
    size_t key_start = p->lex.token.start;
    const char *key_text = name(p);
    LuaNode *index = node(p, LUA_INDEX, key_start);
    LuaNode *key = node(p, LUA_STRING, key_start);
    key->text = key_text;
    key->length = strlen(key_text);
    index->a = target;
    index->b = key;
    target = index;
    size_t length = strlen(full) + strlen(key_text) + 2;
    char *joined = alloc(p, length);
    snprintf(joined, length, "%s%c%s", full, method ? ':' : '.', key_text);
    full = joined;
    if (method) {
      break;
    }
  }
  LuaNode *value = node(p, LUA_FUNCTION, start);
  value->function = function_body(p, start, method, full);
  LuaNode *n = node(p, LUA_ASSIGN, start);
  n->a = target;
  n->list = value;
  return n;
}

static LuaNode *local_statement(Parser *p, size_t start) {
  if (accept(p, LUA_TOKEN_FUNCTION)) {
    const char *text = name(p);
    LuaNode *n = node(p, LUA_LOCAL_FUNCTION, start);
    n->vars = new_var(p, text);
    activate(p, n->vars);
    LuaNode *value = node(p, LUA_FUNCTION, start);
    value->function = function_body(p, start, 0, text);
    n->list = value;
    return n;
  }
  LuaNode *n = node(p, LUA_LOCAL_STATEMENT, start);
  LuaVar *first = new_var(p, name(p)), *last = first;
  while (accept(p, ',')) {
    last->next = new_var(p, name(p));
    last = last->next;
  }
  if (accept(p, '=')) {
    n->list = expression_list(p);
  }
  n->vars = first;
  for (LuaVar *var = first; var; var = var->next) {
    activate(p, var);
  }
  return n;
}

static int assignable(LuaNode *n) {
  return n->kind == LUA_LOCAL || n->kind == LUA_UPVALUE || n->kind == LUA_GLOBAL ||
         n->kind == LUA_INDEX;
}

static LuaNode *expression_statement(Parser *p, size_t start) {
  LuaNode *e = suffixed_expression(p);
  if (check(p, '=') || check(p, ',')) {
    LuaNode *n = node(p, LUA_ASSIGN, start);
    n->a = e;
    LuaNode *last = e;
    while (accept(p, ',')) {
      last->next = suffixed_expression(p);
      last = last->next;
    }
    for (LuaNode *target = n->a; target; target = target->next) {
      if (!assignable(target)) {
        source_error(p->lex.source, target->start, "syntax error: cannot assign here");
      }
    }
    expect(p, '=');
    n->list = expression_list(p);
    return n;
  }
  if (e->kind != LUA_CALL && e->kind != LUA_METHOD && e->kind != LUA_REQUIRE) {
    if (assignable(e)) {
      error_expected(p, '=');
    }
    source_error(p->lex.source, start, "syntax error near %s",
                 lua_token_name(p->lex.token.kind));
  }
  LuaNode *n = node(p, LUA_CALL_STATEMENT, start);
  n->a = e;
  return n;
}

static LuaNode *statement(Parser *p) {
  size_t start = p->lex.token.start;
  switch (p->lex.token.kind) {
  case ';':
    next(p);
    return NULL;
  case LUA_TOKEN_IF:
    next(p);
    return if_statement(p, start);
  case LUA_TOKEN_WHILE: {
    next(p);
    LuaNode *n = node(p, LUA_WHILE, start);
    n->a = expression(p);
    expect(p, LUA_TOKEN_DO);
    n->b = block_node(p, start);
    expect_match(p, LUA_TOKEN_END_KEYWORD, LUA_TOKEN_WHILE, start);
    return n;
  }
  case LUA_TOKEN_DO: {
    next(p);
    LuaNode *n = block_node(p, start);
    expect_match(p, LUA_TOKEN_END_KEYWORD, LUA_TOKEN_DO, start);
    return n;
  }
  case LUA_TOKEN_FOR:
    next(p);
    return for_statement(p, start);
  case LUA_TOKEN_REPEAT: {
    next(p);
    LuaNode *n = node(p, LUA_REPEAT, start);
    BlockScope scope;
    open_scope(p, &scope);
    LuaNode *body = node(p, LUA_DO, start);
    body->a = statements(p);
    n->b = body;
    expect_match(p, LUA_TOKEN_UNTIL, LUA_TOKEN_REPEAT, start);
    n->a = expression(p);
    close_scope(p);
    return n;
  }
  case LUA_TOKEN_FUNCTION:
    next(p);
    return function_statement(p, start);
  case LUA_TOKEN_LOCAL:
    next(p);
    return local_statement(p, start);
  case LUA_TOKEN_LABEL: {
    next(p);
    LuaNode *n = node(p, LUA_LABEL, start);
    n->text = name(p);
    expect(p, LUA_TOKEN_LABEL);
    return n;
  }
  case LUA_TOKEN_BREAK:
    next(p);
    return node(p, LUA_BREAK, start);
  case LUA_TOKEN_GOTO: {
    next(p);
    LuaNode *n = node(p, LUA_GOTO, start);
    n->text = name(p);
    return n;
  }
  default:
    return expression_statement(p, start);
  }
}

LuaModule *lua_parse(Frontend *f, SourceModule *m) {
  Parser p = {.frontend = f, .module = m, .arena = &f->arena};
  p.result = alloc(&p, sizeof *p.result);
  LuaFunction *chunk = alloc(&p, sizeof *chunk);
  chunk->vararg = 1;
  chunk->name = "main chunk";
  p.function = chunk;
  p.result->chunk = chunk;
  if (f->modules == m && !m->next) {
    const char *slash = strrchr(m->path, '/');
    size_t dir = slash ? (size_t)(slash - m->path) + 1 : 0;
    char *conf = alloc(&p, dir + 9);
    memcpy(conf, m->path, dir);
    strcpy(conf + dir, "conf.lua");
    if (strcmp(conf, m->path) && existing_file(&p, conf)) {
      frontend_load_path(f, conf, 1);
    }
  }
  lua_lex_start(&p.lex, &m->source);
  BlockScope scope;
  open_scope(&p, &scope);
  chunk->body = statements(&p);
  if (!check(&p, LUA_TOKEN_END)) {
    source_error(&m->source, p.lex.token.start, "'<eof>' expected near %s",
                 lua_token_name(p.lex.token.kind));
  }
  close_scope(&p);
  return p.result;
}
