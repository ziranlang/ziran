#define _GNU_SOURCE
#include "../platform/image.h"
#include "../zx/json.h"
#include "../zx/image.h"
#include "../zx/link_strings.h"
#include "binding_name.h"
#include "../zx/lua_ops.h"
#include "../zx/opcodes.h"
#include "frontend.h"
#include "resource_mime.h"
#include "parser.h"
#include "c99/c99.h"
#include "lua/lua.h"
#include "java/parser.h"
#include "python/parser.h"
#include "packages.h"
#include "distribution.h"
#include "type_records.h"
#include "type_views.h"
#include "../platform/streams.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static void *grow(void *data, size_t count, size_t width) {
  if (count > SIZE_MAX / width) {
    zx_error("source size overflow");
  }
  void *p = realloc(data, count * width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint64_t string_hash(const uint16_t *units, size_t length) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0; i < length; i++) {
    h = (h ^ units[i]) * 1099511628211ULL;
  }
  return h;
}

uint32_t frontend_units(Frontend *f, const uint16_t *units, size_t length) {
  ZxProgram *p = &f->runtime->program;
  if ((p->string_count + 1) * 2 > f->string_capacity) {
    size_t capacity = f->string_capacity ? f->string_capacity * 2 : 256;
    uint32_t *table = calloc(capacity, sizeof *table);
    if (!table) {
      zx_error("out of memory");
    }
    for (uint32_t i = 0; i < p->string_count; i++) {
      ZxHeap *text = p->strings[i].heap;
      size_t at = string_hash(text->text, text->length) & (capacity - 1);
      while (table[at]) {
        at = (at + 1) & (capacity - 1);
      }
      table[at] = i + 1;
    }
    free(f->string_table);
    f->string_table = table;
    f->string_capacity = capacity;
  }
  size_t at = string_hash(units, length) & (f->string_capacity - 1);
  while (f->string_table[at]) {
    uint32_t i = f->string_table[at] - 1;
    ZxHeap *text = p->strings[i].heap;
    if (text->length == length && !memcmp(text->text, units, length * 2)) {
      return i;
    }
    at = (at + 1) & (f->string_capacity - 1);
  }
  uint32_t i = p->string_count++;
  p->strings = grow(p->strings, p->string_count, sizeof *p->strings);
  p->strings[i] = zx_string(f->runtime, units, length);
  f->string_table[at] = i + 1;
  return i;
}

