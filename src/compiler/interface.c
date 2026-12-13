#include "frontend.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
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

static void signature(Text *out, Type *t, Node *node, Type **seen, size_t depth) {
  if (!t) {
    append(out, "unknown");
    return;
  }
  for (size_t i = 0; i < depth; i++) {
    if (seen[i] == t) {
      /* A named recursive edge can refer to the declaration exported alongside
       * the value. Keep the outer definition structural for all consumers. */
      Node *decl = t->syntax;
      if (decl && decl->kind == N_INTERFACE && (decl->flags & F_EXPORT) &&
          !decl->type_parameters && decl->source == node->source) {
        append(out, decl->text);
        return;
      }
      source_error(node->source, node->start,
                   "recursive public type needs an exported interface");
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
    Type *members[] = {t->element, t->result};
    for (size_t i = 0; i < 2; i++) {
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
    return;
  }
  if (t->kind == ZX_OBJECT) {
    append(out, "{ ");
    for (Symbol *p = t->properties; p; p = p->next) {
      quote(out, p->name);
      append(out, p->optional ? "?: " : ": ");
      signature(out, p->type, node, seen, depth);
      append(out, "; ");
    }
    if (t->element) {
      append(out, "[key: string]: ");
      signature(out, t->element, node, seen, depth);
      append(out, "; ");
    }
    append(out, "}");
    return;
  }
  if (t->kind == ZX_FUNCTION) {
    append(out, "(");
    for (size_t i = 0; i < t->arity; i++) {
      char name[32];
      int rest = t->rest && i + 1 == t->arity;
      snprintf(name, sizeof name, "%s%sarg%zu%s: ", i ? ", " : "", rest ? "..." : "", i,
               !rest && i >= t->required ? "?" : "");
      append(out, name);
      if (rest) {
        append(out, "Array<");
      }
      signature(out, t->parameters[i], node, seen, depth);
      if (rest) {
        append(out, ">");
      }
    }
    append(out, ") => ");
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
      Text text = {0};
      Type *seen[128];
      signature(&text, frontend_symbol_type(f, s), declaration, seen, 0);
      fprintf(out, "export type %s = %s;\n", s->name, text.data);
      free(text.data);
    }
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
    if (target->module != m) {
      source_error(n->source, n->start, "export aliases must refer to local bindings");
    }
    Type *type = frontend_symbol_type(f, target);
    int kind = frontend_kind(type);
    // JavaScript exports can change representation at run time. ZX already
    // encodes dynamically typed slots as TYPE_UNKNOWN.
    if (kind == TYPE_UNKNOWN && !frontend_javascript(m)) {
      source_error(n->source, n->start,
                   "exported values require a concrete supported type");
    }
    Text text = {0};
    Type *seen[128];
    signature(&text, type, n, seen, 0);
    module->exports =
        realloc(module->exports, (module->export_count + 1) * sizeof *module->exports);
    if (!module->exports) {
      zx_error("out of memory");
    }
    module->exports[module->export_count++] = (ZxExport){
        frontend_name(f, s->name), target->slot, frontend_name(f, text.data), kind};
    free(text.data);
  }
}
