"""Compare Sleep's number challenge on Kotlin/JVM and direct ZX.

Run python3 tests/compiler/kotlin_sleep_numbers.py ../../kryon/sleep from the SDK.
Use --jvm-only to verify the reference cases without invoking ZX.
"""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


ANCHORS = (
    "private const val DIGITS =",
    "private fun numberPath(",
    "internal fun solvedNumbers(",
    "internal fun tapNumber(",
)


def checks():
    # Solutions are zero-based cell positions in ascending digit order.
    for board, solution in (("123456789", "012345678"), ("987654321", "876543210"),
                            ("315927486", "140628573")):
        for count in range(10):
            path = solution[:count]
            args = f'"ring:{board}", "ring:{path}"'
            yield f"numberPath({args})", path
            yield f"solvedNumbers({args})", "true" if count == 9 else "false"
            for cell in range(-1, 10):
                correct = str(cell) == solution[count:count + 1]
                yield f"tapNumber({args}, {cell})", f"ring:{path}{cell}" if correct else ""

    # A malformed grid can never advance, even with a plausible complete answer.
    for grid in ("", "123456789", ":123456789", "  :123456789", "ring:",
                 "ring:12345678", "ring:1234567890", "ring:123456788", "ring:12345678:"):
        ring = grid.partition(":")[0]
        args = f'"{grid}", "{ring}:012345678"'
        yield f"numberPath({args})", "null"
        yield f"solvedNumbers({args})", "false"
        yield f'tapNumber("{grid}", "{ring}:", 0)', ""

    # Invalid answers discard progress. Only the first cell can restart the path.
    for answer in ("", "ring", "old:14", "old:140628573", "ring2:14", "140628573",
                   "ring:123456789", "ring:11", "ring:14:0", "ring:14/", "ring:149",
                   "ring:14x", "ring:140628572", "ring:1406285730"):
        args = f'"ring:315927486", "{answer}"'
        yield f"numberPath({args})", "null"
        yield f"solvedNumbers({args})", "false"
        yield f"tapNumber({args}, 1)", "ring:1"
        yield f"tapNumber({args}, 0)", ""


def verify(engine, expressions, expected, actual):
    if len(actual) != len(expressions):
        raise ValueError(f"{engine} returned {len(actual)} lines for {len(expressions)} expressions")
    for expr, want, got in zip(expressions, expected, actual, strict=True):
        if want != got:
            raise ValueError(f"{engine}: {expr} produced {got!r}, expected {want!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sleep", type=Path)
    parser.add_argument("--jvm-only", action="store_true")
    args = parser.parse_args()
    challenge = args.sleep / "src/main/java/xyz/waozi/sleep/NumberChallenge.kt"
    lines = challenge.read_text().splitlines()
    body = [declaration(lines, anchor) for anchor in ANCHORS]
    expressions, expected = zip(*checks())
    calls = [f"    println({expr})" for expr in expressions]
    with tempfile.TemporaryDirectory() as temp:
        scratch = Path(temp)
        source = scratch / "SleepNumbers.kt"
        source.write_text("\n".join(["package xyz.waozi.sleep", *body, "fun main() {", *calls, "}", ""]))
        reference = scratch / "reference.txt"
        with reference.open("wb") as output:
            run_jvm(source, scratch, output)
        # Empty lines are meaningful results for both paths and taps.
        jvm = reference.read_text().splitlines()
        verify("Kotlin/JVM", expressions, expected, jvm)
        print(f"Kotlin/JVM matched {len(expressions)} number challenge expectations", flush=True)
        if args.jvm_only:
            return
        image = source.with_suffix(".zx")
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / "build/ziran-compile", "source", source, "-o", image],
                       env=env, check=True, timeout=60)
        actual = subprocess.check_output([ROOT / "build/ziran-run", image], env=env, text=True, timeout=60)
        verify("ZX", expressions, jvm, actual.splitlines())
        print(f"ZX matched all {len(jvm)} Kotlin/JVM results")


if __name__ == "__main__":
    main()
