#!/usr/bin/env python3
"""Private scalar chunks omit globals only when no Lua behavior can observe them."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = {
    "number": ("print(42)", b"42\n", True),
    "fraction": ("print(1/3)", b"0.33333333333333\n", True),
    "assign": ('local a=2;local b=3;a=a+b;print("sum: "..a);print("done")', b"sum: 5\ndone\n", True),
    "types": ('local a=2;a="text";print(a);a=3;print(a)', b"text\n3\n", True),
    "shadow-local": ('local a=2;local a=a+3;print(a)', b"5\n", True),
    "reassign-values": ('local a=2;local b=a;print(a);a=7;print(b);print(a)', b"2\n2\n7\n", True),
    "negative-zero": ('local a=-0;print(a);print(0+a)', b"-0\n0\n", True),
    "integer-boundary": ('print(99999999999999);print(-99999999999999)',
                         b"99999999999999\n-99999999999999\n", True),
    "scientific-boundary": ('print(100000000000000);print(-100000000000000)',
                            b"1e+14\n-1e+14\n", True),
    "division-zero": ('print(1/0);print(-1/0)', b"inf\n-inf\n", True),
    "empty-arguments": ('print();print("done")', b"\ndone\n", True),
    "scalar-arguments": ('print("a",2,true,false,nil,"z")', b"a\t2\ttrue\tfalse\tnil\tz\n", True),
    "scalar-reassignment": ('local a=true;local b=a;a=nil;print(a,b);a=false;print(a)',
                            b"nil\ttrue\nfalse\n", True),
    "fraction-arguments": ('print(true,1/3,nil)', b"true\t0.33333333333333\tnil\n", True),
    "long-text": ('local s="' + 'x' * 96 + '";print(s.."%j")', b"x" * 96 + b"%j\n", True),
    "replace": ('print=function(x) return x end;print(42)', b"", False),
    "tostring": ('tostring=function(x) return "changed" end;print(42)', b"changed\n", False),
    "alias": ('local f=print;f(42)', b"42\n", False),
    "multiple": ('local function f() return 1,2 end;print(f())', b"1\t2\n", False),
    "partial-proof": ('local a=2;print(a);a={};print(type(a))', b"2\ntable\n", False),
    "unicode": ('print("café")', "café\n".encode(), False),
    "nul": ('print("a\\0b")', b"a\0b\n", False),
    "metatable": ('local t=setmetatable({},{__tostring=function() return "meta" end});print(t)', b"meta\n", False),
    "startup": ('print(42)', b"", False),
    "import": ('local t=require("./setup.lua");print(42)', b"", False),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--case', action='append')
    parser.add_argument('--native', action='store_true')
    args = parser.parse_args()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=90)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        source = Path(directory) / "main.lua"
        for name, (text, expected, scalar) in CASES.items():
            if args.case and name not in args.case:
                continue
            conf = source.with_name("conf.lua")
            conf.unlink(missing_ok=True)
            if name == "startup":
                conf.write_text('print=function() end\n')
            if name == "import":
                source.with_name("setup.lua").write_text('print=function() end;return 1\n')
            source.write_text(text + "\n")
            image = ROOT / "build" / ("lua-scalar-" + name + ".zx")
            run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
            run(ROOT / "spec/zx-spec/build/zx01-check", image)
            actual = run(ROOT / "build/ziran-run", image)
            assert actual == expected, (name, expected, actual)
            graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
            names = {function["name"] for function in graph["functions"]}
            assert ("base_globals_entry" not in names) == scalar, (name, names)
            if scalar:
                assert not any(module["identity"].endswith("/lua/lua.c")
                               for module in graph["modules"]), name
            if name in ('number', 'assign', 'types', 'shadow-local', 'reassign-values',
                        'negative-zero', 'integer-boundary', 'empty-arguments',
                        'scalar-arguments', 'scalar-reassignment'):
                assert not any(module['identity'].endswith('/lua/number_format.c')
                               for module in graph['modules']), name
            if name in ('fraction', 'scientific-boundary', 'division-zero', 'fraction-arguments'):
                assert any(module['identity'].endswith('/lua/number_format.c')
                           for module in graph['modules']), name
            if args.native:
                native = image.with_suffix('.native')
                run(ROOT / 'build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
                assert run(native) == expected, (name, 'native')
            print(f"PASS {name}: {image.stat().st_size} bytes", flush=True)
        for name, literal in (('boolean-concat', 'true'), ('nil-concat', 'nil')):
            if args.case and name not in args.case:
                continue
            source.with_name('conf.lua').unlink(missing_ok=True)
            source.write_text('print(' + literal + '.."!")\n')
            image = ROOT / 'build' / ('lua-scalar-' + name + '.zx')
            run(ROOT / 'build/ziran-compile', 'encode', source, '--sdk-from', ROOT, '-o', image)
            run(ROOT / 'spec/zx-spec/build/zx01-check', image)
            graph = json.loads(run(ROOT / 'build/ziran-compile', 'inspect', image, '--graph'))['graph']
            assert any(function['name'] == 'base_globals_entry' for function in graph['functions']), name
            commands = [[ROOT / 'build/ziran-run', image]]
            if args.native:
                native = image.with_suffix('.native')
                run(ROOT / 'build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
                commands.append([native])
            for command in commands:
                failed = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, timeout=90)
                assert failed.returncode and b'attempt to concatenate' in failed.stderr, (name, failed.stderr)
            print(f'PASS {name}: invalid concatenation still raises', flush=True)


if __name__ == "__main__":
    main()
