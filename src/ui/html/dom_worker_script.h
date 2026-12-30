/* Script URLs are resolved to immutable bytes at request time. The POSIX host
 * uses its companion compiler to produce a normal, checked ZX image. No user
 * text is interpreted as a command line or passed through a shell. */
#include "zx/heap.h"
#include "zx/link_strings.h"
#include "zx/ops01.h"
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

static int javascript_mime(const char *type) {
  size_t n = strcspn(type, "; ");
  const char *types[] = {"application/javascript", "text/javascript",
                         "application/ecmascript", "text/ecmascript"};
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    if (n == strlen(types[i]) && !strncasecmp(type, types[i], n)) {
      return 1;
    }
  }
  return 0;
}

/* The names of the language that are also members of the global object. */
static const char language_names[] =
    "Array ArrayBuffer Atomics BigInt BigInt64Array BigUint64Array Boolean DataView "
    "Date "
    "FinalizationRegistry Float16Array Float32Array Float64Array Infinity Int16Array "
    "Int32Array Int8Array Intl Iterator JSON Map Math NaN Number Object Promise Proxy "
    "Reflect "
    "RegExp "
    "Set SharedArrayBuffer String TextDecoder TextEncoder Uint16Array Uint32Array "
    "Uint8Array Uint8ClampedArray WeakMap WeakRef WeakSet console decodeURI "
    "decodeURIComponent encodeURI encodeURIComponent escape isFinite isNaN parseFloat "
    "parseInt undefined unescape";

/* The text of a script. Only a module must have the type of a script. */
static ZxValue script_source(ZxRuntime *r, ZxValue address, int module) {
  char *url = zx_to_utf8(r, address);
  ZxValue source = zx_void();
  if (!strncasecmp(url, "blob:", 5)) {
    ZxValue object = lookup_blob(r, url);
    BlobData *blob = zx_userdata_data(object, &blob_class);
    if (blob) {
      char *mime = zx_to_utf8(r, field(r, object, "type"));
      if (!module || javascript_mime(mime)) {
        source = zx_utf8_bytes(r, blob->bytes, blob->size);
      }
      free(mime);
    }
  } else if (!strncasecmp(url, "data:", 5)) {
    char *comma = strchr(url + 5, ',');
    if (comma) {
      *comma++ = 0;
      if (!module || javascript_mime(url + 5)) {
        comma[strcspn(comma, "#")] = 0;
        size_t length = decode_percent(comma);
        source = zx_utf8_bytes(r, comma, length);
      }
    }
  }
  free(url);
  return source;
}

