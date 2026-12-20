#ifndef ZIRAN_LUA_FRONTEND_H
#define ZIRAN_LUA_FRONTEND_H
#include "../frontend.h"

/* Lua 5.1 with the LuaJIT extensions (goto, \x, \z and \u{} escapes, hex
   fractions). Each .lua file becomes one ZX module whose chunk runs as the
   module initializer and whose returned value is its default export. */

enum {
  LUA_TOKEN_END = 256,
  LUA_TOKEN_NAME,
  LUA_TOKEN_NUMBER,
  LUA_TOKEN_STRING,
  LUA_TOKEN_AND,
  LUA_TOKEN_BREAK,
  LUA_TOKEN_DO,
  LUA_TOKEN_ELSE,
  LUA_TOKEN_ELSEIF,
  LUA_TOKEN_END_KEYWORD,
  LUA_TOKEN_FALSE,
  LUA_TOKEN_FOR,
  LUA_TOKEN_FUNCTION,
  LUA_TOKEN_GOTO,
  LUA_TOKEN_IF,
  LUA_TOKEN_IN,
  LUA_TOKEN_LOCAL,
  LUA_TOKEN_NIL,
  LUA_TOKEN_NOT,
  LUA_TOKEN_OR,
  LUA_TOKEN_REPEAT,
  LUA_TOKEN_RETURN,
  LUA_TOKEN_THEN,
  LUA_TOKEN_TRUE,
  LUA_TOKEN_UNTIL,
  LUA_TOKEN_WHILE,
  LUA_TOKEN_CONCAT,
  LUA_TOKEN_DOTS,
  LUA_TOKEN_EQ,
  LUA_TOKEN_GE,
  LUA_TOKEN_LE,
  LUA_TOKEN_NE,
  LUA_TOKEN_LABEL
};

typedef struct {
  int kind;
  size_t start;
  const char *text;
  size_t length;
  double number;
} LuaToken;

typedef struct {
  Source *source;
  size_t at;
  LuaToken token, ahead;
  int has_ahead;
} LuaLexer;

void lua_lex_start(LuaLexer *, Source *);
void lua_lex_next(LuaLexer *);
int lua_lex_peek(LuaLexer *);
const char *lua_token_name(int kind);

typedef struct LuaNode LuaNode;
typedef struct LuaVar LuaVar;
typedef struct LuaUpvalue LuaUpvalue;
typedef struct LuaFunction LuaFunction;
typedef struct LuaRequire LuaRequire;

enum {
  LUA_NIL,
  LUA_TRUE,
  LUA_FALSE,
  LUA_NUMBER,
  LUA_STRING,
  LUA_VARARG,
  LUA_FUNCTION,
  LUA_TABLE,
  LUA_ITEM,
  LUA_PAIR,
  LUA_BINARY,
  LUA_UNARY,
  LUA_AND,
  LUA_OR,
  LUA_LOCAL,
  LUA_UPVALUE,
  LUA_GLOBAL,
  LUA_INDEX,
  LUA_CALL,
  LUA_METHOD,
  LUA_PAREN,
  LUA_REQUIRE,
  LUA_LOCAL_STATEMENT,
  LUA_ASSIGN,
  LUA_CALL_STATEMENT,
  LUA_DO,
  LUA_WHILE,
  LUA_REPEAT,
  LUA_IF,
  LUA_NUMERIC_FOR,
  LUA_GENERIC_FOR,
  LUA_LOCAL_FUNCTION,
  LUA_RETURN,
  LUA_BREAK,
  LUA_GOTO,
  LUA_LABEL
};

/* Binary operators beyond the shared arithmetic and comparison numbers. */
enum { LUA_OP_CONCAT = 100 };

/* a/b/c/d are kind-specific children; list is an owned child list linked
   through next. Index: a=object, b=key. Call: a=callee, list=arguments.
   Method: a=object, text=name, list=arguments. If: a=condition, b=then
   block, c=else part. While/repeat: a=condition, b=block. Numeric for:
   a=start, b=limit, c=step, d=block, vars=variable. Generic for: list=
   expressions, d=block, vars=variables. Local: vars=names, list=values.
   Assign: a=targets, list=values. Block statements are lists in a. */
struct LuaNode {
  int kind, op;
  size_t start;
  const char *text;
  size_t length;
  double number;
  LuaNode *a, *b, *c, *d, *list, *next;
  LuaVar *var, *vars;
  LuaFunction *function;
  int upvalue;
  SourceModule *module;
};

struct LuaVar {
  const char *name;
  LuaFunction *function;
  int captured;
  uint32_t slot;
  LuaVar *scope_next, *next;
};

struct LuaUpvalue {
  LuaVar *var;
  int from_parent_local, parent_index;
  LuaUpvalue *next;
};

struct LuaFunction {
  LuaFunction *parent;
  LuaVar *params;
  int nparams, vararg, uses_globals;
  LuaNode *body;
  LuaUpvalue *upvalues;
  int nupvalues;
  const char *name;
  size_t start, end;
};

struct LuaRequire {
  const char *name;
  SourceModule *module;
  LuaRequire *next;
};

typedef SourceModule *(*LuaResolve)(Frontend *, SourceModule *, const char *);

typedef struct {
  const char *name, *open, *run;
} LuaGlobal;

/* Family registrations that stay out of the runtime-transitive entry list
   bind here at parse time from the ziran/lua module scope. */
typedef struct {
  Symbol *math_open;
} LuaFamily;

/* Slots of the ziran/lua semantics module. Every Lua operation lowers to a
   call into one of these entries; the module is a plain C99 compatibility
   module reached through shared ZX instructions. */
typedef enum {
  LUA_LIB_INDEX,
  LUA_LIB_SET_INDEX,
  LUA_LIB_ARITH,
  LUA_LIB_UNARY,
  LUA_LIB_COMPARE,
  LUA_LIB_TEST,
  LUA_LIB_LITERAL,
  LUA_LIB_SELECT,
  LUA_LIB_CALL,
  LUA_LIB_CALL_KEEP,
  LUA_LIB_TAIL,
  LUA_LIB_METHOD,
  LUA_LIB_METHOD_KEEP,
  LUA_LIB_METHOD_TAIL,
  LUA_LIB_TABLE,
  LUA_LIB_VALUES,
  LUA_LIB_CONCAT,
  LUA_LIB_FOR_NUMBER,
  LUA_LIB_COUNT
} LuaEntry;

/* The ziran/lua module's export names, indexed by LuaEntry. Both the
   compile-time loader and the runtime chunk compiler resolve entries
   against this list. */
#define LUA_LIBRARY_ENTRIES                                                            \
  {"index",       "set_index",   "arith", "unary",     "compare", "test",              \
   "literal",     "select",      "call",  "call_keep", "tail",    "method",            \
   "method_keep", "method_tail", "table", "values",    "concat",  "for_number"}

typedef struct {
  LuaFunction *chunk;
  LuaRequire *dependencies;
  LuaGlobal *globals;
  size_t global_count, global_capacity;
  /* The implicit ziran/lua import and the slots of its entries. */
  SourceModule *library;
  Symbol *entries[LUA_LIB_COUNT];
  LuaFamily families;
} LuaModule;

LuaModule *lua_parse_file(Frontend *, SourceModule *);
LuaModule *lua_parse(Frontend *, SourceModule *, LuaResolve);
void lua_lower(Frontend *, SourceModule *, int runtime_chunk);
#endif
