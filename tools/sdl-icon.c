/* Old standalone SDL applications have no icon API in their renderer. Only
 * consider new windows of the process we start. Never attach to a running app. */
#include "platform/x11/icon_pixels.h"
#include <X11/Xutil.h>
#include <gdk/gdk.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int gone(Display *display, XErrorEvent *event) {
  (void)display;
  (void)event;
  /* A short-lived window can disappear between an event and XGetWindowProperty. */
  return 0;
}

static int matches(Display *d, Window w, pid_t pid, const char *name) {
  Atom type;
  int format;
  unsigned long count, left;
  unsigned char *data = NULL;
  int ok = XGetWindowProperty(d, w, XInternAtom(d, "_NET_WM_PID", False), 0, 1, False,
                              XA_CARDINAL, &type, &format, &count, &left,
                              &data) == Success &&
           type == XA_CARDINAL && format == 32 && count == 1 && !left &&
           *(unsigned long *)data == (unsigned long)pid;
  XFree(data);
  XClassHint hint = {0};
  if (!ok || !XGetClassHint(d, w, &hint)) {
    return 0;
  }
  ok = !g_strcmp0(hint.res_class, name) && !g_strcmp0(hint.res_name, name);
  XFree(hint.res_class);
  XFree(hint.res_name);
  if (!ok) {
    return 0;
  }
  data = NULL;
  ok = XGetWindowProperty(d, w, XInternAtom(d, "_NET_WM_ICON", False), 0, 0, False,
                          AnyPropertyType, &type, &format, &count, &left,
                          &data) == Success &&
       type == None;
  XFree(data);
  return ok;
}

static void set_icon(Display *d, Window w, const char *path) {
  GdkPixbuf *image = gdk_pixbuf_new_from_file_at_scale(path, 256, 256, TRUE, NULL);
  if (!image) {
    return;
  }
  cairo_surface_t *surface = cairo_image_surface_create(
      CAIRO_FORMAT_ARGB32, gdk_pixbuf_get_width(image), gdk_pixbuf_get_height(image));
  cairo_t *cr = cairo_create(surface);
  gdk_cairo_set_source_pixbuf(cr, image, 0, 0);
  cairo_paint(cr);
  cairo_destroy(cr);
  g_object_unref(image);
  if (cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS) {
    publish_icon(d, w, surface);
  }
  cairo_surface_destroy(surface);
}

int main(int argc, char **argv) {
  if (argc < 3 || !g_path_is_absolute(argv[1]) || !g_path_is_absolute(argv[2])) {
    return 2;
  }
  const char *name = strrchr(argv[2], '/') + 1;
  g_setenv("SDL_VIDEO_WAYLAND_WMCLASS", name, FALSE);
  Display *d = XOpenDisplay(NULL);
  if (d) {
    XSelectInput(d, DefaultRootWindow(d), SubstructureNotifyMask);
    XSync(d, False);
  }
  pid_t child = d ? fork() : 0;
  if (child <= 0) {
    execv(argv[2], argv + 2);
    perror(argv[2]);
    _exit(127);
  }
  XSetErrorHandler(gone);
  struct pollfd socket = {ConnectionNumber(d), POLLIN, 0};
  gint64 end = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
  while (g_get_monotonic_time() < end && waitpid(child, NULL, WNOHANG) == 0) {
    if (!XPending(d)) {
      poll(&socket, 1, 100);
      continue;
    }
    XEvent event;
    XNextEvent(d, &event);
    Window w = event.type == MapNotify        ? event.xmap.window
               : event.type == ReparentNotify ? event.xreparent.window
                                              : None;
    if (w && matches(d, w, child, name)) {
      set_icon(d, w, argv[1]);
      break;
    }
  }
  XCloseDisplay(d);
  return 0;
}
