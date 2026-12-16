#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xrender.h>
#include <X11/Xft/Xft.h>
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
#include "images.h"
#include "svg.h"
#include "scene3d.h"
#include "text_field.h"
#include "text.h"
#include "frame.h"
#include "shadows.h"
#include "gradient.h"
#include "../../ui/masks.h"
#include "../../ui/text_layout.h"
#include <math.h>
#include "../../ui/text_input.h"

#include <X11/cursorfont.h>
#include <cairo/cairo-xlib.h>
#define MAX_FONTS 64
#define MAX_COLORS 256

static void (*draw_svg)(Display *, Drawable, const AppImage *, int, int,
                        const AppClip *);

void x11_svg_host(void (*draw)(Display *, Drawable, const AppImage *, int, int,
                               const AppClip *)) {
  draw_svg = draw;
}

static void (*draw_scene3d)(Display *, Drawable, const AppImage *, const AppClip *);

void x11_scene3d_host(void (*draw)(Display *, Drawable, const AppImage *,
                                   const AppClip *)) {
  draw_scene3d = draw;
}

static void (*draw_image)(Display *, Drawable, const AppImage *, const AppClip *,
                          cairo_t *);
static void (*close_images)(Display *);
static void (*prune_images)(Display *, const App *);
static int (*prepare_image)(Display *, Window);
static X11AppearanceDraw draw_appearance;
static void *appearance_state;

void x11_appearance_host(X11AppearanceDraw draw, void *state) {
  draw_appearance = draw;
  appearance_state = state;
}

void x11_image_host(void (*draw)(Display *, Drawable, const AppImage *, const AppClip *,
                                 cairo_t *),
                    void (*prune)(Display *, const App *),
                    int (*prepare)(Display *, Window), void (*close)(Display *)) {
  draw_image = draw;
  prune_images = prune;
  prepare_image = prepare;
  close_images = close;
}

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
  GC gc;
  Atom wm_delete;
  Colormap cmap;
  Visual *visual;
  int w, h;
  XftDraw *draw;
  cairo_t *text_painter;
  X11Frame frame;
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

static XRenderColor render_color(unsigned long rgb) {
  return (XRenderColor){(unsigned short)(((rgb >> 16) & 255) * 257),
                        (unsigned short)(((rgb >> 8) & 255) * 257),
                        (unsigned short)((rgb & 255) * 257), 0xffff};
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
  x11.gc = XCreateGC(x11.d, x11.win, 0, NULL);
  XSetGraphicsExposures(x11.d, x11.gc, False);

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
  x11_frame_size(&x11.frame, x11.d, x11.win, a->w, a->h);
  x11.draw = x11.frame.draw;
  return 0;
}

static int round_radius(int w, int h, int r) {
  if (r < 0) {
    r = 0;
  }
  if (r * 2 > w) {
    r = w / 2;
  }
  if (r * 2 > h) {
    r = h / 2;
  }
  return r;
}

/* Antialiased rounded rectangles draw through the Render extension: each
   shape decomposes into exact integer strips plus corner fans whose arc
   edges the server rasterizes with true pixel coverage. */
#define CORNER_SEGMENTS 16
#define MAX_TRAPEZOIDS (4 + 2 * 2 * 4 * CORNER_SEGMENTS)

static void set_edge(XLineFixed *edge, double x1, double y1, double x2, double y2) {
  if (y1 <= y2) {
    edge->p1.x = XDoubleToFixed(x1);
    edge->p1.y = XDoubleToFixed(y1);
    edge->p2.x = XDoubleToFixed(x2);
    edge->p2.y = XDoubleToFixed(y2);
  } else {
    edge->p1.x = XDoubleToFixed(x2);
    edge->p1.y = XDoubleToFixed(y2);
    edge->p2.x = XDoubleToFixed(x1);
    edge->p2.y = XDoubleToFixed(y1);
  }
}

static void push_trap(XTrapezoid **out, double top, double bottom, double l1x,
                      double l1y, double l2x, double l2y, double r1x, double r1y,
                      double r2x, double r2y) {
  XTrapezoid *t = (*out)++;

  t->top = XDoubleToFixed(top);
  t->bottom = XDoubleToFixed(bottom);
  set_edge(&t->left, l1x, l1y, l2x, l2y);
  set_edge(&t->right, r1x, r1y, r2x, r2y);
}

static void push_strip(XTrapezoid **out, double x0, double y0, double x1, double y1) {
  push_trap(out, y0, y1, x0, y0, x0, y1, x1, y0, x1, y1);
}

/* One triangle becomes one or two trapezoids split at the middle vertex. */
static void push_triangle(XTrapezoid **out, double ax, double ay, double bx, double by,
                          double cx, double cy) {
  double swap, split;

  if (by < ay) {
    swap = ax;
    ax = bx;
    bx = swap;
    swap = ay;
    ay = by;
    by = swap;
  }
  if (cy < ay) {
    swap = ax;
    ax = cx;
    cx = swap;
    swap = ay;
    ay = cy;
    cy = swap;
  }
  if (cy < by) {
    swap = bx;
    bx = cx;
    cx = swap;
    swap = by;
    by = cy;
    cy = swap;
  }
  if (ay >= cy) {
    return;
  }
  split = ax + (cx - ax) * (by - ay) / (cy - ay);
  if (ay == by) {
    if (bx <= split) {
      push_trap(out, ay, cy, bx, by, cx, cy, ax, ay, cx, cy);
    } else {
      push_trap(out, ay, cy, ax, ay, cx, cy, bx, by, cx, cy);
    }
    return;
  }
  if (by == cy) {
    if (bx <= split) {
      push_trap(out, ay, cy, ax, ay, bx, by, ax, ay, cx, cy);
    } else {
      push_trap(out, ay, cy, ax, ay, cx, cy, ax, ay, bx, by);
    }
    return;
  }
  if (bx <= split) {
    push_trap(out, ay, by, ax, ay, bx, by, ax, ay, split, by);
    push_trap(out, by, cy, bx, by, cx, cy, split, by, cx, cy);
  } else {
    push_trap(out, ay, by, ax, ay, split, by, ax, ay, bx, by);
    push_trap(out, by, cy, split, by, cx, cy, bx, by, cx, cy);
  }
}

