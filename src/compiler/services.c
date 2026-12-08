#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "driver.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int driver_has_services(Driver *d) {
  ZxProgram *p = &d->runtime->program;
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      if (p->functions[i].code[j].op == ZX_OP_SERVICE) {
        return 1;
      }
    }
  }
  return 0;
}

static ZxValue get(Driver *d, ZxValue object, const char *name) {
  return zx_get(d->runtime, object, zx_utf8(d->runtime, name));
}

static char *text(Driver *d, ZxValue value) {
  if (value.type != ZX_STRING) {
    zx_error("service descriptor requires a string");
  }
  char *p = zx_to_utf8(d->runtime, value);
  char *result = source_text(&d->arena, p, strlen(p));
  free(p);
  return result;
}

static void words(Driver *d, char *s) {
  for (char *word = strtok(s, " \t\r\n"); word; word = strtok(NULL, " \t\r\n")) {
    driver_argument(d, word);
  }
}

/* Resolve the descriptor directory for one service name. The explicit
   ZIRAN_SERVICE_PATH environment variable lists colon-separated root
   directories that each may hold <service>/service.json; it is searched
   first and honored only when set. When no entry provides the service, the
   core modules directory is used exactly as before, so nothing is searched
   implicitly and no alternative provider is ever substituted for a selected
   one: an invalid descriptor on the path fails the build. */
static char *service_directory(Driver *d, const char *name) {
  const char *override = getenv("ZIRAN_SERVICE_PATH");
  if (override && *override) {
    char *search = strdup(override);
    if (!search) {
      zx_error("out of memory");
    }
    for (char *entry = strtok(search, ":"); entry; entry = strtok(NULL, ":")) {
      if (!*entry) {
        continue;
      }
      char *resolved = realpath(entry, NULL);
      if (!resolved) {
        continue;
      }
      char *directory = driver_path(d, resolved, name);
      char *manifest = driver_path(d, directory, "service.json");
      free(resolved);
      if (!access(manifest, R_OK)) {
        free(search);
        return directory;
      }
    }
    free(search);
  }
  return driver_path(d, driver_path(d, d->root, "modules"), name);
}

