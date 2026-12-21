/* Queue real platform updates across a resize on a private X server. */
#include "../src/platform/x11/platform.c"
#include <assert.h>

/* Font configuration is unchanged throughout this window-only check. */
void text_layout_clear_cache(void) {
  abort();
}

void x11_text_font_close(X11TextFont *font) {
  (void)font;
  abort();
}

static void geometry(int w, int h) {
  XSync(x11.d, False);
  XWindowAttributes actual;
  assert(XGetWindowAttributes(x11.d, x11.win, &actual));
  assert(actual.width == w && actual.height == h);
  assert(x11.w == w && x11.h == h);
}

int main(void) {
  x11.d = XOpenDisplay(NULL);
  assert(x11.d);
  x11.cmap = DefaultColormap(x11.d, DefaultScreen(x11.d));
  x11.visual = DefaultVisual(x11.d, DefaultScreen(x11.d));
  x11.win =
      XCreateSimpleWindow(x11.d, DefaultRootWindow(x11.d), 0, 0, 800, 600, 0, 0, 0);
  x11.w = app.w = 800;
  x11.h = app.h = 600;
  app.title = strdup("Resize test");
  pump.commands_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  assert(pump.commands_fd >= 0);
  pump.started = 1;
  static App scene;
  scene.w = 800;
  scene.h = 600;
  scene.title = "Updated title";
  scene.cursor = CURSOR_NONE;
  scene.bg = 0x123456;
  assert(platform_apply(&scene) == 0);
  assert(pump.head);

  /* The server processes the owner's resize before the queued metadata. */
  XResizeWindow(x11.d, x11.win, 1100, 750);
  x11.w = 1100;
  x11.h = 750;
  run_commands();
  geometry(1100, 750);

  /* Catch up with the resize event, then update just the cursor again. */
  app.w = scene.w = 1100;
  app.h = scene.h = 750;
  scene.cursor = 0;
  assert(platform_apply(&scene) == 0);
  run_commands();
  geometry(1100, 750);

  /* Deliberate application size changes still reach the server. */
  scene.w = 900;
  scene.h = 650;
  assert(platform_apply(&scene) == 0);
  run_commands();
  geometry(900, 650);
  assert(platform_apply(&scene) == 0 && !pump.head);

  close(pump.commands_fd);
  free(app.title);
  free(x11.title);
  XDestroyWindow(x11.d, x11.win);
  XCloseDisplay(x11.d);
  puts("X11 queued metadata preserves owner resize; explicit resize passed");
  return 0;
}
