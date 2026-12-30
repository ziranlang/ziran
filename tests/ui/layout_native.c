#include "../../src/zx/ui/internal.h"
#include "../../src/accessibility.h"
#include "../../src/ui/svg.h"
#include "../../src/platform/x11/appearance.h"
#include "../../src/ui/tree.h"
#include "../../src/platform/x11/svg.h"
#include "../../src/platform/x11/images.h"
#include "../../src/zx/runtime.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int idle_calls;

static void idle(void) {
  idle_calls++;
}

static Node *find(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

static unsigned flags(const char *id) {
  assert(a11y_build(zx_ui.bundle) == 0);
  for (int i = 0; i < a11y_count(); i++) {
    const A11yNode *node = a11y_node(i);
    if (node->id_attr && !strcmp(node->id_attr, id)) {
      return node->flags;
    }
  }
  assert(!"missing accessibility node");
  return 0;
}

static void click(const char *id) {
  Node *node = find(id);
  int x = node->x + 5, y = node->y + node->h / 2;
  assert(y < zx_ui.bundle->scene.h);
  zx_ui_pointer_down(x, y, "mouse");
  zx_ui_pointer_tap(x, y);
  zx_ui_update();
}

static int focused(const char *id) {
  int index = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  return index >= 0 && find(id) == &zx_ui.bundle->node[index];
}

/* The last command that paints COLOR, as a rectangle or as a button. */
static int painted(unsigned long color) {
  const App *scene = &zx_ui.bundle->scene;
  int found = -1;
  for (int i = 0; i < scene->npaint; i++) {
    const AppPaint *paint = &scene->paint[i];
    if ((paint->kind == PaintRect && scene->rect[paint->index].color == color) ||
        (paint->kind == PaintButton && scene->button[paint->index].color == color)) {
      found = i;
    }
  }
  assert(found >= 0);
  return found;
}

static int pressed(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
    if (zx_ui.bundle->scene.button[i].arg == index) {
      return i;
    }
  }
  assert(!"missing hit surface");
  return -1;
}

/* Where the letters of the painted TEXT stand. */
static int text_baseline(const char *text) {
  const App *scene = &zx_ui.bundle->scene;
  for (int i = 0; i < scene->ntext; i++) {
    const AppText *t = &scene->text[i];
    if (t->text && !strcmp(t->text, text)) {
      return t->y +
             platform_font_metrics(t->font, t->size, t->weight, t->italic).baseline;
    }
  }
  assert(!"missing text");
  return 0;
}

/* The same for the label that a button draws in its middle. */
static int label_baseline(int index) {
  const AppButton *button = &zx_ui.bundle->scene.button[index];
  assert(button->label && !strcmp(button->label, "Pressline"));
  int height =
      platform_text_height(button->font, button->size, button->weight, button->italic);
  return button->y + (button->h - height) / 2 +
         platform_font_metrics(button->font, button->size, button->weight,
                               button->italic)
             .baseline;
}

static int move(const char *id, const char *transform, double opacity) {
  ZxRuntime *r = zx_ui.runtime;
  ZxValue keys[] = {zx_utf8(r, "transform"), zx_utf8(r, "opacity")};
  ZxValue values[] = {zx_utf8(r, transform), zx_number(opacity)};
  return zx_ui_transform_frame(ui_node_find(zx_ui.bundle, id),
                               zx_object(r, keys, values, 2));
}

/* A frame that moves or fades an element paints what a new layout would. */
static void check_moving(void) {
  static AppPaint paint[MAX_PAINT];
  App *scene = &zx_ui.bundle->scene;
  assert(move("moving", "scale(0.5)", 0.5) == ZX_FRAME_IDLE);
  assert(move("moving", "translate(50%, 3px) scale(0.75) rotate(10deg)", 0.25) ==
         ZX_FRAME_PAINT);
  int count = scene->npaint;
  memcpy(paint, scene->paint, (size_t)count * sizeof *paint);
  float matrix[6];
  memcpy(matrix, find("moving")->transform, sizeof matrix);
  zx_ui_update_frame(zx_frame_clock(), 0);
  assert(scene->npaint == count);
  for (int i = 0; i < count; i++) {
    assert(scene->paint[i].kind == paint[i].kind);
    assert(scene->paint[i].index == paint[i].index);
    assert(!memcmp(scene->paint[i].transform, paint[i].transform,
                   sizeof paint[i].transform));
  }
  assert(!memcmp(matrix, find("moving")->transform, sizeof matrix));

  /* Hits follow the moved element, and pointer styles keep its place. */
  assert(move("moving", "translate(200px, 0.5px)", 0.25) == ZX_FRAME_PAINT);
  Node *moved = find("moved");
  int x = moved->x + 20, y = moved->y + 20;
  assert(ui_node_pointer_hit(zx_ui.bundle, ui_node_find(zx_ui.bundle, "moving"),
                             x + 200, y) == ui_node_find(zx_ui.bundle, "moved"));
  assert(ui_node_pointer_hit(zx_ui.bundle, ui_node_find(zx_ui.bundle, "moving"), x, y) <
         0);
  memcpy(matrix, find("moving")->transform, sizeof matrix);
  zx_ui_pointer_down(x + 200, y, "mouse");
  assert(!memcmp(matrix, find("moving")->transform, sizeof matrix));
  zx_ui_pointer_tap(x + 200, y);

  /* Without a transform or without fading, the scene has other commands. */
  assert(move("moving", "translate(200px, 0.5px)", 1) == ZX_FRAME_LAYOUT);
  zx_ui_update_frame(zx_frame_clock(), 0);
  assert(move("moving", "none", 1) == ZX_FRAME_LAYOUT);
  zx_ui_update();
  assert(find("moving")->transformed && find("moving")->transform[0] == 0.5f);
}

