#include <zx.h>

/* Awaitables, jobs and members per module, from C. */
static Value order;

static void note(Value value) {
  zxv_append(order, value);
}

static Value member(Value awaitable) {
  return zxv_get(awaitable, zxv_string("label"));
}

/* Allocates over whatever a collection frees. */
static void churn(void) {
  zxv_gc_collect();
  for (int i = 0; i < 200; i++) {
    Value item = zxv_object();
    zxv_set(item, zxv_string("other"), zxv_number(i));
  }
}

static Value done(Value label, Value value) {
  churn();
  note(zxv_concat(label, zxv_concat(zxv_string(" done "), value)));
  return zxv_undefined();
}

static Value failed(Value label, Value error) {
  churn();
  note(zxv_concat(label, zxv_concat(zxv_string(" failed "), error)));
  return zxv_undefined();
}

static Value job(Value a, Value b) {
  churn();
  note(zxv_concat(a, b));
  return zxv_undefined();
}

static Value finish(Value awaitable, Value value) {
  churn();
  zxv_awaitable_settle(awaitable, zxv_concat(value, zxv_string(" finished")), 0);
  return zxv_undefined();
}

static Value name_finish(void) {
  zxv_task_finish(zxv_callback(finish));
  return zxv_undefined();
}

static Value start(void) {
  Value first = zxv_awaitable_new(), second = zxv_awaitable_new();
  zxv_awaitable_react(first, zxv_callback(done), zxv_callback(failed),
                      zxv_concat(zxv_string("fir"), zxv_string("st")));
  zxv_awaitable_react(second, zxv_callback(done), zxv_callback(failed),
                      zxv_concat(zxv_string("sec"), zxv_string("ond")));
  Value arguments = zxv_array();
  zxv_append(arguments, zxv_string("job "));
  zxv_append(arguments, zxv_string("one"));
  zxv_job_enqueue(zxv_callback(job), arguments);
  if (zxv_awaitable_settle(first, zxv_concat(zxv_string("new "), zxv_string("value")),
                           0) != 1 ||
      zxv_awaitable_settle(first, zxv_string("late"), 1) != 0) {
    note(zxv_string("an awaitable settled twice"));
  }
  zxv_awaitable_settle(second, zxv_concat(zxv_string("new "), zxv_string("error")), 1);
  churn();
  return first;
}

static Value open_one(void) {
  return zxv_awaitable_new();
}

static double settle(Value awaitable, Value value, double error) {
  return zxv_awaitable_settle(awaitable, value, (int)error);
}

static void zx_module_init(void) {
  order = zxv_array();
  zxv_export("order", order);
  zxv_export("member", zxv_callback(member));
  zxv_export("start", zxv_callback(start));
  zxv_export("open", zxv_callback(open_one));
  zxv_export("settle", zxv_callback(settle));
  zxv_export("nameFinish", zxv_callback(name_finish));
}
