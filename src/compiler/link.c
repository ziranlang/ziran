/* Link a finished ZX graph. Imports are resolved before tracing so shared
 * packages have one set of globals, including when several libraries use them. */
#include "check.h"
#include "packages.h"
#include "lua/lua.h"
#include "../zx/opcodes.h"
#include "../zx/image.h"
#include "../zx/lua_ops.h"
#include "../zx/link_strings.h"
#include <stdlib.h>
#include <string.h>

#define EXTERNAL "@external/"

struct PackageBinding {
  uint32_t module;
  SourceModule *target;
  struct PackageBinding *next;
};

SourceModule **frontend_package_imports(Frontend *f, ZxRuntime *input) {
  ZxProgram *p = &input->program;
  SourceModule **targets = source_alloc(&f->arena, p->module_count * sizeof *targets);
  for (uint32_t i = 0; i < p->module_count; i++) {
    char *id = zx_to_utf8(input, p->strings[p->modules[i].id]);
    if (!strncmp(id, EXTERNAL, sizeof(EXTERNAL) - 1)) {
      const char *name = id + sizeof(EXTERNAL) - 1;
      if (i == p->root || !package_subpath(name)) {
        zx_error("invalid external package reference: %s", name);
      }
      targets[i] = frontend_load_path(f, package_resolve(f, name, PACKAGE_SOURCE), 1);
    }
    free(id);
  }
  return targets;
}

void frontend_bind_package(Frontend *f, uint32_t module, SourceModule *target) {
  struct PackageBinding *binding = source_alloc(&f->arena, sizeof *binding);
  *binding = (struct PackageBinding){module, target, f->bindings};
  f->bindings = binding;
}

void frontend_link_strings(ZxInstruction op, uint32_t *map, uint32_t count,
                           int relocate) {
  zx_link_strings(op, map, count, relocate);
}

typedef struct LiteralInit {
  struct LiteralInit *next;
  uint32_t first, store;
} LiteralInit;

typedef struct {
  int local, effect, live, dirty, c, early_init;
  LiteralInit *literals;
  const char *package;
  uint32_t *target_slots, target;
  unsigned char *slots, *pairs, *callbacks;
} Module;

typedef struct {
  Frontend *frontend;
  ZxProgram *program;
  Module *modules;
  unsigned char *live, *services;
  StaticUse **static_uses;
  uint32_t *queue, end;
  int external;
} Link;

/* A source class can add overloads while remaining usable by an older
 * Java client. Check the full constructor and instance contract, including
 * the qualified class marker. Other package imports require exact signatures. */
static int compatible_export(Frontend *f, SourceModule *target, ZxExport old,
                             ZxExport current, int same_id) {
  /* ZX04 encodes dynamic slots. Its reader preserves the signature but
   * has no static slot tag to compare with the source declaration. */
  if (old.type != UINT8_MAX && old.type != current.type) {
    return 0;
  }
  if (old.signature == current.signature) {
    return 1;
  }
  if (!same_id) {
    return 0;
  }
  Type *expected = frontend_type(f, target->scope,
                                 frontend_binary_signature(f, target, old.signature));
  Type *provided = frontend_type(
      f, target->scope, frontend_binary_signature(f, target, current.signature));
  return expected->constructor && provided->constructor &&
         check_assignable(provided, expected, 0);
}

static void resolve_packages(Link *link) {
  Frontend *f = link->frontend;
  ZxProgram *p = link->program;
  for (struct PackageBinding *b = f->bindings; b; b = b->next) {
    Module *m = &link->modules[b->module];
    m->target = b->target->index;
    ZxModule *stub = &p->modules[b->module], *host = &p->modules[m->target];
    m->target_slots =
        source_alloc(&f->arena, (stub->slots + (size_t)1) * sizeof(uint32_t));
    for (uint32_t i = 0; i < stub->export_count; i++) {
      ZxExport e = stub->exports[i];
      uint32_t j = 0;
      while (j < host->export_count && host->exports[j].name != e.name) {
        j++;
      }
      if (j == host->export_count ||
          !compatible_export(f, b->target, e, host->exports[j], stub->id == host->id)) {
        zx_error("incompatible external package export %s in %s",
                 zx_to_utf8(f->runtime, p->strings[e.name]), b->target->path);
      }
      m->target_slots[e.slot] = host->exports[j].slot + 1;
    }
  }
  if (!f->bindings) {
    return;
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *fn = &p->functions[i];
    if (link->modules[fn->module].target_slots) {
      continue; /* The replaced initializer and its private globals are discarded. */
    }
    for (uint32_t j = 0; j < fn->length; j++) {
      ZxInstruction op = fn->code[j];
      if (op.op != ZX_OP_GLOBAL_GET && op.op != ZX_OP_GLOBAL_SET) {
        continue;
      }
      uint32_t *a = op.args + (op.op == ZX_OP_GLOBAL_GET);
      if (a[0] >= p->module_count || a[1] >= p->modules[a[0]].slots) {
        zx_error("invalid global reference");
      }
      Module *m = &link->modules[a[0]];
      if (m->target_slots) {
        if (!m->target_slots[a[1]]) {
          zx_error("external reference to a private global");
        }
        a[0] = m->target;
        a[1] = m->target_slots[a[1]] - 1;
      }
    }
  }
}

