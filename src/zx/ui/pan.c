/* A finger moves contents, lets go of them and they glide on, by the rules of React
 * Native 0.88 on Android: ReactScrollView, and Android's scroller below it. */
#include "internal.h"
#include "../events.h"
#include "../../ui/glide.h"
#include "../../ui/layout/internal.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* PULLS is a finger that goes down from the start of contents with something to
 * refresh. They stay, and the program shows how far it came. */
enum { UNDECIDED, ACROSS, DOWN, TAKEN, PULLS };

/* React Native looks every 20 ms whether the contents rest, three times. */
enum { LOOK_EVERY = 20, LOOKS = 3, PAGE_TIME = 250 };

static struct {
  int held, axis, x, y, sum_x, sum_y, pulled;
  /* What moves. Without a box it is the page, a dialog or a popover. */
  ScrollBox *box;
  int gliding, turning, last;
  int stopped;       /* The last picture says how a glide goes on that has ended. */
  int fresh, untold; /* The first picture of a glide comes before the program's turn. */
  float density;
  double now;
  Glide curve;
  int page_goal, page_cut;
  /* The wait for the rest. */
  int waiting, looks, moved, settled;
  double look_at;
  /* Where the finger is. */
  int at_x, at_y;
  /* The same for the window, which hears of it first, and when the last touch was. */
  int gesture, releasing;
  float finger_x, finger_y, friction;
  double touched;
} pan;

/* What the start and the end of the contents pulled last show: light, or since Android
 * 12 that they stretch. */
static struct {
  float scale;
  int stretches;
  ScrollBox *box;
  int down, shown;
  Glow end[2];
  Stretch stretch[2];
  float amount; /* The stretch of the picture. */
} edge;

/* Motions that the program asked for, one for a box at most. They run in display pixels
 * and may aim beyond the end, which makes them come to it faster. */
typedef struct Move {
  struct Move *next;
  ScrollBox *box;
  int down, goal, started;
  float density;
  Glide curve;
} Move;

static Move *moves;
static float motion_scale = 1;
/* Each curve keeps the scale that encoded its absolute pixel coordinates.
 * Changing that scale mid-flight shifts distant rows by the full rounding
 * error accumulated from the top of the list. */
static float display_density = 1;

static int lives(const ScrollBox *box) {
  for (const ScrollBox *s = zx_ui.scrolling.first; box && s; s = s->next) {
    if (s == box) {
      return 1;
    }
  }
  return !box;
}

static int box_lives(void) {
  return lives(pan.box);
}

static Node *node_of(const ScrollBox *box) {
  return box ? &zx_ui.bundle->node[box->index] : NULL;
}

static Node *box_node(void) {
  return node_of(pan.box);
}

static ZxValue rule(const char *name) {
  const Node *node = box_node();
  return node && node->scroll_rules != EVENT_ENTRY
             ? zx_ui_evaluate(
                   zx_ui_get(zx_ui.events.heap->items[node->scroll_rules], name))
             : zx_void();
}

static double number(ZxValue value, double otherwise) {
  return value.type == ZX_NUMBER ? value.number : otherwise;
}

static int rule_set(const char *name) {
  return zx_truth(rule(name));
}

static int way(void) {
  return pan.box && ui_scroll_mirrored(zx_ui.bundle, pan.box->index, pan.axis == DOWN)
             ? -1
             : 1;
}

static int offset(void) {
  return !pan.box ? 0 : pan.axis == DOWN ? pan.box->y : pan.box->x;
}

/* Tells the program. SPEED_X and SPEED_Y are in pixels a millisecond and grow with the
 * offset. Returns whether the page has to be built again. */
static int tell_of(ScrollBox *box, const char *phase, double speed_x, double speed_y) {
  const Node *node = node_of(box);
  if (!node || node->scroll_phase_event == EVENT_ENTRY) {
    return 0;
  }
  ZxValue values[] = {zx_ui_scroll_payload(box), zx_void()};
  ZxRoots roots = {zx_ui.runtime->roots, values, 2};
  zx_ui.runtime->roots = &roots;

  const struct {
    const char *name;
    ZxValue value;
  } fields[] = {{"phase", zx_utf8(zx_ui.runtime, phase)},
                {"velocityX", zx_number(speed_x)},
                {"velocityY", zx_number(speed_y)},
                {"distance", zx_number(pan.pulled)}};

  for (size_t i = 0; i < sizeof fields / sizeof *fields; i++) {
    values[1] = fields[i].value;
    zx_set(zx_ui.runtime, values[0], zx_utf8(zx_ui.runtime, fields[i].name), values[1]);
  }
  ZxValue result = zx_event_call(
      zx_ui.runtime, zx_ui.events.heap->items[node->scroll_phase_event], values[0]);
  zx_ui.runtime->roots = roots.parent;
  return result.type != ZX_BOOLEAN || zx_truth(result);
}

static int tell(const char *phase, double speed_x, double speed_y) {
  return tell_of(pan.box, phase, speed_x, speed_y);
}

static void tell_now(const char *phase, double speed_x, double speed_y) {
  if (tell(phase, speed_x, speed_y)) {
    zx_ui_update();
  }
}

/* The offset stops before the edge finishes. Read the live effect, not the
 * last layout, and never dereference a box removed during reconciliation. */
int zx_ui_edge_active(const char *id) {
  return edge.shown && edge.box && zx_ui.bundle && lives(edge.box) &&
         !strcmp(ui_node_id(node_of(edge.box)), id);
}

int zx_ui_panning(void) {
  return pan.gliding || pan.waiting || pan.untold || pan.stopped || edge.shown || moves;
}

void zx_ui_pan_density(float density) {
  display_density = density > 0 ? density : 1;
}

void zx_ui_motion_scale(float scale) {
  motion_scale = scale >= 0 && scale <= 100 ? scale : 1;
}

/* PAGE_TIME stays the measure for the speed that handlers are told. */
static int page_time(void) {
  return (int)(PAGE_TIME * motion_scale);
}

/* Takes the motions of BOX other than KEPT off the list and tells of their end. */
static void end_moves(ScrollBox *box, const Move *kept) {
  Move **at = &moves;
  while (*at) {
    Move *move = *at;
    if (move->box != box || move == kept || (kept && !move->started)) {
      at = &move->next;
      continue;
    }
    int told = move->started;
    *at = move->next;
    free(move);
    pan.stopped |= told;
    if (told && tell_of(box, "rest", 0, 0)) {
      zx_ui_update();
    }
    if (!lives(box)) {
      return;
    }
    at = &moves;
  }
}

void zx_ui_pan_move(ScrollBox *box, int down, int goal) {
  zx_ui_pan_stop(box);
  Move *move = calloc(1, sizeof *move);
  if (!move) {
    zx_error("cannot allocate scroll motion");
  }
  move->box = box;
  move->down = down;
  move->goal = goal;
  Move **end = &moves;
  while (*end) {
    end = &(*end)->next;
  }
  *end = move;
}

/* Starts MOVE where the contents are now. The contents have their size by then, which
 * an effect that moves them may not know. Returns 0 if they are there already. */
