/* Exercises the portable file host API: UTF-8 Unicode paths, paths longer
   than MAX_PATH, binary and empty mappings, sorted listings, file identity
   with self-copy rejection, rename, cross-process lock contention, and tree
   copy, prune and remove. Without a mode argument this is the parent running
   every case; with a mode argument the binary is a lock child. POSIX builds
   exercise src/platform/posix/files.c natively; Windows builds exercise
   src/platform/windows/files.c under Wine. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

#include "platform/windows/host.h"
#else
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#include "platform/files.h"
#include "platform/process.h"

static int failures = 0;

#define CHECK(condition, name)                                                         \
  do {                                                                                 \
    if (condition) {                                                                   \
      printf("ok %s\n", name);                                                         \
    } else {                                                                           \
      printf("FAIL %s\n", name);                                                       \
      failures++;                                                                      \
    }                                                                                  \
  } while (0)

static const char *child_path;

static void msleep(int milliseconds) {
#ifdef _WIN32
  Sleep((DWORD)milliseconds);
#else
  struct timespec pause = {milliseconds / 1000, (long)(milliseconds % 1000) * 1000000};
  while (nanosleep(&pause, &pause) && errno == EINTR) {
  }
#endif
}

/* Waits up to the deadline for a marker file, polling briefly. */
static int poll_exists(const char *path, int deadline_ms) {
  for (int waited = 0; waited < deadline_ms; waited += 50) {
    if (host_exists(path)) {
      return 1;
    }
    msleep(50);
  }
  return host_exists(path);
}

static int write_bytes(const char *path, const unsigned char *bytes, size_t length) {
  FILE *file = host_fopen(path, "wb");
  if (!file) {
    return -1;
  }
  size_t written = fwrite(bytes, 1, length, file);
  return fclose(file) || written != length ? -1 : 0;
}

static int read_compare(const char *path, const unsigned char *bytes, size_t length) {
  size_t mapped_length = 0;
  const char *mapped = host_map_regular(path, &mapped_length);
  int equal = mapped && mapped_length == length && !memcmp(mapped, bytes, length);
  host_unmap(mapped, mapped_length);
  return equal;
}

static void fill(unsigned char *bytes, size_t length, unsigned seed) {
  for (size_t i = 0; i < length; i++) {
    seed = seed * 1103515245u + 12345u;
    bytes[i] = (unsigned char)(seed >> 16);
  }
}

/* The lock children are their own processes; the slot list carries the mode
   then the paths, with absent slots NULL. */
static int lock_child(char **slots) {
  const char *mode = slots[0], *lock = slots[1], *held = slots[2], *released = slots[3],
             *kind = slots[4];
  if (mode && !strcmp(mode, "lockshared") && lock) {
    HostLock *shared = host_lock(lock, 0, 0);
    return shared ? 0 : 1;
  }
  if (mode && !strcmp(mode, "lockhold") && lock && held && released) {
    HostLock *exclusive = host_lock(lock, 0, 1);
    if (exclusive && !write_bytes(held, (const unsigned char *)"1", 1)) {
      msleep(400);
      int code = host_rename(held, released) ? 1 : 0;
      host_unlock(exclusive);
      return code;
    }
    return 1;
  }
  if (mode && !strcmp(mode, "lockcontend") && lock && held && released && kind) {
    /* The parent only spawns the contender once the holder signalled held,
       so the blocking lock must have waited for the release marker. */
    if (host_exists(held) == 1) {
      HostLock *acquired = host_lock(lock, 0, !strcmp(kind, "exclusive"));
      if (acquired) {
        int code = host_exists(released) == 1 ? 0 : 1;
        host_unlock(acquired);
        return code;
      }
    }
  }
  return 1;
}

#ifdef _WIN32

static char *wide_utf8(const WCHAR *wide) {
  int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
  char *text = size ? malloc((size_t)size) : NULL;
  if (text && !WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, size, NULL, NULL)) {
    free(text);
    return NULL;
  }
  return text;
}

