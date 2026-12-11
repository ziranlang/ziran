#define _GNU_SOURCE
#include "zx_embed.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>

/* The runner publishes its window with this property on the parent. */
#define EMBED_WINDOW_PROPERTY "_ZIRAN_EMBED_WINDOW"
#define EMBED_PARENT_VARIABLE "ZIRAN_EMBED_PARENT"
#define ERROR_TAIL 4096
#define STOP_GRACE_SECONDS 2

struct ZxEmbed {
  Display *display;
  Window parent;
  ZxEmbedState state;
  pid_t pid;
  int status;
  int stopping;
  double stopped_at;
  int pipe_fd;
  char tail[ERROR_TAIL + 1];
  size_t tail_length;
  Window window;
  int mapped;
  int have_rect;
  int rect_x, rect_y, rect_width, rect_height;
  char *environment_entry;
};

static double monotonic_time(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + (double)now.tv_nsec / 1000000000;
}

static void fail(char *error, size_t capacity, const char *message) {
  if (error && capacity) {
    snprintf(error, capacity, "%s", message);
  }
}

/* Xlib's default error handler exits the process; host windows may vanish
 * at any time, so embed requests run under a handler that ignores them. */
static int embed_xerror(Display *display, XErrorEvent *event) {
  (void)display;
  (void)event;
  return 0;
}

static int embed_property(ZxEmbed *embed, Atom *type, unsigned long *count,
                          unsigned char **data) {
  Atom actual_type = None;
  int actual_format = 0;
  unsigned long after = 0;
  XErrorHandler previous = XSetErrorHandler(embed_xerror);
  int status = XGetWindowProperty(
      embed->display, embed->parent,
      XInternAtom(embed->display, EMBED_WINDOW_PROPERTY, False), 0, 1, False, XA_WINDOW,
      &actual_type, &actual_format, count, &after, data);
  XSync(embed->display, False);
  XSetErrorHandler(previous);
  *type = actual_type;
  return status == Success && actual_type == XA_WINDOW && actual_format == 32;
}

static void embed_apply(ZxEmbed *embed) {
  XErrorHandler previous = XSetErrorHandler(embed_xerror);
  if (embed->have_rect) {
    XMoveResizeWindow(embed->display, embed->window, embed->rect_x, embed->rect_y,
                      (unsigned)embed->rect_width, (unsigned)embed->rect_height);
  }
  if (embed->mapped) {
    XMapWindow(embed->display, embed->window);
  } else {
    XUnmapWindow(embed->display, embed->window);
  }
  XSync(embed->display, False);
  XSetErrorHandler(previous);
}

static void embed_handshake(ZxEmbed *embed) {
  Atom type = None;
  unsigned long count = 0;
  unsigned char *data = NULL;
  if (!embed_property(embed, &type, &count, &data)) {
    if (data) {
      XFree(data);
    }
    return;
  }
  if (count >= 1) {
    Window window = ((Window *)data)[0];
    XFree(data);
    if (window != None && embed->state == ZX_EMBED_PENDING) {
      embed->window = window;
      embed->state = ZX_EMBED_READY;
      embed_apply(embed);
    }
  } else {
    XFree(data);
  }
}

static void embed_close_pipe(ZxEmbed *embed) {
  if (embed->pipe_fd >= 0) {
    close(embed->pipe_fd);
    embed->pipe_fd = -1;
  }
}

static void embed_drain(ZxEmbed *embed) {
  if (embed->pipe_fd < 0) {
    return;
  }
  char buffer[1024];
  for (;;) {
    ssize_t got = read(embed->pipe_fd, buffer, sizeof buffer);
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return;
    }
    if (got <= 0) {
      embed_close_pipe(embed);
      return;
    }
    size_t length = (size_t)got;
    if (embed->tail_length + length > ERROR_TAIL) {
      size_t keep = ERROR_TAIL - length;
      memmove(embed->tail, embed->tail + embed->tail_length - keep, keep);
      embed->tail_length = keep;
    }
    memcpy(embed->tail + embed->tail_length, buffer, length);
    embed->tail_length += length;
    embed->tail[embed->tail_length] = 0;
  }
}

