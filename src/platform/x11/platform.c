#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>
#include <glib.h>
#include <errno.h>
#include <locale.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <poll.h>
#include <pthread.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"
#include "appearance.h"
#include "access.h"
#include "icon.h"
#include "clipboard.h"
#include "text.h"
#include "gpu_capture.h"
#include "gpu_view.h"
#include "scale.h"
#include "../dpi.h"
#include "../../zx/ui.h"
#include "../../runtime/threading.h"
#include "../../ui/text_layout.h"
#include <math.h>
#include "../../ui/text_input.h"

#include <X11/cursorfont.h>
#define MAX_FONTS 64
#define MAX_COLORS 256

typedef struct {
  unsigned long rgb;
  unsigned long pixel;
} ColorEntry;

typedef struct {
  X11TextFont *font;
  int stack;
  float size;
  int weight, italic;
  uint64_t used;
} FontEntry;

static PlatformWindowOptions window_options = {.decorated = 1};

/* Embedded runners live inside a host window: ZIRAN_EMBED_PARENT names the
 * host container. The runner opens undecorated, reparents into it, fills
 * it and exits when the container dies; the host reads the runner window
 * from the _ZIRAN_EMBED_WINDOW property for focus, geometry and hide. */
static Window embed_parent = None;

/* After the container dies the teardown touches dead drawables; those
 * expected errors stay silent instead of flooding the embed error tail. */
static int embed_quiet = 0;

void platform_window_options(const PlatformWindowOptions *options) {
  window_options = *options;
}

static struct {
  Display *d;
  Window win, picture;
  char *identity;
  int picture_drag, grab_x, grab_y, origin_x, origin_y;
  XIM im;
  XIC ic;
  unsigned modifiers;
  Cursor cursors[6];
  int cursor;
  char *committed_text;
  int committed_capacity;
  Atom wm_delete, wm_state, wm_hidden, wm_wide, wm_tall, wm_full, wm_above;
  int unmapped, focused, urgent;
  int state; /* PlatformState bits, kept while the window is hidden. */
  Colormap cmap;
  Visual *visual;
  int translucent;      /* The window has an alpha channel of its own. */
  int w, h;             /* layout units */
  int pixel_w, pixel_h; /* the same window on the display */
  unsigned dpi;         /* 96 is a scale of 100 % */
  char *title;
  unsigned long background;
  ColorEntry colors[MAX_COLORS];
  int ncolors;
} x11;

static struct {
  FontEntry fonts[MAX_FONTS];
  uint64_t font_clock;
  int nfontstacks;
  int fontstack_len[64];
  char fontstacks[64][8][64];
  X11GpuView *gpu, *picture;
  AppClip picture_box;
  GpuCapture picture_capture;
  int opened, cursor, w, h;
  unsigned dpi; /* of the last size that the UI took */
  unsigned long background;
  char *title, *input, *paste;
  int icon_resource;
  unsigned modifiers;
  double event_time;
} app;

static _Noreturn void die_x11(const char *fmt, ...);

enum {
  EVENT_SLOTS = 256,
  PlatformPictureExpose = PlatformFirstPrivate,
  PlatformPictureInput = PlatformFirstPrivate << 1,
  PlatformWindowFocus = PlatformFirstPrivate << 2
};

typedef struct {
  int mask, x, y;
  unsigned modifiers;
  unsigned long keysym;
  char *text;
  double time;
  unsigned dpi; /* with the window's pixels, or 0 when they stay as they are */
  int pixel_w, pixel_h;
} EventRecord;

typedef struct XCommand {
  void (*run)(void *);
  void *payload;
  int owned, done;
  struct XCommand *next;
} XCommand;

static struct {
  pthread_t thread;
  int started, stop, commands_fd, events_fd;
  pthread_mutex_t lock;
  pthread_cond_t finished;
  XCommand *head, *tail;
  EventRecord events[EVENT_SLOTS];
  int first, count;
  X11GpuView *gpu;
  int hidden;
} pump = {.lock = PTHREAD_MUTEX_INITIALIZER,
          .finished = PTHREAD_COND_INITIALIZER,
          .commands_fd = -1,
          .events_fd = -1};

static __thread int x_thread;

static void notify(int descriptor) {
  uint64_t one = 1;
  while (write(descriptor, &one, sizeof one) < 0 && errno == EINTR) {
  }
}

static void drain(int descriptor) {
  uint64_t count;
  while (read(descriptor, &count, sizeof count) < 0 && errno == EINTR) {
  }
}

static void enqueue(XCommand *command) {
  pthread_mutex_lock(&pump.lock);
  if (pump.tail) {
    pump.tail->next = command;
  } else {
    pump.head = command;
  }
  pump.tail = command;
  pthread_mutex_unlock(&pump.lock);
  notify(pump.commands_fd);
}

void x11_call(void (*run)(void *), void *payload) {
  if (!pump.started || x_thread) {
    run(payload);
    return;
  }
  XCommand command = {.run = run, .payload = payload};
  enqueue(&command);
  pthread_mutex_lock(&pump.lock);
  while (!command.done) {
    pthread_cond_wait(&pump.finished, &pump.lock);
  }
  pthread_mutex_unlock(&pump.lock);
}

static void post(void (*run)(void *), void *payload) {
  if (!pump.started) {
    run(payload);
    return;
  }
  XCommand *command = malloc(sizeof *command);
  if (!command) {
    die_x11("out of memory");
  }
  *command = (XCommand){.run = run, .payload = payload, .owned = 1};
  enqueue(command);
}

static void run_commands(void) {
  for (;;) {
    pthread_mutex_lock(&pump.lock);
    XCommand *command = pump.head;
    if (command) {
      pump.head = command->next;
      if (!pump.head) {
        pump.tail = NULL;
      }
    }
    pthread_mutex_unlock(&pump.lock);
    if (!command) {
      return;
    }
    command->run(command->payload);
    if (command->owned) {
      free(command);
      continue;
    }
    pthread_mutex_lock(&pump.lock);
    command->done = 1;
    pthread_cond_broadcast(&pump.finished);
    pthread_mutex_unlock(&pump.lock);
  }
}

static int event_room(void) {
  pthread_mutex_lock(&pump.lock);
  int room = pump.count < EVENT_SLOTS;
  pthread_mutex_unlock(&pump.lock);
  return room;
}

static void queue(EventRecord event) {
  char *copy = event.text ? strdup(event.text) : NULL;
  if (event.text && !copy) {
    die_x11("out of memory");
  }
  pthread_mutex_lock(&pump.lock);
  EventRecord *last =
      pump.count ? &pump.events[(pump.first + pump.count - 1) % EVENT_SLOTS] : NULL;
  if ((event.mask & PlatformMove) && last && last->mask == event.mask) {
    last->x = event.x;
    last->y = event.y;
    last->modifiers = x11.modifiers;
  } else {
    event.modifiers = x11.modifiers;
    event.text = copy;
    event.time = zx_executor_clock();
    pump.events[(pump.first + pump.count++) % EVENT_SLOTS] = event;
    copy = NULL;
  }
  pthread_mutex_unlock(&pump.lock);
  free(copy);
  notify(pump.events_fd);
}

static void emit(int mask, int x, int y, unsigned long keysym, const char *text) {
  queue((EventRecord){
      .mask = mask, .x = x, .y = y, .keysym = keysym, .text = (char *)text});
}

/* The pointer's place arrives in device pixels. */
static void emit_at(int mask, int x, int y) {
  emit(mask, dpi_point(x, x11.dpi), dpi_point(y, x11.dpi), 0, NULL);
}

/* The UI hears its size in layout units and takes the pixels to draw with them. */
static void emit_size(int width, int height) {
  x11.pixel_w = width;
  x11.pixel_h = height;
  x11.w = dpi_units(width, x11.dpi);
  x11.h = dpi_units(height, x11.dpi);
  queue((EventRecord){.mask = PlatformResize,
                      .x = x11.w,
                      .y = x11.h,
                      .dpi = x11.dpi,
                      .pixel_w = width,
                      .pixel_h = height});
}

static int pop(EventRecord *record) {
  pthread_mutex_lock(&pump.lock);
  int full = pump.count == EVENT_SLOTS, found = pump.count > 0;
  if (found) {
    *record = pump.events[pump.first];
    pump.first = (pump.first + 1) % EVENT_SLOTS;
    pump.count--;
  }
  pthread_mutex_unlock(&pump.lock);
  if (found && full) {
    notify(pump.commands_fd);
  }
  return found;
}

enum { StateHidden = 1, StateWide = 2, StateTall = 4, StateFull = 8 };

static int window_states(void) {
  Atom type;
  int format, found = 0;
  unsigned long count = 0, rest;
  unsigned char *data = NULL;
  if (XGetWindowProperty(x11.d, x11.win, x11.wm_state, 0, 64, False, XA_ATOM, &type,
                         &format, &count, &rest, &data) != Success) {
    return 0;
  }
  for (unsigned long i = 0; type == XA_ATOM && format == 32 && i < count; i++) {
    Atom state = ((Atom *)data)[i];
    if (state == x11.wm_hidden) {
      found |= StateHidden;
    }
    if (state == x11.wm_wide) {
      found |= StateWide;
    }
    if (state == x11.wm_tall) {
      found |= StateTall;
    }
    if (state == x11.wm_full) {
      found |= StateFull;
    }
  }
  if (data) {
    XFree(data);
  }
  return found;
}

/* The app keeps running while its window is hidden, but draws nothing. A minimized
 * window can stay mapped under a compositing window manager. */
static void update_hidden(void) {
  int states = window_states();
  int hidden = x11.unmapped || (states & StateHidden);
  int state = x11.state & ~PlatformStateFocused;
  if (!hidden) {
    int wide = (states & (StateWide | StateTall)) == (StateWide | StateTall);
    state = (wide ? PlatformStateMaximized : 0) |
            (states & StateFull ? PlatformStateFullscreen : 0);
  }
  state |= x11.focused ? PlatformStateFocused : 0;
  if (state != x11.state) {
    x11.state = state;
    emit(PlatformWindowState, state, 0, 0, NULL);
  }
  pthread_mutex_lock(&pump.lock);
  int changed = pump.hidden != hidden;
  pump.hidden = hidden;
  pthread_mutex_unlock(&pump.lock);
  if (changed) {
    emit(PlatformVisibility | (hidden ? 0 : PlatformExpose), hidden, 0, 0, NULL);
  }
}

static void present(void) {
  pthread_mutex_lock(&pump.lock);
  if (pump.gpu) {
    x11_gpu_view_present(pump.gpu);
  }
  pthread_mutex_unlock(&pump.lock);
}

typedef struct {
  int *x, *y, *width, *height, result;
} BoundsQuery;

