import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  device.pushErrorScope("validation");
  const module = device.createShaderModule({
    code: `@vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(1,0,0,1);}`
  });
  const pipeline = device.createRenderPipeline({
    layout: "auto",
    vertex: {
      module,
      entryPoint: "vs",
      buffers: [
        {
          arrayStride: 8,
          attributes: [{ shaderLocation: 0, offset: 0, format: "float32x2" }]
        }
      ]
    },
    fragment: { module, entryPoint: "fs", targets: [{ format: "rgba8unorm" }] }
  });
  const vertex = device.createBuffer({ size: 24, usage: 40 });
  const index = device.createBuffer({ size: 8, usage: 24 });
  const indirect = device.createBuffer({ size: 36, usage: 264 });
  const result = device.createBuffer({ size: 64, usage: 9 });
  const texture = device.createTexture({
    size: [4, 1],
    format: "rgba8unorm",
    usage: 17
  });
  const view = texture.createView();
  const enc = device.createCommandEncoder();
  for (let i = 0; i < 4; i++) {
    const pass = enc.beginRenderPass({
      colorAttachments: [{ view, loadOp: "clear", storeOp: "store" }]
    });
    pass.setScissorRect(i, 0, 1, 1);
    const draw =
      i === 3
        ? device.createRenderBundleEncoder({ colorFormats: ["rgba8unorm"] })
        : pass;
    draw.setPipeline(pipeline);
    draw.setVertexBuffer(0, vertex);
    draw.setIndexBuffer(index, "uint16");
    if (i === 0) {
      draw.draw(3);
    } else if (i === 1) {
      draw.drawIndexed(3);
    } else if (i === 2) {
      draw.drawIndirect(indirect, 0);
    } else {
      draw.drawIndexedIndirect(indirect, 16);
      pass.executeBundles([draw.finish()]);
    }
    pass.end();
    enc.copyTextureToBuffer({ texture }, { buffer: result, offset: i * 16 }, [4, 1]);
  }
  const cmd = enc.finish();
  device.queue.writeBuffer(vertex, 0, new Float32Array([-1, -1, 3, -1, -1, 3]));
  device.queue.writeBuffer(index, 0, new Uint16Array([0, 1, 2, 0]));
  device.queue.writeBuffer(indirect, 0, new Uint32Array([3, 1, 0, 0, 3, 1, 0, 0, 0]));
  device.queue.submit([cmd]);
  await result.mapAsync(1);
  const error = await device.popErrorScope();
  if (error) {
    throw Error(error.message);
  }
  const pixels = new Uint32Array(result.getMappedRange());
  for (let i = 0; i < 16; i++) {
    if (pixels[i] !== (i % 5 === 0 ? 0xff0000ff : 0)) {
      throw Error("Triangle pixel " + i + " got " + pixels[i]);
    }
  }
  result.unmap();
  device.destroy();
  print("CPU WebGPU triangle readback passed");
}
