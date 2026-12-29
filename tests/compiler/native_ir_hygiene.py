#!/usr/bin/env python3
"""Native IR carries no host struct layout.

The armv7 Breeze crash came from the IR emitter baking x86_64
sizeof/offsetof constants into target-independent IR, so module C globals
read 840 bytes off the real armv7 runtime layout. These checks fail on any
baked struct offset or stride: the linear-memory anchor may only reach
runtime helpers, byte GEPs must take runtime indices, the typed module-slot
path must stay exercised, and the same IR must lower for wasm32 and armv7.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / "build" / "ziran-compile"
CC = os.environ.get("CC", "clang-19")

# Exercise the same pinned HTTP module C as the app. Its manifest pins the
# byte, text and host modules. Read committed sources so an old registry
# image or a developer's uncommitted changes cannot affect the IR check.
HTTP_PIN = "8539d50a7f2ead537a62d3ddc481ac3e965671f3"

APP = """import { start, poll } from "ziran/http/text";

let outcome = "not run";
try {
  const started = start({
    url: "http://127.0.0.1:9/hygiene",
    headers: [],
    timeout: 1000,
    maxBytes: 1024,
    method: "GET",
    body: "",
  });
  if (started.state === "started") {
    outcome = "poll:" + poll(started.id).state;
  } else {
    outcome = "start:" + started.state;
  }
} catch (e) {
  outcome = "threw:" + String(e);
}

