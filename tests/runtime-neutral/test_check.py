#!/usr/bin/env python3
"""Positive/negative checks of the policy gate, including real archive imports."""

from collections import Counter
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location("runtime_policy", Path(__file__).with_name("check.py"))
POLICY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(POLICY)


class PolicyGateTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="ziran-policy-test-")
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)

    def source(self, path, text):
        full = self.root / path
        full.parent.mkdir(parents=True, exist_ok=True)
        full.write_text(text)
        return full

    def scan(self, inputs=None):
        return POLICY.inspect_sources(self.root, inputs or {})[0]

    def test_every_operation_needs_one_verdict(self):
        self.source("src/zx/builtin_ids.h", "enum { ZX_BUILTIN_FLOOR, /* ZX_BUILTIN_GONE */ ZX_BUILTIN_COUNT };\n")
        self.source("src/zx/methods.h", "enum { CORE_KIND = 64, CORE_TEXT_TRIM };\n")
        self.source("src/zx/instructions.def", "ZX_INSTRUCTION(MOVE, 6, 2, x)\nZX_INSTRUCTION(\n    GET, 22, 3, x)\n")
        table = "[builtin]\nneutral | r | FLOOR\n[method]\nshared | r | TEXT_TRIM\n[instruction]\nneutral | r | MOVE\n"

        def verdicts(text):
            self.source(str(POLICY.OPERATIONS), text)
            return POLICY.operation_verdicts(self.root)

        counts = verdicts(table + "one | r | GET\n")
        self.assertEqual(counts["instruction"], Counter(neutral=1, one=1))
        self.assertEqual(counts["builtin"], Counter(neutral=1))
        for text, message in ((table, "GET has no verdict"),
                              (table + "one | r | GET SET\n", "SET is no operation"),
                              (table + "one | r | GET MOVE\n", "MOVE has two verdicts"),
                              (table + "maybe | r | GET\n", "known verdict"),
                              (table + "one || GET\n", "a reason")):
            with self.assertRaisesRegex(ValueError, message):
                verdicts(text)

    def test_neutral_arithmetic_and_host_syntax_are_allowed(self):
        self.source("src/zx/scalar.h", "double add(double a, double b) { return a + b; }\n")
        self.source("src/platform/web/scalar.ts", "export function add(a: number, b: number) { return a + b; }\nconst storage = new Map();\nconst kind = typeof storage;\n")
        self.source("src/platform/web/call.ts", "function call(fn: Function, receiver: unknown, args: unknown[]) { return Reflect.apply(fn, receiver, args); }\n")
        self.source("src/platform/web/hex.ts", "function hex(byte: number) { return byte.toString(16).padStart(2, '0'); }\n")
        self.assertEqual(self.scan(), Counter())
        self.assertTrue(POLICY.result(self.scan(), Counter(), True)[0])

    def test_provider_and_numeric_boundaries(self):
        paths = {"src/ui/layout/rules.c", "src/platform/android/reader.h", "src/numeric_text.h"}
        for path in paths:
            self.source(path, 'const char *key = "__proto__";\n')
        self.source("src/ui/tests/example.c", 'const char *key = "__proto__";\n')
        self.source("src/platform/.git/hooks/example.py", 'print("fixture")\n')
        hits, _, _ = POLICY.inspect_sources(self.root, {}, providers=True)
        self.assertEqual({key[1] for key in hits}, paths)
        linked = self.scan({"ZX_PORTABLE": ["src/platform/android/reader.h"]})
        self.assertEqual({key[1] for key in linked}, paths - {"src/ui/layout/rules.c"})

    def test_comments_do_not_create_debt_but_literals_do(self):
        self.source("src/zx/test.c", '// Python attribution only\n/* lua compatible input supplied by caller */\nconst char *policy = "None";\n')
        hits = self.scan()
        self.assertEqual({key[0] for key in hits}, {"language-spelling"})

    def test_baseline_is_incomplete_and_new_statement_is_rejected(self):
        path = self.source("src/zx/guard.h", 'const char *text = "True";\n')
        before = self.scan()
        self.assertTrue(POLICY.result(before, before, False)[0])
        self.assertFalse(POLICY.result(before, before, True)[0])
        path.write_text('const char *text = "False";\n')
        self.assertFalse(POLICY.result(self.scan(), before, False)[0])
        path.unlink()
        self.assertFalse(POLICY.result(self.scan(), before, False)[0])
        trimmed = before & self.scan()
        self.assertTrue(POLICY.result(self.scan(), trimmed, True)[0])
        path.write_text('const char *text = "True";\n')
        self.assertFalse(POLICY.result(self.scan(), trimmed, False)[0])

    def test_service_flags_are_booleans(self):
        path = self.source("service.json", '{"prepare": "prepare", "ui": true, "html": true}')
        manifest = POLICY.manifest
        self.assertEqual(manifest.service_referenced_files(self.root, path, None, "sample"), [path])
        path.write_text('{"prepare": "prepare", "html": "yes"}')
        with self.assertRaises(manifest.PackageError):
            manifest.service_referenced_files(self.root, path, None, "sample")

    def test_linked_header_counted_once_under_sdk_path(self):
        self.source("src/zx/entry.c", '#include "wire.h"\n')
        header = self.source("spec/schema/wire.h", 'const char *text = "True";\n')
        (self.root / "src/zx/wire.h").symlink_to(header)
        hits = self.scan({"dependencies": ["spec/schema/wire.h"]})
        self.assertEqual(sum(hits.values()), 1)
        self.assertEqual(next(iter(hits))[1], "src/zx/wire.h")
        self.assertFalse(POLICY.result(hits, hits, True)[0])

    def test_linked_runtime_inputs_keep_logical_paths(self):
        self.source("src/zx/entry.c", '#include "instructions.def"\n#include "../numeric_text.h"\n')
        logical = ["src/zx/instructions.def", "src/numeric_text.h", "src/zx/value.c"]
        for path in logical:
            target = self.source("zx-runtime/" + path, 'const char *text = "True";\n')
            (self.root / path).symlink_to(target)
        hits = self.scan({"dependencies": logical + ["zx-runtime/" + p for p in logical]})
        self.assertEqual(sum(hits.values()), len(logical))
        self.assertEqual({key[1] for key in hits}, set(logical))

    def test_transitive_language_header_and_build_input(self):
        self.source("src/zx/entry.c", '#include "../shared.h"\n')
        self.source("src/shared.h", '#include "compiler/private.h"\n')
        self.source("src/compiler/private.h", "void python_coerce(void);\n")
        hits = self.scan()
        self.assertIn("runtime-language-import", {key[0] for key in hits})
        self.assertIn("frontend-identity", {key[0] for key in hits})
        self.source("src/zx/lua.c", "void lua_call(void);\n")
        hits = self.scan({"ZX_CORE": ["src/zx/lua.c"]})
        self.assertIn("build-language-input", {key[0] for key in hits})

    def test_instruction_backend_and_web_policies_are_checked(self):
        self.source("src/zx/instructions.def", "ZX_INSTRUCTION(BINARY, 1)\n")
        self.source("src/compiler/codegen/native/native_emit.h", "if (frontend_language == LANG_JAVA) emit_call();\n")
        self.source("src/platform/web/engine.ts", "const dispatch = Reflect.get;\n")
        self.source("src/platform/web/conversion.ts", "return Reflect.apply(value.toString, value, []);\n")
        self.source("src/platform/web/math.ts", "const dispatch = { 9: Math.sqrt };\n")
        rules = {key[0] for key in self.scan()}
        self.assertTrue({"compatibility-selector", "frontend-dispatch", "prototype-policy", "web-math-dispatch"} <= rules)

    def test_names_of_operations_are_not_rules(self):
        self.source("src/zx/instructions.def", "ZX_INSTRUCTION(UNARY, 1)\nZX_INSTRUCTION(BUILTIN, 2)\n")
        self.source("src/zx/format.ts", "const known = op === OP.BUILTIN || op === OP.UNARY;\n")
        self.assertEqual(self.scan(), Counter())
        self.source("src/zx/format.ts", "const retired = op === OP.BINARY;\n")
        self.assertEqual({key[0] for key in self.scan()}, {"compatibility-selector"})

    def test_reviewed_operation_counts_again_when_it_converts(self):
        plain = "uint32_t zx_to_uint32(double v) {\n  return isfinite(v) ? (uint32_t)fmod(v, 0x1p32) : 0;\n}\n"
        self.source("src/zx/i32.h", plain)
        self.source("src/zx/use.c", "uint32_t bits = zx_to_uint32(number);\n")
        self.assertEqual(self.scan(), Counter())
        self.source("src/zx/i32.h", plain.replace("isfinite(v)", "zx_get(r, v, name).number"))
        self.assertEqual({key[1] for key in self.scan()}, {"src/zx/i32.h", "src/zx/use.c"})
        # Without the reviewed definition there is nothing to trust.
        (self.root / "src/zx/i32.h").unlink()
        self.assertEqual({key[1] for key in self.scan()}, {"src/zx/use.c"})

    def test_reviewed_operation_depends_on_those_it_calls(self):
        self.source("src/zx/heap.h", "ZxValue zx_eval_binary(ZxValue a) {\n  return zx_binary_plain(a);\n}\n")
        value = "ZxValue zx_binary_plain(ZxValue a) {\n  return zx_number(a.number);\n}\nZxValue zx_binary(ZxValue a) {\n  return zx_eval_binary(a);\n}\n"
        self.source("src/zx/value.c", value)
        self.assertIn("zx_binary", POLICY.reviewed_operations(self.root))
        self.source("src/zx/value.c", value.replace("zx_number(", "zx_call("))
        self.assertEqual(POLICY.reviewed_operations(self.root), set())

    def test_parent_link_of_a_list_is_storage(self):
        self.source("src/zx/array.h", "if (list->array_prototype) return 0;\n")
        self.assertEqual(self.scan(), Counter())
        self.source("src/zx/array.h", "list->array_prototype = object_prototype(r, list).heap;\n")
        self.assertEqual({key[0] for key in self.scan()}, {"object-policy"})

    def test_truth_of_untyped_values_is_a_rule(self):
        self.source("src/zx/value.c", "int zx_truth(ZxValue v) {\n  return v.number != 0;\n}\n")
        self.source("src/zx/runtime.h", "int zx_truth(ZxValue);\n")
        self.source("src/zx/ui.c", "if (zx_truth(flag)) draw();\n")
        self.assertEqual([key[:2] for key in self.scan()], [("conversion-policy", "src/zx/value.c")])

    def test_language_functions_count_while_the_runner_has_them(self):
        self.source("src/zx/builtin_ids.h", "enum {\n ZX_BUILTIN_MAP = 105,\n ZX_BUILTIN_SYMBOL,\n ZX_BUILTIN_SQRT\n};\n")
        use = self.source("src/zx/value.c", "case ZX_BUILTIN_MAP: case ZX_BUILTIN_SYMBOL_FOR_NOW: case ZX_BUILTIN_SQRT:;\n")
        hits = self.scan()
        self.assertEqual(sum(count for key, count in hits.items() if key[0] == "language-function"), 1)
        self.assertFalse(POLICY.result(hits, Counter(), False)[0])
        use.write_text("case ZX_BUILTIN_SQRT:;\n")
        self.assertEqual(self.scan(), Counter())

    def test_retired_guards_are_observable(self):
        for name in ("TRUTH", "MAP_GET_DEFAULT", "APPEND", "STORE", "SUM", "MIN", "MAX", "INT", "FLOAT", "ABS", "MEMBER", "POSITIONAL", "LENGTH", "RANGE_LIST", "RANGE_SUM", "TEXT", "TEXT_CHAIN"):
            with self.subTest(name=name):
                self.source("src/zx/guard.h", f"case ZX_GUARD_{name}: break;\n")
                self.source("src/platform/web/runtime.ts", f"case GUARD.{name}: break;\n")
                hits = self.scan()
                self.assertEqual(sum(hits.values()), 2)
                self.assertEqual({key[0] for key in hits}, {"compatibility-selector"})
                self.assertFalse(POLICY.result(hits, Counter(), False)[0])

    def test_retired_value_tags_and_builtins_cannot_return(self):
        self.source("src/zx/runtime.h", "enum Type { ZX_TABLE };\n")
        ids = "TABLE_NEW TABLE_GET TABLE_SET TABLE_LENGTH TABLE_META TABLE_SET_META " \
              "VALUE_META VALUE_SET_META IS_PACK MAKE_PACK AS_BYTES AS_LITERAL_BYTES " \
              "AS_TEXT TAIL_REQUEST TABLE_ENTRY FUNCTION_FIELD SEQUENCE_LENGTH"
        self.source("src/zx/builtin_ids.h", "".join(f" ZX_BUILTIN_{name},\n" for name in ids.split()))
        hits = self.scan()
        self.assertEqual(sum(hits.values()), 18)
        self.assertEqual({key[0] for key in hits}, {"retired-lua-abi"})
        self.assertFalse(POLICY.result(hits, hits, False)[0])

    def test_retired_c99_declarations_and_selection_are_scoped(self):
        self.source("src/compiler/frontends/c99/include/ziran_value.h",
                    "zx_value __zxv_pack(zx_value);\n#define zxv_as_literal_bytes __zxv_as_literal_bytes\n")
        self.source("src/compiler/frontends/c99/lower.c",
                    '/* ZX_TABLE */ const char *s = "None";\nreturn ZX_BUILTIN_TABLE_GET;\n')
        self.source("modules/lua/storage.h", "#define zxv_table_get lua_table_get\n")
        self.source("src/zx/values.h", "ZX_TABLE_SIZE, ZX_BUILTIN_BYTES_OF, ZX_BUILTIN_LENGTH_OF, ZX_BUILTIN_SAME_VALUE\n")
        hits = self.scan()
        self.assertEqual(sum(hits.values()), 3)
        self.assertEqual({key[0] for key in hits}, {"retired-lua-abi"})
        self.assertEqual({key[1] for key in hits}, set(POLICY.C_VALUE_API))

    def test_packaged_providers_cannot_consume_retired_engine_ids(self):
        self.source("modules/audio/zx-package.json",
                    '{"format":1,"name":"ziran/audio","hosts":{"native":"native.json","include":["options.h"]}}')
        self.source("modules/audio/native.json",
                    '{"register":"audio_register","sources":["client.c"],"android":{"sources":["android.c"]}}')
        self.source("modules/audio/client.c", "return v.type == ZX_TABLE;\n")
        self.source("modules/audio/android.c", "return ZX_BUILTIN_TABLE_GET;\n")
        self.source("modules/audio/options.h", "/* ZX_TABLE */\n#define zxv_table_get private_get\n")
        hits = self.scan()
        self.assertEqual({key[1] for key in hits}, {"modules/audio/client.c", "modules/audio/android.c"})
        self.assertFalse(POLICY.result(hits, hits, False)[0])

    def test_web_zoneinfo_provider_is_scanned(self):
        self.source("modules/time/zx-package.json",
                    '{"format":1,"name":"ziran/time","hosts":{"native":"native.json"}}')
        web = {"sources": ["clock-host.c"], "features": ["zoneinfo"], "engine": ["time.zoneFile"]}
        provider = {"register": "zx_time_register", "web": web}
        descriptor = self.source("modules/time/native.json", json.dumps(provider))
        self.source("modules/time/clock-host.c", "return ZX_BUILTIN_TABLE_GET;\n")
        self.assertEqual({key[1] for key in self.scan()}, {"modules/time/clock-host.c"})
        web["features"] = ["unknown-feature"]
        descriptor.write_text(json.dumps(provider))
        with self.assertRaisesRegex(POLICY.manifest.PackageError, r"web\.features"):
            self.scan()

    def test_compiler_provider_contract_and_abi(self):
        self.source("modules/lua/zx-package.json",
                    '{"format":1,"name":"ziran/lua","hosts":{"native":"native.json"}}')
        register = "ziran_lua_compiler_register"
        provider = {"register": register, "compilerPackages": ["lua"]}
        self.source("modules/lua/native.json", json.dumps(provider))
        inventory = self.source("src/compiler/frontends/lua/runtime-package.json", json.dumps({
            "format": 1, "register": register, "sources": ["frontends/lua/compile.c"]}))
        self.source("src/compiler/frontends/lua/compile.c", "return ZX_BUILTIN_TABLE_GET;\n")
        self.assertEqual({key[1] for key in self.scan()}, {"src/compiler/frontends/lua/compile.c"})
        for names in ([], ["lua", "lua"], "lua", ["../lua"], [0]):
            with self.subTest(names=names), self.assertRaises(POLICY.manifest.PackageError):
                POLICY.manifest.compiler_package_sources(self.root / "src/compiler",
                                                         dict(provider, compilerPackages=names))
        for sources in ([], ["../outside.c"], ["missing.c"], ["frontends/lua/compile.h"]):
            inventory.write_text(json.dumps({"format": 1, "register": register, "sources": sources}))
            with self.subTest(sources=sources), self.assertRaises(POLICY.manifest.PackageError):
                self.scan()
        inventory.write_text('{"format":1,"register":"wrong","sources":["missing.c"]}')
        with self.assertRaisesRegex(POLICY.manifest.PackageError, "contract"):
            self.scan()

    def test_python_trace_shortcuts_cannot_return(self):
        for name in ("wide_sum", "wide_integer", "list_binary", "reduce_array",
                     "append_name", "accumulator_start", "accumulator_result"):
            with self.subTest(name=name):
                self.source("src/zx/trace.h", f"return zx_{name}(state);\n")
                hits = self.scan()
                self.assertEqual({key[0] for key in hits}, {"python-trace-policy"})
                self.assertFalse(POLICY.result(hits, Counter(), False)[0])

    def test_trace_cannot_restore_binding_or_length_shortcuts(self):
        for name in ("zx_rest_binder", "zx_trace_binder_target", "zx_exact_positional",
                     "zx_analyze_pack", "zx_run_pack", "zx_bound_binding", "zx_bound_numbers",
                     "zx_plain_length", "zx_trace_plan_length", "ZX_TRACE_INDEX_LENGTH"):
            with self.subTest(name=name):
                self.source("src/zx/trace.h", f"return {name};\n")
                hits = self.scan()
                self.assertEqual({key[0] for key in hits}, {"binding-and-length-policy"})
                self.assertFalse(POLICY.result(hits, Counter(), False)[0])

    def test_neutral_call_does_not_hide_conversion_hooks(self):
        for target in ("value.toString", "value.valueOf", "Object.prototype.toString",
                       "Promise.any", "RegExp.prototype[Symbol.match]", "String"):
            with self.subTest(target=target):
                self.source("src/platform/web/call.ts", f"return Reflect.apply({target}, value, []);\n")
                self.assertIn("prototype-policy", {key[0] for key in self.scan()})
        self.source("src/platform/web/call.ts", "const builtins = { 168: Reflect.apply };\n")
        self.assertIn("prototype-policy", {key[0] for key in self.scan()})

    def test_new_math_core_cannot_import_runtime_values(self):
        self.source("modules/math/new/nested/fresh.c", "ZxValue calculate(ZxRuntime *r) { return zxv_number(1); }\n")
        hits = self.scan()
        self.assertIn("numeric-core-value-policy", {key[0] for key in hits})
        self.assertFalse(POLICY.result(hits, Counter(), False)[0])
        self.assertFalse(POLICY.result(hits, hits, False)[0])

    def test_scalar_registration_cannot_handle_runtime_values(self):
        path = 'modules/math/special.c'
        source = (POLICY.ROOT / path).read_text()
        self.source(path, source)
        self.assertEqual(self.scan(), Counter())
        for original, replacement in [
            ('zxv_callback(erf)', 'zxv_callback(zx_to_number)'),
            ('zxv_callback(erf)', 'zxv_callback(zxv_number(1))'),
            ('zxv_callback(erf)', 'zxv_callback(read_tag)'),
            ('return asinh(x);', 'return value.number;'),
            ('#include <zx.h>', '#include <zx.h>\n#define erf zxv_number'),
            ('zx_module_init(void) {', 'zx_module_init(void) { Value v = zxv_null();'),
        ]:
            with self.subTest(replacement=replacement):
                self.assertIn(original, source)
                self.source(path, source.replace(original, replacement))
                hits = self.scan()
                self.assertIn('numeric-core-value-policy', {key[0] for key in hits})
                self.assertFalse(POLICY.result(hits, hits, False)[0])
        self.source(path, source)
        self.source('modules/math/special.h', 'ZxValue leak(ZxRuntime *r);\n')
        self.assertIn('numeric-core-value-policy', {key[0] for key in self.scan()})

    def test_value_adapters_cannot_hide_language_policy(self):
        self.source("modules/math/native.c", "double adapt(ZxValue v) { return zx_to_number(v); }\n")
        self.source("modules/math/range.c", "void adapt(void) { zx_lua_call(); }\n")
        hits = self.scan()
        self.assertTrue({"conversion-policy", "frontend-identity"} <= {key[0] for key in hits})
        self.assertFalse(POLICY.result(hits, Counter(), False)[0])

    def test_value_adapter_cannot_implement_unnamed_tag_coercion(self):
        self.source("modules/math/native.c", "double adapt(ZxValue value) { return value.type == ZX_NULL ? 0 : value.number; }\n")
        hits = self.scan()
        self.assertIn("numeric-adapter-policy-surface", {key[0] for key in hits})
        self.assertFalse(POLICY.result(hits, hits, False)[0])

    def test_missing_input_fails_closed(self):
        with self.assertRaisesRegex(ValueError, "missing runtime input"):
            self.scan({"ZX_CORE": ["src/zx/missing.c"]})

    def test_real_linked_archive_detects_renamed_wrapper_import(self):
        cc = shutil.which("cc")
        self.assertIsNotNone(cc)
        source = self.source("neutral.c", "double add(double a, double b) { return a+b; }\n")
        obj, archive = self.root / "neutral.o", self.root / "runtime.a"
        subprocess.run([cc, "-c", str(source), "-o", str(obj)], check=True)
        subprocess.run(["ar", "rcs", str(archive), str(obj)], check=True)
        self.assertEqual(POLICY.inspect_archive(archive)[0], Counter())
        # The public wrapper is generically named; its actual imported
        # compatibility function still makes the archive non-neutral.
        source.write_text("extern void zx_lua_call(void); void execute(void) { zx_lua_call(); }\n")
        subprocess.run([cc, "-c", str(source), "-o", str(obj)], check=True)
        subprocess.run(["ar", "rcs", str(archive), str(obj)], check=True)
        hits = POLICY.inspect_archive(archive)[0]
        self.assertIn("archive-language-symbol", {key[0] for key in hits})
        self.assertFalse(POLICY.result(hits, Counter(), False)[0])


if __name__ == "__main__":
    unittest.main()
