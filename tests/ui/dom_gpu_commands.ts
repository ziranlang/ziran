import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  const queue = device.queue;
  device.pushErrorScope("validation");
  const input = device.createBuffer({ size: 512, usage: 12 });
  const output = device.createBuffer({ size: 1024, usage: 9 });
  const desc = { size: [8, 8, 2], format: "rgba8unorm", mipLevelCount: 2, usage: 3 };
  const first = device.createTexture(desc);
  const second = device.createTexture(desc);
  const encoder = device.createCommandEncoder({ label: "transfers" });
  encoder.pushDebugGroup("upload");
  encoder.insertDebugMarker("mip copy");
  const source = { texture: first, mipLevel: 1, origin: [1, 1, 1] };
  const target = { texture: second, origin: [2, 3, 0] };
  encoder.copyBufferToTexture({ buffer: input, bytesPerRow: 256 }, source, [2, 2]);
  encoder.copyTextureToTexture(source, target, [2, 2]);
  encoder.copyTextureToBuffer(target, { buffer: output, bytesPerRow: 256 }, [2, 2]);
  target.origin[0] = 0;
  encoder.copyBufferToBuffer(input, 0, output, 512, 8);
  encoder.clearBuffer(output, 516, 4);
  encoder.popDebugGroup();
  const commands = encoder.finish({ label: "recorded" });
  const words = new Uint32Array([90, 91, 11, 12]);
  queue.writeBuffer(input, 0, words.subarray(1), 1, 2);
  words[2] = 99;
  queue.writeBuffer(input, 256, new Uint32Array([21, 22]).buffer);
  queue.writeTexture(
    { texture: first },
    new Uint32Array([0, 31, 32, 0, 41, 42]),
    { offset: 4, bytesPerRow: 12 },
    [2, 2]
  );
  const read = device.createCommandEncoder();
  read.copyTextureToBuffer(
    { texture: first },
    { buffer: output, offset: 544, bytesPerRow: 256 },
    [2, 2]
  );
  queue.submit([commands, read.finish()]);
  await queue.onSubmittedWorkDone();
  await output.mapAsync(1);
  const data = new Uint32Array(output.getMappedRange());
  if (
    data[0] !== 11 ||
    data[1] !== 12 ||
    data[64] !== 21 ||
    data[65] !== 22 ||
    data[128] !== 11 ||
    data[129] !== 0 ||
    data[136] !== 31 ||
    data[137] !== 32 ||
    data[200] !== 41 ||
    data[201] !== 42
  ) {
    throw Error("Incorrect GPU readback");
  }
  output.unmap();
  if (
    encoder.label !== "transfers" ||
    commands.label !== "recorded" ||
    (await device.popErrorScope()) !== null
  ) {
    throw Error("Invalid transfer");
  }
  device.pushErrorScope("validation");
  queue.submit([commands]);
  if (!(await device.popErrorScope())) {
    throw Error("Command buffer submitted twice");
  }
  device.pushErrorScope("validation");
  const bad = device.createCommandEncoder();
  bad.clearBuffer(input, 0, 4);
  const duplicate = bad.finish();
  queue.submit([duplicate, duplicate]);
  if (!(await device.popErrorScope())) {
    throw Error("Duplicate submission accepted");
  }
  const check = device.createCommandEncoder();
  check.copyBufferToBuffer(input, 0, output, 0, 4);
  queue.submit([check.finish()]);
  await output.mapAsync(1);
  if (new Uint32Array(output.getMappedRange())[0] !== 11) {
    throw Error("Invalid batch had side effects");
  }
  output.unmap();
  device.pushErrorScope("validation");
  const invalidLayout = device.createCommandEncoder();
  invalidLayout.copyTextureToBuffer(
    { texture: first },
    { buffer: output, bytesPerRow: 12 },
    [2, 2]
  );
  invalidLayout.finish();
  if (!(await device.popErrorScope())) {
    throw Error("Accepted unaligned rows");
  }
  device.pushErrorScope("validation");
  const pending = device.createCommandEncoder();
  pending.copyBufferToBuffer(input, 0, output, 0, 4);
  const saved = pending.finish();
  input.destroy();
  queue.submit([saved]);
  if (!(await device.popErrorScope())) {
    throw Error("Destroyed source submitted");
  }
  device.destroy();
  print("CPU GPU command readback passed");
}
