include Makefile

.PHONY: check-native-views
check-native-views:
	@set -eu; \
	dir=$$(mktemp -d); trap 'rm "$$dir/view.zx"* "$$dir/views"; rmdir "$$dir"' EXIT; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/native_views.tsx -o "$$dir/view.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -O0 -Wl,--export-dynamic -Isrc \
	  -o "$$dir/views" $(ZX_WINDOW_TEST_SRCS) $(HTML_DOCUMENT_SRCS) \
	  tests/ui/native_views.c $(ZX_VIEW_LIBS); \
	env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
	  HARMONY_DESKTOP_RECOVERY=0 tools/private-display "$$dir/views" "$$dir/view.zx"
