#include "scenes.h"
#include <math.h>

static void track_scenes(cui_ctx *ui) {
  cui_curve_key keys[3] = {{.x = 1}, {.x = 3}}, shifted[2] = {{.x = 2}, {.x = 3}};
  bool selected[3] = {false, true}, clear[3] = {0};
  cui_timeline_clip clips[] = {{1, 4, 0, "Music", false}, {6, 8, 0, "Outro", false}};
  cui_timeline_clip other[] = {{2, 3, 0, "FX", false}, {7, 8, 0, "Out", false}};
  cui_timeline_track group = {.name = "Sound",
                              .keys = keys,
                              .key_count = 2,
                              .key_capacity = 3,
                              .key_selected = selected};
  cui_timeline_track audio = {
      .name = "Mix", .depth = 1, .clips = clips, .clip_count = 2};
  cui_timeline_track tracks[] = {group, audio};
  float t = 2, lo = 1, hi = 9;
#define TRACK(index, field, value)                                                     \
  SHOW(cui_timeline_track.field, cui_timeline_track rows[] = {group, audio};           \
       if (alt) rows[index].field = value;                                             \
       cui_timeline_editor(ui, "edit", rows, 2, &t, .toggles = true))
  TRACK(0, name, "Volume");
  TRACK(0, icon, CUI_ICON_PLUS);
  TRACK(1, depth, 0);
  TRACK(0, collapsed, true);
  TRACK(0, muted, true);
  TRACK(0, locked, true);
  TRACK(0, color, 4);
  TRACK(0, keys, shifted);
  TRACK(0, key_count, 1);
  TRACK(0, key_selected, clear);
  TRACK(1, clips, other);
  TRACK(1, clip_count, 1);
#define CLIP(field, value)                                                             \
  SHOW(cui_timeline_clip.field, cui_timeline_clip clip = clips[0];                     \
       if (alt) clip.field = value;                                                    \
       cui_timeline_track row = {.clips = &clip, .clip_count = 1};                     \
       cui_timeline_editor(ui, "edit", &row, 1, &t))
  CLIP(start, 2);
  CLIP(end, 5);
  CLIP(name, "Voice");
  CLIP(selected, true);
#define EDIT(field, value)                                                             \
  SHOW(cui_timeline_editor_opts.field,                                                 \
       cui_timeline_editor_opts o = {.in = &lo, .out = &hi};                           \
       if (alt) o.field = value;                                                       \
       cui_timeline_editor_ex(ui, "edit", tracks, 2, &t, &o))
  EDIT(start, -2);
  EDIT(end, 6);
  EDIT(fps, 12);
  EDIT(ruler, CUI_TIMELINE_SECONDS);
  EDIT(in, NULL);
  EDIT(out, NULL);
  EDIT(width, CUI_PX(550));
  EDIT(height, 220);
  EDIT(row_height, 44);
  EDIT(track_width, 230);
  cui_input_mouse_move(ui, 169, 42);
  EDIT(toggles, true);
  cui_input_mouse_move(ui, -1, -1);
  SHOW(cui_timeline_view.start, cui_timeline_view view = {alt ? 1 : 0, 8, 0};
       cui_timeline_editor(ui, "edit", tracks, 2, &t, .view = &view));
  SHOW(cui_timeline_view.end, cui_timeline_view view = {0, alt ? 6 : 9, 0};
       cui_timeline_editor(ui, "edit", tracks, 2, &t, .view = &view));
  SHOW(cui_timeline_view.scroll, cui_timeline_view view = {0, 10, alt ? 22 : 0};
       cui_timeline_track rows[] = {group, audio, group, audio, group, audio};
       cui_timeline_editor(ui, "edit", rows, 6, &t, .view = &view, .height = 90));
  puts("timeline-data cui_timeline_view cui_timeline_editor_opts.view "
       "cui_timeline_track cui_timeline_clip cui_timeline_editor "
       "cui_timeline_editor_ex cui_timeline_editor_opts");
  const cui_timeline_ruler modes[] = {CUI_TIMELINE_FRAMES, CUI_TIMELINE_SECONDS,
                                      CUI_TIMELINE_TIMECODE};
  static unsigned char ruler[3][28][W][4];
  for (int i = 0; i < 3; i++) {
    for (int f = 0; f < 2; f++) {
      begin(9000 + i);
      cui_timeline_editor(ui, "edit", tracks, 2, &t, .ruler = modes[i]);
      finish();
    }
    memcpy(ruler[i], surface, sizeof ruler[i]);
    for (int j = 0; j < i; j++) {
      assert(memcmp(ruler[i], ruler[j], sizeof ruler[i]));
    }
  }
  puts("timeline-ruler cui_timeline_ruler CUI_TIMELINE_FRAMES CUI_TIMELINE_SECONDS "
       "CUI_TIMELINE_TIMECODE");
}

static void manipulate(cui_ctx *ui);

void timeline(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  track_scenes(engine.ui);
  manipulate(engine.ui);
  zx_cui_engine_close(&engine);
}

