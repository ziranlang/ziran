#include "scenes.h"
#include <math.h>
#include <stdlib.h>

static unsigned char pixels[128][192][4];

static void rgb(int x, int y, unsigned value) {
  const unsigned char *p = pixels[y][x];
  unsigned got = (p[0] << 16) | (p[1] << 8) | p[2];
  if (got != value) {
    fprintf(stderr, "pixel %d,%d got %06x expected %06x\n", x, y, got, value);
  }
  assert(got == value && p[3] == 255);
}

static void panel(cui_ctx *ui, cui_rect r, void *user) {
  (void)user;
  assert(r.w == 96 && r.h == 64);
  cui_push_clip(ui, (cui_rect){5, 6, 60, 40});
  cui_draw_rect_border(ui, (cui_rect){8, 10, 40, 24},
                       (cui_corners){.tl = 1, .tr = 2, .br = 4, .bl = 8},
                       CUI_RGB(0x184878), CUI_RGB(0x802010), 2);
  cui_pop_clip(ui);
}

static void scale(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_set_viewport(ui, 96, 64, 2);
  cui_begin_frame(ui, .016f);
  assert(cui_dpi_scale(ui) == 2);
  cui_canvas(ui, "panel", CUI_PX(96), CUI_PX(64), panel, NULL, 0);
  zx_cui_engine_end(e);
  const cui_draw_data *d = cui_get_draw_data(ui);
  assert(d->width_px == 192 && d->height_px == 128);
  assert(d->vertex_count == 4 && d->index_count == 6);
  int covered = 0;
  for (int i = 0; i < d->command_count; i++) {
    const cui_draw_cmd *cmd = &d->commands[i];
    if (!cmd->index_count) {
      continue;
    }
    assert(cmd->index_offset == 0 && cmd->index_count == 6 && !cmd->texture);
    assert(cmd->clip.x == 10 && cmd->clip.y == 12 && cmd->clip.w == 120 &&
           cmd->clip.h == 80);
    for (int j = 0; j < 6; j++) {
      unsigned idx = d->indices[cmd->index_offset + j];
      assert(idx < 4);
      covered |= 1 << idx;
      const cui_vertex *v = &d->vertices[idx];
      assert(v->mode == CUI_SHADE_RRECT && v->hw == 40 && v->hh == 24);
      assert(v->x - v->lx == 56 && v->y - v->ly == 44);
      assert(fabsf(v->lx) >= 40 && fabsf(v->ly) >= 24);
      assert(v->r_tl == 2 && v->r_tr == 4 && v->r_br == 8 && v->r_bl == 16);
      assert(v->border == 4 && v->color.g == 0x48 && v->border_color.b == 0x10);
    }
  }
  assert(covered == 15);
  zx_cui_engine_render(e, pixels, 192, 128, 768);
  rgb(56, 44, 0x184878);
  rgb(17, 44, 0x802010);
  rgb(21, 44, 0x184878);
  rgb(17, 66, 0xffffff);
  cui_sw_render(e->renderer, d, pixels, 192, 128, 768, CUI_SW_BGRA);
  rgb(56, 44, 0x784818);
  rgb(17, 44, 0x102080);
  puts("retina cui_dpi_scale cui_draw_rect_border cui_corners.tl cui_corners.tr "
       "cui_corners.br cui_corners.bl cui_draw_data.vertices cui_draw_data.commands "
       "cui_draw_cmd.index_offset cui_draw_cmd.index_count cui_draw_cmd.clip "
       "cui_draw_cmd.texture cui_vertex.x cui_vertex.y cui_vertex.lx cui_vertex.ly "
       "cui_vertex.hw cui_vertex.hh cui_vertex.r_tl cui_vertex.r_tr cui_vertex.r_br "
       "cui_vertex.r_bl cui_vertex.border cui_vertex.color cui_vertex.border_color "
       "cui_vertex.mode CUI_SHADE_RRECT CUI_SW_BGRA");
}

static void images(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  unsigned char white[8][8][4];
  memset(white, 255, sizeof white);
  cui_texture tex = cui_image_create(ui, 8, 8, white);
  assert(tex);
  memset(white, 0, sizeof white);
  /* The ninth byte is row padding, so neither row starts at the previous
     row's last pixel. The invalid short stride must leave both rows intact. */
  unsigned char patch[2][9] = {{255, 0, 0, 255, 0, 255, 0, 255, 99},
                               {0, 0, 255, 255, 0, 0, 0, 255, 99}};
  for (int i = 0; i < 5; i++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    if (i == 1) {
      cui_image_update(ui, tex, 3, 2, 2, 2, patch, 9);
    }
    if (i == 2) {
      cui_image_update(ui, tex, 3, 2, 2, 2, white, 7);
    }
    cui_image(ui, tex, .width = CUI_PX(80), .height = CUI_PX(80), .radius = 16,
              .tint = i >= 3 ? CUI_RGB(0x804020) : CUI_RGB(0xffffff));
    zx_cui_engine_end(e);
    const cui_draw_data *d = cui_get_draw_data(ui);
    bool found = false;
    for (int j = 0; j < d->command_count; j++) {
      const cui_draw_cmd *cmd = &d->commands[j];
      if (cmd->texture != tex) {
        continue;
      }
      found = true;
      assert(cmd->index_count == 6 &&
             cmd->index_offset + 6 <= (unsigned)d->index_count);
      for (int k = 0; k < 6; k++) {
        const cui_vertex *v = &d->vertices[d->indices[cmd->index_offset + k]];
        assert(v->mode == CUI_SHADE_IMAGE);
        assert(fabsf(v->u * 80 - v->x) < .001f && fabsf(v->v * 80 - v->y) < .001f);
      }
    }
    assert(found);
    assert(zx_cui_engine_render(e, pixels, 192, 128, 768) ==
           (i == 0 || i == 1 || i == 3));
    rgb(0, 0, 0xffffff);
    rgb(80, 40, 0xffffff);
    rgb(40, 80, 0xffffff);
    rgb(40, 70, i >= 3 ? 0x804020 : 0xffffff);
    if (i == 1 || i == 2) {
      /* Sample just inside the patch. Linear filtering can mix adjacent texels. */
      assert(pixels[25][35][0] > 210 && pixels[25][35][1] < 35);
      assert(pixels[25][45][1] > 210 && pixels[25][45][0] < 35);
      assert(pixels[35][35][2] > 210 && pixels[35][35][0] < 35);
      assert(pixels[35][45][1] < 35 && pixels[35][45][2] < 35);
    }
  }
  cui_image_destroy(ui, tex);
  puts("textures cui_image_create cui_image_update cui_image cui_image_ex "
       "cui_image_opts.width cui_image_opts.height cui_image_opts.radius "
       "cui_image_opts.tint cui_draw_image cui_vertex.u cui_vertex.v CUI_SHADE_IMAGE");
}

static void primitives(cui_ctx *ui, cui_rect r, void *user) {
  assert(r.w == 192 && r.h == 128);
  cui_color ink = CUI_RGB(0x203060);
  cui_vec2 path[] = {{50, 8}, {80, 8}, {80, 38}};
  cui_vec2 triangle[] = {{90, 8}, {120, 8}, {105, 38}};
  cui_draw_line(ui, (cui_vec2){6, 10}, (cui_vec2){36, 10}, 4, ink);
  cui_draw_polyline(ui, path, 3, 5, ink, *(bool *)user);
  cui_draw_polygon(ui, triangle, 3, ink);
  cui_draw_circle(ui, (cui_vec2){145, 24}, 14, ink);
  cui_draw_arc(ui, (cui_vec2){168, 20}, 16, 0, 1.57079633f, 5, ink);
  cui_draw_rect_gradient(ui, (cui_rect){6, 50, 30, 60}, CUI_CORNERS(6),
                         CUI_RGB(0xff0000), CUI_RGB(0x0000ff));
  cui_draw_shadow(ui, (cui_rect){50, 60, 24, 24}, CUI_CORNERS(2), 6, 2,
                  (cui_vec2){10, 8}, CUI_RGB(0));
  cui_draw_text(ui, CUI_FONT_BODY, 18, (cui_vec2){100, 60}, ink, "Hi hidden", 2);
  cui_draw_icon(ui, CUI_ICON_PLUS, (cui_rect){148, 56, 32, 32}, 24, ink);
}

