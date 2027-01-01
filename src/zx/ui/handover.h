/* One window for each app on a desktop.
 *
 * A program that starts asks the one of the same app that already runs. The same build
 * only comes to the front. A newer build gets the state and the place of the window;
 * the old one waits behind it and ends once the new window shows. If the new program
 * ends before that, the old one goes on as if nothing had happened.
 *
 * An app gives its state with window.handOver and reads it with window.handedOver.
 * Without that, the old window closes as with its close button, and stays if the app
 * refuses. <window severalWindows> keeps every window apart. */
#ifndef ZIRAN_UI_HANDOVER_H
#define ZIRAN_UI_HANDOVER_H

#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_EMBEDDED_VIEW)
#define ZX_UI_HANDS_OVER
#include "../sha256.h"
#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>

enum {
  HANDOVER_LIMIT = 16 * 1024 * 1024,
  HANDOVER_BUILD = 160,
  /* A program that still starts answers after its first frame. */
  HANDOVER_ANSWER_MS = 20000,
  HANDOVER_START_MS = 60000
};

/* Answers of the running program. */
enum { HANDOVER_RAISED = 'R', HANDOVER_APART = 'A', HANDOVER_STATE = 'S' };

static struct {
  ZxRuntime *runtime;
  ZxValue held[2]; /* the function that gives the state, and the state taken over */
  ZxRoots root;
  int listener, successor_of; /* sockets, or -1 */
  int placed, x, y, width, height, maximized, fullscreen;
} handover = {.listener = -1, .successor_of = -1};

static socklen_t handover_address(const char *id, struct sockaddr_un *address) {
  const char *display = getenv("DISPLAY"), *data = getenv("XDG_DATA_HOME");
  const char *space = getenv("ZX_NAMESPACE_ROOT"), *home = getenv("HOME");
  if (!display || !*display) {
    return 0;
  }
  /* ":0.0" names the default screen of ":0". */
  size_t length = strlen(display);
  if (length > 2 && !strcmp(display + length - 2, ".0")) {
    length -= 2;
  }
  /* Programs with other data are other installations of the app. */
  char text[8192];
  int width = snprintf(text, sizeof text, "%.*s\n%s\n%s\n%s", (int)length, display, id,
                       data && *data ? data
                       : home        ? home
                                     : "",
                       space ? space : "");
  if (width < 0 || (size_t)width >= sizeof text) {
    return 0;
  }
  char key[65];
  zx_sha256_hex(text, (size_t)width, key);
  memset(address, 0, sizeof *address);
  address->sun_family = AF_UNIX;
  width = snprintf(address->sun_path + 1, sizeof address->sun_path - 1,
                   "ziran-window-%lu-%s", (unsigned long)geteuid(), key);
  return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + (size_t)width);
}

/* The program and the host that runs it. An updated file is another build. */
static void handover_build(const ZxRuntime *r, char out[HANDOVER_BUILD]) {
  struct stat file = {0};
  stat("/proc/self/exe", &file);
  char image[65] = "";
  if (r->program.mapped && r->program.mapped_size) {
    zx_sha256_hex((const char *)r->program.mapped, r->program.mapped_size, image);
  }
  snprintf(out, HANDOVER_BUILD, "%llx:%llx:%llx:%s", (unsigned long long)file.st_dev,
           (unsigned long long)file.st_ino,
           (unsigned long long)file.st_mtim.tv_sec * 1000000000ULL +
               (unsigned long long)file.st_mtim.tv_nsec,
           image);
}

static int handover_same_user(int fd) {
  struct ucred peer;
  socklen_t size = sizeof peer;
  return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) &&
         size == sizeof peer && peer.uid == geteuid();
}

