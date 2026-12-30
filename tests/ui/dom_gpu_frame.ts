import { print } from "ziran";

export async function main() {
  const canvas = window.document.createElement("canvas");
  canvas.width = 2;
  canvas.height = 1;
  const ctx = canvas.getContext("2d")!;
  ctx.fillStyle = "red";
  ctx.fillRect(0, 0, 1, 1);
  const frame = new (window as any).VideoFrame(canvas, { timestamp: 5 });
  ctx.clearRect(0, 0, 2, 1);
  const bytes = new Uint8Array(8);
  await frame.copyTo(bytes);
  if (bytes.join(",") !== "255,0,0,255,0,0,0,0") {
    throw Error("Missing canvas pixel snapshot");
  }
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  device.pushErrorScope("validation");
  const layout = device.createBindGroupLayout({
    entries: [{ binding: 0, visibility: 2, externalTexture: {} }]
  });
  const texture = device.importExternalTexture({ label: "video", source: frame });
  const group = () =>
    device.createBindGroup({ layout, entries: [{ binding: 0, resource: texture }] });
  group();
  if (texture.label !== "video" || (await device.popErrorScope())) {
    throw Error("Frame binding failed");
  }
  frame.close();
  device.pushErrorScope("validation");
  group();
  if (!(await device.popErrorScope())) {
    throw Error("Closed frame was bound");
  }
  device.destroy();
  print("CPU WebGPU frame import passed");
}
