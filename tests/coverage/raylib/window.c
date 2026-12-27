/* A real window on the private X11 desktop or a canvas in private Chromium.
 * The two environments have a single display at scale 1. */
#include "releases.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef RAYLIB_REFERENCE
#define Font X11Font
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xfixes.h>
#include <X11/Xcursor/Xcursor.h>
#undef Font
static Display *display;

static Window find_window(const char *title) {
  Window root, parent, *children = NULL, found = 0;
  unsigned count = 0;
  XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children, &count);
  for (unsigned i = 0; i < count; i++) {
    char *text = NULL;
    if (XFetchName(display, children[i], &text) && text) {
      if (!strcmp(text, title)) {
        found = children[i];
      }
      XFree(text);
    }
  }
  if (children) {
    XFree(children);
  }
  return found;
}

static int titled(const char *title) {
  return find_window(title) != 0;
}

// GLFW can create unnamed X11 cursors. Compare the complete displayed shape
// and hotspot to the system theme, separately from the requested cursor ID.
static XFixesCursorImage *default_shape;

static int active_cursor(void) {
  XFixesCursorImage *shape = XFixesGetCursorImage(display);
  if (!shape || !default_shape) {
    abort();
  }
  static const char *names[] = {
      "default",   "text",        "crosshair",   "pointer",    "ew-resize",
      "ns-resize", "nwse-resize", "nesw-resize", "all-scroll", "not-allowed"};
  static const int ids[] = {0, 1, 3, 11, 7, 8, 5, 6, 9, 10};
  int id = -1;
  if (shape->width == default_shape->width && shape->height == default_shape->height &&
      shape->xhot == default_shape->xhot && shape->yhot == default_shape->yhot &&
      !memcmp(shape->pixels, default_shape->pixels,
              shape->width * shape->height * sizeof(*shape->pixels))) {
    id = 0;
  }
  for (int i = 0; i < 10; i++) {
    XcursorImage *icon = XcursorLibraryLoadImage(names[i], "Adwaita", 24);
    if (!icon) {
      abort();
    }
    int match = shape->width == icon->width && shape->height == icon->height &&
                shape->xhot == icon->xhot && shape->yhot == icon->yhot;
    for (unsigned j = 0; match && j < icon->width * icon->height; j++) {
      match = (unsigned)shape->pixels[j] == icon->pixels[j];
    }
    if (match) {
      if (id >= 0 && id != ids[i]) {
        abort();
      }
      id = ids[i];
    }
    XcursorImageDestroy(icon);
  }
  XFree(shape);
  if (id < 0) {
    abort();
  }
  return id;
}

static Vector2 limits(int maximum) {
  XSizeHints hints = {0};
  long flags = 0;
  if (!XGetWMNormalHints(display, find_window("Canvas two"), &hints, &flags)) {
    abort();
  }
  return maximum ? (Vector2){hints.max_width, hints.max_height}
                 : (Vector2){hints.min_width, hints.min_height};
}

static Vector2 icon_size(int index) {
  Atom type;
  int format = 0;
  unsigned long count = 0, after = 0;
  unsigned char *data = NULL;
  XGetWindowProperty(display, find_window("Canvas two"),
                     XInternAtom(display, "_NET_WM_ICON", False), 0, 65536, False,
                     XA_CARDINAL, &type, &format, &count, &after, &data);
  if (!data || format != 32 || after) {
    abort();
  }
  Vector2 size = {0};
  const unsigned long *words = (const unsigned long *)data;
  for (unsigned long i = 0; i + 2 <= count;) {
    unsigned long width = words[i], height = words[i + 1];
    if (!width || !height || width > (count - i - 2) / height) {
      abort();
    }
    if (index-- == 0) {
      size = (Vector2){width, height};
      break;
    }
    i += 2 + width * height;
  }
  XFree(data);
  return size;
}

