#include "damage.h"
#include "svg.h"
#include "scene3d.h"
#include "text_layout.h"
#include "../platform.h"
#include <string.h>
#include <stdlib.h>

static uint64_t hash(uint64_t h, const void *data, size_t length) {
  const unsigned char *p = data;
  while (length--) {
    h = (h ^ *p++) * UINT64_C(1099511628211);
  }
  return h;
}

static uint64_t text(uint64_t h, const char *s) {
  return hash(h, s ? s : "", s ? strlen(s) : 0);
}

static void shadow_bounds(UiPaintState *state, const BoxShadows *shadows, int x, int y,
                          int w, int h) {
  state->content = hash(state->content, shadows, sizeof *shadows);
  for (int i = 0; i < shadows->count; i++) {
    const BoxShadow *s = &shadows->layers[i];
    int pad = 3 * ((s->blur + 1) / 2) + abs(s->spread) + 2;
    int left = x + s->x - pad, top = y + s->y - pad, right = x + s->x + w + pad,
        bottom = y + s->y + h + pad;
    if (right < state->box.x + state->box.w) {
      right = state->box.x + state->box.w;
    }
    if (bottom < state->box.y + state->box.h) {
      bottom = state->box.y + state->box.h;
    }
    if (left > state->box.x) {
      left = state->box.x;
    }
    if (top > state->box.y) {
      top = state->box.y;
    }
    state->box = (AppClip){left, top, right - left, bottom - top};
    state->edge = 0;
  }
}

static UiPaintState paint(const App *a, AppPaint p) {
  UiPaintState result = {
      .content = UINT64_C(14695981039346656037), .kind = p.kind, .index = p.index};
  if (p.kind == PaintOpacityBegin || p.kind == PaintOpacityEnd) {
    result.content = hash(result.content, &p.index, sizeof p.index);
    return result;
  }
  /* Measurement-only text still has layout bounds, but no pixels to hash,
   * measure again or invalidate. Empty clips cannot contribute damage. */
  if (p.clipped && (p.clip.w <= 0 || p.clip.h <= 0)) {
    return result;
  }
  int values[20] = {0};
  size_t count = 0;
  result.content = hash(result.content, &p.kind, sizeof p.kind);
  if (p.kind == PaintRect) {
    const AppRect *r = &a->rect[p.index];
    int pad = (r->border + 1) / 2;
    result.box = (AppClip){r->x - pad, r->y - pad, r->w + 2 * pad, r->h + 2 * pad};
    values[0] = r->color;
    values[1] = r->border_color;
    values[2] = r->radius;
    values[3] = r->border;
    count = 4;
    result.edge = r->radius + 2 * pad + 1;
    result.content = hash(result.content, &r->appearance, sizeof r->appearance);
    result.content =
        hash(result.content, &r->background_gradient, sizeof r->background_gradient);
    shadow_bounds(&result, &r->shadows, r->x, r->y, r->w, r->h);
  } else if (p.kind == PaintButton) {
    const AppButton *b = &a->button[p.index];
    int pad = (b->border + 1) / 2;
    result.box = (AppClip){b->x - pad, b->y - pad, b->w + 2 * pad, b->h + 2 * pad};
    values[0] = b->color;
    values[1] = b->border_color;
    values[2] = b->radius;
    values[3] = b->border;
    values[4] = b->foreground;
    values[5] = b->size;
    values[6] = b->font;
    values[7] = b->weight;
    values[8] = b->italic;
    count = 9;
    result.content = hash(result.content, &b->appearance, sizeof b->appearance);
    result.content = text(result.content, b->label);
    if (!b->label || !*b->label) {
      result.edge = b->radius + 2 * pad + 1;
    }
    shadow_bounds(&result, &b->shadows, b->x, b->y, b->w, b->h);
    result.content = hash(result.content, &b->letter_spacing, sizeof b->letter_spacing);
  } else if (p.kind == PaintText) {
    const AppText *t = &a->text[p.index];
    int pad = t->size / 2 + 2;
    int width = text_font_width(
        (TextFont){t->font, t->size, t->weight, t->italic, t->letter_spacing}, t->text);
    int height = platform_text_height(t->font, t->size, t->weight, t->italic);
    result.box = t->clip_w > 0 ? (AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h}
                               : (AppClip){t->x - pad, t->y - pad, width + pad * 2,
                                           height + pad * 2};
    values[0] = t->color;
    values[1] = t->size;
    values[2] = t->font;
    values[3] = t->weight;
    values[4] = t->italic;
    values[5] = t->password;
    values[6] = t->clip_w;
    values[7] = t->clip_h;
    count = 8;
    result.content = text(result.content, t->text);
    result.content = hash(result.content, &t->letter_spacing, sizeof t->letter_spacing);
    /* Text may move inside an unchanged clipping box. */
    if (t->clip_w > 0) {
      values[8] = t->x - t->clip_x;
      values[9] = t->y - t->clip_y;
      count = 10;
    }
  } else if (p.kind == PaintImage) {
    const AppImage *i = &a->image[p.index];
    result.box = (AppClip){i->x, i->y, i->w, i->h};
    values[0] = i->resource;
    values[1] = i->tinted;
    values[2] = i->tint;
    values[3] = i->radius;
    values[4] = i->sx;
    values[5] = i->sy;
    values[6] = i->sw;
    values[7] = i->sh;
    count = 8;
    result.content = hash(result.content, &i->bytes, sizeof i->bytes);
    result.content = hash(result.content, &i->length, sizeof i->length);
    if (i->scene3d) {
      uint64_t frame = scene3d_frame_hash(i->scene3d);
      result.content = hash(result.content, &frame, sizeof frame);
    }
    if (i->svg) {
      result.content = hash(result.content, &i->svg->count, sizeof i->svg->count);
      for (size_t k = 0; k < i->svg->count; k++) {
        const SvgPath *s = &i->svg->paths[k];
        int properties[] = {s->fill, s->stroke, s->closed, s->ellipse, s->cap, s->join};
        result.content = hash(result.content, properties, sizeof properties);
        result.content = hash(result.content, &s->stroke_width, sizeof s->stroke_width);
        result.content = hash(result.content, &s->count, sizeof s->count);
        result.content = hash(result.content, s->points, s->count * sizeof *s->points);
      }
    }
  } else {
    result.box = (AppClip){0, 0, a->w, a->h};
    values[0] = p.index;
    count = 1;
  }
  result.content = hash(result.content, values, count * sizeof *values);
  if (p.clipped) {
    AppClip relative = {p.clip.x - result.box.x, p.clip.y - result.box.y, p.clip.w,
                        p.clip.h};
    result.content = hash(result.content, &relative, sizeof relative);
    result.box = app_clip_intersect(result.box, p.clip);
    result.edge = 0;
  }
  return result;
}