static int monitor_bounds(int *x, int *y, int *width, int *height) {
  Display *display = x11.d ? x11.d : XOpenDisplay(NULL);
  if (!display) {
    return 0;
  }
  int count = 0, major = 1, minor = 5;
  XRRMonitorInfo *monitors = NULL;
  if (XRRQueryVersion(display, &major, &minor) &&
      (major > 1 || (major == 1 && minor >= 5))) {
    monitors = XRRGetMonitors(display, DefaultRootWindow(display), True, &count);
  }
  int point_x = 0, point_y = 0, located;
  /* A hidden window opens where the user points. */
  if (x11.d && x11.win && !x11.unmapped) {
    Window child;
    located = XTranslateCoordinates(display, x11.win, DefaultRootWindow(display),
                                    x11.pixel_w / 2, x11.pixel_h / 2, &point_x,
                                    &point_y, &child);
  } else {
    Window root, child;
    int local_x, local_y;
    unsigned mask;
    located = XQueryPointer(display, DefaultRootWindow(display), &root, &child,
                            &point_x, &point_y, &local_x, &local_y, &mask);
  }
  int selected = -1;
  for (int i = 0; located && i < count; i++) {
    if (point_x >= monitors[i].x && point_x < monitors[i].x + monitors[i].width &&
        point_y >= monitors[i].y && point_y < monitors[i].y + monitors[i].height) {
      selected = i;
      break;
    }
  }
  if (selected >= 0) {
    unsigned dpi = x11.d ? x11.dpi : scale_read(display, 0);
    *x = dpi_place_units(monitors[selected].x, dpi);
    *y = dpi_place_units(monitors[selected].y, dpi);
    *width = dpi_place_units(monitors[selected].width, dpi);
    *height = dpi_place_units(monitors[selected].height, dpi);
  }
  if (monitors) {
    XRRFreeMonitors(monitors);
  }
  if (!x11.d) {
    XCloseDisplay(display);
  }
  return selected >= 0;
}

static void query_origin(void *payload) {
  int *origin = payload;
  Window child;
  XTranslateCoordinates(x11.d, x11.win, DefaultRootWindow(x11.d), 0, 0, origin,
                        origin + 1, &child);
}

void x11_access_origin(int *x, int *y) {
  int origin[2] = {0};
  x11_call(query_origin, origin);
  *x = origin[0];
  *y = origin[1];
}

static void query_bounds(void *payload) {
  BoundsQuery *query = payload;
  query->result = monitor_bounds(query->x, query->y, query->width, query->height);
}

int platform_monitor_bounds(int *x, int *y, int *width, int *height) {
  BoundsQuery query = {x, y, width, height, 0};
  x11_call(query_bounds, &query);
  return query.result;
}

static void query_scale(void *payload) {
  Display *display = x11.d ? NULL : XOpenDisplay(NULL);
  *(unsigned *)payload = x11.d ? x11.dpi : display ? scale_read(display, 0) : 96;
  if (display) {
    XCloseDisplay(display);
  }
}

double platform_display_scale(void) {
  unsigned dpi = 96;
  x11_call(query_scale, &dpi);
  return dpi / 96.;
}

typedef struct {
  int x, y, width, height;
} Bounds;

static void move_window(void *payload) {
  Bounds *bounds = payload;
  if (x11.d && x11.win && embed_parent == None) {
    XMoveResizeWindow(x11.d, x11.win, dpi_place_pixels(bounds->x, x11.dpi),
                      dpi_place_pixels(bounds->y, x11.dpi),
                      (unsigned)dpi_pixels(bounds->width, x11.dpi),
                      (unsigned)dpi_pixels(bounds->height, x11.dpi));
    XFlush(x11.d);
  }
  free(bounds);
}

int platform_window_bounds(int x, int y, int width, int height) {
  if (!app.opened) {
    return 0;
  }
  Bounds *bounds = malloc(sizeof *bounds);
  if (!bounds) {
    die_x11("out of memory");
  }
  *bounds = (Bounds){x, y, width, height};
  post(move_window, bounds);
  return 1;
}

typedef struct {
  int x, y, known;
} Position;

static void find_position(void *payload) {
  Position *position = payload;
  Window child;
  if (!x11.d || !x11.win || x11.unmapped ||
      !XTranslateCoordinates(x11.d, x11.win, DefaultRootWindow(x11.d), 0, 0,
                             &position->x, &position->y, &child)) {
    return;
  }
  position->x = dpi_place_units(position->x, x11.dpi);
  position->y = dpi_place_units(position->y, x11.dpi);
  position->known = 1;
}

int platform_window_position(int *x, int *y) {
  Position position = {0};
  if (app.opened) {
    x11_call(find_position, &position);
  }
  *x = position.x;
  *y = position.y;
  return position.known;
}

/* Compositing window managers read the opacity from the client window. */
static int window_opacity(const char *percent) {
  char *end;
  unsigned long value = strtoul(percent, &end, 10);
  if (!g_ascii_isdigit(*percent) || *end || value > 100) {
    return 0;
  }
  Atom opacity = XInternAtom(x11.d, "_NET_WM_WINDOW_OPACITY", False);
  if (value == 100) {
    XDeleteProperty(x11.d, x11.win, opacity);
    return 1;
  }
  value = (unsigned long)((double)value / 100 * 0xffffffff);
  XChangeProperty(x11.d, x11.win, opacity, XA_CARDINAL, 32, PropModeReplace,
                  (unsigned char *)&value, 1);
  return 1;
}

/* Resize the window where it is. A move would also count its frame. */
static int window_size(const char *size) {
  int width, height, end = 0;
  if (sscanf(size, "%5d %5d%n", &width, &height, &end) != 2 || size[end] || width < 1 ||
      height < 1) {
    return 0;
  }
  XResizeWindow(x11.d, x11.win, (unsigned)dpi_pixels(width, x11.dpi),
                (unsigned)dpi_pixels(height, x11.dpi));
  return 1;
}

static void window_frame(int decorated) {
  unsigned long hints[5] = {2, 0, decorated ? 1 : 0, 0, 0};
  Atom motif = XInternAtom(x11.d, "_MOTIF_WM_HINTS", False);
  XChangeProperty(x11.d, x11.win, motif, motif, 32, PropModeReplace,
                  (unsigned char *)hints, 5);
}

/* The window manager reads these before mapping. It clears them on withdrawal. */
static void initial_states(void) {
  Atom states[7];
  int count = 0;
  if (window_options.maximized) {
    states[count++] = x11.wm_tall;
    states[count++] = x11.wm_wide;
  }
  if (window_options.fullscreen) {
    states[count++] = x11.wm_full;
  }
  if (window_options.always_on_top) {
    states[count++] = x11.wm_above;
  }
  if (window_options.utility) {
    states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_STICKY", False);
    states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_SKIP_TASKBAR", False);
    states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_SKIP_PAGER", False);
  }
  XChangeProperty(x11.d, x11.win, x11.wm_state, XA_ATOM, 32, PropModeReplace,
                  (unsigned char *)states, count);
}

static int root_message(Atom type, const long words[5]) {
  XEvent event = {0};
  XClientMessageEvent *message = &event.xclient;
  message->type = ClientMessage;
  message->window = x11.win;
  message->message_type = type;
  message->format = 32;
  memcpy(message->data.l, words, 5 * sizeof *words);
  return XSendEvent(x11.d, DefaultRootWindow(x11.d), False,
                    SubstructureRedirectMask | SubstructureNotifyMask, &event);
}

/* Complete launch feedback as the startup notification specification defines it:
 * one message in parts of 20 bytes, ending in a NUL byte. */
static void finish_startup(const char *id) {
  char *quoted = g_strescape(id, NULL);
  char *text = g_strdup_printf("remove: ID=\"%s\"", quoted);
  XEvent event = {0};
  XClientMessageEvent *message = &event.xclient;
  message->type = ClientMessage;
  message->window = x11.win;
  message->message_type = XInternAtom(x11.d, "_NET_STARTUP_INFO_BEGIN", False);
  message->format = 8;
  size_t length = strlen(text) + 1;
  for (size_t at = 0; at < length; at += sizeof message->data.b) {
    memset(message->data.b, 0, sizeof message->data.b);
    memcpy(message->data.b, text + at, MIN(length - at, sizeof message->data.b));
    XSendEvent(x11.d, DefaultRootWindow(x11.d), False, PropertyChangeMask, &event);
    message->message_type = XInternAtom(x11.d, "_NET_STARTUP_INFO", False);
  }
  g_free(text);
  g_free(quoted);
}

/* The user action that started the program, for focus stealing prevention. */
static unsigned long startup_time(const char *id) {
  const char *time = id ? g_strrstr(id, "_TIME") : NULL;
  return time ? strtoul(time + 5, NULL, 10) : 0;
}

static int supports(const Atom *wanted, int count) {
  Atom type;
  int format, found = 0;
  unsigned long length = 0, left;
  unsigned char *data = NULL;
  if (XGetWindowProperty(x11.d, DefaultRootWindow(x11.d),
                         XInternAtom(x11.d, "_NET_SUPPORTED", False), 0, 4096, False,
                         XA_ATOM, &type, &format, &length, &left, &data) == Success &&
      type == XA_ATOM && format == 32) {
    for (int i = 0; i < count; i++) {
      for (unsigned long n = 0; n < length; n++) {
        if (((Atom *)data)[n] == wanted[i]) {
          found++;
          break;
        }
      }
    }
  }
  XFree(data);
  return found == count;
}

static int show_or_hide(int visible) {
  if (visible) {
    if (x11.unmapped) {
      initial_states();
    }
    XMapRaised(x11.d, x11.win);
    /* A request without a time counts as a direct user action. */
    long words[5] = {0};
    return root_message(XInternAtom(x11.d, "_NET_ACTIVE_WINDOW", False), words);
  }
  window_options.minimized = 0;
  window_options.maximized = (x11.state & PlatformStateMaximized) != 0;
  window_options.fullscreen = (x11.state & PlatformStateFullscreen) != 0;
  return XWithdrawWindow(x11.d, x11.win, DefaultScreen(x11.d));
}

/* Marks the window as waiting for the user, until it gets the focus. */
static int window_urgent(int urgent) {
  XWMHints *hints = XGetWMHints(x11.d, x11.win);
  if (!hints) {
    return 0;
  }
  hints->flags = urgent ? hints->flags | XUrgencyHint : hints->flags & ~XUrgencyHint;
  XSetWMHints(x11.d, x11.win, hints);
  XFree(hints);
  x11.urgent = urgent;
  return 1;
}

static int composited(void) {
  char name[32];
  snprintf(name, sizeof name, "_NET_WM_CM_S%d", DefaultScreen(x11.d));
  return XGetSelectionOwner(x11.d, XInternAtom(x11.d, name, False)) != None;
}

typedef struct {
  const char *action;
  int accepted;
} WindowRequest;

