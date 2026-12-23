#define _GNU_SOURCE
#include "../platform/image.h"
#include "run_config.h"
#ifdef _WIN32
#include "html_missing.h"
#endif
#include "host_bindings.h"
#include "image.h"
#include "../../modules/json/host.h"
#include "runner.h"
#include "hot_code.h"
#include "opcodes.h"
#include "c_service.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include "platform/environment.h"
#include "platform/files.h"
#include <errno.h>
#include "platform/windows/host.h"
#include "platform/windows/providers.h"
#else
#include <dlfcn.h>
#include "services.h"
#ifdef __linux__
#include "native_abi.h"
#include <link.h>
#endif
#include "platform/posix/image.h"
#include "ui.h"
#ifndef ZIRAN_UI
double (*zx_ui_timers)(ZxRuntime *, int run);
#endif
#endif

void zx_register_c_service(ZxRuntime *, const char *, ZxCService);

/* Native assets and filesystem providers read this symbol from the host. */
#ifdef _WIN32
char zx_app_root[32768 * 3]; /* UTF-8 for up to 32767 UTF-16 code units. */
#else
char zx_app_root[PATH_MAX];
#endif

struct RunLibrary {
  char *path, *name, *entry;
  void *library, *registration;
  int string_service, ui, built_in, runtime_only;
};

static ZxValue property(ZxRuntime *r, ZxValue object, const char *name) {
  return object.type == ZX_OBJECT ? zx_get(r, object, zx_utf8(r, name)) : zx_void();
}

static char *text(ZxRuntime *r, ZxValue object, const char *name) {
  ZxValue value = property(r, object, name);
  if (value.type != ZX_STRING) {
    zx_error("invalid ZX launch configuration field %s", name);
  }
  return zx_to_utf8_bytes(r, value, NULL);
}

static ZxValue config_parse(ZxRuntime *r, const char *bytes, size_t length) {
  ZiranJsonHostResult parsed = ziran_json_host_read(r, zx_utf8_bytes(r, bytes, length));
  if (parsed.error) {
    zx_error("invalid launch JSON at %zu: %s", parsed.offset, parsed.error);
  }
  ZxValue config = parsed.value;
  if (config.type != ZX_OBJECT) {
    zx_error("invalid ZX launch configuration");
  }
  return config;
}

#ifdef _WIN32
static const void *map_file(const char *path, size_t *length) {
  const void *bytes = zx_windows_map_file(path, length);
  if (!bytes) {
    zx_error("cannot read %s", path);
  }
  return bytes;
}

static ZxValue config_file(ZxRuntime *r, const char *path) {
  size_t length;
  const void *bytes = map_file(path, &length);
  ZxValue config = config_parse(r, bytes, length);
  UnmapViewOfFile(bytes);
  return config;
}

static void load_image(ZxRuntime *r, const char *image) {
  /* Launches keep the mapping resident: bodies decode on first call. */
  zx_load_image_file(r, image, NULL);
}

RunView zx_run_view_prepare(ZxRuntime *r) {
#ifdef ZIRAN_UI
  /* The graphical host links into the runner (Makefile's WINDOWS_UI_HOST). */
  int zx_ui_run(ZxRuntime *);
  void zx_view_prepare(ZxRuntime *);
  zx_view_prepare(r);
  return zx_ui_run;
#else
  (void)r;
  zx_error("the Windows runner has no graphical host");
#endif
}
#else
static ZxValue config_read(ZxRuntime *r, int fd, const char *path) {
  size_t length;
  void *bytes = zx_posix_map_file(fd, path, &length);
  ZxValue config = config_parse(r, bytes, length);
  munmap(bytes, length);
  return config;
}

static ZxValue config_file(ZxRuntime *r, const char *path) {
  return config_read(r, open(path, O_RDONLY), path);
}

#ifdef __linux__
static void check_provider_layout(void *handle, const char *name) {
  int (*matches)(const uint32_t *, size_t) = dlsym(handle, "zx_provider_abi_v1");
  /* dlsym also searches dependencies. A dependent library cannot vouch
     for a provider that was built against another runtime. */
  Dl_info info;
  struct link_map *owner = NULL;
  if (!matches || dlinfo(handle, RTLD_DI_LINKMAP, &owner) || !owner ||
      !dladdr((void *)matches, &info) ||
      (uintptr_t)info.dli_fbase != (uintptr_t)owner->l_addr ||
      !matches(zx_native_layout, sizeof zx_native_layout)) {
    zx_error("native provider %s does not match the runner ABI", name);
  }
}
#endif