static int start_move(Move *move, double time) {
  ScrollBox *box = move->box;
  const Node *node = node_of(box);
  move->density = display_density;
  int place = (int)lround((move->down ? box->y : box->x) * (double)move->density);
  double goal = move->goal == INT_MAX
                    ? (move->down ? box->max_y + node->h : box->max_x + node->w)
                    : move->goal;
  int end = (int)fmin(goal * move->density, INT_MAX / 2);
  if (end == place) {
    return 0;
  }
  /* Another one that still runs ends here. */
  end_moves(box, move);
  if (!lives(box)) {
    return 0;
  }
  move->started = 1;
  ui_glide_turn(&move->curve, time, place, end, page_time());
  double each = (double)((end - place) / PAGE_TIME) / move->density;
  if (tell_of(box, "glide", move->down ? 0 : each, move->down ? each : 0)) {
    zx_ui_update();
  }
  return 1;
}

/* Moves on what the program has set in motion. */
static int run_moves(double time) {
  int result = ZX_UI_UNCHANGED;
  Move *move = moves;
  while (move) {
    ScrollBox *box = move->box;
    int running = 0;
    if (lives(box) && (move->started || start_move(move, time)) && lives(box)) {
      running = ui_glide_move(&move->curve, time);
      int place = (int)lround(move->curve.place / (double)move->density);
      int shown = zx_ui_scroll_box(box, move->down, place);
      result = shown == ZX_UI_UNCHANGED ? result : shown;
      if (box == pan.box && shown != ZX_UI_UNCHANGED) {
        pan.moved = 1;
      }
    }
    /* The handlers of the program may have changed the list. */
    Move **at = &moves;
    while (*at && *at != move) {
      at = &(*at)->next;
    }
    if (!*at) {
      move = moves;
      break;
    }
    Move *next = move->next;
    if (!running) {
      int told = move->started && lives(box);
      *at = next;
      free(move);
      if (told && tell_of(box, "rest", 0, 0)) {
        zx_ui_update();
        result = ZX_UI_CHANGED;
      }
      if (told) {
        break;
      }
    }
    move = next;
  }
  return result;
}

/* The program or a wheel moves BOX, or anything if it is NULL. */
void zx_ui_pan_stop(const ScrollBox *box) {
  if (!box || box == pan.box) {
    pan.stopped |= pan.gliding;
    pan.gliding = 0;
  }
}

void zx_ui_edge_glow(float scale) {
  edge.scale = scale;
}

void zx_ui_edge_stretch(int on) {
  edge.stretches = on;
}

/* Android's bars: 4 points wide, there for a while after the last movement, or longer
 * for a new list, and then fading. */
enum { BAR_SIZE = 4, BAR_STAYS = 400, BAR_NEW = 1600, BAR_FADES = 250 };

static struct {
  int shown, dark;
} bars;

void zx_ui_scrollbars(int shown, int dark) {
  bars.shown = shown;
  ui_desk_bars = shown == ZX_UI_DESK_BARS;
  bars.dark = dark;
}

static double bar_clock(void) {
  return fmax(zx_frame_clock(), pan.now);
}

static void place_bar(App *scene, ScrollBox *box, double now) {
  const Node *node = &zx_ui.bundle->node[box->index];
  int down = ui_scroll_axis(zx_ui.bundle, box->index);
  if (down < 0 || node->w <= 0 || node->h <= 0 ||
      zx_ui.bundle->style[node->style_id].scrollbar_width == SCROLLBAR_NONE) {
    return;
  }
  if (!box->bar_known) {
    box->bar_until = now + BAR_NEW;
  } else if (box->bar_x != box->x || box->bar_y != box->y) {
    box->bar_until = now + BAR_STAYS;
  }
  box->bar_known = 1;
  box->bar_x = box->x;
  box->bar_y = box->y;
  double until = box->bar_until;
  if ((!node->bar_stays && now >= until + BAR_FADES) || scene->nbar == APP_SCROLLBARS) {
    return;
  }

  AppClip whole = {node->x, node->y, node->w, node->h};
  float size = down ? node->h : node->w;
  float most = down ? box->max_y : box->max_x, at = down ? box->y : box->x;
  float length = fminf(size, fmaxf(size * size / (size + most), 2 * BAR_SIZE));
  float start = (size - length) * fmaxf(0, fminf(at / most, 1));
  /* The scenes are compared byte by byte, so what lies between the fields stays zero.
   */
  AppScrollbar *bar = &scene->bar[scene->nbar++];
  bar->from = box->content.from.paint;
  bar->after = box->content.to.paint;
  bar->travel[down] = (size - length) / most;
  bar->x = down ? node->x + node->w - BAR_SIZE : node->x + start;
  bar->y = down ? node->y + start : node->y + node->h - BAR_SIZE;
  bar->w = down ? BAR_SIZE : length;
  bar->h = down ? length : BAR_SIZE;
  bar->clip = node->clipped ? app_clip_intersect(whole, node->clip) : whole;
  bar->color = style_background_color(bars.dark ? 0xffffff : 0, bars.dark ? 93 : 71);
  /* The renderer already owns the thumb. Let it fade without waking the app
   * or capturing every row again on each display frame. A lasting one has no fade. */
  if (!node->bar_stays) {
    bar->fade_from = until;
    bar->fade_to = until + BAR_FADES;
  }
}

/* Chrome's bars on Windows (Fluent: ui/native_theme/native_theme_fluent.h and .cc,
 * blink's scrollbar_theme_aura.cc): a track of 15 pixels in the padding (ui_bar_track),
 * two thirds of that for scrollbar-width: thin, and a round thumb of 9 in its middle,
 * at least 17 long, both as thin. They stay while the box can scroll, and take the
 * pointer. */
enum { DESK_THUMB = 9, DESK_LEAST = 17 };

typedef struct {
  AppClip track, thumb;
  float travel; /* Thumb pixels a pixel of scroll. */
} DeskBar;

/* Whether BOX shows a bar along DOWN: always for overflow: scroll, for auto while it
 * can move. */
static int desk_scrolls(const ScrollBox *box, int down) {
  const Node *node = &zx_ui.bundle->node[box->index];
  const Style *style = &zx_ui.bundle->style[node->style_id];
  int overflow = down ? style->overflow_y : style->overflow_x;
  return style->scrollbar_width != SCROLLBAR_NONE && !node->scroll_locked &&
         node->w > 0 && node->h > 0 &&
         (overflow == OVERFLOW_SCROLL ||
          (overflow == OVERFLOW_AUTO && (down ? box->max_y : box->max_x) > 0));
}