void driver_services(Driver *d, const char *target, const char *output,
                     int append_sources) {
  ZxProgram *p = &d->runtime->program;
  ZxValue names = zx_array(d->runtime, NULL, 0);
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      ZxInstruction *op = &p->functions[i].code[j];
      if (op->op != ZX_OP_SERVICE) {
        continue;
      }
      ZxValue name = p->strings[op->args[1]];
      int seen = 0;
      for (size_t k = 0; k < names.heap->length; k++) {
        ZxValue old = names.heap->items[k];
        if (old.heap->length == name.heap->length &&
            !memcmp(old.heap->text, name.heap->text, name.heap->length * 2)) {
          seen = 1;
        }
      }
      if (!seen) {
        zx_method(d->runtime, names, zx_utf8(d->runtime, "push"), &name, 1);
      }
    }
  }
  if (!names.heap->length && strcmp(target, "android")) {
    return;
  }
  driver_directory(output);
  FILE *header = fopen(output, "wb");
  if (!header) {
    zx_error("cannot write %s", output);
  }
  fputs("typedef struct ZxRuntime ZxRuntime;\n", header);
  ZxValue initializers = zx_array(d->runtime, NULL, 0),
          packages = zx_array(d->runtime, NULL, 0);
  FILE *sources = NULL, *java = NULL, *permissions = NULL, *package_file = NULL;
  if (!strcmp(target, "android")) {
    char *directory = source_text(&d->arena, output, strlen(output));
    char *slash = strrchr(directory, '/');
    if (slash) {
      *slash = 0;
    }
    sources = fopen(driver_path(d, directory, "services.sources"), "wb");
    java = fopen(driver_path(d, directory, "services.java"), "wb");
    permissions = fopen(driver_path(d, directory, "services.permissions"), "wb");
    package_file = fopen(driver_path(d, directory, "services.packages"), "wb");
    if (!sources || !java || !permissions || !package_file) {
      zx_error("cannot write Android service files");
    }
    if (names.heap->length) {
      fprintf(sources, "%s/modules/host/services.c\n%s/modules/host/android.c\n",
              d->root, d->root);
    }
  }
  for (size_t i = 0; i < names.heap->length; i++) {
    char *name = text(d, names.heap->items[i]), *directory = service_directory(d, name);
    char *manifest = driver_path(d, directory, "service.json");
    if (access(manifest, R_OK)) {
      /* No provider descriptor: the name resolves through the shared
         installed-application registry at call time, so nothing links. */
      continue;
    }
    size_t length;
    char *bytes = driver_read(d, manifest, &length);
    ZxValue descriptor =
                zx_json_parse(d->runtime, zx_utf8_bytes(d->runtime, bytes, length), 0),
            provider = get(d, descriptor, target),
            prepare = get(d, descriptor, "prepare");
    if (zx_truth(get(d, descriptor, "ui")) && p->view < 0) {
      zx_error("host service %s requires an application view", name);
    }
    if (provider.type != ZX_OBJECT) {
      zx_error("host service %s has no %s provider", name, target);
    }
    char *initializer = text(d, prepare);
    if (!isalpha((unsigned char)initializer[0]) && initializer[0] != '_') {
      zx_error("invalid service initializer");
    }
    for (size_t j = 1; initializer[j]; j++) {
      if (!isalnum((unsigned char)initializer[j]) && initializer[j] != '_') {
        zx_error("invalid service initializer");
      }
    }
    fprintf(header, "void %s(ZxRuntime *,void *);\n", initializer);
    zx_method(d->runtime, initializers, zx_utf8(d->runtime, "push"), &prepare, 1);
    static const char *lists[] = {"sources", "java", "permissions", "packages"};
    for (size_t j = 0; j < 4; j++) {
      ZxValue list = get(d, provider, lists[j]);
      if (list.type == ZX_VOID) {
        continue;
      }
      if (list.type != ZX_ARRAY) {
        zx_error("invalid service list in %s", manifest);
      }
      for (size_t k = 0; k < list.heap->length; k++) {
        char *value = text(d, list.heap->items[k]);
        if (j < 2) {
          char *candidate = driver_path(d, directory, value);
          char *resolved = realpath(candidate, NULL);
          size_t prefix = strlen(directory);
          if (!resolved || strncmp(resolved, directory, prefix) ||
              resolved[prefix] != '/' || access(resolved, R_OK)) {
            zx_error("invalid service source: %s", candidate);
          }
          char *file = source_text(&d->arena, resolved, strlen(resolved));
          free(resolved);
          if (j == 0) {
            if (append_sources) {
              driver_argument(d, file);
            }
            if (sources) {
              fprintf(sources, "%s\n", file);
            }
          } else if (java) {
            fprintf(java, "%s\n", file);
          }
        } else if (j == 2 && permissions) {
          fprintf(permissions, "%s\n", value);
        } else if (j == 3) {
          zx_method(d->runtime, packages, zx_utf8(d->runtime, "push"),
                    &list.heap->items[k], 1);
        }
      }
    }
  }
  fputs("static inline void zx_prepare_services(ZxRuntime *r,void "
        "*platform){(void)r;(void)platform;\n",
        header);
  for (size_t i = 0; i < initializers.heap->length; i++) {
    fprintf(header, "%s(r,platform);\n", text(d, initializers.heap->items[i]));
  }
  fputs("}\n#define ZIRAN_PREPARE_SERVICES zx_prepare_services\n", header);
  if (fclose(header)) {
    zx_error("cannot write service header");
  }
  if (sources) {
    for (size_t i = 0; i < packages.heap->length; i++) {
      fprintf(package_file, "%s\n", text(d, packages.heap->items[i]));
    }
    if (fclose(sources) || fclose(java) || fclose(permissions) ||
        fclose(package_file)) {
      zx_error("cannot finish Android service files");
    }
  }
  if (append_sources) {
    driver_argument(d, "-I");
    driver_argument(d, driver_path(d, d->root, "modules/host"));
    driver_argument(d, driver_path(d, d->root, "modules/host/services.c"));
    driver_argument(d, "-include");
    driver_argument(d, output);
    if (packages.heap->length) {
      Driver pkg = {.root = d->root, .runtime = d->runtime};
      driver_argument(&pkg, "pkg-config");
      driver_argument(&pkg, "--cflags");
      driver_argument(&pkg, "--libs");
      for (size_t i = 0; i < packages.heap->length; i++) {
        driver_argument(&pkg, text(d, packages.heap->items[i]));
      }
      char *flags = driver_capture(&pkg);
      char *copy = source_text(&d->arena, flags, strlen(flags));
      source_free(&pkg.arena);
      free(pkg.args);
      words(d, copy);
    }
  }
}
