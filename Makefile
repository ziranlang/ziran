# Compiler modules have globally unique basenames and explicit file imports.
# Keep source discovery in one place; bootstrap root IDs remain stable.
COMPILER_SOURCES := $(shell find cmd/compiler -type f -name '*.zi')
COMPILER_MODULE_PATHS := $(foreach directory,$(sort $(dir $(COMPILER_SOURCES))),--module-path $(directory))
compiler-module = $(patsubst zir_serial,ir_serial,$(patsubst parse,syntax_parser,$(patsubst link,program_link,$(patsubst bundle,zx_bundle,$(patsubst context,compilation_context,$(patsubst edit,semantic_edit,$(patsubst text,source_text,$(1))))))))
compiler-source = $(filter %/$(call compiler-module,$(1)).zi,$(COMPILER_SOURCES))

CC ?= cc
AR ?= ar
GO ?= go
# Plain `make` builds the toolchain. Rules for single objects come earlier
# in this file than `all`, so the goal is named rather than left to order.
.DEFAULT_GOAL := all
TARGET_MACHINE := $(shell $(CC) -dumpmachine 2>/dev/null)
DARWIN_TARGET := $(findstring darwin,$(TARGET_MACHINE))
# Native ZX imports may name SDK symbols in the executing tool itself.
ifeq ($(DARWIN_TARGET),)
NATIVE_EXPORT_FLAGS := -Wl,--export-dynamic
else
NATIVE_EXPORT_FLAGS := -Wl,-export_dynamic
endif
# Merged groups localize their shared helpers. Apple's ld -r already turns
# hidden symbols into local ones; other object formats need objcopy.
OBJCOPY ?= $(if $(DARWIN_TARGET),true,objcopy)
# The shell's lookup skips a directory named cmake on PATH, as in the Emscripten
# tree; make's own lookup may try to run that directory.
CMAKE ?= $(or $(shell command -v cmake),cmake)
# Ziran platform conditions are fixed when its sources compile, so the
# tools written in Ziran name the Darwin host explicitly.
ZIRAN_DEFINES ?= $(if $(DARWIN_TARGET),--define __APPLE__ --define $(if $(findstring x86_64,$(TARGET_MACHINE)),__x86_64__,__aarch64__))
# macOS supplies SHA-256 and random bytes in libSystem.
PACKAGE_LIBS ?= $(if $(DARWIN_TARGET),,-lcrypto) -lm
# Linux before glibc 2.34 keeps POSIX threads and the dynamic loader in
# separate libraries. The portable runtime uses both.
# Android keeps __android_log_print, which diagnostics use, in liblog, and
# its NDK links no GNU build ID unless asked; the native code cache keys by it.
# (A variable, because the comma in -Wl, would end the $(if).)
ANDROID_LINK_FLAGS := -llog -Wl,--build-id=sha1
RUNTIME_LIBS ?= -lm $(if $(findstring linux,$(TARGET_MACHINE)),-pthread -ldl) $(if $(findstring android,$(TARGET_MACHINE)),$(ANDROID_LINK_FLAGS))
CFLAGS ?= -O2
override CFLAGS += -D_GNU_SOURCE -std=c11 -Iinclude -Ibootstrap/runtime
# Kept names and texts (KeepName, KeepText) are shared and immutable, so
# writing through one, as copy_text(e->argument_name, ...) would, must not
# compile. GCC and Clang name the check differently.
QUALIFIER_CHECK := $(shell for f in -Werror=discarded-qualifiers \
    -Werror=incompatible-pointer-types-discards-qualifiers; do \
    echo 'int x;' | $(CC) -Werror $$f -x c -c -o /dev/null - 2>/dev/null && \
    { echo $$f; break; }; done)
override CFLAGS += $(QUALIFIER_CHECK)
# `make sanitize` sets this; it reaches every compile and link.
SANITIZE_FLAGS ?=
override CFLAGS += $(SANITIZE_FLAGS)
DEPFLAGS = -MMD -MP
# Compiler code keeps large buffers on the heap so the deepest nesting the
# language allows fits the default stack; a bigger frame is a build error.
FRAMEFLAGS = -Werror=frame-larger-than=16384
# aarch64 gcc spills the same generated compiler code into larger frames.
ifneq ($(findstring aarch64,$(shell uname -m)),)
FRAMEFLAGS = -Werror=frame-larger-than=65536
endif

# Build in parallel on half the cores, between 2 and 16 jobs, at low
# priority so the desktop and other work keep the CPU when they need it.
# `make -jN` and `NICE=` override.
JOBS ?= $(shell n=$$(nproc 2>/dev/null || echo 2); n=$$((n / 2)); \
    [ $$n -lt 2 ] && n=2; [ $$n -gt 16 ] && n=16; echo $$n)
NICE ?= nice -n 10
ifeq ($(filter -j%,$(MAKEFLAGS)),)
MAKEFLAGS += -j$(JOBS)
endif

BUILD_DIR ?= build
BIN_DIR := $(BUILD_DIR)/bin

# Publish executable files only after the linker or compiler has completed.
# Existing readers keep the previous inode until a complete replacement is ready.
define atomic-executable
set -e; \
linked_bin=$$(mktemp "$(dir $(1)).$(notdir $(1)).XXXXXX"); \
trap 'rm -f "$$linked_bin"' EXIT; \
trap 'exit 1' HUP INT TERM; \
$(2); \
chmod 755 "$$linked_bin"; \
mv -f "$$linked_bin" "$(1)"
endef
# Generated seeds break the cycle between the compiler and its Ziran
# modules. Normal tools always link freshly compiled .zi implementations.
HOST_CC ?= cc
# The zi2c that generates C for the package and assembly modules. A cross
# build (CC for another target) points it at a host build's zi2c.
GEN_ZI2C ?= $(BIN_DIR)/zi2c
HOST_OBJCOPY ?= $(if $(findstring darwin,$(shell $(HOST_CC) -dumpmachine 2>/dev/null)),true,objcopy)
# The seed only emits the compiler modules' C once. Optimize the final tools
# with CFLAGS; spending optimizer time on this short-lived seed delays them.
BOOTSTRAP_CFLAGS ?= -O0
BOOTSTRAP ?= 0
# The checked-in generated module root; the fixed-point proof points a stage
# build at its own generated directory.
BOOTSTRAP_ROOT ?= bootstrap
LTO ?= $(if $(filter 0,$(BOOTSTRAP)),$(if $(filter $(TARGET_MACHINE),$(shell $(HOST_CC) -dumpmachine 2>/dev/null)),$(if $(findstring linux-gnu,$(TARGET_MACHINE)),$(if $(shell $(CC) -v 2>&1 | grep '^gcc version'),-flto=auto -ffat-lto-objects))))
TEST_LINK_FLAGS := $(if $(LTO),-fno-lto)
ifneq ($(LTO),)
override CFLAGS += $(LTO)
AR := gcc-ar
RELOCATABLE_FLAGS = $(CFLAGS) -flinker-output=nolto-rel -flto-partition=one
endif
SCANNER_OBJECT := $(BUILD_DIR)/obj/compiler-scan.o
TEXT_OBJECT := $(BUILD_DIR)/obj/compiler-text.o
SOURCE_OBJECT := $(BUILD_DIR)/obj/compiler-source.o
DECLARATION_OBJECT := $(BUILD_DIR)/obj/compiler-declaration.o
ENUM_OBJECT := $(BUILD_DIR)/obj/compiler-enum.o
TYPE_OBJECT := $(BUILD_DIR)/obj/compiler-type.o
EXPRESSION_OBJECT := $(BUILD_DIR)/obj/compiler-expression.o
PARSE_OBJECT := $(BUILD_DIR)/obj/compiler-parse.o
STATEMENT_OBJECT := $(BUILD_DIR)/obj/compiler-statement.o
PROOF_KERNEL_OBJECT := $(BUILD_DIR)/obj/compiler-proof-kernel.o
PROOF_KERNEL_NAMES := $(BUILD_DIR)/proof-kernel-names.h
PROOF_OBJECT := $(BUILD_DIR)/obj/compiler-proof.o
IR_OBJECT := $(BUILD_DIR)/obj/compiler-ir.o
LAW_OBJECT := $(BUILD_DIR)/obj/compiler-law.o
SERVICES_OBJECT := $(BUILD_DIR)/obj/compiler-services.o
LINK_OBJECT := $(BUILD_DIR)/obj/compiler-link.o
BUNDLE_MODULE_OBJECT := $(BUILD_DIR)/obj/compiler-bundle.o
ifeq ($(BOOTSTRAP),1)
SCANNER_C := $(BOOTSTRAP_ROOT)/compiler_scan
SCANNER_READY := $(SCANNER_C)/scan.c $(SCANNER_C)/scan.h
TEXT_C := $(BOOTSTRAP_ROOT)/compiler_text
TEXT_READY := $(TEXT_C)/source_text.c $(TEXT_C)/source_text.h
SOURCE_C := $(BOOTSTRAP_ROOT)/compiler_source
SOURCE_READY := $(SOURCE_C)/source.c $(SOURCE_C)/source.h
DECLARATION_C := $(BOOTSTRAP_ROOT)/compiler_declaration
DECLARATION_READY := $(DECLARATION_C)/declaration.c $(DECLARATION_C)/declaration.h
ENUM_C := $(BOOTSTRAP_ROOT)/compiler_enum
ENUM_READY := $(ENUM_C)/enum.c $(ENUM_C)/enum.h
TYPE_C := $(BOOTSTRAP_ROOT)/compiler_type
TYPE_READY := $(TYPE_C)/type.c $(TYPE_C)/type.h
EXPRESSION_C := $(BOOTSTRAP_ROOT)/compiler_expression
EXPRESSION_READY := $(EXPRESSION_C)/expression.c $(EXPRESSION_C)/expression.h
PARSE_C := $(BOOTSTRAP_ROOT)/compiler_parse
PARSE_READY := $(PARSE_C)/syntax_parser.c $(PARSE_C)/syntax_parser.h
STATEMENT_C := $(BOOTSTRAP_ROOT)/compiler_statement
STATEMENT_READY := $(STATEMENT_C)/statement.c $(STATEMENT_C)/statement.h
PROOF_KERNEL_C := $(BOOTSTRAP_ROOT)/compiler_proof_kernel
PROOF_KERNEL_READY := $(PROOF_KERNEL_C)/proof_kernel.c $(PROOF_KERNEL_C)/proof_kernel.h $(PROOF_KERNEL_C)/vec.h
PROOF_C := $(BOOTSTRAP_ROOT)/compiler_proof
PROOF_READY := $(PROOF_C)/proof.c $(PROOF_C)/proof.h $(PROOF_C)/vec.h
BUNDLE_C := $(BOOTSTRAP_ROOT)/compiler_bundle
BUNDLE_READY := $(BUNDLE_C)/zx_bundle.c $(BUNDLE_C)/zx_bundle.h
IR_C := $(BOOTSTRAP_ROOT)/compiler_ir
IR_READY := $(IR_C)/ir.c $(IR_C)/ir.h
LAW_C := $(BOOTSTRAP_ROOT)/compiler_law
LAW_READY := $(LAW_C)/law.c $(LAW_C)/law.h
SERVICES_C := $(BOOTSTRAP_ROOT)/compiler_services
SERVICES_READY := $(SERVICES_C)/services.c $(SERVICES_C)/services.h
LINK_C := $(BOOTSTRAP_ROOT)/compiler_link
LINK_READY := $(LINK_C)/program_link.c $(LINK_C)/program_link.h $(LINK_C)/vec.h
FOREIGN_C := $(BOOTSTRAP_ROOT)/compiler_foreign
FOREIGN_IR_C := $(BOOTSTRAP_ROOT)/compiler_foreign_ir
FIXED_ARRAY_C := $(BOOTSTRAP_ROOT)/compiler_fixed_array
TYPESCRIPT_REQUEST_C := $(BOOTSTRAP_ROOT)/compiler_typescript_request
else
SCANNER_C := $(BUILD_DIR)/compiler-scan
SCANNER_READY := $(SCANNER_C)/.generated
TEXT_C := $(BUILD_DIR)/compiler-text
TEXT_READY := $(TEXT_C)/.generated
SOURCE_C := $(BUILD_DIR)/compiler-source
SOURCE_READY := $(SOURCE_C)/.generated
DECLARATION_C := $(BUILD_DIR)/compiler-declaration
DECLARATION_READY := $(DECLARATION_C)/.generated
ENUM_C := $(BUILD_DIR)/compiler-enum
ENUM_READY := $(ENUM_C)/.generated
TYPE_C := $(BUILD_DIR)/compiler-type
TYPE_READY := $(TYPE_C)/.generated
EXPRESSION_C := $(BUILD_DIR)/compiler-expression
EXPRESSION_READY := $(EXPRESSION_C)/.generated
PARSE_C := $(BUILD_DIR)/compiler-parse
PARSE_READY := $(PARSE_C)/.generated
STATEMENT_C := $(BUILD_DIR)/compiler-statement
STATEMENT_READY := $(STATEMENT_C)/.generated
PROOF_KERNEL_C := $(BUILD_DIR)/compiler-proof-kernel
PROOF_KERNEL_READY := $(PROOF_KERNEL_C)/.generated
PROOF_C := $(BUILD_DIR)/compiler-proof
PROOF_READY := $(PROOF_C)/.generated
BUNDLE_C := $(BUILD_DIR)/compiler-bundle
BUNDLE_READY := $(BUNDLE_C)/.generated
IR_C := $(BUILD_DIR)/compiler-ir
IR_READY := $(IR_C)/.generated
LAW_C := $(BUILD_DIR)/compiler-law
LAW_READY := $(LAW_C)/.generated
SERVICES_C := $(BUILD_DIR)/compiler-services
SERVICES_READY := $(SERVICES_C)/.generated
LINK_C := $(BUILD_DIR)/compiler-link
LINK_READY := $(LINK_C)/.generated
endif
# The seed's file, process and timer modules are generated per platform:
# Darwin's copies come from the same sources with the Darwin defines.
BOOTSTRAP_PLATFORM := $(if $(DARWIN_TARGET),$(BOOTSTRAP_ROOT)/darwin,$(BOOTSTRAP_ROOT))
ifeq ($(BOOTSTRAP),1)
RUNTIME_EMIT_C := $(BOOTSTRAP_PLATFORM)/compiler_runtime_emit
RUNTIME_EMIT_READY := $(RUNTIME_EMIT_C)/runtime_emit.c $(RUNTIME_EMIT_C)/runtime_emit.h \
    $(RUNTIME_EMIT_C)/file.c $(RUNTIME_EMIT_C)/file.h $(RUNTIME_EMIT_C)/file_linux.c $(RUNTIME_EMIT_C)/file_linux.h \
    $(RUNTIME_EMIT_C)/c_string.c $(RUNTIME_EMIT_C)/c_string.h $(RUNTIME_EMIT_C)/result.h \
    $(RUNTIME_EMIT_C)/vec.c $(RUNTIME_EMIT_C)/vec.h \
    $(RUNTIME_EMIT_C)/utf8.c $(RUNTIME_EMIT_C)/utf8.h
else
RUNTIME_EMIT_C := $(BUILD_DIR)/runtime-emit
RUNTIME_EMIT_READY := $(RUNTIME_EMIT_C)/.generated
endif
ifneq ($(BOOTSTRAP),1)
$(RUNTIME_EMIT_C)/%.c: $(RUNTIME_EMIT_C)/.generated
	@test -f $@
