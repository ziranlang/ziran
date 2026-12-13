#include "sampling.h"

#define MARKED(name) zx_import("../../../modules/text/marked", #name)

static int parse_edits(int incremental) {
  Value document = zx_call(MARKED(createDocument));
  Value parse = incremental ? zx_get(document, "parse") : MARKED(parse);
  Value before = zx("# Journal\n\n"), after = zx("");
  for (int i = 0; i < 12; i++) {
    before = zx_join(before, "Part ", i,
                     " has **bold** text and [a link](https://ziran-lang.org/).\n\n");
    after = zx_join(after, "Section ", i, " has `code`, *emphasis* and 界.\n\n");
  }
  Value first = zx_join(before, "The **old** paragraph.\n\n", after);
  Value second = zx_join(before, "The **new** paragraph.\n\n", after);
  int edit = 0;
  for (int sample = -WARMUP; sample < SAMPLES; sample++) {
    int count = 0, reused = -1;
    double start = zxv_now(), elapsed = 0;
    Value html = zx_undefined(), stats = zx_undefined();
    do {
      html = zx_call(parse, edit++ % 2 ? first : second);
      stats = zx_method(document, "stats");
      int same = (int)zx_number(zx_get(stats, "reused"));
      if (reused < 0 || same < reused) {
        reused = same;
      }
      count++;
      elapsed = zxv_now() - start;
    } while (sample >= 0 && (elapsed < SAMPLE_MS || count % 2 == 0));
    if (sample >= 0) {
      zxv_print(zxv_json_stringify(zx_props("ms", elapsed / count, "steps", count,
                                            "total", zx_get(stats, "blocks"), "reused",
                                            reused, "output", html)));
    }
  }
  return 0;
}

/* One document with the block and inline syntax an editor meets every day. */
static int parse_document(void) {
  Value parse = MARKED(parse);
  Value source = zx("# Field manual\n\n");
  for (int i = 0; i < 40; i++) {
    source = zx_join(
        source, "## Section ", i, "\n\nParagraph ", i,
        " has **strong**, _emphasis_, `code`, a [link](https://example.org/", i,
        ") and ~~deleted~~ text.\nIts second line cites <https://example.com/", i,
        "> and a [reference][ref", i % 7, "].\n\n",
        "- item one\n- item two with *emphasis*\n  - nested item ", i,
        "\n- [x] task item\n\n> Quote line one\n> quote line two\n\n",
        "```js\nconst value = ", i, ";\n```\n\n| Name | Value |\n|------|------:|\n| a",
        i, " | ", i, " |\n| b | 2 |\n\n1. first\n2. second\n\n---\n\n");
  }
  for (int i = 0; i < 7; i++) {
    source = zx_join(source, "[ref", i, "]: https://example.org/ref", i, " \"Title ", i,
                     "\"\n");
  }
  double bytes =
      zx_number(zx_call(zx_import("../../../modules/text/utf8", "byteLength"), source));
  Value html = zx_undefined();
  for (int sample = -WARMUP; sample < SAMPLES; sample++) {
    int count = 0;
    double start = zxv_now(), elapsed = 0;
    do {
      html = zx_call(parse, source);
      count++;
      elapsed = zxv_now() - start;
    } while (sample >= 0 && elapsed < SAMPLE_MS);
    if (sample >= 0) {
      zxv_print(zxv_json_stringify(
          zx_props("ms", elapsed / count, "steps", count, "bytes", bytes)));
    }
  }
  zxv_print(zxv_json_stringify(zx_props("output", html)));
  return 0;
}
