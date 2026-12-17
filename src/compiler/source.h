#ifndef ZIRAN_SOURCE_H
#define ZIRAN_SOURCE_H
#include "compiler.h"
#include <setjmp.h>
#include <stdarg.h>

typedef struct Source Source;
typedef struct Node Node;
typedef struct Type Type;
typedef struct Symbol Symbol;
typedef struct Scope Scope;
typedef struct SourceModule SourceModule;
typedef struct Frontend Frontend;
typedef struct Allocation Allocation;

/* Frontends which normalize syntax can map generated tokens back to the
 * original input without attaching a location to every syntax node. */
typedef struct SourcePosition {
  struct SourcePosition *previous;
  const Source *generated;
  Source *original;
  size_t offset, origin;
} SourcePosition;

typedef struct {
  Allocation *allocations;
  jmp_buf *script_syntax;
#ifdef __linux__
  struct PythonParser *python_parser;
#endif
  SourcePosition *positions;
  struct SourceDiagnostic *diagnostics;
  size_t diagnostic_count;
} Arena;

void *source_alloc(Arena *, size_t);
char *source_text(Arena *, const char *, size_t);
void source_free(Arena *);

struct Source {
  const char *path, *text;
  size_t length;
  Arena *arena;
};

/* A recoverable type error still rejects the module before lowering. */
void source_diagnostic(Source *, size_t, const char *, ...);
void source_syntax_diagnostic(Source *, size_t, const char *, ...);
void source_range_diagnostic(Source *, size_t, size_t, const char *, ...);
_Noreturn void source_syntax_error(Source *, size_t, const char *, ...);
void source_finish_diagnostics(Arena *);
_Noreturn void source_error(Source *, size_t, const char *, ...);

enum { TOK_END = 256, TOK_NAME, TOK_NUMBER, TOK_STRING, TOK_OPERATOR, TOK_BIGINT };

typedef struct {
  int kind, line_break_before;
  const char *text;
  double number;
  size_t start, end, text_length;
  int escaped, invalid_before;
} Token;

typedef struct {
  Source *source;
  size_t at, previous_end;
  Token token;
  int java_literals;
} Lexer;

void lex_next(Lexer *);
int source_braced_escape(Source *, size_t *next, size_t to, size_t end, int tagged);
char *source_unescape(Source *, size_t, size_t, size_t *);
char *source_template(Source *, size_t, size_t, size_t *, int tagged);
int token_is(Lexer *, const char *);
int token_take(Lexer *, const char *);
void token_expect(Lexer *, const char *);
int lex_identifier_part(const Source *, size_t);

enum {
  N_BLOCK,
  N_IMPORT,
  N_EXPORT,
  N_TYPE,
  N_INTERFACE,
  N_VARIABLES,
  N_BIND,
  N_FUNCTION,
  N_EXPR,
  N_RETURN,
  N_IF,
  N_SWITCH,
  N_CASE,
  N_WHILE,
  N_DO,
  N_FOR_OF,
  N_FOR_IN,
  N_FOR,
  N_BREAK,
  N_CONTINUE,
  N_EMPTY,
  N_NAME,
  N_NUMBER,
  N_BIGINT,
  N_REGEXP,
  N_STRING,
  N_BOOL,
  N_NULL,
  N_UNDEFINED,
  N_ARRAY,
  N_OBJECT,
  N_PROPERTY,
  N_GET,
  N_INDEX,
  N_CALL,
  N_BINARY,
  N_UNARY,
  N_POSTFIX,
  N_CONDITIONAL,
  N_THROW,
  N_TRY,
  N_AWAIT,
  N_YIELD,
  N_JSX,
  N_JSX_EXPR,
  N_CAST,
  N_NON_NULL,
  N_PARAM,
  N_TYPE_NAME,
  N_TYPE_INTRINSIC,
  N_TYPE_ARRAY,
  N_TYPE_OBJECT,
  N_TYPE_FUNCTION,
  N_TYPE_PREDICATE,
  N_TYPE_UNION,
  N_TYPE_LITERAL,
  N_TYPE_TUPLE,
  N_TYPE_INDEX,
  N_TYPE_INHERITED_PARAMETER,
  N_TYPE_INITIALIZER,
  N_TYPE_BINDING,
  N_TYPE_PARAMETER,
  N_TYPE_CONDITIONAL,
  N_TYPE_INFER,
  N_TYPE_TEMPLATE,
  N_TYPE_QUERY,
  N_TYPE_INTERSECTION,
  N_TYPE_TUPLE_ITEM,
  N_TYPE_KEYOF
};

