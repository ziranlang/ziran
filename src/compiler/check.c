#include "check.h"
#include <string.h>

void check_binding(Check *, Node *);
void check_iteration(Check *, Node *);

int check_tracks_assignment(const Node *decl) {
  return decl && !(decl->flags & (F_AMBIENT | F_DEFINITE)) &&
         ((decl->flags & F_VAR) ||
          (decl->kind == N_BIND && !decl->b && decl->annotation));
}

/* Assignment flow may turn an uninitialized read into an error type. A
 * switch can still compare the declared types and report a disjoint case. */
static Type *switch_type(Check *c, Node *n, Type *context) {
  Type *type = check_expression(c, n, context);
  if (type->kind == TYPE_ANY && n->kind == N_NAME && n->symbol &&
      n->symbol->declaration && n->symbol->declaration->annotation &&
      check_tracks_assignment(n->symbol->declaration)) {
    return frontend_symbol_type(c->frontend, n->symbol);
  }
  return type;
}

/* A case can match if any pair of union constituents is comparable. */
static int case_overlaps(Type *subject, Type *test) {
  if (subject->syntax && subject->syntax->kind == N_TYPE_PARAMETER &&
      subject->element) {
    return case_overlaps(subject->element, test);
  }
  if (test->syntax && test->syntax->kind == N_TYPE_PARAMETER && test->element) {
    return case_overlaps(subject, test->element);
  }
  if (subject->kind == TYPE_UNION) {
    return case_overlaps(subject->element, test) ||
           case_overlaps(subject->result, test);
  }
  if (test->kind == TYPE_UNION) {
    return case_overlaps(subject, test->element) ||
           case_overlaps(subject, test->result);
  }
  return check_assignable(subject, test, 0) || check_assignable(test, subject, 0);
}

static int inferred_local(Node *decl) {
  return decl && decl->kind == N_BIND && !decl->b && !decl->annotation &&
         !(decl->flags & (F_VAR | F_CONST | F_AMBIENT)) && decl->a &&
         decl->a->kind == N_NAME && decl->a->symbol && decl->a->symbol->type &&
         decl->a->symbol->type->kind == TYPE_UNKNOWN;
}

// A binding already joined here wins over older writes, including a
// write in finally. A narrowing before entry can be superseded by both arms.
static int already_joined(Check *c, Narrow *base, Node *name) {
  for (Narrow *v = c->flow; v && v != base; v = v->next) {
    if (v->expression->kind == N_NAME &&
        frontend_resolve(v->expression->symbol) == frontend_resolve(name->symbol)) {
      return 1;
    }
  }
  return 0;
}

// Keep new assignments only when they hold on every continuing path.
// Walk newest first so each binding gets its final type at the join.
void check_join_assignments(Check *c, Narrow *base, Check *first, Narrow *entry,
                            Check *other) {
  for (Narrow *v = first->flow; v && v != entry; v = v->next) {
    Node *name = v->expression;
    if (name->kind != N_NAME || !name->symbol || already_joined(c, base, name)) {
      continue;
    }
    Node *decl = name->symbol->declaration;
    if (!check_tracks_assignment(decl) && !inferred_local(decl) &&
        (!other || !decl || (decl->kind != N_BIND && decl->kind != N_PARAM))) {
      continue;
    }
    if (!other) {
      check_remember(c, name, v->type);
      c->flow->assigned = v->assigned;
      c->flow->written = v->written;
    } else {
      Type *alternate = check_known(other, name);
      if (alternate) {
        Type *joined = check_flow_union(c->frontend, v->type, alternate);
        Type *declared = name->symbol->type;
        if (declared && declared->kind == TYPE_UNKNOWN && !declared->syntax &&
            joined->kind == TYPE_UNION && check_assignable(declared, joined, 0)) {
          joined = declared;
        }
        check_remember(c, name, joined);
        c->flow->assigned = v->assigned && check_assigned(other, name);
        c->flow->written = v->written;
      }
    }
  }
}

/* Merge paths reaching the same loop break or immediate function return.
 * A throw does not reach either continuation. */
void check_record_exit(Check *c, BreakTarget *target) {
  if (target->collect && target->reached) {
    Check joined = *c, previous = *c;
    joined.flow = target->entry;
    previous.flow = target->flow;
    check_join_flow(&joined, &previous, c);
    target->flow = joined.flow;
  } else {
    target->flow = c->flow;
  }
  target->reached = 1;
}