static void shapes(CuiEngine *e) {
  for (int i = 0; i < 2; i++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    bool close = i != 0;
    cui_canvas(e->ui, "shapes", CUI_PX(192), CUI_PX(128), primitives, &close,
               sizeof close);
    close = !close; /* The deferred paint callback must see the original copy. */
    zx_cui_engine_end(e);
    const cui_draw_data *data = cui_get_draw_data(e->ui);
    int text = 0, shadow = 0, solid = 0;
    for (int j = 0; j < data->vertex_count; j++) {
      const cui_vertex *v = &data->vertices[j];
      text += v->mode == CUI_SHADE_TEXT;
      solid += v->mode == CUI_SHADE_SOLID;
      if (v->mode == CUI_SHADE_SHADOW) {
        shadow++;
        assert(v->hw == 14 && v->hh == 14 && v->x - v->lx == 72 && v->y - v->ly == 80);
      }
    }
    assert(data->font_atlas && text >= 12 && solid >= 3 && shadow == 4);
    assert(zx_cui_engine_render(e, pixels, 192, 128, 768));
    rgb(20, 10, 0x203060);
    rgb(20, 14, 0xffffff);
    rgb(65, 8, 0x203060);
    rgb(65, 23, i ? 0x203060 : 0xffffff);
    rgb(105, 18, 0x203060);
    rgb(94, 30, 0xffffff);
    rgb(145, 24, 0x203060);
    rgb(133, 12, 0xffffff);
    rgb(179, 31, 0x203060);
    rgb(157, 9, 0xffffff);
    rgb(168, 20, 0xffffff);
    rgb(6, 50, 0xffffff);
    assert(pixels[54][20][0] > 220 && pixels[54][20][2] < 35);
    assert(pixels[105][20][2] > 220 && pixels[105][20][0] < 35);
    assert(pixels[80][72][0] < 5 && pixels[80][86][0] > 90 && pixels[80][86][0] < 190);
    rgb(46, 80, 0xffffff);
    int glyph = 0;
    for (int y = 52; y < 92; y++) {
      for (int x = 98; x < 124; x++) {
        glyph += pixels[y][x][0] < 160;
      }
      for (int x = 124; x < 148; x++) {
        rgb(x, y, 0xffffff);
      }
    }
    assert(glyph > 20);
    /* The plus has two perpendicular strokes and empty diagonals. */
    assert(pixels[72][164][0] < 120 && pixels[72][158][0] < 120 &&
           pixels[66][164][0] < 120);
    rgb(158, 66, 0xffffff);
  }
  puts("shapes cui_draw_line cui_draw_polyline cui_draw_polygon cui_draw_circle "
       "cui_draw_arc cui_draw_rect_gradient CUI_CORNERS cui_draw_shadow cui_draw_text "
       "cui_draw_icon CUI_ICON_PLUS cui_draw_data.font_atlas CUI_SHADE_SOLID "
       "CUI_SHADE_TEXT CUI_SHADE_SHADOW");
}

static void chart_frame(CuiEngine *e) {
  zx_cui_engine_end(e);
  assert(zx_cui_engine_render(e, pixels, 192, 128, 768));
}

static int ink(int left, int top, int right, int bottom) {
  int count = 0;
  for (int y = top; y < bottom; y++) {
    for (int x = left; x < right; x++) {
      const unsigned char *p = pixels[y][x];
      count += p[0] < 250 || p[1] < 250 || p[2] < 250;
    }
  }
  return count;
}

static void bars(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  for (int stacked = 0; stacked <= 1; stacked++) {
    float first[] = {2, 5, -1}, second[] = {4, 1, 7};
    cui_series series[] = {{"Heat", first, 3, CUI_RGB(0xff0000)},
                           {"Water", second, 2, CUI_RGB(0x0000ff)}};
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_bar_chart(ui, "usage", series, 2, .width = CUI_PX(176), .height = 112,
                  .min = -2, .max = 8, .no_grid = true, .no_legend = true,
                  .stacked = stacked);
    first[0] = second[0] = 0; /* Deferred paint must own its data. */
    chart_frame(e);
    /* The 100 px plot has zero at row 86 and ten rows per unit. The
       third blue value is outside its series count. */
    const int centers[] = {57, 104, 151};
    const int red[] = {20, 50, -10}, blue[] = {40, 10, 0};
    for (int i = 0; i < 3; i++) {
      int x = centers[i];
      for (int y = 7; y < 105; y++) {
        int r = red[i] > 0 ? y >= 86 - red[i] && y < 86 : y >= 86 && y < 96;
        int end = stacked ? 86 - red[i] : 86;
        int b = y >= end - blue[i] && y < end;
        if (stacked) {
          rgb(x, y, r ? 0xff0000 : b ? 0x0000ff : 0xffffff);
        } else {
          rgb(x - 8, y, r ? 0xff0000 : 0xffffff);
          rgb(x + 8, y, b ? 0x0000ff : 0xffffff);
        }
      }
    }
    assert(!ink(176, 0, 192, 128));
  }
  puts("columns cui_bar_chart cui_bar_chart_ex cui_series cui_series.values "
       "cui_series.count cui_series.color cui_chart_opts cui_chart_opts.width "
       "cui_chart_opts.height cui_chart_opts.min cui_chart_opts.max "
       "cui_chart_opts.no_grid cui_chart_opts.no_legend cui_chart_opts.stacked");
}

static void lines(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float values[] = {2, 6, 2};
  cui_series series = {"Peak", values, 3, CUI_RGB(0xff0000)};
  for (int area = 0; area <= 1; area++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_line_chart(ui, "peak", &series, 1, .height = 112, .min = 0, .max = 8,
                   .no_grid = true, .area = area);
    chart_frame(e);
    /* At the quarter points the linear interpolant is 4, halfway up. */
    for (int x = 63; x <= 147; x += 84) {
      assert(ink(x - 2, 53, x + 3, 60) >= 7);
      rgb(x, 48, 0xffffff);
      rgb(x, 78, area ? 0xffe0e0 : 0xffffff);
    }
    assert(ink(102, 29, 110, 35) >= 8);
    rgb(105, 23, 0xffffff);
    rgb(105, 110, 0xffffff);
  }
  puts("peak cui_line_chart cui_line_chart_ex cui_chart_opts.area");

  cui_chart_annotation marks[] = {
      {.kind = CUI_ANNOTATION_X, .x = 120, .color = CUI_RGB(0x008800)},
      {.kind = CUI_ANNOTATION_Y, .y = 1, .color = CUI_RGB(0x880088)},
      {.kind = CUI_ANNOTATION_POINT, .x = 160, .y = 5, .color = CUI_RGB(0x0000ff)},
      {.kind = CUI_ANNOTATION_Y, .y = 7}};
  zx_cui_engine_begin(e, 192, 128, .016f, false);
  cui_line_chart(ui, "marked", &series, 1, .height = 112, .max = 8, .no_grid = true,
                 .annotations = marks, .annotation_count = 3, .x_min = 100,
                 .x_max = 180);
  memset(marks, 0, sizeof marks);
  chart_frame(e);
  assert(ink(59, 7, 67, 46) == 39);
  assert(ink(59, 65, 67, 89) == 24);
  assert(!ink(70, 17, 180, 21));
  int dashes = 0;
  for (int x = 30; x < 188; x++) {
    if (pixels[93][x][1] == 0) {
      rgb(x, 93, 0x880088);
      dashes++;
    }
  }
  assert(dashes > 40 && dashes < 90);
  rgb(147, 43, 0x0000ff);
  rgb(147, 38, 0xffffff);
  rgb(147, 49, 0xffffff);
  puts("markers cui_chart_annotation cui_annotation_kind CUI_ANNOTATION_X "
       "CUI_ANNOTATION_Y CUI_ANNOTATION_POINT cui_chart_annotation.kind "
       "cui_chart_annotation.x cui_chart_annotation.y cui_chart_annotation.color "
       "cui_chart_opts.annotations cui_chart_opts.annotation_count "
       "cui_chart_opts.x_min cui_chart_opts.x_max");
}

