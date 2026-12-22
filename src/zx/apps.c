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

#include "image.h"
#include "host_bindings.h"
#include "runtime.h"
#include "sha256.h"
#include "../../modules/json/host.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <sys/mman.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef _WIN32
#include "../platform/windows/host.h"
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#endif

#define APPS_IMAGE_LIMIT (16u * 1024u * 1024u)
#define APPS_NAME_LIMIT 63
#define APPS_CONTRACT_LIMIT 127
#define APPS_DISCOVERY_LIMIT 128
#define APPS_SEQUENCE_MAX 2147483647LL
#define APPS_MESSAGE_LIMIT (1024u * 1024u)
#define APPS_UI_LIMIT (128u * 1024u * 1024u)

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
#ifdef _WIN32
  WCHAR directory[4096];
  DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", directory,
                                       sizeof directory / sizeof *directory);
  if (size && size < sizeof directory / sizeof *directory) {
    char *path = zx_windows_utf8(directory);
    if (path) {
      int length = snprintf(root, sizeof root, "%s/ziran/apps", path);
      free(path);
      if (length >= 0 && length < (int)sizeof root) {
        return root;
      }
    }
  }
#else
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
#endif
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
static char *service_export_name(const char *name, const char *suffix) {
  size_t length = strlen(name);
  size_t tail = strlen(suffix) + 1;
  char *out = malloc(length + tail);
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
  memcpy(out + used, suffix, tail);
  return out;
}

static int read_integer(const char *text, long *out) {
  if (!text || *text < '1' || *text > '9' || text[strspn(text, "0123456789")]) {
    return 0;
  }
  char *end = NULL;
  errno = 0;
  long long value = strtoll(text, &end, 10);
  if (errno || !end || *end || value < 1 || value > APPS_SEQUENCE_MAX) {
    return 0;
  }
  *out = (long)value;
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
#ifdef _WIN32
  int found = zx_windows_relative_link(pointer, target, sizeof target);
  if (found != 1) {
    return found;
  }
#else
  ssize_t length = readlink(pointer, target, sizeof target - 1);
  if (length < 0) {
    return errno == ENOENT ? 0 : -1;
  }
  if ((size_t)length == sizeof target - 1) {
    return -1;
  }
  target[length] = 0;
#endif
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
#ifdef _WIN32
  return zx_windows_open_regular(path);
#else
  int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
  if (fd < 0) {
    return NULL;
  }
  FILE *file = fdopen(fd, "rb");
  if (!file) {
    close(fd);
  }
  return file;
#endif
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

/* Maps an artifact file read-only; the child runtime releases the mapping at
   disposal, so callers hand it over instead of freeing it. */
#ifdef _WIN32
static unsigned char *map_image(const char *path, size_t limit, size_t *length_out) {
  size_t size;
  const void *bytes = zx_windows_map_file(path, &size);
  if (!bytes || size > limit) {
    if (bytes) {
      UnmapViewOfFile(bytes);
    }
    return NULL;
  }
  *length_out = size;
  return (unsigned char *)bytes;
}

static void unmap_image(unsigned char *image, size_t length) {
  UnmapViewOfFile(image);
  (void)length;
}
#else
static unsigned char *map_image(const char *path, size_t limit, size_t *length_out) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    return NULL;
  }
  struct stat status;
  if (fstat(fd, &status) || !S_ISREG(status.st_mode) || status.st_size <= 0 ||
      status.st_size > (off_t)limit) {
    close(fd);
    return NULL;
  }
  void *bytes = mmap(NULL, (size_t)status.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (bytes == MAP_FAILED) {
    return NULL;
  }
  *length_out = (size_t)status.st_size;
  return bytes;
}

static void unmap_image(unsigned char *image, size_t length) { munmap(image, length); }
#endif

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

ZxValue zx_app_export_service(ZxRuntime *runtime, const char *id, ZxValue request) {
  if (!valid_name(id) || request.type != ZX_STRING ||
      request.heap->length > APPS_MESSAGE_LIMIT) {
    return zx_void();
  }
  char *export_name = service_export_name(id, "Service");
  ZxValue service = service_export(runtime, export_name);
  free(export_name);
  if (service.type != ZX_FUNCTION) {
    return zx_void();
  }
  ZxValue answer = zx_call(runtime, service, &request, 1);
  return answer.type == ZX_STRING && answer.heap->length <= APPS_MESSAGE_LIMIT
             ? answer
             : zx_void();
}

