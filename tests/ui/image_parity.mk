include Makefile
IMAGE_PARITY_NATIVE := build/ui-image-parity
IMAGE_PARITY_CUI_SOURCES := $(shell python3 tools/runner/sources.py native modules/cui/native.json)
$(IMAGE_PARITY_NATIVE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/image_parity.c $(IMAGE_PARITY_CUI_SOURCES)
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) -Imodules/cui -Wl,--export-dynamic -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
