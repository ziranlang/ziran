#include "providers.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char *suffix(Driver *d, const char *file, const char *extension) {
  size_t a = strlen(file), b = strlen(extension);
  char *out = source_alloc(&d->arena, a + b + 1);
  memcpy(out, file, a);
  memcpy(out + a, extension, b);
  return out;
}

void driver_package_flags(Driver *d, char *flags) {
  char *save;
  for (char *word = strtok_r(flags, " \t\r\n", &save); word;
       word = strtok_r(NULL, " \t\r\n", &save)) {
    driver_argument(d, word);
    /* Keep non-system dependencies discoverable when the linker output runs. */
    if (!d->windows && !strncmp(word, "-L/", 3)) {
      driver_argument(d, "-Xlinker");
      driver_argument(d, "-rpath");
      driver_argument(d, "-Xlinker");
      driver_argument(d, word + 2);
    }
  }
}

static void packages(Driver *d, const char *const *names) {
  Driver pkg = {.root = d->root, .runtime = d->runtime};
  driver_argument(&pkg, "pkg-config");
  driver_argument(&pkg, "--cflags");
  driver_argument(&pkg, "--libs");
  for (size_t i = 0; names[i]; i++) {
    driver_argument(&pkg, names[i]);
  }
  char *text = driver_capture(&pkg), *copy = source_text(&d->arena, text, strlen(text));
  source_free(&pkg.arena);
  free(pkg.args);
  driver_package_flags(d, copy);
}

void driver_ui_core_sources(Driver *d, ZxValue sources) {
  static const char *const ui[] = {"src/zx/ui/host.c",
                                   "src/zx/ui/properties.c",
                                   "src/zx/scene3d_values.c",
                                   "src/zx/ui/tree.c",
                                   "src/zx/ui/input.c",
                                   "src/zx/ui/controls.c",
                                   "src/zx/ui/click.c",
                                   "src/zx/ui/pointer.c",
                                   "src/zx/ui/hover.c",
                                   "src/zx/ui/view.c",
                                   "src/zx/ui/motion.c",
                                   "src/zx/events.c",
                                   "src/zx/frames.c",
                                   "src/zx/styles.c",
                                   "src/ui/text_input.c",
                                   "src/ui/text_layout.c",
                                   "src/ui/masks.c",
                                   "src/ui/select.c",
                                   "src/ui/choice.c",
                                   "src/ui/range.c",
                                   "src/ui/range_values.c",
                                   "src/ui/gauge.c",
                                   "src/ui/labels.c",
                                   "src/ui/scroll.c",
                                   "src/ui/bounds.c",
                                   "src/ui/dialog.c",
                                   "src/ui/popover.c",
                                   "src/ui/tree.c",
                                   "src/ui/pointer.c",
                                   "src/ui/svg.c",
                                   "src/ui/svg_path.c",
                                   "src/ui/scene3d.c",
                                   "src/ui/scene3d_layout.c",
                                   "src/ui/scene3d_geometry.c",
                                   "src/ui/scene3d_math.c",
                                   "src/ui/scene3d_color.c",
                                   "src/ui/layout/box.c",
                                   "src/ui/layout/scene.c",
                                   "src/ui/layout/text.c",
                                   "src/ui/layout/flex.c",
                                   "src/ui/layout/flex_column.c",
                                   "src/ui/layout/grid.c",
                                   "src/ui/layout/scroll.c",
                                   "src/ui/layout/overlays.c",
                                   "src/ui/layout/controls.c",
                                   "src/ui/layout/images.c",
                                   "src/ui/layout/node.c",
                                   "src/accessibility.c",
                                   "src/ui/damage.c",
                                   "src/ui/css/stylesheet.c",
                                   "src/ui/css/computed.c",
                                   "src/ui/css/selectors.c",
                                   "src/ui/css/values.c",
                                   "src/ui/css/numeric.c",
                                   "src/ui/css/syntax.c",
                                   "src/ui/css/logical.c",
                                   "src/ui/css/color.c",
                                   "src/ui/css/supports.c",
                                   "src/ui/css/gradient.c",
                                   "src/ui/css/grid.c",
                                   "src/ui/css/grid_values.c",
                                   "src/ui/css/tree_selectors.c",
                                   "src/ui/css/border.c",
                                   "src/ui/css/corner.c",
                                   "src/ui/css/background.c",
                                   "src/ui/css/font.c",
                                   "src/ui/css/outline.c",
                                   "src/ui/css/shadow_values.c",
                                   "src/ui/css/text_decoration.c",
                                   "src/ui/css/declarations.c",
                                   "src/ui/css/typography.c",
                                   "src/ui/css/shadows.c",
                                   "src/ui/css/media.c",
                                   "src/ui/css/motion.c",
                                   "src/ui/css/motion_spec.c",
                                   "src/ui/css/motion_values.c",
                                   NULL};
  for (size_t i = 0; ui[i]; i++) {
    char *path = driver_path(d, d->root, ui[i]);
    if (sources.type == ZX_ARRAY) {
      zx_set(d->runtime, sources, zx_number(sources.heap->length),
             zx_utf8(d->runtime, path));
    } else {
      driver_argument(d, path);
    }
  }
}

