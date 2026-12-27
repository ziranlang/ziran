# make -j1 -f tests/ui/dialog_surfaces.mk check-dialog-surfaces
include Makefile

.PHONY: check-dialog-surfaces
check-dialog-surfaces: $(BUILD_DIR)/ziran-compile
	@set -eu; \
	dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/dialog_surfaces.tsx -o "$$dir/view.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -O0 -Wl,--export-dynamic -Isrc \
	  -o "$$dir/dialogs" $(ZX_WINDOW_TEST_SRCS) $(HTML_DOCUMENT_SRCS) \
	  tests/ui/dialog_surfaces.c $(ZX_VIEW_LIBS); \
	env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
	  HARMONY_DESKTOP_RECOVERY=0 tools/private-display "$$dir/dialogs" "$$dir/view.zx" > "$$dir/events"; \
	for width in narrow wide; do \
	  for id in raw composed; do \
	    for action in dismiss outside button; do \
	      printf 'show %s\ncancel %s\n' "$$id" "$$id"; \
	    done; \
	    echo "show $$id"; \
	  done; \
	done | diff -u - "$$dir/events"; \
	echo 'PASS native dialog surfaces'
