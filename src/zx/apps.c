/* Installed shared applications.

   The deployment scripts record one current revision per stable application
   ID under the shared registry root (ZIRAN_APPS_ROOT, otherwise
   $XDG_DATA_HOME/ziran/apps, otherwise ~/.local/share/ziran/apps):

     <root>/<id>/current              symlink to revisions/<sequence>
     <root>/<id>/revisions/<seq>/artifact.zx
     <root>/<id>/revisions/<seq>/install.json

   install.json carries the application id, api, sequence, artifact name and
   sha256 digest. A service call resolves the current revision at call time,
   verifies the recorded digest, loads the artifact into an isolated runtime
   and invokes its exported service. Installations are replaced atomically by
   the deployment scripts; a cached child is dropped as soon as the artifact
   identity changes. There is no fallback provider: an unavailable or failing
   installation reports unavailable. */

#if defined(__linux__) && !defined(__ANDROID__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif

#include "runtime.h"
#include "sha256.h"
#include "json.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#if defined(__linux__) && !defined(__ANDROID__)
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#endif

#define APPS_IMAGE_LIMIT (16u * 1024u * 1024u)
#define APPS_NAME_LIMIT 63
#define APPS_SEQUENCE_MAX 2147483647LL
#define APPS_MESSAGE_LIMIT (1024u * 1024u)

typedef struct AppInstance {
  struct AppInstance *next;
  char *name;
  char *artifact;
  char digest[65];
  long api;
  ZxRuntime *runtime;
} AppInstance;

/* Runtimes nest strictly (parent, then one child per call), so a depth
   counter is enough to keep installed applications from resolving further
   installed applications. */
static unsigned apps_depth;

static void apps_note(const char *name, const char *format, ...) {
  va_list args;
  fputs("ziran: installed app ", stderr);
  fputs(name, stderr);
  fputs(": ", stderr);
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
}

static const char *apps_root(void) {
  static char root[4096];
  const char *override_root = getenv("ZIRAN_APPS_ROOT");
  if (override_root && *override_root) {
    return override_root;
  }
  const char *xdg = getenv("XDG_DATA_HOME");
  if (xdg && *xdg) {
    snprintf(root, sizeof root, "%s/ziran/apps", xdg);
    return root;
  }
  const char *home = getenv("HOME");
  if (home && *home) {
    snprintf(root, sizeof root, "%s/.local/share/ziran/apps", home);
    return root;
  }
  return NULL;
}

static int valid_name(const char *name) {
  size_t length = strlen(name);
  if (!length || length > APPS_NAME_LIMIT || !strcmp(name, "apps")) {
    return 0;
  }
  if (name[0] < 'a' || name[0] > 'z') {
    return 0;
  }
  for (size_t i = 1; i < length; i++) {
    char c = name[i];
    if (c >= 'a' && c <= 'z') {
      continue;
    }
    if (c >= '0' && c <= '9') {
      continue;
    }
    if (c == '-') {
      continue;
    }
    return 0;
  }
  return 1;
}

/* The exported service of an installed application is CamelCase(id)
   followed by "Service"; "dew" exports "DewService". */
static char *service_export_name(const char *name) {
  size_t length = strlen(name);
  char *out = malloc(length + sizeof("Service"));
  if (!out) {
    zx_error("out of memory");
  }
  size_t used = 0;
  int start = 1;
  for (size_t i = 0; i < length; i++) {
    char c = name[i];
    if (c == '-') {
      start = 1;
      continue;
    }
    if (start && c >= 'a' && c <= 'z') {
      c = (char)(c - 'a' + 'A');
    }
    out[used++] = c;
    start = 0;
  }
  memcpy(out + used, "Service", sizeof("Service"));
  return out;
}

static int read_integer(const char *text, long *out) {
  if (!text || *text < '1' || *text > '9' || text[strspn(text, "0123456789")]) {
    return 0;
  }
  char *end = NULL;
  errno = 0;
  long value = strtol(text, &end, 10);
  if (errno || !end || *end || value < 1 || value > APPS_SEQUENCE_MAX) {
    return 0;
  }
  *out = value;
  return 1;
}

