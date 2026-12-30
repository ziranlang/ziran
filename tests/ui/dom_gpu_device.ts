import { print } from "ziran";

// Exercise the standalone host without a browser, graphics driver or display.
export async function main() {
  const gpu = (window.navigator as any).gpu;
  const adapter = await gpu.requestAdapter({ forceFallbackAdapter: true });
  if (!adapter.info.isFallbackAdapter || adapter.limits.maxBindGroups < 1) {
    throw Error("Expected CPU adapter with binding support");
  }
  let rejected = false;
  try {
    await adapter.requestDevice({
      requiredLimits: { maxBindGroups: adapter.limits.maxBindGroups + 1 }
    });
  } catch (error) {
    rejected = (error as Error).name === "OperationError";
  }
  if (!rejected) {
    throw Error("Unsupported device limit accepted");
  }
  const device = await adapter.requestDevice({ defaultQueue: { label: "transfers" } });
  const lost = device.lost;
  if (lost !== device.lost || device.queue.label !== "transfers") {
    throw Error("Device identity");
  }
  const buffer = device.createBuffer({ size: 32, usage: 9 });
  const pending = buffer.mapAsync(1);
  if (buffer.mapState !== "pending") {
    throw Error("Mapping did not start");
  }
  buffer.unmap();
  let aborted = false;
  try {
    await pending;
  } catch (error) {
    aborted = (error as Error).name === "AbortError";
  }
  if (!aborted || buffer.mapState !== "unmapped") {
    throw Error("Cancellation");
  }
  await buffer.mapAsync(1);
  const mapped = buffer.getMappedRange();
  if (mapped.byteLength !== 32) {
    throw Error("Mapping length");
  }
  buffer.unmap();
  if (mapped.byteLength !== 0) {
    throw Error("Range still attached");
  }
  device.pushErrorScope("validation");
  device.pushErrorScope("out-of-memory");
  device.createBuffer({ size: 8, usage: 0 });
  if (
    (await device.popErrorScope()) !== null ||
    !((await device.popErrorScope()) instanceof (window as any).GPUValidationError)
  ) {
    throw Error("Validation filtering");
  }
  const canvas = window.document.createElement("canvas");
  const context = canvas.getContext("webgpu") as any;
  context.configure({ device, format: gpu.getPreferredCanvasFormat() });
  const snapshot = context.getConfiguration();
  snapshot.viewFormats.push("rgba16float");
  snapshot.toneMapping.mode = "extended";
  const actual = context.getConfiguration();
  if (
    actual.device !== device ||
    actual.viewFormats.length ||
    actual.toneMapping.mode !== "standard"
  ) {
    throw Error("Canvas configuration leaked mutable state");
  }
  const first = context.getCurrentTexture();
  if (first !== context.getCurrentTexture() || canvas.getContext("2d") !== null) {
    throw Error("Canvas context");
  }
  canvas.width = 42;
  const resized = context.getCurrentTexture();
  if (resized === first || resized.width !== 42) {
    throw Error("Stale canvas texture");
  }
  context.unconfigure();
  buffer.destroy();
  device.destroy();
  if ((await lost).reason !== "destroyed") {
    throw Error("Device loss");
  }
  print("CPU WebGPU device lifecycle passed");
}
