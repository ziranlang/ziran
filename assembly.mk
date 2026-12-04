ASSEMBLY_C := $(BUILD_DIR)/compiler-assembly
ASSEMBLY_MACHINE_SOURCES := cmd/compiler/machine/vector_form.zi cmd/compiler/machine/vectorize.zi cmd/compiler/targets/x86_64/vector_x86.zi \
     cmd/compiler/machine/target.zi cmd/compiler/machine/machine_image.zi cmd/compiler/machine/image_build.zi cmd/compiler/machine/abi.zi cmd/compiler/machine/machine_ir.zi \
    cmd/compiler/machine/machine_verify.zi cmd/compiler/machine/machine_aggregate.zi cmd/compiler/machine/machine_fields.zi cmd/compiler/machine/machine_select.zi cmd/compiler/machine/machine_lower.zi \
    cmd/compiler/machine/machine_verify_allocated.zi cmd/compiler/machine/regalloc.zi cmd/compiler/machine/asm_template.zi cmd/compiler/targets/x86_64/x86_bytes.zi cmd/compiler/targets/x86_64/x86_inline.zi cmd/compiler/targets/x86_64/x86_64.zi cmd/compiler/targets/x86_64/x86_runtime.zi \
    cmd/compiler/targets/x86_64/x86_win64.zi cmd/compiler/targets/x86_64/x86_host.zi cmd/compiler/targets/x86_64/x86_image.zi \
    cmd/compiler/machine/encode.zi cmd/compiler/targets/aarch64/aarch64.zi cmd/compiler/targets/aarch64/aarch64_runtime.zi cmd/compiler/targets/aarch64/aarch64_elf.zi cmd/compiler/targets/armv7/armv7.zi cmd/compiler/targets/armv7/armv7_runtime.zi cmd/compiler/targets/armv7/armv7_elf.zi \
    cmd/compiler/targets/arm/arm_bytes.zi \
    cmd/compiler/objects/image_layout.zi cmd/compiler/objects/machine_elf.zi cmd/compiler/objects/machine_pe.zi cmd/compiler/machine/machine_pipeline.zi cmd/compiler/cache/native_cache.zi
ASSEMBLY_SOURCES := cmd/compiler/laws/proof_kernel.zi std/math.zi cmd/compiler/link/zx_bundle.zi cmd/compiler/ir/lowered_ir.zi cmd/compiler/ir/lowered_verify.zi cmd/compiler/ir/lowered_proven.zi cmd/compiler/ir/zir_lower.zi cmd/compiler/runtime/zx_run.zi cmd/compiler/runtime/exec_serial.zi cmd/compiler/runtime/exec_debug.zi cmd/compiler/runtime/exec_link.zi cmd/compiler/runtime/exec.zi cmd/compiler/opt/opt.zi cmd/compiler/opt/opt_ssa.zi cmd/compiler/opt/opt_rotate.zi cmd/compiler/opt/opt_loop.zi cmd/compiler/opt/opt_licm.zi cmd/compiler/opt/opt_induction.zi cmd/compiler/opt/opt_layout.zi cmd/compiler/opt/opt_inline.zi cmd/compiler/opt/opt_specialize.zi cmd/compiler/opt/opt_thread.zi cmd/compiler/opt/opt_accumulate.zi cmd/compiler/opt/opt_dom.zi cmd/compiler/learning/learning.zi cmd/compiler/learning/learning_policy.zi cmd/compiler/learning/learning_table.zi $(ASSEMBLY_MACHINE_SOURCES)
ASSEMBLY_SOURCES += std/finite.zi

ifneq ($(BOOTSTRAP),1)
ifeq ($(NATIVE_HOST_ENABLED),1)
# Only these objects read the generated assembly headers. A target-specific
# CFLAGS would also reach the prerequisites make builds for it, zi2c among
# them, where the set's own math.h and vec.h would shadow the real ones;
# `private` prevents that but needs GNU Make 3.82, and macOS ships 3.81.
$(foreach source,bootstrap/runtime/zir_host_native.c bootstrap/runtime/zir_host_native_armv7.c,\
    $(eval $(call obj,$(source))_CFLAGS += -I$(ASSEMBLY_C)))
$(call obj,bootstrap/runtime/zir_host_native.c bootstrap/runtime/zir_host_native_armv7.c): $(ASSEMBLY_C)/.generated
endif
endif

.PHONY: zx-tools
zx-tools: $(BIN_DIR)/zi2zx $(BIN_DIR)/zx2wasm $(BIN_DIR)/zx2native

check: zx-tools