void driver_ui_sources(Driver *d) {
  driver_ui_core_sources(d, zx_void());
  driver_argument(d, driver_path(d, d->root, "src/platform/posix/zx_data.c"));
  driver_argument(d, driver_path(d, d->root, "src/platform/posix/data.c"));
}

void driver_ui_libraries(Driver *d) {
  driver_argument(d, "-lsqlite3");
  const char *sqlite = getenv("SQLITE_HOME");
  if (!sqlite && getenv("HOME")) {
    sqlite = driver_path(d, getenv("HOME"), ".local/sqlite3");
  }
  if (sqlite && !access(driver_path(d, sqlite, "lib/libsqlite3.so"), R_OK)) {
    driver_argument(d, "-I");
    driver_argument(d, driver_path(d, sqlite, "include"));
    driver_argument(d, "-L");
    driver_argument(d, driver_path(d, sqlite, "lib"));
    driver_argument(d, suffix(d, "-Wl,-rpath,", driver_path(d, sqlite, "lib")));
  }
}

void driver_native(Driver *d, const char *target, const char *output) {
  d->windows = !strcmp(target, "windows");
  ZxProgram *p = &d->runtime->program;
  if (d->windows && p->view >= 0) {
    zx_error("the Windows target requires a native window provider");
  }
  driver_directory(output);
  const char *scratch = driver_build_scratch(d);
  const char *source = driver_path(d, scratch, "app.c");
  FILE *out = fopen(source, "wb");
  if (!out) {
    zx_error("cannot write %s", source);
  }
  setvbuf(out, NULL, _IOFBF, 1024 * 1024);
  unsigned char *compiled = compiler_native_selection(&d->runtime->program);
  compiler_emit_native(out, &d->runtime->program, 0, compiled);
  free(compiled);
  fputs("const char zx_app_root[]=\"", out);
  for (const char *c = d->app_root ? d->app_root : ""; *c; c++) {
    fprintf(out, *c == '"' || *c == '\\' ? "\\%c" : "%c", *c);
  }
  fputs("\";\n", out);
  if (fclose(out)) {
    zx_error("cannot finish %s", source);
  }
  const char *cc = getenv(d->windows ? "ZIRAN_WINDOWS_CC" : "CC");
  driver_argument(d, cc ? cc : d->windows ? "x86_64-w64-mingw32-gcc" : "cc");
  if (d->windows) {
    driver_argument(d, "-mcrtdll=ucrt");
    driver_argument(d, "-DWIN32_LEAN_AND_MEAN");
  }
  static const char *const flags[] = {"-std=gnu11",     "-O2", "-Wall", "-Wextra",
                                      "-DZIRAN_NATIVE", NULL};
  for (size_t i = 0; flags[i]; i++) {
    driver_argument(d, flags[i]);
  }
  const char *counts = getenv("ZIRAN_NATIVE_COUNTS");
  if (counts) {
    if (strcmp(counts, "1")) {
      zx_error("ZIRAN_NATIVE_COUNTS must be 1 when set");
    }
    driver_argument(d, "-DZIRAN_NATIVE_COUNTS");
  }
  driver_argument(d, "-I");
  driver_argument(d, driver_path(d, d->root, "src"));
  driver_argument(d, source);
  static const char *const core[] = {"src/zx/value.c",       "src/zx/native.c",
                                     "src/zx/table.c",       "src/zx/lua.c",
                                     "src/zx/protect.c",     "src/zx/number.c",
                                     "src/zx/load.c",        "src/zx/json.c",
                                     "src/zx/resources.c",   "src/zx/execute.c",
                                     "src/zx/apps.c",        "src/zx/async.c",
                                     "src/zx/lua/context.c", NULL};
  for (size_t i = 0; core[i]; i++) {
    driver_argument(d, driver_path(d, d->root, core[i]));
  }
  driver_argument(d, driver_path(d, d->root,
                                 d->windows ? "src/platform/windows/host.c"
                                            : "src/platform/posix/host.c"));
  int ui_host = p->view < 0 && driver_native_ui_host(d, target);
  if (p->view >= 0 || ui_host) {
    driver_ui_sources(d);
  }
  if (p->view >= 0) {
    static const char *const x11[] = {
        "src/platform/x11/text.c",      "src/platform/x11/text_field.c",
        "src/platform/x11/platform.c",  "src/platform/x11/frame.c",
        "src/platform/x11/shadows.c",   "src/platform/x11/gradient.c",
        "src/platform/x11/clipboard.c", NULL};
    for (size_t i = 0; x11[i]; i++) {
      driver_argument(d, driver_path(d, d->root, x11[i]));
    }
    static const char *const required[] = {"xft",        "xrender",    "xrandr",
                                           "pangocairo", "cairo-xlib", NULL};
    packages(d, required);
    unsigned features = compiler_ui_features(p);
    if (features & COMPILER_UI_SVG) {
      driver_argument(d, driver_path(d, d->root, "modules/graphics/cairo_x11.c"));
      static const char *const cairo[] = {"cairo-xlib", NULL};
      packages(d, cairo);
    }
    if (features & COMPILER_UI_3D) {
      driver_argument(d, driver_path(d, d->root, "modules/three/renderer.c"));
      driver_argument(d, driver_path(d, d->root, "modules/three/x11.c"));
      driver_argument(d, driver_path(d, d->root, "modules/three/surface.c"));
      static const char *const gl[] = {"egl", "glesv2", NULL};
      packages(d, gl);
    }
    if (features & COMPILER_UI_IMAGES) {
      driver_argument(d, driver_path(d, d->root, "src/platform/x11/images.c"));
      driver_argument(d, driver_path(d, d->root, "src/platform/x11/image_mask.c"));
      static const char *const codecs[] = {"libpng", "libwebp", "xrender",
                                           "gdk-pixbuf-2.0", NULL};
      packages(d, codecs);
    }
    if (features & COMPILER_UI_AVIF) {
      /* The explicit decoder provider already links its own copy. */
      if (!compiler_uses_native(p, "avif.decode")) {
        driver_argument(d, driver_path(d, d->root, "modules/avif/decode.c"));
      }
      driver_argument(d, driver_path(d, d->root, "modules/avif/x11.c"));
      static const char *const avif[] = {"libavif", NULL};
      packages(d, avif);
    }
    driver_argument(d, "-lX11");
    driver_argument(d, "-lfontconfig");
  }
  if ((p->view >= 0 || ui_host) && !d->windows) {
    driver_ui_libraries(d);
  }
  driver_services(d, target, driver_path(d, scratch, "services.h"), 1);
  if (d->windows) {
    driver_argument(d, "-lbcrypt");
    ZxValue libraries = d->windows_libraries;
    for (size_t i = 0; libraries.type == ZX_ARRAY && i < libraries.heap->length; i++) {
      const char *name = zx_to_utf8(d->runtime, libraries.heap->items[i]);
      driver_argument(d, suffix(d, "-l", name));
    }
  }
  driver_argument(d, "-lm");
  driver_argument(d, "-o");
  driver_argument(d, output);
  driver_run(d);
  driver_remove_build(scratch);
}
