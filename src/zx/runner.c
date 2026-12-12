#define _GNU_SOURCE
#include "run_config.h"
#include "json.h"
#include "runner.h"
#include "ui/html/dom.h"
#include "opcodes.h"
#include "c_service.h"

#include <dlfcn.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "platform/posix/image.h"

void zx_register_c_service(ZxRuntime *, const char *, ZxCService);

/* Native assets and filesystem providers read this symbol from the host. */
char zx_app_root[PATH_MAX];

struct RunLibrary {
  char *path, *name, *entry;
  void *library;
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
  ZxValue config = zx_json_parse(r, zx_utf8_bytes(r, bytes, length), 0);
  if (config.type != ZX_OBJECT) {
    zx_error("invalid ZX launch configuration");
  }
  return config;
}

static ZxValue config_read(ZxRuntime *r, int fd, const char *path) {
  size_t length;
  void *bytes = zx_posix_map_file(fd, path, &length);
  ZxValue config = config_parse(r, bytes, length);
  munmap(bytes, length);
  return config;
}

RunView zx_run_view_prepare(ZxRuntime *r) {
  void *view = dlopen("$ORIGIN/zx-view.so", RTLD_NOW | RTLD_GLOBAL);
  if (!view) {
    zx_error("cannot open ZX graphical host: %s", dlerror());
  }
  void (*prepare)(ZxRuntime *) = dlsym(view, "zx_view_prepare");
  RunView run = dlsym(view, "zx_ui_run");
  if (!prepare || !run) {
    zx_error("incompatible ZX graphical host");
  }
  prepare(r);
  return run;
}

/* Launch configuration paths stay relative to the configuration file so a
 * packaged runner, image and providers can move together. */
static char *resolve_path(const char *base, const char *path) {
  if (*path == '/') {
    return strdup(path);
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
  RunProviders providers = {.count = modules.heap->length};
  providers.libraries = calloc(providers.count, sizeof *providers.libraries);
  if (providers.count && !providers.libraries) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < providers.count; i++) {
    ZxValue module = modules.heap->items[i];
    char *path = text(r, module, "path");
    providers.libraries[i] = (RunLibrary){
        .path = *base ? resolve_path(base, path) : path,
        .name = text(r, module, "name"),
        .entry = text(r, module, "entry"),
        .string_service = zx_truth(property(r, module, "stringService")),
        .ui = zx_truth(property(r, module, "ui")),
    };
    if (*base) {
      free(path);
    }
  }
  return providers;
}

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

static void require_binding(void *host, const ZxRuntime *r, uint32_t op, uint32_t id) {
  unsigned char *needed = host;
  if (op == ZX_OP_NATIVE) {
    needed[PACK_NATIVE] = 1;
  } else if (op == ZX_OP_BUILTIN) {
    needed[PACK_DATA] |= id == 12 || id == 13;
  } else {
    const ZxHeap *name = r->program.strings[id].heap;
    for (int k = FIRST_SERVICE; k < PACK_COUNT; k++) {
      const char *key = standard[k].name;
      size_t i = 0;
      while (i < name->length && key[i] && name->text[i] == (unsigned char)key[i]) {
        i++;
      }
      if (i == name->length && !key[i]) {
        needed[k] = 1;
        break;
      }
    }
  }
}

