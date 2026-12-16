/* Private regression for the bounded parse cache; no test API is published. */
#include <zx.h>
/* The included implementation's imports stay relative to its owning module. */
#undef zxv_import
#define zxv_import(path, symbol) __zxv_import("../../modules/ui/" path, symbol)
#include "../../modules/ui/markdown-view.c"
#undef zxv_import
#define zxv_import __zxv_import

static void require_cache(int condition, const char *message) {
  if (!condition) {
    zxv_throw(zxv_string(message));
  }
}

static zx_value verify_cache(zx_value context, zx_value arguments) {
  (void)context;
  (void)arguments;
  document_cache_count = document_cache_units = 0;
  zx_value dialect = document_dialect(zxv_undefined());
  zx_value source = zxv_string("# Cache one");
  zx_value first = cached_fragment(source, dialect);
  size_t retained = document_cache_units;
  require_cache(zxv_equal(first, cached_fragment(source, dialect)),
                "cache hit must reuse parsed fragment");
  require_cache(document_cache_count == 1 && document_cache_units == retained,
                "cache hit must not retain twice");
  zx_value different = document_dialect(zx_props("gfm", zxv_boolean(0)));
  require_cache(!zxv_equal(first, cached_fragment(source, different)),
                "option change must parse separately");
  require_cache(document_cache_count == 2, "distinct options retained separately");
  for (int i = 0; i < 6; i++) {
    cached_fragment(zxv_concat(zxv_string("Other "), zxv_number(i)), dialect);
  }
  require_cache(document_cache_count == 8, "cache entry bound reached");
  cached_fragment(source, dialect);
  cached_fragment(zxv_string("Ninth source"), dialect);
  require_cache(document_cache_count == 8, "ninth source must evict one entry");
  require_cache(zxv_equal(first, cached_fragment(source, dialect)),
                "recent hit must survive eviction");
  require_cache(!zxv_equal(u_at(u_at(document_cache, 0), 0), source),
                "least recently used options entry evicted");

  document_cache_count = document_cache_units = 0;
  zx_value medium = zx_method(zxv_string("x"), "repeat", 60000);
  for (int i = 0; i < 3; i++) {
    cached_fragment(zxv_concat(medium, zxv_number(i)), dialect);
    require_cache(document_cache_units <= 262144 && document_cache_count <= 8,
                  "retained cache must stay bounded");
  }
  require_cache(document_cache_count == 2, "unit budget must evict before entry limit");
  retained = document_cache_units;
  zx_value large = zx_method(zxv_string("x"), "repeat", 140000);
  zx_value oversized = cached_fragment(large, dialect);
  require_cache(u_length(u_get(oversized, "children")) > 0,
                "oversized document must render");
  require_cache(document_cache_count == 2 && document_cache_units == retained,
                "oversized document must not be retained");
  require_cache(!zxv_equal(oversized, cached_fragment(large, dialect)),
                "oversized document must remain uncached");
  zxv_print(zxv_string("PASS Markdown document bounded parse cache"));
  return zxv_undefined();
}

static void zx_module_init(void) {
  zxv_export("verifyCache", zxv_bind(verify_cache, zxv_undefined()), "() => void");
}
