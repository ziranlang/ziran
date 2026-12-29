#include "scenes.h"

static void avatars(cui_ctx *ui) {
  const char *paths[] = {"draft.txt", "profile.png"};
  const unsigned char pixel[] = {224, 40, 86, 255};
  assert(cui_write_png(paths[1], pixel, 1, 1, 4));
  cui_texture image = 0;
  for (int f = 0; f < 4; f++) {
    if (f == 1) {
      cui_input_file_drop(ui, paths, 2, 22, 22);
    }
    cui_input_mouse_move(ui, 22, 22);
    if (f >= 2) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
    }
    begin(2);
    int result = cui_avatar_upload(ui, "upload", "Ada", &image, 64);
    finish();
    assert(result == (f == 1 ? 1 : f == 3 ? -1 : 0));
    assert(!!image == (f > 0));
  }
  assert(!remove(paths[1]));
  for (int f = 0; f < 3; f++) {
    if (f) {
      cui_input_file_drop(ui, paths, 2, 22, 22);
    }
    begin(3);
    int count = cui_dropzone(ui, "photos", .accept = f == 1 ? "png" : "txt");
    assert(count == !!f);
    if (f) {
      assert(!strcmp(cui_dropped_file(ui, 0), paths[f == 1]));
    }
    finish();
  }
  puts("upload cui_dropzone_opts.accept cui_avatar_upload");
  cui_input_mouse_move(ui, 700, 310);
  SHOW(cui_image_opts,
       cui_image(ui, image, .width = CUI_PX(alt ? 80 : 30), .height = CUI_PX(50)));
  SHOW(cui_avatar_opts.image, cui_avatar(ui, "Ada", .image = alt ? image : 0));
  SHOW(cui_chat_opts.avatar,
       cui_chat_message(ui, "Hello", .author = "Ada", .last_in_group = true,
                        .avatar = alt ? image : 0));
  SHOW(cui_presence_user.avatar,
       cui_presence_user person = {.name = "Ada", .avatar = alt ? image : 0};
       cui_presence(ui, "here", &person, 1, 3, 48));
  SHOW(cui_user_menu_opts.avatar,
       cui_user_menu(ui, "Ada", .avatar = alt ? image : 0){});
  cui_image_destroy(ui, image);
}

static void messages(cui_ctx *ui) {
  SHOW(cui_chat_divider, cui_chat_divider(ui, alt ? "Today" : "Yesterday"));
  float levels[] = {0.1f, 0.95f, 0.5f, 0.76f};
  SHOW(cui_voice_note.count,
       cui_voice_note n = {.levels = levels, .count = alt ? 4 : 2, .duration = 8};
       cui_voice_note(ui, "clip", &n));
  SHOW(cui_voice_note.levels, cui_voice_note n = {.levels = alt ? levels : levels + 1,
                                                  .count = 3,
                                                  .duration = 8};
       cui_voice_note(ui, "clip", &n));
  HOVER(cui_source.snippet, 410, 10,
        cui_source src = {"Docs", "https://ziran-lang.org", alt ? "Read more" : NULL};
        cui_citation(ui, 1, &src));
  puts("reference cui_citation");
  cui_viz_item parts[] = {{.label = "Notes", .value = 30},
                          {.label = "Files", .value = 10}};
  HOVER(cui_context_opts.parts, 15, 10,
        cui_context_meter(ui, "limit", 40, 100, .parts = alt ? parts : parts + 1,
                          .part_count = 1));
  HOVER(cui_context_opts.part_count, 15, 10,
        cui_context_meter(ui, "limit", 40, 100, .parts = parts,
                          .part_count = alt ? 2 : 1));
}

static void documents(cui_ctx *ui) {
  for (int mode = 0; mode < 3; mode++) {
    for (int f = 0; f < 5; f++) {
      cui_input_mouse_move(ui, f ? 10 : 720, f ? 10 : 330);
      if (f == 2 || f == 3) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      begin(100 + mode);
      cui_markdown_result r = cui_markdown(
          ui, "doc", mode == 2 ? "- [ ] Publish" : "[Open](https://ziran-lang.org)",
          .fit_content = mode == 1);
      if (f >= 2) {
        cui_rect box = cui_last_rect(ui);
        assert(r.height == box.h && r.height > 0);
        if (mode < 2) {
          assert(mode ? box.w < 100 : box.w == W);
          assert(r.hovered_link && !strcmp(r.hovered_link, "https://ziran-lang.org"));
          assert(!!r.link == (f == 3));
          if (r.link) {
            assert(!strcmp(r.link, r.hovered_link));
          }
        } else {
          assert(r.task_line == (f == 3 ? 1 : 0));
        }
      }
      cui_markdown_result out = {.height = -1};
      cui_chat_message(ui, "**Bold**", .markdown = true, .markdown_result = &out);
      if (f >= 2) {
        assert(out.height > 0 && out.task_offset == -1);
      }
      finish();
    }
  }
  puts("markup cui_markdown_opts.fit_content cui_markdown_result.height "
       "cui_markdown_result.hovered_link cui_markdown_result.link "
       "cui_markdown_result.task_line cui_chat_opts.markdown_result");
#define TOC(field, v)                                                                  \
  SHOW(                                                                                \
      cui_toc_item.field,                                                              \
      cui_toc_item items[] = {{"Intro", "intro", 0}, {"Examples", "examples", 1}};     \
      if (alt) items[1].field = v;                                                     \
      cui_scroll(ui, .id = "book", .height = CUI_PX(100)) {                            \
        cui_toc_anchor(ui, "examples");                                                \
        cui_button(ui, "Next");                                                        \
      } cui_toc(ui, "book", items, 2))
  TOC(title, "Reference");
  TOC(level, 3);
  TOC(anchor, "missing");
  puts("contents cui_toc cui_toc_item cui_toc_anchor");
}

void multimedia(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  avatars(engine.ui);
  messages(engine.ui);
  documents(engine.ui);
  zx_cui_engine_close(&engine);
}