static void embed_reap(ZxEmbed *embed) {
  if (embed->state == ZX_EMBED_EXITED || embed->state == ZX_EMBED_FAILED) {
    return;
  }
  int status = 0;
  pid_t pid = waitpid(embed->pid, &status, WNOHANG);
  if (pid < 0 && errno == ECHILD) {
    /* The child was reaped elsewhere; keep the handle usable. */
    embed_drain(embed);
    embed_close_pipe(embed);
    embed->state = ZX_EMBED_EXITED;
    return;
  }
  if (pid != embed->pid) {
    return;
  }
  embed_drain(embed);
  embed_close_pipe(embed);
  embed->status = status;
  int clean = WIFEXITED(status) && !WEXITSTATUS(status);
  if (embed->stopping && WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM) {
    /* A stop the host requested is a clean end, not an error. */
    clean = 1;
  }
  embed->state = clean ? ZX_EMBED_EXITED : ZX_EMBED_FAILED;
}

/* The child always receives one ZIRAN_EMBED_PARENT entry; an existing one
 * from a wrapping host is replaced instead of duplicated. The entry stays
 * owned by the handle and is released with it. */
static char **embed_environment(ZxEmbed *embed, const ZxEmbedConfig *config) {
  char *const *source = config->environment ? config->environment : environ;
  size_t count = 0;
  while (source[count]) {
    count++;
  }
  char **environment = malloc((count + 2) * sizeof *environment);
  embed->environment_entry = malloc(96);
  if (!environment || !embed->environment_entry) {
    free(environment);
    free(embed->environment_entry);
    embed->environment_entry = NULL;
    return NULL;
  }
  snprintf(embed->environment_entry, 96, "%s=%lu", EMBED_PARENT_VARIABLE,
           (unsigned long)config->parent);
  size_t prefix = strlen(EMBED_PARENT_VARIABLE) + 1, out = 0;
  int replaced = 0;
  for (size_t i = 0; i < count; i++) {
    if (!strncmp(source[i], EMBED_PARENT_VARIABLE "=", prefix)) {
      environment[out++] = embed->environment_entry;
      replaced = 1;
    } else {
      environment[out++] = source[i];
    }
  }
  if (!replaced) {
    environment[out++] = embed->environment_entry;
  }
  environment[out] = NULL;
  return environment;
}

ZxEmbed *zx_embed_start(const ZxEmbedConfig *config, char *error,
                        size_t error_capacity) {
  if (!config || !config->argv || !config->argv[0] || !config->display ||
      config->parent == None) {
    fail(error, error_capacity, "invalid embed configuration");
    return NULL;
  }
  ZxEmbed *embed = calloc(1, sizeof *embed);
  if (!embed) {
    fail(error, error_capacity, "out of memory");
    return NULL;
  }
  embed->display = config->display;
  embed->parent = config->parent;
  embed->pipe_fd = -1;
  embed->mapped = 1;
  /* A killed runner cannot remove its handshake from the surviving container.
   * Start with no window so a restart waits for this child's publication. */
  XErrorHandler previous = XSetErrorHandler(embed_xerror);
  XDeleteProperty(embed->display, embed->parent,
                  XInternAtom(embed->display, EMBED_WINDOW_PROPERTY, False));
  XSync(embed->display, False);
  XSetErrorHandler(previous);
  char **environment = embed_environment(embed, config);
  if (!environment) {
    fail(error, error_capacity, "out of memory");
    free(embed);
    return NULL;
  }
  int fds[2];
  if (pipe(fds)) {
    fail(error, error_capacity, "cannot create the error pipe");
    free(environment);
    free(embed->environment_entry);
    free(embed);
    return NULL;
  }
  embed->pid = fork();
  if (embed->pid < 0) {
    fail(error, error_capacity, "cannot start the runner process");
    close(fds[0]);
    close(fds[1]);
    free(environment);
    free(embed->environment_entry);
    free(embed);
    return NULL;
  }
  if (!embed->pid) {
    dup2(fds[1], STDERR_FILENO);
    int devnull = open("/dev/null", O_RDONLY);
    if (devnull >= 0) {
      dup2(devnull, STDIN_FILENO);
      close(devnull);
    }
    close(fds[0]);
    close(fds[1]);
    execvpe(config->argv[0], (char *const *)config->argv, environment);
    dprintf(STDERR_FILENO, "cannot start %s: %s\n", config->argv[0], strerror(errno));
    _exit(127);
  }
  close(fds[1]);
  free(environment);
  fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
  fcntl(fds[0], F_SETFD, fcntl(fds[0], F_GETFD) | FD_CLOEXEC);
  embed->pipe_fd = fds[0];
  return embed;
}