/* Fan the corner disc (thickness 0) or annulus quarter (thickness line). */
static void round_arcs(XTrapezoid **out, double x0, double y0, double x1, double y1,
                       double outer, double inner) {
  static const double starts[4] = {M_PI, 1.5 * M_PI, 0, 0.5 * M_PI};
  static const double centers[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const double step = 0.5 * M_PI / CORNER_SEGMENTS;

  for (int corner = 0; corner < 4; corner++) {
    double ccx = centers[corner][0] ? x1 : x0;
    double ccy = centers[corner][1] ? y1 : y0;
    for (int k = 0; k < CORNER_SEGMENTS; k++) {
      double t1 = starts[corner] + step * k;
      double t2 = t1 + step;
      double o1x = ccx + outer * cos(t1), o1y = ccy + outer * sin(t1);
      double o2x = ccx + outer * cos(t2), o2y = ccy + outer * sin(t2);
      if (inner <= 0) {
        push_triangle(out, ccx, ccy, o1x, o1y, o2x, o2y);
        continue;
      }
      double i1x = ccx + inner * cos(t1), i1y = ccy + inner * sin(t1);
      double i2x = ccx + inner * cos(t2), i2y = ccy + inner * sin(t2);
      push_triangle(out, o1x, o1y, o2x, o2y, i2x, i2y);
      push_triangle(out, o1x, o1y, i2x, i2y, i1x, i1y);
    }
  }
}

static int round_trapezoids(XTrapezoid *trapezoids, int x, int y, int w, int h, int r,
                            int line) {
  XTrapezoid *out = trapezoids;
  if (line <= 0) {
    push_strip(&out, x + r, y, x + w - r, y + r);
    push_strip(&out, x + r, y + h - r, x + w - r, y + h);
    push_strip(&out, x + r, y + r, x + w - r, y + h - r);
    push_strip(&out, x, y + r, x + r, y + h - r);
    push_strip(&out, x + w - r, y + r, x + w, y + h - r);
    round_arcs(&out, x + r, y + r, x + w - r, y + h - r, r, 0);
  } else if (r == 0) {
    push_strip(&out, x, y, x + w, y + line);
    push_strip(&out, x, y + h - line, x + w, y + h);
    push_strip(&out, x, y + line, x + line, y + h - line);
    push_strip(&out, x + w - line, y + line, x + w, y + h - line);
  } else {
    int inner = r > line ? r - line : 0;
    push_strip(&out, x + r, y, x + w - r, y + line);
    push_strip(&out, x + r, y + h - line, x + w - r, y + h);
    push_strip(&out, x, y + r, x + line, y + h - r);
    push_strip(&out, x + w - line, y + r, x + w, y + h - r);
    round_arcs(&out, x + r, y + r, x + w - r, y + h - r, r, inner);
  }
  return (int)(out - trapezoids);
}

enum { ROUND_MASK_COUNT = 64, ROUND_MASK_BYTES = 4 * 1024 * 1024 };

typedef struct {
  int w, h, radius, line, count;
  Picture picture;
  uint64_t used;
  XTrapezoid geometry[MAX_TRAPEZOIDS];
} RoundMask;

static RoundMask round_masks[ROUND_MASK_COUNT];
static size_t round_mask_bytes;
static uint64_t round_mask_clock;

static size_t round_mask_size(int w, int h) {
  return (((size_t)w + 3) & ~(size_t)3) * h;
}

static void round_mask_discard(RoundMask *mask) {
  if (mask->picture) {
    XRenderFreePicture(x11.d, mask->picture);
    round_mask_bytes -= round_mask_size(mask->w, mask->h);
    mask->picture = None;
  }
}

static RoundMask *round_mask_oldest(void) {
  RoundMask *oldest = NULL;
  for (int i = 0; i < ROUND_MASK_COUNT; i++) {
    RoundMask *mask = &round_masks[i];
    if (mask->picture && (!oldest || mask->used < oldest->used)) {
      oldest = mask;
    }
  }
  return oldest;
}

static void round_mask_relative(XTrapezoid *geometry, int count, int x, int y) {
  XFixed dx = x * 65536, dy = y * 65536;
  for (int i = 0; i < count; i++) {
    XTrapezoid *t = &geometry[i];
    t->top -= dy;
    t->bottom -= dy;
    t->left.p1.x -= dx;
    t->left.p1.y -= dy;
    t->left.p2.x -= dx;
    t->left.p2.y -= dy;
    t->right.p1.x -= dx;
    t->right.p1.y -= dy;
    t->right.p2.x -= dx;
    t->right.p2.y -= dy;
  }
}

static Picture round_mask(int w, int h, int radius, int line, XTrapezoid *geometry,
                          int count, XRenderPictFormat *format) {
  RoundMask *available = NULL;
  for (int i = 0; i < ROUND_MASK_COUNT; i++) {
    RoundMask *mask = &round_masks[i];
    if (!mask->picture) {
      available = mask;
    } else if (mask->w == w && mask->h == h && mask->radius == radius &&
               mask->line == line && mask->count == count &&
               !memcmp(mask->geometry, geometry, (size_t)count * sizeof *geometry)) {
      mask->used = ++round_mask_clock;
      return mask->picture;
    }
  }
  size_t bytes = round_mask_size(w, h);
  while (!available || round_mask_bytes + bytes > ROUND_MASK_BYTES) {
    RoundMask *oldest = round_mask_oldest();
    round_mask_discard(oldest);
    available = oldest;
  }
  Pixmap pixmap = XCreatePixmap(x11.d, x11.frame.pixels, (unsigned)w, (unsigned)h, 8);
  Picture picture = XRenderCreatePicture(x11.d, pixmap, format, 0, NULL);
  XRenderColor clear = {0}, opaque = {65535, 65535, 65535, 65535};
  XRenderFillRectangle(x11.d, PictOpSrc, picture, &clear, 0, 0, (unsigned)w,
                       (unsigned)h);
  Picture source = XRenderCreateSolidFill(x11.d, &opaque);
  XRenderCompositeTrapezoids(x11.d, PictOpOver, source, picture, format, 0, 0, geometry,
                             count);
  XRenderFreePicture(x11.d, source);
  XFreePixmap(x11.d, pixmap);
  available->w = w;
  available->h = h;
  available->radius = radius;
  available->line = line;
  available->count = count;
  available->picture = picture;
  available->used = ++round_mask_clock;
  memcpy(available->geometry, geometry, (size_t)count * sizeof *geometry);
  round_mask_bytes += bytes;
  return picture;
}

static int clip_round_trapezoids(XTrapezoid *trapezoids, int count, int y, int h,
                                 XRectangle clip) {
  int top = y > clip.y ? y : clip.y;
  int clip_end = clip.y + clip.height;
  int bottom = y + h < clip_end ? y + h : clip_end;
  if (top >= bottom) {
    return 0;
  }
  XFixed fixed_top = top * 65536, fixed_bottom = bottom * 65536;
  int visible = 0;
  for (int i = 0; i < count; i++) {
    XTrapezoid shape = trapezoids[i];
    if (shape.top < fixed_top) {
      shape.top = fixed_top;
    }
    if (shape.bottom > fixed_bottom) {
      shape.bottom = fixed_bottom;
    }
    if (shape.top < shape.bottom) {
      trapezoids[visible++] = shape;
    }
  }
  return visible;
}

static void x11_round_shape(int x, int y, int w, int h, int radius, int line,
                            unsigned long rgb, const AppClip *clip) {
  if (w <= 0 || h <= 0) {
    return;
  }
  int r = round_radius(w, h, radius);
  if (line <= 0 || line >= w / 2 + w % 2 || line >= h / 2 + h % 2) {
    line = 0;
  }
  XRectangle region = {(short)clip->x, (short)clip->y, (unsigned short)clip->w,
                       (unsigned short)clip->h};
  Picture destination = XftDrawPicture(x11.draw);
  XRenderColor color = render_color(rgb);
  unsigned alpha = style_background_alpha(rgb);
  color.red = color.red * alpha / 255;
  color.green = color.green * alpha / 255;
  color.blue = color.blue * alpha / 255;
  color.alpha = alpha * 257;
  XRenderSetPictureClipRectangles(x11.d, destination, 0, 0, &region, 1);
  if (r == 0 && line == 0) {
    XRenderFillRectangle(x11.d, PictOpOver, destination, &color, x, y, (unsigned)w,
                         (unsigned)h);
    return;
  }
  Picture fill = XRenderCreateSolidFill(x11.d, &color);
  XRenderPictFormat *format = XRenderFindStandardFormat(x11.d, PictStandardA8);
  XTrapezoid trapezoids[MAX_TRAPEZOIDS];
  int count = round_trapezoids(trapezoids, x, y, w, h, r, line);
  int bounded = w <= SHRT_MAX && h <= SHRT_MAX && x >= SHRT_MIN && y >= SHRT_MIN &&
                x <= SHRT_MAX - w && y <= SHRT_MAX - h;
  if (r && bounded && round_mask_size(w, h) <= ROUND_MASK_BYTES / 4) {
    round_mask_relative(trapezoids, count, x, y);
    Picture mask = round_mask(w, h, r, line, trapezoids, count, format);
    XRenderComposite(x11.d, PictOpOver, fill, mask, destination, 0, 0, 0, 0, x, y,
                     (unsigned)w, (unsigned)h);
  } else {
    /* Render clips the result after rasterizing its mask. Limit the mask to the
     * visible rows first, keeping the original line equations for coverage. */
    if (bounded) {
      count = clip_round_trapezoids(trapezoids, count, y, h, region);
    }
    if (count) {
      XRenderCompositeTrapezoids(x11.d, PictOpOver, fill, destination, format, 0, 0,
                                 trapezoids, count);
    }
  }
  XRenderFreePicture(x11.d, fill);
}

int x11_round_moves(int x, int y, int w, int h, int radius, int line, int dy) {
  if (w <= 0 || h <= 0) {
    return 1;
  }
  int r = round_radius(w, h, radius);
  if (!r) {
    return 1;
  }
  if (line <= 0 || line >= w / 2 + w % 2 || line >= h / 2 + h % 2) {
    line = 0;
  }
  int from = y - dy;
  if (w > SHRT_MAX || h > SHRT_MAX || x < SHRT_MIN || x > SHRT_MAX - w ||
      y < SHRT_MIN || y > SHRT_MAX - h || from < SHRT_MIN || from > SHRT_MAX - h) {
    return 0;
  }
  XTrapezoid now[MAX_TRAPEZOIDS], before[MAX_TRAPEZOIDS];
  int n = round_trapezoids(now, x, y, w, h, r, line);
  int m = round_trapezoids(before, x, from, w, h, r, line);
  if (n != m) {
    return 0;
  }
  round_mask_relative(now, n, x, y);
  round_mask_relative(before, n, x, from);
  return memcmp(now, before, (size_t)n * sizeof *now) == 0;
}

static void fill_round(int x, int y, int w, int h, int radius, unsigned long rgb,
                       const AppClip *clip) {
  x11_round_shape(x, y, w, h, radius, 0, rgb, clip);
}

static void stroke_round(int x, int y, int w, int h, int radius, int line,
                         unsigned long rgb, const AppClip *clip) {
  x11_round_shape(x, y, w, h, radius, line, rgb, clip);
}

static void draw_label(X11TextFont *font, unsigned long color, int x, int baseline,
                       const char *text, float spacing) {
  XftColor foreground = {.color = render_color(color)};
  x11_text_draw(x11.text_painter, font, &foreground, x, baseline, text, strlen(text),
                spacing);
}

void x11_appearance_changed(void) {
  x11.frame.damage.valid = 0;
}

static void text_clip_set(const XRectangle *clip) {
  cairo_reset_clip(x11.text_painter);
  cairo_rectangle(x11.text_painter, clip->x, clip->y, clip->width, clip->height);
  cairo_clip(x11.text_painter);
}

typedef struct {
  AppClip box;
  Pixmap before;
  int alpha;
} OpacityLayer;

static OpacityLayer opacity_begin(AppClip box, int alpha, GC copy) {
  Display *display = x11.d;
  Pixmap before =
      XCreatePixmap(display, x11.frame.pixels, (unsigned)box.w, (unsigned)box.h,
                    DefaultDepth(display, DefaultScreen(display)));
  XCopyArea(display, x11.frame.pixels, before, copy, box.x, box.y, (unsigned)box.w,
            (unsigned)box.h, 0, 0);
  return (OpacityLayer){box, before, alpha};
}

static void opacity_end(OpacityLayer layer, XRenderPictFormat *format,
                        Picture destination) {
  Display *display = x11.d;
  Picture before = XRenderCreatePicture(display, layer.before, format, 0, NULL);
  XRenderColor alpha = {0, 0, 0, (unsigned short)(65535 - layer.alpha)};
  Picture mask = XRenderCreateSolidFill(display, &alpha);
  /* The group has painted over the copied pixels. Restoring part of that
   * backdrop applies group opacity once, including to overlapping children. */
  XRenderComposite(display, PictOpOver, before, mask, destination, 0, 0, 0, 0,
                   layer.box.x, layer.box.y, (unsigned)layer.box.w,
                   (unsigned)layer.box.h);
  XRenderFreePicture(display, mask);
  XRenderFreePicture(display, before);
  XFreePixmap(display, layer.before);
}

static int scroll_text_ink(const App *app, AppPaint paint, AppClip clip, int *top,
                           int *bottom, int far_edge, int *repair_seam, int upper) {
  int ink = 0;
  if (paint.kind == PaintText) {
    const AppText *text = &app->text[paint.index];
    if (text->clip_w > 0) {
      clip = app_clip_intersect(
          clip, (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h});
    }
    if (clip.w > 0 && clip.h > 0 && text->text) {
      X11TextFont *font =
          resolve_font(text->font, text->size, text->weight, text->italic);
      char *masked = text->password ? text_input_mask(text->text) : NULL;
      ink = x11_text_ink_y(font, masked ? masked : text->text, text->letter_spacing,
                           text->y + font->ascent, top, bottom);
      free(masked);
    }
  } else if (paint.kind == PaintButton) {
    const AppButton *button = &app->button[paint.index];
    if (button->label) {
      X11TextFont *font =
          resolve_font(button->font, button->size, button->weight, button->italic);
      int baseline = button->y + (button->h + font->ascent - font->descent) / 2;
      ink = x11_text_ink_y(font, button->label, button->letter_spacing, baseline, top,
                           bottom);
    }
  }
  if (!ink) {
    return 0;
  }
  /* Newly clipped glyphs at the opposite edge must also be repainted. */
  if (*top < far_edge && *bottom > far_edge) {
    if (upper && *top < *repair_seam) {
      *repair_seam = *top;
    } else if (!upper && *bottom > *repair_seam) {
      *repair_seam = *bottom;
    }
  }
  *top = *top > clip.y ? *top : clip.y;
  *bottom = *bottom < clip.y + clip.h ? *bottom : clip.y + clip.h;
  return *top < *bottom;
}

/* Cairo may choose different glyph rasterization when a clip cuts through an
 * ink band. Move the seam to an uncovered row, so formerly clipped glyphs
 * are redrawn whole instead of combining two different rasterizations. */
int x11_scroll_text_strip(const App *app, AppClip port, int dy, AppClip *strip,
                          AppClip *repair) {
  const AppScrollPaint scroll = app->scrollport;
  int upper = dy > 0;
  int far_edge = upper ? port.y + port.h : port.y;
  int seam = far_edge + (upper ? dy - port.h : port.h + dy);
  int repair_seam = far_edge;

  struct InkBand {
    int top, bottom;
  };

  size_t capacity = (size_t)(scroll.end - scroll.first);
  struct InkBand *bands = capacity ? malloc(capacity * sizeof *bands) : NULL;
  if (capacity && !bands) {
    die_x11("cannot allocate scroll text bands");
  }

  int count = 0;
  for (int i = scroll.first; i < scroll.end; i++) {
    int top, bottom;
    if (scroll_text_ink(app, app->paint[i], port, &top, &bottom, far_edge, &repair_seam,
                        upper)) {
      bands[count].top = top;
      bands[count++].bottom = bottom;
    }
  }
  int previous, previous_repair;
  do {
    previous = seam;
    previous_repair = repair_seam;
    for (int i = 0; i < count; i++) {
      if (bands[i].top < seam && bands[i].bottom > seam) {
        seam = upper ? bands[i].bottom : bands[i].top;
      }
      if (bands[i].top < repair_seam && bands[i].bottom > repair_seam) {
        repair_seam = upper ? bands[i].top : bands[i].bottom;
      }
    }
  } while (seam != previous || repair_seam != previous_repair);

  free(bands);
  *strip = port;
  *repair = port;
  if (upper) {
    if (seam >= repair_seam) {
      return 0;
    }
    strip->h = seam - port.y;
    repair->y = repair_seam;
    repair->h = far_edge - repair_seam;
  } else {
    if (repair_seam >= seam) {
      return 0;
    }
    strip->y = seam;
    strip->h = port.y + port.h - seam;
    repair->h = repair_seam - far_edge;
  }
  return 1;
}

static void paint_line(const AppText *line) {
  cairo_t *cr = x11.text_painter;
  cairo_save(cr);
  if (line->clip_w > 0) {
    cairo_rectangle(cr, line->clip_x, line->clip_y, line->clip_w, line->clip_h);
    cairo_clip(cr);
  }
  char *masked = line->password ? text_input_mask(line->text) : NULL;
  const char *value = masked ? masked : line->text;
  X11TextFont *f = resolve_font(line->font, line->size, line->weight, line->italic);
  draw_label(f, line->color, line->x, line->y + f->ascent, value, line->letter_spacing);
  if (line->decoration && value) {
    /* Underline sits just under the baseline; the strike crosses the
     * upper part of the x-height. The text painter keeps the clip. */
    unsigned long ink = line->decoration_color;
    XRenderColor rgb = render_color(ink);
    cairo_set_source_rgba(x11.text_painter, rgb.red / 65535.0, rgb.green / 65535.0,
                          rgb.blue / 65535.0, rgb.alpha / 65535.0);
    int text_width = x11_text_width(f, value, strlen(value), line->letter_spacing);
    if (line->decoration & DECORATION_UNDERLINE) {
      cairo_rectangle(x11.text_painter, line->x,
                      line->y + f->ascent + f->descent / 2 + 1, text_width, 1);
      cairo_fill(x11.text_painter);
    }
    if (line->decoration & DECORATION_LINE_THROUGH) {
      cairo_rectangle(x11.text_painter, line->x, line->y + f->ascent - f->ascent / 3,
                      text_width, 1);
      cairo_fill(x11.text_painter);
    }
  }
  free(masked);
  cairo_restore(cr);
}

static void local_clip(cairo_t *cr, const AppPaint *p) {
  if (p->clipped) {
    /* Overflow can be unbounded on just one axis. Limit those coordinates
     * before Cairo converts the transformed path to fixed point. */
    double left, top, right, bottom;
    cairo_clip_extents(cr, &left, &top, &right, &bottom);
    left = fmax(floor(left), p->clip.x);
    top = fmax(floor(top), p->clip.y);
    right = fmin(ceil(right), (double)p->clip.x + p->clip.w);
    bottom = fmin(ceil(bottom), (double)p->clip.y + p->clip.h);
    cairo_rectangle(cr, left, top, fmax(0, right - left), fmax(0, bottom - top));
    cairo_clip(cr);
  }
  if (p->shape_count) {
    const AppShape *shape = &p->shape;
    if (shape->kind == APP_SHAPE_CIRCLE && shape->w > 0 && shape->h > 0) {
      cairo_save(cr);
      cairo_translate(cr, shape->x + shape->w / 2.0, shape->y + shape->h / 2.0);
      cairo_scale(cr, shape->w / 2.0, shape->h / 2.0);
      cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
      cairo_restore(cr);
    } else {
      x11_round_path(cr, shape->x, shape->y, shape->w, shape->h, shape->radius);
    }
    cairo_clip(cr);
  }
}

/* Native theme, SVG and 3D providers draw over an opaque X visual. Recover
 * their premultiplied pixels without including the window behind them:
 * over black gives source RGB, over white adds (1 - alpha) to each channel. */
static void transform_provider(cairo_t *cr, AppClip box, const AppImage *source,
                               AppAppearance appearance, unsigned long *foreground) {
  if (box.w <= 0 || box.h <= 0) {
    return;
  }
  if (box.w > 16384 || box.h > 16384 || (long long)box.w * box.h > 16777216) {
    die_x11("transformed provider surface exceeds 16 megapixels");
  }
  Display *d = x11.d;
  int screen = DefaultScreen(d);
  AppClip area = {0, 0, box.w, box.h};
  Pixmap target =
      XCreatePixmap(d, x11.frame.pixels, box.w, box.h, DefaultDepth(d, screen));
  cairo_surface_t *surface =
      cairo_xlib_surface_create(d, target, DefaultVisual(d, screen), box.w, box.h);
  cairo_surface_t *samples[2];
  for (int white = 0; white < 2; white++) {
    cairo_t *base = cairo_create(surface);
    cairo_set_source_rgb(base, white, white, white);
    cairo_paint(base);
    cairo_destroy(base);
    cairo_surface_flush(surface);
    if (source) {
      AppImage image = *source;
      image.x = image.y = 0;
      if (image.svg && draw_svg) {
        draw_svg(d, target, &image, box.w, box.h, &area);
      } else if (image.scene3d && draw_scene3d) {
        draw_scene3d(d, target, &image, &area);
      } else {
        die_x11("transformed image renderer is unavailable");
      }
    } else if (draw_appearance) {
      draw_appearance(appearance_state, d, target, box.w, box.h, area, area, appearance,
                      foreground);
    } else {
      die_x11("transformed control appearance provider is unavailable");
    }
    cairo_surface_mark_dirty(surface);
    samples[white] = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, box.w, box.h);
    cairo_t *copy = cairo_create(samples[white]);
    cairo_set_source_surface(copy, surface, 0, 0);
    cairo_paint(copy);
    if (cairo_status(copy) != CAIRO_STATUS_SUCCESS) {
      die_x11("cannot read transformed provider surface");
    }
    cairo_destroy(copy);
    cairo_surface_flush(samples[white]);
  }
  cairo_surface_destroy(surface);
  XFreePixmap(d, target);
  uint32_t *black = (uint32_t *)cairo_image_surface_get_data(samples[0]);
  uint32_t *white = (uint32_t *)cairo_image_surface_get_data(samples[1]);
  for (int i = 0; i < box.w * box.h; i++) {
    unsigned alpha = 255 - ((white[i] & 255) - (black[i] & 255));
    black[i] = (black[i] & 0xffffff) | (alpha << 24);
  }
  cairo_surface_mark_dirty(samples[0]);
  cairo_set_source_surface(cr, samples[0], box.x, box.y);
  cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
  cairo_rectangle(cr, box.x, box.y, box.w, box.h);
  cairo_fill(cr);
  cairo_surface_destroy(samples[0]);
  cairo_surface_destroy(samples[1]);
}