enum {
  F_EXPORT = 1,
  F_DEFAULT = 2,
  F_CONST = 4,
  F_OPTIONAL = 8,
  F_TYPE_ONLY = 16,
  F_ARROW = 32,
  F_THUNK = 64,
  F_CHECKED = 128,
  F_ASSERTS = 256,
  F_ASYNC = 512,
  F_SPREAD = 1024,
  F_REST = 2048,
  F_READONLY = 4096,
  F_CONSTRUCT = 8192,
  F_CLASS = 16384,
  F_WEB_SCRIPT = 32768,
  F_AMBIENT = 1 << 24,
  F_DEFINITE = 1 << 25,
  F_ABSTRACT = 1 << 26,
  F_PRIVATE = 1 << 27,
  F_PROTECTED = 1 << 28,
  F_NAMESPACE = 1 << 29,
  F_GENERATOR = 1 << 30,
  F_MAPPED = 1 << 23,
  F_PARAMETER_PROPERTY = 1 << 22,
  F_NEW_TARGET = 1 << 21,
  F_DECORATOR = 1 << 20,
  F_OMITTED = 1 << 19,
  /* Only on an N_NAME read diagnosed by definite assignment checking. */
  F_UNASSIGNED_READ = 1 << 17,
  /* Untyped parameter of a function type, resolved in its type scope. */
  F_SIGNATURE_PARAMETER = 1 << 17,
  /* Only on an index signature's N_PROPERTY. */
  F_INVALID_INDEX_PARAMETER = 1 << 17,
  F_MISSING_INDEX_TYPE = 1 << 18,
  /* N_PROPERTY for a computed overload group without a method body. */
  F_MISSING_IMPLEMENTATION = 1 << 21,
  /* Generated N_CALL for a literal member. The call can itself be an array
   * element or argument, so it must never share the array hole flag. */
  F_LITERAL_DESCRIPTOR = 1 << 23,
  /* A method or accessor in a class or object literal. */
  F_METHOD_NAME = 1 << 18,
  F_TEMPLATE = 1 << 18,
  F_VAR = 1 << 17,
  /* Enum value shape (N_TYPE_OBJECT) or its merged type alias (N_TYPE). */
  F_ENUM = 1 << 17,
  /* N_BIND for a computed enum member before reverse mapping. */
  F_ENUM_INITIALIZER = 1 << 20,
  F_CONST_ENUM_INITIALIZER = 1 << 21,
  /* N_NAME used as the value of an object literal shorthand property. */
  F_SHORTHAND = 1 << 23,
  /* N_NAME for a super reference already rejected by the class grammar. */
  F_INVALID_SUPER = 1 << 20,
  /* Synthetic N_CALL forwarding the implementation's parameters to its base. */
  F_FORWARD_CONSTRUCTOR = 1 << 27,
  /* A typed class factory whose instances use the actual prototype chain. */
  F_NULL_BASE = 1 << 28,
  /* N_AWAIT or N_FOR_OF in an invalid static initialization context. */
  F_STATIC_BLOCK = 1 << 22,
  /* Synthetic N_BINARY assignments to existing iteration targets. */
  F_FOR_IN_WRITE = 1 << 24,
  F_FOR_OF_WRITE = 1 << 25,
  /* Synthetic N_BINARY installation of a class method, distinct from a template. */
  F_METHOD_INSTALL = 1 << 26,
  /* N_EMPTY carrying a non-ambient function overload declaration. */
  F_FUNCTION_SIGNATURE = 1 << 22,
  /* N_FUNCTION for a TypeScript getter, before its descriptor is built. */
  F_GETTER = 1 << 17,
  /* N_FUNCTION introduced by the function keyword, distinct from a method. */
  F_ORDINARY_FUNCTION = 1 << 23,
  /* On a private N_GET until the enclosing class resolves its slots. */
  F_PRIVATE_WRITE = 1 << 17,
  F_PRIVATE_UPDATE = 1 << 18,
  F_PRIVATE_RECEIVER = 65536,
  /* On N_FUNCTION this bit records strict code before body rewriting. */
  F_STRICT_BODY = 65536,
  /* A hidden this parameter used as an import specifier. */
  F_IMPORT_RECEIVER = 1 << 18,
  /* N_IMPORT uses these bits only for resource bindings. */
  F_IMPORT_TEXT = 1 << 24,
  F_IMPORT_URL = 1 << 25
};

