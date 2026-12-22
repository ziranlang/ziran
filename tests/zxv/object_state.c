/* STATE_SET and STATE_GET: a module's own state in an ordinary object. */
#include <stdio.h>
#include <zx.h>

static int failures;

static void check(int ok, const char *what) {
  if (!ok) {
    printf("failed: %s\n", what);
    failures++;
  }
}

static zx_value set_other(zx_value context, zx_value arguments) {
  (void)arguments;
  return zxv_state_set(zx_get(context, "object"), zx_get(context, "key"), zx("Clock"),
                       zx(9));
}

/* An object whose state is a record that points back to the object. */
static zx_value cycle(zx_value key) {
  zx_value object = zx_object();
  zx_value state = zx_props("owner", object, "text", zx("kept"));
  zxv_state_set(object, key, zx("Ring"), state);
  return object;
}

int main(void) {
  zx_value key = zx_object(), other = zx_object();
  zx_value clock = zx_props("visible", 1);
  check(zxv_value_type(zxv_state_get(clock, key)) == ZXV_UNDEFINED, "no state yet");
  zxv_state_set(clock, key, zx("Clock"), zx(5));
  check(zx_number(zxv_state_get(clock, key)) == 5, "own key reads");
  check(zxv_value_type(zxv_state_get(clock, other)) == ZXV_UNDEFINED,
        "another key reads nothing");
  zxv_state_set(clock, key, zx("Clock"), zx(6));
  check(zx_number(zxv_state_get(clock, key)) == 6, "own key replaces");

  zx_value pair = zx_props("object", clock, "key", other);
  zx_value result = zxv_protect(zxv_bind_method(set_other, pair));
  check(!zx_truth(zx_get(result, 0)), "another key cannot replace");
  check(zx_number(zxv_state_get(clock, key)) == 6, "and changes nothing");

  check(zx_length(zxv_property_keys(clock)) == 1, "no visible property");
  zx_set(clock, "more", 2);
  for (int i = 0; i < 40; i++) {
    zx_set(clock, zx_method(zx("field"), "concat", zx(i)), i);
  }
  check(zx_number(zxv_state_get(clock, key)) == 6, "survives growth");
  check(zxv_value_type(zxv_state_get(zx(5), key)) == ZXV_UNDEFINED &&
            zxv_value_type(zxv_state_get(zx_null(), key)) == ZXV_UNDEFINED &&
            zxv_value_type(zxv_state_get(zx_array(), key)) == ZXV_UNDEFINED,
        "other values have none");

  zx_value ring = cycle(key);
  double before = 0;
  for (int round = 0; round < 6; round++) {
    for (int i = 0; i < 20000; i++) {
      cycle(key);
    }
    zxv_gc_collect();
    double used = zxv_gc_count();
    if (round == 1) {
      before = used;
    }
    check(round < 2 || used < before + 65536, "cycles are collected");
  }
  zx_value state = zxv_state_get(ring, key);
  check(zxv_same(zx_get(state, "owner"), ring), "a live cycle stays whole");
  check(zx_equal(zx_get(state, "text"), "kept"), "and keeps its values");
  if (!failures) {
    printf("object state: ok\n");
  }
  return failures != 0;
}
