import assert from "node:assert/strict";
import fs from "node:fs";
import { decode, OP, type ZxProgram } from "../../src/zx/format.ts";
import {
  CompatibilityModuleUnavailable,
  useCExecutor,
  webBindings
} from "../../src/platform/web/execution.ts";
import { Runtime } from "../../src/platform/web/runtime.ts";
import { launchPreview } from "../../src/platform/web/preview.ts";

function program(name: string): ZxProgram {
  return {
    strings: [name],
    modules: [{ id: 0, init: 0, slots: 0, exports: [] }],
    functions: [
      {
        name: 0,
        module: 0,
        arity: 0,
        parameters: [],
        result: 255,
        captures: 0,
        locals: 0,
        registers: 1,
        code: [
          [OP.NATIVE, 0, 0],
          [OP.RETURN, 0]
        ]
      }
    ],
    root: 0,
    entry: -1,
    view: -1
  };
}

function removed(error: unknown) {
  assert.ok(error instanceof CompatibilityModuleUnavailable);
  assert.equal(error.name, "CompatibilityModuleUnavailable");
  assert.match(
    error.message,
    /^Lua support lives in ziran\/lua \(unlinked native lua\./
  );
  return true;
}

for (const name of [
  "lua.open",
  "lua.load",
  "lua.loadstring",
  "lua.dofile",
  "lua.loadfile",
  "lua.reload",
  "lua.custom"
]) {
  const image = program(name);
  assert.equal(useCExecutor(image, webBindings(image)), false);
  for (const linked of [false, true]) {
    assert.equal(useCExecutor(image, webBindings(image), linked), linked);
  }
  assert.throws(() => new Runtime(image).closure(0)(), removed);
}

// A source filename or ordinary string containing Lua does not select policy.
const neutral = program("lua.open");
neutral.functions[0].code = [
  [OP.STRING, 0, 0],
  [OP.RETURN, 0]
];
assert.equal(useCExecutor(neutral, webBindings(neutral)), false);
const runtime = new Runtime(neutral);
assert.equal(runtime.closure(0)(), "lua.open");
assert.equal(useCExecutor(neutral, webBindings(neutral), true), true);
const provider = program("window.open");
assert.equal(useCExecutor(provider, webBindings(provider)), false);

// Preview rejection preserves the currently running app and never calls reload.
const events = new EventTarget();
Object.assign(globalThis, {
  addEventListener: events.addEventListener.bind(events),
  dispatchEvent: events.dispatchEvent.bind(events)
});
const bytes = fs.readFileSync("spec/zx-spec/examples/library.zx");
let starts = 0,
  disposals = 0;
await launchPreview(bytes, async () => ({
  runtime: new Runtime(decode(bytes)),
  async start() {
    starts++;
  },
  dispose() {
    disposals++;
  }
}));
await assert.rejects(
  (globalThis as any).ziranHotReload({
    kind: "lua",
    path: "main.lua",
    source: "error('must not execute')"
  }),
  removed
);
assert.equal(starts, 1);
assert.equal(disposals, 0);
await (globalThis as any).ziranHotReload({ kind: "zx", image: bytes });
assert.equal(starts, 2);
assert.equal(disposals, 1);
events.dispatchEvent(new Event("pagehide"));
assert.equal(disposals, 2);
delete (globalThis as any).ziranHotReload;
console.log("PASS Lua image and preview rejection; neutral execution and ZX reload");
