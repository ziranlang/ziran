import { decodeWeb, hasMountedService, type ZxProgram } from "../../zx/format.ts";
import { Runtime, settle, serviceHost } from "./runtime.ts";
import type { SceneView } from "./ui.ts";
import { useCExecutor, webBindings } from "./execution.ts";
import { prepareNatives } from "./native.ts";
import { pageInput } from "./input.ts";
import { Memory } from "./typed.ts";

interface Service {
  start?(): void | Promise<void>;
  run?(
    start: () => Promise<void>,
    files?: ReturnType<NativeHost["commandFiles"]>
  ): Promise<void>;
  attach?(
    runtime: Runtime,
    bytes: Uint8Array,
    view: SceneView,
    exportAt: (module: number, index: number) => unknown
  ): Promise<void>;
  call?(request: string): ReturnType<NonNullable<Runtime["callService"]>>;
  callValue?(request: unknown, runtime: Runtime): unknown;
  image?(index: number): ImageBitmap;
  dispose(): void;
}

type Services = Map<
  string,
  (host: object, resources: ZxProgram["resources"]) => Service | Promise<Service>
>;
type NativeHost = Awaited<ReturnType<typeof prepareNatives>>;
type NativeLoader = () => Promise<Parameters<typeof prepareNatives>[0]>;

// One image owns a document, including its input handlers, styles and frame loop.
// Pure ZX images never fetch, compile or instantiate the native provider bundle.
export async function openImage(
  bytes: Uint8Array,
  write: (chunk: string) => void,
  providers: Services,
  loadNative?: NativeLoader,
  nativeServices: string[] = [],
  executorServices: string[] = [],
  unbound: string[] = [],
  engine: string[] = []
) {
  const bindings = webBindings();
  const program = await decodeWeb(bytes, bindings);
  bindings.bytes = bindings.memory.has(Memory.Bytes) && webBindings(program).bytes;
  const root = program.modules[program.root];
  const names = root.exports.map((e) => program.strings[e.name]);
  const cExecutor = useCExecutor(bindings, program.view >= 0, engine);
  const services = new Map<string, Service>();
  let wasm: NativeHost | undefined;
  const resources = cExecutor
    ? [...(program.resources ?? [])]
    : (program.resources ?? []);
  const audioResources: NonNullable<ZxProgram["resources"]> = [];
  const input = pageInput();
  const runtime = new Runtime(program, {
    write(text, kind) {
      const chunk = kind === "line" ? text + "\n" : text;
      input.wrote(chunk);
      write(chunk);
    },
    readInput: input.read,
    callService(name, request) {
      if (cExecutor) {
        wasm.syncResources(resources);
      } else if (name === "audio") {
        wasm.syncResources(audioResources);
      }
      const reply = services.get(name)?.call?.(request);
      if (cExecutor) {
        wasm.publishResources(resources);
      }
      return reply;
    },
    callValueService: (name, request) =>
      services.get(name)?.callValue?.(request, runtime),
    image: (id) => services.get("graphics")?.image?.(id)
  });
  const detachDocument =
    program.view < 0 && typeof document !== "undefined"
      ? runtime.attachDocument()
      : undefined;
  if (!cExecutor) {
    await runtime.prepare();
  }
  function lookup(module: number, index: number) {
    return cExecutor ? wasm.export(module, index) : runtime.exportAt(module, index);
  }
  const host = serviceHost(program, () => runtime, lookup);
  const library = bindings.library;
  let view: SceneView | undefined;
  let closed = false;
  function dispose() {
    if (!closed) {
      closed = true;
      view?.dispose();
      detachDocument?.();
      for (const service of services.values()) {
        service.dispose?.();
      }
      wasm?.dispose();
    }
  }
  try {
    if (
      [...bindings.natives].some((name) => name !== "html.document") ||
      cExecutor ||
      program.strings.includes("onPinch") ||
      nativeServices.some((name) => bindings.services.has(name))
    ) {
      if (!loadNative) {
        throw Error("This runner has no native providers");
      }
      wasm = await prepareNatives(
        await loadNative(),
        () => runtime,
        cExecutor ? bytes : undefined
      );
      Object.assign(runtime, {
        native: wasm.native,
        nativeResource: wasm.resource,
        rgbaImage: wasm.rgbaImage,
        guestNative: wasm.guestNative
      });
      // JS-executed application bodies still share immutable image metadata
      // with native providers. Import only this resource, without duplicating
      // the application graph in the C runtime.
      if (!cExecutor) {
        wasm.importResources("application/vnd.ziran.distribution+json");
      }
    }
    const mounted = hasMountedService(program);
    if (mounted) {
      bindings.services.add("apps");
    }
    for (const name of bindings.services) {
      if (cExecutor && executorServices.includes(name)) {
        continue; // Already registered directly in the C executor.
      }
      if (nativeServices.includes(name)) {
        services.set(name, {
          call: (request) => wasm.service(name, request),
          callValue: (request) => wasm.valueService(name, request),
          image: name === "graphics" ? wasm.graphicsImage : undefined,
          dispose: () => wasm.disposeService(name)
        });
      } else {
        const prepare = providers.get(name);
        // An explicit null provider lets the ZX client report unsupported.
        // Unknown bindings in an unrelated image still fail at load time.
        if (!prepare && unbound.includes(name)) {
          continue;
        }
        if (!prepare) {
          throw Error(`This runner does not provide service ${name}`);
        }
        if (!cExecutor && name === "audio") {
          wasm.importResources("audio/");
          wasm.syncResources(audioResources);
          services.set(name, await prepare(host, audioResources));
        } else {
          services.set(name, await prepare(host, resources));
        }
      }
    }
    for (const service of services.values()) {
      await service.start?.();
    }
    if (!library) {
      const start = async () => {
        await (cExecutor
          ? wasm.start(program.view >= 0 ? document.body : undefined)
          : runtime.start());
      };
      const command = services.get("process");
      if (command?.run) {
        await command.run(start, wasm?.commandFiles());
      } else {
        await start();
      }
    }
    if (program.view >= 0) {
      view = wasm.ui(document.body, (error) => {
        dispose();
        reportError(error);
      });
      if (mounted) {
        await services.get("apps").attach(runtime, bytes, view, lookup);
      }
    }
  } catch (error) {
    dispose();
    throw error;
  }
  return {
    names,
    view: program.view >= 0,
    library,
    async call(name: string, args: unknown[]) {
      const index = names.indexOf(name);
      if (closed || index < 0 || !Array.isArray(args)) {
        throw Error("Expected an open module, export name and JSON array of arguments");
      }
      const value = lookup(program.root, index);
      if (typeof value === "function") {
        return settle(value(...args));
      }
      if (args.length) {
        throw Error("This export is not a function");
      }
      return value;
    },
    dispose
  };
}
