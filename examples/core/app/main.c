#include <zx.h>

int main(void) {
  Value valid = zx_import("../../../modules/app/links.c", "validLinkName");
  Value encode = zx_import("../../../modules/app/links.c", "encodeLinkEdit");
  Value edit = zx_props("base", "r1", "id", "edit", "session_id", "row", "deleted",
                        zx_bool(0), "rounds", zx_list(7));
  zxv_print(zx_call(valid, "notes.v1"));
  zxv_print(zx_call(encode, edit));
  return 0;
}