int zx_app_service_frame(ZxRuntime *runtime, const char *id) {
  if (!valid_name(id)) {
    return 0;
  }
  char *export_name = service_export_name(id, "ServiceFrame");
  ZxValue service = service_export(runtime, export_name);
  free(export_name);
  if (service.type != ZX_FUNCTION) {
    return 0;
  }
  ZxValue answer = zx_call(runtime, service, NULL, 0);
  return answer.type == ZX_BOOLEAN && zx_truth(answer);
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
  ZiranJsonHostResult parsed = ziran_json_host_read(r, input);
  if (parsed.error) {
    return zx_void();
  }
  ZxValue object = parsed.value;
  return object.type == ZX_OBJECT ? object : zx_void();
}

static long positive_integer(ZxValue value) {
  if (value.type != ZX_NUMBER || value.number < 1 || value.number > APPS_SEQUENCE_MAX ||
      floor(value.number) != value.number) {
    return 0;
  }
  return (long)value.number;
}

static int valid_contract(ZxValue value) {
  if (value.type != ZX_STRING || !value.heap->length ||
      value.heap->length > APPS_CONTRACT_LIMIT || value.heap->text[0] < 'a' ||
      value.heap->text[0] > 'z') {
    return 0;
  }
  for (size_t i = 1; i < value.heap->length; i++) {
    uint32_t c = value.heap->text[i];
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-' && c != '.') {
      return 0;
    }
  }
  return 1;
}

static int advertises_contract(ZxRuntime *r, ZxValue metadata, ZxValue contract,
                               long version) {
  ZxValue capabilities = object_field(r, metadata, "capabilities");
  return capabilities.type == ZX_OBJECT &&
         positive_integer(zx_get(r, capabilities, contract)) == version;
}

static ZxValue read_metadata(ZxRuntime *r, const char *application,
                             const char *revision, long sequence) {
  char path[4600];
  if (snprintf(path, sizeof path, "%s/install.json", revision) >= (int)sizeof path) {
    return zx_void();
  }
  size_t length = 0;
  char *data = read_whole_file(path, 4096, &length);
  if (!data) {
    return zx_void();
  }
  ZxValue metadata = parse_object(r, zx_utf8_bytes(r, data, length));
  free(data);
  if (metadata.type != ZX_OBJECT ||
      !text_equals(object_field(r, metadata, "id"), application) ||
      !text_equals(object_field(r, metadata, "artifact"), "artifact.zx") ||
      positive_integer(object_field(r, metadata, "sequence")) != sequence) {
    return zx_void();
  }
  return metadata;
}

#if defined(__linux__) && !defined(__ANDROID__)
extern char **environ;

static int64_t monotonic_ms(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

typedef struct LiveApp {
  int listener;
  char id[APPS_NAME_LIMIT + 1];
  char revision[4096];
  long sequence;
  long api;
} LiveApp;

/* Abstract addresses leave no stale socket behind when a UI exits. The kernel
   permits only one listener for the current registry revision. */
static socklen_t live_address(const char *revision, struct sockaddr_un *address) {
  char *path = realpath(revision, NULL);
  if (!path) {
    return 0;
  }
  char key[65];
  zx_sha256_hex(path, strlen(path), key);
  free(path);
  memset(address, 0, sizeof *address);
  address->sun_family = AF_UNIX;
  int width = snprintf(address->sun_path + 1, sizeof address->sun_path - 1,
                       "ziran-app-%lu-%s", (unsigned long)geteuid(), key);
  return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + (size_t)width);
}

static int local_peer(int fd, const char *revision) {
  struct ucred peer;
  socklen_t count = sizeof peer;
  if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &count) || count != sizeof peer ||
      peer.uid != geteuid() || peer.pid <= 0) {
    return 0;
  }
  if (!revision) {
    return 1;
  }
  char path[4600], executable[64];
  if (snprintf(path, sizeof path, "%s/ui", revision) >= (int)sizeof path ||
      snprintf(executable, sizeof executable, "/proc/%ld/exe", (long)peer.pid) >=
          (int)sizeof executable) {
    return 0;
  }
  struct stat installed, running;
  return !lstat(path, &installed) && S_ISREG(installed.st_mode) &&
         !stat(executable, &running) && installed.st_dev == running.st_dev &&
         installed.st_ino == running.st_ino;
}