/* Compiles SOURCE. A SILENT one does not say what is wrong with the text. */
static int compile_script(ZxRuntime *owner, ZxValue source, int module, int silent,
                          ZxRuntime *child) {
  if (source.type != ZX_STRING) {
    return 0;
  }
  char compiler[PATH_MAX], folder[] = "/tmp/ziran-script-XXXXXX", in[96], out[96];
  const char *build = getenv("BUILD_DIR");
  if (build && *build) {
    if (snprintf(compiler, sizeof compiler, "%s/ziran-compile", build) >=
        (int)sizeof compiler) {
      return 0;
    }
  } else {
    ssize_t n = readlink("/proc/self/exe", compiler, sizeof compiler - 1);
    if (n <= 0 || n >= (ssize_t)sizeof compiler - 1) {
      return 0;
    }
    compiler[n] = 0;
    char *slash = strrchr(compiler, '/');
    if (!slash ||
        (size_t)(slash - compiler) + sizeof "/ziran-compile" > sizeof compiler) {
      return 0;
    }
    strcpy(slash, "/ziran-compile");
  }
  size_t length;
  char *script = zx_to_utf8_bytes(owner, source, &length);
  if (!mkdtemp(folder)) {
    free(script);
    return 0;
  }
  snprintf(in, sizeof in, "%s/script.web.%s", folder, module ? "mjs" : "js");
  snprintf(out, sizeof out, "%s/script.zx", folder);
  FILE *file = fopen(in, "wb");
  int ok = file && fwrite(script, 1, length, file) == length;
  free(script);
  if (file && fclose(file)) {
    ok = 0;
  }
  pid_t pid;
  char *argv[] = {compiler, "encode", in, "-o", out, NULL};
  posix_spawn_file_actions_t files;
  posix_spawn_file_actions_init(&files);
  if (silent) {
    posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
  }
  int started = ok && posix_spawn(&pid, compiler, &files, NULL, argv, environ) == 0;
  posix_spawn_file_actions_destroy(&files);
  if (started) {
    int status;
    pid_t done;
    do {
      done = waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    ok = done == pid && WIFEXITED(status) && !WEXITSTATUS(status);
  } else {
    ok = 0;
  }
  file = ok ? fopen(out, "rb") : NULL;
  ok = 0;
  if (file) {
    long size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    unsigned char *bytes = size > 0 ? malloc((size_t)size) : NULL;
    if (bytes && !fseek(file, 0, SEEK_SET) &&
        fread(bytes, 1, (size_t)size, file) == (size_t)size) {
      char message[256];
      ok = zx_protected_load(child, bytes, (size_t)size, message, sizeof message);
    }
    free(bytes);
    fclose(file);
  }
  unlink(in);
  unlink(out);
  rmdir(folder);
  zx_raise_runtime(owner);
  return ok;
}

static int script_image(ZxRuntime *owner, ZxValue source, int module,
                        ZxRuntime *child) {
  return compile_script(owner, source, module, 0, child);
}

/* importScripts runs in the caller's realm. Relocate the new image into its
 * append-only pools so that callbacks and objects installed by the script
 * remain live after it returns. Script entries have no resource dependencies. */
static void *grow_script_table(void *data, uint32_t n, uint32_t extra, size_t width) {
  if (extra > UINT32_MAX - n || n + extra > SIZE_MAX / width) {
    zx_error("script image too large");
  }
  /* A size of 0 would free the table and return nothing. */
  size_t size = (n + extra) * width;
  void *p = realloc(data, size ? size : 1);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

/* Active native calls cache the module and literal arrays, and a running ZX
 * body can still hold its function record. Grow geometrically and retain the
 * previous arrays until the page closes. Only the current program owns their
 * contents. The first three entries store the capacities of the live arrays. */
enum { SCRIPT_MODULES, SCRIPT_STRINGS, SCRIPT_FUNCTIONS, SCRIPT_CAPACITIES };

static const ZxClass script_table_class = {"Script table", free, NULL};

static void *extend_script_pool(ZxRuntime *r, unsigned pool, void *data, uint32_t n,
                                uint32_t extra, size_t width) {
  if (extra > UINT32_MAX - n || n + extra > SIZE_MAX / width) {
    zx_error("script image too large");
  }
  ZxValue *tables = &host_state(r).heap->items[HOST_SCRIPT_TABLES];
  if (tables->type == ZX_VOID) {
    *tables = zx_array(r, NULL, SCRIPT_CAPACITIES);
  }
  uint32_t need = n + extra;
  ZxValue capacity = tables->heap->items[pool];
  if (!extra || (capacity.type == ZX_NUMBER && need <= capacity.number)) {
    return data;
  }
  if (n <= UINT32_MAX / 2 && 2 * n <= SIZE_MAX / width && need < 2 * n) {
    need = 2 * n;
  }
  void *next = grow_script_table(NULL, 0, need, width);
  if (n) {
    memcpy(next, data, n * width);
  }
  if (data) {
    zx_array_push(r, *tables, zx_userdata(r, &script_table_class, data, zx_void()));
  }
  tables->heap->items[pool] = zx_number(need);
  return next;
}

/* The number of the module of the page that keeps the state of MODULE too, or the
 * module count. The libraries of the language register methods and hold hidden state,
 * so a page has them once. Two of them have other parts in every image, and each image
 * keeps its own (binary_module_id in the compiler). */
static uint32_t shared_library(ZxRuntime *r, const ZxProgram *q, uint32_t module) {
  const ZxProgram *p = &r->program;
  const ZxModule *own = &q->modules[module];
  char *id = zx_to_utf8(r, q->strings[own->id]);
  const char *folder = "package://ziran/javascript/";
  const char *name = strncmp(id, folder, strlen(folder)) ? NULL : id + strlen(folder);
  int shared = name && strcmp(name, "operands.c") && strcmp(name, "operators.c") &&
               strcmp(name, "parents.c") && strcmp(name, "string-number.c");
  free(id);
  const ZxHeap *text = q->strings[own->id].heap;
  uint32_t i = shared ? 0 : p->module_count;
  for (; i < p->module_count; i++) {
    const ZxModule *known = &p->modules[i];
    const ZxHeap *other = p->strings[known->id].heap;
    if (other->length == text->length &&
        !memcmp(other->text, text->text, text->length * sizeof *text->text) &&
        known->slots == own->slots && !known->types == !own->types &&
        (!own->types || !memcmp(known->types, own->types, own->slots))) {
      break;
    }
  }
  return i;
}

/* Starts a library that the page has already. The page may lack parts of it, so its
 * start gives values to those variables that have none, and the others keep theirs. */
static void complete_library(ZxRuntime *r, uint32_t module, uint32_t init) {
  uint32_t slots = r->program.modules[module].slots;
  ZxValue *known = r->program.modules[module].globals;
  ZxValue *fresh = calloc(slots ? slots : 1, sizeof *fresh);
  if (!fresh) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; r->program.modules[module].types && i < slots; i++) {
    /* A typed variable starts as the zero of its type, which never changes. */
    fresh[i].type = known[i].type;
  }
  ZxRoots roots = {r->roots, known, slots};
  r->roots = &roots;
  r->program.modules[module].globals = fresh;
  ZxValue error = zx_void();
  int ok = zx_protected_call(r, zx_closure(r, init, NULL, 0), NULL, 0, &error);
  for (uint32_t i = 0; i < slots; i++) {
    static const ZxValue unset;
    if (known[i].type == ZX_VOID ||
        (known[i].type == fresh[i].type &&
         !memcmp(&known[i].number, &unset.number, sizeof unset.number))) {
      known[i] = fresh[i];
    }
  }
  r->program.modules[module].globals = known;
  r->roots = roots.parent;
  free(fresh);
  if (!ok) {
    zx_throw(r, error);
  }
}

/* Adds the parents that only the script names, and its classes under new numbers. For
 * the kinds of plain values the page's own parents stay. An image has only the parts of
 * a maker that it needs, so the longer one makes a parent that does not exist yet. */
static void append_parents(ZxRuntime *r, ZxProgram *q, uint32_t first,
                           const uint32_t *strings, uint32_t *old, uint32_t *new) {
  ZxProgram *p = &r->program;

  enum { CLASSES = 128 };

  uint32_t limit = p->parent_limit;
  for (uint32_t i = 0; i < q->parent_count; i++) {
    uint32_t kind = q->parents[i].kind;
    limit = kind < CLASSES && kind >= limit ? kind + 1 : limit;
  }
  uint32_t class = limit < CLASSES ? CLASSES : limit;
  for (uint32_t i = 0; i < q->parent_count; i++) {
    uint32_t kind = q->parents[i].kind;
    old[i] = kind;
    new[i] = kind < CLASSES ? kind : class ++;
  }
  limit = class > CLASSES ? class : limit;
  if (class > INT16_MAX) {
    zx_error("too many classes");
  }
  p->parents = grow_script_table(p->parents, p->parent_count, q->parent_count,
                                 sizeof *p->parents);
  p->parent_index =
      grow_script_table(p->parent_index, 0, limit, sizeof *p->parent_index);
  memset(p->parent_index + p->parent_limit, 0,
         (limit - p->parent_limit) * sizeof *p->parent_index);
  p->parent_limit = limit;
  for (uint32_t i = 0; i < q->parent_count; i++) {
    if (p->parent_index[new[i]]) {
      ZxImageParent *known = &p->parents[p->parent_index[new[i]] - 1];
      uint32_t maker = q->parents[i].initializer;
      if ((r->prototypes.type != ZX_ARRAY ||
           r->prototypes.heap->items[new[i]].type == ZX_VOID) &&
          !known->making &&
          p->functions[known->initializer].length < q->functions[maker].length) {
        known->initializer = maker + first;
      }
      /* Either image can give the parent keys that only it names. */
      const ZxImageParent *more = &q->parents[i];
      known->names = grow_script_table(known->names, known->name_count,
                                       more->name_count, sizeof *known->names);
      for (uint32_t j = 0; j < more->name_count; j++) {
        known->names[known->name_count++] = strings[more->names[j]];
      }
      known->filter |= more->filter;
      continue;
    }
    ZxImageParent parent = q->parents[i];
    q->parents[i].names = NULL;
    parent.kind = new[i];
    parent.initializer += first;
    for (uint32_t j = 0; j < i; j++) {
      if (old[j] == parent.base) {
        parent.base = new[j];
        break;
      }
    }
    for (uint32_t j = 0; j < parent.name_count; j++) {
      parent.names[j] = strings[parent.names[j]];
    }
    p->value_parents |= parent.kind < CLASSES;
    p->parents[p->parent_count++] = parent;
    p->parent_index[parent.kind] = (uint16_t)p->parent_count;
  }
}

/* The first variable of a library in C is the address of its constants. Every image has
 * only those that it needs, so its code cannot use the ones of the page's copy. This
 * gives the script a variable of its own for each library that it shares, and returns
 * their numbers. */
static uint32_t *own_constants(ZxProgram *q, const uint32_t *modules, uint32_t shared) {
  uint32_t *bases = grow_script_table(NULL, 0, q->module_count, sizeof *bases);
  ZxModule *root = &q->modules[q->root];
  uint32_t slots = root->slots;
  for (uint32_t i = 0; i < q->module_count; i++) {
    const ZxHeap *id = q->strings[q->modules[i].id].heap;
    int constants = modules[i] < shared && q->modules[i].slots && id->length > 2 &&
                    id->text[id->length - 2] == '.' && id->text[id->length - 1] == 'c';
    bases[i] = constants ? slots++ : 0;
  }
  if (slots > root->slots) {
    root->globals = grow_script_table(root->globals, root->slots, slots - root->slots,
                                      sizeof *root->globals);
    if (root->types) {
      root->types = grow_script_table(root->types, root->slots, slots - root->slots, 1);
    }
    for (uint32_t i = root->slots; i < slots; i++) {
      root->globals[i] = zx_number(0);
      if (root->types) {
        root->types[i] = ZX01_DYN;
      }
    }
    root->slots = slots;
  }
  return bases;
}

static ZxValue append_script(ZxRuntime *r, ZxRuntime *image) {
  ZxProgram *p = &r->program, *q = &image->program;
  if (!q->module_count || q->entry < 0 || q->resource_count) {
    zx_dispose(image);
    dom_exception(r, "SyntaxError", "invalid web script");
  }
  uint32_t first = p->function_count, before = p->module_count;
  uint32_t module_count = q->module_count, function_count = q->function_count;
  uint32_t entry = (uint32_t)q->entry, root = q->root;
  uint32_t *modules = grow_script_table(NULL, 0, module_count, sizeof *modules);
  uint32_t *starts = grow_script_table(NULL, 0, module_count, sizeof *starts);
  uint32_t added = 0;
  for (uint32_t i = 0; i < module_count; i++) {
    uint32_t shared = shared_library(r, q, i);
    modules[i] = shared < before ? shared : before + added++;
    starts[i] = q->modules[i].init + first;
  }
  p->modules = extend_script_pool(r, SCRIPT_MODULES, p->modules, before, added,
                                  sizeof *p->modules);
  p->strings = extend_script_pool(r, SCRIPT_STRINGS, p->strings, p->string_count,
                                  q->string_count, sizeof *p->strings);
  p->functions = extend_script_pool(r, SCRIPT_FUNCTIONS, p->functions, first,
                                    function_count, sizeof *p->functions);
  uint32_t *map = grow_script_table(NULL, 0, q->string_count, sizeof *map);
  for (uint32_t i = 0; i < q->string_count; i++) {
    ZxHeap *s = q->strings[i].heap;
    map[i] = p->string_count;
    p->strings[p->string_count++] = zx_string(r, s->text, s->length);
  }
  uint32_t *bases = own_constants(q, modules, before);
  for (uint32_t i = 0; i < module_count; i++) {
    if (modules[i] < before) {
      continue;
    }
    ZxModule *module = &p->modules[modules[i]];
    *module = q->modules[i];
    q->modules[i] = (ZxModule){0};
    p->module_count++;
    module->id = map[module->id];
    module->source = map[module->source];
    module->init = starts[i];
    for (uint32_t j = 0; j < module->export_count; j++) {
      module->exports[j].name = map[module->exports[j].name];
      module->exports[j].descriptor = UINT32_MAX;
    }
  }
  uint32_t *old = grow_script_table(NULL, 0, q->parent_count + 1, sizeof *old);
  uint32_t *new = grow_script_table(NULL, 0, q->parent_count + 1, sizeof *new);
  if (q->parent_count) {
    append_parents(r, q, first, map, old, new);
    r->parent_changes++;
    r->texts.methods = 0;
  }
  for (uint32_t i = 0; i < function_count; i++) {
    ZxFunction *f = p->functions + p->function_count++;
    *f = q->functions[i];
    /* A script arrives as a checked ZX image after the application's native
     * table has been bound. Give each relocated body its own ZX entry, including
     * callbacks that outlive the script. Leave all application entries intact. */
    if (p->functions[p->modules[p->root].init].native) {
      f->native = zx_interpret;
    }
    f->module = modules[f->module];
    f->name = map[f->name];
    zx_link_debug_strings(f, map, q->string_count, 1);
    for (uint32_t j = 0; j < f->length; j++) {
      ZxInstruction op = f->code[j];
      zx_link_strings(op, map, q->string_count, 1);
      uint32_t *function = zx_function_operand(op.op, op.args, op.count);
      if (function) {
        *function += first;
      }
      if (op.op == ZX_OP_GLOBAL_GET || op.op == ZX_OP_GLOBAL_SET) {
        uint32_t *place = op.args + (op.op == ZX_OP_GLOBAL_GET);
        uint32_t base = place[1] ? 0 : bases[place[0]];
        place[0] = modules[base ? q->root : place[0]];
        place[1] = base ? base : place[1];
      }
    }
    if (q->parent_count) {
      zx_link_kinds(f, old, new, q->parent_count);
    }
  }
  q->function_count = 0;
  /* Direct calls keep one closure for each function of the program. */
  while (r->direct_functions.heap &&
         r->direct_functions.heap->length < p->function_count) {
    zx_array_push(r, r->direct_functions, zx_void());
  }
  free(old);
  free(new);
  free(map);
  zx_dispose(image);
  for (uint32_t i = 0; i < module_count; i++) {
    if (modules[i] < before) {
      complete_library(r, modules[i], starts[i]);
    } else {
      zx_call(r, zx_closure(r, starts[i], NULL, 0), NULL, 0);
    }
  }
  root = modules[root];
  free(bases);
  free(modules);
  free(starts);
  return *zx_global(r, root, entry);
}

static ZxValue import_scripts(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  if (zx_truth(fn.heap->items[0])) {
    dom_exception(r, "TypeError", "module workers cannot import classic scripts");
  }
  for (size_t i = 0; i < count; i++) {
    ZxValue script = script_source(r, zx_text(r, args[i]), 0);
    if (script.type != ZX_STRING) {
      dom_exception(r, "NetworkError", "cannot fetch worker script");
    }
    ZxRuntime image = {0};
    if (!script_image(r, script, 0, &image)) {
      zx_dispose(&image);
      dom_exception(r, "SyntaxError", "cannot compile worker script");
    }
    ZxValue entry = append_script(r, &image);
    zx_call(r, entry, NULL, 0);
  }
  return zx_void();
}

/* Calls the entry of a script with DOCUMENT as its page. */
static int run_entry(ZxRuntime *r, ZxValue document, ZxValue entry, ZxValue *result) {
  ZxValue *active = host_state(r).heap->items;
  ZxValue live[] = {active[0], entry, document};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  active[0] = document;
  int ok = zx_protected_call(r, entry, NULL, 0, result);
  active[0] = live[0];
  r->roots = roots.parent;
  return ok;
}

/* The caller owns script fetching and the element's load/error events. The
 * document builtin selects the realm during evaluation. The frontend captures
 * its global object in each script closure for subsequent callbacks. */
static int run_script(ZxRuntime *r, ZxValue document, ZxValue source, int module,
                      ZxValue *result) {
  ZxRuntime image = {0};
  if (!script_image(r, source, module, &image)) {
    zx_dispose(&image);
    *result = zx_utf8(r, "cannot compile web script");
    return 0;
  }
  return run_entry(r, document, append_script(r, &image), result);
}

static inline int run_window_script(ZxRuntime *r, ZxValue window, ZxValue source,
                                    int module, ZxValue *result) {
  return run_script(r, window.heap->items[0].heap->items[0], source, module, result);
}

/* The value that NAME, one of language_names, has in a script of DOCUMENT. */
static ZxValue language_value(ZxRuntime *r, ZxValue document, ZxValue name) {
  /* The program gives the values that it names in its texts. */
  ZxValue known = field(r, document, "[[language]]");
  if (known.type == ZX_FUNCTION) {
    known = zx_call(r, known, &name, 1);
    if (known.type != ZX_VOID) {
      return known;
    }
  }
  ZxValue result, source = zx_binary(r, 0, zx_utf8(r, "return "), name);
  if (!run_script(r, document, source, 0, &result)) {
    zx_throw(r, result);
  }
  return result;
}

/* Reads or writes a member of a worker's global object for the first time, which makes
 * it an ordinary one. FN holds the object and the name. */
static ZxValue language_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue scope = fn.heap->items[0], name = fn.heap->items[1];
  ZxValue value = zx_truth(fn.heap->items[2])
                      ? (count ? args[0] : zx_void())
                      : language_value(r, host_state(r).heap->items[0], name);
  ZxRoots roots = {r->roots, &value, 1};
  r->roots = &roots;
  char text[64];
  member_name(name, text);
  define_hidden(r, scope, text, value, 1);
  r->roots = roots.parent;
  return value;
}

/* Gives a worker's global object the names of the language. */
static void language_members(ZxRuntime *r, ZxValue scope) {
  for (const char *at = language_names; *at;) {
    size_t length = strcspn(at, " ");
    ZxValue name = zx_utf8_bytes(r, at, length), desc = zx_object(r, NULL, NULL, 0);
    ZxValue parts[] = {scope, name, zx_boolean(0)};
    put(r, desc, "get", zx_native_closure(r, language_member, parts, 3));
    parts[2] = zx_boolean(1);
    put(r, desc, "set", zx_native_closure(r, language_member, parts, 3));
    put(r, desc, "configurable", zx_boolean(1));
    ZxValue args[] = {scope, name, desc};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), args, 3);
    at += length + (at[length] == ' ');
  }
}