RunView zx_run_view_prepare(ZxRuntime *r) {
  void *view = dlopen("$ORIGIN/zx-view.so", RTLD_NOW | RTLD_GLOBAL);
  if (!view) {
    zx_error("cannot open ZX graphical host: %s", dlerror());
  }
#ifdef __linux__
  check_provider_layout(view, "zx-view");
#endif
  void (*prepare)(ZxRuntime *) = dlsym(view, "zx_view_prepare");
  RunView run = dlsym(view, "zx_ui_run");
  double (**timers)(ZxRuntime *, int) = dlsym(view, "zx_ui_timers");
  if (!prepare || !run || !timers) {
    zx_error("incompatible ZX graphical host");
  }
  /* The runner's document keeps the timers and the window runs them. */
  zx_run_timers_take(timers);
  prepare(r);
  return run;
}
#endif

static char *parent_directory(const char *path) {
  char *base = strdup(path);
  if (!base) {
    zx_error("out of memory");
  }
#ifdef _WIN32
  if (host_parent(base)) {
    return base;
  }
#else
  char *slash = strrchr(base, '/');
  if (slash) {
    slash[slash == base] = 0;
    return base;
  }
#endif
  free(base);
  base = strdup(".");
  if (!base) {
    zx_error("out of memory");
  }
  return base;
}

/* Launch configuration paths stay relative to the configuration file so a
 * packaged runner, image and providers can move together. */
static char *resolve_path(const char *base, const char *path) {
#ifdef _WIN32
  int absolute = host_absolute(path);
#else
  int absolute = path[0] == '/';
#endif
  if (absolute) {
    char *copy = strdup(path);
    if (!copy) {
      zx_error("out of memory");
    }
    return copy;
  }
  size_t base_length = strlen(base), path_length = strlen(path);
  int separator = base_length && base[base_length - 1] != '/';
  char *joined = malloc(base_length + (size_t)separator + path_length + 1);
  if (!joined) {
    zx_error("out of memory");
  }
  memcpy(joined, base, base_length);
  if (separator) {
    joined[base_length++] = '/';
  }
  memcpy(joined + base_length, path, path_length + 1);
  return joined;
}

static RunProviders providers_load(ZxRuntime *r, ZxValue modules, const char *base) {
  if (modules.type != ZX_ARRAY) {
    zx_error("invalid ZX launch configuration");
  }
  RunProviders providers = {0};
  size_t count = modules.heap->length;
  providers.libraries = calloc(count, sizeof *providers.libraries);
  if (count && !providers.libraries) {
    zx_error("out of memory");
  }
  for (size_t index = 0; index < count; index++) {
    ZxValue module = modules.heap->items[index];
    if (property(r, module, "external").type != ZX_VOID) {
      if (!providers.external_services) {
        providers.external_services =
            calloc(count, sizeof *providers.external_services);
        if (!providers.external_services) {
          zx_error("out of memory");
        }
      }
      providers.external_services[providers.external_count++] =
          text(r, module, "external");
      continue;
    }
    size_t i = providers.count++;
    providers.needs_html |= zx_truth(property(r, module, "html"));
    char *path = text(r, module, "path");
    providers.libraries[i] = (RunLibrary){
        .path = *base ? resolve_path(base, path) : path,
        .name = text(r, module, "name"),
        .entry = text(r, module, "entry"),
        .string_service = zx_truth(property(r, module, "stringService")),
        .ui = zx_truth(property(r, module, "ui")),
    };
#ifdef _WIN32
    providers.needs_view |= providers.libraries[i].ui;
#endif
    if (*base) {
      free(path);
    }
  }
  return providers;
}

#ifndef _WIN32
/* Direct images can use the standard provider pack beside the executable.
 * Explicit package configurations supply their own provider set instead. */
enum { PACK_NATIVE, PACK_DATA, FIRST_SERVICE };