static void paint_transformed(const App *app, const AppPaint *command) {
  cairo_t *cr = x11.text_painter;
  int i = command->index;
  cairo_save(cr);
  local_clip(cr, command);
  if (command->kind == PaintText) {
    paint_line(&app->text[i]);
  } else if (command->kind == PaintImage) {
    const AppImage *image = &app->image[i];
    if (image->svg || image->scene3d) {
      transform_provider(cr, (AppClip){image->x, image->y, image->w, image->h}, image,
                         (AppAppearance){0}, NULL);
    } else if (draw_image) {
      draw_image(x11.d, x11.frame.pixels, image, NULL, cr);
    } else {
      die_x11("transformed bitmap renderer is unavailable");
    }
  } else if (command->kind == PaintRect || command->kind == PaintButton) {
    const AppButton *button = command->kind == PaintButton ? &app->button[i] : NULL;
    AppRect face;
    const AppRect *r;
    unsigned long foreground = 0;
    if (button) {
      face = (AppRect){.x = button->x,
                       .y = button->y,
                       .w = button->w,
                       .h = button->h,
                       .color = button->color,
                       .radius = button->radius,
                       .border = button->border,
                       .border_color = button->border_color,
                       .shadows = button->shadows,
                       .css_box = button->css_box,
                       .background_gradient = button->background_gradient,
                       .appearance = button->appearance};
      foreground = button->foreground;
      r = &face;
    } else {
      r = &app->rect[i];
    }
    if (r->appearance.kind) {
      transform_provider(cr, (AppClip){r->x, r->y, r->w, r->h}, NULL, r->appearance,
                         button ? &foreground : NULL);
    } else if (!x11_transformed_box(cr, r)) {
      die_x11("cannot rasterize transformed CSS box");
    }
    if (button && button->label) {
      X11TextFont *font =
          resolve_font(button->font, button->size, button->weight, button->italic);
      int width = x11_text_width(font, button->label, strlen(button->label),
                                 button->letter_spacing);
      draw_label(font, foreground, r->x + (r->w - width) / 2,
                 r->y + (r->h + font->ascent - font->descent) / 2, button->label,
                 button->letter_spacing);
    }
  } else {
    die_x11("unsupported transformed paint kind %d", command->kind);
  }
  cairo_restore(cr);
  if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
    die_x11("transformed paint failed: %s", cairo_status_to_string(cairo_status(cr)));
  }
}

