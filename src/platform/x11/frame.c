#include "frame.h"
#include "../../ui/scroll.h"
#include "../../ui/css/css.h"
#include "../../ui/masks.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void x11_frame_size(X11Frame *frame, Display *display, Window window, int width,
                    int height) {
  if (frame->pixels && frame->width == width && frame->height == height) {
    return;
  }
  int screen = DefaultScreen(display);
  Pixmap next = XCreatePixmap(display, window, (unsigned)width, (unsigned)height,
                              DefaultDepth(display, screen));
  if (!next) {
    fputs("x11: cannot allocate frame buffer\n", stderr);
    exit(1);
  }
  if (frame->draw) {
    XftDrawChange(frame->draw, next);
  } else {
    frame->draw = XftDrawCreate(display, next, DefaultVisual(display, screen),
                                DefaultColormap(display, screen));
  }
  if (frame->pixels) {
    XFreePixmap(display, frame->pixels);
  }
  frame->pixels = next;
  frame->width = width;
  frame->height = height;
  frame->damage.valid = 0;
}

static int can_scroll(const X11Frame *frame, const App *app) {
  int dy = app->scroll_dy;
  if (!dy || dy <= -frame->height || dy >= frame->height || !frame->damage.valid ||
      frame->width != app->w || frame->height != app->h || app->editor.visible ||
      frame->damage.count != app->npaint || frame->damage.background != app->bg) {
    return 0;
  }
  for (int i = 0; i < app->npaint; i++) {
    const AppPaint *command = &app->paint[i];
    if (command->shape_count) {
      return 0;
    }
    if (command->kind == PaintText) {
      continue;
    }
    if (command->kind == PaintRect) {
      const AppRect *rect = &app->rect[command->index];
      if (!rect->radius && !rect->appearance.kind && !rect->shadows.count) {
        continue;
      }
    }
    return 0;
  }
  return 1;
}

