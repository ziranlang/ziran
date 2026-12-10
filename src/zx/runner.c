#define _GNU_SOURCE
#include "run_config.h"
#include "json.h"
#include "runner.h"
#include "c_service.h"

#include <dlfcn.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void zx_register_c_service(ZxRuntime *, const char *, ZxCService);

/* Native assets and filesystem providers read this symbol from the host. */
char zx_app_root[PATH_MAX];

struct RunLibrary {
  char *path, *name, *entry;
  void *library;
  int string_service, ui;
};

static ZxValue property(ZxRuntime *r, ZxValue object, const char *name) {
  return zx_get(r, object, zx_utf8(r, name));
}

static char *text(ZxRuntime *r, ZxValue object, const char *name) {
  ZxValue value = property(r, object, name);
  if (value.type != ZX_STRING) {
    zx_error("invalid ZX launch configuration field %s", name);
  }
  return zx_to_utf8_bytes(r, value, NULL);
}

static ZxValue config_read(ZxRuntime *r, int fd) {
  struct stat status;
  if (fstat(fd, &status) || !S_ISREG(status.st_mode) || status.st_size <= 0 ||
      (uintmax_t)status.st_size > SIZE_MAX) {
    zx_error("cannot read ZX launch configuration");
  }
  size_t size = (size_t)status.st_size;
  FILE *file = fdopen(fd, "rb");
  char *bytes = malloc(size);
  if (!file || !bytes || fread(bytes, 1, size, file) != size || fclose(file)) {
    zx_error("cannot read ZX launch configuration");
  }
  ZxValue config = zx_json_parse(r, zx_utf8_bytes(r, bytes, size), 0);
  free(bytes);
  if (config.type != ZX_OBJECT) {
    zx_error("invalid ZX launch configuration");
  }
  return config;
}

RunProviders zx_run_image_load(ZxRuntime *runtime, int argc, char **argv) {
  const char *configuration = getenv(ZIRAN_RUN_CONFIG_FD);
  if (!configuration) {
    if (argc != 2) {
      zx_error("usage: ziran-run app.zx");
    }
    zx_load_file(runtime, argv[1]);
    return (RunProviders){0};
  }
  char *end;
  long fd = strtol(configuration, &end, 10);
  if (end == configuration || *end || fd <= STDERR_FILENO || fd > INT_MAX ||
      unsetenv(ZIRAN_RUN_CONFIG_FD)) {
    zx_error("invalid ZX launch configuration descriptor");
  }
  ZxRuntime r = {0};
  ZxValue config = config_read(&r, (int)fd);
  ZxValue modules = property(&r, config, "libraries");
  ZxValue image_fd = property(&r, config, "imageFd");
  char *root = text(&r, config, "root");
  if (modules.type != ZX_ARRAY || image_fd.type != ZX_NUMBER ||
      !(image_fd.number > STDERR_FILENO && image_fd.number <= INT_MAX) ||
      strlen(root) >= sizeof zx_app_root) {
    zx_error("invalid ZX launch configuration");
  }
  strcpy(zx_app_root, root);
  char path[64];
  snprintf(path, sizeof path, "/proc/self/fd/%d", (int)image_fd.number);
  zx_load_file(runtime, path);
  close((int)image_fd.number);
  free(root);

  RunProviders providers = {.count = modules.heap->length};
  providers.libraries = calloc(providers.count, sizeof *providers.libraries);
  if (providers.count && !providers.libraries) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < providers.count; i++) {
    ZxValue module = modules.heap->items[i];
    providers.libraries[i] = (RunLibrary){
        .path = text(&r, module, "path"),
        .name = text(&r, module, "name"),
        .entry = text(&r, module, "entry"),
        .string_service = zx_truth(property(&r, module, "stringService")),
        .ui = zx_truth(property(&r, module, "ui")),
    };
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
    if (library->string_service) {
      zx_register_c_service(r, library->name, (ZxCService)entry);
    } else {
      ((void (*)(ZxRuntime *, void *))entry)(r, NULL);
    }
  }
}

void zx_run_providers_dispose(RunProviders providers) {
  for (size_t i = providers.count; i > 0; i--) {
    RunLibrary *library = &providers.libraries[i - 1];
    dlclose(library->library);
    free(library->path);
    free(library->name);
    free(library->entry);
  }
  free(providers.libraries);
}
