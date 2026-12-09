#include "clipboard.h"
#include "../../platform.h"
#include <X11/Xatom.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct Transfer {
  Window window;
  Atom property;
  char *text;
  size_t offset, length;
  struct Transfer *next;
} Transfer;

static Display *display;
static Window window, sync_window;

typedef struct {
  char *text;
  size_t length;
  int incremental;
} ClipboardRead;

static Atom clipboard, utf8, targets, property, sync_property, incremental;
static char *owned;
static unsigned long clipboard_revision;
static ClipboardRead async_read, sync_read;
static Transfer *transfers;

static void fail(void) {
  fputs("x11: clipboard transfer failed\n", stderr);
  exit(1);
}

void x11_clipboard_open(Display *d, Window w) {
  display = d;
  window = w;
  XSetWindowAttributes attributes = {.event_mask = PropertyChangeMask};
  sync_window = XCreateWindow(d, w, 0, 0, 1, 1, 0, 0, InputOnly, CopyFromParent,
                              CWEventMask, &attributes);
  clipboard = XInternAtom(d, "CLIPBOARD", False);
  utf8 = XInternAtom(d, "UTF8_STRING", False);
  targets = XInternAtom(d, "TARGETS", False);
  property = XInternAtom(d, "ZIRAN_CLIPBOARD", False);
  sync_property = XInternAtom(d, "ZIRAN_CLIPBOARD_SYNC", False);
  incremental = XInternAtom(d, "INCR", False);
}

void platform_clipboard_write(const char *text) {
  free(owned);
  owned = strdup(text);
  if (!owned) {
    fail();
  }
  XSetSelectionOwner(display, clipboard, window, CurrentTime);
  if (++clipboard_revision == 0) {
    ++clipboard_revision;
  }
  XFlush(display);
}

unsigned long platform_clipboard_revision(void) {
  return clipboard_revision;
}

int platform_clipboard_clear_revision(unsigned long revision) {
  if (!owned || revision != clipboard_revision) {
    return 0;
  }
  /* Hold the server while checking and relinquishing ownership so another
     client's new selection cannot be cleared between the two requests. */
  XGrabServer(display);
  int current = XGetSelectionOwner(display, clipboard) == window;
  if (current) {
    XSetSelectionOwner(display, clipboard, None, CurrentTime);
    volatile char *text = owned;
    for (size_t i = 0, length = strlen(owned); i < length; i++) {
      text[i] = 0;
    }
    free(owned);
    owned = NULL;
  }
  XUngrabServer(display);
  XFlush(display);
  return current;
}

static void clear_read(ClipboardRead *read) {
  free(read->text);
  *read = (ClipboardRead){0};
}

void platform_clipboard_read(void) {
  clear_read(&async_read);
  XConvertSelection(display, clipboard, utf8, property, window, CurrentTime);
  XFlush(display);
}

const char *platform_clipboard_text(void) {
  return async_read.text ? async_read.text : "";
}

static void request(const XSelectionRequestEvent *request) {
  Atom destination = request->property ? request->property : request->target;
  XEvent reply = {0};
  reply.xselection = (XSelectionEvent){.type = SelectionNotify,
                                       .display = display,
                                       .requestor = request->requestor,
                                       .selection = request->selection,
                                       .target = request->target,
                                       .time = request->time,
                                       .property = None};
  if (request->target == targets) {
    Atom supported[] = {targets, utf8};
    XChangeProperty(display, request->requestor, destination, XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)supported, 2);
    reply.xselection.property = destination;
  } else if (request->target == utf8 && owned) {
    size_t length = strlen(owned);
    if (length <= 65536) {
      XChangeProperty(display, request->requestor, destination, utf8, 8,
                      PropModeReplace, (unsigned char *)owned, (int)length);
    } else {
      Transfer *transfer = malloc(sizeof *transfer);
      if (!transfer) {
        fail();
      }
      *transfer = (Transfer){request->requestor, destination, strdup(owned), 0, length,
                             transfers};
      if (!transfer->text) {
        fail();
      }
      transfers = transfer;
      unsigned long size = length > ULONG_MAX ? ULONG_MAX : (unsigned long)length;
      if (request->requestor != window) {
        XSelectInput(display, request->requestor, PropertyChangeMask);
      }
      XChangeProperty(display, request->requestor, destination, incremental, 32,
                      PropModeReplace, (unsigned char *)&size, 1);
    }
    reply.xselection.property = destination;
  }
  XSendEvent(display, request->requestor, False, 0, &reply);
  XFlush(display);
}

