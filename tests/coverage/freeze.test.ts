import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import {
  compilerOnly,
  freezeCompiler,
  freezeTools,
  typeScriptDrivers,
  sealTypeScriptInputs
} from "./freeze.ts";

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

test("type-only selections build just the compiler and still seal imports and cases", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "typescript-compiler-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const frozen = path.join(root, "frozen");
  for (const dir of [
    "tests/coverage/javascript",
    "tests/coverage/typescript",
    "modules/example",
    "frozen"
  ]) {
    fs.mkdirSync(path.join(root, dir), { recursive: true });
  }
  const header = "modules/example/item.h";
  fs.writeFileSync(path.join(root, header), "header");
  fs.writeFileSync(path.join(root, "tests/coverage/run.ts"), "entry");
  const loaded = typeScriptDrivers(root);
  const late = { path: "tests/coverage/typescript/conformance.py", sha256: "before" };
  const snapshot = {
    inputs: [
      ...loaded.map(([path, sha256]) => ({ path, sha256 })),
      { path: header, sha256: createHash("sha256").update("header").digest("hex") },
      late
    ]
  };
  const tools = freezeCompiler("typescript", root, frozen, (command, args) => {
    if (command === "python3") {
      fs.writeFileSync(args.at(-1)!, JSON.stringify(snapshot));
    } else {
      assert.equal(command, "make");
      assert.deepEqual(
        args.filter((arg) => path.isAbsolute(arg)).map((arg) => path.basename(arg)),
        ["ziran-compile"]
      );
      const target = args.at(-1)!;
      fs.mkdirSync(path.dirname(target), { recursive: true });
      fs.writeFileSync(target, "compiler");
    }
    return "";
  });
  assert.throws(() => tools.finish([]), /Missing sealed TypeScript cases/);
  const entry = path.join(frozen, "example.ts");
  tools.sealTypeScript(loaded, () => {
    fs.writeFileSync(entry, "example");
    return { evidence: () => "expected" };
  });
  const result = tools.finish([["example", "accept"]]);
  assert.deepEqual(Object.keys(result.artifacts).sort(), [
    "compiler",
    "reference",
    "typescript_cases"
  ]);
  assert.deepEqual(result.capture, snapshot);
  late.sha256 = "after";
  assert.throws(() => tools.finish([]), /imported sources changed.*conformance.py/);
  late.sha256 = "before";
  fs.writeFileSync(entry, "changed");
  assert.throws(() => tools.finish([]), /cases changed/);
  fs.writeFileSync(entry, "example");
  fs.writeFileSync(path.join(tools.sourceRoot, header), "changed");
  assert.throws(() => tools.finish([]), /SDK import changed/);
});

test("React seals the native service, launch config, runner and compiler", (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "freeze-react-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));
  const frozen = path.join(dir, "frozen");
  fs.mkdirSync(frozen);
  const folder = path.join(dir, "modules/react");
  fs.mkdirSync(folder, { recursive: true });
  fs.writeFileSync(
    path.join(folder, "service.json"),
    JSON.stringify({
      prepare: "zx_react_prepare",
      html: true,
      native: { packages: [], sources: ["platform.c"] }
    })
  );
  let builds = 0;
  let web = "original";
  const tools = freezeCompiler("react", dir, frozen, (command, args) => {
    if (command === "python3") {
      fs.writeFileSync(
        args.at(-1)!,
        JSON.stringify({
          inputs: [
            { path: "src/compiler/core.c", sha256: builds ? "new" : "old" },
            { path: "tools/web/build.ts", sha256: web }
          ],
          commit: "captured"
        })
      );
    } else if (command === "cc") {
      fs.writeFileSync(args.at(-1)!, "provider");
    } else if (command === "make") {
      builds++;
      for (const target of args.slice(3)) {
        assert.ok(target.startsWith(dir + path.sep));
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, path.basename(target));
      }
    }
    return "";
  });
  assert.equal(builds, 2);
  assert.deepEqual(Object.keys(tools.finish([]).artifacts).sort(), [
    "compiler",
    "react_config",
    "react_provider",
    "reference",
    "runner",
    "zx-html.so",
    "zx-modules.so"
  ]);
  assert.deepEqual(
    JSON.parse(fs.readFileSync(tools.files.react_config, "utf8")).libraries,
    [{ path: "react.so", name: "react", entry: "zx_react_prepare", html: true }]
  );
  web = "changed";
  assert.throws(() => tools.finish([]), /tools\/web\/build.ts/);
  web = "original";
  fs.writeFileSync(tools.files.runner, "changed");
  assert.throws(() => tools.finish([]), /artifacts changed/);
});

test("TypeScript seals prepared profiles and keeps late imports live", (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "typescript-seal-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const put = (name: string, source: string) => {
    const file = path.join(root, name);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, source);
  };
  const worker = "tests/coverage/typescript/programs.ts";
  const library = "tests/coverage/javascript/library.ts";
  const python = "tests/coverage/typescript/conformance.py";
  put("tests/coverage/run.ts", "entry");
  put(worker, "worker");
  put(library, "library");
  put(python, "late");
  const loaded = typeScriptDrivers(root);
  const capture = () => [
    ...typeScriptDrivers(root).map(([path, sha256]) => ({ path, sha256 })),
    { path: python, sha256: "late" }
  ];
  const before = capture();
  let reference = "expected";
  const seal = (inputs = before) =>
    sealTypeScriptInputs(root, path.join(root, "cases"), inputs, loaded, () => {
      put(library, "edited while waiting for a browser");
      return { evidence: () => reference };
    });
  put(worker, "edit");
  assert.throws(() => seal(capture()), /before capture.*programs.ts/);
  assert.throws(() => seal(), /preparing cases.*programs.ts/);
  put(worker, "worker");
  const cases = ["example.tsx", "dep-module.ts", "hardware/gpu.ts", "data.json"];
  for (const file of cases) {
    put(`cases/${file}`, file);
  }
  const inputs = seal();
  put(worker, "new worker");
  put(library, "new library");
  put("cases/console-info.ts", "later");
  inputs.verify();
  assert.ok(inputs.isDriver(worker) && inputs.isDriver(library));
  assert.ok(!inputs.isDriver(python));
  assert.ok(inputs.isDriver("tests/coverage/typescript/new.ts"));
  assert.ok(!inputs.isDriver("tests/coverage/typescript/corpus/new.ts"));
  assert.ok(!inputs.isDriver("node_modules/typescript-reference/lib/tsc.js"));
  for (const file of cases) {
    put(`cases/${file}`, "modified");
    assert.throws(inputs.verify, /cases changed/);
    put(`cases/${file}`, file);
  }
  reference = "tampered";
  assert.throws(inputs.verify, /cases changed/);
  reference = "expected";
  fs.unlinkSync(path.join(root, "cases/hardware/gpu.ts"));
  assert.throws(inputs.verify, /ENOENT/);
});
