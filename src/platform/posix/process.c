#define _GNU_SOURCE
#include "../process.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <spawn.h>
#include <sys/socket.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void clear(ZiranProcessResult *result) {
  result->status = 0;
  result->output = NULL;
  result->length = 0;
}

static size_t list_length(const char *const *list) {
  size_t length = 0;
  if (list) {
    while (list[length]) {
      length++;
    }
  }
  return length;
}

/* Whether a "NAME=VALUE" entry carries one of the removed names. */
static int entry_removed(const char *entry, const char *const *unset) {
  for (size_t i = 0; unset && unset[i]; i++) {
    size_t length = strlen(unset[i]);
    if (!strncmp(entry, unset[i], length) && entry[length] == '=') {
      return 1;
    }
  }
  return 0;
}

/* Whether an inherited entry is replaced by an overlay entry with the same
   name. */
static int entry_replaced(const char *entry, const char *const *overlay, size_t count) {
  const char *equals = strchr(entry, '=');
  size_t length = equals ? (size_t)(equals - entry) : strlen(entry);
  for (size_t i = 0; i < count; i++) {
    if (overlay[i] && !strncmp(overlay[i], entry, length) &&
        overlay[i][length] == '=') {
      return 1;
    }
  }
  return 0;
}

/* The child environment: inherited variables overlaid with the given
   "NAME=VALUE" replacements, minus removed names. The entries alias their
   sources and only need to live until the exec, so nothing is copied. */
static char **build_environment(const ZiranProcess *process) {
  const char *const *overlay = process->environment;
  size_t overlay_count = list_length(overlay);
  const char *const *base = (const char *const *)environ;
  char **env = malloc((list_length(base) + overlay_count + 1) * sizeof *env);
  if (!env) {
    return NULL;
  }
  size_t used = 0;
  for (size_t i = 0; base && base[i]; i++) {
    if (!entry_replaced(base[i], overlay, overlay_count) &&
        !entry_removed(base[i], process->unset_environment)) {
      env[used++] = (char *)base[i];
    }
  }
  for (size_t i = 0; i < overlay_count; i++) {
    if (overlay[i] && !entry_removed(overlay[i], process->unset_environment)) {
      env[used++] = (char *)overlay[i];
    }
  }
  env[used] = NULL;
  return env;
}

/* PATH from the child environment, or NULL when it has none: a bare program
   name is then not found. There is no built-in default search path. */
static const char *environment_path(char *const *env) {
  for (size_t i = 0; env && env[i]; i++) {
    if (!strncmp(env[i], "PATH=", 5)) {
      return env[i] + 5;
    }
  }
  return NULL;
}

/* execve with PATH search over the child environment. Unlike execvp this
   never falls back to running the file through a shell: while a candidate
   is merely missing or unusable the search continues, and any other
   candidate failure keeps its real errno instead of becoming ENOENT. */
static void child_exec(const ZiranProcess *process, char *const *env) {
  const char *program = process->argv[0];
  if (strchr(program, '/')) {
    execve(program, (char *const *)process->argv, (char *const *)env);
    return;
  }
  const char *search = environment_path((char *const *)env);
  if (!search) {
    errno = ENOENT;
    return;
  }
  int denied = 0;
  const char *start = search;
  for (;;) {
    const char *colon = strchr(start, ':');
    size_t length = colon ? (size_t)(colon - start) : strlen(start);
    if (length + strlen(program) + 2 <= PATH_MAX) {
      char candidate[PATH_MAX];
      if (!length) {
        snprintf(candidate, sizeof candidate, "./%s", program);
      } else {
        snprintf(candidate, sizeof candidate, "%.*s/%s", (int)length, start, program);
      }
      execve(candidate, (char *const *)process->argv, (char *const *)env);
      if (errno != EACCES && errno != ENOENT && errno != ENOTDIR) {
        return;
      }
      if (errno == EACCES) {
        denied = 1;
      }
    }
    if (!colon) {
      break;
    }
    start = colon + 1;
  }
  errno = denied ? EACCES : ENOENT;
}

/* Close every non-negative descriptor in the list. */
static void close_list(const int *fds, size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (fds[i] >= 0) {
      close(fds[i]);
    }
  }
}

/* Move a descriptor above the standard streams, keeping its flags, so child
   dup2s can never clobber or close their own target. */
static int above_stdio(int fd) {
  if (fd >= 0 && fd < 3) {
    int moved = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if (moved < 0) {
      int failed = errno;
      close(fd);
      errno = failed;
      return -1;
    }
    close(fd);
    fd = moved;
  }
  return fd;
}