/* Follow relative imports until a package boundary. Resource imports have no
 * SourceModule. They stay with the source file that owns the reference. */
static void local_imports(Link *link, SourceModule *source) {
  Module *current = &link->modules[source->index];
  if (current->local) {
    return;
  }
  current->local = 1;
  if (!source->tree) {
    return;
  }
  for (Node *n = source->tree->items; n; n = n->next) {
    if (n->kind != N_IMPORT || !n->a || (n->flags & F_TYPE_ONLY)) {
      continue;
    }
    Node *binding = n->items;
    while (binding && (binding->flags & F_TYPE_ONLY)) {
      binding = binding->next;
    }
    if (n->items && !binding) {
      continue;
    }
    for (SourceModule *dep = link->frontend->modules; dep; dep = dep->next) {
      if (dep->index < 0 || strcmp(dep->path, n->a->text)) {
        continue;
      }
      if (n->text[0] == '.' || n->text[0] == '/') {
        local_imports(link, dep);
      } else {
        Module *m = &link->modules[dep->index];
        Frontend *f = link->frontend;
        ZxValue imports = package_field(f->runtime, f->package_snapshot, "imports");
        ZxValue target = package_field(f->runtime, imports, n->text);
        m->package = target.type == ZX_STRING ? package_string(f->runtime, &f->arena,
                                                               target, "import target")
                                              : n->text;
        m->effect |= !n->items;
      }
      break;
    }
  }
}

static int pure_value(uint32_t op) {
  return op == ZX_OP_CLOSURE || op == ZX_OP_GLOBAL_GET || op == ZX_OP_STRING ||
         op == ZX_OP_RESOURCE || op == ZX_OP_BUILTIN || op == ZX_OP_NATIVE ||
         op == ZX_OP_SERVICE || op == ZX_OP_VALUE_SERVICE || op == ZX_OP_UNDEFINED ||
         op == ZX_OP_NUMBER || op == ZX_OP_BOOLEAN || op == ZX_OP_NULL;
}

/* An unused catalog can otherwise retain every imported picture and callback.
 * Walk backwards only through a closed, straight-line literal expression.
 * Its intermediates must have exactly one producer and one consumer. No calls,
 * property reads, spreads or writes to other objects are eligible. */
static void index_literals(Arena *arena, Module *m, const ZxFunction *fn,
                           uint32_t module, uint32_t slots, const uint32_t *uses,
                           const unsigned char *target) {
  uint32_t *wanted = NULL;
  for (uint32_t end = 1; end < fn->length; end++) {
    ZxInstruction set = fn->code[end];
    uint32_t kind = fn->code[end - 1].op;
    if (set.op != ZX_OP_GLOBAL_SET || set.args[0] != module || set.args[1] >= slots ||
        set.args[2] >= fn->registers || (kind != ZX_OP_ARRAY && kind != ZX_OP_OBJECT)) {
      continue;
    }
    if (!wanted) {
      wanted = source_alloc(arena, fn->registers * sizeof *wanted);
    }
    /* The store PC doubles as a unique marker, including after a rejected span. */
    wanted[set.args[2]] = end;
    uint32_t pending = 1, first = end;
    while (pending && first && !target[first]) {
      ZxInstruction op = fn->code[--first];
      int array = op.op == ZX_OP_ARRAY, object = op.op == ZX_OP_OBJECT;
      if ((!array && !object && !pure_value(op.op)) ||
          (op.op == ZX_OP_CLOSURE && op.count != 2)) {
        break;
      }
      uint32_t reg = op.args[0];
      if (reg >= fn->registers || wanted[reg] != end || uses[reg] != 2) {
        break;
      }
      wanted[reg] = 0;
      pending--;
      if (array || object) {
        uint32_t step = object ? 2 : 1;
        for (uint32_t i = step; i < op.count; i += step) {
          if (op.args[i] < fn->registers) {
            wanted[op.args[i]] = end;
          }
          pending++;
        }
      }
    }
    if (!pending) {
      LiteralInit *span = source_alloc(arena, sizeof *span);
      *span = (LiteralInit){m->literals, first, end};
      m->literals = span;
      memset(m->pairs + first, 2, end - first + 1);
    }
  }
}

