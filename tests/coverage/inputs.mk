# Query the same sources as the SDK targets without generating any objects.
# WEB_LIBRARY lists the inputs to web-library.inc, produced during the build.
.PHONY: coverage-runner-inputs coverage-python-inputs
coverage-runner-inputs:
	@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) -pthread $(shell pkg-config --cflags libxml-2.0) \
	  -MM -MT runner -DZX_DIRECT_CLIB modules/host/clib.c $(ZX_RUN_SRCS) $(ZX_POSIX_HOST)
	@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) -pthread -fPIC -shared \
	  $(shell pkg-config --cflags libxml-2.0) -MM -MG -MT html $(ZX_HTML_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS)
	@$(CC) $(COMPILER_FLAGS) -MM -MT native $(ZX_CORE) $(ZX_JSON_HOST) \
	  src/zx/execute.c src/zx/compiled.c src/zx/compiled_main.c $(ZX_POSIX_HOST)
	@set -e; sources=$$(python3 tools/runner/sources.py native $(addsuffix /native.json,$(ZX_PACK_MODULES))); \
	  $(CC) -std=gnu11 -Os -fPIC -shared -Isrc -Imodules/tcpip -MM -MT modules \
	  src/zx/provider_abi.c tools/runner/register.c $$sources
	@echo metadata: $(WEB_LIBRARY) $(addsuffix /native.json,$(ZX_PACK_MODULES)) src/compiler/frontends/lua/runtime-package.json

coverage-python-inputs: coverage-runner-inputs
	@$(CC) $(COMPILER_FLAGS) -Imodules/host -MM -MT python tests/coverage/python/providers.c \
	  modules/host/clib.c modules/process/command-host.c modules/time/clock-host.c modules/host/services.c
	@set -e; for service in process http; do \
	  manifest=modules/$$service/service.json; \
	  sources=$$(python3 tools/runner/sources.py native $$manifest); \
	  packages=$$(python3 tools/runner/sources.py --packages native $$manifest); \
	  flags=$$(test -z "$$packages" || pkg-config --cflags $$packages); \
	  $(CC) -std=gnu11 -Os -fPIC -shared -Isrc -Imodules/host -MM -MT $$service \
	    src/zx/provider_abi.c $(ZX_JSON_HOST) $$sources $$flags; \
	done