static int socket_transfer(int fd, void *data, size_t size, int writing,
                           int64_t deadline) {
  unsigned char *bytes = data;
  while (size && monotonic_ms() < deadline) {
    ssize_t moved =
        writing ? send(fd, bytes, size, MSG_NOSIGNAL) : recv(fd, bytes, size, 0);
    if (moved > 0) {
      bytes += moved;
      size -= (size_t)moved;
      continue;
    }
    if (!moved || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      return 0;
    }
    int timeout = (int)(deadline - monotonic_ms());
    struct pollfd endpoint = {.fd = fd, .events = writing ? POLLOUT : POLLIN};
    if (timeout <= 0 || poll(&endpoint, 1, timeout) <= 0) {
      return 0;
    }
  }
  return size == 0;
}

static int send_message(int fd, char *text, size_t length, int64_t deadline) {
  unsigned char header[] = {(unsigned char)(length >> 24),
                            (unsigned char)(length >> 16), (unsigned char)(length >> 8),
                            (unsigned char)length};
  return socket_transfer(fd, header, sizeof header, 1, deadline) &&
         socket_transfer(fd, text, length, 1, deadline);
}

static char *receive_message(int fd, size_t *length, int64_t deadline) {
  unsigned char header[4];
  if (!socket_transfer(fd, header, sizeof header, 0, deadline)) {
    return NULL;
  }
  *length = (size_t)header[0] << 24 | (size_t)header[1] << 16 | (size_t)header[2] << 8 |
            header[3];
  if (*length > APPS_MESSAGE_LIMIT) {
    return NULL;
  }
  char *message = malloc(*length + 1);
  if (!message || !socket_transfer(fd, message, *length, 0, deadline)) {
    free(message);
    return NULL;
  }
  message[*length] = 0;
  return message;
}

static int identity_matches(ZxRuntime *r, ZxValue reply, const char *id, long api) {
  if (reply.type != ZX_STRING || reply.heap->length > 4096) {
    return 0;
  }
  ZxValue identity = parse_object(r, reply);
  return identity.type == ZX_OBJECT &&
         text_equals(object_field(r, identity, "id"), id) &&
         positive_integer(object_field(r, identity, "api")) == api;
}

static ZxValue call_live(ZxRuntime *r, const char *revision, ZxValue request,
                         int foreground, int *absent) {
  struct sockaddr_un address;
  socklen_t width = live_address(revision, &address);
  int fd = width ? socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0) : -1;
  if (fd < 0) {
    return zx_void();
  }
  ZxValue answer = zx_void();
  if (connect(fd, (struct sockaddr *)&address, width)) {
    if (absent) {
      *absent = errno == ECONNREFUSED;
    }
  } else if (local_peer(fd, revision)) {
    int64_t deadline = monotonic_ms() + 750;
    size_t length = 0;
    char action = foreground ? 1 : 0;
    char *message = zx_to_utf8_bytes(r, request, &length);
    if (length <= APPS_MESSAGE_LIMIT && socket_transfer(fd, &action, 1, 1, deadline) &&
        send_message(fd, message, length, deadline)) {
      char *reply = receive_message(fd, &length, deadline);
      if (reply) {
        answer = zx_utf8_bytes(r, reply, length);
        free(reply);
      }
    }
    free(message);
  }
  close(fd);
  return answer;
}

static int executable_matches(FILE *program, size_t limit, ZxValue expected) {
  size_t length = 0;
  char *image = read_file(program, limit, &length);
  if (!image || length < 4 || memcmp(image, "\177ELF", 4)) {
    free(image);
    return 0;
  }
  char digest[65];
  zx_sha256_hex(image, length, digest);
  free(image);
  return text_equals(expected, digest);
}

static int verified_running_ui(const char *revision, ZxValue expected) {
  char path[4600];
  struct stat installed, running;
  if (snprintf(path, sizeof path, "%s/ui", revision) >= (int)sizeof path ||
      lstat(path, &installed) || !S_ISREG(installed.st_mode)) {
    return 0;
  }
  FILE *program = fopen("/proc/self/exe", "rb");
  if (!program) {
    return 0;
  }
  int valid = !fstat(fileno(program), &running) && installed.st_dev == running.st_dev &&
              installed.st_ino == running.st_ino &&
              executable_matches(program, APPS_UI_LIMIT, expected);
  fclose(program);
  return valid;
}

