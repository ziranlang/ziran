#include "scenes.h"

static void calendar_scenes(cui_ctx *ui) {
  cui_date monday = {2024, 1, 1}, friday = {2024, 1, 5};
  const char *days[] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
  const char *months[] = {"Januar",    "Februar", "März",     "April",
                          "Mai",       "Juni",    "Juli",     "August",
                          "September", "Oktober", "November", "Dezember"};
  cui_month_event meeting = {.title = "Review", .start = monday, .time = 14.5f};
#define MONTH(field, value)                                                            \
  SHOW(cui_month_opts.field, cui_month_opts o = {0}; if (alt) o.field = value;         \
       cui_month_calendar_ex(ui, "month", &monday, &meeting, 1, &o))
  MONTH(selected, &friday);
  MONTH(first_weekday, 6);
  MONTH(cell_height, 58);
  MONTH(month_names, months);
  MONTH(day_names, days);
  MONTH(hour12, true);
  MONTH(today, friday);
#define MEETING(field, value)                                                          \
  SHOW(cui_month_event.field, cui_month_event ev = meeting; if (alt) ev.field = value; \
       cui_month_calendar(ui, "month", &monday, &ev, 1))
  MEETING(title, "Demo");
  MEETING(start, friday);
  MEETING(end, friday);
  MEETING(time, 9);
  MEETING(all_day, true);
  MEETING(tone, CUI_TONE_DANGER);
  puts("month-grid cui_month_opts cui_month_event cui_month_calendar "
       "cui_month_calendar_ex");
  cui_cal_event talk = {
      .title = "Talk", .detail = "Room A", .day = 1, .start = 8, .end = 10};
#define TALK(field, value)                                                             \
  SHOW(cui_cal_event.field, cui_cal_event ev = talk; if (alt) ev.field = value;        \
       cui_week_calendar(ui, "week", monday, &ev, 1))
  TALK(title, "Call");
  TALK(detail, "Room B");
  TALK(day, 3);
  TALK(start, 8.5f);
  TALK(end, 11);
  TALK(tone, CUI_TONE_DANGER);
#define WEEK(field, value)                                                             \
  SHOW(cui_week_opts.field, cui_week_opts o = {.start_hour = 7, .end_hour = 12};       \
       if (alt) o.field = value;                                                       \
       cui_week_calendar_ex(ui, "week", monday, &talk, 1, &o))
  WEEK(start_hour, 8);
  WEEK(end_hour, 10);
  WEEK(hour_height, 31);
  WEEK(height, CUI_PX(175));
  WEEK(plain, true);
  puts("week-grid cui_week_opts cui_cal_event cui_week_calendar cui_week_calendar_ex");
}

static void projects(cui_ctx *ui) {
  cui_date monday = {2024, 1, 1};
  cui_gantt_task first = {
      .name = "Design", .start = 1, .end = 4, .depends_on = -1, .progress = 1};
  cui_gantt_task second = {.name = "Develop",
                           .owner = "Ada",
                           .start = 5,
                           .end = 11,
                           .progress = .4f,
                           .depends_on = 0};
#define BAR(field, value)                                                              \
  SHOW(cui_gantt_task.field, cui_gantt_task items[] = {first, second};                 \
       if (alt) items[1].field = value; cui_gantt(ui, "jobs", items, 2, monday, 20))
  BAR(name, "Test");
  BAR(owner, "Grace");
  BAR(start, 6);
  BAR(end, 9);
  BAR(progress, .75f);
  BAR(tone, CUI_TONE_DANGER);
  BAR(depends_on, -1);
  BAR(milestone, true);
  BAR(state, CUI_GANTT_PLANNED);
#define GRID(field, value)                                                             \
  SHOW(cui_gantt_opts.field, cui_gantt_opts o = {0}; if (alt) o.field = value;         \
       cui_gantt_ex(ui, "jobs", &first, 1, monday, 20, &o))
  GRID(day_width, 48);
  GRID(row_height, 60);
  GRID(height, CUI_PX(68));
  GRID(today, 3);
  GRID(plain, true);
  puts("task-bars cui_gantt_task cui_gantt_opts cui_gantt cui_gantt_ex");
  const cui_gantt_state states[] = {CUI_GANTT_PLANNED, CUI_GANTT_ACTIVE,
                                    CUI_GANTT_DONE};
  const float progress[] = {0, .4f, 1};
  for (int i = 0; i < 3; i++) {
    for (int pass = 0; pass < 3; pass++) {
      cui_gantt_task item = second;
      item.depends_on = -1;
      item.progress = progress[i];
      item.state = pass == 0 ? CUI_GANTT_AUTO : states[(i + pass - 1) % 3];
      for (int frame = 0; frame < 2; frame++) {
        begin(8000 + 3 * i + pass);
        cui_gantt(ui, "status", &item, 1, monday, 20);
        finish();
      }
      if (pass == 1) {
        assert(!memcmp(reference, surface, sizeof surface));
      } else if (!pass) {
        memcpy(reference, surface, sizeof surface);
      } else {
        assert(memcmp(reference, surface, sizeof surface));
      }
    }
  }
  puts("auto-progress cui_gantt_state CUI_GANTT_PLANNED CUI_GANTT_ACTIVE "
       "CUI_GANTT_DONE CUI_GANTT_AUTO");
}

