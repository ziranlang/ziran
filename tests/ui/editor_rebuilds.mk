# Run with make -j1 -f tests/ui/editor_rebuilds.mk check-editor-rebuilds
include Makefile

.PHONY: check-editor-rebuilds
check-editor-rebuilds: $(BUILD_DIR)/ziran-compile
	@set -eu; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/editor_rebuilds.tsx -o "$(BUILD_DIR)/editor-rebuilds.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc \
	  -Wl,--wrap=platform_open,--wrap=platform_redraw,--wrap=platform_apply,--wrap=platform_close \
	  -o "$(BUILD_DIR)/editor-rebuilds" $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) \
	  tests/ui/editor_rebuilds.c $(ZX_VIEW_LIBS); \
	"$(BUILD_DIR)/editor-rebuilds" "$(BUILD_DIR)/editor-rebuilds.zx"
