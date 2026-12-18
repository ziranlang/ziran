#include "frontend.h"
#include <stdlib.h>
#include <string.h>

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
    module->exports =
        realloc(module->exports, (module->export_count + 1) * sizeof *module->exports);
    if (!module->exports) {
      zx_error("out of memory");
    }
    module->exports[module->export_count++] =
        (ZxExport){frontend_name(f, s->name), slot, kind, UINT32_MAX};
  }
}
