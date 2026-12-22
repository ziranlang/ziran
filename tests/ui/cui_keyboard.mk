include Makefile

CUI_KEYBOARD_NATIVE ?= $(BUILD_DIR)/cui-keyboard-native
CUI_KEYBOARD_SOURCES := $(shell python3 tools/runner/sources.py native modules/cui/native.json)

$(CUI_KEYBOARD_NATIVE): $(ZX_WINDOW_TEST_SRCS) tests/ui/cui_keyboard_native.c $(CUI_KEYBOARD_SOURCES)
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Imodules/cui -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
