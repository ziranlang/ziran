include Makefile
FRAME_REFRESH_NATIVE ?= build/frame-refresh-native
$(FRAME_REFRESH_NATIVE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/frame_refresh.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=platform_apply,--wrap=platform_redraw -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
