#include "engine.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void search(void) {
  cui_regex_match m;
  const char *error = NULL;
  const char *text = "skip\nÁX:42\ntail";
  const char *pat = "^(?<key>.x):(\\d+)(z)?$";
  int flags = CUI_REGEX_ICASE | CUI_REGEX_MULTILINE;
  assert(cui_regex_search(pat, flags, text, -1, 0, &m, &error) == 1);
  assert(m.start == 5 && m.end == 11 && m.groups == 3);
  assert(!strcmp(m.group_name[1], "key") && !m.group_name[2][0]);
  assert(m.group_start[1] == 5 && m.group_end[1] == 8);
  assert(m.group_start[2] == 9 && m.group_end[2] == 11);
  assert(m.group_start[3] == -1 && m.group_end[3] == -1);
  assert(!cui_regex_search(pat, CUI_REGEX_ICASE, text, -1, 0, &m, &error));
  assert(!cui_regex_search(pat, CUI_REGEX_MULTILINE, text, -1, 0, &m, &error));
  assert(!cui_regex_search(pat, flags, text, -1, 6, &m, &error));
  assert(!cui_regex_search("p.t", 0, "p\nt", 3, 0, &m, &error));
  assert(cui_regex_search("p.t", CUI_REGEX_DOTALL, "p\nt", 3, 0, &m, &error) == 1);
  assert(cui_regex_search("(a)(b)(c)(d)(e)(f)(g)(h)(i)", 0, "abcdefghi", 9, 0, &m,
                          &error) == 1);
  assert(m.groups == CUI_REGEX_GROUPS - 1 && m.group_end[CUI_REGEX_GROUPS - 1] == 9);
  assert(cui_regex_search("[", 0, text, -1, 0, &m, &error) == -1 && error && *error);
  puts("capture cui_regex_search cui_regex_match cui_regex_match.start "
       "cui_regex_match.end cui_regex_match.groups cui_regex_match.group_name "
       "cui_regex_match.group_start cui_regex_match.group_end CUI_REGEX_ICASE "
       "CUI_REGEX_MULTILINE CUI_REGEX_DOTALL CUI_REGEX_GROUPS");
}

static unsigned char pixels[180][480][4];

static void finish(CuiEngine *e) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, pixels, 480, 180, sizeof pixels[0]);
}

static void key(cui_ctx *ui, cui_id id, cui_key k) {
  cui_focus_id(ui, id);
  cui_input_key(ui, k, true, 0);
  cui_input_key(ui, k, false, 0);
}

static void waveform(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float levels[] = {1, 1, CUI_VOICE_SILENT, NAN, .25f, .5f};
  float out[3];
  assert(cui_voice_resample(levels, 6, out, 3) == 3);
  assert(out[0] == 1 && out[1] == -1 && out[2] == .5f);
  assert(!cui_voice_resample(levels, 6, NULL, 3));
  uint8_t owners[] = {CUI_VOICE_YOU, CUI_VOICE_REPLY};
  unsigned char colors[2][4];
  for (int i = 0; i < 4; i++) {
    zx_cui_engine_begin(e, 480, 180, .016f, false);
    cui_voice_owner owner = i == 1 ? CUI_VOICE_REPLY : CUI_VOICE_YOU;
    assert(!cui_voice_wave(ui, "voices", levels, 2, .clip = true, .pitch = 8,
                           .width = CUI_PX(160), .owner = owner,
                           .owners = i == 2 ? owners : NULL,
                           .color = i == 3 ? CUI_RGB(0xb4214f) : CUI_TRANSPARENT));
    cui_id id = cui_last_id(ui);
    finish(e);
    cui_rect r = cui_get_rect(ui, id);
    assert(r.w == 160 && r.h == 112);
    if (i < 2) {
      memcpy(colors[i], pixels[24][4], 4);
    }
    if (i == 2) {
      assert(memcmp(colors[0], colors[1], 4));
      assert(!memcmp(colors[0], pixels[24][4], 4));
      assert(!memcmp(colors[1], pixels[24][156], 4));
    }
    if (i == 3) {
      assert(!memcmp(pixels[24][4], "\xb4\x21\x4f\xff", 4));
    }
  }
  float progress = .25f;
  cui_id id = 0;
  for (int i = 0; i < 3; i++) {
    if (i) {
      key(ui, id, CUI_KEY_RIGHT);
    }
    zx_cui_engine_begin(e, 480, 180, .016f, false);
    assert(cui_voice_wave(ui, "seek", levels, 6, .progress = &progress,
                          .step = .125f) == (i != 0));
    id = cui_last_id(ui);
    finish(e);
    assert(progress == .25f + .125f * i);
  }
  puts("wave cui_voice_resample CUI_VOICE_SILENT cui_voice_wave cui_voice_wave_ex "
       "cui_voice_wave_opts cui_voice_wave_opts.progress cui_voice_wave_opts.step "
       "cui_voice_wave_opts.pitch cui_voice_wave_opts.width cui_voice_wave_opts.clip "
       "cui_voice_wave_opts.color cui_voice_wave_opts.owner cui_voice_wave_opts.owners "
       "cui_voice_owner CUI_VOICE_YOU CUI_VOICE_REPLY");
}