static int receive(ClipboardRead *read, Window requestor, Atom from) {
  Atom type;
  int format;
  unsigned long length, remaining;
  unsigned char *data = NULL;
  if (XGetWindowProperty(display, requestor, from, 0, 16 * 1024 * 1024, True,
                         AnyPropertyType, &type, &format, &length, &remaining,
                         &data) != Success) {
    fail();
  }
  if (remaining) {
    fail();
  }
  if (type == incremental) {
    read->incremental = 1;
    if (data) {
      XFree(data);
    }
    return 0;
  }
  if (type != utf8 || format != 8) {
    if (data) {
      XFree(data);
    }
    read->incremental = 0;
    return -1;
  }
  if (length > SIZE_MAX - read->length - 1) {
    fail();
  }
  char *text = realloc(read->text, read->length + length + 1);
  if (!text) {
    fail();
  }
  read->text = text;
  if (length) {
    memcpy(text + read->length, data, length);
  }
  read->length += length;
  text[read->length] = 0;
  XFree(data);
  if (read->incremental && length) {
    return 0;
  }
  read->incremental = 0;
  return 1;
}

static Bool synchronous_event(Display *d, XEvent *event, XPointer context) {
  (void)d;
  (void)context;
  if (event->type == SelectionNotify) {
    const XSelectionEvent *selection = &event->xselection;
    return selection->requestor == sync_window && selection->selection == clipboard &&
           selection->target == utf8 &&
           (selection->property == sync_property || selection->property == None);
  }
  if (event->type == PropertyNotify) {
    const XPropertyEvent *changed = &event->xproperty;
    return changed->window == sync_window && changed->atom == sync_property &&
           changed->state == PropertyNewValue;
  }
  return False;
}

static long long monotonic_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

const char *platform_clipboard_read_sync(void) {
  if (!display) {
    return "";
  }
  Window owner = XGetSelectionOwner(display, clipboard);
  if (owner == window && owned) {
    return owned;
  }
  clear_read(&sync_read);
  if (owner == None) {
    return "";
  }
  XDeleteProperty(display, sync_window, sync_property);
  XConvertSelection(display, clipboard, utf8, sync_property, sync_window, CurrentTime);
  XFlush(display);
  long long deadline = monotonic_ms() + 250;
  bool done = false;
  do {
    XEvent event;
    if (XCheckIfEvent(display, &event, synchronous_event, NULL)) {
      if (event.type == SelectionNotify && event.xselection.property == None) {
        break;
      }
      if (event.type == PropertyNotify && !sync_read.incremental) {
        continue;
      }
      int result = receive(&sync_read, sync_window, sync_property);
      if (result) {
        done = result > 0;
        break;
      }
    } else {
      long long remaining = deadline - monotonic_ms();
      if (remaining <= 0) {
        break;
      }
      struct pollfd fd = {.fd = ConnectionNumber(display), .events = POLLIN};
      if (poll(&fd, 1, (int)remaining) < 0 && errno != EINTR) {
        break;
      }
    }
  } while (monotonic_ms() < deadline);
  if (!done) {
    clear_read(&sync_read);
    XDeleteProperty(display, sync_window, sync_property);
    XFlush(display);
  }
  return sync_read.text ? sync_read.text : "";
}

int x11_clipboard_event(const XEvent *event) {
  if (event->type == SelectionRequest &&
      event->xselectionrequest.selection == clipboard) {
    request(&event->xselectionrequest);
  } else if (event->type == SelectionClear &&
             event->xselectionclear.selection == clipboard) {
    if (XGetSelectionOwner(display, clipboard) != window) {
      free(owned);
      owned = NULL;
    }
  } else if (event->type == SelectionNotify &&
             event->xselection.selection == clipboard) {
    if (event->xselection.requestor == window &&
        event->xselection.property == property) {
      return receive(&async_read, window, property) > 0 ? PlatformPaste : 0;
    }
  } else if (event->type == PropertyNotify) {
    const XPropertyEvent *changed = &event->xproperty;
    if (async_read.incremental && changed->window == window &&
        changed->atom == property && changed->state == PropertyNewValue) {
      return receive(&async_read, window, property) > 0 ? PlatformPaste : 0;
    }
    if (changed->state == PropertyDelete) {
      for (Transfer **at = &transfers; *at; at = &(*at)->next) {
        Transfer *transfer = *at;
        if (transfer->window != changed->window ||
            transfer->property != changed->atom) {
          continue;
        }
        size_t length = transfer->length - transfer->offset;
        if (length > 65536) {
          length = 65536;
        }
        XChangeProperty(
            display, transfer->window, transfer->property, utf8, 8, PropModeReplace,
            (unsigned char *)transfer->text + transfer->offset, (int)length);
        transfer->offset += length;
        if (!length) {
          *at = transfer->next;
          free(transfer->text);
          free(transfer);
        }
        XFlush(display);
        break;
      }
    }
  }
  return 0;
}

void x11_clipboard_close(void) {
  XDestroyWindow(display, sync_window);
  free(owned);
  owned = NULL;
  clear_read(&async_read);
  clear_read(&sync_read);
  while (transfers) {
    Transfer *transfer = transfers;
    transfers = transfer->next;
    free(transfer->text);
    free(transfer);
  }
  display = NULL;
  window = 0;
}
