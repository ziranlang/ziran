#!/usr/bin/env python3
"""Inventory policy at ZX execution boundaries; a baseline is never conformance."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from packages import manifest

LEDGER = Path("tests/runtime-neutral/debt.json")
SUFFIXES = {".c", ".h", ".ts", ".js", ".mjs", ".def", ".py", ".lua", ".java"}
# Implementation syntax, host arrays and IEEE numeric primitives are mechanisms.
# These signals instead identify known compatibility operations and dependencies.
# These former shared value operations now live entirely in compiled modules.
# Check only exact token spellings. Generic byte/string storage and tables used
# privately by modules do not select a source language in the execution engine.
RETIRED_BUILTINS = (
    "TABLE_NEW", "TABLE_GET", "TABLE_SET", "TABLE_LENGTH", "TABLE_META",
    "TABLE_SET_META", "VALUE_META", "VALUE_SET_META", "IS_PACK", "MAKE_PACK",
    "AS_BYTES", "AS_LITERAL_BYTES", "AS_TEXT", "TAIL_REQUEST", "TABLE_ENTRY",
    "FUNCTION_FIELD", "SEQUENCE_LENGTH",
)
RETIRED_C_NAMES = tuple("pack" if name == "MAKE_PACK" else name.lower() for name in RETIRED_BUILTINS)
RETIRED_ENGINE = re.compile(r"\b(?:ZX_TABLE|ZX_BUILTIN_(?:" + "|".join(RETIRED_BUILTINS) + r"))\b")
RETIRED_ABI = re.compile(RETIRED_ENGINE.pattern + r"|\b(?:__)?zxv_(?:" + "|".join(RETIRED_C_NAMES) + r")\b")
C_VALUE_API = ("src/compiler/frontends/c99/lower.c", "src/compiler/frontends/c99/include/ziran_value.h")
RULES = {
    "retired-lua-abi": RETIRED_ABI,
    "frontend-identity": re.compile(r"\b(?:zx_)?lua\w*\b|\bZX_LUA\w*\b|\bpython\w*\b|\b(?:ECMAScript|JavaScript|TypeScript|QuickJS|Duktape)\b|\bjava_\w*\b", re.I),
    "object-policy": re.compile(r"\b(?:metatable|metamethod|__index|__newindex|__getattr__|__setattr__|array_prototype|object_prototype|function_prototype)\b|\bZX_BUILTIN_(?:MATH|REFLECT|PROXY|SYMBOL|BIGINT|DATE|TEMPORAL|PROMISE|INTL|REGEXP)\w*\b"),
    "conversion-policy": re.compile(r"\bzx_(?:to_number|to_int32|to_uint32|to_primitive|truthy|binary|unary|typeof|instanceof|loose_equal|strict_equal)\b|\b(?:looseEqual|toPrimitive|toPropertyKey|instanceOf|binaryOperator|unaryOperator)\b"),
    "language-spelling": re.compile(r"[\"'](?:None|True|False|__index|__newindex|__getattr__|__setattr__|__str__|__class__|__iter__|__next__|__proto__|prototype|constructor|valueOf|toString)[\"']"),
    # Applying an explicitly selected engine function to an explicit receiver
    # is a host call mechanism. Reflect's property/constructor APIs and implicit
    # conversion-hook dispatch remain language-policy observations.
    "prototype-policy": re.compile(r"\b(?:getPrototypeOf|setPrototypeOf|defineProperty|ownKeys|Symbol\.(?:iterator|toPrimitive|hasInstance)|Reflect\.(?!apply\b))|\bReflect\.apply\s*\(\s*\(?\s*(?:(?:Object|Array|Function|Number|String|Promise|RegExp|Date|Atomics)\b|[^,\n]*(?:\.toString|\.valueOf)\b)|(?:[:=]\s*|\breturn\s+)Reflect\.apply\b(?!\s*\()"),
    "runtime-language-import": re.compile(r"(?:compiler|modules/(?:python|lua|java|javascript|typescript))/"),
    "compatibility-selector": re.compile(r"\b(?:ZX_GUARD_|GUARD\.)(?:ABS|FLOAT|INT|LENGTH|MEMBER|POSITIONAL|RANGE_LIST|RANGE_SUM|TEXT(?:_CHAIN)?)\b|\b(?:ZX_OP_|OP\.)(?:BINARY|UNARY|BUILTIN)\b|ZX_INSTRUCTION\((?:BINARY|UNARY|BUILTIN)\b"),
    "python-trace-policy": re.compile(r"\bzx_(?:wide_sum|wide_integer|list_binary|reduce_array|append_name|accumulator_start|accumulator_result)\b"),
    "binding-and-length-policy": re.compile(r"\b(?:zx_(?:rest_binder|trace_binder_target|exact_positional|analyze_pack|run_pack|bound_binding|bound_numbers|plain_length|trace_plan_length)|ZX_TRACE_INDEX_LENGTH)\b"),
    "frontend-dispatch": re.compile(r"\b(?:F|LANG|FRONTEND)_(?:C|C99|CPP|JAVA|PYTHON|LUA|JS|TS|JAVASCRIPT|TYPESCRIPT)\b|\b(?:is_python|is_java|is_lua|is_javascript|frontend_language)\b"),
    # Namespace exposure/function tables/dynamic dispatch select JS Math
    # behavior. Direct typed numeric leaf operations remain mechanisms.
    "web-math-dispatch": re.compile(r"(?:[:=]\s*|\breturn\s+)Math(?:\s*[,;}]|\.[A-Za-z_$][\w$]*\s*[,;}]|\[)|\bMath\[(?:[^\]]+)\]"),
}
BUILD_VARS = ("ZX_CORE", "ZX_PORTABLE", "ZX_HEADERS", "ZX_LAUNCH", "ZX_RUN_SRCS")
BACKENDS = ("src/compiler/codegen/native/native_emit.h", "src/compiler/codegen/native/llvm.c", "src/compiler/codegen/native/native_io.c")
# These two existing files are value-facing adapters, not numeric algorithms.
# All other C99 math files, including newly added ones, must be value-free.
MATH_ADAPTERS = {"modules/math/native.c", "modules/math/range.c"}
# The two existing value bridges have a narrow, reviewed marshalling surface.
# They cannot add generic runtime policy calls or inspect tagged-value storage.
MATH_ADAPTER_APIS = {
    "zx_check_number", "zx_number", "zx_register_native", "zx_bool", "zx_get",
    "zx_module_init", "zx_null", "zx_props", "zxv_bind", "zxv_equal",
    "zxv_export", "zxv_is_number", "zxv_null", "zxv_type_source", "zxv_undefined",
}
MATH_ADAPTER_STORAGE = re.compile(r"(?:\.|->)\s*(?:type|heap|number|builtin|prototype)\b|\bZX_(?:NUMBER|STRING|NULL|VOID|BOOLEAN)\b")
MATH_VALUE_POLICY = re.compile(r"\b(?:ZxValue|ZxRuntime|zx_value|zx_runtime|zxv_\w+|ZX_(?:NUMBER|STRING|NULL|VOID|BOOLEAN)|lua_\w+|PyObject|JSValue)\b|[\"<](?:[^\">]*/)?(?:runtime|ziran_value|lua|Python)\.h[\">]")


def without_comments(text):
    # Retain literals and line numbers. This is a lexer, not a semantic proof.
    token = re.compile(r"(\"(?:\\.|[^\"\\])*\"|'(?:\\.|[^'\\])*'|`(?:\\.|[^`\\])*`)|(/\*[\s\S]*?\*/|//[^\n]*)")
    return token.sub(lambda m: m[1] if m[1] else re.sub(r"[^\n]", " ", m[0]), text)


def finding(rule, path, statement):
    normalized = " ".join(statement.split())
    return rule, str(path), hashlib.sha256(normalized.encode()).hexdigest()


def build_inputs(root):
    # Expand the actual build lists without running any compilation recipes.
    recipe = "\n.PHONY: runtime-policy-inputs\nruntime-policy-inputs:\n"
    for name in BUILD_VARS:
        recipe += '\t@printf "%s\\n" "' + name + '=$(' + name + ')"\n'
    done = subprocess.run(["make", "-s", "--no-print-directory", "-f", "Makefile", "-f", "-", "runtime-policy-inputs"], input=recipe, cwd=root, text=True, capture_output=True, check=True)
    result = {}
    for line in done.stdout.splitlines():
        name, value = line.split("=", 1)
        result[name] = value.split()
    if set(result) != set(BUILD_VARS) or not result["ZX_PORTABLE"]:
        raise ValueError("Make did not supply the runtime build boundary")
    # Inspect dependencies actually selected by the portable compiler flags,
    # in addition to the conservative include walk (which covers other ports).
    recipe += '\nruntime-policy-dependencies:\n\t@$(CC) $(CFLAGS) -std=c11 -DZX_PORTABLE -Isrc -MM $(ZX_PORTABLE)\n'
    dependencies = subprocess.run(["make", "-s", "--no-print-directory", "-f", "Makefile", "-f", "-", "runtime-policy-dependencies"], input=recipe, cwd=root, text=True, capture_output=True, check=True).stdout
    result["compiler-dependencies"] = []
    for line in dependencies.replace("\\\n", " ").splitlines():
        if ":" not in line:
            raise ValueError("unexpected compiler dependency output")
        result["compiler-dependencies"].extend(shlex.split(line.split(":", 1)[1]))
    return result


def source_files(root, inputs):
    paths = {p.relative_to(root) for base in ("src/zx", "src/platform/web") for p in (root / base).rglob("*") if p.suffix in SUFFIXES}
    paths.update(Path(p) for values in inputs.values() for p in values if Path(p).suffix in SUFFIXES)
    paths.update(Path(p) for p in ("tools/web/reader.c",) + BACKENDS if (root / p).is_file())
    paths.update(p.relative_to(root) for p in (root / "modules/math").rglob("*") if p.suffix in {".c", ".h"} and not {".git", "build"}.intersection(p.relative_to(root / "modules/math").parts))
    return paths


def abi_consumers(root):
    # Use the package manager's actual host list, including per-platform files.
    # Module-private aliases are fine. Providers cannot use a removed engine tag.
    for name in C_VALUE_API:
        if (root / name).is_file():
            yield Path(name), RETIRED_ABI
    for descriptor in (root / "modules").glob("*/zx-package.json"):
        directory = descriptor.parent
        package = manifest.load_package(directory)
        if not package.get("hosts"):
            continue
        files, _ = manifest.collect_files(directory, package)
        for name in files:
            if name.endswith((".c", ".h")):
                yield (directory / name).relative_to(root), RETIRED_ENGINE


def inspect_sources(root, inputs):
    hits, locations = Counter(), {}
    pending = list(source_files(root, inputs))
    # Preserve the SDK spelling when the include walk resolves a linked source
    # to its external source. Scan its contents once under the original path.
    linked = {
        (root / p).resolve(): p for p in sorted(pending)
        if p.parent in {Path("src"), Path("src/zx")} and (root / p).is_symlink()
    }
    visited = set()
    while pending:
        path = pending.pop()
        path = linked.get((root / path).resolve(), path)
        if path in visited:
            continue
        visited.add(path)
        full = root / path
        if not full.resolve().is_relative_to(root.resolve()):
            raise ValueError(f"runtime input escapes checkout: {path}")
        if not full.is_file():
            raise ValueError(f"missing runtime input: {path}")
        code = without_comments(full.read_text())
        if path.suffix in {".py", ".lua", ".java"}:
            key = finding("runtime-frontend-source", path, code)
            hits[key] += 1
            locations[key] = (1, "frontend implementation included in runtime inputs")
        backend = str(path) in BACKENDS
        for number, line in enumerate(code.splitlines(), 1):
            if str(path) in MATH_ADAPTERS:
                calls = set(re.findall(r"\b(zx(?:v)?_\w+)\s*\(", line))
                extra_calls = {call for call in calls if call not in MATH_ADAPTER_APIS and not call.startswith(("zx_math_", "zx_range_"))}
                if extra_calls or MATH_ADAPTER_STORAGE.search(line):
                    key = finding("numeric-adapter-policy-surface", path, line)
                    hits[key] += 1
                    locations[key] = (number, line.strip()[:180])
            if str(path).startswith("modules/math/") and str(path) not in MATH_ADAPTERS and MATH_VALUE_POLICY.search(line):
                key = finding("numeric-core-value-policy", path, line)
                hits[key] += 1
                locations[key] = (number, line.strip()[:180])
            for rule, pattern in RULES.items():
                # Compiler backends may include compiler headers; calls to
                # language runtime helpers still remain observable debt.
                if backend and rule == "runtime-language-import":
                    continue
                if pattern.search(line):
                    key = finding(rule, path, line)
                    hits[key] += 1
                    locations[key] = (number, line.strip()[:180])
        if backend:
            continue
        for include in re.findall(r'^\s*#\s*include\s*"([^"\n]+)"', code, re.M):
            candidates = (full.parent / include, root / "src" / include, root / "modules" / include)
            found = next((p.resolve() for p in candidates if p.is_file()), None)
            if found is None:
                continue
            try:
                rel = found.relative_to(root.resolve())
            except ValueError:
                raise ValueError(f"runtime include escapes checkout: {path}: {include}")
            if rel.suffix in SUFFIXES:
                pending.append(rel)
    # Frontends and providers are outside the engine. Check just their use of
    # the retired ABI without imposing runtime policy on their own semantics.
    for path, pattern in abi_consumers(root):
        if path in visited:
            continue
        full = root / path
        if not full.resolve().is_relative_to(root.resolve()):
            raise ValueError(f"ABI consumer escapes checkout: {path}")
        visited.add(path)
        code = full.read_text()
        if not pattern.search(code):
            continue
        for number, line in enumerate(without_comments(code).splitlines(), 1):
            if pattern.search(line):
                key = finding("retired-lua-abi", path, line)
                hits[key] += 1
                locations[key] = (number, line.strip()[:180])
    for name, values in inputs.items():
        for value in values:
            if any(pattern.search(value) for pattern in RULES.values()):
                key = finding("build-language-input", "Makefile:" + name, value)
                hits[key] += 1
                locations[key] = (0, value)
    return hits, locations, visited


def inspect_archive(archive):
    # Inspect definitions AND imports: a generic wrapper around a language
    # helper is not neutral. Addresses never enter the inventory.
    members = subprocess.run(["ar", "t", str(archive)], text=True, capture_output=True, check=True).stdout.splitlines()
    symbols = subprocess.run(["nm", "-g", "-P", str(archive)], text=True, capture_output=True, check=True).stdout.splitlines()
    hits, locations = Counter(), {}
    # Archive labels can contain an arbitrary build directory. Keep only the
    # member name; external symbol names are independent of optimization.
    for line in members + [line for line in symbols if not line.endswith("]:")]:
        name = line.split()[0] if line.split() else ""
        if not any(pattern.search(name) for pattern in RULES.values()):
            continue
        key = finding("archive-language-symbol", "libzx.a", name)
        hits[key] = 1
        locations[key] = (0, name)
    if not members:
        raise ValueError("runtime archive is empty")
    return hits, locations


def read_ledger(path):
    data = json.loads(path.read_text())
    if data["schema"] != 1 or data["status"] != "incomplete":
        raise ValueError("expected an explicit incomplete debt inventory")
    return Counter({(r["rule"], r["path"], digest): count for r in data["findings"] for digest, count in r["statements"].items()})


def write_ledger(path, hits):
    # Maintainer helper; deliberately no accept/update CLI or broad allowlist.
    groups = {}
    for (rule, name, digest), count in sorted(hits.items()):
        groups.setdefault((rule, name), {})[digest] = count
    data = {"schema": 1, "status": "incomplete", "review": "Exact statement fingerprints are outstanding debt, never permission or proof of neutrality.", "findings": [{"rule": rule, "path": name, "statements": values} for (rule, name), values in groups.items()]}
    path.write_text(json.dumps(data, indent=2) + "\n")


# The browser runner executes programs on the host's own JavaScript objects. Its
# findings go together, with the choice of running every web build on the C
# engine instead; the owner decides that on measured size and start time.
WEB_RUNNER = "src/platform/web/"


def result(hits, baseline, strict):
    additions = hits - baseline
    # These rules have no historical exceptions.
    mandatory = {"numeric-core-value-policy", "numeric-adapter-policy-surface", "retired-lua-abi"}
    forbidden = any(key[0] in mandatory for key in hits)
    # Stale entries must be removed in the same reviewed change. Otherwise a
    # removed violation could be silently reintroduced against the old ledger.
    stale = baseline - hits
    return not additions and not stale and not forbidden and (not strict or not hits), additions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true", help="fail until ALL observed language-policy debt is gone")
    parser.add_argument("--archive", type=Path, required=True, help="fresh portable runtime archive built from this checkout")
    args = parser.parse_args()
    try:
        inputs = build_inputs(ROOT)
        hits, locations, visited = inspect_sources(ROOT, inputs)
        linked, linked_locations = inspect_archive(args.archive.resolve())
        hits.update(linked)
        locations.update(linked_locations)
        baseline = read_ledger(ROOT / LEDGER)
        passed, additions = result(hits, baseline, args.strict)
    except (OSError, ValueError, manifest.PackageError, subprocess.CalledProcessError) as error:
        print(f"FAIL: cannot inspect runtime boundary: {error}", file=sys.stderr)
        return 1
    for key, count in sorted(additions.items())[:12]:
        line, sample = locations[key]
        print(f"NEW {key[0]} {key[1]}:{line} ({count}): {sample}")
    if baseline - hits:
        print(f"FAIL: trim {sum((baseline - hits).values())} resolved fingerprints; stale debt must not permit reintroduction.")
    print(f"Inspected {len(visited)} source/header/backend files, {len(inputs)} expanded build lists and linked archive.")
    print(f"INCOMPLETE: {sum(hits.values())} language-policy observations ({sum(additions.values())} new); {sum((baseline - hits).values())} prior observations resolved.")
    web = sum(count for key, count in hits.items() if key[1].startswith(WEB_RUNNER))
    print(f"Groups: {web} in {WEB_RUNNER} wait for the web runner decision; {sum(hits.values()) - web} elsewhere.")
    if passed:
        print("PASS: no new observed debt; this is NOT runtime conformance." if hits else "PASS: no observed debt; semantic review and behavioral checks are still required.")
    else:
        print("FAIL: language-neutral runtime requirement is not satisfied.")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
