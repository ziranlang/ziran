#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>

#include "platform.h"

#define MAX_FONTS 16
#define MAX_COLORS 256

typedef struct {
    unsigned long rgb;
    unsigned long pixel;
} ColorEntry;

static struct {
    Display *d;
    Window win;
    GC gc;
    Atom wm_delete;
    Colormap cmap;
    int w, h;
    XftDraw *draw;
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

static _Noreturn void
die_x11(const char *fmt, ...)
{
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
static int
is_generic_family(const char *fam)
{
    static const char *generics[] = {
        "sans-serif", "serif", "monospace", "cursive", "fantasy",
        "system-ui", "ui-serif", "ui-sans-serif", "ui-monospace",
        "ui-rounded", NULL
    };

    for (int i = 0; generics[i]; i++)
        if (!strcasecmp(fam, generics[i])) return 1;
    return 0;
}

/* Returns 1 and fills the real family name when the requested family matched. */
static int
fc_resolve_family(const char *want, int size, int weight, int italic,
                  char *resolved, size_t cap)
{
    FcPattern *pat = FcPatternCreate();
    FcPattern *m;
    FcResult res = FcResultMatch;
    FcChar8 *fam = NULL;
    int ok = 0;

    if (!pat) return 0;
    FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)want);
    FcPatternAddDouble(pat, FC_SIZE, (double)size);
    if (weight) FcPatternAddInteger(pat, FC_WEIGHT, FC_WEIGHT_BOLD);
    if (italic) FcPatternAddInteger(pat, FC_SLANT, FC_SLANT_ITALIC);
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    m = FcFontMatch(NULL, pat, &res);
    FcPatternDestroy(pat);
    if (m && res == FcResultMatch &&
        FcPatternGetString(m, FC_FAMILY, 0, &fam) == FcResultMatch && fam) {
        snprintf(resolved, cap, "%s", (const char *)fam);
        ok = strcasecmp(want, (const char *)fam) == 0;
    }
    if (m) FcPatternDestroy(m);
    return ok;
}

/* Resolve one CSS font stack entry to an Xft font. Stack 0 is the reserved
 * empty stack (system default); otherwise try each family in order, then the
 * fontconfig generic "sans-serif", then an empty pattern (system default). */