uint32_t frontend_string(Frontend *f, const char *s, size_t length) {
  uint16_t *units = malloc((length + 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  size_t n = 0;
  for (size_t i = 0; i < length;) {
    uint32_t code = (unsigned char)s[i++];
    if (code >= 128) {
      unsigned count = (code & 224) == 192   ? 1
                       : (code & 240) == 224 ? 2
                       : (code & 248) == 240 ? 3
                                             : 0;
      code &= count == 1 ? 31 : count == 2 ? 15 : 7;
      if (!count || length - i < count) {
        zx_error("invalid UTF-8 in source");
      }
      for (unsigned j = 0; j < count; j++) {
        unsigned char byte = s[i++];
        if ((byte & 192) != 128) {
          zx_error("invalid UTF-8 in source");
        }
        code = (code << 6) | (byte & 63);
      }
    }
    if (code > 0x10ffff) {
      zx_error("invalid Unicode in source");
    }
    if (code > 0xffff) {
      code -= 0x10000;
      units[n++] = 0xd800 + (code >> 10);
      units[n++] = 0xdc00 + (code & 1023);
    } else {
      units[n++] = code;
    }
  }
  uint32_t index = frontend_units(f, units, n);
  free(units);
  return index;
}

uint32_t frontend_name(Frontend *f, const char *s) {
  return frontend_string(f, s, strlen(s));
}

Scope *frontend_scope(Frontend *f, Scope *parent, Node *owner) {
  Scope *s = source_alloc(&f->arena, sizeof *s);
  s->parent = parent;
  s->owner = owner;
  return s;
}

/* The receiver and type parameters remain in the factory's environment. */
Scope *frontend_field_scope(Frontend *f, Scope *parent, Node *owner) {
  Scope *scope = frontend_scope(f, parent, owner);
  Node *factory = owner->kind == N_FUNCTION ? owner : owner->declaring_class;
  scope->field_outer = factory->scope->parent;
  return scope;
}

/* Retain every declaration site for TS2428. Constraint types can depend on
 * declarations later in the file, so only merge the parameter slots here. */
static void remember_parameters(Node *first, Node *part) {
  size_t at =
      part->kind == N_INTERFACE ? part->name_start : part->annotation->name_start;
  Node *list = source_node(part->source, N_EMPTY, at);
  /* The merged list can gain trailing parameters. Keep the original arity
   * and bounds so each declaration can be compared with the final list. */
  Node **slot = &list->type_parameters;
  for (Node *param = part->type_parameters; param; param = param->next) {
    *slot = source_alloc(part->source->arena, sizeof **slot);
    **slot = *param;
    slot = &(*slot)->next;
  }
  list->next = first->c;
  first->c = list;
}

static int merge_parameters(Node *first, Node *part) {
  if (!first->c) {
    remember_parameters(first, first);
  }
  remember_parameters(first, part);
  Node **slot = &first->type_parameters;
  Node *other = part->type_parameters;
  for (; *slot && other; slot = &(*slot)->next, other = other->next) {
    if (strcmp((*slot)->text, other->text)) {
      return 0;
    }
  }
  /* Retain the longer list even after a mismatch. Consumers of the merged
   * type still need its members and arity to avoid cascading diagnostics. */
  if (other) {
    *slot = other;
  }
  Node *param = first->type_parameters;
  for (Node *p = part->type_parameters; p; p = p->next, param = param->next) {
    if (!param->annotation) {
      param->annotation = p->annotation;
    }
    if (!param->a) {
      param->a = p->a;
    }
  }
  return 1;
}

/* Preserve declaration order for exports, diagnostics and slot assignment.
   Only scopes large enough to benefit get a separate name index. */
static size_t symbol_bucket(Scope *scope, const char *name) {
  uint32_t hash = 2166136261u;
  for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
    hash = (hash ^ *p) * 16777619u;
  }
  return hash & (scope->bucket_count - 1);
}

static Symbol *scope_candidates(Scope *scope, const char *name) {
  return scope->buckets ? scope->buckets[symbol_bucket(scope, name)] : scope->symbols;
}

static void index_symbol(Scope *scope, Symbol *s) {
  size_t bucket = symbol_bucket(scope, s->name);
  s->bucket_next = scope->buckets[bucket];
  scope->buckets[bucket] = s;
}

static void insert_symbol(Frontend *f, Scope *scope, Symbol *s) {
  s->next = scope->symbols;
  scope->symbols = s;
  size_t count = ++scope->symbol_count;
  if (count >= 16 && count > scope->bucket_count) {
    if (count > SIZE_MAX / 2 / sizeof *scope->buckets) {
      zx_error("source size overflow");
    }
    scope->bucket_count = scope->bucket_count ? 2 * scope->bucket_count : 32;
    scope->buckets =
        source_alloc(&f->arena, scope->bucket_count * sizeof *scope->buckets);
    for (Symbol *item = s; item; item = item->next) {
      index_symbol(scope, item);
    }
  } else if (scope->buckets) {
    index_symbol(scope, s);
  }
}

Symbol *frontend_declare(Frontend *f, Scope *scope, const char *name, Node *node,
                         int is_type) {
  for (Symbol *s = scope_candidates(scope, name); s;
       s = scope->buckets ? s->bucket_next : s->next) {
    if (s->is_type == is_type && !strcmp(s->name, name)) {
      Node *first = s->declaration;
      if (is_type && first && first->kind == N_TYPE_PARAMETER && node &&
          node->kind == N_TYPE_PARAMETER) {
        if (first != node) {
          source_diagnostic(node->source, node->start,
                            "TS2300: Duplicate identifier '%s'.", name);
        }
        return s;
      }
      /* Qualified enum aliases from reopened namespaces share the member
       * union and permit only one implicit first initializer. */
      if (is_type && first && node && first->kind == N_TYPE && node->kind == N_TYPE &&
          (first->flags & node->flags & F_ENUM)) {
        if (first != node) {
          if (first->name_start && node->name_start) {
            source_diagnostic(node->source, node->name_start,
                              "TS2432: Only one declaration of a merged enum can omit "
                              "the first initializer.");
          } else if (node->name_start) {
            first->name_start = node->name_start;
          }
          Node *both = source_node(node->source, N_TYPE_UNION, node->start);
          both->a = first->annotation;
          both->b = node->annotation;
          first->annotation = both;
        }
        return s;
      }
      /* A class and an interface with one name merge into a single type. */
      if (is_type && first && node &&
          ((first->kind == N_INTERFACE &&
            (node->kind == N_INTERFACE ||
             (node->kind == N_TYPE && (node->flags & F_TEMPLATE)))) ||
           (first->kind == N_TYPE && (first->flags & F_TEMPLATE) &&
            node->kind == N_INTERFACE))) {
        if (first == node) {
          return s;
        }
        if (!merge_parameters(first, node)) {
          /* Check this body against its own parameters, even after an invalid
           * merge. An undeclared name in a later member still needs reporting. */
          return frontend_declare(f, frontend_scope(f, scope, NULL), name, node, 1);
        }
        Node **tail = &first->annotation->items;
        while (*tail) {
          tail = &(*tail)->next;
        }
        *tail = node->annotation->items;
        /* Call and construct signatures have a separate overload list. */
        if (node->annotation->a && node->annotation->a->kind == N_TYPE_FUNCTION) {
          Node **signature = &first->annotation->a;
          while (*signature && *signature != node->annotation->a) {
            signature = &(*signature)->next;
          }
          *signature = node->annotation->a;
        }
        /* The constructor points directly at its instance shape. If the
         * interface was bound first, share the merged members with that shape. */
        if (node->kind == N_TYPE) {
          node->annotation->items = first->annotation->items;
          node->annotation->a = first->annotation->a;
          first->annotation = node->annotation;
        }
        if (first->kind == N_TYPE && node->kind == N_INTERFACE && node->a) {
          first->name_start = node->name_start;
        }
        if (node->a && first->a) {
          Node *both = source_node(node->source, N_TYPE_INTERSECTION, node->start);
          both->a = first->a;
          both->b = node->a;
          first->a = both;
        } else if (node->a) {
          first->a = node->a;
        }
        return s;
      }
      /* Ambient function declarations repeat under one name as overloads.
       * Chain the signatures so calls consider every declaration. */
      if (!is_type && first && first->kind == N_BIND && node->kind == N_BIND &&
          (first->flags & node->flags & F_AMBIENT) &&
          (first->flags & node->flags & F_TEMPLATE) && first->annotation &&
          node->annotation && first->annotation->kind == N_TYPE_FUNCTION &&
          node->annotation->kind == N_TYPE_FUNCTION && !first->b && !node->b) {
        Node **tail = &first->annotation->next;
        while (*tail) {
          tail = &(*tail)->next;
        }
        *tail = node->annotation;
        return s;
      }
      Node *first_class =
          first && first->kind == N_BIND ? parse_class_factory(first->b) : NULL;
      Node *next_class =
          node && node->kind == N_BIND ? parse_class_factory(node->b) : NULL;
      int class_values = !is_type && first_class && next_class &&
                         (first_class->flags & next_class->flags & F_CLASS);
      if (!is_type && first && node && first->kind == N_BIND && node->kind == N_BIND &&
          (first->flags & node->flags & F_AMBIENT)) {
        Symbol *instance = frontend_find(scope, name, 1);
        Node *shape = instance && instance->declaration
                          ? instance->declaration->annotation
                          : NULL;
        class_values |=
            shape && (shape->flags & F_CLASS) && first->annotation &&
            node->annotation && first->annotation->a && node->annotation->a &&
            (first->annotation->a->flags & node->annotation->a->flags & F_CONSTRUCT);
      }
      /* Type aliases have no declaration merging. Diagnose each name and
       * retain the second body for its own independent checks. */
      if (is_type == 1 && first && node && first != node && first->kind == N_TYPE &&
          node->kind == N_TYPE && first->name_start && node->name_start &&
          !((first->flags | node->flags) & (F_ENUM | F_TEMPLATE))) {
        source_diagnostic(first->source, first->name_start,
                          "TS2300: Duplicate identifier '%s'.", name);
        source_diagnostic(node->source, node->name_start,
                          "TS2300: Duplicate identifier '%s'.", name);
        return frontend_declare(f, frontend_scope(f, scope, NULL), name, node, is_type);
      }
      /* Duplicate class declarations cannot merge, but their bodies still need
       * independent checking. Keep name lookup on the first declaration. */
      if (class_values ||
          (is_type && first && node && first->kind == N_TYPE && node->kind == N_TYPE &&
           (first->flags & node->flags & F_TEMPLATE) && first->annotation &&
           node->annotation &&
           (first->annotation->flags & node->annotation->flags & F_CLASS))) {
        source_diagnostic(first->source,
                          class_values ? first->a->start
                                       : first->annotation->name_start,
                          "TS2300: Duplicate identifier '%s'.", name);
        source_diagnostic(node->source,
                          class_values ? node->a->start : node->annotation->name_start,
                          "TS2300: Duplicate identifier '%s'.", name);
        return frontend_declare(f, frontend_scope(f, scope, NULL), name, node, is_type);
      }
      if (!is_type && node->kind == N_BIND && !(node->flags & F_VAR) &&
          !(node->b && (node->b->flags & F_CLASS))) {
        source_error(node->source, node->start,
                     "TS2451: cannot redeclare block-scoped variable %s", name);
      }
      source_error(node->source, node->start, "TS2300: duplicate binding %s", name);
    }
  }
  Symbol *s = source_alloc(&f->arena, sizeof *s);
  s->name = name;
  s->declaration = node;
  s->scope = scope;
  s->is_type = is_type;
  s->builtin = -1;
  s->slot = -1;
  /* The qualified name was predeclared in the enclosing scope. Local uses
   * must see all its reopenings, but exported signatures can mention private
   * names from the namespace body that declared them. */
  if (is_type && node && (node->kind == N_INTERFACE || node->kind == N_TYPE) &&
      node->d && (node->d->flags & F_NAMESPACE) && node->d->symbol) {
    s->alias = frontend_resolve(node->d->symbol);
    if (!(node->flags & F_NAMESPACE) && !s->alias->declaration->annotation->scope) {
      s->alias->declaration->annotation->scope = scope;
    }
  }
  insert_symbol(f, scope, s);
  return s;
}

Symbol *frontend_find(Scope *scope, const char *name, int is_type) {
  while (scope) {
    /* Instance fields retain the class receiver, private slots and generated
     * keys. Ordinary free variables bypass the constructor's locals, even
     * when the read is in an arrow or in a deferred super() initializer. */
    if (scope->field_outer && !is_type && name[0] != '#' && name[0] != '[' &&
        strcmp(name, "this") && strcmp(name, "super")) {
      scope = scope->field_outer;
      continue;
    }
    for (Symbol *s = scope_candidates(scope, name); s;
         s = scope->buckets ? s->bucket_next : s->next) {
      if (s->is_type == is_type && !strcmp(s->name, name)) {
        return s;
      }
    }
    scope = scope->parent;
  }
  return NULL;
}

Symbol *frontend_resolve(Symbol *s) {
  while (s && s->alias) {
    s = s->alias;
  }
  return s;
}

/* Resolve imports and diagnostics against real paths. Only the input stream
   changes for an editor buffer, including relative C includes and styles. */
FILE *frontend_open(Frontend *f, const char *path) {
  if (f->overlays) {
    char *resolved = host_realpath(path);
    if (resolved) {
      for (SourceOverlay *item = f->overlays; item; item = item->next) {
        if (!strcmp(resolved, item->path)) {
          free(resolved);
          return host_stream_input(item->text, item->length);
        }
      }
      free(resolved);
    }
  }
  return host_fopen(path, "rb");
}

char *frontend_read_source(Frontend *f, const char *path, size_t *size) {
  FILE *in = frontend_open(f, path);
  if (!in) {
    zx_error("cannot open source %s", path);
  }
  if (fseek(in, 0, SEEK_END) || ftell(in) < 0) {
    zx_error("cannot size source %s", path);
  }
  long length = ftell(in);
  rewind(in);
  char *text = source_alloc(&f->arena, (size_t)length + 1);
  if (fread(text, 1, length, in) != (size_t)length || fclose(in)) {
    zx_error("cannot read source %s", path);
  }
  *size = length;
  return text;
}

static int ends(const char *s, const char *suffix) {
  size_t a = strlen(s), b = strlen(suffix);
  return a >= b && !strcmp(s + a - b, suffix);
}

int frontend_relative_script(const char *name) {
  return (!strncmp(name, "./", 2) || !strncmp(name, "../", 3)) &&
         (ends(name, ".js") || ends(name, ".mjs") || ends(name, ".jsx"));
}

#define PACKAGE_ID "package://"

/* Keep filesystem paths for resolution and diagnostics. Only the serialized
   identity uses the most specific package root instead of the build layout. */
static const char *module_id(Frontend *f, const char *path) {
  const char *package = NULL;
  size_t prefix = 0;
  for (PackageSource *s = f->package_sources; s; s = s->next) {
    size_t n = strlen(s->directory);
    if (n > prefix && !strncmp(path, s->directory, n) && path[n] == '/') {
      package = s->name;
      prefix = n;
    }
  }
  if (package) {
    size_t size = sizeof(PACKAGE_ID) + strlen(package) + strlen(path + prefix);
    char *id = source_alloc(&f->arena, size);
    snprintf(id, size, PACKAGE_ID "%s%s", package, path + prefix);
    return id;
  }
  const char *base = f->entry_dir;
  size_t length = strlen(base);
  if (!strncmp(path, base, length) && path[length] == '/') {
    return path + length + 1;
  }
  size_t root = host_root_length(path);
  if (root != host_root_length(base) || strncmp(path, base, root)) {
    return path;
  }
  size_t common = 0;
  for (size_t i = 0; base[i] && path[i] && base[i] == path[i]; i++) {
    if (base[i] == '/') {
      common = i + 1;
    }
  }
  size_t parents = 0;
  for (const char *p = base + common; *p; p++) {
    if (*p == '/') {
      parents++;
    }
  }
  if (base[common]) {
    parents++;
  }
  size_t size = parents * 3 + strlen(path + common) + 1;
  char *out = source_alloc(&f->arena, size);
  for (size_t i = 0; i < parents; i++) {
    strcat(out, "../");
  }
  strcat(out, path + common);
  return out;
}

static char *resolve_path(Frontend *f, SourceModule *from, Node *node, const char *name,
                          int source) {
  if (name[0] != '.' && !host_absolute(name)) {
    PackageImport kind = PACKAGE_SOURCE;
    if (!source) {
      kind = PACKAGE_RESOURCE;
    } else if (node->flags & F_TYPE_ONLY) {
      kind = PACKAGE_TYPES;
    }
    return package_resolve(f, name, kind);
  }
  if (name[0] != '.' && !source) {
    source_error(node->source, node->start, "module imports must be relative: %s",
                 name);
  }
  const char *slash = strrchr(from->path, '/');
  size_t dir = host_absolute(name) ? 0 : (size_t)(slash - from->path) + 1;
  size_t n = dir + strlen(name) + 12;
  char *candidate = source_alloc(&f->arena, n);
  memcpy(candidate, from->path, dir);
  strcpy(candidate + dir, name);
  char *resolved = host_realpath(candidate);
  HostFileInfo status;
  if (resolved && (host_stat(resolved, 1, &status) || status.kind != HOST_FILE)) {
    free(resolved);
    resolved = NULL;
  }
  /* A missing dynamic target rejects when requested. Do not search for
   * other extensions or turn the request into a static link error. */
  if (!resolved && (node->flags & F_ASYNC) && !node->items) {
    return NULL;
  }
  if (!resolved && source) {
    size_t length = strlen(candidate);
    strcpy(candidate + length, ".ts");
    resolved = host_realpath(candidate);
    if (!resolved) {
      strcpy(candidate + length, ".tsx");
      resolved = host_realpath(candidate);
    }
    if (!resolved) {
      strcpy(candidate + length, "/index.ts");
      resolved = host_realpath(candidate);
    }
    if (!resolved) {
      strcpy(candidate + length, ".c");
      resolved = host_realpath(candidate);
    }
    if (!resolved) {
      strcpy(candidate + length, "/index.c");
      resolved = host_realpath(candidate);
    }
  }
  if (!resolved) {
    source_error(node->source, node->start, "module or resource does not exist: %s",
                 name);
  }
  char *path = source_text(&f->arena, resolved, strlen(resolved));
  free(resolved);
  return path;
}

static void append_module(Frontend *f, SourceModule *m) {
  ZxProgram *p = &f->runtime->program;
  m->index = p->module_count++;
  p->modules = grow(p->modules, p->module_count, sizeof *p->modules);
  memset(&p->modules[m->index], 0, sizeof *p->modules);
  uint32_t id = frontend_name(f, module_id(f, m->path));
  p->modules[m->index].id = id;
  /* A compiled Java client can include a class now supplied by source.
   * Keep the original module until its global references can be relocated. */
  if (ends(m->path, ".java")) {
    for (int i = 0; i < m->index; i++) {
      if (p->modules[i].id == id) {
        frontend_bind_package(f, i, m);
      }
    }
  }
}

/* Package IDs already identify the same module across independently built
 * images. Rebase only filesystem IDs, even if their source is no longer present. */
static uint32_t binary_module_id(Frontend *f, SourceModule *m, ZxValue id) {
  char *name = zx_to_utf8(f->runtime, id);
  if (!strncmp(name, PACKAGE_ID, sizeof(PACKAGE_ID) - 1)) {
    uint32_t index = frontend_name(f, name);
    free(name);
    return index;
  }
  const char *origin = m->image_origin;
  size_t base = (size_t)(strrchr(origin, '/') - origin);
  char *joined = source_alloc(&f->arena, base + strlen(name) + 2);
  if (host_absolute(name)) {
    strcpy(joined, name);
  } else {
    memcpy(joined, origin, base);
    joined[base] = '/';
    strcpy(joined + base + 1, name);
  }
  free(name);
  char *path = source_alloc(&f->arena, strlen(joined) + 2), *save;
  host_normalize(joined);
  size_t root = host_root_length(joined), length = root;
  memcpy(path, joined, root);
  for (char *part = strtok_r(joined + root, "/", &save); part;
       part = strtok_r(NULL, "/", &save)) {
    if (!strcmp(part, ".")) {
      continue;
    }
    if (!strcmp(part, "..")) {
      while (length > root && path[length - 1] != '/') {
        length--;
      }
      if (length > root) {
        length--;
      }
      continue;
    }
    if (length > root) {
      path[length++] = '/';
    }
    size_t count = strlen(part);
    memcpy(path + length, part, count);
    length += count;
  }
  path[length] = 0;
  /* A loose image's filesystem IDs live in that image's namespace: scoping
     them by the image path keeps the imported modules distinct from the
     importing program's own modules even when both carry the same entry
     name, while repeated imports of one image still share their modules. */
  const char *identity = module_id(f, path);
  char *scoped = source_alloc(&f->arena, strlen(m->path) + strlen(identity) + 2);
  sprintf(scoped, "%s?%s", m->path, identity);
  /* The absolute image path stays in the ID: relative IDs from two images
     in different directories could otherwise read as the same module. */
  return frontend_name(f, scoped);
}

static int binary_resource_equal(const ZxResource *a, const ZxResource *b) {
  return a->length == b->length && !strcmp(a->mime, b->mime) &&
         !memcmp(a->bytes, b->bytes, a->length);
}

static void binary_conflict(Frontend *f, SourceModule *m, uint32_t module,
                            const char *detail) {
  ZxProgram *p = &f->runtime->program;
  char *name = zx_to_utf8(f->runtime, p->strings[p->modules[module].id]);
  source_error(&m->source, 0, "conflicting compiled copies of a shared module: %s (%s)",
               name, detail);
}

/* The merge remaps descriptor names through the import's string map. The
   reader guarantees every name position indexes the image's string table. */
static uint32_t binary_string_ref(void *ctx, uint32_t index) {
  return ((uint32_t *)ctx)[index];
}

static void binary_module(Frontend *f, SourceModule *m, ZxRuntime *given) {
  ZxRuntime local = {0};
  ZxRuntime *input = given ? given : &local;
  if (!given) {
    zx_load_file(input, m->path);
  }
  SourceModule **targets = frontend_package_imports(f, input);
  ZxProgram *p = &f->runtime->program, *q = &input->program;
  uint32_t *strings = source_alloc(&f->arena, q->string_count * sizeof *strings);
  for (uint32_t i = 0; i < q->string_count; i++) {
    strings[i] =
        frontend_units(f, q->strings[i].heap->text, q->strings[i].heap->length);
  }
  /* Imported types ride their image's descriptor table: the table merges
     into this program's with string references remapped, so the built
     image stays self-contained and its exports can name imported shapes. */
  uint32_t descriptor_base = p->descriptor_words;
  type_records_merge(p, q, binary_string_ref, strings);
  uint32_t mb = p->module_count, fb = p->function_count, rb = p->resource_count;
  uint32_t *modules = source_alloc(&f->arena, q->module_count * sizeof *modules);
  uint32_t *functions = source_alloc(&f->arena, q->function_count * sizeof *functions);
  for (uint32_t i = 0; i < q->module_count; i++) {
    uint32_t id = targets[i] ? strings[q->modules[i].id]
                             : binary_module_id(f, m, q->strings[q->modules[i].id]);
    uint32_t index = targets[i] ? p->module_count : 0;
    while (index < p->module_count && p->modules[index].id != id) {
      index++;
    }
    /* The source can also precede the client in the import list. Only
     * inspect source modules when an embedded dependency actually collided. */
    if (index < p->module_count && i != q->root) {
      for (SourceModule *src = f->modules; src; src = src->next) {
        if (src->index >= 0 && p->modules[src->index].id == id &&
            ends(src->path, ".java")) {
          targets[i] = src;
          index = p->module_count;
          break;
        }
      }
    }
    if (targets[i]) {
      frontend_bind_package(f, index, targets[i]);
    }
    modules[i] = index;
    if (index == p->module_count) {
      p->module_count++;
      p->modules = grow(p->modules, p->module_count, sizeof *p->modules);
      p->modules[index] = (ZxModule){.id = id};
    }
  }
  for (uint32_t i = 0; i < q->function_count; i++) {
    uint32_t module = q->functions[i].module, index = 0;
    if (modules[module] < mb) {
      uint32_t ordinal = 0;
      for (uint32_t j = 0; j < i; j++) {
        ordinal += q->functions[j].module == module;
      }
      for (; index < fb; index++) {
        if (p->functions[index].module == modules[module]) {
          if (!ordinal) {
            break;
          }
          ordinal--;
        }
      }
      if (index == fb) {
        binary_conflict(f, m, modules[module], "missing function");
      }
    } else {
      index = p->function_count++;
    }
    functions[i] = index;
  }
  for (uint32_t i = 0; i < q->module_count; i++) {
    ZxModule *old = &p->modules[modules[i]], value = q->modules[i];
    value.id = old->id;
    value.init = functions[value.init];
    value.globals = NULL;
    if (modules[i] < mb && (old->slots != value.slots || old->init != value.init ||
                            old->export_count != value.export_count)) {
      binary_conflict(f, m, modules[i], "module layout");
    }
    if (modules[i] < mb) {
      uint32_t before = 0, incoming = 0;
      for (uint32_t j = 0; j < fb; j++) {
        before += p->functions[j].module == modules[i];
      }
      for (uint32_t j = 0; j < q->function_count; j++) {
        incoming += q->functions[j].module == i;
      }
      if (before != incoming) {
        binary_conflict(f, m, modules[i], "function count");
      }
    }
    value.exports =
        calloc(value.export_count ? value.export_count : 1, sizeof *value.exports);
    if (!value.exports) {
      zx_error("out of memory");
    }
    for (uint32_t j = 0; j < value.export_count; j++) {
      value.exports[j] = q->modules[i].exports[j];
      value.exports[j].name = strings[value.exports[j].name];
      if (value.exports[j].descriptor != UINT32_MAX) {
        value.exports[j].descriptor += descriptor_base;
      }
      if (modules[i] < mb && (old->exports[j].name != value.exports[j].name ||
                              old->exports[j].slot != value.exports[j].slot ||
                              old->exports[j].type != value.exports[j].type)) {
        binary_conflict(f, m, modules[i], "export layout");
      }
    }
    if (modules[i] < mb) {
      if ((old->types == NULL) != (value.types == NULL) ||
          (old->types && memcmp(old->types, value.types, value.slots))) {
        binary_conflict(f, m, modules[i], "module slot types");
      }
      free(value.exports);
    } else {
      if (value.types) {
        unsigned char *types = malloc(value.slots ? value.slots : 1);
        if (!types) {
          zx_error("out of memory");
        }
        memcpy(types, value.types, value.slots);
        value.types = types;
      }
      *old = value;
    }
  }
  p->functions = grow(p->functions, p->function_count, sizeof *p->functions);
  for (uint32_t i = 0; i < q->function_count; i++) {
    ZxFunction value = q->functions[i];
    value.name = strings[value.name];
    value.module = modules[value.module];
    zx_link_debug_strings(&value, strings, q->string_count, 1);
    value.types = NULL;
    value.parameters = malloc(value.arity ? value.arity : 1);
    if (!value.parameters) {
      zx_error("out of memory");
    }
    memcpy(value.parameters, q->functions[i].parameters, value.arity);
    if (value.signature) {
      value.signature = malloc((size_t)value.arity + 1);
      if (!value.signature) {
        zx_error("out of memory");
      }
      memcpy(value.signature, q->functions[i].signature, (size_t)value.arity + 1);
    }
    /* The editable copy below owns each instruction's operands separately. */
    value.packed_operands = 0;
    value.code = calloc(value.length, sizeof *value.code);
    if (!value.code) {
      zx_error("out of memory");
    }
    for (uint32_t j = 0; j < value.length; j++) {
      ZxInstruction op = q->functions[i].code[j];
      op.args = malloc(op.count * sizeof *op.args);
      if (!op.args) {
        zx_error("out of memory");
      }
      memcpy(op.args, q->functions[i].code[j].args, op.count * sizeof *op.args);
      uint32_t *a = op.args;
      frontend_link_strings(op, strings, q->string_count, 1);
      if (op.op == ZX_OP_RESOURCE) {
        a[1] += rb;
      }
      if (op.op == ZX_OP_CLOSURE || op.op == ZX_OP_DIRECT) {
        a[1] = functions[a[1]];
      }
      if (op.op == ZX_OP_GLOBAL_GET) {
        a[1] = modules[a[1]];
      }
      if (op.op == ZX_OP_GLOBAL_SET) {
        a[0] = modules[a[0]];
      }
      value.code[j] = op;
    }
    if (functions[i] < fb) {
      ZxFunction *old = &p->functions[functions[i]];
      if (old->name != value.name || old->module != value.module ||
          old->arity != value.arity || old->result != value.result ||
          old->captures != value.captures || old->locals != value.locals ||
          old->registers != value.registers || old->length != value.length ||
          memcmp(old->parameters, value.parameters, value.arity)) {
        char detail[512];
        char *before_name = zx_to_utf8(f->runtime, p->strings[old->name]);
        char *incoming_name = zx_to_utf8(f->runtime, p->strings[value.name]);
        snprintf(detail, sizeof detail,
                 "function metadata %s/%s: arity %u/%u, result %u/%u, captures %u/%u, "
                 "locals %u/%u, registers %u/%u, length %u/%u",
                 before_name, incoming_name, old->arity, value.arity, old->result,
                 value.result, old->captures, value.captures, old->locals, value.locals,
                 old->registers, value.registers, old->length, value.length);
        free(before_name);
        free(incoming_name);
        binary_conflict(f, m, value.module, detail);
      }
      for (uint32_t j = 0; j < value.length; j++) {
        ZxInstruction *a = &old->code[j], *b = &value.code[j];
        if (a->op != b->op || a->count != b->count) {
          binary_conflict(f, m, value.module, "instruction shape");
        }
        if (a->op == ZX_OP_RESOURCE) {
          if (a->args[0] != b->args[0] ||
              !binary_resource_equal(&p->resources[a->args[1]],
                                     &q->resources[b->args[1] - rb])) {
            binary_conflict(f, m, value.module, "resource contents");
          }
        } else if (memcmp(a->args, b->args, a->count * sizeof *a->args)) {
          binary_conflict(f, m, value.module, "instruction operands");
        }
        free(b->args);
      }
      free(value.code);
      free(value.parameters);
      free(value.signature);
    } else {
      p->functions[functions[i]] = value;
    }
  }
  if (q->resource_count) {
    p->resource_count += q->resource_count;
    p->resources = grow(p->resources, p->resource_count, sizeof *p->resources);
  }
  for (uint32_t i = 0; i < q->resource_count; i++) {
    ZxResource r = q->resources[i];
    r.mime = strdup(r.mime);
    r.bytes = malloc(r.length ? r.length : 1);
    if (!r.mime || !r.bytes) {
      zx_error("out of memory");
    }
    memcpy(r.bytes, q->resources[i].bytes, r.length);
    r.value = zx_void();
    p->resources[rb + i] = r;
  }
  m->index = modules[q->root];
  ZxModule *root = &p->modules[m->index];
  for (uint32_t i = 0; i < root->export_count; i++) {
    ZxExport *e = &root->exports[i];
    char *name = zx_to_utf8(f->runtime, p->strings[e->name]);
    Symbol *s = frontend_find(m->scope, name, 0);
    if (!s || !(s->declaration->flags & F_EXPORT)) {
      source_error(&m->source, 0, "binary export %s was not bound by its descriptor",
                   name);
    }
    free(name);
    s = frontend_resolve(s);
    s->slot = e->slot;
    s->module = m;
  }
  if (!given) {
    zx_dispose(input);
  }
}

static SourceModule *load_module(Frontend *, const char *, Scope *, int, const char *);

/* A declared-public C module's public types as TypeScript text: the same
   declared walk that fills the descriptor table, printed from the finished
   records with the module's own declared types as roots. The synthetic
   "#types" module then loads from this text, so the hand-written
   zxv_type_source text disappears and the C declarations stay the single
   source of truth. open_memstream does not exist on Windows, so that build
   formats through a temporary file. Returns NULL when the module declares
   no public types at all. */
static char *declared_types_text(Frontend *f, SourceModule *m, C99 *c) {
  ZxRuntime *runtime = f->runtime;
  /* The recorder interns into the program's shared descriptor table and
     the walk's descriptors stay interned: the synthetic module this text
     loads declares symbols that ride on them, so rolling the count back
     would let a later walk re-intern over the range and leave those
     references dangling. A later walk interns the same shapes again and
     the table simply carries both copies. */
  TypeRecorder *records = type_records_start(runtime);
  type_records_c99(records, f, m, c);
  uint32_t root_count = 0;
  /* Snapshot the declared roots before finish frees the capture map. */
  uint32_t *roots = type_records_declared(records, &root_count);
  ZxModule public = {0};
  for (CExport *e = c->exports; e; e = e->next) {
    uint32_t descriptor = type_records_signature(records, e->name);
    if (descriptor == UINT32_MAX) {
      continue;
    }
    public.exports =
        grow(public.exports, public.export_count + 1, sizeof *public.exports);
    public.exports[public.export_count++] = (ZxExport){
        .name = frontend_string(f, e->name, strlen(e->name)), .descriptor = descriptor};
  }
  type_records_finish(records);
  if (!root_count && !public.export_count) {
    free(roots);
    return NULL;
  }
  /* Project this module's descriptors before its exports join the live root. */
  ZxRuntime view = {.program = runtime->program};
  view.program.modules = &public;
  view.program.module_count = 1;
  view.program.root = 0;
  char *text = NULL;
  size_t length = 0;
  FILE *out;
#ifndef _WIN32
  out = open_memstream(&text, &length);
  if (!out) {
    zx_error("cannot format the module's declared public types");
  }
  type_views_ts_roots(&view, out, roots, root_count);
  fclose(out);
#else
  out = tmpfile();
  if (!out) {
    zx_error("cannot format the module's declared public types");
  }
  type_views_ts_roots(&view, out, roots, root_count);
  long size = ftell(out);
  if (size < 0) {
    zx_error("cannot size the module's declared public types");
  }
  fseek(out, 0, SEEK_SET);
  text = malloc((size_t)size + 1);
  if (!text) {
    zx_error("cannot store the module's declared public types");
  }
  length = fread(text, 1, (size_t)size, out);
  text[length] = 0;
  fclose(out);
#endif
  free(public.exports);
  free(roots);
  return text;
}

/* A binary import binds its types from the image's descriptor table: the
   descriptors are the public type source for every consumer language, and
   no declaration file takes part. */
static void binary_types(Frontend *f, SourceModule *m, ZxRuntime *input) {
  m->image_origin = m->path;
  const char *origin = package_image_origin(f, m->path);
  if (origin) {
    m->image_origin = origin;
  }
  ZxProgram *q = &input->program;
  if (q->root >= q->module_count) {
    return;
  }
  ZxModule *root = &q->modules[q->root];
  m->type_exports = frontend_scope(f, m->scope, NULL);
  TypeViews *bound = type_records_bind(f, input, m->type_exports);
  for (uint32_t i = 0; i < root->export_count; i++) {
    ZxExport *e = &root->exports[i];
    char *name = zx_to_utf8(f->runtime, q->strings[e->name]);
    Type *t = type_records_bound(bound, e->descriptor);
    if (!t) {
      source_error(&m->source, 0,
                   "binary export %s carries no type descriptor; rebuild the "
                   "library with a current compiler",
                   name);
    }
    Node *n = source_node(&m->source, N_NAME, 0);
    n->text = source_text(&f->arena, name, strlen(name));
    n->flags = F_EXPORT;
    Symbol *s = frontend_declare(f, m->scope, n->text, n, 0);
    s->module = m;
    s->type = t;
    free(name);
  }
  type_records_unbind(bound);
}

// Type re-exports are visible to importers without creating lexical bindings or
// promoting their dependencies to runtime modules.
static Symbol *module_export(SourceModule *m, const char *name, int is_type) {
  Symbol *s =
      is_type && m->type_exports ? frontend_find(m->type_exports, name, 1) : NULL;
  if (s) {
    return s;
  }
  s = frontend_find(m->scope, name, is_type);
  if (!s || s->scope != m->scope ||
      ((m->tree || is_type) && !(s->declaration->flags & F_EXPORT))) {
    return NULL;
  }
  return s;
}

/* A module loaded only for its types declares class instance types in its
 * query scope. */
static Symbol *type_export(SourceModule *m, const char *name) {
  Symbol *s = module_export(m, name, 1);
  if (!s && m->scope->queries) {
    s = frontend_find(m->scope->queries, name, 1);
    if (s && (s->scope != m->scope->queries || !(s->declaration->flags & F_EXPORT))) {
      s = NULL;
    }
  }
  return s;
}

static void import_type_alias(Frontend *f, SourceModule *m, Node *binding,
                              const char *name, Symbol *original) {
  Symbol *existing = frontend_find(m->scope, name, 1);
  if (existing && existing->scope == m->scope && existing->declaration == binding) {
    return;
  }
  frontend_declare(f, m->scope, name, binding, 1)->alias = original;
}

/* A value import also brings the type exported under the same name, such as
 * the instance type of a class. */
static void import_instance_type(Frontend *f, SourceModule *m, SourceModule *dependency,
                                 Node *binding) {
  Symbol *instance = type_export(dependency, binding->text);
  if (instance) {
    import_type_alias(f, m, binding, binding->a->text, instance);
  }
}

/* The types a namespace exports are declared beside it as Namespace.Member.
 * Importing the namespace brings them under its local name. */
static void import_namespace_types(Frontend *f, SourceModule *m,
                                   SourceModule *dependency, Node *binding) {
  size_t prefix = strlen(binding->text);
  for (Symbol *s = dependency->scope->symbols; s; s = s->next) {
    if (s->is_type != 1 || strncmp(s->name, binding->text, prefix) ||
        s->name[prefix] != '.') {
      continue;
    }
    size_t size = strlen(binding->a->text) + strlen(s->name + prefix) + 1;
    char *name = source_alloc(&f->arena, size);
    snprintf(name, size, "%s%s", binding->a->text, s->name + prefix);
    import_type_alias(f, m, binding, name, s);
  }
}

/* A star import qualifies every exported type with the local module name.
 * Include re-exports and class instances from dependencies loaded for types. */
static void import_module_types(Frontend *f, SourceModule *m, Node *binding,
                                SourceModule *dependency) {
  Scope *scopes[] = {dependency->scope, dependency->type_exports,
                     dependency->scope->queries};
  const char *prefix = binding->a->text;
  for (size_t i = 0; i < 3; i++) {
    for (Symbol *s = scopes[i] ? scopes[i]->symbols : NULL; s; s = s->next) {
      if (s->is_type != 1 || type_export(dependency, s->name) != s) {
        continue;
      }
      size_t size = strlen(prefix) + strlen(s->name) + 2;
      char *name = source_alloc(&f->arena, size);
      snprintf(name, size, "%s.%s", prefix, s->name);
      import_type_alias(f, m, binding, name, s);
    }
  }
}

static void import_namespace(Frontend *f, SourceModule *m, Node *binding,
                             SourceModule *dependency) {
  size_t index = 0;
  Node **tail = &binding->b->items;
  for (Symbol *s = dependency->scope->symbols; s; s = s->next) {
    if (s->is_type || (dependency->tree && !(s->declaration->flags & F_EXPORT))) {
      continue;
    }
    char *alias = source_alloc(&f->arena, 72);
    snprintf(alias, 72, "[[Namespace%zu.%zu]]", binding->start, index++);
    Symbol *local = frontend_declare(f, m->scope, alias, binding, 0);
    local->alias = s;
    Node *property = *tail = source_node(&m->source, N_PROPERTY, binding->start);
    property->text = s->name;
    property->a = source_node(&m->source, N_NAME, binding->start);
    property->a->text = alias;
    tail = &property->next;
  }
}

static int type_mentions(Node *type, const char *name) {
  for (Node *n = type; n; n = n->next) {
    if ((n->kind == N_TYPE_NAME || n->kind == N_TYPE_QUERY) && n->text &&
        !strcmp(n->text, name)) {
      return 1;
    }
    if (type_mentions(n->annotation, name) || type_mentions(n->items, name) ||
        type_mentions(n->a, name) || type_mentions(n->b, name) ||
        type_mentions(n->c, name) || type_mentions(n->d, name) ||
        type_mentions(n->type_parameters, name)) {
      return 1;
    }
  }
  return 0;
}

/* Whether a tree names a binding as a value, a type or a namespace
 * qualifier. A nested declaration of the same name counts as a use. */
static int names_binding(Node *tree, const char *name) {
  size_t length = strlen(name);
  for (Node *n = tree; n; n = n->next) {
    if (n->text &&
        (n->kind == N_NAME || n->kind == N_TYPE_NAME || n->kind == N_TYPE_QUERY) &&
        !strncmp(n->text, name, length) &&
        (!n->text[length] || (n->kind != N_NAME && n->text[length] == '.'))) {
      return 1;
    }
    if (names_binding(n->annotation, name) || names_binding(n->items, name) ||
        names_binding(n->a, name) || names_binding(n->b, name) ||
        names_binding(n->c, name) || names_binding(n->d, name) ||
        names_binding(n->type_parameters, name)) {
      return 1;
    }
  }
  return 0;
}

static int declares_binding(Node *tree, const char *name) {
  for (Node *n = tree->items; n; n = n->next) {
    if ((n->kind == N_FUNCTION || n->kind == N_TYPE || n->kind == N_INTERFACE) &&
        n->text && !strcmp(n->text, name)) {
      return 1;
    }
    if (n->kind != N_VARIABLES && n->kind != N_IMPORT) {
      continue;
    }
    for (Node *b = n->items; b; b = b->next) {
      if (b->a && b->a->kind == N_NAME && b->a->text && !strcmp(b->a->text, name)) {
        return 1;
      }
    }
  }
  return 0;
}

/* A project source receives each [globals] name it uses and does not declare,
 * as if it imported that name from the mapped package entry. */
static void import_globals(Frontend *f, SourceModule *m) {
  if (!ends(m->path, ".ts") && !ends(m->path, ".tsx")) {
    return;
  }
  ZxValue globals = package_globals(f);
  if (globals.type != ZX_OBJECT || !globals.heap->length ||
      !package_project_source(f, m->path)) {
    return;
  }
  for (size_t i = 0; i < globals.heap->length; i++) {
    const char *name =
        package_string(f->runtime, &f->arena, globals.heap->keys[i], "global name");
    if (declares_binding(m->tree, name) || !names_binding(m->tree->items, name)) {
      continue;
    }
    Node *request = source_node(&m->source, N_IMPORT, 0);
    request->text =
        package_string(f->runtime, &f->arena, globals.heap->items[i], "global target");
    Node *binding = request->items = source_node(&m->source, N_BIND, 0);
    binding->text = name;
    binding->a = source_node(&m->source, N_NAME, 0);
    binding->a->text = name;
    request->next = m->tree->items;
    m->tree->items = request;
  }
}

/* A declaration-only visit follows references in signatures, not provider
   imports used by executable bodies. Promotion to a value revisits all edges. */
static int declaration_import(Node *tree, Node *request) {
  for (Node *binding = request->items; binding; binding = binding->next) {
    const char *name = binding->a->text;
    if (!name) {
      continue;
    }
    for (Node *n = tree->items; n; n = n->next) {
      if (n->kind == N_TYPE || n->kind == N_INTERFACE) {
        if (type_mentions(n->annotation, name) || type_mentions(n->a, name) ||
            type_mentions(n->type_parameters, name)) {
          return 1;
        }
      } else if (n->kind == N_EXPORT && !n->text && (n->flags & F_TYPE_ONLY)) {
        for (Node *item = n->items; item; item = item->next) {
          if (!strcmp(item->text, name)) {
            return 1;
          }
        }
      } else if ((n->flags & F_EXPORT) &&
                 (n->kind == N_FUNCTION || n->kind == N_VARIABLES)) {
        if (type_mentions(n->annotation, name)) {
          return 1;
        }
        for (Node *item = n->items; item; item = item->next) {
          if (type_mentions(item->annotation, name)) {
            return 1;
          }
        }
      }
    }
  }
  return 0;
}

/* The declared C type of one local of the initializer, searched through the
   statement tree. A declaration is a group CS_DECL without an ->expr whose
   per-declarator entries chain in ->list; each entry holds its CVar in
   ->expr and its own ->list is a parser bookkeeping snapshot of the group
   chain, never a subtree. */
static CType *local_type(CStmt *stmt, const char *name) {
  for (; stmt; stmt = stmt->next) {
    if (stmt->kind == CS_DECL && stmt->expr) {
      CVar *var = (CVar *)stmt->expr;
      if (!strcmp(var->name, name)) {
        return var->type;
      }
      continue;
    }
    CType *t = NULL;
    if (stmt->list && (t = local_type(stmt->list, name))) {
      return t;
    }
    if (stmt->body && (t = local_type(stmt->body, name))) {
      return t;
    }
    if (stmt->else_body && (t = local_type(stmt->else_body, name))) {
      return t;
    }
  }
  return NULL;
}

/* A C export callable from the host crosses the boundary as a dynamic
   value: its public contract accepts any argument count, and its result
   follows the declared C return type. */
static Type *exported_function_type(Frontend *f, CType *fn) {
  Type *host = frontend_primitive(f, ZX_FUNCTION);
  host->takes_arguments = 1;
  host->result = fn && fn->kind == C_FUNCTION && fn->base
                     ? c99_host_type(f, fn->base)
                     : frontend_primitive(f, TYPE_UNKNOWN);
  return host;
}

/* The inferred public type of one exported name: a defined function, a
   file-scope variable or a local of the module initializer. */
static Type *exported_name_type(Frontend *f, C99 *c, const char *name) {
  Type *t = NULL;
  for (CFn *fn = c->functions; fn && !t; fn = fn->next) {
    if (!strcmp(fn->name, name)) {
      t = exported_function_type(f, fn->type);
    }
  }
  for (CVar *var = c->file_scope->vars; var && !t; var = var->next) {
    if (!strcmp(var->name, name)) {
      t = var->type->kind == C_FUNCTION ? exported_function_type(f, var->type)
                                        : c99_host_type(f, var->type);
    }
  }
  if (!t && c->initializer && c->initializer->body) {
    CType *local = local_type(c->initializer->body, name);
    if (local) {
      t = c99_host_type(f, local);
    }
  }
  return t;
}

/* The inferred public type of one literal export value. */
static Type *exported_literal_type(Frontend *f, CExpr *expr) {
  if (expr->kind == CX_UNARY && expr->a &&
      (expr->a->kind == CX_INT || expr->a->kind == CX_FLOAT)) {
    expr = expr->a;
  }
  if (expr->kind == CX_STRING) {
    return frontend_primitive(f, ZX_STRING);
  }
  if (expr->kind == CX_INT || expr->kind == CX_FLOAT) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  return NULL;
}

/* A props literal exports a record of its constant key/value pairs. A
   field's presence is certain from its literal key; a value the source
   builds dynamically stays an honest unknown. */
static Type *exported_value_type(Frontend *f, C99 *c, CExpr *expr) {
  Type *t = exported_literal_type(f, expr);
  if (t) {
    return t;
  }
  if (expr->kind == CX_NAME) {
    return exported_name_type(f, c, expr->text);
  }
  if (expr->kind == CX_CALL && expr->import && expr->a && expr->a->kind == CX_NAME &&
      !strcmp(expr->a->text, "__zxv_import") && expr->args && expr->args->next) {
    /* An imported sibling export keeps the type its module publishes: the
       descriptor of a binary import, the inference of a source one. */
    Symbol *s = frontend_find(expr->import->scope, expr->args->next->text, 0);
    if (s && s->type) {
      return s->type;
    }
  }
  return frontend_primitive(f, TYPE_UNKNOWN);
}

static Type *exported_props_type(Frontend *f, C99 *c, CExpr *args) {
  Type *host = frontend_primitive(f, ZX_OBJECT);
  Symbol **tail = &host->properties;
  for (CExpr *arg = args; arg && arg->next; arg = arg->next->next) {
    if (arg->kind != CX_STRING) {
      return NULL;
    }
    Symbol *p = source_alloc(&f->arena, sizeof *p);
    *p = (Symbol){.name = arg->text, .type = exported_value_type(f, c, arg->next)};
    *tail = p;
    tail = &p->next;
  }
  return host;
}

/* The declared C type of one callable name: a defined function or a file
   scope prototype. */
static CType *declared_c_type(C99 *c, const char *name) {
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (!strcmp(fn->name, name)) {
      return fn->type;
    }
  }
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (!strcmp(var->name, name) && var->type->kind == C_FUNCTION) {
      return var->type;
    }
  }
  return NULL;
}