static int opacity(void) {
  Atom type;
  int format = 0;
  unsigned long count = 0, after = 0;
  unsigned char *data = NULL;
  XGetWindowProperty(display, find_window("Canvas two"),
                     XInternAtom(display, "_NET_WM_WINDOW_OPACITY", False), 0, 1, False,
                     XA_CARDINAL, &type, &format, &count, &after, &data);
  if (!data || count != 1 || format != 32) {
    abort();
  }
  int value =
      (int)(((unsigned int)*(unsigned long *)data) * 1000.0 / 4294967295.0 + 0.5);
  XFree(data);
  return value;
}

static int pixel(int x, int y) {
  Window w = find_window("Canvas two");
  if (!w) {
    abort();
  }
  XImage *image = XGetImage(display, w, x, y, 1, 1, AllPlanes, ZPixmap);
  if (!image) {
    abort();
  }
  int rgb = XGetPixel(image, 0, 0) & 0xffffff;
  XDestroyImage(image);
  return rgb;
}
#else
static int active_cursor(void) {
  zx_value shape = zr_window_query("getCursor", 0, 0);
  return zxv_is_number(shape) ? (int)zx_number(shape) : -1;
}

static Vector2 icon_size(int index) {
  return zr_window_vector(zr_window_query("iconSize", index, 0));
}

static Vector2 limits(int maximum) {
  return zr_window_vector(zr_window_query(maximum ? "getMaxSize" : "getMinSize", 0, 0));
}

static int opacity(void) {
  return zr_window_number(zr_window_query("getOpacity", 0, 0));
}

static int titled(const char *title) {
  return zx_equal(zr_window_query("getTitle", 0, 0), zxv_string(title));
}

static int pixel(int x, int y) {
  zx_value rgb = zr_window_query("pixel", x, y);
  if (!zxv_is_number(rgb)) {
    abort();
  }
  return (int)zx_number(rgb);
}
#endif
/* Use the pinned library's own joystick event entry points. No system device
 * is configured. ZX uses the same raw sample at its C99 mapping boundary. */
#define PAD_GUID "03000000abcd00001234000000000000"
#define FIRST PAD_GUID ",First,a:b1,leftx:a0,dpup:h0.1,"
#define SECOND PAD_GUID ",Second,a:b2,leftx:a1,dpup:h0.2,"
#ifdef RAYLIB_REFERENCE
#include <fcntl.h>
#include <unistd.h>
typedef struct _GLFWjoystick Joystick;
extern Joystick *_glfwAllocJoystick(const char *, const char *, int, int, int);
extern void _glfwInputJoystick(Joystick *, int);
extern void _glfwInputJoystickAxis(Joystick *, int, float);
extern void _glfwInputJoystickButton(Joystick *, int, char);
extern void _glfwInputJoystickHat(Joystick *, int, char);
extern void _glfwFreeJoystick(Joystick *);
extern int glfwJoystickPresent(int);
#endif

static void mapping(const char *line) {
  int result = SetGamepadMappings(line);
  PollInputEvents();
#ifndef RAYLIB_REFERENCE
  zr_pad_sample sample = {0};
  strcpy(sample.guid, PAD_GUID);
  strcpy(sample.name, "Axis test");
  sample.na = 2;
  sample.nb = 3;
  sample.nh = 1;
  sample.axes[0] = 0.75f;
  sample.axes[1] = -0.5f;
  sample.buttons[1] = 1;
  sample.hats[0] = 1;
  zr_gamepad_sample(0, &sample);
#endif
  int a = GAMEPAD_BUTTON_RIGHT_FACE_DOWN;
  printf(" %d %d %d %d %d %d %d %d", result, IsGamepadButtonDown(0, a),
         IsGamepadButtonPressed(0, a), IsGamepadButtonReleased(0, a),
         IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP),
         (int)(100 * GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)),
         (int)(100 * GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X)),
         GetGamepadButtonPressed());
}