/* Where the bar of BOX along DOWN is. Returns 0 if it has none. */
static int desk_bar(const ScrollBox *box, int down, DeskBar *bar) {
  if (!desk_scrolls(box, down)) {
    return 0;
  }
  const Node *node = &zx_ui.bundle->node[box->index];
  const Style *style = &zx_ui.bundle->style[node->style_id];
  int across = ui_bar_track(style),
      border = (style->flags & STYLE_BORDER) ? style->border : 0;
  float thin = across / 15.f;
  /* Two bars leave the corner to neither. */
  int corner = desk_scrolls(box, !down) ? across : 0;
  int x = node->x + border, y = node->y + border;
  int w = node->w - 2 * border, h = node->h - 2 * border;
  int length = (down ? h : w) - corner, most = down ? box->max_y : box->max_x;
  if (length <= 0 || (down ? w : h) < across) {
    return 0;
  }
  int seen = length;
  int thumb = most > 0 ? (int)fmaxf(DESK_LEAST * thin,
                                    (float)length * seen / ((float)seen + most))
                       : 0;
  thumb = thumb < length ? thumb : 0;
  bar->travel = most > 0 && thumb ? (float)(length - thumb) / most : 0;
  int start = (int)lroundf(bar->travel * (down ? box->y : box->x));
  int thick = (int)lroundf(DESK_THUMB * thin), inset = (across - thick) / 2;
  bar->track = down ? (AppClip){x + w - across, y, across, length}
                    : (AppClip){x, y + h - across, length, across};
  bar->thumb = down ? (AppClip){bar->track.x + inset, y + start, thick, thumb}
                    : (AppClip){x + start, bar->track.y + inset, thumb, thick};
  return 1;
}

/* The bar that the pointer holds, and where on its thumb. */
static struct {
  ScrollBox *box;
  int down, grip, pressed;
} held;

static void place_desk_bars(App *scene, ScrollBox *box) {
  const Node *node = &zx_ui.bundle->node[box->index];
  const Style *style = &zx_ui.bundle->style[node->style_id];
  AppClip whole = {node->x, node->y, node->w, node->h};
  for (int down = 1; down >= 0; down--) {
    /* The room in the padding follows the bar with another layout, once. */
    int room = desk_scrolls(box, down) ? ui_bar_track(style) : 0;
    if (room != box->gutter[down] && !box->regutter) {
      box->regutter = 1;
      zx_ui.refresh_pending = 1;
    }
    DeskBar place;
    AppClip clip = node->clipped ? app_clip_intersect(whole, node->clip) : whole;
    if (clip.w <= 0 || clip.h <= 0 || scene->nbar == APP_SCROLLBARS ||
        !desk_bar(box, down, &place)) {
      continue;
    }
    /* ui/color/color_provider_utils.cc: a track of F1F1F1 and a black thumb at 20 %, or
     * at 50 % while held. */
    int colored = style->scrollbar_colored,
        holds = held.box == box && held.down == down;
    AppScrollbar *bar = &scene->bar[scene->nbar++];
    /* After the contents, also those of a box that does not slide; only a sliding
     * thumb follows the glide of its contents. */
    bar->from = box->slides ? box->content.from.paint : -1;
    bar->after = box->paints[1];
    bar->travel[down] = place.travel;
    bar->x = place.thumb.x;
    bar->y = place.thumb.y;
    bar->w = place.thumb.w;
    bar->h = place.thumb.h;
    bar->radius = (down ? place.thumb.w : place.thumb.h) / 2.f;
    bar->clip = clip;
    bar->color = colored ? style_background_color(style->scrollbar_color[0],
                                                  style->scrollbar_alpha[0])
                         : style_background_color(0, holds ? 0x80 : 0x33);
    bar->track = place.track;
    bar->track_color = colored ? style_background_color(style->scrollbar_color[1],
                                                        style->scrollbar_alpha[1])
                               : 0xf1f1f1;
  }
}

void zx_ui_place_bars(App *scene) {
  memset(scene->bar, 0, sizeof scene->bar);
  scene->nbar = 0;
  if (!bars.shown) {
    return;
  }
  double now = bar_clock();
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    if (bars.shown == ZX_UI_DESK_BARS) {
      place_desk_bars(scene, box);
    } else {
      place_bar(scene, box, now);
    }
  }
}

static int inside(AppClip clip, int x, int y) {
  return x >= clip.x && x < clip.x + clip.w && y >= clip.y && y < clip.y + clip.h;
}

int zx_ui_bar_press(int x, int y) {
  if (bars.shown != ZX_UI_DESK_BARS || !zx_ui.bundle) {
    return 0;
  }
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    const Node *node = &zx_ui.bundle->node[box->index];
    for (int down = 1; down >= 0; down--) {
      DeskBar bar;
      if (!desk_bar(box, down, &bar) || !inside(bar.track, x, y) ||
          (node->clipped && !inside(node->clip, x, y))) {
        continue;
      }
      int at = down ? y : x, start = down ? bar.thumb.y : bar.thumb.x;
      int length = down ? bar.thumb.h : bar.thumb.w;
      held.pressed = 1;
      if (at >= start && at < start + length) {
        held.box = box;
        held.down = down;
        held.grip = at - start;
        zx_ui_redraw();
        return 1;
      }
      /* Blink moves a page, 7/8 of the box, toward the press (ScrollableArea). */
      int page = (int)((down ? bar.track.h : bar.track.w) * 7LL / 8);
      if (bar.travel > 0) {
        zx_ui_scroll_box(box, down,
                         (down ? box->y : box->x) + (at < start ? -page : page));
      }
      return 1;
    }
  }
  return 0;
}

int zx_ui_bar_drag(int x, int y) {
  if (!held.box) {
    return held.pressed;
  }
  DeskBar bar;
  if (!lives(held.box)) {
    held.box = NULL;
  } else if (desk_bar(held.box, held.down, &bar) && bar.travel > 0) {
    int at = held.down ? y - bar.track.y : x - bar.track.x;
    int limit = held.down ? held.box->max_y : held.box->max_x;
    double position = ((double)at - held.grip) / bar.travel;
    zx_ui_scroll_box(held.box, held.down, (int)lround(fmin(limit, fmax(0, position))));
  }
  return 1;
}

int zx_ui_bar_release(void) {
  if (!held.pressed) {
    return 0;
  }
  held.pressed = 0;
  if (held.box) {
    held.box = NULL;
    zx_ui_redraw();
  }
  return 1;
}

/* Android fades both ends by the same length, and by the part of it that each end asks
 * for. Two fades that would meet share the box. */
static void place_fade(App *scene, const ScrollBox *box) {
  const Node *node = &zx_ui.bundle->node[box->index];
  float most = fmaxf(node->fade[0], node->fade[1]);
  int down = ui_scroll_axis(zx_ui.bundle, box->index);
  if (most <= 0 || down < 0 || scene->nfade == APP_FADES) {
    return;
  }
  AppClip whole = {node->x, node->y, node->w, node->h};
  float size = down ? node->h : node->w, length = fminf(most, size / 2);
  AppFade *fade = &scene->fade[scene->nfade++];
  fade->from = box->content.from.paint;
  fade->to = box->content.to.paint;
  fade->down = down;
  /* From right to left the start of the contents is on the right. */
  int turned = !down && zx_ui.bundle->style[node->style_id].text_direction == 1;
  fade->start = length * node->fade[turned] / most;
  fade->end = length * node->fade[!turned] / most;
  fade->box = whole;
  fade->clip = node->clipped ? app_clip_intersect(whole, node->clip) : whole;
}

