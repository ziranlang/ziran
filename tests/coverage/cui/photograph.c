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

static void slides(cui_ctx *ui, cui_texture image);
static void display_text(cui_ctx *ui);

void photograph(void) {
  assert(zx_cui_engine_init(&engine));
  cui_ctx *ui = engine.ui;
  cui_set_reduced_motion(ui, true);
  cui_texture a = texture(ui, false), b = texture(ui, true);
  photos(ui, a, b);
  people(ui, a);
  slides(ui, a);
  display_text(ui);
  cui_image_destroy(ui, a);
  cui_image_destroy(ui, b);
  zx_cui_engine_close(&engine);
}

static void deck(cui_ctx *ui, cui_texture image, int *index, cui_carousel_opts o) {
  cui_carousel(ui, "tour", 3, index, .height = o.height, .gap = o.gap, .loop = o.loop,
               .no_dots = o.no_dots, .no_arrows = o.no_arrows,
               .auto_advance = o.auto_advance) {
    for (int k = 0; k < 3; k++) {
      cui_carousel_slide(ui) {
        cui_image(ui, image, .width = CUI_FILL, .height = CUI_FILL,
                  .tint = k == 1 ? CUI_RGB(0x77ddff) : CUI_RGB(0xffffff));
      }
    }
  }
}

static void slides(cui_ctx *ui, cui_texture image) {
  cui_input_mouse_move(ui, 200, 100);
#define DECK(field, v)                                                                 \
  SHOW(cui_carousel_opts.field, int index = 1; cui_carousel_opts o = {0};              \
       if (alt) o.field = v; deck(ui, image, &index, o))
  DECK(height, 150);
  DECK(no_arrows, true);
  DECK(no_dots, true);
  for (int pass = 0; pass < 3; pass++) {
    int index = 0;
    for (int f = 0; f < 4; f++) {
      cui_input_mouse_move(ui, f == 3 ? 250 : 600, 80);
      if (f == 2) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
      }
      begin(920 + pass);
      deck(ui, image, &index, (cui_carousel_opts){.gap = pass == 1 ? 90 : 8});
      finish();
    }
    check(pass, "cui_carousel_opts.gap");
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    begin(920 + pass);
    deck(ui, image, &index, (cui_carousel_opts){0});
    finish();
  }
  for (int wrap = 0; wrap <= 1; wrap++) {
    int index = 2;
    for (int f = 0; f < 4; f++) {
      cui_input_mouse_move(ui, 300, 80);
      if (f == 2) {
        cui_input_scroll(ui, 1, 0);
      }
      begin(930 + wrap);
      deck(ui, image, &index, (cui_carousel_opts){.loop = wrap});
      finish();
      assert(index == (wrap && f >= 2 ? 0 : 2));
    }
  }
  for (int timed = 0; timed <= 1; timed++) {
    int index = 0;
    for (int f = 0; f < 8; f++) {
      cui_input_mouse_move(ui, f < 6 ? 300 : -1, 80);
      begin(940 + timed);
      deck(ui, image, &index, (cui_carousel_opts){.auto_advance = timed ? .06f : 0});
      finish();
      assert(index == (timed && f >= 6));
    }
  }
  puts("slide-nav cui_carousel_opts.loop cui_carousel_opts.auto_advance "
       "cui_carousel_opts cui_carousel cui_carousel_begin cui_carousel_end "
       "cui_carousel_slide cui_carousel_slide_begin cui_carousel_slide_end");
#define STACK(field, v)                                                                \
  SHOW(                                                                                \
      cui_card_stack_opts.field,                                                       \
      cui_card_stack_opts o = {.width = CUI_PX(330), .height = 160, .visible = 3};     \
      if (alt) o.field = v; cui_card_stack_begin(ui, "cards", 3, &o);                  \
      for (int i = 0; i < 3; i++) cui_card_stack_item(ui, i) {                         \
        cui_image(ui, image, .width = CUI_FILL, .height = CUI_FILL);                   \
      } assert(cui_card_stack_end(ui) == 0))
  STACK(width, CUI_PX(450));
  STACK(height, 240);
  STACK(visible, 1);
  puts("card-depth cui_card_stack_opts cui_card_stack_begin cui_card_stack_end "
       "cui_card_stack_item cui_card_stack_item_begin cui_card_stack_item_end");
}

static void display_text(cui_ctx *ui) {
  const char *text = "Quiet morning by the river";
  const char *words[] = {"First", "Next"};
#define FX(field, v)                                                                   \
  SHOW(cui_text_fx_opts.field, cui_text_fx_opts o = {.width = CUI_PX(100)};            \
       if (alt) o.field = v; cui_shimmer_text_ex(ui, text, &o))
  FX(font, CUI_FONT_MEDIUM);
  FX(size, 26);
  FX(width, CUI_PX(370));
  FX(nowrap, true);
  SHOW(cui_shimmer_text, cui_shimmer_text(ui, alt ? "Sky" : "Water"));
  SHOW(cui_text_reveal, cui_text_reveal(ui, "reveal", alt ? "Hidden" : "Shown"));
  SHOW(cui_word_rotate, words[0] = alt ? "Changed" : "First";
       cui_word_rotate(ui, "rotate", words, 2, 4));
  SHOW(cui_number_roll, cui_number_roll(ui, "count", alt ? "21" : "97"));
  puts("type-effects cui_text_fx_opts cui_shimmer_text_ex cui_text_reveal_ex "
       "cui_word_rotate_ex cui_number_roll_ex");
#define GRAD(field, v)                                                                 \
  SHOW(cui_gradient_text_opts.field, cui_gradient_text_opts o = {0};                   \
       if (alt) o.field = v; cui_gradient_text(ui, text, .field = o.field))
  GRAD(font, CUI_FONT_DISPLAY);
  GRAD(size, 28);
  GRAD(width, CUI_PX(90));
  GRAD(from, CUI_RGB(0x22aa55));
  GRAD(to, CUI_RGB(0x7733ee));
  static unsigned char samples[3][64][W][4];
  const cui_font roles[] = {CUI_FONT_BODY, CUI_FONT_MEDIUM, CUI_FONT_DISPLAY};
  for (int i = 0; i < 3; i++) {
    begin(960 + i);
    cui_text(ui, text, .font = roles[i], .size = 32);
    finish();
    memcpy(samples[i], surface, sizeof samples[i]);
    for (int j = 0; j < i; j++) {
      assert(memcmp(samples[i], samples[j], sizeof samples[i]));
    }
  }
  puts("font-shapes cui_font CUI_FONT_BODY CUI_FONT_MEDIUM CUI_FONT_DISPLAY");
  cui_set_reduced_motion(ui, false);
  SHOW(cui_gradient_text_opts.animate,
       cui_gradient_text(ui, text, .from = CUI_RGB(0xff0022), .to = CUI_RGB(0x2244ff),
                         .animate = alt));
  SHOW(cui_text_fx_opts.caret,
       cui_typewriter(ui, "type", text, .speed = 85, .caret = alt));
  puts("gradient-lettering cui_gradient_text_opts cui_gradient_text "
       "cui_gradient_text_ex");
}
