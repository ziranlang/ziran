/* Script URLs are resolved to immutable bytes at request time. The POSIX host
 * uses its companion compiler to produce a normal, checked ZX image. No user
 * text is interpreted as a command line or passed through a shell. */
#include "zx/heap.h"
#include "zx/link_strings.h"
#include <errno.h>
#include <limits.h>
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

static ZxValue script_source(ZxRuntime *r, ZxValue address) {
  char *url = zx_to_utf8(r, address);
  ZxValue source = zx_void();
  if (!strncasecmp(url, "blob:", 5)) {
    ZxValue object = lookup_blob(r, url);
    BlobData *blob = zx_userdata_data(object, &blob_class);
    if (blob) {
      char *mime = zx_to_utf8(r, field(r, object, "type"));
      if (javascript_mime(mime)) {
        source = zx_utf8_bytes(r, blob->bytes, blob->size);
      }
      free(mime);
    }
  } else if (!strncasecmp(url, "data:", 5)) {
    char *comma = strchr(url + 5, ',');
    if (comma) {
      *comma++ = 0;
      if (javascript_mime(url + 5)) {
        comma[strcspn(comma, "#")] = 0;
        size_t length = decode_percent(comma);
        source = zx_utf8_bytes(r, comma, length);
      }
    }
  }
  free(url);
  return source;
}

static int script_image(ZxRuntime *owner, ZxValue source, int module,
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
  if (ok && posix_spawn(&pid, compiler, NULL, NULL, argv, environ) == 0) {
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

/* importScripts runs in the caller's realm. Relocate the new image into its
 * append-only pools so that callbacks and objects installed by the script
 * remain live after it returns. Script entries have no resource dependencies. */
static void *grow_script_table(void *data, uint32_t n, uint32_t extra, size_t width) {
  if (extra > UINT32_MAX - n || n + extra > SIZE_MAX / width) {
    zx_error("script image too large");
  }
  void *p = realloc(data, (n + extra) * width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static ZxValue append_script(ZxRuntime *r, ZxRuntime *image) {
  ZxProgram *p = &r->program, *q = &image->program;
  if (q->module_count != 1 || q->entry < 0 || q->resource_count) {
    zx_dispose(image);
    dom_exception(r, "SyntaxError", "invalid web script");
  }
  uint32_t m = p->module_count, first = p->function_count;
  p->modules = grow_script_table(p->modules, m, 1, sizeof *p->modules);
  p->strings = grow_script_table(p->strings, p->string_count, q->string_count,
                                 sizeof *p->strings);
  p->functions =
      grow_script_table(p->functions, first, q->function_count, sizeof *p->functions);
  uint32_t *map = grow_script_table(NULL, 0, q->string_count, sizeof *map);
  for (uint32_t i = 0; i < q->string_count; i++) {
    ZxHeap *s = q->strings[i].heap;
    map[i] = p->string_count;
    p->strings[p->string_count++] = zx_string(r, s->text, s->length);
  }
  ZxModule *module = p->modules + m;
  *module = q->modules[0];
  q->module_count = 0;
  p->module_count++;
  module->id = map[module->id];
  module->init += first;
  for (uint32_t i = 0; i < module->export_count; i++) {
    module->exports[i].name = map[module->exports[i].name];
  }
  for (uint32_t i = 0; i < q->function_count; i++) {
    ZxFunction *f = p->functions + p->function_count++;
    *f = q->functions[i];
    f->module = m;
    f->name = map[f->name];
    zx_link_debug_strings(f, map, q->string_count, 1);
    for (uint32_t j = 0; j < f->length; j++) {
      ZxInstruction op = f->code[j];
      zx_link_strings(op, map, q->string_count, 1);
      if (op.op == ZX_OP_CLOSURE) {
        op.args[1] += first;
      }
      if (op.op == ZX_OP_GLOBAL_GET) {
        op.args[1] = m;
      }
      if (op.op == ZX_OP_GLOBAL_SET) {
        op.args[0] = m;
      }
    }
  }
  q->function_count = 0;
  free(map);
  int entry = q->entry;
  zx_dispose(image);
  zx_call(r, zx_closure(r, module->init, NULL, 0), NULL, 0);
  return *zx_global(r, m, (uint32_t)entry);
}

static ZxValue import_scripts(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  if (zx_truth(fn.heap->items[0])) {
    dom_exception(r, "TypeError", "module workers cannot import classic scripts");
  }
  for (size_t i = 0; i < count; i++) {
    ZxValue script = script_source(r, zx_text(r, args[i]));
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

/* The caller owns script fetching and the element's load/error events. The
 * document builtin selects the realm during evaluation. The frontend captures
 * its global object in each script closure for subsequent callbacks. */
static inline int run_window_script(ZxRuntime *r, ZxValue window, ZxValue source,
                                    int module, ZxValue *result) {
  ZxRuntime image = {0};
  if (!script_image(r, source, module, &image)) {
    zx_dispose(&image);
    *result = zx_utf8(r, "cannot compile web script");
    return 0;
  }
  ZxValue entry = append_script(r, &image);
  ZxValue document = window.heap->items[0].heap->items[0];
  ZxValue *active = host_state(r).heap->items;
  ZxValue live[] = {active[0], entry, window};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  active[0] = document;
  int ok = zx_protected_call(r, entry, NULL, 0, result);
  active[0] = live[0];
  r->roots = roots.parent;
  return ok;
}