static const RunLibrary standard[] = {
    [PACK_NATIVE] = {.name = "native",
                     .entry = "zx_runner_register",
                     .path = "$ORIGIN/zx-modules.so"},
    [PACK_DATA] = {.name = "data",
                   .entry = "zx_data_prepare",
                   .path = "$ORIGIN/zx-data.so",
                   .runtime_only = 1},
    [FIRST_SERVICE] = {.name = "clipboard",
                       .entry = "zx_timed_clipboard_prepare",
                       .path = "$ORIGIN/zx-clipboard.so"},
    {.name = "desktop", .entry = "zx_desktop_prepare", .path = "$ORIGIN/zx-desktop.so"},
    {.name = "http", .entry = "zx_http_prepare", .path = "$ORIGIN/zx-http.so"},
    {.name = "namespace",
     .entry = "zx_namespace_prepare",
     .path = "$ORIGIN/zx-namespace.so"},
    {.name = "process", .entry = "zx_process_prepare", .path = "$ORIGIN/zx-process.so"},
    {.name = "scroll",
     .entry = "zx_scroll_prepare",
     .path = "$ORIGIN/zx-scroll.so",
     .ui = 1},
    {.name = "terminal",
     .entry = "zx_terminal_prepare",
     .path = "$ORIGIN/zx-terminal.so"},
    {.name = "theme",
     .entry = "zx_theme_prepare",
     .path = "$ORIGIN/zx-theme.so",
     .ui = 1}};

enum { PACK_COUNT = sizeof standard / sizeof *standard };

typedef struct RunImport {
  uint32_t op, id;
} RunImport;

typedef struct {
  RunProviders *providers;
  unsigned char *needed;
} RunBindings;

static int binding_named(const ZxHeap *name, const char *key) {
  size_t i = 0;
  while (i < name->length && key[i] && name->text[i] == (unsigned char)key[i]) {
    i++;
  }
  return i == name->length && !key[i];
}

static int external_service(const RunProviders *providers, const ZxHeap *name) {
  for (size_t i = 0; i < providers->external_count; i++) {
    if (binding_named(name, providers->external_services[i])) {
      return 1;
    }
  }
  return 0;
}

static void require_binding(void *host, const ZxRuntime *r, uint32_t op, uint32_t id) {
  RunBindings *bindings = host;
  RunProviders *providers = bindings->providers;
  if (op != ZX_OP_BUILTIN) {
    if (providers->import_count == providers->import_capacity) {
      size_t n = providers->import_capacity ? providers->import_capacity * 2 : 16;
      if (n < providers->import_capacity || n > SIZE_MAX / sizeof(RunImport)) {
        zx_error("too many ZX01 imports");
      }
      RunImport *imports = realloc(providers->imports, n * sizeof *imports);
      if (!imports) {
        zx_error("out of memory");
      }
      providers->imports = imports;
      providers->import_capacity = n;
    }
    providers->imports[providers->import_count++] = (RunImport){op, id};
  } else if (id == ZX_BUILTIN_QUERY_SELECTOR || id == ZX_BUILTIN_ELEMENT_BY_ID ||
             id == ZX_BUILTIN_DOM_PARSER || id == ZX_BUILTIN_PARSE_HTML_UNSAFE ||
             id == ZX_BUILTIN_DYNAMIC_IMPORT) {
    /* import() of a URL goes through the document's module loader. */
    providers->needs_html = 1;
  }
  if (op == ZX_OP_NATIVE && zx_html_binding(r->program.strings[id].heap)) {
    providers->needs_html = 1;
  }
  unsigned char *needed = bindings->needed;
  if (!needed) {
    return;
  }
  if (op == ZX_OP_NATIVE) {
    needed[PACK_NATIVE] |= !zx_host_binding(r->program.strings[id].heap);
  } else if (op == ZX_OP_BUILTIN) {
    needed[PACK_DATA] |= id == ZX_BUILTIN_READ_DATA || id == ZX_BUILTIN_WRITE_DATA;
  } else {
    const ZxHeap *name = r->program.strings[id].heap;
    for (int k = FIRST_SERVICE; k < PACK_COUNT; k++) {
      if (binding_named(name, standard[k].name)) {
        needed[k] = 1;
        break;
      }
    }
  }
}