static RunProviders direct_providers(ZxRuntime *r, const char *image) {
  unsigned char needed[PACK_COUNT] = {0};
  ZxImageBindings bindings = {needed, require_binding};
  zx_posix_load_image(r, open(image, O_RDONLY), image, &bindings);
  RunProviders providers = {0};
  for (int k = FIRST_SERVICE; k < PACK_COUNT; k++) {
    providers.needs_view |= needed[k] && standard[k].ui;
  }
  // The graphical host already owns its data store.
  if (providers.needs_view || r->program.view >= 0) {
    needed[PACK_DATA] = 0;
  }
  for (int k = 0; k < PACK_COUNT; k++) {
    if (needed[k]) {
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
  return providers;
}

RunProviders zx_run_image_load(ZxRuntime *runtime, int argc, char **argv) {
  /* Runner options precede the image path; everything after it belongs to
   * the application and stays visible through the process command line. */
  const char *configuration_file = NULL;
  int at = 1;
  while (at + 1 < argc) {
    if (!strcmp(argv[at], "--config")) {
      configuration_file = argv[at + 1];
      at += 2;
    } else if (!strcmp(argv[at], "--embed-parent")) {
      if (setenv(ZIRAN_EMBED_PARENT, argv[at + 1], 1)) {
        zx_error("cannot pass the embed parent window");
      }
      at += 2;
    } else {
      break;
    }
  }
  const char *image = at < argc ? argv[at] : NULL;
  const char *configuration =
      configuration_file ? configuration_file : getenv(ZIRAN_RUN_CONFIG);
  const char *descriptor = getenv(ZIRAN_RUN_CONFIG_FD);
  if (!configuration && !descriptor) {
    if (!image) {
      zx_error("usage: ziran-run [--config FILE] [--embed-parent WINDOW] "
               "app.zx [ARGUMENT...]");
    }
    const char *last = strrchr(image, '/');
    size_t length = last ? (size_t)(last - image) : 1;
    if (length >= sizeof zx_app_root) {
      zx_error("invalid application root");
    }
    memcpy(zx_app_root, last ? image : ".", length ? length : 1);
    return direct_providers(runtime, image);
  }
  if (!configuration && descriptor) {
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
    zx_posix_load_image(runtime, (int)image_fd.number, "ZX image", NULL);
    free(root);
    RunProviders providers = providers_load(&r, modules, "");
    zx_dispose(&r);
    return providers;
  }
  ZxRuntime r = {0};
  ZxValue config = config_read(&r, open(configuration, O_RDONLY), configuration);
  ZxValue modules = property(&r, config, "libraries");
  ZxValue root = property(&r, config, "root");
  const char *slash = strrchr(configuration, '/');
  char *base =
      slash ? strndup(configuration,
                      slash == configuration ? 1 : (size_t)(slash - configuration))
            : strdup(".");
  if (!base) {
    zx_error("out of memory");
  }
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
  if (!image) {
    ZxValue configured = property(&r, config, "image");
    if (configured.type != ZX_STRING) {
      zx_error("usage: ziran-run [--config FILE] app.zx [ARGUMENT...]");
    }
    char *name = zx_to_utf8_bytes(&r, configured, NULL);
    image = resolve_path(base, name);
    free(name);
  }
  RunProviders providers = providers_load(&r, modules, base);
  free(base);
  zx_posix_load_image(runtime, open(image, O_RDONLY), image, NULL);
  if (image != (at < argc ? argv[at] : NULL)) {
    free((void *)image);
  }
  zx_dispose(&r);
  return providers;
}

static void load_library(RunLibrary *library) {
  library->library = dlopen(library->path, RTLD_NOW | RTLD_GLOBAL);
  if (!library->library) {
    zx_error("cannot load native provider %s: %s", library->name, dlerror());
  }
}

void zx_run_providers_prepare(ZxRuntime *r, RunProviders providers) {
  html_dom_install(r);
  /* Headless apps can supply a platform for UI-dependent host services. */
  for (size_t i = 0; i < providers.count; i++) {
    if (providers.libraries[i].ui) {
      load_library(&providers.libraries[i]);
    }
  }
  for (size_t i = 0; i < providers.count; i++) {
    RunLibrary *library = &providers.libraries[i];
    if (!library->library) {
      load_library(library);
    }
  }
  for (size_t i = 0; i < providers.count; i++) {
    RunLibrary *library = &providers.libraries[i];
    dlerror();
    void *entry = dlsym(library->library, library->entry);
    const char *error = dlerror();
    if (error || !entry) {
      zx_error("native provider %s has no entry %s", library->name, library->entry);
    }
    if (library->runtime_only) {
      ((void (*)(ZxRuntime *))entry)(r);
    } else if (library->string_service) {
      zx_register_c_service(r, library->name, (ZxCService)entry);
    } else {
      ((void (*)(ZxRuntime *, void *))entry)(r, NULL);
    }
  }
}

void zx_run_providers_dispose(RunProviders providers) {
  for (size_t i = providers.count; i > 0; i--) {
    if (providers.libraries[i - 1].library) {
      dlclose(providers.libraries[i - 1].library);
    }
    if (!providers.libraries[i - 1].built_in) {
      free(providers.libraries[i - 1].path);
      free(providers.libraries[i - 1].name);
      free(providers.libraries[i - 1].entry);
    }
  }
  free(providers.libraries);
}
