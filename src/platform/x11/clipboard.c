#include "clipboard.h"
#include "gpu_view.h"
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
  Atom property, target;
  char *text;
  size_t offset, length;
  struct Transfer *next;
} Transfer;

static Display *display;
static Window window, sync_window;

typedef struct {
  char *text;
  size_t length, capacity;
  int incremental;
} ClipboardRead;

static Atom clipboard, utf8, targets, property, sync_property, incremental;
static Atom html_type, plain_utf8, plain;
static Atom uri_list, copied_files, kde_cut, drag_selection, png;
static char *owned_primary, *owned_html;
static char *owned, *file_uris, *file_action, *drag_uris;
static int file_cut;

enum {
  FILE_BYTES = 1024 * 1024,
  PNG_BYTES = 64 * 1024 * 1024,
  GNOME = 1,
  KDE = 2,
  URI_LIST = 4,
  PNG = 8,
  TEXT = 16
};

static unsigned long clipboard_revision;
static ClipboardRead async_read, sync_read;
static Transfer *transfers;

static void fail(void) {
  fputs("x11: clipboard transfer failed\n", stderr);
  x11_gpu_exit();
}

void x11_clipboard_open(Display *d, Window w) {
  display = d;
  window = w;
  XSetWindowAttributes attributes = {.event_mask = PropertyChangeMask};
  sync_window = XCreateWindow(d, w, 0, 0, 1, 1, 0, 0, InputOnly, CopyFromParent,
                              CWEventMask, &attributes);
  html_type = XInternAtom(d, "text/html", False);
  plain_utf8 = XInternAtom(d, "text/plain;charset=utf-8", False);
  plain = XInternAtom(d, "text/plain", False);
  png = XInternAtom(d, "image/png", False);
  uri_list = XInternAtom(d, "text/uri-list", False);
  copied_files = XInternAtom(d, "x-special/gnome-copied-files", False);
  kde_cut = XInternAtom(d, "application/x-kde-cutselection", False);
  drag_selection = XInternAtom(d, "XdndSelection", False);
  clipboard = XInternAtom(d, "CLIPBOARD", False);
  utf8 = XInternAtom(d, "UTF8_STRING", False);
  targets = XInternAtom(d, "TARGETS", False);
  property = XInternAtom(d, "ZIRAN_CLIPBOARD", False);
  sync_property = XInternAtom(d, "ZIRAN_CLIPBOARD_SYNC", False);
  incremental = XInternAtom(d, "INCR", False);
}

static void clear_owned(void) {
  free(owned);
  free(owned_html);
  owned_html = NULL;
  free(file_uris);
  free(file_action);
  owned = file_uris = file_action = NULL;
}

static void claim(void) {
  XSetSelectionOwner(display, clipboard, window, CurrentTime);
  if (++clipboard_revision == 0) {
    ++clipboard_revision;
  }
  XFlush(display);
}

static void write_text(void *payload) {
  clear_owned();
  owned = strdup(payload);
  if (!owned) {
    fail();
  }
  claim();
}

void platform_clipboard_write(const char *text) {
  x11_call(write_text, (void *)text);
}

// A single CLIPBOARD owner advertises both representations. PRIMARY has
// its own lifetime, independent of an explicit copy or file transfer.
typedef struct {
  const char *text, *html;
  int result;
} TextOffer;

static void offer_text(void *payload) {
  TextOffer *offer = payload;
  if (!display) {
    return;
  }
  char *text = strdup(offer->text);
  if (!text) {
    fail();
  }
  if (offer->html) {
    clear_owned();
    owned = text;
    owned_html = strdup(offer->html);
    if (!owned_html) {
      fail();
    }
    claim();
    offer->result = XGetSelectionOwner(display, clipboard) == window;
  } else {
    free(owned_primary);
    owned_primary = text;
    XSetSelectionOwner(display, XA_PRIMARY, window, CurrentTime);
    offer->result = XGetSelectionOwner(display, XA_PRIMARY) == window;
  }
}

int platform_clipboard_write_html(const char *text, const char *html) {
  TextOffer offer = {text, html, 0};
  x11_call(offer_text, &offer);
  return offer.result;
}

int platform_primary_write(const char *text) {
  TextOffer offer = {text, NULL, 0};
  x11_call(offer_text, &offer);
  return offer.result;
}

typedef struct {
  const char *uris, *copied;
  int cut, result;
} Offer;

static void offer_files(void *payload) {
  Offer *offer = payload;
  if (!display) {
    return;
  }
  clear_owned();
  file_uris = strdup(offer->uris);
  file_action = strdup(offer->copied);
  file_cut = offer->cut;
  if (!file_uris || !file_action) {
    fail();
  }
  claim();
  offer->result = XGetSelectionOwner(display, clipboard) == window;
}