void zx_ui_place_fades(App *scene) {
  memset(scene->fade, 0, sizeof scene->fade);
  scene->nfade = 0;
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    place_fade(scene, box);
  }
}

/* How far the light reaches at most, for contents of this size. Its color is the main
 * one of the theme that React Native apps start with. */
static float glow_depth(const AppClip *box, float *radius) {
  float width = edge.down ? box->w : box->h, height = edge.down ? box->h : box->w;
  *radius = width * 1.2f;
  return fminf(height, *radius * (1 - sqrtf(0.75f)));
}

void zx_ui_place_glow(App *scene) {
  memset(scene->glow, 0, sizeof scene->glow);
  memset(&scene->stretch, 0, sizeof scene->stretch);
  if (!edge.shown || !edge.box || !lives(edge.box)) {
    return;
  }
  const Node *node = &zx_ui.bundle->node[edge.box->index];
  AppClip box = layout_content_clip(zx_ui.bundle, edge.box->index);
  float width = edge.down ? box.w : box.h, height = edge.down ? box.h : box.w;
  if (width <= 0 || height <= 0) {
    return;
  }
  if (edge.stretches) {
    scene->stretch =
        (AppStretch){.from = edge.box->content.from.paint,
                     .to = edge.box->content.to.paint,
                     .down = edge.down,
                     .amount = edge.amount,
                     .box = box,
                     .clip = node->clipped ? app_clip_intersect(box, node->clip) : box};
    return;
  }
  for (int i = 0; i < 2; i++) {
    Glow *g = &edge.end[i];
    AppGlow *light = &scene->glow[i];
    float along = fmaxf(0, fminf(g->along, 1)) - 0.5f;
    int strength = (int)(255 * g->strength);
    light->after = edge.box->content.to.paint;
    light->side = edge.down ? 2 * i : 3 - 2 * i;
    light->box = box;
    light->clip = node->clipped ? app_clip_intersect(box, node->clip) : box;
    light->depth = glow_depth(&box, &light->radius);
    light->reach = fminf(g->reach, 1) * fminf(height / width, 1);
    light->shift = width * along / 2;
    light->color = strength > 0
                       ? style_background_color(bars.dark ? 0x212121 : 0xf5f5f5,
                                                (unsigned)strength)
                       : 0;
    g->depth = light->depth * edge.scale;
  }
}

/* The end that contents move to with PIXELS: 0 or 1, or -1 if it shows nothing. A phone
 * without animations stretches nothing either. */
static int end_at(ScrollBox *box, int down, int pixels) {
  if (edge.scale <= 0 || !box || (edge.stretches && motion_scale <= 0)) {
    return -1;
  }
  ZxValue mode = rule("overScroll");
  int most = down ? box->max_y : box->max_x;
  if (zx_ui_key_is(mode, "never") || (most <= 0 && !zx_ui_key_is(mode, "always"))) {
    return -1;
  }
  if (edge.box != box || edge.down != down) {
    memset(edge.end, 0, sizeof edge.end);
    memset(edge.stretch, 0, sizeof edge.stretch);
    edge.amount = 0;
    edge.end[0].along = edge.end[1].along = 0.5f;
    edge.box = box;
    edge.down = down;
  }
  edge.shown = 1;
  return pixels > 0;
}

static float edge_length(void) {
  const Node *node = &zx_ui.bundle->node[edge.box->index];
  return edge.down ? node->h : node->w;
}

static int stretched(const ScrollBox *box, int down) {
  return edge.shown && edge.stretches && edge.box && edge.box == box &&
         edge.down == down && lives(edge.box);
}

static void release_ends(double time) {
  for (int i = 0; i < 2; i++) {
    ui_glow_release(&edge.end[i], time);
    ui_stretch_release(&edge.stretch[i], time);
  }
}

/* Contents that come back from an end first lose their stretch, FACTOR times as fast as
 * they would move. Returns the pixels of the way that this took. */
static int relax(int pixels, float factor) {
  Stretch *s = &edge.stretch[pixels < 0];
  if (!pixels || !stretched(pan.box, pan.axis == DOWN) || s->distance == 0) {
    return 0;
  }
  float length = edge_length(), part = (float)abs(pixels) * factor / length;
  int taken = (int)lroundf(-ui_stretch_pull(s, -part) * length / factor);
  return pixels < 0 ? -taken : taken;
}

/* A finger that holds contents at their end lets go with SPEED. They spring back from
 * there, unless they were flung away from it far enough. */
static int absorb(int speed) {
  int down = pan.axis == DOWN;
  if (!stretched(pan.box, down) ||
      ui_scroll_room(zx_ui.bundle, pan.box, down, speed > 0 ? 1 : -1)) {
    return 0;
  }
  int i = edge.stretch[0].distance == 0;
  Stretch *s = &edge.stretch[i];
  int outward = i ? speed : -speed;
  if (s->distance == 0 ||
      (outward < 0 &&
       abs(ui_glide_end(pan.density, GLIDE_FRICTION, 0, abs(speed), INT_MIN, INT_MAX,
                        0)) >= s->distance * edge_length() * pan.density)) {
    return 0;
  }
  ui_stretch_absorb(s, zx_frame_clock(), (float)outward);
  return 1;
}

/* A finger moves contents by PIXELS that have come to their end. */
static void pull(int pixels) {
  int down = pan.axis == DOWN;
  int end = end_at(pan.box, down, pixels);
  if (end < 0) {
    return;
  }
  const Node *node = box_node();
  double now = zx_frame_clock();
  pan.box->bar_until = bar_clock() + BAR_STAYS;
  if (edge.stretches) {
    ui_stretch_pull(&edge.stretch[end], (float)abs(pixels) / edge_length());
    ui_stretch_release(&edge.stretch[!end], now);
    return;
  }
  float along = down ? (float)(pan.at_x - node->x) / node->w
                     : (float)(pan.at_y - node->y) / node->h;
  ui_glow_pull(&edge.end[end], now, (float)abs(pixels) / edge_length(), along);
  ui_glow_release(&edge.end[!end], now);
}

/* Returns whether the light changes the picture. */
static int glow(double time) {
  if (!edge.shown) {
    return 0;
  }
  if (!edge.box || !lives(edge.box)) {
    edge.shown = 0;
    edge.box = NULL;
    return 0;
  }
  if (edge.stretches) {
    float length = edge_length() * edge.scale, before = edge.amount;
    int start = ui_stretch_move(&edge.stretch[0], time, length);
    edge.shown = ui_stretch_move(&edge.stretch[1], time, length) || start;
    edge.amount =
        ui_stretch_amount(&edge.stretch[0]) - ui_stretch_amount(&edge.stretch[1]);
    return edge.amount != before;
  }
  int first = ui_glow_move(&edge.end[0], time);
  edge.shown = ui_glow_move(&edge.end[1], time) || first;
  return 1;
}