/* Only omit a producer and its own global store if no other instruction
 * consumes the register and control cannot enter at the store. C's initializer
 * publishes its closures in a straight-line prefix before clearing temporaries. */
static void analyze_init(Link *link, uint32_t index, uint32_t c_init) {
  ZxProgram *p = link->program;
  Module *m = &link->modules[index];
  ZxFunction *fn = &p->functions[p->modules[index].init];
  Arena *arena = &link->frontend->arena;
  m->pairs = source_alloc(arena, fn->length);
  int c = fn->name == c_init;
  m->c = c;
  uint32_t *uses = source_alloc(arena, fn->registers * sizeof *uses);
  unsigned char *target = source_alloc(arena, fn->length);
  for (uint32_t i = 0; i < fn->length; i++) {
    ZxInstruction op = fn->code[i];
    if (op.op == ZX_OP_JUMP || op.op == ZX_OP_BRANCH) {
      uint32_t dest = op.args[op.op == ZX_OP_BRANCH];
      if (dest >= fn->length) {
        zx_error("invalid initializer jump");
      }
      target[dest] = 1;
    }
    if (c) {
      continue;
    }
    uint32_t first = op.op == ZX_OP_GLOBAL_SET ? 2 : 0;
    uint32_t limit = pure_value(op.op) && op.op != ZX_OP_CLOSURE ? 1 : op.count;
    for (uint32_t k = first; k < limit; k++) {
      if ((op.op != ZX_OP_CLOSURE || k != 1) && (op.op != ZX_OP_OBJECT || !(k & 1)) &&
          op.args[k] < fn->registers) {
        uses[op.args[k]]++;
      }
    }
  }
  if (!c) {
    index_literals(arena, m, fn, index, p->modules[index].slots, uses, target);
  }
  int prefix = c;
  for (uint32_t i = 0; i < fn->length; i++) {
    if (m->pairs[i]) {
      continue;
    }
    ZxInstruction op = fn->code[i];
    if (i + 1 < fn->length && pure_value(op.op) && !target[i + 1]) {
      ZxInstruction set = fn->code[i + 1];
      uint32_t reg = op.args[0];
      if (set.op == ZX_OP_GLOBAL_SET && set.args[0] == index &&
          set.args[1] < p->modules[index].slots && set.args[2] == reg &&
          reg < fn->registers &&
          ((prefix && i >= 3 && op.op == ZX_OP_CLOSURE) || (!c && uses[reg] == 2))) {
        m->pairs[i] = 1;
        i++;
        continue;
      }
    }
    if (i >= 3) {
      prefix = 0;
    }
    if (!c && op.op != ZX_OP_UNDEFINED && op.op != ZX_OP_RETURN &&
        op.op != ZX_OP_LINE) {
      m->effect = 1;
    }
  }
}

static void mark_function(Link *link, uint32_t function) {
  if (function >= link->program->function_count) {
    zx_error("invalid linked function");
  }
  if (!link->live[function]) {
    link->live[function] = 1;
    link->queue[link->end++] = function;
  }
}

static void mark_module(Link *link, uint32_t index) {
  Module *m = &link->modules[index];
  if (m->live) {
    return;
  }
  m->live = 1;
  if (m->package) {
    return;
  }
  if (link->external && !m->local) {
    zx_error("cannot externalize indirect private dependency %s",
             zx_to_utf8(link->frontend->runtime,
                        link->program->strings[link->program->modules[index].id]));
  }
  mark_function(link, link->program->modules[index].init);
}

/* A service provider can call its portable zx_<service>_* entry points by
 * name. These references are invisible to the instruction graph. Keep the
 * matching ABI only on reachable modules for services the app opens. */
