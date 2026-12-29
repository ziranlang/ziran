#include "scenes.h"

static void timeline_input(cui_ctx *ui, bool trace) {
  cui_flame_span nodes[] = {{"root", 0, 8, 0, 1}, {"parse", 1, 3, 1, 2}};
  cui_trace_span spans[] = {
      {"root", 0, 8, 0, 0, 1}, {"parse", 1, 3, 0, 1, 2}, {"draw", 5, 7, 1, 0, 3}};
  cui_trace_track tracks[] = {{"Main", false}, {"Worker", false}};
  cui_trace_link link = {.from = 1, .to = 2};
  cui_flame_view v = {.start = 0, .end = 8, .scroll = 0};
  cui_trace_view t = {.start = 0, .end = 8, .scroll = 0};
  int selected = -1;
  cui_rect child = {0}, dest = {0};
  bool moved = false;
  for (int f = 0; f < 10; f++) {
    if (f == 2 && trace) {
      cui_input_mouse_move(ui, (child.x + child.w + dest.x) / 2,
                           (child.y + child.h + dest.y) / 2);
    } else if (f >= 3) {
      cui_input_mouse_move(ui, child.x + child.w / 2, child.y + child.h / 2);
    } else {
      cui_input_mouse_move(ui, 800, 330);
    }
    if (f == 4 || f == 5 || f == 6 || f == 7) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 4 || f == 6);
    }
    if (f == 1) {
      t.scroll = 500;
      v.scroll = 500;
    }
    begin(30 + trace);
    cui_id id = cui_make_id(ui, "prof");
    if (trace) {
      cui_trace_result r =
          cui_trace_view(ui, "prof", tracks, 2, spans, 3, &t, &selected, .height = 250,
                         .links = &link, .link_count = 1);
      if (f == 1) {
        child = cui_trace_span_rect(ui, id, spans + 1);
        dest = cui_trace_span_rect(ui, id, spans + 2);
        assert(child.w > 0 && dest.w > 0);
      }
      if (f == 2 || f == 3) {
        assert(r.hovered_link == (f == 2 ? 0 : -1));
      }
      if (f == 3) {
        assert(r.hovered == 1);
      }
      assert(r.selection_changed == (f == 5));
      if (f >= 7) {
        moved |= r.view_changed;
      }
      if (f) {
        assert(!t.scroll);
      }
    } else {
      cui_flame_result r = cui_flame_graph(ui, "prof", nodes, 2, &v, &selected,
                                           .height = 250, .min_range = 3);
      if (f == 1) {
        child = cui_flame_span_rect(ui, id, nodes + 1);
        assert(child.w > 0);
      }
      if (f == 3) {
        assert(r.hovered == 1);
      }
      assert(r.selection_changed == (f == 5));
      assert(r.zoomed == (f == 7 ? 1 : -1));
      if (f >= 7) {
        moved |= r.view_changed;
      }
      if (f) {
        assert(!v.scroll);
      }
    }
    assert(selected == (f >= 5 ? 1 : -1));
    finish();
  }
  assert(moved);
  if (trace) {
    assert(t.start > 0 && t.start <= 1 && t.end >= 3 && t.end < 8);
  } else {
    assert(v.start > 0 && v.start <= 1 && v.end >= 3 && v.end < 8 &&
           v.end - v.start >= 3);
  }
  if (!trace) {
    return;
  }
  SHOW(cui_trace_marker.name,
       cui_trace_marker marker = {.name = alt ? "Render" : "Start", .time = 2};
       cui_trace_view(ui, "marks", tracks, 2, spans, 3, &t, &selected,
                      .markers = &marker, .marker_count = 1));
}

static void terminal_input(cui_ctx *ui) {
  cui_log_buffer log;
  cui_log_line ll[4];
  char text[512];
  cui_log_init(&log, ll, 4, text, sizeof text);
  cui_log_append(&log, CUI_LOG_WARN, "Check output");
  SHOW(cui_log_view, cui_log_view(ui, "log", &log, .timestamps = alt));
  cui_terminal_buffer t;
  cui_terminal_line lines[8];
  cui_terminal_init(&t, text, sizeof text, lines, 8);
  for (int f = 0; f < 9; f++) {
    cui_input_mouse_move(ui, 35, 298);
    if (f == 2 || f == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
    }
    if (f == 4) {
      cui_input_text(ui, "pwd");
    }
    if (f == 5 || f == 6) {
      cui_input_key(ui, CUI_KEY_ENTER, f == 5, 0);
    }
    if (f == 7 || f == 8) {
      cui_input_key(ui, CUI_KEY_C, f == 7, CUI_MOD_CTRL);
    }
    begin(200);
    cui_terminal_result r = cui_terminal(ui, "term", &t, .height = 320);
    assert(!!r.command == (f == 5));
    if (r.command) {
      assert(!strcmp(r.command, "pwd"));
    }
    assert(r.interrupt == (f == 7));
    finish();
  }
  puts("shell cui_terminal cui_terminal_result cui_terminal_result.command "
       "cui_terminal_result.interrupt");
}

static void budget(cui_ctx *ui) {
  // Reverse shared lines so the line matcher cannot discard unrelated text first.
  char a[3001], b[3001];
  for (int i = 0; i < 600; i++) {
    snprintf(a + 5 * i, 6, "%04d\n", i);
    snprintf(b + 5 * i, 6, "%04d\n", 599 - i);
  }
  for (int reverse = 0; reverse < 2; reverse++) {
    cui_diff_stats stats;
    assert(cui_diff_compute(a, 3000, reverse ? b : a, 3000, 0, NULL, 0, &stats) >= 0);
    assert(stats.approximate == reverse);
    begin(10 + reverse);
    cui_diff_result r = cui_diff_view(ui, "large", a, reverse ? b : a);
    assert(r.approximate == reverse);
    finish();
  }
  puts("diff-budget cui_diff_stats.approximate cui_diff_result.approximate");
}

void profile_ui(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  budget(engine.ui);
  terminal_input(engine.ui);
  cui_input_key(engine.ui, CUI_KEY_NONE, false, 0);
  timeline_input(engine.ui, false);
  timeline_input(engine.ui, true);
  puts("profiling cui_flame_view cui_flame_view.start cui_flame_view.end "
       "cui_flame_view.scroll cui_flame_opts.min_range cui_flame_result "
       "cui_flame_result.hovered cui_flame_result.selection_changed "
       "cui_flame_result.view_changed cui_flame_result.zoomed cui_trace_view.start "
       "cui_trace_view.end cui_trace_view.scroll cui_trace_result "
       "cui_trace_result.hovered cui_trace_result.hovered_link "
       "cui_trace_result.selection_changed cui_trace_result.view_changed");
  zx_cui_engine_close(&engine);
}
