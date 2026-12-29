# Run with make -j1 -f tests/ui/text_selection.mk check-text-selection
include Makefile

.PHONY: check-text-selection
check-text-selection: $(BUILD_DIR)/ziran-compile
	@set -eu; \
	for test in editor-wrap space-wrap line-breaks word-units bidi-carets; do \
	  tests/standalone-cc -std=c99 -Isrc tests/ui/$$test.c src/ui/text_layout.c src/ui/bidi.c src/ui/text_input.c -o "$(BUILD_DIR)/$$test"; \
	  "$(BUILD_DIR)/$$test"; \
	done; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/text_selection.tsx -o "$(BUILD_DIR)/text-selection.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc \
	  -Wl,--wrap=platform_open,--wrap=platform_redraw,--wrap=platform_apply,--wrap=platform_close \
	  -o "$(BUILD_DIR)/text-selection" $(ZX_WINDOW_TEST_SRCS) \
	  tests/ui/text_selection.c $(ZX_VIEW_LIBS); \
	"$(BUILD_DIR)/text-selection" "$(BUILD_DIR)/text-selection.zx"