static void mark_service(Link *link, uint32_t id) {
  ZxProgram *p = link->program;
  if (id >= p->string_count) {
    zx_error("invalid service name");
  }
  if (link->services[id]) {
    return;
  }
  link->services[id] = 1;
  ZxHeap *service = p->strings[id].heap;
  for (uint32_t i = 0; i < p->module_count; i++) {
    Module *m = &link->modules[i];
    if (m->target_slots || (link->external && !m->local)) {
      continue;
    }
    ZxModule *module = &p->modules[i];
    for (uint32_t j = 0; j < module->export_count; j++) {
      ZxExport e = module->exports[j];
      ZxHeap *name = p->strings[e.name].heap;
      const uint16_t *text = name->text;
      if (e.type != ZX_FUNCTION || name->length <= service->length + 4 ||
          text[0] != 'z' || text[1] != 'x' || text[2] != '_' ||
          text[service->length + 3] != '_') {
        continue;
      }
      size_t n = 0;
      while (n < service->length &&
             text[n + 3] == (service->text[n] == '-' ? '_' : service->text[n])) {
        n++;
      }
      if (n == service->length) {
        m->slots[e.slot] = 1;
        m->callbacks[j] = 1;
        m->dirty = 1;
      }
    }
  }
}

static void trace_op(Link *link, ZxInstruction op) {
  if (op.op == ZX_OP_SERVICE || op.op == ZX_OP_VALUE_SERVICE) {
    mark_service(link, op.args[1]);
  } else if (op.op == ZX_OP_CLOSURE || op.op == ZX_OP_DIRECT) {
    mark_function(link, op.args[1]);
    uint32_t owner = link->program->functions[op.args[1]].module;
    if (link->modules[owner].c && link->program->modules[owner].init == op.args[1]) {
      link->modules[owner].early_init = 1;
    }
  } else if (op.op == ZX_OP_GLOBAL_GET || op.op == ZX_OP_GLOBAL_SET) {
    uint32_t *a = op.args + (op.op == ZX_OP_GLOBAL_GET);
    if (a[0] >= link->program->module_count ||
        a[1] >= link->program->modules[a[0]].slots) {
      zx_error("invalid linked global");
    }
    mark_module(link, a[0]);
    Module *m = &link->modules[a[0]];
    if (!m->slots[a[1]]) {
      m->slots[a[1]] = 1;
      m->dirty = 1;
    }
  }
}

/* A declaration pair starts with 1. A 2 marks each instruction of an
 * independent C data initializer or literal until a live use activates it. */
static void index_statics(Link *link) {
  Frontend *f = link->frontend;
  link->static_uses = source_alloc(&f->arena, link->program->function_count *
                                                  sizeof *link->static_uses);
  for (SourceModule *source = f->modules; source; source = source->next) {
    for (StaticInit *s = source->initializers; s; s = s->next) {
      memset(link->modules[source->index].pairs + s->first, 2, s->end - s->first);
    }
    for (StaticUse *use = source->static_uses; use;) {
      StaticUse *next = use->next;
      use->next = link->static_uses[use->function];
      link->static_uses[use->function] = use;
      use = next;
    }
  }
}

static void trace_statics(Link *link, StaticUse *uses) {
  for (StaticUse *use = uses; use; use = use->next) {
    StaticInit *s = use->target;
    if (!s->end) {
      continue;
    }
    /* A tentative definition may belong to a different translation unit. */
    Module *m = &link->modules[s->module];
    if (m->pairs[s->first] == 2) {
      ZxFunction *fn =
          &link->program->functions[link->program->modules[s->module].init];
      memset(m->pairs + s->first, 0, s->end - s->first);
      if (s->packed_end) {
        /* The packed constructor uses only builtins and literals. It has
         * no functions or globals to unmark if a tagged use arrives late. */
        memset(m->pairs + s->end, 2, s->packed_end - s->end);
      }
      for (uint32_t j = s->first; j < s->end; j++) {
        trace_op(link, fn->code[j]);
      }
      trace_statics(link, s->references);
    }
  }
}

/* Retain all initializers with effects. A pure declaration contributes its
 * references only after some live code (or the public ABI) reads its slot. */
