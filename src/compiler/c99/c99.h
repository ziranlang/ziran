#ifndef ZIRAN_C99_FRONTEND_H
#define ZIRAN_C99_FRONTEND_H

#include "../frontend.h"

/* C99 frontend: lexer, preprocessor, parser, type algebra and ZX lowering.
 * The frontend compiles portable C99 into real ZX instructions without new
 * opcodes, so the native interpreter and the browser engine execute the same
 * image bytes with the same semantics. Unsupported constructs fail with the
 * exact source location; the frontend never substitutes another backend. */

typedef struct CRecord CRecord;
typedef struct CMember CMember;
typedef struct CEnum CEnum;
typedef struct CEnumerator CEnumerator;
typedef struct CType CType;
typedef struct CVar CVar;
typedef struct CExpr CExpr;
typedef struct CStmt CStmt;
typedef struct CScope CScope;
typedef struct CFn CFn;
typedef struct C99 C99;
typedef struct CHide CHide;

struct CMember {
  const char *name;
  CType *type;
  size_t offset;
  int bit_field;
  unsigned bit_width, bit_offset;
  size_t line;
  CMember *next;
};

struct CRecord {
  const char *tag;
  int is_union;
  int complete;
  size_t size, align;
  CMember *members;
  CRecord *next;
};

struct CEnumerator {
  const char *name;
  long long value;
  CEnumerator *next;
  size_t line;
};

struct CEnum {
  const char *tag;
  size_t count;
  CEnumerator *members;
};

/* Arithmetic kinds carry width and signedness for the portable target. */
enum {
  C_VOID,
  C_BOOL,
  C_CHAR,
  C_SCHAR,
  C_UCHAR,
  C_SHORT,
  C_USHORT,
  C_INT,
  C_UINT,
  C_LONG,
  C_ULONG,
  C_LLONG,
  C_ULLONG,
  C_FLOAT,
  C_DOUBLE,
  C_FLOAT_COMPLEX,
  C_DOUBLE_COMPLEX,
  C_POINTER,
  C_ARRAY,
  C_FUNCTION,
  C_RECORD,
  C_ENUM,
  C_VALUE
};

enum { C_QUAL_CONST = 1, C_QUAL_VOLATILE = 2, C_QUAL_RESTRICT = 4 };

struct CType {
  int kind;
  int is_unsigned;
  unsigned qualifiers;
  CType *base;  /* pointer/array element and function return type */
  size_t count; /* array element count, 0 while incomplete */
  int variadic;
  CType **params;
  size_t *param_lines; /* per-parameter source line, for annotations */
  size_t param_count;
  CRecord *record;
  CEnum *enumeration;
};

/* Token kinds: punctuation is its literal character code; keywords start at
 * 256 next to TOK_END. */
