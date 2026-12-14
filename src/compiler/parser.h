#ifndef ZIRAN_PARSER_H
#define ZIRAN_PARSER_H
#include "source.h"

typedef struct {
  Lexer lex;
  unsigned depth, for_head_depth;
  int ambient, class_depth, derived, computed_name, namespace_body, async_body;
  unsigned function_depth;
  int website;
  int dynamic_script;
  Node *labels, *generator;
  Node *local_classes, *constructor, *home;
  Node *synthetic_imports;
  struct PrivateSlot *private_slots;
} Parser;

Node *parse_class_factory(Node *);
void parse_infer_class_name(Node *left, Node *rhs);
int parse_assignment_operator(const char *);
Node *parse_expression(Parser *, int);
Node *parse_statement(Parser *);
Node *parse_generator_literal(Source *, Node *parameters, int async);
Node *parse_type(Parser *);
Node *parse_type_parameters(Parser *);
Node *parse_parameters(Parser *, int allow_rest);
Node *parse_constructor_parameters(Parser *);
Node *parse_pattern(Parser *);
Node *parse_jsx(Parser *);
const char *parse_name(Parser *);
void parse_binding_name(Parser *);
const char *parse_property_name(Parser *);
void parse_semicolon(Parser *);
void parse_member_name(Parser *, Node *);
void signature_parameters(Node *);
void parse_append(Node **, Node **, Node *);
#endif
