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
  /* Compiling takes some ten seconds of one processor. A program that is over
     sooner never pays for it. */
  HOT_AFTER_SECONDS = 5,
  HOT_FUNCTIONS = 64,
  /* What keeps a program busy changes. Look again after twice the time. */
  HOT_ROUNDS = 5
};

/* Steps that take about a second. Less than that is not worth a round. */
static const double HOT_WORK = 5e8;

static struct {
  ZxRuntime *runtime;
  int image;
  pid_t compiler;
  int rounds;
  time_t next;
  double *before; /* The work of each function at the last round. */
  char digest[65], *library, *program;
} hot;

static void hot_stop(void) {
  zx_steps_busy = NULL;
  if (hot.image >= 0) {
    close(hot.image);
    hot.image = -1;
  }
  free(hot.before);
  hot.before = NULL;
}

static void hot_load(void) {
  /* The loader takes a second library of the same name for the first one. The
     descriptor stays open, so its name stays unique. */
  char name[64];
  int file = open(hot.library, O_RDONLY | O_CLOEXEC);
  snprintf(name, sizeof name, "/proc/self/fd/%d", file);
  void *handle = file < 0 ? NULL : dlopen(name, RTLD_NOW | RTLD_LOCAL);
  if (!handle) {
    zx_error("cannot open compiled functions %s: %s", hot.library,
             file < 0 ? strerror(errno) : dlerror());
  }
  int (*bind)(ZxRuntime *, const char *, const uint32_t *, size_t) =
      dlsym(handle, "zx_bind_hot_v1");
  if (!bind ||
      !bind(hot.runtime, hot.digest, zx_native_layout, sizeof zx_native_layout)) {
    zx_error("compiled functions do not match the image or runner: %s", hot.library);
  }
}

static int hot_order(const void *a, const void *b) {
  const double *x = a, *y = b;
  return (x[1] < y[1]) - (x[1] > y[1]);
}

/* Chooses the functions that did nearly all the work since the last round, and
 * keeps those that are compiled already. Returns 0 when little was left to do. */
static int hot_choose(unsigned char *chosen) {
  uint32_t count = hot.runtime->program.function_count;
  double(*work)[2] = malloc(count * sizeof *work), total = 0, seen = 0;
  if (!work) {
    return 0;
  }
  for (uint32_t i = 0; i < count; i++) {
    double all = zx_steps_work(hot.runtime, i);
    work[i][0] = i;
    work[i][1] = all > hot.before[i] ? all - hot.before[i] : 0;
    hot.before[i] = all;
    total += work[i][1];
    chosen[i] = hot.runtime->program.functions[i].native != NULL;
  }
  qsort(work, count, sizeof *work, hot_order);
  for (uint32_t i = 0; i < count && i < HOT_FUNCTIONS && seen < total * 0.99; i++) {
    chosen[(uint32_t)work[i][0]] = 1;
    seen += work[i][1];
  }
  free(work);
  return total >= HOT_WORK;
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
 * this program has ended. */
static void hot_compile(const unsigned char *chosen) {
  char image[PATH_MAX], profile[PATH_MAX], staged[PATH_MAX];
  int id = (int)getpid();
  if (snprintf(image, sizeof image, "%s.%d.zx", hot.library, id) >= PATH_MAX ||
      snprintf(profile, sizeof profile, "%s.%d.profile", hot.library, id) >= PATH_MAX ||
      snprintf(staged, sizeof staged, "%s.%d.so", hot.library, id) >= PATH_MAX) {
    hot_stop();
    return;
  }
  if (!hot_image(image) || !hot_profile(profile, chosen)) {
    unlink(image);
    unlink(profile);
    hot_stop();
    return;
  }
  char *arguments[] = {
      "sh",
      "-c",
      "export ZIRAN_ZX01_AOT_CACHE=0 ZIRAN_NATIVE_PROFILE=\"$3\"; "
      "\"$1\" build \"$2\" --target aot -o \"$4\" && "
      "mv -f \"$4\" \"$5\"; status=$?; rm -f \"$2\" \"$3\" \"$4\"; exit $status",
      "ziran-hot-code",
      hot.program,
      image,
      profile,
      staged,
      hot.library,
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

static void hot_look(ZxRuntime *r) {
  struct timespec used;
  /* Workers have runtimes of their own. */
  if (r != hot.runtime || clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &used)) {
    return;
  }
  if (!hot.compiler) {
    if (used.tv_sec < hot.next) {
      return;
    }
    hot.next = used.tv_sec * 2;
    unsigned char *chosen = calloc(r->program.function_count, 1);
    if (chosen && hot_choose(chosen)) {
      hot_compile(chosen);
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
  int compiled = ended == hot.compiler ? !status : !access(hot.library, R_OK);
  hot.compiler = 0;
  hot.next = used.tv_sec * 2;
  if (compiled) {
    hot_load();
  }
  if (!compiled || ++hot.rounds == HOT_ROUNDS) {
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
  hot.next = after && atoi(after) > 0 ? atoi(after) : HOT_AFTER_SECONDS;
  if (!hot.library || !hot.program || !hot.before) {
    zx_error("out of memory");
  }
  if (!access(library, R_OK)) {
    hot_load();
  }
  zx_steps_busy = hot_look;
}
#endif
