#include "scenes.h"

enum panel {
  PIPELINE,
  TEST_ROW,
  RUN_ONE,
  RUN_ALL,
  DIAGNOSTIC,
  COVERAGE,
  STACK_FRAME,
  FEATURE_FLAG,
  BLAME,
  ENDPOINT
};

static void exercise(cui_ctx *ui, enum panel mode, int x, int y) {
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
    if (mode == RUN_ONE && f < 5) {
      cui_input_mouse_move(ui, 175, 50);
    } else if (mode == ENDPOINT && f < 5) {
      cui_input_mouse_move(ui, 120, 86);
    } else {
      cui_input_mouse_move(ui, f == 0 ? 780 : x, f == 0 ? 330 : y);
    }
    if (f == 3 || f == 4 || f == 6 || f == 7) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 3 || f == 6);
    }
    begin(100 + mode);
    // Releases on frames four and seven distinguish selection from activation.
    bool released = f == 4 || f == 7;
    switch (mode) {
    case PIPELINE: {
      cui_pipeline_result r = cui_pipeline(ui, "jobs", stages, 1, &job, 1);
      assert(r.hovered == (f ? 0 : -1));
      assert(r.clicked == (released ? 0 : -1));
      break;
    }
    case TEST_ROW:
    case RUN_ONE:
    case RUN_ALL: {
      cui_test_explorer_result r = cui_test_explorer(ui, "tests", &test, 1);
      assert(r.selected == (mode != RUN_ALL && f >= 4 ? 0 : -1));
      assert(r.activated == (mode == TEST_ROW && f == 7 ? 0 : -1));
      assert(r.run == (mode == RUN_ONE && f == 7 ? 0 : -1));
      assert(r.run_all == (mode == RUN_ALL && released));
      break;
    }
    case DIAGNOSTIC: {
      cui_problems_result r = cui_problems(ui, "lint", &d, 1, .no_toolbar = true);
      assert(r.selected == (f >= 4 ? 0 : -1));
      assert(r.activated == (f == 7 ? 0 : -1));
      break;
    }
    case COVERAGE:
      assert(cui_coverage(ui, "files", &file, 1).activated == (f == 7 ? 0 : -1));
      break;
    case STACK_FRAME: {
      cui_stack_trace_result r = cui_stack_trace(ui, "trace", &trace, 1);
      assert(r.clicked == (released ? 0 : -1));
      break;
    }
    case FEATURE_FLAG: {
      cui_feature_flags_result r = cui_feature_flags(ui, "flags", &flag, 1, envs, 2);
      assert(r.flag == (released ? 0 : -1));
      assert(r.env == (released ? 1 : -1));
      assert(flag.on[1] == (f >= 4 && f < 7) && !flag.on[0]);
      break;
    }
    case BLAME: {
      cui_blame_result r = cui_blame(ui, "blame", lines, map, 1, &commit, 1);
      assert(r.hovered == (f ? 0 : -1));
      assert(r.clicked == (released ? 0 : -1));
      break;
    }
    case ENDPOINT:
      assert(cui_api_explorer(ui, "api", &entry, 1, .selected = &sel).try_it ==
             (f == 7 ? 0 : -1));
      break;
    }
    finish();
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
  exercise(engine.ui, PIPELINE, 60, 54);
  exercise(engine.ui, TEST_ROW, 80, 50);
  exercise(engine.ui, RUN_ONE, 800, 50);
  exercise(engine.ui, RUN_ALL, 22, 14);
  exercise(engine.ui, DIAGNOSTIC, 90, 42);
  exercise(engine.ui, COVERAGE, 80, 75);
  exercise(engine.ui, STACK_FRAME, 90, 80);
  exercise(engine.ui, FEATURE_FLAG, 700, 88);
  exercise(engine.ui, BLAME, 35, 10);
  exercise(engine.ui, ENDPOINT, 105, 143);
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
