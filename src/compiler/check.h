#ifndef ZIRAN_CHECK_H
#define ZIRAN_CHECK_H
#include "frontend.h"
typedef struct Narrow Narrow;
typedef struct CheckLabel CheckLabel;

struct Narrow {
  Node *expression;
  Type *type;
  Narrow *next;
  int assigned;
};

struct CheckLabel {
  const char *name;
  int loopish, exits;
  CheckLabel *next;
};

typedef struct {
  int reached, collect;
  Narrow *entry, *flow;
} BreakTarget;

typedef struct {
  Frontend *frontend;
  Scope *scope;
  Narrow *flow;
  Node *array_target; /* Receiver of a write or length access. */
  Type *result, *expected_result, *yield_context, *context_only;
  int in_loop, in_async, const_context, unreachable;
  int in_member_name, external_module, implicit_this;
  BreakTarget *break_target;
  CheckLabel *labels;
} Check;

Type *check_expression(Check *, Node *, Type *);
Type *check_binding_default(Frontend *, Scope *, Node *, Node *, Type *);
void check_statement_condition(Check *, Node *, Node *);
void check_callable_condition(Node *, Type *);
int check_optional_descent(Node *);
int check_equality_overlap(Type *, Type *);
int check_tracks_assignment(const Node *);
void check_join_assignments(Check *, Narrow *, Check *, Narrow *, Check *);
void check_join_flow(Check *, Check *, Check *);
int check_statement(Check *, Node *);
int check_disjoint_weak_type(Type *, Type *);
int check_missing_properties(Node *, Type *, Type *);
void require_type(Node *, Type *, Type *);
Type *check_union(Frontend *, Type *, Type *);
Type *check_property(Frontend *, Type *, const char *);
Type *check_context_property(Frontend *, Type *, const char *);
int check_index_signature(Type *, int);
int check_declared_member(Type *, const char *);
Type *check_index(Frontend *, Type *, Type *);
int check_same_class(Node *, Node *);
int check_derives_from(Node *, Node *);
int check_assignable(Type *, Type *, unsigned);
int check_implementation(Type *, Type *);
Type *check_without(Frontend *, Type *, int);
void check_narrow(Check *, Node *, int);
void check_assertion(Check *, Node *);
void check_discriminant(Check *, Node *, Type *, int);
Type *check_object_context(Check *, Node *, Type *);
Type *check_object_spread(Check *, Node *object, Node *entry, Type *result,
                          Type *spread);
void check_object_property(Check *, Type *, Symbol *);
int check_object_overwritten(Frontend *, Node *entry);
void check_remember(Check *, Node *, Type *);
void check_assign(Check *, Node *, Type *);
int check_assigned(Check *, Node *);
Node *check_evolving_literal(Node *);
Type *check_known(Check *, Node *);
#endif