enum {
  C_TOK_END = TOK_END,
  C_TOK_NAME,
  C_TOK_INT,
  C_TOK_FLOAT,
  C_TOK_STRING,
  C_TOK_CHAR,
  C_TOK_ARROW,
  C_TOK_INCREMENT,
  C_TOK_DECREMENT,
  C_TOK_SHIFT_LEFT,
  C_TOK_SHIFT_RIGHT,
  C_TOK_LOGICAL_AND,
  C_TOK_LOGICAL_OR,
  C_TOK_EQUAL,
  C_TOK_NOT_EQUAL,
  C_TOK_LESS_EQUAL,
  C_TOK_GREATER_EQUAL,
  C_TOK_PLUS_ASSIGN,
  C_TOK_MINUS_ASSIGN,
  C_TOK_STAR_ASSIGN,
  C_TOK_SLASH_ASSIGN,
  C_TOK_PERCENT_ASSIGN,
  C_TOK_AND_ASSIGN,
  C_TOK_OR_ASSIGN,
  C_TOK_XOR_ASSIGN,
  C_TOK_SHIFT_LEFT_ASSIGN,
  C_TOK_SHIFT_RIGHT_ASSIGN,
  C_TOK_ELLIPSIS,
  C_TOK_HASH_HASH,
  /* Keywords */
  C_KW_AUTO,
  C_KW_BREAK,
  C_KW_CASE,
  C_KW_CHAR,
  C_KW_CONST,
  C_KW_CONTINUE,
  C_KW_DEFAULT,
  C_KW_DO,
  C_KW_DOUBLE,
  C_KW_ELSE,
  C_KW_ENUM,
  C_KW_EXTERN,
  C_KW_FLOAT,
  C_KW_FOR,
  C_KW_GOTO,
  C_KW_IF,
  C_KW_INLINE,
  C_KW_INT,
  C_KW_LONG,
  C_KW_REGISTER,
  C_KW_RESTRICT,
  C_KW_RETURN,
  C_KW_SHORT,
  C_KW_SIGNED,
  C_KW_SIZEOF,
  C_KW_STATIC,
  C_KW_STRUCT,
  C_KW_SWITCH,
  C_KW_TYPEDEF,
  C_KW_UNION,
  C_KW_UNSIGNED,
  C_KW_VOID,
  C_KW_VOLATILE,
  C_KW_WHILE,
  C_KW_BOOL,
  C_KW_COMPLEX,
  C_KW_IMAGINARY,
  C_KW_VALUE
};

typedef struct {
  int kind;
  const char *text;
  size_t length;
  unsigned long long integer;
  int literal_kind;
  const char *spelling; /* Preserve quotes and escapes for # expansion. */
  size_t spelling_length;
  double number;
  size_t line;
  size_t column; /* byte offset in the source line: NO_MARK separates */
  const char *file;
  struct CHide *hideset;
} CTok;

enum {
  CX_INT,
  CX_FLOAT,
  CX_STRING,
  CX_NAME,
  CX_CALL,
  CX_INDEX,
  CX_MEMBER,
  CX_UNARY,
  CX_POSTFIX,
  CX_BINARY,
  CX_LOGICAL,
  CX_ASSIGN,
  CX_CONDITIONAL,
  CX_CAST,
  CX_COMMA,
  CX_SIZEOF_TYPE,
  CX_ALIGNOF_TYPE,
  CX_INITIALIZER,
  CX_DESIGNATED,
  CX_COMPOUND,
  CX_VA_ARG
};

struct CExpr {
  int kind;
  CType *type;
  int op;
  unsigned long long integer;
  double number;
  const char *text;
  size_t length;
  CType *cast;
  CExpr *a, *b, *c;
  CExpr *args;
  SourceModule *import;
  CExpr *next;
  size_t line;
  const char *file;
  CStmt *body; /* compound literals reuse an initializer statement list */
};

enum {
  CS_BLOCK,
  CS_DECL,
  CS_EXPR,
  CS_IF,
  CS_WHILE,
  CS_DO,
  CS_FOR,
  CS_SWITCH,
  CS_CASE,
  CS_DEFAULT,
  CS_BREAK,
  CS_CONTINUE,
  CS_RETURN,
  CS_GOTO,
  CS_LABEL,
  CS_EMPTY
};

struct CStmt {
  int kind;
  CExpr *expr;
  CStmt *body, *else_body;
  CStmt *list; /* block statements, declaration variables, for clauses */
  CStmt *next;
  uint64_t case_value;
  const char *text;
  size_t line;
  const char *file;
};

struct CVar {
  const char *name;
  CType *type;
  CExpr *init;
  int storage; /* 0 automatic, 1 static, 2 extern, 3 typedef, 4 enum constant */
  long long enum_value;
  int slot; /* byte offset in the module's static block */
  int is_global;
  int defined;
  int tentative;
  size_t line;
  const char *file;
  C99 *unit;
  CVar *definition;
  int address_taken;
  uint32_t pointer_slot; /* typed module slot of a promoted static, or zero */
  uint32_t reg;          /* register or address register for automatic storage */
  struct CFn *function;  /* set when the declaration names a defined function */
  CVar *next;
};