/* A path may not execute at all. Merge the element types established by
 * writes on that path with the incoming array, leaving ordinary
 * definite-assignment facts unchanged. */
static void join_array_writes(Check *c, Check *body, Narrow *base) {
  for (Narrow *v = body->flow; v && v != base; v = v->next) {
    Node *name = v->expression;
    if (name->kind != N_NAME || v->type->kind != ZX_ARRAY || !v->type->syntax ||
        v->type->syntax->kind != N_ARRAY || already_joined(c, base, name)) {
      continue;
    }
    Type *before = check_known(c, name);
    if (before && before->syntax == v->type->syntax) {
      check_assign(c, name, check_union(c->frontend, before, v->type));
    }
  }
}

// A finally block can observe a local before initialization or after any
// completed assignment in try or catch. Keep this flow local to finally.
static void finally_locals(Check *finish, Narrow *base, Check *branch) {
  for (Narrow *v = branch->flow; v && v != base; v = v->next) {
    Node *name = v->expression;
    if (name->kind != N_NAME || !name->symbol) {
      continue;
    }
    Node *decl = name->symbol->declaration;
    if (inferred_local(decl)) {
      Type *prior = check_known(finish, name);
      if (prior && prior != v->type) {
        check_remember(finish, name, check_union(finish->frontend, prior, v->type));
      }
    }
  }
}

/* The lowered body returns a record of resume methods. The iterator method
 * is implicit and returns that same record. When a declaration specifies both
 * protocols, its next() must also satisfy the iterator produced by the method. */
static void check_generator_return(Frontend *f, Node *fn, Type *value, Type *expected) {
  Node *at = fn->annotation;
  if (expected->kind == ZX_VOID && !expected->name) {
    source_diagnostic(at->source, at->start,
                      "TS2505: A generator cannot have a 'void' type annotation.");
    return;
  }
  const char *key =
      (fn->a->flags & F_ASYNC) ? "[Symbol.asyncIterator]" : "[Symbol.iterator]";
  Type *method = check_property(f, expected, key);
  if (method && method->kind == ZX_FUNCTION && value->kind == ZX_OBJECT) {
    Type *next = check_property(f, expected, "next");
    Type *iter_next = check_property(f, method->result, "next");
    if (next && iter_next && !check_assignable(iter_next, next, 0)) {
      source_diagnostic(
          at->source, at->start,
          "TS2322: Generator and iterable have incompatible next methods.");
      return;
    }
    Symbol *self = source_alloc(&f->arena, sizeof *self);
    self->name = key;
    self->type = frontend_primitive(f, ZX_FUNCTION);
    self->type->result = value;
    self->next = value->properties;
    value->properties = self;
  }
  require_type(at, value, expected);
}