static void read_program(ZxRuntime *r, int fd, const char *name,
                         RunProviders *providers, unsigned char *needed,
                         ZxImageLayout *layout) {
  RunBindings requirements = {providers, needed};
  ZxImageBindings bindings = {&requirements, require_binding};
  if (layout) {
    /* Inspectors and ahead-of-time builds want the full checked decode with
       offsets: load the eager way and release the mapping right after. */
    size_t length;
    void *bytes = zx_posix_map_file(fd, name, &length);
    zx_load_image(r, bytes, length, layout, &bindings);
    munmap(bytes, length);
    return;
  }
  /* Launches keep the mapping resident: bodies decode on first call and a
     digest the store records as verified skips the checked decode. */
  zx_load_image_fd(r, fd, name, &bindings);
}

/* Launches normally name no provider for scalar data. Packages ship it beside
 * the runner. Add it only when the program itself reads or writes data. */
static void provide_data(ZxRuntime *r, RunProviders *providers,
                         const unsigned char *needed) {
  const RunLibrary *data = &standard[PACK_DATA];
  // The graphical host already owns its data store.
  if (!needed[PACK_DATA] || providers->needs_view || r->program.view >= 0) {
    return;
  }
  for (size_t i = 0; i < providers->count; i++) {
    if (!strcmp(providers->libraries[i].entry, data->entry)) {
      return;
    }
  }
  RunLibrary *libraries =
      realloc(providers->libraries, (providers->count + 1) * sizeof *libraries);
  if (!libraries) {
    zx_error("out of memory");
  }
  libraries[providers->count] = *data;
  libraries[providers->count++].built_in = 1;
  providers->libraries = libraries;
}

static RunProviders direct_providers(ZxRuntime *r, const char *image) {
  unsigned char needed[PACK_COUNT] = {0};
  RunProviders providers = {0};
  read_program(r, open(image, O_RDONLY), image, &providers, needed, NULL);
  for (int k = FIRST_SERVICE; k < PACK_COUNT; k++) {
    providers.needs_view |= needed[k] && standard[k].ui;
  }
  for (int k = 0; k < PACK_COUNT; k++) {
    if (needed[k] && k != PACK_DATA) {
      if (!providers.libraries) {
        providers.libraries = calloc(PACK_COUNT, sizeof *standard);
        if (!providers.libraries) {
          zx_error("out of memory");
        }
      }
      RunLibrary *library = &providers.libraries[providers.count++];
      *library = standard[k];
      library->built_in = 1;
    }
  }
  provide_data(r, &providers, needed);
  return providers;
}

static RunProviders descriptor_providers(ZxRuntime *runtime, const char *descriptor) {
  char *end;
  long fd = strtol(descriptor, &end, 10);
  if (end == descriptor || *end || fd <= STDERR_FILENO || fd > INT_MAX ||
      unsetenv(ZIRAN_RUN_CONFIG_FD)) {
    zx_error("invalid ZX launch configuration descriptor");
  }
  ZxRuntime r = {0};
  ZxValue config = config_read(&r, (int)fd, "ZX launch configuration");
  ZxValue modules = property(&r, config, "libraries");
  ZxValue image_fd = property(&r, config, "imageFd");
  char *root = text(&r, config, "root");
  if (modules.type != ZX_ARRAY || image_fd.type != ZX_NUMBER ||
      !(image_fd.number > STDERR_FILENO && image_fd.number <= INT_MAX) ||
      strlen(root) >= sizeof zx_app_root) {
    zx_error("invalid ZX launch configuration");
  }
  strcpy(zx_app_root, root);
  free(root);
  RunProviders providers = providers_load(&r, modules, "");
  unsigned char needed[PACK_COUNT] = {0};
#ifdef __linux__
  int image_copy = property(&r, config, "hotCode").type == ZX_VOID
                       ? -1
                       : fcntl((int)image_fd.number, F_DUPFD_CLOEXEC, 3);
#endif
  read_program(runtime, (int)image_fd.number, "ZX image", &providers, needed, NULL);
  provide_data(runtime, &providers, needed);
#ifdef __linux__
  ZxValue hot = property(&r, config, "hotCode");
  if (hot.type != ZX_VOID) {
    char *digest = text(&r, hot, "digest"), *library = text(&r, hot, "library");
    char *compiler = text(&r, hot, "compiler");
    zx_hot_code_begin(runtime, image_copy, digest, library, compiler);
    free(digest);
    free(library);
    free(compiler);
  }
#endif
  zx_dispose(&r);
  return providers;
}
#endif

#ifdef __linux__
/* The binder checks the digest of exactly the bytes decoded here. No module
 * initialization, host callback or application entry may precede this check. */
