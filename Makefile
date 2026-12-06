CC ?= cc
CPPFLAGS ?= -Isrc
CFLAGS ?= -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS ?= -s -Wl,--gc-sections -Wl,--as-needed
LDLIBS ?= -lX11

BIN := build/app-x11
SRCS := src/main.c src/bundle.c src/layout.c src/vm.c src/platform/x11.c
HDRS := src/app.h src/platform.h src/bundle.h src/bundle_internal.h src/bundle_format.h src/elements.h

PACK := build/pack
PACK_SRCS := tools/pack/pack.c tools/pack/css.c tools/pack/dump.c
BUNDLE := build/counter.tao

BENCH := build/tao-bench
BENCH_SRCS := bench/tao_bench.c src/bundle.c src/layout.c src/vm.c

all: $(BIN) $(PACK)

$(BIN): $(SRCS) $(HDRS) Makefile
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LDLIBS)

$(PACK): $(PACK_SRCS) src/elements.h src/bundle_format.h tools/pack/dump.h tools/pack/css.h
	@mkdir -p build
	$(CC) -Isrc -std=gnu11 -O2 -Wall -Wextra -o $@ $(PACK_SRCS)

$(BENCH): $(BENCH_SRCS) $(HDRS) Makefile
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(BENCH_SRCS)

bench: $(BENCH) $(BUNDLE)
	@./bench/run.sh

android:
	@./android/build.sh

android-install:
	@./android/build.sh install

android-run:
	@./android/build.sh run

pack: $(PACK)

bundle: $(BUNDLE)

$(BUNDLE): $(PACK) examples/counter.tsx
	$(PACK) examples/counter.tsx -o $@

dump: $(BUNDLE)
	$(PACK) --dump $(BUNDLE)

clean:
	rm -rf build

.PHONY: all android android-install android-run bench clean bundle dump pack