int platform_file_offer(const char *uris, const char *copied, int cut) {
  Offer offer = {uris, copied, cut, 0};
  x11_call(offer_files, &offer);
  return offer.result;
}

void x11_drag_clear(void) {
  if (drag_uris && XGetSelectionOwner(display, drag_selection) == window) {
    XSetSelectionOwner(display, drag_selection, None, CurrentTime);
  }
  free(drag_uris);
  drag_uris = NULL;
}

int x11_drag_own(const char *uris) {
  x11_drag_clear();
  drag_uris = strdup(uris);
  if (!drag_uris) {
    fail();
  }
  XSetSelectionOwner(display, drag_selection, window, CurrentTime);
  return XGetSelectionOwner(display, drag_selection) == window;
}

static void read_revision(void *payload) {
  *(unsigned long *)payload = clipboard_revision;
}

unsigned long platform_clipboard_revision(void) {
  unsigned long revision = 0;
  x11_call(read_revision, &revision);
  return revision;
}

static int clear_revision(unsigned long revision) {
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
    clear_owned();
  }
  XUngrabServer(display);
  XFlush(display);
  return current;
}

typedef struct {
  unsigned long revision;
  int result;
} Revision;

static void release_revision(void *payload) {
  Revision *request = payload;
  request->result = clear_revision(request->revision);
}

int platform_clipboard_clear_revision(unsigned long revision) {
  Revision request = {revision, 0};
  x11_call(release_revision, &request);
  return request.result;
}

static void clear_read(ClipboardRead *read) {
  free(read->text);
  *read = (ClipboardRead){0};
}

static void request_text(void *unused) {
  (void)unused;
  clear_read(&async_read);
  XConvertSelection(display, clipboard, utf8, property, window, CurrentTime);
  XFlush(display);
}

void platform_clipboard_read(void) {
  x11_clipboard_requested();
  x11_call(request_text, NULL);
}