static int owner_is_current(const LiveApp *owner) {
  char current[4096];
  long sequence = 0;
  const char *root = apps_root();
  return root &&
         current_revision(root, owner->id, current, sizeof current, &sequence) == 1 &&
         sequence == owner->sequence && !strcmp(current, owner->revision);
}

static int supports_ui_service(ZxRuntime *r, ZxValue metadata) {
  ZxValue capability = object_field(r, metadata, "ui_service");
  return capability.type == ZX_BOOLEAN && zx_truth(capability);
}

int zx_apps_prepare_ui(ZxRuntime *r, const char *id, const char *expected_revision) {
  const char *root = apps_root();
  int headless = expected_revision != NULL;
  if (!headless) {
    id = getenv("ZIRAN_INSTALLED_APP");
  }
  if (!id) {
    return !headless;
  }
  LiveApp live;
  if (!valid_name(id) || !root ||
      current_revision(root, id, live.revision, sizeof live.revision, &live.sequence) !=
          1 ||
      (headless && strcmp(live.revision, expected_revision))) {
    return 0;
  }
  strcpy(live.id, id);
  ZxValue metadata = read_metadata(r, id, live.revision, live.sequence);
  live.api = positive_integer(object_field(r, metadata, "api"));
  if (!live.api || (headless && !supports_ui_service(r, metadata)) ||
      !verified_running_ui(live.revision, object_field(r, metadata, "ui_sha256"))) {
    return 0;
  }
  ZxValue ui_service = object_field(r, metadata, "ui_service");
  if (ui_service.type == ZX_BOOLEAN && !zx_truth(ui_service)) {
    /* A UI-only installation has no service identity or request listener. */
    return 1;
  }
  struct sockaddr_un address;
  socklen_t width = live_address(live.revision, &address);
  live.listener =
      width ? socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0) : -1;
  if (live.listener < 0) {
    return 0;
  }
  /* A closed-window call reserves the same address as the UI. Competing
     starts can wait for a short-lived owner without sending any request. */
  int64_t deadline = monotonic_ms() + 1500;
  while (bind(live.listener, (struct sockaddr *)&address, width)) {
    if (errno != EADDRINUSE || monotonic_ms() >= deadline || !owner_is_current(&live)) {
      close(live.listener);
      return 0;
    }
    poll(NULL, 0, 10);
  }
  if (!owner_is_current(&live) || (!headless && listen(live.listener, 8))) {
    close(live.listener);
    return 0;
  }
  LiveApp *owner = malloc(sizeof *owner);
  if (!owner) {
    close(live.listener);
    return 0;
  }
  *owner = live;
  r->live_app = owner;
  return 1;
}

static ZxValue active_identity(ZxRuntime *r, const LiveApp *owner) {
  if (!owner_is_current(owner)) {
    return zx_void();
  }
  apps_depth++;
  ZxValue reply = zx_app_export_service(r, owner->id, zx_utf8(r, "api"));
  apps_depth--;
  return owner_is_current(owner) && identity_matches(r, reply, owner->id, owner->api)
             ? reply
             : zx_void();
}

int zx_apps_listen(ZxRuntime *r) {
  if (!r->live_app && !zx_apps_prepare_ui(r, NULL, NULL)) {
    return 0;
  }
  return !r->live_app || active_identity(r, r->live_app).type == ZX_STRING;
}

int zx_apps_run_request(ZxRuntime *r) {
  LiveApp *owner = r->live_app;
  size_t length = 0;
  char *message = read_file(stdin, APPS_MESSAGE_LIMIT, &length);
  ZxValue identity = message && owner ? active_identity(r, owner) : zx_void();
  if (identity.type != ZX_STRING) {
    free(message);
    return 1;
  }
  int probe = length == 3 && !memcmp(message, "api", 3);
  apps_depth++;
  ZxValue answer =
      probe ? identity
            : zx_app_export_service(r, owner->id, zx_utf8_bytes(r, message, length));
  free(message);
  char *text = answer.type == ZX_STRING ? zx_to_utf8_bytes(r, answer, &length) : NULL;
  if (r->flush_services) {
    r->flush_services(r);
  }
#ifndef ZX_NO_ASYNC
  zx_async_pump(r);
#endif
  if (!probe) {
    zx_app_service_frame(r, owner->id);
  }
  apps_depth--;
  int ok = text && length <= APPS_MESSAGE_LIMIT &&
           fwrite(text, 1, length, stdout) == length && !fflush(stdout);
  free(text);
  return ok ? 0 : 1;
}

