include Makefile

PINCH_NATIVE ?= /tmp/ziran-pinch-native

$(PINCH_NATIVE): $(ZX_WINDOW_TEST_SRCS) tests/ui/pinch_native.c src/ui/pinch.h src/zx/ui/internal.h
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