static XftFont *
resolve_font(int stack, int size, int weight, int italic)
{
    char pat[128];
    char resolved[64];
    int scr = DefaultScreen(x11.d);
    XftFont *f = NULL;
    int slot;

    for (int i = 0; i < x11.nxfont; i++)
        if (x11.xfont_stack[i] == stack && x11.xfont_size[i] == size &&
            x11.xfont_weight[i] == weight && x11.xfont_italic[i] == italic)
            return x11.xfonts[i];
    if (x11.nxfont >= MAX_FONTS) die_x11("font cache exhausted");
    slot = x11.nxfont;
    if (stack > 0 && stack < x11.nfontstacks) {
        for (int fam = 0; fam < x11.fontstack_len[stack] && !f; fam++) {
            const char *want = x11.fontstacks[stack][fam];
            if (is_generic_family(want)) {
                snprintf(pat, sizeof pat, "%s:size=%d%s%s", want, size,
                         weight ? ":weight=200" : "",
                         italic ? ":slant=100" : "");
                f = XftFontOpenName(x11.d, scr, pat);
            } else if (fc_resolve_family(want, size, weight, italic,
                                         resolved, sizeof resolved)) {
                snprintf(pat, sizeof pat, "%s:size=%d%s%s", resolved, size,
                         weight ? ":weight=200" : "",
                         italic ? ":slant=100" : "");
                f = XftFontOpenName(x11.d, scr, pat);
            }
        }
    }
    if (!f) {
        snprintf(pat, sizeof pat, "sans-serif:size=%d%s%s", size,
                 weight ? ":weight=200" : "",
                 italic ? ":slant=100" : "");
        f = XftFontOpenName(x11.d, scr, pat);
    }
    if (!f)
        f = XftFontOpenName(x11.d, scr, "");
    if (!f) die_x11("cannot open any font");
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
static unsigned long
font_table_sig(const App *a)
{
    unsigned long h = 2166136261ul;

    for (int i = 0; i < a->nfontstacks; i++) {
        h = (h * 16777619ul) ^ (unsigned long)a->fontstack_len[i];
        for (int j = 0; j < a->fontstack_len[i]; j++)
            for (const char *s = a->fontstacks[i][j]; *s; s++)
                h = (h * 16777619ul) ^ (unsigned char)*s;
    }
    return h;
}

static XftColor *
xft_color(unsigned long rgb)
{
    XRenderColor rc;
    XftColor *slot;
    int scr = DefaultScreen(x11.d);

    for (int i = 0; i < x11.nxftcolor; i++)
        if (x11.xftkeys[i] == rgb) return &x11.xftcolors[i];
    if (x11.nxftcolor >= MAX_COLORS) die_x11("xft color cache exhausted");
    rc.red = (unsigned short)(((rgb >> 16) & 0xFF) * 257);
    rc.green = (unsigned short)(((rgb >> 8) & 0xFF) * 257);
    rc.blue = (unsigned short)((rgb & 0xFF) * 257);
    rc.alpha = 0xFFFF;
    slot = &x11.xftcolors[x11.nxftcolor];
    if (!XftColorAllocValue(x11.d, DefaultVisual(x11.d, scr),
                            DefaultColormap(x11.d, scr), &rc, slot))
        die_x11("cannot allocate xft color");
    x11.xftkeys[x11.nxftcolor] = rgb;
    x11.nxftcolor++;
    return slot;
}

int
platform_text_width(int font, int size, int weight, int italic, const char *s)
{
    XGlyphInfo ext;
    XftFont *f = resolve_font(font, size, weight, italic);

    XftTextExtentsUtf8(x11.d, f, (const FcChar8 *)s, (int)strlen(s), &ext);
    return ext.xOff;
}

int
platform_text_height(int font, int size, int weight, int italic)
{
    XftFont *f = resolve_font(font, size, weight, italic);

    return f->ascent + f->descent;
}

static unsigned long
get_pixel(unsigned long rgb)
{
    XColor c;

    for (int i = 0; i < x11.ncolors; i++)
        if (x11.colors[i].rgb == rgb) return x11.colors[i].pixel;
    if (x11.ncolors >= MAX_COLORS) die_x11("color cache exhausted");
    c.red = (unsigned short)(((rgb >> 16) & 0xFF) * 257);
    c.green = (unsigned short)(((rgb >> 8) & 0xFF) * 257);
    c.blue = (unsigned short)((rgb & 0xFF) * 257);
    c.flags = DoRed | DoGreen | DoBlue;
    if (!XAllocColor(x11.d, x11.cmap, &c)) die_x11("cannot allocate color");
    x11.colors[x11.ncolors].rgb = rgb;
    x11.colors[x11.ncolors].pixel = c.pixel;
    x11.ncolors++;
    return c.pixel;
}

static int
on_xerror(Display *d, XErrorEvent *e)
{
    char msg[128];

    XGetErrorText(d, e->error_code, msg, sizeof msg);
    fprintf(stderr, "x11: %s (request %d.%d)\n", msg, e->request_code, e->minor_code);
    return 0;
}

int
platform_open(const App *a)
{
    XSetWindowAttributes swa;
    int scr;

    memset(&x11, 0, sizeof x11);
    XSetErrorHandler(on_xerror);
    x11.d = XOpenDisplay(NULL);
    if (!x11.d) return 0;

    scr = DefaultScreen(x11.d);
    x11.cmap = DefaultColormap(x11.d, scr);
    x11.whitepixel = get_pixel(0xFFFFFF);

    swa.background_pixel = get_pixel(a->bg);
    swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask |
                 ButtonPressMask | ButtonReleaseMask | Button1MotionMask;
    x11.win = XCreateWindow(x11.d, RootWindow(x11.d, scr), 0, 0,
                            (unsigned)a->w, (unsigned)a->h, 0,
                            CopyFromParent, InputOutput, CopyFromParent,
                            CWBackPixel | CWEventMask, &swa);
    x11.w = a->w;
    x11.h = a->h;
    XStoreName(x11.d, x11.win, a->title);
    x11.wm_delete = XInternAtom(x11.d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(x11.d, x11.win, &x11.wm_delete, 1);
    x11.gc = XCreateGC(x11.d, x11.win, 0, NULL);
    x11.draw = XftDrawCreate(x11.d, x11.win, DefaultVisual(x11.d, scr),
                             DefaultColormap(x11.d, scr));

    XMapWindow(x11.d, x11.win);
    if (platform_apply(a) < 0) {
        platform_close();
        return 0;
    }
    return 1;
}

int
platform_apply(const App *a)
{
    unsigned long buttons[MAX_BUTTON];
    unsigned long button_borders[MAX_BUTTON];
    unsigned long rects[MAX_RECT];
    unsigned long rect_borders[MAX_RECT];
    unsigned long bg;

    if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT)
        return -1;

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
            for (int i = 0; i < x11.nxfont; i++)
                if (x11.xfonts[i]) XftFontClose(x11.d, x11.xfonts[i]);
            memset(x11.xfonts, 0, sizeof x11.xfonts);
            x11.nxfont = 0;
            x11.font_sig = sig;
            x11.font_sig_valid = 1;
        }
    }
    x11.nbutton = a->nbutton;
    x11.nrect = a->nrect;

    XStoreName(x11.d, x11.win, a->title);
    if (a->w != x11.w || a->h != x11.h) {
        XResizeWindow(x11.d, x11.win, (unsigned)a->w, (unsigned)a->h);
        x11.w = a->w;
        x11.h = a->h;
    }
    XSetWindowBackground(x11.d, x11.win, bg);
    XClearArea(x11.d, x11.win, 0, 0, 0, 0, True);
    XFlush(x11.d);
    return 0;
}