static void shares(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  zx_cui_engine_begin(e, 192, 128, .016f, false);
  cui_theme_get(ui)->colors[CUI_TOKEN_SERIES_1] = CUI_RGB(0xff0000);
  cui_theme_get(ui)->colors[CUI_TOKEN_SERIES_2] = CUI_RGB(0x0000ff);
  float shares[] = {1, 3};
  cui_donut_chart(ui, "share", shares, NULL, 2, .height = 120, .width = CUI_PX(120));
  chart_frame(e);
  /* Sample every ten degrees, halfway between the cardinal seams. */
  for (int deg = 5; deg < 360; deg += 10) {
    double angle = deg * acos(-1) / 180;
    rgb(60 + 51 * sin(angle), 60 - 51 * cos(angle), deg < 90 ? 0xff0000 : 0x0000ff);
    rgb(60 + 40 * sin(angle), 60 - 40 * cos(angle), 0xffffff);
  }
  puts("shares cui_donut_chart cui_donut_chart_ex");

  zx_cui_engine_begin(e, 192, 128, .016f, false);
  float trend[] = {-10, 30, 10};
  cui_sparkline(ui, trend, 3, CUI_PX(164), 86, CUI_RGB(0x0000ff));
  chart_frame(e);
  assert(ink(40, 40, 45, 46) >= 6);
  assert(ink(80, 1, 85, 6) >= 5);
  assert(ink(120, 20, 125, 26) >= 6);
  rgb(162, 43, 0x0000ff);
  assert(!ink(10, 80, 170, 100));
  puts("trend cui_sparkline");
}

typedef struct {
  int count;
  double values[8];
} Labels;

static void label(void *user, double value, char *out, size_t capacity) {
  Labels *labels = user;
  assert(capacity >= 64 && labels->count < 8);
  labels->values[labels->count++] = value;
  snprintf(out, capacity, "%.1f", value);
}

static void press(cui_ctx *ui, cui_id widget, cui_key key, int mods) {
  cui_focus_id(ui, widget);
  cui_input_key(ui, key, true, mods);
  cui_input_key(ui, key, false, mods);
}

static void dots(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float base[] = {-1, 1, 3, 1, 4}, extra[] = {3, 1, 2, 0, 4};
  cui_dot_series series[] = {{.values = base}, {.values = extra, .accent = true}};
  const cui_key keys[] = {CUI_KEY_NONE, CUI_KEY_ENTER, CUI_KEY_LEFT,
                          CUI_KEY_HOME, CUI_KEY_END,   CUI_KEY_ESCAPE};
  const int samples[] = {-1, 2, 1, 0, 4, -1};
  const float totals[] = {0, 5, 2, 3, 8, 0};
  cui_id id = 0;
  cui_input_mouse_leave(ui);
  for (int i = 0; i < 6; i++) {
    if (i) {
      press(ui, id, keys[i], 0);
    }
    Labels time = {0}, value = {0};
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_dot_chart_result r = cui_dot_chart(
        ui, "power", series, 2, 5, .width = CUI_PX(178), .height = 114, .x_min = 6,
        .x_max = 18, .x_step = 6, .x_label = label, .x_label_user = &time,
        .value_label = label, .value_label_user = &value, .no_readout = i == 2);
    id = cui_last_id(ui);
    assert(r.hovered == samples[i] && r.clicked == (i == 1));
    assert(r.value == totals[i]);
    assert(!time.count && !value.count);
    zx_cui_engine_end(e);
    cui_rect box = cui_get_rect(ui, id);
    assert(box.w == 178 && box.h == 114);
    assert(time.values[0] == 6 && time.values[1] == 12 && time.values[2] == 18);
    if (samples[i] >= 0) {
      assert(r.x == 6 + 3 * samples[i]);
    }
    if (samples[i] >= 0 && i != 2) {
      assert(value.count == 1 && value.values[0] == r.value);
      assert(time.count == 4 && time.values[3] == r.x);
    } else {
      assert(!value.count && time.count == 3);
    }
  }
  puts("samples cui_dot_chart cui_dot_chart_ex cui_dot_series cui_dot_series.values "
       "cui_dot_chart_opts cui_dot_chart_opts.width cui_dot_chart_opts.height "
       "cui_dot_chart_opts.x_min cui_dot_chart_opts.x_max cui_dot_chart_opts.x_step "
       "cui_axis_label_fn cui_dot_chart_opts.x_label cui_dot_chart_opts.x_label_user "
       "cui_dot_chart_opts.value_label cui_dot_chart_opts.value_label_user "
       "cui_dot_chart_opts.no_readout cui_dot_chart_result cui_dot_chart_result.x "
       "cui_dot_chart_result.value cui_dot_chart_result.hovered "
       "cui_dot_chart_result.clicked");
}

static void dot_details(cui_ctx *ui) {
  float a[] = {1.25f, 2, 3}, b[] = {2, 4, 1};
  cui_dot_series series[] = {{.values = a}, {.values = b}};
  cui_chart_annotation marks[] = {{.kind = CUI_ANNOTATION_X, .x = .5, .label = "Start"},
                                  {.kind = CUI_ANNOTATION_Y, .y = 4, .label = "Limit"}};
  SHOW(cui_dot_chart_opts.annotations,
       cui_dot_chart(ui, "notes", series, 2, 3, .annotations = alt ? marks + 1 : marks,
                     .annotation_count = 1));
  SHOW(cui_dot_chart_opts.annotation_count,
       cui_dot_chart(ui, "notes", series, 2, 3, .annotations = marks,
                     .annotation_count = alt ? 2 : 1));
  cui_input_mouse_move(ui, 60, 80);
  SHOW(cui_dot_chart_opts.format,
       cui_dot_chart(ui, "power", series, 2, 3, .format = alt ? "%.2f" : "%.0f"));
  SHOW(cui_dot_chart_opts.unit,
       cui_dot_chart(ui, "power", series, 2, 3, .unit = alt ? "mW" : "kW"));
  for (int pass = 0; pass < 3; pass++) {
    for (int frame = 0; frame < 2; frame++) {
      Labels values = {0};
      char name[16];
      strcpy(name, pass == 1 ? "Solar" : "Grid");
      series[0].name = name;
      series[1].name = "Battery";
      begin(4700 + pass);
      cui_dot_chart_result r = cui_dot_chart(
          ui, "power", series, 2, 3, .value_label = label, .value_label_user = &values);
      memset(name, 0, sizeof name); // The renderer must own its deferred labels.
      finish();
      if (frame) {
        assert(r.hovered == 0 && r.value == 3.25f);
        assert(values.count == 3 && values.values[0] == r.value);
        assert(values.values[1] == a[0] && values.values[2] == b[0]);
      }
    }
    check(pass, "cui_dot_series.name");
  }
  cui_input_mouse_leave(ui);
}

static void marquee(void) {
  CuiEngine e;
  assert(zx_cui_engine_init(&e));
  for (int i = 0; i < 4; i++) {
    cui_set_reduced_motion(e.ui, i == 3);
    zx_cui_engine_begin(&e, 192, 128, 1.0f / 24, false);
    cui_dot_display(e.ui, "+++++", .width = CUI_PX(96), .pitch = 8,
                    .color = CUI_RGB(0xff0000), .no_dim = true, .marquee = i != 2);
    zx_cui_engine_end(&e);
    bool changed = zx_cui_engine_render(&e, pixels, 192, 128, 768);
    assert(changed == (i != 3));
    assert(!ink(96, 0, 192, 56));
    if (i < 2) {
      // One column moves past the left edge every 1/24 second.
      rgb(12 - i * 8, 12, 0xff0000);
      rgb(20 - i * 8, 12, 0xffffff);
    } else {
      assert(!ink(0, 0, 96, 12) && ink(0, 16, 96, 40));
    }
  }
  zx_cui_engine_close(&e);
  puts("moving-dots cui_dot_display_opts.marquee");
}

