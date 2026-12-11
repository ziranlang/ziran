BUILD_DIR ?= build
CACHE_HOME := $(if $(filter /%,$(XDG_CACHE_HOME)),$(XDG_CACHE_HOME),$(HOME)/.cache)
PROJECT_KEY = $(shell printf '%s' '$(CURDIR)' | sha256sum | cut -d' ' -f1)
PROJECT_CACHE = $(CACHE_HOME)/ziran/projects/$(PROJECT_KEY)

CC ?= cc
CPPFLAGS ?= -Isrc
CFLAGS ?= -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS ?= -s -Wl,--gc-sections -Wl,--as-needed
LDLIBS ?= -lm -lX11 -lXft -lXrender -lXrandr -lfontconfig -lsqlite3
LDLIBS += $(shell pkg-config --libs pangocairo cairo-xlib)
CPPFLAGS += $(shell pkg-config --cflags xft pangocairo cairo-xlib 2>/dev/null)
SQLITE_HOME ?= $(HOME)/.local/sqlite3
comma := ,
CPPFLAGS += $(if $(wildcard $(SQLITE_HOME)/include/sqlite3.h),-I$(SQLITE_HOME)/include)
LDFLAGS += $(if $(wildcard $(SQLITE_HOME)/lib/libsqlite3.so),-L$(SQLITE_HOME)/lib -Wl$(comma)-rpath$(comma)$(SQLITE_HOME)/lib)

LAYOUT_SRCS := src/ui/layout/box.c src/ui/layout/scene.c src/ui/layout/text.c src/ui/layout/flex.c src/ui/layout/flex_column.c src/ui/layout/grid.c src/ui/layout/scroll.c src/ui/layout/overlays.c src/ui/layout/controls.c src/ui/layout/images.c src/ui/layout/node.c

SCENE3D_SRCS := src/ui/scene3d.c src/ui/scene3d_layout.c src/ui/scene3d_geometry.c src/ui/scene3d_math.c src/ui/scene3d_color.c
HDRS := src/app.h src/platform.h src/bundle_internal.h src/bundle_format.h src/elements.h src/accessibility.h src/ui/text_input.h src/platform/x11/clipboard.h
HDRS += src/zx/styles.h src/ui/labels.h src/ui/choice.h src/ui/range.h src/ui/select.h src/ui/pointer.h src/ui/damage.h src/platform/x11/frame.h src/ui/css/css.h src/ui/css/internal.h
HDRS += src/platform/x11/images.h src/platform/x11/image_mask.h src/platform/x11/text.h src/platform/x11/text_field.h src/ui/text_layout.h
HDRS += src/ui/masks.h src/ui/text_words.h src/numeric_text.h src/platform/x11/shadows.h src/ui/svg_path.h src/ui/layout/internal.h src/zx/ui/internal.h
CSS_MOTION_SRCS := src/ui/css/motion.c src/ui/css/motion_spec.c src/ui/css/motion_values.c
CSS_NUMERIC_SRCS := src/ui/css/numeric.c src/ui/css/syntax.c src/ui/css/logical.c src/ui/css/color.c src/ui/css/supports.c src/ui/css/gradient.c src/ui/css/grid.c src/ui/css/grid_values.c src/ui/css/tree_selectors.c src/ui/css/border.c src/ui/css/corner.c src/ui/css/background.c src/ui/css/font.c src/ui/css/outline.c src/ui/css/shadow_values.c src/ui/css/text_decoration.c
HDRS += src/ui/css/numeric.h src/ui/css/syntax.h src/ui/css/logical.h src/ui/css/color.h
HDRS += src/ui/css/grid.h src/ui/css/grid_values.h src/ui/css/tree_selectors.h src/ui/css/border.h src/ui/css/corner.h src/ui/css/background.h src/ui/css/font.h src/ui/css/outline.h src/ui/css/shadow_values.h src/ui/css/text_decoration.h src/ui/css/decoration_types.h src/ui/css/background_types.h src/ui/css/border_types.h
HDRS += src/ui/css/gradient.h src/platform/x11/gradient.h
HDRS += src/ui/css/motion.h

all: $(BUILD_DIR)/ziran-compile $(BUILD_DIR)/ziran-run $(BUILD_DIR)/zx_embed.a $(BUILD_DIR)/zx_embed.so

check:
	npm run check

android:
	@./android/build.sh

android-install:
	@./android/build.sh install

android-run:
	@./android/build.sh run

clean:
	rm -rf $(BUILD_DIR) "$(PROJECT_CACHE)"

.PHONY: all check android android-install android-run clean

# UI-independent ZX execution and checked TypeScript frontend.
ZX_CORE := src/zx/value.c src/zx/native.c src/zx/table.c src/zx/lua.c src/zx/protect.c src/zx/number.c src/zx/load.c src/zx/json.c src/zx/resources.c src/zx/apps.c
ZX_CORE += src/zx/async.c src/zx/lua/context.c
ZX_POSIX_HOST := src/platform/posix/host.c
ZX_HEADERS := src/numeric_text.h src/zx/runtime.h src/zx/heap.h src/zx/image.h src/zx/lua_ops.h src/zx/json.h src/zx/opcodes.h src/zx/instructions.def src/zx/sha256.h