/* The inferred type of one exported value expression: literals, declared
   names, ABI value constructors, calls inferred from the callee's return
   type, and a conditional exporting a union of its arms. */
static Type *exported_constructor_type(Frontend *f, C99 *c, const char *op,
                                       CExpr *args);
static Type *exported_expr_type(Frontend *f, C99 *c, CExpr *expr) {
  if (!expr) {
    return NULL;
  }
  Type *t = exported_literal_type(f, expr);
  if (t) {
    return t;
  }
  if (expr->kind == CX_NAME) {
    return exported_name_type(f, c, expr->text);
  }
  if (expr->kind == CX_CALL && expr->a && expr->a->kind == CX_NAME) {
    t = exported_constructor_type(f, c, expr->a->text, expr->args);
    if (t) {
      return t;
    }
    CType *callee = declared_c_type(c, expr->a->text);
    if (callee && callee->kind == C_FUNCTION && callee->base) {
      /* A call exports the type of the value it returns. */
      return c99_host_type(f, callee->base);
    }
    return NULL;
  }
  if (expr->kind == CX_CONDITIONAL) {
    Type *left = exported_expr_type(f, c, expr->b);
    Type *right = exported_expr_type(f, c, expr->c);
    if (!left || !right) {
      return NULL;
    }
    return frontend_union(f, left, right);
  }
  return NULL;
}

