include zx-runtime/portable.mk

.PHONY: probe
probe:
	$(CC) -std=gnu11 -DZX_PORTABLE -include tests/compiler/kotlin_android_context/android/clock.h \
		-Isrc -I. -fPIC -shared -Wl,--no-undefined $(ZX_PORTABLE) src/zx/context.c \
		modules/host/services.c modules/host/android.c modules/json/host.c \
		$(BARCODE) $(strip $(CRYPTO)) tests/android/zxing/probe.c -landroid -llog -lm -ldl -o $(OUT)