/* Moves SIZE bytes before the DEADLINE on the frame clock. */
static int handover_move(int fd, void *data, size_t size, int writing,
                         double deadline) {
  char *bytes = data;
  while (size) {
    double left = deadline - zx_frame_clock();
    struct pollfd end = {.fd = fd, .events = writing ? POLLOUT : POLLIN};
    int ready = left > 0 ? poll(&end, 1, (int)ceil(left)) : 0;
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    if (ready <= 0) {
      return 0;
    }
    ssize_t moved = writing ? send(fd, bytes, size, MSG_NOSIGNAL | MSG_DONTWAIT)
                            : recv(fd, bytes, size, MSG_DONTWAIT);
    if (moved > 0) {
      bytes += moved;
      size -= (size_t)moved;
    } else if (!moved || (errno != EAGAIN && errno != EINTR)) {
      return 0;
    }
  }
  return 1;
}

static int handover_send(int fd, const char *text, size_t length, double deadline) {
  uint32_t size = (uint32_t)length;
  return length <= HANDOVER_LIMIT &&
         handover_move(fd, &size, sizeof size, 1, deadline) &&
         handover_move(fd, (void *)text, length, 1, deadline);
}

static char *handover_receive(int fd, size_t *length, double deadline) {
  uint32_t size;
  if (!handover_move(fd, &size, sizeof size, 0, deadline) || size > HANDOVER_LIMIT) {
    return NULL;
  }
  char *text = malloc((size_t)size + 1);
  if (!text || !handover_move(fd, text, size, 0, deadline)) {
    free(text);
    return NULL;
  }
  text[size] = 0;
  *length = size;
  return text;
}

static void handover_listen(const char *id) {
  struct sockaddr_un address;
  socklen_t width = handover_address(id, &address);
  int fd = width ? socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0) : -1;
  if (fd >= 0 && (bind(fd, (struct sockaddr *)&address, width) || listen(fd, 4))) {
    close(fd);
    fd = -1;
  }
  handover.listener = fd;
}

static double handover_number(ZxRuntime *r, ZxValue object, const char *name) {
  ZxValue value = zx_get(r, object, zx_utf8(r, name));
  return value.type == ZX_NUMBER ? value.number : 0;
}

static void handover_take(ZxRuntime *r, const char *text, size_t length) {
  ZxValue source = zx_utf8_bytes(r, text, length);
  ZiranJsonHostResult parsed = ziran_json_host_read(r, source);
  if (parsed.error || parsed.value.type != ZX_OBJECT) {
    return;
  }
  handover.held[1] = parsed.value;
  ZxValue window = zx_get(r, parsed.value, zx_utf8(r, "window"));
  if (window.type == ZX_OBJECT) {
    handover.placed = handover_number(r, window, "placed") != 0;
    handover.x = (int)handover_number(r, window, "x");
    handover.y = (int)handover_number(r, window, "y");
    handover.width = (int)handover_number(r, window, "width");
    handover.height = (int)handover_number(r, window, "height");
    handover.maximized = handover_number(r, window, "maximized") != 0;
    handover.fullscreen = handover_number(r, window, "fullscreen") != 0;
  }
  handover.held[1] = zx_get(r, parsed.value, zx_utf8(r, "state"));
}

/* The number of arguments of the app itself. They name what this launch has to open. A
 * runner takes options and the image first. */
static int handover_arguments(void) {
  FILE *file = fopen("/proc/self/cmdline", "re");
  char *word = NULL;
  size_t room = 0;
  int count = 0, first = 1, value = 0;
  while (file && getdelim(&word, &room, 0, file) > 0) {
    size_t length = strlen(word);
    if (first) {
      first = 0;
    } else if (value) {
      value = 0;
    } else if (!count &&
               (!strcmp(word, "--config") || !strcmp(word, "--embed-parent"))) {
      value = 1;
    } else if (length > 3 && !strcmp(word + length - 3, ".zx")) {
      count = 0;
    } else {
      count++;
    }
  }
  free(word);
  if (file) {
    fclose(file);
  }
  return count;
}

static void handover_prepare(ZxRuntime *r) {
  if (handover.runtime == r) {
    return;
  }
  handover.runtime = r;
  handover.held[0] = handover.held[1] = zx_void();
  handover.root = (ZxRoots){r->roots, handover.held, 2};
  r->roots = &handover.root;
}

/* Runs before the program, so that it reads what the old one has saved. Does not return
 * when the running window only had to come to the front. */
