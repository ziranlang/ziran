#include "../../platform.h"
#include "../dpi.h"
#include "../../runtime/threading.h"
#include "../../ui/text_layout.h"
#include "fonts.h"
#include "gpu_capture.h"
#include "gpu_view.h"
#include "host.h"
#include <io.h>
#include <imm.h>
#include <math.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The Win32 window provider: the UI thread owns the HWND and pumps its
 * messages inside platform_poll, the shared GLES3 renderer presents through
 * ANGLE on its own thread, and input is translated into the same keysym and
 * UTF-8 text pairs the X11 and web providers deliver. Sizes and pointer
 * positions reach the UI in layout units, 1/96 inch at the user's display
 * scale; only this file and the capture know the device pixels. Clipboard, files and
 * the URL launcher reuse the Windows host helpers the CLI target already
 * carries. File drops queue paths like the X11 provider; wake descriptors
 * wait on their handles when the descriptor is waitable and degrade to
 * timeout-driven polling otherwise. */

#define ZIRAN_WINDOW_CLASS L"ZiranWindow"

static PlatformWindowOptions window_options = {.decorated = 1};

void platform_window_options(const PlatformWindowOptions *options) {
  window_options = *options;
}

/* The answers that platform_media gave last, to tell a changed setting from the many
 * that Windows announces. */
static struct {
  int dark, reduced;
} media;

const char *platform_media(const char *feature) {
  if (!strcmp(feature, "prefers-color-scheme")) {
    media.dark = zx_windows_prefers_dark(NULL);
    return media.dark ? "dark" : "light";
  }
  if (!strcmp(feature, "prefers-reduced-motion")) {
    media.reduced = zx_windows_prefers_reduced_motion();
    return media.reduced ? "reduce" : "no-preference";
  }
  return NULL;
}

enum { EVENT_SLOTS = 256, WAKE_SLOTS = 8, CURSOR_KINDS = 6 };

typedef struct {
  int mask, x, y;
  unsigned modifiers;
  unsigned long keysym;
  char *text;
  double time;
} EventRecord;

static struct {
  HWND window;
  WindowsGpuView *gpu;
  EventRecord events[EVENT_SLOTS];
  int first, count;
  unsigned modifiers;
  double event_time;
  int opened, w, h, cursor, shown, maximized;
  int asked_w, asked_h; /* The scene size of the last apply, in layout units. */
  unsigned dpi;         /* 96 is a scale of 100 % */
  unsigned long background;
  const App *page;
  int new_fonts;
  WCHAR *title;
  char *title_text;
  char *input, *paste;
  char *compose;
  int composing, compose_caret, compose_start, compose_end;
  int service_listener;
  int wake[WAKE_SLOTS], wake_count;
  char **drops;
  int drop_count, drop_capacity;
} win;

static _Noreturn void die_windows(const char *message) {
  fprintf(stderr, "windows: %s\n", message);
  exit(1);
}

static void *allocate(size_t bytes) {
  void *memory = malloc(bytes);
  if (!memory) {
    die_windows("out of memory");
  }
  return memory;
}

static char *copy_text(const char *text) {
  char *copy = allocate(strlen(text) + 1);
  strcpy(copy, text);
  return copy;
}

static void emit(int mask, int x, int y, unsigned long keysym, const char *text) {
  if (win.count == EVENT_SLOTS) {
    return;
  }
  win.events[(win.first + win.count) % EVENT_SLOTS] = (EventRecord){
      .mask = mask,
      .x = x,
      .y = y,
      .modifiers = win.modifiers,
      .keysym = keysym,
      .text = copy_text(text ? text : ""),
      .time = zx_executor_clock() - (GetTickCount() - (DWORD)GetMessageTime())};
  win.count++;
}

static void modifiers(void) {
  win.modifiers = (GetKeyState(VK_SHIFT) < 0 ? PlatformShift : 0) |
                  (GetKeyState(VK_CONTROL) < 0 ? PlatformControl : 0) |
                  (GetKeyState(VK_MENU) < 0 ? PlatformAlt : 0);
}

/* Control keys arrive on WM_KEYDOWN; everything that produces text arrives
 * on WM_CHAR below. Both deliver the X11 keysym space the UI layer reads. */