static void *load_aot(ZxRuntime *runtime, const char *image, const char *library,
                      RunProviders *providers) {
  ZxImageLayout layout = {0};
  unsigned char needed[PACK_COUNT] = {0};
  read_program(runtime, open(image, O_RDONLY), image, providers, needed, &layout);
  provide_data(runtime, providers, needed);
  free(layout.module_offsets);
  free(layout.function_offsets);
  free(layout.resource_payloads);
  void *handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    zx_error("cannot open ZX01 compiled code: %s", dlerror());
  }
  int (*bind)(ZxRuntime *, const char *, const uint32_t *, size_t) =
      dlsym(handle, "zx_bind_aot_v2");
  if (!bind ||
      !bind(runtime, layout.digest, zx_native_layout, sizeof zx_native_layout)) {
    zx_error("ZX01 compiled code does not match the image or runner ABI");
  }
  memcpy(providers->aot_digest, layout.digest, sizeof providers->aot_digest);
  for (uint32_t i = 0; i < runtime->program.function_count; i++) {
    if (!runtime->program.functions[i].native) {
      zx_error("ZX01 compiled code missing function %u", i);
    }
  }
  return handle;
}
#endif

static RunProviders configured_providers(ZxRuntime *runtime, const char *configuration,
                                         const char *image) {
  ZxRuntime r = {0};
  ZxValue config = config_file(&r, configuration);
  ZxValue modules = property(&r, config, "libraries");
  ZxValue root = property(&r, config, "root");
  char *base = parent_directory(configuration);
  if (root.type == ZX_STRING) {
    char *configured = zx_to_utf8_bytes(&r, root, NULL);
    char *resolved = resolve_path(base, configured);
    free(configured);
    if (strlen(resolved) >= sizeof zx_app_root) {
      zx_error("invalid ZX launch configuration root");
    }
    strcpy(zx_app_root, resolved);
    free(resolved);
  } else if (strlen(base) >= sizeof zx_app_root) {
    zx_error("invalid ZX launch configuration root");
  } else {
    strcpy(zx_app_root, base);
  }
#ifdef _WIN32
  host_normalize(zx_app_root);
#endif
  char *resolved_image = NULL;
  if (!image) {
    ZxValue configured = property(&r, config, "image");
    if (configured.type != ZX_STRING) {
      zx_error("usage: ziran-run [--config FILE] app.zx [ARGUMENT...]");
    }
    char *name = zx_to_utf8_bytes(&r, configured, NULL);
    image = resolved_image = resolve_path(base, name);
    free(name);
  }
  RunProviders providers = providers_load(&r, modules, base);
  ZxValue aot = property(&r, config, "aot");
  if (aot.type == ZX_VOID) {
#ifdef _WIN32
    load_image(runtime, image);
#else
    unsigned char needed[PACK_COUNT] = {0};
    read_program(runtime, open(image, O_RDONLY), image, &providers, needed, NULL);
    provide_data(runtime, &providers, needed);
#endif
  } else {
#ifdef __linux__
    char *name = text(&r, config, "aot");
    char *library = resolve_path(base, name);
    providers.aot = load_aot(runtime, image, library, &providers);
    free(library);
    free(name);
#else
    zx_error("ZX01 AOT packages require Linux");
#endif
  }
  free(base);
  free(resolved_image);
  zx_dispose(&r);
  return providers;
}

