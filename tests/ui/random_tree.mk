include Makefile
RANDOM_TREE ?= /tmp/ziran-random-tree
RANDOM_TREE_FLAGS ?=
$(RANDOM_TREE): $(filter-out src/zx/main.c,$(ZX_RUN_SRCS)) $(ZX_UI_HOST) $(HDRS) $(ZX_HEADERS) $(ZX_RUN_HEADERS) tests/ui/random_tree_native.c
	$(CC) $(ZX_VIEW_FLAGS) $(ZX_RUN_FLAGS) $(RANDOM_TREE_FLAGS) -Wl,--export-dynamic -Wl,--wrap=css_compute -Isrc -o $@ $(filter %.c,$^) $(ZX_VIEW_LIBS)