static void trace(Link *link, int library) {
  ZxProgram *p = link->program;
  for (uint32_t i = 0; i < p->module_count; i++) {
    Module *m = &link->modules[i];
    if (m->target_slots || (link->external && !m->local && !m->package)) {
      continue;
    }
    if (i == p->root || library || m->effect) {
      mark_module(link, i);
    }
    if (i == p->root || library) {
      for (uint32_t j = 0; j < p->modules[i].export_count; j++) {
        m->slots[p->modules[i].exports[j].slot] = 1;
        m->dirty = 1;
      }
    }
  }
  uint32_t cursor = 0;
  int pending;
  do {
    while (cursor < link->end) {
      uint32_t id = link->queue[cursor++];
      ZxFunction *fn = &p->functions[id];
      mark_module(link, fn->module);
      Module *m = &link->modules[fn->module];
      int init = id == p->modules[fn->module].init;
      trace_statics(link, link->static_uses[id]);
      for (uint32_t j = 0; j < fn->length; j++) {
        if (init && m->pairs[j]) {
          j += m->pairs[j] == 1;
        } else {
          trace_op(link, fn->code[j]);
        }
      }
    }
    pending = 0;
    for (uint32_t i = 0; i < p->module_count; i++) {
      Module *m = &link->modules[i];
      if (!m->live || !m->dirty || m->package) {
        continue;
      }
      m->dirty = 0;
      pending = 1;
      ZxFunction *fn = &p->functions[p->modules[i].init];
      for (LiteralInit *span = m->literals; span; span = span->next) {
        if (m->pairs[span->first] && m->slots[fn->code[span->store].args[1]]) {
          memset(m->pairs + span->first, 0, span->store - span->first + 1);
          for (uint32_t j = span->first; j < span->store; j++) {
            trace_op(link, fn->code[j]);
          }
        }
      }
      for (uint32_t j = 0; j < fn->length; j++) {
        if (m->pairs[j] == 1 && m->slots[fn->code[j + 1].args[1]]) {
          m->pairs[j] = 0;
          trace_op(link, fn->code[j]);
        }
      }
    }
  } while (pending || cursor < link->end);
}

static void trim_init(Arena *arena, ZxFunction *fn, const unsigned char *pairs) {
  uint32_t *pc = source_alloc(arena, fn->length * sizeof *pc);
  uint32_t n = 0;
  for (uint32_t i = 0; i < fn->length; i++) {
    pc[i] = n;
    if (pairs[i]) {
      uint32_t count = pairs[i] == 1 ? 2 : 1;
      zx_release_operands(fn, i, i + count);
      if (count == 2) {
        pc[++i] = n;
      }
    } else {
      fn->code[n++] = fn->code[i];
    }
  }
  fn->length = n;
  for (uint32_t i = 0; i < n; i++) {
    ZxInstruction op = fn->code[i];
    if (op.op == ZX_OP_BRANCH || op.op == ZX_OP_JUMP) {
      uint32_t *dest = op.args + (op.op == ZX_OP_BRANCH);
      *dest = pc[*dest];
    }
  }
}

/* An unlinked library must fail explicitly if started by an ordinary runner.
 * The host compiler consumes this contract and discards the entire stub. */
static void external_module(Link *link, uint32_t index) {
  Frontend *f = link->frontend;
  Module *m = &link->modules[index];
  ZxModule *module = &link->program->modules[index];
  char *name = source_alloc(&f->arena, sizeof(EXTERNAL) + strlen(m->package));
  strcpy(name, EXTERNAL);
  strcat(name, m->package);
  module->id = frontend_name(f, name);
  uint32_t n = 0;
  for (uint32_t i = 0; i < module->export_count; i++) {
    ZxExport e = module->exports[i];
    if (m->slots[e.slot]) {
      module->exports[n++] = e;
      m->slots[e.slot] = 2;
    }
  }
  for (uint32_t j = 0; j < module->slots; j++) {
    if (m->slots[j] == 1) {
      zx_error("cannot externalize private slot of %s", m->package);
    }
  }
  module->export_count = n;
  ZxFunction *fn = &link->program->functions[module->init];
  zx_dispose_function(fn);
  *fn = (ZxFunction){.module = index,
                     .name = module->id,
                     .result = ZX_VOID,
                     .registers = 1,
                     .length = 2,
                     .code = calloc(2, sizeof(ZxInstruction)),
                     .parameters = calloc(1, 1)};
  if (!fn->code || !fn->parameters) {
    zx_error("out of memory");
  }
  fn->code[0] = (ZxInstruction){ZX_OP_STRING, 2, calloc(2, sizeof(uint32_t))};
  fn->code[1] = (ZxInstruction){ZX_OP_THROW, 1, calloc(1, sizeof(uint32_t))};
  if (!fn->code[0].args || !fn->code[1].args) {
    zx_error("out of memory");
  }
  fn->code[0].args[1] = module->id;
  link->live[module->init] = 1;
}

/* Share identical named C helper bodies while retaining a separate closure
 * in each module. Never coalesce initializers or module-dependent code. */