static void add(AppClip *to, AppClip box) {
  if (box.w <= 0 || box.h <= 0) {
    return;
  }
  if (to->w <= 0 || to->h <= 0) {
    *to = box;
    return;
  }
  int right = to->x + to->w, bottom = to->y + to->h;
  if (box.x + box.w > right) {
    right = box.x + box.w;
  }
  if (box.y + box.h > bottom) {
    bottom = box.y + box.h;
  }
  if (box.x < to->x) {
    to->x = box.x;
  }
  if (box.y < to->y) {
    to->y = box.y;
  }
  to->w = right - to->x;
  to->h = bottom - to->y;
}

static int slot(int kind, int index) {
  if (kind == PaintRect) {
    return index;
  }
  if (kind == PaintText) {
    return MAX_RECT + index;
  }
  if (kind == PaintButton) {
    return MAX_RECT + MAX_TEXT + index;
  }
  if (kind == PaintImage) {
    return MAX_RECT + MAX_TEXT + MAX_BUTTON + index;
  }
  return MAX_PAINT_ITEMS;
}

static int opacity_marker(int kind) {
  return kind == PaintOpacityBegin || kind == PaintOpacityEnd;
}

static void paint_scene(const App *scene, UiPaintState *paints) {
  int layers[MAX_PAINT / 2], depth = 0;
  for (int i = 0; i < scene->npaint; i++) {
    UiPaintState next = paint(scene, scene->paint[i]);
    if (next.kind == PaintOpacityBegin) {
      layers[depth++] = i;
    } else {
      if (next.kind == PaintOpacityEnd) {
        next.box = paints[layers[--depth]].box;
      }
      if (depth) {
        add(&paints[layers[depth - 1]].box, next.box);
      }
    }
    paints[i] = next;
  }
}

static int same_paint(const UiPaintState *a, const UiPaintState *b) {
  return a->kind == b->kind && a->content == b->content &&
         !memcmp(&a->box, &b->box, sizeof a->box);
}

