#!/usr/bin/env python3
"""CPython differential cases executed from one saved image on three readers."""

import difflib
import os
from pathlib import Path
import random
import subprocess
import tempfile
from wire_framing import graph_instructions, inspect_graph, operand_position

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("ZIRAN_TEST_BUILD_DIR", ROOT / "build"))


def run(*args, env):
    done = subprocess.run([str(arg) for arg in args], cwd=ROOT, env=env,
                          capture_output=True, text=True, timeout=300)
    if done.returncode:
        raise RuntimeError(f"{args}: {done.stdout[-3000:]}{done.stderr[-4000:]}")
    return done.stdout


def cases():
    expressions = []
    texts = ["", "abc", "😀a😀b", "\ud800a\udc00", "a\ud800\udc00b",
             " \x1c\x85a\u2000b\ufeff ", " a  b ", "ßİΣ ΟΣ AΣA"]
    for text in texts:
        for chars in (None, "", "a😀", " \ufeff", "\ud800"):
            expressions.append(f"{ascii(text)}.strip({ascii(chars)})")
        for separator in (None, "a", "😀", " ", "\ud800"):
            for maximum in (-2, 0, 1, 2):
                expressions.append(f"{ascii(text)}.split({ascii(separator)}, {maximum})")
        for part in ("", "a", "😀", "\ud800", "\udc00", "bc"):
            for start, end in ((0, 100), (100, 200), (0, 0), (2, 1),
                               (-4, -1), (-100, 100), (None, None)):
                for method in ("find", "startswith", "endswith"):
                    expressions.append(
                        f"{ascii(text)}.{method}({ascii(part)}, {start}, {end})")
    rng = random.Random(0x50595448)
    for _ in range(60):
        text = "".join(rng.choice(" ab😀\x1c\x85\ufeff") for _ in range(20))
        expressions.append(f"{ascii(text)}.split(maxsplit={rng.randrange(4)})")
    # Tuple evaluation is ordered and stops at the first successful match.
    expressions += ["'abc'.startswith(('a', 1))", "'abc'.endswith(('c', 1))",
                    "'abc'.startswith(())", "'abc'.startswith(('', 1), 100)",
                    "'abc'.split(**{})", "'abc'.strip(**{})",
                    "'abc'.find('a', **{})", "'ßİΣ ΟΣ AΣA'.lower()",
                    "'ßİΣ ΟΣ AΣA'.upper()", "' x '.strip().upper().split()",
                    "' ' * 20000 + '😀' + ' ' * 20000"]
    # A long returned substring exercises balanced concatenation and GC roots.
    expressions += ["(' ' + '😀a' * 5000 + ' ').strip()",
                    "('x' * 20000 + ':tail').split(':', 0)"]
    expressions += ["'a'.strip(3)", "'a'.strip(chars='a')", "'a'.strip('a', 'b')",
                    "'a'.split(3)", "'a'.split('', 1)", "'a'.split(maxsplit=1.5)",
                    "'a'.split(wrong=1)", "'a'.split(None, maxsplit=True)",
                    "'a'.find(None)", "'a'.find('a', 1.5)", "'a'.find(sub='a')",
                    "'a'.startswith(('x', 3))", "'a'.endswith(None)",
                    "'a'.startswith('a', start=0)"]
    return expressions


