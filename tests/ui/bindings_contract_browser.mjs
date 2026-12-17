import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { transform } from "esbuild";
import { chromium } from "playwright-core";

const script = await transform(readFileSync("src/platform/web/frames.ts", "utf8"), {
  loader: "ts",
  format: "iife",
  globalName: "frames"
});
const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  env,
  args: ["--no-sandbox"]
});
try {
  const page = await browser.newPage();
  await page.addScriptTag({ content: script.code });
  const result = await page.evaluate(() => {
    let next = 0;
    const pending = new Map();
    window.requestAnimationFrame = (callback) => {
      pending.set(++next, callback);
      return next;
    };
    window.cancelAnimationFrame = (id) => pending.delete(id);
    const tick = () => {
      const callbacks = [...pending.values()];
      pending.clear();
      for (const callback of callbacks) {
        callback(20 * next);
      }
    };
    const parent = document.createElement("div"),
      child = document.createElement("div"),
      peer = document.createElement("div");
    for (const element of [parent, child, peer]) {
      element.style.height = "20px";
    }
    parent.append(child);
    document.body.append(parent, peer);
    const controller = new AbortController();
    const trace = [];
    let mode = 0;
    const host = frames.frameHost(() => trace.push("root"), controller.signal);
    const bind = (element, name) => ({
      element,
      handler: () => {
        trace.push(name + " callback");
        return mode === 1 && name === "peer" ? true : { bindings: true };
      },
      bindings: () => {
        trace.push(name + " update");
        return mode !== 2;
      }
    });
    const bindings = [bind(child, "child"), bind(parent, "parent"), bind(peer, "peer")];
    host.update(bindings);
    tick();
    const coalesced = trace.splice(0);
    mode = 1;
    host.update(bindings);
    tick();
    const global = trace.splice(0);
    mode = 2;
    host.update(bindings);
    tick();
    const reconcile = trace.splice(0);
    controller.abort();
    const mixedController = new AbortController();
    const scene = () => trace.push("scene commit");
    const mixedHost = frames.frameHost(
      () => trace.push("root"),
      mixedController.signal,
      scene
    );
    const mixedBindings = [
      bind(parent, "parent"),
      bind(peer, "peer"),
      { element: child, handler: () => ({ scene: true }), scene }
    ];
    mode = 0;
    mixedHost.update(mixedBindings);
    tick();
    const mixed = trace.splice(0);
    // Scene registries also need committing when only binding callbacks ran:
    // a patch may introduce a Canvas or remove the last mounted Canvas.
    mixedHost.update(mixedBindings.slice(0, 2));
    tick();
    const bindingsOnly = trace.splice(0);
    mode = 2;
    mixedHost.update(mixedBindings);
    tick();
    const mixedReconcile = trace.splice(0);
    mode = 1;
    mixedHost.update(mixedBindings);
    tick();
    const mixedGlobal = trace.splice(0);
    mixedController.abort();
    return {
      coalesced,
      global,
      reconcile,
      mixed,
      bindingsOnly,
      mixedReconcile,
      mixedGlobal
    };
  });
  assert.deepEqual(result, {
    coalesced: [
      "child callback",
      "parent callback",
      "peer callback",
      "parent update",
      "peer update"
    ],
    global: ["child callback", "parent callback", "peer callback", "root"],
    reconcile: [
      "child callback",
      "parent callback",
      "peer callback",
      "parent update",
      "root"
    ],
    mixed: [
      "parent callback",
      "peer callback",
      "parent update",
      "peer update",
      "scene commit"
    ],
    bindingsOnly: [
      "parent callback",
      "peer callback",
      "parent update",
      "peer update",
      "scene commit"
    ],
    mixedReconcile: ["parent callback", "peer callback", "parent update", "root"],
    mixedGlobal: ["parent callback", "peer callback", "root"]
  });
  console.log(
    "Browser bindings contract: callbacks precede updates, ancestor coalescing, one scene commit after mixed/disjoint bindings, binding-only commit, ordinary true and reconciliation passed"
  );
} finally {
  await browser.close();
}
