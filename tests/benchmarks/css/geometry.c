/* Used geometry from CSS through the native scene, without a window or a font. */
#include "platform/gpu/raster.h"
#include "ui/css/css.h"
#include "ui/layout/internal.h"
#include "ui/tree.h"
#include "ui/masks.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Bundle bundle;

void bundle_fatal(const char *fmt, ...) {
  fputs(fmt, stderr);
  abort();
}

/* These fixtures contain no text, font declarations or ch measurements. */
void css_font_family(Style *style, const char *value) {
  (void)style;
  (void)value;
  abort();
}

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  (void)text;
  abort();
}

static void reference_inheritance(void) {
  CssNode parent = {
      .tag = "div",
      .inline_style = "transform-box:content-box;clip-path:inset(10% 25%) content-box"};
  Style base, child;
  css_compute(&parent, &base);
  parent.computed = &base;
  CssNode node = {.tag = "div", .parent = &parent};
  css_compute(&node, &child);
  assert(child.transform_box == CSS_BOX_VIEW && child.clip_path.kind == CSS_CLIP_NONE);
  node.inline_style = "transform-box:inherit;clip-path:inherit";
  css_compute(&node, &child);
  assert(child.transform_box == CSS_BOX_CONTENT &&
         child.clip_path.box == CSS_BOX_CONTENT &&
         child.clip_path.kind == CSS_CLIP_INSET);
  AppClip rect;
  Node box = {.x = 10, .y = 20, .w = 200, .h = 100};
  assert(ui_node_clip_rect(&box, &child, &rect));
  assert(rect.x == 60 && rect.y == 30 && rect.w == 100 && rect.h == 80);
  css_reset();
}

static void reference_nested_hits(Bundle *b) {
  /* Visible overflow extends past the parent. A translated ancestor makes
   * window coordinates outside the child box land inside it locally. */
  Node *parent = &b->node[0];
  *parent = (Node){.parent = -1, .w = 10, .h = 10, .transform = {1, 0, 0, 1, 100, 40}};
  b->node[1] = (Node){.parent = 0, .style_id = 1, .x = 20, .y = 30, .w = 8, .h = 6};
  assert(ui_node_box_hit(b, 1, 20, 30));
  assert(!ui_node_box_hit(b, 1, 28, 30));
  parent->transformed = 1;
  assert(!ui_node_box_hit(b, 1, 20, 30));
  assert(ui_node_box_hit(b, 1, 120, 70));
  assert(ui_node_box_hit(b, 1, 127, 75));
  assert(!ui_node_box_hit(b, 1, 128, 75));
  double x, y;
  assert(ui_node_hit_point(b, 1, 128, 75, &x, &y) && x == 28.5 && y == 35.5);
  css_apply_inline("clip-path:inset(0)", &b->style[0]);
  assert(!ui_node_box_hit(b, 1, 120, 70));
  css_reset();
}

