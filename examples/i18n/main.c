#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)

static void advance(Value state) {
  zx_call(zx_get(state, 1), ((int)zx_number(zx_get(state, 0)) + 1) % 3);
}

static Value content(void) {
  Value language = zx_call(REACT(useState), 0);
  Value catalogs = zx_list("greeting|Hello\nnext|Change language\n",
                           "greeting|Hallo\nnext|Sprache wechseln\n",
                           "greeting|Hola\nnext|Cambiar idioma\n");
  Value translate =
      zx_call(zx_import("../../modules/i18n/i18n.ts", "createI18n"), catalogs);
  Value text = zx_call(REACT(createElement), "p", zx_object(),
                       zx_call(translate, zx_get(language, 0), "greeting"));
  Value button = zx_call(REACT(createElement), "button",
                         zx_props("onClick", zx_bind(advance, language)),
                         zx_call(translate, zx_get(language, 0), "next"));
  return zx_call(REACT(createElement), "div", zx_props("padding", 20, "gap", 12),
                 zx_list(text, button));
}

Value zx_view(void) {
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Translation example", "w", 320, "h", 160),
                 zx_call(REACT(createRoot), content));
}