int zx_apps_listener(ZxRuntime *r) {
  LiveApp *owner = r->live_app;
  return owner ? owner->listener : -1;
}

int zx_apps_dispatch(ZxRuntime *r) {
  LiveApp *owner = r->live_app;
  if (!owner) {
    return 0;
  }
  int fd = accept4(owner->listener, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
  if (fd < 0) {
    return 0;
  }
  int change = 0;
  if (local_peer(fd, NULL) && owner_is_current(owner)) {
    int64_t deadline = monotonic_ms() + 80;
    size_t length = 0;
    char action = 0;
    char *message =
        socket_transfer(fd, &action, 1, 0, deadline) && (action == 0 || action == 1)
            ? receive_message(fd, &length, deadline)
            : NULL;
    if (message && owner_is_current(owner)) {
      apps_depth++;
      int mutation = length != 3 || memcmp(message, "api", 3) != 0;
      ZxValue answer =
          zx_app_export_service(r, owner->id, zx_utf8_bytes(r, message, length));
      if (answer.type == ZX_STRING) {
        char *text = zx_to_utf8_bytes(r, answer, &length);
        if (length <= APPS_MESSAGE_LIMIT) {
          send_message(fd, text, length, monotonic_ms() + 100);
          change = mutation;
        }
        free(text);
        if (action == 1 && change &&
            text_equals(object_field(r, parse_object(r, answer), "status"), "ok")) {
          change = 2;
        }
      }
      apps_depth--;
    }
    free(message);
  }
  close(fd);
  return change;
}

static char *process_reply(pid_t child, int pipe_fd, size_t *size, int raw) {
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
  if (!reply || !exited || !WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
      (!length && !raw)) {
    free(reply);
    return NULL;
  }
  if (!raw) {
    if (reply[length - 1] == '\n') {
      length--;
    }
    if (memchr(reply, '\n', length) || memchr(reply, '\0', length)) {
      free(reply);
      return NULL;
    }
  }
  *size = length;
  return reply;
}

static ZxValue run_service(ZxRuntime *r, FILE *program, const char *name,
                           const char *request, size_t length, const char *revision) {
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
  char *args[] = {(char *)name, revision ? "--installed-app-request" : NULL,
                  (char *)revision, NULL};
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
  char *reply = process_reply(child, output[0], &size, revision != NULL);
  ZxValue result = reply ? zx_utf8_bytes(r, reply, size) : zx_void();
  free(reply);
  return result;
}

static ZxValue invoke_closed_ui(ZxRuntime *r, const char *name, const char *revision,
                                ZxValue request, ZxValue expected_digest) {
  char path[4600];
  if (snprintf(path, sizeof path, "%s/ui", revision) >= (int)sizeof path) {
    return zx_void();
  }
  FILE *program = open_file(path);
  if (!program) {
    return zx_void();
  }
  ZxValue result = zx_void();
  if (executable_matches(program, APPS_UI_LIMIT, expected_digest)) {
    size_t length = 0;
    char *message = zx_to_utf8_bytes(r, request, &length);
    if (length <= APPS_MESSAGE_LIMIT) {
      result = run_service(r, program, name, message, length, revision);
    }
    free(message);
  }
  fclose(program);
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
  if (!executable_matches(program, APPS_IMAGE_LIMIT, expected_digest)) {
    fclose(program);
    apps_note(name, "service executable does not match the recorded digest");
    return zx_void();
  }
  ZxValue identity = parse_object(r, run_service(r, program, name, "api", 3, NULL));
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
    result = run_service(r, program, name, message, length, NULL);
  }
  free(message);
  fclose(program);
  if (result.type == ZX_VOID) {
    apps_note(name, "installed service did not return a valid reply");
  }
  return result;
}
#else
int zx_apps_prepare_ui(ZxRuntime *r, const char *id, const char *expected_revision) {
  (void)r;
  (void)id;
  return expected_revision == NULL;
}

int zx_apps_run_request(ZxRuntime *r) {
  (void)r;
  return 1;
}

int zx_apps_listen(ZxRuntime *r) {
  (void)r;
  return 1;
}

int zx_apps_listener(ZxRuntime *r) {
  (void)r;
  return -1;
}

int zx_apps_dispatch(ZxRuntime *r) {
  (void)r;
  return 0;
}
#endif