/* Lists use next. a/b/c/d are kind-specific children; items is an owned list.
 * Bind/param: a=pattern,b=initializer,annotation=type. Function: items=params,
 * a=body,annotation=result. For: a=init,b=test,c=step,d=body.
 * For-of/in: a=declaration,b=source,d=body. Do: a=test,b=body.
 * Switch: a=value,b=one shared block with case labels. Case: a=test or NULL. */
struct Node {
  int kind, flags;
  size_t start, end, text_length;
  size_t name_start; /* Member identifier, unary operand or binary right operand. */
  const char *text;
  double number;
  Node *a, *b, *c, *d, *items, *next, *annotation, *type_parameters;
  /* Non-owning class identity for restricted members and lowered initializers. */
  Node *declaring_class;
  Type *type;
  Symbol *symbol;
  Scope *scope;
  Source *source;
};

Node *source_node(Source *, int, size_t);
Node *source_parse(Source *, int website);
int source_enum_number(Node *, double *);

struct Scope {
  Scope *parent;
  Scope *field_outer; /* Lexical environment outside the lowered constructor. */
  Scope *queries;     /* Value declarations visible only through typeof. */
  Symbol *symbols, **buckets;
  size_t symbol_count, bucket_count;
  Node *owner;
  int external_module;
};

/* Erased namespaces coexist with both type and value declarations. */
enum { SYMBOL_NAMESPACE = 2 };

struct Symbol {
  const char *name;
  Node *declaration;
  Type *type;
  Scope *scope;
  Symbol *next, *alias, *bucket_next;
  SourceModule *module, *namespace_module;
  int slot, builtin, is_type, checking, optional, numeric_key;
  uint32_t lexical_ready; /* Standalone JS cycles read this before a lexical slot. */
  uint32_t script_initializer; /* Separate from assignment for script let/const. */
};

enum {
  TYPE_ANY = 254,
  TYPE_UNKNOWN = 255,
  TYPE_UNION = 256,
  TYPE_ALIAS,
  TYPE_LITERAL,
  TYPE_ELEMENT,
  TYPE_PROMISE,
  TYPE_BIGINT,
  TYPE_SYMBOL,
  TYPE_NON_PRIMITIVE,
  TYPE_NEVER,
  TYPE_INDEXED /* A dependent T[K] read. element is T and result is K. */
};

struct Type {
  int kind, optional, readonly_array, numeric_view, constructor;
  unsigned readonly_string_index : 1, readonly_number_index : 1,
      readonly_symbol_index : 1, intersection_receiver : 1, method_signature : 1;
  const char *name;
  const char *library_name;
  Type *element, *result, *next;
  Type *symbol_index, *number_index;
  int callable_constructor, abstract_constructor, takes_arguments, implicit_receiver;
  Type *receiver;
  Type *disposal[2];
  Node *syntax;
  Node *conditional; /* Unresolved conditional contributing to this shape. */
  Symbol *properties;
  Type **parameters;
  Type **collection_arguments; // Key and optional value of a built-in collection.
  size_t arity, required;
  int rest;
  Scope *scope;

  enum { CONSTRAINT_UNCHECKED, CONSTRAINT_ACTIVE, CONSTRAINT_CHECKED } constraint_state;