/* Resolve <root>/<id>/current to the current revision directory. Returns 1
   with the directory in out, 0 when the application is not installed, and
   -1 when the installation is present but unusable. */
static int current_revision(const char *root, const char *name, char *out, size_t cap,
                            long *sequence_out) {
  char pointer[4200];
  if (snprintf(pointer, sizeof pointer, "%s/%s/current", root, name) >=
      (int)sizeof pointer) {
    return -1;
  }
  char target[1024];
  ssize_t length = readlink(pointer, target, sizeof target - 1);
  if (length < 0) {
    return errno == ENOENT ? 0 : -1;
  }
  if ((size_t)length == sizeof target - 1) {
    return -1;
  }
  target[length] = 0;
  if (strncmp(target, "revisions/", sizeof("revisions/") - 1)) {
    return -1;
  }
  const char *sequence = target + sizeof("revisions/") - 1;
  long value = 0;
  if (!read_integer(sequence, &value)) {
    return -1;
  }
  *sequence_out = value;
  if (snprintf(out, cap, "%s/%s/%s", root, name, target) >= (int)cap) {
    return -1;
  }
  return 1;
}

static char *read_file(FILE *file, size_t limit, size_t *length_out) {
  struct stat info;
  if (fstat(fileno(file), &info) || !S_ISREG(info.st_mode) || info.st_size < 0 ||
      (uintmax_t)info.st_size > limit) {
    return NULL;
  }
  size_t size = (size_t)info.st_size;
  char *data = malloc(size + 1);
  if (!data) {
    return NULL;
  }
  if (fread(data, 1, size, file) != size || fgetc(file) != EOF || ferror(file)) {
    free(data);
    return NULL;
  }
  data[size] = 0;
  *length_out = size;
  return data;
}

static FILE *open_file(const char *path) {
  int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
  if (fd < 0) {
    return NULL;
  }
  FILE *file = fdopen(fd, "rb");
  if (!file) {
    close(fd);
  }
  return file;
}

static char *read_whole_file(const char *path, size_t limit, size_t *length_out) {
  FILE *file = open_file(path);
  if (!file) {
    return NULL;
  }
  char *data = read_file(file, limit, length_out);
  fclose(file);
  return data;
}

static int text_equals(const ZxValue value, const char *text) {
  if (value.type != ZX_STRING) {
    return 0;
  }
  size_t length = strlen(text);
  if (value.heap->length != length) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    if (value.heap->text[i] != (unsigned char)text[i]) {
      return 0;
    }
  }
  return 1;
}

static ZxValue service_export(ZxRuntime *child, const char *export_name) {
  ZxProgram *program = &child->program;
  ZxModule *module = &program->modules[program->root];
  for (uint32_t i = 0; i < module->export_count; i++) {
    ZxValue candidate = program->strings[module->exports[i].name];
    if (text_equals(candidate, export_name)) {
      return *zx_global(child, program->root, module->exports[i].slot);
    }
  }
  return zx_void();
}

static void drop_child(AppInstance *instance) {
  if (!instance->runtime) {
    return;
  }
  zx_dispose(instance->runtime);
  free(instance->runtime);
  instance->runtime = NULL;
}

static ZxValue object_field(ZxRuntime *r, ZxValue object, const char *name) {
  return zx_get(r, object, zx_utf8(r, name));
}

static ZxValue parse_object(ZxRuntime *r, ZxValue input) {
  if (input.type != ZX_STRING) {
    return zx_void();
  }
  ZxValue parsed = zx_json_parse(r, input, 1);
  if (!zx_truth(object_field(r, parsed, "ok"))) {
    return zx_void();
  }
  ZxValue object = object_field(r, parsed, "value");
  return object.type == ZX_OBJECT ? object : zx_void();
}

static long positive_integer(ZxValue value) {
  if (value.type != ZX_NUMBER || value.number < 1 || value.number > APPS_SEQUENCE_MAX ||
      floor(value.number) != value.number) {
    return 0;
  }
  return (long)value.number;
}

