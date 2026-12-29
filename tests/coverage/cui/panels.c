#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Give each case its own ID scope. Repeat the original after the variation
// so stale pixels and transient state cannot make an ignored field pass.
enum { W = 820, H = 360 };

typedef unsigned char Raster[H][W][4];
static Raster surface, reference;
static CuiEngine engine;

static void begin(int scope) {
  zx_cui_engine_begin(&engine, W, H, .016f, false);
  cui_push_id_int(engine.ui, scope);
}

static void finish(void) {
  cui_pop_id(engine.ui);
  zx_cui_engine_end(&engine);
  zx_cui_engine_render(&engine, surface, W, H, W * 4);
}

static void check(int pass, const char *name) {
  if (!pass) {
    memcpy(reference, surface, sizeof surface);
    return;
  }
  int changes = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      changes += memcmp(surface[y][x], reference[y][x], 4) != 0;
    }
  }
  if (pass == 1 ? changes < 10 : changes != 0) {
    fprintf(stderr, "%s pass %d: %d changed pixels\n", name, pass, changes);
    assert(false);
  }
  if (pass == 2) {
    printf("panel-change %s\n", name);
  }
}

#define SHOW(member, ...)                                                              \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      bool alt = pass == 1;                                                            \
      for (int frame = 0; frame < 2; frame++) {                                        \
        begin(4 * __LINE__ + pass);                                                    \
        __VA_ARGS__;                                                                   \
        finish();                                                                      \
      }                                                                                \
      check(pass, #member);                                                            \
    }                                                                                  \
  } while (0)

static void jobs(cui_ctx *ui) {
  const char *stages[] = {"Build", "Test"};
  cui_pipeline_job job = {"Compile", 0, CUI_JOB_FAILED, 17, false};
  int selected = 0;
#define JOB(field, value)                                                              \
  SHOW(cui_pipeline_job.field, cui_pipeline_job j = job; if (alt) j.field = value;     \
       cui_pipeline(ui, "jobs", stages, 2, &j, 1))
  JOB(name, "Package");
  JOB(stage, 1);
  JOB(duration, 3601);
  JOB(allow_failure, true);
  SHOW(cui_pipeline_opts.width, cui_pipeline(ui, "jobs", stages, 2, &job, 1,
                                             .width = alt ? CUI_PX(360) : CUI_FILL));
  SHOW(cui_pipeline_opts.selected, cui_pipeline(ui, "jobs", stages, 2, &job, 1,
                                                .selected = alt ? &selected : NULL));
  static Raster states[6];
  const cui_job_status status[] = {CUI_JOB_PENDING, CUI_JOB_RUNNING, CUI_JOB_PASSED,
                                   CUI_JOB_FAILED,  CUI_JOB_SKIPPED, CUI_JOB_CANCELED};
  for (int i = 0; i < 6; i++) {
    job.status = status[i];
    begin(10000 + i);
    cui_pipeline(ui, "jobs", stages, 2, &job, 1);
    finish();
    for (int j = 0; j < i; j++) {
      assert(memcmp(states[j], surface, sizeof surface));
    }
    memcpy(states[i], surface, sizeof surface);
  }
  puts("job-states cui_pipeline_job cui_pipeline_job.status cui_pipeline_opts "
       "cui_pipeline cui_pipeline_ex cui_job_status CUI_JOB_PENDING CUI_JOB_RUNNING "
       "CUI_JOB_PASSED CUI_JOB_FAILED CUI_JOB_SKIPPED CUI_JOB_CANCELED");
  cui_test_item tests[] = {{"Suite", 0, CUI_JOB_FAILED, 0, NULL},
                           {"One", 1, CUI_JOB_PASSED, 2, NULL},
                           {"Two", 1, CUI_JOB_FAILED, 3, "Mismatch"},
                           {"Three", 1, CUI_JOB_SKIPPED, -1, NULL},
                           {"Four", 1, CUI_JOB_PASSED, 4, NULL}};
  for (int i = 0; i < 2; i++) {
    begin(10100 + i);
    cui_test_explorer_result r = cui_test_explorer(ui, "tests", tests, i ? 5 : 2);
    assert(r.total == (i ? 4 : 1) && r.passed == (i ? 2 : 1) && r.failed == i &&
           r.skipped == i);
    finish();
  }
  SHOW(cui_test_item.name, tests[1].name = alt ? "First" : "One";
       cui_test_explorer(ui, "tests", tests, 5));
  SHOW(cui_test_item.duration, tests[1].duration = alt ? 95 : 2;
       cui_test_explorer(ui, "tests", tests, 5));
  SHOW(cui_test_explorer_opts.width,
       cui_test_explorer(ui, "tests", tests, 5, .width = alt ? CUI_PX(500) : CUI_FILL));
  SHOW(cui_test_explorer_opts.height,
       cui_test_explorer(ui, "tests", tests, 5, .height = alt ? 145 : 300));
  puts("suite-counts cui_test_explorer cui_test_explorer_ex cui_test_item "
       "cui_test_item.status cui_test_item.depth cui_test_explorer_opts "
       "cui_test_explorer_result cui_test_explorer_result.passed "
       "cui_test_explorer_result.failed cui_test_explorer_result.skipped "
       "cui_test_explorer_result.total");
}

