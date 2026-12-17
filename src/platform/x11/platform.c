#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>
#include <glib.h>
#include <locale.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"
#include "appearance.h"
#include "clipboard.h"
#include "text.h"
#include "gpu_capture.h"
#include "gpu_view.h"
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
  int stack, size, weight, italic;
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
  Window win;
  XIM im;
  XIC ic;
  unsigned modifiers;
  Cursor cursors[6];
  int cursor;
  char *committed_text;
  int committed_capacity;
  Atom wm_delete;
  Colormap cmap;
  Visual *visual;
  int w, h;
  X11GpuView *gpu;
  int exposed;
  FontEntry fonts[MAX_FONTS];
  uint64_t font_clock;
  int nfontstacks;
  int fontstack_len[64];
  char fontstacks[64][8][64];
  char *title;
  unsigned long background;
  ColorEntry colors[MAX_COLORS];
  int ncolors;
} x11;

int platform_monitor_bounds(int *x, int *y, int *width, int *height) {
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
  if (x11.d && x11.win) {
    Window child;
    located = XTranslateCoordinates(display, x11.win, DefaultRootWindow(display),
                                    x11.w / 2, x11.h / 2, &point_x, &point_y, &child);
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
    *x = monitors[selected].x;
    *y = monitors[selected].y;
    *width = monitors[selected].width;
    *height = monitors[selected].height;
  }
  if (monitors) {
    XRRFreeMonitors(monitors);
  }
  if (!x11.d) {
    XCloseDisplay(display);
  }
  return selected >= 0;
}

int platform_window_bounds(int x, int y, int width, int height) {
  if (!x11.d || !x11.win) {
    return 0;
  }
  if (embed_parent != None) {
    return 1; /* The host owns the embedded window's bounds. */
  }
  XMoveResizeWindow(x11.d, x11.win, x, y, (unsigned)width, (unsigned)height);
  XFlush(x11.d);
  return 1;
}

/* Xdnd source and target share the window but own separate transfer state. */
static struct {
  Atom aware, enter, position, status, leave, drop, finished, selection;
  Atom action_copy, uri_list, types;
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
  int x, y;
} FileDrop;

static FileDrop batches[8];
static size_t batch_count;
static int batch_mode;
static int drop_x, drop_y, accept_uris, drop_allowed;

static struct {
  Window target;
  Time released;
  int active, waiting, accepted, pending;
  int x, y;
  Time time;
  long long deadline;
} drag;

void platform_file_enable_drops(void) {
  batch_mode = 1;
}

char *platform_file_drop(int *x, int *y) {
  if (!batch_count) {
    return NULL;
  }
  FileDrop batch = batches[0];
  memmove(batches, batches + 1, --batch_count * sizeof *batches);
  *x = batch.x;
  *y = batch.y;
  return batch.uris;
}