void zx_embed_tick(ZxEmbed *embed) {
  if (!embed) {
    return;
  }
  embed_drain(embed);
  if (embed->state == ZX_EMBED_PENDING) {
    embed_handshake(embed);
  }
  embed_reap(embed);
  if (embed->stopping &&
      (embed->state == ZX_EMBED_PENDING || embed->state == ZX_EMBED_READY)) {
    if (monotonic_time() - embed->stopped_at > STOP_GRACE_SECONDS) {
      kill(embed->pid, SIGKILL);
    }
  }
}

ZxEmbedState zx_embed_state(const ZxEmbed *embed) {
  return embed ? embed->state : ZX_EMBED_FAILED;
}

Window zx_embed_window(const ZxEmbed *embed) {
  return embed ? embed->window : None;
}

int zx_embed_exit_status(const ZxEmbed *embed) {
  return embed ? embed->status : -1;
}

const char *zx_embed_error(const ZxEmbed *embed) {
  return embed ? embed->tail : "";
}

void zx_embed_rect(ZxEmbed *embed, int x, int y, int width, int height) {
  if (!embed || width <= 0 || height <= 0 ||
      (embed->have_rect && embed->rect_x == x && embed->rect_y == y &&
       embed->rect_width == width && embed->rect_height == height)) {
    return;
  }
  embed->have_rect = 1;
  embed->rect_x = x;
  embed->rect_y = y;
  embed->rect_width = width;
  embed->rect_height = height;
  if (embed->state == ZX_EMBED_READY) {
    embed_apply(embed);
  }
}

void zx_embed_show(ZxEmbed *embed) {
  if (!embed || embed->mapped) {
    return;
  }
  embed->mapped = 1;
  if (embed->state == ZX_EMBED_READY) {
    embed_apply(embed);
  }
}

void zx_embed_hide(ZxEmbed *embed) {
  if (!embed || !embed->mapped) {
    return;
  }
  embed->mapped = 0;
  if (embed->state == ZX_EMBED_READY) {
    embed_apply(embed);
  }
}

void zx_embed_focus(ZxEmbed *embed) {
  if (!embed || embed->state != ZX_EMBED_READY) {
    return;
  }
  XErrorHandler previous = XSetErrorHandler(embed_xerror);
  XSetInputFocus(embed->display, embed->window, RevertToParent, CurrentTime);
  XSync(embed->display, False);
  XSetErrorHandler(previous);
}

void zx_embed_stop(ZxEmbed *embed) {
  if (!embed || embed->stopping ||
      (embed->state != ZX_EMBED_PENDING && embed->state != ZX_EMBED_READY)) {
    return;
  }
  embed->stopping = 1;
  embed->stopped_at = monotonic_time();
  kill(embed->pid, SIGTERM);
}

void zx_embed_free(ZxEmbed *embed) {
  if (!embed) {
    return;
  }
  if (embed->state == ZX_EMBED_PENDING || embed->state == ZX_EMBED_READY) {
    zx_embed_stop(embed);
    for (;;) {
      zx_embed_tick(embed);
      if (embed->state == ZX_EMBED_EXITED || embed->state == ZX_EMBED_FAILED) {
        break;
      }
      usleep(10000);
    }
  }
  embed_close_pipe(embed);
  XErrorHandler previous = XSetErrorHandler(embed_xerror);
  XDeleteProperty(embed->display, embed->parent,
                  XInternAtom(embed->display, EMBED_WINDOW_PROPERTY, False));
  XSync(embed->display, False);
  XSetErrorHandler(previous);
  free(embed->environment_entry);
  free(embed);
}
