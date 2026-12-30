#include "effect.h"
#include "damage.h"
#include "svg.h"
#include "scene3d.h"
#include "text_layout.h"
#include "../platform.h"
#include <limits.h>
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

static void box_paint(UiPaintState *state, const CssBorderPaint *border,
                      const struct CssGradient *gradient, const BoxShadows *shadows,
                      int x, int y, int w, int h) {
  if (border->active) {
    state->content = hash(state->content, border, sizeof *border);
    state->edge = 0;
  }
  if (gradient) {
    state->content = hash(state->content, &gradient, sizeof gradient);
    state->edge = 0;
  }
  state->content = hash(state->content, shadows->layers,
                        (size_t)shadows->count * sizeof *shadows->layers);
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
  if (p.kind == PaintTransformBegin) {
    p.index = p.index != 0;
  }
  UiPaintState result = {
      .content = UINT64_C(14695981039346656037), .kind = p.kind, .index = p.index};
  if (p.kind == PaintOpacityBegin || p.kind == PaintOpacityEnd ||
      p.kind == PaintTransformBegin || p.kind == PaintTransformEnd) {
    result.content = hash(result.content, &p.index, sizeof p.index);
    if (p.kind == PaintOpacityBegin && p.effect) {
      result.content = hash(result.content, p.effect, sizeof *p.effect);
    }
    return result;
  }
  /* Measurement-only text still has layout bounds, but no pixels to hash,
   * measure again or invalidate. Empty clips cannot contribute damage. */
  if (p.clipped && (p.clip.w <= 0 || p.clip.h <= 0)) {
    return result;
  }
  int values[12];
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
    box_paint(&result, &r->css_box, r->background_gradient, &r->shadows, r->x, r->y,
              r->w, r->h);
  } else if (p.kind == PaintButton) {
    const AppButton *b = &a->button[p.index];
    int pad = (b->border + 1) / 2;
    result.box = (AppClip){b->x - pad, b->y - pad, b->w + 2 * pad, b->h + 2 * pad};
    values[0] = b->color;
    values[1] = b->border_color;
    values[2] = b->radius;
    values[3] = b->border;
    values[4] = b->foreground;
    values[5] = b->font;
    values[6] = b->weight;
    values[7] = b->italic;
    count = 8;
    result.content = hash(result.content, &b->size, sizeof b->size);
    result.content = hash(result.content, &b->appearance, sizeof b->appearance);
    result.content = text(result.content, b->label);
    if (!b->label || !*b->label) {
      result.edge = b->radius + 2 * pad + 1;
    }
    box_paint(&result, &b->css_box, b->background_gradient, &b->shadows, b->x, b->y,
              b->w, b->h);
    result.content = hash(result.content, &b->letter_spacing, sizeof b->letter_spacing);
  } else if (p.kind == PaintText) {
    const AppText *t = &a->text[p.index];
    if (t->clip_w > 0) {
      result.box = (AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h};
    } else {
      int pad = (int)(t->size / 2) + 2;
      int width = text_font_width(
          (TextFont){t->font, t->size, t->weight, t->italic, t->letter_spacing},
          t->text);
      int height = platform_text_height(t->font, t->size, t->weight, t->italic);
      result.box = (AppClip){t->x - pad, t->y - pad, width + pad * 2, height + pad * 2};
    }
    values[0] = t->color;
    values[1] = t->font;
    values[2] = t->weight;
    values[3] = t->italic;
    values[4] = t->password;
    values[5] = t->clip_w;
    values[6] = t->clip_h;
    values[7] = t->decoration;
    values[8] = t->decoration ? t->decoration_color : 0;
    count = 9;
    result.content = hash(result.content, &t->size, sizeof t->size);
    result.content = text(result.content, t->text);
    result.content = hash(result.content, &t->letter_spacing, sizeof t->letter_spacing);
    /* Text may move inside an unchanged clipping box. */
    if (t->clip_w > 0) {
      values[9] = t->x - t->clip_x;
      values[10] = t->y - t->clip_y;
      count = 11;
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
    values[8] = i->blur;
    count = 9;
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
        const SvgGradient *ramps[] = {s->fill_gradient, s->stroke_gradient};
        for (int j = 0; j < 2; j++) {
          const SvgGradient *g = ramps[j];
          size_t n = g ? g->count : 0;
          result.content = hash(result.content, &n, sizeof n);
          if (g) {
            result.content = hash(result.content, g, sizeof *g + n * sizeof *g->stops);
          }
        }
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
  if (p.shape_count) {
    AppShape shape = p.shape;
    result.content = hash(result.content, &shape, sizeof shape);
    result.box =
        app_clip_intersect(result.box, (AppClip){shape.x, shape.y, shape.w, shape.h});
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

static int group_marker(int kind) {
  return kind == PaintOpacityBegin || kind == PaintOpacityEnd ||
         kind == PaintTransformBegin || kind == PaintTransformEnd;
}

typedef struct TransformSpace {
  float matrix[6];
  AppClip clip;
} TransformSpace;

/* A transform group's commands keep their own coordinates. Their retained
 * boxes are the window bounds of those boxes under every enclosing matrix,
 * within the groups' own clips; the matrix joins their content. */
static void transform_state(UiPaintState *state, const TransformSpace *space) {
  state->content = hash(state->content, space->matrix, sizeof space->matrix);
  /* Different local positions can round to the same device bounds. */
  state->content = hash(state->content, &state->box, sizeof state->box);
  if (state->box.w > 0 && state->box.h > 0) {
    state->box = app_clip_intersect(app_transform_bounds(space->matrix, state->box),
                                    space->clip);
  }
  state->edge = 0;
}

/* The window area a transform group may paint: its clip and shape bounds in
 * the enclosing coordinates, mapped by the enclosing matrix. */
static TransformSpace open_space(const TransformSpace *outer, const AppPaint *p,
                                 int width, int height) {
  TransformSpace space;
  AppClip limit = {INT_MIN / 4, INT_MIN / 4, INT_MAX / 2, INT_MAX / 2};
  if (p->clipped) {
    limit = app_clip_intersect(limit, p->clip);
  }
  if (p->shape_count) {
    limit = app_clip_intersect(
        limit, (AppClip){p->shape.x, p->shape.y, p->shape.w, p->shape.h});
  }
  if (outer) {
    app_transform_multiply(outer->matrix, p->transform, space.matrix);
    space.clip = outer->clip;
    if (p->clipped || p->shape_count) {
      space.clip =
          app_clip_intersect(space.clip, app_transform_bounds(outer->matrix, limit));
    }
  } else {
    memcpy(space.matrix, p->transform, sizeof space.matrix);
    space.clip = app_clip_intersect((AppClip){0, 0, width, height}, limit);
  }
  if (limit.w <= 0 || limit.h <= 0 || !app_transform_determinant(p->transform)) {
    space.clip = (AppClip){0};
  }
  return space;
}

/* The box that an effect paints when it changes what is in BOX. */
static void effect_box(AppClip *box, const AppEffect *effect) {
  if (box->w <= 0 || box->h <= 0) {
    return;
  }
  int reach = (int)ceilf(effect_reach(effect)) + 1;
  AppClip far = {box->x - reach, box->y - reach, box->w + 2 * reach,
                 box->h + 2 * reach};
  if (effect->kind == EFFECT_SHADOW) {
    far.x += (int)floorf(effect->value[0]);
    far.y += (int)floorf(effect->value[1]);
  }
  add(box, far);
}

void ui_damage_dispose(UiDamage *state) {
  free(state->paints);
  free(state->pending);
  free(state->spaces);
  free(state->positions);
  *state = (UiDamage){0};
}

/* The same observed-size scratch holds group indices and later item positions. */
static void reserve_positions(UiDamage *state, int count) {
  if (count > state->position_capacity) {
    int32_t *grown = realloc(state->positions, (size_t)count * sizeof *grown);
    if (!grown) {
      abort();
    }
    state->positions = grown;
    state->position_capacity = count;
  }
}

/* Size both buffers to the observed scene and swap them after comparison. */
static int paint_scene(UiDamage *state, const App *scene) {
  if (scene->npaint > state->capacity) {
    int capacity = scene->npaint + scene->npaint / 2 + 8;
    state->capacity = capacity < MAX_PAINT ? capacity : MAX_PAINT;
    size_t bytes = (size_t)state->capacity * sizeof *state->paints;
    free(state->pending);
    state->paints = realloc(state->paints, bytes);
    state->pending = malloc(bytes);
    if (!state->paints || !state->pending) {
      abort();
    }
  }
  _Static_assert(MAX_PAINT < INT32_MAX, "paint positions must fit signed indices");
  reserve_positions(state, scene->npaint / 2 + 1);
  UiPaintState *paints = state->pending;
  int32_t *layers = state->positions;
  int depth = 0, spaces = 0, aligned = scene->npaint == state->count;
  for (int i = 0; i < scene->npaint; i++) {
    const AppPaint *command = &scene->paint[i];
    UiPaintState next = paint(scene, *command);
    if (spaces && command->kind < PaintBackdrop) {
      transform_state(&next, &state->spaces[spaces - 1]);
    }
    if (next.kind == PaintOpacityBegin || app_transform_group(command)) {
      if (app_transform_group(command)) {
        if (spaces == state->space_capacity) {
          int capacity = spaces ? spaces * 2 : 8;
          TransformSpace *grown =
              realloc(state->spaces, (size_t)capacity * sizeof *state->spaces);
          if (!grown) {
            abort();
          }
          state->spaces = grown;
          state->space_capacity = capacity;
        }
        state->spaces[spaces] = open_space(spaces ? &state->spaces[spaces - 1] : NULL,
                                           command, scene->w, scene->h);
        next.content = hash(next.content, state->spaces[spaces].matrix,
                            sizeof state->spaces[spaces].matrix);
        if (command->clipped) {
          next.content = hash(next.content, &command->clip, sizeof command->clip);
        }
        if (command->shape_count) {
          next.content = hash(next.content, &command->shape, sizeof command->shape);
        }
        spaces++;
      }
      layers[depth++] = i;
    } else {
      if (next.kind == PaintOpacityEnd || next.kind == PaintTransformEnd) {
        int opened = layers[--depth];
        next.box = paints[opened].box;
        if (next.kind == PaintOpacityEnd && scene->paint[opened].effect) {
          effect_box(&next.box, scene->paint[opened].effect);
          paints[opened].box = next.box;
        }
        if (next.kind == PaintTransformEnd) {
          spaces--;
        }
      }
      if (depth) {
        add(&paints[layers[depth - 1]].box, next.box);
      }
    }
    if (aligned &&
        (state->paints[i].kind != next.kind || state->paints[i].index != next.index)) {
      aligned = 0;
    }
    paints[i] = next;
  }
  return aligned;
}

static int same_paint(const UiPaintState *a, const UiPaintState *b) {
  return a->kind == b->kind && a->content == b->content &&
         !memcmp(&a->box, &b->box, sizeof a->box);
}

int ui_damage_update(UiDamage *state, const App *a, AppClip *out) {
  uint64_t fonts = hash(UINT64_C(14695981039346656037), a->fontstack_len,
                        (size_t)a->nfontstacks * sizeof *a->fontstack_len);
  for (int i = 0; i < a->nfontstacks; i++) {
    fonts = hash(fonts, a->fontstacks[i],
                 (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i]);
  }
  int full = !state->valid || state->width != a->w || state->height != a->h ||
             state->background != a->bg || state->fonts != fonts ||
             memcmp(state->glow, a->glow, sizeof a->glow) ||
             memcmp(state->bar, a->bar, sizeof a->bar) ||
             memcmp(&state->stretch, &a->stretch, sizeof a->stretch) ||
             memcmp(state->fade, a->fade, sizeof a->fade);
  int aligned = paint_scene(state, a);
  UiPaintState *next_paints = state->pending;

  int previous_count = state->count, next_count = a->npaint, last_unchanged = -1;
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
  if (!full && !aligned) {
    /* One-based positions leave zero for missing items. A negative position
     * marks an old command seen in the new scene. */
    int positions = 1;
    for (int i = 0; i < previous_count; i++) {
      const UiPaintState *prior = &state->paints[i];
      if (!group_marker(prior->kind) && prior->kind != PaintBackdrop) {
        int needed = slot(prior->kind, prior->index) + 1;
        if (needed > positions) {
          positions = needed;
        }
      }
    }
    for (int i = 0; i < next_count; i++) {
      const UiPaintState *next = &next_paints[i];
      if (!group_marker(next->kind) && next->kind != PaintBackdrop) {
        int needed = slot(next->kind, next->index) + 1;
        if (needed > positions) {
          positions = needed;
        }
      }
    }
    reserve_positions(state, positions);
    memset(state->positions, 0, (size_t)positions * sizeof *state->positions);
    for (int i = 0; i < previous_count; i++) {
      const UiPaintState *prior = &state->paints[i];
      if (!group_marker(prior->kind) && prior->kind != PaintBackdrop) {
        state->positions[slot(prior->kind, prior->index)] = i + 1;
      }
    }
  }
  const AppEditor *editor = &a->editor;
  AppClip editor_box = editor->visible
                           ? (AppClip){editor->x, editor->y, editor->w, editor->h}
                           : (AppClip){0};
  if (editor->visible && editor->clipped) {
    editor_box = app_clip_intersect(editor_box, editor->clip);
  }
  if (editor->visible && editor->transformed) {
    editor_box = app_transform_bounds(editor->transform, editor_box);
  }
  *out = (AppClip){0};
  add(out, state->editor);
  add(out, editor_box);
  for (int n = 0; !full && n < next_count; n++) {
    UiPaintState next = next_paints[n];
    if (next.kind == PaintBackdrop) {
      /* A stable dimming layer can be composited inside the damage clip. */
      if (state->count != a->npaint || !same_paint(&state->paints[n], &next)) {
        full = 1;
      }
      continue;
    }
    if (group_marker(next.kind)) {
      UiPaintState previous = n < previous_count ? state->paints[n] : (UiPaintState){0};
      if (!same_paint(&previous, &next)) {
        if (group_marker(previous.kind)) {
          add(out, previous.box);
        }
        add(out, next.box);
      }
      continue;
    }
    int old = n;
    if (!aligned) {
      int at = slot(next.kind, next.index);
      old = abs(state->positions[at]) - 1;
      state->positions[at] = -(old + 1);
    }
    if (old < 0) {
      add(out, next.box);
      continue;
    }
    UiPaintState previous = state->paints[old];
    if (same_paint(&next, &previous)) {
      if (old < last_unchanged) {
        full = 1;
      }
      last_unchanged = old;
      continue;
    }
    AppClip before = previous.box, after = next.box;
    if (next.content != previous.content || !next.edge || before.x != after.x ||
        before.y != after.y || (before.w != after.w && before.h != after.h)) {
      add(out, before);
      add(out, after);
      continue;
    }
    /* A solid box resized along one axis only changes at its moving edge. */
    int horizontal = before.h == after.h;
    int from = horizontal ? before.w : before.h;
    int to = horizontal ? after.w : after.h;
    int start = (from < to ? from : to) - next.edge;
    int end = from > to ? from : to;
    if (start < 0) {
      start = 0;
    }
    if (horizontal) {
      after.x += start;
      after.w = end - start;
    } else {
      after.y += start;
      after.h = end - start;
    }
    add(out, after);
  }
  for (int i = 0; !full && !aligned && i < previous_count; i++) {
    if (state->paints[i].kind == PaintBackdrop) {
      if (state->count != a->npaint ||
          !same_paint(&state->paints[i], &next_paints[i])) {
        full = 1;
      }
    } else if (group_marker(state->paints[i].kind)) {
      if (i >= next_count || !group_marker(next_paints[i].kind)) {
        add(out, state->paints[i].box);
      }
    } else if (state->positions[slot(state->paints[i].kind, state->paints[i].index)] >
               0) {
      add(out, state->paints[i].box);
    }
  }
  state->pending = state->paints;
  state->paints = next_paints;
  state->valid = 1;
  state->width = a->w;
  state->height = a->h;
  state->background = a->bg;
  state->count = a->npaint;
  state->fonts = fonts;
  state->editor = editor_box;
  memcpy(state->glow, a->glow, sizeof a->glow);
  state->stretch = a->stretch;
  memcpy(state->fade, a->fade, sizeof a->fade);
  memcpy(state->bar, a->bar, sizeof a->bar);
  if (state->picture) {
    *out = full ? a->picture.box : app_clip_intersect(*out, a->picture.box);
    return out->w > 0 && out->h > 0;
  }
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
