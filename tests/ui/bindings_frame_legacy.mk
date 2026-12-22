include Makefile
BINDINGS_FRAME_LEGACY ?= /tmp/ziran-bindings-frame-legacy
$(BINDINGS_FRAME_LEGACY): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/bindings_frame_legacy.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