void zx_ui_pan_reset(void) {
  edge.box = NULL;
  edge.shown = 0;
  pan.stopped |= pan.gliding;
  pan.held = pan.releasing = pan.gliding = pan.waiting = pan.untold = 0;
  pan.box = NULL;
}

void zx_ui_pan_dispose(void) {
  memset(&held, 0, sizeof held);
  zx_ui.press_finger = (AppFollow){0};
  zx_ui_pan_reset();
  while (moves) {
    Move *move = moves;
    moves = move->next;
    free(move);
  }
}

static int page_moves(void) {
  return zx_ui.scroll_max || zx_ui.dialogs.count || zx_ui.popovers.count;
}

int zx_ui_pan_dragging(void) {
  return pan.held && (pan.axis == ACROSS || pan.axis == DOWN || pan.axis == PULLS);
}

int zx_ui_pan_takes(int index, int vertical) {
  return ui_scroll_owner(zx_ui.bundle, index, vertical) || (vertical && page_moves());
}

static float friction(void);

/* The finger at X and Y moves something from here on. */
static void hold(int axis, ScrollBox *box, int x, int y) {
  pan.held = 1;
  pan.axis = axis;
  pan.box = box;
  if (pan.gliding || pan.stopped) {
    pan.gliding = pan.stopped = 0;
    zx_ui_redraw();
  }
  pan.sum_x = pan.sum_y = 0;
  pan.friction = box && !rule_set("scrollPaging") ? friction() : 0;
  zx_ui_respond(TOUCH_CANCEL, x, y);
  zx_ui_touch(TOUCH_CANCEL, x, y);
  pan.pulled = 0;
  if (axis != PULLS) {
    tell_now("drag", 0, 0);
  }
  if (box && lives(box)) {
    end_moves(box, NULL);
  }
}

int zx_ui_pan_touch(int x, int y) {
  zx_ui.press_finger = (AppFollow){0};
  int stretching = !pan.gliding && zx_ui.bundle && stretched(edge.box, edge.down);
  ScrollBox *box = stretching ? edge.box : pan.box;
  if ((!pan.gliding && !stretching) || !lives(box) ||
      (box && !ui_node_contains(zx_ui.bundle, box->index,
                                ui_pointer_hit(zx_ui.bundle, x, y)))) {
    /* The host clears the pan finger before dispatching this same press
     * to a control. Keep its display coordinates for a captured pager. */
    zx_ui.press_finger = (AppFollow){.gesture = pan.gesture,
                                     .finger = pan.finger_x,
                                     .density = display_density,
                                     .way = 1};
    return 0;
  }
  if (stretching) {
    pan.box = box;
    pan.axis = edge.down ? DOWN : ACROSS;
  }
  if (stretched(box, edge.down)) {
    ui_stretch_pull(&edge.stretch[0], 0);
    ui_stretch_pull(&edge.stretch[1], 0);
  }
  pan.waiting = 0;
  pan.page_cut = pan.gliding && pan.turning;
  zx_ui.pointer.x = pan.x = x;
  zx_ui.pointer.y = pan.y = y;
  pan.at_x = x;
  pan.at_y = y;
  zx_ui.pointer.valid = 1;
  hold(pan.axis, pan.box, x, y);
  return 1;
}

/* The direction in which the finger went farther, if something moves that way. */
static void choose(int dx, int dy) {
  if (zx_ui_responder_holds()) {
    pan.axis = TAKEN;
    return;
  }
  pan.sum_x += dx;
  pan.sum_y += dy;
  int hit = ui_pointer_hit(zx_ui.bundle, pan.x, pan.y);
  int down = abs(pan.sum_y) >= abs(pan.sum_x);
  for (int i = 0; i < 2; i++, down = !down) {
    if (i && abs(down ? pan.sum_y : pan.sum_x) < 8) {
      break;
    }
    ScrollBox *box = ui_scroll_owner(zx_ui.bundle, hit, down);
    if (box || (down && page_moves())) {
      if (box != pan.box) {
        pan.page_cut = pan.waiting = 0;
      }
      int pulls = down && box && pan.sum_y < 0 && box->y <= 0 &&
                  zx_ui.bundle->node[box->index].scroll_pulls;
      hold(pulls ? PULLS : down ? DOWN : ACROSS, box, pan.at_x - dx, pan.at_y - dy);
      return;
    }
  }
}

void zx_ui_pan(int dx, int dy) {
  if (!zx_ui.bundle) {
    return;
  }
  if (!pan.held) {
    pan.held = 1;
    pan.axis = UNDECIDED;
    pan.stopped |= pan.gliding;
    pan.gliding = 0;
    pan.sum_x = pan.sum_y = 0;
    pan.x = zx_ui.pointer.x;
    pan.y = zx_ui.pointer.y;
    pan.at_x = pan.x;
    pan.at_y = pan.y;
  }
  if (pan.axis == UNDECIDED && !zx_ui.dropdown.open) {
    choose(dx, dy);
  }
  if (!box_lives()) {
    pan.box = NULL;
    pan.axis = TAKEN;
  }
  pan.moved = 1;
  pan.at_x -= dx;
  pan.at_y -= dy;
  if (pan.axis == PULLS) {
    pan.pulled = pan.pulled > dy ? pan.pulled - dy : 0;
    tell_now("pull", 0, 0);
    return;
  }
  int down = pan.axis == DOWN;
  if (down || pan.axis == ACROSS) {
    int taken = relax(down ? dy : dx, 1);
    dy -= down ? taken : 0;
    dx -= down ? 0 : taken;
  }
  int pixels = down ? dy : dx, before = offset();
  /* The previous box may still owe a rest callback. Only a direction
   * claimed by this drag authorizes routing deltas directly to that box. */
  ScrollBox *target = down || pan.axis == ACROSS ? pan.box : NULL;
  zx_ui_draw_first = pan.gesture && target && target->slides;
  int handled = zx_ui_pan_by(down ? 0 : dx, pan.axis == ACROSS ? 0 : dy, target);
  if (zx_ui_draw_first == 2 && !pan.untold) {
    pan.untold = 2; /* The next frame draws, and the one after it tells. */
  }
  zx_ui_draw_first = 0;
  if (handled) {
    /* A wheel handler of the program does the scrolling. */
    pan.axis = TAKEN;
  } else if (pan.box && box_lives() && (down || pan.axis == ACROSS) &&
             way() * (offset() - before) != pixels &&
             !ui_scroll_mover(zx_ui.bundle, pan.box->index, down, pixels) &&
             !(down && page_moves())) {
    pull(pixels);
  }
}

/* Where a page turn starts from: the page that the last one, cut short, went to. */
static int page_start(int place, int speed) {
  return pan.page_cut && (double)speed * (pan.page_goal - place) > 0 ? pan.page_goal
                                                                     : place;
}

/* React Native cuts these off and rounds elsewhere. */
static int stop_place(ZxValue pixels) {
  return (int)(number(pixels, 0) * pan.density);
}

static int scaled(double pixels) {
  return (int)lround(pixels * pan.density);
}

