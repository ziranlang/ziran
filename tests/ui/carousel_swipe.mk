include Makefile

CAROUSEL_SWIPE_NATIVE ?= /tmp/ziran-carousel-swipe-native

$(CAROUSEL_SWIPE_NATIVE): $(ZX_WINDOW_TEST_SRCS) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/carousel_swipe.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Wl,--export-dynamic -Wl,--wrap=css_compute -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