static int store_drop(const char *uris) {
  if (!uris || !*uris || strlen(uris) > 1024 * 1024) {
    return 0;
  }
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
  batches[batch_count++] = (FileDrop){copy, drop_x, drop_y};
  return 1;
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

static int offers_uris(const XClientMessageEvent *message) {
  if (!(message->data.l[1] & 1)) {
    for (int i = 2; i <= 4; i++) {
      if ((Atom)message->data.l[i] == xdnd.uri_list) {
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
      if (((Atom *)data)[i] == xdnd.uri_list) {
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

int platform_file_drag(const char *uris) {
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

static void send_drop(void) {
  if (!drag.accepted) {
    end_drag(1);
    return;
  }
  send_dnd(drag.target, xdnd.drop, 0, (long)drag.released, 0, 0);
  drag.active = 0;
  drag.deadline = drag_clock() + 5000;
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
    accept_uris = xdnd_version >= 3 && offers_uris(message);
  } else if (type == xdnd.position && peer == xdnd_source) {
    int x = (short)((unsigned long)message->data.l[2] >> 16);
    int y = (short)message->data.l[2];
    Window child;
    drop_allowed = accept_uris && batch_count < sizeof batches / sizeof *batches &&
                   XTranslateCoordinates(x11.d, DefaultRootWindow(x11.d), x11.win, x, y,
                                         &drop_x, &drop_y, &child);
    send_dnd(peer, xdnd.status, drop_allowed ? 3 : 2, 0, 0,
             drop_allowed ? (long)xdnd.action_copy : None);
  } else if (type == xdnd.leave && peer == xdnd_source) {
    xdnd_source = None;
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
  exit(1);
}

/* CSS font stacks are passed intact to the system's text layout engine. */
static X11TextFont *resolve_font(int stack, int size, int weight, int italic) {
  FontEntry *slot = &x11.fonts[0];
  for (int i = 0; i < MAX_FONTS; i++) {
    FontEntry *entry = &x11.fonts[i];
    if (entry->font && entry->stack == stack && entry->size == size &&
        entry->weight == weight && entry->italic == italic) {
      entry->used = ++x11.font_clock;
      return entry->font;
    }
    if (entry->used < slot->used) {
      slot = entry;
    }
  }
  char families[8 * 65 + 16] = "";
  if (stack > 0 && stack < x11.nfontstacks) {
    for (int i = 0; i < x11.fontstack_len[stack]; i++) {
      if (families[0]) {
        strcat(families, ",");
      }
      strcat(families, x11.fontstacks[stack][i]);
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
                      .used = ++x11.font_clock};
  return slot->font;
}

static int fonts_changed(const App *a) {
  if (x11.nfontstacks != a->nfontstacks) {
    return 1;
  }
  for (int i = 0; i < a->nfontstacks; i++) {
    if (x11.fontstack_len[i] != a->fontstack_len[i] ||
        memcmp(x11.fontstacks[i], a->fontstacks[i],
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

int platform_text_width(int font, int size, int weight, int italic, float spacing,
                        const char *s) {
  X11TextFont *f = resolve_font(font, size, weight, italic);
  return x11_text_width(f, s, strlen(s), spacing);
}

int platform_text_height(int font, int size, int weight, int italic) {
  X11TextFont *f = resolve_font(font, size, weight, italic);

  return f->ascent + f->descent;
}

static unsigned long channel_pixel(unsigned long mask, unsigned long value) {
  unsigned long unit = mask & (0UL - mask);
  return unit ? ((value * (mask / unit) + 127) / 255) * unit : 0;
}

static unsigned long get_pixel(unsigned long rgb) {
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

int platform_open(const App *a) {
  XSetWindowAttributes swa;
  int scr;

  memset(&x11, 0, sizeof x11);
  if (!setlocale(LC_CTYPE, "") || !XSetLocaleModifiers("")) {
    die_x11("cannot initialize text input locale");
  }
  XSetErrorHandler(on_xerror);
  x11.d = XOpenDisplay(NULL);
  if (!x11.d) {
    return 0;
  }

  scr = DefaultScreen(x11.d);
  x11.cmap = DefaultColormap(x11.d, scr);
  x11.visual = DefaultVisual(x11.d, scr);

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

  x11.background = a->bg;
  /* Keep the overlapping pixels visible until the new scene is ready. */
  swa.bit_gravity = NorthWestGravity;
  swa.background_pixel = get_pixel(a->bg);
  swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask |
                   ButtonReleaseMask | PointerMotionMask | LeaveWindowMask |
                   FocusChangeMask | PropertyChangeMask;
  x11.win =
      XCreateWindow(x11.d, RootWindow(x11.d, scr), 0, 0, (unsigned)a->w, (unsigned)a->h,
                    0, CopyFromParent, InputOutput, CopyFromParent,
                    CWBackPixel | CWBitGravity | CWEventMask, &swa);
  x11.cursor = -1;
  x11.w = a->w;
  x11.h = a->h;
  x11_clipboard_open(x11.d, x11.win);
  x11.im = XOpenIM(x11.d, NULL, NULL, NULL);
  if (!x11.im) {
    die_x11("cannot open text input method");
  }
  x11.ic = XCreateIC(x11.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                     XNClientWindow, x11.win, XNFocusWindow, x11.win, NULL);
  if (!x11.ic) {
    die_x11("cannot create text input context");
  }
  long filter_events = 0;
  if (XGetICValues(x11.ic, XNFilterEvents, &filter_events, NULL)) {
    die_x11("cannot query text input events");
  }
  XSelectInput(x11.d, x11.win, swa.event_mask | filter_events);
  XSetICFocus(x11.ic);
  set_title(a->title);
  x11.wm_delete = XInternAtom(x11.d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(x11.d, x11.win, &x11.wm_delete, 1);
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
    long version = 5;
    XChangeProperty(x11.d, x11.win, xdnd.aware, XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&version, 1);
  }
  {
    /* Motif decoration policy and EWMH initial state are read before mapping. */
    unsigned long hints[5] = {2, 0, window_options.decorated ? 1 : 0, 0, 0};
    Atom motif = XInternAtom(x11.d, "_MOTIF_WM_HINTS", False);
    XChangeProperty(x11.d, x11.win, motif, motif, 32, PropModeReplace,
                    (unsigned char *)hints, 5);
    Atom states[4];
    int count = 0;
    if (window_options.maximized) {
      states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_MAXIMIZED_VERT", False);
      states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    }
    if (window_options.fullscreen) {
      states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_FULLSCREEN", False);
    }
    if (window_options.always_on_top) {
      states[count++] = XInternAtom(x11.d, "_NET_WM_STATE_ABOVE", False);
    }
    XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_WM_STATE", False), XA_ATOM,
                    32, PropModeReplace, (unsigned char *)states, count);
  }
  if (embed_parent != None) {
    Window root_return;
    int x_return, y_return;
    unsigned width, height, border, depth;
    if (!XGetGeometry(x11.d, embed_parent, &root_return, &x_return, &y_return, &width,
                      &height, &border, &depth)) {
      fprintf(stderr, "x11: embed parent window is gone\n");
      platform_close();
      return 0;
    }
    XSelectInput(x11.d, embed_parent, StructureNotifyMask);
    XReparentWindow(x11.d, x11.win, embed_parent, 0, 0);
    XMoveResizeWindow(x11.d, x11.win, 0, 0, width, height);
    Window window = x11.win;
    XChangeProperty(x11.d, embed_parent,
                    XInternAtom(x11.d, "_ZIRAN_EMBED_WINDOW", False), XA_WINDOW, 32,
                    PropModeReplace, (unsigned char *)&window, 1);
    long pid = (long)getpid();
    XChangeProperty(x11.d, x11.win, XInternAtom(x11.d, "_NET_WM_PID", False),
                    XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&pid, 1);
  }
  XMapWindow(x11.d, x11.win);
  if (platform_apply(a) < 0) {
    platform_close();
    return 0;
  }
  XSync(x11.d, False);
  char error[256];
  x11.gpu = x11_gpu_view_open(DisplayString(x11.d), x11.win,
                              x11_gpu_capture(resolve_font), x11_gpu_render_host(),
                              x11_gpu_render_close, error, sizeof error);
  if (!x11.gpu) {
    die_x11("cannot open the GPU renderer: %s", error);
  }
  x11.exposed = 1;
  return 1;
}

int platform_apply(const App *a) {
  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return -1;
  }

  /* Layout can measure text before the corresponding table is applied. */
  if (fonts_changed(a)) {
    x11.nfontstacks = a->nfontstacks;
    for (int i = 0; i < a->nfontstacks; i++) {
      x11.fontstack_len[i] = a->fontstack_len[i];
      memcpy(x11.fontstacks[i], a->fontstacks[i],
             (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i]);
    }
    text_layout_clear_cache();
    for (int i = 0; i < MAX_FONTS; i++) {
      x11_text_font_close(x11.fonts[i].font);
    }
    memset(x11.fonts, 0, sizeof x11.fonts);
  }
  if (a->cursor >= 0 && a->cursor <= CURSOR_NONE && a->cursor != x11.cursor) {
    static const unsigned shapes[] = {XC_left_ptr, XC_hand2, XC_xterm,
                                      XC_sb_h_double_arrow, XC_X_cursor};
    if (!x11.cursors[a->cursor]) {
      if (a->cursor == CURSOR_NONE) {
        char empty = 0;
        Pixmap bitmap = XCreateBitmapFromData(x11.d, x11.win, &empty, 1, 1);
        XColor color = {0};
        x11.cursors[a->cursor] =
            XCreatePixmapCursor(x11.d, bitmap, bitmap, &color, &color, 0, 0);
        XFreePixmap(x11.d, bitmap);
      } else {
        x11.cursors[a->cursor] = XCreateFontCursor(x11.d, shapes[a->cursor]);
      }
    }
    XDefineCursor(x11.d, x11.win, x11.cursors[a->cursor]);
    x11.cursor = a->cursor;
  }
  set_title(a->title);
  if (a->w != x11.w || a->h != x11.h) {
    if (embed_parent == None) {
      XResizeWindow(x11.d, x11.win, (unsigned)a->w, (unsigned)a->h);
    }
    x11.w = a->w;
    x11.h = a->h;
  }
  if (x11.background != a->bg) {
    x11.background = a->bg;
    XSetWindowBackground(x11.d, x11.win, get_pixel(a->bg));
  }
  return 0;
}

void x11_appearance_changed(void) {
  x11_gpu_view_invalidate(x11.gpu);
}

void platform_redraw(const App *a) {
  x11_gpu_images_prune(a);
  char error[256];
  int exposed = x11.exposed;
  x11.exposed = 0;
  if (x11_gpu_view_draw(x11.gpu, a, exposed, error, sizeof error) < 0) {
    die_x11("GPU frame failed: %s", error);
  }
}

unsigned platform_modifiers(void) {
  return x11.modifiers;
}

const char *platform_text_input(void) {
  return x11.committed_text ? x11.committed_text : "";
}

static void modifiers(unsigned state) {
  x11.modifiers = ((state & ShiftMask) ? PlatformShift : 0) |
                  ((state & ControlMask) ? PlatformControl : 0) |
                  ((state & Mod1Mask) ? PlatformAlt : 0);
}

static int service_listener = -1;

enum { WAKE_SLOTS = 8 };

static int wake_descriptors[WAKE_SLOTS];
static int wake_count;

void platform_poll_with(int descriptor) {
  service_listener = descriptor;
}

int platform_key_pending(void) {
  if (!XPending(x11.d)) {
    return 0;
  }
  XEvent next;
  XPeekEvent(x11.d, &next);
  /* XIM may subscribe to releases between presses. Give the input method
   * its release as in platform_poll, then inspect the next event in order. */
  if (next.type == KeyRelease) {
    XNextEvent(x11.d, &next);
    XFilterEvent(&next, None);
    if (!XPending(x11.d)) {
      return 0;
    }
    XPeekEvent(x11.d, &next);
  }
  return next.type == KeyPress;
}

int platform_wake(int descriptor, int on) {
  for (int i = 0; i < wake_count; i++) {
    if (wake_descriptors[i] == descriptor) {
      if (!on) {
        wake_descriptors[i] = wake_descriptors[--wake_count];
      }
      return 0;
    }
  }
  if (!on) {
    return 0;
  }
  if (descriptor < 0 || wake_count == WAKE_SLOTS) {
    return -1;
  }
  wake_descriptors[wake_count++] = descriptor;
  return 0;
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

void platform_raise_window(void) {
  XMapRaised(x11.d, x11.win);
  XFlush(x11.d);
}

int platform_window_visible(int visible) {
  if (!x11.d || embed_parent != None) {
    return 0;
  }
  if (visible) {
    XMapRaised(x11.d, x11.win);
  } else if (!XWithdrawWindow(x11.d, x11.win, DefaultScreen(x11.d))) {
    return 0;
  }
  XFlush(x11.d);
  return 1;
}

int platform_poll(int timeout_ms, int *x, int *y, unsigned long *keysym, char *text,
                  int textcap) {
  int fd = ConnectionNumber(x11.d);
  int ev = 0;
  if (text && textcap > 0) {
    text[0] = 0;
  }

  for (;;) {
    while (XPending(x11.d)) {
      XEvent e;
      XNextEvent(x11.d, &e);
      /* XIM servers such as IBus send replies to a separate protocol window.
       * Let Xlib choose the filter registered for the event's own destination. */
      if (XFilterEvent(&e, None)) {
        continue;
      }
      int clipboard = x11_clipboard_event(&e);
      if (clipboard) {
        return ev | clipboard;
      }
      if (e.type == Expose) {
        x11.exposed = 1;
        if (e.xexpose.count == 0) {
          ev |= PlatformExpose;
        }
      } else if (e.type == ConfigureNotify) {
        if (embed_parent != None && e.xconfigure.window == embed_parent) {
          /* Queued events can describe an earlier size. Use the host's current
           * bounds; rendering must never resize this child back to an old one. */
          XWindowAttributes parent;
          if (XGetWindowAttributes(x11.d, embed_parent, &parent)) {
            XMoveResizeWindow(x11.d, x11.win, 0, 0, (unsigned)parent.width,
                              (unsigned)parent.height);
          }
          continue;
        }
        if (e.xconfigure.window != x11.win) {
          continue;
        }
        /* The server already applied these sizes. Acknowledge the newest
         * contiguous resize before layout, so platform_apply cannot request
         * a stale size and start a second resize loop during a drag. */
        while (XPending(x11.d)) {
          XEvent next;
          XPeekEvent(x11.d, &next);
          if (next.type == Expose && next.xexpose.window == x11.win) {
            XNextEvent(x11.d, &next);
            x11.exposed = 1;
            ev |= PlatformExpose;
          } else if (next.type == ConfigureNotify &&
                     next.xconfigure.window == x11.win) {
            XNextEvent(x11.d, &e);
          } else {
            break;
          }
        }
        x11.w = e.xconfigure.width;
        x11.h = e.xconfigure.height;
        if (x) {
          *x = e.xconfigure.width;
        }
        if (y) {
          *y = e.xconfigure.height;
        }
        return ev | PlatformResize;
      } else if (e.type == DestroyNotify) {
        if (embed_parent != None && e.xdestroywindow.window == embed_parent) {
          embed_quiet = 1;
          return ev | PlatformQuit;
        }
        continue;
      } else if (e.type == ClientMessage) {
        if ((Atom)e.xclient.data.l[0] == x11.wm_delete) {
          ev |= PlatformQuit;
        } else if (dnd_message(&e.xclient)) {
          return ev | PlatformWake;
        }
      } else if (e.type == SelectionClear &&
                 e.xselectionclear.selection == xdnd.selection &&
                 XGetSelectionOwner(x11.d, xdnd.selection) != x11.win) {
        end_drag(1);
      } else if (e.type == LeaveNotify) {
        return ev | PlatformLeave;
      } else if (e.type == MotionNotify) {
        /* Present the latest position without replaying stale motion,
         * and never cross a button/key boundary in the event queue. */
        while (XPending(x11.d)) {
          XEvent next;
          XPeekEvent(x11.d, &next);
          if (next.type != MotionNotify || next.xmotion.window != e.xmotion.window) {
            break;
          }
          XNextEvent(x11.d, &e);
        }
        if (drag.active && !drag.released) {
          drag_position(e.xmotion.x_root, e.xmotion.y_root, e.xmotion.time);
        }
        modifiers(e.xmotion.state);
        if (x) {
          *x = e.xmotion.x;
        }
        if (y) {
          *y = e.xmotion.y;
        }
        return ev | PlatformMove;
      } else if (e.type == FocusIn) {
        XSetICFocus(x11.ic);
      } else if (e.type == FocusOut) {
        XUnsetICFocus(x11.ic);
      } else if (e.type == KeyPress) {
        modifiers(e.xkey.state);
        KeySym symbol = NoSymbol;
        Status status;
        if (!x11.committed_text) {
          x11.committed_capacity = 256;
          x11.committed_text = malloc((size_t)x11.committed_capacity);
          if (!x11.committed_text) {
            die_x11("out of memory");
          }
        }
        int n = Xutf8LookupString(x11.ic, &e.xkey, x11.committed_text,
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
          n = Xutf8LookupString(x11.ic, &e.xkey, grown, x11.committed_capacity - 1,
                                &symbol, &status);
          if (status == XBufferOverflow) {
            die_x11("text input changed during lookup");
          }
        }
        x11.committed_text[n] = 0;
        if (text && textcap > 0) {
          if (n >= textcap) {
            die_x11("caller text buffer is too small; use platform_text_input");
          }
          memcpy(text, x11.committed_text, (size_t)n + 1);
        }
        if (drag.active && symbol == XK_Escape) {
          end_drag(1);
        }
        if (keysym) {
          *keysym = symbol;
        }
        return ev | PlatformKey;
      } else if (e.type == ButtonPress) {
        if (e.xbutton.button == Button1 && drag.active && drag.released) {
          end_drag(1);
        }
        modifiers(e.xbutton.state);
        if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
          if (y) {
            *y = e.xbutton.button == Button4 ? -48 : 48;
          }
          return ev | PlatformScroll;
        }
        if (e.xbutton.button != Button1 && e.xbutton.button != Button2 &&
            e.xbutton.button != Button3) {
          continue;
        }
        if (x) {
          *x = e.xbutton.x;
        }
        if (y) {
          *y = e.xbutton.y;
        }
        if (e.xbutton.button == Button2) {
          return ev | PlatformMiddlePress;
        }
        return ev | (e.xbutton.button == Button1 ? PlatformClick : PlatformSecondary);
      } else if (e.type == ButtonRelease) {
        if (drag.active && e.xbutton.button == Button1) {
          if (drag.x != e.xbutton.x_root || drag.y != e.xbutton.y_root) {
            drag_position(e.xbutton.x_root, e.xbutton.y_root, e.xbutton.time);
          }
          drag.released = e.xbutton.time;
          drag.deadline = drag_clock() + 1000;
          if (!drag.waiting) {
            send_drop();
          }
        }
        if (e.xbutton.button != Button1 && e.xbutton.button != Button2) {
          continue;
        }
        if (x) {
          *x = e.xbutton.x;
        }
        if (y) {
          *y = e.xbutton.y;
        }
        if (e.xbutton.button == Button2) {
          modifiers(e.xbutton.state);
          return ev | PlatformMiddleRelease;
        }
        return ev | PlatformRelease;
      }
    }

    if (ev) {
      return ev;
    }

    // Decode one packaged page image between events, after presentation.
    // Return to the frame scheduler between layers, even on a quiet display.
    if (timeout_ms && x11_gpu_images_prepare()) {
      return 0;
    }
    struct pollfd watch[3 + WAKE_SLOTS] = {
        {.fd = fd, .events = POLLIN},
        {.fd = service_listener, .events = POLLIN},
        {.fd = x11_gpu_images_descriptor(), .events = POLLIN}};
    for (int i = 0; i < wake_count; i++) {
      watch[3 + i] = (struct pollfd){.fd = wake_descriptors[i], .events = POLLIN};
    }
    int wait = timeout_ms;
    if (drag.deadline) {
      long long remaining = drag.deadline - drag_clock();
      if (remaining <= 0) {
        end_drag(1);
      } else if (wait < 0 || remaining < wait) {
        wait = (int)remaining;
      }
    }
    if (poll(watch, (nfds_t)(3 + wake_count), wait) <= 0) {
      return 0;
    }
    if (watch[2].revents && x11_gpu_images_collect()) {
      x11_gpu_view_invalidate(x11.gpu);
      return PlatformExpose;
    }
    for (int i = 0; i < wake_count; i++) {
      if (watch[3 + i].revents) {
        return PlatformWake;
      }
    }
    if (watch[1].revents) {
      return 0;
    }
  }
}

void platform_close(void) {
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
  for (size_t i = 0; i < batch_count; i++) {
    free(batches[i].uris);
  }
  batch_count = batch_mode = 0;
  x11_clipboard_close();
  for (int i = 0; i < drop_count; i++) {
    free(drop_queue[i]);
  }
  free(drop_queue);
  drop_queue = NULL;
  drop_count = drop_capacity = 0;
  x11_gpu_view_close(x11.gpu);
  x11.gpu = NULL;
  x11_gpu_capture_close();
  free(x11.committed_text);
  free(x11.title);
  for (int i = 0; i < MAX_FONTS; i++) {
    x11_text_font_close(x11.fonts[i].font);
  }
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

int platform_dropped(const char *out[], int max) {
  int taken = 0;
  while (taken < max && drop_count > 0) {
    out[taken++] = drop_queue[0];
    memmove(drop_queue, drop_queue + 1, (size_t)(drop_count - 1) * sizeof *drop_queue);
    drop_count -= 1;
  }
  return taken;
}
