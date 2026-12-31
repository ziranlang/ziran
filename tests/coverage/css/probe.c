#include "../../../src/app.h"
#include "../../../src/ui/css/border.h"
#include "../../../src/ui/css/font.h"
#include "../../../src/ui/css/supports.h"
#include "../../../src/ui/css/outline.h"
#include "../../../src/ui/css/motion.h"
#include "../../../src/ui/css/css.h"
#include "../../../src/ui/css/gradient.h"
#include "../../../src/ui/css/grid.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* This host uses the same bounded stack registry as the live ZX UI. */
static int font_count = 1, font_lengths[BUNDLE_MAX_FONTSTACKS];
static char font_stacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];

void css_font_family(Style *style, const char *value) {
  int index = css_font_stack_register(value, &font_count, font_lengths, font_stacks);
  if (!index) {
    exit(2);
  }
  style->font = index;
  style->flags |= STYLE_FONT;
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) {
    return 2;
  }
  if (argc == 4 && !strcmp(argv[1], "grammar")) {
    int valid;
    char *owner = argv[3];
    if (!strcmp(owner, "@rule")) {
      CssAtRule rule;
      valid = css_at_rule_parse(argv[2], &rule);
    } else if (*owner == '@') {
      char *name = strchr(owner, '/');
      if (!name) {
        return 2;
      }
      *name++ = 0;
      valid = css_descriptor_matches(owner + 1, name, argv[2]);
    } else {
      valid = css_value_matches(argv[2], owner);
    }
    printf("{\"valid\":%d}\n", valid);
    return 0;
  }
  Style style = {0};
  if (!strcmp(argv[1], "inline")) {
    css_apply_inline(argv[2], &style);
  } else {
    Style parent_style = {0}, origin_style = {0};
    CssNode parent = {.tag = "main", .id = "parent", .classes = "container"};
    unsigned state = 0;
    if (!strcmp(argv[1], "hover")) {
      state = CSS_ENABLED | CSS_HOVER;
    }
    if (!strcmp(argv[1], "active")) {
      state = CSS_ENABLED | CSS_ACTIVE;
    }
    if (!strcmp(argv[1], "focused")) {
      state = CSS_ENABLED | CSS_FOCUS | CSS_FOCUS_VISIBLE;
    }
    if (!strcmp(argv[1], "disabled")) {
      state = CSS_DISABLED | CSS_HOVER;
    }
    if (!strcmp(argv[1], "within")) {
      parent.state = CSS_FOCUS_WITHIN;
    }
    int backdrop = !strcmp(argv[1], "backdrop");
    int hint = !strcmp(argv[1], "placeholder");
    CssNode node = {.tag = backdrop ? "dialog"
                           : hint   ? "input"
                                    : "div",
                    .id = "target",
                    .classes = "card selected",
                    .parent = &parent,
                    .state = state,
                    .inline_style = argc == 4 ? argv[3] : NULL};
    /* Structural pseudo-classes see the target as an only child unless a
     * case asks for a middle position among three siblings. */
    node.child_index = 0;
    node.child_count = 1;
    parent.first_child = &node;
    parent.child_index = 0;
    parent.child_count = 1;
    if (!strcmp(argv[1], "middle")) {
      node.child_index = 1;
      node.child_count = 3;
      parent.child_count = 3;
    }
    CssAttribute parent_attributes[] = {{"lang", "de-Latn-DE"}, {"dir", "rtl"}};
    CssNode siblings[2] = {{.tag = "div",
                            .id = "first",
                            .classes = "first",
                            .parent = &parent,
                            .child_index = 0,
                            .child_count = 5,
                            .type_index = 0,
                            .type_count = 3},
                           {.tag = "span",
                            .id = "second",
                            .classes = "second",
                            .parent = &parent,
                            .child_index = 1,
                            .child_count = 5,
                            .type_index = 0,
                            .type_count = 1}};
    siblings[1].previous_sibling = &siblings[0];
    node.type_count = 1;
    if (!strncmp(argv[1], "tree", 4)) {
      parent.attributes = parent_attributes;
      parent.attribute_count = 2;
      node.child_index = 2;
      node.child_count = 5;
      node.type_index = 1;
      node.type_count = 3;
      node.previous_sibling = &siblings[1];
      if (!strcmp(argv[1], "tree-first")) {
        node = siblings[0];
        node.id = "target";
      } else if (!strcmp(argv[1], "tree-last")) {
        node.child_index = 4;
        node.type_index = 2;
      } else if (!strcmp(argv[1], "tree-single-type")) {
        node.tag = "section";
        node.type_index = 0;
        node.type_count = 1;
      }
    }
    if (!strcmp(argv[1], "root")) {
      node.parent = NULL;
    }
    if (!strcmp(argv[1], "enabled")) {
      node.state = CSS_ENABLED;
    }
    if (!strcmp(argv[1], "checked")) {
      node.state = CSS_CHECKED;
    }
    if (!strcmp(argv[1], "indeterminate")) {
      node.state = CSS_INDETERMINATE;
    }
    css_add_text(argv[2]);
    css_viewport(!strcmp(argv[1], "narrow") ? 360 : 1000, 760);
    css_compute(&parent, &parent_style);
    parent.computed = &parent_style;
    if (backdrop || hint) {
      css_compute(&node, &origin_style);
      node.computed = &origin_style;
      node.pseudo_element = hint ? "placeholder" : "backdrop";
    }
    css_compute(&node, &style);
    if (!strcmp(argv[1], "tree-cache")) {
      siblings[0].classes = "changed";
      css_compute(&node, &style);
    }
    if (!strcmp(argv[1], "tree-state-cache")) {
      siblings[0].state = CSS_HOVER;
      css_compute(&node, &style);
    }
    if (!strcmp(argv[1], "tree-ancestor-cache")) {
      parent.state = CSS_HOVER;
      css_compute(&node, &style);
    }
    if (!strcmp(argv[1], "tree-type-cache")) {
      node.type_count = 2;
      css_compute(&node, &style);
    }
  }
  CssGradientPaint image_paint;
  unsigned long image_color = 0;
  if (style.background_gradient &&
      css_gradient_prepare(style.background_gradient, 100, 100, &image_paint)) {
    image_color = css_gradient_sample(&image_paint, 50, 50);
  }
  printf("{\"font_families\":[");
  for (int i = 0; i < font_lengths[style.font]; i++) {
    if (i) {
      putchar(',');
    }
    putchar('"');
    for (const unsigned char *p = (const unsigned char *)font_stacks[style.font][i]; *p;
         p++) {
      if (*p == '"' || *p == '\\') {
        putchar('\\');
      }
      if (*p < 32) {
        printf("\\u%04x", *p);
      } else {
        putchar(*p);
      }
    }
    putchar('"');
  }
  printf("],");
  static const char *const display_names[] = {"", "block", "flex", "none", "grid"};
  printf("\"grid_columns\":%u,\"grid_rows\":%u,\"auto_columns\":%u,\"auto_rows\":%u,"
         "\"grid_flow\":%u,"
         "\"grid_column_lines\":[%d,%d],\"grid_row_lines\":[%d,%d],"
         "\"grid_justify_items\":%u,\"grid_justify_self\":%u,\"grid_align_self\":%u,"
         "\"grid_row_gap\":%d,\"grid_column_gap\":%d,\"grid_order\":%d,",
         style.grid_columns ? style.grid_columns->count : 0,
         style.grid_rows ? style.grid_rows->count : 0,
         style.grid_auto_columns ? style.grid_auto_columns->count : 0,
         style.grid_auto_rows ? style.grid_auto_rows->count : 0, style.grid_flow,
         style.grid_column[0], style.grid_column[1], style.grid_row[0],
         style.grid_row[1], style.justify_items, style.justify_self, style.align_self,
         style.row_gap, style.column_gap, style.order);
  printf("\"gradient\":%s,\"gradient_color\":%lu,",
         style.background_gradient ? "true" : "false", image_color);
  AppRect box = {.w = 100,
                 .h = 80,
                 .color = (style.flags & STYLE_BG) ? style.bg : STYLE_TRANSPARENT,
                 .background_gradient = style.background_gradient};
  css_border_prepare(&style, box.w, box.h,
                     (style.flags & STYLE_COLOR) ? style.color : 0, &box.css_box);
  /* Keep enough precision to catch a one-ULP error in circle normalization. */
  CssBorderPaint small;
  css_border_prepare(&style, 28, 28, 0, &small);
  printf("\"small_box_radius\":%.9g,", small.radius[0]);
  const CssBackgroundPaint *bp = &box.css_box.background;
  printf("\"bg_origin\":[%g,%g],\"bg_area\":[%g,%g],\"bg_size\":[%g,%g],\"bg_offset\":["
         "%g,%g],\"bg_repeat\":[%u,%u],\"bg_clip\":[%g,%g,%g,%g],",
         bp->origin[0], bp->origin[1], bp->area[0], bp->area[1], bp->size[0],
         bp->size[1], bp->offset[0], bp->offset[1], bp->repeat[0], bp->repeat[1],
         bp->clip[0], bp->clip[1], bp->clip[2], bp->clip[3]);
  printf("\"corner_shapes\":[%g,%g,%g,%g],", box.css_box.shape[0], box.css_box.shape[1],
         box.css_box.shape[2], box.css_box.shape[3]);
  printf("\"corner_pixels\":[");
  for (int c = 0; c < 4; c++) {
    static const int samples[] = {0, 7, 12};
    for (int k = 0; k < 3; k++) {
      int x = c == 0 || c == 3 ? samples[k] : 99 - samples[k];
      int y = c < 2 ? samples[k] : 79 - samples[k];
      uint32_t pixel;
      if (!css_border_raster(&box, x, y, 1, 1, &pixel, 1, 0)) {
        return 3;
      }
      printf("%s%u", c || k ? "," : "", pixel);
    }
  }
  printf("],");
  printf("\"border_radii\":[");
  for (int i = 0; i < 8; i++) {
    printf("%s%g", i ? "," : "", box.css_box.radius[i]);
  }
  printf("],\"border_styles\":[%u,%u,%u,%u],\"border_paint_widths\":[%g,%g,%g,%g],"
         "\"border_pixels\":[",
         box.css_box.style[0], box.css_box.style[1], box.css_box.style[2],
         box.css_box.style[3], box.css_box.width[0], box.css_box.width[1],
         box.css_box.width[2], box.css_box.width[3]);
  static const int points[8][2] = {{0, 0},  {20, 0}, {5, 5},   {50, 1},
                                   {50, 4}, {50, 7}, {99, 40}, {50, 40}};
  for (int i = 0; i < 8; i++) {
    uint32_t pixel = 0;
    if (!css_border_raster(&box, points[i][0], points[i][1], 1, 1, &pixel, 1, 0)) {
      return 3;
    }
    printf("%s%u", i ? "," : "", pixel);
  }
  printf("],");
  AppRect ring = {0};
  int has_outline = css_outline_prepare(&style, 100, 80, style.color, &ring);
  printf("\"outline_style\":%u,\"outline_rect\":[%d,%d,%d,%d],\"outline_pixels\":[",
         style.outline_css.style, ring.x, ring.y, ring.w, ring.h);
  for (int i = 0; i < 4; i++) {
    uint32_t pixel = 0;
    if (has_outline) {
      int x = i == 3 ? 0 : ring.w / 2;
      int y = i == 0   ? 0
              : i == 1 ? style.outline / 2
              : i == 2 ? style.outline + 1
                       : ring.h / 2;
      if (!css_border_raster(&ring, x, y, 1, 1, &pixel, 1, 0)) {
        return 3;
      }
    }
    printf("%s%u", i ? "," : "", pixel);
  }
  printf("],\"shadow_layers\":[");
  for (int i = 0; i < style.shadows.count; i++) {
    const BoxShadow *v = &style.shadows.layers[i];
    printf("%s[%d,%d,%d,%d,%u%s]", i ? "," : "", v->x, v->y, v->blur, v->spread,
           v->color, v->inset ? ",1" : "");
  }
  printf("],\"keyframes\":[");
  const CssAnimationFrames *frames = style.animation_frames;
  for (size_t i = 0; frames && i < frames->count; i++) {
    const CssKeyframe *f = &frames->frames[i];
    printf("%s[%g,%g,%d]", i ? "," : "", f->position, f->style.opacity, f->style.width);
  }
  printf("],\"decoration_color_set\":%u,", style.decoration_color_set);
  if (css_motion_animations(style.motion)) {
    CssAnimation animation = css_motion_animation(style.motion, 0);
    printf("\"duration_ms\":%g,\"delay_ms\":%g,\"iterations\":%g,\"animation_"
           "direction\":%u,"
           "\"fill_mode\":%u,\"paused\":%d,\"animation_midpoint\":%g,",
           animation.timing.duration, animation.timing.delay,
           isfinite(animation.timing.iterations) ? animation.timing.iterations : -1,
           animation.timing.direction, animation.timing.fill, animation.paused,
           css_easing_value(&animation.easing, .5, 0));
  }
  printf("\"transition_rules\":%d,", css_has_transition_rules());
  uint64_t width_mask = css_motion_properties("width");
  for (unsigned i = 0; i < CSS_MOTION_PROPERTIES; i++) {
    CssTransition transition;
    if ((width_mask & (UINT64_C(1) << i)) &&
        css_motion_transition(style.motion, i, &transition)) {
      printf("\"width_duration_ms\":%g,\"width_delay_ms\":%g,\"width_midpoint\":%g,",
             transition.duration, transition.delay,
             css_easing_value(&transition.easing, .5, 0));
    }
  }
  printf("\"text_fill\":%lu,\"stroke_color\":%lu,\"stroke_width\":%g,",
         style_text_fill(&style, style.color),
         (unsigned long)(style.text_paint.stroke_set ? style.text_paint.stroke
                                                     : style.color),
         style.text_paint.width);
  printf("\"clip_rect\":[%u,%d,%d,%d,%d],", style.clip_rect, style.clip_edge[0],
         style.clip_edge[1], style.clip_edge[2], style.clip_edge[3]);
  printf("\"box_sizing\":%u,\"transform_set\":%u,\"matrix\":[%g,%g,%g,%g,%g,%g],"
         "\"translation_percent\":[%g,%g,%g,%g],\"origin\":[%u,%g,%u,%g],",
         style.box_sizing, style.transform_set, style.transform[0], style.transform[1],
         style.transform[2], style.transform[3], style.transform[4], style.transform[5],
         style.translate_percent[0], style.translate_percent[1],
         style.translate_percent[2], style.translate_percent[3], style.origin_x_mode,
         style.origin_x, style.origin_y_mode, style.origin_y);
  printf("\"object_fit\":%u,\"underline_offset\":[%u,%g],"
         "\"individual\":[%u,%g,%g,%g,%g,%g],",
         style.object_fit, style.underline_offset_mode, style.underline_offset,
         style.individual_set, style.individual[0], style.individual[1],
         style.individual[2], style.individual[3], style.individual[4]);
  printf("\"writing_mode\":%u,\"text_direction\":%u,"
         "\"edge_width\":[%u,%u,%u,%u],\"edge_color\":[%lu,%lu,%lu,%lu],",
         style.writing_mode, style.text_direction, style.edge_width[0],
         style.edge_width[1], style.edge_width[2], style.edge_width[3],
         style.edge_color[0], style.edge_color[1], style.edge_color[2],
         style.edge_color[3]);
  printf("\"user_select\":%u,\"overflow_wrap\":%u,", style.user_select,
         style.overflow_wrap);
  printf("\"appearance\":%u,\"pointer_events\":%u,\"opacity\":%g,"
         "\"opacity_set\":%u,\"basis\":%d,\"basis_mode\":%u,\"text_overflow\":%u,"
         "\"line_clamp\":%u,\"clamp_kind\":%u,\"old_box\":%u,\"old_vertical\":%u,",
         style.native_appearance, style.pointer_events, style.opacity,
         style.opacity_set, style.basis, style.basis_mode, style.text_overflow,
         style.line_clamp, style.clamp_kind, style.old_box, style.old_vertical);
  printf("\"flags\":%u,\"width\":%d,\"height\":%d,\"width_mode\":%u,"
         "\"height_mode\":%u,\"overflow_x\":%u,\"overflow_y\":%u,\"margin\":[%d,%d,%d,%"
         "d],\"padding\":[%d,%d,%d,%d],"
         "\"bg\":%lu,\"color\":%lu,\"size\":%g,\"weight\":%u,\"italic\":%u,"
         "\"display\":%u,\"direction\":%u,\"justify\":%u,\"align\":%u,\"gap\":%d,"
         "\"grow\":%g,\"radius\":%u,\"border\":%u,\"border_color\":%lu,\"min_width\":%"
         "d,\"max_width\":%d,\"shrink\":%g,\"cursor\":%u,\"outline\":%d,\"outline_"
         "offset\":%d,\"outline_color\":%lu,\"line_height\":%g,\"line_height_"
         "relative\":%u,\"letter_spacing\":%g,\"text_align\":%u,\"min_height\":%d,"
         "\"max_height\":%d,\"shadows\":%u,\"shadow_color\":%u,\"accent\":%lu,"
         "\"position\":%u,\"inset\":[%d,%d,%d,%d],\"inset_mode\":[%u,%u,%u,%u],"
         "\"z_index\":%d,\"z_index_set\":%u,"
         "\"wrap\":%u,\"align_self\":%u,\"align_content\":%u,\"order\":%d,"
         "\"row_gap\":%d,\"column_gap\":%d,"
         "\"text_transform\":%u,\"visibility\":%u,\"decoration\":%u,"
         "\"decoration_color\":%lu,\"decoration_set\":%u,\"white_space\":%u,"
         "\"display_name\":\"%s\",\"grid_column\":[%d,%d],\"grid_row\":[%d,%d],"
         "\"justify_items\":%u,\"justify_self\":%u}\n",
         style.flags, style.width, style.height, style.width_mode, style.height_mode,
         style.overflow_x, style.overflow_y, style.margin[0], style.margin[1],
         style.margin[2], style.margin[3], style.padding[0], style.padding[1],
         style.padding[2], style.padding[3], style.bg, style.color, style.size,
         style.weight, style.italic, style.display, style.direction, style.justify,
         style.align, style.gap, style.grow, style.radius, style.border,
         style.border_color, style.min_width, style.max_width, style.shrink,
         style.cursor, style.outline, style.outline_offset, style.outline_color,
         style.line_height, style.line_height_relative, style.letter_spacing,
         style.text_align, style.min_height, style.max_height, style.shadows.count,
         style.shadows.layers[0].color, style.accent, style.position, style.inset[0],
         style.inset[1], style.inset[2], style.inset[3], style.inset_mode[0],
         style.inset_mode[1], style.inset_mode[2], style.inset_mode[3], style.z_index,
         style.z_index_set, style.wrap, style.align_self, style.align_content,
         style.order, style.row_gap, style.column_gap, style.text_transform,
         style.visibility, style.decoration, style.decoration_color,
         style.decoration_set, style.white_space,
         (style.flags & STYLE_DISPLAY) && style.display <= STYLE_DISPLAY_GRID
             ? display_names[style.display]
             : "",
         style.grid_column[0], style.grid_column[1], style.grid_row[0],
         style.grid_row[1], style.justify_items, style.justify_self);
  css_reset();
  return 0;
}