int check_statement(Check *c, Node *n) {
  if (!n) {
    return 0;
  }
  Scope *previous = c->scope;
  if (n->scope) {
    c->scope = n->scope;
  }
  int terminal = 0;
  /* A statement label names a break target; loops and continue statements
   * also resolve labels that name an enclosing iteration. */
  CheckLabel label = {.name = n->text, .loopish = 0, .next = c->labels};
  int labeled = 0;
  if (n->text && (n->kind == N_BLOCK || n->kind == N_FOR || n->kind == N_FOR_IN ||
                  n->kind == N_FOR_OF || n->kind == N_WHILE || n->kind == N_DO ||
                  n->kind == N_SWITCH)) {
    label.loopish = n->kind != N_BLOCK;
    c->labels = &label;
    labeled = 1;
  }
  switch (n->kind) {
  case N_BLOCK: {
    int implicit_this = c->implicit_this;
    if (n->declaring_class) {
      /* A lowered static initializer has its own class receiver. */
      c->implicit_this = 0;
    }
    // Signatures are hoisted; captured const initializers need their checked
    // types before deferred bodies are checked. Do not inherit later flow.
    Check declarations = *c;
    for (Node *item = n->items; item; item = item->next) {
      if (item->kind == N_FUNCTION && item->annotation && item->type_parameters) {
        check_expression(&declarations, item, NULL);
      } else if (item->kind != N_FUNCTION && item->kind != N_TYPE) {
        terminal |= check_statement(c, item);
      }
    }
    for (Node *item = n->items; item; item = item->next) {
      if (item->kind == N_FUNCTION) {
        check_expression(&declarations, item, NULL);
      } else if (item->kind == N_TYPE) {
        // Earlier uses resolve aliases on demand. Checking unused aliases
        // here lets typeof see the checked results of preceding functions.
        check_statement(&declarations, item);
      }
    }
    c->implicit_this = implicit_this;
    break;
  }
  case N_VARIABLES:
    for (Node *b = n->items; b; b = b->next) {
      check_binding(c, b);
    }
    /* Enum member values carry their declaration's identity even when
     * the enclosing enum is never used in a type annotation. */
    if (n->next && n->next->kind == N_TYPE && (n->next->flags & F_ENUM) &&
        n->next->symbol) {
      frontend_symbol_type(c->frontend, n->next->symbol);
    }
    break;
  case N_EXPR: {
    Type *result = check_expression(c, n->a, NULL);
    if (n->flags & F_NAMESPACE) {
      Type *target = frontend_symbol_type(c->frontend, n->a->items->symbol);
      target->properties = result->properties;
    }
    check_assertion(c, n->a);
    break;
  }
  case N_RETURN: {
    Type *expected = c->expected_result;
    if (c->in_async && expected && expected->kind == TYPE_PROMISE) {
      expected = expected->element;
    }
    size_t before = c->frontend->arena.diagnostic_count;
    Type *value = !n->a && expected && expected->kind != ZX_VOID
                      ? frontend_undefined(c->frontend)
                      : check_expression(c, n->a, expected);
    /* Recovery at a use site must not erase the inferred return signature. */
    if (n->a && (n->a->flags & F_UNASSIGNED_READ) && n->a->symbol &&
        value->kind == TYPE_ANY) {
      value = frontend_symbol_type(c->frontend, n->a->symbol);
    }
    Type *returned =
        c->in_async && value->kind == TYPE_PROMISE ? value->element : value;
    Node *fn = c->scope ? c->scope->owner : NULL;
    Scope *function = c->scope;
    while (function && (!function->owner || function->owner->kind != N_FUNCTION)) {
      function = function->parent;
    }
    /* Contextual block returns contribute to the inferred signature. Only a
     * declared result is checked at each return statement. */
    int constructor = function && (function->owner->flags & F_CLASS);
    if (expected && fn && fn->kind == N_FUNCTION && (fn->flags & F_GENERATOR) &&
        fn->annotation && before == c->frontend->arena.diagnostic_count) {
      check_generator_return(c->frontend, fn, returned, expected);
    } else if (expected && function && (constructor || function->owner->annotation) &&
               expected->kind != ZX_VOID && !(constructor && !n->a) &&
               (before == c->frontend->arena.diagnostic_count ||
                (n->a && n->a->kind == N_BINARY)) &&
               !check_assignable(returned, expected, 0)) {
      if (n->a && n->a->kind == N_CONDITIONAL && !c->in_async) {
        require_type(n->a->b, n->a->b->type, expected);
        require_type(n->a->c, n->a->c->type, expected);
      } else {
        require_type(n, returned, expected);
      }
    }
    if (n->a && expected && expected->kind != ZX_VOID) {
      /* A constructor return must also be compatible with the instance.
       * The diagnostic belongs to the source return, not the class factory. */
      if (constructor && !check_assignable(returned, expected, 0)) {
        source_diagnostic(n->source, n->start,
                          "TS2409: Return type of constructor signature must be "
                          "assignable to the instance type of the class.");
      }
    }
    if (c->returns && !c->unreachable) {
      check_record_exit(c, c->returns);
    }
    c->result = check_union(c->frontend, c->result, returned);
    terminal = 1;
    break;
  }
  case N_IF: {
    check_statement_condition(c, n, n->a);
    Check yes = *c, no = *c;
    if (n->a->kind == N_BOOL) {
      yes.unreachable |= !n->a->number;
      no.unreachable |= !!n->a->number;
    }
    check_narrow(&yes, n->a, 1);
    check_narrow(&no, n->a, 0);
    int a = check_statement(&yes, n->b), b = n->c ? check_statement(&no, n->c) : 0;
    c->result = check_union(c->frontend, yes.result, no.result);
    if (a && !b) {
      c->flow = no.flow;
    } else if (b && !a) {
      c->flow = yes.flow;
    } else if (!a && !b) {
      // An implicit else can narrow a binding just as a write in the body can.
      Narrow *base = c->flow;
      check_join_assignments(c, base, &yes, base, &no);
      check_join_writes(c, base, &yes, &no);
      /* An array may acquire its first element only in the else arm. */
      join_array_writes(c, &no, base);
    }
    terminal = a && b;
    break;
  }
  case N_SWITCH: {
    Type *subject = switch_type(c, n->a, NULL);
    BreakTarget exits = {0};
    int has_default = 0, terminated = 1;
    Check branch = *c;
    branch.scope = n->b->scope;
    branch.break_target = &exits;
    Check declarations = branch, remaining = branch;
    for (Node *item = n->b->items; item; item = item->next) {
      if (item->kind == N_CASE) {
        Check fallthrough = branch;
        branch.flow = c->flow;
        if (item->a) {
          Type *test = switch_type(&branch, item->a, subject);
          if (!case_overlaps(subject, test)) {
            source_range_diagnostic(
                item->source, item->name_start ? item->name_start : item->a->start,
                item->end, "TS2678: case expression is not comparable to switch value");
          }
          Node match = {.kind = N_BINARY, .text = "===", .a = n->a, .b = item->a};
          check_narrow(&branch, &match, 1);
          check_narrow(&remaining, &match, 0);
        } else {
          branch.flow = remaining.flow;
          has_default = 1;
        }
        /* A label admits both a direct match and any path that continued
         * from the previous clause, including writes made on that path. */
        if (!terminated) {
          Check direct = branch;
          branch.flow = c->flow;
          check_join_flow(&branch, &direct, &fallthrough);
        }
        terminated = 0;
      } else if (item->kind != N_FUNCTION) {
        terminated |= check_statement(&branch, item);
      }
    }
    for (Node *item = n->b->items; item; item = item->next) {
      if (item->kind == N_FUNCTION) {
        check_expression(&declarations, item, NULL);
      }
    }
    c->result = check_union(c->frontend, c->result, branch.result);
    if (!has_default && terminated && !exits.reached) {
      c->flow = remaining.flow;
    }
    terminal = has_default && terminated && !exits.reached;
    break;
  }
  case N_DO: {
    Check body = *c;
    body.in_loop++;
    BreakTarget exits = {0};
    body.break_target = &exits;
    check_statement(&body, n->b);
    terminal = !exits.reached && n->a->kind == N_BOOL && n->a->number;
    check_statement_condition(&body, n, n->a);
    join_array_writes(c, &body, c->flow);
    c->result = check_union(c->frontend, c->result, body.result);
    break;
  }
  case N_FOR_OF:
  case N_FOR_IN: {
    Check body = *c;
    body.in_loop++;
    body.break_target = NULL;
    check_iteration(&body, n);
    check_statement(&body, n->d);
    join_array_writes(c, &body, c->flow);
    c->result = check_union(c->frontend, c->result, body.result);
    break;
  }
  case N_WHILE:
  case N_FOR: {
    Check body = *c;
    BreakTarget exits = {0};
    body.in_loop++;
    body.break_target = &exits;
    if (n->kind == N_FOR && n->a) {
      if (n->a->kind == N_VARIABLES) {
        check_statement(&body, n->a);
      } else {
        check_expression(&body, n->a, NULL);
      }
      /* The initializer executes even when the loop body never runs. */
      c->flow = body.flow;
    }
    exits.collect = 1;
    exits.entry = c->flow;
    Node *condition = n->kind == N_FOR ? n->b : n->a;
    Check done = body;
    if (condition) {
      check_statement_condition(&body, n, condition);
      done.flow = body.flow;
      check_narrow(&done, condition, 0);
      check_narrow(&body, condition, 1);
      if (condition->kind == N_BOOL && !condition->number) {
        body.unreachable = 1;
      }
    }
    check_statement(&body, n->kind == N_FOR ? n->d : n->b);
    int forever = !condition || (condition->kind == N_BOOL && condition->number);
    terminal = forever && !exits.reached;
    Check breaks = *c;
    breaks.flow = exits.flow;
    if (!forever) {
      check_join_assignments(c, exits.entry, &done, exits.entry,
                             exits.reached ? &breaks : NULL);
    } else if (exits.reached) {
      check_join_assignments(c, exits.entry, &breaks, exits.entry, NULL);
    }
    if (n->kind == N_FOR && n->c) {
      check_expression(&body, n->c, NULL);
    }
    join_array_writes(c, &body, exits.entry);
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
    if (n->b && (n->b->kind == N_OBJECT || n->b->kind == N_ARRAY)) {
      /* The thrown value is unknown before destructuring. An explicit any
       * permits dynamic reads. An invalid annotation was diagnosed at parse time. */
      Node *annotation = n->b->annotation;
      int unknown =
          !annotation || (annotation->text && !strcmp(annotation->text, "unknown"));
      catch_branch.scope = n->b->scope;
      check_pattern(&catch_branch, n->b,
                    frontend_primitive(c->frontend, unknown ? TYPE_UNKNOWN : TYPE_ANY),
                    1);
    }
    int handled = n->c ? check_statement(&catch_branch, n->c) : 0;
    if (n->d) {
      finally_locals(&finish, c->flow, &body);
      finally_locals(&finish, c->flow, &catch_branch);
    }
    Narrow *finish_base = finish.flow;
    int finalized = n->d ? check_statement(&finish, n->d) : 0;
    c->result = check_union(c->frontend, body.result, catch_branch.result);
    c->result = check_union(c->frontend, c->result, finish.result);
    // Finally also runs on exceptional exits, so check it from the entry
    // flow. Its assignments take precedence on every normal exit.
    Narrow *base = c->flow;
    check_join_assignments(c, base, &finish, finish_base, NULL);
    if (!caught) {
      check_join_assignments(c, base, &body, base,
                             n->c && !handled ? &catch_branch : NULL);
    } else if (n->c && !handled) {
      check_join_assignments(c, base, &catch_branch, base, NULL);
    }
    terminal = finalized || (caught && (!n->c || handled));
    break;
  }
  case N_BREAK:
  case N_CONTINUE:
    if (n->text) {
      CheckLabel *found = NULL;
      for (CheckLabel *l = c->labels; l; l = l->next) {
        if (!strcmp(l->name, n->text)) {
          found = l;
          break;
        }
      }
      if (!found || (n->kind == N_CONTINUE && !found->loopish)) {
        source_diagnostic(n->source, n->start,
                          "TS1116: A %s statement can only jump to a label of an "
                          "enclosing statement.",
                          n->kind == N_BREAK ? "break" : "continue");
      } else if (n->kind == N_BREAK && !c->unreachable) {
        found->exits = 1;
      }
    } else if (n->kind == N_BREAK && c->break_target) {
      if (!c->unreachable) {
        check_record_exit(c, c->break_target);
      }
    } else if (!c->in_loop) {
      source_diagnostic(n->source, n->start,
                        n->kind == N_BREAK
                            ? "TS1105: A 'break' statement can only be used within an "
                              "enclosing iteration or switch statement."
                            : "TS1104: A 'continue' statement can only be used within "
                              "an enclosing iteration statement.");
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
  case N_EMPTY:
    if ((n->flags & F_OMITTED) && n->text) {
      source_diagnostic(
          n->source, n->start,
          "TS7010: '%s' lacks a return-type annotation and implicitly has an "
          "'any' return type.",
          n->text);
    }
    break;
  case N_IMPORT:
    break;
  default:
    source_error(n->source, n->start, "unsupported statement in type checking");
  }
  if (labeled) {
    c->labels = label.next;
    terminal &= !label.exits;
  }
  c->scope = previous;
  return terminal;
}

int frontend_javascript_source(const Source *source) {
  const char *extension = strrchr(source->path, '.');
  return extension && (!strcmp(extension, ".js") || !strcmp(extension, ".mjs") ||
                       !strcmp(extension, ".jsx") || !strcmp(extension, ".py"));
}

int frontend_javascript(SourceModule *module) {
  return !(module->tree->flags & F_WEB_SCRIPT) &&
         frontend_javascript_source(&module->source);
}

void frontend_check(Frontend *f, SourceModule *module) {
  /* A JavaScript module uses dynamic values. Binding still resolves lexical
   * names and lowering infers the representations needed for ZX dispatch.
   * Host web scripts have their own synthetic bindings and checking rules. */
  if (frontend_javascript(module)) {
    return;
  }
  Check check = {.frontend = f, .scope = module->scope};
  for (Node *item = module->tree->items; item; item = item->next) {
    if (item->kind == N_IMPORT || item->kind == N_EXPORT || (item->flags & F_EXPORT)) {
      module->scope->external_module = 1;
      check.external_module = 1;
      break;
    }
  }
  /* Resolve forward references on demand. Eagerly walking the reverse
   * symbol list can report errors from later declarations before earlier ones. */
  check_prepare_flow(&check, module->tree);
  f->checking = 1;
  check_statement(&check, module->tree);
  f->checking = 0;
}
