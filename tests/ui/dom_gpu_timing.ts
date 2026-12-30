import { print } from "ziran";

export async function main() {
  const gpu = (window.navigator as any).gpu;
  const adapter = await gpu.requestAdapter();
  if (!adapter.features.has("timestamp-query")) {
    throw Error("Missing CPU timestamps");
  }
  const device = await adapter.requestDevice({ requiredFeatures: ["timestamp-query"] });
  device.pushErrorScope("validation");
  const querySet = device.createQuerySet({ type: "timestamp", count: 4 });
  const resolve = device.createBuffer({ size: 32, usage: 516 });
  const output = device.createBuffer({ size: 32, usage: 9 });
  const encoder = device.createCommandEncoder();
  const timing = { querySet, beginningOfPassWriteIndex: 0, endOfPassWriteIndex: 1 };
  const pass = encoder.beginComputePass({ timestampWrites: timing });
  pass.pushDebugGroup("sample");
  pass.popDebugGroup();
  pass.end();
  timing.beginningOfPassWriteIndex = 2;
  timing.endOfPassWriteIndex = 3;
  const view = device
    .createTexture({ size: [16, 16], format: "rgba8unorm", usage: 16 })
    .createView();
  encoder
    .beginRenderPass({
      colorAttachments: [{ view, loadOp: "clear", storeOp: "store" }],
      timestampWrites: timing
    })
    .end();
  encoder.resolveQuerySet(querySet, 0, 4, resolve, 0);
  encoder.copyBufferToBuffer(resolve, 0, output, 0, 32);
  device.queue.submit([encoder.finish()]);
  await output.mapAsync(1);
  const data = new Uint32Array(output.getMappedRange());
  let previous = 0;
  for (let i = 0; i < 8; i += 2) {
    const value = data[i] + 4294967296 * data[i + 1];
    if (!value || value < previous) {
      throw Error("Missing or unordered pass timestamps");
    }
    previous = value;
  }
  output.unmap();
  if (await device.popErrorScope()) {
    throw Error("Timestamp validation");
  }
  device.pushErrorScope("validation");
  const bad = device.createCommandEncoder();
  bad
    .beginComputePass({
      timestampWrites: {
        querySet,
        beginningOfPassWriteIndex: 1,
        endOfPassWriteIndex: 1
      }
    })
    .end();
  bad.finish();
  if (!(await device.popErrorScope())) {
    throw Error("Overlapping timestamp slots accepted");
  }
  device.destroy();
  print("CPU WebGPU pass timestamps passed");
}
