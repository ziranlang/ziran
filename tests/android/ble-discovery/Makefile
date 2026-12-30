include zx-runtime/portable.mk

.PHONY: probe
probe:
	$(CC) -std=gnu11 -DZX_PORTABLE -include src/compiler/frontends/kotlin/tests/sdk/kotlin_android_context/android/clock.h \
		-Isrc -I. -fPIC -shared -Wl,--no-undefined $(ZX_PORTABLE) src/zx/context.c \
		modules/host/services.c modules/host/android.c modules/json/host.c \
		modules/private-storage/posix.c modules/host/gatt/native.c $(DISCOVERY) \
		modules/host/location-settings/native.c \
		tests/android/ble-discovery/probe.c -landroid -llog -lm -ldl -o $(OUT)