/* The child does not inherit the consumer's host capabilities. */
static ZxRuntime *load_child(const char *name, const char *path,
                             const unsigned char *image, size_t length, long api) {
  ZxRuntime *child = calloc(1, sizeof *child);
  if (!child) {
    zx_error("out of memory");
  }
  child->interpreted = 1;
  char problem[256];
  /* The artifact digest matched install.json, whose value the install path
     recorded for exactly these checked bytes: decode without re-checking. */
  if (!zx_protected_load_trusted(child, image, length, problem, sizeof problem)) {
    apps_note(name, "cannot load %s: %s", path, problem);
    zx_dispose(child);
    free(child);
    return NULL;
  }
  apps_depth++;
  zx_initialize(child);
  char *export_name = service_export_name(name, "Service");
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
                           ZxValue metadata, ZxValue request, long api,
                           int foreground) {
  if (metadata.type != ZX_OBJECT ||
      positive_integer(object_field(r, metadata, "api")) != api) {
    apps_note(application, "installation metadata does not match the request");
    return zx_void();
  }
  char artifact[4600];
  if (snprintf(artifact, sizeof artifact, "%s/artifact.zx", revision) >=
      (int)sizeof artifact) {
    return zx_void();
  }
  size_t length = 0;
  unsigned char *image = map_image(artifact, APPS_IMAGE_LIMIT, &length);
  if (!image) {
    apps_note(application, "cannot read artifact.zx");
    return zx_void();
  }
  char digest[65];
  zx_sha256_hex((const char *)image, length, digest);
  if (!text_equals(object_field(r, metadata, "sha256"), digest)) {
    apps_note(application, "artifact does not match the recorded digest");
    unmap_image(image, length);
    return zx_void();
  }
  if (!zx_image_is_current(image, length)) {
    /* Its digest matched, so the file is as it was installed. */
    apps_note(application,
              "built with another Ziran; update the app (not a current ZX image)");
    unmap_image(image, length);
    return zx_void();
  }
  ZxValue ui_digest = object_field(r, metadata, "ui_sha256");
  ZxValue service_digest = object_field(r, metadata, "service_sha256");
  if (ui_digest.type != ZX_VOID) {
    int valid = ui_digest.type == ZX_STRING && ui_digest.heap->length == 64 &&
                service_digest.type == ZX_VOID;
    unmap_image(image, length);
#if defined(__linux__) && !defined(__ANDROID__)
    if (valid) {
      int absent = 0;
      ZxValue probe = call_live(r, revision, zx_utf8(r, "api"), 0, &absent);
      if (identity_matches(r, probe, application, api)) {
        return text_equals(request, "api")
                   ? probe
                   : call_live(r, revision, request, foreground, NULL);
      }
      if (absent && !foreground && supports_ui_service(r, metadata)) {
        return invoke_closed_ui(r, application, revision, request, ui_digest);
      }
    }
#else
    (void)valid;
    (void)foreground;
#endif
    return zx_void();
  }
  if (service_digest.type != ZX_VOID) {
    unmap_image(image, length);
    if (service_digest.type != ZX_STRING || service_digest.heap->length != 64) {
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
    instance->runtime = load_child(application, artifact, image, length, api);
  }
  /* The child runtime owns the mapping and releases it at disposal; nothing
     frees it here. */
  if (!instance->runtime) {
    return zx_void();
  }

  ZxRuntime *child = instance->runtime;
  char *export_name = service_export_name(application, "Service");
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

typedef struct AppMatch {
  char name[APPS_NAME_LIMIT + 1];
  long api;
} AppMatch;

static int compare_matches(const void *left, const void *right) {
  return strcmp(((const AppMatch *)left)->name, ((const AppMatch *)right)->name);
}

static ZxValue discover_apps(ZxRuntime *r, ZxValue contract, long version) {
  const char *root = apps_root();
  if (!root || !valid_contract(contract) || !version) {
    return zx_void();
  }
  AppMatch found[APPS_DISCOVERY_LIMIT];
  size_t count = 0;
  DIR *directory = opendir(root);
  if (!directory && errno != ENOENT) {
    return zx_void();
  }
  ZxValue probe = zx_utf8(r, "api");
  while (directory) {
    errno = 0;
    struct dirent *item = readdir(directory);
    if (!item) {
      int error = errno;
      closedir(directory);
      if (error) {
        return zx_void();
      }
      break;
    }
    char revision[4096];
    long sequence = 0;
    if (!valid_name(item->d_name) ||
        current_revision(root, item->d_name, revision, sizeof revision, &sequence) !=
            1) {
      continue;
    }
    ZxValue metadata = read_metadata(r, item->d_name, revision, sequence);
    if (metadata.type != ZX_OBJECT ||
        !advertises_contract(r, metadata, contract, version)) {
      continue;
    }
    long api = positive_integer(object_field(r, metadata, "api"));
    if (!api) {
      continue;
    }
    ZxValue reply = apps_invoke(r, item->d_name, revision, metadata, probe, api, 0);
    if (reply.type != ZX_STRING || reply.heap->length > 4096) {
      continue;
    }
    ZxValue identity = parse_object(r, reply);
    if (identity.type != ZX_OBJECT ||
        !text_equals(object_field(r, identity, "id"), item->d_name) ||
        positive_integer(object_field(r, identity, "api")) != api) {
      continue;
    }
    if (count == APPS_DISCOVERY_LIMIT) {
      closedir(directory);
      return zx_void();
    }
    strcpy(found[count].name, item->d_name);
    found[count++].api = api;
  }
  qsort(found, count, sizeof *found, compare_matches);
  ZxValue values[APPS_DISCOVERY_LIMIT];
  ZxValue keys[] = {zx_utf8(r, "id"), zx_utf8(r, "api")};
  for (size_t i = 0; i < count; i++) {
    ZxValue fields[] = {zx_utf8(r, found[i].name), zx_number(found[i].api)};
    values[i] = zx_object(r, keys, fields, 2);
  }
  ZiranJsonHostResult encoded = ziran_json_host_write(r, zx_array(r, values, count));
  if (encoded.error) {
    zx_error("cannot encode installed application protocol: %s", encoded.error);
  }
  return encoded.value;
}

ZxValue zx_apps_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  if (apps_depth || getenv("ZIRAN_APP_SERVICE_PROCESS") || name.type != ZX_STRING ||
      !zx_apps_binding(name.heap) || request.type != ZX_STRING ||
      request.heap->length > APPS_MESSAGE_LIMIT) {
    return zx_void();
  }
  ZxValue envelope = parse_object(r, request);
  if (envelope.type != ZX_OBJECT) {
    return zx_void();
  }
  ZxValue discover = object_field(r, envelope, "discover");
  ZxValue contract = object_field(r, envelope, "contract");
  long version = positive_integer(object_field(r, envelope, "version"));
  if (discover.type != ZX_VOID) {
    return discover_apps(r, discover, version);
  }
  ZxValue mode = object_field(r, envelope, "mode");
  int wrap = text_equals(mode, "start");
  if (text_equals(mode, "poll")) {
    return zx_utf8(r, "{\"state\":\"unavailable\"}");
  }
  if (mode.type != ZX_VOID && !wrap) {
    return zx_void();
  }
  if (contract.type != ZX_VOID && (!version || !valid_contract(contract))) {
    return zx_void();
  }
  ZxValue id = object_field(r, envelope, "id");
  ZxValue inner = object_field(r, envelope, "request");
  ZxValue foreground = object_field(r, envelope, "foreground");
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
      ZxValue metadata = read_metadata(r, application, revision, sequence);
      if (contract.type == ZX_VOID ||
          (metadata.type == ZX_OBJECT &&
           advertises_contract(r, metadata, contract, version))) {
        result = apps_invoke(r, application, revision, metadata, inner, api,
                             foreground.type == ZX_BOOLEAN && zx_truth(foreground));
      }
    }
  }
  free(application);
  if (!wrap) {
    return result;
  }
  if (result.type != ZX_STRING) {
    return zx_utf8(r, "{\"state\":\"unavailable\"}");
  }
  ZxValue keys[] = {zx_utf8(r, "state"), zx_utf8(r, "reply")};
  ZxValue fields[] = {zx_utf8(r, "done"), result};
  ZiranJsonHostResult encoded = ziran_json_host_write(r, zx_object(r, keys, fields, 2));
  if (encoded.error) {
    zx_error("cannot encode installed application protocol: %s", encoded.error);
  }
  return encoded.value;
}

void zx_apps_dispose(ZxRuntime *r) {
#if defined(__linux__) && !defined(__ANDROID__)
  LiveApp *live = r->live_app;
  if (live) {
    close(live->listener);
    free(live);
    r->live_app = NULL;
  }
#endif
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