static void paint_region(const App *a, const AppClip *damage) {
  cairo_surface_t *text_surface = cairo_xlib_surface_create(
      x11.d, x11.frame.pixels, DefaultVisual(x11.d, DefaultScreen(x11.d)), a->w, a->h);
  x11.text_painter = cairo_create(text_surface);
  XRectangle clip = {damage->x, damage->y, (unsigned short)damage->w,
                     (unsigned short)damage->h};
  XSetClipRectangles(x11.d, x11.gc, 0, 0, &clip, 1, Unsorted);
  XftDrawSetClipRectangles(x11.draw, 0, 0, &clip, 1);
  text_clip_set(&clip);
  AppClip active = *damage;
  XSetForeground(x11.d, x11.gc, get_pixel(a->bg));
  XFillRectangle(x11.d, x11.frame.pixels, x11.gc, damage->x, damage->y,
                 (unsigned)damage->w, (unsigned)damage->h);
  int depth = 0, max_depth = 0;
  for (int at = 0; at < a->npaint; at++) {
    if (a->paint[at].kind == PaintOpacityBegin) {
      if (++depth > max_depth) {
        max_depth = depth;
      }
    } else if (a->paint[at].kind == PaintOpacityEnd) {
      depth--;
    }
  }
  OpacityLayer *opacity =
      max_depth ? malloc((size_t)max_depth * sizeof *opacity) : NULL;
  if (max_depth && !opacity) {
    die_x11("cannot allocate opacity layers");
  }
  int opacity_depth = 0, transforms = 0;
  GC opacity_copy = NULL;
  XRenderPictFormat *opacity_format = NULL;
  Picture opacity_destination = None;
  const AppEditor *editor = &a->editor;
  for (int at = 0; at <= a->npaint; at++) {
    if (editor->visible && at == editor->paint_after &&
        (!editor->transformed || app_transform_determinant(editor->transform))) {
      X11TextFont *font =
          resolve_font(editor->font, editor->size, editor->weight, editor->italic);
      XftColor selected = {.color = render_color(editor->selection_color)};
      cairo_save(x11.text_painter);
      text_clip_set(&clip);
      cairo_surface_mark_dirty(text_surface);
      x11_text_field_draw(x11.text_painter, font, &selected, editor, resolve_font);
      cairo_surface_flush(text_surface);
      cairo_restore(x11.text_painter);
    }
    if (at == a->npaint) {
      break;
    }
    if (!ui_paint_intersects(&x11.frame.damage, at, damage)) {
      continue;
    }
    AppPaint command = a->paint[at];
    if (command.kind == PaintTransformBegin) {
      if (app_transform_group(&command)) {
        cairo_t *cr = x11.text_painter;
        cairo_save(cr);
        if (!transforms++) {
          cairo_surface_mark_dirty(text_surface);
          text_clip_set(&clip);
        }
        local_clip(cr, &command);
        const float *m = command.transform;
        cairo_matrix_t matrix = {m[0], m[1], m[2], m[3], m[4], m[5]};
        cairo_transform(cr, &matrix);
      }
      continue;
    }
    if (command.kind == PaintTransformEnd) {
      cairo_restore(x11.text_painter);
      if (!--transforms) {
        cairo_surface_flush(text_surface);
      }
      continue;
    }
    if (command.kind == PaintOpacityBegin) {
      if (!opacity_copy) {
        opacity_copy = XCreateGC(x11.d, x11.frame.pixels, 0, NULL);
        opacity_format =
            XRenderFindVisualFormat(x11.d, DefaultVisual(x11.d, DefaultScreen(x11.d)));
        opacity_destination =
            XRenderCreatePicture(x11.d, x11.frame.pixels, opacity_format, 0, NULL);
      }
      AppClip box = app_clip_intersect(*damage, x11.frame.damage.paints[at].box);
      cairo_surface_flush(text_surface);
      opacity[opacity_depth++] = opacity_begin(box, command.index, opacity_copy);
      continue;
    }
    if (command.kind == PaintOpacityEnd) {
      cairo_surface_flush(text_surface);
      opacity_end(opacity[--opacity_depth], opacity_format, opacity_destination);
      cairo_surface_mark_dirty(text_surface);
      continue;
    }
    if (transforms) {
      paint_transformed(a, &command);
      continue;
    }
    AppClip paint_clip =
        command.clipped ? app_clip_intersect(*damage, command.clip) : *damage;
    if (paint_clip.w <= 0 || paint_clip.h <= 0) {
      continue;
    }
    int i = command.index;
    AppClip area = paint_clip;
    /* A shape clip is not a rectangle, so each merged run of rows with the
     * same covered span becomes one clipped paint. */
    for (int run_y = paint_clip.y; run_y <= area.y + area.h;) {
      if (command.shape_count) {
        int span_x = 0, span_w = 0;
        if (!ui_shape_row(&command.shape, run_y, area.x, area.x + area.w, &span_x,
                          &span_w)) {
          run_y++;
          continue;
        }
        int bottom = run_y + 1;
        while (bottom < area.y + area.h) {
          int next_x = 0, next_w = 0;
          if (!ui_shape_row(&command.shape, bottom, area.x, area.x + area.w, &next_x,
                            &next_w) ||
              next_x != span_x || next_w != span_w) {
            break;
          }
          bottom++;
        }
        paint_clip = (AppClip){span_x, run_y, span_w, bottom - run_y};
        run_y = bottom;
      } else {
        run_y = area.y + area.h + 1;
      }
      XRectangle command_clip = {paint_clip.x, paint_clip.y,
                                 (unsigned short)paint_clip.w,
                                 (unsigned short)paint_clip.h};
      if (memcmp(&active, &paint_clip, sizeof active)) {
        XSetClipRectangles(x11.d, x11.gc, 0, 0, &command_clip, 1, Unsorted);
        XftDrawSetClipRectangles(x11.draw, 0, 0, &command_clip, 1);
        text_clip_set(&command_clip);
        active = paint_clip;
      }
      if (command.kind == PaintBackdrop) {
        unsigned int paint = (unsigned int)i, alpha = (paint & 255) * 257;
        XRenderColor color = {(unsigned short)(((paint >> 24) & 255) * alpha / 255),
                              (unsigned short)(((paint >> 16) & 255) * alpha / 255),
                              (unsigned short)(((paint >> 8) & 255) * alpha / 255),
                              (unsigned short)alpha};
        XRenderFillRectangle(x11.d, PictOpOver, XftDrawPicture(x11.draw), &color, 0, 0,
                             a->w, a->h);
      } else if (command.kind == PaintRect) {
        const AppRect *r = &a->rect[i];
        if (r->appearance.kind) {
          if (!draw_appearance) {
            die_x11("native control appearance provider is unavailable");
          }
          draw_appearance(appearance_state, x11.d, x11.frame.pixels, a->w, a->h,
                          (AppClip){r->x, r->y, r->w, r->h}, paint_clip, r->appearance,
                          NULL);
          continue;
        }
        x11_shadows_draw(x11.d, XftDrawPicture(x11.draw), &r->shadows, r->x, r->y, r->w,
                         r->h, r->radius, &paint_clip);
        if (!r->css_box.active && r->color != STYLE_TRANSPARENT) {
          fill_round(r->x, r->y, r->w, r->h, r->radius, r->color, &paint_clip);
        }
        if ((r->background_gradient || r->css_box.active) &&
            !x11_gradient_draw(x11.d, x11.frame.pixels, a->w, a->h, r, &paint_clip)) {
          die_x11("gradient painting failed");
        }
        if (!r->css_box.active && r->border) {
          stroke_round(r->x, r->y, r->w, r->h, r->radius, r->border, r->border_color,
                       &paint_clip);
        }
      } else if (command.kind == PaintText) {
        paint_line(&a->text[i]);
      } else if (command.kind == PaintButton) {
        const AppButton *b = &a->button[i];
        X11TextFont *f = resolve_font(b->font, b->size, b->weight, b->italic);
        unsigned long foreground = b->foreground;
        if (b->appearance.kind) {
          if (!draw_appearance) {
            die_x11("native control appearance provider is unavailable");
          }
          draw_appearance(appearance_state, x11.d, x11.frame.pixels, a->w, a->h,
                          (AppClip){b->x, b->y, b->w, b->h}, paint_clip, b->appearance,
                          &foreground);
        } else {
          x11_shadows_draw(x11.d, XftDrawPicture(x11.draw), &b->shadows, b->x, b->y,
                           b->w, b->h, b->radius, &paint_clip);
          if (b->css_box.active) {
            AppRect face = {.x = b->x,
                            .y = b->y,
                            .w = b->w,
                            .h = b->h,
                            .color = b->color,
                            .css_box = b->css_box,
                            .background_gradient = b->background_gradient};
            if (!x11_gradient_draw(x11.d, x11.frame.pixels, a->w, a->h, &face,
                                   &paint_clip)) {
              die_x11("CSS button border painting failed");
            }
          }
          if (!b->css_box.active && b->color != STYLE_TRANSPARENT) {
            fill_round(b->x, b->y, b->w, b->h, b->radius, b->color, &paint_clip);
          }
          if (!b->css_box.active && b->border) {
            stroke_round(b->x, b->y, b->w, b->h, b->radius, b->border, b->border_color,
                         &paint_clip);
          }
        }
        if (b->label) {
          int tw;
          tw = text_font_width(
              (TextFont){b->font, b->size, b->weight, b->italic, b->letter_spacing},
              b->label);
          int tx = b->x + (b->w - tw) / 2;
          int ty = b->y + (b->h + f->ascent - f->descent) / 2;
          draw_label(f, foreground, tx, ty, b->label, b->letter_spacing);
        }
      } else if (command.kind == PaintImage) {
        if (a->image[i].scene3d) {
          if (!draw_scene3d) {
            die_x11("3D renderer module is unavailable");
          }
          draw_scene3d(x11.d, x11.frame.pixels, &a->image[i], &paint_clip);
          continue;
        }
        if (a->image[i].svg) {
          if (!draw_svg) {
            die_x11("SVG renderer module is unavailable");
          }
          draw_svg(x11.d, x11.frame.pixels, &a->image[i], a->w, a->h, &paint_clip);
          continue;
        }
        if (!draw_image) {
          die_x11("image renderer module is unavailable");
        }
        draw_image(x11.d, x11.frame.pixels, &a->image[i], &paint_clip, NULL);
      }
      if (!command.shape_count) {
        break;
      }
    }
  }
  free(opacity);
  if (opacity_copy) {
    XRenderFreePicture(x11.d, opacity_destination);
    XFreeGC(x11.d, opacity_copy);
  }
  XSetClipRectangles(x11.d, x11.gc, 0, 0, &clip, 1, Unsorted);
  XftDrawSetClipRectangles(x11.draw, 0, 0, &clip, 1);
  text_clip_set(&clip);
  XftDrawSetClip(x11.draw, NULL);
  cairo_destroy(x11.text_painter);
  x11.text_painter = NULL;
  cairo_surface_destroy(text_surface);
}