static void track(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  double times[] = {8, 2, 0};
  int count = 2, selected = 1;
  const cui_key keys[] = {CUI_KEY_NONE,      CUI_KEY_RIGHT, CUI_KEY_ENTER,
                          CUI_KEY_ENTER,     CUI_KEY_ENTER, CUI_KEY_DELETE,
                          CUI_KEY_BACKSPACE, CUI_KEY_ESCAPE};
  const int selections[] = {0, 1, 1, 2, 2, 2, 1, -1};
  cui_id id = 0;
  for (int i = 0; i < 8; i++) {
    if (i) {
      press(ui, id, keys[i], i == 1 ? CUI_MOD_SHIFT : 0);
    }
    Labels axis = {0};
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_event_track_result r = cui_event_track(
        ui, "edits", times, &count, 3, 0, 16, .width = CUI_PX(178), .step = 1,
        .selected = &selected, .no_add = i == 2, .no_remove = i == 5, .no_axis = i == 7,
        .label_step = 8, .label = label, .label_user = &axis);
    id = cui_last_id(ui);
    zx_cui_engine_end(e);
    cui_rect box = cui_get_rect(ui, id);
    assert(box.w == 178 && box.h == (i == 7 ? 36 : 54));
    assert(r.changed == (i == 1 || i == 3 || i == 6));
    assert(r.added == (i == 3 ? 2 : -1) && r.removed == (i == 6 ? 2 : -1));
    assert(!r.dragging && selected == selections[i] && r.selected == selected);
    assert(count == (i >= 3 && i < 6 ? 3 : 2));
    assert(times[0] == (i ? 8 : 2) && times[1] == (i ? 12 : 8));
    assert(count < 3 || times[2] == 13);
    if (i == 7) {
      assert(axis.count == 0);
    } else {
      assert(axis.count == 4 && axis.values[0] == 0 && axis.values[1] == 8);
      assert(axis.values[2] == 16 && axis.values[3] == times[selected]);
    }
  }
  /* The 144-point plot has nine points per time unit. Drag 12 past 8,
     snap to 3, and check the selection follows the reordered event. */
  for (int i = 0; i < 3; i++) {
    cui_input_mouse_move(ui, i ? 29 : 108, 12);
    if (i != 1) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, i == 0);
    }
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_event_track_result r =
        cui_event_track(ui, "edits", times, &count, 3, 0, 16, .width = CUI_PX(178),
                        .step = 1, .selected = &selected);
    zx_cui_engine_end(e);
    assert(r.dragging == (i == 1) && r.changed == r.dragging);
    assert(count == 2 && selected == (i ? 0 : 1));
    assert(times[0] == (i ? 3 : 8) && times[1] == (i ? 8 : 12));
  }
  cui_input_mouse_leave(ui);
  puts("events cui_event_track cui_event_track_ex cui_event_track_opts "
       "cui_event_track_opts.step cui_event_track_opts.width "
       "cui_event_track_opts.selected "
       "cui_event_track_opts.no_add cui_event_track_opts.no_remove "
       "cui_event_track_opts.no_axis "
       "cui_event_track_opts.label_step cui_event_track_opts.label "
       "cui_event_track_opts.label_user "
       "cui_event_track_result cui_event_track_result.changed "
       "cui_event_track_result.added "
       "cui_event_track_result.removed cui_event_track_result.selected "
       "cui_event_track_result.dragging");
}

/* Compare the generated time labels across midnight with explicit text,
   then compare the number format against the equivalent callback. */
static void clock_label(void *user, double value, char *out, size_t capacity) {
  (void)user;
  const char *hours[] = {"18", "00", "06"};
  int i = (int)((value - 18) / 6);
  assert(i >= 0 && i < 3 && value == 18 + 6 * i);
  snprintf(out, capacity, "%s", hours[i]);
}

static void axes(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  unsigned char reference[sizeof pixels];
  float data[] = {2, 3, 1};
  cui_dot_series series = {.values = data};
  for (int chart = 0; chart < 2; chart++) {
    for (int i = 0; i < 4; i++) {
      Labels log = {0};
      cui_axis_units units = i < 2 ? CUI_AXIS_HOURS : CUI_AXIS_NUMBER;
      cui_axis_label_fn format = i == 1 ? clock_label : i == 3 ? label : NULL;
      zx_cui_engine_begin(e, 192, 128, .016f, false);
      int count = 0;
      double events[1];
      if (chart) {
        cui_dot_chart(ui, "axis", &series, 1, 3, .height = 96, .x_min = 18, .x_max = 30,
                      .x_step = 6, .x_units = units, .x_format = "%.1f",
                      .x_label = format, .x_label_user = &log);
      } else {
        cui_event_track(ui, "axis-track", events, &count, 1, 18, 30, .label_step = 6,
                        .units = units, .format = "%.1f", .label = format,
                        .label_user = &log);
      }
      zx_cui_engine_end(e);
      zx_cui_engine_render(e, pixels, 192, 128, 768);
      int top = chart ? 83 : 36;
      assert(ink(0, top, 192, top + 13) > 30);
      if (i == 2 || i == 3) {
        assert(log.count == (i == 3 ? 3 : 0));
      }
      if (i == 2) {
        assert(memcmp(reference, pixels, sizeof pixels));
      }
      if (i % 2 == 0) {
        memcpy(reference, pixels, sizeof pixels);
      } else {
        assert(!memcmp(reference, pixels, sizeof pixels));
      }
    }
  }
  puts("axis-clock cui_axis_units CUI_AXIS_NUMBER CUI_AXIS_HOURS "
       "cui_dot_chart_opts.x_units "
       "cui_dot_chart_opts.x_format cui_event_track_opts.units "
       "cui_event_track_opts.format");
}

static void display(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_set_accent(ui, CUI_ACCENT_BLUE);
  for (int i = 0; i < 3; i++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_dot_display(ui, "+", .width = CUI_PX(160), .pitch = 8,
                    .color = CUI_RGB(0xff0000), .no_dim = i != 1, .accent = i == 2,
                    .align = i == 2 ? CUI_TEXT_CENTER : CUI_TEXT_END);
    chart_frame(e);
    int left = i == 2 ? 60 : 120;
    assert(ink(0, 0, left, 56) == 0 && !ink(left + 40, 0, 192, 56));
    for (int y = 0; y < 7; y++) {
      for (int x = 0; x < 5; x++) {
        int px = left + 4 + 8 * x, py = 4 + 8 * y;
        if (y == 3 || (x == 2 && y > 0 && y < 6)) {
          if (i == 2) {
            cui_color c = cui_color_of(ui, CUI_COLOR_ACCENT);
            assert(c.b > c.r);
            rgb(px, py, (c.r << 16) | (c.g << 8) | c.b);
          } else {
            rgb(px, py, 0xff0000);
          }
        } else if (i == 1) {
          assert(pixels[py][px][0] == 255 && pixels[py][px][1] > 200 &&
                 pixels[py][px][1] < 250);
        } else {
          rgb(px, py, 0xffffff);
        }
      }
    }
  }
  puts("matrix cui_dot_display cui_dot_display_ex cui_dot_display_opts "
       "cui_dot_display_opts.width "
       "cui_dot_display_opts.pitch cui_dot_display_opts.color "
       "cui_dot_display_opts.no_dim "
       "cui_dot_display_opts.accent cui_dot_display_opts.align");
}

static void bands(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float values[] = {3, 3};
  cui_dot_series series = {.values = values, .accent = true};
  for (int i = 0; i < 3; i++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_theme_get(ui)->colors[CUI_TOKEN_ACCENT] = CUI_RGB(0x0033ff);
    cui_dot_chart(ui, "bands", &series, 1, 2, .width = CUI_PX(178), .height = 96,
                  .min = 1, .max = 9, .pitch = 12, .no_axis = true, .no_grid = i != 1);
    values[0] = values[1] = 0;
    chart_frame(e);
    /* Two lit rows out of eight, twelve columns across the 144 point plot. */
    for (int row = 0; row < 8; row++) {
      for (int x = 6; x < 144; x += 12) {
        int y = 90 - row * 12;
        if (row < 2 && i != 2) {
          rgb(x, y, 0x0033ff);
        } else if (i == 1) {
          assert(pixels[y][x][0] < 250 && pixels[y][x][0] > 180);
        } else {
          rgb(x, y, 0xffffff);
        }
      }
    }
    if (i == 0) {
      values[0] = values[1] = 3;
    }
  }
  puts(
      "dot-grid cui_dot_series.accent cui_dot_chart_opts.min cui_dot_chart_opts.max "
      "cui_dot_chart_opts.pitch cui_dot_chart_opts.no_axis cui_dot_chart_opts.no_grid");
}

static void readout(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  int small = 0;
  for (int i = 0; i < 4; i++) {
    zx_cui_engine_begin(e, 192, 128, .016f, false);
    cui_theme_get(ui)->colors[CUI_TOKEN_DANGER] = CUI_RGB(0xff0000);
    cui_theme_get(ui)->colors[CUI_TOKEN_ACCENT] = CUI_RGB(0x0000ff);
    cui_readout(ui, NULL, "88", .unit = i == 3 ? "kg" : NULL,
                .detail = i == 3 ? "Net weight" : NULL,
                .size = i ? CUI_SIZE_LG : CUI_SIZE_SM, .tone = CUI_TONE_DANGER,
                .accent = i >= 2, .align = i == 2 ? CUI_TEXT_END : CUI_TEXT_START,
                .width = CUI_PX(158));
    chart_frame(e);
    int colored = 0;
    for (int y = 0; y < 60; y++) {
      for (int x = 0; x < 192; x++) {
        unsigned char *p = pixels[y][x];
        if (p[1] < 100 && (p[0] > 220 || p[2] > 220)) {
          assert((p[2] > p[0]) == (i >= 2));
          assert(i == 2 ? x > 100 && x < 158 : x < 58);
          colored++;
        }
      }
    }
    if (!i) {
      assert(colored > 20);
      small = colored;
    } else {
      assert(colored > 3 * small);
    }
    if (i != 2) {
      assert((ink(60, 0, 125, 50) > 10) == (i == 3));
      assert((ink(0, 55, 160, 88) > 30) == (i == 3));
    }
  }
  puts("figures cui_readout cui_readout_ex cui_readout_opts cui_readout_opts.unit "
       "cui_readout_opts.detail cui_readout_opts.size cui_readout_opts.tone "
       "cui_readout_opts.accent cui_readout_opts.align cui_readout_opts.width");
}

