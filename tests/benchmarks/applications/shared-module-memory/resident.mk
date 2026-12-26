DIR := tests/benchmarks/applications/shared-module-memory
RT := zx-runtime
build/memory-resident: $(DIR)/resident.c $(RT)/src/zx/context.c $(RT)/build/libzx.a
	cc -O2 -DZX_PORTABLE -I$(RT)/src -I$(RT)/.deps/spec/src $^ -lm -o $@