/* A record or list constructor exports the runtime shape its ABI builds. */
static Type *exported_constructor_type(Frontend *f, C99 *c, const char *op,
                                       CExpr *args) {
  if (!strcmp(op, "__zxv_box")) {
    /* A boxed constant exports the type of its value. */
    return args && args->next ? exported_value_type(f, c, args->next) : NULL;
  }
  if (!strcmp(op, "__zxv_props") || !strcmp(op, "__zxv_record")) {
    return exported_props_type(f, c, args);
  }
  if (!strcmp(op, "__zxv_number")) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  if (!strcmp(op, "__zxv_decode_utf8") || !strcmp(op, "__zxv_string_from_utf8") ||
      !strcmp(op, "__zxv_to_string") || !strcmp(op, "__zxv_typeof")) {
    return frontend_primitive(f, ZX_STRING);
  }
  if (!strcmp(op, "__zxv_boolean")) {
    return frontend_primitive(f, ZX_BOOLEAN);
  }
  if (!strcmp(op, "__zxv_object")) {
    return frontend_primitive(f, ZX_OBJECT);
  }
  if (!strcmp(op, "__zxv_array")) {
    Type *element = frontend_primitive(f, TYPE_UNKNOWN);
    Type *list = frontend_primitive(f, ZX_ARRAY);
    list->element = element;
    return list;
  }
  if (!strcmp(op, "__zxv_list")) {
    Type *element = args ? exported_value_type(f, c, args)
                         : frontend_primitive(f, TYPE_UNKNOWN);
    Type *list = frontend_primitive(f, ZX_ARRAY);
    list->element = element;
    return list;
  }
  if (!strcmp(op, "__zxv_record")) {
    return exported_props_type(f, c, args);
  }
  return NULL;
}

