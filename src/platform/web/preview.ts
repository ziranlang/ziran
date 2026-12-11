import {
  decode,
  hasMountedService,
  OP,
  serviceNames,
  type ZxProgram
} from "../../zx/format.ts";
import type { MountedView, Runtime } from "./runtime.ts";

type Update =
  { kind: "lua"; path: string; source: string } | { kind: "zx"; image: Uint8Array };

type App = {
  runtime: Runtime;
  start(): Promise<void>;
  dispose(): void;
};

// A ZX edit can change which providers the browser package needs. Never start
// it against a host built with a different set of bindings.
function bindings(program: ZxProgram) {
  const natives = new Set<string>();
  for (const fn of program.functions) {
    for (const op of fn.code) {
      if (op[0] === OP.NATIVE) {
        natives.add(program.strings[op[2]]);
      }
    }
  }
  return JSON.stringify([
    program.view >= 0,
    hasMountedService(program),
    program.strings.includes("threeCanvas"),
    [...natives].sort(),
    serviceNames(program)
  ]);
}

type Signal = { initial: unknown; cell: { value: unknown } };

// Carry scalar state only across matching signal calls during initialization.
// A changed initializer takes effect. Old objects can hold stale VM closures.
async function start(app: App, previous: Map<string, Signal[]>) {
  const signals = new Map<string, Signal[]>();
  const { runtime } = app;
  const { modules, strings } = runtime.program;
  runtime.onSignal = (fn, cell) => {
    const key = JSON.stringify([strings[modules[fn.module].id], strings[fn.name]]);
    const group = signals.get(key) ?? [];
    const old = previous.get(key)?.[group.length];
    const initial = cell.value;
    if (
      old &&
      Object.is(initial, old.initial) &&
      typeof old.cell.value === typeof initial &&
      ["string", "number", "boolean"].includes(typeof initial)
    ) {
      cell.value = old.cell.value;
    }
    group.push({ initial, cell });
    signals.set(key, group);
  };
  try {
    await app.start();
    return signals;
  } finally {
    runtime.onSignal = undefined;
  }
}

export async function launchPreview(
  bytes: Uint8Array,
  prepare: (bytes: Uint8Array, program: ZxProgram) => Promise<App>,
  mount?: (runtime: Runtime) => MountedView,
  attach?: (runtime: Runtime, bytes: Uint8Array, view: MountedView) => Promise<void>
) {
  const initial = decode(bytes);
  const host = bindings(initial);
  let active = await prepare(bytes, initial);
  let signals: Map<string, Signal[]>;
  let view: MountedView | undefined;
  let reloadLua: ReturnType<Runtime["native"]> | undefined;
  try {
    signals = await start(active, new Map());
    view = mount?.(active.runtime);
    if (attach) {
      await attach(active.runtime, bytes, view!);
    }
  } catch (error) {
    active.dispose();
    throw error;
  }
  let closed = false;
  addEventListener("pagehide", (event) => {
    if (!event.persisted) {
      closed = true;
      active?.dispose();
    }
  });

  async function apply(update: Update) {
    // Each message runs between synchronous game ticks. Waiting for a frame
    // here would stall updates in a background editor tab.
    if (closed) {
      throw Error("The preview has closed.");
    }
    if (update.kind === "lua") {
      if (!active) {
        throw Object.assign(Error("The canvas app needs to start again."), {
          code: "ZIRAN_HOST_CHANGED"
        });
      }
      if (!active.runtime.native) {
        throw Error("Lua preview requires a native provider.");
      }
      reloadLua ??= active.runtime.native("lua.reload");
      reloadLua(update.source, "@" + update.path);
      return;
    }
    const program = decode(update.image);
    if (
      bindings(program) !== host ||
      attach ||
      serviceNames(program).includes("apps") ||
      program.resources?.some((r) => r.mime === "application/vnd.ziran.zx")
    ) {
      throw Object.assign(Error("The browser host needs to be rebuilt."), {
        code: "ZIRAN_HOST_CHANGED"
      });
    }
    const next = await prepare(update.image, program);
    if (closed) {
      next.dispose();
      return;
    }
    // Canvas apps own their event loop and a unique canvas in the document.
    // Dispose that loop before starting a different compiled entry image.
    if (!view) {
      active?.dispose();
      active = undefined;
      reloadLua = undefined;
    }
    try {
      const nextSignals = await start(next, signals);
      if (closed) {
        next.dispose();
        return;
      }
      if (view) {
        view.replace(next.runtime);
        active.dispose();
      }
      active = next;
      reloadLua = undefined;
      signals = nextSignals;
    } catch (error) {
      next.dispose();
      throw error;
    }
  }

  // Preserve edit order even while a replacement host is initializing. Report
  // each failed edit to its caller without poisoning subsequent updates.
  let pending = Promise.resolve();
  Object.assign(globalThis, {
    ziranHotReload(update: Update) {
      const result = pending.then(() => apply(update));
      pending = result.catch(() => {});
      return result;
    }
  });
  dispatchEvent(new Event("ziran-preview-ready"));
}
