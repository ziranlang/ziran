#!/usr/bin/env python3
"""Regression: compose independent format/editor libraries sharing one module.

Retain the scratch directory on failure for compiler/linker diagnosis.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
out = Path(tempfile.mkdtemp(prefix="markdown-compose-"))
print(out, flush=True)

def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)

for entry, name in (("markdown_format", "format"), ("markdown", "editor")):
    run("./ziran", "build", f"modules/text/{entry}.c", "--target", "zx", "-o", str(out / (name + ".zx")))

(out / "main.ts").write_text(r'''import {print} from "ziran";
import {parseDocument, renderHtml} from "./format.zx";
import {markdownLines} from "./editor.zx";
export function main() {
  if (renderHtml(parseDocument("**shared**")) !== "<p><strong>shared</strong></p>\n") { throw new Error("format"); }
  if (markdownLines("**shared**")[0].spans[0].text !== "shared") { throw new Error("editor"); }
  print("Markdown binary composition: passed");
}
''')
run("./ziran", "encode", str(out / "main.ts"), "-o", str(out / "main.zx"))
run("./ziran", "run", str(out / "main.zx"))