def program():
    lines = ["def equal(index, actual, expected):",
             "    if actual != expected:", "        print('MISMATCH', index)", ""]
    chunk, count = [], 0
    for index, expression in enumerate(cases()):
        try:
            expected = eval(expression)
        except (TypeError, ValueError) as error:
            kind = type(error).__name__
            chunk += ["    try:", f"        {expression}",
                      f"    except {kind}:", "        pass", "    else:",
                      f"        raise AssertionError('missing {kind}: {index}')"]
        else:
            chunk.append(f"    equal({index}, {expression}, {ascii(expected)})")
        count += 1
        if count % 30 == 0:
            lines += [f"def group_{count // 30}():", *chunk, ""]
            chunk = []
    if chunk:
        lines += [f"def group_{count // 30 + 1}():", *chunk, ""]
    lines += [f"group_{index}()" for index in range(1, (count + 29) // 30 + 1)]
    lines += [
        "events = []",
        "class Index:",
        "    def __index__(self):",
        "        events.append('index')",
        "        return 1",
        "assert '😀abc'.find('a', Index()) == 1",
        "assert events == ['index']",
        "events = []",
        "try:",
        "    'abc'.split(4, Index())",
        "except TypeError:",
        "    pass",
        "assert events == ['index']",
        "events = []",
        "try:",
        "    'abc'.find(4, Index(), Index())",
        "except TypeError:",
        "    pass",
        "assert events == []",
        "try:",
        "    'abc'.startswith(4, Index(), Index())",
        "except TypeError:",
        "    pass",
        "assert events == ['index', 'index']",
        "events = []",
        "class Receiver:",
        "    def strip(self):",
        "        events.append('receiver')",
        "        return self",
        "    def upper(self):",
        "        events.append('upper')",
        "        return 'custom'",
        "assert Receiver().strip().upper() == 'custom'",
        "assert events == ['receiver', 'upper']",
        "class Number:",
        "    def __int__(self):",
        "        events.append('int')",
        "        return 7",
        "    def __str__(self):",
        "        events.append('str')",
        "        return 'seven'",
        "assert int(Number()) == 7",
        "assert str(Number()) == 'seven'",
        "assert events == ['receiver', 'upper', 'int', 'str']",
        "assert [str(True), str(False), str(None), int('١٢')] == ['True', 'False', 'None', 12]",
        r"high = '\ud800'",
        r"low = '\udc00'",
        r"pair = '\ud800\udc00'",
        r"scalar = '\U00010000'",
        r"marker = '\uffff'",
        "assert pair != scalar and len(pair) == 2 and len(scalar) == 1",
        "assert pair == high + low and pair == chr(55296) + chr(56320)",
        "assert scalar == chr(65536) and scalar == '𐀀'",
        "assert list(pair) == [high, low] and list(scalar) == [scalar]",
        "assert pair[0] == high and pair[-1] == low and pair[::-1] == low + high",
        "assert ord(pair[0]) == 55296 and ord(pair[-1]) == 56320 and ord(scalar) == 65536",
        "assert (pair * 3)[1::2] == low * 3 and ''.join([high, low]) == pair",
        "assert high in pair and low in pair and low not in scalar and pair not in scalar",
        "assert marker not in high and len(high + marker) == 2",
        "assert (high + marker + low)[1:] == marker + low",
        "assert (pair + scalar).replace(low, 'x') == high + 'x' + scalar",
        "assert (pair * 2).replace(low, 'x', 1) == high + 'x' + pair",
        "assert pair.replace('', 'x', count=2) == 'x' + high + 'x' + low",
        "assert scalar.replace(low, 'x') == scalar and ''.replace('', 'x') == 'x'",
        "assert pair.replace('', 'x') == 'x' + high + 'x' + low + 'x'",
        "assert (pair + 'A').lower() == pair + 'a' and (pair + 'a').upper() == pair + 'A'",
        "assert pair < scalar and scalar > marker and pair < marker",
        r'''assert repr(pair) == "'\\ud800\\udc00'"''',
        "assert (high + ':' + low).split(':') == [high, low]",
        "assert (pair + scalar).strip(pair) == scalar",
        "assert (pair + scalar).find(scalar) == 2",
        "assert (pair + scalar).startswith(low, 1) and pair.endswith(low)",
        "import _json",
        r'''assert _json.encode_basestring_ascii(pair) == '"\\ud800\\udc00"' ''',
        r'''assert _json.scanstring('"\\ud800\\udc00"', 1) == (scalar, 14)''',
        r'''assert _json.scanstring('"\\ud800\\uffff"', 1) == (high + marker, 14)''',
        r'''assert _json.scanstring('"' + pair + '"', 1) == (pair, 4)''',
        "assert len({pair: 1, scalar: 2}) == 2",
        "try:",
        "    ord(pair)",
        "except TypeError:",
        "    pass",
        "else:",
        "    raise AssertionError('ord accepted two explicit surrogate code points')",
        f"print('Completed {count} string cases and receiver/conversion effects')",
    ]
    return "\n".join(lines) + "\n"


def retired_guards(image, portable, env):
    # Mutate just the selector of a real iterator transport hint: the first
    # dyn intrinsic for operation 74 with four operands, at its compact width.
    # Both readers must reject the selector before considering its arity.
    data = image.read_bytes()
    graph = inspect_graph(BUILD / "ziran-compile", image, env)
    hint = min((item for item in graph_instructions(graph).values()
                if item["op"] == "intrinsic" and item["type"] == "dyn"
                and len(item["operands"]) == 4 and item["operands"][0] == 74),
               key=lambda item: item["offset"])
    assert hint["operands"][1] == 17, hint
    offset, width = operand_position(data, hint["offset"], 1)
    bad = image.with_name("retired.zx")
    for selector in (value for value in range(37) if value != 17):
        bad.write_bytes(data[:offset] + selector.to_bytes(width, "little") + data[offset + width:])
        for command in ((str(BUILD / "ziran-compile"), "inspect", bad),
                        ("node", "--experimental-transform-types", portable, bad)):
            result = subprocess.run(command, cwd=ROOT, env=env, capture_output=True,
                                    text=True, timeout=60)
            assert result.returncode and "unknown or retired guard selector" in result.stderr, (
                selector, command, result.stderr[-1000:])


def compare(name, program_text, check_guards=False):
    cache = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache"))
    scratch = cache / "ziran/tests/python-strings"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        work = Path(directory)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(BUILD))
        source, image = work / (name + ".py"), work / (name + ".zx")
        source.write_text(program_text)
        expected = run("python3", source, env=env)
        run(str(BUILD / "ziran-compile"), "build", source, "-o", image, env=env)
        outputs = {"core": run(str(BUILD / "zx-core"), image, env=env)}
        portable = work / "reader.ts"
        portable.write_text(
            f'import {{decode}} from "{ROOT}/src/zx/format.ts";\n'
            f'import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";\n'
            'import fs from "node:fs";\n'
            'const runtime = new Runtime(decode(fs.readFileSync(process.argv[2])));\n'
            'await runtime.start();\n')
        outputs["portable"] = run(
            "node", "--experimental-transform-types", portable, image, env=env)
        executable = work / name
        run(str(BUILD / "ziran-compile"), "build", image, "--target", "native",
            "-o", executable, env=env)
        outputs["native"] = run(executable, env=env)
        for reader, actual in outputs.items():
            if actual != expected:
                diff = difflib.unified_diff(expected.splitlines(), actual.splitlines(),
                                            "CPython", reader, lineterm="")
                raise AssertionError("\n".join(diff)[:4000] or (repr(actual), repr(expected)))
        if check_guards:
            retired_guards(image, portable, env)
    print(f"{name}: {len(expected.splitlines())} lines agree on CPython, saved core, portable and native")
    return expected


def main():
    print(compare("strings", program(), check_guards=True).strip())
    compare("tracing", Path(__file__).with_name("python-tracing.py").read_text())
    compare("ranges", Path(__file__).with_name("python-ranges.py").read_text())
    compare("conversions", Path(__file__).with_name("python-conversions.py").read_text())


if __name__ == "__main__":
    main()
