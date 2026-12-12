#include "check.h"

void check_binding(Check *, Node *);
void check_iteration(Check *, Node *);

int check_statement(Check *c, Node *n) {
  if (!n) {
    return 0;
  }
  Scope *previous = c->scope;
  if (n->scope) {
    c->scope = n->scope;
  }
  int terminal = 0;
  switch (n->kind) {
  case N_BLOCK: {
    // Signatures are hoisted; captured const initializers need their checked
    // types before deferred bodies are checked. Do not inherit later flow.
    Check declarations = *c;
    for (Node *item = n->items; item; item = item->next) {
      if (item->kind != N_FUNCTION) {
        terminal |= check_statement(c, item);
      }
    }
    for (Node *item = n->items; item; item = item->next) {
      if (item->kind == N_FUNCTION) {
        check_expression(&declarations, item, NULL);
      }
    }
    break;
  }
  case N_VARIABLES:
    for (Node *b = n->items; b; b = b->next) {
      check_binding(c, b);
    }
    break;
  case N_EXPR:
    check_expression(c, n->a, NULL);
    check_assertion(c, n->a);
    break;
  case N_RETURN: {
    Type *expected = c->expected_result;
    if (c->in_async && expected && expected->kind == TYPE_PROMISE) {
      expected = expected->element;
    }
    Type *value = check_expression(c, n->a, expected);
    Type *returned =
        c->in_async && value->kind == TYPE_PROMISE ? value->element : value;
    if (expected && expected->kind != ZX_VOID &&
        !check_assignable(returned, expected, 0)) {
      source_error(n->source, n->start,
                   "TS2322: return value is not assignable to the declared result");
    }
    c->result = check_union(c->frontend, c->result, returned);
    terminal = 1;
    break;
  }
  case N_IF: {
    check_expression(c, n->a, NULL);
    Check yes = *c, no = *c;
    check_narrow(&yes, n->a, 1);
    check_narrow(&no, n->a, 0);
    int a = check_statement(&yes, n->b), b = n->c ? check_statement(&no, n->c) : 0;
    c->result = check_union(c->frontend, yes.result, no.result);
    if (a && !b) {
      c->flow = no.flow;
    } else if (b && !a) {
      c->flow = yes.flow;
    }
    terminal = a && b;
    break;
  }
  case N_DO: {
    Check body = *c;
    body.in_loop++;
    check_statement(&body, n->b);
    check_expression(&body, n->a, NULL);
    c->result = check_union(c->frontend, c->result, body.result);
    break;
  }
  case N_FOR_OF:
  case N_FOR_IN: {
    Check body = *c;
    body.in_loop++;
    check_iteration(&body, n);
    check_statement(&body, n->d);
    c->result = check_union(c->frontend, c->result, body.result);
    break;
  }
  case N_WHILE:
  case N_FOR: {
    Check body = *c;
    body.in_loop++;
    if (n->kind == N_FOR && n->a) {
      if (n->a->kind == N_VARIABLES) {
        check_statement(&body, n->a);
      } else {
        check_expression(&body, n->a, NULL);
      }
    }
    Node *condition = n->kind == N_FOR ? n->b : n->a;
    if (condition) {
      check_expression(&body, condition, NULL);
      check_narrow(&body, condition, 1);
    }
    check_statement(&body, n->kind == N_FOR ? n->d : n->b);
    if (n->kind == N_FOR && n->c) {
      check_expression(&body, n->c, NULL);
    }
    c->result = check_union(c->frontend, c->result, body.result);
    break;
  }
  case N_THROW:
    check_expression(c, n->a, NULL);
    terminal = 1;
    break;
  case N_TRY: {
    Check body = *c, catch_branch = *c, finish = *c;
    int caught = check_statement(&body, n->a);
    int handled = n->c ? check_statement(&catch_branch, n->c) : 0;
    int finalized = n->d ? check_statement(&finish, n->d) : 0;
    c->result = check_union(c->frontend, body.result, catch_branch.result);
    c->result = check_union(c->frontend, c->result, finish.result);
    if (n->c) {
      terminal = (handled && finalized) || finalized;
    } else {
      terminal = caught || finalized;
    }
    break;
  }
  case N_BREAK:
  case N_CONTINUE:
    if (!c->in_loop) {
      source_error(n->source, n->start, "loop control requires a loop");
    }
    terminal = 1;
    break;
  case N_EXPORT:
    if (n->flags & F_DEFAULT) {
      Type *t = check_expression(c, n->a, NULL);
      if (n->symbol) {
        n->symbol->type = t;
      }
    }
    break;
  case N_FUNCTION:
    check_expression(c, n, NULL);
    break;
  case N_TYPE:
  case N_INTERFACE:
    frontend_symbol_type(c->frontend, n->symbol);
    break;
  case N_IMPORT:
  case N_EMPTY:
    break;
  default:
    source_error(n->source, n->start, "unsupported statement in type checking");
  }
  c->scope = previous;
  return terminal;
}

void frontend_check(Frontend *f, SourceModule *module) {
  Check check = {.frontend = f, .scope = module->scope};
  for (Symbol *s = module->scope->symbols; s; s = s->next) {
    if (s->is_type || s->declaration->kind == N_FUNCTION) {
      frontend_symbol_type(f, s);
    }
  }
  check_statement(&check, module->tree);
}
