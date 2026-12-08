#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "driver.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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
  size_t length;
  char *p = zx_to_utf8_bytes(d->runtime, value, &length);
  if (memchr(p, 0, length)) {
    zx_error("unexpected null byte in a service descriptor string");
  }
  char *result = source_text(&d->arena, p, length);
  free(p);
  return result;
}

static void words(Driver *d, char *s) {
  for (char *word = strtok(s, " \t\r\n"); word; word = strtok(NULL, " \t\r\n")) {
    driver_argument(d, word);
  }
}

static int service_name(const char *name) {
  if (name[0] < 'a' || name[0] > 'z' || strlen(name) > 63) {
    return 0;
  }
  for (size_t i = 1; name[i]; i++) {
    char c = name[i];
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-') {
      return 0;
    }
  }
  return 1;
}

static int c_identifier(const char *name) {
  if (!isalpha((unsigned char)name[0]) && name[0] != '_') {
    return 0;
  }
  for (size_t i = 1; name[i]; i++) {
    if (!isalnum((unsigned char)name[i]) && name[i] != '_') {
      return 0;
    }
  }
  return 1;
}

static char *service_source(Driver *d, const char *directory, const char *value) {
  char *candidate = driver_path(d, directory, value);
  char *resolved = realpath(candidate, NULL);
  size_t prefix = strlen(directory);
  struct stat status;
  if (!resolved || strncmp(resolved, directory, prefix) || resolved[prefix] != '/' ||
      stat(resolved, &status) || !S_ISREG(status.st_mode) || access(resolved, R_OK)) {
    zx_error("invalid service source: %s", candidate);
  }
  char *file = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  return file;
}

static void c_service_sources(Driver *d, ZxValue c, const char *directory,
                              FILE *sources, int append_sources) {
  ZxValue list = get(d, c, "sources");
  if (list.type != ZX_ARRAY || !list.heap->length) {
    zx_error("C service requires a nonempty sources list: %s", directory);
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    const char *source = text(d, list.heap->items[i]);
    size_t length = strlen(source);
    if (length <= 2 || strcmp(source + length - 2, ".c")) {
      zx_error("C service source must end in .c: %s", source);
    }
    char *file = service_source(d, directory, source);
    if (append_sources) {
      driver_argument(d, file);
    }
    if (sources) {
      fprintf(sources, "%s\n", file);
    }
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
  int has_c_service = 0;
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
    char *name = text(d, names.heap->items[i]);
    if (!service_name(name)) {
      zx_error("invalid host service name");
    }
    char *directory = service_directory(d, name);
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
            c = get(d, descriptor, "c"), provider = get(d, descriptor, target),
            prepare = get(d, descriptor, "prepare");
    if (c.type != ZX_VOID) {
      ZxValue abi = get(d, c, "abi");
      if (c.type != ZX_OBJECT || c.heap->length != 3 || abi.type != ZX_NUMBER ||
          abi.number != 1 || prepare.type != ZX_VOID ||
          get(d, descriptor, "native").type != ZX_VOID ||
          get(d, descriptor, "android").type != ZX_VOID ||
          get(d, descriptor, "web").type != ZX_VOID ||
          get(d, descriptor, "ui").type != ZX_VOID) {
        zx_error("invalid C service descriptor: %s", manifest);
      }
      char *entry = text(d, get(d, c, "entry"));
      if (!c_identifier(entry)) {
        zx_error("invalid C service entry: %s", manifest);
      }
      c_service_sources(d, c, directory, sources, append_sources);
      if (!has_c_service) {
        char *bridge = driver_path(d, d->root, "modules/host/c_service.c");
        if (sources) {
          fprintf(sources, "%s\n", bridge);
        }
        if (append_sources) {
          driver_argument(d, bridge);
        }
        /* The prelude is force-included before each source can set its feature
           macros. Do not include system headers here. */
        fputs("typedef __INT32_TYPE__ ZxCReplyLength;\n"
              "typedef __UINT32_TYPE__ ZxCBufferLength;\n"
              "typedef ZxCReplyLength (*ZxCEntry)(const char *, ZxCBufferLength, "
              "char *, ZxCBufferLength);\n"
              "void zx_register_c_service(ZxRuntime *, const char *, ZxCEntry);\n",
              header);
        has_c_service = 1;
      }
      fprintf(header,
              "extern ZxCReplyLength %s(const char *, ZxCBufferLength, char *, "
              "ZxCBufferLength);\n"
              "static inline void zx_c_prepare_%zu(ZxRuntime *r, void *p) "
              "{(void)p; zx_register_c_service(r,\"%s\",%s);}\n",
              entry, i, name, entry);
      char initializer[64];
      snprintf(initializer, sizeof initializer, "zx_c_prepare_%zu", i);
      ZxValue function = zx_utf8(d->runtime, initializer);
      zx_method(d->runtime, initializers, zx_utf8(d->runtime, "push"), &function, 1);
      continue;
    }
    if (zx_truth(get(d, descriptor, "ui")) && p->view < 0) {
      zx_error("host service %s requires an application view", name);
    }
    if (provider.type != ZX_OBJECT) {
      zx_error("host service %s has no %s provider", name, target);
    }
    char *initializer = text(d, prepare);
    if (!c_identifier(initializer)) {
      zx_error("invalid service initializer");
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
          char *file = service_source(d, directory, value);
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