void zx_ui_take_over(ZxRuntime *r) {
  handover_prepare(r);
  const char *several = getenv("ZIRAN_SEVERAL_WINDOWS"), *parent;
  parent = getenv("ZIRAN_EMBED_PARENT");
  const char *id = platform_app_id();
  if (!id || (several && !strcmp(several, "1")) || (parent && *parent)) {
    return;
  }
  const char *startup = getenv("DESKTOP_STARTUP_ID");
  double deadline = zx_frame_clock() + HANDOVER_ANSWER_MS;
  struct sockaddr_un address;
  socklen_t width = handover_address(id, &address);
  while (width && zx_frame_clock() < deadline) {
    handover_listen(id);
    if (handover.listener >= 0) {
      return;
    }
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
      return;
    }
    if (connect(fd, (struct sockaddr *)&address, width) || !handover_same_user(fd)) {
      /* It ended just now. */
      close(fd);
      usleep(20000);
      continue;
    }
    char build[HANDOVER_BUILD], request[HANDOVER_BUILD + 1200], answer = 0;
    handover_build(r, build);
    int size = snprintf(request, sizeof request, "%s\n%d\n%.1000s", build,
                        handover_arguments(), startup ? startup : "");
    size_t length = 0;
    if (!handover_send(fd, request, (size_t)size, deadline) ||
        !handover_move(fd, &answer, 1, 0, deadline)) {
      close(fd);
      usleep(20000);
      continue;
    }
    if (answer == HANDOVER_RAISED) {
      exit(0);
    }
    char *state =
        answer == HANDOVER_STATE ? handover_receive(fd, &length, deadline) : NULL;
    if (!state) {
      close(fd);
      return;
    }
    handover_take(r, state, length);
    free(state);
    handover.successor_of = fd;
    handover_listen(id);
    return;
  }
  fprintf(stderr, "ziran: the running window of %s does not answer\n", id);
}

/* window.handOver(save): SAVE gives the state for a newer build, as JSON data. */
static ZxValue hand_over(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n != 1 || args[0].type != ZX_FUNCTION) {
    zx_error("window.handOver requires a function that returns the state");
  }
  if (handover.runtime == r) {
    handover.held[0] = args[0];
  }
  return zx_boolean(handover.listener >= 0);
}

/* window.handedOver(): the state of the window that this one replaces. */
static ZxValue handed_over(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  return handover.runtime == r ? handover.held[1] : zx_void();
}

/* The place of the window that this one replaces. */
static void handover_window(PlatformWindowOptions *options, App *scene) {
  if (handover.successor_of < 0 || handover.width <= 0 || handover.height <= 0) {
    return;
  }
  /* A maximized window goes back to the size that the program chooses. */
  if (!handover.maximized && !handover.fullscreen) {
    scene->w = handover.width;
    scene->h = handover.height;
    options->placed = handover.placed;
    options->x = handover.x;
    options->y = handover.y;
  }
  options->maximized = handover.maximized;
  options->fullscreen = handover.fullscreen;
  options->minimized = 0;
}

/* The new window shows: the old one can go. */
static void handover_opened(void) {
  if (handover.successor_of >= 0) {
    char shown = 1;
    handover_move(handover.successor_of, &shown, 1, 1, zx_frame_clock() + 1000);
    close(handover.successor_of);
    handover.successor_of = -1;
  }
  if (handover.listener >= 0) {
    platform_wake(handover.listener, 1);
  }
}

