# Use the production runner's VM and loader in-process, without its main loop.
include Makefile
LUAJIT_CFLAGS ?= $(shell pkg-config --cflags luajit)
ifeq ($(strip $(LUAJIT_CFLAGS)),)
$(error Shovey comparison needs LuaJIT development headers: install libluajit-5.1-dev or set LUAJIT_CFLAGS)
endif

.PHONY: shovey-bridge
shovey-bridge:
	python3 tools/compiler-cache.py "$(PROJECT_CACHE)/shovey-bridge" "$(BRIDGE)" $(CC) \
	  -std=gnu11 -O2 -Wall -Wextra -Isrc $(ZX_RUN_FLAGS) -fPIC -shared \
	  $(shell pkg-config --cflags libxml-2.0) $(LUAJIT_CFLAGS) \
	  -- tests/benchmarks/applications/shovey/bridge.c $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) \
	  src/ui/html/css_host.c $(ZX_DOM_CSS) $(ZX_POSIX_HOST) \
	  --link $(shell pkg-config --libs libxml-2.0) -lm -ldl
