include Makefile
LAYOUT_NATIVE ?= /tmp/ziran-layout-native
$(LAYOUT_NATIVE): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/layout_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