static void control_window(void *payload) {
  WindowRequest *request = payload;
  const char *action = request->action;
  if (!x11.d || !x11.win || embed_parent != None) {
    return;
  }
  Atom moveresize = XInternAtom(x11.d, "_NET_WM_MOVERESIZE", False);
  if (!strcmp(action, "available")) {
    Atom needed[] = {moveresize, x11.wm_wide, x11.wm_tall};
    request->accepted = supports(needed, 3);
    return;
  }
  if (!strcmp(action, "fullscreenAvailable")) {
    request->accepted = supports(&x11.wm_full, 1);
    return;
  }
  if (!strcmp(action, "transparentAvailable")) {
    request->accepted = x11.translucent && composited();
    return;
  }
  if (!strcmp(action, "minimize")) {
    request->accepted = XIconifyWindow(x11.d, x11.win, DefaultScreen(x11.d));
  } else if (!strcmp(action, "show") || !strcmp(action, "hide")) {
    request->accepted = show_or_hide(!strcmp(action, "show"));
  } else if (!strncmp(action, "started ", 8)) {
    finish_startup(action + 8);
    request->accepted = 1;
  } else if (!strncmp(action, "opacity ", 8)) {
    request->accepted = window_opacity(action + 8);
  } else if (!strncmp(action, "size ", 5)) {
    request->accepted = window_size(action + 5);
  } else if (!strcmp(action, "bell")) {
    request->accepted = XBell(x11.d, 0);
  } else if (!strcmp(action, "urgent")) {
    request->accepted = x11.focused || window_urgent(1);
  } else if (!strcmp(action, "clientFrame") || !strcmp(action, "systemFrame")) {
    window_frame(!strcmp(action, "systemFrame"));
    request->accepted = 1;
  } else {
    Atom type = x11.wm_state;
    long words[5] = {2, 0, 0, 1, 0}; /* _NET_WM_STATE_TOGGLE */
    if (!strcmp(action, "toggleMaximize")) {
      words[1] = (long)x11.wm_wide;
      words[2] = (long)x11.wm_tall;
    } else if (!strcmp(action, "toggleFullscreen")) {
      words[1] = (long)x11.wm_full;
    } else if (!strcmp(action, "keepAbove") || !strcmp(action, "keepNormal")) {
      window_options.always_on_top = words[0] = !strcmp(action, "keepAbove");
      words[1] = (long)x11.wm_above;
    } else if (!strcmp(action, "move") || !strcmp(action, "resize")) {
      Window child, parent;
      int x, y, local_x, local_y;
      unsigned int state;
      if (!XQueryPointer(x11.d, x11.win, &parent, &child, &x, &y, &local_x, &local_y,
                         &state) ||
          !(state & Button1Mask)) {
        return;
      }
      type = moveresize;
      words[0] = x;
      words[1] = y;
      words[2] = !strcmp(action, "move") ? 8 : 4; /* Move or bottom right. */
      words[3] = 1;
      words[4] = 1;
      XUngrabPointer(x11.d, CurrentTime);
    } else {
      return;
    }
    request->accepted = root_message(type, words);
  }
  XFlush(x11.d);
}

int platform_window_control(const char *action) {
  WindowRequest request = {action, 0};
  if (app.opened) {
    x11_call(control_window, &request);
  }
  return request.accepted;
}

/* Xdnd source and target share the window but own separate transfer state. */
static struct {
  Atom aware, enter, position, status, leave, drop, finished, selection;
  Atom action_copy, uri_list, types, direct_save, save_reply;
} xdnd;

static Window xdnd_source = None;
static char **drop_queue;
static int drop_count;
static int drop_capacity;