  Type *predicate;
  size_t predicate_parameter;
  Type *present_element; // Indexed value before Partial adds a missing-key case.
  /* A mapped generic retains the parameter identity and a transformed
   * constraint. Reapply its modifiers once the concrete argument is known. */
  Node *mapped_presence, *mapped_readonly;
  int assertion;
};

/* C static objects share a block. Record which functions and initializers
 * need each independent range of stores without changing the ZX format. */
typedef struct StaticInit StaticInit;
typedef struct StaticUse StaticUse;

struct StaticUse {
  uint32_t function;
  StaticInit *target;
  StaticUse *next;
};

struct StaticInit {
  uint32_t module, first, end;
  /* A live tagged allocation replaces the following packed allocation. */
  uint32_t packed_end;
  StaticUse *references;
  StaticInit *next;
};

enum ScriptEntry { SCRIPT_DEPENDENCY, SCRIPT_IMPORT, SCRIPT_HANDLER, SCRIPT_TAG };

typedef struct ModuleImport {
  SourceModule *target;
  struct ModuleImport *next;
} ModuleImport;

typedef struct ReceiverImport {
  Node *function, *specifier;
  struct ReceiverImport *next;
} ReceiverImport;

struct SourceModule {
  Scope *type_exports;
  Scope *signature_types;
  Source source;
  Node *tree;
  Scope *scope;
  char *path;
  const char *image_origin;
  int index, state;
  // Browser scripts publish a callable body. Normal VM initialization only
  // installs that closure, so pages can share imports without starting each other.
  int script, classic, inline_script;
  int dynamic_target, linked_target, deferred, eager;
  uint32_t namespace_slot;
  enum ScriptEntry script_entry;
  uint32_t evaluator;
  // Ordered static imports only. Dynamic imports start a separate evaluation.
  ModuleImport *imports;
  ReceiverImport *receiver_imports;
  SourceModule *cycle, *stack_next;
  unsigned visit, ancestor;
  uint32_t failure_slot;
  void *lua;
  void *c99;
  StaticInit *initializers, *tagged_block;
  StaticUse *static_uses;
  SourceModule *next;
  uint32_t *line_blocks; /* Source lines at fixed byte intervals during lowering. */
};
typedef struct SourceAsset SourceAsset;

struct SourceAsset {
  const char *path;
  uint32_t index;
  int stylesheet;
  SourceAsset *next;
};

typedef struct SourceOverlay SourceOverlay;

struct SourceOverlay {
  const char *path;
  char *text;
  size_t length;
  SourceOverlay *next;
};

struct Frontend {
  struct PackageBinding *bindings;
  struct PackageSource *package_sources;
  ZxValue package_snapshot;
  struct Website *website;
  SourceOverlay *overlays;
  /* When requested, retain the actual bytes consumed by C preprocessing.
     A search depending on a missing file clears the tracking pointer. */
  SourceOverlay **include_inputs;
  Arena arena;
  ZxRuntime *runtime;
  const char *compiler_root;
  Scope *builtins, *library;
  Type *bigint;
  Symbol *jsx_renderer;
  int jsx_resolved;
  int exclude_dom; /* Explicit TypeScript library list without DOM. */
  int checking;    /* Only the semantic pass can recover before lowering. */
  struct GenericExpansion *expansions;
  struct ClassIndexResolution *class_indexes;
  struct ReturnInference *inferring_returns;
  SourceModule *modules, *tail, *entry;
  char *entry_dir;
  SourceAsset *assets;
  uint32_t *string_table;
  size_t string_capacity;
};

SourceModule *frontend_load_path(Frontend *, const char *path, int runtime);
FILE *frontend_open(Frontend *, const char *path);
char *frontend_read_source(Frontend *, const char *path, size_t *length);

enum { LINK_EXTERNAL_PACKAGES = 1 };

struct PythonScript;
void compiler_source(ZxRuntime *, const char *input, const char *compiler_root,
                     FILE *declarations, FILE *bindings, SourceOverlay *overlays,
                     int external_packages, struct PythonScript *script);
#endif
