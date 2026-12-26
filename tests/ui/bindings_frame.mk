include Makefile
BINDINGS_FRAME_NATIVE ?= /tmp/ziran-bindings-frame-native
$(BINDINGS_FRAME_NATIVE): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/bindings_frame.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=css_compute,--wrap=css_state_affects_descendants,--wrap=css_direction_auto,--wrap=ui_scroll_sync,--wrap=select_prepare,--wrap=zx_encode_utf8 -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
