/* Compare server cursor pixels with the same display's themed X cursors. */
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Display *display;
static Window window;

static XFixesCursorImage *sample(unsigned shape) {
  Window root = DefaultRootWindow(display);
  XDefineCursor(display, root, XCreateFontCursor(display, shape));
  return XFixesGetCursorImage(display);
}

static void expect(const char *name, XFixesCursorImage *want) {
  for (int i = 0; i < 100; i++) {
    usleep(20000);
    XFixesCursorImage *got = XFixesGetCursorImage(display);
    int equal = got->width == want->width && got->height == want->height &&
                got->xhot == want->xhot && got->yhot == want->yhot &&
                !memcmp(got->pixels, want->pixels,
                        want->width * want->height * sizeof *want->pixels);
    XFree(got);
    if (equal) {
      printf("PASS %s\n", name);
      return;
    }
  }
  fprintf(stderr, "Wrong cursor at %s\n", name);
  exit(1);
}

static void move(int x, int y) {
  XWarpPointer(display, None, window, 0, 0, 0, 0, x, y);
  XFlush(display);
}

/* Every window of an app needs the cursor, not only its first one. */
static void windows(char **names, XFixesCursorImage *hand, XFixesCursorImage *text,
                    XFixesCursorImage *arrow) {
  for (; *names; names++) {
    window = strtoul(*names, NULL, 10);
    XRaiseWindow(display, window);
    move(100, 25);
    expect("button in another window", hand);
    move(100, 75);
    expect("input in another window", text);
    move(100, 150);
    expect("blank part of another window", arrow);
  }
}

int main(int argc, char **argv) {
  assert(argc >= 2 && getenv("XAUTHORITY") &&
         strstr(getenv("XAUTHORITY"), "/xvfb-run."));
  display = XOpenDisplay(NULL);
  assert(display);
  window = strtoul(argv[1], NULL, 10);
  XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0, 1270, 1010);
  XFixesCursorImage *hand = sample(XC_hand2), *text = sample(XC_xterm),
                    *arrow = sample(XC_left_ptr);
  if (argc > 2) {
    windows(argv + 1, hand, text, arrow);
    return 0;
  }
  move(300, 20);
  expect("background", arrow);
  move(250, 80);
  expect("tab above a later swipe surface", hand);
  move(340, 80);
  expect("blank part of tab bar", arrow);
  move(20, 270);
  expect("pressable button", hand);
  move(120, 270);
  expect("child of a passive press listener", arrow);
  move(185, 270);
  expect("passive press listener", arrow);
  move(300, 20);
  expect("leaving press handler", arrow);
  move(160, 20);
  expect("click handler", hand);
  move(20, 70);
  expect("input", text);
  move(20, 120);
  expect("disabled button", arrow);
  move(20, 220);
  expect("checkbox label", hand);
  move(300, 20);
  expect("leaving label", arrow);
  move(20, 170);
  expect("button", hand);
  move(300, 20);
  expect("leaving button", arrow);
  move(20, 20);
  expect("nested child", hand);
  XTestFakeButtonEvent(display, 1, True, 0);
  XTestFakeButtonEvent(display, 1, False, 0);
  XFlush(display);
  for (int i = 0;; i++) {
    char *title = NULL;
    assert(i < 100 && XFetchName(display, window, &title));
    int clicked = !strcmp(title, "Cursor clicked");
    XFree(title);
    if (clicked) {
      break;
    }
    usleep(20000);
  }
  usleep(100000);
  expect("replacement under stationary mouse", hand);
  move(300, 20);
  expect("leaving replacement", arrow);
  /* Moving the window causes a crossing without any MotionNotify. */
  XMoveWindow(display, window, 0, 0);
  XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0, 620, 520);
  XSync(display, False);
  XMoveWindow(display, window, 600, 500);
  XFlush(display);
  expect("window moved under mouse", hand);
  XFree(hand);
  XFree(text);
  XFree(arrow);
  XCloseDisplay(display);
}
