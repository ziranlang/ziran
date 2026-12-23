#ifndef ZIRAN_X11_SCALE_H
#define ZIRAN_X11_SCALE_H
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <glib.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The scale of the display, from the settings that GTK reads: the environment, the
 * XSETTINGS of the desktop and the X resources. */
typedef struct {
  const char *gdk_scale, *gdk_dpi_scale; /* the environment, or NULL */
  int window;                            /* Gdk/WindowScalingFactor, or 0 */
  double unscaled;                       /* Gdk/UnscaledDPI, or 0 */
  double dpi;                            /* Xft/DPI or the resource Xft.dpi, or 0 */
} X11Scale;

enum { SCALE_LIMIT = 5, SCALE_BYTES = 1 << 20 };

static inline double scale_number(const char *text) {
  char *end = NULL;
  double value = text ? g_ascii_strtod(text, &end) : 0;
  return text && end != text && !*end && isfinite(value) && value > 0 ? value : 0;
}

/* Desktops describe one scale in several places, and not alike: Xfce's Xft/DPI leaves
 * the window's scale out, GNOME's includes it. A DPI that already covers the window's
 * scale therefore isn't multiplied by it once more. Whoever sets GDK_DPI_SCALE has
 * chosen the product. Values that can't be meant count as not set. */
static inline unsigned scale_dpi(const X11Scale *s) {
  double fixed = scale_number(s->gdk_scale), fonts = scale_number(s->gdk_dpi_scale);
  int own = fixed >= 1 && fixed <= SCALE_LIMIT && fixed == floor(fixed);
  double window = own                                          ? fixed
                  : s->window >= 1 && s->window <= SCALE_LIMIT ? s->window
                                                               : 1;
  double dpi = !own && s->unscaled > 0 ? s->unscaled : s->dpi;
  int whole = own || !(s->unscaled > 0);
  double text = dpi >= 96 && dpi <= 96 * SCALE_LIMIT ? dpi / 96 : 1;
  double scale = whole && !fonts && text >= window ? text : window * text;
  if (fonts) {
    scale *= fonts;
  }
  if (scale > SCALE_LIMIT) {
    scale = SCALE_LIMIT;
  }
  /* Desktops without a setting publish a DPI computed from the display's size, such as
   * 95 or 98. Nobody chose that, and it would only blur. */
  return scale < 1.06 ? 96 : (unsigned)lround(scale * 96);
}

static struct {
  Window owner; /* publishes the XSETTINGS */
  Atom selection, settings, manager;
} scale_x;

static inline uint32_t scale_word(const unsigned char *at, int bytes, int big) {
  uint32_t value = 0;
  for (int i = 0; i < bytes; i++) {
    value |= (uint32_t)at[i] << 8 * (big ? bytes - 1 - i : i);
  }
  return value;
}

/* Another program wrote these bytes, so every length is checked. */
static inline void scale_settings(X11Scale *s, const unsigned char *data, size_t size) {
  if (size < 12 || data[0] > 1) {
    return;
  }
  int big = data[0] == 1;
  size_t at = 12;
  for (uint32_t left = scale_word(data + 8, 4, big); left && size - at >= 4; left--) {
    int kind = data[at];
    size_t length = scale_word(data + at + 2, 2, big);
    const char *name = (const char *)data + at + 4;
    size_t body = 4 + ((length + 3) & ~(size_t)3) + 4;
    if (size - at < body + 4) {
      return;
    }
    at += body;
    size_t value = 4;
    if (kind == 0) {
      int number = (int)scale_word(data + at, 4, big);
      if (length == 7 && !memcmp(name, "Xft/DPI", 7)) {
        s->dpi = number / 1024.;
      } else if (length == 15 && !memcmp(name, "Gdk/UnscaledDPI", 15)) {
        s->unscaled = number / 1024.;
      } else if (length == 23 && !memcmp(name, "Gdk/WindowScalingFactor", 23)) {
        s->window = number;
      }
    } else if (kind == 1) {
      value = 4 + (((size_t)scale_word(data + at, 4, big) + 3) & ~(size_t)3);
    } else if (kind == 2) {
      value = 8;
    } else {
      return;
    }
    if (size - at < value) {
      return;
    }
    at += value;
  }
}

