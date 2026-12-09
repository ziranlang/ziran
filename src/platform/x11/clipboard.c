#include "clipboard.h"
#include "../../platform.h"
#include <X11/Xatom.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Transfer {
  Window window;
  Atom property;
  char *text;
  size_t offset, length;
  struct Transfer *next;
} Transfer;

static Display *display;
static Window window;
static Atom clipboard, utf8, targets, property, incremental;
static char *owned, *received;
static unsigned long clipboard_revision;
static size_t received_length;
static int receiving;
static Transfer *transfers;

static void fail(void) {
  fputs("x11: clipboard transfer failed\n", stderr);
  exit(1);
}

void x11_clipboard_open(Display *d, Window w) {
  display = d;
  window = w;
  clipboard = XInternAtom(d, "CLIPBOARD", False);
  utf8 = XInternAtom(d, "UTF8_STRING", False);
  targets = XInternAtom(d, "TARGETS", False);
  property = XInternAtom(d, "ZIRAN_CLIPBOARD", False);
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

void platform_clipboard_read(void) {
  free(received);
  received = NULL;
  received_length = 0;
  receiving = 0;
  XConvertSelection(display, clipboard, utf8, property, window, CurrentTime);
  XFlush(display);
}

const char *platform_clipboard_text(void) {
  return received ? received : "";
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
      XSelectInput(display, request->requestor, PropertyChangeMask);
      XChangeProperty(display, request->requestor, destination, incremental, 32,
                      PropModeReplace, (unsigned char *)&size, 1);
    }
    reply.xselection.property = destination;
  }
  XSendEvent(display, request->requestor, False, 0, &reply);
  XFlush(display);
}

static int receive(void) {
  Atom type;
  int format;
  unsigned long length, remaining;
  unsigned char *data = NULL;
  if (XGetWindowProperty(display, window, property, 0, 16 * 1024 * 1024, True,
                         AnyPropertyType, &type, &format, &length, &remaining,
                         &data) != Success) {
    fail();
  }
  if (remaining) {
    fail();
  }
  if (type == incremental) {
    receiving = 1;
    if (data) {
      XFree(data);
    }
    return 0;
  }
  if (type != utf8 || format != 8) {
    if (data) {
      XFree(data);
    }
    receiving = 0;
    return 0;
  }
  if (length > SIZE_MAX - received_length - 1) {
    fail();
  }
  char *text = realloc(received, received_length + length + 1);
  if (!text) {
    fail();
  }
  received = text;
  if (length) {
    memcpy(text + received_length, data, length);
  }
  received_length += length;
  received[received_length] = 0;
  XFree(data);
  if (receiving && length) {
    return 0;
  }
  receiving = 0;
  return PlatformPaste;
}

int x11_clipboard_event(const XEvent *event) {
  if (event->type == SelectionRequest &&
      event->xselectionrequest.selection == clipboard) {
    request(&event->xselectionrequest);
  } else if (event->type == SelectionClear &&
             event->xselectionclear.selection == clipboard) {
    free(owned);
    owned = NULL;
  } else if (event->type == SelectionNotify &&
             event->xselection.selection == clipboard) {
    if (event->xselection.property == property) {
      return receive();
    }
  } else if (event->type == PropertyNotify) {
    const XPropertyEvent *changed = &event->xproperty;
    if (receiving && changed->window == window && changed->atom == property &&
        changed->state == PropertyNewValue) {
      return receive();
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
  free(owned);
  owned = NULL;
  free(received);
  received = NULL;
  while (transfers) {
    Transfer *transfer = transfers;
    transfers = transfer->next;
    free(transfer->text);
    free(transfer);
  }
  receiving = 0;
  received_length = 0;
  display = NULL;
  window = 0;
}