static int xdnd_hex(int c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

static void xdnd_queue_path(const char *text, size_t length) {
  if (drop_count == drop_capacity) {
    int capacity = drop_capacity ? drop_capacity * 2 : 8;
    char **grown = realloc(drop_queue, (size_t)capacity * sizeof *grown);
    if (!grown) {
      return;
    }
    drop_queue = grown;
    drop_capacity = capacity;
  }
  char *out = malloc(length + 1);
  if (!out) {
    return;
  }
  size_t at = 0;
  for (size_t i = 0; i < length; i++) {
    if (text[i] == '%' && i + 2 < length && xdnd_hex(text[i + 1]) >= 0 &&
        xdnd_hex(text[i + 2]) >= 0) {
      out[at++] = (char)(xdnd_hex(text[i + 1]) * 16 + xdnd_hex(text[i + 2]));
      i += 2;
    } else {
      out[at++] = text[i];
    }
  }
  out[at] = 0;
  drop_queue[drop_count++] = out;
}

static void xdnd_parse_uris(const char *text) {
  while (text && *text) {
    const char *end = strchr(text, '\n');
    size_t length = end ? (size_t)(end - text) : strlen(text);
    while (length && text[length - 1] == '\r') {
      length -= 1;
    }
    if (length > 7 && !strncmp(text, "file://", 7)) {
      const char *path = memchr(text + 7, '/', length - 7);
      if (path) {
        xdnd_queue_path(path, length - (size_t)(path - text));
      }
    }
    if (!end) {
      break;
    }
    text = end + 1;
  }
}

/* A typed consumer drains whole URI lists. Existing UI callers still receive
 * individual decoded paths when no file-transfer consumer subscribed. */
typedef struct {
  char *uris;
  int x, y, action;
} FileDrop;

static FileDrop batches[8];
static size_t batch_count;
static int batch_mode;
static int drop_x, drop_y, accept_uris, accept_save, drop_allowed;

/* A direct save (XdndDirectSave0): the source offers a file that does not exist yet
 * and writes it where this window says. Its drag ends when the source has replied. */
static int save_mode;

static struct {
  Window source;
  Time time;
  char *name;
  int converting;
} saving;

static struct {
  Window target;
  Time released;
  int active, waiting, accepted, pending, action;
  int x, y;
  Time time;
  long long deadline;
} drag;

void platform_file_enable_drops(void) {
  pthread_mutex_lock(&pump.lock);
  batch_mode = 1;
  pthread_mutex_unlock(&pump.lock);
}

void platform_file_enable_saves(void) {
  pthread_mutex_lock(&pump.lock);
  save_mode = 1;
  pthread_mutex_unlock(&pump.lock);
}

char *platform_file_drop_kind(int *x, int *y, int *action) {
  pthread_mutex_lock(&pump.lock);
  char *uris = NULL;
  if (batch_count) {
    FileDrop batch = batches[0];
    memmove(batches, batches + 1, --batch_count * sizeof *batches);
    *x = batch.x;
    *y = batch.y;
    *action = batch.action;
    uris = batch.uris;
  }
  pthread_mutex_unlock(&pump.lock);
  return uris;
}

char *platform_file_drop_action(int *x, int *y, int *move) {
  int action = 0;
  char *uris = platform_file_drop_kind(x, y, &action);
  *move = action == 1;
  return uris;
}

char *platform_file_drop(int *x, int *y) {
  int ignored;
  return platform_file_drop_action(x, y, &ignored);
}

static int queue_drop(const char *uris) {
  if (!batch_mode) {
    int before = drop_count;
    xdnd_parse_uris(uris);
    return drop_count > before;
  }
  if (batch_count >= sizeof batches / sizeof *batches) {
    return 0;
  }
  char *copy = strdup(uris);
  if (!copy) {
    return 0;
  }
  /* Only the window that initiated this drag can request a local move.
   * External Xdnd peers continue to negotiate copy, never source deletion. */
  int local =
      xdnd_source == x11.win && drag.target == x11.win && drag.released && !drag.active;
  batches[batch_count++] = (FileDrop){copy, drop_x, drop_y, local ? drag.action : 0};
  return 1;
}

static int store_drop(const char *uris) {
  if (!uris || !*uris || strlen(uris) > 1024 * 1024) {
    return 0;
  }
  pthread_mutex_lock(&pump.lock);
  int stored = queue_drop(uris);
  pthread_mutex_unlock(&pump.lock);
  return stored;
}

static void send_dnd(Window to, Atom type, long one, long two, long three, long four) {
  if (to == None) {
    return;
  }
  XEvent event = {0};
  XClientMessageEvent *message = &event.xclient;
  message->type = ClientMessage;
  message->display = x11.d;
  message->window = to;
  message->message_type = type;
  message->format = 32;
  message->data.l[0] = (long)x11.win;
  message->data.l[1] = one;
  message->data.l[2] = two;
  message->data.l[3] = three;
  message->data.l[4] = four;
  XSendEvent(x11.d, to, False, NoEventMask, &event);
  XFlush(x11.d);
}

static int offers(const XClientMessageEvent *message, Atom wanted) {
  if (!(message->data.l[1] & 1)) {
    for (int i = 2; i <= 4; i++) {
      if ((Atom)message->data.l[i] == wanted) {
        return 1;
      }
    }
    return 0;
  }
  Atom type;
  int format;
  unsigned long n, left;
  unsigned char *data = NULL;
  int found = 0;
  if (XGetWindowProperty(x11.d, xdnd_source, xdnd.types, 0, 1024, False, XA_ATOM, &type,
                         &format, &n, &left, &data) == Success &&
      type == XA_ATOM && format == 32 && !left) {
    for (unsigned long i = 0; i < n; i++) {
      if (((Atom *)data)[i] == wanted) {
        found = 1;
      }
    }
  }
  XFree(data);
  return found;
}

static void end_drag(int leave) {
  if (leave && drag.active) {
    send_dnd(drag.target, xdnd.leave, 0, 0, 0, 0);
  }
  memset(&drag, 0, sizeof drag);
  x11_drag_clear();
}

/* Walk the window tree under the pointer, including reparenting window managers. */
static Window drag_target(int x, int y, int *version) {
  Window root = DefaultRootWindow(x11.d), parent = root;
  for (int depth = 0; depth < 64; depth++) {
    Window child;
    int local_x, local_y;
    if (!XTranslateCoordinates(x11.d, root, parent, x, y, &local_x, &local_y, &child) ||
        child == None) {
      break;
    }
    Atom type;
    int format;
    unsigned long n, left;
    unsigned char *data = NULL;
    int supported = 0;
    if (XGetWindowProperty(x11.d, child, xdnd.aware, 0, 1, False, XA_ATOM, &type,
                           &format, &n, &left, &data) == Success &&
        type == XA_ATOM && format == 32 && n) {
      unsigned long remote = *(unsigned long *)data;
      if (remote >= 3) {
        *version = remote > 5 ? 5 : (int)remote;
        supported = 1;
      }
    }
    XFree(data);
    if (supported) {
      return child;
    }
    parent = child;
  }
  return None;
}

static long long drag_clock(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* Xdnd requires a status reply before another position for the same target.
 * Coalesce intermediate motion but always negotiate the final position. */
static void send_position(void) {
  unsigned long point =
      ((unsigned long)(unsigned short)drag.x << 16) | (unsigned short)drag.y;
  send_dnd(drag.target, xdnd.position, 0, (long)point, (long)drag.time,
           (long)xdnd.action_copy);
  drag.pending = 0;
  drag.waiting = 1;
}

static void drag_position(int x, int y, Time time) {
  int version = 0;
  Window target = drag_target(x, y, &version);
  if (target != drag.target) {
    send_dnd(drag.target, xdnd.leave, 0, 0, 0, 0);
    drag.target = target;
    drag.waiting = drag.pending = 0;
    drag.accepted = 0;
    send_dnd(target, xdnd.enter, (long)version << 24, xdnd.uri_list, 0, 0);
  }
  if (target) {
    drag.x = x;
    drag.y = y;
    drag.time = time;
    if (drag.waiting) {
      drag.pending = 1;
    } else {
      send_position();
    }
  }
}

static int begin_drag(const char *uris) {
  if (!x11.d || !x11.win || drag.active) {
    return 0;
  }
  int x, y, local_x, local_y;
  unsigned mask;
  Window root, child;
  if (!XQueryPointer(x11.d, x11.win, &root, &child, &x, &y, &local_x, &local_y,
                     &mask) ||
      !(mask & Button1Mask)) {
    return 0;
  }
  if (!x11_drag_own(uris)) {
    return 0;
  }
  memset(&drag, 0, sizeof drag);
  drag.active = 1;
  drag_position(x, y, CurrentTime);
  return 1;
}

typedef struct {
  const char *uris;
  int result;
} DragRequest;

static void request_drag(void *payload) {
  DragRequest *request = payload;
  request->result = begin_drag(request->uris);
}

int platform_file_drag(const char *uris) {
  if (!app.opened) {
    return 0;
  }
  DragRequest request = {uris, 0};
  x11_call(request_drag, &request);
  return request.result;
}

static void send_drop(void) {
  if (!drag.accepted) {
    end_drag(1);
    return;
  }
  send_dnd(drag.target, xdnd.drop, 0, (long)drag.released, 0, 0);
  drag.active = 0;
  drag.deadline = drag_clock() + 5000;
}

static int queue_save(int action) {
  int stored = 0;
  pthread_mutex_lock(&pump.lock);
  if (batch_mode && batch_count < sizeof batches / sizeof *batches) {
    char *name = strdup(saving.name);
    if (name) {
      batches[batch_count++] = (FileDrop){name, drop_x, drop_y, action};
      stored = 1;
    }
  }
  pthread_mutex_unlock(&pump.lock);
  return stored;
}

static void finish_save(int ok) {
  if (saving.source != None) {
    send_dnd(saving.source, xdnd.finished, ok, ok ? (long)xdnd.action_copy : None, 0,
             0);
  }
  free(saving.name);
  memset(&saving, 0, sizeof saving);
}

/* Ask the application for a destination. Its answer continues in save_drop. */
static int request_save(Window source, Time time) {
  finish_save(0);
  Atom type;
  int format;
  unsigned long n, left;
  unsigned char *data = NULL;
  if (XGetWindowProperty(x11.d, source, xdnd.direct_save, 0, 256, False,
                         AnyPropertyType, &type, &format, &n, &left,
                         &data) == Success &&
      format == 8 && n && n < 256 && !left && !memchr(data, 0, n) &&
      !memchr(data, '/', n) && strcmp((char *)data, ".") &&
      strcmp((char *)data, "..")) {
    saving.name = strdup((char *)data);
  }
  XFree(data);
  if (!saving.name) {
    return 0;
  }
  saving.source = source;
  saving.time = time;
  if (!queue_save(3)) {
    saving.source = None;
    finish_save(0);
    return 0;
  }
  return 1;
}

typedef struct {
  const char *uri;
  int result;
} SaveRequest;

static void save_drop(void *payload) {
  SaveRequest *request = payload;
  if (!x11.d || saving.source == None || saving.converting) {
    return;
  }
  if (!request->uri || XGetSelectionOwner(x11.d, xdnd.selection) != saving.source) {
    request->result = !request->uri;
    finish_save(0);
    return;
  }
  XChangeProperty(x11.d, saving.source, xdnd.direct_save,
                  XInternAtom(x11.d, "text/plain", False), 8, PropModeReplace,
                  (const unsigned char *)request->uri, (int)strlen(request->uri));
  XDeleteProperty(x11.d, x11.win, xdnd.save_reply);
  XConvertSelection(x11.d, xdnd.selection, xdnd.direct_save, xdnd.save_reply, x11.win,
                    saving.time);
  XFlush(x11.d);
  saving.converting = 1;
  request->result = 1;
}

/* Answer the last direct save with a file URI, or decline it with NULL. */
int platform_file_save(const char *uri) {
  SaveRequest request = {uri, 0};
  if (app.opened) {
    x11_call(save_drop, &request);
  }
  return request.result;
}

/* The source replies S after saving, or F or E when it could not. */
static int save_replied(const XSelectionEvent *reply) {
  if (reply->target != xdnd.direct_save || saving.source == None ||
      !saving.converting) {
    return 0;
  }
  Atom type;
  int format;
  unsigned long n, left;
  unsigned char *data = NULL;
  int ok =
      reply->property == xdnd.save_reply &&
      XGetWindowProperty(x11.d, x11.win, xdnd.save_reply, 0, 1, True, AnyPropertyType,
                         &type, &format, &n, &left, &data) == Success &&
      format == 8 && n && data[0] == 'S';
  XFree(data);
  int report = !ok && queue_save(4);
  finish_save(ok);
  return report;
}

static int dnd_message(const XClientMessageEvent *message) {
  Atom type = message->message_type;
  Window peer = (Window)message->data.l[0];
  if (message->format != 32 || !peer) {
    return 0;
  }
  if (type == xdnd.status && drag.active && peer == drag.target) {
    drag.accepted =
        (message->data.l[1] & 1) && (Atom)message->data.l[4] == xdnd.action_copy;
    drag.waiting = 0;
    if (drag.pending) {
      send_position();
    } else if (drag.released) {
      send_drop();
    }
  } else if (type == xdnd.finished && peer == drag.target && !drag.active) {
    end_drag(0);
  } else if (type == xdnd.enter) {
    xdnd_source = peer;
    drop_allowed = 0;
    int xdnd_version = (int)(((unsigned long)message->data.l[1] >> 24) & 255);
    accept_uris = xdnd_version >= 3 && offers(message, xdnd.uri_list);
    pthread_mutex_lock(&pump.lock);
    accept_save = save_mode;
    pthread_mutex_unlock(&pump.lock);
    accept_save = accept_save && !accept_uris && xdnd_version >= 3 &&
                  offers(message, xdnd.direct_save);
  } else if (type == xdnd.position && peer == xdnd_source) {
    int x = (short)((unsigned long)message->data.l[2] >> 16);
    int y = (short)message->data.l[2];
    Window child;
    pthread_mutex_lock(&pump.lock);
    int room = batch_count < sizeof batches / sizeof *batches;
    pthread_mutex_unlock(&pump.lock);
    drop_allowed = (accept_uris || accept_save) && room &&
                   XTranslateCoordinates(x11.d, DefaultRootWindow(x11.d), x11.win, x, y,
                                         &drop_x, &drop_y, &child);
    drop_x = dpi_point(drop_x, x11.dpi);
    drop_y = dpi_point(drop_y, x11.dpi);
    send_dnd(peer, xdnd.status, drop_allowed ? 3 : 2, 0, 0,
             drop_allowed ? (long)xdnd.action_copy : None);
  } else if (type == xdnd.leave && peer == xdnd_source) {
    xdnd_source = None;
  } else if (type == xdnd.drop && peer == xdnd_source && drop_allowed && accept_save) {
    int asked = XGetSelectionOwner(x11.d, xdnd.selection) == peer &&
                request_save(peer, (Time)message->data.l[2]);
    if (!asked) {
      send_dnd(peer, xdnd.finished, 0, None, 0, 0);
    }
    xdnd_source = None;
    return asked;
  } else if (type == xdnd.drop && peer == xdnd_source) {
    int ok = drop_allowed && XGetSelectionOwner(x11.d, xdnd.selection) == peer &&
             store_drop(x11_drag_read((Time)message->data.l[2]));
    /* XdndFinished carries the performed action in word 2, unlike XdndStatus. */
    send_dnd(peer, xdnd.finished, ok, ok ? (long)xdnd.action_copy : None, 0, 0);
    xdnd_source = None;
    return ok;
  }
  return 0;
}

static _Noreturn void die_x11(const char *fmt, ...) {
  va_list ap;

  fprintf(stderr, "x11: ");
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  x11_gpu_exit();
}

/* CSS font stacks are passed intact to the system's text layout engine. */
static X11TextFont *resolve_font(int stack, float size, int weight, int italic) {
  FontEntry *slot = &app.fonts[0];
  for (int i = 0; i < MAX_FONTS; i++) {
    FontEntry *entry = &app.fonts[i];
    if (entry->font && entry->stack == stack && entry->size == size &&
        entry->weight == weight && entry->italic == italic) {
      entry->used = ++app.font_clock;
      return entry->font;
    }
    if (entry->used < slot->used) {
      slot = entry;
    }
  }
  /* Text is measured before its window opens. */
  x11_text_display();
  char families[8 * 65 + 16] = "";
  if (stack > 0 && stack < app.nfontstacks) {
    for (int i = 0; i < app.fontstack_len[stack]; i++) {
      if (families[0] && x11_text_emoji_family(app.fontstacks[stack][i])) {
        continue;
      }
      if (families[0]) {
        strcat(families, ",");
      }
      strcat(families, app.fontstacks[stack][i]);
    }
  }
  if (!families[0]) {
    strcpy(families, "sans-serif");
  }
  if (slot->font) {
    x11_text_font_close(slot->font);
  }
  *slot = (FontEntry){.font = x11_text_font_open(families, size,
                                                 weight == 1    ? 700
                                                 : weight >= 10 ? weight * 10
                                                                : 400,
                                                 italic),
                      .stack = stack,
                      .size = size,
                      .weight = weight,
                      .italic = italic,
                      .used = ++app.font_clock};
  return slot->font;
}

static int fonts_changed(const App *a) {
  if (app.nfontstacks != a->nfontstacks) {
    return 1;
  }
  for (int i = 0; i < a->nfontstacks; i++) {
    if (app.fontstack_len[i] != a->fontstack_len[i] ||
        memcmp(app.fontstacks[i], a->fontstacks[i],
               (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i])) {
      return 1;
    }
  }
  return 0;
}

static void set_title(const char *title) {
  if (x11.title && !strcmp(x11.title, title)) {
    return;
  }
  free(x11.title);
  x11.title = strdup(title);
  if (!x11.title) {
    die_x11("out of memory");
  }
  XStoreName(x11.d, x11.win, title);
}

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  X11TextFont *f = resolve_font(font, size, weight, italic);
  return x11_text_width(f, s, strlen(s), spacing);
}

int platform_text_height(int font, float size, int weight, int italic) {
  X11TextFont *f = resolve_font(font, size, weight, italic);

  return f->ascent + f->descent;
}

PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  const X11TextFont *f = resolve_font(font, size, weight, italic);
  return (PlatformFontMetrics){f->ascent, f->above, f->below, f->gap};
}

static unsigned long channel_pixel(unsigned long mask, unsigned long value) {
  unsigned long unit = mask & (0UL - mask);
  return unit ? ((value * (mask / unit) + 127) / 255) * unit : 0;
}

/* A see-through window needs a compositing manager. Without one its alpha channel
 * would have no meaning, so the window stays opaque. */
static int choose_visual(int scr, unsigned long background) {
  XVisualInfo info;
  x11.cmap = DefaultColormap(x11.d, scr);
  x11.visual = DefaultVisual(x11.d, scr);
  x11.translucent = background == STYLE_TRANSPARENT && embed_parent == None &&
                    composited() && XMatchVisualInfo(x11.d, scr, 32, TrueColor, &info);
  if (!x11.translucent) {
    return CopyFromParent;
  }
  x11.visual = info.visual;
  x11.cmap = XCreateColormap(x11.d, RootWindow(x11.d, scr), info.visual, AllocNone);
  return info.depth;
}