static unsigned long keysym_from_virtual(int key, int extended) {
  switch (key) {
  case VK_DELETE:
    return 0xffff;
  case VK_HOME:
    return 0xff50;
  case VK_LEFT:
    return 0xff51;
  case VK_UP:
    return 0xff52;
  case VK_RIGHT:
    return 0xff53;
  case VK_DOWN:
    return 0xff54;
  case VK_PRIOR:
    return 0xff55;
  case VK_NEXT:
    return 0xff56;
  case VK_END:
    return 0xff57;
  case VK_INSERT:
    return 0xff63;
  case VK_SELECT:
    return 0xff60;
  case VK_PRINT:
    return 0xff61;
  case VK_EXECUTE:
    return 0xff62;
  case VK_HELP:
    return 0xff6a;
  case VK_PAUSE:
    return 0xff13;
  case VK_SNAPSHOT:
    return 0xff61;
  case VK_NUMLOCK:
    return 0xff7f;
  case VK_CAPITAL:
    return 0xffe5;
  case VK_SCROLL:
    return 0xff14;
  case VK_APPS:
    return 0xff67;
  case VK_LWIN:
  case VK_RWIN:
    return 0xffeb;
  case VK_SHIFT:
    return 0xffe1;
  case VK_CONTROL:
    return 0xffe3;
  case VK_MENU:
    return 0xffe9;
  case VK_NUMPAD0:
  case VK_NUMPAD1:
  case VK_NUMPAD2:
  case VK_NUMPAD3:
  case VK_NUMPAD4:
  case VK_NUMPAD5:
  case VK_NUMPAD6:
  case VK_NUMPAD7:
  case VK_NUMPAD8:
  case VK_NUMPAD9:
    return 0xffb0 + (unsigned long)(key - VK_NUMPAD0);
  case VK_MULTIPLY:
    return 0xffaa;
  case VK_ADD:
    return 0xffab;
  case VK_SEPARATOR:
    return 0xffac;
  case VK_SUBTRACT:
    return 0xffad;
  case VK_DECIMAL:
    return 0xffae;
  case VK_DIVIDE:
    return 0xffaf;
  case VK_F1:
  case VK_F2:
  case VK_F3:
  case VK_F4:
  case VK_F5:
  case VK_F6:
  case VK_F7:
  case VK_F8:
  case VK_F9:
  case VK_F10:
  case VK_F11:
  case VK_F12:
    return 0xffbe + (unsigned long)(key - VK_F1);
  case VK_RETURN:
    return extended ? 0xff8d : 0;
  default:
    return 0;
  }
}

/* Control bytes carry the control-code character; deliver the letter keysym
 * with empty text like the web provider does for non-printable input. */
static unsigned long keysym_from_char(unsigned code, int shift) {
  switch (code) {
  case 0x08:
    return 0xff08;
  case 0x09:
    return shift ? 0xfe20 : 0xff09;
  case 0x0a:
  case 0x0d:
    return 0xff0d;
  case 0x1b:
    return 0xff1b;
  default:
    if (code < 0x20) {
      return code < 0x1b ? (unsigned long)(code + 'a' - 1) : 0;
    }
    return code < 0x100 ? code : 0x1000000 + code;
  }
}

static void present(void) {
  if (win.gpu) {
    windows_gpu_view_present(win.gpu);
  }
}

static void queue_drop(const WCHAR *path) {
  if (win.drop_count == win.drop_capacity) {
    int grown = win.drop_capacity ? win.drop_capacity * 2 : 8;
    char **list = realloc(win.drops, (size_t)grown * sizeof *list);
    if (!list) {
      return;
    }
    win.drops = list;
    win.drop_capacity = grown;
  }
  char *text = zx_windows_utf8(path);
  if (text) {
    win.drops[win.drop_count++] = text;
  }
}

/* UTF-16 code units stream in one WM_CHAR at a time; a high surrogate waits
 * for its low half so astral characters surface as one keysym. */
static void character(WCHAR unit) {
  static unsigned pending;
  unsigned code = unit;
  if (unit >= 0xd800 && unit <= 0xdbff) {
    pending = code;
    return;
  }
  if (unit >= 0xdc00 && unit <= 0xdfff && pending) {
    code = 0x10000 + ((pending - 0xd800) << 10) + (code - 0xdc00);
  }
  pending = 0;
  char text[8];
  int length = 0;
  if (code < 0x80) {
    text[length++] = (char)code;
  } else if (code < 0x800) {
    text[length++] = (char)(0xc0 | (code >> 6));
    text[length++] = (char)(0x80 | (code & 0x3f));
  } else if (code < 0x10000) {
    text[length++] = (char)(0xe0 | (code >> 12));
    text[length++] = (char)(0x80 | ((code >> 6) & 0x3f));
    text[length++] = (char)(0x80 | (code & 0x3f));
  } else {
    text[length++] = (char)(0xf0 | (code >> 18));
    text[length++] = (char)(0x80 | ((code >> 12) & 0x3f));
    text[length++] = (char)(0x80 | ((code >> 6) & 0x3f));
    text[length++] = (char)(0x80 | (code & 0x3f));
  }
  text[length] = 0;
  modifiers();
  emit(PlatformKey, 0, 0, keysym_from_char(code, win.modifiers & PlatformShift), text);
}