static void diagnostics(cui_ctx *ui) {
  cui_diagnostic d = {
      CUI_SEVERITY_ERROR, "Unused variable", "input.c", 8, 3, "cc", "W1"};
#define DIAG(field, v)                                                                 \
  SHOW(cui_diagnostic.field, cui_diagnostic item = d; if (alt) item.field = v;         \
       cui_problems_result r = cui_problems(ui, "lint", &item, 1);                     \
       assert(r.shown == 1))
  DIAG(file, "other.c");
  DIAG(message, "Missing name");
  DIAG(line, 123);
  DIAG(column, 16);
  DIAG(source, "clang");
  DIAG(code, "unused");
  SHOW(cui_problems_opts.width,
       cui_problems(ui, "lint", &d, 1, .width = alt ? CUI_PX(420) : CUI_FILL));
  SHOW(cui_problems_opts.height,
       cui_problems(ui, "lint", &d, 1, .height = alt ? 150 : 280));
  SHOW(cui_problems_opts.no_toolbar,
       cui_problems(ui, "lint", &d, 1, .no_toolbar = alt));
  const cui_severity severity[] = {CUI_SEVERITY_ERROR, CUI_SEVERITY_WARNING,
                                   CUI_SEVERITY_INFO, CUI_SEVERITY_HINT};
  static Raster icons[4];
  for (int i = 0; i < 4; i++) {
    d.severity = severity[i];
    begin(11000 + i);
    cui_problems(ui, "lint", &d, 1, .no_toolbar = true);
    finish();
    for (int j = 0; j < i; j++) {
      assert(memcmp(icons[j], surface, sizeof surface));
    }
    memcpy(icons[i], surface, sizeof surface);
  }
  puts("diagnostic-icons cui_diagnostic cui_diagnostic.severity cui_severity "
       "CUI_SEVERITY_ERROR CUI_SEVERITY_WARNING CUI_SEVERITY_INFO CUI_SEVERITY_HINT "
       "cui_problems cui_problems_ex cui_problems_opts cui_problems_result "
       "cui_problems_result.shown");
}

static void coverage(cui_ctx *ui) {
  cui_coverage_file files[] = {{"main.c", 10, 5, 10, 4, 5, 3},
                               {"layout.c", 30, 21, 4, 1, 8, 1}};
  for (int i = 0; i < 2; i++) {
    begin(12000 + i);
    cui_coverage_result r = cui_coverage(ui, "coverage", files, 1 + i);
    assert(r.lines == (i ? 65 : 50));
    finish();
  }
#define FILE_FIELD(field, v)                                                           \
  SHOW(cui_coverage_file.field, cui_coverage_file file = files[0];                     \
       if (alt) file.field = v; cui_coverage(ui, "coverage", &file, 1))
  FILE_FIELD(path, "source.c");
  FILE_FIELD(branches, 5);
  FILE_FIELD(branches_hit, 8);
  FILE_FIELD(functions, 10);
  FILE_FIELD(functions_hit, 5);
#define COVER(field, v)                                                                \
  SHOW(cui_coverage_opts.field, cui_coverage_opts o = {0}; if (alt) o.field = v;       \
       cui_coverage(ui, "coverage", files, 2, .field = o.field))
  COVER(width, CUI_PX(440));
  COVER(height, 98);
  COVER(low, 72);
  COVER(high, 60);
  COVER(plain, true);
  puts("weighted-coverage cui_coverage_file cui_coverage_file.lines "
       "cui_coverage_file.lines_hit cui_coverage_opts cui_coverage_result "
       "cui_coverage_result.lines cui_coverage cui_coverage_ex");
}

void panels(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  jobs(engine.ui);
  diagnostics(engine.ui);
  coverage(engine.ui);
  zx_cui_engine_close(&engine);
}