static unsigned long get_pixel(unsigned long rgb) {
  if (x11.translucent) {
    return rgb == STYLE_TRANSPARENT ? 0 : 0xff000000UL | (rgb & 0xffffff);
  }
  XColor c;

  if (x11.visual->class == TrueColor) {
    return channel_pixel(x11.visual->red_mask, (rgb >> 16) & 255) |
           channel_pixel(x11.visual->green_mask, (rgb >> 8) & 255) |
           channel_pixel(x11.visual->blue_mask, rgb & 255);
  }
  rgb &= 0xffffffUL;
  for (int i = 0; i < x11.ncolors; i++) {
    if (x11.colors[i].rgb == rgb) {
      return x11.colors[i].pixel;
    }
  }
  if (x11.ncolors >= MAX_COLORS) {
    die_x11("color cache exhausted");
  }
  c.red = (unsigned short)(((rgb >> 16) & 0xFF) * 257);
  c.green = (unsigned short)(((rgb >> 8) & 0xFF) * 257);
  c.blue = (unsigned short)((rgb & 0xFF) * 257);
  c.flags = DoRed | DoGreen | DoBlue;
  if (!XAllocColor(x11.d, x11.cmap, &c)) {
    die_x11("cannot allocate color");
  }
  x11.colors[x11.ncolors].rgb = rgb;
  x11.colors[x11.ncolors].pixel = c.pixel;
  x11.ncolors++;
  return c.pixel;
}

static int on_xerror(Display *d, XErrorEvent *e) {
  char msg[128];

  if (embed_quiet) {
    return 0;
  }
  XGetErrorText(d, e->error_code, msg, sizeof msg);
  fprintf(stderr, "x11: %s (request %d.%d)\n", msg, e->request_code, e->minor_code);
  return 0;
}

typedef struct {
  int cursor, w, h;
  unsigned long background;
  char *title;
  int resize;
} WindowState;

static void apply_window(const WindowState *state) {
  if (state->cursor >= 0 && state->cursor <= CURSOR_NONE &&
      state->cursor != x11.cursor) {
    static const unsigned shapes[] = {XC_left_ptr, XC_hand2, XC_xterm,
                                      XC_sb_h_double_arrow, XC_X_cursor};
    if (!x11.cursors[state->cursor]) {
      if (state->cursor == CURSOR_NONE) {
        char empty = 0;
        Pixmap bitmap = XCreateBitmapFromData(x11.d, x11.win, &empty, 1, 1);
        XColor color = {0};
        x11.cursors[state->cursor] =
            XCreatePixmapCursor(x11.d, bitmap, bitmap, &color, &color, 0, 0);
        XFreePixmap(x11.d, bitmap);
      } else {
        x11.cursors[state->cursor] = XCreateFontCursor(x11.d, shapes[state->cursor]);
      }
    }
    XDefineCursor(x11.d, x11.win, x11.cursors[state->cursor]);
    x11.cursor = state->cursor;
  }
  if (state->title) {
    set_title(state->title);
  }
  if (state->resize && (state->w != x11.w || state->h != x11.h)) {
    x11.w = state->w;
    x11.h = state->h;
    x11.pixel_w = dpi_pixels(state->w, x11.dpi);
    x11.pixel_h = dpi_pixels(state->h, x11.dpi);
    if (embed_parent == None) {
      XResizeWindow(x11.d, x11.win, (unsigned)x11.pixel_w, (unsigned)x11.pixel_h);
    }
  }
  if (x11.background != state->background) {
    x11.background = state->background;
    XSetWindowBackground(x11.d, x11.win, get_pixel(state->background));
  }
}

/* A new scale keeps the window's layout and gives it other pixels. Where the desktop or
 * a host decides about the window's pixels, the layout changes instead. */
static void rescale(void) {
  unsigned dpi = scale_read(x11.d, 1);
  if (dpi == x11.dpi) {
    return;
  }
  x11.dpi = dpi;
  if (embed_parent != None || (window_states() & (StateWide | StateTall | StateFull))) {
    emit_size(x11.pixel_w, x11.pixel_h);
    return;
  }
  int width = dpi_pixels(x11.w, dpi), height = dpi_pixels(x11.h, dpi);
  XResizeWindow(x11.d, x11.win, (unsigned)width, (unsigned)height);
  emit_size(width, height);
}

static void update_window(void *payload) {
  WindowState *state = payload;
  apply_window(state);
  free(state->title);
  free(state);
}

static void release_display(void) {
  if (!x11.d) {
    return;
  }
  if (embed_parent != None) {
    XDeleteProperty(x11.d, embed_parent,
                    XInternAtom(x11.d, "_ZIRAN_EMBED_WINDOW", False));
    embed_parent = None;
  }
  end_drag(1);
  xdnd_source = None;
  x11_clipboard_close();
  free(x11.committed_text);
  free(x11.title);
  if (x11.ic) {
    XDestroyIC(x11.ic);
  }
  if (x11.im) {
    XCloseIM(x11.im);
  }
  for (int i = 0; i <= CURSOR_NONE; i++) {
    if (x11.cursors[i]) {
      XFreeCursor(x11.d, x11.cursors[i]);
    }
  }
  if (x11.win) {
    XDestroyWindow(x11.d, x11.win);
  }
  XCloseDisplay(x11.d);
  memset(&x11, 0, sizeof x11);
}

/* Xlib's own handler ends the process while the driver may be in use. */
static int lost_display(Display *display) {
  (void)display;
  die_x11("lost the connection to the display");
}

typedef struct {
  const App *app;
  int ok;
  char display[256];
  Window window;
  unsigned dpi;
} OpenRequest;

static void open_display(void *payload) {
  OpenRequest *request = payload;
  const App *a = request->app;
  XSetWindowAttributes swa;
  int scr;

  memset(&x11, 0, sizeof x11);
  if (!setlocale(LC_CTYPE, "") || !XSetLocaleModifiers("")) {
    die_x11("cannot initialize text input locale");
  }
  XSetErrorHandler(on_xerror);
  XSetIOErrorHandler(lost_display);
  x11.d = XOpenDisplay(NULL);
  if (!x11.d) {
    pump.stop = 1;
    return;
  }

  scr = DefaultScreen(x11.d);
  {
    const char *embedded = getenv("ZIRAN_EMBED_PARENT");
    if (embedded && *embedded) {
      char *end;
      unsigned long value = strtoul(embedded, &end, 0);
      if (*end || !value) {
        die_x11("invalid ZIRAN_EMBED_PARENT window");
      }
      embed_parent = (Window)value;
      window_options.decorated = 0;
    }
  }

  int depth = choose_visual(scr, a->bg);
  x11.background = a->bg;
  x11.dpi = scale_follow(x11.d);
  x11.w = a->w;
  x11.h = a->h;
  x11.pixel_w = dpi_pixels(a->w, x11.dpi);
  x11.pixel_h = dpi_pixels(a->h, x11.dpi);
  /* Keep the overlapping pixels visible until the new scene is ready. */
  swa.bit_gravity = NorthWestGravity;
  swa.background_pixel = get_pixel(a->bg);
  swa.border_pixel = 0;
  swa.colormap = x11.cmap;
  swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask |
                   ButtonReleaseMask | PointerMotionMask | EnterWindowMask |
                   LeaveWindowMask | FocusChangeMask | PropertyChangeMask;
  x11.win = XCreateWindow(
      x11.d, RootWindow(x11.d, scr), 0, 0, (unsigned)x11.pixel_w, (unsigned)x11.pixel_h,
      0, depth, InputOutput, x11.visual,
      CWBackPixel | CWBorderPixel | CWColormap | CWBitGravity | CWEventMask, &swa);
  x11.cursor = -1;
  x11.identity = g_strdup(window_options.window_class);
  window_identity(x11.d, x11.win, x11.identity);
  window_options.window_class = NULL;
  x11_clipboard_open(x11.d, x11.win);
  /* An input method is an optional system service: a missing or wedged IM
   * server must not stop the window from opening. Degrade to direct keysym
   * lookup in read_key and keep running without IME. */
  long filter_events = 0;
  x11.im = XOpenIM(x11.d, NULL, NULL, NULL);
  if (x11.im) {
    x11.ic = XCreateIC(x11.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                       XNClientWindow, x11.win, XNFocusWindow, x11.win, NULL);
    if (x11.ic && XGetICValues(x11.ic, XNFilterEvents, &filter_events, NULL)) {
      XDestroyIC(x11.ic);
      x11.ic = NULL;
      filter_events = 0;
    }
    if (!x11.ic) {
      XCloseIM(x11.im);
      x11.im = NULL;
    }
  }
  if (!x11.ic) {
    fprintf(stderr, "x11: text input method unavailable; typing without IME\n");
  }
  XSelectInput(x11.d, x11.win, swa.event_mask | filter_events);
  if (x11.ic) {
    XSetICFocus(x11.ic);
  }
  set_title(a->title);
  x11.wm_delete = XInternAtom(x11.d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(x11.d, x11.win, &x11.wm_delete, 1);
  x11.wm_state = XInternAtom(x11.d, "_NET_WM_STATE", False);
  x11.wm_hidden = XInternAtom(x11.d, "_NET_WM_STATE_HIDDEN", False);
  x11.wm_wide = XInternAtom(x11.d, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
  x11.wm_tall = XInternAtom(x11.d, "_NET_WM_STATE_MAXIMIZED_VERT", False);
  x11.wm_full = XInternAtom(x11.d, "_NET_WM_STATE_FULLSCREEN", False);
  x11.wm_above = XInternAtom(x11.d, "_NET_WM_STATE_ABOVE", False);
  {
    static const char *names[] = {"XdndAware",    "XdndEnter",     "XdndPosition",
                                  "XdndStatus",   "XdndLeave",     "XdndDrop",
                                  "XdndFinished", "XdndSelection", "XdndActionCopy",
                                  "text/uri-list"};
    Atom atoms[10];
    XInternAtoms(x11.d, (char **)names, 10, False, atoms);
    xdnd.aware = atoms[0];
    xdnd.enter = atoms[1];
    xdnd.position = atoms[2];
    xdnd.status = atoms[3];
    xdnd.leave = atoms[4];
    xdnd.drop = atoms[5];
    xdnd.finished = atoms[6];
    xdnd.selection = atoms[7];
    xdnd.action_copy = atoms[8];
    xdnd.uri_list = atoms[9];
    xdnd.types = XInternAtom(x11.d, "XdndTypeList", False);
    xdnd.direct_save = XInternAtom(x11.d, "XdndDirectSave0", False);
    xdnd.save_reply = XInternAtom(x11.d, "ZIRAN_DIRECT_SAVE", False);
    long version = 5;
    XChangeProperty(x11.d, x11.win, xdnd.aware, XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&version, 1);
  }
  {
    /* Motif decoration policy and EWMH initial state are read before mapping. */
    window_frame(window_options.decorated);
    initial_states();
    XWMHints hints = {.flags = InputHint | StateHint,
                      .input = True,
                      .initial_state =
                          window_options.minimized ? IconicState : NormalState};
    XSetWMHints(x11.d, x11.win, &hints);
    if (window_options.role) {
      XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "WM_WINDOW_ROLE", False),
                      XA_STRING, 8, PropModeReplace,
                      (unsigned char *)window_options.role,
                      (int)strlen(window_options.role));
    }
    if (window_options.startup_id) {
      XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_STARTUP_ID", False),
                      XInternAtom(x11.d, "UTF8_STRING", False), 8, PropModeReplace,
                      (unsigned char *)window_options.startup_id,
                      (int)strlen(window_options.startup_id));
      unsigned long time = startup_time(window_options.startup_id);
      if (time) {
        XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_WM_USER_TIME", False),
                        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&time, 1);
      }
    }
  }
  if (embed_parent != None) {
    Window root_return;
    int x_return, y_return;
    unsigned width, height, border, depth;
    if (!XGetGeometry(x11.d, embed_parent, &root_return, &x_return, &y_return, &width,
                      &height, &border, &depth)) {
      fprintf(stderr, "x11: embed parent window is gone\n");
      release_display();
      pump.stop = 1;
      return;
    }
    XSelectInput(x11.d, embed_parent, StructureNotifyMask);
    XReparentWindow(x11.d, x11.win, embed_parent, 0, 0);
    XMoveResizeWindow(x11.d, x11.win, 0, 0, width, height);
    Window window = x11.win;
    XChangeProperty(x11.d, embed_parent,
                    XInternAtom(x11.d, "_ZIRAN_EMBED_WINDOW", False), XA_WINDOW, 32,
                    PropModeReplace, (unsigned char *)&window, 1);
  }
  /* Window managers and apps need the owner even when Ziran is not embedded. */
  long pid = (long)getpid();
  XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_WM_PID", False), XA_CARDINAL,
                  32, PropModeReplace, (unsigned char *)&pid, 1);
  XMapWindow(x11.d, x11.win);
  if (window_options.startup_id) {
    finish_startup(window_options.startup_id);
  }
  window_options.role = window_options.startup_id = window_options.display = NULL;
  WindowState state = {a->cursor, a->w, a->h, a->bg, (char *)a->title, 1};
  apply_window(&state);
  XSync(x11.d, False);
  snprintf(request->display, sizeof request->display, "%s", DisplayString(x11.d));
  request->window = x11.win;
  request->dpi = x11.dpi;
  request->ok = 1;
}

