CC ?= cc
CPPFLAGS ?= -Isrc
CFLAGS ?= -std=gnu11 -Os -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS ?= -s -Wl,--gc-sections -Wl,--as-needed
LDLIBS ?= -lX11 -lXft -lfontconfig -lsqlite3
CPPFLAGS += $(shell pkg-config --cflags xft 2>/dev/null)
SQLITE_HOME ?= $(HOME)/.local/sqlite3
comma := ,
CPPFLAGS += $(if $(wildcard $(SQLITE_HOME)/include/sqlite3.h),-I$(SQLITE_HOME)/include)
LDFLAGS += $(if $(wildcard $(SQLITE_HOME)/lib/libsqlite3.so),-L$(SQLITE_HOME)/lib -Wl$(comma)-rpath$(comma)$(SQLITE_HOME)/lib)

BIN ?= build/app-x11
SRCS := src/main.c src/bundle.c src/bundle_read.c src/layout.c src/accessibility.c src/vm.c src/module.c src/instance.c src/platform/x11/platform.c src/platform/posix/data.c
HDRS := src/app.h src/platform.h src/bundle.h src/bundle_internal.h src/bundle_format.h src/bundle_bytes.h src/elements.h src/accessibility.h

PACK := build/pack
PACK_SRCS := tools/pack/pack.c tools/pack/css.c tools/pack/dump.c
BUNDLE := build/counter.zx

WEB := build/zi2web
WEB_SRCS := tools/zi2web/main.c src/bundle_read.c src/vm.c src/module.c src/instance.c

APK := build/zi2apk
DEB := build/zi2deb
PKG_COMMON := tools/pkg.c src/bundle_read.c src/module.c

ZI := build/zi

BENCH := build/zi-bench
BENCH_SRCS := bench/zi_bench.c src/bundle.c src/bundle_read.c src/layout.c src/vm.c src/module.c
BENCH_SRCS += src/accessibility.c

all: $(BIN) $(PACK)

$(BIN): $(SRCS) $(HDRS) Makefile
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS) $(LDLIBS)

$(PACK): $(PACK_SRCS) src/elements.h src/bundle_format.h tools/pack/dump.h tools/pack/css.h
	@mkdir -p build
	$(CC) -Isrc -std=gnu11 -O2 -Wall -Wextra -o $@ $(PACK_SRCS)

build/zi2web_runtime.h: tools/zi2web/runtime.js
	@mkdir -p build
	xxd -i -n zi2web_runtime $< > $@

$(WEB): $(WEB_SRCS) $(HDRS) build/zi2web_runtime.h
	$(CC) $(CPPFLAGS) -Ibuild $(CFLAGS) $(LDFLAGS) -o $@ $(WEB_SRCS)

zi2web: $(WEB)

$(APK): tools/zi2apk.c $(PKG_COMMON) tools/pkg.h $(HDRS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tools/zi2apk.c $(PKG_COMMON)

$(DEB): tools/zi2deb.c $(PKG_COMMON) tools/pkg.h $(HDRS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tools/zi2deb.c $(PKG_COMMON)

pkg: $(APK) $(DEB)

$(ZI): tools/zi.c tools/pkg.c tools/pkg.h $(PKG_COMMON) $(HDRS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tools/zi.c $(PKG_COMMON)

zi: $(ZI)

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

.PHONY: all android android-install android-run bench clean bundle dump pack zi2web pkg zi