COMPILER_SRCS := src/compiler/main.c src/compiler/image.c src/compiler/native.c src/compiler/native_counts.c src/compiler/native_profile.c
COMPILER_SRCS += src/compiler/process.c src/compiler/run_image.c src/compiler/services.c src/compiler/natives.c src/compiler/build.c src/compiler/inspect.c
COMPILER_SRCS += src/compiler/packages.c src/compiler/package_update.c
COMPILER_SRCS += src/zx/execute.c
COMPILER_SRCS += src/compiler/memory.c src/compiler/lexer.c src/compiler/parser.c src/compiler/type_syntax.c src/compiler/jsx.c src/compiler/modules.c src/compiler/bind.c src/compiler/types.c src/compiler/type_operators.c src/compiler/check.c src/compiler/check_types.c src/compiler/check_flow.c src/compiler/check_discriminant.c src/compiler/check_expression.c src/compiler/interface.c src/compiler/lower.c
COMPILER_SRCS += src/compiler/lua/lexer.c src/compiler/lua/parser.c src/compiler/lua/lower.c
COMPILER_SRCS += src/compiler/c99/lexer.c src/compiler/c99/preproc.c src/compiler/c99/parser.c src/compiler/c99/types.c src/compiler/c99/lower.c
COMPILER_SRCS += src/compiler/inspect_html.c src/ui/html/attributes.c src/ui/html/reflection.c src/ui/html/document.c src/ui/html/storage.c src/ui/html/tokenizer.c src/ui/html/references.c
HTML_DOCUMENT_HEADERS := src/ui/html/document.h src/ui/html/internal.h src/ui/html/named-references.inc
COMPILER_FLAGS := -std=gnu11 -O2 -Wall -Wextra -DZIRAN_NATIVE -Isrc
$(BUILD_DIR)/ziran-icons: src/compiler/icons.c
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=c99 -O2 -Wall -Wextra $(shell pkg-config --cflags libpng) -o $@ $< $(shell pkg-config --libs libpng)

$(BUILD_DIR)/ziran-android-crypto: src/compiler/android_crypto/main.c src/compiler/android_crypto/profile.c src/compiler/android_crypto/profile.h
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=c99 -O2 -Wall -Wextra -o $@ src/compiler/android_crypto/main.c src/compiler/android_crypto/profile.c

$(BUILD_DIR)/ziran-compile: $(COMPILER_SRCS) $(HTML_DOCUMENT_HEADERS) src/compiler/compiler.h src/compiler/source.h src/compiler/parser.h src/compiler/frontend.h src/compiler/check.h src/compiler/driver.h src/compiler/providers.h src/compiler/packages.h src/zx/run_config.h src/compiler/lua/lua.h src/compiler/c99/c99.h $(ZX_CORE) $(ZX_HEADERS) Makefile tools/compiler-cache.py | ziran-compiler-mode
	@mkdir -p $(BUILD_DIR)
	# Concurrent inspect-html calls must never see a half-linked compiler.
	@set -e; output=$$(mktemp "$(@D)/.ziran-compile.XXXXXXXX"); \
	trap 'rm -f "$$output"' EXIT; \
	python3 tools/compiler-cache.py "$(PROJECT_CACHE)/compiler" "$$output" $(CC) $(COMPILER_FLAGS) -- $(COMPILER_SRCS) $(ZX_CORE); \
	chmod u+x "$$output"; \
	mv -f "$$output" "$@"

# Make timestamps do not record permission changes. Repair a current compiler
# before launchers hand it to native-env, preserving the owner umask.
.PHONY: ziran-compiler-mode
ziran-compiler-mode:
	@if test -f $(BUILD_DIR)/ziran-compile && ! test -x $(BUILD_DIR)/ziran-compile; then chmod u+x $(BUILD_DIR)/ziran-compile; fi

# Package images use this compiler. Report its preprocessing inputs with the
# same sources and flags so the publisher can check untracked dependencies.
.PHONY: ziran-compiler-inputs
ziran-compiler-inputs:
	@printf 'ziran-compile: %s\n' $(MAKEFILE_LIST) tools/compiler-cache.py
	@$(CC) $(COMPILER_FLAGS) -MM -MT ziran-compile $(COMPILER_SRCS) $(ZX_CORE)

ZX_RUN_SRCS := src/zx/main.c src/zx/runner.c src/zx/execute.c $(ZX_CORE) modules/host/services.c modules/host/c_service.c
ZX_RUN_HEADERS := src/zx/run_config.h src/zx/runner.h modules/host/services.h modules/host/c_service.h
ZX_RUN_FLAGS := -DZIRAN_POSIX_RUNNER -Imodules/host -Wl,--export-dynamic