static int
round_radius(int w, int h, int r)
{
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    return r;
}

static void
fill_round(int x, int y, int w, int h, int radius)
{
    int r;

    if (w <= 0 || h <= 0) return;
    r = round_radius(w, h, radius);
    if (r == 0) {
        XFillRectangle(x11.d, x11.win, x11.gc, x, y, (unsigned)w, (unsigned)h);
        return;
    }
    XFillRectangle(x11.d, x11.win, x11.gc, x + r, y,
                   (unsigned)(w - 2 * r), (unsigned)h);
    XFillRectangle(x11.d, x11.win, x11.gc, x, y + r,
                   (unsigned)w, (unsigned)(h - 2 * r));
    XFillArc(x11.d, x11.win, x11.gc, x, y, (unsigned)(2 * r), (unsigned)(2 * r),
             90 * 64, 90 * 64);
    XFillArc(x11.d, x11.win, x11.gc, x + w - 2 * r, y,
             (unsigned)(2 * r), (unsigned)(2 * r), 0, 90 * 64);
    XFillArc(x11.d, x11.win, x11.gc, x + w - 2 * r, y + h - 2 * r,
             (unsigned)(2 * r), (unsigned)(2 * r), 270 * 64, 90 * 64);
    XFillArc(x11.d, x11.win, x11.gc, x, y + h - 2 * r,
             (unsigned)(2 * r), (unsigned)(2 * r), 180 * 64, 90 * 64);
}

static void
stroke_round(int x, int y, int w, int h, int radius, int line)
{
    int r;

    if (line <= 0 || w <= 0 || h <= 0) return;
    r = round_radius(w, h, radius);
    XSetLineAttributes(x11.d, x11.gc, (unsigned)line, LineSolid, CapButt, JoinMiter);
    if (r == 0) {
        XDrawRectangle(x11.d, x11.win, x11.gc, x, y, (unsigned)w - 1,
                       (unsigned)h - 1);
        return;
    }
    XDrawArc(x11.d, x11.win, x11.gc, x, y, (unsigned)(2 * r), (unsigned)(2 * r),
             90 * 64, 90 * 64);
    XDrawArc(x11.d, x11.win, x11.gc, x + w - 2 * r - 1, y,
             (unsigned)(2 * r), (unsigned)(2 * r), 0, 90 * 64);
    XDrawArc(x11.d, x11.win, x11.gc, x + w - 2 * r - 1, y + h - 2 * r - 1,
             (unsigned)(2 * r), (unsigned)(2 * r), 270 * 64, 90 * 64);
    XDrawArc(x11.d, x11.win, x11.gc, x, y + h - 2 * r - 1,
             (unsigned)(2 * r), (unsigned)(2 * r), 180 * 64, 90 * 64);
    XDrawLine(x11.d, x11.win, x11.gc, x + r, y, x + w - r - 1, y);
    XDrawLine(x11.d, x11.win, x11.gc, x + r, y + h - 1,
              x + w - r - 1, y + h - 1);
    XDrawLine(x11.d, x11.win, x11.gc, x, y + r, x, y + h - r - 1);
    XDrawLine(x11.d, x11.win, x11.gc, x + w - 1, y + r,
              x + w - 1, y + h - r - 1);
}

