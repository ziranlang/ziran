#include "scenes.h"

// An asymmetric, translucent texture makes zoom, cropping and alpha visible.
static cui_texture texture(cui_ctx *ui, bool flip) {
  static unsigned char pixels[128][256][4];
  for (int y = 0; y < 128; y++) {
    for (int x = 0; x < 256; x++) {
      unsigned char *p = pixels[y][x];
      p[0] = flip ? 255 - x : x;
      p[1] = 2 * y;
      p[2] = flip ? 90 : 200;
      p[3] = x < 100 ? 125 : 255;
    }
  }
  cui_texture image = cui_image_create(ui, 256, 128, pixels);
  assert(image);
  return image;
}

static void photos(cui_ctx *ui, cui_texture left, cui_texture right) {
#define VIEW(field, v)                                                                 \
  SHOW(cui_image_viewer_opts.field, cui_image_viewer_opts o = {0};                     \
       if (alt) o.field = v; cui_image_view view = {8, 128, 64};                       \
       cui_image_viewer_ex(ui, "view", left, 256, 128, &view, &o))
  VIEW(width, CUI_PX(400));
  VIEW(height, CUI_PX(205));
  VIEW(max_zoom, 4);
  VIEW(no_toolbar, true);
  VIEW(checkerboard, true);
#define PAN(field, v)                                                                  \
  SHOW(cui_image_view.field, cui_image_view view = {8, 128, 64};                       \
       if (alt) view.field = v; cui_image_viewer(ui, "pan", left, 256, 128, &view))
  PAN(zoom, 5);
  PAN(cx, 155);
  PAN(cy, 80);
  puts("photo-view cui_image_viewer cui_image_viewer_ex cui_image_viewer_opts "
       "cui_image_view");
#define CROP(field, v)                                                                 \
  SHOW(cui_cropper_opts.field, cui_cropper_opts o = {0}; if (alt) o.field = v;         \
       cui_rect rect = {0}; cui_cropper_ex(ui, "crop", left, 256, 128, &rect, &o))
  CROP(width, CUI_PX(430));
  CROP(height, CUI_PX(240));
  CROP(aspect, 1.5f);
  CROP(round, true);
  for (int i = 0; i < 3; i++) {
    cui_rect rect = {0};
    begin(790 + i);
    cui_cropper(ui, "aspect", left, 256, 128, &rect, .aspect = i == 0 ? 1.5f : 4.f,
                .round = i == 2);
    finish();
    assert(rect.w == (i == 0 ? 192 : i == 1 ? 256 : 128));
    assert(rect.h == (i == 1 ? 64 : 128));
    assert(2 * rect.x + rect.w == 256 && 2 * rect.y + rect.h == 128);
  }
  for (int pass = 0; pass < 2; pass++) {
    cui_rect crop = {0};
    for (int f = 0; f < 5; f++) {
      cui_input_mouse_move(ui, f >= 3 ? 160 : 664, 180);
      if (f == 2 || f == 4) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      begin(800 + pass);
      bool changed =
          cui_cropper(ui, "rect", left, 256, 128, &crop, .width = CUI_PX(820),
                      .height = CUI_PX(284), .min_size = pass ? 64 : 24);
      finish();
      if (f == 1) {
        assert(crop.x == 0 && crop.y == 0 && crop.w == 256 && crop.h == 128);
      }
      if (f == 3) {
        assert(changed);
      }
    }
    assert(crop.w == (pass ? 64 : 24) && crop.h == 128 && crop.x == 0);
  }
  puts("crop-size cui_cropper cui_cropper_ex cui_cropper_opts "
       "cui_cropper_opts.min_size");
  cui_input_mouse_move(ui, -1, -1);
#define WIPE(field, v)                                                                 \
  SHOW(cui_compare_opts.field, cui_compare_opts o = {0}; if (alt) o.field = v;         \
       float pos = .4f;                                                                \
       cui_image_compare(ui, "compare", left, right, &pos, .field = o.field))
  WIPE(width, CUI_PX(480));
  WIPE(height, 150);
  WIPE(before_label, "Draft");
  WIPE(after_label, "Final");
  WIPE(aspect, 2);
  puts("wipe-labels cui_image_compare cui_image_compare_ex cui_compare_opts");
#define RESULT(field, v)                                                               \
  SHOW(cui_result_card_opts.field,                                                     \
       cui_result_card_opts o = {.image_w = 256, .image_h = 128, .badge = "New"};      \
       if (alt) o.field = v; cui_result_card_ex(ui, "card", left, "Photo", &o))
  RESULT(caption, "Sunset");
  RESULT(badge, "Ready");
  RESULT(badge_tone, CUI_TONE_DANGER);
  RESULT(image_w, 128);
  RESULT(image_h, 256);
  RESULT(width, CUI_PX(225));
  RESULT(aspect, .7f);
  SHOW(cui_result_card, cui_result_card(ui, "card", alt ? right : left, "Photo"));
  puts("photo-card cui_result_card_ex cui_result_card_opts");
  SHOW(cui_now_playing.art,
       cui_now_playing song = {.title = "Music", .art = alt ? right : left};
       cui_now_playing(ui, "song", &song));
}