static void note(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float levels[] = {1, 0, 1};
  cui_voice_note n = {.levels = levels, .count = 3, .position = 2, .duration = 8};
  cui_id wave = 0;
  for (int i = 0; i < 10; i++) {
    if (i > 0 && i < 9) {
      zx_cui_engine_pointer(
          e, &(CuiPointerEvent){.action = i % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                                .has_position = true,
                                .x = i <= 2 ? 176 : 455,
                                .y = i <= 2 ? 33 : 45});
    }
    if (i == 9) {
      key(ui, wave, CUI_KEY_RIGHT);
    }
    zx_cui_engine_begin(e, 480, 180, .016f, false);
    int event = cui_voice_note(ui, "msg", &n, .mine = true, .width = CUI_PX(330));
    cui_id id = cui_last_id(ui);
    cui_push_id(ui, "msg");
    wave = cui_make_id(ui, "wave");
    cui_pop_id(ui);
    finish(e);
    cui_rect r = cui_get_rect(ui, id);
    assert(r.x == 150 && r.w == 330);
    assert(event == (i == 2               ? CUI_PLAYER_TOGGLE
                     : i == 9             ? CUI_PLAYER_SEEK
                     : i >= 4 && !(i % 2) ? CUI_PLAYER_SPEED
                                          : 0));
    assert(n.playing == (i >= 2));
    assert(n.speed == (i < 4 ? 0 : i < 6 ? 1.5f : i < 8 ? 2 : 1));
    assert(n.position == (i == 9 ? 3 : 2));
  }
  puts("note cui_voice_note cui_voice_note_ex cui_voice_note_opts "
       "cui_voice_note_opts.mine cui_voice_note_opts.width cui_voice_note.playing "
       "cui_voice_note.speed cui_voice_note.position cui_voice_note.duration "
       "CUI_PLAYER_TOGGLE CUI_PLAYER_SPEED CUI_PLAYER_SEEK");
}

