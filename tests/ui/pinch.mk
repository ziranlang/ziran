include Makefile

PINCH_NATIVE ?= /tmp/ziran-pinch-native

$(PINCH_NATIVE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) tests/ui/pinch_native.c src/ui/pinch.h src/zx/ui/internal.h
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