static void people(cui_ctx *ui, cui_texture pic) {
  cui_live_user person = {.name = "Ada", .x = 90, .y = 65, .tone = CUI_TONE_SUCCESS};
#define POINTER(field, v)                                                              \
  SHOW(cui_live_user.field, cui_live_user user = person; if (alt) user.field = v;      \
       cui_image(ui, pic, .width = CUI_PX(600), .height = CUI_PX(300));                \
       cui_live_cursors(ui, "cursors", &user, 1))
  POINTER(name, "Grace");
  POINTER(x, 155);
  POINTER(y, 142);
  POINTER(tone, CUI_TONE_DANGER);
  POINTER(color, CUI_RGB(0x5511dd));
  POINTER(says, "Hello");
  POINTER(away, true);
  SHOW(cui_live_cursors_opts.view, cui_node_view v = {10, 20, 2};
       cui_image(ui, pic, .width = CUI_PX(600), .height = CUI_PX(300));
       cui_live_cursors(ui, "cursors", &person, 1, .view = alt ? &v : NULL));
  cui_set_reduced_motion(ui, false);
  SHOW(cui_live_cursors_opts.no_glide, cui_live_user user = person;
       if (frame) user.x = 210;
       cui_image(ui, pic, .width = CUI_PX(600), .height = CUI_PX(300));
       cui_live_cursors(ui, "cursors", &user, 1, .no_glide = alt));
  cui_set_reduced_motion(ui, true);
  puts("cursor-overlay cui_live_user cui_live_cursors_opts cui_live_cursors "
       "cui_live_cursors_ex");
  cui_live_user users[] = {person, {.name = "Grace"}, {.name = "Max"}};
  SHOW(cui_live_user.speaking, users[0].speaking = alt;
       cui_presence_pill(ui, "pill", users, 3));
  SHOW(cui_live_user.avatar, users[0].avatar = alt ? pic : 0;
       cui_presence_pill(ui, "pill", users, 3));
  SHOW(cui_presence_pill_opts.size,
       cui_presence_pill(ui, "pill", users, 3, .size = alt ? 55 : 28));
  SHOW(cui_presence_pill_opts.max_visible,
       cui_presence_pill(ui, "pill", users, 3, .max_visible = alt ? 1 : 3));
  puts("speaker-avatars cui_presence_pill cui_presence_pill_ex cui_presence_pill_opts");
}

void photograph(void) {
  assert(zx_cui_engine_init(&engine));
  cui_ctx *ui = engine.ui;
  cui_set_reduced_motion(ui, true);
  cui_texture a = texture(ui, false), b = texture(ui, true);
  photos(ui, a, b);
  people(ui, a);
  cui_image_destroy(ui, a);
  cui_image_destroy(ui, b);
  zx_cui_engine_close(&engine);
}