$(BUILD_DIR)/ziran-run: $(ZX_RUN_SRCS) $(ZX_RUN_HEADERS) $(ZX_HEADERS) $(ZX_POSIX_HOST) Makefile
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Isrc $(ZX_RUN_FLAGS) -o $@ $(ZX_RUN_SRCS) $(ZX_POSIX_HOST) -lm -ldl

ZX_UI_ADAPTER := src/zx/scene3d_values.c src/zx/ui/host.c src/zx/ui/properties.c src/zx/ui/tree.c src/zx/ui/input.c src/zx/ui/controls.c src/zx/ui/click.c src/zx/ui/pointer.c src/zx/ui/view.c src/zx/ui/motion.c

ZX_UI_HOST := $(ZX_UI_ADAPTER) src/zx/frames.c src/zx/events.c src/zx/styles.c src/ui/text_input.c src/ui/text_layout.c src/ui/masks.c src/ui/select.c src/ui/choice.c src/ui/range.c src/ui/range_values.c src/ui/labels.c src/platform/x11/text.c src/platform/x11/text_field.c $(LAYOUT_SRCS) src/ui/svg.c src/ui/svg_path.c $(SCENE3D_SRCS) src/accessibility.c src/platform/x11/platform.c src/platform/x11/frame.c src/platform/x11/shadows.c src/ui/damage.c src/platform/x11/clipboard.c src/ui/css/stylesheet.c src/ui/css/computed.c src/ui/css/selectors.c src/ui/css/values.c src/ui/css/declarations.c src/ui/css/typography.c src/ui/css/shadows.c src/ui/css/media.c src/platform/posix/zx_data.c src/platform/posix/data.c $(ZX_POSIX_HOST)
ZX_UI_HOST += src/platform/x11/gradient.c
ZX_UI_HOST += src/platform/x11/images.c src/platform/x11/image_mask.c
ZX_UI_HOST += src/ui/bounds.c src/ui/scroll.c src/zx/ui/hover.c
ZX_UI_HOST += src/ui/popover.c src/ui/tree.c src/ui/dialog.c src/ui/pointer.c src/ui/gauge.c modules/graphics/cairo_x11.c
ZX_UI_HOST += $(CSS_MOTION_SRCS)
ZX_UI_HOST += $(CSS_NUMERIC_SRCS)
ZX_UI_HOST += modules/three/renderer.c modules/three/x11.c modules/three/surface.c
ZX_UI_HOST += modules/avif/decode.c modules/avif/x11.c
HDRS += src/ui/bounds.h src/ui/scroll.h src/ui/gauge.h
HDRS += src/ui/popover.h src/ui/tree.h src/ui/dialog.h src/zx/events.h src/zx/frames.h src/ui/svg.h src/ui/scene3d.h src/ui/scene3d_internal.h src/ui/scene3d_math.h src/platform/x11/svg.h src/platform/x11/scene3d.h modules/three/renderer.h modules/three/surface.h src/zx/scene3d_values.h modules/avif/decode.h src/platform/x11/appearance.h

$(BUILD_DIR)/ziran-ui: $(ZX_RUN_SRCS) $(ZX_RUN_HEADERS) src/zx/ui.h $(ZX_HEADERS) Makefile $(ZX_UI_HOST) $(HDRS) src/data.h src/ui/css/css.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(shell pkg-config --cflags libpng libwebp libavif xrender cairo-xlib gdk-pixbuf-2.0 egl glesv2) -std=gnu11 -O2 -Wall -Wextra $(LDFLAGS) -DZIRAN_UI $(ZX_RUN_FLAGS) -o $@ $(ZX_RUN_SRCS) $(ZX_UI_HOST) -lm -ldl $(LDLIBS) $(shell pkg-config --libs libpng libwebp libavif xrender cairo-xlib gdk-pixbuf-2.0 egl glesv2)

$(BUILD_DIR)/zx_embed.a: src/zx_embed.c src/zx_embed.h Makefile
	@mkdir -p $(BUILD_DIR)
	@object=$$(mktemp -d)/zx_embed.o; \
	$(CC) $(CPPFLAGS) $(shell pkg-config --cflags x11) -std=gnu11 -O2 -Wall -Wextra -Isrc -c src/zx_embed.c -o $$object && \
	ar rcs $@ $$object && rm -rf $$(dirname $$object)

$(BUILD_DIR)/zx_embed.so: src/zx_embed.c src/zx_embed.h Makefile
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(shell pkg-config --cflags x11) -std=gnu11 -O2 -Wall -Wextra -Isrc -fPIC -shared -Wl,-soname,zx_embed.so -o $@ src/zx_embed.c $(shell pkg-config --libs x11)

ziran: $(BUILD_DIR)/ziran-compile $(BUILD_DIR)/ziran-run

.PHONY: ziran
