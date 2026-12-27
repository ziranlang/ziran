# Run from the repository root so portable.mk resolves its source paths.
here := $(dir $(lastword $(MAKEFILE_LIST)))
include zx-runtime/portable.mk

.PHONY: native
native:
	$(CC) -std=gnu11 -DZX_PORTABLE -include $(here)clock.h -Isrc -I. -fPIC -shared -Wl,--no-undefined \
		$(ZX_PORTABLE) src/zx/context.c modules/host/services.c modules/host/android.c \
		modules/json/host.c modules/private-storage/posix.c modules/host/broadcasts/native.c \
		modules/host/activity-results/native.c modules/host/gatt/native.c modules/host/pcm/native.c $(here)probe.c \
		-landroid -llog -lm -ldl -o $(OUT)/libprobe.so
