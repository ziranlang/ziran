# Share the SDK's actual interpreter sources and the module's provider manifest.
include Makefile

.PHONY: cui-driver
cui-driver:
	python3 tools/compiler-cache.py "$(BUILD_DIR)/parts/cui-benchmark/driver" "$(OUTPUT)" \
	  $(CC) -std=gnu11 -O2 -Isrc -Imodules/cui -pthread -- \
	  tests/benchmarks/cui/driver.c src/zx/launch.c src/zx/execute.c $(ZX_CORE) $(ZX_JSON_HOST) \
	  $$(python3 tools/runner/sources.py native modules/cui/native.json) --link -lm