static void turn_page(int place, int speed, int goal, int page) {
  int from = page_start(place, speed);
  double at = (double)from / page, target = (double)goal / page;
  int before = (int)floor(at), after = (int)ceil(at), current = (int)floor(at + 0.5);
  int wanted = (int)floor(target + 0.5);
  if (before == after) {
    after += speed > 0;
    before -= speed < 0;
  }
  if (speed > 0 && current < after && wanted > before) {
    current = after;
  } else if (speed < 0 && current > before && wanted < after) {
    current = before;
  }
  if (current * page == from && from == place) {
    return;
  }
  pan.page_goal = current * page;
  pan.gliding = pan.turning = pan.moved = 1;
  ui_glide_turn(&pan.curve, pan.now, place, pan.page_goal, page_time());
  double each = (double)((pan.page_goal - place) / PAGE_TIME) / pan.density;
  tell_now("glide", pan.axis == ACROSS ? each : 0, pan.axis == DOWN ? each : 0);
}

typedef struct {
  int below, above, first, last;
} Stops;

static void stop_near(Stops *s, int stop, int goal) {
  if (stop <= goal && stop > s->below) {
    s->below = stop;
  }
  if (stop >= goal && stop < s->above) {
    s->above = stop;
  }
}

/* Where an item starts so that it stands at the start, in the middle or at the end. */
static int aligned(int start, int size, int page, ZxValue align) {
  return zx_ui_key_is(align, "center") ? start - (page - size) / 2
         : zx_ui_key_is(align, "end")  ? start - (page - size)
                                       : start;
}

static Stops stops(int goal, int most, int page) {
  Stops s = {0, most, 0, most};
  ZxValue offsets = rule("snapOffsets"), align = rule("snapAlign");
  int interval = stop_place(rule("snapInterval"));
  int aligns = align.type == ZX_STRING;
  if (offsets.type == ZX_ARRAY && offsets.heap->length) {
    for (size_t i = 0; i < offsets.heap->length; i++) {
      int stop = stop_place(offsets.heap->items[i]);
      s.first = i ? s.first : stop;
      s.last = stop;
      stop_near(&s, stop, goal);
    }
  } else if (aligns && interval <= 0) {
    const Node *contents = box_node();
    contents = contents->nkids ? &zx_ui.bundle->node[contents->kids[0]] : contents;
    int least = most, last = 0;
    for (int i = 0; i < contents->nkids; i++) {
      const Node *item = &zx_ui.bundle->node[contents->kids[i]];
      int down = pan.axis == DOWN;
      int stop = aligned(scaled(down ? item->y - contents->y : item->x - contents->x),
                         scaled(down ? item->h : item->w), page, align);
      stop_near(&s, stop, goal);
      least = stop < least ? stop : least;
      last = stop > last ? stop : last;
    }
    s.below = s.below < least ? least : s.below;
    s.above = s.above > last ? last : s.above;
  } else {
    int size = interval > 0 ? interval : page;
    int below = (int)(floor((double)goal / size) * size);
    int above = (int)(ceil((double)goal / size) * size);
    if (aligns) {
      below = aligned(below, size, page, align);
      above = aligned(above, size, page, align);
      below = below < 0 ? 0 : below;
    }
    s.below = below;
    s.above = above > most ? most : above;
  }
  return s;
}

static int page_size(void) {
  const Node *node = box_node();
  const Style *style = &zx_ui.bundle->style[node->style_id];
  int border = (style->flags & STYLE_BORDER) ? style->border : 0;
  return scaled((pan.axis == DOWN ? node->h : node->w) - 2 * border);
}

static float friction(void) {
  double value = number(rule("glideFriction"), GLIDE_FRICTION);
  return value > 0 ? (float)value : GLIDE_FRICTION;
}

static void snap(int speed) {
  int place = scaled(offset()), page = page_size();
  int most = scaled(pan.axis == DOWN ? pan.box->max_y : pan.box->max_x);
  if (page <= 0) {
    return;
  }
  int goal = ui_glide_end(pan.density, friction(), page_start(place, speed), speed, 0,
                          most, page / 2);
  if (rule("snapInterval").type == ZX_VOID && rule("snapOffsets").type == ZX_VOID &&
      rule("snapAlign").type != ZX_STRING) {
    turn_page(place, speed, goal, page);
    return;
  }
  if (rule_set("snapOne")) {
    goal = place;
  }
  Stops s = stops(goal, most, page);
  ZxValue start = rule("snapStart"), end = rule("snapEnd");
  int free_start = start.type != ZX_VOID && !zx_truth(start);
  int free_end = end.type != ZX_VOID && !zx_truth(end);
  if (free_end && goal >= s.last) {
    goal = place >= s.last ? goal : s.last;
  } else if (free_start && goal <= s.first) {
    goal = place <= s.first ? goal : s.first;
  } else if (speed > 0) {
    speed += (s.above - goal) * 10;
    goal = s.above;
  } else if (speed < 0) {
    speed -= (goal - s.below) * 10;
    goal = s.below;
  } else {
    goal = abs(goal - s.below) < abs(s.above - goal) ? s.below : s.above;
  }
  goal = goal < 0 ? 0 : goal > most ? most : goal;
  if (goal == place && !speed) {
    return;
  }
  pan.gliding = pan.moved = 1;
  ui_glide_start(&pan.curve, pan.now, pan.density, friction(), place,
                 speed ? speed : goal - place, goal, goal,
                 goal == 0 || goal == most ? page / 2 : 0);
}

static void await_rest(void) {
  pan.waiting = 1;
  pan.looks = pan.moved = pan.settled = 0;
  pan.look_at = pan.now + LOOK_EVERY;
}

static void release_pan(double speed_x, double speed_y, double slowest,
                        double density) {
  int axis = pan.axis;
  /* Android delivers pointer-up after the final scroll and phase callbacks.
   * A refill in those callbacks must not hit-test the lifted finger. Keep
   * the coordinates for release handlers and leave captures alone. */
  if (zx_ui_pan_dragging() && zx_ui.pointer.down && !zx_ui.pointer.capture &&
      zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch")) {
    zx_ui.pointer.valid = 0;
  }
  pan.held = 0;
  release_ends(zx_frame_clock());
  if (pan.untold) {
    /* It hears of the last movement before the release. */
    pan.untold = 0;
    zx_ui_scroll_tell();
  }
  if (zx_ui.bundle && axis == PULLS && box_lives()) {
    tell_now("pulled", 0, 0);
    return;
  }
  if (!zx_ui.bundle || (axis != ACROSS && axis != DOWN) || !box_lives()) {
    return;
  }
  pan.density = density > 0 ? (float)density : 1;
  pan.turning = 0;
  /* The window has let the contents glide since then. */
  pan.now = pan.gesture ? pan.touched : zx_frame_clock();
  pan.gesture = 0;
  double each = way() / pan.density / 1000;
  tell_now("release", speed_x * each, speed_y * each);
  if (!box_lives()) {
    return;
  }
  int paging = rule_set("scrollPaging");
  /* A wait that still runs goes on and tells nothing twice. */
  if (!pan.waiting && pan.box &&
      (paging || box_node()->scroll_phase_event != EVENT_ENTRY)) {
    await_rest();
    tell_now("glide", speed_x * each, speed_y * each);
    if (!box_lives()) {
      pan.waiting = 0;
      return;
    }
  }
  int speed = (int)(axis == DOWN ? speed_y : speed_x);
  if (abs(speed) > slowest && !absorb(speed)) {
    if (paging) {
      snap(way() * speed);
    } else {
      if (pan.box &&
          !ui_scroll_room(zx_ui.bundle, pan.box, axis == DOWN, speed > 0 ? 1 : -1)) {
        /* At its end the contents around it glide instead. */
        ScrollBox *outer = ui_scroll_mover(zx_ui.bundle, pan.box->index, axis == DOWN,
                                           speed > 0 ? 1 : -1);
        if (!outer && !(axis == DOWN && page_moves())) {
          return;
        }
        pan.waiting = pan.waiting && outer == pan.box;
        pan.box = outer;
      }
      pan.gliding = 1;
      ui_glide_start(&pan.curve, pan.now, pan.density, friction(), scaled(offset()),
                     way() * speed, INT_MIN, INT_MAX, 0);
    }
  }
  pan.last = offset();
  pan.page_cut = 0;
  pan.fresh = pan.gliding;
}

