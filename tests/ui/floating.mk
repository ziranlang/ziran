include Makefile
FLOATING_NATIVE ?= /tmp/ziran-floating-native
$(FLOATING_NATIVE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/floating_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
