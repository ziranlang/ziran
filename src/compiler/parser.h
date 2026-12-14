#ifndef ZIRAN_PARSER_H
#define ZIRAN_PARSER_H
#include "source.h"

typedef struct {
  Lexer lex;
  struct CoverInitializer *cover_initializers;
  unsigned depth, for_head_depth;
  int ambient, class_depth, derived, computed_name, namespace_body, async_body;
  unsigned function_depth;
  int website, script_literal;
  Node *labels, *generator;
  Node *local_classes, *constructor, *home;
  Node *synthetic_imports;
  struct PrivateSlot *private_slots;
  /* Early-error context: module strictness, the statement stack for
   * top-level-only declarations, single-statement bodies and static
   * blocks with their own reserved words. */
  int strict, module, pending_single, single_statement, static_block, nested_statement;
  unsigned statement_depth, loop_depth, switch_depth, jump_depth;
} Parser;

Node *parse_class_factory(Node *);
void parse_infer_class_name(Node *left, Node *rhs);
int parse_assignment_operator(const char *);
int parse_precedence(const char *);
Node *parse_expression(Parser *, int);
Node *parse_statement(Parser *);
Node *parse_function_literal(Source *, Node *parameters, unsigned flags);
Node *parse_type(Parser *);
Node *parse_type_parameters(Parser *);
Node *parse_parameters(Parser *, int allow_rest);
Node *parse_constructor_parameters(Parser *);
Node *parse_pattern(Parser *);
Node *parse_jsx(Parser *);
const char *parse_name(Parser *);
void parse_binding_name(Parser *);
void parse_strict_identifier(Parser *);
const char *parse_property_name(Parser *);
void parse_semicolon(Parser *);
void parse_member_name(Parser *, Node *);
void signature_parameters(Node *);
void parse_append(Node **, Node **, Node *);
#endif
