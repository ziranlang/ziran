#ifndef ZIRAN_X11_PRESENT_H
#define ZIRAN_X11_PRESENT_H

/* The MIT-SHM and Present requests for pictures that a GPU drew without the X
 * server. Xlib itself has neither. libXext and libXpresent would join the linked
 * packages of every program with a window. */
#include <X11/Xlibint.h>
#include <X11/extensions/presentproto.h>
#include <X11/extensions/shmproto.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#undef min
#undef max

typedef struct {
  Display *display;
  int shm, present; /* major opcodes */
  Window window;
  GC gc;
  int depth;
  XID segment;
  uint32_t asked, shown; /* serials of the refresh that the server reports */
  uint64_t refresh;      /* the last one, as the server counts them */
} X11Present;

typedef struct {
  uint32_t serial;
  uint64_t refresh;
} X11Refresh;

/* Decode here, so that every queued event has its data. */
static Bool x11_present_cookie(Display *display, XGenericEventCookie *cookie,
                               xEvent *wire) {
  xPresentCompleteNotify *event = (xPresentCompleteNotify *)wire;
  cookie->serial = _XSetLastRequestRead(display, (xGenericReply *)wire);
  cookie->type = event->type & 0x7f;
  cookie->send_event = (event->type & 0x80) != 0;
  cookie->display = display;
  cookie->extension = event->extension;
  cookie->evtype = event->evtype;
  X11Refresh *refresh = calloc(1, sizeof *refresh);
  cookie->data = refresh;
  if (!refresh) {
    return False;
  }
  if (event->evtype == PresentCompleteNotify) {
    refresh->serial = event->serial;
    refresh->refresh = event->msc;
  }
  return True;
}

static int x11_present_open(X11Present *present, Display *dpy, Window window,
                            int depth) {
  XExtCodes *shm = XInitExtension(dpy, "MIT-SHM");
  XExtCodes *codes = XInitExtension(dpy, PRESENT_NAME);
  if (!shm || !codes) {
    return 0;
  }
  present->display = dpy;
  present->window = window;
  present->depth = depth;
  present->shm = shm->major_opcode;
  present->present = codes->major_opcode;
  XESetWireToEventCookie(dpy, present->present, x11_present_cookie);
  xPresentQueryVersionReq *version;
  xPresentQueryVersionReply reply;
  LockDisplay(dpy);
  GetReq(PresentQueryVersion, version);
  version->reqType = present->present;
  version->presentReqType = X_PresentQueryVersion;
  version->majorVersion = 1;
  version->minorVersion = 0;
  int known = _XReply(dpy, (xReply *)&reply, 0, xTrue);
  if (known) {
    xPresentSelectInputReq *select;
    GetReq(PresentSelectInput, select);
    select->reqType = present->present;
    select->presentReqType = X_PresentSelectInput;
    select->eid = XAllocID(dpy);
    select->window = window;
    select->eventMask = PresentCompleteNotifyMask;
  }
  UnlockDisplay(dpy);
  SyncHandle();
  if (known) {
    present->gc = XCreateGC(dpy, window, 0, NULL);
  }
  return known && present->gc;
}

/* Returns whether the server could map the segment. It can't on another computer. */
static int x11_present_attach(X11Present *present, int id) {
  Display *dpy = present->display;
  _XAsyncErrorState state = {0};
  _XAsyncHandler handler;
  xShmAttachReq *attach;
  xReq *ask;
  xGetInputFocusReply reply;
  LockDisplay(dpy);
  GetReq(ShmAttach, attach);
  attach->reqType = present->shm;
  attach->shmReqType = X_ShmAttach;
  attach->shmseg = present->segment = XAllocID(dpy);
  attach->shmid = id;
  attach->readOnly = xTrue;
  state.min_sequence_number = state.max_sequence_number = dpy->request;
  state.major_opcode = present->shm;
  state.minor_opcode = X_ShmAttach;
  handler.next = dpy->async_handlers;
  handler.handler = _XAsyncErrorHandler;
  handler.data = (XPointer)&state;
  dpy->async_handlers = &handler;
  GetEmptyReq(GetInputFocus, ask);
  (void)ask;
  int answered = _XReply(dpy, (xReply *)&reply, 0, xTrue);
  DeqAsyncHandler(dpy, &handler);
  UnlockDisplay(dpy);
  SyncHandle();
  if (!answered || state.error_count) {
    present->segment = 0;
    return 0;
  }
  return 1;
}

static void x11_present_detach(X11Present *present) {
  if (!present->segment) {
    return;
  }
  Display *dpy = present->display;
  xShmDetachReq *detach;
  LockDisplay(dpy);
  GetReq(ShmDetach, detach);
  detach->reqType = present->shm;
  detach->shmReqType = X_ShmDetach;
  detach->shmseg = present->segment;
  UnlockDisplay(dpy);
  SyncHandle();
  present->segment = 0;
}

/* Show a box of the segment's WIDTH x HEIGHT picture in the window and ask for the
 * display refresh after the last one. The server copies the box before it reports the
 * refresh. It reports at once if that refresh is over, so a late picture doesn't cost
 * the next one its turn. A server without a screen rounds its count, and "the next
 * refresh" could be one and a half away. */
static void x11_present_box(X11Present *present, int width, int height, int x, int y,
                            int box_width, int box_height) {
  Display *dpy = present->display;
  xShmPutImageReq *put;
  xPresentNotifyMSCReq *next;
  LockDisplay(dpy);
  FlushGC(dpy, present->gc);
  GetReq(ShmPutImage, put);
  put->reqType = present->shm;
  put->shmReqType = X_ShmPutImage;
  put->drawable = present->window;
  put->gc = present->gc->gid;
  put->totalWidth = width;
  put->totalHeight = height;
  put->srcX = put->dstX = x;
  put->srcY = put->dstY = y;
  put->srcWidth = box_width;
  put->srcHeight = box_height;
  put->depth = present->depth;
  put->format = ZPixmap;
  put->sendEvent = xFalse;
  put->bpad = 0;
  put->shmseg = present->segment;
  put->offset = 0;
  GetReq(PresentNotifyMSC, next);
  next->reqType = present->present;
  next->presentReqType = X_PresentNotifyMSC;
  next->window = present->window;
  next->serial = ++present->asked;
  next->pad0 = 0;
  next->target_msc = present->refresh + 1;
  next->divisor = 0;
  next->remainder = 0;
  UnlockDisplay(dpy);
  SyncHandle();
  XFlush(dpy);
}

/* Wait for the refresh, as a synchronized buffer swap does. Afterwards the segment
 * may change again. A window that is gone reports none. */
static void x11_present_wait(X11Present *present) {
  while (present->shown != present->asked) {
    if (!XEventsQueued(present->display, QueuedAfterFlush)) {
      struct pollfd server = {.fd = ConnectionNumber(present->display),
                              .events = POLLIN};
      if (!poll(&server, 1, 1000)) {
        XSync(present->display, False);
        if (!XEventsQueued(present->display, QueuedAlready)) {
          present->shown = present->asked;
        }
      }
      continue;
    }
    XEvent event;
    XNextEvent(present->display, &event);
    if (event.type == GenericEvent && event.xcookie.extension == present->present &&
        XGetEventData(present->display, &event.xcookie)) {
      X11Refresh refresh = *(X11Refresh *)event.xcookie.data;
      XFreeEventData(present->display, &event.xcookie);
      if (refresh.serial) {
        present->shown = refresh.serial;
        present->refresh = refresh.refresh;
      }
    }
  }
}

#endif
