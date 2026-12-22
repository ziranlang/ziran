include Makefile

THREE_FRAME_NATIVE ?= /tmp/ziran-three-frame-native

$(THREE_FRAME_NATIVE): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/three_frame_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=zx_executor_create -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
