#include "frontend.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  Frontend *frontend;
  SourceModule *module;
  Scope *scope;
  char *data;
  size_t length, capacity;
} Text;

static void append(Text *t, const char *s) {
  size_t n = strlen(s);
  if (n > SIZE_MAX - t->length - 1) {
    zx_error("type size overflow");
  }
  if (t->length + n + 1 > t->capacity) {
    t->capacity = (t->length + n + 1) * 2;
    t->data = realloc(t->data, t->capacity);
    if (!t->data) {
      zx_error("out of memory");
    }
  }
  memcpy(t->data + t->length, s, n + 1);
  t->length += n;
}

static void quote(Text *out, const char *s) {
  append(out, "\"");
  for (; *s; s++) {
    unsigned char c = *s;
    if (c == '"' || c == '\\') {
      char text[] = {'\\', c, 0};
      append(out, text);
    } else if (c < 32) {
      char text[7];
      snprintf(text, sizeof text, "\\u%04x", c);
      append(out, text);
    } else {
      char text[] = {c, 0};
      append(out, text);
    }
  }
  append(out, "\"");
}

static void signature(Text *, Type *, Node *, Type **, size_t);

/* Keep type parameters in the public signature so a consumer of a locked
 * module gets the same contextual callback types as a source import. */
static void parameters(Text *out, Node *decl, Type **seen, size_t depth) {
  if (!decl || !decl->type_parameters) {
    return;
  }
  Frontend *f = out->frontend;
  out->scope = frontend_scope(f, decl->scope ? decl->scope : out->scope, decl);
  frontend_declare_type_parameters(f, out->scope, decl);
  append(out, "<");
  for (Node *p = decl->type_parameters; p; p = p->next) {
    if (p != decl->type_parameters) {
      append(out, ", ");
    }
    append(out, p->text);
    if (p->annotation) {
      append(out, " extends ");
      signature(out, frontend_type(f, out->scope, p->annotation), decl, seen, depth);
    }
    if (p->a) {
      append(out, " = ");
      signature(out, frontend_type(f, out->scope, p->a), decl, seen, depth);
    }
  }
  append(out, ">");
}

/* Structural signatures can refer back to a named type from another module.
 * Carry its definition privately in the entry's declaration file. */
static const char *recursive_name(Text *out, Type *type, Node *decl) {
  SourceModule *module = out->module;
  if ((decl->source == &module->source && (decl->flags & F_EXPORT)) ||
      module != out->frontend->entry) {
    return decl->text;
  }
  Scope *exports = module->type_exports;
  for (Symbol *s = exports ? exports->symbols : NULL; s; s = s->next) {
    if (frontend_resolve(s)->declaration == decl) {
      return s->name;
    }
  }
  Frontend *f = out->frontend;
  if (!module->signature_types) {
    module->signature_types = frontend_scope(f, NULL, NULL);
  }
  Scope *types = module->signature_types;
  size_t index = 0;
  for (Symbol *s = types->symbols; s; s = s->next) {
    if (s->declaration == decl) {
      return s->name;
    }
    index++;
  }
  char *name = source_alloc(&f->arena, 48);
  do {
    snprintf(name, 48, "__ZiranType%zu", index++);
  } while (frontend_find(module->scope, name, 1) ||
           (exports && frontend_find(exports, name, 1)) ||
           frontend_find(types, name, 1));
  frontend_declare(f, types, name, decl, 1)->type = type;
  return name;
}