void
platform_redraw(const App *a)
{
    XClearWindow(x11.d, x11.win);
    for (int i = 0; i < a->nrect; i++) {
        const AppRect *r = &a->rect[i];
        if (x11.rects[i]) {
            XSetForeground(x11.d, x11.gc, x11.rects[i]);
            fill_round(r->x, r->y, r->w, r->h, r->radius);
        }
        if (r->border) {
            XSetForeground(x11.d, x11.gc, x11.rect_borders[i]);
            stroke_round(r->x, r->y, r->w, r->h, r->radius, r->border);
        }
    }
    for (int i = 0; i < a->ntext; i++) {
        XftFont *f = resolve_font(a->text[i].font, a->text[i].size,
                                  a->text[i].weight, a->text[i].italic);
        XftDrawStringUtf8(x11.draw, xft_color(a->text[i].color), f,
                          a->text[i].x, a->text[i].y + f->ascent,
                          (const FcChar8 *)a->text[i].text,
                          (int)strlen(a->text[i].text));
    }
    for (int i = 0; i < a->nbutton; i++) {
        const AppButton *b = &a->button[i];
        XftFont *f = resolve_font(b->font, b->size, b->weight, b->italic);
        XSetForeground(x11.d, x11.gc, x11.buttons[i]);
        fill_round(b->x, b->y, b->w, b->h, b->radius);
        if (b->border) {
            XSetForeground(x11.d, x11.gc, x11.button_borders[i]);
            stroke_round(b->x, b->y, b->w, b->h, b->radius, b->border);
        }
        if (b->label) {
            XGlyphInfo ext;
            int tw;
            XftTextExtentsUtf8(x11.d, f, (const FcChar8 *)b->label,
                               (int)strlen(b->label), &ext);
            tw = ext.xOff;
            int tx = b->x + (b->w - tw) / 2;
            int ty = b->y + (b->h + f->ascent - f->descent) / 2;
            XftDrawStringUtf8(x11.draw, xft_color(0xFFFFFF), f, tx, ty,
                              (const FcChar8 *)b->label,
                              (int)strlen(b->label));
        }
    }
    XFlush(x11.d);
}

int
platform_poll(int timeout_ms, int *x, int *y, unsigned long *keysym,
              char *text, int textcap)
{
    int fd = ConnectionNumber(x11.d);
    int ev = 0;

    for (;;) {
        while (XPending(x11.d)) {
            XEvent e;
            XNextEvent(x11.d, &e);
            if (e.type == Expose) {
                if (e.xexpose.count == 0) ev |= PlatformExpose;
            } else if (e.type == ClientMessage) {
                if ((Atom)e.xclient.data.l[0] == x11.wm_delete) ev |= PlatformQuit;
            } else if (e.type == MotionNotify) {
            } else if (e.type == KeyPress) {
                if (keysym) *keysym = XLookupKeysym(&e.xkey, 0);
                if (text && textcap > 0) {
                    text[0] = 0;
                    XLookupString(&e.xkey, text, textcap - 1, NULL, NULL);
                    text[textcap - 1] = 0;
                }
                ev |= PlatformKey;
            } else if (e.type == ButtonPress) {
                if (x) *x = e.xbutton.x;
                if (y) *y = e.xbutton.y;
                ev |= PlatformClick;
            } else if (e.type == ButtonRelease) {
                if (x) *x = e.xbutton.x;
                if (y) *y = e.xbutton.y;
                ev |= PlatformRelease;
            }
        }

        if (ev) return ev;

        fd_set fds;
        struct timeval tv;

        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        tv.tv_sec = timeout_ms >= 0 ? timeout_ms / 1000 : 0;
        tv.tv_usec = timeout_ms >= 0 ? (timeout_ms % 1000) * 1000 : 0;
        if (select(fd + 1, &fds, NULL, NULL, timeout_ms < 0 ? NULL : &tv) <= 0) return 0;
    }
}

void
platform_close(void)
{
    if (!x11.d) return;
    for (int i = 0; i < x11.nxfont; i++)
        if (x11.xfonts[i]) XftFontClose(x11.d, x11.xfonts[i]);
    for (int i = 0; i < x11.nxftcolor; i++)
        XftColorFree(x11.d, DefaultVisual(x11.d, DefaultScreen(x11.d)),
                     x11.cmap, &x11.xftcolors[i]);
    if (x11.draw) XftDrawDestroy(x11.draw);
    if (x11.gc) XFreeGC(x11.d, x11.gc);
    if (x11.win) XDestroyWindow(x11.d, x11.win);
    XCloseDisplay(x11.d);
    memset(&x11, 0, sizeof x11);
}