static void mappings(int before) {
#ifdef RAYLIB_REFERENCE
  /* The zero-initialized Linux slot polls fd 0. Give it an empty nonblocking
   * event queue so it cannot read the driver's input or block in read(). */
  int queue[2], saved = dup(STDIN_FILENO);
  if (saved < 0 || pipe(queue) || fcntl(queue[0], F_SETFL, O_NONBLOCK) ||
      dup2(queue[0], STDIN_FILENO) < 0 || glfwJoystickPresent(0)) {
    abort();
  }
  Joystick *pad = _glfwAllocJoystick("Axis test", PAD_GUID, 2, 3, 1);
  if (!pad) {
    abort();
  }
  _glfwInputJoystickAxis(pad, 0, 0.75f);
  _glfwInputJoystickAxis(pad, 1, -0.5f);
  _glfwInputJoystickButton(pad, 1, 1);
  _glfwInputJoystickHat(pad, 0, 1);
  _glfwInputJoystick(pad, 0x40001); /* GLFW_CONNECTED */
#endif
  printf("SetGamepadMappings %d", before);
  mapping(FIRST);
  mapping(FIRST);
  mapping(SECOND);
  mapping(FIRST "platform:Windows,");
  mapping("invalid");
  mapping("# comment\r\n" SECOND "\n" FIRST);
  mapping(PAD_GUID ",Modifiers,a:b1,leftx:a1~,rightx:+a0,dpup:h0.1,");
  mapping(PAD_GUID ",Outside,a:b1,leftx:a2,");
  mapping(PAD_GUID ",Buttons,leftx:b1,rightx:b2,");
  printf("\n");
#ifdef RAYLIB_REFERENCE
  _glfwInputJoystick(pad, 0x40002); /* GLFW_DISCONNECTED */
  _glfwFreeJoystick(pad);
  if (dup2(saved, STDIN_FILENO) < 0) {
    abort();
  }
  close(saved);
  close(queue[0]);
  close(queue[1]);
#endif
}

#undef FIRST
#undef SECOND
#undef PAD_GUID

static int label(int key) {
  const char *name = GetKeyName(key);
  return name && *name ? (unsigned char)name[0] : 0;
}

// The driver owns the PNG until the window requests a delayed key. It then
// replaces the selection with UTF-8 text before waking the application.
static void transfers(void) {
  Image first = GetClipboardImage();
  Image second = GetClipboardImage();
  if (!IsImageValid(first) || !IsImageValid(second) || first.data == second.data) {
    abort();
  }
  Color a = GetImageColor(first, 0, 0);
  UnloadImage(first);
  Color b = GetImageColor(second, 1, 0);
  printf("GetClipboardImage %d %d %d %d %d %d %d %d %d %d\n", second.width,
         second.height, a.r, a.g, a.b, a.a, b.r, b.g, b.b, b.a);
  UnloadImage(second);
  PollInputEvents();
  EnableEventWaiting();
  SetWindowTitle("Await B");
  double longest = 0;
  for (int i = 0; i < 64 && !IsKeyPressed(KEY_B); ++i) {
    BeginDrawing();
    double start = GetTime();
    EndDrawing();
    double elapsed = GetTime() - start;
    if (elapsed > longest) {
      longest = elapsed;
    }
  }
  int pressed = IsKeyPressed(KEY_B);
  printf("EnableEventWaiting %d %d\n", pressed, longest >= .15);
  DisableEventWaiting();
  for (int i = 0; i < 8; ++i) {
    BeginDrawing();
    EndDrawing();
  }
  printf("DisableEventWaiting %d %d\n", IsKeyDown(KEY_B), IsKeyPressed(KEY_B));
  const char *text = GetClipboardText();
  int received = text && strcmp(text, "External ▲ 😀\nline two") == 0;
  SetClipboardText("Replacement");
  text = GetClipboardText();
  int replaced = text && strcmp(text, "Replacement") == 0;
  printf("GetClipboardText %d %d\n", received, replaced);
#ifdef RAYLIB_REFERENCE
  if (!received || !replaced || !pressed || longest < .15 || !IsKeyDown(KEY_B) ||
      IsKeyPressed(KEY_B)) {
    abort();
  }
#endif
}

#define HEADER(name, expression) printf("header/%s %d\n", #name, (int)(expression))