struct CScope {
  CScope *parent;
  CVar *vars;
  CRecord *records;
  CType *types;
  const char **type_names;
  struct CEnumTag *enums;
};

typedef struct CEnumTag {
  const char *name;
  CType *type;
  struct CEnumTag *next;
} CEnumTag;

struct CFn {
  const char *name;
  CType *type;
  CVar *params; /* parameter variables in declaration order */
  CStmt *body;
  size_t line;
  const char *file;
  int slot;
  int is_static;
  int defined;
  int index; /* ZX function index */
  /* The typed body shares index with the dynamic entry when the signatures
     match. Otherwise index holds an adapter that calls typed_index. */
  int typed;
  uint32_t typed_index;
  int reached; /* a root or a body that can run references this function */
  CFn *next;
};

typedef struct CExport {
  const char *name;
  CExpr *call;
  struct CExport *next;
} CExport;

/* Declared-type annotations (ZX_OPTIONAL, ZX_ARRAY, ZX_STRING_INDEX,
   ZX_NUMBER_INDEX, ZX_UNDEFINED, ZX_NULL, ZX_VOID, ZX_ANY, ZX_UNKNOWN,
   ZX_STRING, ZX_NUMBER, ZX_BOOLEAN, ZX_BYTES, ZX_TRUE, ZX_FALSE,
   ZX_READONLY, ZX_NAME): recorded by the preprocessor where the macro
   expands, because the expansion itself is empty in a plain C build.
   ZX_NAME carries the declared public spelling of a member whose C
   name had to differ (C reserved words, spellings the frontend cannot
   parse); the mapper renames the record field to it. */
typedef struct CAnnotation {
  const char *name;
  const char *value; /* the ZX_NAME argument, without its quotes */
  size_t line;
  unsigned char used; /* consumed by the declared-type mapper */
  struct CAnnotation *next;
} CAnnotation;

struct C99 {
  Frontend *frontend;
  SourceModule *module;
  CTok *tokens;
  size_t count, capacity_tokens, at;
  CScope *scope;
  CFn *functions;
  CFn *initializer;
  CExport *exports;
  const char *type_source; /* joined zxv_type_source declaration text */
  const char *function_name;
  size_t file_static_bytes;
  uint32_t function_base, function_count;
  int storage_hint; /* parse_type_name records the storage class here */
  int typedef_names;
  const char **typedef_table;
  size_t line;
  const char *file;
  CVar *return_slot;
  CScope *file_scope;       /* set by c99_parse; lowering walks it for globals */
  CAnnotation *annotations; /* declared-type markers in source order */
  int declared_public;      /* zxv_declared_public seen in the module initializer */
};

void c99_frontend(C99 *c);
unsigned c99_scalar(C99 *, const char *, size_t, size_t *);
void c99_lex(C99 *c, const char *path, const char *text, size_t length);
_Noreturn void c99_error(C99 *c, size_t line, const char *file, const char *format,
                         ...);
void c99_preprocess(C99 *c);
CType *c99_new_type(C99 *c, int kind);
CType *c99_int_type(int kind);
int c99_is_complex(CType *);
int c99_is_integer(CType *t);
int c99_is_wide_integer(CType *t);
int c99_number_token(CTok *t);
int c99_is_arithmetic(CType *t);
int c99_is_scalar(CType *t);
size_t c99_width(CType *t);
size_t c99_align(CType *t);
size_t c99_sizeof(C99 *c, CType *t);
void c99_complete_record(C99 *c, CRecord *record);
CType *c99_promote(C99 *c, CType *t);
CType *c99_usual(C99 *c, CType *a, CType *b);
int c99_compatible_type(CType *left, CType *right, int same_unit);
CExpr *c99_string_initializer(CType *type, CExpr *init);
void c99_parse(C99 *c);
void c99_prepare(C99 *c);
void c99_lower(C99 *c);
Type *c99_host_type(Frontend *f, CType *t);

#endif