static void copy_hex(void *user, const char *text) {
  assert(strlen(text) < 32);
  strcpy(user, text);
}

static void hex_editor(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  char clipboard[32] = {0};
  cui_set_platform(ui,
                   &(cui_platform_iface){.user = clipboard, .set_clipboard = copy_hex});
  uint8_t bytes[19] = {0x41, 0x7f, 0x5a, 0x1b, [18] = 0xfe};
  cui_hex_selection selection = {0};
  for (int frame = 0; frame < 12; frame++) {
    if (frame == 0) {
      cui_input_mouse_leave(ui);
    } else if (frame == 1) {
      cui_input_mouse_move(ui, 62, 35);
    } else if (frame == 2 || frame == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 2);
    } else if (frame == 4) {
      press(ui, cui_focused_id(ui), CUI_KEY_RIGHT, CUI_MOD_SHIFT);
    } else if (frame == 5 || frame == 6) {
      press(ui, cui_focused_id(ui), CUI_KEY_C,
            CUI_MOD_PRIMARY | (frame == 6 ? CUI_MOD_SHIFT : 0));
    } else if (frame == 7) {
      cui_input_key(ui, CUI_KEY_NONE, false, 0);
      cui_input_text(ui, "3z");
    } else if (frame == 8) {
      cui_input_text(ui, "cF0");
    } else if (frame == 9) {
      press(ui, cui_focused_id(ui), CUI_KEY_DOWN, 0);
    } else if (frame == 11) {
      cui_input_text(ui, "00");
    }
    zx_cui_engine_begin(e, 480, 128, .016f, false);
    if (frame == 10) {
      cui_hex_view_goto(ui, "bytes", SIZE_MAX);
    }
    cui_hex_result r = cui_hex_view(
        ui, "bytes", bytes, sizeof bytes, &selection, .width = CUI_PX(432),
        .height = 108, .bytes_per_row = 8, .edit = frame == 11 ? NULL : bytes);
    cui_id id = cui_last_id(ui);
    zx_cui_engine_end(e);
    cui_rect box = cui_get_rect(ui, id);
    assert(box.w == 432 && box.h == 108);
    assert(r.selection.start == selection.start &&
           r.selection.length == selection.length &&
           r.selection.cursor == selection.cursor);
    assert(r.selection_changed ==
           (frame == 2 || frame == 4 || (frame >= 7 && frame <= 10)));
    assert(r.edited == (frame == 7 || frame == 8));
    assert(r.copied == (frame == 5 || frame == 6));
    if (frame == 0 || frame == 1) {
      assert(r.hovered == (frame ? 0 : -1) && !selection.length);
    } else if (frame <= 3) {
      assert(selection.cursor == 0 && selection.length == 1);
    } else if (frame <= 6) {
      assert(selection.start == 0 && selection.length == 2 && selection.cursor == 1);
      assert(!strcmp(clipboard, frame == 4 ? "" : frame == 5 ? "41 7F" : "A."));
    } else if (frame == 7 || frame == 8) {
      assert(r.edit_offset == 1 && r.edit_length == (size_t)(frame - 6));
      assert(bytes[1] == (frame == 7 ? 0x3f : 0x3c) &&
             bytes[2] == (frame == 7 ? 0x5a : 0xf0));
      assert(selection.length == 1 && selection.cursor == (frame == 7 ? 1 : 3));
    } else {
      assert(selection.length == 1 && selection.cursor == (frame == 9 ? 11 : 18));
      assert(bytes[18] == 0xfe);
    }
  }
  cui_set_platform(ui, NULL);
  puts(
      "hex-edit cui_hex_view cui_hex_view_ex cui_hex_view_goto cui_hex_selection "
      "cui_hex_selection.start cui_hex_selection.length cui_hex_selection.cursor "
      "cui_hex_view_opts cui_hex_view_opts.width cui_hex_view_opts.height "
      "cui_hex_view_opts.bytes_per_row cui_hex_view_opts.edit cui_hex_result "
      "cui_hex_result.selection cui_hex_result.selection_changed cui_hex_result.edited "
      "cui_hex_result.edit_offset cui_hex_result.edit_length cui_hex_result.hovered "
      "cui_hex_result.copied");
}

static void hex_layout(cui_ctx *ui) {
  const uint8_t bytes[] = "0123456789ABCDEFabcdefghijklmnop";
  cui_input_mouse_leave(ui);
#define HEX_OPTION(field, value)                                                       \
  SHOW(cui_hex_view_opts.field, cui_hex_view_opts o = {0}; if (alt) o.field = value;   \
       cui_hex_view_ex(ui, "hex", bytes, sizeof bytes, NULL, &o))
  HEX_OPTION(base, 0xabcdef00);
  HEX_OPTION(no_ascii, true);
  HEX_OPTION(no_header, true);
  HEX_OPTION(size, 18);
#undef HEX_OPTION
  const cui_hex_range marks[] = {{0, 4, CUI_TONE_DANGER, NULL},
                                 {14, 6, CUI_TONE_INFO, NULL}};
  SHOW(cui_hex_view_opts.ranges,
       cui_hex_view(ui, "hex", bytes, sizeof bytes, NULL, .ranges = alt ? marks : NULL,
                    .range_count = 2));
  SHOW(cui_hex_view_opts.range_count,
       cui_hex_view(ui, "hex", bytes, sizeof bytes, NULL, .ranges = marks,
                    .range_count = alt ? 2 : 1));
#define HEX_MARK(field, value)                                                         \
  SHOW(cui_hex_range.field, cui_hex_range mark = marks[1];                             \
       if (alt) mark.field = value; cui_hex_view(ui, "hex", bytes, sizeof bytes, NULL, \
                                                 .ranges = &mark, .range_count = 1))
  HEX_MARK(offset, 4);
  HEX_MARK(length, 1);
  HEX_MARK(tone, CUI_TONE_DANGER);
#undef HEX_MARK
  /* A label changes only the delayed tooltip, never the marked cells. */
  for (int pass = 0; pass < 3; pass++) {
    cui_hex_range mark = marks[0];
    mark.label = pass == 1 ? "Identifier" : "Header";
    for (int frame = 0; frame < 55; frame++) {
      cui_input_mouse_move(ui, 62, 35);
      begin(10000 + pass);
      cui_hex_result r = cui_hex_view(ui, "hex", bytes, sizeof bytes, NULL,
                                      .ranges = &mark, .range_count = 1);
      finish();
      if (frame > 1) {
        assert(r.hovered == 0);
      }
    }
    check(pass, "cui_hex_range.label");
  }
  puts("hex-highlights cui_hex_range");
}

static void capacity_meter(cui_ctx *ui) {
  const cui_meter_part parts[] = {{"Audio", 20, CUI_RGB(0xff0000), 1},
                                  {"Photos", 40, CUI_RGB(0x0000ff), .5f}};
  cui_input_mouse_leave(ui);
#define METER(field, value)                                                            \
  SHOW(cui_pattern_meter_opts.field, cui_pattern_meter_opts o = {.total = 100};        \
       if (alt) o.field = value; cui_pattern_meter_ex(ui, "meter", parts, 2, &o))
  METER(label, "Storage");
  METER(unit, "GB");
  METER(format, "%.2f");
  METER(free_label, "Available");
  METER(no_legend, true);
  METER(grayscale, true);
#undef METER
#define PART(field, value_)                                                            \
  SHOW(cui_meter_part.field, cui_meter_part p[] = {parts[0], parts[1]};                \
       if (alt) p[0].field = value_;                                                   \
       cui_pattern_meter(ui, "meter", p, 2, .total = 100))
  PART(name, "Music");
  PART(color, CUI_RGB(0x00ff00));
  PART(density, .1f);
  PART(value, 35);
#undef PART
  /* A 500 point bar at 100 GB has boundaries at 100 and 300 points.
     Without an explicit capacity, the two shares occupy the entire bar. */
  cui_rect bar = {0};
  const int x[] = {-1, 70, 120, 275, 325, 325, 120};
  const int expected[] = {-1, 0, 1, 1, -1, 1, 0};
  for (int i = 0; i < 7; i++) {
    if (i) {
      cui_input_mouse_move(ui, bar.x + x[i], bar.y + 10);
    }
    begin(11000);
    int part = cui_pattern_meter(ui, "shares", parts, 2, .width = CUI_PX(500),
                                 .height = 32, .total = i < 5 ? 100 : 0);
    cui_id id = cui_last_id(ui);
    finish();
    bar = cui_get_rect(ui, id);
    assert(bar.w == 500 && bar.h == 32 && part == expected[i]);
  }
  puts("capacity cui_pattern_meter cui_pattern_meter_ex cui_meter_part "
       "cui_pattern_meter_opts cui_pattern_meter_opts.total "
       "cui_pattern_meter_opts.width cui_pattern_meter_opts.height");
}

