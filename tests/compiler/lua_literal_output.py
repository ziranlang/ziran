#!/usr/bin/env python3
"""Literal output prunes Lua only when neutral text preserves every byte.

Images of different languages are compared without their tables of source lines."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests"))
from image_lines import without_lines


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT,
                                       env=env, timeout=120)

    cases = {
        "nul": b"a\0b",
        "unicode": "é 世界 🐈".encode(),
        "limits": "\x7f\x80\u07ff\u0800\ud7ff\ue000\uffff\U00010000\U0010ffff".encode(),
        "empty": b"",
        "continuation": b"\x80",
        "overlong": b"\xc0\xaf",
        "overlong-four": b"\xf0\x80\x80\x80",
        "surrogate": b"\xed\xa0\x80",
        "above-limit": b"\xf4\x90\x80\x80",
        "truncated": b"\xe2\x82",
        "bad-continuation": b"\xc2a",
    }
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        for name, data in cases.items():
            try:
                text = data.decode("utf-8")
            except UnicodeDecodeError:
                text = None
            literal = '"' + ''.join(f'\\{byte:03d}' for byte in data) + '"'
            images = []
            for spelling in ("print", "_G.print"):
                source = work / "main.lua"
                source.write_text(f"{spelling}({literal})\n")
                image = ROOT / "build" / f"lua-literal-{name}-{spelling}.zx"
                run(ROOT / "build/ziran-compile", "encode", source,
                    "--sdk-from", ROOT, "-o", image)
                run(ROOT / "spec/zx-spec/build/zx01-check", image)
                assert run(ROOT / "build/ziran-run", image) == data + b"\n", (name, spelling)
                graph = json.loads(run(ROOT / "build/ziran-compile", "inspect",
                                       image, "--graph"))["graph"]
                lua = any('/lua/' in module['identity'] for module in graph['modules'])
                assert lua == (text is None), (name, spelling, lua)
                images.append(without_lines(image.read_bytes()))
                if spelling == "print":
                    native = image.with_suffix(".native")
                    run(ROOT / "build/ziran-compile", "build", image,
                        "--target", "native", "-o", native)
                    assert run(native) == data + b"\n", name
            if text is not None:
                source = work / "main.ts"
                source.write_text('import { print } from "ziran";\nprint('
                                  + json.dumps(text, ensure_ascii=False) + ');\n')
                image = ROOT / "build" / f"lua-literal-{name}-ts.zx"
                run(ROOT / "build/ziran-compile", "encode", source,
                    "--sdk-from", ROOT, "-o", image)
                run(ROOT / "spec/zx-spec/build/zx01-check", image)
                assert run(ROOT / "build/ziran-run", image) == data + b"\n", name
                assert without_lines(image.read_bytes()) == images[0] == images[1], name
            print(f"PASS literal {name}: {len(images[0])} bytes; saved/native, "
                  + ("identical TS/Lua/_G.print images" if text is not None
                     else "raw bytes preserved, Lua adapter retained"), flush=True)


if __name__ == "__main__":
    main()
