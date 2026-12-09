#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <locale.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <poll.h>

#include "platform.h"
#include "appearance.h"
#include "clipboard.h"
#include "images.h"
#include "svg.h"
#include "scene3d.h"
#include "text_field.h"
#include "frame.h"
#include "shadows.h"
#include "../../ui/text_layout.h"
#include <math.h>
#include "../../ui/text_input.h"

#include <X11/cursorfont.h>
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

static void (*draw_image)(Display *, Drawable, const AppImage *, const AppClip *);
static void (*close_images)(Display *);
static void (*prune_images)(Display *, const App *);
static X11AppearanceDraw draw_appearance;
static void *appearance_state;

void x11_appearance_host(X11AppearanceDraw draw, void *state) {
  draw_appearance = draw;
  appearance_state = state;
}

void x11_image_host(void (*draw)(Display *, Drawable, const AppImage *,
                                 const AppClip *),
                    void (*prune)(Display *, const App *), void (*close)(Display *)) {
  draw_image = draw;
  prune_images = prune;
  close_images = close;
}

typedef struct {
  unsigned long rgb;
  unsigned long pixel;
} ColorEntry;

static struct {
  Display *d;
  Window win;
  XIM im;
  XIC ic;
  unsigned modifiers;
  Cursor cursors[5];
  int cursor;
  char *committed_text;
  int committed_capacity;
  GC gc;
  Atom wm_delete;
  Colormap cmap;
  int w, h;
  XftDraw *draw;
  X11Frame frame;
  XftFont *xfonts[MAX_FONTS];
  int xfont_stack[MAX_FONTS];
  int xfont_size[MAX_FONTS];
  int xfont_weight[MAX_FONTS];
  int xfont_italic[MAX_FONTS];
  int nxfont;
  int nfontstacks;
  int fontstack_len[64];
  char fontstacks[64][8][64];
  unsigned long font_sig;
  int font_sig_valid;
  ColorEntry colors[MAX_COLORS];
  int ncolors;
  int nbutton;
  unsigned long buttons[MAX_BUTTON];
  unsigned long button_borders[MAX_BUTTON];
  int nrect;
  unsigned long rects[MAX_RECT];
  unsigned long rect_borders[MAX_RECT];
  unsigned long whitepixel;
  XftColor xftcolors[MAX_COLORS];
  unsigned long xftkeys[MAX_COLORS];
  int nxftcolor;
} x11;

static _Noreturn void die_x11(const char *fmt, ...) {
  va_list ap;

  fprintf(stderr, "x11: ");
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}

/* CSS generic families always resolve through fontconfig aliases; named
 * families must actually match, otherwise the next family is tried. */
static int is_generic_family(const char *fam) {
  static const char *generics[] = {
      "sans-serif",   "serif",      "monospace", "cursive",
      "fantasy",      "system-ui",  "ui-serif",  "ui-sans-serif",
      "ui-monospace", "ui-rounded", NULL};

  for (int i = 0; generics[i]; i++) {
    if (!strcasecmp(fam, generics[i])) {
      return 1;
    }
  }
  return 0;
}

/* Returns 1 and fills the real family name when the requested family matched. */
static int fc_resolve_family(const char *want, int size, int weight, int italic,
                             char *resolved, size_t cap) {
  FcPattern *pat = FcPatternCreate();
  FcPattern *m;
  FcResult res = FcResultMatch;
  FcChar8 *fam = NULL;
  int ok = 0;

  if (!pat) {
    return 0;
  }
  FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)want);
  FcPatternAddDouble(pat, FC_PIXEL_SIZE, (double)size);
  FcPatternAddInteger(pat, FC_WEIGHT,
                      FcWeightFromOpenType(weight == 1    ? 700
                                           : weight >= 10 ? weight * 10
                                                          : 400));
  if (italic) {
    FcPatternAddInteger(pat, FC_SLANT, FC_SLANT_ITALIC);
  }
  FcConfigSubstitute(NULL, pat, FcMatchPattern);
  FcDefaultSubstitute(pat);
  m = FcFontMatch(NULL, pat, &res);
  FcPatternDestroy(pat);
  if (m && res == FcResultMatch &&
      FcPatternGetString(m, FC_FAMILY, 0, &fam) == FcResultMatch && fam) {
    snprintf(resolved, cap, "%s", (const char *)fam);
    ok = strcasecmp(want, (const char *)fam) == 0;
  }
  if (m) {
    FcPatternDestroy(m);
  }
  return ok;
}