static void curve_editor(cui_ctx *ui) {
  cui_input_mouse_leave(ui);
  cui_curve_key keys[3] = {{.x = 0, .y = 0, .mode = CUI_CURVE_LINEAR},
                           {.x = 1, .y = 1}};
  int count = 2, selected = 1;
#define CURVE(field, value)                                                            \
  SHOW(cui_curve_opts.field, cui_curve_opts o = {.selected = &selected};               \
       if (alt) o.field = value; cui_curve_editor_ex(ui, "line", keys, &count, 3, &o))
  CURVE(x_min, -1);
  CURVE(x_max, 2);
  CURVE(y_min, -1);
  CURVE(y_max, 2);
  CURVE(width, CUI_PX(520));
  CURVE(height, 148);
  CURVE(x_format, "%.3f");
  CURVE(y_format, "%.3f");
  CURVE(x_label, "Time");
  CURVE(y_label, "Speed");
  CURVE(show_playhead, true);
#undef CURVE
  SHOW(cui_curve_opts.playhead,
       cui_curve_editor(ui, "line", keys, &count, 3, .show_playhead = true,
                        .playhead = alt ? .7f : .2f));
  for (int snap = 0; snap < 2; snap++) {
    selected = 0;
    float hover = 0;
    for (int frame = 0; frame < 8; frame++) {
      /* Separate the two double clicks while keeping the same x coordinate. */
      cui_input_mouse_move(ui, 347, snap ? 35 : 45);
      if (frame >= 2 && frame <= 5) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, !(frame % 2));
      }
      if (frame == 6) {
        press(ui, cui_focused_id(ui), CUI_KEY_DELETE, 0);
      }
      begin(12000 + snap);
      cui_curve_result r = cui_curve_editor(ui, "edit", keys, &count, 3, .snap = snap,
                                            .selected = &selected);
      finish();
      assert(r.selected == selected);
      assert(r.changed == (frame == 4 || frame == 6));
      assert(r.added == (frame == 4 ? 1 : -1) && r.removed == (frame == 6 ? 1 : -1));
      if (frame == 1) {
        assert(r.hovered && r.hover_x > .3f && r.hover_x < .5f);
        assert(fabsf(r.hover_y - r.hover_x) < .0001f);
        hover = r.hover_x;
      } else if (frame == 4) {
        assert(selected == 1 && count == 3 && keys[1].y > .7f);
        if (snap) {
          assert(fabsf(keys[1].x - .4f) < .0001f && fabsf(hover - .4f) > .001f);
          assert(fabsf(keys[1].y - .875f) < .0001f);
        } else {
          assert(fabsf(keys[1].x - hover) < .0001f);
        }
      } else if (frame == 6) {
        assert(count == 2 && keys[0].x == 0 && keys[1].x == 1 && selected == 1);
      }
    }
  }
  puts("curve-edits cui_curve_editor cui_curve_editor_ex cui_curve_opts "
       "cui_curve_opts.snap cui_curve_opts.selected cui_curve_result "
       "cui_curve_result.changed cui_curve_result.added cui_curve_result.removed "
       "cui_curve_result.selected cui_curve_result.hovered cui_curve_result.hover_x "
       "cui_curve_result.hover_y");
}

static void gradient_editor(cui_ctx *ui) {
  cui_gradient_stop stops[3] = {{0, {240, 0, 20, 255}}, {1, {0, 160, 220, 127}}};
  int count = 2, selected = 0;
  cui_input_mouse_leave(ui);
  SHOW(cui_gradient_opts.height,
       cui_gradient_editor(ui, "height", stops, &count, 3, .height = alt ? 60 : 28));
  for (int frame = 0; frame < 8; frame++) {
    /* Halfway between the end stops, including the ramp's equal insets. */
    cui_input_mouse_move(ui, 250, 16);
    if (frame == 2 || frame == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 2);
    } else if (frame == 4 || frame == 5) {
      press(ui, cui_focused_id(ui), frame == 4 ? CUI_KEY_RIGHT : CUI_KEY_LEFT,
            frame == 4 ? 0 : CUI_MOD_SHIFT);
    } else if (frame >= 6) {
      press(ui, cui_focused_id(ui), CUI_KEY_DELETE, 0);
    }
    begin(13000);
    cui_gradient_result r = cui_gradient_editor(
        ui, "gradient", stops, &count, 3, .width = CUI_PX(500), .selected = &selected);
    cui_id id = cui_last_id(ui);
    finish();
    assert(cui_get_rect(ui, id).w == 500);
    assert(r.added == (frame == 2 ? 1 : -1) && r.removed == (frame == 6 ? 1 : -1));
    assert(r.changed == (frame == 2 || (frame >= 4 && frame <= 6)));
    assert(r.selected == selected && selected == (frame < 2 ? 0 : 1));
    if (frame >= 2 && frame < 6) {
      const float position[] = {.5f, .5f, .51f, .509f};
      assert(count == 3 && fabsf(stops[1].pos - position[frame - 2]) < .0001f);
      cui_color c = stops[1].color;
      assert(c.r == 120 && c.g == 80 && c.b == 120 && c.a == 191);
    } else {
      assert(count == 2 && stops[0].pos == 0 && stops[1].pos == 1);
    }
  }
  puts("ramp-edits cui_gradient_editor cui_gradient_editor_ex cui_gradient_opts "
       "cui_gradient_opts.width cui_gradient_opts.selected cui_gradient_result "
       "cui_gradient_result.changed cui_gradient_result.added "
       "cui_gradient_result.removed "
       "cui_gradient_result.selected");
}

static const cui_text_style styles[] = {{"Editor", 18, 14, CUI_FONT_BODY},
                                        {"Outline", 32, 18, CUI_FONT_MONO}};

static void format_key(cui_ctx *ui, cui_text_format *text, cui_key key, int expected) {
  const cui_tone colors[] = {CUI_TONE_NEUTRAL, CUI_TONE_TEAL};
  if (key) {
    cui_input_key(ui, key, true, 0);
    cui_input_key(ui, key, false, 0);
  }
  // Let focus return to the toolbar after a popup closes. A result is a
  // one-frame event and must not repeat while the keyboard is idle.
  for (int frame = 0; frame < 2; frame++) {
    begin(8200);
    int result = cui_format_bar(ui, "text", text, .styles = styles, .style_count = 2,
                                .colors = colors, .color_count = 2);
    finish();
    assert(result == (frame ? 0 : expected));
  }
}