static void session(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  float levels[] = {1, 1, 1, 1, 1, 1};
  uint8_t owners[] = {1, 1, 1, 1, 1, 1};
  const cui_voice_state states[] = {CUI_VOICE_IDLE, CUI_VOICE_LISTENING,
                                    CUI_VOICE_THINKING, CUI_VOICE_SPEAKING,
                                    CUI_VOICE_MUTED};
  const char *labels[] = {"Waiting", "Listening", "Thinking…", "Speaking", "Muted"};
  static unsigned char original[sizeof pixels];
  bool muted = false;
  cui_voice_session_opts opts = {.width = CUI_PX(400), .no_end = true};
  for (int i = 0; i < 5; i++) {
    /* Replacing the default label with its literal spelling must preserve every glyph.
     */
    for (int pass = 0; pass < 3; pass++) {
      opts.label = pass == 0 ? NULL : pass == 1 ? labels[i] : "Custom";
      zx_cui_engine_begin(e, 480, 180, .016f, false);
      assert(!cui_voice_session_ex(ui, "call", states[i], levels, 6, &opts));
      cui_id id = cui_last_id(ui);
      finish(e);
      assert(cui_get_rect(ui, id).w == 400);
      if (!pass) {
        memcpy(original, pixels, sizeof pixels);
      } else {
        assert((memcmp(original, pixels, sizeof pixels) == 0) == (pass == 1));
      }
    }
  }
  puts(
      "call-labels cui_voice_state CUI_VOICE_IDLE CUI_VOICE_LISTENING "
      "CUI_VOICE_THINKING CUI_VOICE_SPEAKING CUI_VOICE_MUTED cui_voice_session_opts "
      "cui_voice_session_opts.label cui_voice_session_opts.width cui_voice_session_ex");
  opts.label = NULL;
  opts.transcript = "Ready";
  opts.upcoming = " to record";
  opts.you = "Lee";
  opts.assistant = "Bo";
  opts.speaker = CUI_VOICE_REPLY;
  opts.owners = owners;
  for (int i = 0; i < 7; i++) {
    cui_voice_session_opts altered = opts;
    switch (i) {
    case 1:
      altered.owners = NULL;
      break;
    case 2:
      altered.you = NULL;
      break;
    case 3:
      altered.assistant = NULL;
      break;
    case 4:
      altered.speaker = CUI_VOICE_YOU;
      break;
    case 5:
      altered.transcript = NULL;
      break;
    case 6:
      altered.upcoming = NULL;
      break;
    }
    zx_cui_engine_begin(e, 480, 180, .016f, false);
    assert(!cui_voice_session_ex(ui, "call", CUI_VOICE_SPEAKING, levels, 6, &altered));
    finish(e);
    if (!i) {
      memcpy(original, pixels, sizeof pixels);
    } else {
      int top = i == 1 ? 28 : i < 4 ? 0 : 92;
      int bottom = i == 1 ? 85 : i < 4 ? 24 : 140;
      assert(memcmp(original + top * sizeof pixels[0], pixels[top],
                    (bottom - top) * sizeof pixels[0]));
    }
  }
  puts("call-transcript cui_voice_session_opts.owners cui_voice_session_opts.you "
       "cui_voice_session_opts.assistant cui_voice_session_opts.speaker "
       "cui_voice_session_opts.transcript cui_voice_session_opts.upcoming");
  cui_id mute = 0, end = 0;
  for (int i = 0; i < 6; i++) {
    if (i >= 1 && i <= 4) {
      cui_rect target = cui_get_rect(ui, i <= 2 ? mute : end);
      zx_cui_engine_pointer(
          e, &(CuiPointerEvent){.action = i % 2 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                                .has_position = true,
                                .x = target.x + target.w / 2,
                                .y = target.y + target.h / 2});
    }
    zx_cui_engine_begin(e, 480, 180, .016f, false);
    int event = cui_voice_session(ui, "call", CUI_VOICE_LISTENING, levels, 6,
                                  .muted = &muted, .no_end = i == 5);
    cui_push_id(ui, "call");
    mute = cui_make_id(ui, "Mute###mute");
    end = cui_make_id(ui, "End###end");
    cui_pop_id(ui);
    finish(e);
    assert(event == (i == 2   ? CUI_VOICE_SESSION_MUTE
                     : i == 4 ? CUI_VOICE_SESSION_END
                              : 0));
    assert(muted == (i >= 2));
    assert(cui_get_rect(ui, mute).w > 0);
    cui_rect button = cui_get_rect(ui, mute);
    assert((fabsf(button.x + button.w / 2 - 240) < 1) == (i == 5));
  }
  puts("call-controls cui_voice_session cui_voice_session_opts.muted "
       "cui_voice_session_opts.no_end CUI_VOICE_SESSION_MUTE CUI_VOICE_SESSION_END");
}

void voice(void) {
  search();
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_accent(e.ui, CUI_ACCENT_BLUE);
  waveform(&e);
  note(&e);
  session(&e);
  zx_cui_engine_close(&e);
}