#ifdef __linux__
int ziran_channel_open(ZiranChannel *channel, const char *const *argv) {
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair)) {
    return -1;
  }
  if ((pair[0] = above_stdio(pair[0])) < 0 || (pair[1] = above_stdio(pair[1])) < 0 ||
      !(channel->reader = fdopen(pair[0], "r"))) {
    close_list(pair, 2);
    return -1;
  }
  posix_spawn_file_actions_t actions;
  int error = posix_spawn_file_actions_init(&actions);
  if (!error) {
    error = posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
    if (!error) {
      error = posix_spawn_file_actions_adddup2(&actions, pair[1], STDOUT_FILENO);
    }
    if (!error) {
      error = posix_spawnp(&channel->pid, argv[0], &actions, NULL, (char *const *)argv,
                           environ);
    }
    posix_spawn_file_actions_destroy(&actions);
  }
  close(pair[1]);
  if (error) {
    ziran_channel_finish(channel);
    errno = error;
    return -1;
  }
  return 0;
}

int ziran_channel_send(ZiranChannel *channel, const void *bytes, size_t length) {
  const unsigned char *p = bytes;
  while (length) {
    ssize_t n = send(fileno(channel->reader), p, length, MSG_NOSIGNAL);
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return -1;
    }
    length -= (size_t)n;
    p += n;
  }
  return 0;
}

/* A truncated message is a failure even if the child exited successfully. */
int ziran_channel_receive(ZiranChannel *channel, char **out, size_t *length) {
  size_t capacity = 0;
  char *reply = NULL;
  ssize_t n = getdelim(&reply, &capacity, 0, channel->reader);
  if (n < 1 || reply[n - 1]) {
    free(reply);
    return -1;
  }
  *out = reply;
  *length = (size_t)n - 1;
  return 0;
}

int ziran_channel_finish(ZiranChannel *channel) {
  int failed = fclose(channel->reader);
  channel->reader = NULL;
  return failed;
}

