#!/usr/bin/env python3
"""Current-tree neutral core + editor regression. Run under the shared bench lock."""
from pathlib import Path
import json
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
HERE = Path(__file__).resolve().parent

def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)

with tempfile.TemporaryDirectory(prefix="markdown-format-") as directory:
    out = Path(directory)
    run("cc", "-std=c99", "-Wall", "-Wextra", "-Wno-unused-function", "-fsanitize=address,undefined", str(HERE / "format_core.c"), "-o", str(out / "ranges"))
    run(str(out / "ranges"))
    for entry, name in (("markdown_format", "markdown-format"), ("markdown", "markdown-ui")):
        run("./ziran", "build", f"modules/text/{entry}.c", "--target", "zx", "-o", str(out / (name + ".zx")))
    fixtures = [
        "- first\n  - nested\n\n- second\n\n  paragraph\n",
        "- [x] done\n- [ ] todo\n",
        "| A | B |\n| :--- | ---: |\n| **x** | ` y ` |\n",
        "[a\\]b][id]\n\n[id]: <https://example.org> \"title\"\n",
        "<div>\nraw &amp;\n</div>\n\ninline <i>html</i>\n",
        "> quoted\n>\n> - nested\n",
        '![**alt**](image.png "title")\n',
    ]
    reference = subprocess.check_output([
        "node", "--input-type=module", "-e",
        "import {marked} from 'marked'; const inputs=JSON.parse(process.argv[1]);"
        "console.log(JSON.stringify(inputs.map(s=>[s,marked.parse(s)])));",
        json.dumps(fixtures),
    ], cwd=ROOT, text=True)
    consumer = (HERE / "format_consumer.ts").read_text().replace(
        "const roundTrips: string[][] = [];", "const roundTrips: string[][] = " + reference.strip() + ";"
    )
    # Compile both real consumers in one application so the shared source has
    # one canonical module identity. Independent library images are built above.
    consumer = consumer.replace('"./markdown-format.zx"', json.dumps(str(ROOT / "modules/text/markdown_format.c")))
    consumer = consumer.replace('"./markdown-ui.zx"', json.dumps(str(ROOT / "modules/text/markdown.c")))
    (out / "consumer.ts").write_text(consumer)
    run("./ziran", "encode", str(out / "consumer.ts"), "-o", str(out / "consumer.zx"))
    run("./ziran", "run", str(out / "consumer.zx"))
    run("node", "--experimental-transform-types", "--input-type=module", "-e",
        "import {nativeBatch} from './tests/coverage/lua/native.ts';"
        "import {execFileSync} from 'node:child_process';"
        "const binary=nativeBatch([process.argv[1]],process.argv[2],'-O0');"
        "process.stdout.write(execFileSync(binary,['0']));",
        str(out / "consumer.zx"), str(out))
    # Exercise the shipped C99 header closure, without seeing private source
    # files that the package manifest omitted.
    headers = out / "include"
    headers.mkdir()
    package = ROOT / "modules/text"
    manifest = json.loads((package / "zx-package.json").read_text())
    for name in manifest["hosts"]["include"]:
        shutil.copy2(package / name, headers / name)
    c_source = '#include "include/markdown_document.h"\n' + r'''
int main(void) {
  ZxMarkdownDialect dialect = {false, false, false};
  ZxMarkdownDocument document = zx_markdown_parse(zxv_string("**café 😀**"), dialect);
  if (!zxv_equal(zx_markdown_html(document), zxv_string("<p><strong>café 😀</strong></p>\n"))) {
    zxv_throw(zxv_string("C99 document API mismatch"));
  }
  zxv_print(zxv_string("Markdown C99 document API: passed"));
  return 0;
}
'''
    (out / "consumer.c").write_text(c_source)
    run("./ziran", "encode", str(out / "consumer.c"), "-o", str(out / "consumer-c.zx"))
    run("./ziran", "run", str(out / "consumer-c.zx"))