void zx_ui_pan_end(double speed_x, double speed_y, double slowest, double density) {
  if (!pan.held) {
    return;
  }
  /* The host already knows the release velocity. Keep its gesture on scenes
   * rebuilt by the final scroll, release and glide callbacks until the real
   * curve takes over. A tap, page snap or transfer has no such continuation. */
  int down = pan.axis == DOWN;
  int speed = (int)(down ? speed_y : speed_x);
  if (pan.gesture && pan.friction > 0 && (down || pan.axis == ACROSS) &&
      abs(speed) > slowest && zx_ui.bundle && pan.box && box_lives() &&
      ui_scroll_room(zx_ui.bundle, pan.box, down, speed > 0 ? 1 : -1)) {
    pan.releasing = pan.gesture;
  }
  release_pan(speed_x, speed_y, slowest, density);
  pan.releasing = 0;
}

/* Moves the contents to where the curve is. */
static int glide(double time) {
  int running = ui_glide_move(&pan.curve, time);
  int place = (int)lround(pan.curve.place / (double)pan.density);
  int pixels = way() * (place - pan.last), taken = pan.turning ? 0 : relax(pixels, 4);
  if (taken) {
    /* The way that the stretch took comes again until none of it is left. */
    Stretch *s = &edge.stretch[pixels < 0];
    ui_stretch_release(s, time);
    if (taken != pixels) {
      memset(s, 0, sizeof *s);
    }
    pixels -= taken;
  }
  int wanted = pixels;
  pan.gliding = running;
  pan.last = place - way() * taken;
  if (pan.box) {
    pixels = ui_scroll_room(zx_ui.bundle, pan.box, pan.axis == DOWN, pixels);
  }
  int result = ZX_UI_UNCHANGED, fresh = pan.fresh;
  pan.fresh = 0;
  if (fresh && running && pixels == wanted && pan.box && pan.box->slides &&
      pan.box->x == pan.box->layout_x && pan.box->y == pan.box->layout_y &&
      zx_ui_scroll_first(pan.box, pan.axis == DOWN, offset() + pixels)) {
    pan.untold = pan.moved = 1;
    return ZX_UI_PIXELS;
  }
  if (pixels) {
    pan.moved = 1;
    result = zx_ui_scroll_target(pan.box ? pan.box->index : -1,
                                 pan.axis == DOWN ? 0 : pixels,
                                 pan.axis == DOWN ? pixels : 0, pan.x, pan.y, 0);
  }
  if (pixels != wanted && box_lives() && !pan.turning) {
    int end = end_at(pan.box, pan.axis == DOWN, wanted);
    if (end >= 0 && edge.stretches) {
      ui_stretch_absorb(&edge.stretch[end], time, fabsf(pan.curve.speed));
    } else if (end >= 0) {
      ui_glow_absorb(&edge.end[end], time, pan.curve.speed);
    }
  }
  if (pixels != wanted || (pixels && result == ZX_UI_UNCHANGED)) {
    pan.gliding = 0;
  }
  if (pan.turning && !pan.gliding) {
    pan.turning = 0;
    if (box_lives() && tell("rest", 0, 0)) {
      zx_ui_update();
      result = ZX_UI_CHANGED;
    }
  }
  return result;
}

static int look(double time) {
  pan.look_at = time + LOOK_EVERY;
  if (pan.moved) {
    pan.moved = pan.looks = 0;
    return ZX_UI_UNCHANGED;
  }
  if (++pan.looks >= LOOKS) {
    pan.waiting = 0;
    if (tell("rest", 0, 0)) {
      zx_ui_update();
      return ZX_UI_CHANGED;
    }
  } else if (!pan.settled && !pan.held && rule_set("scrollPaging")) {
    pan.settled = 1;
    snap(0);
    pan.last = offset();
  }
  return ZX_UI_UNCHANGED;
}

void zx_ui_pan_finger(int gesture, float x, float y) {
  pan.gesture = gesture;
  pan.finger_x = x;
  pan.finger_y = y;
}

void zx_ui_pan_seen(double time) {
  pan.touched = time;
  if (pan.gliding && time > pan.now && box_lives()) {
    zx_ui.frame_time = zx_ui.scene_time = pan.now = time;
    glide(time);
  }
}

enum { SLIDE_HZ = 60, MAX_SLIDE_FRAMES = 2 * SLIDE_HZ, AHEAD_SLIDES = 4 };

/* Keep a second of motion ahead of publication. A late layout has already
 * spent some of the curve, but an intervening touch can still stop it there.
 * Preserve those samples too, up to one extra second. */
static int slide_frames(double scene_time) {
  double elapsed = (zx_frame_clock() - scene_time) * SLIDE_HZ / 1000;
  if (elapsed < 1) {
    return SLIDE_HZ;
  }
  return SLIDE_HZ + (int)fmin(ceil(elapsed), MAX_SLIDE_FRAMES - SLIDE_HZ);
}

static AppSlide slide_of(const ScrollBox *box, const AppPose *pose, int count) {
  const Node *node = &zx_ui.bundle->node[box->index];
  AppClip port = layout_content_clip(zx_ui.bundle, box->index);
  /* Without round corners of its own it has those around it, which stay, too. */
  AppShape shape = !box->shape.kind && node->shape_count ? node->shape : box->shape;
  return (AppSlide){.from = box->content.from.paint,
                    .to = box->content.to.paint,
                    .port = node->clipped ? app_clip_intersect(port, node->clip) : port,
                    .shape = shape,
                    .clip = box->clips,
                    .clip_count = box->paint_clips,
                    .clip_x = node->x - box->layout_x,
                    .clip_y = node->y - box->layout_y,
                    .count = count,
                    .pose = pose};
}