/* Quotes one argument exactly the way the Microsoft CRT parses it. */
static void append_quoted(char **line, size_t *size, size_t *used, const char *arg) {
  size_t length = strlen(arg);
  int quote = !length || strpbrk(arg, " \t\"") != NULL;
  size_t needed = *used + 2 * length + 4;
  if (needed > *size) {
    *size = needed;
    char *grown = realloc(*line, *size);
    if (!grown) {
      free(*line);
      exit(1);
    }
    *line = grown;
  }
  char *out = *line;
  if (quote) {
    out[(*used)++] = '"';
  }
  size_t backslashes = 0;
  for (size_t i = 0; i < length; i++) {
    if (arg[i] == '\\') {
      backslashes++;
      continue;
    }
    if (arg[i] == '"') {
      for (size_t b = 0; b < backslashes * 2; b++) {
        out[(*used)++] = '\\';
      }
      out[(*used)++] = '\\';
      out[(*used)++] = '"';
    } else {
      for (size_t b = 0; b < backslashes; b++) {
        out[(*used)++] = '\\';
      }
      out[(*used)++] = arg[i];
    }
    backslashes = 0;
  }
  for (size_t b = 0; b < backslashes * (quote ? 2 : 1); b++) {
    out[(*used)++] = '\\';
  }
  if (quote) {
    out[(*used)++] = '"';
  }
  out[(*used)++] = ' ';
}

static HANDLE background_handle;

/* The lock children must overlap, but ziran_process_run always waits, so the
   holder launches through the OS directly and is reaped after the contender. */
static int spawn_background(const char *mode, const char *first, const char *second,
                            const char *third) {
  size_t size = strlen(child_path) + strlen(mode) + strlen(first) +
                (second ? strlen(second) : 0) + (third ? strlen(third) : 0) + 64;
  size_t used = 0;
  char *line = malloc(size);
  if (!line) {
    return -1;
  }
  append_quoted(&line, &size, &used, child_path);
  append_quoted(&line, &size, &used, mode);
  append_quoted(&line, &size, &used, first);
  if (second) {
    append_quoted(&line, &size, &used, second);
  }
  if (third) {
    append_quoted(&line, &size, &used, third);
  }
  line[used ? used - 1 : 0] = 0;
  WCHAR *wide = zx_windows_wide(line);
  free(line);
  if (!wide) {
    return -1;
  }
  STARTUPINFOW startup = {sizeof startup};
  PROCESS_INFORMATION process;
  BOOL created =
      CreateProcessW(NULL, wide, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process);
  free(wide);
  if (!created) {
    return -1;
  }
  CloseHandle(process.hThread);
  background_handle = process.hProcess;
  return 0;
}

static void reap_background(void) {
  if (background_handle) {
    WaitForSingleObject(background_handle, 10000);
    CloseHandle(background_handle);
    background_handle = NULL;
  }
}

static int child_main(int argc, WCHAR **argv) {
  char *slots[5] = {0, 0, 0, 0, 0};
  for (int i = 1; i < argc && i < 6; i++) {
    slots[i - 1] = wide_utf8(argv[i]);
  }
  int code = lock_child(slots);
  for (int i = 0; i < 5; i++) {
    free(slots[i]);
  }
  return code;
}

#else

static pid_t background_pid;

static int spawn_background(const char *mode, const char *first, const char *second,
                            const char *third) {
  char *vector[8];
  size_t count = 0;
  vector[count++] = (char *)child_path;
  vector[count++] = (char *)mode;
  vector[count++] = (char *)first;
  if (second) {
    vector[count++] = (char *)second;
  }
  if (third) {
    vector[count++] = (char *)third;
  }
  vector[count] = NULL;
  pid_t pid = fork();
  if (!pid) {
    execv(child_path, vector);
    _exit(127);
  }
  background_pid = pid;
  return pid > 0 ? 0 : -1;
}