static void manipulate(cui_ctx *ui) {
  // The test layout has a 184px track list, 10px axis insets and a 616px plot.
  enum { KEY, TRIM, LOCK, SNAP, FREE, ADD, FULL };

  const int xs[] = {348, 348, 169, 374, 451, 600, 670};
  const int ys[] = {42, 68, 42, 12, 12, 42, 42};
  for (int action = KEY; action <= FULL; action++) {
    cui_curve_key keys[2] = {{.x = 2, .y = 1}};
    bool selected[2] = {0};
    cui_timeline_clip clip = {2, 6, 1, "Sound", false};
    cui_timeline_track rows[] = {{.name = "Pitch",
                                  .keys = keys,
                                  .key_selected = selected,
                                  .key_count = 1,
                                  .key_capacity = action == FULL ? 1 : 2},
                                 {.name = "Music", .clips = &clip, .clip_count = 1}};
    int track = -1, key = -1;
    float t = 0;
    cui_timeline_view view = {0};
    for (int f = 0; f <= 6; f++) {
      int x = xs[action] + ((action == KEY || action == TRIM) && f >= 3 ? 77 : 0);
      cui_input_mouse_move(ui, x, ys[action]);
      if (action >= ADD) {
        if (f >= 2 && f <= 5) {
          cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2 == 0);
        }
      } else if (f == 2 || f == 4) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      if (f >= 5 && action <= LOCK) {
        cui_input_key(ui, action == LOCK ? CUI_KEY_SPACE : CUI_KEY_DELETE, f == 5, 0);
      }
      begin(9100 + action);
      cui_timeline_editor_result r = cui_timeline_editor(
          ui, "track", rows, 2, &t, .end = 8, .fps = 4, .current_track = &track,
          .current_key = &key, .view = &view, .toggles = true,
          .free_drag = action == FREE);
      finish();
      assert(view.start == 0 && view.end == 8 && r.view_changed == (f == 0));
      assert(r.current_track == track && r.current_key == key);
      if (f == 1) {
        assert(!r.changed && !r.time_changed && !r.selection_changed);
        assert(r.hovered_track == (action == KEY ? 0 : -1) &&
               r.hovered_key == (action == KEY ? 0 : -1));
      }
      if (action == KEY) {
        if (f == 2) {
          assert(r.selection_changed && selected[0] && track == 0 && key == 0);
        }
        if (f == 3) {
          assert(r.changed && r.keys_moved && keys[0].x == 3);
        }
        if (f == 5) {
          assert(r.removed_keys == 1 && r.removed_clips == 0 && rows[0].key_count == 0);
        }
      } else if (action == TRIM) {
        if (f == 2) {
          assert(clip.selected && track == 1 && key == -1);
        }
        if (f == 3) {
          assert(r.changed && r.clip_track == 1 && r.clip == 0 && clip.start == 3 &&
                 clip.offset == 2 && clip.end == 6);
        }
        if (f == 5) {
          assert(r.removed_keys == 0 && r.removed_clips == 1 &&
                 rows[1].clip_count == 0);
        }
      } else if (action == LOCK) {
        assert(r.toggled == (f == 2 ? 0 : -1) && rows[0].locked == (f >= 2));
        assert(r.play_toggled == (f == 5));
      } else if (action == SNAP || action == FREE) {
        assert(r.scrubbing == (f == 2 || f == 3));
        assert(r.time_changed == (f == 2));
        if (f >= 2) {
          assert(fabsf(t - (action == SNAP ? 2.25f : 257.f / 77.f)) < .001f);
        }
      } else {
        bool added = action == ADD && f == 4;
        assert(r.added_track == (added ? 0 : -1) && r.added_key == (added ? 1 : -1));
        assert(rows[0].key_count == (action == ADD && f >= 4 ? 2 : 1));
        if (added) {
          assert(selected[1] && keys[1].x == 5.25f);
        }
      }
    }
  }
  puts(
      "timeline-edit cui_timeline_editor_result cui_timeline_clip.offset "
      "cui_timeline_track.key_capacity cui_timeline_editor_opts.current_track "
      "cui_timeline_editor_opts.current_key cui_timeline_editor_opts.free_drag "
      "cui_timeline_editor_result.changed cui_timeline_editor_result.time_changed "
      "cui_timeline_editor_result.scrubbing cui_timeline_editor_result.play_toggled "
      "cui_timeline_editor_result.selection_changed "
      "cui_timeline_editor_result.view_changed cui_timeline_editor_result.keys_moved "
      "cui_timeline_editor_result.added_track cui_timeline_editor_result.added_key "
      "cui_timeline_editor_result.removed_keys "
      "cui_timeline_editor_result.removed_clips cui_timeline_editor_result.clip_track "
      "cui_timeline_editor_result.clip cui_timeline_editor_result.toggled "
      "cui_timeline_editor_result.current_track cui_timeline_editor_result.current_key "
      "cui_timeline_editor_result.hovered_track "
      "cui_timeline_editor_result.hovered_key");
}