void platform_redraw(const App *a) {
  if (prune_images) {
    prune_images(x11.d, a);
  }
  int changed = x11_frame_begin(&x11.frame, a);
  if (!changed) {
    x11_frame_present(&x11.frame, x11.d, x11.win, x11.gc, 0);
    return;
  }
  if (x11.frame.scroll_dx) {
    AppClip area = x11.frame.scroll_area;
    int dx = x11.frame.scroll_dx;
    int to = area.x + (dx > 0 ? dx : 0);
    XSetClipMask(x11.d, x11.gc, None);
    XCopyArea(x11.d, x11.frame.pixels, x11.frame.pixels, x11.gc, to - dx, area.y,
              (unsigned)(area.w - abs(dx)), (unsigned)area.h, to, area.y);
  }
  if (x11.frame.scroll_dy) {
    AppClip area = x11.frame.scroll_area;
    int dy = x11.frame.scroll_dy;
    int to = area.y + (dy > 0 ? x11.frame.clip.h : x11.frame.scroll_repair.h);
    int overlap = area.h - x11.frame.clip.h - x11.frame.scroll_repair.h;
    if (overlap > 0) {
      XSetClipMask(x11.d, x11.gc, None);
      XCopyArea(x11.d, x11.frame.pixels, x11.frame.pixels, x11.gc, area.x, to - dy,
                (unsigned)area.w, (unsigned)overlap, area.x, to);
    }
  }
  paint_region(a, &x11.frame.clip);
  if (x11.frame.scroll_repair.h > 0) {
    paint_region(a, &x11.frame.scroll_repair);
  }
  x11_frame_present(&x11.frame, x11.d, x11.win, x11.gc, 1);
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
        x11.frame.exposed = 1;
        if (e.xexpose.count == 0) {
          ev |= PlatformExpose;
        }
      } else if (e.type == UnmapNotify || e.type == MapNotify) {
        /* X tiles a background pixmap into any exposed space as a window grows.
         * Retain it only while hidden, for an immediate repaint on remap. An
         * embedded window can be hidden by either it or its parent unmapping. */
        Window target = e.type == UnmapNotify ? e.xunmap.window : e.xmap.window;
        unsigned bit = target == x11.win ? 1 : target == embed_parent ? 2 : 0;
        if (bit && e.type == UnmapNotify) {
          x11.frame.unmapped |= bit;
          if (x11.frame.damage.valid) {
            XSetWindowBackgroundPixmap(x11.d, x11.win, x11.frame.pixels);
          }
        } else if (x11.frame.unmapped & bit) {
          x11.frame.unmapped &= ~bit;
          if (!x11.frame.unmapped) {
            XSetWindowBackground(x11.d, x11.win, get_pixel(x11.background));
          }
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
            x11.frame.exposed = 1;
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
    if (timeout_ms && prepare_image && prepare_image(x11.d, x11.win)) {
      return 0;
    }
    struct pollfd watch[2 + WAKE_SLOTS] = {{.fd = fd, .events = POLLIN},
                                           {.fd = service_listener, .events = POLLIN}};
    for (int i = 0; i < wake_count; i++) {
      watch[2 + i] = (struct pollfd){.fd = wake_descriptors[i], .events = POLLIN};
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
    if (poll(watch, (nfds_t)(2 + wake_count), wait) <= 0) {
      return 0;
    }
    for (int i = 0; i < wake_count; i++) {
      if (watch[2 + i].revents) {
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
  if (close_images) {
    close_images(x11.d);
  }
  x11_shadows_close(x11.d);
  x11_gradient_close();
  for (int i = 0; i < ROUND_MASK_COUNT; i++) {
    round_mask_discard(&round_masks[i]);
  }
  round_mask_clock = 0;
  free(x11.committed_text);
  free(x11.title);
  for (int i = 0; i < MAX_FONTS; i++) {
    x11_text_font_close(x11.fonts[i].font);
  }
  x11_frame_close(&x11.frame, x11.d);
  if (x11.ic) {
    XDestroyIC(x11.ic);
  }
  if (x11.im) {
    XCloseIM(x11.im);
  }
  if (x11.gc) {
    XFreeGC(x11.d, x11.gc);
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