/* CSS sizes are pixels, independent of the display's point-size DPI setting.
 * Resolve one CSS font stack entry to an Xft font. Stack 0 is the reserved
 * empty stack (system default); otherwise try each family in order, then the
 * fontconfig generic "sans-serif", then an empty pattern (system default). */
static XftFont *resolve_font(int stack, int size, int weight, int italic) {
  char pat[128];
  char resolved[64];
  int scr = DefaultScreen(x11.d);
  XftFont *f = NULL;
  int slot;
  int fc_weight = FcWeightFromOpenType(weight == 1    ? 700
                                       : weight >= 10 ? weight * 10
                                                      : 400);
  char weight_pattern[32];
  snprintf(weight_pattern, sizeof weight_pattern, ":weight=%d", fc_weight);

  for (int i = 0; i < x11.nxfont; i++) {
    if (x11.xfont_stack[i] == stack && x11.xfont_size[i] == size &&
        x11.xfont_weight[i] == weight && x11.xfont_italic[i] == italic) {
      return x11.xfonts[i];
    }
  }
  if (x11.nxfont >= MAX_FONTS) {
    die_x11("font cache exhausted");
  }
  slot = x11.nxfont;
  if (stack > 0 && stack < x11.nfontstacks) {
    for (int fam = 0; fam < x11.fontstack_len[stack] && !f; fam++) {
      const char *want = x11.fontstacks[stack][fam];
      if (is_generic_family(want)) {
        snprintf(pat, sizeof pat, "%s:pixelsize=%d%s%s", want, size, weight_pattern,
                 italic ? ":slant=100" : "");
        f = XftFontOpenName(x11.d, scr, pat);
      } else if (fc_resolve_family(want, size, weight, italic, resolved,
                                   sizeof resolved)) {
        snprintf(pat, sizeof pat, "%s:pixelsize=%d%s%s", resolved, size, weight_pattern,
                 italic ? ":slant=100" : "");
        f = XftFontOpenName(x11.d, scr, pat);
      }
    }
  }
  if (!f) {
    snprintf(pat, sizeof pat, "sans-serif:pixelsize=%d%s%s", size, weight_pattern,
             italic ? ":slant=100" : "");
    f = XftFontOpenName(x11.d, scr, pat);
  }
  if (!f) {
    f = XftFontOpenName(x11.d, scr, "");
  }
  if (!f) {
    die_x11("cannot open any font");
  }
  x11.xfonts[slot] = f;
  x11.xfont_stack[slot] = stack;
  x11.xfont_size[slot] = size;
  x11.xfont_weight[slot] = weight;
  x11.xfont_italic[slot] = italic;
  x11.nxfont++;
  return f;
}

/* Layout measures text before the first apply, so the font table can change
 * after fonts were cached; a signature change clears the cache. */
static unsigned long font_table_sig(const App *a) {
  unsigned long h = 2166136261ul;

  for (int i = 0; i < a->nfontstacks; i++) {
    h = (h * 16777619ul) ^ (unsigned long)a->fontstack_len[i];
    for (int j = 0; j < a->fontstack_len[i]; j++) {
      for (const char *s = a->fontstacks[i][j]; *s; s++) {
        h = (h * 16777619ul) ^ (unsigned char)*s;
      }
    }
  }
  return h;
}

static XftColor *xft_color(unsigned long rgb) {
  XRenderColor rc;
  XftColor *slot;
  int scr = DefaultScreen(x11.d);

  for (int i = 0; i < x11.nxftcolor; i++) {
    if (x11.xftkeys[i] == rgb) {
      return &x11.xftcolors[i];
    }
  }
  if (x11.nxftcolor >= MAX_COLORS) {
    die_x11("xft color cache exhausted");
  }
  rc.red = (unsigned short)(((rgb >> 16) & 0xFF) * 257);
  rc.green = (unsigned short)(((rgb >> 8) & 0xFF) * 257);
  rc.blue = (unsigned short)((rgb & 0xFF) * 257);
  rc.alpha = 0xFFFF;
  slot = &x11.xftcolors[x11.nxftcolor];
  if (!XftColorAllocValue(x11.d, DefaultVisual(x11.d, scr), DefaultColormap(x11.d, scr),
                          &rc, slot)) {
    die_x11("cannot allocate xft color");
  }
  x11.xftkeys[x11.nxftcolor] = rgb;
  x11.nxftcolor++;
  return slot;
}