/* From where CURVE is at the moment of the scene. The contents were at LAST in its
 * places, which they follow in the direction of WAY. Returns 0 if they stay. */
static int slide_on(AppSlide *slide, AppPose *pose, const ScrollBox *box, int down,
                    AppGlide glide) {
  if (!box->slides || box->x != box->layout_x || box->y != box->layout_y) {
    return 0;
  }
  int start = down ? box->y : box->x;
  int least = down ? box->ready_from : 0, most = down ? box->ready_to : box->max_x;
  int kept = 0;
  pose[0] = (AppPose){
      .time = zx_ui.scene_time, .transform = {1, 0, 0, 1, 0, 0}, .opacity = 1};
  int frames = slide_frames(pose[0].time);
  int direction = glide.way * ui_glide_direction(&glide.curve);
  int axis = down ? 5 : 4;
  for (int i = 1, running = 1; i <= frames && running; i++) {
    pose[i] = pose[0];
    pose[i].time += i * 1000.0 / SLIDE_HZ;
    if (pose[i].time < glide.curve.since) {
      continue;
    }
    running = ui_glide_move(&glide.curve, pose[i].time);
    int shift = app_glide_shift(&glide, start, least, most);
    pose[i].transform[axis] = (float)shift;
    if (pose[i].transform[axis] != pose[i - 1].transform[axis]) {
      kept = i;
    }
    /* Once a one-way motion reaches the last painted row, every later
     * sample would be clamped to the same place until the next capture. */
    if ((direction > 0 && shift == start - most) ||
        (direction < 0 && shift == start - least)) {
      break;
    }
  }
  *slide = slide_of(box, pose, kept + 1);
  /* A released glide still has a mounted interval and an absolute origin.
   * Only a nonzero gesture lets the renderer follow a finger. */
  slide->follow =
      (AppFollow){.down = down, .offset = start, .least = least, .most = most};
  return kept > 0;
}

/* The contents go with the finger, and may glide on from there. */
static int slide_held(AppSlide *slide, AppPose *pose) {
  const ScrollBox *box = pan.box;
  int down = pan.axis == DOWN;
  int gesture = pan.held ? pan.gesture : pan.releasing;
  if (!gesture || !box->slides || box->x != box->layout_x || box->y != box->layout_y ||
      edge.shown) {
    return 0;
  }
  pose[0] = (AppPose){
      .time = zx_ui.scene_time, .transform = {1, 0, 0, 1, 0, 0}, .opacity = 1};
  *slide = slide_of(box, pose, 1);
  slide->follow = (AppFollow){.gesture = gesture,
                              .down = down,
                              .finger = down ? pan.finger_y : pan.finger_x,
                              .density = display_density,
                              .offset = offset(),
                              .least = down ? box->ready_from : 0,
                              .most = down ? box->ready_to : box->max_x,
                              .way = way(),
                              .friction = pan.friction};
  return 1;
}

/* A pager has one mounted neighbour on each side. While held the host
 * already has the latest finger, including moves still queued for the UI.
 * On release publish the whole cubic snap with the same fixed viewport. */
static int page_slide(AppSlide *slide, AppPose *pose) {
  const PageGesture *page = &zx_ui.page;
  if (!page->active || !page->tracking) {
    return 0;
  }
  int index = ui_capture_find(zx_ui.bundle, zx_ui.pointer.capture);
  if (index < 0) {
    return 0;
  }
  const Node *node = &zx_ui.bundle->node[index];
  const ScrollBox *box = node->scroll;
  if (!box || !box->slides || !node->swipe_threshold) {
    return 0;
  }
  pose[0] = (AppPose){
      .time = zx_ui.scene_time, .transform = {1, 0, 0, 1, 0, 0}, .opacity = 1};
  int frames = 0;
  if (page->snapping) {
    pose[0].time = page->started;
    /* Linear interpolation of the cubic has error at most 6*distance /
     * (8*frames^2). Keep it within half a layout pixel on phone widths. */
    double distance = fabs((double)page->from - page->to);
    frames = (int)fmin(MAX_SLIDE_FRAMES, ceil(sqrt(1.5 * distance)));
    for (int i = 1; i <= frames; i++) {
      double t = (double)i / frames, k = 1 - t;
      pose[i] = pose[0];
      pose[i].time += t * page->duration;
      pose[i].transform[4] = (float)((page->from - page->to) * (1 - k * k * k));
    }
  }
  *slide = slide_of(box, pose, frames + 1);
  slide->follow = page->follow;
  slide->follow.least = -node->w;
  slide->follow.most = node->w;
  slide->follow.offset = box->layout_x;
  if (page->snapping) {
    slide->follow.gesture = 0;
  }
  return 1;
}

int zx_ui_pan_ahead(const AppSlide **slides) {
  static AppSlide slide[AHEAD_SLIDES];
  static AppPose pose[AHEAD_SLIDES][MAX_SLIDE_FRAMES + 1];
  int count = 0;
  *slides = slide;
  if ((pan.held || pan.releasing) && (pan.axis == DOWN || pan.axis == ACROSS) &&
      pan.box && lives(pan.box)) {
    count += slide_held(slide, pose[0]);
  }
  if (pan.gliding && pan.box && lives(pan.box)) {
    AppGlide glide = {pan.curve, pan.density, pan.last, way()};
    if (slide_on(slide, pose[0], pan.box, pan.axis == DOWN, glide)) {
      if (ui_glide_direction(&glide.curve)) {
        slide->glide = glide;
      }
      count++;
    }
  }
  count += page_slide(&slide[count], pose[count]);
  for (const Move *move = moves; move && count < AHEAD_SLIDES; move = move->next) {
    if (move->started && lives(move->box) && !(pan.gliding && move->box == pan.box)) {
      AppGlide glide = {move->curve, move->density,
                        move->down ? move->box->y : move->box->x, 1};
      count += slide_on(&slide[count], pose[count], move->box, move->down, glide);
    }
  }
  return count;
}

int zx_ui_pan_frame(double time) {
  int result = ZX_UI_UNCHANGED;
  pan.now = time;
  if (!box_lives()) {
    zx_ui_pan_reset();
  }
  int lit = glow(time), untold = pan.untold == 1;
  pan.untold -= pan.untold > 0;
  if (pan.gliding) {
    result = glide(time);
  }
  if (untold && zx_ui.bundle) {
    int told = zx_ui_scroll_tell();
    result = told == ZX_UI_UNCHANGED ? result : told;
  }
  if (moves) {
    int moved = run_moves(time);
    result = moved == ZX_UI_UNCHANGED ? result : moved;
  }
  if (pan.waiting && time >= pan.look_at && box_lives()) {
    int looked = look(time);
    result = looked == ZX_UI_UNCHANGED ? result : looked;
  }
  int stopped = pan.stopped;
  pan.stopped = 0;
  if ((lit || stopped) && result == ZX_UI_UNCHANGED && zx_ui.bundle) {
    zx_ui_redraw();
    return ZX_UI_PIXELS;
  }
  return result;
}