endif
# A generated module directory keeps copies of the headers it imports, so
# each module's own directory comes before every directory that imports it:
# a stale copy of ir.h in compiler-proof must never shadow IR_C.
override CFLAGS += -I$(IR_C) -I$(SCANNER_C) -I$(TEXT_C) -I$(SOURCE_C) -I$(DECLARATION_C) -I$(ENUM_C) -I$(TYPE_C) -I$(EXPRESSION_C) -I$(STATEMENT_C) -I$(PROOF_KERNEL_C) -I$(PROOF_C) -I$(BUNDLE_C) -I$(LAW_C) -I$(SERVICES_C) -I$(LINK_C)
ifeq ($(BOOTSTRAP),1)
override CFLAGS += -I$(FOREIGN_C) -I$(FOREIGN_IR_C) -I$(FIXED_ARRAY_C) -I$(TYPESCRIPT_REQUEST_C)
endif
override CFLAGS += -I$(RUNTIME_EMIT_C)
ifeq ($(BOOTSTRAP),1)
BACKEND_CACHE_C := $(BOOTSTRAP_PLATFORM)/compiler_backend_cache
BACKEND_PROCESS_C := $(BOOTSTRAP_PLATFORM)/compiler_backend_process
BACKEND_CACHE_READY := $(filter %.c %.h,$(wildcard $(BACKEND_CACHE_C)/*))
BACKEND_PROCESS_READY := $(filter %.c %.h,$(wildcard $(BACKEND_PROCESS_C)/*))
else
BACKEND_CACHE_C := $(BUILD_DIR)/backend-cache
BACKEND_PROCESS_C := $(BUILD_DIR)/backend-process
BACKEND_CACHE_READY := $(BACKEND_CACHE_C)/.generated
BACKEND_PROCESS_READY := $(BACKEND_PROCESS_C)/.generated
$(BACKEND_CACHE_C)/%.c $(BACKEND_CACHE_C)/%.h: $(BACKEND_CACHE_C)/.generated
	@test -f $@
$(BACKEND_PROCESS_C)/%.c $(BACKEND_PROCESS_C)/%.h: $(BACKEND_PROCESS_C)/.generated
	@test -f $@
endif
BACKEND_PROCESS_FILES := $(filter %.c %.h,$(wildcard $(BACKEND_PROCESS_C)/*))
BACKEND_BOOTSTRAP_FILES := $(filter %.c %.h,$(wildcard $(BOOTSTRAP_PLATFORM)/compiler_backend_cache/*)) \
    $(filter %.c %.h,$(wildcard $(BOOTSTRAP_PLATFORM)/compiler_backend_process/*)) \
    $(filter %.c %.h,$(wildcard $(BOOTSTRAP_PLATFORM)/compiler_runtime_emit/*))
ifeq ($(BOOTSTRAP),1)
NATIVE_NAMES_C := $(BOOTSTRAP_ROOT)/compiler_native_names
NATIVE_NAMES_READY := $(NATIVE_NAMES_C)/native_names.c $(NATIVE_NAMES_C)/native_names.h
else
NATIVE_NAMES_C := $(BUILD_DIR)/native-names
NATIVE_NAMES_READY := $(NATIVE_NAMES_C)/.generated
endif
NATIVE_NAMES_OBJECT := $(BUILD_DIR)/obj/native-names/native_names.o
ifneq ($(BOOTSTRAP),1)
$(NATIVE_NAMES_C)/%.c: $(NATIVE_NAMES_C)/.generated
	@test -f $@
endif
override CFLAGS += -I$(BACKEND_CACHE_C) -I$(BACKEND_PROCESS_C)
override CFLAGS += -I$(NATIVE_NAMES_C)
# Eligibility rules shared by the C and Go typed-body emitters.
ifeq ($(BOOTSTRAP),1)
BODY_C := $(BOOTSTRAP_ROOT)/compiler_portable_body
BODY_READY := $(BODY_C)/portable_body.c $(BODY_C)/portable_body.h
else
BODY_C := $(BUILD_DIR)/compiler-portable-body
BODY_READY := $(BODY_C)/.generated
endif
BODY_OBJECT := $(BUILD_DIR)/obj/compiler-portable-body.o
override CFLAGS += -I$(BODY_C)
ifeq ($(BOOTSTRAP),1)
SCALAR_C := $(BOOTSTRAP_ROOT)/compiler_scalar
SCALAR_READY := $(SCALAR_C)/scalar.c $(SCALAR_C)/scalar.h
C_EMIT_C := $(BOOTSTRAP_ROOT)/compiler_c_emit
C_EMIT_READY := $(C_EMIT_C)/c_emit.c $(C_EMIT_C)/c_emit.h
C_EMIT_VALUE_C := $(BOOTSTRAP_ROOT)/compiler_c_emit_value
C_EMIT_VALUE_READY := $(C_EMIT_VALUE_C)/c_emit_value.c $(C_EMIT_VALUE_C)/c_emit_value.h
C_EMIT_STATEMENT_C := $(BOOTSTRAP_ROOT)/compiler_c_emit_statement
C_EMIT_STATEMENT_READY := $(C_EMIT_STATEMENT_C)/c_emit_statement.c $(C_EMIT_STATEMENT_C)/c_emit_statement.h
C_EMIT_CALL_C := $(BOOTSTRAP_ROOT)/compiler_c_emit_call
C_EMIT_CALL_READY := $(C_EMIT_CALL_C)/c_emit_call.c $(C_EMIT_CALL_C)/c_emit_call.h
C_EMIT_EXPR_C := $(BOOTSTRAP_ROOT)/compiler_c_emit_expr
C_EMIT_EXPR_READY := $(C_EMIT_EXPR_C)/c_emit_expr.c $(C_EMIT_EXPR_C)/c_emit_expr.h
SIMD_METADATA_C := $(BOOTSTRAP_ROOT)/compiler_simd_metadata
SIMD_METADATA_READY := $(SIMD_METADATA_C)/simd_metadata.c $(SIMD_METADATA_C)/simd_metadata.h
C_EMIT_SIMD_C := $(BOOTSTRAP_ROOT)/compiler_c_emit_simd
C_EMIT_SIMD_READY := $(C_EMIT_SIMD_C)/c_emit_simd.c $(C_EMIT_SIMD_C)/c_emit_simd.h
GO_SIMD_C := $(BOOTSTRAP_ROOT)/compiler_go_simd
GO_SIMD_READY := $(GO_SIMD_C)/go_simd.c $(GO_SIMD_C)/go_simd.h
C_BACKEND_C := $(BOOTSTRAP_ROOT)/compiler_c_backend
C_BACKEND_READY := $(C_BACKEND_C)/c_backend.c $(C_BACKEND_C)/c_backend.h
else
SCALAR_C := $(BUILD_DIR)/compiler-scalar
SCALAR_READY := $(SCALAR_C)/.generated
C_EMIT_C := $(BUILD_DIR)/compiler-c-emit
C_EMIT_READY := $(C_EMIT_C)/.generated
C_EMIT_VALUE_C := $(BUILD_DIR)/compiler-c-emit-value
C_EMIT_VALUE_READY := $(C_EMIT_VALUE_C)/.generated
C_EMIT_STATEMENT_C := $(BUILD_DIR)/compiler-c-emit-statement
C_EMIT_STATEMENT_READY := $(C_EMIT_STATEMENT_C)/.generated
C_EMIT_CALL_C := $(BUILD_DIR)/compiler-c-emit-call
C_EMIT_CALL_READY := $(C_EMIT_CALL_C)/.generated
C_EMIT_EXPR_C := $(BUILD_DIR)/compiler-c-emit-expr
C_EMIT_EXPR_READY := $(C_EMIT_EXPR_C)/.generated
SIMD_METADATA_C := $(BUILD_DIR)/compiler-simd-metadata
SIMD_METADATA_READY := $(SIMD_METADATA_C)/.generated
C_EMIT_SIMD_C := $(BUILD_DIR)/compiler-c-emit-simd
C_EMIT_SIMD_READY := $(C_EMIT_SIMD_C)/.generated
GO_SIMD_C := $(BUILD_DIR)/compiler-go-simd
GO_SIMD_READY := $(GO_SIMD_C)/.generated
C_BACKEND_C := $(BUILD_DIR)/compiler-c-backend
C_BACKEND_READY := $(C_BACKEND_C)/.generated
endif
SCALAR_OBJECT := $(BUILD_DIR)/obj/compiler-scalar.o
C_EMIT_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit.o
C_EMIT_VALUE_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit-value.o
C_EMIT_STATEMENT_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit-statement.o
C_EMIT_CALL_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit-call.o
C_EMIT_EXPR_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit-expr.o
SIMD_METADATA_OBJECT := $(BUILD_DIR)/obj/compiler-simd-metadata.o
C_EMIT_SIMD_OBJECT := $(BUILD_DIR)/obj/compiler-c-emit-simd.o
GO_SIMD_OBJECT := $(BUILD_DIR)/obj/compiler-go-simd.o
C_BACKEND_OBJECT := $(BUILD_DIR)/obj/compiler-c-backend.o
override CFLAGS += -I$(SCALAR_C) -I$(C_EMIT_C) -I$(C_EMIT_VALUE_C) -I$(C_EMIT_STATEMENT_C) -I$(C_EMIT_CALL_C) -I$(C_EMIT_EXPR_C) -I$(SIMD_METADATA_C) -I$(C_EMIT_SIMD_C) -I$(GO_SIMD_C) -I$(C_BACKEND_C)

GO_PORT_MODULES := go_backend go_asm go_asm_x64
CHECK_CORE_MODULES := check check_value check_statement check_expr check_text
CHECK_PROGRAM_MODULES := check_function check_program check_link check_simd borrow
CHECK_PORT_MODULES := check_types $(CHECK_CORE_MODULES) check_s12_types check_generic $(CHECK_PROGRAM_MODULES)
S14_PARSE_MODULES := parse_declaration parse_eval parse_typed ir_cleanup
PARSE_PORT_MODULES := modify parse_types parse_condition parse_discover parse_source \
    frontend_parse parse_s14_types $(S14_PARSE_MODULES)
SUPPORT_PORT_MODULES := context document diagnostic files source_store overlay semantic sha256 profile
PERSISTENCE_PORT_MODULES := zir_serial converted_sources load package_resolve zx_assets
FRONTEND_PORT_MODULES := cli edit context_types $(SUPPORT_PORT_MODULES) frontend_ir law_runtime target_bridge $(PERSISTENCE_PORT_MODULES) zx_link inline_asm
compiler-port-dir = $(if $(filter 1,$(BOOTSTRAP)),$(BOOTSTRAP_ROOT)/compiler_$(1),$(BUILD_DIR)/compiler-$(subst _,-,$(1)))
compiler-port-seed = $(addprefix $(BOOTSTRAP_ROOT)/compiler_$(1)/$(call compiler-module,$(1)).,c h)
compiler-port-ready = $(if $(filter 1,$(BOOTSTRAP)),$(call compiler-port-seed,$(1)),$(call compiler-port-dir,$(1))/.generated)
compiler-port-object = $(BUILD_DIR)/obj/compiler-$(subst _,-,$(1)).o
GO_PORT_OBJECTS := $(foreach module,$(GO_PORT_MODULES),$(call compiler-port-object,$(module)))
CHECK_PORT_OBJECTS := $(foreach module,$(CHECK_PORT_MODULES),$(call compiler-port-object,$(module)))
PARSE_PORT_OBJECTS := $(foreach module,$(PARSE_PORT_MODULES),$(call compiler-port-object,$(module)))
FRONTEND_PORT_OBJECTS := $(foreach module,$(FRONTEND_PORT_MODULES),$(call compiler-port-object,$(module)))
override CFLAGS += $(foreach module,$(GO_PORT_MODULES) $(CHECK_PORT_MODULES) $(PARSE_PORT_MODULES) $(FRONTEND_PORT_MODULES),-I$(call compiler-port-dir,$(module)))
# zi2c's pruning of a closed program's C (cmd/compiler/c/c_prune.zi). Its std
# text_tools and vec code is already linked through the backend modules.
ifeq ($(BOOTSTRAP),1)
C_PRUNE_C := $(BOOTSTRAP_ROOT)/compiler_c_prune
C_PRUNE_READY := $(filter %.c %.h,$(wildcard $(C_PRUNE_C)/*))
else
C_PRUNE_C := $(BUILD_DIR)/c-prune
C_PRUNE_READY := $(C_PRUNE_C)/.generated
$(C_PRUNE_C)/%.c $(C_PRUNE_C)/%.h: $(C_PRUNE_C)/.generated
	@test -f $@
endif
C_PRUNE_OBJECTS := $(addprefix $(BUILD_DIR)/obj/c-prune/,c_prune.o hash_map.o)
# The C emitter's index range proofs (cmd/compiler_c_range*.zi).
ifeq ($(BOOTSTRAP),1)
RANGE_C := $(BOOTSTRAP_ROOT)/compiler_c_range
RANGE_READY := $(filter %.c %.h,$(wildcard $(RANGE_C)/*))
else
RANGE_C := $(BUILD_DIR)/c-range
RANGE_READY := $(RANGE_C)/.generated
$(RANGE_C)/%.c $(RANGE_C)/%.h: $(RANGE_C)/.generated
	@test -f $@
endif
RANGE_MODULES := c_range c_range_facts c_range_values c_range_poly \
    c_range_callers c_range_fill
RANGE_OBJECTS := $(patsubst %,$(BUILD_DIR)/obj/c-range/%.o,$(RANGE_MODULES))
override CFLAGS += -I$(RANGE_C)
FRONTEND := bootstrap/runtime/zir_memory.c bootstrap/runtime/zir_profile_host.c bootstrap/runtime/zir_services.c \
    bootstrap/runtime/zir_atomics.c bootstrap/runtime/zir_diagnostic_host.c bootstrap/runtime/zir_command_host.c \
    bootstrap/runtime/zir_edit_host.c bootstrap/runtime/zir_files_host.c bootstrap/runtime/zir_sha256_host.c
PERSISTENCE_HOST := bootstrap/runtime/zir_persistence_host.c
HEADERS := $(wildcard bootstrap/runtime/*.h) $(wildcard include/*.h)
# std/simd's C helpers, vector types and typed Go helpers are generated at
# build time by scripts/simd/header.zi, compiled from its seed in
# $(BOOTSTRAP_ROOT)/simd; update-bootstrap refreshes the seed, check-bootstrap checks it.
SIMD_DIR ?= $(BUILD_DIR)/simd
SIMD_HEADERS := $(SIMD_DIR)/ziran_simd_ops.h $(SIMD_DIR)/ziran_simd_types.h $(SIMD_DIR)/zir_simd_go_bodies.h
HEADERS += $(SIMD_HEADERS)
override CFLAGS += -I$(SIMD_DIR)
LIB_SOURCES := $(FRONTEND) bootstrap/runtime/zir_native_memory.c

# Every C file compiles once to $(BUILD_DIR)/obj/<path>.o; binaries link objects.
obj = $(patsubst %.c,$(BUILD_DIR)/obj/%.o,$(1))
# The portable instruction engine (cmd/compiler/runtime/runtime.zi), behind the
# embedding API facade (cmd/compiler_zx_exec*.zi). Every name the engine's modules
# define gets the ziran_engine_ prefix (ENGINE_NAMES, force-included in them
# and in the API), so a program with its own copies of the same standard
# modules (math, vec, ...) links beside it on ELF, COFF and wasm alike. Its
# headers are found with -iquote only: the set has its own math.h. The
# bootstrap compiler opens no bundle and has none.
ENGINE_C := $(BUILD_DIR)/compiler-runtime
ENGINE_MODULES := binary math utf8 vec proof_kernel lowered_ir lowered_verify \
    lowered_proven exec_serial exec_debug exec_link exec opt opt_ssa opt_rotate opt_loop opt_licm opt_induction opt_layout opt_inline opt_specialize opt_thread opt_accumulate opt_dom learning learning_policy \
    text_buffer number_text lir_regions zx_wasm_types zx_wasm_fn zx_wasm_plan zx_wasm_code \
    zx_wasm_body zx_wasm_helpers zx_wasm
# The Wasm lowering of revision-30 ZX (cmd/compiler/wasm/zx_wasm*.zi) is part of
# the engine; zx_exec_wasm.zi and zx2wasm call it under the engine's names.
# The native loader's per-architecture veneers are zir_host_native_<arch>.c.
HOST_EXEC_SOURCES := bootstrap/runtime/zir_exec_i386.c bootstrap/runtime/zir_host_native.c bootstrap/runtime/zir_host_native_x86_64.c \
    bootstrap/runtime/zir_host_native_aarch64.c bootstrap/runtime/zir_host_native_armv7.c bootstrap/runtime/zir_zx_wasm_install.c
ENGINE_NAMES := $(ENGINE_C)/engine_names.h
ifeq ($(BOOTSTRAP),1)
ENGINE_OBJECTS :=
ENGINE_FACADE_OBJECT :=
$(call obj,$(HOST_EXEC_SOURCES)): CFLAGS += -DZIRAN_NO_ENGINE
else
ENGINE_OBJECTS := $(patsubst %,$(BUILD_DIR)/obj/engine/%.o,$(ENGINE_MODULES))
# The facade over the engine (cmd/compiler/runtime/zx_exec*.zi), generated with it.
ENGINE_FACADE_OBJECT := $(BUILD_DIR)/obj/compiler-zx-exec.o
# Per-object flags, not a target-specific CFLAGS: that would also reach the
# prerequisites make builds for these objects (zi2c, through zir_host_native's
# generated assembly headers), and engine_names.h does not exist yet there.
$(foreach object,$(call obj,$(HOST_EXEC_SOURCES)),$(eval $(object)_CFLAGS += -iquote $(ENGINE_C) -include $(ENGINE_NAMES)))
$(call obj,$(HOST_EXEC_SOURCES)): $(ENGINE_NAMES)
endif
LIB_OBJECTS := $(call obj,$(LIB_SOURCES) $(HOST_EXEC_SOURCES)) $(ENGINE_OBJECTS) $(ENGINE_FACADE_OBJECT) $(call compiler-port-object,host_api) $(BUNDLE_MODULE_OBJECT) $(SCANNER_OBJECT) $(TEXT_OBJECT) $(SOURCE_OBJECT) $(DECLARATION_OBJECT) $(ENUM_OBJECT) $(TYPE_OBJECT) $(EXPRESSION_OBJECT) $(STATEMENT_OBJECT) $(PROOF_KERNEL_OBJECT) $(PROOF_OBJECT) $(IR_OBJECT) $(LAW_OBJECT) $(SERVICES_OBJECT) $(LINK_OBJECT) $(CHECK_PORT_OBJECTS) \
    $(BUILD_DIR)/obj/parse.o $(RANGE_OBJECTS) $(NATIVE_NAMES_OBJECT) \
    $(call obj,bootstrap/runtime/zir_zx_wasm_web.c)
NATIVE_HOST_ENABLED := 1
ifneq ($(findstring emcc,$(notdir $(firstword $(CC)))),)
NATIVE_HOST_ENABLED := 0
endif
ifneq ($(BOOTSTRAP),1)
ifeq ($(NATIVE_HOST_ENABLED),1)
LIB_OBJECTS += $(BUILD_DIR)/obj/native-core.o
endif
endif
FRONTEND_OBJECTS := $(call obj,$(FRONTEND)) $(SCANNER_OBJECT) $(TEXT_OBJECT) $(SOURCE_OBJECT) $(DECLARATION_OBJECT) $(ENUM_OBJECT) $(TYPE_OBJECT) $(EXPRESSION_OBJECT) $(STATEMENT_OBJECT) $(PROOF_KERNEL_OBJECT) $(PROOF_OBJECT) $(IR_OBJECT) $(LAW_OBJECT) $(SERVICES_OBJECT) $(LINK_OBJECT) $(CHECK_PORT_OBJECTS) \
    $(BUILD_DIR)/obj/parse.o $(RANGE_OBJECTS) $(NATIVE_NAMES_OBJECT)
# The expression parser, cmd/compiler/frontend/syntax_parser.zi.
override CFLAGS += -I$(PARSE_C)
LIB_OBJECTS += $(PARSE_OBJECT) $(BODY_OBJECT) $(SCALAR_OBJECT) $(C_EMIT_OBJECT) $(C_EMIT_VALUE_OBJECT) $(C_EMIT_STATEMENT_OBJECT) $(C_EMIT_CALL_OBJECT) $(C_EMIT_EXPR_OBJECT) $(SIMD_METADATA_OBJECT) $(C_EMIT_SIMD_OBJECT) $(GO_SIMD_OBJECT)
FRONTEND_OBJECTS += $(PARSE_OBJECT) $(BODY_OBJECT) $(SCALAR_OBJECT) $(C_EMIT_OBJECT) $(C_EMIT_VALUE_OBJECT) $(C_EMIT_STATEMENT_OBJECT) $(C_EMIT_CALL_OBJECT) $(C_EMIT_EXPR_OBJECT) $(SIMD_METADATA_OBJECT) $(C_EMIT_SIMD_OBJECT) $(GO_SIMD_OBJECT)
BUNDLE_OBJECT := $(BUNDLE_MODULE_OBJECT)
RUNTIME_EMIT_OBJECTS := $(addprefix $(BUILD_DIR)/obj/runtime-emit/,runtime_emit.o file.o file_linux.o c_string.o vec.o utf8.o)
BACKEND_PROCESS_SOURCES := backend_process.c byte_text_linux.c environment_linux.c \
    file_tree_linux.c number_text.c process_run_linux.c sort.c text_buffer.c text_tools.c timer_linux.c
BACKEND_PROCESS_OBJECTS := $(addprefix $(BUILD_DIR)/obj/backend-process/,$(addsuffix .o,$(basename $(BACKEND_PROCESS_SOURCES))))
BACKEND_CACHE_OBJECT := $(BUILD_DIR)/obj/backend-cache/backend_cache.o
$(BACKEND_PROCESS_OBJECTS): FRAMEFLAGS := -Wframe-larger-than=1048576
RUNTIME_OBJECTS := $(RUNTIME_EMIT_OBJECTS) $(BACKEND_CACHE_OBJECT) $(BACKEND_PROCESS_OBJECTS) $(BUILD_DIR)/obj/runtime_headers.o

.PHONY: all check curl-http-test clean install-user package-objects package-link force-compiler-flags
.PHONY: sanitize fuzz
.PHONY: proof-model
LEAN ?= lean
# make check runs CHECK_JOBS checks at once (default: the build queue's
# BUILD_QUEUE_JOBS, else every CPU); CHECK_FILTER runs only checks whose name
# contains it. Every ordinary run executes the complete retained suite.
CHECK_JOBS ?=
CHECK_FILTER ?=
all: $(BIN_DIR)/ts2zi $(BIN_DIR)/zi-edit $(BIN_DIR)/ziran $(BIN_DIR)/zi-fmt $(BIN_DIR)/zi2zir $(BIN_DIR)/zi-api $(BIN_DIR)/zi-inspect $(BIN_DIR)/zi2c $(BIN_DIR)/zi2go $(BIN_DIR)/zi2ts $(BIN_DIR)/zi2zx $(BIN_DIR)/zx2wasm $(BIN_DIR)/zx2native $(BIN_DIR)/zx $(BUILD_DIR)/libziran.a

proof-model: $(PROOF_KERNEL_OBJECT)
	mkdir -p $(BUILD_DIR)/proofs
	$(CC) $(CFLAGS) -include $(PROOF_KERNEL_NAMES) -o $(BUILD_DIR)/proofs/kernel tests/compiler_proof_kernel_test.c $(PROOF_KERNEL_OBJECT)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BUILD_DIR)/proofs/kernel $(BUILD_DIR)/proofs/corpus.txt
	$(LEAN) -DwarningAsError=true -o $(BUILD_DIR)/proofs/Scalar.olean proofs/Scalar.lean
	LEAN_PATH=$(abspath $(BUILD_DIR)/proofs) $(LEAN) -DwarningAsError=true --run proofs/Oracle.lean $(BUILD_DIR)/proofs/corpus.txt

USER_BIN ?= $(HOME)/.local/bin
USER_SHARE ?= $(HOME)/.local/share/ziran/bootstrap
# ZX Runner's desktop integration: the .zx file type and the entry that
# opens .zx files, under the user's XDG data directory.
USER_DATA ?= $(HOME)/.local/share
ZX_DESKTOP := org.ziran_lang.zx.desktop
ZX_MIME := application/x-ziran-bundle
install-user: all
	mkdir -p $(USER_BIN) $(USER_SHARE)/build/bin
	@set -e; for tool in ziran ts2zi zi-fmt zi-edit zi2zir zi-api zi-inspect zi2c zi2go zi2ts zi2zx zx2wasm zx2native zx; do \
		temporary=$$(mktemp "$(USER_SHARE)/build/bin/.$$tool.XXXXXX"); \
		trap 'rm -f "$$temporary"' EXIT; \
		cp "$(BIN_DIR)/$$tool" "$$temporary"; chmod 755 "$$temporary"; \
		mv -f "$$temporary" "$(USER_SHARE)/build/bin/$$tool"; \
	done
	rm -rf $(USER_SHARE)/std $(USER_SHARE)/include $(USER_SHARE)/templates
	cp -r std include templates $(USER_SHARE)/
	@# Another tool's launcher, such as a build queue wrapper, stays in place.
	@set -e; for tool in ziran zi2c zi2zx zx; do \
		launcher="exec \"$(USER_SHARE)/build/bin/$$tool\" \"\$$@\""; \
		if test -e "$(USER_BIN)/$$tool" && ! grep -qxF "$$launcher" "$(USER_BIN)/$$tool"; then \
			echo "install-user: kept $(USER_BIN)/$$tool, which launches something else"; \
		else \
			printf '%s\n' '#!/bin/sh' 'set -eu' "$$launcher" > "$(USER_BIN)/$$tool"; \
			chmod 755 "$(USER_BIN)/$$tool"; \
		fi; \
	done
	mkdir -p $(USER_DATA)/applications $(USER_DATA)/mime/packages $(USER_DATA)/icons/hicolor
	@# The entry runs the installed runner itself, whatever zx PATH finds.
	sed 's|@ZX@|$(abspath $(USER_SHARE))/build/bin/zx|g' packaging/linux/$(ZX_DESKTOP) > $(USER_DATA)/applications/.$(ZX_DESKTOP).new
	mv -f $(USER_DATA)/applications/.$(ZX_DESKTOP).new $(USER_DATA)/applications/$(ZX_DESKTOP)
	cp packaging/linux/ziran-zx.xml $(USER_DATA)/mime/packages/ziran-zx.xml
	cp -r packaging/linux/icons/hicolor/. $(USER_DATA)/icons/hicolor/
	@# Refresh the caches the desktop reads, where its tools are installed.
	@if command -v update-mime-database >/dev/null; then update-mime-database $(USER_DATA)/mime; fi
	@if command -v update-desktop-database >/dev/null; then update-desktop-database -q $(USER_DATA)/applications; fi
	@if command -v gtk-update-icon-cache >/dev/null && test -f $(USER_DATA)/icons/hicolor/index.theme; then gtk-update-icon-cache -q -f -t $(USER_DATA)/icons/hicolor; fi
	@# xdg-mime writes mimeapps.list there but does not create the folder.
	@if command -v xdg-mime >/dev/null; then mkdir -p "$${XDG_CONFIG_HOME:-$$HOME/.config}" && \
		XDG_DATA_HOME=$(USER_DATA) xdg-mime default $(ZX_DESKTOP) $(ZX_MIME); fi

# A reused build directory must not mix sanitized and ordinary objects.
# Preserve the stamp's mtime unless the actual compiler configuration changes.
quote = '$(subst ','"'"',$(1))'
$(BUILD_DIR)/.compiler-flags: force-compiler-flags
	@mkdir -p $(BUILD_DIR)
# Dependency files name their exact object target. Changing BUILD_DIR's
# spelling (absolute versus relative) must rebuild before trusting those files.
	@printf '%s\n' $(call quote,$(CC)) $(call quote,$(CFLAGS)) \
		$(call quote,$(FRAMEFLAGS)) $(call quote,$(OBJCOPY)) \
		$(call quote,$(BUILD_DIR)) > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

force-compiler-flags:

# zir.h includes the IR records generated from cmd/compiler/ir/ir.zi, and
# zir_simd.h the runtime-emit records, and zir_token.h the scanner kinds.
$(BUILD_DIR)/obj/%.o: %.c $(BUILD_DIR)/.compiler-flags $(IR_READY) $(NATIVE_NAMES_READY) $(RUNTIME_EMIT_READY) $(SCALAR_READY) | $(SIMD_HEADERS) $(SCANNER_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $($@_CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $<

$(SCANNER_OBJECT): $(SCANNER_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(SCANNER_C)/scan.c

$(TEXT_OBJECT): $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(TEXT_C)/source_text.c

$(call obj,bootstrap/runtime/zir_parse.c): $(SOURCE_READY)
$(SOURCE_OBJECT): $(SOURCE_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(SOURCE_C)/source.c

$(DECLARATION_OBJECT): $(DECLARATION_READY) $(TEXT_READY) $(SOURCE_READY) $(SCANNER_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(DECLARATION_C)/declaration.c

$(ENUM_OBJECT): $(ENUM_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(ENUM_C)/enum.c

$(TYPE_OBJECT): $(TYPE_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(TYPE_C)/type.c

$(EXPRESSION_OBJECT): $(EXPRESSION_READY) $(SCANNER_READY) $(SOURCE_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(EXPRESSION_C)/expression.c
$(PARSE_OBJECT): $(PARSE_READY) $(EXPRESSION_READY) $(STATEMENT_READY) $(IR_READY) $(SERVICES_READY) $(SCANNER_READY) $(SOURCE_READY) $(TEXT_READY) $(TYPE_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(PARSE_C)/syntax_parser.c

$(STATEMENT_OBJECT): $(STATEMENT_READY) $(SCANNER_READY) $(SOURCE_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(STATEMENT_C)/statement.c

$(PROOF_OBJECT): $(PROOF_READY) $(PROOF_KERNEL_READY) $(PROOF_KERNEL_NAMES) $(SERVICES_READY) $(SOURCE_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -include $(PROOF_KERNEL_NAMES) -c -o $@ $(PROOF_C)/proof.c
$(IR_OBJECT): $(IR_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(IR_C)/ir.c
$(LAW_OBJECT): $(LAW_READY) $(IR_READY) $(SERVICES_READY) $(TEXT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(LAW_C)/law.c
$(call obj,bootstrap/runtime/zir_services.c): $(BODY_READY)
$(BODY_OBJECT): $(BODY_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(BODY_C)/portable_body.c
$(SCALAR_OBJECT): $(SCALAR_READY) $(IR_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(SCALAR_C)/scalar.c
$(C_EMIT_OBJECT): $(C_EMIT_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(SCALAR_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_C)/c_emit.c
$(C_EMIT_VALUE_OBJECT): $(C_EMIT_VALUE_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_VALUE_C)/c_emit_value.c
$(C_EMIT_STATEMENT_OBJECT): $(C_EMIT_STATEMENT_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_READY) $(C_EMIT_VALUE_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_STATEMENT_C)/c_emit_statement.c
$(C_EMIT_CALL_OBJECT): $(C_EMIT_CALL_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_READY) $(C_EMIT_VALUE_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_CALL_C)/c_emit_call.c
$(C_EMIT_EXPR_OBJECT): $(C_EMIT_EXPR_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_READY) $(C_EMIT_VALUE_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_EXPR_C)/c_emit_expr.c
$(SIMD_METADATA_OBJECT): $(SIMD_METADATA_READY) $(IR_READY) $(SCALAR_READY) $(RUNTIME_EMIT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(SIMD_METADATA_C)/simd_metadata.c
$(C_EMIT_SIMD_OBJECT): $(C_EMIT_SIMD_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_VALUE_READY) $(SIMD_METADATA_READY) $(RUNTIME_EMIT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_EMIT_SIMD_C)/c_emit_simd.c
$(GO_SIMD_OBJECT): $(GO_SIMD_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(SIMD_METADATA_READY) $(RUNTIME_EMIT_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(GO_SIMD_C)/go_simd.c
$(C_BACKEND_OBJECT): $(C_BACKEND_READY) $(IR_READY) $(NATIVE_NAMES_READY) $(RANGE_READY) $(C_EMIT_READY) $(C_EMIT_VALUE_READY) $(C_EMIT_CALL_READY) $(SIMD_METADATA_READY) $(RUNTIME_EMIT_READY) $(call compiler-port-ready,parse_types) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(C_BACKEND_C)/c_backend.c
$(call obj,bootstrap/runtime/zir_services.c): $(SIMD_DIR)/zir_simd_go_bodies.h
$(SERVICES_OBJECT): $(SERVICES_READY) $(IR_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(SERVICES_C)/services.c
$(LINK_OBJECT): $(LINK_READY) $(SERVICES_READY) $(SCANNER_READY) $(TEXT_READY) $(IR_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(LINK_C)/program_link.c
$(PROOF_KERNEL_NAMES): $(PROOF_KERNEL_READY) scripts/engine-names.sh
	@mkdir -p $(dir $@)
	ZIRAN_ENGINE_PREFIX=ziran_frontend_ sh scripts/engine-names.sh $(PROOF_KERNEL_C) proof_kernel > $@

$(PROOF_KERNEL_OBJECT): Makefile $(PROOF_KERNEL_READY) $(PROOF_KERNEL_NAMES) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -include $(PROOF_KERNEL_NAMES) -DZIRAN_ENGINE_SOURCE_proof_kernel -c -o $@ $(PROOF_KERNEL_C)/proof_kernel.c

$(call obj,tests/bundle_link_test.c): $(BUNDLE_READY)
$(BUNDLE_MODULE_OBJECT): $(BUNDLE_READY) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $(BUNDLE_C)/zx_bundle.c

$(BUILD_DIR)/obj/runtime_headers.o: $(BUILD_DIR)/runtime_headers.c $(BUILD_DIR)/.compiler-flags $(IR_READY) $(RUNTIME_EMIT_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(DEPFLAGS) -c -o $@ $<

$(RUNTIME_EMIT_OBJECTS): $(BUILD_DIR)/obj/runtime-emit/%.o: $(RUNTIME_EMIT_C)/%.c \
    $(BUILD_DIR)/.compiler-flags $(RUNTIME_EMIT_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(DEPFLAGS) -c -o $@ $<

$(BACKEND_PROCESS_OBJECTS): $(BUILD_DIR)/obj/backend-process/%.o: $(BACKEND_PROCESS_C)/%.c \
    $(BUILD_DIR)/.compiler-flags $(BACKEND_PROCESS_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(DEPFLAGS) -c -o $@ $<

$(BACKEND_CACHE_OBJECT): $(BACKEND_CACHE_C)/backend_cache.c \
    $(BUILD_DIR)/.compiler-flags $(BACKEND_CACHE_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $<

$(C_PRUNE_OBJECTS): $(BUILD_DIR)/obj/c-prune/%.o: $(C_PRUNE_C)/%.c $(BUILD_DIR)/.compiler-flags $(C_PRUNE_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) -I$(C_PRUNE_C) $(DEPFLAGS) -c -o $@ $<
$(RANGE_OBJECTS): $(BUILD_DIR)/obj/c-range/%.o: $(RANGE_C)/%.c $(BUILD_DIR)/.compiler-flags $(RANGE_READY) $(IR_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -c -o $@ $<

$(NATIVE_NAMES_OBJECT): $(NATIVE_NAMES_C)/native_names.c \
    $(BUILD_DIR)/.compiler-flags $(NATIVE_NAMES_READY) $(TYPE_READY)
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(DEPFLAGS) -c -o $@ $<

PARSE_PARTS := bootstrap/runtime/zir_parse.c

# The C and Ziran parser parts agree on the names of their shared private
# calls. Keep the prefix on Wasm, where objcopy cannot localize them.
ifneq ($(findstring wasm,$(TARGET_MACHINE)),)
WASM_PRIVATE_HEADERS ?= $(BUILD_DIR)/wasm-private
else
PARSE_LOCALIZE := --wildcard --localize-symbol='private_parse_*' --localize-symbol='syntax_parser_*' \
    --localize-symbol='modify_*' --localize-symbol='frontend_parse_*' --localize-symbol='ir_cleanup_*' \
    $(foreach module,$(PERSISTENCE_PORT_MODULES) zx_link inline_asm,--localize-symbol='$(call compiler-module,$(module))_*')
endif
PARSE_PRIVATE_HEADERS := $(or $(WASM_PRIVATE_HEADERS),$(BUILD_DIR)/private-symbols)
$(PARSE_PRIVATE_HEADERS)/%.h: bootstrap/runtime/zir_%_internal.h scripts/private-symbols.py
	python3 scripts/private-symbols.py $< $(basename $@).txt
	sed 's/.*/#define & private_$*_&/' $(basename $@).txt > $@
$(call obj,$(PARSE_PARTS)): CFLAGS += -include $(PARSE_PRIVATE_HEADERS)/parse.h
$(call obj,$(PARSE_PARTS)): $(PARSE_PRIVATE_HEADERS)/parse.h

# Frontend services also use private parser scratch and text helpers.
$(BUILD_DIR)/obj/parse.o: $(call obj,$(PARSE_PARTS) $(PERSISTENCE_HOST)) $(PARSE_PORT_OBJECTS) $(FRONTEND_PORT_OBJECTS) Makefile
	$(CC) $(RELOCATABLE_FLAGS) -r -nostdlib -o $@ $(filter %.o,$^)
	$(OBJCOPY) --localize-hidden $(PARSE_LOCALIZE) $@

-include $(shell find $(BUILD_DIR)/obj -name '*.d' 2>/dev/null)

$(BUILD_DIR)/libziran.a: $(LIB_OBJECTS) Makefile
	$(RM) $@
	$(AR) rcs $@ $(LIB_OBJECTS)

$(BIN_DIR):
	mkdir -p $@

PACKAGE_C := $(BUILD_DIR)/package-c
PACKAGE_SOURCES := cmd/compiler/ts/typescript_request.zi cmd/package_artifact.zi cmd/package_zx.zi cmd/package_checked.zi cmd/package.zi cmd/package_entry.zi cmd/package_process.zi cmd/package_script.zi cmd/package_typescript.zi cmd/package_bundle_run.zi cmd/diagnostics.zi \
    cmd/package_add.zi cmd/package_guide.zi cmd/package_typescript_contexts.zi \
    cmd/package_capabilities.zi cmd/package_features.zi cmd/package_explain.zi cmd/package_learn.zi cmd/package_learn_teacher.zi cmd/package_learn_tuning.zi cmd/compiler/learning/learning_tuning.zi cmd/compiler/link/zx_bundle.zi cmd/compiler/ir/lowered_ir.zi std/sort.zi cmd/compiler/learning/learning_policy.zi cmd/compiler/learning/learning_fixture.zi cmd/package_common.zi cmd/compiler/machine/target.zi \
    cmd/package_manifest.zi cmd/package_source.zi cmd/package_cache.zi cmd/package_lock.zi cmd/package_map.zi cmd/package_options.zi cmd/package_compile_commands.zi cmd/package_template.zi \
    std/byte_text_linux.zi std/c_string.zi std/file_linux.zi std/file_tree_linux.zi std/number_text.zi std/process_run_linux.zi \
    std/json_scan.zi std/json_quote.zi std/json_bytes.zi std/json_document.zi std/float_text.zi std/text_tools.zi std/simd.zi std/date_time_linux.zi std/date_time_types.zi \
    std/toml_document.zi std/utf8.zi std/text.zi std/vec.zi VERSION
# Generated files are listed when the ziran recipe expands, after generation.
PACKAGE_OBJECTS = $(patsubst $(PACKAGE_C)/%.c,$(BUILD_DIR)/obj/package-c/%.o,$(wildcard $(PACKAGE_C)/*.c))

# Regenerate beside the old output and copy over only files whose text
# changed, so a compiler edit that leaves ziran's C alone recompiles nothing.
$(PACKAGE_C)/.generated: $(PACKAGE_SOURCES) $(GEN_ZI2C)
	rm -rf $(PACKAGE_C).next
	mkdir -p $(BUILD_DIR)/package-source
	printf 'Version :: "%s";\n' '$(ZIRAN_VERSION)' > $(BUILD_DIR)/package-source/version.zi
	$(GEN_ZI2C) --no-main $(ZIRAN_DEFINES) --root cmd --module-path std \
	    --module-path $(BUILD_DIR)/package-source -o $(PACKAGE_C).next cmd/package_entry.zi
	mkdir -p $(PACKAGE_C)
	for f in $(PACKAGE_C).next/*; do \
	    cmp -s "$$f" "$(PACKAGE_C)/$${f##*/}" || cp "$$f" $(PACKAGE_C)/; done
	for f in $(PACKAGE_C)/*; do \
	    [ -e "$(PACKAGE_C).next/$${f##*/}" ] || rm -f "$$f"; done
	rm -rf $(PACKAGE_C).next
	touch $@

$(BUILD_DIR)/obj/package-c/%.o: $(PACKAGE_C)/%.c $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) -I$(PACKAGE_C) $(DEPFLAGS) -c -o $@ $<

# Standalone commands fall back to this checkout's standard modules and C
# headers when none sit beside the installed compiler.
$(call obj,$(PERSISTENCE_HOST))_CFLAGS += -DZIRAN_STD_DIR='"$(abspath std)"' \
    -DZIRAN_INCLUDE_DIR='"$(abspath include)"'

# The native command imports a generated Ziran constant from VERSION.
ZIRAN_VERSION := $(shell cat VERSION)

package-objects: $(PACKAGE_OBJECTS)

# Make expands a whole recipe before running its first line, so the object
# list is only correct in a fresh make started after generation. That sub-make
# both compiles and links; linking in this recipe would miss the generated
# objects on a clean build.
package-link: $(PACKAGE_OBJECTS) | $(BIN_DIR)
	@$(call atomic-executable,$(BIN_DIR)/ziran,$(CC) $(CFLAGS) -o "$$linked_bin" $(PACKAGE_OBJECTS) $(PACKAGE_LIBS))

$(BIN_DIR)/ziran: $(PACKAGE_C)/.generated $(HEADERS) | $(BIN_DIR)
	+$(MAKE) --no-print-directory package-link

FORMAT_C := $(BUILD_DIR)/format-c
FORMAT_SOURCES := cmd/format.zi cmd/format_source.zi cmd/diagnostics.zi std/vec.zi std/option.zi \
    std/byte_text_linux.zi std/c_string.zi std/file_linux.zi
$(BIN_DIR)/zi-fmt: $(FORMAT_SOURCES) $(BIN_DIR)/zi2c $(BUILD_DIR)/.compiler-flags | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry format:main $(ZIRAN_DEFINES) --root cmd --module-path std \
	    -o $(FORMAT_C) cmd/format.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(FORMAT_C) -o "$$linked_bin" $(FORMAT_C)/*.c -lm)

# ZX Runner, the `zx` command: hosts any .zx program in-process with the
# runtime and answers its capabilities (cmd/zx_runner_capabilities.zi).
ZX_RUNNER_C := $(BUILD_DIR)/zx-runner-c
ZX_RUNNER_SOURCES := $(wildcard cmd/zx_runner*.zi) std/bundle_host.zi std/bundle_platform.zi std/byte_text_linux.zi \
    std/c_string.zi std/environment_linux.zi std/file.zi std/file_linux.zi std/file_tree_linux.zi \
    std/guest_host.zi std/process_run_linux.zi std/stdio_linux.zi std/text_tools.zi std/timer_linux.zi std/vec.zi
# With SDL2 present, zx also answers the window set (std/guest_window).
ZX_WINDOW_LIBS := $(shell pkg-config --libs sdl2 2>/dev/null)
$(BIN_DIR)/zx: $(ZX_RUNNER_SOURCES) $(BIN_DIR)/zi2c $(BUILD_DIR)/libziran.a $(BUILD_DIR)/.compiler-flags | $(BIN_DIR)
	rm -rf $(ZX_RUNNER_C)
	$(BIN_DIR)/zi2c --entry zx_runner:main $(ZIRAN_DEFINES) $(if $(ZX_WINDOW_LIBS),--define ZX_WINDOW) \
	    --root cmd --module-path std -o $(ZX_RUNNER_C) cmd/zx_runner.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZX_RUNNER_C) -o "$$linked_bin" $(ZX_RUNNER_C)/*.c $(NATIVE_EXPORT_FLAGS) $(BUILD_DIR)/libziran.a $(ZX_WINDOW_LIBS) $(RUNTIME_LIBS))

EDIT_C := $(BUILD_DIR)/edit-c
$(BIN_DIR)/zi-edit: cmd/edit.zi cmd/transport.zi cmd/format_source.zi cmd/diagnostics.zi std/json_document.zi $(BIN_DIR)/zi2c $(FRONTEND_OBJECTS) $(BUNDLE_MODULE_OBJECT) | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry edit:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(EDIT_C) cmd/edit.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(EDIT_C) -o "$$linked_bin" $(EDIT_C)/*.c $(FRONTEND_OBJECTS) $(BUNDLE_MODULE_OBJECT) -lm)

ZI2ZIR_C := $(BUILD_DIR)/zi2zir-c
ZI2ZIR_FILE_OBJECTS := $(addprefix $(BUILD_DIR)/obj/runtime-emit/,file_linux.o c_string.o)
$(BIN_DIR)/zi2zir: cmd/zi2zir.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi std/file_linux.zi $(BIN_DIR)/zi2c $(FRONTEND_OBJECTS) $(BUNDLE_OBJECT) $(ZI2ZIR_FILE_OBJECTS) | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry zi2zir:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZI2ZIR_C) cmd/zi2zir.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZI2ZIR_C) -o "$$linked_bin" $(ZI2ZIR_C)/zi2zir.c $(FRONTEND_OBJECTS) $(BUNDLE_OBJECT) $(ZI2ZIR_FILE_OBJECTS) -lm)

# ziran api's driver is Ziran too (cmd/zi_api.zi); its generated copy links the
# frontend objects it reads through.
ZI_API_C := $(BUILD_DIR)/zi-api-c
$(ZI_API_C)/.generated: cmd/zi_api.zi cmd/compiler/ts/api_typescript.zi cmd/compiler/ts/ts_null.zi cmd/compiler/ts/ts_generic.zi cmd/compiler/check/check_generic.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi \
    std/file.zi std/file_linux.zi std/json_document.zi std/text_tools.zi \
    $(BIN_DIR)/zi2c
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/zi2c --entry zi_api:main $(ZIRAN_DEFINES) \
	    --root cmd --module-path std -o $(ZI_API_C) cmd/zi_api.zi
	touch $@
$(ZI_API_C)/%.c: $(ZI_API_C)/.generated
	@test -f $@
$(BIN_DIR)/zi-api: $(ZI_API_C)/.generated $(ZI_API_C)/zi_api.c $(FRONTEND_OBJECTS) $(BUNDLE_MODULE_OBJECT) | $(BIN_DIR)
	# Make can cache this directory before zi2c generates it in a clean build.
	# Expand the generated sources in the shell after .generated is ready.
	set --; for source in $(ZI_API_C)/*.c; do \
	    case "$$source" in \
	        $(ZI_API_C)/cli.c|$(ZI_API_C)/ir.c|$(ZI_API_C)/services.c|$(ZI_API_C)/scan.c|$(ZI_API_C)/source_text.c|$(ZI_API_C)/type.c|$(ZI_API_C)/check_types.c|$(ZI_API_C)/parse_types.c|$(ZI_API_C)/check_generic.c) ;; \
	        *) set -- "$$@" "$$source" ;; \
	    esac; \
	done; \
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZI_API_C) -o "$$linked_bin" "$$@" $(FRONTEND_OBJECTS) $(BUNDLE_MODULE_OBJECT) -lm)

INSPECT_C := $(BUILD_DIR)/inspect-c
$(BIN_DIR)/zi-inspect: cmd/inspect.zi cmd/compiler/ir/ir.zi $(BIN_DIR)/zi2c $(FRONTEND_OBJECTS) $(BUNDLE_OBJECT) | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry inspect:main $(ZIRAN_DEFINES) --root cmd -o $(INSPECT_C) cmd/inspect.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(INSPECT_C) -o "$$linked_bin" $(INSPECT_C)/inspect.c $(FRONTEND_OBJECTS) $(BUNDLE_OBJECT) -lm)

RUNTIME_HEADERS := include/ziran_compiler.h include/zir_bounds.h include/zir_string_types.h include/zir_string.h include/zir_slice.h \
    include/zir_vec.h include/ziran_parallel.h include/ziran_simd.h \
    $(SIMD_DIR)/ziran_simd_types.h $(SIMD_DIR)/ziran_simd_ops.h

$(SIMD_DIR)/simd-header: $(wildcard $(BOOTSTRAP_ROOT)/simd/*.c $(BOOTSTRAP_ROOT)/simd/*.h)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(BOOTSTRAP_CFLAGS) -std=c11 -Iinclude -o $@ $(filter %.c,$^) -lm

# Text that did not change keeps its timestamp, so nothing that includes it rebuilds.
simd_header = @$(SIMD_DIR)/simd-header $(1) > $@.tmp && { cmp -s $@.tmp $@ && rm $@.tmp || mv -f $@.tmp $@; }
$(SIMD_DIR)/ziran_simd_ops.h: $(SIMD_DIR)/simd-header
	$(call simd_header,)
$(SIMD_DIR)/ziran_simd_types.h: $(SIMD_DIR)/simd-header
	$(call simd_header,--types)
$(SIMD_DIR)/zir_simd_go_bodies.h: $(SIMD_DIR)/simd-header
	$(call simd_header,--go)

# Reused builds can be newer than restored or exported source headers.
# Compare embedded bytes too, retaining timestamps when nothing changed.
BOOTSTRAP_BIN := $(BUILD_DIR)/bootstrap/bin/zi2c
$(BUILD_DIR)/runtime_headers.c: scripts/embed_headers.sh $(RUNTIME_HEADERS) force-compiler-flags
	mkdir -p $(dir $@)
	@set -e; temporary="$@.$$$$.tmp"; trap 'rm -f "$$temporary"' EXIT HUP INT TERM; \
	    sh scripts/embed_headers.sh $(RUNTIME_HEADERS) > "$$temporary"; \
	    if cmp -s "$$temporary" "$@"; then rm -f "$$temporary"; \
	    else mv -f "$$temporary" "$@"; fi

$(RUNTIME_EMIT_C)/.generated: cmd/compiler/host/runtime_emit.zi std/file.zi std/file_linux.zi \
    std/c_string.zi std/result.zi std/vec.zi std/utf8.zi $(BOOTSTRAP_BIN)
	$(BOOTSTRAP_BIN) --no-main $(ZIRAN_DEFINES) --root cmd/compiler/host --module-path std \
	    -o $(RUNTIME_EMIT_C) cmd/compiler/host/runtime_emit.zi
	touch $@

$(BACKEND_CACHE_C)/.generated: cmd/compiler/cache/backend_cache.zi cmd/compiler/host/foreign.zi std/file.zi std/file_linux.zi \
    std/file_tree_linux.zi std/environment.zi std/environment_linux.zi std/c_string.zi std/vec.zi \
    std/text_tools.zi std/sort.zi std/process_run_linux.zi std/byte_text_linux.zi $(BOOTSTRAP_BIN)
	$(BOOTSTRAP_BIN) --no-main $(ZIRAN_DEFINES) --root cmd/compiler/cache --module-path std \
	    -o $(BACKEND_CACHE_C) cmd/compiler/cache/backend_cache.zi
	touch $@

$(BACKEND_PROCESS_C)/.generated: cmd/compiler/host/backend_process.zi cmd/compiler/cache/backend_cache.zi \
    cmd/compiler/ir/ir.zi cmd/compiler/host/foreign.zi \
    std/file.zi std/file_linux.zi std/file_tree_linux.zi std/environment.zi std/environment_linux.zi \
    std/c_string.zi std/vec.zi std/text_tools.zi std/sort.zi std/timer_linux.zi \
    std/process_run_linux.zi std/byte_text_linux.zi $(BOOTSTRAP_BIN)
	$(BOOTSTRAP_BIN) --no-main $(ZIRAN_DEFINES) --root cmd/compiler/host --module-path std \
	    -o $(BACKEND_PROCESS_C) cmd/compiler/host/backend_process.zi
	touch $@

$(NATIVE_NAMES_C)/.generated: cmd/compiler/support/native_names.zi cmd/compiler/ir/ir.zi cmd/compiler/host/services.zi cmd/compiler/frontend/type.zi $(BOOTSTRAP_BIN)
	$(BOOTSTRAP_BIN) --no-main --root cmd/compiler/support --module-path std \
	    -o $(NATIVE_NAMES_C) cmd/compiler/support/native_names.zi
	touch $@

$(C_PRUNE_C)/.generated: cmd/compiler/c/c_prune.zi std/vec.zi std/hash_map.zi std/text_tools.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_PRUNE_C) cmd/compiler/c/c_prune.zi
	touch $@

$(RANGE_C)/.generated: $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) cmd/compiler/ir/ir.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c \
	    -o $(RANGE_C) cmd/compiler/c/c_range.zi
	touch $@

# zi2c's driver is Ziran too (cmd/zi2c.zi). The ordinary build generates it
# with the bootstrap compiler; BOOTSTRAP=1 links the checked-in seed.
ZI2C_C := $(BUILD_DIR)/zi2c-c
ifeq ($(BOOTSTRAP),1)
ZI2C_DRIVER := $(BOOTSTRAP_ROOT)/zi2c/zi2c.c
ZI2C_INCLUDE :=
else
ZI2C_DRIVER := $(ZI2C_C)/zi2c.c
ZI2C_INCLUDE := -I$(ZI2C_C)
$(ZI2C_C)/.generated: cmd/zi2c.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi \
    cmd/compiler/c/c_backend.zi cmd/compiler/host/runtime_emit.zi \
    $(C_BACKEND_READY) $(C_EMIT_READY) $(C_EMIT_VALUE_READY) $(C_EMIT_CALL_READY) \
    $(SIMD_METADATA_READY) $(RANGE_READY) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --entry zi2c:main --root cmd --module-path std \
	    -o $(ZI2C_C) cmd/zi2c.zi
	touch $@
$(ZI2C_C)/%.c: $(ZI2C_C)/.generated
	@test -f $@
endif
$(BIN_DIR)/zi2c: $(ZI2C_DRIVER) $(C_BACKEND_OBJECT) $(C_PRUNE_OBJECTS) \
    $(BUNDLE_OBJECT) $(FRONTEND_OBJECTS) $(RUNTIME_OBJECTS) | $(BIN_DIR)
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) $(ZI2C_INCLUDE) -o "$$linked_bin" $(ZI2C_DRIVER) $(C_BACKEND_OBJECT) $(C_PRUNE_OBJECTS) $(BUNDLE_OBJECT) $(FRONTEND_OBJECTS) $(RUNTIME_OBJECTS) -lm)

ZI2GO_C := $(BUILD_DIR)/zi2go-c
$(BIN_DIR)/zi2go: cmd/zi2go.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi $(BIN_DIR)/zi2c \
    $(GO_PORT_OBJECTS) $(BUNDLE_OBJECT) $(FRONTEND_OBJECTS) | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry zi2go:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZI2GO_C) cmd/zi2go.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZI2GO_C) -o "$$linked_bin" $(ZI2GO_C)/zi2go.c $(GO_PORT_OBJECTS) $(BUNDLE_OBJECT) $(FRONTEND_OBJECTS) -lm)

$(BIN_DIR)/ts2zi: $(wildcard cmd/ts2zi/*.go) cmd/ts2zi/go.mod cmd/ts2zi/go.sum | $(BIN_DIR)
	@command -v $(GO) >/dev/null || { echo 'ts2zi requires a local Go toolchain' >&2; exit 1; }
	env GOTOOLCHAIN=local GO111MODULE=on CGO_ENABLED=0 $(GO) -C cmd/ts2zi build -p $(JOBS) -mod=readonly -trimpath -o $(abspath $@) .

$(BIN_DIR)/tsgo: cmd/ts2zi/go.mod cmd/ts2zi/go.sum | $(BIN_DIR)
	env GOTOOLCHAIN=local GO111MODULE=on CGO_ENABLED=0 $(GO) -C cmd/ts2zi build -p $(JOBS) -mod=readonly -trimpath -o $(abspath $@) github.com/microsoft/TypeScript/tsc/cmd/tsc

$(BUILD_DIR)/ts2zi.wasm: $(wildcard cmd/ts2zi/*.go) cmd/ts2zi/go.mod cmd/ts2zi/go.sum
	@mkdir -p $(dir $@)
	env GOTOOLCHAIN=local GO111MODULE=on CGO_ENABLED=0 GOOS=js GOARCH=wasm $(GO) -C cmd/ts2zi build -p $(JOBS) -mod=readonly -trimpath -ldflags='-s -w' -o $(abspath $@) .

$(BUILD_DIR)/ts2zi.wasm.gz: $(BUILD_DIR)/ts2zi.wasm
	gzip -n -9 -c $< > $@.tmp
	mv $@.tmp $@

$(BUILD_DIR)/ts2zi-wasm-exec.js: $(BUILD_DIR)/ts2zi.wasm
	cp "$$(env GOTOOLCHAIN=local $(GO) env GOROOT)/lib/wasm/wasm_exec.js" $@


.PHONY: go2zi install-go2zi
go2zi: $(BIN_DIR)/go2zi

$(BIN_DIR)/go2zi: $(wildcard cmd/go2zi/*.go) $(BUILD_DIR)/.go-toolchain | $(BIN_DIR)
	@command -v $(GO) >/dev/null || { echo 'go2zi requires a local Go toolchain' >&2; exit 1; }
	env GOTOOLCHAIN=local GO111MODULE=off CGO_ENABLED=0 $(GO) build -trimpath -o $@ ./cmd/go2zi

$(BUILD_DIR)/.go-toolchain: force-compiler-flags
	@mkdir -p $(BUILD_DIR)
	@if command -v $(GO) >/dev/null; then env GOTOOLCHAIN=local $(GO) env GOVERSION GOROOT; fi > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

install-go2zi: go2zi
	install -D -m 755 $(BIN_DIR)/go2zi $(USER_BIN)/go2zi

C_SOURCE_CONVERTERS := c2zi c2go go2c
C_SOURCE_CONVERTER_TARGETS := $(addprefix $(BIN_DIR)/,$(C_SOURCE_CONVERTERS))
.PHONY: $(C_SOURCE_CONVERTERS) $(addprefix install-,$(C_SOURCE_CONVERTERS))
$(C_SOURCE_CONVERTERS): %: $(BIN_DIR)/%

$(C_SOURCE_CONVERTER_TARGETS): $(BIN_DIR)/%: $(wildcard cmd/c2zi/*.zi) $(wildcard std/*.zi) $(BIN_DIR)/zi2c | $(BIN_DIR)
	$(BIN_DIR)/zi2c --root cmd/c2zi --module-path std --entry $*:main --exe -o $(BUILD_DIR)/$*-c cmd/c2zi/$*.zi
	$(call atomic-executable,$@,install -m 755 $(BUILD_DIR)/$*-c/$* "$$linked_bin")

$(addprefix install-,$(C_SOURCE_CONVERTERS)): install-%: %
	install -D -m 755 $(BIN_DIR)/$* $(USER_BIN)/$*

# zi2zx runs verified executable ZX with the portable engine or native code.
# Its driver is Ziran; the generated copy uses the assembly set's own headers
# (no engine defines), matching assembly-core.o's unprefixed entry points.
ZI2ZX_C := $(BUILD_DIR)/zi2zx-c
$(ZI2ZX_C)/.generated: cmd/zi2zx.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi \
    cmd/compiler/runtime/zx_native_artifacts.zi cmd/package_artifact.zi cmd/package_common.zi std/compiler_build.zi \
    $(BUILD_DIR)/compiler-assembly/.generated $(GEN_ZI2C)
	$(GEN_ZI2C) --entry zi2zx:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZI2ZX_C) cmd/zi2zx.zi
	touch $@
$(ZI2ZX_C)/%.c: $(ZI2ZX_C)/.generated
	@test -f $@
# Driver-only package metadata support stays outside the engine/runtime object.
ZI2ZX_SUPPORT_MODULES := zx_native_artifacts package_artifact package_common package_manifest package_process text_tools hash_map
ZI2ZX_SUPPORT_C := $(addprefix $(ZI2ZX_C)/,$(addsuffix .c,$(ZI2ZX_SUPPORT_MODULES)))
$(BIN_DIR)/zi2zx: $(ZI2ZX_C)/zi2zx.c $(ZI2ZX_SUPPORT_C) $(BUILD_DIR)/obj/assembly-core.o \
    $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZI2ZX_C) -I$(BUILD_DIR)/compiler-assembly -o "$$linked_bin" $(ZI2ZX_C)/zi2zx.c $(ZI2ZX_SUPPORT_C) $(BUILD_DIR)/obj/assembly-core.o $(NATIVE_EXPORT_FLAGS) $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS) $(if $(DARWIN_TARGET)$(findstring android,$(TARGET_MACHINE)),,-lcrypto))

# zx2wasm accepts only verified revision-30 ZX and uses the same lowerer object
# as the embedding Wasm tier in libziran. The driver names the engine-prefixed
# lowering entry points directly, so it needs no engine_names.h.
ZX2WASM_C := $(BUILD_DIR)/zx2wasm-c
$(BIN_DIR)/zx2wasm: cmd/zx2wasm.zi cmd/compiler/tools/cli.zi cmd/compiler/ir/ir.zi \
    cmd/compiler/wasm/zx_wasm_types.zi $(BIN_DIR)/zi2c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry zx2wasm:main $(ZIRAN_DEFINES) --root cmd --module-path std -o $(ZX2WASM_C) cmd/zx2wasm.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) -I$(ZX2WASM_C) -o "$$linked_bin" $(ZX2WASM_C)/zx2wasm.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

ifneq ($(BOOTSTRAP),1)
ifeq ($(BOOTSTRAP_BIN),$(BUILD_DIR)/bootstrap/bin/zi2c)
$(BOOTSTRAP_BIN): $(BUILD_DIR)/runtime_headers.c
$(BOOTSTRAP_BIN): $(FRONTEND) $(PARSE_PARTS) $(PERSISTENCE_HOST) \
    $(foreach module,$(CHECK_PORT_MODULES) $(PARSE_PORT_MODULES) $(FRONTEND_PORT_MODULES),$(call compiler-port-seed,$(module))) \
    cmd/compiler/host/runtime_emit.zi std/file.zi std/file_linux.zi std/c_string.zi std/result.zi std/vec.zi \
    $(BOOTSTRAP_ROOT)/zi2c/zi2c.c $(HEADERS) $(RUNTIME_HEADERS) scripts/embed_headers.sh \
    $(BACKEND_BOOTSTRAP_FILES) cmd/compiler/cache/backend_cache.zi cmd/compiler/host/backend_process.zi \
    cmd/compiler/support/native_names.zi cmd/compiler/ir/portable_body.zi \
    $(BOOTSTRAP_ROOT)/compiler_portable_body/portable_body.c \
    $(BOOTSTRAP_ROOT)/compiler_portable_body/portable_body.h \
    $(BOOTSTRAP_ROOT)/compiler_scalar/scalar.c \
    $(BOOTSTRAP_ROOT)/compiler_scalar/scalar.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit/c_emit.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit/c_emit.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_value/c_emit_value.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_value/c_emit_value.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_statement/c_emit_statement.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_statement/c_emit_statement.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_call/c_emit_call.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_call/c_emit_call.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_expr/c_emit_expr.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_expr/c_emit_expr.h \
    $(BOOTSTRAP_ROOT)/compiler_simd_metadata/simd_metadata.c \
    $(BOOTSTRAP_ROOT)/compiler_simd_metadata/simd_metadata.h \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_simd/c_emit_simd.c \
    $(BOOTSTRAP_ROOT)/compiler_c_emit_simd/c_emit_simd.h \
    $(BOOTSTRAP_ROOT)/compiler_go_simd/go_simd.c \
    $(BOOTSTRAP_ROOT)/compiler_go_simd/go_simd.h \
    $(BOOTSTRAP_ROOT)/compiler_c_backend/c_backend.c \
    $(BOOTSTRAP_ROOT)/compiler_c_backend/c_backend.h \
    $(BOOTSTRAP_ROOT)/compiler_scan/scan.c $(BOOTSTRAP_ROOT)/compiler_scan/scan.h \
    $(BOOTSTRAP_ROOT)/compiler_text/source_text.c $(BOOTSTRAP_ROOT)/compiler_text/source_text.h \
    $(BOOTSTRAP_ROOT)/compiler_source/source.c $(BOOTSTRAP_ROOT)/compiler_source/source.h \
    $(BOOTSTRAP_ROOT)/compiler_declaration/declaration.c $(BOOTSTRAP_ROOT)/compiler_declaration/declaration.h \
    $(BOOTSTRAP_ROOT)/compiler_enum/enum.c $(BOOTSTRAP_ROOT)/compiler_enum/enum.h \
    $(BOOTSTRAP_ROOT)/compiler_type/type.c $(BOOTSTRAP_ROOT)/compiler_type/type.h \
    $(BOOTSTRAP_ROOT)/compiler_expression/expression.c $(BOOTSTRAP_ROOT)/compiler_expression/expression.h \
    $(BOOTSTRAP_ROOT)/compiler_parse/syntax_parser.c $(BOOTSTRAP_ROOT)/compiler_parse/syntax_parser.h \
    $(BOOTSTRAP_ROOT)/compiler_statement/statement.c $(BOOTSTRAP_ROOT)/compiler_statement/statement.h \
    $(BOOTSTRAP_ROOT)/compiler_proof_kernel/proof_kernel.c $(BOOTSTRAP_ROOT)/compiler_proof_kernel/proof_kernel.h \
    $(BOOTSTRAP_ROOT)/compiler_proof_kernel/vec.h \
    $(BOOTSTRAP_ROOT)/compiler_proof/proof.c $(BOOTSTRAP_ROOT)/compiler_proof/proof.h \
    $(BOOTSTRAP_ROOT)/compiler_proof/vec.h \
    $(BOOTSTRAP_ROOT)/compiler_bundle/zx_bundle.c $(BOOTSTRAP_ROOT)/compiler_bundle/zx_bundle.h \
    $(BOOTSTRAP_ROOT)/compiler_ir/ir.c $(BOOTSTRAP_ROOT)/compiler_ir/ir.h \
    $(BOOTSTRAP_ROOT)/compiler_foreign/foreign.h $(BOOTSTRAP_ROOT)/compiler_foreign_ir/foreign_ir.h \
    $(BOOTSTRAP_ROOT)/compiler_fixed_array/fixed_array.h \
    $(BOOTSTRAP_ROOT)/compiler_typescript_request/typescript_request.h \
    $(BOOTSTRAP_ROOT)/compiler_law/law.c $(BOOTSTRAP_ROOT)/compiler_law/law.h \
    $(BOOTSTRAP_ROOT)/compiler_services/services.c $(BOOTSTRAP_ROOT)/compiler_services/services.h \
    $(BOOTSTRAP_ROOT)/compiler_link/program_link.c $(BOOTSTRAP_ROOT)/compiler_link/program_link.h \
    $(BOOTSTRAP_ROOT)/compiler_link/vec.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/runtime_emit.c \
    $(BOOTSTRAP_ROOT)/compiler_runtime_emit/runtime_emit.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/file.c \
    $(BOOTSTRAP_ROOT)/compiler_runtime_emit/file.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/file_linux.c \
    $(BOOTSTRAP_ROOT)/compiler_runtime_emit/file_linux.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/c_string.c \
    $(BOOTSTRAP_ROOT)/compiler_runtime_emit/c_string.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/result.h $(BOOTSTRAP_ROOT)/compiler_runtime_emit/vec.c \
    $(BOOTSTRAP_ROOT)/compiler_runtime_emit/vec.h \
    $(BOOTSTRAP_ROOT)/compiler_parse_condition/vec.h \
    $(BOOTSTRAP_ROOT)/compiler_parse_condition/option.h Makefile \
    $(BOOTSTRAP_ROOT)/compiler_native_names/native_names.c \
    $(BOOTSTRAP_ROOT)/compiler_native_names/native_names.h \
    $(BOOTSTRAP_ROOT)/compiler_lowered_ir/lowered_ir.c $(BOOTSTRAP_ROOT)/compiler_lowered_ir/lowered_ir.h \
    $(BOOTSTRAP_ROOT)/compiler_zir_lower/zir_lower.c $(BOOTSTRAP_ROOT)/compiler_zir_lower/zir_lower.h \
    $(wildcard $(BOOTSTRAP_ROOT)/compiler_c_prune/*.c $(BOOTSTRAP_ROOT)/compiler_c_prune/*.h) \
    $(wildcard $(BOOTSTRAP_ROOT)/compiler_c_range/*.c $(BOOTSTRAP_ROOT)/compiler_c_range/*.h)
	+$(MAKE) --no-print-directory BOOTSTRAP=1 BUILD_DIR=$(BUILD_DIR)/bootstrap SIMD_DIR=$(SIMD_DIR) \
	    CC=$(call quote,$(HOST_CC)) AR=ar OBJCOPY=$(call quote,$(HOST_OBJCOPY)) CFLAGS=$(call quote,$(BOOTSTRAP_CFLAGS)) \
	    SANITIZE_FLAGS= WASM_PRIVATE_HEADERS= $(BOOTSTRAP_BIN)
endif
endif

define compiler-port-rules
$(call compiler-port-object,$(1)): $(call compiler-port-ready,$(1)) $(2) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $$(dir $$@)
	$$(NICE) $$(CC) $$(CFLAGS) $$(FRAMEFLAGS) $$(DEPFLAGS) -c -o $$@ $(call compiler-port-dir,$(1))/$(call compiler-module,$(1)).c

ifneq ($$(BOOTSTRAP),1)
$(call compiler-port-dir,$(1))/.generated: $(call compiler-source,$(1)) $(3) $$(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $$(BOOTSTRAP_BIN) --no-main --root $(dir $(call compiler-source,$(1))) --module-path std \
	    -o $(call compiler-port-dir,$(1)) $(call compiler-source,$(1))
	touch $$@
endif
endef

CHECK_PORT_IMPORTS := cmd/compiler/ir/ir.zi cmd/compiler/check/check_types.zi
CHECK_PORT_HEADERS := $(IR_READY) $(call compiler-port-ready,check_types)
GO_PORT_IMPORTS := cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi
$(eval $(call compiler-port-rules,check_types,$(IR_READY),cmd/compiler/ir/ir.zi))
$(foreach module,$(CHECK_CORE_MODULES),\
    $(eval $(call compiler-port-rules,$(module),$(CHECK_PORT_HEADERS),$(CHECK_PORT_IMPORTS))))
$(call compiler-port-object,check_value): $(TEXT_READY) $(TYPE_READY)
$(call compiler-port-object,check_link): $(TEXT_READY)
ifneq ($(BOOTSTRAP),1)
$(call compiler-port-dir,check_value)/.generated: cmd/compiler/support/source_text.zi cmd/compiler/frontend/type.zi
$(call compiler-port-dir,check_link)/.generated: cmd/compiler/support/source_text.zi
endif
$(eval $(call compiler-port-rules,check_s12_types,$(CHECK_PORT_HEADERS),$(CHECK_PORT_IMPORTS)))
$(eval $(call compiler-port-rules,check_generic,$(CHECK_PORT_HEADERS) $(TEXT_READY) $(TYPE_READY) $(SERVICES_READY) $(call compiler-port-ready,parse_types),$(CHECK_PORT_IMPORTS) cmd/compiler/support/source_text.zi cmd/compiler/frontend/type.zi cmd/compiler/host/services.zi cmd/compiler/frontend/parse_types.zi std/vec.zi))
$(foreach module,$(CHECK_PROGRAM_MODULES),\
    $(eval $(call compiler-port-rules,$(module),$(CHECK_PORT_HEADERS) $(call compiler-port-ready,check_s12_types),$(CHECK_PORT_IMPORTS) cmd/compiler/check/check_s12_types.zi)))
$(foreach module,check_function check_program,$(call compiler-port-object,$(module))): $(call compiler-port-ready,check_generic)
ifneq ($(BOOTSTRAP),1)
$(foreach module,check_function check_program,$(call compiler-port-dir,$(module))/.generated): cmd/compiler/check/check_generic.zi
endif
PARSE_PORT_IMPORTS := cmd/compiler/ir/ir.zi cmd/compiler/frontend/parse_types.zi
PARSE_PORT_HEADERS := $(IR_READY) $(call compiler-port-ready,parse_types)
$(eval $(call compiler-port-rules,parse_types,$(IR_READY),cmd/compiler/ir/ir.zi))
$(eval $(call compiler-port-rules,parse_condition,$(PARSE_PORT_HEADERS) $(SOURCE_READY) $(TEXT_READY),$(PARSE_PORT_IMPORTS) cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/scan.zi std/vec.zi std/option.zi))
$(eval $(call compiler-port-rules,parse_discover,$(PARSE_PORT_HEADERS) $(TYPE_READY) $(SERVICES_READY) $(call compiler-port-ready,check_types) $(call compiler-port-ready,parse_s14_types),$(PARSE_PORT_IMPORTS) cmd/compiler/frontend/type.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/scan.zi cmd/compiler/host/services.zi cmd/compiler/check/check_types.zi cmd/compiler/frontend/parse_s14_types.zi))
$(eval $(call compiler-port-rules,modify,$(SOURCE_READY) $(TEXT_READY) $(SCANNER_READY),cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/scan.zi))
$(eval $(call compiler-port-rules,parse_source,$(PARSE_PORT_HEADERS) $(call compiler-port-ready,modify),$(PARSE_PORT_IMPORTS) cmd/compiler/frontend/modify.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/scan.zi))
$(eval $(call compiler-port-rules,frontend_parse,$(PARSE_PORT_HEADERS) $(SOURCE_READY),$(PARSE_PORT_IMPORTS) cmd/compiler/frontend/source.zi cmd/compiler/frontend/scan.zi))
S14_PARSE_IMPORTS := $(PARSE_PORT_IMPORTS) cmd/compiler/frontend/statement.zi cmd/compiler/frontend/declaration.zi \
    cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/scan.zi cmd/compiler/frontend/modify.zi
S14_PARSE_HEADERS := $(PARSE_PORT_HEADERS) $(STATEMENT_READY) $(DECLARATION_READY) \
    $(SOURCE_READY) $(TEXT_READY) $(SCANNER_READY) $(call compiler-port-ready,modify)
$(eval $(call compiler-port-rules,parse_s14_types,$(S14_PARSE_HEADERS),$(S14_PARSE_IMPORTS)))
$(foreach module,$(S14_PARSE_MODULES),\
    $(eval $(call compiler-port-rules,$(module),$(S14_PARSE_HEADERS) $(call compiler-port-ready,parse_s14_types),$(S14_PARSE_IMPORTS) cmd/compiler/frontend/parse_s14_types.zi)))
FRONTEND_SUPPORT_IMPORTS := $(S14_PARSE_IMPORTS) cmd/compiler/frontend/parse_s14_types.zi cmd/compiler/check/check_types.zi
FRONTEND_SUPPORT_HEADERS := $(S14_PARSE_HEADERS) $(call compiler-port-ready,parse_s14_types) $(call compiler-port-ready,check_types)
# Command-line mechanics, linked into every tool driver through parse.o.
$(eval $(call compiler-port-rules,cli,$(IR_READY),cmd/compiler/ir/ir.zi))
# Editor requests: the source tool behind zi-edit (bootstrap/runtime/zir_edit_host.c
# supplies POSIX flags and struct stat fields).
$(eval $(call compiler-port-rules,edit,$(IR_READY) $(call compiler-port-ready,check_types),cmd/compiler/ir/ir.zi cmd/compiler/check/check_types.zi))
$(eval $(call compiler-port-rules,context_types,$(FRONTEND_SUPPORT_HEADERS),$(FRONTEND_SUPPORT_IMPORTS)))
$(foreach module,$(SUPPORT_PORT_MODULES),\
    $(eval $(call compiler-port-rules,$(module),$(FRONTEND_SUPPORT_HEADERS) $(call compiler-port-ready,context_types),$(FRONTEND_SUPPORT_IMPORTS) cmd/compiler/loader/context_types.zi)))
# The generated source store also includes the standard Vec record header.
$(call compiler-port-object,source_store): $(PROOF_KERNEL_READY)
$(eval $(call compiler-port-rules,frontend_ir,$(FRONTEND_SUPPORT_HEADERS) $(call compiler-port-ready,context_types) $(TYPE_READY) $(ENUM_READY),$(FRONTEND_SUPPORT_IMPORTS) cmd/compiler/loader/context_types.zi cmd/compiler/frontend/type.zi cmd/compiler/frontend/enum.zi))
$(eval $(call compiler-port-rules,law_runtime,$(PARSE_PORT_HEADERS) $(CHECK_PORT_HEADERS),$(PARSE_PORT_IMPORTS) cmd/compiler/check/check_types.zi))
$(eval $(call compiler-port-rules,target_bridge,$(PARSE_PORT_HEADERS) $(CHECK_PORT_HEADERS) $(TYPE_READY),$(PARSE_PORT_IMPORTS) cmd/compiler/check/check_types.zi cmd/compiler/frontend/type.zi))
RUNTIME_SOURCES := $(LIB_SOURCES) $(HOST_EXEC_SOURCES) $(PARSE_PARTS) $(PERSISTENCE_HOST) bootstrap/runtime/zir_zx_wasm_web.c
$(call obj,$(RUNTIME_SOURCES)): $(FRONTEND_SUPPORT_HEADERS) $(call compiler-port-ready,context_types)
$(call obj,bootstrap/runtime/zir_parse.c): $(call compiler-port-ready,context)

# The embedding API (include/ziran_host.h): one module read from two files,
# linked into libziran beside the engine, native and wasm layers it calls.
$(eval $(call compiler-port-rules,host_api,,cmd/compiler/host/host_api_state.zi cmd/compiler/host/host_api_linkage.zi cmd/compiler/host/host_api_modules.zi))

# Inline assembly: one module read from three source files.
$(eval $(call compiler-port-rules,inline_asm,$(IR_READY) $(NATIVE_NAMES_READY),$(GO_PORT_IMPORTS) \
    cmd/compiler/machine/inline_asm_check.zi cmd/compiler/machine/inline_asm_emit.zi))

# Entry linking: one module read from three source files.
$(eval $(call compiler-port-rules,zx_link,$(IR_READY),cmd/compiler/ir/ir.zi cmd/compiler/link/zx_link_prune.zi cmd/compiler/link/zx_link_reach.zi))

PARSE_COMPILER_SOURCES := cmd/compiler/frontend/syntax_parser.zi cmd/compiler/frontend/token.zi cmd/compiler/frontend/expr_ir.zi cmd/compiler/frontend/expression.zi \
    cmd/compiler/frontend/statement.zi cmd/compiler/ir/ir.zi cmd/compiler/host/services.zi cmd/compiler/frontend/scan.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/type.zi
# Authored graph storage lives in the existing condition-parser port. Other
# ports load its private ABI declarations, so bootstrap has no new seed module.
$(call compiler-port-object,parse_condition): $(PARSE_READY) $(EXPRESSION_READY) $(STATEMENT_READY) $(SERVICES_READY) $(SCANNER_READY) $(TYPE_READY)
ifneq ($(BOOTSTRAP),1)
$(call compiler-port-dir,parse_condition)/.generated: cmd/compiler/frontend/parse_authored.zi $(PARSE_COMPILER_SOURCES)
$(foreach module,parse_source parse_declaration frontend_ir zx_link,$(call compiler-port-dir,$(module))/.generated): cmd/compiler/semantic/authored_source.zi
$(call compiler-port-dir,frontend_ir)/.generated: cmd/compiler/semantic/type_identity.zi
endif
SERIAL_IMPORTS := $(PARSE_COMPILER_SOURCES) $(PARSE_PORT_IMPORTS) cmd/compiler/check/check_types.zi cmd/compiler/check/check_generic.zi
SERIAL_HEADERS := $(PARSE_PORT_HEADERS) $(CHECK_PORT_HEADERS) $(call compiler-port-ready,check_generic) $(PARSE_READY) \
    $(EXPRESSION_READY) $(SERVICES_READY) $(SCANNER_READY) $(SOURCE_READY) $(TEXT_READY) $(TYPE_READY) $(PROOF_KERNEL_READY)
PERSISTENCE_FILES_IMPORTS := $(FRONTEND_SUPPORT_IMPORTS) cmd/compiler/loader/context_types.zi cmd/compiler/loader/files.zi
PERSISTENCE_FILES_HEADERS := $(FRONTEND_SUPPORT_HEADERS) $(call compiler-port-ready,context_types) $(call compiler-port-ready,files)
PACKAGE_RESOLVE_IMPORTS := $(PERSISTENCE_FILES_IMPORTS) cmd/compiler/loader/source_store.zi std/vec.zi
PACKAGE_RESOLVE_HEADERS := $(PERSISTENCE_FILES_HEADERS) $(call compiler-port-ready,source_store) $(PROOF_KERNEL_READY)
$(eval $(call compiler-port-rules,zir_serial,$(SERIAL_HEADERS) $(call compiler-port-ready,context_types),$(SERIAL_IMPORTS) $(FRONTEND_SUPPORT_IMPORTS) cmd/compiler/loader/context_types.zi))
$(eval $(call compiler-port-rules,package_resolve,$(PACKAGE_RESOLVE_HEADERS),$(PACKAGE_RESOLVE_IMPORTS)))
$(eval $(call compiler-port-rules,converted_sources,$(IR_READY) $(call compiler-port-ready,check_generic),cmd/compiler/ir/ir.zi cmd/compiler/check/check_generic.zi std/vec.zi))
$(eval $(call compiler-port-rules,load,$(SERIAL_HEADERS) $(call compiler-port-ready,converted_sources) $(PACKAGE_RESOLVE_HEADERS) $(call compiler-port-ready,zir_serial) $(call compiler-port-ready,package_resolve),$(SERIAL_IMPORTS) $(PACKAGE_RESOLVE_IMPORTS) cmd/compiler/ir/ir_serial.zi cmd/compiler/loader/package_resolve.zi cmd/compiler/loader/converted_sources.zi cmd/compiler/ts/typescript_request.zi))
$(eval $(call compiler-port-rules,zx_assets,$(PERSISTENCE_FILES_HEADERS) $(BUNDLE_READY),$(PERSISTENCE_FILES_IMPORTS) cmd/compiler/link/zx_bundle.zi))
$(call obj,$(PERSISTENCE_HOST)): $(SERIAL_HEADERS) $(PACKAGE_RESOLVE_HEADERS) $(BUNDLE_READY) \
    $(foreach module,$(PERSISTENCE_PORT_MODULES),$(call compiler-port-ready,$(module)))

$(eval $(call compiler-port-rules,go_asm_x64,$(IR_READY) $(NATIVE_NAMES_READY),$(GO_PORT_IMPORTS)))
$(eval $(call compiler-port-rules,go_asm,$(IR_READY) $(NATIVE_NAMES_READY) $(call compiler-port-ready,go_asm_x64),$(GO_PORT_IMPORTS) cmd/compiler/go/go_asm_x64.zi))
$(eval $(call compiler-port-rules,go_backend,$(IR_READY) $(NATIVE_NAMES_READY) $(call compiler-port-ready,go_asm) $(call compiler-port-ready,go_asm_x64),$(GO_PORT_IMPORTS) cmd/compiler/go/go_asm.zi cmd/compiler/go/go_asm_x64.zi))

ifneq ($(BOOTSTRAP),1)
$(BODY_C)/.generated: cmd/compiler/ir/portable_body.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi cmd/compiler/host/services.zi cmd/compiler/frontend/type.zi $(BOOTSTRAP_BIN)
	$(BOOTSTRAP_BIN) --no-main --root cmd/compiler/ir --module-path std \
	    -o $(BODY_C) cmd/compiler/ir/portable_body.zi
	touch $@

$(SCALAR_C)/.generated: cmd/compiler/ir/scalar.zi cmd/compiler/ir/ir.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/ir \
	    -o $(SCALAR_C) cmd/compiler/ir/scalar.zi
	touch $@

$(C_EMIT_C)/.generated: cmd/compiler/c/c_emit.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi cmd/compiler/ir/scalar.zi cmd/compiler/host/services.zi cmd/compiler/frontend/type.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_C) cmd/compiler/c/c_emit.zi
	touch $@

$(C_EMIT_VALUE_C)/.generated: cmd/compiler/c/c_emit_value.zi cmd/compiler/c/c_emit.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_VALUE_C) cmd/compiler/c/c_emit_value.zi
	touch $@

$(C_EMIT_STATEMENT_C)/.generated: cmd/compiler/c/c_emit_statement.zi cmd/compiler/c/c_emit_value.zi cmd/compiler/c/c_emit.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_STATEMENT_C) cmd/compiler/c/c_emit_statement.zi
	touch $@

$(C_EMIT_CALL_C)/.generated: cmd/compiler/c/c_emit_call.zi cmd/compiler/c/c_emit_value.zi cmd/compiler/c/c_emit.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_CALL_C) cmd/compiler/c/c_emit_call.zi
	touch $@

$(C_EMIT_EXPR_C)/.generated: cmd/compiler/c/c_emit_expr.zi cmd/compiler/c/c_emit_value.zi cmd/compiler/c/c_emit.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_EXPR_C) cmd/compiler/c/c_emit_expr.zi
	touch $@

$(SIMD_METADATA_C)/.generated: cmd/compiler/machine/simd_metadata.zi cmd/compiler/ir/ir.zi cmd/compiler/ir/scalar.zi cmd/compiler/host/runtime_emit.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/machine --module-path std \
	    -o $(SIMD_METADATA_C) cmd/compiler/machine/simd_metadata.zi
	touch $@

$(C_EMIT_SIMD_C)/.generated: cmd/compiler/c/c_emit_simd.zi cmd/compiler/machine/simd_metadata.zi cmd/compiler/c/c_emit_value.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(foreach module,$(RANGE_MODULES),$(call compiler-source,$(module))) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_EMIT_SIMD_C) cmd/compiler/c/c_emit_simd.zi
	touch $@

$(GO_SIMD_C)/.generated: cmd/compiler/go/go_simd.zi cmd/compiler/machine/simd_metadata.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/go --module-path std \
	    -o $(GO_SIMD_C) cmd/compiler/go/go_simd.zi
	touch $@

$(C_BACKEND_C)/.generated: cmd/compiler/c/c_backend.zi cmd/compiler/frontend/parse_types.zi cmd/compiler/ir/ir.zi cmd/compiler/support/native_names.zi cmd/compiler/c/c_emit.zi cmd/compiler/c/c_emit_value.zi cmd/compiler/c/c_emit_call.zi cmd/compiler/machine/simd_metadata.zi cmd/compiler/host/runtime_emit.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/c --module-path std \
	    -o $(C_BACKEND_C) cmd/compiler/c/c_backend.zi
	touch $@

$(SCANNER_C)/.generated: cmd/compiler/frontend/scan.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(SCANNER_C) cmd/compiler/frontend/scan.zi
	touch $@

$(TEXT_C)/.generated: cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/support \
	    -o $(TEXT_C) cmd/compiler/support/source_text.zi
	touch $@

$(SOURCE_C)/.generated: cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(SOURCE_C) cmd/compiler/frontend/source.zi
	touch $@

$(DECLARATION_C)/.generated: cmd/compiler/frontend/declaration.zi cmd/compiler/support/source_text.zi cmd/compiler/frontend/source.zi cmd/compiler/frontend/scan.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(DECLARATION_C) cmd/compiler/frontend/declaration.zi
	touch $@

$(ENUM_C)/.generated: cmd/compiler/frontend/enum.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(ENUM_C) cmd/compiler/frontend/enum.zi
	touch $@

$(TYPE_C)/.generated: cmd/compiler/frontend/type.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(TYPE_C) cmd/compiler/frontend/type.zi
	touch $@

$(EXPRESSION_C)/.generated: cmd/compiler/frontend/expression.zi cmd/compiler/frontend/scan.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(EXPRESSION_C) cmd/compiler/frontend/expression.zi
	touch $@

$(PARSE_C)/.generated: $(PARSE_COMPILER_SOURCES) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(PARSE_C) cmd/compiler/frontend/syntax_parser.zi
	touch $@

$(STATEMENT_C)/.generated: cmd/compiler/frontend/statement.zi cmd/compiler/frontend/scan.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/frontend \
	    -o $(STATEMENT_C) cmd/compiler/frontend/statement.zi
	touch $@

$(PROOF_KERNEL_C)/.generated: cmd/compiler/laws/proof_kernel.zi std/vec.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/laws \
	    -o $(PROOF_KERNEL_C) cmd/compiler/laws/proof_kernel.zi
	touch $@

$(PROOF_C)/.generated: cmd/compiler/laws/proof.zi cmd/compiler/ir/ir.zi cmd/compiler/host/services.zi cmd/compiler/laws/proof_kernel.zi cmd/compiler/frontend/source.zi cmd/compiler/support/source_text.zi std/vec.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/laws \
	    -o $(PROOF_C) cmd/compiler/laws/proof.zi
	touch $@

$(ENGINE_C)/.generated: cmd/compiler/runtime/runtime.zi cmd/compiler/runtime/exec_link.zi cmd/compiler/runtime/exec_debug.zi cmd/compiler/runtime/exec.zi cmd/compiler/opt/opt.zi cmd/compiler/opt/opt_ssa.zi cmd/compiler/opt/opt_rotate.zi cmd/compiler/opt/opt_loop.zi cmd/compiler/opt/opt_licm.zi cmd/compiler/opt/opt_induction.zi cmd/compiler/opt/opt_layout.zi cmd/compiler/opt/opt_inline.zi cmd/compiler/opt/opt_specialize.zi cmd/compiler/opt/opt_thread.zi cmd/compiler/opt/opt_accumulate.zi cmd/compiler/opt/opt_dom.zi cmd/compiler/learning/learning.zi cmd/compiler/learning/learning_policy.zi cmd/compiler/learning/learning_table.zi \
    cmd/compiler/runtime/exec_serial.zi cmd/compiler/ir/lowered_verify.zi cmd/compiler/ir/lowered_proven.zi cmd/compiler/laws/proof_kernel.zi cmd/compiler/ir/lowered_ir.zi \
    cmd/compiler/link/zx_bundle.zi std/math.zi std/finite.zi std/text_buffer.zi std/number_text.zi cmd/compiler/ir/lir_regions.zi $(wildcard cmd/compiler/wasm/*.zi) $(wildcard cmd/compiler/runtime/zx_exec*.zi) $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --prune-stale --root cmd/compiler/runtime \
	    --define ZIRAN_EXEC_NATIVE_PLAN_INDEXES --define ZIRAN_EXEC_PACKED_INSTRUCTIONS \
	    -o $(ENGINE_C) cmd/compiler/runtime/runtime.zi cmd/compiler/runtime/zx_exec.zi
	touch $@

$(addprefix $(ENGINE_C)/,$(addsuffix .c,$(ENGINE_MODULES) zx_exec)): $(ENGINE_C)/.generated
	@test -f $@

# Regeneration preserves generated C and header mtimes when their bytes match.
# Preserve the renaming header too, and let the C dependency files identify
# which engine objects actually changed.
$(ENGINE_NAMES): $(ENGINE_C)/.generated scripts/engine-names.sh
	@set -e; sh scripts/engine-names.sh $(ENGINE_C) $(ENGINE_MODULES) > $@.tmp; \
	if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

$(BUILD_DIR)/obj/engine/%.o: $(ENGINE_C)/%.c Makefile $(ENGINE_NAMES) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -fno-math-errno -fvisibility=hidden -iquote $(ENGINE_C) -include $(ENGINE_NAMES) \
	    -DZIRAN_ENGINE_SOURCE_$* -c -o $@ $(ENGINE_C)/$*.c

# The facade reaches the engine under its private names; its own C entry
# points, outside ENGINE_MODULES, keep theirs.
$(BUILD_DIR)/obj/compiler-zx-exec.o: $(ENGINE_C)/zx_exec.c Makefile $(ENGINE_NAMES) $(BUILD_DIR)/.compiler-flags
	@mkdir -p $(dir $@)
	$(NICE) $(CC) $(CFLAGS) $(FRAMEFLAGS) $(DEPFLAGS) -iquote $(ENGINE_C) -include $(ENGINE_NAMES) \
	    -c -o $@ $(ENGINE_C)/zx_exec.c


$(BUNDLE_C)/.generated: cmd/compiler/link/zx_bundle.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/link \
	    -o $(BUNDLE_C) cmd/compiler/link/zx_bundle.zi
	touch $@

$(IR_C)/.generated: cmd/compiler/ir/ir.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/ir \
	    -o $(IR_C) cmd/compiler/ir/ir.zi
	touch $@

$(LAW_C)/.generated: cmd/compiler/laws/law.zi cmd/compiler/ir/ir.zi cmd/compiler/host/services.zi cmd/compiler/support/source_text.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/laws \
	    -o $(LAW_C) cmd/compiler/laws/law.zi
	touch $@

$(SERVICES_C)/.generated: cmd/compiler/host/services.zi cmd/compiler/ir/ir.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/host \
	    -o $(SERVICES_C) cmd/compiler/host/services.zi
	touch $@

$(LINK_C)/.generated: cmd/compiler/link/program_link.zi cmd/compiler/host/services.zi cmd/compiler/ir/ir.zi cmd/compiler/frontend/scan.zi cmd/compiler/support/source_text.zi std/vec.zi $(BOOTSTRAP_BIN)
	env -u DISPLAY -u WAYLAND_DISPLAY $(BOOTSTRAP_BIN) --no-main --root cmd/compiler/link \
	    -o $(LINK_C) cmd/compiler/link/program_link.zi
	touch $@

.PHONY: check-zi2ts
check-zi2ts: $(BIN_DIR)/zi2ts $(BIN_DIR)/ziran $(BIN_DIR)/zi2zir
	$(if $(strip $(TSGO)),,$(error Set TSGO to the private tsgo executable))
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/ziran run --target=c --root tests \
	    --module-path std --entry zx_lowered_parity_cases:main \
	    tests/zx_lowered_parity_cases.zi -- $(BIN_DIR)/ziran $(BUILD_DIR)/zi2ts-check $(abspath $(TSGO))

.PHONY: check-zi2ts-pair
check-zi2ts-pair: $(BIN_DIR)/zi2ts $(BIN_DIR)/zi2zx $(BIN_DIR)/ziran $(BIN_DIR)/zi2zir
	$(if $(and $(strip $(TSGO)),$(strip $(TS2ZI))),,$(error Set TSGO and TS2ZI to the private converter executables))
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/ziran run --target=c --root tests \
	    --module-path std --entry zx_lowered_parity_cases:main \
	    tests/zx_lowered_parity_cases.zi -- $(BIN_DIR)/ziran $(BUILD_DIR)/zi2ts-check $(abspath $(TSGO)) $(abspath $(TS2ZI))

.PHONY: check-bootstrap update-bootstrap
# bootstrap/manifest.txt lists every generated compiler root in dependency
# order. The fixed-point script regenerates them, compares the checked-in
# seeds, builds the next compiler and proves it reproduces the same C.
# BOOTSTRAP_ONLY gates named roots while another lane's seed is stale;
# update-bootstrap also requires its own full make check before publishing.
BOOTSTRAP_FIXED_POINT := python3 scripts/bootstrap_fixed_point.py
check-bootstrap: $(BIN_DIR)/zi2c
	$(BOOTSTRAP_FIXED_POINT) check --zi2c $(BIN_DIR)/zi2c \
	    --scratch $(BUILD_DIR)/bootstrap-fixed --jobs $(JOBS) \
	    --runtime bootstrap/runtime \
	    $(if $(BOOTSTRAP_ONLY),--only $(BOOTSTRAP_ONLY))

update-bootstrap: $(BIN_DIR)/zi2c
	$(BOOTSTRAP_FIXED_POINT) update --zi2c $(BIN_DIR)/zi2c \
	    --scratch $(BUILD_DIR)/bootstrap-fixed --jobs $(JOBS) \
	    --runtime bootstrap/runtime \
	    --check-command '$(MAKE) check'

endif

$(BIN_DIR)/bundle-link-test: $(call obj,tests/bundle_link_test.c) $(FRONTEND_OBJECTS) $(BUNDLE_OBJECT) | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(CFLAGS) -o "$$linked_bin" $^ $(RUNTIME_LIBS))

$(BIN_DIR)/host-capability-test: tests/host_capability_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -Ibootstrap/runtime -o "$$linked_bin" tests/host_capability_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/record-host-test: tests/record_host_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/record_host_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/record-fields-by-name-test: tests/record_fields_by_name_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/record_fields_by_name_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/array-host-test: tests/host_array_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/host_array_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/startup-graph-test: tests/startup_graph_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -Ibootstrap/runtime -I$(IR_C) -I$(NATIVE_NAMES_C) -o "$$linked_bin" tests/startup_graph_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/process-host-test: tests/process_host_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/process_host_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/slice-host-test: tests/host_slice_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/host_slice_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/native-wx-test: tests/native_wx_test.c bootstrap/runtime/zir_native_memory.h $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Ibootstrap/runtime -o "$$linked_bin" tests/native_wx_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

$(BIN_DIR)/native-load-test: tests/native_load_test.c $(BUILD_DIR)/libziran.a | $(BIN_DIR)
	$(call atomic-executable,$@,$(CC) $(SANITIZE_FLAGS) $(TEST_LINK_FLAGS) -D_GNU_SOURCE -std=c11 -Iinclude -o "$$linked_bin" tests/native_load_test.c $(BUILD_DIR)/libziran.a $(RUNTIME_LIBS))

CHECK_RUNNER_SOURCES := tests/run_check.zi tests/check_support.zi tests/check_plan.zi \
    tests/check_go.zi tests/check_cache.zi tests/check_runner_test.zi
CHECK_RUNNER_C := $(BUILD_DIR)/check-runner-c
check_quote = '$(subst ','"'"',$(1))'

$(BIN_DIR)/check-runner: $(CHECK_RUNNER_SOURCES) $(wildcard std/*.zi) $(BIN_DIR)/zi2c | $(BIN_DIR)
	$(BIN_DIR)/zi2c --entry run_check:main $(ZIRAN_DEFINES) --root tests --module-path std \
	    -o $(CHECK_RUNNER_C) tests/run_check.zi
	$(call atomic-executable,$@,$(NICE) $(CC) $(CFLAGS) $(SANITIZE_FLAGS) -I$(CHECK_RUNNER_C) -o "$$linked_bin" $(CHECK_RUNNER_C)/*.c -lm)

check: all $(BIN_DIR)/tsgo $(BIN_DIR)/go2zi $(C_SOURCE_CONVERTER_TARGETS) $(BIN_DIR)/check-runner $(BIN_DIR)/bundle-link-test $(BIN_DIR)/host-capability-test $(BIN_DIR)/record-host-test $(BIN_DIR)/record-fields-by-name-test $(BIN_DIR)/array-host-test $(BIN_DIR)/slice-host-test $(BIN_DIR)/process-host-test $(BIN_DIR)/startup-graph-test $(BIN_DIR)/native-wx-test $(BIN_DIR)/native-load-test
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/startup-graph-test
	env VM_CFLAGS="$(VM_CFLAGS) $(TEST_LINK_FLAGS) -I$(abspath $(IR_C))" \
	    $(BIN_DIR)/check-runner --bin-dir $(BIN_DIR) $(if $(CHECK_JOBS),--jobs $(CHECK_JOBS)) \
	    $(if $(CHECK_FILTER),--filter $(call check_quote,$(CHECK_FILTER)))

zx-wasm-test: all
	env -u DISPLAY -u WAYLAND_DISPLAY tests/zx_wasm.sh $(BIN_DIR)/ziran

# Optional decoder for std/audio_mp3; no SDL or other UI dependency.
.PHONY: audio-mp3
audio-mp3:
	$(CMAKE) -S std/native -B $(BUILD_DIR)/audio/native -DCMAKE_C_COMPILER=$(CC) -DZIRAN_AUDIO_OFFLINE=OFF
	$(CMAKE) --build $(BUILD_DIR)/audio/native --target ziran_mp3

# Native ZX on an Android device: ANDROID_ARCH is aarch64 or armv7.
# android-build cross-builds libziran.a and zi2zx with the NDK for
# ANDROID_API; the compilers that run during that build are this host's.
# android-parity runs the parity bundles on ANDROID_SERIAL, on
# its engine and natively, against this host's engine and writes
# ANDROID_PARITY_RECEIPT. ANDROID_ADB_HOST is the ssh destination whose adb
# reaches the device, or empty for this host's adb.
ANDROID_NDK ?= $(ANDROID_NDK_HOME)
ANDROID_ARCH ?= aarch64
ANDROID_API ?= 33
ANDROID_SERIAL ?=
ANDROID_ADB_HOST ?=
ANDROID_BUILD_DIR ?= $(BUILD_DIR)/android-$(ANDROID_ARCH)
ANDROID_PARITY_RECEIPT ?= $(BUILD_DIR)/android-parity.json
ANDROID_TOOLCHAIN = $(ANDROID_NDK)/toolchains/llvm/prebuilt/linux-x86_64/bin
ANDROID_TRIPLE_aarch64 = aarch64-linux-android
ANDROID_TRIPLE_armv7 = armv7a-linux-androideabi
ANDROID_DEFINE_aarch64 = __aarch64__
ANDROID_DEFINE_armv7 = __arm__
ANDROID_CPU_aarch64 = --target-cpu arm64
ANDROID_CPU_armv7 = --target-cpu armv7
ANDROID_OUT = $(abspath $(ANDROID_BUILD_DIR))
# Real-device streaming PCM test, separate from native ZX parity.
.PHONY: audio-android-test
audio-android-test: $(BIN_DIR)/ziran
	@test -n "$(ANDROID_SERIAL)" || { echo 'set ANDROID_SERIAL' >&2; exit 1; }
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/ziran run --target=c --root tests tests/audio_android_cases.zi -- \
	    $(abspath $(BIN_DIR)/ziran) $(BUILD_DIR)/audio/android-test '$(ANDROID_NDK)' '$(ANDROID_SERIAL)'

.PHONY: android-build android-parity
android-build: $(BIN_DIR)/zi2c
	@test -n "$(ANDROID_NDK)" || { echo 'set ANDROID_NDK or ANDROID_NDK_HOME' >&2; exit 1; }
	@test -n "$(ANDROID_TRIPLE_$(ANDROID_ARCH))" || { echo 'ANDROID_ARCH is aarch64 or armv7' >&2; exit 1; }
	$(MAKE) BUILD_DIR=$(ANDROID_OUT) CC=$(ANDROID_TOOLCHAIN)/$(ANDROID_TRIPLE_$(ANDROID_ARCH))$(ANDROID_API)-clang \
	    AR=$(ANDROID_TOOLCHAIN)/llvm-ar OBJCOPY=$(ANDROID_TOOLCHAIN)/llvm-objcopy \
	    ZIRAN_DEFINES='--define __ANDROID__ --define $(ANDROID_DEFINE_$(ANDROID_ARCH)) --target-os android $(ANDROID_CPU_$(ANDROID_ARCH))' \
	    GEN_ZI2C=$(abspath $(BIN_DIR)/zi2c) $(ANDROID_OUT)/libziran.a $(ANDROID_OUT)/bin/zi2zx

android-parity: $(BIN_DIR)/ziran $(BIN_DIR)/zi2zx android-build
	@test -n "$(ANDROID_SERIAL)" || { echo 'set ANDROID_SERIAL' >&2; exit 1; }
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/ziran run --target=c --root tests tests/zx_android_parity_cases.zi -- \
	    $(abspath $(BIN_DIR)/ziran) '' $(ANDROID_OUT)/bin '$(ANDROID_SERIAL)' '$(ANDROID_ADB_HOST)' $(ANDROID_PARITY_RECEIPT)

# Address and undefined-behavior sanitizers over the whole toolchain and
# test suite. It also checks every kept type/procedure lookup against a fresh one
# (ZIRAN_VERIFY_SYMBOL_LOOKUPS), so a change that forgets SymbolLookupsChanged
# fails here. Instrumentation grows stack frames past the frame limit, so
# the limit is off for this build. The compiler frees little on exit by
# design, so leak reports are off. Tests that link libziran.a add
# VM_CFLAGS to their compile.
SANITIZE_DIR ?= build/sanitize
SANITIZE_OPTIONS = -g -fsanitize=address,undefined \
    -fno-sanitize-recover=undefined -fno-omit-frame-pointer
SANITIZE_ENV = ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 \
    ZIRAN_VERIFY_SYMBOL_LOOKUPS=1 VM_CFLAGS="$(SANITIZE_OPTIONS)"
SANITIZE_MAKE = $(MAKE) --no-print-directory BUILD_DIR=$(SANITIZE_DIR) \
    FRAMEFLAGS= CFLAGS=-O1 SANITIZE_FLAGS="$(SANITIZE_OPTIONS)"
sanitize:
	+$(SANITIZE_ENV) $(SANITIZE_MAKE) check

# Mutates example and standard-library sources and feeds them to the
# sanitized compiler; new crashes land in $(SANITIZE_DIR)/fuzz.
FUZZ_SECONDS ?= 60
fuzz:
	+$(SANITIZE_MAKE) $(SANITIZE_DIR)/bin/zi2zir
	$(SANITIZE_ENV) python3 scripts/fuzz.py --compiler $(SANITIZE_DIR)/bin/zi2zir \
	    --seconds $(FUZZ_SECONDS) --out $(SANITIZE_DIR)/fuzz

curl-http-test: $(BIN_DIR)/ziran $(BIN_DIR)/zi2c
	$(BIN_DIR)/ziran run --target=c --root tests tests/net_http_curl_cases.zi -- $(BIN_DIR)/zi2c

.PHONY: gzip-test
gzip-test: $(BIN_DIR)/ziran $(BIN_DIR)/zi2c
	$(BIN_DIR)/ziran run --target=c --root tests tests/gzip_cases.zi -- $(BIN_DIR)/zi2c

clean:
	rm -rf $(BUILD_DIR)

include assembly.mk

# Explicit MinGW/Wine gate; window setup is confined to private Xvfb.
.PHONY: audio-windows-test
audio-windows-test: all
	env -u DISPLAY -u WAYLAND_DISPLAY $(BIN_DIR)/ziran run --target=c --root tests tests/audio_windows_cases.zi -- $(abspath $(BIN_DIR)/ziran) $(abspath $(BUILD_DIR)/audio/windows)

# Headless consumers can reuse both core native codec archives. Only
# audio-sources fetches the pinned sources; the archives build offline before
# any check runs.
AUDIO_NATIVE := $(BUILD_DIR)/audio/native
.PHONY: audio-sources audio-codecs
audio-sources: $(AUDIO_NATIVE)/.sources
audio-codecs: $(AUDIO_NATIVE)/.codecs
$(AUDIO_NATIVE)/.sources: std/native/CMakeLists.txt std/native/AudioCodecs.cmake
	$(CMAKE) -S std/native -B $(AUDIO_NATIVE) -DCMAKE_C_COMPILER=$(CC) -DZIRAN_AUDIO_VORBIS=ON -DZIRAN_AUDIO_OFFLINE=OFF
	touch $@
$(AUDIO_NATIVE)/.codecs: $(AUDIO_NATIVE)/.sources std/native/ziran_mp3.c
	$(CMAKE) -S std/native -B $(AUDIO_NATIVE) -DCMAKE_C_COMPILER=$(CC) -DZIRAN_AUDIO_VORBIS=ON -DZIRAN_AUDIO_OFFLINE=ON
	$(CMAKE) --build $(AUDIO_NATIVE) --target ziran_mp3 vorbisfile
	touch $@
check: $(AUDIO_NATIVE)/.codecs
