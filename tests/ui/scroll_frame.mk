include Makefile

SCROLL_NATIVE ?= /tmp/ziran-scroll-frame-native

$(SCROLL_NATIVE): $(ZX_WINDOW_TEST_SRCS) tests/ui/scroll_frame_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