static void signature(Text *out, Type *t, Node *node, Type **seen, size_t depth) {
  if (!t) {
    append(out, "unknown");
    return;
  }
  t = frontend_expand_application(out->frontend, t);
  /* A recursive application retains its own argument scope. A member may
   * change or permute the outer arguments, as in Pair<B, A>. */
  Node *application = t->scope ? t->scope->owner : NULL;
  if (depth && application && application->symbol && application->type_parameters &&
      (application->kind == N_INTERFACE || application->kind == N_TYPE)) {
    if (depth == 128) {
      source_error(node->source, node->start, "public type nesting too deep");
    }
    seen[depth++] = t;
    append(out, recursive_name(out, t, application));
    append(out, "<");
    for (Node *p = application->type_parameters; p; p = p->next) {
      if (p != application->type_parameters) {
        append(out, ", ");
      }
      signature(out, frontend_find(t->scope, p->text, 1)->type, node, seen, depth);
    }
    append(out, ">");
    return;
  }
  Node *decl = t->syntax;
  int class_shape =
      decl && decl->kind == N_TYPE_OBJECT && (decl->flags & F_CLASS) && decl->symbol;
  if (class_shape) {
    decl = decl->symbol->declaration;
  }
  int named = decl && (decl->kind == N_INTERFACE || decl->kind == N_TYPE) &&
              !decl->type_parameters &&
              ((decl->flags & F_EXPORT) || decl->source != &out->module->source);
  /* An inherited member can refer back to its declaring class or interface
   * through an array, a nullable parent or a callback. Close the cycle at
   * the named object before re-entering the anonymous member type. */
  if (depth && t->kind == ZX_OBJECT && named &&
      (class_shape || decl->kind == N_INTERFACE)) {
    for (Symbol *property = t->properties; property; property = property->next) {
      for (size_t i = 0; i < depth; i++) {
        if (property->type == seen[i]) {
          append(out, recursive_name(out, t, decl));
          return;
        }
      }
    }
  }
  for (size_t i = 0; i < depth; i++) {
    if (seen[i] == t) {
      /* A named recursive edge can refer to the declaration exported alongside
       * the value. Keep the outer definition structural for all consumers. */
      if (named) {
        append(out, recursive_name(out, t, decl));
        return;
      }
      source_error(node->source, node->start,
                   "recursive public type needs an exported interface or alias");
    }
  }
  if (depth == 128) {
    source_error(node->source, node->start, "public type nesting too deep");
  }
  seen[depth++] = t;
  if (t->library_name || t->kind == TYPE_BIGINT) {
    append(out, t->library_name ? t->library_name : "bigint");
    return;
  }
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    Symbol *param = frontend_find(out->scope, t->syntax->text, 1);
    if (param && param->declaration == t->syntax) {
      append(out, param->name);
      return;
    }
  }
  if (t->numeric_view && t->name) {
    append(out, t->name);
    return;
  }
  if (t->kind == ZX_OBJECT && t->collection_arguments) {
    append(out, t->name);
    append(out, "<");
    signature(out, t->collection_arguments[0], node, seen, depth);
    if (t->collection_arguments[1]) {
      append(out, ", ");
      signature(out, t->collection_arguments[1], node, seen, depth);
    }
    append(out, ">");
    return;
  }
  if (t->kind == TYPE_PROMISE) {
    append(out, "Promise<");
    signature(out, t->element, node, seen, depth);
    append(out, ">");
    return;
  }
  if (t->kind == TYPE_NEVER) {
    append(out, "never");
    return;
  }
  if (t->kind == TYPE_SYMBOL || t->kind == TYPE_NON_PRIMITIVE) {
    append(out, t->kind == TYPE_SYMBOL ? "symbol" : "object");
    return;
  }
  if (t->kind == TYPE_ANY) {
    append(out, "any");
    return;
  }
  if (t->kind == TYPE_ELEMENT) {
    append(out, "import(\"ziran\").Element");
    return;
  }
  if (t->kind == TYPE_LITERAL) {
    if (t->element->kind == ZX_STRING) {
      quote(out, t->name);
    } else {
      append(out, t->name);
    }
    return;
  }
  if (t->kind == TYPE_UNION) {
    // Arrays of records produce a left-associated union. Its width is
    // independent of the nesting limit for exported object properties.
    size_t count = 1;
    Type *slow = t;
    for (Type *part = t; part->kind == TYPE_UNION;) {
      part = part->element;
      if (++count % 2) {
        slow = slow->element;
      }
      if (slow == part) {
        source_error(node->source, node->start,
                     "recursive public union needs a named branch");
      }
    }
    Type *pair[2];
    Type **members = count == 2
                         ? pair
                         : source_alloc(&out->frontend->arena, count * sizeof *members);
    for (size_t i = count - 1; i; i--) {
      members[i] = t->result;
      t = t->element;
    }
    members[0] = t;
    for (size_t i = 0; i < count; i++) {
      if (i) {
        append(out, " | ");
      }
      int function = members[i]->kind == ZX_FUNCTION;
      if (function) {
        append(out, "(");
      }
      signature(out, members[i], node, seen, depth);
      if (function) {
        append(out, ")");
      }
    }
    return;
  }
  if (t->kind == ZX_ARRAY && t->syntax && t->syntax->kind == N_TYPE_TUPLE) {
    append(out, "[");
    for (Node *item = t->syntax->items; item; item = item->next) {
      if (item != t->syntax->items) {
        append(out, ", ");
      }
      signature(out, item->type, node, seen, depth);
    }
    append(out, "]");
    return;
  }
  if (t->kind == ZX_ARRAY) {
    append(out, "Array<");
    signature(out, t->element, node, seen, depth);
    append(out, ">");
    if (!t->properties || t->numeric_view || t->name) {
      return;
    }
    append(out, " & ");
  }
  if (t->kind == ZX_OBJECT || t->kind == ZX_ARRAY) {
    append(out, "{ ");
    for (Symbol *p = t->properties; p; p = p->next) {
      quote(out, p->name);
      append(out, p->optional ? "?: " : ": ");
      signature(out, p->type, node, seen, depth);
      append(out, "; ");
    }
    if (t->kind == ZX_OBJECT && t->element) {
      append(out, "[key: string]: ");
      signature(out, t->element, node, seen, depth);
      append(out, "; ");
    }
    append(out, "}");
    return;
  }
  if (t->kind == ZX_FUNCTION) {
    Symbol *members =
        t->properties && t->properties->declaration ? t->properties : NULL;
    int overloaded = t->next != NULL || members != NULL;
    if (overloaded) {
      append(out, "{ ");
    }
    for (; t; t = t->next) {
      Scope *scope = out->scope;
      if (t->constructor) {
        append(out, "new ");
      }
      parameters(out, t->syntax, seen, depth);
      append(out, "(");
      for (size_t i = 0; i < t->arity; i++) {
        char name[32];
        int rest = t->rest && i + 1 == t->arity;
        snprintf(name, sizeof name, "%s%sarg%zu%s: ", i ? ", " : "", rest ? "..." : "",
                 i, !rest && i >= t->required ? "?" : "");
        append(out, name);
        if (rest) {
          append(out, "Array<");
        }
        signature(out, t->parameters[i], node, seen, depth);
        if (rest) {
          append(out, ">");
        }
      }
      append(out, overloaded ? "): " : ") => ");
      if (t->predicate || t->assertion) {
        char name[32];
        snprintf(name, sizeof name, "%sarg%zu", t->assertion ? "asserts " : "",
                 t->predicate_parameter);
        append(out, name);
        if (t->predicate) {
          append(out, " is ");
          signature(out, t->predicate, node, seen, depth);
        }
      } else {
        signature(out, t->result, node, seen, depth);
      }
      out->scope = scope;
      if (overloaded) {
        append(out, "; ");
      }
    }
    if (overloaded) {
      for (Symbol *p = members; p; p = p->next) {
        quote(out, p->name);
        append(out, p->optional ? "?: " : ": ");
        signature(out, p->type, node, seen, depth);
        append(out, "; ");
      }
      append(out, "}");
    }
    return;
  }
  if (t->kind == ZX_VOID && t->name) {
    append(out, t->name);
    return;
  }
  static const char *names[] = {"void",      "number", "boolean",  "string",
                                "unknown[]", "object", "Function", "null"};
  append(out, t->kind <= ZX_NULL ? names[t->kind] : "unknown");
}

