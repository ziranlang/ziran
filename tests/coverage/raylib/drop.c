/* A private Xdnd source. Exercise GLFW and SDL's actual URI list decoding. */
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Display *display;
static Window source, target;

static Atom atom(const char *name) {
  return XInternAtom(display, name, False);
}

static void send_message(const char *name, long a, long b, long c, long d) {
  XEvent event = {0};
  event.xclient.type = ClientMessage;
  event.xclient.window = target;
  event.xclient.message_type = atom(name);
  event.xclient.format = 32;
  event.xclient.data.l[0] = source;
  event.xclient.data.l[1] = a;
  event.xclient.data.l[2] = b;
  event.xclient.data.l[3] = c;
  event.xclient.data.l[4] = d;
  XSendEvent(display, target, False, NoEventMask, &event);
}

int main(int argc, char **argv) {
  if (argc != 3 || !(display = XOpenDisplay(NULL))) {
    return 1;
  }
  target = strtoul(argv[1], NULL, 0);
  source =
      XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
  Atom uris = atom("text/uri-list"), selection = atom("XdndSelection");
  XSetSelectionOwner(display, selection, source, CurrentTime);
  if (XGetSelectionOwner(display, selection) != source) {
    return 1;
  }
  send_message("XdndEnter", 5L << 24, uris, 0, 0);
  send_message("XdndPosition", 0, (618L << 16) | 500, CurrentTime,
               atom("XdndActionCopy"));
  for (;;) {
    XEvent event;
    XNextEvent(display, &event);
    if (event.type == ClientMessage &&
        event.xclient.message_type == atom("XdndStatus")) {
      if (!(event.xclient.data.l[1] & 1)) {
        fprintf(stderr, "Window rejected the URI list\n");
        return 1;
      }
      send_message("XdndDrop", 0, CurrentTime, 0, 0);
    } else if (event.type == SelectionRequest) {
      XSelectionRequestEvent req = event.xselectionrequest;
      if (req.selection != selection || req.target != uris || !req.property) {
        return 1;
      }
      XChangeProperty(display, req.requestor, req.property, uris, 8, PropModeReplace,
                      (unsigned char *)argv[2], strlen(argv[2]));
      XEvent reply = {0};
      reply.xselection.type = SelectionNotify;
      reply.xselection.requestor = req.requestor;
      reply.xselection.selection = selection;
      reply.xselection.target = uris;
      reply.xselection.property = req.property;
      reply.xselection.time = req.time;
      XSendEvent(display, req.requestor, False, NoEventMask, &reply);
    } else if (event.type == ClientMessage &&
               event.xclient.message_type == atom("XdndFinished")) {
      XCloseDisplay(display);
      return 0;
    }
  }
}
