# Use the production runner's VM and loader in-process, without its main loop.
include Makefile
LUAJIT_CFLAGS ?= $(shell pkg-config --cflags luajit)
ifeq ($(strip $(LUAJIT_CFLAGS)),)
$(error Shovey comparison needs LuaJIT development headers: install libluajit-5.1-dev or set LUAJIT_CFLAGS)
endif

# The bridge mirrors the graphical runner's composition: the runner's VM and
# loader plus the full UI host, whose view adapter carries the same CSS
# property interface css_host.c serves for the console runner.
.PHONY: shovey-bridge
shovey-bridge:
	python3 tools/compiler-cache.py "$(BUILD_DIR)/parts/shovey-bridge/bridge" "$(BRIDGE)" $(CC) \
	  $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -fPIC -shared -Isrc $(LUAJIT_CFLAGS) \
	  -- tests/benchmarks/applications/shovey/bridge.c $(ZX_WINDOW_TEST_SRCS) \
	  --link $(ZX_VIEW_LIBS)
