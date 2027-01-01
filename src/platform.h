#ifndef PLATFORM_H
#define PLATFORM_H

#include "app.h"

enum {
  PlatformExpose = 1,
  PlatformQuit = 2,
  PlatformClick = 4,
  PlatformRelease = 8,
  PlatformKey = 16, /* y == -1 identifies the source panel serial in x (0 for main). */
  PlatformPaste = 32,
  PlatformMove = 64,
  PlatformScroll = 128, /* x across, y down; the keysym is 1 for a notch that glides. */
  PlatformResize = 256,
  PlatformLeave = 512,
  PlatformSecondary = 1024,
  PlatformMiddlePress = 2048,
  PlatformMiddleRelease = 4096,
  PlatformWake = 8192,
  PlatformCompose = 16384,
  PlatformPictureClose = 32768,
  PlatformPanelClose = 65536,
  PlatformPanelResize = 131072,
  PlatformVisibility = 262144,  /* x is nonzero while hidden. */
  PlatformWindowState = 524288, /* x holds the PlatformState bits. */
  PlatformMedia = 1048576,      /* platform_media now answers something else. */
  /* Keep last. Host queues allocate internal event bits starting here. */
  PlatformFirstPrivate = PlatformMedia << 1,
};

enum {
  PlatformStateMaximized = 1,
  PlatformStateFullscreen = 2,
  PlatformStateFocused = 4
};

enum { PlatformShift = 1, PlatformControl = 2, PlatformAlt = 4 };

/* The renderer an image was built for: ziran.toml's [app] renderer, else none. */
enum { PlatformRendererGpu = 1, PlatformRendererCpu = 2 };

typedef struct {
  int decorated, maximized, fullscreen, always_on_top, minimized;
  int utility;  /* Outside task lists and on every workspace. */
  int renderer; /* PlatformRendererGpu, PlatformRendererCpu or 0. */
  /* Borrowed through platform_open. */
  char *window_class, *role, *startup_id, *display;
  int maximizable; /* Offer the maximize control without starting maximized. */
  int placed, x, y; /* The client area starts here, as in platform_window_position. */
} PlatformWindowOptions;

/* Initial desktop window options; mobile hosts retain their window policy. */
void platform_window_options(const PlatformWindowOptions *);
/* Return zero when monitor discovery or desktop placement is unavailable. */
int platform_monitor_bounds(int *x, int *y, int *width, int *height);
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
/* Display pixels per layout unit, also before a window opens. */
double platform_display_scale(void);
#endif
int platform_window_bounds(int x, int y, int width, int height);
#ifdef _WIN32
/* What the desktop says for the CSS media feature FEATURE: "dark" or "light" for
 * prefers-color-scheme, "reduce" or "no-preference" for prefers-reduced-motion; NULL
 * for any other feature, which keeps its default. Works before a window opens. When
 * the answer later changes, the window reports PlatformMedia. */
const char *platform_media(const char *feature);
#endif
int platform_open(const App *a);
#ifndef __ANDROID__
void platform_raise_window(void);
#if defined(__linux__) && !defined(__ANDROID__)
int platform_window_control(const char *action);
/* The client area on the desktop, in the units of platform_monitor_bounds. */
int platform_window_position(int *x, int *y);
/* The name that all builds of this app have, or NULL for a program without one. */
const char *platform_app_id(void);
#endif
void platform_open_url(const char *url);
/* Map and raise (VISIBLE 1) or withdraw (0) the desktop window while the UI
   loop keeps running; returns 0 when the host cannot change its visibility. */
int platform_window_visible(int visible);
void platform_poll_with(int descriptor);
/* True only when the next queued event is a key press. Never waits. */
int platform_key_pending(void);
/* When the last polled event arrived, on the frame clock. */
double platform_event_time(void);
#endif
/* Adds (ON 1) or removes a descriptor whose readability wakes the UI loop
   with PlatformWake; returns 0, or -1 when it cannot be watched. */
int platform_wake(int descriptor, int on);
int platform_apply(const App *a);
void platform_redraw(const App *a);
#ifdef _WIN32
/* Set by the UI loop. While the person drags the window's frame, Windows' size loop
   holds the UI loop; the window calls this from there with each new size in layout
   units, to lay out and draw it (platform_redraw) before Windows shows that size. */