int ziran_channel_wait(ZiranChannel *channel) {
  int status;
  pid_t waited;
  do {
    waited = waitpid(channel->pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  return waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status) ? -1 : 0;
}
#endif

int ziran_process_run(const ZiranProcess *process, ZiranProcessResult *result) {
  if (!result) {
    errno = EINVAL;
    return -1;
  }
  clear(result);
  if (!process || !process->argv || !process->argv[0] ||
      (process->capture_output && process->output_path) ||
      (process->input && fileno(process->input) < 0)) {
    errno = EINVAL;
    return -1;
  }

  char **env = NULL;
  int pipes[2] = {-1, -1}, errors[2] = {-1, -1};
  int output_fd = -1, error_fd = -1;
  char *captured = NULL;
  size_t length = 0, capacity = 0;

  if ((process->environment || process->unset_environment) &&
      !(env = build_environment(process))) {
    return -1;
  }
  if (process->capture_output && pipe(pipes)) {
    free(env);
    return -1;
  }
  /* The child reports setup and exec failures through this exec-closed
     pipe, so they surface as -1 with the child's errno. */
  if (pipe2(errors, O_CLOEXEC)) {
    const int held[] = {pipes[0], pipes[1], errors[0], errors[1]};
    close_list(held, sizeof held / sizeof *held);
    free(env);
    return -1;
  }
  if (process->output_path) {
    output_fd =
        open(process->output_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (output_fd < 0) {
      const int held[] = {pipes[0], pipes[1], errors[0], errors[1]};
      close_list(held, sizeof held / sizeof *held);
      free(env);
      return -1;
    }
  }
  if (process->error_path) {
    error_fd =
        open(process->error_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (error_fd < 0) {
      const int held[] = {pipes[0],  pipes[1],  errors[0],
                          errors[1], output_fd, error_fd};
      close_list(held, sizeof held / sizeof *held);
      free(env);
      return -1;
    }
  }

  /* Redirection descriptors move above the standard streams while no child
     exists, so a dup2 in the child can never target a descriptor it holds. */
  int saved = 0;
  if ((pipes[0] >= 0 && (pipes[0] = above_stdio(pipes[0])) < 0) ||
      (pipes[1] >= 0 && (pipes[1] = above_stdio(pipes[1])) < 0) ||
      (errors[0] = above_stdio(errors[0])) < 0 ||
      (errors[1] = above_stdio(errors[1])) < 0 ||
      (output_fd >= 0 && (output_fd = above_stdio(output_fd)) < 0) ||
      (error_fd >= 0 && (error_fd = above_stdio(error_fd)) < 0)) {
    saved = errno;
    const int held[] = {pipes[0], pipes[1], errors[0], errors[1], output_fd, error_fd};
    close_list(held, sizeof held / sizeof *held);
    free(env);
    errno = saved;
    return -1;
  }

  pid_t child = fork();
  if (child < 0) {
    const int held[] = {pipes[0], pipes[1], errors[0], errors[1], output_fd, error_fd};
    saved = errno;
    close_list(held, sizeof held / sizeof *held);
    free(env);
    errno = saved;
    return -1;
  }
  if (!child) {
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
    signal(SIGPIPE, SIG_DFL);
    int setup = 0;
    if (process->group && setpgid(0, process->group)) {
      setup = errno;
    }
    if (!setup && process->directory && chdir(process->directory)) {
      setup = errno;
    }
    if (!setup && process->input && dup2(fileno(process->input), STDIN_FILENO) < 0) {
      setup = errno;
    }
    int out = process->capture_output ? pipes[1] : output_fd;
    if (!setup && out >= 0 && dup2(out, STDOUT_FILENO) < 0) {
      setup = errno;
    }
    if (!setup && error_fd >= 0 && dup2(error_fd, STDERR_FILENO) < 0) {
      setup = errno;
    }
    if (!setup) {
      const int extra[] = {pipes[0], pipes[1], output_fd, error_fd};
      close_list(extra, sizeof extra / sizeof *extra);
      child_exec(process, env ? env : (char **)environ);
      setup = errno ? errno : EIO;
    }
    ssize_t ignored = write(errors[1], &setup, sizeof setup);
    (void)ignored;
    _exit(127);
  }

  /* Parent copies close now; the capture write end must close so reads
     reach the end. */
  const int held[] = {pipes[1], errors[1], output_fd, error_fd};
  close_list(held, sizeof held / sizeof *held);

  int failed = 0;
  if (process->capture_output) {
    char block[4096];
    for (;;) {
      ssize_t read_length = read(pipes[0], block, sizeof block);
      if (read_length < 0) {
        if (errno == EINTR) {
          continue;
        }
        saved = errno;
        failed = 1;
        break;
      }
      if (!read_length) {
        break;
      }
      if (length + (size_t)read_length + 1 > capacity) {
        size_t needed = length + (size_t)read_length + 1;
        size_t next = capacity ? capacity * 2 : 8192;
        while (next < needed) {
          if (next > SIZE_MAX / 2) {
            next = needed;
            break;
          }
          next *= 2;
        }
        char *grown = realloc(captured, next);
        if (!grown) {
          saved = ENOMEM;
          failed = 1;
          break;
        }
        captured = grown;
        capacity = next;
      }
      memcpy(captured + length, block, (size_t)read_length);
      length += (size_t)read_length;
    }
    close(pipes[0]);
  }

  /* A full report means the child failed before or during the exec. */
  char report[sizeof(int)] = {0, 0, 0, 0};
  size_t reported = 0;
  while (reported < sizeof report) {
    ssize_t piece = read(errors[0], report + reported, sizeof report - reported);
    if (piece > 0) {
      reported += (size_t)piece;
      continue;
    }
    if (!piece) {
      break;
    }
    if (errno == EINTR) {
      continue;
    }
    saved = errno;
    failed = 1;
    break;
  }
  close(errors[0]);
  int setup = 0;
  if (reported == sizeof report) {
    memcpy(&setup, report, sizeof setup);
  }

  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(child, &status, 0);
  } while (waited < 0 && errno == EINTR);
  if (waited < 0 && !failed) {
    saved = errno;
    failed = 1;
  }
  if (setup && !failed) {
    saved = setup;
    failed = 1;
  }
  int mapped = !failed && WIFEXITED(status)     ? WEXITSTATUS(status)
               : !failed && WIFSIGNALED(status) ? 128 + WTERMSIG(status)
                                                : -1;
  if (failed || mapped < 0) {
    if (!failed) {
      saved = ECHILD;
    }
    free(captured);
    free(env);
    errno = saved ? saved : ECHILD;
    return -1;
  }
  if (process->capture_output) {
    if (!captured && !(captured = malloc(1))) {
      free(env);
      errno = ENOMEM;
      return -1;
    }
    captured[length] = 0;
    result->output = captured;
    result->length = length;
  }
  result->status = mapped;
  free(env);
  return 0;
}
