import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  const formats = ["rgba8unorm"];
  const texture = device.createTexture({ size: [1, 1], format: formats[0], usage: 16 });
  const view = texture.createView();
  const buffer = device.createBuffer({ size: 32, usage: 48 });
  device.pushErrorScope("validation");
  const encoder = device.createRenderBundleEncoder({ colorFormats: formats });
  formats[0] = "bgra8unorm";
  encoder.pushDebugGroup("geometry");
  encoder.setIndexBuffer(buffer, "uint16", 2, 6);
  encoder.setVertexBuffer(0, buffer, 8, 16);
  encoder.popDebugGroup();
  const bundle = encoder.finish({ label: "geometry" });
  function encode(item: any) {
    const commands = device.createCommandEncoder();
    const pass = commands.beginRenderPass({
      colorAttachments: [{ view, loadOp: "clear", storeOp: "store" }]
    });
    pass.executeBundles([item, item]);
    pass.end();
    return commands.finish();
  }
  device.queue.submit([encode(bundle)]);
  if (bundle.label !== "geometry" || (await device.popErrorScope())) {
    throw Error("Valid reusable bundle failed");
  }
  device.pushErrorScope("validation");
  encode(device.createRenderBundleEncoder({ colorFormats: formats }).finish());
  if (!(await device.popErrorScope())) {
    throw Error("Mismatched layout accepted");
  }
  device.pushErrorScope("validation");
  const pending = encode(bundle);
  buffer.destroy();
  device.queue.submit([pending]);
  if (!(await device.popErrorScope())) {
    throw Error("Destroyed bundle resource accepted");
  }
  device.destroy();
  print("CPU WebGPU bundle validation passed");
}