extern void (*platform_live_resize)(int width, int height);
#endif
#ifndef __EMSCRIPTEN__
/* The window moves the views of App.ahead on when the next scene is late. Stop those
 * with OWNER, a bit of AppMotion.owners, until that scene comes, and return the moment
 * they show. */
double platform_hold(int owner);
#endif
int platform_poll(int timeout_ms, int *x, int *y, unsigned long *keysym, char *text,
                  int textcap);
void platform_close(void);
unsigned platform_modifiers(void);
const char *platform_text_input(void);
/* The active input-method composition, if the platform reports one: UTF-8
   text placed at the editor caret, plus the caret and the underlined
   (converted) segment counted in UTF-16 units of the composition string.
   Returns zero when no composition is active; hosts without IME reporting
   never activate it, and PlatformCompose marks every change. */
const char *platform_composition_text(void);
int platform_composition_caret(int *caret, int *start, int *end);
void platform_clipboard_write(const char *text);
void platform_clipboard_read(void);
const char *platform_clipboard_text(void);
#ifdef _WIN32
/* The platform shows menus of its own, such as the one that browsers give text. */
#define PLATFORM_MENUS 1

/* LABEL is NULL for a separator. KEYS, or NULL, tell the keys that do the same. */
typedef struct {
  const char *label, *keys;
  int disabled; /* Shown greyed out. */
} PlatformMenuItem;

/* Shows COUNT ITEMS at the window's X and Y the way the desktop draws its menus, and
 * waits until the menu closes. Returns the chosen item, or -1. */
int platform_menu(int x, int y, const PlatformMenuItem *items, int count);
/* Whether the clipboard holds text, without reading it. */
int platform_clipboard_has_text(void);
#endif
/* Returns file paths dropped on the window since the last call and frees
   the queue entries; the caller copies before the next platform poll. */
int platform_dropped(const char *out[], int max);

/* The font lists that FONT below counts in are those of SCENE. Every layout says so
 * before it measures its first text. */
void platform_use_fonts(const App *scene);
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s);
int platform_text_height(int font, float size, int weight, int italic);

/* What the font itself asks for: ASCENT above the baseline, DESCENT below it and GAP
 * between two lines, each rounded by itself as browsers do. BASELINE is how far below
 * the top of a drawn text its letters stand. */
typedef struct {
  int baseline, ascent, descent, gap;
} PlatformFontMetrics;

PlatformFontMetrics platform_font_metrics(int font, float size, int weight, int italic);

#ifdef __ANDROID__
/* A line as Android's StaticLayout breaks it, in pixels of the display. TOP and BOTTOM
 * are how far the font reaches beyond ASCENT and DESCENT. Places in the text count
 * UTF-16 units. */
typedef struct {
  int end;
  int ascent, descent, top, bottom;
  int hyphen;
  int cut, rest; /* A mark stands for the text between these, unless they are equal. */
} PlatformLine;

typedef struct {
  int end;
  int font, weight, italic;
  float size, spacing;
  int box; /* The width of a box in place of the text, which is SIZE high, or 0. */
} PlatformRun;

typedef struct {
  int width;
  unsigned how;
  float line_height; /* Or 0. */
  int most;          /* How many lines show, or 0 for all. */
} PlatformParagraph;

enum {
  PLATFORM_LINES_SIMPLE = 1,
  PLATFORM_LINES_BALANCED = 2,
  PLATFORM_HYPHENS = 4,
  PLATFORM_HYPHENS_FULL = 8,
  PLATFORM_LINES_BARE = 16,
  PLATFORM_CUT_HEAD = 32,
  PLATFORM_CUT_MIDDLE = 64,
  PLATFORM_CUT_TAIL = 128
};

/* Breaks TEXT into lines. Returns how many of them LINES receives, or 0 when this
 * Android cannot tell. */
int platform_paragraph(const char *text, const PlatformParagraph *way,
                       const PlatformRun *runs, int run_count, PlatformLine **lines);
/* What a line of this font alone is like. */
PlatformLine platform_font_line(int font, float size, int weight, int italic);
/* How high its T and its x are, in pixels of the display. */
void platform_letter_heights(int font, float size, int weight, int italic,
                             float *capital, float *small);
/* How many pixels of the display one unit of the layout has. */
float platform_density(void);
#endif

#endif
