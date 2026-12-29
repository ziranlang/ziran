#include "scenes.h"

static void exercise(cui_ctx *ui, int mode, int x, int y) {
  const char *stages[] = {"Build"}, *lines[] = {"code"}, *envs[] = {"Test", "Live"};
  cui_pipeline_job job = {"Compile", 0, CUI_JOB_FAILED, 17, false};
  cui_test_item test = {"Parse", 0, CUI_JOB_FAILED, 1, "Bad format"};
  cui_diagnostic d = {
      CUI_SEVERITY_ERROR, "Unused variable", "input.c", 8, 3, "cc", "W1"};
  cui_coverage_file file = {"main.c", 10, 5, 10, 4, 5, 3};
  cui_stack_frame trace = {.function = "main", .file = "main.c", .line = 2};
  cui_feature_flag flag = {.key = "editor"};
  cui_blame_commit commit = {"5d1a8e6", "Ada", "Return code", 1700000000};
  int map[] = {0};
  cui_api_endpoint entry = {"GET", "/files", "List files", "Files", false, NULL, 0};
  int sel = 0;
  for (int f = 0; f < 8; f++) {
    if (mode == 2 && f < 5) {
      cui_input_mouse_move(ui, 80, 50);
    } else if (mode == 9 && f < 5) {
      cui_input_mouse_move(ui, 120, 86);
    } else {
      cui_input_mouse_move(ui, f == 0 ? 780 : x, f == 0 ? 330 : y);
    }
    if (f == 3 || f == 4 || f == 6 || f == 7) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 3 || f == 6);
    }
    begin(100 + mode);
    int a = -1, b = -1;
    switch (mode) {
    case 0: {
      cui_pipeline_result r = cui_pipeline(ui, "jobs", stages, 1, &job, 1);
      a = r.hovered;
      b = r.clicked;
      break;
    }
    case 1:
    case 2:
    case 3: {
      cui_test_explorer_result r = cui_test_explorer(ui, "tests", &test, 1);
      a = r.selected;
      b = mode == 1 ? r.activated : mode == 2 ? r.run : r.run_all;
      break;
    }
    case 4: {
      cui_problems_result r = cui_problems(ui, "lint", &d, 1, .no_toolbar = true);
      a = r.selected;
      b = r.activated;
      break;
    }
    case 5:
      b = cui_coverage(ui, "files", &file, 1).activated;
      break;
    case 6: {
      cui_stack_trace_result r = cui_stack_trace(ui, "trace", &trace, 1);
      b = r.clicked;
      break;
    }
    case 7: {
      cui_feature_flags_result r = cui_feature_flags(ui, "flags", &flag, 1, envs, 2);
      a = r.flag;
      b = r.env;
      break;
    }
    case 8: {
      cui_blame_result r = cui_blame(ui, "blame", lines, map, 1, &commit, 1);
      a = r.hovered;
      b = r.clicked;
      break;
    }
    case 9:
      b = cui_api_explorer(ui, "api", &entry, 1, .selected = &sel).try_it;
      break;
    }
    finish();
    bool released = f == 4 || f == 7;
    if (mode == 0 || mode == 8) {
      assert(a == (f >= 1 ? 0 : -1));
    }
    if (mode == 1 || mode == 4) {
      assert(a == (f >= 4 ? 0 : -1));
    }
    if (mode == 7) {
      assert(a == (released ? 0 : -1));
      assert(flag.on[1] == (f >= 4 && f < 7) && !flag.on[0]);
    }
    int expected = mode == 3   ? released
                   : mode == 7 ? (released ? 1 : -1)
                   : (mode == 0 || mode == 6 || mode == 8 ? released : f == 7) ? 0
                                                                               : -1;
    if (b != expected) {
      fprintf(stderr, "panel %d frame %d: %d expected %d\n", mode, f, b, expected);
    }
    assert(b == expected);
  }
}

static void descriptions(cui_ctx *ui) {
  const char *lines[] = {"code"};
  int map[] = {0};
  HOVER(
      cui_blame_commit.summary, 35, 10,
      cui_blame_commit c = {"5d1a8e6", "Ada", alt ? "Return code" : "Fix", 1700000000};
      cui_blame(ui, "revision", lines, map, 1, &c, 1, .now = 1700003600));
  SHOW(cui_test_item.message,
       cui_test_item t = {"Parse", 0, CUI_JOB_FAILED, 1, alt ? "Bad format" : NULL};
       cui_test_explorer(ui, "tests", &t, 1));
  assert(CUI_FLAG_ENVS == 8);
  const char *envs[] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 3; f++) {
      begin(600 + pass);
      cui_feature_flag flag = {.key = "editor"};
      cui_feature_flags(ui, "limit", &flag, 1, envs,
                        pass == 1 ? CUI_FLAG_ENVS - 1 : CUI_FLAG_ENVS + pass / 2);
      finish();
    }
    check(pass, "CUI_FLAG_ENVS");
  }
}

void dev_clicks(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  int points[][2] = {{60, 54}, {80, 50}, {800, 50}, {22, 14}, {90, 42},
                     {80, 75}, {90, 80}, {700, 88}, {35, 10}, {105, 143}};
  for (int i = 0; i < 10; i++) {
    exercise(engine.ui, i, points[i][0], points[i][1]);
  }
  descriptions(engine.ui);
  puts("developer-actions cui_pipeline_result cui_pipeline_result.clicked "
       "cui_pipeline_result.hovered cui_test_explorer_result.activated "
       "cui_test_explorer_result.selected cui_test_explorer_result.run "
       "cui_test_explorer_result.run_all cui_problems_result.activated "
       "cui_problems_result.selected cui_coverage_result.activated "
       "cui_stack_trace_result cui_stack_trace_result.clicked cui_feature_flags_result "
       "cui_feature_flags_result.flag cui_feature_flags_result.env cui_blame_result "
       "cui_blame_result.clicked cui_blame_result.hovered "
       "cui_api_explorer_result.try_it");
  zx_cui_engine_close(&engine);
}