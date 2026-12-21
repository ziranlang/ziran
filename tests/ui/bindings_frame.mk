include Makefile
BINDINGS_FRAME_NATIVE ?= /tmp/ziran-bindings-frame-native
$(BINDINGS_FRAME_NATIVE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/bindings_frame.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=css_compute -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