/* Tells the renderer about the window's pixels and display, and the UI about its
 * size in layout units. When only the pixels or the text settings changed, the UI
 * has nothing to lay out again and just draws. */
static void measure_window(void) {
  RECT client;
  if (!win.window || !GetClientRect(win.window, &client) || client.right <= 0 ||
      client.bottom <= 0) {
    return;
  }
  int redraw =
      windows_capture_window(win.dpi / 96.f, client.right, client.bottom,
                             MonitorFromWindow(win.window, MONITOR_DEFAULTTONEAREST));
  if (redraw < 0) {
    die_windows("DirectWrite has no text settings for this display");
  }
  if (redraw) {
    windows_gpu_view_invalidate(win.gpu);
  }
  int width = dpi_units(client.right, win.dpi);
  int height = dpi_units(client.bottom, win.dpi);
  if (width != win.w || height != win.h) {
    win.w = width;
    win.h = height;
    modifiers();
    emit(PlatformResize, width, height, 0, NULL);
  } else if (redraw) {
    emit(PlatformExpose, 0, 0, 0, NULL);
  }
}

/* The outer size of a window whose client area is WIDTH by HEIGHT layout units. */
static SIZE window_size(int width, int height, DWORD style, DWORD extended,
                        unsigned dpi) {
  RECT frame = {0, 0, dpi_pixels(width > 0 ? width : 1, dpi),
                dpi_pixels(height > 0 ? height : 1, dpi)};
  AdjustWindowRectExForDpi(&frame, style, FALSE, extended, dpi);
  return (SIZE){frame.right - frame.left, frame.bottom - frame.top};
}

static SIZE current_size(int width, int height, unsigned dpi) {
  return window_size(width, height, (DWORD)GetWindowLongW(win.window, GWL_STYLE),
                     (DWORD)GetWindowLongW(win.window, GWL_EXSTYLE), dpi);
}

/* The IME composition read from the input context: the inline string with
 * its caret and its underlined (converted) run, all counted in UTF-16
 * units, surface as PlatformCompose so the shared editor draws them at the
 * caret. A result string commits through the regular text path. */
static void composition(unsigned flags) {
  HIMC context = ImmGetContext(win.window);
  if (!context) {
    return;
  }
  win.composing = 1;
  if (flags & GCS_RESULTSTR) {
    LONG bytes = ImmGetCompositionStringW(context, GCS_RESULTSTR, NULL, 0);
    if (bytes >= 0) {
      WCHAR *wide = allocate((size_t)bytes + sizeof(WCHAR));
      ImmGetCompositionStringW(context, GCS_RESULTSTR, wide, bytes);
      wide[bytes / sizeof(WCHAR)] = 0;
      for (WCHAR *unit = wide; *unit; unit++) {
        character(*unit);
      }
      free(wide);
    }
    free(win.compose);
    win.compose = NULL;
    modifiers();
    emit(PlatformCompose, 0, 0, 0, NULL);
  } else if (flags & GCS_COMPSTR) {
    LONG bytes = ImmGetCompositionStringW(context, GCS_COMPSTR, NULL, 0);
    char *text = NULL;
    int units = bytes > 0 ? (int)(bytes / sizeof(WCHAR)) : 0;
    if (bytes >= 0) {
      WCHAR *wide = allocate((size_t)bytes + sizeof(WCHAR));
      ImmGetCompositionStringW(context, GCS_COMPSTR, wide, bytes);
      wide[bytes / sizeof(WCHAR)] = 0;
      text = zx_windows_utf8(wide);
      free(wide);
    }
    int start = 0, end = units;
    if (text && *text) {
      LONG attributes = ImmGetCompositionStringW(context, GCS_COMPATTR, NULL, 0);
      if (attributes > 0) {
        unsigned char *state = allocate((size_t)attributes);
        if (ImmGetCompositionStringW(context, GCS_COMPATTR, state, attributes) >= 0) {
          start = -1;
          end = -1;
          for (int i = 0; i < units; i++) {
            if (state[i] == ATTR_TARGET_CONVERTED) {
              if (start < 0) {
                start = i;
              }
              end = i + 1;
            }
          }
          if (start < 0) {
            start = 0;
            end = units;
          }
        }
        free(state);
      }
    }
    free(win.compose);
    win.compose = text;
    win.compose_caret = ImmGetCompositionStringW(context, GCS_CURSORPOS, NULL, 0);
    win.compose_start = start;
    win.compose_end = end;
    modifiers();
    emit(PlatformCompose, 0, 0, 0, NULL);
  }
  ImmReleaseContext(win.window, context);
}