static SourceModule *load_module(Frontend *f, const char *path, Scope *builtins,
                                 int runtime, const char *inline_source) {
  SourceModule *m = NULL;
  for (m = f->modules; m; m = m->next) {
    if (!strcmp(m->path, path)) {
      if (m->state == 1) {
        if (!runtime || (m->tree && frontend_javascript(m))) {
          return m;
        }
        source_error(&m->source, 0, "cyclic module initialization is unsupported");
      }
      if (!runtime || m->index >= 0) {
        return m;
      }
      if (ends(path, ".zx")) {
        binary_module(f, m, NULL);
        return m;
      }
      m->state = 1;
      goto imports;
    }
  }
  m = source_alloc(&f->arena, sizeof *m);
  m->path = source_text(&f->arena, path, strlen(path));
  m->index = -1;
  m->state = 1;
  m->source = (Source){m->path, NULL, 0, &f->arena};
  m->scope = frontend_scope(f, builtins, NULL);
  m->next = f->modules;
  f->modules = m;
  if (ends(path, ".zx")) {
    /* One decode serves both the type binding and the code merge. */
    ZxRuntime *input = calloc(1, sizeof *input);
    if (!input) {
      zx_error("out of memory");
    }
    zx_load_file(input, m->path);
    binary_types(f, m, input);
    if (runtime) {
      binary_module(f, m, input);
    }
    zx_dispose(input);
    free(input);
    m->state = 2;
    return m;
  }
  if (ends(path, ".css")) {
    /* A stylesheet required directly by Lua or C is an initializer-only
     * module. Use the normal resource import so each stylesheet runs once. */
    m->source.text = "";
    m->tree = source_node(&m->source, N_BLOCK, 0);
    m->tree->scope = m->scope;
    Node *style = m->tree->items = source_node(&m->source, N_IMPORT, 0);
    const char *base = strrchr(path, '/');
    char *relative = source_alloc(&f->arena, strlen(base) + 2);
    sprintf(relative, ".%s", base);
    style->text = relative;
    goto imports;
  }
  if (ends(path, ".lua")) {
    m->source.text = frontend_read_source(f, path, &m->source.length);
    m->lua = lua_parse_file(f, m);
    append_module(f, m);
    Node *n = source_node(&m->source, N_NAME, 0);
    n->text = "default";
    n->flags = F_EXPORT;
    Symbol *s = frontend_declare(f, m->scope, "default", n, 0);
    s->slot = 0;
    s->module = m;
    s->type = frontend_primitive(f, TYPE_ANY);
    m->state = 2;
    return m;
  }
  if (ends(path, ".c")) {
    m->source.text = frontend_read_source(f, path, &m->source.length);
    C99 *c = source_alloc(&f->arena, sizeof *c);
    c->frontend = f;
    c->module = m;
    c99_frontend(c);
    c99_lex(c, m->path, m->source.text, m->source.length);
    c99_preprocess(c);
    c99_parse(c);
    m->c99 = c;
    SourceModule *types = NULL;
    char *types_text = c->type_source;
    if (c->declared_public) {
      /* A converting module's own declarations win: the synthetic module
         generates from the declared walk instead of the hand-written
         text, exactly as the descriptor table does on the bindings side. */
      types_text = declared_types_text(f, m, c);
    }
    if (types_text) {
      /* The module's public types load as a synthetic TypeScript module
         beside the module itself. Source consumers then bind the declared
         shapes with full declaration semantics, matching the descriptor
         table a build records into the image. */
      char *id = source_alloc(&f->arena, strlen(m->path) + sizeof "#types");
      sprintf(id, "%s#types", m->path);
      types = load_module(f, id, builtins, 0, types_text);
      if (types_text != c->type_source) {
        /* The generated text is heap memory; load_module copied it into
           the frontend arena. The hand-written text lives in the C99
           node pool and must not be freed here. */
        free(types_text);
      }
      for (Node *n = types->tree->items; n; n = n->next) {
        /* An ambient `declare function` parses as a variables binding whose
           annotation carries the signature. */
        if (n->kind != N_TYPE && n->kind != N_INTERFACE &&
            !(n->kind == N_IMPORT && (n->flags & F_TYPE_ONLY)) &&
            !(n->kind == N_VARIABLES && (n->flags & F_AMBIENT))) {
          source_error(n->source, n->start, "expected type declarations only");
        }
      }
      /* The synthetic module never joins the runtime, so the normal check
         pass skips it. Check it here: only then do the declared signatures
         carry types and can override a C export's inferred public type. */
      frontend_check(f, types);
      m->scope->parent = types->scope;
      for (Symbol *s = types->scope->symbols; s; s = s->next) {
        if (s->is_type && (s->declaration->flags & F_EXPORT)) {
          frontend_declare(f, m->scope, s->name, s->declaration, 1)->alias = s;
        }
      }
    }
    for (CExport *binding = c->exports; binding; binding = binding->next) {
      Node *n = source_node(&m->source, N_NAME, 0);
      n->text = binding->name;
      n->flags = F_EXPORT;
      /* C publishes its types through inference from the exported C
         declaration; a written `declare function` narrows the inference. */
      CExpr *value = binding->call->args->next;
      SourceModule *imported = NULL;
      int takes_arguments = 0, host_op = 0;
      Type *t = NULL;
      if (value && value->kind == CX_CALL && value->a->kind == CX_NAME) {
        const char *op = value->a->text;
        if (!strcmp(op, "__zxv_bind")) {
          takes_arguments = 1;
          value = value->args;
        } else if (!strcmp(op, "__zxv_callback")) {
          /* A callback exports the C declaration it wraps. */
          value = value->args;
          while (value && value->kind != CX_NAME) {
            value = value->next;
          }
        } else if (!strcmp(op, "__zxv_native")) {
          /* A native operation is a host dispatch target: no C body exists
             to infer from, so the public type stays opaque. */
          host_op = 1;
        } else if (!strcmp(op, "__zxv_import")) {
          /* A re-export carries the imported sibling export's inferred
             type; the parse already loaded the sibling module. */
          imported = value->import;
          value = value->args && value->args->next ? value->args->next : NULL;
        } else {
          /* The value constructors of the module ABI build a known
             runtime shape; every other call infers from its callee. */
          t = exported_constructor_type(f, c, op, value->args);
          if (t) {
            value = NULL;
          }
        }
      }
      if (!host_op && !t && imported) {
        /* A re-export takes the sibling export's inferred type; the
           second argument names it as a literal. */
        Symbol *s = value ? frontend_find(imported->scope, value->text, 0) : NULL;
        if (!s) {
          source_error(&m->source, 0,
                       "cannot infer a public type for C export %s: %s is "
                       "not an export of %s",
                       binding->name, value ? value->text : "(missing)",
                       imported->path);
        }
        t = s->type;
        value = NULL;
      }
      if (!host_op && !t && value) {
        t = exported_expr_type(f, c, value);
      }
      if (host_op) {
        t = frontend_primitive(f, TYPE_UNKNOWN);
      }
      if (types) {
        /* A written `declare function` or `declare const` overrides the
           inferred public type, matching the descriptor the image records
           for the export. */
        Symbol *declared = frontend_find(types->scope, binding->name, 0);
        if (!declared && types->scope->queries) {
          declared = frontend_find(types->scope->queries, binding->name, 0);
        }
        if (declared && declared->type) {
          t = declared->type;
        }
      }
      if (!t) {
        source_error(&m->source, 0,
                     "cannot infer a public type for C export %s; export a "
                     "function or a variable",
                     binding->name);
      }
      /* A bound C callback observes the supplied argument array. Keep this
         property local to the export, even for a shared signature alias. */
      if (takes_arguments) {
        Type *bound = source_alloc(&f->arena, sizeof *bound);
        *bound = *t;
        bound->takes_arguments = 1;
        t = bound;
      }
      Symbol *s = frontend_declare(f, m->scope, n->text, n, 0);
      s->module = m;
      s->type = t;
    }
    append_module(f, m);
    for (CFn *fn = c->functions; fn; fn = fn->next) {
      if (!fn->defined || fn->is_static) {
        continue;
      }
      Node *n = source_node(&m->source, N_NAME, 0);
      n->text = fn->name;
      n->flags = F_EXPORT;
      Symbol *s = frontend_declare(f, m->scope, fn->name, n, 0);
      s->slot = 0;
      s->module = m;
      s->type = c99_host_type(f, fn->type);
    }
    m->state = 2;
    return m;
  }
  if (inline_source) {
    m->source.length = strlen(inline_source);
    m->source.text = source_text(&f->arena, inline_source, m->source.length);
  } else {
    m->source.text = frontend_read_source(f, path, &m->source.length);
  }
  m->script = f->website && (ends(path, ".js") || ends(path, ".mjs"));
  m->inline_script = inline_source != NULL;
  if (ends(path, ".json")) {
    zx_json_parse(f->runtime,
                  zx_utf8_bytes(f->runtime, m->source.text, m->source.length), 0);
  }
  m->tree = ends(path, ".html") || ends(path, ".htm") ? frontend_html(&m->source)
            : ends(path, ".java")                     ? java_parse(f, &m->source)
            : ends(path, ".py") ? python_parse(f->compiler_root, &m->source, !m->next)
                                : source_parse(&m->source, m->script);
  if (m->script && (m->tree->flags & F_WEB_SCRIPT)) {
    source_error(&m->source, 0, "reserved host script extension in website");
  }
  m->tree->scope = m->scope;
  if (!m->script) {
    import_globals(f, m);
  }
  // Type declarations exist before traversing imports, including type cycles.
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind == N_TYPE || n->kind == N_INTERFACE) {
      n->scope = m->scope;
      n->symbol = frontend_declare(f, m->scope, n->text, n, 1);
    }
  }
