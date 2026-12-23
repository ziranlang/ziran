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
    # Plain cc finds "ziran/text/…" through a folder with the packages' names.
    (out / "packages").mkdir()
    (out / "packages/ziran").symlink_to(ROOT / "modules")
    run("cc", "-std=c99", "-Wall", "-Wextra", "-Wno-unused-function", "-fsanitize=address,undefined", f"-I{out / 'packages'}", str(HERE / "format_core.c"), "-o", str(out / "ranges"))
    run(str(out / "ranges"))
    for entry, name in (("markdown_format", "markdown-format"), ("markdown", "markdown-ui")):
        run("./ziran", "build", f"modules/text/{entry}.c", "--target", "zx", "-o", str(out / (name + ".zx")))
    # Reviewed specification HTML for mixed extension documents. Independent
    # cmark output and its three disagreements remain in format_reference.json.
    # Marked remains the separate adapter oracle, not a format oracle.
    fixture_document = json.loads((HERE / "format_cases.json").read_text())
    reference = json.dumps([[row["input"], row["expected"]] for row in fixture_document["cases"]])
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
        (headers / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package / name, headers / name)
    c_source = '#include "include/markdown_document.h"\n' + r'''
int main(void) {
  ZxMarkdownDialect dialect = {false, false, false};
  ZxMarkdownDocument document = zx_markdown_parse(zxv_string("**café 😀**"), dialect);
  if (!zxv_equal(zx_markdown_html(document), zxv_string("<p><strong>café 😀</strong></p>\n"))) {
    zxv_throw(zxv_string("C99 document API mismatch"));
  }
  document = zx_markdown_parse(zxv_string("---\n\n&ouml; &#x1F600;  \n![a](b)"), dialect);
  if (!zxv_equal(zx_markdown_html(document), zxv_string("<hr />\n<p>ö 😀<br />\n<img src=\"b\" alt=\"a\" /></p>\n"))) {
    zxv_throw(zxv_string("C99 specification HTML policy mismatch"));
  }
  zxv_print(zxv_string("Markdown C99 document API: passed"));
  return 0;
}
'''
    (out / "consumer.c").write_text(c_source)
    run("./ziran", "encode", str(out / "consumer.c"), "-o", str(out / "consumer-c.zx"))
    run("./ziran", "run", str(out / "consumer-c.zx"))