static int theme_face(void *state, cairo_t *cr, int w, int h, AppAppearance appearance,
                      unsigned long *text) {
  (void)state, (void)cr, (void)w, (void)h;
  if (text && appearance.kind == AppNativePrimaryButton) {
    *text = 0xabcdef;
  }
  return 1;
}

/* The pictures of an animation. The last one is larger. */
static unsigned char picture_bytes[8 + 6 * 6 * 4];
static int pictures;

static int picture_load(void *data, int id, const unsigned char **bytes, size_t *length,
                        const char **mime, int *edge) {
  (void)data;
  int side = id - pictures < 3 ? 4 : 6;
  picture_bytes[0] = picture_bytes[4] = (unsigned char)side;
  *bytes = picture_bytes;
  *length = 8 + (size_t)side * side * 4;
  *mime = "image/x-ziran-rgba";
  *edge = 0;
  return 1;
}

static ZxValue picture(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  assert(count == 1);
  int step = args[0].number < 3 ? (int)args[0].number : 3;
  ZxValue keys[] = {zx_utf8(r, "__ziranImage"), zx_utf8(r, "mime")};
  ZxValue values[] = {zx_number(pictures + step), zx_utf8(r, "image/x-ziran-rgba")};
  return zx_object(r, keys, values, 2);
}

static void check_retained_measurements(Bundle *b) {
  UiBounds cache = {0};
  int count = b->nnode;
  Node first = b->node[0], second = b->node[1];
  b->nnode = 2;
  b->node[0] = (Node){.parent = -1, .nsem = 1, .x = 10, .w = 50};
  b->node[0].sem[0] = (SemAttr){.key = SEM_ID, .type = SEM_STRING, .str = "a"};
  b->node[1] = b->node[0];
  b->node[1].sem[0].str = "b";
  b->node[1].x = 80;
  UiBox box;
  assert(!ui_bounds_commit(&cache, b, 0) && cache.indexed_nodes == 2);
  assert(ui_bounds_read(&cache, "a", &box) && box.x == 10);
  Node old = b->node[0];
  b->node[0].x = 20;
  ui_bounds_replace_node(&cache, &old, &b->node[0]);
  assert(cache.indexed_nodes == 2 && ui_bounds_commit(&cache, b, 0));
  assert(ui_bounds_read(&cache, "a", &box) && box.x == 20);
  assert(!ui_bounds_commit(&cache, b, 0));
  b->node[0].sem[0].str = "b";
  ui_bounds_replace_node(&cache, &old, &b->node[0]);
  assert(!cache.indexed_nodes && ui_bounds_commit(&cache, b, 0));
  assert(!cache.indexed_nodes && !ui_bounds_read(&cache, "a", &box));
  assert(ui_bounds_read(&cache, "b", &box) && box.x == 80);
  assert(ui_bounds_commit(&cache, b, 0) && !cache.indexed_nodes);
  ui_bounds_begin(&cache, 0);
  b->node[0] = old;
  assert(!ui_bounds_commit(&cache, b, 0) && cache.indexed_nodes == 2);
  ui_bounds_begin(&cache, 0);
  assert(!cache.indexed_nodes);
  ui_bounds_dispose(&cache);
  b->node[0] = first;
  b->node[1] = second;
  b->nnode = count;
}

/* A border of the page's own replaces the frame that the default padding of a text
 * field includes. What is left is a browser's 1px 2px, and a 30px field with no
 * border then fits the 36px row around it. */
static void check_field_insets(void) {
  const Node *row = find("field-row"), *bare = find("field-bare");
  const Style *style = &zx_ui.bundle->style[bare->style_id];
  assert((style->flags & STYLE_PADDING) && style->padding[0] == 1 &&
         style->padding[1] == 2 && style->padding[2] == 1 && style->padding[3] == 2);
  assert(row->h == 38 && bare->h == 32 && bare->y == row->y + 3);
  assert(find("field-framed")->h == 34);
  /* The sides without a border of the page's own keep the default frame. */
  style = &zx_ui.bundle->style[find("field-underlined")->style_id];
  assert(style->padding[0] == 4 && style->padding[1] == 4 && style->padding[2] == 1 &&
         style->padding[3] == 4);
  const Node *check = find("field-check");
  assert(!(zx_ui.bundle->style[check->style_id].flags & STYLE_PADDING));
  assert(check->w == 20 && check->h == 20);
}

/* A field keeps its place while it is empty, hinted or filled, and a checkbox while
 * it is checked. What is out of the flow gives no baseline. */
