BUILD_DIR ?= build
# One build folder per project: build/ here. What a build keeps for the next one lies in
# build/parts and in the build folders of the modules, see src/compiler/driver/parts.h.
# A second build tree inside the project is not allowed.
ifneq ($(abspath $(BUILD_DIR)),$(abspath build))
ifneq ($(filter-out $(abspath build)/%,$(filter $(abspath $(CURDIR))/%,$(abspath $(BUILD_DIR)))),)
$(error One build folder per project: use build/, not $(BUILD_DIR))
endif
endif
CACHE_HOME := $(if $(filter /%,$(XDG_CACHE_HOME)),$(XDG_CACHE_HOME),$(HOME)/.cache)
PROJECT_KEY = $(shell printf '%s' '$(CURDIR)' | sha256sum | cut -d' ' -f1)
PROJECT_CACHE = $(CACHE_HOME)/ziran/projects/$(PROJECT_KEY)

# Settings of this computer for every checkout, such as ZIRAN_SELF ?= 1.
-include $(HOME)/.config/ziran/build.mk
CC ?= cc
# CC builds every tool. SELF=1 builds the self-contained ones (ziran-compile, ziran-cache,
# the Android helper) with Ziran itself instead, much faster. CC then only builds the first
# ziran-compile, see tools/ziran-cc.sh. ZIRAN_SELF=1 in the environment or in build.mk does
# so unless a CC is given. SELF=0 turns it off.
SELF ?= $(if $(filter default file,$(origin CC)),$(ZIRAN_SELF))
HOST_SELF := $(if $(filter-out 0 no off false,$(SELF)),sh tools/ziran-cc.sh)
ifneq ($(HOST_SELF),)
SELF_MISSING := $(shell sh tools/ziran-cc.sh --check)
ifneq ($(SELF_MISSING),)
$(error $(SELF_MISSING). Build with SELF=0 to use $(CC))
endif
endif
# TCC=1 builds with TCC whatever Ziran does not. ziran-run then builds at once and
# interprets about three times slower. tools/tcc.sh finds a TCC or builds one. ZIRAN_TCC=1
# is the setting for a computer.
TCC ?= $(if $(filter default file,$(origin CC)),$(ZIRAN_TCC))
ifneq ($(filter-out 0 no off false,$(TCC)),)
override CC := $(CURDIR)/tools/tcc.sh
# TCC cannot include a binary file.
MASCOT_BYTES := $(abspath $(BUILD_DIR))/capybara.inc
TCC_INPUTS := tools/tcc.sh src/platform/posix/tcc.h
endif
# The compiler of finished tools for other people, where their own speed counts most.
PRODUCTION_CC ?= $(or $(ZIRAN_CLANG),clang)
# Ziran takes all files of a tool at once.
HOST_WHOLE := $(if $(HOST_SELF),$(HOST_SELF) -j 4)
CPPFLAGS ?= -Isrc
CFLAGS ?= -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS ?= -s -Wl,--gc-sections -Wl,--as-needed
LDLIBS ?= -lm -lX11 -lXft -lXrender -lXrandr -lfontconfig -lsqlite3
SQLITE_HOME ?= $(HOME)/.local/sqlite3
comma := ,
CPPFLAGS += $(if $(wildcard $(SQLITE_HOME)/include/sqlite3.h),-I$(SQLITE_HOME)/include)
HOST_LDFLAGS := $(LDFLAGS)
LDFLAGS += $(if $(wildcard $(SQLITE_HOME)/lib/libsqlite3.so),-L$(SQLITE_HOME)/lib -Wl$(comma)-rpath$(comma)$(SQLITE_HOME)/lib)

CSS_MOTION_SRCS := src/ui/css/motion.c src/ui/css/motion_spec.c src/ui/css/motion_values.c
CSS_NUMERIC_SRCS := src/ui/css/numeric.c src/ui/css/syntax.c src/ui/css/logical.c src/ui/css/color.c src/ui/css/effect.c src/ui/css/supports.c src/ui/css/gradient.c src/ui/css/grid.c src/ui/css/grid_values.c src/ui/css/tree_selectors.c src/ui/css/border.c src/ui/css/corner.c src/ui/css/background.c src/ui/css/font.c src/ui/css/outline.c src/ui/css/shadow_values.c src/ui/css/text_decoration.c

all: $(BUILD_DIR)/ziran-compile $(BUILD_DIR)/ziran-run $(BUILD_DIR)/zx_embed.a $(BUILD_DIR)/zx_embed.so

# Every tool again, from the start, so that nothing of a development build stays.
.PHONY: production
production:
	$(MAKE) -B SELF=0 TCC=0 CC="$(PRODUCTION_CC)" all

check:
	npm run check

android:
	@./android/build.sh

android-install:
	@./android/build.sh install

android-run:
	@./android/build.sh run