static int same_body(const ZxFunction *a, const ZxFunction *b) {
  if (a->length != b->length || a->arity != b->arity || a->result != b->result ||
      a->locals != b->locals || a->registers != b->registers ||
      a->captures != b->captures || a->source_line != b->source_line ||
      (a->arity && memcmp(a->parameters, b->parameters, a->arity))) {
    return 0;
  }
  for (uint32_t i = 0; i < a->length; i++) {
    ZxInstruction x = a->code[i], y = b->code[i];
    if (x.op == ZX_OP_GLOBAL_GET || x.op == ZX_OP_GLOBAL_SET || x.op == ZX_OP_CLOSURE ||
        x.op == ZX_OP_DIRECT || x.op != y.op || x.count != y.count ||
        (x.count && memcmp(x.args, y.args, x.count * sizeof *x.args))) {
      return 0;
    }
  }
  return 1;
}

/* Resources are immutable. Independent packages may carry the same payload
 * under different paths. Relocate their live references to the first copy.
 * Sample the payload for indexing only. Equality always checks every byte. */
static void compact_resources(Arena *arena, ZxProgram *p, uint32_t *map) {
  uint32_t count = p->resource_count, kept = 0;
  if (!count) {
    return;
  }
  uint32_t *heads = source_alloc(arena, (size_t)count * sizeof *heads);
  uint32_t *next = source_alloc(arena, (size_t)count * sizeof *next);
  for (uint32_t i = 0; i < count; i++) {
    ZxResource item = p->resources[i];
    if (map[i]) {
      uint32_t hash = (uint32_t)item.length;
      for (size_t at = 0, step = item.length / 32 + 1; at < item.length; at += step) {
        hash = (hash ^ item.bytes[at]) * 16777619u;
      }
      uint32_t bucket = hash % count;
      uint32_t slot = heads[bucket];
      while (slot) {
        const ZxResource *other = &p->resources[slot - 1];
        if (other->length == item.length && !strcmp(other->mime, item.mime) &&
            (!item.length || !memcmp(other->bytes, item.bytes, item.length))) {
          break;
        }
        slot = next[slot - 1];
      }
      if (!slot) {
        next[kept] = heads[bucket];
        heads[bucket] = kept + 1;
        map[i] = kept;
        p->resources[kept++] = item;
        continue;
      }
      map[i] = slot - 1;
    }
    free(item.mime);
    free(item.bytes);
  }
  p->resource_count = kept;
}

typedef struct {
  uint32_t count, *items;
} IndexMap;

static IndexMap index_map(Arena *arena, uint32_t count) {
  uint32_t *items = source_alloc(arena, count * sizeof *items);
  memset(items, 0xff, count * sizeof *items);
  return (IndexMap){count, items};
}

static uint32_t linked_index(IndexMap map, uint32_t old) {
  if (old >= map.count || map.items[old] == UINT32_MAX) {
    zx_error("missing linked dependency");
  }
  return map.items[old];
}

/* Both normal linking and executable subsets must relocate exactly the same
 * operands. All indices in code and exports still refer to the original image. */
static void relocate(Arena *arena, ZxProgram *p, IndexMap modules, IndexMap functions) {
  uint32_t *strings = source_alloc(arena, p->string_count * sizeof *strings);
  uint32_t *resources = source_alloc(arena, p->resource_count * sizeof *resources);
  uint32_t nm = p->module_count, nf = p->function_count, ns = 0;
  for (uint32_t i = 0; i < nf; i++) {
    ZxFunction *fn = &p->functions[i];
    fn->module = linked_index(modules, fn->module);
    strings[fn->name] = 1;
    for (uint32_t j = 0; j < fn->length; j++) {
      ZxInstruction op = fn->code[j];
      frontend_link_strings(op, strings, p->string_count, 0);
      if (op.op == ZX_OP_RESOURCE) {
        if (op.args[1] >= p->resource_count) {
          zx_error("invalid linked resource");
        }
        resources[op.args[1]] = 1;
      }
    }
  }
  for (uint32_t i = 0; i < nm; i++) {
    ZxModule *m = &p->modules[i];
    m->init = linked_index(functions, m->init);
    strings[m->id] = 1;
    for (uint32_t j = 0; j < m->export_count; j++) {
      strings[m->exports[j].name] = strings[m->exports[j].signature] = 1;
    }
  }
  compact_resources(arena, p, resources);
  for (uint32_t i = 0; i < p->string_count; i++) {
    if (strings[i]) {
      strings[i] = ns;
      p->strings[ns++] = p->strings[i];
    }
  }
  for (uint32_t i = 0; i < nm; i++) {
    ZxModule *m = &p->modules[i];
    m->id = strings[m->id];
    for (uint32_t j = 0; j < m->export_count; j++) {
      m->exports[j].name = strings[m->exports[j].name];
      m->exports[j].signature = strings[m->exports[j].signature];
    }
  }
  for (uint32_t i = 0; i < nf; i++) {
    ZxFunction *fn = &p->functions[i];
    fn->name = strings[fn->name];
    for (uint32_t j = 0; j < fn->length; j++) {
      ZxInstruction op = fn->code[j];
      frontend_link_strings(op, strings, p->string_count, 1);
      uint32_t *a = op.args;
      switch (op.op) {
      case ZX_OP_RESOURCE:
        a[1] = resources[a[1]];
        break;
      case ZX_OP_CLOSURE:
      case ZX_OP_DIRECT:
        a[1] = linked_index(functions, a[1]);
        break;
      case ZX_OP_GLOBAL_GET:
        a[1] = linked_index(modules, a[1]);
        break;
      case ZX_OP_GLOBAL_SET:
        a[0] = linked_index(modules, a[0]);
        break;
      }
    }
  }
  p->string_count = ns;
}