static void *x_main(void *unused);

static void stop_pump(void) {
  pthread_join(pump.thread, NULL);
  pump.started = 0;
  EventRecord record;
  while (pop(&record)) {
    free(record.text);
  }
  close(pump.commands_fd);
  close(pump.events_fd);
  pump.commands_fd = pump.events_fd = -1;
}

void platform_use_fonts(const App *a) {
  if (fonts_changed(a)) {
    app.nfontstacks = a->nfontstacks;
    for (int i = 0; i < a->nfontstacks; i++) {
      app.fontstack_len[i] = a->fontstack_len[i];
      memcpy(app.fontstacks[i], a->fontstacks[i],
             (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i]);
    }
    text_layout_clear_cache();
    for (int i = 0; i < MAX_FONTS; i++) {
      x11_text_font_close(app.fonts[i].font);
    }
    memset(app.fonts, 0, sizeof app.fonts);
  }
}

/* The GPU view rasters a page an app prepared while nobody sees it. A failure
 * leaves the app on its own: the visit pays the work the warm draw skipped. */
static void prepared(const App *page) {
  char error[256];
  if (x11_gpu_view_warm(app.gpu, page, error, sizeof error)) {
    fprintf(stderr, "ziran: cannot warm the prepared page: %s\n", error);
  }
}

static void picture_drag(void);

static void apply_icon(AppImage image);

int platform_open(const App *a) {
  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return 0;
  }
  memset(&app, 0, sizeof app);
  pump.commands_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  pump.events_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  if (pump.commands_fd < 0 || pump.events_fd < 0) {
    die_x11("cannot create event descriptors");
  }
  if (window_options.display) {
    setenv("DISPLAY", window_options.display, 1);
  }
  /* The launch notification belongs to this window and not to its child programs. */
  char *startup = g_strdup(window_options.startup_id ? window_options.startup_id
                                                     : getenv("DESKTOP_STARTUP_ID"));
  unsetenv("DESKTOP_STARTUP_ID");
  window_options.startup_id = startup && *startup ? startup : NULL;
  pump.stop = pump.first = pump.count = pump.hidden = 0;
  pump.head = pump.tail = NULL;
  if (pthread_create(&pump.thread, NULL, x_main, NULL)) {
    die_x11("cannot start the X thread");
  }
  pump.started = 1;
  OpenRequest request = {.app = a};
  x11_call(open_display, &request);
  g_free(startup);
  if (!request.ok) {
    stop_pump();
    return 0;
  }
  app.opened = 1;
  app.cursor = a->cursor;
  app.w = a->w;
  app.h = a->h;
  app.dpi = request.dpi;
  x11_gpu_capture_window(app.dpi / 96.f, dpi_pixels(a->w, app.dpi),
                         dpi_pixels(a->h, app.dpi));
  app.background = a->bg;
  app.title = strdup(a->title);
  if (!app.title) {
    die_x11("out of memory");
  }
  char error[256];
  app.gpu = x11_gpu_view_open(request.display, request.window,
                              x11_gpu_capture(resolve_font), x11_gpu_render_host(),
                              x11_gpu_render_close, error, sizeof error);
  if (!app.gpu) {
    die_x11("cannot open the GPU renderer: %s", error);
  }
  zx_ui_prepared = prepared;
  zx_ui_picture_drag = picture_drag;
  pthread_mutex_lock(&pump.lock);
  pump.gpu = app.gpu;
  app_theme_text = x11_gpu_control_text;
  pthread_mutex_unlock(&pump.lock);
  apply_icon(a->window_icon);
  return 1;
}

/* Resolve provider data on the UI thread while the image handle is live.
 * The X thread owns only the decoded pixels, including after a cache eviction. */
static void update_icon(void *payload) {
  cairo_surface_t *icon = payload;
  if (icon) {
    publish_icon(x11.d, x11.win, icon);
    cairo_surface_destroy(icon);
  } else {
    XDeleteProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_WM_ICON", False));
    window_identity(x11.d, x11.win, x11.identity);
  }
  XFlush(x11.d);
}

typedef struct {
  const unsigned char *bytes;
  size_t left;
} IconReader;

static cairo_status_t read_icon(void *data, unsigned char *out, unsigned int size) {
  IconReader *reader = data;
  if (size > reader->left) {
    return CAIRO_STATUS_READ_ERROR;
  }
  memcpy(out, reader->bytes, size);
  reader->bytes += size;
  reader->left -= size;
  return CAIRO_STATUS_SUCCESS;
}

static void apply_icon(AppImage image) {
  int resource = image.load ? image.resource : 0;
  if (resource == app.icon_resource) {
    return;
  }
  cairo_surface_t *icon = NULL;
  if (resource && app_load_image(&image)) {
    if (image.mime && !strcmp(image.mime, "image/png") && image.length >= 24 &&
        image.length <= 4 * 1024 * 1024 && image.bytes &&
        !memcmp(image.bytes, "\x89PNG\r\n\032\n", 8)) {
      guint32 w, h;
      memcpy(&w, image.bytes + 16, 4);
      memcpy(&h, image.bytes + 20, 4);
      if (GUINT32_FROM_BE(w) <= 1024 && GUINT32_FROM_BE(h) <= 1024) {
        IconReader reader = {image.bytes, image.length};
        icon = cairo_image_surface_create_from_png_stream(read_icon, &reader);
        if (cairo_surface_status(icon) != CAIRO_STATUS_SUCCESS) {
          cairo_surface_destroy(icon);
          icon = NULL;
        }
      }
    }
    app_image_result(&image, icon != NULL);
  }
  if (icon || app.icon_resource) {
    post(update_icon, icon);
  }
  app.icon_resource = resource;
}

int platform_apply(const App *a) {
  apply_icon(a->window_icon);
  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return -1;
  }
  int retitle = !app.title || strcmp(app.title, a->title);
  if (a->cursor == app.cursor && !retitle && a->w == app.w && a->h == app.h &&
      a->bg == app.background) {
    return 0;
  }
  WindowState *state = malloc(sizeof *state);
  char *title = retitle ? strdup(a->title) : NULL;
  char *kept = retitle ? strdup(a->title) : NULL;
  if (!state || (retitle && (!title || !kept))) {
    die_x11("out of memory");
  }
  if (retitle) {
    free(app.title);
    app.title = kept;
  }
  /* Metadata can wait in the X thread queue while the owner resizes the
     window. Only an explicit size change may overwrite its newer geometry. */
  int resize = a->w != app.w || a->h != app.h;
  app.cursor = a->cursor;
  app.w = a->w;
  app.h = a->h;
  app.background = a->bg;
  if (resize) {
    x11_gpu_capture_window(app.dpi / 96.f, dpi_pixels(a->w, app.dpi),
                           dpi_pixels(a->h, app.dpi));
  }
  *state = (WindowState){a->cursor, a->w, a->h, a->bg, title, resize};
  post(update_window, state);
  return 0;
}

void x11_appearance_changed(void) {
  x11_gpu_controls_forget();
  x11_gpu_view_invalidate(app.gpu);
  x11_gpu_view_invalidate(app.picture);
}

/* Xlib stays on the event thread. The UI thread owns the two GPU views,
 * closing each renderer before destroying its X window. */
typedef struct {
  int width, height;
  Window window;
  char display[256];
} PictureRequest;

static void picture_window(void *payload) {
  PictureRequest *request = payload;
  Display *d = x11.d;
  if (!request) {
    XDestroyWindow(d, x11.picture);
    x11.picture = None;
    x11.picture_drag = 0;
    XFlush(d);
    return;
  }
  int w = request->width, h = request->height;
  int create = !x11.picture;
  if (create) {
    int screen = DefaultScreen(d);
    int left = DisplayWidth(d, screen) - w - 32;
    int top = DisplayHeight(d, screen) - h - 80;
    x11.picture =
        XCreateSimpleWindow(d, RootWindow(d, screen), left > 0 ? left : 0,
                            top > 0 ? top : 0, w, h, 0, 0, get_pixel(x11.background));
    Window win = x11.picture;
    XSelectInput(d, win,
                 ExposureMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | LeaveWindowMask | KeyPressMask);
    XStoreName(d, win, x11.title);
    XSetWMProtocols(d, win, &x11.wm_delete, 1);
    Atom type = XInternAtom(d, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(d, win, XInternAtom(d, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)&type, 1);
    Atom above = XInternAtom(d, "_NET_WM_STATE_ABOVE", False);
    XChangeProperty(d, win, x11.wm_state, XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&above, 1);
    long pid = getpid();
    XChangeProperty(d, win, XInternAtom(d, "_NET_WM_PID", False), XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)&pid, 1);
  }
  XSizeHints hints = {.flags = PMinSize | PMaxSize,
                      .min_width = w,
                      .max_width = w,
                      .min_height = h,
                      .max_height = h};
  XSetWMNormalHints(d, x11.picture, &hints);
  if (create) {
    XMapRaised(d, x11.picture);
  } else {
    XResizeWindow(d, x11.picture, w, h);
  }
  XSync(d, False);
  request->window = x11.picture;
  snprintf(request->display, sizeof request->display, "%s", DisplayString(d));
}