static void gestures(cui_ctx *ui);
static void constrained_charts(cui_ctx *ui);

void planning(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  calendar_scenes(engine.ui);
  projects(engine.ui);
  gestures(engine.ui);
  zx_cui_engine_close(&engine);
}

static void gestures(cui_ctx *ui) {
  constrained_charts(ui);
  cui_date monday = {2024, 1, 1}, selected = monday;
  cui_month_event ev = {.title = "Visit", .start = monday, .time = 11};
  for (int f = 0; f < 9; f++) {
    cui_input_mouse_move(ui, f >= 3 ? 155 : 50, f >= 3 ? 80 : 98);
    if (f && f < 7) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2);
    }
    if (f >= 7) {
      cui_input_key(ui, CUI_KEY_PAGE_DOWN, f == 7, 0);
    }
    begin(8100);
    cui_month_result r =
        cui_month_calendar(ui, "month", &monday, &ev, 1, .selected = &selected);
    finish();
    assert(r.event == (f == 2 ? 0 : -1));
    assert(r.day_clicked == (f == 4 || f == 6 || f == 7));
    assert(r.day_activated == (f == 6));
    assert(r.month_changed == (f == 7));
    if (f >= 4) {
      assert(selected.year == 2024 && selected.month == (f >= 7 ? 2 : 1) &&
             selected.day == 2);
    }
  }
  assert(monday.month == 2);
  puts("month-clicks cui_month_result cui_month_result.event "
       "cui_month_result.day_clicked cui_month_result.day_activated "
       "cui_month_result.month_changed");
  for (int locked = 0; locked <= 1; locked++) {
    cui_gantt_task item = {.name = "Task", .start = 1, .end = 5, .depends_on = -1};
    cui_cal_event talk = {.title = "Meeting", .day = 1, .start = 8, .end = 10};
    for (int week = 0; week < 2; week++) {
      for (int f = 0; f < 5; f++) {
        int x = week ? 205 : 315, y = week ? 130 : 72;
        cui_input_mouse_move(ui, x + (f >= 3 ? (week ? 110 : 60) : 0), y);
        if (f == 2 || f == 4) {
          cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
        }
        begin(8200 + 2 * locked + week);
        if (week) {
          cui_week_calendar(ui, "week", monday, &talk, 1, .read_only = locked);
        } else {
          cui_gantt(ui, "project", &item, 1, monday, 20, .read_only = locked);
        }
        finish();
      }
    }
    assert(item.start == (locked ? 1 : 3) && item.end == (locked ? 5 : 7));
    assert(talk.day == (locked ? 1 : 2) && talk.start == 8 && talk.end == 10);
  }
  puts("protected-drag cui_week_opts.read_only cui_gantt_opts.read_only");
}

static void constrained_charts(cui_ctx *ui) {
  cui_viz_item stages[] = {{"Visit", 100}, {"Basket", 60}, {"Order", 20}};
  cui_gantt_task tasks[4];
  for (int i = 0; i < 4; i++) {
    tasks[i] =
        (cui_gantt_task){.name = "Build", .start = 1, .end = 5, .depends_on = -1};
  }
  cui_date origin = {2024, 1, 1};
  for (int gantt = 0; gantt <= 1; gantt++) {
    for (int frame = 0; frame < 15; frame++) {
      cui_input_mouse_move(ui, 310, gantt ? 72 : 30);
      if (frame == 4) {
        cui_input_scroll(ui, 0, -12);
      }
      if (frame == 2 || frame == 3 || frame == 13 || frame == 14) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 2 || frame == 13);
      }
      begin(8400 + gantt);
      int got =
          gantt ? cui_gantt(ui, "limited", tasks, 4, origin, 20, .height = CUI_PX(94))
                : cui_funnel(ui, "limited", stages, 3, .height = 54);
      finish();
      if (frame == 3) {
        assert(got == 0);
      }
      if (frame == 14) {
        assert(got == (gantt ? 3 : 2));
      }
    }
  }
}