imports:
  if (!runtime && !m->scope->queries) {
    m->scope->queries = frontend_scope(f, m->scope, NULL);
  }
  if (runtime && frontend_javascript(m)) {
    // Browser modules install evaluators during initialization. Assign their
    // public ids before linking even a dynamic import back into this module.
    if (m->script) {
      append_module(f, m);
    }
    frontend_declare_javascript(f, m);
  }
  ModuleImport **tail = &m->imports;
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind == N_IMPORT && !n->b) {
      // An inferred return may use a mapped SDK value, even without an
      // explicit signature. Bind its declaration in the query scope only.
      /* Inline C signatures may use a type that never appears in a local alias. */
      if (!runtime && !(inline_source && (n->flags & F_TYPE_ONLY)) &&
          !declaration_import(m->tree, n) &&
          (!n->items || n->text[0] == '.' || host_absolute(n->text) ||
           !package_has_mapping(f, n->text))) {
        continue;
      }
      if (!strcmp(n->text, "ziran")) {
        for (Node *b = n->items; b; b = b->next) {
          if (b->a->symbol) {
            continue;
          }
          int is_type = (n->flags | b->flags) & F_TYPE_ONLY;
          Symbol *original = frontend_find(builtins, b->text, !!is_type);
          if (!original && !is_type) {
            original = frontend_find(builtins, b->text, 1);
          }
          if (!original) {
            source_error(b->source, b->start, "unknown core import %s", b->text);
          }
          Symbol *s = frontend_declare(f, m->scope, b->a->text, b, original->is_type);
          s->alias = original;
          b->a->symbol = s;
        }
        continue;
      }
      const char *name = n->text;
      if (!m->script && ends(name, ".css?inline")) {
        name = source_text(&f->arena, name, strlen(name) - strlen("?inline"));
        n->flags |= F_IMPORT_TEXT;
      } else if (!m->script && ends(name, "?no-inline")) {
        name = source_text(&f->arena, name, strlen(name) - strlen("?no-inline"));
        n->flags |= F_IMPORT_URL;
      }
      int text = (n->flags & F_IMPORT_TEXT) || ends(name, ".txt");
      int stylesheet = !text && ends(name, ".css");
      int binary = binary_resource_mime(name) != NULL;
      if (((n->flags & F_IMPORT_URL) && (!binary || text)) || (text && binary)) {
        source_error(n->source, n->start, "incompatible resource import %s", n->text);
      }
      int resource = text || stylesheet || binary;
      const char *target = m->script ? frontend_script_path(f, m, n)
                                     : resolve_path(f, m, n, name, !resource);
      if (!target) {
        continue;
      }
      n->a = source_node(&m->source, N_STRING, n->start);
      n->a->text = target;
      if (resource) {
        if (!runtime || (n->items && n->items->a->symbol)) {
          continue;
        }
        if (stylesheet && n->items) {
          source_error(n->source, n->start, "stylesheets use side-effect imports");
        }
        if (!stylesheet &&
            (!n->items || n->items->next || strcmp(n->items->text, "default"))) {
          source_error(n->source, n->start, "resources use a default import");
        }
        if (n->items) {
          Symbol *s = frontend_declare(f, m->scope, n->items->a->text, n->items, 0);
          s->module = m;
          n->items->a->symbol = s;
          if (text || (n->flags & F_IMPORT_URL)) {
            s->type = frontend_primitive(f, ZX_STRING);
          } else {
            Node resource = {.kind = N_TYPE_NAME,
                             .text = "Resource",
                             .source = n->source,
                             .start = n->start};
            s->type = frontend_type(f, m->scope, &resource);
          }
        }
      } else {
        int values = !(n->flags & F_TYPE_ONLY) && !n->items;
        for (Node *b = n->items; b; b = b->next) {
          if (!((n->flags | b->flags) & F_TYPE_ONLY)) {
            values = 1;
          }
        }
        SourceModule *dependency =
            load_module(f, target, builtins, runtime && values, NULL);
        if (runtime && (n->flags & F_ASYNC)) {
          if (n->items) {
            dependency->dynamic_target = 1;
          } else {
            dependency->linked_target = 1;
          }
        } else if (runtime && values && dependency->tree &&
                   (frontend_javascript(m) == frontend_javascript(dependency))) {
          *tail = source_alloc(&f->arena, sizeof **tail);
          (*tail)->target = dependency;
          tail = &(*tail)->next;
        }
        for (Node *b = n->items; b; b = b->next) {
          if (b->a->symbol && strcmp(b->text, "*")) {
            continue;
          }
          int is_type = !!((n->flags | b->flags) & F_TYPE_ONLY);
          if (!strcmp(b->text, "*")) {
            if (is_type) {
              source_error(b->source, b->start,
                           "type-only namespace imports are unsupported");
            }
            if (!(n->flags & F_ASYNC)) {
              import_module_types(f, m, b, dependency);
            }
            if (runtime && m->script) {
              // The browser installs a live namespace before evaluation. The
              // parser's synthetic object literal would snapshot its values.
              n->next->kind = N_EMPTY;
              b->a->symbol->namespace_module = dependency;
              if (!dependency->script_entry) {
                dependency->script_entry = SCRIPT_IMPORT;
              }
            } else if (runtime) {
              import_namespace(f, m, b, dependency);
              if (n->flags & F_ASYNC) {
                b->b->symbol = source_alloc(&f->arena, sizeof(Symbol));
                b->b->symbol->namespace_module = dependency;
              }
            }
            continue;
          }
          Symbol *original = is_type ? type_export(dependency, b->text)
                                     : module_export(dependency, b->text, 0);
          if (!original && !is_type) {
            original = type_export(dependency, b->text);
          }
          /* A type-only import can name a function or variable for typeof.
           * Its alias never enters runtime name lookup or module emission. */
          if ((is_type || !runtime) && (!original || !original->is_type)) {
            Symbol *value = module_export(dependency, b->text, 0);
            if (!value && dependency->scope->queries) {
              Symbol *local = frontend_find(dependency->scope->queries, b->text, 0);
              if (local && local->scope == dependency->scope->queries &&
                  (local->declaration->flags & F_EXPORT)) {
                value = local;
              }
            }
            if (value) {
              if (!m->scope->queries) {
                m->scope->queries = frontend_scope(f, m->scope, NULL);
              }
              Symbol *alias = frontend_declare(f, m->scope->queries, b->a->text, b, 0);
              alias->alias = value;
              if (is_type) {
                b->a->symbol = alias;
              } else {
                import_instance_type(f, m, dependency, b);
              }
              import_namespace_types(f, m, dependency, b);
              continue;
            }
          }
          if (!runtime && !is_type && !original) {
            continue;
          }
          /* Only explicitly exported declarations can cross source modules. */
          if (!original ||
              (dependency->tree && !(original->declaration->flags & F_EXPORT))) {
            source_error(b->source, b->start, "module does not export %s", b->text);
          }
          Symbol *s = frontend_declare(f, m->scope, b->a->text, b, original->is_type);
          s->alias = original;
          b->a->symbol = s;
          if (!original->is_type) {
            import_instance_type(f, m, dependency, b);
            import_namespace_types(f, m, dependency, b);
          }
        }
      }
    }
  }
  for (Node *n = m->tree->items; n; n = n->next) {
    if (n->kind != N_EXPORT || !(n->flags & F_TYPE_ONLY)) {
      continue;
    }
    if (!m->type_exports) {
      m->type_exports = frontend_scope(f, NULL, NULL);
    }
    SourceModule *dependency =
        n->text ? load_module(f, resolve_path(f, m, n, n->text, 1), builtins, 0, NULL)
                : m;
    for (Node *e = n->items; e; e = e->next) {
      if (e->symbol) {
        continue;
      }
      Symbol *original = n->text ? module_export(dependency, e->text, 1)
                                 : frontend_find(m->scope, e->text, 1);
      if (!original || (!n->text && original->scope != m->scope)) {
        source_error(e->source, e->start, "unknown type export %s", e->text);
      }
      Symbol *local = frontend_find(m->scope, e->a->text, 1);
      if (local && local->scope == m->scope && (local->declaration->flags & F_EXPORT)) {
        source_error(e->source, e->start, "duplicate type export %s", e->a->text);
      }
      Symbol *alias = frontend_declare(f, m->type_exports, e->a->text, n, 1);
      alias->alias = original;
      e->symbol = alias;
    }
  }
  if (runtime) {
    if (m->index < 0) {
      append_module(f, m);
    }
    frontend_bind(f, m);
    for (ReceiverImport *entry = m->receiver_imports; entry; entry = entry->next) {
      Node *param = entry->function->items;
      if (!param || !(param->flags & F_IMPORT_RECEIVER)) {
        continue;
      }
      Node *request = source_node(&m->source, N_IMPORT, entry->specifier->start);
      request->flags = F_ASYNC;
      request->text = entry->specifier->text;
      const char *file = resolve_path(f, m, request, request->text, 1);
      if (file) {
        request->a = source_node(&m->source, N_STRING, request->start);
        request->a->text = file;
        request->next = m->tree->items;
        m->tree->items = request;
        load_module(f, file, builtins, 1, NULL)->linked_target = 1;
      }
    }
  } else {
    frontend_bind_queries(f, m);
  }
  m->state = 2;
  return m;
}