void frontend_type_declarations(Frontend *f, SourceModule *m, FILE *out) {
  Scope *scopes[] = {m->scope, m->type_exports};
  for (size_t i = 0; i < 2; i++) {
    for (Symbol *s = scopes[i] ? scopes[i]->symbols : NULL; s; s = s->next) {
      if (!s->is_type || (!i && !(s->declaration->flags & F_EXPORT))) {
        continue;
      }
      Node *declaration = frontend_resolve(s)->declaration;
      Text text = {.frontend = f, .module = m, .scope = m->scope};
      Type *seen[128];
      parameters(&text, declaration, seen, 0);
      append(&text, " = ");
      signature(&text, frontend_symbol_type(f, s), declaration, seen, 0);
      fprintf(out, "export type %s%s;\n", s->name, text.data);
      free(text.data);
    }
  }
  /* Serializing one imported alias can discover another recursive edge. */
  Symbol *done = NULL;
  while (m->signature_types && m->signature_types->symbols != done) {
    Symbol *head = m->signature_types->symbols;
    for (Symbol *s = head; s != done; s = s->next) {
      Text text = {.frontend = f, .module = m, .scope = m->scope};
      Type *seen[128];
      Node *decl = s->declaration;
      parameters(&text, decl, seen, 0);
      append(&text, " = ");
      Type *body =
          decl->type_parameters ? frontend_symbol_type(f, decl->symbol) : s->type;
      signature(&text, body, decl, seen, 0);
      fprintf(out, "type %s%s;\n", s->name, text.data);
      free(text.data);
    }
    done = head;
  }
}

void frontend_exports(Frontend *f, SourceModule *m) {
  ZxModule *module = &f->runtime->program.modules[m->index];
  for (Symbol *s = m->scope->symbols; s; s = s->next) {
    if (s->is_type) {
      continue;
    }
    Node *n = s->declaration;
    int exported = n->flags & F_EXPORT;
    if (n->kind == N_EXPORT) {
      exported = 1;
    }
    if ((n->flags & F_DEFAULT) && strcmp(s->name, "default")) {
      exported = 0;
    }
    if (!exported) {
      continue;
    }
    Symbol *target = frontend_resolve(s);
    uint32_t slot = target->slot;
    if (target->module != m) {
      if (!m->script || !target->module || !target->module->script) {
        source_error(n->source, n->start,
                     "export aliases must refer to local bindings");
      }
      // The document linker exposes the imported live binding in this slot.
      s->module = m;
      s->slot = slot = module->slots++;
    }
    Type *type = frontend_symbol_type(f, target);
    int kind = frontend_kind(type);
    // JavaScript exports can change representation at run time. ZX already
    // encodes dynamically typed slots as TYPE_UNKNOWN.
    if (kind == TYPE_UNKNOWN && !frontend_javascript(m)) {
      source_error(n->source, n->start,
                   "exported values require a concrete supported type");
    }
    Text text = {.frontend = f, .module = m, .scope = m->scope};
    Type *seen[128];
    signature(&text, type, n, seen, 0);
    module->exports =
        realloc(module->exports, (module->export_count + 1) * sizeof *module->exports);
    if (!module->exports) {
      zx_error("out of memory");
    }
    module->exports[module->export_count++] =
        (ZxExport){frontend_name(f, s->name), slot, frontend_name(f, text.data), kind};
    free(text.data);
  }
}