static int cursor_id(MouseCursor shape) {
  SetMouseCursor(shape);
  PollInputEvents();
  return active_cursor();
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  int beforeInit = SetGamepadMappings("");
  InitWindow(96, 64, "Canvas one");
  if (!IsWindowReady()) {
    return 1;
  }
#ifdef RAYLIB_REFERENCE
  display = XOpenDisplay(NULL);
  if (!display) {
    return 1;
  }
#endif
  PollInputEvents();
  int named = titled("Canvas one");
  SetWindowTitle("Canvas two");
  PollInputEvents();
  printf("SetWindowTitle %d %d %d\n", named, titled("Canvas one"),
         titled("Canvas two"));
  Image icons[] = {GenImageColor(16, 16, RED), GenImageColor(32, 32, BLUE),
                   GenImageColor(24, 24, GREEN)};
  SetWindowIcon(icons[2]);
  PollInputEvents();
  Vector2 single = icon_size(0);
  SetWindowIcons(icons, 2);
  PollInputEvents();
  Vector2 small = icon_size(0), large = icon_size(1), extra = icon_size(2);
  printf("SetWindowIcons %d %d %d %d %d\n", (int)small.x, (int)small.y, (int)large.x,
         (int)large.y, (int)extra.x);
  SetWindowIcon(icons[0]);
  PollInputEvents();
  Vector2 replacement = icon_size(0), removed = icon_size(1);
  printf("SetWindowIcon %d %d %d %d %d\n", (int)single.x, (int)single.y,
         (int)replacement.x, (int)replacement.y, (int)removed.x);
  for (int i = 0; i < 3; ++i) {
    UnloadImage(icons[i]);
  }
  SetWindowPosition(41, 53);
  PollInputEvents();
  Vector2 a = GetWindowPosition();
  SetWindowPosition(122, 104);
  PollInputEvents();
  Vector2 b = GetWindowPosition();
  printf("SetWindowPosition %d %d %d %d\n", (int)a.x, (int)a.y, (int)b.x, (int)b.y);
  printf("GetWindowPosition %d %d\n", (int)(b.x - a.x), (int)(b.y - a.y));
  SetWindowMonitor(0);
  PollInputEvents();
  Vector2 centered = GetWindowPosition();
  printf("SetWindowMonitor %d %d %d %d\n", (int)b.x, (int)b.y, (int)centered.x,
         (int)centered.y);
  printf("GetMonitorCount %d\n", GetMonitorCount());
  printf("GetCurrentMonitor %d\n", GetCurrentMonitor());
  Vector2 pos = GetMonitorPosition(0), dpi = GetWindowScaleDPI();
  printf("GetMonitorPosition %d %d\n", (int)pos.x, (int)pos.y);
  printf("GetWindowScaleDPI %d %d\n", (int)(dpi.x * 100), (int)(dpi.y * 100));
  printf("GetMonitorWidth %d\n", GetMonitorWidth(0));
  printf("GetMonitorHeight %d\n", GetMonitorHeight(0));
  const char *monitorName = GetMonitorName(0);
  printf("GetMonitorName %s", monitorName ? monitorName : "(null)");
  const char *below = GetMonitorName(-1);
  int lowEmpty = below && !below[0];
  const char *above = GetMonitorName(GetMonitorCount());
  int highEmpty = above && !above[0];
  monitorName = GetMonitorName(0);
  printf(" %d %d %s\n", lowEmpty, highEmpty, monitorName ? monitorName : "(null)");
  printf("GetKeyName %d %d %d %d %d\n", label(KEY_A), label(KEY_Z), label(KEY_FIVE),
         label(KEY_MINUS), label(KEY_ENTER));
  int before = IsWindowHidden();
  SetWindowState(FLAG_WINDOW_HIDDEN | FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_ALWAYS_RUN);
  printf("SetWindowState %d %d %d %d\n", before, IsWindowHidden(),
         IsWindowState(FLAG_WINDOW_RESIZABLE), IsWindowState(FLAG_WINDOW_ALWAYS_RUN));
  ClearWindowState(FLAG_WINDOW_HIDDEN | FLAG_WINDOW_ALWAYS_RUN);
  printf("ClearWindowState %d %d %d\n", IsWindowHidden(),
         IsWindowState(FLAG_WINDOW_RESIZABLE), IsWindowState(FLAG_WINDOW_ALWAYS_RUN));
  PollInputEvents();
  SetWindowMinSize(38, 23);
  SetWindowMaxSize(240, 155);
  PollInputEvents();
  Vector2 minimum = limits(0), maximum = limits(1);
  printf("SetWindowMinSize %d %d\n", (int)minimum.x, (int)minimum.y);
  printf("SetWindowMaxSize %d %d\n", (int)maximum.x, (int)maximum.y);
  SetWindowOpacity(0.375f);
  PollInputEvents();
  int dim = opacity();
  SetWindowOpacity(0.75f);
  PollInputEvents();
  printf("SetWindowOpacity %d %d\n", dim, opacity());
  SetWindowOpacity(1);
  SetMousePosition(19, 15);
  PollInputEvents();
#ifdef RAYLIB_REFERENCE
  default_shape = XFixesGetCursorImage(display);
#endif
  int shapes[] = {MOUSE_CURSOR_IBEAM, MOUSE_CURSOR_CROSSHAIR,
                  MOUSE_CURSOR_POINTING_HAND, MOUSE_CURSOR_ARROW};
  int active[4];
  for (int i = 0; i < 4; ++i) {
    SetMouseCursor(shapes[i]);
    PollInputEvents();
    active[i] = active_cursor();
  }
  printf("SetMouseCursor %d %d %d %d\n", active[0], active[1], active[2], active[3]);
  HEADER(MouseCursor, cursor_id((MouseCursor)MOUSE_CURSOR_RESIZE_NS));
  HEADER(MOUSE_CURSOR_POINTING_HAND, cursor_id(MOUSE_CURSOR_POINTING_HAND));
  HEADER(MOUSE_CURSOR_DEFAULT, cursor_id(MOUSE_CURSOR_DEFAULT));
  HEADER(MOUSE_CURSOR_IBEAM, cursor_id(MOUSE_CURSOR_IBEAM));
  HEADER(MOUSE_CURSOR_CROSSHAIR, cursor_id(MOUSE_CURSOR_CROSSHAIR));
  HEADER(MOUSE_CURSOR_RESIZE_EW, cursor_id(MOUSE_CURSOR_RESIZE_EW));
  HEADER(MOUSE_CURSOR_RESIZE_NS, cursor_id(MOUSE_CURSOR_RESIZE_NS));
  HEADER(MOUSE_CURSOR_RESIZE_NWSE, cursor_id(MOUSE_CURSOR_RESIZE_NWSE));
  HEADER(MOUSE_CURSOR_RESIZE_NESW, cursor_id(MOUSE_CURSOR_RESIZE_NESW));
  HEADER(MOUSE_CURSOR_RESIZE_ALL, cursor_id(MOUSE_CURSOR_RESIZE_ALL));
  HEADER(MOUSE_CURSOR_NOT_ALLOWED, cursor_id(MOUSE_CURSOR_NOT_ALLOWED));
  HEADER(MOUSE_CURSOR_ARROW, cursor_id(MOUSE_CURSOR_ARROW));
#ifdef RAYLIB_REFERENCE
  XFree(default_shape);
#endif
  int start = IsCursorHidden();
  HideCursor();
  int hidden = IsCursorHidden();
  printf("HideCursor %d %d\n", start, hidden);
  ShowCursor();
  int shown = IsCursorHidden();
  printf("ShowCursor %d %d\n", hidden, shown);
  printf("IsCursorHidden %d %d %d\n", start, hidden, shown);
  SetMousePosition(13, 17);
  DisableCursor();
  printf("DisableCursor %d %d %d\n", IsCursorHidden(), GetMouseX(), GetMouseY());
  SetMousePosition(21, 9);
  EnableCursor();
  printf("EnableCursor %d %d %d\n", IsCursorHidden(), GetMouseX(), GetMouseY());
  BeginDrawing();
  ClearBackground(RED);
  EndDrawing();
  int first = pixel(9, 8);
  ClearBackground(BLUE);
  SwapScreenBuffer();
  printf("SwapScreenBuffer %d %d\n", first, pixel(9, 8));
#ifdef RAYLIB_REFERENCE
  XCloseDisplay(display);
#endif
  mappings(beforeInit);
  transfers();
  CloseWindow();
  InitWindow(96, 64, "Key test");
  if (!IsWindowReady()) {
    return 1;
  }
  int empty = !IsFileDropped() && LoadDroppedFiles().count == 0;
  SetExitKey(KEY_A);
  // The driver reads the selection while the owner is still polling events.
  SetClipboardText("ZX café ★\nnext");
  SetWindowTitle("Await escape");
  double deadline = GetTime() + 8;
  /* The driver types the ephemeral loopback port before Escape. */
  int escaped = 0, port = 0;
  while (GetTime() < deadline) {
    PollInputEvents();
    int key;
    while ((key = GetKeyPressed()) != 0) {
      if (key == KEY_ESCAPE) {
        escaped = 1;
      } else if (key >= KEY_ZERO && key <= KEY_NINE && port <= 6553) {
        port = port * 10 + key - KEY_ZERO;
      }
    }
    if (escaped && !IsWindowFocused() && IsCursorOnScreen()) {
      break;
    }
    WaitTime(0.005);
  }
  int shouldClose = WindowShouldClose(), inside = IsCursorOnScreen(),
      blurred = !IsWindowFocused();
  FilePathList files = LoadDroppedFiles();
  int present = IsFileDropped(), again = LoadDroppedFiles().paths == files.paths;
  int firstName =
      files.count == 2 && !strcmp(GetFileName(files.paths[0]), "one file.txt");
  int secondName = files.count == 2 && !strcmp(GetFileName(files.paths[1]), "café.png");
#ifdef RAYLIB_REFERENCE
  if (!empty || !present || !firstName || !secondName || !again) {
    abort();
  }
#endif
  printf("LoadDroppedFiles %u %d %d %d\n", files.count, firstName, secondName, again);
  if (files.count == 2) {
    watch(files.paths[0]);
    watch(files.paths[1]);
  }
  watch(files.paths);
  UnloadDroppedFiles(files);
  FilePathList cleared = LoadDroppedFiles();
  printf("UnloadDroppedFiles %d %u %d\n", release_mask(), cleared.count,
         cleared.paths == NULL);
  printf("IsFileDropped %d %d %d\n", empty, present, IsFileDropped());
  SetWindowFocused();
  deadline = GetTime() + 5;
  while (!IsWindowFocused() && GetTime() < deadline) {
    PollInputEvents();
    WaitTime(0.005);
  }
  int focused = IsWindowFocused();
  int pressed = IsKeyDown(KEY_A);
  SetWindowTitle("Await A");
  deadline = GetTime() + 8;
  while (GetTime() < deadline) {
    PollInputEvents();
    if (GetKeyPressed() == KEY_A || IsKeyDown(KEY_A)) {
      pressed = 1;
    }
    if (pressed && !IsCursorOnScreen()) {
      break;
    }
    WaitTime(0.005);
  }
#ifdef RAYLIB_REFERENCE
  /* A missed X11 event is an invalid reference, never a passing baseline. */
  if (!escaped || shouldClose || !pressed || !WindowShouldClose() || !blurred ||
      !focused || !inside || IsCursorOnScreen()) {
    abort();
  }
#endif
  printf("SetExitKey %d %d %d %d\n", escaped, shouldClose, pressed,
         WindowShouldClose());
  printf("SetWindowFocused %d %d\n", blurred, focused);
  printf("IsCursorOnScreen %d %d\n", inside, IsCursorOnScreen());
  if (port < 1024 || port > 65535) {
    return 1;
  }
  /* The driver reports the target actually requested by the browser. */
  OpenURL(TextFormat("http://127.0.0.1:%d%s", port, "/open?one=a%20b&two=2"));
  CloseWindow();
  return 0;
}