static void reap_background(void) {
  if (background_pid > 0) {
    int status;
    waitpid(background_pid, &status, 0);
    background_pid = 0;
  }
}

static int child_main(int argc, char **argv) {
  char *slots[5] = {0, 0, 0, 0, 0};
  for (int i = 1; i < argc && i < 6; i++) {
    slots[i - 1] = argv[i];
  }
  return lock_child(slots);
}

#endif

static void parent_main(void) {
  ZiranProcessResult result;
  ZiranProcess process;
  const char *argv[8];
  char path[4096], block[4096], held[4096], released[4096];
  unsigned char bytes[256];

  memset(&process, 0, sizeof process);
  char pattern[] = "ziran-files-XXXXXX";
  if (host_temp_dir(pattern)) {
    printf("FAIL temp work directory\n");
    failures++;
    return;
  }
  const char *work = pattern;

  /* Directories, files and absence report kinds, sizes and ENOENT. */
  snprintf(path, sizeof path, "%s/basic/deep", work);
  CHECK(!host_mkdirs(path) && host_writable_directory(path), "mkdirs");
  snprintf(path, sizeof path, "%s/basic/deep/file.txt", work);
  CHECK(!write_bytes(path, (const unsigned char *)"text", 4), "write file");
  HostFileInfo info;
  snprintf(path, sizeof path, "%s/basic/deep", work);
  CHECK(!host_stat(path, 1, &info) && info.kind == HOST_DIRECTORY, "directory stat");
  snprintf(path, sizeof path, "%s/basic/deep/file.txt", work);
  CHECK(!host_stat(path, 1, &info) && info.kind == HOST_FILE && info.size == 4,
        "file stat");
  snprintf(path, sizeof path, "%s/basic/deep/missing", work);
  errno = 0;
  CHECK(host_stat(path, 1, &info) != 0 && errno == ENOENT && !host_exists(path),
        "missing stat");

#ifdef _WIN32
  {
    snprintf(path, sizeof path, "%s/basic/deep", work);
    HANDLE parent = zx_windows_open_directory(path);
    HANDLE stage = zx_windows_open_child(
        parent, "stage", 0, GENERIC_WRITE | FILE_READ_ATTRIBUTES | DELETE, CREATE_NEW);
    DWORD written;
    CHECK(stage != INVALID_HANDLE_VALUE && WriteFile(stage, "new", 3, &written, NULL) &&
              written == 3,
          "stage original");
    CHECK(!zx_windows_publish_handle(stage, parent, "file.txt"),
          "no replacement during publication");
    CHECK(!zx_windows_publish_handle(stage, parent, "../escape"),
          "publication requires direct child");
    CHECK(zx_windows_publish_handle(stage, parent, "published"),
          "publish verified file");
    CloseHandle(stage);
    CloseHandle(parent);
    snprintf(path, sizeof path, "%s/basic/deep/file.txt", work);
    CHECK(read_compare(path, (const unsigned char *)"text", 4), "keep earlier file");
    snprintf(path, sizeof path, "%s/basic/deep/published", work);
    CHECK(read_compare(path, (const unsigned char *)"new", 3) &&
              !host_remove_tree(path),
          "published bytes");
  }
  if (getenv("ZIRAN_TEST_LINK_FIXTURE")) {
    HANDLE parent = zx_windows_open_directory(".");
    HANDLE folder =
        zx_windows_open_child(parent, "child-target", 1, GENERIC_READ, OPEN_EXISTING);
    HANDLE regular =
        zx_windows_open_child(folder, "real", 0, GENERIC_READ, OPEN_EXISTING);
    CHECK(regular != INVALID_HANDLE_VALUE, "direct child file");
    CHECK(zx_windows_open_child(parent, "child-alias", 1, GENERIC_READ,
                                OPEN_EXISTING) == INVALID_HANDLE_VALUE,
          "refuse redirected folder");
    CHECK(zx_windows_open_child(folder, "alias", 0, GENERIC_READ, OPEN_EXISTING) ==
              INVALID_HANDLE_VALUE,
          "refuse redirected file");
    CloseHandle(regular);
    CloseHandle(folder);
    CloseHandle(parent);
  }
#endif

  /* Unicode directories and names carry binary bytes unchanged. */
  fill(bytes, sizeof bytes, 7);
  snprintf(path, sizeof path, "%s/Ω 世界/бг", work);
  CHECK(!host_mkdirs(path), "unicode mkdirs");
  snprintf(path, sizeof path, "%s/Ω 世界/бг/ф.txt", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes) &&
            read_compare(path, bytes, sizeof bytes),
        "unicode binary file");
  CHECK(!host_stat(path, 1, &info) && info.kind == HOST_FILE &&
            info.size == sizeof bytes,
        "unicode stat");
  snprintf(path, sizeof path, "%s/Ω 世界/бг", work);
  char **names = NULL;
  int count = host_list(path, &names);
  CHECK(count == 1 && names && !strcmp(names[0], "ф.txt"), "unicode list");
  for (int i = 0; i < count; i++) {
    free(names[i]);
  }
  free(names);

  /* Absolute paths far beyond MAX_PATH work end to end. */
  char *base = host_realpath(".");
  char *long_path = base ? malloc(4096) : NULL;
  int made = long_path != NULL;
  if (made) {
    snprintf(long_path, 4096, "%s/%s/long", base, work);
    for (int i = 0; made && i < 9; i++) {
      size_t end = strlen(long_path);
      snprintf(long_path + end, 64, "/segment-%04d-longer-than-max-path", i);
      made = strlen(long_path) < 4000;
    }
    made = made && strlen(long_path) > 300 && !host_mkdirs(long_path);
    snprintf(path, sizeof path, "%s/leaf.bin", long_path);
    fill(bytes, 200, 9);
    made = made && !write_bytes(path, bytes, 200) && !host_stat(path, 1, &info) &&
           info.size == 200 && read_compare(path, bytes, 200);
  }
  CHECK(made, "long path beyond MAX_PATH");
  free(base);
  free(long_path);

  /* Mappings refuse directories, map empty files to a zero view, and keep
     every binary byte readable. */
  fill(bytes, sizeof bytes, 11);
  snprintf(path, sizeof path, "%s/mapped.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes), "mapping write");
  size_t mapped_length = 0;
  const char *mapped = host_map_regular(path, &mapped_length);
  CHECK(mapped && mapped_length == sizeof bytes && !memcmp(mapped, bytes, sizeof bytes),
        "binary mapping");
  host_unmap(mapped, mapped_length);
  snprintf(path, sizeof path, "%s/empty.bin", work);
  CHECK(!write_bytes(path, bytes, 0), "empty write");
  mapped = host_map_regular(path, &mapped_length);
  CHECK(mapped && !mapped_length, "empty mapping");
  host_unmap(mapped, mapped_length);
  snprintf(path, sizeof path, "%s/basic", work);
  CHECK(!host_map_regular(path, &mapped_length), "directory map");
  snprintf(path, sizeof path, "%s/no-such-file", work);
  CHECK(!host_map_regular(path, &mapped_length), "missing map");

  /* Listings are sorted, exclude the dots, and free cleanly. */
  snprintf(path, sizeof path, "%s/listing", work);
  CHECK(!host_mkdir(path, 0755), "listing dir");
  count = host_list(path, &names);
  CHECK(count == 0, "empty listing");
  snprintf(path, sizeof path, "%s/listing/m.txt", work);
  CHECK(!write_bytes(path, bytes, 1), "listing m");
  snprintf(path, sizeof path, "%s/listing/a.txt", work);
  CHECK(!write_bytes(path, bytes, 1), "listing a");
  snprintf(path, sizeof path, "%s/listing/Ω.txt", work);
  CHECK(!write_bytes(path, bytes, 1), "listing omega");
  snprintf(path, sizeof path, "%s/listing/sub", work);
  CHECK(!host_mkdir(path, 0755), "listing sub");
  snprintf(path, sizeof path, "%s/listing", work);
  count = host_list(path, &names);
  CHECK(count == 4 && names && !strcmp(names[0], "a.txt") &&
            !strcmp(names[1], "m.txt") && !strcmp(names[2], "sub") &&
            !strcmp(names[3], "Ω.txt"),
        "sorted listing");
  for (int i = 0; i < count; i++) {
    free(names[i]);
  }
  free(names);

  /* Identity matches across spellings; copying onto itself is refused with
     the bytes untouched. */
  fill(bytes, sizeof bytes, 13);
  snprintf(path, sizeof path, "%s/one.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes), "identity write");
  snprintf(block, sizeof block, "%s/one.bin", work);
  char *resolved = host_realpath(block);
  CHECK(resolved && host_same_file(block, resolved) == 1, "same file spelling");
  snprintf(path, sizeof path, "%s/two.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes) && host_same_file(block, path) == 0 &&
            host_same_file(block, "missing") == 0,
        "different files");
  errno = 0;
  CHECK(host_copy(block, resolved, 0) == -1 && errno == EINVAL &&
            read_compare(block, bytes, sizeof bytes),
        "self copy rejected");
  snprintf(block, sizeof block, "%s/no-such-source", work);
  CHECK(host_copy(block, path, 0) == -1, "copy missing");
  free(resolved);

  /* Copy carries exact bytes, rename moves, and rename replaces targets. */
  fill(bytes, sizeof bytes, 17);
  snprintf(path, sizeof path, "%s/copy-source.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes), "copy write");
  snprintf(block, sizeof block, "%s/copy-target.bin", work);
  CHECK(!host_copy(path, block, 1) && read_compare(block, bytes, sizeof bytes),
        "binary copy");
  snprintf(path, sizeof path, "%s/rename-source.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes) && !host_rename(path, block) &&
            !host_exists(path) && read_compare(block, bytes, sizeof bytes),
        "rename moves");
  fill(bytes, sizeof bytes, 19);
  snprintf(path, sizeof path, "%s/rename-other.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes) && !host_rename(path, block) &&
            !host_exists(path) && read_compare(block, bytes, sizeof bytes),
        "rename replaces");

  /* Directory locks open, and shared locks coexist across processes. */
  snprintf(path, sizeof path, "%s/lock.file", work);
  CHECK(!write_bytes(path, bytes, 1), "lock file");
  HostLock *parent_lock = host_lock(work, 1, 1);
  CHECK(parent_lock, "directory lock");
  host_unlock(parent_lock);
  parent_lock = host_lock(path, 0, 0);
  CHECK(parent_lock, "parent shared lock");
  argv[0] = child_path;
  argv[1] = "lockshared";
  argv[2] = path;
  argv[3] = NULL;
  process.argv = argv;
  int status = ziran_process_run(&process, &result);
  CHECK(status == 0 && result.status == 0, "shared locks coexist");
  free(result.output);
  host_unlock(parent_lock);

  /* An exclusive holder blocks another process until release. */
  snprintf(path, sizeof path, "%s/contention-exclusive", work);
  CHECK(!host_mkdir(path, 0755), "exclusive dir");
  snprintf(held, sizeof held, "%s/held", path);
  snprintf(released, sizeof released, "%s/released", path);
  snprintf(block, sizeof block, "%s/lock.file", work);
  int contended = !spawn_background("lockhold", block, held, released);
  contended = contended && poll_exists(held, 5000);
  if (contended) {
    argv[0] = child_path;
    argv[1] = "lockcontend";
    argv[2] = block;
    argv[3] = held;
    argv[4] = released;
    argv[5] = "exclusive";
    argv[6] = NULL;
    process.argv = argv;
    status = ziran_process_run(&process, &result);
    contended = status == 0 && result.status == 0;
    free(result.output);
  }
  reap_background();
  contended = contended && host_exists(released) == 1;
  CHECK(contended, "exclusive lock contention");

  /* A shared contender waits the same way behind the exclusive holder. */
  snprintf(path, sizeof path, "%s/contention-shared", work);
  CHECK(!host_mkdir(path, 0755), "shared dir");
  snprintf(held, sizeof held, "%s/held", path);
  snprintf(released, sizeof released, "%s/released", path);
  contended = !spawn_background("lockhold", block, held, released);
  contended = contended && poll_exists(held, 5000);
  if (contended) {
    argv[0] = child_path;
    argv[1] = "lockcontend";
    argv[2] = block;
    argv[3] = held;
    argv[4] = released;
    argv[5] = "shared";
    argv[6] = NULL;
    process.argv = argv;
    status = ziran_process_run(&process, &result);
    contended = status == 0 && result.status == 0;
    free(result.output);
  }
  reap_background();
  contended = contended && host_exists(released) == 1;
  CHECK(contended, "shared waits for exclusive");

  /* Tree copy duplicates directories, files and bytes; pruning removes only
     empty directories; removing clears whole trees. */
  fill(bytes, sizeof bytes, 23);
  snprintf(path, sizeof path, "%s/tree/source/inner", work);
  CHECK(!host_mkdirs(path), "tree mkdirs");
  snprintf(path, sizeof path, "%s/tree/source/empty", work);
  CHECK(!host_mkdir(path, 0755), "tree empty dir");
  snprintf(path, sizeof path, "%s/tree/source/one.txt", work);
  CHECK(!write_bytes(path, (const unsigned char *)"one\n", 4), "tree one");
  snprintf(path, sizeof path, "%s/tree/source/inner/two.bin", work);
  CHECK(!write_bytes(path, bytes, sizeof bytes), "tree two");
  snprintf(path, sizeof path, "%s/tree/source", work);
  snprintf(block, sizeof block, "%s/tree/target", work);
  CHECK(!host_copy_tree(path, block), "tree copy");
  snprintf(path, sizeof path, "%s/tree/target", work);
  count = host_list(path, &names);
  CHECK(count == 3 && names && !strcmp(names[0], "empty") &&
            !strcmp(names[1], "inner") && !strcmp(names[2], "one.txt"),
        "target listing");
  for (int i = 0; i < count; i++) {
    free(names[i]);
  }
  free(names);
  snprintf(path, sizeof path, "%s/tree/target/inner/two.bin", work);
  CHECK(read_compare(path, bytes, sizeof bytes), "target bytes");
  snprintf(path, sizeof path, "%s/tree/target/empty", work);
  CHECK(!host_prune_empty(path) && !host_exists(path), "prune empty");
  snprintf(path, sizeof path, "%s/tree/target", work);
  CHECK(!host_prune_empty(path) && host_exists(path), "prune keeps files");
  snprintf(path, sizeof path, "%s/tree/source", work);
  snprintf(block, sizeof block, "%s/tree/gone", work);
  CHECK(!host_remove_tree(path) && !host_exists(path) && !host_remove_tree(block) &&
            !host_exists(block) && !host_remove_tree("missing-tree"),
        "tree remove");

  CHECK(!host_remove_tree(work), "work directory removed");
  printf(failures ? "FAILURES: %d\n" : "ALL FILES CONTRACT TESTS PASSED\n", failures);
}

int main(int argc, char **argv) {
  (void)argc;
#ifdef _WIN32
  child_path = host_executable_path();
  int wide_argc = 0;
  WCHAR **wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
  if (wide_argc > 1) {
    int code = child_main(wide_argc, wide_argv);
    LocalFree(wide_argv);
    return code;
  }
  LocalFree(wide_argv);
#else
  char resolved[4096];
  child_path = realpath(argv[0], resolved) ? resolved : argv[0];
  if (argc > 1) {
    return child_main(argc, argv);
  }
#endif
  parent_main();
  return failures ? 1 : 0;
}