export default null;
"""


def fail(message):
    print(f"FAIL: {message}", file=sys.stderr)
    sys.exit(1)


def run(command, cwd, what):
    done = subprocess.run(command, cwd=cwd, capture_output=True, text=True)
    if done.returncode:
        fail(f"{what}: {done.stdout.strip()}\n{done.stderr.strip()}")
    return done


def check_loop_backedges():
    # The boxed argument keeps this in the general native emitter. A loop that
    # counts keeps its numbers out of the frame, runs without the trace runner
    # and lets the collector work where an operation takes its rare way. A loop
    # that follows a field reads it in place. Other loops without any number go
    # to the trace runner.
    mixed = '''#include <ziran_value.h>
static unsigned sum(zx_value text) {
  unsigned total = 0;
  for (unsigned i = 0; i < (unsigned)zxv_length(text); i++) {
    for (unsigned j = 0; j < 2; j++) {
      total += (unsigned)zxv_char_code(text, i) + j;
    }
  }
  return total;
}
int main(void) {
  zxv_print(zxv_number(sum(zxv_string("ab"))));
  return 0;
}
'''
    dynamic = '''function sum(values) {
  let result = 0;
  for (let i = 0; i < values.length; i++) result += values[i];
  return result;
}
if (sum([4, 6]) !== 10) throw new Error("wrong sum");
'''
    walk = '''function walk(item) {
  let last = null;
  while (item) { last = item; item = item.next; }
  return last;
}
if (walk({ next: { next: null, end: true } }).end !== true) throw new Error("wrong end");
'''
    wait = '''function wait(ready) {
  let last;
  while (!ready()) { last = ready; }
  return last;
}
let calls = 0;
wait(() => ++calls > 3);
if (calls !== 4) throw new Error("wrong end");
'''
    with tempfile.TemporaryDirectory(prefix="ziran-ir-loops-") as temporary:
        project = Path(temporary).resolve()
        for name, source, expected in (("mixed.c", mixed, 0), ("dynamic.js", dynamic, 0),
                                       ("walk.js", walk, 0), ("wait.js", wait, 1)):
            (project / name).write_text(source)
            image = name + ".zx"
            run([COMPILER, "encode", name, "-o", image], project, "encode " + name)
            run([COMPILER, "emit-native", image, "--functions-only", "-o", name + ".ll"],
                project, "emit " + name)
            ir = (project / (name + ".ll")).read_text()
            batches = ir.count("call void @zx_ir_backedge(")
            if batches != expected:
                fail(f"{name} emitted {batches} trace calls, expected {expected}")
            if name == "walk.js":
                if "@zx_field_place(" not in ir or "@fast_field_" not in ir:
                    fail("walk.js does not read its field in place")
            elif not expected:
                rare = ir.count("call void @zx_ir_poll(ptr %ctx)\n  br label %join")
                if "%homes = alloca" not in ir or not rare:
                    fail(f"{name} keeps its numbers in the frame or never collects")


def check_first_loop():
    # LLVM takes two blocks of one name and compiles wrong code. A body that starts
    # with a loop jumps back to the block that the entry code opened.
    source = '''#include <stdio.h>
#include <stdlib.h>
struct item { struct item *next; };
static struct item *items;
static unsigned freed;
static void clear(void) {
  while (items) {
    struct item *next = items->next;
    free(items);
    items = next;
    freed++;
  }
}
static unsigned skip(const char *text) {
  while (*text == ' ') text++;
  return (unsigned char)*text;
}
int main(int argc, char **argv) {
  clear();
  for (int i = 0; i < 3 * argc; i++) {
    struct item *item = malloc(sizeof *item);
    item->next = items;
    items = item;
  }
  clear();
  printf("%u %d %u\\n", freed, items == NULL, skip(argc > 9 ? argv[1] : "  a"));
  return 0;
}
'''
    with tempfile.TemporaryDirectory(prefix="ziran-ir-first-loop-") as temporary:
        project = Path(temporary).resolve()
        (project / "first.c").write_text(source)
        run([COMPILER, "encode", "first.c", "-o", "first.zx"], project, "encode first.c")
        run([COMPILER, "emit-native", "first.zx", "--functions-only", "-o", "first.ll"],
            project, "emit first.c")
        ir = (project / "first.ll").read_text()
    bodies = re.findall(r"^define [^\n]*?@([\w.]+)\((.*?)^}", ir, re.S | re.M)
    looping = 0
    for name, body in bodies:
        labels = re.findall(r"^([\w.]+):", body, re.M)
        twice = sorted({label for label in labels if labels.count(label) > 1})
        if twice:
            fail(f"{name} opens the block {twice[0]} twice")
        looping += name.startswith("zx_t") and body.count("label %L0") > 1
    if not looping:
        fail("no typed body starts with a loop; the check above would be vacuous")


def main():
    if not COMPILER.exists():
        fail(f"missing compiler {COMPILER}; make check builds it first")

    check_loop_backedges()
    check_first_loop()

    with tempfile.TemporaryDirectory(prefix="ziran-ir-hygiene-") as temporary:
        # The manifest names the modules relative to the project. A TMPDIR
        # reached through a symlink would make that path climb from the link
        # while the compiler resolves it from the real directory.
        project = Path(temporary).resolve()
        (project / "app.ts").write_text(APP)
        sources = "".join(
            f'"ziran/{name}" = {json.dumps(os.path.relpath(ROOT / "modules" / name, project))}\n'
            for name in ("http", "bytes", "text", "host")
        )
        (project / "ziran.toml").write_text(
            "[app]\n"
            'id = "ir-hygiene"\n'
            'source = "app.ts"\n'
            "api = 1\n"
            "sequence = 1\n\n"
            "[dependencies]\n"
            f'"ziran/http" = "{HTTP_PIN}"\n'
            f"\n[sources]\n{sources}"
        )

        compile = str(COMPILER)
        run([compile, "update"], project, "ziran update")
        image = project / "app.zx"
        run([compile, "encode", "app.ts", "-o", str(image)], project, "encode app")
        listing = run([compile, "emit-native", str(image), "--functions-only",
                       "-o", str(project / "app.ll")], project, "emit native IR")
        ir = (project / "app.ll").read_text()

        baked = re.findall(r"getelementptr i8, ptr %[A-Za-z0-9_.]+, i64 -?\d+", ir)
        if baked:
            fail(f"{len(baked)} baked constant byte offset(s) in the IR: "
                 f"{baked[:3]}; struct offsets must come from the target's own "
                 "layout through runtime helpers or typed struct GEPs")

        anchored = re.findall(r"getelementptr [^,]+, ptr %mem[, ]", ir)
        if anchored:
            fail(f"{len(anchored)} GEP(s) address the linear-memory anchor "
                 f"directly: {anchored[:3]}; %mem may only reach runtime helpers")

        calls = re.findall(r"= getelementptr \{[^}]*\}, ptr %mem, i32 0, i32 6\n", ir)
        if not calls:
            fail("the typed module-slot path never engaged; the hygiene checks "
                 "above would be vacuous (module C lowered to dispatch only)")
        if len(calls) < 8:
            fail(f"only {len(calls)} typed slot site(s); expected the http "
                 "module's scalar statics to lower through typed slots")

        for target in ("wasm32-unknown-unknown", "armv7a-linux-androideabi21"):
            done = subprocess.run(
                [CC, f"--target={target}", "-Wno-override-module", "-c",
                 str(project / "app.ll"), "-o", str(project / "lowered.o")],
                capture_output=True, text=True)
            if done.returncode:
                fail(f"the emitted IR does not lower for {target}: "
                     f"{done.stderr.strip()[:600]}")

    print("native IR hygiene: "
          f"{len(calls)} typed slot sites, no baked offsets, "
          "wasm32 and armv7 lowering ok")


if __name__ == "__main__":
    main()
