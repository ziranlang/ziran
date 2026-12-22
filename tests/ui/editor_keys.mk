# Run with make -j1 -f tests/ui/editor_keys.mk check-editor-keys
include Makefile

.PHONY: check-editor-keys
check-editor-keys: $(BUILD_DIR)/ziran-compile
	@set -eu; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/editor_keys.tsx -o "$(BUILD_DIR)/editor-keys.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc \
	  -Wl,--wrap=platform_open,--wrap=platform_redraw,--wrap=platform_apply,--wrap=platform_close \
	  -o "$(BUILD_DIR)/editor-keys" $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) \
	  tests/ui/editor_keys.c $(ZX_VIEW_LIBS); \
	"$(BUILD_DIR)/editor-keys" "$(BUILD_DIR)/editor-keys.zx"