/* A C unit may need another unit's static storage before its normal turn.
   The callable body returns the published block and guards initialization.
   ZX04 reserves () -> void module entries for the loader, so give those units
   a distinct entry after static liveness and relocation have completed. */
static void split_c_entries(Link *link, IndexMap modules) {
  ZxProgram *p = link->program;
  uint32_t count = 0;
  for (uint32_t i = 0; i < modules.count; ++i) {
    count += link->modules[i].live && link->modules[i].early_init;
  }
  if (!count) {
    return;
  }
  if (count > SIZE_MAX / sizeof(ZxFunction) - p->function_count ||
      count > UINT32_MAX - p->function_count) {
    zx_error("too many initializers");
  }
  ZxFunction *all = realloc(p->functions, (p->function_count + count) * sizeof *all);
  if (!all) {
    zx_error("out of memory");
  }
  p->functions = all;
  for (uint32_t i = 0; i < modules.count; ++i) {
    if (!link->modules[i].live || !link->modules[i].early_init) {
      continue;
    }
    uint32_t owner = linked_index(modules, i);
    ZxModule *module = &p->modules[owner];
    uint32_t body = module->init;
    module->init = p->function_count++;
    ZxFunction *entry = &all[module->init];
    *entry = (ZxFunction){.module = owner,
                          .name = all[body].name,
                          .result = ZX_VOID,
                          .registers = 3,
                          .length = 4,
                          .code = calloc(4, sizeof(ZxInstruction))};
    if (!entry->code) {
      zx_error("out of memory");
    }
    const uint32_t ops[] = {ZX_OP_CLOSURE, ZX_OP_CALL, ZX_OP_UNDEFINED, ZX_OP_RETURN};
    const uint32_t args[][2] = {{0, body}, {1, 0}, {2, 0}, {2, 0}};
    for (unsigned j = 0; j < 4; ++j) {
      uint32_t n = j < 2 ? 2 : 1;
      entry->code[j] = (ZxInstruction){ops[j], n, malloc(n * sizeof(uint32_t))};
      if (!entry->code[j].args) {
        zx_error("out of memory");
      }
      memcpy(entry->code[j].args, args[j], n * sizeof(uint32_t));
    }
  }
}

static void compact(Link *link, int library) {
  ZxProgram *p = link->program;
  Arena *arena = &link->frontend->arena;
  IndexMap modules = index_map(arena, p->module_count);
  IndexMap functions = index_map(arena, p->function_count);
  uint32_t nm = 0, nf = 0;
  for (uint32_t i = 0; i < p->module_count; i++) {
    Module *m = &link->modules[i];
    ZxModule *module = &p->modules[i];
    if (!m->live) {
      free(module->exports);
      free(module->globals);
      continue;
    }
    if (m->package) {
      external_module(link, i);
    } else {
      trim_init(arena, &p->functions[module->init], m->pairs);
      if (!library && i != p->root) {
        uint32_t kept = 0;
        for (uint32_t j = 0; j < module->export_count; j++) {
          if (m->callbacks[j] || m->slots[module->exports[j].slot]) {
            module->exports[kept++] = module->exports[j];
          }
        }
        module->export_count = kept;
      }
    }
    modules.items[i] = nm;
    p->modules[nm++] = *module;
  }
  p->root = linked_index(modules, p->root);
  p->module_count = nm;
  uint32_t *bodies = source_alloc(arena, p->string_count * sizeof *bodies);
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *fn = &p->functions[i];
    if (!link->live[i]) {
      zx_dispose_function(fn);
      continue;
    }
    if (!library && !link->external && link->modules[fn->module].c &&
        p->modules[linked_index(modules, fn->module)].init != i) {
      uint32_t body = bodies[fn->name];
      if (body && same_body(&p->functions[body - 1], fn)) {
        functions.items[i] = body - 1;
        zx_dispose_function(fn);
        continue;
      }
      bodies[fn->name] = nf + 1;
    }
    functions.items[i] = nf;
    p->functions[nf++] = *fn;
  }
  p->function_count = nf;
  relocate(arena, p, modules, functions);
  split_c_entries(link, modules);
}

