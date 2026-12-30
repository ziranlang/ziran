import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  const queue = device.queue;
  device.pushErrorScope("validation");
  const canvas = window.document.createElement("canvas");
  canvas.width = 3;
  canvas.height = 3;
  const ctx = canvas.getContext("2d")!;
  ctx.fillStyle = "#ff0000";
  ctx.fillRect(1, 1, 1, 1);
  ctx.fillStyle = "#0000ff";
  ctx.fillRect(1, 2, 1, 1);
  const texture = device.createTexture({
    size: [8, 8, 2],
    format: "bgra8unorm",
    usage: 19,
    mipLevelCount: 2
  });
  const dest = { texture, mipLevel: 1, origin: [1, 1, 1] };
  queue.copyExternalImageToTexture(
    { source: canvas, origin: { x: 1, y: 1 }, flipY: true },
    dest,
    [1, 2]
  );
  ctx.clearRect(0, 0, 3, 3);
  const image = new window.ImageData(
    new Uint8ClampedArray([0, 0, 0, 0, 200, 100, 50, 128]),
    2,
    1
  );
  queue.copyExternalImageToTexture(
    { source: image, origin: [1, 0] },
    { texture, colorSpace: "srgb", premultipliedAlpha: true },
    [1, 1]
  );
  image.data[4] = 0;
  const output = device.createBuffer({ size: 512, usage: 9 });
  const encoder = device.createCommandEncoder();
  encoder.copyTextureToBuffer(
    { texture, mipLevel: 1, origin: [0, 1, 1] },
    { buffer: output, bytesPerRow: 256 },
    [3, 2]
  );
  encoder.copyTextureToBuffer({ texture }, { buffer: output, offset: 16 }, [1]);
  queue.submit([encoder.finish()]);
  if (await device.popErrorScope()) {
    throw Error("External image rejected");
  }
  await output.mapAsync(1);
  const bytes = new Uint8Array(output.getMappedRange());
  if (
    bytes[0] !== 0 ||
    bytes[4] !== 255 ||
    bytes[6] !== 0 ||
    bytes[7] !== 255 ||
    bytes[8] !== 0 ||
    bytes[260] !== 0 ||
    bytes[262] !== 255 ||
    bytes[16] !== 25 ||
    bytes[17] !== 50 ||
    bytes[18] !== 100 ||
    bytes[19] !== 128
  ) {
    throw Error("Incorrect external pixels");
  }
  output.unmap();
  let rejected = false;
  try {
    queue.copyExternalImageToTexture({ source: image, origin: [2, 0] }, dest, [1, 1]);
  } catch (e) {
    rejected = (e as Error).name === "OperationError";
  }
  if (!rejected) {
    throw Error("Source overflow accepted");
  }
  device.pushErrorScope("validation");
  queue.copyExternalImageToTexture(
    { source: canvas },
    { texture, origin: [7, 7] },
    [2, 2]
  );
  if (!(await device.popErrorScope())) {
    throw Error("Destination overflow accepted");
  }
  device.destroy();
  print("CPU GPU external image readback passed");
}