const char *x11_clipboard_pasted(void) {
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
  int drag = request->selection == drag_selection;
  int primary = request->selection == XA_PRIMARY;
  int text = request->target == utf8 || request->target == plain_utf8 ||
             request->target == plain;
  const char *payload = NULL;
  if (drag) {
    if (request->target == uri_list) {
      payload = drag_uris;
    }
  } else if (primary) {
    if (text) {
      payload = owned_primary;
    }
  } else if (text) {
    payload = owned;
  } else if (request->target == html_type) {
    payload = owned_html;
  } else if (request->target == uri_list) {
    payload = file_uris;
  } else if (request->target == copied_files) {
    payload = file_action;
  } else if (request->target == kde_cut && file_uris) {
    payload = file_cut ? "1" : "0";
  }
  if (request->target == targets) {
    Atom supported[5] = {targets};
    int count = 1;
    if (drag || (!primary && file_uris)) {
      supported[count++] = uri_list;
      if (!drag) {
        supported[count++] = copied_files;
        supported[count++] = kde_cut;
      }
    } else {
      supported[count++] = utf8;
      supported[count++] = plain_utf8;
      supported[count++] = plain;
      if (!primary && owned_html) {
        supported[count++] = html_type;
      }
    }
    XChangeProperty(display, request->requestor, destination, XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)supported, count);
    reply.xselection.property = destination;
  } else if (payload) {
    size_t length = strlen(payload);
    if (length <= 65536) {
      XChangeProperty(display, request->requestor, destination, request->target, 8,
                      PropModeReplace, (unsigned char *)payload, (int)length);
    } else {
      Transfer *transfer = malloc(sizeof *transfer);
      if (!transfer) {
        fail();
      }
      *transfer = (Transfer){request->requestor, destination, request->target,
                             strdup(payload),    0,           length,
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

static int receive(ClipboardRead *read, Window requestor, Atom from, Atom target) {
  Atom type;
  int format;
  unsigned long length, remaining;
  unsigned char *data = NULL;
  if (XGetWindowProperty(
          display, requestor, from, 0,
          target == utf8 || target == png ? 16 * 1024 * 1024 : FILE_BYTES / 4 + 2, True,
          AnyPropertyType, &type, &format, &length, &remaining, &data) != Success) {
    return -1;
  }
  if (remaining) {
    XFree(data);
    XDeleteProperty(display, requestor, from);
    return -1;
  }
  if (type == incremental) {
    read->incremental = 1;
    if (data) {
      XFree(data);
    }
    return 0;
  }
  if (target == targets && type == XA_ATOM && format == 32) {
    int mask = 0;
    for (unsigned long i = 0; i < length; i++) {
      Atom atom = ((Atom *)data)[i];
      if (atom == png) {
        mask |= PNG;
      }
      if (atom == utf8) {
        mask |= TEXT;
      }
      if (atom == copied_files) {
        mask |= GNOME;
      }
      if (atom == kde_cut) {
        mask |= KDE;
      }
      if (atom == uri_list) {
        mask |= URI_LIST;
      }
    }
    XFree(data);
    read->length = mask;
    return 1;
  }
  if (type != target || format != 8 ||
      (target == png && length > PNG_BYTES - read->length) ||
      (target != utf8 && target != png &&
       (read->length + length > FILE_BYTES + 5 ||
        (length && memchr(data, 0, length))))) {
    if (data) {
      XFree(data);
    }
    read->incremental = 0;
    return -1;
  }
  if (length > SIZE_MAX - read->length - 1) {
    fail();
  }
  size_t required = read->length + length + 1;
  if (required > read->capacity) {
    size_t capacity = required;
    if (target == png && read->incremental && required < PNG_BYTES / 2) {
      capacity *= 2;
    }
    char *buffer = realloc(read->text, capacity);
    if (!buffer) {
      XFree(data);
      return -1;
    }
    read->text = buffer;
    read->capacity = capacity;
  }
  char *text = read->text;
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
  const Atom *match = (const Atom *)context;
  if (event->type == SelectionNotify) {
    const XSelectionEvent *selection = &event->xselection;
    return selection->requestor == sync_window && selection->selection == match[0] &&
           selection->target == match[1] &&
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

static int read_selection(Atom selection, Atom target, Time time) {
  Atom match[] = {selection, target};
  clear_read(&sync_read);
  XDeleteProperty(display, sync_window, sync_property);
  XConvertSelection(display, selection, target, sync_property, sync_window, time);
  XFlush(display);
  long long deadline = monotonic_ms() + (target == png ? 2000 : 250);
  bool done = false;
  do {
    XEvent event;
    if (XCheckIfEvent(display, &event, synchronous_event, (XPointer)match)) {
      if (event.type == SelectionNotify && event.xselection.property == None) {
        break;
      }
      if (event.type == PropertyNotify && !sync_read.incremental) {
        continue;
      }
      int result = receive(&sync_read, sync_window, sync_property, target);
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
  return done;
}

static const char *read_text(int primary) {
  if (!display) {
    return "";
  }
  Atom selection = primary ? XA_PRIMARY : clipboard;
  Window owner = XGetSelectionOwner(display, selection);
  if (owner == window) {
    const char *text = primary ? owned_primary : owned;
    return text ? text : "";
  }
  return owner != None && read_selection(selection, utf8, CurrentTime) && sync_read.text
             ? sync_read.text
             : "";
}

typedef struct {
  const char *status;
  char *data;
  size_t length;
  int format, measured, primary;
} Copy;

static char *copy_bytes(const char *data, size_t length) {
  char *copy = malloc(length + 1);
  if (!copy) {
    fail();
  }
  memcpy(copy, data, length);
  copy[length] = 0;
  return copy;
}

static void copy_text(void *payload) {
  Copy *copy = payload;
  const char *text = read_text(copy->primary);
  copy->data = copy_bytes(text, strlen(text));
}

const char *platform_primary_read_sync(void) {
  static char *text;
  Copy copy = {.primary = 1};
  x11_call(copy_text, &copy);
  free(text);
  text = copy.data;
  return text;
}

const char *platform_clipboard_read_sync(void) {
  static char *text;
  Copy copy = {0};
  x11_call(copy_text, &copy);
  free(text);
  text = copy.data;
  return text;
}

static const char *read_files(Window owner, int offered, int *format) {
  if (!(offered & (GNOME | URI_LIST))) {
    return NULL;
  }
  *format = -1;
  int kind = 0;
  if (offered & GNOME) {
    kind = 1;
  } else if (offered & KDE) {
    if (!read_selection(clipboard, kde_cut, CurrentTime) || !sync_read.text ||
        (strcmp(sync_read.text, "0") && strcmp(sync_read.text, "1"))) {
      return NULL;
    }
    if (sync_read.text[0] == '1') {
      kind = 2;
    }
  }
  if (!read_selection(clipboard, kind == 1 ? copied_files : uri_list, CurrentTime) ||
      XGetSelectionOwner(display, clipboard) != owner) {
    return NULL;
  }
  *format = kind;
  return sync_read.text;
}

static const char *read_offered_files(int *format) {
  *format = 0;
  if (!display) {
    *format = -1;
    return NULL;
  }
  Window owner = XGetSelectionOwner(display, clipboard);
  if (owner == None) {
    return NULL;
  }
  if (owner == window) {
    *format = 1;
    return file_action;
  }
  if (!read_selection(clipboard, targets, CurrentTime)) {
    *format = -1;
    return NULL;
  }
  int offered = (int)sync_read.length;
  return read_files(owner, offered, format);
}

static void copy_files(void *payload) {
  Copy *copy = payload;
  const char *files = read_offered_files(&copy->format);
  copy->data = files ? copy_bytes(files, strlen(files)) : NULL;
}

const char *platform_file_read(int *format) {
  static char *files;
  Copy copy = {0};
  x11_call(copy_files, &copy);
  free(files);
  files = copy.data;
  *format = copy.format;
  return files;
}

/* The returned bytes belong to the selection reader until the next read.
 * Unlike text and URI lists, PNG data may contain embedded zeroes. */
static const char *paste_selection(const char **data, size_t *length, int *format) {
  if (!display) {
    return "unavailable";
  }
  Window owner = XGetSelectionOwner(display, clipboard);
  if (owner == None) {
    return "empty";
  }
  if (owner == window) {
    *format = 1;
    *data = file_action ? file_action : owned;
    return file_action ? "files" : "text";
  }
  if (!read_selection(clipboard, targets, CurrentTime) ||
      XGetSelectionOwner(display, clipboard) != owner) {
    return "unavailable";
  }
  int offered = (int)sync_read.length;
  if (!(offered & PNG) && (offered & (GNOME | URI_LIST))) {
    *data = read_files(owner, offered, format);
    return *data ? "files" : "unavailable";
  }
  if (!(offered & (PNG | TEXT))) {
    return "unsupported";
  }
  Atom target = offered & PNG ? png : utf8;
  if (!read_selection(clipboard, target, CurrentTime) ||
      XGetSelectionOwner(display, clipboard) != owner) {
    return "unavailable";
  }
  *data = sync_read.text;
  *length = sync_read.length;
  return target == png ? "image" : "text";
}

static void copy_paste(void *payload) {
  Copy *copy = payload;
  const char *data = NULL;
  size_t length = SIZE_MAX;
  copy->status = paste_selection(&data, &length, &copy->format);
  if (data) {
    copy->measured = length != SIZE_MAX;
    copy->length = copy->measured ? length : strlen(data);
    copy->data = copy_bytes(data, copy->length);
  }
}

const char *platform_clipboard_paste(const char **data, size_t *length, int *format) {
  static char *bytes;
  Copy copy = {.format = *format};
  x11_call(copy_paste, &copy);
  free(bytes);
  bytes = copy.data;
  *format = copy.format;
  if (bytes) {
    *data = bytes;
    if (copy.measured) {
      *length = copy.length;
    }
  }
  return copy.status;
}

const char *x11_drag_read(Time time) {
  if (XGetSelectionOwner(display, drag_selection) == window) {
    return drag_uris;
  }
  return read_selection(drag_selection, uri_list, time) ? sync_read.text : NULL;
}

int x11_clipboard_event(const XEvent *event) {
  if (event->type == SelectionRequest &&
      (event->xselectionrequest.selection == XA_PRIMARY ||
       event->xselectionrequest.selection == clipboard ||
       event->xselectionrequest.selection == drag_selection)) {
    request(&event->xselectionrequest);
  } else if (event->type == SelectionClear &&
             event->xselectionclear.selection == XA_PRIMARY) {
    if (XGetSelectionOwner(display, XA_PRIMARY) != window) {
      free(owned_primary);
      owned_primary = NULL;
    }
  } else if (event->type == SelectionClear &&
             event->xselectionclear.selection == clipboard) {
    if (XGetSelectionOwner(display, clipboard) != window) {
      clear_owned();
    }
  } else if (event->type == SelectionNotify &&
             event->xselection.selection == clipboard) {
    if (event->xselection.requestor == window &&
        event->xselection.property == property) {
      return receive(&async_read, window, property, utf8) > 0 ? PlatformPaste : 0;
    }
  } else if (event->type == PropertyNotify) {
    const XPropertyEvent *changed = &event->xproperty;
    if (async_read.incremental && changed->window == window &&
        changed->atom == property && changed->state == PropertyNewValue) {
      return receive(&async_read, window, property, utf8) > 0 ? PlatformPaste : 0;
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
        XChangeProperty(display, transfer->window, transfer->property, transfer->target,
                        8, PropModeReplace,
                        (unsigned char *)transfer->text + transfer->offset,
                        (int)length);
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
  free(owned_primary);
  owned_primary = NULL;
  clear_owned();
  x11_drag_clear();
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
