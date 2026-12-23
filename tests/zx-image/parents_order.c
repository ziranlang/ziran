/* Classes of a program, whose parents the image names (parents.py adds the table):
 * 128 has "area", "name" and a symbol; 129 extends it with "side" and "name"; 130 fails
 * once; 131 needs itself; 132 has a key that the table does not name; 133 needs 129;
 * 134 to 136 are like 128. */
#include <stdio.h>
#include <zx.h>

static int tries;

static zx_value area(void) {
  return zx("an area");
}

zx_value shape_parent(zx_value kind) {
  printf("  make %d\n", (int)zx_number(kind));
  zx_value parent = zx_props("area", zxv_callback(area), "name", "shape");
  zx_set(parent, zxv_shared_key(zx("tag")), "symbol of shape");
  return parent;
}

zx_value square_parent(zx_value kind) {
  printf("  make %d\n", (int)zx_number(kind));
  return zx_props("side", 4, "name", "square");
}

zx_value failing_parent(zx_value kind) {
  printf("  make %d, try %d\n", (int)zx_number(kind), ++tries);
  if (tries == 1) {
    zxv_throw(zx("not yet"));
  }
  return zx_props("name", "at last");
}

zx_value endless_parent(zx_value kind) {
  return zx_get(zxv_instance(kind, zx_object()), "name");
}

zx_value unnamed_parent(zx_value kind) {
  (void)kind;
  return zx_props("name", "x", "extra", 1);
}

zx_value user_parent(zx_value kind) {
  printf("  make %d\n", (int)zx_number(kind));
  zx_value square = zxv_instance(zx(129), zx_object());
  return zx_props("name", zx_get(square, "name"));
}

static zx_value made(int kind) {
  return zxv_instance(zx(kind), zx_object());
}

static void show(const char *what, zx_value value) {
  printf("%s: %s\n", what, zxv_utf8(zxv_to_string(value)));
}

static zx_value read_name(zx_value context, zx_value arguments) {
  (void)arguments;
  return zx_get(zx_get(context, "object"), "name");
}

static zx_value make_instance(zx_value context, zx_value arguments) {
  (void)arguments;
  return zxv_instance(zx_get(context, "kind"), zx_get(context, "record"));
}

static int fails(zx_value body) {
  return !zx_truth(zx_get(zxv_protect(body), 0));
}

static zx_value name_of(zx_value object) {
  return zxv_protect(zxv_bind_method(read_name, zx_props("object", object)));
}

static int refuses(zx_value kind, zx_value record) {
  return fails(
      zxv_bind_method(make_instance, zx_props("kind", kind, "record", record)));
}

int main(void) {
  zx_value first = made(129), second = made(129), base = made(128), frozen = made(129);
  zx_set(first, "own", 1);
  zxv_prevent_extensions(frozen);
  show("own key", zx_get(first, "own"));
  show("key of nobody", zx_get(first, "nothing"));
  printf("has it: %d\n", (int)zx_number(zxv_property_has(first, zx("nothing"))));

  puts("key of the base only");
  show("area", zx_method(first, "area"));
  puts("key of both");
  show("name", zx_get(first, "name"));
  show("side", zx_get(second, "side"));
  show("base", zx_get(base, "name"));
  show("symbol", zxv_property_get(second, zxv_shared_key(zx("tag")), second));
  show("frozen", zx_get(frozen, "side"));

  zx_value square = zxv_kind_parent(zx(129)), shape = zxv_kind_parent(zx(128));
  zx_value later = made(129);
  printf("same parent: %d %d %d %d\n", zxv_same(zxv_get_prototype(first), square),
         zxv_same(zxv_get_prototype(frozen), square),
         zxv_same(zxv_get_prototype(later), square),
         zxv_same(zxv_get_prototype(square), shape));
  zx_set(shape, "color", "red");
  zx_set(square, "side", 5);
  show("added to the base", zx_get(later, "color"));
  show("changed", zx_get(first, "side"));
  zx_set(later, "side", 6);
  show("own now", zx_get(later, "side"));
  show("not the others", zx_get(second, "side"));
  zxv_set_prototype(second, zx_props("side", 7));
  show("a parent of its own", zx_get(second, "side"));

  puts("failing once");
  zx_value failing = made(130);
  zx_value result = name_of(failing);
  printf("fails: %d ", !zx_truth(zx_get(result, 0)));
  show("with", zx_get(result, 1));
  show("then", zx_get(failing, "name"));

  printf("needs itself: %d\n", !zx_truth(zx_get(name_of(made(131)), 0)));
  printf("still: %d\n", !zx_truth(zx_get(name_of(made(131)), 0)));
  puts("needs another");
  show("user", zx_get(made(133), "name"));

  printf("no parent of arrays: %d\n",
         zxv_value_type(zxv_kind_parent(zx(2))) == ZXV_NULL);
  printf("refused: %d %d %d %d %d\n", refuses(zx(200), zx_object()),
         refuses(zx(1), zx_object()), refuses(zx("128"), zx_object()),
         refuses(zx(128), zx_array()), refuses(zx(128), first));

  puts("written first");
  zx_value written = made(134);
  zx_set(written, "other", 1);
  puts("a key of the parent");
  zx_set(written, "name", "mine");
  show("name", zx_get(written, "name"));
  puts("asked for");
  zx_value asked = zxv_get_prototype(made(135));
  printf("same: %d\n", zxv_same(asked, zxv_kind_parent(zx(135))));

  puts("a parent that inherits");
  zx_value heir = zx_object();
  zxv_set_prototype(heir, made(136));
  show("key of nobody", zx_get(heir, "nothing"));
  show("name", zx_get(heir, "name"));
  zx_set(heir, "name", "its own");
  show("own", zx_get(heir, "name"));

  zx_get(made(132), "name");
  puts("not reached");
  return 0;
}