static ZxValue handover_state(ZxRuntime *r, ZxValue state) {
  int x = 0, y = 0, known = platform_window_position(&x, &y);
  int flags = zx_ui.window_state;
  const char *names[] = {"placed", "x",         "y",         "width",
                         "height", "maximized", "fullscreen"};
  int numbers[] = {known,
                   x,
                   y,
                   zx_ui.viewport_w,
                   zx_ui.viewport_h,
                   (flags & PlatformStateMaximized) != 0,
                   (flags & PlatformStateFullscreen) != 0};
  ZxValue live[3] = {state, zx_object(r, NULL, NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    zx_set(r, live[1], zx_utf8(r, names[i]), zx_number(numbers[i]));
  }
  live[2] = zx_object(r, NULL, NULL, 0);
  zx_set(r, live[2], zx_utf8(r, "window"), live[1]);
  zx_set(r, live[2], zx_utf8(r, "state"), live[0]);
  ZiranJsonHostResult encoded = ziran_json_host_write(r, live[2]);
  if (encoded.error) {
    zx_error("window.handOver state is not JSON data: %s", encoded.error);
  }
  r->roots = roots.parent;
  return encoded.value;
}

/* Gives the window to a newer build and waits for it. Returns whether this program
 * ends. */
static int handover_give(ZxRuntime *r, int fd) {
  ZxValue state = zx_void();
  if (handover.held[0].type == ZX_FUNCTION) {
    state = zx_call(r, handover.held[0], NULL, 0);
  } else {
    zx_ui.close_requested = 1;
    if (!close_requested()) {
      char apart = HANDOVER_APART;
      handover_move(fd, &apart, 1, 1, zx_frame_clock() + 1000);
      return 0;
    }
  }
  ZxValue text = handover_state(r, state);
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, text, &length);
  /* Apps save when their window leaves the front. */
  if (r->window_state) {
    r->window_state(r, "background");
  }
  if (r->flush_services) {
    r->flush_services(r);
  }
  platform_wake(handover.listener, 0);
  close(handover.listener);
  handover.listener = -1;
  char answer = HANDOVER_STATE, shown = 0;
  int ends = handover_move(fd, &answer, 1, 1, zx_frame_clock() + 1000) &&
             handover_send(fd, bytes, length, zx_frame_clock() + 5000) &&
             handover_move(fd, &shown, 1, 0, zx_frame_clock() + HANDOVER_START_MS);
  free(bytes);
  if (!ends) {
    /* The newer build did not start. */
    zx_ui.close_accepted = 0;
    handover_listen(platform_app_id());
    if (handover.listener >= 0) {
      platform_wake(handover.listener, 1);
    }
    if (r->window_state) {
      r->window_state(r, "active");
    }
  }
  return ends;
}

/* Answers one program of the same app. Returns whether this one ends. */
static int handover_answer(ZxRuntime *r, int fd) {
  size_t length;
  char *request = handover_same_user(fd)
                      ? handover_receive(fd, &length, zx_frame_clock() + 1000)
                      : NULL;
  char *arguments = request ? strchr(request, '\n') : NULL;
  char *startup = arguments ? strchr(arguments + 1, '\n') : NULL;
  int ends = 0;
  if (startup) {
    *arguments++ = 0;
    *startup++ = 0;
    char build[HANDOVER_BUILD], answer = HANDOVER_APART;
    handover_build(r, build);
    int opens = atoi(arguments) > 0;
    if (zx_ui.several_windows || (opens && handover.held[0].type != ZX_FUNCTION)) {
      handover_move(fd, &answer, 1, 1, zx_frame_clock() + 1000);
    } else if (!opens && !strcmp(build, request)) {
      if (*startup) {
        char action[1100];
        snprintf(action, sizeof action, "started %s", startup);
        platform_window_control(action);
      }
      platform_window_visible(1);
      answer = HANDOVER_RAISED;
      handover_move(fd, &answer, 1, 1, zx_frame_clock() + 1000);
    } else {
      ends = handover_give(r, fd);
    }
  }
  free(request);
  return ends;
}

/* Answers the programs of the same app that start. Returns whether this one ends. */
static int handover_poll(ZxRuntime *r) {
  int ends = 0;
  while (!ends && handover.listener >= 0) {
    int fd = accept4(handover.listener, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (fd < 0) {
      break;
    }
    ends = handover_answer(r, fd);
    close(fd);
  }
  return ends;
}

static void handover_close(void) {
  if (handover.listener >= 0) {
    close(handover.listener);
    handover.listener = -1;
  }
}
#else
void zx_ui_take_over(ZxRuntime *r) {
  (void)r;
}

static ZxValue hand_over(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(0);
}

static ZxValue handed_over(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_void();
}
#endif
#endif