int main(int argc, char **argv) {
  reference_inheritance();
  clock_t draw = 0, hit_time = 0;
  static unsigned char hits[240][320];
  int check_rows = !getenv("CSS_GEOMETRY_TIMING");
  Bundle *b = &bundle;
  reference_nested_hits(b);
  char error[256] = {0};
  GpuRaster *raster = gpu_raster_create(error, sizeof error);
  assert(raster);
  b->scene.w = 320;
  b->scene.h = 240;
  for (int i = 1; i < argc; i += 2) {
    AppClip expected;
    AppClip outer;
    int cx, cy, radius, corner;
    assert(i + 1 < argc &&
           sscanf(argv[i + 1], "%d %d %d %d %d %d %d %d %d %d %d %d", &expected.x,
                  &expected.y, &expected.w, &expected.h, &cx, &cy, &radius, &outer.x,
                  &outer.y, &outer.w, &outer.h, &corner) == 12);
    double arcs[8];
    if (corner < 0) {
      const char *spec = strchr(argv[i + 1], ':');
      assert(spec &&
             sscanf(spec + 1, "%lf %lf %lf %lf %lf %lf %lf %lf", &arcs[0], &arcs[1],
                    &arcs[2], &arcs[3], &arcs[4], &arcs[5], &arcs[6], &arcs[7]) == 8);
    }
    app_clear_paint(&b->scene);
    Style *s = &b->style[0];
    *s = (Style){0};
    css_apply_inline(argv[i], s);
    Node *n = &b->node[0];
    *n = (Node){.parent = -1,
                .x = 20,
                .y = 30,
                .w = layout_resolve_width(s, 400, 0, layout_box_edges_x(s, 0, 1)),
                .h = layout_resolve_height(s, layout_box_edges_y(s, 0, 1))};
    LayoutMark from = layout_scene_mark(b);
    int reserve = ui_layout_transform_reserve(b, 0);
    if (reserve) {
      layout_paint(b, PaintTransformBegin, 0);
    }
    layout_add_rect(b, n->x, n->y, n->w, n->h, 0xff0000, 0, 0, 0);
    ui_layout_clip_path(b, 0, reserve, b->scene.npaint, from);
    ui_layout_transform(b, 0, reserve ? 0 : -1, from);
    AppRect *r = &b->scene.rect[0];
    AppClip bounds = {r->x, r->y, r->w, r->h};
    const AppPaint *paint = &b->scene.paint[n->transformed ? 1 : 0];
    if (paint->clipped) {
      bounds = app_clip_intersect(bounds, paint->clip);
    }
    if (n->transformed) {
      assert(b->scene.npaint == 3 && b->scene.paint[0].kind == PaintTransformBegin &&
             b->scene.paint[2].kind == PaintTransformEnd);
      bounds = app_transform_extent(b->scene.paint[0].transform, bounds, 0);
    } else {
      assert(r->x == n->x && r->y == n->y);
    }
    /* An outer mask on the transform group intersects the local corner mask. */
    int overlap = corner == -2;
    if (overlap) {
      assert(n->transformed);
      AppPaint *group = &b->scene.paint[0];
      group->shape_count = n->outer_shape_count = 1;
      group->shape = n->outer_shape = (AppShape){.kind = APP_SHAPE_ROUND,
                                                 .x = outer.x + 2,
                                                 .y = outer.y,
                                                 .w = outer.w,
                                                 .h = outer.h,
                                                 .radius = 18};
    }
    GpuScene *scene = gpu_scene_capture(&b->scene, NULL, error, sizeof error);
    clock_t start = clock();
    assert(scene && gpu_raster_draw(raster, scene, 1) == 1);
    draw += clock() - start;
    int w, h, errors = 0;
    const uint32_t *pixels = gpu_raster_pixels(raster, &w, &h);
    assert(pixels && w == 320 && h == 240);
    start = clock();
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        hits[y][x] = ui_node_box_hit(b, 0, x, y);
      }
    }
    hit_time += clock() - start;
    for (int y = 0; y < h; y++) {
      int row_x = 0, row_w = 0;
      int check_row = check_rows && corner < 0 && !n->transformed;
      if (check_row) {
        ui_shape_row(&n->shape, y, 0, w, &row_x, &row_w);
      }
      for (int x = 0; x < w; x++) {
        int inside = x >= expected.x && x < expected.x + expected.w &&
                     y >= expected.y && y < expected.y + expected.h;
        unsigned red = inside ? 255 : 0;
        if (inside && corner < 0) {
          /* Each quarter ellipse starts at the two tangents. Use its implicit
           * equation for hits and the gradient in screen pixels for coverage. */
          for (int k = 0; k < 4; k++) {
            double rx = arcs[2 * k], ry = arcs[2 * k + 1];
            double u = x + 0.5 - outer.x, v = y + 0.5 - outer.y;
            if (k == 1 || k == 2) {
              u = outer.w - u;
            }
            if (k >= 2) {
              v = outer.h - v;
            }
            if (u >= rx || v >= ry) {
              continue;
            }
            double a = 1 - u / rx, b0 = 1 - v / ry;
            double length = hypot(a, b0);
            inside = inside && length <= 1;
            double distance = (length - 1) * length / hypot(a / rx, b0 / ry);
            red = (unsigned)fmin(red, round(255 * fmax(0, 0.5 - distance)));
          }
        } else if (inside && corner) {
          /* Nearest point on the rectangle connecting the four arc centers. */
          double px = x + 0.5, py = y + 0.5;
          double ax = fmin(outer.x + outer.w - corner, fmax(outer.x + corner, px));
          double ay = fmin(outer.y + outer.h - corner, fmax(outer.y + corner, py));
          double distance = hypot(px - ax, py - ay);
          inside = distance <= corner;
          red = (unsigned)round(255 * fmin(1, fmax(0, corner + 0.5 - distance)));
        } else if (inside && radius) {
          int dx = 2 * (x - cx) + 1, dy = 2 * (y - cy) + 1;
          inside = dx * dx + dy * dy <= 4 * radius * radius;
          /* Signed distance in screen pixels gives one pixel of edge smoothing. */
          double coverage = radius + 0.5 - hypot(dx, dy) * 0.5;
          red = (unsigned)round(255 * fmin(1, fmax(0, coverage)));
        }
        if (overlap) {
          double dx =
              fmax(0, fabs(x + .5 - outer.x - 2 - outer.w * .5) - (outer.w * .5 - 18));
          double dy =
              fmax(0, fabs(y + .5 - outer.y - outer.h * .5) - (outer.h * .5 - 18));
          inside = inside && dx * dx + dy * dy <= 18 * 18;
          red = (unsigned)fmin(red, round(255 * fmax(0, 18.5 - hypot(dx, dy))));
        }
        if (check_row) {
          errors += (x >= row_x && x < row_x + row_w) != inside;
        }
        int hit = hits[y][x];
        uint32_t pixel = pixels[y * w + x], want = 0xff000000u | (red << 16);
        if (check_rows && !errors && (hit != inside || pixel != want)) {
          fprintf(stderr, "Scene %d at (%d,%d) hit %d/%d pixel %08x/%08x\n",
                  (i + 1) / 2, x, y, hit, inside, pixel, want);
        }
        errors += hit != inside;
        errors += pixel != want;
      }
    }
    gpu_scene_destroy(scene);
    printf("%d %d %d %d %d\n", bounds.x, bounds.y, bounds.w, bounds.h, errors);
    css_reset();
  }
  if (!check_rows) {
    printf("%.6f %.6f\n", 1000.0 * draw / CLOCKS_PER_SEC,
           1000.0 * hit_time / CLOCKS_PER_SEC);
  }
  gpu_raster_destroy(raster);
  return 0;
}
