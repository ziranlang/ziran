import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { compilerOnly, freezeCompiler, freezeTools } from "./freeze.ts";

test("a change during Make rebuilds before the compiler is sealed", (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "freeze-tools-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const compiler = path.join(dir, "compiler");
  let calls = 0;
  const result = freezeTools(
    () => ({
      inputs: [{ path: "src/compiler/parser.c", sha256: calls ? "new" : "old" }]
    }),
    () => fs.writeFileSync(compiler, String(++calls)),
    compiler
  );
  assert.equal(calls, 2);
  assert.equal(result.capture.inputs[0].sha256, "new");
  result.verifyCompiler();
  fs.writeFileSync(compiler, "changed");
  assert.throws(result.verifyCompiler, /Frozen compiler changed/);
});

test("unstable inputs stop, and driver edits and build failures stop immediately", () => {
  for (const [file, expected] of [
    ["src/compiler/parser.c", 4],
    ["tests/coverage/run.ts", 1]
  ] as const) {
    let calls = 0;
    assert.throws(
      () =>
        freezeTools(
          () => ({ inputs: [{ path: file, sha256: String(calls) }] }),
          () => {
            calls++;
          },
          import.meta.filename
        ),
      /Inputs changed/
    );
    assert.equal(calls, expected);
  }
  let builds = 0;
  assert.throws(
    () =>
      freezeTools(
        () => ({ inputs: [] }),
        () => {
          builds++;
          throw Error("compile error");
        },
        import.meta.filename
      ),
    /compile error/
  );
  assert.equal(builds, 1);
  assert.equal(compilerOnly("src/compiler/frontends/c99/include/math.h"), false);
  assert.equal(compilerOnly("src/compiler/shared/jvm/tables.bin"), false);
  assert.equal(compilerOnly("src/compiler/frontends/java/archives.c"), false);
});

test("compiler-only measurements return the capture they verified", (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "freeze-compiler-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const snapshot = { inputs: [], commit: "captured" };
  fs.mkdirSync(path.join(dir, "frozen"));
  const tools = freezeCompiler(
    "xml",
    dir,
    path.join(dir, "frozen"),
    (command, args) => {
      if (command === "python3") {
        fs.writeFileSync(args.at(-1)!, JSON.stringify(snapshot));
      } else {
        const target = args.at(-1)!;
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, "compiler");
      }
      return "";
    }
  );
  assert.deepEqual(tools.finish([]).capture, snapshot);
});
