#include <zx.h>

static double twice(double x) {
  return x * 2;
}

static Value stop(void) {
  zxv_throw(zxv_error(zx("C error")));
  return zx_null();
}

static void zx_module_init(void) {
  Value v_kind = zx_import("./api.ts", "kind");
  zxv_export("kind", v_kind);
  Value v_Tools = zx_import("./api.ts", "Tools");
  zxv_export("Tools", v_Tools);
  Value v_Point = zx_import("./api.ts", "Point");
  zxv_export("Point", v_Point);
  Value v_make = zx_import("./api.ts", "make");
  zxv_export("make", v_make);
  Value v_many = zx_import("./api.ts", "many");
  zxv_export("many", v_many);
  Value v_later = zx_import("./api.ts", "later");
  Value v_slow = zx_import("./api.ts", "slow");
  Value v_bad = zx_import("./api.ts", "bad");
  Value v_slowBad = zx_import("./api.ts", "slowBad");
  Value v_never = zx_import("./api.ts", "never");
  zxv_export("later", v_later);
  zxv_export("slow", v_slow);
  zxv_export("bad", v_bad);
  zxv_export("slowBad", v_slowBad);
  zxv_export("never", v_never);
  Value v_last = zx_import("./api.ts", "last");
  zxv_export("last", v_last);
  Value v_nested = zx_import("./api.ts", "nested");
  zxv_export("nested", v_nested);
  Value v_optional = zx_import("./api.ts", "optional");
  zxv_export("optional", v_optional);
  Value v_rest = zx_import("./api.ts", "rest");
  zxv_export("rest", v_rest);
  Value v_entry = zx_import("./api.ts", "entry");
  zxv_export("entry", v_entry);
  Value v_result = zx_import("./api.ts", "result");
  zxv_export("result", v_result);
  Value v_same = zx_import("./api.ts", "same");
  zxv_export("same", v_same);
  Value v_back = zx_import("./api.ts", "back");
  zxv_export("back", v_back);
  Value v_record = zx_import("./api.ts", "record");
  zxv_export("record", v_record);
  Value v_field = zx_import("./api.ts", "field");
  zxv_export("field", v_field);
  Value v_kept = zx_import("./api.ts", "kept");
  zxv_export("kept", v_kept);
  Value v_keep = zx_import("./api.ts", "keep");
  zxv_export("keep", v_keep);
  Value v_stored = zx_import("./api.ts", "stored");
  zxv_export("stored", v_stored);
  Value v_touch = zx_import("./api.ts", "touch");
  zxv_export("touch", v_touch);
  Value v_each = zx_import("./api.ts", "each");
  zxv_export("each", v_each);
  Value v_change = zx_import("./api.ts", "change");
  zxv_export("change", v_change);
  Value v_put = zx_import("./api.ts", "put");
  zxv_export("put", v_put);
  Value v_fail = zx_import("./api.ts", "fail");
  zxv_export("fail", v_fail);
  Value v_divide = zx_import("./api.ts", "divide");
  zxv_export("divide", v_divide);
  Value v_awaits = zx_import("./api.ts", "awaits");
  zxv_export("awaits", v_awaits);
  Value v_count = zx_import("./api.ts", "count");
  zxv_export("count", v_count);
  Value v_Group = zx_import("./api.ts", "Group");
  zxv_export("Group", v_Group);
  Value v_Counter = zx_import("./api.ts", "Counter");
  zxv_export("Counter", v_Counter);
  Value v_counter = zx_import("./api.ts", "counter");
  zxv_export("counter", v_counter);
  Value v_throws = zx_import("./api.ts", "throws");
  zxv_export("throws", v_throws);
  zxv_export("stop", zxv_callback(stop));
  zxv_export("twice", zxv_callback(twice));
  zxv_export("native", zxv_record("twice", zxv_callback(twice)));
}