static void emit_at(int mask, LPARAM place) {
  emit(mask, dpi_point((short)LOWORD(place), win.dpi),
       dpi_point((short)HIWORD(place), win.dpi), 0, NULL);
}

/* Chromium's wheel: 100/3 pixels a line and as many lines or characters a notch as
 * Windows says, or a page (ui/events/blink/web_input_event_builders_win.cc). The parts
 * of a pixel that a touchpad leaves wait for its next step. */
static int wheel_pixels(int delta, int across) {
  static double rest[2];
  UINT lines = 3;
  SystemParametersInfoW(across ? SPI_GETWHEELSCROLLCHARS : SPI_GETWHEELSCROLLLINES, 0,
                        &lines, 0);
  double notch = lines == WHEEL_PAGESCROLL ? win.h * .875 : lines * 100 / 3.0;
  double pixels = rest[across] + notch * delta / WHEEL_DELTA;
  rest[across] = pixels - trunc(pixels);
  return (int)trunc(pixels);
}

static void track_mouse(void) {
  TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, win.window, 0};
  TrackMouseEvent(&track);
}

static LRESULT CALLBACK window_procedure(HWND window, unsigned message, WPARAM wparam,
                                         LPARAM lparam) {
  switch (message) {
  case WM_PAINT: {
    PAINTSTRUCT paint;
    BeginPaint(window, &paint);
    EndPaint(window, &paint);
    present();
    /* X11 parity: an occlusion reveal reaches the UI loop as PlatformExpose
     * so the next frame is drawn fresh, not just re-presented. */
    emit(PlatformExpose, 0, 0, 0, NULL);
    return 0;
  }
  case WM_ERASEBKGND:
    return 1;
  case WM_SIZE:
    if (wparam != SIZE_MINIMIZED) {
      int maximized = wparam == SIZE_MAXIMIZED && !window_options.fullscreen;
      if (win.maximized != maximized) {
        win.maximized = maximized;
        emit(PlatformWindowState, maximized ? PlatformStateMaximized : 0, 0, 0, NULL);
      }
      measure_window();
    }
    return 0;
  case WM_GETDPISCALEDSIZE:
    /* Windows would scale the outer size; keep the client's layout size instead. */
    if (IsZoomed(window) || !win.window) {
      return 0;
    }
    *(SIZE *)lparam = current_size(win.w, win.h, (unsigned)wparam);
    return 1;
  case WM_DPICHANGED: {
    const RECT *place = (const RECT *)lparam;
    win.dpi = HIWORD(wparam);
    SetWindowPos(window, NULL, place->left, place->top, place->right - place->left,
                 place->bottom - place->top, SWP_NOZORDER | SWP_NOACTIVATE);
    measure_window();
    return 0;
  }
  case WM_EXITSIZEMOVE:  /* perhaps on a display with another panel */
  case WM_DISPLAYCHANGE: /* perhaps with the panel turned */
  case WM_SETTINGCHANGE: /* perhaps the ClearType settings */
    measure_window();
    /* Or the theme (ImmersiveColorSet) or the animation of windows. */
    if (message == WM_SETTINGCHANGE &&
        (zx_windows_prefers_dark(NULL) != media.dark ||
         zx_windows_prefers_reduced_motion() != media.reduced)) {
      emit(PlatformMedia, 0, 0, 0, NULL);
    }
    break;
  case WM_CLOSE:
    modifiers();
    emit(PlatformQuit, 0, 0, 0, NULL);
    return 0;
  case WM_DROPFILES: {
    HDROP drop = (HDROP)wparam;
    UINT count = DragQueryFileW(drop, 0xffffffffu, NULL, 0);
    for (UINT i = 0; i < count; i++) {
      UINT length = DragQueryFileW(drop, i, NULL, 0);
      if (length > 0 && length < 4096) {
        WCHAR path[4096];
        if (DragQueryFileW(drop, i, path, length + 1) == length) {
          queue_drop(path);
        }
      }
    }
    DragFinish(drop);
    modifiers();
    emit(PlatformWake, 0, 0, 0, NULL);
    return 0;
  }
  case WM_MOUSEMOVE:
    track_mouse();
    modifiers();
    emit_at(PlatformMove, lparam);
    return 0;
  case WM_MOUSELEAVE:
    modifiers();
    emit(PlatformLeave, 0, 0, 0, NULL);
    return 0;
  case WM_LBUTTONDOWN:
    modifiers();
    emit_at(PlatformClick, lparam);
    return 0;
  case WM_LBUTTONUP:
    modifiers();
    emit_at(PlatformRelease, lparam);
    return 0;
  case WM_RBUTTONDOWN:
    modifiers();
    emit_at(PlatformSecondary, lparam);
    return 0;
  case WM_MBUTTONDOWN:
    modifiers();
    emit_at(PlatformMiddlePress, lparam);
    return 0;
  case WM_MBUTTONUP:
    modifiers();
    emit_at(PlatformMiddleRelease, lparam);
    return 0;
  case WM_MOUSEWHEEL:
  case WM_MOUSEHWHEEL: {
    modifiers();
    /* Windows reports positive rotation toward the top and the right. Scroll offsets
     * grow down and right. Whole notches glide unless the desktop turned animations
     * off; the small steps of a touchpad move at once. */
    int delta = GET_WHEEL_DELTA_WPARAM(wparam), across = message == WM_MOUSEHWHEEL;
    int pixels = wheel_pixels(across ? delta : -delta, across);
    if (pixels) {
      emit(PlatformScroll, across ? pixels : 0, across ? 0 : pixels,
           delta % WHEEL_DELTA == 0 && !media.reduced, NULL);
    }
    return 0;
  }
  case WM_KEYDOWN:
  case WM_SYSKEYDOWN: {
    modifiers();
    unsigned long symbol = keysym_from_virtual((int)wparam, lparam & (1 << 24));
    if (symbol) {
      emit(PlatformKey, 0, 0, symbol, NULL);
      return 0;
    }
    break;
  }
  case WM_KEYUP:
  case WM_SYSKEYUP:
    modifiers();
    return 0;
  case WM_CHAR:
    character((WCHAR)wparam);
    return 0;
  case WM_IME_SETCONTEXT:
    /* The shared editor draws the composition inline; only the candidate
     * window remains a floating IME surface. */
    lparam &= ~ISC_SHOWUICOMPOSITIONWINDOW;
    return DefWindowProcW(window, message, wparam, lparam);
  case WM_IME_STARTCOMPOSITION:
    win.composing = 1;
    free(win.compose);
    win.compose = NULL;
    return 0;
  case WM_IME_COMPOSITION:
    composition((unsigned)lparam);
    return 0;
  case WM_IME_ENDCOMPOSITION:
    win.composing = 0;
    free(win.compose);
    win.compose = NULL;
    modifiers();
    emit(PlatformCompose, 0, 0, 0, NULL);
    return 0;
  case WM_SETCURSOR:
    if (LOWORD(lparam) == HTCLIENT) {
      static const void *const shapes[CURSOR_KINDS] = {IDC_ARROW,  IDC_HAND, IDC_IBEAM,
                                                       IDC_SIZEWE, IDC_NO,   NULL};
      SetCursor(shapes[win.cursor] ? LoadCursorW(NULL, (LPCWSTR)shapes[win.cursor])
                                   : NULL);
      return 1;
    }
    break;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

/* Windows enlarges the picture of a window that does not declare this, which blurs it.
 * Per-monitor awareness version 2 also scales the title bar and reports every change of
 * display. An application manifest may have declared it already; then this call fails
 * and changes nothing. */
static int create_window(const App *a) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HINSTANCE instance = GetModuleHandleW(NULL);
  WNDCLASSW klass = {.style = CS_HREDRAW | CS_VREDRAW,
                     .lpfnWndProc = window_procedure,
                     .hInstance = instance,
                     /* The icon of the program itself, if it has one. */
                     .hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1)),
                     .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                     .lpszClassName = ZIRAN_WINDOW_CLASS};
  if (!RegisterClassW(&klass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    fprintf(stderr, "windows: cannot register the window: error %lu\n", GetLastError());
    return 0;
  }
  DWORD style = WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
  if (window_options.decorated) {
    style |= WS_OVERLAPPEDWINDOW;
    if (!window_options.maximized && !window_options.maximizable) {
      style &= ~(DWORD)WS_MAXIMIZEBOX;
    }
  } else {
    style |= WS_POPUP;
  }
  int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
  DWORD extended = window_options.always_on_top ? WS_EX_TOPMOST : 0;
  win.dpi = GetDpiForSystem();
  SIZE size = window_size(a->w, a->h, style, extended, win.dpi);
  if (window_options.fullscreen) {
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    if (GetMonitorInfoW(MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
      x = monitor.rcMonitor.left;
      y = monitor.rcMonitor.top;
      size.cx = monitor.rcMonitor.right - monitor.rcMonitor.left;
      size.cy = monitor.rcMonitor.bottom - monitor.rcMonitor.top;
      style = WS_POPUP | WS_VISIBLE;
    }
  }
  win.title = zx_windows_wide(a->title && *a->title ? a->title : "Ziran");
  win.title_text = copy_text(a->title && *a->title ? a->title : "Ziran");
  if (!win.title) {
    return 0;
  }
  win.window = CreateWindowExW(extended, ZIRAN_WINDOW_CLASS, win.title, style, x, y,
                               size.cx, size.cy, NULL, NULL, instance, NULL);
  if (!win.window) {
    fprintf(stderr, "windows: cannot create the window: error %lu\n", GetLastError());
    free(win.title);
    free(win.title_text);
    win.title = NULL;
    win.title_text = NULL;
    return 0;
  }
  /* Windows chose the display, whose scale may not be the system's. */
  unsigned dpi = GetDpiForWindow(win.window);
  if (dpi != win.dpi) {
    win.dpi = dpi;
    if (!window_options.fullscreen) {
      size = window_size(a->w, a->h, style, extended, dpi);
      SetWindowPos(win.window, NULL, 0, 0, size.cx, size.cy,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
  }
  win.w = a->w > 0 ? a->w : 1;
  win.h = a->h > 0 ? a->h : 1;
  win.asked_w = a->w;
  win.asked_h = a->h;
  measure_window();
  DragAcceptFiles(win.window, TRUE);
  track_mouse();
  ShowWindow(win.window, window_options.fullscreen || window_options.maximized
                             ? SW_SHOWMAXIMIZED
                             : SW_SHOWNORMAL);
  UpdateWindow(win.window);
  win.shown = 1;
  return 1;
}

int platform_open(const App *a) {
  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return 0;
  }
  memset(&win, 0, sizeof win);
  win.service_listener = -1;
  if (!create_window(a)) {
    return 0;
  }
  win.opened = 1;
  win.cursor = a->cursor;
  win.background = a->bg;
  win.page = a;
  if (windows_fonts_set_stacks(a) < 0) {
    fprintf(stderr, "windows: cannot use fonts: %s\n", windows_fonts_error());
    win.opened = 0;
    return 0;
  }
  char error[256];
  win.gpu = windows_gpu_view_open(win.window, windows_gpu_capture(),
                                  windows_gpu_render_host(), windows_gpu_render_close,
                                  window_options.renderer, error, sizeof error);
  if (!win.gpu) {
    fprintf(stderr, "windows: cannot open the GPU renderer: %s\n", error);
    win.opened = 0;
    return 0;
  }
  return 1;
}

double platform_display_scale(void) {
  return (win.window ? win.dpi : GetDpiForSystem()) / 96.;
}

int platform_monitor_bounds(int *x, int *y, int *width, int *height) {
  MONITORINFO monitor = {.cbSize = sizeof monitor};
  HMONITOR handle = win.window ? MonitorFromWindow(win.window, MONITOR_DEFAULTTOPRIMARY)
                               : MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY);
  if (!handle || !GetMonitorInfoW(handle, &monitor)) {
    return 0;
  }
  unsigned dpi = win.window ? win.dpi : GetDpiForSystem();
  if (x) {
    *x = dpi_place_units(monitor.rcMonitor.left, dpi);
  }
  if (y) {
    *y = dpi_place_units(monitor.rcMonitor.top, dpi);
  }
  if (width) {
    *width = dpi_place_units(monitor.rcMonitor.right - monitor.rcMonitor.left, dpi);
  }
  if (height) {
    *height = dpi_place_units(monitor.rcMonitor.bottom - monitor.rcMonitor.top, dpi);
  }
  return 1;
}

/* Give the window's client area the requested size in layout units; the place is in
 * device pixels. */
static int place_window(int left, int top, int width, int height) {
  SIZE size = current_size(width, height, win.dpi);
  return MoveWindow(win.window, left, top, size.cx, size.cy, TRUE);
}

int platform_window_bounds(int x, int y, int width, int height) {
  if (!win.opened || !IsWindow(win.window)) {
    return 0;
  }
  return place_window(dpi_place_pixels(x, win.dpi), dpi_place_pixels(y, win.dpi), width,
                      height);
}

static void follow_fonts(void) {
  if (win.page && windows_fonts_set_stacks(win.page) > 0) {
    win.new_fonts = 1;
  }
}

void platform_use_fonts(const App *a) {
  win.page = a;
  follow_fonts();
}

int platform_apply(const App *a) {
  if (a->ntext > MAX_TEXT || a->nbutton > MAX_BUTTON || a->nrect > MAX_RECT) {
    return -1;
  }
  platform_use_fonts(a);
  if (win.new_fonts) {
    text_layout_clear_cache();
    win.new_fonts = 0;
  }
  int retitle = !win.title_text || strcmp(win.title_text, a->title);
  /* The scene's size is the window's w and h until the first PlatformResize, then
   * the size the UI last heard. A frame laid out before a resize event arrives, as
   * the one after PlatformWindowState is, repeats a size that the window has left;
   * only a new size is a request, and only a normal window follows it. Maximized,
   * minimized and fullscreen windows keep the desktop's size, and restoring returns
   * to the size the window had before. */
  int asked = a->w > 0 && a->h > 0 && (a->w != win.asked_w || a->h != win.asked_h);
  if (asked) {
    win.asked_w = a->w;
    win.asked_h = a->h;
  }
  int resized = asked && !window_options.fullscreen &&
                (a->w != win.w || a->h != win.h) && win.window &&
                IsWindow(win.window) && !IsZoomed(win.window) && !IsIconic(win.window);
  if (a->cursor == win.cursor && !retitle && !resized && a->bg == win.background) {
    return 0;
  }
  win.cursor = a->cursor;
  win.background = a->bg;
  if (retitle) {
    WCHAR *wide = zx_windows_wide(a->title && *a->title ? a->title : "Ziran");
    char *kept = copy_text(a->title && *a->title ? a->title : "Ziran");
    if (!wide) {
      free(kept);
      die_windows("out of memory");
    }
    free(win.title);
    free(win.title_text);
    win.title = wide;
    win.title_text = kept;
    if (win.window && IsWindow(win.window)) {
      SetWindowTextW(win.window, win.title);
    }
  }
  if (resized) {
    RECT place;
    GetWindowRect(win.window, &place);
    place_window(place.left, place.top, a->w, a->h);
  }
  return 0;
}

void platform_redraw(const App *a) {
  char error[256];
  if (windows_gpu_view_draw(win.gpu, a, 0, error, sizeof error) < 0) {
    fprintf(stderr, "windows: GPU frame failed: %s\n", error);
    exit(1);
  }
}

double platform_event_time(void) {
  return win.event_time;
}

double platform_hold(int owner) {
  return win.gpu ? windows_gpu_view_hold(win.gpu, owner) : zx_executor_clock();
}

unsigned platform_modifiers(void) {
  return win.modifiers;
}

const char *platform_text_input(void) {
  return win.input ? win.input : "";
}

const char *platform_composition_text(void) {
  return win.composing && win.compose ? win.compose : "";
}

int platform_composition_caret(int *caret, int *start, int *end) {
  int active = win.composing && win.compose;
  if (caret) {
    *caret = active ? win.compose_caret : -1;
  }
  if (start) {
    *start = active ? win.compose_start : -1;
  }
  if (end) {
    *end = active ? win.compose_end : -1;
  }
  return active;
}

void platform_clipboard_write(const char *text) {
  zx_windows_clipboard_write(win.window, text);
}

void platform_clipboard_read(void) {
  char *text = zx_windows_clipboard_read(win.window);
  free(win.paste);
  win.paste = text;
  modifiers();
  emit(PlatformPaste, 0, 0, 0, text ? text : "");
}

const char *platform_clipboard_text(void) {
  return win.paste ? win.paste : "";
}

void platform_poll_with(int descriptor) {
  win.service_listener = descriptor;
}

int platform_key_pending(void) {
  return win.count > 0 && (win.events[win.first].mask & PlatformKey);
}

int platform_wake(int descriptor, int on) {
  for (int i = 0; i < win.wake_count; i++) {
    if (win.wake[i] == descriptor) {
      if (!on) {
        win.wake[i] = win.wake[--win.wake_count];
      }
      return 0;
    }
  }
  if (!on) {
    return 0;
  }
  if (descriptor < 0 || win.wake_count == WAKE_SLOTS) {
    return -1;
  }
  win.wake[win.wake_count++] = descriptor;
  return 0;
}

void platform_open_url(const char *url) {
  WCHAR *wide = zx_windows_wide(url);
  if (!wide) {
    return;
  }
  /* ShellExecuteW reaps its own launcher process. */
  if ((intptr_t)ShellExecuteW(win.window, L"open", wide, NULL, NULL,
                              SW_SHOWNOACTIVATE) < 32) {
    fprintf(stderr, "windows: cannot open link\n");
  }
  free(wide);
}

void platform_raise_window(void) {
  if (win.opened && IsWindow(win.window)) {
    if (IsIconic(win.window)) {
      ShowWindow(win.window, SW_RESTORE);
    }
    SetForegroundWindow(win.window);
  }
}

int platform_window_visible(int visible) {
  if (!win.opened || !IsWindow(win.window)) {
    return 0;
  }
  ShowWindow(win.window, visible ? SW_SHOW : SW_HIDE);
  win.shown = visible;
  return 1;
}

/* Wait for window messages, the timeout or a wake handle; then pump every
 * pending message. Sockets do not signal through MsgWaitForMultipleObjectsEx
 * without a WSA event, so a socket descriptor degrades to timeout polling
 * until the runner wiring work gives them a real wake. */
static int wait_for_events(int timeout_ms, const HANDLE *handles, int count) {
  DWORD span = timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms;
  DWORD result =
      MsgWaitForMultipleObjectsEx((DWORD)count, handles, span,
                                  QS_ALLINPUT | QS_ALLPOSTMESSAGE, MWMO_INPUTAVAILABLE);
  if (result == WAIT_OBJECT_0 + (DWORD)count) {
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
    return 1;
  }
  if (result - WAIT_OBJECT_0 < (DWORD)count) {
    return 2 + (int)(result - WAIT_OBJECT_0);
  }
  return 0;
}

int platform_poll(int timeout_ms, int *x, int *y, unsigned long *keysym, char *text,
                  int textcap) {
  if (text && textcap > 0) {
    text[0] = 0;
  }
  for (;;) {
    if (win.count > 0) {
      EventRecord record = win.events[win.first];
      win.first = (win.first + 1) % EVENT_SLOTS;
      win.count--;
      win.modifiers = record.modifiers;
      win.event_time = record.time;
      if (record.mask & PlatformKey) {
        free(win.input);
        win.input = record.text;
        if (text && textcap > 0) {
          size_t length = strlen(record.text);
          if (length >= (size_t)textcap) {
            die_windows("caller text buffer is too small; use platform_text_input");
          }
          memcpy(text, record.text, length + 1);
        }
        if (keysym) {
          *keysym = record.keysym;
        }
      } else if ((record.mask & PlatformScroll) && keysym) {
        free(record.text);
        *keysym = record.keysym;
      } else if (record.mask & PlatformPaste) {
        free(win.paste);
        win.paste = record.text;
      } else {
        free(record.text);
      }
      if (record.mask & PlatformResize) {
        win.w = record.x;
        win.h = record.y;
      }
      if (x) {
        *x = record.x;
      }
      if (y) {
        *y = record.y;
      }
      return record.mask;
    }
    HANDLE handles[1 + WAKE_SLOTS];
    int count = 0;
    int listener_slot = -1;
    if (win.service_listener >= 0) {
      HANDLE handle = (HANDLE)_get_osfhandle(win.service_listener);
      if (handle && handle != INVALID_HANDLE_VALUE) {
        handles[count++] = handle;
        listener_slot = count - 1;
      }
    }
    for (int i = 0; i < win.wake_count; i++) {
      HANDLE handle = (HANDLE)_get_osfhandle(win.wake[i]);
      if (handle && handle != INVALID_HANDLE_VALUE) {
        handles[count++] = handle;
      }
    }
    int waited = wait_for_events(timeout_ms, handles, count);
    if (waited >= 2) {
      if (waited - 2 == listener_slot) {
        return 0;
      }
      modifiers();
      return PlatformWake;
    }
    if (!waited) {
      return 0;
    }
  }
}

void platform_close(void) {
  windows_gpu_view_close(win.gpu);
  windows_capture_close();
  if (win.window && IsWindow(win.window)) {
    DestroyWindow(win.window);
  }
  UnregisterClassW(ZIRAN_WINDOW_CLASS, GetModuleHandleW(NULL));
  free(win.title);
  free(win.title_text);
  free(win.input);
  free(win.paste);
  free(win.compose);
  for (int i = 0; i < win.drop_count; i++) {
    free(win.drops[i]);
  }
  free(win.drops);
  memset(&win, 0, sizeof win);
}

int platform_dropped(const char *out[], int max) {
  int taken = 0;
  while (taken < max && win.drop_count > 0) {
    out[taken++] = win.drops[0];
    memmove(win.drops, win.drops + 1, (size_t)(win.drop_count - 1) * sizeof *win.drops);
    win.drop_count -= 1;
  }
  return taken;
}

/* A layout measures text before it applies the scene, so lists that are new in it
 * count from here on. */
static WindowsTextFont *page_font(int font, float size, int weight, int italic) {
  follow_fonts();
  return windows_font(font, size, weight, italic);
}

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  WindowsTextFont *f = page_font(font, size, weight, italic);
  return f ? windows_text_width(f, s, strlen(s), spacing) : 0;
}

int platform_text_height(int font, float size, int weight, int italic) {
  WindowsTextFont *f = page_font(font, size, weight, italic);
  return f ? windows_text_height(f) : 0;
}

PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  const WindowsTextFont *f = page_font(font, size, weight, italic);
  return f ? (PlatformFontMetrics){f->ascent, f->ascent, f->descent, f->gap}
           : (PlatformFontMetrics){0};
}
