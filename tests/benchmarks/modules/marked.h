#include <zx.h>

static int parse_edits(int incremental) {
  Value document = zx_call(zx_import("../../../modules/text/marked", "createDocument"));
  Value parse = incremental ? zx_get(document, "parse")
                            : zx_import("../../../modules/text/marked", "parse");
  Value before = zx("# Journal\n\n"), after = zx("");
  for (int i = 0; i < 12; i++) {
    before = zx_join(before, "Part ", i,
                     " has **bold** text and [a link](https://ziran-lang.org/).\n\n");
    after = zx_join(after, "Section ", i, " has `code`, *emphasis* and 界.\n\n");
  }
  Value first = zx_join(before, "The **old** paragraph.\n\n", after);
  Value second = zx_join(before, "The **new** paragraph.\n\n", after);
  for (int i = 0; i < 23; i++) {
    double start = zxv_now();
    Value html = zx_call(parse, i % 2 ? first : second);
    double elapsed = zxv_now() - start;
    if (i >= 3) {
      Value stats = zx_method(document, "stats");
      zxv_print(zxv_json_stringify(zx_props("ms", elapsed, "total",
                                            zx_get(stats, "blocks"), "reused",
                                            zx_get(stats, "reused"), "output", html)));
    }
  }
  return 0;
}