// Tarjan's algorithm over static JS imports. A cycle shares an evaluation
// failure, even when a member returned before another member threw. The
// lowest image index is the first initializer on standalone ZX runners.
static void javascript_cycles(SourceModule *m, SourceModule **stack, unsigned *visit) {
  m->ancestor = m->visit = ++*visit;
  m->stack_next = *stack;
  *stack = m;
  for (ModuleImport *edge = m->imports; edge; edge = edge->next) {
    SourceModule *dep = edge->target;
    unsigned low = dep->visit;
    if (!low) {
      javascript_cycles(dep, stack, visit);
      low = dep->ancestor;
    }
    if (dep->ancestor && low < m->ancestor) {
      m->ancestor = low;
    }
  }
  if (m->ancestor != m->visit) {
    return;
  }
  SourceModule *first = m;
  for (SourceModule *p = *stack; p != m; p = p->stack_next) {
    if (p->index < first->index) {
      first = p;
    }
  }
  int cyclic = *stack != m;
  for (ModuleImport *edge = m->imports; !cyclic && edge; edge = edge->next) {
    cyclic = edge->target == m;
  }
  while (*stack) {
    SourceModule *p = *stack;
    *stack = p->stack_next;
    p->ancestor = 0;
    p->cycle = cyclic ? first : NULL;
    if (p == m) {
      break;
    }
  }
}

static void mark_evaluation(SourceModule *module, int eager) {
  if (module->eager || (!eager && module->deferred)) {
    return;
  }
  module->eager = eager;
  module->deferred = !eager;
  for (ModuleImport *edge = module->imports; edge; edge = edge->next) {
    mark_evaluation(edge->target, eager);
  }
}

static void link_javascript(Frontend *f) {
  mark_evaluation(f->entry, 1);
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (m->dynamic_target) {
      m->namespace_slot = f->runtime->program.modules[m->index].slots++;
    }
    if ((m->dynamic_target || m->linked_target) && m->tree) {
      mark_evaluation(m, 0);
    }
  }
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (m->deferred) {
      m->evaluator = f->runtime->program.modules[m->index].slots++;
    }
  }
  SourceModule *stack = NULL;
  unsigned visit = 0;
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (m->index < 0 || !m->tree || !frontend_javascript(m)) {
      continue;
    }
    if (!m->visit) {
      javascript_cycles(m, &stack, &visit);
    }
    ZxModule *out = &f->runtime->program.modules[m->index];
    if (m->script) {
      m->evaluator = out->slots++;
    }
    if ((m->script || m->deferred) && m->cycle == m) {
      m->failure_slot = out->slots++;
    }
    if (!m->script && m->cycle) {
      for (Symbol *s = m->scope->symbols; s; s = s->next) {
        Node *n = s->declaration;
        if (s->module == m && !s->is_type && !(n->flags & F_VAR) &&
            (n->kind == N_BIND || n->kind == N_EXPORT)) {
          s->lexical_ready = out->slots++;
        }
      }
    }
  }
}

/* C imports share package and resource resolution with static TS imports. */
SourceModule *frontend_import(Frontend *f, SourceModule *from, const char *name) {
  Node *node = source_node(&from->source, N_IMPORT, 0);
  const char *path = resolve_path(f, from, node, name, !ends(name, ".css"));
  return load_module(f, path, f->builtins, 1, NULL);
}

SourceModule *frontend_load_path(Frontend *f, const char *path, int runtime) {
  return load_module(f, path, f->builtins, runtime, NULL);
}

SourceModule *frontend_script(Frontend *f, const char *path, const char *source,
                              int classic) {
  SourceModule *m = load_module(f, path, f->builtins, 1, source);
  if (!m->script || (m->script_entry && m->classic != classic)) {
    zx_error("incompatible script type: %s", path);
  }
  if (classic) {
    for (Node *n = m->tree->items; n; n = n->next) {
      if (n->kind == N_IMPORT || n->kind == N_EXPORT || (n->flags & F_EXPORT)) {
        source_error(n->source, n->start,
                     "imports and exports require a module script");
      }
    }
  }
  if (!m->script_entry) {
    m->script_entry = SCRIPT_IMPORT;
  }
  m->classic = classic;
  return m;
}

/* A TypeScript entry can explicitly select its ambient libraries. Use the
 * source lexer for JSONC comments, escaped keys and trailing commas. Ignore
 * similarly named keys outside compilerOptions and keep non-TS hosts intact. */
static int excludes_dom(Frontend *f, const char *entry) {
  if (!ends(entry, ".ts") && !ends(entry, ".tsx") && !ends(entry, ".mts") &&
      !ends(entry, ".cts")) {
    return 0;
  }
  char *path = package_path(&f->arena, f->entry_dir, "tsconfig.json");
  if (!package_exists(path)) {
    return 0;
  }
  Source config = {.path = path, .arena = &f->arena};
  config.text = frontend_read_source(f, path, &config.length);
  Lexer l = {.source = &config};
  int depth = 0, options = 0;
  for (lex_next(&l); l.token.kind != TOK_END; lex_next(&l)) {
    if (l.token.kind == TOK_STRING && depth == 1 &&
        !strcmp(l.token.text, "compilerOptions")) {
      lex_next(&l);
      options = token_take(&l, ":") && token_is(&l, "{");
    } else if (options && depth == 2 && l.token.kind == TOK_STRING &&
               !strcmp(l.token.text, "lib")) {
      lex_next(&l);
      if (token_take(&l, ":") && token_take(&l, "[")) {
        while (l.token.kind == TOK_STRING) {
          const char *s = l.token.text;
          if ((s[0] == 'd' || s[0] == 'D') && (s[1] == 'o' || s[1] == 'O') &&
              (s[2] == 'm' || s[2] == 'M') && !s[3]) {
            return 0;
          }
          lex_next(&l);
          if (!token_take(&l, ",")) {
            break;
          }
        }
        return token_is(&l, "]");
      }
    }
    if (token_is(&l, "{") || token_is(&l, "[")) {
      depth++;
    } else if (token_is(&l, "}") || token_is(&l, "]")) {
      if (--depth == 1) {
        options = 0;
      }
    }
  }
  return 0;
}