RunProviders zx_run_image_load(ZxRuntime *runtime, int argc, char **argv) {
  /* Runner options end at the image. Remaining arguments belong to the app. */
  const char *configuration = NULL;
  int at = 1;
  while (at < argc) {
    if (!strcmp(argv[at], "--config")) {
      if (++at == argc) {
        zx_error("--config requires a launch configuration");
      }
      configuration = argv[at++];
    } else if (!strcmp(argv[at], "--embed-parent")) {
#ifdef _WIN32
      zx_error("the Windows runner has no graphical host");
#else
      if (++at == argc || setenv(ZIRAN_EMBED_PARENT, argv[at++], 1)) {
        zx_error("cannot pass the embed parent window");
      }
#endif
    } else {
      break;
    }
  }
  const char *image = at < argc ? argv[at] : NULL;
#ifdef _WIN32
  errno = 0;
  char *path = configuration ? NULL : host_environment(ZIRAN_RUN_CONFIG);
  if (!path && errno) {
    zx_error("cannot read Windows launch configuration path: %s", strerror(errno));
  }
  if (configuration || path) {
    RunProviders providers =
        configured_providers(runtime, configuration ? configuration : path, image);
    free(path);
    return providers;
  }
#else
  if (!configuration) {
    configuration = getenv(ZIRAN_RUN_CONFIG);
  }
  if (configuration) {
    return configured_providers(runtime, configuration, image);
  }
  const char *descriptor = getenv(ZIRAN_RUN_CONFIG_FD);
  if (descriptor) {
    return descriptor_providers(runtime, descriptor);
  }
#endif
  if (!image) {
    zx_error("usage: ziran-run [--config FILE] app.zx [ARGUMENT...]");
  }
  char *base = parent_directory(image);
  if (strlen(base) >= sizeof zx_app_root) {
    zx_error("invalid application root");
  }
  strcpy(zx_app_root, base);
  free(base);
#ifdef _WIN32
  load_image(runtime, image);
  return (RunProviders){0};
#else
  return direct_providers(runtime, image);
#endif
}

#ifdef _WIN32
static void load_library(RunLibrary *library) {
  /* Resolve imported DLLs beside the selected provider, including after a
   * package has moved. LOAD_WITH_ALTERED_SEARCH_PATH needs an absolute path. */
  char *path = host_realpath(library->path);
  if (!path) {
    zx_error("cannot open native provider %s: %s", library->name, library->path);
  }
  for (char *p = path; *p; p++) {
    if (*p == '/') {
      *p = '\\';
    }
  }
  WCHAR *wide = zx_windows_path(path);
  if (!wide) {
    zx_error("invalid provider path %s", path);
  }
  library->library = LoadLibraryExW(wide, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!library->library) {
    zx_error("cannot load native provider %s from %s (Windows error %lu)",
             library->name, path, (unsigned long)GetLastError());
  }
  free(wide);
  free(path);
}

static void register_builtins(ZxRuntime *r, RunProviders providers) {
  void zx_runner_register(ZxRuntime *, void *);
  unsigned replaced = 0;
  for (size_t i = 0; i < providers.count; i++) {
    const RunLibrary *library = &providers.libraries[i];
    for (size_t k = 0; k < WINDOWS_BUILTIN_COUNT; k++) {
      if (!library->string_service &&
          !strcmp(library->entry, windows_builtins[k].entry)) {
        replaced |= 1u << k;
      }
    }
  }
  if (!replaced) {
    zx_runner_register(r, NULL);
    return;
  }
  for (size_t k = 0; k < WINDOWS_BUILTIN_COUNT; k++) {
    if (!(replaced & (1u << k))) {
      const char *name = windows_builtins[k].entry;
      void *entry = (void *)GetProcAddress(GetModuleHandleW(NULL), name);
      if (!entry) {
        zx_error("Windows runner has no entry %s", name);
      }
      ((void (*)(ZxRuntime *, void *))entry)(r, NULL);
    }
  }
}
#else
static void load_library(RunLibrary *library) {
  library->library = dlopen(library->path, RTLD_NOW | RTLD_GLOBAL);
  if (!library->library) {
    zx_error("cannot load native provider %s: %s", library->name, dlerror());
  }
}

#endif

#ifndef _WIN32
static double (*html_timers)(ZxRuntime *, int);
static int (*html_active)(ZxRuntime *);
static double (*host_timers)(ZxRuntime *, int);

double zx_run_html_timers(ZxRuntime *r, int run) {
  return html_timers ? html_timers(r, run) : host_timers ? host_timers(r, run) : -1;
}

int zx_run_html_active(ZxRuntime *r) {
  return html_active && html_active(r);
}

void zx_run_timers_take(double (**slot)(ZxRuntime *, int)) {
  if (*slot != zx_run_html_timers) {
    host_timers = *slot;
    *slot = zx_run_html_timers;
  }
}

/* The HTML document is a browser platform, not part of the ZX runner. Only
 * an image that uses it loads it, from beside the runner. */