static void format_bar(cui_ctx *ui) {
  cui_text_format text = {.size = 18};
  cui_focus_id(ui, 0);
#define KEY(k) format_key(ui, &text, CUI_KEY_##k, 0)
#define ACCEPT(flag) format_key(ui, &text, CUI_KEY_ENTER, CUI_FORMAT_##flag)
  format_key(ui, &text, 0, 0);
  KEY(TAB);
  KEY(ENTER);
  KEY(RIGHT);
  KEY(RIGHT); // the custom palette ends at teal
  ACCEPT(CHANGED);
  assert(text.color == CUI_TONE_TEAL);
  KEY(TAB);
  ACCEPT(CHANGED);
  assert(text.bold && !text.underline);
  KEY(TAB);
  ACCEPT(CHANGED);
  assert(text.bold && text.underline);
  KEY(TAB);
  ACCEPT(LINK);
  assert(!text.link);
  KEY(TAB);
  KEY(ENTER);
  KEY(DOWN);
  ACCEPT(CHANGED);
  assert(text.style == 1 && text.size == 32);
  puts("text-tools cui_format_bar cui_format_bar_ex cui_text_format "
       "cui_text_format.color "
       "cui_text_format.bold cui_text_format.underline cui_text_format.style "
       "cui_text_format.size "
       "cui_format_bar_opts cui_format_bar_opts.styles cui_format_bar_opts.colors "
       "cui_format_bar_opts.color_count cui_text_style cui_text_style.size "
       "CUI_FORMAT_CHANGED CUI_FORMAT_LINK");
  KEY(TAB);
  assert(text.align == CUI_FORMAT_ALIGN_LEFT);
  const cui_format_align alignment[] = {CUI_FORMAT_ALIGN_CENTER, CUI_FORMAT_ALIGN_RIGHT,
                                        CUI_FORMAT_ALIGN_JUSTIFY};
  for (int i = 0; i < 3; i++) {
    KEY(ENTER);
    KEY(RIGHT);
    ACCEPT(CHANGED);
    assert(text.align == alignment[i]);
  }
  KEY(TAB);
  const cui_format_list lists[] = {CUI_FORMAT_LIST_BULLETS, CUI_FORMAT_LIST_NUMBERS,
                                   CUI_FORMAT_LIST_CHECKS, CUI_FORMAT_LIST_NONE};
  for (int i = 0; i < 4; i++) {
    KEY(ENTER);
    if (i == 1 || i == 2) {
      KEY(DOWN);
    }
    ACCEPT(CHANGED);
    assert(text.list == lists[i]);
  }
  KEY(TAB);
  KEY(ENTER);
  ACCEPT(DELETE);
  KEY(TAB);
  ACCEPT(MORE);
#undef ACCEPT
#undef KEY
  puts("text-paragraph cui_format_align cui_format_list cui_text_format.align "
       "cui_text_format.list "
       "CUI_FORMAT_ALIGN_LEFT CUI_FORMAT_ALIGN_CENTER CUI_FORMAT_ALIGN_RIGHT "
       "CUI_FORMAT_ALIGN_JUSTIFY "
       "CUI_FORMAT_LIST_BULLETS CUI_FORMAT_LIST_NUMBERS CUI_FORMAT_LIST_CHECKS "
       "CUI_FORMAT_LIST_NONE "
       "CUI_FORMAT_DELETE CUI_FORMAT_MORE");
}

static void format_layout(cui_ctx *ui) {
  cui_text_format text = {.size = 18};
  cui_format_bar_opts opts = {.styles = styles, .style_count = 2};
  SHOW(cui_text_format.link, text.link = alt;
       cui_format_bar_ex(ui, "ref", &text, &opts));
  SHOW(cui_format_bar_opts.no_delete, opts.no_delete = alt;
       cui_format_bar_ex(ui, "ref", &text, &opts));
  SHOW(cui_format_bar_opts.no_more, opts.no_more = alt;
       cui_format_bar_ex(ui, "ref", &text, &opts));
  AT(cui_format_bar_opts.delete_question, 480, 22,
     opts.delete_question = alt ? "Remove selection?" : NULL;
     cui_format_bar_ex(ui, "ref", &text, &opts));
#define MENU(member, change)                                                           \
  AT(member, 290, 22, cui_text_style rows[] = {styles[0], styles[1]};                  \
     cui_format_bar_opts o = opts; o.styles = rows; change;                            \
     cui_format_bar_ex(ui, "ref", &text, &o))
  MENU(cui_text_style.name, rows[1].name = alt ? "Heading" : "Outline");
  MENU(cui_text_style.font, rows[1].font = alt ? CUI_FONT_BODY : CUI_FONT_MONO);
  MENU(cui_text_style.preview_size, rows[1].preview_size = alt ? 26 : 18);
  MENU(cui_format_bar_opts.style_count, o.style_count = alt ? 1 : 2);
  MENU(cui_format_bar_opts.footer, o.footer = alt ? "Document styles" : NULL);
  MENU(cui_format_bar_opts.footer_keys, o.footer_keys = alt ? "Alt 4" : NULL);
#undef MENU
}

static void emoji_canvas(cui_ctx *ui, cui_rect r, void *user) {
  (void)user;
  assert(r.w == 64 && r.h == 32);
  cui_draw_emoji(ui, "😀!", 4, r);
}

// Deliver a glyph rasterized by the font-backed context through the platform
// interface of a second context that has no font installed.
static bool platform_glyph(void *user, const char *text, int len, int px,
                           unsigned char *rgba) {
  int *calls = user;
  (*calls)++;
  assert(px == 32 && len == 4 && !memcmp(text, "😀", 4));
  for (int y = 0; y < px; y++) {
    memcpy(rgba + y * px * 4, surface[y], px * 4);
  }
  return true;
}

static void emoji_platform(void) {
  CuiEngine other;
  assert(zx_cui_engine_init(&other));
  int calls = 0;
  cui_set_platform(other.ui,
                   &(cui_platform_iface){.user = &calls, .draw_emoji = platform_glyph});
  for (int frame = 0; frame < 2; frame++) {
    zx_cui_engine_begin(&other, 64, 32, .016f, false);
    cui_emoji(other.ui, "😀", 32);
    zx_cui_engine_end(&other);
    zx_cui_engine_render(&other, pixels, 64, 32, sizeof pixels[0]);
    assert(calls == 1);
    for (int y = 0; y < 32; y++) {
      assert(!memcmp(surface[y], pixels[y], 32 * 4));
    }
  }
  zx_cui_engine_close(&other);
  puts("emoji-cache cui_platform_iface.draw_emoji");
}

static unsigned char *font_bytes(const char *path, size_t *size) {
  FILE *font = fopen(path, "rb");
  assert(font && !fseek(font, 0, SEEK_END));
  long length = ftell(font);
  assert(length > 0);
  rewind(font);
  unsigned char *bytes = malloc(length);
  assert(bytes && fread(bytes, 1, length, font) == (size_t)length);
  fclose(font);
  *size = (size_t)length;
  return bytes;
}

static float advance(cui_ctx *ui, cui_font font, const char *label) {
  return cui_measure_text(ui, font, 24, label, -1).width;
}

static void font_roles(cui_ctx *ui) {
  char path[1024];
  FILE *match = popen("fc-match -f '%{file}' 'DejaVu Sans Mono'", "r");
  assert(match && fgets(path, sizeof path, match) && !pclose(match));
  cui_font file = cui_font_load_file(ui, path);
  size_t length;
  unsigned char *bytes = font_bytes(path, &length);
  cui_font memory = cui_font_load_memory(ui, bytes, length, true);
  free(bytes);
  assert(file >= 0 && memory >= 0 && memory != file);
  float width = advance(ui, file, "WWWW");
  assert(width > 0 && advance(ui, memory, "iiii") == width);
  assert(advance(ui, CUI_FONT_BODY, "iiii") != width);
  // Lucide has no Latin text. Verify the explicit font takes priority over
  // the default search order for missing glyphs without replacing the icons.
  float icon = advance(ui, CUI_FONT_ICONS, CUI_ICON_PLUS);
  assert(icon > 0 && advance(ui, CUI_FONT_ICONS, "iiii") != width);
  cui_font_add_fallback(ui, CUI_FONT_ICONS, memory);
  assert(advance(ui, CUI_FONT_ICONS, "iiii") == width);
  assert(advance(ui, CUI_FONT_ICONS, CUI_ICON_PLUS) == icon);
  cui_font_set_role(ui, CUI_FONT_BODY, file);
  assert(advance(ui, CUI_FONT_BODY, "iiii") == width &&
         advance(ui, CUI_FONT_BODY, "WWWW") == width);
  puts("text-widths cui_font_load_memory cui_font_load_file cui_font_set_role "
       "cui_font_add_fallback");
}

static void emoji_fonts(cui_ctx *ui) {
  assert(cui_emoji_font_load_system(ui));
  assert(cui_emoji_supported(ui, "👍🏽", -1) && !cui_emoji_supported(ui, "A", 1));
  char path[1024];
  FILE *match = popen("fc-match -f '%{file}' 'Noto Color Emoji'", "r");
  assert(match && fgets(path, sizeof path, match) && !pclose(match));
  assert(cui_emoji_font_load_file(ui, path));
  assert(cui_emoji_supported(ui, "😀", -1));
  size_t length;
  unsigned char *bytes = font_bytes(path, &length);
  assert(!cui_emoji_font_load_memory(ui, bytes, 8, true));
  assert(cui_emoji_font_load_memory(ui, bytes, length, true));
  free(bytes);
  begin(8400);
  cui_emoji(ui, "😀", 32);
  cui_canvas(ui, "emoji", CUI_PX(64), CUI_PX(32), emoji_canvas, NULL, 0);
  finish();
  // The glyph centered in the wider canvas must match the component exactly.
  int yellow = 0;
  for (int y = 0; y < 32; y++) {
    assert(!memcmp(surface[y], surface[y + 32][16], 32 * 4));
    for (int x = 0; x < 32; x++) {
      const unsigned char *c = surface[y][x];
      yellow += c[0] > 200 && c[1] > 140 && c[2] < 100;
    }
  }
  assert(yellow > 100);
  puts("emoji-glyph cui_emoji_font_load_system cui_emoji_font_load_file "
       "cui_emoji_font_load_memory "
       "cui_emoji_supported cui_emoji cui_draw_emoji");
}