static void check_field_baselines(void) {
  const int baseline = text_baseline("Fieldline");
  const Node *empty = find("base-empty"), *filled = find("base-filled");
  const Node *hint = find("base-hint"), *off = find("base-off"), *on = find("base-on");
  assert(text_baseline("Filled") == baseline && text_baseline("Hint") == baseline);
  assert(empty->y == filled->y && hint->y == filled->y);
  assert(off->y + off->h == baseline && on->y == off->y);
  assert(text_baseline("Badged") == baseline && text_baseline("Badge") < baseline);
  /* The group stands at the bottom, where the lines of the row start. */
  const Node *row = find("base-reverse"), *large = find("reverse-large");
  assert(text_baseline("Reverse") == text_baseline("Reversed"));
  assert(large->y + large->h == row->y + row->h);
}

/* Whether a rectangle of COLOR, with a border of EDGE when it has one, is the face of
 * the checkbox ID: 13px square, 4px from the left and 3px from the top of its hit box,
 * which moves with it. */
static int face_of(const char *id, unsigned long color, int border,
                   unsigned long edge) {
  const App *scene = &zx_ui.bundle->scene;
  const AppButton *hit = &scene->button[pressed(id)];
  assert(hit->w == 20 && hit->h == 20);
  for (int i = 0; i < scene->nrect; i++) {
    const AppRect *r = &scene->rect[i];
    if (r->x == hit->x + 4 && r->y == hit->y + 3 && r->w == 13 && r->h == 13 &&
        r->radius == 2 && r->color == color && r->border == border &&
        (!border || r->border_color == edge)) {
      return 1;
    }
  }
  return 0;
}

/* Checkboxes the page leaves unstyled have the face of Chrome: a gray edge, then the
 * accent color, Chrome's blue unless accent-color names one, under a white mark of
 * two turned strokes. One with a border of the page's own keeps it. */
static void check_choice_faces(void) {
  const App *scene = &zx_ui.bundle->scene;
  assert(face_of("base-off", 0xffffff, 1, 0x767676));
  assert(face_of("base-on", 0x0075ff, 0, 0));
  assert(face_of("base-accent", 0x228833, 0, 0));
  const int on = (int)(find("base-on") - zx_ui.bundle->node) + 1;
  int strokes = 0;
  for (int i = 0; i < scene->npaint; i++) {
    const AppPaint *p = &scene->paint[i];
    if (p->kind == PaintTransformBegin && p->index == on) {
      const AppPaint *inner = &scene->paint[i + 1];
      assert(inner->kind == PaintRect && scene->rect[inner->index].color == 0xffffff);
      assert(scene->paint[i + 2].kind == PaintTransformEnd);
      assert(fabsf(p->transform[0]) > .7f && fabsf(p->transform[0]) < .71f);
      strokes++;
    }
  }
  assert(strokes == 2);
  const AppButton *framed = &scene->button[pressed("field-check")];
  assert(!face_of("field-check", 0xffffff, 1, 0x767676));
  int kept = 0;
  for (int i = 0; i < scene->nrect; i++) {
    const AppRect *r = &scene->rect[i];
    kept |= r->x == framed->x && r->y == framed->y && r->w == 20 && r->h == 20;
  }
  assert(kept);
}

static int bottom_of(const char *id) {
  const Node *node = find(id);
  return node->y + node->h;
}

/* A box of boxes has the baseline of its first item, as in Chromium. */
static void check_nested_baselines(void) {
  Bundle *b = zx_ui.bundle;
  const int baseline = text_baseline("Nestline");
  assert(bottom_of("nested-icon") == baseline);
  assert(text_baseline("Firstsmall") == baseline);
  assert(text_baseline("Aligned") == baseline);
  assert(text_baseline("Upper") == baseline && text_baseline("Lower") > baseline);
  assert(bottom_of("nested-column") == baseline);
  assert(text_baseline("Topmost") == baseline && text_baseline("Bottom") > baseline);
  assert(bottom_of("nested-grid") == baseline);
  assert(text_baseline("Scrolls") == baseline);
  /* Scrolling moves the text and leaves the box in its place. */
  ScrollBox *scroll = find("nested-scroll")->scroll;
  const int place = find("nested-scroll")->y;
  assert(scroll && scroll->max_y > 12);
  scroll->y = 12;
  bundle_layout_all(b);
  assert(find("nested-scroll")->y == place &&
         text_baseline("Scrolls") == baseline - 12);
  scroll->y = 0;
  bundle_layout_all(b);
  /* A kept box still has its baseline. */
  Node *row = find("base-nested");
  int end = (int)(find("nested-scroll") - b->node) + 1;
  for (; end < b->nnode && b->node[end].parent >= row - b->node; end++) {
  }
  for (int i = row->nkids; i--;) {
    b->node[row->kids[i]].retained_end = i + 1 < row->nkids ? row->kids[i + 1] : end;
  }
  bundle_layout_all(b);
  bundle_layout_all(b);
  assert(b->node[row->kids[1]].layout_cache && bottom_of("nested-icon") == baseline);
  assert(text_baseline("Firstsmall") == baseline);
  for (int i = 0; i < row->nkids; i++) {
    Node *kid = &b->node[row->kids[i]];
    bundle_layout_cache_free(kid->layout_cache);
    kid->layout_cache = NULL;
    kid->retained_end = 0;
  }
  bundle_layout_all(b);
}