static void *copy_table(Arena *arena, const void *data, size_t bytes) {
  if (!bytes) {
    return NULL;
  }
  return memcpy(source_alloc(arena, bytes), data, bytes);
}

/* The browser receives its documents and media separately. Copy only the
 * tables the linker rewrites, leaving the complete input image intact. */
ZxProgram frontend_script_image(Arena *arena, const ZxProgram *source,
                                const unsigned char *selected) {
  ZxProgram p = {.entry = -1, .view = -1};
  IndexMap modules = index_map(arena, source->module_count);
  IndexMap functions = index_map(arena, source->function_count);
  p.modules = source_alloc(arena, source->module_count * sizeof *p.modules);
  for (uint32_t i = 0; i < source->module_count; i++) {
    if (!selected[i]) {
      continue;
    }
    modules.items[i] = p.module_count;
    ZxModule *m = &p.modules[p.module_count++];
    *m = source->modules[i];
    m->exports = copy_table(arena, m->exports, m->export_count * sizeof *m->exports);
    m->globals = NULL;
  }
  p.functions = source_alloc(arena, source->function_count * sizeof *p.functions);
  for (uint32_t i = 0; i < source->function_count; i++) {
    const ZxFunction *from = &source->functions[i];
    if (!selected[from->module]) {
      continue;
    }
    functions.items[i] = p.function_count;
    ZxFunction *fn = &p.functions[p.function_count++];
    *fn = *from;
    fn->code = copy_table(arena, from->code, from->length * sizeof *from->code);
    for (uint32_t j = 0; j < fn->length; j++) {
      ZxInstruction *op = &fn->code[j];
      if (op->op == ZX_OP_NATIVE || op->op == ZX_OP_SERVICE ||
          op->op == ZX_OP_VALUE_SERVICE || op->op == ZX_OP_RESOURCE) {
        zx_error("unsupported website script host dependency");
      }
      op->args = copy_table(arena, op->args, op->count * sizeof *op->args);
    }
  }
  p.string_count = source->string_count;
  p.strings = copy_table(arena, source->strings, p.string_count * sizeof *p.strings);
  relocate(arena, &p, modules, functions);
  return p;
}

void frontend_link(Frontend *f, int flags) {
  int external = flags & LINK_EXTERNAL_PACKAGES;
  ZxProgram *p = &f->runtime->program;
  int library = zx_image_is_library(f->runtime);
  if (external && !library) {
    zx_error("--external-packages requires a library entry with named exports");
  }
  Link link = {.frontend = f,
               .program = p,
               .external = external,
               .modules = source_alloc(&f->arena, p->module_count * sizeof(Module)),
               .live = source_alloc(&f->arena, p->function_count),
               .queue = source_alloc(&f->arena, p->function_count * sizeof(uint32_t))};
  resolve_packages(&link);
  if (external) {
    local_imports(&link, f->entry);
  }
  uint32_t c_init = frontend_name(f, "__c_init");
  link.services = source_alloc(&f->arena, p->string_count);
  for (uint32_t i = 0; i < p->module_count; i++) {
    Module *m = &link.modules[i];
    if (m->local) {
      m->package = NULL;
    }
    m->slots = source_alloc(&f->arena, p->modules[i].slots);
    m->callbacks = source_alloc(&f->arena, p->modules[i].export_count);
    analyze_init(&link, i, c_init);
  }
  // Script entries and dynamic imports are looked up by name at runtime.
  // Keep their namespace exports even without static instruction references.
  for (SourceModule *source = f->modules; source; source = source->next) {
    if (!source->script_entry && !source->linked_target) {
      continue;
    }
    uint32_t i = source->index;
    Module *m = &link.modules[i];
    mark_module(&link, i);
    for (uint32_t j = 0; j < p->modules[i].export_count; j++) {
      m->callbacks[j] = 1;
      m->slots[p->modules[i].exports[j].slot] = 1;
      m->dirty = 1;
    }
  }
  index_statics(&link);
  trace(&link, library && !external);
  compact(&link, library && !external);
}
