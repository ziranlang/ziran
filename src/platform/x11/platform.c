#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>

#include "platform.h"

#define MAX_FONTS 16
#define MAX_COLORS 256

typedef struct {
    int size;
    XFontStruct *font;
} FontEntry;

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
    FontEntry fontcache[MAX_FONTS];
    int nfonts;
    ColorEntry colors[MAX_COLORS];
    int ncolors;
    int ntext;
    XFontStruct *fonts[MAX_TEXT];
    unsigned long pixels[MAX_TEXT];
    int nbutton;
    unsigned long buttons[MAX_BUTTON];
    unsigned long button_borders[MAX_BUTTON];
    int nrect;
    unsigned long rects[MAX_RECT];
    unsigned long rect_borders[MAX_RECT];
    unsigned long whitepixel;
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

static const char *
font_for(int size)
{
    if (size <= 10) return "6x10";
    if (size <= 13) return "7x13";
    if (size <= 15) return "8x13";
    if (size <= 18) return "9x15";
    return "10x20";
}

static XFontStruct *
get_font(int size)
{
    XFontStruct *f;

    for (int i = 0; i < x11.nfonts; i++)
        if (x11.fontcache[i].size == size) return x11.fontcache[i].font;
    if (x11.nfonts >= MAX_FONTS) die_x11("font cache exhausted");
    f = XLoadQueryFont(x11.d, font_for(size));
    if (!f) die_x11("missing font %s", font_for(size));
    x11.fontcache[x11.nfonts].size = size;
    x11.fontcache[x11.nfonts].font = f;
    x11.nfonts++;
    return f;
}

int
platform_text_width(int size, const char *s)
{
    XFontStruct *f = get_font(size);

    return XTextWidth(f, s, (int)strlen(s));
}

int
platform_text_height(int size)
{
    XFontStruct *f = get_font(size);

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
    XFontStruct *fonts[MAX_TEXT];
    unsigned long pixels[MAX_TEXT];
    unsigned long buttons[MAX_BUTTON];
    unsigned long button_borders[MAX_BUTTON];
    unsigned long rects[MAX_RECT];
    unsigned long rect_borders[MAX_RECT];
    unsigned long bg;

    if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT)
        return -1;

    for (int i = 0; i < a->ntext; i++) {
        fonts[i] = get_font(a->text[i].size);
        pixels[i] = get_pixel(a->text[i].color);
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

    memcpy(x11.fonts, fonts, sizeof fonts);
    memcpy(x11.pixels, pixels, sizeof pixels);
    memcpy(x11.buttons, buttons, sizeof buttons);
    memcpy(x11.button_borders, button_borders, sizeof button_borders);
    memcpy(x11.rects, rects, sizeof rects);
    memcpy(x11.rect_borders, rect_borders, sizeof rect_borders);
    x11.ntext = a->ntext;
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
        XSetForeground(x11.d, x11.gc, x11.pixels[i]);
        XSetFont(x11.d, x11.gc, x11.fonts[i]->fid);
        XDrawString(x11.d, x11.win, x11.gc, a->text[i].x,
                    a->text[i].y + x11.fonts[i]->ascent,
                    a->text[i].text, (int)strlen(a->text[i].text));
    }
    for (int i = 0; i < a->nbutton; i++) {
        const AppButton *b = &a->button[i];
        XFontStruct *f = get_font(b->size);
        XSetForeground(x11.d, x11.gc, x11.buttons[i]);
        fill_round(b->x, b->y, b->w, b->h, b->radius);
        if (b->border) {
            XSetForeground(x11.d, x11.gc, x11.button_borders[i]);
            stroke_round(b->x, b->y, b->w, b->h, b->radius, b->border);
        }
        if (b->label) {
            int tw = XTextWidth(f, b->label, (int)strlen(b->label));
            int tx = b->x + (b->w - tw) / 2;
            int ty = b->y + (b->h + f->ascent - f->descent) / 2;
            XSetFont(x11.d, x11.gc, f->fid);
            XSetForeground(x11.d, x11.gc, x11.whitepixel);
            XDrawString(x11.d, x11.win, x11.gc, tx, ty,
                        b->label, (int)strlen(b->label));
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
        tv.tv_sec = 0;
        tv.tv_usec = timeout_ms * 1000;
        if (select(fd + 1, &fds, NULL, NULL, &tv) <= 0) return 0;
    }
}

void
platform_close(void)
{
    if (!x11.d) return;
    for (int i = 0; i < x11.nfonts; i++)
        if (x11.fontcache[i].font) XFreeFont(x11.d, x11.fontcache[i].font);
    if (x11.gc) XFreeGC(x11.d, x11.gc);
    if (x11.win) XDestroyWindow(x11.d, x11.win);
    XCloseDisplay(x11.d);
    memset(&x11, 0, sizeof x11);
}
