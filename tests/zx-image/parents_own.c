/* An instance of class 128, whose parent this image makes from the text it was given. */
#include <zx.h>

static Value tag;

static Value tag_parent(Value kind) {
  Value it = zxv_object();
  zxv_set(it, zx("tag"), tag);
  return it;
}

Value tagged(Value text) {
  /* Only the table names the function, so the program keeps it. */
  Value kept = zxv_callback(tag_parent);
  tag = zxv_same(kept, text) ? kept : text;
  return zxv_get(zxv_instance(zx(128), zxv_object()), zx("tag"));
}