static Scope *core(Frontend *f) {
  Scope *scope = frontend_scope(f, NULL, NULL);

  static const struct {
    const char *name;
    int id;
  } names[] = {{"print", 0},
               {"createRealm", ZX_BUILTIN_CREATE_REALM},
               {"signal", 1},
               {"String", 2},
               {"today", 3},
               {"readData", 12},
               {"writeData", 13},
               {"parseJson", 17},
               {"localTime", 25},
               {"randomId", 26},
               {"viewport", 27},
               {"monitorBounds", ZX_BUILTIN_MONITOR_BOUNDS},
               {"setWindowBounds", ZX_BUILTIN_WINDOW_BOUNDS},
               {"requestClose", ZX_BUILTIN_REQUEST_CLOSE},
               {"close", ZX_BUILTIN_CLOSE},
               {"bounds", 28},
               {"droppedFiles", ZX_BUILTIN_DROPPED},
               {"focus", ZX_BUILTIN_FOCUS},
               {"service", ZX_BUILTIN_COUNT},
               {"valueService", ZX_BUILTIN_VALUE_SERVICE_BINDING},
               {"native", ZX_BUILTIN_NATIVE_BINDING},
               {"Math", -2},
               {"JSON", -2},

#define ZX_ERROR_GLOBAL(id, name) {#name, id},
               ZX_ERROR_CLASSES(ZX_ERROR_GLOBAL)
#undef ZX_ERROR_GLOBAL
                   {"Iterator", -2},
               {"ShadowRealm", -2},
               {"Symbol", -2},
               {"BigInt", -2},
               {"Date", -2},
               {"Promise", -2},
               {"document", -2},
               {"Document", -2},
               {"DOMParser", ZX_BUILTIN_DOM_PARSER},
               {"Array", -2},
               {"Map", -2},
               {"Set", -2},
               {"WeakMap", -2},
               {"WeakSet", -2},
               {"WeakRef", -2},
               {"FinalizationRegistry", -2},
               {"Boolean", ZX_BUILTIN_BOOLEAN},
               {"isNaN", ZX_BUILTIN_GLOBAL_NAN},
               {"isFinite", ZX_BUILTIN_GLOBAL_FINITE},
               {"encodeURI", ZX_BUILTIN_ENCODE_URI},
               {"encodeURIComponent", ZX_BUILTIN_ENCODE_COMPONENT},
               {"decodeURI", ZX_BUILTIN_DECODE_URI},
               {"decodeURIComponent", ZX_BUILTIN_DECODE_COMPONENT},
               {"parseFloat", ZX_BUILTIN_PARSE_FLOAT},
               {"parseInt", ZX_BUILTIN_PARSE_INT},
               {"RegExp", ZX_BUILTIN_REGEXP},
               {"DisposableStack", ZX_BUILTIN_DISPOSABLE_STACK},
               {"AsyncDisposableStack", ZX_BUILTIN_ASYNC_DISPOSABLE_STACK},
               {"Atomics", -2},
               {"Intl", -2},
               {"Proxy", -2},
               {"Object", -2},
               {"NaN", FRONTEND_GLOBAL_CONSTANT},
               {"Infinity", FRONTEND_GLOBAL_CONSTANT},
               {"undefined", FRONTEND_GLOBAL_CONSTANT},
               {"Number", ZX_BUILTIN_NUMBER}};

  static Source source = {"ziran", "", 0, NULL};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    Node *n = source_node(&(Source){"ziran", "", 0, &f->arena}, N_NAME, 0);
    n->source = &source;
    if (f->exclude_dom && !strcmp(names[i].name, "document")) {
      continue;
    }
    Symbol *s = frontend_declare(f, scope, names[i].name, n, 0);
    s->builtin = names[i].id;
  }
  frontend_web_globals(f, scope);
  for (int i = ZX_TA_BUFFER; i < ZX_TA_COUNT; i++) {
    Node *n = source_node(&(Source){"ziran", "", 0, &f->arena}, N_NAME, 0);
    n->source = &source;
    frontend_declare(f, scope, zx_view_names[i], n, 0)->builtin = -2;
  }
  static const char *types[] = {
      "Element",    "Signal",   "ClickEvent",     "PinchEvent", "PointerEvent",
      "WheelEvent", "KeyEvent", "SelectionEvent", "Resource",   "ImageHandle"};
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    Node *n = source_node(&(Source){"ziran", "", 0, &f->arena}, N_TYPE, 0);
    n->source = &source;
    n->text = types[i];
    frontend_declare(f, scope, types[i], n, 1);
  }
  return scope;
}

void compiler_source(ZxRuntime *runtime, const char *input, const char *compiler_root,
                     FILE *bindings, SourceOverlay *overlays,
                     int external_packages, PythonScript *script) {
  char *resolved = host_realpath(input);
  if (!resolved) {
    zx_error("source does not exist: %s", input);
  }
  Frontend f = {
      .runtime = runtime, .compiler_root = compiler_root, .overlays = overlays};
  SourceOverlay *headers = NULL;
  if (script) {
    f.include_inputs = &headers;
  }
  char *directory = source_text(&f.arena, resolved, strlen(resolved));
  host_parent(directory);
  f.entry_dir = directory;
  f.exclude_dom = excludes_dom(&f, resolved);
  package_source_roots(&f);
  Scope *builtins = core(&f);
  f.builtins = builtins;
  f.entry = load_module(&f, resolved, builtins, 1, NULL);
  frontend_website(&f);
  link_javascript(&f);
#ifdef __linux__
  /* No more grammar requests. Overlap parser shutdown with lowering. */
  python_parser_finish(&f.arena);
#endif
  free(resolved);
  /* Dependency initialization follows program module order, not registry order.
   */
  for (uint32_t i = 0; i < runtime->program.module_count; i++) {
    for (SourceModule *m = f.modules; m; m = m->next) {
      if (m->tree && m->index == (int)i) {
        frontend_check(&f, m);
      }
    }
  }
  source_finish_diagnostics(&f.arena);
  /* Reserve C function IDs before lowering any translation unit. Then publish
   * each module's exports in dependency order, including C importing TS/Lua. */
  for (SourceModule *m = f.modules; m; m = m->next) {
    if (m->c99) {
      c99_prepare(m->c99);
    }
  }
  for (uint32_t i = 0; i < runtime->program.module_count; i++) {
    for (SourceModule *m = f.modules; m; m = m->next) {
      if (m->index != (int)i) {
        continue;
      }
      if (m->c99) {
        c99_lower(m->c99);
        ZxModule *zm = &runtime->program.modules[i];
        for (uint32_t j = 0; j < zm->export_count; j++) {
          char *name =
              zx_to_utf8(runtime, runtime->program.strings[zm->exports[j].name]);
          Symbol *s = frontend_find(m->scope, name, 0);
          if (s && s->module == m) {
            s->slot = zm->exports[j].slot;
          }
          free(name);
        }
      } else if (m->tree) {
        frontend_exports(&f, m);
        frontend_lower(&f, m);
      } else if (m->lua) {
        lua_lower(&f, m, 0);
      }
    }
  }
  ZxProgram *p = &runtime->program;
  p->root = f.entry->index;
  p->entry = p->view = -1;
  TypeRecorder *records = type_records_start(runtime);
  /* Declared public types come first: the table's entries must precede
     the shapes that reference them, and a declared signature overrides
     what inference alone reached. The C-declaration mapper runs after the
     zxv_type_source text so a converting module's own declarations win. */
  if (f.entry->c99 && ((C99 *)f.entry->c99)->type_source) {
    type_records_source(records, &f, f.entry, ((C99 *)f.entry->c99)->type_source);
  }
  if (f.entry->c99 && ((C99 *)f.entry->c99)->declared_public) {
    type_records_c99(records, &f, f.entry, f.entry->c99);
  }
  for (uint32_t i = 0; i < p->modules[p->root].export_count; i++) {
    ZxExport *e = &p->modules[p->root].exports[i];
    char *name = zx_to_utf8(runtime, p->strings[e->name]);
    Symbol *s = frontend_find(f.entry->scope, name, 0);
    Type *t = s ? frontend_symbol_type(&f, s) : NULL;
    uint32_t declared = type_records_signature(records, name);
    if (!strcmp(name, "main")) {
      if (!t || t->kind != ZX_FUNCTION || t->arity) {
        source_error(&f.entry->source, 0,
                     "main must be a function taking no arguments");
      }
      p->entry = e->slot;
    }
    if (f.entry->c99 && !strcmp(name, "zx_view")) {
      /* The UI entry crosses the view boundary as a dynamic value: the C
         declaration itself must return zx_value and take nothing, so a
         void or numeric entry stays rejected no matter how the host type
         mapping renders the result. */
      CFn *view = NULL;
      for (CFn *fn = ((C99 *)f.entry->c99)->functions; fn; fn = fn->next) {
        if (!strcmp(fn->name, "zx_view")) {
          view = fn;
          break;
        }
      }
      if (!view || !view->defined || view->is_static || !view->type ||
          !view->type->base || view->type->base->kind != C_VALUE ||
          view->type->param_count || view->type->variadic) {
        source_error(&f.entry->source, 0, "UI entry must be zx_value zx_view(void)");
      }
      p->view = e->slot;
    }
    if (f.entry->lua && !strcmp(name, "default") &&
        !strncmp(f.entry->source.text, "--!view", 7) &&
        strchr("\r\n", f.entry->source.text[7])) {
      p->view = e->slot;
    }
    if (!strcmp(name, "default") && t &&
        (t->kind == TYPE_ELEMENT ||
         (t->kind == ZX_FUNCTION && t->result && t->result->kind == TYPE_ELEMENT))) {
      // A renderer passes props to a component. Only a zero-argument export
      // can serve as the program's implicit view.
      if (t->kind == ZX_FUNCTION && t->arity) {
        if (!frontend_jsx_runtime(&f)) {
          source_error(&f.entry->source, 0, "default UI entry must take no arguments");
        }
      } else {
        p->view = e->slot;
      }
    }
    /* Capture the public type beside the export while its symbol is at
       hand; the descriptor table rides on the program into the image.
       A declared signature wins over inference. */
    e->descriptor = declared != UINT32_MAX
                        ? declared
                        : type_records_export(records, &f, f.entry, t,
                                              s ? s->declaration : NULL);
    free(name);
  }
  /* A package compiled from source is not the entry, yet its exports are
     still the public API a consumer binds against: record them the same
     way, or the built image loses the package's types on the way in.
     Binary imports already carry merged descriptors and are skipped. */
  for (SourceModule *sm = f.modules; sm; sm = sm->next) {
    if (sm == f.entry || sm->index < 0 || (!sm->tree && !sm->lua && !sm->c99)) {
      continue;
    }
    ZxModule *zm = &p->modules[sm->index];
    if (sm->c99 && ((C99 *)sm->c99)->type_source) {
      type_records_source(records, &f, sm,
                        ((C99 *)sm->c99)->type_source);
    }
    if (sm->c99 && ((C99 *)sm->c99)->declared_public) {
      type_records_c99(records, &f, sm, sm->c99);
    }
    for (uint32_t i = 0; i < zm->export_count; i++) {
      ZxExport *e = &zm->exports[i];
      char *name = zx_to_utf8(runtime, p->strings[e->name]);
      Symbol *s = frontend_find(sm->scope, name, 0);
      if (s) {
        Type *t = frontend_symbol_type(&f, s);
        uint32_t declared = type_records_signature(records, name);
        e->descriptor = declared != UINT32_MAX
                            ? declared
                            : type_records_export(records, &f, sm, t,
                                                  s->declaration);
      }
      free(name);
    }
  }
  if (getenv("ZIRAN_DUMP_TYPES")) {
    type_records_dump(runtime, stderr);
  }
  /* Snapshot the declared public types before the capture map frees; the
     bindings view prints them beside the export-reachable ones. */
  uint32_t declared_count = 0;
  uint32_t *declared_roots =
      bindings ? type_records_declared(records, &declared_count) : NULL;
  type_records_finish(records);
  if (p->entry >= 0 && p->view >= 0) {
    source_error(&f.entry->source, 0, "choose a main function or a default UI export");
  }
  frontend_link(&f, external_packages);
  if (bindings) {
    /* The descriptors are final after the link; the TS view reads them
       like any other consumer language view, with the module's declared
       public types as extra roots. */
    type_views_ts_roots(f.runtime, bindings, declared_roots, declared_count);
    free(declared_roots);
  }
  /* Attach after reachability compaction, before the website trailer. */
  if (!zx_image_is_library(f.runtime)) {
    ZxProgram *program = &f.runtime->program;
    char descriptor[128];
    int length = snprintf(descriptor, sizeof descriptor,
                          "{\"version\":1,\"edition\":\"%s\",\"waltPay\":%s}",
                          distribution_edition(),
                          distribution_capability("waltPay") ? "true" : "false");
    program->resources = grow(program->resources, program->resource_count + 1,
                              sizeof *program->resources);
    ZxResource *resource = &program->resources[program->resource_count++];
    *resource = (ZxResource){.mime = strdup("application/vnd.ziran.distribution+json"),
                             .bytes = (unsigned char *)strdup(descriptor),
                             .length = (size_t)length,
                             .value = zx_void()};
  }
  frontend_pack_website(&f);
#ifdef __linux__
  python_parser_wait(&f.arena);
#endif
  /* The frontend retains even imports removed from the linked program. */
  if (script && (f.assets || f.website || f.bindings || f.package_sources ||
                 !python_script_inputs(&f, script))) {
    script->source.path = NULL;
  }
  free(f.string_table);
  source_free(&f.arena);
}