int ui_damage_update(UiDamage *state, const App *a, AppClip *out) {
  uint64_t fonts =
      hash(UINT64_C(14695981039346656037), a->fontstack_len, sizeof a->fontstack_len);
  fonts = hash(fonts, a->fontstacks, sizeof a->fontstacks);
  int full = !state->valid || state->width != a->w || state->height != a->h ||
             state->background != a->bg || state->fonts != fonts;
  int previous_index[MAX_PAINT_ITEMS + 1], last_unchanged = -1;
  unsigned char seen[MAX_PAINT_ITEMS + 1] = {0};
  UiPaintState next_paints[MAX_PAINT];
  paint_scene(a, next_paints);
  int previous_count = state->count, next_count = a->npaint;
  if (!full && previous_count != next_count) {
    /* Inserting a draw command renumbers the remaining commands of its kind.
     * Preserve the suffix when its pixels and stacking order agree. */
    while (
        previous_count && next_count &&
        next_paints[next_count - 1].kind != PaintBackdrop &&
        same_paint(&state->paints[previous_count - 1], &next_paints[next_count - 1])) {
      previous_count--;
      next_count--;
    }
  }
  memset(previous_index, -1, sizeof previous_index);
  for (int i = 0; i < previous_count; i++) {
    if (!opacity_marker(state->paints[i].kind) &&
        state->paints[i].kind != PaintBackdrop) {
      previous_index[slot(state->paints[i].kind, state->paints[i].index)] = i;
    }
  }
  const AppEditor *editor = &a->editor;
  AppClip editor_box = editor->visible
                           ? (AppClip){editor->x, editor->y, editor->w, editor->h}
                           : (AppClip){0};
  if (editor->visible && editor->clipped) {
    editor_box = app_clip_intersect(editor_box, editor->clip);
  }
  *out = (AppClip){0};
  add(out, state->editor);
  add(out, editor_box);
  for (int n = 0; n < next_count; n++) {
    UiPaintState next = next_paints[n];
    if (next.kind == PaintBackdrop) {
      /* A stable dimming layer can be composited inside the damage clip. */
      if (state->count != a->npaint || !same_paint(&state->paints[n], &next)) {
        full = 1;
      }
      continue;
    }
    if (opacity_marker(next.kind)) {
      UiPaintState previous = n < previous_count ? state->paints[n] : (UiPaintState){0};
      if (!same_paint(&previous, &next)) {
        if (opacity_marker(previous.kind)) {
          add(out, previous.box);
        }
        add(out, next.box);
      }
      continue;
    }
    int at = slot(next.kind, next.index), old = previous_index[at];
    seen[at] = 1;
    if (full) {
      continue;
    }
    if (old < 0) {
      add(out, next.box);
      continue;
    }
    UiPaintState previous = state->paints[old];
    if (next.content != previous.content ||
        memcmp(&next.box, &previous.box, sizeof next.box)) {
      if (next.content == previous.content && next.edge &&
          next.box.x == previous.box.x && next.box.y == previous.box.y &&
          next.box.h == previous.box.h) {
        int left = next.box.w < previous.box.w ? next.box.w : previous.box.w;
        int right = next.box.w > previous.box.w ? next.box.w : previous.box.w;
        if (left < next.edge) {
          left = 0;
        } else {
          left -= next.edge;
        }
        add(out, (AppClip){next.box.x + left, next.box.y, right - left, next.box.h});
      } else if (next.content == previous.content && next.edge &&
                 next.box.x == previous.box.x && next.box.y == previous.box.y &&
                 next.box.w == previous.box.w) {
        int top = next.box.h < previous.box.h ? next.box.h : previous.box.h;
        int bottom = next.box.h > previous.box.h ? next.box.h : previous.box.h;
        if (top < next.edge) {
          top = 0;
        } else {
          top -= next.edge;
        }
        add(out, (AppClip){next.box.x, next.box.y + top, next.box.w, bottom - top});
      } else {
        add(out, previous.box);
        add(out, next.box);
      }
    } else {
      if (old < last_unchanged) {
        full = 1;
      }
      last_unchanged = old;
    }
  }
  for (int i = 0; i < previous_count; i++) {
    if (state->paints[i].kind == PaintBackdrop) {
      if (state->count != a->npaint ||
          !same_paint(&state->paints[i], &next_paints[i])) {
        full = 1;
      }
    } else if (opacity_marker(state->paints[i].kind)) {
      if (i >= next_count || !opacity_marker(next_paints[i].kind)) {
        add(out, state->paints[i].box);
      }
    } else if (!seen[slot(state->paints[i].kind, state->paints[i].index)]) {
      add(out, state->paints[i].box);
    }
  }
  memcpy(state->paints, next_paints, (size_t)a->npaint * sizeof *next_paints);
  state->valid = 1;
  state->width = a->w;
  state->height = a->h;
  state->background = a->bg;
  state->count = a->npaint;
  state->fonts = fonts;
  state->editor = editor_box;
  if (full) {
    *out = (AppClip){0, 0, a->w, a->h};
  }
  int right = out->x + out->w, bottom = out->y + out->h;
  if (out->x < 0) {
    out->x = 0;
  }
  if (out->y < 0) {
    out->y = 0;
  }
  if (right > a->w) {
    right = a->w;
  }
  if (bottom > a->h) {
    bottom = a->h;
  }
  out->w = right - out->x;
  out->h = bottom - out->y;
  return out->w > 0 && out->h > 0;
}

void ui_damage_scroll(UiDamage *state, int dy) {
  for (int i = 0; i < state->count; i++) {
    AppClip *box = &state->paints[i].box;
    if (box->w > 0 && box->h > 0) {
      box->y += dy;
    }
  }
}

int ui_paint_intersects(const UiDamage *state, int index, const AppClip *clip) {
  AppClip b = state->paints[index].box;
  return b.w > 0 && b.h > 0 && b.x < clip->x + clip->w && b.y < clip->y + clip->h &&
         b.x + b.w > clip->x && b.y + b.h > clip->y;
}
