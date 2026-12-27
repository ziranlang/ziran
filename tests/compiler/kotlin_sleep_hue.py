"""Compare Sleep's Hue bridge address filter on Kotlin/JVM and ZX."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


def addresses():
    # Sweep both private-range boundaries and exercise every octet position.
    for value in range(256):
        yield f"{value}.0.0.1"
        yield f"172.{value}.0.1"
        yield f"192.{value}.0.1"
        yield f"10.0.{value}.255"
    for token in ("", "00", "01", "256", "-1", "+1", " 1", "1 ", "a", "١", "2147483648"):
        for index in range(4):
            parts = ["10", "0", "0", "1"]
            parts[index] = token
            yield ".".join(parts)
    yield from ("", "10.0.1", "10.0.0.1.0", "10.0.0.1.", "::1", "localhost")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sleep", type=Path)
    parser.add_argument("--jvm-only", action="store_true")
    args = parser.parse_args()
    hue = args.sleep / "src/main/java/xyz/waozi/sleep/Hue.kt"
    function = declaration(hue.read_text().splitlines(), "internal fun hueLocal(")
    inputs = list(addresses())
    with tempfile.TemporaryDirectory() as temp:
        scratch = Path(temp)
        source = scratch / "HueAddresses.kt"
        calls = [f'    println(hueLocal("{ip}"))' for ip in inputs]
        source.write_text("\n".join(["package xyz.waozi.sleep", function, "fun main() {", *calls, "}", ""]))
        reference = scratch / "reference.txt"
        with reference.open("wb") as output:
            run_jvm(source, scratch, output)
        expected = reference.read_text().splitlines()
        if len(expected) != len(inputs) or set(expected) != {"true", "false"}:
            raise ValueError("Incomplete Kotlin/JVM output")
        print(f"Kotlin/JVM accepted {expected.count('true')} of {len(inputs)} Hue addresses")
        if args.jvm_only:
            return
        image = source.with_suffix(".zx")
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / "build/ziran-compile", "source", source, "-o", image], env=env, check=True)
        actual = subprocess.check_output([ROOT / "build/ziran-run", image], env=env, text=True)
        for ip, want, got in zip(inputs, expected, actual.splitlines(), strict=True):
            if want != got:
                raise ValueError(f"{ip!r} produced {got!r}, expected {want!r}")
        print(f"ZX matched all {len(inputs)} Kotlin/JVM decisions")


if __name__ == "__main__":
    main()