static void load_html(ZxRuntime *r) {
  void *html = dlopen("$ORIGIN/zx-html.so", RTLD_NOW | RTLD_GLOBAL);
  if (!html) {
    zx_error("this program uses the HTML document, but zx-html.so cannot be loaded: %s",
             dlerror());
  }
#ifdef __linux__
  check_provider_layout(html, "zx-html");
#endif
  void (*prepare)(ZxRuntime *) = dlsym(html, "zx_html_prepare");
  html_timers = dlsym(html, "zx_html_timers");
  html_active = dlsym(html, "zx_html_active");
  if (!prepare || !html_timers || !html_active) {
    zx_error("zx-html.so does not match this runner");
  }
  prepare(r);
}
#else
int zx_run_html_active(ZxRuntime *r) {
  (void)r;
  return 0;
}

void zx_run_timers_take(double (**slot)(ZxRuntime *, int)) {
  (void)slot;
}

double zx_run_html_timers(ZxRuntime *r, int run) {
  (void)r;
  (void)run;
  return -1;
}
#endif

void zx_run_providers_prepare(ZxRuntime *r, RunProviders providers) {
#ifdef _WIN32
  register_builtins(r, providers);
  zx_register_native(r, "html.document", html_missing);
#else
  if (providers.needs_html) {
    load_html(r);
  }
  /* Timers are a host service of every program. A loaded HTML document keeps
   * them in its window, with its other tasks; without one the timer host
   * serves them. */
  if (!providers.needs_html) {
    zx_ui_timers_install(r);
    zx_run_timers_take(&zx_ui_timers);
  }
  /* Headless apps can supply a platform for UI-dependent host services. */
  for (size_t i = 0; i < providers.count; i++) {
    if (providers.libraries[i].ui) {
      load_library(&providers.libraries[i]);
    }
  }
#endif
  for (size_t i = 0; i < providers.count; i++) {
    RunLibrary *library = &providers.libraries[i];
    if (!library->library) {
      load_library(library);
    }
  }
  for (size_t i = 0; i < providers.count; i++) {
    RunLibrary *library = &providers.libraries[i];
#ifdef _WIN32
    void *entry = (void *)GetProcAddress(library->library, library->entry);
#else
    void *entry = dlsym(library->library, library->entry);
#ifdef __linux__
    check_provider_layout(library->library, library->name);
#endif
#endif
    if (!entry) {
      zx_error("native provider %s has no entry %s", library->name, library->entry);
    }
    library->registration = entry;
  }
  /* Validate every shared object before invoking the first registration. */
  for (size_t i = 0; i < providers.count; i++) {
    RunLibrary *library = &providers.libraries[i];
    void *entry = library->registration;
    if (library->runtime_only) {
      ((void (*)(ZxRuntime *))entry)(r);
    } else if (library->string_service) {
      zx_register_c_service(r, library->name, (ZxCService)entry);
    } else {
      ((void (*)(ZxRuntime *, void *))entry)(r, NULL);
    }
  }
#ifndef _WIN32
  /* No module initializer has run yet. Resolve cold imports too. Never call
     a service simply to find out whether its contract is registered. */
  for (size_t i = 0; i < providers.import_count; i++) {
    RunImport item = providers.imports[i];
    ZxValue name = r->program.strings[item.id];
    if (item.op == ZX_OP_NATIVE) {
      (void)zx_native(r, name);
    } else if (item.op == ZX_OP_SERVICE && !r->explicit_services &&
               zx_apps_binding(name.heap)) {
      continue;
    } else if (!zx_has_service(r, name, item.op == ZX_OP_VALUE_SERVICE) &&
               !external_service(&providers, name.heap)) {
      zx_error("ZX01 missing %s service %s",
               item.op == ZX_OP_VALUE_SERVICE ? "value" : "string",
               zx_to_utf8(r, name));
    }
  }
#endif
}

void zx_run_providers_dispose(RunProviders providers) {
  for (size_t i = providers.count; i > 0; i--) {
    if (providers.libraries[i - 1].library) {
#ifdef _WIN32
      FreeLibrary(providers.libraries[i - 1].library);
#else
      dlclose(providers.libraries[i - 1].library);
#endif
    }
    if (!providers.libraries[i - 1].built_in) {
      free(providers.libraries[i - 1].path);
      free(providers.libraries[i - 1].name);
      free(providers.libraries[i - 1].entry);
    }
  }
  for (size_t i = 0; i < providers.external_count; i++) {
    free(providers.external_services[i]);
  }
  free(providers.external_services);
  free(providers.imports);
  free(providers.libraries);
#ifdef __linux__
  if (providers.aot) {
    dlclose(providers.aot);
  }
#endif
}