static inline double scale_resource(const char *text) {
  double dpi = 0;
  while (text && *text) {
    size_t line = strcspn(text, "\n");
    if (line > 8 && line < 64 && !strncmp(text, "Xft.dpi:", 8)) {
      char value[64];
      memcpy(value, text + 8, line - 8);
      value[line - 8] = 0;
      dpi = scale_number(g_strstrip(value));
    }
    text += line + (text[line] == '\n');
  }
  return dpi;
}

/* The caller frees the bytes, which end with a zero. */
static inline unsigned char *scale_property(Display *d, Window window, Atom name,
                                            Atom type, size_t *size) {
  Atom actual;
  int format;
  unsigned long count = 0, left = 0;
  unsigned char *data = NULL;
  *size = 0;
  if (XGetWindowProperty(d, window, name, 0, SCALE_BYTES / 4, False, type, &actual,
                         &format, &count, &left, &data) != Success) {
    return NULL;
  }
  if (actual != type || format != 8) {
    XFree(data);
    return NULL;
  }
  *size = count;
  return data;
}

/* The desktop's program may end between two requests, so the server waits. */
static inline void scale_find_owner(Display *d, int follow) {
  XGrabServer(d);
  scale_x.owner = XGetSelectionOwner(d, scale_x.selection);
  if (scale_x.owner && follow) {
    XSelectInput(d, scale_x.owner, PropertyChangeMask | StructureNotifyMask);
  }
}

static inline unsigned scale_read(Display *d, int follow) {
  /* Asked for each connection: a server without clients resets and forgets names. */
  char name[32];
  snprintf(name, sizeof name, "_XSETTINGS_S%d", DefaultScreen(d));
  char *names[] = {name, "_XSETTINGS_SETTINGS", "MANAGER"};
  Atom atoms[3];
  XInternAtoms(d, names, 3, False, atoms);
  scale_x.selection = atoms[0];
  scale_x.settings = atoms[1];
  scale_x.manager = atoms[2];
  X11Scale s = {.gdk_scale = getenv("GDK_SCALE"),
                .gdk_dpi_scale = getenv("GDK_DPI_SCALE")};
  size_t size;
  unsigned char *data =
      scale_property(d, DefaultRootWindow(d), XA_RESOURCE_MANAGER, XA_STRING, &size);
  s.dpi = scale_resource((const char *)data);
  XFree(data);
  scale_find_owner(d, follow);
  data = scale_x.owner ? scale_property(d, scale_x.owner, scale_x.settings,
                                        scale_x.settings, &size)
                       : NULL;
  XUngrabServer(d);
  if (data) {
    scale_settings(&s, data, size);
    XFree(data);
  }
  return scale_dpi(&s);
}

/* The scale now, and events of every change from now on. */
static inline unsigned scale_follow(Display *d) {
  XSelectInput(d, DefaultRootWindow(d), PropertyChangeMask | StructureNotifyMask);
  return scale_read(d, 1);
}

/* Whether the settings may say something new. A desktop that ends keeps its scale
 * until another one publishes its own. */
static inline int scale_event(const XEvent *e) {
  if (e->type == PropertyNotify) {
    return (scale_x.owner && e->xproperty.window == scale_x.owner &&
            e->xproperty.atom == scale_x.settings) ||
           (e->xproperty.window == DefaultRootWindow(e->xproperty.display) &&
            e->xproperty.atom == XA_RESOURCE_MANAGER);
  }
  return e->type == ClientMessage && e->xclient.message_type == scale_x.manager &&
         (Atom)e->xclient.data.l[1] == scale_x.selection;
}
#endif