static void start_picture_drag(void *unused) {
  (void)unused;
  if (x11.picture_drag == 1) {
    x11.picture_drag = 2;
  }
}

static void picture_drag(void) {
  post(start_picture_drag, NULL);
}

static void close_picture(void) {
  if (app.picture) {
    x11_gpu_view_close(app.picture);
    app.picture = NULL;
    app.picture_box = (AppClip){0};
    x11_call(picture_window, NULL);
  }
}

static void draw_picture(const App *a) {
  AppClip box = a->picture.box;
  if (!box.w) {
    close_picture();
    return;
  }
  char error[256];
  if (box.w != app.picture_box.w || box.h != app.picture_box.h ||
      app.picture_capture.scale != app.dpi / 96.f) {
    PictureRequest request = {.width = dpi_pixels(box.w, app.dpi),
                              .height = dpi_pixels(box.h, app.dpi)};
    x11_call(picture_window, &request);
    app.picture_capture = *x11_gpu_capture(resolve_font);
    app.picture_capture.picture = 1;
    app.picture_capture.output_width = request.width;
    app.picture_capture.output_height = request.height;
    if (!app.picture) {
      app.picture =
          x11_gpu_view_open(request.display, request.window, &app.picture_capture,
                            x11_gpu_render_host(), NULL, error, sizeof error);
      if (!app.picture) {
        die_x11("cannot open the picture renderer: %s", error);
      }
    }
    x11_gpu_view_invalidate(app.picture);
  }
  app.picture_box = box;
  if (x11_gpu_view_draw(app.picture, a, 0, error, sizeof error) < 0) {
    die_x11("picture frame failed: %s", error);
  }
}

void platform_redraw(const App *a) {
  /* Under a stream of events platform_poll never gets to wait for decoded images. */
  if (x11_gpu_images_collect()) {
    x11_gpu_view_invalidate(app.gpu);
    x11_gpu_view_invalidate(app.picture);
  }
  draw_picture(a);
  pthread_mutex_lock(&pump.lock);
  int hidden = pump.hidden;
  pthread_mutex_unlock(&pump.lock);
  if (hidden) {
    return;
  }
  char error[256];
  if (x11_gpu_view_draw(app.gpu, a, 0, error, sizeof error) < 0) {
    die_x11("GPU frame failed: %s", error);
  }
}

double platform_event_time(void) {
  return app.event_time;
}

double platform_hold(int owner) {
  return app.gpu ? x11_gpu_view_hold(app.gpu, owner) : zx_executor_clock();
}

unsigned platform_modifiers(void) {
  return app.modifiers;
}

const char *platform_text_input(void) {
  return app.input ? app.input : "";
}

/* XIM runs with XIMPreeditNothing: the input method shows its own preedit
 * window and none of it reaches the shared editor. */
const char *platform_composition_text(void) {
  return "";
}

int platform_composition_caret(int *caret, int *start, int *end) {
  if (caret) {
    *caret = -1;
  }
  if (start) {
    *start = -1;
  }
  if (end) {
    *end = -1;
  }
  return 0;
}

const char *platform_clipboard_text(void) {
  return app.paste ? app.paste : "";
}

void x11_clipboard_requested(void) {
  free(app.paste);
  app.paste = NULL;
}

static void modifiers(unsigned state) {
  x11.modifiers = ((state & ShiftMask) ? PlatformShift : 0) |
                  ((state & ControlMask) ? PlatformControl : 0) |
                  ((state & Mod1Mask) ? PlatformAlt : 0);
}

static int service_listener = -1;

/* Waits for new data on the descriptors that modules added. */
static int wake_queue = -1;

void platform_poll_with(int descriptor) {
  service_listener = descriptor;
}

int platform_key_pending(void) {
  pthread_mutex_lock(&pump.lock);
  int key = pump.count && (pump.events[pump.first].mask & PlatformKey);
  pthread_mutex_unlock(&pump.lock);
  return key;
}

/* Reports new data once, as on Android. A module that reads its descriptor late
   or never therefore can't keep the loop spinning. */
int platform_wake(int descriptor, int on) {
  if (descriptor < 0) {
    return -1;
  }
  if (!on) {
    if (wake_queue >= 0) {
      epoll_ctl(wake_queue, EPOLL_CTL_DEL, descriptor, NULL);
    }
    return 0;
  }
  if (wake_queue < 0) {
    wake_queue = epoll_create1(EPOLL_CLOEXEC);
    if (wake_queue < 0) {
      return -1;
    }
  }
  struct epoll_event edge = {.events = EPOLLIN | EPOLLET};
  return epoll_ctl(wake_queue, EPOLL_CTL_ADD, descriptor, &edge) && errno != EEXIST ? -1
                                                                                    : 0;
}

static int wake_ready(void) {
  struct epoll_event ready[16];
  return epoll_wait(wake_queue, ready, 16, 0) > 0;
}

void platform_open_url(const char *url) {
  /* Give the desktop one literal argument and let GLib reap the launcher. */
  char *args[] = {"xdg-open", (char *)url, NULL};
  GError *error = NULL;
  if (!g_spawn_async(NULL, args, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error)) {
    fprintf(stderr, "x11: cannot open link: %s\n", error->message);
    g_error_free(error);
  }
}

static void raise_window(void *unused) {
  (void)unused;
  XMapRaised(x11.d, x11.win);
  XFlush(x11.d);
}

void platform_raise_window(void) {
  if (app.opened) {
    post(raise_window, NULL);
  }
}

typedef struct {
  int visible, result;
} Visibility;

static void show_window(void *payload) {
  Visibility *request = payload;
  if (!x11.d || embed_parent != None) {
    return;
  }
  request->result = show_or_hide(request->visible);
  XFlush(x11.d);
}

int platform_window_visible(int visible) {
  Visibility request = {visible, 0};
  if (app.opened) {
    x11_call(show_window, &request);
  }
  return request.result;
}

static void read_key(XEvent *e) {
  modifiers(e->xkey.state);
  KeySym symbol = NoSymbol;
  Status status;
  if (!x11.committed_text) {
    x11.committed_capacity = 256;
    x11.committed_text = malloc((size_t)x11.committed_capacity);
    if (!x11.committed_text) {
      die_x11("out of memory");
    }
  }
  int n;
  if (x11.ic) {
    n = Xutf8LookupString(x11.ic, &e->xkey, x11.committed_text,
                          x11.committed_capacity - 1, &symbol, &status);
    if (status == XBufferOverflow) {
      if (n < 0 || n == INT_MAX) {
        die_x11("invalid text input length");
      }
      x11.committed_capacity = n + 1;
      char *grown = realloc(x11.committed_text, (size_t)x11.committed_capacity);
      if (!grown) {
        die_x11("out of memory");
      }
      x11.committed_text = grown;
      n = Xutf8LookupString(x11.ic, &e->xkey, grown, x11.committed_capacity - 1,
                            &symbol, &status);
      if (status == XBufferOverflow) {
        die_x11("text input changed during lookup");
      }
    }
  } else {
    /* Without an input method the keyboard encoding still resolves plain
     * typing, so the window stays usable until an IM server returns. */
    n = XLookupString(&e->xkey, x11.committed_text, x11.committed_capacity - 1, &symbol,
                      NULL);
    if (n < 0) {
      n = 0;
    }
    status = XLookupKeySym;
  }
  x11.committed_text[n] = 0;
  if (drag.active && symbol == XK_Escape) {
    end_drag(1);
  }
  emit(PlatformKey, 0, 0, symbol, x11.committed_text);
}

/* A global shortcut grabs the keyboard without taking the focus. */
static void window_focus(const XFocusChangeEvent *event, int focused) {
  if (event->mode != NotifyGrab && event->mode != NotifyUngrab &&
      event->detail != NotifyInferior && event->detail != NotifyPointer) {
    x11.focused = focused;
    update_hidden();
  }
}