clean:
	rm -rf $(BUILD_DIR) modules/*/build/parts "$(PROJECT_CACHE)"

# Bootstrap the shared native retention policy without the compiler archive.
$(BUILD_DIR)/ziran-cache: Makefile src/compiler/tools/cache-retain.c src/compiler/driver/cache_retention.h
	@mkdir -p $(BUILD_DIR)
	@set -e; output=$$(mktemp "$(@D)/.ziran-cache.XXXXXXXX"); \
	trap 'rm -f "$$output"' EXIT; \
	$(or $(HOST_WHOLE),$(CC)) -std=c99 -O2 -Wall -Wextra -o "$$output" src/compiler/tools/cache-retain.c; \
	chmod u+x "$$output"; mv -f "$$output" "$@"

.PHONY: all check android android-install android-run clean

# UI-independent ZX execution and checked TypeScript frontend.
include zx-runtime/portable.mk
include zx-runner/desktop.mk
ZX_CORE := $(filter-out src/zx/launch.c src/zx/execute.c,$(ZX_PORTABLE)) src/zx/context.c $(ZX_DESKTOP)
ZX_JSON_HOST := modules/json/host.c
ZX_HEADERS := zx-runtime/portable.mk zx-runner/desktop.mk $(wildcard src/zx/*.h) src/numeric_text.h src/zx/instructions.def
ZX_HEADERS += modules/crypto/sha256.h modules/json/host.h
ZX_HEADERS += src/platform/image.h src/platform/image_file.h
ZX_HEADERS += src/platform/posix/linux.h src/platform/posix/linux_syscalls.h src/platform/posix/tk.h src/platform/window.h
ZX_HEADERS += modules/text/case.h modules/text/unicode_lower.h modules/text/unicode_upper.h
ZX_HEADERS += modules/math/random.h modules/math/scalar.h modules/math/libm.h modules/math/decimal.h modules/math/bigint.h modules/math/digits.h modules/text/pattern.h modules/time/gregorian.h modules/time/zone.h modules/bytes/ieee754.h modules/json/lex.h
ZX_HEADERS += src/pcre2.h modules/pcre2/ziran/pcre2.h modules/pcre2/ziran/config.h
ZX_HEADERS += modules/pcre2/src/pcre2.h.generic modules/pcre2/src/config.h.generic

# The standalone build and this SDK compile the same translation units.
COMPILER_LIST := src/compiler/tools/sources.list
COMPILER_UNITS := $(addprefix src/compiler/,$(file <$(COMPILER_LIST)))
COMPILER_SRCS := $(COMPILER_UNITS) src/zx/execute.c
HTML_DOCUMENT_SRCS := src/ui/html/attributes.c src/ui/html/reflection.c src/ui/html/document.c src/ui/html/storage.c src/ui/html/tokenizer.c src/ui/html/references.c
COMPILER_SRCS += $(HTML_DOCUMENT_SRCS)
HTML_DOCUMENT_HEADERS := src/ui/html/foreign.h src/ui/html/reflected_strings.h src/ui/html/document.h src/ui/html/internal.h src/ui/html/named-references.inc
# The SDK wrappers include Text sources directly. Track them without compiling them twice.
HTML_DOCUMENT_DEPS := $(patsubst src/ui/html/%,modules/text/html/%,$(filter-out src/ui/html/attributes.c,$(HTML_DOCUMENT_SRCS)) $(HTML_DOCUMENT_HEADERS))
HTML_DOCUMENT_DEPS += modules/text/html/warnings.c modules/text/html/warnings.h
HOST_COMMON := src/platform/files.c src/platform/streams.c
HOST_POSIX := src/platform/posix/environment.c src/platform/posix/files.c src/platform/posix/process.c
HOST_WINDOWS := src/platform/windows/environment.c src/platform/windows/files.c src/platform/windows/process.c src/platform/windows/host.c
HOST_HEADERS := src/platform/environment.h src/platform/files.h src/platform/streams.h src/platform/process.h
COMPILER_SRCS += $(HOST_COMMON) $(HOST_POSIX) $(ZX_JSON_HOST)
# The assembly reader shares the native assembler's parser and operand checks.
COMPILER_SRCS += modules/asm/ziran_asm.c
# `ziran cc` links Linux programs with these.
COMPILER_SRCS += modules/elf/ziran_elf.c modules/elf/ziran_elf_link.c modules/elf/ziran_elf_read.c
COMPILER_GLOBS := modules/asm/*.h modules/asm/*.inc modules/bytes/ieee754.h src/compiler/*/*.h src/compiler/*/*/*.h src/compiler/gpu/shaders/*.glsl src/compiler/frontends/c99/include/*.h modules/javascript/regexp_*.h
COMPILER_GLOBS += src/zx/wasm/*.h src/compiler/semantics/types/*.inc
COMPILER_FIXED_HEADERS := $(COMPILER_LIST) src/compiler/codegen/encode.h src/platform/compat.h $(HTML_DOCUMENT_HEADERS) $(HTML_DOCUMENT_DEPS) src/compiler/frontends/typescript/library.inc src/compiler/frontends/typescript/dom.inc src/elements.h src/zx/run_config.h modules/elf/bytes.h modules/elf/ziran_elf.h modules/elf/ziran_elf_link.h modules/elf/ziran_elf_read.h
COMPILER_HEADERS := $(wildcard $(COMPILER_GLOBS)) $(COMPILER_FIXED_HEADERS)
COMPILER_FLAGS := -std=gnu11 -O2 -Wall -Wextra -DZIRAN_NATIVE -Isrc
# Frontend packages publish their host units as archives rebuilt from these
# sources and headers. Keep the complete source inventory for Windows and
# dependency reporting. Each archive precedes the packages it imports from:
# Kotlin imports Java, and the TypeScript parser follows all its consumers.
FRONTEND_PACKAGES := kotlin java c99 go lua pascalscript python typescript
FRONTEND_PREFIXES := $(shell echo $(FRONTEND_PACKAGES) | tr a-z A-Z)
FRONTEND_CACHE := $(BUILD_DIR)/parts/frontends
$(foreach p,$(FRONTEND_PREFIXES),$(eval $(p)_FRONTEND_CACHE := $(FRONTEND_CACHE)))
$(foreach p,$(FRONTEND_PREFIXES),$(eval $(p)_FRONTEND_FLAGS := $(COMPILER_FLAGS)))
FRONTEND_MAKEFILES := $(FRONTEND_PACKAGES:%=src/compiler/frontends/%/frontend.mk)
include $(FRONTEND_MAKEFILES)
# Generated in the build folder and included by the frontend makefiles. Their
# sources and headers reach the input list through COMPILER_SRCS instead.
FRONTEND_DEPENDENCY_FILES := $(foreach p,$(FRONTEND_PREFIXES),$($(p)_FRONTEND_DEPENDENCIES))
FRONTEND_ARCHIVES := $(foreach p,$(FRONTEND_PREFIXES),$($(p)_FRONTEND_ARCHIVE))
FRONTEND_HOST_SRCS := src/compiler/frontends/java/parser.c $(foreach p,$(FRONTEND_PREFIXES),$($(p)_FRONTEND_SOURCES))
CLI_COMPILER_SRCS := $(filter-out $(FRONTEND_HOST_SRCS),$(COMPILER_SRCS))
ASSEMBLER_SOURCES := tools/assemble.c modules/asm/ziran_asm.c modules/elf/ziran_elf.c modules/cpp/cpp.c
ASSEMBLER_HEADERS := modules/bytes/ieee754.h $(wildcard modules/asm/*.h modules/asm/*.inc modules/elf/*.h modules/cpp/*.h)
$(BUILD_DIR)/ziran-asm: $(ASSEMBLER_SOURCES) $(ASSEMBLER_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=c99 -O2 -Wall -Wextra -o $@ $(ASSEMBLER_SOURCES) -lm

$(BUILD_DIR)/ziran-icons: src/compiler/tools/icons.c
	@mkdir -p $(BUILD_DIR)
	$(CC) -std=c99 -O2 -Wall -Wextra $(shell pkg-config --cflags libpng) -o $@ $< $(shell pkg-config --libs libpng)

# Only this host utility is self-contained. The NDK builds the target libraries.
ANDROID_PROFILE_CC = $(or $(HOST_SELF),$(CC))
$(BUILD_DIR)/ziran-android-crypto: src/compiler/tools/android_crypto/main.c src/compiler/tools/android_crypto/profile.c src/compiler/tools/android_crypto/profile.h Makefile
	@mkdir -p $(BUILD_DIR)
	$(ANDROID_PROFILE_CC) -std=c99 -O2 -Wall -Wextra -o $@ src/compiler/tools/android_crypto/main.c src/compiler/tools/android_crypto/profile.c

CLI_COMPILER_INPUTS := $(COMPILER_SRCS) $(COMPILER_FIXED_HEADERS) $(HOST_HEADERS) $(ZX_CORE) $(ZX_HEADERS) Makefile tools/compiler-cache.py tools/ziran-cc.sh $(TCC_INPUTS) $(FRONTEND_MAKEFILES)
# Ziran compiles every source at once, faster than the archives and the cache can help.
CLI_ARCHIVES := $(if $(HOST_WHOLE),,$(FRONTEND_ARCHIVES))
define BUILD_CLI
$(if $(HOST_WHOLE),sh tools/build-steady.sh $(1) $^ -- $(HOST_WHOLE) $(COMPILER_FLAGS) $(2) $(CLI_CHECK_FLAGS) $(sort $(COMPILER_SRCS) $(ZX_CORE)) -lm -o $(1),python3 tools/compiler-cache.py "$(BUILD_DIR)/parts/compiler/$(@F)" $(1) $(CC) $(COMPILER_FLAGS) $(2) $(CLI_CHECK_FLAGS) -- $(CLI_COMPILER_SRCS) $(ZX_CORE) --link $(FRONTEND_ARCHIVES) -lm)
endef
# Keep patterns in the compiler so a new header is visible before the next build.
# Expand the runner list at recipe time, after both targets have been declared.
# A compiler built with TCC=1 also builds the libraries of a program with TCC.
CLI_CHECK_FLAGS = $(if $(TCC_INPUTS),-DZIRAN_HOST_TCC) '-DZIRAN_COMPILER_INPUTS="$(sort $(CLI_COMPILER_INPUTS) $(COMPILER_GLOBS))"' '-DZIRAN_RUNNER_INPUTS="$(sort $(CLI_RUNNER_INPUTS) $(RUNNER_GLOBS))"'
# A selected host has its own filename. Both the archive and whole-program
# builds use the same selection, leaving the default compiler available.
.PHONY: compiler-languages
compiler-languages: export LANGUAGES := $(LANGUAGES)
compiler-languages: export BUILD_DIR := $(BUILD_DIR)
compiler-languages:
	@python3 -B src/compiler/tools/native_languages.py

ifneq ($(COMPILER_SUFFIX),)
CLI_COMPILER_INPUTS += src/compiler/tools/native_languages.py src/compiler/tools/bootstrap.py $(FRONTEND_PACKAGES:%=src/compiler/frontends/%/package.py)
endif
$(BUILD_DIR)/ziran-compile$(COMPILER_SUFFIX): $(CLI_COMPILER_INPUTS) $(wildcard $(COMPILER_GLOBS)) $(CLI_ARCHIVES)
	@mkdir -p $(BUILD_DIR)
	# Concurrent inspect-html calls must never see a half-linked compiler.
	@set -e; output=$$(mktemp "$(@D)/.ziran-compile.XXXXXXXX"); \
	trap 'rm -f "$$output"' EXIT; \
	$(call BUILD_CLI,"$$output",$(COMPILER_SELECTION_FLAGS)); \
	chmod u+x "$$output"; \
	mv -f "$$output" "$@"

# Its programs overwrite a record or an array where they would otherwise use its memory
# again, for tests/zx-image/record_shapes.py --spoil.
$(BUILD_DIR)/ziran-compile-spoil: $(BUILD_DIR)/ziran-compile
	@$(call BUILD_CLI,"$@",-DZIRAN_SPOIL)

# Make timestamps do not record permission changes. Repair a current compiler
# before launchers hand it to native-env, preserving the owner umask. As a target
# this would leave every package check with something to do.
ifneq ($(wildcard $(BUILD_DIR)/ziran-compile),)
$(shell test -x $(BUILD_DIR)/ziran-compile || chmod u+x $(BUILD_DIR)/ziran-compile)
endif

# Package images use this compiler. Report its preprocessing inputs with the
# same sources and flags so the publisher can check untracked dependencies.
.PHONY: ziran-compiler-inputs
ziran-compiler-inputs: # This computer's own settings are no source.
	@printf 'ziran-compile: %s\n' $(filter-out $(HOME)/.config/ziran/build.mk $(FRONTEND_DEPENDENCY_FILES),$(MAKEFILE_LIST)) tools/compiler-cache.py
	@$(CC) $(COMPILER_FLAGS) -MM -MT ziran-compile $(COMPILER_SRCS) $(ZX_CORE)

ZX_LAUNCH := $(ZX_DRIVER) src/zx/launch.c src/zx/execute.c $(ZX_CORE) $(ZX_JSON_HOST)
ZX_RUN_SRCS := $(ZX_LAUNCH) $(ZX_PROVIDER_LOADER) $(addprefix modules/host/,$(ZX_HOST_SERVICES))
RUNNER_GLOBS := src/ui/css/*.h
# The HTML document is a provider beside the runner, loaded only by images that use it.
ZX_HTML_SRCS := src/zx/provider_abi.c src/ui/html/provider.c src/ui/html/dom.c $(HTML_DOCUMENT_SRCS)
RUNNER_FIXED_HEADERS := modules/host/interfaces.h modules/host/terminals.h modules/host/process_info.h src/zx/cpu_profile.h src/zx/execution_profile.h $(HTML_DOCUMENT_HEADERS) src/platform/posix/image.h src/platform/launch_args.h src/platform/launch_json.h src/zx/launch.h src/zx/run_config.h src/zx/runner.h src/zx/hot_code.h modules/host/services.h modules/host/c_service.h
ZX_RUN_HEADERS := $(RUNNER_FIXED_HEADERS) $(wildcard $(RUNNER_GLOBS))
ZX_RUN_FLAGS := -DZIRAN_POSIX_RUNNER -Imodules/host

# The DOM host shares these display-independent parsers with the UI runner.
ZX_DOM_CSS := src/ui/css/stylesheet.c src/ui/css/computed.c src/ui/css/selectors.c src/ui/css/values.c src/ui/css/declarations.c src/ui/css/typography.c src/ui/css/shadows.c src/ui/css/media.c $(CSS_MOTION_SRCS) $(CSS_NUMERIC_SRCS)
CLI_RUNNER_INPUTS := modules/host/clib.c $(ZX_RUN_SRCS) $(RUNNER_FIXED_HEADERS) $(HTML_DOCUMENT_DEPS) $(ZX_HEADERS) $(ZX_POSIX_HOST) Makefile tools/compiler-cache.py $(TCC_INPUTS)
# Explicit native-loop mode reuses the optional guest compiler. Portable hosts
# do not build, link or load LLVM. llvm-config is needed only for this target.
LLVM_CONFIG ?= llvm-config-19
$(BUILD_DIR)/libzxguest.so: src/zx/guest_llvm.c src/zx/llvm_code.h
	@mkdir -p $(@D)
	@set -e; output=$$(mktemp "$(@D)/.libzxguest.XXXXXXXX"); \
	trap 'rm -f "$$output"' EXIT; \
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror -Isrc -I$$($(LLVM_CONFIG) --includedir) \
	  -DZIRAN_GUEST_LLVM -shared -fPIC -fvisibility=hidden src/zx/guest_llvm.c \
	  $$($(LLVM_CONFIG) --ldflags --libs core executionengine mcjit native irreader passes --system-libs) \
	  -Wl,--no-undefined -o "$$output"; mv -f "$$output" "$@"

# A program's first build or run makes these files, often from several builds at
# once, and make takes any file that exists for finished. Write to $(PARTIAL),
# which keeps the suffix compilers go by, and end the recipe with $(PUBLISH).
# One command compiles many sources: $(STEADY) runs it again when one changed meanwhile,
# and publishes. Builds of one file take turns there and share it while it is current.
PARTIAL = $(@D)/.$$$$-$(@F)
STEADY = sh tools/build-steady.sh --target "$@" "$(PARTIAL)" $^ --
PUBLISH = { test -s "$(PARTIAL)" || { echo "$@: the build wrote no data" >&2; exit 1; }; } && mv -f "$(PARTIAL)" "$@"

# Web features in JavaScript, which this Ziran compiles for the page engine.
WEB_LIBRARY := $(wildcard src/ui/html/library/*.js src/ui/html/library/*/*.js) modules/javascript/webidl.c
$(BUILD_DIR)/web-library.inc: $(WEB_LIBRARY) tools/web-library.py $(ZX_HEADERS) $(wildcard modules/javascript/*.[ch]) | $(BUILD_DIR)/ziran-compile
	@mkdir -p $(BUILD_DIR)
	python3 tools/web-library.py $(BUILD_DIR)/ziran-compile "$(PARTIAL)" $(WEB_LIBRARY) && $(PUBLISH)

# Linux WebTransport clients ship this HTTP/3 companion alongside zx-html.so.
# Keep the QUIC toolchain out of the core and ordinary HTML builds.
WEBTRANSPORT_DIR := src/ui/html/webtransport
$(BUILD_DIR)/libzx-webtransport.so: $(addprefix $(WEBTRANSPORT_DIR)/,bridge.go go.mod go.sum) Makefile
	@mkdir -p "$(@D)"
	@set -e; output="$(abspath $(BUILD_DIR))/.$$$$-libzx-webtransport.so"; \
	  trap 'rm -- "$$output" "$${output%.so}.h" 2>/dev/null || true' EXIT; \
	  go -C $(WEBTRANSPORT_DIR) build -mod=readonly -p 1 -buildmode=c-shared -o "$$output" .; \
	  mv -f "$$output" "$@"

$(BUILD_DIR)/zx-html.so: $(BUILD_DIR)/web-library.inc modules/ip/ip.h $(ZX_HTML_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS) $(HTML_DOCUMENT_HEADERS) $(HTML_DOCUMENT_DEPS) $(wildcard src/ui/html/dom*.h src/ui/css/*.h) $(ZX_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(STEADY) $(CC) -std=gnu11 -O2 -Wall -Wextra -Isrc -I$(BUILD_DIR) $(ZX_RUN_FLAGS) -pthread -fPIC -shared $(shell pkg-config --cflags libxml-2.0) \
	  -o "$(PARTIAL)" $(ZX_HTML_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS) $(shell pkg-config --libs libxml-2.0) -lm -pthread

# A checkout runner ships the DOM provider beside it. Isolated coverage
# runners build and stage their own explicit set of providers instead.
CLI_RUNNER_PROVIDERS ?= $(BUILD_DIR)/zx-html.so
$(BUILD_DIR)/ziran-run: $(CLI_RUNNER_INPUTS) $(wildcard $(RUNNER_GLOBS)) | $(CLI_RUNNER_PROVIDERS)
	@mkdir -p $(BUILD_DIR)
	@set -e; output=$$(mktemp "$(@D)/.ziran-run.XXXXXXXX"); \
	trap 'rm -f "$$output"' EXIT; \
	python3 tools/compiler-cache.py "$(BUILD_DIR)/parts/runner/$(@F)" "$$output" $(CC) \
	  -std=gnu11 -O2 -Wall -Wextra -Isrc $(ZX_RUN_FLAGS) -pthread $(shell pkg-config --cflags libxml-2.0) \
	  -DZX_DIRECT_CLIB -- modules/host/clib.c $(ZX_RUN_SRCS) $(ZX_POSIX_HOST) \
	  --link -Wl,--export-dynamic -s -lm -ldl -pthread; \
	chmod u+x "$$output"; mv -f "$$output" "$@"

# Loading unrelated GUI, provider and cross-compiler targets scans their
# module directories on every source launch. Keep all rules for default
# builds and any invocation requesting targets beyond the two CLI binaries.
CLI_BINARIES := $(BUILD_DIR)/ziran-compile $(BUILD_DIR)/ziran-run
ifneq ($(filter-out $(CLI_BINARIES),$(or $(MAKECMDGOALS),all)),)
ZX_UI_ADAPTER := src/zx/scene3d_values.c src/zx/ui/host.c src/zx/ui/properties.c src/zx/ui/tree.c src/zx/ui/input.c src/zx/ui/controls.c src/zx/ui/click.c src/zx/ui/text.c src/zx/ui/pointer.c src/zx/ui/view.c src/zx/ui/pan.c src/zx/ui/scroll_rules.c src/zx/ui/touch.c src/zx/ui/motion.c src/zx/ui/ahead.c src/zx/ui/timers.c

include src/ui/graphical.mk

# The Canvas and X11 hosts run the same VM, tree, layout and CSS sources.
ZX_VIEW_CORE := $(ZX_UI_ADAPTER) src/zx/ui/hover.c src/zx/frames.c src/zx/events.c src/zx/styles.c
ZX_VIEW_CORE += $(UI_GRAPHICAL_SRCS) src/accessibility.c
ZX_VIEW_CORE += $(ZX_DOM_CSS) src/platform/posix/zx_data.c $(ZX_POSIX_HOST)

.PHONY: android-runtime-sources
android-runtime-sources:
	@printf '%s\n' '$(ZX_CORE) $(ZX_JSON_HOST) src/zx/execute.c $(ZX_VIEW_CORE) $(if $(ANDROID_HTML),$(HTML_DOCUMENT_SRCS))'

ZX_UI_HOST := $(ZX_VIEW_CORE) src/platform/posix/data.c src/platform/x11/runner.c src/platform/x11/text.c src/platform/x11/text_field.c
ZX_UI_HOST += src/platform/x11/platform.c src/platform/x11/clipboard.c src/platform/x11/images.c src/platform/x11/access.c
ZX_UI_HOST += src/platform/x11/gpu.c src/platform/x11/gpu_view.c src/platform/x11/gpu_capture.c src/platform/x11/gpu_text.c modules/graphics/cairo_x11.c
ZX_UI_HOST += src/platform/gpu/scene.c src/platform/gpu/pictures.c src/platform/gpu/pace.c src/platform/gpu/renderer.c src/platform/gpu/three_snapshot.c src/runtime/threading.c
ZX_UI_HOST += modules/three/renderer.c modules/three/x11.c modules/three/surface.c
ZX_UI_HOST += modules/avif/decode.c modules/avif/x11.c
# The Windows runner's graphical host: the same UI sources a native app
# build selects (build.c's driver_ui_core_sources), swapping the POSIX
# host ops for the Windows ones and linking the Windows GUI provider.
WINDOWS_UI_HOST := $(filter-out src/platform/posix/host.c,$(ZX_VIEW_CORE))
WINDOWS_UI_HOST += src/platform/windows/window.c src/platform/windows/clipboard.c
WINDOWS_UI_HOST += src/platform/windows/gpu.c src/platform/windows/gpu_view.c
WINDOWS_UI_HOST += src/platform/windows/fonts.c src/platform/windows/gpu_text.c
WINDOWS_UI_HOST += src/platform/windows/gpu_capture.c src/platform/windows/images.c
WINDOWS_UI_HOST += src/platform/windows/runner.c
WINDOWS_UI_HOST += src/platform/gpu/scene.c src/platform/gpu/pace.c src/platform/gpu/renderer.c
WINDOWS_UI_HOST += src/platform/gpu/raster.c src/platform/windows/renderer_gpu.c
WINDOWS_UI_HOST += src/platform/gpu/three_snapshot.c src/runtime/threading.c
WINDOWS_UI_HEADERS := src/ui/graphical.mk src/zx/ui.h src/zx/ui/*.h src/ui/*.h src/ui/layout/*.h
WINDOWS_UI_HEADERS += src/ui/css/*.h src/ui/html/*.h src/accessibility.h
WINDOWS_UI_HEADERS += src/platform/windows/*.h src/platform/gpu/*.h

# Track headers alongside each graphical translation unit and in header-only
# dependencies. The layout check verifies this set against the compiler's -MM
# output without running a preprocessor during unrelated Make invocations.
VIEW_HEADER_DIRS := $(sort $(dir $(ZX_UI_HOST)) src/ src/platform/ modules/color/ modules/json/ modules/text/)
HDRS := $(wildcard $(addsuffix *.h,$(VIEW_HEADER_DIRS)))

ZX_VIEW_PACKAGES := freetype2 libxml-2.0 libpng libwebp libavif xft pangocairo xrender cairo-xlib gdk-pixbuf-2.0 egl glesv2 gtk+-3.0
ZX_VIEW_FLAGS = $(CPPFLAGS) $(shell pkg-config --cflags $(ZX_VIEW_PACKAGES)) -std=gnu11 -O2 -Wall -Wextra $(LDFLAGS) -DZIRAN_UI
ZX_VIEW_LIBS = -lm -ldl -lpthread $(LDLIBS) $(shell pkg-config --libs $(ZX_VIEW_PACKAGES))
ZX_VIEW_HEADERS := src/platform/x11/capybara.png src/ui/graphical.mk src/zx/ui.h $(ZX_HEADERS) Makefile $(HDRS)

ifneq ($(MASCOT_BYTES),)
ZX_VIEW_FLAGS += -DZIRAN_MASCOT_BYTES='"$(MASCOT_BYTES)"'
$(BUILD_DIR)/ziran-ui $(BUILD_DIR)/zx-view.so: | $(MASCOT_BYTES)
$(MASCOT_BYTES): src/platform/x11/capybara.png
	@mkdir -p $(@D)
	od -An -v -tu1 $< | sed 's/[0-9][0-9]*/&,/g' >"$(PARTIAL)" && $(PUBLISH)
endif

# A runner with windows. Both lists have the timers.
ZX_WINDOW_SRCS := $(filter-out src/zx/ui/timers.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST)
# The same for a test with a main function of its own.
ZX_WINDOW_TEST_SRCS := $(filter-out src/zx/main.c,$(ZX_WINDOW_SRCS))

$(BUILD_DIR)/ziran-ui: $(ZX_WINDOW_SRCS) $(ZX_RUN_HEADERS) $(ZX_VIEW_HEADERS) | $(BUILD_DIR)/zx-html.so
	@mkdir -p $(BUILD_DIR)
	$(STEADY) $(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -o "$(PARTIAL)" $(ZX_WINDOW_SRCS) $(ZX_VIEW_LIBS)

# Redistributable Linux hosts must never search the build user's home.
$(BUILD_DIR)/zx-view.so $(BUILD_DIR)/zx-data.so: private LDFLAGS := $(HOST_LDFLAGS)
$(BUILD_DIR)/zx-view.so: private LDLIBS := $(subst -lsqlite3,-l:libsqlite3.so.0,$(LDLIBS))
$(BUILD_DIR)/zx-view.so: src/zx/provider_abi.c $(ZX_VIEW_HEADERS) $(ZX_UI_HOST)
	@mkdir -p $(BUILD_DIR)
	$(STEADY) $(CC) $(ZX_VIEW_FLAGS) -fPIC -shared -o "$(PARTIAL)" src/zx/provider_abi.c $(filter-out $(ZX_POSIX_HOST),$(ZX_UI_HOST)) $(ZX_VIEW_LIBS)

$(BUILD_DIR)/zx-data.so: src/zx/provider_abi.c src/platform/posix/zx_data.c src/platform/posix/data.c src/data.h $(ZX_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(STEADY) $(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -fPIC -shared -o "$(PARTIAL)" $(filter %.c,$^) -l:libsqlite3.so.0 -lm

ZX_PACK_MODULES := modules/math modules/json modules/host modules/lua modules/time modules/process modules/tcpip modules/files modules/audio
ZX_PACK_INPUTS := $(wildcard src/compiler/frontends/lua/*.c src/compiler/frontends/lua/*.h src/compiler/frontends/lua/runtime-package.json) src/compiler/core/profile.c tools/runner/sources.py tools/runner/register.c $(foreach module,$(ZX_PACK_MODULES),$(wildcard $(module)/*.c $(module)/*.h $(module)/native.json)) src/compiler/core/arena.c src/compiler/core/strings.c src/compiler/core/source.h src/compiler/core/frontend.h src/compiler/codegen/emit.h src/compiler/codegen/zx01.c src/compiler/codegen/inline_number.h src/compiler/codegen/word_range.h $(ZX_HEADERS)

ZX_PACK_INPUTS += $(wildcard modules/tcpip/src/core/*.c modules/tcpip/src/core/ipv*/*.c modules/tcpip/arch/*.h modules/tcpip/lwip/*.h modules/tcpip/lwip/*/*.h modules/tcpip/netif/*.h)

ZX_SERVICE_NAMES := audio clipboard desktop namespace process scroll terminal theme tray
ZX_SERVICES := $(addprefix $(BUILD_DIR)/zx-,$(addsuffix .so,$(ZX_SERVICE_NAMES)))
$(BUILD_DIR)/zx-clipboard.so $(BUILD_DIR)/zx-desktop.so $(BUILD_DIR)/zx-terminal.so: modules/namespace/path-codec.h
$(BUILD_DIR)/zx-terminal.so: $(wildcard modules/terminal/vendor/libvterm/include/*.h)
# Audio streams read workspace files, also in a program without the files module.
FILES_HOST := $(addprefix modules/files/,workspace-native.c writer-native.c workspace.c writer.c)
$(BUILD_DIR)/zx-audio.so: private AUDIO_FLAGS := -Imodules/files $(FILES_HOST)
$(BUILD_DIR)/zx-audio.so: modules/files/reader-native.h modules/files/workspace.h $(FILES_HOST)
$(ZX_SERVICES) $(BUILD_DIR)/zx-http.so: $(BUILD_DIR)/zx-%.so: src/zx/provider_abi.c $(ZX_JSON_HOST) modules/%/service.json tools/runner/sources.py $(ZX_RUN_HEADERS) $(ZX_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	set -e; packages=$$(python3 tools/runner/sources.py --packages native modules/$*/service.json); \
	libraries=$$(test -z "$$packages" || pkg-config --cflags --libs $$packages); \
	$(STEADY) $(CC) -std=gnu11 -Os -s -fPIC -shared -Isrc -Imodules/host $(AUDIO_FLAGS) -o "$(PARTIAL)" src/zx/provider_abi.c $(ZX_JSON_HOST) $$(python3 tools/runner/sources.py native modules/$*/service.json) $$libraries -lm -ldl
$(foreach name,$(ZX_SERVICE_NAMES) http,$(eval $(BUILD_DIR)/zx-$(name).so: $(wildcard modules/$(name)/*.c modules/$(name)/*.h)))

$(BUILD_DIR)/zx-modules.so: src/zx/provider_abi.c $(ZX_PACK_INPUTS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(STEADY) $(CC) -std=gnu11 -Os -s -fPIC -shared -Isrc -Imodules/tcpip -o "$(PARTIAL)" src/zx/provider_abi.c tools/runner/register.c $$(python3 tools/runner/sources.py native $(addsuffix /native.json,$(ZX_PACK_MODULES))) -lm

# Windows binaries use the same frontend with native Windows host operations.
# This variable selects the build-machine cross compiler. Inside the resulting
# Windows tools, CC selects the Windows-native compiler (gcc.exe by default).
WINDOWS_CC := $(or $(ZIRAN_WINDOWS_CC),x86_64-w64-mingw32-gcc)
# The tools link winpthread by name: only MinGW compilers with POSIX threads add it
# themselves, and Ubuntu selects the one with Win32 threads. GCC on Windows replaces
# a long header path with the one its link leads to, so src/zx is named again.
WINDOWS_FLAGS := -std=gnu11 -O2 -Wall -Wextra -Isrc -iquote src/zx -static -DWIN32_LEAN_AND_MEAN -municode -Wl,--stack,8388608
COMPILER_WINDOWS_SRCS := $(filter-out $(HOST_POSIX),$(COMPILER_SRCS)) $(HOST_WINDOWS)
# The Wine test drives a real Windows-native GCC plus the Clang that compiles
# LLVM IR to COFF. tests/windows/toolchain.py fetches both, pinned by version
# and SHA-256, outside the checkout; see docs/windows.md.
WINDOWS_TOOLCHAIN ?= $(CACHE_HOME)/ziran/windows-toolchain
# Windows programs load ANGLE for windows, SQLite and curl. The compiler copies the
# DLLs from the build folder beside each program that needs them, and links with the
# headers and import libraries in build/windows. tools/windows/libraries.txt
# pins every file.
WINDOWS_DLLTOOL := $(or $(ZIRAN_WINDOWS_DLLTOOL),x86_64-w64-mingw32-dlltool)
WINDOWS_LIBRARIES := $(addprefix $(BUILD_DIR)/,av_libglesv2.dll sqlite3.dll libcurl-x64.dll windows/lib/libangle.a windows/lib/libangle_delay.a windows/lib/libsqlite3.a windows/lib/libcurl.a)
.PHONY: windows compiler-windows runner-windows windows-toolchain test-windows test-windows-pixels test-windows-text test-windows-gui test-windows-rows test-host test-android-presentation
windows: $(BUILD_DIR)/ziran-compile.exe $(BUILD_DIR)/ziran-run.exe $(BUILD_DIR)/ziran-runw.exe
compiler-windows: $(BUILD_DIR)/ziran-compile.exe $(WINDOWS_LIBRARIES)
windows-toolchain:
	python3 tests/windows/toolchain.py $(WINDOWS_TOOLCHAIN)
$(WINDOWS_LIBRARIES) &: tools/windows/libraries.sh tools/windows/libraries.txt tools/windows/angle.def
	sh tools/windows/libraries.sh "$(BUILD_DIR)" $(WINDOWS_DLLTOOL)
	@touch $(WINDOWS_LIBRARIES)
test-windows: windows windows-toolchain
	python3 tests/windows/run.py --cc $(WINDOWS_TOOLCHAIN)/w64devkit/bin/gcc.exe \
	  --clang $(WINDOWS_TOOLCHAIN)/llvm/bin/clang.exe --build-dir $(abspath $(BUILD_DIR))
# Bounded pixel comparison of the shared renderer's fixture scene: the
# Linux Mesa baseline under its own X server and Windows ANGLE under
# Wine on a private display (Wine-observed, never real-Windows pixels).
test-windows-pixels: windows-toolchain $(WINDOWS_LIBRARIES)
	python3 tests/windows/pixels.py --toolchain $(WINDOWS_TOOLCHAIN)
# Text edges against DirectWrite's own drawing, and windows at every display scale.
test-windows-text: $(WINDOWS_LIBRARIES)
	python3 tests/windows/text.py --cc $(WINDOWS_CC) --build-dir $(BUILD_DIR)
# Headless GUI checks for both flavors: the runner and a --target native exe
# each open a real window under Wine (Wine-observed) on a private display,
# driven through tests/windows/gui.c with message-posted input only.
test-windows-gui: windows windows-toolchain
	python3 tests/windows/gui.py --toolchain $(WINDOWS_TOOLCHAIN) --build-dir $(BUILD_DIR)
# A --target native exe whose scene doubles to 20,000 rows ends cleanly, and one
# of ten rows is charged for little of the scene's tables (charge only on Windows).
test-windows-rows: compiler-windows windows-toolchain
	python3 tests/windows/rows.py --toolchain $(WINDOWS_TOOLCHAIN) --build-dir $(BUILD_DIR)
# Android's GPU frame queue and window sizes, with EGL replaced by test functions.
test-android-presentation:
	python3 tests/android/presentation-queue.py
	python3 tests/android/presentation-size.py
test-host:
	python3 tests/windows/host.py

$(BUILD_DIR)/ziran-compile.exe: $(COMPILER_WINDOWS_SRCS) $(COMPILER_HEADERS) $(ZX_CORE) $(ZX_HEADERS) $(HOST_HEADERS) src/platform/windows/entry.h src/platform/windows/host.h src/platform/windows/providers.h Makefile
	@mkdir -p $(BUILD_DIR)
	$(WINDOWS_CC) $(WINDOWS_FLAGS) -DZIRAN_NATIVE -o $@ $(COMPILER_WINDOWS_SRCS) $(ZX_CORE) -lbcrypt -ladvapi32 -lwinpthread -lm

$(BUILD_DIR)/ziran-run.exe: $(ZX_PACK_INPUTS) $(ZX_LAUNCH) src/zx/runner.c src/zx/runner.h modules/host/c_service.c src/zx/launch.h $(ZX_HEADERS) $(HOST_COMMON) $(HOST_WINDOWS) $(HOST_HEADERS) $(WINDOWS_UI_HOST) src/platform/posix/data.c src/data.h $(WINDOWS_UI_HEADERS) src/platform/windows/entry.h src/platform/windows/providers.h src/zx/run_config.h $(WINDOWS_LIBRARIES) Makefile
	@mkdir -p $(BUILD_DIR)
	$(WINDOWS_CC) $(WINDOWS_FLAGS) -DZIRAN_UI -Imodules/host -Imodules/tcpip -I$(BUILD_DIR)/windows/include -L$(BUILD_DIR)/windows/lib -Wl,--export-all-symbols,--out-implib,$(BUILD_DIR)/libziran-run.a -o $@ $(ZX_LAUNCH) src/zx/runner.c modules/host/c_service.c $(HOST_COMMON) $(HOST_WINDOWS) $(WINDOWS_UI_HOST) src/platform/posix/data.c tools/runner/register.c $(filter-out $(ZX_JSON_HOST),$(shell python3 tools/runner/sources.py windows $(addsuffix /native.json,$(ZX_PACK_MODULES)))) -lbcrypt -ladvapi32 -langle -lshell32 -limm32 -lsqlite3 -ld2d1 -lwindowscodecs -lole32 -lgdi32 -lwinpthread -lm

# The same runner without a console, for opening .zx files from Explorer.
$(BUILD_DIR)/ziran-runw.exe: $(BUILD_DIR)/ziran-run.exe tools/windows/windowless.py
	python3 tools/windows/windowless.py $< $@

# Small, statically selected host for headless machines without a plugin loader.
# Linux x86-64 headless launches avoid loading shared libc and libm on each
# invocation. Keep PIE and leave the UI runner and portable archive unchanged.
ZX_CORE_LINK ?= $(if $(filter x86_64-linux-gnu,$(shell $(CC) -dumpmachine)),-static-pie)
# Only the interpreter is built for speed; everything else is built for size.
$(BUILD_DIR)/zx-core-execute.o: src/zx/execute.c $(ZX_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -O2 -Isrc -c $< -o $@

$(BUILD_DIR)/zx-core: src/platform/posix/image.h $(BUILD_DIR)/zx-core-execute.o $(ZX_LAUNCH) $(ZX_POSIX_HOST) src/zx/launch.h $(ZX_HEADERS) Makefile
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -Isrc $(HOST_LDFLAGS) $(ZX_CORE_LINK) -o $@ $(BUILD_DIR)/zx-core-execute.o $(filter-out src/zx/execute.c,$(ZX_LAUNCH)) $(ZX_POSIX_HOST) -lm

# A port supplies the context switches in zx/context.h and its own host.
# Keep the registry, OS mapping code, dynamic loader and UI out of the archive.
$(BUILD_DIR)/libzx.a: $(ZX_PORTABLE) src/zx/launch.h $(ZX_HEADERS) Makefile zx-runtime/portable.mk
	@mkdir -p $(BUILD_DIR)
	@set -e; dir=$$(mktemp -d "$(BUILD_DIR)/.libzx.XXXXXXXX"); \
	trap 'rm -rf "$$dir"' EXIT; \
	for src in $(ZX_PORTABLE); do \
	  $(CC) $(CFLAGS) -std=c11 -DZX_PORTABLE -Isrc -c "$$src" -o "$$dir/$${src##*/}.o"; \
	done; \
	$(AR) rcs "$$dir/libzx.a" "$$dir"/*.o; mv -f "$$dir/libzx.a" "$@"

.PHONY: runner-core runner-portable
runner-portable: $(BUILD_DIR)/libzx.a
runner-core: $(BUILD_DIR)/zx-core
-include zx-runner/hosts.mk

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

# The portable compiler needs only its own providers, even on a headless SDK.
.PHONY: compiler-host
compiler-host: ziran
	@set -e; mkdir -p "$(BUILD_DIR)/compilers"; \
	stage=$$(mktemp -d "$(BUILD_DIR)/compilers/.c99.XXXXXXXX"); \
	trap 'rm -rf "$$stage"' EXIT; \
	BUILD_DIR="$(BUILD_DIR)" python3 -B src/compiler/tools/bootstrap.py --languages c99 -o "$$stage/c99.zx"; \
	python3 tools/compiler-cache.py --prepare-compiler "$(BUILD_DIR)" "$$stage/c99.zx"; \
	for file in c99.zx c99.zx.code; do \
		[ ! -e "$$stage/$$file" ] || mv -f "$$stage/$$file" "$(BUILD_DIR)/compilers/$$file"; \
	done

# Prepare the standard native providers without starting a game or opening X11.
.PHONY: native-host
native-host: compiler-host
	@python3 tools/compiler-cache.py --prepare-native "$(BUILD_DIR)" tools/web/love.lua

# Build the reusable LÖVE browser host with the same provider selection as Play.
.PHONY: preview-host
preview-host: $(BUILD_DIR)/ziran-compile
	@ZIRAN_ROOT="$(CURDIR)" ZIRAN_WEB_PREVIEW=prepare $(BUILD_DIR)/ziran-compile \
	build tools/web/love.lua --target web -o "$(abspath $(BUILD_DIR))/preview/index" >/dev/null

# The launchers use this checkout's driver, including its compiler freshness check.
BINDIR ?= $(HOME)/.local/bin
.PHONY: install-cli
install-cli: compiler-host
	@set -e; launcher=$$(mktemp); trap 'rm -f "$$launcher"' EXIT; \
	printf '%s\n' '#!/bin/sh' 'exec "$(CURDIR)/ziran" "$$@"' > "$$launcher"; \
	install -Dm755 "$$launcher" "$(BINDIR)/ziran"; \
	if ! test -L "$(BINDIR)/zx"; then install -Dm755 "$$launcher" "$(BINDIR)/zx"; fi; \
	for command in zx2asm zx2exe zx2native zx2wasm zx2apk; do \
		printf '%s\n' '#!/bin/sh' 'exec "$(CURDIR)/'"$$command"'" "$$@"' > "$$launcher"; \
		install -Dm755 "$$launcher" "$(BINDIR)/$$command"; \
	done
endif

# Compile the shared graph reader only for clients of the JavaScript VM. Web
# builds use the finished copy in tools/web while its sources are unchanged.
EMCC ?= $(if $(shell command -v emcc),emcc,$(HOME)/emsdk/upstream/emscripten/emcc)
READER_FLAGS := tools/web/reader.flags
$(BUILD_DIR)/zx-reader.wasm: $(READER_FLAGS) $(filter %.c,$(file <$(READER_FLAGS))) $(ZX_HEADERS) Makefile
	@mkdir -p $(@D)
	EMCC_CORES=1 $(EMCC) @$(READER_FLAGS) -o "$(PARTIAL)" && $(PUBLISH)

# A one-shot desktop launcher for pre-ZX SDL installations only.
$(BUILD_DIR)/ziran-sdl-icon: tools/sdl-icon.c src/platform/x11/icon_pixels.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -Isrc $< -o $@ $(shell pkg-config --cflags --libs x11 gdk-3.0)