#if defined(__linux__) && !defined(__ANDROID__)
extern char **environ;

static int64_t monotonic_ms(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static char *process_reply(pid_t child, int pipe_fd, size_t *size) {
  int64_t deadline = monotonic_ms() + 15000;
  char *reply = malloc(APPS_MESSAGE_LIMIT + 1);
  size_t length = 0;
  int eof = 0, status = 0, exited = 0;
  while (reply && monotonic_ms() < deadline) {
    if (eof) {
      pid_t waited = waitpid(child, &status, WNOHANG);
      if (waited == child) {
        exited = 1;
        break;
      }
      if (waited < 0 && errno != EINTR) {
        break;
      }
      poll(NULL, 0, 5);
      continue;
    }
    int timeout = (int)(deadline - monotonic_ms());
    if (timeout <= 0) {
      break;
    }
    struct pollfd read_end = {.fd = pipe_fd, .events = POLLIN};
    int ready = poll(&read_end, 1, timeout);
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    if (ready <= 0) {
      break;
    }
    ssize_t bytes = read(pipe_fd, reply + length, APPS_MESSAGE_LIMIT + 1 - length);
    if (bytes < 0 && (errno == EINTR || errno == EAGAIN)) {
      continue;
    }
    if (bytes < 0 || length + (size_t)bytes > APPS_MESSAGE_LIMIT) {
      break;
    }
    length += (size_t)bytes;
    eof = bytes == 0;
  }
  close(pipe_fd);
  if (!exited) {
    kill(child, SIGKILL);
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {
    }
  }
  if (!exited || !WIFEXITED(status) || WEXITSTATUS(status) != 0 || !length) {
    free(reply);
    return NULL;
  }
  if (reply[length - 1] == '\n') {
    length--;
  }
  if (memchr(reply, '\n', length) || memchr(reply, '\0', length)) {
    free(reply);
    return NULL;
  }
  *size = length;
  return reply;
}

static ZxValue run_service(ZxRuntime *r, FILE *program, const char *name,
                           const char *request, size_t length) {
  FILE *input = tmpfile();
  if (!input) {
    return zx_void();
  }
  int output[2];
  if (fwrite(request, 1, length, input) != length || fflush(input) ||
      fseek(input, 0, SEEK_SET) || pipe2(output, O_CLOEXEC | O_NONBLOCK)) {
    fclose(input);
    return zx_void();
  }
  size_t count = 0;
  while (environ[count]) {
    count++;
  }
  char **env = calloc(count + 2, sizeof *env);
  if (!env) {
    close(output[0]);
    close(output[1]);
    fclose(input);
    return zx_void();
  }
  memcpy(env, environ, count * sizeof *env);
  env[count] = "ZIRAN_APP_SERVICE_PROCESS=1";
  char *args[] = {(char *)name, NULL};
  int executable = fileno(program), request_fd = fileno(input);
  int output_flags = fcntl(output[1], F_GETFL);
  pid_t child = -1;
  if (output_flags >= 0 && fcntl(output[1], F_SETFL, output_flags & ~O_NONBLOCK) == 0) {
    child = fork();
  }
  if (!child) {
    if (dup2(request_fd, STDIN_FILENO) >= 0 && dup2(output[1], STDOUT_FILENO) >= 0) {
      fexecve(executable, args, env);
    }
    _exit(127);
  }
  free(env);
  fclose(input);
  close(output[1]);
  if (child < 0) {
    close(output[0]);
    return zx_void();
  }
  size_t size = 0;
  char *reply = process_reply(child, output[0], &size);
  ZxValue result = reply ? zx_utf8_bytes(r, reply, size) : zx_void();
  free(reply);
  return result;
}

static ZxValue invoke_service(ZxRuntime *r, const char *name, const char *revision,
                              long api, ZxValue request, ZxValue expected_digest) {
  char path[4600];
  if (snprintf(path, sizeof path, "%s/service", revision) >= (int)sizeof path) {
    return zx_void();
  }
  FILE *program = open_file(path);
  if (!program) {
    apps_note(name, "cannot open the installed service executable");
    return zx_void();
  }
  size_t length = 0;
  char digest[65];
  char *image = read_file(program, APPS_IMAGE_LIMIT, &length);
  if (!image || length < 4 || memcmp(image, "\177ELF", 4)) {
    free(image);
    fclose(program);
    apps_note(name, "installed service is not an ELF executable");
    return zx_void();
  }
  zx_sha256_hex(image, length, digest);
  free(image);
  if (!text_equals(expected_digest, digest)) {
    fclose(program);
    apps_note(name, "service executable does not match the recorded digest");
    return zx_void();
  }
  ZxValue identity = parse_object(r, run_service(r, program, name, "api", 3));
  if (identity.type != ZX_OBJECT ||
      !text_equals(object_field(r, identity, "id"), name) ||
      positive_integer(object_field(r, identity, "api")) != api) {
    fclose(program);
    apps_note(name, "service executable returned a different identity");
    return zx_void();
  }
  char *message = zx_to_utf8_bytes(r, request, &length);
  ZxValue result = zx_void();
  if (length <= APPS_MESSAGE_LIMIT) {
    result = run_service(r, program, name, message, length);
  }
  free(message);
  fclose(program);
  if (result.type == ZX_VOID) {
    apps_note(name, "installed service did not return a valid reply");
  }
  return result;
}
#endif

/* The child does not inherit the consumer's host capabilities. */
static ZxRuntime *load_child(const char *name, const char *image, size_t length,
                             long api) {
  if (length < 8 || memcmp(image, "ZX02", 4)) {
    apps_note(name, "artifact is not a current ZX image");
    return NULL;
  }
  ZxRuntime *child = calloc(1, sizeof *child);
  if (!child) {
    zx_error("out of memory");
  }
  child->interpreted = 1;
  zx_load(child, (const unsigned char *)image, length);
  apps_depth++;
  zx_initialize(child);
  char *export_name = service_export_name(name);
  ZxValue service = service_export(child, export_name);
  free(export_name);
  int usable = 0;
  if (service.type == ZX_FUNCTION) {
    ZxValue ask = zx_utf8(child, "api");
    ZxValue reply = zx_call(child, service, &ask, 1);
    if (reply.type == ZX_STRING && reply.heap->length <= 4096) {
      ZxValue identity = parse_object(child, reply);
      if (identity.type == ZX_OBJECT) {
        usable = text_equals(object_field(child, identity, "id"), name) &&
                 positive_integer(object_field(child, identity, "api")) == api;
      }
    }
  }
  apps_depth--;
  if (!usable) {
    apps_note(name, "identity reply does not match install.json");
    zx_dispose(child);
    free(child);
    return NULL;
  }
  return child;
}

static ZxValue apps_invoke(ZxRuntime *r, const char *application, const char *revision,
                           long sequence, ZxValue request, long api) {
  char metadata_path[4600], artifact[4600];
  if (snprintf(metadata_path, sizeof metadata_path, "%s/install.json", revision) >=
          (int)sizeof metadata_path ||
      snprintf(artifact, sizeof artifact, "%s/artifact.zx", revision) >=
          (int)sizeof artifact) {
    return zx_void();
  }
  size_t length = 0;
  char *data = read_whole_file(metadata_path, 4096, &length);
  if (!data) {
    apps_note(application, "cannot read install.json");
    return zx_void();
  }
  ZxValue metadata = parse_object(r, zx_utf8_bytes(r, data, length));
  free(data);
  if (metadata.type != ZX_OBJECT ||
      !text_equals(object_field(r, metadata, "id"), application) ||
      !text_equals(object_field(r, metadata, "artifact"), "artifact.zx") ||
      positive_integer(object_field(r, metadata, "sequence")) != sequence ||
      positive_integer(object_field(r, metadata, "api")) != api) {
    apps_note(application, "installation metadata does not match the request");
    return zx_void();
  }
  char *image = read_whole_file(artifact, APPS_IMAGE_LIMIT, &length);
  if (!image) {
    apps_note(application, "cannot read artifact.zx");
    return zx_void();
  }
  char digest[65];
  zx_sha256_hex(image, length, digest);
  if (!text_equals(object_field(r, metadata, "sha256"), digest)) {
    apps_note(application, "artifact does not match the recorded digest");
    free(image);
    return zx_void();
  }
  ZxValue service_digest = object_field(r, metadata, "service_sha256");
  if (service_digest.type != ZX_VOID) {
    int portable_image = length >= 8 && !memcmp(image, "ZX02", 4);
    free(image);
    if (!portable_image || service_digest.type != ZX_STRING ||
        service_digest.heap->length != 64) {
      apps_note(application, "invalid application service metadata");
      return zx_void();
    }
#if defined(__linux__) && !defined(__ANDROID__)
    return invoke_service(r, application, revision, api, request, service_digest);
#else
    apps_note(application, "native service executables are unsupported on this host");
    return zx_void();
#endif
  }

  AppInstance **slot = (AppInstance **)&r->apps_host;
  while (*slot && strcmp((*slot)->name, application)) {
    slot = &(*slot)->next;
  }
  AppInstance *instance = *slot;
  if (!instance) {
    instance = calloc(1, sizeof *instance);
    if (!instance || !(instance->name = strdup(application))) {
      zx_error("out of memory");
    }
    *slot = instance;
  }
  if (!instance->runtime || strcmp(instance->artifact, artifact) ||
      strcmp(instance->digest, digest) || instance->api != api) {
    drop_child(instance);
    free(instance->artifact);
    instance->artifact = strdup(artifact);
    if (!instance->artifact) {
      zx_error("out of memory");
    }
    memcpy(instance->digest, digest, sizeof digest);
    instance->api = api;
    instance->runtime = load_child(application, image, length, api);
  }
  free(image);
  if (!instance->runtime) {
    return zx_void();
  }

  ZxRuntime *child = instance->runtime;
  char *export_name = service_export_name(application);
  ZxValue service = service_export(child, export_name);
  free(export_name);
  if (service.type != ZX_FUNCTION) {
    return zx_void();
  }
  ZxValue ask = zx_string(child, request.heap->text, request.heap->length);
  apps_depth++;
  ZxValue reply = zx_call(child, service, &ask, 1);
  apps_depth--;
  if (reply.type != ZX_STRING) {
    return zx_void();
  }
  return zx_string(r, reply.heap->text, reply.heap->length);
}

ZxValue zx_apps_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  if (apps_depth || getenv("ZIRAN_APP_SERVICE_PROCESS") || !text_equals(name, "apps") ||
      request.type != ZX_STRING || request.heap->length > APPS_MESSAGE_LIMIT) {
    return zx_void();
  }
  ZxValue envelope = parse_object(r, request);
  if (envelope.type != ZX_OBJECT) {
    return zx_void();
  }
  ZxValue id = object_field(r, envelope, "id");
  ZxValue inner = object_field(r, envelope, "request");
  long api = positive_integer(object_field(r, envelope, "api"));
  if (id.type != ZX_STRING || id.heap->length > APPS_NAME_LIMIT ||
      inner.type != ZX_STRING || !api) {
    return zx_void();
  }
  char *application = zx_to_utf8(r, id);
  ZxValue result = zx_void();
  const char *root = apps_root();
  if (root && application && strlen(application) == id.heap->length &&
      valid_name(application)) {
    char revision[4096];
    long sequence = 0;
    int found =
        current_revision(root, application, revision, sizeof revision, &sequence);
    if (found < 0) {
      apps_note(application, "current pointer is not a revision");
    } else if (found > 0) {
      result = apps_invoke(r, application, revision, sequence, inner, api);
    }
  }
  free(application);
  return result;
}

void zx_apps_dispose(ZxRuntime *r) {
  AppInstance *instance = (AppInstance *)r->apps_host;
  r->apps_host = NULL;
  while (instance) {
    AppInstance *next = instance->next;
    drop_child(instance);
    free(instance->artifact);
    free(instance->name);
    free(instance);
    instance = next;
  }
}
