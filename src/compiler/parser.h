#ifndef ZIRAN_PARSER_H
#define ZIRAN_PARSER_H
#include "source.h"
#include <string.h>

/* The same ZX operation identifies numeric constants and emitted expressions. */
static inline int binary_id(const char *op) {
  static const char *const ops[] = {
      "+",  "-", "*", "/", "%",  "**", "===", "!==", "<",  "<=", ">",
      ">=", "&", "|", "^", "<<", ">>", ">>>", "in",  "==", "!="};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    if (!strcmp(op, ops[i])) {
      return i;
    }
  }
  return -1;
}

typedef struct {
  Lexer lex;
  struct CoverInitializer *cover_initializers;
  unsigned depth, for_head_depth;
  size_t missing_expression;
  int ambient, class_depth, derived, computed_name, namespace_body, enum_initializer,
      async_body;

  enum { THIS_TYPE_NORMAL, THIS_TYPE_INTERFACE, THIS_TYPE_INVALID } this_type_context;

  unsigned function_depth;
  int website, script_literal, syntax_error, in_with;
  Node *labels, *generator;

  enum { YIELD_BODY, YIELD_PARAMETER, YIELD_FIELD } yield_scope;

  Node *local_classes, *constructor, *home;
  Node *module_body, *synthetic_imports;
  Node *strict_identifiers, *global_augmentations;
  struct PrivateSlot *private_slots;
  /* Early-error context: module strictness, the statement stack for
   * top-level-only declarations, single-statement bodies and static
   * blocks with their own reserved words. */
  int strict, module, pending_single, single_statement, static_block, nested_statement;
  unsigned statement_depth, loop_depth, switch_depth, jump_depth;
} Parser;

Node *parse_class_factory(Node *);
Node *parse_class_receiver(Node *);
void parse_infer_class_name(Node *left, Node *rhs);
int parse_assignment_operator(const char *);
int parse_precedence(const char *);
Node *parse_expression(Parser *, int);
Node *parse_statement(Parser *);
Node *parse_function_literal(Source *, Node *parameters, unsigned flags);
Node *parse_type(Parser *);
Node *parse_binding_type(Parser *, int);
Node *parse_heritage_type(Parser *);
Node *parse_assertion_type(Parser *);
Node *parse_type_parameters(Parser *);
Node *parse_parameters(Parser *, int allow_rest);
Node *parse_constructor_parameters(Parser *);
Node *parse_pattern(Parser *);
Node *parse_jsx(Parser *);
const char *parse_name(Parser *);
int parse_keyword(Lexer *);
void parse_binding_name(Parser *);
void parse_strict_identifier(Parser *);
const char *parse_property_name(Parser *);
void parse_semicolon(Parser *);
void parse_expected(Parser *, const char *);
void parse_pair_computed_accessors(Node *getter, Node *setter);
void parse_member_name(Parser *, Node *);
void signature_parameters(Node *, int function_type);
void parse_check_accessor(Node *fn, size_t name_start, int setter);
void parse_append(Node **, Node **, Node *);
#endif