static void read_event(XEvent *e) {
  if (XFilterEvent(e, None)) {
    return;
  }
  if (x11.picture && e->xany.window == x11.picture) {
    if (e->type == Expose && !e->xexpose.count) {
      emit(PlatformPictureExpose, 0, 0, 0, NULL);
    } else if (e->type == ClientMessage &&
               (Atom)e->xclient.data.l[0] == x11.wm_delete) {
      emit(PlatformPictureClose, 0, 0, 0, NULL);
    } else if (e->type == LeaveNotify) {
      emit(PlatformLeave, 0, 0, 0, NULL);
    } else if (e->type == MotionNotify) {
      int x = e->xmotion.x, y = e->xmotion.y;
      if (x11.picture_drag >= 2) {
        /* Preserve the press coordinate space until release, even while the
         * utility window follows the pointer. */
        x = e->xmotion.x_root - x11.origin_x;
        y = e->xmotion.y_root - x11.origin_y;
        if (x11.picture_drag == 3 ||
            abs(x - x11.grab_x) + abs(y - x11.grab_y) >= dpi_pixels(5, x11.dpi)) {
          x11.picture_drag = 3;
          XMoveWindow(x11.d, x11.picture, e->xmotion.x_root - x11.grab_x,
                      e->xmotion.y_root - x11.grab_y);
        }
      }
      emit_at(PlatformPictureInput | PlatformMove, x, y);
    } else if ((e->type == ButtonPress || e->type == ButtonRelease) &&
               e->xbutton.button == Button1) {
      int pressed = e->type == ButtonPress;
      int x = e->xbutton.x, y = e->xbutton.y;
      if (pressed) {
        x11.grab_x = x;
        x11.grab_y = y;
        x11.origin_x = e->xbutton.x_root - x;
        x11.origin_y = e->xbutton.y_root - y;
      } else if (x11.picture_drag == 3) {
        x = e->xbutton.x_root - x11.origin_x;
        y = e->xbutton.y_root - x11.origin_y;
      }
      x11.picture_drag = pressed;
      emit_at(PlatformPictureInput | (pressed ? PlatformClick : PlatformRelease), x, y);
    } else if (e->type == KeyPress && XLookupKeysym(&e->xkey, 0) == XK_Escape) {
      emit(PlatformPictureClose, 0, 0, 0, NULL);
    }
    return;
  }
  if (scale_event(e)) {
    rescale();
    return;
  }
  int clipboard = x11_clipboard_event(e);
  if (clipboard) {
    emit(clipboard, 0, 0, 0, clipboard & PlatformPaste ? x11_clipboard_pasted() : NULL);
    return;
  }
  if ((e->type == UnmapNotify && e->xunmap.window == x11.win) ||
      (e->type == MapNotify && e->xmap.window == x11.win)) {
    x11.unmapped = e->type == UnmapNotify;
    update_hidden();
  } else if (e->type == PropertyNotify && e->xproperty.window == x11.win &&
             e->xproperty.atom == x11.wm_state) {
    update_hidden();
  } else if (e->type == Expose) {
    if (e->xexpose.count == 0) {
      present();
    }
  } else if (e->type == ConfigureNotify) {
    if (embed_parent != None && e->xconfigure.window == embed_parent) {
      XWindowAttributes parent;
      if (XGetWindowAttributes(x11.d, embed_parent, &parent)) {
        XMoveResizeWindow(x11.d, x11.win, 0, 0, (unsigned)parent.width,
                          (unsigned)parent.height);
      }
      return;
    }
    if (e->xconfigure.window != x11.win) {
      return;
    }
    int exposed = 0;
    while (XPending(x11.d)) {
      XEvent next;
      XPeekEvent(x11.d, &next);
      if (next.type == Expose && next.xexpose.window == x11.win) {
        XNextEvent(x11.d, &next);
        exposed = 1;
      } else if (next.type == ConfigureNotify && next.xconfigure.window == x11.win) {
        XNextEvent(x11.d, e);
      } else {
        break;
      }
    }
    emit_size(e->xconfigure.width, e->xconfigure.height);
    if (exposed) {
      present();
    }
  } else if (e->type == DestroyNotify) {
    if (embed_parent != None && e->xdestroywindow.window == embed_parent) {
      embed_quiet = 1;
      emit(PlatformQuit, 0, 0, 0, NULL);
    }
  } else if (e->type == ClientMessage && e->xclient.window == x11.win) {
    if ((Atom)e->xclient.data.l[0] == x11.wm_delete) {
      emit(PlatformQuit, 0, 0, 0, NULL);
    } else if (dnd_message(&e->xclient)) {
      emit(PlatformWake, 0, 0, 0, NULL);
    }
  } else if (e->type == SelectionNotify && e->xselection.requestor == x11.win &&
             e->xselection.selection == xdnd.selection) {
    if (save_replied(&e->xselection)) {
      emit(PlatformWake, 0, 0, 0, NULL);
    }
  } else if (e->type == SelectionClear &&
             e->xselectionclear.selection == xdnd.selection &&
             XGetSelectionOwner(x11.d, xdnd.selection) != x11.win) {
    end_drag(1);
  } else if (e->type == EnterNotify) {
    /* Mapping or moving a window under the mouse need not produce motion. */
    modifiers(e->xcrossing.state);
    emit_at(PlatformMove, e->xcrossing.x, e->xcrossing.y);
  } else if (e->type == LeaveNotify) {
    emit(PlatformLeave, 0, 0, 0, NULL);
  } else if (e->type == MotionNotify) {
    while (XPending(x11.d)) {
      XEvent next;
      XPeekEvent(x11.d, &next);
      if (next.type != MotionNotify || next.xmotion.window != e->xmotion.window) {
        break;
      }
      XNextEvent(x11.d, e);
    }
    if (drag.active && !drag.released) {
      drag_position(e->xmotion.x_root, e->xmotion.y_root, e->xmotion.time);
    }
    modifiers(e->xmotion.state);
    emit_at(PlatformMove, e->xmotion.x, e->xmotion.y);
  } else if (e->type == FocusIn) {
    emit(PlatformWindowFocus, 1, 0, 0, NULL);
    window_focus(&e->xfocus, 1);
    if (x11.urgent) {
      window_urgent(0);
    }
    if (x11.ic) {
      XSetICFocus(x11.ic);
    }
  } else if (e->type == FocusOut) {
    emit(PlatformWindowFocus, 0, 0, 0, NULL);
    window_focus(&e->xfocus, 0);
    if (x11.ic) {
      XUnsetICFocus(x11.ic);
    }
  } else if (e->type == KeyPress) {
    read_key(e);
  } else if (e->type == ButtonPress) {
    if (e->xbutton.button == Button1 && drag.active && drag.released) {
      end_drag(1);
    }
    modifiers(e->xbutton.state);
    unsigned button = e->xbutton.button;
    if (button == Button4 || button == Button5) {
      emit(PlatformScroll, 0, button == Button4 ? -48 : 48, 0, NULL);
    } else if (button == Button1 || button == Button2 || button == Button3) {
      int mask = button == Button2   ? PlatformMiddlePress
                 : button == Button1 ? PlatformClick
                                     : PlatformSecondary;
      emit_at(mask, e->xbutton.x, e->xbutton.y);
    }
  } else if (e->type == ButtonRelease) {
    if (drag.active && e->xbutton.button == Button1) {
      if (drag.x != e->xbutton.x_root || drag.y != e->xbutton.y_root) {
        drag_position(e->xbutton.x_root, e->xbutton.y_root, e->xbutton.time);
      }
      unsigned state = e->xbutton.state;
      drag.action = !(state & ShiftMask) ? 0 : (state & ControlMask) ? 2 : 1;
      drag.released = e->xbutton.time;
      drag.deadline = drag_clock() + 1000;
      if (!drag.waiting) {
        send_drop();
      }
    }
    if (e->xbutton.button == Button2) {
      modifiers(e->xbutton.state);
      emit_at(PlatformMiddleRelease, e->xbutton.x, e->xbutton.y);
    } else if (e->xbutton.button == Button1) {
      emit_at(PlatformRelease, e->xbutton.x, e->xbutton.y);
    }
  }
}

static void *x_main(void *unused) {
  (void)unused;
  x_thread = 1;
#ifdef __GLIBC__
  int reclaim = 1;
#endif
  pthread_setname_np(pthread_self(), "zx-x11");
  while (!pump.stop) {
    run_commands();
    if (pump.stop) {
      break;
    }
    if (!x11.d) {
      struct pollfd commands = {.fd = pump.commands_fd, .events = POLLIN};
      if (poll(&commands, 1, -1) > 0) {
        drain(pump.commands_fd);
      }
      continue;
    }
    int room = event_room();
    while (room && XPending(x11.d)) {
      XEvent e;
      XNextEvent(x11.d, &e);
#ifdef __GLIBC__
      if (e.type == KeyPress || e.type == ButtonRelease || e.type == ConfigureNotify) {
        reclaim = 1;
      }
#endif
      read_event(&e);
      room = event_room();
    }
    int wait = -1;
    if (drag.deadline) {
      long long remaining = drag.deadline - drag_clock();
      if (remaining <= 0) {
        end_drag(1);
        continue;
      }
      wait = (int)remaining;
    }
    XFlush(x11.d);
    /* Sending can also read events. They no longer wake the poll. */
    if (room && XEventsQueued(x11.d, QueuedAfterReading)) {
      continue;
    }
    struct pollfd watch[2] = {{.fd = pump.commands_fd, .events = POLLIN},
                              {.fd = ConnectionNumber(x11.d), .events = POLLIN}};
#ifdef __GLIBC__
    /* Renderer setup, resizing and document edits leave large free spans.
       Reclaim once per burst after a quiet second, outside the frame loop. */
    int idle = reclaim && room && wait < 0;
    if (idle) {
      wait = 1000;
    }
#endif
    int ready = poll(watch, room ? 2 : 1, wait);
#ifdef __GLIBC__
    if (!ready && idle) {
      reclaim = 0;
      malloc_trim(0);
    }
#endif
    if (ready > 0 && watch[0].revents) {
      drain(pump.commands_fd);
    }
  }
  return NULL;
}

int platform_poll(int timeout_ms, int *x, int *y, unsigned long *keysym, char *text,
                  int textcap) {
  if (text && textcap > 0) {
    text[0] = 0;
  }
  x11_access_update(app.dpi);
  for (;;) {
    EventRecord record;
    if (pop(&record)) {
      if (record.mask == PlatformWindowFocus) {
        x11_access_focus(record.x, app.dpi);
        continue;
      }
      if (record.mask == PlatformPictureExpose) {
        if (app.picture) {
          x11_gpu_view_present(app.picture);
        }
        continue;
      }
      if (record.mask & PlatformPictureInput) {
        if (!app.picture) {
          continue;
        }
        record.mask &= ~PlatformPictureInput;
        record.x += app.picture_box.x;
        record.y += app.picture_box.y;
      }
      app.modifiers = record.modifiers;
      app.event_time = record.time;
      if (record.mask & PlatformKey) {
        free(app.input);
        app.input = record.text;
        if (text && textcap > 0) {
          size_t length = strlen(record.text);
          if (length >= (size_t)textcap) {
            die_x11("caller text buffer is too small; use platform_text_input");
          }
          memcpy(text, record.text, length + 1);
        }
        if (keysym) {
          *keysym = record.keysym;
        }
      } else if (record.mask & PlatformPaste) {
        free(app.paste);
        app.paste = record.text;
      } else {
        free(record.text);
      }
      if (record.mask & PlatformResize) {
        int same = app.w == record.x && app.h == record.y;
        app.w = record.x;
        app.h = record.y;
        app.dpi = record.dpi;
        if (x11_gpu_capture_window(record.dpi / 96.f, record.pixel_w, record.pixel_h)) {
          x11_gpu_view_invalidate(app.gpu);
          /* The layout stays, so only this makes the UI draw it with the new pixels. */
          record.mask |= same ? PlatformExpose : 0;
        }
      }
      if (x) {
        *x = record.x;
      }
      if (y) {
        *y = record.y;
      }
      return record.mask;
    }
    struct pollfd watch[] = {{.fd = pump.events_fd, .events = POLLIN},
                             {.fd = service_listener, .events = POLLIN},
                             {.fd = x11_gpu_images_descriptor(), .events = POLLIN},
                             {.fd = wake_queue, .events = POLLIN}};
    if (x11_access_poll(watch, sizeof watch / sizeof *watch, timeout_ms) <= 0) {
      return 0;
    }
    if (watch[2].revents && x11_gpu_images_collect()) {
      x11_gpu_view_invalidate(app.gpu);
      return PlatformExpose;
    }
    if (watch[3].revents && wake_ready()) {
      return PlatformWake;
    }
    if (watch[1].revents) {
      return 0;
    }
    if (watch[0].revents) {
      drain(pump.events_fd);
    }
  }
}

static void close_display(void *unused) {
  g_clear_pointer(&x11.identity, g_free);
  (void)unused;
  release_display();
  pthread_mutex_lock(&pump.lock);
  for (size_t i = 0; i < batch_count; i++) {
    free(batches[i].uris);
  }
  batch_count = batch_mode = 0;
  for (int i = 0; i < drop_count; i++) {
    free(drop_queue[i]);
  }
  free(drop_queue);
  drop_queue = NULL;
  drop_count = drop_capacity = 0;
  pthread_mutex_unlock(&pump.lock);
  pump.stop = 1;
}

void platform_close(void) {
  x11_access_close();
  zx_ui_picture_drag = NULL;
  if (!pump.started) {
    return;
  }
  pthread_mutex_lock(&pump.lock);
  pump.gpu = NULL;
  pthread_mutex_unlock(&pump.lock);
  close_picture();
  x11_gpu_view_close(app.gpu);
  x11_gpu_capture_close();
  for (int i = 0; i < MAX_FONTS; i++) {
    x11_text_font_close(app.fonts[i].font);
  }
  free(app.title);
  free(app.input);
  free(app.paste);
  memset(&app, 0, sizeof app);
  x11_call(close_display, NULL);
  stop_pump();
}

int platform_dropped(const char *out[], int max) {
  int taken = 0;
  pthread_mutex_lock(&pump.lock);
  while (taken < max && drop_count > 0) {
    out[taken++] = drop_queue[0];
    memmove(drop_queue, drop_queue + 1, (size_t)(drop_count - 1) * sizeof *drop_queue);
    drop_count -= 1;
  }
  pthread_mutex_unlock(&pump.lock);
  return taken;
}
