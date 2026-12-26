# make -j1 -f tests/ui/access_actions.mk check-access-actions
include Makefile
CURL_FLAGS ?= $(shell pkg-config --cflags --libs libcurl)

.PHONY: check-access-actions
check-access-actions:
	@set -eu; \
	dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	ZIRAN_ROOT="$(CURDIR)" $(BUILD_DIR)/ziran-compile build tests/ui/access_actions.tsx -o "$$dir/actions.zx"; \
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -O0 -Wl,--export-dynamic -Isrc \
	  -o "$$dir/access-actions" $(ZX_WINDOW_TEST_SRCS) $(HTML_DOCUMENT_SRCS) \
	  tests/ui/access_actions.c modules/react/platform.c modules/react/pictures.c \
	  $(ZX_VIEW_LIBS) $(shell pkg-config --cflags --libs gtk+-3.0) $(CURL_FLAGS); \
	env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
	  HARMONY_DESKTOP_RECOVERY=0 xvfb-run -a "$$dir/access-actions" "$$dir/actions.zx" > "$$dir/actions.out"; \
	printf '%s\n' activate longpress increment decrement expand collapse pin share pin increment | diff -u - "$$dir/actions.out"
