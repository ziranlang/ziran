include Makefile

ROUND_FILL_NATIVE ?= /tmp/ziran-round-fill-native

$(ROUND_FILL_NATIVE): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/round_fill_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=zx_executor_create -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