int platform_text_width(int font, int size, int weight, int italic, const char *s) {
  XGlyphInfo ext;
  XftFont *f = resolve_font(font, size, weight, italic);

  XftTextExtentsUtf8(x11.d, f, (const FcChar8 *)s, (int)strlen(s), &ext);
  return ext.xOff;
}

int platform_text_height(int font, int size, int weight, int italic) {
  XftFont *f = resolve_font(font, size, weight, italic);

  return f->ascent + f->descent;
}

static unsigned long get_pixel(unsigned long rgb) {
  XColor c;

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
  x11.whitepixel = get_pixel(0xFFFFFF);

  swa.background_pixel = get_pixel(a->bg);
  swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask |
                   ButtonReleaseMask | PointerMotionMask | LeaveWindowMask |
                   FocusChangeMask | PropertyChangeMask;
  x11.win = XCreateWindow(x11.d, RootWindow(x11.d, scr), 0, 0, (unsigned)a->w,
                          (unsigned)a->h, 0, CopyFromParent, InputOutput,
                          CopyFromParent, CWBackPixel | CWEventMask, &swa);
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
  XSetICFocus(x11.ic);
  XStoreName(x11.d, x11.win, a->title);
  x11.wm_delete = XInternAtom(x11.d, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(x11.d, x11.win, &x11.wm_delete, 1);
  x11.gc = XCreateGC(x11.d, x11.win, 0, NULL);
  XSetGraphicsExposures(x11.d, x11.gc, False);

  XMapWindow(x11.d, x11.win);
  if (platform_apply(a) < 0) {
    platform_close();
    return 0;
  }
  return 1;
}

int platform_apply(const App *a) {
  unsigned long buttons[MAX_BUTTON];
  unsigned long button_borders[MAX_BUTTON];
  unsigned long rects[MAX_RECT];
  unsigned long rect_borders[MAX_RECT];
  unsigned long bg;

  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return -1;
  }

  for (int i = 0; i < a->nbutton; i++) {
    buttons[i] = get_pixel(a->button[i].color);
    button_borders[i] = get_pixel(a->button[i].border_color);
  }
  for (int i = 0; i < a->nrect; i++) {
    rects[i] = get_pixel(a->rect[i].color);
    rect_borders[i] = get_pixel(a->rect[i].border_color);
  }
  bg = get_pixel(a->bg);

  memcpy(x11.buttons, buttons, sizeof buttons);
  memcpy(x11.button_borders, button_borders, sizeof button_borders);
  memcpy(x11.rects, rects, sizeof rects);
  memcpy(x11.rect_borders, rect_borders, sizeof rect_borders);
  x11.nfontstacks = a->nfontstacks;
  memcpy(x11.fontstack_len, a->fontstack_len, sizeof x11.fontstack_len);
  memcpy(x11.fontstacks, a->fontstacks, sizeof x11.fontstacks);
  {
    unsigned long sig = font_table_sig(a);
    if (!x11.font_sig_valid || sig != x11.font_sig) {
      for (int i = 0; i < x11.nxfont; i++) {
        if (x11.xfonts[i]) {
          XftFontClose(x11.d, x11.xfonts[i]);
        }
      }
      memset(x11.xfonts, 0, sizeof x11.xfonts);
      x11.nxfont = 0;
      x11.font_sig = sig;
      x11.font_sig_valid = 1;
    }
  }
  x11.nbutton = a->nbutton;
  x11.nrect = a->nrect;

  if (a->cursor >= 0 && a->cursor < 5 && a->cursor != x11.cursor) {
    static const unsigned shapes[] = {XC_left_ptr, XC_hand2, XC_xterm,
                                      XC_sb_h_double_arrow, XC_X_cursor};
    if (!x11.cursors[a->cursor]) {
      x11.cursors[a->cursor] = XCreateFontCursor(x11.d, shapes[a->cursor]);
    }
    XDefineCursor(x11.d, x11.win, x11.cursors[a->cursor]);
    x11.cursor = a->cursor;
  }
  XStoreName(x11.d, x11.win, a->title);
  if (a->w != x11.w || a->h != x11.h) {
    XResizeWindow(x11.d, x11.win, (unsigned)a->w, (unsigned)a->h);
    x11.w = a->w;
    x11.h = a->h;
  }
  XSetWindowBackground(x11.d, x11.win, bg);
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

static Picture solid_picture(unsigned long rgb) {
  XRenderColor color = {(unsigned short)(((rgb >> 16) & 255) * 257),
                        (unsigned short)(((rgb >> 8) & 255) * 257),
                        (unsigned short)((rgb & 255) * 257), 0xffff};

  return XRenderCreateSolidFill(x11.d, &color);
}

static void x11_round_shape(int x, int y, int w, int h, int radius, int line,
                            unsigned long rgb, const AppClip *clip) {
  XTrapezoid trapezoids[MAX_TRAPEZOIDS];
  XTrapezoid *out = trapezoids;
  XRectangle region = {(short)clip->x, (short)clip->y, (unsigned short)clip->w,
                       (unsigned short)clip->h};
  Picture fill;
  double inner;
  int r;

  if (w <= 0 || h <= 0) {
    return;
  }
  r = round_radius(w, h, radius);
  if (line <= 0) {
    if (r == 0) {
      XFillRectangle(x11.d, x11.frame.pixels, x11.gc, x, y, (unsigned)w, (unsigned)h);
      return;
    }
    push_strip(&out, x + r, y, x + w - r, y + r);
    push_strip(&out, x + r, y + h - r, x + w - r, y + h);
    push_strip(&out, x + r, y + r, x + w - r, y + h - r);
    push_strip(&out, x, y + r, x + r, y + h - r);
    push_strip(&out, x + w - r, y + r, x + w, y + h - r);
    round_arcs(&out, x + r, y + r, x + w - r, y + h - r, r, 0);
  } else {
    if (2 * line >= w || 2 * line >= h) {
      /* Border wider than the shape: it consumes the interior. */
      x11_round_shape(x, y, w, h, r, 0, rgb, clip);
      return;
    }
    if (r == 0) {
      /* Sharp corners stroke as four inside bands; the centered
         XDrawRectangle this replaced protruded past the shape. */
      push_strip(&out, x, y, x + w, y + line);
      push_strip(&out, x, y + h - line, x + w, y + h);
      push_strip(&out, x, y + line, x + line, y + h - line);
      push_strip(&out, x + w - line, y + line, x + w, y + h - line);
    } else {
      /* Inside border: the band occupies the outer line pixels, so
         the outer arc keeps the declared radius and the inner arc is
         r - line (clamped to a quarter disc for thick borders). */
      inner = r - line;
      if (inner < 0) {
        inner = 0;
      }
      push_strip(&out, x + r, y, x + w - r, y + line);
      push_strip(&out, x + r, y + h - line, x + w - r, y + h);
      push_strip(&out, x, y + r, x + line, y + h - r);
      push_strip(&out, x + w - line, y + r, x + w, y + h - r);
      round_arcs(&out, x + r, y + r, x + w - r, y + h - r, r, inner);
    }
  }
  XRenderSetPictureClipRectangles(x11.d, XftDrawPicture(x11.draw), 0, 0, &region, 1);
  fill = solid_picture(rgb);
  XRenderCompositeTrapezoids(x11.d, PictOpOver, fill, XftDrawPicture(x11.draw),
                             XRenderFindStandardFormat(x11.d, PictStandardA8), 0, 0,
                             trapezoids, (int)(out - trapezoids));
  XRenderFreePicture(x11.d, fill);
}

static void fill_round(int x, int y, int w, int h, int radius, unsigned long rgb,
                       const AppClip *clip) {
  x11_round_shape(x, y, w, h, radius, 0, rgb, clip);
}

static void stroke_round(int x, int y, int w, int h, int radius, int line,
                         unsigned long rgb, const AppClip *clip) {
  x11_round_shape(x, y, w, h, radius, line, rgb, clip);
}

static void draw_label(XftFont *font, unsigned long color, int x, int baseline,
                       const char *text, float spacing) {
  if (!spacing) {
    XftDrawStringUtf8(x11.draw, xft_color(color), font, x, baseline,
                      (const FcChar8 *)text, (int)strlen(text));
    return;
  }
  int advance = 0, count = 0;
  while (*text) {
    int n = 1;
    while (text[n] && ((unsigned char)text[n] & 0xc0) == 0x80) {
      n++;
    }
    XftDrawStringUtf8(x11.draw, xft_color(color), font,
                      x + advance + (int)lroundf(count * spacing), baseline,
                      (const FcChar8 *)text, n);
    XGlyphInfo ext;
    XftTextExtentsUtf8(x11.d, font, (const FcChar8 *)text, n, &ext);
    advance += ext.xOff;
    count++;
    text += n;
  }
}

void x11_appearance_changed(void) {
  x11.frame.damage.valid = 0;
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
  const AppClip *damage = &x11.frame.clip;
  XRectangle clip = {damage->x, damage->y, (unsigned short)damage->w,
                     (unsigned short)damage->h};
  XSetClipRectangles(x11.d, x11.gc, 0, 0, &clip, 1, Unsorted);
  XftDrawSetClipRectangles(x11.draw, 0, 0, &clip, 1);
  AppClip active = *damage;
  XSetForeground(x11.d, x11.gc, get_pixel(a->bg));
  XFillRectangle(x11.d, x11.frame.pixels, x11.gc, damage->x, damage->y,
                 (unsigned)damage->w, (unsigned)damage->h);
  for (int at = 0; at < a->npaint; at++) {
    if (!ui_paint_intersects(&x11.frame.damage, at, damage)) {
      continue;
    }
    AppPaint command = a->paint[at];
    AppClip paint_clip =
        command.clipped ? app_clip_intersect(*damage, command.clip) : *damage;
    if (paint_clip.w <= 0 || paint_clip.h <= 0) {
      continue;
    }
    XRectangle command_clip = {paint_clip.x, paint_clip.y, (unsigned short)paint_clip.w,
                               (unsigned short)paint_clip.h};
    if (memcmp(&active, &paint_clip, sizeof active)) {
      XSetClipRectangles(x11.d, x11.gc, 0, 0, &command_clip, 1, Unsorted);
      XftDrawSetClipRectangles(x11.draw, 0, 0, &command_clip, 1);
      active = paint_clip;
    }
    int i = command.index;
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
      if (r->color != STYLE_TRANSPARENT) {
        XSetForeground(x11.d, x11.gc, x11.rects[i]);
        fill_round(r->x, r->y, r->w, r->h, r->radius, r->color, &paint_clip);
      }
      if (r->border) {
        XSetForeground(x11.d, x11.gc, x11.rect_borders[i]);
        stroke_round(r->x, r->y, r->w, r->h, r->radius, r->border, r->border_color,
                     &paint_clip);
      }
    } else if (command.kind == PaintText) {
      const AppText *line = &a->text[i];
      char *masked = line->password ? text_input_mask(line->text) : NULL;
      const char *value = masked ? masked : line->text;
      if (line->clip_w > 0) {
        int left = line->clip_x > paint_clip.x ? line->clip_x : paint_clip.x;
        int top = line->clip_y > paint_clip.y ? line->clip_y : paint_clip.y;
        int right = line->clip_x + line->clip_w, bottom = line->clip_y + line->clip_h;
        if (right > paint_clip.x + paint_clip.w) {
          right = paint_clip.x + paint_clip.w;
        }
        if (bottom > paint_clip.y + paint_clip.h) {
          bottom = paint_clip.y + paint_clip.h;
        }
        if (right <= left || bottom <= top) {
          free(masked);
          continue;
        }
        XRectangle text_clip = {left, top, (unsigned short)(right - left),
                                (unsigned short)(bottom - top)};
        XftDrawSetClipRectangles(x11.draw, 0, 0, &text_clip, 1);
      }
      XftFont *f = resolve_font(a->text[i].font, a->text[i].size, a->text[i].weight,
                                a->text[i].italic);
      draw_label(f, line->color, line->x, line->y + f->ascent, value,
                 line->letter_spacing);
      if (line->clip_w > 0) {
        XftDrawSetClipRectangles(x11.draw, 0, 0, &command_clip, 1);
      }
      free(masked);
    } else if (command.kind == PaintButton) {
      const AppButton *b = &a->button[i];
      XftFont *f = resolve_font(b->font, b->size, b->weight, b->italic);
      unsigned long foreground = b->foreground;
      if (b->appearance.kind) {
        if (!draw_appearance) {
          die_x11("native control appearance provider is unavailable");
        }
        draw_appearance(appearance_state, x11.d, x11.frame.pixels, a->w, a->h,
                        (AppClip){b->x, b->y, b->w, b->h}, paint_clip, b->appearance,
                        &foreground);
      } else {
        x11_shadows_draw(x11.d, XftDrawPicture(x11.draw), &b->shadows, b->x, b->y, b->w,
                         b->h, b->radius, &paint_clip);
        XSetForeground(x11.d, x11.gc, x11.buttons[i]);
        if (b->color != STYLE_TRANSPARENT) {
          fill_round(b->x, b->y, b->w, b->h, b->radius, b->color, &paint_clip);
        }
        if (b->border) {
          XSetForeground(x11.d, x11.gc, x11.button_borders[i]);
          stroke_round(b->x, b->y, b->w, b->h, b->radius, b->border, b->border_color,
                       &paint_clip);
        }
      }
      if (b->label) {
        XGlyphInfo ext;
        int tw;
        XftTextExtentsUtf8(x11.d, f, (const FcChar8 *)b->label, (int)strlen(b->label),
                           &ext);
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
      draw_image(x11.d, x11.frame.pixels, &a->image[i], &paint_clip);
    }
  }
  XSetClipRectangles(x11.d, x11.gc, 0, 0, &clip, 1, Unsorted);
  XftDrawSetClipRectangles(x11.draw, 0, 0, &clip, 1);
  if (a->editor.visible) {
    const AppEditor *editor = &a->editor;
    XftFont *font =
        resolve_font(editor->font, editor->size, editor->weight, editor->italic);
    x11_text_field_draw(x11.d, x11.frame.pixels, x11.gc, x11.draw, font,
                        xft_color(editor->color), xft_color(editor->selection_color),
                        get_pixel(editor->bg), get_pixel(editor->selection_bg), editor);
  }
  XftDrawSetClip(x11.draw, NULL);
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

void platform_poll_with(int descriptor) {
  service_listener = descriptor;
}

void platform_raise_window(void) {
  XMapRaised(x11.d, x11.win);
  XFlush(x11.d);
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
      int clipboard = x11_clipboard_event(&e);
      if (clipboard) {
        return ev | clipboard;
      }
      if (XFilterEvent(&e, x11.win)) {
        continue;
      }
      if (e.type == Expose) {
        if (e.xexpose.count == 0) {
          ev |= PlatformExpose;
        }
      } else if (e.type == ConfigureNotify) {
        if (x) {
          *x = e.xconfigure.width;
        }
        if (y) {
          *y = e.xconfigure.height;
        }
        return ev | PlatformResize;
      } else if (e.type == ClientMessage) {
        if ((Atom)e.xclient.data.l[0] == x11.wm_delete) {
          ev |= PlatformQuit;
        }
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
        if (keysym) {
          *keysym = symbol;
        }
        return ev | PlatformKey;
      } else if (e.type == ButtonPress) {
        modifiers(e.xbutton.state);
        if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
          if (y) {
            *y = e.xbutton.button == Button4 ? -48 : 48;
          }
          return ev | PlatformScroll;
        }
        if (e.xbutton.button != Button1 && e.xbutton.button != Button3) {
          continue;
        }
        if (x) {
          *x = e.xbutton.x;
        }
        if (y) {
          *y = e.xbutton.y;
        }
        return ev | (e.xbutton.button == Button1 ? PlatformClick : PlatformSecondary);
      } else if (e.type == ButtonRelease) {
        if (e.xbutton.button != Button1) {
          continue;
        }
        if (x) {
          *x = e.xbutton.x;
        }
        if (y) {
          *y = e.xbutton.y;
        }
        return ev | PlatformRelease;
      }
    }

    if (ev) {
      return ev;
    }

    struct pollfd watch[] = {{.fd = fd, .events = POLLIN},
                             {.fd = service_listener, .events = POLLIN}};
    if (poll(watch, 2, timeout_ms) <= 0 || watch[1].revents) {
      return 0;
    }
  }
}

void platform_close(void) {
  if (!x11.d) {
    return;
  }
  x11_clipboard_close();
  if (close_images) {
    close_images(x11.d);
  }
  x11_shadows_close(x11.d);
  free(x11.committed_text);
  for (int i = 0; i < x11.nxfont; i++) {
    if (x11.xfonts[i]) {
      XftFontClose(x11.d, x11.xfonts[i]);
    }
  }
  for (int i = 0; i < x11.nxftcolor; i++) {
    XftColorFree(x11.d, DefaultVisual(x11.d, DefaultScreen(x11.d)), x11.cmap,
                 &x11.xftcolors[i]);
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
  for (int i = 0; i < 5; i++) {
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
