# Run with make -j1 -f tests/ui/text_selection.mk check-text-selection
include Makefile

.PHONY: check-text-selection
check-text-selection: $(BUILD_DIR)/ziran-compile
	@set -eu; directory=$$(mktemp -d); trap 'rm -rf "$$directory"' EXIT; \
	for test in editor-wrap space-wrap; do \
	  $(CC) -std=c99 -Isrc tests/ui/$$test.c src/ui/text_layout.c -o "$$directory/$$test"; \
	  "$$directory/$$test"; \
	done; \
	$(BUILD_DIR)/ziran-compile build tests/ui/text_selection.tsx -o "$$directory/editor.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc \
	  -Wl,--wrap=platform_open,--wrap=platform_redraw,--wrap=platform_apply,--wrap=platform_close \
	  -o "$$directory/editor" $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) \
	  tests/ui/text_selection.c $(ZX_VIEW_LIBS); \
	"$$directory/editor" "$$directory/editor.zx"