/* Grid items start and end on the rounded edges of their tracks, so the last one stops
 * at the content box: two columns of 43.5 pixels and a gap of 13 give 0..44 and
 * 57..100, and two of 49.5 leave a box 99 wide nothing to scroll. */
static void check_grid_edges(void) {
  const Node *grid = find("grid-edges"), *a = find("grid-edge-a");
  const Node *b = find("grid-edge-b");
  assert(grid->w == 100 && a->x == grid->x && a->w == 44);
  assert(b->x == a->x + 44 + 13 && b->x + b->w == grid->x + grid->w);
  const ScrollBox *spill = find("grid-spill")->scroll;
  assert(spill && !spill->max_x);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc(size);
  assert(fread(bytes, 1, size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  pictures = zx_image_provider(&runtime, picture_load, NULL, NULL) + 1;
  zx_register_native(&runtime, "layout.picture", picture);
  x11_images_prepare();
  x11_svg_prepare();
  zx_start(&runtime);
  x11_appearance_host(theme_face, NULL);
  zx_ui_open(&runtime);
  check_retained_measurements(zx_ui.bundle);
  check_field_insets();
  check_field_baselines();
  check_choice_faces();
  check_nested_baselines();
  check_grid_edges();

  /* A button painted entirely by its child needs no extra line of text. */
  Node *icon_button = find("icon-button");
  assert(icon_button->w == 48 && icon_button->h == 48 && find("icon-box")->w == 28);
  assert(!zx_ui.bundle->scene.button[pressed("icon-button")].label);
  assert(find("child-button")->w == 68 && find("child-button")->h == 25);
  assert(!strcmp(zx_ui.bundle->scene.button[pressed("box-button")].label, "OK"));
  Style *icon_style = &zx_ui.bundle->style[icon_button->style_id];
  int icon_lines = zx_ui.bundle->nlines;
  icon_style->display = STYLE_DISPLAY_NONE;
  bundle_layout_all(zx_ui.bundle);
  assert(zx_ui.bundle->nlines == icon_lines);
  icon_style->display = STYLE_DISPLAY_FLEX;
  bundle_layout_all(zx_ui.bundle);
  /* A cached row may use nonadjacent slots after a rebind. The final
   * child's style still participates in the layout check. */
  Node *row = find("kept-row"), *legend = find("kept-legend");
  int legend_slot = legend->style_id;
  row->retained_end = (int)(legend - zx_ui.bundle->node) + 1;
  bundle_layout_all(zx_ui.bundle);
  assert(row->layout_cache && legend->h == 16);
  bundle_layout_all(zx_ui.bundle);
  assert(legend->h == 16);
  legend->style_id = find("kept-title")->style_id;
  bundle_layout_all(zx_ui.bundle);
  assert(legend->h == 20);
  legend->style_id = legend_slot;
  bundle_layout_all(zx_ui.bundle);
  assert(legend->h == 16);
  bundle_layout_cache_free(row->layout_cache);
  row->layout_cache = NULL;
  row->retained_end = 0;
  /* No paint depends on the parent color. Revealing an inherited color
   * halfway through must resume the original transition on its timeline. */
  Style *icon_child = &zx_ui.bundle->style[find("icon-box")->style_id];
  double start_motion = zx_frame_clock();
  assert(!zx_ui_motion_pending());
  icon_style->color = 0xffffff;
  zx_ui_motion_refresh(start_motion);
  assert(!zx_ui_motion_pending());
  icon_child->flags &= ~(unsigned)STYLE_COLOR;
  icon_style->color = 0xffffff;
  zx_ui_motion_refresh(start_motion + 500);
  assert(zx_ui_motion_pending());
  assert(icon_style->color != 0 && icon_style->color != 0xffffff);
  assert(zx_ui_motion_sample(start_motion + 1000));
  assert(icon_style->color == 0xffffff && !zx_ui_motion_pending());
  icon_child->flags |= STYLE_COLOR;
  icon_style->outline = 2;
  icon_style->outline_css.set |= 2;
  icon_style->color = 0;
  zx_ui_motion_refresh(start_motion + 1100);
  assert(zx_ui_motion_pending());
  assert(zx_ui_motion_sample(start_motion + 2200));
  /* A previously static binding can gain a transition later. It must start
   * at the last edited color, even after a second unchanged retained pass. */
  css_add_text(".transition-later { transition: color 1s linear }");
  Style transition = *icon_style;
  icon_style->motion = NULL;
  zx_ui_motion_refresh(start_motion + 2300);
  icon_style->color = 0x334455;
  zx_ui_motion_invalidate((int)(icon_button - zx_ui.bundle->node));
  zx_ui_motion_apply_edits(start_motion + 2400);
  zx_ui_motion_apply_edits(start_motion + 2500);
  *icon_style = transition;
  zx_ui_motion_restyle(start_motion + 2600);
  assert(icon_style->color == 0x334455 && zx_ui_motion_pending());
  int icon_index = (int)(icon_button - zx_ui.bundle->node);
  assert(zx_ui_motion_restore_needed(icon_index));
  *icon_style = transition;
  zx_ui_motion_apply_edits(start_motion + 3100);
  assert(icon_style->color != 0x334455 && icon_style->color != transition.color);
  assert(zx_ui_motion_sample(start_motion + 3700));
  assert(icon_style->color == transition.color && !zx_ui_motion_pending());
  zx_ui_motion_apply_edits(start_motion + 3710);
  assert(!zx_ui_motion_restore_needed(icon_index));
  zx_ui_motion_apply_edits(start_motion + 3720);
  /* Hiding an ancestor retires the child's timeline. It must not resume
   * against a stale sample when the subtree is shown again. */
  int parent_index = icon_button->parent;
  Style *parent_style = &zx_ui.bundle->style[zx_ui.bundle->node[parent_index].style_id];
  Style visible = *parent_style;
  icon_style->color = 0x112233;
  zx_ui_motion_restyle(start_motion + 3800);
  assert(zx_ui_motion_pending());
  parent_style->flags |= STYLE_DISPLAY;
  parent_style->display = STYLE_DISPLAY_NONE;
  zx_ui_motion_invalidate(parent_index);
  zx_ui_motion_apply_edits(start_motion + 3900);
  assert(!zx_ui_motion_pending());
  *parent_style = visible;
  *icon_style = transition;
  zx_ui_motion_invalidate(parent_index);
  zx_ui_motion_apply_edits(start_motion + 4000);
  assert(!zx_ui_motion_pending() && icon_style->color == transition.color);
  /* Removing a leaf with an active transition must drop its pending
   * sample. Its next appearance starts fresh, with a new transition base. */
  int child_index = (int)(find("icon-box") - zx_ui.bundle->node);
  Style original_child = *icon_child;
  icon_child->motion = transition.motion;
  icon_child->color = 0xabcdef;
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4100);
  assert(zx_ui_motion_pending());
  icon_child->flags |= STYLE_DISPLAY;
  icon_child->display = STYLE_DISPLAY_NONE;
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4200);
  assert(!zx_ui_motion_pending() && !zx_ui_motion_sample(start_motion + 4250));
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4300);
  *icon_child = original_child;
  icon_child->motion = transition.motion;
  icon_child->color = 0xabcdef;
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4400);
  assert(!zx_ui_motion_pending() && icon_child->color == 0xabcdef);
  icon_child->color = original_child.color;
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4500);
  assert(zx_ui_motion_pending() && icon_child->color == 0xabcdef);
  *icon_child = original_child;
  zx_ui_motion_invalidate(child_index);
  zx_ui_motion_apply_edits(start_motion + 4600);
  assert(!zx_ui_motion_pending());
  icon_style->outline = 0;
  icon_style->outline_css.set &= ~2;
  Node *stage = find("stage"), *empty = find("empty");
  assert(empty->w == 120 && empty->h == 60);
  assert(find("icon")->w == 16 && find("icon")->h == 16);
  Node *step = find("step"), *number = find("step-number");
  assert(number->w > 0 && number->h > 32 && number->h < 48); /* Letters of size 32. */
  assert(abs(number->x + number->w / 2 - (step->x + 24)) <= 1);
  assert(find("kept-row")->y == find("kept-title")->y + 26);
  assert(find("kept-legend")->y == find("kept-row")->y + 10);
  assert(find("second-percent")->h == 20);
  assert(find("remaining-space")->y == find("second-percent")->y + 44);
  assert(find("remaining-space")->h == 68);
  assert(find("stretch-margin")->h == 60);
  assert(find("stretch-percent")->h == 30);
  assert(find("stretch-max")->h == 36);
  assert(find("stretch-min")->h == 84);
  assert(find("stretch-auto")->h == 14);
  assert(find("stretch-self")->h == 20);
  /* Items on the baseline share the baseline of their first line of text. A box
   * without text puts the bottom of its border there, a button its label. */
  int baseline = text_baseline("Highline");
  Node *base_row = find("base-row"), *base_box = find("base-box");
  Node *base_button = find("base-button");
  assert(find("base-large")->y >= base_row->y && base_button->y >= base_row->y);
  assert(text_baseline("Lowline") == baseline && text_baseline("Padline") == baseline);
  assert(base_box->h == 16 && base_box->y + base_box->h == baseline);
  assert(label_baseline(pressed("base-button")) == baseline);
  assert(base_row->h >= base_box->y + base_box->h + 3 - base_row->y);
  assert(base_row->h >= base_button->y + base_button->h - base_row->y);
  assert(base_row->h >= find("base-large")->h);
  /* align-self: baseline joins the items of a row that aligns at the start. */
  assert(text_baseline("Selfsmall") == text_baseline("Selflarge"));
  assert(find("self-large")->y == find("self-row")->y);
  assert(find("self-top")->y == find("self-row")->y + 2);
  /* Stretching rows one and three must preserve paint for rows two and four. */
  assert(find("wrap-short")->h == 64);
  int middle = 0, last = 0;
  int image = -1, text = -1;
  for (int i = 0; i < zx_ui.bundle->scene.npaint; i++) {
    const AppPaint *paint = &zx_ui.bundle->scene.paint[i];
    if (paint->kind == PaintText) {
      assert(paint->index >= 0 && paint->index < zx_ui.bundle->scene.ntext);
      const char *caption = zx_ui.bundle->scene.text[paint->index].text;
      middle += !strcmp(caption, "MiddleCaption");
      last += !strcmp(caption, "FinalCaption");
    }
    if (paint->kind == PaintImage && zx_ui.bundle->scene.image[paint->index].svg &&
        zx_ui.bundle->scene.image[paint->index].x == step->x &&
        zx_ui.bundle->scene.image[paint->index].y == step->y) {
      image = i;
    } else if (paint->kind == PaintText &&
               !strcmp(zx_ui.bundle->scene.text[paint->index].text, "4")) {
      text = i;
    }
  }
  assert(image >= 0 && text > image);
  assert(middle == 1 && last == 1);

  /* b and strong are bolder than the text around them, before the page's own rules. */
  const Style *styles = zx_ui.bundle->style;
  assert(styles[find("bold")->style_id].weight == 70);
  assert(styles[find("bolder")->style_id].weight == 90);
  assert(styles[find("light")->style_id].weight == 40);

  Node *positioned = find("positioned");
  assert(positioned->x == stage->x + 20 && positioned->y == stage->y + 80);
  assert(positioned->w == 120 && positioned->h == 40);
  assert(!strstr(stage->text, "Positioned"));

  Node *frame = find("frame"), *cover = find("cover");
  assert(cover->x == frame->x && cover->y == frame->y);
  assert(cover->w == frame->w && cover->h == frame->h && cover->h == 100);

  /* A row is as tall as its items' margin boxes. */
  Node *margin_row = find("margin-row"), *margined = find("margined");
  assert(margin_row->h == 36 && margined->y == margin_row->y + 8);

  /* One horizontal inset leaves an automatic width at the content's width. */
  Node *inset_frame = find("inset-frame"), *one_inset = find("one-inset");
  assert(one_inset->w == 30 && one_inset->x == inset_frame->x + 200 - 10 - 30);

  /* Only stretching fills a column. Positioned siblings stack in tree order. */
  Node *column = find("column"), *pair = find("pair");
  assert(pair->w == 50 && pair->x == column->x + 75);
  assert(find("starts")->x == column->x && find("fills")->w == 200);
  assert(painted(0x010203) < painted(0x040506));
  assert(painted(0x040506) < painted(0x0a0b0c));
  assert(painted(0x0a0b0c) < painted(0x070809));
  assert(pressed("behind") < pressed("pair") && pressed("pair") < pressed("raised"));

  check_moving();

  Node *label = find("agree-label");
  assert(label->w > 0 && label->h > 0);
  assert(!(flags("agree") & A11Y_CHECKED));
  int x = label->x + label->w / 2, y = label->y + label->h / 2;
  zx_ui_pointer_down(x, y, "mouse");
  zx_ui_pointer_tap(x, y);
  assert(flags("agree") & A11Y_CHECKED);
  /* A click on its label focuses the checkbox, as the mouse does: without a ring. */
  zx_ui_update();
  const int agree = (int)(find("agree") - zx_ui.bundle->node);
  assert(focused("agree") && !zx_ui.dialogs.keyboard);
  assert((zx_ui.pointer.state[agree] & CSS_FOCUS) &&
         !(zx_ui.pointer.state[agree] & CSS_FOCUS_VISIBLE));

  Node *name = find("name");
  for (int i = 0; i < 12 && zx_ui_input_node() != name; i++) {
    zx_ui_key(0xff09, "");
    name = find("name");
  }
  assert(zx_ui_input_node() == name);
  assert(zx_ui.editor.anchor == 0 && zx_ui.editor.cursor == strlen("Ada"));

  zx_ui_key(0xff1b, "");
  zx_ui_update();
  assert(strstr(find("escapes")->text, "Escapes 1"));

  assert(find("grow")->h == 80 && find("short")->h == 18);
  Node *cell_a = find("cell-a"), *cell_b = find("cell-b");
  assert(cell_a->y == cell_b->y && cell_b->x > cell_a->x);
  assert(zx_ui.bundle->style[find("rows")->style_id].display ==
         STYLE_DISPLAY_TABLE_HEADER_GROUP);
  Node *scroller = find("scroller");
  assert(find("heading")->y == scroller->y);
  assert(zx_ui_scroll_element_by(&runtime, "scroller", 60));
  zx_ui_update();
  scroller = find("scroller");
  Node *heading = find("heading");
  assert(heading->y == scroller->y && heading->h == 20);
  int heading_paint = -1, row_paint = -1;
  for (int i = 0; i < zx_ui.bundle->scene.npaint; i++) {
    const AppPaint *paint = &zx_ui.bundle->scene.paint[i];
    if (paint->kind != PaintText) {
      continue;
    }
    const char *text = zx_ui.bundle->scene.text[paint->index].text;
    if (!strcmp(text, "Today")) {
      heading_paint = i;
    } else if (!strcmp(text, "Row 10")) {
      row_paint = i;
    }
  }
  assert(heading_paint > row_paint && row_paint >= 0);
  const Bundle *b = zx_ui.bundle;
  assert(b->style[find("styled")->style_id].letter_spacing == 3);
  assert(b->style[find("styled")->style_id].word_spacing == 9);
  assert(zx_ui_document_style(0)->box_sizing == BOX_SIZING_BORDER);
  assert(zx_ui_document_style(1)->box_sizing == BOX_SIZING_CONTENT);
  assert(find("box-content")->w == 124 && find("box-content")->h == 64);
  assert(find("box-border")->w == 100 && find("box-border")->h == 40);
  assert(find("box-inherit")->w == 100 && find("box-inherit")->h == 40);
  assert(find("box-button")->w == 80 && find("box-button")->h == 36);
  assert(find("box-flex")->w == 104 && find("box-flex")->h == 54);
  const Style *art_style = &b->style[find("art")->style_id];
  assert(art_style->border_collapse == 1);
  assert(art_style->background_image &&
         !strcmp(art_style->background_image, "/art.png"));
  Node *filled = find("filled");
  const SvgImage *filled_svg = NULL;
  for (int i = 0; i < b->scene.nimage; i++) {
    if (b->scene.image[i].svg && b->scene.image[i].x == filled->x &&
        b->scene.image[i].y == filled->y) {
      filled_svg = b->scene.image[i].svg;
    }
  }
  assert(filled_svg && filled_svg->count == 2);
  assert(filled_svg->paths[0].fill == 0xff112233u);
  assert(filled_svg->paths[1].fill == 0xff445566u);
  zx_ui_activate((int)(find("unstyle") - zx_ui.bundle->node));
  zx_ui_update();
  assert(zx_ui.bundle->style[find("styled")->style_id].letter_spacing == 0);
  assert(zx_ui.bundle->style[find("styled")->style_id].word_spacing == 0);
  assert(zx_ui_document_style(0)->box_sizing == BOX_SIZING_CONTENT);
  (void)b;
  Node *wrap = find("wrap");
  assert(wrap->w > 0 && !(flags("wrapped") & A11Y_CHECKED));
  zx_ui_pointer_down(wrap->x + wrap->w / 2, wrap->y + wrap->h / 2, "mouse");
  zx_ui_pointer_tap(wrap->x + wrap->w / 2, wrap->y + wrap->h / 2);
  assert(flags("wrapped") & A11Y_CHECKED);
  zx_ui_update();
  int before = atoi(strstr(find("inside")->text, " ") + 1);
  Node *inside = find("inside");
  zx_ui_pointer_down(inside->x + 2, inside->y + 2, "mouse");
  zx_ui_pointer_tap(inside->x + 2, inside->y + 2);
  zx_ui_update();
  assert(atoi(strstr(find("inside")->text, " ") + 1) == before);
  int corner_x = zx_ui.bundle->scene.w - 2, corner_y = zx_ui.bundle->scene.h - 2;
  zx_ui_pointer_down(corner_x, corner_y, "mouse");
  zx_ui_pointer_tap(corner_x, corner_y);
  zx_ui_update();
  assert(atoi(strstr(find("inside")->text, " ") + 1) == before + 1);

  Node *nick = find("nick");
  assert(!strcmp(select_string(nick, SEM_VALUE), "Mira"));
  zx_ui_input_focus((int)(nick - zx_ui.bundle->node));
  zx_ui_input_insert("!");
  zx_ui_update();
  assert(!strcmp(select_string(find("nick"), SEM_VALUE), "Mira!"));
  assert(!strcmp(zx_ui.editor.value, "Mira!"));

  Node *note = find("note");
  assert(!strcmp(select_string(note, SEM_VALUE), "Draft"));
  zx_ui_input_focus((int)(note - zx_ui.bundle->node));
  zx_ui_text_selection(zx_utf8(&runtime, "Draft two"), 9, 9);
  zx_ui_input_focus(-1);
  zx_ui_update();
  assert(!strcmp(select_string(find("note"), SEM_VALUE), "Draft two"));

  zx_ui_activate((int)(find("send") - zx_ui.bundle->node));
  assert(zx_ui_form_submission() == 0);
  assert(strstr(find("submits")->text, "Submits 0"));
  assert(zx_ui_input_node() == find("email"));
  zx_ui_input_insert("incomplete");
  zx_ui_key(0xff0d, "");
  assert(strstr(find("submits")->text, "Submits 0"));
  assert(zx_ui_input_node() == find("email"));
  zx_ui_text_selection(zx_utf8(&runtime, "test@ziran.run"), 14, 14);
  zx_ui_key(0xff0d, "");
  assert(strstr(find("submits")->text, "Submits 1"));
  assert(zx_ui_form_submission() == 1);

  assert(zx_ui_autofill("name", zx_utf8(&runtime, "Filled name")));
  assert(!strcmp(select_string(find("name"), SEM_VALUE), "Filled name"));
  assert(!zx_ui_autofill("send", zx_utf8(&runtime, "not editable")));
  assert(!zx_ui_autofill("missing-field", zx_utf8(&runtime, "stale")));

  /* A click focuses the nearest element that can have the focus. */
  click("terminal");
  assert(focused("terminal"));
  zx_ui_key('l', "l");
  zx_ui_key(0xffe1, "");
  zx_ui_key(0xffe5, "");
  zx_ui_key(0xfe51, "");
  zx_ui_key('/', "");
  zx_ui_key('/', "\x1f");
  zx_ui_update();
  assert(!strcmp(find("typed")->text, "l Shift CapsLock Dead / / "));
  Node *terminal = find("terminal");
  zx_ui_pointer_move(terminal->x + 5, terminal->y + 5);
  assert(zx_ui_wheel_delta(7, 9, 1));
  zx_ui_update();
  assert(!strcmp(find("wheeled")->text, "7 9 false"));
  click("area-field");
  assert(zx_ui_input_node() == find("area-field"));
  click("area-row");
  assert(!zx_ui_input_node() && focused("area-row"));
  zx_ui_key('n', "n");
  zx_ui_update();
  assert(!strcmp(find("row-typed")->text, "n "));
  /* A label on several lines, or in a child, has the color of the theme's face. */
  zx_ui_update();
  int lines = 0;
  for (int i = 0; i < zx_ui.bundle->scene.ntext; i++) {
    lines += zx_ui.bundle->scene.text[i].color == 0xabcdef;
    assert(zx_ui.bundle->scene.text[i].color != 0x112233);
  }
  assert(lines >= 3);

  /* A touch is measured in the box under it, in that box's own pixels, until it
   * lifts. */
  Node *touched = find("touched");
  int left = touched->x + 2 * 20, top = touched->y + 2 * 10;
  zx_ui_pointer_down(left + 8, top + 10, "touch");
  assert(!strcmp(find("touch")->text, "at 4 5"));
  zx_ui_pointer_move(left + 120, top + 14);
  assert(!strcmp(find("touch")->text, "at 60 7"));
  zx_ui_pointer_up(left - 12, top + 16, 0);
  assert(!strcmp(find("touch")->text, "at -6 8"));

  /* An element learns its place in its parent once, whatever moves around it. */
  assert(!strcmp(find("place")->text, "1: 7 5 60 20"));
  ScrollBox *scrolled = find("scrolled")->scroll;
  assert(scrolled && scrolled->max_y > 10);
  scrolled->y = 10;
  zx_ui_update();
  zx_ui_update();
  assert(!strcmp(find("place")->text, "1: 7 5 60 20"));
  Node *widen = find("widen");
  zx_ui_click(widen->x + widen->w / 2, widen->y + widen->h / 2);
  assert(!strcmp(find("place")->text, "2: 7 5 90 20"));

  /* Insets in an open dialog count from the dialog. */
  Node *open = find("open-dialog");
  zx_ui_click(open->x + open->w / 2, open->y + open->h / 2);
  Node *head = find("dialog-head"), *corner = find("dialog-corner");
  assert(head->w == 260 && corner->x == head->x && corner->y == head->y);

  /* The next picture of an animation needs a layout only when its size differs. */
  assert(zx_ui_frame(1000) == ZX_UI_CHANGED);
  assert(find("animated")->h == 20 && find("animated")->image.natural_w == 4);
  assert(zx_ui_frame(1016) == ZX_UI_PIXELS);
  assert(zx_ui_frame(1032) == ZX_UI_PIXELS);
  assert(zx_ui_frame(1048) == ZX_UI_CHANGED);
  assert(find("animated")->image.natural_w == 6);
  assert(zx_ui_frame(1064) == ZX_UI_UNCHANGED);

  /* Put the heap inside the optional collection window. The first frame
   * of a smooth scroll has no displacement yet, but it is not idle. */
  zx_collect(&runtime);
  size_t early = runtime.next_collection_bytes - runtime.next_collection_bytes / 6;
  assert(early > 0);
  runtime.allocation_bytes = early;
  zx_ui_idle = idle;
  zx_ui.pointer_at = 0; /* Begin the synthetic frame clock without recent input. */
  scrolled = find("scrolled")->scroll;
  zx_ui_pan_move(scrolled, 1, scrolled->y ? 0 : 10);
  zx_ui_frame(1080);
  assert(zx_ui_panning() && runtime.allocation_bytes >= early);
  zx_ui_frame(1380);
  assert(!zx_ui_panning() && runtime.allocation_bytes >= early);
  zx_ui_frame(1396);
  assert(runtime.allocation_bytes < early);

  /* A combined tap updates the release time even after a long press.
   * Both a queued frame timestamp and a new tap postpone idle collection. */
  zx_ui.pointer_at = 0;
  zx_ui_pointer_tap(-1, -1);
  assert(zx_ui.pointer_at > 0);
  zx_ui.pointer_at = 1400;
  early = runtime.next_collection_bytes - runtime.next_collection_bytes / 6;
  runtime.allocation_bytes = early;
  zx_ui_frame(1399);
  zx_ui_frame(1416);
  zx_ui_frame(1649);
  assert(runtime.allocation_bytes >= early);
  zx_ui.pointer_at = 1649;
  zx_ui_frame(1650);
  assert(runtime.allocation_bytes >= early);
  zx_ui_frame(1899);
  assert(runtime.allocation_bytes < early && !idle_calls);
  zx_ui_frame(1915);
  assert(idle_calls == 1);
  zx_ui_idle = NULL;

  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("PASS layout: images, SVG title and text, positioned and stretched boxes, "
       "stacking order, "
       "labels, Tab selection, document keys, outside clicks, style elements, sticky "
       "headings, table display, uncontrolled fields, field sizing, touch positions, "
       "places in the parent, animated pictures and field insets");
}
