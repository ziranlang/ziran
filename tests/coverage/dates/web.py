"""Replay the portable comparison cases on Linux and browser Wasm from one ZX image."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def main(folder):
    results = json.loads((HERE / "results.json").read_text())["results"]
    # Local timezone selection and sleep require a separate host fixture.
    rows = [
        row
        for name, group in results.items()
        if name not in ("zoneinfo", "monotonic")
        for row in group
    ]
    path = folder / "dates"
    path.mkdir()
    module = ROOT / "modules/time"
    lines = [
        f'import * as t from "{module}/time.c";',
        f'import * as civil from "{module}/civil.c";',
        f'import {{expandRRule}} from "{module}/recurrence.c";',
        'import {print} from "ziran";',
        'function show(v: string[] | null) { print(v === null ? "invalid" : "[" + v.join(",") + "]"); }',
    ]
    expected = []
    calls = []
    for i in range(0, len(rows), 30):
        calls.append(f"part{i}();")
        lines.append(f"function part{i}() {{")
        for row in rows[i : i + 30]:
            expr = row["expression"]
            fn = "show" if expr.startswith("expandRRule(") else "print"
            lines.append(f"{fn}({expr});")
            value = row["expected"]
            expected.append(json.loads(value) if expr.startswith("t.zx_time_normalize_") else value)
        lines.append("}")
    lines.append("export function main() {" + "".join(calls) + "}")
    source = path / "dates.ts"
    source.write_text("\n".join(lines))
    output = "\n".join(expected) + "\n"
    (folder / "dates.txt").write_text(output)
    image = path / "probe.zx"
    subprocess.run(["./ziran", "build", source, "--target", "zx", "-o", image], check=True)
    native = subprocess.check_output(["build/ziran-run", image], text=True)
    if native != output:
        for i, (actual, want) in enumerate(zip(native.splitlines(), expected, strict=True)):
            if actual != want:
                raise ValueError((rows[i], actual))
        raise ValueError("Unexpected trailing output")
    subprocess.run(
        ["./ziran", "build", image, "--target", "web", "-o", path / "client"], check=True
    )
    if image.read_bytes() != (path / "client-web.zx").read_bytes():
        raise ValueError("Web build changed the portable image")
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY="0")
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        env.pop(key, None)
    subprocess.run(
        ["node", "tests/benchmarks/core/browser.mjs", folder, "dates"], env=env, check=True
    )
    print(f"{len(rows)} comparisons passed on Linux and browser Wasm")


if __name__ == "__main__":
    os.chdir(ROOT)
    with tempfile.TemporaryDirectory() as temp:
        main(Path(temp))
