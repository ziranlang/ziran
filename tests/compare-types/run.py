#!/usr/bin/env python3
"""tools/compare-types.cjs reports every kind of lost precision and nothing else."""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BEFORE = """export interface Point { x: number; y: number; label?: string }
export declare const Vector: { new (x: number, y: number): Point };
export declare function sum(...values: number[]): number;
export declare function open(path: string, mode?: string): number;
export declare function parse(text: string): Point;
export declare function first<T>(items: T[]): T;
export declare function on(name: "a", cb: () => void): void;
export declare function on(name: "b", cb: (x: number) => void): void;
export declare function unchanged(a: number): string;
export declare function removed(): void;
export declare function isPoint(value: unknown): value is Point;
"""

AFTER = """export interface Point { x: number }
export declare const Vector: (x: number, y: number) => Point;
export declare function sum(values: number): number;
export declare function open(path: string, mode: string): number;
export declare function parse(text: string): any;
export declare function first(items: unknown[]): unknown;
export declare function on(name: string, cb: (x: number) => void): void;
export declare function unchanged(a: number): string;
export declare function isPoint(value: unknown): boolean;
"""

EXPECTED = {
    "Point": "members gone: y, label",
    "Vector": "constructors 1 -> 0",
    "sum": "rest parameters 1 -> 0",
    "open": "optional 1 -> 0",
    "parse": "any 0 -> 1",
    "first": "type parameters 1 -> 0",
    "on": "signatures",
    "removed": "missing",
    "isPoint": "type guards 1 -> 0",
}


def compare(before, after, *extra):
    return subprocess.run(["node", ROOT / "tools/compare-types.cjs", "--dirs", before, after, *extra],
                          cwd=ROOT, capture_output=True, text=True)


def main():
    with tempfile.TemporaryDirectory(prefix="compare-types-") as scratch:
        scratch = Path(scratch)
        for side, text in (("before", BEFORE), ("after", AFTER), ("same", BEFORE)):
            (scratch / side / "demo").mkdir(parents=True)
            (scratch / side / "demo" / "demo.d.ts").write_text(text)

        same = compare(scratch / "before", scratch / "same")
        if same.returncode or "0 less precise or missing" not in same.stdout:
            sys.exit(f"identical declarations did not pass:\n{same.stdout}{same.stderr}")

        lost = compare(scratch / "before", scratch / "after")
        if lost.returncode != 1:
            sys.exit(f"lost precision passed (exit {lost.returncode}):\n{lost.stdout}{lost.stderr}")
        lines = {line.split(":", 1)[0].split()[-1]: line for line in lost.stdout.splitlines()
                 if line.startswith("demo/demo ")}
        for name, text in EXPECTED.items():
            if name not in lines or text not in lines[name]:
                sys.exit(f"{name}: expected '{text}', got {lines.get(name)!r}\n{lost.stdout}")
        if "unchanged" in lines or len(lines) != len(EXPECTED):
            sys.exit(f"reported names that did not lose precision:\n{lost.stdout}")

        allow = scratch / "allow"
        allow.write_text("".join(f"demo/demo {name}\n" for name in EXPECTED))
        accepted = compare(scratch / "before", scratch / "after", "--allow", str(allow))
        if accepted.returncode or f"{len(EXPECTED)} accepted" not in accepted.stdout:
            sys.exit(f"the allow file did not accept the listed losses:\n{accepted.stdout}")

        # A kind accepts only that kind: parse lost precision to `any`, sum lost its rest
        # parameter, so "sum any" must not accept sum.
        allow.write_text("demo/demo parse any\ndemo/demo sum any  # wrong kind\n")
        partial = compare(scratch / "before", scratch / "after", "--allow", str(allow))
        reported = {line.split(":", 1)[0].split()[-1] for line in partial.stdout.splitlines()
                    if line.startswith("demo/demo ")}
        if partial.returncode != 1 or "parse" in reported or "sum" not in reported \
                or "1 accepted" not in partial.stdout:
            sys.exit(f"a kind in the allow file accepted the wrong losses:\n{partial.stdout}")
    print(f"PASS compare-types reports {len(EXPECTED)} kinds of lost precision, "
          "passes identical declarations and honours the allow file and its kinds")


if __name__ == "__main__":
    main()