static int same_clip(AppClip a, AppClip b) {
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static int scrollable_shape(AppClip overlap, int x, int y, int w, int h, int radius,
                            int border, unsigned long color, int dy) {
  AppClip visible = app_clip_intersect(overlap, (AppClip){x, y, w, h});
  if (visible.w <= 0 || visible.h <= 0 || !radius) {
    return 1;
  }
  int cap = radius > border ? radius : border;
  if (visible.y >= y + cap && visible.y + visible.h <= y + h - cap) {
    return 1;
  }
  return (color == STYLE_TRANSPARENT || x11_round_moves(x, y, w, h, radius, 0, dy)) &&
         (!border || x11_round_moves(x, y, w, h, radius, border, dy));
}

static int scrollable_shadows(const BoxShadows *shadows, int x, int y, int w, int h,
                              int dy) {
  /* The masks and their tile repeats use only local geometry. Confirm both
   * destination origins remain representable in XRender's signed coordinates. */
  for (int i = 0; i < shadows->count; i++) {
    const BoxShadow *shadow = &shadows->layers[i];
    if (!(shadow->color >> 24)) {
      continue;
    }
    int pad = ui_mask_shadow_pad(shadow->blur, shadow->spread);
    long left = (long)x + shadow->x - pad;
    long top = (long)y + shadow->y - pad;
    long right = left + w + 2L * pad;
    long bottom = top + h + 2L * pad;
    if (left < SHRT_MIN || right > SHRT_MAX || top < SHRT_MIN || bottom > SHRT_MAX ||
        top - dy < SHRT_MIN || bottom - dy > SHRT_MAX) {
      return 0;
    }
  }
  return 1;
}

static int scrollable_paint(const App *app, AppPaint p, AppClip overlap, int dy) {
  if (p.shape_count) {
    return 0;
  }
  if (p.kind == PaintText) {
    return 1;
  }
  if (p.kind == PaintRect) {
    const AppRect *r = &app->rect[p.index];
    return !r->appearance.kind &&
           scrollable_shadows(&r->shadows, r->x, r->y, r->w, r->h, dy) &&
           scrollable_shape(overlap, r->x, r->y, r->w, r->h, r->radius, r->border,
                            r->color, dy);
  }
  if (p.kind == PaintButton) {
    const AppButton *b = &app->button[p.index];
    return !b->appearance.kind &&
           scrollable_shadows(&b->shadows, b->x, b->y, b->w, b->h, dy) &&
           scrollable_shape(overlap, b->x, b->y, b->w, b->h, b->radius, b->border,
                            b->color, dy);
  }
  return 0;
}

static int opaque_port_background(const App *app, int at, AppClip port) {
  AppPaint p = app->paint[at];
  if (p.kind != PaintRect) {
    return 0;
  }
  if (p.shape_count) {
    return 0;
  }
  const AppRect *rect = &app->rect[p.index];
  AppClip fill = {rect->x, rect->y, rect->w, rect->h};
  if (p.clipped) {
    fill = app_clip_intersect(fill, p.clip);
  }
  return style_background_alpha(rect->color) == 255 && !rect->radius && !rect->border &&
         !rect->appearance.kind && same_clip(app_clip_intersect(fill, port), port);
}

static int retained_port(const X11Frame *frame, const App *app, AppClip *area) {
  const AppScrollPaint scroll = app->scrollport;
  if (!scroll.dy || !frame->damage.valid || frame->damage.count != app->npaint ||
      frame->damage.background != app->bg || app->editor.visible ||
      frame->damage.editor.w || scroll.first >= scroll.end ||
      scroll.end > app->npaint) {
    return 0;
  }
  AppClip window = {0, 0, frame->width, frame->height};
  const AppPaint first = app->paint[scroll.first];
  AppClip port = app_clip_intersect(first.clip, window);
  if (!first.clipped || port.w <= 0 || port.h <= abs(scroll.dy)) {
    return 0;
  }
  AppClip overlap = port;
  overlap.y += scroll.dy > 0 ? scroll.dy : 0;
  overlap.h -= abs(scroll.dy);
  int background = -1;
  for (int i = 0; i < app->npaint; i++) {
    AppPaint p = app->paint[i];
    if (p.kind >= PaintBackdrop) {
      return 0;
    }
    if (p.shape_count) {
      return 0;
    }
    if (i >= scroll.first && i < scroll.end) {
      if (!p.clipped || !same_clip(app_clip_intersect(p.clip, window), port) ||
          !scrollable_paint(app, p, overlap, scroll.dy)) {
        return 0;
      }
    } else if (ui_paint_intersects(&frame->damage, i, &port)) {
      if (i >= scroll.end) {
        return 0;
      }
      background = i;
    }
  }
  /* Earlier pixels must be uniform throughout the scrollport, and no later
   * stationary command may overlap it. The moved paints share its fixed clip. */
  if (background >= 0 && !opaque_port_background(app, background, port)) {
    return 0;
  }
  *area = port;
  return 1;
}

// A retained page can have many independently clipped image layers. Copy
// their composited pixels together, then paint just the newly exposed edge.
static int page_strip(X11Frame *frame, const App *app) {
  const ScrollBox *pan = app->pan;
  if (!pan) {
    frame->pan_index = 0;
    return 0;
  }
  int dx = (frame->pan_index == pan->index + 1 && frame->pan_y == pan->layout_y)
               ? frame->pan_x - pan->layout_x
               : 0;
  frame->pan_index = pan->index + 1;
  frame->pan_x = pan->layout_x;
  frame->pan_y = pan->layout_y;
  if (!dx || !frame->damage.valid || app->editor.visible ||
      frame->damage.count != app->npaint || frame->damage.background != app->bg) {
    return 0;
  }
  AppClip area =
      app_clip_intersect(pan->viewport, (AppClip){0, 0, frame->width, frame->height});
  if (area.w <= abs(dx) || area.h <= 0) {
    return 0;
  }
  int background = -1;
  for (int i = 0; i < app->npaint; i++) {
    if (i >= pan->content.from.paint && i < pan->content.to.paint) {
      continue;
    }
    if (ui_paint_intersects(&frame->damage, i, &area)) {
      if (i >= pan->content.to.paint) {
        return 0;
      }
      background = i;
    }
  }
  if (background >= 0 && !opaque_port_background(app, background, area)) {
    return 0;
  }
  ui_damage_update(&frame->damage, app, &frame->clip);
  frame->scroll_area = area;
  frame->scroll_dx = dx;
  frame->clip = area;
  frame->clip.w = abs(dx);
  if (dx < 0) {
    frame->clip.x += area.w - frame->clip.w;
  }
  return 1;
}

int x11_frame_begin(X11Frame *frame, const App *app) {
  frame->scroll_dx = frame->scroll_dy = 0;
  frame->scroll_repair = (AppClip){0};
  AppClip strip, repair;
  if (page_strip(frame, app)) {
    return 1;
  }
  if (can_scroll(frame, app)) {
    frame->scroll_dy = app->scroll_dy;
    frame->scroll_area = (AppClip){0, 0, app->w, app->h};
    ui_damage_scroll(&frame->damage, app->scroll_dy);
  } else if (retained_port(frame, app, &frame->scroll_area) &&
             x11_scroll_text_strip(app, frame->scroll_area, app->scrollport.dy, &strip,
                                   &repair)) {
    frame->scroll_dy = app->scrollport.dy;
    ui_damage_update(&frame->damage, app, &frame->clip);
    frame->clip = strip;
    frame->scroll_repair = repair;
    return 1;
  } else {
    return ui_damage_update(&frame->damage, app, &frame->clip);
  }
  int dy = frame->scroll_dy;
  frame->clip = frame->scroll_area;
  if (dy < 0) {
    frame->clip.y += frame->clip.h + dy;
  }
  frame->clip.h = abs(dy);
  return 1;
}

void x11_frame_present(X11Frame *frame, Display *display, Window window, GC gc,
                       int changed) {
  if (!changed && !frame->exposed) {
    return;
  }
  AppClip clip = frame->exposed ? (AppClip){0, 0, frame->width, frame->height}
                 : (frame->scroll_dx || frame->scroll_dy) ? frame->scroll_area
                                                          : frame->clip;
  frame->exposed = 0;
  /* A hidden window may receive a new frame or backing store before remap. */
  if (frame->unmapped) {
    XSetWindowBackgroundPixmap(display, window, frame->pixels);
  }
  XSetClipMask(display, gc, None);
  XCopyArea(display, frame->pixels, window, gc, clip.x, clip.y, (unsigned)clip.w,
            (unsigned)clip.h, clip.x, clip.y);
  XFlush(display);
}

void x11_frame_close(X11Frame *frame, Display *display) {
  if (frame->draw) {
    XftDrawDestroy(frame->draw);
  }
  if (frame->pixels) {
    XFreePixmap(display, frame->pixels);
  }
  ui_damage_dispose(&frame->damage);
  memset(frame, 0, sizeof *frame);
}