# The generator runs whenever its sources or zi2c change, but only files
# whose text changed are replaced, and .generated moves only then: a zi2c
# relinked for a new checkout path (a prebuilt tree) recompiles nothing.
$(ASSEMBLY_C)/.ran: assembly.mk $(ASSEMBLY_SOURCES) $(GEN_ZI2C)
	rm -rf $(BUILD_DIR)/compiler-assembly.next
	env -u DISPLAY -u WAYLAND_DISPLAY $(GEN_ZI2C) --no-main $(ZIRAN_DEFINES) --root cmd/compiler/ir $(COMPILER_MODULE_PATHS) --module-path std -o $(BUILD_DIR)/compiler-assembly.next \
	    cmd/compiler/ir/lowered_verify.zi cmd/compiler/ir/zir_lower.zi cmd/compiler/runtime/exec_serial.zi cmd/compiler/runtime/exec_link.zi cmd/compiler/runtime/exec.zi cmd/compiler/opt/opt.zi \
	    cmd/compiler/machine/machine_pipeline.zi cmd/compiler/cache/native_cache.zi cmd/compiler/runtime/zx_run.zi
	@mkdir -p $(ASSEMBLY_C); changed=; \
	for f in $(BUILD_DIR)/compiler-assembly.next/*; do \
	    cmp -s "$$f" "$(ASSEMBLY_C)/$${f##*/}" || { cp "$$f" $(ASSEMBLY_C)/; changed=1; }; done; \
	for f in $(ASSEMBLY_C)/*; do \
	    [ -e "$(BUILD_DIR)/compiler-assembly.next/$${f##*/}" ] || { rm -f "$$f"; changed=1; }; done; \
	if [ -n "$$changed" ] || [ ! -e $(ASSEMBLY_C)/.generated ]; then touch $(ASSEMBLY_C)/.generated; fi
	rm -rf $(BUILD_DIR)/compiler-assembly.next
	touch $@

$(ASSEMBLY_C)/.generated: $(ASSEMBLY_C)/.ran
	@test -f $@ || touch $@

$(BUILD_DIR)/obj/assembly-core.o: assembly.mk $(ASSEMBLY_C)/.generated $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(BUILD_DIR)/obj/assembly
	@set -eu; objects=; for source in $(ASSEMBLY_C)/*.c; do \
	    object=$(BUILD_DIR)/obj/assembly/$$(basename "$$source" .c).o; \
	    $(CC) $(CFLAGS) $(FRAMEFLAGS) -I$(ASSEMBLY_C) -c -o "$$object" "$$source"; \
	    objects="$$objects $$object"; \
	done; $(CC) $(RELOCATABLE_FLAGS) -r -nostdlib -o $@ $$objects

# The embedding library already carries the source compiler and the verified-ZX
# engine, including its own zx_bundle symbols. Keep the native machine
# pipeline in a separate relocatable object so linking libziran cannot pull in a
# second copy of those public symbols from assembly-core.o.
ASSEMBLY_NATIVE_MODULES := vector_form vectorize vector_x86 opt_ssa \
     abi machine_image image_build \
    machine_ir machine_verify \
    machine_aggregate machine_fields machine_select machine_lower machine_verify_allocated regalloc \
    target learning learning_policy asm_template x86_bytes x86_inline x86_64 x86_runtime encode aarch64 aarch64_runtime aarch64_elf armv7 armv7_runtime armv7_elf \
    x86_win64 x86_host x86_image \
    x86_archive \
    arm_bytes \
    image_layout machine_elf machine_pe \
    machine_pipeline \
    native_cache

$(BUILD_DIR)/obj/native-core.o: assembly.mk $(ASSEMBLY_C)/.generated $(ENGINE_NAMES) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(BUILD_DIR)/obj/native-assembly
	@set -eu; objects=; for module in $(ASSEMBLY_NATIVE_MODULES); do \
	    source=$(ASSEMBLY_C)/$$module.c; \
	    object=$(BUILD_DIR)/obj/native-assembly/$$module.o; \
	    test -f "$$source"; \
	    $(CC) $(CFLAGS) $(FRAMEFLAGS) -fvisibility=hidden -I$(ASSEMBLY_C) \
	        -include $(ENGINE_NAMES) -c -o "$$object" "$$source"; \
	    objects="$$objects $$object"; \
	done; $(CC) $(RELOCATABLE_FLAGS) -r -nostdlib -o $@ $$objects

ZI2TS_C := $(BUILD_DIR)/zi2ts-c
ZI2TS_SOURCES := cmd/zi2ts.zi cmd/compiler/ts/ts_backend.zi cmd/compiler/ts/ts_runtime.zi cmd/compiler/ir/lir_regions.zi \
    cmd/compiler/ts/ts_source.zi cmd/compiler/ts/ts_null.zi cmd/compiler/ts/ts_generic.zi cmd/compiler/check/check_generic.zi std/path.zi
$(ZI2TS_C)/.generated: $(ZI2TS_SOURCES) cmd/compiler/tools/cli.zi $(ASSEMBLY_C)/.generated $(BIN_DIR)/zi2c
	$(BIN_DIR)/zi2c --entry zi2ts:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZI2TS_C) cmd/zi2ts.zi
	touch $@
$(ZI2TS_C)/%.c: $(ZI2TS_C)/.generated
	@test -f $@

$(BIN_DIR)/zi2ts: $(addprefix $(ZI2TS_C)/,zi2ts.c ts_backend.c lir_regions.c ts_source.c ts_null.c ts_generic.c path.c) \
    $(BUILD_DIR)/obj/assembly-core.o $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZI2TS_C) -I$(ASSEMBLY_C) -o "$$linked_bin" $^ $(RUNTIME_LIBS))

# zx2native's driver is Ziran (cmd/zx2native.zi); the generated copy uses the
# assembly set's own headers and links its unprefixed entry points.
ZX2NATIVE_C := $(BUILD_DIR)/zx2native-c
$(ZX2NATIVE_C)/.generated: cmd/zx2native.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi \
    $(BUILD_DIR)/compiler-assembly/.generated $(BIN_DIR)/zi2c
	$(BIN_DIR)/zi2c --entry zx2native:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZX2NATIVE_C) cmd/zx2native.zi
	touch $@
$(ZX2NATIVE_C)/%.c: $(ZX2NATIVE_C)/.generated
	@test -f $@

$(BIN_DIR)/zx2native: $(ZX2NATIVE_C)/zx2native.c \
    $(BUILD_DIR)/obj/assembly-core.o $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZX2NATIVE_C) -I$(BUILD_DIR)/compiler-assembly -o "$$linked_bin" \
	    $(ZX2NATIVE_C)/zx2native.c $(BUILD_DIR)/obj/assembly-core.o $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))
