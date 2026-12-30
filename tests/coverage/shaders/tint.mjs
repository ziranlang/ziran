import { createRequire } from "node:module";
import { delimiter, dirname } from "node:path";
import { json } from "node:stream/consumers";

// npm exec exposes the pinned package's bin directory on PATH.
const require = createRequire(import.meta.url);
const paths = process.env.PATH.split(delimiter).map((p) => dirname(p));
const { create, globals } = await import(require.resolve("webgpu", { paths }));
Object.assign(globalThis, globals);
// Compile only. Dawn gates draft WGSL language features behind this toggle.
const gpu = create(["backend=null", "enable-dawn-features=allow_unsafe_apis"]);
if (!gpu.wgslLanguageFeatures.has("buffer_view")) {
  throw Error("Dawn lacks WGSL buffer_view");
}
const adapter = await gpu.requestAdapter();
const device = await adapter.requestDevice({ requiredFeatures: ["subgroups"] });
try {
  const results = [];
  for (const code of await json(process.stdin)) {
    device.pushErrorScope("validation");
    const module = device.createShaderModule({ code });
    const { messages } = await module.getCompilationInfo();
    const error = await device.popErrorScope();
    const rejected = messages.some((message) => message.type === "error");
    if (Boolean(error) !== rejected) {
      throw Error(error?.message ?? "Inconsistent Dawn compilation diagnostics");
    }
    results.push(!rejected);
  }
  console.log(JSON.stringify(results));
} finally {
  device.destroy();
}
