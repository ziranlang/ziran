#ifdef __linux__
#define _GNU_SOURCE
#include "hot_code.h"
#include "heap.h"
#include "native_abi.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum {
  /* A library of a few functions takes about a second to compile, one of all
     busy functions many. Small ones in turn follow what the program does. Once
     it stays the same, one library of all replaces them: functions call others
     of their own library directly. */
  HOT_FUNCTIONS = 8,
  HOT_ROUNDS = 24
};

/* A program that is over sooner never pays for the compiler. */
static const double HOT_AFTER_SECONDS = 1;
static const double HOT_LOOK_SECONDS = 0.5;
/* A second of interpreting is one to two billion steps. Less than a tenth of
   the time is not worth another library. */
static const double HOT_WORK_PER_SECOND = 1e8;

static struct {
  ZxRuntime *runtime;
  int image, libraries, rounds, joining;
  pid_t compiler;
  double next, since, join; /* Seconds of processor time. */
  double *before;           /* The work of each function when it was last looked at. */
  unsigned char *asked;
  char digest[65], *library, *program;
} hot;

static void hot_stop(void) {
  zx_steps_busy = NULL;
  if (hot.image >= 0) {
    close(hot.image);
    hot.image = -1;
  }
  free(hot.before);
  free(hot.asked);
  hot.before = NULL;
  hot.asked = NULL;
}

/* aot-KEY.so, aot-KEY.so.1 and so on, in the order they were made. */
static int hot_path(char *path, const char *end) {
  char part[16] = "";
  if (hot.libraries) {
    snprintf(part, sizeof part, ".%d", hot.libraries);
  }
  return snprintf(path, PATH_MAX, "%s%s%s", hot.library, part, end) < PATH_MAX;
}

/* A library that does not fit leaves the program as it is: interpreted. It goes, so
 * that a new one takes its place. Whoever sets ZIRAN_HOT_CODE wants to know why. */
static int hot_refused(const char *path, const char *why) {
  unlink(path);
  if (getenv("ZIRAN_HOT_CODE")) {
    fprintf(stderr, "ziran: compiled functions %s are not used: %s\n", path, why);
  }
  return 0;
}

static int hot_load(void) {
  /* The loader takes a second library of the same name for the first one. The
     descriptor stays open, so its name stays unique. */
  char name[64], path[PATH_MAX];
  int file = hot_path(path, "") ? open(path, O_RDONLY | O_CLOEXEC) : -1;
  if (file < 0) {
    return hot_refused(path, strerror(errno));
  }
  snprintf(name, sizeof name, "/proc/self/fd/%d", file);
  void *handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    const char *why = dlerror();
    close(file);
    return hot_refused(path, why);
  }
  int (*bind)(ZxRuntime *, const char *, const uint32_t *, size_t) =
      dlsym(handle, "zx_bind_hot_v1");
  if (!bind ||
      !bind(hot.runtime, hot.digest, zx_native_layout, sizeof zx_native_layout)) {
    dlclose(handle);
    close(file);
    return hot_refused(path, "made for another image or runner");
  }
  hot.libraries++;
  return 1;
}

static int hot_order(const void *a, const void *b) {
  const double *x = a, *y = b;
  return (x[1] < y[1]) - (x[1] > y[1]);
}

/* Chooses the functions that did most of the interpreted work since the last
 * library. Returns 0 when that took only a small part of the time. */
static int hot_choose(unsigned char *chosen, double seconds) {
  uint32_t count = hot.runtime->program.function_count;
  double(*work)[2] = malloc(count * sizeof *work), total = 0, seen = 0;
  if (!work) {
    return 0;
  }
  for (uint32_t i = 0; i < count; i++) {
    double all = hot.asked[i] ? 0 : zx_steps_work(hot.runtime, i);
    work[i][0] = i;
    work[i][1] = all > hot.before[i] ? all - hot.before[i] : 0;
    total += work[i][1];
  }
  int enough = total >= HOT_WORK_PER_SECOND * seconds;
  if (enough) {
    qsort(work, count, sizeof *work, hot_order);
    for (uint32_t i = 0; i < count && i < HOT_FUNCTIONS && seen < total * 0.95; i++) {
      uint32_t function = (uint32_t)work[i][0];
      chosen[function] = hot.asked[function] = 1;
      seen += work[i][1];
    }
    for (uint32_t i = 0; i < count; i++) {
      hot.before[i] = zx_steps_work(hot.runtime, i);
    }
  }
  free(work);
  return enough;
}

static int hot_profile(const char *path, const unsigned char *chosen) {
  FILE *out = fopen(path, "w");
  if (!out) {
    return 0;
  }
  fprintf(out, "# ziran-native-counts-v1\n# image-sha256\t%s\nfunction_id\tentries\n",
          hot.digest);
  for (uint32_t i = 0; i < hot.runtime->program.function_count; i++) {
    fprintf(out, "%" PRIu32 "\t%d\n", i, chosen[i]);
  }
  int failed = ferror(out);
  return !fclose(out) && !failed;
}

static int hot_image(const char *path) {
  struct stat st;
  int out = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  off_t at = 0;
  int done = out >= 0 && !fstat(hot.image, &st);
  while (done && at < st.st_size) {
    char bytes[65536];
    ssize_t n = pread(hot.image, bytes, sizeof bytes, at);
    done = n > 0 && write(out, bytes, (size_t)n) == n;
    at += n;
  }
  return out >= 0 && !close(out) && done;
}