static void emoji_picker(cui_ctx *ui) {
  cui_input_mouse_leave(ui);
  cui_focus_id(ui, 0);
  int tone = 7;
  char recent[16] = "😀 🚀";
  recent[14] = '!';
  for (int frame = 0; frame < 10; frame++) {
    if (frame == 1 || frame == 2) {
      cui_input_mouse_move(ui, 100, 28);
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 1);
    } else if (frame == 3) {
      cui_input_text(ui, "thumbs up");
    } else if (frame == 5 || frame == 7) {
      cui_input_key(ui, CUI_KEY_ENTER, true, 0);
      cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    }
    begin(8500);
    const char *picked = cui_emoji_picker(ui, "choose", .height = 140, .tone = &tone,
                                          .recent = recent, .recent_cap = 14);
    assert(tone == 5 && recent[14] == '!');
    if (frame == 5 || frame == 7) {
      assert(picked && !strcmp(picked, "👍🏿"));
    } else {
      assert(!picked);
    }
    assert(!strcmp(recent, frame < 5 ? "😀 🚀" : "👍🏿 😀"));
    finish();
  }
  puts("emoji-search cui_emoji_picker cui_emoji_picker_ex cui_emoji_picker_opts "
       "cui_emoji_picker_opts.tone cui_emoji_picker_opts.recent "
       "cui_emoji_picker_opts.recent_cap");
}

static void emoji_layout(cui_ctx *ui) {
  const char *groups[] = {"History", "Faces", "People", "Wildlife", "Kitchen",
                          "Places",  "Games", "Things", "Signs",    "Flags"};
  cui_input_mouse_leave(ui);
  cui_focus_id(ui, 0);
  // The atlas rasterizes a limited number of new glyphs each frame.
  for (int i = 0; i < 12; i++) {
    begin(8600);
    assert(!cui_emoji_picker(ui, "symbols", .height = 160));
    finish();
  }
#define PICKER(field, value)                                                           \
  SHOW(cui_emoji_picker_opts.field, cui_emoji_picker_opts o = {.height = 160};         \
       if (alt) o.field = value; assert(!cui_emoji_picker_ex(ui, "symbols", &o)))
  PICKER(width, CUI_PX(280));
  PICKER(height, 80);
  PICKER(placeholder, "Find a face");
  PICKER(hint, "Choose a symbol");
  PICKER(group_names, groups);
  PICKER(no_search, true);
  PICKER(no_tone, true);
  PICKER(no_preview, true);
  PICKER(size, 30);
#undef PICKER
  for (int frame = 0; frame < 8; frame++) {
    if (frame == 1 || frame == 2) {
      cui_input_mouse_move(ui, 95, 25);
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 1);
    } else if (frame == 3) {
      cui_input_text(ui, "no-such-symbol");
    } else if (frame == 4) {
      cui_input_key(ui, CUI_KEY_ENTER, true, 0);
      cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    }
    begin(8700);
    assert(!cui_emoji_picker(ui, "empty", .height = 160,
                             .empty_text = frame == 6 ? "No results" : NULL));
    finish();
    if (frame >= 5) {
      check(frame - 5, "cui_emoji_picker_opts.empty_text");
    }
  }
}

static void canvas_base(cui_ctx *ui) {
  cui_canvas(ui, "art", CUI_PX(640), CUI_PX(320), NULL, NULL, 0);
}

static void canvas_controls(cui_ctx *ui) {
  bool grid = false;
  cui_canvas_toggle toggle = {CUI_ICON_GRID_3X3, "Grid", &grid};
  const float steps[] = {.6f, 1, 1.6f};
  cui_node_view view = {.zoom = 1};

  const struct {
    int y, event;
    float zoom, x, y_origin;
    bool grid;
  } clicks[] = {{87, CUI_CANVAS_ZOOMED, 1.6f, -192, -96, false},
                {87, 0, 1.6f, -192, -96, false},
                {118, CUI_CANVAS_ZOOMED, 1, 0, 0, false},
                {150, CUI_CANVAS_ZOOMED, .6f, 128, 64, false},
                {196, CUI_CANVAS_FIT | CUI_CANVAS_ZOOMED, 1.2f, 116, -32, false},
                {234, CUI_CANVAS_TOGGLED, 1.2f, 116, -32, true},
                {234, CUI_CANVAS_TOGGLED, 1.2f, 116, -32, false}};

  for (size_t i = 0; i < sizeof clicks / sizeof clicks[0]; i++) {
    for (int frame = 0; frame < 4; frame++) {
      cui_input_mouse_move(ui, 605, clicks[i].y);
      if (frame >= 2) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 2);
      }
      begin(8800);
      canvas_base(ui);
      int event = cui_canvas_controls(ui, "scale", &view, .steps = steps,
                                      .step_count = 3, .content = {20, 40, 300, 240},
                                      .toggles = &toggle, .toggle_count = 1);
      finish();
      assert(event == (frame == 3 ? clicks[i].event : 0));
    }
    assert(grid == clicks[i].grid && fabsf(view.zoom - clicks[i].zoom) < .001f);
    assert(fabsf(view.x - clicks[i].x) < .001f &&
           fabsf(view.y - clicks[i].y_origin) < .001f);
  }
  puts(
      "canvas-zoom cui_canvas_controls cui_canvas_controls_ex cui_canvas_controls_opts "
      "cui_canvas_controls_opts.steps cui_canvas_controls_opts.step_count "
      "cui_canvas_controls_opts.content "
      "cui_canvas_controls_opts.toggles cui_canvas_controls_opts.toggle_count "
      "cui_canvas_toggle "
      "cui_canvas_toggle.on CUI_CANVAS_ZOOMED CUI_CANVAS_FIT CUI_CANVAS_TOGGLED");
  cui_input_mouse_leave(ui);
  SHOW(cui_canvas_controls_opts.no_fit, canvas_base(ui);
       cui_canvas_controls(ui, "scale", &view, .no_fit = alt));
  SHOW(cui_canvas_controls_opts.start_side, canvas_base(ui);
       cui_canvas_controls(ui, "scale", &view, .start_side = alt));
  SHOW(cui_canvas_toggle.icon, toggle.icon = alt ? CUI_ICON_PLUS : CUI_ICON_GRID_3X3;
       canvas_base(ui);
       cui_canvas_controls(ui, "scale", &view, .toggles = &toggle, .toggle_count = 1));
  for (int pass = 0; pass < 3; pass++) {
    toggle.label = pass == 1 ? "Grid lines" : "Grid";
    for (int frame = 0; frame < 55; frame++) {
      cui_input_mouse_move(ui, 605, 234);
      begin(8900 + pass);
      canvas_base(ui);
      cui_canvas_controls(ui, "scale", &view, .toggles = &toggle, .toggle_count = 1);
      finish();
    }
    check(pass, "cui_canvas_toggle.label");
  }
}

void drawing(void) {
  assert(zx_cui_engine_init(&engine));
  scale(&engine);
  images(&engine);
  shapes(&engine);
  cui_set_reduced_motion(engine.ui, true);
  bars(&engine);
  lines(&engine);
  shares(&engine);
  dots(&engine);
  marquee();
  dot_details(engine.ui);
  track(&engine);
  axes(&engine);
  display(&engine);
  bands(&engine);
  readout(&engine);
  hex_editor(&engine);
  hex_layout(engine.ui);
  capacity_meter(engine.ui);
  curve_editor(engine.ui);
  gradient_editor(engine.ui);
  format_bar(engine.ui);
  format_layout(engine.ui);
  emoji_fonts(engine.ui);
  emoji_platform();
  emoji_picker(engine.ui);
  emoji_layout(engine.ui);
  canvas_controls(engine.ui);
  font_roles(engine.ui);
  zx_cui_engine_close(&engine);
}