/* The shell renames a complete library only and clears the inputs, also after
 * this program has ended. A joined library takes the first name and the place of
 * the others. */
static void hot_compile(const unsigned char *chosen) {
  char image[PATH_MAX], profile[PATH_MAX], staged[PATH_MAX], library[PATH_MAX], end[32],
      others[16];
  int id = (int)getpid();
  snprintf(end, sizeof end, ".%d.", id);
  int parts = hot.joining ? hot.libraries : 0;
  snprintf(others, sizeof others, "%d", parts);
  if (snprintf(library, sizeof library, "%s", hot.library) >= PATH_MAX ||
      (!parts && !hot_path(library, "")) || !hot_path(staged, end) ||
      snprintf(image, sizeof image, "%szx", staged) >= PATH_MAX ||
      snprintf(profile, sizeof profile, "%sprofile", staged) >= PATH_MAX ||
      strlen(staged) + 3 > sizeof staged) {
    hot_stop();
    return;
  }
  strcat(staged, "so");
  if (!hot_image(image) || !hot_profile(profile, chosen)) {
    unlink(image);
    unlink(profile);
    hot_stop();
    return;
  }
  char *arguments[] = {"sh",
                       "-c",
                       "export ZIRAN_ZX01_AOT_CACHE=0 ZIRAN_NATIVE_PROFILE=\"$3\"; "
                       "\"$1\" build \"$2\" --target aot -o \"$4\" && "
                       "mv -f \"$4\" \"$5\"; status=$?; rm -f \"$2\" \"$3\" \"$4\"; "
                       "part=$6; while [ $status = 0 ] && [ $((part -= 1)) -gt 0 ]; do "
                       "rm -f \"$5.$part\"; done; exit $status",
                       "ziran-hot-code",
                       hot.program,
                       image,
                       profile,
                       staged,
                       library,
                       others,
                       NULL};
  hot.compiler = fork();
  if (!hot.compiler) {
    int null = open("/dev/null", O_RDWR);
    if (null < 0 || dup2(null, 0) < 0 || dup2(null, 1) < 0 || dup2(null, 2) < 0 ||
        close_range(3, ~0U, 0)) {
      _exit(127);
    }
    if (nice(15) == -1) {
      /* The compiler then runs at the priority of the program. */
    }
    execv("/bin/sh", arguments);
    _exit(127);
  }
  if (hot.compiler < 0) {
    unlink(image);
    unlink(profile);
    hot_stop();
  }
}

/* Makes one library of everything compiled so far. */
static void hot_join(double used) {
  uint32_t count = hot.runtime->program.function_count;
  unsigned char *chosen = calloc(count, 1);
  if (!chosen) {
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    chosen[i] = hot.runtime->program.functions[i].native != NULL;
  }
  hot.joining = 1;
  hot.join = used * 2;
  hot_compile(chosen);
  free(chosen);
}

static void hot_look(ZxRuntime *r) {
  struct timespec clock;
  /* Workers have runtimes of their own. */
  if (r != hot.runtime || clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &clock)) {
    return;
  }
  double used = (double)clock.tv_sec + (double)clock.tv_nsec / 1e9;
  if (!hot.compiler) {
    if (used < hot.next) {
      return;
    }
    hot.next = used + HOT_LOOK_SECONDS;
    unsigned char *chosen = calloc(r->program.function_count, 1);
    if (chosen && hot_choose(chosen, used - hot.since)) {
      hot.since = used;
      hot_compile(chosen);
    } else if (hot.libraries > 1 && used >= hot.join) {
      hot_join(used);
    }
    free(chosen);
    return;
  }
  int status = 0;
  pid_t ended = waitpid(hot.compiler, &status, WNOHANG);
  if (!ended) {
    return;
  }
  /* A program that waits for all its children may have taken the status. */
  char path[PATH_MAX];
  if (hot.joining) {
    hot.libraries = 0;
    hot.joining = 0;
  }
  int compiled =
      ended == hot.compiler ? !status : hot_path(path, "") && !access(path, R_OK);
  hot.compiler = 0;
  if (!compiled || !hot_load() || ++hot.rounds == HOT_ROUNDS) {
    hot_stop();
  }
}

void zx_hot_code_begin(ZxRuntime *r, int image, const char *digest, const char *library,
                       const char *compiler) {
  hot.runtime = r;
  hot.image = image;
  snprintf(hot.digest, sizeof hot.digest, "%s", digest);
  hot.library = strdup(library);
  hot.program = strdup(compiler);
  hot.before = calloc(r->program.function_count + 1, sizeof *hot.before);
  const char *after = getenv("ZIRAN_HOT_CODE");
  hot.asked = calloc(r->program.function_count + 1, 1);
  hot.next = after && atof(after) > 0 ? atof(after) : HOT_AFTER_SECONDS;
  if (!hot.library || !hot.program || !hot.before || !hot.asked) {
    zx_error("out of memory");
  }
  char path[PATH_MAX];
  while (hot_path(path, "") && !access(path, R_OK) && hot_load()) {
  }
  zx_steps_busy = hot_look;
  if (hot.libraries > 1) {
    hot_join(1);
  }
}
#endif
